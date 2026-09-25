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
    cdroid::net::ipp::LocalPrinterCapabilities mCapabilities;
    std::shared_ptr<CapabilitiesCache::RequestHandle> mCapsRequest;
};

} // namespace bips
} // namespace cdroid

#endif /* __CDROID_BIPS_LOCALPRINTJOB_H__ */
