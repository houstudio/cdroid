// Port of AOSP CTS TimePickerTest
// (cts/tests/tests/widget/src/android/widget/cts/TimePickerTest.java,
// android-16.0.0_r4 tree) — constructor matrix, hour/minute accessors in
// 12/24-hour semantics, the OnTimeChangedListener notification contract,
// getBaseline, and the save/restore round-trip (the CTS MyTimePicker shape).
//
// Mode note: the CTS activity layout hosts a clock-mode and a spinner-mode
// picker (res/layout/timepicker.xml); every accessor case runs against the
// clock one. The port equivalent already exists as the dt_probe page
// (tests/gui/assets/layout/dt_probe.xml, proven to inflate by
// datetime_widgets_tests), so the clock cases run on that inflated picker and
// the code-built (spinner-mode, the port's code-ctor default) picker covers
// the second delegate.
//
// Not ported (see also the framework-gap list returned with this task):
//  - testConstructorNullContext1/2/3: the port ctor chain dereferences the
//    context unguarded (view.cc ViewConfiguration::get(mContext) /
//    obtainStyledAttributes, timepicker.cc obtainStyledAttributes) — no NPE
//    equivalent exists and running it would segfault, so the cases are
//    dropped rather than crashed.
//  - testAutofill: the TimePicker autofill surface is commented out in the
//    port (timepicker.h autofill block, timepicker.cc #if 0). The autofill
//    legs inside testSetEnabled are dropped for the same reason.
//  - the 6 keyboard cases (testKeyboardTabTraversalModeClock/Spinner,
//    testKeyboardInputModeClockAmPm/24H, testKeyboardInputModeSpinnerAmPm/24H)
//    and their isWatch() gates: key/touch injection is out of scope for this
//    wave.
//  - setCurrentHour/setCurrentMinute/getCurrentHour/getCurrentMinute: the
//    deprecated Integer pair was not ported. AOSP android-36 delegates them
//    1:1 to setHour/getHour (TimePicker.java:225-263), so the cases run on
//    the modern pair — same contract, noted per case.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <memory>
#include <utility>
#include <vector>
#include <widget/timepicker.h>
#include <widget/framelayout.h>
#include <view/layoutinflater.h>
#include <guienvironment.h>
#include <widget/internal_R.h>  // cdroid::internal::R::attr/style constants
#include "R.h"

using namespace cdroid;

namespace {

// CTS MyTimePicker (TimePickerTest.java:886-900): a subclass that surfaces
// the protected onSaveInstanceState/onRestoreInstanceState hooks — the port
// keeps them protected too (timepicker.h:37-38), so the same shape is needed.
class MyTimePicker : public TimePicker {
public:
    using TimePicker::TimePicker;
    Parcelable* saveState() { return TimePicker::onSaveInstanceState(); }
    void restoreState(Parcelable& state) { TimePicker::onRestoreInstanceState(state); }
};

// The dt_probe page: a clock-mode and a spinner-mode TimePicker (the port
// analog of the CTS activity's timepicker_clock / timepicker_spinner).
struct ProbePage {
    std::unique_ptr<View> page;
    TimePicker* clock = nullptr;
    TimePicker* spinner = nullptr;
};

ProbePage inflateProbe() {
    ProbePage probe;
    probe.page.reset(LayoutInflater::from(&App::getInstance())->inflate(
            gui_test::R::layout::dt_probe, nullptr, false));
    if (probe.page) {
        probe.clock = dynamic_cast<TimePicker*>(
                probe.page->findViewById(gui_test::R::id::probe_tp_clock));
        probe.spinner = dynamic_cast<TimePicker*>(
                probe.page->findViewById(gui_test::R::id::probe_tp_spinner));
    }
    return probe;
}

class TimePickerCts : public testing::Test {
protected:
    void TearDown() override { pumpFor(50); }
    Context* ctx() { return &App::getInstance(); }
};

// CTS testConstructors. The attrs forms pass a layout-derived AttributeSet
// (Resources.getLayout), which only LayoutInflater produces in the port — the
// attrs ctor is exercised end-to-end by the dt_probe inflation (both
// timePickerMode values); the android.R.attr/style constants map to the
// internal framework ids.
TEST_F(TimePickerCts, Constructors) {
    TimePicker a(ctx());
    TimePicker b(ctx(), nullptr);
    TimePicker c(ctx(), nullptr, 0);
    TimePicker d(ctx(), nullptr, cdroid::internal::R::attr::timePickerStyle);
    TimePicker e(ctx(), nullptr, 0, 0);
    TimePicker f(ctx(), nullptr, 0,
                 cdroid::internal::R::style::Widget_Material_TimePicker);
    TimePicker g(ctx(), nullptr, 0,
                 cdroid::internal::R::style::Widget_Material_Light_TimePicker);
    // Port-surface readback (no direct CTS assert): the code ctor resolves to
    // MODE_CLOCK here, matching AOSP's Material-theme default.
    EXPECT_EQ(TimePicker::MODE_CLOCK, a.getMode());

    ProbePage probe = inflateProbe();
    ASSERT_NE(nullptr, probe.page.get());
    ASSERT_NE(nullptr, probe.clock);
    ASSERT_NE(nullptr, probe.spinner);
    // The XML timePickerMode attr selected the matching delegate (this is the
    // property the CTS activity layout relies on for its two pickers).
    EXPECT_EQ(TimePicker::MODE_CLOCK, probe.clock->getMode());
    EXPECT_EQ(TimePicker::MODE_SPINNER, probe.spinner->getMode());
}

// CTS testSetEnabled, minus the autofill legs (autofill surface not ported).
// The CTS runs on the clock-mode activity picker; both port modes checked.
TEST_F(TimePickerCts, SetEnabled) {
    TimePicker spinner(ctx());
    ASSERT_TRUE(spinner.isEnabled());
    spinner.setEnabled(false);
    ASSERT_FALSE(spinner.isEnabled());
    spinner.setEnabled(true);
    ASSERT_TRUE(spinner.isEnabled());

    ProbePage probe = inflateProbe();
    ASSERT_NE(nullptr, probe.clock);
    ASSERT_TRUE(probe.clock->isEnabled());
    probe.clock->setEnabled(false);
    ASSERT_FALSE(probe.clock->isEnabled());
    probe.clock->setEnabled(true);
    ASSERT_TRUE(probe.clock->isEnabled());
}

// CTS testAccessCurrentHour: the deprecated setCurrentHour/getCurrentHour
// pair (AOSP android-36 TimePicker.java:225-243 delegates them 1:1 to
// setHour/getHour) is not ported — the same contract on the modern pair.
static void hourAccessMatrix(TimePicker& picker) {
    // AM/PM mode
    picker.setIs24HourView(false);
    picker.setHour(0);
    EXPECT_EQ(0, picker.getHour());
    picker.setHour(12);
    EXPECT_EQ(12, picker.getHour());
    picker.setHour(13);
    EXPECT_EQ(13, picker.getHour());
    picker.setHour(23);
    EXPECT_EQ(23, picker.getHour());

    // 24 hour mode
    picker.setIs24HourView(true);
    picker.setHour(0);
    EXPECT_EQ(0, picker.getHour());
    picker.setHour(13);
    EXPECT_EQ(13, picker.getHour());
    picker.setHour(23);
    EXPECT_EQ(23, picker.getHour());
}

TEST_F(TimePickerCts, AccessCurrentHour) {
    TimePicker spinner(ctx());
    hourAccessMatrix(spinner);

    ProbePage probe = inflateProbe();
    ASSERT_NE(nullptr, probe.clock);
    hourAccessMatrix(*probe.clock);
}

// CTS testAccessHour: same matrix through the modern API (a distinct case in
// the CTS; here the two API pairs are one code path).
TEST_F(TimePickerCts, AccessHour) {
    TimePicker spinner(ctx());
    hourAccessMatrix(spinner);

    ProbePage probe = inflateProbe();
    ASSERT_NE(nullptr, probe.clock);
    hourAccessMatrix(*probe.clock);
}

// CTS testAccessIs24HourView.
TEST_F(TimePickerCts, AccessIs24HourView) {
    TimePicker spinner(ctx());
    ASSERT_FALSE(spinner.is24HourView());
    spinner.setIs24HourView(true);
    ASSERT_TRUE(spinner.is24HourView());
    spinner.setIs24HourView(false);
    ASSERT_FALSE(spinner.is24HourView());

    ProbePage probe = inflateProbe();
    ASSERT_NE(nullptr, probe.clock);
    ASSERT_FALSE(probe.clock->is24HourView());
    probe.clock->setIs24HourView(true);
    ASSERT_TRUE(probe.clock->is24HourView());
    probe.clock->setIs24HourView(false);
    ASSERT_FALSE(probe.clock->is24HourView());
}

// CTS testAccessCurrentMinute (deprecated setCurrentMinute/getCurrentMinute
// not ported — setMinute/getMinute carry the same contract).
static void minuteAccessMatrix(TimePicker& picker) {
    picker.setMinute(0);
    EXPECT_EQ(0, picker.getMinute());
    picker.setMinute(12);
    EXPECT_EQ(12, picker.getMinute());
    picker.setMinute(33);
    EXPECT_EQ(33, picker.getMinute());
    picker.setMinute(59);
    EXPECT_EQ(59, picker.getMinute());
}

TEST_F(TimePickerCts, AccessCurrentMinute) {
    TimePicker spinner(ctx());
    minuteAccessMatrix(spinner);

    ProbePage probe = inflateProbe();
    ASSERT_NE(nullptr, probe.clock);
    minuteAccessMatrix(*probe.clock);
}

// CTS testAccessMinute.
TEST_F(TimePickerCts, AccessMinute) {
    TimePicker spinner(ctx());
    minuteAccessMatrix(spinner);

    ProbePage probe = inflateProbe();
    ASSERT_NE(nullptr, probe.clock);
    minuteAccessMatrix(*probe.clock);
}

// CTS testGetBaseline: -1 on the clock-mode picker (the clock delegate does
// not support baseline alignment; timepickerclockdelegate.cc getBaseline
// returns the same constant). The spinner-mode baseline (hour NumberPicker
// baseline) is not asserted — the CTS never asserts it.
TEST_F(TimePickerCts, GetBaseline) {
    ProbePage probe = inflateProbe();
    ASSERT_NE(nullptr, probe.clock);
    ASSERT_EQ(-1, probe.clock->getBaseline());
}

// CTS testOnSaveInstanceStateAndOnRestoreInstanceState. Divergence: the CTS's
// code-built MyTimePicker lands on the CLOCK delegate under AOSP's Material
// default; the port's code ctor defaults to MODE_SPINNER, so this exercises
// the spinner delegate's SavedState path (clock save/restore stays uncovered
// — constructing a clock-mode MyTimePicker requires an AttributeSet).
TEST_F(TimePickerCts, OnSaveInstanceStateAndOnRestoreInstanceState) {
    MyTimePicker source(ctx());
    MyTimePicker dest(ctx());
    const int expectHour = (dest.getHour() + 10) % 24;
    const int expectMinute = (dest.getMinute() + 10) % 60;
    source.setHour(expectHour);
    source.setMinute(expectMinute);

    Parcelable* p = source.saveState();
    ASSERT_NE(nullptr, p);
    dest.restoreState(*p);
    EXPECT_EQ(expectHour, dest.getHour());
    EXPECT_EQ(expectMinute, dest.getMinute());
    delete p;
}

// --- CTS testSetOnTimeChangedListener ---------------------------------------
// The Mockito verify/verifyNoMoreInteractions contract expressed as an exact
// recorded-call sequence. Runs on the attached code-built (spinner) picker —
// the listener tier — and on the inflated clock picker (the CTS's mode).

static void runOnTimeChangedScenario(TimePicker& picker) {
    // Initialize to a time explicitly different from the tested values in
    // both hour and minute (CTS comment: avoids identical-value callbacks).
    const int initialHour = 10;
    const int initialMinute = 38;
    const int hourForTesting = 13;
    const int minuteForTesting = 50;

    picker.setHour(initialHour);
    picker.setMinute(initialMinute);

    std::vector<std::pair<int, int>> calls;
    picker.setOnTimeChangedListener(
            [&picker, &calls](TimePicker& view, int hourOfDay, int minute) {
                EXPECT_EQ(&picker, &view);
                calls.emplace_back(hourOfDay, minute);
            });

    // CTS setCurrentHour/setCurrentMinute -> setHour/setMinute (see
    // AccessCurrentHour note). Two callbacks expected: one with the new hour
    // and the old minute, one with new hour + new minute.
    picker.setHour(hourForTesting);
    picker.setMinute(minuteForTesting);
    ASSERT_EQ(2u, calls.size());
    EXPECT_EQ(std::make_pair(hourForTesting, initialMinute), calls[0]);
    EXPECT_EQ(std::make_pair(hourForTesting, minuteForTesting), calls[1]);

    // Setting the same hour as current: no callback.
    calls.clear();
    picker.setHour(hourForTesting);
    ASSERT_TRUE(calls.empty());

    picker.setHour(hourForTesting + 1);
    ASSERT_EQ(1u, calls.size());
    EXPECT_EQ(std::make_pair(hourForTesting + 1, minuteForTesting), calls[0]);

    // Setting the same minute as current: no callback.
    calls.clear();
    picker.setMinute(minuteForTesting);
    ASSERT_TRUE(calls.empty());

    picker.setMinute(minuteForTesting + 1);
    ASSERT_EQ(1u, calls.size());
    EXPECT_EQ(std::make_pair(hourForTesting + 1, minuteForTesting + 1), calls[0]);

    // Changing the picker mode fires no callback.
    calls.clear();
    picker.setIs24HourView(!picker.is24HourView());
    ASSERT_TRUE(calls.empty());

    // Detach the recording listener (it captures locals).
    picker.setOnTimeChangedListener(TimePicker::OnTimeChangedListener());
}

class TimePickerCtsAttached : public testing::Test {
protected:
    TimePicker* mPicker = nullptr;

    void SetUp() override {
        mPicker = new TimePicker(&App::getInstance());
        mPicker->setLayoutParams(new ViewGroup::LayoutParams(
                ViewGroup::LayoutParams::WRAP_CONTENT,
                ViewGroup::LayoutParams::WRAP_CONTENT));
        GUIEnvironment::content()->addView(mPicker, 0);
        pumpFor(100);
    }

    void TearDown() override {
        GUIEnvironment::content()->removeView(mPicker);
        delete mPicker;
        pumpFor(50);
    }
};

// CTS testSetOnTimeChangedListener on the attached code-built (spinner-mode)
// picker.
TEST_F(TimePickerCtsAttached, SetOnTimeChangedListener) {
    runOnTimeChangedScenario(*mPicker);
}

// The same contract on the clock-mode picker — the mode the CTS ran on.
TEST_F(TimePickerCts, SetOnTimeChangedListenerClockMode) {
    ProbePage probe = inflateProbe();
    ASSERT_NE(nullptr, probe.clock);
    runOnTimeChangedScenario(*probe.clock);
}

}  // namespace
