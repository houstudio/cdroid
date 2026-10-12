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

/*
 * Ported to C++ for CDROID from java.util.Locale (ojluni / android-36).
 * See core/Locale.h for the ported-scope notes.
 */
#include <content/Locale.h>
#include <gui_features.h>
#include <content/i18nbridge.h>

#include <algorithm>
#include <cctype>
#include <clocale>
#include <locale>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <vector>

namespace cdroid {

namespace {

std::string toLower(const std::string& s) {
    std::string out = s;
    std::transform(out.begin(), out.end(), out.begin(),
                   [](unsigned char c) { return (char)std::tolower(c); });
    return out;
}

std::string toUpper(const std::string& s) {
    std::string out = s;
    std::transform(out.begin(), out.end(), out.begin(),
                   [](unsigned char c) { return (char)std::toupper(c); });
    return out;
}

bool isAlpha(const std::string& s, size_t len) {
    if (s.size() != len) return false;
    for (char c : s) if (!std::isalpha((unsigned char)c)) return false;
    return true;
}

bool isAlphaNum(const std::string& s, size_t len) {
    if (s.size() != len) return false;
    for (char c : s) if (!std::isalnum((unsigned char)c)) return false;
    return true;
}

bool isDigits(const std::string& s, size_t len) {
    if (s.size() != len) return false;
    for (char c : s) if (!std::isdigit((unsigned char)c)) return false;
    return true;
}

// "hant" → "Hant" (ISO-15924 title case).
std::string titleCase(const std::string& s) {
    std::string out = toLower(s);
    if (!out.empty()) out[0] = (char)std::toupper((unsigned char)out[0]);
    return out;
}

} // anonymous namespace

// ---- well-known constants (Java: Locale.<name>) ---------------------------
const Locale Locale::ROOT;
const Locale Locale::ENGLISH("en");
const Locale Locale::FRENCH("fr");
const Locale Locale::GERMAN("de");
const Locale Locale::ITALIAN("it");
const Locale Locale::JAPANESE("ja");
const Locale Locale::KOREAN("ko");
const Locale Locale::CHINESE("zh");
const Locale Locale::SIMPLIFIED_CHINESE = Locale::forLanguageTag("zh-Hans-CN");
const Locale Locale::TRADITIONAL_CHINESE = Locale::forLanguageTag("zh-Hant-TW");
const Locale Locale::FRANCE("fr", "FR");
const Locale Locale::GERMANY("de", "DE");
const Locale Locale::ITALY("it", "IT");
const Locale Locale::JAPAN("ja", "JP");
const Locale Locale::KOREA("ko", "KR");
const Locale Locale::CHINA = Locale::SIMPLIFIED_CHINESE;
const Locale Locale::PRC = Locale::SIMPLIFIED_CHINESE;
const Locale Locale::TAIWAN = Locale::TRADITIONAL_CHINESE;
const Locale Locale::UK("en", "GB");
const Locale Locale::US("en", "US");
const Locale Locale::CANADA("en", "CA");
const Locale Locale::CANADA_FRENCH("fr", "CA");

// ---- constructors ----------------------------------------------------------
Locale::Locale() = default;

Locale::Locale(const std::string& language) {
    // Java normalizes case on construction (lower-case language, upper-case
    // country/variant); script is left to forLanguageTag().
    mLanguage = toLower(language);
}

Locale::Locale(const std::string& language, const std::string& country)
    : Locale(language) {
    mCountry = toUpper(country);
}

Locale::Locale(const std::string& language, const std::string& country, const std::string& variant)
    : Locale(language, country) {
    mVariant = toUpper(variant);
}

// ---- default (process-wide, Java: user.language / user.region) -------------
namespace {
// AOSP ojluni Locale.initDefault() reads the host's default locale from
// user.language/user.country properties. CDROID runs on Linux hosts, where
// the same information is available from, in priority order:
//   1. The process's C++ global locale — std::locale::global(...) — whose
//      name() carries the POSIX spec ("zh_CN.UTF-8").
//   2. The C library's locale state — what setlocale(LC_ALL, "") /
//      setlocale(LC_ALL, spec) left in place (queried, never set here).
//   3. The POSIX locale environment, glibc precedence
//      LC_ALL > LC_MESSAGES > LANG, values like "zh_CN.UTF-8" or "en-US".
// A stock process configures neither (both read "C"), so the environment
// decides — the previous behavior. Anything unparseable ("C", "POSIX",
// empty) at a given tier falls through to the next; en_US is the final
// fallback, like ojluni.
// Parses the language[_TERRITORY] part; returns false when the spec carries
// no usable locale.
bool localeFromPosixSpec(std::string s, Locale* out) {
    // glibc composite form (categories differing):
    // "LC_CTYPE=en_US.UTF-8;LC_NUMERIC=C;..." — take the LC_CTYPE piece.
    if (s.find(';') != std::string::npos) {
        const size_t ct = s.find("LC_CTYPE=");
        if (ct == std::string::npos) return false;
        s = s.substr(ct + strlen("LC_CTYPE="));
        const size_t semi = s.find(';');
        if (semi != std::string::npos) s.resize(semi);
    }
    // Strip codeset ("zh_CN.UTF-8") and modifier ("zh_CN.UTF-8@pinyin").
    const size_t dot = s.find('.');
    if (dot != std::string::npos) s.resize(dot);
    const size_t at = s.find('@');
    if (at != std::string::npos) s.resize(at);

    // "C"/"POSIX"/empty carry no language; so does a bare codeset like
    // "C.UTF-8" once stripped.
    if (s.empty() || s == "C" || s == "POSIX") return false;

    // BCP-47 dash form ("en-US") goes through forLanguageTag; the POSIX
    // underscore form ("zh_CN") splits here.
    if (s.find('-') != std::string::npos) {
        *out = Locale::forLanguageTag(s);
        return true;
    }
    const size_t us = s.find('_');
    if (us == std::string::npos) {
        *out = Locale(s);
        return true;
    }
    const std::string language = s.substr(0, us);
    const std::string country  = s.substr(us + 1);
    if (country.empty()) {
        *out = Locale(language);
    } else {
        *out = Locale(language, country);
    }
    return true;
}

Locale initDefaultFromHostEnv() {
    // 1. C++ global locale (std::locale::global); "*" = unnamed combination.
    {
        const std::string name = std::locale().name();
        Locale fromCxx;
        if (name != "*" && localeFromPosixSpec(name, &fromCxx)) {
            return fromCxx;
        }
    }
    // 2. The C library's current locale state (set by the host/app via
    //    setlocale; a stock process answers "C").
    {
        const char* cl = setlocale(LC_ALL, nullptr);
        Locale fromC;
        if (cl != nullptr && localeFromPosixSpec(cl, &fromC)) {
            return fromC;
        }
    }
    // 3. Environment.
    for (const char* name : {"LC_ALL", "LC_MESSAGES", "LANG"}) {
        const char* v = std::getenv(name);
        if (v && *v) {
            Locale fromEnv;
            if (localeFromPosixSpec(v, &fromEnv)) {
                return fromEnv;
            }
        }
    }
    return Locale("en", "US");
}

// One shared default behind a mutex (getDefault/setDefault must observe the
// same slot; ojluni keeps a per-Category static).
Locale& defaultLocaleSlot() {
    static Locale sDefault = initDefaultFromHostEnv();
    return sDefault;
}
std::mutex& defaultLocaleLock() {
    static std::mutex sLock;
    return sLock;
}
} // anonymous namespace

Locale Locale::getDefault() {
    std::lock_guard<std::mutex> lock(defaultLocaleLock());
    return defaultLocaleSlot();
}

void Locale::setDefault(const Locale& locale) {
    std::lock_guard<std::mutex> lock(defaultLocaleLock());
    defaultLocaleSlot() = locale;
}

// ---- BCP-47 -----------------------------------------------------------------
Locale Locale::forLanguageTag(const std::string& tag) {
    // Split on '-'; classify subtags the way the well-formed subset demands:
    //   language: first subtag, 2-3 alpha (singletons/extensions are skipped —
    //             unicode extensions are not ported, see header)
    //   script:   4 alpha
    //   region:   2 alpha or 3 digit
    //   variant:  5-8 alnum or (4 alnum after a well-formed subtag), '_'-joined
    Locale out;
    std::vector<std::string> subtags;
    std::string cur;
    for (char c : tag) {
        if (c == '-') { subtags.push_back(cur); cur.clear(); }
        else cur.push_back(c);
    }
    subtags.push_back(cur);

    bool haveLanguage = false, haveScript = false, haveRegion = false;
    std::string variant;
    for (size_t i = 0; i < subtags.size(); i++) {
        const std::string& sub = subtags[i];
        if (sub.empty()) continue;
        // Singleton subtags introduce BCP-47 extensions / private use —
        // captured with their subtag runs and round-tripped by toLanguageTag
        // ("en-US-u-ca-buddhist" keeps getExtension('u') == "ca-buddhist").
        // AOSP canonicalizes extension content to lower case on both edges
        // (Locale.java:1825 via LanguageTag.canonicalizeExtension).
        // The x-private-use form carries the legacy-variant convention
        // (Locale.java:1926-1932): "en-US-x-lvariant-POSIX" turns the
        // lvariant tail into the VARIANT and only subtags before it stay as
        // the x extension ("de-POSIX-x-URP-lvariant-Abc-Def" -> variant
        // POSIX_ABC_DEF, getExtension('x') == "urp") — the shape Java itself
        // emits when serializing variant locales.
        if (sub.size() == 1) {
            const char singleton = static_cast<char>(std::tolower(static_cast<unsigned char>(sub[0])));
            std::vector<std::string> runSubtags;
            while (i + 1 < subtags.size() && subtags[i + 1].size() > 1) {
                ++i;
                runSubtags.push_back(toLower(subtags[i]));
            }
            std::string run;
            if (singleton == 'u') {
                // RFC 6067 grammar, the AOSP LanguageTag.parseUnicodeExtension
                // walk: subtags ahead of the first 2-char key are ATTRIBUTES;
                // each 2-char key takes the following 3-8 char subtags as its
                // type (multi-subtag types keep the '-' join). The canonical
                // run (attributes in source order, then keywords by key) goes
                // into mExtensions; the parsed view rides the two members.
                bool haveKey = false;
                std::string currentKey;
                for (const std::string& s : runSubtags) {
                    if (s.size() == 2) {
                        currentKey = s;
                        out.mUnicodeKeywords[s];   // last key wins on repeats
                        haveKey = true;
                    } else if (haveKey) {
                        std::string& v = out.mUnicodeKeywords[currentKey];
                        v = v.empty() ? s : v + "-" + s;
                    } else {
                        out.mUnicodeAttributes.push_back(s);
                    }
                }
                for (const auto& e : out.mUnicodeAttributes) {
                    if (!run.empty()) run += '-';
                    run += e;
                }
                for (const auto& e : out.mUnicodeKeywords) {
                    if (!run.empty()) run += '-';
                    run += e.first;
                    if (!e.second.empty()) { run += '-'; run += e.second; }
                }
                if (!run.empty()) {
                    bool replaced = false;
                    for (auto& e : out.mExtensions) {
                        if (e.first == 'u') { e.second = run; replaced = true; break; }
                    }
                    if (!replaced) out.mExtensions.emplace_back('u', run);
                }
                continue;
            }
            if (singleton == 'x') {
                // Split at the (case-insensitive) "lvariant" subtag.
                size_t lv = 0;
                for (size_t j = 0; j < runSubtags.size(); j++) {
                    if (runSubtags[j] == "lvariant") { lv = j + 1; break; }
                }
                if (lv > 0) {
                    for (size_t j = lv; j < runSubtags.size(); j++) {
                        if (!variant.empty()) variant += "_";
                        variant += toUpper(runSubtags[j]);
                    }
                    runSubtags.resize(lv - 1);   // before-lvariant prefix
                }
            }
            for (const auto& s : runSubtags) {
                if (!run.empty()) run += '-';
                run += s;
            }
            if (!run.empty()) {
                bool replaced = false;
                for (auto& e : out.mExtensions) {
                    if (e.first == singleton) { e.second = run; replaced = true; break; }
                }
                if (!replaced) out.mExtensions.emplace_back(singleton, run);
            }
            continue;
        }
        if (!haveLanguage) {
            if (isAlpha(sub, 2) || isAlpha(sub, 3)) {
                const std::string lang = toLower(sub);
                if (lang != "und") out.mLanguage = lang;
                haveLanguage = true;
            }
            continue;
        }
        if (!haveScript && isAlpha(sub, 4)) {
            out.mScript = titleCase(sub);
            haveScript = true;
            continue;
        }
        if (!haveRegion && (isAlpha(sub, 2) || isDigits(sub, 3))) {
            // 2 alpha = ISO-3166, 3 digits = UN M49; both upper-case.
            out.mCountry = toUpper(sub);
            haveRegion = true;
            continue;
        }
        if ((sub.size() >= 5 && sub.size() <= 8 && isAlphaNum(sub, sub.size()))
                || (sub.size() == 4 && std::isdigit((unsigned char)sub[0]))) {
            if (!variant.empty()) variant += "_";
            variant += toUpper(sub);
        }
    }
    out.mVariant = variant;
    return out;
}

std::string Locale::toLanguageTag() const {
    if (mLanguage.empty() && mScript.empty() && mCountry.empty() && mVariant.empty()) {
        return "und"; // Java: the empty Locale serializes as "und"
    }
    std::string tag;
    if (!mLanguage.empty()) tag += mLanguage;
    if (!mScript.empty())  { if (!tag.empty()) tag += "-"; tag += mScript; }
    if (!mCountry.empty()) { if (!tag.empty()) tag += "-"; tag += mCountry; }
    std::string xLvariantTail;
    if (!mVariant.empty()) {
        // '_'-joined variants re-split into '-'-separated subtags; a subtag
        // that is not a well-formed BCP-47 variant (5-8 alnum, or 4 alnum
        // starting with a digit — e.g. Java's "THP") rides the x-lvariant
        // private-use tail instead, exactly like Locale.toLanguageTag
        // (LanguageTag.makeVariant): "th_TH_THP" -> "th-TH-x-lvariant-thp".
        std::string xLvariant;
        std::string firstSub;
        bool haveSub = false;
        std::string joined = mVariant;
        size_t start = 0;
        const auto isValidVariantSub = [](const std::string& s) {
            if (s.size() >= 5 && s.size() <= 8) return true;
            if (s.size() == 4 && std::isdigit(static_cast<unsigned char>(s[0]))) return true;
            return false;
        };
        while (start <= joined.size()) {
            size_t end = joined.find('_', start);
            if (end == std::string::npos) end = joined.size();
            const std::string sub = joined.substr(start, end - start);
            if (!sub.empty()) {
                if (isValidVariantSub(sub)) {
                    if (haveSub) firstSub += "-";
                    firstSub += toLower(sub);
                    haveSub = true;
                } else {
                    if (!xLvariant.empty()) xLvariant += "-";
                    xLvariant += toLower(sub);
                }
            }
            if (end == joined.size()) break;
            start = end + 1;
        }
        if (haveSub) {
            if (!tag.empty()) tag += "-";
            tag += firstSub;
        }
        if (!xLvariant.empty()) {
            xLvariantTail = std::string("lvariant-") + xLvariant;
        }
    }
    // Emission list: the captured extensions with the lvariant tail merged
    // into x (created last if absent) — toLanguageTag is const, so a copy.
    std::vector<std::pair<char, std::string>> extensions = mExtensions;
    if (!xLvariantTail.empty()) {
        bool merged = false;
        for (auto& e : extensions) {
            if (e.first == 'x') {
                e.second = e.second.empty() ? xLvariantTail : e.second + "-" + xLvariantTail;
                merged = true;
                break;
            }
        }
        if (!merged) extensions.emplace_back('x', xLvariantTail);
    }
    for (const auto& e : extensions) {
        if (!tag.empty()) tag += "-";
        tag += e.first;
        tag += "-";
        tag += e.second;
    }
    return tag;
}

std::string Locale::toString() const {
    std::string out;
    if (!mLanguage.empty()) out += mLanguage;
    if (!mCountry.empty())  { if (!out.empty()) out += "_"; out += mCountry; }
    if (!mVariant.empty())  { if (!out.empty()) out += "_"; out += mVariant; }
    return out;
}

// ---- AOSP getDisplayName family -------------------------------------------
// Names come from i18n.dat's LANGUAGES_DISPLAY / TERRITORIES_DISPLAY slots
// (native/self names via I18nBridge); a miss falls back to the code itself,
// the same shape as AOSP's ICU-miss path. The data carries only the SELF
// name, so the inLocale overloads return the native name (the common
// language-menu presentation) — see Locale.h.
namespace {
std::string displayOr(const std::string& name, const std::string& code) {
    return name.empty() ? code : name;
}
} // namespace

std::string Locale::getDisplayLanguage(const Locale&) const {
    return displayOr(I18nBridge::languageDisplayName(*this), mLanguage);
    return mLanguage;
}

std::string Locale::getDisplayLanguage() const {
    return getDisplayLanguage(getDefault());
}

std::string Locale::getDisplayCountry(const Locale&) const {
    return displayOr(I18nBridge::regionDisplayName(*this), mCountry);
    return mCountry;
}

std::string Locale::getDisplayCountry() const {
    return getDisplayCountry(getDefault());
}

std::string Locale::getDisplayScript(const Locale&) const {
    // No script-name table in the data — always the code (AOSP ICU-miss shape).
    return mScript;
}

std::string Locale::getDisplayScript() const {
    return getDisplayScript(getDefault());
}

std::string Locale::getDisplayVariant(const Locale&) const {
    // Variant names are rare enough that AOSP itself mostly shows the raw
    // code; no table carries them.
    return mVariant;
}

std::string Locale::getDisplayVariant() const {
    return getDisplayVariant(getDefault());
}

std::string Locale::getDisplayName(const Locale& inLocale) const {
    // Java.util.Locale.getDisplayName: language (country[,variant]) — the
    // parentheses parts appear only for the fields this locale carries.
    const std::string languageName = getDisplayLanguage(inLocale);
    if (mCountry.empty() && mVariant.empty()) return languageName;
    std::string out = languageName + " (";
    if (!mCountry.empty()) out += getDisplayCountry(inLocale);
    if (!mVariant.empty()) {
        if (!mCountry.empty()) out += ",";
        out += getDisplayVariant(inLocale);
    }
    out += ")";
    return out;
}

std::string Locale::getDisplayName() const {
    return getDisplayName(getDefault());
}

bool Locale::operator==(const Locale& other) const {
    return mLanguage == other.mLanguage && mCountry == other.mCountry
        && mVariant == other.mVariant && mExtensions == other.mExtensions;
}

int Locale::hashCode() const {
    // Java: language ^ country ^ variant over their (lower-cased) hashCodes.
    // C++ translation: the classic 31-mix over the three fields.
    int result = 0;
    for (const std::string* f : {&mLanguage, &mCountry, &mVariant}) {
        int h = 0;
        for (char c : *f) h = 31 * h + c;
        result ^= h;
    }
    return result;
}


/* ---- AOSP ISO3 conversions -------------------------------------------------- */
/* ISO 639-2/B for the engine language set — ICU-mined (PyICU
   Locale.getISO3Language over locales.json languages; regen:
   python3 -c "import icu,json; print({l: icu.Locale(l).getISO3Language() for l in ...})"). */
static const struct { const char* a2; const char* a3; } kIso3Languages[] = {
    {"am", "amh"},
    {"ar", "ara"},
    {"as", "asm"},
    {"az", "aze"},
    {"be", "bel"},
    {"bg", "bul"},
    {"bn", "ben"},
    {"bo", "bod"},
    {"bs", "bos"},
    {"ca", "cat"},
    {"cs", "ces"},
    {"da", "dan"},
    {"de", "deu"},
    {"el", "ell"},
    {"en", "eng"},
    {"es", "spa"},
    {"et", "est"},
    {"eu", "eus"},
    {"fa", "fas"},
    {"fi", "fin"},
    {"fr", "fra"},
    {"gl", "glg"},
    {"gu", "guj"},
    {"he", "heb"},
    {"hi", "hin"},
    {"hr", "hrv"},
    {"hu", "hun"},
    {"id", "ind"},
    {"in", "ind"},
    {"it", "ita"},
    {"iw", "heb"},
    {"ja", "jpn"},
    {"ji", "yid"},
    {"jv", "jav"},
    {"ka", "kat"},
    {"kk", "kaz"},
    {"km", "khm"},
    {"kn", "kan"},
    {"ko", "kor"},
    {"lo", "lao"},
    {"lt", "lit"},
    {"lv", "lav"},
    {"mi", "mri"},
    {"mk", "mkd"},
    {"ml", "mal"},
    {"mn", "mon"},
    {"mr", "mar"},
    {"ms", "msa"},
    {"my", "mya"},
    {"nb", "nob"},
    {"ne", "nep"},
    {"nl", "nld"},
    {"or", "ori"},
    {"pa", "pan"},
    {"pl", "pol"},
    {"pt", "por"},
    {"ro", "ron"},
    {"ru", "rus"},
    {"si", "sin"},
    {"sk", "slk"},
    {"sl", "slv"},
    {"sr", "srp"},
    {"sv", "swe"},
    {"sw", "swa"},
    {"ta", "tam"},
    {"te", "tel"},
    {"th", "tha"},
    {"tl", "tgl"},
    {"tr", "tur"},
    {"ug", "uig"},
    {"uk", "ukr"},
    {"ur", "urd"},
    {"uz", "uzb"},
    {"vi", "vie"},
    {"yi", "yid"},
    {"zh", "zho"}
};

/* ISO 3166-1 alpha-2 -> alpha-3 — ICU-mined (PyICU
   Locale.getISOCountries() + getISO3Country). */
static const struct { const char* a2; const char* a3; } kIso3Countries[] = {
    {"AD", "AND"},
    {"AE", "ARE"},
    {"AF", "AFG"},
    {"AG", "ATG"},
    {"AI", "AIA"},
    {"AL", "ALB"},
    {"AM", "ARM"},
    {"AO", "AGO"},
    {"AQ", "ATA"},
    {"AR", "ARG"},
    {"AS", "ASM"},
    {"AT", "AUT"},
    {"AU", "AUS"},
    {"AW", "ABW"},
    {"AX", "ALA"},
    {"AZ", "AZE"},
    {"BA", "BIH"},
    {"BB", "BRB"},
    {"BD", "BGD"},
    {"BE", "BEL"},
    {"BF", "BFA"},
    {"BG", "BGR"},
    {"BH", "BHR"},
    {"BI", "BDI"},
    {"BJ", "BEN"},
    {"BL", "BLM"},
    {"BM", "BMU"},
    {"BN", "BRN"},
    {"BO", "BOL"},
    {"BQ", "BES"},
    {"BR", "BRA"},
    {"BS", "BHS"},
    {"BT", "BTN"},
    {"BV", "BVT"},
    {"BW", "BWA"},
    {"BY", "BLR"},
    {"BZ", "BLZ"},
    {"CA", "CAN"},
    {"CC", "CCK"},
    {"CD", "COD"},
    {"CF", "CAF"},
    {"CG", "COG"},
    {"CH", "CHE"},
    {"CI", "CIV"},
    {"CK", "COK"},
    {"CL", "CHL"},
    {"CM", "CMR"},
    {"CN", "CHN"},
    {"CO", "COL"},
    {"CR", "CRI"},
    {"CU", "CUB"},
    {"CV", "CPV"},
    {"CW", "CUW"},
    {"CX", "CXR"},
    {"CY", "CYP"},
    {"CZ", "CZE"},
    {"DE", "DEU"},
    {"DG", "DGA"},
    {"DJ", "DJI"},
    {"DK", "DNK"},
    {"DM", "DMA"},
    {"DO", "DOM"},
    {"DZ", "DZA"},
    {"EA", "XEA"},
    {"EC", "ECU"},
    {"EE", "EST"},
    {"EG", "EGY"},
    {"EH", "ESH"},
    {"ER", "ERI"},
    {"ES", "ESP"},
    {"ET", "ETH"},
    {"FI", "FIN"},
    {"FJ", "FJI"},
    {"FK", "FLK"},
    {"FM", "FSM"},
    {"FO", "FRO"},
    {"FR", "FRA"},
    {"GA", "GAB"},
    {"GB", "GBR"},
    {"GD", "GRD"},
    {"GE", "GEO"},
    {"GF", "GUF"},
    {"GG", "GGY"},
    {"GH", "GHA"},
    {"GI", "GIB"},
    {"GL", "GRL"},
    {"GM", "GMB"},
    {"GN", "GIN"},
    {"GP", "GLP"},
    {"GQ", "GNQ"},
    {"GR", "GRC"},
    {"GS", "SGS"},
    {"GT", "GTM"},
    {"GU", "GUM"},
    {"GW", "GNB"},
    {"GY", "GUY"},
    {"HK", "HKG"},
    {"HM", "HMD"},
    {"HN", "HND"},
    {"HR", "HRV"},
    {"HT", "HTI"},
    {"HU", "HUN"},
    {"IC", "XIC"},
    {"ID", "IDN"},
    {"IE", "IRL"},
    {"IL", "ISR"},
    {"IM", "IMN"},
    {"IN", "IND"},
    {"IO", "IOT"},
    {"IQ", "IRQ"},
    {"IR", "IRN"},
    {"IS", "ISL"},
    {"IT", "ITA"},
    {"JE", "JEY"},
    {"JM", "JAM"},
    {"JO", "JOR"},
    {"JP", "JPN"},
    {"KE", "KEN"},
    {"KG", "KGZ"},
    {"KH", "KHM"},
    {"KI", "KIR"},
    {"KM", "COM"},
    {"KN", "KNA"},
    {"KP", "PRK"},
    {"KR", "KOR"},
    {"KW", "KWT"},
    {"KY", "CYM"},
    {"KZ", "KAZ"},
    {"LA", "LAO"},
    {"LB", "LBN"},
    {"LC", "LCA"},
    {"LI", "LIE"},
    {"LK", "LKA"},
    {"LR", "LBR"},
    {"LS", "LSO"},
    {"LT", "LTU"},
    {"LU", "LUX"},
    {"LV", "LVA"},
    {"LY", "LBY"},
    {"MA", "MAR"},
    {"MC", "MCO"},
    {"MD", "MDA"},
    {"ME", "MNE"},
    {"MF", "MAF"},
    {"MG", "MDG"},
    {"MH", "MHL"},
    {"MK", "MKD"},
    {"ML", "MLI"},
    {"MM", "MMR"},
    {"MN", "MNG"},
    {"MO", "MAC"},
    {"MP", "MNP"},
    {"MQ", "MTQ"},
    {"MR", "MRT"},
    {"MS", "MSR"},
    {"MT", "MLT"},
    {"MU", "MUS"},
    {"MV", "MDV"},
    {"MW", "MWI"},
    {"MX", "MEX"},
    {"MY", "MYS"},
    {"MZ", "MOZ"},
    {"NA", "NAM"},
    {"NC", "NCL"},
    {"NE", "NER"},
    {"NF", "NFK"},
    {"NG", "NGA"},
    {"NI", "NIC"},
    {"NL", "NLD"},
    {"NO", "NOR"},
    {"NP", "NPL"},
    {"NR", "NRU"},
    {"NU", "NIU"},
    {"NZ", "NZL"},
    {"OM", "OMN"},
    {"PA", "PAN"},
    {"PE", "PER"},
    {"PF", "PYF"},
    {"PG", "PNG"},
    {"PH", "PHL"},
    {"PK", "PAK"},
    {"PL", "POL"},
    {"PM", "SPM"},
    {"PN", "PCN"},
    {"PR", "PRI"},
    {"PS", "PSE"},
    {"PT", "PRT"},
    {"PW", "PLW"},
    {"PY", "PRY"},
    {"QA", "QAT"},
    {"RE", "REU"},
    {"RO", "ROU"},
    {"RS", "SRB"},
    {"RU", "RUS"},
    {"RW", "RWA"},
    {"SA", "SAU"},
    {"SB", "SLB"},
    {"SC", "SYC"},
    {"SD", "SDN"},
    {"SE", "SWE"},
    {"SG", "SGP"},
    {"SH", "SHN"},
    {"SI", "SVN"},
    {"SJ", "SJM"},
    {"SK", "SVK"},
    {"SL", "SLE"},
    {"SM", "SMR"},
    {"SN", "SEN"},
    {"SO", "SOM"},
    {"SR", "SUR"},
    {"SS", "SSD"},
    {"ST", "STP"},
    {"SV", "SLV"},
    {"SX", "SXM"},
    {"SY", "SYR"},
    {"SZ", "SWZ"},
    {"TA", "TAA"},
    {"TC", "TCA"},
    {"TD", "TCD"},
    {"TF", "ATF"},
    {"TG", "TGO"},
    {"TH", "THA"},
    {"TJ", "TJK"},
    {"TK", "TKL"},
    {"TL", "TLS"},
    {"TM", "TKM"},
    {"TN", "TUN"},
    {"TO", "TON"},
    {"TR", "TUR"},
    {"TT", "TTO"},
    {"TV", "TUV"},
    {"TW", "TWN"},
    {"TZ", "TZA"},
    {"UA", "UKR"},
    {"UG", "UGA"},
    {"UM", "UMI"},
    {"US", "USA"},
    {"UY", "URY"},
    {"UZ", "UZB"},
    {"VA", "VAT"},
    {"VC", "VCT"},
    {"VE", "VEN"},
    {"VG", "VGB"},
    {"VI", "VIR"},
    {"VN", "VNM"},
    {"VU", "VUT"},
    {"WF", "WLF"},
    {"WS", "WSM"},
    {"XK", "XXK"},
    {"YE", "YEM"},
    {"YT", "MYT"},
    {"ZA", "ZAF"},
    {"ZM", "ZMB"},
    {"ZW", "ZWE"}
};

std::string Locale::getISO3Language() const {
    // AOSP Locale.java:2059-2060: a 3-letter language is returned unchanged.
    if (mLanguage.size() == 3) return mLanguage;
    for (const auto& e : kIso3Languages) {
        if (mLanguage == e.a2) return e.a3;
    }
    return std::string();   // AOSP throws MissingResourceException
}

std::string Locale::getISO3Country() const {
    // AOSP Locale.java:2097-2100: a 3-digit UN M49 region is returned
    // unchanged (it has no alpha-3 spelling).
    if (mCountry.size() == 3 && std::isdigit(static_cast<unsigned char>(mCountry[0]))) {
        return mCountry;
    }
    for (const auto& e : kIso3Countries) {
        if (mCountry == e.a2) return e.a3;
    }
    return std::string();
}

/* ---- AOSP BCP-47 extensions -------------------------------------------------- */

std::string Locale::getExtension(char singleton) const {
    const char key = static_cast<char>(std::tolower(static_cast<unsigned char>(singleton)));
    for (const auto& e : mExtensions) {
        if (e.first == key) return e.second;
    }
    return std::string();
}

std::string Locale::getExtensionKeys() const {
    std::string keys;
    for (const auto& e : mExtensions) keys += e.first;
    return keys;
}

std::string Locale::getUnicodeLocaleType(const std::string& key) const {
    const auto it = mUnicodeKeywords.find(key);
    return it != mUnicodeKeywords.end() ? it->second : std::string();
}

std::vector<std::string> Locale::getUnicodeLocaleKeys() const {
    std::vector<std::string> keys;
    for (const auto& e : mUnicodeKeywords) keys.push_back(e.first);
    return keys;   // std::map iteration = sorted by key, the AOSP emission order
}

std::vector<std::string> Locale::getUnicodeLocaleAttributes() const {
    return mUnicodeAttributes;
}

} // namespace cdroid
