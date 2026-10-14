// Port of AOSP CTS GestureDetectorTest + ScaleGestureDetectorTest
// (android-12 tree) — constructor surface, longpress toggle, context-click
// routing, stylus-scale toggle, and the quick-scale slop-reentry contract.
//
// Deltas pinned to android-36 (verified against SDK 36 sources):
//  - ACTION_BUTTON_PRESS context click fires for BUTTON_STYLUS_PRIMARY *and*
//    BUTTON_SECONDARY (android-12 CTS asserted STYLUS_PRIMARY only).
//  - GestureDetector(listener) / GestureDetector(listener, handler) — the
//    deprecated listener-first ctors — are not ported (framework gap, only
//    the context-based pair exists).
//  - testConstructorNullListener (NPE) is not expressible with C++ references.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <view/gesturedetector.h>
#include <view/scalegesturedetector.h>
#include <view/viewconfiguration.h>
#include <guienvironment.h>

using namespace cdroid;

namespace {

constexpr float X_3F = 3.0f;
constexpr float Y_4F = 4.0f;

class GestureCts : public testing::Test {
protected:
    void TearDown() override { pumpFor(50); }
};

MotionEvent* buttonPressEvent(int button) {
    MotionEvent* e = MotionEvent::obtain(0, 0, MotionEvent::ACTION_BUTTON_PRESS,
                                         X_3F, Y_4F, 0);
    e->setActionButton(button);
    return e;
}

MotionEvent* buttonReleaseEvent(int button) {
    MotionEvent* e = MotionEvent::obtain(0, 0, MotionEvent::ACTION_BUTTON_RELEASE,
                                         X_3F, Y_4F, 0);
    e->setActionButton(button);
    return e;
}

// --- GestureDetector ---------------------------------------------------------

TEST_F(GestureCts, GestureDetector_Constructor) {
    // The ported pair (context-based); AOSP also has the deprecated
    // (listener) / (listener, handler) forms — see file header.
    GestureDetector::OnGestureListener listener;
    GestureDetector a(&App::getInstance(), listener);
    Handler h;
    GestureDetector b(&App::getInstance(), listener, &h);
}

TEST_F(GestureCts, GestureDetector_LongpressEnabled) {
    GestureDetector::OnGestureListener listener;
    listener.onDown = [](MotionEvent&) { return true; };
    GestureDetector gd(&App::getInstance(), listener);

    gd.setIsLongpressEnabled(true);
    ASSERT_TRUE(gd.isLongpressEnabled());
    gd.setIsLongpressEnabled(false);
    ASSERT_FALSE(gd.isLongpressEnabled());
}

TEST_F(GestureCts, GestureDetector_ContextClickRouting) {
    GestureDetector::OnGestureListener listener;
    GestureDetector gd(&App::getInstance(), listener);

    int clicks = 0;
    GestureDetector::OnContextClickListener clickListener;
    clickListener = [&clicks](MotionEvent&) { clicks++; return true; };

    // No listener set: a stylus-primary press must not reach anyone.
    MotionEvent* primary = buttonPressEvent(MotionEvent::BUTTON_STYLUS_PRIMARY);
    gd.onGenericMotionEvent(*primary);
    primary->recycle();
    ASSERT_EQ(0, clicks);

    // Listener set: the same press fires onContextClick once (consumed).
    gd.setContextClickListener(clickListener);
    primary = buttonPressEvent(MotionEvent::BUTTON_STYLUS_PRIMARY);
    ASSERT_TRUE(gd.onGenericMotionEvent(*primary));
    primary->recycle();
    ASSERT_EQ(1, clicks);

    // android-36: BUTTON_SECONDARY also routes to the context click
    // (android-12 CTS asserted it did not). Release the first press first —
    // a second press while mInContextClick is latched is swallowed (AOSP too).
    MotionEvent* release = buttonReleaseEvent(MotionEvent::BUTTON_STYLUS_PRIMARY);
    gd.onGenericMotionEvent(*release);
    release->recycle();
    MotionEvent* secondary = buttonPressEvent(MotionEvent::BUTTON_SECONDARY);
    gd.onGenericMotionEvent(*secondary);
    secondary->recycle();
    ASSERT_EQ(2, clicks);
}

// --- ScaleGestureDetector ----------------------------------------------------

TEST_F(GestureCts, ScaleGestureDetector_Constructor) {
    ScaleGestureDetector::OnScaleGestureListener listener;
    ScaleGestureDetector a(&App::getInstance(), listener);
}

TEST_F(GestureCts, ScaleGestureDetector_StylusScaleEnabled) {
    ScaleGestureDetector::OnScaleGestureListener listener;
    ScaleGestureDetector sgd(&App::getInstance(), listener);

    // Enabled by default (post-LOLLIPOP_MR1).
    ASSERT_TRUE(sgd.isStylusScaleEnabled());
    sgd.setStylusScaleEnabled(true);
    ASSERT_TRUE(sgd.isStylusScaleEnabled());
    sgd.setStylusScaleEnabled(false);
    ASSERT_FALSE(sgd.isStylusScaleEnabled());
}

// AOSP testGetScaleFactor_whenGestureCrossesBackInsideSlopRadius_returns1:
// double-tap + drag out of the slop radius, then back inside — once back
// inside, every subsequent onScale reports a factor of exactly 1.
TEST_F(GestureCts, ScaleGestureDetector_ScaleFactorCrossesBackInsideSlop) {
    bool crossedBack = false;
    ScaleGestureDetector::OnScaleGestureListener listener;
    listener.onScaleBegin = [](ScaleGestureDetector&) { return true; };
    listener.onScale = [&crossedBack](ScaleGestureDetector& detector) {
        if (crossedBack) {
            EXPECT_NEAR(1.f, detector.getScaleFactor(), 0.0001f);
        }
        return true;
    };
    ScaleGestureDetector sgd(&App::getInstance(), listener);

    const int spanSlop =
            ViewConfiguration::get(&App::getInstance()).getScaledTouchSlop() * 2;
    const float xValue = 500.f;
    const float startY = 500.f;
    const float slopRadius = spanSlop / 2.f;

    long t = 0;
    auto performTouch = [&](int action, float x, float y) {
        MotionEvent* e = MotionEvent::obtain(0, t, action, x, y, 0);
        sgd.onTouchEvent(*e);
        e->recycle();
        t += 50;
    };

    // Double tap and drag outside the slop zone...
    performTouch(MotionEvent::ACTION_DOWN, xValue, startY);
    performTouch(MotionEvent::ACTION_UP, xValue, startY);
    performTouch(MotionEvent::ACTION_DOWN, xValue, startY);
    performTouch(MotionEvent::ACTION_MOVE, xValue, startY + slopRadius + 1);
    // ...then two subsequent events crossing back inside.
    performTouch(MotionEvent::ACTION_MOVE, xValue, startY + slopRadius - 1);
    crossedBack = true;
    performTouch(MotionEvent::ACTION_MOVE, xValue, startY + slopRadius - 2);
}

}  // namespace
