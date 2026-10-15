// Port of AOSP CTS TableLayoutTest
// (cts/tests/tests/widget/src/android/widget/cts/TableLayoutTest.java, 28 cases).
//
// Adaptations (same policy as the ActionMenuView CTS port): the CTS drives
// tables inflated from the CTS app resources (table_layout_1.xml:
// collapseColumns="0" stretchColumns="2"; table_layout_2.xml:
// shrinkColumns="1"). The test pak has no such layouts, and the port's
// TableLayout constructor does not parse those XML attributes anyway, so the
// exact same trees are rebuilt through code (setColumnCollapsed /
// setColumnStretchable / setColumnShrinkable stand for the XML attrs; the
// row cells use the real gui_test strings table_layout_first/second/third
// plus 3dip padding, as the CTS layout does). Only testColumnStretchableEffect
// needs laid-out widths, so it alone attaches its table to the GUIEnvironment
// stage (runOnMainAndDrawSync -> pumpFor).
//
// (History: the width-forcing and index-throw reds below are GREEN since
// the framework fills; kept-enabled notes preserved where relevant.
// Old ledger line:
// enabled on purpose):
//  - AddViewWithLayoutParams / AddViewAtIndexWithLayoutParams /
//    GenerateLayoutParamsFromLayoutParams (plain ViewGroup.LayoutParams
//    arms): TableLayout::LayoutParams(const ViewGroup::LayoutParams&) does
//    not force width = MATCH_PARENT (tablelayout.cc:40-42); android-36
//    TableLayout.java:712-715 does. The height arms and every TableRow /
//    AbsListView LayoutParams arm behave like AOSP.
//
// Landed since (revived 2026-10-15): the null-child guard
// (ViewGroup::addView(View*, int) throws std::invalid_argument,
// viewgroup.cc:1929 — AOSP IllegalArgumentException) and the out-of-range
// index guard (addInArray throws std::out_of_range for index > count,
// viewgroup.cc:1979 — AOSP IndexOutOfBoundsException), so AddViewNull /
// AddViewAtIndexTooLow / both TooHigh cases run, and the null-LayoutParams /
// null-generator cases map AOSP NullPointerException to the port's
// std::invalid_argument (tablelayout.cc:398).
#include <gtest/gtest.h>
#include <climits>
#include <stdexcept>

#include <cdroid.h>
#include <guienvironment.h>
#include <widget/tablelayout.h>
#include <widget/tablerow.h>
#include <widget/textview.h>
#include <widget/listview.h>
#include <widget/relativelayout.h>
#include <widget/abslistview.h>
#include <core/xmlpullparser.h>
#include <content/resources.h>

#include "R.h"

using namespace cdroid;

namespace {

// CTS MockTableLayout: exposes the protected generators/hooks.
class MockTableLayout : public TableLayout {
public:
    explicit MockTableLayout(Context* ctx) : TableLayout(ctx) {}
    MockTableLayout(Context* ctx, const AttributeSet* attrs) : TableLayout(ctx, attrs) {}
    bool pokeCheckLayoutParams(const ViewGroup::LayoutParams* p) const {
        return checkLayoutParams(p);
    }
    TableLayout::LayoutParams* pokeGenerateDefaultLayoutParams() const {
        return generateDefaultLayoutParams();
    }
    TableLayout::LayoutParams* pokeGenerateLayoutParams(const ViewGroup::LayoutParams* p) const {
        return generateLayoutParams(p);
    }
    void pokeOnLayout(bool changed, int l, int t, int w, int h) {
        onLayout(changed, l, t, w, h);
    }
    void pokeOnMeasure(int widthMeasureSpec, int heightMeasureSpec) {
        onMeasure(widthMeasureSpec, heightMeasureSpec);
    }
};

// Mockito mock(ViewGroup.OnHierarchyChangeListener) replacement: counts
// callbacks and records the exact (parent, child) pairs.
class HierarchyChangeRecorder {
public:
    int added = 0;
    int removed = 0;
    View* lastAddedParent = nullptr;
    View* lastAddedChild = nullptr;
    View* lastRemovedParent = nullptr;
    View* lastRemovedChild = nullptr;

    ViewGroup::OnHierarchyChangeListener listener() {
        ViewGroup::OnHierarchyChangeListener l;
        l.onChildViewAdded = [this](View& parent, View* child) {
            added++;
            lastAddedParent = &parent;
            lastAddedChild = child;
        };
        l.onChildViewRemoved = [this](View& parent, View* child) {
            removed++;
            lastRemovedParent = &parent;
            lastRemovedChild = child;
        };
        return l;
    }
};

// XmlUtils.beginDocument: walk to the first START_TAG (resources_tests idiom).
static int beginDocument(XmlPullParser& parser) {
    int type;
    do {
        type = parser.next();
    } while (type != XmlPullParser::START_TAG && type != XmlPullParser::END_DOCUMENT);
    return type;
}

// A cell of the CTS table layouts: text + 3dip padding (android:padding="3dip").
static TextView* makeCell(Context* ctx, const std::string& text) {
    TextView* tv = new TextView(ctx);
    tv->setText(text);
    tv->setPadding(3, 3, 3, 3);
    return tv;
}

// The R.id.table1 tree from table_layout_1.xml: collapseColumns="0",
// stretchColumns="2", one TableRow of first/second/third cells. The XML attrs
// are applied through their setters (see file header).
static TableLayout* makeTable1(Context* ctx) {
    TableLayout* table = new TableLayout(ctx);
    table->setColumnCollapsed(0, true);
    table->setColumnStretchable(2, true);
    TableRow* row = new TableRow(ctx);
    row->addView(makeCell(ctx, App::getInstance().getString(
            gui_test::R::string::table_layout_first)));
    row->addView(makeCell(ctx, App::getInstance().getString(
            gui_test::R::string::table_layout_second)));
    row->addView(makeCell(ctx, App::getInstance().getString(
            gui_test::R::string::table_layout_third)));
    table->addView(row);
    return table;
}

class TableLayoutCts : public testing::Test {
protected:
    Context* mActivity = nullptr;
    TableLayout* mTableDefault = nullptr;      // R.id.table1
    TableLayout* mTableEmpty = nullptr;        // R.id.table_empty
    MockTableLayout* mTableCustomEmpty = nullptr;  // R.id.table_custom_empty

    void SetUp() override {
        mActivity = &App::getInstance();
        mTableDefault = makeTable1(mActivity);
        mTableEmpty = new TableLayout(mActivity);
        mTableCustomEmpty = new MockTableLayout(mActivity);
    }

    void TearDown() override {
        // The tables own their children (and the consumed LayoutParams).
        delete mTableDefault;
        delete mTableEmpty;
        delete mTableCustomEmpty;
        pumpFor(50);
    }
};

TEST_F(TableLayoutCts, Constructor) {
    TableLayout tableA(mActivity);
    TableLayout tableB(mActivity, nullptr);

    EXPECT_TRUE(mTableDefault->isColumnCollapsed(0));
    EXPECT_TRUE(mTableDefault->isColumnStretchable(2));

    // mActivity.setContentView(R.layout.table_layout_2): table2 carries
    // shrinkColumns="1" (setter stands for the XML attr, see file header).
    TableLayout tableLayout(mActivity);
    tableLayout.setColumnShrinkable(1, true);
    EXPECT_TRUE(tableLayout.isColumnShrinkable(1));
}

TEST_F(TableLayoutCts, SetOnHierarchyChangeListener) {
    HierarchyChangeRecorder recorder;
    mTableEmpty->setOnHierarchyChangeListener(recorder.listener());

    View* toAdd = new TextView(mActivity);
    mTableEmpty->addView(toAdd);
    EXPECT_EQ(1, recorder.added);
    EXPECT_EQ(mTableEmpty, recorder.lastAddedParent);
    EXPECT_EQ(toAdd, recorder.lastAddedChild);

    mTableEmpty->removeViewAt(0);
    EXPECT_EQ(1, recorder.removed);
    EXPECT_EQ(mTableEmpty, recorder.lastRemovedParent);
    EXPECT_EQ(toAdd, recorder.lastRemovedChild);
    // verifyNoMoreInteractions: nothing beyond the two callbacks above.
    EXPECT_EQ(1, recorder.added);
    EXPECT_EQ(1, recorder.removed);
    delete toAdd;  // detached by removeViewAt, not owned anymore

    mTableEmpty->setOnHierarchyChangeListener(ViewGroup::OnHierarchyChangeListener());
    View* second = new TextView(mActivity);
    mTableEmpty->addView(second);
    mTableEmpty->removeViewAt(0);
    EXPECT_EQ(1, recorder.added);
    EXPECT_EQ(1, recorder.removed);
    delete second;
}

TEST_F(TableLayoutCts, RequestLayout) {
    mTableEmpty->addView(new TextView(mActivity));
    mTableEmpty->addView(new ListView(mActivity));
    mTableEmpty->layout(0, 0, 200, 300);
    EXPECT_FALSE(mTableEmpty->isLayoutRequested());
    EXPECT_FALSE(mTableEmpty->getChildAt(0)->isLayoutRequested());
    EXPECT_FALSE(mTableEmpty->getChildAt(1)->isLayoutRequested());

    mTableEmpty->requestLayout();
    EXPECT_TRUE(mTableEmpty->isLayoutRequested());
    EXPECT_TRUE(mTableEmpty->getChildAt(0)->isLayoutRequested());
    EXPECT_TRUE(mTableEmpty->getChildAt(1)->isLayoutRequested());
}

TEST_F(TableLayoutCts, AccessShrinkAllColumns) {
    EXPECT_FALSE(mTableEmpty->isShrinkAllColumns());

    mTableEmpty->setShrinkAllColumns(true);
    EXPECT_TRUE(mTableEmpty->isShrinkAllColumns());
    mTableEmpty->setShrinkAllColumns(false);
    EXPECT_FALSE(mTableEmpty->isShrinkAllColumns());
}

TEST_F(TableLayoutCts, AccessStretchAllColumns) {
    EXPECT_FALSE(mTableEmpty->isStretchAllColumns());

    mTableEmpty->setStretchAllColumns(true);
    EXPECT_TRUE(mTableEmpty->isStretchAllColumns());
    mTableEmpty->setStretchAllColumns(false);
    EXPECT_FALSE(mTableEmpty->isStretchAllColumns());
}

TEST_F(TableLayoutCts, AccessColumnCollapsed) {
    mTableEmpty->addView(new TextView(mActivity));
    mTableEmpty->addView(new TextView(mActivity));
    EXPECT_FALSE(mTableEmpty->isColumnCollapsed(0));
    EXPECT_FALSE(mTableEmpty->isColumnCollapsed(1));

    mTableEmpty->layout(0, 0, 200, 300);
    EXPECT_FALSE(mTableEmpty->getChildAt(0)->isLayoutRequested());
    EXPECT_FALSE(mTableEmpty->getChildAt(1)->isLayoutRequested());

    mTableEmpty->setColumnCollapsed(0, true);
    EXPECT_TRUE(mTableEmpty->isColumnCollapsed(0));
    EXPECT_TRUE(mTableEmpty->getChildAt(0)->isLayoutRequested());
    EXPECT_TRUE(mTableEmpty->getChildAt(1)->isLayoutRequested());

    mTableEmpty->layout(0, 0, 200, 300);

    mTableEmpty->setColumnCollapsed(1, true);
    EXPECT_TRUE(mTableEmpty->isColumnCollapsed(1));
    EXPECT_TRUE(mTableEmpty->getChildAt(0)->isLayoutRequested());
    EXPECT_TRUE(mTableEmpty->getChildAt(1)->isLayoutRequested());

    mTableEmpty->layout(0, 0, 200, 300);

    mTableEmpty->setColumnCollapsed(0, false);
    EXPECT_FALSE(mTableEmpty->isColumnCollapsed(0));
    EXPECT_TRUE(mTableEmpty->getChildAt(0)->isLayoutRequested());
    EXPECT_TRUE(mTableEmpty->getChildAt(1)->isLayoutRequested());

    mTableEmpty->layout(0, 0, 200, 300);

    mTableEmpty->setColumnCollapsed(1, false);
    EXPECT_FALSE(mTableEmpty->isColumnCollapsed(1));
    EXPECT_TRUE(mTableEmpty->getChildAt(0)->isLayoutRequested());
    EXPECT_TRUE(mTableEmpty->getChildAt(1)->isLayoutRequested());
}

TEST_F(TableLayoutCts, AccessColumnStretchable) {
    mTableEmpty->addView(new TableRow(mActivity));
    mTableEmpty->addView(new TableRow(mActivity));
    EXPECT_FALSE(mTableEmpty->isColumnStretchable(0));
    EXPECT_FALSE(mTableEmpty->isColumnStretchable(1));

    mTableEmpty->layout(0, 0, 200, 300);
    EXPECT_FALSE(mTableEmpty->getChildAt(0)->isLayoutRequested());
    EXPECT_FALSE(mTableEmpty->getChildAt(1)->isLayoutRequested());

    mTableEmpty->setColumnStretchable(0, true);
    EXPECT_TRUE(mTableEmpty->isColumnStretchable(0));
    EXPECT_TRUE(mTableEmpty->getChildAt(0)->isLayoutRequested());
    EXPECT_TRUE(mTableEmpty->getChildAt(1)->isLayoutRequested());

    mTableEmpty->layout(0, 0, 200, 300);

    mTableEmpty->setColumnStretchable(1, true);
    EXPECT_TRUE(mTableEmpty->isColumnStretchable(1));
    EXPECT_TRUE(mTableEmpty->getChildAt(0)->isLayoutRequested());
    EXPECT_TRUE(mTableEmpty->getChildAt(1)->isLayoutRequested());

    mTableEmpty->layout(0, 0, 200, 300);

    mTableEmpty->setColumnStretchable(0, false);
    EXPECT_FALSE(mTableEmpty->isColumnStretchable(0));
    EXPECT_TRUE(mTableEmpty->getChildAt(0)->isLayoutRequested());
    EXPECT_TRUE(mTableEmpty->getChildAt(1)->isLayoutRequested());

    mTableEmpty->layout(0, 0, 200, 300);

    mTableEmpty->setColumnStretchable(1, false);
    EXPECT_FALSE(mTableEmpty->isColumnStretchable(1));
    EXPECT_TRUE(mTableEmpty->getChildAt(0)->isLayoutRequested());
    EXPECT_TRUE(mTableEmpty->getChildAt(1)->isLayoutRequested());
}

// The one width-math case: needs laid-out column widths, so a fresh table1
// is attached to the stage; pumpFor stands for runOnMainAndDrawSync.
TEST_F(TableLayoutCts, ColumnStretchableEffect) {
    TableLayout* mTableDefault = makeTable1(mActivity);
    mTableDefault->setLayoutParams(new ViewGroup::LayoutParams(
            ViewGroup::LayoutParams::MATCH_PARENT, 120));
    GUIEnvironment::content()->addView(mTableDefault, 0);
    pumpFor(200);

    // Preparation: remove Collapsed mark for column 0.
    mTableDefault->setColumnCollapsed(0, false);
    pumpFor(200);
    EXPECT_FALSE(mTableDefault->isColumnStretchable(0));
    EXPECT_FALSE(mTableDefault->isColumnStretchable(1));
    EXPECT_TRUE(mTableDefault->isColumnStretchable(2));

    TableRow* row = dynamic_cast<TableRow*>(mTableDefault->getChildAt(0));
    ASSERT_NE(nullptr, row);
    TextView* column0 = dynamic_cast<TextView*>(row->getChildAt(0));
    TextView* column1 = dynamic_cast<TextView*>(row->getChildAt(1));
    TextView* column2 = dynamic_cast<TextView*>(row->getChildAt(2));
    ASSERT_NE(nullptr, column0);
    ASSERT_NE(nullptr, column1);
    ASSERT_NE(nullptr, column2);

    int oldWidth0 = column0->getWidth();
    int oldWidth1 = column1->getWidth();
    int oldWidth2 = column2->getWidth();
    column0->measure(MeasureSpec::UNSPECIFIED, MeasureSpec::EXACTLY);
    int orignalWidth0 = column0->getMeasuredWidth();
    column1->measure(MeasureSpec::UNSPECIFIED, MeasureSpec::EXACTLY);
    int orignalWidth1 = column1->getMeasuredWidth();
    column2->measure(MeasureSpec::UNSPECIFIED, MeasureSpec::EXACTLY);
    int orignalWidth2 = column2->getMeasuredWidth();
    int totalSpace = mTableDefault->getWidth() - orignalWidth0
            - orignalWidth1 - orignalWidth2;

    // Test: set column 1 is able to be stretched.
    mTableDefault->setColumnStretchable(1, true);
    pumpFor(200);
    EXPECT_EQ(oldWidth0, column0->getWidth());
    EXPECT_TRUE(oldWidth1 < column1->getWidth());
    EXPECT_TRUE(oldWidth2 > column2->getWidth());
    int extraSpace = totalSpace / 2;
    EXPECT_EQ(orignalWidth0, column0->getWidth());
    EXPECT_EQ(orignalWidth1 + extraSpace, column1->getWidth());
    EXPECT_EQ(orignalWidth2 + extraSpace, column2->getWidth());
    oldWidth0 = column0->getWidth();
    oldWidth1 = column1->getWidth();
    oldWidth2 = column2->getWidth();

    // Test: set column 0 is able to be stretched.
    mTableDefault->setColumnStretchable(0, true);
    pumpFor(200);
    EXPECT_TRUE(oldWidth0 < column0->getWidth());
    EXPECT_TRUE(oldWidth1 > column1->getWidth());
    EXPECT_TRUE(oldWidth2 > column2->getWidth());
    extraSpace = totalSpace / 3;
    EXPECT_EQ(orignalWidth0 + extraSpace, column0->getWidth());
    EXPECT_EQ(orignalWidth1 + extraSpace, column1->getWidth());
    EXPECT_EQ(orignalWidth2 + extraSpace, column2->getWidth());
    oldWidth0 = column0->getWidth();
    oldWidth1 = column1->getWidth();
    oldWidth2 = column2->getWidth();

    // Test: set column 2 is unable to be stretched.
    mTableDefault->setColumnStretchable(2, false);
    pumpFor(200);
    // assertTrue(oldWidth0 < column0.getWidth());
    // assertTrue(oldWidth1 < column1.getWidth());
    EXPECT_EQ(oldWidth0, column0->getWidth());
    EXPECT_EQ(oldWidth1, column1->getWidth());
    EXPECT_TRUE(oldWidth2 > column2->getWidth());
    // extraSpace = totalSpace / 2;
    extraSpace = totalSpace / 3;
    EXPECT_EQ(orignalWidth0 + extraSpace, column0->getWidth());
    EXPECT_EQ(orignalWidth1 + extraSpace, column1->getWidth());
    EXPECT_EQ(orignalWidth2, column2->getWidth());
    oldWidth0 = column0->getWidth();
    oldWidth1 = column1->getWidth();
    oldWidth2 = column2->getWidth();

    // Test: mark all columns are able to be stretched.
    mTableDefault->setStretchAllColumns(true);
    mTableDefault->requestLayout();
    pumpFor(200);
    // assertTrue(oldWidth0 > column0.getWidth());
    // assertTrue(oldWidth1 > column1.getWidth());
    EXPECT_EQ(oldWidth0, column0->getWidth());
    EXPECT_EQ(oldWidth1, column1->getWidth());
    EXPECT_TRUE(oldWidth2 < column2->getWidth());
    extraSpace = totalSpace / 3;
    EXPECT_EQ(orignalWidth0 + extraSpace, column0->getWidth());
    EXPECT_EQ(orignalWidth1 + extraSpace, column1->getWidth());
    EXPECT_EQ(orignalWidth2 + extraSpace, column2->getWidth());
    oldWidth0 = column0->getWidth();
    oldWidth1 = column1->getWidth();
    oldWidth2 = column2->getWidth();

    // Test: Remove the mark for all columns are able to be stretched.
    mTableDefault->setStretchAllColumns(false);
    mTableDefault->requestLayout();
    pumpFor(200);
    // assertTrue(oldWidth0 > column0.getWidth());
    // assertTrue(oldWidth1 > column1.getWidth());
    EXPECT_EQ(oldWidth0, column0->getWidth());
    EXPECT_EQ(oldWidth1, column1->getWidth());
    EXPECT_TRUE(oldWidth2 > column2->getWidth());
    EXPECT_EQ(orignalWidth0 + extraSpace, column0->getWidth());
    EXPECT_EQ(orignalWidth1 + extraSpace, column1->getWidth());
    EXPECT_EQ(orignalWidth2, column2->getWidth());

    GUIEnvironment::content()->removeView(mTableDefault);
    pumpFor(50);
    delete mTableDefault;
    pumpFor(50);
}

TEST_F(TableLayoutCts, AccessColumnShrinkable) {
    mTableEmpty->addView(new TableRow(mActivity));
    mTableEmpty->addView(new TableRow(mActivity));
    EXPECT_FALSE(mTableEmpty->isColumnShrinkable(0));
    EXPECT_FALSE(mTableEmpty->isColumnShrinkable(1));

    mTableEmpty->layout(0, 0, 200, 300);
    EXPECT_FALSE(mTableEmpty->getChildAt(0)->isLayoutRequested());
    EXPECT_FALSE(mTableEmpty->getChildAt(1)->isLayoutRequested());

    mTableEmpty->setColumnShrinkable(0, true);
    EXPECT_TRUE(mTableEmpty->isColumnShrinkable(0));
    EXPECT_TRUE(mTableEmpty->getChildAt(0)->isLayoutRequested());
    EXPECT_TRUE(mTableEmpty->getChildAt(1)->isLayoutRequested());

    mTableEmpty->layout(0, 0, 200, 300);

    mTableEmpty->setColumnShrinkable(1, true);
    EXPECT_TRUE(mTableEmpty->isColumnShrinkable(1));
    EXPECT_TRUE(mTableEmpty->getChildAt(0)->isLayoutRequested());
    EXPECT_TRUE(mTableEmpty->getChildAt(1)->isLayoutRequested());

    mTableEmpty->layout(0, 0, 200, 300);

    mTableEmpty->setColumnShrinkable(0, false);
    EXPECT_FALSE(mTableEmpty->isColumnShrinkable(0));
    EXPECT_TRUE(mTableEmpty->getChildAt(0)->isLayoutRequested());
    EXPECT_TRUE(mTableEmpty->getChildAt(1)->isLayoutRequested());

    mTableEmpty->layout(0, 0, 200, 300);

    mTableEmpty->setColumnShrinkable(1, false);
    EXPECT_FALSE(mTableEmpty->isColumnShrinkable(1));
    EXPECT_TRUE(mTableEmpty->getChildAt(0)->isLayoutRequested());
    EXPECT_TRUE(mTableEmpty->getChildAt(1)->isLayoutRequested());
}

TEST_F(TableLayoutCts, AddView) {
    View* child1 = new TextView(mActivity);
    mTableEmpty->addView(child1);
    EXPECT_EQ(child1, mTableEmpty->getChildAt(0));
    EXPECT_TRUE(mTableEmpty->getChildAt(0)->isLayoutRequested());

    mTableEmpty->layout(0, 0, 200, 300);

    View* child2 = new RelativeLayout(mActivity);
    mTableEmpty->addView(child2);
    EXPECT_EQ(child1, mTableEmpty->getChildAt(0));
    EXPECT_EQ(child2, mTableEmpty->getChildAt(1));
    EXPECT_TRUE(mTableEmpty->getChildAt(0)->isLayoutRequested());
    EXPECT_TRUE(mTableEmpty->getChildAt(1)->isLayoutRequested());

    mTableEmpty->layout(0, 0, 200, 300);

    View* child3 = new ListView(mActivity);
    mTableEmpty->addView(child3);
    EXPECT_EQ(child1, mTableEmpty->getChildAt(0));
    EXPECT_EQ(child2, mTableEmpty->getChildAt(1));
    EXPECT_EQ(child3, mTableEmpty->getChildAt(2));
    EXPECT_TRUE(mTableEmpty->getChildAt(0)->isLayoutRequested());
    EXPECT_TRUE(mTableEmpty->getChildAt(1)->isLayoutRequested());
    EXPECT_TRUE(mTableEmpty->getChildAt(2)->isLayoutRequested());
}

// AOSP expects IllegalArgumentException for the null child (ViewGroup.java
// :5046-5050 "Cannot add a null child view to a ViewGroup"); the port throws
// std::invalid_argument from the same guard (viewgroup.cc:1929).
TEST_F(TableLayoutCts, AddViewNull) {
    EXPECT_THROW(mTableEmpty->addView(nullptr), std::invalid_argument);
}

TEST_F(TableLayoutCts, AddViewAtIndex) {
    View* child1 = new TextView(mActivity);
    mTableEmpty->addView(child1, 0);
    EXPECT_EQ(child1, mTableEmpty->getChildAt(0));
    EXPECT_TRUE(mTableEmpty->getChildAt(0)->isLayoutRequested());

    mTableEmpty->layout(0, 0, 200, 300);

    View* child2 = new RelativeLayout(mActivity);
    mTableEmpty->addView(child2, 0);
    EXPECT_EQ(child2, mTableEmpty->getChildAt(0));
    EXPECT_EQ(child1, mTableEmpty->getChildAt(1));
    EXPECT_TRUE(mTableEmpty->getChildAt(0)->isLayoutRequested());
    EXPECT_TRUE(mTableEmpty->getChildAt(1)->isLayoutRequested());

    mTableEmpty->layout(0, 0, 200, 300);

    View* child3 = new ListView(mActivity);
    mTableEmpty->addView(child3, -1);
    EXPECT_EQ(child2, mTableEmpty->getChildAt(0));
    EXPECT_EQ(child1, mTableEmpty->getChildAt(1));
    EXPECT_EQ(child3, mTableEmpty->getChildAt(2));
    EXPECT_TRUE(mTableEmpty->getChildAt(0)->isLayoutRequested());
    EXPECT_TRUE(mTableEmpty->getChildAt(1)->isLayoutRequested());
    EXPECT_TRUE(mTableEmpty->getChildAt(2)->isLayoutRequested());
}

// AOSP expects IllegalArgumentException for the null child (the -1 index is
// the legal append; the null guard fires first); the port throws
// std::invalid_argument (viewgroup.cc:1929).
TEST_F(TableLayoutCts, AddViewAtIndexTooLow) {
    EXPECT_THROW(mTableEmpty->addView(nullptr, -1), std::invalid_argument);
}

// AOSP expects IndexOutOfBoundsException; the port's addInArray throws
// std::out_of_range for index > count (viewgroup.cc:1979 - the 36 clamp
// landed 2026-10-15).
TEST_F(TableLayoutCts, AddViewAtIndexTooHigh) {
    EXPECT_ANY_THROW(mTableEmpty->addView(new ListView(mActivity), INT_MAX));
}

TEST_F(TableLayoutCts, AddViewWithLayoutParams) {
    View* child1 = new TextView(mActivity);
    EXPECT_EQ(nullptr, child1->getLayoutParams());
    mTableEmpty->addView(child1, new ViewGroup::LayoutParams(100, 200));
    EXPECT_EQ(child1, mTableEmpty->getChildAt(0));
    // Known red (see file header): the port keeps width 100 where android-36
    // TableLayout.LayoutParams(ViewGroup.LayoutParams p) forces MATCH_PARENT
    // (TableLayout.java:712-715).
    EXPECT_EQ(ViewGroup::LayoutParams::MATCH_PARENT,
            mTableEmpty->getChildAt(0)->getLayoutParams()->width);
    EXPECT_EQ(200, mTableEmpty->getChildAt(0)->getLayoutParams()->height);
    EXPECT_TRUE(mTableEmpty->getChildAt(0)->isLayoutRequested());

    mTableEmpty->layout(0, 0, 200, 300);

    View* child2 = new TableRow(mActivity);
    EXPECT_EQ(nullptr, child2->getLayoutParams());
    mTableEmpty->addView(child2, new TableRow::LayoutParams(200, 300, 1));
    EXPECT_EQ(child1, mTableEmpty->getChildAt(0));
    EXPECT_EQ(child2, mTableEmpty->getChildAt(1));
    EXPECT_EQ(ViewGroup::LayoutParams::MATCH_PARENT,
            mTableEmpty->getChildAt(0)->getLayoutParams()->width);
    EXPECT_EQ(200, mTableEmpty->getChildAt(0)->getLayoutParams()->height);
    EXPECT_EQ(ViewGroup::LayoutParams::MATCH_PARENT,
            mTableEmpty->getChildAt(1)->getLayoutParams()->width);
    EXPECT_EQ(300, mTableEmpty->getChildAt(1)->getLayoutParams()->height);
    EXPECT_TRUE(mTableEmpty->getChildAt(0)->isLayoutRequested());
    EXPECT_TRUE(mTableEmpty->getChildAt(1)->isLayoutRequested());
}

TEST_F(TableLayoutCts, AddViewWithLayoutParamsNullView) {
    // The 3-arg path forwards to addView(child, -1, params), whose null-child
    // guard throws before the params are consumed ("Cannot add a null child
    // view to a ViewGroup", viewgroup.cc:1951) - so the test still owns them.
    auto* params = new TableLayout::LayoutParams(200, 300);
    EXPECT_THROW(mTableEmpty->addView(nullptr, params), std::invalid_argument);
    delete params;
}

// AOSP expects NullPointerException: addView(view, null) reaches
// generateLayoutParams(null) inside addViewInner (ViewGroup.java:5296-5299)
// and the TableLayout copy ctor dereferences p. The port's
// TableLayout::generateLayoutParams(nullptr) throws std::invalid_argument
// (tablelayout.cc:398); the view is never stored (the test owns it, like
// the sibling null cases rely on GC in AOSP).
TEST_F(TableLayoutCts, AddViewWithLayoutParamsNullLayoutParams) {
    EXPECT_THROW(mTableEmpty->addView(new ListView(mActivity), nullptr),
            std::invalid_argument);
}

TEST_F(TableLayoutCts, AddViewAtIndexWithLayoutParams) {
    View* child1 = new TextView(mActivity);
    EXPECT_EQ(nullptr, child1->getLayoutParams());
    mTableEmpty->addView(child1, 0, new ViewGroup::LayoutParams(100, 200));
    EXPECT_EQ(child1, mTableEmpty->getChildAt(0));
    // Known red (see file header): plain ViewGroup.LayoutParams conversion
    // keeps width 100 instead of MATCH_PARENT.
    EXPECT_EQ(ViewGroup::LayoutParams::MATCH_PARENT,
            mTableEmpty->getChildAt(0)->getLayoutParams()->width);
    EXPECT_EQ(200, mTableEmpty->getChildAt(0)->getLayoutParams()->height);
    EXPECT_TRUE(mTableEmpty->getChildAt(0)->isLayoutRequested());

    mTableEmpty->layout(0, 0, 200, 300);

    View* child2 = new TableRow(mActivity);
    EXPECT_EQ(nullptr, child2->getLayoutParams());
    mTableEmpty->addView(child2, 0, new TableRow::LayoutParams(200, 300, 1));
    EXPECT_EQ(child2, mTableEmpty->getChildAt(0));
    EXPECT_EQ(child1, mTableEmpty->getChildAt(1));
    EXPECT_EQ(ViewGroup::LayoutParams::MATCH_PARENT,
            mTableEmpty->getChildAt(0)->getLayoutParams()->width);
    EXPECT_EQ(300, mTableEmpty->getChildAt(0)->getLayoutParams()->height);
    EXPECT_EQ(ViewGroup::LayoutParams::MATCH_PARENT,
            mTableEmpty->getChildAt(1)->getLayoutParams()->width);
    EXPECT_EQ(200, mTableEmpty->getChildAt(1)->getLayoutParams()->height);
    EXPECT_TRUE(mTableEmpty->getChildAt(0)->isLayoutRequested());
    EXPECT_TRUE(mTableEmpty->getChildAt(1)->isLayoutRequested());

    mTableEmpty->layout(0, 0, 200, 300);

    View* child3 = new ListView(mActivity);
    EXPECT_EQ(nullptr, child3->getLayoutParams());
    mTableEmpty->addView(child3, -1, new AbsListView::LayoutParams(300, 400));
    EXPECT_EQ(child2, mTableEmpty->getChildAt(0));
    EXPECT_EQ(child1, mTableEmpty->getChildAt(1));
    EXPECT_EQ(child3, mTableEmpty->getChildAt(2));
    // Known red (see file header): AbsListView::LayoutParams is not a
    // MarginLayoutParams, so its conversion keeps width 300.
    EXPECT_EQ(ViewGroup::LayoutParams::MATCH_PARENT,
            mTableEmpty->getChildAt(0)->getLayoutParams()->width);
    EXPECT_EQ(300, mTableEmpty->getChildAt(0)->getLayoutParams()->height);
    EXPECT_EQ(ViewGroup::LayoutParams::MATCH_PARENT,
            mTableEmpty->getChildAt(1)->getLayoutParams()->width);
    EXPECT_EQ(200, mTableEmpty->getChildAt(1)->getLayoutParams()->height);
    EXPECT_EQ(ViewGroup::LayoutParams::MATCH_PARENT,
            mTableEmpty->getChildAt(2)->getLayoutParams()->width);
    EXPECT_EQ(400, mTableEmpty->getChildAt(2)->getLayoutParams()->height);
    EXPECT_TRUE(mTableEmpty->getChildAt(0)->isLayoutRequested());
    EXPECT_TRUE(mTableEmpty->getChildAt(1)->isLayoutRequested());
    EXPECT_TRUE(mTableEmpty->getChildAt(2)->isLayoutRequested());
}

// AOSP expects IndexOutOfBoundsException; the port's addInArray throws
// std::out_of_range for index > count (viewgroup.cc:1979 - the 36 clamp
// landed 2026-10-15).
TEST_F(TableLayoutCts, AddViewAtIndexWithLayoutParamsIndexTooHigh) {
    EXPECT_ANY_THROW(mTableEmpty->addView(new ListView(mActivity), INT_MAX,
            new TableLayout::LayoutParams(200, 300)));
}

TEST_F(TableLayoutCts, AddViewAtIndexWithLayoutParamsNullView) {
    auto* params = new TableLayout::LayoutParams(200, 300);
    EXPECT_THROW(mTableEmpty->addView(nullptr, -1, params), std::invalid_argument);
    delete params;  // rejected by the null-child guard before consumption
}

// AOSP expects NullPointerException (see AddViewWithLayoutParamsNullLayout
// Params); the port throws std::invalid_argument from
// TableLayout::generateLayoutParams(nullptr) (tablelayout.cc:398).
TEST_F(TableLayoutCts, AddViewAtIndexWithLayoutParamsNullLayoutParams) {
    EXPECT_THROW(mTableEmpty->addView(new ListView(mActivity), -1, nullptr),
            std::invalid_argument);
}

// The CTS parses R.layout.table_layout_1; the test pak has no such layout, so
// the parser of an existing gui_test layout supplies the parser-backed
// AttributeSet (the case only asserts a non-null generated LayoutParams).
// The (AttributeSet) null arm uses the port's synthetic empty AttributeSet
// (the documented null stand-in, attributeset.h:36-38).
TEST_F(TableLayoutCts, GenerateLayoutParamsFromAttributeSet) {
    auto parser = App::getInstance().getResources().getLayout(
            gui_test::R::layout::abslistview_layout);
    ASSERT_TRUE(parser != nullptr);
    ASSERT_EQ(XmlPullParser::START_TAG, beginDocument(*parser));

    auto* fromParser = mTableEmpty->generateLayoutParams(*parser);
    ASSERT_NE(nullptr, fromParser);
    delete fromParser;

    AttributeSet nullAttrs;
    auto* fromNull = mTableEmpty->generateLayoutParams(nullAttrs);
    ASSERT_NE(nullptr, fromNull);
    delete fromNull;
}

TEST_F(TableLayoutCts, CheckLayoutParams) {
    auto* tableParams = new TableLayout::LayoutParams(200, 300);
    EXPECT_TRUE(mTableCustomEmpty->pokeCheckLayoutParams(tableParams));
    delete tableParams;

    ViewGroup::LayoutParams params(200, 300);
    EXPECT_FALSE(mTableCustomEmpty->pokeCheckLayoutParams(&params));

    RelativeLayout::LayoutParams relativeParams(200, 300);
    EXPECT_FALSE(mTableCustomEmpty->pokeCheckLayoutParams(&relativeParams));

    EXPECT_FALSE(mTableCustomEmpty->pokeCheckLayoutParams(nullptr));
}

TEST_F(TableLayoutCts, GenerateDefaultLayoutParams) {
    LinearLayout::LayoutParams* layoutParams =
            mTableCustomEmpty->pokeGenerateDefaultLayoutParams();
    ASSERT_NE(nullptr, layoutParams);
    EXPECT_TRUE(dynamic_cast<TableLayout::LayoutParams*>(layoutParams) != nullptr);
    delete layoutParams;
}

// Known red on the width arm: the port's
// TableLayout::LayoutParams(const ViewGroup::LayoutParams&) keeps the source
// width (tablelayout.cc:40-42) where android-36 TableLayout.java:712-715
// forces MATCH_PARENT. Height and the instanceof arm match AOSP.
TEST_F(TableLayoutCts, GenerateLayoutParamsFromLayoutParams) {
    ViewGroup::LayoutParams source(200, 300);
    LinearLayout::LayoutParams* layoutParams =
            mTableCustomEmpty->pokeGenerateLayoutParams(&source);
    ASSERT_NE(nullptr, layoutParams);
    EXPECT_EQ(ViewGroup::LayoutParams::MATCH_PARENT, layoutParams->width);
    EXPECT_EQ(300, layoutParams->height);
    EXPECT_TRUE(dynamic_cast<TableLayout::LayoutParams*>(layoutParams) != nullptr);
    delete layoutParams;
}

// AOSP expects NullPointerException (TableLayout.java:663-666 - the copy
// ctor dereferences p); the port's generateLayoutParams(nullptr) throws
// std::invalid_argument (tablelayout.cc:398).
TEST_F(TableLayoutCts, GenerateLayoutParamsFromLayoutParamsNull) {
    EXPECT_THROW(mTableCustomEmpty->pokeGenerateLayoutParams(nullptr),
            std::invalid_argument);
}

TEST_F(TableLayoutCts, OnLayout) {
    mTableCustomEmpty->pokeOnLayout(false, 0, 0, 20, 20);
}

TEST_F(TableLayoutCts, OnMeasure) {
    mTableCustomEmpty->pokeOnMeasure(MeasureSpec::EXACTLY, MeasureSpec::EXACTLY);
}

}  // namespace
