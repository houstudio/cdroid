#ifndef CDROID_CORE_I18NBRIDGE_H
#define CDROID_CORE_I18NBRIDGE_H
/*
 * CDROID-owned adapter between cdroid::Locale (the java.util.Locale port —
 * the API face) and the vendored OHOS i18n engine's LocaleInfo. The i18n/
 * tree stays untouched: every Android-shaped entry point converts through
 * here instead of teaching the engine about cdroid::Locale.
 *
 * The conversion is a BCP-47 round-trip: Locale::toLanguageTag() →
 * LocaleInfo::ForLanguageTag(). Extensions ("-u-ca-…") ride along in the tag
 * and are parsed by ForLanguageTag (GetExtension) even though cdroid::Locale
 * itself drops them — the bridge preserves more than the Locale keeps.
 */
#include <string>
#include <gui_features.h>

#include <content/Locale.h>
#include <content/i18n/locale_info.h>

namespace cdroid {

class Context;   // setDataResource takes it by pointer

class I18nBridge {
public:
    static i18n::LocaleInfo toLocaleInfo(const Locale& locale);

    // Locale separators straight out of the CLDR number-format data, as UTF-8
    // strings (NOT char: CLDR separators can be multi-byte — ar decimal "٫"
    // U+066B, fr grouping U+202F narrow no-break space). Derived through the
    // engine's own Format() output so the vendored code needs no new getters.
    // Empty when the engine has no data for the locale (caller keeps default).
    static std::string decimalSeparator(const Locale& locale);
    static std::string groupingSeparator(const Locale& locale);

    // Native display names (self display — the name in the locale's own
    // language: zh-Hans-CN → "中文" / "中华人民共和国"), from the i18n.dat
    // LANGUAGES_DISPLAY/TERRITORIES_DISPLAY slots mined out of the glibc
    // locale database. Empty when no entry (caller falls back to codes).
    static std::string languageDisplayName(const Locale& locale);
    static std::string regionDisplayName(const Locale& locale);

    // MeasureFormat SHORT duration units ("2 days" en / "2 j" fr /
    // "2 дн." ru) via the engine's MEASURE_FORMAT_PATTERN table (values mined
    // from ICU — scripts/extract_measure_units.cc). Empty when the locale or
    // unit is not in the table (caller keeps its own words).
    static std::string measureUnitShort(const Locale& locale, int value, const char* unit);

    // Week definition (CLDR weekData: 1=Sunday..7=Saturday first day, and the
    // minimal-days-in-first-week rule) for a locale, through the engine's
    // WeekInfo. False when the engine has no data or the values are out of
    // range (caller keeps its own defaults). Consumers stay engine-agnostic.
    static bool weekDataFor(const Locale& locale, int& firstDayOfWeek, int& minimalDaysInFirstWeek);

    // CLDR percent affixes split out of the NUMBER_FORMAT percent pattern
    // ("#,##0%" → suffix "%"; de "#,##0 %" → suffix narrow-nbsp+"%";
    // prefix-percent locales keep theirs ahead of the digits). Empty on both
    // when the engine has no data (the caller formats bare digits).
    static void percentAffixes(const Locale& locale, std::string& prefix, std::string& suffix);

    // CLDR relative-day words (±2/±1/0, LONG width) from the RELATIVE_DAYS
    // pool (relative-days.json, ICU-mined; the ±2 slots may be empty —
    // numeric-only locales). False when the engine has no row for the locale
    // chain (caller keeps its own words).
    static bool relativeDaysFor(const Locale& locale, std::string& beforeYesterday,
            std::string& yesterday, std::string& today, std::string& tomorrow,
            std::string& afterTomorrow);

    // Currency rows from the CURRENCY pool (currency.json): the ISO 4217
    // code, the symbol and the CLDR currency pattern ("¤#,##0.00" /
    // "#,##0.00 ¤"). False when the engine has no row for the locale chain.
    static bool currencyFor(const Locale& locale, std::string& code,
            std::string& symbol, std::string& pattern);

    // The currency pattern's literal affixes with the currency sign
    // substituted by the symbol (en "$" ahead of the digits, de "€" behind
    // with U+00A0, tr "₺" ahead). Empty on both when there is no data.
    static void currencyAffixes(const Locale& locale, std::string& prefix, std::string& suffix);

    // MeasureFormat WIDE duration words ("1 hour" en / «1 час» ru) — empty
    // outside the mined locale set (the engine would silently serve the
    // default-locale words under the requesting locale's plural rules).
    static std::string measureUnitWide(const Locale& locale, int value, const char* unit);

    // The CLDR unit-list join between measure #index and #index+1 of count
    // (AOSP formatMeasures' list pattern): fr ", "/" et ", ru " ", zh "",
    // en ", ". Empty string for the last position; empty COVERAGE for
    // unmined languages pairs with the caller's words-fallback.
    static std::string measureJoin(const Locale& locale, size_t index, size_t count);

    // Engine bootstrap, the TimeZone::setDataResource shape: load the raw
    // i18n.dat resource through the Context into a bridge-owned,
    // process-lifetime buffer (DataResource::SetData keeps the pointer — no
    // engine-side copy) and hand it to the engine. Same-resource re-feeds
    // (an Android-host activity recreate re-running the bootstrap) are
    // no-ops; a missing resource falls back to the ./i18n.dat sidecar inside
    // the engine. The only i18n entry non-format layers get.
    static void setDataResource(Context* context, int resId);
};

} // namespace cdroid
#endif // CDROID_CORE_I18NBRIDGE_H
