#include <gtest/gtest.h>
#include <string>
#include <vector>
#include <cdroid.h>
#include <widgetEx/recyclerview/asynclistdiffer.h>

using namespace cdroid;

/* AsyncListDiffer ports exercised with synchronous executors on both sides
   (the upstream test injects executors the same way): the diff math, the
   fast paths, the generation discard, and the listener wiring run without
   thread timing in the way. */

namespace {

struct Item {
    int id = 0;
    Item() = default;
    explicit Item(int i) : id(i) {}
};

class ItemCallback : public DiffUtil::ItemCallback<Item> {
public:
    bool areItemsTheSame(const Item& a, const Item& b) override { return a.id == b.id; }
    bool areContentsTheSame(const Item& a, const Item& b) override { return a.id == b.id; }
};

class DirectExecutor : public Executor {
public:
    void execute(Runnable command) override {
        command();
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
    void onChanged(int position, int count, void*) override {
        ops.push_back("C(" + std::to_string(position) + "," + std::to_string(count) + ")");
    }
};

class CountingListener : public AsyncListDiffer<Item>::ListListener {
public:
    int changes = 0;
    void onCurrentListChanged(const std::vector<Item>&, const std::vector<Item>&) override {
        changes++;
    }
};

std::vector<Item> items(std::initializer_list<int> ids) {
    std::vector<Item> out;
    for (int id : ids) out.push_back(Item(id));
    return out;
}

} // namespace

TEST(AsyncListDifferTest, TestFirstInsertAndRemoveAll) {
    RecordingCallback recorder;
    ItemCallback itemCallback;
    DirectExecutor main;
    DirectExecutor background;
    AsyncListDiffer<Item> differ(recorder,
            AsyncDifferConfig<Item>::Builder(itemCallback)
                    .setMainThreadExecutor(&main)
                    .setBackgroundThreadExecutor(&background)
                    .build());

    std::vector<Item> first = items({1, 2, 3});
    differ.submitList(&first);
    ASSERT_EQ((size_t)1, recorder.ops.size());
    ASSERT_EQ("I(0,3)", recorder.ops[0]);
    ASSERT_EQ((size_t)3, differ.getCurrentList().size());

    recorder.ops.clear();
    differ.submitList(nullptr);
    ASSERT_EQ((size_t)1, recorder.ops.size());
    ASSERT_EQ("R(0,3)", recorder.ops[0]);
    ASSERT_EQ((size_t)0, differ.getCurrentList().size());
}

TEST(AsyncListDifferTest, TestDiffDispatch) {
    RecordingCallback recorder;
    ItemCallback itemCallback;
    DirectExecutor main;
    DirectExecutor background;
    AsyncListDiffer<Item> differ(recorder,
            AsyncDifferConfig<Item>::Builder(itemCallback)
                    .setMainThreadExecutor(&main)
                    .setBackgroundThreadExecutor(&background)
                    .build());

    std::vector<Item> first = items({1, 2, 3});
    differ.submitList(&first);
    recorder.ops.clear();

    std::vector<Item> second = items({2, 3, 4});
    differ.submitList(&second);
    // tail addition lands before the head removal (reverse dispatch order)
    ASSERT_EQ((size_t)2, recorder.ops.size());
    ASSERT_EQ("I(3,1)", recorder.ops[0]);
    ASSERT_EQ("R(0,1)", recorder.ops[1]);
    ASSERT_EQ((size_t)3, differ.getCurrentList().size());
    ASSERT_EQ(2, differ.getCurrentList().at(0).id);
}

TEST(AsyncListDifferTest, TestSameListReferenceSkips) {
    RecordingCallback recorder;
    ItemCallback itemCallback;
    DirectExecutor main;
    DirectExecutor background;
    AsyncListDiffer<Item> differ(recorder,
            AsyncDifferConfig<Item>::Builder(itemCallback)
                    .setMainThreadExecutor(&main)
                    .setBackgroundThreadExecutor(&background)
                    .build());

    std::vector<Item> first = items({1, 2, 3});
    differ.submitList(&first);
    recorder.ops.clear();
    // the SAME pointer: identity shortcut, no diff, no ops
    differ.submitList(&first);
    ASSERT_TRUE(recorder.ops.empty());
    ASSERT_EQ((size_t)3, differ.getCurrentList().size());
}

TEST(AsyncListDifferTest, TestListenerAndCommitCallback) {
    RecordingCallback recorder;
    ItemCallback itemCallback;
    DirectExecutor main;
    DirectExecutor background;
    AsyncListDiffer<Item> differ(recorder,
            AsyncDifferConfig<Item>::Builder(itemCallback)
                    .setMainThreadExecutor(&main)
                    .setBackgroundThreadExecutor(&background)
                    .build());
    CountingListener listener;
    differ.addListListener(&listener);
    ASSERT_EQ(0, listener.changes);

    int committed = 0;
    std::vector<Item> first = items({1, 2, 3});
    differ.submitList(&first, [&committed]() { committed++; });
    ASSERT_EQ(1, committed);
    ASSERT_EQ(1, listener.changes);

    differ.removeListListener(&listener);
    std::vector<Item> second = items({1, 2, 3, 4});
    differ.submitList(&second);
    ASSERT_EQ(1, listener.changes); // no more callbacks after removal
}

namespace {
class ConcreteListAdapter : public RecyclerView::ListAdapter<Item> {
private:
    class RowHolder : public RecyclerView::ViewHolder {
    public:
        TextView* textView;
        explicit RowHolder(TextView* tv) : RecyclerView::ViewHolder(tv), textView(tv) {}
    };
public:
    explicit ConcreteListAdapter(DiffUtil::ItemCallback<Item>& cb) : ListAdapter(cb) {}
    RecyclerView::ViewHolder* onCreateViewHolder(ViewGroup*, int) override {
        return new RowHolder(new TextView(&App::getInstance()));
    }
    void onBindViewHolder(RecyclerView::ViewHolder&, int) override {}
    const Item& itemAt(int position) const { return getItem(position); }
};
} // namespace

TEST(AsyncListDifferTest, TestListAdapter) {
    ItemCallback itemCallback;
    ConcreteListAdapter adapter(itemCallback);
    ASSERT_EQ(0, adapter.getItemCount());
    std::vector<Item> first = items({5, 6, 7});
    adapter.submitList(&first);
    ASSERT_EQ(3, adapter.getItemCount());
    ASSERT_EQ(6, adapter.itemAt(1).id);
}
