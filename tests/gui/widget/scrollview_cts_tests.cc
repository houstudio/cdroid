// AOSP CTS ScrollViewTest port (android-16, ZERO -> full).
// Source: /home/houzh/Android/Cts/tests/tests/widget/src/android/widget/cts/
//   ScrollViewTest.java (Apache 2.0) - all 53 @Test methods mapped:
//   51 EXECUTABLE + 2 SurfaceView skips.
//
// FULL @Test LEDGER (AOSP method -> status/mapping):
//   testConstructor ..................... EXECUTABLE Constructor
//        (Context) / (Context, null) / (Context, null, 0). The XML-parser
//        arm of the CTS IS the (Context, attrs) overload; no 4-arg arm in
//        this CTS (unlike Switch/ProgressBar).
//   testGetMaxScrollAmount .............. EXECUTABLE GetMaxScrollAmount
//        layout(0,0,100,200) -> half the height. Port layout() is
//        (l, t, w, h) - the CDROID (x,y,w,h) convention - the same literals.
//   testAddView ........................ EXECUTABLE AddView
//        Second direct child: 36 IllegalStateException == std::runtime_error
//        (scrollview.cc:139-146 throws 36-shaped). Child ownership: host-owned
//        once added; the rejected child is caller-deleted.
//   testAddViewWithIndex ................ EXECUTABLE AddViewWithIndex
//        ISE arms + the past-end IndexOutOfBoundsException == std::out_of_range
//        (ViewGroup addInArray, hsv precedent).
//   testAddViewWithLayoutParams .......... EXECUTABLE AddViewWithLayoutParams
//        addView(child, lp) converts the params (caller deletes the passed
//        instance). The addView(child0, null) NullPointerException arm is
//        OMITTED: the port's addView(..., nullptr) path copy-constructs from a
//        null LayoutParams (segfault), not the AOSP NPE - no seam (same call
//        as the hsv twin note).
//   testAddViewWithIndexAndLayoutParams .. EXECUTABLE AddViewWithIndexAndLayoutParams
//        (same divergences: ISE + out_of_range; null-params arm omitted.)
//   testAccessFillViewport .............. EXECUTABLE AccessFillViewport
//        verbatim (direct layout() calls, isLayoutRequested transitions).
//   testAccessSmoothScrollingEnabled .... EXECUTABLE AccessSmoothScrollingEnabled
//        immediate arms exact; smooth arms = pumpUntil on the scroll position
//        (no VSYNC: the OverScroller settles via Choreographer frames pumped
//        by the looper, port scrollDuration=400ms).
//   testMeasureChild .................... EXECUTABLE MeasureChild
//        minimum height (30) surfaces under the child's UNSPECIFIED height
//        spec (getDefaultSize(UNSPECIFIED) returns the suggested minimum).
//   testMeasureChildWithMargins ......... EXECUTABLE MeasureChildWithMargins
//   testMeasureSpecs .................... EXECUTABLE MeasureSpecs
//        Mockito spy -> probe view recording the onMeasure specs. Default
//        child LP = FrameLayout (MATCH_PARENT, MATCH_PARENT) (same in AOSP:
//        neither ScrollView nor FrameLayout overrides it for width); the
//        HEIGHT spec comes out UNSPECIFIED(size - padding - margins - used)
//        via ScrollView::measureChild[WithMargins] (scrollview.cc:1039-1064).
//   testMeasureSpecsWithPadding ......... EXECUTABLE MeasureSpecsWithPadding
//   testMeasureSpecsWithMargins ......... EXECUTABLE MeasureSpecsWithMargins
//   testMeasureSpecsWithMarginsAndPadding EXECUTABLE MeasureSpecsWithMarginsAndPadding
//   testMeasureSpecsWithMarginsAndNoHintWidth EXECUTABLE MeasureSpecsWithMarginsAndNoHintWidth
//   testFillViewport .................... EXECUTABLE FillViewport
//        measure(EXACTLY 100 x 150), child stretched to 150.
//   testFillViewportWithScrollViewPadding EXECUTABLE FillViewportWithScrollViewPadding
//        133 = 150 - (10+7), child top lands on the top padding.
//   testFillViewportWithChildMargins .... EXECUTABLE FillViewportWithChildMargins
//        margin-inclusive heightPadding (150 - 17 = 133), top = topMargin.
//   testFillViewportWithScrollViewPaddingAlreadyFills EXECUTABLE FillViewportWithScrollViewPaddingAlreadyFills
//        Verbatim: the FrameLayout pass routes through ScrollView::
//        measureChildWithMargins, so the default-LP child measures its
//        desired 175 under UNSPECIFIED (not MATCH_PARENT-EXACTLY 133).
//   testFillViewportWithChildMarginsAlreadyFills EXECUTABLE FillViewportWithChildMarginsAlreadyFills
//        92 = 100 - (3+5) margins (no ScrollView padding in this arm).
//   testPageScroll ...................... EXECUTABLE PageScroll
//   testFullScroll ...................... EXECUTABLE FullScroll
//   testArrowScroll ..................... EXECUTABLE ArrowScroll
//        none of the fixture items is focusable -> maxJump (=height/2) steps,
//        exactly like the hsv sibling (the CTS loop only demands monotone
//        progress to the ends).
//   testKeyPageUpDownScroll ............. EXECUTABLE KeyPageUpDownScroll
//        KeyEvent::obtain DOWN/UP dispatched via dispatchKeyEvent (UP is not
//        consumed).
//   testKeyHomeEndScroll ................ EXECUTABLE KeyHomeEndScroll
//   testKeySpaceScroll .................. EXECUTABLE KeySpaceScroll
//   testSmoothScrollBy .................. EXECUTABLE SmoothScrollBy
//        X never scrolls (startScroll(dx=0)); the ANIMATED_SCROLL_GAP else
//        branch's immediate scrollBy(dx,dy) is X-clamped to 0 by scrollTo.
//   testSmoothScrollTo .................. EXECUTABLE SmoothScrollTo
//   testComputeScrollDeltaToGetChildRectOnScreen EXECUTABLE ComputeScrollDeltaToGetChildRectOnScreen
//        Java Rect(l,t,r,b) -> cdroid Rect(l,t,w,h); edge read live from the
//        same view so the arm is exact for any configured fading-edge length.
//   testComputeVerticalScrollRange ...... EXECUTABLE ComputeVerticalScrollRange
//        1500 laid out / 0 for an empty un-laid-out scroller.
//   testRequestChildFocus ............... EXECUTABLE RequestChildFocus
//   testRequestChildRectangleOnScreen ... EXECUTABLE RequestChildRectangleOnScreen
//        fading edge enabled first (port getVerticalFadingEdgeLength() is 0
//        while disabled, view.cc:1818-1826); protected in the port ->
//        public wrapper (AOSP face is public).
//   testRequestLayout ................... EXECUTABLE RequestLayout
//   testFling ........................... EXECUTABLE Fling
//        direction + movement contract via pumpUntil (the CTS quiescence wait
//        needs VSYNC-free bounds; hsv precedent).
//   testScrollTo ........................ EXECUTABLE ScrollTo
//        X arms need a child WIDER than the viewport: the CTS column is
//        250dip wide inside a 100dip viewport (scrollview_layout.xml) - the
//        test sets the column's width to 250 and height to WRAP_CONTENT,
//        so scrollX clamps at 150 = mScrollRight.
//   testGetVerticalFadingEdgeStrengths .. EXECUTABLE GetVerticalFadingEdgeStrengths
//   testScrollDescendant ................ EXECUTABLE ScrollDescendant
//        scrollToDescendant is public in the port (package-private in AOSP).
//   testEdgeEffectColors ................ EXECUTABLE EdgeEffectColors
//   testStretchAtTop .................... EXECUTABLE StretchAtTop
//   testStretchAtTopAndCatch ............ EXECUTABLE StretchAtTopAndCatch
//   testSurfaceViewStretchAtEnd ......... SKIP (+ SurfaceView has no port)
//   testSurfaceViewStretchAtEndWithScale  SKIP
//   testRequestDisallowInterceptTouchEventNotCalled EXECUTABLE
//   testStretchAtBottom ................. EXECUTABLE StretchAtBottom
//   testStretchAtBottomAndCatch ......... EXECUTABLE StretchAtBottomAndCatch
//   testFlingWhileStretchedTop .......... EXECUTABLE FlingWhileStretchedTop
//   testFlingWhileStretchedBottom ....... EXECUTABLE FlingWhileStretchedBottom
//   flingUpWhileStretchedAtTop .......... EXECUTABLE FlingUpWhileStretchedAtTop
//   flingDownWhileStretchedAtBottom ..... EXECUTABLE FlingDownWhileStretchedAtBottom
//        The tests transfer a real probe effect to ScrollView and dispatch
//        complete touch gestures through an attached parent. SurfaceView is
//        not ported, so its two screenshot tests remain skipped.
//   scrollFromRotaryStretchesTop ........ EXECUTABLE ScrollFromRotaryStretchesTop
//        The replacement effect supplies the CTS isFinished, distance, and
//        onRelease observations before the next animation frame.
//   scrollFromMouseDoesNotStretchTop .... EXECUTABLE ScrollFromMouseDoesNotStretchTop
//        mouse wheel at the top limit: not consumed (canOverscroll is false
//        for SOURCE_MOUSE, scrollview.cc:660), scroll unchanged.
//   scrollFromRotaryStretchesBottom ..... EXECUTABLE ScrollFromRotaryStretchesBottom
//   scrollFromMouseDoesNotStretchBottom . EXECUTABLE ScrollFromMouseDoesNotStretchBottom
//        stretch fixture: 90x90 viewport + 6 x 50px rows (the CTS
//        scrollview_layout.xml stretch scene, SurfaceView GONE) -> scrollToEnd
//        lands exactly 210 as in the CTS.
//
// CDROID mappings:
//   - ScrollViewCtsActivity's four scrollers are code-built (no pak asset):
//     scroll_view_regular (empty) -> a bare ScrollView; scroll_view_custom
//     (100x100, 15 x 250x100 Buttons in a 250-wide LinearLayout) ->
//     buildColumn() with FixedView cells (the item texts are irrelevant to
//     every assertion); scroll_view_custom_empty -> bare MockScrollView;
//     scroll_view_stretch (90x90, 6 x 90x50) -> buildStretchColumn().
//   - Geometry: the CTS dpi constants are taken as raw pixels (the test stage
//     is in raw px): ITEM 250x100 x15, PAGE 100x100, mScrollBottom 1400,
//     mScrollRight 150, TOLERANCE 2.
//   - Animated arms attach the scroller to its own Window host (the
//     postInvalidateOnAnimation chain needs a window; hsv/scrollview_tests
//     precedent) and pump with pumpUntil(pred, 2000).
//   - Ownership: children handed to addView are host-owned; a child removed
//     via removeAllViews() is detached, not deleted -> delete manually.
//     LayoutParams passed to addView are converted -> the caller deletes the
//     instance it new'ed. Stretch probes are owned by the ScrollView, and
//     synthesized MotionEvents are recycled after dispatch.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <widget/scrollview.h>
#include <widget/linearlayout.h>
#include <widget/textview.h>
#include <widget/framelayout.h>
#include <widget/edgeeffect.h>
#include <widget/cdwindow.h>
#include <view/viewgroup.h>
#include <core/inputdevice.h>
#include <algorithm>
#include <chrono>
#include <functional>
#include <stdexcept>
#include <guienvironment.h>
using namespace cdroid;

namespace {

constexpr int ITEM_WIDTH   = 250;                       // ITEM_WIDTH_DPI
constexpr int ITEM_HEIGHT  = 100;                       // ITEM_HEIGHT_DPI
constexpr int ITEM_COUNT   = 15;                        // ITEM_COUNT
constexpr int PAGE_WIDTH   = 100;                       // PAGE_WIDTH_DPI
constexpr int PAGE_HEIGHT  = 100;                       // PAGE_HEIGHT_DPI
constexpr int TOLERANCE    = 2;                         // CTS TOLERANCE
constexpr int SCROLL_BOTTOM = ITEM_HEIGHT * ITEM_COUNT - PAGE_HEIGHT;  // 1400
constexpr int SCROLL_RIGHT  = ITEM_WIDTH - PAGE_WIDTH;                  // 150
// The stretch scene: 90x90 viewport over 6 x 50px rows (SurfaceView GONE).
constexpr int STRETCH_ITEM_H = 50;
constexpr int STRETCH_COUNT  = 6;
constexpr int STRETCH_SIZE   = 90;
constexpr int STRETCH_SCROLL_END = STRETCH_ITEM_H * STRETCH_COUNT - STRETCH_SIZE;  // 210

// CTS MyView with the Mockito-spy role merged: records the last onMeasure
// specs; when mDesiredHeight is set, it wins under AT_MOST/UNSPECIFIED
// height specs (the ScrollView measurement contract for scroll content).
class DesiredView : public View {
    int mDesiredHeight = -1;   // -1 == CTS null Integer
public:
    int lastWidthSpec = -1;
    int lastHeightSpec = -1;
    explicit DesiredView(Context* c) : View(c) {}
    void setDesiredHeight(int desiredHeight) { mDesiredHeight = desiredHeight; }
protected:
    void onMeasure(int widthMeasureSpec, int heightMeasureSpec) override {
        View::onMeasure(widthMeasureSpec, heightMeasureSpec);
        lastWidthSpec = widthMeasureSpec;
        lastHeightSpec = heightMeasureSpec;
        if (mDesiredHeight >= 0) {
            const int mode = MeasureSpec::getMode(heightMeasureSpec);
            const int size = MeasureSpec::getSize(heightMeasureSpec);
            int newHeight = size;
            if (mode == (int) MeasureSpec::AT_MOST) {
                newHeight = std::max(size, mDesiredHeight);
            } else if (mode == (int) MeasureSpec::UNSPECIFIED) {
                newHeight = mDesiredHeight;
            }
            setMeasuredDimension(getMeasuredWidth(), newHeight);
        }
    }
};

// The activity's content cells: EXACT-size views (a bare View measures its
// minimum - 0 - under UNSPECIFIED, which would leave nothing to scroll).
class FixedView : public View {
    int mW, mH;
public:
    FixedView(Context* c, int w, int h) : View(c), mW(w), mH(h) {}
protected:
    void onMeasure(int ws, int hs) override {
        setMeasuredDimension(View::getDefaultSize(mW, ws), View::getDefaultSize(mH, hs));
    }
};

// CTS MyScrollView: exposes the protected measurement/scroll faces and the
// scrollToEnd helper.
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
    float getTopFadingEdgeStrengthPublic() {
        return getTopFadingEdgeStrength();
    }
    float getBottomFadingEdgeStrengthPublic() {
        return getBottomFadingEdgeStrength();
    }
    // requestChildRectangleOnScreen is protected in the port (public in AOSP).
    bool requestChildRectangleOnScreenPublic(View* child, Rect& rectangle, bool immediate) {
        return requestChildRectangleOnScreen(child, rectangle, immediate);
    }
    void scrollToEnd() {
        scrollTo(0, computeVerticalScrollRange());
    }
    template<typename T>
    T* replaceEdgeEffect(bool bottom) {
        T* effect = new T(getContext());
        EdgeEffect*& current = bottom ? mEdgeGlowBottom : mEdgeGlowTop;
        delete current;
        current = effect;
        // The returned pointer is borrowed; ScrollView owns the replacement.
        return effect;
    }
};

// scroll_view_custom's content: a vertical column of ITEM_COUNT fixed cells
// (250 x 1500). The parent determines the column's layout parameters.
static LinearLayout* buildColumn(Context* ctx) {
    LinearLayout* column = new LinearLayout(ctx);
    column->setOrientation(LinearLayout::VERTICAL);
    for (int i = 0; i < ITEM_COUNT; i++) {
        column->addView(new FixedView(ctx, ITEM_WIDTH, ITEM_HEIGHT),
                new LinearLayout::LayoutParams(ITEM_WIDTH, ITEM_HEIGHT));
    }
    return column;
}

// scroll_view_stretch's content: 6 x 90x50 rows (the GONE SurfaceView of the
// XML scene contributes nothing).
static LinearLayout* buildStretchColumn(Context* ctx) {
    LinearLayout* column = new LinearLayout(ctx);
    column->setOrientation(LinearLayout::VERTICAL);
    for (int i = 0; i < STRETCH_COUNT; i++) {
        column->addView(new FixedView(ctx, STRETCH_SIZE, STRETCH_ITEM_H),
                new LinearLayout::LayoutParams(STRETCH_SIZE, STRETCH_ITEM_H));
    }
    return column;
}

// Measure/layout with explicit geometry; the optional host window is needed
// by the animated paths (smooth scroll / fling post on-animation callbacks).
static void measureAndLayout(ScrollView* sv, int w, int h, Window* host = nullptr) {
    if (host) host->addView(sv);
    pumpUntilIdle(100);
    sv->measure(MeasureSpec::makeMeasureSpec(w, MeasureSpec::EXACTLY),
                MeasureSpec::makeMeasureSpec(h, MeasureSpec::EXACTLY));
    sv->layout(0, 0, w, h);
    pumpUntilIdle(50);
}

// The CTS pollingCheck* helpers: pump until the predicate holds (bounded to
// 2s per arm - the 400ms port scroll settles far inside).
static bool pumpScroll(ScrollView* sv, std::function<bool()> done, int maxMs = 2000) {
    const auto t0 = std::chrono::steady_clock::now();
    while (!done()) {
        pumpUntilIdle(50);
        if (std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - t0).count() > maxMs) {
            return false;
        }
    }
    return true;
}

// CTS new KeyEvent(action, keycode) / the META_SHIFT_ON 6-arg form.
static KeyEvent* keyEvent(int action, int keycode, int metaState = 0) {
    const long now = SystemClock::uptimeMillis();
    return KeyEvent::obtain(now, now, action, keycode, 0, metaState, 0, 0, 0, 0);
}

// CTS createScrollEvent: ACTION_SCROLL with the axis chosen by source
// (AXIS_SCROLL for rotary, AXIS_VSCROLL for mouse) on a MOUSE tool pointer.
static MotionEvent* createScrollEvent(float scrollAmount, int source) {
    PointerProperties props;
    props.id = 0;
    props.toolType = MotionEvent::TOOL_TYPE_MOUSE;
    PointerCoords coords;
    const int axis = (source == InputDevice::SOURCE_ROTARY_ENCODER)
            ? MotionEvent::AXIS_SCROLL : MotionEvent::AXIS_VSCROLL;
    coords.setAxisValue(axis, scrollAmount);
    return MotionEvent::obtain(0, 0, MotionEvent::ACTION_SCROLL, 1, &props, &coords,
            0, 0, 0.f, 0.f, 0, 0, source, 0);
}

// The CTS probe suppresses release until explicitly enabled, but otherwise
// delegates to the real EdgeEffect state machine.
class NoReleaseEdgeEffect : public EdgeEffect {
public:
    bool pauseRelease = true;
    bool onReleaseCalled = false;
    bool onPullDistanceCalled = false;
    int drawCount = 0;
    explicit NoReleaseEdgeEffect(Context* ctx) : EdgeEffect(ctx) {}
    float onPullDistance(float delta, float displacement) override {
        onPullDistanceCalled = true;
        return EdgeEffect::onPullDistance(delta, displacement);
    }
    void onRelease() override {
        onReleaseCalled = true;
        if (!pauseRelease) EdgeEffect::onRelease();
    }
    bool draw(Canvas& canvas) override {
        ++drawCount;
        return EdgeEffect::draw(canvas);
    }
};

class CaptureOnReleaseEdgeEffect : public EdgeEffect {
public:
    bool onReleaseCalled = false;
    explicit CaptureOnReleaseEdgeEffect(Context* ctx) : EdgeEffect(ctx) {}
    void onRelease() override {
        onReleaseCalled = true;
        EdgeEffect::onRelease();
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

// Attached parent tree: dispatch every gesture through the actual parent,
// including the second DOWN used by CTS to catch a releasing stretch.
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
    T* setEdge(bool bottom) {
        return scroll->replaceEdgeEffect<T>(bottom);
    }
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
        // StretchEdgeUtil waits for a draw after the gesture.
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

}  // namespace

class ScrollViewCts : public testing::Test {
protected:
    Context* mCtx = &App::getInstance();
};

// CTS testConstructor.
TEST_F(ScrollViewCts, Constructor) {
    ScrollView s1(mCtx);
    ScrollView s2(mCtx, nullptr);
    ScrollView s3(mCtx, nullptr, 0);
    EXPECT_FALSE(s1.isFillViewport());
    EXPECT_TRUE(s1.isSmoothScrollingEnabled());
}

// CTS testGetMaxScrollAmount: half the height. Port layout() is (l,t,w,h) -
// the same literals as the AOSP (l,t,r,b) calls.
TEST_F(ScrollViewCts, GetMaxScrollAmount) {
    MockScrollView sv(mCtx);
    sv.layout(0, 0, 100, 200);
    EXPECT_EQ((200 - 0) / 2, sv.getMaxScrollAmount());

    sv.layout(0, 0, 150, 100);
    EXPECT_EQ((100 - 0) / 2, sv.getMaxScrollAmount());
}

// CTS testAddView: exactly one direct child; a second throws the 36
// IllegalStateException (std::runtime_error in the port).
TEST_F(ScrollViewCts, AddView) {
    MockScrollView sv(mCtx);
    TextView* child0 = new TextView(mCtx);
    sv.addView(child0);
    EXPECT_EQ(child0, sv.getChildAt(0));
    EXPECT_EQ((size_t) 1, sv.getChildCount());

    TextView* child1 = new TextView(mCtx);
    EXPECT_THROW(sv.addView(child1), std::runtime_error);   // 36 ISE
    delete child1;   // never consumed by the host
}

// CTS testAddViewWithIndex: second-child ISE + the past-end
// IndexOutOfBoundsException (out_of_range in the port).
TEST_F(ScrollViewCts, AddViewWithIndex) {
    MockScrollView sv(mCtx);
    TextView* child0 = new TextView(mCtx);
    sv.addView(child0, 0);
    EXPECT_EQ(child0, sv.getChildAt(0));
    EXPECT_EQ((size_t) 1, sv.getChildCount());

    TextView* child1 = new TextView(mCtx);
    EXPECT_THROW(sv.addView(child1, 1), std::runtime_error);
    delete child1;

    sv.removeAllViews();

    sv.addView(child0, -1);
    EXPECT_EQ(child0, sv.getChildAt(0));
    EXPECT_EQ((size_t) 1, sv.getChildCount());
    child1 = new TextView(mCtx);
    EXPECT_THROW(sv.addView(child1, -1), std::runtime_error);
    delete child1;

    sv.removeAllViews();

    // index 1 on an EMPTY scroller is past the end: 36 throws
    // IndexOutOfBoundsException (addInArray).
    EXPECT_THROW(sv.addView(child0, 1), std::out_of_range);
    delete child0;   // detached by the last removeAllViews; end of its use
}

// CTS testAddViewWithLayoutParams. The null-LayoutParams NullPointerException
// sub-case is omitted (the port would copy-construct from null, not throw).
TEST_F(ScrollViewCts, AddViewWithLayoutParams) {
    MockScrollView sv(mCtx);
    TextView* child0 = new TextView(mCtx);
    ViewGroup::LayoutParams* lp0 = new ViewGroup::LayoutParams(200, 100);
    sv.addView(child0, lp0);
    delete lp0;   // converted
    EXPECT_EQ(child0, sv.getChildAt(0));
    EXPECT_EQ(200, child0->getLayoutParams()->width);
    EXPECT_EQ(100, child0->getLayoutParams()->height);
    EXPECT_EQ((size_t) 1, sv.getChildCount());

    TextView* child1 = new TextView(mCtx);
    ViewGroup::LayoutParams* lp1 = new ViewGroup::LayoutParams(200, 100);
    EXPECT_THROW(sv.addView(child1, lp1), std::runtime_error);
    delete lp1;   // never consumed
    delete child1;

    sv.removeAllViews();
    delete child0;   // removeAllViews detaches without deleting
}

// CTS testAddViewWithIndexAndLayoutParams (same divergence notes).
TEST_F(ScrollViewCts, AddViewWithIndexAndLayoutParams) {
    MockScrollView sv(mCtx);
    TextView* child0 = new TextView(mCtx);
    ViewGroup::LayoutParams* lp0 = new ViewGroup::LayoutParams(200, 100);
    sv.addView(child0, 0, lp0);
    delete lp0;   // converted
    EXPECT_EQ(child0, sv.getChildAt(0));
    EXPECT_EQ(200, child0->getLayoutParams()->width);
    EXPECT_EQ(100, child0->getLayoutParams()->height);
    EXPECT_EQ((size_t) 1, sv.getChildCount());

    TextView* child1 = new TextView(mCtx);
    ViewGroup::LayoutParams* lp1 = new ViewGroup::LayoutParams(200, 100);
    EXPECT_THROW(sv.addView(child1, 0, lp1), std::runtime_error);
    delete lp1;
    delete child1;

    sv.removeAllViews();

    ViewGroup::LayoutParams* lp2 = new ViewGroup::LayoutParams(300, 150);
    sv.addView(child0, -1, lp2);
    delete lp2;   // converted
    EXPECT_EQ(child0, sv.getChildAt(0));
    EXPECT_EQ(300, child0->getLayoutParams()->width);
    EXPECT_EQ(150, child0->getLayoutParams()->height);
    EXPECT_EQ((size_t) 1, sv.getChildCount());
    child1 = new TextView(mCtx);
    ViewGroup::LayoutParams* lp3 = new ViewGroup::LayoutParams(200, 100);
    EXPECT_THROW(sv.addView(child1, -1, lp3), std::runtime_error);
    delete lp3;
    delete child1;

    sv.removeAllViews();

    ViewGroup::LayoutParams* lp4 = new ViewGroup::LayoutParams(200, 100);
    EXPECT_THROW(sv.addView(child0, 1, lp4), std::out_of_range);
    delete lp4;
    delete child0;
}

// CTS testAccessFillViewport: verbatim isLayoutRequested transitions.
TEST_F(ScrollViewCts, AccessFillViewport) {
    MockScrollView sv(mCtx);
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
TEST_F(ScrollViewCts, AccessSmoothScrollingEnabled) {
    Window* host = new Window(&App::getInstance(), 0, 0, -1, -1);
    MockScrollView sv(mCtx);
    sv.addView(buildColumn(mCtx));
    measureAndLayout(&sv, PAGE_WIDTH, PAGE_HEIGHT, host);
    EXPECT_TRUE(sv.isSmoothScrollingEnabled());

    // scroll immediately
    sv.setSmoothScrollingEnabled(false);
    EXPECT_FALSE(sv.isSmoothScrollingEnabled());
    sv.fullScroll(View::FOCUS_DOWN);
    EXPECT_NEAR(SCROLL_BOTTOM, sv.getScrollY(), TOLERANCE);

    sv.fullScroll(View::FOCUS_UP);
    EXPECT_EQ(0, sv.getScrollY());

    // smooth scroll
    sv.setSmoothScrollingEnabled(true);
    EXPECT_TRUE(sv.isSmoothScrollingEnabled());
    sv.fullScroll(View::FOCUS_DOWN);
    EXPECT_TRUE(pumpScroll(&sv, [&] { return sv.getScrollY() == SCROLL_BOTTOM; }));
    EXPECT_NEAR(SCROLL_BOTTOM, sv.getScrollY(), TOLERANCE);

    sv.fullScroll(View::FOCUS_UP);
    EXPECT_TRUE(pumpScroll(&sv, [&] { return sv.getScrollY() == 0; }));
    EXPECT_EQ(0, sv.getScrollY());
}

// CTS testMeasureChild: the child's height spec is UNSPECIFIED under
// ScrollView, so its minimum height (30) surfaces; the width spec is EXACTLY.
TEST_F(ScrollViewCts, MeasureChild) {
    MockScrollView sv(mCtx);
    DesiredView* child = new DesiredView(mCtx);
    child->setPadding(0, 0, 0, 0);
    child->setMinimumHeight(30);
    child->setLayoutParams(new ViewGroup::LayoutParams(100, 100));
    child->measure(MeasureSpec::makeMeasureSpec(100, MeasureSpec::EXACTLY),
                   MeasureSpec::makeMeasureSpec(100, MeasureSpec::EXACTLY));
    EXPECT_EQ(100, child->getMeasuredHeight());
    EXPECT_EQ(100, child->getMeasuredWidth());

    sv.measureChildPublic(child,
            MeasureSpec::makeMeasureSpec(100, MeasureSpec::EXACTLY),
            MeasureSpec::makeMeasureSpec(100, MeasureSpec::EXACTLY));
    EXPECT_EQ(30, child->getMeasuredHeight());
    EXPECT_EQ(100, child->getMeasuredWidth());
    delete child;
}

// CTS testMeasureChildWithMargins: same, margin-aware.
TEST_F(ScrollViewCts, MeasureChildWithMargins) {
    MockScrollView sv(mCtx);
    DesiredView* child = new DesiredView(mCtx);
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
    delete child;
}

// CTS testMeasureSpecs: the spy records (EXACTLY 150, UNSPECIFIED 100).
// Default child LayoutParams are FrameLayout MATCH_PARENT/MATCH_PARENT.
TEST_F(ScrollViewCts, MeasureSpecs) {
    MockScrollView sv(mCtx);
    DesiredView* child = new DesiredView(mCtx);
    sv.addView(child);
    sv.measureChildPublic(child,
            MeasureSpec::makeMeasureSpec(150, MeasureSpec::EXACTLY),
            MeasureSpec::makeMeasureSpec(100, MeasureSpec::EXACTLY));
    EXPECT_EQ(MeasureSpec::makeMeasureSpec(150, MeasureSpec::EXACTLY),
              child->lastWidthSpec);
    EXPECT_EQ(MeasureSpec::makeMeasureSpec(100, MeasureSpec::UNSPECIFIED),
              child->lastHeightSpec);
}

TEST_F(ScrollViewCts, MeasureSpecsWithPadding) {
    MockScrollView sv(mCtx);
    sv.setPadding(3, 5, 7, 11);
    DesiredView* child = new DesiredView(mCtx);
    sv.addView(child);
    sv.measureChildPublic(child,
            MeasureSpec::makeMeasureSpec(150, MeasureSpec::EXACTLY),
            MeasureSpec::makeMeasureSpec(100, MeasureSpec::EXACTLY));
    EXPECT_EQ(MeasureSpec::makeMeasureSpec(140, MeasureSpec::EXACTLY),
              child->lastWidthSpec);
    EXPECT_EQ(MeasureSpec::makeMeasureSpec(84, MeasureSpec::UNSPECIFIED),
              child->lastHeightSpec);
}

TEST_F(ScrollViewCts, MeasureSpecsWithMargins) {
    MockScrollView sv(mCtx);
    DesiredView* child = new DesiredView(mCtx);
    sv.addView(child);
    sv.measureChildWithMarginsPublic(child,
            MeasureSpec::makeMeasureSpec(150, MeasureSpec::EXACTLY), 20,
            MeasureSpec::makeMeasureSpec(100, MeasureSpec::EXACTLY), 15);
    EXPECT_EQ(MeasureSpec::makeMeasureSpec(130, MeasureSpec::EXACTLY),
              child->lastWidthSpec);
    EXPECT_EQ(MeasureSpec::makeMeasureSpec(85, MeasureSpec::UNSPECIFIED),
              child->lastHeightSpec);
}

TEST_F(ScrollViewCts, MeasureSpecsWithMarginsAndPadding) {
    MockScrollView sv(mCtx);
    sv.setPadding(3, 5, 7, 11);
    DesiredView* child = new DesiredView(mCtx);
    sv.addView(child);
    sv.measureChildWithMarginsPublic(child,
            MeasureSpec::makeMeasureSpec(150, MeasureSpec::EXACTLY), 20,
            MeasureSpec::makeMeasureSpec(100, MeasureSpec::EXACTLY), 15);
    EXPECT_EQ(MeasureSpec::makeMeasureSpec(120, MeasureSpec::EXACTLY),
              child->lastWidthSpec);
    EXPECT_EQ(MeasureSpec::makeMeasureSpec(69, MeasureSpec::UNSPECIFIED),
              child->lastHeightSpec);
}

TEST_F(ScrollViewCts, MeasureSpecsWithMarginsAndNoHintWidth) {
    MockScrollView sv(mCtx);
    DesiredView* child = new DesiredView(mCtx);
    sv.addView(child);
    sv.measureChildWithMarginsPublic(child,
            MeasureSpec::makeMeasureSpec(150, MeasureSpec::EXACTLY), 20,
            MeasureSpec::makeMeasureSpec(0, MeasureSpec::UNSPECIFIED), 15);
    EXPECT_EQ(MeasureSpec::makeMeasureSpec(130, MeasureSpec::EXACTLY),
              child->lastWidthSpec);
    EXPECT_EQ(MeasureSpec::makeMeasureSpec(0, MeasureSpec::UNSPECIFIED),
              child->lastHeightSpec);
}

// CTS testFillViewport: the child is stretched to the viewport height.
TEST_F(ScrollViewCts, FillViewport) {
    MockScrollView sv(mCtx);
    sv.setFillViewport(true);

    DesiredView* child = new DesiredView(mCtx);
    child->setLayoutParams(new ViewGroup::LayoutParams(100, 100));
    sv.addView(child);
    sv.measure(MeasureSpec::makeMeasureSpec(100, MeasureSpec::EXACTLY),
               MeasureSpec::makeMeasureSpec(150, MeasureSpec::EXACTLY));
    EXPECT_EQ(150, child->getMeasuredHeight());
    EXPECT_EQ(100, child->getMeasuredWidth());

    sv.layout(0, 0, 100, 150);
    EXPECT_EQ(0, child->getTop());
}

// CTS testFillViewportWithScrollViewPadding: 133 = 150 - (10+7); the child
// lands below the top padding.
TEST_F(ScrollViewCts, FillViewportWithScrollViewPadding) {
    MockScrollView sv(mCtx);
    sv.setFillViewport(true);
    sv.setPadding(3, 10, 5, 7);

    DesiredView* child = new DesiredView(mCtx);
    child->setLayoutParams(new ViewGroup::LayoutParams(10, 10));
    child->setDesiredHeight(30);
    sv.addView(child);
    sv.measure(MeasureSpec::makeMeasureSpec(100, MeasureSpec::EXACTLY),
               MeasureSpec::makeMeasureSpec(150, MeasureSpec::EXACTLY));
    EXPECT_EQ(133, child->getMeasuredHeight());
    EXPECT_EQ(10, child->getMeasuredWidth());

    sv.layout(0, 0, 100, 150);
    EXPECT_EQ(10, child->getTop());
}

// CTS testFillViewportWithChildMargins: margin-inclusive heightPadding.
TEST_F(ScrollViewCts, FillViewportWithChildMargins) {
    MockScrollView sv(mCtx);
    sv.setFillViewport(true);

    DesiredView* child = new DesiredView(mCtx);
    FrameLayout::LayoutParams* lp = new FrameLayout::LayoutParams(10, 10);
    lp->leftMargin = 3;
    lp->topMargin = 10;
    lp->rightMargin = 5;
    lp->bottomMargin = 7;
    child->setDesiredHeight(30);
    child->setLayoutParams(lp);
    sv.addView(child);
    sv.measure(MeasureSpec::makeMeasureSpec(100, MeasureSpec::EXACTLY),
               MeasureSpec::makeMeasureSpec(150, MeasureSpec::EXACTLY));
    EXPECT_EQ(133, child->getMeasuredHeight());
    EXPECT_EQ(10, child->getMeasuredWidth());

    sv.layout(0, 0, 100, 150);
    EXPECT_EQ(10, child->getTop());
}

// CTS testFillViewportWithScrollViewPaddingAlreadyFills: the child measures
// its desired 175 (the FrameLayout pass routes through ScrollView::
// measureChildWithMargins -> UNSPECIFIED height), is NOT shrunk, and starts
// below the top padding.
TEST_F(ScrollViewCts, FillViewportWithScrollViewPaddingAlreadyFills) {
    MockScrollView sv(mCtx);
    sv.setFillViewport(true);
    sv.setPadding(3, 10, 5, 7);

    DesiredView* child = new DesiredView(mCtx);
    child->setDesiredHeight(175);
    sv.addView(child);
    sv.measure(MeasureSpec::makeMeasureSpec(100, MeasureSpec::EXACTLY),
               MeasureSpec::makeMeasureSpec(150, MeasureSpec::EXACTLY));
    EXPECT_EQ(92, child->getMeasuredWidth());
    EXPECT_EQ(175, child->getMeasuredHeight());

    sv.layout(0, 0, 100, 150);
    EXPECT_EQ(10, child->getTop());
}

// CTS testFillViewportWithChildMarginsAlreadyFills: 92 = 100 - (3+5).
TEST_F(ScrollViewCts, FillViewportWithChildMarginsAlreadyFills) {
    MockScrollView sv(mCtx);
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
    child->setDesiredHeight(175);
    sv.addView(child);
    sv.measure(MeasureSpec::makeMeasureSpec(100, MeasureSpec::EXACTLY),
               MeasureSpec::makeMeasureSpec(150, MeasureSpec::EXACTLY));
    EXPECT_EQ(92, child->getMeasuredWidth());
    EXPECT_EQ(175, child->getMeasuredHeight());

    sv.layout(0, 0, 100, 150);
    EXPECT_EQ(10, child->getTop());
}

// CTS testPageScroll: one viewport per page, false at both ends.
TEST_F(ScrollViewCts, PageScroll) {
    Window* host = new Window(&App::getInstance(), 0, 0, -1, -1);
    MockScrollView sv(mCtx);
    sv.addView(buildColumn(mCtx));
    sv.setSmoothScrollingEnabled(false);
    measureAndLayout(&sv, PAGE_WIDTH, PAGE_HEIGHT, host);
    EXPECT_EQ(0, sv.getScrollY());

    EXPECT_TRUE(sv.pageScroll(View::FOCUS_DOWN));
    EXPECT_NEAR(PAGE_HEIGHT, sv.getScrollY(), TOLERANCE);

    EXPECT_TRUE(sv.pageScroll(View::FOCUS_DOWN));
    EXPECT_NEAR(PAGE_HEIGHT * 2, sv.getScrollY(), TOLERANCE);

    sv.scrollTo(PAGE_WIDTH, SCROLL_BOTTOM);
    EXPECT_FALSE(sv.pageScroll(View::FOCUS_DOWN));
    EXPECT_NEAR(SCROLL_BOTTOM, sv.getScrollY(), TOLERANCE);

    EXPECT_TRUE(sv.pageScroll(View::FOCUS_UP));
    EXPECT_NEAR(SCROLL_BOTTOM - PAGE_HEIGHT, sv.getScrollY(), TOLERANCE);

    EXPECT_TRUE(sv.pageScroll(View::FOCUS_UP));
    EXPECT_NEAR(SCROLL_BOTTOM - PAGE_HEIGHT * 2, sv.getScrollY(), TOLERANCE);

    sv.scrollTo(PAGE_WIDTH, 0);
    EXPECT_FALSE(sv.pageScroll(View::FOCUS_UP));
    EXPECT_EQ(0, sv.getScrollY());
}

// CTS testFullScroll: lands exactly at both content ends, false when there.
TEST_F(ScrollViewCts, FullScroll) {
    Window* host = new Window(&App::getInstance(), 0, 0, -1, -1);
    MockScrollView sv(mCtx);
    sv.addView(buildColumn(mCtx));
    sv.setSmoothScrollingEnabled(false);
    measureAndLayout(&sv, PAGE_WIDTH, PAGE_HEIGHT, host);
    EXPECT_EQ(0, sv.getScrollY());

    EXPECT_TRUE(sv.fullScroll(View::FOCUS_DOWN));
    EXPECT_EQ(SCROLL_BOTTOM, sv.getScrollY());

    EXPECT_FALSE(sv.fullScroll(View::FOCUS_DOWN));
    EXPECT_EQ(SCROLL_BOTTOM, sv.getScrollY());

    EXPECT_TRUE(sv.fullScroll(View::FOCUS_UP));
    EXPECT_EQ(0, sv.getScrollY());

    EXPECT_FALSE(sv.fullScroll(View::FOCUS_UP));
    EXPECT_EQ(0, sv.getScrollY());
}

// CTS testArrowScroll: maxJump (=height/2) steps to the exact end and back
// (non-focusable cells, like the hsv sibling); false beyond the ends. The
// guard bounds a regression into a failure, not a hang.
TEST_F(ScrollViewCts, ArrowScroll) {
    Window* host = new Window(&App::getInstance(), 0, 0, -1, -1);
    MockScrollView sv(mCtx);
    sv.addView(buildColumn(mCtx));
    sv.setSmoothScrollingEnabled(false);
    measureAndLayout(&sv, PAGE_WIDTH, PAGE_HEIGHT, host);
    EXPECT_EQ(0, sv.getScrollY());

    int y = sv.getScrollY();
    int guard = 0;
    while (SCROLL_BOTTOM != y && guard++ < 400) {
        EXPECT_TRUE(sv.arrowScroll(View::FOCUS_DOWN));
        EXPECT_LE(y, sv.getScrollY());
        y = sv.getScrollY();
    }
    EXPECT_EQ(SCROLL_BOTTOM, sv.getScrollY());
    EXPECT_FALSE(sv.arrowScroll(View::FOCUS_DOWN));
    EXPECT_EQ(SCROLL_BOTTOM, sv.getScrollY());

    y = sv.getScrollY();
    while (0 != y && guard++ < 800) {
        EXPECT_TRUE(sv.arrowScroll(View::FOCUS_UP));
        EXPECT_GE(y, sv.getScrollY());
        y = sv.getScrollY();
    }
    EXPECT_EQ(0, sv.getScrollY());
    EXPECT_FALSE(sv.arrowScroll(View::FOCUS_UP));
    EXPECT_EQ(0, sv.getScrollY());
}

// CTS testKeyPageUpDownScroll: PAGE_DOWN walks monotonically to the bottom,
// PAGE_UP back to zero; the UP events are not consumed.
TEST_F(ScrollViewCts, KeyPageUpDownScroll) {
    Window* host = new Window(&App::getInstance(), 0, 0, -1, -1);
    MockScrollView sv(mCtx);
    sv.addView(buildColumn(mCtx));
    sv.setSmoothScrollingEnabled(false);
    measureAndLayout(&sv, PAGE_WIDTH, PAGE_HEIGHT, host);
    EXPECT_EQ(0, sv.getScrollY());

    int y = sv.getScrollY();
    int guard = 0;
    while (SCROLL_BOTTOM != y && guard++ < 20) {
        KeyEvent* down = keyEvent(KeyEvent::ACTION_DOWN, KeyEvent::KEYCODE_PAGE_DOWN);
        KeyEvent* up = keyEvent(KeyEvent::ACTION_UP, KeyEvent::KEYCODE_PAGE_DOWN);
        EXPECT_TRUE(sv.dispatchKeyEvent(*down));
        EXPECT_FALSE(sv.dispatchKeyEvent(*up));
        delete down;
        delete up;
        pumpUntilIdle(100);
        EXPECT_LE(y, sv.getScrollY());
        y = sv.getScrollY();
    }
    EXPECT_EQ(SCROLL_BOTTOM, sv.getScrollY());
    EXPECT_FALSE(sv.arrowScroll(View::FOCUS_DOWN));

    y = sv.getScrollY();
    guard = 0;
    while (0 != y && guard++ < 40) {
        KeyEvent* down = keyEvent(KeyEvent::ACTION_DOWN, KeyEvent::KEYCODE_PAGE_UP);
        KeyEvent* up = keyEvent(KeyEvent::ACTION_UP, KeyEvent::KEYCODE_PAGE_UP);
        EXPECT_TRUE(sv.dispatchKeyEvent(*down));
        EXPECT_FALSE(sv.dispatchKeyEvent(*up));
        delete down;
        delete up;
        pumpUntilIdle(100);
        EXPECT_GE(y, sv.getScrollY());
        y = sv.getScrollY();
    }
    EXPECT_EQ(0, sv.getScrollY());
    EXPECT_FALSE(sv.arrowScroll(View::FOCUS_UP));
}

// CTS testKeyHomeEndScroll: MOVE_END scrolls to the content bottom,
// MOVE_HOME back to the top (smooth scrolling off -> synchronous).
TEST_F(ScrollViewCts, KeyHomeEndScroll) {
    Window* host = new Window(&App::getInstance(), 0, 0, -1, -1);
    MockScrollView sv(mCtx);
    sv.addView(buildColumn(mCtx));
    sv.setSmoothScrollingEnabled(false);
    measureAndLayout(&sv, PAGE_WIDTH, PAGE_HEIGHT, host);
    EXPECT_EQ(0, sv.getScrollY());

    KeyEvent* endDown = keyEvent(KeyEvent::ACTION_DOWN, KeyEvent::KEYCODE_MOVE_END);
    KeyEvent* endUp = keyEvent(KeyEvent::ACTION_UP, KeyEvent::KEYCODE_MOVE_END);
    EXPECT_TRUE(sv.dispatchKeyEvent(*endDown));
    EXPECT_FALSE(sv.dispatchKeyEvent(*endUp));
    delete endDown;
    delete endUp;
    pumpUntilIdle(200);
    EXPECT_EQ(SCROLL_BOTTOM, sv.getScrollY());

    KeyEvent* homeDown = keyEvent(KeyEvent::ACTION_DOWN, KeyEvent::KEYCODE_MOVE_HOME);
    KeyEvent* homeUp = keyEvent(KeyEvent::ACTION_UP, KeyEvent::KEYCODE_MOVE_HOME);
    EXPECT_TRUE(sv.dispatchKeyEvent(*homeDown));
    EXPECT_FALSE(sv.dispatchKeyEvent(*homeUp));
    delete homeDown;
    delete homeUp;
    pumpUntilIdle(200);
    EXPECT_EQ(0, sv.getScrollY());
}

// CTS testKeySpaceScroll: SPACE pages down at the top; SHIFT+SPACE pages up
// from the bottom.
TEST_F(ScrollViewCts, KeySpaceScroll) {
    Window* host = new Window(&App::getInstance(), 0, 0, -1, -1);
    MockScrollView sv(mCtx);
    sv.addView(buildColumn(mCtx));
    sv.setSmoothScrollingEnabled(false);
    measureAndLayout(&sv, PAGE_WIDTH, PAGE_HEIGHT, host);
    EXPECT_EQ(0, sv.getScrollY());

    // SPACE at the top
    KeyEvent* spaceDown = keyEvent(KeyEvent::ACTION_DOWN, KeyEvent::KEYCODE_SPACE);
    KeyEvent* spaceUp = keyEvent(KeyEvent::ACTION_UP, KeyEvent::KEYCODE_SPACE);
    EXPECT_TRUE(sv.dispatchKeyEvent(*spaceDown));
    sv.dispatchKeyEvent(*spaceUp);
    delete spaceDown;
    delete spaceUp;
    pumpUntilIdle(200);
    EXPECT_NEAR(PAGE_HEIGHT, sv.getScrollY(), TOLERANCE);

    sv.scrollTo(PAGE_WIDTH, SCROLL_BOTTOM);

    // SHIFT + SPACE at the bottom
    KeyEvent* shiftDown = keyEvent(KeyEvent::ACTION_DOWN, KeyEvent::KEYCODE_SPACE,
            KeyEvent::META_SHIFT_ON);
    KeyEvent* shiftUp = keyEvent(KeyEvent::ACTION_UP, KeyEvent::KEYCODE_SPACE,
            KeyEvent::META_SHIFT_ON);
    EXPECT_TRUE(sv.dispatchKeyEvent(*shiftDown));
    sv.dispatchKeyEvent(*shiftUp);
    delete shiftDown;
    delete shiftUp;
    pumpUntilIdle(200);
    EXPECT_NEAR(SCROLL_BOTTOM - PAGE_HEIGHT, sv.getScrollY(), TOLERANCE);
}

// CTS testSmoothScrollBy: animates to the clamped target and back; X never
// scrolls (startScroll keeps dx = 0).
TEST_F(ScrollViewCts, SmoothScrollBy) {
    Window* host = new Window(&App::getInstance(), 0, 0, -1, -1);
    MockScrollView sv(mCtx);
    sv.addView(buildColumn(mCtx));
    measureAndLayout(&sv, PAGE_WIDTH, PAGE_HEIGHT, host);
    EXPECT_EQ(0, sv.getScrollX());
    EXPECT_EQ(0, sv.getScrollY());

    sv.smoothScrollBy(SCROLL_RIGHT, SCROLL_BOTTOM);
    EXPECT_TRUE(pumpScroll(&sv, [&] { return sv.getScrollY() == SCROLL_BOTTOM; }));
    EXPECT_EQ(0, sv.getScrollX());
    EXPECT_EQ(SCROLL_BOTTOM, sv.getScrollY());

    sv.smoothScrollBy(-SCROLL_RIGHT, -SCROLL_BOTTOM);
    EXPECT_TRUE(pumpScroll(&sv, [&] { return sv.getScrollY() == 0; }));
    EXPECT_EQ(0, sv.getScrollX());
    EXPECT_EQ(0, sv.getScrollY());
}

// CTS testSmoothScrollTo.
TEST_F(ScrollViewCts, SmoothScrollTo) {
    Window* host = new Window(&App::getInstance(), 0, 0, -1, -1);
    MockScrollView sv(mCtx);
    sv.addView(buildColumn(mCtx));
    measureAndLayout(&sv, PAGE_WIDTH, PAGE_HEIGHT, host);
    EXPECT_EQ(0, sv.getScrollX());
    EXPECT_EQ(0, sv.getScrollY());

    sv.smoothScrollTo(SCROLL_RIGHT, SCROLL_BOTTOM);
    EXPECT_TRUE(pumpScroll(&sv, [&] { return sv.getScrollY() == SCROLL_BOTTOM; }));
    EXPECT_EQ(0, sv.getScrollX());
    EXPECT_EQ(SCROLL_BOTTOM, sv.getScrollY());

    sv.smoothScrollTo(PAGE_WIDTH, PAGE_HEIGHT);
    EXPECT_TRUE(pumpScroll(&sv, [&] { return sv.getScrollY() == PAGE_HEIGHT; }));
    EXPECT_EQ(0, sv.getScrollX());
    EXPECT_EQ(PAGE_HEIGHT, sv.getScrollY());
}

// CTS testComputeScrollDeltaToGetChildRectOnScreen: a rect within the fading
// edge needs no delta; one just past it scrolls by the overshoot. Java
// Rect(l,t,r,b) -> cdroid Rect(l,t,w,h).
TEST_F(ScrollViewCts, ComputeScrollDeltaToGetChildRectOnScreen) {
    MockScrollView sv(mCtx);
    sv.setSmoothScrollingEnabled(false);
    sv.setVerticalFadingEdgeEnabled(true);
    sv.setFadingEdgeLength(10);
    sv.addView(buildColumn(mCtx));
    measureAndLayout(&sv, PAGE_WIDTH, PAGE_HEIGHT);
    const int edge = sv.getVerticalFadingEdgeLength();
    ASSERT_EQ(10, edge);

    Rect rect;
    rect.set(0, 0, 0, 0);
    EXPECT_EQ(0, sv.computeScrollDeltaToGetChildRectOnScreenPublic(rect));

    rect.set(0, edge, 0, PAGE_HEIGHT - edge);
    EXPECT_EQ(0, sv.computeScrollDeltaToGetChildRectOnScreenPublic(rect));

    sv.scrollTo(0, 0);
    rect.set(0, edge + 1, 0, PAGE_HEIGHT - edge - 1);
    EXPECT_EQ(edge, sv.computeScrollDeltaToGetChildRectOnScreenPublic(rect));
}

// CTS testComputeVerticalScrollRange: the range is the content height; an
// empty un-laid-out scroller reports 0.
TEST_F(ScrollViewCts, ComputeVerticalScrollRange) {
    MockScrollView sv(mCtx);
    sv.addView(buildColumn(mCtx));
    measureAndLayout(&sv, PAGE_WIDTH, PAGE_HEIGHT);
    EXPECT_GT(sv.getChildCount(), (size_t) 0);
    EXPECT_NEAR(ITEM_HEIGHT * ITEM_COUNT, sv.computeVerticalScrollRangePublic(), TOLERANCE);

    MockScrollView empty(mCtx);
    EXPECT_EQ((size_t) 0, empty.getChildCount());
    EXPECT_EQ(0, empty.computeVerticalScrollRangePublic());
}

// CTS testRequestChildFocus: focusing a child scrolls to it (immediate,
// smooth scrolling disabled).
TEST_F(ScrollViewCts, RequestChildFocus) {
    MockScrollView sv(mCtx);
    sv.setSmoothScrollingEnabled(false);
    LinearLayout* column = buildColumn(mCtx);
    sv.addView(column);
    measureAndLayout(&sv, PAGE_WIDTH, PAGE_HEIGHT);
    View* firstChild = column->getChildAt(0);
    View* lastChild = column->getChildAt(ITEM_COUNT - 1);
    firstChild->requestFocus();

    int scrollY = sv.getScrollY();
    sv.requestChildFocus(lastChild, lastChild);
    // check scrolling to the child which wants focus
    EXPECT_GT(sv.getScrollY(), scrollY);

    scrollY = sv.getScrollY();
    sv.requestChildFocus(firstChild, firstChild);
    // check scrolling to the child which wants focus
    EXPECT_LT(sv.getScrollY(), scrollY);
}

// CTS testRequestChildRectangleOnScreen: a rect already visible is declined;
// a bottom-corner rect scrolls by exactly the fading-edge length.
TEST_F(ScrollViewCts, RequestChildRectangleOnScreen) {
    MockScrollView sv(mCtx);
    sv.setSmoothScrollingEnabled(false);
    sv.setVerticalFadingEdgeEnabled(true);
    sv.setFadingEdgeLength(10);
    LinearLayout* column = buildColumn(mCtx);
    sv.addView(column);
    measureAndLayout(&sv, PAGE_WIDTH, PAGE_HEIGHT);
    const int edge = sv.getVerticalFadingEdgeLength();
    ASSERT_EQ(10, edge);
    View* child = column->getChildAt(0);
    const int orgRectSize = 10;   // 10 * density, raw px here

    // Java Rect(0,0,10,10) / (240,90,250,100) -> cdroid (l,t,w,h).
    Rect originalRect;
    originalRect.set(0, 0, orgRectSize, orgRectSize);
    Rect newRect;
    newRect.set(ITEM_WIDTH - orgRectSize, ITEM_HEIGHT - orgRectSize,
            orgRectSize, orgRectSize);

    EXPECT_FALSE(sv.requestChildRectangleOnScreenPublic(child, originalRect, true));
    EXPECT_EQ(0, sv.getScrollX());
    EXPECT_EQ(0, sv.getScrollY());

    EXPECT_TRUE(sv.requestChildRectangleOnScreenPublic(child, newRect, true));
    EXPECT_EQ(0, sv.getScrollX());
    EXPECT_EQ(edge, sv.getScrollY());
}

// CTS testRequestLayout.
TEST_F(ScrollViewCts, RequestLayout) {
    MockScrollView sv(mCtx);
    sv.requestLayout();
    EXPECT_TRUE(sv.isLayoutRequested());
}

// CTS testFling: flings down then up (2000 px/s; the CTS converts 2000dp,
// the port stage is in raw pixels). The direction + movement check is the
// stable contract (the CTS quiescence wait is a polling nicety).
TEST_F(ScrollViewCts, Fling) {
    Window* host = new Window(&App::getInstance(), 0, 0, -1, -1);
    MockScrollView sv(mCtx);
    sv.addView(buildColumn(mCtx));
    sv.setSmoothScrollingEnabled(true);
    measureAndLayout(&sv, PAGE_WIDTH, PAGE_HEIGHT, host);
    EXPECT_EQ(0, sv.getScrollY());

    // fling towards bottom
    sv.fling(2000);
    EXPECT_TRUE(pumpScroll(&sv, [&] { return sv.getScrollY() > 0; }));

    // fling towards top
    const int currentY = sv.getScrollY();
    sv.fling(-2000);
    EXPECT_TRUE(pumpScroll(&sv, [&] { return sv.getScrollY() < currentY; }));
}

// CTS testScrollTo: X clamps to [0, content - viewport] over the 250-wide
// column; Y to [0, 1400]; negatives clamp to 0.
TEST_F(ScrollViewCts, ScrollTo) {
    MockScrollView sv(mCtx);
    sv.setSmoothScrollingEnabled(false);
    LinearLayout* column = buildColumn(mCtx);
    column->setLayoutParams(new FrameLayout::LayoutParams(
            ITEM_WIDTH, ViewGroup::LayoutParams::WRAP_CONTENT));
    sv.addView(column);
    measureAndLayout(&sv, PAGE_WIDTH, PAGE_HEIGHT);
    ASSERT_EQ(PAGE_WIDTH, sv.getWidth());
    ASSERT_EQ(PAGE_HEIGHT, sv.getHeight());
    ASSERT_EQ(ITEM_WIDTH, column->getWidth());
    ASSERT_EQ(ITEM_HEIGHT * ITEM_COUNT, column->getHeight());

    sv.scrollTo(10, 10);
    EXPECT_EQ(10, sv.getScrollY());
    EXPECT_EQ(10, sv.getScrollX());

    sv.scrollTo(PAGE_WIDTH, PAGE_HEIGHT);
    EXPECT_EQ(PAGE_HEIGHT, sv.getScrollY());
    EXPECT_EQ(PAGE_WIDTH, sv.getScrollX());

    sv.scrollTo(SCROLL_RIGHT, SCROLL_BOTTOM);
    EXPECT_EQ(SCROLL_BOTTOM, sv.getScrollY());
    EXPECT_EQ(SCROLL_RIGHT, sv.getScrollX());

    // reach the top and left
    sv.scrollTo(-10, -10);
    EXPECT_EQ(0, sv.getScrollY());
    EXPECT_EQ(0, sv.getScrollX());
}

// CTS testGetVerticalFadingEdgeStrengths: strengths stay in [0, 1], with or
// without children.
TEST_F(ScrollViewCts, GetVerticalFadingEdgeStrengths) {
    MockScrollView sv(mCtx);
    sv.addView(buildColumn(mCtx));
    measureAndLayout(&sv, PAGE_WIDTH, PAGE_HEIGHT);
    EXPECT_GT(sv.getChildCount(), (size_t) 0);
    EXPECT_LE(sv.getTopFadingEdgeStrengthPublic(), 1.0f);
    EXPECT_GE(sv.getTopFadingEdgeStrengthPublic(), 0.0f);
    EXPECT_LE(sv.getBottomFadingEdgeStrengthPublic(), 1.0f);
    EXPECT_GE(sv.getBottomFadingEdgeStrengthPublic(), 0.0f);

    MockScrollView empty(mCtx);
    EXPECT_EQ((size_t) 0, empty.getChildCount());
    EXPECT_LE(empty.getTopFadingEdgeStrengthPublic(), 1.0f);
    EXPECT_GE(empty.getTopFadingEdgeStrengthPublic(), 0.0f);
    EXPECT_LE(empty.getBottomFadingEdgeStrengthPublic(), 1.0f);
    EXPECT_GE(empty.getBottomFadingEdgeStrengthPublic(), 0.0f);
}

// CTS testScrollDescendant: scrollToDescendant lands the last child exactly
// (14 * 100), X stays 0. (scrollToDescendant is public in the port.)
TEST_F(ScrollViewCts, ScrollDescendant) {
    Window* host = new Window(&App::getInstance(), 0, 0, -1, -1);
    MockScrollView sv(mCtx);
    sv.setSmoothScrollingEnabled(false);
    LinearLayout* column = buildColumn(mCtx);
    sv.addView(column);
    measureAndLayout(&sv, PAGE_WIDTH, PAGE_HEIGHT, host);
    EXPECT_EQ(0, sv.getScrollX());
    EXPECT_EQ(0, sv.getScrollY());

    View* lastChild = column->getChildAt(ITEM_COUNT - 1);
    const int lastChildTop = (ITEM_COUNT - 1) * ITEM_HEIGHT;   // 1400
    sv.scrollToDescendant(lastChild);
    pumpUntilIdle(200);
    EXPECT_EQ(0, sv.getScrollX());
    EXPECT_EQ(lastChildTop, sv.getScrollY());
}

// CTS testEdgeEffectColors: the accessors round-trip; the default matches a
// fresh EdgeEffect's color.
TEST_F(ScrollViewCts, EdgeEffectColors) {
    MockScrollView sv(mCtx);
    const int defaultColor = EdgeEffect(mCtx).getColor();
    EXPECT_EQ(sv.getTopEdgeEffectColor(), defaultColor);
    EXPECT_EQ(sv.getBottomEdgeEffectColor(), defaultColor);

    sv.setEdgeEffectColor(0xFF0000FF);   // Color.BLUE
    EXPECT_EQ(sv.getTopEdgeEffectColor(), 0xFF0000FF);
    EXPECT_EQ(sv.getBottomEdgeEffectColor(), 0xFF0000FF);

    sv.setTopEdgeEffectColor(0xFFFF0000);   // Color.RED
    EXPECT_EQ(sv.getTopEdgeEffectColor(), 0xFFFF0000);
    EXPECT_EQ(sv.getBottomEdgeEffectColor(), 0xFF0000FF);

    sv.setBottomEdgeEffectColor(0xFF00FF00);   // Color.GREEN
    EXPECT_EQ(sv.getTopEdgeEffectColor(), 0xFFFF0000);
    EXPECT_EQ(sv.getBottomEdgeEffectColor(), 0xFF00FF00);
}

// API-31 stretch tests: distance and callbacks are observed on real effects.
TEST_F(ScrollViewCts, StretchAtTop) {
    StretchScene scene(mCtx);
    auto* edge = scene.setEdge<NoReleaseEdgeEffect>(false);
    scene.drag(300, 160, 20);
    EXPECT_TRUE(edge->onPullDistanceCalled);
    EXPECT_GT(edge->getDistance(), 0.f);
}

TEST_F(ScrollViewCts, StretchAtBottom) {
    StretchScene scene(mCtx);
    scene.scroll->scrollToEnd();
    auto* edge = scene.setEdge<NoReleaseEdgeEffect>(true);
    scene.drag(-300, 160, 20);
    EXPECT_TRUE(edge->onPullDistanceCalled);
    EXPECT_GT(edge->getDistance(), 0.f);
}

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

TEST_F(ScrollViewCts, StretchAtTopAndCatch) {
    StretchScene scene(mCtx);
    checkDragAndHold(scene, false, 3000);
}

TEST_F(ScrollViewCts, StretchAtBottomAndCatch) {
    StretchScene scene(mCtx);
    checkDragAndHold(scene, true, -300);
}

TEST_F(ScrollViewCts, RequestDisallowInterceptTouchEventNotCalled) {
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

TEST_F(ScrollViewCts, FlingWhileStretchedTop) {
    StretchScene scene(mCtx);
    auto* edge = scene.setEdge<CaptureOnAbsorbEdgeEffect>(false);
    scene.drag(300, 16, 4);
    EXPECT_GT(edge->onAbsorbVelocity, 0);
}

TEST_F(ScrollViewCts, FlingWhileStretchedBottom) {
    StretchScene scene(mCtx);
    scene.scroll->scrollToEnd();
    auto* edge = scene.setEdge<CaptureOnAbsorbEdgeEffect>(true);
    scene.drag(-300, 16, 4);
    EXPECT_GT(edge->onAbsorbVelocity, 0);
}

static void checkFlingOutOfStretch(StretchScene& scene, bool bottom) {
    if (bottom) scene.scroll->scrollToEnd();
    const int initialY = bottom ? STRETCH_SCROLL_END : 0;
    auto* edge = scene.setEdge<NoReleaseEdgeEffect>(bottom);
    scene.dragAndHold(*edge, bottom ? -3000 : 3000, nullptr,
            [&] { EXPECT_NE(edge->getDistance(), 0.f); });
    edge->onReleaseCalled = false;
    EXPECT_EQ(initialY, scene.scroll->getScrollY());
    scene.scroll->fling(bottom ? -10000 : 10000);
    EXPECT_FALSE(edge->onReleaseCalled);
    EXPECT_NE(edge->getDistance(), 0.f);
    EXPECT_EQ(initialY, scene.scroll->getScrollY());
    EXPECT_TRUE(pumpScroll(scene.scroll, [&] { return edge->getDistance() == 0.f; }, 1000));
    EXPECT_TRUE(pumpScroll(scene.scroll, [&] { return scene.scroll->getScrollY() != initialY; }, 1000));
}

TEST_F(ScrollViewCts, FlingUpWhileStretchedAtTop) {
    StretchScene scene(mCtx);
    checkFlingOutOfStretch(scene, false);
}

TEST_F(ScrollViewCts, FlingDownWhileStretchedAtBottom) {
    StretchScene scene(mCtx);
    checkFlingOutOfStretch(scene, true);
}

#define SURFACEVIEW_SKIP(case_name, note) \
TEST_F(ScrollViewCts, case_name) { \
    GTEST_SKIP() << "framework gap: SurfaceView is not ported (src/gui has no" \
                    " surface view class)" note; \
}

SURFACEVIEW_SKIP(SurfaceViewStretchAtEnd, " (SurfaceView content stretch).")
SURFACEVIEW_SKIP(SurfaceViewStretchAtEndWithScale, " (scaled SurfaceView stretch).")

// =============================================================================
// The rotary / mouse cases observe the edge synchronously, before a frame can
// advance its release animation, as in the CTS UI-thread assertions.
// =============================================================================

// AOSP scrollFromRotaryStretchesTop.
TEST_F(ScrollViewCts, ScrollFromRotaryStretchesTop) {
    StretchScene scene(mCtx);
    EXPECT_EQ(0, scene.scroll->getScrollY());
    auto* edge = scene.setEdge<CaptureOnReleaseEdgeEffect>(false);

    MotionEvent* event = createScrollEvent(2.f, InputDevice::SOURCE_ROTARY_ENCODER);
    EXPECT_TRUE(scene.scroll->dispatchGenericMotionEvent(*event));
    event->recycle();
    EXPECT_FALSE(edge->isFinished());
    EXPECT_GT(edge->getDistance(), 0.f);
    EXPECT_TRUE(edge->onReleaseCalled);
    EXPECT_EQ(0, scene.scroll->getScrollY());   // clamped at the top
}

// AOSP scrollFromMouseDoesNotStretchTop.
TEST_F(ScrollViewCts, ScrollFromMouseDoesNotStretchTop) {
    StretchScene scene(mCtx);
    EXPECT_EQ(0, scene.scroll->getScrollY());
    auto* edge = scene.setEdge<CaptureOnReleaseEdgeEffect>(false);

    MotionEvent* event = createScrollEvent(2.f, InputDevice::SOURCE_MOUSE);
    EXPECT_FALSE(scene.scroll->dispatchGenericMotionEvent(*event));
    event->recycle();
    EXPECT_TRUE(edge->isFinished());
    EXPECT_FALSE(edge->onReleaseCalled);
    EXPECT_EQ(0, scene.scroll->getScrollY());
}

// AOSP scrollFromRotaryStretchesBottom.
TEST_F(ScrollViewCts, ScrollFromRotaryStretchesBottom) {
    StretchScene scene(mCtx);
    scene.scroll->scrollToEnd();
    EXPECT_EQ(STRETCH_SCROLL_END, scene.scroll->getScrollY());
    auto* edge = scene.setEdge<CaptureOnReleaseEdgeEffect>(true);

    MotionEvent* event = createScrollEvent(-2.f, InputDevice::SOURCE_ROTARY_ENCODER);
    EXPECT_TRUE(scene.scroll->dispatchGenericMotionEvent(*event));
    event->recycle();
    EXPECT_FALSE(edge->isFinished());
    EXPECT_GT(edge->getDistance(), 0.f);
    EXPECT_TRUE(edge->onReleaseCalled);
    EXPECT_EQ(STRETCH_SCROLL_END, scene.scroll->getScrollY());   // clamped at the end
}

// AOSP scrollFromMouseDoesNotStretchBottom (includes the CTS's live 210
// check after scrollToEnd).
TEST_F(ScrollViewCts, ScrollFromMouseDoesNotStretchBottom) {
    StretchScene scene(mCtx);
    scene.scroll->scrollToEnd();
    EXPECT_EQ(STRETCH_SCROLL_END, scene.scroll->getScrollY());
    auto* edge = scene.setEdge<CaptureOnReleaseEdgeEffect>(true);

    MotionEvent* event = createScrollEvent(-2.f, InputDevice::SOURCE_MOUSE);
    EXPECT_FALSE(scene.scroll->dispatchGenericMotionEvent(*event));
    event->recycle();
    EXPECT_TRUE(edge->isFinished());
    EXPECT_FALSE(edge->onReleaseCalled);
    EXPECT_EQ(STRETCH_SCROLL_END, scene.scroll->getScrollY());
}
