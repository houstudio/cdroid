/*********************************************************************************
 * Console verification harness for the android.print framework port (cdprint),
 * Wave-1 surface only: PrintManager/PrintSpooler, PrintDocumentAdapter,
 * PrintFileDocumentAdapter, PrintedPdfDocument, the value types, and the
 * printservice base classes (a file-sink dummy PrintService stands in for a
 * real backend; bips does not exist yet and is never referenced).
 *
 * Headless by design: no App, no Looper, no GUI. The process entry thread is
 * the "main thread" (PrintManager::isOnMainThread's no-looper fallback), so
 * PrintManager::print() is driven directly; a null/inline EventDispatcher
 * makes every adapter hop run synchronously on the spooler worker thread.
 *
 * Test style: plain CHECK() macro + fprintf, process exit code = number of
 * failed checks. Asserts nothing about timing beyond generous poll timeouts
 * (the worker drives the pipeline on its own thread).
 *
 * Expected CMake wiring (integrator): add_executable(printtests printtests.cc)
 * with cdprint's include face: ${CMAKE_CURRENT_SOURCE_DIR} (src/print, gives
 * <print/...> <printservice/...> <os/...>), ${CMAKE_SOURCE_DIR}/src/gui
 * (<core/...> <content/...>), ${CMAKE_BINARY_DIR}/include (<porting/cdlog.h>),
 * ${CAIRO_INCLUDE_DIRS}; linked against cdprint + cdroid (+ cairo/freetype,
 * exactly the private deps cdprint itself carries).
 *********************************************************************************/
#include <os/parcelfiledescriptor.h>
#include <porting/cdlog.h>
#include <print/pagerange.h>
#include <print/pdf/printedpdfdocument.h>
#include <print/printattributes.h>
#include <print/printdocumentinfo.h>
#include <print/printfiledocumentadapter.h>
#include <print/printjobinfo.h>
#include <print/printmanager.h>
#include <printservice/printservice.h>
#include <printservice/printerdiscoverysession.h>

#include <core/canvas.h>
#include <core/context.h>

#include <atomic>
#include <cerrno>
#include <chrono>
#include <climits>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <future>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

using cdroid::Bundle;
using cdroid::print::PageRange;
using cdroid::print::PrintAttributes;
using cdroid::print::PrintDocumentAdapter;
using cdroid::print::PrintDocumentInfo;
using cdroid::print::PrintFileDocumentAdapter;
using cdroid::print::PrintJob;
using cdroid::print::PrintJobId;
using cdroid::print::PrintJobInfo;
using cdroid::print::PrintManager;
using cdroid::print::PrintedPdfDocument;
using cdroid::os::CancellationSignal;
using cdroid::os::ParcelFileDescriptor;

namespace {

const char* const kSpoolDir = "/tmp/cdprint-tests";

// ---------------------------------------------------------------------------
// Test plumbing
// ---------------------------------------------------------------------------

int gChecks = 0;
int gFailures = 0;

#define CHECK(cond, ...) do {                                              \
        gChecks++;                                                          \
        if (!(cond)) {                                                      \
            gFailures++;                                                    \
            fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__);            \
            fprintf(stderr, __VA_ARGS__);                                   \
            fprintf(stderr, "\n");                                          \
        }                                                                   \
    } while (0)

#define CHECK_THROWSinvalid_argument(expr, ...) do {                       \
        gChecks++;                                                          \
        bool threw = false;                                                 \
        try { expr; } catch (const std::invalid_argument&) { threw = true; } \
        CHECK(threw, __VA_ARGS__);                                          \
    } while (0)

std::string readFile(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

bool fileExists(const std::string& path) {
    struct stat st;
    return ::stat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode);
}

long fileSize(const std::string& path) {
    struct stat st;
    if (::stat(path.c_str(), &st) != 0) return -1;
    return static_cast<long>(st.st_size);
}

/* Poll the spooler snapshot until the job leaves the non-terminal states or
 * the timeout expires; returns the last observed state. */
int waitForTerminalState(PrintManager& pm, const PrintJobId& id, int timeoutMs) {
    int state = PrintJobInfo::STATE_CREATED;
    const auto deadline = std::chrono::steady_clock::now()
            + std::chrono::milliseconds(timeoutMs);
    while (std::chrono::steady_clock::now() < deadline) {
        state = pm.getPrintJobInfo(id).getState();
        if (state == PrintJobInfo::STATE_COMPLETED
                || state == PrintJobInfo::STATE_FAILED
                || state == PrintJobInfo::STATE_CANCELED) {
            return state;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return state;
}

/* The worker posts onFinish (inline) around terminal transitions; give it a
 * beat before an adapter may be destroyed, so the harness never races the
 * pipeline's last adapter touch. */
void settle() {
    std::this_thread::sleep_for(std::chrono::milliseconds(150));
}

// ---------------------------------------------------------------------------
// TestContext: the smallest concrete cdroid::Context the print code needs.
// PrintedPdfDocument only calls getCacheDir(); every other pure virtual is a
// throwing stub so an accidental use fails loud instead of silently faking a
// GUI environment. (Resources::Theme cannot even be constructed without a
// real Resources, hence the throw instead of a value.)
// ---------------------------------------------------------------------------

class TestContext : public cdroid::Context {
public:
    std::string getPackageName() const override { return "cdroid.printtests"; }
    void startActivity(const cdroid::Intent&) override {}

    cdroid::Resources::Theme getTheme() override {
        throw std::logic_error("TestContext: no theme headless");
    }
    void setTheme(int) override {}
    const cdroid::DisplayMetrics& getDisplayMetrics() const override {
        throw std::logic_error("TestContext: no metrics headless");
    }

    cdroid::Asset* openAsset(const std::string&) override { return nullptr; }
    Cairo::RefPtr<Cairo::ImageSurface> loadImage(const std::string&, int, int) override {
        return nullptr;
    }
    Cairo::RefPtr<Cairo::ImageSurface> loadImage(int, int, int) override {
        return nullptr;
    }
    Cairo::RefPtr<Cairo::ImageSurface> loadImage(std::istream&, int, int) override {
        return nullptr;
    }

    cdroid::Resources& getResources() override {
        throw std::logic_error("TestContext: no resources headless");
    }
    cdroid::AssetManager& getAssets() override {
        throw std::logic_error("TestContext: no asset manager headless");
    }

    /* Deterministic spool-adjacent cache dir (the base impl would derive
     * $ANDROID_DATA-ish paths). */
    std::string getCacheDir() const override { return kSpoolDir; }
};

// ---------------------------------------------------------------------------
// Adapters
// ---------------------------------------------------------------------------

/* Succeeds: 2-page layout, then writes a fixed 200-byte pattern. */
class OkAdapter : public PrintDocumentAdapter {
public:
    static const int kPayloadBytes = 200;
    std::atomic<int> onStartCalls{0};
    std::atomic<int> onFinishCalls{0};

    void onStart() override { onStartCalls++; }

    void onLayout(PrintAttributes&, PrintAttributes&, CancellationSignal&,
            LayoutResultCallback callback, Bundle*) override {
        PrintDocumentInfo info = PrintDocumentInfo::Builder("ok-job.pdf")
                .setPageCount(2)
                .setContentType(PrintDocumentInfo::CONTENT_TYPE_DOCUMENT)
                .build();
        callback.onLayoutFinished(info, true);
    }

    void onWrite(std::vector<PageRange>&, ParcelFileDescriptor& destination,
            CancellationSignal&, WriteResultCallback callback) override {
        char pattern[kPayloadBytes] = {};  // zero fill; a marker head follows
        ::memcpy(pattern, "PRINTTESTS-OK-PAGE-DATA", 23);
        const int fd = destination.getFd();
        ssize_t written = 0;
        while (written < kPayloadBytes) {
            const ssize_t n = ::write(fd, pattern + written, kPayloadBytes - written);
            if (n <= 0) break;
            written += n;
        }
        if (written != kPayloadBytes) {
            callback.onWriteFailed(std::string("short write: ") + strerror(errno));
            return;
        }
        std::vector<PageRange> all;
        all.push_back(PageRange::ALL_PAGES);
        callback.onWriteFinished(all);
    }

    void onFinish() override { onFinishCalls++; }
};

/* Fails at layout, carrying a distinct reason string. */
class FailingLayoutAdapter : public PrintDocumentAdapter {
public:
    static const char* const kReason;

    void onLayout(PrintAttributes&, PrintAttributes&, CancellationSignal&,
            LayoutResultCallback callback, Bundle*) override {
        callback.onLayoutFailed(kReason);
    }

    void onWrite(std::vector<PageRange>&, ParcelFileDescriptor&,
            CancellationSignal&, WriteResultCallback callback) override {
        callback.onWriteFailed("onWrite must not run after a failed layout");
    }
};

const char* const FailingLayoutAdapter::kReason = "layout exploded (intentional)";

/* Blocks inside onWrite until released; then honors the cancellation signal.
 * This is the upstream-shaped way a cancel lands mid-pipeline: the client
 * cancels the job, the spooler cancels the active signal and moves the job
 * to STATE_CANCELED, and the adapter observes the signal and reports
 * onWriteCancelled. */
class CancelDuringWriteAdapter : public PrintDocumentAdapter {
public:
    CancelDuringWriteAdapter() : mEnteredWrite(mEntered.get_future()) {}

    /* Blocks the caller until the pipeline reached onWrite(). */
    void awaitEnteredWrite() { mEnteredWrite.wait(); }
    void releaseWrite() { mRelease.set_value(); }

    void onLayout(PrintAttributes&, PrintAttributes&, CancellationSignal&,
            LayoutResultCallback callback, Bundle*) override {
        PrintDocumentInfo info = PrintDocumentInfo::Builder("cancel-job.pdf")
                .setPageCount(1)
                .build();
        callback.onLayoutFinished(info, true);
    }

    void onWrite(std::vector<PageRange>&, ParcelFileDescriptor&,
            CancellationSignal& cancellationSignal, WriteResultCallback callback) override {
        mEntered.set_value();
        mRelease.get_future().wait();
        if (cancellationSignal.isCanceled()) {
            callback.onWriteCancelled();
            return;
        }
        callback.onWriteFailed("expected the test to cancel before releasing");
    }

private:
    std::promise<void> mEntered;
    std::future<void> mEnteredWrite;
    std::promise<void> mRelease;
};

// ---------------------------------------------------------------------------
// FileSinkPrintService: the dummy backend. onPrintJobQueued streams the
// spooled document through the PrintDocumentSource fd seam into
// <spoolDir>/sink-<jobid>.pdf and completes the job; cancellations map to
// job.cancel(). Discovery reports one idle sink printer.
// ---------------------------------------------------------------------------

class SinkDiscoverySession : public cdroid::printservice::PrinterDiscoverySession {
public:
    void onStartPrinterDiscovery(const std::vector<cdroid::print::PrinterId>&) override {}
    void onStopPrinterDiscovery() override {}
    void onValidatePrinters(const std::vector<cdroid::print::PrinterId>&) override {}
    void onStartPrinterStateTracking(const cdroid::print::PrinterId&) override {}
    void onStopPrinterStateTracking(const cdroid::print::PrinterId&) override {}
    void onDestroy() override {}
};

class FileSinkPrintService : public cdroid::printservice::PrintService {
public:
    struct SinkResult {
        std::string sourcePath;   // spool-side path the service read from
        std::string sinkPath;     // where the copy landed
        std::string bytes;        // the copied bytes
        bool completed = false;   // job.complete() was reached
    };

    FileSinkPrintService(const std::string& sinkDir)
        : PrintService(cdroid::ComponentName("cdroid.printtests", "FileSinkPrintService"))
        , mSinkDir(sinkDir) {}

    cdroid::printservice::PrinterDiscoverySession* onCreatePrinterDiscoverySession() override {
        return new SinkDiscoverySession();
    }

    void onRequestCancelPrintJob(cdroid::printservice::PrintJob& printJob) override {
        printJob.cancel();
    }

    void onPrintJobQueued(cdroid::printservice::PrintJob& printJob) override {
        SinkResult result;
        result.sourcePath = printJob.getDocument().getDataPath();

        // The document seam: borrow the spooled fd, drain it, hand it back.
        const int fd = printJob.getDocument().getDataFd();
        if (fd >= 0) {
            char buffer[4096];
            ssize_t n;
            while ((n = ::read(fd, buffer, sizeof(buffer))) > 0) {
                result.bytes.append(buffer, static_cast<size_t>(n));
            }
            if (cdroid::printservice::PrintDocumentSource* source = getDocumentSource()) {
                source->closeDocumentFd(fd);
            } else {
                ::close(fd);
            }
        }

        result.sinkPath = mSinkDir + "/sink-" + printJob.getId().flattenToString() + ".pdf";
        FILE* out = ::fopen(result.sinkPath.c_str(), "wb");
        if (out != nullptr) {
            ::fwrite(result.bytes.data(), 1, result.bytes.size(), out);
            ::fclose(out);
        }
        // A real service starts the job when it picks it up and completes it
        // when done (android.printservice.PrintJob.complete() is valid only
        // from STATE_STARTED; BuiltInPrintService's JobQueue does the same
        // start->complete pair).
        result.completed = printJob.start() && printJob.complete();
        mResults.push_back(result);
    }

    const std::vector<SinkResult>& results() const { return mResults; }

private:
    std::string mSinkDir;
    std::vector<SinkResult> mResults;
};

// ---------------------------------------------------------------------------
// 1. Value semantics
// ---------------------------------------------------------------------------

void testValueSemantics() {
    fprintf(stderr, "== 1. value semantics ==\n");

    // MediaSize: registry instances, portrait/landscape flips, equality.
    const PrintAttributes::MediaSize& a4 = PrintAttributes::MediaSize::ISO_A4();
    CHECK(a4.getId() == "ISO_A4", "A4 id is %s", a4.getId().c_str());
    CHECK(a4.getWidthMils() == 8270, "A4 width %d", a4.getWidthMils());
    CHECK(a4.getHeightMils() == 11690, "A4 height %d", a4.getHeightMils());
    CHECK(a4.isPortrait(), "A4 must be portrait");
    CHECK(a4.asPortrait() == a4, "asPortrait on a portrait size is identity");
    CHECK(a4.asLandscape().getWidthMils() == 11690
            && a4.asLandscape().getHeightMils() == 8270,
            "A4 landscape flip wrong");

    const PrintAttributes::MediaSize& letter = PrintAttributes::MediaSize::NA_LETTER();
    CHECK(letter.getWidthMils() == 8500 && letter.getHeightMils() == 11000,
            "Letter mils wrong");

    // NA_LEDGER is 17"x11" (landscape); asPortrait must swap the mils.
    const PrintAttributes::MediaSize& ledger = PrintAttributes::MediaSize::NA_LEDGER();
    CHECK(!ledger.isPortrait(), "Ledger must be landscape");
    PrintAttributes::MediaSize ledgerPortrait = ledger.asPortrait();
    CHECK(ledgerPortrait.getWidthMils() == 11000 && ledgerPortrait.getHeightMils() == 17000,
            "Ledger portrait flip wrong");

    // Upstream equals() compares dimensions only.
    PrintAttributes::MediaSize custom("custom-id", "Custom", 8270, 11690);
    CHECK(custom == a4, "equal dims must compare equal regardless of id");
    CHECK(custom != PrintAttributes::MediaSize::ISO_A5(), "different dims differ");

    // The registry lookup the bips media table will lean on.
    const PrintAttributes::MediaSize* byId =
            PrintAttributes::MediaSize::getStandardMediaSizeById("ISO_A4");
    CHECK(byId != nullptr && *byId == a4, "getStandardMediaSizeById(ISO_A4)");
    CHECK(PrintAttributes::MediaSize::getStandardMediaSizeById("no-such-size") == nullptr,
            "unknown id must not resolve");

    // Margins math + NO_MARGINS.
    PrintAttributes::Margins margins(100, 200, 300, 400);
    CHECK(margins.getLeftMils() == 100 && margins.getTopMils() == 200
            && margins.getRightMils() == 300 && margins.getBottomMils() == 400,
            "Margins getters scrambled");
    CHECK(PrintAttributes::Margins::NO_MARGINS == PrintAttributes::Margins(0, 0, 0, 0),
            "NO_MARGINS must be all-zero");

    // PrintAttributes Builder round-trip.
    PrintAttributes::Builder builder;
    builder.setMediaSize(a4)
            .setResolution(PrintAttributes::Resolution("600x300", "600x300 dpi", 600, 300))
            .setMinMargins(PrintAttributes::Margins(1000, 500, 1000, 500))
            .setColorMode(PrintAttributes::COLOR_MODE_MONOCHROME)
            .setDuplexMode(PrintAttributes::DUPLEX_MODE_LONG_EDGE);
    PrintAttributes attributes = builder.build();
    CHECK(attributes.getMediaSize() != nullptr && *attributes.getMediaSize() == a4,
            "media size did not survive the Builder");
    CHECK(attributes.getResolution() != nullptr
            && attributes.getResolution()->getHorizontalDpi() == 600
            && attributes.getResolution()->getVerticalDpi() == 300,
            "resolution did not survive the Builder");
    CHECK(attributes.getMinMargins() != nullptr
            && attributes.getMinMargins()->getLeftMils() == 1000
            && attributes.getMinMargins()->getTopMils() == 500,
            "margins did not survive the Builder");
    CHECK(attributes.getColorMode() == PrintAttributes::COLOR_MODE_MONOCHROME,
            "color mode lost");
    CHECK(attributes.getDuplexMode() == PrintAttributes::DUPLEX_MODE_LONG_EDGE,
            "duplex mode lost");
    CHECK(attributes.isPortrait(), "A4 attributes must be portrait");
    CHECK(attributes == builder.build(), "identical builds must compare equal");
    CHECK(attributes.hashCode() == builder.build().hashCode(),
            "identical builds must hash equal");
    CHECK(attributes.toString().find("ISO_A4") != std::string::npos,
            "toString must mention the media size");

    // asPortrait on landscape attributes swaps media AND resolution axes.
    // NOTE: the rotation path (printattributes.cc asPortrait/asLandscape)
    // dereferences getMinMargins()/getResolution() unconditionally and routes
    // getColorMode()/getDuplexMode() through the validating setters — unset
    // margins segfault (Java's nullable setMinMargins(null) is a no-op) and
    // unset color/duplex throw "invalid color mode: 0" (Java assigns the
    // fields directly). The test therefore rotates fully-specified
    // attributes; see the deviations list in the task report.
    PrintAttributes::Builder landscapeBuilder;
    landscapeBuilder.setMediaSize(PrintAttributes::MediaSize::NA_LEDGER())
            .setResolution(PrintAttributes::Resolution("600x300", "600x300 dpi", 600, 300))
            .setMinMargins(PrintAttributes::Margins::NO_MARGINS)
            .setColorMode(PrintAttributes::COLOR_MODE_COLOR)
            .setDuplexMode(PrintAttributes::DUPLEX_MODE_NONE);
    PrintAttributes landscape = landscapeBuilder.build();
    CHECK(!landscape.isPortrait(), "ledger attributes are landscape");
    PrintAttributes rotated = landscape.asPortrait();
    CHECK(rotated.isPortrait(), "rotated attributes are portrait");
    CHECK(rotated.getMediaSize() != nullptr
            && rotated.getMediaSize()->getWidthMils() == 11000
            && rotated.getMediaSize()->getHeightMils() == 17000,
            "rotation did not swap the media size");
    CHECK(rotated.getResolution() != nullptr
            && rotated.getResolution()->getHorizontalDpi() == 300
            && rotated.getResolution()->getVerticalDpi() == 600,
            "rotation did not swap the resolution");

    // Zero color/duplex modes throw even though the Builder javadoc says
    // "or zero" — the upstream quirk, kept verbatim.
    CHECK_THROWSinvalid_argument(PrintAttributes::Builder().setColorMode(0),
            "setColorMode(0) must throw");
    CHECK_THROWSinvalid_argument(PrintAttributes::Builder().setDuplexMode(0),
            "setDuplexMode(0) must throw");

    // PageRange.
    PageRange range(1, 3);
    CHECK(range.getStart() == 1 && range.getEnd() == 3, "range endpoints");
    CHECK(range.contains(1) && range.contains(2) && range.contains(3), "contains inclusive");
    CHECK(!range.contains(0) && !range.contains(4), "contains outside");
    CHECK(range.getSize() == 3, "range size");
    CHECK(range == PageRange(1, 3), "range equality");
    CHECK(range.hashCode() == PageRange(1, 3).hashCode(), "range hash");
    CHECK(PageRange::ALL_PAGES == PageRange(0, INT_MAX), "ALL_PAGES shape");
    CHECK(PageRange::ALL_PAGES.contains(100000), "ALL_PAGES contains everything");
    CHECK_THROWSinvalid_argument(PageRange(5, 1), "start>end must throw");
    CHECK_THROWSinvalid_argument(PageRange(-1, 2), "negative start must throw");

    // PrintDocumentInfo.
    CHECK_THROWSinvalid_argument(PrintDocumentInfo::Builder(""),
            "empty document name must throw");
    PrintDocumentInfo docInfo = PrintDocumentInfo::Builder("photo.jpg")
            .setPageCount(2)
            .setContentType(PrintDocumentInfo::CONTENT_TYPE_PHOTO)
            .build();
    CHECK(docInfo.getName() == "photo.jpg", "document name");
    CHECK(docInfo.getPageCount() == 2, "page count");
    CHECK(docInfo.getContentType() == PrintDocumentInfo::CONTENT_TYPE_PHOTO,
            "content type");
    CHECK(docInfo.getDataSize() == 0, "fresh document has no data size");
    CHECK(docInfo == PrintDocumentInfo::Builder("photo.jpg")
            .setPageCount(2)
            .setContentType(PrintDocumentInfo::CONTENT_TYPE_PHOTO)
            .build(),
            "identical documents must compare equal");
    docInfo.setDataSize(12345);
    CHECK(docInfo.getDataSize() == 12345, "data size round-trip");
    CHECK(docInfo != PrintDocumentInfo::Builder("photo.jpg")
            .setPageCount(2)
            .setContentType(PrintDocumentInfo::CONTENT_TYPE_PHOTO)
            .build(),
            "different data sizes must compare unequal");

    // PrintJobInfo Builder round-trip (the spooler-side @hide setters ride on it).
    PrintJobInfo::Builder jobBuilder(nullptr);
    jobBuilder.setName("job-info-check");
    jobBuilder.setState(PrintJobInfo::STATE_QUEUED);
    jobBuilder.setCopies(3);
    jobBuilder.setAttributes(attributes);
    std::vector<PageRange> pages;
    pages.push_back(PageRange(0, 1));
    jobBuilder.setPages(pages);
    jobBuilder.putAdvancedOption("string-opt", "value");
    jobBuilder.putAdvancedOption("int-opt", 7);
    PrintJobInfo jobInfo = jobBuilder.build();
    CHECK(jobInfo.getLabel() == "job-info-check", "job label");
    CHECK(jobInfo.getState() == PrintJobInfo::STATE_QUEUED, "job state");
    CHECK(jobInfo.getCopies() == 3, "copies");
    CHECK(jobInfo.getAttributes() != nullptr
            && *jobInfo.getAttributes() == attributes, "attributes round-trip");
    CHECK(jobInfo.getPages().size() == 1 && jobInfo.getPages()[0] == PageRange(0, 1),
            "pages round-trip");
    CHECK(jobInfo.hasAdvancedOption("string-opt")
            && jobInfo.getAdvancedStringOption("string-opt") != nullptr
            && *jobInfo.getAdvancedStringOption("string-opt") == "value",
            "string advanced option");
    CHECK(jobInfo.getAdvancedIntOption("int-opt") == 7, "int advanced option");
    CHECK(!jobInfo.hasAdvancedOption("missing"), "missing advanced option");
    CHECK(PrintJobInfo::stateToString(PrintJobInfo::STATE_COMPLETED) == "STATE_COMPLETED",
            "stateToString");
}

// ---------------------------------------------------------------------------
// 2. PrintedPdfDocument over cairomm
// ---------------------------------------------------------------------------

void drawPageContent(PrintedPdfDocument::Page* page, int pageNumber) {
    cdroid::Canvas& canvas = page->getCanvas();
    // Black rectangle + text through the Canvas-is-a-Cairo::Context seam.
    canvas.set_source_rgb(0.0, 0.0, 0.0);
    canvas.rectangle(36 + 10, 36 + 10, 200, 100);
    canvas.fill();
    canvas.select_font_face("sans",
            Cairo::ToyFontFace::Slant::NORMAL,
            Cairo::ToyFontFace::Weight::NORMAL);
    canvas.set_font_size(18);
    canvas.move_to(36 + 10, 36 + 150);
    canvas.show_text(std::string("printtests page ") + std::to_string(pageNumber));
}

void testPrintedPdfDocument() {
    fprintf(stderr, "== 2. PrintedPdfDocument ==\n");
    TestContext context;

    PrintAttributes::Builder builder;
    builder.setMediaSize(PrintAttributes::MediaSize::ISO_A4())
            .setMinMargins(PrintAttributes::Margins(500, 500, 500, 500));
    PrintAttributes attributes = builder.build();

    PrintedPdfDocument twoPages(context, attributes);
    // A4 = 8270x11690 mils -> 595x841 pt; 500 mils margins -> 36 pt each.
    CHECK(twoPages.getPageWidth() == 595, "page width %d", twoPages.getPageWidth());
    CHECK(twoPages.getPageHeight() == 841, "page height %d", twoPages.getPageHeight());
    const cdroid::Rect& content = twoPages.getPageContentRect();
    CHECK(content.left == 36 && content.top == 36, "content origin");
    CHECK(content.width == 595 - 72 && content.height == 841 - 72,
            "content size %dx%d", content.width, content.height);

    PrintedPdfDocument::Page* page0 = twoPages.startPage(0);
    CHECK(page0 != nullptr && page0->getNumber() == 0, "page 0 handle");
    drawPageContent(page0, 0);
    twoPages.finishPage(page0);

    PrintedPdfDocument::Page* page1 = twoPages.startPage(1);
    CHECK(page1 != nullptr && page1->getNumber() == 1, "page 1 handle");
    drawPageContent(page1, 1);
    twoPages.finishPage(page1);

    const std::string twoPagePath = std::string(kSpoolDir) + "/pdf-two-pages.pdf";
    twoPages.writeTo(twoPagePath);
    CHECK(fileExists(twoPagePath), "two-page pdf missing");
    std::string bytes = readFile(twoPagePath);
    CHECK(bytes.compare(0, 4, "%PDF", 4) == 0, "pdf magic missing");
    CHECK(bytes.size() > 1000, "pdf suspiciously small: %zu", bytes.size());

    // A one-page document of the same drawing must be smaller: pages grow it.
    PrintedPdfDocument onePage(context, attributes);
    PrintedPdfDocument::Page* only = onePage.startPage(0);
    drawPageContent(only, 0);
    onePage.finishPage(only);
    const std::string onePagePath = std::string(kSpoolDir) + "/pdf-one-page.pdf";
    onePage.writeTo(onePagePath);
    CHECK(fileExists(onePagePath), "one-page pdf missing");
    CHECK(fileSize(twoPagePath) > fileSize(onePagePath),
            "two pages (%ld) must outweigh one page (%ld)",
            fileSize(twoPagePath), fileSize(onePagePath));

    // writeTo(destination fd) streams the same bytes.
    PrintedPdfDocument streamed(context, attributes);
    PrintedPdfDocument::Page* streamedPage = streamed.startPage(0);
    drawPageContent(streamedPage, 0);
    streamed.finishPage(streamedPage);
    const std::string streamedPath = std::string(kSpoolDir) + "/pdf-streamed.pdf";
    ParcelFileDescriptor* out = ParcelFileDescriptor::open(streamedPath,
            ParcelFileDescriptor::MODE_WRITE_ONLY | ParcelFileDescriptor::MODE_CREATE
                    | ParcelFileDescriptor::MODE_TRUNCATE);
    CHECK(out != nullptr, "cannot open streamed output");
    if (out != nullptr) {
        streamed.writeTo(*out);
        out->close();
        delete out;
    }
    CHECK(readFile(streamedPath) == readFile(onePagePath),
            "fd-write and path-write must produce identical bytes");

    // Attributes without a media size are refused (upstream would NPE).
    PrintAttributes empty;
    PrintedPdfDocument refused(context, empty);
    CHECK(refused.startPage(0) == nullptr, "empty attributes must refuse pages");
}

// ---------------------------------------------------------------------------
// 3+4. Spooler end-to-end with the FileSinkPrintService
// ---------------------------------------------------------------------------

PrintAttributes defaultTestAttributes() {
    PrintAttributes::Builder builder;
    builder.setMediaSize(PrintAttributes::MediaSize::ISO_A4())
            .setMinMargins(PrintAttributes::Margins(500, 500, 500, 500))
            .setColorMode(PrintAttributes::COLOR_MODE_COLOR)
            .setDuplexMode(PrintAttributes::DUPLEX_MODE_NONE);
    return builder.build();
}

void testSpoolerEndToEnd() {
    fprintf(stderr, "== 3+4. spooler end-to-end (file-sink service) ==\n");

    PrintManager& pm = PrintManager::getInstance();
    PrintAttributes attributes = defaultTestAttributes();

    FileSinkPrintService sink(kSpoolDir);
    pm.registerPrintService(&sink);
    CHECK(pm.getPrintServices().size() == 1, "service did not register");
    pm.registerPrintService(&sink);  // idempotent, like a bound service
    CHECK(pm.getPrintServices().size() == 1, "double registration must dedupe");

    // -- happy path: layout ok -> write ok -> dispatched -> sink -> completed
    {
        OkAdapter adapter;
        PrintJob job = pm.print("ok-job", &adapter, &attributes);
        CHECK(job.getId() != nullptr, "print() refused a valid request");
        const int state = waitForTerminalState(pm, *job.getId(), 10000);
        CHECK(state == PrintJobInfo::STATE_COMPLETED, "ok-job ended in %s",
                PrintJobInfo::stateToString(state).c_str());
        settle();
        CHECK(adapter.onStartCalls == 1, "onStart calls %d", adapter.onStartCalls.load());
        CHECK(adapter.onFinishCalls == 1, "onFinish calls %d", adapter.onFinishCalls.load());
        CHECK(job.isCompleted(), "client-side isCompleted");

        // Layout result bookkeeping on the spooler row.
        PrintJobInfo info = pm.getPrintJobInfo(*job.getId());
        CHECK(info.getDocumentInfo() != nullptr
                && info.getDocumentInfo()->getPageCount() == 2,
                "layout info not recorded");

        // The service-side copy.
        CHECK(sink.results().size() == 1, "sink saw %zu jobs", sink.results().size());
        if (sink.results().size() == 1) {
            const FileSinkPrintService::SinkResult& result = sink.results()[0];
            CHECK(result.completed, "sink job did not complete");
            CHECK(static_cast<int>(result.bytes.size()) == OkAdapter::kPayloadBytes,
                    "sink copied %zu bytes", result.bytes.size());
            CHECK(result.bytes.compare(0, 23, "PRINTTESTS-OK-PAGE-DATA") == 0,
                    "payload head corrupted");
            CHECK(result.sourcePath.find("/print_jobs/job_") != std::string::npos,
                    "spool path looks wrong: %s", result.sourcePath.c_str());
            CHECK(fileExists(result.sinkPath), "sink file missing: %s",
                    result.sinkPath.c_str());
            CHECK(fileSize(result.sinkPath) == OkAdapter::kPayloadBytes,
                    "sink file size %ld", fileSize(result.sinkPath));
        }

        // The client-side list sees the finished job.
        CHECK(pm.getPrintJobs().size() == 1, "getPrintJobs count %zu",
                pm.getPrintJobs().size());
    }

    // -- layout failure -> STATE_FAILED with the reason as status
    {
        FailingLayoutAdapter adapter;
        PrintJob job = pm.print("fail-job", &adapter, &attributes);
        const int state = waitForTerminalState(pm, *job.getId(), 10000);
        CHECK(state == PrintJobInfo::STATE_FAILED, "fail-job ended in %s",
                PrintJobInfo::stateToString(state).c_str());
        settle();
        PrintJobInfo info = pm.getPrintJobInfo(*job.getId());
        CHECK(info.getStatus() == FailingLayoutAdapter::kReason,
                "failure reason lost: '%s'", info.getStatus().c_str());
        CHECK(job.isFailed(), "client-side isFailed");
        // A failed layout never reaches the sink.
        CHECK(sink.results().size() == 1, "failed job must not reach the service");
    }

    // -- cancel while blocked inside onWrite -> STATE_CANCELED
    {
        CancelDuringWriteAdapter adapter;
        PrintJob job = pm.print("cancel-job", &adapter, &attributes);
        adapter.awaitEnteredWrite();
        // Client PrintJob::cancel() refuses STATE_CREATED jobs; the direct
        // manager entry point is the spooler's cancel request, exactly what
        // the print UI does for a job still being laid out/written.
        pm.cancelPrintJob(*job.getId());
        adapter.releaseWrite();
        const int state = waitForTerminalState(pm, *job.getId(), 10000);
        CHECK(state == PrintJobInfo::STATE_CANCELED, "cancel-job ended in %s",
                PrintJobInfo::stateToString(state).c_str());
        settle();
        CHECK(job.isCancelled(), "client-side isCancelled");
        // The cancel never handed the job to the service.
        CHECK(sink.results().size() == 1, "canceled job must not reach the service");
    }

    pm.unregisterPrintService(&sink);
    CHECK(pm.getPrintServices().empty(), "service did not unregister");

    // -- late registration re-dispatches an already-queued job (the
    //    RemotePrintService connect semantics): with no service registered
    //    the pipeline stops at STATE_QUEUED; connecting a fresh service then
    //    drains the queue and completes the job.
    {
        OkAdapter adapter;
        PrintJob job = pm.print("late-job", &adapter, &attributes);
        int state = PrintJobInfo::STATE_CREATED;
        const auto deadline = std::chrono::steady_clock::now()
                + std::chrono::milliseconds(10000);
        while (std::chrono::steady_clock::now() < deadline) {
            state = pm.getPrintJobInfo(*job.getId()).getState();
            if (state == PrintJobInfo::STATE_QUEUED) break;
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        CHECK(state == PrintJobInfo::STATE_QUEUED,
                "job never queued without services: %s",
                PrintJobInfo::stateToString(state).c_str());

        FileSinkPrintService lateSink(kSpoolDir);
        pm.registerPrintService(&lateSink);
        const int finalState = waitForTerminalState(pm, *job.getId(), 10000);
        CHECK(finalState == PrintJobInfo::STATE_COMPLETED,
                "late-job ended in %s", PrintJobInfo::stateToString(finalState).c_str());
        settle();
        CHECK(lateSink.results().size() == 1, "late sink saw %zu jobs",
                lateSink.results().size());
        if (lateSink.results().size() == 1) {
            CHECK(lateSink.results()[0].completed, "late sink job did not complete");
            CHECK(fileExists(lateSink.results()[0].sinkPath), "late sink file missing");
        }
        pm.unregisterPrintService(&lateSink);
    }
}

// ---------------------------------------------------------------------------
// 5. PrintFileDocumentAdapter against a temp file
// ---------------------------------------------------------------------------

void testPrintFileDocumentAdapter() {
    fprintf(stderr, "== 5. PrintFileDocumentAdapter ==\n");
    TestContext context;

    // A deterministic payload big enough to exercise the 8k copy loop's
    // multi-chunk path.
    std::string payload;
    payload.reserve(8192 * 3 + 137);
    for (size_t i = 0; i < 8192 * 3 + 137; i++) {
        payload.push_back(static_cast<char>((i * 31 + 7) & 0xFF));
    }
    const std::string srcPath = std::string(kSpoolDir) + "/file-adapter-src.pdf";
    FILE* src = ::fopen(srcPath.c_str(), "wb");
    CHECK(src != nullptr, "cannot create source payload");
    if (src != nullptr) {
        ::fwrite(payload.data(), 1, payload.size(), src);
        ::fclose(src);
    }

    PrintDocumentInfo info = PrintDocumentInfo::Builder("file-adapter-src.pdf")
            .setPageCount(1)
            .setContentType(PrintDocumentInfo::CONTENT_TYPE_DOCUMENT)
            .build();
    PrintFileDocumentAdapter adapter(context, srcPath, info);

    PrintAttributes oldAttributes;
    PrintAttributes newAttributes = defaultTestAttributes();
    CancellationSignal signal;

    // onLayout refreshes the data size from the file on disk.
    bool layoutFinished = false;
    bool layoutFailed = false;
    PrintDocumentInfo laidOut;
    PrintDocumentAdapter::LayoutResultCallback layoutCallback;
    layoutCallback.onLayoutFinished = [&](const PrintDocumentInfo& result, bool) {
        layoutFinished = true;
        laidOut = result;
    };
    layoutCallback.onLayoutFailed = [&](const std::string&) { layoutFailed = true; };
    adapter.onLayout(oldAttributes, newAttributes, signal, layoutCallback, nullptr);
    CHECK(layoutFinished && !layoutFailed, "layout did not finish");
    CHECK(laidOut.getName() == "file-adapter-src.pdf", "layout name");
    CHECK(laidOut.getPageCount() == 1, "layout page count");
    CHECK(laidOut.getDataSize() == static_cast<int64_t>(payload.size()),
            "layout data size %lld != %zu",
            static_cast<long long>(laidOut.getDataSize()), payload.size());

    // onWrite streams the file bytes into the destination descriptor.
    const std::string outPath = std::string(kSpoolDir) + "/file-adapter-out.pdf";
    ParcelFileDescriptor* destination = ParcelFileDescriptor::open(outPath,
            ParcelFileDescriptor::MODE_WRITE_ONLY | ParcelFileDescriptor::MODE_CREATE
                    | ParcelFileDescriptor::MODE_TRUNCATE);
    CHECK(destination != nullptr, "cannot open write destination");
    bool writeFinished = false;
    bool writeFailed = false;
    std::vector<PageRange> writtenPages;
    PrintDocumentAdapter::WriteResultCallback writeCallback;
    writeCallback.onWriteFinished = [&](const std::vector<PageRange>& pages) {
        writeFinished = true;
        writtenPages = pages;
    };
    writeCallback.onWriteFailed = [&](const std::string&) { writeFailed = true; };
    std::vector<PageRange> allPages;
    allPages.push_back(PageRange::ALL_PAGES);
    if (destination != nullptr) {
        adapter.onWrite(allPages, *destination, signal, writeCallback);
        destination->close();
        delete destination;
    }
    CHECK(writeFinished && !writeFailed, "write did not finish");
    CHECK(writtenPages.size() == 1 && writtenPages[0] == PageRange::ALL_PAGES,
            "write pages");
    CHECK(readFile(outPath) == payload, "written bytes differ from the source file");

    // A missing file fails the layout loudly.
    PrintFileDocumentAdapter missing(context, std::string(kSpoolDir) + "/no-such-file.pdf",
            info);
    bool missingFailed = false;
    bool missingFinished = false;
    PrintDocumentAdapter::LayoutResultCallback missingCallback;
    missingCallback.onLayoutFinished = [&](const PrintDocumentInfo&, bool) {
        missingFinished = true;
    };
    missingCallback.onLayoutFailed = [&](const std::string&) { missingFailed = true; };
    missing.onLayout(oldAttributes, newAttributes, signal, missingCallback, nullptr);
    CHECK(missingFailed && !missingFinished, "missing file must fail the layout");
}

} // namespace

int main() {
    setvbuf(stdout, nullptr, _IONBF, 0);
    fprintf(stderr, "printtests: cdprint Wave-1 console harness\n");

    // Fresh spool dir per run.
    const std::string wipe = std::string("rm -rf ") + kSpoolDir;
    if (::system(wipe.c_str()) != 0) {
        fprintf(stderr, "warn: could not wipe %s\n", kSpoolDir);
    }
    if (::mkdir(kSpoolDir, 0755) != 0 && errno != EEXIST) {
        fprintf(stderr, "FATAL: cannot create %s (%s)\n", kSpoolDir, strerror(errno));
        return 1;
    }

    // Headless install: an inline dispatcher makes every pipeline hop run on
    // the spooler worker thread (a null dispatcher would behave the same).
    PrintManager& pm = PrintManager::getInstance();
    pm.initialize(PrintManager::EventDispatcher([](std::function<void()> task) {
        task();
    }), kSpoolDir);

    testValueSemantics();
    testPrintedPdfDocument();
    testSpoolerEndToEnd();
    testPrintFileDocumentAdapter();

    fprintf(stderr, "\nprinttests: %d checks, %d failures\n", gChecks, gFailures);
    return gFailures;
}
