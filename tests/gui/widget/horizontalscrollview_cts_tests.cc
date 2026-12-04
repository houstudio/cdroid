// Port of AOSP CTS HorizontalScrollViewTest
// (cts/tests/tests/widget/src/android/widget/cts/HorizontalScrollViewTest.java,
//  android-12, 34 cases). Mirrors the ScrollView CTS port style
// (widget/horizontalscrollview_cts_tests.cc): the CTS activity's 15x250x100 row becomes
// a code-built horizontal LinearLayout of EXACT-size cells inside a 100x100
// viewport; the Mockito spies become probe views that record the onMeasure
// specs they received.
//
// Not ported:
//  - the two SurfaceView stretch/screenshot cases, which require a separate
//    SurfaceView compositor and screenshot verification.
//  - the addView(..., null) NullPointerException sub-cases of
//    testAddViewWithLayoutParams / testAddViewWithIndexAndLayoutParams: the
//    port's FrameLayout::generateLayoutParams(nullptr) copy-constructs from a
//    null pointer (segfault), not the AOSP NullPointerException — no seam to
//    assert, so they are omitted.
// (History: the second-direct-child IllegalStateException and the
// past-end IndexOutOfBoundsException were silently swallowed by the port
// until 2026-10-15; the overloads now throw 36-shaped and the addView
// cases assert EXPECT_THROW.)
//
// The stretch cases below use the Android 36 CTS geometry and synthesize the
// StretchEdgeUtil touch sequences through an attached parent view tree.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <widget/horizontalscrollview.h>
#include <widget/linearlayout.h>
#include <widget/textview.h>
#include <widget/edgeeffect.h>
#include <animation/valueanimator.h>
#include <algorithm>
#include <chrono>
#include <functional>
#include <memory>
#include <stdexcept>
#include <utility>
#include <guienvironment.h>
using namespace cdroid;

namespace {

constexpr int ITEM_WIDTH  = 250;
constexpr int ITEM_HEIGHT = 100;
constexpr int ITEM_COUNT  = 15;
constexpr int PAGE_WIDTH  = 100;
constexpr int PAGE_HEIGHT = 100;
constexpr int SCROLL_RIGHT = ITEM_WIDTH * ITEM_COUNT - PAGE_WIDTH;  // 3650

// CTS MyView with the Mockito-spy role merged: records the last onMeasure
// specs when mDesiredWidth is unset; otherwise measures its desired width
// under AT_MOST/UNSPECIFIED width specs.
class DesiredView : public View {
    int mDesiredWidth = -1;   // -1 == CTS null Integer
public:
    int lastWidthSpec = -1;
    int lastHeightSpec = -1;
    explicit DesiredView(Context* c) : View(c) {}
    void setDesiredWidth(int desiredWidth) { mDesiredWidth = desiredWidth; }
protected:
    void onMeasure(int widthMeasureSpec, int heightMeasureSpec) override {
        View::onMeasure(widthMeasureSpec, heightMeasureSpec);
        lastWidthSpec = widthMeasureSpec;
        lastHeightSpec = heightMeasureSpec;
        if (mDesiredWidth >= 0) {
            const int mode = MeasureSpec::getMode(widthMeasureSpec);
            const int size = MeasureSpec::getSize(widthMeasureSpec);
            int newWidth = size;
            if (mode == (int)MeasureSpec::AT_MOST) {
                newWidth = std::max(size, mDesiredWidth);
            } else if (mode == (int)MeasureSpec::UNSPECIFIED) {
                newWidth = mDesiredWidth;
            }
            setMeasuredDimension(newWidth, getMeasuredHeight());
        }
    }
};

// The CTS activity's content: EXACT-size cells (a bare View measures its
// minimum — 0 — under UNSPECIFIED, which would leave nothing to scroll).
class FixedView : public View {
    int mW, mH;
public:
    FixedView(Context* c, int w, int h) : View(c), mW(w), mH(h) {
        setLayoutParams(new ViewGroup::LayoutParams(w, h));
    }
protected:
    void onMeasure(int ws, int hs) override {
        setMeasuredDimension(View::getDefaultSize(mW, ws), View::getDefaultSize(mH, hs));
    }
};

// CTS MyHorizontalScrollView: exposes the protected measurement/scroll faces.
class MockHSV : public HorizontalScrollView {
public:
    explicit MockHSV(Context* c) : HorizontalScrollView(c) {}
    // The view takes ownership of each fresh replacement and deletes it in
    // the HorizontalScrollView destructor; callers retain only borrowed pointers.
    void replaceLeftEdgeEffect(std::unique_ptr<EdgeEffect> effect) {
        delete mEdgeGlowLeft;
        mEdgeGlowLeft = effect.release();
    }
    void replaceRightEdgeEffect(std::unique_ptr<EdgeEffect> effect) {
        delete mEdgeGlowRight;
        mEdgeGlowRight = effect.release();
    }
    void measureChildPublic(View* child, int pw, int ph) {
        measureChild(child, pw, ph);
    }
    void measureChildWithMarginsPublic(View* child, int pw, int wu, int ph, int hu) {
        measureChildWithMargins(child, pw, wu, ph, hu);
    }
    int computeScrollDeltaToGetChildRectOnScreenPublic(const Rect& r) {
        return computeScrollDeltaToGetChildRectOnScreen(r);
    }
    int computeHorizontalScrollRangePublic() {
        return computeHorizontalScrollRange();
    }
    float getLeftFadingEdgeStrengthPublic() {
        return getLeftFadingEdgeStrength();
    }
    float getRightFadingEdgeStrengthPublic() {
        return getRightFadingEdgeStrength();
    }
};

// The activity's custom scroller content: ITEM_COUNT cells of ITEM_WIDTH in
// a horizontal row (total width 3750), none focusable — like the ScrollView
// port, arrowScroll then advances by maxJump steps rather than by focus hops.
static LinearLayout* buildRow(Context* ctx) {
    LinearLayout* row = new LinearLayout(ctx);
    row->setOrientation(LinearLayout::HORIZONTAL);
    for (int i = 0; i < ITEM_COUNT; i++) {
        row->addView(new FixedView(ctx, ITEM_WIDTH, ITEM_HEIGHT),
                     new LinearLayout::LayoutParams(ITEM_WIDTH, ITEM_HEIGHT));
    }
    return row;
}

// Measure/layout with explicit geometry; the optional host window is needed
// by the animated paths (smooth scroll / fling post on-animation callbacks).
static void measureAndLayout(HorizontalScrollView* sv, int w, int h, Window* host = nullptr) {
    if (host) host->addView(sv);
    pumpUntilIdle(100);
    sv->measure(MeasureSpec::makeMeasureSpec(w, MeasureSpec::EXACTLY),
                MeasureSpec::makeMeasureSpec(h, MeasureSpec::EXACTLY));
    sv->layout(0, 0, w, h);
    pumpUntilIdle(50);
}

// The CTS pollingCheck* helpers: pump until the predicate holds.
static bool pumpScroll(HorizontalScrollView* sv, std::function<bool()> done, int maxMs = 5000) {
    const auto t0 = std::chrono::steady_clock::now();
    while (!done()) {
        pumpUntilIdle(50);
        if (std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - t0).count() > maxMs) return false;
    }
    return true;
}

}  // namespace

class HorizontalScrollViewCts : public testing::Test {
protected:
    Context* mCtx = &App::getInstance();
    float mDurationScale = 1.f;
    void SetUp() override {
        mDurationScale = ValueAnimator::getDurationScale();
        ValueAnimator::setDurationScale(1.f);
    }
    void TearDown() override {
        ValueAnimator::setDurationScale(mDurationScale);
    }
};

// CTS testConstructor.
TEST_F(HorizontalScrollViewCts, constructor) {
    HorizontalScrollView s1(mCtx);
    HorizontalScrollView s2(mCtx, nullptr);
    HorizontalScrollView s3(mCtx, nullptr, 0);
    EXPECT_FALSE(s1.isFillViewport());
    EXPECT_TRUE(s1.isSmoothScrollingEnabled());
}

// CTS testGetMaxScrollAmount: half the width.
TEST_F(HorizontalScrollViewCts, getMaxScrollAmount) {
    MockHSV sv(mCtx);
    sv.layout(0, 0, 100, 200);
    EXPECT_EQ((100 - 0) / 2, sv.getMaxScrollAmount());
    sv.layout(0, 0, 150, 100);
    EXPECT_EQ((150 - 0) / 2, sv.getMaxScrollAmount());
}

// CTS testAddView: exactly one direct child; a second throws the 36
// IllegalStateException (std::runtime_error in the port).
TEST_F(HorizontalScrollViewCts, addView) {
    MockHSV sv(mCtx);
    TextView* child0 = new TextView(mCtx);
    sv.addView(child0);
    EXPECT_EQ(child0, sv.getChildAt(0));
    EXPECT_EQ((size_t)1, sv.getChildCount());
    TextView* child1 = new TextView(mCtx);
    EXPECT_THROW(sv.addView(child1), std::runtime_error);  // 36 ISE
    delete child1;
}

// CTS testAddViewWithIndex. Second-child IllegalStateException and the
// past-end IndexOutOfBoundsException now throw 36-shaped (runtime_error /
// out_of_range).
TEST_F(HorizontalScrollViewCts, addViewWithIndex) {
    MockHSV sv(mCtx);
    TextView* child0 = new TextView(mCtx);
    sv.addView(child0, 0);
    EXPECT_EQ(child0, sv.getChildAt(0));
    EXPECT_EQ((size_t)1, sv.getChildCount());

    TextView* child1 = new TextView(mCtx);
    EXPECT_THROW(sv.addView(child1, 1), std::runtime_error);  // 36 ISE
    delete child1;

    sv.removeAllViews();

    sv.addView(child0, -1);
    EXPECT_EQ(child0, sv.getChildAt(0));
    EXPECT_EQ((size_t)1, sv.getChildCount());
    child1 = new TextView(mCtx);
    EXPECT_THROW(sv.addView(child1, -1), std::runtime_error);  // 36 ISE
    delete child1;

    sv.removeAllViews();

    // index 1 on an EMPTY HSV is past the end: 36 throws
    // IndexOutOfBoundsException (addInArray, ViewGroup.java:5424).
    EXPECT_THROW(sv.addView(child0, 1), std::out_of_range);
    delete child0;   // end of its LAST use; teardown detaches only
}

// CTS testAddViewWithLayoutParams. The null-LayoutParams NullPointerException
// sub-case is omitted (the port would dereference null, not throw).
TEST_F(HorizontalScrollViewCts, addViewWithLayoutParams) {
    MockHSV sv(mCtx);
    TextView* child0 = new TextView(mCtx);
    ViewGroup::LayoutParams* lp0 = new ViewGroup::LayoutParams(200, 100);
    sv.addView(child0, lp0);
    delete lp0;   // converted
    EXPECT_EQ(child0, sv.getChildAt(0));
    EXPECT_EQ(200, child0->getLayoutParams()->width);
    EXPECT_EQ(100, child0->getLayoutParams()->height);
    EXPECT_EQ((size_t)1, sv.getChildCount());

    TextView* child1 = new TextView(mCtx);
    ViewGroup::LayoutParams* lp1 = new ViewGroup::LayoutParams(200, 100);
    EXPECT_THROW(sv.addView(child1, lp1), std::runtime_error);  // 36 ISE
    delete lp1;   // the throw leg never consumed it
    delete child1;

    sv.removeAllViews();
    delete child0;   // removeAllViews detaches without deleting
}

// CTS testAddViewWithIndexAndLayoutParams. Same divergences as
// testAddViewWithIndex; the null-LayoutParams sub-case omitted.
TEST_F(HorizontalScrollViewCts, addViewWithIndexAndLayoutParams) {
    MockHSV sv(mCtx);
    TextView* child0 = new TextView(mCtx);
    ViewGroup::LayoutParams* lp0 = new ViewGroup::LayoutParams(200, 100);
    sv.addView(child0, 0, lp0);
    delete lp0;   // converted
    EXPECT_EQ(child0, sv.getChildAt(0));
    EXPECT_EQ(200, child0->getLayoutParams()->width);
    EXPECT_EQ(100, child0->getLayoutParams()->height);
    EXPECT_EQ((size_t)1, sv.getChildCount());

    TextView* child1 = new TextView(mCtx);
    ViewGroup::LayoutParams* lp1 = new ViewGroup::LayoutParams(200, 100);
    EXPECT_THROW(sv.addView(child1, 0, lp1), std::runtime_error);  // 36 ISE
    delete lp1;   // never consumed
    delete child1;

    sv.removeAllViews();

    ViewGroup::LayoutParams* lp2 = new ViewGroup::LayoutParams(300, 150);
    sv.addView(child0, -1, lp2);
    delete lp2;   // converted
    EXPECT_EQ(child0, sv.getChildAt(0));
    EXPECT_EQ(300, child0->getLayoutParams()->width);
    EXPECT_EQ(150, child0->getLayoutParams()->height);
    EXPECT_EQ((size_t)1, sv.getChildCount());
    child1 = new TextView(mCtx);
    ViewGroup::LayoutParams* lp3 = new ViewGroup::LayoutParams(200, 100);
    EXPECT_THROW(sv.addView(child1, -1, lp3), std::runtime_error);  // 36 ISE
    delete lp3;   // never consumed
    delete child1;

    sv.removeAllViews();

    // index 1 on an EMPTY HSV is past the end: 36 IndexOutOfBoundsException.
    ViewGroup::LayoutParams* lp4 = new ViewGroup::LayoutParams(200, 100);
    EXPECT_THROW(sv.addView(child0, 1, lp4), std::out_of_range);
    delete lp4;   // never consumed
    delete child0;   // stays parented; teardown detaches only
}
TEST_F(HorizontalScrollViewCts, accessFillViewport) {
    MockHSV sv(mCtx);
    EXPECT_FALSE(sv.isFillViewport());
    sv.layout(0, 0, 100, 100);
    EXPECT_FALSE(sv.isLayoutRequested());

    sv.setFillViewport(false);
    EXPECT_FALSE(sv.isFillViewport());
    EXPECT_FALSE(sv.isLayoutRequested());

    sv.setFillViewport(true);
    EXPECT_TRUE(sv.isFillViewport());
    EXPECT_TRUE(sv.isLayoutRequested());

    sv.layout(0, 0, 100, 100);
    EXPECT_FALSE(sv.isLayoutRequested());

    sv.setFillViewport(false);
    EXPECT_FALSE(sv.isFillViewport());
    EXPECT_TRUE(sv.isLayoutRequested());
}

// CTS testAccessSmoothScrollingEnabled: disabled scrolling is immediate and
// exact; enabled scrolling animates to the same endpoints.
TEST_F(HorizontalScrollViewCts, accessSmoothScrollingEnabled) {
    Window* host = new Window(&App::getInstance(), 0, 0, -1, -1);
    MockHSV sv(mCtx);
    sv.addView(buildRow(mCtx));
    measureAndLayout(&sv, PAGE_WIDTH, PAGE_HEIGHT, host);
    EXPECT_TRUE(sv.isSmoothScrollingEnabled());

    // scroll immediately
    sv.setSmoothScrollingEnabled(false);
    EXPECT_FALSE(sv.isSmoothScrollingEnabled());
    EXPECT_TRUE(sv.fullScroll(View::FOCUS_RIGHT));
    EXPECT_EQ(SCROLL_RIGHT, sv.getScrollX());
    EXPECT_TRUE(sv.fullScroll(View::FOCUS_LEFT));
    EXPECT_EQ(0, sv.getScrollX());

    // smooth scroll
    sv.setSmoothScrollingEnabled(true);
    EXPECT_TRUE(sv.isSmoothScrollingEnabled());
    EXPECT_TRUE(sv.fullScroll(View::FOCUS_RIGHT));
    EXPECT_TRUE(pumpScroll(&sv, [&] { return sv.getScrollX() == SCROLL_RIGHT; }));
    EXPECT_EQ(SCROLL_RIGHT, sv.getScrollX());
    EXPECT_TRUE(sv.fullScroll(View::FOCUS_LEFT));
    EXPECT_TRUE(pumpScroll(&sv, [&] { return sv.getScrollX() == 0; }));
    EXPECT_EQ(0, sv.getScrollX());
}

// CTS testMeasureChild: UNSPECIFIED width spec for the child, so its minimum
// width (30) surfaces; the height spec is the parent's EXACTLY.
TEST_F(HorizontalScrollViewCts, measureChild) {
    MockHSV sv(mCtx);
    DesiredView* child = new DesiredView(mCtx);
    child->setPadding(0, 0, 0, 0);
    child->setMinimumWidth(30);
    child->setLayoutParams(new ViewGroup::LayoutParams(100, 100));
    child->measure(MeasureSpec::makeMeasureSpec(100, MeasureSpec::EXACTLY),
                   MeasureSpec::makeMeasureSpec(100, MeasureSpec::EXACTLY));
    EXPECT_EQ(100, child->getMeasuredHeight());
    EXPECT_EQ(100, child->getMeasuredWidth());

    sv.measureChildPublic(child,
            MeasureSpec::makeMeasureSpec(100, MeasureSpec::EXACTLY),
            MeasureSpec::makeMeasureSpec(100, MeasureSpec::EXACTLY));
    EXPECT_EQ(100, child->getMeasuredHeight());
    EXPECT_EQ(30, child->getMeasuredWidth());
    delete child;
}

// CTS testMeasureChildWithMargins: same, with margin-aware measurement.
TEST_F(HorizontalScrollViewCts, measureChildWithMargins) {
    MockHSV sv(mCtx);
    DesiredView* child = new DesiredView(mCtx);
    child->setPadding(0, 0, 0, 0);
    child->setMinimumWidth(30);
    child->setLayoutParams(new ViewGroup::MarginLayoutParams(100, 100));
    child->measure(MeasureSpec::makeMeasureSpec(100, MeasureSpec::EXACTLY),
                   MeasureSpec::makeMeasureSpec(100, MeasureSpec::EXACTLY));
    EXPECT_EQ(100, child->getMeasuredHeight());
    EXPECT_EQ(100, child->getMeasuredWidth());

    sv.measureChildWithMarginsPublic(child,
            MeasureSpec::makeMeasureSpec(100, MeasureSpec::EXACTLY), 5,
            MeasureSpec::makeMeasureSpec(100, MeasureSpec::EXACTLY), 5);
    EXPECT_EQ(100, child->getMeasuredHeight());
    EXPECT_EQ(30, child->getMeasuredWidth());
    delete child;
}

// CTS testMeasureSpecs (+ padding/margins variants): the child's width spec
// becomes UNSPECIFIED of (parent size - padding - margins - used), the height
// spec follows getChildMeasureSpec exactly. Default child LayoutParams are
// FrameLayout MATCH_PARENT/MATCH_PARENT.
TEST_F(HorizontalScrollViewCts, measureSpecs) {
    MockHSV sv(mCtx);
    DesiredView* child = new DesiredView(mCtx);
    sv.addView(child);
    sv.measureChildPublic(child,
            MeasureSpec::makeMeasureSpec(100, MeasureSpec::EXACTLY),
            MeasureSpec::makeMeasureSpec(150, MeasureSpec::EXACTLY));
    EXPECT_EQ(MeasureSpec::makeMeasureSpec(100, MeasureSpec::UNSPECIFIED), child->lastWidthSpec);
    EXPECT_EQ(MeasureSpec::makeMeasureSpec(150, MeasureSpec::EXACTLY), child->lastHeightSpec);
}

TEST_F(HorizontalScrollViewCts, measureSpecsWithPadding) {
    MockHSV sv(mCtx);
    sv.setPadding(3, 5, 7, 11);
    DesiredView* child = new DesiredView(mCtx);
    sv.addView(child);
    sv.measureChildPublic(child,
            MeasureSpec::makeMeasureSpec(100, MeasureSpec::EXACTLY),
            MeasureSpec::makeMeasureSpec(150, MeasureSpec::EXACTLY));
    EXPECT_EQ(MeasureSpec::makeMeasureSpec(90, MeasureSpec::UNSPECIFIED), child->lastWidthSpec);
    EXPECT_EQ(MeasureSpec::makeMeasureSpec(134, MeasureSpec::EXACTLY), child->lastHeightSpec);
}

TEST_F(HorizontalScrollViewCts, measureSpecsWithMargins) {
    MockHSV sv(mCtx);
    DesiredView* child = new DesiredView(mCtx);
    sv.addView(child);
    sv.measureChildWithMarginsPublic(child,
            MeasureSpec::makeMeasureSpec(100, MeasureSpec::EXACTLY), 15,
            MeasureSpec::makeMeasureSpec(150, MeasureSpec::EXACTLY), 20);
    EXPECT_EQ(MeasureSpec::makeMeasureSpec(85, MeasureSpec::UNSPECIFIED), child->lastWidthSpec);
    EXPECT_EQ(MeasureSpec::makeMeasureSpec(130, MeasureSpec::EXACTLY), child->lastHeightSpec);
}

TEST_F(HorizontalScrollViewCts, measureSpecsWithMarginsAndPadding) {
    MockHSV sv(mCtx);
    sv.setPadding(3, 5, 7, 11);
    DesiredView* child = new DesiredView(mCtx);
    sv.addView(child);
    sv.measureChildWithMarginsPublic(child,
            MeasureSpec::makeMeasureSpec(100, MeasureSpec::EXACTLY), 15,
            MeasureSpec::makeMeasureSpec(150, MeasureSpec::EXACTLY), 20);
    EXPECT_EQ(MeasureSpec::makeMeasureSpec(75, MeasureSpec::UNSPECIFIED), child->lastWidthSpec);
    EXPECT_EQ(MeasureSpec::makeMeasureSpec(114, MeasureSpec::EXACTLY), child->lastHeightSpec);
}

TEST_F(HorizontalScrollViewCts, measureSpecsWithMarginsAndNoHintWidth) {
    MockHSV sv(mCtx);
    DesiredView* child = new DesiredView(mCtx);
    sv.addView(child);
    sv.measureChildWithMarginsPublic(child,
            MeasureSpec::makeMeasureSpec(0, MeasureSpec::UNSPECIFIED), 15,
            MeasureSpec::makeMeasureSpec(150, MeasureSpec::EXACTLY), 20);
    EXPECT_EQ(MeasureSpec::makeMeasureSpec(0, MeasureSpec::UNSPECIFIED), child->lastWidthSpec);
    EXPECT_EQ(MeasureSpec::makeMeasureSpec(130, MeasureSpec::EXACTLY), child->lastHeightSpec);
}

// CTS testFillViewport: the child is stretched to the viewport width.
TEST_F(HorizontalScrollViewCts, fillViewport) {
    MockHSV sv(mCtx);
    sv.setFillViewport(true);
    DesiredView* child = new DesiredView(mCtx);
    child->setLayoutParams(new ViewGroup::LayoutParams(
            ViewGroup::LayoutParams::WRAP_CONTENT,
            ViewGroup::LayoutParams::WRAP_CONTENT));
    sv.addView(child);
    sv.measure(MeasureSpec::makeMeasureSpec(150, MeasureSpec::EXACTLY),
               MeasureSpec::makeMeasureSpec(100, MeasureSpec::EXACTLY));
    EXPECT_EQ(150, child->getMeasuredWidth());
    EXPECT_EQ(100, child->getMeasuredHeight());
    sv.layout(0, 0, 150, 100);
    EXPECT_EQ(0, child->getLeft());
}

// CTS testFillViewportWithScrollViewPadding: padding subtracts first.
TEST_F(HorizontalScrollViewCts, fillViewportWithScrollViewPadding) {
    MockHSV sv(mCtx);
    sv.setFillViewport(true);
    sv.setPadding(3, 10, 5, 7);
    DesiredView* child = new DesiredView(mCtx);
    child->setLayoutParams(new ViewGroup::LayoutParams(10, 10));
    child->setDesiredWidth(30);
    sv.addView(child);
    sv.measure(MeasureSpec::makeMeasureSpec(100, MeasureSpec::EXACTLY),
               MeasureSpec::makeMeasureSpec(150, MeasureSpec::EXACTLY));
    EXPECT_EQ(92, child->getMeasuredWidth());
    EXPECT_EQ(10, child->getMeasuredHeight());
    sv.layout(0, 0, 100, 150);
    EXPECT_EQ(3, child->getLeft());
}

// CTS testFillViewportWithChildMargins: the margin box fills the viewport.
TEST_F(HorizontalScrollViewCts, fillViewportWithChildMargins) {
    MockHSV sv(mCtx);
    sv.setFillViewport(true);
    DesiredView* child = new DesiredView(mCtx);
    FrameLayout::LayoutParams* lp = new FrameLayout::LayoutParams(10, 10);
    lp->leftMargin = 3;
    lp->topMargin = 10;
    lp->rightMargin = 5;
    lp->bottomMargin = 7;
    child->setDesiredWidth(30);
    child->setLayoutParams(lp);
    sv.addView(child);
    sv.measure(MeasureSpec::makeMeasureSpec(100, MeasureSpec::EXACTLY),
               MeasureSpec::makeMeasureSpec(150, MeasureSpec::EXACTLY));
    EXPECT_EQ(92, child->getMeasuredWidth());
    EXPECT_EQ(10, child->getMeasuredHeight());
    sv.layout(0, 0, 100, 150);
    EXPECT_EQ(3, child->getLeft());
}

// CTS testFillViewportWithScrollViewPaddingAlreadyFills: a child wider than
// the viewport is not shrunk; it starts after the left padding.
TEST_F(HorizontalScrollViewCts, fillViewportWithScrollViewPaddingAlreadyFills) {
    MockHSV sv(mCtx);
    sv.setFillViewport(true);
    sv.setPadding(3, 10, 5, 7);
    DesiredView* child = new DesiredView(mCtx);
    child->setDesiredWidth(175);
    sv.addView(child);
    sv.measure(MeasureSpec::makeMeasureSpec(100, MeasureSpec::EXACTLY),
               MeasureSpec::makeMeasureSpec(150, MeasureSpec::EXACTLY));
    EXPECT_EQ(175, child->getMeasuredWidth());
    EXPECT_EQ(133, child->getMeasuredHeight());
    sv.layout(0, 0, 100, 150);
    EXPECT_EQ(3, child->getLeft());
}

// CTS testFillViewportWithChildMarginsAlreadyFills.
TEST_F(HorizontalScrollViewCts, fillViewportWithChildMarginsAlreadyFills) {
    MockHSV sv(mCtx);
    sv.setFillViewport(true);
    DesiredView* child = new DesiredView(mCtx);
    FrameLayout::LayoutParams* lp = new FrameLayout::LayoutParams(
            ViewGroup::LayoutParams::MATCH_PARENT,
            ViewGroup::LayoutParams::WRAP_CONTENT);
    lp->leftMargin = 3;
    lp->topMargin = 10;
    lp->rightMargin = 5;
    lp->bottomMargin = 7;
    child->setLayoutParams(lp);
    child->setDesiredWidth(175);
    sv.addView(child);
    sv.measure(MeasureSpec::makeMeasureSpec(100, MeasureSpec::EXACTLY),
               MeasureSpec::makeMeasureSpec(150, MeasureSpec::EXACTLY));
    EXPECT_EQ(175, child->getMeasuredWidth());
    EXPECT_EQ(133, child->getMeasuredHeight());
    sv.layout(0, 0, 100, 150);
    EXPECT_EQ(3, child->getLeft());
}

// CTS testPageScroll: one viewport per page, false at both ends. Page deltas
// land exactly (HSV pageScroll scrolls by the viewport width).
TEST_F(HorizontalScrollViewCts, pageScroll) {
    Window* host = new Window(&App::getInstance(), 0, 0, -1, -1);
    MockHSV sv(mCtx);
    sv.addView(buildRow(mCtx));
    sv.setSmoothScrollingEnabled(false);
    measureAndLayout(&sv, PAGE_WIDTH, PAGE_HEIGHT, host);
    EXPECT_EQ(0, sv.getScrollX());

    EXPECT_TRUE(sv.pageScroll(View::FOCUS_RIGHT));
    EXPECT_EQ(PAGE_WIDTH, sv.getScrollX());

    sv.scrollTo(SCROLL_RIGHT, PAGE_HEIGHT);
    EXPECT_FALSE(sv.pageScroll(View::FOCUS_RIGHT));
    EXPECT_EQ(SCROLL_RIGHT, sv.getScrollX());

    EXPECT_TRUE(sv.pageScroll(View::FOCUS_LEFT));
    EXPECT_EQ(SCROLL_RIGHT - PAGE_WIDTH, sv.getScrollX());

    sv.scrollTo(0, PAGE_HEIGHT);
    EXPECT_FALSE(sv.pageScroll(View::FOCUS_LEFT));
    EXPECT_EQ(0, sv.getScrollX());
}

// CTS testFullScroll: lands exactly at both content ends, false when there.
TEST_F(HorizontalScrollViewCts, fullScroll) {
    Window* host = new Window(&App::getInstance(), 0, 0, -1, -1);
    MockHSV sv(mCtx);
    sv.addView(buildRow(mCtx));
    sv.setSmoothScrollingEnabled(false);
    measureAndLayout(&sv, PAGE_WIDTH, PAGE_HEIGHT, host);
    EXPECT_EQ(0, sv.getScrollX());

    EXPECT_TRUE(sv.fullScroll(View::FOCUS_RIGHT));
    EXPECT_EQ(SCROLL_RIGHT, sv.getScrollX());

    EXPECT_FALSE(sv.fullScroll(View::FOCUS_RIGHT));
    EXPECT_EQ(SCROLL_RIGHT, sv.getScrollX());

    EXPECT_TRUE(sv.fullScroll(View::FOCUS_LEFT));
    EXPECT_EQ(0, sv.getScrollX());

    EXPECT_FALSE(sv.fullScroll(View::FOCUS_LEFT));
    EXPECT_EQ(0, sv.getScrollX());
}

// CTS testArrowScroll: steps right to the exact end (maxJump = width/2 per
// step over the non-focusable cells), then walks back to exactly 0; false
// beyond the ends. The guard bounds a regression into a failure, not a hang.
TEST_F(HorizontalScrollViewCts, arrowScroll) {
    Window* host = new Window(&App::getInstance(), 0, 0, -1, -1);
    MockHSV sv(mCtx);
    sv.addView(buildRow(mCtx));
    sv.setSmoothScrollingEnabled(false);
    measureAndLayout(&sv, PAGE_WIDTH, PAGE_HEIGHT, host);
    EXPECT_EQ(0, sv.getScrollX());

    int x = sv.getScrollX();
    int guard = 0;
    while (SCROLL_RIGHT != x && guard++ < 400) {
        EXPECT_TRUE(sv.arrowScroll(View::FOCUS_RIGHT));
        EXPECT_LE(x, sv.getScrollX());
        x = sv.getScrollX();
    }
    EXPECT_EQ(SCROLL_RIGHT, x);
    EXPECT_FALSE(sv.arrowScroll(View::FOCUS_RIGHT));
    EXPECT_EQ(SCROLL_RIGHT, sv.getScrollX());

    x = sv.getScrollX();
    while (0 != x && guard++ < 800) {
        EXPECT_TRUE(sv.arrowScroll(View::FOCUS_LEFT));
        EXPECT_GE(x, sv.getScrollX());
        x = sv.getScrollX();
    }
    EXPECT_EQ(0, x);
    EXPECT_FALSE(sv.arrowScroll(View::FOCUS_LEFT));
    EXPECT_EQ(0, sv.getScrollX());
}

// CTS testSmoothScrollBy: animates to the clamped target and back.
TEST_F(HorizontalScrollViewCts, smoothScrollBy) {
    Window* host = new Window(&App::getInstance(), 0, 0, -1, -1);
    MockHSV sv(mCtx);
    sv.addView(buildRow(mCtx));
    measureAndLayout(&sv, PAGE_WIDTH, PAGE_HEIGHT, host);
    EXPECT_EQ(0, sv.getScrollX());
    EXPECT_EQ(0, sv.getScrollY());

    sv.smoothScrollBy(SCROLL_RIGHT, 0);
    EXPECT_TRUE(pumpScroll(&sv, [&] { return sv.getScrollX() == SCROLL_RIGHT; }));
    EXPECT_EQ(SCROLL_RIGHT, sv.getScrollX());
    EXPECT_EQ(0, sv.getScrollY());

    sv.smoothScrollBy(-SCROLL_RIGHT, 0);
    EXPECT_TRUE(pumpScroll(&sv, [&] { return sv.getScrollX() == 0; }));
    EXPECT_EQ(0, sv.getScrollX());
    EXPECT_EQ(0, sv.getScrollY());
}

// CTS testSmoothScrollTo.
TEST_F(HorizontalScrollViewCts, smoothScrollTo) {
    Window* host = new Window(&App::getInstance(), 0, 0, -1, -1);
    MockHSV sv(mCtx);
    sv.addView(buildRow(mCtx));
    measureAndLayout(&sv, PAGE_WIDTH, PAGE_HEIGHT, host);
    EXPECT_EQ(0, sv.getScrollX());
    EXPECT_EQ(0, sv.getScrollY());

    sv.smoothScrollTo(SCROLL_RIGHT, 0);
    EXPECT_TRUE(pumpScroll(&sv, [&] { return sv.getScrollX() == SCROLL_RIGHT; }));
    EXPECT_EQ(SCROLL_RIGHT, sv.getScrollX());
    EXPECT_EQ(0, sv.getScrollY());

    sv.smoothScrollTo(0, 0);
    EXPECT_TRUE(pumpScroll(&sv, [&] { return sv.getScrollX() == 0; }));
    EXPECT_EQ(0, sv.getScrollX());
    EXPECT_EQ(0, sv.getScrollY());
}

// CTS testComputeScrollDeltaToGetChildRectOnScreen: a rect within the fading
// edge needs no delta; one just past it scrolls by the overshoot.
TEST_F(HorizontalScrollViewCts, computeScrollDeltaToGetChildRectOnScreen) {
    MockHSV sv(mCtx);
    sv.setSmoothScrollingEnabled(false);
    sv.addView(buildRow(mCtx));
    measureAndLayout(&sv, PAGE_WIDTH, PAGE_HEIGHT);
    const int edge = sv.getHorizontalFadingEdgeLength();

    // Java Rect(l, t, r, b) -> cdroid Rect(l, t, w, h).
    Rect rect;
    rect.set(0, 0, 0, 0);
    EXPECT_EQ(0, sv.computeScrollDeltaToGetChildRectOnScreenPublic(rect));

    rect.set(edge, 0, PAGE_WIDTH - edge, 0);
    EXPECT_EQ(0, sv.computeScrollDeltaToGetChildRectOnScreenPublic(rect));

    sv.scrollTo(0, 0);
    rect.set(edge + 1, 0, PAGE_WIDTH - edge - 1, 0);
    EXPECT_EQ(edge, sv.computeScrollDeltaToGetChildRectOnScreenPublic(rect));
}

// CTS testComputeHorizontalScrollRange: the range is the content width; an
// empty scroller reports 0 (its un-laid-out viewport width).
TEST_F(HorizontalScrollViewCts, computeHorizontalScrollRange) {
    MockHSV sv(mCtx);
    sv.addView(buildRow(mCtx));
    measureAndLayout(&sv, PAGE_WIDTH, PAGE_HEIGHT);
    EXPECT_GT(sv.getChildCount(), 0);
    EXPECT_EQ(ITEM_WIDTH * ITEM_COUNT, sv.computeHorizontalScrollRangePublic());

    MockHSV empty(mCtx);
    EXPECT_EQ((size_t)0, empty.getChildCount());
    EXPECT_EQ(0, empty.computeHorizontalScrollRangePublic());
}

// CTS testRequestChildFocus: focusing a child scrolls to it (immediate,
// smooth scrolling disabled).
TEST_F(HorizontalScrollViewCts, requestChildFocus) {
    MockHSV sv(mCtx);
    sv.setSmoothScrollingEnabled(false);
    LinearLayout* row = buildRow(mCtx);
    sv.addView(row);
    measureAndLayout(&sv, PAGE_WIDTH, PAGE_HEIGHT);
    View* firstChild = row->getChildAt(0);
    View* lastChild = row->getChildAt(ITEM_COUNT - 1);
    firstChild->requestFocus();

    int scrollX = sv.getScrollX();
    sv.requestChildFocus(lastChild, lastChild);
    // check scrolling to the child which wants focus
    EXPECT_GT(sv.getScrollX(), scrollX);

    scrollX = sv.getScrollX();
    sv.requestChildFocus(firstChild, firstChild);
    // check scrolling to the child which wants focus
    EXPECT_LT(sv.getScrollX(), scrollX);
}

// CTS testRequestChildRectangleOnScreen: a rect already visible is declined;
// a right-edge rect scrolls by ITEM_WIDTH - viewport + fading edge.
TEST_F(HorizontalScrollViewCts, requestChildRectangleOnScreen) {
    MockHSV sv(mCtx);
    sv.setSmoothScrollingEnabled(false);
    LinearLayout* row = buildRow(mCtx);
    sv.addView(row);
    measureAndLayout(&sv, PAGE_WIDTH, PAGE_HEIGHT);
    const int edge = sv.getHorizontalFadingEdgeLength();
    View* child = row->getChildAt(0);

    // Java Rect(0,0,10,10) / (240,90,250,100) -> cdroid (l,t,w,h).
    Rect originalRect;
    originalRect.set(0, 0, 10, 10);
    Rect newRect;
    newRect.set(ITEM_WIDTH - 10, ITEM_HEIGHT - 10, 10, 10);

    EXPECT_FALSE(sv.requestChildRectangleOnScreen(child, originalRect, true));
    EXPECT_EQ(0, sv.getScrollX());
    EXPECT_EQ(0, sv.getScrollY());

    EXPECT_TRUE(sv.requestChildRectangleOnScreen(child, newRect, true));
    EXPECT_EQ(ITEM_WIDTH - sv.getWidth() + edge, sv.getScrollX());
    EXPECT_EQ(0, sv.getScrollY());
}

// CTS testRequestLayout.
TEST_F(HorizontalScrollViewCts, requestLayout) {
    MockHSV sv(mCtx);
    sv.requestLayout();
    EXPECT_TRUE(sv.isLayoutRequested());
}

// CTS testFling: flings right then left (2000 px/s; the CTS converts 2000dp,
// the port test stage is in raw pixels). The CTS also waits for a full stop;
// the direction + movement check is the stable contract (as in the ScrollView
// port).
TEST_F(HorizontalScrollViewCts, fling) {
    Window* host = new Window(&App::getInstance(), 0, 0, -1, -1);
    MockHSV sv(mCtx);
    sv.addView(buildRow(mCtx));
    sv.setSmoothScrollingEnabled(true);
    measureAndLayout(&sv, PAGE_WIDTH, PAGE_HEIGHT, host);
    EXPECT_EQ(0, sv.getScrollX());

    const int velocityX = 2000;
    sv.fling(velocityX);
    EXPECT_TRUE(pumpScroll(&sv, [&] { return sv.getScrollX() > 0; }));

    const int currentX = sv.getScrollX();
    sv.fling(-velocityX);
    EXPECT_TRUE(pumpScroll(&sv, [&] { return sv.getScrollX() < currentX; }));
}

// CTS testScrollTo: X clamps to [0, content - viewport]; Y never moves (HSV
// keeps the vertical scroll at 0 for a viewport-tall child).
TEST_F(HorizontalScrollViewCts, scrollTo) {
    MockHSV sv(mCtx);
    sv.setSmoothScrollingEnabled(false);
    sv.addView(buildRow(mCtx));
    measureAndLayout(&sv, PAGE_WIDTH, PAGE_HEIGHT);

    sv.scrollTo(10, 10);
    EXPECT_EQ(0, sv.getScrollY());
    EXPECT_EQ(10, sv.getScrollX());

    sv.scrollTo(PAGE_WIDTH, PAGE_HEIGHT);
    EXPECT_EQ(0, sv.getScrollY());
    EXPECT_EQ(PAGE_WIDTH, sv.getScrollX());

    sv.scrollTo(SCROLL_RIGHT, 0);
    EXPECT_EQ(0, sv.getScrollY());
    EXPECT_EQ(SCROLL_RIGHT, sv.getScrollX());

    // reach the top and left
    sv.scrollTo(-10, -10);
    EXPECT_EQ(0, sv.getScrollY());
    EXPECT_EQ(0, sv.getScrollX());
}

// CTS testGetHorizontalFadingEdgeStrengths: strengths stay in [0, 1], with or
// without children.
TEST_F(HorizontalScrollViewCts, getHorizontalFadingEdgeStrengths) {
    MockHSV sv(mCtx);
    sv.addView(buildRow(mCtx));
    measureAndLayout(&sv, PAGE_WIDTH, PAGE_HEIGHT);
    EXPECT_GT(sv.getChildCount(), 0);
    EXPECT_LE(sv.getLeftFadingEdgeStrengthPublic(), 1.0f);
    EXPECT_GE(sv.getLeftFadingEdgeStrengthPublic(), 0.0f);
    EXPECT_LE(sv.getRightFadingEdgeStrengthPublic(), 1.0f);
    EXPECT_GE(sv.getRightFadingEdgeStrengthPublic(), 0.0f);

    MockHSV empty(mCtx);
    EXPECT_EQ((size_t)0, empty.getChildCount());
    EXPECT_LE(empty.getLeftFadingEdgeStrengthPublic(), 1.0f);
    EXPECT_GE(empty.getLeftFadingEdgeStrengthPublic(), 0.0f);
    EXPECT_LE(empty.getRightFadingEdgeStrengthPublic(), 1.0f);
    EXPECT_GE(empty.getRightFadingEdgeStrengthPublic(), 0.0f);
}

// CTS testEdgeEffectColors: the accessors round-trip; the default matches a
// fresh EdgeEffect's color.
TEST_F(HorizontalScrollViewCts, edgeEffectColors) {
    MockHSV sv(mCtx);
    const int defaultColor = EdgeEffect(mCtx).getColor();
    EXPECT_EQ(sv.getLeftEdgeEffectColor(), defaultColor);
    EXPECT_EQ(sv.getRightEdgeEffectColor(), defaultColor);

    sv.setEdgeEffectColor(0xFF0000FF);   // Color.BLUE
    EXPECT_EQ(sv.getLeftEdgeEffectColor(), 0xFF0000FF);
    EXPECT_EQ(sv.getRightEdgeEffectColor(), 0xFF0000FF);

    sv.setLeftEdgeEffectColor(0xFFFF0000);   // Color.RED
    EXPECT_EQ(sv.getLeftEdgeEffectColor(), 0xFFFF0000);
    EXPECT_EQ(sv.getRightEdgeEffectColor(), 0xFF0000FF);

    sv.setRightEdgeEffectColor(0xFF00FF00);   // Color.GREEN
    EXPECT_EQ(sv.getLeftEdgeEffectColor(), 0xFFFF0000);
    EXPECT_EQ(sv.getRightEdgeEffectColor(), 0xFF00FF00);
}

namespace {

// Combines CTS NoReleaseEdgeEffect and its release/absorb capture probes.
class StretchEdgeProbe : public EdgeEffect {
public:
    bool pauseRelease = false;
    bool onReleaseCalled = false;
    int absorbVelocity = 0;
    int zeroPullCount = 0;
    int drawCount = 0;

    explicit StretchEdgeProbe(Context* context) : EdgeEffect(context) {}
    float onPullDistance(float delta, float displacement) override {
        if (delta == 0.f) ++zeroPullCount;
        return EdgeEffect::onPullDistance(delta, displacement);
    }
    void onRelease() override {
        onReleaseCalled = true;
        if (!pauseRelease) EdgeEffect::onRelease();
    }
    void onAbsorb(int velocity) override {
        absorbVelocity = velocity;
        EdgeEffect::onAbsorb(velocity);
    }
    bool draw(Canvas& canvas) override {
        ++drawCount;
        return EdgeEffect::draw(canvas);
    }
};

class InterceptProbe : public FrameLayout {
public:
    bool requestDisallowInterceptCalled = false;
    explicit InterceptProbe(Context* context) : FrameLayout(context) {}
    void requestDisallowInterceptTouchEvent(bool disallow) override {
        requestDisallowInterceptCalled = true;
        FrameLayout::requestDisallowInterceptTouchEvent(disallow);
    }
};

constexpr int STRETCH_SIZE = 180;
constexpr int STRETCH_END = 420;

// The content tree owns its children; the fixture detaches and deletes the
// parent, which in turn destroys the scroller and its owned edge probes.
class StretchScene {
public:
    InterceptProbe* parent;
    MockHSV* scroll;
    explicit StretchScene(Context* context) {
        parent = new InterceptProbe(context);
        scroll = new MockHSV(context);
        scroll->setPadding(0, 0, 0, 0);
        LinearLayout* row = new LinearLayout(context);
        row->setOrientation(LinearLayout::HORIZONTAL);
        for (int i = 0; i < 6; ++i) {
            row->addView(new FixedView(context, 100, STRETCH_SIZE),
                    new LinearLayout::LayoutParams(100, STRETCH_SIZE));
        }
        scroll->addView(row);
        parent->addView(scroll, new FrameLayout::LayoutParams(STRETCH_SIZE, STRETCH_SIZE));
        GUIEnvironment::content()->addView(parent,
                new FrameLayout::LayoutParams(STRETCH_SIZE, STRETCH_SIZE));
        pumpFor(50);
        EXPECT_EQ(STRETCH_SIZE, scroll->getWidth());
        EXPECT_EQ(STRETCH_SIZE, scroll->getHeight());
        EXPECT_EQ(600, row->getWidth());
    }
    ~StretchScene() {
        GUIEnvironment::content()->removeView(parent);
        delete parent;
    }
    StretchEdgeProbe* install(Context* context, bool right, bool pauseRelease) {
        std::unique_ptr<StretchEdgeProbe> effect(new StretchEdgeProbe(context));
        effect->pauseRelease = pauseRelease;
        StretchEdgeProbe* probe = effect.get(); // Borrowed until the view is destroyed.
        if (right) scroll->replaceRightEdgeEffect(std::move(effect));
        else scroll->replaceLeftEdgeEffect(std::move(effect));
        if (right) {
            scroll->scrollTo(STRETCH_END, 0);
            EXPECT_EQ(STRETCH_END, scroll->getScrollX());
        }
        return probe;
    }
    void send(int action, float x, nsecs_t downTime, nsecs_t eventTime) {
        MotionEvent* event = MotionEvent::obtain(downTime, eventTime, action,
                x, STRETCH_SIZE / 2.f, 0);
        event->setSource(InputDevice::SOURCE_TOUCHSCREEN);
        EXPECT_TRUE(parent->dispatchTouchEvent(*event));
        event->recycle();
    }
    // StretchEdgeUtil.emulateDragGesture: same timestamps, move count and
    // positions; delivery is synchronous through the actual parent tree.
    void drag(int amount, int durationMs, int moves) {
        const nsecs_t down = SystemClock::uptimeMillis() - durationMs;
        const int center = STRETCH_SIZE / 2;
        send(MotionEvent::ACTION_DOWN, center, down, down);
        for (int i = 0; i < moves; ++i) {
            send(MotionEvent::ACTION_MOVE, center + amount * i / moves,
                    down, down + durationMs * i / moves);
        }
        send(MotionEvent::ACTION_UP, center + amount, down, down + durationMs);
    }
    void dragAndHold(StretchEdgeProbe& effect, int amount,
            const std::function<void()>& beforeDown,
            const std::function<void()>& beforeUp) {
        drag(amount, 160, 20);
        pumpFor(16); // CTS waits for the drag's draw before releasing the edge.
        effect.pauseRelease = false;
        effect.onRelease();
        if (beforeDown) beforeDown();
        const nsecs_t down = SystemClock::uptimeMillis();
        send(MotionEvent::ACTION_DOWN, STRETCH_SIZE / 2, down, down);
        if (beforeUp) beforeUp();
        send(MotionEvent::ACTION_UP, STRETCH_SIZE / 2, down,
                std::max(down + 10, SystemClock::uptimeMillis()));
    }
};

} // namespace

TEST_F(HorizontalScrollViewCts, stretchAtLeft) {
    StretchScene scene(mCtx);
    auto* effect = scene.install(mCtx, false, true);
    scene.drag(300, 160, 20);
    pumpFor(16);
    EXPECT_GT(effect->getDistance(), 0.f);
}

TEST_F(HorizontalScrollViewCts, stretchAtRight) {
    StretchScene scene(mCtx);
    auto* effect = scene.install(mCtx, true, true);
    scene.drag(-300, 160, 20);
    pumpFor(16);
    EXPECT_GT(effect->getDistance(), 0.f);
}

TEST_F(HorizontalScrollViewCts, stretchAtLeftAndCatch) {
    StretchScene scene(mCtx);
    auto* effect = scene.install(mCtx, false, true);
    float start = 0.f, next = 0.f;
    scene.dragAndHold(*effect, 300, nullptr, [&] {
        start = effect->getDistance();
        const int frame = effect->drawCount;
        pumpUntil([&] { return effect->drawCount > frame; }, 250);
        EXPECT_GT(effect->drawCount, frame);
        next = effect->getDistance();
    });
    EXPECT_GT(start, 0.f);
    EXPECT_FLOAT_EQ(start, next);
    EXPECT_GT(effect->zeroPullCount, 0);
}

TEST_F(HorizontalScrollViewCts, stretchAtRightAndCatch) {
    StretchScene scene(mCtx);
    auto* effect = scene.install(mCtx, true, true);
    float start = 0.f, next = 0.f;
    scene.dragAndHold(*effect, -300, nullptr, [&] {
        start = effect->getDistance();
        const int frame = effect->drawCount;
        pumpUntil([&] { return effect->drawCount > frame; }, 250);
        EXPECT_GT(effect->drawCount, frame);
        next = effect->getDistance();
    });
    EXPECT_GT(start, 0.f);
    EXPECT_FLOAT_EQ(start, next);
    EXPECT_GT(effect->zeroPullCount, 0);
}

TEST_F(HorizontalScrollViewCts, requestDisallowInterceptTouchEventNotCalled) {
    StretchScene scene(mCtx);
    auto* effect = scene.install(mCtx, false, true);
    scene.dragAndHold(*effect, 300, [&] {
        EXPECT_TRUE(scene.parent->requestDisallowInterceptCalled);
        scene.parent->requestDisallowInterceptCalled = false;
    }, [&] {
        EXPECT_FALSE(scene.parent->requestDisallowInterceptCalled);
    });
    EXPECT_FALSE(scene.parent->requestDisallowInterceptCalled);
    EXPECT_FALSE(scene.parent->requestDisallowInterceptCalled);
}

TEST_F(HorizontalScrollViewCts, flingWhileStretchedLeft) {
    StretchScene scene(mCtx);
    auto* effect = scene.install(mCtx, false, false);
    scene.drag(300, 16, 4);
    EXPECT_GT(effect->absorbVelocity, 0);
}

TEST_F(HorizontalScrollViewCts, flingWhileStretchedRight) {
    StretchScene scene(mCtx);
    auto* effect = scene.install(mCtx, true, false);
    scene.drag(-300, 16, 4);
    EXPECT_GT(effect->absorbVelocity, 0);
}

TEST_F(HorizontalScrollViewCts, surfaceViewStretchAtEnd) {
    GTEST_SKIP() << "SurfaceView compositor and screenshot verification are unavailable";
}

TEST_F(HorizontalScrollViewCts, surfaceViewStretchAtEndWithScale) {
    GTEST_SKIP() << "SurfaceView compositor and screenshot verification are unavailable";
}

// =============================================================================
// The rotary-encoder / mouse scroll family (AOSP scrollFromRotaryStretches* /
// scrollFromMouseDoesNotStretch*, HorizontalScrollViewTest.java:1113-1187)
// and the fling-out-of-stretch pair. ACTION_SCROLL uses the source-specific
// axis and a mouse tool pointer, as in CTS createScrollEvent.
// =============================================================================

// CTS createScrollEvent (HorizontalScrollViewTest.java:1255).
static MotionEvent* createScrollEvent(float scrollAmount, int source) {
    PointerProperties props;
    props.id = 0;
    props.toolType = MotionEvent::TOOL_TYPE_MOUSE;
    PointerCoords coords;
    const int axis = (source == InputDevice::SOURCE_ROTARY_ENCODER)
            ? MotionEvent::AXIS_SCROLL : MotionEvent::AXIS_HSCROLL;
    coords.setAxisValue(axis, scrollAmount);
    return MotionEvent::obtain(0, 0, MotionEvent::ACTION_SCROLL, 1, &props, &coords,
            0, 0, 0.f, 0.f, 0, 0, source, 0);
}

// CTS scrollFromRotaryStretchesLeft (HorizontalScrollViewTest.java:1113):
// rotary scroll into the left limit stretches the edge (the port consumes
// the event and clamps at 0).
TEST_F(HorizontalScrollViewCts, scrollFromRotaryStretchesLeft) {
    Window* host = new Window(&App::getInstance(), 0, 0, -1, -1);
    MockHSV sv(mCtx);
    sv.addView(buildRow(mCtx));
    measureAndLayout(&sv, PAGE_WIDTH, PAGE_HEIGHT, host);
    EXPECT_EQ(0, sv.getScrollX());
    std::unique_ptr<StretchEdgeProbe> probe(new StretchEdgeProbe(mCtx));
    StretchEdgeProbe* effect = probe.get();
    sv.replaceLeftEdgeEffect(std::move(probe));

    MotionEvent* event = createScrollEvent(-2.f, InputDevice::SOURCE_ROTARY_ENCODER);
    EXPECT_TRUE(sv.dispatchGenericMotionEvent(*event));
    delete event;
    EXPECT_FALSE(effect->isFinished());
    EXPECT_GT(effect->getDistance(), 0.f);
    EXPECT_TRUE(effect->onReleaseCalled);
    pumpUntilIdle(200);
    EXPECT_EQ(0, sv.getScrollX());   // clamped at the left limit
}

// CTS scrollFromMouseDoesNotStretchLeft (HorizontalScrollViewTest.java:1130):
// mouse HSCROLL into the left limit must not stretch (canOverscroll is false
// for SOURCE_MOUSE, horizontalscrollview.cc:587 -> HSV declines the event).
TEST_F(HorizontalScrollViewCts, scrollFromMouseDoesNotStretchLeft) {
    Window* host = new Window(&App::getInstance(), 0, 0, -1, -1);
    MockHSV sv(mCtx);
    sv.addView(buildRow(mCtx));
    measureAndLayout(&sv, PAGE_WIDTH, PAGE_HEIGHT, host);
    EXPECT_EQ(0, sv.getScrollX());
    std::unique_ptr<StretchEdgeProbe> probe(new StretchEdgeProbe(mCtx));
    StretchEdgeProbe* effect = probe.get();
    sv.replaceLeftEdgeEffect(std::move(probe));

    MotionEvent* event = createScrollEvent(-2.f, InputDevice::SOURCE_MOUSE);
    EXPECT_FALSE(sv.dispatchGenericMotionEvent(*event));
    delete event;
    EXPECT_TRUE(effect->isFinished());
    EXPECT_FALSE(effect->onReleaseCalled);
    pumpUntilIdle(200);
    EXPECT_EQ(0, sv.getScrollX());
}

// CTS scrollFromRotaryStretchesRight (HorizontalScrollViewTest.java:1146):
// after scrollToEnd (the CTS's 420 becomes the port's SCROLL_RIGHT), a rotary
// scroll past the right limit stretches the right edge.
TEST_F(HorizontalScrollViewCts, scrollFromRotaryStretchesRight) {
    Window* host = new Window(&App::getInstance(), 0, 0, -1, -1);
    MockHSV sv(mCtx);
    sv.addView(buildRow(mCtx));
    measureAndLayout(&sv, PAGE_WIDTH, PAGE_HEIGHT, host);
    sv.scrollTo(SCROLL_RIGHT, 0);
    pumpUntilIdle(100);
    EXPECT_EQ(SCROLL_RIGHT, sv.getScrollX());   // scrollToEnd
    std::unique_ptr<StretchEdgeProbe> probe(new StretchEdgeProbe(mCtx));
    StretchEdgeProbe* effect = probe.get();
    sv.replaceRightEdgeEffect(std::move(probe));

    MotionEvent* event = createScrollEvent(2.f, InputDevice::SOURCE_ROTARY_ENCODER);
    EXPECT_TRUE(sv.dispatchGenericMotionEvent(*event));
    delete event;
    EXPECT_FALSE(effect->isFinished());
    EXPECT_GT(effect->getDistance(), 0.f);
    EXPECT_TRUE(effect->onReleaseCalled);
    pumpUntilIdle(200);
    EXPECT_EQ(SCROLL_RIGHT, sv.getScrollX());   // clamped at the right limit
}

// CTS scrollFromMouseDoesNotStretchRight (HorizontalScrollViewTest.java:1168,
// including the live end-position check after scrollToEnd).
TEST_F(HorizontalScrollViewCts, scrollFromMouseDoesNotStretchRight) {
    Window* host = new Window(&App::getInstance(), 0, 0, -1, -1);
    MockHSV sv(mCtx);
    sv.addView(buildRow(mCtx));
    measureAndLayout(&sv, PAGE_WIDTH, PAGE_HEIGHT, host);
    sv.scrollTo(SCROLL_RIGHT, 0);
    pumpUntilIdle(100);
    EXPECT_EQ(SCROLL_RIGHT, sv.getScrollX());
    std::unique_ptr<StretchEdgeProbe> probe(new StretchEdgeProbe(mCtx));
    StretchEdgeProbe* effect = probe.get();
    sv.replaceRightEdgeEffect(std::move(probe));

    MotionEvent* event = createScrollEvent(2.f, InputDevice::SOURCE_MOUSE);
    EXPECT_FALSE(sv.dispatchGenericMotionEvent(*event));
    delete event;
    EXPECT_TRUE(effect->isFinished());
    EXPECT_FALSE(effect->onReleaseCalled);
    pumpUntilIdle(200);
    EXPECT_EQ(SCROLL_RIGHT, sv.getScrollX());
}

// Additional rotary-armed fling coverage retained from the existing port.
TEST_F(HorizontalScrollViewCts, flingLeftWhileStretchedAtLeft) {
    Window* host = new Window(&App::getInstance(), 0, 0, -1, -1);
    MockHSV sv(mCtx);
    sv.addView(buildRow(mCtx));
    measureAndLayout(&sv, PAGE_WIDTH, PAGE_HEIGHT, host);

    // Arm the left edge (rotary into the limit) and confirm the hold.
    MotionEvent* event = createScrollEvent(-2.f, InputDevice::SOURCE_ROTARY_ENCODER);
    EXPECT_TRUE(sv.dispatchGenericMotionEvent(*event));
    delete event;
    EXPECT_EQ(0, sv.getScrollX());

    // Fling right, away from the stretched edge: not absorbed - the scroll
    // is still 0 on the same iteration ...
    sv.fling(10000);
    EXPECT_EQ(0, sv.getScrollX());
    // ... then the fling takes over and the scroll departs 0 (the CTS's two
    // PollingCheck.waitFor waits, 1 s each, collapse into the pump guard).
    EXPECT_TRUE(pumpScroll(&sv, [&] { return sv.getScrollX() != 0; }));
    EXPECT_NE(0, sv.getScrollX());
}

// CTS flingRightWhileStretchedAtRight
// (HorizontalScrollViewTest.java:1219; the CTS's live 420 check maps to
// SCROLL_RIGHT). The right twin: arm the right edge at the content end,
// fling left (away from it) - not absorbed, the scroll departs the end.
TEST_F(HorizontalScrollViewCts, flingRightWhileStretchedAtRight) {
    Window* host = new Window(&App::getInstance(), 0, 0, -1, -1);
    MockHSV sv(mCtx);
    sv.addView(buildRow(mCtx));
    measureAndLayout(&sv, PAGE_WIDTH, PAGE_HEIGHT, host);
    sv.scrollTo(SCROLL_RIGHT, 0);
    pumpUntilIdle(100);
    EXPECT_EQ(SCROLL_RIGHT, sv.getScrollX());

    // Arm the right edge (rotary past the end) and confirm the hold.
    MotionEvent* event = createScrollEvent(2.f, InputDevice::SOURCE_ROTARY_ENCODER);
    EXPECT_TRUE(sv.dispatchGenericMotionEvent(*event));
    delete event;
    EXPECT_EQ(SCROLL_RIGHT, sv.getScrollX());

    // Fling left, away from the stretched edge: not absorbed - still at the
    // end on the same iteration ...
    sv.fling(-10000);
    EXPECT_EQ(SCROLL_RIGHT, sv.getScrollX());
    // ... then the fling takes over and the scroll departs the end.
    EXPECT_TRUE(pumpScroll(&sv, [&] { return sv.getScrollX() != SCROLL_RIGHT; }));
    EXPECT_NE(SCROLL_RIGHT, sv.getScrollX());
}

// Android 36 CTS: drag, release, catch, then fling away from each edge.
TEST_F(HorizontalScrollViewCts, flingLeftWhileStretchedAtLeftDrag) {
    StretchScene scene(mCtx);
    auto* effect = scene.install(mCtx, false, true);
    scene.dragAndHold(*effect, 3000, nullptr, [&] {
        EXPECT_NE(0.f, effect->getDistance());
    });
    effect->onReleaseCalled = false;
    EXPECT_EQ(0, scene.scroll->getScrollX());
    scene.scroll->fling(10000);
    EXPECT_FALSE(effect->onReleaseCalled);
    EXPECT_NE(0.f, effect->getDistance());
    EXPECT_EQ(0, scene.scroll->getScrollX());
    EXPECT_TRUE(pumpScroll(scene.scroll, [&] { return effect->getDistance() == 0.f; }, 1000));
    EXPECT_TRUE(pumpScroll(scene.scroll, [&] { return scene.scroll->getScrollX() != 0; }, 1000));
}

TEST_F(HorizontalScrollViewCts, flingRightWhileStretchedAtRightDrag) {
    StretchScene scene(mCtx);
    auto* effect = scene.install(mCtx, true, true);
    EXPECT_EQ(420, scene.scroll->getScrollX());
    scene.dragAndHold(*effect, -3000, nullptr, [&] {
        EXPECT_NE(0.f, effect->getDistance());
    });
    effect->onReleaseCalled = false;
    EXPECT_EQ(420, scene.scroll->getScrollX());
    scene.scroll->fling(-10000);
    EXPECT_FALSE(effect->onReleaseCalled);
    EXPECT_NE(0.f, effect->getDistance());
    EXPECT_EQ(420, scene.scroll->getScrollX());
    EXPECT_TRUE(pumpScroll(scene.scroll, [&] { return effect->getDistance() == 0.f; }, 1000));
    EXPECT_TRUE(pumpScroll(scene.scroll, [&] { return scene.scroll->getScrollX() != 420; }, 1000));
}
