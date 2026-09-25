/*********************************************************************************
 * printtest: standalone GUI debug harness for the android.print port (Wave-1:
 * cdprint only). No XML resources — every view, string and id is built in
 * code (the plain App+Window shape the one-file samples use; no fragments,
 * no CreatePAK).
 *
 * Screen: a vertical LinearLayout with a title, three buttons and a live job
 * list:
 *   "Print PDF file"     PrintManager::print over a PrintFileDocumentAdapter
 *                        backed by a tiny generated sample.pdf (written to
 *                        the app files dir at startup — no bundled asset).
 *   "Print rendered page" custom adapter: builds an off-screen LinearLayout
 *                        with two TextViews, measures it at the page-content
 *                        size in the document's own unit system (points),
 *                        lays it out and draws it into PrintedPdfDocument's
 *                        page canvas.
 *   "Dump jobs"          refreshes the job list from getPrintJobs().
 *
 * A FileSinkPrintService (same shape as the console harness in
 * src/print/printtests.cc) is registered at startup: it streams every queued
 * job's spooled document into /tmp/printtest/sink-<jobid>.pdf and completes
 * the job, so both buttons end in STATE_COMPLETED with an observable file.
 *********************************************************************************/
#include <cdroid.h>
#include <porting/cdlog.h>

#include <core/handler.h>
#include <core/looper.h>
#include <os/parcelfiledescriptor.h>
#include <print/pdf/printedpdfdocument.h>
#include <print/printattributes.h>
#include <print/printdocumentadapter.h>
#include <print/printdocumentinfo.h>
#include <print/printfiledocumentadapter.h>
#include <print/printjobinfo.h>
#include <print/printmanager.h>
#include <printservice/printjob.h>
#include <printservice/printservice.h>
#include <printservice/printerdiscoverysession.h>

#include <cstdio>
#include <ctime>
#include <memory>
#include <string>
#include <vector>

#include <sys/stat.h>
#include <unistd.h>

using cdroid::print::PageRange;
using cdroid::print::PrintAttributes;
using cdroid::print::PrintDocumentAdapter;
using cdroid::print::PrintDocumentInfo;
using cdroid::print::PrintFileDocumentAdapter;
using cdroid::print::PrintJob;
using cdroid::print::PrintJobInfo;
using cdroid::print::PrintManager;
using cdroid::print::PrintedPdfDocument;
using cdroid::os::CancellationSignal;
using cdroid::os::ParcelFileDescriptor;

namespace {

const char* const kSpoolDir = "/tmp/printtest";

void ensureDir(const std::string& path) {
    ::mkdir(path.c_str(), 0755);  // EEXIST is fine
}

// ---------------------------------------------------------------------------
// A tiny valid one-page PDF assembled in memory (a static "asset" without an
// asset pipeline): catalog, pages tree, page, font, one content stream with
// two text lines. Offsets are computed, not hardcoded.
// ---------------------------------------------------------------------------

std::string makeSamplePdf() {
    const std::string content =
            "BT /F1 24 Tf 72 700 Td (CDROID printtest sample page) Tj ET\n"
            "BT /F1 14 Tf 72 664 Td (printed through PrintFileDocumentAdapter) Tj ET\n";
    const std::string objects[] = {
        "<< /Type /Catalog /Pages 2 0 R >>",
        "<< /Type /Pages /Kids [3 0 R] /Count 1 >>",
        "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 612 792] "
        "/Resources << /Font << /F1 5 0 R >> >> /Contents 4 0 R >>",
        std::string("<< /Length ") + std::to_string(content.size())
                + " >>\nstream\n" + content + "endstream",
        "<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>",
    };
    std::string pdf = "%PDF-1.4\n";
    std::vector<size_t> offsets;
    for (size_t i = 0; i < sizeof(objects) / sizeof(objects[0]); i++) {
        offsets.push_back(pdf.size());
        pdf += std::to_string(i + 1) + " 0 obj\n" + objects[i] + "\nendobj\n";
    }
    const size_t xrefAt = pdf.size();
    pdf += "xref\n0 6\n0000000000 65535 f \n";
    char line[32];
    for (size_t off : offsets) {
        ::snprintf(line, sizeof(line), "%010zu 00000 n \n", off);
        pdf += line;
    }
    pdf += "trailer\n<< /Size 6 /Root 1 0 R >>\nstartxref\n"
            + std::to_string(xrefAt) + "\n%%EOF\n";
    return pdf;
}

PrintAttributes a4PortraitAttributes() {
    PrintAttributes::Builder builder;
    builder.setMediaSize(PrintAttributes::MediaSize::ISO_A4())
            .setMinMargins(PrintAttributes::Margins(500, 500, 500, 500))
            .setColorMode(PrintAttributes::COLOR_MODE_COLOR)
            .setDuplexMode(PrintAttributes::DUPLEX_MODE_NONE);
    return builder.build();
}

// ---------------------------------------------------------------------------
// Adapters
// ---------------------------------------------------------------------------

/* Renders an off-screen view tree into the page: onLayout describes an A4
 * portrait single page; onWrite builds a two-TextView LinearLayout, measures
 * it EXACTLY at the page-content size in the document's own units (points —
 * the canvas over the PdfSurface is in pt, so 1 view px == 1 pt == 1/72"),
 * lays it out at the content origin and draws it into the page canvas. */
class RenderedPageAdapter : public PrintDocumentAdapter {
public:
    explicit RenderedPageAdapter(cdroid::Context& context) : mContext(context) {}

    void onLayout(PrintAttributes&, PrintAttributes&, CancellationSignal&,
            LayoutResultCallback callback, cdroid::Bundle*) override {
        PrintDocumentInfo info = PrintDocumentInfo::Builder("rendered-page.pdf")
                .setPageCount(1)
                .setContentType(PrintDocumentInfo::CONTENT_TYPE_DOCUMENT)
                .build();
        callback.onLayoutFinished(info, true);
    }

    void onWrite(std::vector<PageRange>&, ParcelFileDescriptor& destination,
            CancellationSignal&, WriteResultCallback callback) override {
        PrintAttributes attributes = a4PortraitAttributes();
        PrintedPdfDocument document(mContext, attributes);
        PrintedPdfDocument::Page* page = document.startPage(0);
        if (page == nullptr) {
            callback.onWriteFailed("PrintedPdfDocument refused the attributes");
            return;
        }

        const cdroid::Rect content = document.getPageContentRect();
        cdroid::LinearLayout* root = new cdroid::LinearLayout(&mContext);
        root->setOrientation(cdroid::LinearLayout::VERTICAL);
        root->setBackgroundColor(0xFFFFFFFF);
        cdroid::TextView* heading = new cdroid::TextView(&mContext);
        heading->setText("CDROID print render test");
        heading->setTextSize(28);
        heading->setTextColor(0xFF102030);
        cdroid::TextView* body = new cdroid::TextView(&mContext);
        body->setText("Two TextViews, measured at the page-content size and"
                      " drawn off-screen into the PDF page canvas.");
        body->setTextSize(18);
        body->setTextColor(0xFF303030);
        root->addView(heading, new cdroid::LinearLayout::LayoutParams(
                cdroid::ViewGroup::LayoutParams::MATCH_PARENT,
                cdroid::ViewGroup::LayoutParams::WRAP_CONTENT));
        root->addView(body, new cdroid::LinearLayout::LayoutParams(
                cdroid::ViewGroup::LayoutParams::MATCH_PARENT,
                cdroid::ViewGroup::LayoutParams::WRAP_CONTENT));

        root->measure(cdroid::View::MeasureSpec::makeMeasureSpec(
                content.width, cdroid::View::MeasureSpec::EXACTLY),
                cdroid::View::MeasureSpec::makeMeasureSpec(
                content.height, cdroid::View::MeasureSpec::EXACTLY));
        root->layout(content.left, content.top,
                root->getMeasuredWidth(), root->getMeasuredHeight());
        root->draw(page->getCanvas());
        delete root;  // the ViewGroup owns (and deletes) its children

        document.finishPage(page);
        document.writeTo(destination);
        document.close();
        std::vector<PageRange> all;
        all.push_back(PageRange::ALL_PAGES);
        callback.onWriteFinished(all);
    }

private:
    cdroid::Context& mContext;
};

// ---------------------------------------------------------------------------
// FileSinkPrintService: the dummy backend (same shape as the console
// harness). onPrintJobQueued streams the spooled document into
// <spoolDir>/sink-<jobid>.pdf, then start()->complete() (complete() is valid
// only from STATE_STARTED, the upstream contract).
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
    explicit FileSinkPrintService(const std::string& sinkDir)
        : PrintService(cdroid::ComponentName("cdroid.printtest", "FileSinkPrintService"))
        , mSinkDir(sinkDir) {}

    cdroid::printservice::PrinterDiscoverySession* onCreatePrinterDiscoverySession() override {
        return new SinkDiscoverySession();
    }

    void onRequestCancelPrintJob(cdroid::printservice::PrintJob& printJob) override {
        printJob.cancel();
    }

    void onPrintJobQueued(cdroid::printservice::PrintJob& printJob) override {
        const std::string sinkPath = mSinkDir + "/sink-"
                + printJob.getId().flattenToString() + ".pdf";
        const int fd = printJob.getDocument().getDataFd();
        FILE* out = ::fopen(sinkPath.c_str(), "wb");
        if (out != nullptr && fd >= 0) {
            char buffer[4096];
            ssize_t n;
            while ((n = ::read(fd, buffer, sizeof(buffer))) > 0) {
                ::fwrite(buffer, 1, static_cast<size_t>(n), out);
            }
        }
        if (out != nullptr) ::fclose(out);
        if (fd >= 0) {
            if (cdroid::printservice::PrintDocumentSource* source = getDocumentSource()) {
                source->closeDocumentFd(fd);
            } else {
                ::close(fd);
            }
        }
        const bool ok = printJob.start() && printJob.complete();
        LOGD("printtest: sink %s -> %s", sinkPath.c_str(), ok ? "completed" : "FAILED");
    }

private:
    std::string mSinkDir;
};

// ---------------------------------------------------------------------------
// The window
// ---------------------------------------------------------------------------

class MainWindow : public cdroid::Window {
public:
    explicit MainWindow(cdroid::Context& context)
        : Window(0, 0, -1, -1)
        , mContext(context)
        , mSink(kSpoolDir) {
        setBackgroundColor(0xFF202830);
        buildUi();
        wirePrintManager();
    }

    ~MainWindow() {
        // Give an in-flight pipeline a beat to reach onFinish before the
        // app-owned adapters go away (the spooler never deletes them, but it
        // calls into them until then; debug-tool pragmatism).
        struct timespec ts = {0, 300 * 1000 * 1000};
        ::nanosleep(&ts, nullptr);
    }

    /* PRINTTEST_AUTO=1 self-test: click every button through the main
     * looper (the same dispatch a real tap takes), so the whole GUI wiring —
     * print() off the main thread's click handler, the Handler-based
     * EventDispatcher, the sink service — runs without a human at the
     * screen. The observable is the /tmp/printtest artifact set. */
    void postSelfTestSequence() {
        static cdroid::Handler* const main =
                new cdroid::Handler(cdroid::Looper::getMainLooper());
        main->postDelayed([this] {
            LOGD("printtest: self-test click 'Print PDF file'");
            if (mPrintFileButton) mPrintFileButton->performClick();
        }, 600);
        main->postDelayed([this] {
            LOGD("printtest: self-test click 'Print rendered page'");
            if (mPrintRenderedButton) mPrintRenderedButton->performClick();
        }, 1800);
        main->postDelayed([this] {
            LOGD("printtest: self-test click 'Dump jobs'");
            if (mDumpJobsButton) mDumpJobsButton->performClick();
        }, 3200);
    }

private:
    void buildUi() {
        cdroid::ScrollView* scroller = new cdroid::ScrollView(&mContext);
        addView(scroller);
        cdroid::LinearLayout* content = new cdroid::LinearLayout(&mContext);
        content->setOrientation(cdroid::LinearLayout::VERTICAL);
        scroller->addView(content);
        auto row = [&content](cdroid::View* view) {
            cdroid::LinearLayout::LayoutParams* lp =
                    new cdroid::LinearLayout::LayoutParams(
                            cdroid::ViewGroup::LayoutParams::MATCH_PARENT,
                            cdroid::ViewGroup::LayoutParams::WRAP_CONTENT);
            lp->topMargin = lp->leftMargin = lp->rightMargin = 16;
            content->addView(view, lp);
        };

        cdroid::TextView* title = new cdroid::TextView(&mContext);
        title->setText("cdroid print stack debug harness");
        title->setTextSize(24);
        title->setTextColor(0xFFE8E8E8);
        row(title);

        cdroid::TextView* hint = new cdroid::TextView(&mContext);
        hint->setText(std::string("spool: ") + kSpoolDir + "\n"
                "sink copies: " + kSpoolDir + "/sink-<jobid>.pdf");
        hint->setTextSize(14);
        hint->setTextColor(0xFF9AA8B0);
        row(hint);

        cdroid::Button* printFile = new cdroid::Button(&mContext);
        printFile->setText("Print PDF file");
        printFile->setOnClickListener([this](cdroid::View&) { onPrintFileClicked(); });
        row(printFile);
        mPrintFileButton = printFile;

        cdroid::Button* printRendered = new cdroid::Button(&mContext);
        printRendered->setText("Print rendered page");
        printRendered->setOnClickListener([this](cdroid::View&) { onPrintRenderedClicked(); });
        row(printRendered);
        mPrintRenderedButton = printRendered;

        cdroid::Button* dumpJobs = new cdroid::Button(&mContext);
        dumpJobs->setText("Dump jobs");
        dumpJobs->setOnClickListener([this](cdroid::View&) { refreshJobList(); });
        row(dumpJobs);
        mDumpJobsButton = dumpJobs;

        mJobList = new cdroid::TextView(&mContext);
        mJobList->setText("(no jobs yet — press a print button)");
        mJobList->setTextSize(14);
        mJobList->setTextColor(0xFFD0D8DC);
        row(mJobList);
    }

    void wirePrintManager() {
        PrintManager& pm = PrintManager::getInstance();
        // The Executor seam (wifi_fragment.cc pattern): every listener hop
        // and adapter pipeline hop lands on the main looper, like the
        // upstream binder-thread -> main-handler marshalling. The Handler is
        // built lazily: the main looper exists only after App bootstrap.
        pm.initialize([](std::function<void()> runnable) {
            static cdroid::Handler* const main =
                    new cdroid::Handler(cdroid::Looper::getMainLooper());
            main->post(runnable);
        }, kSpoolDir);
        pm.registerPrintService(&mSink);
        pm.addPrintJobStateChangeListener([this]() { refreshJobList(); });
    }

    void onPrintFileClicked() {
        const std::string path = ensureSamplePdf();
        PrintDocumentInfo info = PrintDocumentInfo::Builder("sample.pdf")
                .setPageCount(1)
                .setContentType(PrintDocumentInfo::CONTENT_TYPE_DOCUMENT)
                .build();
        PrintDocumentAdapter* adapter =
                new PrintFileDocumentAdapter(mContext, path, info);
        keepAlive(adapter);
        PrintAttributes attributes = a4PortraitAttributes();
        PrintManager::getInstance().print("printtest-file", adapter, &attributes);
        refreshJobList();
    }

    void onPrintRenderedClicked() {
        PrintDocumentAdapter* adapter = new RenderedPageAdapter(mContext);
        keepAlive(adapter);
        PrintAttributes attributes = a4PortraitAttributes();
        PrintManager::getInstance().print("printtest-rendered", adapter, &attributes);
        refreshJobList();
    }

    /* Adapters are app-owned (the spooler never deletes them) and must
     * outlive their pipeline; the window holds them until teardown. */
    void keepAlive(PrintDocumentAdapter* adapter) {
        mInFlight.emplace_back(adapter);
    }

    std::string ensureSamplePdf() {
        const std::string dir = mContext.getFilesDir();
        const std::string path = dir + "/sample.pdf";
        FILE* out = ::fopen(path.c_str(), "wb");
        if (out != nullptr) {
            const std::string pdf = makeSamplePdf();
            ::fwrite(pdf.data(), 1, pdf.size(), out);
            ::fclose(out);
        } else {
            LOGW("printtest: cannot write %s", path.c_str());
        }
        return path;
    }

    void refreshJobList() {
        if (mJobList == nullptr) return;
        std::string text;
        std::vector<PrintJob> jobs = PrintManager::getInstance().getPrintJobs();
        if (jobs.empty()) {
            text = "(no jobs yet — press a print button)";
        }
        for (PrintJob& job : jobs) {
            const PrintJobInfo& info = job.getInfo();
            char line[256];
            const std::string id = job.getId() != nullptr
                    ? job.getId()->flattenToString() : std::string("(refused)");
            ::snprintf(line, sizeof(line), "%s  [%s]  %s\n",
                    info.getLabel().c_str(),
                    PrintJobInfo::stateToString(info.getState()).c_str(),
                    id.c_str());
            text += line;
        }
        mJobList->setText(text);
    }

    cdroid::Context& mContext;
    cdroid::TextView* mJobList = nullptr;
    cdroid::Button* mPrintFileButton = nullptr;
    cdroid::Button* mPrintRenderedButton = nullptr;
    cdroid::Button* mDumpJobsButton = nullptr;
    FileSinkPrintService mSink;
    std::vector<std::unique_ptr<PrintDocumentAdapter>> mInFlight;
};

} // namespace

int main(int argc, const char* argv[]) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    setvbuf(stderr, nullptr, _IONBF, 0);
    cdroid::App app(argc, argv);
    ensureDir(kSpoolDir);
    MainWindow* window = new MainWindow(app);
    window->setId(1);
    if (::getenv("PRINTTEST_AUTO") != nullptr) {
        window->postSelfTestSequence();
    }
    return app.exec();
}
