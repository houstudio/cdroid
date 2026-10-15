// Port of AOSP CTS View_MeasureSpecTest
// (cts/tests/tests/view/src/android/view/cts/View_MeasureSpecTest.java):
// makeMeasureSpec / getMode / getSize / toString round-trips.
//
// testToString was an expected red until the port's toString grew the
// "MeasureSpec: " prefix (view.cc, 36 View.java:31465-31482) — green now.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <view/view.h>

using namespace cdroid;

namespace {

class ViewMeasureSpecCts : public testing::Test {
protected:
    static constexpr int MEASURE_SPEC_SIZE = 1;

    int mUnspecifiedMeasureSpec = 0;
    int mExactlyMeasureSpec = 0;
    int mAtMostMeasureSpec = 0;

    void SetUp() override {
        mUnspecifiedMeasureSpec = View::MeasureSpec::makeMeasureSpec(MEASURE_SPEC_SIZE,
                View::MeasureSpec::UNSPECIFIED);
        mExactlyMeasureSpec = View::MeasureSpec::makeMeasureSpec(MEASURE_SPEC_SIZE,
                View::MeasureSpec::EXACTLY);
        mAtMostMeasureSpec = View::MeasureSpec::makeMeasureSpec(MEASURE_SPEC_SIZE,
                View::MeasureSpec::AT_MOST);
    }
};

TEST_F(ViewMeasureSpecCts, testGetSize) {
    EXPECT_EQ(MEASURE_SPEC_SIZE,
            View::MeasureSpec::getSize(mUnspecifiedMeasureSpec));
    EXPECT_EQ(MEASURE_SPEC_SIZE,
            View::MeasureSpec::getSize(mExactlyMeasureSpec));
    EXPECT_EQ(MEASURE_SPEC_SIZE,
            View::MeasureSpec::getSize(mAtMostMeasureSpec));
}

TEST_F(ViewMeasureSpecCts, testToString) {
    EXPECT_EQ(std::string("MeasureSpec: UNSPECIFIED ") + std::to_string(MEASURE_SPEC_SIZE),
            View::MeasureSpec::toString(mUnspecifiedMeasureSpec));
    EXPECT_EQ(std::string("MeasureSpec: EXACTLY ") + std::to_string(MEASURE_SPEC_SIZE),
            View::MeasureSpec::toString(mExactlyMeasureSpec));
    EXPECT_EQ(std::string("MeasureSpec: AT_MOST ") + std::to_string(MEASURE_SPEC_SIZE),
            View::MeasureSpec::toString(mAtMostMeasureSpec));
}

TEST_F(ViewMeasureSpecCts, testGetMode) {
    EXPECT_EQ(View::MeasureSpec::UNSPECIFIED,
            View::MeasureSpec::getMode(mUnspecifiedMeasureSpec));
    EXPECT_EQ(View::MeasureSpec::EXACTLY,
            View::MeasureSpec::getMode(mExactlyMeasureSpec));
    EXPECT_EQ(View::MeasureSpec::AT_MOST,
            View::MeasureSpec::getMode(mAtMostMeasureSpec));
}

TEST_F(ViewMeasureSpecCts, testMakeMeasureSpec) {
    EXPECT_EQ(MEASURE_SPEC_SIZE + View::MeasureSpec::UNSPECIFIED,
            mUnspecifiedMeasureSpec);
    EXPECT_EQ(MEASURE_SPEC_SIZE + View::MeasureSpec::EXACTLY,
            mExactlyMeasureSpec);
    EXPECT_EQ(MEASURE_SPEC_SIZE + View::MeasureSpec::AT_MOST,
            mAtMostMeasureSpec);
}

// Moved from tests/gui/widget/compoundbutton_cts_tests.cc (were bare TESTs
// under this suite name; gtest forbids TEST/TEST_F mixing in one suite).
TEST_F(ViewMeasureSpecCts, SpecMathRoundTrip) {
    using MS = View::MeasureSpec;
    const int modes[] = {MS::UNSPECIFIED, MS::EXACTLY, MS::AT_MOST};
    const int sizes[] = {0, 1, 777, 1 << 20, (1 << MS::MODE_SHIFT) - 1};
    for (int mode : modes) {
        for (int size : sizes) {
            const int spec = MS::makeMeasureSpec(size, mode);
            ASSERT_EQ(mode, MS::getMode(spec)) << "size=" << size;
            ASSERT_EQ(size, MS::getSize(spec)) << "mode=" << mode;
        }
    }
}

TEST_F(ViewMeasureSpecCts, ModeSizeMasking) {
    using MS = View::MeasureSpec;
    // Size occupies the low MODE_SHIFT bits; a size past the mask bleeds
    // into the mode — AOSP keeps that behavior (spec math is raw bits).
    const int spec = MS::makeMeasureSpec(300, MS::EXACTLY);
    ASSERT_EQ(MS::EXACTLY, MS::getMode(spec));
    ASSERT_EQ(300, MS::getSize(spec));
    // getMode/getSize of a raw zero spec.
    ASSERT_EQ(MS::UNSPECIFIED, MS::getMode(0));
    ASSERT_EQ(0, MS::getSize(0));
}

}  // namespace
