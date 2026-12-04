// Port of AOSP CTS TableRowTest
// (cts/tests/tests/widget/src/android/widget/cts/TableRowTest.java, 11 cases).
//
// Adaptations (same policy as the TableLayout CTS port): the CTS re-hosts
// R.layout.table_layout_1 / table_layout_2 through the activity. The test pak
// has no such layouts, so the same trees are rebuilt through code:
//   table1 - one TableRow with three plain cells (first/second/third, the
//            real gui_test strings);
//   table2 - one TableRow whose first cell carries layout_column="1" (the
//            virtual column 0 stays empty), the second layout_span="2", the
//            third plain; the long cell text is the CTS
//            R.string.table_layout_long value (no pak asset for it).
// The getVirtualChildAt/getVirtualChildCount semantics under test are pure
// child-map math, so no stage attach is needed.
//
// Landed since (revived 2026-10-15): TableRow::generateLayoutParams(nullptr)
// throws std::invalid_argument (tablerow.cc:304) where android-36 throws
// NullPointerException (TableRow.java:380-383), so the null-generator case
// runs with that mapping.
#include <gtest/gtest.h>
#include <stdexcept>

#include <cdroid.h>
#include <guienvironment.h>
#include <widget/tablelayout.h>
#include <widget/tablerow.h>
#include <widget/textview.h>
#include <widget/relativelayout.h>
#include <core/xmlpullparser.h>
#include <content/resources.h>

#include "R.h"

using namespace cdroid;

namespace {

// CTS MockTableRow: exposes the protected generators/hooks.
class MockTableRow : public TableRow {
public:
    explicit MockTableRow(Context* ctx) : TableRow(ctx) {}
    bool pokeCheckLayoutParams(const ViewGroup::LayoutParams* p) const {
        return checkLayoutParams(p);
    }
    TableRow::LayoutParams* pokeGenerateDefaultLayoutParams() const {
        return generateDefaultLayoutParams();
    }
    TableRow::LayoutParams* pokeGenerateLayoutParams(const ViewGroup::LayoutParams* p) const {
        return generateLayoutParams(p);
    }
    void pokeOnLayout(bool changed, int l, int t, int w, int h) {
        onLayout(changed, l, t, w, h);
    }
    void pokeOnMeasure(int widthMeasureSpec, int heightMeasureSpec) {
        onMeasure(widthMeasureSpec, heightMeasureSpec);
    }
};

// Mockito mock(ViewGroup.OnHierarchyChangeListener) replacement.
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

static TextView* makeCell(Context* ctx, const std::string& text) {
    TextView* tv = new TextView(ctx);
    tv->setText(text);
    tv->setPadding(3, 3, 3, 3);
    return tv;
}

// The R.id.table1 tree from table_layout_1.xml (see file header).
static TableLayout* makeTable1(Context* ctx) {
    TableLayout* table = new TableLayout(ctx);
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

// R.string.table_layout_long (CTS strings.xml; no test pak asset).
static const char* TABLE_LAYOUT_LONG =
        "Very long to make the string out of the screen";

// The R.id.table2 tree from table_layout_2.xml (see file header).
static TableLayout* makeTable2(Context* ctx) {
    TableLayout* table = new TableLayout(ctx);
    table->setColumnShrinkable(1, true);
    TableRow* row = new TableRow(ctx);
    // android:layout_column="1"
    TextView* longCell = makeCell(ctx, TABLE_LAYOUT_LONG);
    auto* columnLp = new TableRow::LayoutParams(
            ViewGroup::LayoutParams::WRAP_CONTENT,
            ViewGroup::LayoutParams::WRAP_CONTENT);
    columnLp->column = 1;
    row->addView(longCell, columnLp);
    // android:layout_span="2"
    TextView* spanCell = makeCell(ctx, App::getInstance().getString(
            gui_test::R::string::table_layout_second));
    auto* spanLp = new TableRow::LayoutParams(
            ViewGroup::LayoutParams::WRAP_CONTENT,
            ViewGroup::LayoutParams::WRAP_CONTENT);
    spanLp->span = 2;
    row->addView(spanCell, spanLp);
    // plain third cell
    row->addView(makeCell(ctx, App::getInstance().getString(
            gui_test::R::string::table_layout_third)));
    table->addView(row);
    return table;
}

class TableRowCts : public testing::Test {
protected:
    Context* mActivity = nullptr;

    void SetUp() override { mActivity = &App::getInstance(); }

    void TearDown() override { pumpFor(50); }
};

TEST_F(TableRowCts, Constructor) {
    TableRow tableA(mActivity);
    TableRow tableB(mActivity, nullptr);
}

TEST_F(TableRowCts, SetOnHierarchyChangeListener) {
    TableRow tableRow(mActivity);

    HierarchyChangeRecorder recorder;
    tableRow.setOnHierarchyChangeListener(recorder.listener());

    View* toAdd = new TextView(mActivity);
    tableRow.addView(toAdd);
    EXPECT_EQ(1, recorder.added);
    EXPECT_EQ(&tableRow, recorder.lastAddedParent);
    EXPECT_EQ(toAdd, recorder.lastAddedChild);

    tableRow.removeViewAt(0);
    EXPECT_EQ(1, recorder.removed);
    EXPECT_EQ(&tableRow, recorder.lastRemovedParent);
    EXPECT_EQ(toAdd, recorder.lastRemovedChild);
    // verifyNoMoreInteractions
    EXPECT_EQ(1, recorder.added);
    EXPECT_EQ(1, recorder.removed);
    delete toAdd;

    tableRow.setOnHierarchyChangeListener(ViewGroup::OnHierarchyChangeListener());
    View* second = new TextView(mActivity);
    tableRow.addView(second);
    tableRow.removeViewAt(0);
    EXPECT_EQ(1, recorder.added);
    EXPECT_EQ(1, recorder.removed);
    delete second;
}

TEST_F(TableRowCts, GetVirtualChildAt) {
    // mActivity.setContentView(R.layout.table_layout_1)
    TableLayout* tableLayout = makeTable1(mActivity);
    TableRow* tableRow = dynamic_cast<TableRow*>(tableLayout->getChildAt(0));
    ASSERT_NE(nullptr, tableRow);
    EXPECT_EQ(App::getInstance().getString(gui_test::R::string::table_layout_first),
            std::string(dynamic_cast<TextView*>(
                    tableRow->getVirtualChildAt(0))->getText()));
    EXPECT_EQ(App::getInstance().getString(gui_test::R::string::table_layout_second),
            std::string(dynamic_cast<TextView*>(
                    tableRow->getVirtualChildAt(1))->getText()));
    EXPECT_EQ(App::getInstance().getString(gui_test::R::string::table_layout_third),
            std::string(dynamic_cast<TextView*>(
                    tableRow->getVirtualChildAt(2))->getText()));
    delete tableLayout;

    // mActivity.setContentView(R.layout.table_layout_2)
    tableLayout = makeTable2(mActivity);
    tableRow = dynamic_cast<TableRow*>(tableLayout->getChildAt(0));
    ASSERT_NE(nullptr, tableRow);
    EXPECT_EQ(nullptr, tableRow->getVirtualChildAt(0));
    EXPECT_EQ(std::string(TABLE_LAYOUT_LONG),
            std::string(dynamic_cast<TextView*>(
                    tableRow->getVirtualChildAt(1))->getText()));
    EXPECT_EQ(App::getInstance().getString(gui_test::R::string::table_layout_second),
            std::string(dynamic_cast<TextView*>(
                    tableRow->getVirtualChildAt(2))->getText()));
    EXPECT_EQ(App::getInstance().getString(gui_test::R::string::table_layout_second),
            std::string(dynamic_cast<TextView*>(
                    tableRow->getVirtualChildAt(3))->getText()));
    EXPECT_EQ(App::getInstance().getString(gui_test::R::string::table_layout_third),
            std::string(dynamic_cast<TextView*>(
                    tableRow->getVirtualChildAt(4))->getText()));
    delete tableLayout;
}

TEST_F(TableRowCts, GetVirtualChildCount) {
    TableLayout* tableLayout = makeTable1(mActivity);
    TableRow* tableRow = dynamic_cast<TableRow*>(tableLayout->getChildAt(0));
    ASSERT_NE(nullptr, tableRow);
    EXPECT_EQ(3, tableRow->getVirtualChildCount());
    delete tableLayout;

    tableLayout = makeTable2(mActivity);
    tableRow = dynamic_cast<TableRow*>(tableLayout->getChildAt(0));
    ASSERT_NE(nullptr, tableRow);
    EXPECT_EQ(5, tableRow->getVirtualChildCount());
    delete tableLayout;
}

// The CTS parses R.layout.table_layout_1; the test pak has no such layout, so
// the parser of an existing gui_test layout supplies the parser-backed
// AttributeSet (the case only asserts a non-null generated LayoutParams).
// The (AttributeSet) null arm uses the port's synthetic empty AttributeSet
// (the documented null stand-in, attributeset.h:36-38).
TEST_F(TableRowCts, GenerateLayoutParamsFromAttributeSet) {
    TableRow tableRow(mActivity);

    auto parser = App::getInstance().getResources().getLayout(
            gui_test::R::layout::abslistview_layout);
    ASSERT_TRUE(parser != nullptr);
    ASSERT_EQ(XmlPullParser::START_TAG, beginDocument(*parser));

    auto* fromParser = tableRow.generateLayoutParams(*parser);
    ASSERT_NE(nullptr, fromParser);
    delete fromParser;

    AttributeSet nullAttrs;
    auto* fromNull = tableRow.generateLayoutParams(nullAttrs);
    ASSERT_NE(nullptr, fromNull);
    delete fromNull;
}

TEST_F(TableRowCts, CheckLayoutParams) {
    MockTableRow mockTableRow(mActivity);

    auto* rowParams = new TableRow::LayoutParams(200, 300);
    EXPECT_TRUE(mockTableRow.pokeCheckLayoutParams(rowParams));
    delete rowParams;

    ViewGroup::LayoutParams params(200, 300);
    EXPECT_FALSE(mockTableRow.pokeCheckLayoutParams(&params));

    RelativeLayout::LayoutParams relativeParams(200, 300);
    EXPECT_FALSE(mockTableRow.pokeCheckLayoutParams(&relativeParams));

    EXPECT_FALSE(mockTableRow.pokeCheckLayoutParams(nullptr));
}

TEST_F(TableRowCts, GenerateDefaultLayoutParams) {
    MockTableRow mockTableRow(mActivity);

    LinearLayout::LayoutParams* layoutParams =
            mockTableRow.pokeGenerateDefaultLayoutParams();
    ASSERT_NE(nullptr, layoutParams);
    EXPECT_TRUE(dynamic_cast<TableRow::LayoutParams*>(layoutParams) != nullptr);
    delete layoutParams;
}

TEST_F(TableRowCts, GenerateLayoutParamsFromLayoutParams) {
    MockTableRow mockTableRow(mActivity);

    ViewGroup::LayoutParams source(200, 300);
    LinearLayout::LayoutParams* layoutParams =
            mockTableRow.pokeGenerateLayoutParams(&source);
    ASSERT_NE(nullptr, layoutParams);
    EXPECT_EQ(200, layoutParams->width);
    EXPECT_EQ(300, layoutParams->height);
    EXPECT_TRUE(dynamic_cast<TableRow::LayoutParams*>(layoutParams) != nullptr);
    delete layoutParams;
}

// AOSP expects NullPointerException (TableRow.java:380-383 - the copy ctor
// dereferences p); the port throws std::invalid_argument (tablerow.cc:304).
TEST_F(TableRowCts, GenerateLayoutParamsFromLayoutParamsNull) {
    MockTableRow mockTableRow(mActivity);

    EXPECT_THROW(mockTableRow.pokeGenerateLayoutParams(nullptr),
            std::invalid_argument);
}

TEST_F(TableRowCts, OnLayout) {
    MockTableRow mockTableRow(mActivity);

    mockTableRow.pokeOnLayout(false, 0, 0, 200, 300);
}

TEST_F(TableRowCts, OnMeasure) {
    MockTableRow mockTableRow(mActivity);

    mockTableRow.pokeOnMeasure(MeasureSpec::EXACTLY, MeasureSpec::EXACTLY);
}

}  // namespace
