#include <print/printspooler.h>

#include <porting/cdlog.h>
#include <fileutil.h>
#include <printservice/printservice.h>

#include <atomic>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <fcntl.h>
#include <future>
#include <unistd.h>

namespace cdroid {
namespace print {

namespace {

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

/* How often the shutdown-aware adapter waits below re-check mQuit. */
const std::chrono::milliseconds kShutdownPoll(20);

/* Bounded, teardown-safe adapter-result wait (P1-7). A plain future::get()
 * can deadlock teardown: the only thread able to settle the future is the
 * dispatcher's, and ~PrintSpooler — which joins the worker — may be running
 * ON it. Polling keeps the wait interruptible; when shutdown overtakes the
 * adapter, the one-shot mailbox is failed locally (the adapter's own result
 * still wins the race if it lands first). */
template <typename T>
T waitAdapterResult(const std::function<bool()>& quitPending, std::future<T>& future,
        const std::shared_ptr<Once<T>>& mailbox, const std::function<T()>& makeShutdown) {
    while (future.wait_for(kShutdownPoll) != std::future_status::ready) {
        if (quitPending()) mailbox->set(makeShutdown());
    }
    return future.get();
}

/* Shutdown results for the two mailboxes above. */
LayoutResult shutdownLayoutResult() {
    LayoutResult result;
    result.kind = LayoutResult::kFailed;
    result.error = "PrintSpooler shutting down";
    return result;
}

WriteResult shutdownWriteResult() {
    WriteResult result;
    result.kind = WriteResult::kFailed;
    result.error = "PrintSpooler shutting down";
    return result;
}

} // namespace

PrintSpooler::PrintSpooler(PrintManager& printManager, const std::string& spoolDir)
    : mPrintManager(printManager)
    , mJobsDir(spoolDir + "/print_jobs")
    , mAlive(std::make_shared<std::atomic<bool>>(true)) {
    // mkdir -p semantics, EEXIST is fine (module-plan storage rule; the
    // shared module helper — see fileutil.h).
    makeDirectoryTree(spoolDir, 0755);
    makeDirectoryTree(mJobsDir, 0755);
    mWorker = std::thread(&PrintSpooler::workerLoop, this);
}

PrintSpooler::~PrintSpooler() {
    {
        std::lock_guard<std::mutex> lock(mMutex);
        mQuit = true;
    }
    // Drop the posted-body token BEFORE joining: every posted service entry
    // checks it first, so posts still queued at teardown skip instead of
    // touching freed spooler state. The join below cannot deadlock because
    // the worker's adapter waits are shutdown-aware (bounded polls that
    // fail their mailbox once mQuit is observed) — no in-flight future
    // needs the dispatcher to settle before the worker can exit (P1-7;
    // the dispatcher thread may be the very one running this destructor).
    mAlive->store(false);
    mJobAvailable.notify_all();
    if (mWorker.joinable()) {
        mWorker.join();
    }
}

bool PrintSpooler::isShuttingDown() {
    std::lock_guard<std::mutex> lock(mMutex);
    return mQuit;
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
    // DUP-PER-OPEN (P1-8a): every borrower gets a fresh descriptor with its
    // own file offset and owns it until it closes it (closeDocumentFd() or
    // ::close). The previous single cached fd made concurrent readers share
    // one offset, and the record-matching close double-closed on the second
    // borrower's balance call.
    const int fd = ::open(record->documentPath.c_str(), O_RDONLY);
    if (fd < 0) {
        LOGE("PrintSpooler: cannot open spooled document %s (%s)",
                record->documentPath.c_str(), strerror(errno));
    }
    return fd;
}

void PrintSpooler::closeDocumentFd(int fd) {
    // DUP-PER-OPEN: the fd belongs to the borrower; there is no spooler-side
    // fd bookkeeping to update.
    if (fd >= 0) ::close(fd);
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
    std::vector<PrintJobInfo> candidates;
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
            if (!dispatched) candidates.push_back(record->info);
        }
    }
    // P0-1: the service entry hops through the framework dispatcher — the
    // registering caller (and the spooler worker) never run service code
    // inline; the already-dispatched re-check lives inside the posted body.
    for (const PrintJobInfo& info : candidates) {
        postJobQueued(service, info);
    }
}

void PrintSpooler::postJobQueued(printservice::PrintService* service,
        const PrintJobInfo& info) {
    if (info.getId() == nullptr) return;
    const PrintJobId jobid = *info.getId();
    const std::shared_ptr<std::atomic<bool>> alive = mAlive;
    mPrintManager.postToDispatcher([this, alive, service, info, jobid] {
        // Teardown / teardown-race guards (canonical alive-token pattern).
        if (!alive->load()) return;  // spooler destroyed while queued
        if (!mPrintManager.isPrintServiceRegistered(service)) return;
        {
            std::lock_guard<std::mutex> lock(mMutex);
            JobRecord* record = findRecordLocked(jobid);
            if (record == nullptr
                    || record->info.getState() != PrintJobInfo::STATE_QUEUED) {
                return;  // raced away while the post was in flight
            }
            for (printservice::PrintService* known : record->dispatchedServices) {
                if (known == service) return;  // already dispatched
            }
        }
        // PrintService.MyHandler MSG_ON_PRINTJOB_QUEUED: the framework base
        // class builds the service-side PrintJob from (service, info, client).
        printservice::PrintJob job(service, info, this);
        service->onPrintJobQueued(job);
        {
            std::lock_guard<std::mutex> lock(mMutex);
            JobRecord* record = findRecordLocked(jobid);
            if (record != nullptr) record->dispatchedServices.push_back(service);
        }
    });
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
            if (mQuit) return;  // teardown: exit promptly, queued work is abandoned
            jobid = mQueue.front();
            mQueue.erase(mQueue.begin());
        }
        processJob(jobid);
    }
}

void PrintSpooler::processJob(const PrintJobId& jobid) {
    const std::function<bool()> quitting = [this] { return isShuttingDown(); };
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
        // record->documentPath is published only AFTER the write lands (see
        // the spooled block below): a job failing mid-write must stay
        // un-dispatchable and un-restartable — the half-written file is not
        // a document.
    }

    // Phase 1: onStart() on the caller/main thread; wait for its return
    // (PrintDocumentAdapterDelegate MSG_ON_START). A throwing adapter folds
    // into a false result (P1-6): the mailbox is always set, so the worker
    // can never block forever on an exception the dispatcher swallowed.
    {
        auto done = std::make_shared<Once<bool>>();
        std::future<bool> finished = done->getFuture();
        mPrintManager.postToDispatcher([adapter, done] {
            try {
                adapter->onStart();
                done->set(true);
            } catch (const std::exception& e) {
                LOGE("PrintSpooler: adapter onStart threw: %s", e.what());
                done->set(false);
            } catch (...) {
                LOGE("PrintSpooler: adapter onStart threw an unknown exception");
                done->set(false);
            }
        });
        if (!waitAdapterResult<bool>(quitting, finished, done, [] { return false; })) {
            setPrintJobState(jobid, PrintJobInfo::STATE_FAILED, "adapter onStart failed");
            JobRecord* record = nullptr;
            {
                std::lock_guard<std::mutex> lock(mMutex);
                record = findRecordLocked(jobid);
            }
            if (record != nullptr) finishAdapter(*record);
            return;
        }
    }

    // Phase 2: onLayout(). First layout starts from empty old attributes
    // (upstream: the print UI's initial pass has old == new == defaults).
    PrintAttributes oldAttributes;
    auto layoutSignal = std::make_shared<os::CancellationSignal>();
    {
        std::lock_guard<std::mutex> lock(mMutex);
        JobRecord* record = findRecordLocked(jobid);
        if (record != nullptr) record->activeSignal = layoutSignal;
    }
    auto layoutDone = std::make_shared<Once<LayoutResult>>();
    std::future<LayoutResult> layoutFinished = layoutDone->getFuture();
    // The attribute captures are BY VALUE: on shutdown the worker's bounded
    // wait gives up and this frame unwinds while the posted body may still
    // sit in the dispatcher queue — stack references would dangle there.
    mPrintManager.postToDispatcher([adapter, oldAttributes, newAttributes,
            layoutSignal, layoutDone]() mutable {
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
        // P1-6: a throwing adapter must neither leave the mailbox unset (the
        // worker would block forever) nor terminate the dispatch thread —
        // fold any exception into the failure result.
        try {
            adapter->onLayout(oldAttributes, newAttributes, *layoutSignal, callback,
                    nullptr);
        } catch (const std::exception& e) {
            LOGE("PrintSpooler: adapter onLayout threw: %s", e.what());
            LayoutResult result;
            result.kind = LayoutResult::kFailed;
            result.error = e.what();
            layoutDone->set(std::move(result));
        } catch (...) {
            LOGE("PrintSpooler: adapter onLayout threw an unknown exception");
            LayoutResult result;
            result.kind = LayoutResult::kFailed;
            result.error = "adapter threw during onLayout";
            layoutDone->set(std::move(result));
        }
    });
    const LayoutResult layoutResult = waitAdapterResult<LayoutResult>(quitting,
            layoutFinished, layoutDone, shutdownLayoutResult);
    {
        std::lock_guard<std::mutex> lock(mMutex);
        JobRecord* record = findRecordLocked(jobid);
        if (record != nullptr) record->activeSignal = nullptr;
    }
    if (layoutResult.kind == LayoutResult::kCancelled) {
        // Cancellation normally arrives through requestCancelPrintJob, which
        // settles the state itself; a self-inflicted cancellation (the
        // adapter reporting onLayoutCancelled unprompted) must not leave a
        // CREATED zombie: settle any not-yet-terminal job to CANCELED
        // (idempotent — terminal states are immutable below).
        setPrintJobState(jobid, PrintJobInfo::STATE_CANCELED, "");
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
    // Shared with the posted body for the same frame-outlives-post reason:
    // its (deleted-copy) fd holder must stay alive until every holder is
    // done; the fd closes when the last one goes away.
    std::shared_ptr<os::ParcelFileDescriptor> destination(
            new os::ParcelFileDescriptor(fd));
    auto writeSignal = std::make_shared<os::CancellationSignal>();
    {
        std::lock_guard<std::mutex> lock(mMutex);
        JobRecord* record = findRecordLocked(jobid);
        if (record != nullptr) record->activeSignal = writeSignal;
    }
    std::vector<PageRange> allPages;
    allPages.push_back(PageRange::ALL_PAGES);
    auto writeDone = std::make_shared<Once<WriteResult>>();
    std::future<WriteResult> writeFinished = writeDone->getFuture();
    // allPages/destination BY VALUE (see the onLayout capture note above).
    mPrintManager.postToDispatcher([adapter, allPages, destination, writeSignal,
            writeDone]() mutable {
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
        // P1-6, same as onLayout: fold a throwing adapter into the failure
        // result so the mailbox always settles.
        try {
            adapter->onWrite(allPages, *destination, *writeSignal, callback);
        } catch (const std::exception& e) {
            LOGE("PrintSpooler: adapter onWrite threw: %s", e.what());
            WriteResult result;
            result.kind = WriteResult::kFailed;
            result.error = e.what();
            writeDone->set(std::move(result));
        } catch (...) {
            LOGE("PrintSpooler: adapter onWrite threw an unknown exception");
            WriteResult result;
            result.kind = WriteResult::kFailed;
            result.error = "adapter threw during onWrite";
            writeDone->set(std::move(result));
        }
    });
    const WriteResult writeResult = waitAdapterResult<WriteResult>(quitting,
            writeFinished, writeDone, shutdownWriteResult);
    {
        std::lock_guard<std::mutex> lock(mMutex);
        JobRecord* record = findRecordLocked(jobid);
        if (record != nullptr) record->activeSignal = nullptr;
    }

    if (writeResult.kind == WriteResult::kCancelled) {
        // Same settle-to-CANCELED rule as a cancelled layout (no zombie).
        setPrintJobState(jobid, PrintJobInfo::STATE_CANCELED, "");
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
        if (record != nullptr) {
            // The write landed: only now is the spool file a document.
            record->documentPath = documentPath;
        }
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
        // and may dispose of it once onFinish returns. Exceptions are logged
        // and swallowed (P1-6): the job is already settled, there is nothing
        // left to fail.
        mPrintManager.postToDispatcher([adapter] {
            try {
                adapter->onFinish();
            } catch (const std::exception& e) {
                LOGE("PrintSpooler: adapter onFinish threw: %s", e.what());
            } catch (...) {
                LOGE("PrintSpooler: adapter onFinish threw an unknown exception");
            }
        });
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
    // P0-1: every service entry goes through the framework dispatcher —
    // this runs on the spooler worker thread, which must never run service
    // code (the bips single-threaded contract).
    for (printservice::PrintService* service : services) {
        postJobQueued(service, info);
    }
}

void PrintSpooler::requestCancelPrintJob(const PrintJobId& jobid) {
    PrintJobInfo info;
    std::vector<printservice::PrintService*> targets;
    std::shared_ptr<os::CancellationSignal> signal;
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
        // the signal and reports the cancelled result. Snapshot the SHARED
        // signal — its cancel listener must fire OUTSIDE mMutex (P1-5:
        // listeners run inline on this thread and may call back into the
        // spooler, deadlocking the non-recursive mutex), and sharing keeps
        // the object alive even if the worker's frame unwinds first.
        signal = record->activeSignal;
        targets = record->dispatchedServices;
    }
    if (signal != nullptr) signal->cancel();
    if (!targets.empty()) {
        // PrintManagerService.cancelPrintJob: the owning services get
        // onRequestCancelPrintJob — on the framework thread (P0-1), through
        // the dispatcher — and call job.cancel() back through the client
        // mutator.
        const std::shared_ptr<std::atomic<bool>> alive = mAlive;
        for (printservice::PrintService* service : targets) {
            mPrintManager.postToDispatcher([this, alive, service, info] {
                if (!alive->load()) return;  // spooler destroyed while queued
                if (!mPrintManager.isPrintServiceRegistered(service)) return;
                printservice::PrintJob job(service, info, this);
                service->onRequestCancelPrintJob(job);
            });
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
        // Upstream restart re-notifies the owning services unconditionally
        // (setPrintJobState(QUEUED) fires sendOnPrintJobQueued); the
        // postJobQueued already-dispatched dedupe must not swallow this
        // re-delivery, so the failed delivery bookkeeping is dropped.
        record->dispatchedServices.clear();
    }
    notifyJobStateChanged();
    dispatchToServices(*record);
}

} // namespace print
} // namespace cdroid
