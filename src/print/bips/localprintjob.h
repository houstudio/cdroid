/*
 * C++ port of com.android.bips.LocalPrintJob: manage the process of
 * delivering a print job.
 *
 * State machine INIT -> DISCOVERY -> CAPABILITIES -> DELIVERING -> DONE,
 * exactly upstream minus the unreachable SECURITY state: this port has no
 * TLS, so the ipps upgrade / certificate negotiation branch can never be
 * entered (the enum value is kept for fidelity with a marker comment).
 *
 * Lifetime: JobQueue owns jobs through std::shared_ptr; cross-thread
 * callbacks (discovery timeout, capabilities completion, backend job
 * status) capture weak references and drop out for dead jobs. The
 * completion callback is moved out before invocation so the last
 * reference can die inside finish() (the C++ analog of GC collecting a
 * finished job).
 */
#ifndef __CDROID_BIPS_LOCALPRINTJOB_H__
#define __CDROID_BIPS_LOCALPRINTJOB_H__

#include <bips/delayedaction.h>
#include <bips/discoveredprinter.h>
#include <bips/discovery/discovery.h>
#include <bips/ipp/backend.h>
#include <bips/ipp/capabilitiescache.h>
#include <bips/ipp/jobstatus.h>
#include <net/ipp/localprintercapabilities.h>
#include <print/printjobid.h>
#include <printservice/printjob.h>

#include <functional>
#include <memory>
#include <string>

namespace cdroid {
namespace bips {

class BuiltInPrintService;

class LocalPrintJob final : public Discovery::Listener,
                            public std::enable_shared_from_this<LocalPrintJob> {
public:
    /** Maximum time to wait to find a printer before failing the job. */
    static const int DISCOVERY_TIMEOUT = 2 * 60 * 1000;

    /*
     * Bounded busy-retry budget (CDROID seam). Upstream waits for the
     * printer INSIDE the native job conversation: lib_wprint polls the
     * printer state once a second for MAX_IDLE_WAIT (5 minutes), reporting
     * JOB_STATE_BLOCKED + device-busy while it waits, and fails the job
     * only when the window is exhausted. The blocking net face ends the
     * attempt at the busy rejection instead, so LocalPrintJob itself
     * re-attempts the delivery on a slower cadence (a retry is a full
     * Print-Job exchange, not a cheap status poll) bounded by the same
     * 5-minute window.
     */
    static const int BUSY_RETRY_DELAY_MILLIS = 10 * 1000;
    static const int BUSY_RETRY_MAX = 30;  // 30 x 10s = 5 min, upstream MAX_IDLE_WAIT

    /**
     * Construct the object; use start() to begin job processing. Like
     * upstream, the ctor tells the job it is blocked (until start()).
     */
    LocalPrintJob(BuiltInPrintService* printService, Backend* backend,
            const cdroid::printservice::PrintJob& printJob);

    /**
     * Begin the process of delivering the job. Internally, discovers the
     * target printer, obtains its capabilities, delivers the job to the
     * printer, and waits for job completion.
     *
     * @param callback Callback to be issued when job processing is complete
     */
    void start(const std::function<void(LocalPrintJob*)>& callback);

    /** Restart the job if possible (certificate re-negotiation upstream). */
    void restart();

    void cancel();

    cdroid::print::PrintJobId getPrintJobId() const;

    const cdroid::printservice::PrintJob& getPrintJob() const;
    cdroid::printservice::PrintJob& getPrintJob();

    /* Discovery::Listener */
    void onPrinterFound(const DiscoveredPrinter& printer) override;
    void onPrinterLost(const DiscoveredPrinter& printer) override;

    /** Capabilities arrived (nullptr = failure; non-owning pointer). */
    void onCapabilities(const cdroid::net::ipp::LocalPrinterCapabilities* capabilities);

private:
    void deliver();

    /** Backend job-status relay (upstream handleJobStatus). */
    void handleJobStatus(const JobStatus& jobStatus);

    /**
     * Arm the bounded busy retry after a BLOCKED report (see
     * BUSY_RETRY_DELAY_MILLIS); fails the job once the budget is spent.
     */
    void scheduleBusyRetry();

    /**
     * Terminate the job, issuing appropriate notifications.
     *
     * @param success true if the printer reported successful completion
     * @param error   reason for job failure if known
     */
    void finish(bool success, const std::string& error);

    // Internal job states
    static const int STATE_INIT = 0;
    static const int STATE_DISCOVERY = 1;
    static const int STATE_CAPABILITIES = 2;
    static const int STATE_DELIVERING = 3;
    static const int STATE_SECURITY = 4; // unreachable: no TLS in this port
    static const int STATE_CANCEL = 5;
    static const int STATE_DONE = 6;

    BuiltInPrintService* mPrintService;
    cdroid::printservice::PrintJob mPrintJob;
    Backend* mBackend;

    int mState;
    std::function<void(LocalPrintJob*)> mCompleteConsumer;
    std::string mPath;
    std::shared_ptr<DelayedAction> mDiscoveryTimeout;
    /** Armed between a busy BLOCKED report and the next delivery attempt. */
    std::shared_ptr<DelayedAction> mBusyRetry;
    /** Busy retries spent so far; reset when the printer takes the job. */
    int mBusyRetryCount = 0;
    cdroid::net::ipp::LocalPrinterCapabilities mCapabilities;
    std::shared_ptr<CapabilitiesCache::RequestHandle> mCapsRequest;
};

} // namespace bips
} // namespace cdroid

#endif /* __CDROID_BIPS_LOCALPRINTJOB_H__ */
