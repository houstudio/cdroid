// AOSP CTS TooltipTest port (android-16) - the LONG-PRESS family first
// (the hover-triggered family rides the ACTION_HOVER pipeline, parked in
// the HOVER FAMILY section below). Source:
// cts/tests/tests/view/src/android/view/cts/TooltipTest.java (Apache 2.0)
//
// Method census (56 @Test): long-click family, key family and get/set are
// above (executable); the hover family - the 23 methods of the
// "Tests for tooltips triggered by mouse hover" section (TooltipTest.java:
// 558-940) plus the 4 hybrid methods whose assertions ride hover injection
// (testNoTooltipWhenNotSet:290, testTooltipOnDisabledView:302,
// testLongClickTooltipStaysOnMouseMove:401,
// testLongKeyPressTooltipStaysOnMouseMove:508) - is 27 methods = 16 ported
// by the 2026-10-16 wave (9d46ace46, all parked DISABLED behind the hover
// dispatch defect cluster) + 11 ported here (same parked style). Nothing
// dropped; the non-hover remainder (long-key-press family etc.) stays on
// the pre-existing ledger outside this wave.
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

// ============================================================================
// HOVER FAMILY (CTS wave 3, 2026-10-20) - the 11 methods the 2026-10-16
// wave (9d46ace46) had not reached, ported in the SAME parked style behind
// the same hover-dispatch defect cluster (see the citation block above;
// repros /tmp/rev1c-ag-verifier/hover_probe{,2,3}.cc). Re-verified
// 2026-10-20 against the current tree: probe3 (Window->Frame->ScrollView
// ->View tooltip chain) still fails its assertion - the hover/tooltip
// never reaches the leaf through a ScrollView mid-chain; the walk itself
// (ViewGroup::dispatchHoverEvent) is now the line-by-line AOSP port, so
// the earlier freed-HoverTarget SEGV no longer reproduces in the probes.
// Cases stay parked per the standing directive until the framework review
// closes the cluster; un-park wholesale with the 16 above.
// ============================================================================

namespace {

// tooltip_layout.xml topology for the parent/grandparent/overlap arms:
//   topmost (tooltip_layout, vertical LinearLayout, match/match)
//     group (tooltip_group, vertical LinearLayout, wrap/wrap)
//       noTooltip (no_tooltip TextView "View with no tooltip")
//       tooltip   (has_tooltip TextView "View with tooltip", text set)
//     noTooltip2 (no_tooltip2 TextView)
//     emptyGroup (empty_group LinearLayout 100x30, no children)
//     overlapGroup (overlap_group RelativeLayout 100x30, tooltip set)
//       overlap1/2/3 (match/match Views, tooltips set)
class TooltipHoverCts : public testing::Test {
protected:
    Context* mCtx = &App::getInstance();
    LinearLayout* mTopmost = nullptr;       // R.id.tooltip_layout
    LinearLayout* mGroupView = nullptr;     // R.id.tooltip_group
    TextView* mNoTooltipView = nullptr;     // R.id.no_tooltip
    TextView* mTooltipView = nullptr;       // R.id.has_tooltip
    TextView* mNoTooltipView2 = nullptr;    // R.id.no_tooltip2
    LinearLayout* mEmptyGroup = nullptr;    // R.id.empty_group
    RelativeLayout* mOverlapGroup = nullptr;  // R.id.overlap_group
    View* mOverlap1 = nullptr;              // R.id.overlap1
    View* mOverlap2 = nullptr;              // R.id.overlap2
    View* mOverlap3 = nullptr;              // R.id.overlap3

    void SetUp() override {
        mTopmost = new LinearLayout(mCtx);
        mTopmost->setOrientation(LinearLayout::VERTICAL);

        mGroupView = new LinearLayout(mCtx);
        mGroupView->setOrientation(LinearLayout::VERTICAL);
        mNoTooltipView = makeTextView("View with no tooltip");
        mTooltipView = makeTextView("View with tooltip");
        mTooltipView->setTooltipText("tooltip text");  // android:tooltipText
        mGroupView->addView(mNoTooltipView);
        mGroupView->addView(mTooltipView);
        mTopmost->addView(mGroupView);

        mNoTooltipView2 = makeTextView("Another view with no tooltip");
        mTopmost->addView(mNoTooltipView2);

        mEmptyGroup = new LinearLayout(mCtx);  // android:id empty_group
        auto* egLp = new LinearLayout::LayoutParams(100, 30);
        egLp->leftMargin = egLp->topMargin = egLp->rightMargin =
                egLp->bottomMargin = 10;  // 5dp margin
        mEmptyGroup->setLayoutParams(egLp);
        mTopmost->addView(mEmptyGroup);

        mOverlapGroup = new RelativeLayout(mCtx);
        auto* ogLp = new LinearLayout::LayoutParams(100, 30);
        ogLp->leftMargin = ogLp->topMargin = ogLp->rightMargin =
                ogLp->bottomMargin = 10;
        mOverlapGroup->setLayoutParams(ogLp);
        mOverlapGroup->setTooltipText("overlap tooltip group");
        for (int i = 0; i < 3; i++) {
            View* v = new View(mCtx);
            v->setLayoutParams(new RelativeLayout::LayoutParams(
                    ViewGroup::LayoutParams::MATCH_PARENT,
                    ViewGroup::LayoutParams::MATCH_PARENT));
            v->setTooltipText("overlap tooltip " + std::to_string(i + 1));
            mOverlapGroup->addView(v);
            if (i == 0) mOverlap1 = v;
            if (i == 1) mOverlap2 = v;
            if (i == 2) mOverlap3 = v;
        }
        mTopmost->addView(mOverlapGroup);

        GUIEnvironment::content()->addView(mTopmost, 0,
                new FrameLayout::LayoutParams(
                        ViewGroup::LayoutParams::MATCH_PARENT,
                        ViewGroup::LayoutParams::MATCH_PARENT));
        pumpFor(100);
        ASSERT_GT(mTooltipView->getWidth(), 0) << "tooltip tree did not lay out";
    }

    void TearDown() override {
        if (mTopmost->getParent() != nullptr) {
            GUIEnvironment::content()->removeView(mTopmost);
        }
        delete mTopmost;
        pumpFor(50);
    }

    static bool hasTooltip(View* v) {
        View* tooltipView = v->getTooltipView();
        return tooltipView != nullptr && tooltipView->getParent() != nullptr;
    }
    TextView* makeTextView(const std::string& text) {
        TextView* v = new TextView(mCtx);
        v->setText(text);
        auto* lp = new LinearLayout::LayoutParams(
                ViewGroup::LayoutParams::WRAP_CONTENT,
                ViewGroup::LayoutParams::WRAP_CONTENT);
        lp->leftMargin = lp->topMargin = lp->rightMargin = lp->bottomMargin = 10;
        v->setLayoutParams(lp);
        return v;
    }
};

}  // namespace

// CTS testNoTooltipWhenNotSet, hover arm (TooltipTest.java:290): a long
// hover over a view with no tooltip text never parents a tooltip view.
// (The existing NoTooltipWhenNotSet case covers the performLongClick arm;
// the CTS's injectLongClick/injectLongEnter arms are the touch/key
// injection family, outside the hover ledger.)
TEST_F(TooltipCts, DISABLED_NoTooltipWhenNotSetHoverArm) {
    injectLongHoverMove(mNoTooltipView);
    EXPECT_FALSE(hasTooltip(mNoTooltipView));
}

// CTS testTooltipOnDisabledView, hover arm (TooltipTest.java:302-305):
// "Hover does show the tooltip on a disabled view" - only the long-click
// path gates on ENABLED.
TEST_F(TooltipCts, DISABLED_TooltipOnDisabledViewHoverArm) {
    mTooltipView->setEnabled(false);
    injectHoverEvent(MotionEvent::ACTION_HOVER_ENTER, mTooltipView);
    injectLongHoverMove(mTooltipView);
    EXPECT_TRUE(hasTooltip(mTooltipView));
}

// CTS testLongClickTooltipStaysOnMouseMove (TooltipTest.java:400): a
// long-click-triggered tooltip ignores hover moves (hideTooltip is skipped
// for mTooltipFromLongClick on ACTION_HOVER_EXIT).
TEST_F(TooltipCts, DISABLED_LongClickTooltipStaysOnMouseMove) {
    mTooltipView->performLongClick();
    EXPECT_TRUE(hasTooltip(mTooltipView));

    injectHoverMove(mTooltipView);
    EXPECT_TRUE(hasTooltip(mTooltipView));

    injectHoverMove(mNoTooltipView);
    EXPECT_TRUE(hasTooltip(mTooltipView));
}

// CTS testLongKeyPressTooltipStaysOnMouseMove (TooltipTest.java:507): the
// long-key-press trigger + the same stays-on-hover-move contract. The key
// trigger rides the documented injectLongEnter recipe (focused view, DOWN,
// the long-press timeout twice, UP - the CheckForLongPress -> performClick
// internal -> showLongClickTooltip path).
TEST_F(TooltipCts, DISABLED_LongKeyPressTooltipStaysOnMouseMove) {
    mTooltipView->setFocusableInTouchMode(true);
    mTooltipView->requestFocus();
    pumpFor(80);
    const nsecs_t now = SystemClock::uptimeMillis();
    std::unique_ptr<KeyEvent> down(KeyEvent::obtain(now, now,
            KeyEvent::ACTION_DOWN, KeyEvent::KEYCODE_ENTER, 0, 0, 0, 0, 0, 0));
    mTooltipView->dispatchKeyEvent(*down);
    pumpFor(ViewConfiguration::getLongPressTimeout() * 2);
    std::unique_ptr<KeyEvent> up(KeyEvent::obtain(now,
            SystemClock::uptimeMillis(), KeyEvent::ACTION_UP,
            KeyEvent::KEYCODE_ENTER, 0, 0, 0, 0, 0, 0));
    mTooltipView->dispatchKeyEvent(*up);
    pumpFor(50);
    EXPECT_TRUE(hasTooltip(mTooltipView));

    injectHoverMove(mTooltipView);
    EXPECT_TRUE(hasTooltip(mTooltipView));

    injectHoverMove(mNoTooltipView);
    EXPECT_TRUE(hasTooltip(mTooltipView));
}

// CTS testMouseHoverTooltipFromParent (TooltipTest.java:717): hover
// resolves the tooltip from the deepest hovered ancestor that has one;
// consuming hover listeners never interfere (the tooltip walk is a
// separate pass at the window root).
TEST_F(TooltipHoverCts, DISABLED_MouseHoverTooltipFromParent) {
    mNoTooltipView->setOnHoverListener([](View&, MotionEvent&) { return true; });
    mTooltipView->setOnHoverListener([](View&, MotionEvent&) { return true; });
    mTopmost->setTooltipText("tooltip");

    // Hover over a child with a tooltip works normally.
    injectHoverEvent(MotionEvent::ACTION_HOVER_ENTER, mTooltipView);
    injectLongHoverMove(mTooltipView);
    EXPECT_FALSE(hasTooltip(mTopmost));
    EXPECT_TRUE(hasTooltip(mTooltipView));
    injectHoverEvent(MotionEvent::ACTION_HOVER_EXIT, mTooltipView);
    injectTap(mTopmost);
    EXPECT_FALSE(hasTooltip(mTooltipView));

    // Hover over a child with no tooltip triggers a tooltip on its parent.
    injectHoverEvent(MotionEvent::ACTION_HOVER_ENTER, mNoTooltipView2);
    injectLongHoverMove(mNoTooltipView2);
    EXPECT_FALSE(hasTooltip(mNoTooltipView2));
    EXPECT_TRUE(hasTooltip(mTopmost));
    injectHoverEvent(MotionEvent::ACTION_HOVER_EXIT, mNoTooltipView2);
    injectTap(mTopmost);
    EXPECT_FALSE(hasTooltip(mTopmost));

    // Same but the child is an empty view group.
    injectHoverEvent(MotionEvent::ACTION_HOVER_ENTER, mEmptyGroup);
    injectLongHoverMove(mEmptyGroup);
    EXPECT_FALSE(hasTooltip(mEmptyGroup));
    EXPECT_TRUE(hasTooltip(mTopmost));
    injectHoverEvent(MotionEvent::ACTION_HOVER_EXIT, mEmptyGroup);
    injectTap(mTopmost);
    EXPECT_FALSE(hasTooltip(mTopmost));

    // Hover over a grandchild with no tooltip triggers a tooltip on its
    // grandparent; moving to another child one level up keeps it.
    injectHoverEvent(MotionEvent::ACTION_HOVER_ENTER, mNoTooltipView);
    injectLongHoverMove(mNoTooltipView);
    EXPECT_FALSE(hasTooltip(mNoTooltipView));
    EXPECT_TRUE(hasTooltip(mTopmost));
    injectHoverMove(mNoTooltipView2);
    EXPECT_TRUE(hasTooltip(mTopmost));
    injectHoverEvent(MotionEvent::ACTION_HOVER_EXIT, mNoTooltipView2);
    injectTap(mTopmost);
    EXPECT_FALSE(hasTooltip(mTopmost));

    // A tooltip on the intermediate parent wins for its subtree.
    mGroupView->setTooltipText("tooltip");
    injectHoverEvent(MotionEvent::ACTION_HOVER_ENTER, mNoTooltipView);
    injectLongHoverMove(mNoTooltipView);
    EXPECT_FALSE(hasTooltip(mNoTooltipView));
    EXPECT_FALSE(hasTooltip(mTopmost));
    EXPECT_TRUE(hasTooltip(mGroupView));

    // Move out of this group, the tooltip is back on the grandparent.
    injectLongHoverMove(mNoTooltipView2);
    EXPECT_FALSE(hasTooltip(mGroupView));
    EXPECT_TRUE(hasTooltip(mTopmost));
    injectHoverEvent(MotionEvent::ACTION_HOVER_EXIT, mNoTooltipView2);
    injectTap(mTopmost);
    EXPECT_FALSE(hasTooltip(mTopmost));
}

// CTS testMouseHoverTooltipRemoveWhileWaiting (TooltipTest.java:781):
// removing the view (or its parent) while the show tooltip is pending
// cancels it; remove+re-add within the timeout does not resurrect it.
TEST_F(TooltipHoverCts, DISABLED_MouseHoverTooltipRemoveWhileWaiting) {
    // Remove the view while hovering.
    injectHoverMove(mTooltipView);
    ((ViewGroup*)mTooltipView->getParent())->removeView(mTooltipView);
    pumpFor(ViewConfiguration::getHoverTooltipShowTimeout() + 100);
    EXPECT_FALSE(hasTooltip(mTooltipView));
    mGroupView->addView(mTooltipView);

    // Remove and re-add the view while hovering.
    injectHoverMove(mTooltipView);
    ((ViewGroup*)mTooltipView->getParent())->removeView(mTooltipView);
    mGroupView->addView(mTooltipView);
    pumpFor(ViewConfiguration::getHoverTooltipShowTimeout() + 100);
    EXPECT_FALSE(hasTooltip(mTooltipView));

    // Remove the view's parent while hovering.
    injectHoverMove(mTooltipView);
    ((ViewGroup*)mGroupView->getParent())->removeView(mGroupView);
    pumpFor(ViewConfiguration::getHoverTooltipShowTimeout() + 100);
    EXPECT_FALSE(hasTooltip(mTooltipView));
    mTopmost->addView(mGroupView);

    // Remove and re-add view's parent while hovering.
    injectHoverMove(mTooltipView);
    ((ViewGroup*)mGroupView->getParent())->removeView(mGroupView);
    mTopmost->addView(mGroupView);
    pumpFor(ViewConfiguration::getHoverTooltipShowTimeout() + 100);
    EXPECT_FALSE(hasTooltip(mTooltipView));
}

// CTS testMouseHoverTooltipRemoveWhileShowing (TooltipTest.java:812):
// removing the view (or its parent) while the tooltip is showing hides it
// immediately (the tooltip popup's anchor teardown).
TEST_F(TooltipHoverCts, DISABLED_MouseHoverTooltipRemoveWhileShowing) {
    // Remove the view while showing the tooltip.
    injectHoverEvent(MotionEvent::ACTION_HOVER_ENTER, mTooltipView);
    injectLongHoverMove(mTooltipView);
    EXPECT_TRUE(hasTooltip(mTooltipView));
    ((ViewGroup*)mTooltipView->getParent())->removeView(mTooltipView);
    EXPECT_FALSE(hasTooltip(mTooltipView));
    mGroupView->addView(mTooltipView);
    EXPECT_FALSE(hasTooltip(mTooltipView));

    // Remove the view's parent while showing the tooltip.
    injectLongHoverMove(mTooltipView);
    EXPECT_TRUE(hasTooltip(mTooltipView));
    ((ViewGroup*)mGroupView->getParent())->removeView(mGroupView);
    EXPECT_FALSE(hasTooltip(mTooltipView));
    mTopmost->addView(mGroupView);
    EXPECT_FALSE(hasTooltip(mTooltipView));
}

// CTS testMouseHoverOverlap (TooltipTest.java:832): stacked tooltip
// children resolve front-to-back; GONE and tooltip-cleared children give
// way to the next layer and finally to the group itself.
TEST_F(TooltipHoverCts, DISABLED_MouseHoverOverlap) {
    injectHoverEvent(MotionEvent::ACTION_HOVER_ENTER, mOverlapGroup);
    injectLongHoverMove(mOverlapGroup);
    EXPECT_TRUE(hasTooltip(mOverlap3));

    mOverlap3->setVisibility(View::GONE);
    injectLongHoverMove(mOverlapGroup);
    EXPECT_TRUE(hasTooltip(mOverlap2));

    mOverlap2->setTooltipText("");
    injectLongHoverMove(mOverlapGroup);
    EXPECT_TRUE(hasTooltip(mOverlap1));

    mOverlap1->setVisibility(View::INVISIBLE);
    injectLongHoverMove(mOverlapGroup);
    EXPECT_TRUE(hasTooltip(mOverlapGroup));
}

// CTS testMouseHoverWithJitter / testStylusHoverWithJitter /
// testTouchscreenHoverWithJitter (TooltipTest.java:856/861/866):
// testHoverWithJitter(source) (TooltipTest.java:871) - jitter above
// scaledHoverSlop keeps rescheduling the show timeout (no tooltip);
// below-threshold jitter is ignored and the tooltip shows. The three
// sources must behave identically.
class JitterCts : public TooltipHoverCts {
protected:
    void runHoverWithJitter(int source) {
        View* tooltipView = mTooltipView;
        const int hoverSlop =
                ViewConfiguration::get(&App::getInstance()).getScaledHoverSlop();
        if (hoverSlop == 0) {
            return;  // "Zero hoverSlop makes this test redundant."
        }
        const int tooltipTimeout = ViewConfiguration::getHoverTooltipShowTimeout();
        const int halfTimeout = tooltipTimeout / 2;
        const int quarterTimeout = tooltipTimeout / 4;

        const int jitterHigh = hoverSlop + 1;
        ASSERT_LE(jitterHigh, tooltipView->getWidth());
        ASSERT_LE(jitterHigh, tooltipView->getHeight());

        const auto hoverEvent = [source](int action, View* target, int ox, int oy) {
            std::unique_ptr<MotionEvent> e(obtainHoverEvent(
                    source, target, action, ox, oy));
            GUIEnvironment::stage()->superDispatchGenericMotionEvent(*e);
        };
        const auto hoverMove = [&hoverEvent](View* t, int ox, int oy) {
            hoverEvent(MotionEvent::ACTION_HOVER_MOVE, t, ox, oy);
        };

        // Imitate strong jitter (above hoverSlop threshold). No tooltip shown.
        hoverEvent(MotionEvent::ACTION_HOVER_ENTER, tooltipView, 0, 0);
        hoverMove(tooltipView, 0, 0);
        pumpFor(quarterTimeout + 100);
        EXPECT_FALSE(hasTooltip(tooltipView));

        hoverMove(tooltipView, jitterHigh, 0);
        pumpFor(quarterTimeout + 100);
        EXPECT_FALSE(hasTooltip(tooltipView));

        hoverEvent(MotionEvent::ACTION_HOVER_EXIT, tooltipView, jitterHigh, 0);
        injectTap(tooltipView);
        hoverEvent(MotionEvent::ACTION_HOVER_ENTER, tooltipView, 0, 0);
        hoverMove(tooltipView, 0, 0);
        pumpFor(quarterTimeout + 100);
        EXPECT_FALSE(hasTooltip(tooltipView));

        hoverEvent(MotionEvent::ACTION_HOVER_EXIT, tooltipView, 0, 0);
        injectTap(tooltipView);
        hoverEvent(MotionEvent::ACTION_HOVER_ENTER, tooltipView, 0, jitterHigh);
        hoverMove(tooltipView, 0, jitterHigh);
        pumpFor(quarterTimeout + 100);
        EXPECT_FALSE(hasTooltip(tooltipView));

        // Jitter below threshold is ignored and the tooltip shows.
        hoverEvent(MotionEvent::ACTION_HOVER_EXIT, tooltipView, 0, jitterHigh);
        injectTap(tooltipView);
        hoverEvent(MotionEvent::ACTION_HOVER_ENTER, tooltipView, 0, 0);
        hoverMove(tooltipView, 0, 0);
        pumpFor(quarterTimeout + 100);
        EXPECT_FALSE(hasTooltip(tooltipView));
        pumpFor(quarterTimeout + 100);

        const int jitterLow = hoverSlop - 1;
        hoverMove(tooltipView, jitterLow, 0);
        pumpFor(halfTimeout + 100);
        EXPECT_TRUE(hasTooltip(tooltipView));

        // Dismiss the tooltip.
        hoverEvent(MotionEvent::ACTION_HOVER_EXIT, tooltipView, jitterLow, 0);
        injectTap(tooltipView);
        EXPECT_FALSE(hasTooltip(tooltipView));

        injectTap(tooltipView);
        hoverEvent(MotionEvent::ACTION_HOVER_ENTER, tooltipView, 0, 0);
        hoverMove(tooltipView, 0, 0);
        pumpFor(quarterTimeout + 100);
        EXPECT_FALSE(hasTooltip(tooltipView));
        pumpFor(quarterTimeout + 100);

        hoverMove(tooltipView, 0, jitterLow);
        pumpFor(halfTimeout + 100);
        EXPECT_TRUE(hasTooltip(tooltipView));
    }
};

TEST_F(JitterCts, DISABLED_MouseHoverWithJitter) {
    runHoverWithJitter(InputDevice::SOURCE_MOUSE);
}

TEST_F(JitterCts, DISABLED_StylusHoverWithJitter) {
    runHoverWithJitter(InputDevice::SOURCE_STYLUS);
}

TEST_F(JitterCts, DISABLED_TouchscreenHoverWithJitter) {
    runHoverWithJitter(InputDevice::SOURCE_TOUCHSCREEN);
}
