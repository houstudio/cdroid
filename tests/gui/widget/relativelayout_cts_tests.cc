// AOSP CTS RelativeLayoutTest port (android-16).
// Source: /home/houzh/Android/Cts/tests/tests/widget/src/android/widget/cts/
//   RelativeLayoutTest.java (Apache 2.0) — 16 @Test methods:
//   14 fully executable + 1 executable-divergence (the null-source LP
//   generator) + 1 not-portable note (null-context ctor). One DISABLED_
//   divergence case carries the AOSP NPE expectation. The two legacy
//   out-of-suite LayoutParams cases (AddRuleAndRules extras, CtorCopiesMargins)
//   are kept for coverage continuity.
//
// FULL @Test LEDGER (AOSP method -> status/mapping):
//   testConstructor ................... EXECUTABLE Constructor
//        All four arms: the three code ctors plus the XML-AttributeSet arm,
//        which rides the in-pak scene1 layout (tests/gui/assets/layout/
//        scene1.xml — its root is the same shape as the CTS relative_layout
//        root: <RelativeLayout layout_width=match_parent
//        layout_height=match_parent>) through Resources::getLayout +
//        beginDocument (the legacytransform XmlUtils.beginDocument idiom;
//        the parser IS the AttributeSet view).
//   testConstructorNullContext ......... NOT-PORTABLE note
//        AOSP expects NPE from new RelativeLayout(null, null); a null
//        Context* in C++ is a raw null dereference inside the View init
//        chain (uncatchable SIGSEGV, not a Java throwable) — same
//        classification as the ACTV suite's ConstructorWithNullContext.
//   testSetIgnoreGravity ............... EXECUTABLE SetIgnoreGravity
//        The CTS XML state (sublayout gravity=right,
//        ignoreGravity=view12) is rebuilt in code: setGravity(RIGHT) +
//        setIgnoreGravity(view12-id) before the relayout, then the exact
//        AOSP choreography (ignore=view13 -> swap sides; ignore=0 ->
//        both right). Folds the old out-of-suite IgnoreGravityWithIds
//        case, which duplicated this sequence before the ids lived in
//        SetUp.
//   testAccessGravity .................. EXECUTABLE AccessGravity
//        Full four-phase AOSP sequence (default LEFT|TOP, BOTTOM|RIGHT,
//        BOTTOM -> BOTTOM|START normalization, CENTER_HORIZONTAL ->
//        CENTER_HORIZONTAL|TOP, CENTER_VERTICAL -> CENTER_VERTICAL|START)
//        over the port's setGravity defaulting (relativelayout.cc:87-100).
//   testSetHorizontalGravity ........... EXECUTABLE SetHorizontalGravity
//   testSetVerticalGravity ............. EXECUTABLE SetVerticalGravity
//        AOSP's ViewAsserts left/right/top/bottom/center-aligned checks map
//        to direct geometry asserts; the CENTER_VERTICAL arms use AOSP's
//        |bottomSpace - topSpace| <= 1 tolerance form.
//   testGetBaseline .................... EXECUTABLE GetBaseline
//        Empty/unlaid-out layout -> -1; the laid-out fixture's baseline
//        equals its top-most child's baseline (mBaselineView selection,
//        relativelayout.cc:276-289) — the port face of AOSP's
//        relative_sublayout_attrs assertion.
//   testGenerateLayoutParams1 .......... EXECUTABLE GenerateLayoutParams1
//        AOSP parses the relative_layout XML root and asserts
//        MATCH_PARENT/MATCH_PARENT; the scene1 root gives the identical
//        attribute shape through the same parser machinery.
//   testGenerateLayoutParams2 .......... EXECUTABLE GenerateLayoutParams2
//   testGenerateLayoutParamsFromNull ... EXECUTABLE GenerateLayoutParamsFromNull
//        + DISABLED_ divergence ledger below. AOSP expects NPE (Java's
//        copy chain dereferences the null source); the port deliberately
//        returns a WRAP_CONTENT default instead (relativelayout.cc:803-810,
//        comment cites this CTS case) — logged as a framework gap. The
//        executable case pins the port's documented no-fault contract.
//   testGenerateDefaultLayoutParams .... EXECUTABLE GenerateDefaultLayoutParams
//   testGenerateLayoutParamsFromMarginParams . EXECUTABLE
//        GenerateLayoutParamsFromMarginParams (margin preservation through
//        sPreserveMarginParamsInLayoutParamConversion).
//   testCheckLayoutParams .............. EXECUTABLE CheckLayoutParams
//        (plain false / RelativeLayout true / AbsListView false)
//   testGetRule ........................ EXECUTABLE AddRuleAndRules
//        (existing in-tree name; a superset: the three AOSP getRule arms
//        plus the out-of-suite single-arg addRule and removeRule arms)
//   testBaselineAlignment .............. EXECUTABLE BaselineAlignment
//        The CTS R.layout.relative_layout_baseline tree (4 Buttons with
//        ALIGN_BASELINE/ALIGN_BOTTOM/ALIGN_TOP rule overlaps guarding the
//        baseline-alignment regression) rebuilt in code, fixed pixel
//        sizes for the dp values; asserts all four heights > 0 like AOSP.
//   testBidiWidth ...................... EXECUTABLE BidiWidth
//        The CTS bidi tree (wrap-content sublayout around a 100x100 child
//        with marginStart=60/marginEnd=20) rebuilt in code; LTR then RTL
//        layout direction, widths must match (the port has the full RTL
//        face: View::setLayoutDirection view.cc:5235, MarginLayoutParams
//        start/end margin resolution, per-direction rule resolution).
//
// CDROID mappings:
//   - RelativeLayoutCtsActivity's sublayouts are code-built on the shared
//     stage: the fixture RelativeLayout (500x400) carries view10/view11
//     (100x60 TextViews, ids 1001/1002, view11 BELOW view10) — the
//     relative_sublayout_gravity / _ignore_gravity shapes.
//   - Stage attaches use FrameLayout::LayoutParams (the content pane's own
//     type; raw ViewGroup::LayoutParams gets copied and leaks).
//   - AOSP RelativeLayout.TRUE == port RelativeLayout::LTRUE (-1).
//   - WidgetTestUtils.runOnMainAndDrawSync / runOnMainAndLayoutSync map to
//     requestLayout + pumpFor (setIgnoreGravity requests nothing on either
//     platform — the CTS calls requestLayout itself; so does the port).
//   - Ownership: generate* return values are caller-owned (deleted);
//     fixture children are parent-owned (never deleted here).
#include <gtest/gtest.h>
#include <cstdlib>
#include <cdroid.h>
#include <widget/relativelayout.h>
#include <widget/abslistview.h>
#include <widget/button.h>
#include <widget/framelayout.h>
#include <widget/textview.h>
#include <guienvironment.h>
#include "R.h"

using namespace cdroid;

namespace {

// The CTS MyRelativeLayout: exposes the protected generate*/check hooks.
class MyRelativeLayout : public RelativeLayout {
public:
    using RelativeLayout::RelativeLayout;
    ViewGroup::LayoutParams* pubGenerateDefault() const {
        return generateDefaultLayoutParams();
    }
    bool pubCheck(const ViewGroup::LayoutParams* p) const { return checkLayoutParams(p); }
    ViewGroup::LayoutParams* pubGenerateFrom(const ViewGroup::LayoutParams* lp) const {
        return generateLayoutParams(lp);
    }
};

// CTS XmlUtils.beginDocument(parser, "RelativeLayout"): walk to the first
// START_TAG so the parser's attribute view is live (the legacytransform
// suite's idiom).
int beginDocument(XmlPullParser& parser) {
    int type;
    while (((type = parser.next()) != XmlPullParser::START_TAG)
            && (type != XmlPullParser::END_DOCUMENT)) {}
    return type;
}

class RelativeLayoutCts : public testing::Test {
protected:
    MyRelativeLayout* mLayout = nullptr;
    TextView* mView10 = nullptr;   // CTS relative_view10 / relative_view12
    TextView* mView11 = nullptr;   // CTS relative_view11 / relative_view13

    void SetUp() override {
        mLayout = new MyRelativeLayout(&App::getInstance());
        mLayout->setLayoutParams(new FrameLayout::LayoutParams(500, 400));

        mView10 = new TextView(&App::getInstance());
        mView10->setText("v10");
        mView10->setId(1001);
        mView10->setLayoutParams(new RelativeLayout::LayoutParams(100, 60));
        mLayout->addView(mView10);

        mView11 = new TextView(&App::getInstance());
        mView11->setText("v11");
        mView11->setId(1002);
        auto* lp11 = new RelativeLayout::LayoutParams(100, 60);
        lp11->addRule(RelativeLayout::BELOW, 1001);   // CTS XML layout_below
        mView11->setLayoutParams(lp11);
        mLayout->addView(mView11);

        GUIEnvironment::content()->addView(mLayout, 0);
        pumpFor(150);
    }

    void TearDown() override {
        GUIEnvironment::content()->removeView(mLayout);
        delete mLayout;   // children are parent-owned
        pumpFor(50);
    }

    // WidgetTestUtils.runOnMainAndLayoutSync: apply, relayout, settle.
    void relayout() {
        mLayout->requestLayout();
        pumpFor(150);
    }

    // ViewAsserts.assertHorizontalCenterAligned (1px tolerance).
    bool horizontallyCentered(const View* child) const {
        const int parentMiddle = mLayout->getLeft() + mLayout->getWidth() / 2;
        const int childMiddle = child->getLeft() + child->getWidth() / 2;
        return std::abs(parentMiddle - childMiddle) <= 1;
    }
};

// CTS testConstructor: every ctor arm. The XML-AttributeSet arm rides the
// scene1 root (same shape as the CTS relative_layout root element).
TEST_F(RelativeLayoutCts, Constructor) {
    RelativeLayout a(&App::getInstance());
    RelativeLayout b(&App::getInstance(), nullptr);
    RelativeLayout c(&App::getInstance(), nullptr, 0);

    // XmlPullParser parser = mActivity.getResources().getXml(R.layout...);
    // AttributeSet attrs = Xml.asAttributeSet(parser);
    auto parser = App::getInstance().getResources().getLayout(
            gui_test::R::layout::scene1);
    ASSERT_NE(nullptr, parser);
    ASSERT_EQ(XmlPullParser::START_TAG, beginDocument(*parser));
    RelativeLayout d(&App::getInstance(), parser.get());
}

// CTS testSetIgnoreGravity (the XML initial state — gravity=right +
// ignoreGravity=view12 — rebuilt in code; ids live in SetUp).
TEST_F(RelativeLayoutCts, SetIgnoreGravity) {
    mLayout->setGravity(Gravity::RIGHT);
    mLayout->setIgnoreGravity(1001);   // android:ignoreGravity="@id/view12"
    relayout();

    // view12 left-aligned (ignores the container gravity), view13 right.
    ASSERT_EQ(0, mView10->getLeft());
    ASSERT_EQ(mView11->getRight(), mLayout->getWidth());

    mLayout->setIgnoreGravity(1002);
    relayout();
    ASSERT_EQ(mView10->getRight(), mLayout->getWidth());
    ASSERT_EQ(0, mView11->getLeft());

    // setIgnoreGravity(0): no child matches id 0 -> gravity applies to all.
    mLayout->setIgnoreGravity(0);
    relayout();
    ASSERT_EQ(mView10->getRight(), mLayout->getWidth());
    ASSERT_EQ(mView11->getRight(), mLayout->getWidth());
}

// CTS testAccessGravity: default LEFT|TOP then the four gravity phases.
TEST_F(RelativeLayoutCts, AccessGravity) {
    // Default: -- LEFT & TOP
    ASSERT_EQ(0, mView10->getLeft());
    ASSERT_EQ(0, mView10->getTop());
    ASSERT_EQ(0, mView11->getLeft());
    ASSERT_EQ(mView10->getBottom(), mView11->getTop());

    // -- BOTTOM && RIGHT
    mLayout->setGravity(Gravity::BOTTOM | Gravity::RIGHT);
    relayout();
    ASSERT_EQ(Gravity::BOTTOM | Gravity::RIGHT, mLayout->getGravity());
    ASSERT_EQ(mView10->getRight(), mLayout->getWidth());
    ASSERT_EQ(mView10->getBottom(), mView11->getTop());   // still stacked
    ASSERT_EQ(mView11->getRight(), mLayout->getWidth());
    ASSERT_EQ(mView11->getBottom(), mLayout->getHeight());

    // -- BOTTOM (horizontal normalizes to START)
    mLayout->setGravity(Gravity::BOTTOM);
    relayout();
    ASSERT_EQ(Gravity::BOTTOM | Gravity::START, mLayout->getGravity());
    ASSERT_EQ(0, mView10->getLeft());
    ASSERT_EQ(mView10->getBottom(), mView11->getTop());
    ASSERT_EQ(0, mView11->getLeft());
    ASSERT_EQ(mView11->getBottom(), mLayout->getHeight());

    // CENTER_HORIZONTAL (vertical normalizes to TOP)
    mLayout->setGravity(Gravity::CENTER_HORIZONTAL);
    relayout();
    ASSERT_EQ(Gravity::CENTER_HORIZONTAL | Gravity::TOP, mLayout->getGravity());
    ASSERT_TRUE(horizontallyCentered(mView10));
    ASSERT_EQ(0, mView10->getTop());
    ASSERT_TRUE(horizontallyCentered(mView11));
    ASSERT_EQ(mView10->getBottom(), mView11->getTop());

    // CENTER_VERTICAL (horizontal normalizes to START)
    mLayout->setGravity(Gravity::CENTER_VERTICAL);
    relayout();
    ASSERT_EQ(Gravity::CENTER_VERTICAL | Gravity::START, mLayout->getGravity());
    ASSERT_EQ(0, mView10->getLeft());
    const int topSpace = mView10->getTop();
    const int bottomSpace = mLayout->getHeight() - mView11->getBottom();
    ASSERT_LE(std::abs(bottomSpace - topSpace), 1);
    ASSERT_EQ(0, mView11->getLeft());
    ASSERT_EQ(mView10->getBottom(), mView11->getTop());
}

// CTS testSetHorizontalGravity: LEFT default, then RIGHT, then
// CENTER_HORIZONTAL (top and stacking preserved throughout).
TEST_F(RelativeLayoutCts, SetHorizontalGravity) {
    // Default: -- LEFT
    ASSERT_EQ(0, mView10->getLeft());
    ASSERT_EQ(0, mView10->getTop());
    ASSERT_EQ(0, mView11->getLeft());
    ASSERT_EQ(mView10->getBottom(), mView11->getTop());

    // RIGHT
    mLayout->setHorizontalGravity(Gravity::RIGHT);
    relayout();
    ASSERT_EQ(Gravity::RIGHT,
              Gravity::HORIZONTAL_GRAVITY_MASK & mLayout->getGravity());
    ASSERT_EQ(mView10->getRight(), mLayout->getWidth());
    ASSERT_EQ(0, mView10->getTop());
    ASSERT_EQ(mView11->getRight(), mLayout->getWidth());
    ASSERT_EQ(mView10->getBottom(), mView11->getTop());

    // CENTER_HORIZONTAL
    mLayout->setHorizontalGravity(Gravity::CENTER_HORIZONTAL);
    relayout();
    ASSERT_EQ(Gravity::CENTER_HORIZONTAL,
              Gravity::HORIZONTAL_GRAVITY_MASK & mLayout->getGravity());
    ASSERT_TRUE(horizontallyCentered(mView10));
    ASSERT_EQ(0, mView10->getTop());
    ASSERT_TRUE(horizontallyCentered(mView11));
    ASSERT_EQ(mView10->getBottom(), mView11->getTop());
}

// CTS testSetVerticalGravity: TOP default, then BOTTOM, then CENTER_VERTICAL.
TEST_F(RelativeLayoutCts, SetVerticalGravity) {
    // Default: -- TOP
    ASSERT_EQ(0, mView10->getLeft());
    ASSERT_EQ(0, mView10->getTop());
    ASSERT_EQ(0, mView11->getLeft());
    ASSERT_EQ(mView10->getBottom(), mView11->getTop());

    // BOTTOM
    mLayout->setVerticalGravity(Gravity::BOTTOM);
    relayout();
    ASSERT_EQ(Gravity::BOTTOM,
              Gravity::VERTICAL_GRAVITY_MASK & mLayout->getGravity());
    ASSERT_EQ(0, mView10->getLeft());
    ASSERT_EQ(mView10->getBottom(), mView11->getTop());
    ASSERT_EQ(0, mView11->getLeft());
    ASSERT_EQ(mView11->getBottom(), mLayout->getHeight());

    // CENTER_VERTICAL
    mLayout->setVerticalGravity(Gravity::CENTER_VERTICAL);
    relayout();
    ASSERT_EQ(Gravity::CENTER_VERTICAL,
              Gravity::VERTICAL_GRAVITY_MASK & mLayout->getGravity());
    ASSERT_EQ(0, mView10->getLeft());
    const int topSpace = mView10->getTop();
    const int bottomSpace = mLayout->getHeight() - mView11->getBottom();
    ASSERT_LE(std::abs(bottomSpace - topSpace), 1);
    ASSERT_EQ(0, mView11->getLeft());
    ASSERT_EQ(mView10->getBottom(), mView11->getTop());
}

// CTS testGetBaseline: bare layout -> -1; laid-out layout -> the top-most
// child's baseline (mBaselineView, relativelayout.cc:276-289).
TEST_F(RelativeLayoutCts, GetBaseline) {
    RelativeLayout fresh(&App::getInstance());
    ASSERT_EQ(-1, fresh.getBaseline());

    // The fixture is laid out: view10 is the top-most child, so the
    // container's baseline is view10's baseline (the relative_view1 arm).
    ASSERT_NE(-1, mLayout->getBaseline());
    ASSERT_EQ(mView10->getBaseline(), mLayout->getBaseline());
}

// CTS testGenerateLayoutParams1: parser over the layout root ->
// MATCH_PARENT x MATCH_PARENT (scene1's root carries the identical
// attribute shape).
TEST_F(RelativeLayoutCts, GenerateLayoutParams1) {
    RelativeLayout relativeLayout(&App::getInstance());
    auto parser = App::getInstance().getResources().getLayout(
            gui_test::R::layout::scene1);
    ASSERT_NE(nullptr, parser);
    ASSERT_EQ(XmlPullParser::START_TAG, beginDocument(*parser));

    ViewGroup::LayoutParams* layoutParams =
            relativeLayout.generateLayoutParams(*parser);
    ASSERT_NE(nullptr, layoutParams);
    ASSERT_EQ(ViewGroup::LayoutParams::MATCH_PARENT, layoutParams->width);
    ASSERT_EQ(ViewGroup::LayoutParams::MATCH_PARENT, layoutParams->height);
    delete layoutParams;
}

// CTS testGenerateLayoutParams2.
TEST_F(RelativeLayoutCts, GenerateLayoutParams2) {
    RelativeLayout::LayoutParams p(200, 300);
    ViewGroup::LayoutParams* generated = mLayout->pubGenerateFrom(&p);
    auto* rl = dynamic_cast<RelativeLayout::LayoutParams*>(generated);
    ASSERT_NE(nullptr, rl);
    ASSERT_EQ(200, rl->width);
    ASSERT_EQ(300, rl->height);
    delete generated;
}

// CTS testGenerateLayoutParamsFromNull — PORT CONTRACT (executable): the
// port's documented tolerance for a null source (relativelayout.cc:803-810):
// no fault, a non-null WRAP_CONTENT default. The AOSP NPE expectation is
// carried by the DISABLED_ divergence case right below.
TEST_F(RelativeLayoutCts, GenerateLayoutParamsFromNull) {
    auto* generated = mLayout->pubGenerateFrom(nullptr);
    ASSERT_NE(nullptr, generated);
    ASSERT_EQ(ViewGroup::LayoutParams::WRAP_CONTENT, generated->width);
    ASSERT_EQ(ViewGroup::LayoutParams::WRAP_CONTENT, generated->height);
    delete generated;
}

// CTS testGenerateLayoutParamsFromNull — DIVERGENCE LEDGER: AOSP expects
// NullPointerException (Java's new LayoutParams(p) copy chain dereferences
// the null source). The port deliberately returns a default instead — the
// in-tree comment at src/gui/widget/relativelayout.cc:803-810 cites this
// very CTS case; parity would need generateLayoutParams(nullptr) to throw.
TEST_F(RelativeLayoutCts, DISABLED_GenerateLayoutParamsFromNull_AospNpe) {
    EXPECT_ANY_THROW(mLayout->pubGenerateFrom(nullptr));
}

// CTS testGenerateDefaultLayoutParams.
TEST_F(RelativeLayoutCts, GenerateDefaultLayoutParams) {
    ViewGroup::LayoutParams* lp = mLayout->pubGenerateDefault();
    ASSERT_NE(nullptr, lp);
    ASSERT_NE(nullptr, dynamic_cast<RelativeLayout::LayoutParams*>(lp));
    ASSERT_EQ(ViewGroup::LayoutParams::WRAP_CONTENT, lp->width);
    ASSERT_EQ(ViewGroup::LayoutParams::WRAP_CONTENT, lp->height);
    delete lp;
}

// CTS testGenerateLayoutParamsFromMarginParams.
TEST_F(RelativeLayoutCts, GenerateLayoutParamsFromMarginParams) {
    ViewGroup::MarginLayoutParams lp(3, 5);
    lp.leftMargin = 1;
    lp.topMargin = 2;
    lp.rightMargin = 3;
    lp.bottomMargin = 4;
    auto* generated = dynamic_cast<RelativeLayout::LayoutParams*>(
            mLayout->pubGenerateFrom(&lp));
    ASSERT_NE(nullptr, generated);
    ASSERT_EQ(3, generated->width);
    ASSERT_EQ(5, generated->height);
    ASSERT_EQ(1, generated->leftMargin);
    ASSERT_EQ(2, generated->topMargin);
    ASSERT_EQ(3, generated->rightMargin);
    ASSERT_EQ(4, generated->bottomMargin);
    delete generated;
}

// CTS testCheckLayoutParams.
TEST_F(RelativeLayoutCts, CheckLayoutParams) {
    ViewGroup::LayoutParams p1(200, 300);
    ASSERT_FALSE(mLayout->pubCheck(&p1));
    RelativeLayout::LayoutParams p2(200, 300);
    ASSERT_TRUE(mLayout->pubCheck(&p2));
    AbsListView::LayoutParams p3(200, 300);
    ASSERT_FALSE(mLayout->pubCheck(&p3));
}

// CTS testBaselineAlignment: the relative_layout_baseline regression tree —
// four Buttons whose ALIGN_BASELINE / ALIGN_BOTTOM / ALIGN_TOP rules overlap
// (button1: parent-top + bottom-of-button2; button3: top-of-button4 +
// baseline-of-button4). All four must lay out with non-zero height.
TEST_F(RelativeLayoutCts, BaselineAlignment) {
    auto* root = new RelativeLayout(&App::getInstance());
    root->setLayoutParams(new FrameLayout::LayoutParams(600, 400));

    auto makeButton = [&root](int id, int width, const char* text) {
        auto* button = new Button(&App::getInstance());
        button->setId(id);
        button->setText(text);
        button->setLayoutParams(new RelativeLayout::LayoutParams(
                width, ViewGroup::LayoutParams::WRAP_CONTENT));
        root->addView(button);
        return button;
    };

    // button1: alignParentTop, alignBottom=button2, marginTop 20.
    Button* button1 = makeButton(2101, 150, "b1");
    auto* lp1 = static_cast<RelativeLayout::LayoutParams*>(button1->getLayoutParams());
    lp1->addRule(RelativeLayout::ALIGN_PARENT_TOP);
    lp1->addRule(RelativeLayout::ALIGN_BOTTOM, 2102);
    lp1->setMargins(0, 20, 0, 0);

    // button2: alignParentTop, toRightOf=button1, marginTop 20.
    Button* button2 = makeButton(2102, 150, "b2");
    auto* lp2 = static_cast<RelativeLayout::LayoutParams*>(button2->getLayoutParams());
    lp2->addRule(RelativeLayout::ALIGN_PARENT_TOP);
    lp2->addRule(RelativeLayout::RIGHT_OF, 2101);
    lp2->setMargins(0, 20, 0, 0);

    // button3: alignTop=button4 AND alignBaseline=button4, marginTop 10.
    Button* button3 = makeButton(2103, 150, "b3");
    auto* lp3 = static_cast<RelativeLayout::LayoutParams*>(button3->getLayoutParams());
    lp3->addRule(RelativeLayout::ALIGN_TOP, 2104);
    lp3->addRule(RelativeLayout::ALIGN_BASELINE, 2104);
    lp3->setMargins(0, 10, 0, 0);

    // button4: below=button2, toRightOf=button3, marginTop 10.
    Button* button4 = makeButton(2104, 150, "b4");
    auto* lp4 = static_cast<RelativeLayout::LayoutParams*>(button4->getLayoutParams());
    lp4->addRule(RelativeLayout::BELOW, 2102);
    lp4->addRule(RelativeLayout::RIGHT_OF, 2103);
    lp4->setMargins(0, 10, 0, 0);

    GUIEnvironment::content()->addView(root, 0);
    pumpFor(150);

    ASSERT_GT(button1->getHeight(), 0);
    ASSERT_GT(button2->getHeight(), 0);
    ASSERT_GT(button3->getHeight(), 0);
    ASSERT_GT(button4->getHeight(), 0);

    GUIEnvironment::content()->removeView(root);
    delete root;
    pumpFor(50);
}

// CTS testBidiWidth: the wrap-content bidi sublayout (100x100 child with
// marginStart=60/marginEnd=20) must measure the same width under LTR and
// RTL layout directions.
TEST_F(RelativeLayoutCts, BidiWidth) {
    auto* outer = new RelativeLayout(&App::getInstance());
    outer->setLayoutParams(new FrameLayout::LayoutParams(600, 400));

    auto* sub = new RelativeLayout(&App::getInstance());   // sublayout_bidi
    sub->setLayoutParams(new RelativeLayout::LayoutParams(
            ViewGroup::LayoutParams::WRAP_CONTENT,
            ViewGroup::LayoutParams::WRAP_CONTENT));

    auto* child = new TextView(&App::getInstance());
    auto* childLp = new RelativeLayout::LayoutParams(100, 100);
    childLp->setMarginsRelative(60, 0, 20, 0);
    child->setLayoutParams(childLp);
    sub->addView(child);
    outer->addView(sub);

    GUIEnvironment::content()->addView(outer, 0);
    sub->setLayoutDirection(View::LAYOUT_DIRECTION_LTR);
    pumpFor(150);
    ASSERT_GT(sub->getWidth(), 0);
    const int ltrWidth = sub->getWidth();   // 60 + 100 + 20
    ASSERT_EQ(180, ltrWidth);

    sub->setLayoutDirection(View::LAYOUT_DIRECTION_RTL);
    pumpFor(150);
    const int rtlWidth = sub->getWidth();

    ASSERT_EQ(ltrWidth, rtlWidth);

    GUIEnvironment::content()->removeView(outer);
    delete outer;
    pumpFor(50);
}

// ---------------------------------------------------------------------------
// RelativeLayout.LayoutParams faces (the AOSP testGetRule home plus the
// legacy out-of-suite extras).
// ---------------------------------------------------------------------------

// CTS testGetRule (existing in-tree name kept; superset of the AOSP arms).
TEST(RelativeLayoutLayoutParamsCts, AddRuleAndRules) {
    RelativeLayout::LayoutParams p(0, 0);
    const int anchor = 0x7f080001;   // AOSP R.id.abslistview_root stand-in
    p.addRule(RelativeLayout::LEFT_OF, anchor);
    p.addRule(RelativeLayout::CENTER_IN_PARENT, RelativeLayout::LTRUE);

    ASSERT_EQ(anchor, p.getRule(RelativeLayout::LEFT_OF));
    ASSERT_EQ(RelativeLayout::LTRUE, p.getRule(RelativeLayout::CENTER_IN_PARENT));
    // Get missing rule.
    ASSERT_EQ(0, p.getRule(RelativeLayout::ABOVE));

    // Out-of-suite extras: the single-arg addRule == addRule(verb, TRUE)
    // and removeRule zeroing (AOSP LayoutParams behavior, no CTS home).
    p.addRule(RelativeLayout::ALIGN_PARENT_BOTTOM);
    ASSERT_EQ(RelativeLayout::LTRUE, p.getRule(RelativeLayout::ALIGN_PARENT_BOTTOM));
    p.removeRule(RelativeLayout::LEFT_OF);
    ASSERT_EQ(0, p.getRule(RelativeLayout::LEFT_OF));
}

// Out-of-suite extra (kept from the partial port): the copy ctor preserves
// size and margins.
TEST(RelativeLayoutLayoutParamsCts, CtorCopiesMargins) {
    RelativeLayout::LayoutParams source(10, 20);
    source.leftMargin = 1;
    source.topMargin = 2;
    source.rightMargin = 3;
    source.bottomMargin = 4;
    RelativeLayout::LayoutParams copy(source);
    ASSERT_EQ(10, copy.width);
    ASSERT_EQ(20, copy.height);
    ASSERT_EQ(1, copy.leftMargin);
    ASSERT_EQ(2, copy.topMargin);
    ASSERT_EQ(3, copy.rightMargin);
    ASSERT_EQ(4, copy.bottomMargin);
}

}  // namespace
