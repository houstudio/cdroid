// Port of AOSP CTS DatePickerTest
// (/home/houzh/Android/Cts/tests/tests/widget/src/android/widget/cts/
// DatePickerTest.java, android-12 tree) — constructor matrix, date
// accessors + updateDate, the OnDateChangedListener init/replace contract,
// min/max date round-trip, firstDayOfWeek, spinner-mode CalendarView sync
// and parts visibility, save/restore instance state through the
// DatePickerDelegate SavedState, and calendar-grid key navigation
// (testEnterKey).
//
// The CTS activity (DatePickerCtsActivity) hosts one spinner-mode and one
// calendar-mode picker, and every @UiThreadTest case verifies BOTH; the
// headless equivalent is a fixture that attaches the same pair to the shared
// GUIEnvironment stage. Mode selection: the App default theme is
// Theme.Material, so DatePicker(ctx) resolves datePickerStyle ->
// Widget.Material.DatePicker -> datePickerMode=@integer/date_picker_mode_material
// (= 2, MODE_CALENDAR). The spinner-mode picker is built with
// Widget.Holo.DatePicker as defStyleRes (AOSP styles_holo: that style sets
// datePickerMode=spinner over the Material parent) — the code equivalent of
// the CTS layout's android:datePickerMode="spinner".
//
// FULL @Test LEDGER (13 AOSP methods -> status/mapping):
//   testConstructor .................. EXECUTABLE Constructor
//   testSetEnabled ................... EXECUTABLE SetEnabled
//        The AOSP autofill legs (getAutofillValue()==null +
//        AUTOFILL_TYPE_NONE when disabled) are adapted out with a note at
//        the call site; see testAutofill below.
//   testInit ........................ EXECUTABLE Init
//   testAccessDate .................. EXECUTABLE AccessDate
//   testSetOnDateChangedListener ..... EXECUTABLE SetOnDateChangedListener
//   testUpdateDate .................. EXECUTABLE UpdateDate
//   testMinMaxDate .................. EXECUTABLE MinMaxDate
//   testFirstDayOfWeek .............. EXECUTABLE FirstDayOfWeek
//   testCalendarViewInSpinnerMode ... EXECUTABLE CalendarViewInSpinnerMode
//   testPartsVisibilityInSpinnerMode  EXECUTABLE PartsVisibilityInSpinnerMode
//   testAccessInstanceState ......... EXECUTABLE AccessInstanceState
//   testAutofill .................... NOT PORTABLE (framework gap)
//        The port's DatePicker autofill surface (autofill /
//        getAutofillValue / getAutofillType) is commented out
//        (datepicker.h:91-94, datepicker.cc:370-386) — there is no API to
//        drive, so no DISABLED_ evidence case is possible either.
//   testEnterKey .................... EXECUTABLE EnterKey (legs 1-2)
//        TAB x3 + ENTER keeps the requested date, DPAD_UP + ENTER selects
//        the previous week, both through the Window key entry. The AOSP
//        three-TAB walk rides the explicit nextFocusForward chain laid out
//        by the framework layouts (date_picker_header_material.xml: header
//        year -> @id/prev; day_picker_content_material.xml: prev -> next ->
//        @id/month_view); the prev/next chevrons start INVISIBLE but
//        DayPickerView::updateButtonVisibility shows both for any mid-range
//        date (default 1900..2100 range), so TAB x3 lands focus on the
//        December-2015 SimpleMonthView page.
//        Leg 3 (NUMPAD_ENTER) is DISABLED_EnterKeyNumpadEnter — framework
//        gap: SimpleMonthView::onKeyDown has no KEYCODE_NUMPAD_ENTER arm
//        (simplemonthview.cc:350-351; AOSP SimpleMonthView.java:423 lists
//        NUMPAD_ENTER alongside ENTER); the divergence assertion stays
//        executable inside the case.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <widget/datepicker.h>
#include <widget/calendarview.h>
#include <widget/internal_R.h>
#include <core/calendar.h>
#include <core/inputdevice.h>
#include <core/systemclock.h>
#include <view/keyevent.h>
#include <guienvironment.h>

using namespace cdroid;

namespace {

// CTS assertValues(): year/month(0-based)/day readback.
void assertValues(DatePicker& datePicker, int year, int month, int dayOfMonth) {
    ASSERT_EQ(year, datePicker.getYear());
    ASSERT_EQ(month, datePicker.getMonth());
    ASSERT_EQ(dayOfMonth, datePicker.getDayOfMonth());
}

// ---------------------------------------------------------------------------
// Detached tier: constructor forms and instance-state save/restore (the CTS
// builds MockDatePicker off-screen, never attached to the activity).
// ---------------------------------------------------------------------------

class DatePickerCts : public testing::Test {
protected:
    void TearDown() override { pumpFor(50); }
    Context* ctx() { return &App::getInstance(); }
};

// CTS testConstructor: every available form constructs without throwing.
// The last three forms are the AOSP defStyleRes variants (defStyleAttr 0).
TEST_F(DatePickerCts, Constructor) {
    DatePicker a(ctx());
    DatePicker b(ctx(), nullptr);
    DatePicker c(ctx(), nullptr, cdroid::internal::R::attr::datePickerStyle);
    DatePicker d(ctx(), nullptr, 0,
                 cdroid::internal::R::style::Widget_DeviceDefault_DatePicker);
    DatePicker e(ctx(), nullptr, 0,
                 cdroid::internal::R::style::Widget_Material_DatePicker);
    DatePicker f(ctx(), nullptr, 0,
                 cdroid::internal::R::style::Widget_Material_Light_DatePicker);
}

// CTS MockDatePicker: records the protected onSaveInstanceState /
// onRestoreInstanceState calls; the Java subclass also re-declares
// dispatchRestoreInstanceState purely to widen its access, which the
// using-declaration below mirrors.
class MockDatePicker : public DatePicker {
public:
    using DatePicker::DatePicker;
    using DatePicker::dispatchRestoreInstanceState;

    Parcelable* onSaveInstanceState() override {
        mCalledOnSaveInstanceState = true;
        return DatePicker::onSaveInstanceState();
    }
    bool hasCalledOnSaveInstanceState() const { return mCalledOnSaveInstanceState; }

    void onRestoreInstanceState(Parcelable& state) override {
        mCalledOnRestoreInstanceState = true;
        DatePicker::onRestoreInstanceState(state);
    }
    bool hasCalledOnRestoreInstanceState() const { return mCalledOnRestoreInstanceState; }

private:
    bool mCalledOnSaveInstanceState = false;
    bool mCalledOnRestoreInstanceState = false;
};

// CTS testAccessInstanceState: saveHierarchyState -> onSaveInstanceState and
// dispatchRestoreInstanceState -> onRestoreInstanceState round-trip the
// selected date through AbstractDatePickerDelegate::SavedState.
TEST_F(DatePickerCts, AccessInstanceState) {
    MockDatePicker datePicker(ctx());
    datePicker.updateDate(2008, 9, 10);
    SparseArray<Parcelable*> container;

    // Save path.
    ASSERT_EQ(View::NO_ID, datePicker.getId());
    datePicker.setId(99);
    ASSERT_FALSE(datePicker.hasCalledOnSaveInstanceState());
    datePicker.saveHierarchyState(container);
    ASSERT_EQ(1, datePicker.getChildCount());
    ASSERT_TRUE(datePicker.hasCalledOnSaveInstanceState());

    // Restore path into a fresh picker under the same view id.
    MockDatePicker restored(ctx());
    restored.setId(99);
    ASSERT_FALSE(restored.hasCalledOnRestoreInstanceState());
    restored.dispatchRestoreInstanceState(container);
    assertValues(restored, 2008, 9, 10);
    ASSERT_TRUE(restored.hasCalledOnRestoreInstanceState());
    /* The stack SparseArray owns nothing (Java's is GC'd); free the saved
       parcels it collected - vg definite 112B (delegate SavedState). */
    for (size_t i = 0; i < container.size(); i++) delete container.valueAt(i);
}

// ---------------------------------------------------------------------------
// Attached tier: the CTS @UiThreadTest cases ran against the two
// activity-hosted pickers; this fixture attaches the same pair (spinner +
// calendar mode) to the shared stage. getSpinnersShown() (isShown) and the
// CalendarView sync genuinely need the attached tree.
// ---------------------------------------------------------------------------

class DatePickerCtsAttached : public testing::Test {
protected:
    DatePicker* mSpinner = nullptr;   // R.id.date_picker_spinner_mode
    DatePicker* mCalendar = nullptr;  // R.id.date_picker_calendar_mode

    void SetUp() override {
        // AOSP Widget.Holo.DatePicker forces datePickerMode=spinner.
        mSpinner = new DatePicker(ctx(), nullptr, 0,
                cdroid::internal::R::style::Widget_Holo_DatePicker);
        ASSERT_EQ(DatePicker::MODE_SPINNER, mSpinner->getMode());
        // Theme.Material -> Widget.Material.DatePicker -> datePickerMode 2.
        mCalendar = new DatePicker(ctx());
        ASSERT_EQ(DatePicker::MODE_CALENDAR, mCalendar->getMode());
        for (DatePicker* picker : {mSpinner, mCalendar}) {
            picker->setLayoutParams(new ViewGroup::LayoutParams(
                    ViewGroup::LayoutParams::WRAP_CONTENT,
                    ViewGroup::LayoutParams::WRAP_CONTENT));
            GUIEnvironment::content()->addView(picker, 0);
        }
        pumpFor(100);
    }

    void TearDown() override {
        // Drain posted actions BEFORE deleting the pickers: the calendar
        // delegate's YearPickerView::setYear posts a scroll that derefs its
        // adapter on the next looper pass, and the port's dtor nulls that
        // adapter (AOSP relies on GC there). Pumping first keeps the posted
        // lambda's view alive; the systemic posted-lambda-outlives-view
        // hazard is ledgered as a port seam, not fixed here.
        pumpFor(50);
        for (DatePicker* picker : {mSpinner, mCalendar}) {
            if (picker == nullptr) continue;
            if (picker->getParent() != nullptr) {
                GUIEnvironment::content()->removeView(picker);
            }
            delete picker;
        }
        pumpFor(50);
    }

    Context* ctx() { return &App::getInstance(); }

    // AOSP CtsKeyEventUtil.sendKeyDownUp: a fresh DOWN+UP KeyEvent pair
    // through the WINDOW key entry (the ViewRootImpl seam,
    // Window::processKeyEvent), where the pre-IME stage, the
    // leave-touch-mode gate and the fallback performFocusNavigation (the
    // TAB/DPAD focus walk) run before any view sees the key. metaState 0
    // (no chord accumulation), recycled after dispatch.
    void sendKey(int keyCode) {
        const nsecs_t now = SystemClock::uptimeMillis();
        KeyEvent* down = KeyEvent::obtain(now, now, KeyEvent::ACTION_DOWN,
                keyCode, 0, 0, 0, 0, 0, InputDevice::SOURCE_KEYBOARD);
        GUIEnvironment::stage()->processKeyEvent(*down);
        down->recycle();
        KeyEvent* up = KeyEvent::obtain(now, now + 10, KeyEvent::ACTION_UP,
                keyCode, 0, 0, 0, 0, 0, InputDevice::SOURCE_KEYBOARD);
        GUIEnvironment::stage()->processKeyEvent(*up);
        up->recycle();
        pumpFor(80);
    }
};

// CTS verifySetEnabled. AOSP additionally asserts getAutofillValue()==null +
// AUTOFILL_TYPE_NONE when disabled and a date autofill value when enabled —
// the port's DatePicker autofill surface is commented out (datepicker.h:91-94),
// so those legs are dropped (framework gap, see header).
void verifySetEnabled(DatePicker& datePicker) {
    ASSERT_TRUE(datePicker.isEnabled());

    datePicker.setEnabled(false);
    ASSERT_FALSE(datePicker.isEnabled());

    datePicker.setEnabled(true);
    ASSERT_TRUE(datePicker.isEnabled());
}

TEST_F(DatePickerCtsAttached, SetEnabled) {
    verifySetEnabled(*mSpinner);
    verifySetEnabled(*mCalendar);
}

// CTS verifyInit: init() sets the date and must NOT notify the new listener.
void verifyInit(DatePicker& datePicker) {
    int calls = 0;
    datePicker.init(2000, 10, 15,
                    [&calls](DatePicker&, int, int, int) { calls++; });
    assertValues(datePicker, 2000, 10, 15);
    ASSERT_EQ(0, calls);  // verifyNoMoreInteractions
}

TEST_F(DatePickerCtsAttached, Init) {
    verifyInit(*mSpinner);
    verifyInit(*mCalendar);
}

// CTS verifyAccessDate: init stays silent, updateDate fires exactly once with
// the new date.
void verifyAccessDate(DatePicker& datePicker) {
    int calls = 0;
    int lastYear = 0, lastMonth = 0, lastDay = 0;
    DatePicker::OnDateChangedListener listener =
            [&](DatePicker&, int year, int month, int day) {
                calls++;
                lastYear = year;
                lastMonth = month;
                lastDay = day;
            };

    datePicker.init(2000, 10, 15, listener);
    assertValues(datePicker, 2000, 10, 15);
    ASSERT_EQ(0, calls);

    datePicker.updateDate(1989, 9, 19);
    assertValues(datePicker, 1989, 9, 19);
    ASSERT_EQ(1, calls);
    ASSERT_EQ(1989, lastYear);  // verify(..., times(1)).onDateChanged(dp, 1989, 9, 19)
    ASSERT_EQ(9, lastMonth);
    ASSERT_EQ(19, lastDay);
}

TEST_F(DatePickerCtsAttached, AccessDate) {
    verifyAccessDate(*mSpinner);
    verifyAccessDate(*mCalendar);
}

// CTS verifySetOnDateChangedListener: setOnDateChangedListener replaces the
// init-time listener; only the current listener hears later updates.
void verifySetOnDateChangedListener(DatePicker& datePicker) {
    int calls1 = 0;
    int calls2 = 0;
    DatePicker::OnDateChangedListener listener1 =
            [&calls1](DatePicker&, int, int, int) { calls1++; };
    DatePicker::OnDateChangedListener listener2 =
            [&calls2](DatePicker&, int, int, int) { calls2++; };

    datePicker.init(2000, 10, 15, listener1);
    datePicker.updateDate(1989, 9, 19);
    assertValues(datePicker, 1989, 9, 19);
    ASSERT_EQ(1, calls1);
    ASSERT_EQ(0, calls2);

    datePicker.setOnDateChangedListener(listener2);
    datePicker.updateDate(2000, 10, 15);
    assertValues(datePicker, 2000, 10, 15);
    ASSERT_EQ(1, calls1);  // listener1 never hears the 2000-10-15 update
    ASSERT_EQ(1, calls2);
}

TEST_F(DatePickerCtsAttached, SetOnDateChangedListener) {
    verifySetOnDateChangedListener(*mSpinner);
    verifySetOnDateChangedListener(*mCalendar);
}

// CTS verifyUpdateDate: plain readback.
void verifyUpdateDate(DatePicker& datePicker) {
    datePicker.updateDate(1989, 9, 19);
    assertValues(datePicker, 1989, 9, 19);
}

TEST_F(DatePickerCtsAttached, UpdateDate) {
    verifyUpdateDate(*mSpinner);
    verifyUpdateDate(*mCalendar);
}

// CTS verifyMinMaxDate: a minus/plus one-year range round-trips through the
// delegate (millisecond-exact; both delegates store the raw millis).
void verifyMinMaxDate(DatePicker& datePicker) {
    auto minCalendar = Calendar::getInstance();
    minCalendar->set(Calendar::YEAR, minCalendar->get(Calendar::YEAR) - 1);
    auto maxCalendar = Calendar::getInstance();
    maxCalendar->set(Calendar::YEAR, maxCalendar->get(Calendar::YEAR) + 1);

    const int64_t minDate = minCalendar->getTimeInMillis();
    const int64_t maxDate = maxCalendar->getTimeInMillis();

    datePicker.setMinDate(minDate);
    datePicker.setMaxDate(maxDate);

    ASSERT_EQ(minDate, datePicker.getMinDate());
    ASSERT_EQ(maxDate, datePicker.getMaxDate());
}

TEST_F(DatePickerCtsAttached, MinMaxDate) {
    verifyMinMaxDate(*mSpinner);
    verifyMinMaxDate(*mCalendar);
}

// CTS verifyFirstDayOfWeek.
void verifyFirstDayOfWeek(DatePicker& datePicker) {
    datePicker.setFirstDayOfWeek(Calendar::TUESDAY);
    ASSERT_EQ(Calendar::TUESDAY, datePicker.getFirstDayOfWeek());

    datePicker.setFirstDayOfWeek(Calendar::SUNDAY);
    ASSERT_EQ(Calendar::SUNDAY, datePicker.getFirstDayOfWeek());
}

TEST_F(DatePickerCtsAttached, FirstDayOfWeek) {
    verifyFirstDayOfWeek(*mSpinner);
    verifyFirstDayOfWeek(*mCalendar);
}

// CTS testCalendarViewInSpinnerMode (spinner mode only): the embedded
// CalendarView is non-null and synced to the picker's date.
TEST_F(DatePickerCtsAttached, CalendarViewInSpinnerMode) {
    DatePicker& picker = *mSpinner;
    ASSERT_NE(nullptr, picker.getCalendarView());

    auto calendar = Calendar::getInstance();
    calendar->set(2008, Calendar::SEPTEMBER, 23);
    picker.updateDate(calendar->get(Calendar::YEAR), calendar->get(Calendar::MONTH),
                      calendar->get(Calendar::DAY_OF_MONTH));

    auto fromSpinner = Calendar::getInstance();
    fromSpinner->setTimeInMillis(picker.getCalendarView()->getDate());
    ASSERT_EQ(2008, fromSpinner->get(Calendar::YEAR));
    ASSERT_EQ(Calendar::SEPTEMBER, fromSpinner->get(Calendar::MONTH));
    ASSERT_EQ(23, fromSpinner->get(Calendar::DAY_OF_MONTH));
}

// CTS testPartsVisibilityInSpinnerMode (spinner mode only): the shown flags
// toggle independently; getSpinnersShown() is isShown()-based, hence the
// attached fixture.
TEST_F(DatePickerCtsAttached, PartsVisibilityInSpinnerMode) {
    DatePicker& picker = *mSpinner;
    ASSERT_TRUE(picker.getSpinnersShown());
    ASSERT_TRUE(picker.getCalendarViewShown());

    picker.setSpinnersShown(false);
    ASSERT_FALSE(picker.getSpinnersShown());
    ASSERT_TRUE(picker.getCalendarViewShown());

    picker.setCalendarViewShown(false);
    ASSERT_FALSE(picker.getSpinnersShown());
    ASSERT_FALSE(picker.getCalendarViewShown());

    picker.setSpinnersShown(true);
    ASSERT_TRUE(picker.getSpinnersShown());
    ASSERT_FALSE(picker.getCalendarViewShown());

    picker.setCalendarViewShown(true);
    ASSERT_TRUE(picker.getSpinnersShown());
    ASSERT_TRUE(picker.getCalendarViewShown());
}

// CTS testEnterKey legs 1-2 (calendar mode only): the three-TAB walk moves
// focus onto the day grid along the nextFocusForward chain (header year ->
// prev -> next -> month_view; the chevrons are VISIBLE for the mid-range
// December 2015 date), ENTER re-selects the requested day unchanged, then
// DPAD_UP steps the highlighted day one week back and ENTER commits it.
// requestFocus() lands on the header year (first focusable descendant); the
// fixture already pumped after addView, so the traversal is not swallowed.
// The NUMPAD_ENTER leg 3 is DISABLED_EnterKeyNumpadEnter below.
TEST_F(DatePickerCtsAttached, EnterKey) {
    DatePicker& picker = *mCalendar;
    picker.updateDate(2015, Calendar::DECEMBER, 15);
    picker.requestFocus();
    pumpFor(80);  // mInstrumentation.waitForIdleSync()

    // Move focus to calendar and verify the requested date.
    sendKey(KeyEvent::KEYCODE_TAB);
    sendKey(KeyEvent::KEYCODE_TAB);
    sendKey(KeyEvent::KEYCODE_TAB);
    sendKey(KeyEvent::KEYCODE_ENTER);
    assertValues(picker, 2015, Calendar::DECEMBER, 15);

    // Move focus to previous week and select previous week by pressing
    // ENTER key.
    sendKey(KeyEvent::KEYCODE_DPAD_UP);
    sendKey(KeyEvent::KEYCODE_ENTER);
    assertValues(picker, 2015, Calendar::DECEMBER, 8);
}

// CTS testEnterKey leg 3 (calendar mode only): DPAD_UP + NUMPAD_ENTER must
// select the highlighted day. DISABLED as framework-gap evidence: the port's
// SimpleMonthView::onKeyDown handles DPAD_CENTER/ENTER but is missing the
// KEYCODE_NUMPAD_ENTER arm (simplemonthview.cc:350-351; AOSP
// SimpleMonthView.java:423), so the key falls through unhandled and the
// selection stays on December 8 — the AOSP-expected December 1 assertion
// below stays executable as the divergence witness.
TEST_F(DatePickerCtsAttached, DISABLED_EnterKeyNumpadEnter) {
    DatePicker& picker = *mCalendar;
    picker.updateDate(2015, Calendar::DECEMBER, 15);
    picker.requestFocus();
    pumpFor(80);

    // Reach the day-15 -> day-8 state exactly as the executable case does.
    sendKey(KeyEvent::KEYCODE_TAB);
    sendKey(KeyEvent::KEYCODE_TAB);
    sendKey(KeyEvent::KEYCODE_TAB);
    sendKey(KeyEvent::KEYCODE_ENTER);
    sendKey(KeyEvent::KEYCODE_DPAD_UP);
    sendKey(KeyEvent::KEYCODE_ENTER);
    assertValues(picker, 2015, Calendar::DECEMBER, 8);

    // Move focus to previous week and this time select the previous week by
    // pressing NUMPAD_ENTER key.
    sendKey(KeyEvent::KEYCODE_DPAD_UP);
    sendKey(KeyEvent::KEYCODE_NUMPAD_ENTER);
    assertValues(picker, 2015, Calendar::DECEMBER, 1);
}

}  // namespace
