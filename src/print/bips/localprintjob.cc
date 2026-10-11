/* Port of com.android.bips.LocalPrintJob. */
#include <bips/localprintjob.h>

#include <porting/cdlog.h>

#include <bips/builtinprintservice.h>
#include <net/ipp/jobstatus.h>

namespace cdroid {
namespace bips {

namespace {

using cdroid::net::ipp::JOB_DONE_CANCELLED;
using cdroid::net::ipp::JOB_DONE_CORRUPT;
using cdroid::net::ipp::JOB_DONE_OK;
using cdroid::net::ipp::JOB_STATE_BLOCKED;
using cdroid::net::ipp::JOB_STATE_DONE;
using cdroid::net::ipp::JOB_STATE_RUNNING;

/*
 * Upstream resolves these from bips string resources; the port carries the
 * English default strings (framework resources are not extended).
 */
const char STRING_WAITING_TO_SEND[] = "Waiting to send";
const char STRING_PRINTER_OFFLINE[] = "Printer is offline";
const char STRING_UNREADABLE_INPUT[] = "Unreadable content";
const char STRING_PRINTER_CHECK[] = "Check printer";
const char STRING_PDF_NOT_SUPPORTED[] = "Printer cannot print PDF documents";
const char STRING_PRINTER_BUSY[] = "Printer is busy";

} // namespace

LocalPrintJob::LocalPrintJob(BuiltInPrintService* printService, Backend* backend,
        const cdroid::printservice::PrintJob& printJob)
    : mPrintService(printService)
    , mPrintJob(printJob)
    , mBackend(backend)
    , mState(STATE_INIT)
{
    // Tell the job it is blocked (until start())
    mPrintJob.start();
    mPrintJob.block(STRING_WAITING_TO_SEND);
}

void LocalPrintJob::start(const std::function<void(LocalPrintJob*)>& callback) {
    if (mState != STATE_INIT) {
        LOGW("LocalPrintJob: invalid start state %d", mState);
        return;
    }
    mPrintJob.start();

    // Acquire a lock so that WiFi isn't put to sleep while we send the job
    // (no WifiManager in this cluster; the lock calls are logging seams --
    // see BuiltInPrintService::lockWifi).
    mPrintService->lockWifi();

    mState = STATE_DISCOVERY;
    mCompleteConsumer = callback;
    std::weak_ptr<LocalPrintJob> self = shared_from_this();
    mDiscoveryTimeout = mPrintService->delay(DISCOVERY_TIMEOUT, [self] {
        std::shared_ptr<LocalPrintJob> job = self.lock();
        if (job != nullptr && job->mState == STATE_DISCOVERY) {
            job->finish(false, STRING_PRINTER_OFFLINE);
        }
    });

    mPrintService->getDiscovery()->start(this);

    /* Active alias sweep (review F1): discovery notifications carry the
     * entry's canonical view (uuid form once merged); a job latched to a
     * PRE-merge path form would wait for a view nobody sends. Sweep every
     * cached entry and every path alias right now and feed ourselves any
     * view matching the job's PrinterId -- the cache lookup the pure
     * notification flow cannot provide. */
    if (mPrintJob.getInfo().getPrinterId() != nullptr) {
        const cdroid::print::PrinterId jobId = *mPrintJob.getInfo().getPrinterId();
        for (const DiscoveredPrinter& entry : mPrintService->getDiscovery()->getPrinters()) {
            if (entry.getId(mPrintService) == jobId) {
                onPrinterFound(entry);
                return;
            }
            for (const std::string& path : entry.getPaths()) {
                if (path.empty()) continue;
                if (DiscoveredPrinter(std::string(), entry.getName(), path,
                            entry.getLocation()).getId(mPrintService) == jobId) {
                    onPrinterFound(DiscoveredPrinter(std::string(), entry.getName(),
                                path, entry.getLocation()));
                    return;
                }
            }
        }
    }
}

void LocalPrintJob::restart() {
    // Upstream restarts from STATE_SECURITY with a fresh certificate; the
    // security state is unreachable without TLS, so there is nothing to do.
}

void LocalPrintJob::cancel() {
    switch (mState) {
        case STATE_DISCOVERY:
        case STATE_CAPABILITIES:
        case STATE_SECURITY: // unreachable (kept for fidelity)
            // Cancel immediately
            mState = STATE_CANCEL;
            finish(false, std::string());
            break;

        case STATE_DELIVERING:
            // Request cancel and wait for completion
            mState = STATE_CANCEL;
            if (mBusyRetry != nullptr) {
                // Between busy retries: the blocked attempt already
                // returned, so nothing is in flight on the printer, the
                // backend has nothing to cancel and no report would ever
                // come back. Drop the retry and settle the job locally.
                mBusyRetry->cancel();
                mBusyRetry = nullptr;
                finish(false, std::string());
            } else {
                mBackend->cancel();
            }
            break;

        default:
            break;
    }
}

cdroid::print::PrintJobId LocalPrintJob::getPrintJobId() const {
    return mPrintJob.getId();
}

const cdroid::printservice::PrintJob& LocalPrintJob::getPrintJob() const {
    return mPrintJob;
}

cdroid::printservice::PrintJob& LocalPrintJob::getPrintJob() {
    return mPrintJob;
}

void LocalPrintJob::onPrinterFound(const DiscoveredPrinter& printer) {
    if (mState != STATE_DISCOVERY) {
        return;
    }
    const cdroid::print::PrinterId* jobPrinterId = mPrintJob.getInfo().getPrinterId();
    if (jobPrinterId == nullptr || !(printer.getId(mPrintService) == *jobPrinterId)) {
        return;
    }

    // We have a good path so stop discovering and get capabilities
    mPrintService->getDiscovery()->stop(this);
    mState = STATE_CAPABILITIES;
    mPath = printer.getPath();
    // (Upstream upgrades to the IPPS path here when present; no TLS.)

    std::weak_ptr<LocalPrintJob> self = shared_from_this();
    mPrintService->getCapabilitiesCache()->cancel(mCapsRequest);
    mCapsRequest = mPrintService->getCapabilitiesCache()->request(printer, true,
            [self](cdroid::net::ipp::LocalPrinterCapabilities* owned) {
                std::shared_ptr<LocalPrintJob> job = self.lock();
                if (job == nullptr) {
                    delete owned;
                    return;
                }
                if (owned == nullptr) {
                    job->onCapabilities(nullptr);
                } else {
                    const cdroid::net::ipp::LocalPrinterCapabilities copy = *owned;
                    delete owned;
                    job->onCapabilities(&copy);
                }
            });
}

void LocalPrintJob::onPrinterLost(const DiscoveredPrinter& /*printer*/) {
    // Ignore (the capability request, if any, will fail)
}

void LocalPrintJob::onCapabilities(
        const cdroid::net::ipp::LocalPrinterCapabilities* capabilities) {
    if (mState != STATE_CAPABILITIES) {
        return;
    }

    if (capabilities == nullptr) {
        finish(false, STRING_PRINTER_OFFLINE);
    } else {
        if (mDiscoveryTimeout != nullptr) {
            mDiscoveryTimeout->cancel();
        }
        mCapabilities = *capabilities;
        deliver();
    }
}

void LocalPrintJob::deliver() {
    // (Upstream upgrades to IPPS here when the capabilities demand it and a
    // certificate exchange may block the job in STATE_SECURITY -- no TLS.)

    if (mBusyRetry != nullptr) {
        // A retry timer is still armed (late duplicate BLOCKED report); it
        // must not fire alongside the delivery started below.
        mBusyRetry->cancel();
        mBusyRetry = nullptr;
    }

    if (!mCapabilities.canPrintPdf) {
        // PDF-direct only: no format conversion exists in this port.
        LOGW("LocalPrintJob: printer %s lacks PDF support; failing job",
                mPath.c_str());
        finish(false, STRING_PDF_NOT_SUPPORTED);
        return;
    }

    mState = STATE_DELIVERING;
    // BLOCKED -> STARTED on every (re)attempt: the framework state machine
    // must accept this transition for the busy retry to be visible.
    mPrintJob.start();
    std::weak_ptr<LocalPrintJob> self = shared_from_this();
    mBackend->print(mPath, mPrintJob, mCapabilities, [self](const JobStatus& jobStatus) {
        std::shared_ptr<LocalPrintJob> job = self.lock();
        if (job != nullptr) {
            job->handleJobStatus(jobStatus);
        }
    });
}

void LocalPrintJob::handleJobStatus(const JobStatus& jobStatus) {
    const std::string& jobState = jobStatus.getJobState();

    if (jobState == JOB_STATE_DONE) {
        const std::string& jobResult = jobStatus.getJobResult();
        if (jobResult == JOB_DONE_OK) {
            finish(true, std::string());
        } else if (jobResult == JOB_DONE_CANCELLED) {
            mState = STATE_CANCEL;
            finish(false, std::string());
        } else if (jobResult == JOB_DONE_CORRUPT) {
            finish(false, STRING_UNREADABLE_INPUT);
        } else {
            // Job failed (the bad-certificate branch needs TLS; dropped).
            finish(false, std::string());
        }
        return;
    }

    if (jobState == JOB_STATE_BLOCKED) {
        if (mState == STATE_CANCEL) {
            // Upstream merely returns here: its native conversation stays
            // alive and reports the cancellation later. In this port a busy
            // BLOCKED report is the LAST thing the attempt produces (the
            // blocking net face has already returned), so nothing else
            // would settle the cancelled job -- finish it now.
            finish(false, std::string());
            return;
        }
        std::string blockedReason = jobStatus.getBlockedReason();
        if (blockedReason.empty()) {
            blockedReason = STRING_PRINTER_CHECK;
        }
        mPrintJob.block(blockedReason);
        // The delivery attempt is over (the blocking net face reports the
        // rejection and returns) but the job is not: stay queued-blocked
        // and re-attempt while the printer is still busy.
        scheduleBusyRetry();
        return;
    }

    if (jobState == JOB_STATE_RUNNING) {
        if (mState == STATE_CANCEL) {
            return;
        }
        mPrintJob.start();
        // The printer took the job: the busy budget starts over should a
        // later attempt stall again.
        mBusyRetryCount = 0;
    }
}

void LocalPrintJob::scheduleBusyRetry() {
    if (mState != STATE_DELIVERING) {
        return;
    }
    if (mBusyRetry != nullptr) {
        // A retry is already armed for this stall; one timer per stall.
        return;
    }
    if (mBusyRetryCount >= BUSY_RETRY_MAX) {
        // Upstream gives up once MAX_IDLE_WAIT (the 5-minute window) is
        // spent and the job fails with the busy reason still recorded.
        LOGW("LocalPrintJob: printer still busy after %d retries; failing job",
                mBusyRetryCount);
        finish(false, STRING_PRINTER_BUSY);
        return;
    }
    mBusyRetryCount++;
    const int attempt = mBusyRetryCount;
    std::weak_ptr<LocalPrintJob> self = shared_from_this();
    mBusyRetry = mPrintService->delay(BUSY_RETRY_DELAY_MILLIS, [self, attempt] {
        std::shared_ptr<LocalPrintJob> job = self.lock();
        if (job == nullptr) {
            return;
        }
        // Clear the armed marker before anything else: from here on, a
        // concurrent cancel must take the in-flight branch
        // (mBackend->cancel()), not the local pending-retry drop.
        job->mBusyRetry = nullptr;
        if (job->mState != STATE_DELIVERING) {
            return;  // cancelled or finished while the retry was pending
        }
        LOGI("LocalPrintJob: retrying busy job (attempt %d of %d)", attempt,
                BUSY_RETRY_MAX);
        job->deliver();
    });
}

void LocalPrintJob::finish(bool success, const std::string& error) {
    mPrintService->getDiscovery()->stop(this);
    if (mDiscoveryTimeout != nullptr) {
        mDiscoveryTimeout->cancel();
    }
    if (mBusyRetry != nullptr) {
        mBusyRetry->cancel();
        mBusyRetry = nullptr;
    }
    mPrintService->getCapabilitiesCache()->cancel(mCapsRequest);
    mCapsRequest = nullptr;
    mPrintService->unlockWifi();
    mBackend->closeDocument();
    if (success) {
        // Job must not be blocked before completion
        mPrintJob.start();
        mPrintJob.complete();
    } else if (mState == STATE_CANCEL) {
        mPrintJob.cancel();
    } else {
        mPrintJob.fail(error);
    }
    mState = STATE_DONE;

    // Move the callback out before invoking it, then never touch a member
    // again: the queue's callback resets JobQueue::mCurrent, which drops
    // the final shared reference and destroys this object while we are
    // still on the stack (the deterministic analog of the GC collecting a
    // finished job). Destruction at that point is safe because every
    // member use above is complete and the executing std::function is the
    // local below, not the member.
    std::function<void(LocalPrintJob*)> completeConsumer = std::move(mCompleteConsumer);
    mCompleteConsumer = nullptr;
    if (completeConsumer) {
        completeConsumer(this);
    }
}

} // namespace bips
} // namespace cdroid
