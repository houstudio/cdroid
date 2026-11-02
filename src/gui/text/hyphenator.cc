// Port of frameworks/base/core/jni/android_text_Hyphenator.cpp (android-12
// snapshot): the per-locale hyphenator registration table that feeds minikin's
// HyphenatorMap. On AOSP the pattern binaries live at
// /system/usr/hyphen-data/hyph-<locale>.hyb and are mmap'd for the process
// lifetime; here they are root-level pak entries (hyph-<locale>.hyb) whose
// buffer is a view straight into the (mapped) archive window, so keeping the
// Asset alive plays the mmap's role.

#include <text/hyphenator.h>

#include <algorithm>
#include <string>
#include <vector>

#include <porting/cdlog.h>
#include <core/app.h>
#include <content/assetmanager.h>
#include <minikin/Hyphenator.h>

namespace cdroid {

namespace {

// AOSP keeps the mmap'd pattern files for the process lifetime and the
// Zygote-allocated Hyphenator objects are "never released" (HyphenatorMap's
// own comment: it takes no ownership). The port translates that GC lifetime
// into static-destructor ownership: this registry is touched on init()'s
// very first registration attempt — BEFORE the map's singleton is built (it
// constructs at the first SUCCESSFUL registration) — so at exit it destructs
// after the map has already dropped its raw pointers, and no layout can run
// between the two (statics die only after main).
struct HyphenationRegistry {
    std::vector<Asset*> assets;
    std::vector<minikin::Hyphenator*> hyphenators;
    /* Locales whose registration SUCCEEDED (data present in the pak). Trimmed
     * paks legitimately carry a locale subset (pakbuilder's locale filter
     * deletes the other hyph-*.hyb), and addHyphenatorAlias below consults
     * this set so a packaging-driven no-data locale never reaches minikin's
     * alias table — where it would ALOGE "Target Hyphenator not found." on
     * every startup (ALOGE survives Release; the trimmed case is not an
     * error, the locale falls back to the soft-hyphen-only hyphenator). */
    std::vector<std::string> registered;
    ~HyphenationRegistry() {
        for (minikin::Hyphenator* h : hyphenators) delete h;
        for (Asset* a : assets) delete a;
    }
};
HyphenationRegistry& registry() {
    static HyphenationRegistry instance;
    return instance;
}

std::string buildEntryName(const std::string& locale) {
    std::string lowerLocale;
    lowerLocale.reserve(locale.size());
    std::transform(locale.begin(), locale.end(), std::back_inserter(lowerLocale), ::tolower);
    return "hyph-" + lowerLocale + ".hyb";
}

// 'h' 'y' 0xAD 0x62 little-endian (mk_hyb_file.py writes this first).
constexpr uint32_t HYPHENATION_DATA_MAGIC = 0x62AD7968;

struct Header {
    uint32_t magic;
    uint32_t version;
    uint32_t alphabet_offset;
    uint32_t trie_offset;
    uint32_t pattern_offset;
    uint32_t file_size;
};
static_assert(sizeof(Header) == 24, "hyb header layout must match mk_hyb_file.py");

const uint8_t* loadPatternData(const std::string& locale) {
    Asset* asset = App::getInstance().getAssets().openNonAsset(
            buildEntryName(locale).c_str(), Asset::ACCESS_BUFFER);
    if (asset == nullptr) {
        return nullptr;  // Open failed.
    }
    // The hyb header is {magic, version, alphabet_offset, trie_offset,
    // pattern_offset, file_size} and minikin's parser does NO validation on
    // it (AOSP trusts /system data; see the "TODO: check header magic" in
    // Hyphenator.cpp). CDROID paks are product-assembled, so guard here:
    // wrong magic or a file_size mismatch (truncation / stray padding) means
    // a truncated or corrupted blob whose tables would be read out of bounds
    // — skip the locale, it falls back to the soft-hyphen-only hyphenator.
    const size_t size = (size_t)asset->getLength();
    const Header* header = reinterpret_cast<const Header*>(asset->getBuffer(false));
    if (size < sizeof(Header) || header->magic != HYPHENATION_DATA_MAGIC ||
        header->file_size != size) {
        LOGE("Hyphenation pattern data for %s is corrupt or truncated "
             "(size=%zu, header says %u) — skipping",
             locale.c_str(), size, header->file_size);
        delete asset;
        return nullptr;
    }
    registry();   // anchor the exit-time ownership before any registration
    registry().assets.push_back(asset);
    return reinterpret_cast<const uint8_t*>(header);
}

void addHyphenatorWithoutPatternFile(const std::string& locale, int minPrefix,
        int minSuffix) {
    registry();   // construction-order anchor (see HyphenationRegistry)
    minikin::Hyphenator* h = minikin::Hyphenator::loadBinary(
            nullptr, minPrefix, minSuffix, locale);
    registry().hyphenators.push_back(h);
    registry().registered.push_back(locale);
    minikin::addHyphenator(locale, h);
}

void addHyphenator(const std::string& locale, int minPrefix, int minSuffix) {
    registry();   // touched even on the failure path: stays ahead of the map
    const uint8_t* data = loadPatternData(locale);
    if (data == nullptr) {
        /* A missing pattern file is the EXPECTED state on a locale-trimmed
         * pak (the filter drops hyph-*.hyb outside the kept languages) —
         * debug-level, not an error; the corrupt-data case inside
         * loadPatternData stays loud. */
        LOGD("hyphenation pattern data not in pak for %s (trimmed locale?)",
             locale.c_str());
        return;
    }
    minikin::Hyphenator* h = minikin::Hyphenator::loadBinary(
            data, minPrefix, minSuffix, locale);
    registry().hyphenators.push_back(h);
    registry().registered.push_back(locale);
    minikin::addHyphenator(locale, h);
}

void addHyphenatorAlias(const std::string& from, const std::string& to) {
    /* Alias targets are data-backed locales (see HyphenationRegistry): with
     * the target trimmed out of the pak, forwarding the alias would only
     * make minikin log "Target Hyphenator not found." per startup — the
     * from-locale takes the same soft-hyphen-only fallback either way. */
    for (const std::string& have : registry().registered)
        if (have == to) {
            minikin::addHyphenatorAlias(from, to);
            return;
        }
    LOGD("hyphenation alias %s->%s skipped (target %s not in pak)",
         from.c_str(), to.c_str(), to.c_str());
}

}  // namespace

void Hyphenator::init() {
    // TODO: Confirm that these are the best values. Various sources suggest (1, 1), but that
    // appears too small.
    constexpr int INDIC_MIN_PREFIX = 2;
    constexpr int INDIC_MIN_SUFFIX = 2;

    addHyphenator("as", INDIC_MIN_PREFIX, INDIC_MIN_SUFFIX);  // Assamese
    addHyphenator("be", 2, 2);  // Belarusian
    addHyphenator("bg", 2, 2);  // Bulgarian
    addHyphenator("bn", INDIC_MIN_PREFIX, INDIC_MIN_SUFFIX);  // Bengali
    addHyphenator("cu", 1, 2);  // Church Slavonic
    addHyphenator("cy", 2, 3);  // Welsh
    addHyphenator("da", 2, 2);  // Danish
    addHyphenator("de-1901", 2, 2);  // German 1901 orthography
    addHyphenator("de-1996", 2, 2);  // German 1996 orthography
    addHyphenator("de-CH-1901", 2, 2);  // Swiss High German 1901 orthography
    addHyphenator("en-GB", 2, 3);  // British English
    addHyphenator("en-US", 2, 3);  // American English
    addHyphenator("es", 2, 2);  // Spanish
    addHyphenator("et", 2, 3);  // Estonian
    addHyphenator("eu", 2, 2);  // Basque
    addHyphenator("fr", 2, 3);  // French
    addHyphenator("ga", 2, 3);  // Irish
    addHyphenator("gu", INDIC_MIN_PREFIX, INDIC_MIN_SUFFIX);  // Gujarati
    addHyphenator("hi", INDIC_MIN_PREFIX, INDIC_MIN_SUFFIX);  // Hindi
    addHyphenator("hr", 2, 2);  // Croatian
    addHyphenator("hu", 2, 2);  // Hungarian
    // texhyphen sources say Armenian may be (1, 2); but that it needs confirmation.
    // Going with a more conservative value of (2, 2) for now.
    addHyphenator("hy", 2, 2);  // Armenian
    addHyphenator("kn", INDIC_MIN_PREFIX, INDIC_MIN_SUFFIX);  // Kannada
    addHyphenator("la", 2, 2);  // Latin
    addHyphenator("ml", INDIC_MIN_PREFIX, INDIC_MIN_SUFFIX);  // Malayalam
    addHyphenator("mn-Cyrl", 2, 2);  // Mongolian in Cyrillic script
    addHyphenator("mr", INDIC_MIN_PREFIX, INDIC_MIN_SUFFIX);  // Marathi
    addHyphenator("nb", 2, 2);  // Norwegian Bokmål
    addHyphenator("nn", 2, 2);  // Norwegian Nynorsk
    addHyphenator("or", INDIC_MIN_PREFIX, INDIC_MIN_SUFFIX);  // Oriya
    addHyphenator("pa", INDIC_MIN_PREFIX, INDIC_MIN_SUFFIX);  // Punjabi
    addHyphenator("pt", 2, 3);  // Portuguese
    addHyphenator("sl", 2, 2);  // Slovenian
    addHyphenator("ta", INDIC_MIN_PREFIX, INDIC_MIN_SUFFIX);  // Tamil
    addHyphenator("te", INDIC_MIN_PREFIX, INDIC_MIN_SUFFIX);  // Telugu
    addHyphenator("tk", 2, 2);  // Turkmen
    addHyphenator("und-Ethi", 1, 1);  // Any language in Ethiopic script

    // Following two hyphenators do not have pattern files but there is some special logic based on
    // language.
    addHyphenatorWithoutPatternFile("ca", 2, 2);  // Catalan
    addHyphenatorWithoutPatternFile("pl", 2, 2);  // Polish

    // English locales that fall back to en-US. The data is from CLDR. It's all English locales,
    // minus the locales whose parent is en-001 (from supplementalData.xml, under <parentLocales>).
    // TODO: Figure out how to get this from ICU.
    addHyphenatorAlias("en-AS", "en-US");  // English (American Samoa)
    addHyphenatorAlias("en-GU", "en-US");  // English (Guam)
    addHyphenatorAlias("en-MH", "en-US");  // English (Marshall Islands)
    addHyphenatorAlias("en-MP", "en-US");  // English (Northern Mariana Islands)
    addHyphenatorAlias("en-PR", "en-US");  // English (Puerto Rico)
    addHyphenatorAlias("en-UM", "en-US");  // English (United States Minor Outlying Islands)
    addHyphenatorAlias("en-VI", "en-US");  // English (Virgin Islands)

    // All English locales other than those falling back to en-US are mapped to en-GB.
    addHyphenatorAlias("en", "en-GB");

    // For German, we're assuming the 1996 (and later) orthography by default.
    addHyphenatorAlias("de", "de-1996");
    // Liechtenstein uses the Swiss hyphenation rules for the 1901 orthography.
    addHyphenatorAlias("de-LI-1901", "de-CH-1901");

    // Norwegian is very probably Norwegian Bokmål.
    addHyphenatorAlias("no", "nb");

    // Use mn-Cyrl. According to CLDR's likelySubtags.xml, mn is most likely to be mn-Cyrl.
    addHyphenatorAlias("mn", "mn-Cyrl");  // Mongolian

    // Fall back to Ethiopic script for languages likely to be written in Ethiopic.
    // Data is from CLDR's likelySubtags.xml.
    // TODO: Convert this to a mechanism using ICU4J's ULocale#addLikelySubtags().
    addHyphenatorAlias("am", "und-Ethi");  // Amharic
    addHyphenatorAlias("byn", "und-Ethi");  // Blin
    addHyphenatorAlias("gez", "und-Ethi");  // Geʻez
    addHyphenatorAlias("ti", "und-Ethi");  // Tigrinya
    addHyphenatorAlias("wal", "und-Ethi");  // Wolaytta

    // Use Hindi as a fallback hyphenator for all languages written in Devanagari, etc. This makes
    // sense because our Indic patterns are not really linguistic, but script-based.
    addHyphenatorAlias("und-Beng", "bn");  // Bengali
    addHyphenatorAlias("und-Deva", "hi");  // Devanagari -> Hindi
    addHyphenatorAlias("und-Gujr", "gu");  // Gujarati
    addHyphenatorAlias("und-Guru", "pa");  // Gurmukhi -> Punjabi
    addHyphenatorAlias("und-Knda", "kn");  // Kannada
    addHyphenatorAlias("und-Mlym", "ml");  // Malayalam
    addHyphenatorAlias("und-Orya", "or");  // Oriya
    addHyphenatorAlias("und-Taml", "ta");  // Tamil
    addHyphenatorAlias("und-Telu", "te");  // Telugu
}

}  // namespace cdroid
