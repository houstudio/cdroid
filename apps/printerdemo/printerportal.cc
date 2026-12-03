/*********************************************************************************
 * Real PrinterPortal implementation (gated build only). Everything here runs
 * on the main thread except the telemetry fetch, which posts back through
 * the same dispatcher seam the wifi page uses.
 *********************************************************************************/
#include "printerportal.h"
#include "R.h"

#ifdef CDROID_PRINT_ENABLED

#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <unistd.h>
#include <fstream>
#include <memory>
#include <thread>

#include <cdroid.h>
#include <widget/linearlayout.h>
#include <widget/textview.h>
#include "printer_viewmodel.h"

#include <print/printmanager.h>
#include <print/printdocumentadapter.h>
#include <print/printdocumentinfo.h>
#include <print/printattributes.h>
#include <print/pagerange.h>
#include <print/printerdiscoverysession.h>
#include <print/printerinfo.h>
#include <print/pdf/printedpdfdocument.h>
#include <os/parcelfiledescriptor.h>
#include <os/cancellationsignal.h>
#include <bips/builtinprintservice.h>
#include <bips/discovery/manualdiscovery.h>
#include <net/nsd/nsdmanager.h>
#include <net/ipp/ipphelper.h>
#include <net/ipp/localprintercapabilities.h>
#include <text/String.h>
#include <text/staticlayout.h>
#include <text/textpaint.h>
#include <codecs/imagedecoder.h>
#include <porting/cdlog.h>

using cdroid::print::PrintManager;
using cdroid::print::PrintDocumentAdapter;
using cdroid::print::PrintDocumentInfo;
using cdroid::print::PrintAttributes;
using cdroid::print::PageRange;
using cdroid::print::PrinterInfo;
using cdroid::os::ParcelFileDescriptor;
using cdroid::os::CancellationSignal;

namespace printerdemo {
namespace {

/* Media table the options screen indexes into (PrintParams::mediaIndex). */
const PrintAttributes::MediaSize& mediaOf(int index) {
    switch (index) {
        case 1: return PrintAttributes::MediaSize::ISO_A5();
        case 2: return PrintAttributes::MediaSize::ISO_B4();
        case 3: return PrintAttributes::MediaSize::NA_LETTER();
        default: return PrintAttributes::MediaSize::ISO_A4();
    }
}

cdroid::bips::BuiltInPrintService* sService = nullptr;
std::string sDefaultPrinterUri;   // uuid-form identity uri of the first seen
std::string sDefaultPrinterPath;  // ipp://host:port/rp from the nsd TXT
std::string sDefaultPrinterName;  // display name of the default printer
cdroid::print::PrinterId* sDefaultPrinterId = nullptr;  // owned copy
std::thread sTelemetryWorker;    // joinable telemetry worker (exit quiesce)
std::vector<PrinterPortal::PrintTarget> sPrinters;   // live discovery list
std::vector<cdroid::print::PrinterId*> sPrinterIds;  // owned copies (job targets)
// The persistent client session (quiet pass in init() + app-driven rescans).
cdroid::print::PrinterDiscoverySession* sSession = nullptr;
// App-level change listeners (ticket-keyed so a dead fragment's removal by
// ticket is always safe), fired on the dispatch (main) thread.
std::vector<std::pair<int64_t, std::function<void()>>> sChangeListeners;
int64_t sNextListenerTicket = 1;
// Search-settle state: mDNS browse has no completion signal, so "the pass is
// over" = 5s of quiet after the last change event. sSearchGeneration
// invalidates in-flight settle timers (each change bumps it).
bool sSearchSettled = false;
uint32_t sSearchGeneration = 0;

cdroid::Handler& portalHandler() {
    static cdroid::Handler* const h = new cdroid::Handler(cdroid::Looper::getMainLooper());
    return *h;
}

/* Fire the app change listeners on the dispatch (main) thread — the one
 * delivery path for list/default changes so every page stays in step. */
void firePrintersChanged() {
    std::vector<std::function<void()>> toFire;
    toFire.reserve(sChangeListeners.size());
    for (const auto& entry : sChangeListeners) toFire.push_back(entry.second);
    for (const std::function<void()>& fire : toFire) fire();
}

/* (Re)arm the settle timer: 5s of list-quiet with an empty list settles the
 * pass; any change event re-arms it. Settling fires the change listeners so
 * the UIs re-read isSearchSettled() and swap 正在搜索打印机… for 未发现打印机. */
void armSearchSettle() {
    sSearchSettled = false;
    const uint32_t generation = ++sSearchGeneration;
    portalHandler().postDelayed([generation]() {
        if (generation != sSearchGeneration || !sPrinters.empty()) return;
        sSearchSettled = true;
        std::vector<std::function<void()>> toFire;
        toFire.reserve(sChangeListeners.size());
        for (const auto& entry : sChangeListeners) toFire.push_back(entry.second);
        for (const std::function<void()>& fire : toFire) fire();
    }, 5000);
}

void installDispatcher() {
    // wifi_fragment.cc pattern: post onto the main-looper Handler.
    cdroid::bips::EventDispatcher dispatcher = [](std::function<void()> task) {
        static cdroid::Handler* const main =
                new cdroid::Handler(cdroid::Looper::getMainLooper());
        main->post(task);
    };
    PrintManager::getInstance().initialize(dispatcher, "/tmp/printerdemo-print");
    cdroid::net::nsd::NsdManager::getInstance().setEventDispatcher(dispatcher);
}

/* The off-screen status report: the page this whole module exists to print —
 * the device's own UI data laid out onto paper. */
class StatusReportAdapter : public PrintDocumentAdapter {
public:
    StatusReportAdapter(cdroid::Context& context, const PrinterViewModel& vm)
        : mContext(context), mVm(vm) {}

    void onLayout(PrintAttributes&, PrintAttributes&, CancellationSignal&,
            LayoutResultCallback callback, cdroid::Bundle*) override {
        PrintDocumentInfo info = PrintDocumentInfo::Builder("device-status-report.pdf")
                .setPageCount(1)
                .setContentType(PrintDocumentInfo::CONTENT_TYPE_DOCUMENT)
                .build();
        callback.onLayoutFinished(info, true);
    }

    void onWrite(std::vector<PageRange>&, ParcelFileDescriptor& destination,
            CancellationSignal&, WriteResultCallback callback) override {
        PrintAttributes attributes = PrintAttributes::Builder()
                .setMediaSize(PrintAttributes::MediaSize::ISO_A4())
                .setMinMargins(PrintAttributes::Margins::NO_MARGINS)
                .setColorMode(PrintAttributes::COLOR_MODE_MONOCHROME)
                .build();
        cdroid::print::PrintedPdfDocument document(mContext, attributes);
        cdroid::print::PrintedPdfDocument::Page* page = document.startPage(0);
        if (page == nullptr) {
            callback.onWriteFailed("PrintedPdfDocument refused the attributes");
            return;
        }
        const cdroid::Rect content = document.getPageContentRect();
        cdroid::LinearLayout* root = buildReport(content.width);
        root->measure(cdroid::View::MeasureSpec::makeMeasureSpec(
                        content.width, cdroid::View::MeasureSpec::EXACTLY),
                cdroid::View::MeasureSpec::makeMeasureSpec(
                        content.height, cdroid::View::MeasureSpec::EXACTLY));
        root->layout(content.left, content.top,
                root->getMeasuredWidth(), root->getMeasuredHeight());
        root->draw(page->getCanvas());
        delete root;  // ViewGroup deletes its children

        document.finishPage(page);
        document.writeTo(destination);
        document.close();
        std::vector<PageRange> all{PageRange::ALL_PAGES};
        callback.onWriteFinished(all);
    }

private:
    cdroid::LinearLayout* buildReport(int pageWidth);

    cdroid::Context& mContext;
    const PrinterViewModel& mVm;
};

cdroid::LinearLayout* StatusReportAdapter::buildReport(int pageWidth) {
    cdroid::LinearLayout* root = new cdroid::LinearLayout(&mContext);
    root->setOrientation(cdroid::LinearLayout::VERTICAL);
    root->setBackgroundColor(0xFFFFFFFF);
    auto add = [this, root](const std::string& text, float size, int color) {
        cdroid::TextView* tv = new cdroid::TextView(&mContext);
        tv->setText(text);
        tv->setTextSize(size);
        tv->setTextColor(color);
        root->addView(tv, new cdroid::LinearLayout::LayoutParams(
                cdroid::ViewGroup::LayoutParams::MATCH_PARENT,
                cdroid::ViewGroup::LayoutParams::WRAP_CONTENT));
        return tv;
    };
    (void)pageWidth;
    add(mContext.getString(printerdemo::R::string::portal_report_title), 26, 0xFF102030);
    add("", 10, 0xFF000000);
    add(mContext.getString(printerdemo::R::string::portal_status) + mVm.getStatusText(), 18, 0xFF303030);
    std::string inks = mContext.getString(printerdemo::R::string::portal_ink);
    for (const auto& ink : mVm.getInks()) {
        inks += ink.label + " " + std::to_string(ink.percent()) + "%   ";
    }
    add(inks, 18, 0xFF303030);
    const auto& paper = mVm.getPaper();
    add(mContext.getString(printerdemo::R::string::portal_paper, {std::to_string(paper.remaining)})
            + "/" + std::to_string(paper.capacity), 18, 0xFF303030);
    add(mContext.getString(printerdemo::R::string::portal_total, {std::to_string(mVm.getTotalPrints()),
            std::to_string(mVm.getTotalCopies()), std::to_string(mVm.getTotalScans())}),
            18, 0xFF303030);
    add(mContext.getString(printerdemo::R::string::portal_network) + mVm.getNetwork(), 18, 0xFF303030);
    add("", 10, 0xFF000000);
    add("— CDROID android.print · mDNS→IPP Print-Job · PDF —", 13, 0xFF808080);
    return root;
}

}  // namespace

namespace {

/* Byte-exact pass-through of a local PDF: onLayout reports an unknown page
 * count (the spooler never asks us to re-render), onWrite streams the file
 * into the destination fd. Upstream analog: PrintDocumentAdapter samples
 * that print a downloaded/exported file. */
class FilePrintAdapter : public PrintDocumentAdapter {
public:
    explicit FilePrintAdapter(const std::string& path) : mPath(path) {
        const size_t slash = mPath.rfind('/');
        mName = slash == std::string::npos ? mPath : mPath.substr(slash + 1);
    }

    void onLayout(PrintAttributes&, PrintAttributes&, CancellationSignal&,
            LayoutResultCallback callback, cdroid::Bundle*) override {
        PrintDocumentInfo info = PrintDocumentInfo::Builder(mName)
                .setPageCount(PrintDocumentInfo::PAGE_COUNT_UNKNOWN)
                .setContentType(PrintDocumentInfo::CONTENT_TYPE_DOCUMENT)
                .build();
        callback.onLayoutFinished(info, true);
    }

    void onWrite(std::vector<PageRange>&, ParcelFileDescriptor& destination,
            CancellationSignal&, WriteResultCallback callback) override {
        const int in = ::open(mPath.c_str(), O_RDONLY);
        if (in < 0) {
            callback.onWriteFailed("cannot open " + mPath + ": " + strerror(errno));
            return;
        }
        const int out = destination.getFd();
        char buffer[64 * 1024];
        ssize_t n;
        while ((n = ::read(in, buffer, sizeof(buffer))) > 0) {
            ssize_t written = 0;
            while (written < n) {
                const ssize_t w = ::write(out, buffer + written, n - written);
                if (w < 0) {
                    ::close(in);
                    callback.onWriteFailed(std::string("write failed: ") + strerror(errno));
                    return;
                }
                written += w;
            }
        }
        ::close(in);
        if (n < 0) {
            callback.onWriteFailed(std::string("read failed: ") + strerror(errno));
            return;
        }
        std::vector<PageRange> all{PageRange::ALL_PAGES};
        callback.onWriteFinished(all);
    }

private:
    std::string mPath;
    std::string mName;
};

}  // namespace

namespace {

/* Document classification for printFile: PDF goes through byte-exact,
 * images and text are rasterized/typeset onto A4 pages by the adapters
 * below (the print pipeline itself stays PDF-direct). */
using DocKind = PrinterPortal::DocKind;   // kPdf/kImage/kText live on the portal

DocKind kindOf(const std::string& path) {
    return PrinterPortal::classify(path);
}

std::string baseNameOf(const std::string& path) {
    const size_t slash = path.rfind('/');
    return slash == std::string::npos ? path : path.substr(slash + 1);
}

PrintAttributes a4ColorAttributes() {
    // PrintedPdfDocument refuses attributes without BOTH a media size and
    // explicit margins (PrintedPdfDocument.java NPEs on the margins field).
    return PrintAttributes::Builder()
            .setMediaSize(PrintAttributes::MediaSize::ISO_A4())
            .setMinMargins(PrintAttributes::Margins::NO_MARGINS)
            .setColorMode(PrintAttributes::COLOR_MODE_COLOR)
            .build();
}

/* One A4 page holding the image centered, aspect preserved, inside the
 * content rect. The decode path is the ImageView file:// one
 * (ImageDecoder::decodeDrawableStream, imageview.cc). */
class ImagePrintAdapter : public PrintDocumentAdapter {
public:
    ImagePrintAdapter(cdroid::Context& context, const std::string& path)
        : mContext(context), mPath(path) {}

    void onLayout(PrintAttributes&, PrintAttributes&, CancellationSignal&,
            LayoutResultCallback callback, cdroid::Bundle*) override {
        PrintDocumentInfo info = PrintDocumentInfo::Builder(baseNameOf(mPath))
                .setPageCount(1)
                .setContentType(PrintDocumentInfo::CONTENT_TYPE_DOCUMENT)
                .build();
        callback.onLayoutFinished(info, true);
    }

    void onWrite(std::vector<PageRange>&, ParcelFileDescriptor& destination,
            CancellationSignal&, WriteResultCallback callback) override {
        auto stream = std::make_unique<std::ifstream>(mPath, std::ios::binary);
        if (!stream || !*stream) {
            callback.onWriteFailed("cannot open " + mPath);
            return;
        }
        cdroid::Drawable* image = cdroid::ImageDecoder::decodeDrawableStream(
                &mContext, std::move(stream), mPath);
        if (image == nullptr) {
            callback.onWriteFailed("cannot decode image " + mPath);
            return;
        }
        PrintAttributes attributes = a4ColorAttributes();
        cdroid::print::PrintedPdfDocument document(mContext, attributes);
        cdroid::print::PrintedPdfDocument::Page* page = document.startPage(0);
        if (page == nullptr) {
            delete image;
            callback.onWriteFailed("PrintedPdfDocument refused the attributes");
            return;
        }
        cdroid::Canvas& canvas = page->getCanvas();
        canvas.set_source_rgb(1.0, 1.0, 1.0);   // opaque white page
        canvas.paint();
        const cdroid::Rect content = document.getPageContentRect();
        const int iw = image->getIntrinsicWidth();
        const int ih = image->getIntrinsicHeight();
        if (iw > 0 && ih > 0) {
            const float scale = std::min(content.width / (float)iw,
                    content.height / (float)ih);
            const int w = (int)(iw * scale);
            const int h = (int)(ih * scale);
            const int left = content.left + (content.width - w) / 2;
            const int top = content.top + (content.height - h) / 2;
            image->setBounds(left, top, left + w, top + h);
            image->draw(canvas);
        }
        delete image;
        document.finishPage(page);
        document.writeTo(destination);
        document.close();
        std::vector<PageRange> all{PageRange::ALL_PAGES};
        callback.onWriteFinished(all);
    }

private:
    cdroid::Context& mContext;
    std::string mPath;
};

/* Typesets the whole (capped) text through StaticLayout and paginates by
 * content-rect height; per page it draws the visible line range. */
class TextPrintAdapter : public PrintDocumentAdapter {
public:
    TextPrintAdapter(cdroid::Context& context, const std::string& path)
        : mContext(context), mPath(path) {}

    void onLayout(PrintAttributes&, PrintAttributes&, CancellationSignal&,
            LayoutResultCallback callback, cdroid::Bundle*) override {
        PrintDocumentInfo info = PrintDocumentInfo::Builder(baseNameOf(mPath))
                .setPageCount(PrintDocumentInfo::PAGE_COUNT_UNKNOWN)
                .setContentType(PrintDocumentInfo::CONTENT_TYPE_DOCUMENT)
                .build();
        callback.onLayoutFinished(info, true);
    }

    void onWrite(std::vector<PageRange>&, ParcelFileDescriptor& destination,
            CancellationSignal&, WriteResultCallback callback) override {
        std::ifstream in(mPath, std::ios::binary);
        if (!in) {
            callback.onWriteFailed("cannot open " + mPath);
            return;
        }
        std::string utf8((std::istreambuf_iterator<char>(in)),
                std::istreambuf_iterator<char>());
        if (utf8.empty()) utf8 = "(empty file)";
        if (utf8.size() > 256 * 1024) utf8.resize(256 * 1024);   // sanity cap

        PrintAttributes attributes = a4ColorAttributes();
        cdroid::print::PrintedPdfDocument document(mContext, attributes);
        const cdroid::Rect content = document.getPageContentRect();
        cdroid::String text(utf8);
        cdroid::TextPaint paint;
        paint.setTextSize(10);
        paint.setColor(0xFF202020);
        cdroid::StaticLayout layout(&text, &paint, content.width,
                cdroid::Layout::Alignment::ALIGN_NORMAL, 1.0f, 0.0f, true);

        const int pageHeight = content.height;
        const int totalPages = std::max(1,
                (layout.getHeight() + pageHeight - 1) / pageHeight);
        int line = 0;
        const int lineCount = layout.getLineCount();
        for (int p = 0; p < totalPages; ++p) {
            cdroid::print::PrintedPdfDocument::Page* page = document.startPage(p);
            if (page == nullptr) break;
            cdroid::Canvas& canvas = page->getCanvas();
            canvas.set_source_rgb(1.0, 1.0, 1.0);
            canvas.paint();
            const int pageTop = p * pageHeight;
            const int pageBottom = pageTop + pageHeight;
            const int firstLine = line;
            while (line < lineCount && layout.getLineTop(line) < pageBottom) ++line;
            canvas.save();
            canvas.translate(content.left, content.top - pageTop);
            layout.drawText(canvas, firstLine, line - 1);
            canvas.restore();
            document.finishPage(page);
        }
        document.writeTo(destination);
        document.close();
        std::vector<PageRange> all{PageRange::ALL_PAGES};
        callback.onWriteFinished(all);
    }

private:
    cdroid::Context& mContext;
    std::string mPath;
};

}  // namespace

bool PrinterPortal::available() {
    return true;
}

void PrinterPortal::init() {
    if (sService != nullptr) return;
    installDispatcher();
    static cdroid::bips::BuiltInPrintService service(
            cdroid::ComponentName("com.cdroid.printerdemo", "BuiltInPrintService"),
            "/tmp/printerdemo-print");
    sService = &service;
    PrintManager::getInstance().registerPrintService(&service);

    // Independent nsd pass: latch the printable ipp:// path (the PrinterId
    // localId is the uuid-form identity uri upstream bips uses, not an
    // address), through the ported NsdManager directly.
    cdroid::net::nsd::NsdManager::DiscoveryListener nsdListener;
    nsdListener.onServiceFound = [](const cdroid::net::nsd::NsdServiceInfo& service) {
        // Browse yields the instance name only; host/TXT arrive on resolve
        // (the engine serializes resolves, like NsdResolveQueue upstream).
        cdroid::net::nsd::NsdManager::ResolveListener resolver;
        resolver.onServiceResolved =
                [](const cdroid::net::nsd::NsdServiceInfo& resolved) {
            const std::string rp = resolved.getAttribute("rp");
            if (sDefaultPrinterPath.empty() && !rp.empty()
                    && !resolved.getHost().empty()) {
                sDefaultPrinterPath = "ipp://" + resolved.getHost() + ":"
                        + std::to_string(resolved.getPort()) + "/" + rp;
                LOGD("printerdemo: nsd path latched: %s",
                     sDefaultPrinterPath.c_str());
            }
        };
        static std::vector<cdroid::net::nsd::NsdManager::ResolveListener> sResolvers;
        sResolvers.push_back(std::move(resolver));  // keep alive, engine keys them
        cdroid::net::nsd::NsdManager::getInstance().resolveService(
                service, sResolvers.back());
    };
    static cdroid::net::nsd::NsdManager::DiscoveryListener sNsdListener;
    sNsdListener = std::move(nsdListener);  // stamped by discoverServices
    cdroid::net::nsd::NsdManager::getInstance().discoverServices("_ipp._tcp",
            cdroid::net::nsd::NsdManager::PROTOCOL_DNS_SD, sNsdListener);

    // One quiet discovery pass to latch the first printer as the default.
    PrintManager& pm = PrintManager::getInstance();
    sSession = pm.createPrinterDiscoverySession();
    sSession->setOnPrintersUpdatedListener(
            [](const std::vector<PrinterInfo>& printers) {
                // Live list refresh for the picker (owned id copies included:
                // print() takes the pointer at submit time).
                for (cdroid::print::PrinterId* id : sPrinterIds) delete id;
                sPrinterIds.clear();
                sPrinters.clear();
                for (const PrinterInfo& info : printers) {
                    PrinterPortal::PrintTarget target;
                    target.localId = info.getId().getLocalId();
                    target.name = info.getName();
                    target.description = info.getDescription();
                    // Manual/saved placeholders carry no name until the
                    // printer answers (upstream fills it from the caps
                    // probe); show the host instead of a blank row.
                    if (target.name.empty()) target.name = target.description;
                    if (target.name.empty()) target.name = cdroid::App::getInstance().getString(printerdemo::R::string::portal_unnamed);
                    sPrinterIds.push_back(new cdroid::print::PrinterId(info.getId()));
                    sPrinters.push_back(target);
                }
                if (sDefaultPrinterId == nullptr && !printers.empty()) {
                    const PrinterInfo& first = printers.front();
                    sDefaultPrinterId = new cdroid::print::PrinterId(first.getId());
                    // bips derives the PrinterId localId from the printer URI
                    // (DiscoveredPrinter::getId -> generatePrinterId(getUri())).
                    sDefaultPrinterUri = first.getId().getLocalId();
                    sDefaultPrinterName = first.getName();
                    LOGD("printerdemo: default printer latched: %s",
                         sDefaultPrinterUri.c_str());
                } else if (sDefaultPrinterId != nullptr) {
                    // Keep the default's display name in step with the merge.
                    for (const PrinterPortal::PrintTarget& target : sPrinters) {
                        if (target.localId == sDefaultPrinterUri) {
                            sDefaultPrinterName = target.name;
                            break;
                        }
                    }
                }
                // App listeners (copy: a listener body may unregister itself).
                firePrintersChanged();
                // Each merge re-arms the settle timer (see armSearchSettle).
                armSearchSettle();
            });
    sSession->start();
    armSearchSettle();   // a fully silent pass (no saved printers) settles too
    // The session keeps running quietly (framework merges later passes);
    // leaving it alive mirrors the system print UI's persistent session.
}

bool PrinterPortal::printStatusReport(cdroid::Context& context, PrinterViewModel& vm) {
    if (sDefaultPrinterId == nullptr) return false;
    PrintDocumentAdapter* adapter = new StatusReportAdapter(context, vm);
    // Adapters are app-owned and must outlive the pipeline; the static sink
    // below is never freed (process-lifetime debug app, mirrors printtest).
    static std::vector<PrintDocumentAdapter*> sInFlight;
    sInFlight.push_back(adapter);
    PrintAttributes attributes = PrintAttributes::Builder()
            .setMediaSize(PrintAttributes::MediaSize::ISO_A4())
            .setColorMode(PrintAttributes::COLOR_MODE_MONOCHROME)
            .build();
    PrintManager::getInstance().print("device-status-report", adapter, &attributes,
            sDefaultPrinterId);
    return true;
}

bool PrinterPortal::printFile(cdroid::Context& context, const std::string& path) {
    if (sDefaultPrinterId == nullptr) return false;
    // PDF passes through byte-exact; images/text are rendered to A4 PDF pages
    // first (see the adapters above) — the wire format stays application/pdf.
    PrintDocumentAdapter* adapter = nullptr;
    const DocKind kind = kindOf(path);
    switch (kind) {
        case DOC_IMAGE: adapter = new ImagePrintAdapter(context, path); break;
        case DOC_TEXT:  adapter = new TextPrintAdapter(context, path);  break;
        case DOC_PDF:   adapter = new FilePrintAdapter(path);           break;
    }
    // Same process-lifetime sink as printStatusReport (see comment there).
    static std::vector<PrintDocumentAdapter*> sInFlight;
    sInFlight.push_back(adapter);
    PrintAttributes attributes = a4ColorAttributes();
    PrintManager::getInstance().print(baseNameOf(path), adapter, &attributes,
            sDefaultPrinterId);
    return true;
}

PrinterPortal::DocKind PrinterPortal::classify(const std::string& path) {
    const size_t slash = path.rfind('/');
    const size_t dot = path.rfind('.');
    if (dot == std::string::npos || (slash != std::string::npos && dot < slash)) {
        return DOC_PDF;   // no extension: treat as PDF (the list filtered)
    }
    const std::string ext = path.substr(dot + 1);
    auto oneOf = [&ext](std::initializer_list<const char*> set) {
        for (const char* candidate : set) {
            if (strcasecmp(ext.c_str(), candidate) == 0) return true;
        }
        return false;
    };
    if (oneOf({"png", "jpg", "jpeg", "bmp", "webp", "gif"})) return DOC_IMAGE;
    if (oneOf({"txt", "log", "md", "c", "h", "hpp", "cc", "cpp", "hxx",
               "java", "py", "xml", "json", "ini", "conf", "sh", "cmake", "mk"})) {
        return DOC_TEXT;
    }
    return DOC_PDF;       // pdf and everything else
}

std::vector<PrinterPortal::PrintTarget> PrinterPortal::getPrinters() {
    return sPrinters;
}

int64_t PrinterPortal::addPrintersChangedListener(std::function<void()> listener) {
    const int64_t ticket = sNextListenerTicket++;
    sChangeListeners.emplace_back(ticket, std::move(listener));
    return ticket;
}

void PrinterPortal::removePrintersChangedListener(int64_t ticket) {
    for (size_t i = 0; i < sChangeListeners.size(); ++i) {
        if (sChangeListeners[i].first == ticket) {
            sChangeListeners.erase(sChangeListeners.begin() + i);
            break;
        }
    }
}

void PrinterPortal::rescan() {
    if (sSession == nullptr) return;
    // stop + start on the persistent session: the service-side session
    // survives, the mDNS browse restarts and the saved/manual lists replay
    // (the stop's all-printers-lost flushes the merged list first, so the
    // change listeners see the sweep as list churn). An empty list may not
    // produce any event at all — re-arm the settle pass here regardless.
    sSession->stopPrinterDiscovery();
    sSession->startPrinterDiscovery(std::vector<cdroid::print::PrinterId>());
    armSearchSettle();
}

bool PrinterPortal::addManualPrinter(const std::string& uri) {
    if (sService == nullptr) return false;
    // bips is PDF-direct IPP; only ipp:// uris are meaningful entries. The
    // app page completes a bare host before calling in.
    if (uri.compare(0, 6, "ipp://") != 0) return false;
    // ManualDiscovery::add persists the entry and, with discovery started,
    // announces it into the live list (the session merge fires the change
    // listeners above on the main thread).
    sService->getManualDiscovery()->add(uri);
    return true;
}

bool PrinterPortal::setDefaultPrinter(const std::string& localId) {
    for (size_t i = 0; i < sPrinters.size() && i < sPrinterIds.size(); ++i) {
        if (sPrinters[i].localId != localId) continue;
        delete sDefaultPrinterId;
        sDefaultPrinterId = new cdroid::print::PrinterId(*sPrinterIds[i]);
        sDefaultPrinterUri = localId;
        sDefaultPrinterName = sPrinters[i].name;
        LOGD("printerdemo: default printer set: %s", localId.c_str());
        // Same bus as the discovery merge: pages with a live view (options
        // dropdown ✓ marks, printers list, home spinner) re-read in step.
        firePrintersChanged();
        return true;
    }
    return false;
}

std::string PrinterPortal::getDefaultPrinter() {
    return sDefaultPrinterUri;
}

std::string PrinterPortal::getDefaultPrinterName() {
    return sDefaultPrinterName;
}

bool PrinterPortal::isSearchSettled() {
    return sSearchSettled;
}

bool PrinterPortal::printFile(cdroid::Context& context, const std::string& path,
        const PrintParams& params) {
    // Resolve the target printer: explicit localId from the picker, else the
    // latched default. Falls back to the plain pipeline when neither exists.
    cdroid::print::PrinterId* target = nullptr;
    if (!params.printerLocalId.empty()) {
        for (size_t i = 0; i < sPrinters.size() && i < sPrinterIds.size(); ++i) {
            if (sPrinters[i].localId == params.printerLocalId) {
                target = sPrinterIds[i];
                break;
            }
        }
    }
    if (target == nullptr) target = sDefaultPrinterId;
    if (target == nullptr) return false;

    PrintDocumentAdapter* adapter = nullptr;
    switch (kindOf(path)) {
        case DOC_IMAGE: adapter = new ImagePrintAdapter(context, path); break;
        case DOC_TEXT:  adapter = new TextPrintAdapter(context, path);  break;
        case DOC_PDF:   adapter = new FilePrintAdapter(path);           break;
    }
    static std::vector<PrintDocumentAdapter*> sInFlight;
    sInFlight.push_back(adapter);
    PrintAttributes attributes = PrintAttributes::Builder()
            .setMediaSize(mediaOf(params.mediaIndex))
            .setMinMargins(PrintAttributes::Margins::NO_MARGINS)
            .setColorMode(params.color ? PrintAttributes::COLOR_MODE_COLOR
                                       : PrintAttributes::COLOR_MODE_MONOCHROME)
            .build();
    const int32_t copies = params.copies > 0 ? (params.copies > 99 ? 99 : params.copies) : 1;
    PrintManager::getInstance().print(baseNameOf(path), adapter, &attributes,
            target, copies);
    return true;
}

void PrinterPortal::refreshTelemetry(PrinterViewModel& vm,
        std::function<void(bool)> done) {
    if (sDefaultPrinterPath.empty()) {
        if (done) done(false);
        return;
    }
    /* MAIN-thread resolution before the spawn: the worker must not touch
     * App::getString (resource reads) or the ViewModel — the app can quit
     * mid-refresh and the worker would walk a dying App. Everything the
     * posts need is captured by value here. */
    const std::string statusIdle = cdroid::App::getInstance()
            .getString(printerdemo::R::string::state_idle);
    const std::string statusProcessing = cdroid::App::getInstance()
            .getString(printerdemo::R::string::state_processing);
    const std::string statusStopped = cdroid::App::getInstance()
            .getString(printerdemo::R::string::state_stopped);
    const std::string fallbackStatus = vm.getStatusText();
    const std::string fallbackTray = vm.getPaperTrayName();
    const auto fallbackPaper = vm.getPaper();
    const std::string uri = sDefaultPrinterPath;

    // Joinable worker (registered for the exit join; detach() leaves a
    // reader alive across ~App — the exit-crash family's shape).
    sTelemetryWorker = std::thread([uri, done, statusIdle, statusProcessing,
            statusStopped, fallbackStatus, fallbackTray, fallbackPaper, &vm]() {
        const std::string scheme = "ipp://";
        std::string rest = uri.compare(0, scheme.size(), scheme) == 0
                ? uri.substr(scheme.size()) : uri;
        size_t slash = rest.find('/');
        std::string hostport = slash == std::string::npos ? rest : rest.substr(0, slash);
        std::string path = slash == std::string::npos ? "/ipp/print" : rest.substr(slash);
        std::string host = hostport;
        int port = 631;
        const size_t colon = hostport.rfind(':');
        if (colon != std::string::npos) {
            host = hostport.substr(0, colon);
            port = atoi(hostport.c_str() + colon + 1);
        }
        cdroid::net::ipp::LocalPrinterCapabilities* caps =
                cdroid::net::ipp::getCapabilities(host, port, path);
        const bool ok = caps != nullptr;
        if (caps != nullptr) {
            std::string status = caps->printerState >= 3 && caps->printerState <= 5
                    ? (caps->printerState == 3 ? statusIdle
                    : caps->printerState == 4 ? statusProcessing : statusStopped)
                    : fallbackStatus;
            std::vector<std::pair<std::string, int>> inks;
            for (size_t i = 0; i < caps->markerNames.size()
                    && i < caps->markerLevels.size(); ++i) {
                inks.emplace_back(caps->markerNames[i], caps->markerLevels[i]);
            }
            std::string paperName = caps->mediaDefault.empty()
                    ? fallbackTray
                    : cdroid::App::getInstance().getString(printerdemo::R::string::portal_tray, {caps->mediaDefault});
            static cdroid::Handler* const main =
                    new cdroid::Handler(cdroid::Looper::getMainLooper());
            int jobs = -1, pages = 0;
            std::thread stats([&] {
                cdroid::net::ipp::getCompletedJobStats(host, port, path, jobs, pages);
            });
            const std::string endpoint = host + ":" + std::to_string(port);
            main->post([&vm, status, inks, paperName, endpoint, main, fallbackPaper] {
                vm.applyTelemetry(status, inks, paperName,
                        fallbackPaper.remaining, fallbackPaper.capacity, endpoint);
            });
            stats.join();
            if (jobs >= 0) {
                main->post([&vm, jobs, pages] { vm.applyJobCounters(jobs, pages); });
            }
            delete caps;
        }
        if (done) {
            static cdroid::Handler* const main =
                    new cdroid::Handler(cdroid::Looper::getMainLooper());
            main->post([done, ok] { done(ok); });
        }
    });
}

/* Exit quiesce: the join must happen while the main looper still drains
 * (posts reference vm/done). OnTestProgramEnd-era teardowns and the app's
 * quit path both run on the main thread after the UI stops. */
void PrinterPortal::joinTelemetryWorker() {
    if (sTelemetryWorker.joinable()) {
        sTelemetryWorker.join();
    }
}

} // namespace printerdemo
#endif // CDROID_PRINT_ENABLED
