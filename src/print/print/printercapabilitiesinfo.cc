/* Port of android.print.PrinterCapabilitiesInfo (android-35). */
#include <print/printercapabilitiesinfo.h>

#include <print/printerid.h>

#include <functional>
#include <stdexcept>

namespace cdroid {
namespace print {

// Out-of-line definitions for odr-safety.
const int32_t PrinterCapabilitiesInfo::DEFAULT_UNDEFINED;
const int32_t PrinterCapabilitiesInfo::PROPERTY_MEDIA_SIZE;
const int32_t PrinterCapabilitiesInfo::PROPERTY_RESOLUTION;
const int32_t PrinterCapabilitiesInfo::PROPERTY_COLOR_MODE;
const int32_t PrinterCapabilitiesInfo::PROPERTY_DUPLEX_MODE;
const int32_t PrinterCapabilitiesInfo::PROPERTY_COUNT;

PrinterCapabilitiesInfo::PrinterCapabilitiesInfo() {
    for (int32_t i = 0; i < PROPERTY_COUNT; i++) {
        mDefaults[i] = DEFAULT_UNDEFINED;
    }
}

PrinterCapabilitiesInfo::PrinterCapabilitiesInfo(const PrinterCapabilitiesInfo& prototype) {
    copyFrom(prototype);
}

PrinterCapabilitiesInfo& PrinterCapabilitiesInfo::operator=(const PrinterCapabilitiesInfo& other) {
    copyFrom(other);
    return *this;
}

void PrinterCapabilitiesInfo::copyFrom(const PrinterCapabilitiesInfo& other) {
    if (this == &other) {
        return;
    }

    mMinMargins = other.mMinMargins;
    mMediaSizes = other.mMediaSizes;
    mResolutions = other.mResolutions;

    mColorModes = other.mColorModes;
    mDuplexModes = other.mDuplexModes;

    for (int32_t i = 0; i < PROPERTY_COUNT; i++) {
        mDefaults[i] = other.mDefaults[i];
    }
}

const std::vector<PrintAttributes::MediaSize>& PrinterCapabilitiesInfo::getMediaSizes() const {
    return mMediaSizes;
}

const std::vector<PrintAttributes::Resolution>& PrinterCapabilitiesInfo::getResolutions() const {
    return mResolutions;
}

const PrintAttributes::Margins& PrinterCapabilitiesInfo::getMinMargins() const {
    return mMinMargins;
}

int32_t PrinterCapabilitiesInfo::getColorModes() const {
    return mColorModes;
}

int32_t PrinterCapabilitiesInfo::getDuplexModes() const {
    return mDuplexModes;
}

PrintAttributes PrinterCapabilitiesInfo::getDefaults() const {
    PrintAttributes::Builder builder;

    builder.setMinMargins(mMinMargins);

    const int32_t mediaSizeIndex = mDefaults[PROPERTY_MEDIA_SIZE];
    if (mediaSizeIndex >= 0) {
        builder.setMediaSize(mMediaSizes[static_cast<size_t>(mediaSizeIndex)]);
    }

    const int32_t resolutionIndex = mDefaults[PROPERTY_RESOLUTION];
    if (resolutionIndex >= 0) {
        builder.setResolution(mResolutions[static_cast<size_t>(resolutionIndex)]);
    }

    const int32_t colorMode = mDefaults[PROPERTY_COLOR_MODE];
    if (colorMode > 0) {
        builder.setColorMode(colorMode);
    }

    const int32_t duplexMode = mDefaults[PROPERTY_DUPLEX_MODE];
    if (duplexMode > 0) {
        builder.setDuplexMode(duplexMode);
    }

    return builder.build();
}

bool PrinterCapabilitiesInfo::operator==(const PrinterCapabilitiesInfo& other) const {
    if (this == &other) {
        return true;
    }
    if (!(mMinMargins == other.mMinMargins)) {
        return false;
    }
    if (mMediaSizes != other.mMediaSizes) {
        return false;
    }
    if (mResolutions != other.mResolutions) {
        return false;
    }
    if (mColorModes != other.mColorModes) {
        return false;
    }
    if (mDuplexModes != other.mDuplexModes) {
        return false;
    }
    for (int32_t i = 0; i < PROPERTY_COUNT; i++) {
        if (mDefaults[i] != other.mDefaults[i]) {
            return false;
        }
    }
    return true;
}

bool PrinterCapabilitiesInfo::operator!=(const PrinterCapabilitiesInfo& other) const {
    return !(*this == other);
}

int32_t PrinterCapabilitiesInfo::hashCode() const {
    const int32_t prime = 31;
    int32_t result = 1;
    result = prime * result + mMinMargins.hashCode();
    /* Java hashes the List objects; element-wise over the value-equivalent
     * entries is the closest value-type rendering. */
    for (size_t i = 0; i < mMediaSizes.size(); i++) {
        result = prime * result + mMediaSizes[i].hashCode();
    }
    for (size_t i = 0; i < mResolutions.size(); i++) {
        result = prime * result + mResolutions[i].hashCode();
    }
    result = prime * result + mColorModes;
    result = prime * result + mDuplexModes;
    for (int32_t i = 0; i < PROPERTY_COUNT; i++) {
        result = prime * result + mDefaults[i];
    }
    return result;
}

std::string PrinterCapabilitiesInfo::toString() const {
    std::string s = "PrinterInfo{minMargins=";
    s += mMinMargins.toString();
    s += ", mediaSizes=[";
    for (size_t i = 0; i < mMediaSizes.size(); i++) {
        if (i > 0) {
            s += ", ";
        }
        s += mMediaSizes[i].toString();
    }
    s += "], resolutions=[";
    for (size_t i = 0; i < mResolutions.size(); i++) {
        if (i > 0) {
            s += ", ";
        }
        s += mResolutions[i].toString();
    }
    s += "], colorModes=";
    s += colorModesToString();
    s += ", duplexModes=";
    s += duplexModesToString();
    // Upstream ends with a stray quote (append("\"}")); kept verbatim.
    s += "\"}";
    return s;
}

std::string PrinterCapabilitiesInfo::colorModesToString() const {
    std::string s = "[";
    int32_t colorModes = mColorModes;
    while (colorModes != 0) {
        const int32_t colorMode = 1 << __builtin_ctz(static_cast<uint32_t>(colorModes));
        colorModes &= ~colorMode;
        if (s.length() > 1) {
            s += ", ";
        }
        s += PrintAttributes::colorModeToString(colorMode);
    }
    s += "]";
    return s;
}

std::string PrinterCapabilitiesInfo::duplexModesToString() const {
    std::string s = "[";
    int32_t duplexModes = mDuplexModes;
    while (duplexModes != 0) {
        const int32_t duplexMode = 1 << __builtin_ctz(static_cast<uint32_t>(duplexModes));
        duplexModes &= ~duplexMode;
        if (s.length() > 1) {
            s += ", ";
        }
        s += PrintAttributes::duplexModeToString(duplexMode);
    }
    s += "]";
    return s;
}

void PrinterCapabilitiesInfo::enforceValidMask(int32_t mask,
        const std::function<void(int32_t)>& enforceSingle) {
    int32_t current = mask;
    while (current > 0) {
        const int32_t currentMode = 1 << __builtin_ctz(static_cast<uint32_t>(current));
        current &= ~currentMode;
        enforceSingle(currentMode);
    }
}

// ---------------------------------------------------------------------------
// Builder
// ---------------------------------------------------------------------------

PrinterCapabilitiesInfo::Builder::Builder(const PrinterId& /*printerId*/)
    : mPrototype(new PrinterCapabilitiesInfo()) {
    // Java null-checks printerId here; a C++ reference cannot be null.
}

PrinterCapabilitiesInfo::Builder::Builder(const Builder& other)
    : mPrototype(new PrinterCapabilitiesInfo(*other.mPrototype)) {
}

PrinterCapabilitiesInfo::Builder& PrinterCapabilitiesInfo::Builder::operator=(
        const Builder& other) {
    if (this == &other) {
        return *this;
    }
    PrinterCapabilitiesInfo* copy = new PrinterCapabilitiesInfo(*other.mPrototype);
    delete mPrototype;
    mPrototype = copy;
    return *this;
}

PrinterCapabilitiesInfo::Builder::~Builder() {
    delete mPrototype;
}

PrinterCapabilitiesInfo::Builder& PrinterCapabilitiesInfo::Builder::addMediaSize(
        const PrintAttributes::MediaSize& mediaSize, bool isDefault) {
    const size_t insertionIndex = mPrototype->mMediaSizes.size();
    mPrototype->mMediaSizes.push_back(mediaSize);
    if (isDefault) {
        throwIfDefaultAlreadySpecified(PROPERTY_MEDIA_SIZE);
        mPrototype->mDefaults[PROPERTY_MEDIA_SIZE] = static_cast<int32_t>(insertionIndex);
    }
    return *this;
}

PrinterCapabilitiesInfo::Builder& PrinterCapabilitiesInfo::Builder::addResolution(
        const PrintAttributes::Resolution& resolution, bool isDefault) {
    const size_t insertionIndex = mPrototype->mResolutions.size();
    mPrototype->mResolutions.push_back(resolution);
    if (isDefault) {
        throwIfDefaultAlreadySpecified(PROPERTY_RESOLUTION);
        mPrototype->mDefaults[PROPERTY_RESOLUTION] = static_cast<int32_t>(insertionIndex);
    }
    return *this;
}

PrinterCapabilitiesInfo::Builder& PrinterCapabilitiesInfo::Builder::setMinMargins(
        const PrintAttributes::Margins& margins) {
    mPrototype->mMinMargins = margins;
    return *this;
}

PrinterCapabilitiesInfo::Builder& PrinterCapabilitiesInfo::Builder::setColorModes(
        int32_t colorModes, int32_t defaultColorMode) {
    enforceValidMask(colorModes, PrintAttributes::enforceValidColorMode);
    PrintAttributes::enforceValidColorMode(defaultColorMode);
    mPrototype->mColorModes = colorModes;
    mPrototype->mDefaults[PROPERTY_COLOR_MODE] = defaultColorMode;
    return *this;
}

PrinterCapabilitiesInfo::Builder& PrinterCapabilitiesInfo::Builder::setDuplexModes(
        int32_t duplexModes, int32_t defaultDuplexMode) {
    enforceValidMask(duplexModes, PrintAttributes::enforceValidDuplexMode);
    PrintAttributes::enforceValidDuplexMode(defaultDuplexMode);
    mPrototype->mDuplexModes = duplexModes;
    mPrototype->mDefaults[PROPERTY_DUPLEX_MODE] = defaultDuplexMode;
    return *this;
}

PrinterCapabilitiesInfo PrinterCapabilitiesInfo::Builder::build() {
    if (mPrototype->mMediaSizes.empty()) {
        throw std::logic_error("No media size specified.");
    }
    if (mPrototype->mDefaults[PROPERTY_MEDIA_SIZE] == DEFAULT_UNDEFINED) {
        throw std::logic_error("No default media size specified.");
    }
    if (mPrototype->mResolutions.empty()) {
        throw std::logic_error("No resolution specified.");
    }
    if (mPrototype->mDefaults[PROPERTY_RESOLUTION] == DEFAULT_UNDEFINED) {
        throw std::logic_error("No default resolution specified.");
    }
    if (mPrototype->mColorModes == 0) {
        throw std::logic_error("No color mode specified.");
    }
    if (mPrototype->mDefaults[PROPERTY_COLOR_MODE] == DEFAULT_UNDEFINED) {
        throw std::logic_error("No default color mode specified.");
    }
    if (mPrototype->mDuplexModes == 0) {
        // The Builder's own setter, exactly like upstream's build().
        setDuplexModes(PrintAttributes::DUPLEX_MODE_NONE, PrintAttributes::DUPLEX_MODE_NONE);
    }
    return *mPrototype;
}

void PrinterCapabilitiesInfo::Builder::throwIfDefaultAlreadySpecified(int32_t propertyIndex) {
    if (mPrototype->mDefaults[propertyIndex] != DEFAULT_UNDEFINED) {
        throw std::invalid_argument("Default already specified.");
    }
}

} // namespace print
} // namespace cdroid
