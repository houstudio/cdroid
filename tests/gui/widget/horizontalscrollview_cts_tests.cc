// Port of AOSP CTS HorizontalScrollViewTest
// (cts/tests/tests/widget/src/android/widget/cts/HorizontalScrollViewTest.java,
//  android-12, 34 cases). Mirrors the ScrollView CTS port style
// (widget/horizontalscrollview_cts_tests.cc): the CTS activity's 15x250x100 row becomes
// a code-built horizontal LinearLayout of EXACT-size cells inside a 100x100
// viewport; the Mockito spies become probe views that record the onMeasure
// specs they received.
//
// Not ported:
//  - the seven stretch/edge-effect catch cases (testStretchAtLeft[AndCatch],
//    testStretchAtRight[AndCatch], testRequestDisallowInterceptTouchEventNotCalled,
//    testFlingWhileStretchedLeft/Right): they inject a custom EdgeEffect into
//    the private mEdgeGlowLeft/mEdgeGlowRight fields and drive the API-31
//    over-scroll rubber-banding through drag-and-hold touch synthesis plus
//    setSystemGestureExclusionRects — that harness layer is not ported (same
//    as the ScrollView port).
//  - the addView(..., null) NullPointerException sub-cases of
//    testAddViewWithLayoutParams / testAddViewWithIndexAndLayoutParams: the
//    port's FrameLayout::generateLayoutParams(nullptr) copy-constructs from a
//    null pointer (segfault), not the AOSP NullPointerException — no seam to
//    assert, so they are omitted.
//  - ValueAnimator.getDurationScale/setDurationScale from setup/teardown:
//    irrelevant here (no animator-scale interaction under test).
// (History: the second-direct-child IllegalStateException and the
// past-end IndexOutOfBoundsException were silently swallowed by the port
// until 2026-10-15; the overloads now throw 36-shaped and the addView
// cases assert EXPECT_THROW.)
//
// android-16 delta wave (2026-10-21): the six input-source scroll cases are
// EXECUTABLE (tail section): scrollFromRotaryStretchesLeft/Right +
// scrollFromMouseDoesNotStretchLeft/Right ride the adapted contract the
// ScrollView port established (dispatch consumed / not consumed + the scroll
// stays clamped at the limit); flingLeftWhileStretchedAtLeft /
// flingRightWhileStretchedAtRight arm the REAL edge (rotary into the limit)
// and assert the fling-away-is-not-absorbed outcome. The AOSP
// injected-EdgeEffect observation tail (CaptureOnReleaseEdgeEffect
// isFinished / getDistance / onReleaseCalled, ScrollViewTest.java:1587-1599)
// remains the mEdgeGlowLeft/Right injection gap above.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <widget/horizontalscrollview.h>
#include <widget/linearlayout.h>
#include <widget/textview.h>
#include <widget/edgeeffect.h>
#include <algorithm>
#include <chrono>
#include <functional>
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

// =============================================================================
// android-16 CTS delta wave (HorizontalScrollViewTest.java): the API-31
// stretch family — same classification as the ScrollView side (the STRETCH
// over-scroll mode is not ported; these drive it via dragAndHoldExecute +
// mEdgeGlowLeft/Right injection).
// =============================================================================

#define HSV_STRETCH_SKIP(case_name, note) \
TEST_F(HorizontalScrollViewCts, case_name) { \
    GTEST_SKIP() << "framework gap: the API-31 over-scroll STRETCH mode" \
                    " (View stretch distortion / StretchFilter," \
                    " android-31 HorizontalScrollView.java) is not ported;" \
                    " this case drives it via dragAndHoldExecute +" \
                    " mEdgeGlowLeft/Right injection" note; \
}

HSV_STRETCH_SKIP(flingWhileStretchedLeft, " (fling while left-stretched).")
HSV_STRETCH_SKIP(flingWhileStretchedRight, " (fling while right-stretched).")
HSV_STRETCH_SKIP(stretchAtLeft, ".")
HSV_STRETCH_SKIP(stretchAtRight, ".")
HSV_STRETCH_SKIP(stretchAtLeftAndCatch, " (overscroll past the stretch limit).")
HSV_STRETCH_SKIP(stretchAtRightAndCatch, " (overscroll past the stretch limit).")
HSV_STRETCH_SKIP(surfaceViewStretchAtEnd, " (SurfaceView content stretch).")
HSV_STRETCH_SKIP(surfaceViewStretchAtEndWithScale, " (scaled SurfaceView stretch).")
HSV_STRETCH_SKIP(requestDisallowInterceptTouchEventNotCalled,
                 " (holds a stretched edge while watching"
                 " requestDisallowInterceptTouchEvent).")

// =============================================================================
// The rotary-encoder / mouse scroll family (AOSP scrollFromRotaryStretches* /
// scrollFromMouseDoesNotStretch*, HorizontalScrollViewTest.java:1113-1187)
// and the fling-out-of-stretch pair (flingLeftWhileStretchedAtLeft:1189 /
// flingRightWhileStretchedAtRight:1219). The ACTION_SCROLL events ARE
// portable: MotionEvent::obtain with PointerProperties/PointerCoords, the
// axis chosen by source (AXIS_SCROLL for rotary, AXIS_HSCROLL for mouse) on
// a MOUSE tool pointer - the HSV twin of the ScrollView port's
// createScrollEvent. HSV::onGenericMotionEvent (horizontalscrollview.cc:564)
// distinguishes the sources: SOURCE_CLASS_POINTER reads AXIS_HSCROLL,
// SOURCE_ROTARY_ENCODER reads AXIS_SCROLL, and canOverscroll is false for
// SOURCE_MOUSE (horizontalscrollview.cc:587). What is NOT portable is the
// AOSP observation tail: it swaps a CaptureOnReleaseEdgeEffect into the
// private mEdgeGlowLeft/Right (horizontalscrollview.h:32-33; AOSP 31 keeps
// them public for the CTS) - the same injection gap as the STRETCH family.
// Adapted contract: a rotary event at a scroll limit IS consumed (the edge
// pulls + releases, scroll stays clamped); a mouse event at a limit is NOT
// consumed and the scroll stays put.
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

    MotionEvent* event = createScrollEvent(-2.f, InputDevice::SOURCE_ROTARY_ENCODER);
    EXPECT_TRUE(sv.dispatchGenericMotionEvent(*event));
    delete event;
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

    MotionEvent* event = createScrollEvent(-2.f, InputDevice::SOURCE_MOUSE);
    EXPECT_FALSE(sv.dispatchGenericMotionEvent(*event));
    delete event;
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

    MotionEvent* event = createScrollEvent(2.f, InputDevice::SOURCE_ROTARY_ENCODER);
    EXPECT_TRUE(sv.dispatchGenericMotionEvent(*event));
    delete event;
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

    MotionEvent* event = createScrollEvent(2.f, InputDevice::SOURCE_MOUSE);
    EXPECT_FALSE(sv.dispatchGenericMotionEvent(*event));
    delete event;
    pumpUntilIdle(200);
    EXPECT_EQ(SCROLL_RIGHT, sv.getScrollX());
}

// CTS flingLeftWhileStretchedAtLeft (HorizontalScrollViewTest.java:1189).
// ADAPTED arming: AOSP holds a drag stretch with an injected
// NoReleaseEdgeEffect; the port has no injection seam (private
// mEdgeGlowLeft) and no StretchEdgeUtil drag-hold harness, so the stretch is
// armed through the REAL edge via the rotary dispatch above (pull + release
// -> STATE_RECEDE, isFinished() false until the 600 ms recede settles -
// edgeeffect.cc:174-191) and fling() follows on the same iteration, so the
// fling-while-edge-active branch (horizontalscrollview.cc:1277) is entered
// deterministically. The guarded contract: flinging AWAY from the active
// edge is not absorbed into it (shouldAbsorb sees the negative velocity -
// horizontalscrollview.cc:1313 - and the fling distance dwarfs the edge
// distance) - the scroll departs 0 instead of snapping in place.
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
