/*
 * C++ port of com.android.bips.JobQueue: manages a job queue, ensuring
 * only one job is printed at a time.
 *
 * Jobs are shared_ptr-owned (Java relied on GC); the completion callback
 * captures the current job so it survives the reentrant finish() call and
 * dies right after -- see LocalPrintJob::finish.
 */
#ifndef __CDROID_BIPS_JOBQUEUE_H__
#define __CDROID_BIPS_JOBQUEUE_H__

#include <print/printjobid.h>
#include <print/printerid.h>

#include <memory>
#include <vector>

namespace cdroid {
namespace bips {

class LocalPrintJob;

class JobQueue final {
public:
    JobQueue() = default;
    ~JobQueue() = default;

    /** Queue a print job for printing at the next available opportunity. */
    void print(std::shared_ptr<LocalPrintJob> job);

    /** Cancel any previously queued job for a printer with the supplied ID. */
    void cancel(const cdroid::print::PrinterId& printerId);

    /** Restart any blocked job for a printer with this ID. */
    void restart(const cdroid::print::PrinterId& printerId);

    /** Cancel a previously queued job. */
    void cancel(const cdroid::print::PrintJobId& id);

private:
    /** Launch the next job if possible. */
    void startNextJob();

    std::vector<std::shared_ptr<LocalPrintJob>> mJobs;
    std::shared_ptr<LocalPrintJob> mCurrent;
};

} // namespace bips
} // namespace cdroid

#endif /* __CDROID_BIPS_JOBQUEUE_H__ */
