/*********************************************************************************
 * C++ port of android.print.PrinterDiscoverySession (@hide, client half).
 * Reference: android-35/android/print/PrinterDiscoverySession.java.
 *
 * CDROID simplification (per the module plan): upstream the spooler merges
 * the per-service discovery results and this class only mirrors them through
 * an IPrinterDiscoveryObserver; here THIS client session drives one
 * service-side session per service registered with PrintManager — through
 * the PrintService framework entry points (createPrinterDiscoverySession /
 * startPrinterDiscovery / ...) since the service owns its session object,
 * and attaches the spooler as its observer (the session reports
 * addPrinters()/removePrinters() deltas to it) — and the merge happens in
 * handlePrintersAdded/Removed() below (the documented merge-location
 * change). The listener is notified with the merged printer list (upstream:
 * onPrintersChanged(), no payload).
 *
 * Limitation (upstream allows several sessions per user, multiplexed onto
 * one service-side session): a second live client session re-creates the
 * services' sessions; use one at a time.
 *********************************************************************************/
#ifndef __CDROID_PRINT_PRINTERDISCOVERYSESSION_H__
#define __CDROID_PRINT_PRINTERDISCOVERYSESSION_H__

#include <print/printerid.h>
#include <print/printerinfo.h>

#include <functional>
#include <utility>
#include <vector>

namespace cdroid {

namespace printservice {
class PrintService;
}

namespace print {

class PrintManager;

class PrinterDiscoverySession {
public:
    /* Notified with the merged printer list on the dispatch thread. (Java:
     * OnPrintersChangeListener.onPrintersChanged() — no payload there; the
     * apps re-query getPrinters().) */
    using OnPrintersUpdatedListener = std::function<void(const std::vector<PrinterInfo>&)>;

    /* Creates the service-side sessions for every registered service. Each
     * one attaches the spooler as its observer (PrintService does this from
     * the client installed at registration), so printers added before or
     * after flow into handlePrintersAdded/Removed through PrintManager. */
    explicit PrinterDiscoverySession(PrintManager& printManager);

    /* finalize() upstream: a live session at destruction is a leak and is
     * destroyed with an error log. */
    ~PrinterDiscoverySession();

    /* Start/stop discovery (framework triggers the service-side sessions). */
    void start();
    void stop();

    std::vector<PrinterInfo> getPrinters();

    void setOnPrintersUpdatedListener(const OnPrintersUpdatedListener& listener);

    /* Java-named surface; start()/stop() are shorthands for the first two. */
    void startPrinterDiscovery(const std::vector<PrinterId>& priorityList);
    void stopPrinterDiscovery();
    void startPrinterStateTracking(const PrinterId& printerId);
    void stopPrinterStateTracking(const PrinterId& printerId);
    void validatePrinters(const std::vector<PrinterId>& printerIds);
    void destroy();
    bool isDestroyed();
    bool isPrinterDiscoveryStarted();

    /* Framework-side fan-in (PrinterDiscoveryObserver analog, called from
     * PrintManager on the dispatch thread). LinkedHashMap merge semantics:
     * updates keep position, new printers append, removal compacts. */
    void handlePrintersAdded(const std::vector<PrinterInfo>& addedPrinters);
    void handlePrintersRemoved(const std::vector<PrinterId>& printerIds);

    /* PrintManager dropped a service (upstream unbind): tear that service's
     * discovery session down without touching the rest. */
    void forgetService(printservice::PrintService* service);

private:
    void destroyNoCheck();
    void notifyOnPrintersChanged();

    PrintManager* mPrintManager;
    std::vector<printservice::PrintService*> mServiceSessions;
    /* Insertion-ordered id->printer map (LinkedHashMap analog). */
    std::vector<std::pair<PrinterId, PrinterInfo>> mPrinters;
    OnPrintersUpdatedListener mListener;
    bool mIsPrinterDiscoveryStarted = false;
    bool mDestroyed = false;
};

} // namespace print
} // namespace cdroid

#endif /* __CDROID_PRINT_PRINTERDISCOVERYSESSION_H__ */
