// Port of AOSP CTS ListViewTest
// (cts/tests/tests/widget/src/android/widget/cts/ListViewTest.java, android-12).
// Headless idiom: a code-built ListView on the shared GUIEnvironment stage;
// explicit measure/layout + pumpFor stands in for runOnMainAndDrawSync.
//
// Not ported: constructor-null-context trio (pointer UB, not NPE),
// save/restore-instance-state pair (instrumentation lifecycle), scroll-stretch
// and detach-visual families (need pixel/scroll choreography), filter-text
// cases (covered by the ACTV suite).
#include <gtest/gtest.h>
#include <cdroid.h>
#include <guienvironment.h>
#include "R.h"

using namespace cdroid;

namespace {

const std::vector<std::string> COUNTRY_LIST = {
        "Argentina", "Armenia", "Aruba", "Australia", "Belarus", "Belgium",
        "Belize", "Benin", "Botswana", "Brazil", "Cameroon", "China",
        "Colombia", "Costa Rica", "Cyprus", "Denmark"};

class CountryAdapter : public BaseAdapter {
public:
    int getCount() const override { return (int)COUNTRY_LIST.size(); }
    void* getItem(int position) const override {
        return (void*)&COUNTRY_LIST[position];
    }
    long getItemId(int position) const override { return position; }
    bool hasStableIds() const override { return true; }
    View* getView(int position, View* convertView, ViewGroup* parent) override {
        TextView* tv = dynamic_cast<TextView*>(convertView);
        if (!tv) {
            tv = new TextView(parent->getContext());
            tv->setMinHeight(40);
        }
        tv->setText(COUNTRY_LIST[position]);
        return tv;
    }
};

// CTS MockAdapter<String>: a mutable backing list (items can be removed
// between notifications — the count-collapse legs depend on it).
class MockAdapter : public BaseAdapter {
    std::vector<std::string> mItems;
public:
    void setItems(const std::vector<std::string>& items) { mItems = items; }
    int getCount() const override { return (int)mItems.size(); }
    void* getItem(int position) const override {
        return position < (int)mItems.size() ? (void*)&mItems[position] : nullptr;
    }
    long getItemId(int position) const override { return position; }
    View* getView(int position, View* convertView, ViewGroup* parent) override {
        TextView* tv = dynamic_cast<TextView*>(convertView);
        if (!tv) tv = new TextView(parent->getContext());
        tv->setText(mItems[position]);
        return tv;
    }
};

class ListViewCts : public testing::Test {
protected:
    ListView* mListView = nullptr;
    CountryAdapter* mAdapter = nullptr;

    void SetUp() override {
        mListView = new ListView(&App::getInstance());
        mListView->setMinimumHeight(400);
        GUIEnvironment::content()->addView(mListView);
        pumpFor(150);
    }

    void TearDown() override {
        GUIEnvironment::content()->removeView(mListView);
        delete mListView;
        delete mAdapter;
        mListView = nullptr;
        mAdapter = nullptr;
        pumpFor(50);
    }

    void setAdapter() {
        mAdapter = new CountryAdapter();
        mListView->setAdapter(mAdapter);
        pumpFor(150);
    }
};

TEST_F(ListViewCts, Constructor) {
    // AOSP testConstructor: sane post-ctor defaults.
    ASSERT_NE(nullptr, mListView->getDivider());
    ASSERT_TRUE(mListView->areHeaderDividersEnabled());
    ASSERT_TRUE(mListView->areFooterDividersEnabled());
    ASSERT_FALSE(mListView->isStackFromBottom());
    ASSERT_EQ(AbsListView::TRANSCRIPT_MODE_DISABLED, mListView->getTranscriptMode());
}

TEST_F(ListViewCts, GetMaxScrollAmount) {
    setAdapter();
    ASSERT_GT(mListView->getMaxScrollAmount(), 0);

    // Zero-height: no vertical room, max scroll collapses to 0.
    mListView->getLayoutParams()->height = 0;
    mListView->requestLayout();
    pumpFor(150);
    ASSERT_EQ(0, mListView->getHeight());
    ASSERT_EQ(0, mListView->getMaxScrollAmount());
}

TEST_F(ListViewCts, AccessDividerHeight) {
    // Red-green for the runtime setDividerHeight relayout (AOSP 36:3682).
    setAdapter();
    Drawable* d = mListView->getDivider();
    ASSERT_NE(nullptr, d);
    pumpFor(100);
    Rect r = d->getBounds();
    ASSERT_GT(r.bottom() - r.top, 0);   // divider laid out with intrinsic height

    mListView->setDividerHeight(20);
    pumpFor(150);
    ASSERT_EQ(20, mListView->getDividerHeight());
    r = d->getBounds();
    ASSERT_EQ(20, r.bottom() - r.top);

    mListView->setDividerHeight(10);
    pumpFor(150);
    ASSERT_EQ(10, mListView->getDividerHeight());
    r = d->getBounds();
    ASSERT_EQ(10, r.bottom() - r.top);
}

TEST_F(ListViewCts, AccessDivider) {
    setAdapter();
    Drawable* defaultDrawable = mListView->getDivider();
    ASSERT_NE(nullptr, defaultDrawable);

    // AOSP swaps in R.drawable.scenery; a ColorDrawable is the seam-free
    // equivalent (a plain intrinsic-height-less replacement).
    Drawable* d = new ColorDrawable(0xFF00FF00);
    mListView->setDivider(d);
    pumpFor(100);
    ASSERT_EQ(d, mListView->getDivider());
}

TEST_F(ListViewCts, AccessAdapter) {
    setAdapter();
    ASSERT_EQ(mAdapter, mListView->getAdapter());
    ASSERT_EQ((int)COUNTRY_LIST.size(), mListView->getCount());

    CountryAdapter* second = new CountryAdapter();
    mListView->setAdapter(second);
    pumpFor(150);
    ASSERT_EQ(second, mListView->getAdapter());
    delete mAdapter;
    mAdapter = second;   // TearDown frees whichever is installed
}

TEST_F(ListViewCts, SetSelection) {
    setAdapter();
    mListView->setSelection(1);
    pumpFor(150);
    ASSERT_EQ(1, mListView->getSelectedItemPosition());
    ASSERT_EQ(mAdapter->getItemId(1), mListView->getSelectedItemId());

    mListView->setSelectionFromTop(5, 0);
    pumpFor(150);
    ASSERT_EQ(5, mListView->getSelectedItemPosition());

    mListView->setSelectionAfterHeaderView();
    pumpFor(150);
    ASSERT_EQ(0, mListView->getSelectedItemPosition());
}

TEST_F(ListViewCts, PerformItemClick) {
    setAdapter();
    mListView->setChoiceMode(ListView::CHOICE_MODE_SINGLE);
    mListView->setSelection(2);
    pumpFor(100);

    TextView* row = dynamic_cast<TextView*>(mAdapter->getView(2, nullptr, mListView));
    ASSERT_NE(nullptr, row);
    ASSERT_EQ(COUNTRY_LIST[2], std::string(row->getText()));
    const long itemId = mAdapter->getItemId(2);
    ASSERT_EQ(2, itemId);

    int clicks = 0;
    AdapterView::OnItemClickListener listener =
            [&clicks](AdapterView& parent, View& view, int position, long id) {
                clicks++;
            };
    mListView->setOnItemClickListener(listener);
    ASSERT_EQ(0, clicks);

    mListView->performItemClick(*row, 2, itemId);
    ASSERT_EQ(1, clicks);

    mListView->performItemClick(*row, 2, itemId);
    ASSERT_EQ(2, clicks);
    delete row;
}

TEST_F(ListViewCts, AccessItemsCanFocus) {
    mListView->setItemsCanFocus(true);
    ASSERT_TRUE(mListView->getItemsCanFocus());
    mListView->setItemsCanFocus(false);
    ASSERT_FALSE(mListView->getItemsCanFocus());
}

TEST_F(ListViewCts, AccessHeaderView) {
    setAdapter();
    TextView* header = new TextView(&App::getInstance());
    header->setText("header");
    mListView->addHeaderView(header, nullptr, false);
    pumpFor(150);
    ASSERT_TRUE(mListView->getHeaderViewsCount() > 0);
    ASSERT_EQ((int)COUNTRY_LIST.size() + mListView->getHeaderViewsCount(),
              mListView->getCount());
    mListView->removeHeaderView(header);
    pumpFor(150);
    delete header;
}

TEST_F(ListViewCts, AccessFooterView) {
    setAdapter();
    TextView* footer = new TextView(&App::getInstance());
    footer->setText("footer");
    mListView->addFooterView(footer, nullptr, false);
    pumpFor(150);
    ASSERT_TRUE(mListView->getFooterViewsCount() > 0);
    mListView->removeFooterView(footer);
    pumpFor(150);
    delete footer;
}

TEST_F(ListViewCts, HeaderFooterType) {
    // AOSP testHeaderFooterType: position 0 reports HEADER_OR_FOOTER through
    // the wrapping adapter once a header is installed.
    setAdapter();
    TextView* header = new TextView(&App::getInstance());
    mListView->addHeaderView(header, nullptr, false);
    pumpFor(150);
    ASSERT_EQ(AdapterView::ITEM_VIEW_TYPE_HEADER_OR_FOOTER,
              mListView->getAdapter()->getItemViewType(0));
    mListView->removeHeaderView(header);
    pumpFor(50);
    delete header;
}

TEST_F(ListViewCts, NoSelectableItems) {
    // AOSP: a header (unselectable) remains after the only selectable item is
    // removed from the SAME adapter; the re-layout must be clean.
    View* header = new View(&App::getInstance());
    mListView->addHeaderView(header, nullptr, false);

    MockAdapter adapter;
    adapter.setItems({"hello"});
    mListView->setAdapter(&adapter);
    pumpFor(100);
    mListView->setSelection(1);
    pumpFor(50);

    const int spec = MeasureSpec::makeMeasureSpec(100, MeasureSpec::EXACTLY);
    adapter.notifyDataSetChanged();
    mListView->measure(spec, spec);
    mListView->layout(0, 0, 100, 100);

    adapter.setItems({});   // items.remove(0)
    adapter.notifyDataSetChanged();
    mListView->measure(spec, spec);
    mListView->layout(0, 0, 100, 100);
    // No assertion beyond survival, as upstream. The header stays attached —
    // TearDown's delete of mListView owns the tree — and the stack adapter
    // must be severed BEFORE it dies (AOSP leans on GC here).
    mListView->setAdapter(nullptr);
}

TEST_F(ListViewCts, SetPadding) {
    setAdapter();
    mListView->setPadding(10, 20, 30, 40);
    pumpFor(150);
    ASSERT_EQ(10, mListView->getPaddingLeft());
    ASSERT_EQ(20, mListView->getPaddingTop());
    ASSERT_EQ(30, mListView->getPaddingRight());
    ASSERT_EQ(40, mListView->getPaddingBottom());
}

}  // namespace
