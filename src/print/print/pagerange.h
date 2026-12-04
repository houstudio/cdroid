/*********************************************************************************
 * Port of android.print.PageRange (android-35). A range of pages whose start
 * and end indices are zero based and inclusive. Pure value type; the Parcelable
 * marshalling is not ported (CDROID has no binder).
 *
 * CDROID seams: the Java static final fields become accessor functions over
 * thread-safe local statics; equals/hashCode become operator==/hashCode()
 * (Java's String-style 31-prime formula, over std::hash for strings).
 *********************************************************************************/
#ifndef __CDROID_PRINT_PAGERANGE_H__
#define __CDROID_PRINT_PAGERANGE_H__

#include <cstdint>
#include <string>
#include <vector>

namespace cdroid {
namespace print {

class PageRange {
public:
    /** Constant for specifying all pages (Java: public static final field). */
    static const PageRange ALL_PAGES;

    /** @hide Java: ALL_PAGES_ARRAY. */
    static const std::vector<PageRange> ALL_PAGES_ARRAY;

    /**
     * Creates a new instance.
     *
     * @param start The start page index (zero based and inclusive).
     * @param end The end page index (zero based and inclusive).
     *
     * @throws std::invalid_argument (Java IllegalArgumentException) if start is
     *         less than zero or end is less than zero or start greater than end.
     */
    PageRange(int32_t start, int32_t end);

    /** Gets the start page index (zero based and inclusive). */
    int32_t getStart() const;

    /** Gets the end page index (zero based and inclusive). */
    int32_t getEnd() const;

    /** @hide Gets whether a page range contains a given page. */
    bool contains(int32_t pageIndex) const;

    /** @hide Gets the size of this range: the number of pages it contains. */
    int32_t getSize() const;

    bool operator==(const PageRange& other) const;
    bool operator!=(const PageRange& other) const;

    /** Java hashCode: 31-prime formula over end, then start. */
    int32_t hashCode() const;

    std::string toString() const;

    /** CDROID seam: debug rendering the spooler-side logs want; same as toString. */
    std::string toDebugString() const;

private:
    int32_t mStart;
    int32_t mEnd;
};

} // namespace print
} // namespace cdroid

#endif // __CDROID_PRINT_PAGERANGE_H__
