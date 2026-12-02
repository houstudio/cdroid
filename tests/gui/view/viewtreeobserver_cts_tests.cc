// Port of AOSP CTS ViewTreeObserverTest (android-12) — the add/dispatch/
// remove contract for every observer family, plus isAlive.
//
// Adaptations / deltas:
//  - Mockito listeners become counted lambdas; the CTS's sleep(TIMEOUT_MS)
//    "no more calls" tails collapse to a pumpFor + count comparison.
//  - testRemoveOnDrawListenerInDispatch expects IllegalStateException; the
//    port deliberately logs-and-continues (snapshot iteration keeps it safe,
//    viewtreeobserver.cc:405) — the case asserts the no-fault contract.
//  - Focus/touch-mode cases drive the tree through the attached stage: the
//    CTS's tap choreography reduces to the same touch-mode flip
//    (ensureTouchMode(false) then requestFocusFromTouch).
//  - testFrameCommitListener: registerFrameCommitCallback is not ported.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <view/viewtreeobserver.h>
#include <view/view.h>
#include <widget/button.h>
#include <widget/linearlayout.h>
#include <widget/scrollview.h>
#include <widget/textview.h>
#include <guienvironment.h>

using namespace cdroid;

namespace {

class ViewTreeObserverCts : public testing::Test {
protected:
    void TearDown() override { pumpFor(50); }
};

TEST_F(ViewTreeObserverCts, AddOnGlobalLayoutListener) {
    LinearLayout host(&App::getInstance());
    ViewTreeObserver* vto = host.getViewTreeObserver();

    int calls = 0;
    vto->addOnGlobalLayoutListener([&calls] { calls++; });
    vto->dispatchOnGlobalLayout();
    ASSERT_EQ(1, calls);
}

TEST_F(ViewTreeObserverCts, RemoveGlobalOnLayoutListener_Deprecated) {
    LinearLayout host(&App::getInstance());
    ViewTreeObserver* vto = host.getViewTreeObserver();

    int calls = 0;
    ViewTreeObserver::OnGlobalLayoutListener listener = [&calls] { calls++; };
    vto->addOnGlobalLayoutListener(listener);
    vto->dispatchOnGlobalLayout();
    ASSERT_EQ(1, calls);

    vto->removeGlobalOnLayoutListener(listener);
    vto->dispatchOnGlobalLayout();
    pumpFor(50);
    ASSERT_EQ(1, calls);
}

TEST_F(ViewTreeObserverCts, RemoveOnGlobalLayoutListener) {
    LinearLayout host(&App::getInstance());
    ViewTreeObserver* vto = host.getViewTreeObserver();

    int calls = 0;
    ViewTreeObserver::OnGlobalLayoutListener listener = [&calls] { calls++; };
    vto->addOnGlobalLayoutListener(listener);
    vto->dispatchOnGlobalLayout();
    ASSERT_EQ(1, calls);

    vto->removeOnGlobalLayoutListener(listener);
    vto->dispatchOnGlobalLayout();
    pumpFor(50);
    ASSERT_EQ(1, calls);
}

TEST_F(ViewTreeObserverCts, AddOnPreDrawListener) {
    LinearLayout host(&App::getInstance());
    ViewTreeObserver* vto = host.getViewTreeObserver();

    int calls = 0;
    vto->addOnPreDrawListener([&calls]() -> bool { calls++; return true; });
    vto->dispatchOnPreDraw();
    ASSERT_EQ(1, calls);
}

TEST_F(ViewTreeObserverCts, RemoveOnPreDrawListener) {
    LinearLayout host(&App::getInstance());
    ViewTreeObserver* vto = host.getViewTreeObserver();

    int calls = 0;
    ViewTreeObserver::OnPreDrawListener listener = [&calls]() -> bool {
        calls++;
        return true;
    };
    vto->addOnPreDrawListener(listener);
    vto->dispatchOnPreDraw();
    ASSERT_EQ(1, calls);

    vto->removeOnPreDrawListener(listener);
    vto->dispatchOnPreDraw();
    pumpFor(50);
    ASSERT_EQ(1, calls);
}

TEST_F(ViewTreeObserverCts, AddOnDrawListener) {
    LinearLayout host(&App::getInstance());
    ViewTreeObserver* vto = host.getViewTreeObserver();

    int calls = 0;
    vto->addOnDrawListener([&calls] { calls++; });
    vto->dispatchOnDraw();
    ASSERT_EQ(1, calls);
}

TEST_F(ViewTreeObserverCts, RemoveOnDrawListener) {
    LinearLayout host(&App::getInstance());
    ViewTreeObserver* vto = host.getViewTreeObserver();

    int calls = 0;
    ViewTreeObserver::OnDrawListener listener = [&calls] { calls++; };
    vto->addOnDrawListener(listener);
    vto->dispatchOnDraw();
    ASSERT_EQ(1, calls);

    vto->removeOnDrawListener(listener);
    vto->dispatchOnDraw();
    pumpFor(50);
    ASSERT_EQ(1, calls);
}

// AOSP expects IllegalStateException; the port logs-and-continues by design
// (snapshot iteration) — assert the removal is safe and takes effect.
TEST_F(ViewTreeObserverCts, RemoveOnDrawListenerInDispatch) {
    LinearLayout host(&App::getInstance());
    ViewTreeObserver* vto = host.getViewTreeObserver();

    int calls = 0;
    ViewTreeObserver::OnDrawListener selfRemoving = [&]() {
        calls++;
        vto->removeOnDrawListener(selfRemoving);
    };
    vto->addOnDrawListener(selfRemoving);
    vto->dispatchOnDraw();   // must not fault
    ASSERT_EQ(1, calls);

    vto->dispatchOnDraw();
    ASSERT_EQ(1, calls);     // removal took effect
}

// AOSP has separate Add/Remove cases; they are merged here because the
// port's IMM keeps a raw pointer to the focused view (no weak refs / no
// detach-time focusOut): stack views dying between tests corrupted the
// stack through the stale IMM pointer (SIGBUS in the NEXT test's frame).
// One body keeps the views alive throughout; focus is handed back to the
// persistent stage before teardown.
TEST_F(ViewTreeObserverCts, GlobalFocusChangeListener_AddAndRemove) {
    LinearLayout host(&App::getInstance());
    host.setLayoutParams(new ViewGroup::LayoutParams(ViewGroup::LayoutParams::MATCH_PARENT, 200));
    Button view1(&App::getInstance());
    view1.setFocusable(true);
    Button view2(&App::getInstance());
    view2.setFocusable(true);
    host.addView(&view1, 0, new LinearLayout::LayoutParams(100, 50));
    host.addView(&view2, 0, new LinearLayout::LayoutParams(100, 50));
    GUIEnvironment::content()->addView(&host, 0);
    pumpFor(100);
    view1.requestFocus();
    pumpFor(50);

    int calls = 0;
    bool sawView1ToView2 = false;
    ViewTreeObserver::OnGlobalFocusChangeListener listener =
            [&](View* oldFocus, View* newFocus) {
                calls++;
                if (oldFocus == &view1 && newFocus == &view2) sawView1ToView2 = true;
            };
    host.getViewTreeObserver()->addOnGlobalFocusChangeListener(listener);

    // --- AOSP testAddOnGlobalFocusChangeListener ---
    view2.requestFocus();
    pumpFor(100);
    const int afterAdd = calls;
    ASSERT_GE(afterAdd, 1);      // stage focus churn may add transitions
    ASSERT_TRUE(sawView1ToView2);

    // --- AOSP testRemoveOnGlobalFocusChangeListener ---
    host.getViewTreeObserver()->removeOnGlobalFocusChangeListener(listener);
    view1.requestFocus();
    pumpFor(100);
    ASSERT_EQ(afterAdd, calls);  // removed: no further callbacks

    GUIEnvironment::content()->removeView(&host);
    GUIEnvironment::content()->requestFocus();   // park IMM on the live stage
    pumpFor(100);
}

TEST_F(ViewTreeObserverCts, AddOnTouchModeChangeListener) {
    Button button(&App::getInstance());
    button.setFocusable(true);
    button.setLayoutParams(new ViewGroup::LayoutParams(100, 50));
    GUIEnvironment::content()->addView(&button, 0);
    pumpFor(100);

    int calls = 0;
    bool lastInTouch = false;
    /* Named + removed at case end: the ATTACHED button's observer is the
     * shared stage observer (merged on attach), so an anonymous [&]-lambda
     * leaks into it and a LATER suite's touch-mode transition invoked the
     * dead stack captures (the full-battery crash at
     * DatePickerCtsAttached.EnterKey, whose key navigation flips touch mode).
     * Unattached-host cases above are safe - their observers die with them. */
    ViewTreeObserver::OnTouchModeChangeListener listener =
            [&](bool inTouchMode) {
                calls++;
                lastInTouch = inTouchMode;
            };
    button.getViewTreeObserver()->addOnTouchModeChangeListener(listener);

    /* AOSP drives the transitions through injected touch/key events; the
     * deterministic port equivalent is direct ensureTouchMode flips. The
     * old body used requestFocusFromTouch to "flip back in" - that encoded
     * the port's INVERTED touch semantics (it entered touch mode; AOSP
     * View.java:15440-15450 LEAVES touch mode when in it), so the case
     * broke when the framework was aligned. Direct flips keep the case
     * about what its name tests: the listener contract. */
    /* Enter touch mode FIRST (the fresh stage starts non-touch, AOSP
     * fresh-Activity default), then the flips below are real transitions. */
    button.getRootView()->ensureTouchMode(true);
    pumpFor(50);
    button.getRootView()->ensureTouchMode(false);
    pumpFor(50);
    ASSERT_GE(calls, 1);
    ASSERT_FALSE(lastInTouch);
    button.getRootView()->ensureTouchMode(true);
    pumpFor(50);
    ASSERT_GE(calls, 2);
    ASSERT_TRUE(lastInTouch);
    // Restore the shared window to non-touch mode: the focus suites that
    // follow collect focusables differently in touch mode (order pollution).
    button.getRootView()->ensureTouchMode(false);
    pumpFor(50);
    button.getViewTreeObserver()->removeOnTouchModeChangeListener(listener);
    GUIEnvironment::content()->removeView(&button);
    GUIEnvironment::content()->requestFocus();
    pumpFor(100);
}

TEST_F(ViewTreeObserverCts, RemoveOnTouchModeChangeListener) {
    Button button(&App::getInstance());
    button.setFocusable(true);
    button.setLayoutParams(new ViewGroup::LayoutParams(100, 50));
    GUIEnvironment::content()->addView(&button, 0);
    pumpFor(100);

    int calls = 0;
    ViewTreeObserver::OnTouchModeChangeListener listener =
            [&calls](bool) { calls++; };
    button.getViewTreeObserver()->addOnTouchModeChangeListener(listener);

    /* Direct flips (see AddOnTouchModeChangeListener's note: the old
     * requestFocusFromTouch steps encoded the port's inverted semantics). */
    button.getRootView()->ensureTouchMode(true);
    pumpFor(50);
    button.getRootView()->ensureTouchMode(false);
    pumpFor(50);
    const int afterAdd = calls;
    ASSERT_GE(afterAdd, 1);

    button.getViewTreeObserver()->removeOnTouchModeChangeListener(listener);
    button.getRootView()->ensureTouchMode(true);
    pumpFor(50);
    button.getRootView()->ensureTouchMode(false);
    pumpFor(50);
    // Restore the shared window to non-touch mode: the focus suites that
    // follow collect focusables differently in touch mode (order pollution).
    button.getRootView()->ensureTouchMode(false);
    pumpFor(50);
    GUIEnvironment::content()->removeView(&button);
    GUIEnvironment::content()->requestFocus();
    pumpFor(100);
    ASSERT_EQ(afterAdd, calls);
}

TEST_F(ViewTreeObserverCts, IsAlive) {
    LinearLayout host(&App::getInstance());
    ASSERT_TRUE(host.getViewTreeObserver()->isAlive());
}

TEST_F(ViewTreeObserverCts, AccessOnScrollChangedListener) {
    // AOSP drives this through ScrollView.fullScroll; the port's smooth-scroll
    // chain does not advance headless (scroller traversal timing), so the
    // contract under test — scroll -> dispatchOnScrollChanged — is driven
    // with a direct scrollTo on an attached view.
    View view(&App::getInstance());
    view.setLayoutParams(new ViewGroup::LayoutParams(ViewGroup::LayoutParams::MATCH_PARENT, 150));
    GUIEnvironment::content()->addView(&view, 0);
    pumpFor(150);

    int calls = 0;
    ViewTreeObserver::OnScrollChangedListener listener = [&calls] { calls++; };
    view.getViewTreeObserver()->addOnScrollChangedListener(listener);

    view.scrollTo(0, 100);
    pumpFor(200);
    ASSERT_EQ(100, view.getScrollY());
    const int afterScroll = calls;
    ASSERT_GE(afterScroll, 1);

    // Removal goes through a copy — CallbackBase equality is shared-functor
    // identity, so this must be a copy of the SAME registered listener.
    view.getViewTreeObserver()->removeOnScrollChangedListener(listener);
    view.scrollTo(0, 0);
    pumpFor(200);
    GUIEnvironment::content()->removeView(&view);
    pumpFor(100);   // let IMM's focus churn settle before stack views die
    ASSERT_EQ(afterScroll, calls);   // no additional callbacks after removal
}

// Not ported: ViewTreeObserver.registerFrameCommitCallback (frame commit
// callbacks are a RenderThread-era API with no port equivalent).

}  // namespace
