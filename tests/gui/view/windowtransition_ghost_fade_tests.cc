/*********************************************************************************
 * Probe (2026-11-30): ghost FADE exit must continue from the window's
 * inherited on-screen alpha — mid-fade dismiss continuity. captureGhost()
 * seeds ghost->alpha = getAlpha() (cdwindowtransitions.cc) and the FADE
 * branch animates inherited -> 0; the pre-fix listener wrote a bare
 * `1.f - fraction`, which pops the first frame back to ~1.0 (a mid-fade
 * dismiss flashes bright) and makes the ofFloat start value a dead
 * parameter. AOSP anchor: the window fades out from wherever it is.
 *
 * Verdict = first-tick ghost alpha: close a window mid-FADE-enter at
 * alpha~0.35 and assert the ghost's first animation tick reads below
 * the bright-pop bound (0.6). Pre-fix the first tick lands at ~1.0.
 * AOSP: continuity comes from base-alpha x leash-anim composition
 * (WindowStateAnimator:453 mShownAlpha = mAlpha x anim), and
 * android.transition Fade.java:157-171 animates the captured live
 * alpha — the ghost's getAlpha() seed is exactly that captured start.
 *********************************************************************************/
#include <guienvironment.h>
#include <widget/cdwindow.h>
#include <widget/framelayout.h>
#include <core/graphdevice.h>
#include <widget/activitytransition.h>
#include <app/alarmmanager.h>
#include <core/systemclock.h>
#include <cstdio>

using namespace cdroid;

TEST(WindowTransition, GhostFadeContinuesFromInheritedAlpha) {
    App& app = App::getInstance();
    Window* w = new Window(0, 0, 320, 240);
    // A FADE enter so the window's alpha sits mid-flight when we dismiss.
    w->setEnterTransition(ActivityTransition::fade(600));
    FrameLayout* root = new FrameLayout(&app);
    root->setBackgroundColor(0xFF37474F);
    w->addView(root, new FrameLayout::LayoutParams(-1, -1));
    pumpFor(210);   // ~35% into the 600ms enter fade -> alpha ~0.35

    // Dismiss mid-fade: the ghost inherits the mid-flight alpha; its own
    // FADE exit (>=350ms) now animates inherited -> 0.
    w->setExitTransition(ActivityTransition::fade(350));
    w->close();
    pumpFor(10);    // let the ghost animator tick once or twice

    const auto& ghosts = GraphDevice::getInstance().ghosts();
    ASSERT_EQ(1u, ghosts.size());
    // Sample the earliest readable alpha after a tick: with the fix the
    // value continues from ~0.35 (and only eases DOWN); a bright pop reads
    // ~1.0 (pre-fix). 0.6 separates the two regimes with margin.
    const float alpha = ghosts[0]->alpha;
    printf("ghost mid-fade probe: first-tick alpha = %.3f\n", alpha);
    EXPECT_LT(alpha, 0.6f);
    EXPECT_GT(alpha, 0.f);    // still fading, not already gone

    pumpFor(800);   // drain the exit animation (removes the ghost)
    EXPECT_TRUE(GraphDevice::getInstance().ghosts().empty());
}
