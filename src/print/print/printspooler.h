/*********************************************************************************
 * In-process print spooler — the "Binder-ectomy" core of the android.print
 * port. Upstream this is the PrintSpooler app
 * (frameworks/base/packages/PrintSpooler, PrintSpoolerService.java) living
 * in its own process behind RemotePrintSpooler; CDROID is single-process,
 * so the spooled jobs live here, in the library. PrintSpooler implements the
 * two framework-side faces the printservice cluster codes against:
 *  - cdroid::print::PrintServiceClient (printmanager.h) — the in-process
 *    IPrintServiceClient: service-side PrintJob transitions/queries and the
 *    printer deltas from discovery sessions;
 *  - printservice::PrintDocumentSource (printservice/printjob.h) — the
 *    spooled-document reads behind printservice::PrintJob::getDocument().
 *
 * Pipeline (one dedicated worker thread + condition_variable queue, the
 * SupplicantClient threading precedent): per job the worker drives the
 * app's PrintDocumentAdapter exactly like the upstream print UI does —
 * onStart -> onLayout -> onWrite(pages ALL, fd of
 * <spoolDir>/print_jobs/<n>.pdf) -> onFinish. The adapter calls run on the
 * CALLER/MAIN thread: the worker posts them through PrintManager's
 * EventDispatcher and blocks on a future that the adapter's result callback
 * resolves (upstream also runs the adapter on the app's main thread, via
 * PrintManager.PrintDocumentAdapterDelegate's handler; the layout/write
 * results hop back over binder — here the promise/future pair replaces the
 * ILayoutResultCallback/IWriteResultCallback binders).
 *
 * On a successful write the job goes STATE_QUEUED and is dispatched to every
 * registered printservice::PrintService via onPrintJobQueued()
 * (PrintService.MyHandler MSG_ON_PRINTJOB_QUEUED: the framework builds the
 * service-side PrintJob from (service, info, client)). Service-side state
 * changes (start/block/complete/fail/cancel) come back through the
 * PrintServiceClient mutators and fan out the PrintJobStateChangeListeners
 * via the dispatcher.
 *
 * Threading contract (the bips single-threaded rule, see
 * src/print/bips/discovery/discovery.h): the worker NEVER runs service or
 * adapter code inline — every service-entry callback (onPrintJobQueued,
 * onRequestCancelPrintJob) hops through PrintManager's EventDispatcher like
 * the adapter calls do, and every posted body checks the spooler's
 * alive-token (mAlive) plus the current job state before acting, so posts
 * left in the queue by teardown are skipped, not run against a dead
 * spooler.
 *
 * The spooler never deletes the app's PrintDocumentAdapter (the app owns it,
 * like the activity-scoped delegate upstream); the record's pointer is
 * cleared after onFinish is posted. Spooled records are kept for the
 * process lifetime (upstream prunes on boot / completion).
 *********************************************************************************/
#ifndef __CDROID_PRINT_PRINTSPOOLER_H__
#define __CDROID_PRINT_PRINTSPOOLER_H__

#include <print/printdocumentinfo.h>
#include <print/printmanager.h>
#include <printservice/printjob.h>

#include <atomic>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace cdroid {

namespace printservice {
class PrintService;
}

namespace print {

/* One spooled job: the PrintJobInfo "row" plus the spooler-side state that
 * upstream keeps in the PrintSpooler provider + file store. */
struct JobRecord {
    PrintJobInfo info;
    PrintDocumentAdapter* adapter = nullptr;   // app-owned; null after onFinish
    PrintDocumentInfo documentInfo;            // layout result
    bool hasDocumentInfo = false;
    std::string error;                         // last failure/block reason
    std::string documentPath;                  // spool file (<jobsDir>/job_<n>.pdf)
    int fileNo = 0;                            // spool file sequence number
    /* Live while the worker is inside this job's layout/write; shared so a
     * cancellation racing the worker's frame unwind keeps the signal alive
     * (the cancel listener must fire OUTSIDE mMutex — P1-5 — which means
     * the pointer outlives the lock, and the stack frame may not). */
    std::shared_ptr<os::CancellationSignal> activeSignal;
    std::vector<printservice::PrintService*> dispatchedServices;
};

class PrintSpooler : public PrintServiceClient,
                     public printservice::PrintDocumentSource {
public:
    PrintSpooler(PrintManager& printManager, const std::string& spoolDir);
    ~PrintSpooler();

    /* Framework entry (PrintManagerService.print -> createPrintJob): stores
     * the job in the CREATED state (assigning the PrintJobId when the caller
     * left it null, like the upstream spooler does) and schedules the
     * pipeline; returns the stored info for the client PrintJob. */
    PrintJobInfo createPrintJob(const PrintJobInfo& printJob, PrintDocumentAdapter* adapter);

    /* All spooled records, terminal states included (the client-side
     * getPrintJobs view; upstream: getPrintJobInfos(appId, STATE_ANY)). */
    std::vector<PrintJobInfo> getAllPrintJobInfos();

    /* Snapshot by id; unknown id -> default PrintJobInfo (null id). */
    PrintJobInfo getPrintJobInfoSnapshot(const PrintJobId& jobid);

    /* Client-side requests (PrintJob.cancel/restart). */
    void requestCancelPrintJob(const PrintJobId& jobid);
    void requestRestartPrintJob(const PrintJobId& jobid);

    /* Layout result bookkeeping (the setDocumentInfo mutator the module
     * plan asks for; the pipeline calls it internally too). */
    void setDocumentInfo(const PrintJobId& jobid, const PrintDocumentInfo& info);

    /* --- PrintServiceClient (printservice::PrintJob controller + discovery
     *     fan-in) --------------------------------------------------------- */
    bool setPrintJobState(const PrintJobId& jobid, int state,
            const std::string& error) override;
    bool setPrintJobTag(const PrintJobId& jobid, const std::string& tag) override;
    void setPrintJobProgress(const PrintJobId& jobid, float progress) override;
    void setPrintJobStatus(const PrintJobId& jobid, const std::string& status) override;
    std::vector<PrintJobInfo> getPrintJobInfos() override;
    PrintJobInfo getPrintJobInfo(const PrintJobId& jobid) override;
    void onPrintersAdded(const std::vector<PrinterInfo>& printers) override;
    void onPrintersRemoved(const std::vector<PrinterId>& printerIds) override;

    /* --- PrintDocumentSource (spooled-document reads) --------------------
     * DUP-PER-OPEN policy: every openDocumentFd() hands out a fresh
     * descriptor with its own file offset; the borrower owns it and closes
     * it (closeDocumentFd() or ::close — no spooler bookkeeping either
     * way). A single cached fd would force concurrent readers of one
     * document to share one offset and would double-close on the second
     * borrower. */
    int openDocumentFd(const PrintJobId& jobid) override;
    void closeDocumentFd(int fd) override;
    std::string getDocumentPath(const PrintJobId& jobid) override;

    /* Service registry hooks (PrintManager (un)registerPrintService). */
    void dispatchQueuedJobs(printservice::PrintService* service);
    void forgetService(printservice::PrintService* service);

private:
    void workerLoop();
    void processJob(const PrintJobId& jobid);
    JobRecord* findRecordLocked(const PrintJobId& jobid);
    /* Both below require mMutex NOT held (they take it, and post through
     * the dispatcher while running adapter/service code). */
    void finishAdapter(JobRecord& record);
    void dispatchToServices(JobRecord& record);
    void notifyJobStateChanged();

    /* Posts one MSG_ON_PRINTJOB_QUEUED service entry through the framework
     * dispatcher (the worker thread never runs service code); the body
     * re-validates the alive token, the service registration and the job
     * state before calling in. Requires mMutex NOT held. */
    void postJobQueued(printservice::PrintService* service, const PrintJobInfo& info);

    /* True once ~PrintSpooler flagged the worker to stop (the shutdown-aware
     * adapter waits in the .cc poll this instead of blocking forever on a
     * future only the dispatcher thread could settle — P1-7). */
    bool isShuttingDown();

    PrintManager& mPrintManager;
    std::string mJobsDir;   // <spoolDir>/print_jobs

    /* Alive token shared with every posted body capturing this spooler:
     * ~PrintSpooler clears it before joining, so a post drained after
     * teardown skips instead of touching freed state (canonical
     * alive-token pattern, cf. bips/ipp/backend.cc). */
    std::shared_ptr<std::atomic<bool>> mAlive;

    std::mutex mMutex;
    std::condition_variable mJobAvailable;
    std::thread mWorker;
    bool mQuit = false;                          // guarded by mMutex
    std::vector<std::unique_ptr<JobRecord>> mRecords;  // guarded by mMutex
    std::vector<PrintJobId> mQueue;              // guarded by mMutex
    int mNextFileNo = 0;                         // guarded by mMutex
};

} // namespace print
} // namespace cdroid

#endif /* __CDROID_PRINT_PRINTSPOOLER_H__ */
