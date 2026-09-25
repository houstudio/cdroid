#include <print/pdf/printedpdfdocument.h>

#include <porting/cdlog.h>

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

namespace cdroid {
namespace print {

namespace {

/* PrintedPdfDocument.java:66-67. */
const int MILS_PER_INCH = 1000;
const int POINTS_IN_INCH = 72;

const size_t kCopyBufferSize = 8192;

/* mkdir -p semantics via ::mkdir, EEXIST is fine. */
void ensureDir(const std::string& path) {
    std::string partial;
    for (size_t i = 0; i < path.size(); i++) {
        const char c = path[i];
        if (c == '/' && !partial.empty()) {
            ::mkdir(partial.c_str(), 0755);
        }
        partial.push_back(c);
    }
    if (!partial.empty()) {
        ::mkdir(partial.c_str(), 0755);
    }
}

/* Stream one file's bytes into an fd with an 8k buffer. */
bool copyFileToFd(const std::string& path, int fd) {
    FILE* in = ::fopen(path.c_str(), "rb");
    if (in == nullptr) {
        LOGE("PrintedPdfDocument: cannot open %s (%s)", path.c_str(), strerror(errno));
        return false;
    }
    std::vector<char> buffer(kCopyBufferSize);
    bool ok = true;
    while (true) {
        const size_t readCount = ::fread(buffer.data(), 1, buffer.size(), in);
        if (readCount > 0 && ::write(fd, buffer.data(), readCount) < 0) {
            LOGE("PrintedPdfDocument: error writing document (%s)", strerror(errno));
            ok = false;
        }
        if (readCount < buffer.size()) break;
    }
    ::fclose(in);
    return ok;
}

} // namespace

PrintedPdfDocument::Page::Page(Canvas* canvas, int pageNumber)
    : mCanvas(canvas)
    , mNumber(pageNumber) {
}

PrintedPdfDocument::Page::~Page() {
    delete mCanvas;
}

Canvas& PrintedPdfDocument::Page::getCanvas() {
    return *mCanvas;
}

int PrintedPdfDocument::Page::getNumber() const {
    return mNumber;
}

PrintedPdfDocument::PrintedPdfDocument(Context& context, PrintAttributes& attributes)
    : mContext(context)
    , mClosed(false)
    , mFinished(false)
    , mCurrentPage(nullptr) {
    // Compute the size of the target canvas from the attributes
    // (PrintedPdfDocument.java:84-90, verbatim). A null media size (unset
    // attributes) is a refused document — upstream would NPE here.
    const PrintAttributes::MediaSize* mediaSize = attributes.getMediaSize();
    const PrintAttributes::Margins* minMargins = attributes.getMinMargins();
    if (mediaSize == nullptr || minMargins == nullptr) {
        LOGE("PrintedPdfDocument: attributes carry no media size/margins");
        mPageWidth = 0;
        mPageHeight = 0;
        mClosed = true;
        return;
    }
    mPageWidth = static_cast<int>((static_cast<float>(mediaSize->getWidthMils())
            / MILS_PER_INCH) * POINTS_IN_INCH);
    mPageHeight = static_cast<int>((static_cast<float>(mediaSize->getHeightMils())
            / MILS_PER_INCH) * POINTS_IN_INCH);

    // Compute the content size from the attributes
    // (PrintedPdfDocument.java:93-103, verbatim).
    const int marginLeft = static_cast<int>((static_cast<float>(minMargins->getLeftMils())
            / MILS_PER_INCH) * POINTS_IN_INCH);
    const int marginTop = static_cast<int>((static_cast<float>(minMargins->getTopMils())
            / MILS_PER_INCH) * POINTS_IN_INCH);
    const int marginRight = static_cast<int>((static_cast<float>(minMargins->getRightMils())
            / MILS_PER_INCH) * POINTS_IN_INCH);
    const int marginBottom = static_cast<int>((static_cast<float>(minMargins->getBottomMils())
            / MILS_PER_INCH) * POINTS_IN_INCH);
    // cdroid::Rect is the (left, top, width, height) convention; right()/
    // bottom() derive, so this reads exactly like the Java Rect assignment.
    mContentRect.set(marginLeft, marginTop,
            mPageWidth - marginLeft - marginRight,
            mPageHeight - marginTop - marginBottom);

    // Back the document with a file-based PdfSurface (the vendored cairomm's
    // SlotWriteFunc is a closure-less function pointer, so an in-memory
    // stream surface cannot capture a buffer; a temp file is the smallest
    // faithful stand-in for PdfDocument's native buffer).
    std::string dir = mContext.getCacheDir();
    if (dir.empty()) dir = "/tmp";
    ensureDir(dir);
    mTempPath = dir + "/printedpdfdocument_XXXXXX";
    std::vector<char> pattern(mTempPath.begin(), mTempPath.end());
    pattern.push_back('\0');
    const int fd = ::mkstemp(pattern.data());
    if (fd < 0) {
        LOGE("PrintedPdfDocument: cannot create temp file in %s (%s)", dir.c_str(),
                strerror(errno));
        mClosed = true;
        return;
    }
    ::close(fd);
    mTempPath.assign(pattern.data());
    mSurface = Cairo::PdfSurface::create(mTempPath,
            static_cast<double>(mPageWidth), static_cast<double>(mPageHeight));
}

PrintedPdfDocument::~PrintedPdfDocument() {
    close();
}

PrintedPdfDocument::Page* PrintedPdfDocument::startPage(int pageNumber) {
    if (mClosed) {
        LOGE("PrintedPdfDocument: startPage on a closed document");
        return nullptr;
    }
    if (mFinished) {
        // Java allows pages after writeTo(), but a finished cairo surface is
        // one-way; content drawn on it would be silently discarded.
        LOGE("PrintedPdfDocument: startPage on a finished document");
        return nullptr;
    }
    if (pageNumber < 0) {
        // PageInfo.Builder rejects a negative page number upstream.
        LOGE("PrintedPdfDocument: pageNumber must be non-negative");
        return nullptr;
    }
    if (mCurrentPage != nullptr) {
        // Java startPage: throwIfCurrentPageNotFinished.
        LOGE("PrintedPdfDocument: startPage before the previous page is finished");
        return nullptr;
    }
    Canvas* canvas = new Canvas(mSurface);
    mCurrentPage = new Page(canvas, pageNumber);
    return mCurrentPage;
}

void PrintedPdfDocument::finishPage(Page* page) {
    if (page == nullptr) return;
    if (page != mCurrentPage) {
        // Java throws IllegalStateException("invalid page"); a null check is
        // not enough here — a foreign page, a finished page or the stale
        // pointer of a double finish must not be dereferenced.
        LOGE("PrintedPdfDocument: finishPage on a page not owned by this document");
        return;
    }
    // show_page (NOT copy_page): emits the page and clears the surface for
    // the next one; deleting the Page destroys its cairo context.
    page->mCanvas->show_page();
    mCurrentPage = nullptr;
    delete page;
}

void PrintedPdfDocument::ensureFinished() {
    if (!mClosed && !mFinished && mSurface) {
        // Flush the PDF epilogue; no further pages may be started after.
        mSurface->finish();
        mFinished = true;
    }
}

void PrintedPdfDocument::writeTo(os::ParcelFileDescriptor& destination) {
    if (mClosed) {
        LOGE("PrintedPdfDocument: writeTo on a closed document");
        return;
    }
    ensureFinished();
    copyFileToFd(mTempPath, destination.getFd());
}

void PrintedPdfDocument::writeTo(const std::string& path) {
    if (mClosed) {
        LOGE("PrintedPdfDocument: writeTo on a closed document");
        return;
    }
    ensureFinished();
    const int fd = ::open(path.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) {
        LOGE("PrintedPdfDocument: cannot open %s (%s)", path.c_str(), strerror(errno));
        return;
    }
    copyFileToFd(mTempPath, fd);
    ::close(fd);
}

void PrintedPdfDocument::close() {
    if (mClosed) return;
    if (mCurrentPage != nullptr) {
        // Java close() throws "Current page not finished!"; this face also
        // runs from the destructor, where throwing is not an option — dispose
        // of the abandoned page (its canvas goes first, then the surface).
        LOGE("PrintedPdfDocument: closing a document with an unfinished page");
        delete mCurrentPage;
        mCurrentPage = nullptr;
    }
    if (mSurface) {
        mSurface->finish();
        mSurface.reset();
    }
    ::remove(mTempPath.c_str());
    mClosed = true;
}

int PrintedPdfDocument::getPageWidth() const {
    return mPageWidth;
}

int PrintedPdfDocument::getPageHeight() const {
    return mPageHeight;
}

const Rect& PrintedPdfDocument::getPageContentRect() const {
    return mContentRect;
}

} // namespace print
} // namespace cdroid
