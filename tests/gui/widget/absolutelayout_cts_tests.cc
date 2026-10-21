// AOSP CTS AbsoluteLayoutTest port (android-16).
// Source: /home/houzh/Android/Cts/tests/tests/widget/src/android/widget/cts/
//   AbsoluteLayoutTest.java (Apache 2.0) — 6 @Test methods: 5 EXECUTABLE +
//   1 DISABLED parked (the null-LP NPE arm).
//
// FULL @Test LEDGER (AOSP method -> status/mapping):
//   testConstructor ....................... EXECUTABLE Constructor
//        All five ctor arms. The CTS's getAttributeSet() feeds the parsed
//        absolute_layout.xml; the gui test pak ships no such layout, so the
//        imageview_cts parser supplies the parser-backed AttributeSet (its
//        root carries the exact attributes this arm observes being read:
//        a LinearLayout root with match_parent/match_parent and no
//        layout_x/layout_y — the button/tablerow adapted-asset idiom).
//   testCheckLayoutParams .................. EXECUTABLE CheckLayoutParams
//        The true arm (AbsoluteLayout.LayoutParams), the plain-LP false arm
//        and the null arm. AOSP's null arrives at an instanceof (false); the
//        port's pointer parameter makes the null arm well-defined
//        (dynamic_cast of nullptr is nullptr -> false) — same observable
//        result through a different signature shape.
//   testGenerateLayoutParamsFromAttributeSet  EXECUTABLE GenerateLayoutParamsFromAttributeSet
//        The CTS parses R.layout.absolute_layout and asserts the generated
//        params carry the ROOT tag's layout_width/layout_height (both
//        match_parent) with no x/y. Adapted over the imageview_cts parser
//        (same observable root attrs); the port's merged
//        XmlPullParser+AttributeSet (xmlpullparser.h:29) plays
//        Xml.asAttributeSet through the *parser itself.
//   testGenerateLayoutParamsFromLayoutParams  EXECUTABLE GenerateLayoutParamsFromLayoutParams
//        generateLayoutParams(base-typed LP) must route to the
//        (ViewGroup.LayoutParams source) ctor — width/height copied, x/y
//        zeroed (AOSP 36 AbsoluteLayout.java:218-220 leaves the fields at
//        Java-zero; the port zeroes them explicitly, absolutelayout.cc:39-43
//        — same observable).
//   testGenerateLayoutParamsFromNull ....... DISABLED_ GenerateLayoutParamsFromNull
//        (parked evidence case, 2026-10-21 fill). AOSP expects
//        NullPointerException from generateLayoutParams(null); the port's
//        pointer-typed overload immediately derefs
//        (new AbsoluteLayout::LayoutParams(*p), absolutelayout.cc:114-116)
//        — null is UB (SEGV), an NPE is unrepresentable. The shared
//        null-pointer-UB family (the gridview ConstructorNullContext1..3 /
//        adapterview ConstructorWithNullContext parking).
//   testGenerateDefaultLayoutParams ........ EXECUTABLE GenerateDefaultLayoutParams
//        WRAP_CONTENT/WRAP_CONTENT/0/0 (absolutelayout.cc:102-104, AOSP 36
//        AbsoluteLayout.java:105-108).
//
// CDROID mappings:
//   - AbsoluteLayoutCtsActivity's two panes (absolute_layout.xml: the plain
//     R.id.absolute_view and the custom R.id.absolute_view_custom, each with
//     one TextView child at layout_x=10dip/layout_y=20dip) -> two code-built
//     fixture layouts staged on the content pane with explicit
//     FrameLayout::LayoutParams geometry (the shared pane can measure 0-wide
//     in panel-less runs — the actv PFLAG_HAS_BOUNDS lesson), a TextView
//     child each, pumpFor(80) after staging. Nothing here takes focus (no
//     requestFocus anywhere in the suite), so the focus ordering rule is not
//     in play.
//   - MyAbsoluteLayout (the CTS inner class exposing the protected hooks)
//     -> using-declarations on checkLayoutParams/generateDefaultLayoutParams/
//     generateLayoutParams.
//   - Generated LayoutParams objects are CALLER-OWNED (AOSP's GC) — every
//     arm deletes what it generated; the fixture's mAbsoluteLayoutParams is
//     never handed to a view (queries only), and the children's params are
//     host-owned through addView.
//   - The dip-valued child offsets of the activity layout map to plain px
//     (10, 20) — the values this suite observes are identities, not density
//     math.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <widget/absolutelayout.h>
#include <widget/framelayout.h>
#include <widget/textview.h>
#include <core/xmlpullparser.h>
#include <guienvironment.h>
#include "R.h"

using namespace cdroid;

namespace {

const int DEFAULT_X = 5;
const int DEFAULT_Y = 10;
const int DEFAULT_WIDTH = 20;
const int DEFAULT_HEIGHT = 30;

// CTS WidgetTestUtils.beginDocument(parser, "LinearLayout"): walk to the
// first START_TAG (next() skips the prolog and comments) — the idiom shared
// with the tablerow/tablelayout suites.
static int beginDocument(XmlPullParser& parser) {
    int type;
    do {
        type = parser.next();
    } while (type != XmlPullParser::START_TAG && type != XmlPullParser::END_DOCUMENT);
    return type;
}

// AOSP MyAbsoluteLayout: exposes the protected generate*/checkLayoutParams
// hooks to the test.
class MyAbsoluteLayout : public AbsoluteLayout {
public:
    using AbsoluteLayout::AbsoluteLayout;
    using AbsoluteLayout::checkLayoutParams;
    using AbsoluteLayout::generateDefaultLayoutParams;
    using AbsoluteLayout::generateLayoutParams;
};

class AbsoluteLayoutCts : public testing::Test {
protected:
    Context* mCtx = &App::getInstance();
    AbsoluteLayout* mAbsoluteLayout = nullptr;
    MyAbsoluteLayout* mMyAbsoluteLayout = nullptr;
    // AOSP setup(): new LayoutParams(DEFAULT_WIDTH, DEFAULT_HEIGHT,
    // DEFAULT_X, DEFAULT_Y) kept as a fixture field. Never handed to a view
    // (the check/generate arms only query it), so plain value semantics.
    AbsoluteLayout::LayoutParams mAbsoluteLayoutParams{DEFAULT_WIDTH, DEFAULT_HEIGHT,
                                                       DEFAULT_X, DEFAULT_Y};

    void SetUp() override {
        mAbsoluteLayout = new AbsoluteLayout(mCtx);
        mMyAbsoluteLayout = new MyAbsoluteLayout(mCtx);
        // The activity layout's TextView children (layout_x=10dip,
        // layout_y=20dip, wrap_content) — gives the staged panes a child so
        // the pump runs AbsoluteLayout::onMeasure/onLayout for real.
        mAbsoluteLayout->addView(makeActivityChild(), new AbsoluteLayout::LayoutParams(
                AbsoluteLayout::LayoutParams::WRAP_CONTENT,
                AbsoluteLayout::LayoutParams::WRAP_CONTENT, 10, 20));
        mMyAbsoluteLayout->addView(makeActivityChild(), new AbsoluteLayout::LayoutParams(
                AbsoluteLayout::LayoutParams::WRAP_CONTENT,
                AbsoluteLayout::LayoutParams::WRAP_CONTENT, 10, 20));
        // Explicit geometry: a MATCH_PARENT child of the (possibly 0-wide)
        // shared pane would lay out 0x0.
        GUIEnvironment::content()->addView(mAbsoluteLayout, 0,
                new FrameLayout::LayoutParams(320, 200));
        GUIEnvironment::content()->addView(mMyAbsoluteLayout, 1,
                new FrameLayout::LayoutParams(320, 200));
        pumpFor(80);
    }

    void TearDown() override {
        GUIEnvironment::content()->removeView(mAbsoluteLayout);
        GUIEnvironment::content()->removeView(mMyAbsoluteLayout);
        delete mAbsoluteLayout;
        delete mMyAbsoluteLayout;
        pumpFor(50);
    }

private:
    // The absolute_layout.xml children (@string/hello_world).
    TextView* makeActivityChild() {
        auto* tv = new TextView(mCtx);
        tv->setText("Hello World!");
        return tv;
    }
};

}  // namespace

// CTS testConstructor: all five ctor arms (plain, attrs, attrs+0, null+1,
// attrs-1). The CTS's getAttributeSet() parses R.layout.absolute_layout and
// checks the root is "LinearLayout"; the gui test pak ships no such layout,
// so the imageview_cts parser (LinearLayout root, match_parent/match_parent,
// no layout_x/layout_y) supplies the parser-backed AttributeSet.
TEST_F(AbsoluteLayoutCts, Constructor) {
    auto parser = mCtx->getResources().getLayout(gui_test::R::layout::imageview_cts);
    ASSERT_NE(nullptr, parser.get());
    ASSERT_EQ(XmlPullParser::START_TAG, beginDocument(*parser));
    ASSERT_EQ("LinearLayout", parser->getName());   // beginDocument's root check
    const AttributeSet* attrs = parser.get();      // Xml.asAttributeSet(parser)

    AbsoluteLayout a(mCtx);
    AbsoluteLayout b(mCtx, attrs);
    AbsoluteLayout c(mCtx, attrs, 0);
    AbsoluteLayout d(mCtx, nullptr, 1);
    AbsoluteLayout e(mCtx, attrs, -1);
}

// CTS testCheckLayoutParams: an AbsoluteLayout.LayoutParams passes, a plain
// ViewGroup.LayoutParams fails, null fails. The null arm is well-defined
// through the port's pointer parameter (dynamic_cast of nullptr -> false),
// matching AOSP's null instanceof result.
TEST_F(AbsoluteLayoutCts, CheckLayoutParams) {
    EXPECT_TRUE(mMyAbsoluteLayout->checkLayoutParams(&mAbsoluteLayoutParams));

    ViewGroup::LayoutParams layoutParams(1, 2);
    EXPECT_FALSE(mMyAbsoluteLayout->checkLayoutParams(&layoutParams));
    EXPECT_FALSE(mMyAbsoluteLayout->checkLayoutParams(nullptr));
}

// CTS testGenerateLayoutParamsFromAttributeSet: params generated from the
// parsed layout's ROOT tag carry its layout_width/layout_height (both
// match_parent) and default x/y — the root has no layout_x/layout_y.
TEST_F(AbsoluteLayoutCts, GenerateLayoutParamsFromAttributeSet) {
    auto parser = mCtx->getResources().getLayout(gui_test::R::layout::imageview_cts);
    ASSERT_NE(nullptr, parser.get());
    ASSERT_EQ(XmlPullParser::START_TAG, beginDocument(*parser));

    AbsoluteLayout::LayoutParams* params = mAbsoluteLayout->generateLayoutParams(*parser);
    ASSERT_NE(nullptr, params);
    EXPECT_EQ(AbsoluteLayout::LayoutParams::MATCH_PARENT, params->width);
    EXPECT_EQ(AbsoluteLayout::LayoutParams::MATCH_PARENT, params->height);
    EXPECT_EQ(0, params->x);
    EXPECT_EQ(0, params->y);
    delete params;   // generated params are caller-owned
}

// CTS testGenerateLayoutParamsFromLayoutParams: the base-typed source
// converts through the (ViewGroup.LayoutParams source) ctor — width/height
// carried, x/y reset to 0 (AOSP 36 AbsoluteLayout.java:218-220; the port's
// explicit zeroing at absolutelayout.cc:39-43 is the same observable).
TEST_F(AbsoluteLayoutCts, GenerateLayoutParamsFromLayoutParams) {
    AbsoluteLayout::LayoutParams* params =
            mMyAbsoluteLayout->generateLayoutParams(&mAbsoluteLayoutParams);
    ASSERT_NE(nullptr, params);
    EXPECT_EQ(DEFAULT_WIDTH, params->width);
    EXPECT_EQ(DEFAULT_HEIGHT, params->height);
    EXPECT_EQ(0, params->x);
    EXPECT_EQ(0, params->y);
    delete params;
}

// CTS testGenerateLayoutParamsFromNull (AbsoluteLayoutTest.java:135-139):
// AOSP expects NullPointerException from generateLayoutParams((LayoutParams)
// null). The port's pointer-typed overload immediately derefs the argument
// (new AbsoluteLayout::LayoutParams(*p), absolutelayout.cc:114-116), so
// null is UB (SEGV), not a catchable exception. Parked disabled: compiled,
// never run (the gridview/adapterview suites park their null-Context arms
// the same way).
TEST_F(AbsoluteLayoutCts, DISABLED_GenerateLayoutParamsFromNull) {
    mMyAbsoluteLayout->generateLayoutParams(nullptr);
}

// CTS testGenerateDefaultLayoutParams: WRAP_CONTENT/WRAP_CONTENT at (0, 0).
TEST_F(AbsoluteLayoutCts, GenerateDefaultLayoutParams) {
    AbsoluteLayout::LayoutParams* params = mMyAbsoluteLayout->generateDefaultLayoutParams();
    ASSERT_NE(nullptr, params);
    EXPECT_EQ(AbsoluteLayout::LayoutParams::WRAP_CONTENT, params->width);
    EXPECT_EQ(AbsoluteLayout::LayoutParams::WRAP_CONTENT, params->height);
    EXPECT_EQ(0, params->x);
    EXPECT_EQ(0, params->y);
    delete params;
}
