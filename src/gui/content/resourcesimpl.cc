// Port of AOSP android.content.res.Resources (+ ResourcesImpl) — value/meta/asset
// resolution layer. See resources.h for the isolated-port contract (GUI-object
// factories are stubbed, filled at the cdroid.so merge).

#define LOG_TAG "resources"

#include "resourcesimpl.h"

#include <porting/cdlog.h>

#include <cstring>
#include <memory>
#include <string>
#include <unordered_map>
#include <list>
#include <mutex>
#include <algorithm>
#include <unistd.h>
#include <unordered_set>
#include <fstream>
#include <sstream>

// androidfw native readers — hidden from resourcesimpl.h (the facade contract).
#include <content/androidfw/resourcetypes.h>  // ResTable_config, Res_value, pakPathCandidates
#include <content/androidfw/assetmanager2.h>  // AM2 engine (ResolvedBag, SelectedValue)
#include <content/androidfw/LocaleData.h>     // localeDataComputeScript (arsc locale config)
#include <content/LocaleList.h>               // LocaleList::getDefault (start-up locale seed)
#include <content/i18n/locale_info.h>         // LocaleInfo (plural-class lookup)
#include <content/i18n/plural_format.h>       // PluralFormat::GetPluralRuleIndex
#include <content/i18n/types.h>               // PluralRuleType, I18nStatus
#include <content/assetmanager.h>        // AssetManager
#include <content/asset.h>               // Asset
#include <content/typedvalue.h>     // TypedValue
#include <core/typeface.h>               // Typeface (getFont → createFromResourcePath)

#include <drawable/drawable.h>        // Drawable::ConstantState
#include <drawable/colordrawable.h>   // ColorDrawable (color-drawable path)
#include <drawable/colorstatelist.h>  // ColorStateList cache + createFromXml
#include <drawable/drawableinflater.h>  // DrawableInflater::inflateFromXml (xml drawable self-load)
#include <codecs/imagedecoder.h>  // ImageDecoder::decodeDrawable(id) (image self-load)
#include <core/context.h>             // inflation bridge (mCtx)
#include <core/xmlpullparser.h>       // ColorStateList::createFromXml inline inflate
#include <content/xmlblock.h>          // XmlBlock::Parser (binary-strict getXml sniff)
#include <content/fontresourcesparser.h> // <font-family> xml font documents (loadFont)
#include <animation/animator.h>             // AnimatorCache: ConstantState<Animator*>
#include <animation/statelistanimator.h>    // StateListAnimatorCache

using namespace cdroid;
using cdroid::ResTable_config;
using cdroid::Res_value;

// ---- UTF-16 (char16_t run, with surrogate collapse) -> UTF-8 ----
static std::string u16to8(const char16_t* s, size_t len) {
    std::string out;
    if (s == nullptr) return out;
    out.reserve(len);
    for (size_t i = 0; i < len; ++i) {
        uint32_t c = s[i];
        if (c >= 0xD800 && c <= 0xDBFF && i + 1 < len && s[i + 1] >= 0xDC00 && s[i + 1] <= 0xDFFF) {
            c = 0x10000 + ((c - 0xD800) << 10) + (s[++i] - 0xDC00);
        }
        if (c < 0x80) {
            out += (char)c;
        } else if (c < 0x800) {
            out += (char)(0xC0 | (c >> 6));
            out += (char)(0x80 | (c & 0x3F));
        } else if (c < 0x10000) {
            out += (char)(0xE0 | (c >> 12));
            out += (char)(0x80 | ((c >> 6) & 0x3F));
            out += (char)(0x80 | (c & 0x3F));
        } else {
            out += (char)(0xF0 | (c >> 18));
            out += (char)(0x80 | ((c >> 12) & 0x3F));
            out += (char)(0x80 | ((c >> 6) & 0x3F));
            out += (char)(0x80 | (c & 0x3F));
        }
    }
    return out;
}

// ---- ResourcesImpl ----
// (TypedValue methods + applyDimension moved to androidfw/typedvalue.cc.)

ResourcesImpl::ResourcesImpl(AssetManager* am, const ResTable_config* config,
                     const DisplayMetrics* metrics) : mAssets(am) {
    mConfig = std::make_unique<ResTable_config>();
    if (config != nullptr) *mConfig = *config;
    else memset(mConfig.get(), 0, sizeof(ResTable_config));
    if (metrics != nullptr) mMetrics = *metrics;  // else default density=1
    // AOSP seeds the live configuration from the device defaults (density).
    mConfiguration.setToDefaults();
    // ...and from the device locale. On CDROID the "device" locale is the
    // POSIX environment (LC_ALL/LC_MESSAGES/LANG), which Locale::getDefault()
    // already parses — seed it so framework strings (ime_action_*, date
    // formats, ...) resolve localized from process start. An explicit
    // updateConfiguration (printerdemo's language switch) still overrides.
    if (mConfiguration.getLocales().isEmpty()) {
        mConfiguration.setLocales(LocaleList::getDefault());
    }
    if (metrics != nullptr) mConfiguration.densityDpi = mMetrics.densityDpi;
    mDrawableCache = std::make_unique<DrawableCache>();
    mColorStateListCache = std::make_unique<ColorStateListCache>();
    mAnimatorCache = std::make_unique<AnimatorCache>();
    mStateListAnimatorCache = std::make_unique<StateListAnimatorCache>();
}

ResourcesImpl::~ResourcesImpl() {
}


// AOSP ResourcesImpl.updateConfigurationImpl → mAssets.setConfigurationInternal:
// map the live Configuration onto the arsc ResTable_config so -night/-land/...
// resource variants reselect. The locale comes from the Configuration's
// LocaleList primary (getLocales() reconciles the deprecated tag-string field);
// language/region are packed the way AOSP's JNI bridge does (language 2-3
// chars, region 2 chars/3 digits, script char[4] when the locale carries one).
static ResTable_config toResTableConfig(const Configuration& c, const DisplayMetrics& m) {
    ResTable_config cfg = {};
    cfg.size = sizeof(ResTable_config);
    cfg.mcc = (uint16_t)c.mcc;
    cfg.mnc = (uint16_t)c.mnc;
    const Locale primary = c.getLocales().get(0);
    if (!primary.getLanguage().empty()) {
        cfg.packLanguage(primary.getLanguage().c_str());
        if (primary.getCountry().size() == 2) {
            cfg.packRegion(primary.getCountry().c_str());
        }
        const std::string script = primary.getScript();
        if (!script.empty()) {
            strncpy(cfg.localeScript, script.c_str(), sizeof(cfg.localeScript));
            cfg.localeScriptWasComputed = false;
        } else {
            // AOSP android_util_AssetManager: a locale without an explicit
            // script gets one computed from language+region.
            char computed[4] = {0, 0, 0, 0};
            localeDataComputeScript(computed, cfg.language, cfg.country);
            memcpy(cfg.localeScript, computed, 4);
            cfg.localeScriptWasComputed = true;
        }
    }
    cfg.orientation = (uint8_t)c.orientation;
    cfg.touchscreen = (uint8_t)c.touchscreen;
    cfg.density = (uint16_t)((c.densityDpi != Configuration::DENSITY_DPI_UNDEFINED)
                             ? c.densityDpi : m.densityDpi);
    cfg.keyboard = (uint8_t)c.keyboard;
    // keyboardHidden/navigationHidden share the inputFlags byte (AOSP native layout).
    uint8_t inputFlags = 0;
    switch (c.keyboardHidden) {
        case Configuration::KEYBOARDHIDDEN_NO:  inputFlags |= ResTable_config::KEYSHIDDEN_NO;  break;
        case Configuration::KEYBOARDHIDDEN_YES: inputFlags |= ResTable_config::KEYSHIDDEN_YES; break;
        case Configuration::KEYBOARDHIDDEN_SOFT:inputFlags |= ResTable_config::KEYSHIDDEN_SOFT;break;
    }
    switch (c.navigationHidden) {
        case Configuration::NAVIGATIONHIDDEN_NO:  inputFlags |= ResTable_config::NAVHIDDEN_NO;  break;
        case Configuration::NAVIGATIONHIDDEN_YES: inputFlags |= ResTable_config::NAVHIDDEN_YES; break;
    }
    cfg.inputFlags = inputFlags;
    cfg.navigation = (uint8_t)c.navigation;
    const int w = (m.widthPixels >= m.heightPixels) ? m.widthPixels : m.heightPixels;
    const int h = (m.widthPixels >= m.heightPixels) ? m.heightPixels : m.widthPixels;
    cfg.screenWidth = (uint16_t)w;
    cfg.screenHeight = (uint16_t)h;
    cfg.screenLayout = (uint8_t)c.screenLayout;
    cfg.uiMode = (uint8_t)c.uiMode;
    cfg.smallestScreenWidthDp = (uint16_t)c.smallestScreenWidthDp;
    cfg.screenWidthDp = (uint16_t)c.screenWidthDp;
    cfg.screenHeightDp = (uint16_t)c.screenHeightDp;
    return cfg;
}

const Configuration& ResourcesImpl::getConfiguration() const {
    return mConfiguration;
}

const ResTable_config& ResourcesImpl::getResTableConfig() const {
    return *mConfig;
}

void ResourcesImpl::setConfiguration(const ResTable_config& config) {
    *mConfig = config;
}

// AOSP ResourcesImpl.calcConfigChanges(@Nullable Configuration): null → all
// flags changed; otherwise the updateFrom() delta against the live config.
int ResourcesImpl::calcConfigChanges(const Configuration* config) {
    if (config == nullptr) return 0xFFFFFFFF;
    // AOSP calculates on a scratch copy (mTmpConfig.setTo(config)) so the live
    // configuration is not modified by the calculation.
    Configuration tmp = mConfiguration;
    return tmp.updateFrom(*config);
}


int ResourcesImpl::getIdentifier(const std::string& name,
        const std::string& type, const std::string& package) const {
    if (mAssets == nullptr) return 0;
    return mAssets->getIdentifier(name, type, package);   // ladder incl. any-package
}

bool ResourcesImpl::getResourceName(int id, std::string* out) const {
    std::string pkg, type, key;
    if (mAssets == nullptr) return false;
    if (!mAssets->getResourceName((uint32_t)id, &pkg, &type, &key)) return false;
    if (out) *out = pkg + ":" + type + "/" + key;
    return true;
}

bool ResourcesImpl::getResourcePackageName(int id, std::string* out) const {
    std::string pkg, type, key;
    if (mAssets == nullptr) return false;
    if (!mAssets->getResourceName((uint32_t)id, &pkg, &type, &key)) return false;
    if (out) *out = pkg;
    return true;
}

bool ResourcesImpl::getResourceTypeName(int id, std::string* out) const {
    std::string pkg, type, key;
    if (mAssets == nullptr) return false;
    if (!mAssets->getResourceName((uint32_t)id, &pkg, &type, &key)) return false;
    if (out) *out = type;
    return true;
}

bool ResourcesImpl::getResourceEntryName(int id, std::string* out) const {
    std::string pkg, type, key;
    if (mAssets == nullptr) return false;
    if (!mAssets->getResourceName((uint32_t)id, &pkg, &type, &key)) return false;
    if (out) *out = key;
    return true;
}

bool ResourcesImpl::getValue(int id, TypedValue* outValue, bool resolveRefs) const {
    if (mAssets == nullptr || id <= 0 || outValue == nullptr) return false;
    AssetManager2& am2 = mAssets->getAssetManager2();

    auto result = am2.GetResource((uint32_t)id);
    if (!result.has_value()) return false;
    AssetManager2::SelectedValue v = *result;

    if (resolveRefs) {
        if (!am2.ResolveReference(v).has_value()) return false;
    }

    outValue->type = v.type;
    outValue->data = v.data;
    outValue->resourceId = (uint32_t)id;
    outValue->density = (int)v.config.density;
    // AOSP AssetManager converts the native typeSpec bits to the Java CONFIG_*
    // face here (ActivityInfo.activityInfoConfigNativeToJava).
    outValue->changingConfigurations = Configuration::nativeConfigToJavaConfig(v.flags);
    outValue->string = nullptr;
    outValue->stringLen = 0;
    if (v.type == Res_value::TYPE_STRING) {
        size_t len = 0;
        const ResStringPool* pool = am2.GetStringPoolForCookie(v.cookie);
        const char16_t* s = pool ? pool->stringAt(v.data, &len) : nullptr;
        outValue->string = s;
        outValue->stringLen = len;
    }
    return true;
}

bool ResourcesImpl::getValue(const std::string& name, TypedValue* outValue, bool resolveRefs) const {
    const int id = getIdentifier(name, "", "");
    if (id == 0) return false;
    return getValue(id, outValue, resolveRefs);
}

bool ResourcesImpl::getValueForDensity(int id, int density, TypedValue* outValue, bool resolveRefs) const {
    // Mirrors getValue, with AM2's density_override selecting the config to
    // match against (AOSP Resources.getValueForDensity).
    if (mAssets == nullptr || id <= 0 || outValue == nullptr) return false;
    AssetManager2& am2 = mAssets->getAssetManager2();

    auto result = am2.GetResource((uint32_t)id, false, (uint16_t)density);
    if (!result.has_value()) return false;
    AssetManager2::SelectedValue v = *result;

    if (resolveRefs) {
        if (!am2.ResolveReference(v).has_value()) return false;
    }

    outValue->type = v.type;
    outValue->data = v.data;
    outValue->resourceId = (uint32_t)id;
    outValue->density = (int)v.config.density;
    // AOSP AssetManager converts the native typeSpec bits to the Java CONFIG_*
    // face here (ActivityInfo.activityInfoConfigNativeToJava).
    outValue->changingConfigurations = Configuration::nativeConfigToJavaConfig(v.flags);
    outValue->string = nullptr;
    outValue->stringLen = 0;
    if (v.type == Res_value::TYPE_STRING) {
        size_t len = 0;
        const ResStringPool* pool = am2.GetStringPoolForCookie(v.cookie);
        const char16_t* s = pool ? pool->stringAt(v.data, &len) : nullptr;
        outValue->string = s;
        outValue->stringLen = len;
    }
    return true;
}

std::string ResourcesImpl::getString(int id) const {
    TypedValue tv;
    if (!getValue(id, &tv, true) || tv.type != Res_value::TYPE_STRING) return std::string();
    return u16to8(tv.string, tv.stringLen);
}

std::u16string ResourcesImpl::getText(int id) const {
    /* Mirror Resources.getString's contract (resources.cc): a NONZERO id that
       resolves to no string throws (TextView.setText(-1), Toast.setText(-1)
       and the CTS rely on it); id 0 / legitimately-empty strings return "".
       AOSP Resources.getText throws Resources.NotFoundException the same way.
       Also guard the (ptr, len) u16string ctor against a null tv.string. */
    TypedValue tv;
    const bool found = getValue(id, &tv, true) && tv.type == Res_value::TYPE_STRING;
    if (id != 0 && !found) {
        throw std::runtime_error("Resources.getText(id): resource not found 0x"
                + std::to_string(id));
    }
    if (!found || !tv.string) return std::u16string();
    return std::u16string(tv.string, tv.stringLen);
}

std::u16string ResourcesImpl::getText(int id, const std::u16string& def) const {
    /* AOSP Resources.java:664 — a null probe, not a catch: def for a missing
       resource, "" (not def) for a found-but-empty string. The throwing
       getText(id) stays (TextView.setText(-1) contract). */
    TypedValue tv;
    const bool found = (id != 0) && getValue(id, &tv, true)
            && tv.type == Res_value::TYPE_STRING;
    if (!found) return def;
    return tv.string ? std::u16string(tv.string, tv.stringLen) : std::u16string();
}

// AOSP Resources.getStringArray/getIntArray/getTextArray → AssetManager
// getStringArrayResource/getIntArrayResource: a typed array resource
// (<string-array>/<integer-array>) is a bag; each entry is followed through
// @-references and then rendered per its resolved type (ints/colors/floats
// become strings for the string faces; non-int entries stay 0 for the int
// face, keeping the bag length — the Java array is zero-initialized).
static AssetManager2::SelectedValue resolveBagEntry(AssetManager2& am2,
        const ResolvedBag* bag, size_t i) {
    AssetManager2::SelectedValue v(bag, bag->entries[i]);
    if (v.type == Res_value::TYPE_REFERENCE) {
        // Follow @string/x inside the array; an unresolvable ref keeps its
        // raw value (the caller's type switch then skips/zeroes it).
        (void)am2.ResolveReference(v);
    }
    return v;
}

std::vector<std::string> ResourcesImpl::getStringArray(int id) const {
    std::vector<std::string> out;
    AssetManager2& am2 = getAssets()->getAssetManager2();
    auto bagResult = am2.GetBag((uint32_t)id);
    if (!bagResult.has_value()) return out;
    const ResolvedBag* bag = *bagResult;
    const size_t count = bag->entry_count;
    out.reserve(count);
    for (size_t i = 0; i < count; i++) {
        // AOSP getStringArrayResource: only STRING entries carry text (through
        // references); everything else is a Java null — the empty string here,
        // keeping the bag length.
        const AssetManager2::SelectedValue v = resolveBagEntry(am2, bag, i);
        if (v.type == Res_value::TYPE_STRING) {
            size_t len = 0;
            const ResStringPool* pool = am2.GetStringPoolForCookie(v.cookie);
            const char16_t* s = pool ? pool->stringAt(v.data, &len) : nullptr;
            if (s && len) { out.push_back(u16to8(s, len)); continue; }
        }
        out.emplace_back();
    }
    return out;
}

std::vector<std::u16string> ResourcesImpl::getTextArray(int id) const {
    std::vector<std::u16string> out;
    AssetManager2& am2 = getAssets()->getAssetManager2();
    auto bagResult = am2.GetBag((uint32_t)id);
    if (!bagResult.has_value()) return out;
    const ResolvedBag* bag = *bagResult;
    const size_t count = bag->entry_count;
    out.reserve(count);
    for (size_t i = 0; i < count; i++) {
        const AssetManager2::SelectedValue v = resolveBagEntry(am2, bag, i);
        if (v.type == Res_value::TYPE_STRING) {
            size_t len = 0;
            const ResStringPool* pool = am2.GetStringPoolForCookie(v.cookie);
            const char16_t* s = pool ? pool->stringAt(v.data, &len) : nullptr;
            if (s && len) { out.emplace_back(s, len); continue; }
        }
        out.emplace_back();
    }
    return out;
}

std::vector<int> ResourcesImpl::getIntArray(int id) const {
    std::vector<int> out;
    AssetManager2& am2 = getAssets()->getAssetManager2();
    auto bagResult = am2.GetBag((uint32_t)id);
    if (!bagResult.has_value()) return out;
    const ResolvedBag* bag = *bagResult;
    const size_t count = bag->entry_count;
    out.resize(count, 0);   // Java int[] is zero-initialized; non-int entries stay 0
    for (size_t i = 0; i < count; i++) {
        const AssetManager2::SelectedValue v = resolveBagEntry(am2, bag, i);
        if (v.type >= Res_value::TYPE_FIRST_INT && v.type <= Res_value::TYPE_LAST_INT) {
            out[i] = (int)v.data;
        }
    }
    return out;
}

int ResourcesImpl::getInteger(int id) const {
    TypedValue tv;
    if (!getValue(id, &tv, true)) return 0;
    if (tv.type >= Res_value::TYPE_FIRST_INT && tv.type <= Res_value::TYPE_LAST_INT) {
        return (int)tv.data;
    }
    if (tv.type == Res_value::TYPE_INT_BOOLEAN) {
        return tv.data != 0 ? 1 : 0;
    }
    return 0;
}

bool ResourcesImpl::getBoolean(int id) const {
    TypedValue tv;
    if (!getValue(id, &tv, true)) return false;
    if (tv.type == Res_value::TYPE_INT_BOOLEAN) {
        return tv.data != 0;
    }
    if (tv.type >= Res_value::TYPE_FIRST_INT && tv.type <= Res_value::TYPE_LAST_INT) {
        return tv.data != 0;
    }
    return false;
}

float ResourcesImpl::getFloat(int id) const {
    TypedValue tv;
    if (!getValue(id, &tv, true)) return 0.0f;
    if (tv.type == Res_value::TYPE_FLOAT) {
        return tv.getFloat();
    }
    if (tv.type >= Res_value::TYPE_FIRST_INT && tv.type <= Res_value::TYPE_LAST_INT) {
        return (float)(int)tv.data;
    }
    return 0.0f;
}

int ResourcesImpl::getColor(int id) const {
    TypedValue tv;
    if (!getValue(id, &tv, true)) return 0;
    if (tv.type >= Res_value::TYPE_FIRST_COLOR_INT && tv.type <= Res_value::TYPE_LAST_COLOR_INT){
        return (int)tv.data;
    }
    if (tv.type == Res_value::TYPE_INT_HEX) {
        return (int)tv.data;
    }
    return 0;
}

float ResourcesImpl::getDimension(int id) const {
    TypedValue tv;
    if (!getValue(id, &tv, true) || tv.type != Res_value::TYPE_DIMENSION) return 0.0f;
    return tv.complexToDimension(mMetrics);
}

int ResourcesImpl::getDimensionPixelOffset(int id) const {
    TypedValue tv;
    if (!getValue(id, &tv, true) || tv.type != Res_value::TYPE_DIMENSION) return 0;
    return tv.complexToDimensionPixelOffset(mMetrics);
}

int ResourcesImpl::getDimensionPixelSize(int id) const {
    TypedValue tv;
    if (!getValue(id, &tv, true) || tv.type != Res_value::TYPE_DIMENSION) return 0;
    return tv.complexToDimensionPixelSize(mMetrics);
}

float ResourcesImpl::getFraction(int id, float base, float pbase) const {
    TypedValue tv;
    if (!getValue(id, &tv, true) || tv.type != Res_value::TYPE_FRACTION) return 0.0f;
    const float f = cdroid::complexToFloat(tv.data);
    const int unit = (tv.data >> Res_value::COMPLEX_UNIT_SHIFT) & Res_value::COMPLEX_UNIT_MASK;
    return (unit == Res_value::COMPLEX_UNIT_FRACTION_PARENT) ? f * pbase : f * base;
}

namespace {

// aapt2's builtin plural map keys — the API-1-era android attrs emitted
// verbatim as the map keys of every compiled <plurals> entry (verified
// against a six-quantity test arsc and deskclock's own pak: one=0x01000006,
// other=0x01000004).
constexpr uint32_t kPluralAttrZero  = 0x01000005;
constexpr uint32_t kPluralAttrOne   = 0x01000006;
constexpr uint32_t kPluralAttrTwo   = 0x01000007;
constexpr uint32_t kPluralAttrFew   = 0x01000008;
constexpr uint32_t kPluralAttrMany  = 0x01000009;
constexpr uint32_t kPluralAttrOther = 0x01000004;

// PluralRuleType (i18n/types.h) enum order → plural map key. -1 (PluralFormat
// init failure) and unknown values land on OTHER.
uint32_t pluralAttrForIndex(int index) {
    switch (index) {
    case i18n::PluralRuleType::ZERO: return kPluralAttrZero;
    case i18n::PluralRuleType::ONE:  return kPluralAttrOne;
    case i18n::PluralRuleType::TWO:  return kPluralAttrTwo;
    case i18n::PluralRuleType::FEW:  return kPluralAttrFew;
    case i18n::PluralRuleType::MANY: return kPluralAttrMany;
    default:                          return kPluralAttrOther;
    }
}

} // namespace

// AOSP ResourcesImpl.getQuantityText: read the plurals bag and take the
// entry keyed by the locale's plural class for `quantity`, retrying the
// OTHER slot before giving up (AOSP throws NotFoundException there — this
// port returns the empty string, the getText convention). The plural class
// comes from the i18n CLDR engine (PluralFormat over the i18n.dat rule
// data — the machinery MeasureFormat already uses); AOSP's analog is
// NativePluralRules over ICU, and a locale without rule data classifies as
// OTHER in both.
std::u16string ResourcesImpl::getQuantityText(int id, int quantity) const {
    AssetManager2& am2 = getAssets()->getAssetManager2();
    auto bagResult = am2.GetBag((uint32_t)id);
    if (!bagResult.has_value()) return std::u16string();
    const ResolvedBag* bag = *bagResult;

    const Locale& locale = getConfiguration().getLocales().get(0);
    uint32_t wanted = kPluralAttrOther;
    if (!locale.getLanguage().empty()) {
        i18n::LocaleInfo localeInfo(locale.getLanguage().c_str(), locale.getScript().c_str(),
                                    locale.getCountry().c_str());
        i18n::I18nStatus status = i18n::I18nStatus::ISUCCESS;
        i18n::PluralFormat pluralFormat(localeInfo, status);
        if (status == i18n::I18nStatus::ISUCCESS) {
            wanted = pluralAttrForIndex(pluralFormat.GetPluralRuleIndex(quantity, status));
        }
    }

    const uint32_t attrs[2] = { wanted, kPluralAttrOther };
    for (uint32_t attr : attrs) {
        for (size_t i = 0; i < bag->entry_count; i++) {
            if (bag->entries[i].key != attr) continue;
            const Res_value& v = bag->entries[i].value;
            if (v.dataType != Res_value::TYPE_STRING) continue;
            size_t len = 0;
            const ResStringPool* pool = am2.GetStringPoolForCookie(bag->entries[i].cookie);
            const char16_t* s = pool ? pool->stringAt(v.data, &len) : nullptr;
            if (s && len) return std::u16string(s, len);
        }
        if (wanted == kPluralAttrOther) break;   // no OTHER→OTHER double pass
    }
    return std::u16string();
}

std::string ResourcesImpl::getQuantityString(int id, int quantity) const {
    const std::u16string text = getQuantityText(id, quantity);
    return text.empty() ? std::string() : u16to8(text.c_str(), text.size());
}

bool ResourcesImpl::pathOf(int id, std::string* out) const {
    TypedValue tv;
    if (!getValue(id, &tv, true) || tv.type != Res_value::TYPE_STRING) return false;
    if (out) *out = u16to8(tv.string, tv.stringLen);
    return true;
}

// Open an arsc-recorded file path against the pak layout. Two normalizations
// (candidates generated by androidfw pakPathCandidates):
//  - arsc paths carry the "res/" prefix, pakbuilder strips it when packing
//    (pak holds "layout/main.xml", not "res/layout/main.xml"). Retry without
//    the prefix so binary getXml(int) / openRawResource(int) resolve the same
//    way text inflate always has.
//  - aapt2 auto-appends a "-vN" version suffix to config-qualified dirs
//    (drawable-hdpi -> "drawable-hdpi-v4") — standard apk layout, unaffected by
//    manifest/uses-sdk or --min-sdk-version — while the pak stores the source
//    dir name. Retry with "-vN" stripped from directory segments so
//    hdpi/land/... resources open without repacking.
Asset* ResourcesImpl::openPakPath(const std::string& path) const {
    std::vector<std::string> cands;
    pakPathCandidates(path, cands);
    for (const auto& c : cands) {
        Asset* a = mAssets->openNonAsset(c.c_str(), Asset::ACCESS_BUFFER);
        if (a) return a;
    }
    return nullptr;
}

Asset* ResourcesImpl::openByStringId(int id) const {
    std::string path;
    if (!pathOf(id, &path) || path.empty()) return nullptr;
    return openPakPath(path);
}

Asset* ResourcesImpl::openRawResource(int id, TypedValue* outValue) const {
    TypedValue tv;
    if (!getValue(id, &tv, true)) return nullptr;
    if (outValue != nullptr) *outValue = tv;
    if (tv.type != Res_value::TYPE_STRING) return nullptr;
    const std::string path = u16to8(tv.string, tv.stringLen);
    if (path.empty()) return nullptr;
    return openPakPath(path);
}

Asset* ResourcesImpl::getXml(int id) const {
    return openByStringId(id);
}

std::unique_ptr<XmlPullParser> ResourcesImpl::loadXmlResourceParser(int resid) const {
    // ID-based path: fetch the bytes via the resource face.
    Asset* asset = getXml(resid);
    // AOSP throws NotFoundException for a nonzero id that fails to load
    // (runtime_error is the house stand-in); -1 included (the CTS
    // getAnimation/getLayout legs and inflate(invalidId) all expect it). 0
    // is CDROID's nameless/no-id fallback and stays on the empty-parser
    // fallthrough (BadgeDrawable's attr-miss resolution lands there).
    if (asset == nullptr && resid != 0) {
        throw std::runtime_error("Resource ID #0x" + std::to_string((uint32_t)resid)
                + " not found");
    }
    std::unique_ptr<XmlPullParser> parser;
    if(asset){
        const off64_t sz = asset->getLength();
        // ONE materialization: the vector XmlBlock ends up owning. The old
        // buf -> istringstream -> detect read-back -> vector chain copied
        // the bytes four times per inflate.
        std::vector<uint8_t> buf((size_t)(sz > 0 ? sz : 0));
        if (sz > 0) asset->read(buf.data(), (size_t)sz);
        delete asset;
        parser = XmlPullParser::detectAndCreate(mCtx, std::move(buf), std::to_string(resid));
    } else {
        parser = XmlPullParser::detectAndCreate(mCtx, nullptr, std::to_string(resid));
    }
    // AOSP XmlBlock.Parser carries its source resource id for
    // Resources.getAttributeSetSourceResId.
    if (auto* blockParser = dynamic_cast<XmlBlock::Parser*>(parser.get()))
        blockParser->setSourceResId((uint32_t)resid);
    if (dynamic_cast<const XmlBlock::Parser*>(parser.get()) == nullptr) {
        // Paks are binary-only since the res/ unification (text-mode paks are
        // retired): text bytes here mean a broken or stale pak. Keep the
        // (END_DOCUMENT-primed) parser for null-safety — callers next()
        // blindly — but fail loud.
        LOGE("getXml(0x%x): text XML in a binary-only pak (stale pak?)", resid);
    }
    return parser;
}

// ---- GUI-object factories: ResourcesImpl owns the AOSP mDrawableCache /
// mComplexColorCache + loadDrawable/loadComplexColor (cairo + the Context
// inflation bridge are available now that ResourcesImpl is in the cdroid
// target). Defined here: DrawableCache/ColorStateListCache own GUI types
// (Drawable::ConstantState is nested; ColorStateList) the header can only
// forward-declare. ----

// AOSP ThemedResourceCache key: (resource id, theme). The engine ADDRESS is
// not a safe theme identity — Assets::setTheme() rebuilds the engine with
// delete+new and the allocator typically hands the same block back, so a
// toggled theme would collide with (and be served) the previous theme's
// cached drawables/CSLs. Key on the theme's monotonic generation instead.
static uint64_t themedCacheKey(int id, const void* themeEngine) {
    const uint64_t theme = themeEngine
            ? static_cast<const cdroid::Theme*>(themeEngine)->cacheGeneration()
            : 0;
    return (theme << 32) | (uint32_t)id;
}

// AOSP DrawableCache: the drawable cache key carries the density alongside
// the theme generation (themedCacheKey packs theme+id only — the CSL/animator
// caches share it and have no density axis). Layout: theme:48 | density:16 |
// id:32; a uint32 generation never overruns 48 bits.
static uint64_t drawableCacheKey(int id, int density, const void* themeEngine) {
    const uint64_t theme = themeEngine
            ? static_cast<const cdroid::Theme*>(themeEngine)->cacheGeneration()
            : 0;
    return (theme << 48) | ((uint64_t)(density & 0xFFFF) << 32) | (uint32_t)id;
}

// AOSP ThemedResourceCache.pruneLocked(): drop entries whose generation no
// longer belongs to any live theme (dead dialogs/popup themes, superseded
// mutations). Lazy on two gates, like AOSP's shouldPrune() size threshold:
// the registry revision must have advanced AND the map must have grown past
// the threshold — below it the retained retired entries are bounded-small
// and every put skips the walk. Unthemed keys (generation 0) always stay.
// The live set is snapshotted once under a single registry lock; the walk
// itself stays off the registry mutex.
template <typename EntryMap>
static void PruneRetiredThemedGenerations(EntryMap& entries, uint64_t& prunedVersion) {
    static constexpr size_t kPruneThreshold = 64;
    const uint64_t version = Theme::CacheGenerationRegistryVersion();
    if (version == prunedVersion) return;
    if (entries.size() < kPruneThreshold) return;   // not updating prunedVersion: retry when grown
    prunedVersion = version;
    std::unordered_set<uint32_t> live;
    Theme::CollectLiveCacheGenerations(live);
    for (auto it = entries.begin(); it != entries.end();) {
        const uint32_t generation = static_cast<uint32_t>(it->first >> 32);
        if (generation != 0 && live.count(generation) == 0) {
            it = entries.erase(it);
        } else {
            ++it;
        }
    }
}

// Same lazy gates, but the entry callback owns the erasure bookkeeping — the
// DrawableCache must also drop its LRU node and unwind its byte accounting
// when the prune retires an entry (MAJOR-2), and its key layout puts the
// theme generation in the HIGH 16 bits (drawableCacheKey: theme<<48), not at
// >>32 like the plain map caches — decoding it there would retire every
// themed entry the moment the 64-entry prune gate opened (MAJOR-1). The
// generationFor callback lets each cache decode its own key layout.
template <typename EntryMap, typename ShouldDrop, typename OnErase>
static void PruneRetiredThemedGenerationsCb(EntryMap& entries, uint64_t& prunedVersion,
                                            ShouldDrop shouldDrop, OnErase onErase) {
    static constexpr size_t kPruneThreshold = 64;
    const uint64_t version = Theme::CacheGenerationRegistryVersion();
    if (version == prunedVersion) return;
    if (entries.size() < kPruneThreshold) return;
    prunedVersion = version;
    std::unordered_set<uint32_t> live;
    Theme::CollectLiveCacheGenerations(live);
    for (auto it = entries.begin(); it != entries.end();) {
        if (shouldDrop(it->first, live)) {
            onErase(it->second);
            it = entries.erase(it);
        } else {
            ++it;
        }
    }
}

class ResourcesImpl::DrawableCache {
public:
    DrawableCache() {
        // 1/16 of physical RAM (Android's LruCache bitmap guidance); clamp to
        // [8MB, 64MB] so tiny and huge boards both get a sane budget.
        const long pages = sysconf(_SC_PHYS_PAGES);
        const long pageSize = sysconf(_SC_PAGE_SIZE);
        const uint64_t bytes = (pages > 0 && pageSize > 0)
                ? (uint64_t)pages * (uint64_t)pageSize / 16 : 0;
        mBudget = bytes ? std::min<uint64_t>(std::max<uint64_t>(bytes, 8u << 20), 64u << 20)
                        : (16u << 20);
    }

    void clear() {   // AOSP onConfigurationChange drops entries
        std::lock_guard<std::mutex> lock(mMutex);
        mEntries.clear();
        mLru.clear();
        mBytes = 0;
    }

    // Test hook: shrink the budget so the eviction path is observable on big
    // hosts (the real budget is 1/16 RAM clamped [8,64]MB — x64 boards never
    // fill it with framework drawables). Returns the previous budget.
    uint64_t setBudgetForTest(uint64_t bytes) { std::lock_guard<std::mutex> lock(mMutex); const uint64_t old = mBudget; mBudget = bytes; return old; }
    uint64_t cachedBytesForTest() const { std::lock_guard<std::mutex> lock(mMutex); return mBytes; }
    size_t cachedCountForTest() const { std::lock_guard<std::mutex> lock(mMutex); return mEntries.size(); }

    std::shared_ptr<Drawable::ConstantState> get(uint64_t key) {
        std::lock_guard<std::mutex> lock(mMutex);
        auto it = mEntries.find(key);
        if (it == mEntries.end()) return nullptr;
        // LRU bump: move to the back (most recently used).
        it->second.lruIt->second = mLru.back().second + 1;   // monotonic stamp
        mLru.splice(mLru.end(), mLru, it->second.lruIt);
        it->second.lruIt = std::prev(mLru.end());
        return it->second.cs;
    }

    void put(uint64_t key, const std::shared_ptr<Drawable::ConstantState>& cs) {
        if (!cs) return;
        const uint64_t bytes = 16 + estimateBytes(cs);
        std::lock_guard<std::mutex> lock(mMutex);
        auto it = mEntries.find(key);
        if (it != mEntries.end()) {   // replace: drop the old entry's accounting
            mBytes -= it->second.bytes;
            mLru.erase(it->second.lruIt);
            mEntries.erase(it);
        }
        mLru.emplace_back(key, mLru.empty() ? 1 : mLru.back().second + 1);
        Entry e{cs, bytes, std::prev(mLru.end())};
        mEntries.emplace(key, std::move(e));
        mBytes += bytes;
        evictIfNeeded();
        pruneRetired();
    }

private:
    struct Entry {
        std::shared_ptr<Drawable::ConstantState> cs;
        uint64_t bytes;
        std::list<std::pair<uint64_t, uint64_t>>::iterator lruIt;   // (key, stamp)
    };

    // MAJOR-1/MAJOR-2 (review): the plain-map prune decodes the generation
    // at >>32, but THIS cache's key packs it at <<48 (drawableCacheKey) —
    // every themed entry would look retired and die once the 64-entry gate
    // opened. And erasing from mEntries alone orphans the LRU node and leaks
    // the byte accounting. Use the callback variant with this cache's own key
    // decoder and full bookkeeping on erase.
    void pruneRetired() {
        PruneRetiredThemedGenerationsCb(mEntries, mPrunedVersion,
            [](uint64_t key, const std::unordered_set<uint32_t>& live) {
                const uint32_t generation = static_cast<uint32_t>(key >> 48);
                return generation != 0 && live.count(generation) == 0;
            },
            [this](Entry& e) {
                mBytes -= e.bytes;
                mLru.erase(e.lruIt);
            });
    }

    static uint64_t estimateBytes(const std::shared_ptr<Drawable::ConstantState>& cs) {
        return cs->estimateMemoryBytes();
    }

    void evictIfNeeded() {
        while (mBytes > mBudget && mLru.size() > 1) {   // never evict the just-put entry
            const uint64_t victim = mLru.front().first;
            auto it = mEntries.find(victim);
            if (it == mEntries.end()) { mLru.pop_front(); continue; }
            mBytes -= it->second.bytes;
            mEntries.erase(it);
            mLru.pop_front();
        }
    }

    // Java's ThemedResourceCache holds WeakReferences that the GC keeps alive
    // until memory pressure — a C++ weak_ptr dies the instant the caller's
    // prototype goes away, so the "load → clone → delete" pattern
    // (Context.getDrawable → newDrawable → delete proto) re-decoded the whole
    // image on every lookup (PNG inflate + per-pixel transparency scan).
    // The behavioral translation of GC-soft is strong refs + pressure
    // eviction: a byte-budgeted LRU (Android's own LruCache bitmap guidance,
    // 1/16 RAM clamped [8,64]MB). Configuration change clears the table;
    // retired theme generations prune via the callback variant above.
    // AOSP guards ThemedResourceCache with synchronized — CDROID reads can
    // arrive from AsyncLayoutInflater worker threads, so the three mutation
    // points (get/put/clear) share this short-critical-section mutex; it is
    // NOT recursive: prune/evict run under put's lock.
    std::unordered_map<uint64_t, Entry> mEntries;
    std::list<std::pair<uint64_t, uint64_t>> mLru;   // front = least recent
    uint64_t mBytes = 0;
    uint64_t mBudget;
    uint64_t mPrunedVersion = 0;
    mutable std::mutex mMutex;
};

class ResourcesImpl::ColorStateListCache {
public:
    void clear() { mEntries.clear(); }   // AOSP onConfigurationChange drops entries
    std::shared_ptr<ColorStateList> get(uint64_t key) const {
        auto it = mEntries.find(key);
        return it == mEntries.end() ? nullptr : it->second;
    }
    void put(uint64_t key, const std::shared_ptr<ColorStateList>& csl) {
        if (csl) mEntries[key] = csl;
        PruneRetiredThemedGenerations(mEntries, mPrunedVersion);
    }
private:
    std::unordered_map<uint64_t, std::shared_ptr<ColorStateList>> mEntries;
    uint64_t mPrunedVersion = 0;
};

// AOSP ConfigurationBoundResourceCache<Animator> / <StateListAnimator> on
// ResourcesImpl. Entries are ConstantStates; getInstance == get + newInstance,
// so callers NEVER receive the cached source animator (AOSP: "create a new
// animator so that cached version is never used by the user"). Shared (not
// weak) storage: the ConstantState is the sole owner of the source animator —
// a weak entry would expire the moment the put() call returns.
class ResourcesImpl::AnimatorCache {
public:
    void clear() { mEntries.clear(); }   // AOSP onConfigurationChange drops entries
    std::shared_ptr<ConstantState<Animator*>> get(uint64_t key) const {
        auto it = mEntries.find(key);
        return it == mEntries.end() ? nullptr : it->second;
    }
    void put(uint64_t key, const std::shared_ptr<ConstantState<Animator*>>& cs) {
        if (cs) mEntries[key] = cs;
        PruneRetiredThemedGenerations(mEntries, mPrunedVersion);
    }
private:
    std::unordered_map<uint64_t, std::shared_ptr<ConstantState<Animator*>>> mEntries;
    uint64_t mPrunedVersion = 0;
};

class ResourcesImpl::StateListAnimatorCache {
public:
    void clear() { mEntries.clear(); }   // AOSP onConfigurationChange drops entries
    std::shared_ptr<ConstantState<StateListAnimator*>> get(uint64_t key) const {
        auto it = mEntries.find(key);
        return it == mEntries.end() ? nullptr : it->second;
    }
    void put(uint64_t key, const std::shared_ptr<ConstantState<StateListAnimator*>>& cs) {
        if (cs) mEntries[key] = cs;
        PruneRetiredThemedGenerations(mEntries, mPrunedVersion);
    }
private:
    std::unordered_map<uint64_t, std::shared_ptr<ConstantState<StateListAnimator*>>> mEntries;
    uint64_t mPrunedVersion = 0;
};

// AOSP ResourcesImpl.updateConfiguration(config, metrics, compat): apply the
// new configuration; the change bits drive resource-variant reselection
// (arsc setParameters) and resource-cache invalidation.
void ResourcesImpl::updateConfiguration(const Configuration* config, const DisplayMetrics* metrics) {
    if (metrics != nullptr) mMetrics = *metrics;
    const int changes = calcConfigChanges(config);
    if (config != nullptr) mConfiguration = *config;

    // AOSP updateConfigurationImpl: if even after the update there are no
    // Locales set, grab the default locales. And when the locale list changed
    // and has more than one entry, pick the best match among the locales the
    // resources actually carry (getNonSystemLocales→getLocales upstream; the
    // LocaleConfig/default-locale Flags path is not ported), reordering the
    // configuration so the best locale becomes primary.
    bool localesChanged = false;
    LocaleList locales = mConfiguration.getLocales();
    if (locales.isEmpty()) {
        locales = LocaleList::getDefault();
        mConfiguration.setLocales(locales);
        localesChanged = true;
    }
    if ((changes & Configuration::CONFIG_LOCALE) != 0 && locales.size() > 1) {
        std::vector<std::string> availableLocales = mAssets->getLocales();
        if (LocaleList::isPseudoLocalesOnly(&availableLocales)) {
            availableLocales.clear();
        }
        if (!availableLocales.empty()) {
            const Locale bestLocale = locales.getFirstMatchWithEnglishSupported(availableLocales);
            if (!bestLocale.getLanguage().empty() && !(bestLocale == locales.get(0))) {
                mConfiguration.setLocales(LocaleList(bestLocale, &locales));
                localesChanged = true;
            }
        }
    }
    if (changes == 0 && !localesChanged) return;

    // AOSP: metrics follow densityDpi / fontScale.
    if (mConfiguration.densityDpi != Configuration::DENSITY_DPI_UNDEFINED) {
        mMetrics.densityDpi = mConfiguration.densityDpi;
        // AOSP: mMetrics.density = densityDpi * DENSITY_DEFAULT_SCALE (the
        // scale is dpi→density = 1/160; a stray reciprocal here made density
        // 160*160=25600 and every sp dimen 25600x too large).
        mMetrics.density = mConfiguration.densityDpi * DisplayMetrics::DENSITY_DEFAULT_SCALE;
    }
    mMetrics.scaledDensity = mMetrics.density *
            (mConfiguration.fontScale != 0 ? mConfiguration.fontScale : 1.0f);

    // AOSP mAssets.setConfigurationInternal(...): reselect resource variants.
    ResTable_config cfg = toResTableConfig(mConfiguration, mMetrics);
    mAssets->setConfiguration(cfg);
    *mConfig = cfg;

    // AOSP: mDrawableCache/mColorDrawableCache/mComplexColorCache/...
    // .onConfigurationChange(changes) — CDROID drops the cached entries.
    if (mDrawableCache) mDrawableCache->clear();
    if (mColorStateListCache) mColorStateListCache->clear();
    // AOSP mAnimatorCache/mStateListAnimatorCache.onConfigurationChange(changes)
    // — ConfigurationBoundResourceCache prunes by changingConfigs and bumps its
    // generation; CDROID drops the entries wholesale (same policy as above).
    if (mAnimatorCache) mAnimatorCache->clear();
    if (mStateListAnimatorCache) mStateListAnimatorCache->clear();
}

// AOSP ResourcesImpl.getAnimatorCache().getInstance(id, resources, theme): a
// hit already applies newInstance(), so callers never receive the cached
// source animator ("create a new animator so that cached version is never
// used by the user").
Animator* ResourcesImpl::obtainCachedAnimator(int id, const void* themeEngine) const {
    if (!mAnimatorCache) return nullptr;
    const std::shared_ptr<ConstantState<Animator*>> cs =
            mAnimatorCache->get(themedCacheKey(id, themeEngine));
    return cs ? cs->newInstance() : nullptr;
}

void ResourcesImpl::cacheAnimator(int id, const void* themeEngine,
        const std::shared_ptr<ConstantState<Animator*>>& cs) const {
    if (mAnimatorCache) mAnimatorCache->put(themedCacheKey(id, themeEngine), cs);
}

StateListAnimator* ResourcesImpl::obtainCachedStateListAnimator(int id, const void* themeEngine) const {
    if (!mStateListAnimatorCache) return nullptr;
    const std::shared_ptr<ConstantState<StateListAnimator*>> cs =
            mStateListAnimatorCache->get(themedCacheKey(id, themeEngine));
    return cs ? cs->newInstance() : nullptr;
}

void ResourcesImpl::cacheStateListAnimator(int id, const void* themeEngine,
        const std::shared_ptr<ConstantState<StateListAnimator*>>& cs) const {
    if (mStateListAnimatorCache) mStateListAnimatorCache->put(themedCacheKey(id, themeEngine), cs);
}

// AOSP Resources.getDrawable(id) → getDrawableForDensity(id, 0).
uint64_t ResourcesImpl::setDrawableCacheBudgetForTest(uint64_t bytes) {
    return mDrawableCache->setBudgetForTest(bytes);
}
uint64_t ResourcesImpl::drawableCacheBytesForTest() const {
    return mDrawableCache->cachedBytesForTest();
}
size_t ResourcesImpl::drawableCacheCountForTest() const {
    return mDrawableCache->cachedCountForTest();
}

cdroid::Drawable* ResourcesImpl::getDrawable(int id, int density, const void* themeEngine) const {
    return getDrawableForDensity(id, density, themeEngine);
}

// AOSP Resources.getDrawableForDensity(id, density) → ResourcesImpl.loadDrawable:
//   1. cache hit → ConstantState::newDrawable()        (mDrawableCache)
//   2. getValue(id) → TypedValue
//   3. TYPE_FIRST/LAST_COLOR_INT → ColorDrawable(data)  (AOSP isColorDrawable)
//   4. TYPE_STRING (file/xml) → inflate via Context     (loadDrawableForCookie)
//   5. cache the ConstantState, return the drawable
cdroid::Drawable* ResourcesImpl::getDrawableForDensity(int id, int density, const void* themeEngine) const {
    if (id == 0 || mCtx == nullptr) return nullptr;
    if (mDrawableCache) {
        // AOSP cache hit (ResourcesImpl.java:787 / DrawableCache.getInstance):
        // cs.newDrawable(wrapper) — the target Resources is handed to the clone
        // so density-dependent drawables resolve against it (no-arg would keep
        // the state's source density). The key carries the density (AOSP
        // DrawableCache), so the ldpi/mdpi/hdpi variants cache independently.
        if (auto cs = mDrawableCache->get(drawableCacheKey(id, density, themeEngine))) {
            Drawable* cached = cs->newDrawable(&mCtx->getResources());
            // AOSP Drawable.getChangingConfigurations() ORs the constant state's
            // bits in; the port's face reads only the instance field, so seed it
            // from the state the cache stored them in.
            cached->setChangingConfigurations(cs->getChangingConfigurations());
            return cached;
        }
    }
    TypedValue value;
    // AOSP getDrawableForDensity: a non-zero density overrides the config the
    // value is selected against (ResourcesImpl.getValueForDensity).
    const bool have = (density != 0)
            ? getValueForDensity(id, density, &value, true)
            : getValue(id, &value, true);
    if (!have) return nullptr;
    Drawable* d = nullptr;
    if (value.type >= TypedValue::TYPE_FIRST_COLOR_INT &&
        value.type <= TypedValue::TYPE_LAST_COLOR_INT) {
        d = new ColorDrawable(value.data);
    } else if (value.type == TypedValue::TYPE_STRING) {
        // AOSP loadDrawableForCookie: ResourcesImpl loads the file drawable ITSELF
        // (opens by id, inflates) — not via Context.getDrawable(string). value.string
        // is the file path; .xml → DrawableInflater (id-based parser + inflateFromXml,
        // which already takes Resources&), else → ImageDecoder::decodeDrawable(id).
        // AOSP ResourcesImpl.loadDrawable delegates TYPE_STRING entirely to
        // DrawableInflater.loadDrawableForDensity: .xml inflates through the
        // caller's theme (android-36 threads it into inflate; a null theme
        // keeps ?attr values pending for a later applyTheme()), other files
        // decode through ImageDecoder (createSource(Resources, id)).
        // AOSP ResourcesImpl.loadDrawable wraps the inflate in
        // `catch (Exception e) → NotFoundException`: any XML failure (unknown
        // tag, broken child, the recursion bound on self-referencing
        // drawables) fails the whole load. The port's not-found contract is
        // a null return, so catch here instead of throwing.
        try {
            if (themeEngine) {
                Resources::Theme themed(mCtx->getResources(),
                                        const_cast<void*>(themeEngine));
                d = DrawableInflater::loadDrawableForDensity(mCtx->getResources(), value, id, density, &themed);
            } else {
                d = DrawableInflater::loadDrawableForDensity(mCtx->getResources(), value, id, density, nullptr);
            }
        } catch (const std::exception& e) {
            LOGW("drawable 0x%x inflate failed: %s", id, e.what());
            d = nullptr;
        }
    }
    if (d) {
        // AOSP cacheDrawable: cs.setChangingConfigurations(value.changingConfigurations)
        // before caching — the drawable reports its config-varying bits through
        // the state from then on (testChangingConfiguration).
        d->setChangingConfigurations(value.changingConfigurations);
        if (mDrawableCache) {
            // getConstantState() snapshots the instance bits into the state
            // (ColorDrawable does this sync itself), so the cache stores them.
            mDrawableCache->put(drawableCacheKey(id, density, themeEngine), d->getConstantState());
        }
    }
    return d;
}

// AOSP Resources.getColorStateList(id) → loadComplexColor (CSL branch). The
// cached instance (shared_ptr) keeps the ColorStateList alive.
std::shared_ptr<cdroid::ColorStateList> ResourcesImpl::getColorStateList(int id, const void* themeEngine) const {
    auto cc = loadComplexColor(id, themeEngine);
    return cc ? std::dynamic_pointer_cast<ColorStateList>(cc) : nullptr;
}

// AOSP ResourcesImpl.loadComplexColor:
//   1. cache hit → return cached instance              (mColorStateListCache)
//   2. getValue(id) → TypedValue
//   3. TYPE_FIRST/LAST_COLOR_INT → valueOf(data)        (getColorStateListFromInt)
//   4. TYPE_STRING (xml) → createFromXml(theme)          (loadComplexColorForCookie)
//   5. cache the instance, return it
std::shared_ptr<cdroid::ComplexColor> ResourcesImpl::loadComplexColor(int id, const void* themeEngine) const {
    if (id == 0 || mCtx == nullptr) return nullptr;
    if (mColorStateListCache) {
        if (auto csl = mColorStateListCache->get(themedCacheKey(id, themeEngine))) return csl;
    }
    TypedValue value;
    if (!getValue(id, &value, true)) return nullptr;
    std::shared_ptr<ColorStateList> csl;
    if (value.type >= TypedValue::TYPE_FIRST_COLOR_INT &&
        value.type <= TypedValue::TYPE_LAST_COLOR_INT) {
        csl = ColorStateList::valueOf(value.data);
    } else {
        // Binary face: load by resource id (getXml → openByStringId strips the
        // arsc's "res/" prefix). The string ctor can't open "pkg:type/key" refs
        // from a binary pak (no text path table). AOSP passes the theme into
        // createFromXml so ?attr inside the selector resolves against it.
        try {
            auto parser = loadXmlResourceParser(id);
            // Wrap the caller's engine handle in the Theme view (same shape as
            // the themed drawable load above) for ColorStateList::createFromXml.
            Resources::Theme themed(mCtx->getResources(), const_cast<void*>(themeEngine));
            csl = ColorStateList::createFromXml(mCtx->getResources(), *parser,
                                                themeEngine ? &themed : nullptr);
        } catch (const std::exception&) {
            csl = nullptr;
        }
    }
    if (csl && mColorStateListCache) {
        mColorStateListCache->put(themedCacheKey(id, themeEngine), csl);
    }
    return csl;
}

cdroid::Typeface* ResourcesImpl::getFont(int id) const {
    // AOSP Resources.getFont body: resolve the value, then loadFont.
    TypedValue value;
    getValue(id, &value, true);
    return loadFont(nullptr, value, id);
}

// AOSP ResourcesImpl.loadFont(Resources, TypedValue, id). Font resources are
// arsc string values; an .xml value is a <font-family> document
// (FontResourcesParser -> Typeface.createFromResources), anything else a raw
// font file. Not-found/broken input fails closed as nullptr — the port's
// stand-in for AOSP's NotFoundException/RuntimeException (both are
// RuntimeException on the CTS side).
cdroid::Typeface* ResourcesImpl::loadFont(const Resources* wrapper, const TypedValue& value, int id) const {
    if (value.type != Res_value::TYPE_STRING) return nullptr;
    std::string path = u16to8(value.string, value.stringLen);
    // AOSP: a value not rooted in the resource tree is not a font resource —
    // plain family names ("sans-serif") that reached here through a string
    // attr return null instead of routing into the asset loader.
    if (path.find('/') == std::string::npos) return nullptr;
    if (path.size() >= 3 && path.compare(path.size() - 3, 3, "xml") == 0) {
        try {
            auto parser = loadXmlResourceParser(id);
            auto entry = cdroid::FontResourcesParser::parse(parser.get(), wrapper);
            if (!entry) return nullptr;
            return cdroid::Typeface::createFromResources(entry.get(), path);
        } catch (const std::exception& e) {  // AOSP XmlPullParserException / IOException
            LOGW("Failed to parse xml font resource %s: %s", path.c_str(), e.what());
            return nullptr;
        }
    }
    return cdroid::Typeface::createFromResourcePath(path);
}

cdroid::Movie* ResourcesImpl::getMovie(int /*id*/) const {
    return nullptr;
}

