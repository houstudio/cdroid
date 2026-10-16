// Port of AOSP CTS DigitalClockTest
// (cts/tests/tests/widget/src/android/widget/cts/DigitalClockTest.java).
//
// DigitalClock: all 4 cases skipped — android.widget.DigitalClock is not
// ported at all (deprecated upstream since API 17; the port carries TextClock
// only). testConstructor / testConstructorWithNullContext /
// testOnDetachedFromWindow / testOnAttachedToWindow have no class to build.
//
// The AnalogClockTest half of this file (the batch-2 quick port, 50e0c2c4f)
// was RETIRED in favor of the dedicated full-ledger port in
// analogclock_cts_tests.cc (android-16 mapping, XML fixture, disabled-with-
// evidence tint arms) — the two suites carried identical gtest names
// (AnalogClockCts.*) and would have double-run and double-counted.
