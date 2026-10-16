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
#include <view/motionevent.h>
#include <view/viewconfiguration.h>
#include <core/systemclock.h>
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

// --- AbsListView_ScrollTest (scroll-math suite) --------------------------------
//
// Port of AOSP CTS AbsListView_ScrollTest
// (cts/tests/tests/widget/src/android/widget/cts/AbsListView_ScrollTest.java,
//  android-16.0.0_r4 tree). The ListViewFixedCtsActivity fixture (a 300dp
// list of divider-less 40dp fixed rows) is reproduced as a code-built
// ListView with explicit 300px bounds, setDividerHeight(0) and
// TextView::setHeight(40) rows (the listitemfixed_layout contract); the
// scroll-math helpers read the realized row height back, exactly like the
// CTS reads R.dimen.listrow_height.
//
// Instrumentation mapping: runOnUiThread -> the synchronous call itself;
// CountDownLatch.await -> pumpUntil on the listener's flag; CtsTouchUtils
// gesture/pointer injection -> the same event sequences dispatched through
// ListView::dispatchTouchEvent with view-local coordinates (numberpicker_cts
// precedent). One C++-specific note: the CTS clears its scroll listener from
// INSIDE the idle callback (Java-safe); assigning to mOnScrollListener from
// inside its own running std::function would destroy the active closure, so
// every wait helper clears the listener AFTER the pump instead.

// CTS AbsListView_ScrollTest COUNTRY_LIST — the full 61 entries (scroll math
// needs the whole list; the 16-entry truncation above serves choice tests).
const std::vector<std::string> SCROLL_COUNTRY_LIST = {
        "Argentina", "Armenia", "Aruba", "Australia", "Belarus", "Belgium",
        "Belize", "Benin", "Botswana", "Brazil", "Cameroon", "China",
        "Colombia", "Costa Rica", "Cyprus", "Denmark", "Djibouti", "Ethiopia",
        "Fiji", "Finland", "France", "Gabon", "Germany", "Ghana", "Haiti",
        "Honduras", "Iceland", "India", "Indonesia", "Ireland", "Italy",
        "Japan", "Kiribati", "Laos", "Lesotho", "Liberia", "Malaysia",
        "Mongolia", "Myanmar", "Nauru", "Norway", "Oman", "Pakistan",
        "Philippines", "Portugal", "Romania", "Russia", "Rwanda", "Singapore",
        "Slovakia", "Slovenia", "Somalia", "Swaziland", "Togo", "Tuvalu",
        "Uganda", "Ukraine", "United States", "Vanuatu", "Venezuela",
        "Zimbabwe"};

// CTS listrow_height = 40dp; listviewfixed_layout has divider=@null.
constexpr int SCROLL_LIST_HEIGHT_PX = 300;
constexpr int SCROLL_ROW_HEIGHT_PX = 40;

// CTS ArrayAdapter over listitemfixed_layout: one fixed-height TextView per
// entry, identity ids (hasStableIds by index).
class FixedRowAdapter : public BaseAdapter {
public:
    int getCount() const override { return (int) SCROLL_COUNTRY_LIST.size(); }
    void* getItem(int position) const override {
        return (void*) &SCROLL_COUNTRY_LIST[position];
    }
    long getItemId(int position) const override { return position; }
    bool hasStableIds() const override { return true; }
    View* getView(int position, View* convertView, ViewGroup* parent) override {
        TextView* tv = dynamic_cast<TextView*>(convertView);
        if (!tv) {
            tv = new TextView(parent->getContext());
            // TextView.setHeight: exact-height row (listitemfixed_layout).
            tv->setHeight(SCROLL_ROW_HEIGHT_PX);
        }
        tv->setText(SCROLL_COUNTRY_LIST[position]);
        return tv;
    }
};

class AbsListViewScrollCts : public testing::Test {
protected:
    // CTS ListScrollPosition.
    struct ListScrollPosition {
        int mFirstVisiblePosition;
        int mFirstViewVerticalOffset;
    };

    ListView* mListView = nullptr;
    FixedRowAdapter* mAdapter = nullptr;
    int mRowHeightPx = 0;

    void SetUp() override {
        mAdapter = new FixedRowAdapter();
        mListView = new ListView(&App::getInstance());
        // listviewfixed_layout: 300dp x 300dp, divider="@null"
        // dividerHeight="0px" — the row pitch must equal the row height for
        // the position math to hold.
        mListView->setDivider(nullptr);
        ViewGroup::LayoutParams* setupLp = new ViewGroup::LayoutParams(
                SCROLL_LIST_HEIGHT_PX, SCROLL_LIST_HEIGHT_PX);
        GUIEnvironment::content()->addView(mListView, 0, setupLp);
        delete setupLp;   // addView converted it (child holds its own copy)
        // CTS setUp: runOnMainAndDrawSync(setAdapter).
        mListView->setAdapter(mAdapter);
        pumpFor(200);
        ASSERT_NE(nullptr, mListView->getChildAt(0));
        // CTS reads R.dimen.listrow_height; the port reads the realized
        // first-row height (setHeight(40) makes the two agree).
        mRowHeightPx = mListView->getChildAt(0)->getHeight();
        ASSERT_EQ(SCROLL_ROW_HEIGHT_PX, mRowHeightPx);
    }

    void TearDown() override {
        GUIEnvironment::content()->removeView(mListView);
        delete mListView;
        delete mAdapter;
        mListView = nullptr;
        mAdapter = nullptr;
        pumpFor(50);
    }

    bool isItemVisible(int position) const {
        return (position >= mListView->getFirstVisiblePosition()) &&
               (position <= mListView->getLastVisiblePosition());
    }

    ListScrollPosition getCurrentScrollPosition() const {
        ListScrollPosition result;
        result.mFirstVisiblePosition = mListView->getFirstVisiblePosition();
        result.mFirstViewVerticalOffset = mListView->getChildAt(0)->getTop();
        return result;
    }

    // CTS ScrollIdleListListener + latch: arm the idle listener, run the
    // scroll request, pump until SCROLL_STATE_IDLE is reported.
    bool waitForScrollIdle(const std::function<void()>& scrollRequest, int timeoutMs) {
        bool idle = false;
        AbsListView::OnScrollListener listener;
        listener.onScrollStateChanged = [&idle](AbsListView&, int scrollState) {
            if (scrollState == AbsListView::OnScrollListener::SCROLL_STATE_IDLE) {
                idle = true;
            }
        };
        mListView->setOnScrollListener(listener);
        scrollRequest();
        pumpUntil([&idle]() { return idle; }, timeoutMs);
        mListView->setOnScrollListener(AbsListView::OnScrollListener());
        return idle;
    }

    // CTS ScrollPositionListListener + latch: pump until targetPosition is
    // in range AND fully visible (child top >= 0, child bottom <= height).
    bool waitUntilPositionFullyVisible(int targetPosition, int timeoutMs) {
        bool reached = false;
        AbsListView::OnScrollListener listener;
        listener.onScroll = [this, &reached, targetPosition](
                AbsListView&, int firstVisibleItem, int visibleItemCount, int) {
            // Is our target in current visible range?
            const int lastVisibleItem = firstVisibleItem + visibleItemCount - 1;
            const bool isInRange = (targetPosition >= firstVisibleItem) &&
                    (targetPosition <= lastVisibleItem);
            if (!isInRange) return;
            // Is our target also fully visible?
            const int visibleIndexOfTarget = targetPosition - firstVisibleItem;
            View* targetChild = mListView->getChildAt(visibleIndexOfTarget);
            const bool isTargetFullyVisible = (targetChild != nullptr) &&
                    (targetChild->getTop() >= 0) &&
                    (targetChild->getBottom() <= mListView->getHeight());
            if (isTargetFullyVisible) reached = true;
        };
        mListView->setOnScrollListener(listener);
        pumpUntil([&reached]() { return reached; }, timeoutMs);
        mListView->setOnScrollListener(AbsListView::OnScrollListener());
        return reached;
    }

    void verifyScrollToPosition(int positionToScrollTo) {
        const int firstVisiblePosition = mListView->getFirstVisiblePosition();
        const int lastVisiblePosition = mListView->getLastVisiblePosition();

        if ((positionToScrollTo >= firstVisiblePosition) &&
                (positionToScrollTo <= lastVisiblePosition)) {
            // If it's already on the screen, we won't have any real scrolling
            // taking place, so our tracking based on scroll state change will
            // time out. This is why we're returning here early.
            return;
        }

        const bool completed = waitForScrollIdle([this, positionToScrollTo]() {
            mListView->smoothScrollToPosition(positionToScrollTo);
        }, 2000);
        ASSERT_TRUE(completed) << "Timed out while waiting for the scroll to complete";

        // Verify that the position we've been asked to scroll to is visible
        ASSERT_TRUE(isItemVisible(positionToScrollTo)) << "Asked to scroll to "
                << positionToScrollTo << ", first visible is "
                << mListView->getFirstVisiblePosition() << ", last visible is "
                << mListView->getLastVisiblePosition();
    }

    void verifyScrollToPositionWithBound(int positionToScrollTo, int boundPosition,
            bool expectTargetPositionToBeVisibleAtEnd) {
        const int firstVisiblePosition = mListView->getFirstVisiblePosition();
        const int lastVisiblePosition = mListView->getLastVisiblePosition();

        if ((positionToScrollTo >= firstVisiblePosition) &&
                (positionToScrollTo <= lastVisiblePosition)) {
            // Already on the screen — no real scrolling, see above.
            return;
        }

        const bool completed = waitForScrollIdle([this, positionToScrollTo, boundPosition]() {
            mListView->smoothScrollToPosition(positionToScrollTo, boundPosition);
        }, 2000);
        ASSERT_TRUE(completed) << "Timed out while waiting for the scroll to complete";

        // Verify that the bound position is visible
        ASSERT_TRUE(isItemVisible(boundPosition)) << "Asked to scroll to "
                << positionToScrollTo << " with bound " << boundPosition
                << ", first visible is " << mListView->getFirstVisiblePosition()
                << ", last visible is " << mListView->getLastVisiblePosition();

        ASSERT_EQ(expectTargetPositionToBeVisibleAtEnd, isItemVisible(positionToScrollTo))
                << "Asked to scroll to " << positionToScrollTo << " with bound "
                << boundPosition << ", first visible is "
                << mListView->getFirstVisiblePosition() << ", last visible is "
                << mListView->getLastVisiblePosition();
    }

    void verifyScrollToPositionFromTop(int positionToScrollTo, int offset, int durationMs) {
        const int startTopPositionInListCoordinates =
                mListView->getFirstVisiblePosition() * mRowHeightPx -
                        mListView->getChildAt(0)->getTop();
        int targetTopPositionInListCoordinates = positionToScrollTo * mRowHeightPx - offset;
        // Need to clamp it to account for requests that would scroll the
        // content outside of the available bounds
        targetTopPositionInListCoordinates =
                std::max(0, targetTopPositionInListCoordinates);
        targetTopPositionInListCoordinates = std::min(
                (int) SCROLL_COUNTRY_LIST.size() * mRowHeightPx - mListView->getHeight(),
                targetTopPositionInListCoordinates);

        if (targetTopPositionInListCoordinates == startTopPositionInListCoordinates) {
            // Already at the target state — no real scrolling, see above.
            return;
        }

        // Since position-based scroll is emulated as a series of mini-flings,
        // scrolling might take considerable time.
        const int timeoutMs = durationMs > 0 ? 5000 + durationMs : 5000;
        const bool completed = waitForScrollIdle(
                [this, positionToScrollTo, offset, durationMs]() {
                    if (durationMs > 0) {
                        mListView->smoothScrollToPositionFromTop(
                                positionToScrollTo, offset, durationMs);
                    } else {
                        mListView->smoothScrollToPositionFromTop(
                                positionToScrollTo, offset);
                    }
                }, timeoutMs);
        ASSERT_TRUE(completed) << "Timed out while waiting for the scroll to complete";

        const int endTopPositionInListCoordinates =
                mListView->getFirstVisiblePosition() * mRowHeightPx -
                        mListView->getChildAt(0)->getTop();

        ASSERT_EQ(targetTopPositionInListCoordinates, endTopPositionInListCoordinates);
    }

    void verifyScrollBy(int y) {
        // Here we rely on knowing the fixed pixel height of each row
        const int startTopPositionInListCoordinates =
                mListView->getFirstVisiblePosition() * mRowHeightPx -
                        mListView->getChildAt(0)->getTop();

        // Since scrollListBy is a synchronous operation, we do not need to
        // wait until we can proceed to test the result
        mListView->scrollListBy(y);

        const int endTopPositionInListCoordinates =
                mListView->getFirstVisiblePosition() * mRowHeightPx -
                        mListView->getChildAt(0)->getTop();

        // As specified in the Javadocs of AbsListView.scrollListBy, the
        // actual scroll amount will be capped by the list height minus one
        // pixel
        const int listHeight = mListView->getHeight();
        const int expectedScrollAmount = (y > 0) ? std::min(y, listHeight - 1)
                : std::max(y, -(listHeight - 1));
        int expectedTopPositionInListCoordinates =
                startTopPositionInListCoordinates + expectedScrollAmount;
        // Need to clamp it to account for requests that would scroll the
        // content outside of the available bounds
        expectedTopPositionInListCoordinates =
                std::max(0, expectedTopPositionInListCoordinates);
        expectedTopPositionInListCoordinates = std::min(
                (int) SCROLL_COUNTRY_LIST.size() * mRowHeightPx - mListView->getHeight(),
                expectedTopPositionInListCoordinates);

        ASSERT_EQ(expectedTopPositionInListCoordinates, endTopPositionInListCoordinates);
    }

    // One injected pointer event (Instrumentation.sendPointerSync): dispatch
    // through the list itself, view-local coordinates.
    void dispatchTouch(int action, float x, float y, nsecs_t downTime, nsecs_t eventTime) {
        MotionEvent* event = MotionEvent::obtain(downTime, eventTime, action, x, y, 0);
        mListView->dispatchTouchEvent(*event);
        event->recycle();
    }

    // CTS CtsTouchUtils.emulateTapOnViewCenter: DOWN at the center, a
    // within-slop MOVE, and an UP with the DOWN's event time.
    void emulateTapOnViewCenter() {
        const int touchSlop = ViewConfiguration::get(mListView->getContext())
                .getScaledTouchSlop();
        const float x = mListView->getWidth() / 2.f;
        const float y = mListView->getHeight() / 2.f;
        const nsecs_t downTime = SystemClock::uptimeMillis();
        dispatchTouch(MotionEvent::ACTION_DOWN, x, y, downTime, downTime);
        dispatchTouch(MotionEvent::ACTION_MOVE, x + touchSlop / 2.f,
                y + touchSlop / 2.f, downTime, downTime);
        dispatchTouch(MotionEvent::ACTION_UP, x, y, downTime, downTime);
        // runOnMainAndDrawSync after the injection
        pumpFor(100);
    }

    // CTS CtsTouchUtils.emulateFlingGesture(view, isDownwards): a drag along
    // the horizontal center from 25%/75% of the height across half the view
    // height, paced at the mid-range fling velocity so the UP always flings.
    // onUpInjected (EventInjectionListener) maps to the optional hook.
    int emulateFlingGesture(bool isDownwardsFlingGesture,
            const std::function<void()>& onUpInjected = nullptr) {
        const ViewConfiguration& configuration =
                ViewConfiguration::get(mListView->getContext());
        const int flingVelocity = (configuration.getScaledMinimumFlingVelocity() +
                configuration.getScaledMaximumFlingVelocity()) / 2;
        const int viewHeight = mListView->getHeight();
        const float x = mListView->getWidth() / 2.f;
        const float startY = isDownwardsFlingGesture ? viewHeight / 4.f
                : 3.f * viewHeight / 4.f;
        const int amountY = isDownwardsFlingGesture ? viewHeight / 2 : -viewHeight / 2;

        // Compute fling gesture duration based on the distance (50% height of
        // the view) and fling velocity
        const int durationMs = (1000 * viewHeight) / (2 * flingVelocity);
        const int moveEventCount = std::max(2, durationMs / 16);

        const nsecs_t downTime = SystemClock::uptimeMillis();
        dispatchTouch(MotionEvent::ACTION_DOWN, x, startY, downTime, downTime);
        const int sleepTimeMs = durationMs / moveEventCount;
        for (int i = 0; i < moveEventCount; i++) {
            // The first MOVE is away from the DOWN point, the last lands on
            // the UP point (CtsTouchUtils.injectMoveEventsForDrag).
            const float moveY = startY +
                    (float) (amountY * (i + 1)) / moveEventCount;
            pumpFor(sleepTimeMs);  // SystemClock.sleep(remainingSleep)
            dispatchTouch(MotionEvent::ACTION_MOVE, x, moveY, downTime,
                    SystemClock::uptimeMillis());
        }
        dispatchTouch(MotionEvent::ACTION_UP, x, startY + amountY, downTime,
                SystemClock::uptimeMillis());
        if (onUpInjected) onUpInjected();
        return amountY;
    }

    // CTS verifyListScrollAndEmulateFlingGesture.
    void verifyListScrollAndEmulateFlingGesture(bool isDownwardsFlingGesture) {
        // Start a programmatic scroll to position 30. We register a scroll
        // listener on the list to notify us when position 15 becomes visible.
        mListView->smoothScrollToPosition(30);
        ASSERT_TRUE(waitUntilPositionFullyVisible(15, 5000))
                << "Timed out while waiting for the scroll to complete";

        // Verify that we're here in the middle of the programmatic scroll
        ASSERT_LT(mListView->getLastVisiblePosition(), 30);

        const int firstVisiblePositionBeforeFling = mListView->getFirstVisiblePosition();

        // At this point the programmatic scroll is still going. Now emulate a
        // fling gesture and verify that we're going to get to the IDLE state
        const bool completed = waitForScrollIdle([this, isDownwardsFlingGesture]() {
            emulateFlingGesture(isDownwardsFlingGesture);
        }, 5000);
        ASSERT_TRUE(completed) << "Timed out while waiting for the fling to complete";

        // Note that the actual position in the list at the end of the fling
        // depends on the processing of the injected sequence of motion events
        // that might differ at milli/micro second level from run to run
        if (isDownwardsFlingGesture) {
            // Verify that the fling gesture has been processed, getting us
            // closer to the beginning of the list.
            ASSERT_LT(mListView->getFirstVisiblePosition(),
                      firstVisiblePositionBeforeFling);
        } else {
            // Verify that the fling gesture has been processed, getting us
            // closer to the end of the list.
            ASSERT_GT(mListView->getFirstVisiblePosition(),
                      firstVisiblePositionBeforeFling);
        }
    }
};

TEST_F(AbsListViewScrollCts, SmoothScrollToPositionDownUpDown) {
    const int itemCount = (int) SCROLL_COUNTRY_LIST.size();

    // Scroll closer to the end of the list
    verifyScrollToPosition(itemCount - 10);
    // Scroll back towards the beginning of the list
    verifyScrollToPosition(5);
    // And then towards the end of the list again
    verifyScrollToPosition(itemCount - 1);
    // And back up to the middle of the list
    verifyScrollToPosition(itemCount / 2);
}

TEST_F(AbsListViewScrollCts, SmoothScrollToPositionEveryRow) {
    const int itemCount = (int) SCROLL_COUNTRY_LIST.size();

    for (int i = 0; i < itemCount; i++) {
        // Scroll one row down
        verifyScrollToPosition(i);
    }

    for (int i = itemCount - 1; i >= 0; i--) {
        // Scroll one row up
        verifyScrollToPosition(i);
    }
}

TEST_F(AbsListViewScrollCts, SmoothScrollToPositionWithBound) {
    // Our list is 300dp high and each row is 40dp high. Without being too
    // precise, the logic in this method relies on at least 8 and at most 10
    // items on the screen at any time.

    // Scroll to 20 with bound at 6. This should result in the scroll stopping
    // before it gets to 20 so that 6 is still visible
    verifyScrollToPositionWithBound(20, 6, false);

    // Scroll to 40 with bound at 35. This should result in the scroll getting
    // to 40 becoming visible with 35 visible as well
    verifyScrollToPositionWithBound(40, 35, true);

    // Scroll to 10 with bound at 25. This should result in the scroll
    // stopping before it gets to 10 so that 25 is still visible
    verifyScrollToPositionWithBound(10, 25, false);

    // Scroll to 5 with bound at 8. This should result in the scroll getting
    // to 5 becoming visible with 8 visible as well
    verifyScrollToPositionWithBound(5, 8, true);
}

TEST_F(AbsListViewScrollCts, SmoothScrollToPositionFromTop) {
    // Ask to scroll so that the top of position 5 is 10 pixels below the top
    // edge of the list
    verifyScrollToPositionFromTop(5, 10, -1);

    // Ask to scroll so that the top of position 10 is right at the top edge
    // of the list
    verifyScrollToPositionFromTop(10, 0, -1);

    // Ask to scroll so that the top of position 5 is 80 dps below the top
    // edge of the list (which means that since row height is 40 dps high, the
    // top item should be 3
    verifyScrollToPositionFromTop(5, 2 * mRowHeightPx, -1);

    // Ask to scroll so that the top of position 20 is 20 pixels above the top
    // edge of the list
    verifyScrollToPositionFromTop(20, 20, -1);

    // Ask to scroll so that the top of position 20 is right at the top edge
    // of the list
    verifyScrollToPositionFromTop(20, 0, -1);

    // Ask to scroll so that the top of position 20 is 20 pixels below the top
    // edge of the list
    verifyScrollToPositionFromTop(20, 20, -1);

    // Ask to scroll beyond the top of the content
    verifyScrollToPositionFromTop(0, -20, -1);
    verifyScrollToPositionFromTop(0, -60, -1);

    // Ask to scroll beyond the bottom of the content
    const int itemCount = (int) SCROLL_COUNTRY_LIST.size();
    verifyScrollToPositionFromTop(itemCount - 1, 0, -1);
    verifyScrollToPositionFromTop(itemCount - 1, mListView->getHeight(), -1);
}

TEST_F(AbsListViewScrollCts, SmoothScrollToPositionFromTopWithTime) {
    // The duration-bearing twin of the case above.
    verifyScrollToPositionFromTop(5, 10, 200);
    verifyScrollToPositionFromTop(10, 0, 1000);
    verifyScrollToPositionFromTop(5, 2 * mRowHeightPx, 500);
    verifyScrollToPositionFromTop(20, 20, 100);
    verifyScrollToPositionFromTop(20, 0, 700);
    verifyScrollToPositionFromTop(20, 20, 600);
    verifyScrollToPositionFromTop(0, -20, 2000);
    verifyScrollToPositionFromTop(0, -60, 300);
    const int itemCount = (int) SCROLL_COUNTRY_LIST.size();
    verifyScrollToPositionFromTop(itemCount - 1, 0, 600);
    verifyScrollToPositionFromTop(itemCount - 1, mListView->getHeight(), 200);
}

TEST_F(AbsListViewScrollCts, CanScrollList) {
    const int itemCount = (int) SCROLL_COUNTRY_LIST.size();

    ASSERT_EQ(0, mListView->getFirstVisiblePosition());

    // Verify that when we're at the top of the list, we can't scroll up but
    // we can scroll down.
    ASSERT_FALSE(mListView->canScrollList(-1));
    ASSERT_TRUE(mListView->canScrollList(1));

    // Scroll down to the very end of the list
    verifyScrollToPosition(itemCount - 1);
    ASSERT_EQ(itemCount - 1, mListView->getLastVisiblePosition());

    // Verify that when we're at the bottom of the list, we can't scroll down
    // but we can scroll up.
    ASSERT_FALSE(mListView->canScrollList(1));
    ASSERT_TRUE(mListView->canScrollList(-1));

    // Scroll up to the middle of the list
    const int itemInTheMiddle = itemCount / 2;
    verifyScrollToPosition(itemInTheMiddle);

    // Verify that when we're in the middle of the list, we can scroll both up
    // and down.
    ASSERT_TRUE(mListView->canScrollList(-1));
    ASSERT_TRUE(mListView->canScrollList(1));
}

TEST_F(AbsListViewScrollCts, ScrollListBy) {
    const int listHeight = mListView->getHeight();
    const int itemCount = (int) SCROLL_COUNTRY_LIST.size();

    // Scroll down by half row height
    verifyScrollBy(mRowHeightPx / 2);

    // Scroll up by full row height - verifying that we're going to stop at
    // the top of the first row
    verifyScrollBy(-mRowHeightPx);

    // Scroll down by slightly more than a screenful of rows - we expect it to
    // be capped by the list height minus one pixel.
    verifyScrollBy(listHeight + mRowHeightPx);

    // Scroll down by another half row
    verifyScrollBy(mRowHeightPx / 2);

    // Scroll up by full row height
    verifyScrollBy(-mRowHeightPx);

    // Now scroll all the way down (using position-based scrolling)
    verifyScrollToPosition(itemCount - 1);
    ASSERT_EQ(itemCount - 1, mListView->getLastVisiblePosition());

    // Scroll up by half row height
    verifyScrollBy(-mRowHeightPx / 2);

    // Scroll down by full row height - verifying that we're going to stop at
    // the bottom of the last row
    verifyScrollBy(mRowHeightPx);

    // Scroll up halfway into the list - we expect it to be capped by the list
    // height minus one pixel.
    verifyScrollBy(-itemCount * mRowHeightPx / 2);
}

TEST_F(AbsListViewScrollCts, ListScrollAndTap) {
    // Start a programmatic scroll to position 30. We register a scroll
    // listener on the list to notify us when position 15 becomes visible.
    mListView->smoothScrollToPosition(30);
    ASSERT_TRUE(waitUntilPositionFullyVisible(15, 5000))
            << "Timed out while waiting for the scroll to complete";

    // Verify that we're here in the middle of the programmatic scroll
    ASSERT_LT(mListView->getLastVisiblePosition(), 30);

    // Emulate tap in the middle of the list - this should stop our
    // programmatic scroll. Note that due to asynchronous nature of the moving
    // pieces, we might still get one more scroll frame as the injected motion
    // events that constitute an emulated tap are being processed by our list
    // view.
    emulateTapOnViewCenter();

    // Sleep for a second (SystemClock.sleep(1000); the pump also drains the
    // one-more-frame case above)
    pumpFor(1000);

    // and verify that we're still haven't scrolled down to position 30
    ASSERT_LT(mListView->getLastVisiblePosition(), 30);
}

TEST_F(AbsListViewScrollCts, ListScrollAndEmulateDownwardsFlingGesture) {
    verifyListScrollAndEmulateFlingGesture(true);
}

TEST_F(AbsListViewScrollCts, ListScrollAndEmulateUpwardsFlingGesture) {
    verifyListScrollAndEmulateFlingGesture(false);
}

TEST_F(AbsListViewScrollCts, ListFlingWithZeroVelocity) {
    mListView->setVelocityScale(0.0f);

    // flingLatch(2): one count from EventInjectionListener.onUpInjected, one
    // from the idle listener.
    bool upInjected = false;
    ListScrollPosition scrollPositionAfterUpEvent{};
    const bool completed = waitForScrollIdle([this, &upInjected,
                                               &scrollPositionAfterUpEvent]() {
        emulateFlingGesture(false, [&upInjected, &scrollPositionAfterUpEvent, this]() {
            scrollPositionAfterUpEvent = getCurrentScrollPosition();
            upInjected = true;
        });
    }, 5000);
    // Pump out any tail frame before reading the at-rest position.
    pumpFor(200);
    ASSERT_TRUE(upInjected) << "UP event was never injected";
    ASSERT_TRUE(completed) << "Timed out while waiting for the fling to complete";

    // Since our velocity scale is 0, we expect that the emulated fling
    // gesture didn't result in any fling, but just a simple scroll that
    // stopped at the ACTION_UP event.
    const ListScrollPosition scrollPositionAtRest = getCurrentScrollPosition();

    ASSERT_EQ(scrollPositionAfterUpEvent.mFirstVisiblePosition,
              scrollPositionAtRest.mFirstVisiblePosition) << "First visible position";
    ASSERT_EQ(scrollPositionAfterUpEvent.mFirstViewVerticalOffset,
              scrollPositionAtRest.mFirstViewVerticalOffset) << "First view offset";
}

// CTS @Suppress — disabled upstream due to flakiness: "CtsTouchUtils cannot
// guarantee the amount of scroll since it is using sleeps and it is
// unreliable on cloud devices." The port mirrors the suppression (the
// setFriction / LargeContentAdapter surface it needs — 100K fixed rows via
// the adapter above, setFriction on the scroller — does exist).
TEST_F(AbsListViewScrollCts, Friction) {
    GTEST_SKIP() << "upstream @Suppress (AbsListView_ScrollTest.java:680): "
                    "flaky by design — CtsTouchUtils sleep-based fling cannot "
                    "guarantee scroll amounts";
}

}  // namespace
