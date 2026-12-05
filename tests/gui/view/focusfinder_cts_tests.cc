// Port of AOSP CTS FocusFinderTest (android-16 r4 tree):
//   tests/tests/view/src/android/view/cts/FocusFinderTest.java
// This is the activity-based CTS cluster (clusters, user-specified chains,
// duplicate ids, basic focus order) — distinct from the legacy framework
// coretests port in tests/gui/keynav/focusfinder_tests.cc (pure algorithm
// cases), which stays untouched.
//
// Fixture translation: FocusFinderCtsActivity + focus_finder_layout.xml
// (RelativeLayout > TableLayout #layout, two TableRows of two 60dp-wide
// TestButtons) rebuilt in code as a detached, manually measured/laid-out
// TableLayout — FocusFinder search is pure tree geometry, no window or
// frame pumping is involved. AOSP TestButton (a Button) is focusable and
// clickable by the button style default; the port's Button resolves
// FOCUSABLE_AUTO + not-clickable -> NOT focusable, so the fixture restores
// the AOSP default explicitly on every button.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <view/focusfinder.h>
#include <view/view.h>
#include <view/viewgroup.h>
#include <widget/button.h>
#include <widget/tablelayout.h>
#include <widget/tablerow.h>
#include <widget/framelayout.h>
#include <widget/linearlayout.h>
#include <core/rect.h>
#include <view/gravity.h>

using namespace cdroid;

namespace {
// focus_finder_sublayout.xml ids, shared (duplicated) across the three items.
constexpr int ITEM_BUTTON_ID = 0x00070001; // R.id.itembutton
constexpr int ITEM_BOX_ID    = 0x00070002; // R.id.itembox

// focus_finder_layout.xml button ids (R.id.*_button).
constexpr int TOP_LEFT_BUTTON_ID     = 0x00070011;
constexpr int TOP_RIGHT_BUTTON_ID    = 0x00070012;
constexpr int BOTTOM_LEFT_BUTTON_ID  = 0x00070013;
constexpr int BOTTOM_RIGHT_BUTTON_ID = 0x00070014;

// AOSP TestButton size: layout_width=60dp (fixed px in this fixture),
// layout_height=match_parent -> fixed 40px rows.
constexpr int BUTTON_W = 60;
constexpr int BUTTON_H = 40;

class FocusFinderCts : public testing::Test {
protected:
    Context* mCtx = &App::getInstance();
    TableLayout* mTable = nullptr;      // the focus_finder_layout grid root
    LinearLayout* mInflateLayout = nullptr; // R.id.inflate_layout (DuplicateId)
    ViewGroup* mLayout = nullptr;      // CTS mLayout (reassigned by DuplicateId)
    Button* mTopLeft = nullptr;
    Button* mTopRight = nullptr;
    Button* mBottomLeft = nullptr;
    Button* mBottomRight = nullptr;

    void SetUp() override {
        mTable = new TableLayout(mCtx);
        mLayout = mTable;

        TableRow* rowTop = new TableRow(mCtx);
        mTopLeft = addButton(rowTop, TOP_LEFT_BUTTON_ID);
        mTopRight = addButton(rowTop, TOP_RIGHT_BUTTON_ID);
        mTable->addView(rowTop);

        TableRow* rowBottom = new TableRow(mCtx);
        mBottomLeft = addButton(rowBottom, BOTTOM_LEFT_BUTTON_ID);
        mBottomRight = addButton(rowBottom, BOTTOM_RIGHT_BUTTON_ID);
        mTable->addView(rowBottom);

        // Lay the 2x2 grid out: TL(0,0) TR(60,0) BL(0,40) BR(60,40).
        mTable->measure(MeasureSpec::makeMeasureSpec(240, MeasureSpec::EXACTLY),
                MeasureSpec::makeMeasureSpec(240, MeasureSpec::AT_MOST));
        mTable->layout(0, 0, mTable->getMeasuredWidth(), mTable->getMeasuredHeight());
        // The CTS setUp asserts no geometry; these are local sanity checks.
        // Button getLeft/getTop are ROW-relative (0 in row 1) - the 40px row
        // offset lives on the TableRow, and buttons are 60x40 in table space.
        auto* rowTop_ = static_cast<TableRow*>(mTable->getChildAt(0));
        auto* rowBottom_ = static_cast<TableRow*>(mTable->getChildAt(1));
        ASSERT_EQ(0, rowTop_->getTop());
        ASSERT_EQ(40, rowBottom_->getTop());
        ASSERT_EQ(60, mTopLeft->getWidth());
        ASSERT_EQ(40, mTopLeft->getHeight());

        // CTS setup(): clear user-specified left focus on every button.
        mTopLeft->setNextFocusLeftId(View::NO_ID);
        mTopRight->setNextFocusLeftId(View::NO_ID);
        mBottomLeft->setNextFocusLeftId(View::NO_ID);
        mBottomRight->setNextFocusLeftId(View::NO_ID);
    }

    void TearDown() override {
        delete mTable;          // cascades rows + buttons
        delete mInflateLayout;  // cascades the DuplicateId items (if built)
    }

    Button* addButton(ViewGroup* row, int id) {
        Button* b = new Button(mCtx);
        b->setId(id);
        b->setLayoutParams(new TableRow::LayoutParams(BUTTON_W, BUTTON_H));
        b->setFocusable(true);     // AOSP button-style default
        b->setClickable(true);     // AOSP button-style default (touchables)
        row->addView(b);
        return b;
    }

    void verifyNextFocus(View* currentFocus, int direction, View* expectedNextFocus) {
        View* actualNextFocus = FocusFinder::getInstance().findNextFocus(
                mLayout, currentFocus, direction);
        ASSERT_EQ(expectedNextFocus, actualNextFocus);
    }

    void verifyNextFocusFromRect(const Rect& rect, int direction, View* expectedNextFocus) {
        View* actualNextFocus = FocusFinder::getInstance().findNextFocusFromRect(
                mLayout, &rect, direction);
        ASSERT_EQ(expectedNextFocus, actualNextFocus);
    }

    void verifyNextCluster(View* currentCluster, int direction, View* expectedNextCluster) {
        View* actualNextCluster = FocusFinder::getInstance().findNextKeyboardNavigationCluster(
                mLayout, currentCluster, direction);
        ASSERT_EQ(expectedNextCluster, actualNextCluster);
    }

    // CTS verifyNextClusterView: a mLayout answer means "the default cluster"
    // — the wrapped answer is re-searched from null.
    void verifyNextClusterView(View* currentCluster, int direction, View* expectedNextView) {
        View* actualNextView = FocusFinder::getInstance().findNextKeyboardNavigationCluster(
                mLayout, currentCluster, direction);
        if (actualNextView == mLayout) {
            actualNextView = FocusFinder::getInstance().findNextKeyboardNavigationCluster(
                    mLayout, nullptr, direction);
        }
        ASSERT_EQ(expectedNextView, actualNextView);
    }

    // CTS setViewBox.
    void setViewBox(View* view, int left, int top, int right, int bottom) {
        view->setLeft(left);
        view->setTop(top);
        view->setRight(right);
        view->setBottom(bottom);
    }
};

// CTS testGetInstance.
TEST_F(FocusFinderCts, GetInstance) {
    ASSERT_NE(nullptr, &FocusFinder::getInstance());
}

// CTS testFindNextFocus.
TEST_F(FocusFinderCts, FindNextFocus) {
    /*
     * Go clockwise around the buttons from the top left searching for focus.
     *
     * +---+---+
     * | 1 | 2 |
     * +---+---+
     * | 3 | 4 |
     * +---+---+
     */
    verifyNextFocus(mTopLeft, View::FOCUS_RIGHT, mTopRight);
    verifyNextFocus(mTopRight, View::FOCUS_DOWN, mBottomRight);
    verifyNextFocus(mBottomRight, View::FOCUS_LEFT, mBottomLeft);
    verifyNextFocus(mBottomLeft, View::FOCUS_UP, mTopLeft);

    verifyNextFocus(nullptr, View::FOCUS_RIGHT, mTopLeft);
    verifyNextFocus(nullptr, View::FOCUS_DOWN, mTopLeft);
    verifyNextFocus(nullptr, View::FOCUS_LEFT, mBottomRight);
    verifyNextFocus(nullptr, View::FOCUS_UP, mBottomRight);

    // Check that left/right traversal works when top/bottom borders are equal.
    verifyNextFocus(mTopRight, View::FOCUS_LEFT, mTopLeft);
    verifyNextFocus(mBottomLeft, View::FOCUS_RIGHT, mBottomRight);

    // Edge-case where root has focus
    mLayout->setFocusableInTouchMode(true);
    verifyNextFocus(mLayout, View::FOCUS_FORWARD, mTopLeft);
}

// CTS testFindNextFocusFromRect.
TEST_F(FocusFinderCts, FindNextFocusFromRect) {
    /*
     * Create a small rectangle on the border between the top left and top right buttons.
     *
     * +---+---+
     * |  [ ]  |
     * +---+---+
     * |   |   |
     * +---+---+
     */
    const int buttonHalfWidth = mTopLeft->getWidth() / 2;
    const Rect topRect = Rect::MakeLTRB(mTopLeft->getLeft() + buttonHalfWidth,
            mTopLeft->getTop(),
            mTopLeft->getRight() + buttonHalfWidth,
            mTopLeft->getBottom());

    verifyNextFocusFromRect(topRect, View::FOCUS_LEFT, mTopLeft);
    verifyNextFocusFromRect(topRect, View::FOCUS_RIGHT, mTopRight);

    /*
     * Create a small rectangle on the border between the top left and bottom left buttons.
     *
     * +---+---+
     * |   |   |
     * +[ ]+---+
     * |   |   |
     * +---+---+
     */
    const int buttonHalfHeight = mTopLeft->getHeight() / 2;
    const Rect leftRect = Rect::MakeLTRB(mTopLeft->getLeft(),
             mTopLeft->getTop() + buttonHalfHeight,
             mTopLeft->getRight(),
             mTopLeft->getBottom() + buttonHalfHeight);

    verifyNextFocusFromRect(leftRect, View::FOCUS_UP, mTopLeft);
    verifyNextFocusFromRect(leftRect, View::FOCUS_DOWN, mBottomLeft);
}

// CTS testFindNearestTouchable. The AOSP deltas[2] out-parameter is a
// by-value std::vector<int> in the port (android-36 signature
// findNextKeyboardNavigationCluster-style `int[] deltas` not honored — the
// delta writes land in the callee's copy), so only the returned-view halves
// of the four sub-cases are asserted.
TEST_F(FocusFinderCts, FindNearestTouchable) {
    /*
     * Table layout with two rows and coordinates are relative to those parent rows.
     * Lines outside the box signify touch points used in the tests.
     *      |
     *   +---+---+
     *   | 1 | 2 |--
     *   +---+---+
     * --| 3 | 4 |
     *   +---+---+
     *         |
     */

    // 1
    int x = mTopLeft->getWidth() / 2 - 5;
    int y = 0;
    std::vector<int> deltas(2, 0);
    View* view = FocusFinder::getInstance().findNearestTouchable(
            mLayout, x, y, View::FOCUS_DOWN, deltas);
    ASSERT_EQ(mTopLeft, view);

    // 2
    x = mTopRight->getRight();
    y = mTopRight->getBottom() / 2;
    view = FocusFinder::getInstance().findNearestTouchable(
            mLayout, x, y, View::FOCUS_LEFT, deltas);
    ASSERT_EQ(mTopRight, view);

    // 3
    x = 0;
    y = mTopLeft->getBottom() + mBottomLeft->getHeight() / 2;
    view = FocusFinder::getInstance().findNearestTouchable(
            mLayout, x, y, View::FOCUS_RIGHT, deltas);
    ASSERT_EQ(mBottomLeft, view);

    // 4
    x = mBottomRight->getRight();
    y = mTopRight->getBottom() + mBottomRight->getBottom();
    view = FocusFinder::getInstance().findNearestTouchable(
            mLayout, x, y, View::FOCUS_UP, deltas);
    ASSERT_EQ(mBottomRight, view);
}

// CTS testFindNextAndPrevFocusAvoidingChain. NOTE: several expected reds —
// AOSP findNextFocusInRelativeDirection re-sorts the focusables with
// UserSpecifiedFocusComparator (user-specified chains pull their successors
// adjacent); the port has that sort commented out, so chain-adjacent
// expectations (marked below) observe plain geometric order.
TEST_F(FocusFinderCts, FindNextAndPrevFocusAvoidingChain) {
    mBottomRight->setNextFocusForwardId(mBottomLeft->getId());
    mBottomLeft->setNextFocusForwardId(mTopRight->getId());
    // Follow the chain
    verifyNextFocus(mBottomRight, View::FOCUS_FORWARD, mBottomLeft);
    verifyNextFocus(mBottomLeft, View::FOCUS_FORWARD, mTopRight);
    verifyNextFocus(mTopRight, View::FOCUS_BACKWARD, mBottomLeft);
    verifyNextFocus(mBottomLeft, View::FOCUS_BACKWARD, mBottomRight);

    // Now go to the one not in the chain
    verifyNextFocus(mTopRight, View::FOCUS_FORWARD, mTopLeft);
    verifyNextFocus(mBottomRight, View::FOCUS_BACKWARD, mTopLeft);

    // Now go back to the top of the chain (chain-order dependent)
    verifyNextFocus(mTopLeft, View::FOCUS_FORWARD, mBottomRight);
    verifyNextFocus(mTopLeft, View::FOCUS_BACKWARD, mTopRight);

    // Now make the chain a circle -- this is the pathological case
    mTopRight->setNextFocusForwardId(mBottomRight->getId());
    // Fall back to the next one in a chain.
    verifyNextFocus(mTopLeft, View::FOCUS_FORWARD, mTopRight);
    verifyNextFocus(mTopLeft, View::FOCUS_BACKWARD, mBottomRight);

    //Now do branching focus changes
    mTopRight->setNextFocusForwardId(View::NO_ID);
    mBottomRight->setNextFocusForwardId(mTopRight->getId());
    verifyNextFocus(mBottomRight, View::FOCUS_FORWARD, mTopRight);
    verifyNextFocus(mBottomLeft, View::FOCUS_FORWARD, mTopRight);
    // From the tail, it jumps out of the chain (chain-order dependent)
    verifyNextFocus(mTopRight, View::FOCUS_FORWARD, mTopLeft);

    // Back from the head of a tree goes out of the tree
    // We don't know which is the head of the focus chain since it is branching.
    View* prevFocus1 = FocusFinder::getInstance().findNextFocus(
            mLayout, mBottomLeft, View::FOCUS_BACKWARD);
    View* prevFocus2 = FocusFinder::getInstance().findNextFocus(
            mLayout, mBottomRight, View::FOCUS_BACKWARD);
    ASSERT_TRUE(prevFocus1 == mTopLeft || prevFocus2 == mTopLeft);

    // From outside, it chooses an arbitrary head of the chain
    View* nextFocus = FocusFinder::getInstance().findNextFocus(
            mLayout, mTopLeft, View::FOCUS_FORWARD);
    ASSERT_TRUE(nextFocus == mBottomRight || nextFocus == mBottomLeft);

    // Going back from the tail of the split chain, it chooses an arbitrary head
    nextFocus = FocusFinder::getInstance().findNextFocus(
            mLayout, mTopRight, View::FOCUS_BACKWARD);
    ASSERT_TRUE(nextFocus == mBottomRight || nextFocus == mBottomLeft);
}

// CTS testChainVisibility.
TEST_F(FocusFinderCts, ChainVisibility) {
    mBottomRight->setNextFocusForwardId(mBottomLeft->getId());
    mBottomLeft->setNextFocusForwardId(mTopRight->getId());
    mBottomLeft->setVisibility(View::INVISIBLE);
    View* next = FocusFinder::getInstance().findNextFocus(
            mLayout, mBottomRight, View::FOCUS_FORWARD);
    ASSERT_EQ(mTopRight, next);

    mBottomLeft->setNextFocusForwardId(View::NO_ID);
    next = FocusFinder::getInstance().findNextFocus(
            mLayout, mBottomRight, View::FOCUS_FORWARD);
    ASSERT_EQ(mTopLeft, next);

    // This shouldn't go into an infinite loop
    mBottomRight->setNextFocusForwardId(mTopRight->getId());
    mTopLeft->setNextFocusForwardId(mTopRight->getId());
    mTopRight->setNextFocusForwardId(mBottomLeft->getId());
    mBottomLeft->setNextFocusForwardId(mTopLeft->getId());
    mTopLeft->setVisibility(View::INVISIBLE);
    mTopRight->setVisibility(View::INVISIBLE);
    mBottomLeft->setVisibility(View::INVISIBLE);
    mBottomRight->setVisibility(View::INVISIBLE);
    FocusFinder::getInstance().findNextFocus(mLayout, mBottomRight, View::FOCUS_FORWARD);
}

// CTS testNoClusters: no views are marked as clusters, so next cluster is
// always null.
TEST_F(FocusFinderCts, NoClusters) {
    verifyNextCluster(mTopRight, View::FOCUS_FORWARD, nullptr);
    verifyNextCluster(mTopRight, View::FOCUS_BACKWARD, nullptr);
}

// CTS testFindNextCluster. (The BACKWARD legs depend on
// getPreviousKeyboardNavigationCluster returning clusters[position-1] with a
// root fallback at position 0 — fixed in the working tree; they were a no-op
// returning the current cluster before.)
TEST_F(FocusFinderCts, FindNextCluster) {
    // Cluster navigation from all possible starting points in all directions.
    mTopLeft->setKeyboardNavigationCluster(true);
    mTopRight->setKeyboardNavigationCluster(true);
    mBottomLeft->setKeyboardNavigationCluster(true);

    verifyNextCluster(nullptr, View::FOCUS_FORWARD, mTopLeft);
    verifyNextCluster(mTopLeft, View::FOCUS_FORWARD, mTopRight);
    verifyNextCluster(mTopRight, View::FOCUS_FORWARD, mBottomLeft);
    verifyNextCluster(mBottomLeft, View::FOCUS_FORWARD, mLayout);
    verifyNextCluster(mBottomRight, View::FOCUS_FORWARD, mLayout);

    verifyNextCluster(nullptr, View::FOCUS_BACKWARD, mBottomLeft);
    verifyNextCluster(mTopLeft, View::FOCUS_BACKWARD, mLayout);
    verifyNextCluster(mTopRight, View::FOCUS_BACKWARD, mTopLeft);
    verifyNextCluster(mBottomLeft, View::FOCUS_BACKWARD, mTopRight);
    verifyNextCluster(mBottomRight, View::FOCUS_BACKWARD, mLayout);
}

// CTS testFindNextAndPrevClusterAvoidingChain: basically a duplicate of the
// normal focus test above — the same logic should be used for both. Shares
// the relative-direction ordering gap (UserSpecifiedFocusComparator) and the
// getPreviousKeyboardNavigationCluster defect noted above.
TEST_F(FocusFinderCts, FindNextAndPrevClusterAvoidingChain) {
    mTopLeft->setKeyboardNavigationCluster(true);
    mTopRight->setKeyboardNavigationCluster(true);
    mBottomLeft->setKeyboardNavigationCluster(true);
    mBottomRight->setKeyboardNavigationCluster(true);
    mBottomRight->setNextClusterForwardId(mBottomLeft->getId());
    mBottomLeft->setNextClusterForwardId(mTopRight->getId());
    // Follow the chain
    verifyNextCluster(mBottomRight, View::FOCUS_FORWARD, mBottomLeft);
    verifyNextCluster(mBottomLeft, View::FOCUS_FORWARD, mTopRight);
    verifyNextCluster(mTopRight, View::FOCUS_BACKWARD, mBottomLeft);
    verifyNextCluster(mBottomLeft, View::FOCUS_BACKWARD, mBottomRight);

    // Now go to the one not in the chain
    verifyNextClusterView(mTopRight, View::FOCUS_FORWARD, mTopLeft);
    verifyNextClusterView(mBottomRight, View::FOCUS_BACKWARD, mTopLeft);

    // Now go back to the top of the chain
    verifyNextClusterView(mTopLeft, View::FOCUS_FORWARD, mBottomRight);
    verifyNextClusterView(mTopLeft, View::FOCUS_BACKWARD, mTopRight);

    // Now make the chain a circle -- this is the pathological case
    mTopRight->setNextClusterForwardId(mBottomRight->getId());
    // Fall back to the next one in a chain.
    verifyNextClusterView(mTopLeft, View::FOCUS_FORWARD, mTopRight);
    verifyNextClusterView(mTopLeft, View::FOCUS_BACKWARD, mBottomRight);

    //Now do branching focus changes
    mTopRight->setNextClusterForwardId(View::NO_ID);
    mBottomRight->setNextClusterForwardId(mTopRight->getId());
    ASSERT_EQ(mTopRight->getId(), mBottomRight->getNextClusterForwardId());
    verifyNextClusterView(mBottomRight, View::FOCUS_FORWARD, mTopRight);
    verifyNextClusterView(mBottomLeft, View::FOCUS_FORWARD, mTopRight);
    // From the tail, it jumps out of the chain
    verifyNextClusterView(mTopRight, View::FOCUS_FORWARD, mTopLeft);

    // Back from the head of a tree goes out of the tree
    // We don't know which is the head of the focus chain since it is branching.
    View* prevFocus1 = FocusFinder::getInstance().findNextKeyboardNavigationCluster(
            mLayout, mBottomLeft, View::FOCUS_BACKWARD);
    View* prevFocus2 = FocusFinder::getInstance().findNextKeyboardNavigationCluster(
            mLayout, mBottomRight, View::FOCUS_BACKWARD);
    ASSERT_TRUE(prevFocus1 == mTopLeft || prevFocus2 == mTopLeft);

    // From outside, it chooses an arbitrary head of the chain
    View* nextFocus = FocusFinder::getInstance().findNextKeyboardNavigationCluster(
            mLayout, mTopLeft, View::FOCUS_FORWARD);
    ASSERT_TRUE(nextFocus == mBottomRight || nextFocus == mBottomLeft);

    // Going back from the tail of the split chain, it chooses an arbitrary head
    nextFocus = FocusFinder::getInstance().findNextKeyboardNavigationCluster(
            mLayout, mTopRight, View::FOCUS_BACKWARD);
    ASSERT_TRUE(nextFocus == mBottomRight || nextFocus == mBottomLeft);
}

// CTS testDuplicateId: three sublayout items sharing the same itembutton /
// itembox ids; the user-specified forward chain must stay within each item.
// NOTE: expected reds on the box->button legs — without AOSP's
// UserSpecifiedFocusComparator the port's collected order is
// [box_i, button_i] per item (the box is a FOCUS_BEFORE_DESCENDANTS group
// collected before its children), so "next after box_i" resolves to box_i's
// own item button instead of the next item's button.
TEST_F(FocusFinderCts, DuplicateId) {
    mInflateLayout = new LinearLayout(mCtx);
    mInflateLayout->setOrientation(LinearLayout::HORIZONTAL);
    Button* buttons[3];
    View* boxes[3];
    for (int i = 0; i < 3; ++i) {
        LinearLayout* item = new LinearLayout(mCtx);
        item->setOrientation(LinearLayout::VERTICAL);

        FrameLayout* box = new FrameLayout(mCtx);
        box->setId(ITEM_BOX_ID);
        box->setFocusableInTouchMode(true);
        box->setLayoutParams(new LinearLayout::LayoutParams(200, 200));

        Button* button = new Button(mCtx);
        button->setId(ITEM_BUTTON_ID);
        button->setFocusableInTouchMode(true);
        button->setNextFocusForwardId(ITEM_BOX_ID);
        FrameLayout::LayoutParams* blp = new FrameLayout::LayoutParams(
                ViewGroup::LayoutParams::WRAP_CONTENT,
                ViewGroup::LayoutParams::WRAP_CONTENT,
                Gravity::BOTTOM | Gravity::RIGHT);
        blp->rightMargin = 10;
        blp->bottomMargin = 10;
        button->setLayoutParams(blp);

        box->addView(button);
        item->addView(box);
        mInflateLayout->addView(item);
        buttons[i] = button;
        boxes[i] = box;
    }
    mInflateLayout->measure(MeasureSpec::makeMeasureSpec(640, MeasureSpec::EXACTLY),
            MeasureSpec::makeMeasureSpec(240, MeasureSpec::AT_MOST));
    mInflateLayout->layout(0, 0, mInflateLayout->getMeasuredWidth(),
            mInflateLayout->getMeasuredHeight());

    mLayout = mInflateLayout; // CTS reassigns mLayout to R.id.inflate_layout

    verifyNextFocus(buttons[0], View::FOCUS_FORWARD, boxes[0]);
    verifyNextFocus(boxes[0], View::FOCUS_FORWARD, buttons[1]);
    verifyNextFocus(buttons[1], View::FOCUS_FORWARD, boxes[1]);
    verifyNextFocus(boxes[1], View::FOCUS_FORWARD, buttons[2]);
}

// CTS testBasicFocusOrder.
TEST_F(FocusFinderCts, BasicFocusOrder) {
    // Initial check to make sure sorter is behaving
    FrameLayout layout(mLayout->getContext());
    Button* button1 = new Button(mLayout->getContext());
    Button* button2 = new Button(mLayout->getContext());
    setViewBox(button1, 0, 0, 10, 10);
    setViewBox(button2, 0, 0, 10, 10);
    layout.addView(button1);
    layout.addView(button2);
    std::vector<View*> views = {button2, button1};
    // empty shouldn't crash or anything
    FocusFinder::sort(views, 0, 0, &layout, false);
    // one view should work
    FocusFinder::sort(views, 0, 1, &layout, false);
    ASSERT_EQ(button2, views[0]);
    // exactly overlapping views should remain in original order
    FocusFinder::sort(views, 0, 2, &layout, false);
    ASSERT_EQ(button2, views[0]);
    ASSERT_EQ(button1, views[1]);
    // make sure it will actually mutate input array.
    setViewBox(button2, 20, 0, 30, 10);
    FocusFinder::sort(views, 0, 2, &layout, false);
    ASSERT_EQ(button1, views[0]);
    ASSERT_EQ(button2, views[1]);

    // While we don't want to test details, we should at least verify basic correctness
    // like "left-to-right" ordering in well-behaved layouts
    verifyNextFocus(mTopLeft, View::FOCUS_FORWARD, mTopRight);
    verifyNextFocus(mTopRight, View::FOCUS_FORWARD, mBottomLeft);
    verifyNextFocus(mBottomLeft, View::FOCUS_FORWARD, mBottomRight);

    // Should still work intuitively even if some views are slightly shorter.
    mBottomLeft->setBottom(mBottomLeft->getBottom() - 3);
    mBottomLeft->offsetTopAndBottom(3);
    verifyNextFocus(mTopLeft, View::FOCUS_FORWARD, mTopRight);
    verifyNextFocus(mTopRight, View::FOCUS_FORWARD, mBottomLeft);
    verifyNextFocus(mBottomLeft, View::FOCUS_FORWARD, mBottomRight);

    // RTL layout should work right-to-left. The CTS runs this on the UI
    // thread + waitForIdleSync - i.e. a full layout pass RE-RUNS after the
    // direction flip (RtlPropertiesChanged -> requestLayout); the port's
    // detached fixture must re-run measure/layout by hand.
    mLayout->setLayoutDirection(View::LAYOUT_DIRECTION_RTL);
    mLayout->measure(MeasureSpec::makeMeasureSpec(240, MeasureSpec::EXACTLY),
            MeasureSpec::makeMeasureSpec(240, MeasureSpec::AT_MOST));
    mLayout->layout(0, 0, mLayout->getMeasuredWidth(), mLayout->getMeasuredHeight());
    verifyNextFocus(mTopLeft, View::FOCUS_FORWARD, mTopRight);
    verifyNextFocus(mTopRight, View::FOCUS_FORWARD, mBottomLeft);
    verifyNextFocus(mBottomLeft, View::FOCUS_FORWARD, mBottomRight);
}

} // namespace
