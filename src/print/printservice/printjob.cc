/* Port of android.printservice.PrintJob / PrintDocument (android-35). */
#include <printservice/printjob.h>

#include <printservice/printservice.h>

namespace cdroid {
namespace printservice {

namespace {

/* Document wiring for the ctor init list: the source hangs off the owning
 * service (the Java Context argument); the info may predate the spooled
 * document (getDocumentInfo() null until layout finishes). */
PrintDocument buildDocument(PrintService* service, const cdroid::print::PrintJobInfo& jobInfo)
{
    const cdroid::print::PrintJobId* id = jobInfo.getId();
    const cdroid::print::PrintDocumentInfo* info = jobInfo.getDocumentInfo();
    static const cdroid::print::PrintDocumentInfo sEmptyInfo;
    return PrintDocument(id ? *id : cdroid::print::PrintJobId(),
            info ? *info : sEmptyInfo, service ? service->getDocumentSource() : nullptr);
}

} // namespace

PrintDocument::PrintDocument(const cdroid::print::PrintJobId& printJobId,
        const cdroid::print::PrintDocumentInfo& info, PrintDocumentSource* source)
    : mPrintJobId(printJobId)
    , mInfo(info)
    , mSource(source)
{
}

const cdroid::print::PrintDocumentInfo& PrintDocument::getInfo() const
{
    return mInfo;
}

int PrintDocument::getDataFd() const
{
    return mSource ? mSource->openDocumentFd(mPrintJobId) : -1;
}

std::string PrintDocument::getDataPath() const
{
    return mSource ? mSource->getDocumentPath(mPrintJobId) : std::string();
}

PrintJob::PrintJob(PrintService* service, const cdroid::print::PrintJobInfo& jobInfo,
        cdroid::print::PrintServiceClient* client)
    : mContext(service)
    , mCachedInfo(jobInfo)
    , mDocument(buildDocument(service, jobInfo))
    , mPrintServiceClient(client)
{
}

cdroid::print::PrintJobId PrintJob::getId() const
{
    return *mCachedInfo.getId();
}

const cdroid::print::PrintJobInfo& PrintJob::getInfo()
{
    if (isInImmutableState()) {
        return mCachedInfo;
    }
    if (mPrintServiceClient) {
        // Fresh snapshot each call, like the upstream binder round-trip.
        // A default-constructed info (unknown id -> no id) means the job
        // is no longer spooled: keep the cached snapshot.
        cdroid::print::PrintJobInfo info =
                mPrintServiceClient->getPrintJobInfo(*mCachedInfo.getId());
        if (info.getId() != nullptr) {
            mCachedInfo = info;
        }
    }
    return mCachedInfo;
}

PrintDocument& PrintJob::getDocument()
{
    return mDocument;
}

bool PrintJob::isQueued()
{
    return getInfo().getState() == cdroid::print::PrintJobInfo::STATE_QUEUED;
}

bool PrintJob::isStarted()
{
    return getInfo().getState() == cdroid::print::PrintJobInfo::STATE_STARTED;
}

bool PrintJob::isBlocked()
{
    return getInfo().getState() == cdroid::print::PrintJobInfo::STATE_BLOCKED;
}

bool PrintJob::isCompleted()
{
    return getInfo().getState() == cdroid::print::PrintJobInfo::STATE_COMPLETED;
}

bool PrintJob::isFailed()
{
    return getInfo().getState() == cdroid::print::PrintJobInfo::STATE_FAILED;
}

bool PrintJob::isCancelled()
{
    return getInfo().getState() == cdroid::print::PrintJobInfo::STATE_CANCELED;
}

bool PrintJob::start()
{
    const int state = getInfo().getState();
    if (state == cdroid::print::PrintJobInfo::STATE_QUEUED
            || state == cdroid::print::PrintJobInfo::STATE_BLOCKED) {
        return setState(cdroid::print::PrintJobInfo::STATE_STARTED, std::string());
    }
    return false;
}

bool PrintJob::block(const std::string& reason)
{
    const int state = getInfo().getState();
    if (state == cdroid::print::PrintJobInfo::STATE_STARTED
            || state == cdroid::print::PrintJobInfo::STATE_BLOCKED) {
        return setState(cdroid::print::PrintJobInfo::STATE_BLOCKED, reason);
    }
    return false;
}

bool PrintJob::complete()
{
    if (isStarted()) {
        return setState(cdroid::print::PrintJobInfo::STATE_COMPLETED, std::string());
    }
    return false;
}

bool PrintJob::fail(const std::string& error)
{
    if (!isInImmutableState()) {
        return setState(cdroid::print::PrintJobInfo::STATE_FAILED, error);
    }
    return false;
}

bool PrintJob::cancel()
{
    if (!isInImmutableState()) {
        return setState(cdroid::print::PrintJobInfo::STATE_CANCELED, std::string());
    }
    return false;
}

void PrintJob::setProgress(float progress)
{
    if (mPrintServiceClient) {
        mPrintServiceClient->setPrintJobProgress(*mCachedInfo.getId(), progress);
    }
}

void PrintJob::setStatus(const std::string& status)
{
    if (mPrintServiceClient) {
        mPrintServiceClient->setPrintJobStatus(*mCachedInfo.getId(), status);
    }
}

bool PrintJob::setTag(const std::string& tag)
{
    if (isInImmutableState() || !mPrintServiceClient) {
        return false;
    }
    return mPrintServiceClient->setPrintJobTag(*mCachedInfo.getId(), tag);
}

std::string PrintJob::getTag()
{
    return getInfo().getTag();
}

bool PrintJob::hasAdvancedOption(const std::string& key)
{
    return getInfo().hasAdvancedOption(key);
}

const std::string* PrintJob::getAdvancedStringOption(const std::string& key)
{
    return getInfo().getAdvancedStringOption(key);
}

int32_t PrintJob::getAdvancedIntOption(const std::string& key)
{
    return getInfo().getAdvancedIntOption(key);
}

bool PrintJob::operator==(const PrintJob& other) const
{
    return mCachedInfo.getId() != nullptr
            && other.mCachedInfo.getId() != nullptr
            && *mCachedInfo.getId() == *other.mCachedInfo.getId();
}

bool PrintJob::operator!=(const PrintJob& other) const
{
    return !(*this == other);
}

bool PrintJob::isInImmutableState() const
{
    const int state = mCachedInfo.getState();
    return state == cdroid::print::PrintJobInfo::STATE_COMPLETED
            || state == cdroid::print::PrintJobInfo::STATE_CANCELED
            || state == cdroid::print::PrintJobInfo::STATE_FAILED;
}

bool PrintJob::setState(int state, const std::string& error)
{
    if (!mPrintServiceClient) {
        return false;
    }
    if (mPrintServiceClient->setPrintJobState(*mCachedInfo.getId(), state, error)) {
        // Best effort - update the state of the cached info since we may
        // not be able to re-fetch it later if the job gets removed from
        // the spooler as a result of the state change.
        mCachedInfo.setState(state);
        mCachedInfo.setStatus(error);
        return true;
    }
    return false;
}

} // namespace printservice
} // namespace cdroid
