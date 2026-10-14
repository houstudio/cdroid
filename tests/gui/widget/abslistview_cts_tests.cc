// Port of AOSP CTS AbsListViewTest (+ AbsListView_LayoutParamsTest subset)
// (cts/tests/tests/widget/src/android/widget/cts/AbsListViewTest.java, android-12).
// Headless idiom: a code-built ListView on the shared GUIEnvironment stage;
// explicit measure/layout + pumpFor stands in for runOnMainAndDrawSync.
//
// Not ported: testCheckedItemsUnderMultipleModalChoiceMode (ActionMode
// callback machinery), the instrumentation lifecycle cases
// (testSaveAndRestoreInstanceState*), fling/velocity-injection scenarios.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <guienvironment.h>
#include "R.h"

using namespace cdroid;

namespace {

// CTS COUNTRY_LIST (truncated to a screenful — choice semantics do not
// depend on the full 50-entry list; pointToPosition only needs stable rows).
const std::vector<std::string> COUNTRY_LIST = {
        "Argentina", "Armenia", "Aruba", "Australia", "Belarus", "Belgium",
        "Belize", "Benin", "Botswana", "Brazil", "Cameroon", "China",
        "Colombia", "Costa Rica", "Cyprus", "Denmark"};

// CTS PositionArrayAdapter over simple_list_item_1: one CheckedTextView-grade
// row per item; positions are identity ids (hasStableIds semantics by index).
class CountryAdapter : public BaseAdapter {
public:
    int getCount() const override { return (int)COUNTRY_LIST.size(); }
    void* getItem(int position) const override {
        return (void*)&COUNTRY_LIST[position];
    }
    long getItemId(int position) const override { return position; }
    // AOSP ArrayAdapter.hasStableIds() == true — getCheckedItemIds keys on it.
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

class AbsListViewCts : public testing::Test {
protected:
    ListView* mListView = nullptr;
    CountryAdapter* mAdapter = nullptr;

    void SetUp() override {
        mListView = new ListView(&App::getInstance());
        mListView->setMinimumHeight(400);
        GUIEnvironment::content()->addView(mListView);
        // CTS setUp: the activity's list is laid out full-screen before each
        // case; give the stage one traversal so child rows exist.
        pumpFor(150);
    }

    void TearDown() override {
        // Remove and delete synchronously: the stage is shared across cases.
        GUIEnvironment::content()->removeView(mListView);
        delete mListView;
        delete mAdapter;
        mListView = nullptr;
        mAdapter = nullptr;
        pumpFor(50);
    }

    // CTS setAdapter(): COUNTRY_LIST adapter, one draw sync.
    void setAdapter() {
        mAdapter = new CountryAdapter();
        mListView->setAdapter(mAdapter);
        pumpFor(150);
    }

    // CTS verifyCheckedState: ids, count, single-choice position, and that
    // every position present in getCheckedItemPositions carries true.
    void verifyCheckedState(const std::vector<long>& expected) {
        std::vector<long> ids;
        mListView->getCheckedItemIds(ids);
        ASSERT_EQ(expected.size(), ids.size());
        for (size_t i = 0; i < expected.size(); i++) {
            ASSERT_EQ(expected[i], ids[i]);
        }
        ASSERT_EQ((int)expected.size(), mListView->getCheckedItemCount());

        const int expectedPosition =
                (mListView->getChoiceMode() == AbsListView::CHOICE_MODE_SINGLE)
                        && (expected.size() == 1)
                ? (int)expected[0] : AbsListView::INVALID_POSITION;
        ASSERT_EQ(expectedPosition, mListView->getCheckedItemPosition());

        SparseBooleanArray positions;
        mListView->getCheckedItemPositions(positions);
        for (size_t i = 0; i < positions.size(); i++) {
            ASSERT_TRUE(positions.valueAt(i)) << "position " << positions.keyAt(i);
        }
    }
};

// --- setItemChecked layout discipline (AbsListViewTest) ----------------------

TEST_F(AbsListViewCts, SetItemCheckedMultipleModeSameValue) {
    // Same-value setItemChecked in multiple mode must not requestLayout.
    setAdapter();
    mListView->setChoiceMode(ListView::CHOICE_MODE_MULTIPLE);
    mListView->setItemChecked(0, false);
    pumpFor(100);
    ASSERT_FALSE(mListView->isLayoutRequested());
    mListView->setItemChecked(0, false);
    pumpFor(100);
    ASSERT_FALSE(mListView->isLayoutRequested());
}

TEST_F(AbsListViewCts, SetItemCheckedSingleModeSameValue) {
    setAdapter();
    mListView->setChoiceMode(ListView::CHOICE_MODE_SINGLE);
    mListView->setItemChecked(0, false);
    pumpFor(100);
    ASSERT_FALSE(mListView->isLayoutRequested());
    mListView->setItemChecked(0, false);
    pumpFor(100);
    ASSERT_FALSE(mListView->isLayoutRequested());
}

TEST_F(AbsListViewCts, SetItemCheckedMultipleModeDifferentValue) {
    // A value CHANGE must requestLayout.
    setAdapter();
    mListView->setChoiceMode(ListView::CHOICE_MODE_MULTIPLE);
    mListView->setItemChecked(0, false);
    pumpFor(100);
    ASSERT_FALSE(mListView->isLayoutRequested());
    mListView->setItemChecked(0, true);
    ASSERT_TRUE(mListView->isLayoutRequested());
}

TEST_F(AbsListViewCts, SetItemCheckedSingleModeDifferentValue) {
    setAdapter();
    mListView->setChoiceMode(ListView::CHOICE_MODE_SINGLE);
    mListView->setItemChecked(0, false);
    pumpFor(100);
    ASSERT_FALSE(mListView->isLayoutRequested());
    mListView->setItemChecked(0, true);
    ASSERT_TRUE(mListView->isLayoutRequested());
}

// --- checked items under each choice mode (AbsListViewTest) ------------------

TEST_F(AbsListViewCts, CheckedItemsUnderNoneChoiceMode) {
    setAdapter();
    mListView->setChoiceMode(AbsListView::CHOICE_MODE_NONE);
    verifyCheckedState({});
    mListView->setItemChecked(2, true);  pumpFor(50);
    verifyCheckedState({});
    mListView->setItemChecked(4, true);  pumpFor(50);
    verifyCheckedState({});
    mListView->setItemChecked(2, false); pumpFor(50);
    verifyCheckedState({});
    mListView->setItemChecked(4, false); pumpFor(50);
    verifyCheckedState({});
}

TEST_F(AbsListViewCts, CheckedItemsUnderSingleChoiceMode) {
    setAdapter();
    mListView->setChoiceMode(AbsListView::CHOICE_MODE_SINGLE);
    verifyCheckedState({});
    mListView->setItemChecked(2, true);  pumpFor(50);
    verifyCheckedState({2});
    mListView->setItemChecked(4, true);  pumpFor(50);
    verifyCheckedState({4});
    mListView->setItemChecked(2, false); pumpFor(50);
    verifyCheckedState({4});
    mListView->setItemChecked(4, false); pumpFor(50);
    verifyCheckedState({});
}

TEST_F(AbsListViewCts, CheckedItemsUnderMultipleChoiceMode) {
    setAdapter();
    mListView->setChoiceMode(AbsListView::CHOICE_MODE_MULTIPLE);
    verifyCheckedState({});
    mListView->setItemChecked(2, true);  pumpFor(50);
    verifyCheckedState({2});
    mListView->setItemChecked(4, true);  pumpFor(50);
    verifyCheckedState({2, 4});
    mListView->setItemChecked(2, false); pumpFor(50);
    verifyCheckedState({4});
    mListView->setItemChecked(4, false); pumpFor(50);
    verifyCheckedState({});
}

// --- accessors (AbsListViewTest) ----------------------------------------------

TEST_F(AbsListViewCts, AccessStackFromBottom) {
    setAdapter();
    mListView->setStackFromBottom(false);
    pumpFor(100);
    ASSERT_FALSE(mListView->isStackFromBottom());
    ASSERT_EQ(0, mListView->getSelectedItemPosition());

    mListView->setStackFromBottom(true);
    pumpFor(150);
    ASSERT_TRUE(mListView->isStackFromBottom());
    // Stack-from-bottom selects the LAST item.
    ASSERT_EQ((int)COUNTRY_LIST.size() - 1, mListView->getSelectedItemPosition());
}

TEST_F(AbsListViewCts, AccessListPadding) {
    setAdapter();
    ASSERT_EQ(0, mListView->getListPaddingLeft());
    ASSERT_EQ(0, mListView->getListPaddingTop());
    ASSERT_EQ(0, mListView->getListPaddingRight());
    ASSERT_EQ(0, mListView->getListPaddingBottom());

    mListView->setPadding(0, 0, 40, 60);
    pumpFor(100);
    ASSERT_EQ(0,  mListView->getListPaddingLeft());
    ASSERT_EQ(0,  mListView->getListPaddingTop());
    ASSERT_EQ(40, mListView->getListPaddingRight());
    ASSERT_EQ(60, mListView->getListPaddingBottom());
}

TEST_F(AbsListViewCts, AccessSmoothScrollbarEnabled) {
    mListView->setSmoothScrollbarEnabled(false);
    ASSERT_FALSE(mListView->isSmoothScrollbarEnabled());
    mListView->setSmoothScrollbarEnabled(true);
    ASSERT_TRUE(mListView->isSmoothScrollbarEnabled());
}

TEST_F(AbsListViewCts, AccessScrollingCacheEnabled) {
    mListView->setScrollingCacheEnabled(false);
    ASSERT_FALSE(mListView->isScrollingCacheEnabled());
    mListView->setScrollingCacheEnabled(true);
    ASSERT_TRUE(mListView->isScrollingCacheEnabled());
}

TEST_F(AbsListViewCts, AccessCacheColorHint) {
    mListView->setCacheColorHint(Color::RED);
    ASSERT_EQ(Color::RED, mListView->getCacheColorHint());
    ASSERT_EQ(Color::RED, mListView->getSolidColor());
    mListView->setCacheColorHint(Color::LTGRAY);
    ASSERT_EQ(Color::LTGRAY, mListView->getCacheColorHint());
    ASSERT_EQ(Color::LTGRAY, mListView->getSolidColor());
    mListView->setCacheColorHint(Color::GRAY);
    ASSERT_EQ(Color::GRAY, mListView->getCacheColorHint());
    ASSERT_EQ(Color::GRAY, mListView->getSolidColor());
}

TEST_F(AbsListViewCts, AccessTranscriptMode) {
    mListView->setTranscriptMode(AbsListView::TRANSCRIPT_MODE_ALWAYS_SCROLL);
    ASSERT_EQ(AbsListView::TRANSCRIPT_MODE_ALWAYS_SCROLL, mListView->getTranscriptMode());
    mListView->setTranscriptMode(AbsListView::TRANSCRIPT_MODE_DISABLED);
    ASSERT_EQ(AbsListView::TRANSCRIPT_MODE_DISABLED, mListView->getTranscriptMode());
    mListView->setTranscriptMode(AbsListView::TRANSCRIPT_MODE_NORMAL);
    ASSERT_EQ(AbsListView::TRANSCRIPT_MODE_NORMAL, mListView->getTranscriptMode());
}

// --- position mapping (AbsListViewTest.testPointToPosition) ------------------

TEST_F(AbsListViewCts, PointToPosition) {
    ASSERT_EQ(AbsListView::INVALID_POSITION, mListView->pointToPosition(-1, -1));
    ASSERT_EQ(AbsListView::INVALID_ROW_ID, mListView->pointToRowId(-1, -1));

    setAdapter();
    View* row = mListView->getChildAt(0);
    ASSERT_NE(nullptr, row);
    const int rowHeight = row->getHeight();
    const int middleOfSecondRow = rowHeight + rowHeight / 2;

    const int position1 = mListView->pointToPosition(0, 0);
    const int position2 = mListView->pointToPosition(50, middleOfSecondRow);

    ASSERT_EQ(mAdapter->getItemId(position1), mListView->pointToRowId(0, 0));
    ASSERT_EQ(mAdapter->getItemId(position2), mListView->pointToRowId(50, middleOfSecondRow));
    ASSERT_GT(position2, position1);
}

// --- AbsListView_LayoutParamsTest.testConstructors (XML-attr ctor variant is
// an AttributeSet seam — the three code constructors port 1:1). ---------------

TEST(AbsListViewLayoutParamsCts, Constructors) {
    const int TEST_WIDTH = 25;
    const int TEST_HEIGHT2 = 30;

    AbsListView::LayoutParams p1(ViewGroup::LayoutParams::MATCH_PARENT,
            ViewGroup::LayoutParams::MATCH_PARENT);
    ASSERT_EQ(ViewGroup::LayoutParams::MATCH_PARENT, p1.width);
    ASSERT_EQ(ViewGroup::LayoutParams::MATCH_PARENT, p1.height);

    AbsListView::LayoutParams p2(ViewGroup::LayoutParams::MATCH_PARENT,
            ViewGroup::LayoutParams::MATCH_PARENT, 0);
    ASSERT_EQ(ViewGroup::LayoutParams::MATCH_PARENT, p2.width);
    ASSERT_EQ(ViewGroup::LayoutParams::MATCH_PARENT, p2.height);

    AbsListView::LayoutParams tmp(TEST_WIDTH, TEST_HEIGHT2);
    AbsListView::LayoutParams p3(tmp);
    ASSERT_EQ(TEST_WIDTH, p3.width);
    ASSERT_EQ(TEST_HEIGHT2, p3.height);
}

}  // namespace
