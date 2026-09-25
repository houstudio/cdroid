/*********************************************************************************
 * Real PrinterPortal implementation (gated build only). Everything here runs
 * on the main thread except the telemetry fetch, which posts back through
 * the same dispatcher seam the wifi page uses.
 *********************************************************************************/
#include "printerportal.h"

#ifdef CDROID_PRINT_ENABLED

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
#include <net/nsd/nsdmanager.h>
#include <net/ipp/ipphelper.h>
#include <net/ipp/localprintercapabilities.h>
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

cdroid::bips::BuiltInPrintService* sService = nullptr;
std::string sDefaultPrinterUri;   // uuid-form identity uri of the first seen
std::string sDefaultPrinterPath;  // ipp://host:port/rp from the nsd TXT
cdroid::print::PrinterId* sDefaultPrinterId = nullptr;  // owned copy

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
    add("CDROID printerdemo · 设备状态报告", 26, 0xFF102030);
    add("", 10, 0xFF000000);
    add("状态: " + mVm.getStatus(), 18, 0xFF303030);
    std::string inks = "墨量: ";
    for (const auto& ink : mVm.getInks()) {
        inks += ink.label + " " + std::to_string(ink.percent()) + "%   ";
    }
    add(inks, 18, 0xFF303030);
    const auto& paper = mVm.getPaper();
    add("纸张: " + paper.name + " 剩余 " + std::to_string(paper.remaining) + "/"
            + std::to_string(paper.capacity), 18, 0xFF303030);
    add("总打印: " + std::to_string(mVm.getTotalPrints())
            + " · 复印: " + std::to_string(mVm.getTotalCopies())
            + " · 扫描: " + std::to_string(mVm.getTotalScans()), 18, 0xFF303030);
    add("网络: " + mVm.getNetwork(), 18, 0xFF303030);
    add("", 10, 0xFF000000);
    add("— 通过 CDROID android.print 移植栈打印 (mDNS→IPP Print-Job, PDF 直印) —",
        13, 0xFF808080);
    return root;
}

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
    cdroid::print::PrinterDiscoverySession* session = pm.createPrinterDiscoverySession();
    session->setOnPrintersUpdatedListener(
            [](const std::vector<PrinterInfo>& printers) {
                if (sDefaultPrinterId != nullptr || printers.empty()) return;
                const PrinterInfo& first = printers.front();
                sDefaultPrinterId = new cdroid::print::PrinterId(first.getId());
                // bips derives the PrinterId localId from the printer URI
                // (DiscoveredPrinter::getId -> generatePrinterId(getUri())).
                sDefaultPrinterUri = first.getId().getLocalId();
                LOGD("printerdemo: default printer latched: %s",
                     sDefaultPrinterUri.c_str());
            });
    session->start();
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

void PrinterPortal::refreshTelemetry(PrinterViewModel& vm,
        std::function<void(bool)> done) {
    if (sDefaultPrinterPath.empty()) {
        if (done) done(false);
        return;
    }
    std::thread([uri = sDefaultPrinterPath, &vm, done]() {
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
            // caps -> plain values (viewmodel stays print-stack-free)
            static const char* kStates[] = {"", "就绪 (idle)", "处理中 (processing)", "停止 (stopped)"};
            std::string status = caps->printerState >= 3 && caps->printerState <= 5
                    ? kStates[caps->printerState - 2] : vm.getStatus();
            std::vector<std::pair<std::string, int>> inks;
            for (size_t i = 0; i < caps->markerNames.size()
                    && i < caps->markerLevels.size(); ++i) {
                inks.emplace_back(caps->markerNames[i], caps->markerLevels[i]);
            }
            std::string paperName = caps->mediaDefault.empty()
                    ? vm.getPaper().name
                    : "纸盒 1 · " + caps->mediaDefault;
            vm.applyTelemetry(status, inks, paperName, vm.getPaper().remaining,
                    vm.getPaper().capacity, host + ":" + std::to_string(port));
            delete caps;
        }
        if (done) {
            cdroid::Handler* const main =
                    new cdroid::Handler(cdroid::Looper::getMainLooper());
            main->post([done, ok] { done(ok); });
        }
    }).detach();
}

} // namespace printerdemo
#endif // CDROID_PRINT_ENABLED
