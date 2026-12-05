// Port of AOSP CTS ViewTest — true-gap wave, batch 4/4 (the stride-4 slice
// of the PORTABLE ledger, /tmp/viewtest-truegap.md: setScrollIndicators,
// getGlobalVisibleRectPoint, hasWindowFocus, setAllowClickWhenDisabled,
// addTouchables, windowFocusChanged, onHoverEvent).
// Source: cts/tests/tests/view/src/android/view/cts/ViewTest.java (android-12).
// Each case was missing from view_cts_tests.cc (ViewCtsTest) or covered only
// one arm; headers cite the CTS method and every adaptation.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <guienvironment.h>
using namespace cdroid;

namespace {
// CTS MockView::hasCalledOnTouchEvent: count onTouchEvent deliveries.
class ProbeTouchCountView : public View {
public:
    explicit ProbeTouchCountView(Context* c) : View(c) {}
    int touchCalls() const { return mTouchCalls; }
protected:
    bool onTouchEvent(MotionEvent& e) override { mTouchCalls++; return View::onTouchEvent(e); }
private:
    int mTouchCalls = 0;
};
// hasWindowFocus is protected in the port (@hide-level, same as AOSP);
// expose it and count the window-focus dispatch/hook pair (CTS MockView's
// mOnWindowFocusChanged/mDispatchWindowFocusChanged flags).
class ProbeWindowFocusView : public View {
public:
    explicit ProbeWindowFocusView(Context* c) : View(c) {}
    bool windowFocus() const { return hasWindowFocus(); }
    int dispatchCalls() const { return mDispatchCalls; }
    int onChangeCalls() const { return mOnChangeCalls; }
protected:
    void dispatchWindowFocusChanged(bool hasFocus) override {
        mDispatchCalls++;
        View::dispatchWindowFocusChanged(hasFocus);
    }
    void onWindowFocusChanged(bool hasFocus) override {
        mOnChangeCalls++;
        View::onWindowFocusChanged(hasFocus);
    }
private:
    int mDispatchCalls = 0;
    int mOnChangeCalls = 0;
};
// onHoverEvent is protected in the port (public in AOSP) — expose the face.
class ProbeHoverFaceView : public View {
public:
    explicit ProbeHoverFaceView(Context* c) : View(c) {}
    bool hoverEvent(MotionEvent& e) { return onHoverEvent(e); }
};
}  // namespace

class ViewTestGap4 : public testing::Test {
protected:
    Context* mCtx = &App::getInstance();
};

// CTS testSetScrollIndicators (L371-389): the two-arg (indicators, mask)
// merge forms. The one-arg set/get arms live in ViewCtsTest.scrollIndicators
// and .scrollIndicatorsMasked; the mask-merge oracle is new here.
TEST_F(ViewTestGap4, setScrollIndicators) {
    View v(mCtx);

    v.setScrollIndicators(0);
    EXPECT_EQ(0, v.getScrollIndicators());

    v.setScrollIndicators(View::SCROLL_INDICATOR_LEFT | View::SCROLL_INDICATOR_RIGHT);
    EXPECT_EQ(View::SCROLL_INDICATOR_LEFT | View::SCROLL_INDICATOR_RIGHT,
              v.getScrollIndicators());

    // (TOP, TOP): merge — the unmasked LEFT|RIGHT survives, TOP is set.
    v.setScrollIndicators(View::SCROLL_INDICATOR_TOP, View::SCROLL_INDICATOR_TOP);
    EXPECT_EQ(View::SCROLL_INDICATOR_LEFT | View::SCROLL_INDICATOR_RIGHT
                    | View::SCROLL_INDICATOR_TOP, v.getScrollIndicators());

    // (0, current): clears exactly the current indicator set.
    v.setScrollIndicators(0, v.getScrollIndicators());
    EXPECT_EQ(0, v.getScrollIndicators());
}

// CTS testGetGlobalVisibleRectPoint (L987-1033): the child's rect/point
// equal the parent's; degenerate (0 / negative) sizes read false; a sane
// size recovers. CTS drives the XML-sized mock_view inside viewlayout_root
// and re-sizes it to display-halved bounds at the end; the port drives a
// plain child of the host Window with fixed 200x150 (fits every test
// display) — same oracle arithmetic. Port Rect is (left, top, width,
// height), so CTS's "left + width == right" becomes width equality. The
// host Window is a FrameLayout and measures through measureChildWithMargins,
// so the re-sizing params are FrameLayout::LayoutParams (a MarginLayoutParams
// subtype, mirroring CTS's LinearLayout.LayoutParams).
TEST_F(ViewTestGap4, getGlobalVisibleRectPoint) {
    Window* host = new Window(&App::getInstance(), 0, 0, -1, -1);
    View v(mCtx);
    v.setLayoutParams(new FrameLayout::LayoutParams(200, 150));
    host->addView(&v);
    pumpUntilIdle(200);

    Rect rect;
    Point point;
    ASSERT_TRUE(v.getGlobalVisibleRect(rect, &point));
    Rect rcParent;
    Point ptParent;
    ASSERT_TRUE(host->getGlobalVisibleRect(rcParent, &ptParent));
    EXPECT_EQ(rcParent.left, rect.left);
    EXPECT_EQ(rcParent.top, rect.top);
    EXPECT_EQ(v.getWidth(), rect.width);
    EXPECT_EQ(v.getHeight(), rect.height);
    EXPECT_EQ(ptParent.x, point.x);
    EXPECT_EQ(ptParent.y, point.y);

    // width is 0
    v.setLayoutParams(new FrameLayout::LayoutParams(0, 300));
    pumpUntilIdle(200);
    EXPECT_FALSE(v.getGlobalVisibleRect(rect, &point));

    // height is -10
    v.setLayoutParams(new FrameLayout::LayoutParams(200, -10));
    pumpUntilIdle(200);
    EXPECT_FALSE(v.getGlobalVisibleRect(rect, &point));

    // sane size again: rect/point re-equal the parent's
    v.setLayoutParams(new FrameLayout::LayoutParams(200, 150));
    pumpUntilIdle(200);
    ASSERT_TRUE(v.getGlobalVisibleRect(rect, &point));
    EXPECT_EQ(rcParent.left, rect.left);
    EXPECT_EQ(rcParent.top, rect.top);
    EXPECT_EQ(200, rect.width);
    EXPECT_EQ(150, rect.height);
    EXPECT_EQ(ptParent.x, point.x);
    EXPECT_EQ(ptParent.y, point.y);
    host->removeView(&v);
}

// CTS testHasWindowFocus (L2334-2345): detached false (mAttachInfo null);
// attached true once the window activates. PollingCheck.waitFor becomes
// pumpUntilIdle; the accessor rides the probe (protected in the port).
TEST_F(ViewTestGap4, hasWindowFocus) {
    ProbeWindowFocusView v(mCtx);
    // mAttachInfo is null
    EXPECT_FALSE(v.windowFocus());

    // mAttachInfo is not null: fresh window holds focus after activation
    Window* host = new Window(&App::getInstance(), 0, 0, -1, -1);
    host->addView(&v);
    pumpUntilIdle(300);
    EXPECT_TRUE(v.windowFocus());
    host->removeView(&v);
}

// CTS testSetAllowClickWhenDisabled (L2489-2547). CTS taps the attached
// mock_view at its screen center and uses Mockito verification; the port
// attaches a counting probe to a fresh Window and dispatches DOWN/UP at the
// same computed center, with the mock replaced by a click counter. The
// performClick-allowed arm is ViewCtsTest.allowClickWhenDisabled; this case
// carries the default-blocked arm plus the end-to-end allowed tap.
TEST_F(ViewTestGap4, setAllowClickWhenDisabled) {
    Window* host = new Window(&App::getInstance(), 0, 0, -1, -1);
    ProbeTouchCountView v(mCtx);
    v.setClickable(true);
    v.setEnabled(false);
    int clicks = 0;
    v.setOnClickListener([&](View&) { clicks++; return true; });
    host->addView(&v);
    pumpUntilIdle(200);

    int xy[2] = {0, 0};
    v.getLocationOnScreen(xy);
    const float x = xy[0] + v.getWidth() / 2.0f;
    const float y = xy[1] + v.getHeight() / 2.0f;

    // Default: a disabled view still consumes the touch (onTouchEvent ran)
    // but never clicks.
    EXPECT_EQ(0, v.touchCalls());
    nsecs_t now = SystemClock::uptimeMillis();
    MotionEvent* down = MotionEvent::obtain(now, now, MotionEvent::ACTION_DOWN,
            x, y, 0);
    now = SystemClock::uptimeMillis();
    MotionEvent* up = MotionEvent::obtain(now, now, MotionEvent::ACTION_UP,
            x, y, 0);
    v.dispatchTouchEvent(*down);
    v.dispatchTouchEvent(*up);
    delete down;
    delete up;
    pumpUntilIdle(200);
    EXPECT_GE(v.touchCalls(), 1);   // CTS: hasCalledOnTouchEvent()
    EXPECT_EQ(0, clicks);           // CTS: verifyNoMoreInteractions(listener)

    // With the flag: the same tap pair clicks exactly once.
    v.setAllowClickWhenDisabled(true);
    now = SystemClock::uptimeMillis();
    down = MotionEvent::obtain(now, now, MotionEvent::ACTION_DOWN, x, y, 0);
    now = SystemClock::uptimeMillis();
    up = MotionEvent::obtain(now, now, MotionEvent::ACTION_UP, x, y, 0);
    v.dispatchTouchEvent(*down);
    v.dispatchTouchEvent(*up);
    delete down;
    delete up;
    pumpUntilIdle(200);
    EXPECT_EQ(1, clicks);           // CTS: verify(listener, times(1)).onClick
    host->removeView(&v);
}

// CTS testAddTouchables (L2548-2574): plain contributes 0; clickable
// collects itself; a disabled clickable contributes 0 again (and disabling
// does not clear CLICKABLE). The plain-0 arm is ViewCtsTest.touchables; the
// clickable/disabled arms are new. The addTouchables(null) NPE arm is
// inexpressible under std::vector& (a null reference is UB) — same posture
// as ViewCtsTest's getHitRect null-form skip.
TEST_F(ViewTestGap4, addTouchables) {
    View v(mCtx);
    std::vector<View*> result;
    EXPECT_EQ(0u, result.size());

    v.addTouchables(result);
    EXPECT_EQ(0u, result.size());

    v.setClickable(true);
    v.addTouchables(result);
    EXPECT_EQ(1u, result.size());
    EXPECT_EQ(&v, result[0]);

    result.clear();
    v.setEnabled(false);
    EXPECT_TRUE(v.isClickable());
    v.addTouchables(result);
    EXPECT_EQ(0u, result.size());
}

// CTS testWindowFocusChanged (L3586-3612): both the dispatch and the hook
// fire when the window gains focus on attach (CTS then reset()s the flags
// and launches a second activity to steal focus and fires the pair again).
// The focus-steal arm needs a multi-window activity driver the port's
// headless WindowManager does not expose (the loss dispatch rides window
// removal/destroy, not a child-level API) — gain arm carries the case,
// loss arm recorded in the ledger as the focus-steal family.
TEST_F(ViewTestGap4, windowFocusChanged) {
    Window* host = new Window(&App::getInstance(), 0, 0, -1, -1);
    ProbeWindowFocusView v(mCtx);
    host->addView(&v);
    pumpUntilIdle(300);

    // Wait until the window has been focused (activation dispatched).
    EXPECT_TRUE(v.windowFocus());
    EXPECT_GE(v.dispatchCalls(), 1);   // CTS: hasCalledDispatchWindowFocusChanged
    EXPECT_GE(v.onChangeCalls(), 1);   // CTS: hasCalledOnWindowFocusChanged
    host->removeView(&v);
}

// CTS testOnHoverEvent (L5357-5406): the hover state machine driven by
// direct onHoverEvent calls — a non-clickable view never hovers; a
// clickable one hovers on ENTER and clears on EXIT; an EXIT delivered after
// setEnabled(false) still clears (isHovered keeps the branch alive when
// isHoverable() goes false while disabled). Event timings (ENTER at
// downTime, EXIT at downTime+10) mirror the CTS.
TEST_F(ViewTestGap4, onHoverEvent) {
    ProbeHoverFaceView v(mCtx);
    const nsecs_t downTime = SystemClock::uptimeMillis();

    // Preconditions.
    EXPECT_FALSE(v.isHovered());
    EXPECT_FALSE(v.isClickable());
    EXPECT_TRUE(v.isEnabled());

    // ENTER/EXIT pair on a non-clickable view.
    MotionEvent* e = MotionEvent::obtain(downTime, downTime,
            MotionEvent::ACTION_HOVER_ENTER, 0, 0, 0);
    v.hoverEvent(*e);
    delete e;
    EXPECT_FALSE(v.isHovered());
    e = MotionEvent::obtain(downTime, downTime + 10,
            MotionEvent::ACTION_HOVER_EXIT, 0, 0, 0);
    v.hoverEvent(*e);
    delete e;
    EXPECT_FALSE(v.isHovered());

    // ENTER/EXIT pair on a clickable view.
    v.setClickable(true);
    e = MotionEvent::obtain(downTime, downTime,
            MotionEvent::ACTION_HOVER_ENTER, 0, 0, 0);
    v.hoverEvent(*e);
    delete e;
    EXPECT_TRUE(v.isHovered());
    e = MotionEvent::obtain(downTime, downTime + 10,
            MotionEvent::ACTION_HOVER_EXIT, 0, 0, 0);
    v.hoverEvent(*e);
    delete e;
    EXPECT_FALSE(v.isHovered());

    // ENTER, then disable the view, then EXIT.
    e = MotionEvent::obtain(downTime, downTime,
            MotionEvent::ACTION_HOVER_ENTER, 0, 0, 0);
    v.hoverEvent(*e);
    delete e;
    EXPECT_TRUE(v.isHovered());
    v.setEnabled(false);
    e = MotionEvent::obtain(downTime, downTime + 10,
            MotionEvent::ACTION_HOVER_EXIT, 0, 0, 0);
    v.hoverEvent(*e);
    delete e;
    EXPECT_FALSE(v.isHovered());
}
