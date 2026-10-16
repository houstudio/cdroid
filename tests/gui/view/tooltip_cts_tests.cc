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
