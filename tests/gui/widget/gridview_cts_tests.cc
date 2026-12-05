// AOSP CTS GridViewTest port (android-16).
// Source: /home/houzh/Android/Cts/tests/tests/widget/src/android/widget/cts/
//   GridViewTest.java (Apache 2.0) — all 23 @Test methods mapped:
//   20 EXECUTABLE + 3 DISABLED (the ConstructorNullContext trio, the
//   pointer-UB ledger — compoundbutton_cts_tests.cc precedent).
//
// FULL @Test LEDGER (AOSP method -> status/mapping):
//   testConstructor .................. EXECUTABLE Constructor
//        The (Context), (Context, null) and (Context, null, gridViewStyle)
//        forms + the XML arms over the ported gridview_layout asset (the
//        REAL inflation path — R.layout.gridview_layout,
//        tests/gui/assets/layout/gridview_layout.xml). The four 4-arg
//        defStyleRes forms (Widget_[DeviceDefault[.Light]|Material[.Light]]
//        _GridView) need GridView(Context, AttributeSet, int, int), which
//        the port does not carry — framework gap, note only.
//   testConstructorNullContext1/2/3 .. DISABLED_ ConstructorNullContext1/2/3
//        AOSP expects NullPointerException; the port's ctor chain derefs the
//        Context* unguarded — null is UB, not an NPE. Compiled, never run.
//   testAccessAdapter ............... EXECUTABLE AccessAdapter
//   testSetSelection ................ EXECUTABLE SetSelection
//        GridView.setSelection writes mNextSelectedPositionInt directly in
//        non-touch mode (gridview.cc:1191 — AOSP 36 GridView.java:1605),
//        and getSelectedItemPosition reads mNextSelectedPosition
//        (adapterview.cc:329 — AOSP AdapterView.java:579-581), so the
//        immediate readbacks hold exactly as on AOSP. The fixture keeps the
//        stage non-touch (the CTS's hardware-key instrumentation state).
//   testPressKey .................... EXECUTABLE PressKey
//        mInstrumentation.sendKey(Sync) maps to the stage's key entry: a
//        DOWN+UP KeyEvent pair through Window::processKeyEvent, one FRESH
//        pair per key with meta 0 except the SHIFT+TAB pair (which carries
//        META_SHIFT_LEFT_ON on both events — no chord accumulation; the
//        KeyEvent::obtain reset per key is the discipline). TAB runs
//        sequenceScroll(FORWARD/BACKWARD) (gridview.cc:1325-1337 — AOSP
//        maps the same); DPAD_CENTER/ENTER fire the item listener exactly
//        once each (the Mockito verify/reset maps to the recording
//        listener fixture field).
//   testSetGravity .................. EXECUTABLE SetGravity
//        1 column, zero spacing; CENTER_HORIZONTAL centers child0,
//        LEFT/RIGHT place it against the padded edges (the ViewAsserts
//        spelled out).
//   testAccessHorizontalSpacing ..... EXECUTABLE AccessHorizontalSpacing
//   testAccessHorizontalSpacingRTL .. EXECUTABLE AccessHorizontalSpacingRTL
//        28 columns, NO_STRETCH; spacing 0 then 5 between children 0 and 1,
//        mirrored under LAYOUT_DIRECTION_RTL (child0 sits right of child1).
//        The CTS's 3-item MockGridViewAdapter is mapped to a fuller count
//        (children 0/1 are still row-0 neighbors — the assertion's
//        subjects); the CTS's runOnMainAndDrawSync maps to the fixture's
//        explicit relayout.
//   testAccessVerticalSpacing ....... EXECUTABLE AccessVerticalSpacing
//   testAccessStretchMode ........... EXECUTABLE AccessStretchMode
//        8 columns, requested width 15, 50px fixed cells (the CTS
//        ImageAdapter role): the three stretch modes order the row's right
//        edges exactly as the CTS's six inequalities demand.
//   testSetNumColumns ............... EXECUTABLE SetNumColumns
//   testDefaultNumColumns ........... EXECUTABLE DefaultNumColumns
//   testGetNumColumns ............... EXECUTABLE GetNumColumns
//        (setNumColumns(0) floors at one column)
//   testAttachLayoutAnimationParameters  EXECUTABLE AttachLayoutAnimationParameters
//        MockGridView exposure; ViewGroup::attachLayoutAnimationParameters
//        builds GridLayoutAnimationController::AnimationParameters with the
//        passed index/count (viewgroup.cc:3643-3646).
//   testLayoutChildren .............. EXECUTABLE LayoutChildren
//   testOnFocusChanged .............. EXECUTABLE OnFocusChanged
//   testAccessColumnWidth ........... EXECUTABLE AccessColumnWidth
//        AUTO_FIT + width 0 -> two half-width columns; INT_MAX -> one
//        full-width column.
//   testFullyDetachUnusedViewOnScroll  EXECUTABLE FullyDetachUnusedViewOnScroll
//   testFullyDetachUnusedViewOnReLayout  EXECUTABLE FullyDetachUnusedViewOnReLayout
//   testFullyDetachUnusedViewOnScrollForFocus  EXECUTABLE FullyDetachUnusedViewOnScrollForFocus
//        The CTS DummyAdapter (special view of its OWN view type returned
//        only at its position — once it scrolls away no fill ever requests
//        it again, so it lands in the scrap heap fully detached) rides the
//        same-shaped adapter; AttachDetachAwareView maps to the counting
//        TextView subclass; CtsKeyEventUtil.sendKeys maps to the stage key
//        entry.
//   testSmoothScrollByOffset ........ EXECUTABLE SmoothScrollByOffset
//        The scroll-listener latch maps to pumping until the target
//        position is within [firstVisible, lastVisible] (the same
//        observable), 20s budget as the CTS.
//
// CDROID mappings:
//   - GridViewCtsActivity (gridview_layout.xml: one full-screen GridView,
//     no adapter) maps to the fixture's stage attach: explicit
//     FrameLayout::LayoutParams geometry, layout BEFORE requestFocus
//     (pump ~80ms after addView), pumpFor(80) after any show; the CTS's
//     WindowUtil.waitForFocus maps to pumping until the grid is focused.
//   - Ownership: adapters are CALLER-OWNED (kept in the fixture's vector;
//     setAdapter(nullptr) before the grid dies). Views handed into the
//     adapter->grid pipeline are owned by the list machinery (resetList
//     deletes the old children, abslistview.cc:818-834; the RecycleBin
//     death-belt frees scrap) — the special AttachCountingView is never
//     deleted by the test.
//   - Mockito listeners -> recording fixture fields.
//   - WidgetTestUtils.runOnMainAndLayoutSync -> the fixture's relayout()
//     (an explicit EXACTLY measure+layout at the stage geometry + one idle
//     pump).
#include <gtest/gtest.h>
#include <chrono>
#include <functional>
#include <limits>
#include <memory>
#include <vector>
#include <cdroid.h>
#include <widget/gridview.h>
#include <widget/framelayout.h>
#include <widget/internal_R.h>
#include <guienvironment.h>
#include "R.h"

using namespace cdroid;

namespace {

// CTS MockGridViewAdapter / ImageAdapter role: a plain count adapter
// rendering one small TextView per item (min height keeps several rows on
// the 480px-tall stage).
class MockAdapter : public Adapter {
    int mCount;
public:
    explicit MockAdapter(int count) : mCount(count) {}
    int getCount() const override { return mCount; }
    void* getItem(int position) const override { return nullptr; }
    long getItemId(int position) const override { return position; }
    View* getView(int position, View* convertView, ViewGroup* parent) override {
        TextView* tv = dynamic_cast<TextView*>(convertView);
        if (tv == nullptr) tv = new TextView(parent->getContext());
        tv->setText("Item " + std::to_string(position));
        tv->setMinHeight(40);
        return tv;
    }
};

// CTS ImageAdapter role: constant 50px cells (layoutSize = 50 * density in
// the CTS; the stage is px-native) — the child sizes EXACTLY 50 regardless
// of the (possibly tiny) column width, the geometry the stretch-mode
// inequalities are computed against.
class FixedCellAdapter : public Adapter {
    int mCount;
public:
    explicit FixedCellAdapter(int count) : mCount(count) {}
    int getCount() const override { return mCount; }
    void* getItem(int position) const override { return nullptr; }
    long getItemId(int position) const override { return position; }
    View* getView(int position, View* convertView, ViewGroup* parent) override {
        TextView* tv = dynamic_cast<TextView*>(convertView);
        if (tv == nullptr) {
            tv = new TextView(parent->getContext());
            tv->setText(std::to_string(position));
            tv->setLayoutParams(new AbsListView::LayoutParams(50, 50));
        }
        return tv;
    }
};

// CTS DummyAdapter: every special view has its OWN view type and is
// returned only at its position, so once that position scrolls away no
// fill ever requests it again — that is what makes it land in the scrap
// heap (and thus fully detached).
class DummyAdapter : public Adapter {
    int mCount;
    std::vector<View*> mSpecialViews;   // observed only; never freed here
public:
    DummyAdapter(int count, std::vector<View*> specialViews)
        : mCount(count), mSpecialViews(std::move(specialViews)) {}
    int getCount() const override { return mCount; }
    void* getItem(int position) const override { return nullptr; }
    long getItemId(int position) const override { return 0; }
    int getViewTypeCount() const override { return (int) mSpecialViews.size() + 1; }
    int getItemViewType(int position) const override {
        return position < (int) mSpecialViews.size() ? position : (int) mSpecialViews.size();
    }
    View* getView(int position, View* convertView, ViewGroup* parent) override {
        if (position < (int) mSpecialViews.size()) {
            return mSpecialViews[position];
        }
        if (convertView == nullptr) {
            convertView = new View(parent->getContext());
            convertView->setMinimumHeight(200);
        }
        return convertView;
    }
};

// CTS AttachDetachAwareView: counts onAttachedToWindow/onDetachedFromWindow.
class AttachCountingView : public TextView {
public:
    int mOnAttachCount = 0;
    int mOnDetachCount = 0;
    explicit AttachCountingView(Context* ctx) : TextView(ctx) {}
protected:
    void onAttachedToWindow() override {
        mOnAttachCount++;
        TextView::onAttachedToWindow();
    }
    void onDetachedFromWindow() override {
        mOnDetachCount++;
        TextView::onDetachedFromWindow();
    }
};

// CTS MockGridView: exposes the protected faces and flags onFocusChanged.
class MockGridView : public GridView {
public:
    bool mCalledOnFocusChanged = false;
    using GridView::GridView;
    void attachLayoutAnimationParametersPublic(View* child, ViewGroup::LayoutParams* params,
                                               int index, int count) {
        attachLayoutAnimationParameters(child, params, index, count);
    }
    void layoutChildrenPublic() { layoutChildren(); }
protected:
    void onFocusChanged(bool gainFocus, int direction, Rect* previouslyFocusedRect) override {
        mCalledOnFocusChanged = true;
        GridView::onFocusChanged(gainFocus, direction, previouslyFocusedRect);
    }
};

// AOSP sendKeyDownUpSync through the WINDOW's key entry (ViewRootImpl), the
// actv_cts_tests.cc pattern: a fresh DOWN + UP KeyEvent pair per key — the
// meta state is whatever THIS pair carries (0 by default; SHIFT+TAB passes
// META_SHIFT_LEFT_ON), never an accumulated chord.
void sendStageKey(int keyCode, int metaState = 0) {
    KeyEvent* down = KeyEvent::obtain(0, 0, KeyEvent::ACTION_DOWN, keyCode, 0, metaState,
                                      0, 0, 0, InputDevice::SOURCE_KEYBOARD);
    GUIEnvironment::stage()->processKeyEvent(*down);
    delete down;
    KeyEvent* up = KeyEvent::obtain(0, 10, KeyEvent::ACTION_UP, keyCode, 0, metaState,
                                    0, 0, 0, InputDevice::SOURCE_KEYBOARD);
    GUIEnvironment::stage()->processKeyEvent(*up);
    delete up;
    pumpUntilIdle(30);
}

class GridViewCts : public testing::Test {
protected:
    // The stage geometry every grid is attached and relayouted at (px).
    static constexpr int GRID_W = 720;
    static constexpr int GRID_H = 480;

    Context* mCtx = &App::getInstance();
    GridView* mGrid = nullptr;
    // Adapters are caller-owned (AdapterView never frees them); released
    // after the grid dies.
    std::vector<std::unique_ptr<Adapter>> mOwnedAdapters;
    // The CTS Mockito item-click listener: a recording fixture field.
    int mItemClicks = 0;
    int mItemClickedPosition = -1;
    long mItemClickedId = -1;

    void TearDown() override {
        if (mGrid != nullptr) {
            GUIEnvironment::content()->removeView(mGrid);
            mGrid->setAdapter(nullptr);   // resetList deletes the child views
            delete mGrid;
            mGrid = nullptr;
        }
        GUIEnvironment::stage()->ensureTouchMode(true);
        pumpFor(50);
    }

    // The CTS activity: one full-screen GridView. Stage attach with
    // explicit geometry; the grid is laid out here, so a later
    // requestFocus finds a bounded view (the PFLAG_HAS_BOUNDS trap).
    GridView* attach(int itemCount, const std::function<void(GridView*)>& configure = nullptr) {
        // Hardware-key instrumentation state: non-touch, like every CTS
        // case that walks the selection (and setSelection's direct arm).
        GUIEnvironment::stage()->ensureTouchMode(false);
        mGrid = new GridView(mCtx);
        mOwnedAdapters.push_back(std::unique_ptr<Adapter>(new MockAdapter(itemCount)));
        mGrid->setAdapter(mOwnedAdapters.back().get());
        if (configure) configure(mGrid);
        mGrid->setOnItemClickListener([this](AdapterView& parent, View& view,
                                             int position, long id) {
            mItemClicks++;
            mItemClickedPosition = position;
            mItemClickedId = id;
        });
        GUIEnvironment::content()->addView(mGrid, 0,
                new FrameLayout::LayoutParams(GRID_W, GRID_H));
        pumpFor(80);
        relayout();
        return mGrid;
    }

    // AOSP runOnMainAndLayoutSync: an explicit EXACTLY measure+layout pass
    // at the stage geometry followed by one idle pump — deterministic,
    // unlike waiting for the next choreographer frame.
    void relayout() {
        ASSERT_NE(nullptr, mGrid);
        mGrid->measure(MeasureSpec::makeMeasureSpec(GRID_W, MeasureSpec::EXACTLY),
                       MeasureSpec::makeMeasureSpec(GRID_H, MeasureSpec::EXACTLY));
        mGrid->layout(0, 0, GRID_W, GRID_H);
        pumpUntilIdle(30);
    }

    void swapAdapter(Adapter* adapter) {
        mOwnedAdapters.push_back(std::unique_ptr<Adapter>(adapter));
        mGrid->setAdapter(adapter);
        relayout();
    }

    void focusGrid() {
        mGrid->requestFocus();
        pumpUntil([&] { return mGrid->isFocused(); }, 2000);
    }

    template<class Pred>
    bool pumpUntil(Pred pred, int maxMs) {
        const auto t0 = std::chrono::steady_clock::now();
        while (!pred()) {
            pumpUntilIdle(50);
            const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                    std::chrono::steady_clock::now() - t0).count();
            if (ms > maxMs) return false;
        }
        return true;
    }

    // The CTS verifyAccessHorizontalSpacing body, shared by the LTR/RTL pair.
    void verifyHorizontalSpacing(int layoutDirection) {
        GridView* grid = attach(28 * 4, [layoutDirection](GridView* g) {
            g->setLayoutDirection(layoutDirection);
            g->setStretchMode(GridView::NO_STRETCH);
            // Number of columns should be big enough, otherwise the
            // horizontal spacing cannot be correctly verified.
            g->setNumColumns(28);
            g->setHorizontalSpacing(0);
        });

        EXPECT_EQ(0, grid->getRequestedHorizontalSpacing());
        EXPECT_EQ(0, grid->getHorizontalSpacing());
        View* child0 = grid->getChildAt(0);
        View* child1 = grid->getChildAt(1);
        ASSERT_NE(nullptr, child0);
        ASSERT_NE(nullptr, child1);
        if (layoutDirection == View::LAYOUT_DIRECTION_LTR) {
            EXPECT_EQ(0, child1->getLeft() - child0->getRight());
        } else {
            EXPECT_EQ(0, child0->getLeft() - child1->getRight());
        }

        grid->setHorizontalSpacing(5);
        relayout();

        EXPECT_EQ(5, grid->getRequestedHorizontalSpacing());
        EXPECT_EQ(5, grid->getHorizontalSpacing());
        child0 = grid->getChildAt(0);
        child1 = grid->getChildAt(1);
        ASSERT_NE(nullptr, child0);
        ASSERT_NE(nullptr, child1);
        if (layoutDirection == View::LAYOUT_DIRECTION_LTR) {
            EXPECT_EQ(5, child1->getLeft() - child0->getRight());
        } else {
            EXPECT_EQ(5, child0->getLeft() - child1->getRight());
        }
    }
};

constexpr int GridViewCts::GRID_W;
constexpr int GridViewCts::GRID_H;

}  // namespace

// CTS testConstructor: the ctor forms + the XML arms over the ported
// gridview_layout asset (the real inflation path). The four 4-arg
// defStyleRes forms need GridView(Context, AttributeSet, int, int) — not
// ported (framework gap, ledger only).
TEST_F(GridViewCts, Constructor) {
    GridView a(mCtx);
    GridView b(mCtx, nullptr);
    GridView c(mCtx, nullptr, cdroid::internal::R::attr::gridViewStyle);

    LayoutInflater* inflater = LayoutInflater::from(mCtx);
    std::unique_ptr<View> inflated(inflater->inflate(
            gui_test::R::layout::gridview_layout, nullptr, false));
    ASSERT_NE(nullptr, inflated.get());
    EXPECT_NE(nullptr, dynamic_cast<GridView*>(inflated.get()));
}

// CTS testConstructorNullContext1: AOSP expects NullPointerException; the
// port's ctor chain derefs the Context* unguarded — null is UB, not an NPE.
TEST_F(GridViewCts, ConstructorNullContext1) {
    // AOSP CTS: null context -> NullPointerException; the port's
    // translation is the View ctor's std::invalid_argument (view.cc).
    EXPECT_THROW({ GridView w(nullptr); }, std::invalid_argument);
}

// CTS testConstructorNullContext2.
TEST_F(GridViewCts, ConstructorNullContext2) {
    // AOSP CTS: null context -> NullPointerException; the port's
    // translation is the View ctor's std::invalid_argument (view.cc).
    EXPECT_THROW({ GridView w(nullptr, nullptr); }, std::invalid_argument);
}

// CTS testConstructorNullContext3.
TEST_F(GridViewCts, ConstructorNullContext3) {
    // AOSP CTS: null context -> NullPointerException; the port's
    // translation is the View ctor's std::invalid_argument (view.cc).
    EXPECT_THROW({ GridView w(nullptr, nullptr, 0); }, std::invalid_argument);
}

// CTS testAccessAdapter.
TEST_F(GridViewCts, AccessAdapter) {
    GridView* grid = attach(0);   // the activity grid starts adapter-less
    Adapter* adapter = new MockAdapter(12);   // the CTS ImageAdapter count
    grid->setAdapter(adapter);
    mOwnedAdapters.push_back(std::unique_ptr<Adapter>(adapter));
    ASSERT_EQ(adapter, grid->getAdapter());

    grid->setAdapter(nullptr);
    EXPECT_EQ(nullptr, grid->getAdapter());
}

// CTS testSetSelection.
TEST_F(GridViewCts, SetSelection) {
    GridView* grid = attach(10);
    grid->setSelection(0);
    EXPECT_EQ(0, grid->getSelectedItemPosition());

    grid->setSelection(-1);
    EXPECT_EQ(-1, grid->getSelectedItemPosition());

    grid->setSelection(grid->getCount());
    EXPECT_EQ(grid->getCount(), grid->getSelectedItemPosition());
}

// CTS testPressKey: the directional walk, the TAB pair, and the click keys.
TEST_F(GridViewCts, PressKey) {
    const int NUM_COLUMNS = 3;

    GridView* grid = attach(16, [NUM_COLUMNS](GridView* g) {
        g->setNumColumns(NUM_COLUMNS);
        g->requestLayout();
    });
    focusGrid();
    EXPECT_EQ(0, grid->getSelectedItemPosition());

    sendStageKey(KeyEvent::KEYCODE_DPAD_RIGHT);
    EXPECT_EQ(1, grid->getSelectedItemPosition());

    sendStageKey(KeyEvent::KEYCODE_DPAD_LEFT);
    EXPECT_EQ(0, grid->getSelectedItemPosition());

    sendStageKey(KeyEvent::KEYCODE_DPAD_RIGHT);
    EXPECT_EQ(1, grid->getSelectedItemPosition());

    sendStageKey(KeyEvent::KEYCODE_DPAD_LEFT);
    EXPECT_EQ(0, grid->getSelectedItemPosition());

    sendStageKey(KeyEvent::KEYCODE_TAB);
    EXPECT_EQ(1, grid->getSelectedItemPosition());

    // SHIFT+TAB: both events of the pair carry META_SHIFT_LEFT_ON (and
    // nothing else — the normalize step derives META_SHIFT_ON).
    sendStageKey(KeyEvent::KEYCODE_TAB, KeyEvent::META_SHIFT_LEFT_ON);
    EXPECT_EQ(0, grid->getSelectedItemPosition());

    sendStageKey(KeyEvent::KEYCODE_DPAD_DOWN);
    EXPECT_EQ(NUM_COLUMNS, grid->getSelectedItemPosition());

    // verify(mockItemClickListener, never()).onItemClick(...)
    EXPECT_EQ(0, mItemClicks);
    sendStageKey(KeyEvent::KEYCODE_DPAD_CENTER);
    EXPECT_EQ(1, mItemClicks);
    EXPECT_EQ(NUM_COLUMNS, mItemClickedPosition);
    EXPECT_EQ((long) NUM_COLUMNS, mItemClickedId);

    // reset + ENTER fires once more.
    mItemClicks = 0;
    sendStageKey(KeyEvent::KEYCODE_ENTER);
    EXPECT_EQ(1, mItemClicks);
    EXPECT_EQ(NUM_COLUMNS, mItemClickedPosition);
    EXPECT_EQ((long) NUM_COLUMNS, mItemClickedId);
}

// CTS testSetGravity: CENTER_HORIZONTAL / LEFT / RIGHT over one column.
TEST_F(GridViewCts, SetGravity) {
    const int NUM_COLUMNS = 1;
    GridView* grid = attach(12, [NUM_COLUMNS](GridView* g) {
        g->setNumColumns(NUM_COLUMNS);
        g->setHorizontalSpacing(0);
        g->setVerticalSpacing(0);
    });
    swapAdapter(new FixedCellAdapter(12));   // the CTS ImageAdapter cells

    auto applyGravity = [&](int gravity) {
        grid->setGravity(gravity);
        grid->invalidate();
        grid->requestLayout();
        relayout();
    };

    applyGravity(Gravity::CENTER_HORIZONTAL);
    EXPECT_EQ((int) Gravity::CENTER_HORIZONTAL, grid->getGravity());
    View* child0 = grid->getChildAt(0);
    ASSERT_NE(nullptr, child0);
    EXPECT_EQ((grid->getWidth() - child0->getWidth()) / 2, child0->getLeft());

    applyGravity(Gravity::LEFT);
    EXPECT_EQ((int) Gravity::LEFT, grid->getGravity());
    child0 = grid->getChildAt(0);
    ASSERT_NE(nullptr, child0);
    EXPECT_EQ(grid->getListPaddingLeft(), child0->getLeft());

    applyGravity(Gravity::RIGHT);
    EXPECT_EQ((int) Gravity::RIGHT, grid->getGravity());
    child0 = grid->getChildAt(0);
    ASSERT_NE(nullptr, child0);
    EXPECT_EQ(grid->getWidth() - grid->getListPaddingRight(), child0->getRight());
}

// The CTS verifyAccessHorizontalSpacing body lives in the fixture
// (verifyHorizontalSpacing above); the two @Test entries drive it.

// CTS testAccessHorizontalSpacing.
TEST_F(GridViewCts, AccessHorizontalSpacing) {
    verifyHorizontalSpacing(View::LAYOUT_DIRECTION_LTR);
}

// CTS testAccessHorizontalSpacingRTL.
TEST_F(GridViewCts, AccessHorizontalSpacingRTL) {
    verifyHorizontalSpacing(View::LAYOUT_DIRECTION_RTL);
}

// CTS testAccessVerticalSpacing.
TEST_F(GridViewCts, AccessVerticalSpacing) {
    GridView* grid = attach(20, [](GridView* g) {
        g->setNumColumns(1);   // the CTS activity grid's XML default
        g->setVerticalSpacing(0);
    });

    EXPECT_EQ(0, grid->getVerticalSpacing());
    View* child0 = grid->getChildAt(0);
    View* child1 = grid->getChildAt(1);
    ASSERT_NE(nullptr, child0);
    ASSERT_NE(nullptr, child1);
    EXPECT_EQ(0, child1->getTop() - child0->getBottom());

    grid->setVerticalSpacing(5);
    relayout();

    EXPECT_EQ(5, grid->getVerticalSpacing());
    child0 = grid->getChildAt(0);
    child1 = grid->getChildAt(1);
    ASSERT_NE(nullptr, child0);
    ASSERT_NE(nullptr, child1);
    EXPECT_EQ(5, child1->getTop() - child0->getBottom());
}

// CTS testAccessStretchMode: with 8 columns and a too-small requested
// column width, the three stretch modes order the row's right edges
// differently (six inequalities).
TEST_F(GridViewCts, AccessStretchMode) {
    const int NUM_COLUMNS = 8;
    GridView* grid = attach(0, [NUM_COLUMNS](GridView* g) {
        g->setColumnWidth(10);
        g->setNumColumns(NUM_COLUMNS);
        g->setHorizontalSpacing(0);
        g->setVerticalSpacing(0);
        g->invalidate();
        g->requestLayout();
    });
    swapAdapter(new FixedCellAdapter(NUM_COLUMNS * 4));

    int childRight[3][3];   // [mode][rightmost, child0, child1]
    const int modes[3] = {GridView::STRETCH_SPACING, GridView::STRETCH_COLUMN_WIDTH,
                          GridView::STRETCH_SPACING_UNIFORM};
    for (int m = 0; m < 3; m++) {
        grid->setColumnWidth(15);
        grid->setStretchMode(modes[m]);
        grid->invalidate();
        grid->requestLayout();
        relayout();
        EXPECT_EQ(modes[m], grid->getStretchMode());
        View* rightmost = grid->getChildAt(NUM_COLUMNS - 1);
        ASSERT_NE(nullptr, rightmost);
        View* child0 = grid->getChildAt(0);
        View* child1 = grid->getChildAt(1);
        ASSERT_NE(nullptr, child0);
        ASSERT_NE(nullptr, child1);
        childRight[m][0] = rightmost->getRight();
        childRight[m][1] = child0->getRight();
        childRight[m][2] = child1->getRight();
    }
    const int STRETCH_SPACING = 0, STRETCH_COLUMN_WIDTH = 1, STRETCH_SPACING_UNIFORM = 2;
    const int INDEX_RIGHTMOST = 0, INDEX_0 = 1, INDEX_1 = 2;
    EXPECT_GT(childRight[STRETCH_SPACING][INDEX_RIGHTMOST],
              childRight[STRETCH_COLUMN_WIDTH][INDEX_RIGHTMOST]);
    EXPECT_GT(childRight[STRETCH_SPACING][INDEX_RIGHTMOST],
              childRight[STRETCH_SPACING_UNIFORM][INDEX_RIGHTMOST]);
    EXPECT_EQ(childRight[STRETCH_SPACING][INDEX_0],
              childRight[STRETCH_COLUMN_WIDTH][INDEX_0]);
    EXPECT_LT(childRight[STRETCH_SPACING][INDEX_0],
              childRight[STRETCH_SPACING_UNIFORM][INDEX_0]);
    EXPECT_GT(childRight[STRETCH_SPACING][INDEX_1],
              childRight[STRETCH_COLUMN_WIDTH][INDEX_1]);
    EXPECT_LT(childRight[STRETCH_SPACING][INDEX_1],
              childRight[STRETCH_SPACING_UNIFORM][INDEX_1]);
}

// CTS testSetNumColumns: 10 columns lay 0 and 9 in one row; 9 columns put
// 9 one row below 0; 1 column stacks everything at the padded left.
TEST_F(GridViewCts, SetNumColumns) {
    GridView* grid = attach(30, [](GridView* g) {
        g->setHorizontalSpacing(0);
        g->setVerticalSpacing(0);
        g->setNumColumns(10);
    });

    View* child0 = grid->getChildAt(0);
    View* child9 = grid->getChildAt(9);
    ASSERT_NE(nullptr, child0);
    ASSERT_NE(nullptr, child9);
    EXPECT_EQ(child0->getBottom(), child9->getBottom());

    grid->setNumColumns(9);
    relayout();
    child0 = grid->getChildAt(0);
    child9 = grid->getChildAt(9);
    ASSERT_NE(nullptr, child0);
    ASSERT_NE(nullptr, child9);
    EXPECT_EQ(child0->getBottom(), child9->getTop());
    EXPECT_EQ(child0->getLeft(), child9->getLeft());

    grid->setNumColumns(1);
    relayout();
    for (size_t i = 0; i < grid->getChildCount(); i++) {
        View* child = grid->getChildAt(i);
        ASSERT_NE(nullptr, child);
        EXPECT_EQ(0, child->getLeft() - grid->getListPaddingLeft());
    }
}

// CTS testDefaultNumColumns.
TEST_F(GridViewCts, DefaultNumColumns) {
    GridView gridView(mCtx);
    EXPECT_EQ(GridView::AUTO_FIT, gridView.getNumColumns());
}

// CTS testGetNumColumns: setNumColumns(0) floors at one column.
TEST_F(GridViewCts, GetNumColumns) {
    GridView* grid = attach(30, [](GridView* g) { g->setNumColumns(10); });
    EXPECT_EQ(10, grid->getNumColumns());

    grid->setNumColumns(1);
    relayout();
    EXPECT_EQ(1, grid->getNumColumns());

    grid->setNumColumns(0);
    relayout();
    // although setNumColumns(0) was called, the number of columns is 1
    EXPECT_EQ(1, grid->getNumColumns());
}

// CTS testAttachLayoutAnimationParameters.
TEST_F(GridViewCts, AttachLayoutAnimationParameters) {
    MockGridView grid(mCtx);
    ViewGroup::LayoutParams params(320, 480);
    grid.attachLayoutAnimationParametersPublic(nullptr, &params, 1, 2);
    ASSERT_NE(nullptr, params.layoutAnimationParameters);
    EXPECT_EQ(1, params.layoutAnimationParameters->index);
    EXPECT_EQ(2, params.layoutAnimationParameters->count);
}

// CTS testLayoutChildren: a no-data layout pass must not crash.
TEST_F(GridViewCts, LayoutChildren) {
    MockGridView grid(mCtx);
    grid.layoutChildrenPublic();
    SUCCEED();
}

// CTS testOnFocusChanged.
TEST_F(GridViewCts, OnFocusChanged) {
    MockGridView grid(mCtx);

    EXPECT_FALSE(grid.mCalledOnFocusChanged);
    Adapter* adapter = new MockAdapter(10);
    grid.setAdapter(adapter);
    grid.setFocusable(true);
    grid.requestFocus();
    EXPECT_TRUE(grid.mCalledOnFocusChanged);

    grid.mCalledOnFocusChanged = false;
    EXPECT_FALSE(grid.mCalledOnFocusChanged);

    grid.clearFocus();
    EXPECT_TRUE(grid.mCalledOnFocusChanged);

    grid.setAdapter(nullptr);   // caller-owned adapter discipline
    delete adapter;
}

// CTS testAccessColumnWidth: AUTO_FIT with width 0 -> two columns of
// width/2; with INT_MAX -> one full-width column.
TEST_F(GridViewCts, AccessColumnWidth) {
    GridView* grid = attach(10, [](GridView* g) {
        g->setNumColumns(GridView::AUTO_FIT);
        g->setHorizontalSpacing(0);
        g->setVerticalSpacing(0);
        g->setColumnWidth(0);
    });

    // Verify whether column number equals 2.
    EXPECT_EQ(0, grid->getRequestedColumnWidth());
    EXPECT_EQ(grid->getWidth() / 2, grid->getColumnWidth());
    View* child0 = grid->getChildAt(0);
    View* child1 = grid->getChildAt(1);
    View* child2 = grid->getChildAt(2);
    ASSERT_NE(nullptr, child0);
    ASSERT_NE(nullptr, child1);
    ASSERT_NE(nullptr, child2);
    EXPECT_EQ(child0->getBottom(), child1->getBottom());
    EXPECT_EQ(child0->getLeft(), child2->getLeft());

    grid->setNumColumns(GridView::AUTO_FIT);
    grid->setColumnWidth(std::numeric_limits<int>::max());
    relayout();

    EXPECT_EQ(std::numeric_limits<int>::max(), grid->getRequestedColumnWidth());
    EXPECT_EQ(grid->getWidth(), grid->getColumnWidth());
    child0 = grid->getChildAt(0);
    child1 = grid->getChildAt(1);
    ASSERT_NE(nullptr, child0);
    ASSERT_NE(nullptr, child1);
    EXPECT_EQ(child0->getBottom(), child1->getTop());
    EXPECT_EQ(child0->getLeft(), child1->getLeft());
}

// CTS testFullyDetachUnusedViewOnScroll: the special view is fully
// detached (no temporary detach) when it scrolls out, and re-attached
// without another detach when it scrolls back.
TEST_F(GridViewCts, FullyDetachUnusedViewOnScroll) {
    auto* theView = new AttachCountingView(mCtx);
    GridView* grid = attach(0);   // placeholder adapter; rebuilt below
    swapAdapter(new DummyAdapter(1000, {theView}));

    EXPECT_EQ(1, theView->mOnAttachCount);
    EXPECT_EQ(0, theView->mOnDetachCount);

    grid->scrollListBy(grid->getHeight() * 2);
    relayout();
    EXPECT_EQ(nullptr, theView->getParent());
    EXPECT_EQ(1, theView->mOnDetachCount);
    EXPECT_FALSE(theView->isTemporarilyDetached());

    grid->scrollListBy(-grid->getHeight() * 2);
    // listview limits scroll to 1 page which is why we call it twice here.
    grid->scrollListBy(-grid->getHeight() * 2);
    pumpUntil([&] { return theView->getParent() != nullptr; }, 3000);
    EXPECT_NE(nullptr, theView->getParent());
    EXPECT_EQ(2, theView->mOnAttachCount);
    EXPECT_EQ(1, theView->mOnDetachCount);
    EXPECT_FALSE(theView->isTemporarilyDetached());
}

// CTS testFullyDetachUnusedViewOnReLayout: setSelection(800) recycles the
// special view out the same way.
TEST_F(GridViewCts, FullyDetachUnusedViewOnReLayout) {
    auto* theView = new AttachCountingView(mCtx);
    GridView* grid = attach(0);
    swapAdapter(new DummyAdapter(1000, {theView}));

    EXPECT_EQ(1, theView->mOnAttachCount);
    EXPECT_EQ(0, theView->mOnDetachCount);

    grid->setSelection(800);
    relayout();
    EXPECT_EQ(nullptr, theView->getParent());
    EXPECT_EQ(1, theView->mOnDetachCount);
    EXPECT_FALSE(theView->isTemporarilyDetached());

    grid->setSelection(0);
    pumpUntil([&] { return theView->getParent() != nullptr; }, 3000);
    EXPECT_NE(nullptr, theView->getParent());
    EXPECT_EQ(2, theView->mOnAttachCount);
    EXPECT_EQ(1, theView->mOnDetachCount);
    EXPECT_FALSE(theView->isTemporarilyDetached());
}

// CTS testFullyDetachUnusedViewOnScrollForFocus: DPAD_DOWN until the view
// scrolls off (fully detached), then DPAD_UP until it returns.
TEST_F(GridViewCts, FullyDetachUnusedViewOnScrollForFocus) {
    auto* theView = new AttachCountingView(mCtx);
    GridView* grid = attach(0);
    swapAdapter(new DummyAdapter(1000, {theView}));
    focusGrid();
    EXPECT_EQ(1, theView->mOnAttachCount);
    EXPECT_EQ(0, theView->mOnDetachCount);

    int guard = 0;
    while (theView->getParent() != nullptr) {
        // the view should NOT be detached while it is still on screen
        EXPECT_EQ(0, theView->mOnDetachCount);
        sendStageKey(KeyEvent::KEYCODE_DPAD_DOWN);
        if (++guard > 200) break;
    }
    EXPECT_EQ(1, theView->mOnDetachCount);
    EXPECT_FALSE(theView->isTemporarilyDetached());

    guard = 0;
    while (theView->getParent() == nullptr) {
        sendStageKey(KeyEvent::KEYCODE_DPAD_UP);
        if (++guard > 200) break;
    }
    EXPECT_EQ(2, theView->mOnAttachCount);
    EXPECT_EQ(1, theView->mOnDetachCount);
    EXPECT_FALSE(theView->isTemporarilyDetached());
}

// CTS testSmoothScrollByOffset: scroll near the end of 300 items and wait
// for the target position to become visible (the scroll-listener latch
// maps to polling the visible bounds — same observable outcome).
TEST_F(GridViewCts, SmoothScrollByOffset) {
    const int itemCount = 300;
    GridView* grid = attach(itemCount, [](GridView* g) {
        g->setNumColumns(GridView::AUTO_FIT);
        g->setHorizontalSpacing(0);
        g->setVerticalSpacing(0);
        g->setColumnWidth(std::numeric_limits<int>::max());
    });
    EXPECT_EQ(0, grid->getFirstVisiblePosition());

    const int positionToScrollTo = itemCount - 10;
    const int offset = positionToScrollTo - grid->getLastVisiblePosition();
    grid->smoothScrollByOffset(offset);
    const bool result = pumpUntil([&] {
        const int first = grid->getFirstVisiblePosition();
        const int visible = grid->getLastVisiblePosition() - first + 1;
        return positionToScrollTo >= first && positionToScrollTo < first + visible;
    }, 20000);
    EXPECT_TRUE(result) << "Timed out while waiting for the target view to be scrolled "
                        << "into view; first=" << grid->getFirstVisiblePosition()
                        << " last=" << grid->getLastVisiblePosition();
}
