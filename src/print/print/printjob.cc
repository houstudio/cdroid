#include <print/printjob.h>
#include <print/printmanager.h>

namespace cdroid {
namespace print {

PrintJob::PrintJob(const PrintJobInfo& info, PrintManager& printManager)
    : mCachedInfo(info)
    , mPrintManager(&printManager) {
}

const PrintJobId* PrintJob::getId() const {
    return mCachedInfo.getId();
}

const PrintJobInfo& PrintJob::getInfo() {
    if (!isInImmutableState() && mCachedInfo.getId() != nullptr) {
        PrintJobInfo fresh = mPrintManager->getPrintJobInfo(*mCachedInfo.getId());
        // An empty snapshot (null id: unknown job / spooler miss) must not
        // clobber the cached info — keep serving the last known state
        // instead of degrading every query on this handle.
        if (fresh.getId() != nullptr) {
            mCachedInfo = std::move(fresh);
        }
    }
    return mCachedInfo;
}

void PrintJob::cancel() {
    const PrintJobId* id = mCachedInfo.getId();
    if (id == nullptr) return;
    const int32_t state = getInfo().getState();
    if (state == PrintJobInfo::STATE_QUEUED
            || state == PrintJobInfo::STATE_STARTED
            || state == PrintJobInfo::STATE_BLOCKED
            || state == PrintJobInfo::STATE_FAILED) {
        mPrintManager->cancelPrintJob(*id);
    }
}

void PrintJob::restart() {
    const PrintJobId* id = mCachedInfo.getId();
    if (id == nullptr) return;
    if (isFailed()) {
        mPrintManager->restartPrintJob(*id);
    }
}

bool PrintJob::isQueued() {
    return getInfo().getState() == PrintJobInfo::STATE_QUEUED;
}

bool PrintJob::isStarted() {
    return getInfo().getState() == PrintJobInfo::STATE_STARTED;
}

bool PrintJob::isBlocked() {
    return getInfo().getState() == PrintJobInfo::STATE_BLOCKED;
}

bool PrintJob::isCompleted() {
    return getInfo().getState() == PrintJobInfo::STATE_COMPLETED;
}

bool PrintJob::isFailed() {
    return getInfo().getState() == PrintJobInfo::STATE_FAILED;
}

bool PrintJob::isCancelled() {
    return getInfo().getState() == PrintJobInfo::STATE_CANCELED;
}

bool PrintJob::isInImmutableState() const {
    const int32_t state = mCachedInfo.getState();
    return state == PrintJobInfo::STATE_COMPLETED
            || state == PrintJobInfo::STATE_CANCELED;
}

bool PrintJob::operator==(const PrintJob& other) const {
    const PrintJobId* selfId = mCachedInfo.getId();
    const PrintJobId* otherId = other.mCachedInfo.getId();
    if (selfId == nullptr || otherId == nullptr) {
        return selfId == otherId;
    }
    return *selfId == *otherId;
}

} // namespace print
} // namespace cdroid
