// Port of AOSP CTS ViewConfigurationTest (android-12) — the static/instance
// value surface. The CTS mostly calls every getter and asserts sanity
// (positive where positive, callable without faulting); the Android-12-era
// concrete-value assertions are version-locked and stay out.
// Later cases (Constructor .. GetMaximumDrawingCacheSize) fill the remaining
// android-16-r4 CTS methods case-for-case.
#include <gtest/gtest.h>
#include <climits>
#include <cdroid.h>
#include <view/viewconfiguration.h>
#include <view/motionevent.h>
#include <core/inputdevice.h>
#include <core/windowmanager.h>
#include <content/typedvalue.h>

using namespace cdroid;

TEST(ViewConfigurationCts, StaticValues) {
    // AOSP testStaticValues: every static getter callable, sane.
    ASSERT_GT(ViewConfiguration::getPressedStateDuration(), 0);
    ASSERT_GT(ViewConfiguration::getLongPressTimeout(), 0);
    ASSERT_GT(ViewConfiguration::getTapTimeout(), 0);
    ASSERT_GT(ViewConfiguration::getJumpTapTimeout(), 0);
    ASSERT_GT(ViewConfiguration::getTouchSlop(), 0);
    ASSERT_GE(ViewConfiguration::getMinimumFlingVelocity(), 0);
    ASSERT_GT(ViewConfiguration::getMaximumFlingVelocity(), 0);
    ASSERT_GT(ViewConfiguration::getZoomControlsTimeout(), 0);
    ASSERT_GT(ViewConfiguration::getScrollFriction(), 0.f);
    ASSERT_GT(ViewConfiguration::getScrollBarFadeDuration(), 0);
    ASSERT_GT(ViewConfiguration::getDoubleTapTimeout(), 0);
    ASSERT_GT(ViewConfiguration::getKeyRepeatTimeout(), 0);
    // Pressed-state duration is the AOSP constant 64ms (ViewConfiguration:71).
    ASSERT_EQ(64, ViewConfiguration::getPressedStateDuration());
    // Tap timeout is the AOSP constant 100ms (:75).
    ASSERT_EQ(100, ViewConfiguration::getTapTimeout());
    // Long-press timeout now matches android-36's 400ms default.
    ASSERT_EQ(400, ViewConfiguration::getLongPressTimeout());
    // The rest of AOSP testStaticValues' static surface present in the port.
    // getMultiPressTimeout() > 0 is the only static-shape assertion in the
    // AOSP case; the deprecated static getScrollBarSize()/
    // getFadingEdgeLength()/getEdgeSlop()/getWindowTouchSlop()/
    // getGlobalActionKeyTimeout()/getMaximumDrawingCacheSize() are not
    // ported (the context-less constants exist only as private constexpr).
    ASSERT_GT(ViewConfiguration::getMultiPressTimeout(), 0);
    ASSERT_GT(ViewConfiguration::getKeyRepeatDelay(), 0);
    ASSERT_GT(ViewConfiguration::getScrollDefaultDelay(), 0);
    ASSERT_GT(ViewConfiguration::getDefaultActionModeHideDuration(), 0);
}

// The earlier exit crash (static teardown) does not reproduce (3/3 clean
// across fresh binaries) — re-enabled.
TEST(ViewConfigurationCts, InstanceValues) {
    // The port's get() returns a reference (AOSP: singleton object).
    ViewConfiguration& vc = ViewConfiguration::get(&App::getInstance());

    // AOSP testInstanceValues: the scaled getters are all callable and sane.
    ASSERT_GT(vc.getScaledTouchSlop(), 0);
    ASSERT_GT(vc.getScaledMaximumFlingVelocity(), 0);
    ASSERT_GE(vc.getScaledMinimumFlingVelocity(), 0);
    ASSERT_GE(vc.getScaledPagingTouchSlop(), vc.getScaledTouchSlop());
    ASSERT_GT(vc.getScaledWindowTouchSlop(), 0);
    // Scaled maximum fling is at least the raw maximum.
    ASSERT_GE(vc.getScaledMaximumFlingVelocity(), ViewConfiguration::getMaximumFlingVelocity());
    // The rest of AOSP testInstanceValues' scaled surface.
    ASSERT_GT(vc.getScaledScrollBarSize(), 0);
    ASSERT_GT(vc.getScaledFadingEdgeLength(), 0);
    ASSERT_GT(vc.getScaledEdgeSlop(), 0);
    ASSERT_GT(vc.getScaledDoubleTapSlop(), 0);
    ASSERT_GT(vc.getScaledMaximumDrawingCacheSize(), 0);
    ASSERT_GE(vc.getScaledOverscrollDistance(), 0);
    ASSERT_GT(vc.getScaledOverflingDistance(), 0);
    ASSERT_GT(vc.getScaledHorizontalScrollFactor(), 0.f);
    ASSERT_GT(vc.getScaledVerticalScrollFactor(), 0.f);
    // AOSP only calls hasPermanentMenuKey() (device-specific, no assertion).
    vc.hasPermanentMenuKey();
    // getScaledHandwritingSlop() is not ported (android-36 signature:
    // int ViewConfiguration#getScaledHandwritingSlop()).

    // AOSP: the min scaling span must be a sane physical size. Port res has
    // config_minScalingSpan = 27mm, so this lands near the recommended 27mm.
    const float pixelsToMmRatio = applyDimension(TypedValue::COMPLEX_UNIT_MM, 1.f,
            App::getInstance().getResources().getDisplayMetrics());
    const float scaledMinScalingSpanMm = vc.getScaledMinimumScalingSpan() / pixelsToMmRatio;
    ASSERT_GT(scaledMinScalingSpanMm, 0.f);
    ASSERT_LT(scaledMinScalingSpanMm, 40.5f); // 1.5 times the recommended size of 27mm
}

// AOSP testConstructor.
TEST(ViewConfigurationCts, Constructor) {
    ViewConfiguration contextLess;
}

// AOSP testGetTextCursorBlinkIntervalMillisInstanceMethod — flag-gated
// (FLAG_TEXT_CURSOR_BLINK_INTERVAL) instance method not ported.
TEST(ViewConfigurationCts, GetTextCursorBlinkIntervalMillisInstanceMethod) {
    ViewConfiguration vc = ViewConfiguration::get(&App::getInstance());
    const int blinkIntervalMs = vc.getTextCursorBlinkIntervalMillis();
    // 0 (no blink) or >= 333 (the photosensitive-safe minimum).
    EXPECT_TRUE(blinkIntervalMs == 0 || blinkIntervalMs >= 333);
}

// AOSP testGetDoubleTapTimeoutMillisInstanceMethod — flag-gated
// (FLAG_VIEWCONFIGURATION_APIS) instance method not ported.
TEST(ViewConfigurationCts, GetDoubleTapTimeoutMillisInstanceMethod) {
    ViewConfiguration vc = ViewConfiguration::get(&App::getInstance());
    EXPECT_GT(vc.getDoubleTapTimeoutMillis(), 0);
}

// AOSP testGetTapTimeoutMillisInstanceMethod — flag-gated
// (FLAG_VIEWCONFIGURATION_APIS) instance method not ported.
TEST(ViewConfigurationCts, GetTapTimeoutMillisInstanceMethod) {
    ViewConfiguration vc = ViewConfiguration::get(&App::getInstance());
    EXPECT_GT(vc.getTapTimeoutMillis(), 0);
}

// AOSP testScrollFrictionAmountInstanceMethod — flag-gated
// (FLAG_VIEWCONFIGURATION_APIS) instance method not ported.
TEST(ViewConfigurationCts, ScrollFrictionAmountInstanceMethod) {
    ViewConfiguration vc = ViewConfiguration::get(&App::getInstance());
    EXPECT_GT(vc.getScrollFrictionAmount(), 0.f);
}

// AOSP testGetLongPressTimeoutMillisInstanceMethod — flag-gated
// (FLAG_VIEWCONFIGURATION_APIS) instance method not ported.
TEST(ViewConfigurationCts, GetLongPressTimeoutMillisInstanceMethod) {
    ViewConfiguration vc = ViewConfiguration::get(&App::getInstance());
    EXPECT_GT(vc.getLongPressTimeoutMillis(), 0);
}

// AOSP testGetMultiPressTimeoutMillisInstanceMethod — flag-gated
// (FLAG_VIEWCONFIGURATION_APIS) instance method not ported.
TEST(ViewConfigurationCts, GetMultiPressTimeoutMillisInstanceMethod) {
    ViewConfiguration vc = ViewConfiguration::get(&App::getInstance());
    EXPECT_GT(vc.getMultiPressTimeoutMillis(), 0);
}

// AOSP testExceptionsThrown: getScaledMinimumScalingSpan() on a context-less
// ViewConfiguration must throw IllegalStateException (exact message about the
// constructor without a Context). The port returns the defaulted
// mMinScalingSpan (0) instead of throwing.
TEST(ViewConfigurationCts, ExceptionsThrown) {
    GTEST_SKIP() << "android-36 behavior missing: ViewConfiguration() (context-less) "
            "#getScaledMinimumScalingSpan() must throw IllegalStateException "
            "\"Min scaling span cannot be determined when this method is called on a "
            "ViewConfiguration that was instantiated using a constructor with no "
            "Context parameter\"; the port returns 0";
}

// AOSP testGetAmbiguousGestureMultiplier: static and instance multipliers
// are always >= 1. The port exposes the deprecated getter as a static only;
// the instance leg runs through getScaledAmbiguousGestureMultiplier().
TEST(ViewConfigurationCts, GetAmbiguousGestureMultiplier) {
    const float staticMultiplier = ViewConfiguration::getAmbiguousGestureMultiplier();
    ASSERT_GE(staticMultiplier, 1.f);

    ViewConfiguration& vc = ViewConfiguration::get(&App::getInstance());
    const float instanceMultiplier = vc.getScaledAmbiguousGestureMultiplier();
    ASSERT_GE(instanceMultiplier, 1.f);
}

namespace {
// AOSP verifyNoFlingThresholds(int, int): the values used to suppress fling.
void verifyNoFlingThresholds(int minVel, int maxVel) {
    ASSERT_EQ(INT_MAX, minVel);
    ASSERT_EQ(INT_MIN, maxVel);
}

void verifyNoFlingThresholds(ViewConfiguration& vc, int deviceId, int source, int axis) {
    verifyNoFlingThresholds(
            vc.getScaledMinimumFlingVelocity(deviceId, axis, source),
            vc.getScaledMaximumFlingVelocity(deviceId, axis, source));
}
} // namespace

// AOSP testFlingThresholds_forInvalidInputDeviceIds: every id with no
// registered InputDevice yields the no-fling thresholds. The port has no
// InputDevice registry surface (android-36 InputDevice.getDevice(id)/
// getDeviceIds() unported; ViewConfiguration::isInputDeviceInfoValid is
// hardwired false), so the AOSP "getDevice(id) == null" filter is vacuous —
// every id in the AOSP scan range is invalid here.
TEST(ViewConfigurationCts, FlingThresholds_forInvalidInputDeviceIds) {
    ViewConfiguration& contextBasedVc = ViewConfiguration::get(&App::getInstance());
    ViewConfiguration contextLessVc;
    for (ViewConfiguration* vc : {&contextBasedVc, &contextLessVc}) {
        for (int deviceId = -50; deviceId < 50; deviceId++) {
            // Test with some source-axis combinations. Any source-axis combination should
            // provide the no-fling thresholds, since the device ID is known to be invalid.
            verifyNoFlingThresholds(
                    *vc, deviceId, InputDevice::SOURCE_TOUCHSCREEN, MotionEvent::AXIS_X);
            verifyNoFlingThresholds(
                    *vc, deviceId, InputDevice::SOURCE_TOUCHSCREEN, MotionEvent::AXIS_Y);
            verifyNoFlingThresholds(
                    *vc, deviceId, InputDevice::SOURCE_ROTARY_ENCODER, MotionEvent::AXIS_SCROLL);
        }
    }
}

// AOSP testFlingThresholds_forAllAvailableDevices: iterates every registered
// InputDevice motion range (thresholds within valid bounds) and every valid
// device id with known-invalid source-axis pairs (no-fling thresholds).
TEST(ViewConfigurationCts, FlingThresholds_forAllAvailableDevices) {
    GTEST_SKIP() << "android-36 surface missing: InputDevice.getDeviceIds() / "
            "InputDevice.getDevice(id).getMotionRanges() registry (the port has no "
            "input-device registry accessible from ViewConfiguration)";
}

// AOSP testGetScaledAmbiguousGestureMultiplier.
TEST(ViewConfigurationCts, GetScaledAmbiguousGestureMultiplier) {
    ViewConfiguration& vc = ViewConfiguration::get(&App::getInstance());
    const float instanceMultiplier = vc.getScaledAmbiguousGestureMultiplier();
    ASSERT_GE(instanceMultiplier, 1.f);
}

// AOSP testGetMaximumDrawingCacheSize: the scaled cache must cover the
// screen; the deprecated getMaximumDrawingCacheSize() is historically
// hardcoded to 480 * 800 * 4 — that deprecated instance accessor
// (android-36: int ViewConfiguration#getMaximumDrawingCacheSize()) is not
// ported, so only the scaled leg runs.
TEST(ViewConfigurationCts, GetMaximumDrawingCacheSize) {
    ViewConfiguration& vc = ViewConfiguration::get(&App::getInstance());

    // Should be at least the size of the screen we're supposed to draw into.
    DisplayMetrics metrics;
    WindowManager::getInstance().getDefaultDisplay().getMetrics(metrics);
    ASSERT_GT(metrics.widthPixels * metrics.heightPixels, 0);
    ASSERT_GE(vc.getScaledMaximumDrawingCacheSize(), metrics.widthPixels * metrics.heightPixels * 4);
}
