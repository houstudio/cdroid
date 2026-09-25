/* Port of com.android.bips.BuiltInPrintService. */
#include <bips/builtinprintservice.h>

#include <porting/cdlog.h>
#include <print/printmanager.h>

#include <bips/discovery/manualdiscovery.h>
#include <bips/discovery/mdnsdiscovery.h>
#include <bips/discovery/multidiscovery.h>
#include <bips/discovery/nsdresolvequeue.h>
#include <bips/discovery/saveddiscovery.h>
#include <bips/ipp/backend.h>
#include <bips/ipp/capabilitiescache.h>
#include <bips/jobqueue.h>
#include <bips/localdiscoverysession.h>
#include <bips/localprintjob.h>

namespace cdroid {
namespace bips {

namespace {

/* Upstream delays IPPS results by 150 ms so plain IPP is preferred (the
 * DelayedDiscovery find-delay). kBrowseIpps is off (no TLS), so the seam
 * exists only as the constant + the flag. */
const int IPPS_PRINTER_DELAY = 150;

const char DEFAULT_DATA_DIR[] = "/tmp/cdroid-print";

/* SavedDiscovery is a leaf of the discovery fan-out with no service-header
 * member (this file is wiring-only in this round): hold the instance beside
 * the service it serves. Exactly one BuiltInPrintService exists per process
 * in-tree (bipstests); a second construction retires this instance, which
 * is inert once stopped and whose destructor touches no service state. */
std::unique_ptr<SavedDiscovery> gSavedDiscovery;

} // namespace

BuiltInPrintService::BuiltInPrintService(const cdroid::ComponentName& componentName,
        const std::string& dataDir, const EventDispatcher& dispatcher)
    : PrintService(componentName)
    , mDataDir(dataDir.empty() ? std::string(DEFAULT_DATA_DIR) : dataDir)
    , mAlive(new std::atomic<bool>(true))
{
    // Upstream onCreate(): build the singletons in the same order.
    mBackend = std::make_shared<Backend>(this);
    mBackend->init();
    mCapabilitiesCache.reset(new CapabilitiesCache(this, mBackend.get(),
            CapabilitiesCache::DEFAULT_MAX_CONCURRENT));

    mNsdResolveQueue.reset(new NsdResolveQueue(this));

    // Delay IPPS results so that IPP is preferred -- the ipps browse is
    // disabled entirely until TLS lands (MdnsDiscovery::kBrowseIpps).
    mIppDiscovery.reset(new MdnsDiscovery(this, MdnsDiscovery::SCHEME_IPP));
    if (MdnsDiscovery::kBrowseIpps) {
        mIppsDiscovery.reset(new MdnsDiscovery(this, MdnsDiscovery::SCHEME_IPPS));
        std::vector<Discovery*> mdnsChildren{mIppDiscovery.get(), mIppsDiscovery.get()};
        mMdnsDiscovery.reset(new MultiDiscovery(this, mIppDiscovery.get(), mdnsChildren));
        (void)IPPS_PRINTER_DELAY; // the 150 ms find-delay is not ported (no DelayedDiscovery)
    } else {
        mMdnsDiscovery.reset(new MultiDiscovery(this, mIppDiscovery.get()));
    }
    mManualDiscovery.reset(new ManualDiscovery(this));

    // Persist mDNS finds into <dataDir>/saved_printers and replay them as
    // found placeholders at each session start (a printer stays selectable
    // on later sessions; upstream keeps persistence inside ManualDiscovery
    // only -- see saveddiscovery.h for the deviation).
    gSavedDiscovery.reset(new SavedDiscovery(this, mMdnsDiscovery.get()));

    // (Upstream delays P2P discovery by 1 s so all others are found first;
    // P2P is not ported.)
    std::vector<Discovery*> allRest{mManualDiscovery.get()};
    mAllDiscovery.reset(new MultiDiscovery(this, gSavedDiscovery.get(), allRest));

    mJobQueue.reset(new JobQueue());

    if (dispatcher) {
        mDispatcher = dispatcher;
    }
}

BuiltInPrintService::~BuiltInPrintService() {
    // Drop the framework session first: its LocalPrinters must cancel
    // their capabilities requests before the cache dies with the members
    // below (the base destructor would run after them).
    destroyPrinterDiscoverySession();

    // Stop the discovery tree so the NsdManager singleton holds no lambdas
    // capturing soon-dead discovery objects.
    if (mAllDiscovery != nullptr) {
        mAllDiscovery->stopAll();
    }
    // Retire the wrapper while the mDNS subtree it holds is still alive
    // (see gSavedDiscovery above).
    gSavedDiscovery.reset();

    // Stop the backend's pending monitor state (job-status listener,
    // in-flight StartJobTask handle, spooled temp copies). The destructor
    // is the honest teardown point -- not onDisconnected(): that is a
    // framework lifecycle callback the in-process registration model may
    // never deliver, so it stays logging-only.
    if (mBackend != nullptr) {
        mBackend->exit();
    }

    mAlive->store(false);
}

void BuiltInPrintService::onConnected() {
    LOGD("BuiltInPrintService: onConnected");
}

void BuiltInPrintService::onDisconnected() {
    LOGD("BuiltInPrintService: onDisconnected");
}

cdroid::printservice::PrinterDiscoverySession* BuiltInPrintService::
        onCreatePrinterDiscoverySession() {
    return new LocalDiscoverySession(this);
}

void BuiltInPrintService::onPrintJobQueued(cdroid::printservice::PrintJob& printJob) {
    mJobQueue->print(std::shared_ptr<LocalPrintJob>(
            new LocalPrintJob(this, mBackend.get(), printJob)));
}

void BuiltInPrintService::onRequestCancelPrintJob(cdroid::printservice::PrintJob& printJob) {
    mJobQueue->cancel(printJob.getId());
}

void BuiltInPrintService::setEventDispatcher(const EventDispatcher& dispatcher) {
    std::lock_guard<std::mutex> lock(mDispatcherMutex);
    mDispatcher = dispatcher;
}

EventDispatcher BuiltInPrintService::getEventDispatcher() {
    std::shared_ptr<std::atomic<bool>> alive = mAlive;
    EventDispatcher dispatcher;
    {
        std::lock_guard<std::mutex> lock(mDispatcherMutex);
        dispatcher = mDispatcher;
    }
    // The alive check must live INSIDE the posted body, not at post time:
    // the task may sit in a queue while the service is destroyed, and the
    // bodies capture raw pointers to service-owned state. ~BuiltInPrintService
    // clears the token before member destruction runs, so a live token at
    // execution time implies the members those bodies touch still exist.
    if (dispatcher) {
        return [alive, dispatcher](std::function<void()> task) {
            dispatcher([alive, task = std::move(task)]() {
                if (alive->load()) {
                    task();
                }
            });
        };
    }
    return [alive](std::function<void()> task) {
        cdroid::print::PrintManager::getInstance().postToDispatcher(
                [alive, task = std::move(task)]() {
                    if (alive->load()) {
                        task();
                    }
                });
    };
}

void BuiltInPrintService::post(const std::function<void()>& task) {
    EventDispatcher dispatcher = getEventDispatcher();
    dispatcher(task);
}

std::shared_ptr<DelayedAction> BuiltInPrintService::delay(int delayMs,
        const std::function<void()>& toRun) {
    return DelayedAction::post(getEventDispatcher(), delayMs, toRun);
}

Discovery* BuiltInPrintService::getDiscovery() const {
    return mAllDiscovery.get();
}

Discovery* BuiltInPrintService::getMdnsDiscovery() const {
    return mMdnsDiscovery.get();
}

ManualDiscovery* BuiltInPrintService::getManualDiscovery() const {
    return mManualDiscovery.get();
}

NsdResolveQueue* BuiltInPrintService::getNsdResolveQueue() const {
    return mNsdResolveQueue.get();
}

CapabilitiesCache* BuiltInPrintService::getCapabilitiesCache() const {
    return mCapabilitiesCache.get();
}

const std::string& BuiltInPrintService::getDataDir() const {
    return mDataDir;
}

std::string BuiltInPrintService::getDescription(const DiscoveredPrinter& printer) const {
    const std::string host = printer.getHost();
    if (!printer.getLocation().empty()) {
        return host + " (" + printer.getLocation() + ")";
    }
    return host;
}

void BuiltInPrintService::lockWifi() {
    // No WifiManager link in this cluster; seam kept for LocalPrintJob.
}

void BuiltInPrintService::unlockWifi() {
    // See lockWifi().
}

} // namespace bips
} // namespace cdroid
