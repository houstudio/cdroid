/*********************************************************************************
 * Port of android.print.PrintDocumentInfo (android-35). Meta-data about a
 * document for printing purposes: name, page count, content type and data
 * size. Created by the printing application's PrintDocumentAdapter after
 * laying out the content. Pure value type; the Parcelable marshalling is not
 * ported.
 *
 * CDROID seams: the default constructor is Java-private (Builder-only);
 * C++ value semantics need it public. Builder::build() returns the prototype
 * BY VALUE (upstream hands out the same object). Java IllegalArgumentException
 * -> std::invalid_argument.
 *********************************************************************************/
#ifndef __CDROID_PRINT_PRINTDOCUMENTINFO_H__
#define __CDROID_PRINT_PRINTDOCUMENTINFO_H__

#include <cstdint>
#include <string>

namespace cdroid {
namespace print {

class PrintDocumentInfo final {
public:
    /** Constant for unknown page count. */
    static const int32_t PAGE_COUNT_UNKNOWN = -1;

    /** Content type: unknown. */
    static const int32_t CONTENT_TYPE_UNKNOWN = -1;

    /**
     * Content type: document. A print service may use normal paper to print
     * the content instead of dedicated photo paper. Also it may use a lower
     * quality printing process as the content is not as sensitive to print
     * quality variation as a photo is.
     */
    static const int32_t CONTENT_TYPE_DOCUMENT = 0;

    /**
     * Content type: photo. A print service may use dedicated photo paper to
     * print the content instead of normal paper. Also it may use a higher
     * quality printing process as the content is more sensitive to print
     * quality variation than a document.
     */
    static const int32_t CONTENT_TYPE_PHOTO = 1;

    /**
     * Creates a new empty instance. Java hides this constructor (private,
     * Builder is the construction path); C++ value semantics need it public.
     */
    PrintDocumentInfo() = default;

    /** Gets the document name, which may be shown to the user. */
    const std::string& getName() const;

    /** Gets the total number of pages, or PAGE_COUNT_UNKNOWN. */
    int32_t getPageCount() const;

    /** Gets the content type. */
    int32_t getContentType() const;

    /** Gets the document data size in bytes. */
    int64_t getDataSize() const;

    /** @hide Sets the document data size in bytes. */
    void setDataSize(int64_t dataSize);

    bool operator==(const PrintDocumentInfo& other) const;
    bool operator!=(const PrintDocumentInfo& other) const;

    int32_t hashCode() const;

    std::string toString() const;

    /**
     * Builder for creating a PrintDocumentInfo.
     */
    class Builder {
    public:
        /**
         * Constructor.
         *
         * @param name The document name which may be shown to the user and
         *        is the file name if the content it describes is saved as a
         *        PDF. Cannot be empty.
         *
         * @throws std::invalid_argument (Java IllegalArgumentException) if
         *         the name is empty.
         */
        explicit Builder(const std::string& name);

        Builder(const Builder& other);
        Builder& operator=(const Builder& other);
        ~Builder();

        /**
         * Sets the total number of pages. Default: PAGE_COUNT_UNKNOWN.
         *
         * @param pageCount The number of pages. Must be greater than or equal
         *        to zero or PAGE_COUNT_UNKNOWN.
         *
         * @throws std::invalid_argument if pageCount is negative and not
         *         PAGE_COUNT_UNKNOWN.
         */
        Builder& setPageCount(int32_t pageCount);

        /** Sets the content type. Default: CONTENT_TYPE_DOCUMENT. */
        Builder& setContentType(int32_t type);

        /** Creates a new PrintDocumentInfo instance (a value copy). */
        PrintDocumentInfo build() const;

    private:
        /* Java: new PrintDocumentInfo(); pointer because the enclosing type
         * is incomplete inside its own nested class. Owned. */
        PrintDocumentInfo* mPrototype;
    };

private:
    std::string mName;
    int32_t mPageCount = 0;
    int32_t mContentType = CONTENT_TYPE_DOCUMENT;
    int64_t mDataSize = 0;

    std::string contentTypeToString(int32_t contentType) const;
};

} // namespace print
} // namespace cdroid

#endif // __CDROID_PRINT_PRINTDOCUMENTINFO_H__
