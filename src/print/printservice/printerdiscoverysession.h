/*
 * C++ port of android.printservice.PrinterDiscoverySession (android-35):
 * the interaction between one print service and the framework during
 * printer discovery. The service adds/removes printers through
 * addPrinters()/removePrinters(); the deltas are reported to the
 * observer (setObserver), the in-process IPrintServiceClient
 * (cdroid::print::PrintServiceClient) implemented by the spooler.
 *
 * Threading: upstream marshals everything onto the main thread with
 * PrintService's ServiceHandler and notifies the framework over a
 * binder. In-process CDROID has neither: the session is single-threaded
 * under the framework's EventDispatcher (the caller of the framework
 * entry points marshals before calling in), and the observer is invoked
 * synchronously.
 *
 * Deviation from upstream: the out-of-discovery buffering
 * (mLastSentPrinters + sendOutOfDiscoveryPeriodPrinterChanges) is
 * dropped -- add/remove deltas are reported whenever an observer is
 * installed, not only while discovery is started. The framework's
 * app-side session merges idempotently, so buffering would only delay
 * delivery. The isPrinterDiscoveryStarted()/getTrackedPrinters()
 * bookkeeping is kept and correct when the session is driven through
 * startPrinterDiscovery()/startPrinterStateTracking() below (the
 * framework entry points); calling the on* callbacks directly keeps the
 * flags at their defaults.
 */
#ifndef __CDROID_PRINTSERVICE_PRINTERDISCOVERYSESSION_H__
#define __CDROID_PRINTSERVICE_PRINTERDISCOVERYSESSION_H__

#include <string>
#include <vector>

#include <print/printmanager.h>
#include <print/printerid.h>
#include <print/printerinfo.h>

namespace cdroid {
namespace printservice {

class PrinterDiscoverySession {
public:
    /** The observer type: IPrintServiceClient upstream, the spooler here. */
    using Observer = cdroid::print::PrintServiceClient;

    PrinterDiscoverySession();
    virtual ~PrinterDiscoverySession();

    /**
     * The printers reported in this session (an up-to-date snapshot;
     * upstream returns a fresh ArrayList copy).
     */
    std::vector<cdroid::print::PrinterInfo> getPrinters() const;

    /** Adds discovered printers; adding an already added printer updates it. */
    void addPrinters(const std::vector<cdroid::print::PrinterInfo>& printers);

    /** Removes added printers; removing a never-added printer has no effect. */
    void removePrinters(const std::vector<cdroid::print::PrinterId>& printerIds);

    /** The printers whose state the framework asked to be tracked. */
    std::vector<cdroid::print::PrinterId> getTrackedPrinters() const;

    bool isDestroyed() const;

    bool isPrinterDiscoveryStarted() const;

    /* Service callbacks (abstract upstream). */

    virtual void onStartPrinterDiscovery(const std::vector<cdroid::print::PrinterId>& priorityList) = 0;
    virtual void onStopPrinterDiscovery() = 0;
    virtual void onValidatePrinters(const std::vector<cdroid::print::PrinterId>& printerIds) = 0;
    virtual void onStartPrinterStateTracking(const cdroid::print::PrinterId& printerId) = 0;
    virtual void onStopPrinterStateTracking(const cdroid::print::PrinterId& printerId) = 0;
    virtual void onDestroy() = 0;

    /*
     * Framework entry points (package-private upstream, driven by the
     * PrintService handler; called here directly by the framework under
     * its EventDispatcher).
     */

    /**
     * Wires the observer; printers added before this call are replayed to
     * it immediately (upstream setObserver does the same).
     */
    void setObserver(Observer* observer);

    /** Session identity, used to reject instance reuse. */
    int getId() const;

    void startPrinterDiscovery(const std::vector<cdroid::print::PrinterId>& priorityList);
    void stopPrinterDiscovery();
    void validatePrinters(const std::vector<cdroid::print::PrinterId>& printerIds);
    void startPrinterStateTracking(const cdroid::print::PrinterId& printerId);
    void stopPrinterStateTracking(const cdroid::print::PrinterId& printerId);
    void destroy();

private:
    std::vector<cdroid::print::PrinterInfo>::iterator findPrinter(
            const cdroid::print::PrinterId& printerId);

    int mId;
    std::vector<cdroid::print::PrinterInfo> mPrinters;   /* ArrayMap<PrinterId, PrinterInfo> upstream */
    std::vector<cdroid::print::PrinterId> mTrackedPrinters;
    Observer* mObserver;                                 /* IPrintServiceClient upstream */
    bool mIsDestroyed;
    bool mIsDiscoveryStarted;
};

} // namespace printservice
} // namespace cdroid

#endif /* __CDROID_PRINTSERVICE_PRINTERDISCOVERYSESSION_H__ */
