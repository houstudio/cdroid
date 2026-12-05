/*
 * C++ port of com.android.bips.BuiltInPrintService: the framework-half
 * print service plugin (PDF-direct only).
 *
 * CDROID seams (see printservice/printservice.h):
 *  - Upstream this is an android.app.Service resolved through
 *    PackageManager; here it is a plain subclass of
 *    cdroid::printservice::PrintService constructed with its ComponentName
 *    and registered in-process by the host app:
 *    PrintManager::getInstance().registerPrintService(service).
 *  - The module EventDispatcher replaces the main-looper Handler: install
 *    one with setEventDispatcher (or pass it to the constructor); the
 *    default routes posts through PrintManager's dispatcher (inline when
 *    PrintManager has none -- headless mode).
 *  - @p dataDir replaces Context.getFilesDir()/getCacheDir(): the jobs
 *    temp folder and the manual printer list live under it (default
 *    /tmp/cdroid-print, mirroring PrintManager's default spool dir).
 *  - The notification/certificate/P2P surface (createNotificationChannel,
 *    notifyCertificateChange, onStartCommand actions, WifiLock,
 *    MulticastLock, P2pMonitor) is not ported: no TLS, no Wi-Fi Direct,
 *    no notification manager in this cluster. lockWifi()/unlockWifi()
 *    survive as documented no-op seams because LocalPrintJob calls them.
 *  - generatePrinterId() is re-exposed with a using-declaration: Java bips
 *    reached the package-private PrintService method from another package;
 *    C++ needs the derived class to widen access.
 */
#ifndef __CDROID_BIPS_BUILTINPRINTSERVICE_H__
#define __CDROID_BIPS_BUILTINPRINTSERVICE_H__

#include <bips/delayedaction.h>
#include <bips/discoveredprinter.h>
#include <printservice/printservice.h>

#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace cdroid {
namespace bips {

class Backend;
class CapabilitiesCache;
class JobQueue;
class LocalPrintJob;
class MultiDiscovery;
class MdnsDiscovery;
class ManualDiscovery;
class NsdResolveQueue;
class SavedDiscovery;
class Discovery;

class BuiltInPrintService : public cdroid::printservice::PrintService {
public:
    /**
     * @param componentName This service's identity (upstream derives it
     *        from the package and BuiltInPrintService.class).
     * @param dataDir Writable directory for temp job documents and the
     *        manual printer list (upstream: files/cache dirs of the
     *        service); "" selects PrintManager's default spool dir.
     * @param dispatcher Module EventDispatcher; when empty, posts go
     *        through PrintManager::postToDispatcher (see the header seam
     *        note).
     */
    explicit BuiltInPrintService(const cdroid::ComponentName& componentName,
            const std::string& dataDir = std::string(),
            const EventDispatcher& dispatcher = nullptr);

    ~BuiltInPrintService() override;

    /* PrintService callbacks. */
    void onConnected() override;
    void onDisconnected() override;
    cdroid::printservice::PrinterDiscoverySession* onCreatePrinterDiscoverySession() override;
    void onRequestCancelPrintJob(cdroid::printservice::PrintJob& printJob) override;
    void onPrintJobQueued(cdroid::printservice::PrintJob& printJob) override;

    /** Re-expose the (protected, package-private upstream) id factory. */
    using cdroid::printservice::PrintService::generatePrinterId;

    /** Install/replace the module EventDispatcher (before first use). */
    void setEventDispatcher(const EventDispatcher& dispatcher);

    /** Shared alive flag; cleared at destruction (guards posted tasks). */
    std::shared_ptr<std::atomic<bool>> getAliveToken() const {
        return mAlive;
    }

    /** A guarded dispatcher closure (see post). */
    EventDispatcher getEventDispatcher();

    /** Run a task on the service thread; no-ops once destroyed. */
    void post(const std::function<void()>& task);

    /** Run something later, returning an object that can cancel the request. */
    std::shared_ptr<DelayedAction> delay(int delayMs, const std::function<void()>& toRun);

    /** Return the global discovery object. */
    Discovery* getDiscovery() const;

    /** Return the global object for mDNS discoveries. */
    Discovery* getMdnsDiscovery() const;

    /** Return the global object for manual discoveries. */
    ManualDiscovery* getManualDiscovery() const;

    /** Return the global NsdResolveQueue. */
    NsdResolveQueue* getNsdResolveQueue() const;

    /** Return the global printer capabilities cache. */
    CapabilitiesCache* getCapabilitiesCache() const;

    /** Return the backing directory for temp state (no trailing slash). */
    const std::string& getDataDir() const;

    /**
     * A friendly description string including host and (if present)
     * location (upstream resolves a string resource; the plain
     * "host (location)" form stands in).
     */
    std::string getDescription(const DiscoveredPrinter& printer) const;

    /** Prevent Wi-Fi from going to sleep until unlockWifi() (no-op seam). */
    void lockWifi();

    /** Allow Wi-Fi to be disabled during sleep modes (no-op seam). */
    void unlockWifi();

private:
    std::string mDataDir;
    mutable std::mutex mDispatcherMutex;
    EventDispatcher mDispatcher;   // guarded by mDispatcherMutex

    /** Cleared in the destructor; queued posts check it before running. */
    std::shared_ptr<std::atomic<bool>> mAlive;

    std::shared_ptr<Backend> mBackend;
    std::unique_ptr<CapabilitiesCache> mCapabilitiesCache;
    std::unique_ptr<JobQueue> mJobQueue;
    std::unique_ptr<NsdResolveQueue> mNsdResolveQueue;

    std::unique_ptr<MdnsDiscovery> mIppDiscovery;
    std::unique_ptr<MdnsDiscovery> mIppsDiscovery; // only when kBrowseIpps
    std::unique_ptr<ManualDiscovery> mManualDiscovery;
    std::unique_ptr<MultiDiscovery> mMdnsDiscovery;
    /* Declared after the mDNS subtree it wraps so destruction order keeps
     * that subtree alive longer; retired explicitly in the destructor. */
    std::unique_ptr<SavedDiscovery> mSavedDiscovery;
    std::unique_ptr<MultiDiscovery> mAllDiscovery;
};

} // namespace bips
} // namespace cdroid

#endif /* __CDROID_BIPS_BUILTINPRINTSERVICE_H__ */
