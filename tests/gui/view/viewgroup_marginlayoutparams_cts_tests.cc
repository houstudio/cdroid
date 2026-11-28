// Port of AOSP CTS ViewGroup_MarginLayoutParamsTest
// (cts/tests/tests/view/src/android/view/cts/ViewGroup_MarginLayoutParamsTest.java):
// margin setters/getters, relative (start/end) margins, direction resolution.
//
// Not portable here:
//  - testVerticalHorizontalMargins inflates
//    R.layout.viewgroup_margin_layout_verticalhorizontal and asserts child
//    bounds against R.dimen.margin* — resources not in the pak; skipped.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <guienvironment.h>
#include <view/layoutparams.h>
#include <view/viewgroup.h>
#include <widget/linearlayout.h>
#include <core/xmlpullparser.h>
#include "R.h"

using namespace cdroid;

namespace {

class ViewGroupMarginLayoutParamsCts : public testing::Test {
protected:
    Context* mContext = nullptr;
    MarginLayoutParams* mMarginLayoutParams = nullptr;

    void SetUp() override {
        mContext = &App::getInstance();
    }

    void TearDown() override {
        // AOSP drops the reference; if the lp was not handed to a view it is
        // ours to free (View::setLayoutParams takes ownership when set).
        pumpFor(50);
    }
};

TEST_F(ViewGroupMarginLayoutParamsCts, testConstructor) {
    // AOSP first block: MarginLayoutParams(mContext, parser) over
    // R.layout.viewgroup_margin_layout (XmlResourceParser + XmlUtils.
    // beginDocument(p, "LinearLayout") — the fixture landed in the A-wave
    // pak assets). assertNotNull only; the AOSP body makes no width/height
    // assertions on the XML-parsed instance.
    auto parser = App::getInstance().getResources().getLayout(
            gui_test::R::layout::viewgroup_margin_layout);
    ASSERT_TRUE(parser);
    int type;
    while ((type = parser->next()) != XmlPullParser::START_TAG
            && type != XmlPullParser::END_DOCUMENT) {
    }
    ASSERT_EQ(XmlPullParser::START_TAG, type);
    ASSERT_EQ("LinearLayout", parser->getName());
    MarginLayoutParams xmlLp(mContext, *parser);
    // (AOSP assertNotNull(mMarginLayoutParams): the ctor completed.)

    // The remaining three ctor forms run verbatim.
    mMarginLayoutParams = new MarginLayoutParams(320, 480);
    ASSERT_NE(nullptr, mMarginLayoutParams);
    EXPECT_EQ(320, mMarginLayoutParams->width);
    EXPECT_EQ(480, mMarginLayoutParams->height);
    delete mMarginLayoutParams;
    mMarginLayoutParams = nullptr;

    MarginLayoutParams temp(320, 480);
    mMarginLayoutParams = new MarginLayoutParams(temp);
    ASSERT_NE(nullptr, mMarginLayoutParams);
    EXPECT_EQ(320, mMarginLayoutParams->width);
    EXPECT_EQ(480, mMarginLayoutParams->height);
    delete mMarginLayoutParams;
    mMarginLayoutParams = nullptr;

    LayoutParams lp(320, 480);
    mMarginLayoutParams = new MarginLayoutParams(lp);
    ASSERT_NE(nullptr, mMarginLayoutParams);
    EXPECT_EQ(320, mMarginLayoutParams->width);
    EXPECT_EQ(480, mMarginLayoutParams->height);
    delete mMarginLayoutParams;
    mMarginLayoutParams = nullptr;
}

TEST_F(ViewGroupMarginLayoutParamsCts, testSetMargins) {
    mMarginLayoutParams = new MarginLayoutParams(320, 480);
    mMarginLayoutParams->setMargins(20, 30, 120, 140);
    EXPECT_EQ(20, mMarginLayoutParams->leftMargin);
    EXPECT_EQ(30, mMarginLayoutParams->topMargin);
    EXPECT_EQ(120, mMarginLayoutParams->rightMargin);
    EXPECT_EQ(140, mMarginLayoutParams->bottomMargin);

    EXPECT_EQ(20, mMarginLayoutParams->getMarginStart());
    EXPECT_EQ(120, mMarginLayoutParams->getMarginEnd());

    EXPECT_FALSE(mMarginLayoutParams->isMarginRelative());
    delete mMarginLayoutParams;
}

TEST_F(ViewGroupMarginLayoutParamsCts, testSetMarginsRelative) {
    mMarginLayoutParams = new MarginLayoutParams(320, 480);
    mMarginLayoutParams->setMargins(0, 30, 0, 140);
    mMarginLayoutParams->setMarginStart(20);
    mMarginLayoutParams->setMarginEnd(120);
    EXPECT_EQ(20, mMarginLayoutParams->getMarginStart());
    EXPECT_EQ(30, mMarginLayoutParams->topMargin);
    EXPECT_EQ(120, mMarginLayoutParams->getMarginEnd());
    EXPECT_EQ(140, mMarginLayoutParams->bottomMargin);

    EXPECT_EQ(0, mMarginLayoutParams->leftMargin);
    EXPECT_EQ(0, mMarginLayoutParams->rightMargin);

    EXPECT_TRUE(mMarginLayoutParams->isMarginRelative());
    delete mMarginLayoutParams;
}

TEST_F(ViewGroupMarginLayoutParamsCts, testResolveMarginsRelative) {
    LinearLayout vg(mContext);

    // LTR / normal margin case
    mMarginLayoutParams = new MarginLayoutParams(320, 480);
    mMarginLayoutParams->setMargins(20, 30, 120, 140);
    vg.setLayoutParams(mMarginLayoutParams);

    EXPECT_EQ(20, mMarginLayoutParams->leftMargin);
    EXPECT_EQ(30, mMarginLayoutParams->topMargin);
    EXPECT_EQ(120, mMarginLayoutParams->rightMargin);
    EXPECT_EQ(140, mMarginLayoutParams->bottomMargin);

    EXPECT_EQ(20, mMarginLayoutParams->getMarginStart());
    EXPECT_EQ(120, mMarginLayoutParams->getMarginEnd());

    EXPECT_FALSE(mMarginLayoutParams->isMarginRelative());

    // LTR / relative margin case
    mMarginLayoutParams->setMargins(0, 30, 0, 140);
    mMarginLayoutParams->setMarginStart(20);
    mMarginLayoutParams->setMarginEnd(120);
    vg.setLayoutParams(mMarginLayoutParams);

    EXPECT_EQ(20, mMarginLayoutParams->getMarginStart());
    EXPECT_EQ(30, mMarginLayoutParams->topMargin);
    EXPECT_EQ(120, mMarginLayoutParams->getMarginEnd());
    EXPECT_EQ(140, mMarginLayoutParams->bottomMargin);

    EXPECT_EQ(20, mMarginLayoutParams->leftMargin);
    EXPECT_EQ(120, mMarginLayoutParams->rightMargin);

    EXPECT_TRUE(mMarginLayoutParams->isMarginRelative());

    // RTL / normal margin case
    vg.setLayoutDirection(View::LAYOUT_DIRECTION_RTL);

    mMarginLayoutParams = new MarginLayoutParams(320, 480);
    mMarginLayoutParams->setMargins(20, 30, 120, 140);
    vg.setLayoutParams(mMarginLayoutParams);

    EXPECT_EQ(20, mMarginLayoutParams->leftMargin);
    EXPECT_EQ(30, mMarginLayoutParams->topMargin);
    EXPECT_EQ(120, mMarginLayoutParams->rightMargin);
    EXPECT_EQ(140, mMarginLayoutParams->bottomMargin);

    EXPECT_EQ(120, mMarginLayoutParams->getMarginStart());
    EXPECT_EQ(20, mMarginLayoutParams->getMarginEnd());

    EXPECT_FALSE(mMarginLayoutParams->isMarginRelative());

    // RTL / relative margin case
    mMarginLayoutParams->setMargins(0, 30, 0, 140);
    mMarginLayoutParams->setMarginStart(20);
    mMarginLayoutParams->setMarginEnd(120);
    vg.setLayoutParams(mMarginLayoutParams);

    EXPECT_EQ(20, mMarginLayoutParams->getMarginStart());
    EXPECT_EQ(30, mMarginLayoutParams->topMargin);
    EXPECT_EQ(120, mMarginLayoutParams->getMarginEnd());
    EXPECT_EQ(140, mMarginLayoutParams->bottomMargin);

    EXPECT_EQ(120, mMarginLayoutParams->leftMargin);
    EXPECT_EQ(20, mMarginLayoutParams->rightMargin);

    EXPECT_TRUE(mMarginLayoutParams->isMarginRelative());
    // vg's dtor frees the transferred lp.
}

TEST_F(ViewGroupMarginLayoutParamsCts, testResolveMarginsExplicit) {
    // LTR / relative margin case
    mMarginLayoutParams = new MarginLayoutParams(320, 480);
    mMarginLayoutParams->setMargins(0, 30, 0, 140);
    mMarginLayoutParams->setMarginStart(20);
    mMarginLayoutParams->setMarginEnd(120);
    mMarginLayoutParams->resolveLayoutDirection(View::LAYOUT_DIRECTION_LTR);

    EXPECT_EQ(20, mMarginLayoutParams->getMarginStart());
    EXPECT_EQ(30, mMarginLayoutParams->topMargin);
    EXPECT_EQ(120, mMarginLayoutParams->getMarginEnd());
    EXPECT_EQ(140, mMarginLayoutParams->bottomMargin);

    EXPECT_EQ(20, mMarginLayoutParams->leftMargin);
    EXPECT_EQ(120, mMarginLayoutParams->rightMargin);

    EXPECT_TRUE(mMarginLayoutParams->isMarginRelative());
    delete mMarginLayoutParams;

    // RTL / relative margin case
    mMarginLayoutParams = new MarginLayoutParams(320, 480);
    mMarginLayoutParams->setMargins(0, 30, 0, 140);
    mMarginLayoutParams->setMarginStart(20);
    mMarginLayoutParams->setMarginEnd(120);
    mMarginLayoutParams->resolveLayoutDirection(View::LAYOUT_DIRECTION_RTL);

    EXPECT_EQ(20, mMarginLayoutParams->getMarginStart());
    EXPECT_EQ(30, mMarginLayoutParams->topMargin);
    EXPECT_EQ(120, mMarginLayoutParams->getMarginEnd());
    EXPECT_EQ(140, mMarginLayoutParams->bottomMargin);

    EXPECT_EQ(120, mMarginLayoutParams->leftMargin);
    EXPECT_EQ(20, mMarginLayoutParams->rightMargin);

    EXPECT_TRUE(mMarginLayoutParams->isMarginRelative());
    delete mMarginLayoutParams;
}

TEST_F(ViewGroupMarginLayoutParamsCts, testVerticalHorizontalMargins) {
    GTEST_SKIP() << "Requires R.layout.viewgroup_margin_layout_"
                    "verticalhorizontal + R.dimen.margin{Start,End,All,"
                    "Horizontal,Vertical}, not present in the gui test pak";
}

}  // namespace
