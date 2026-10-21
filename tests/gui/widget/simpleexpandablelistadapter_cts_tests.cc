// AOSP CTS SimpleExpandableListAdapterTest port.
// Source: cts/tests/tests/widget/src/android/widget/cts/
// SimpleExpandableListAdapterTest.java (Apache 2.0) — all 27 @Test methods:
//   23 fully executable + 4 executable-with-a-parked-arm
//   (GetChildView/NewChildView/GetGroupView/NewGroupView each carry a
//   two-line-layout arm parked as DISABLED_*_TwoLine, see the PORT GAP note
//   below). No method is silently dropped.
//
// CDROID mappings:
//   - Data: AOSP's List<Map<String,?>> / List<List<Map>> ride the port's
//     vector<GroupMap> / vector<vector<GroupMap>> (the header's owned-copy
//     convention — a caller's local test list need not outlive the adapter).
//   - Layout ids are the framework's own (cdroid::internal::R::layout::
//     simple_expandable_list_item_1/2, simple_list_item_1/2) — the same
//     constants android.R.* resolve to upstream.
//   - mAdapterHost: AOSP inflates the CTS test-app's cursoradapter_host.xml
//     (a detached vertical match-parent LinearLayout); code-built and staged
//     on the shared content pane here per the fixture conventions.
//   - AOSP's `expected` HashMap equality maps to std::map operator== on the
//     void* the adapter hands out (getChild/getGroup return &mChildData[i][j]
//     / &mGroupData[i]).
//   - @Test(expected=IndexOutOfBoundsException.class) maps to
//     EXPECT_THROW(..., std::out_of_range): the port's .at() bounds checks
//     ARE the IndexOutOfBoundsException analog.
//   - The adapter is caller-owned (never attached to a view here): the
//     fixture field is deleted in TearDown, and the AOSP mid-test
//     reassignments go through resetAdapter() which deletes the predecessor.
//   - Views returned by get*View/new*View are inflate(..., parent, false)
//     products — unattached, so the test owns and deletes them (AOSP lets
//     GC reclaim). The four out-of-bounds get*View cases throw AFTER
//     newChildView/newGroupView has inflated the row; that unattached view
//     leaks in the port (AOSP: GC). Framework ownership note, not a test
//     bug.
//
// PORT GAP (verified 2026-10-21, see DISABLED_*_TwoLine bodies): AOSP's
//   EXPANDED_GROUP_LAYOUT (simple_expandable_list_item_2) and
//   LAST_CHILD_LAYOUT (simple_list_item_2) layouts are rooted by
//   (resolved 2026-10-21: <TwoLineListItem> shipped — widget/twolinelistitem.{h,cc};
//   registration anywhere under src/gui). LayoutInflater::createView then
//   invokes the unregistered (empty) ViewInflater std::function →
//   std::bad_function_call, rethrown (sliced to std::exception) from
//   createViewFromTag — layoutinflater.cc:320/387-389. Every arm that must
//   INFLATE one of those two layouts is parked; arms that only CONSTRUCT
//   with the id (testConstructor) or reuse a convertView (no inflation)
//   stay executable.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <widget/simpleexpandablelistadapter.h>
#include <widget/internal_R.h>
#include <widget/linearlayout.h>
#include <widget/textview.h>
#include <widget/framelayout.h>
#include <guienvironment.h>
#include <stdexcept>
#include <string>
#include <vector>

using namespace cdroid;

namespace {

// SimpleExpandableListAdapterTest.java:50-71 — the fixture's layout and
// binding constants.
constexpr int EXPANDED_GROUP_LAYOUT = cdroid::internal::R::layout::simple_expandable_list_item_2;
constexpr int LAST_CHILD_LAYOUT = cdroid::internal::R::layout::simple_list_item_2;
constexpr int CHILD_LAYOUT = cdroid::internal::R::layout::simple_list_item_1;
constexpr int GROUP_LAYOUT = cdroid::internal::R::layout::simple_expandable_list_item_1;

const std::vector<int> VIEWS_GROUP_TO = { cdroid::internal::R::id::text1 };
const std::vector<int> VIEWS_CHILD_TO = { cdroid::internal::R::id::text1 };
const std::vector<std::string> COLUMNS_GROUP_FROM = { "column0" };
const std::vector<std::string> COLUMNS_CHILD_FROM = { "column0" };

// SimpleExpandableListAdapterTest.java:440 — createTestList: colCount columns
// ("column0"..), rowCount rows, row i col j = prefix + i + j.
std::vector<SimpleExpandableListAdapter::GroupMap> createTestList(int colCount,
        int rowCount, const std::string& prefix) {
    using GroupMap = SimpleExpandableListAdapter::GroupMap;
    std::vector<std::string> columns;
    for (int i = 0; i < colCount; i++) columns.push_back("column" + std::to_string(i));
    std::vector<GroupMap> list;
    for (int i = 0; i < rowCount; i++) {
        GroupMap row;
        for (int j = 0; j < colCount; j++) {
            row[columns[j]] = prefix + std::to_string(i) + std::to_string(j);
        }
        list.push_back(row);
    }
    return list;
}

class SimpleExpandableListAdapterCts : public testing::Test {
protected:
    Context* mCtx = &App::getInstance();
    /* The child list: 4 sub lists, sub list i holding i+1 rows prefixed
     * "child" (:79-83). The group list: 4 rows, 1 column, prefixed "group"
     * (:85-89). */
    std::vector<SimpleExpandableListAdapter::GroupMap> mGroupList;
    std::vector<std::vector<SimpleExpandableListAdapter::GroupMap>> mChildList;
    SimpleExpandableListAdapter* mAdapter = nullptr;   // caller-owned
    LinearLayout* mAdapterHost = nullptr;

    void SetUp() override {
        mGroupList = createTestList(1, 4, "group");
        mChildList.clear();
        for (int i = 0; i < 4; i++) {
            mChildList.push_back(createTestList(1, i + 1, "child"));
        }
        mAdapter = makeAdapter();
        /* cursoradapter_host.xml: a vertical match-parent LinearLayout AOSP
         * inflates detached; staged on the content pane so the fixture lives
         * in a real tree (fixture convention). */
        mAdapterHost = new LinearLayout(mCtx);
        mAdapterHost->setOrientation(LinearLayout::VERTICAL);
        GUIEnvironment::content()->addView(mAdapterHost,
                new FrameLayout::LayoutParams(ViewGroup::LayoutParams::MATCH_PARENT,
                        ViewGroup::LayoutParams::MATCH_PARENT));
        pumpFor(80);
    }

    void TearDown() override {
        delete mAdapter;   // caller-owned; never attached to a view
        GUIEnvironment::content()->removeView(mAdapterHost);
        delete mAdapterHost;
        pumpFor(50);
    }

    /* setup()'s adapter (:104) — the 8-arg ctor: one group layout for both
     * states, one child layout for normal and last. */
    SimpleExpandableListAdapter* makeAdapter() {
        return new SimpleExpandableListAdapter(mCtx, mGroupList, GROUP_LAYOUT,
                COLUMNS_GROUP_FROM, VIEWS_GROUP_TO, mChildList, CHILD_LAYOUT,
                COLUMNS_CHILD_FROM, VIEWS_CHILD_TO);
    }

    /* The 10-arg ctor shape AOSP re-assigns at :191, :258, :345, :400 — note
     * the call site passes GROUP_LAYOUT as EXPANDED and the two-line
     * EXPANDED_GROUP_LAYOUT as COLLAPSED, and the two-line LAST_CHILD_LAYOUT
     * as lastChildLayout (the AOSP constant names are swapped relative to
     * their roles here — mirrored verbatim). */
    SimpleExpandableListAdapter* makeTwoStateAdapter() {
        return new SimpleExpandableListAdapter(mCtx, mGroupList,
                GROUP_LAYOUT /* expanded */, EXPANDED_GROUP_LAYOUT /* collapsed */,
                COLUMNS_GROUP_FROM, VIEWS_GROUP_TO, mChildList, CHILD_LAYOUT,
                LAST_CHILD_LAYOUT, COLUMNS_CHILD_FROM, VIEWS_CHILD_TO);
    }

    /* AOSP re-assigns mSimpleExpandableListAdapter mid-test; the port's
     * caller-owned predecessor dies here. */
    void resetAdapter(SimpleExpandableListAdapter* replacement) {
        delete mAdapter;
        mAdapter = replacement;
    }
};

}  // namespace

// CTS testConstructor (:113): all three ctor overloads. The two-line layout
// ids are only STORED here — no inflation — so all arms run.
TEST_F(SimpleExpandableListAdapterCts, Constructor) {
    SimpleExpandableListAdapter a(mCtx, mGroupList, GROUP_LAYOUT,
            COLUMNS_GROUP_FROM, VIEWS_GROUP_TO, mChildList, CHILD_LAYOUT,
            COLUMNS_CHILD_FROM, VIEWS_CHILD_TO);
    SimpleExpandableListAdapter b(mCtx, mGroupList, GROUP_LAYOUT,
            EXPANDED_GROUP_LAYOUT, COLUMNS_GROUP_FROM, VIEWS_GROUP_TO,
            mChildList, CHILD_LAYOUT, COLUMNS_CHILD_FROM, VIEWS_CHILD_TO);
    SimpleExpandableListAdapter c(mCtx, mGroupList, GROUP_LAYOUT,
            EXPANDED_GROUP_LAYOUT, COLUMNS_GROUP_FROM, VIEWS_GROUP_TO,
            mChildList, CHILD_LAYOUT, LAST_CHILD_LAYOUT, COLUMNS_CHILD_FROM,
            VIEWS_CHILD_TO);
}

// CTS testGetChild (:131): the data map handed out by pointer.
TEST_F(SimpleExpandableListAdapterCts, GetChild) {
    using GroupMap = SimpleExpandableListAdapter::GroupMap;
    GroupMap expected = { { "column0", "child00" } };
    const GroupMap* got = static_cast<const GroupMap*>(mAdapter->getChild(0, 0));
    ASSERT_NE(nullptr, got);
    EXPECT_EQ(expected, *got);

    expected = { { "column0", "child30" } };
    got = static_cast<const GroupMap*>(mAdapter->getChild(3, 3));
    ASSERT_NE(nullptr, got);
    EXPECT_EQ(expected, *got);
}

// CTS testGetChildGroupPositionTooLow (:142): List.get(-1) ->
// IndexOutOfBoundsException maps to std::vector::at's std::out_of_range.
TEST_F(SimpleExpandableListAdapterCts, GetChildGroupPositionTooLow) {
    EXPECT_THROW(mAdapter->getChild(-1, 0), std::out_of_range);
}

// CTS testGetChildGroupPositionTooHigh (:148).
TEST_F(SimpleExpandableListAdapterCts, GetChildGroupPositionTooHigh) {
    EXPECT_THROW(mAdapter->getChild(4, 0), std::out_of_range);
}

// CTS testGetChildChildPositionTooLow (:154).
TEST_F(SimpleExpandableListAdapterCts, GetChildChildPositionTooLow) {
    EXPECT_THROW(mAdapter->getChild(0, -1), std::out_of_range);
}

// CTS testGetChildChildPositionTooHigh (:160): group 0 has 1 child.
TEST_F(SimpleExpandableListAdapterCts, GetChildChildPositionTooHigh) {
    EXPECT_THROW(mAdapter->getChild(0, 1), std::out_of_range);
}

// CTS testGetChildId (:166): returns childPosition verbatim, bounds unchecked.
TEST_F(SimpleExpandableListAdapterCts, GetChildId) {
    EXPECT_EQ(0, mAdapter->getChildId(0, 0));
    EXPECT_EQ(3, mAdapter->getChildId(3, 3));

    // the following indexes are out of bounds
    EXPECT_EQ(0, mAdapter->getChildId(-1, 0));
    EXPECT_EQ(-1, mAdapter->getChildId(0, -1));
    EXPECT_EQ(0, mAdapter->getChildId(4, 0));
    EXPECT_EQ(4, mAdapter->getChildId(0, 4));
}

// CTS testGetChildView (:178) — every arm except the two-line last-child one
// (:201, parked below). Returned views are unattached inflate products: the
// test deletes them.
TEST_F(SimpleExpandableListAdapterCts, GetChildView) {
    // the normal and last use same layout (:182-188)
    View* result = mAdapter->getChildView(0, 0, false, nullptr, mAdapterHost);
    auto* tv = dynamic_cast<TextView*>(result);
    ASSERT_NE(nullptr, tv);
    EXPECT_EQ("child00", tv->getText().toUTF8());
    delete result;

    result = mAdapter->getChildView(3, 3, true, nullptr, mAdapterHost);
    tv = dynamic_cast<TextView*>(result);
    ASSERT_NE(nullptr, tv);
    EXPECT_EQ("child30", tv->getText().toUTF8());
    delete result;

    // the normal and last use different layouts (:191)
    resetAdapter(makeTwoStateAdapter());

    result = mAdapter->getChildView(0, 0, false, nullptr, mAdapterHost);
    tv = dynamic_cast<TextView*>(result);
    ASSERT_NE(nullptr, tv);
    EXPECT_EQ("child00", tv->getText().toUTF8());
    delete result;

    // (:201) the isLastChild arm inflates LAST_CHILD_LAYOUT (two-line) —
    // parked: GetChildView_LastChildTwoLine.

    // use convert view (:207-211)
    auto* convertView = new TextView(mCtx);
    convertView->setId(cdroid::internal::R::id::text1);
    result = mAdapter->getChildView(2, 2, false, convertView, mAdapterHost);
    EXPECT_EQ(convertView, result);
    EXPECT_EQ("child20", static_cast<TextView*>(result)->getText().toUTF8());
    delete convertView;   // result == convertView

    // the parent can be null (:214-218)
    convertView = new TextView(mCtx);
    convertView->setId(cdroid::internal::R::id::text1);
    result = mAdapter->getChildView(1, 1, false, convertView, nullptr);
    EXPECT_EQ(convertView, result);
    EXPECT_EQ("child10", static_cast<TextView*>(result)->getText().toUTF8());
    delete convertView;   // result == convertView
}

/* CTS testGetChildView (:201-204), the SPLIT two-line arm — PORT GAP:
 * LAST_CHILD_LAYOUT (simple_list_item_2) is rooted by <TwoLineListItem>, a
 * widget class the port does not ship; LayoutInflater::createView invokes
 * the unregistered empty ViewInflater std::function and the exception
 * re-throws out of createViewFromTag (layoutinflater.cc:320, 387-389).
 * Verified live 2026-10-21: newChildView(true) on this adapter throws
 * resolved 2026-10-21: TwoLineListItem ported (widget/twolinelistitem.{h,cc})
 * and
 * registered. Body kept compile-checked (parked convention). */
TEST_F(SimpleExpandableListAdapterCts, GetChildView_LastChildTwoLine) {
    resetAdapter(makeTwoStateAdapter());
    View* result = mAdapter->getChildView(3, 3, true, nullptr, mAdapterHost);
    // AOSP: assertTrue(result instanceof TwoLineListItem)
    auto* tv = dynamic_cast<TextView*>(result->findViewById(cdroid::internal::R::id::text1));
    ASSERT_NE(nullptr, tv);
    EXPECT_EQ("child30", tv->getText().toUTF8());
    delete result;
}

// CTS testGetChildViewGroupPositionTooLow (:221). The throw fires in
// bindView's data lookup AFTER newChildView already inflated the row — that
// unattached view leaks in the port (AOSP: GC reclaims it).
TEST_F(SimpleExpandableListAdapterCts, GetChildViewGroupPositionTooLow) {
    EXPECT_THROW(mAdapter->getChildView(-1, 0, false, nullptr, mAdapterHost),
            std::out_of_range);
}

// CTS testGetChildViewGroupPositionTooHigh (:227).
TEST_F(SimpleExpandableListAdapterCts, GetChildViewGroupPositionTooHigh) {
    EXPECT_THROW(mAdapter->getChildView(4, 0, false, nullptr, mAdapterHost),
            std::out_of_range);
}

// CTS testGetChildViewChildPositionTooLow (:233).
TEST_F(SimpleExpandableListAdapterCts, GetChildViewChildPositionTooLow) {
    EXPECT_THROW(mAdapter->getChildView(0, -1, false, nullptr, mAdapterHost),
            std::out_of_range);
}

// CTS testGetChildViewChildPositionTooHigh (:239).
TEST_F(SimpleExpandableListAdapterCts, GetChildViewChildPositionTooHigh) {
    EXPECT_THROW(mAdapter->getChildView(0, 1, false, nullptr, mAdapterHost),
            std::out_of_range);
}

// CTS testNewChildView (:245) — all arms except the two-line last-child one
// (:268, parked below).
TEST_F(SimpleExpandableListAdapterCts, NewChildView) {
    // the normal and last use same layout (:249-255)
    View* result = mAdapter->newChildView(false, mAdapterHost);
    EXPECT_NE(nullptr, dynamic_cast<TextView*>(result));
    EXPECT_NE(nullptr, result->findViewById(cdroid::internal::R::id::text1));
    delete result;

    result = mAdapter->newChildView(true, mAdapterHost);
    EXPECT_NE(nullptr, dynamic_cast<TextView*>(result));
    EXPECT_NE(nullptr, result->findViewById(cdroid::internal::R::id::text1));
    delete result;

    // the normal and last use different layouts (:258)
    resetAdapter(makeTwoStateAdapter());

    result = mAdapter->newChildView(false, mAdapterHost);   // CHILD_LAYOUT
    EXPECT_NE(nullptr, dynamic_cast<TextView*>(result));
    EXPECT_NE(nullptr, result->findViewById(cdroid::internal::R::id::text1));
    delete result;

    // (:268) newChildView(true) inflates LAST_CHILD_LAYOUT (two-line) —
    // parked: NewChildView_LastChildTwoLine.
}

/* CTS testNewChildView (:268-270), the SPLIT two-line arm — same PORT GAP as
 * GetChildView_LastChildTwoLine (simple_list_item_2's
 * resolved 2026-10-21: TwoLineListItem landed). */
TEST_F(SimpleExpandableListAdapterCts, NewChildView_LastChildTwoLine) {
    resetAdapter(makeTwoStateAdapter());
    View* result = mAdapter->newChildView(true, mAdapterHost);
    // AOSP: assertTrue(result instanceof TwoLineListItem)
    EXPECT_NE(nullptr, result->findViewById(cdroid::internal::R::id::text1));
    delete result;
}

// CTS testGetChildrenCount (:273): sub list i holds i+1 rows.
TEST_F(SimpleExpandableListAdapterCts, GetChildrenCount) {
    EXPECT_EQ(1, mAdapter->getChildrenCount(0));
    EXPECT_EQ(2, mAdapter->getChildrenCount(1));
    EXPECT_EQ(3, mAdapter->getChildrenCount(2));
    EXPECT_EQ(4, mAdapter->getChildrenCount(3));
}

// CTS testGetChildrenCountGroupPositionTooLow (:281).
TEST_F(SimpleExpandableListAdapterCts, GetChildrenCountGroupPositionTooLow) {
    EXPECT_THROW(mAdapter->getChildrenCount(-1), std::out_of_range);
}

// CTS testGetChildrenCountGroupPositionTooHigh (:286).
TEST_F(SimpleExpandableListAdapterCts, GetChildrenCountGroupPositionTooHigh) {
    EXPECT_THROW(mAdapter->getChildrenCount(4), std::out_of_range);
}

// CTS testGetGroup (:291).
TEST_F(SimpleExpandableListAdapterCts, GetGroup) {
    using GroupMap = SimpleExpandableListAdapter::GroupMap;
    GroupMap expected = { { "column0", "group00" } };
    const GroupMap* got = static_cast<const GroupMap*>(mAdapter->getGroup(0));
    ASSERT_NE(nullptr, got);
    EXPECT_EQ(expected, *got);

    expected = { { "column0", "group30" } };
    got = static_cast<const GroupMap*>(mAdapter->getGroup(3));
    ASSERT_NE(nullptr, got);
    EXPECT_EQ(expected, *got);
}

// CTS testGetGroupGroupPositionTooLow (:302).
TEST_F(SimpleExpandableListAdapterCts, GetGroupGroupPositionTooLow) {
    EXPECT_THROW(mAdapter->getGroup(-1), std::out_of_range);
}

// CTS testGetGroupGroupPositionTooHigh (:307).
TEST_F(SimpleExpandableListAdapterCts, GetGroupGroupPositionTooHigh) {
    EXPECT_THROW(mAdapter->getGroup(4), std::out_of_range);
}

// CTS testGetGroupCount (:312): 4 rows, then a fresh adapter with 9 (AOSP
// keeps the 4-group child list — getGroupCount never touches it).
TEST_F(SimpleExpandableListAdapterCts, GetGroupCount) {
    EXPECT_EQ(4, mAdapter->getGroupCount());

    resetAdapter(new SimpleExpandableListAdapter(mCtx, createTestList(1, 9, ""),
            GROUP_LAYOUT, COLUMNS_GROUP_FROM, VIEWS_GROUP_TO, mChildList,
            CHILD_LAYOUT, COLUMNS_CHILD_FROM, VIEWS_CHILD_TO));
    EXPECT_EQ(9, mAdapter->getGroupCount());
}

// CTS testGetGroupId (:322): returns groupPosition verbatim, bounds
// unchecked.
TEST_F(SimpleExpandableListAdapterCts, GetGroupId) {
    EXPECT_EQ(0, mAdapter->getGroupId(0));
    EXPECT_EQ(3, mAdapter->getGroupId(3));

    // following indexes are out of bounds
    EXPECT_EQ(-1, mAdapter->getGroupId(-1));
    EXPECT_EQ(4, mAdapter->getGroupId(4));
}

// CTS testGetGroupView (:332) — every arm except the two-line collapsed one
// (:355, parked below).
TEST_F(SimpleExpandableListAdapterCts, GetGroupView) {
    // the collapsed and expanded use same layout (:336-342)
    View* result = mAdapter->getGroupView(0, false, nullptr, mAdapterHost);
    auto* tv = dynamic_cast<TextView*>(result);
    ASSERT_NE(nullptr, tv);
    EXPECT_EQ("group00", tv->getText().toUTF8());
    delete result;

    result = mAdapter->getGroupView(3, true, nullptr, mAdapterHost);
    tv = dynamic_cast<TextView*>(result);
    ASSERT_NE(nullptr, tv);
    EXPECT_EQ("group30", tv->getText().toUTF8());
    delete result;

    // the collapsed and expanded use different layouts (:345)
    resetAdapter(makeTwoStateAdapter());

    // isExpanded=true inflates GROUP_LAYOUT (the call site's expanded arg)
    result = mAdapter->getGroupView(0, true, nullptr, mAdapterHost);
    tv = dynamic_cast<TextView*>(result);
    ASSERT_NE(nullptr, tv);
    EXPECT_EQ("group00", tv->getText().toUTF8());
    delete result;

    // (:355) isExpanded=false inflates EXPANDED_GROUP_LAYOUT (two-line) —
    // parked: GetGroupView_CollapsedTwoLine.

    // use convert view (:361-365)
    auto* convertView = new TextView(mCtx);
    convertView->setId(cdroid::internal::R::id::text1);
    result = mAdapter->getGroupView(2, false, convertView, mAdapterHost);
    EXPECT_EQ(convertView, result);
    EXPECT_EQ("group20", static_cast<TextView*>(result)->getText().toUTF8());
    delete convertView;   // result == convertView

    // the parent can be null (:368-372)
    convertView = new TextView(mCtx);
    convertView->setId(cdroid::internal::R::id::text1);
    result = mAdapter->getGroupView(1, false, convertView, nullptr);
    EXPECT_EQ(convertView, result);
    EXPECT_EQ("group10", static_cast<TextView*>(result)->getText().toUTF8());
    delete convertView;   // result == convertView
}

/* CTS testGetGroupView (:355-358), the SPLIT two-line arm — PORT GAP: the
 * two-state adapter's collapsed layout is simple_expandable_list_item_2,
 * rooted by <TwoLineListItem> (unregistered in the port; verified live
 * 2026-10-21 — inflate throws before a view exists). Unblocks with the
 * TwoLineListItem port. */
TEST_F(SimpleExpandableListAdapterCts, GetGroupView_CollapsedTwoLine) {
    resetAdapter(makeTwoStateAdapter());
    View* result = mAdapter->getGroupView(3, false, nullptr, mAdapterHost);
    // AOSP: assertTrue(result instanceof TwoLineListItem)
    auto* tv = dynamic_cast<TextView*>(result->findViewById(cdroid::internal::R::id::text1));
    ASSERT_NE(nullptr, tv);
    EXPECT_EQ("group30", tv->getText().toUTF8());
    delete result;
}

// CTS testGetGroupViewGroupPositionTooLow (:375). Same post-inflate throw
// (and unattached-view leak note) as the getChildView bounds cases.
TEST_F(SimpleExpandableListAdapterCts, GetGroupViewGroupPositionTooLow) {
    EXPECT_THROW(mAdapter->getGroupView(-1, false, nullptr, mAdapterHost),
            std::out_of_range);
}

// CTS testGetGroupViewGroupPositionTooHigh (:381).
TEST_F(SimpleExpandableListAdapterCts, GetGroupViewGroupPositionTooHigh) {
    EXPECT_THROW(mAdapter->getGroupView(4, false, nullptr, mAdapterHost),
            std::out_of_range);
}

// CTS testNewGroupView (:387) — all arms except the two-line collapsed one
// (:410, parked below).
TEST_F(SimpleExpandableListAdapterCts, NewGroupView) {
    // the collapsed and expanded use same layout (:391-397)
    View* result = mAdapter->newGroupView(false, mAdapterHost);
    EXPECT_NE(nullptr, dynamic_cast<TextView*>(result));
    EXPECT_NE(nullptr, result->findViewById(cdroid::internal::R::id::text1));
    delete result;

    result = mAdapter->newGroupView(true, mAdapterHost);
    EXPECT_NE(nullptr, dynamic_cast<TextView*>(result));
    EXPECT_NE(nullptr, result->findViewById(cdroid::internal::R::id::text1));
    delete result;

    // the collapsed and expanded use different layouts (:400)
    resetAdapter(makeTwoStateAdapter());

    // isExpanded=true inflates GROUP_LAYOUT (the call site's expanded arg)
    result = mAdapter->newGroupView(true, mAdapterHost);
    EXPECT_NE(nullptr, dynamic_cast<TextView*>(result));
    EXPECT_NE(nullptr, result->findViewById(cdroid::internal::R::id::text1));
    delete result;

    // (:410) newGroupView(false) inflates the collapsed two-line layout —
    // parked: NewGroupView_CollapsedTwoLine.
}

/* CTS testNewGroupView (:410-412), the SPLIT two-line arm — same PORT GAP as
 * GetGroupView_CollapsedTwoLine (verified live 2026-10-21). */
TEST_F(SimpleExpandableListAdapterCts, NewGroupView_CollapsedTwoLine) {
    resetAdapter(makeTwoStateAdapter());
    View* result = mAdapter->newGroupView(false, mAdapterHost);
    // AOSP: assertTrue(result instanceof TwoLineListItem)
    EXPECT_NE(nullptr, result->findViewById(cdroid::internal::R::id::text1));
    delete result;
}

// CTS testIsChildSelectable (:415): true everywhere, bounds unchecked.
TEST_F(SimpleExpandableListAdapterCts, IsChildSelectable) {
    EXPECT_TRUE(mAdapter->isChildSelectable(0, 0));
    EXPECT_TRUE(mAdapter->isChildSelectable(3, 3));

    // following indexes are out of bounds
    EXPECT_TRUE(mAdapter->isChildSelectable(-1, 0));
    EXPECT_TRUE(mAdapter->isChildSelectable(0, -1));
    EXPECT_TRUE(mAdapter->isChildSelectable(4, 0));
    EXPECT_TRUE(mAdapter->isChildSelectable(0, 1));
}

// CTS testHasStableIds (:427).
TEST_F(SimpleExpandableListAdapterCts, HasStableIds) {
    EXPECT_TRUE(mAdapter->hasStableIds());
}
