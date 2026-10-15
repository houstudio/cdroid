// Port of AOSP CTS ViewPaddingTest
// (cts/tests/tests/view/src/android/view/cts/ViewPaddingTest.java).
//
// The suite is one XML-driven case: it inflates R.layout.view_padding (twelve
// children padded via padding/paddingLeft/.../paddingStart attributes) and
// asserts each child's bounds against R.dimen.inset* values. Neither the
// layout nor the dimens exist in the gui test pak (resource additions are
// build-time: assets + R.h regen), so the case is skipped. Code-built
// equivalents of the setPadding contract live in View_LayoutPositionTest's
// testPadding (view_layoutposition_cts_tests.cc).
#include <gtest/gtest.h>
#include <cdroid.h>

using namespace cdroid;

namespace {

class ViewPaddingCts : public testing::Test {};

TEST_F(ViewPaddingCts, testPadding) {
    GTEST_SKIP() << "Requires R.layout.view_padding + R.dimen.inset{Left,Right,"
                    "Top,Bottom,Start,End,All,Horizontal,Vertical} (12 padded "
                    "children), not present in the gui test pak";
}

}  // namespace
