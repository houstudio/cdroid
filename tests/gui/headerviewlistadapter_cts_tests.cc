// Port of AOSP CTS HeaderViewListAdapterTest
// (cts/tests/tests/widget/src/android/widget/cts/HeaderViewListAdapterTest.java, android-12).
// Pure adapter logic — no view attachment (FixedViewInfo records are plain
// structs; the CTS constructs them off a ListView the same way).
#include <gtest/gtest.h>
#include <cdroid.h>
#include <widget/headerviewlistadapter.h>
#include <widget/listview.h>
#include <widget/internal_R.h>

using namespace cdroid;

typedef HeaderViewListAdapter HeaderAndView;

namespace {

// CTS FullAdapter: every item enabled, stable ids.
class FullAdapter : public BaseAdapter {
public:
    int getCount() const override { return 3; }
    void* getItem(int position) const override { return (void*)(intptr_t)(position + 1); }
    long getItemId(int position) const override { return 10 + position; }
    bool hasStableIds() const override { return true; }
    View* getView(int position, View* convertView, ViewGroup* parent) override {
        TextView* tv = dynamic_cast<TextView*>(convertView);
        if (!tv) tv = new TextView(parent->getContext());
        tv->setText("item " + std::to_string(position));
        return tv;
    }
};

// CTS EmptyAdapter: areAllItemsEnabled false (a disabled item).
class OneDisabledAdapter : public FullAdapter {
public:
    bool areAllItemsEnabled() const override { return false; }
    bool isEnabled(int position) const override { return position != 1; }
};

class DisabledAdapter : public BaseAdapter {
public:
    int getCount() const override { return 2; }
    void* getItem(int position) const override { return nullptr; }
    long getItemId(int position) const override { return position; }
    bool areAllItemsEnabled() const override { return false; }
    bool isEnabled(int) const override { return false; }
    View* getView(int, View*, ViewGroup* parent) override {
        return new TextView(parent->getContext());
    }
};

FixedViewInfo* newInfo(ListView* lv, View* view, void* data, bool selectable) {
    auto* info = new FixedViewInfo();
    info->view = view;
    info->data = data;
    info->isSelectable = selectable;
    return info;
}

class HeaderViewListAdapterCts : public testing::Test {
protected:
    FullAdapter mFullAdapter;
    DisabledAdapter mDisabledAdapter;
    ListView* mHost = nullptr;

    void SetUp() override { mHost = new ListView(&App::getInstance()); }
    void TearDown() override { delete mHost; }
};

TEST_F(HeaderViewListAdapterCts, Constructor) {
    std::vector<FixedViewInfo*> header, footer;
    HeaderViewListAdapter a(header, footer, nullptr);
    HeaderViewListAdapter b(header, footer, &mFullAdapter);
}

TEST_F(HeaderViewListAdapterCts, GetHeadersCount) {
    HeaderViewListAdapter emptyAdapter(std::vector<FixedViewInfo*>(),
            std::vector<FixedViewInfo*>(), nullptr);
    ASSERT_EQ(0, emptyAdapter.getHeadersCount());

    std::vector<FixedViewInfo*> header;
    header.push_back(newInfo(mHost, mHost, nullptr, false));
    HeaderViewListAdapter one(header, std::vector<FixedViewInfo*>(), nullptr);
    ASSERT_EQ(1, one.getHeadersCount());
}

TEST_F(HeaderViewListAdapterCts, GetFootersCount) {
    HeaderViewListAdapter emptyAdapter(std::vector<FixedViewInfo*>(),
            std::vector<FixedViewInfo*>(), nullptr);
    ASSERT_EQ(0, emptyAdapter.getFootersCount());

    std::vector<FixedViewInfo*> footer;
    footer.push_back(newInfo(mHost, mHost, nullptr, false));
    HeaderViewListAdapter one(std::vector<FixedViewInfo*>(), footer, nullptr);
    ASSERT_EQ(1, one.getFootersCount());
}

TEST_F(HeaderViewListAdapterCts, IsEmpty) {
    HeaderViewListAdapter nullAdapter(std::vector<FixedViewInfo*>(),
            std::vector<FixedViewInfo*>(), nullptr);
    ASSERT_TRUE(nullAdapter.isEmpty());

    HeaderViewListAdapter withEmpty(std::vector<FixedViewInfo*>(),
            std::vector<FixedViewInfo*>(), &mDisabledAdapter);   // 2 items
    // AOSP: adapter with items (even all-disabled) -> not empty.
    ASSERT_FALSE(withEmpty.isEmpty());
}

TEST_F(HeaderViewListAdapterCts, RemoveHeader) {
    ListView* lv1 = new ListView(&App::getInstance());
    ListView* lv2 = new ListView(&App::getInstance());
    std::vector<FixedViewInfo*> header;
    header.push_back(newInfo(mHost, lv1, nullptr, false));
    header.push_back(newInfo(mHost, lv2, nullptr, false));
    HeaderViewListAdapter adapter(header, std::vector<FixedViewInfo*>(), nullptr);
    ASSERT_EQ(2, adapter.getHeadersCount());

    // Removing an unrelated view returns false.
    ListView* other = new ListView(&App::getInstance());
    ASSERT_FALSE(adapter.removeHeader(other));
    ASSERT_TRUE(adapter.removeHeader(lv1));
    ASSERT_EQ(1, adapter.getHeadersCount());

    // Null removal: no fault, no change.
    adapter.removeHeader(nullptr);
    ASSERT_EQ(1, adapter.getHeadersCount());
    delete lv2;
    delete other;
}

TEST_F(HeaderViewListAdapterCts, RemoveFooter) {
    ListView* lv1 = new ListView(&App::getInstance());
    std::vector<FixedViewInfo*> footer;
    footer.push_back(newInfo(mHost, lv1, nullptr, false));
    HeaderViewListAdapter adapter(std::vector<FixedViewInfo*>(), footer, nullptr);
    ASSERT_EQ(1, adapter.getFootersCount());
    ASSERT_TRUE(adapter.removeFooter(lv1));
    ASSERT_EQ(0, adapter.getFootersCount());
}

TEST_F(HeaderViewListAdapterCts, GetCount) {
    std::vector<FixedViewInfo*> header, footer;
    header.push_back(newInfo(mHost, mHost, nullptr, false));
    header.push_back(newInfo(mHost, mHost, nullptr, false));
    footer.push_back(newInfo(mHost, mHost, nullptr, false));
    footer.push_back(newInfo(mHost, mHost, nullptr, false));

    HeaderViewListAdapter adapter(header, footer, &mFullAdapter);
    // 2 headers + 3 adapter items + 2 footers.
    ASSERT_EQ(7, adapter.getCount());

    HeaderViewListAdapter nullAdapter(std::vector<FixedViewInfo*>(),
            std::vector<FixedViewInfo*>(), nullptr);
    ASSERT_EQ(0, nullAdapter.getCount());
}

TEST_F(HeaderViewListAdapterCts, AreAllItemsEnabled) {
    HeaderViewListAdapter nullAdapter(std::vector<FixedViewInfo*>(),
            std::vector<FixedViewInfo*>(), nullptr);
    ASSERT_TRUE(nullAdapter.areAllItemsEnabled());

    HeaderViewListAdapter full(std::vector<FixedViewInfo*>(),
            std::vector<FixedViewInfo*>(), &mFullAdapter);
    ASSERT_TRUE(full.areAllItemsEnabled());

    // AOSP: a wrapper around an adapter with a disabled item reports false.
    OneDisabledAdapter oneDisabled;
    HeaderViewListAdapter partial(std::vector<FixedViewInfo*>(),
            std::vector<FixedViewInfo*>(), &oneDisabled);
    ASSERT_FALSE(partial.areAllItemsEnabled());
}

TEST_F(HeaderViewListAdapterCts, IsEnabled) {
    // Adapter positions are enabled.
    HeaderAndView bare(std::vector<FixedViewInfo*>(),
            std::vector<FixedViewInfo*>(), &mFullAdapter);
    ASSERT_TRUE(bare.isEnabled(0));

    // Header/footer positions follow isSelectable. Each adapter OWNS its
    // info list (the dtor frees them) — never share FixedViewInfo pointers.
    {
        std::vector<FixedViewInfo*> header;
        header.push_back(newInfo(mHost, mHost, nullptr, false));
        HeaderAndView one(header, std::vector<FixedViewInfo*>(), &mFullAdapter);
        ASSERT_FALSE(one.isEnabled(0));   // disabled header
        ASSERT_TRUE(one.isEnabled(1));    // adapter item
    }
    {
        std::vector<FixedViewInfo*> header, footer;
        header.push_back(newInfo(mHost, mHost, nullptr, false));
        footer.push_back(newInfo(mHost, mHost, nullptr, false));
        footer.push_back(newInfo(mHost, mHost, nullptr, false));
        HeaderAndView all(header, footer, &mFullAdapter);
        ASSERT_FALSE(all.isEnabled(0));   // header
        ASSERT_TRUE(all.isEnabled(1));    // item
        ASSERT_FALSE(all.isEnabled(4));   // footer
        ASSERT_FALSE(all.isEnabled(5));   // footer
    }
}

TEST_F(HeaderViewListAdapterCts, GetItemId) {
    std::vector<FixedViewInfo*> header;
    header.push_back(newInfo(mHost, mHost, nullptr, false));
    header.push_back(newInfo(mHost, mHost, nullptr, false));
    HeaderAndView adapter(header, std::vector<FixedViewInfo*>(), &mFullAdapter);
    // Fixed positions report -1; adapter positions pass through.
    ASSERT_EQ(-1, adapter.getItemId(0));
    ASSERT_EQ(mFullAdapter.getItemId(0), adapter.getItemId(2));
}

TEST_F(HeaderViewListAdapterCts, HasStableIds) {
    HeaderAndView nullAdapter(std::vector<FixedViewInfo*>(),
            std::vector<FixedViewInfo*>(), nullptr);
    ASSERT_FALSE(nullAdapter.hasStableIds());

    HeaderAndView full(std::vector<FixedViewInfo*>(),
            std::vector<FixedViewInfo*>(), &mFullAdapter);
    ASSERT_TRUE(full.hasStableIds());
}

TEST_F(HeaderViewListAdapterCts, GetItemViewTypeAndCount) {
    // Fixed views report ITEM_VIEW_TYPE_HEADER_OR_FOOTER; the wrapper's type
    // count is the adapter's.
    std::vector<FixedViewInfo*> header;
    header.push_back(newInfo(mHost, mHost, nullptr, false));
    HeaderAndView adapter(header, std::vector<FixedViewInfo*>(), &mFullAdapter);
    ASSERT_EQ(AdapterView::ITEM_VIEW_TYPE_HEADER_OR_FOOTER, adapter.getItemViewType(0));
    ASSERT_EQ(mFullAdapter.getViewTypeCount(), adapter.getViewTypeCount());
}

TEST_F(HeaderViewListAdapterCts, GetWrappedAdapter) {
    HeaderAndView adapter(std::vector<FixedViewInfo*>(),
            std::vector<FixedViewInfo*>(), &mFullAdapter);
    ASSERT_EQ(&mFullAdapter, adapter.getWrappedAdapter());
}

TEST_F(HeaderViewListAdapterCts, GetView) {
    std::vector<FixedViewInfo*> header, footer;
    TextView* headerView = new TextView(&App::getInstance());
    header.push_back(newInfo(mHost, headerView, nullptr, false));
    HeaderAndView adapter(header, footer, &mFullAdapter);

    // Position 0 returns the header view itself (AOSP).
    ASSERT_EQ(headerView, adapter.getView(0, nullptr, mHost));

    // Adapter positions delegate.
    View* v = adapter.getView(1, nullptr, mHost);
    ASSERT_NE(nullptr, v);
}

}  // namespace
