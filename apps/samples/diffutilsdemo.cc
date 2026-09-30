#include <cdroid.h>
#include <widgetEx/recyclerview/recyclerview.h>
#include <widgetEx/recyclerview/diffutil.h>
#include <widgetEx/recyclerview/sortedlist.h>
#include <widgetEx/recyclerview/sortedlistadaptercallback.h>
#include <widgetEx/recyclerview/concatadapter.h>
#include <widgetEx/recyclerview/linearlayoutmanager.h>
#include <widgetEx/recyclerview/defaultitemanimator.h>
#include <widgetEx/recyclerview/asynclistutil.h>

#include <cstdlib>
#include <memory>
#include <random>

/* Dedicated exercise rig for the DiffUtil / SortedList / ConcatAdapter
   ports (androidx.recyclerview.widget). One window, three phases cycled by
   a timer; each phase drives a RecyclerView through one family so the
   behavior is observable live and assertable headless:
     --phase=diff|sorted|concat|all   (default all)
     --loops=N                        cycles per phase (default 3; 0 = forever)
   Every mutation logs a line "PHASE op ..." and the app exits 0 after the
   final cycle, so a soak can grep the log and check the exit code. */

using namespace cdroid;

static std::mt19937 sRng{12345};

static int randBelow(int n) { return (int)(sRng() % (unsigned)n); }

/* A simple string-row adapter shared by all three phases. */
class RowAdapter : public RecyclerView::Adapter {
public:
    class ViewHolder : public RecyclerView::ViewHolder {
    public:
        TextView* textView;
        explicit ViewHolder(TextView* tv) : RecyclerView::ViewHolder(tv), textView(tv) {}
    };
private:
    std::vector<std::string> mItems;
public:
    RowAdapter() = default;
    explicit RowAdapter(const std::vector<std::string>& items) : mItems(items) {}

    ViewHolder* onCreateViewHolder(ViewGroup* parent, int viewType) override {
        TextView* view = new TextView(&App::getInstance());
        view->setText("");
        view->setTextSize(24);
        view->setPadding(24, 16, 24, 16);
        view->setGravity(Gravity::CENTER_VERTICAL);
        view->setLayoutParams(new RecyclerView::LayoutParams(
                RecyclerView::LayoutParams::MATCH_PARENT, 72));
        return new ViewHolder(view);
    }

    void onBindViewHolder(RecyclerView::ViewHolder& holder, int position) override {
        ((ViewHolder&) holder).textView->setText(mItems.at(position));
    }

    int getItemCount() override { return (int)mItems.size(); }

    const std::vector<std::string>& items() const { return mItems; }
    void swap(std::vector<std::string> next) { mItems.swap(next); }
};

/* ============================== phase 1: DiffUtil ============================== */

struct DiffPhase {
    RowAdapter* adapter;
    std::vector<std::string> current;

    static std::vector<std::string> mutate(const std::vector<std::string>& src, int round) {
        std::vector<std::string> next = src;
        // deterministic-ish shuffle + a couple of edits so the diff sees
        // adds, removes and moves every round
        if (next.size() > 2) std::swap(next.at(randBelow(next.size())), next.at(randBelow(next.size())));
        if (round % 3 == 0 && !next.empty()) next.erase(next.begin() + randBelow(next.size()));
        if (round % 2 == 0) next.push_back("Diff row #" + std::to_string(round));
        return next;
    }
};

class DiffCallback : public DiffUtil::Callback {
private:
    const std::vector<std::string>& mOldList;
    const std::vector<std::string>& mNewList;
public:
    DiffCallback(const std::vector<std::string>& oldList, const std::vector<std::string>& newList)
        : mOldList(oldList), mNewList(newList) {
    }
    int getOldListSize() override { return (int)mOldList.size(); }
    int getNewListSize() override { return (int)mNewList.size(); }
    bool areItemsTheSame(int oldPos, int newPos) override {
        return mOldList.at(oldPos) == mNewList.at(newPos);
    }
    bool areContentsTheSame(int oldPos, int newPos) override {
        return mOldList.at(oldPos) == mNewList.at(newPos);
    }
};

static void runDiffRound(DiffPhase& phase, int round) {
    std::vector<std::string> next = DiffPhase::mutate(phase.current, round);
    DiffCallback cb(phase.current, next);
    DiffUtil::DiffResult result = DiffUtil::calculateDiff(cb, true);
    class CountingCallback : public ListUpdateCallback {
    public:
        int inserted = 0, removed = 0, moved = 0, changed = 0;
        void onInserted(int, int c) override { inserted += c; }
        void onRemoved(int, int c) override { removed += c; }
        void onMoved(int, int) override { moved++; }
        void onChanged(int, int c, void*) override { changed += c; }
    } counter;
    result.dispatchUpdatesTo(counter);
    AdapterListUpdateCallback updater(*phase.adapter);
    result.dispatchUpdatesTo(updater);
    phase.current.swap(next);
    phase.adapter->swap(phase.current);
    LOGD("DIFF op round=%d I=%d R=%d M=%d C=%d size=%d", round,
            counter.inserted, counter.removed, counter.moved, counter.changed,
            (int)phase.current.size());
}

/* ============================== phase 2: SortedList ============================== */

class SortedItem {
public:
    int id = 0;
    std::string text;
    SortedItem() = default;
    explicit SortedItem(int i) : id(i), text("Sorted #" + std::to_string(i)) {}
    SortedItem(int i, const std::string& t) : id(i), text(t) {}
};

class SortedCallback : public SortedList<SortedItem>::Callback {
private:
    RowAdapter* mAdapter;
public:
    std::vector<std::string> rows;
    explicit SortedCallback(RowAdapter* adapter) : mAdapter(adapter) {}
    int compare(const SortedItem& a, const SortedItem& b) override {
        return a.id < b.id ? -1 : (a.id == b.id ? 0 : 1);
    }
    void onInserted(int position, int count) override {
        mAdapter->notifyItemRangeInserted(position, count);
    }
    void onRemoved(int position, int count) override {
        mAdapter->notifyItemRangeRemoved(position, count);
    }
    void onMoved(int from, int to) override {
        mAdapter->notifyItemMoved(from, to);
    }
    void onChanged(int position, int count) override {
        mAdapter->notifyItemRangeChanged(position, count);
    }
    bool areContentsTheSame(const SortedItem& a, const SortedItem& b) override {
        return a.text == b.text;
    }
    bool areItemsTheSame(const SortedItem& a, const SortedItem& b) override {
        return a.id == b.id;
    }
};

struct SortedPhase {
    RowAdapter* adapter;
    SortedCallback* callback;
    SortedList<SortedItem>* list;
};

static void runSortedRound(SortedPhase& phase, int round) {
    switch (round % 4) {
    case 0:
        phase.list->add(SortedItem(randBelow(100)));
        break;
    case 1: {
        const int count = phase.list->size();
        if (count > 0) phase.list->removeItemAt(randBelow(count));
        break;
    }
    case 2:
        if (phase.list->size() > 0) {
            const int idx = randBelow(phase.list->size());
            phase.list->updateItemAt(idx, SortedItem(randBelow(100), "resorted"));
        }
        break;
    default:
        phase.list->beginBatchedUpdates();
        phase.list->add(SortedItem(randBelow(100)));
        phase.list->add(SortedItem(randBelow(100)));
        phase.list->endBatchedUpdates();
        break;
    }
    LOGD("SORTED op round=%d size=%d", round, phase.list->size());
}

/* ============================== phase 3: ConcatAdapter ============================== */

struct ConcatPhase {
    RowAdapter* a;
    RowAdapter* b;
    ConcatAdapter* concat;
};

static void runConcatRound(ConcatPhase& phase, int round) {
    switch (round % 3) {
    case 0:
        phase.a->swap({"Concat A1", "Concat A2", "Concat A3"});
        break;
    case 1:
        phase.b->swap({"Concat B1", "Concat B2"});
        break;
    default: {
        static int sToggle = 0;
        sToggle++;
        RowAdapter* victim = (sToggle % 2) ? phase.a : phase.b;
        if (phase.concat->getAdapters().size() > 1) {
            phase.concat->removeAdapter(victim);
            phase.concat->addAdapter(victim);
        }
        break;
    }
    }
    LOGD("CONCAT op round=%d total=%d", round, phase.concat->getItemCount());
}

/* ============================== phase 4: AsyncListUtil ============================== */

class AsyncViewCallback;

struct AsyncPhase {
    RowAdapter* adapter;
    AsyncListUtil<int>* util = nullptr;
    AsyncViewCallback* viewCallback = nullptr;
    RecyclerView* rv = nullptr;
};

class AsyncDataCallback : public AsyncListUtil<int>::DataCallback {
public:
    int refreshData() override { return 64; }
    void fillData(std::vector<int>& data, int startPosition, int itemCount) override {
        for (int i = 0; i < itemCount; i++) {
            data[i] = startPosition + i; // "loads" instantly
        }
    }
};

class AsyncViewCallback : public AsyncListUtil<int>::ViewCallback {
private:
    RecyclerView* mRv;
public:
    int loadedEvents = 0;
    explicit AsyncViewCallback(RecyclerView* rv) : mRv(rv) {}
    void getItemRangeInto(int outRange[2]) override {
        LinearLayoutManager* lm = (LinearLayoutManager*) mRv->getLayoutManager();
        outRange[0] = std::max(0, lm->findFirstVisibleItemPosition());
        outRange[1] = std::max(outRange[0], lm->findLastVisibleItemPosition());
    }
    void onDataRefresh() override {
        mRv->getAdapter()->notifyDataSetChanged();
    }
    void onItemLoaded(int position) override {
        loadedEvents++;
        mRv->getAdapter()->notifyItemChanged(position);
    }
};

static void runAsyncRound(AsyncPhase& phase, int round) {
    phase.util->onRangeChanged();
    if (phase.util->getItemCount() > 0) {
        const int* item = phase.util->getItem(5); // exercises the missing-position path
        LOGD("ASYNC item5=%s", item ? std::to_string(*item).c_str() : "loading");
    }
    LOGD("ASYNC op round=%d itemCount=%d loadedEvents=%d", round,
            phase.util->getItemCount(), phase.viewCallback->loadedEvents);
}

/* ============================== rig ============================== */

int main(int argc, const char* argv[]) {
    std::string phaseArg = "all";
    int loops = 3;
    for (int i = 1; i < argc; i++) {
        std::string arg = argv[i];
        if (arg.rfind("--phase=", 0) == 0) phaseArg = arg.substr(8);
        else if (arg.rfind("--loops=", 0) == 0) loops = std::atoi(arg.substr(8).c_str());
    }
    App app(argc, argv);

    Window* window = new Window(0, 0, -1, -1);
    RecyclerView* rv = new RecyclerView(&App::getInstance());
    rv->setLayoutManager(std::make_unique<LinearLayoutManager>(&app));
    rv->setItemAnimator(new DefaultItemAnimator());
    window->addView(rv);

    DiffPhase diff;
    diff.adapter = new RowAdapter();
    for (int i = 0; i < 8; i++) diff.current.push_back("Diff row " + std::to_string(i));
    diff.adapter->swap(diff.current);

    SortedPhase sorted;
    sorted.adapter = new RowAdapter();
    sorted.callback = new SortedCallback(sorted.adapter);
    sorted.list = new SortedList<SortedItem>(*sorted.callback);

    ConcatPhase concat;
    concat.a = new RowAdapter({"Concat A1", "Concat A2"});
    concat.b = new RowAdapter({"Concat B1", "Concat B2", "Concat B3"});
    concat.concat = new ConcatAdapter({concat.a, concat.b});

    AsyncPhase async;
    async.adapter = new RowAdapter();
    static AsyncDataCallback sAsyncData;
    static RecyclerView* sRv = rv;

    const bool wantDiff = phaseArg == "all" || phaseArg == "diff";
    const bool wantSorted = phaseArg == "all" || phaseArg == "sorted";
    const bool wantConcat = phaseArg == "all" || phaseArg == "concat";
    const bool wantAsync = phaseArg == "all" || phaseArg == "async";

    int round = 0;
    const int remaining = loops * 4; // each phase fires once per 4-tick cycle

    // AsyncListUtil needs the live RecyclerView for its range queries; it is
    // created lazily on its first slot so the initial layout has happened.
    bool asyncReady = false;

    // Self-referencing runnable holder (posting a copy of the function would
    // otherwise not reach the next iteration) - the shared_ptr idiom from the
    // rv-hammer sample.
    auto tick = std::make_shared<std::function<void()>>();
    *tick = [&, tick]() -> void {
        const int slot = round % 4;
        if (slot == 0 && wantDiff) runDiffRound(diff, round / 4);
        if (slot == 1 && wantSorted) runSortedRound(sorted, round / 4);
        if (slot == 2 && wantConcat) runConcatRound(concat, round / 4);
        if (slot == 3 && wantAsync) {
            if (!asyncReady) {
                async.viewCallback = new AsyncViewCallback(sRv);
                async.util = new AsyncListUtil<int>(10, sAsyncData, *async.viewCallback);
                async.rv = sRv;
                // the async phase owns the RecyclerView from here on
                std::vector<std::string> rows;
                for (int i = 0; i < async.util->getItemCount(); i++) {
                    rows.push_back("Async row " + std::to_string(i));
                }
                async.adapter->swap(rows);
                sRv->setAdapter(async.adapter);
                asyncReady = true;
            }
            runAsyncRound(async, round / 4);
        }
        round++;
        if (round >= remaining) {
            LOGD("RIG done rounds=%d diffSize=%d sortedSize=%d concatTotal=%d", round,
                    (int)diff.current.size(), sorted.list->size(), concat.concat->getItemCount());
            App::getInstance().exit(0);
            return;
        }
        rv->postDelayed(*tick, 700);
    };
    rv->postDelayed(*tick, 700);

    return app.exec();
}
