/*********************************************************************************
 * C++ port of android.print.pdf.PrintedPdfDocument.
 * Reference: android-35/android/print/pdf/PrintedPdfDocument.java (and its
 * base android.graphics.pdf.PdfDocument).
 *
 * Helper for creating a PDF for given print attributes: page width, height
 * and the content rectangle are computed in the ctor (verbatim android-35
 * math: mils -> PostScript points, full media size for the page, margins
 * only for the content rect) and reused for every startPage().
 *
 * CDROID backing: android.graphics.pdf.PdfDocument does not exist here; the
 * document is a cairomm Cairo::PdfSurface writing into a temp file under
 * Context.getCacheDir(). cairo PDF surfaces are one continuous surface, so
 * startPage()/finishPage() pairs map to show_page() boundaries: startPage
 * wraps a fresh Canvas over the shared surface, finishPage emits the page
 * (show_page, NOT copy_page: the surface must clear for the next page) and
 * deletes the Page. writeTo() finishes the surface and streams the bytes.
 *********************************************************************************/
#ifndef __CDROID_PRINT_PRINTEDPDFDOCUMENT_H__
#define __CDROID_PRINT_PRINTEDPDFDOCUMENT_H__

#include <cairomm/surface.h>
#include <core/canvas.h>
#include <core/context.h>
#include <core/rect.h>
#include <os/parcelfiledescriptor.h>
#include <print/printattributes.h>

#include <string>

namespace cdroid {
namespace print {

class PrintedPdfDocument {
public:
    /* One page under construction (Java: PdfDocument.Page + PageInfo). Owns
     * the Canvas; finishPage() (or destruction) releases it. */
    class Page {
    public:
        ~Page();
        Canvas& getCanvas();
        int getNumber() const;

    private:
        friend class PrintedPdfDocument;
        Page(Canvas* canvas, int pageNumber);
        Canvas* mCanvas;
        int mNumber;
    };

    /* Creates a new document for the given attributes; close() it when done
     * (the destructor does it, like PdfDocument.close()). */
    PrintedPdfDocument(Context& context, PrintAttributes& attributes);
    ~PrintedPdfDocument();
    PrintedPdfDocument(const PrintedPdfDocument&) = delete;
    PrintedPdfDocument& operator=(const PrintedPdfDocument&) = delete;

    /* Starts a new page (pageNumber >= 0). Returns nullptr — and the document
     * stays usable for writeTo()/close() — when the document is closed, when
     * the surface has already been finished (a writeTo() ran: a cairo surface
     * cannot take further pages), or while the previous page is unfinished
     * (Java startPage throws IllegalStateException in the same spots; the
     * headless caller contract here is "nullptr means retry after
     * finishPage/close"). */
    Page* startPage(int pageNumber);

    /* Emits the page (show_page boundary) and deletes it. No-op (LOGE) when
     * page is null or is not the current unfinished page of THIS document —
     * Java finishPage throws IllegalStateException("invalid page") there;
     * this face must not crash (a stale pointer of a double finish or a page
     * from another document must never be dereferenced). */
    void finishPage(Page* page);

    /* Finishes the surface and writes the PDF bytes to the destination
     * descriptor (8k buffered), or to a file path. Clean no-op (LOGE) on a
     * closed document. */
    void writeTo(os::ParcelFileDescriptor& destination);
    void writeTo(const std::string& path);

    /* Finishes the surface and removes the backing temp file. An unfinished
     * page is disposed of first (Java close() throws "Current page not
     * finished!" — the destructor path cannot throw, so it cleans up).
     * Idempotent. */
    void close();

    /* Page size in PostScript points (1/72 inch). */
    int getPageWidth() const;
    int getPageHeight() const;
    /* The printable area relative to the page top-left. */
    const Rect& getPageContentRect() const;

private:
    void ensureFinished();

    Context& mContext;
    Cairo::RefPtr<Cairo::PdfSurface> mSurface;
    std::string mTempPath;
    int mPageWidth;
    int mPageHeight;
    Rect mContentRect;
    bool mClosed;
    bool mFinished;      /* surface finished (writeTo): no further pages */
    Page* mCurrentPage;  /* the unfinished page, like PdfDocument.mCurrentPage */
};

} // namespace print
} // namespace cdroid

#endif /* __CDROID_PRINT_PRINTEDPDFDOCUMENT_H__ */
