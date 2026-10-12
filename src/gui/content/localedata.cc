#include <content/localedata.h>
#include <content/i18nbridge.h>
#include <mutex>
#include <unordered_map>

namespace cdroid {

const LocaleData& LocaleData::get(const Locale& locale) {
    static std::mutex sMutex;
    static std::unordered_map<std::string, LocaleData> sCache;
    const std::string tag = locale.toLanguageTag();
    {
        std::lock_guard<std::mutex> lock(sMutex);
        const auto it = sCache.find(tag);
        if (it != sCache.end()) return it->second;
    }
    // Engine data through the adapter only (the vendored i18n/ tree stays
    // untouched); a miss keeps the java.util defaults.
    LocaleData data;
    if (!I18nBridge::weekDataFor(locale, data.firstDayOfWeek, data.minimalDaysInFirstWeek)) {
        data.firstDayOfWeek = 1;
        data.minimalDaysInFirstWeek = 1;
    }
    I18nBridge::relativeDaysFor(locale, data.yesterday, data.today, data.tomorrow);
    std::lock_guard<std::mutex> lock(sMutex);
    return sCache.emplace(tag, std::move(data)).first->second;
}

} // namespace cdroid
