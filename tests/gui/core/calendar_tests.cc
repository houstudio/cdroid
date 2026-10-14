#include <gtest/gtest.h>
#include <cdroid.h>
#include <core/calendar.h>
#include <core/timezone.h>
#include <core/simpletimezone.h>
#include <content/Locale.h>
#include <content/localedata.h>
#include <content/simpledateformat.h>
#include <core/buddhistcalendar.h>
#include <core/taiwancalendar.h>
#include <core/copticcalendar.h>
#include <core/ethiopiccalendar.h>
#include <core/hebrewcalendar.h>
#include <core/persiancalendar.h>
#include <core/islamiccalendar.h>
#include <core/indiancalendar.h>
#include <core/japanesecalendar.h>

// Calendar alignment tests (android-36 java.util.Calendar). All instances are
// obtained via getInstance()/GregorianCalendar; CDROID keeps Calendar concrete
// (ICU-style) but these exercise the real Gregorian path. SUNDAY=1..SATURDAY=7.

class CALENDAR:public testing::Test{
   public:
   virtual void SetUp(){}
   virtual void TearDown(){}
};

// ---- computeFields (millis -> fields) ----

// 1970-01-01 00:00:00 UTC == epoch 0; it was a Thursday.
TEST_F(CALENDAR, epoch_utc){
    auto cal = Calendar::getInstance(*TimeZone::getTimeZone("UTC"));
    cal->set(1970, 0, 1, 0, 0, 0);
    ASSERT_EQ(cal->getTime(), 0);
    ASSERT_EQ(cal->get(Calendar::YEAR), 1970);
    ASSERT_EQ(cal->get(Calendar::MONTH), Calendar::JANUARY);
    ASSERT_EQ(cal->get(Calendar::DAY_OF_MONTH), 1);
    ASSERT_EQ(cal->get(Calendar::DAY_OF_WEEK), Calendar::THURSDAY);
    ASSERT_EQ(cal->get(Calendar::DAY_OF_YEAR), 1);
}

// Local 1970-01-01 00:00 at +08:00 == UTC 1969-12-31 16:00 == -28800000 ms.
TEST_F(CALENDAR, epoch_zone_plus8){
    auto cal = Calendar::getInstance(*TimeZone::getTimeZone("UTC"));
    cal->setTimeZone(*TimeZone::getTimeZone(8*3600 * 1000));
    cal->set(1970, 0, 1, 0, 0, 0);
    ASSERT_EQ(cal->getTime(), -28800000LL);
}

// ZONE_OFFSET is exposed in milliseconds (Android convention).
TEST_F(CALENDAR, zone_offset_is_millis){
    auto cal = Calendar::getInstance(*TimeZone::getTimeZone(8*3600 * 1000));
    cal->set(1970, 0, 1, 0, 0, 0);
    ASSERT_EQ(cal->get(Calendar::ZONE_OFFSET), 8 * 3600 * 1000);
    ASSERT_EQ(cal->get(Calendar::DST_OFFSET), 0);
}

// Known weekdays.
TEST_F(CALENDAR, known_weekdays){
    auto cal = Calendar::getInstance(*TimeZone::getTimeZone("UTC"));
    cal->set(2000, 0, 1); // Saturday
    ASSERT_EQ(cal->get(Calendar::DAY_OF_WEEK), Calendar::SATURDAY);
    cal->set(2024, 0, 1); // Monday
    ASSERT_EQ(cal->get(Calendar::DAY_OF_WEEK), Calendar::MONDAY);
    cal->set(2024, 1, 29); // Thursday
    ASSERT_EQ(cal->get(Calendar::DAY_OF_WEEK), Calendar::THURSDAY);
    cal->set(2025, 0, 1); // Wednesday
    ASSERT_EQ(cal->get(Calendar::DAY_OF_WEEK), Calendar::WEDNESDAY);
}

// WEEK_OF_YEAR of Jan 1 is week 1 (firstDayOfWeek=Sunday, minDays=1 default).
TEST_F(CALENDAR, week_of_year_jan1){
    auto cal = Calendar::getInstance(*TimeZone::getTimeZone("UTC"));
    cal->set(2024, 0, 1);
    ASSERT_EQ(cal->get(Calendar::WEEK_OF_YEAR), 1);
}

// ---- computeTime (fields -> millis), selectFields combinations ----

// DAY_OF_YEAR path must be honored, not MONTH+DAY_OF_MONTH.
TEST_F(CALENDAR, day_of_year_path){
    auto cal = Calendar::getInstance(*TimeZone::getTimeZone("UTC"));
    cal->clear();
    cal->set(Calendar::YEAR, 2024);
    cal->set(Calendar::DAY_OF_YEAR, 1); // 2024-01-01 Monday
    ASSERT_EQ(cal->get(Calendar::MONTH), Calendar::JANUARY);
    ASSERT_EQ(cal->get(Calendar::DAY_OF_MONTH), 1);
    ASSERT_EQ(cal->get(Calendar::DAY_OF_WEEK), Calendar::MONDAY);
    cal->set(Calendar::DAY_OF_YEAR, 60); // 2024-02-29 (leap)
    ASSERT_EQ(cal->get(Calendar::MONTH), Calendar::FEBRUARY);
    ASSERT_EQ(cal->get(Calendar::DAY_OF_MONTH), 29);
}

// DAY_OF_WEEK_IN_MONTH + DAY_OF_WEEK -> the Nth weekday of the month.
TEST_F(CALENDAR, day_of_week_in_month_path){
    auto cal = Calendar::getInstance(*TimeZone::getTimeZone("UTC"));
    cal->clear();
    cal->set(Calendar::YEAR, 2024);
    cal->set(Calendar::MONTH, Calendar::JANUARY);
    cal->set(Calendar::DAY_OF_WEEK, Calendar::MONDAY);
    cal->set(Calendar::DAY_OF_WEEK_IN_MONTH, 2); // 2nd Monday of Jan 2024 = Jan 8
    ASSERT_EQ(cal->get(Calendar::DAY_OF_MONTH), 8);
}

// HOUR + AM_PM resolves to the 24-hour time of day.
TEST_F(CALENDAR, hour_am_pm_path){
    auto cal = Calendar::getInstance(*TimeZone::getTimeZone("UTC"));
    cal->clear();
    cal->set(Calendar::YEAR, 2024);
    cal->set(Calendar::MONTH, Calendar::JANUARY);
    cal->set(Calendar::DAY_OF_MONTH, 1);
    cal->set(Calendar::HOUR, 10);
    cal->set(Calendar::AM_PM, Calendar::PM);
    ASSERT_EQ(cal->get(Calendar::HOUR_OF_DAY), 22);
}

// millis -> fields -> millis round trip at a non-trivial instant.
TEST_F(CALENDAR, round_trip){
    auto cal = Calendar::getInstance(*TimeZone::getTimeZone("UTC"));
    cal->setTime(123456789000LL);
    ASSERT_EQ(cal->getTime(), 123456789000LL);
}

// ---- add() ----

// add(DAY_OF_WEEK, n) advances n days (1-day unit, Android semantics).
TEST_F(CALENDAR, add_day_of_week){
    auto cal = Calendar::getInstance(*TimeZone::getTimeZone("UTC"));
    cal->set(2024, 0, 1, 0, 0, 0); // Monday
    cal->add(Calendar::DAY_OF_WEEK, 1);
    ASSERT_EQ(cal->get(Calendar::DAY_OF_MONTH), 2);
    ASSERT_EQ(cal->get(Calendar::DAY_OF_WEEK), Calendar::TUESDAY);
}

// Add Rule 2: Jan 31 + 1 month -> Feb 29 (leap), not Mar 2.
TEST_F(CALENDAR, add_month_rule2){
    auto cal = Calendar::getInstance(*TimeZone::getTimeZone("UTC"));
    cal->set(2024, 0, 31, 0, 0, 0);
    cal->add(Calendar::MONTH, 1);
    ASSERT_EQ(cal->get(Calendar::MONTH), Calendar::FEBRUARY);
    ASSERT_EQ(cal->get(Calendar::DAY_OF_MONTH), 29);
    cal->set(2024, 2, 31, 0, 0, 0); // Mar 31
    cal->add(Calendar::MONTH, 1);
    ASSERT_EQ(cal->get(Calendar::MONTH), Calendar::APRIL);
    ASSERT_EQ(cal->get(Calendar::DAY_OF_MONTH), 30);
}

// Add Rule 2 with negative amount: Mar 31 - 1 month -> Feb 29.
TEST_F(CALENDAR, add_month_negative){
    auto cal = Calendar::getInstance(*TimeZone::getTimeZone("UTC"));
    cal->set(2024, 2, 31, 0, 0, 0);
    cal->add(Calendar::MONTH, -1);
    ASSERT_EQ(cal->get(Calendar::MONTH), Calendar::FEBRUARY);
    ASSERT_EQ(cal->get(Calendar::DAY_OF_MONTH), 29);
}

// Add Rule 2 for YEAR: Feb 29 + 1 year -> Feb 28 (non-leap target).
TEST_F(CALENDAR, add_year_rule2){
    auto cal = Calendar::getInstance(*TimeZone::getTimeZone("UTC"));
    cal->set(2024, 1, 29, 0, 0, 0);
    cal->add(Calendar::YEAR, 1);
    ASSERT_EQ(cal->get(Calendar::YEAR), 2025);
    ASSERT_EQ(cal->get(Calendar::MONTH), Calendar::FEBRUARY);
    ASSERT_EQ(cal->get(Calendar::DAY_OF_MONTH), 28);
}

// add across day boundaries (leap day).
TEST_F(CALENDAR, add_day_leap){
    auto cal = Calendar::getInstance(*TimeZone::getTimeZone("UTC"));
    cal->set(2024, 1, 28, 0, 0, 0);
    cal->add(Calendar::DAY_OF_MONTH, 1); // -> Feb 29
    ASSERT_EQ(cal->get(Calendar::DAY_OF_MONTH), 29);
    cal->add(Calendar::DAY_OF_MONTH, 1); // -> Mar 1
    ASSERT_EQ(cal->get(Calendar::MONTH), Calendar::MARCH);
    ASSERT_EQ(cal->get(Calendar::DAY_OF_MONTH), 1);
}

// add on time fields shifts the millis by the right amount.
TEST_F(CALENDAR, add_time_fields){
    auto cal = Calendar::getInstance(*TimeZone::getTimeZone("UTC"));
    cal->set(2024, 0, 1, 10, 30, 45);
    int64_t before = cal->getTime();
    cal->add(Calendar::HOUR_OF_DAY, 1);
    ASSERT_EQ(cal->getTime() - before, 3600 * 1000LL);
    cal->add(Calendar::MINUTE, 1);
    ASSERT_EQ(cal->get(Calendar::MINUTE), 31);
    cal->add(Calendar::SECOND, 1);
    ASSERT_EQ(cal->get(Calendar::SECOND), 46);
    cal->add(Calendar::MILLISECOND, 500);
    ASSERT_EQ(cal->get(Calendar::MILLISECOND), 500);
}

// add(WEEK_OF_YEAR, n) advances n weeks.
TEST_F(CALENDAR, add_week){
    auto cal = Calendar::getInstance(*TimeZone::getTimeZone("UTC"));
    cal->set(2024, 0, 1, 0, 0, 0);
    cal->add(Calendar::WEEK_OF_YEAR, 2);
    ASSERT_EQ(cal->get(Calendar::DAY_OF_MONTH), 15);
}

// ---- roll() ----

// roll(MONTH) keeps YEAR; Add Rule 2 clamps day.
TEST_F(CALENDAR, roll_month){
    auto cal = Calendar::getInstance(*TimeZone::getTimeZone("UTC"));
    cal->set(2024, 0, 15, 0, 0, 0);
    cal->roll(Calendar::MONTH, 1);
    ASSERT_EQ(cal->get(Calendar::YEAR), 2024);
    ASSERT_EQ(cal->get(Calendar::MONTH), Calendar::FEBRUARY);
    ASSERT_EQ(cal->get(Calendar::DAY_OF_MONTH), 15);
    cal->set(2024, 0, 31, 0, 0, 0);
    cal->roll(Calendar::MONTH, 1); // Jan 31 -> Feb 29 (clamped), year unchanged
    ASSERT_EQ(cal->get(Calendar::YEAR), 2024);
    ASSERT_EQ(cal->get(Calendar::MONTH), Calendar::FEBRUARY);
    ASSERT_EQ(cal->get(Calendar::DAY_OF_MONTH), 29);
}

// roll(HOUR_OF_DAY) wraps within the day, date unchanged.
TEST_F(CALENDAR, roll_hour){
    auto cal = Calendar::getInstance(*TimeZone::getTimeZone("UTC"));
    cal->set(2024, 0, 1, 10, 0, 0);
    cal->roll(Calendar::HOUR_OF_DAY, 5);
    ASSERT_EQ(cal->get(Calendar::HOUR_OF_DAY), 15);
    ASSERT_EQ(cal->get(Calendar::DAY_OF_MONTH), 1);
    cal->roll(Calendar::HOUR_OF_DAY, 12); // wraps 15 -> 3 next? wraps within 24
    ASSERT_EQ(cal->get(Calendar::DAY_OF_MONTH), 1); // date still unchanged
}

// roll(DAY_OF_MONTH) wraps within the month.
TEST_F(CALENDAR, roll_day_of_month){
    auto cal = Calendar::getInstance(*TimeZone::getTimeZone("UTC"));
    cal->set(2024, 0, 15, 0, 0, 0);
    cal->roll(Calendar::DAY_OF_MONTH, 1);
    ASSERT_EQ(cal->get(Calendar::DAY_OF_MONTH), 16);
    ASSERT_EQ(cal->get(Calendar::MONTH), Calendar::JANUARY);
}

// ---- limits ----

TEST_F(CALENDAR, actual_min_max){
    auto cal = Calendar::getInstance(*TimeZone::getTimeZone("UTC"));
    cal->set(2024, 1, 15); // Feb 2024 (leap)
    ASSERT_EQ(cal->getActualMaximum(Calendar::DAY_OF_MONTH), 29);
    ASSERT_EQ(cal->getActualMinimum(Calendar::DAY_OF_MONTH), 1);
    cal->set(2023, 1, 15); // Feb 2023
    ASSERT_EQ(cal->getActualMaximum(Calendar::DAY_OF_MONTH), 28);
    ASSERT_EQ(cal->getActualMaximum(Calendar::MONTH), Calendar::DECEMBER);
    ASSERT_EQ(cal->getActualMaximum(Calendar::HOUR_OF_DAY), 23);
    ASSERT_EQ(cal->getActualMaximum(Calendar::DAY_OF_WEEK), Calendar::SATURDAY);
}

// 2100 is NOT a leap year (divisible by 100 but not 400).
TEST_F(CALENDAR, non_leap_century){
    auto cal = Calendar::getInstance(*TimeZone::getTimeZone("UTC"));
    cal->set(2100, 1, 1);
    ASSERT_EQ(cal->getActualMaximum(Calendar::DAY_OF_MONTH), 28);
    ASSERT_FALSE(Calendar::isLeapYear(2100));
    ASSERT_FALSE(Calendar::isLeapYear(1900));
    ASSERT_TRUE(Calendar::isLeapYear(2000));
    ASSERT_TRUE(Calendar::isLeapYear(2024));
    ASSERT_EQ(Calendar::getDaysInMonth(2024, Calendar::FEBRUARY), 29);
    ASSERT_EQ(Calendar::getDaysInMonth(2023, Calendar::FEBRUARY), 28);
}

// ---- BC / extended range ----

// 1 BC (extended year 0) is before the epoch.
TEST_F(CALENDAR, bc_date){
    auto cal = Calendar::getInstance(*TimeZone::getTimeZone("UTC"));
    cal->clear();
    cal->set(Calendar::ERA, Calendar::BC);
    cal->set(Calendar::YEAR, 1);
    cal->set(Calendar::MONTH, Calendar::JANUARY);
    cal->set(Calendar::DAY_OF_MONTH, 1);
    ASSERT_EQ(cal->get(Calendar::ERA), Calendar::BC);
    ASSERT_LT(cal->getTime(), 0);
}

// Dates past the 2038 32-bit time_t boundary work (pure-integer, no libc).
TEST_F(CALENDAR, year_past_2038){
    auto cal = Calendar::getInstance(*TimeZone::getTimeZone("UTC"));
    cal->set(2040, 0, 1, 0, 0, 0);
    ASSERT_GT(cal->getTime(), 0);
    ASSERT_EQ(cal->get(Calendar::YEAR), 2040);
    cal->set(2099, 11, 31, 23, 59, 59);
    ASSERT_EQ(cal->get(Calendar::YEAR), 2099);
}

// ---- comparison / misc ----

TEST_F(CALENDAR, after_before){
    auto a = Calendar::getInstance(*TimeZone::getTimeZone("UTC"));
    auto b = Calendar::getInstance(*TimeZone::getTimeZone("UTC"));
    a->set(2024, 0, 1, 0, 0, 0);
    b->set(2024, 0, 2, 0, 0, 0);
    ASSERT_TRUE(b->after(*a));
    ASSERT_TRUE(a->before(*b));
    ASSERT_FALSE(a->after(*b));
}

TEST_F(CALENDAR, first_day_of_week){
    auto cal = Calendar::getInstance(*TimeZone::getTimeZone("UTC"));
    cal->setFirstDayOfWeek(Calendar::MONDAY);
    ASSERT_EQ(cal->getFirstDayOfWeek(), Calendar::MONDAY);
    cal->setMinimalDaysInFirstWeek(4);
    ASSERT_EQ(cal->getMinimalDaysInFirstWeek(), 4);
}

// isSet reflects the nextStamp fix (first set() must mark the field set).
TEST_F(CALENDAR, is_set_semantics){
    auto cal = Calendar::getInstance(*TimeZone::getTimeZone("UTC"));
    cal->clear();
    ASSERT_FALSE(cal->isSet(Calendar::YEAR));
    cal->set(Calendar::YEAR, 2024);
    ASSERT_TRUE(cal->isSet(Calendar::YEAR));
    cal->clear(Calendar::YEAR);
    ASSERT_FALSE(cal->isSet(Calendar::YEAR));
}

// ---- Buddhist calendar (BE = Gregorian + 543) ----

TEST_F(CALENDAR, buddhist_offset){
    BuddhistCalendar bc;
    bc.setTimeZone(*TimeZone::getTimeZone(0 * 1000));
    bc.set(2541, 0, 1, 0, 0, 0); // BE 2541-01-01 == AD 1998-01-01
    auto g = Calendar::getInstance(*TimeZone::getTimeZone("UTC"));
    g->set(1998, 0, 1, 0, 0, 0);
    ASSERT_EQ(bc.getTime(), g->getTime());
    ASSERT_EQ(bc.get(Calendar::YEAR), 2541);
    ASSERT_EQ(bc.get(Calendar::MONTH), Calendar::JANUARY);
    ASSERT_EQ(bc.get(Calendar::ERA), 0); // BE
    // Same weekday as the equivalent Gregorian date (1998-01-01 = Thursday).
    ASSERT_EQ(bc.get(Calendar::DAY_OF_WEEK), Calendar::THURSDAY);
}

// ---- Taiwan / Minguo calendar (Minguo = Gregorian - 1911) ----

TEST_F(CALENDAR, taiwan_minguo){
    TaiwanCalendar tc;
    tc.setTimeZone(*TimeZone::getTimeZone(0 * 1000));
    tc.set(113, 0, 1, 0, 0, 0); // Minguo 113-01-01 == AD 2024-01-01
    auto g = Calendar::getInstance(*TimeZone::getTimeZone("UTC"));
    g->set(2024, 0, 1, 0, 0, 0);
    ASSERT_EQ(tc.getTime(), g->getTime());
    ASSERT_EQ(tc.get(Calendar::YEAR), 113);
    ASSERT_EQ(tc.get(Calendar::ERA), 1); // MINGUO
    ASSERT_EQ(tc.get(Calendar::DAY_OF_WEEK), Calendar::MONDAY);
}

// ---- Coptic / Ethiopic (shared CECalendar, 13-month) ----

TEST_F(CALENDAR, coptic_month_lengths){
    CopticCalendar cc;
    cc.setTimeZone(*TimeZone::getTimeZone(0 * 1000));
    cc.set(1739, 12, 1, 0, 0, 0); // 13th month, leap year (1739 % 4 == 3)
    ASSERT_EQ(cc.getActualMaximum(Calendar::DAY_OF_MONTH), 6);
    cc.set(1737, 12, 1, 0, 0, 0); // 13th month, non-leap
    ASSERT_EQ(cc.getActualMaximum(Calendar::DAY_OF_MONTH), 5);
    cc.set(1737, 0, 1, 0, 0, 0);  // regular month
    ASSERT_EQ(cc.getActualMaximum(Calendar::DAY_OF_MONTH), 30);
}

TEST_F(CALENDAR, coptic_roundtrip){
    CopticCalendar cc;
    cc.setTimeZone(*TimeZone::getTimeZone(0 * 1000));
    cc.set(1737, 5, 15, 12, 30, 45);
    ASSERT_EQ(cc.get(Calendar::YEAR), 1737);
    ASSERT_EQ(cc.get(Calendar::MONTH), 5);
    ASSERT_EQ(cc.get(Calendar::DAY_OF_MONTH), 15);
    ASSERT_EQ(cc.get(Calendar::HOUR_OF_DAY), 12);
    ASSERT_EQ(cc.get(Calendar::MINUTE), 30);
}

TEST_F(CALENDAR, ethiopic_roundtrip){
    EthiopicCalendar ec;
    ec.setTimeZone(*TimeZone::getTimeZone(0 * 1000));
    ec.set(2015, 5, 15, 9, 0, 0);
    ASSERT_EQ(ec.get(Calendar::YEAR), 2015);
    ASSERT_EQ(ec.get(Calendar::MONTH), 5);
    ASSERT_EQ(ec.get(Calendar::DAY_OF_MONTH), 15);
}

// Coptic and Ethiopic differ only in epoch -> same nominal date gives different
// instants (epoch offset 1825029 vs 1723856).
TEST_F(CALENDAR, coptic_ethiopic_distinct_epoch){
    CopticCalendar cc; cc.setTimeZone(*TimeZone::getTimeZone(0 * 1000)); cc.set(1, 0, 1, 0, 0, 0);
    EthiopicCalendar ec; ec.setTimeZone(*TimeZone::getTimeZone(0 * 1000)); ec.set(1, 0, 1, 0, 0, 0);
    ASSERT_NE(cc.getTime(), ec.getTime());
}

// ---- Hebrew (lunisolar; molad + dehiyyot) ----

TEST_F(CALENDAR, hebrew_rosh_hashanah){
    HebrewCalendar hc; hc.setTimeZone(*TimeZone::getTimeZone(0 * 1000)); hc.set(5784, 0, 1, 0, 0, 0); // Tishri 1, 5784
    auto g = Calendar::getInstance(*TimeZone::getTimeZone("UTC")); g->set(2023, 8, 16, 0, 0, 0);    // == 2023-09-16 (Saturday)
    ASSERT_EQ(hc.getTime(), g->getTime());
    ASSERT_EQ(hc.get(Calendar::YEAR), 5784);
    ASSERT_EQ(hc.get(Calendar::DAY_OF_WEEK), Calendar::SATURDAY);
}

TEST_F(CALENDAR, hebrew_roundtrip){
    HebrewCalendar hc; hc.setTimeZone(*TimeZone::getTimeZone(0 * 1000)); hc.set(5784, 5, 15, 10, 30, 0);
    ASSERT_EQ(hc.get(Calendar::YEAR), 5784);
    ASSERT_EQ(hc.get(Calendar::MONTH), 5);
    ASSERT_EQ(hc.get(Calendar::DAY_OF_MONTH), 15);
    ASSERT_EQ(hc.get(Calendar::HOUR_OF_DAY), 10);
}

// ---- Persian (Solar Hijri / Birashk arithmetic) ----
// Note: CDROID uses the Birashk 2820-cycle arithmetic algorithm, NOT the
// astronomical Iranian calendar. They diverge by +/-1 day in some years
// (e.g. 1403: Birashk Nowruz = 2024-03-19, astronomical = 2024-03-20).

TEST_F(CALENDAR, persian_nowruz){
    PersianCalendar pc; pc.setTimeZone(*TimeZone::getTimeZone(0 * 1000)); pc.set(1403, 0, 1, 0, 0, 0); // Farvardin 1, 1403
    auto g = Calendar::getInstance(*TimeZone::getTimeZone("UTC")); g->set(2024, 2, 19, 0, 0, 0);    // Birashk: 2024-03-19
    ASSERT_EQ(pc.getTime(), g->getTime());
    ASSERT_EQ(pc.get(Calendar::YEAR), 1403);
    ASSERT_EQ(pc.get(Calendar::DAY_OF_WEEK), Calendar::TUESDAY);
}

TEST_F(CALENDAR, persian_roundtrip){
    PersianCalendar pc; pc.setTimeZone(*TimeZone::getTimeZone(0 * 1000)); pc.set(1403, 5, 15, 14, 30, 0);
    ASSERT_EQ(pc.get(Calendar::YEAR), 1403);
    ASSERT_EQ(pc.get(Calendar::MONTH), 5);
    ASSERT_EQ(pc.get(Calendar::DAY_OF_MONTH), 15);
    ASSERT_EQ(pc.get(Calendar::HOUR_OF_DAY), 14);
}

// ---- Islamic (tabular) ----

TEST_F(CALENDAR, islamic_roundtrip){
    IslamicCalendar ic;
    ic.setTimeZone(*TimeZone::getTimeZone(0 * 1000));
    ic.set(1446, 0, 1, 0, 0, 0); // Muharram 1, 1446
    ASSERT_EQ(ic.get(Calendar::YEAR), 1446);
    ASSERT_EQ(ic.get(Calendar::MONTH), 0);
    ASSERT_EQ(ic.get(Calendar::DAY_OF_MONTH), 1);
}

TEST_F(CALENDAR, islamic_month_lengths){
    IslamicCalendar ic;
    ic.setTimeZone(*TimeZone::getTimeZone(0 * 1000));
    ic.set(1446, 0, 1, 0, 0, 0);
    ASSERT_EQ(ic.getActualMaximum(Calendar::DAY_OF_MONTH), 30); // odd months 30
    ic.set(1446, 1, 1, 0, 0, 0);
    ASSERT_EQ(ic.getActualMaximum(Calendar::DAY_OF_MONTH), 29); // even months 29
}

// ---- Indian (Saka / Indian National Calendar) ----
// Saka year = Gregorian - 78; Chaitra 1 falls on Mar 22 (or Mar 21 in a leap year).

TEST_F(CALENDAR, indian_chaitra){
    IndianCalendar ic; ic.setTimeZone(*TimeZone::getTimeZone(0 * 1000)); ic.set(1946, 0, 1, 0, 0, 0); // Chaitra 1, Saka 1946
    auto g = Calendar::getInstance(*TimeZone::getTimeZone("UTC")); g->set(2024, 2, 21, 0, 0, 0);    // 2024-03-21 (leap-year shift)
    ASSERT_EQ(ic.getTime(), g->getTime());
    ASSERT_EQ(ic.get(Calendar::YEAR), 1946);
}

TEST_F(CALENDAR, indian_roundtrip){
    IndianCalendar ic; ic.setTimeZone(*TimeZone::getTimeZone(0 * 1000)); ic.set(1946, 5, 15, 10, 0, 0);
    ASSERT_EQ(ic.get(Calendar::YEAR), 1946);
    ASSERT_EQ(ic.get(Calendar::MONTH), 5);
    ASSERT_EQ(ic.get(Calendar::DAY_OF_MONTH), 15);
}

// ---- Japanese (imperial eras: Meiji=232..Reiwa=236) ----

TEST_F(CALENDAR, japanese_reiwa1){
    JapaneseCalendar jc; jc.setTimeZone(*TimeZone::getTimeZone(0 * 1000));
    jc.set(Calendar::ERA, 236);       // Reiwa
    jc.set(Calendar::YEAR, 1);
    jc.set(Calendar::MONTH, 4);       // May
    jc.set(Calendar::DAY_OF_MONTH, 1);
    jc.set(Calendar::HOUR_OF_DAY, 0); jc.set(Calendar::MINUTE, 0);
    jc.set(Calendar::SECOND, 0); jc.set(Calendar::MILLISECOND, 0);
    auto g = Calendar::getInstance(*TimeZone::getTimeZone("UTC")); g->set(2019, 4, 1, 0, 0, 0); // 2019-05-01
    ASSERT_EQ(jc.getTime(), g->getTime());
}

TEST_F(CALENDAR, japanese_showa1){
    JapaneseCalendar jc; jc.setTimeZone(*TimeZone::getTimeZone(0 * 1000));
    jc.set(Calendar::ERA, 234);       // Showa
    jc.set(Calendar::YEAR, 1);
    jc.set(Calendar::MONTH, 11);      // Dec
    jc.set(Calendar::DAY_OF_MONTH, 25);
    jc.set(Calendar::HOUR_OF_DAY, 0); jc.set(Calendar::MINUTE, 0);
    jc.set(Calendar::SECOND, 0); jc.set(Calendar::MILLISECOND, 0);
    auto g = Calendar::getInstance(*TimeZone::getTimeZone("UTC")); g->set(1926, 11, 25, 0, 0, 0); // 1926-12-25
    ASSERT_EQ(jc.getTime(), g->getTime());
}

TEST_F(CALENDAR, japanese_era_boundary){
    JapaneseCalendar jc; jc.setTimeZone(*TimeZone::getTimeZone(0 * 1000));
    auto g = Calendar::getInstance(*TimeZone::getTimeZone("UTC"));
    g->set(2019, 4, 1, 0, 0, 0);      // Reiwa day 1
    jc.setTime(g->getTime());
    ASSERT_EQ(jc.get(Calendar::ERA), 236);   // Reiwa
    ASSERT_EQ(jc.get(Calendar::YEAR), 1);
    g->set(2019, 3, 30, 0, 0, 0);     // day before -> still Heisei
    jc.setTime(g->getTime());
    ASSERT_EQ(jc.get(Calendar::ERA), 235);   // Heisei
    ASSERT_EQ(jc.get(Calendar::YEAR), 31);   // 2019 - 1989 + 1
}

// ===========================================================================
// TimeZone DST cases (Wave 5): transition-window field math that the
// field-form getOffset sign bug used to miss (stale offset through the
// ~2*|rawOffset| window after each switch in western zones).
// ===========================================================================
namespace {
int64_t utcMillisOf(int y, int mo /*1-12*/, int d, int h = 0, int mi = 0, int s = 0) {
    auto c = Calendar::getInstance(*TimeZone::getTimeZone("UTC"));
    c->set(y, mo - 1, d, h, mi, s);
    return c->getTimeInMillis();
}
}

class TIMEZONE_DST : public testing::Test {
public:
   virtual void SetUp(){}
   virtual void TearDown(){}
};

// libcore probe direction: wall - offset (not +). NY wall 10:00 on the
// spring-forward morning is EDT (-4h) -> 14:00Z; the buggy sign gave 15:00Z.
TEST_F(TIMEZONE_DST, ny_spring_forward_morning){
    TimeZone* ny = TimeZone::getTimeZone("America/New_York");
    ASSERT_EQ(ny->getOffset(1, 2026, 2, 8, 1, 10 * 3600000), -4 * 3600000);
    auto cal = Calendar::getInstance(*ny);
    cal->set(2026, 2, 8, 10, 0, 0);            // 2026-03-08 10:00 EDT
    ASSERT_EQ(cal->getTimeInMillis(), utcMillisOf(2026, 3, 8, 14, 0, 0));
}

// Berlin mirror: wall 00:30 on the switch day is still CET (+1h).
TEST_F(TIMEZONE_DST, berlin_last_half_hour_of_cet){
    TimeZone* ber = TimeZone::getTimeZone("Europe/Berlin");
    ASSERT_EQ(ber->getOffset(1, 2026, 2, 29, 1, 1800000), 1 * 3600000);
    auto cal = Calendar::getInstance(*ber);
    cal->set(2026, 2, 29, 0, 30, 0);
    ASSERT_EQ(cal->getTimeInMillis(), utcMillisOf(2026, 3, 28, 23, 30, 0));
}

// Fall back: NY wall 09:30 after the 2020-11-01 06:00Z switch is EST.
TEST_F(TIMEZONE_DST, ny_fall_back_morning){
    TimeZone* ny = TimeZone::getTimeZone("America/New_York");
    auto cal = Calendar::getInstance(*ny);
    cal->set(2020, 10, 1, 9, 30, 0);
    ASSERT_EQ(cal->getTimeInMillis(), utcMillisOf(2020, 11, 1, 14, 30, 0));
}

// add(DATE) keeps the wall clock and lands 23h later across spring forward.
TEST_F(TIMEZONE_DST, ny_add_day_across_spring_forward){
    TimeZone* ny = TimeZone::getTimeZone("America/New_York");
    auto cal = Calendar::getInstance(*ny);
    cal->set(2020, 2, 7, 12, 0, 0);            // Sat 12:00 EST
    const int64_t before = cal->getTimeInMillis();
    cal->add(Calendar::DAY_OF_MONTH, 1);       // Sun 13:00 EDT
    // java semantics: add() works on the instant -- 24h across spring
    // forward lands at 13:00 wall (the classic Calendar DST gotcha).
    ASSERT_EQ(cal->get(Calendar::HOUR_OF_DAY), 13);
    ASSERT_EQ(cal->getTimeInMillis() - before, 24 * 3600000LL);
}

// China's 1986-1991 DST: July 1988 walls run on +9.
TEST_F(TIMEZONE_DST, china_dst_1988){
    TimeZone* sh = TimeZone::getTimeZone("Asia/Shanghai");
    ASSERT_EQ(sh->getOffset(utcMillisOf(1988, 7, 1, 12)), 9 * 3600000);
    auto cal = Calendar::getInstance(*sh);
    cal->set(1988, 6, 1, 12, 0, 0);
    ASSERT_EQ(cal->getTimeInMillis(), utcMillisOf(1988, 7, 1, 3, 0, 0));
}

// inDaylightTime rides the TZif isdst flag now (exact historical states).
TEST_F(TIMEZONE_DST, in_daylight_time_exact){
    TimeZone* ny = TimeZone::getTimeZone("America/New_York");
    ASSERT_TRUE(ny->inDaylightTime(utcMillisOf(1944, 7, 1)));   // war EWT
    ASSERT_FALSE(ny->inDaylightTime(utcMillisOf(2020, 1, 15)));
    TimeZone* sh = TimeZone::getTimeZone("Asia/Shanghai");
    ASSERT_TRUE(sh->inDaylightTime(utcMillisOf(1988, 7, 1)));
    ASSERT_FALSE(sh->inDaylightTime(utcMillisOf(2026, 1, 1)));
}

// ---- locale week data (AOSP CalendarData via the i18n engine) ----

// week_data.json: en "1;1", de "2;4" (Mon/4), zh "1;1".
TEST_F(CALENDAR, week_data_by_locale){
    auto en = Calendar::getInstance(Locale("en", "US"));
    ASSERT_EQ(en->getFirstDayOfWeek(), Calendar::SUNDAY);
    ASSERT_EQ(en->getMinimalDaysInFirstWeek(), 1);
    auto de = Calendar::getInstance(Locale("de", "DE"));
    ASSERT_EQ(de->getFirstDayOfWeek(), Calendar::MONDAY);
    ASSERT_EQ(de->getMinimalDaysInFirstWeek(), 4);
    auto zh = Calendar::getInstance(Locale("zh", "CN"));
    ASSERT_EQ(zh->getFirstDayOfWeek(), Calendar::SUNDAY);
    ASSERT_EQ(zh->getMinimalDaysInFirstWeek(), 1);
}

// 2027-01-01 is a Friday: ISO weeks (de, Mon/4) place it in week 53 of 2026
// (AOSP GregorianCalendar.getWeekYear), US weeks (Sun/1) in week 1 of 2027.
TEST_F(CALENDAR, week_year_iso_vs_us){
    auto de = Calendar::getInstance(Locale("de", "DE"));
    de->set(2027, Calendar::JANUARY, 1, 12, 0, 0);
    ASSERT_EQ(de->get(Calendar::WEEK_OF_YEAR), 53);
    ASSERT_EQ(de->getWeekYear(), 2026);

    auto us = Calendar::getInstance(Locale("en", "US"));
    us->set(2027, Calendar::JANUARY, 1, 12, 0, 0);
    ASSERT_EQ(us->get(Calendar::WEEK_OF_YEAR), 1);
    ASSERT_EQ(us->getWeekYear(), 2027);
}

// Mid-year the week year equals the calendar year; a week year spans 52-54
// week rows (54 with US Sun/1 rules, e.g. 2028 starting Saturday + leap).
TEST_F(CALENDAR, weeks_in_week_year_range){
    auto us = Calendar::getInstance(Locale("en", "US"));
    for (int year = 2020; year <= 2030; year++) {
        us->set(year, Calendar::JULY, 1);
        const int weeks = us->getWeeksInWeekYear();
        ASSERT_TRUE(weeks >= 52 && weeks <= 54) << "year " << year << " weeks " << weeks;
        ASSERT_EQ(us->getWeekYear(), year);
    }
}

// SimpleDateFormat 'Y' formats the WEEK YEAR (AOSP subFormat), not 'y':
// 2027-01-01 is week-year 2026 under ISO weeks.
TEST_F(CALENDAR, pattern_Y_is_week_year){
    Calendar de = *Calendar::getInstance(Locale("de", "DE"));
    de.set(2027, Calendar::JANUARY, 1, 12, 0, 0);
    SimpleDateFormat weekYearFmt("YYYY", Locale("de", "DE"));
    ASSERT_EQ(weekYearFmt.format(de.getTimeInMillis()), "2026");
    SimpleDateFormat yearFmt("yyyy", Locale("de", "DE"));
    ASSERT_EQ(yearFmt.format(de.getTimeInMillis()), "2027");
}

// TimeZone API fills: observesDaylightTime (future-rule view) and the
// getDisplayName(Locale) overload (LONG, standard time).
TEST_F(TIMEZONE_DST, observes_and_display_name_overload){
    TimeZone* sh = TimeZone::getTimeZone("Asia/Shanghai");
    EXPECT_FALSE(sh->observesDaylightTime());   // no DST since 1991
    TimeZone* ny = TimeZone::getTimeZone("America/New_York");
    EXPECT_TRUE(ny->observesDaylightTime());
    EXPECT_EQ(ny->getDisplayName(Locale("en", "US")), "Eastern Standard Time");
}

// LocaleData relative-day words (CLDR field day, relative -1/0/+1) — the
// i18n.dat v2 RELATIVE_DAYS pool through I18nBridge.
TEST_F(CALENDAR, locale_data_relative_days){
    const LocaleData& en = LocaleData::get(Locale("en", "US"));
    ASSERT_EQ(en.yesterday, "yesterday");
    ASSERT_EQ(en.today, "today");
    ASSERT_EQ(en.tomorrow, "tomorrow");
    const LocaleData& zh = LocaleData::get(Locale("zh", "CN"));
    ASSERT_EQ(zh.yesterday, "昨天");
    ASSERT_EQ(zh.today, "今天");
    ASSERT_EQ(zh.tomorrow, "明天");
    const LocaleData& de = LocaleData::get(Locale("de", "DE"));
    ASSERT_EQ(de.yesterday, "gestern");
    ASSERT_EQ(de.tomorrow, "morgen");
}

// ---- SimpleTimeZone (java.util port: annual-rule DST zones) ----------------

TEST_F(TIMEZONE_DST, simpletimezone_us_classic_rule){
    // The classic US rule: first Sunday in April 2:00 (wall) -> last Sunday
    // in October 2:00 (wall), Eastern raw -5h, 1h savings.
    SimpleTimeZone us(-5 * 3600000, "US-Eastern-classic",
            Calendar::APRIL, 1, Calendar::SUNDAY, 2 * 3600000,
            Calendar::OCTOBER, -1, Calendar::SUNDAY, 2 * 3600000);
    ASSERT_TRUE(us.useDaylightTime());
    ASSERT_EQ(us.getDSTSavings(), 3600000);
    // 1990: first Sunday April = Apr 1 (start 2:00 EST = 07:00 UTC);
    // last Sunday October = Oct 28 (end 2:00 EDT wall = 06:00 UTC).
    ASSERT_EQ(us.getOffset(utcMillisOf(1990, 4, 1, 6, 59, 59)), -5 * 3600000);
    ASSERT_EQ(us.getOffset(utcMillisOf(1990, 4, 1, 7, 0, 0)),  -4 * 3600000);
    ASSERT_EQ(us.getOffset(utcMillisOf(1990, 10, 28, 5, 59, 59)), -4 * 3600000);
    ASSERT_EQ(us.getOffset(utcMillisOf(1990, 10, 28, 6, 0, 0)),  -5 * 3600000);
    // Mid-summer and mid-winter.
    ASSERT_EQ(us.getOffset(utcMillisOf(1990, 7, 1, 12)), -4 * 3600000);
    ASSERT_EQ(us.getOffset(utcMillisOf(1990, 1, 15, 12)), -5 * 3600000);
}

TEST_F(TIMEZONE_DST, simpletimezone_southern_wrap){
    // Southern hemisphere: the DST window crosses the year boundary.
    SimpleTimeZone au(10 * 3600000, "AU-classic",
            Calendar::OCTOBER, -1, Calendar::SUNDAY, 2 * 3600000,
            Calendar::MARCH, -1, Calendar::SUNDAY, 2 * 3600000);
    ASSERT_TRUE(au.useDaylightTime());
    // January is inside the wrap-around window (start Oct, end Mar).
    ASSERT_EQ(au.getOffset(utcMillisOf(1990, 1, 15, 12)), 11 * 3600000);
    // June is outside.
    ASSERT_EQ(au.getOffset(utcMillisOf(1990, 6, 15, 12)), 10 * 3600000);
}

TEST_F(TIMEZONE_DST, simpletimezone_has_same_rules){
    SimpleTimeZone a(-5 * 3600000, "A", Calendar::APRIL, 1, Calendar::SUNDAY, 7200000,
            Calendar::OCTOBER, -1, Calendar::SUNDAY, 7200000);
    SimpleTimeZone b(-5 * 3600000, "B", Calendar::APRIL, 1, Calendar::SUNDAY, 7200000,
            Calendar::OCTOBER, -1, Calendar::SUNDAY, 7200000);
    SimpleTimeZone c(-6 * 3600000, "C", Calendar::APRIL, 1, Calendar::SUNDAY, 7200000,
            Calendar::OCTOBER, -1, Calendar::SUNDAY, 7200000);
    ASSERT_TRUE(a.hasSameRules(b));
    ASSERT_FALSE(a.hasSameRules(c));
}

// ---- Locale ISO3 + BCP-47 extensions ----------------------------------------

TEST_F(CALENDAR, locale_iso3){
    ASSERT_EQ(Locale("en", "US").getISO3Language(), "eng");
    ASSERT_EQ(Locale("zh", "CN").getISO3Language(), "zho");
    ASSERT_EQ(Locale("de", "DE").getISO3Language(), "deu");
    ASSERT_EQ(Locale("en", "US").getISO3Country(), "USA");
    ASSERT_EQ(Locale("zh", "CN").getISO3Country(), "CHN");
    ASSERT_EQ(Locale("xx", "ZZ").getISO3Country(), "");   // unknown: empty, no throw
}

TEST_F(CALENDAR, locale_bcp47_extensions){
    const Locale l = Locale::forLanguageTag("en-US-u-ca-buddhist-x-foo");
    ASSERT_EQ(l.getExtension('u'), "ca-buddhist");
    ASSERT_EQ(l.getExtension('x'), "foo");
    ASSERT_EQ(l.getExtensionKeys(), "ux");
    ASSERT_EQ(l.toLanguageTag(), "en-US-u-ca-buddhist-x-foo");   // round-trip
    ASSERT_EQ(Locale::forLanguageTag("en-US").getExtension('u'), "");
}

// ---- P7: x-lvariant, ISO3 modern codes + passthrough, ±2 words ------------

TEST_F(CALENDAR, locale_x_lvariant_parse){
    // AOSP Locale.java:1926-1932: the lvariant tail becomes the VARIANT.
    const Locale l = Locale::forLanguageTag("en-US-x-lvariant-POSIX");
    ASSERT_EQ(l.getVariant(), "POSIX");
    ASSERT_EQ(l.getExtension('x'), "");
    ASSERT_EQ(l.toString(), "en_US_POSIX");
    // Subtags before lvariant stay as the x extension.
    const Locale d = Locale::forLanguageTag("de-POSIX-x-URP-lvariant-Abc-Def");
    ASSERT_EQ(d.getVariant(), "POSIX_ABC_DEF");
    ASSERT_EQ(d.getExtension('x'), "urp");
}

TEST_F(CALENDAR, locale_x_lvariant_round_trip){
    // Non-conforming variant subtags ride x-lvariant on the way out
    // (LanguageTag.makeVariant): th_TH_THP -> "th-TH-x-lvariant-thp".
    const Locale th("th", "TH", "THP");
    ASSERT_EQ(th.toLanguageTag(), "th-TH-x-lvariant-thp");
    const Locale back = Locale::forLanguageTag("th-TH-x-lvariant-thp");
    ASSERT_EQ(back.getVariant(), "THP");
}

TEST_F(CALENDAR, locale_extension_lowercase){
    // AOSP canonicalizes extension content to lower case on both edges.
    const Locale l = Locale::forLanguageTag("en-US-u-CA-Buddhist");
    ASSERT_EQ(l.getExtension('u'), "ca-buddhist");
    ASSERT_EQ(l.toLanguageTag(), "en-US-u-ca-buddhist");
}

TEST_F(CALENDAR, locale_iso3_modern_codes){
    ASSERT_EQ(Locale("he", "IL").getISO3Language(), "heb");
    ASSERT_EQ(Locale("id", "ID").getISO3Language(), "ind");
    ASSERT_EQ(Locale("", "TA").getISO3Country(), "TAA");
}

TEST_F(CALENDAR, locale_iso3_passthrough){
    // 3-letter language / 3-digit UN M49 region return unchanged (AOSP).
    ASSERT_EQ(Locale("ceb", "").getISO3Language(), "ceb");
    ASSERT_EQ(Locale("en", "419").getISO3Country(), "419");
}

TEST_F(CALENDAR, locale_relative_days_pm2){
    const LocaleData& zh = LocaleData::get(Locale("zh", "CN"));
    ASSERT_EQ(zh.beforeYesterday, "前天");
    ASSERT_EQ(zh.afterTomorrow, "后天");
    const LocaleData& en = LocaleData::get(Locale("en", "US"));
    ASSERT_EQ(en.beforeYesterday, "");   // numeric-only: falls to "2 days ago"
    ASSERT_EQ(en.afterTomorrow, "");
}

TEST_F(TIMEZONE_DST, simpletimezone_start_rule_after){
    // The ojluni:436 boolean variant: after=true is "Sun>=15".
    SimpleTimeZone z(-6 * 3600000, "after-true");
    z.setStartRule(Calendar::NOVEMBER, 15, Calendar::SUNDAY, 2 * 3600000, true);
    z.setEndRule(Calendar::MARCH, -1, Calendar::SUNDAY, 2 * 3600000);
    // First Sunday on/after Nov 15 1990 = Nov 18; 2:00 wall at -6h = 8:00 UTC.
    ASSERT_EQ(z.getOffset(utcMillisOf(1990, 11, 18, 7, 59, 59)), -6 * 3600000);
    ASSERT_EQ(z.getOffset(utcMillisOf(1990, 11, 18, 8, 0, 0)), -5 * 3600000);
}

// ---- -u- per-key parsing (RFC 6067 / AOSP getUnicodeLocaleType family) ----

TEST_F(CALENDAR, locale_unicode_extension_per_key){
    const Locale th = Locale::forLanguageTag("th-TH-u-ca-buddhist-nu-thai");
    ASSERT_EQ(th.getUnicodeLocaleType("ca"), "buddhist");
    ASSERT_EQ(th.getUnicodeLocaleType("nu"), "thai");
    ASSERT_EQ(th.getUnicodeLocaleType("hc"), "");          // absent key
    ASSERT_EQ(th.getExtension('u'), "ca-buddhist-nu-thai"); // canonical run
    const auto keys = th.getUnicodeLocaleKeys();
    ASSERT_EQ(keys.size(), 2u);
    ASSERT_EQ(keys[0], "ca");   // sorted by key, AOSP emission order
    ASSERT_EQ(keys[1], "nu");
}

TEST_F(CALENDAR, locale_unicode_extension_attributes_and_multisubtag){
    // Bare subtags ahead of the first key are attributes; a key may carry a
    // multi-subtag type ("islamic-civil").
    const Locale l = Locale::forLanguageTag("ar-u-islam-ca-islamic-civil");
    ASSERT_EQ(l.getUnicodeLocaleType("ca"), "islamic-civil");
    const auto attrs = l.getUnicodeLocaleAttributes();
    ASSERT_EQ(attrs.size(), 1u);
    ASSERT_EQ(attrs[0], "islam");
    ASSERT_EQ(l.toLanguageTag(), "ar-u-islam-ca-islamic-civil");   // round-trip
}

TEST_F(CALENDAR, locale_unicode_extension_case_and_no_u){
    // Extension content lower-cases on both edges; a locale without -u-
    // reports empty across the whole family.
    const Locale c = Locale::forLanguageTag("th-TH-u-CA-Buddhist");
    ASSERT_EQ(c.getUnicodeLocaleType("ca"), "buddhist");
    ASSERT_EQ(c.getExtension('u'), "ca-buddhist");
    const Locale plain = Locale::forLanguageTag("en-US");
    ASSERT_EQ(plain.getUnicodeLocaleType("ca"), "");
    ASSERT_TRUE(plain.getUnicodeLocaleKeys().empty());
    ASSERT_TRUE(plain.getUnicodeLocaleAttributes().empty());
}
