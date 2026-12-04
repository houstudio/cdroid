/*
 * C++ port of com.android.bips.ipp.Backend: the orchestrator between the
 * print service and the IPP backend. The Java half (AsyncTask plumbing,
 * JobStatus bookkeeping, callback marshalling onto the main handler) is
 * ported 1:1; the JNI natives are replaced by direct cdroid::net::ipp
 * calls (see getcapabilitiestask.h / startjobtask.h / canceljobtask.h).
 *
 * Threading (house rule: background threads never call listeners inline):
 * jobCallback() may be entered from an AsyncTask worker thread; it posts
 * the status handling onto the module EventDispatcher (upstream:
 * mMainHandler.post). Every other entry point expects the service thread.
 *
 * Runtime-model deviation: upstream nativeStartJob returns before the job
 * completes and a native monitor thread reports progress later, so
 * cancel() can kill an in-flight printer job through CancelJobTask. The
 * landed cdroid::net::ipp::startJob blocks through the whole document
 * exchange and delivers its terminal report before returning, so a job is
 * finished by the time StartJobTask completes; cancel() therefore flags a
 * still-running StartJobTask (upstream's first branch) -- the task hands a
 * cooperative cancel probe to the net layer so the document transfer aborts
 * at the next chunk -- and additionally fires the CancelJobTask branch when
 * the printer has already accepted the job (a device job id is known), so
 * the cancel reaches the printer and not only the client.
 *
 * The PdfRender singleton lifecycle (native PDF conversion) is not ported:
 * this cluster is PDF-direct only. closeDocument() therefore clears the
 * temp jobs folder instead of telling a renderer.
 */
#ifndef __CDROID_BIPS_IPP_BACKEND_H__
#define __CDROID_BIPS_IPP_BACKEND_H__

#include <bips/delayedaction.h>
#include <bips/ipp/jobstatus.h>
#include <net/ipp/ipphelper.h>
#include <net/ipp/localprintercapabilities.h>
#include <printservice/printjob.h>

#include <functional>
#include <memory>
#include <string>

namespace cdroid {
namespace bips {

class BuiltInPrintService;
class GetCapabilitiesTask;
class StartJobTask;
class CancelJobTask;

class Backend : public std::enable_shared_from_this<Backend> {
public:
    static const std::string TEMP_JOB_FOLDER;   // "jobs"

    // Error codes strictly to be in negative numbers
    static const int ERROR_FILE = -1;
    static const int ERROR_CANCEL = -2;
    static const int ERROR_UNKNOWN = -3;
    // CDROID seam: the net face reports server-error-busy as net::ipp::BUSY;
    // mapping it here lets onStartTaskFinished leave the job blocked (and
    // the listener armed for LocalPrintJob's bounded retry) instead of
    // failing it.
    static const int ERROR_BUSY = -4;

    /** Capabilities consumer: receives an owned pointer, nullptr on failure. */
    using CapabilitiesConsumer =
            std::function<void(cdroid::net::ipp::LocalPrinterCapabilities*)>;

    /** Job status listener (LocalPrintJob::handleJobStatus upstream). */
    using JobStatusListener = std::function<void(const JobStatus&)>;

    explicit Backend(BuiltInPrintService* printService);

    /**
     * Initialize the lower layer (upstream: load the wprint JNI library and
     * nativeInit). The net layer self-initializes; kept for lifecycle
     * fidelity.
     */
    void init();

    /**
     * Asynchronously get printer capabilities, returning results or nullptr
     * to the consumer. The returned task handle keeps itself alive until
     * completion (fire-and-forget safe).
     */
    std::shared_ptr<GetCapabilitiesTask> getCapabilities(const std::string& uri,
            int64_t timeout, bool highPriority, const CapabilitiesConsumer& consumer);

    /**
     * Start a print job to @p pathUri ("ipp://host:port/path"). Results
     * will be notified to the listener. Do not start more than one job at
     * a time.
     */
    void print(const std::string& pathUri, cdroid::printservice::PrintJob& printJob,
            const cdroid::net::ipp::LocalPrinterCapabilities& capabilities,
            const JobStatusListener& listener);

    /** Attempt to cancel the current job. */
    void cancel();

    /** Explicit cancel of a known remote job (upstream: new CancelJobTask). */
    void cancelJob(const std::string& pathUri, int jobId);

    /**
     * Call when it is safe to release document-centric resources related
     * to a print job.
     */
    void closeDocument();

    /**
     * Call when the service is shutting down; after closing this object it
     * should be discarded.
     */
    void exit();

    /**
     * Called by the net layer's job callback (from a worker thread); the
     * marshalled half runs on the service thread (upstream: "Called by
     * JNI").
     */
    void jobCallback(int jobId, const cdroid::net::ipp::JobCallbackParams& params);

    /**
     * Internal: the StartJobTask completion relay (upstream: the anonymous
     * task's onPostExecute body). Runs on the service thread.
     */
    void onStartTaskFinished(int result);

    /** Directory holding temp job documents (<dataDir>/jobs). */
    const std::string& getJobsDir() const;

    /**
     * Extracts the ip portion of x.x.x.x/y/z (upstream static helper;
     * harmless for plain host strings).
     */
    static std::string getIp(const std::string& address);

    /* FileUtils analogs used by the tasks (com.android.bips.util.FileUtils). */
    static bool makeDirectory(const std::string& path);
    static bool copyFdToFile(int fd, const std::string& path);
    static void deleteAllIn(const std::string& dir);

private:
    void handleJobCallback(int jobId, const cdroid::net::ipp::JobCallbackParams& params);
    /** Update the blocked reason list with non-empty strings. */
    void updateBlockedReasons(JobStatus::Builder& builder,
            const cdroid::net::ipp::JobCallbackParams& params);

    BuiltInPrintService* mPrintService;
    JobStatus mCurrentJobStatus;
    JobStatusListener mJobStatusListener;
    std::shared_ptr<StartJobTask> mStartTask;
    std::string mJobsDir;

    // Destination of the running job (host/port/path), for cancelJob().
    std::string mDestinationHost;
    int mDestinationPort = -1;
    std::string mDestinationPath;
};

} // namespace bips
} // namespace cdroid

#endif /* __CDROID_BIPS_IPP_BACKEND_H__ */
