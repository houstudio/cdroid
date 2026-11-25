/*********************************************************************************
 * Copyright (C) [2019] [houzh@msn.com]
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
 *********************************************************************************/
#ifndef __DATE_UTILS_H__
#define __DATE_UTILS_H__
#include <core/cdroidefs.h>
#include <string>
#include <cstdint>

namespace cdroid{

class Context;
class Calendar;

// Port of android.text.format.DateUtils (the in-tree subset): the elapsed-time
// and date-time format helpers plus the FORMAT_* vocabulary. formatDateRange
// and getRelativeTimeSpanString are ported (dateutils.cc carries the @hide
// bridge helpers: the DateUtilsBridge skeleton port line-for-line, the ICU
// DateIntervalFormat/RelativeDateTimeFormatter formatting approximated
// through the engine's pattern pools — see the section notes there).
/* android.text.format.DateUtils is a class of static members (DateUtils.java);
 * kept as a class, not a namespace, for port fidelity. */
class CDROID_PUBLIC_API DateUtils{
public:

// ---- millis constants (AOSP verbatim) --------------------------------------
static constexpr int64_t SECOND_IN_MILLIS = 1000;
static constexpr int64_t MINUTE_IN_MILLIS = SECOND_IN_MILLIS * 60;
static constexpr int64_t HOUR_IN_MILLIS   = MINUTE_IN_MILLIS * 60;
static constexpr int64_t DAY_IN_MILLIS    = HOUR_IN_MILLIS * 24;
static constexpr int64_t WEEK_IN_MILLIS   = DAY_IN_MILLIS * 7;
static constexpr int64_t YEAR_IN_MILLIS   = WEEK_IN_MILLIS * 52;

// ---- FORMAT_* flags (AOSP verbatim) ----------------------------------------
enum {
    FORMAT_SHOW_TIME       = 0x00001,
    FORMAT_SHOW_WEEKDAY    = 0x00002,
    FORMAT_SHOW_YEAR       = 0x00004,
    FORMAT_NO_YEAR         = 0x00008,
    FORMAT_SHOW_DATE       = 0x00010,
    FORMAT_NO_MONTH_DAY    = 0x00020,
    FORMAT_12HOUR          = 0x00040,
    FORMAT_24HOUR          = 0x00080,
    FORMAT_CAP_AMPM        = 0x00100,
    FORMAT_NO_NOON         = 0x00200,
    FORMAT_CAP_NOON        = 0x00400,
    FORMAT_NO_MIDNIGHT     = 0x00800,
    FORMAT_CAP_MIDNIGHT    = 0x01000,
    FORMAT_UTC             = 0x02000,
    FORMAT_ABBREV_TIME     = 0x04000,
    FORMAT_ABBREV_WEEKDAY  = 0x08000,
    FORMAT_ABBREV_MONTH    = 0x10000,
    FORMAT_NUMERIC_DATE    = 0x20000,
    FORMAT_ABBREV_RELATIVE = 0x40000,
    FORMAT_ABBREV_ALL      = 0x80000,
    // Convenience combos (AOSP DateUtils.java:110-113).
    FORMAT_CAP_NOON_MIDNIGHT = FORMAT_CAP_NOON | FORMAT_CAP_MIDNIGHT,
    FORMAT_NO_NOON_MIDNIGHT  = FORMAT_NO_NOON | FORMAT_NO_MIDNIGHT,
};

// ---- pattern-string constants (AOSP DateUtils.java:79-92, public API) -----
// Historical strftime-style patterns; kept for signature parity — CDROID's
// own paths resolve patterns via getBestDateTimePattern instead.
static constexpr const char* ABBREV_MONTH_FORMAT    = "%b";
static constexpr const char* ABBREV_WEEKDAY_FORMAT  = "%a";
static constexpr const char* HOUR_MINUTE_24         = "%H:%M";
static constexpr const char* MONTH_DAY_FORMAT       = "%-d";
static constexpr const char* MONTH_FORMAT           = "%B";
static constexpr const char* NUMERIC_MONTH_FORMAT   = "%m";
static constexpr const char* WEEKDAY_FORMAT         = "%A";
static constexpr const char* YEAR_FORMAT            = "%Y";
static constexpr const char* YEAR_FORMAT_TWO_DIGITS = "%g";

// ---- LENGTH_* selector for the name getters (AOSP verbatim) ----------------
enum {
    LENGTH_LONG     = 10,
    LENGTH_MEDIUM   = 20,
    LENGTH_SHORT    = 30,
    LENGTH_SHORTER  = 40,
    LENGTH_SHORTEST = 50,
};

// ---- name getters (AOSP :206/:234/:251, data from DateFormatSymbols) -------
static std::string getDayOfWeekString(int dayOfWeek, int abbrev);
static std::string getAMPMString(int ampm);
static std::string getMonthString(int month, int abbrev);

// ---- elapsed time (AOSP formatElapsedTime) ---------------------------------
// Formats like "MM:SS" / "H:MM:SS" suited to the current locale. `recycle`
// mirrors AOSP's StringBuilder recycle (null → fresh string).
static std::string formatElapsedTime(int64_t elapsedSeconds);
static std::string formatElapsedTime(std::string* recycle, int64_t elapsedSeconds);

// ---- duration (AOSP formatDuration, @hide) ---------------------------------
// "4 minutes" / "1 second": only the largest meaningful unit, seconds up to
// hours. LENGTH_LONG/SHORT/SHORTEST select the ICU MeasureFormat
// WIDE/SHORT/NARROW widths (en-US unit table — see dateutils.cc note).
static std::string formatDuration(int64_t millis);
static std::string formatDuration(int64_t millis, int abbrev);

// ---- same-day (AOSP formatSameDayTime) --------------------------------------
// Time if `then` is on the same day as `now`, date otherwise. dateStyle/
// timeStyle are java.text.DateFormat Style constants (DateFormat::FULL..).
static std::string formatSameDayTime(int64_t then, int64_t now, int dateStyle, int timeStyle);

// ---- relative time (AOSP getRelativeTimeSpanString / getRelativeDateTimeString)
// "42 minutes ago" / "In 42 minutes" / "yesterday" / "today" / "tomorrow".
// The per-locale word tables are the en-US CLDR set (ICU RelativeDateTimeFormatter
// stand-in — see dateutils.cc); FORMAT_ABBREV_RELATIVE selects the short units.
static std::string getRelativeTimeSpanString(int64_t startTime);
static std::string getRelativeTimeSpanString(int64_t time, int64_t now, int64_t minResolution);
static std::string getRelativeTimeSpanString(int64_t time, int64_t now, int64_t minResolution,
        int flags);
/* AOSP getRelativeTimeSpanString(Context, long, boolean withPreposition)
 * (DateUtils.java:812): formats the instant and, when asked, wraps it in the
 * localized "at {time}" / "on {date}" preposition phrasing. */
static std::string getRelativeTimeSpanString(Context* c, int64_t millis,
        bool withPreposition);
// "[relative time/date], [time]": "3 min. ago, 10:15 AM" / "yesterday, 12:20 PM".
static std::string getRelativeDateTimeString(Context* c, int64_t time, int64_t minResolution,
        int64_t transitionResolution, int flags);

// ---- date range (AOSP formatDateRange) --------------------------------------
// "Oct 9", "3:00 – 4:00 PM", "Oct 28 – Nov 3, 2007" — the ICU interval merge
// is the prefix/suffix-strip approximation (see dateutils.cc). The
// java.util.Formatter-append overloads are not ported (string returns).
static std::string formatDateRange(Context* context, int64_t startMillis, int64_t endMillis,
        int flags);
// The olsonId is accepted for signature parity; CDROID has no TimeZone class,
// so the default zone is used regardless.
static std::string formatDateRange(Context* context, int64_t startMillis, int64_t endMillis,
        int flags, const std::string& timeZone);

// ---- day check (AOSP isToday) -----------------------------------------------
static bool isToday(int64_t when);

// ---- date-time (AOSP formatDateTime = same-millis range path) --------------
// flags→skeleton (DateUtilsBridge.toSkeleton) → getBestDateTimePattern →
// SimpleDateFormat. Only flags valid for a single instant apply (noon/midnight
// special-casing is range machinery and not reachable here).
static std::string formatDateTime(Context* context, int64_t millis, int flags);

}; // class DateUtils
}//namespace
#endif/*__DATE_UTILS_H__*/
