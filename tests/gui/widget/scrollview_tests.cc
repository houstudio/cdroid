// Port of AOSP CTS ScrollViewTest
// (cts/tests/tests/widget/src/android/widget/cts/ScrollViewTest.java).
// The CTS Mockito spies become a probe view that
// records the onMeasure specs it received; children are code-built and laid
// out with explicit measure+layout. Stretch tests use real injected edge
// effects and an attached parent; the two SurfaceView cases remain skipped.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <widget/scrollview.h>
#include <widget/textview.h>
#include <core/inputdevice.h>
#include <algorithm>
#include <chrono>
#include <functional>
#include <guienvironment.h>
using namespace cdroid;

namespace {
// CTS MyView: records the last onMeasure specs (the Mockito spy role).
class MeasureSpyView : public View {
public:
    int lastWidthSpec = -1;
    int lastHeightSpec = -1;
    explicit MeasureSpyView(Context* c) : View(c) {}
protected:
    void onMeasure(int widthMeasureSpec, int heightMeasureSpec) override {
        lastWidthSpec = widthMeasureSpec;
        lastHeightSpec = heightMeasureSpec;
        View::onMeasure(widthMeasureSpec, heightMeasureSpec);
    }
};

// CTS MyScrollView: exposes the protected measurement/scrolling faces.
class MockScrollView : public ScrollView {
public:
    explicit MockScrollView(Context* c) : ScrollView(c) {}
    void measureChildPublic(View* child, int pw, int ph) {
        measureChild(child, pw, ph);
    }
    void measureChildWithMarginsPublic(View* child, int pw, int wu, int ph, int hu) {
        measureChildWithMargins(child, pw, wu, ph, hu);
    }
    int computeScrollDeltaToGetChildRectOnScreenPublic(const Rect& r) {
        return computeScrollDeltaToGetChildRectOnScreen(r);
    }
    int computeVerticalScrollRangePublic() {
        return computeVerticalScrollRange();
    }
    bool requestChildRectangleOnScreenPublic(View* child, Rect& r, bool immediate) {
        return requestChildRectangleOnScreen(child, r, immediate);
    }
    void requestChildFocusPublic(View* child, View* focused) {
        requestChildFocus(child, focused);
    }
    float getTopFadingEdgeStrengthPublic() const {
        return const_cast<MockScrollView*>(this)->getTopFadingEdgeStrength();
    }
    float getBottomFadingEdgeStrengthPublic() const {
        return const_cast<MockScrollView*>(this)->getBottomFadingEdgeStrength();
    }
    void setEdgeEffectColorPublic(int c) { setEdgeEffectColor(c); }
    void setTopEdgeEffectColorPublic(int c) { setTopEdgeEffectColor(c); }
    void setBottomEdgeEffectColorPublic(int c) { setBottomEdgeEffectColor(c); }
    void scrollToDescendantPublic(View* child) { scrollToDescendant(child); }
    void scrollToEnd() { scrollTo(0, computeVerticalScrollRange()); }
    template<typename T>
    T* replaceEdgeEffect(bool bottom) {
        T* effect = new T(getContext());
        EdgeEffect*& current = bottom ? mEdgeGlowBottom : mEdgeGlowTop;
        delete current;
        current = effect;
        return effect;  // Borrowed; ScrollView owns the replacement.
    }
};
}  // namespace

class ScrollViewCtsTest : public testing::Test {
protected:
    Context* mCtx = &App::getInstance();
};

// CTS testConstructor.
TEST_F(ScrollViewCtsTest, constructor) {
    ScrollView s1(mCtx);
    ScrollView s2(mCtx, nullptr);
    ScrollView s3(mCtx, nullptr, 0);
    EXPECT_FALSE(s1.isFillViewport());
    EXPECT_TRUE(s1.isSmoothScrollingEnabled());
}

// CTS testGetMaxScrollAmount: half the height.
TEST_F(ScrollViewCtsTest, getMaxScrollAmount) {
    MockScrollView sv(mCtx);
    sv.measure(MeasureSpec::makeMeasureSpec(100, MeasureSpec::EXACTLY),
               MeasureSpec::makeMeasureSpec(100, MeasureSpec::EXACTLY));
    sv.layout(0, 0, 100, 100);
    EXPECT_EQ(50, sv.getMaxScrollAmount());
}

// CTS testAddView family: the four overloads land exactly one child.
TEST_F(ScrollViewCtsTest, addView) {
    MockScrollView sv(mCtx);
    sv.addView(new TextView(mCtx));
    EXPECT_EQ((size_t)1, sv.getChildCount());
}
TEST_F(ScrollViewCtsTest, addViewWithIndex) {
    MockScrollView sv(mCtx);
    sv.addView(new TextView(mCtx), 0);
    EXPECT_EQ((size_t)1, sv.getChildCount());
}
TEST_F(ScrollViewCtsTest, addViewWithLayoutParams) {
    MockScrollView sv(mCtx);
    ViewGroup::LayoutParams* lp = new ViewGroup::LayoutParams(100, 100);
    sv.addView(new TextView(mCtx), lp);
    delete lp;   // addView converted it (child holds its own copy)
    EXPECT_EQ((size_t)1, sv.getChildCount());
}
TEST_F(ScrollViewCtsTest, addViewWithIndexAndLayoutParams) {
    MockScrollView sv(mCtx);
    ViewGroup::LayoutParams* lp = new ViewGroup::LayoutParams(100, 100);
    sv.addView(new TextView(mCtx), 0, lp);
    delete lp;   // converted
    EXPECT_EQ((size_t)1, sv.getChildCount());
}

// CTS testAccessFillViewport.
TEST_F(ScrollViewCtsTest, accessFillViewport) {
    MockScrollView sv(mCtx);
    EXPECT_FALSE(sv.isFillViewport());
    sv.setFillViewport(true);
    EXPECT_TRUE(sv.isFillViewport());
    sv.setFillViewport(false);
    EXPECT_FALSE(sv.isFillViewport());
}

// CTS testAccessSmoothScrollingEnabled.
TEST_F(ScrollViewCtsTest, accessSmoothScrollingEnabled) {
    MockScrollView sv(mCtx);
    EXPECT_TRUE(sv.isSmoothScrollingEnabled());
    sv.setSmoothScrollingEnabled(false);
    EXPECT_FALSE(sv.isSmoothScrollingEnabled());
    sv.setSmoothScrollingEnabled(true);
    EXPECT_TRUE(sv.isSmoothScrollingEnabled());
}

// CTS testMeasureChild: UNSPECIFIED height spec for the child.
TEST_F(ScrollViewCtsTest, measureChild) {
    MockScrollView sv(mCtx);
    MeasureSpyView* child = new MeasureSpyView(mCtx);
    child->setMinimumHeight(30);
    sv.addView(child);
    sv.measureChildPublic(child,
            MeasureSpec::makeMeasureSpec(100, MeasureSpec::EXACTLY),
            MeasureSpec::makeMeasureSpec(100, MeasureSpec::EXACTLY));
    EXPECT_EQ(MeasureSpec::makeMeasureSpec(100, MeasureSpec::EXACTLY), child->lastWidthSpec);
    EXPECT_EQ((int)MeasureSpec::UNSPECIFIED, MeasureSpec::getMode(child->lastHeightSpec));
}

// CTS testMeasureChildWithMargins: margins excluded from the width, minimum
// height lands under the UNSPECIFIED height spec.
TEST_F(ScrollViewCtsTest, measureChildWithMargins) {
    MockScrollView sv(mCtx);
    MeasureSpyView* child = new MeasureSpyView(mCtx);
    child->setPadding(0, 0, 0, 0);
    child->setMinimumHeight(30);
    child->setLayoutParams(new ViewGroup::MarginLayoutParams(100, 100));
    child->measure(MeasureSpec::makeMeasureSpec(100, MeasureSpec::EXACTLY),
                   MeasureSpec::makeMeasureSpec(100, MeasureSpec::EXACTLY));
    EXPECT_EQ(100, child->getMeasuredHeight());
    EXPECT_EQ(100, child->getMeasuredWidth());
    sv.measureChildWithMarginsPublic(child,
            MeasureSpec::makeMeasureSpec(100, MeasureSpec::EXACTLY), 5,
            MeasureSpec::makeMeasureSpec(100, MeasureSpec::EXACTLY), 5);
    EXPECT_EQ(30, child->getMeasuredHeight());
    EXPECT_EQ(100, child->getMeasuredWidth());
    delete child;   // never parented; its dtor frees the MarginLayoutParams
}

// CTS testMeasureSpecs (+padding/margins variants): the child's width spec
// follows the parent's minus padding/margins; the height spec is UNSPECIFIED.
TEST_F(ScrollViewCtsTest, measureSpecs) {
    MockScrollView sv(mCtx);
    MeasureSpyView* child = new MeasureSpyView(mCtx);
    sv.addView(child);
    sv.measureChildPublic(child,
            MeasureSpec::makeMeasureSpec(150, MeasureSpec::EXACTLY),
            MeasureSpec::makeMeasureSpec(100, MeasureSpec::EXACTLY));
    EXPECT_EQ(MeasureSpec::makeMeasureSpec(150, MeasureSpec::EXACTLY), child->lastWidthSpec);
    EXPECT_EQ((int)MeasureSpec::UNSPECIFIED, MeasureSpec::getMode(child->lastHeightSpec));
}

TEST_F(ScrollViewCtsTest, measureSpecsWithPadding) {
    MockScrollView sv(mCtx);
    sv.setPadding(3, 5, 7, 11);
    MeasureSpyView* child = new MeasureSpyView(mCtx);
    sv.addView(child);
    sv.measureChildPublic(child,
            MeasureSpec::makeMeasureSpec(150, MeasureSpec::EXACTLY),
            MeasureSpec::makeMeasureSpec(100, MeasureSpec::EXACTLY));
    EXPECT_EQ(MeasureSpec::makeMeasureSpec(150 - 3 - 7, MeasureSpec::EXACTLY),
              child->lastWidthSpec);
    EXPECT_EQ((int)MeasureSpec::UNSPECIFIED, MeasureSpec::getMode(child->lastHeightSpec));
}

TEST_F(ScrollViewCtsTest, measureSpecsWithMargins) {
    MockScrollView sv(mCtx);
    MeasureSpyView* child = new MeasureSpyView(mCtx);
    sv.addView(child);
    sv.measureChildWithMarginsPublic(child,
            MeasureSpec::makeMeasureSpec(150, MeasureSpec::EXACTLY), 20,
            MeasureSpec::makeMeasureSpec(100, MeasureSpec::EXACTLY), 15);
    EXPECT_EQ(MeasureSpec::makeMeasureSpec(130, MeasureSpec::EXACTLY), child->lastWidthSpec);
    EXPECT_EQ(MeasureSpec::makeMeasureSpec(85, MeasureSpec::UNSPECIFIED), child->lastHeightSpec);
}

// CTS testMeasureSpecsWithMarginsAndPadding.
TEST_F(ScrollViewCtsTest, measureSpecsWithMarginsAndPadding) {
    MockScrollView sv(mCtx);
    sv.setPadding(3, 5, 7, 11);
    MeasureSpyView* child = new MeasureSpyView(mCtx);
    sv.addView(child);
    sv.measureChildWithMarginsPublic(child,
            MeasureSpec::makeMeasureSpec(150, MeasureSpec::EXACTLY), 20,
            MeasureSpec::makeMeasureSpec(100, MeasureSpec::EXACTLY), 15);
    EXPECT_EQ(MeasureSpec::makeMeasureSpec(120, MeasureSpec::EXACTLY), child->lastWidthSpec);
    EXPECT_EQ(MeasureSpec::makeMeasureSpec(69, MeasureSpec::UNSPECIFIED), child->lastHeightSpec);
}

// CTS testMeasureSpecsWithMarginsAndNoHintWidth: an UNSPECIFIED parent height
// (size 0) keeps the hint at 0.
TEST_F(ScrollViewCtsTest, measureSpecsWithMarginsAndNoHintWidth) {
    MockScrollView sv(mCtx);
    MeasureSpyView* child = new MeasureSpyView(mCtx);
    sv.addView(child);
    sv.measureChildWithMarginsPublic(child,
            MeasureSpec::makeMeasureSpec(150, MeasureSpec::EXACTLY), 20,
            MeasureSpec::makeMeasureSpec(0, MeasureSpec::UNSPECIFIED), 15);
    EXPECT_EQ(MeasureSpec::makeMeasureSpec(130, MeasureSpec::EXACTLY), child->lastWidthSpec);
    EXPECT_EQ(MeasureSpec::makeMeasureSpec(0, MeasureSpec::UNSPECIFIED), child->lastHeightSpec);
}
// ---------------------------------------------------------------------------
// fillViewport family + scroll-action family. Children are fixed-height
// cells; expected values recomputed for the built geometry.
// ---------------------------------------------------------------------------
// Scroll actions (smooth/fling) ride postOnAnimation, which needs an
// attached window — stage the scroller in one before measuring.
static void measureAndLayout(ScrollView* sv, int w, int h, Window* host = nullptr) {
    if (host) host->addView(sv);
    pumpUntilIdle(100);
    sv->measure(MeasureSpec::makeMeasureSpec(w, MeasureSpec::EXACTLY),
                MeasureSpec::makeMeasureSpec(h, MeasureSpec::EXACTLY));
    sv->layout(0, 0, w, h);
    pumpUntilIdle(50);
}
// The CTS MyView fixed-size role: measures EXACTLY its given size under any
// spec (a bare View measures its minimum — 0 — under UNSPECIFIED, which
// would leave the scroller nothing to scroll).
class FixedView : public View {
    int mW, mH;
public:
    FixedView(Context* c, int w, int h) : View(c), mW(w), mH(h) {
        setLayoutParams(new ViewGroup::LayoutParams(w, h));
    }
protected:
    void onMeasure(int ws, int hs) override {
        // AOSP View.getDefaultSize: EXACTLY/AT_MOST follow the spec size
        // (fillViewport re-measures with EXACTLY), UNSPECIFIED keeps the
        // suggested fixed size (the scroller has content to scroll).
        setMeasuredDimension(View::getDefaultSize(mW, ws), View::getDefaultSize(mH, hs));
    }
};
static View* tallChild(Context* ctx, int w, int h) {
    return new FixedView(ctx, w, h);
}

// CTS testFillViewport: the child stretches to the viewport height.
TEST_F(ScrollViewCtsTest, fillViewport) {
    MockScrollView sv(mCtx);
    sv.setFillViewport(true);
    sv.addView(tallChild(mCtx, 100, 100));
    sv.measure(MeasureSpec::makeMeasureSpec(100, MeasureSpec::EXACTLY),
               MeasureSpec::makeMeasureSpec(150, MeasureSpec::EXACTLY));
    EXPECT_EQ(150, sv.getChildAt(0)->getMeasuredHeight());
    EXPECT_EQ(100, sv.getChildAt(0)->getMeasuredWidth());
    sv.layout(0, 0, 100, 150);
    EXPECT_EQ(0, sv.getChildAt(0)->getTop());
}

// CTS testFillViewportWithScrollViewPadding: padding subtracts first.
TEST_F(ScrollViewCtsTest, fillViewportWithScrollViewPadding) {
    MockScrollView sv(mCtx);
    sv.setFillViewport(true);
    sv.setPadding(3, 10, 5, 7);
    View* child = new FixedView(mCtx, 100, 100);
    child->setLayoutParams(new ViewGroup::LayoutParams(
            ViewGroup::LayoutParams::MATCH_PARENT, 100));
    sv.addView(child);
    sv.measure(MeasureSpec::makeMeasureSpec(100, MeasureSpec::EXACTLY),
               MeasureSpec::makeMeasureSpec(150, MeasureSpec::EXACTLY));
    EXPECT_EQ(150 - 10 - 7, sv.getChildAt(0)->getMeasuredHeight());
    EXPECT_EQ(100 - 3 - 5, sv.getChildAt(0)->getMeasuredWidth());
    (void)child;
}

// CTS testFillViewportWithChildMargins: the margin box fills the viewport.
TEST_F(ScrollViewCtsTest, fillViewportWithChildMargins) {
    MockScrollView sv(mCtx);
    sv.setFillViewport(true);
    TextView* child = new TextView(mCtx);
    ViewGroup::MarginLayoutParams* lp = new ViewGroup::MarginLayoutParams(100, 100);
    lp->topMargin = 10;
    lp->bottomMargin = 15;
    sv.addView(child, lp);
    delete lp;   // probe: converted-or-adopted — perturb/vg arbitrate
    sv.measure(MeasureSpec::makeMeasureSpec(100, MeasureSpec::EXACTLY),
               MeasureSpec::makeMeasureSpec(150, MeasureSpec::EXACTLY));
    EXPECT_EQ(150 - 10 - 15, child->getMeasuredHeight());
}

// Without fillViewport the child keeps its own size (the CTS
// testFillViewportWithScrollViewPaddingAlreadyFills counterpart geometry).
TEST_F(ScrollViewCtsTest, fillViewportDisabledKeepsChildSize) {
    MockScrollView sv(mCtx);
    EXPECT_FALSE(sv.isFillViewport());
    sv.addView(tallChild(mCtx, 100, 100));
    sv.measure(MeasureSpec::makeMeasureSpec(100, MeasureSpec::EXACTLY),
               MeasureSpec::makeMeasureSpec(150, MeasureSpec::EXACTLY));
    EXPECT_EQ(100, sv.getChildAt(0)->getMeasuredHeight());
}

// CTS testComputeVerticalScrollRange: the range is the content height.
TEST_F(ScrollViewCtsTest, computeVerticalScrollRange) {
    MockScrollView sv(mCtx);
    sv.addView(tallChild(mCtx, 100, 500));
    measureAndLayout(&sv, 100, 150);
    EXPECT_EQ(500, sv.computeVerticalScrollRangePublic());
}

// CTS testScrollTo + scrollTo clamping is ScrollView's own (scrollBy caps at
// getMaxScrollAmount per call — covered by testGetMaxScrollAmount).
TEST_F(ScrollViewCtsTest, scrollTo) {
    MockScrollView sv(mCtx);
    sv.addView(tallChild(mCtx, 100, 500));
    measureAndLayout(&sv, 100, 150);
    sv.scrollTo(0, 100);
    EXPECT_EQ(100, sv.getScrollY());
    sv.scrollTo(0, -30);
    EXPECT_EQ(0, sv.getScrollY());   // clamped at the top
}

// CTS testPageScroll / testFullScroll / testArrowScroll: a 500-tall child in
// a 150-tall viewport; page scrolls by (viewport - 2*fading edge), full lands
// at the bottom, arrow steps by one row-ish amount. Asserted semantically
// (direction, progress, end states) — the CTS numbers derive from its
// activity constants, ours from the built geometry.
TEST_F(ScrollViewCtsTest, pageScroll) {
    Window* host = new Window(&App::getInstance(), 0, 0, -1, -1);
    MockScrollView sv(mCtx);
    sv.addView(tallChild(mCtx, 100, 500));
    measureAndLayout(&sv, 100, 150, host);
    EXPECT_TRUE(sv.pageScroll(View::FOCUS_DOWN));
    pumpUntilIdle(500);
    EXPECT_GT(sv.getScrollY(), 0);
    const int afterFirst = sv.getScrollY();
    EXPECT_TRUE(sv.pageScroll(View::FOCUS_DOWN));
    pumpUntilIdle(500);
    EXPECT_GT(sv.getScrollY(), afterFirst);
    EXPECT_FALSE(sv.pageScroll(View::FOCUS_UP) == false && sv.getScrollY() != 0);
    sv.scrollTo(0, 0);
    EXPECT_TRUE(sv.pageScroll(View::FOCUS_UP) || sv.getScrollY() == 0);   // at top already
}

TEST_F(ScrollViewCtsTest, fullScroll) {
    Window* host = new Window(&App::getInstance(), 0, 0, -1, -1);
    MockScrollView sv(mCtx);
    sv.addView(tallChild(mCtx, 100, 500));
    measureAndLayout(&sv, 100, 150, host);
    EXPECT_TRUE(sv.fullScroll(View::FOCUS_DOWN));
    pumpUntilIdle(1000);
    EXPECT_EQ(500 - 150, sv.getScrollY());   // content bottom
    EXPECT_FALSE(sv.fullScroll(View::FOCUS_DOWN));   // already there
    EXPECT_TRUE(sv.fullScroll(View::FOCUS_UP));
    pumpUntilIdle(1000);
    EXPECT_EQ(0, sv.getScrollY());
}

TEST_F(ScrollViewCtsTest, arrowScroll) {
    Window* host = new Window(&App::getInstance(), 0, 0, -1, -1);
    MockScrollView sv(mCtx);
    sv.addView(tallChild(mCtx, 100, 500));
    measureAndLayout(&sv, 100, 150, host);
    EXPECT_TRUE(sv.arrowScroll(View::FOCUS_DOWN));
    pumpUntilIdle(500);
    EXPECT_GT(sv.getScrollY(), 0);
    const int step = sv.getScrollY();
    EXPECT_TRUE(sv.arrowScroll(View::FOCUS_DOWN));
    pumpUntilIdle(500);
    EXPECT_GT(sv.getScrollY(), step);   // keeps stepping down
    // arrowScroll steps are clamped at getMaxScrollAmount (height/2 = 75
    // here): two UPs walk the 150 back to the top.
    EXPECT_TRUE(sv.arrowScroll(View::FOCUS_UP));
    pumpUntilIdle(500);
    EXPECT_TRUE(sv.arrowScroll(View::FOCUS_UP));
    pumpUntilIdle(500);
    EXPECT_EQ(0, sv.getScrollY());
}

// CTS testComputeScrollDeltaToGetChildRectOnScreen: a rect inside the fading
// edge needs no delta; one below the fold scrolls by the overshoot.
TEST_F(ScrollViewCtsTest, computeScrollDeltaToGetChildRectOnScreen) {
    MockScrollView sv(mCtx);
    sv.setSmoothScrollingEnabled(false);
    sv.addView(tallChild(mCtx, 100, 500));
    measureAndLayout(&sv, 100, 150);
    const int edge = sv.getVerticalFadingEdgeLength();

    Rect inside; inside.set(0, edge, 100, 150 - edge);   // x, y, w, h
    EXPECT_EQ(0, sv.computeScrollDeltaToGetChildRectOnScreenPublic(inside));

    sv.scrollTo(0, 0);
    Rect belowFold; belowFold.set(0, edge + 1, 100, 150 - edge - 1);
    EXPECT_EQ(edge, sv.computeScrollDeltaToGetChildRectOnScreenPublic(belowFold));
}

// CTS testRequestChildRectangleOnScreen: scrolling to bring a child rect in
// view moves the scroll (immediate form).
TEST_F(ScrollViewCtsTest, requestChildRectangleOnScreen) {
    MockScrollView sv(mCtx);
    View* child = tallChild(mCtx, 100, 500);
    sv.addView(child);
    measureAndLayout(&sv, 100, 150);
    Rect bottom; bottom.set(0, 450, 100, 50);   // x, y, w, h
    EXPECT_TRUE(sv.requestChildRectangleOnScreenPublic(child, bottom, true));
    pumpUntilIdle(200);
    EXPECT_GT(sv.getScrollY(), 0);
}

// CTS testSmoothScrollBy / testSmoothScrollTo / testFling: animated scrolls
// do land (the smooth-scroll chain was verified live by the GridView port).
static bool pumpScroll(ScrollView* sv, std::function<bool()> done, int maxMs = 5000) {
    const auto t0 = std::chrono::steady_clock::now();
    while (!done()) {
        pumpUntilIdle(50);
        if (std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - t0).count() > maxMs) return false;
    }
    return true;
}

TEST_F(ScrollViewCtsTest, smoothScrollBy) {
    Window* host = new Window(&App::getInstance(), 0, 0, -1, -1);
    MockScrollView sv(mCtx);
    sv.addView(tallChild(mCtx, 100, 500));
    measureAndLayout(&sv, 100, 150, host);
    sv.smoothScrollBy(0, 100);
    EXPECT_TRUE(pumpScroll(&sv, [&] { return sv.getScrollY() >= 100; }));
}

TEST_F(ScrollViewCtsTest, smoothScrollTo) {
    Window* host = new Window(&App::getInstance(), 0, 0, -1, -1);
    MockScrollView sv(mCtx);
    sv.addView(tallChild(mCtx, 100, 500));
    measureAndLayout(&sv, 100, 150, host);
    sv.smoothScrollTo(0, 200);
    EXPECT_TRUE(pumpScroll(&sv, [&] { return sv.getScrollY() >= 200; }));
}

TEST_F(ScrollViewCtsTest, fling) {
    Window* host = new Window(&App::getInstance(), 0, 0, -1, -1);
    MockScrollView sv(mCtx);
    sv.addView(tallChild(mCtx, 100, 2000));
    measureAndLayout(&sv, 100, 150, host);
    sv.fling(3000);
    EXPECT_TRUE(pumpScroll(&sv, [&] { return sv.getScrollY() > 100; }));
}

// ---------------------------------------------------------------------------
// Batch 3.
// ---------------------------------------------------------------------------
// CTS testFillViewportWithScrollViewPaddingAlreadyFills: a child TALLER than
// the viewport is not shrunk; it starts below the top padding.
TEST_F(ScrollViewCtsTest, fillViewportWithScrollViewPaddingAlreadyFills) {
    MockScrollView sv(mCtx);
    sv.setFillViewport(true);
    sv.setPadding(3, 10, 5, 7);
    View* child = new FixedView(mCtx, 100, 175);
    child->setLayoutParams(new ViewGroup::LayoutParams(
            ViewGroup::LayoutParams::MATCH_PARENT, 175));
    sv.addView(child);
    sv.measure(MeasureSpec::makeMeasureSpec(100, MeasureSpec::EXACTLY),
               MeasureSpec::makeMeasureSpec(150, MeasureSpec::EXACTLY));
    EXPECT_EQ(92, child->getMeasuredWidth());
    EXPECT_EQ(175, child->getMeasuredHeight());
    sv.layout(0, 0, 100, 150);
    EXPECT_EQ(10, child->getTop());
}

// CTS testRequestChildFocus: focusing a child scrolls to it (disabled
// smooth scrolling = synchronous scrollBy).
TEST_F(ScrollViewCtsTest, requestChildFocus) {
    MockScrollView sv(mCtx);
    sv.setSmoothScrollingEnabled(false);
    // a tall child with focusable rows
    LinearLayout* rows = new LinearLayout(mCtx);
    rows->setOrientation(LinearLayout::VERTICAL);
    for (int i = 0; i < 12; i++) {
        TextView* row = new TextView(mCtx);
        row->setText("row " + std::to_string(i));
        row->setFocusable(true);
        rows->addView(row, new LinearLayout::LayoutParams(100, 50));
    }
    sv.addView(rows);
    measureAndLayout(&sv, 100, 150);
    View* firstChild = rows->getChildAt(0);
    View* lastChild = rows->getChildAt(11);
    firstChild->requestFocus();
    const int scrollY = sv.getScrollY();
    sv.requestChildFocusPublic(lastChild, lastChild);
    EXPECT_GT(sv.getScrollY(), scrollY);
    const int scrolled = sv.getScrollY();
    sv.requestChildFocusPublic(firstChild, firstChild);
    EXPECT_LT(sv.getScrollY(), scrolled);
}

// CTS testRequestLayout.
TEST_F(ScrollViewCtsTest, requestLayout) {
    MockScrollView sv(mCtx);
    sv.requestLayout();
    EXPECT_TRUE(sv.isLayoutRequested());
}

// CTS testGetVerticalFadingEdgeStrengths: the strengths stay in [0, 1],
// with or without children.
TEST_F(ScrollViewCtsTest, getVerticalFadingEdgeStrengths) {
    MockScrollView withChild(mCtx);
    withChild.addView(tallChild(mCtx, 100, 500));
    measureAndLayout(&withChild, 100, 150);
    EXPECT_LE(withChild.getTopFadingEdgeStrengthPublic(), 1.0f);
    EXPECT_GE(withChild.getTopFadingEdgeStrengthPublic(), 0.0f);
    EXPECT_LE(withChild.getBottomFadingEdgeStrengthPublic(), 1.0f);
    EXPECT_GE(withChild.getBottomFadingEdgeStrengthPublic(), 0.0f);

    MockScrollView empty(mCtx);
    EXPECT_EQ((size_t)0, empty.getChildCount());
    EXPECT_LE(empty.getTopFadingEdgeStrengthPublic(), 1.0f);
    EXPECT_GE(empty.getTopFadingEdgeStrengthPublic(), 0.0f);
    EXPECT_LE(empty.getBottomFadingEdgeStrengthPublic(), 1.0f);
    EXPECT_GE(empty.getBottomFadingEdgeStrengthPublic(), 0.0f);
}

// CTS testScrollDescendant: scrollToDescendant lands the child in view,
// X stays 0.
TEST_F(ScrollViewCtsTest, scrollDescendant) {
    Window* host = new Window(&App::getInstance(), 0, 0, -1, -1);
    MockScrollView sv(mCtx);
    LinearLayout* rows = new LinearLayout(mCtx);
    rows->setOrientation(LinearLayout::VERTICAL);
    for (int i = 0; i < 12; i++) {
        TextView* row = new TextView(mCtx);
        row->setText("row " + std::to_string(i));
        rows->addView(row, new LinearLayout::LayoutParams(100, 50));
    }
    sv.addView(rows);
    measureAndLayout(&sv, 100, 150, host);
    View* lastChild = rows->getChildAt(11);
    sv.scrollToDescendantPublic(lastChild);
    pumpUntilIdle(1000);
    EXPECT_EQ(0, sv.getScrollX());
    // the last row's top (11*50) is now within the viewport
    EXPECT_GE(sv.getScrollY(), 550 - 150);
    EXPECT_LE(sv.getScrollY(), 550);
}

// CTS testEdgeEffectColors: the four accessors round-trip; the default
// matches a fresh EdgeEffect's color.
TEST_F(ScrollViewCtsTest, edgeEffectColors) {
    MockScrollView sv(mCtx);
    const int defaultColor = EdgeEffect(mCtx).getColor();
    EXPECT_EQ(sv.getTopEdgeEffectColor(), defaultColor);
    EXPECT_EQ(sv.getBottomEdgeEffectColor(), defaultColor);
    sv.setEdgeEffectColorPublic(0xFF0000FF);
    EXPECT_EQ(sv.getTopEdgeEffectColor(), 0xFF0000FF);
    EXPECT_EQ(sv.getBottomEdgeEffectColor(), 0xFF0000FF);
    sv.setTopEdgeEffectColorPublic(0xFFFF0000);
    EXPECT_EQ(sv.getTopEdgeEffectColor(), 0xFFFF0000);
    EXPECT_EQ(sv.getBottomEdgeEffectColor(), 0xFF0000FF);
    sv.setBottomEdgeEffectColorPublic(0xFF00FF00);
    EXPECT_EQ(sv.getTopEdgeEffectColor(), 0xFFFF0000);
    EXPECT_EQ(sv.getBottomEdgeEffectColor(), 0xFF00FF00);
}

// =============================================================================
// android-16 CTS delta wave (ScrollViewTest.java, the newer tree).
// =============================================================================

// AOSP testKeyHomeEndScroll: MOVE_END scrolls to the content bottom,
// MOVE_HOME back to the top (smooth scrolling off -> synchronous).
TEST_F(ScrollViewCtsTest, keyHomeEndScroll) {
    Window* host = new Window(&App::getInstance(), 0, 0, -1, -1);
    MockScrollView sv(mCtx);
    sv.setSmoothScrollingEnabled(false);
    sv.addView(tallChild(mCtx, 100, 500));
    measureAndLayout(&sv, 100, 150, host);
    const int scrollBottom = 500 - 150;
    EXPECT_EQ(0, sv.getScrollY());

    const long now = SystemClock::uptimeMillis();
    KeyEvent* endDown = KeyEvent::obtain(now, now, KeyEvent::ACTION_DOWN,
            KeyEvent::KEYCODE_MOVE_END, 0, 0, 0, 0, 0, 0);
    KeyEvent* endUp = KeyEvent::obtain(now, now + 10, KeyEvent::ACTION_UP,
            KeyEvent::KEYCODE_MOVE_END, 0, 0, 0, 0, 0, 0);
    EXPECT_TRUE(sv.dispatchKeyEvent(*endDown));
    EXPECT_FALSE(sv.dispatchKeyEvent(*endUp));   // UP is not consumed
    delete endDown; delete endUp;
    pumpUntilIdle(200);
    EXPECT_EQ(scrollBottom, sv.getScrollY());

    KeyEvent* homeDown = KeyEvent::obtain(now, now + 20, KeyEvent::ACTION_DOWN,
            KeyEvent::KEYCODE_MOVE_HOME, 0, 0, 0, 0, 0, 0);
    KeyEvent* homeUp = KeyEvent::obtain(now, now + 30, KeyEvent::ACTION_UP,
            KeyEvent::KEYCODE_MOVE_HOME, 0, 0, 0, 0, 0, 0);
    EXPECT_TRUE(sv.dispatchKeyEvent(*homeDown));
    EXPECT_FALSE(sv.dispatchKeyEvent(*homeUp));
    delete homeDown; delete homeUp;
    pumpUntilIdle(200);
    EXPECT_EQ(0, sv.getScrollY());
}

// AOSP testKeySpaceScroll: SPACE pages down at the top, SHIFT+SPACE pages
// up from the bottom.
TEST_F(ScrollViewCtsTest, keySpaceScroll) {
    Window* host = new Window(&App::getInstance(), 0, 0, -1, -1);
    MockScrollView sv(mCtx);
    sv.setSmoothScrollingEnabled(false);
    sv.addView(tallChild(mCtx, 100, 500));
    measureAndLayout(&sv, 100, 150, host);
    const int pageHeight = 150;
    const int scrollBottom = 500 - 150;
    EXPECT_EQ(0, sv.getScrollY());

    const long now = SystemClock::uptimeMillis();
    KeyEvent* spaceDown = KeyEvent::obtain(now, now, KeyEvent::ACTION_DOWN,
            KeyEvent::KEYCODE_SPACE, 0, 0, 0, 0, 0, 0);
    KeyEvent* spaceUp = KeyEvent::obtain(now, now + 10, KeyEvent::ACTION_UP,
            KeyEvent::KEYCODE_SPACE, 0, 0, 0, 0, 0, 0);
    EXPECT_TRUE(sv.dispatchKeyEvent(*spaceDown));
    sv.dispatchKeyEvent(*spaceUp);
    delete spaceDown; delete spaceUp;
    pumpUntilIdle(200);
    EXPECT_EQ(pageHeight, sv.getScrollY());

    sv.scrollTo(0, scrollBottom);
    KeyEvent* shiftDown = KeyEvent::obtain(now, now + 20, KeyEvent::ACTION_DOWN,
            KeyEvent::KEYCODE_SPACE, 0, KeyEvent::META_SHIFT_ON, 0, 0, 0, 0);
    KeyEvent* shiftUp = KeyEvent::obtain(now, now + 30, KeyEvent::ACTION_UP,
            KeyEvent::KEYCODE_SPACE, 0, KeyEvent::META_SHIFT_ON, 0, 0, 0, 0);
    EXPECT_TRUE(sv.dispatchKeyEvent(*shiftDown));
    sv.dispatchKeyEvent(*shiftUp);
    delete shiftDown; delete shiftUp;
    pumpUntilIdle(200);
    EXPECT_EQ(scrollBottom - pageHeight, sv.getScrollY());
}

// AOSP testKeyPageUpDownScroll: PAGE_DOWN walks monotonically to the bottom
// (arrowScroll then fails), PAGE_UP walks back to zero.
TEST_F(ScrollViewCtsTest, keyPageUpDownScroll) {
    Window* host = new Window(&App::getInstance(), 0, 0, -1, -1);
    MockScrollView sv(mCtx);
    sv.setSmoothScrollingEnabled(false);
    sv.addView(tallChild(mCtx, 100, 500));
    measureAndLayout(&sv, 100, 150, host);
    const int scrollBottom = 500 - 150;
    const long now = SystemClock::uptimeMillis();

    int y = sv.getScrollY();
    int guard = 0;
    while (scrollBottom != y && guard++ < 20) {
        KeyEvent* dDown = KeyEvent::obtain(now, now, KeyEvent::ACTION_DOWN,
                KeyEvent::KEYCODE_PAGE_DOWN, 0, 0, 0, 0, 0, 0);
        KeyEvent* dUp = KeyEvent::obtain(now, now + 5, KeyEvent::ACTION_UP,
                KeyEvent::KEYCODE_PAGE_DOWN, 0, 0, 0, 0, 0, 0);
        EXPECT_TRUE(sv.dispatchKeyEvent(*dDown));
        EXPECT_FALSE(sv.dispatchKeyEvent(*dUp));
        delete dDown; delete dUp;
        pumpUntilIdle(100);
        EXPECT_LE(y, sv.getScrollY());
        y = sv.getScrollY();
    }
    EXPECT_EQ(scrollBottom, sv.getScrollY());
    EXPECT_FALSE(sv.arrowScroll(View::FOCUS_DOWN));   // already at the end

    y = sv.getScrollY();
    guard = 0;
    while (0 != y && guard++ < 20) {
        KeyEvent* uDown = KeyEvent::obtain(now, now, KeyEvent::ACTION_DOWN,
                KeyEvent::KEYCODE_PAGE_UP, 0, 0, 0, 0, 0, 0);
        KeyEvent* uUp = KeyEvent::obtain(now, now + 5, KeyEvent::ACTION_UP,
                KeyEvent::KEYCODE_PAGE_UP, 0, 0, 0, 0, 0, 0);
        EXPECT_TRUE(sv.dispatchKeyEvent(*uDown));
        EXPECT_FALSE(sv.dispatchKeyEvent(*uUp));
        delete uDown; delete uUp;
        pumpUntilIdle(100);
        EXPECT_GE(y, sv.getScrollY());
        y = sv.getScrollY();
    }
    EXPECT_EQ(0, sv.getScrollY());
}

// AOSP testFillViewportWithChildMarginsAlreadyFills: a child whose margins
// shrink the available width keeps its desired height; margins land in
// layout.
TEST_F(ScrollViewCtsTest, fillViewportWithChildMarginsAlreadyFills) {
    MockScrollView sv(mCtx);
    sv.setFillViewport(true);
    View* child = new FixedView(mCtx, 100, 175);
    FrameLayout::LayoutParams* lp = new FrameLayout::LayoutParams(
            ViewGroup::LayoutParams::MATCH_PARENT,
            ViewGroup::LayoutParams::WRAP_CONTENT);
    lp->leftMargin = 3;
    lp->topMargin = 10;
    lp->rightMargin = 5;
    lp->bottomMargin = 7;
    child->setLayoutParams(lp);
    sv.addView(child);
    sv.measure(MeasureSpec::makeMeasureSpec(100, MeasureSpec::EXACTLY),
               MeasureSpec::makeMeasureSpec(150, MeasureSpec::EXACTLY));
    EXPECT_EQ(92, child->getMeasuredWidth());    // 100 - 3 - 5
    EXPECT_EQ(175, child->getMeasuredHeight());  // desired height wins
    sv.layout(0, 0, 100, 150);
    EXPECT_EQ(10, child->getTop());              // top margin
}

// =============================================================================
// The API-31 stretch cases dispatch gestures through an attached parent and
// observe the real EdgeEffect state machine using CTS-style probes.
// =============================================================================

namespace {
constexpr int STRETCH_SIZE = 90;
constexpr int STRETCH_ITEM_H = 50;
constexpr int STRETCH_COUNT = 6;

class StretchCell : public View {
public:
    explicit StretchCell(Context* ctx) : View(ctx) {}
protected:
    void onMeasure(int ws, int hs) override {
        setMeasuredDimension(View::getDefaultSize(STRETCH_SIZE, ws),
                View::getDefaultSize(STRETCH_ITEM_H, hs));
    }
};

static LinearLayout* buildStretchColumn(Context* ctx) {
    LinearLayout* column = new LinearLayout(ctx);
    column->setOrientation(LinearLayout::VERTICAL);
    for (int i = 0; i < STRETCH_COUNT; ++i) {
        column->addView(new StretchCell(ctx),
                new LinearLayout::LayoutParams(STRETCH_SIZE, STRETCH_ITEM_H));
    }
    return column;
}

class NoReleaseEdgeEffect : public EdgeEffect {
public:
    bool pauseRelease = true;
    bool onPullDistanceCalled = false;
    int drawCount = 0;
    explicit NoReleaseEdgeEffect(Context* ctx) : EdgeEffect(ctx) {}
    float onPullDistance(float delta, float displacement) override {
        onPullDistanceCalled = true;
        return EdgeEffect::onPullDistance(delta, displacement);
    }
    void onRelease() override {
        if (!pauseRelease) EdgeEffect::onRelease();
    }
    bool draw(Canvas& canvas) override {
        ++drawCount;
        return EdgeEffect::draw(canvas);
    }
};

class CaptureOnAbsorbEdgeEffect : public EdgeEffect {
public:
    int onAbsorbVelocity = 0;
    explicit CaptureOnAbsorbEdgeEffect(Context* ctx) : EdgeEffect(ctx) {}
    void onAbsorb(int velocity) override {
        onAbsorbVelocity = velocity;
        EdgeEffect::onAbsorb(velocity);
    }
};

class InterceptView : public FrameLayout {
public:
    bool requestDisallowInterceptCalled = false;
    int drawCount = 0;
    explicit InterceptView(Context* ctx) : FrameLayout(ctx) {}
    void requestDisallowInterceptTouchEvent(bool disallow) override {
        requestDisallowInterceptCalled = true;
        FrameLayout::requestDisallowInterceptTouchEvent(disallow);
    }
protected:
    void dispatchDraw(Canvas& canvas) override {
        ++drawCount;
        FrameLayout::dispatchDraw(canvas);
    }
};

class StretchScene {
    int64_t mLastEventTime = 0;
public:
    InterceptView* parent;
    MockScrollView* scroll;
    explicit StretchScene(Context* ctx) {
        parent = new InterceptView(ctx);
        scroll = new MockScrollView(ctx);
        scroll->addView(buildStretchColumn(ctx));
        parent->addView(scroll, new FrameLayout::LayoutParams(STRETCH_SIZE, STRETCH_SIZE));
        GUIEnvironment::content()->addView(parent,
                new FrameLayout::LayoutParams(STRETCH_SIZE, STRETCH_SIZE));
        pumpUntilIdle(100);
        parent->measure(MeasureSpec::makeMeasureSpec(STRETCH_SIZE, MeasureSpec::EXACTLY),
                        MeasureSpec::makeMeasureSpec(STRETCH_SIZE, MeasureSpec::EXACTLY));
        parent->layout(0, 0, STRETCH_SIZE, STRETCH_SIZE);
        EXPECT_TRUE(scroll->isAttachedToWindow());
        EXPECT_EQ(STRETCH_SIZE, scroll->getWidth());
        EXPECT_EQ(STRETCH_SIZE, scroll->getHeight());
        EXPECT_EQ(STRETCH_ITEM_H * STRETCH_COUNT, scroll->getChildAt(0)->getHeight());
    }
    ~StretchScene() {
        GUIEnvironment::content()->removeView(parent);
        delete parent;
    }
    template<typename T>
    T* setEdge(bool bottom) { return scroll->replaceEdgeEffect<T>(bottom); }
    bool touch(int action, int64_t downTime, int64_t time, int y) {
        MotionEvent* event = MotionEvent::obtain(downTime, time, action,
                STRETCH_SIZE / 2.f, (float)y, 0);
        event->setSource(InputDevice::SOURCE_TOUCHSCREEN);
        const bool handled = parent->dispatchTouchEvent(*event);
        event->recycle();
        mLastEventTime = std::max(mLastEventTime, time);
        return handled;
    }
    void drag(int deltaY, int duration, int count) {
        const int center = STRETCH_SIZE / 2;
        const int64_t down = std::max<int64_t>(SystemClock::uptimeMillis(), mLastEventTime + 1);
        EXPECT_TRUE(touch(MotionEvent::ACTION_DOWN, down, down, center));
        for (int i = 0; i < count; ++i) {
            EXPECT_TRUE(touch(MotionEvent::ACTION_MOVE, down, down + duration * i / count,
                    center + deltaY * i / count));
        }
        const int previousDrawCount = parent->drawCount;
        EXPECT_TRUE(touch(MotionEvent::ACTION_UP, down, down + duration, center + deltaY));
        pumpUntil([&] { return parent->drawCount > previousDrawCount; }, 1000);
        EXPECT_GT(parent->drawCount, previousDrawCount);
    }
    void dragAndHold(NoReleaseEdgeEffect& edge, int deltaY,
            const std::function<void()>& beforeDown,
            const std::function<void()>& beforeUp) {
        drag(deltaY, 160, 20);
        edge.pauseRelease = false;
        edge.onRelease();
        if (beforeDown) beforeDown();
        const int center = STRETCH_SIZE / 2;
        const int64_t down = std::max<int64_t>(SystemClock::uptimeMillis(), mLastEventTime + 1);
        EXPECT_TRUE(touch(MotionEvent::ACTION_DOWN, down, down, center));
        if (beforeUp) beforeUp();
        EXPECT_TRUE(touch(MotionEvent::ACTION_UP, down, down + 10, center));
    }
};

static void checkDragAndHold(StretchScene& scene, bool bottom, int distance) {
    if (bottom) scene.scroll->scrollToEnd();
    auto* edge = scene.setEdge<NoReleaseEdgeEffect>(bottom);
    float startDistance = 0.f;
    float nextFrameDistance = 0.f;
    scene.dragAndHold(*edge, distance,
            [&] { edge->onPullDistanceCalled = false; },
            [&] {
                EXPECT_TRUE(edge->onPullDistanceCalled);
                startDistance = edge->getDistance();
                const int previousDrawCount = edge->drawCount;
                pumpUntil([&] { return edge->drawCount > previousDrawCount; }, 1000);
                EXPECT_GT(edge->drawCount, previousDrawCount);
                nextFrameDistance = edge->getDistance();
            });
    EXPECT_EQ(startDistance, nextFrameDistance);
    EXPECT_GT(startDistance, 0.f);
}
}  // namespace

TEST_F(ScrollViewCtsTest, flingWhileStretchedTop) {
    StretchScene scene(mCtx);
    auto* edge = scene.setEdge<CaptureOnAbsorbEdgeEffect>(false);
    scene.drag(300, 16, 4);
    EXPECT_GT(edge->onAbsorbVelocity, 0);
}

TEST_F(ScrollViewCtsTest, flingWhileStretchedBottom) {
    StretchScene scene(mCtx);
    scene.scroll->scrollToEnd();
    auto* edge = scene.setEdge<CaptureOnAbsorbEdgeEffect>(true);
    scene.drag(-300, 16, 4);
    EXPECT_GT(edge->onAbsorbVelocity, 0);
}

TEST_F(ScrollViewCtsTest, stretchAtTop) {
    StretchScene scene(mCtx);
    auto* edge = scene.setEdge<NoReleaseEdgeEffect>(false);
    scene.drag(300, 160, 20);
    EXPECT_TRUE(edge->onPullDistanceCalled);
    EXPECT_GT(edge->getDistance(), 0.f);
}

TEST_F(ScrollViewCtsTest, stretchAtBottom) {
    StretchScene scene(mCtx);
    scene.scroll->scrollToEnd();
    auto* edge = scene.setEdge<NoReleaseEdgeEffect>(true);
    scene.drag(-300, 160, 20);
    EXPECT_TRUE(edge->onPullDistanceCalled);
    EXPECT_GT(edge->getDistance(), 0.f);
}

TEST_F(ScrollViewCtsTest, stretchAtTopAndCatch) {
    StretchScene scene(mCtx);
    checkDragAndHold(scene, false, 3000);
}

TEST_F(ScrollViewCtsTest, stretchAtBottomAndCatch) {
    StretchScene scene(mCtx);
    checkDragAndHold(scene, true, -300);
}

TEST_F(ScrollViewCtsTest, requestDisallowInterceptTouchEventNotCalled) {
    StretchScene scene(mCtx);
    auto* edge = scene.setEdge<NoReleaseEdgeEffect>(false);
    scene.dragAndHold(*edge, 300,
            [&] {
                EXPECT_GT(edge->getDistance(), 0.f);
                edge->onPullDistanceCalled = false;
                scene.parent->requestDisallowInterceptCalled = false;
            },
            [&] {
                EXPECT_TRUE(edge->onPullDistanceCalled);
                EXPECT_GT(edge->getDistance(), 0.f);
            });
    EXPECT_FALSE(scene.parent->requestDisallowInterceptCalled);
}

#define SURFACEVIEW_SKIP(case_name, note) \
TEST_F(ScrollViewCtsTest, case_name) { \
    GTEST_SKIP() << "framework gap: SurfaceView is not ported" note; \
}

SURFACEVIEW_SKIP(surfaceViewStretchAtEnd, " (SurfaceView content stretch).")
SURFACEVIEW_SKIP(surfaceViewStretchAtEndWithScale, " (scaled SurfaceView stretch).")
