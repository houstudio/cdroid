/*
 * Port of the bips job status vocabulary:
 *  - com.android.bips.jni.BackendConstants JOB_STATE_* / JOB_DONE_* /
 *    BLOCKED_REASON__* wire strings (the native backend reports these to
 *    the Java layer; here they flow to the JobCallback),
 *  - lib_wprint.h wprint_job_state_t,
 *  - com.android.bips.jni.JobCallbackParams POD.
 *
 * Headless: plain C++14, no cdroid types (cdprintnet invariant).
 */
#ifndef CDROID_NET_IPP_JOBSTATUS_H
#define CDROID_NET_IPP_JOBSTATUS_H

#include <string>
#include <vector>

namespace cdroid {
namespace net {
namespace ipp {

/* bips jni/include/lib_wprint.h wprint_job_state_t */
enum WprintJobState {
    JOB_QUEUED = 1,
    JOB_RUNNING,
    JOB_BLOCKED,
    JOB_DONE,
};

/* BackendConstants: job states (JobCallbackParams.jobState) */
static const char JOB_STATE_QUEUED[] = "print-job-queued";
static const char JOB_STATE_RUNNING[] = "print-job-running";
static const char JOB_STATE_BLOCKED[] = "print-job-blocked";
static const char JOB_STATE_DONE[] = "print-job-complete";
static const char JOB_STATE_OTHER[] = "print-job-unknown";

/* BackendConstants: job completion results (JobCallbackParams.jobDoneResult) */
static const char JOB_DONE_OK[] = "job-success";
static const char JOB_DONE_ERROR[] = "job-failed";
static const char JOB_DONE_CANCELLED[] = "job-cancelled";
static const char JOB_DONE_CORRUPT[] = "job-corrupt";
static const char JOB_DONE_OTHER[] = "job-result-unknown";

/* BackendConstants: blocked reasons (JobCallbackParams.blockedReasons) */
static const char BLOCKED_REASON__OFFLINE[] = "device-offline";
static const char BLOCKED_REASON__BUSY[] = "device-busy";
static const char BLOCKED_REASON__CANCELLED[] = "print-job-cancelled";
static const char BLOCKED_REASON__OUT_OF_PAPER[] = "input-media-supply-empty";
static const char BLOCKED_REASON__OUT_OF_INK[] = "marker-ink-empty";
static const char BLOCKED_REASON__OUT_OF_TONER[] = "marker-toner-empty";
static const char BLOCKED_REASON__JAMMED[] = "jam";
static const char BLOCKED_REASON__DOOR_OPEN[] = "cover-open";
static const char BLOCKED_REASON__SERVICE_REQUEST[] = "service-request";
static const char BLOCKED_REASON__LOW_ON_INK[] = "marker-ink-almost-empty";
static const char BLOCKED_REASON__LOW_ON_TONER[] = "marker-toner-almost-empty";
static const char BLOCKED_REASON__REALLY_LOW_ON_INK[] = "marker-ink-really-low";
static const char BLOCKED_REASON__BAD_CERTIFICATE[] = "bad-certificate";
static const char BLOCKED_REASON__UNKNOWN[] = "unknown";

/* Port of com.android.bips.jni.JobCallbackParams. httpState and
 * printOrientation are seam additions for the C++ face: the Java callback
 * relied on the marshalling layer to know them, our callers do not. */
struct JobCallbackParams {
    int jobId = 0;                             // job id, 0/unknown until assigned
    std::string printerState;                  // reserved (printer monitoring)
    std::string jobState;                      // JOB_STATE_*
    std::string jobDoneResult;                 // JOB_DONE_* when completed
    std::vector<std::string> blockedReasons;   // BLOCKED_REASON__*
    std::vector<unsigned char> certificate;    // always empty (TLS seam is a no-op)

    int httpState = 0;          // last http_status_t of the job conversation
    int printOrientation = 0;   // orientation-requested sent (3/4, 0 = none)
};

}  // namespace ipp
}  // namespace net
}  // namespace cdroid

#endif  // CDROID_NET_IPP_JOBSTATUS_H
