// Port of AOSP CTS ViewOverlayTest + TouchDelegateTest (android-12).
//  - ViewOverlay: the structural contract — non-null overlay, set-like
//    add/remove (double-add counts once, double-remove is a no-op). The AOSP
//    pixel choreography belongs to the visual tier.
//  - TouchDelegate: bounds routing — a hit inside the delegate bounds goes
//    to the delegate view, outside does not.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <guienvironment.h>
#include <string>
#include <vector>
#include <view/view.h>
#include <view/viewoverlay.h>
#include <view/viewgroupoverlay.h>
#include <view/viewgroup.h>
#include <view/touchdelegate.h>
#include <drawable/colordrawable.h>
#include <widget/linearlayout.h>
#include <core/canvas.h>

using namespace cdroid;

namespace {

class OverlayTouchDelegateCts : public testing::Test {
protected:
    void TearDown() override { pumpFor(100); }
};

TEST_F(OverlayTouchDelegateCts, OverlayBasics) {
    View view(&App::getInstance());
    ViewOverlay* overlay = view.getOverlay();
    ASSERT_NE(nullptr, overlay);
}

TEST_F(OverlayTouchDelegateCts, OverlayAddRemoveSemantics) {
    View view(&App::getInstance());
    ViewOverlay* overlay = view.getOverlay();

    auto* red = new ColorDrawable(Color::RED);
    red->setBounds(20, 30, 40, 50);

    // Double-add: the overlay holds the drawable once (remove clears it).
    overlay->add(red);
    overlay->add(red);
    overlay->remove(red);
    overlay->remove(red);   // double-remove is a no-op

    // Null add/remove throws (AOSP IllegalArgumentException equivalent).
    ASSERT_THROW(overlay->add(nullptr), std::runtime_error);
    ASSERT_THROW(overlay->remove(nullptr), std::runtime_error);
}

TEST_F(OverlayTouchDelegateCts, ViewGroupOverlayAddView) {
    LinearLayout host(&App::getInstance());
    host.setLayoutParams(new ViewGroup::LayoutParams(200, 200));
    GUIEnvironment::content()->addView(&host, 0);
    pumpFor(100);

    auto* child = new View(&App::getInstance());
    child->setLayoutParams(new ViewGroup::LayoutParams(20, 20));

    ViewGroupOverlay* overlay = host.getOverlay();
    overlay->add(child);
    overlay->remove(child);

    GUIEnvironment::content()->removeView(&host);
    pumpFor(50);
    delete child;
}

TEST_F(OverlayTouchDelegateCts, TouchDelegateBoundsRouting) {
    View delegateView(&App::getInstance());
    int delegateHits = 0;
    delegateView.setOnTouchListener([&delegateHits](View&, MotionEvent&) {
        delegateHits++;
        return true;
    });

    Rect bounds;
    bounds.set(0, 0, 100, 100);
    TouchDelegate touchDelegate(bounds, &delegateView);

    auto inBounds = [&](float x, float y) {
        MotionEvent* e = MotionEvent::obtain(0, 0, MotionEvent::ACTION_DOWN, x, y, 0);
        const bool handled = touchDelegate.onTouchEvent(*e);
        e->recycle();
        return handled;
    };

    ASSERT_TRUE(inBounds(50.f, 50.f));
    ASSERT_EQ(1, delegateHits);

    // Outside the delegate bounds: not routed.
    ASSERT_FALSE(inBounds(150.f, 150.f));
    ASSERT_EQ(1, delegateHits);
}

TEST_F(OverlayTouchDelegateCts, ViewTouchDelegateInstall) {
    View view(&App::getInstance());
    ASSERT_EQ(nullptr, view.getTouchDelegate());

    Rect bounds;
    bounds.set(0, 0, 50, 50);
    auto* delegate = new TouchDelegate(bounds, &view);
    view.setTouchDelegate(delegate);
    ASSERT_EQ(delegate, view.getTouchDelegate());
    // The view owns the delegate (deleted in its dtor).
}

// ---------------------------------------------------------------------------
// AOSP CTS ViewOverlayTest pixel choreography
// (cts/tests/tests/view/src/android/view/cts/ViewOverlayTest.java, android-16
// r4 tree) — the DrawingUtils.assertAllPixelsOfColor tier, drawn headlessly:
// the view renders into an offscreen ARGB32 surface and every pixel is
// compared against the default fill overlaid with the expected color
// rectangles.
//
// Fixture translation: the AOSP activity hosts view_with_overlay — a View
// sized 100px x 100px with a #FFF background. Rebuilt in code and attached to
// the gui test window host (draw() needs a laid-out view).
//
// Bounds translation: AOSP Rect/setBounds are (left, top, right, bottom);
// the port's Drawable::setBounds and Rect are (x, y, width, height), so each
// CTS (l, t, r, b) becomes (l, t, r - l, b - t) — same on-screen rectangle.
// ---------------------------------------------------------------------------

struct ColoredRect {
    Rect rect;      // (left, top, width, height)
    uint32_t color;
};

static void assertAllPixelsOfColor(const std::string& failMessagePrefix,
        View& view, uint32_t defaultColor, const std::vector<ColoredRect>* colorRectangles) {
    const int viewWidth = view.getWidth();
    const int viewHeight = view.getHeight();
    ASSERT_GT(viewWidth, 0);
    ASSERT_GT(viewHeight, 0);

    // Draw the view into an offscreen bitmap, like the CTS DrawingUtils.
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

class ViewOverlayCts : public testing::Test {
protected:
    View* mViewWithOverlay = nullptr;

    void SetUp() override {
        // view_with_overlay: 100px x 100px View with a white background.
        mViewWithOverlay = new View(&App::getInstance());
        mViewWithOverlay->setBackgroundColor(Color::WHITE);
        mViewWithOverlay->setLayoutParams(new ViewGroup::LayoutParams(100, 100));
        GUIEnvironment::content()->addView(mViewWithOverlay, 0);
        pumpFor(200);
        ASSERT_EQ(100, mViewWithOverlay->getWidth());
        ASSERT_EQ(100, mViewWithOverlay->getHeight());
    }

    void TearDown() override {
        GUIEnvironment::content()->removeView(mViewWithOverlay);
        pumpFor(50);
        delete mViewWithOverlay;
    }
};

TEST_F(ViewOverlayCts, testBasics) {
    assertAllPixelsOfColor("Default fill", *mViewWithOverlay,
            Color::WHITE, nullptr);
    ASSERT_NE(nullptr, mViewWithOverlay->getOverlay()) << "Overlay is not null";
}

// AOSP expects IllegalArgumentException; the port throws std::runtime_error
// (OverlayViewGroup::add/remove null checks).
TEST_F(ViewOverlayCts, testAddNullDrawable) {
    EXPECT_THROW(mViewWithOverlay->getOverlay()->add(nullptr), std::runtime_error);
}

TEST_F(ViewOverlayCts, testRemoveNullDrawable) {
    EXPECT_THROW(mViewWithOverlay->getOverlay()->remove(nullptr), std::runtime_error);
}

TEST_F(ViewOverlayCts, testOverlayWithOneDrawable) {
    // Add one colored drawable to the overlay
    auto* redDrawable = new ColorDrawable(Color::RED);
    redDrawable->setBounds(20, 30, 20, 20);   // AOSP setBounds(20, 30, 40, 50)
    mViewWithOverlay->getOverlay()->add(redDrawable);

    std::vector<ColoredRect> colorRectangles = {
        {Rect::Make(20, 30, 20, 20), (uint32_t) Color::RED},
    };
    assertAllPixelsOfColor("Overlay with one red drawable", *mViewWithOverlay,
            Color::WHITE, &colorRectangles);

    // Now remove that drawable from the overlay and test that we're back to
    // pure white fill
    mViewWithOverlay->getOverlay()->remove(redDrawable);
    assertAllPixelsOfColor("Back to default fill", *mViewWithOverlay,
            Color::WHITE, nullptr);
}

TEST_F(ViewOverlayCts, testAddTheSameDrawableTwice) {
    auto* redDrawable = new ColorDrawable(Color::RED);
    redDrawable->setBounds(20, 30, 20, 20);   // AOSP setBounds(20, 30, 40, 50)
    // Add the same drawable twice
    mViewWithOverlay->getOverlay()->add(redDrawable);
    mViewWithOverlay->getOverlay()->add(redDrawable);

    std::vector<ColoredRect> colorRectangles = {
        {Rect::Make(20, 30, 20, 20), (uint32_t) Color::RED},
    };
    assertAllPixelsOfColor("Overlay with one red drawable", *mViewWithOverlay,
            Color::WHITE, &colorRectangles);

    // Now remove that drawable from the overlay and test that we're back to
    // pure white fill
    mViewWithOverlay->getOverlay()->remove(redDrawable);
    assertAllPixelsOfColor("Back to default fill", *mViewWithOverlay,
            Color::WHITE, nullptr);
}

TEST_F(ViewOverlayCts, testRemoveTheSameDrawableTwice) {
    // Add one colored drawable to the overlay
    auto* redDrawable = new ColorDrawable(Color::RED);
    redDrawable->setBounds(20, 30, 20, 20);   // AOSP setBounds(20, 30, 40, 50)
    mViewWithOverlay->getOverlay()->add(redDrawable);

    std::vector<ColoredRect> colorRectangles = {
        {Rect::Make(20, 30, 20, 20), (uint32_t) Color::RED},
    };
    assertAllPixelsOfColor("Overlay with one red drawable", *mViewWithOverlay,
            Color::WHITE, &colorRectangles);

    // Now remove that drawable from the overlay and test that we're back to
    // pure white fill. Remove the drawable twice. The second is a no-op.
    mViewWithOverlay->getOverlay()->remove(redDrawable);
    mViewWithOverlay->getOverlay()->remove(redDrawable);
    assertAllPixelsOfColor("Back to default fill", *mViewWithOverlay,
            Color::WHITE, nullptr);
}

TEST_F(ViewOverlayCts, testOverlayWithNonOverlappingDrawables) {
    // Add three color drawables to the overlay
    auto* redDrawable = new ColorDrawable(Color::RED);
    redDrawable->setBounds(10, 20, 20, 20);   // AOSP (10, 20, 30, 40)
    auto* greenDrawable = new ColorDrawable(Color::GREEN);
    greenDrawable->setBounds(60, 30, 30, 20); // AOSP (60, 30, 90, 50)
    auto* blueDrawable = new ColorDrawable(Color::BLUE);
    blueDrawable->setBounds(40, 60, 40, 30);  // AOSP (40, 60, 80, 90)

    mViewWithOverlay->getOverlay()->add(redDrawable);
    mViewWithOverlay->getOverlay()->add(greenDrawable);
    mViewWithOverlay->getOverlay()->add(blueDrawable);

    std::vector<ColoredRect> colorRectangles = {
        {Rect::Make(10, 20, 20, 20), (uint32_t) Color::RED},
        {Rect::Make(60, 30, 30, 20), (uint32_t) Color::GREEN},
        {Rect::Make(40, 60, 40, 30), (uint32_t) Color::BLUE},
    };
    assertAllPixelsOfColor("Overlay with three drawables", *mViewWithOverlay,
            Color::WHITE, &colorRectangles);

    // Remove one of the drawables from the overlay
    mViewWithOverlay->getOverlay()->remove(greenDrawable);
    colorRectangles.clear();
    colorRectangles.push_back({Rect::Make(10, 20, 20, 20), (uint32_t) Color::RED});
    colorRectangles.push_back({Rect::Make(40, 60, 40, 30), (uint32_t) Color::BLUE});
    assertAllPixelsOfColor("Overlay with two drawables", *mViewWithOverlay,
            Color::WHITE, &colorRectangles);

    // Clear all drawables from the overlay and test that we're back to pure
    // white fill
    mViewWithOverlay->getOverlay()->clear();
    assertAllPixelsOfColor("Back to default fill", *mViewWithOverlay,
            Color::WHITE, nullptr);
}

TEST_F(ViewOverlayCts, testOverlayWithOverlappingDrawables) {
    // Add two overlapping color drawables to the overlay
    auto* redDrawable = new ColorDrawable(Color::RED);
    redDrawable->setBounds(10, 20, 50, 20);   // AOSP (10, 20, 60, 40)
    auto* greenDrawable = new ColorDrawable(Color::GREEN);
    greenDrawable->setBounds(30, 20, 50, 20); // AOSP (30, 20, 80, 40)

    mViewWithOverlay->getOverlay()->add(redDrawable);
    mViewWithOverlay->getOverlay()->add(greenDrawable);

    // Our overlay drawables overlap in horizontal 30-60 range. Here we test
    // that the second drawable is the one that is drawn last in that range.
    std::vector<ColoredRect> colorRectangles = {
        {Rect::Make(10, 20, 20, 20), (uint32_t) Color::RED},
        {Rect::Make(30, 20, 50, 20), (uint32_t) Color::GREEN},
    };
    assertAllPixelsOfColor("Overlay with two drawables", *mViewWithOverlay,
            Color::WHITE, &colorRectangles);

    // Remove the second from the overlay
    mViewWithOverlay->getOverlay()->remove(greenDrawable);
    colorRectangles.clear();
    colorRectangles.push_back({Rect::Make(10, 20, 50, 20), (uint32_t) Color::RED});
    assertAllPixelsOfColor("Overlay with one drawable", *mViewWithOverlay,
            Color::WHITE, &colorRectangles);

    // Clear all drawables from the overlay and test that we're back to pure
    // white fill
    mViewWithOverlay->getOverlay()->clear();
    assertAllPixelsOfColor("Back to default fill", *mViewWithOverlay,
            Color::WHITE, nullptr);
}

TEST_F(ViewOverlayCts, testOverlayDynamicChangesToDrawable) {
    // Add one colored drawable to the overlay
    auto* drawable = new ColorDrawable(Color::RED);
    drawable->setBounds(20, 30, 20, 20);      // AOSP (20, 30, 40, 50)
    mViewWithOverlay->getOverlay()->add(drawable);

    std::vector<ColoredRect> colorRectangles = {
        {Rect::Make(20, 30, 20, 20), (uint32_t) Color::RED},
    };
    assertAllPixelsOfColor("Overlay with one red drawable", *mViewWithOverlay,
            Color::WHITE, &colorRectangles);

    // Update the bounds of our red drawable: the next redraw must catch the
    // new state of the original drawable.
    drawable->setBounds(50, 10, 30, 80);      // AOSP (50, 10, 80, 90)
    colorRectangles.clear();
    colorRectangles.push_back({Rect::Make(50, 10, 30, 80), (uint32_t) Color::RED});
    assertAllPixelsOfColor("Red drawable moved", *mViewWithOverlay,
            Color::WHITE, &colorRectangles);

    // Update the color of our drawable. Same testing as before.
    drawable->setColor(Color::GREEN);
    colorRectangles.clear();
    colorRectangles.push_back({Rect::Make(50, 10, 30, 80), (uint32_t) Color::GREEN});
    assertAllPixelsOfColor("Drawable is green now", *mViewWithOverlay,
            Color::WHITE, &colorRectangles);
}

TEST_F(ViewOverlayCts, testOverlayDynamicChangesToOverlappingDrawables) {
    // Add two overlapping color drawables to the overlay
    auto* redDrawable = new ColorDrawable(Color::RED);
    redDrawable->setBounds(10, 20, 50, 20);   // AOSP (10, 20, 60, 40)
    auto* greenDrawable = new ColorDrawable(Color::GREEN);
    greenDrawable->setBounds(30, 20, 50, 20); // AOSP (30, 20, 80, 40)

    mViewWithOverlay->getOverlay()->add(redDrawable);
    mViewWithOverlay->getOverlay()->add(greenDrawable);

    // Same overlap contract as testOverlayWithOverlappingDrawables
    std::vector<ColoredRect> colorRectangles = {
        {Rect::Make(10, 20, 20, 20), (uint32_t) Color::RED},
        {Rect::Make(30, 20, 50, 20), (uint32_t) Color::GREEN},
    };
    assertAllPixelsOfColor("Overlay with two drawables", *mViewWithOverlay,
            Color::WHITE, &colorRectangles);

    // Now change the color of the first drawable and verify that it didn't
    // "bump" it up in the drawing order.
    redDrawable->setColor(Color::BLUE);
    colorRectangles.clear();
    colorRectangles.push_back({Rect::Make(10, 20, 20, 20), (uint32_t) Color::BLUE});
    colorRectangles.push_back({Rect::Make(30, 20, 50, 20), (uint32_t) Color::GREEN});
    assertAllPixelsOfColor("Overlay with two drawables", *mViewWithOverlay,
            Color::WHITE, &colorRectangles);
}

}  // namespace
