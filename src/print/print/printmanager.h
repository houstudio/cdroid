/*********************************************************************************
 * C++ port of android.print.PrintManager.
 * Reference: android-35/android/print/PrintManager.java.
 *
 * CDROID seam: upstream obtains this from
 * Context.getSystemService(Context.PRINT_SERVICE); CDROID has no
 * getSystemService, so this follows the AlarmManager /
 * InputMethodManager::getInstance() process-singleton pattern (see
 * src/gui/app/alarmmanager.h).
 *
 * Binder-ectomy: upstream PrintManager talks to PrintManagerService in
 * system_server, which drives the PrintSpooler app and resolves print
 * services through PackageManager. CDROID is single-process: the spooler is
 * the in-process PrintSpooler (printspooler.h, which implements the
 * printservice::PrintJobController seam), and services are registered
 * in-process via registerPrintService() — the spooler connects to them with
 * PrintService::setClient() and wires their printer updates back into the
 * live client discovery sessions. print() therefore cannot bring up the
 * print UI: it validates like upstream (main-thread caller, non-empty name,
 * non-null adapter — LOGE + refusal instead of exceptions), then hands the
 * job to the spooler and returns the created-state PrintJob.
 *
 * Threading seam (canonical, cf. src/net/wifi/wifimanager.h): when
 * installed via initialize(), every listener notification and every adapter
 * pipeline hop is dispatched through the EventDispatcher (the Executor
 * analog of the upstream binder-thread -> main-handler hops). Without one,
 * everything runs inline on the calling thread (headless module tests).
 *********************************************************************************/
#ifndef __CDROID_PRINT_PRINTMANAGER_H__
#define __CDROID_PRINT_PRINTMANAGER_H__

#include <print/printattributes.h>
#include <print/printdocumentadapter.h>
#include <print/printjob.h>
#include <print/printjobid.h>
#include <print/printjobinfo.h>
#include <print/printerid.h>
#include <print/printerinfo.h>

#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace cdroid {

namespace printservice {
class PrintService;
}

namespace print {

class PrintSpooler;
class PrinterDiscoverySession;

/* In-process port of android.printservice.IPrintServiceClient: the
 * framework-side handle that printservice::PrintJob (start/block/complete/
 * fail/setProgress/...) and the printservice-side discovery sessions
 * (addPrinters/removePrinters deltas) call back on. Upstream this binder
 * interface is implemented across PrintManagerService/PrintSpooler; here the
 * single implementor is PrintSpooler. The printservice cluster's headers
 * include this one and code against this exact surface (PrintJob's third
 * ctor argument, PrinterDiscoverySession::Observer). */
class PrintServiceClient {
public:
    virtual ~PrintServiceClient() = default;

    /* Discovery fan-in from a printservice-side session. */
    virtual void onPrintersAdded(const std::vector<PrinterInfo>& printers) = 0;
    virtual void onPrintersRemoved(const std::vector<PrinterId>& printerIds) = 0;

    /* Job queries. */
    virtual std::vector<PrintJobInfo> getPrintJobInfos() = 0;
    virtual PrintJobInfo getPrintJobInfo(const PrintJobId& printJobId) = 0;

    /* Job control (printservice::PrintJob controller surface). */
    virtual bool setPrintJobState(const PrintJobId& printJobId, int state,
            const std::string& error) = 0;
    virtual bool setPrintJobTag(const PrintJobId& printJobId, const std::string& tag) = 0;
    virtual void setPrintJobProgress(const PrintJobId& printJobId, float progress) = 0;
    virtual void setPrintJobStatus(const PrintJobId& printJobId,
            const std::string& status) = 0;
};

class PrintManager {
public:
    /* Threading seam; see the header comment. */
    using EventDispatcher = std::function<void(std::function<void()>)>;

    /* CDROID seam: process singleton standing in for
     * Context.getSystemService(Context.PRINT_SERVICE). */
    static PrintManager& getInstance();

    /* Install the dispatch seam and the spool directory (upstream picks
     * /data/user/<id>/com.android.printspooler/files here). Idempotent;
     * call before any other use. Without it the spool directory defaults to
     * /tmp/cdroid-print (embedded-friendly; no Context is at hand this
     * early) and dispatch runs inline. */
    void initialize(const EventDispatcher& dispatcher, const std::string& spoolDir);

    /* Creates a print job and returns it in the created state (upstream
     * brings up the print dialog UI here). Main thread only; any violation
     * or bad argument is LOGE'd and refused (a PrintJob over a default
     * PrintJobInfo — null id — is returned). */
    PrintJob print(const std::string& printJobName, PrintDocumentAdapter* documentAdapter,
            PrintAttributes* attributes);

    /* CDROID seam: same as print() but pre-assigns the target printer.
     * Upstream the PrintActivity dialog assigns the printer through the
     * spooler before the job proceeds to the print service; with no dialog
     * the caller (host app / picker) fills it here. A null printerId keeps
     * the 3-arg behavior (a job no service will match). */
    PrintJob print(const std::string& printJobName, PrintDocumentAdapter* documentAdapter,
            PrintAttributes* attributes, const PrinterId* printerId);

    /* CDROID seam: the dialog-less counterpart of the print screen's copies
     * stepper — PrintJobInfo.copies (upstream the PrintActivity sets it from
     * its UI; the bips consumer clamps to >= 1). copies <= 0 keeps the
     * PrintJobInfo default. */
    PrintJob print(const std::string& printJobName, PrintDocumentAdapter* documentAdapter,
            PrintAttributes* attributes, const PrinterId* printerId, int32_t copies);

    /* The print jobs created through this manager. */
    std::vector<PrintJob> getPrintJobs();

    /* Gets a print job given its id; a default PrintJobInfo-backed job (null
     * id) is returned when the id is unknown. */
    PrintJob getPrintJob(const PrintJobId& printJobId);

    /* Package-private upstream; snapshot copy from the spooler. */
    PrintJobInfo getPrintJobInfo(const PrintJobId& printJobId);

    /* Package-private upstream; forwarded to the spooler. */
    void cancelPrintJob(const PrintJobId& printJobId);
    void restartPrintJob(const PrintJobId& printJobId);

    /* @hide upstream: framework-side printer discovery session merging the
     * registered services' sessions. Caller owns the returned session and
     * must destroy() it (the destructor logs a leak, like finalize()
     * upstream). */
    PrinterDiscoverySession* createPrinterDiscoverySession();

    /* CDROID seam: the in-process replacement for PackageManager print
     * service resolution. Connecting a service (setClient) re-dispatches
     * already queued (spooled) jobs to it, like a newly bound
     * RemotePrintService; its printers-updated listener is routed into the
     * live client discovery sessions. */
    void registerPrintService(printservice::PrintService* service);
    void unregisterPrintService(printservice::PrintService* service);
    std::vector<printservice::PrintService*> getPrintServices() const;

    /* @hide upstream: PrintJobStateChangeListener. The C++ listener carries
     * no PrintJobId (CDROID simplification: observers re-read getPrintJobs);
     * registration returns a token for removal. Notifications run through
     * the EventDispatcher. */
    int addPrintJobStateChangeListener(std::function<void()> listener);
    void removePrintJobStateChangeListener(int token);

    /* Spooler fan-in: notify every registered job-state listener. Safe from
     * any thread. */
    void notifyPrintJobStateChanged();

    /* Discovery fan-in routed to the live client sessions: printer deltas
     * reported by a printservice-side session through the spooler's
     * PrintServiceClient. Safe from any thread; the merge and the listener
     * notification are dispatched. */
    void dispatchPrintersAdded(const std::vector<PrinterInfo>& printers);
    void dispatchPrintersRemoved(const std::vector<PrinterId>& printerIds);

    /* Run a task through the installed EventDispatcher (inline when none).
     * Snapshot semantics: an initialize() racing a dispatch never swaps the
     * executor under a running task. */
    void postToDispatcher(std::function<void()> task);

    /* Internal: the in-process spooler (lazily created on first job). */
    PrintSpooler* getSpooler();

    /* Internal: a client session registers itself as the FIRST thing its
     * constructor does (PrinterDiscoverySession calls this), closing the
     * window where the service-side sessions it is about to create report
     * printers into a session this manager does not track yet — those
     * deltas would be dropped. */
    void registerDiscoverySession(PrinterDiscoverySession* session);

    /* Internal: a client session tore itself down (destroy()/destructor);
     * drop it so queued printer dispatches cannot reach it. */
    void forgetDiscoverySession(PrinterDiscoverySession* session);

    /* Internal: whether the service is currently registered. Posted
     * service-entry callbacks re-check this inside their body, so a
     * service unregistered (and possibly destroyed) while a post sat in
     * the dispatcher queue is skipped, not dereferenced. The service
     * owner must still keep it alive until in-flight callbacks settle —
     * the same contract the raw registration pointer carries. */
    bool isPrintServiceRegistered(printservice::PrintService* service) const;

    /* Internal: whether the session is currently tracked; the posted
     * printer-delta bodies re-check this for the same reason as above. */
    bool isDiscoverySessionTracked(PrinterDiscoverySession* session) const;

private:
    PrintManager();
    ~PrintManager();
    PrintManager(const PrintManager&) = delete;
    PrintManager& operator=(const PrintManager&) = delete;

    void ensureSpooler();
    static bool isOnMainThread();

    mutable std::mutex mMutex;
    EventDispatcher mDispatcher;              // guarded by mMutex
    std::string mSpoolDir;                    // guarded by mMutex
    std::unique_ptr<PrintSpooler> mSpooler;   // guarded by mMutex
    std::vector<printservice::PrintService*> mPrintServices;  // guarded by mMutex
    std::vector<PrinterDiscoverySession*> mDiscoverySessions;  // guarded by mMutex
    std::map<int, std::function<void()>> mPrintJobStateChangeListeners;  // guarded by mMutex
    int mNextListenerToken = 1;               // guarded by mMutex
};

} // namespace print
} // namespace cdroid

#endif /* __CDROID_PRINT_PRINTMANAGER_H__ */
