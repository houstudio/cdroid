// Port of AOSP CTS ViewGroupOverlayTest
// (cts/tests/tests/view/src/android/view/cts/ViewGroupOverlayTest.java).
//
// Port ledger (10 cases): all ported; 1 expected red —
//  - EXPECTED RED testRemoveNullView: android-36 ViewOverlay.java:215-217
//    guards OverlayViewGroup.remove(View) with "view must be non-null"
//    IllegalArgumentException; the port's OverlayViewGroup::remove(View*)
//    (viewoverlay.cc:184) forwards straight to ViewGroup::removeView, whose
//    null path is a silent no-op — no throw.
//
// Fixture translation: the AOSP activity hosts viewgroupoverlay_layout.xml —
// a centered FrameLayout "viewgroup_with_overlay" (100px x 100px, #FFF)
// containing RelativeLayout "level2" (50x50, bottom|right) containing
// FrameLayout "level3" (20x30, centered → absolute 65,60..85,90). The tree is
// rebuilt in code: the assertions target overlay semantics (reparenting,
// z-order, hit-testing), not XML parsing, and identical geometry is obtained
// with FrameLayout margins (level2 at 50,50; level3 at 15,10 within it).
//
// Bounds translation: AOSP Rect/setBounds/View.layout are (left, top, right,
// bottom); the port's are (x, y, width, height) — each AOSP (l, t, r, b)
// becomes (l, t, r - l, b - t).
//
// Ownership ledger (from viewoverlay.cc): drawables added to an overlay are
// OWNED by it (remove/clear delete them — never delete one yourself); views
// are borrowed (remove/clear leave them alive — the test deletes them, or the
// host tree owns them once attached).
#include <gtest/gtest.h>
#include <cdroid.h>
#include <guienvironment.h>
#include <string>
#include <vector>

#include <view/view.h>
#include <view/viewgroup.h>
#include <view/viewoverlay.h>
#include <view/viewgroupoverlay.h>
#include <view/motionevent.h>
#include <widget/framelayout.h>
#include <drawable/colordrawable.h>
#include <core/canvas.h>

using namespace cdroid;

namespace {

struct ColoredRect {
    Rect rect;      // (left, top, width, height)
    uint32_t color;
};

// Same offscreen-draw oracle as the sibling viewoverlay_touchdelegate suite
// (AOSP DrawingUtils.assertAllPixelsOfColor): render the view into an ARGB32
// surface and compare every pixel against the default fill overlaid with the
// expected color rectangles.
static void assertAllPixelsOfColor(const std::string& failMessagePrefix,
        View& view, uint32_t defaultColor, const std::vector<ColoredRect>* colorRectangles) {
    const int viewWidth = view.getWidth();
    const int viewHeight = view.getHeight();
    ASSERT_GT(viewWidth, 0);
    ASSERT_GT(viewHeight, 0);

    auto surface = Cairo::ImageSurface::create(Cairo::Surface::Format::ARGB32,
            viewWidth, viewHeight);
    Canvas canvas(surface);
    view.draw(canvas);
    surface->flush();

    auto expectedAt = [&](int x, int y) -> uint32_t {
        uint32_t expected = defaultColor;
        if (colorRectangles != nullptr) {
            for (const auto& colorRect : *colorRectangles) {
                if (x >= colorRect.rect.left && x < colorRect.rect.right()
                        && y >= colorRect.rect.top && y < colorRect.rect.bottom()) {
                    expected = colorRect.color;
                }
            }
        }
        return expected;
    };

    const auto* data = surface->get_data();
    const int stride = surface->get_stride();
    for (int row = 0; row < viewHeight; row++) {
        for (int column = 0; column < viewWidth; column++) {
            const auto* pixelRow = data + (size_t) row * stride;
            const uint32_t actual = *(const uint32_t*) (pixelRow + (size_t) column * 4);
            const uint32_t expected = expectedAt(column, row);
            ASSERT_EQ(expected, actual) << failMessagePrefix << ": mismatch at ("
                    << column << "," << row << ")";
        }
    }
}

class ViewGroupOverlayCts : public testing::Test {
protected:
    FrameLayout* mViewGroupWithOverlay = nullptr;
    ViewGroupOverlay* mViewGroupOverlay = nullptr;

    void SetUp() override {
        // viewgroup_with_overlay: 100px x 100px FrameLayout with #FFF fill.
        mViewGroupWithOverlay = new FrameLayout(&App::getInstance());
        mViewGroupWithOverlay->setBackgroundColor(Color::WHITE);
        mViewGroupWithOverlay->setLayoutParams(new ViewGroup::LayoutParams(100, 100));
        GUIEnvironment::content()->addView(mViewGroupWithOverlay, 0);
        pumpFor(200);
        ASSERT_EQ(100, mViewGroupWithOverlay->getWidth());
        ASSERT_EQ(100, mViewGroupWithOverlay->getHeight());
        mViewGroupOverlay = mViewGroupWithOverlay->getOverlay();
    }

    void TearDown() override {
        // Deleting the host cascades: its overlay's OverlayViewGroup deletes
        // its children (any view still in the overlay) and its drawables.
        GUIEnvironment::content()->removeView(mViewGroupWithOverlay);
        pumpFor(50);
        delete mViewGroupWithOverlay;
        mViewGroupWithOverlay = nullptr;
        mViewGroupOverlay = nullptr;
    }
};

TEST_F(ViewGroupOverlayCts, testBasics) {
    assertAllPixelsOfColor("Default fill", *mViewGroupWithOverlay,
            Color::WHITE, nullptr);
    ASSERT_NE(nullptr, mViewGroupOverlay) << "Overlay is not null";
}

TEST_F(ViewGroupOverlayCts, testAddNullView) {
    // AOSP IllegalArgumentException; the port throws std::runtime_error
    // (OverlayViewGroup::add null guard, viewoverlay.cc:137).
    EXPECT_THROW(mViewGroupOverlay->add((View*) nullptr), std::runtime_error);
}

TEST_F(ViewGroupOverlayCts, testRemoveNullView) {
    // AOSP expects IllegalArgumentException (android-36 ViewOverlay.java:215-217
    // "view must be non-null"). The port's guard landed 2026-10-15 -
    // std::invalid_argument is the port's IllegalArgumentException mapping.
    EXPECT_THROW(mViewGroupOverlay->remove((View*) nullptr), std::invalid_argument);
}

TEST_F(ViewGroupOverlayCts, testOverlayWithOneView) {
    // Add one colored view to the overlay
    auto* redView = new View(&App::getInstance());
    redView->setBackgroundColor(Color::RED);
    redView->layout(10, 20, 20, 20);          // AOSP layout(10, 20, 30, 40)

    mViewGroupOverlay->add(redView);

    std::vector<ColoredRect> colorRectangles = {
        {Rect::Make(10, 20, 20, 20), (uint32_t) Color::RED},
    };
    assertAllPixelsOfColor("Overlay with one red view", *mViewGroupWithOverlay,
            Color::WHITE, &colorRectangles);

    // Now remove that view from the overlay and test that we're back to pure
    // white fill. Views are borrowed: the test deletes it after remove.
    mViewGroupOverlay->remove(redView);
    assertAllPixelsOfColor("Back to default fill", *mViewGroupWithOverlay,
            Color::WHITE, nullptr);
    delete redView;
}

TEST_F(ViewGroupOverlayCts, testOverlayWithNonOverlappingViews) {
    // Add three views to the overlay
    auto* redView = new View(&App::getInstance());
    redView->setBackgroundColor(Color::RED);
    redView->layout(10, 20, 20, 20);          // AOSP (10, 20, 30, 40)
    auto* greenView = new View(&App::getInstance());
    greenView->setBackgroundColor(Color::GREEN);
    greenView->layout(60, 30, 30, 20);        // AOSP (60, 30, 90, 50)
    auto* blueView = new View(&App::getInstance());
    blueView->setBackgroundColor(Color::BLUE);
    blueView->layout(40, 60, 40, 30);         // AOSP (40, 60, 80, 90)

    mViewGroupOverlay->add(redView);
    mViewGroupOverlay->add(greenView);
    mViewGroupOverlay->add(blueView);

    std::vector<ColoredRect> colorRectangles = {
        {Rect::Make(10, 20, 20, 20), (uint32_t) Color::RED},
        {Rect::Make(60, 30, 30, 20), (uint32_t) Color::GREEN},
        {Rect::Make(40, 60, 40, 30), (uint32_t) Color::BLUE},
    };
    assertAllPixelsOfColor("Overlay with three views", *mViewGroupWithOverlay,
            Color::WHITE, &colorRectangles);

    // Remove one of the views from the overlay
    mViewGroupOverlay->remove(greenView);
    colorRectangles.clear();
    colorRectangles.push_back({Rect::Make(10, 20, 20, 20), (uint32_t) Color::RED});
    colorRectangles.push_back({Rect::Make(40, 60, 40, 30), (uint32_t) Color::BLUE});
    assertAllPixelsOfColor("Overlay with two views", *mViewGroupWithOverlay,
            Color::WHITE, &colorRectangles);

    // Clear all views from the overlay and test that we're back to pure white
    // fill. clear() removes views without deleting them.
    mViewGroupOverlay->clear();
    assertAllPixelsOfColor("Back to default fill", *mViewGroupWithOverlay,
            Color::WHITE, nullptr);
    delete redView;
    delete greenView;
    delete blueView;
}

TEST_F(ViewGroupOverlayCts, testOverlayWithNonOverlappingViewAndDrawable) {
    // Add one view and one drawable to the overlay
    auto* redView = new View(&App::getInstance());
    redView->setBackgroundColor(Color::RED);
    redView->layout(10, 20, 20, 20);          // AOSP (10, 20, 30, 40)
    auto* greenDrawable = new ColorDrawable(Color::GREEN);
    greenDrawable->setBounds(60, 30, 30, 20); // AOSP setBounds(60, 30, 90, 50)

    mViewGroupOverlay->add(redView);
    mViewGroupOverlay->add(greenDrawable);

    std::vector<ColoredRect> colorRectangles = {
        {Rect::Make(10, 20, 20, 20), (uint32_t) Color::RED},
        {Rect::Make(60, 30, 30, 20), (uint32_t) Color::GREEN},
    };
    assertAllPixelsOfColor("Overlay with one view and one drawable",
            *mViewGroupWithOverlay, Color::WHITE, &colorRectangles);

    // Remove the view from the overlay. The drawable stays (the overlay owns
    // and will delete it — never delete it here).
    mViewGroupOverlay->remove(redView);
    colorRectangles.clear();
    colorRectangles.push_back({Rect::Make(60, 30, 30, 20), (uint32_t) Color::GREEN});
    assertAllPixelsOfColor("Overlay with one drawable", *mViewGroupWithOverlay,
            Color::WHITE, &colorRectangles);

    // Clear everything from the overlay and test that we're back to pure white
    // fill
    mViewGroupOverlay->clear();
    assertAllPixelsOfColor("Back to default fill", *mViewGroupWithOverlay,
            Color::WHITE, nullptr);
    delete redView;
}

TEST_F(ViewGroupOverlayCts, testOverlayWithOverlappingViews) {
    // Add two overlapping colored views to the overlay
    auto* redView = new View(&App::getInstance());
    redView->setBackgroundColor(Color::RED);
    redView->layout(10, 20, 50, 20);          // AOSP (10, 20, 60, 40)
    auto* greenView = new View(&App::getInstance());
    greenView->setBackgroundColor(Color::GREEN);
    greenView->layout(30, 20, 50, 20);        // AOSP (30, 20, 80, 40)

    mViewGroupOverlay->add(redView);
    mViewGroupOverlay->add(greenView);

    // Our overlay views overlap in horizontal 30-60 range. Here we test that
    // the second view is the one that is drawn last in that range.
    std::vector<ColoredRect> colorRectangles = {
        {Rect::Make(10, 20, 20, 20), (uint32_t) Color::RED},
        {Rect::Make(30, 20, 50, 20), (uint32_t) Color::GREEN},
    };
    assertAllPixelsOfColor("Overlay with two views", *mViewGroupWithOverlay,
            Color::WHITE, &colorRectangles);

    // Remove the second view from the overlay
    mViewGroupOverlay->remove(greenView);
    colorRectangles.clear();
    colorRectangles.push_back({Rect::Make(10, 20, 50, 20), (uint32_t) Color::RED});
    assertAllPixelsOfColor("Overlay with one view", *mViewGroupWithOverlay,
            Color::WHITE, &colorRectangles);

    // Clear all views from the overlay and test that we're back to pure white
    // fill
    mViewGroupOverlay->clear();
    assertAllPixelsOfColor("Back to default fill", *mViewGroupWithOverlay,
            Color::WHITE, nullptr);
    delete redView;
    delete greenView;
}

TEST_F(ViewGroupOverlayCts, testOverlayWithOverlappingViewAndDrawable) {
    // Add two overlapping colored views to the overlay
    auto* redDrawable = new ColorDrawable(Color::RED);
    redDrawable->setBounds(10, 20, 50, 20);   // AOSP setBounds(10, 20, 60, 40)
    auto* greenView = new View(&App::getInstance());
    greenView->setBackgroundColor(Color::GREEN);
    greenView->layout(30, 20, 50, 20);        // AOSP (30, 20, 80, 40)

    mViewGroupOverlay->add(redDrawable);
    mViewGroupOverlay->add(greenView);

    // Our overlay views overlap in horizontal 30-60 range. Even though the
    // green view was added after the red drawable, *all* overlay drawables are
    // drawn after the overlay views. So in the overlap range we expect color
    // red
    std::vector<ColoredRect> colorRectangles = {
        {Rect::Make(10, 20, 50, 20), (uint32_t) Color::RED},
        {Rect::Make(60, 20, 20, 20), (uint32_t) Color::GREEN},
    };
    assertAllPixelsOfColor("Overlay with one view and one drawable",
            *mViewGroupWithOverlay, Color::WHITE, &colorRectangles);

    // Remove the drawable from the overlay (it is deleted by the overlay)
    mViewGroupOverlay->remove(redDrawable);
    colorRectangles.clear();
    colorRectangles.push_back({Rect::Make(30, 20, 50, 20), (uint32_t) Color::GREEN});
    assertAllPixelsOfColor("Overlay with one view", *mViewGroupWithOverlay,
            Color::WHITE, &colorRectangles);

    // Clear all views from the overlay and test that we're back to pure white
    // fill
    mViewGroupOverlay->clear();
    assertAllPixelsOfColor("Back to default fill", *mViewGroupWithOverlay,
            Color::WHITE, nullptr);
    delete greenView;
}

TEST_F(ViewGroupOverlayCts, testOverlayViewNoClicks) {
    // Add one colored view with mock click listener to the overlay
    auto* redView = new View(&App::getInstance());
    redView->setBackgroundColor(Color::RED);
    int clicks = 0;   // Mockito mock(View.OnClickListener) + verify(never())
    redView->setOnClickListener([&clicks](View&) { clicks++; });
    redView->layout(10, 20, 20, 20);          // AOSP layout(10, 20, 30, 40)

    mViewGroupOverlay->add(redView);

    // Emulate a tap in the center of the host view group (AOSP
    // CtsTouchUtils.emulateTapOnViewCenter on mViewGroupWithOverlay — injected
    // at the window; dispatching at the host exercises the same hit test: the
    // overlay content is not part of the host's child list).
    const float cx = mViewGroupWithOverlay->getWidth() / 2.f;
    const float cy = mViewGroupWithOverlay->getHeight() / 2.f;
    auto tap = [&]() {
        MotionEvent* e = MotionEvent::obtain(0, 0, MotionEvent::ACTION_DOWN, cx, cy, 0);
        mViewGroupWithOverlay->dispatchTouchEvent(*e);
        e->recycle();
        e = MotionEvent::obtain(0, 0, MotionEvent::ACTION_UP, cx, cy, 0);
        mViewGroupWithOverlay->dispatchTouchEvent(*e);
        e->recycle();
    };
    tap();

    // Verify that our mock listener hasn't been called
    ASSERT_EQ(0, clicks);

    mViewGroupOverlay->remove(redView);
    delete redView;
}

TEST_F(ViewGroupOverlayCts, testOverlayReparenting) {
    // Rebuild the level2/level3 subtree of viewgroupoverlay_layout.xml with
    // identical geometry: level2 50x50 at host (50,50) — AOSP bottom|right in
    // the 100x100 host; level3 20x30 centered inside level2 — AOSP
    // centerInParent gives (15,10) inside level2 → absolute (65,60)..(85,90).
    auto* level2View = new FrameLayout(&App::getInstance());
    auto* level2Params = new FrameLayout::LayoutParams(50, 50);
    level2Params->leftMargin = 50;
    level2Params->topMargin = 50;
    mViewGroupWithOverlay->addView(level2View, level2Params);

    auto* level3View = new FrameLayout(&App::getInstance());
    auto* level3Params = new FrameLayout::LayoutParams(20, 30);
    level3Params->leftMargin = 15;
    level3Params->topMargin = 10;
    level2View->addView(level3View, level3Params);
    pumpFor(200);

    // Find the view that we're about to add to our overlay
    ASSERT_TRUE(level2View == level3View->getParent());

    // Set the fill of this view to red
    level3View->setBackgroundColor(Color::RED);
    mViewGroupOverlay->add(level3View);

    // At this point we expect the view that was added to the overlay to have
    // been removed from its original parent
    ASSERT_FALSE(level2View == level3View->getParent());

    // Check the expected visual appearance of our view group. We expect that
    // the view that was added to the overlay maintains its relative location
    // inside the activity (absolute 65,60..85,90 → (65, 60, 20, 30)).
    std::vector<ColoredRect> colorRectangles = {
        {Rect::Make(65, 60, 20, 30), (uint32_t) Color::RED},
    };
    assertAllPixelsOfColor("Empty overlay before adding grandchild",
            *mViewGroupWithOverlay, Color::WHITE, &colorRectangles);

    // level3View is now a child of the overlay's OverlayViewGroup — deleted
    // with the host in TearDown; level2View stays a host child likewise.
}

}  // namespace
