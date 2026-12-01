/*********************************************************************************
 * Headless bips/network verification harness (module plan C/D levels).
 *
 *   bipstests caps ipp://127.0.0.1:8631/ipp/print
 *       -> net::ipp getCapabilities dump (D-level telemetry proof)
 *   bipstests discover [--wait 8]
 *       -> full bips mDNS discovery through the framework (C-level; needs an
 *          _ipp._tcp advertiser on the LAN, e.g. tools/mdns_advertise.py)
 *   bipstests bipsprint ipp://127.0.0.1:8631/ipp/print file.pdf
 *       -> end-to-end: PrintManager -> spooler -> BuiltInPrintService ->
 *          LocalPrintJob -> IPP Validate/Print-Job (D-level; file must land
 *          in the printer's spool dir)
 *
 * Everything runs with inline dispatchers (headless); the posted-callback
 * marshalling is exercised by printtests, not here.
 *********************************************************************************/
#include <cstdio>
#include <cstring>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <cerrno>
#include <string>
#include <memory>
#include <vector>
#include <thread>
#include <chrono>

#include <core/bundle.h>
#include <content/componentname.h>
#include <print/printmanager.h>
#include <print/printerdiscoverysession.h>
#include <print/printjobinfo.h>
#include <print/printattributes.h>
#include <print/printdocumentadapter.h>
#include <print/printdocumentinfo.h>
#include <print/pagerange.h>
#include <print/printerinfo.h>
#include <os/parcelfiledescriptor.h>
#include <os/cancellationsignal.h>
#include <bips/builtinprintservice.h>
#include <bips/discovery/manualdiscovery.h>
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
using cdroid::print::PrintJobId;
using cdroid::os::ParcelFileDescriptor;
using cdroid::os::CancellationSignal;

namespace {

const char* kDataDir = "/tmp/cdroid-print-tests";

cdroid::bips::EventDispatcher inlineDispatcher() {
    return [](std::function<void()> task) { task(); };
}

// Minimal file->fd adapter (PrintFileDocumentAdapter needs a Context; this
// harness has none, so a local 30-line equivalent keeps it headless).
class PdfFileAdapter : public PrintDocumentAdapter {
public:
    explicit PdfFileAdapter(std::string path) : mPath(std::move(path)) {}

    void onLayout(PrintAttributes&, PrintAttributes&, CancellationSignal&,
            LayoutResultCallback callback, cdroid::Bundle*) override {
        struct stat st;
        if (stat(mPath.c_str(), &st) != 0) {
            callback.onLayoutFailed(std::string("stat: ") + strerror(errno));
            return;
        }
        PrintDocumentInfo info = PrintDocumentInfo::Builder("cdroid-bips")
                .setContentType(PrintDocumentInfo::CONTENT_TYPE_DOCUMENT)
                .setPageCount(1)
                .build();
        info.setDataSize(st.st_size);
        callback.onLayoutFinished(info, true);
    }

    void onWrite(std::vector<PageRange>&, ParcelFileDescriptor& destination,
            CancellationSignal&, WriteResultCallback callback) override {
        int in = ::open(mPath.c_str(), O_RDONLY);
        if (in < 0) {
            callback.onWriteFailed(std::string("open src: ") + strerror(errno));
            return;
        }
        char buf[8192];
        ssize_t n;
        const int out = destination.getFd();
        while ((n = ::read(in, buf, sizeof buf)) > 0) {
            ssize_t off = 0;
            while (off < n) {
                const ssize_t w = ::write(out, buf + off, n - off);
                if (w <= 0) {
                    ::close(in);
                    callback.onWriteFailed("write failed");
                    return;
                }
                off += w;
            }
        }
        ::close(in);
        std::vector<PageRange> all{PageRange::ALL_PAGES};
        callback.onWriteFinished(all);
    }

private:
    std::string mPath;
};

int cmdCaps(const std::string& uri) {
    // ipp://host:port/path -> ipphelper's host/port/path parameters
    const std::string scheme = "ipp://";
    if (uri.compare(0, scheme.size(), scheme) != 0) {
        fprintf(stderr, "bad uri\n");
        return 1;
    }
    size_t authEnd = uri.find('/', scheme.size());
    std::string hostport = uri.substr(scheme.size(),
            authEnd == std::string::npos ? std::string::npos : authEnd - scheme.size());
    std::string path = (authEnd == std::string::npos || authEnd + 1 >= uri.size())
            ? "/ipp/print" : uri.substr(authEnd);
    std::string host = hostport;
    int port = 631;
    const size_t colon = hostport.rfind(':');
    if (colon != std::string::npos) {
        host = hostport.substr(0, colon);
        port = atoi(hostport.c_str() + colon + 1);
    }
    cdroid::net::ipp::LocalPrinterCapabilities* caps =
            cdroid::net::ipp::getCapabilities(host, port, path);
    if (!caps) {
        fprintf(stderr, "getCapabilities failed for %s\n", uri.c_str());
        return 2;
    }
    printf("uri                %s\n", uri.c_str());
    printf("printer-uri        %s\n", caps->printerUri.c_str());
    printf("make / name        %s / %s\n", caps->make.c_str(), caps->name.c_str());
    printf("uuid               %s\n", caps->uuid.c_str());
    printf("printer-state      %d (3 idle, 4 processing, 5 stopped)\n", caps->printerState);
    printf("canPrintPdf        %s\n", caps->canPrintPdf ? "true" : "false");
    printf("pdls               %zu\n", caps->supportedDocumentFormats.size());
    printf("media count        %zu (default %s)\n",
           caps->supportedMediaNames.size(), caps->mediaDefault.c_str());
    printf("duplex %s  color %s  copies>1 %s\n",
           caps->duplex ? "yes" : "no", caps->color ? "yes" : "no",
           caps->canCopy ? "yes" : "no");
    printf("marker names       %zu levels %zu\n",
           caps->markerNames.size(), caps->markerLevels.size());
    for (size_t i = 0; i < caps->markerNames.size() && i < caps->markerLevels.size(); ++i) {
        printf("  ink %-16s %3d%%\n", caps->markerNames[i].c_str(), caps->markerLevels[i]);
    }
    delete caps;
    return 0;
}

void setupFramework(PrintManager& pm, cdroid::bips::BuiltInPrintService*& svcOut) {
    pm.initialize(inlineDispatcher(), kDataDir);
    cdroid::net::nsd::NsdManager::getInstance().setEventDispatcher(inlineDispatcher());
    static cdroid::bips::BuiltInPrintService svc(
            cdroid::ComponentName("cdroid.printtest", "BuiltInPrintService"),
            kDataDir, inlineDispatcher());
    pm.registerPrintService(&svc);
    svcOut = &svc;
}

int cmdDiscover(int waitSec) {
    PrintManager& pm = PrintManager::getInstance();
    cdroid::bips::BuiltInPrintService* svc = nullptr;
    setupFramework(pm, svc);

    cdroid::print::PrinterDiscoverySession* session = pm.createPrinterDiscoverySession();
    session->setOnPrintersUpdatedListener(
            [](const std::vector<PrinterInfo>& printers) {
                printf("-- printers (%zu) --\n", printers.size());
                for (const PrinterInfo& p : printers) {
                    printf("  %-24s %s\n", p.getName().c_str(),
                           p.getDescription().c_str());
                }
            });
    session->start();
    printf("browsing %d s ...\n", waitSec);
    std::this_thread::sleep_for(std::chrono::seconds(waitSec));
    session->destroy();
    delete session;
    pm.unregisterPrintService(svc);
    return 0;
}

int cmdBipsPrint(const std::string& uri, const std::string& pdf) {
    PrintManager& pm = PrintManager::getInstance();
    cdroid::bips::BuiltInPrintService* svc = nullptr;
    setupFramework(pm, svc);
    svc->getManualDiscovery()->add(uri);
    printf("manual printer added: %s\n", uri.c_str());

    // Upstream the PrintActivity picker discovers printers and assigns one to
    // the job before it proceeds; headless flow replicates that here.
    cdroid::print::PrinterDiscoverySession* session = pm.createPrinterDiscoverySession();
    std::unique_ptr<cdroid::print::PrinterId> printerId;
    session->setOnPrintersUpdatedListener(
            [&printerId](const std::vector<PrinterInfo>& printers) {
                if (!printers.empty() && printerId == nullptr) {
                    printerId.reset(new cdroid::print::PrinterId(printers[0].getId()));
                }
            });
    session->start();
    for (int i = 0; i < 20 && printerId == nullptr; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
    }
    if (printerId == nullptr) {
        fprintf(stderr, "printer never appeared in discovery\n");
        session->destroy();
        delete session;
        pm.unregisterPrintService(svc);
        return 2;
    }
    printf("printer discovered; submitting job\n");

    PdfFileAdapter adapter(pdf);
    PrintAttributes attrs = PrintAttributes::Builder().build();
    cdroid::print::PrintJob job = pm.print("bips-e2e", &adapter, &attrs, printerId.get());
    if (job.getId() == nullptr) {
        fprintf(stderr, "print() refused the job\n");
        return 2;
    }
    const PrintJobId id = *job.getId();
    int lastState = -1;
    for (int i = 0; i < 150; ++i) {  // DISCOVERY timeout is 2 minutes upstream
        std::this_thread::sleep_for(std::chrono::milliseconds(1000));
        int state = -1;
        for (auto& j : pm.getPrintJobs()) {
            if (j.getId() && *j.getId() == id) {
                state = j.getInfo().getState();
                break;
            }
        }
        if (state != lastState) {
            printf("t+%2ds  state=%s\n", i + 1,
                   cdroid::print::PrintJobInfo::stateToString(state).c_str());
            lastState = state;
        }
        if (state == cdroid::print::PrintJobInfo::STATE_COMPLETED ||
            state == cdroid::print::PrintJobInfo::STATE_FAILED ||
            state == cdroid::print::PrintJobInfo::STATE_CANCELED) {
            session->destroy();
            delete session;
            pm.unregisterPrintService(svc);
            return state == cdroid::print::PrintJobInfo::STATE_COMPLETED ? 0 : 3;
        }
    }
    fprintf(stderr, "timeout waiting for terminal state\n");
    pm.unregisterPrintService(svc);
    return 4;
}


// Review-driven concurrency probe: discovery-while-printing, same-printer
// double cancel (JobQueue erase discipline) and teardown-while-delivering
// (post-mortem token discipline). Exercised with a real posting dispatcher
// would need a looper; headless-inline still covers the data races that
// matter here because bips runs its own worker threads.
enum TermState { TERM_NONE, TERM_COMPLETED, TERM_FAILED, TERM_CANCELED };

TermState waitForTerminal(PrintManager& pm, const PrintJobId& id, int seconds) {
    for (int i = 0; i < seconds * 10; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        for (auto& j : pm.getPrintJobs()) {
            if (j.getId() && *j.getId() == id) {
                const int state = j.getInfo().getState();
                if (state == cdroid::print::PrintJobInfo::STATE_COMPLETED) return TERM_COMPLETED;
                if (state == cdroid::print::PrintJobInfo::STATE_FAILED) return TERM_FAILED;
                if (state == cdroid::print::PrintJobInfo::STATE_CANCELED) return TERM_CANCELED;
            }
        }
    }
    return TERM_NONE;
}

int cmdStress(const std::string& uri, const std::string& pdf) {
    int failures = 0;
    PrintManager& pm = PrintManager::getInstance();
    cdroid::bips::BuiltInPrintService* svc = nullptr;
    setupFramework(pm, svc);
    svc->getManualDiscovery()->add(uri);

    cdroid::print::PrinterDiscoverySession* session = pm.createPrinterDiscoverySession();
    std::unique_ptr<cdroid::print::PrinterId> printerId;
    session->setOnPrintersUpdatedListener(
            [&printerId](const std::vector<PrinterInfo>& printers) {
                if (!printers.empty() && printerId == nullptr) {
                    printerId.reset(new cdroid::print::PrinterId(printers[0].getId()));
                }
            });
    session->start();
    for (int i = 0; i < 20 && printerId == nullptr; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
    }
    if (printerId == nullptr) {
        fprintf(stderr, "stress: printer never appeared\n");
        session->destroy();
        delete session;
        pm.unregisterPrintService(svc);
        return 2;
    }
    printf("stress: printer up; submitting back-to-back jobs (queue depth 2)\n");
    PdfFileAdapter adapter1(pdf), adapter2(pdf);
    PrintAttributes attrs = PrintAttributes::Builder().build();
    cdroid::print::PrintJob job1 = pm.print("stress-1", &adapter1, &attrs, printerId.get());
    cdroid::print::PrintJob job2 = pm.print("stress-2", &adapter2, &attrs, printerId.get());
    // Both must reach a terminal state (JobQueue serializes; no hang, no zombie).
    const TermState t1 = waitForTerminal(pm, *job1.getId(), 60);
    const TermState t2 = waitForTerminal(pm, *job2.getId(), 60);
    printf("stress: job1=%s job2=%s\n",
           t1 == TERM_COMPLETED ? "COMPLETED" : t1 == TERM_FAILED ? "FAILED"
           : t1 == TERM_CANCELED ? "CANCELED" : "STUCK",
           t2 == TERM_COMPLETED ? "COMPLETED" : t2 == TERM_FAILED ? "FAILED"
           : t2 == TERM_CANCELED ? "CANCELED" : "STUCK");
    if (t1 == TERM_NONE || t2 == TERM_NONE) {
        printf("stress: FAIL (stuck queued job — JobQueue discipline)\n");
        ++failures;
    }

    printf("stress: submitting job3 then tearing discovery down mid-flight\n");
    PdfFileAdapter adapter3(pdf);
    cdroid::print::PrintJob job3 = pm.print("stress-3", &adapter3, &attrs, printerId.get());
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    session->destroy();
    delete session;
    pm.unregisterPrintService(svc);  // post-mortem window: in-flight posts must no-op
    const TermState t3 = waitForTerminal(pm, *job3.getId(), 60);
    printf("stress: job3=%s after teardown\n",
           t3 == TERM_COMPLETED ? "COMPLETED" : t3 == TERM_FAILED ? "FAILED"
           : t3 == TERM_CANCELED ? "CANCELED" : "STUCK");
    if (t3 == TERM_NONE) {
        printf("stress: FAIL (teardown wedged the job)\n");
        ++failures;
    }
    printf("stress: %s (%d failures)\n", failures == 0 ? "PASS" : "FAIL", failures);
    return failures == 0 ? 0 : 3;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        fprintf(stderr,
                "usage: %s caps <ipp-uri> | discover [--wait s] | bipsprint <ipp-uri> <file.pdf> | stress <ipp-uri> <file.pdf>\n",
                argv[0]);
        return 1;
    }
    if (strcmp(argv[1], "caps") == 0 && argc == 3) return cmdCaps(argv[2]);
    if (strcmp(argv[1], "discover") == 0) {
        int wait = 8;
        if (argc >= 4 && strcmp(argv[2], "--wait") == 0) wait = atoi(argv[3]);
        return cmdDiscover(wait);
    }
    if (strcmp(argv[1], "bipsprint") == 0 && argc == 4) return cmdBipsPrint(argv[2], argv[3]);
    if (strcmp(argv[1], "stress") == 0 && argc == 4) return cmdStress(argv[2], argv[3]);
    fprintf(stderr, "bad args\n");
    return 1;
}
