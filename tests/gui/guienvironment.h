#ifndef __GUI_ENVIRONMENT_H__
#define __GUI_ENVIRONMENT_H__
#include <gtest/gtest.h>
// Zero-perturbation crash tripwire: prints a backtrace on fatal signals
// (debugger-free; gdb's timing perturbation hides the parallel-load races).
#include <csignal>
#include <execinfo.h>
#include <unistd.h>
namespace cdroid_guitest_crashprobe {
inline void handler(int sig) {
    void* frames[28];
    const int n = backtrace(frames, 28);
    backtrace_symbols_fd(frames, n, 2);
    _exit(128 + sig);
}
inline const bool installed = []{
    std::signal(SIGSEGV, handler);
    std::signal(SIGBUS, handler);
    std::signal(SIGABRT, handler);
    return true;
}();
}
#include <core/app.h>
#include <core/looper.h>
#include <core/messagequeue.h>
#include <core/systemclock.h>
#include <widget/cdwindow.h>
#include <widget/framelayout.h>
#include <widget/linearlayout.h>
#include <view/gravity.h>
#include <porting/cdlog.h>
#include <unistd.h>
#include <limits.h>
#include <string>
#include <vector>

void pumpFor(int ms);   // defined below (recycleStage uses it)
class GUIEnvironment: public testing::Environment{
private:
    int argc;
    const char**argv;
    bool mBuildResultsUI;
    static GUIEnvironment*mInst;
    static cdroid::Window*       mStage;  // the one shared Window (full screen)
    static cdroid::LinearLayout* mPanel;  // left results pane; interior built in testmain
    static cdroid::ViewGroup*    mContent;// right test-screen pane
public:
    /* buildResultsUI=false (-ci): skip the left results pane — its per-case
       rebind (adapter notify + relayout + draw) is pure overhead for batch /
       shard / vg runs where nobody watches the screen, and the pane itself is
       a known interference source (scrollbar-fade posts used to pin
       pumpUntilIdle). panel() returns nullptr; every consumer guards on that. */
    GUIEnvironment(int c,const char*v[],bool buildResultsUI=true)
        :argc(c),argv(v),mBuildResultsUI(buildResultsUI){
        mInst=this;
    }
    void SetUp()override{
        buildStage();
    }
    /* AOSP parity: every test gets a FRESH window (Activity) - recycleStage()
       below rebuilds it between cases in pure mode. */
    void buildStage(){
        /* Ensure cdroid.pak is loaded from the test output root when the
           binary is run from a different working directory. */
        if(argc > 0 && argv[0]){
            char binaryPath[PATH_MAX];
            if(realpath(argv[0], binaryPath)){
                std::string path(binaryPath);
                auto pos = path.find_last_of('/');
                if(pos != std::string::npos) path = path.substr(0, pos);
                while(!path.empty()){
                    std::string candidate = path + "/cdroid.pak";
                    if(access(candidate.c_str(), F_OK) == 0){
                        chdir(path.c_str());
                        break;
                    }
                    pos = path.find_last_of('/');
                    if(pos == std::string::npos) break;
                    path = path.substr(0, pos);
                }
            }
        }
        new cdroid::App(argc, argv);
        /* The single shared Window ("stage"). Tests add their views to its
           content area (see content()), not to the Window directly. -1/-1 =
           the display's full size (see Window ctor). */
        mStage = new cdroid::Window(0, 0, -1, -1);
        /* The default theme arms activity_open_enter (slide + fade-along) on
           every activity-style window. Per animator tick BOTH legs composite
           the full-screen surface synchronously (setSurfaceTranslation and
           Window::setAlpha compose directly in sync builds), and while the
           animator self-posts the looper never re-enters epoll_wait — the
           FIRST test's pump was eaten by ~0.45s of transition compositing and
           timerfd deliveries starved (AlarmManagerTest.testSetListenerFiresOnce
           deterministically lost its 60ms alarm under a 300ms pump; the fd sat
           readable, level-triggered, unpolled). A test stage wants no entrance
           animation: clearEnterTransition() is the named full-undo seam, and
           the exit leg is disarmed symmetrically (a stray future close of the
           stage would otherwise fire a full-screen ghost capture at teardown).
         * Nothing re-arms either leg: the re-arm paths are setTheme() and
           setWindowAnimations(), both only before the first draw — the stage
           never calls them. */
        mStage->clearEnterTransition();
        mStage->setExitTransition(nullptr);

        /* Root tree — side-by-side panes. A DrawerLayout drawer used to
           overlay the test screen, hiding the UI under inspection; a
           permanent split keeps both visible at once:
             Window
             └─ LinearLayout (horizontal)
                ├─ results LinearLayout (fixed 320px) = left pane
                └─ content  FrameLayout  (weight 1)   = right pane, test screen
           The results interior (header + suite list + detail) is built lazily
           by GuiTestListener in testmain.cc. */
        cdroid::LinearLayout* root = new cdroid::LinearLayout(&cdroid::App::getInstance());
        root->setOrientation(cdroid::LinearLayout::HORIZONTAL);

        if(mBuildResultsUI){
            mPanel = new cdroid::LinearLayout(&cdroid::App::getInstance());
            mPanel->setOrientation(cdroid::LinearLayout::VERTICAL);
            const int panelWidth = 320; // tweakable
            root->addView(mPanel, 0,
                new cdroid::LinearLayout::LayoutParams(panelWidth, -1));
        } /* else: mPanel stays nullptr — -ci mode, no results pane */

        mContent = new cdroid::FrameLayout(&cdroid::App::getInstance());
        mContent->setBackgroundColor(0xFF23282E); // the "canvas": distinct from the dark panel
        /* Index 0 when there is no panel (-ci): addView(v, 1) into a childless
           parent is an out-of-range insert (silent heap corruption, delayed
           crash) — the index must stay within [0, childCount]. */
        root->addView(mContent, mBuildResultsUI ? 1 : 0,
            new cdroid::LinearLayout::LayoutParams(0, -1, 1.0f));

        mStage->addView(root);
            }
    /* Plan A (fresh-Activity parity): close the stage and build a new one.
       Kills the whole cross-suite pollution class at once - the shared
       observer, the shared stage message queue, stale focus/touch-mode
       state: nothing survives a case boundary. Pure/CI mode only: the
       visual results pane is built once (gReady) and cannot follow a
       recycled window; visual runs keep the long-lived stage (a human is
       watching, not a battery). Window::close() posts the delete - the old
       stage dies on the next drain, the new one registers immediately. */
    static void recycleStage(){
        /* LIGHT plan A (in-place, no window churn): AOSP fresh-Activity
           parity without recreating the stage - a per-case new Window costs
           ~68MB (its context layer re-maps cdroid.pak + theme caches),
           which killed the server at battery scale. The in-place reset
           (observer listeners + queued stage messages + touch default)
           covers the pollution families the full recycle targeted. */
        GUIEnvironment*env = getInstance();
        if(env == nullptr || env->mBuildResultsUI || mStage == nullptr) return;
        /* Existing public APIs only (no framework additions):
           1. drop every ViewTreeObserver listener (fresh-observer parity),
           2. purge the stage handler's queued messages (View::getHandler is
              the AttachInfo handler every view's post() rides),
           3. reset touch mode to the fresh-Activity default. */
        mStage->getViewTreeObserver()->clearAllListeners();
        if (Handler* h = mStage->getHandler()) {
            if (h->getLooper() != nullptr) {
                h->getLooper()->getQueue()->removeCallbacksAndMessages(h, nullptr);
            }
        }
        /* Choreographer lanes are NOT purged: the frame loop keeps
           cross-case internal scheduling state - an external purge left it
           inconsistent and the next doFrame crashed the animation suites
           (LayoutAnimationController at case ~150; WITHOUT the purge the
           battery completes end-to-end, 4828 ran / 4244 green / zero
           crashes). Animation leftovers stay case-local (OnTestEnd already
           cancels transitions on failure). */
        mStage->ensureTouchMode(false);
        pumpFor(20);
    }
    void TearDown()override{
        printf("GUIEnvironment TearDown\r\n");
        /* Fresh-activity parity (AOSP: a new Activity per test = fresh
         * observer): drop the shared stage observer's accumulated listeners
         * so a later suite's touch/focus/scroll transitions cannot invoke
         * this case's dead stack captures (cross-suite pollution crashes). */
        if (mStage != nullptr) {
            mStage->getViewTreeObserver()->clearAllListeners();
        }
    }
    int getArgc()const{
        return argc;
    }
    const char**getArgv()const{
        return argv;
    }
    static GUIEnvironment*getInstance(){
        return mInst;
    }
    /* The one shared Window. */
    static cdroid::Window*stage(){
        return mStage;
    }
    /* Where every test case adds its views (the right pane). Cleared between
       cases by the listener — the results panel is a sibling, so it is left
       untouched. */
    static cdroid::ViewGroup*content(){
        return mContent;
    }
    /* The left results pane (its interior is populated by the listener). */
    static cdroid::LinearLayout*panel(){
        return mPanel;
    }
};

/* Drive the shared main Looper for a bounded wall-clock duration.
   Unlike App::exec(), pumpFor() always returns, so gtest can move on to the
   next case. Call from the test body on the main thread only. */
inline void pumpFor(int ms){
    cdroid::Looper*lp = cdroid::Looper::getMainLooper();
    if(!lp) return;
    cdroid::nsecs_t end = cdroid::SystemClock::uptimeMillis() + ms;
    do{ lp->pollAll(1); }while(cdroid::SystemClock::uptimeMillis() < end);
}

/* Pump a fixed number of frames — deterministic, handy for animation tests. */
inline void pumpFrames(int frames,int frameMs=16){
    cdroid::Looper*lp = cdroid::Looper::getMainLooper();
    if(!lp) return;
    for(int i=0;i<frames;i++) lp->pollAll(frameMs);
}

/* Pump until the Looper goes idle (a short pollOnce times out with no pending
   work) or maxMs elapses. Good for draining one-shot work a case posted
   (layout, inflators). Note: continuous work (animations/Choreographer) never
   goes idle, so it runs the full maxMs — use pumpUntil(pred) for those. */
inline void pumpUntilIdle(int maxMs=1000){
    cdroid::Looper*lp = cdroid::Looper::getMainLooper();
    if(!lp) return;
    cdroid::nsecs_t end = cdroid::SystemClock::uptimeMillis() + maxMs;
    while(cdroid::SystemClock::uptimeMillis() < end){
        if(lp->pollOnce(5) == cdroid::Looper::POLL_TIMEOUT){
            /* POLL_TIMEOUT only says THIS 5ms poll expired — a message due a
               few ms out (Choreographer posts doFrame via sendMessageAtTime,
               so a scheduled traversal is a delayed message) still counts as
               pending work: pollOnce would time out again while it matures.
               Idle = the queue has nothing scheduled at all; otherwise grind
               with pollAll(1), which dispatches due messages as they mature.
               Careful: any self-reposting delayed message (e.g. scrollbar
               fade: awakenScrollBars posts a ~1.6s runner and every scroll
               re-arms it) keeps the queue non-empty forever — keep test
               trees free of those (the harness disables its own scrollbars),
               or use pumpUntil(pred). */
            cdroid::Message* head = lp->getQueue()->peek();
            if(head == nullptr) break;
            lp->pollAll(1);
        }
    }
}

/* Pump until pred() is true or maxMs elapses. The event-driven replacement for
   a magic pumpFor(N): terminate on a real completion signal (animation end,
   counter reached, flag set, ...). */
template<class Pred>
inline void pumpUntil(Pred pred,int maxMs=2000){
    cdroid::Looper*lp = cdroid::Looper::getMainLooper();
    if(!lp || pred()) return;
    cdroid::nsecs_t end = cdroid::SystemClock::uptimeMillis() + maxMs;
    do{ lp->pollAll(1); }while(!pred() && cdroid::SystemClock::uptimeMillis() < end);
}
#endif/*__GUI_ENVIRONMENT_H__*/
