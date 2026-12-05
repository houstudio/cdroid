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
#include <deque>
#include <view/view.h>
#include <view/viewoverlay.h>
#include <view/viewgroupoverlay.h>
#include <view/viewgroup.h>
#include <view/touchdelegate.h>
#include <view/motionevent.h>
#include <drawable/colordrawable.h>
#include <widget/linearlayout.h>
#include <widget/framelayout.h>
#include <widget/button.h>
#include <core/systemclock.h>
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

// ---------------------------------------------------------------------------
// AOSP CTS TouchDelegateTest (android-16 r4 tree):
//   tests/tests/view/src/android/view/cts/TouchDelegateTest.java
//   + TouchDelegateTestActivity (touch_delegate_test_activity_layout.xml).
// The activity is rebuilt object-level: a parent FrameLayout (R.id.layout)
// hosting a centered Button; the delegate bounds are computed exactly like
// the activity's OnGlobalLayoutListener (button hit rect with top raised by
// half the parent-to-button gap). Events are dispatched straight at the
// parent's dispatchTouchEvent — the injection the CTS does through the
// activity. The button's onTouchListener mirrors the activity's (record the
// event, decline so the button's own onTouchEvent takes the stream).
// ---------------------------------------------------------------------------
class TouchDelegateCts : public testing::Test {
protected:
    FrameLayout* mParent = nullptr;   // R.id.layout
    Button* mButton = nullptr;        // R.id.button
    int mParentClickCount = 0;
    int mButtonClickCount = 0;
    std::deque<int> mButtonActions;   // the activity's MotionEvent queue

    // Activity geometry (global-layout computed): parent 200x200, button
    // 100x40 centered -> gap 80; delegate top = buttonTop - gap/2 = 40;
    // x = parent center; touchDelegateY = buttonTop - gap/4; parentViewY = gap/4.
    int mX = 100;
    int mTouchDelegateY = 60;
    int mParentViewY = 20;

    void SetUp() override {
        mParent = new FrameLayout(&App::getInstance());
        mParent->setLayoutParams(new ViewGroup::LayoutParams(200, 200));

        mButton = new Button(&App::getInstance());
        mButton->setLayoutParams(new FrameLayout::LayoutParams(100, 40, Gravity::CENTER));
        mParent->addView(mButton);
        GUIEnvironment::content()->addView(mParent, 0);
        pumpUntilIdle(300);
        ASSERT_TRUE(mButton->isAttachedToWindow());
        ASSERT_EQ(200, mParent->getWidth());
        ASSERT_EQ(200, mParent->getHeight());
        ASSERT_EQ(80, mButton->getTop());   // centered: (200-40)/2

        // TouchDelegateTestActivity.onGlobalLayout: rect = button hit rect,
        // top -= gap/2 (halfway between button and parent top edge). The
        // activity's gap is the WINDOW-coordinate top difference, which
        // equals the button's top within the parent.
        Rect rect;
        mButton->getHitRect(&rect);
        const int gap = mButton->getTop();
        rect.top -= gap / 2;
        mParent->setTouchDelegate(new TouchDelegate(rect, mButton));

        mParent->setOnClickListener([this](View&) { mParentClickCount++; });
        mButton->setOnClickListener([this](View&) { mButtonClickCount++; });
        mButton->setOnTouchListener([this](View&, MotionEvent& event) {
            mButtonActions.push_back(event.getActionMasked());
            return false; // the activity declines through super.onTouchEvent
        });
    }

    void TearDown() override {
        GUIEnvironment::content()->removeView(mParent);
        pumpUntilIdle(100);
        delete mParent;   // cascades the button; owns the TouchDelegate
    }

    void resetCounters() {
        mParentClickCount = 0;
        mButtonClickCount = 0;
        mButtonActions.clear();
    }

    int getButtonClickCount() const { return mButtonClickCount; }
    int getParentClickCount() const { return mParentClickCount; }

    bool removeOldestButtonEvent(int* action) {
        if (mButtonActions.empty()) return false;
        *action = mButtonActions.front();
        mButtonActions.pop_front();
        return true;
    }

    void ensureOldestActionEquals(int action) {
        int oldest = 0;
        ASSERT_TRUE(removeOldestButtonEvent(&oldest));
        ASSERT_EQ(action, oldest);
    }

    void clickParent() { click(mParentViewY); }
    void clickTouchDelegateArea() { click(mTouchDelegateY); }

    void click(int y) {
        const long downTime = SystemClock::uptimeMillis();
        dispatchTouchEventToActivity(MotionEvent::ACTION_DOWN, y, downTime);
        dispatchTouchEventToActivity(MotionEvent::ACTION_UP, y, downTime);
        pumpUntilIdle(300);
    }

    void dispatchTouchEventToActivity(int action, int y, long downTime) {
        MotionEvent* event = MotionEvent::obtain(downTime, SystemClock::uptimeMillis(),
                action, (float) mX, (float) y, 0);
        event->setSource(InputDevice::SOURCE_TOUCHSCREEN);
        mParent->dispatchTouchEvent(*event);
        event->recycle();
    }

    void dispatchMultiTouchMotionEventToActivity(int action, int pointerCount, int y,
            long downTime) {
        PointerProperties properties[2];
        PointerCoords coords[2];
        for (int i = 0; i < pointerCount; i++) {
            properties[i].clear();
            properties[i].id = i;
            properties[i].toolType = MotionEvent::TOOL_TYPE_FINGER;
            coords[i].clear();
            // small offset so that pointers do not overlap
            coords[i].setAxisValue(MotionEvent::AXIS_X, mX + i * 10);
            coords[i].setAxisValue(MotionEvent::AXIS_Y, y);
        }
        MotionEvent* event = MotionEvent::obtain(downTime, SystemClock::uptimeMillis(),
                action, pointerCount, properties, coords,
                0, 0, 0.f, 0.f, 0, 0, InputDevice::SOURCE_TOUCHSCREEN, 0);
        mParent->dispatchTouchEvent(*event);
        event->recycle();
    }
};

// CTS testParentClick.
TEST_F(TouchDelegateCts, ParentClick) {
    // If only clicking parent, button should not receive click
    clickParent();
    ASSERT_EQ(0, getButtonClickCount());
    ASSERT_EQ(1, getParentClickCount());

    // When clicking TouchDelegate area, both parent and button
    // should receive DOWN and UP events. However, click will only be generated for the button
    resetCounters();
    clickTouchDelegateArea();
    ASSERT_EQ(1, getButtonClickCount());
    ASSERT_EQ(0, getParentClickCount());

    // Ensure parent can still receive clicks after TouchDelegate has been activated once
    resetCounters();
    clickParent();
    ASSERT_EQ(0, getButtonClickCount());
    ASSERT_EQ(1, getParentClickCount());
}

// CTS testCancelEvent: ensure events with ACTION_CANCEL are received by the
// TouchDelegate.
TEST_F(TouchDelegateCts, CancelEvent) {
    const long downTime = SystemClock::uptimeMillis();
    dispatchTouchEventToActivity(MotionEvent::ACTION_DOWN, mTouchDelegateY, downTime);
    dispatchTouchEventToActivity(MotionEvent::ACTION_CANCEL, mTouchDelegateY, downTime);
    pumpUntilIdle(300);

    ensureOldestActionEquals(MotionEvent::ACTION_DOWN);
    ensureOldestActionEquals(MotionEvent::ACTION_CANCEL);

    int action = 0;
    ASSERT_FALSE(removeOldestButtonEvent(&action));
    ASSERT_EQ(0, getButtonClickCount());
    ASSERT_EQ(0, getParentClickCount());
}

// CTS testTwoPointers: ensure ACTION_POINTER_DOWN and ACTION_POINTER_UP are
// forwarded to the target view by the TouchDelegate.
TEST_F(TouchDelegateCts, TwoPointers) {
    const long downTime = SystemClock::uptimeMillis();
    dispatchTouchEventToActivity(MotionEvent::ACTION_DOWN, mTouchDelegateY, downTime);
    dispatchTouchEventToActivity(MotionEvent::ACTION_MOVE, mTouchDelegateY, downTime);
    const int actionPointer1Down =
            (1 << MotionEvent::ACTION_POINTER_INDEX_SHIFT) + MotionEvent::ACTION_POINTER_DOWN;
    dispatchMultiTouchMotionEventToActivity(actionPointer1Down, 2, mTouchDelegateY, downTime);
    dispatchMultiTouchMotionEventToActivity(MotionEvent::ACTION_MOVE, 2,
            mTouchDelegateY, downTime);
    const int actionPointer1Up =
            (1 << MotionEvent::ACTION_POINTER_INDEX_SHIFT) + MotionEvent::ACTION_POINTER_UP;
    dispatchMultiTouchMotionEventToActivity(actionPointer1Up, 2, mTouchDelegateY, downTime);
    dispatchTouchEventToActivity(MotionEvent::ACTION_UP, mTouchDelegateY, downTime);
    pumpUntilIdle(300);

    ensureOldestActionEquals(MotionEvent::ACTION_DOWN);
    ensureOldestActionEquals(MotionEvent::ACTION_MOVE);
    ensureOldestActionEquals(MotionEvent::ACTION_POINTER_DOWN);
    ensureOldestActionEquals(MotionEvent::ACTION_MOVE);
    ensureOldestActionEquals(MotionEvent::ACTION_POINTER_UP);
    ensureOldestActionEquals(MotionEvent::ACTION_UP);
}

// CTS testGetTouchDelegateInfo_withNullBounds_noException.
TEST_F(TouchDelegateCts, GetTouchDelegateInfo_withNullBounds_noException) {
    GTEST_SKIP() << "android-36 surface missing: TouchDelegateInfo "
            "TouchDelegate#getTouchDelegateInfo() (not ported; the port ctor also takes a "
            "const Rect& with no null form)";
}

// CTS testOnTouchExplorationHoverEvent_withNullBounds_noException —
// hover-exploration case (skipped per suite policy).
TEST_F(TouchDelegateCts, OnTouchExplorationHoverEvent_withNullBounds_noException) {
    GTEST_SKIP() << "hover-exploration case: android-16 "
            "TouchDelegate#onTouchExplorationHoverEvent(MotionEvent) with null bounds "
            "(ctor takes const Rect&; the activity-level hover path is not exercised here)";
}

// CTS testOnTouchExplorationHoverEvent_whenA11yEbtDisabled_receiveNoEvent —
// hover-event injection through the activity (skipped per suite policy).
TEST_F(TouchDelegateCts, OnTouchExplorationHoverEvent_whenA11yEbtDisabled_receiveNoEvent) {
    GTEST_SKIP() << "hover-event injection case: needs dispatchGenericMotionEvent + "
            "AccessibilityManager.isTouchExplorationEnabled() surface";
}

}  // namespace
