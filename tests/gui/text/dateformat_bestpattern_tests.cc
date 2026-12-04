#include <gtest/gtest.h>
#include <cdroid.h>
#include <content/dateformat.h>
#include <content/Locale.h>

// DateFormat::getBestDateTimePattern (DTPG-lite) — expectations pinned to the
// i18n engine pools (resource/date-patterns.json, full-medium-short-pattern.json,
// time-patterns.json), which mirror the CLDR available formats. The picker
// skeletons ("y", "EMMMd", "MMMMy") and DeskClock's "EEEE, MMMM d" ride the
// same path as the DateUtils skeletons.

class BESTPATTERN:public testing::Test{
   public:
   virtual void SetUp(){}
   virtual void TearDown(){}
};

// Year-only skeleton: the locale's own year run out of the medium pattern.
TEST_F(BESTPATTERN, year_only_skeleton){
    EXPECT_EQ(DateFormat::getBestDateTimePattern(Locale("en", "US"), "y"), "y");
    EXPECT_EQ(DateFormat::getBestDateTimePattern(Locale("de", "DE"), "y"), "y");
}

// DatePicker's header skeleton — the "EMMMd" available format, exact slot.
TEST_F(BESTPATTERN, emmmmd_skeleton){
    EXPECT_EQ(DateFormat::getBestDateTimePattern(Locale("en", "US"), "EMMMd"), "EEE, MMM d");
    EXPECT_EQ(DateFormat::getBestDateTimePattern(Locale("de", "DE"), "EMMMd"), "EEE, d. MMM");
    EXPECT_EQ(DateFormat::getBestDateTimePattern(Locale("zh", "CN"), "EMMMd"), "M月d日EEE");
}

// SimpleMonthView's header skeleton — "MMMM d, y" minus the day token.
TEST_F(BESTPATTERN, mmmmy_skeleton){
    EXPECT_EQ(DateFormat::getBestDateTimePattern(Locale("en", "US"), "MMMMy"), "MMMM y");
    EXPECT_EQ(DateFormat::getBestDateTimePattern(Locale("de", "DE"), "MMMMy"), "MMMM y");
    EXPECT_EQ(DateFormat::getBestDateTimePattern(Locale("zh", "CN"), "MMMMy"), "y年M月");
}

// DeskClock's full_wday_month_day_no_year skeleton drops the year from the
// locale's full pattern (it used to leak in).
TEST_F(BESTPATTERN, weekday_full_no_year){
    EXPECT_EQ(DateFormat::getBestDateTimePattern(Locale("en", "US"), "EEEE, MMMM d"), "EEEE, MMMM d");
    EXPECT_EQ(DateFormat::getBestDateTimePattern(Locale("de", "DE"), "EEEE, MMMM d"), "EEEE, d. MMMM");
}

// DateUtils numeric date without a year strips the year out of the short
// pattern ("M/d/yy" -> "M/d"), with it the slot passes through.
TEST_F(BESTPATTERN, numeric_short_strips_year){
    EXPECT_EQ(DateFormat::getBestDateTimePattern(Locale("en", "US"), "Md"), "M/d");
    EXPECT_EQ(DateFormat::getBestDateTimePattern(Locale("en", "US"), "yMd"), "M/d/yy");
    EXPECT_EQ(DateFormat::getBestDateTimePattern(Locale("de", "DE"), "Md"), "dd.MM");
}

// The "MMMd" available format carries the named month even where the locale's
// medium pattern is numeric (de "dd.MM.y").
TEST_F(BESTPATTERN, month_day_abbrev){
    EXPECT_EQ(DateFormat::getBestDateTimePattern(Locale("en", "US"), "MMMd"), "MMM d");
    EXPECT_EQ(DateFormat::getBestDateTimePattern(Locale("de", "DE"), "MMMd"), "d. MMM");
}

// Time-only skeletons come from the hour+minute pools (TextClock/pickers).
// (en-US "Hm" IS "HH:mm" — CLDR en-US overrides bare en's "H:mm"; verified
// against ICU's DateTimePatternGenerator, not a divergence.)
TEST_F(BESTPATTERN, time_only){
    EXPECT_EQ(DateFormat::getBestDateTimePattern(Locale("en", "US"), "hm"), "h:mm a");
    EXPECT_EQ(DateFormat::getBestDateTimePattern(Locale("en", "US"), "Hm"), "HH:mm");
    EXPECT_EQ(DateFormat::getBestDateTimePattern(Locale("de", "DE"), "Hm"), "HH:mm");
    EXPECT_EQ(DateFormat::getBestDateTimePattern(Locale("zh", "CN"), "hm"), "ah:mm");
    EXPECT_EQ(DateFormat::getBestDateTimePattern(Locale("zh", "CN"), "Hm"), "HH:mm");
}
