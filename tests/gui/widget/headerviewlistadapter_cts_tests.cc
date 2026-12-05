// Port of AOSP CTS HeaderViewListAdapterTest
// (cts/tests/tests/widget/src/android/widget/cts/HeaderViewListAdapterTest.java).
// Verbatim case bodies over the CTS fixture (FullAdapter: 1 item / stable
// ids; EmptyAdapter: 0 items / Filterable). Pure adapter logic — the CTS's
// `lv.new FixedViewInfo()` inner-class anchor becomes a standalone
// cdroid::FixedViewInfo (listview.h); the anchor ListView has no behavior.
//
// Ownership: a HeaderViewListAdapter DELETES the FixedViewInfo records it
// still holds at destruction (but not their views); a removed record is the
// test's to free. The CTS reuses ONE ArrayList pair across several wrappers
// (GC-pinned); since each port wrapper frees its own records, every wrapper
// below gets a fresh pair — CTS `new ArrayList<>(n)` (capacity) maps to
// reserve(n), never to n null slots.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <widget/headerviewlistadapter.h>
#include <widget/listview.h>

using namespace cdroid;

namespace {

// CTS HeaderViewFilterTest (HeaderViewListAdapterTest.java:505): a Filter
// whose round is a no-op. Java performFiltering returns null — with the
// shared_ptr transport that maps exactly (nullptr; a delivered empty
// object on the publish side, the documented reference-nullity seam).
class HeaderViewFilterTest : public Filter {
protected:
    std::shared_ptr<FilterResults> performFiltering(const std::string&) override {
        return nullptr;
    }
    void publishResults(const std::string&, FilterResults&) override {}
};

// CTS HeaderViewEmptyAdapter (implements ListAdapter, Filterable).
class HeaderViewEmptyAdapter : public Adapter, public Filterable {
private:
    HeaderViewFilterTest mFilter;

public:
    bool areAllItemsEnabled() const override { return false; }
    bool isEnabled(int position) const override { return true; }
    int getCount() const override { return 0; }
    void* getItem(int position) const override { return nullptr; }
    long getItemId(int position) const override { return position; }
    bool hasStableIds() const override { return false; }
    View* getView(int position, View* convertView, ViewGroup* parent) override {
        return nullptr;
    }
    int getItemViewType(int position) const override { return 0; }
    int getViewTypeCount() const override { return 1; }
    bool isEmpty() const override { return true; }
    Filter* getFilter() override { return &mFilter; }
};

// CTS HeaderViewFullAdapter (implements ListAdapter): stores the last
// registered observer (Java field, null until registered) and returns one
// pre-created view from getView.
class HeaderViewFullAdapter : public Adapter {
private:
    DataSetObserver* mObserver = nullptr;  // Java `private DataSetObserver mObserver`
    mutable int* mItem = nullptr;          // Java lazy `new Object()`
    View* mView;

public:
    explicit HeaderViewFullAdapter(Context* context) { mView = new View(context); }
    ~HeaderViewFullAdapter() override {
        delete mObserver;
        delete mView;
        delete mItem;
    }

    DataSetObserver* getDataSetObserver() const { return mObserver; }
    bool areAllItemsEnabled() const override { return true; }
    bool isEnabled(int position) const override { return true; }
    void registerDataSetObserver(const DataSetObserver& observer) override {
        // EventSet copy semantics: the stored copy shares the caller's
        // identity, so later == comparisons behave like Java assertSame.
        delete mObserver;
        mObserver = new DataSetObserver(observer);
    }
    void unregisterDataSetObserver(const DataSetObserver& observer) override {
        if (mObserver != nullptr && *mObserver == observer) {
            delete mObserver;
            mObserver = nullptr;
        }
    }
    int getCount() const override { return 1; }
    void* getItem(int position) const override {
        if (mItem == nullptr) mItem = new int(0);
        return mItem;
    }
    long getItemId(int position) const override { return position; }
    bool hasStableIds() const override { return true; }
    View* getView(int position, View* convertView, ViewGroup* parent) override {
        return mView;
    }
    int getItemViewType(int position) const override { return 0; }
    int getViewTypeCount() const override { return 1; }
    bool isEmpty() const override { return false; }
};

// CTS `lv.new FixedViewInfo()` with Java field defaults (view/data null,
// isSelectable false — the C++ struct members are uninitialized, not zero).
FixedViewInfo* newFixedViewInfo() {
    auto* info = new FixedViewInfo();
    info->view = nullptr;
    info->data = nullptr;
    info->isSelectable = false;
    return info;
}

// CTS `new ArrayList<ListView.FixedViewInfo>(n)` (capacity hint only).
using InfoList = std::vector<FixedViewInfo*>;
InfoList newInfoList(size_t capacityHint) {
    InfoList list;
    list.reserve(capacityHint);
    return list;
}

// The CTS GetCount/GetItem bodies fill one header/footer pair with
// data-bearing records; wrappers each need their own (see file header).
InfoList newDataPair(int& obj1, int& obj2) {
    InfoList list = newInfoList(4);
    FixedViewInfo* info1 = newFixedViewInfo();
    info1->data = &obj1;
    FixedViewInfo* info2 = newFixedViewInfo();
    info2->data = &obj2;
    list.push_back(info1);
    list.push_back(info2);
    return list;
}

}  // namespace

class HeaderViewListAdapterCts : public testing::Test {
protected:
    Context* mContext = nullptr;
    HeaderViewFullAdapter* mFullAdapter = nullptr;
    HeaderViewEmptyAdapter* mEmptyAdapter = nullptr;

    void SetUp() override {
        mContext = &App::getInstance();
        mFullAdapter = new HeaderViewFullAdapter(mContext);
        mEmptyAdapter = new HeaderViewEmptyAdapter();
    }
    void TearDown() override {
        delete mFullAdapter;
        delete mEmptyAdapter;
    }
};

TEST_F(HeaderViewListAdapterCts, Constructor) {
    InfoList header = newInfoList(0);
    InfoList footer = newInfoList(5);
    { HeaderViewListAdapter a(header, footer, nullptr); }
    { HeaderViewListAdapter a(header, footer, mEmptyAdapter); }
}

TEST_F(HeaderViewListAdapterCts, GetHeadersCount) {
    {
        HeaderViewListAdapter headerViewListAdapter(newInfoList(0), newInfoList(0),
                nullptr);
        EXPECT_EQ(0, headerViewListAdapter.getHeadersCount());
    }

    ListView lv(mContext);  // CTS inner-class anchor
    InfoList header = newInfoList(4);
    header.push_back(newFixedViewInfo());
    HeaderViewListAdapter headerViewListAdapter(header, newInfoList(0), nullptr);
    EXPECT_EQ(1, headerViewListAdapter.getHeadersCount());
}

TEST_F(HeaderViewListAdapterCts, GetFootersCount) {
    {
        HeaderViewListAdapter headerViewListAdapter(newInfoList(0), newInfoList(0),
                nullptr);
        EXPECT_EQ(0, headerViewListAdapter.getFootersCount());
    }

    ListView lv(mContext);  // CTS inner-class anchor
    InfoList footer = newInfoList(4);
    footer.push_back(newFixedViewInfo());
    HeaderViewListAdapter headerViewListAdapter(newInfoList(0), footer, nullptr);
    EXPECT_EQ(1, headerViewListAdapter.getFootersCount());
}

TEST_F(HeaderViewListAdapterCts, IsEmpty) {
    {
        HeaderViewListAdapter headerViewListAdapter(newInfoList(0), newInfoList(0),
                nullptr);
        EXPECT_TRUE(headerViewListAdapter.isEmpty());
    }
    {
        HeaderViewListAdapter headerViewListAdapter(newInfoList(0), newInfoList(0),
                mEmptyAdapter);
        EXPECT_TRUE(headerViewListAdapter.isEmpty());
    }
    {
        HeaderViewListAdapter headerViewListAdapter(newInfoList(0), newInfoList(0),
                mFullAdapter);
        EXPECT_FALSE(headerViewListAdapter.isEmpty());
    }
}

TEST_F(HeaderViewListAdapterCts, RemoveHeader) {
    ListView lv(mContext);  // CTS inner-class anchor
    InfoList header = newInfoList(4);
    ListView lv1(mContext);
    ListView lv2(mContext);
    FixedViewInfo* info1 = newFixedViewInfo();
    info1->view = &lv1;
    FixedViewInfo* info2 = newFixedViewInfo();
    info2->view = &lv2;
    header.push_back(info1);
    header.push_back(info2);
    HeaderViewListAdapter headerViewListAdapter(header, newInfoList(0), nullptr);
    EXPECT_EQ(2, headerViewListAdapter.getHeadersCount());
    {
        ListView unrelated(mContext);
        EXPECT_FALSE(headerViewListAdapter.removeHeader(&unrelated));
    }
    EXPECT_TRUE(headerViewListAdapter.removeHeader(&lv1));
    EXPECT_EQ(1, headerViewListAdapter.getHeadersCount());
    delete info1;  // removed from the adapter: ours to free now

    headerViewListAdapter.removeHeader(nullptr);
    // info2 is still held (and freed) by the adapter.
}

TEST_F(HeaderViewListAdapterCts, RemoveFooter) {
    ListView lv(mContext);  // CTS inner-class anchor
    InfoList footer = newInfoList(4);
    ListView lv1(mContext);
    ListView lv2(mContext);
    FixedViewInfo* info1 = newFixedViewInfo();
    info1->view = &lv1;
    FixedViewInfo* info2 = newFixedViewInfo();
    info2->view = &lv2;
    footer.push_back(info1);
    footer.push_back(info2);
    HeaderViewListAdapter headerViewListAdapter(newInfoList(0), footer, nullptr);
    EXPECT_EQ(2, headerViewListAdapter.getFootersCount());
    {
        ListView unrelated(mContext);
        EXPECT_FALSE(headerViewListAdapter.removeFooter(&unrelated));
    }
    EXPECT_TRUE(headerViewListAdapter.removeFooter(&lv1));
    EXPECT_EQ(1, headerViewListAdapter.getFootersCount());
    delete info1;  // removed from the adapter: ours to free now

    headerViewListAdapter.removeFooter(nullptr);
}

TEST_F(HeaderViewListAdapterCts, GetCount) {
    {
        HeaderViewListAdapter headerViewListAdapter(newInfoList(0), newInfoList(0),
                nullptr);
        EXPECT_EQ(0, headerViewListAdapter.getCount());
    }

    ListView lv(mContext);  // CTS inner-class anchor
    int data1obj, data2obj, data3obj, data4obj;

    {   // CTS reuses one header/footer pair for both wrappers; each port
        // wrapper frees its records, so build a fresh pair per wrapper.
        InfoList header = newDataPair(data1obj, data2obj);
        InfoList footer = newDataPair(data3obj, data4obj);
        HeaderViewListAdapter headerViewListAdapter(header, footer, mEmptyAdapter);
        // 4 is header's count + footer's count + emptyAdapter's count
        EXPECT_EQ(4, headerViewListAdapter.getCount());
    }
    {
        InfoList header = newDataPair(data1obj, data2obj);
        InfoList footer = newDataPair(data3obj, data4obj);
        HeaderViewListAdapter headerViewListAdapter(header, footer, mFullAdapter);
        // 5 is header's count + footer's count + fullAdapter's count
        EXPECT_EQ(5, headerViewListAdapter.getCount());
    }
}

TEST_F(HeaderViewListAdapterCts, AreAllItemsEnabled) {
    {
        HeaderViewListAdapter headerViewListAdapter(newInfoList(0), newInfoList(0),
                nullptr);
        EXPECT_TRUE(headerViewListAdapter.areAllItemsEnabled());
    }
    {
        HeaderViewListAdapter headerViewListAdapter(newInfoList(0), newInfoList(0),
                mFullAdapter);
        EXPECT_TRUE(headerViewListAdapter.areAllItemsEnabled());
    }
    {
        HeaderViewListAdapter headerViewListAdapter(newInfoList(0), newInfoList(0),
                mEmptyAdapter);
        EXPECT_FALSE(headerViewListAdapter.areAllItemsEnabled());
    }
}

TEST_F(HeaderViewListAdapterCts, IsEnabled) {
    {
        HeaderViewListAdapter headerViewListAdapter(newInfoList(0), newInfoList(0),
                mFullAdapter);
        EXPECT_TRUE(headerViewListAdapter.isEnabled(0));
    }

    ListView lv(mContext);  // CTS inner-class anchor
    {
        InfoList header = newInfoList(4);
        header.push_back(newFixedViewInfo());
        HeaderViewListAdapter headerViewListAdapter(header, newInfoList(0),
                mFullAdapter);
        EXPECT_FALSE(headerViewListAdapter.isEnabled(0));
        EXPECT_TRUE(headerViewListAdapter.isEnabled(1));
    }

    {
        InfoList header = newInfoList(4);
        InfoList footer = newInfoList(4);
        header.push_back(newFixedViewInfo());
        footer.push_back(newFixedViewInfo());
        footer.push_back(newFixedViewInfo());
        HeaderViewListAdapter headerViewListAdapter(header, footer, mFullAdapter);
        EXPECT_FALSE(headerViewListAdapter.isEnabled(0));
        EXPECT_TRUE(headerViewListAdapter.isEnabled(1));
        EXPECT_FALSE(headerViewListAdapter.isEnabled(2));
        EXPECT_FALSE(headerViewListAdapter.isEnabled(3));
    }

    {
        InfoList footer = newInfoList(4);
        footer.push_back(newFixedViewInfo());
        footer.push_back(newFixedViewInfo());
        HeaderViewListAdapter headerViewListAdapter(newInfoList(0), footer,
                mFullAdapter);
        EXPECT_TRUE(headerViewListAdapter.isEnabled(0));
        EXPECT_FALSE(headerViewListAdapter.isEnabled(1));
        EXPECT_FALSE(headerViewListAdapter.isEnabled(2));
    }
}

TEST_F(HeaderViewListAdapterCts, GetItem) {
    ListView lv(mContext);  // CTS inner-class anchor
    int data1obj, data2obj;
    void* data1 = &data1obj;
    void* data2 = &data2obj;
    int data3obj, data4obj;
    void* data3 = &data3obj;
    void* data4 = &data4obj;

    InfoList header = newInfoList(4);
    {
        FixedViewInfo* info1 = newFixedViewInfo();
        info1->data = data1;
        FixedViewInfo* info2 = newFixedViewInfo();
        info2->data = data2;
        header.push_back(info1);
        header.push_back(info2);
    }
    InfoList footer = newInfoList(4);
    {
        FixedViewInfo* info3 = newFixedViewInfo();
        info3->data = data3;
        FixedViewInfo* info4 = newFixedViewInfo();
        info4->data = data4;
        footer.push_back(info3);
        footer.push_back(info4);
    }

    HeaderViewListAdapter headerViewListAdapter(header, footer, mFullAdapter);
    EXPECT_EQ(data1, headerViewListAdapter.getItem(0));
    EXPECT_EQ(data2, headerViewListAdapter.getItem(1));
    EXPECT_EQ(mFullAdapter->getItem(0), headerViewListAdapter.getItem(2));
    EXPECT_EQ(data3, headerViewListAdapter.getItem(3));
    EXPECT_EQ(data4, headerViewListAdapter.getItem(4));
}

TEST_F(HeaderViewListAdapterCts, GetItemId) {
    ListView lv(mContext);  // CTS inner-class anchor
    InfoList header = newInfoList(4);
    ListView lv1(mContext);
    ListView lv2(mContext);
    FixedViewInfo* info1 = newFixedViewInfo();
    info1->view = &lv1;
    FixedViewInfo* info2 = newFixedViewInfo();
    info2->view = &lv2;
    header.push_back(info1);
    header.push_back(info2);

    HeaderViewListAdapter headerViewListAdapter(header, newInfoList(0), mFullAdapter);
    EXPECT_EQ(-1, headerViewListAdapter.getItemId(0));
    EXPECT_EQ(mFullAdapter->getItemId(0), headerViewListAdapter.getItemId(2));
}

TEST_F(HeaderViewListAdapterCts, HasStableIds) {
    {
        HeaderViewListAdapter headerViewListAdapter(newInfoList(0), newInfoList(0),
                nullptr);
        EXPECT_FALSE(headerViewListAdapter.hasStableIds());
    }
    {
        HeaderViewListAdapter headerViewListAdapter(newInfoList(0), newInfoList(0),
                mFullAdapter);
        EXPECT_TRUE(headerViewListAdapter.hasStableIds());
    }
}

TEST_F(HeaderViewListAdapterCts, GetView) {
    ListView lv(mContext);  // CTS inner-class anchor
    ListView lv1(mContext);
    ListView lv2(mContext);

    // No adapter, just header
    {
        InfoList header = newInfoList(4);
        FixedViewInfo* info1 = newFixedViewInfo();
        info1->view = &lv1;
        FixedViewInfo* info2 = newFixedViewInfo();
        info2->view = &lv2;
        header.push_back(info1);
        header.push_back(info2);
        HeaderViewListAdapter headerViewListAdapter(header, newInfoList(0), nullptr);
        EXPECT_EQ(static_cast<View*>(&lv1), headerViewListAdapter.getView(0, nullptr, nullptr));
        EXPECT_EQ(static_cast<View*>(&lv2), headerViewListAdapter.getView(1, nullptr, nullptr));
    }

    // Adapter only
    View* expected = mFullAdapter->getView(0, nullptr, nullptr);
    {
        HeaderViewListAdapter headerViewListAdapter(newInfoList(0), newInfoList(0),
                mFullAdapter);
        EXPECT_EQ(expected, headerViewListAdapter.getView(0, nullptr, nullptr));
    }

    // Header and adapter
    {
        InfoList header = newInfoList(4);  // fresh pair: the first wrapper freed its records
        FixedViewInfo* info1 = newFixedViewInfo();
        info1->view = &lv1;
        FixedViewInfo* info2 = newFixedViewInfo();
        info2->view = &lv2;
        header.push_back(info1);
        header.push_back(info2);
        HeaderViewListAdapter headerViewListAdapter(header, newInfoList(0), mFullAdapter);
        EXPECT_EQ(static_cast<View*>(&lv1), headerViewListAdapter.getView(0, nullptr, nullptr));
        EXPECT_EQ(static_cast<View*>(&lv2), headerViewListAdapter.getView(1, nullptr, nullptr));
        EXPECT_EQ(expected, headerViewListAdapter.getView(2, nullptr, nullptr));
    }
}

TEST_F(HeaderViewListAdapterCts, GetItemViewType) {
    {
        HeaderViewListAdapter headerViewListAdapter(newInfoList(0), newInfoList(0),
                nullptr);
        EXPECT_EQ(AdapterView::ITEM_VIEW_TYPE_HEADER_OR_FOOTER,
                headerViewListAdapter.getItemViewType(0));
    }
    {
        HeaderViewListAdapter headerViewListAdapter(newInfoList(0), newInfoList(0),
                mFullAdapter);
        EXPECT_EQ(AdapterView::ITEM_VIEW_TYPE_HEADER_OR_FOOTER,
                headerViewListAdapter.getItemViewType(-1));
        EXPECT_EQ(0, headerViewListAdapter.getItemViewType(0));
        EXPECT_EQ(AdapterView::ITEM_VIEW_TYPE_HEADER_OR_FOOTER,
                headerViewListAdapter.getItemViewType(2));
    }
}

TEST_F(HeaderViewListAdapterCts, GetViewTypeCount) {
    {
        HeaderViewListAdapter headerViewListAdapter(newInfoList(0), newInfoList(0),
                nullptr);
        EXPECT_EQ(1, headerViewListAdapter.getViewTypeCount());
    }
    {
        HeaderViewListAdapter headerViewListAdapter(newInfoList(0), newInfoList(0),
                mFullAdapter);
        EXPECT_EQ(mFullAdapter->getViewTypeCount(), headerViewListAdapter.getViewTypeCount());
    }
}

TEST_F(HeaderViewListAdapterCts, RegisterDataSetObserver) {
    HeaderViewListAdapter headerViewListAdapter(newInfoList(0), newInfoList(0),
            mFullAdapter);
    DataSetObserver mockDataSetObserver;  // mock(DataSetObserver.class)
    headerViewListAdapter.registerDataSetObserver(mockDataSetObserver);
    // assertSame: the wrapper forwarded OUR observer to the wrapped adapter
    // (EventSet copy shares the identity).
    ASSERT_NE(nullptr, mFullAdapter->getDataSetObserver());
    EXPECT_TRUE(mockDataSetObserver == *mFullAdapter->getDataSetObserver());
}

TEST_F(HeaderViewListAdapterCts, UnregisterDataSetObserver) {
    HeaderViewListAdapter headerViewListAdapter(newInfoList(0), newInfoList(0),
            mFullAdapter);
    DataSetObserver mockDataSetObserver;  // mock(DataSetObserver.class)
    headerViewListAdapter.registerDataSetObserver(mockDataSetObserver);

    // unregister(null): a fresh value observer is the port's "null" — a
    // distinct identity, so the FullAdapter's equality guard no-ops.
    headerViewListAdapter.unregisterDataSetObserver(DataSetObserver());
    ASSERT_NE(nullptr, mFullAdapter->getDataSetObserver());
    EXPECT_TRUE(mockDataSetObserver == *mFullAdapter->getDataSetObserver());
    headerViewListAdapter.unregisterDataSetObserver(mockDataSetObserver);
    EXPECT_EQ(nullptr, mFullAdapter->getDataSetObserver());  // assertNull
}

TEST_F(HeaderViewListAdapterCts, GetFilter) {
    // Ported per android-36 HeaderViewListAdapter.java:264 (the pass-through
    // arm; filled into the port 2026-10-15, daytime gap-fill: ctor now takes
    // `adapter instanceof Filterable` via dynamic_cast).
    HeaderViewListAdapter headerViewListAdapter(
            newInfoList(0), newInfoList(0), nullptr);
    EXPECT_EQ(nullptr, headerViewListAdapter.getFilter());  // assertNull

    HeaderViewListAdapter fullAdapterList(newInfoList(0), newInfoList(0), mFullAdapter);
    EXPECT_EQ(nullptr, fullAdapterList.getFilter());  // not Filterable

    HeaderViewListAdapter emptyAdapterList(newInfoList(0), newInfoList(0), mEmptyAdapter);
    // assertSame maps to pointer identity through the pass-through.
    EXPECT_EQ(mEmptyAdapter->getFilter(), emptyAdapterList.getFilter());
}

TEST_F(HeaderViewListAdapterCts, GetWrappedAdapter) {
    {
        HeaderViewListAdapter headerViewListAdapter(newInfoList(0), newInfoList(0),
                nullptr);
        EXPECT_EQ(nullptr, headerViewListAdapter.getWrappedAdapter());
    }
    {
        HeaderViewListAdapter headerViewListAdapter(newInfoList(0), newInfoList(0),
                mFullAdapter);
        EXPECT_EQ(static_cast<Adapter*>(mFullAdapter),
                headerViewListAdapter.getWrappedAdapter());
    }
}
