// Port of AOSP CTS GridViewTest
// (cts/tests/tests/widget/src/android/widget/cts/GridViewTest.java, android-12).
// Headless: each case builds a private full-screen window holding a code-built
// GridView (the keynav ListScenario idiom — addView, explicit measure/layout,
// pumpUntilIdle), so key events travel the real window pipeline.
//
// Not ported: testConstructorNullContext1/2/3 (the port's widget ctors take
// Context*/AttributeSet* pointers; passing null is UB in C++, not a
// NullPointerException to assert).
#include <gtest/gtest.h>
#include <chrono>
#include <functional>
#include <cdroid.h>
#include <guienvironment.h>
#include "keynav/keysender.h"
#include "R.h"
using namespace cdroid;

namespace {

// CTS MockGridViewAdapter / ImageAdapter / DummyAdapter roles: a plain count
// adapter rendering one TextView per item.
class CountAdapter : public Adapter {
    int mCount;
public:
    explicit CountAdapter(int count) : mCount(count) {}
    int getCount() const override { return mCount; }
    void* getItem(int position) const override { return nullptr; }
    long getItemId(int position) const override { return position; }
    View* getView(int position, View* convertView, ViewGroup* parent) override {
        TextView* tv = dynamic_cast<TextView*>(convertView);
        if (!tv) tv = new TextView(parent->getContext());
        tv->setText("Item " + std::to_string(position));
        tv->setMinHeight(40);   // small fixed cells keep many rows per screen
        return tv;
    }
};

// CTS DummyAdapter: every position renders the SAME view (grid recycling
// visible through one instance's attach/detach bookkeeping).
// CTS DummyAdapter (cts/tests/widget/.../DummyAdapter.java): special views are
// returned as requested, one per leading position; every other position goes
// through normal convertView recycling. The special view has its OWN view type,
// so once its position scrolls away no fill ever requests it again — that is
// what makes it land in the scrap heap unused (and thus fully detached).
class DummyAdapter : public Adapter {
    int mCount;
    std::vector<View*> mSpecialViews;
public:
    DummyAdapter(int count, std::vector<View*> specialViews)
        : mCount(count), mSpecialViews(std::move(specialViews)) {}
    int getCount() const override { return mCount; }
    void* getItem(int position) const override { return nullptr; }
    long getItemId(int position) const override { return 0; }
    int getViewTypeCount() const override { return (int)mSpecialViews.size() + 1; }
    int getItemViewType(int position) const override {
        return position < (int)mSpecialViews.size() ? position : (int)mSpecialViews.size();
    }
    View* getView(int position, View* convertView, ViewGroup* parent) override {
        if (position < (int)mSpecialViews.size()) {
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

// Fixed-size cells (the CTS ImageAdapter role: constant-size items), for the
// stretch-mode geometry whose AOSP assertions compare children laid out at
// known cell widths.
class FixedCellAdapter : public Adapter {
    int mCount;
public:
    explicit FixedCellAdapter(int count) : mCount(count) {}
    int getCount() const override { return mCount; }
    void* getItem(int position) const override { return nullptr; }
    long getItemId(int position) const override { return position; }
    View* getView(int position, View* convertView, ViewGroup* parent) override {
        TextView* tv = dynamic_cast<TextView*>(convertView);
        if (!tv) {
            tv = new TextView(parent->getContext());
            tv->setText(std::to_string(position));
            // CTS's image cells carry fixed 50dp layout params: the child sizes
            // EXACTLY 50 regardless of the (possibly tiny) column width — the
            // geometry the stretch-mode assertions are computed against.
            tv->setLayoutParams(new AbsListView::LayoutParams(50, 50));
        }
        return tv;
    }
};

// CTS MockGridView: exposes the protected faces and flags onFocusChanged.
class MockGridView : public GridView {
public:
    bool mCalledOnFocusChanged = false;
    explicit MockGridView(Context* ctx) : GridView(ctx) {}
    MockGridView(Context* ctx, const AttributeSet* attrs) : GridView(ctx, attrs) {}
    MockGridView(Context* ctx, const AttributeSet* attrs, int defStyle)
        : GridView(ctx, attrs, defStyle) {}
    void attachLayoutAnimationParametersPublic(View* child, AbsListView::LayoutParams* params,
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

// The activity: private full-screen window + one grid, laid out explicitly.
class GridStage {
public:
    // The stage owns what it news: the CountAdapter (AdapterView never
    // frees adapters by contract). Held HERE — not read back through mGrid,
    // whose tree may already be gone by member-destruction time (the
    // harness reaps stray windows after OnTestEnd; touching mGrid then was
    // 244 invalid reads).
    // Everything the stage (or a test through adopt) news as an ADAPTER.
    // Freed only after close(): the detach dispatch reads the live adapter,
    // and the harness reaps stray windows after fixture destruction — a bare
    // delete raced it as 175 invalid reads before the close-first ordering.
    std::vector<Adapter*> mOwnedAdapters;
    ~GridStage() {
        if (mWindow != nullptr) mWindow->close();   // removeWindow + posted delete
        for (Adapter* a : mOwnedAdapters) delete a;
    }
    // A test replacing the stage's adapter adopts its own here (AdapterView
    // never frees adapters by contract).
    void adopt(Adapter* a) { mOwnedAdapters.push_back(a); }
    Window* mWindow = nullptr;
    GridView* mGrid = nullptr;
    int mW = 1080, mH = 800;
    // The window is NOT deleted here: the harness' GuiTestListener removes
    // stray windows at OnTestEnd (the keynav ListScenario ownership idiom).
    GridView* launch(int itemCount, const std::function<void(GridView*)>& configure = nullptr) {
        App& app = App::getInstance();
        mWindow = new Window(&app, 0, 0, -1, -1);
        mGrid = new GridView(&app);
        mOwnedAdapters.push_back(new CountAdapter(itemCount));
        mGrid->setAdapter(mOwnedAdapters.back());
        if (configure) configure(mGrid);
        mWindow->addView(mGrid);
        pumpUntilIdle();
        mW = mWindow->getWidth() > 0 ? mWindow->getWidth() : 1080;
        mH = mWindow->getHeight() > 0 ? mWindow->getHeight() : 800;
        relayout(mGrid);
        return mGrid;
    }
    // AOSP runOnMainAndLayoutSync equivalent: an explicit measure+layout pass
    // (EXACTLY the stage size) followed by one idle pump — deterministic,
    // unlike waiting for the next choreographer frame.
    void relayout(GridView* grid) {
        grid->measure(MeasureSpec::makeMeasureSpec(mW, MeasureSpec::EXACTLY),
                      MeasureSpec::makeMeasureSpec(mH, MeasureSpec::EXACTLY));
        grid->layout(0, 0, mW, mH);
        pumpUntilIdle(30);
    }
    bool pumpFor(const std::function<bool()>& pred, int maxMs = 3000) {
        const auto t0 = std::chrono::steady_clock::now();
        while (!pred()) {
            pumpUntilIdle(50);
            const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                    std::chrono::steady_clock::now() - t0).count();
            if (ms > maxMs) return false;
        }
        return true;
    }
};

}  // namespace

class GridViewCtsTest : public testing::Test {
protected:
    GridStage mStage;
};

// CTS testConstructor: code ctor forms + the AttributeSet form over a real
// layout XML (gridview_layout).
TEST_F(GridViewCtsTest, constructor) {
    App& app = App::getInstance();
    GridView g1(&app);
    GridView g2(&app, nullptr);
    GridView g3(&app, nullptr, 0);
    SUCCEED();

    LayoutInflater* inflater = LayoutInflater::from(&app);
    View* inflated = inflater->inflate(gui_test::R::layout::gridview_layout, nullptr);
    ASSERT_NE(nullptr, inflated);
    EXPECT_NE(nullptr, dynamic_cast<GridView*>(inflated));
    delete inflated;
}

// CTS testAccessAdapter.
TEST_F(GridViewCtsTest, accessAdapter) {
    GridView* grid = mStage.launch(10);
    ASSERT_NE(nullptr, grid->getAdapter());
    EXPECT_EQ(10, grid->getAdapter()->getCount());
    grid->setAdapter(nullptr);
    EXPECT_EQ(nullptr, grid->getAdapter());
}

// CTS testSetSelection: the selected position reads back immediately.
TEST_F(GridViewCtsTest, setSelection) {
    GridView* grid = mStage.launch(10);
    grid->setSelection(0);
    EXPECT_EQ(0, grid->getSelectedItemPosition());
    grid->setSelection(-1);
    EXPECT_EQ(-1, grid->getSelectedItemPosition());
    grid->setSelection(grid->getCount());
    EXPECT_EQ(grid->getCount(), grid->getSelectedItemPosition());
}

// CTS testPressKey: directional walk over the grid, then click via
// KEYCODE_DPAD_CENTER / ENTER (item listener fires exactly once each).
TEST_F(GridViewCtsTest, pressKey) {
    const int NUM_COLUMNS = 3;
    GridView* grid = mStage.launch(16, [NUM_COLUMNS](GridView* g) {
        g->setNumColumns(NUM_COLUMNS);
    });
    grid->requestFocus();
    mStage.pumpFor([&] { return grid->isFocused(); });
    EXPECT_EQ(0, grid->getSelectedItemPosition());

    Window* target = mStage.mWindow;
    EXPECT_TRUE(keynav::sendKey(KeyEvent::KEYCODE_DPAD_RIGHT, 0, target));
    EXPECT_EQ(1, grid->getSelectedItemPosition());
    keynav::sendKey(KeyEvent::KEYCODE_DPAD_LEFT, 0, target);
    EXPECT_EQ(0, grid->getSelectedItemPosition());

    int clicks = 0;
    long clickedId = -1;
    grid->setOnItemClickListener([&](AdapterView&, View&, int, long id) {
        clicks++; clickedId = id;
    });

    keynav::sendKey(KeyEvent::KEYCODE_DPAD_DOWN, 0, target);
    EXPECT_EQ(NUM_COLUMNS, grid->getSelectedItemPosition());
    EXPECT_EQ(0, clicks);

    keynav::sendKey(KeyEvent::KEYCODE_DPAD_CENTER, 0, target);
    EXPECT_EQ(1, clicks);
    EXPECT_EQ((long)NUM_COLUMNS, clickedId);

    keynav::sendKey(KeyEvent::KEYCODE_ENTER, 0, target);
    EXPECT_EQ(2, clicks);
    EXPECT_EQ((long)NUM_COLUMNS, clickedId);
}

// CTS testSetGravity: LEFT/CENTER/RIGHT place the row's first child against
// the padded edges (1 column, zero spacing).
TEST_F(GridViewCtsTest, setGravity) {
    GridView* grid = mStage.launch(4, [](GridView* g) {
        g->setNumColumns(1);
        g->setHorizontalSpacing(0);
        g->setVerticalSpacing(0);
    });
    auto applyGravity = [&](int gravity) {
        grid->setGravity(gravity);
        mStage.relayout(grid);
    };
    View* child0;

    applyGravity(Gravity::CENTER_HORIZONTAL);
    EXPECT_EQ((int)Gravity::CENTER_HORIZONTAL, grid->getGravity());
    child0 = grid->getChildAt(0);
    ASSERT_NE(nullptr, child0);
    EXPECT_EQ((grid->getWidth() - child0->getWidth()) / 2, child0->getLeft());

    applyGravity(Gravity::LEFT);
    EXPECT_EQ((int)Gravity::LEFT, grid->getGravity());
    child0 = grid->getChildAt(0);
    ASSERT_NE(nullptr, child0);
    EXPECT_EQ(grid->getListPaddingLeft(), child0->getLeft());

    applyGravity(Gravity::RIGHT);
    EXPECT_EQ((int)Gravity::RIGHT, grid->getGravity());
    child0 = grid->getChildAt(0);
    ASSERT_NE(nullptr, child0);
    EXPECT_EQ(grid->getWidth() - grid->getListPaddingRight(), child0->getRight());
}

// CTS testAccessHorizontalSpacing (LTR) + testAccessHorizontalSpacingRTL:
// requested/effective spacing round-trips and shows up between the first two
// children, mirrored under RTL.
static void verifyHorizontalSpacing(GridStage& stage, int layoutDirection) {
    GridView* grid = stage.launch(28 * 4, [&](GridView* g) {
        g->setLayoutDirection(layoutDirection);
        g->setStretchMode(GridView::NO_STRETCH);
        g->setNumColumns(28);
        g->setHorizontalSpacing(0);
    });
    EXPECT_EQ(0, grid->getRequestedHorizontalSpacing());
    EXPECT_EQ(0, grid->getHorizontalSpacing());
    View* child0 = grid->getChildAt(0);
    View* child1 = grid->getChildAt(1);
    ASSERT_NE(nullptr, child0);
    ASSERT_NE(nullptr, child1);
    if (layoutDirection == View::LAYOUT_DIRECTION_LTR)
        EXPECT_EQ(0, child1->getLeft() - child0->getRight());
    else
        EXPECT_EQ(0, child0->getLeft() - child1->getRight());

    grid->setHorizontalSpacing(5);
    stage.relayout(grid);
    EXPECT_EQ(5, grid->getRequestedHorizontalSpacing());
    EXPECT_EQ(5, grid->getHorizontalSpacing());
    child0 = grid->getChildAt(0);
    child1 = grid->getChildAt(1);
    if (layoutDirection == View::LAYOUT_DIRECTION_LTR)
        EXPECT_EQ(5, child1->getLeft() - child0->getRight());
    else
        EXPECT_EQ(5, child0->getLeft() - child1->getRight());
}

TEST_F(GridViewCtsTest, accessHorizontalSpacing) {
    verifyHorizontalSpacing(mStage, View::LAYOUT_DIRECTION_LTR);
}

TEST_F(GridViewCtsTest, accessHorizontalSpacingRtl) {
    verifyHorizontalSpacing(mStage, View::LAYOUT_DIRECTION_RTL);
}

// CTS testAccessVerticalSpacing.
TEST_F(GridViewCtsTest, accessVerticalSpacing) {
    GridView* grid = mStage.launch(20, [](GridView* g) {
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
    mStage.relayout(grid);
    EXPECT_EQ(5, grid->getVerticalSpacing());
    child0 = grid->getChildAt(0);
    child1 = grid->getChildAt(1);
    ASSERT_NE(nullptr, child0);
    ASSERT_NE(nullptr, child1);
    EXPECT_EQ(5, child1->getTop() - child0->getBottom());
}

// CTS testAccessStretchMode: with 8 columns and a too-small requested column
// width, the three stretch modes order the row's right edges differently.
TEST_F(GridViewCtsTest, accessStretchMode) {
    const int NUM_COLUMNS = 8;
    GridView* grid = mStage.launch(0, [NUM_COLUMNS](GridView* g) {
        g->setColumnWidth(10);
        g->setNumColumns(NUM_COLUMNS);
        g->setHorizontalSpacing(0);
        g->setVerticalSpacing(0);
    });
    Adapter* stretchAdapter = new FixedCellAdapter(NUM_COLUMNS * 4);
    grid->setAdapter(stretchAdapter);
    mStage.adopt(stretchAdapter);
    mStage.relayout(grid);
    int right[3][3];   // [mode][rightmost,0,1]
    const int modes[3] = {GridView::STRETCH_SPACING, GridView::STRETCH_COLUMN_WIDTH,
                          GridView::STRETCH_SPACING_UNIFORM};
    for (int m = 0; m < 3; m++) {
        grid->setColumnWidth(15);
        grid->setStretchMode(modes[m]);
        mStage.relayout(grid);
        EXPECT_EQ(modes[m], grid->getStretchMode());
        View* rightmost = grid->getChildAt(NUM_COLUMNS - 1);
        ASSERT_NE(nullptr, rightmost);
        View* child0 = grid->getChildAt(0);
        View* child1 = grid->getChildAt(1);
        ASSERT_NE(nullptr, child0);
        ASSERT_NE(nullptr, child1);
        right[m][0] = rightmost->getRight();
        right[m][1] = child0->getRight();
        right[m][2] = child1->getRight();
    }
    EXPECT_GT(right[0][0], right[1][0]);   // SPACING rightmost > COLUMN_WIDTH
    EXPECT_GT(right[0][0], right[2][0]);   // SPACING rightmost > UNIFORM
    EXPECT_EQ(right[0][1], right[1][1]);   // first child identical (SPACING/COLUMN_WIDTH)
    EXPECT_LT(right[0][1], right[2][1]);   // UNIFORM pads the first child
    EXPECT_GT(right[0][2], right[1][2]);
    EXPECT_LT(right[0][2], right[2][2]);
}

// CTS testSetNumColumns: 10 columns lay 0 and 9 in one row; 9 columns put 9
// one row below 0; 1 column stacks everything at the padded left.
TEST_F(GridViewCtsTest, setNumColumns) {
    GridView* grid = mStage.launch(30, [](GridView* g) {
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
    mStage.relayout(grid);
    child0 = grid->getChildAt(0);
    child9 = grid->getChildAt(9);
    ASSERT_NE(nullptr, child0);
    ASSERT_NE(nullptr, child9);
    EXPECT_EQ(child0->getBottom(), child9->getTop());
    EXPECT_EQ(child0->getLeft(), child9->getLeft());

    grid->setNumColumns(1);
    mStage.relayout(grid);
    for (int i = 0; i < (int)grid->getChildCount(); i++) {
        View* child = grid->getChildAt(i);
        ASSERT_NE(nullptr, child);
        EXPECT_EQ(0, child->getLeft() - grid->getListPaddingLeft());
    }
}

// CTS testDefaultNumColumns.
TEST_F(GridViewCtsTest, defaultNumColumns) {
    App& app = App::getInstance();
    GridView grid(&app);
    EXPECT_EQ(GridView::AUTO_FIT, grid.getNumColumns());
}

// CTS testGetNumColumns: setNumColumns(0) floors at one column.
TEST_F(GridViewCtsTest, getNumColumns) {
    GridView* grid = mStage.launch(30, [](GridView* g) { g->setNumColumns(10); });
    EXPECT_EQ(10, grid->getNumColumns());
    grid->setNumColumns(1);
    mStage.relayout(grid);   // getNumColumns reports the laid-out count
    EXPECT_EQ(1, grid->getNumColumns());
    grid->setNumColumns(0);
    mStage.relayout(grid);
    EXPECT_EQ(1, grid->getNumColumns());
}

// CTS testAttachLayoutAnimationParameters.
TEST_F(GridViewCtsTest, attachLayoutAnimationParameters) {
    App& app = App::getInstance();
    MockGridView grid(&app);
    AbsListView::LayoutParams params(320, 480);
    grid.attachLayoutAnimationParametersPublic(nullptr, &params, 1, 2);
    ASSERT_NE(nullptr, params.layoutAnimationParameters);
    EXPECT_EQ(1, params.layoutAnimationParameters->index);
    EXPECT_EQ(2, params.layoutAnimationParameters->count);
}

// CTS testLayoutChildren: a no-data layout pass must not crash.
TEST_F(GridViewCtsTest, layoutChildren) {
    App& app = App::getInstance();
    MockGridView grid(&app);
    grid.layoutChildrenPublic();
    SUCCEED();
}

// CTS testOnFocusChanged.
TEST_F(GridViewCtsTest, onFocusChanged) {
    App& app = App::getInstance();
    MockGridView grid(&app);
    EXPECT_FALSE(grid.mCalledOnFocusChanged);
    Adapter* focusAdapter = new CountAdapter(10);
    grid.setAdapter(focusAdapter);
    mStage.adopt(focusAdapter);
    grid.setFocusable(true);
    grid.requestFocus();
    EXPECT_TRUE(grid.mCalledOnFocusChanged);
    grid.mCalledOnFocusChanged = false;
    grid.clearFocus();
    EXPECT_TRUE(grid.mCalledOnFocusChanged);
}

// CTS testAccessColumnWidth: AUTO_FIT with width 0 → two columns of width/2;
// with MAX_VALUE → one full-width column.
TEST_F(GridViewCtsTest, accessColumnWidth) {
    GridView* grid = mStage.launch(8, [](GridView* g) {
        g->setNumColumns(GridView::AUTO_FIT);
        g->setHorizontalSpacing(0);
        g->setVerticalSpacing(0);
        g->setColumnWidth(0);
    });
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
    mStage.relayout(grid);
    EXPECT_EQ(std::numeric_limits<int>::max(), grid->getRequestedColumnWidth());
    EXPECT_EQ(grid->getWidth(), grid->getColumnWidth());
    child0 = grid->getChildAt(0);
    child1 = grid->getChildAt(1);
    ASSERT_NE(nullptr, child0);
    ASSERT_NE(nullptr, child1);
    EXPECT_EQ(child0->getBottom(), child1->getTop());
    EXPECT_EQ(child0->getLeft(), child1->getLeft());
}

// CTS testFullyDetachUnusedViewOnScroll.
// Root cause of the old DISABLED (10-08 audit): our port had mistranslated
// DummyAdapter as "same view for every position" (36 attach dispatches on the
// first fill). The original returns the special view only at its own position;
// AOSP's temporary detach ALSO nulls mParent (ViewGroup.removeFromArray), the
// differentiator is PFLAG3_TEMPORARY_DETACH via dispatchStart/FinishTemporary-
// Detach — which cdroid's RecycleBin wires exactly like AOSP.
TEST_F(GridViewCtsTest, fullyDetachUnusedViewOnScroll) {
    AttachCountingView* theView = nullptr;
    GridView* grid = mStage.launch(0);   // placeholder stage; rebuild below
    Adapter* scrollAdapter = new DummyAdapter(1000, {theView = new AttachCountingView(&App::getInstance())});
    grid->setAdapter(scrollAdapter);
    mStage.adopt(scrollAdapter);
    mStage.relayout(grid);
    EXPECT_EQ(1, theView->mOnAttachCount);
    EXPECT_EQ(0, theView->mOnDetachCount);

    grid->scrollListBy(grid->getHeight() * 2);
    mStage.relayout(grid);
    EXPECT_EQ(nullptr, theView->getParent());
    EXPECT_EQ(1, theView->mOnDetachCount);
    EXPECT_FALSE(theView->isTemporarilyDetached());

    grid->scrollListBy(-grid->getHeight() * 2);   // one page at a time (AOSP)
    grid->scrollListBy(-grid->getHeight() * 2);
    mStage.pumpFor([&] { return theView->getParent() != nullptr; });
    EXPECT_NE(nullptr, theView->getParent());
    EXPECT_EQ(2, theView->mOnAttachCount);
    EXPECT_EQ(1, theView->mOnDetachCount);
    EXPECT_FALSE(theView->isTemporarilyDetached());
}

// CTS testFullyDetachUnusedViewOnReLayout.
TEST_F(GridViewCtsTest, fullyDetachUnusedViewOnReLayout) {
    AttachCountingView* theView = new AttachCountingView(&App::getInstance());
    GridView* grid = mStage.launch(0);
    Adapter* detachAdapter = new DummyAdapter(1000, {theView});
    grid->setAdapter(detachAdapter);
    mStage.adopt(detachAdapter);
    mStage.relayout(grid);
    EXPECT_EQ(1, theView->mOnAttachCount);
    EXPECT_EQ(0, theView->mOnDetachCount);

    grid->setSelection(800);
    mStage.relayout(grid);
    EXPECT_EQ(nullptr, theView->getParent());
    EXPECT_EQ(1, theView->mOnDetachCount);
    EXPECT_FALSE(theView->isTemporarilyDetached());

    grid->setSelection(0);
    mStage.pumpFor([&] { return theView->getParent() != nullptr; });
    EXPECT_NE(nullptr, theView->getParent());
    EXPECT_EQ(2, theView->mOnAttachCount);
    EXPECT_EQ(1, theView->mOnDetachCount);
}

// CTS testFullyDetachUnusedViewOnScrollForFocus: DPAD_DOWN until the view
// scrolls off (fully detached), then DPAD_UP until it returns.
TEST_F(GridViewCtsTest, fullyDetachUnusedViewOnScrollForFocus) {
    AttachCountingView* theView = new AttachCountingView(&App::getInstance());
    GridView* grid = mStage.launch(0);
    Adapter* detachAdapter = new DummyAdapter(1000, {theView});
    grid->setAdapter(detachAdapter);
    mStage.adopt(detachAdapter);
    mStage.relayout(grid);   // AOSP runOnMainAndDrawSync: setAdapter implies a layout+draw pass
    grid->requestFocus();
    mStage.pumpFor([&] { return grid->isFocused(); });
    EXPECT_EQ(1, theView->mOnAttachCount);

    int guard = 0;
    while (theView->getParent() != nullptr) {
        EXPECT_EQ(0, theView->mOnDetachCount);
        keynav::sendKey(KeyEvent::KEYCODE_DPAD_DOWN, 0, mStage.mWindow);
        pumpUntilIdle(30);
        if (++guard > 100) break;
    }
    EXPECT_EQ(1, theView->mOnDetachCount);
    EXPECT_FALSE(theView->isTemporarilyDetached());

    guard = 0;
    while (theView->getParent() == nullptr) {
        keynav::sendKey(KeyEvent::KEYCODE_DPAD_UP, 0, mStage.mWindow);
        pumpUntilIdle(30);
        if (++guard > 100) break;
    }
    EXPECT_EQ(2, theView->mOnAttachCount);
    EXPECT_EQ(1, theView->mOnDetachCount);
    EXPECT_FALSE(theView->isTemporarilyDetached());
}

// CTS testSmoothScrollByOffset: scroll near the end of 300 items and wait for
// the target position to become visible (scroll-listener driven).
TEST_F(GridViewCtsTest, smoothScrollByOffset) {
    const int itemCount = 300;
    // CTS uses MockGridViewAdapter (wrap-sized TextViews) — NOT fixed cells:
    // an exactly-full last screen makes the first scrollBy legitimately 0.
    GridView* grid = mStage.launch(itemCount, [](GridView* g) {
        g->setNumColumns(GridView::AUTO_FIT);
        g->setHorizontalSpacing(0);
        g->setVerticalSpacing(0);
        g->setColumnWidth(std::numeric_limits<int>::max());
    });
    EXPECT_EQ(0, grid->getFirstVisiblePosition());

    const int positionToScrollTo = itemCount - 10;
    const int offset = positionToScrollTo - grid->getLastVisiblePosition();
    grid->smoothScrollByOffset(offset);
    // AOSP waits on a scroll-listener latch; the port polls the visible
    // bounds directly (same observable outcome).
    const bool ok = mStage.pumpFor([&] {
        const int first = grid->getFirstVisiblePosition();
        const int visible = grid->getLastVisiblePosition() - first + 1;
        return positionToScrollTo >= first && positionToScrollTo < first + visible;
    }, 20000);
    EXPECT_TRUE(ok) << "target never scrolled into view; first="
                    << grid->getFirstVisiblePosition()
                    << " last=" << grid->getLastVisiblePosition()
                    << " offsetWas=" << offset;
}
