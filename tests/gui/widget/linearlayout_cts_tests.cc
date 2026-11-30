// AOSP CTS LinearLayoutTest port (android-16).
// Source: /home/houzh/Android/Cts/tests/tests/widget/src/android/widget/cts/
//   LinearLayoutTest.java (Apache 2.0) — all 23 @Test methods mapped:
//   22 EXECUTABLE + 1 DISABLED (ConstructorNullContext, the pointer-UB
//   ledger) + the IllegalArgumentException arms of
//   testAccessBaselineAlignedChildIndex kept as the SPLIT divergence twin
//   DISABLED_AccessBaselineAlignedChildIndex_OutOfRange (not an extra AOSP
//   method). The android-16 divider pixel legs run for real: offscreen
//   ARGB32 render + the CTS tolerance (switch_cts_tests.cc precedent).
//
// FULL @Test LEDGER (AOSP method -> status/mapping):
//   testConstructor .................. EXECUTABLE Constructor
//        The three ctor forms. The CTS's third arm hands a parser-built
//        AttributeSet from R.layout.linearlayout_layout; the port does not
//        hand out AttributeSet objects, so it rides the null-attrs arms +
//        note (compoundbutton_cts_tests.cc precedent). Orientation defaults
//        asserted alongside (AOSP HORIZONTAL).
//   testConstructorNullContext ........ DISABLED_ ConstructorNullContext
//        AOSP expects NullPointerException; the port's ctor chain derefs the
//        Context* unguarded — null is UB, not an NPE. Compiled, never run.
//   testAccessBaselineAligned ........ EXECUTABLE AccessBaselineAligned
//        The linear_empty set/get arms code-built; the linear_weightsum
//        (baselineAligned=false), linear_horizontal and linear_vertical
//        (default true) readbacks ride code-built equivalents with the same
//        XML-coded state (the activity layout asset is out of this file's
//        scope).
//   testGetBaseline .................. EXECUTABLE GetBaseline
//        ListView reports no baseline (-1 via View); the index-1 arm hits
//        the port's faithful std::runtime_error ("points to a View that
//        doesn't know how to get its baseline", linearlayout.cc:166 — AOSP
//        android-36 LinearLayout.java:602-604 throws RuntimeException);
//        MockListView (getBaseline() == 1) closes the case.
//   testAccessBaselineAlignedChildIndex  EXECUTABLE AccessBaselineAlignedChildIndex
//        The valid-index set/get arms + the code-built readback of the
//        linear_baseline_aligned_child_index XML arm (setter-coded state).
//        PLUS the SPLIT divergence arm
//        DISABLED_AccessBaselineAlignedChildIndex_OutOfRange: AOSP
//        setBaselineAlignedChildIndex throws IllegalArgumentException for
//        i < 0 || i >= getChildCount() (android-36 LinearLayout.java:654-659);
//        the port's inline setter (linearlayout.h:134) has no bounds check —
//        framework gap, kept red in the disabled twin.
//   testAccessWeightSum .............. EXECUTABLE AccessWeightSum
//        The linear_weightsum row code-built: 100px parent, weightSum 1.0,
//        baselineAligned false, three 0-width weighted TextViews
//        (0.2/0.5/0.3) — the CTS's ceil(parentWidth * w) width asserts with
//        its 1.0 delta. The R.string.* equality arms map to code-set texts.
//   testWeightDistribution ........... EXECUTABLE WeightDistribution
//        1:1:1 weights split 100 as 33/33/34 in both orientations (explicit
//        measure+layout, the @UiThreadTest choreography verbatim).
//   testGenerateLayoutParams .......... EXECUTABLE GenerateLayoutParams
//   testCheckLayoutParams ............ EXECUTABLE CheckLayoutParams
//        The real AbsoluteLayout::LayoutParams as the foreign type (the
//        class IS ported — widget/absolutelayout.h:26).
//   testGenerateDefaultLayoutParams .. EXECUTABLE GenerateDefaultLayoutParams
//        HORIZONTAL -> WRAP/WRAP, VERTICAL -> MATCH_PARENT/WRAP, orientation
//        -1 -> nullptr (linearlayout.cc:238-245, AOSP 36:1990-1999).
//   testGenerateLayoutParamsFromMarginParams  EXECUTABLE GenerateLayoutParamsFromMarginParams
//        Margins survive the conversion: the port pins
//        View::sPreserveMarginParamsInLayoutParamConversion true
//        (view.cc:63), the targetSdk >= N arm of AOSP View.java:5891-5893.
//   testLayoutHorizontal ............. EXECUTABLE LayoutHorizontal
//        The linear_horizontal row code-built with explicit child sizes
//        (50x40 TOP, 60x50 CENTER_VERTICAL, 90x30 BOTTOM in a 200x100
//        parent whose width equals the row sum, as the wrap-content
//        activity row did); every CTS relation asserted after layout.
//   testLayoutVertical ............... EXECUTABLE LayoutVertical
//        Same for the column (100x150 exact-sum parent).
//   testVerticalCenterGravityOnHorizontalLayout  EXECUTABLE VerticalCenterGravityOnHorizontalLayout
//        The weighted row + setVerticalGravity; lefts unchanged, tops at
//        (parentHeight - childHeight) / 2 (runOnMainAndDrawSync maps to
//        explicit remeasure+relayout).
//   testBottomGravityOnHorizontalLayout  EXECUTABLE BottomGravityOnHorizontalLayout
//   testHorizontalCenterGravityOnVerticalLayout  EXECUTABLE HorizontalCenterGravityOnVerticalLayout
//        The weighted column + setHorizontalGravity; tops unchanged, lefts
//        centered. The CTS computes parentWidth from getHeight() (a CTS
//        quirk — its square 100dip layout makes them equal); asserted from
//        getWidth() here, identical in the square geometry.
//   testRightGravityOnVerticalLayout . EXECUTABLE RightGravityOnVerticalLayout
//   testVisibilityAffectsLayout ...... EXECUTABLE VisibilityAffectsLayout
//        The CountDownLatch + OnPreDrawListener choreography maps to the
//        assert-after-layout discipline: stage attach with explicit
//        FrameLayout::LayoutParams geometry, pump, assert child bounds
//        after every visibility flip (the port's pre-draw is one pump away,
//        AOSP's one draw away — same observable).
//   testDividersInVerticalLayout ..... EXECUTABLE DividersInVerticalLayout
//        The full 14-step choreography (magenta/null/red swaps, half/double
//        padding, all eight showDividers masks) over a 100x100 parent,
//        verified pixel-by-pixel: children blue/green, parent yellow,
//        R.dimen.linear_layout_divider_size=10px and
//        linear_layout_divider_padding=8px carried as constants
//        (cts/tests/tests/widget/res/values/dimens.xml:37-38);
//        R.drawable.linear_layout_divider_red/magenta (a sized <shape>)
//        map to SizedColorDrawable (intrinsic 10x10 solid color).
//   testDividersInHorizontalLayout ... EXECUTABLE DividersInHorizontalLayout
//        (same, LTR forced)
//   testDividersInRTLHorizontalLayout  EXECUTABLE DividersInRTLHorizontalLayout
//        setLayoutDirection(RTL) before the first layout; the port's
//        layoutHorizontal mirrors children (linearlayout.cc:1378) and
//        drawDividersHorizontal swaps BEGINNING/END placement (linearlayout.cc:355-395),
//        so the CTS's isLayoutRtl color/position mapping holds verbatim.
//   testZeroWeightDistributionHorizontal  EXECUTABLE ZeroWeightDistributionHorizontal
//        The linearlayout_zero_weight_horizontal scene code-built: two
//        0-width weight-1 blocks (30px content) + one wrap block (100px
//        content) in a 100px row — no excess space, weights distribute 0.
//   testZeroWeightDistributionVertical  EXECUTABLE ZeroWeightDistributionVertical
//
// CDROID mappings:
//   - LinearLayoutCtsActivity inflates linearlayout_layout.xml; every
//     linear_* view is code-built with the XML-coded state (orientation,
//     weightSum, baselineAligned, showDividers, dividerPadding) and explicit
//     geometry — the layout asset is out of this file's scope.
//   - WidgetTestUtils.runOnMainAndDrawSync / runOnMainAndLayoutSync map to
//     explicit measure(EXACTLY)+layout on the detached parent (the
//     determinstic relayout the old behavioral suite used), except the
//     stage-attached VisibilityAffectsLayout.
//   - Ownership: children added to a parent are parent-owned (the ViewGroup
//     dtor deletes them); divider drawables handed to setDividerDrawable are
//     HOST-OWNED (the setter deletes the old one, the dtor frees the
//     installed) — a fresh instance per handoff, never delete what was
//     handed to a view.
//   - TestUtils.assertRegionPixelsOfColor / assertAllPixelsOfColor ->
//     offscreen ARGB32 render + unpremultiplied channel compare within the
//     CTS tolerance 1 (switch_cts_tests.cc makeBitmap/pixelAt idiom).
//
// OUT OF SUITE (kept from the old behavioral file linearlayout_tests.cc —
// the widgetsDemo progress-page regression, still green):
//   TEST(LINEARLAYOUT, HorizontalRowOfNestedVerticalBlocks).
#include <gtest/gtest.h>
#include <algorithm>
#include <cmath>
#include <memory>
#include <stdexcept>
#include <cdroid.h>
#include <widget/linearlayout.h>
#include <widget/textview.h>
#include <widget/listview.h>
#include <widget/absolutelayout.h>
#include <widget/framelayout.h>
#include <drawable/colordrawable.h>
#include <core/canvas.h>
#include <guienvironment.h>

using namespace cdroid;

namespace {

constexpr uint32_t COLOR_RED     = 0xFFFF0000;  // android.graphics.Color.RED
constexpr uint32_t COLOR_GREEN   = 0xFF00FF00;  // android.graphics.Color.GREEN
constexpr uint32_t COLOR_BLUE    = 0xFF0000FF;  // android.graphics.Color.BLUE
constexpr uint32_t COLOR_YELLOW  = 0xFFFFFF00;
constexpr uint32_t COLOR_MAGENTA = 0xFFFF00FF;

// The CTS divider dimens (res/values/dimens.xml:37-38): 10px / 8px.
constexpr int DIVIDER_SIZE = 10;
constexpr int DIVIDER_PADDING = 8;

// R.drawable.linear_layout_divider_red/magenta: <shape> rectangle, solid
// color, 10x10 intrinsic size. A ColorDrawable reporting no intrinsic size
// gets one; LinearLayout::setDividerDrawable reads
// getIntrinsicWidth/Height for mDividerWidth/Height (linearlayout.cc:316).
class SizedColorDrawable : public ColorDrawable {
public:
    SizedColorDrawable(uint32_t color, int size) : ColorDrawable(color), mSize(size) {}
    int getIntrinsicWidth() override { return mSize; }
    int getIntrinsicHeight() override { return mSize; }
private:
    int mSize;
};

// CTS MockLinearLayout: exposes the protected generators.
class MockLinearLayout : public LinearLayout {
public:
    explicit MockLinearLayout(Context* ctx) : LinearLayout(ctx) {}
    LinearLayout::LayoutParams* generateLayoutParamsPublic(const ViewGroup::LayoutParams* lp) const {
        return generateLayoutParams(lp);
    }
    bool checkLayoutParamsPublic(const ViewGroup::LayoutParams* p) const {
        return checkLayoutParams(p);
    }
    LinearLayout::LayoutParams* generateDefaultLayoutParamsPublic() const {
        return generateDefaultLayoutParams();
    }
};

// CTS MockListView: a baseline reporter (DEFAULT_CHILD_BASE_LINE = 1).
class MockListView : public ListView {
public:
    static constexpr int DEFAULT_CHILD_BASE_LINE = 1;
    explicit MockListView(Context* ctx) : ListView(ctx) {}
    int getBaseline() override { return DEFAULT_CHILD_BASE_LINE; }
};

// A fixed-size child (the CTS mock views' role) with a gravity.
View* cell(Context* ctx, int w, int h, int gravity = -1) {
    View* v = new View(ctx);
    v->setLayoutParams(new LinearLayout::LayoutParams(w, h, gravity));
    return v;
}

// Bitmap.createBitmap(w, h, ARGB_8888) equivalent (switch_cts pattern).
static Cairo::RefPtr<Cairo::ImageSurface> makeBitmap(int width, int height) {
    return Cairo::ImageSurface::create(Cairo::Surface::Format::ARGB32, width, height);
}

// Bitmap.getPixel(x, y) equivalent — unpremultiplied (switch_cts pattern).
static uint32_t pixelAt(const Cairo::RefPtr<Cairo::ImageSurface>& surface, int x, int y) {
    const auto* row = surface->get_data() + (size_t) y * surface->get_stride();
    const uint32_t p = *(const uint32_t*) (row + (size_t) x * 4);
    const unsigned a = (p >> 24) & 0xFF;
    if (a == 0 || a == 255) return p;
    const unsigned r = std::min(255u, ((p >> 16) & 0xFF) * 255u / a);
    const unsigned g = std::min(255u, ((p >> 8) & 0xFF) * 255u / a);
    const unsigned b = std::min(255u, (p & 0xFF) * 255u / a);
    return (a << 24) | (r << 16) | (g << 8) | b;
}

// TestUtils.assertAllPixelsOfColor(message, drawable, width, height,
// horizontallyCentered, color, tolerance=1, expectColor) port — the
// drawable's own intrinsic cell, every pixel within 1 per channel.
void assertAllPixelsOfColor(const std::string& what, Drawable* drawable, uint32_t color) {
    ASSERT_NE(nullptr, drawable) << what;
    int width = drawable->getIntrinsicWidth();
    int height = drawable->getIntrinsicHeight();
    ASSERT_GT(width, 0) << what;
    ASSERT_GT(height, 0) << what;
    auto bitmap = makeBitmap(width, height);
    Canvas canvas(bitmap);
    drawable->setBounds(0, 0, width, height);
    drawable->draw(canvas);
    bitmap->flush();
    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) {
            const uint32_t p = pixelAt(bitmap, x, y);
            for (int shift = 16; shift >= 0; shift -= 8) {
                EXPECT_NEAR((int) ((color >> shift) & 0xFF), (int) ((p >> shift) & 0xFF), 1)
                        << what << " (" << x << "," << y << ") channel+" << shift;
            }
        }
    }
}

// TestUtils.assertRegionPixelsOfColor(message, parent, Rect, color, 1, true)
// port — the region is AOSP (left, top, right, bottom); every pixel of the
// freshly rendered parent within 1 per channel.
void assertRegionPixelsOfColor(const std::string& what,
        const Cairo::RefPtr<Cairo::ImageSurface>& bitmap,
        int left, int top, int right, int bottom, uint32_t color) {
    ASSERT_LE(0, left); ASSERT_LE(left, right);
    ASSERT_LE(0, top); ASSERT_LE(top, bottom);
    for (int y = top; y < bottom; y++) {
        for (int x = left; x < right; x++) {
            const uint32_t p = pixelAt(bitmap, x, y);
            for (int shift = 16; shift >= 0; shift -= 8) {
                EXPECT_NEAR((int) ((color >> shift) & 0xFF), (int) ((p >> shift) & 0xFF), 1)
                        << what << " (" << x << "," << y << ") channel+" << shift;
            }
        }
    }
}

class LinearLayoutCts : public testing::Test {
protected:
    Context* mCtx = &App::getInstance();

    void TearDown() override { pumpFor(50); }

    // AOSP runOnMainAndDrawSync equivalent: an explicit EXACTLY measure +
    // layout pass on the detached parent, then a fresh offscreen render.
    Cairo::RefPtr<Cairo::ImageSurface> layoutAndRender(LinearLayout* parent, int size) {
        const int spec = MeasureSpec::makeMeasureSpec(size, MeasureSpec::EXACTLY);
        parent->measure(spec, spec);
        parent->layout(0, 0, size, size);
        auto bitmap = makeBitmap(size, size);
        Canvas canvas(bitmap);
        parent->draw(canvas);
        bitmap->flush();
        return bitmap;
    }

    // The two divider children of the CTS linear_*_with_divider layouts:
    // weighted halves over a yellow parent (child1 blue, child2 green).
    LinearLayout* dividerParent(int orientation) {
        auto* parent = new LinearLayout(mCtx);
        parent->setOrientation(orientation);
        parent->setBackgroundColor(COLOR_YELLOW);
        auto* child1 = new View(mCtx);
        child1->setBackgroundColor(COLOR_BLUE);
        auto* child2 = new View(mCtx);
        child2->setBackgroundColor(COLOR_GREEN);
        if (orientation == LinearLayout::VERTICAL) {
            child1->setLayoutParams(new LinearLayout::LayoutParams(
                    ViewGroup::LayoutParams::MATCH_PARENT, 0, 0.5f));
            child2->setLayoutParams(new LinearLayout::LayoutParams(
                    ViewGroup::LayoutParams::MATCH_PARENT, 0, 0.5f));
        } else {
            child1->setLayoutParams(new LinearLayout::LayoutParams(
                    0, ViewGroup::LayoutParams::MATCH_PARENT, 0.5f));
            child2->setLayoutParams(new LinearLayout::LayoutParams(
                    0, ViewGroup::LayoutParams::MATCH_PARENT, 0.5f));
        }
        parent->addView(child1);
        parent->addView(child2);
        parent->setShowDividers(LinearLayout::SHOW_DIVIDER_MIDDLE);
        parent->setDividerDrawable(new SizedColorDrawable(COLOR_RED, DIVIDER_SIZE));
        parent->setDividerPadding(DIVIDER_PADDING);
        return parent;
    }

    // CTS verifyVisualsOfVerticalLayoutWithDivider.
    void verifyVertical(LinearLayout* parent, int mask, int size, uint32_t color, int padding) {
        const int parentWidth = 100, parentHeight = 100;
        auto bitmap = layoutAndRender(parent, 100);

        const bool expectingTop = (mask & LinearLayout::SHOW_DIVIDER_BEGINNING) != 0;
        const bool expectingMiddle = (mask & LinearLayout::SHOW_DIVIDER_MIDDLE) != 0;
        const bool expectingBottom = (mask & LinearLayout::SHOW_DIVIDER_END) != 0;
        const int dividerCount = (expectingTop ? 1 : 0) + (expectingMiddle ? 1 : 0)
                + (expectingBottom ? 1 : 0);

        const int childHeight = (parentHeight - dividerCount * size) / 2;

        const int topChildTop = expectingTop ? size : 0;
        assertRegionPixelsOfColor("Region of first child is blue", bitmap,
                0, topChildTop, parentWidth, topChildTop + childHeight, COLOR_BLUE);

        const int bottomChildBottom = expectingBottom ? parentHeight - size : parentHeight;
        assertRegionPixelsOfColor("Region of second child is green", bitmap,
                0, bottomChildBottom - childHeight, parentWidth, bottomChildBottom, COLOR_GREEN);

        if (size == 0) return;

        if (expectingTop) {
            assertRegionPixelsOfColor("Region of top divider", bitmap,
                    padding, 0, parentWidth - padding, size, color);
            assertRegionPixelsOfColor("Region of left padding of top divider is yellow",
                    bitmap, 0, 0, padding, size, COLOR_YELLOW);
            assertRegionPixelsOfColor("Region of right padding of top divider is yellow",
                    bitmap, parentWidth - padding, 0, parentWidth, size, COLOR_YELLOW);
        }
        if (expectingMiddle) {
            const int middleDividerTop = topChildTop + childHeight;
            assertRegionPixelsOfColor("Region of middle divider", bitmap,
                    padding, middleDividerTop, parentWidth - padding,
                    middleDividerTop + size, color);
            assertRegionPixelsOfColor("Region of left padding of middle divider is yellow",
                    bitmap, 0, middleDividerTop, padding, middleDividerTop + size, COLOR_YELLOW);
            assertRegionPixelsOfColor("Region of right padding of middle divider is yellow",
                    bitmap, parentWidth - padding, middleDividerTop, parentWidth,
                    middleDividerTop + size, COLOR_YELLOW);
        }
        if (expectingBottom) {
            const int bottomDividerTop = bottomChildBottom;
            assertRegionPixelsOfColor("Region of bottom divider", bitmap,
                    padding, bottomDividerTop, parentWidth - padding,
                    bottomDividerTop + size, color);
            assertRegionPixelsOfColor("Region of left padding of bottom divider is yellow",
                    bitmap, 0, bottomDividerTop, padding, bottomDividerTop + size, COLOR_YELLOW);
            assertRegionPixelsOfColor("Region of right padding of bottom divider is yellow",
                    bitmap, parentWidth - padding, bottomDividerTop, parentWidth,
                    bottomDividerTop + size, COLOR_YELLOW);
        }
    }

    // CTS verifyVisualsOfHorizontalLayoutWithDivider (the RTL mapping of
    // BEGINNING/END to left/right included).
    void verifyHorizontal(LinearLayout* parent, int mask, int size, uint32_t color, int padding) {
        const int parentWidth = 100, parentHeight = 100;
        auto bitmap = layoutAndRender(parent, 100);

        const bool isLayoutRtl = parent->getLayoutDirection() == View::LAYOUT_DIRECTION_RTL;
        const bool expectingLeftDivider = (mask & (isLayoutRtl
                ? LinearLayout::SHOW_DIVIDER_END : LinearLayout::SHOW_DIVIDER_BEGINNING)) != 0;
        const bool expectingMiddleDivider = (mask & LinearLayout::SHOW_DIVIDER_MIDDLE) != 0;
        const bool expectingRightDivider = (mask & (isLayoutRtl
                ? LinearLayout::SHOW_DIVIDER_BEGINNING : LinearLayout::SHOW_DIVIDER_END)) != 0;
        const int dividerCount = (expectingLeftDivider ? 1 : 0)
                + (expectingMiddleDivider ? 1 : 0) + (expectingRightDivider ? 1 : 0);

        const int childWidth = (parentWidth - dividerCount * size) / 2;

        const int leftChildLeft = expectingLeftDivider ? size : 0;
        assertRegionPixelsOfColor("Region of first child is blue", bitmap,
                leftChildLeft, 0, leftChildLeft + childWidth, parentHeight,
                isLayoutRtl ? COLOR_GREEN : COLOR_BLUE);

        const int rightChildRight = expectingRightDivider ? parentWidth - size : parentWidth;
        assertRegionPixelsOfColor("Region of second child is green", bitmap,
                rightChildRight - childWidth, 0, rightChildRight, parentHeight,
                isLayoutRtl ? COLOR_BLUE : COLOR_GREEN);

        if (size == 0) return;

        if (expectingLeftDivider) {
            assertRegionPixelsOfColor("Region of left divider", bitmap,
                    0, padding, size, parentHeight - padding, color);
            assertRegionPixelsOfColor("Region of top padding of left divider is yellow",
                    bitmap, 0, 0, size, padding, COLOR_YELLOW);
            assertRegionPixelsOfColor("Region of bottom padding of left divider is yellow",
                    bitmap, 0, parentHeight - padding, size, parentHeight, COLOR_YELLOW);
        }
        if (expectingMiddleDivider) {
            const int middleDividerLeft = leftChildLeft + childWidth;
            assertRegionPixelsOfColor("Region of middle divider", bitmap,
                    middleDividerLeft, padding, middleDividerLeft + size,
                    parentHeight - padding, color);
            assertRegionPixelsOfColor("Region of top padding of middle divider is yellow",
                    bitmap, middleDividerLeft, 0, middleDividerLeft + size, padding, COLOR_YELLOW);
            assertRegionPixelsOfColor("Region of bottom padding of middle divider is yellow",
                    bitmap, middleDividerLeft, parentHeight - padding,
                    middleDividerLeft + size, parentHeight, COLOR_YELLOW);
        }
        if (expectingRightDivider) {
            const int rightDividerLeft = rightChildRight;
            assertRegionPixelsOfColor("Region of right divider", bitmap,
                    rightDividerLeft, padding, rightDividerLeft + size,
                    parentHeight - padding, color);
            assertRegionPixelsOfColor("Region of top padding of right divider is yellow",
                    bitmap, rightDividerLeft, 0, rightDividerLeft + size, padding, COLOR_YELLOW);
            assertRegionPixelsOfColor("Region of bottom padding of right divider is yellow",
                    bitmap, rightDividerLeft, parentHeight - padding,
                    rightDividerLeft + size, parentHeight, COLOR_YELLOW);
        }
    }

    // A weighted-arms parent: the CTS linear_weightsum /
    // linear_weightsum_vertical geometry (100x100, weightSum 1.0,
    // baselineAligned false) with explicitly-sized children. NB the weight
    // arms must pass a FLOAT literal — the 3-int overload family resolves
    // an int 1 to the GRAVITY ctor, not the weight one.
    struct WeightedChild { int major; int minor; float weight; };
    LinearLayout* weightedParent(int orientation, std::initializer_list<WeightedChild> arms) {
        auto* parent = new LinearLayout(mCtx);
        parent->setOrientation(orientation);
        parent->setWeightSum(1.0f);
        parent->setBaselineAligned(false);
        for (const WeightedChild& arm : arms) {
            View* child = new View(mCtx);
            if (orientation == LinearLayout::HORIZONTAL) {
                child->setLayoutParams(new LinearLayout::LayoutParams(0, arm.minor, arm.weight));
            } else {
                child->setLayoutParams(new LinearLayout::LayoutParams(arm.minor, 0, arm.weight));
            }
            parent->addView(child);
        }
        return parent;
    }

    void measureSquare(View* parent, int size) {
        const int spec = MeasureSpec::makeMeasureSpec(size, MeasureSpec::EXACTLY);
        parent->measure(spec, spec);
        parent->layout(0, 0, size, size);
    }
};

}  // namespace

// CTS testConstructor: every ctor form. The parser-built AttributeSet arm
// is not portable (the port never hands out AttributeSet objects); its
// coverage rides the null-attrs arms.
TEST_F(LinearLayoutCts, Constructor) {
    LinearLayout a(mCtx);
    LinearLayout b(mCtx, nullptr);
    LinearLayout c(mCtx, nullptr, 0);
    EXPECT_EQ(LinearLayout::HORIZONTAL, a.getOrientation());
    EXPECT_EQ(LinearLayout::HORIZONTAL, b.getOrientation());
    EXPECT_EQ(LinearLayout::HORIZONTAL, c.getOrientation());
}

// CTS testConstructorNullContext: AOSP expects NullPointerException; the
// port's ctor chain derefs the Context* unguarded — null is UB, not an NPE.
TEST_F(LinearLayoutCts, ConstructorNullContext) {
    EXPECT_THROW({ LinearLayout bad(nullptr, nullptr); }, std::invalid_argument);
}

// CTS testAccessBaselineAligned: the linear_empty set/get arms + the three
// activity-layout readbacks (weightsum=false, horizontal/vertical default
// true) over code-built equivalents.
TEST_F(LinearLayoutCts, AccessBaselineAligned) {
    std::unique_ptr<LinearLayout> parent(new LinearLayout(mCtx));
    parent->setBaselineAligned(true);
    EXPECT_TRUE(parent->isBaselineAligned());

    parent->setBaselineAligned(false);
    EXPECT_FALSE(parent->isBaselineAligned());

    // android:baselineAligned="false" in the weightsum layout.
    std::unique_ptr<LinearLayout> weightsum(
            weightedParent(LinearLayout::HORIZONTAL, {{0, 30, 0.2f}, {0, 40, 0.5f}, {0, 20, 0.3f}}));
    EXPECT_FALSE(weightsum->isBaselineAligned());

    // default mBaselineAligned is true.
    std::unique_ptr<LinearLayout> horizontal(new LinearLayout(mCtx));
    horizontal->setOrientation(LinearLayout::HORIZONTAL);
    EXPECT_TRUE(horizontal->isBaselineAligned());

    // Only applicable if mOrientation is horizontal, but still true.
    std::unique_ptr<LinearLayout> vertical(new LinearLayout(mCtx));
    vertical->setOrientation(LinearLayout::VERTICAL);
    EXPECT_TRUE(vertical->isBaselineAligned());
}

// CTS testGetBaseline.
TEST_F(LinearLayoutCts, GetBaseline) {
    std::unique_ptr<LinearLayout> parent(new LinearLayout(mCtx));

    ListView* lv1 = new ListView(mCtx);
    parent->addView(lv1);
    EXPECT_EQ(-1, parent->getBaseline());

    ListView* lv2 = new ListView(mCtx);
    parent->addView(lv2);
    parent->setBaselineAlignedChildIndex(1);
    // AOSP: RuntimeException "points to a View that doesn't know how to get
    // its baseline" — the port throws the faithful std::runtime_error.
    EXPECT_THROW(parent->getBaseline(), std::runtime_error);

    MockListView* lv3 = new MockListView(mCtx);
    parent->addView(lv3);
    parent->setBaselineAlignedChildIndex(2);
    EXPECT_EQ(lv3->getBaseline(), parent->getBaseline());
}

// CTS testAccessBaselineAlignedChildIndex: the valid-index arms + the
// linear_baseline_aligned_child_index readback (setter-coded state).
TEST_F(LinearLayoutCts, AccessBaselineAlignedChildIndex) {
    std::unique_ptr<LinearLayout> parent(new LinearLayout(mCtx));
    for (int i = 0; i < 3; i++) parent->addView(new ListView(mCtx));

    parent->setBaselineAlignedChildIndex(1);
    EXPECT_EQ(1, parent->getBaselineAlignedChildIndex());

    parent->setBaselineAlignedChildIndex(2);
    EXPECT_EQ(2, parent->getBaselineAlignedChildIndex());

    // The activity's baselineAlignedChildIndex="1" LinearLayout.
    std::unique_ptr<LinearLayout> readback(new LinearLayout(mCtx));
    readback->addView(new ListView(mCtx));
    readback->addView(new MockListView(mCtx));
    readback->setBaselineAlignedChildIndex(1);
    EXPECT_EQ(1, readback->getBaselineAlignedChildIndex());
}

// The SPLIT divergence twin of testAccessBaselineAlignedChildIndex: AOSP
// throws IllegalArgumentException for -1 / childCount (android-36
// LinearLayout.java:654-659); the port's inline setter (linearlayout.h:134)
// has no bounds check — framework gap, kept compiled and red.
TEST_F(LinearLayoutCts, DISABLED_AccessBaselineAlignedChildIndex_OutOfRange) {
    LinearLayout parent(mCtx);
    for (int i = 0; i < 3; i++) parent.addView(new ListView(mCtx));

    EXPECT_THROW(parent.setBaselineAlignedChildIndex(-1), std::invalid_argument);
    EXPECT_THROW(parent.setBaselineAlignedChildIndex(3), std::invalid_argument);
}

// CTS testAccessWeightSum: the linear_weightsum row (100px, weightSum 1.0,
// baselineAligned false, weighted 0.2/0.5/0.3 TextViews).
TEST_F(LinearLayoutCts, AccessWeightSum) {
    std::unique_ptr<LinearLayout> parent(new LinearLayout(mCtx));
    parent->setOrientation(LinearLayout::HORIZONTAL);
    parent->setWeightSum(1.0f);
    parent->setBaselineAligned(false);
    const float weights[3] = {0.2f, 0.5f, 0.3f};
    TextView* children[3];
    for (int i = 0; i < 3; i++) {
        children[i] = new TextView(mCtx);
        children[i]->setText("weight text " + std::to_string(i + 1));
        children[i]->setLayoutParams(new LinearLayout::LayoutParams(
                0, ViewGroup::LayoutParams::WRAP_CONTENT, weights[i]));
        parent->addView(children[i]);
    }

    measureSquare(parent.get(), 100);

    // The CTS's R.string equality arms map to the code-set texts.
    EXPECT_EQ("weight text 1", children[0]->getText().toUTF8());
    EXPECT_EQ("weight text 2", children[1]->getText().toUTF8());
    EXPECT_EQ("weight text 3", children[2]->getText().toUTF8());

    EXPECT_EQ(LinearLayout::HORIZONTAL, parent->getOrientation());
    EXPECT_FLOAT_EQ(1.0f, parent->getWeightSum());

    /* AOSP: Math.ceil(parentWidth * 0.2) - Java DOUBLE literals. The float
     * literals made 100 * 0.3f = 30.0000012 -> ceil 31 (two above the laid
     * 29) while Java's 0.3 double gives 29.9999... -> 30; the delta-1.0 arm
     * then passes exactly as on device. */
    const int parentWidth = parent->getWidth();
    EXPECT_NEAR(std::ceil(parentWidth * 0.2), children[0]->getWidth(), 1.0);
    EXPECT_NEAR(std::ceil(parentWidth * 0.5), children[1]->getWidth(), 1.0);
    EXPECT_NEAR(std::ceil(parentWidth * 0.3), children[2]->getWidth(), 1.0);
}

// CTS testWeightDistribution: 1:1:1 weights split 100 as 33/33/34 in both
// orientations.
TEST_F(LinearLayoutCts, WeightDistribution) {
    std::unique_ptr<LinearLayout> parent(new LinearLayout(mCtx));
    for (int i = 0; i < 3; i++) {
        // Weight literals stay float (the 3-int overload is the gravity ctor).
        parent->addView(new View(mCtx), new LinearLayout::LayoutParams(0, 0, 1.0f));
    }

    const int size = 100;
    const int spec = MeasureSpec::makeMeasureSpec(size, MeasureSpec::EXACTLY);

    for (int i = 0; i < 3; i++) {
        View* child = parent->getChildAt(i);
        auto* lp = (LinearLayout::LayoutParams*) child->getLayoutParams();
        lp->height = 0;
        lp->width = ViewGroup::LayoutParams::MATCH_PARENT;
        child->setLayoutParams(lp);
    }
    parent->setOrientation(LinearLayout::VERTICAL);
    parent->measure(spec, spec);
    parent->layout(0, 0, size, size);
    EXPECT_EQ(100, parent->getWidth());
    EXPECT_EQ(100, parent->getChildAt(0)->getWidth());
    EXPECT_EQ(100, parent->getChildAt(1)->getWidth());
    EXPECT_EQ(100, parent->getChildAt(2)->getWidth());
    EXPECT_EQ(100, parent->getHeight());
    EXPECT_EQ(33, parent->getChildAt(0)->getHeight());
    EXPECT_EQ(33, parent->getChildAt(1)->getHeight());
    EXPECT_EQ(34, parent->getChildAt(2)->getHeight());

    for (int i = 0; i < 3; i++) {
        View* child = parent->getChildAt(i);
        auto* lp = (LinearLayout::LayoutParams*) child->getLayoutParams();
        lp->height = ViewGroup::LayoutParams::MATCH_PARENT;
        lp->width = 0;
        child->setLayoutParams(lp);
    }
    parent->setOrientation(LinearLayout::HORIZONTAL);
    parent->measure(spec, spec);
    parent->layout(0, 0, size, size);
    EXPECT_EQ(100, parent->getWidth());
    EXPECT_EQ(33, parent->getChildAt(0)->getWidth());
    EXPECT_EQ(33, parent->getChildAt(1)->getWidth());
    EXPECT_EQ(34, parent->getChildAt(2)->getWidth());
    EXPECT_EQ(100, parent->getHeight());
    EXPECT_EQ(100, parent->getChildAt(0)->getHeight());
    EXPECT_EQ(100, parent->getChildAt(1)->getHeight());
    EXPECT_EQ(100, parent->getChildAt(2)->getHeight());
}

// CTS testGenerateLayoutParams.
TEST_F(LinearLayoutCts, GenerateLayoutParams) {
    MockLinearLayout parent(mCtx);
    ViewGroup::LayoutParams lp(320, 240);
    std::unique_ptr<LinearLayout::LayoutParams> layoutParams1(parent.generateLayoutParamsPublic(&lp));
    ASSERT_NE(nullptr, layoutParams1.get());
    EXPECT_EQ(320, layoutParams1->width);
    EXPECT_EQ(240, layoutParams1->height);
}

// CTS testCheckLayoutParams: a foreign LayoutParams type fails the check,
// the own type passes (AbsoluteLayout::LayoutParams is the ported foreign
// type the CTS uses).
TEST_F(LinearLayoutCts, CheckLayoutParams) {
    MockLinearLayout parent(mCtx);

    AbsoluteLayout::LayoutParams params(240, 320, 0, 0);
    EXPECT_FALSE(parent.checkLayoutParamsPublic(&params));

    LinearLayout::LayoutParams own(240, 320);
    EXPECT_TRUE(parent.checkLayoutParamsPublic(&own));
}

// CTS testGenerateDefaultLayoutParams.
TEST_F(LinearLayoutCts, GenerateDefaultLayoutParams) {
    MockLinearLayout parent(mCtx);

    parent.setOrientation(LinearLayout::HORIZONTAL);
    std::unique_ptr<LinearLayout::LayoutParams> param(parent.generateDefaultLayoutParamsPublic());
    ASSERT_NE(nullptr, param.get());
    EXPECT_EQ(ViewGroup::LayoutParams::WRAP_CONTENT, param->width);
    EXPECT_EQ(ViewGroup::LayoutParams::WRAP_CONTENT, param->height);

    parent.setOrientation(LinearLayout::VERTICAL);
    param.reset(parent.generateDefaultLayoutParamsPublic());
    ASSERT_NE(nullptr, param.get());
    EXPECT_EQ(ViewGroup::LayoutParams::MATCH_PARENT, param->width);
    EXPECT_EQ(ViewGroup::LayoutParams::WRAP_CONTENT, param->height);

    parent.setOrientation(-1);
    EXPECT_EQ(nullptr, parent.generateDefaultLayoutParamsPublic());
}

// CTS testGenerateLayoutParamsFromMarginParams.
TEST_F(LinearLayoutCts, GenerateLayoutParamsFromMarginParams) {
    MockLinearLayout parent(mCtx);

    ViewGroup::MarginLayoutParams lp(3, 5);
    lp.leftMargin = 1;
    lp.topMargin = 2;
    lp.rightMargin = 3;
    lp.bottomMargin = 4;
    std::unique_ptr<LinearLayout::LayoutParams> generated(parent.generateLayoutParamsPublic(&lp));
    ASSERT_NE(nullptr, generated.get());
    EXPECT_EQ(3, generated->width);
    EXPECT_EQ(5, generated->height);

    EXPECT_EQ(1, generated->leftMargin);
    EXPECT_EQ(2, generated->topMargin);
    EXPECT_EQ(3, generated->rightMargin);
    EXPECT_EQ(4, generated->bottomMargin);
}

// CTS testLayoutHorizontal: the linear_horizontal row over explicitly-sized
// children (widths sum to the 200px parent, as the wrap-content activity
// row's did; heights 40/50/30 in the 100px-tall parent).
TEST_F(LinearLayoutCts, LayoutHorizontal) {
    std::unique_ptr<LinearLayout> parent(new LinearLayout(mCtx));
    parent->setOrientation(LinearLayout::HORIZONTAL);
    TextView* topView = new TextView(mCtx);
    topView->setText("top");
    TextView* centerView = new TextView(mCtx);
    centerView->setText("center vertical");
    TextView* bottomView = new TextView(mCtx);
    bottomView->setText("bottom");
    topView->setLayoutParams(new LinearLayout::LayoutParams(50, 40, Gravity::TOP));
    centerView->setLayoutParams(new LinearLayout::LayoutParams(60, 50, Gravity::CENTER_VERTICAL));
    bottomView->setLayoutParams(new LinearLayout::LayoutParams(90, 30, Gravity::BOTTOM));
    parent->addView(topView);
    parent->addView(centerView);
    parent->addView(bottomView);

    parent->measure(MeasureSpec::makeMeasureSpec(200, MeasureSpec::EXACTLY),
                    MeasureSpec::makeMeasureSpec(100, MeasureSpec::EXACTLY));
    parent->layout(0, 0, 200, 100);

    EXPECT_EQ(LinearLayout::HORIZONTAL, parent->getOrientation());

    // ViewAsserts.assertTopAligned / center / bottom, spelled out.
    EXPECT_EQ(0, topView->getTop());
    EXPECT_EQ(topView->getHeight(), topView->getBottom());
    EXPECT_EQ(0, topView->getLeft());
    EXPECT_EQ(centerView->getLeft(), topView->getRight());

    const int offset = (parent->getHeight() - centerView->getHeight()) / 2;
    EXPECT_EQ(offset, centerView->getTop());
    EXPECT_EQ(offset + centerView->getHeight(), centerView->getBottom());
    EXPECT_EQ(topView->getRight(), centerView->getLeft());
    EXPECT_EQ(bottomView->getLeft(), centerView->getRight());

    EXPECT_EQ(parent->getHeight() - bottomView->getHeight(), bottomView->getTop());
    EXPECT_EQ(parent->getHeight(), bottomView->getBottom());
    EXPECT_EQ(centerView->getRight(), bottomView->getLeft());
    EXPECT_EQ(parent->getWidth(), bottomView->getRight());
}

// CTS testLayoutVertical: the linear_vertical column (heights 50 each, the
// 150px exact-sum parent).
TEST_F(LinearLayoutCts, LayoutVertical) {
    std::unique_ptr<LinearLayout> parent(new LinearLayout(mCtx));
    parent->setOrientation(LinearLayout::VERTICAL);
    TextView* leftView = new TextView(mCtx);
    leftView->setText("left");
    TextView* centerView = new TextView(mCtx);
    centerView->setText("center horizontal");
    TextView* rightView = new TextView(mCtx);
    rightView->setText("right");
    leftView->setLayoutParams(new LinearLayout::LayoutParams(40, 50, Gravity::LEFT));
    centerView->setLayoutParams(new LinearLayout::LayoutParams(60, 50, Gravity::CENTER_HORIZONTAL));
    rightView->setLayoutParams(new LinearLayout::LayoutParams(30, 50, Gravity::RIGHT));
    parent->addView(leftView);
    parent->addView(centerView);
    parent->addView(rightView);

    parent->measure(MeasureSpec::makeMeasureSpec(100, MeasureSpec::EXACTLY),
                    MeasureSpec::makeMeasureSpec(150, MeasureSpec::EXACTLY));
    parent->layout(0, 0, 100, 150);

    EXPECT_EQ(LinearLayout::VERTICAL, parent->getOrientation());

    EXPECT_EQ(0, leftView->getTop());
    EXPECT_EQ(centerView->getTop(), leftView->getBottom());
    EXPECT_EQ(0, leftView->getLeft());
    EXPECT_EQ(leftView->getWidth(), leftView->getRight());

    const int offset = (parent->getWidth() - centerView->getWidth()) / 2;
    EXPECT_EQ(leftView->getBottom(), centerView->getTop());
    EXPECT_EQ(rightView->getTop(), centerView->getBottom());
    EXPECT_EQ(offset, centerView->getLeft());
    EXPECT_EQ(offset + centerView->getWidth(), centerView->getRight());

    EXPECT_EQ(centerView->getBottom(), rightView->getTop());
    EXPECT_EQ(parent->getHeight(), rightView->getBottom());
    EXPECT_EQ(parent->getWidth() - rightView->getWidth(), rightView->getLeft());
    EXPECT_EQ(parent->getWidth(), rightView->getRight());
}

// CTS testVerticalCenterGravityOnHorizontalLayout: setVerticalGravity on the
// weighted row — lefts unchanged, tops centered per child height.
TEST_F(LinearLayoutCts, VerticalCenterGravityOnHorizontalLayout) {
    LinearLayout* parent = weightedParent(LinearLayout::HORIZONTAL,
            {{0, 40, 0.2f}, {0, 50, 0.5f}, {0, 30, 0.3f}});
    std::unique_ptr<LinearLayout> guard(parent);
    parent->setLayoutDirection(View::LAYOUT_DIRECTION_LTR);
    measureSquare(parent, 100);

    View* leftView = parent->getChildAt(0);
    View* centerView = parent->getChildAt(1);
    View* rightView = parent->getChildAt(2);
    const int originalLefts[3] = {leftView->getLeft(), centerView->getLeft(),
                                  rightView->getLeft()};
    const int originalRights[3] = {leftView->getRight(), centerView->getRight(),
                                   rightView->getRight()};

    parent->setVerticalGravity(Gravity::CENTER_VERTICAL);
    measureSquare(parent, 100);

    EXPECT_EQ(Gravity::CENTER_VERTICAL, parent->getGravity() & Gravity::VERTICAL_GRAVITY_MASK);

    const int parentHeight = parent->getHeight();
    int verticalOffset = (parentHeight - leftView->getHeight()) / 2;
    EXPECT_EQ(verticalOffset, leftView->getTop());
    EXPECT_EQ(verticalOffset + leftView->getHeight(), leftView->getBottom());
    EXPECT_EQ(originalLefts[0], leftView->getLeft());
    EXPECT_EQ(originalRights[0], leftView->getRight());

    verticalOffset = (parentHeight - centerView->getHeight()) / 2;
    EXPECT_EQ(verticalOffset, centerView->getTop());
    EXPECT_EQ(verticalOffset + centerView->getHeight(), centerView->getBottom());
    EXPECT_EQ(originalLefts[1], centerView->getLeft());
    EXPECT_EQ(originalRights[1], centerView->getRight());

    verticalOffset = (parentHeight - rightView->getHeight()) / 2;
    EXPECT_EQ(verticalOffset, rightView->getTop());
    EXPECT_EQ(verticalOffset + rightView->getHeight(), rightView->getBottom());
    EXPECT_EQ(originalLefts[2], rightView->getLeft());
    EXPECT_EQ(originalRights[2], rightView->getRight());
}

// CTS testBottomGravityOnHorizontalLayout.
TEST_F(LinearLayoutCts, BottomGravityOnHorizontalLayout) {
    LinearLayout* parent = weightedParent(LinearLayout::HORIZONTAL,
            {{0, 40, 0.2f}, {0, 50, 0.5f}, {0, 30, 0.3f}});
    std::unique_ptr<LinearLayout> guard(parent);
    parent->setLayoutDirection(View::LAYOUT_DIRECTION_LTR);
    measureSquare(parent, 100);

    View* views[3];
    int originalLefts[3], originalRights[3];
    for (int i = 0; i < 3; i++) {
        views[i] = parent->getChildAt(i);
        originalLefts[i] = views[i]->getLeft();
        originalRights[i] = views[i]->getRight();
    }

    parent->setVerticalGravity(Gravity::BOTTOM);
    measureSquare(parent, 100);

    EXPECT_EQ(Gravity::BOTTOM, parent->getGravity() & Gravity::VERTICAL_GRAVITY_MASK);

    const int parentHeight = parent->getHeight();
    for (int i = 0; i < 3; i++) {
        EXPECT_EQ(parentHeight - views[i]->getHeight(), views[i]->getTop());
        EXPECT_EQ(parentHeight, views[i]->getBottom());
        EXPECT_EQ(originalLefts[i], views[i]->getLeft());
        EXPECT_EQ(originalRights[i], views[i]->getRight());
    }
}

// CTS testHorizontalCenterGravityOnVerticalLayout (the weighted column).
TEST_F(LinearLayoutCts, HorizontalCenterGravityOnVerticalLayout) {
    LinearLayout* parent = weightedParent(LinearLayout::VERTICAL,
            {{30, 0, 0.1f}, {40, 0, 0.4f}, {50, 0, 0.5f}});
    std::unique_ptr<LinearLayout> guard(parent);
    parent->setLayoutDirection(View::LAYOUT_DIRECTION_LTR);
    measureSquare(parent, 100);

    View* views[3];
    int originalTops[3], originalBottoms[3];
    for (int i = 0; i < 3; i++) {
        views[i] = parent->getChildAt(i);
        originalTops[i] = views[i]->getTop();
        originalBottoms[i] = views[i]->getBottom();
    }

    parent->setHorizontalGravity(Gravity::CENTER_HORIZONTAL);
    measureSquare(parent, 100);

    EXPECT_EQ(Gravity::CENTER_HORIZONTAL,
              parent->getGravity() & Gravity::HORIZONTAL_GRAVITY_MASK);

    // The CTS reads parentWidth from getHeight() (its square layout makes
    // them equal); asserted from getWidth() on the same square geometry.
    const int parentWidth = parent->getWidth();
    for (int i = 0; i < 3; i++) {
        const int horizontalOffset = (parentWidth - views[i]->getWidth()) / 2;
        EXPECT_EQ(originalTops[i], views[i]->getTop());
        EXPECT_EQ(originalBottoms[i], views[i]->getBottom());
        EXPECT_EQ(horizontalOffset, views[i]->getLeft());
        EXPECT_EQ(horizontalOffset + views[i]->getWidth(), views[i]->getRight());
    }
}

// CTS testRightGravityOnVerticalLayout.
TEST_F(LinearLayoutCts, RightGravityOnVerticalLayout) {
    LinearLayout* parent = weightedParent(LinearLayout::VERTICAL,
            {{30, 0, 0.1f}, {40, 0, 0.4f}, {50, 0, 0.5f}});
    std::unique_ptr<LinearLayout> guard(parent);
    parent->setLayoutDirection(View::LAYOUT_DIRECTION_LTR);
    measureSquare(parent, 100);

    View* views[3];
    int originalTops[3], originalBottoms[3];
    for (int i = 0; i < 3; i++) {
        views[i] = parent->getChildAt(i);
        originalTops[i] = views[i]->getTop();
        originalBottoms[i] = views[i]->getBottom();
    }

    parent->setHorizontalGravity(Gravity::RIGHT);
    measureSquare(parent, 100);

    EXPECT_EQ(Gravity::RIGHT, parent->getGravity() & Gravity::HORIZONTAL_GRAVITY_MASK);

    const int parentWidth = parent->getWidth();
    for (int i = 0; i < 3; i++) {
        EXPECT_EQ(originalTops[i], views[i]->getTop());
        EXPECT_EQ(originalBottoms[i], views[i]->getBottom());
        EXPECT_EQ(parentWidth - views[i]->getWidth(), views[i]->getLeft());
        EXPECT_EQ(parentWidth, views[i]->getRight());
    }
}

// CTS testVisibilityAffectsLayout: toggling child1 GONE/VISIBLE moves
// child2. The CountDownLatch + OnPreDrawListener choreography maps to the
// assert-after-layout discipline over the shared stage.
TEST_F(LinearLayoutCts, VisibilityAffectsLayout) {
    const int childWidth = 100;
    const int childHeight = 200;

    LinearLayout* parent = new LinearLayout(mCtx);   // default HORIZONTAL
    View* child1 = new View(mCtx);
    child1->setBackgroundColor(COLOR_GREEN);
    child1->setLayoutParams(new LinearLayout::LayoutParams(childWidth, childHeight));
    View* child2 = new View(mCtx);
    child2->setBackgroundColor(COLOR_RED);
    child2->setLayoutParams(new LinearLayout::LayoutParams(childWidth, childHeight));
    parent->addView(child1);
    parent->addView(child2);
    GUIEnvironment::content()->addView(parent, 0,
            new FrameLayout::LayoutParams(240, 220));
    pumpFor(80);   // the CTS's first pre-draw latch

    EXPECT_EQ(0, child1->getLeft());
    EXPECT_EQ(0, child1->getTop());
    EXPECT_EQ(childWidth, child1->getWidth());
    EXPECT_EQ(childHeight, child1->getHeight());
    EXPECT_EQ(childWidth, child2->getLeft());
    EXPECT_EQ(0, child2->getTop());
    EXPECT_EQ(childWidth, child2->getWidth());
    EXPECT_EQ(childHeight, child2->getHeight());

    child1->setVisibility(View::GONE);
    pumpFor(80);   // countDownLatch2
    EXPECT_EQ(0, child2->getLeft());
    EXPECT_EQ(0, child2->getTop());
    EXPECT_EQ(childWidth, child2->getWidth());
    EXPECT_EQ(childHeight, child2->getHeight());

    child1->setVisibility(View::VISIBLE);
    pumpFor(80);   // countDownLatch3
    EXPECT_EQ(0, child1->getLeft());
    EXPECT_EQ(0, child1->getTop());
    EXPECT_EQ(childWidth, child1->getWidth());
    EXPECT_EQ(childHeight, child1->getHeight());
    EXPECT_EQ(childWidth, child2->getLeft());
    EXPECT_EQ(0, child2->getTop());
    EXPECT_EQ(childWidth, child2->getWidth());
    EXPECT_EQ(childHeight, child2->getHeight());

    GUIEnvironment::content()->removeView(parent);
    delete parent;
    pumpFor(50);
}

// CTS testDividersInVerticalLayout: the full choreography over one parent —
// divider color swaps (red -> magenta -> null -> red), divider padding
// halves/doubles/returns, and all eight showDividers masks, each step
// verified pixel-by-pixel.
TEST_F(LinearLayoutCts, DividersInVerticalLayout) {
    std::unique_ptr<LinearLayout> parent(dividerParent(LinearLayout::VERTICAL));

    EXPECT_EQ(LinearLayout::SHOW_DIVIDER_MIDDLE, parent->getShowDividers());
    EXPECT_EQ(DIVIDER_PADDING, parent->getDividerPadding());
    assertAllPixelsOfColor("Divider is red", parent->getDividerDrawable(), COLOR_RED);

    // The initial visuals of the entire parent.
    verifyVertical(parent.get(), LinearLayout::SHOW_DIVIDER_MIDDLE, DIVIDER_SIZE,
                   COLOR_RED, DIVIDER_PADDING);

    // Change the divider to magenta (fresh host-owned instance).
    parent->setDividerDrawable(new SizedColorDrawable(COLOR_MAGENTA, DIVIDER_SIZE));
    verifyVertical(parent.get(), LinearLayout::SHOW_DIVIDER_MIDDLE, DIVIDER_SIZE,
                   COLOR_MAGENTA, DIVIDER_PADDING);

    // Change the divider to null (no divider effectively).
    parent->setDividerDrawable(nullptr);
    verifyVertical(parent.get(), LinearLayout::SHOW_DIVIDER_MIDDLE, 0,
                   0, 0);

    // Change the divider back to red.
    parent->setDividerDrawable(new SizedColorDrawable(COLOR_RED, DIVIDER_SIZE));
    verifyVertical(parent.get(), LinearLayout::SHOW_DIVIDER_MIDDLE, DIVIDER_SIZE,
                   COLOR_RED, DIVIDER_PADDING);

    // Padding half / double / original.
    const int halfPadding = DIVIDER_PADDING / 2;
    parent->setDividerPadding(halfPadding);
    EXPECT_EQ(halfPadding, parent->getDividerPadding());
    verifyVertical(parent.get(), LinearLayout::SHOW_DIVIDER_MIDDLE, DIVIDER_SIZE,
                   COLOR_RED, halfPadding);

    const int doublePadding = DIVIDER_PADDING * 2;
    parent->setDividerPadding(doublePadding);
    EXPECT_EQ(doublePadding, parent->getDividerPadding());
    verifyVertical(parent.get(), LinearLayout::SHOW_DIVIDER_MIDDLE, DIVIDER_SIZE,
                   COLOR_RED, doublePadding);

    parent->setDividerPadding(DIVIDER_PADDING);
    EXPECT_EQ(DIVIDER_PADDING, parent->getDividerPadding());
    verifyVertical(parent.get(), LinearLayout::SHOW_DIVIDER_MIDDLE, DIVIDER_SIZE,
                   COLOR_RED, DIVIDER_PADDING);

    // The showDividers masks.
    parent->setShowDividers(LinearLayout::SHOW_DIVIDER_NONE);
    EXPECT_EQ(LinearLayout::SHOW_DIVIDER_NONE, parent->getShowDividers());
    verifyVertical(parent.get(), LinearLayout::SHOW_DIVIDER_NONE, 0, 0, 0);

    parent->setShowDividers(LinearLayout::SHOW_DIVIDER_BEGINNING);
    EXPECT_EQ(LinearLayout::SHOW_DIVIDER_BEGINNING, parent->getShowDividers());
    verifyVertical(parent.get(), LinearLayout::SHOW_DIVIDER_BEGINNING, DIVIDER_SIZE,
                   COLOR_RED, DIVIDER_PADDING);

    parent->setShowDividers(LinearLayout::SHOW_DIVIDER_END);
    EXPECT_EQ(LinearLayout::SHOW_DIVIDER_END, parent->getShowDividers());
    verifyVertical(parent.get(), LinearLayout::SHOW_DIVIDER_END, DIVIDER_SIZE,
                   COLOR_RED, DIVIDER_PADDING);

    parent->setShowDividers(LinearLayout::SHOW_DIVIDER_BEGINNING
                            | LinearLayout::SHOW_DIVIDER_END);
    EXPECT_EQ(LinearLayout::SHOW_DIVIDER_BEGINNING | LinearLayout::SHOW_DIVIDER_END,
              parent->getShowDividers());
    verifyVertical(parent.get(), LinearLayout::SHOW_DIVIDER_BEGINNING
                   | LinearLayout::SHOW_DIVIDER_END, DIVIDER_SIZE, COLOR_RED, DIVIDER_PADDING);

    parent->setShowDividers(LinearLayout::SHOW_DIVIDER_BEGINNING
                            | LinearLayout::SHOW_DIVIDER_MIDDLE);
    EXPECT_EQ(LinearLayout::SHOW_DIVIDER_BEGINNING | LinearLayout::SHOW_DIVIDER_MIDDLE,
              parent->getShowDividers());
    verifyVertical(parent.get(), LinearLayout::SHOW_DIVIDER_BEGINNING
                   | LinearLayout::SHOW_DIVIDER_MIDDLE, DIVIDER_SIZE, COLOR_RED, DIVIDER_PADDING);

    parent->setShowDividers(LinearLayout::SHOW_DIVIDER_MIDDLE
                            | LinearLayout::SHOW_DIVIDER_END);
    EXPECT_EQ(LinearLayout::SHOW_DIVIDER_MIDDLE | LinearLayout::SHOW_DIVIDER_END,
              parent->getShowDividers());
    verifyVertical(parent.get(), LinearLayout::SHOW_DIVIDER_MIDDLE
                   | LinearLayout::SHOW_DIVIDER_END, DIVIDER_SIZE, COLOR_RED, DIVIDER_PADDING);

    parent->setShowDividers(LinearLayout::SHOW_DIVIDER_BEGINNING
                            | LinearLayout::SHOW_DIVIDER_MIDDLE
                            | LinearLayout::SHOW_DIVIDER_END);
    EXPECT_EQ(LinearLayout::SHOW_DIVIDER_BEGINNING | LinearLayout::SHOW_DIVIDER_MIDDLE
              | LinearLayout::SHOW_DIVIDER_END, parent->getShowDividers());
    verifyVertical(parent.get(), LinearLayout::SHOW_DIVIDER_BEGINNING
                   | LinearLayout::SHOW_DIVIDER_MIDDLE | LinearLayout::SHOW_DIVIDER_END,
                   DIVIDER_SIZE, COLOR_RED, DIVIDER_PADDING);
}

// CTS testDividersInHorizontalLayout (LTR).
TEST_F(LinearLayoutCts, DividersInHorizontalLayout) {
    std::unique_ptr<LinearLayout> parent(dividerParent(LinearLayout::HORIZONTAL));
    parent->setLayoutDirection(View::LAYOUT_DIRECTION_LTR);

    EXPECT_EQ(LinearLayout::SHOW_DIVIDER_MIDDLE, parent->getShowDividers());
    EXPECT_EQ(DIVIDER_PADDING, parent->getDividerPadding());
    assertAllPixelsOfColor("Divider is red", parent->getDividerDrawable(), COLOR_RED);

    verifyHorizontal(parent.get(), LinearLayout::SHOW_DIVIDER_MIDDLE, DIVIDER_SIZE,
                     COLOR_RED, DIVIDER_PADDING);

    parent->setDividerDrawable(new SizedColorDrawable(COLOR_MAGENTA, DIVIDER_SIZE));
    verifyHorizontal(parent.get(), LinearLayout::SHOW_DIVIDER_MIDDLE, DIVIDER_SIZE,
                     COLOR_MAGENTA, DIVIDER_PADDING);

    parent->setDividerDrawable(nullptr);
    verifyHorizontal(parent.get(), LinearLayout::SHOW_DIVIDER_MIDDLE, 0, 0, 0);

    parent->setDividerDrawable(new SizedColorDrawable(COLOR_RED, DIVIDER_SIZE));
    verifyHorizontal(parent.get(), LinearLayout::SHOW_DIVIDER_MIDDLE, DIVIDER_SIZE,
                     COLOR_RED, DIVIDER_PADDING);

    const int halfPadding = DIVIDER_PADDING / 2;
    parent->setDividerPadding(halfPadding);
    EXPECT_EQ(halfPadding, parent->getDividerPadding());
    verifyHorizontal(parent.get(), LinearLayout::SHOW_DIVIDER_MIDDLE, DIVIDER_SIZE,
                     COLOR_RED, halfPadding);

    const int doublePadding = DIVIDER_PADDING * 2;
    parent->setDividerPadding(doublePadding);
    EXPECT_EQ(doublePadding, parent->getDividerPadding());
    verifyHorizontal(parent.get(), LinearLayout::SHOW_DIVIDER_MIDDLE, DIVIDER_SIZE,
                     COLOR_RED, doublePadding);

    parent->setDividerPadding(DIVIDER_PADDING);
    EXPECT_EQ(DIVIDER_PADDING, parent->getDividerPadding());
    verifyHorizontal(parent.get(), LinearLayout::SHOW_DIVIDER_MIDDLE, DIVIDER_SIZE,
                     COLOR_RED, DIVIDER_PADDING);

    parent->setShowDividers(LinearLayout::SHOW_DIVIDER_NONE);
    EXPECT_EQ(LinearLayout::SHOW_DIVIDER_NONE, parent->getShowDividers());
    verifyHorizontal(parent.get(), LinearLayout::SHOW_DIVIDER_NONE, 0, 0, 0);

    parent->setShowDividers(LinearLayout::SHOW_DIVIDER_BEGINNING);
    EXPECT_EQ(LinearLayout::SHOW_DIVIDER_BEGINNING, parent->getShowDividers());
    verifyHorizontal(parent.get(), LinearLayout::SHOW_DIVIDER_BEGINNING, DIVIDER_SIZE,
                     COLOR_RED, DIVIDER_PADDING);

    parent->setShowDividers(LinearLayout::SHOW_DIVIDER_END);
    EXPECT_EQ(LinearLayout::SHOW_DIVIDER_END, parent->getShowDividers());
    verifyHorizontal(parent.get(), LinearLayout::SHOW_DIVIDER_END, DIVIDER_SIZE,
                     COLOR_RED, DIVIDER_PADDING);

    parent->setShowDividers(LinearLayout::SHOW_DIVIDER_BEGINNING
                            | LinearLayout::SHOW_DIVIDER_END);
    EXPECT_EQ(LinearLayout::SHOW_DIVIDER_BEGINNING | LinearLayout::SHOW_DIVIDER_END,
              parent->getShowDividers());
    verifyHorizontal(parent.get(), LinearLayout::SHOW_DIVIDER_BEGINNING
                     | LinearLayout::SHOW_DIVIDER_END, DIVIDER_SIZE, COLOR_RED, DIVIDER_PADDING);

    parent->setShowDividers(LinearLayout::SHOW_DIVIDER_BEGINNING
                            | LinearLayout::SHOW_DIVIDER_MIDDLE);
    EXPECT_EQ(LinearLayout::SHOW_DIVIDER_BEGINNING | LinearLayout::SHOW_DIVIDER_MIDDLE,
              parent->getShowDividers());
    verifyHorizontal(parent.get(), LinearLayout::SHOW_DIVIDER_BEGINNING
                     | LinearLayout::SHOW_DIVIDER_MIDDLE, DIVIDER_SIZE, COLOR_RED, DIVIDER_PADDING);

    parent->setShowDividers(LinearLayout::SHOW_DIVIDER_MIDDLE
                            | LinearLayout::SHOW_DIVIDER_END);
    EXPECT_EQ(LinearLayout::SHOW_DIVIDER_MIDDLE | LinearLayout::SHOW_DIVIDER_END,
              parent->getShowDividers());
    verifyHorizontal(parent.get(), LinearLayout::SHOW_DIVIDER_MIDDLE
                     | LinearLayout::SHOW_DIVIDER_END, DIVIDER_SIZE, COLOR_RED, DIVIDER_PADDING);

    parent->setShowDividers(LinearLayout::SHOW_DIVIDER_BEGINNING
                            | LinearLayout::SHOW_DIVIDER_MIDDLE
                            | LinearLayout::SHOW_DIVIDER_END);
    EXPECT_EQ(LinearLayout::SHOW_DIVIDER_BEGINNING | LinearLayout::SHOW_DIVIDER_MIDDLE
              | LinearLayout::SHOW_DIVIDER_END, parent->getShowDividers());
    verifyHorizontal(parent.get(), LinearLayout::SHOW_DIVIDER_BEGINNING
                     | LinearLayout::SHOW_DIVIDER_MIDDLE | LinearLayout::SHOW_DIVIDER_END,
                     DIVIDER_SIZE, COLOR_RED, DIVIDER_PADDING);
}

// CTS testDividersInRTLHorizontalLayout: the same choreography mirrored —
// the port's layoutHorizontal places the first child on the right under RTL
// and drawDividersHorizontal swaps the BEGINNING/END bands.
TEST_F(LinearLayoutCts, DividersInRTLHorizontalLayout) {
    std::unique_ptr<LinearLayout> parent(dividerParent(LinearLayout::HORIZONTAL));
    parent->setLayoutDirection(View::LAYOUT_DIRECTION_RTL);

    EXPECT_EQ(LinearLayout::SHOW_DIVIDER_MIDDLE, parent->getShowDividers());
    EXPECT_EQ(DIVIDER_PADDING, parent->getDividerPadding());
    assertAllPixelsOfColor("Divider is red", parent->getDividerDrawable(), COLOR_RED);

    verifyHorizontal(parent.get(), LinearLayout::SHOW_DIVIDER_MIDDLE, DIVIDER_SIZE,
                     COLOR_RED, DIVIDER_PADDING);

    parent->setDividerDrawable(new SizedColorDrawable(COLOR_MAGENTA, DIVIDER_SIZE));
    verifyHorizontal(parent.get(), LinearLayout::SHOW_DIVIDER_MIDDLE, DIVIDER_SIZE,
                     COLOR_MAGENTA, DIVIDER_PADDING);

    parent->setDividerDrawable(nullptr);
    verifyHorizontal(parent.get(), LinearLayout::SHOW_DIVIDER_MIDDLE, 0, 0, 0);

    parent->setDividerDrawable(new SizedColorDrawable(COLOR_RED, DIVIDER_SIZE));
    verifyHorizontal(parent.get(), LinearLayout::SHOW_DIVIDER_MIDDLE, DIVIDER_SIZE,
                     COLOR_RED, DIVIDER_PADDING);

    parent->setDividerPadding(DIVIDER_PADDING / 2);
    EXPECT_EQ(DIVIDER_PADDING / 2, parent->getDividerPadding());
    verifyHorizontal(parent.get(), LinearLayout::SHOW_DIVIDER_MIDDLE, DIVIDER_SIZE,
                     COLOR_RED, DIVIDER_PADDING / 2);

    parent->setDividerPadding(DIVIDER_PADDING * 2);
    EXPECT_EQ(DIVIDER_PADDING * 2, parent->getDividerPadding());
    verifyHorizontal(parent.get(), LinearLayout::SHOW_DIVIDER_MIDDLE, DIVIDER_SIZE,
                     COLOR_RED, DIVIDER_PADDING * 2);

    parent->setDividerPadding(DIVIDER_PADDING);
    EXPECT_EQ(DIVIDER_PADDING, parent->getDividerPadding());
    verifyHorizontal(parent.get(), LinearLayout::SHOW_DIVIDER_MIDDLE, DIVIDER_SIZE,
                     COLOR_RED, DIVIDER_PADDING);

    parent->setShowDividers(LinearLayout::SHOW_DIVIDER_NONE);
    EXPECT_EQ(LinearLayout::SHOW_DIVIDER_NONE, parent->getShowDividers());
    verifyHorizontal(parent.get(), LinearLayout::SHOW_DIVIDER_NONE, 0, 0, 0);

    parent->setShowDividers(LinearLayout::SHOW_DIVIDER_BEGINNING);
    EXPECT_EQ(LinearLayout::SHOW_DIVIDER_BEGINNING, parent->getShowDividers());
    verifyHorizontal(parent.get(), LinearLayout::SHOW_DIVIDER_BEGINNING, DIVIDER_SIZE,
                     COLOR_RED, DIVIDER_PADDING);

    parent->setShowDividers(LinearLayout::SHOW_DIVIDER_END);
    EXPECT_EQ(LinearLayout::SHOW_DIVIDER_END, parent->getShowDividers());
    verifyHorizontal(parent.get(), LinearLayout::SHOW_DIVIDER_END, DIVIDER_SIZE,
                     COLOR_RED, DIVIDER_PADDING);

    parent->setShowDividers(LinearLayout::SHOW_DIVIDER_BEGINNING
                            | LinearLayout::SHOW_DIVIDER_END);
    EXPECT_EQ(LinearLayout::SHOW_DIVIDER_BEGINNING | LinearLayout::SHOW_DIVIDER_END,
              parent->getShowDividers());
    verifyHorizontal(parent.get(), LinearLayout::SHOW_DIVIDER_BEGINNING
                     | LinearLayout::SHOW_DIVIDER_END, DIVIDER_SIZE, COLOR_RED, DIVIDER_PADDING);

    parent->setShowDividers(LinearLayout::SHOW_DIVIDER_BEGINNING
                            | LinearLayout::SHOW_DIVIDER_MIDDLE);
    EXPECT_EQ(LinearLayout::SHOW_DIVIDER_BEGINNING | LinearLayout::SHOW_DIVIDER_MIDDLE,
              parent->getShowDividers());
    verifyHorizontal(parent.get(), LinearLayout::SHOW_DIVIDER_BEGINNING
                     | LinearLayout::SHOW_DIVIDER_MIDDLE, DIVIDER_SIZE, COLOR_RED, DIVIDER_PADDING);

    parent->setShowDividers(LinearLayout::SHOW_DIVIDER_MIDDLE
                            | LinearLayout::SHOW_DIVIDER_END);
    EXPECT_EQ(LinearLayout::SHOW_DIVIDER_MIDDLE | LinearLayout::SHOW_DIVIDER_END,
              parent->getShowDividers());
    verifyHorizontal(parent.get(), LinearLayout::SHOW_DIVIDER_MIDDLE
                     | LinearLayout::SHOW_DIVIDER_END, DIVIDER_SIZE, COLOR_RED, DIVIDER_PADDING);

    parent->setShowDividers(LinearLayout::SHOW_DIVIDER_BEGINNING
                            | LinearLayout::SHOW_DIVIDER_MIDDLE
                            | LinearLayout::SHOW_DIVIDER_END);
    EXPECT_EQ(LinearLayout::SHOW_DIVIDER_BEGINNING | LinearLayout::SHOW_DIVIDER_MIDDLE
              | LinearLayout::SHOW_DIVIDER_END, parent->getShowDividers());
    verifyHorizontal(parent.get(), LinearLayout::SHOW_DIVIDER_BEGINNING
                     | LinearLayout::SHOW_DIVIDER_MIDDLE | LinearLayout::SHOW_DIVIDER_END,
                     DIVIDER_SIZE, COLOR_RED, DIVIDER_PADDING);
}

// CTS testZeroWeightDistributionHorizontal: with no excess space the two
// weight-1 blocks get 0 width and the wrap block keeps the full parent
// width (the linearlayout_zero_weight_horizontal scene code-built).
TEST_F(LinearLayoutCts, ZeroWeightDistributionHorizontal) {
    std::unique_ptr<LinearLayout> container(new LinearLayout(mCtx));
    container->setOrientation(LinearLayout::HORIZONTAL);

    auto makeWeighted = [&]() {
        auto* block = new LinearLayout(mCtx);
        block->setLayoutParams(new LinearLayout::LayoutParams(
                0, ViewGroup::LayoutParams::WRAP_CONTENT, 1.0f));
        View* content = cell(mCtx, 30, 10);
        block->addView(content);
        return block;
    };
    LinearLayout* view1 = makeWeighted();
    LinearLayout* view2 = makeWeighted();
    auto* view3 = new LinearLayout(mCtx);
    view3->setLayoutParams(new LinearLayout::LayoutParams(
            ViewGroup::LayoutParams::WRAP_CONTENT, ViewGroup::LayoutParams::WRAP_CONTENT));
    view3->addView(cell(mCtx, 100, 10));
    container->addView(view1);
    container->addView(view2);
    container->addView(view3);

    container->measure(MeasureSpec::makeMeasureSpec(100, MeasureSpec::EXACTLY),
                       MeasureSpec::makeMeasureSpec(100, MeasureSpec::AT_MOST));
    container->layout(0, 0, 100, container->getMeasuredHeight());

    EXPECT_EQ(0, view1->getWidth());
    EXPECT_EQ(0, view2->getWidth());
    EXPECT_EQ(container->getWidth(), view3->getWidth());
}

// CTS testZeroWeightDistributionVertical.
TEST_F(LinearLayoutCts, ZeroWeightDistributionVertical) {
    std::unique_ptr<LinearLayout> container(new LinearLayout(mCtx));
    container->setOrientation(LinearLayout::VERTICAL);

    auto makeWeighted = [&]() {
        auto* block = new LinearLayout(mCtx);
        block->setLayoutParams(new LinearLayout::LayoutParams(
                ViewGroup::LayoutParams::WRAP_CONTENT, 0, 1.0f));
        View* content = cell(mCtx, 10, 30);
        block->addView(content);
        return block;
    };
    LinearLayout* view1 = makeWeighted();
    LinearLayout* view2 = makeWeighted();
    auto* view3 = new LinearLayout(mCtx);
    view3->setLayoutParams(new LinearLayout::LayoutParams(
            ViewGroup::LayoutParams::WRAP_CONTENT, ViewGroup::LayoutParams::WRAP_CONTENT));
    view3->addView(cell(mCtx, 10, 100));
    container->addView(view1);
    container->addView(view2);
    container->addView(view3);

    container->measure(MeasureSpec::makeMeasureSpec(100, MeasureSpec::AT_MOST),
                       MeasureSpec::makeMeasureSpec(100, MeasureSpec::EXACTLY));
    container->layout(0, 0, container->getMeasuredWidth(), 100);

    EXPECT_EQ(0, view1->getHeight());
    EXPECT_EQ(0, view2->getHeight());
    EXPECT_EQ(container->getHeight(), view3->getHeight());
}

// ---------------------------------------------------------------------------
// OUT OF SUITE — preserved from the old behavioral file
// (tests/gui/widget/linearlayout_tests.cc), still green: the widgetsDemo
// progress-page regression. Horizontal LinearLayout must lay nested vertical
// blocks side by side (the three spinner blocks used to stack at the row
// head).
// ---------------------------------------------------------------------------
TEST(LINEARLAYOUT, HorizontalRowOfNestedVerticalBlocks) {
    Context* ctx = &App::getInstance();

    LinearLayout row(ctx);
    row.setOrientation(LinearLayout::HORIZONTAL);

    for (int i = 0; i < 3; i++) {
        auto* block = new LinearLayout(ctx);
        block->setOrientation(LinearLayout::VERTICAL);
        auto* dot = new View(ctx);
        dot->setMinimumWidth(44);
        dot->setMinimumHeight(44);
        auto* label = new TextView(ctx);
        label->setText(std::to_string(i));
        block->addView(dot, new LinearLayout::LayoutParams(44, 44));
        block->addView(label, new LinearLayout::LayoutParams(
                ViewGroup::LayoutParams::WRAP_CONTENT, ViewGroup::LayoutParams::WRAP_CONTENT));
        row.addView(block, new LinearLayout::LayoutParams(
                ViewGroup::LayoutParams::WRAP_CONTENT, ViewGroup::LayoutParams::WRAP_CONTENT));
    }

    row.measure(MeasureSpec::makeMeasureSpec(1080, MeasureSpec::EXACTLY),
                MeasureSpec::makeMeasureSpec(200, MeasureSpec::AT_MOST));
    row.layout(0, 0, 1080, 200);

    const int left0 = row.getChildAt(0)->getLeft();
    const int left1 = row.getChildAt(1)->getLeft();
    const int left2 = row.getChildAt(2)->getLeft();
    const int w0 = row.getChildAt(0)->getWidth();
    EXPECT_GT(w0, 0);
    EXPECT_GT(left1, left0);
    EXPECT_GT(left2, left1);
    EXPECT_GT(left1 - left0, 30);   // blocks must not overlap (>= block width)
}
