#include <print/printmanager.h>

#include <porting/cdlog.h>
#include <core/looper.h>
#include <print/printerdiscoverysession.h>
#include <print/printspooler.h>
#include <printservice/printservice.h>

#include <sys/syscall.h>
#include <unistd.h>

namespace cdroid {
namespace print {

namespace {

/* Default spool location when initialize() was never called (no Context is
 * available this early; initialize() is the integration seam). */
const char* const kDefaultSpoolDir = "/tmp/cdroid-print";

} // namespace

PrintManager::PrintManager() {
}

PrintManager::~PrintManager() {
    // Drop the spooler first (outside mMutex): its worker posts through this
    // manager's dispatcher and must be joined before the listener tables go
    // away. The spooler calls back into notifyPrintJobStateChanged(), so
    // mMutex must never be held across spooler calls anywhere (lock order:
    // PrintManager::mMutex is always a leaf).
    std::unique_ptr<PrintSpooler> spooler;
    {
        std::lock_guard<std::mutex> lock(mMutex);
        spooler = std::move(mSpooler);
    }
}

PrintManager& PrintManager::getInstance() {
    static PrintManager sInstance;
    return sInstance;
}

void PrintManager::initialize(const EventDispatcher& dispatcher, const std::string& spoolDir) {
    std::lock_guard<std::mutex> lock(mMutex);
    mDispatcher = dispatcher;
    if (!spoolDir.empty()) mSpoolDir = spoolDir;
}

bool PrintManager::isOnMainThread() {
    // Android throws unless called from ActivityThread; the observable rule
    // is "the thread that owns the UI/main looper".
    Looper* mainLooper = Looper::getMainLooper();
    if (mainLooper != nullptr) {
        return Looper::myLooper() == mainLooper;
    }
    // Headless (no looper prepared): the process entry thread stands in for
    // the main thread, matching how the test harness drives the spooler.
    return static_cast<long>(::syscall(SYS_gettid)) == static_cast<long>(::getpid());
}

PrintSpooler* PrintManager::getSpooler() {
    std::string dir;
    {
        std::lock_guard<std::mutex> lock(mMutex);
        if (mSpooler) return mSpooler.get();
        dir = mSpoolDir.empty() ? std::string(kDefaultSpoolDir) : mSpoolDir;
        if (mSpoolDir.empty()) {
            LOGW("PrintManager: initialize() not called, using default spool dir %s",
                    dir.c_str());
        }
        mSpooler.reset(new PrintSpooler(*this, dir));
        return mSpooler.get();
    }
}

void PrintManager::postToDispatcher(std::function<void()> task) {
    EventDispatcher dispatcher;
    {
        std::lock_guard<std::mutex> lock(mMutex);
        dispatcher = mDispatcher;
    }
    if (dispatcher) {
        dispatcher(std::move(task));
    } else {
        task();
    }
}

PrintJob PrintManager::print(const std::string& printJobName,
        PrintDocumentAdapter* documentAdapter, PrintAttributes* attributes) {
    return print(printJobName, documentAdapter, attributes, nullptr);
}

PrintJob PrintManager::print(const std::string& printJobName,
        PrintDocumentAdapter* documentAdapter, PrintAttributes* attributes,
        const PrinterId* printerId) {
    return print(printJobName, documentAdapter, attributes, printerId, 0);
}

PrintJob PrintManager::print(const std::string& printJobName,
        PrintDocumentAdapter* documentAdapter, PrintAttributes* attributes,
        const PrinterId* printerId, int32_t copies) {
    // Upstream throws IllegalStateException/IllegalArgumentException here;
    // this port's error style is LOGE + refusal.
    if (!isOnMainThread()) {
        LOGE("PrintManager: can print only from the main thread");
        return PrintJob(PrintJobInfo(), *this);
    }
    if (printJobName.empty()) {
        LOGE("PrintManager: printJobName cannot be empty");
        return PrintJob(PrintJobInfo(), *this);
    }
    if (documentAdapter == nullptr) {
        LOGE("PrintManager: documentAdapter cannot be null");
        return PrintJob(PrintJobInfo(), *this);
    }

    // PrintManagerService.print(): the default attributes are a hint; with
    // no print dialog the caller's attributes are final. The spooler assigns
    // the PrintJobId (upstream: the spooler's createPrintJob does).
    PrintAttributes finalAttributes = (attributes != nullptr) ? *attributes : PrintAttributes();
    // The dialog-less seam must not carry an unset color mode into a job:
    // upstream the print UI resolves COLOR_MODE_* from the printer's
    // capabilities before any service sees the job, and bips' own
    // dialog-less print activities request COLOR_MODE_COLOR outright. A 0
    // reaching StartJobTask::getColorSpace() would silently downgrade the
    // document to monochrome.
    if (finalAttributes.getColorMode() == 0) {
        finalAttributes.setColorMode(PrintAttributes::COLOR_MODE_COLOR);
    }
    PrintJobInfo::Builder builder(nullptr);
    builder.setName(printJobName);
    builder.setState(PrintJobInfo::STATE_CREATED);
    builder.setAttributes(finalAttributes);
    if (printerId != nullptr) {
        builder.setPrinterId(*printerId);
    }
    if (copies > 0) {
        builder.setCopies(copies);
    }
    PrintJobInfo printJob = builder.build();

    PrintSpooler* spooler = getSpooler();
    PrintJobInfo stored = spooler->createPrintJob(printJob, documentAdapter);
    return PrintJob(stored, *this);
}

std::vector<PrintJob> PrintManager::getPrintJobs() {
    PrintSpooler* spooler = getSpooler();
    std::vector<PrintJobInfo> infos = spooler->getAllPrintJobInfos();
    std::vector<PrintJob> printJobs;
    printJobs.reserve(infos.size());
    for (const PrintJobInfo& info : infos) {
        printJobs.push_back(PrintJob(info, *this));
    }
    return printJobs;
}

PrintJob PrintManager::getPrintJob(const PrintJobId& printJobId) {
    PrintSpooler* spooler = getSpooler();
    return PrintJob(spooler->getPrintJobInfoSnapshot(printJobId), *this);
}

PrintJobInfo PrintManager::getPrintJobInfo(const PrintJobId& printJobId) {
    PrintSpooler* spooler = getSpooler();
    return spooler->getPrintJobInfoSnapshot(printJobId);
}

void PrintManager::cancelPrintJob(const PrintJobId& printJobId) {
    PrintSpooler* spooler = getSpooler();
    spooler->requestCancelPrintJob(printJobId);
}

void PrintManager::restartPrintJob(const PrintJobId& printJobId) {
    PrintSpooler* spooler = getSpooler();
    spooler->requestRestartPrintJob(printJobId);
}

PrinterDiscoverySession* PrintManager::createPrinterDiscoverySession() {
    // Upstream: "must be called from the main thread" (IllegalAccessError on
    // the first state query); this port LOGEs and hands back a destroyed
    // (inert) session so misuse cannot enqueue discovery work.
    const bool onMain = isOnMainThread();
    if (!onMain) {
        LOGE("PrintManager: createPrinterDiscoverySession must be called"
                " from the main thread");
    }
    // The session registers itself with this manager as the first thing its
    // constructor does (before it creates any service-side sessions), so
    // there is no live-but-untracked window in which early printer deltas
    // would be dropped.
    PrinterDiscoverySession* session = new PrinterDiscoverySession(*this);
    if (!onMain) session->destroy();
    return session;
}

void PrintManager::registerDiscoverySession(PrinterDiscoverySession* session) {
    std::lock_guard<std::mutex> lock(mMutex);
    mDiscoverySessions.push_back(session);
}

bool PrintManager::isDiscoverySessionTracked(PrinterDiscoverySession* session) const {
    std::lock_guard<std::mutex> lock(mMutex);
    for (const PrinterDiscoverySession* known : mDiscoverySessions) {
        if (known == session) return true;
    }
    return false;
}

bool PrintManager::isPrintServiceRegistered(printservice::PrintService* service) const {
    std::lock_guard<std::mutex> lock(mMutex);
    for (const printservice::PrintService* known : mPrintServices) {
        if (known == service) return true;
    }
    return false;
}

void PrintManager::forgetDiscoverySession(PrinterDiscoverySession* session) {
    std::lock_guard<std::mutex> lock(mMutex);
    for (size_t i = 0; i < mDiscoverySessions.size(); i++) {
        if (mDiscoverySessions[i] == session) {
            mDiscoverySessions.erase(mDiscoverySessions.begin() + i);
            return;
        }
    }
}

void PrintManager::registerPrintService(printservice::PrintService* service) {
    if (service == nullptr) {
        LOGE("PrintManager: registerPrintService(null)");
        return;
    }
    {
        std::lock_guard<std::mutex> lock(mMutex);
        for (printservice::PrintService* known : mPrintServices) {
            if (known == service) return;  // idempotent, like a bound service
        }
        mPrintServices.push_back(service);
    }
    // The service-entry callbacks (onConnected plus the queued-job replay)
    // run on the framework thread: hop through the dispatcher when one is
    // installed, inline otherwise (headless tests). Unregister removes the
    // registry entry first, so a wiring post left in the queue when the
    // service goes away is skipped by the registered-check inside its body.
    postToDispatcher([this, service] {
        if (!isPrintServiceRegistered(service)) return;
        PrintSpooler* spooler = getSpooler();
        // Wiring contract fixed with the printservice cluster (see its
        // printservice.h header comment): connect with the spooler's client
        // face, hand over the spooled-document source behind
        // printservice::PrintJob::getDocument(), then a newly bound service
        // receives the already queued jobs (RemotePrintService connect).
        service->setClient(spooler);
        service->setDocumentSource(spooler);
        spooler->dispatchQueuedJobs(service);
    });
}

void PrintManager::unregisterPrintService(printservice::PrintService* service) {
    // Deliberately NOT dispatcher-hopped (asymmetric with register): the
    // unregistering caller may destroy the service object the moment this
    // returns, so onDisconnected and the unbind teardown run inline on the
    // caller (framework) thread; queued service-entry posts meanwhile see
    // the registry entry gone and no-op.
    std::vector<PrinterDiscoverySession*> sessions;
    {
        std::lock_guard<std::mutex> lock(mMutex);
        for (size_t i = 0; i < mPrintServices.size(); i++) {
            if (mPrintServices[i] == service) {
                mPrintServices.erase(mPrintServices.begin() + i);
                break;
            }
        }
        sessions = mDiscoverySessions;
    }
    PrintSpooler* spooler = getSpooler();
    spooler->forgetService(service);
    // MSG_SET_CLIENT(null): disconnected.
    service->setClient(nullptr);
    service->setDocumentSource(nullptr);
    // Live client sessions tear that service's discovery binding down.
    for (PrinterDiscoverySession* session : sessions) {
        session->forgetService(service);
    }
}

std::vector<printservice::PrintService*> PrintManager::getPrintServices() const {
    std::lock_guard<std::mutex> lock(mMutex);
    return mPrintServices;
}

int PrintManager::addPrintJobStateChangeListener(std::function<void()> listener) {
    if (!listener) {
        LOGE("PrintManager: addPrintJobStateChangeListener(null)");
        return -1;
    }
    std::lock_guard<std::mutex> lock(mMutex);
    const int token = mNextListenerToken++;
    mPrintJobStateChangeListeners[token] = std::move(listener);
    return token;
}

void PrintManager::removePrintJobStateChangeListener(int token) {
    std::lock_guard<std::mutex> lock(mMutex);
    mPrintJobStateChangeListeners.erase(token);
}

void PrintManager::notifyPrintJobStateChanged() {
    std::vector<std::function<void()>> listeners;
    {
        std::lock_guard<std::mutex> lock(mMutex);
        for (auto& entry : mPrintJobStateChangeListeners) {
            listeners.push_back(entry.second);
        }
    }
    for (const std::function<void()>& listener : listeners) {
        postToDispatcher(listener);
    }
}

void PrintManager::dispatchPrintersAdded(const std::vector<PrinterInfo>& printers) {
    std::vector<PrinterDiscoverySession*> sessions;
    {
        std::lock_guard<std::mutex> lock(mMutex);
        sessions = mDiscoverySessions;
    }
    for (PrinterDiscoverySession* session : sessions) {
        // Merge on the dispatch thread (upstream: the observer hops to the
        // client's main handler before handlePrintersAdded). The tracked
        // re-check inside the posted body closes the UAF window: a session
        // destroyed while this post sat queued (its destroy()/destructor
        // unregisters it under the same mutex) is skipped, not
        // dereferenced.
        postToDispatcher([this, session, printers] {
            if (!isDiscoverySessionTracked(session)) return;
            session->handlePrintersAdded(printers);
        });
    }
}

void PrintManager::dispatchPrintersRemoved(const std::vector<PrinterId>& printerIds) {
    std::vector<PrinterDiscoverySession*> sessions;
    {
        std::lock_guard<std::mutex> lock(mMutex);
        sessions = mDiscoverySessions;
    }
    for (PrinterDiscoverySession* session : sessions) {
        // Same tracked re-check as dispatchPrintersAdded.
        postToDispatcher([this, session, printerIds] {
            if (!isDiscoverySessionTracked(session)) return;
            session->handlePrintersRemoved(printerIds);
        });
    }
}

} // namespace print
} // namespace cdroid
