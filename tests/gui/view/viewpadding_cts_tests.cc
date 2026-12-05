// Port of AOSP CTS ViewPaddingTest
// (cts/tests/tests/view/src/android/view/cts/ViewPaddingTest.java).
//
// The suite is one XML-driven case: it inflates R.layout.view_padding (twelve
// children padded via padding/paddingLeft/.../paddingStart attributes) and
// asserts each child's bounds against R.dimen.inset* values. The layout and
// the dimens ship in the gui test pak (AOSP CTS view_padding.xml + the
// inset* dimens, verbatim).
#include <gtest/gtest.h>
#include <cdroid.h>
#include "R.h"

using namespace cdroid;

namespace {

class ViewPaddingCts : public testing::Test {};

TEST_F(ViewPaddingCts, testPadding) {
    LayoutInflater* inflater = LayoutInflater::from(&App::getInstance());

    LinearLayout* viewGroup = (LinearLayout*)inflater->inflate(
            gui_test::R::layout::view_padding, nullptr);
    const int spec = MeasureSpec::makeMeasureSpec(1000, MeasureSpec::EXACTLY);
    viewGroup->measure(spec, spec);
    viewGroup->layout(0, 0, 1000, 1000);

    Resources& res = App::getInstance().getResources();
    auto px = [&](int id) { return res.getDimensionPixelSize(id); };
    const int insetLeft   = px(gui_test::R::dimen::insetLeft);
    const int insetRight  = px(gui_test::R::dimen::insetRight);
    const int insetTop    = px(gui_test::R::dimen::insetTop);
    const int insetBottom = px(gui_test::R::dimen::insetBottom);
    const int insetStart  = px(gui_test::R::dimen::insetStart);
    const int insetEnd    = px(gui_test::R::dimen::insetEnd);
    const int insetAll    = px(gui_test::R::dimen::insetAll);
    const int insetH       = px(gui_test::R::dimen::insetHorizontal);
    const int insetV       = px(gui_test::R::dimen::insetVertical);

    // CTS checkBounds: a padded view's LEFT/TOP shrink by the insets while
    // RIGHT/BOTTOM stay at the parent-relative cell edge (padding pushes the
    // content in, the view fills the cell).
    auto checkBounds = [&](int id, const Rect& d,
            int l, int t, int r, int b) {
        View* v = viewGroup->findViewById(id);
        ASSERT_NE(nullptr, v);
        EXPECT_EQ(d.left + l,      v->getLeft());
        EXPECT_EQ(d.top + t,       v->getTop());
        EXPECT_EQ(d.right() - r,   v->getRight());
        EXPECT_EQ(d.bottom() - b,  v->getBottom());
    };
    auto bounds = [](View* v) {
        Rect r;
        r.set(v->getLeft(), v->getTop(), v->getWidth(), v->getHeight());
        return r;
    };

    View* view1 = viewGroup->findViewById(gui_test::R::id::view1);
    const Rect defaultBounds = bounds(view1);
    checkBounds(gui_test::R::id::view5,  defaultBounds, insetLeft, insetTop, insetRight, insetBottom);
    checkBounds(gui_test::R::id::view6,  defaultBounds, insetH, 0, insetH, 0);
    checkBounds(gui_test::R::id::view7,  defaultBounds, 0, insetV, 0, insetV);
    checkBounds(gui_test::R::id::view8,  defaultBounds, insetH, insetV, insetH, insetV);
    checkBounds(gui_test::R::id::view9,  defaultBounds, insetH, insetV, insetH, insetV);
    checkBounds(gui_test::R::id::view10, defaultBounds, insetAll, insetAll, insetAll, insetAll);
    checkBounds(gui_test::R::id::view11, defaultBounds, insetStart, insetAll, insetEnd, insetAll);
    checkBounds(gui_test::R::id::view12, defaultBounds, insetStart, 0, insetEnd, 0);
    delete viewGroup;
}

}  // namespace
