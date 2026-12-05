// Port of AOSP CTS View_LayoutPositionTest
// (cts/tests/tests/view/src/android/view/cts/View_LayoutPositionTest.java):
// position math (getLocationOnScreen vs getLeft/Top/Right/Bottom,
// offsetTopAndBottom/offsetLeftAndRight) and raw padding.
//
// Setup translation: the AOSP activity inflates R.layout.view_layout_position
// — a vertical LinearLayout root whose child testparent (a vertical
// LinearLayout with margins 1,2,3,4dip) contains testview (margins 5,6,7,8
// dip, match_parent). That layout is not in the gui test pak, so the same
// tree is rebuilt in code (margins in px — the CTS math is relative, no
// absolute value depends on the dip scaling) and attached to the gui test
// window host (getLocationOnScreen needs an attached tree in the port:
// transformFromViewToWindowSpace zeroes out without mAttachInfo).
#include <gtest/gtest.h>
#include <cdroid.h>
#include <guienvironment.h>
#include <view/view.h>
#include <view/viewgroup.h>
#include <widget/linearlayout.h>

using namespace cdroid;

namespace {

class ViewLayoutPositionCts : public testing::Test {
protected:
    Context* mContext = nullptr;

    void SetUp() override {
        mContext = &App::getInstance();
    }

    void TearDown() override { pumpFor(50); }
};

TEST_F(ViewLayoutPositionCts, testPositionInParent) {
    LinearLayout root(mContext);
    root.setOrientation(LinearLayout::VERTICAL);

    LinearLayout* parent = new LinearLayout(mContext);
    parent->setOrientation(LinearLayout::VERTICAL);
    auto* parentParams = new LinearLayout::LayoutParams(
            ViewGroup::LayoutParams::MATCH_PARENT, ViewGroup::LayoutParams::MATCH_PARENT);
    parentParams->setMargins(1, 2, 3, 4);
    root.addView(parent, parentParams);

    View* view = new View(mContext);
    auto* viewParams = new LinearLayout::LayoutParams(
            ViewGroup::LayoutParams::MATCH_PARENT, ViewGroup::LayoutParams::MATCH_PARENT);
    viewParams->setMargins(5, 6, 7, 8);
    parent->addView(view, viewParams);

    root.setLayoutParams(new ViewGroup::LayoutParams(
            ViewGroup::LayoutParams::MATCH_PARENT, ViewGroup::LayoutParams::MATCH_PARENT));
    GUIEnvironment::content()->addView(&root, 0);
    pumpFor(200);

    int pLocation[2];
    int vLocation[2];
    Rect pRect;
    Rect vRect;

    // baseline not support in view
    EXPECT_EQ(-1, view->getBaseline());

    parent->getLocationOnScreen(pLocation);
    view->getLocationOnScreen(vLocation);

    parent->getDrawingRect(pRect);
    view->getDrawingRect(vRect);

    int left = vLocation[0] - pLocation[0];
    int top = vLocation[1] - pLocation[1];
    int right = left + vRect.width;
    int bottom = top + vRect.height;

    EXPECT_EQ(left, view->getLeft());
    EXPECT_EQ(top, view->getTop());
    EXPECT_EQ(right, view->getRight());
    EXPECT_EQ(bottom, view->getBottom());

    EXPECT_EQ(vRect.width, view->getWidth());
    EXPECT_EQ(vRect.height, view->getHeight());

    EXPECT_EQ(vRect.width, view->getMeasuredWidth());
    EXPECT_EQ(vRect.height, view->getMeasuredHeight());

    const int v_offset = 10;
    const int h_offset = 20;
    view->offsetTopAndBottom(v_offset);
    view->offsetLeftAndRight(h_offset);

    // update the position
    parent->getLocationOnScreen(pLocation);
    view->getLocationOnScreen(vLocation);
    parent->getDrawingRect(pRect);
    view->getDrawingRect(vRect);

    int nleft = vLocation[0] - pLocation[0];
    int ntop = vLocation[1] - pLocation[1];
    int nright = nleft + vRect.width;
    int nbottom = ntop + vRect.height;

    EXPECT_EQ(left + h_offset, nleft);
    EXPECT_EQ(top + v_offset, ntop);
    EXPECT_EQ(right + h_offset, nright);
    EXPECT_EQ(bottom + v_offset, nbottom);

    GUIEnvironment::content()->removeView(&root);
    pumpFor(50);
}

TEST_F(ViewLayoutPositionCts, testPadding) {
    View view(mContext);

    // default is 0
    EXPECT_EQ(0, view.getPaddingLeft());
    EXPECT_EQ(0, view.getPaddingTop());
    EXPECT_EQ(0, view.getPaddingRight());
    EXPECT_EQ(0, view.getPaddingBottom());

    view.setPadding(-10, 0, 5, 1000);
    EXPECT_EQ(-10, view.getPaddingLeft());
    EXPECT_EQ(0, view.getPaddingTop());
    EXPECT_EQ(5, view.getPaddingRight());
    EXPECT_EQ(1000, view.getPaddingBottom());
}

}  // namespace
