#include <gtest/gtest.h>
#include <string>
#include <vector>
#include <cdroid.h>
#include <widgetEx/recyclerview/diffutil.h>
#include <widgetEx/recyclerview/listupdatecallback.h>

using namespace cdroid;

/* Ports of the core cases from androidx DiffUtilTest.kt: the diff math, the
   converters, and the dispatchUpdatesTo operation stream (recorded with the
   same I/R/M/C log format the upstream assertions use). */

namespace {

struct Item {
    int id;
    int payload = -1;
    Item(int i, int p) : id(i), payload(p) {}
    explicit Item(int i) : id(i) {}
};

class ListCallback : public DiffUtil::Callback {
private:
    std::vector<Item>& mOldList;
    std::vector<Item>& mNewList;
public:
    ListCallback(std::vector<Item>& oldList, std::vector<Item>& newList)
        : mOldList(oldList), mNewList(newList) {
    }
    int getOldListSize() override { return (int)mOldList.size(); }
    int getNewListSize() override { return (int)mNewList.size(); }
    bool areItemsTheSame(int oldItemPosition, int newItemPosition) override {
        return mOldList.at(oldItemPosition).id == mNewList.at(newItemPosition).id;
    }
    bool areContentsTheSame(int oldItemPosition, int newItemPosition) override {
        return mOldList.at(oldItemPosition).payload
                == mNewList.at(newItemPosition).payload;
    }
    void* getChangePayload(int oldItemPosition, int newItemPosition) override {
        const int oldPayload = mOldList.at(oldItemPosition).payload;
        const int newPayload = mNewList.at(newItemPosition).payload;
        if (oldPayload < 0 || newPayload < 0) {
            return nullptr;
        }
        // return the new payload as the change marker (tests compare it back)
        return (void*)(long)newPayload;
    }
};

class RecordingCallback : public ListUpdateCallback {
public:
    std::vector<std::string> ops;
    void onInserted(int position, int count) override {
        ops.push_back("I(" + std::to_string(position) + "," + std::to_string(count) + ")");
    }
    void onRemoved(int position, int count) override {
        ops.push_back("R(" + std::to_string(position) + "," + std::to_string(count) + ")");
    }
    void onMoved(int fromPosition, int toPosition) override {
        ops.push_back("M(" + std::to_string(fromPosition) + "," + std::to_string(toPosition) + ")");
    }
    void onChanged(int position, int count, void* payload) override {
        ops.push_back("C(" + std::to_string(position) + "," + std::to_string(count) + ","
                + std::to_string((int)(long)payload) + ")");
    }
};

std::vector<Item> items(std::initializer_list<int> ids) {
    std::vector<Item> out;
    for (int id : ids) out.push_back(Item(id));
    return out;
}

} // namespace

TEST(DiffUtilTest, TestNoChange) {
    std::vector<Item> oldList = items({0, 1, 2});
    std::vector<Item> newList = items({0, 1, 2});
    ListCallback cb(oldList, newList);
    DiffUtil::DiffResult result = DiffUtil::calculateDiff(cb);
    RecordingCallback recorder;
    result.dispatchUpdatesTo(recorder);
    ASSERT_TRUE(recorder.ops.empty());
    ASSERT_EQ(0, result.convertOldPositionToNew(0));
    ASSERT_EQ(2, result.convertOldPositionToNew(2));
}

TEST(DiffUtilTest, TestAdd) {
    std::vector<Item> oldList = items({0, 1, 2});
    std::vector<Item> newList = items({0, 1, 2, 3});
    ListCallback cb(oldList, newList);
    DiffUtil::DiffResult result = DiffUtil::calculateDiff(cb);
    RecordingCallback recorder;
    result.dispatchUpdatesTo(recorder);
    ASSERT_EQ((size_t)1, recorder.ops.size());
    ASSERT_EQ("I(3,1)", recorder.ops[0]);
}

TEST(DiffUtilTest, TestRemove) {
    std::vector<Item> oldList = items({0, 1, 2});
    std::vector<Item> newList = items({0, 2});
    ListCallback cb(oldList, newList);
    DiffUtil::DiffResult result = DiffUtil::calculateDiff(cb);
    RecordingCallback recorder;
    result.dispatchUpdatesTo(recorder);
    ASSERT_EQ((size_t)1, recorder.ops.size());
    ASSERT_EQ("R(1,1)", recorder.ops[0]);
    // the removed item has no new position
    ASSERT_EQ(DiffUtil::DiffResult::NO_POSITION, result.convertOldPositionToNew(1));
}

TEST(DiffUtilTest, TestChange) {
    std::vector<Item> oldList = {Item(0, 1), Item(1, 1), Item(2, 1)};
    std::vector<Item> newList = {Item(0, 1), Item(1, 2), Item(2, 1)};
    ListCallback cb(oldList, newList);
    DiffUtil::DiffResult result = DiffUtil::calculateDiff(cb);
    RecordingCallback recorder;
    result.dispatchUpdatesTo(recorder);
    ASSERT_EQ((size_t)1, recorder.ops.size());
    ASSERT_EQ("C(1,1,2)", recorder.ops[0]);
}

TEST(DiffUtilTest, TestMoveDetection) {
    // 3 moved to the front; detectMoves=true should report M + I/R
    std::vector<Item> oldList = items({0, 1, 2, 3});
    std::vector<Item> newList = items({3, 0, 1, 2});
    ListCallback cb(oldList, newList);
    DiffUtil::DiffResult result = DiffUtil::calculateDiff(cb, true);
    RecordingCallback recorder;
    result.dispatchUpdatesTo(recorder);
    ASSERT_EQ((size_t)1, recorder.ops.size());
    ASSERT_EQ("M(3,0)", recorder.ops[0]);
    ASSERT_EQ(0, result.convertOldPositionToNew(3));
    ASSERT_EQ(1, result.convertOldPositionToNew(0));
}

TEST(DiffUtilTest, TestMoveDetectionDisabled) {
    std::vector<Item> oldList = items({0, 1, 2, 3});
    std::vector<Item> newList = items({3, 0, 1, 2});
    ListCallback cb(oldList, newList);
    DiffUtil::DiffResult result = DiffUtil::calculateDiff(cb, false);
    RecordingCallback recorder;
    result.dispatchUpdatesTo(recorder);
    // Upstream's property assertions (testDisableMoveDetection): no moves,
    // one removal and one insertion keep the size, and the displaced item
    // is gone from the mapped set.
    int removed = 0, inserted = 0, moved = 0;
    for (const std::string& op : recorder.ops) {
        if (op[0] == 'R') removed++;
        if (op[0] == 'I') inserted++;
        if (op[0] == 'M') moved++;
    }
    ASSERT_EQ(0, moved);
    ASSERT_EQ(1, removed);
    ASSERT_EQ(1, inserted);
    // the moved-away old slot has no new position, the rest shift up
    ASSERT_EQ(DiffUtil::DiffResult::NO_POSITION, result.convertOldPositionToNew(3));
    for (int oldPos = 0; oldPos < 3; oldPos++) {
        ASSERT_EQ(oldPos + 1, result.convertOldPositionToNew(oldPos));
    }
}

TEST(DiffUtilTest, TestConvertPositions) {
    std::vector<Item> oldList = items({0, 1, 2, 3, 4});
    std::vector<Item> newList = items({1, 2, 3, 4, 5, 6});
    ListCallback cb(oldList, newList);
    DiffUtil::DiffResult result = DiffUtil::calculateDiff(cb);
    // the LCS diagonal is [1,2,3,4]: old 1..4 <-> new 0..3
    ASSERT_EQ(DiffUtil::DiffResult::NO_POSITION, result.convertOldPositionToNew(0));
    ASSERT_EQ(0, result.convertOldPositionToNew(1));
    ASSERT_EQ(3, result.convertOldPositionToNew(4));
    ASSERT_EQ(DiffUtil::DiffResult::NO_POSITION, result.convertNewPositionToOld(4));
    ASSERT_EQ(1, result.convertNewPositionToOld(0));
    ASSERT_EQ(4, result.convertNewPositionToOld(3));
}

TEST(DiffUtilTest, TestAddAndRemove) {
    std::vector<Item> oldList = items({0, 1, 2});
    std::vector<Item> newList = items({1, 2, 3});
    ListCallback cb(oldList, newList);
    DiffUtil::DiffResult result = DiffUtil::calculateDiff(cb);
    RecordingCallback recorder;
    result.dispatchUpdatesTo(recorder);
    // reverse dispatch order: the tail addition lands before the head removal
    ASSERT_EQ((size_t)2, recorder.ops.size());
    ASSERT_EQ("I(3,1)", recorder.ops[0]);
    ASSERT_EQ("R(0,1)", recorder.ops[1]);
}

TEST(DiffUtilTest, TestBatchingCallbackPassthrough) {
    // handing dispatchUpdatesTo our own BatchingListUpdateCallback must have
    // its pending batch flushed at the end (the upstream instanceof reuse)
    std::vector<Item> oldList = items({0, 1, 2});
    std::vector<Item> newList = items({0, 1, 2, 3});
    ListCallback cb(oldList, newList);
    DiffUtil::DiffResult result = DiffUtil::calculateDiff(cb);
    RecordingCallback recorder;
    BatchingListUpdateCallback batching(recorder);
    result.dispatchUpdatesTo(static_cast<ListUpdateCallback&>(batching));
    batching.dispatchLastEvent();
    ASSERT_EQ((size_t)1, recorder.ops.size());
    ASSERT_EQ("I(3,1)", recorder.ops[0]);
}

TEST(DiffUtilTest, TestLargeRandomishDiff) {
    // deterministic shuffle-ish sequence; exercises the Myers path merging
    std::vector<Item> oldList = items({1, 2, 3, 4, 5, 6, 7, 8, 9, 10});
    std::vector<Item> newList = items({10, 9, 2, 3, 4, 5, 6, 7, 11, 12});
    ListCallback cb(oldList, newList);
    DiffUtil::DiffResult result = DiffUtil::calculateDiff(cb, true);
    RecordingCallback recorder;
    result.dispatchUpdatesTo(recorder);
    // property check, upstream style: total inserted ITEMS == 2 (11, 12),
    // total removed ITEMS == 2 (1, 8), and every surviving id round-trips
    // through the converters consistently. (Adjacent ops are batched, so
    // counts come from the op strings, not the op count.)
    int removed = 0, inserted = 0;
    for (const std::string& op : recorder.ops) {
        size_t c1 = op.find(',');
        size_t c2 = op.find(',', c1 + 1);
        if (op[0] == 'R') removed += std::atoi(op.substr(c1 + 1, c2 - c1 - 1).c_str());
        if (op[0] == 'I') inserted += std::atoi(op.substr(c1 + 1, c2 - c1 - 1).c_str());
    }
    ASSERT_EQ(2, removed);
    ASSERT_EQ(2, inserted);
    for (int newPos = 0; newPos < (int)newList.size(); newPos++) {
        const int oldPos = result.convertNewPositionToOld(newPos);
        const bool survived = newList[newPos].id >= 1 && newList[newPos].id <= 10;
        if (survived) {
            ASSERT_NE(DiffUtil::DiffResult::NO_POSITION, oldPos);
            ASSERT_EQ(newList[newPos].id, oldList[oldPos].id);
            ASSERT_EQ(newPos, result.convertOldPositionToNew(oldPos));
        } else {
            // added ids (11, 12) have no old position
            ASSERT_EQ(DiffUtil::DiffResult::NO_POSITION, oldPos);
        }
    }
    // removed ids 1 and 8 map to nothing
    ASSERT_EQ(DiffUtil::DiffResult::NO_POSITION, result.convertOldPositionToNew(0));
    ASSERT_EQ(DiffUtil::DiffResult::NO_POSITION, result.convertOldPositionToNew(7));
}
