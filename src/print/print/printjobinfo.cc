/* Port of android.print.PrintJobInfo (android-35). */
#include <print/printjobinfo.h>

#include <sstream>
#include <stdexcept>

namespace cdroid {
namespace print {

// Out-of-line definitions for odr-safety.
const int32_t PrintJobInfo::STATE_ANY;
const int32_t PrintJobInfo::STATE_ANY_VISIBLE_TO_CLIENTS;
const int32_t PrintJobInfo::STATE_ANY_ACTIVE;
const int32_t PrintJobInfo::STATE_ANY_SCHEDULED;
const int32_t PrintJobInfo::STATE_CREATED;
const int32_t PrintJobInfo::STATE_QUEUED;
const int32_t PrintJobInfo::STATE_STARTED;
const int32_t PrintJobInfo::STATE_BLOCKED;
const int32_t PrintJobInfo::STATE_COMPLETED;
const int32_t PrintJobInfo::STATE_FAILED;
const int32_t PrintJobInfo::STATE_CANCELED;

namespace {

// Java appends floats via StringBuilder (Float.toString): shortest rendering.
std::string floatToString(float value) {
    std::ostringstream stream;
    stream << value;
    return stream.str();
}

} // namespace

PrintJobInfo::PrintJobInfo() {
    mProgress = -1;
}

PrintJobInfo::PrintJobInfo(const PrintJobInfo& other) {
    mId = other.mId ? new PrintJobId(*other.mId) : nullptr;
    mLabel = other.mLabel;
    mPrinterId = other.mPrinterId ? new PrinterId(*other.mPrinterId) : nullptr;
    mPrinterName = other.mPrinterName;
    mState = other.mState;
    mAppId = other.mAppId;
    mTag = other.mTag;
    mCreationTime = other.mCreationTime;
    mCopies = other.mCopies;
    mPageRanges = other.mPageRanges;
    mAttributes = other.mAttributes ? new PrintAttributes(*other.mAttributes) : nullptr;
    mDocumentInfo = other.mDocumentInfo ? new PrintDocumentInfo(*other.mDocumentInfo) : nullptr;
    mProgress = other.mProgress;
    mStatus = other.mStatus;
    mStatusRes = other.mStatusRes;
    mStatusResAppPackageName = other.mStatusResAppPackageName;
    mCanceling = other.mCanceling;
    mAdvancedStringOptions = other.mAdvancedStringOptions;
    mAdvancedIntOptions = other.mAdvancedIntOptions;
}

PrintJobInfo& PrintJobInfo::operator=(const PrintJobInfo& other) {
    if (this == &other) {
        return *this;
    }
    // Allocate before releasing so a throwing clone leaves this intact.
    const PrintJobId* id = other.mId ? new PrintJobId(*other.mId) : nullptr;
    const PrinterId* printerId = other.mPrinterId ? new PrinterId(*other.mPrinterId) : nullptr;
    const PrintAttributes* attributes =
            other.mAttributes ? new PrintAttributes(*other.mAttributes) : nullptr;
    const PrintDocumentInfo* documentInfo =
            other.mDocumentInfo ? new PrintDocumentInfo(*other.mDocumentInfo) : nullptr;

    delete mId;
    delete mPrinterId;
    delete mAttributes;
    delete mDocumentInfo;

    mId = id;
    mPrinterId = printerId;
    mAttributes = attributes;
    mDocumentInfo = documentInfo;

    mLabel = other.mLabel;
    mPrinterName = other.mPrinterName;
    mState = other.mState;
    mAppId = other.mAppId;
    mTag = other.mTag;
    mCreationTime = other.mCreationTime;
    mCopies = other.mCopies;
    mPageRanges = other.mPageRanges;
    mProgress = other.mProgress;
    mStatus = other.mStatus;
    mStatusRes = other.mStatusRes;
    mStatusResAppPackageName = other.mStatusResAppPackageName;
    mCanceling = other.mCanceling;
    mAdvancedStringOptions = other.mAdvancedStringOptions;
    mAdvancedIntOptions = other.mAdvancedIntOptions;
    return *this;
}

PrintJobInfo::~PrintJobInfo() {
    delete mId;
    delete mPrinterId;
    delete mAttributes;
    delete mDocumentInfo;
}

const PrintJobId* PrintJobInfo::getId() const {
    return mId;
}

void PrintJobInfo::setId(const PrintJobId& id) {
    const PrintJobId* copy = new PrintJobId(id);
    delete mId;
    mId = copy;
}

const std::string& PrintJobInfo::getLabel() const {
    return mLabel;
}

void PrintJobInfo::setLabel(const std::string& label) {
    mLabel = label;
}

const PrinterId* PrintJobInfo::getPrinterId() const {
    return mPrinterId;
}

void PrintJobInfo::setPrinterId(const PrinterId& printerId) {
    const PrinterId* copy = new PrinterId(printerId);
    delete mPrinterId;
    mPrinterId = copy;
}

const std::string& PrintJobInfo::getPrinterName() const {
    return mPrinterName;
}

void PrintJobInfo::setPrinterName(const std::string& printerName) {
    mPrinterName = printerName;
}

int32_t PrintJobInfo::getState() const {
    return mState;
}

void PrintJobInfo::setState(int32_t state) {
    mState = state;
}

void PrintJobInfo::setProgress(float progress) {
    if (progress < 0.0f || progress > 1.0f) {
        throw std::invalid_argument("progress");
    }
    mProgress = progress;
}

void PrintJobInfo::setStatus(const std::string& status) {
    mStatusRes = 0;
    mStatusResAppPackageName.clear();
    mStatus = status;
}

void PrintJobInfo::setStatus(int32_t statusRes, const std::string& appPackageName) {
    mStatus.clear();
    mStatusRes = statusRes;
    mStatusResAppPackageName = appPackageName;
}

int32_t PrintJobInfo::getAppId() const {
    return mAppId;
}

void PrintJobInfo::setAppId(int32_t appId) {
    mAppId = appId;
}

const std::string& PrintJobInfo::getTag() const {
    return mTag;
}

void PrintJobInfo::setTag(const std::string& tag) {
    mTag = tag;
}

int64_t PrintJobInfo::getCreationTime() const {
    return mCreationTime;
}

void PrintJobInfo::setCreationTime(int64_t creationTime) {
    if (creationTime < 0) {
        throw std::invalid_argument("creationTime must be non-negative.");
    }
    mCreationTime = creationTime;
}

int32_t PrintJobInfo::getCopies() const {
    return mCopies;
}

void PrintJobInfo::setCopies(int32_t copyCount) {
    if (copyCount < 1) {
        throw std::invalid_argument("Copies must be more than one.");
    }
    mCopies = copyCount;
}

const std::vector<PageRange>& PrintJobInfo::getPages() const {
    return mPageRanges;
}

void PrintJobInfo::setPages(const std::vector<PageRange>& pageRanges) {
    mPageRanges = pageRanges;
}

const PrintAttributes* PrintJobInfo::getAttributes() const {
    return mAttributes;
}

void PrintJobInfo::setAttributes(const PrintAttributes& attributes) {
    const PrintAttributes* copy = new PrintAttributes(attributes);
    delete mAttributes;
    mAttributes = copy;
}

const PrintDocumentInfo* PrintJobInfo::getDocumentInfo() const {
    return mDocumentInfo;
}

void PrintJobInfo::setDocumentInfo(const PrintDocumentInfo& info) {
    const PrintDocumentInfo* copy = new PrintDocumentInfo(info);
    delete mDocumentInfo;
    mDocumentInfo = copy;
}

bool PrintJobInfo::isCancelling() const {
    return mCanceling;
}

void PrintJobInfo::setCancelling(bool cancelling) {
    mCanceling = cancelling;
}

bool PrintJobInfo::shouldStayAwake() const {
    return mCanceling || mState == STATE_STARTED || mState == STATE_QUEUED;
}

bool PrintJobInfo::hasAdvancedOption(const std::string& key) const {
    return mAdvancedStringOptions.find(key) != mAdvancedStringOptions.end()
            || mAdvancedIntOptions.find(key) != mAdvancedIntOptions.end();
}

const std::string* PrintJobInfo::getAdvancedStringOption(const std::string& key) const {
    std::map<std::string, std::string>::const_iterator it = mAdvancedStringOptions.find(key);
    return (it == mAdvancedStringOptions.end()) ? nullptr : &it->second;
}

int32_t PrintJobInfo::getAdvancedIntOption(const std::string& key) const {
    std::map<std::string, int32_t>::const_iterator it = mAdvancedIntOptions.find(key);
    return (it == mAdvancedIntOptions.end()) ? 0 : it->second;
}

const std::map<std::string, std::string>& PrintJobInfo::getAdvancedStringOptions() const {
    return mAdvancedStringOptions;
}

const std::map<std::string, int32_t>& PrintJobInfo::getAdvancedIntOptions() const {
    return mAdvancedIntOptions;
}

std::string PrintJobInfo::toString() const {
    std::string s = "PrintJobInfo{label: ";
    s += mLabel;
    s += ", id: ";
    // Upstream appends PrintJobId's Object.toString (a class@hash stub);
    // the flattened value is the useful rendering here.
    s += (mId != nullptr) ? mId->flattenToString() : std::string("null");
    s += ", state: ";
    s += stateToString(mState);
    s += ", printer: ";
    s += (mPrinterId != nullptr) ? mPrinterId->toString() : std::string("null");
    s += ", tag: ";
    s += mTag;
    s += ", creationTime: ";
    s += std::to_string(mCreationTime);
    s += ", copies: ";
    s += std::to_string(mCopies);
    s += ", attributes: ";
    s += (mAttributes != nullptr) ? mAttributes->toString() : std::string("null");
    s += ", documentInfo: ";
    s += (mDocumentInfo != nullptr) ? mDocumentInfo->toString() : std::string("null");
    s += ", cancelling: ";
    s += mCanceling ? "true" : "false";
    s += ", pages: ";
    if (!mPageRanges.empty()) {
        s += "[";
        for (size_t i = 0; i < mPageRanges.size(); i++) {
            if (i > 0) {
                s += ", ";
            }
            s += mPageRanges[i].toString();
        }
        s += "]";
    } else {
        s += "null";
    }
    s += ", hasAdvancedOptions: ";
    s += (!mAdvancedStringOptions.empty() || !mAdvancedIntOptions.empty()) ? "true" : "false";
    s += ", progress: ";
    s += floatToString(mProgress);
    s += ", status: ";
    s += mStatus;
    s += ", statusRes: ";
    s += std::to_string(mStatusRes);
    s += ", statusResAppPackageName: ";
    s += mStatusResAppPackageName;
    s += "}";
    return s;
}

std::string PrintJobInfo::stateToString(int32_t state) {
    switch (state) {
    case STATE_CREATED:
        return "STATE_CREATED";
    case STATE_QUEUED:
        return "STATE_QUEUED";
    case STATE_STARTED:
        return "STATE_STARTED";
    case STATE_BLOCKED:
        return "STATE_BLOCKED";
    case STATE_FAILED:
        return "STATE_FAILED";
    case STATE_COMPLETED:
        return "STATE_COMPLETED";
    case STATE_CANCELED:
        return "STATE_CANCELED";
    default:
        return "STATE_UNKNOWN";
    }
}

float PrintJobInfo::getProgress() const {
    return mProgress;
}

const std::string& PrintJobInfo::getStatus() const {
    return mStatus;
}

// ---------------------------------------------------------------------------
// Builder
// ---------------------------------------------------------------------------

PrintJobInfo::Builder::Builder(const PrintJobInfo* prototype) {
    mPrototype = (prototype != nullptr) ? new PrintJobInfo(*prototype) : new PrintJobInfo();
}

PrintJobInfo::Builder::Builder(const Builder& other)
    : mPrototype(new PrintJobInfo(*other.mPrototype)) {
}

PrintJobInfo::Builder& PrintJobInfo::Builder::operator=(const Builder& other) {
    if (this == &other) {
        return *this;
    }
    PrintJobInfo* copy = new PrintJobInfo(*other.mPrototype);
    delete mPrototype;
    mPrototype = copy;
    return *this;
}

PrintJobInfo::Builder::~Builder() {
    delete mPrototype;
}

void PrintJobInfo::Builder::setCopies(int32_t copies) {
    mPrototype->mCopies = copies;
}

void PrintJobInfo::Builder::setAttributes(const PrintAttributes& attributes) {
    mPrototype->setAttributes(attributes);
}

void PrintJobInfo::Builder::setPages(const std::vector<PageRange>& pages) {
    mPrototype->mPageRanges = pages;
}

void PrintJobInfo::Builder::setProgress(float progress) {
    mPrototype->setProgress(progress);
}

void PrintJobInfo::Builder::setStatus(const std::string& status) {
    mPrototype->mStatus = status;
}

void PrintJobInfo::Builder::putAdvancedOption(const std::string& key, const std::string& value) {
    mPrototype->mAdvancedStringOptions[key] = value;
}

void PrintJobInfo::Builder::putAdvancedOption(const std::string& key, int32_t value) {
    mPrototype->mAdvancedIntOptions[key] = value;
}

void PrintJobInfo::Builder::setName(const std::string& name) {
    mPrototype->setLabel(name);
}

void PrintJobInfo::Builder::setState(int32_t state) {
    mPrototype->setState(state);
}

void PrintJobInfo::Builder::setDocumentInfo(const PrintDocumentInfo& info) {
    mPrototype->setDocumentInfo(info);
}

void PrintJobInfo::Builder::setPrinterId(const PrinterId& printerId) {
    mPrototype->setPrinterId(printerId);
}

void PrintJobInfo::Builder::setTag(const std::string& tag) {
    mPrototype->setTag(tag);
}

PrintJobInfo PrintJobInfo::Builder::build() const {
    return *mPrototype;
}

} // namespace print
} // namespace cdroid
