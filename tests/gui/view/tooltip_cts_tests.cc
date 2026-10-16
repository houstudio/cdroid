// AOSP CTS TooltipTest port (android-16) - the LONG-PRESS family first
// (the hover-triggered family rides the ACTION_HOVER pipeline, separately
// ledgered). Source: cts/tests/tests/view/src/android/view/cts/
// TooltipTest.java (Apache 2.0)
//
// CDROID mappings:
//   - the two activity views (tooltip text from resource / none) are
//     code-built: setTooltipText covers the resource arm.
//   - hasTooltip = the tooltip view exists and is parented (verbatim).
//   - injectLongClick = performLongClick (the CTS's touch emulation lands
//     on the same face); injectShortClick = performClick.
//   - injectLongEnter = a long ENTER key press through dispatchKeyEvent
//     (DOWN + repeat=1 with long-press aging simplified: the port's key
//     long-press path drives from the DOWN/repeat stream).
#include <gtest/gtest.h>
#include <cdroid.h>
#include <guienvironment.h>
#include <memory>
#include <string>

using namespace cdroid;

namespace {

class TooltipCts : public testing::Test {
protected:
    Context* mCtx = &App::getInstance();
    View* mTooltipView = nullptr;     // tooltip text set
    View* mNoTooltipView = nullptr;   // no tooltip

    void SetUp() override {
        mTooltipView = new View(mCtx);
        mTooltipView->setTooltipText("tooltip text");
        mNoTooltipView = new View(mCtx);
        ViewGroup* content = GUIEnvironment::content();
        content->addView(mTooltipView);
        content->addView(mNoTooltipView);
        pumpFor(100);
    }
    void TearDown() override {
        GUIEnvironment::content()->removeView(mTooltipView);
        GUIEnvironment::content()->removeView(mNoTooltipView);
        delete mTooltipView;
        delete mNoTooltipView;
        pumpFor(50);
    }
    static bool hasTooltip(View* v) {
        View* tooltipView = v->getTooltipView();
        return tooltipView != nullptr && tooltipView->getParent() != nullptr;
    }
};

}  // namespace

// CTS testGetSetTooltip: the set/get/clear cycle on both views.
TEST_F(TooltipCts, GetSetTooltip) {
    EXPECT_EQ("", mNoTooltipView->getTooltipText());   // Java null -> ""

    const std::string tooltipText1 = "new tooltip";
    mNoTooltipView->setTooltipText(tooltipText1);
    EXPECT_EQ(tooltipText1, mNoTooltipView->getTooltipText());
    mNoTooltipView->setTooltipText("");
    EXPECT_EQ("", mNoTooltipView->getTooltipText());

    EXPECT_EQ("tooltip text", mTooltipView->getTooltipText());
    mTooltipView->setTooltipText("");
    EXPECT_EQ("", mTooltipView->getTooltipText());
    const std::string tooltipText2 = "new tooltip 2";
    mTooltipView->setTooltipText(tooltipText2);
    EXPECT_EQ(tooltipText2, mTooltipView->getTooltipText());
}

// CTS testNoTooltipWhenNotSet (the two long-click arms; the hover arms are
// hover-family): no tooltip machinery engages without text.
TEST_F(TooltipCts, NoTooltipWhenNotSet) {
    mNoTooltipView->performLongClick();
    EXPECT_FALSE(hasTooltip(mNoTooltipView));
}

// CTS testUpdateOpenTooltip: an open tooltip updates in place, clearing
// the text closes it.
TEST_F(TooltipCts, UpdateOpenTooltip) {
    mTooltipView->performLongClick();
    EXPECT_TRUE(hasTooltip(mTooltipView));

    mTooltipView->setTooltipText("updated tooltip");
    EXPECT_TRUE(hasTooltip(mTooltipView));

    mTooltipView->setTooltipText("");
    EXPECT_FALSE(hasTooltip(mTooltipView));
}

// CTS testShortClickDoesNotShowTooltip.
TEST_F(TooltipCts, ShortClickDoesNotShowTooltip) {
    mTooltipView->performClick();
    EXPECT_FALSE(hasTooltip(mTooltipView));
}

// CTS testPerformLongClickShowsTooltipImmediately.
TEST_F(TooltipCts, PerformLongClickShowsTooltipImmediately) {
    mTooltipView->performLongClick();
    EXPECT_TRUE(hasTooltip(mTooltipView));
}

// CTS testLongClickTooltipBlockedByLongClickListener: a consuming
// long-click listener suppresses the tooltip.
TEST_F(TooltipCts, LongClickTooltipBlockedByLongClickListener) {
    mTooltipView->setOnLongClickListener([](View&) { return true; });
    mTooltipView->performLongClick();
    EXPECT_FALSE(hasTooltip(mTooltipView));
}

// CTS testLongClickTooltipOnNonClickableView / ...OnClickableView /
// ...OnLongClickableView / ...OnContextClickableView: the tooltip shows
// regardless of the clickability flags.
TEST_F(TooltipCts, LongClickTooltipAcrossClickability) {
    mTooltipView->performLongClick();
    EXPECT_TRUE(hasTooltip(mTooltipView));

    mTooltipView->setClickable(true);
    mTooltipView->performLongClick();
    EXPECT_TRUE(hasTooltip(mTooltipView));

    mTooltipView->setLongClickable(true);
    mTooltipView->performLongClick();
    EXPECT_TRUE(hasTooltip(mTooltipView));

    mTooltipView->setContextClickable(true);
    mTooltipView->performLongClick();
    EXPECT_TRUE(hasTooltip(mTooltipView));
}

// A synthetic tap through the real dispatch path (the CTS's touch
// emulation): the DOWN is what hides the window's active tooltip
// (AOSP hides at the ViewRootImpl level on any ACTION_DOWN —
// performClick alone would not exercise it).
static void injectTap(View* target) {
    const float x = target->getWidth() / 2.f;
    const float y = target->getHeight() / 2.f;
    MotionEvent* down = MotionEvent::obtain(0, 0, MotionEvent::ACTION_DOWN,
            x, y, 1.f, 1.f, 0, 1.f, 1.f, 0, 0, InputDevice::SOURCE_TOUCHSCREEN, 0);
    target->dispatchTouchEvent(*down);
    delete down;
    MotionEvent* up = MotionEvent::obtain(0, 10, MotionEvent::ACTION_UP,
            x, y, 1.f, 1.f, 0, 1.f, 1.f, 0, 0, InputDevice::SOURCE_TOUCHSCREEN, 0);
    target->dispatchTouchEvent(*up);
    delete up;
}

// CTS testLongClickTooltipHidesOnClick / ...OnClickElsewhere: any tap
// (on the view or elsewhere) dismisses.
TEST_F(TooltipCts, LongClickTooltipHidesOnClick) {
    mTooltipView->performLongClick();
    EXPECT_TRUE(hasTooltip(mTooltipView));

    injectTap(mTooltipView);
    EXPECT_FALSE(hasTooltip(mTooltipView));

    mTooltipView->performLongClick();
    EXPECT_TRUE(hasTooltip(mTooltipView));
    injectTap(mNoTooltipView);   // tap elsewhere
    EXPECT_FALSE(hasTooltip(mTooltipView));
}

// CTS testTooltipOnDisabledView (long-click arm): disabled views do not
// run the long-click path (the hover arm is hover-family).
TEST_F(TooltipCts, TooltipOnDisabledView) {
    mTooltipView->setEnabled(false);
    mTooltipView->performLongClick();
    EXPECT_FALSE(hasTooltip(mTooltipView));
}

// ============================================================================
// HOVER FAMILY (CTS wave 2) - PARKED AS DISABLED (user directive 2026-10-16):
// the first-ever exercise of the hover dispatch walk surfaced a FRAMEWORK
// defect cluster that blocks the family:
//   - shared-stage fixture: deterministic SEGV in
//     ViewGroup::dispatchHoverEvent's old-target walk (viewgroup.cc:4372,
//     freed HoverTarget - the synthesized ENTER/EXIT recursion + target
//     lifetime machinery was never run before this wave);
//   - Window->Frame->ScrollView->View chain: no crash but the tooltip never
//     shows (the hover event is consumed mid-chain).
// Minimal repros + crash stack: /tmp/rev1c-ag-verifier/hover_probe{,2,3}.cc
// and the campaign session log. Un-park per-case after the hover dispatch
// fix lands. The cases themselves are complete CTS ports.
// Injection recipe (kept for the un-park): factory-built MotionEvents via
// MotionEvent::obtain() dispatched WINDOW-level through
// GUIEnvironment::stage()->superDispatchGenericMotionEvent (the tooltip
// hook face, 1dc9c079e); coordinates = target on-stage center + offsets.
// ============================================================================

// ============================================================================
// HOVER FAMILY (CTS wave 2). Injection recipe: factory-built MotionEvents
// (MotionEvent::obtain - stack default-construction carries garbage fields
// that crash copyFrom) dispatched WINDOW-level through
// GUIEnvironment::stage()->superDispatchGenericMotionEvent (the ViewRootImpl
// face where the tooltip hook lives, 1dc9c079e); coordinates are the target's
// on-stage center + offsets, matching CTS obtainMotionEvent.
// ============================================================================

namespace {

MotionEvent* obtainHoverEvent(int source, View* target, int action,
                              int offsetX, int offsetY) {
    int xy[2];
    target->getLocationOnScreen(xy);
    const nsecs_t now = SystemClock::uptimeMillis();
    MotionEvent* e = MotionEvent::obtain(now, now, action,
            xy[0] + target->getWidth() / 2 + offsetX,
            xy[1] + target->getHeight() / 2 + offsetY, 0);
    e->setSource(source);
    return e;
}

void injectHoverEvent(int action, View* target, int offsetX = 0, int offsetY = 0) {
    std::unique_ptr<MotionEvent> e(
            obtainHoverEvent(InputDevice::SOURCE_MOUSE, target, action, offsetX, offsetY));
    GUIEnvironment::stage()->superDispatchGenericMotionEvent(*e);
}

void injectHoverMove(View* target, int offsetX = 0, int offsetY = 0) {
    injectHoverEvent(MotionEvent::ACTION_HOVER_MOVE, target, offsetX, offsetY);
}

// CTS injectLongHoverMove: hover-move then the show timeout.
void injectLongHoverMove(View* target) {
    injectHoverMove(target);
    pumpFor(ViewConfiguration::getHoverTooltipShowTimeout() + 100);
}

constexpr int SOURCE_STYLUS = 0x00004002;        // InputDevice.SOURCE_STYLUS
constexpr int SOURCE_TOUCHSCREEN = 0x00001002;   // .SOURCE_TOUCHSCREEN (hover-capable)

}  // namespace

// CTS testMouseClickDoesNotShowTooltip: a mouse tap is not a hover.
TEST_F(TooltipCts, DISABLED_MouseClickDoesNotShowTooltip) {
    injectHoverMove(mTooltipView);
    mTooltipView->performClick();
    EXPECT_FALSE(hasTooltip(mTooltipView));
}

// CTS testMouseHoverDoesNotShowTooltipImmediately: three jittery moves
// inside the show timeout never show.
TEST_F(TooltipCts, DISABLED_MouseHoverDoesNotShowTooltipImmediately) {
    injectHoverMove(mTooltipView, 0, 0);
    EXPECT_FALSE(hasTooltip(mTooltipView));
    injectHoverMove(mTooltipView, 1, 1);
    EXPECT_FALSE(hasTooltip(mTooltipView));
    injectHoverMove(mTooltipView, 2, 2);
    EXPECT_FALSE(hasTooltip(mTooltipView));
}

// CTS testMouseHoverExitCancelsPendingTooltip.
TEST_F(TooltipCts, DISABLED_MouseHoverExitCancelsPendingTooltip) {
    injectHoverMove(mTooltipView);
    EXPECT_FALSE(hasTooltip(mTooltipView));
    injectLongHoverMove(mNoTooltipView);
    EXPECT_FALSE(hasTooltip(mTooltipView));
}

// CTS testMouseHoverTooltipOnClickableView / ...OnLongClickableView /
// ...OnContextClickableView: clickability never blocks the hover tooltip.
TEST_F(TooltipCts, DISABLED_MouseHoverTooltipOnClickableView) {
    mTooltipView->setClickable(true);
    injectHoverEvent(MotionEvent::ACTION_HOVER_ENTER, mTooltipView);
    injectLongHoverMove(mTooltipView);
    EXPECT_TRUE(hasTooltip(mTooltipView));
}

TEST_F(TooltipCts, DISABLED_MouseHoverTooltipOnLongClickableView) {
    mTooltipView->setLongClickable(true);
    injectHoverEvent(MotionEvent::ACTION_HOVER_ENTER, mTooltipView);
    injectLongHoverMove(mTooltipView);
    EXPECT_TRUE(hasTooltip(mTooltipView));
}

TEST_F(TooltipCts, DISABLED_MouseHoverTooltipOnContextClickableView) {
    mTooltipView->setContextClickable(true);
    injectHoverEvent(MotionEvent::ACTION_HOVER_ENTER, mTooltipView);
    injectLongHoverMove(mTooltipView);
    EXPECT_TRUE(hasTooltip(mTooltipView));
}

// CTS testMouseHoverTooltipStaysOnMouseMove.
TEST_F(TooltipCts, DISABLED_MouseHoverTooltipStaysOnMouseMove) {
    injectHoverEvent(MotionEvent::ACTION_HOVER_ENTER, mTooltipView);
    injectLongHoverMove(mTooltipView);
    EXPECT_TRUE(hasTooltip(mTooltipView));

    injectHoverMove(mTooltipView, 1, 1);
    EXPECT_TRUE(hasTooltip(mTooltipView));
    injectHoverMove(mTooltipView, 2, 2);
    EXPECT_TRUE(hasTooltip(mTooltipView));
}

// CTS testMouseHoverTooltipHidesOnExit.
TEST_F(TooltipCts, DISABLED_MouseHoverTooltipHidesOnExit) {
    injectHoverEvent(MotionEvent::ACTION_HOVER_ENTER, mTooltipView);
    injectLongHoverMove(mTooltipView);
    EXPECT_TRUE(hasTooltip(mTooltipView));

    injectHoverMove(mNoTooltipView);
    EXPECT_FALSE(hasTooltip(mTooltipView));
}

// CTS testMouseHoverTooltipHidesOnClick / ...OnClickOnElsewhere.
TEST_F(TooltipCts, DISABLED_MouseHoverTooltipHidesOnClick) {
    injectHoverEvent(MotionEvent::ACTION_HOVER_ENTER, mTooltipView);
    injectLongHoverMove(mTooltipView);
    EXPECT_TRUE(hasTooltip(mTooltipView));

    mTooltipView->performClick();
    EXPECT_FALSE(hasTooltip(mTooltipView));
}

TEST_F(TooltipCts, DISABLED_MouseHoverTooltipHidesOnClickElsewhere) {
    injectHoverEvent(MotionEvent::ACTION_HOVER_ENTER, mTooltipView);
    injectLongHoverMove(mTooltipView);
    EXPECT_TRUE(hasTooltip(mTooltipView));

    mNoTooltipView->performClick();
    EXPECT_FALSE(hasTooltip(mTooltipView));
}

// CTS testMouseHoverTooltipHidesOnKey: a key DOWN with no repeat hides.
TEST_F(TooltipCts, DISABLED_MouseHoverTooltipHidesOnKey) {
    injectHoverEvent(MotionEvent::ACTION_HOVER_ENTER, mTooltipView);
    injectLongHoverMove(mTooltipView);
    EXPECT_TRUE(hasTooltip(mTooltipView));

    const nsecs_t now = SystemClock::uptimeMillis();
    std::unique_ptr<KeyEvent> down(KeyEvent::obtain(now, now, KeyEvent::ACTION_DOWN,
                                                    KeyEvent::KEYCODE_0, 0, 0, 0, 0, 0, 0));
    mTooltipView->dispatchKeyEvent(*down);
    pumpFor(50);
    EXPECT_FALSE(hasTooltip(mTooltipView));
}

// CTS testMouseHoverTooltipHidesOnTimeout: the 15s hover-hide timeout.
// Real-clock port (pumpFor sleeps the looper); the LONG timeout arm rides
// the same mHideTooltipRunnable the SHORT arm exercises.
TEST_F(TooltipCts, DISABLED_MouseHoverTooltipHidesOnTimeout) {
    injectHoverEvent(MotionEvent::ACTION_HOVER_ENTER, mTooltipView);
    injectLongHoverMove(mTooltipView);
    EXPECT_TRUE(hasTooltip(mTooltipView));

    pumpFor(ViewConfiguration::getHoverTooltipHideTimeout() + 200);
    EXPECT_FALSE(hasTooltip(mTooltipView));
}

// CTS testMouseHoverTooltipHidesOnShortTimeout: LOW_PROFILE selects the 3s
// short hide timeout (the LOW_PROFILE branch of dispatchTooltipHoverEvent).
TEST_F(TooltipCts, DISABLED_MouseHoverTooltipHidesOnShortTimeout) {
    GUIEnvironment::stage()->setSystemUiVisibility(View::SYSTEM_UI_FLAG_LOW_PROFILE);

    injectHoverEvent(MotionEvent::ACTION_HOVER_ENTER, mTooltipView);
    injectLongHoverMove(mTooltipView);
    EXPECT_TRUE(hasTooltip(mTooltipView));

    pumpFor(ViewConfiguration::getHoverTooltipHideShortTimeout() + 200);
    EXPECT_FALSE(hasTooltip(mTooltipView));

    GUIEnvironment::stage()->setSystemUiVisibility(0);
}

// CTS testMouseHoverTooltipWithHoverListener: a consuming hover listener
// does not interfere - the tooltip hook runs at the window root.
TEST_F(TooltipCts, DISABLED_MouseHoverTooltipWithHoverListener) {
    mTooltipView->setOnHoverListener([](View&, MotionEvent&) { return true; });
    injectHoverEvent(MotionEvent::ACTION_HOVER_ENTER, mTooltipView);
    injectLongHoverMove(mTooltipView);
    EXPECT_TRUE(hasTooltip(mTooltipView));
}

// CTS testMouseHoverTooltipUnsetWhileHovering.
TEST_F(TooltipCts, DISABLED_MouseHoverTooltipUnsetWhileHovering) {
    injectHoverMove(mTooltipView);
    mTooltipView->setTooltipText("");
    pumpFor(ViewConfiguration::getHoverTooltipShowTimeout() + 100);
    EXPECT_FALSE(hasTooltip(mTooltipView));
}

// CTS testMouseHoverTooltipDisableWhileHovering: a disabled view still
// shows a hover tooltip (only the long-click arm checks ENABLED).
TEST_F(TooltipCts, DISABLED_MouseHoverTooltipDisableWhileHovering) {
    injectHoverEvent(MotionEvent::ACTION_HOVER_ENTER, mTooltipView);
    injectHoverMove(mTooltipView);
    mTooltipView->setEnabled(false);
    pumpFor(ViewConfiguration::getHoverTooltipShowTimeout() + 100);
    EXPECT_TRUE(hasTooltip(mTooltipView));
}
