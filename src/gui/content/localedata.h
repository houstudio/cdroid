#ifndef CDROID_CONTENT_LOCALEDATA_H
#define CDROID_CONTENT_LOCALEDATA_H
#include <core/cdroidefs.h>
/*
 * Port of libcore.icu.LocaleData — the hidden per-locale data facade java.util
 * reads (Calendar's week definition, number/date symbols). The vendored i18n
 * engine stays behind I18nBridge: consumers only ever see this class, the way
 * java.util never touches ICU directly (and core/ never touches the engine).
 *
 * Subset: the week definition (firstDayOfWeek / minimalDaysInFirstWeek). The
 * remaining libcore fields (amPm, month/weekday names, separators...) are
 * still served through DateFormatSymbols / DecimalFormatSymbols and migrate
 * here as consumers need them.
 */
#include <content/Locale.h>

namespace cdroid {

class CDROID_PUBLIC_API LocaleData {
public:
    /* libcore fills these from ICU CalendarData; absent engine data falls
       back to the java.util defaults (SUNDAY / 1). */
    int firstDayOfWeek = 1;          // Calendar.SUNDAY .. Calendar.SATURDAY
    int minimalDaysInFirstWeek = 1;  // 1..7

    /* libcore LocaleData's relative-day words (CLDR field day, relative
       -2/-1/0/+1/+2); the ±2 slots are a CDROID superset (empty for
       numeric-only locales like English); all empty when the engine has no
       row for the locale chain. */
    std::string beforeYesterday;
    std::string yesterday;
    std::string today;
    std::string tomorrow;
    std::string afterTomorrow;

    /* libcore LocaleData's currency fields (symbol + ISO 4217 code); empty
       when the engine has no row for the locale chain. */
    std::string currencySymbol;
    std::string internationalCurrencySymbol;

    /* MeasureFormat WIDE duration words ("1 hour" en) — a method rather than
       a field because the word is plural-dependent (AOSP widgets reach
       android.icu.MeasureFormat directly; CDROID routes everything through
       this facade). Empty when the engine pool has no row. */
    std::string measureUnitWide(int value, const char* unit) const;

    /* The CLDR unit-list join between formatted measures (AOSP
       formatMeasures' list pattern) — see I18nBridge::measureJoin. */
    std::string measureJoin(size_t index, size_t count) const;

    /* libcore LocaleData.get(Locale) — one cached instance per locale. */
    static const LocaleData& get(const Locale& locale);

private:
    LocaleData() = default;
    Locale mLocale;   // the key this cached entry was built for
};

} // namespace cdroid
#endif // CDROID_CONTENT_LOCALEDATA_H
