/*********************************************************************************
 * Regression pin (2026-09-28): the enter animator's end listener captured the
 * raw ActivityTransition* and dereferenced t->fadesAlong() at animation end.
 * Swapping the transition mid-flight (setEnterTransition / setExitTransition /
 * applyWindowAnimationStyle all delete the old one without canceling the
 * in-flight animator) freed t underneath the listener -> use-after-free.
 * This canary runs the exact sequence; the verdict is the valgrind report
 * (Invalid read before the by-value capture fix, clean after), not an
 * assertion.
 *********************************************************************************/
#include <guienvironment.h>
#include <widget/cdwindow.h>
#include <widget/framelayout.h>
#include <view/gravity.h>
#include <app/alarmmanager.h>
#include <core/systemclock.h>
#include <cstdio>

using namespace cdroid;

TEST(WindowTransition, SwapEnterTransitionMidAnimation) {
    App& app = App::getInstance();
    Window* w = new Window(0, 0, -1, -1);
    w->setEnterTransition(ActivityTransition::slide(Gravity::RIGHT));
    FrameLayout* root = new FrameLayout(&app);
    root->setBackgroundColor(0xFF37474F);
    /* Window IS a FrameLayout — a plain ViewGroup::LayoutParams is converted
       (clone installed, original stays caller-owned per viewgroup.cc:2019);
       pass the accepted type so the params ride the view and die with it. */
    w->addView(root, new FrameLayout::LayoutParams(-1, -1));

    pumpFor(120);                     /* themed enter slide (450ms) mid-flight */
    w->setEnterTransition(nullptr);   /* frees the transition the listener holds */
    pumpFor(600);                     /* animation ends -> end listener derefs  */

    w->close();                                       /* unlist + posted delete */
    pumpFor(50);   /* drain the posted delete — a bare removeWindow leaks the tree */
}

/*********************************************************************************
 * S1 probe (2026-10-09): a ghost EXIT animation must not starve addFd sources.
 * Pre-fix, composeGhosts() composed synchronously on every animator tick: a
 * 60ms alarm armed at close time only fired after the whole exit animation
 * drained — the inline full-screen compose (tens of ms per tick, > the 33ms
 * frame budget) kept the looper's dispatch drain re-arming due-now frame
 * messages without ever re-entering epoll (the 0928 first-pump mechanism).
 * The fix routes the ghost compose through requestCompose()'s idempotent
 * skip (851947fe3 discipline). Verdict = the arm->fire delta printed for the
 * A/B log; the assertion uses the 0928 campaign's 300ms tolerance (a starved
 * fire lands at the >=350ms fade floor, a healthy one near the 60ms due).
 *********************************************************************************/
TEST(WindowTransition, GhostExitDoesNotStarveAddFd) {
    App& app = App::getInstance();
    Window* w = new Window(0, 0, -1, -1);
    w->setExitTransition(ActivityTransition::fade());  /* >=350ms ghost churn */
    FrameLayout* root = new FrameLayout(&app);
    root->setBackgroundColor(0xFF37474F);
    w->addView(root, new FrameLayout::LayoutParams(-1, -1));
    pumpFor(80);

    AlarmManager& am = AlarmManager::getInstance();
    long delta = -1;
    const long armAt = SystemClock::elapsedRealtime();
    AlarmManager::OnAlarmListener listener = [&delta, armAt]() {
        if (delta < 0) delta = SystemClock::elapsedRealtime() - armAt;
    };
    am.setExact(AlarmManager::ELAPSED_REALTIME, armAt + 60, "ghost-probe",
                listener, nullptr);
    w->close();        /* startGhostExit: the animator now ticks composeGhosts */
    pumpFor(1500);     /* fade floor 350ms + margin */
    am.cancel(listener);
    printf("ghost-exit probe: arm->fire = %ld ms (armed at +60)\n", delta);
    ASSERT_GE(delta, 0);   /* fired at all */
    EXPECT_LT(delta, 300); /* delivered in tolerance, not after the animation */
}
