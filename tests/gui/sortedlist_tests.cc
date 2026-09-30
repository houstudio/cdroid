#include <gtest/gtest.h>
#include <string>
#include <vector>
#include <cdroid.h>
#include <widgetEx/recyclerview/sortedlist.h>
#include <widgetEx/recyclerview/sortedlistadaptercallback.h>

using namespace cdroid;

/* Ports of the core cases from androidx SortedListTest.java: the sorted
   insertion, addAll merge, replaceAll, and the batched notification
   contract. Items are plain values ordered by their id. */

namespace {

class TestItem {
public:
    int id = 0;
    std::string name;
    TestItem() = default;
    TestItem(int i) : id(i) {}
    TestItem(int i, const std::string& n) : id(i), name(n) {}
};

class TestCallback : public SortedList<TestItem>::Callback {
public:
    std::vector<std::string> ops;
    int compare(const TestItem& o1, const TestItem& o2) override {
        return o1.id < o2.id ? -1 : (o1.id == o2.id ? 0 : 1);
    }
    void onInserted(int position, int count) override {
        ops.push_back("I(" + std::to_string(position) + "," + std::to_string(count) + ")");
    }
    void onRemoved(int position, int count) override {
        ops.push_back("R(" + std::to_string(position) + "," + std::to_string(count) + ")");
    }
    void onMoved(int fromPosition, int toPosition) override {
        ops.push_back("M(" + std::to_string(fromPosition) + "," + std::to_string(toPosition) + ")");
    }
    void onChanged(int position, int count) override {
        ops.push_back("C(" + std::to_string(position) + "," + std::to_string(count) + ")");
    }
    bool areContentsTheSame(const TestItem& oldItem, const TestItem& newItem) override {
        return oldItem.name == newItem.name;
    }
    bool areItemsTheSame(const TestItem& item1, const TestItem& item2) override {
        return item1.id == item2.id;
    }
};

} // namespace

TEST(SortedListTest, TestAdd) {
    TestCallback cb;
    SortedList<TestItem> list(cb);
    list.add(TestItem(5));
    list.add(TestItem(3));
    list.add(TestItem(1));
    ASSERT_EQ(3, list.size());
    ASSERT_EQ(1, list.get(0).id);
    ASSERT_EQ(3, list.get(1).id);
    ASSERT_EQ(5, list.get(2).id);
    ASSERT_EQ((size_t)3, cb.ops.size());
    ASSERT_EQ("I(0,1)", cb.ops[0]);
    ASSERT_EQ("I(0,1)", cb.ops[1]);
    ASSERT_EQ("I(0,1)", cb.ops[2]);
}

TEST(SortedListTest, TestAddSameItemReplacesWithoutNotify) {
    TestCallback cb;
    SortedList<TestItem> list(cb);
    list.add(TestItem(1, "a"));
    cb.ops.clear();
    const int index = list.add(TestItem(1, "a"));
    ASSERT_EQ(0, index);
    ASSERT_EQ(1, list.size());
    // same contents: replaced silently, no notifications
    ASSERT_TRUE(cb.ops.empty());
    // different contents: replaced + change notification
    const int changed = list.add(TestItem(1, "b"));
    ASSERT_EQ(0, changed);
    ASSERT_EQ("b", list.get(0).name);
    ASSERT_EQ((size_t)1, cb.ops.size());
    ASSERT_EQ("C(0,1)", cb.ops[0]);
}

TEST(SortedListTest, TestRemoveAndIndexOf) {
    TestCallback cb;
    SortedList<TestItem> list(cb);
    list.add(TestItem(1));
    list.add(TestItem(2));
    list.add(TestItem(3));
    ASSERT_EQ(1, list.indexOf(TestItem(2)));
    ASSERT_TRUE(list.remove(TestItem(2)));
    ASSERT_EQ(2, list.size());
    ASSERT_EQ(SortedList<TestItem>::INVALID_POSITION, list.indexOf(TestItem(2)));
    ASSERT_FALSE(list.remove(TestItem(9)));
    const TestItem removed = list.removeItemAt(0);
    ASSERT_EQ(1, removed.id);
    ASSERT_EQ(1, list.size());
}

TEST(SortedListTest, TestAddAllMerge) {
    TestCallback cb;
    SortedList<TestItem> list(cb);
    list.add(TestItem(2));
    list.add(TestItem(5));
    cb.ops.clear();
    std::vector<TestItem> batch = {TestItem(1), TestItem(2, "two"), TestItem(9), TestItem(5, "five")};
    list.addAll(batch, false);
    ASSERT_EQ(4, list.size());
    ASSERT_EQ(1, list.get(0).id);
    ASSERT_EQ(2, list.get(1).id);
    ASSERT_EQ("two", list.get(1).name); // dedup keeps the later duplicate
    ASSERT_EQ(5, list.get(2).id);
    ASSERT_EQ(9, list.get(3).id);
    // batched: the two adjacent change ops merge, the tail insert stands alone
    ASSERT_EQ((size_t)3, cb.ops.size());
    ASSERT_EQ("I(0,1)", cb.ops[0]);
    ASSERT_EQ("C(1,2)", cb.ops[1]);
    ASSERT_EQ("I(3,1)", cb.ops[2]);
}

TEST(SortedListTest, TestReplaceAll) {
    TestCallback cb;
    SortedList<TestItem> list(cb);
    list.add(TestItem(1));
    list.add(TestItem(2));
    list.add(TestItem(3));
    cb.ops.clear();
    std::vector<TestItem> batch = {TestItem(2), TestItem(3), TestItem(4)};
    list.replaceAll(batch, false);
    ASSERT_EQ(3, list.size());
    ASSERT_EQ(2, list.get(0).id);
    ASSERT_EQ(4, list.get(2).id);
    ASSERT_EQ((size_t)2, cb.ops.size());
    ASSERT_EQ("R(0,1)", cb.ops[0]);
    ASSERT_EQ("I(2,1)", cb.ops[1]);
}

TEST(SortedListTest, TestUpdateItemAt) {
    TestCallback cb;
    SortedList<TestItem> list(cb);
    list.add(TestItem(1, "a"));
    list.add(TestItem(2, "b"));
    cb.ops.clear();
    list.updateItemAt(0, TestItem(1, "a2"));
    ASSERT_EQ("a2", list.get(0).name);
    // same sort position, changed contents -> exactly one change op
    ASSERT_EQ((size_t)1, cb.ops.size());
    ASSERT_EQ("C(0,1)", cb.ops[0]);
    cb.ops.clear();
    // move to the end (sort order change)
    list.updateItemAt(0, TestItem(9, "a9"));
    ASSERT_EQ(2, list.size());
    ASSERT_EQ(9, list.get(1).id);
    ASSERT_EQ("M(0,1)", cb.ops.back());
}

TEST(SortedListTest, TestBatchedUpdatesWindow) {
    TestCallback cb;
    SortedList<TestItem> list(cb);
    list.beginBatchedUpdates();
    list.add(TestItem(2));
    list.add(TestItem(1));
    list.add(TestItem(3));
    ASSERT_TRUE(cb.ops.empty()); // nothing dispatched inside the window
    list.endBatchedUpdates();
    ASSERT_EQ(3, list.size());
    // the three single inserts collapse into one batched op
    ASSERT_EQ((size_t)1, cb.ops.size());
    ASSERT_EQ("I(0,3)", cb.ops[0]);
}

TEST(SortedListTest, TestClear) {
    TestCallback cb;
    SortedList<TestItem> list(cb);
    list.add(TestItem(1));
    list.add(TestItem(2));
    cb.ops.clear();
    list.clear();
    ASSERT_EQ(0, list.size());
    ASSERT_EQ((size_t)1, cb.ops.size());
    ASSERT_EQ("R(0,2)", cb.ops[0]);
}

TEST(SortedListTest, TestGetOutOfBoundsThrows) {
    TestCallback cb;
    SortedList<TestItem> list(cb);
    list.add(TestItem(1));
    ASSERT_THROW(list.get(5), std::out_of_range);
    ASSERT_THROW(list.get(-1), std::out_of_range);
}
