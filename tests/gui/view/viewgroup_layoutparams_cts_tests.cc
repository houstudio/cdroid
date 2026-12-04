// Port of AOSP CTS ViewGroup_LayoutParamsTest
// (cts/tests/tests/view/src/android/view/cts/ViewGroup_LayoutParamsTest.java).
//
// Not portable here:
//  - testSetBaseAttributes: it reads mContext.getTheme().obtainStyledAttributes(
//    R.style.Whatever, R.styleable.style1) + R.styleable.style1_type6/type7 —
//    the declare-styleable style1 block (dimension attrs) is still not
//    declared in the test resources; skipped in place with the reason.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <guienvironment.h>
#include <view/layoutparams.h>
#include <core/xmlpullparser.h>
#include "R.h"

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
    // + XmlUtils.beginDocument(parser, "LinearLayout") +
    // new ViewGroup.LayoutParams(mContext, parser) — no assertions on the
    // parsed instance (the AOSP body only constructs it). The fixture landed
    // in the A-wave pak assets.
    auto parser = App::getInstance().getResources().getLayout(
            gui_test::R::layout::viewgroup_margin_layout);
    ASSERT_TRUE(parser);
    int type;
    while ((type = parser->next()) != XmlPullParser::START_TAG
            && type != XmlPullParser::END_DOCUMENT) {
    }
    ASSERT_EQ(XmlPullParser::START_TAG, type);
    ASSERT_EQ("LinearLayout", parser->getName());
    // AOSP's instance is GC'd; ours dies with the test scope.
    LayoutParams xmlLp(&App::getInstance(), *parser);

    LayoutParams temp(320, 480);
    EXPECT_EQ(320, temp.width);
    EXPECT_EQ(480, temp.height);

    LayoutParams copy(temp);
    EXPECT_EQ(320, copy.width);
    EXPECT_EQ(480, copy.height);
}

TEST_F(ViewGroupLayoutParamsCts, testSetBaseAttributes) {
    // CTS ViewGroup_LayoutParamsTest.java:66 — a LayoutParams subclass feeds
    // setBaseAttributes a style's dimension attrs; width/height take them.
    struct MockLayoutParams : public LayoutParams {
        MockLayoutParams(int w, int h) : LayoutParams(w, h) {}
        using LayoutParams::setBaseAttributes;
    };
    MockLayoutParams mockLayoutParams(240, 320);

    Resources& res = App::getInstance().getResources();
    TypedArrayPtr array = res.obtainStyledAttributes(
            gui_test::R::style::Whatever, gui_test::R::styleable::style1);
    ASSERT_NE(nullptr, array);
    mockLayoutParams.setBaseAttributes(*array,
            gui_test::R::styleable::style1_type6,
            gui_test::R::styleable::style1_type7);
    const int defValue = -1;
    EXPECT_EQ(array->getDimensionPixelSize(gui_test::R::styleable::style1_type6, defValue),
              mockLayoutParams.width);
    EXPECT_EQ(array->getDimensionPixelSize(gui_test::R::styleable::style1_type7, defValue),
              mockLayoutParams.height);
}

}  // namespace
