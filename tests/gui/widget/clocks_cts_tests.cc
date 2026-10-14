// Port of AOSP CTS AnalogClockTest + DigitalClockTest
// (cts/tests/tests/widget/src/android/widget/cts/{AnalogClockTest,
// DigitalClockTest}.java).
//
// AnalogClock cases (21): ctor matrix, dial/hour/minute/second hand setters
// (incl. the null-argument shapes), timeZone pinning, and the four tint-list
// accessors. The mClockWithAttrs (XML-inflated, attribute-carrying) halves of
// the CTS cases are skipped — there is no analogclock layout in the gui_test
// assets — so each case drives a code-built clock only.
//
// Not ported (named stubs, framework gaps recorded):
//  - testConstructorWithNullContext1/2/3 — the port ctor chain dereferences
//    the Context*; pointer UB, not an NPE.
//  - testSetDialTintBlendMode / testSetHourHandTintBlendMode /
//    testSetMinuteHandTintBlendMode / testSetSecondHandTintBlendMode — the
//    port has the four *TintList accessors but no BlendMode seam (no
//    set/getDialTintBlendMode public API on the port's AnalogClock).
//
// DigitalClock: all 4 cases skipped — android.widget.DigitalClock is not
// ported at all (deprecated upstream since API 17; the port carries TextClock
// only). testConstructor / testConstructorWithNullContext /
// testOnDetachedFromWindow / testOnAttachedToWindow have no class to build.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <widget/analogclock.h>
#include <drawable/colorstatelist.h>
#include <guienvironment.h>
#include "R.h"

using namespace cdroid;

namespace {

class AnalogClockCts : public testing::Test {
protected:
    void SetUp() override {}
    void TearDown() override { pumpFor(50); }
};

TEST_F(AnalogClockCts, Constructor) {
    // CTS also builds the (context, mAttrSet) form from a layout parser; the
    // port's AttributeSet ctor is the nullptr form until a layout fixture
    // exists (the 2-arg ctor below covers it).
    AnalogClock a(&App::getInstance());
    AnalogClock b(&App::getInstance(), nullptr);
    AnalogClock c(&App::getInstance(), nullptr, 0);
}

TEST_F(AnalogClockCts, SetDial) {
    // CTS: Icon.createWithResource(R.drawable.magenta_fill) -> the port's
    // Icon seam is a loaded Drawable* (typedef). setDial takes ownership.
    AnalogClock clock(&App::getInstance());
    clock.setDial(App::getInstance().getDrawable(
            gui_test::R::drawable::cts_vector_size_1));
}

// CTS expects an NPE; the port's setDial is null-guarded (delete-and-clear).
// adapted: the null dial is accepted without throwing — divergence noted.
TEST_F(AnalogClockCts, SetDialWithNull) {
    AnalogClock clock(&App::getInstance());
    clock.setDial(nullptr);
}

TEST_F(AnalogClockCts, SetHourHand) {
    AnalogClock clock(&App::getInstance());
    clock.setHourHand(App::getInstance().getDrawable(
            gui_test::R::drawable::cts_vector_size_1));
}

// CTS expects an NPE; the port's setHourHand assigns the null without
// dereferencing it. adapted: accepted, no throw — divergence noted.
TEST_F(AnalogClockCts, SetHourHandWithNull) {
    AnalogClock clock(&App::getInstance());
    clock.setHourHand(nullptr);
}

TEST_F(AnalogClockCts, SetMinuteHand) {
    AnalogClock clock(&App::getInstance());
    clock.setMinuteHand(App::getInstance().getDrawable(
            gui_test::R::drawable::cts_vector_size_1));
}

// CTS expects an NPE; the port's setMinuteHand deletes the old hand and
// stores null. adapted: accepted, no throw — divergence noted.
TEST_F(AnalogClockCts, SetMinuteHandWithNull) {
    AnalogClock clock(&App::getInstance());
    clock.setMinuteHand(nullptr);
}

TEST_F(AnalogClockCts, SetSecondHand) {
    AnalogClock clock(&App::getInstance());
    clock.setSecondHand(App::getInstance().getDrawable(
            gui_test::R::drawable::cts_vector_size_1));
}

TEST_F(AnalogClockCts, SetSecondHandWithNull) {
    // The CTS does NOT expect an NPE here (second hand may be null), and the
    // port accepts null the same way.
    AnalogClock clock(&App::getInstance());
    clock.setSecondHand(nullptr);
    clock.setSecondHand(nullptr);
}

TEST_F(AnalogClockCts, TimeZone) {
    // The port spells AOSP's null zone as the empty string.
    AnalogClock clock(&App::getInstance());
    ASSERT_TRUE(clock.getTimeZone().empty());

    clock.setTimeZone("America/New_York");
    ASSERT_EQ("America/New_York", clock.getTimeZone());

    clock.setTimeZone("America/Los_Angeles");
    ASSERT_EQ("America/Los_Angeles", clock.getTimeZone());

    clock.setTimeZone("Some/Invalid_time_zone");
    ASSERT_TRUE(clock.getTimeZone().empty());

    clock.setTimeZone("America/New_York");
    ASSERT_EQ("America/New_York", clock.getTimeZone());

    clock.setTimeZone(std::string());
    ASSERT_TRUE(clock.getTimeZone().empty());
}

TEST_F(AnalogClockCts, SetDialTintList) {
    // The mClockWithAttrs half (tint from XML) is skipped — no layout fixture.
    AnalogClock clock(&App::getInstance());
    ASSERT_EQ(nullptr, clock.getDialTintList().get());

    cdroid::RefPtr<ColorStateList> tintList = ColorStateList::valueOf(0xFFFF0000);
    clock.setDialTintList(tintList);
    ASSERT_EQ(tintList, clock.getDialTintList());

    clock.setDialTintList(nullptr);
    ASSERT_EQ(nullptr, clock.getDialTintList().get());
}

TEST_F(AnalogClockCts, SetHourHandTintList) {
    AnalogClock clock(&App::getInstance());
    ASSERT_EQ(nullptr, clock.getHourHandTintList().get());

    cdroid::RefPtr<ColorStateList> tintList = ColorStateList::valueOf(0xFF000000);
    clock.setHourHandTintList(tintList);
    ASSERT_EQ(tintList, clock.getHourHandTintList());

    clock.setHourHandTintList(nullptr);
    ASSERT_EQ(nullptr, clock.getHourHandTintList().get());
}

TEST_F(AnalogClockCts, SetMinuteHandTintList) {
    AnalogClock clock(&App::getInstance());
    ASSERT_EQ(nullptr, clock.getMinuteHandTintList().get());

    cdroid::RefPtr<ColorStateList> tintList = ColorStateList::valueOf(0xFF00FFFF);
    clock.setMinuteHandTintList(tintList);
    ASSERT_EQ(tintList, clock.getMinuteHandTintList());

    clock.setMinuteHandTintList(nullptr);
    ASSERT_EQ(nullptr, clock.getMinuteHandTintList().get());
}

TEST_F(AnalogClockCts, SetSecondHandTintList) {
    AnalogClock clock(&App::getInstance());
    ASSERT_EQ(nullptr, clock.getSecondHandTintList().get());

    cdroid::RefPtr<ColorStateList> tintList = ColorStateList::valueOf(0xFF00FF00);
    clock.setSecondHandTintList(tintList);
    ASSERT_EQ(tintList, clock.getSecondHandTintList());

    clock.setSecondHandTintList(nullptr);
    ASSERT_EQ(nullptr, clock.getSecondHandTintList().get());
}

// Not ported (framework gaps): testSetDialTintBlendMode /
// testSetHourHandTintBlendMode / testSetMinuteHandTintBlendMode /
// testSetSecondHandTintBlendMode — AnalogClock carries no
// set/get<Part>TintBlendMode API on the port (only the TintList pairs above).

// --- DigitalClockTest ---------------------------------------------------------
// Not ported: DigitalClock (deprecated since API 17) is absent from the port —
// testConstructor, testConstructorWithNullContext, testOnDetachedFromWindow,
// testOnAttachedToWindow all need the class itself.

}  // namespace
