/* Port of android.print.PrinterInfo (android-35). */
#include <print/printerinfo.h>

#include <stdexcept>

namespace cdroid {
namespace print {

// Out-of-line definitions for odr-safety.
const int32_t PrinterInfo::STATUS_IDLE;
const int32_t PrinterInfo::STATUS_BUSY;
const int32_t PrinterInfo::STATUS_UNAVAILABLE;

PrinterInfo::PrinterInfo(const PrinterId& printerId, const std::string& name, int32_t status,
        int32_t iconResourceId, bool hasCustomPrinterIcon, const std::string& description,
        const PrinterCapabilitiesInfo* capabilities, int32_t customPrinterIconGen)
    : mId(printerId),
      mIconResourceId(iconResourceId),
      mHasCustomPrinterIcon(hasCustomPrinterIcon),
      mCustomPrinterIconGen(customPrinterIconGen),
      mName(name),
      mStatus(status),
      mDescription(description),
      mCapabilities(capabilities != nullptr ? new PrinterCapabilitiesInfo(*capabilities) : nullptr) {
}

PrinterInfo::PrinterInfo(const PrinterInfo& other)
    : mId(other.mId),
      mIconResourceId(other.mIconResourceId),
      mHasCustomPrinterIcon(other.mHasCustomPrinterIcon),
      mCustomPrinterIconGen(other.mCustomPrinterIconGen),
      mName(other.mName),
      mStatus(other.mStatus),
      mDescription(other.mDescription),
      mCapabilities(other.mCapabilities != nullptr
              ? new PrinterCapabilitiesInfo(*other.mCapabilities) : nullptr) {
}

PrinterInfo& PrinterInfo::operator=(const PrinterInfo& other) {
    if (this == &other) {
        return *this;
    }
    // Allocate before releasing so a throwing clone leaves this intact.
    PrinterCapabilitiesInfo* capabilities = (other.mCapabilities != nullptr)
            ? new PrinterCapabilitiesInfo(*other.mCapabilities) : nullptr;

    mId = other.mId;
    mIconResourceId = other.mIconResourceId;
    mHasCustomPrinterIcon = other.mHasCustomPrinterIcon;
    mCustomPrinterIconGen = other.mCustomPrinterIconGen;
    mName = other.mName;
    mStatus = other.mStatus;
    mDescription = other.mDescription;

    delete mCapabilities;
    mCapabilities = capabilities;
    return *this;
}

PrinterInfo::~PrinterInfo() {
    delete mCapabilities;
}

const PrinterId& PrinterInfo::getId() const {
    return mId;
}

bool PrinterInfo::getHasCustomPrinterIcon() const {
    return mHasCustomPrinterIcon;
}

const std::string& PrinterInfo::getName() const {
    return mName;
}

int32_t PrinterInfo::getStatus() const {
    return mStatus;
}

const std::string& PrinterInfo::getDescription() const {
    return mDescription;
}

const PrinterCapabilitiesInfo* PrinterInfo::getCapabilities() const {
    return mCapabilities;
}

bool PrinterInfo::equalsIgnoringStatus(const PrinterInfo& other) const {
    if (!(mId == other.mId)) {
        return false;
    }
    if (mName != other.mName) {
        return false;
    }
    if (mDescription != other.mDescription) {
        return false;
    }
    if (mCapabilities == nullptr) {
        if (other.mCapabilities != nullptr) {
            return false;
        }
    } else if (!(*mCapabilities == *other.mCapabilities)) {
        return false;
    }
    if (mIconResourceId != other.mIconResourceId) {
        return false;
    }
    if (mHasCustomPrinterIcon != other.mHasCustomPrinterIcon) {
        return false;
    }
    if (mCustomPrinterIconGen != other.mCustomPrinterIconGen) {
        return false;
    }
    return true;
}

bool PrinterInfo::operator==(const PrinterInfo& other) const {
    if (this == &other) {
        return true;
    }
    if (!equalsIgnoringStatus(other)) {
        return false;
    }
    if (mStatus != other.mStatus) {
        return false;
    }
    return true;
}

bool PrinterInfo::operator!=(const PrinterInfo& other) const {
    return !(*this == other);
}

int32_t PrinterInfo::hashCode() const {
    const int32_t prime = 31;
    const std::hash<std::string> hash;
    int32_t result = 1;
    result = prime * result + mId.hashCode();
    result = prime * result + static_cast<int32_t>(hash(mName));
    result = prime * result + mStatus;
    result = prime * result + static_cast<int32_t>(hash(mDescription));
    result = prime * result + ((mCapabilities != nullptr) ? mCapabilities->hashCode() : 0);
    result = prime * result + mIconResourceId;
    result = prime * result + (mHasCustomPrinterIcon ? 1 : 0);
    result = prime * result + mCustomPrinterIconGen;
    return result;
}

std::string PrinterInfo::toString() const {
    std::string s = "PrinterInfo{id=";
    s += mId.toString();
    s += ", name=";
    s += mName;
    s += ", status=";
    s += std::to_string(mStatus);
    s += ", description=";
    s += mDescription;
    s += ", capabilities=";
    s += (mCapabilities != nullptr) ? mCapabilities->toString() : std::string("null");
    s += ", iconResId=";
    s += std::to_string(mIconResourceId);
    s += ", hasCustomPrinterIcon=";
    s += mHasCustomPrinterIcon ? "true" : "false";
    s += ", customPrinterIconGen=";
    s += std::to_string(mCustomPrinterIconGen);
    // Upstream ends with a stray quote (append("\"}")); kept verbatim.
    s += "\"}";
    return s;
}

// ---------------------------------------------------------------------------
// Builder
// ---------------------------------------------------------------------------

int32_t PrinterInfo::Builder::checkStatus(int32_t status) {
    if (!(status == STATUS_IDLE || status == STATUS_BUSY || status == STATUS_UNAVAILABLE)) {
        throw std::invalid_argument("status is invalid.");
    }
    return status;
}

const std::string& PrinterInfo::Builder::checkName(const std::string& name) {
    if (name.empty()) {
        throw std::invalid_argument("name cannot be empty.");
    }
    return name;
}

PrinterInfo::Builder::Builder(const PrinterId& printerId, const std::string& name, int32_t status)
    : mPrinterId(printerId),
      mName(checkName(name)),
      mStatus(checkStatus(status)),
      mIconResourceId(0),
      mHasCustomPrinterIcon(false),
      mCapabilities(nullptr),
      mCustomPrinterIconGen(0) {
    // Java null-checks printerId here; a C++ reference cannot be null.
}

PrinterInfo::Builder::Builder(const PrinterInfo& other)
    : mPrinterId(other.mId),
      mName(other.mName),
      mStatus(other.mStatus),
      mIconResourceId(other.mIconResourceId),
      mHasCustomPrinterIcon(other.mHasCustomPrinterIcon),
      mDescription(other.mDescription),
      mCapabilities(other.mCapabilities != nullptr
              ? new PrinterCapabilitiesInfo(*other.mCapabilities) : nullptr),
      mCustomPrinterIconGen(other.mCustomPrinterIconGen) {
}

PrinterInfo::Builder::Builder(const Builder& other)
    : mPrinterId(other.mPrinterId),
      mName(other.mName),
      mStatus(other.mStatus),
      mIconResourceId(other.mIconResourceId),
      mHasCustomPrinterIcon(other.mHasCustomPrinterIcon),
      mDescription(other.mDescription),
      mCapabilities(other.mCapabilities != nullptr
              ? new PrinterCapabilitiesInfo(*other.mCapabilities) : nullptr),
      mCustomPrinterIconGen(other.mCustomPrinterIconGen) {
}

PrinterInfo::Builder& PrinterInfo::Builder::operator=(const Builder& other) {
    if (this == &other) {
        return *this;
    }
    PrinterCapabilitiesInfo* capabilities = (other.mCapabilities != nullptr)
            ? new PrinterCapabilitiesInfo(*other.mCapabilities) : nullptr;

    mPrinterId = other.mPrinterId;
    mName = other.mName;
    mStatus = other.mStatus;
    mIconResourceId = other.mIconResourceId;
    mHasCustomPrinterIcon = other.mHasCustomPrinterIcon;
    mDescription = other.mDescription;
    mCustomPrinterIconGen = other.mCustomPrinterIconGen;

    delete mCapabilities;
    mCapabilities = capabilities;
    return *this;
}

PrinterInfo::Builder::~Builder() {
    delete mCapabilities;
}

PrinterInfo::Builder& PrinterInfo::Builder::setStatus(int32_t status) {
    mStatus = checkStatus(status);
    return *this;
}

PrinterInfo::Builder& PrinterInfo::Builder::setIconResourceId(int32_t iconResourceId) {
    if (iconResourceId < 0) {
        throw std::invalid_argument("iconResourceId can't be negative");
    }
    mIconResourceId = iconResourceId;
    return *this;
}

PrinterInfo::Builder& PrinterInfo::Builder::setHasCustomPrinterIcon(bool hasCustomPrinterIcon) {
    mHasCustomPrinterIcon = hasCustomPrinterIcon;
    return *this;
}

PrinterInfo::Builder& PrinterInfo::Builder::setName(const std::string& name) {
    mName = checkName(name);
    return *this;
}

PrinterInfo::Builder& PrinterInfo::Builder::setDescription(const std::string& description) {
    mDescription = description;
    return *this;
}

PrinterInfo::Builder& PrinterInfo::Builder::setCapabilities(
        const PrinterCapabilitiesInfo& capabilities) {
    PrinterCapabilitiesInfo* copy = new PrinterCapabilitiesInfo(capabilities);
    delete mCapabilities;
    mCapabilities = copy;
    return *this;
}

PrinterInfo PrinterInfo::Builder::build() const {
    return PrinterInfo(mPrinterId, mName, mStatus, mIconResourceId,
            mHasCustomPrinterIcon, mDescription, mCapabilities, mCustomPrinterIconGen);
}

PrinterInfo::Builder& PrinterInfo::Builder::incCustomPrinterIconGen() {
    mCustomPrinterIconGen++;
    return *this;
}

} // namespace print
} // namespace cdroid
