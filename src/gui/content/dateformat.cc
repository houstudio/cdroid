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
#include <content/dateformat.h>
#include <core/timezone.h>
#include <cctype>
#include <content/simpledateformat.h>
#include <content/Locale.h>
#include <cstring>
#include <stdexcept>

// Locale-dependent hour cycle and hour+minute pattern pools come from the
// i18n engine; these includes stay inside the library.
#include <content/i18nbridge.h>
#include <content/i18n/data_resource.h>
#include <content/i18n/str_util.h>

namespace cdroid {

// ---- android.text.format.DateFormat statics ----

// The locale's default hour cycle, straight from the DEFAULT_HOUR pool
// ('H' = 24-hour, 'h' = 12-hour).
static bool localePrefers24Hour(const Locale& locale) {
    std::shared_ptr<const I18nBridge::LocaleResource> localeResource =
            I18nBridge::obtainLocaleResource(locale);
    if (!localeResource) return false;
    char* defaultHour = localeResource->resource.GetString(i18n::DataResourceType::DEFAULT_HOUR);
    return defaultHour && std::strlen(defaultHour) >= 1 && defaultHour[0] == 'H';
}

// Hour+minute pattern from the i18n time-pattern pool: index 0 = 12-hour
// ("h:mm a"), index 1 = 24-hour ("H:mm"); both already localized.
static std::string localeHourMinutePattern(const Locale& locale, bool hour12) {
    std::shared_ptr<const I18nBridge::LocaleResource> localeResource =
            I18nBridge::obtainLocaleResource(locale);
    if (!localeResource) return std::string();
    char* timePatterns = localeResource->resource.GetString(i18n::DataResourceType::GREGORIAN_TIME_PATTERNS);
    if (timePatterns == nullptr || std::strlen(timePatterns) == 0) return std::string();
    return i18n::Parse(timePatterns, hour12 ? 0 : 1);
}

bool DateFormat::is24HourFormat(Context* context) {
    // AOSP consults Settings.System.TIME_12_24 first; CDROID has no settings
    // store, so the locale's natural hour cycle is the answer (the context's
    // resources locale once per-Context config lookups grow, default for now).
    (void)context;
    return localePrefers24Hour(Locale::getDefault());
    return false; // en default hour cycle is 12-hour
}

bool DateFormat::hasSeconds(const std::string& inFormat) {
    return inFormat.find('s') != std::string::npos
        || inFormat.find('S') != std::string::npos;
}

bool DateFormat::hasDesignator(const std::string& inFormat, char designator) {
    const size_t length = inFormat.length();

    bool insideQuote = false;
    for (size_t i = 0; i < length; i++) {
        const char c = inFormat[i];
        if (c == QUOTE) {
            insideQuote = !insideQuote;
        } else if (!insideQuote) {
            if (c == designator) {
                return true;
            }
        }
    }

    return false;
}

bool DateFormat::is24HourLocale(const Locale& locale) {
    // AOSP caches one (locale, result) pair behind sLocaleLock; CDROID's UI is
    // single-threaded, so the plain statics below carry the same behavior.
    static Locale cachedLocale;
    static bool cachedResult = false;
    static bool cacheValid = false;
    if (cacheValid && cachedLocale == locale) {
        return cachedResult;
    }

    const bool is24Hour = [&]() {
        // java.text.DateFormat.getTimeInstance(LONG, locale); AOSP down-casts
        // to SimpleDateFormat and inspects the pattern for 'H'.
        DateFormat* natural = getTimeInstance(LONG, locale);
        SimpleDateFormat* sdf = dynamic_cast<SimpleDateFormat*>(natural);
        bool result = false;
        if (sdf != nullptr) {
            result = hasDesignator(sdf->toPattern(), 'H');
        }
        delete natural;
        return result;
    }();

    cachedLocale = locale;
    cachedResult = is24Hour;
    cacheValid = true;
    return is24Hour;
}

std::array<char, 3> DateFormat::getDateFormatOrder(const std::string& pattern) {
    std::array<char, 3> result = { '\0', '\0', '\0' };
    int resultIndex = 0;
    bool sawDay = false;
    bool sawMonth = false;
    bool sawYear = false;

    const size_t length = pattern.length();
    for (size_t i = 0; i < length; ++i) {
        const char ch = pattern[i];
        if (ch == 'd' || ch == 'L' || ch == 'M' || ch == 'y') {
            if (ch == 'd' && !sawDay) {
                result[resultIndex++] = 'd';
                sawDay = true;
            } else if ((ch == 'L' || ch == 'M') && !sawMonth) {
                result[resultIndex++] = 'M';
                sawMonth = true;
            } else if ((ch == 'y') && !sawYear) {
                result[resultIndex++] = 'y';
                sawYear = true;
            }
        } else if (ch == 'G') {
            // Ignore the era specifier, if present.
        } else if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z')) {
            throw std::invalid_argument("Bad pattern character '" + std::string(1, ch)
                    + "' in " + pattern);
        } else if (ch == '\'') {
            if (i < length - 1 && pattern[i + 1] == '\'') {
                ++i;
            } else {
                const size_t close = pattern.find('\'', i + 1);
                if (close == std::string::npos) {
                    throw std::invalid_argument("Bad quoting in " + pattern);
                }
                i = close;
                ++i;
            }
        } else {
            // Ignore spaces and punctuation.
        }
    }
    return result;
}

std::string DateFormat::format(const std::string& inFormat, Calendar& inCalendar) {
    SimpleDateFormat formatter(inFormat, Locale::getDefault());
    // AOSP android.text.format.DateFormat.format(CharSequence, Calendar):
    // the formatter adopts the calendar's time zone.
    formatter.setTimeZone(inCalendar.getTimeZone());
    return formatter.format(inCalendar.getTimeInMillis());
}

// ---- DTPG-lite pattern surgery helpers (quoted-literal aware) ----

// Locate the first unquoted run of `field` letters. Returns false when the
// pattern never uses the field.
static bool findFieldRun(const std::string& pattern, char field,
                         size_t& start, size_t& end) {
    bool quoted = false;
    for (size_t i = 0; i < pattern.size(); ++i) {
        const char c = pattern[i];
        if (c == '\'') { quoted = !quoted; continue; }
        if (quoted || c != field) continue;
        start = i;
        end = i;
        while (end < pattern.size() && pattern[end] == field) ++end;
        return true;
    }
    return false;
}

// Remove the field's run plus the separator binding it to the right neighbor
// (", " joins and CJK markers like 年/日 alike — a suffix marker travels with
// its field), then trim ASCII join separators left dangling at the ends
// (multi-byte markers such as a surviving 月 are NOT joins — keep them).
// "EEEE, MMMM d, y" -y-> "EEEE, MMMM d"; "y年M月d日" -y-> "M月d日";
// "y年M月d日" -d-> "y年M月"; "d MMMM y" -d -> "MMMM y".
static void stripFieldToken(std::string& pattern, char field) {
    size_t rs, re;
    if (!findFieldRun(pattern, field, rs, re)) return;
    // Extend over the right separator run (non-ASCII bytes are all >= 0x80,
    // so multibyte markers count as separators).
    size_t rend = re;
    while (rend < pattern.size() && !std::isalpha((unsigned char)pattern[rend])) ++rend;
    pattern.erase(rs, rend - rs);
    // Trim dangling ASCII joins only (commas, spaces, slashes), stopping at
    // field letters, quoted literals and any multi-byte character.
    const auto asciiJoin = [](char c) {
        const unsigned char u = (unsigned char)c;
        return u < 0x80 && !std::isalpha(u) && c != '\'';
    };
    size_t b = 0, e = pattern.size();
    while (b < e && asciiJoin(pattern[b])) ++b;
    while (e > b && asciiJoin(pattern[e - 1])) --e;
    if (b > 0 || e < pattern.size()) pattern = pattern.substr(b, e - b);
}

// The pattern's own run for the field ("yyyy" / "y"), for year-only
// skeletons like DatePicker's "y".
static std::string extractFieldRun(const std::string& pattern, char field) {
    size_t rs, re;
    if (findFieldRun(pattern, field, rs, re)) return pattern.substr(rs, re - rs);
    return std::string(1, field);
}

// Match a name field's width to the skeleton (name forms only: 3 = short,
// 4 = wide, 5 = narrow; a numeric month stays numeric — zh "M月d日" IS the
// abbreviated month — so widening only happens between name forms).
static void setFieldRunWidth(std::string& pattern, char field, int width) {
    if (width < 3) return;
    size_t rs, re;
    if (!findFieldRun(pattern, field, rs, re)) return;
    if (re - rs < 3) return;   // numeric form: keep the locale's choice
    pattern.replace(rs, re - rs, width, field);
}

std::string DateFormat::getBestDateTimePattern(const Locale& locale, const std::string& skeleton) {
    // DTPG-lite: map the skeleton's field requests onto the engine pools —
    // GREGORIAN_FULL_MEDIUM_SHORT_PATTERN holds the locale-ordered combined
    // patterns [full(with weekday), medium, short]; GREGORIAN_DATE_PATTERNS
    // carries the ICU available-formats subset ([0]="EMMMd" through
    // [7]="MMMM d, y"); the hour-minute pool carries the localized time
    // pattern. ICU's real DTPG would per-field best-match; this subset covers
    // the DateUtils skeletons plus the picker skeletons ("y", "EMMMd",
    // "MMMMy", "hm"/"Hm").
    std::shared_ptr<const I18nBridge::LocaleResource> localeResource =
            I18nBridge::obtainLocaleResource(locale);
    if (!localeResource) return skeleton;
    const i18n::DataResource& resource = localeResource->resource;
    char* fms = resource.GetString(i18n::DataResourceType::GREGORIAN_FULL_MEDIUM_SHORT_PATTERN);
    if (fms == nullptr || std::strlen(fms) == 0) return skeleton;
    char* datePatterns = resource.GetString(i18n::DataResourceType::GREGORIAN_DATE_PATTERNS);
    const auto slot = [&](int index, const std::string& fallback) -> std::string {
        return (datePatterns != nullptr && std::strlen(datePatterns) > 0)
                ? i18n::Parse(datePatterns, index) : fallback;
    };

    // Field census of the skeleton (longest run per letter; skeletons carry
    // no quoted literals).
    const auto runLen = [&](char c) {
        int best = 0, cur = 0;
        for (const char ch : skeleton) {
            cur = (ch == c) ? cur + 1 : 0;
            if (cur > best) best = cur;
        }
        return best;
    };
    const auto has = [&](char c) { return skeleton.find(c) != std::string::npos; };
    const int ew = runLen('E');
    const int mw = std::max(runLen('M'), runLen('L'));
    const bool wantWeekday = ew > 0;
    const bool wantYear    = has('y');
    const bool wantDay     = has('d');
    const bool wantTime    = has('h') || has('H') || has('j') || has('K') || has('k');
    const bool abbrevMonth = mw == 3;
    const bool wideMonth   = mw >= 4;
    const bool numeric     = mw > 0 && mw <= 2;

    // Date part: the closest available format in the locale's own field
    // order, stripped down to the requested fields.
    std::string datePart;
    if (!wantWeekday && mw == 0 && !wantDay) {
        // Year-only skeleton ("y"): the locale's year run out of medium.
        datePart = extractFieldRun(i18n::Parse(fms, 1), 'y');
    } else if (wantWeekday && !wantYear && abbrevMonth && wantDay) {
        datePart = slot(0, i18n::Parse(fms, 0));   // "EMMMd" available format
    } else if (wantWeekday && wantYear && abbrevMonth) {
        datePart = slot(2, i18n::Parse(fms, 0));   // "EEE, MMM d, y"
    } else if (wantWeekday) {
        datePart = i18n::Parse(fms, 0);            // full: weekday + wide month + y
        if (!wantYear) stripFieldToken(datePart, 'y');
    } else if (abbrevMonth && wantDay && !wantYear) {
        datePart = slot(1, i18n::Parse(fms, 1));   // "MMMd" available format
        // (medium can be numeric in some locales, e.g. de "dd.MM.y", so the
        // named-month slot is preferred when the year is not requested)
    } else if (wideMonth) {
        // "MMMM d, y" slot (date-patterns[7]) — the full/medium/short pool
        // only carries abbreviated months below its weekday-full slot.
        datePart = slot(7, i18n::Parse(fms, 1));
        if (!wantYear) stripFieldToken(datePart, 'y');
        if (!wantDay) stripFieldToken(datePart, 'd');
    } else if (numeric) {
        datePart = i18n::Parse(fms, 2);
        if (!wantYear) stripFieldToken(datePart, 'y');
        if (!wantDay) stripFieldToken(datePart, 'd');
    } else {
        datePart = i18n::Parse(fms, 1);
        if (!wantYear) stripFieldToken(datePart, 'y');
        if (!wantDay) stripFieldToken(datePart, 'd');
    }

    // Name-field widths follow the skeleton ("EEEEE"/"MMMMM" stay narrow
    // name forms; a 1-3 E skeleton normalizes to the short form's 3).
    if (wantWeekday) setFieldRunWidth(datePart, 'E', std::max(ew, 3));
    if (mw >= 3) setFieldRunWidth(datePart, 'M', mw);

    if (!wantTime) return datePart;

    // Time part: 'j' resolves by the locale's natural hour cycle; an explicit
    // h/H skeleton forces it (AOSP DateTimeFormat semantics).
    bool hour12;
    if (has('H')) hour12 = false;
    else if (has('h')) hour12 = true;
    else hour12 = !localePrefers24Hour(locale);
    const std::string timePart = localeHourMinutePattern(locale, hour12);

    // A time-only skeleton (no date fields requested at all) maps to the bare
    // time pattern, like ICU's DTPG ("hm" → "h:mm a", not a glued date-time).
    const bool wantAnyDateField = wantWeekday || wantYear || has('M') || has('d')
            || has('L') || has('E');
    if (!wantAnyDateField) return timePart;

    // ICU joins date and time through the locale's {1}/{0} glue; the engine
    // pool has no glue slot, so the common ", " join stands in (a DTPG-gap
    // simplification, fine for the subset).
    return datePart + ", " + timePart;
}

} // namespace cdroid

namespace cdroid{

DateFormat::DateFormat() {
    // AOSP leaves the calendar null until the concrete formatter initializes
    // it; CDROID always formats through a calendar, so create the default
    // one up front (SimpleDateFormat keeps it unless replaced).
    calendar = Calendar::getInstance();
}

std::string DateFormat::format(int64_t dateMillis) {
    std::string toAppendTo;
    format(dateMillis, toAppendTo);
    return toAppendTo;
}

Calendar& DateFormat::getCalendar() const { return *calendar; }

void DateFormat::setCalendar(std::unique_ptr<Calendar> newCalendar) {
    if (newCalendar) calendar = std::move(newCalendar);
}

void DateFormat::setLenient(bool lenient) { calendar->setLenient(lenient); }
bool DateFormat::isLenient() const { return calendar->isLenient(); }
void DateFormat::setTimeZone(const TimeZone& zone) { calendar->setTimeZone(zone); }
const TimeZone& DateFormat::getTimeZone() const { return calendar->getTimeZone(); }

bool DateFormat::operator==(const DateFormat& that) const {
    /* AOSP compares zones via TimeZone.equals (id-based). */
    return getTimeZone().getID() == that.getTimeZone().getID()
           && isLenient() == that.isLenient();
}

// AOSP private get(timeStyle, dateStyle, flags, loc): flags bit0 = time
// requested, bit1 = date requested; the other half becomes -1 and the
// requested halves must be 0..3.
static DateFormat* get(int timeStyle, int dateStyle, int flags, const Locale& loc) {
    if ((flags & 1) != 0) {
        if (timeStyle < 0 || timeStyle > 3) {
            throw std::invalid_argument("Illegal time style " + std::to_string(timeStyle));
        }
    } else {
        timeStyle = -1;
    }
    if ((flags & 2) != 0) {
        if (dateStyle < 0 || dateStyle > 3) {
            throw std::invalid_argument("Illegal date style " + std::to_string(dateStyle));
        }
    } else {
        dateStyle = -1;
    }
    return new SimpleDateFormat(timeStyle, dateStyle, loc);
}

DateFormat* DateFormat::getTimeInstance() {
    return get(DEFAULT, 0, 1, Locale::getDefault());
}

DateFormat* DateFormat::getTimeInstance(int style) {
    return get(style, 0, 1, Locale::getDefault());
}

DateFormat* DateFormat::getTimeInstance(int style, const Locale& aLocale) {
    return get(style, 0, 1, aLocale);
}

DateFormat* DateFormat::getDateInstance() {
    return get(0, DEFAULT, 2, Locale::getDefault());
}

DateFormat* DateFormat::getDateInstance(int style) {
    return get(0, style, 2, Locale::getDefault());
}

DateFormat* DateFormat::getDateInstance(int style, const Locale& aLocale) {
    return get(0, style, 2, aLocale);
}

DateFormat* DateFormat::getDateTimeInstance() {
    return get(DEFAULT, DEFAULT, 3, Locale::getDefault());
}

DateFormat* DateFormat::getDateTimeInstance(int dateStyle, int timeStyle) {
    return get(timeStyle, dateStyle, 3, Locale::getDefault());
}

DateFormat* DateFormat::getDateTimeInstance(int dateStyle, int timeStyle, const Locale& aLocale) {
    return get(timeStyle, dateStyle, 3, aLocale);
}

}//endof namespace
