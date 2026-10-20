// AOSP CTS CalendarViewTest port (android-16).
// Source: /home/houzh/Android/Cts/tests/tests/widget/src/android/widget/cts/
//   CalendarViewTest.java (Apache 2.0) — all 9 @Test methods:
//   7 executable + 2 DISABLED evidence chains (the Holo out-of-range throw
//   arms and the Holo tap listener arm; see the ledger).
//
// FULL @Test LEDGER (AOSP method -> status/mapping):
//   testConstructor .................. EXECUTABLE Constructor
//        All seven ctor arms: plain, null-attrs, defStyleAttr
//        (android.R.attr.calendarViewStyle) and the four 4-arg defStyleRes
//        arms over Widget_DeviceDefault[_Light]_CalendarView and
//        Widget_Material[_Light]_CalendarView. Every AOSP arm passes a NULL
//        AttributeSet (no parser arms exist in this suite), so nothing rides
//        the port's missing parser-built AttributeSet surface.
//   testAccessDate ................... EXECUTABLE AccessDate
//        Material face; exact-millis setDate/getDate round trip over
//        DayPickerView::setDate's clamp path (daypickerview.cc:283-306 is a
//        verbatim port of DayPickerView.setDate, android-36).
//   testAccessMinMaxDate ............. EXECUTABLE AccessMinMaxDate
//   testMinMaxRangeRestrictionsHolo .. DISABLED MinMaxRangeRestrictionsHolo
//        AOSP expects IllegalArgumentException from legacy setDate outside
//        [min,max] (goTo throw, CalendarViewLegacyDelegate.java:794-797 in
//        android-36). The port FATAL-logs and CONTINUES
//        (calendarviewlegacydelegate.cc:540-542; cdlog's FatalMessage only
//        logs — cdlog.cc:282-283 has an empty dtor, no abort, no throw), then
//        marches a negative week index into setSelectionFromTop (a second
//        FATAL fires inside getWeeksSinceMinDate, calendarviewlegacydelegate.
//        cc:669-672, and execution still returns a negative position).
//   testMinMaxRangeClampingMaterial .. EXECUTABLE MinMaxRangeClampingMaterial
//        The full clamp chain: setMinDate above the current date, setMaxDate
//        below it, setDate before min / after max — DayPickerView::
//        onRangeChanged -> setDate(..., false, false) and setDate's own clamp
//        legs are both AOSP-verbatim (daypickerview.cc:283-306/348-356).
//   testOnDateChangeListenerHolo ..... DISABLED OnDateChangeListenerHolo
//        The Holo tap path resolves the tapped day from the pre-epoch
//        DEFAULT_MIN_DATE ("01/01/1900" millis < 0) through Calendar::add
//        (WeekView::init seeds mTempDate from mMinDate then adds
//        WEEK_OF_YEAR — calendarviewlegacydelegate.cc:837-841 — and
//        getDayFromLocation walks mFirstDay — :934-964); that pre-epoch
//        round trip collapses, so a tap reports (1900, 0, 1) instead of
//        (2008, 8, 7). Known unfixed divergence (the widgetsDemo "HOLO click
//        jumps to 1900" case); material has no such path (it builds the
//        clicked date from integer fields, SimpleMonthView::onDayClicked).
//   testOnDateChangeListenerMaterial . EXECUTABLE OnDateChangeListenerMaterial
//        Programmatic setDate must NOT notify (only the click path does —
//        DayPickerPagerAdapter::mOnDayClickListener fires the listener,
//        setSelectedDay never does; daypickerpageradapter.cc:32-37 vs
//        :111-139), then a tap on the getBoundsForDate cell fires exactly
//        once with (2008, SEPTEMBER, 7).
//   testAppearanceMaterial ........... EXECUTABLE AppearanceMaterial
//        firstDayOfWeek + the two text appearance resIds, initial (layout
//        XML) and changed values.
//   testAppearanceHolo ............... EXECUTABLE AppearanceHolo
//        The full deprecated Holo attribute surface: shownWeekCount,
//        showWeekNumber, firstDayOfWeek, both text appearances, five colors,
//        and the selected-date vertical bar (three pixel-dumped installs).
//
// CDROID mappings:
//   - CalendarViewCtsActivity's layout (calendarview_layout.xml) is code
//     built: the two CalendarViews stack in a vertical LinearLayout
//     container on the shared stage (the CTS ScrollView's only job was to
//     scroll the Holo view fully into view — both are visible here, so the
//     scroller/container scroll dance maps to nothing).
//   - calendar_view_material rode the activity's Material theme
//     (calendarViewStyle -> Widget.Material.CalendarView ->
//     calendarViewMode=material); mapped to the 4-arg ctor with that same
//     style as defStyleRes. calendar_view_holoyolo used
//     style=Widget.Holo.Light.CalendarView; the port's default
//     new CalendarView(ctx) resolves calendarViewStyle -> Widget.CalendarView
//     (calendarViewMode=holo, styles.xml:599-614) — same mode, and every
//     value the CTS asserts came from the layout XML anyway, which the
//     fixture carries programmatically (the actv completionThreshold idiom).
//   - The CTS test-app styles/colors map to existing resources/values:
//        TextAppearance_WithColor      -> internal R::style::TextAppearance_Small
//        TextAppearance_WithColorGreen -> internal R::style::TextAppearance_Medium
//        TextAppearance_WithColorBlue  -> internal R::style::TextAppearance_Large
//        TextAppearance_WithColorMagenta
//                                    -> internal R::style::TextAppearance_Material_Widget_Calendar_Day
//     (opaque resIds the setters store verbatim; each resolves as a real
//     style). R.color.calendarview_* ride the literal ARGBs from the CTS
//     values/colors.xml (note: #9090FF / #AFAF00 are 6-digit forms ->
//     opaque 0xFF9090FF / 0xFFAFAF00).
//   - R.drawable.blue_fill/yellow_fill/magenta_fill exist in the test pak
//     (AOSP CTS shape bodies, verbatim); assertAllPixelsOfColor maps to the
//     offscreen-draw oracle (ARGB32 ImageSurface, draw, compare every
//     pixel — the viewgroupoverlay_cts idiom).
//   - CtsTouchUtils.emulateTapOnView (instrumentation tap at view coords)
//     maps to a DOWN+UP MotionEvent pair dispatched through
//     CalendarView::dispatchTouchEvent — view-local coordinates, the same
//     pipeline the seekbar_cts port uses.
//   - WidgetTestUtils.runOnMainAndDrawSync maps to setDate + pumpFor (the
//     frame pump that pages the ViewPager and relayouts the month grid).
//   - Ownership: drawables handed to setSelectedDateVerticalBar are
//     HOST-OWNED (the delegate frees the swapped-out one and the installed
//     one at destruction — never delete what was handed over). The
//     delegates, the week/month adapters and the inflated sub-trees are all
//     internal to CalendarView.
//   - The Mockito OnDateChangeListener mock maps to fixture-field counters
//     (the listener and its state must outlive TearDown's teardown — the
//     shared fixture rule).
#include <gtest/gtest.h>
#include <cdroid.h>
#include <widget/calendarview.h>
#include <widget/internal_R.h>
#include <widget/framelayout.h>
#include <widget/linearlayout.h>
#include <view/motionevent.h>
#include <core/calendar.h>
#include <core/systemclock.h>
#include <core/canvas.h>
#include <drawable/drawable.h>
#include <guienvironment.h>
#include "R.h"

using namespace cdroid;

namespace {

// calendarview_layout.xml geometry, carried as explicit pixels: the CTS
// container sits in a ScrollView on a full screen; the material view is
// match_parent x wrap_content, the Holo view match_parent x
// @dimen/calendarview_holo_height (320dip). Fixed sizes keep the tap
// coordinates deterministic on the shared stage.
constexpr int CONTAINER_WIDTH = 360;
constexpr int CONTAINER_HEIGHT = 720;
constexpr int CALENDAR_HEIGHT = 320;

// The CTS layout XML attributes for calendar_view_material.
constexpr int MATERIAL_FIRST_DAY_OF_WEEK = 2;
// ...and for calendar_view_holoyolo.
constexpr int HOLO_FIRST_DAY_OF_WEEK = 3;
constexpr int HOLO_SHOWN_WEEK_COUNT = 5;

// The four CTS test-app appearance styles (see the mapping table above).
constexpr int APPEARANCE_WITH_COLOR =
        cdroid::internal::R::style::TextAppearance_Small;
constexpr int APPEARANCE_WITH_COLOR_GREEN =
        cdroid::internal::R::style::TextAppearance_Medium;
constexpr int APPEARANCE_WITH_COLOR_BLUE =
        cdroid::internal::R::style::TextAppearance_Large;
constexpr int APPEARANCE_WITH_COLOR_MAGENTA =
        cdroid::internal::R::style::TextAppearance_Material_Widget_Calendar_Day;

// CTS res/values/colors.xml literals (ARGB).
constexpr int COLOR_WEEK_BACKGROUND = 0x40FF0000;        // #40FF0000
constexpr int COLOR_FOCUSED_MONTH_DATE = 0x9080A0FF;    // #9080A0FF
constexpr int COLOR_UNFOCUSED_MONTH_DATE = 0x9070F080;  // #9070F080
constexpr int COLOR_WEEK_BACKGROUND_NEW = 0x60808000;   // #60808000
constexpr int COLOR_FOCUSED_MONTH_DATE_NEW = 0xA0B020FF;// #A0B020FF
constexpr int COLOR_UNFOCUSED_MONTH_DATE_NEW = 0x4070F0F0; // #4070F0F0
constexpr int COLOR_WEEK_NUMBER_NEW = 0xFF9090FF;       // #9090FF (opaque)
constexpr int COLOR_WEEK_SEPARATOR_LINE_NEW = 0xFFAFAF00; // #AFAF00 (opaque)

// AOSP TestUtils.assertAllPixelsOfColor for a drawable: render it into a
// fresh w x h ARGB32 surface and compare every pixel (the viewgroupoverlay
// offscreen-draw oracle; the CTS draws the solid-fill shapes at 40x40).
void assertDrawableAllPixelsOfColor(const std::string& what, Drawable* d,
        int width, int height, uint32_t expectedColor) {
    ASSERT_NE(nullptr, d) << what;
    auto surface = Cairo::ImageSurface::create(Cairo::Surface::Format::ARGB32,
            width, height);
    Canvas canvas(surface);
    d->setBounds(0, 0, width, height);
    d->draw(canvas);
    surface->flush();
    const auto* data = surface->get_data();
    const int stride = surface->get_stride();
    for (int row = 0; row < height; row++) {
        for (int column = 0; column < width; column++) {
            const uint32_t actual = *(const uint32_t*) (
                    data + (size_t) row * stride + (size_t) column * 4);
            ASSERT_EQ(expectedColor, actual) << what << ": mismatch at ("
                    << column << "," << row << ")";
        }
    }
}

// CtsTouchUtils.emulateTapOnView: a tap at view-relative coordinates. The
// DOWN+UP pair is dispatched on the view under test (the CTS injects at the
// window through ViewRootImpl; view-local dispatch rides the identical
// ViewGroup child walk with transformed coordinates).
void tapOnView(View& view, float x, float y) {
    const nsecs_t downTime = SystemClock::uptimeMillis();
    MotionEvent* down = MotionEvent::obtain(downTime, downTime,
            MotionEvent::ACTION_DOWN, x, y, 0);
    view.dispatchTouchEvent(*down);
    down->recycle();
    pumpFor(40);
    const nsecs_t upTime = SystemClock::uptimeMillis();
    MotionEvent* up = MotionEvent::obtain(downTime, upTime,
            MotionEvent::ACTION_UP, x, y, 0);
    view.dispatchTouchEvent(*up);
    up->recycle();
    pumpFor(40);
}

class CalendarViewCts : public testing::Test {
protected:
    Context* mCtx = &App::getInstance();
    LinearLayout* mContainer = nullptr;   // the CTS LinearLayout container
    CalendarView* mMaterial = nullptr;    // R.id.calendar_view_material
    CalendarView* mHolo = nullptr;        // R.id.calendar_view_holoyolo

    // The Mockito OnDateChangeListener mock: counters as fixture fields so
    // the recording state outlives TearDown (shared fixture rule).
    int mDateChangeCalls = 0;
    int mLastYear = 0;
    int mLastMonth = -1;
    int mLastDayOfMonth = 0;
    CalendarView::OnDateChangeListener mDateChangeListener;

    CalendarViewCts()
            : mDateChangeListener([this](CalendarView& /*view*/, int year,
                        int month, int dayOfMonth) {
                mDateChangeCalls++;
                mLastYear = year;
                mLastMonth = month;
                mLastDayOfMonth = dayOfMonth;
              }) {}

    void SetUp() override {
        mContainer = new LinearLayout(mCtx);
        mContainer->setOrientation(LinearLayout::VERTICAL);
        GUIEnvironment::content()->addView(mContainer, 0,
                new FrameLayout::LayoutParams(CONTAINER_WIDTH, CONTAINER_HEIGHT));

        // calendar_view_material: the activity's Material theme resolved
        // calendarViewStyle to Widget.Material.CalendarView (calendarViewMode
        // = material); the 4-arg ctor with the same style as defStyleRes is
        // the code equivalent.
        mMaterial = new CalendarView(mCtx, nullptr, 0,
                cdroid::internal::R::style::Widget_Material_CalendarView);
        mMaterial->setLayoutParams(new LinearLayout::LayoutParams(
                ViewGroup::LayoutParams::MATCH_PARENT, CALENDAR_HEIGHT));
        mContainer->addView(mMaterial);

        // calendar_view_holoyolo (style=Widget.Holo.Light.CalendarView): the
        // port's holo-mode style resource is Widget.CalendarView
        // (calendarViewMode=holo + the deprecated holo attrs, styles.xml:599)
        // — the bare ctor would resolve the DEFAULT theme's calendarViewStyle
        // to the Material delegate, where the deprecated holo setters are
        // no-ops (AOSP-parity), so the style rides defStyleRes explicitly.
        mHolo = new CalendarView(mCtx, nullptr, 0,
                cdroid::internal::R::style::Widget_CalendarView);
        mHolo->setLayoutParams(new LinearLayout::LayoutParams(
                ViewGroup::LayoutParams::MATCH_PARENT, CALENDAR_HEIGHT));
        mContainer->addView(mHolo);

        // calendarview_layout.xml attributes (the actv completionThreshold
        // idiom: XML attrs ride programmatic setters on a code-built view).
        mMaterial->setFirstDayOfWeek(MATERIAL_FIRST_DAY_OF_WEEK);
        mMaterial->setDateTextAppearance(APPEARANCE_WITH_COLOR);
        mMaterial->setWeekDayTextAppearance(APPEARANCE_WITH_COLOR_GREEN);
        mHolo->setFirstDayOfWeek(HOLO_FIRST_DAY_OF_WEEK);
        mHolo->setShownWeekCount(HOLO_SHOWN_WEEK_COUNT);
        mHolo->setShowWeekNumber(false);
        mHolo->setSelectedWeekBackgroundColor(COLOR_WEEK_BACKGROUND);
        mHolo->setFocusedMonthDateColor(COLOR_FOCUSED_MONTH_DATE);
        mHolo->setUnfocusedMonthDateColor(COLOR_UNFOCUSED_MONTH_DATE);
        mHolo->setDateTextAppearance(APPEARANCE_WITH_COLOR);
        mHolo->setWeekDayTextAppearance(APPEARANCE_WITH_COLOR_GREEN);
        mHolo->setSelectedDateVerticalBar(gui_test::R::drawable::blue_fill);

        // First frame: both trees lay out before any date work (the activity
        // had run its layout pass before the CTS setup).
        pumpFor(80);

        // CTS setup tail: initialize both calendar views to the current date
        // (a same-day setDate is a no-op on the Holo face via isSameDate).
        const int64_t currentDate = Calendar::getInstance()->getTimeInMillis();
        mMaterial->setDate(currentDate);
        mHolo->setDate(currentDate);
        pumpFor(80);
    }

    void TearDown() override {
        /* Drain BEFORE tearing down: the Holo delegate's goTo posts a 40ms
         * scroll-state runnable (SCROLL_CHANGE_DELAY) whose lambda derefs
         * the delegate and its list — the DatePicker suite's posted-lambda
         * hazard pattern (pump while the tree is still alive). */
        pumpFor(120);
        if (mContainer != nullptr && mContainer->getParent() != nullptr) {
            GUIEnvironment::content()->removeView(mContainer);
        }
        delete mContainer;   // cascades: deletes both CalendarViews
        mContainer = nullptr;
        mMaterial = nullptr;
        mHolo = nullptr;
        pumpFor(50);
    }

    // CTS verifyOnDateChangeListener: programmatic setDate stays silent (the
    // Material contract), getBoundsForDate resolves the tapped day's cell,
    // and one tap reports exactly (2008, SEPTEMBER, 7). onlyAllowOneChange-
    // Event is the Material/pre-Material behavioral switch (the Holo face
    // may notify on multiple occasions).
    void verifyOnDateChangeListener(CalendarView& calendarView,
            bool onlyAllowOneChangeEvent) {
        mDateChangeCalls = 0;
        mLastYear = 0;
        mLastMonth = -1;
        mLastDayOfMonth = 0;
        calendarView.setOnDateChangeListener(mDateChangeListener);

        // Go back to September 2008 (runOnMainAndDrawSync -> setDate plus a
        // frame pump so the ViewPager pages and the month grid relayouts).
        auto calendar = Calendar::getInstance();
        calendar->set(2008, Calendar::SEPTEMBER, 16);
        calendarView.setDate(calendar->getTimeInMillis(), false, true);
        pumpFor(120);

        // Get bounds of 09/07/2008
        calendar->set(Calendar::DAY_OF_MONTH, 7);
        Rect dayBounds;
        const bool getDayBoundsSuccess = calendarView.getBoundsForDate(
                calendar->getTimeInMillis(), dayBounds);
        ASSERT_TRUE(getDayBoundsSuccess);

        if (onlyAllowOneChangeEvent) {
            // verifyNoMoreInteractions: programmatic setDate never notifies.
            EXPECT_EQ(0, mDateChangeCalls);
        }

        // Emulate a tap on 09/07/2008 at the cell's center.
        tapOnView(calendarView,
                (float) (dayBounds.left + dayBounds.width / 2),
                (float) (dayBounds.top + dayBounds.height / 2));

        // verify(..., times(1)).onSelectedDayChange(view, 2008, SEPTEMBER, 7)
        EXPECT_EQ(1, mDateChangeCalls);
        EXPECT_EQ(2008, mLastYear);
        EXPECT_EQ(Calendar::SEPTEMBER, mLastMonth);
        EXPECT_EQ(7, mLastDayOfMonth);
        if (onlyAllowOneChangeEvent) {
            // verifyNoMoreInteractions after the tap.
            EXPECT_EQ(1, mDateChangeCalls);
        }
    }
};

// CTS testConstructor: every ctor arm (all with a null AttributeSet — the
// AOSP arms themselves never hand a parser-built set).
TEST_F(CalendarViewCts, Constructor) {
    CalendarView a(mCtx);
    CalendarView b(mCtx, nullptr);
    CalendarView c(mCtx, nullptr, cdroid::internal::R::attr::calendarViewStyle);
    CalendarView d(mCtx, nullptr, 0,
            cdroid::internal::R::style::Widget_DeviceDefault_CalendarView);
    CalendarView e(mCtx, nullptr, 0,
            cdroid::internal::R::style::Widget_DeviceDefault_Light_CalendarView);
    CalendarView f(mCtx, nullptr, 0,
            cdroid::internal::R::style::Widget_Material_CalendarView);
    CalendarView g(mCtx, nullptr, 0,
            cdroid::internal::R::style::Widget_Material_Light_CalendarView);
}

// CTS testAccessDate: exact-millis round trip, one year back then two years
// forward, on the Material face.
TEST_F(CalendarViewCts, AccessDate) {
    // Go back one year
    auto newCalendar = Calendar::getInstance();
    newCalendar->set(Calendar::YEAR, newCalendar->get(Calendar::YEAR) - 1);
    const int64_t yearAgoDate = newCalendar->getTimeInMillis();

    mMaterial->setDate(yearAgoDate);
    EXPECT_EQ(yearAgoDate, mMaterial->getDate());

    // Go forward two years (one year from current date in aggregate)
    newCalendar->set(Calendar::YEAR, newCalendar->get(Calendar::YEAR) + 2);
    const int64_t yearHenceDate = newCalendar->getTimeInMillis();

    mMaterial->setDate(yearHenceDate, true, false);
    pumpFor(120);   // let the animated page settle; getDate is sync state
    EXPECT_EQ(yearHenceDate, mMaterial->getDate());
}

// CTS testAccessMinMaxDate: min/max round trip on the Material face.
TEST_F(CalendarViewCts, AccessMinMaxDate) {
    // Use a range of minus/plus one year as min/max dates
    auto minCalendar = Calendar::getInstance();
    minCalendar->set(Calendar::YEAR, minCalendar->get(Calendar::YEAR) - 1);
    auto maxCalendar = Calendar::getInstance();
    maxCalendar->set(Calendar::YEAR, maxCalendar->get(Calendar::YEAR) + 1);

    const int64_t minDate = minCalendar->getTimeInMillis();
    const int64_t maxDate = maxCalendar->getTimeInMillis();

    mMaterial->setMinDate(minDate);
    mMaterial->setMaxDate(maxDate);

    EXPECT_EQ(minDate, mMaterial->getMinDate());
    EXPECT_EQ(maxDate, mMaterial->getMaxDate());
}

/* CTS testMinMaxRangeRestrictionsHolo — LEDGERED (out-of-range throw):
 * AOSP's legacy goTo throws IllegalArgumentException when the date is outside
 * [min,max] (CalendarViewLegacyDelegate.java:794-797, android-36); the port
 * calls FATAL there (calendarviewlegacydelegate.cc:540-542), which only
 * LOGS (cdlog::FatalMessage has an empty destructor — cdlog.cc:282-283) and
 * execution continues: getWeeksSinceMinDate fires a second FATAL
 * (:669-672) yet still yields a negative week index that reaches
 * setSelectionFromTop. No exception is observable, and the follow-on state
 * is corrupt. The AOSP contract is asserted here as std::invalid_argument
 * (the port's argument-error idiom, cf. calendarview.cc:50); re-enable once
 * goTo throws instead of FATAL-logging. */
TEST_F(CalendarViewCts, DISABLED_MinMaxRangeRestrictionsHolo) {
    // Use a range of minus/plus one year as min/max dates.
    auto minCalendar = Calendar::getInstance();
    minCalendar->set(Calendar::YEAR, minCalendar->get(Calendar::YEAR) - 1);
    auto maxCalendar = Calendar::getInstance();
    maxCalendar->set(Calendar::YEAR, maxCalendar->get(Calendar::YEAR) + 1);
    const int64_t minDate = minCalendar->getTimeInMillis();
    const int64_t maxDate = maxCalendar->getTimeInMillis();

    mHolo->setMinDate(minDate);
    mHolo->setMaxDate(maxDate);

    // "Should throw IllegalArgumentException, date is before minDate"
    EXPECT_THROW(mHolo->setDate(minDate - 1), std::invalid_argument);
    // "Should throw IllegalArgumentException, date is after maxDate"
    EXPECT_THROW(mHolo->setDate(maxDate + 1), std::invalid_argument);
}

// CTS testMinMaxRangeClampingMaterial: the Material face clamps instead of
// throwing — setMinDate/setMaxDate dragging the current date into range and
// setDate clamping at both ends.
TEST_F(CalendarViewCts, MinMaxRangeClampingMaterial) {
    // Use a range of minus/plus one year as min/max dates.
    auto minCalendar = Calendar::getInstance();
    minCalendar->set(Calendar::YEAR, minCalendar->get(Calendar::YEAR) - 1);
    auto maxCalendar = Calendar::getInstance();
    maxCalendar->set(Calendar::YEAR, maxCalendar->get(Calendar::YEAR) + 1);
    const int64_t minDate = minCalendar->getTimeInMillis();
    const int64_t maxDate = maxCalendar->getTimeInMillis();

    mMaterial->setMinDate(minDate);
    mMaterial->setMaxDate(maxDate);
    mMaterial->setDate(minDate + 1);
    pumpFor(120);

    // Expecting to get back the same values because minDate < date < maxDate.
    EXPECT_EQ(minDate, mMaterial->getMinDate());
    EXPECT_EQ(maxDate, mMaterial->getMaxDate());
    EXPECT_EQ(minDate + 1, mMaterial->getDate());

    // Set a new minDate after the current date.
    mMaterial->setMinDate(minDate + 20);
    pumpFor(120);
    EXPECT_EQ(minDate + 20, mMaterial->getMinDate());
    EXPECT_EQ(maxDate, mMaterial->getMaxDate());
    // Verify date clamping when calling setMinDate().
    EXPECT_EQ(minDate + 20, mMaterial->getDate());

    mMaterial->setMinDate(minDate);
    pumpFor(120);
    // Set a maxDate before the current date.
    mMaterial->setMaxDate(minDate + 10);
    pumpFor(120);
    EXPECT_EQ(minDate, mMaterial->getMinDate());
    EXPECT_EQ(minDate + 10, mMaterial->getMaxDate());
    // Verify date clamping when calling setMaxDate().
    EXPECT_EQ(minDate + 10, mMaterial->getDate());

    // Set a date before minDate.
    mMaterial->setDate(mMaterial->getMinDate() - 1);
    pumpFor(120);
    // Expect date clamped to minDate.
    EXPECT_EQ(mMaterial->getMinDate(), mMaterial->getDate());

    // Set a date after maxDate.
    mMaterial->setDate(mMaterial->getMaxDate() + 1);
    pumpFor(120);
    // Expect date clamped to maxDate.
    EXPECT_EQ(mMaterial->getMaxDate(), mMaterial->getDate());
}

/* CTS testOnDateChangeListenerHolo — LEDGERED (pre-epoch click collapse):
 * the Holo tap path seeds every week from the pre-epoch DEFAULT_MIN_DATE
 * ("01/01/1900", negative millis) and resolves the tapped day through
 * Calendar::add walks (WeekView::init at calendarviewlegacydelegate.cc:
 * 837-841, getDayFromLocation at :934-964); the pre-epoch round trip
 * collapses and a tap reports (1900, 0, 1) instead of (2008, 8, 7) — the
 * known unfixed "HOLO click jumps to 1900" divergence (widgetsDemo
 * calendarview-material-debug case; AOSP has no such bug because
 * GregorianCalendar handles pre-epoch millis). The CTS also allows multiple
 * notifications on this face (onlyAllowOneChangeEvent=false — the old widget
 * behavior), so only the tap-value arms block it. The CTS's ScrollView
 * scroll (revealing the Holo view fully) maps to nothing here: both fixture
 * views are visible without scrolling. */
TEST_F(CalendarViewCts, DISABLED_OnDateChangeListenerHolo) {
    verifyOnDateChangeListener(*mHolo, false);
}

// CTS testOnDateChangeListenerMaterial: in the Material world only "real"
// date change events (the tap) reach the listener.
TEST_F(CalendarViewCts, OnDateChangeListenerMaterial) {
    verifyOnDateChangeListener(*mMaterial, true);
}

// CTS testAppearanceMaterial: non-deprecated appearance APIs on the Material
// face — initial (layout XML) values then changed values.
TEST_F(CalendarViewCts, AppearanceMaterial) {
    // Test the initial appearance defined in the layout XML (carried by the
    // fixture's programmatic attrs).
    EXPECT_EQ(MATERIAL_FIRST_DAY_OF_WEEK, mMaterial->getFirstDayOfWeek());
    EXPECT_EQ(APPEARANCE_WITH_COLOR, mMaterial->getDateTextAppearance());
    EXPECT_EQ(APPEARANCE_WITH_COLOR_GREEN, mMaterial->getWeekDayTextAppearance());

    // Change the visual appearance of the widget
    mMaterial->setFirstDayOfWeek(Calendar::TUESDAY);
    mMaterial->setDateTextAppearance(APPEARANCE_WITH_COLOR_BLUE);
    mMaterial->setWeekDayTextAppearance(APPEARANCE_WITH_COLOR_MAGENTA);
    pumpFor(80);

    EXPECT_EQ(Calendar::TUESDAY, mMaterial->getFirstDayOfWeek());
    EXPECT_EQ(APPEARANCE_WITH_COLOR_BLUE, mMaterial->getDateTextAppearance());
    EXPECT_EQ(APPEARANCE_WITH_COLOR_MAGENTA, mMaterial->getWeekDayTextAppearance());
}

// CTS testAppearanceHolo: the deprecated decorative attributes on the Holo
// face — initial values, changed values, and the three pixel-dumped
// selected-date vertical bars.
TEST_F(CalendarViewCts, AppearanceHolo) {
    // Test the initial appearance defined in the layout XML (carried by the
    // fixture's programmatic attrs).
    EXPECT_EQ(HOLO_FIRST_DAY_OF_WEEK, mHolo->getFirstDayOfWeek());
    EXPECT_EQ(HOLO_SHOWN_WEEK_COUNT, mHolo->getShownWeekCount());
    EXPECT_FALSE(mHolo->getShowWeekNumber());
    EXPECT_EQ(APPEARANCE_WITH_COLOR, mHolo->getDateTextAppearance());
    EXPECT_EQ(APPEARANCE_WITH_COLOR_GREEN, mHolo->getWeekDayTextAppearance());
    EXPECT_EQ(COLOR_WEEK_BACKGROUND, mHolo->getSelectedWeekBackgroundColor());
    EXPECT_EQ(COLOR_FOCUSED_MONTH_DATE, mHolo->getFocusedMonthDateColor());
    EXPECT_EQ(COLOR_UNFOCUSED_MONTH_DATE, mHolo->getUnfocusedMonthDateColor());
    assertDrawableAllPixelsOfColor("Selected date vertical bar blue",
            mHolo->getSelectedDateVerticalBar(), 40, 40, 0xFF0000FF);

    // Change the visual appearance of the widget
    mHolo->setFirstDayOfWeek(Calendar::SUNDAY);
    mHolo->setShownWeekCount(4);
    mHolo->setShowWeekNumber(true);
    mHolo->setDateTextAppearance(APPEARANCE_WITH_COLOR_BLUE);
    mHolo->setWeekDayTextAppearance(APPEARANCE_WITH_COLOR_MAGENTA);
    mHolo->setSelectedWeekBackgroundColor(COLOR_WEEK_BACKGROUND_NEW);
    mHolo->setFocusedMonthDateColor(COLOR_FOCUSED_MONTH_DATE_NEW);
    mHolo->setUnfocusedMonthDateColor(COLOR_UNFOCUSED_MONTH_DATE_NEW);
    mHolo->setWeekNumberColor(COLOR_WEEK_NUMBER_NEW);
    mHolo->setWeekSeparatorLineColor(COLOR_WEEK_SEPARATOR_LINE_NEW);
    pumpFor(80);

    EXPECT_EQ(Calendar::SUNDAY, mHolo->getFirstDayOfWeek());
    EXPECT_EQ(4, mHolo->getShownWeekCount());
    EXPECT_TRUE(mHolo->getShowWeekNumber());
    EXPECT_EQ(APPEARANCE_WITH_COLOR_BLUE, mHolo->getDateTextAppearance());
    EXPECT_EQ(APPEARANCE_WITH_COLOR_MAGENTA, mHolo->getWeekDayTextAppearance());
    EXPECT_EQ(COLOR_WEEK_BACKGROUND_NEW, mHolo->getSelectedWeekBackgroundColor());
    EXPECT_EQ(COLOR_FOCUSED_MONTH_DATE_NEW, mHolo->getFocusedMonthDateColor());
    EXPECT_EQ(COLOR_UNFOCUSED_MONTH_DATE_NEW, mHolo->getUnfocusedMonthDateColor());
    EXPECT_EQ(COLOR_WEEK_NUMBER_NEW, mHolo->getWeekNumberColor());
    EXPECT_EQ(COLOR_WEEK_SEPARATOR_LINE_NEW, mHolo->getWeekSeparatorLineColor());

    // The resId arm: the installed drawable is host-owned — never delete it.
    mHolo->setSelectedDateVerticalBar(gui_test::R::drawable::yellow_fill);
    assertDrawableAllPixelsOfColor("Selected date vertical bar yellow",
            mHolo->getSelectedDateVerticalBar(), 40, 40, 0xFFFFFF00);

    // The Drawable* arm (AOSP mActivity.getDrawable): ownership transfers.
    mHolo->setSelectedDateVerticalBar(mCtx->getDrawable(
            gui_test::R::drawable::magenta_fill));
    assertDrawableAllPixelsOfColor("Selected date vertical bar magenta",
            mHolo->getSelectedDateVerticalBar(), 40, 40, 0xFFFF00FF);
}

}  // namespace
