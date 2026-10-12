#ifndef CDROID_CONTENT_LOCALEDATA_H
#define CDROID_CONTENT_LOCALEDATA_H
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

class LocaleData {
public:
    LocaleData() = default;

    /* libcore fills these from ICU CalendarData; absent engine data falls
       back to the java.util defaults (SUNDAY / 1). */
    int firstDayOfWeek = 1;          // Calendar.SUNDAY .. Calendar.SATURDAY
    int minimalDaysInFirstWeek = 1;  // 1..7

    /* libcore LocaleData's relative-day words (CLDR field day, relative
       -1/0/+1); empty when the engine has no row for the locale chain. */
    std::string yesterday;
    std::string today;
    std::string tomorrow;

    /* libcore LocaleData.get(Locale) — one cached instance per locale. */
    static const LocaleData& get(const Locale& locale);
};

} // namespace cdroid
#endif // CDROID_CONTENT_LOCALEDATA_H
