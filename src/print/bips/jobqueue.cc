/* Port of com.android.bips.JobQueue. */
#include <bips/jobqueue.h>

#include <bips/localprintjob.h>

namespace cdroid {
namespace bips {

namespace {

bool jobTargetsPrinter(LocalPrintJob& job, const cdroid::print::PrinterId& printerId) {
    const cdroid::print::PrinterId* jobPrinterId = job.getPrintJob().getInfo().getPrinterId();
    return jobPrinterId != nullptr && *jobPrinterId == printerId;
}

} // namespace

void JobQueue::print(std::shared_ptr<LocalPrintJob> job) {
    mJobs.push_back(std::move(job));
    startNextJob();
}

void JobQueue::cancel(const cdroid::print::PrinterId& printerId) {
    // Collect the ids first, cancel second (upstream iterates a copy of
    // mJobs): cancel(PrintJobId) erases from mJobs, and cancelling the
    // current job can reentrantly run its finish callback, which advances
    // the queue (clears mCurrent, promotes and starts the next job) -- a
    // live iterator over mJobs would be invalidated mid-loop and skip the
    // second queued job for this printer.
    std::vector<cdroid::print::PrintJobId> ids;
    for (const std::shared_ptr<LocalPrintJob>& job : mJobs) {
        if (jobTargetsPrinter(*job, printerId)) {
            ids.push_back(job->getPrintJobId());
        }
    }

    for (const cdroid::print::PrintJobId& id : ids) {
        cancel(id);
    }

    if (mCurrent != nullptr && jobTargetsPrinter(*mCurrent, printerId)) {
        cancel(mCurrent->getPrintJobId());
    }
}

void JobQueue::restart(const cdroid::print::PrinterId& printerId) {
    if (mCurrent != nullptr && jobTargetsPrinter(*mCurrent, printerId)) {
        mCurrent->restart();
    }
}

void JobQueue::cancel(const cdroid::print::PrintJobId& id) {
    // If a job hasn't started, kill it instantly.
    for (auto it = mJobs.begin(); it != mJobs.end(); ++it) {
        if ((*it)->getPrintJobId() == id) {
            std::shared_ptr<LocalPrintJob> job = *it;
            mJobs.erase(it);
            job->getPrintJob().cancel();
            return;
        }
    }

    if (mCurrent != nullptr && mCurrent->getPrintJobId() == id) {
        mCurrent->cancel();
    }
}

void JobQueue::startNextJob() {
    if (mJobs.empty() || mCurrent != nullptr) {
        return;
    }

    mCurrent = mJobs.front();
    mJobs.erase(mJobs.begin());
    // The callback drops the queue's reference; the job dies exactly there
    // (the last statement of its finish() has already run -- see
    // LocalPrintJob::finish for the ordering contract).
    mCurrent->start([this](LocalPrintJob*) {
        mCurrent = nullptr;
        startNextJob();
    });
}

} // namespace bips
} // namespace cdroid
