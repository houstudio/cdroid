// Port of AOSP CTS DigitalClockTest
// (cts/tests/tests/widget/src/android/widget/cts/DigitalClockTest.java).
//
// DigitalClock: all 4 cases skipped — android.widget.DigitalClock is not
// ported at all (deprecated upstream since API 17; the port carries TextClock
// only). testConstructor / testConstructorWithNullContext /
// testOnDetachedFromWindow / testOnAttachedToWindow have no class to build.
//
// 2026-10-21: the four methods are landed below as DISABLED_ evidence cases
// (full-census convention — every AOSP method a real gtest case). Evidence:
// src/gui/widget has analogclock.h / textclock.h / timepickerclockdelegate.h
// and no digitalclock.h; no DigitalClock registration exists anywhere under
// src/gui (LayoutInflater's factory registry included). The AOSP bodies
// construct the class (or a MockDigitalClock subclass overriding
// onAttachedToWindow/onDetachedFromWindow — DigitalClockTest.java:122-136),
// so nothing beyond a parked skip can compile until a port lands. TextClock
// is NOT a substitute: the AOSP case tests DigitalClock's own
// attach/detach time-tick (de)registration surface.
//
// The AnalogClockTest half of this file (the batch-2 quick port, 50e0c2c4f)
// was RETIRED in favor of the dedicated full-ledger port in
// analogclock_cts_tests.cc (android-16 mapping, XML fixture, disabled-with-
// evidence tint arms) — the two suites carried identical gtest names
// (AnalogClockCts.*) and would have double-run and double-counted.
#include <gtest/gtest.h>

namespace {

class DigitalClockCts : public testing::Test {};

// CTS testConstructor (DigitalClockTest.java:73-84): the three ctor arms
// (code / null AttributeSet / a digitalclock_layout AttributeSet). No
// DigitalClock class exists in the port to construct.
TEST_F(DigitalClockCts, DISABLED_Constructor) {
    GTEST_SKIP() << "framework gap: android.widget.DigitalClock is not"
                    " ported (src/gui/widget carries TextClock only)";
}

// CTS testConstructorWithNullContext (DigitalClockTest.java:86-91, AOSP
// expects NullPointerException): no class, and the port's shared ctor chains
// dereference a null context unguarded anyway (the pointer-UB ledger).
TEST_F(DigitalClockCts, DISABLED_ConstructorWithNullContext) {
    GTEST_SKIP() << "framework gap: android.widget.DigitalClock is not"
                    " ported (src/gui/widget carries TextClock only)";
}

// CTS testOnDetachedFromWindow (DigitalClockTest.java:92-105): a
// MockDigitalClock records onAttachedToWindow on add and (per the case name)
// the detach half on remove. The Mock subclass surface does not exist.
TEST_F(DigitalClockCts, DISABLED_OnDetachedFromWindow) {
    GTEST_SKIP() << "framework gap: android.widget.DigitalClock is not"
                    " ported (src/gui/widget carries TextClock only)";
}

// CTS testOnAttachedToWindow (DigitalClockTest.java:107-121): the attach
// twin — MockDigitalClock reports hasCalledOnDetachedToWindow after
// removeView. The Mock subclass surface does not exist.
TEST_F(DigitalClockCts, DISABLED_OnAttachedToWindow) {
    GTEST_SKIP() << "framework gap: android.widget.DigitalClock is not"
                    " ported (src/gui/widget carries TextClock only)";
}

}  // namespace
