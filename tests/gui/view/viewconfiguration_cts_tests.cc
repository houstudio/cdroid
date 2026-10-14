// Port of AOSP CTS ViewConfigurationTest (android-12) — the static/instance
// value surface. The CTS mostly calls every getter and asserts sanity
// (positive where positive, callable without faulting); the Android-12-era
// concrete-value assertions are version-locked and stay out.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <view/viewconfiguration.h>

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
}
