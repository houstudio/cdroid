/* Port of android.print.PageRange (android-35). */
#include <print/pagerange.h>

#include <stdexcept>

namespace cdroid {
namespace print {

// Same-TU definition order makes ALL_PAGES_ARRAY's reference to ALL_PAGES safe.
const PageRange PageRange::ALL_PAGES(0, INT32_MAX);
const std::vector<PageRange> PageRange::ALL_PAGES_ARRAY{PageRange::ALL_PAGES};

PageRange::PageRange(int32_t start, int32_t end) : mStart(start), mEnd(end) {
    if (start < 0) {
        throw std::invalid_argument("start cannot be less than zero.");
    }
    if (end < 0) {
        throw std::invalid_argument("end cannot be less than zero.");
    }
    if (start > end) {
        throw std::invalid_argument("start must be lesser than end.");
    }
}

int32_t PageRange::getStart() const {
    return mStart;
}

int32_t PageRange::getEnd() const {
    return mEnd;
}

bool PageRange::contains(int32_t pageIndex) const {
    return (pageIndex >= mStart) && (pageIndex <= mEnd);
}

int32_t PageRange::getSize() const {
    return mEnd - mStart + 1;
}

bool PageRange::operator==(const PageRange& other) const {
    return mEnd == other.mEnd && mStart == other.mStart;
}

bool PageRange::operator!=(const PageRange& other) const {
    return !(*this == other);
}

int32_t PageRange::hashCode() const {
    const int32_t prime = 31;
    int32_t result = 1;
    result = prime * result + mEnd;
    result = prime * result + mStart;
    return result;
}

std::string PageRange::toString() const {
    if (mStart == 0 && mEnd == INT32_MAX) {
        return "PageRange[<all pages>]";
    }
    std::string s = "PageRange[";
    s += std::to_string(mStart);
    s += " - ";
    s += std::to_string(mEnd);
    s += "]";
    return s;
}

std::string PageRange::toDebugString() const {
    return toString();
}

} // namespace print
} // namespace cdroid
