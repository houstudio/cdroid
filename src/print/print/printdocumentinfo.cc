/* Port of android.print.PrintDocumentInfo (android-35). */
#include <print/printdocumentinfo.h>

#include <functional>
#include <stdexcept>

namespace cdroid {
namespace print {

// Out-of-line definitions for odr-safety.
const int32_t PrintDocumentInfo::PAGE_COUNT_UNKNOWN;
const int32_t PrintDocumentInfo::CONTENT_TYPE_UNKNOWN;
const int32_t PrintDocumentInfo::CONTENT_TYPE_DOCUMENT;
const int32_t PrintDocumentInfo::CONTENT_TYPE_PHOTO;

const std::string& PrintDocumentInfo::getName() const {
    return mName;
}

int32_t PrintDocumentInfo::getPageCount() const {
    return mPageCount;
}

int32_t PrintDocumentInfo::getContentType() const {
    return mContentType;
}

int64_t PrintDocumentInfo::getDataSize() const {
    return mDataSize;
}

void PrintDocumentInfo::setDataSize(int64_t dataSize) {
    mDataSize = dataSize;
}

bool PrintDocumentInfo::operator==(const PrintDocumentInfo& other) const {
    if (this == &other) {
        return true;
    }
    if (mName != other.mName) {
        return false;
    }
    if (mContentType != other.mContentType) {
        return false;
    }
    if (mPageCount != other.mPageCount) {
        return false;
    }
    if (mDataSize != other.mDataSize) {
        return false;
    }
    return true;
}

bool PrintDocumentInfo::operator!=(const PrintDocumentInfo& other) const {
    return !(*this == other);
}

int32_t PrintDocumentInfo::hashCode() const {
    const int32_t prime = 31;
    const std::hash<std::string> hash;
    int32_t result = 1;
    result = prime * result + static_cast<int32_t>(hash(mName));
    result = prime * result + mContentType;
    result = prime * result + mPageCount;
    result = prime * result + static_cast<int32_t>(mDataSize);
    result = prime * result + static_cast<int32_t>(mDataSize >> 32);
    return result;
}

std::string PrintDocumentInfo::toString() const {
    std::string s = "PrintDocumentInfo{name=";
    s += mName;
    s += ", pageCount=";
    s += std::to_string(mPageCount);
    s += ", contentType=";
    s += contentTypeToString(mContentType);
    s += ", dataSize=";
    s += std::to_string(mDataSize);
    s += "}";
    return s;
}

std::string PrintDocumentInfo::contentTypeToString(int32_t contentType) const {
    switch (contentType) {
    case CONTENT_TYPE_DOCUMENT:
        return "CONTENT_TYPE_DOCUMENT";
    case CONTENT_TYPE_PHOTO:
        return "CONTENT_TYPE_PHOTO";
    default:
        return "CONTENT_TYPE_UNKNOWN";
    }
}

// ---------------------------------------------------------------------------
// Builder
// ---------------------------------------------------------------------------

PrintDocumentInfo::Builder::Builder(const std::string& name)
    : mPrototype(nullptr) {
    // Validate BEFORE allocating: throwing after `new` leaks the prototype
    // (stack unwinding never runs a failed constructor's destructor).
    if (name.empty()) {
        throw std::invalid_argument("name cannot be empty");
    }
    mPrototype = new PrintDocumentInfo();
    mPrototype->mName = name;
}

PrintDocumentInfo::Builder::Builder(const Builder& other)
    : mPrototype(new PrintDocumentInfo(*other.mPrototype)) {
}

PrintDocumentInfo::Builder& PrintDocumentInfo::Builder::operator=(const Builder& other) {
    if (this == &other) {
        return *this;
    }
    PrintDocumentInfo* copy = new PrintDocumentInfo(*other.mPrototype);
    delete mPrototype;
    mPrototype = copy;
    return *this;
}

PrintDocumentInfo::Builder::~Builder() {
    delete mPrototype;
}

PrintDocumentInfo::Builder& PrintDocumentInfo::Builder::setPageCount(int32_t pageCount) {
    if (pageCount < 0 && pageCount != PAGE_COUNT_UNKNOWN) {
        throw std::invalid_argument("pageCount must be greater than or equal to zero or"
                " DocumentInfo#PAGE_COUNT_UNKNOWN");
    }
    mPrototype->mPageCount = pageCount;
    return *this;
}

PrintDocumentInfo::Builder& PrintDocumentInfo::Builder::setContentType(int32_t type) {
    mPrototype->mContentType = type;
    return *this;
}

PrintDocumentInfo PrintDocumentInfo::Builder::build() const {
    // Zero pages is the same as unknown as in this case we will have to ask
    // for all pages and look at the written PDF file for the page count.
    if (mPrototype->mPageCount == 0) {
        mPrototype->mPageCount = PAGE_COUNT_UNKNOWN;
    }
    return *mPrototype;
}

} // namespace print
} // namespace cdroid
