// Port of AOSP CTS BaseAdapterTest
// (cts/tests/tests/widget/src/android/widget/cts/BaseAdapterTest.java).
//
// CDROID seam: BaseAdapter is a typedef of cdroid::Adapter (adapter.h:85) —
// the AOSP BaseAdapter concrete-default surface (hasStableIds/getDropDownView/
// getItemViewType/...) lives on Adapter itself, so MockBaseAdapter derives
// from BaseAdapter exactly like the CTS inner class.
//
// DataSetObserver is value-semantic here (an EventSet of std::function
// callbacks, adapter.h:35) — the Mockito mock(DataSetObserver.class) maps to
// a counting observer: verify(obs, times(n)).onChanged() == EXPECT_EQ(n, changed).
#include <gtest/gtest.h>
#include <cdroid.h>

using namespace cdroid;

namespace {

// CTS MockBaseAdapter (BaseAdapterTest.java:144): only getCount is driven.
class MockBaseAdapter : public BaseAdapter {
private:
    int mCount = 0;

public:
    void setCount(int count) { mCount = count; }
    int getCount() const override { return mCount; }
    void* getItem(int position) const override { return nullptr; }
    long getItemId(int position) const override { return 0; }
    View* getView(int position, View* convertView, ViewGroup* parent) override {
        return nullptr;
    }
};

// Mockito mock(DataSetObserver.class): counts onChanged()/onInvalidated().
// reset(mock) == zeroing the counters.
struct CountingDataSetObserver {
    int changed = 0;
    int invalidated = 0;
    DataSetObserver observer() {
        DataSetObserver o;
        o.onChanged = [this] { changed++; };
        o.onInvalidated = [this] { invalidated++; };
        return o;
    }
    void reset() {
        changed = 0;
        invalidated = 0;
    }
};

}  // namespace

TEST(BaseAdapterCts, HasStableIds) {
    MockBaseAdapter baseAdapter;
    EXPECT_FALSE(baseAdapter.hasStableIds());
}

TEST(BaseAdapterCts, DataSetObserver) {
    MockBaseAdapter baseAdapter;
    CountingDataSetObserver mock;

    EXPECT_EQ(0, mock.changed);  // verifyNoMoreInteractions
    baseAdapter.notifyDataSetChanged();
    EXPECT_EQ(0, mock.changed);  // verifyNoMoreInteractions (not registered yet)

    DataSetObserver observer = mock.observer();
    baseAdapter.registerDataSetObserver(observer);
    baseAdapter.notifyDataSetChanged();
    EXPECT_EQ(1, mock.changed);  // verify(times(1)).onChanged()

    mock.reset();
    EXPECT_EQ(0, mock.changed);  // verifyNoMoreInteractions after reset
    baseAdapter.unregisterDataSetObserver(observer);
    baseAdapter.notifyDataSetChanged();
    EXPECT_EQ(0, mock.changed);  // verifyNoMoreInteractions (unregistered)
    EXPECT_EQ(0, mock.invalidated);
}

TEST(BaseAdapterCts, NotifyDataSetInvalidated) {
    MockBaseAdapter baseAdapter;
    CountingDataSetObserver mock;

    EXPECT_EQ(0, mock.invalidated);  // verifyNoMoreInteractions
    baseAdapter.notifyDataSetInvalidated();
    EXPECT_EQ(0, mock.invalidated);

    DataSetObserver observer = mock.observer();
    baseAdapter.registerDataSetObserver(observer);
    baseAdapter.notifyDataSetInvalidated();
    EXPECT_EQ(1, mock.invalidated);  // verify(times(1)).onInvalidated()
    EXPECT_EQ(0, mock.changed);
}

TEST(BaseAdapterCts, AreAllItemsEnabled) {
    MockBaseAdapter baseAdapter;
    EXPECT_TRUE(baseAdapter.areAllItemsEnabled());
}

TEST(BaseAdapterCts, IsEnabled) {
    MockBaseAdapter baseAdapter;
    EXPECT_TRUE(baseAdapter.isEnabled(0));
}

TEST(BaseAdapterCts, GetDropDownView) {
    MockBaseAdapter baseAdapter;
    // AOSP BaseAdapter.getDropDownView returns convertView (null here).
    EXPECT_EQ(nullptr, baseAdapter.getDropDownView(0, nullptr, nullptr));
}

TEST(BaseAdapterCts, GetItemViewType) {
    MockBaseAdapter baseAdapter;
    EXPECT_EQ(0, baseAdapter.getItemViewType(0));
}

TEST(BaseAdapterCts, GetViewTypeCount) {
    MockBaseAdapter baseAdapter;
    EXPECT_EQ(1, baseAdapter.getViewTypeCount());
}

TEST(BaseAdapterCts, IsEmpty) {
    MockBaseAdapter baseAdapter;

    baseAdapter.setCount(0);
    EXPECT_TRUE(baseAdapter.isEmpty());

    baseAdapter.setCount(1);
    EXPECT_FALSE(baseAdapter.isEmpty());
}

TEST(BaseAdapterCts, GetAutofillOptions) {
    // Ported per BaseAdapter.java:91/98 (filled into the port 2026-10-15,
    // daytime gap-fill). assertNull(default) maps to the empty vector.
    MockBaseAdapter baseAdapter;
    EXPECT_TRUE(baseAdapter.getAutofillOptions().empty());

    baseAdapter.setAutofillOptions({"single"});
    std::vector<std::string> single = baseAdapter.getAutofillOptions();
    EXPECT_EQ(1u, single.size());
    EXPECT_EQ("single", single[0]);

    baseAdapter.setAutofillOptions({"mult1", "mult2"});
    std::vector<std::string> multiple = baseAdapter.getAutofillOptions();
    EXPECT_EQ(2u, multiple.size());
    EXPECT_EQ("mult1", multiple[0]);
    EXPECT_EQ("mult2", multiple[1]);
}
