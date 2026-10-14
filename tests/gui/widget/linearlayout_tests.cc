#include <gtest/gtest.h>
#include <core/app.h>
#include <widget/linearlayout.h>
#include <widget/textview.h>
#include <widget/listview.h>
#include <widget/progressbar.h>
#include <guienvironment.h>

using namespace cdroid;

// Horizontal LinearLayout must lay nested vertical blocks side by side.
// Reproduces the widgetsDemo progress page where the three spinner blocks
// (vertical wrap blocks containing a 44dp ProgressBar + caption) all stacked
// on top of each other at the row head.
static void layoutAndLog(View* row) {
    row->measure(MeasureSpec::makeMeasureSpec(1080, MeasureSpec::EXACTLY),
                 MeasureSpec::makeMeasureSpec(200, MeasureSpec::AT_MOST));
    row->layout(0, 0, 1080, 200);
}

TEST(LINEARLAYOUT, HorizontalRowOfNestedVerticalBlocks) {
    Context* ctx = &App::getInstance();

    LinearLayout row(ctx);
    row.setOrientation(LinearLayout::HORIZONTAL);

    for (int i = 0; i < 3; i++) {
        auto* block = new LinearLayout(ctx);
        block->setOrientation(LinearLayout::VERTICAL);
        auto* dot = new View(ctx);
        dot->setMinimumWidth(44);
        dot->setMinimumHeight(44);
        auto* label = new TextView(ctx);
        label->setText(std::to_string(i));
        block->addView(dot, new LinearLayout::LayoutParams(44, 44));
        block->addView(label, new LinearLayout::LayoutParams(
                ViewGroup::LayoutParams::WRAP_CONTENT, ViewGroup::LayoutParams::WRAP_CONTENT));
        row.addView(block, new LinearLayout::LayoutParams(
                ViewGroup::LayoutParams::WRAP_CONTENT, ViewGroup::LayoutParams::WRAP_CONTENT));
    }

    layoutAndLog(&row);

    int left0 = row.getChildAt(0)->getLeft();
    int left1 = row.getChildAt(1)->getLeft();
    int left2 = row.getChildAt(2)->getLeft();
    int w0 = row.getChildAt(0)->getWidth();
    LOGD("block lefts %d %d %d w0=%d", left0, left1, left2, w0);
    EXPECT_GT(w0, 0);
    EXPECT_GT(left1, left0);
    EXPECT_GT(left2, left1);
    EXPECT_GT(left1 - left0, 30);   // blocks must not overlap (>= block width)
}

// ---------------------------------------------------------------------------
// Port of AOSP CTS LinearLayoutTest
// (cts/tests/tests/widget/src/android/widget/cts/LinearLayoutTest.java,
//  android-12, 22 cases). Pure logic/geometry: children are code-built views
// with fixed sizes, laid out with explicit measure+layout (no window).
// Not ported: testConstructorNullContext (pointer ctor UB), the two
// testDividers* cases (pixel-level visual verification of the divider
// drawable) and MockListView's onDraw bookkeeping inside testGetBaseline.
// ---------------------------------------------------------------------------
namespace {
// CTS MockLinearLayout: exposes the protected generators.
class MockLinearLayout : public LinearLayout {
public:
    explicit MockLinearLayout(Context* ctx) : LinearLayout(ctx) {}
    LinearLayout::LayoutParams* generateLayoutParamsPublic(const ViewGroup::LayoutParams* lp) const {
        return generateLayoutParams(lp);
    }
    bool checkLayoutParamsPublic(const ViewGroup::LayoutParams* p) const {
        return checkLayoutParams(p);
    }
    LinearLayout::LayoutParams* generateDefaultLayoutParamsPublic() const {
        return generateDefaultLayoutParams();
    }
};
// A fixed-size child, the CTS mock views' role.
View* cell(Context* ctx, int w, int h) {
    View* v = new View(ctx);
    v->setLayoutParams(new LinearLayout::LayoutParams(w, h));
    return v;
}
}  // namespace

// CTS testConstructor + orientation defaults.
TEST(LINEARLAYOUT_CTS, constructor) {
    Context* ctx = &App::getInstance();
    LinearLayout l1(ctx);
    EXPECT_EQ(LinearLayout::HORIZONTAL, l1.getOrientation());   // AOSP default
    LinearLayout l2(ctx, nullptr);
    EXPECT_EQ(LinearLayout::HORIZONTAL, l2.getOrientation());
    LinearLayout l3(ctx, nullptr, 0);
    EXPECT_EQ(LinearLayout::HORIZONTAL, l3.getOrientation());
    l1.setOrientation(LinearLayout::HORIZONTAL);
    EXPECT_EQ(LinearLayout::HORIZONTAL, l1.getOrientation());
    l1.setOrientation(LinearLayout::VERTICAL);
    EXPECT_EQ(LinearLayout::VERTICAL, l1.getOrientation());
}

// CTS testAccessBaselineAligned (+ the default).
TEST(LINEARLAYOUT_CTS, accessBaselineAligned) {
    Context* ctx = &App::getInstance();
    LinearLayout parent(ctx);
    EXPECT_TRUE(parent.isBaselineAligned());   // AOSP default
    parent.setBaselineAligned(true);
    EXPECT_TRUE(parent.isBaselineAligned());
    parent.setBaselineAligned(false);
    EXPECT_FALSE(parent.isBaselineAligned());
}

// CTS testGetBaseline (the MockListView onDraw tail is not ported).
TEST(LINEARLAYOUT_CTS, getBaseline) {
    Context* ctx = &App::getInstance();
    LinearLayout parent(ctx);
    ListView* lv1 = new ListView(ctx);
    parent.addView(lv1);
    EXPECT_EQ(-1, parent.getBaseline());

    ListView* lv2 = new ListView(ctx);
    parent.addView(lv2);
    parent.setBaselineAlignedChildIndex(1);
    // AOSP: a baseline-aligned child without a baseline throws.
    EXPECT_ANY_THROW(parent.getBaseline());
}

// CTS testAccessBaselineAlignedChildIndex.
TEST(LINEARLAYOUT_CTS, accessBaselineAlignedChildIndex) {
    Context* ctx = &App::getInstance();
    LinearLayout parent(ctx);
    EXPECT_EQ(-1, parent.getBaselineAlignedChildIndex());   // AOSP default
    parent.setBaselineAlignedChildIndex(2);
    EXPECT_EQ(2, parent.getBaselineAlignedChildIndex());
    parent.setBaselineAlignedChildIndex(0);
    EXPECT_EQ(0, parent.getBaselineAlignedChildIndex());
}

// CTS testAccessWeightSum: unspecified by default, round-trips.
TEST(LINEARLAYOUT_CTS, accessWeightSum) {
    Context* ctx = &App::getInstance();
    LinearLayout parent(ctx);
    EXPECT_EQ(-1.0f, parent.getWeightSum());   // WEIGHT_SUM_UNSPECIFIED
    parent.setWeightSum(2.5f);
    EXPECT_EQ(2.5f, parent.getWeightSum());
}

// CTS testWeightDistribution: 1:1:1 weights split 100 as 33/33/34, both
// orientations.
TEST(LINEARLAYOUT_CTS, weightDistribution) {
    Context* ctx = &App::getInstance();
    LinearLayout parent(ctx);
    for (int i = 0; i < 3; i++) parent.addView(cell(ctx, 0, 0));
    const int size = 100;
    const int spec = MeasureSpec::makeMeasureSpec(size, MeasureSpec::EXACTLY);

    for (int i = 0; i < 3; i++) {
        auto* lp = (LinearLayout::LayoutParams*)parent.getChildAt(i)->getLayoutParams();
        lp->height = 0;
        lp->width = ViewGroup::LayoutParams::MATCH_PARENT;
        lp->weight = 1;
        parent.getChildAt(i)->setLayoutParams(lp);
    }
    parent.setOrientation(LinearLayout::VERTICAL);
    parent.measure(spec, spec);
    parent.layout(0, 0, size, size);
    EXPECT_EQ(100, parent.getWidth());
    EXPECT_EQ(100, parent.getChildAt(0)->getWidth());
    EXPECT_EQ(100, parent.getChildAt(1)->getWidth());
    EXPECT_EQ(100, parent.getChildAt(2)->getWidth());
    EXPECT_EQ(100, parent.getHeight());
    EXPECT_EQ(33, parent.getChildAt(0)->getHeight());
    EXPECT_EQ(33, parent.getChildAt(1)->getHeight());
    EXPECT_EQ(34, parent.getChildAt(2)->getHeight());

    for (int i = 0; i < 3; i++) {
        auto* lp = (LinearLayout::LayoutParams*)parent.getChildAt(i)->getLayoutParams();
        lp->height = ViewGroup::LayoutParams::MATCH_PARENT;
        lp->width = 0;
        parent.getChildAt(i)->setLayoutParams(lp);
    }
    parent.setOrientation(LinearLayout::HORIZONTAL);
    parent.measure(spec, spec);
    parent.layout(0, 0, size, size);
    EXPECT_EQ(100, parent.getWidth());
    EXPECT_EQ(33, parent.getChildAt(0)->getWidth());
    EXPECT_EQ(33, parent.getChildAt(1)->getWidth());
    EXPECT_EQ(34, parent.getChildAt(2)->getWidth());
}

// CTS testGenerateLayoutParams (+ the margin flavor + default + check).
TEST(LINEARLAYOUT_CTS, generateLayoutParams) {
    Context* ctx = &App::getInstance();
    MockLinearLayout parent(ctx);
    ViewGroup::LayoutParams lp(320, 240);
    LinearLayout::LayoutParams* out = parent.generateLayoutParamsPublic(&lp);
    ASSERT_NE(nullptr, out);
    EXPECT_EQ(320, out->width);
    EXPECT_EQ(240, out->height);
    delete out;
}

TEST(LINEARLAYOUT_CTS, generateLayoutParamsFromMarginParams) {
    Context* ctx = &App::getInstance();
    MockLinearLayout parent(ctx);
    ViewGroup::MarginLayoutParams mp(3, 5);
    mp.leftMargin = 1;
    mp.topMargin = 2;
    mp.rightMargin = 3;
    mp.bottomMargin = 4;
    LinearLayout::LayoutParams* out = parent.generateLayoutParamsPublic(&mp);
    ASSERT_NE(nullptr, out);
    EXPECT_EQ(3, out->width);
    EXPECT_EQ(5, out->height);
    EXPECT_EQ(1, out->leftMargin);
    EXPECT_EQ(2, out->topMargin);
    EXPECT_EQ(3, out->rightMargin);
    EXPECT_EQ(4, out->bottomMargin);
    delete out;
}

// CTS testCheckLayoutParams + testGenerateDefaultLayoutParams.
TEST(LINEARLAYOUT_CTS, checkLayoutParams) {
    Context* ctx = &App::getInstance();
    MockLinearLayout parent(ctx);
    ViewGroup::LayoutParams alien(240, 320);
    EXPECT_FALSE(parent.checkLayoutParamsPublic(&alien));
    LinearLayout::LayoutParams own(240, 320);
    EXPECT_TRUE(parent.checkLayoutParamsPublic(&own));

    LinearLayout::LayoutParams* def = parent.generateDefaultLayoutParamsPublic();
    ASSERT_NE(nullptr, def);
    // AOSP: horizontal parents default WRAP_CONTENT x WRAP_CONTENT,
    // vertical ones MATCH_PARENT x WRAP_CONTENT.
    EXPECT_EQ(ViewGroup::LayoutParams::WRAP_CONTENT, def->width);
    EXPECT_EQ(ViewGroup::LayoutParams::WRAP_CONTENT, def->height);
    delete def;
}


// ---------------------------------------------------------------------------
// Geometry batch: children are fixed-size cells with gravity, laid out with
// explicit measure+layout; expected values recomputed for those sizes (the
// CTS activity used text views of intrinsic size — same relations).
// ---------------------------------------------------------------------------
namespace {
LinearLayout* hRow(Context* ctx, std::initializer_list<std::pair<int,int>> cells) {
    auto* row = new LinearLayout(ctx);
    row->setOrientation(LinearLayout::HORIZONTAL);
    for (auto& c : cells) row->addView(cell(ctx, c.first, c.second));
    return row;
}
}  // namespace

// CTS testLayoutHorizontal: TOP/CENTER_VERTICAL/BOTTOM children along a row.
TEST(LINEARLAYOUT_CTS, layoutHorizontal) {
    Context* ctx = &App::getInstance();
    LinearLayout parent(ctx);
    parent.setOrientation(LinearLayout::HORIZONTAL);
    View* topView = new View(ctx);
    View* centerView = new View(ctx);
    View* bottomView = new View(ctx);
    parent.addView(topView, new LinearLayout::LayoutParams(50, 40, Gravity::TOP));
    parent.addView(centerView, new LinearLayout::LayoutParams(50, 60, Gravity::CENTER_VERTICAL));
    parent.addView(bottomView, new LinearLayout::LayoutParams(50, 30, Gravity::BOTTOM));
    parent.measure(MeasureSpec::makeMeasureSpec(300, MeasureSpec::EXACTLY),
                   MeasureSpec::makeMeasureSpec(100, MeasureSpec::EXACTLY));
    parent.layout(0, 0, 300, 100);

    EXPECT_EQ(0, topView->getTop());
    EXPECT_EQ(topView->getHeight(), topView->getBottom());
    EXPECT_EQ(0, topView->getLeft());
    EXPECT_EQ(centerView->getLeft(), topView->getRight());
    const int offset = (parent.getHeight() - centerView->getHeight()) / 2;
    EXPECT_EQ(offset, centerView->getTop());
    EXPECT_EQ(parent.getHeight() - bottomView->getHeight(), bottomView->getTop());
    EXPECT_EQ(parent.getHeight(), bottomView->getBottom());
    EXPECT_EQ(bottomView->getLeft(), centerView->getRight());
}

// CTS testLayoutVertical: LEFT/CENTER_HORIZONTAL/RIGHT children in a column.
TEST(LINEARLAYOUT_CTS, layoutVertical) {
    Context* ctx = &App::getInstance();
    LinearLayout parent(ctx);
    parent.setOrientation(LinearLayout::VERTICAL);
    View* leftView = new View(ctx);
    View* centerView = new View(ctx);
    View* rightView = new View(ctx);
    parent.addView(leftView, new LinearLayout::LayoutParams(40, 50, Gravity::LEFT));
    parent.addView(centerView, new LinearLayout::LayoutParams(60, 50, Gravity::CENTER_HORIZONTAL));
    parent.addView(rightView, new LinearLayout::LayoutParams(30, 50, Gravity::RIGHT));
    // The CTS activity column wraps its height: the children stack from the
    // top and the last one's bottom IS the parent height.
    parent.measure(MeasureSpec::makeMeasureSpec(100, MeasureSpec::EXACTLY),
                   MeasureSpec::makeMeasureSpec(300, MeasureSpec::AT_MOST));
    parent.layout(0, 0, 100, parent.getMeasuredHeight());

    EXPECT_EQ(0, leftView->getTop());
    EXPECT_EQ(centerView->getTop(), leftView->getBottom());
    EXPECT_EQ(0, leftView->getLeft());
    EXPECT_EQ(leftView->getWidth(), leftView->getRight());
    const int offset = (parent.getWidth() - centerView->getWidth()) / 2;
    EXPECT_EQ(offset, centerView->getLeft());
    EXPECT_EQ(parent.getWidth() - rightView->getWidth(), rightView->getLeft());
    EXPECT_EQ(parent.getWidth(), rightView->getRight());
    EXPECT_EQ(rightView->getTop(), centerView->getBottom());
    EXPECT_EQ(parent.getHeight(), rightView->getBottom());
}

// CTS testVerticalCenterGravityOnHorizontalLayout.
TEST(LINEARLAYOUT_CTS, verticalCenterGravityOnHorizontalLayout) {
    Context* ctx = &App::getInstance();
    LinearLayout parent(ctx);
    parent.setOrientation(LinearLayout::HORIZONTAL);
    View* v = new View(ctx);
    parent.addView(v, new LinearLayout::LayoutParams(50, 40, Gravity::CENTER_VERTICAL));
    parent.measure(MeasureSpec::makeMeasureSpec(200, MeasureSpec::EXACTLY),
                   MeasureSpec::makeMeasureSpec(100, MeasureSpec::EXACTLY));
    parent.layout(0, 0, 200, 100);
    EXPECT_EQ((100 - 40) / 2, v->getTop());
}

// CTS testBottomGravityOnHorizontalLayout.
TEST(LINEARLAYOUT_CTS, bottomGravityOnHorizontalLayout) {
    Context* ctx = &App::getInstance();
    LinearLayout parent(ctx);
    parent.setOrientation(LinearLayout::HORIZONTAL);
    View* v = new View(ctx);
    parent.addView(v, new LinearLayout::LayoutParams(50, 40, Gravity::BOTTOM));
    parent.measure(MeasureSpec::makeMeasureSpec(200, MeasureSpec::EXACTLY),
                   MeasureSpec::makeMeasureSpec(100, MeasureSpec::EXACTLY));
    parent.layout(0, 0, 200, 100);
    EXPECT_EQ(100 - 40, v->getTop());
    EXPECT_EQ(100, v->getBottom());
}

// CTS testHorizontalCenterGravityOnVerticalLayout.
TEST(LINEARLAYOUT_CTS, horizontalCenterGravityOnVerticalLayout) {
    Context* ctx = &App::getInstance();
    LinearLayout parent(ctx);
    parent.setOrientation(LinearLayout::VERTICAL);
    View* v = new View(ctx);
    parent.addView(v, new LinearLayout::LayoutParams(50, 40, Gravity::CENTER_HORIZONTAL));
    parent.measure(MeasureSpec::makeMeasureSpec(200, MeasureSpec::EXACTLY),
                   MeasureSpec::makeMeasureSpec(100, MeasureSpec::EXACTLY));
    parent.layout(0, 0, 200, 100);
    EXPECT_EQ((200 - 50) / 2, v->getLeft());
}

// CTS testRightGravityOnVerticalLayout.
TEST(LINEARLAYOUT_CTS, rightGravityOnVerticalLayout) {
    Context* ctx = &App::getInstance();
    LinearLayout parent(ctx);
    parent.setOrientation(LinearLayout::VERTICAL);
    View* v = new View(ctx);
    parent.addView(v, new LinearLayout::LayoutParams(50, 40, Gravity::RIGHT));
    parent.measure(MeasureSpec::makeMeasureSpec(200, MeasureSpec::EXACTLY),
                   MeasureSpec::makeMeasureSpec(100, MeasureSpec::EXACTLY));
    parent.layout(0, 0, 200, 100);
    EXPECT_EQ(200 - 50, v->getLeft());
    EXPECT_EQ(200, v->getRight());
}

// CTS testVisibilityAffectsLayout: a GONE child takes no space.
TEST(LINEARLAYOUT_CTS, visibilityAffectsLayout) {
    Context* ctx = &App::getInstance();
    LinearLayout parent(ctx);
    parent.setOrientation(LinearLayout::VERTICAL);
    View* a = cell(ctx, 50, 40);
    View* b = cell(ctx, 50, 40);
    View* c = cell(ctx, 50, 40);
    b->setVisibility(View::GONE);
    parent.addView(a); parent.addView(b); parent.addView(c);
    parent.measure(MeasureSpec::makeMeasureSpec(100, MeasureSpec::EXACTLY),
                   MeasureSpec::makeMeasureSpec(200, MeasureSpec::AT_MOST));
    parent.layout(0, 0, 100, parent.getMeasuredHeight());
    EXPECT_EQ(0, a->getTop());
    EXPECT_EQ(c->getTop(), a->getBottom());   // b contributes nothing
    EXPECT_EQ(40, c->getTop());
    EXPECT_EQ(80, parent.getHeight());
}

// CTS testZeroWeightDistributionHorizontal/Vertical: all-zero weights do not
// stretch anything — children keep their sizes and the remainder stays empty.
TEST(LINEARLAYOUT_CTS, zeroWeightDistribution) {
    Context* ctx = &App::getInstance();
    LinearLayout v(ctx);
    v.setOrientation(LinearLayout::VERTICAL);
    v.addView(cell(ctx, 30, 20));
    v.addView(cell(ctx, 30, 20));
    v.measure(MeasureSpec::makeMeasureSpec(100, MeasureSpec::EXACTLY),
              MeasureSpec::makeMeasureSpec(100, MeasureSpec::EXACTLY));
    v.layout(0, 0, 100, 100);
    EXPECT_EQ(20, v.getChildAt(0)->getHeight());
    EXPECT_EQ(20, v.getChildAt(1)->getHeight());
    EXPECT_EQ(20, v.getChildAt(1)->getTop());

    LinearLayout h(ctx);
    h.setOrientation(LinearLayout::HORIZONTAL);
    h.addView(cell(ctx, 20, 30));
    h.addView(cell(ctx, 20, 30));
    h.measure(MeasureSpec::makeMeasureSpec(100, MeasureSpec::EXACTLY),
              MeasureSpec::makeMeasureSpec(100, MeasureSpec::EXACTLY));
    h.layout(0, 0, 100, 100);
    EXPECT_EQ(20, h.getChildAt(0)->getWidth());
    EXPECT_EQ(20, h.getChildAt(1)->getWidth());
    EXPECT_EQ(20, h.getChildAt(1)->getLeft());
}
