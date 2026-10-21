// AOSP CTS ExpandableListView_ExpandableListContextMenuInfoTest port
// (android-16 CTS tree).
// Source: cts/tests/tests/widget/src/android/widget/cts/
//   ExpandableListView_ExpandableListContextMenuInfoTest.java (Apache 2.0)
//   — the single testConstructor case, fully executable.
//
// CDROID mappings:
//   - packedPosition rides int64_t (AOSP long is always 64-bit; a C++ long
//     is 32-bit on LP32 targets) and item ids ride long, per the port's
//     ExpandableListView surface; the literal arms carry LL casts.
//   - assertSame(listview, targetView) maps to pointer equality.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <widget/listview.h>
#include <widget/expandablelistview.h>

using namespace cdroid;

// CTS testConstructor: the info object stores the target view, packed
// position and id verbatim (ExpandableListView_
// ExpandableListContextMenuInfoTest.java:42).
TEST(ExpandableListContextMenuInfoCtsTest, Constructor) {
    ListView listview(&App::getInstance());
    ExpandableListView::ExpandableListContextMenuInfo info(&listview, 100LL, 80L);
    EXPECT_EQ(&listview, info.targetView);
    EXPECT_EQ((int64_t)100, info.packedPosition);
    EXPECT_EQ(80L, info.id);
}
