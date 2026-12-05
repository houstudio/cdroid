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
/* Results-pane geometry — the single tunable (extension point for wider/narrower
   panes and future layout variants; the content frame derives from it). */
constexpr int PANEL_WIDTH = 320;

class GUIEnvironment: public testing::Environment{
private:
    int argc;
    const char**argv;
    bool mBuildResultsUI;
    static GUIEnvironment*mInst;
    static cdroid::Window*       mStage;  // the right-container Window (visual mode)
    static cdroid::Window*       mPane;   // left results pane WINDOW (system layer; visual mode only)
    static cdroid::LinearLayout* mPanel;  // left results pane interior; built in testmain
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
        /* ONE App per process: App(argc,argv) re-adds every pak (6 paks x
           27MB mmap each). This used to run once because only SetUp called
           buildStage; the per-case recycle made it construct a NEW App per
           case - the old App (with its whole AssetManager/table set) leaked,
           ~68MB/case, 40GB over a battery (server-killer). Construct once.
           ORDER: the App ctor absolutizes its executable path (AT_EXECFN /
           argv[0] can be relative) against the CURRENT cwd, and then joins
           <exe>.pak onto it — so the ctor MUST still see the LAUNCH cwd.
           The chdir below (which only serves loose test files the cases
           open by bare name: img0.png, *.pref, tzdata.dat) therefore runs
           AFTER the construction, not before; chdir'ing first used to send
           "./tests/gui/gui_test.pak" to a nonexistent path and silently
           dropped the gui_test 0x7f package (whole CTS suites red with
           "resource not found"). */
        static bool sAppBooted = false;
        if (!sAppBooted) {
            new cdroid::App(argc, argv);
            sAppBooted = true;
        }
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
        /* Left results pane as its OWN system-layer window, and a registered
           WindowManager content frame between them (AOSP status-bar + WMS
           containing-frame policy — the pane is never covered, dimmed, or
           painted over by test satellites):
             pane Window  (TYPE_STATUS_BAR, x=0, w=PANEL_WIDTH)  = left strip
             contentFrame = display minus the pane frame          = right container
             stage Window (0,0,-1,-1 → resolves INTO the frame)  = test screen
           ORDER IS LOAD-BEARING (r2-critic GAP 1): the pane must exist (its
           height resolves against the UNSET frame = full display) BEFORE the
           frame is registered, and the frame must be registered BEFORE the
           stage's negative dims resolve. The stage ctor therefore sits BELOW
           this block — building it above resolves (0,0,-1,-1) against the
           unset frame and seeds the bare-mode stage full-display (the exact
           reversal failure the plan forbids).
           Extensibility (user directive): the frame is runtime-mutable and
           derived by per-edge trimming of the pane's frame, so a future
           "hide pane / right fills display" variant = pane INVISIBLE +
           setContentFrame(full display) + relayoutWindow per MATCH_PARENT
           window — mechanism already in place, driver deliberately not built
           (no dead code this round). Right-pane / top-bar variants change
           only the pane's geometry; the trim below follows any strip edge. */
        if(mBuildResultsUI){
            /* themeWindowAnimations=false (the 7-arg ctor): the themed flavor
               arms activity_open_enter — the exact first-case pump-starvation
               bug the stage's clearEnterTransition below documents. Belt and
               braces: those calls follow too. */
            mPane = new cdroid::Window(&cdroid::App::getInstance(), 0, 0, PANEL_WIDTH, -1,
                                       cdroid::Window::TYPE_STATUS_BAR, false);
            mPane->clearEnterTransition();
            mPane->setExitTransition(nullptr);
            /* Never takes window focus (AOSP status bar); still touchable
               inside its frame for manual suite inspection. */
            mPane->setFlags(cdroid::WindowManager::LayoutParams::FLAG_NOT_FOCUSABLE,
                            cdroid::WindowManager::LayoutParams::FLAG_NOT_FOCUSABLE);
            mPanel = new cdroid::LinearLayout(&cdroid::App::getInstance());
            mPanel->setOrientation(cdroid::LinearLayout::VERTICAL);
            /* FrameLayout-typed params: addView CLONES a foreign params type
               (viewgroup.cc addViewInner checkLayoutParams path) and drops
               the original — a bare ViewGroup::LayoutParams here leaked its
               24B in vg. The pane IS a FrameLayout (Window), so hand it the
               exact type it keeps. */
            mPane->addView(mPanel, new cdroid::FrameLayout::LayoutParams(-1, -1));
            /* Content frame = display minus the pane frame, as PER-EDGE
               trimming of the pane's bounding box (direction-agnostic: a
               left strip trims cf.left, a right strip trims cf.width, a top
               bar trims cf.top, a bottom bar trims cf.height — any strip
               variant needs only its pane geometry to change).
               Registered as a LIVE PROVIDER (user directive, rotation
               correctness): the derivation re-runs at every getContentFrame
               call against the CURRENT display size and the pane's CURRENT
               frame — a setDisplayRotation mid-run swaps Display::getSize
               and the frame follows automatically; a frozen Rect would go
               stale the moment the display config changed. */
            registerContentFrame();
        } /* else: no pane window, no registration — -ci keeps the full-display
             behavior of every seam, bit-identical (hard gate R1). */

        /* The single shared Window ("stage"). Tests add their views to its
           content area (see content()), not to the Window directly. -1/-1
           resolves against the registered content frame (full display when
           nothing is registered — see the pane block above and the Window
           ctor): visual mode = the right container, -ci = full display. */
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

        /* Root tree — the -ci shape BIT-IDENTICAL to the pre-pane harness
           (r2 finding): Window → LinearLayout(horizontal) → content(weight 1,
           index 0). In visual mode the stage frame already IS the right
           container (the cf registration above), so the content fills exactly
           it; the results pane lives in its own window, not in this tree. */
        cdroid::LinearLayout* root = new cdroid::LinearLayout(&cdroid::App::getInstance());
        root->setOrientation(cdroid::LinearLayout::HORIZONTAL);
        mContent = new cdroid::FrameLayout(&cdroid::App::getInstance());
        mContent->setBackgroundColor(0xFF23282E); // the "canvas": distinct from the dark panel
        root->addView(mContent, 0,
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
        /* FULL plan A (user order 1021: order-pollution eradication - the
           light reset left ~66 paired-pollution reds). Per-case fresh stage
           window. The earlier leak (~68MB/case, pak remapping) is under
           investigation - see the ZeroCopyZip probe. */
        GUIEnvironment*env = getInstance();
        if(env == nullptr || env->mBuildResultsUI || mStage == nullptr) return;
        pumpFor(20);            // drain the dying stage's pending messages
        cdroid::Window*old = mStage;
        mStage = nullptr;
        mContent = nullptr;
        mPanel = nullptr;
        old->close();           // removeWindow + lifecycle + posted delete
        env->buildStage();
        pumpFor(20);            // first traversal of the fresh stage
    }
    /* Light variant, revived for the results-pane (non-ci) mode. There the
       recycle above is skipped (the pane cannot follow a recycled window), so
       cross-case state survived: the 1128 bare-mode family - a touch-mode
       case (e.g. TextViewCts3.TextIsSelectableFocusAndOnClick enters touch
       mode and leaves it set) poisoned every later keyboard/focus case
       (requestFocus on focusable-not-in-touch-mode views fails; the 2-test
       repro: -ci 2/2 green, bare red). A fresh stage's AttachInfo is born
       mInTouchMode=false (view.cc AttachInfo ctor), so resetting just that
       flag through the sanctioned entry (never a bare flag write -
       ensureTouchMode also dispatches OnTouchModeChanged and restores
       default focus via leaveTouchMode) restores the fresh-stage initial
       state without killing the pane. */
    static void resetCaseLight(){
        if(mStage != nullptr) mStage->ensureTouchMode(false);
        /* The pane window keeps its own AttachInfo (per-window touch mode) —
           a stray in-strip pointer event flips it and the suite-list
           auto-follow dies, so the light reset covers BOTH windows. */
        if(mPane != nullptr) mPane->ensureTouchMode(false);
    }
    void TearDown()override{
        printf("GUIEnvironment TearDown\r\n");
        /* Fresh-activity parity (AOSP: a new Activity per test = fresh
         * observer): drop the shared stage observer's accumulated listeners
         * so a later suite's touch/focus/scroll transitions cannot invoke
         * this case's dead stack captures (cross-suite pollution crashes).
         * The pane window's observer is swept too (same rationale). */
        if (mStage != nullptr) {
            mStage->getViewTreeObserver()->clearAllListeners();
        }
        if (mPane != nullptr) {
            mPane->getViewTreeObserver()->clearAllListeners();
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
    /* True when the left results pane is built (bare / interactive runs);
       -ci runs false. recycleStage skips itself in this mode, so the per-case
       teardown falls back to resetCaseLight. */
    static bool isResultsUIMode(){
        GUIEnvironment*env = getInstance();
        return env != nullptr && env->mBuildResultsUI;
    }
    /* The one shared Window. */
    static cdroid::Window*stage(){
        return mStage;
    }
    /* The left results-pane WINDOW (nullptr in -ci). Never closed by the
       per-case sweep (system layer — the sweep is app-layer typed). */
    static cdroid::Window*paneWindow(){
        return mPane;
    }
    /* (Re)install the harness's live content-frame provider — display minus
       the pane's CURRENT frame, re-derived on every read (rotation-proof).
       buildStage calls it; a test that overrides the frame restores the
       harness state by calling it again. No-op when the pane does not exist
       (-ci): the frame stays cleared, full display everywhere. */
    static void registerContentFrame(){
        if(mPane == nullptr) return;
        cdroid::Window*pane = mPane;
        cdroid::WindowManager::getInstance().setContentFrame([pane](){
            cdroid::Point dsp;
            cdroid::WindowManager::getInstance().getDefaultDisplay().getSize(dsp);
            const cdroid::Rect pf = pane->mWindowFrame;
            cdroid::Rect cf = cdroid::Rect::Make(0, 0, dsp.x, dsp.y);
            if (pf.width > 0 && pf.height > 0) {
                if (pf.left <= 0 && pf.right() < dsp.x) {
                    cf.left = pf.right();          // left strip: shift origin
                    cf.width -= pf.right();        // AND shrink the SIZE (Rect
                }                                 // width is a size, not an
                else if (pf.right() >= dsp.x && pf.left > 0) {
                    cf.width = pf.left;            // right strip: width = gap
                }
                if (pf.top <= 0 && pf.bottom() < dsp.y) {
                    cf.top = pf.bottom();          // top bar: shift origin
                    cf.height -= pf.bottom();      // AND shrink the SIZE
                }
                else if (pf.bottom() >= dsp.y && pf.top > 0) {
                    cf.height = pf.top;            // bottom bar: height = gap
                }
            }
            return cf;
        });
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
