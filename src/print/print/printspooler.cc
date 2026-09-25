#include <print/printspooler.h>

#include <porting/cdlog.h>
#include <printservice/printservice.h>

#include <atomic>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <future>
#include <sys/stat.h>
#include <unistd.h>

namespace cdroid {
namespace print {

namespace {

/* mkdir -p semantics via ::mkdir, EEXIST is fine (module-plan storage rule). */
void ensureDir(const std::string& path) {
    std::string partial;
    for (size_t i = 0; i < path.size(); i++) {
        const char c = path[i];
        if (c == '/' && !partial.empty()) {
            ::mkdir(partial.c_str(), 0755);
        }
        partial.push_back(c);
    }
    if (!partial.empty()) {
        ::mkdir(partial.c_str(), 0755);
    }
}

/* Layout/write outcome carried from the adapter's result callback (running
 * on the dispatch thread) back to the worker thread. */
struct LayoutResult {
    enum Kind { kFinished, kFailed, kCancelled } kind = kFinished;
    PrintDocumentInfo info;
    bool changed = false;
    std::string error;
};

struct WriteResult {
    enum Kind { kFinished, kFailed, kCancelled } kind = kFinished;
    std::string error;
};

/* One-shot value mailbox standing in for the ILayoutResultCallback /
 * IWriteResultCallback binder round-trips: exactly one set() wins, later
 * (misbehaved) invocations are ignored, like a dead binder would. */
template <typename T>
class Once {
public:
    std::future<T> getFuture() { return mPromise.get_future(); }
    bool set(T&& value) {
        bool expected = false;
        if (!mSet.compare_exchange_strong(expected, true)) return false;
        mPromise.set_value(std::move(value));
        return true;
    }
private:
    std::atomic<bool> mSet{false};
    std::promise<T> mPromise;
};

} // namespace

PrintSpooler::PrintSpooler(PrintManager& printManager, const std::string& spoolDir)
    : mPrintManager(printManager)
    , mJobsDir(spoolDir + "/print_jobs") {
    ensureDir(spoolDir);
    ensureDir(mJobsDir);
    mWorker = std::thread(&PrintSpooler::workerLoop, this);
}

PrintSpooler::~PrintSpooler() {
    {
        std::lock_guard<std::mutex> lock(mMutex);
        mQuit = true;
    }
    mJobAvailable.notify_all();
    if (mWorker.joinable()) {
        mWorker.join();
    }
}

JobRecord* PrintSpooler::findRecordLocked(const PrintJobId& jobid) {
    for (std::unique_ptr<JobRecord>& record : mRecords) {
        const PrintJobId* id = record->info.getId();
        if (id != nullptr && *id == jobid) {
            return record.get();
        }
    }
    return nullptr;
}

PrintJobInfo PrintSpooler::createPrintJob(const PrintJobInfo& printJob,
        PrintDocumentAdapter* adapter) {
    std::unique_ptr<JobRecord> record(new JobRecord());
    record->info = printJob;
    record->adapter = adapter;
    if (record->info.getId() == nullptr) {
        // The spooler assigns the id (upstream: spooler-side createPrintJob).
        record->info.setId(PrintJobId());
    }
    const PrintJobId jobid = *record->info.getId();
    // Snapshot BEFORE the unique_ptr moves into the store (audit #1: returning
    // the input `printJob` hands back an id-less info and a dead client job).
    const PrintJobInfo stored = record->info;
    {
        std::lock_guard<std::mutex> lock(mMutex);
        record->fileNo = ++mNextFileNo;
        mRecords.push_back(std::move(record));
        mQueue.push_back(jobid);
        mJobAvailable.notify_one();
    }
    notifyJobStateChanged();
    return stored;
}

std::vector<PrintJobInfo> PrintSpooler::getAllPrintJobInfos() {
    std::vector<PrintJobInfo> infos;
    {
        std::lock_guard<std::mutex> lock(mMutex);
        infos.reserve(mRecords.size());
        for (const std::unique_ptr<JobRecord>& record : mRecords) {
            infos.push_back(record->info);
        }
    }
    return infos;
}

PrintJobInfo PrintSpooler::getPrintJobInfoSnapshot(const PrintJobId& jobid) {
    std::lock_guard<std::mutex> lock(mMutex);
    JobRecord* record = findRecordLocked(jobid);
    return (record != nullptr) ? record->info : PrintJobInfo();
}

void PrintSpooler::setDocumentInfo(const PrintJobId& jobid, const PrintDocumentInfo& info) {
    std::lock_guard<std::mutex> lock(mMutex);
    JobRecord* record = findRecordLocked(jobid);
    if (record == nullptr) return;
    record->documentInfo = info;
    record->hasDocumentInfo = true;
    record->info.setDocumentInfo(info);
}

bool PrintSpooler::setPrintJobState(const PrintJobId& jobid, int state,
        const std::string& error) {
    {
        std::lock_guard<std::mutex> lock(mMutex);
        JobRecord* record = findRecordLocked(jobid);
        if (record == nullptr) return false;
        const int32_t oldState = record->info.getState();
        if (oldState == PrintJobInfo::STATE_COMPLETED
                || oldState == PrintJobInfo::STATE_CANCELED) {
            return oldState == state;  // terminal states are immutable
        }
        record->info.setState(state);
        record->error = error;
        record->info.setStatus(error);  // the fail/block reason is the status
    }
    notifyJobStateChanged();
    return true;
}

PrintJobInfo PrintSpooler::getPrintJobInfo(const PrintJobId& jobid) {
    std::lock_guard<std::mutex> lock(mMutex);
    JobRecord* record = findRecordLocked(jobid);
    return (record != nullptr) ? record->info : PrintJobInfo();
}

std::vector<PrintJobInfo> PrintSpooler::getPrintJobInfos() {
    // The service-side view: active jobs only; the callers filter final
    // states themselves too (PrintService::getActivePrintJobs).
    std::vector<PrintJobInfo> infos;
    {
        std::lock_guard<std::mutex> lock(mMutex);
        for (const std::unique_ptr<JobRecord>& record : mRecords) {
            const int32_t state = record->info.getState();
            if (state == PrintJobInfo::STATE_COMPLETED
                    || state == PrintJobInfo::STATE_CANCELED) {
                continue;
            }
            infos.push_back(record->info);
        }
    }
    return infos;
}

bool PrintSpooler::setPrintJobTag(const PrintJobId& jobid, const std::string& tag) {
    std::lock_guard<std::mutex> lock(mMutex);
    JobRecord* record = findRecordLocked(jobid);
    if (record == nullptr) return false;
    record->info.setTag(tag);
    return true;
}

void PrintSpooler::setPrintJobProgress(const PrintJobId& jobid, float progress) {
    std::lock_guard<std::mutex> lock(mMutex);
    JobRecord* record = findRecordLocked(jobid);
    if (record != nullptr) {
        record->info.setProgress(progress);
    }
}

void PrintSpooler::setPrintJobStatus(const PrintJobId& jobid, const std::string& status) {
    std::lock_guard<std::mutex> lock(mMutex);
    JobRecord* record = findRecordLocked(jobid);
    if (record != nullptr) {
        record->info.setStatus(status);
    }
}

int PrintSpooler::openDocumentFd(const PrintJobId& jobid) {
    std::lock_guard<std::mutex> lock(mMutex);
    JobRecord* record = findRecordLocked(jobid);
    if (record == nullptr || record->documentPath.empty()) return -1;
    if (record->documentFd != -1) return record->documentFd;
    record->documentFd = ::open(record->documentPath.c_str(), O_RDONLY);
    if (record->documentFd < 0) {
        LOGE("PrintSpooler: cannot open spooled document %s (%s)",
                record->documentPath.c_str(), strerror(errno));
        record->documentFd = -1;
    }
    return record->documentFd;
}

void PrintSpooler::closeDocumentFd(int fd) {
    if (fd < 0) return;
    std::lock_guard<std::mutex> lock(mMutex);
    for (std::unique_ptr<JobRecord>& record : mRecords) {
        if (record->documentFd == fd) {
            record->documentFd = -1;
            break;
        }
    }
    ::close(fd);
}

std::string PrintSpooler::getDocumentPath(const PrintJobId& jobid) {
    std::lock_guard<std::mutex> lock(mMutex);
    JobRecord* record = findRecordLocked(jobid);
    return (record != nullptr) ? record->documentPath : std::string();
}

void PrintSpooler::onPrintersAdded(const std::vector<PrinterInfo>& printers) {
    mPrintManager.dispatchPrintersAdded(printers);
}

void PrintSpooler::onPrintersRemoved(const std::vector<PrinterId>& printerIds) {
    mPrintManager.dispatchPrintersRemoved(printerIds);
}

void PrintSpooler::dispatchQueuedJobs(printservice::PrintService* service) {
    std::vector<JobRecord*> candidates;
    {
        std::lock_guard<std::mutex> lock(mMutex);
        for (std::unique_ptr<JobRecord>& record : mRecords) {
            if (record->info.getState() != PrintJobInfo::STATE_QUEUED) continue;
            if (record->documentPath.empty()) continue;  // not spooled yet
            bool dispatched = false;
            for (printservice::PrintService* known : record->dispatchedServices) {
                if (known == service) {
                    dispatched = true;
                    break;
                }
            }
            if (!dispatched) candidates.push_back(record.get());
        }
    }
    for (JobRecord* record : candidates) {
        PrintJobInfo info;
        {
            std::lock_guard<std::mutex> lock(mMutex);
            info = record->info;
        }
        // PrintService.MyHandler MSG_ON_PRINTJOB_QUEUED: the framework base
        // class builds the service-side PrintJob from (service, info, client).
        printservice::PrintJob job(service, info, this);
        service->onPrintJobQueued(job);
        std::lock_guard<std::mutex> lock(mMutex);
        record->dispatchedServices.push_back(service);
    }
}

void PrintSpooler::forgetService(printservice::PrintService* service) {
    std::lock_guard<std::mutex> lock(mMutex);
    for (std::unique_ptr<JobRecord>& record : mRecords) {
        for (size_t i = 0; i < record->dispatchedServices.size(); i++) {
            if (record->dispatchedServices[i] == service) {
                record->dispatchedServices.erase(record->dispatchedServices.begin() + i);
                break;
            }
        }
    }
}

void PrintSpooler::notifyJobStateChanged() {
    mPrintManager.notifyPrintJobStateChanged();
}

void PrintSpooler::workerLoop() {
    while (true) {
        PrintJobId jobid;
        {
            std::unique_lock<std::mutex> lock(mMutex);
            mJobAvailable.wait(lock, [this] { return mQuit || !mQueue.empty(); });
            if (mQueue.empty()) return;  // woken by shutdown
            jobid = mQueue.front();
            mQueue.erase(mQueue.begin());
        }
        processJob(jobid);
    }
}

void PrintSpooler::processJob(const PrintJobId& jobid) {
    PrintDocumentAdapter* adapter = nullptr;
    PrintAttributes newAttributes;
    std::string documentPath;
    {
        std::lock_guard<std::mutex> lock(mMutex);
        JobRecord* record = findRecordLocked(jobid);
        if (record == nullptr) return;
        const int32_t state = record->info.getState();
        if (record->adapter == nullptr
                || state == PrintJobInfo::STATE_CANCELED
                || state == PrintJobInfo::STATE_COMPLETED) {
            return;
        }
        adapter = record->adapter;
        const PrintAttributes* attributes = record->info.getAttributes();
        newAttributes = (attributes != nullptr) ? *attributes : PrintAttributes();
        documentPath = mJobsDir + "/job_" + std::to_string(record->fileNo) + ".pdf";
        record->documentPath = documentPath;
    }

    // Phase 1: onStart() on the caller/main thread; wait for its return
    // (PrintDocumentAdapterDelegate MSG_ON_START).
    {
        auto done = std::make_shared<std::promise<void>>();
        std::future<void> finished = done->get_future();
        mPrintManager.postToDispatcher([adapter, done] {
            adapter->onStart();
            done->set_value();
        });
        finished.wait();
    }

    // Phase 2: onLayout(). First layout starts from empty old attributes
    // (upstream: the print UI's initial pass has old == new == defaults).
    PrintAttributes oldAttributes;
    os::CancellationSignal layoutSignal;
    {
        std::lock_guard<std::mutex> lock(mMutex);
        JobRecord* record = findRecordLocked(jobid);
        if (record != nullptr) record->activeSignal = &layoutSignal;
    }
    auto layoutDone = std::make_shared<Once<LayoutResult>>();
    std::future<LayoutResult> layoutFinished = layoutDone->getFuture();
    mPrintManager.postToDispatcher([adapter, &oldAttributes, &newAttributes,
            &layoutSignal, layoutDone] {
        PrintDocumentAdapter::LayoutResultCallback callback;
        callback.onLayoutFinished = [layoutDone](const PrintDocumentInfo& info, bool changed) {
            LayoutResult result;
            result.kind = LayoutResult::kFinished;
            result.info = info;
            result.changed = changed;
            layoutDone->set(std::move(result));
        };
        callback.onLayoutFailed = [layoutDone](const std::string& error) {
            LayoutResult result;
            result.kind = LayoutResult::kFailed;
            result.error = error;
            layoutDone->set(std::move(result));
        };
        callback.onLayoutCancelled = [layoutDone] {
            LayoutResult result;
            result.kind = LayoutResult::kCancelled;
            layoutDone->set(std::move(result));
        };
        adapter->onLayout(oldAttributes, newAttributes, layoutSignal, callback, nullptr);
    });
    const LayoutResult layoutResult = layoutFinished.get();
    {
        std::lock_guard<std::mutex> lock(mMutex);
        JobRecord* record = findRecordLocked(jobid);
        if (record != nullptr) record->activeSignal = nullptr;
    }
    if (layoutResult.kind == LayoutResult::kCancelled) {
        // The cancel path already moved the job to CANCELED.
        JobRecord* record = nullptr;
        {
            std::lock_guard<std::mutex> lock(mMutex);
            record = findRecordLocked(jobid);
        }
        if (record != nullptr) finishAdapter(*record);
        return;
    }
    if (layoutResult.kind == LayoutResult::kFailed) {
        setPrintJobState(jobid, PrintJobInfo::STATE_FAILED, layoutResult.error);
        JobRecord* record = nullptr;
        {
            std::lock_guard<std::mutex> lock(mMutex);
            record = findRecordLocked(jobid);
        }
        if (record != nullptr) finishAdapter(*record);
        return;
    }
    setDocumentInfo(jobid, layoutResult.info);

    // Phase 3: onWrite(ALL_PAGES) into the spool file. The worker-local
    // ParcelFileDescriptor owns the write fd (upstream: the spooler passes a
    // pipe/file fd over binder and closes it when the write result lands);
    // its destruction closes it, the MyWriteResultCallback.destroy() analog.
    const int fd = ::open(documentPath.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) {
        LOGE("PrintSpooler: cannot create spool file %s (%s)", documentPath.c_str(),
                strerror(errno));
        setPrintJobState(jobid, PrintJobInfo::STATE_FAILED, "Cannot create spool file");
        JobRecord* record = nullptr;
        {
            std::lock_guard<std::mutex> lock(mMutex);
            record = findRecordLocked(jobid);
        }
        if (record != nullptr) finishAdapter(*record);
        return;
    }
    os::ParcelFileDescriptor destination(fd);
    os::CancellationSignal writeSignal;
    {
        std::lock_guard<std::mutex> lock(mMutex);
        JobRecord* record = findRecordLocked(jobid);
        if (record != nullptr) record->activeSignal = &writeSignal;
    }
    std::vector<PageRange> allPages;
    allPages.push_back(PageRange::ALL_PAGES);
    auto writeDone = std::make_shared<Once<WriteResult>>();
    std::future<WriteResult> writeFinished = writeDone->getFuture();
    mPrintManager.postToDispatcher([adapter, &allPages, &destination, &writeSignal,
            writeDone] {
        PrintDocumentAdapter::WriteResultCallback callback;
        callback.onWriteFinished = [writeDone](const std::vector<PageRange>&) {
            WriteResult result;
            result.kind = WriteResult::kFinished;
            writeDone->set(std::move(result));
        };
        callback.onWriteFailed = [writeDone](const std::string& error) {
            WriteResult result;
            result.kind = WriteResult::kFailed;
            result.error = error;
            writeDone->set(std::move(result));
        };
        callback.onWriteCancelled = [writeDone] {
            WriteResult result;
            result.kind = WriteResult::kCancelled;
            writeDone->set(std::move(result));
        };
        adapter->onWrite(allPages, destination, writeSignal, callback);
    });
    const WriteResult writeResult = writeFinished.get();
    {
        std::lock_guard<std::mutex> lock(mMutex);
        JobRecord* record = findRecordLocked(jobid);
        if (record != nullptr) record->activeSignal = nullptr;
    }

    if (writeResult.kind == WriteResult::kCancelled) {
        JobRecord* record = nullptr;
        {
            std::lock_guard<std::mutex> lock(mMutex);
            record = findRecordLocked(jobid);
        }
        if (record != nullptr) finishAdapter(*record);
        return;
    }
    if (writeResult.kind == WriteResult::kFailed) {
        setPrintJobState(jobid, PrintJobInfo::STATE_FAILED, writeResult.error);
        JobRecord* record = nullptr;
        {
            std::lock_guard<std::mutex> lock(mMutex);
            record = findRecordLocked(jobid);
        }
        if (record != nullptr) finishAdapter(*record);
        return;
    }

    // Spooled: finish the adapter (onFinish is always the last adapter call),
    // mark the job queued, then hand it to every registered service.
    JobRecord* record = nullptr;
    {
        std::lock_guard<std::mutex> lock(mMutex);
        record = findRecordLocked(jobid);
    }
    if (record == nullptr) return;
    finishAdapter(*record);
    setPrintJobState(jobid, PrintJobInfo::STATE_QUEUED, "");
    dispatchToServices(*record);
}

void PrintSpooler::finishAdapter(JobRecord& record) {
    PrintDocumentAdapter* adapter = nullptr;
    {
        std::lock_guard<std::mutex> lock(mMutex);
        adapter = record.adapter;
        record.adapter = nullptr;
        record.activeSignal = nullptr;
    }
    if (adapter != nullptr) {
        // MyHandler.MSG_ON_FINISH — fire and forget; the app owns the adapter
        // and may dispose of it once onFinish returns.
        mPrintManager.postToDispatcher([adapter] { adapter->onFinish(); });
    }
}

void PrintSpooler::dispatchToServices(JobRecord& record) {
    PrintJobInfo info;
    {
        std::lock_guard<std::mutex> lock(mMutex);
        if (record.info.getState() != PrintJobInfo::STATE_QUEUED) return;  // raced away
        info = record.info;
    }
    const std::vector<printservice::PrintService*> services = mPrintManager.getPrintServices();
    for (printservice::PrintService* service : services) {
        // PrintService.MyHandler MSG_ON_PRINTJOB_QUEUED: the framework base
        // class builds the service-side PrintJob from (service, info, client).
        printservice::PrintJob job(service, info, this);
        service->onPrintJobQueued(job);
        std::lock_guard<std::mutex> lock(mMutex);
        record.dispatchedServices.push_back(service);
    }
}

void PrintSpooler::requestCancelPrintJob(const PrintJobId& jobid) {
    PrintJobInfo info;
    std::vector<printservice::PrintService*> targets;
    {
        std::lock_guard<std::mutex> lock(mMutex);
        JobRecord* record = findRecordLocked(jobid);
        if (record == nullptr) return;
        info = record->info;
        const int32_t state = info.getState();
        if (state == PrintJobInfo::STATE_COMPLETED
                || state == PrintJobInfo::STATE_CANCELED) {
            return;
        }
        // Abort an in-flight layout/write: a well-behaved adapter observes
        // the signal and reports the cancelled result.
        if (record->activeSignal != nullptr) record->activeSignal->cancel();
        targets = record->dispatchedServices;
    }
    if (!targets.empty()) {
        // PrintManagerService.cancelPrintJob: the owning services get
        // onRequestCancelPrintJob and call job.cancel() back through the
        // client mutator.
        for (printservice::PrintService* service : targets) {
            printservice::PrintJob job(service, info, this);
            service->onRequestCancelPrintJob(job);
        }
    } else {
        setPrintJobState(jobid, PrintJobInfo::STATE_CANCELED, "");
    }
}

void PrintSpooler::requestRestartPrintJob(const PrintJobId& jobid) {
    JobRecord* record = nullptr;
    {
        std::lock_guard<std::mutex> lock(mMutex);
        record = findRecordLocked(jobid);
        if (record == nullptr) return;
        if (record->info.getState() != PrintJobInfo::STATE_FAILED) return;
        if (record->documentPath.empty()) {
            // Failed before the document was spooled (layout/write error):
            // nothing to re-dispatch and the adapter is already finished, so
            // the job cannot be restarted in-process (upstream re-runs the
            // adapter from the still-connected print UI; CDROID has none).
            LOGW("PrintSpooler: cannot restart job without a spooled document");
            return;
        }
        record->info.setState(PrintJobInfo::STATE_QUEUED);
    }
    notifyJobStateChanged();
    dispatchToServices(*record);
}

} // namespace print
} // namespace cdroid
