// Port of AOSP CTS ViewGroup_LayoutParamsTest
// (cts/tests/tests/view/src/android/view/cts/ViewGroup_LayoutParamsTest.java).
//
// Not portable here:
//  - the AttributeSet constructor form of testConstructor and the whole
//    testSetBaseAttributes: they read R.layout.viewgroup_margin_layout /
//    R.style.Whatever + R.styleable.style1, none of which exist in the gui
//    test pak (resource additions are build-time: assets + R.h regen).
//    Skipped in place with the reason.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <guienvironment.h>
#include <view/layoutparams.h>

using namespace cdroid;

namespace {

// CTS MockLayoutParams: exposes the protected setBaseAttributes to the test.
class MockLayoutParams : public LayoutParams {
public:
    MockLayoutParams(int width, int height) : LayoutParams(width, height) {}

    void setBaseAttributes(const TypedArray& a, int widthAttr, int heightAttr) {
        LayoutParams::setBaseAttributes(a, widthAttr, heightAttr);
    }
};

class ViewGroupLayoutParamsCts : public testing::Test {
protected:
    void TearDown() override { pumpFor(50); }
};

TEST_F(ViewGroupLayoutParamsCts, testConstructor) {
    // AOSP first block: XmlResourceParser over R.layout.viewgroup_margin_layout
    // + new ViewGroup.LayoutParams(mContext, parser) — resource not in the
    // test pak, skipped (trailing GTEST_SKIP). The remaining two ctor forms
    // run verbatim.
    LayoutParams temp(320, 480);
    EXPECT_EQ(320, temp.width);
    EXPECT_EQ(480, temp.height);

    LayoutParams copy(temp);
    EXPECT_EQ(320, copy.width);
    EXPECT_EQ(480, copy.height);

    GTEST_SKIP() << "LayoutParams(Context, AttributeSet) needs R.layout."
                    "viewgroup_margin_layout (XmlResourceParser + XmlUtils."
                    "beginDocument), not present in the gui test pak";
}

TEST_F(ViewGroupLayoutParamsCts, testSetBaseAttributes) {
    // Needs mContext.getTheme().obtainStyledAttributes(R.style.Whatever,
    // R.styleable.style1) + R.styleable.style1_type6/type7. R.style.Whatever
    // EXISTS (gui_test styles.xml:21); the real gap is the declare-styleable
    // block (style1 + its dimension attrs) not being declared in the test
    // resources (attrs need a new declare-styleable + R.h regen).
    GTEST_SKIP() << "Requires declare-styleable style1 (type6/type7 dimension"
                    " attributes) not declared in the gui test resources"
                    " (R.style.Whatever exists)";
}

}  // namespace
