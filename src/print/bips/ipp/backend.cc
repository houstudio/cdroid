/* Port of com.android.bips.ipp.Backend (Java half; natives -> net::ipp). */
#include <bips/ipp/backend.h>

#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <vector>

#include <bips/builtinprintservice.h>
#include <bips/ipp/canceljobtask.h>
#include <bips/ipp/getcapabilitiestask.h>
#include <bips/ipp/startjobtask.h>
#include <porting/cdlog.h>

namespace cdroid {
namespace bips {

const std::string Backend::TEMP_JOB_FOLDER = "jobs";

namespace {

using cdroid::net::ipp::JOB_DONE_CANCELLED;
using cdroid::net::ipp::JOB_DONE_CORRUPT;
using cdroid::net::ipp::JOB_DONE_ERROR;
using cdroid::net::ipp::JOB_STATE_DONE;

/** The anonymous GetCapabilitiesTask subclass of Backend.getCapabilities. */
class BackendGetCapabilitiesTask final : public GetCapabilitiesTask {
public:
    BackendGetCapabilitiesTask(Backend* backend, const std::string& uri, int64_t timeout,
            bool highPriority, const Backend::CapabilitiesConsumer& consumer)
        : GetCapabilitiesTask(backend, uri, timeout, highPriority)
        , mConsumer(consumer)
    {
    }

protected:
    void onPostExecute(cdroid::net::ipp::LocalPrinterCapabilities* result) override {
        mConsumer(result);
    }

    void onCancelled(cdroid::net::ipp::LocalPrinterCapabilities* result) override {
        // Upstream drops the result of a cancelled task (GC reclaims it);
        // here the result is owned, so free it.
        delete result;
    }

private:
    Backend::CapabilitiesConsumer mConsumer;
};

/** The anonymous StartJobTask subclass of Backend.print. */
class BackendStartJobTask final : public StartJobTask {
public:
    BackendStartJobTask(BuiltInPrintService* printService, std::weak_ptr<Backend> backend,
            const std::string& destination, cdroid::printservice::PrintJob& printJob,
            const cdroid::net::ipp::LocalPrinterCapabilities& capabilities)
        : StartJobTask(printService, backend, destination, printJob, capabilities)
        , mBackend(backend)
    {
    }

protected:
    void onCancelled(int /*result*/) override {
        std::shared_ptr<Backend> backend = mBackend.lock();
        if (backend != nullptr) {
            backend->onStartTaskFinished(Backend::ERROR_CANCEL);
        }
    }

    void onPostExecute(int result) override {
        std::shared_ptr<Backend> backend = mBackend.lock();
        if (backend != nullptr) {
            backend->onStartTaskFinished(result);
        }
    }

private:
    std::weak_ptr<Backend> mBackend;
};

} // namespace

Backend::Backend(BuiltInPrintService* printService)
    : mPrintService(printService)
    , mJobsDir(printService->getDataDir() + "/" + TEMP_JOB_FOLDER)
{
}

void Backend::init() {
    // Upstream loads the wprint JNI library and runs nativeInit here; the
    // net layer self-initializes (see header comment).
}

void Backend::exit() {
    // Drop the listener so late (already-marshalled) reports cannot reach
    // a torn-down job; tasks keep themselves alive until they finish.
    mJobStatusListener = nullptr;
    mStartTask.reset();
    closeDocument();
}

std::shared_ptr<GetCapabilitiesTask> Backend::getCapabilities(const std::string& uri,
        int64_t timeout, bool highPriority, const CapabilitiesConsumer& consumer) {
    std::shared_ptr<BackendGetCapabilitiesTask> task(new BackendGetCapabilitiesTask(this,
            uri, timeout, highPriority, consumer));
    task->setEventDispatcher(mPrintService->getEventDispatcher());
    return std::static_pointer_cast<GetCapabilitiesTask>(task->execute());
}

void Backend::print(const std::string& pathUri, cdroid::printservice::PrintJob& printJob,
        const cdroid::net::ipp::LocalPrinterCapabilities& capabilities,
        const JobStatusListener& listener) {
    mJobStatusListener = listener;
    mCurrentJobStatus = JobStatus();

    // Remember the destination for explicit cancels (upstream relies on
    // the native layer's state instead).
    std::string scheme;
    std::string host;
    int port = -1;
    std::string path;
    if (DiscoveredPrinter::parseUri(pathUri, &scheme, &host, &port, &path)) {
        mDestinationHost = host;
        mDestinationPort = port > 0 ? port : 631;
        mDestinationPath = path;
    }

    std::shared_ptr<BackendStartJobTask> task(new BackendStartJobTask(mPrintService,
            shared_from_this(), pathUri, printJob, capabilities));
    task->setEventDispatcher(mPrintService->getEventDispatcher());
    mStartTask = task;
    task->execute();
}

void Backend::onStartTaskFinished(int result) {
    mStartTask = nullptr;
    if (result == ERROR_BUSY) {
        // The net layer already reported JOB_STATE_BLOCKED (busy) through
        // jobCallback and LocalPrintJob has blocked the framework job. The
        // attempt is over but the job is not: no DONE report may fire here
        // (it would fail the job) and the listener must stay armed for the
        // bounded busy retry that re-enters Backend::print.
        return;
    }
    if (result > 0) {
        mCurrentJobStatus = JobStatus::Builder(mCurrentJobStatus).setId(result).build();
    } else if (mJobStatusListener) {
        std::string jobResult = JOB_DONE_ERROR;
        if (result == ERROR_CANCEL) {
            jobResult = JOB_DONE_CANCELLED;
        } else if (result == ERROR_FILE) {
            jobResult = JOB_DONE_CORRUPT;
        }

        // If the start attempt failed and we are still listening, notify and be done
        mCurrentJobStatus = JobStatus::Builder()
                .setJobState(JOB_STATE_DONE)
                .setJobResult(jobResult)
                .build();
        mJobStatusListener(mCurrentJobStatus);
        mJobStatusListener = nullptr;
    }
}

void Backend::cancel() {
    if (mStartTask != nullptr) {
        mStartTask->cancel(true);
        // The flagged task aborts the document transfer at the next chunk,
        // which only helps while nothing was accepted yet. If the printer
        // already took the job (a device job id arrived through
        // jobCallback), kill it on the device as well -- upstream reaches
        // this through the monitor-side CancelJobTask.
        if (mCurrentJobStatus.getId() > 0) {
            cancelJob(DiscoveredPrinter::buildUri("ipp", mDestinationHost, mDestinationPort,
                        mDestinationPath),
                    mCurrentJobStatus.getId());
        }
    } else if (mCurrentJobStatus.getId() > 0) {
        // getId() > 0 rather than upstream's "!= ID_UNKNOWN": the RUNNING
        // report carries jobId 0 until the Print-Job response assigns one,
        // and a Cancel-Job with job-id 0 is meaningless.
        cancelJob(DiscoveredPrinter::buildUri("ipp", mDestinationHost, mDestinationPort,
                    mDestinationPath),
                mCurrentJobStatus.getId());
    } else {
        // Nothing to cancel in backend, ignoring
    }
}

void Backend::cancelJob(const std::string& pathUri, int jobId) {
    std::shared_ptr<CancelJobTask> task(new CancelJobTask(shared_from_this(), pathUri, jobId));
    task->setEventDispatcher(mPrintService->getEventDispatcher());
    task->execute();
}

void Backend::closeDocument() {
    deleteAllIn(mJobsDir);
}

void Backend::jobCallback(int jobId, const cdroid::net::ipp::JobCallbackParams& params) {
    // Entered from the net worker thread; marshal onto the service thread
    // (upstream: mMainHandler.post in jobCallback).
    std::weak_ptr<Backend> self = shared_from_this();
    mPrintService->post([self, jobId, params] {
        std::shared_ptr<Backend> backend = self.lock();
        if (backend != nullptr) {
            backend->handleJobCallback(jobId, params);
        }
    });
}

const std::string& Backend::getJobsDir() const {
    return mJobsDir;
}

void Backend::handleJobCallback(int /*jobId*/, const cdroid::net::ipp::JobCallbackParams& params) {
    JobStatus::Builder builder(mCurrentJobStatus);

    builder.setId(params.jobId);

    if (!params.certificate.empty()) {
        builder.setCertificate(params.certificate);
    }

    if (!params.printerState.empty()) {
        updateBlockedReasons(builder, params);
    } else if (!params.jobState.empty()) {
        builder.setJobState(params.jobState);
        if (!params.jobDoneResult.empty()) {
            builder.setJobResult(params.jobDoneResult);
        }
        updateBlockedReasons(builder, params);
    }
    mCurrentJobStatus = builder.build();

    if (mJobStatusListener) {
        mJobStatusListener(mCurrentJobStatus);
    }

    if (mCurrentJobStatus.isJobDone()) {
        // nativeEndJob analog: nothing to finalize in the net layer.
        // Reset status for the next job.
        mCurrentJobStatus = JobStatus();
        mJobStatusListener = nullptr;

        deleteAllIn(mJobsDir);
    }
}

void Backend::updateBlockedReasons(JobStatus::Builder& builder,
        const cdroid::net::ipp::JobCallbackParams& params) {
    if (!params.blockedReasons.empty()) {
        builder.clearBlockedReasons();
        for (const std::string& reason : params.blockedReasons) {
            if (!reason.empty()) {
                builder.addBlockedReason(reason);
            }
        }
    }
}

std::string Backend::getIp(const std::string& address) {
    const size_t i = address.find('/');
    return i == std::string::npos ? address : address.substr(0, i);
}

bool Backend::makeDirectory(const std::string& path) {
    if (path.empty()) {
        return false;
    }
    std::string partial;
    size_t start = 0;
    while (start < path.size()) {
        const size_t end = path.find('/', start);
        partial.append(path, start,
                (end == std::string::npos ? path.size() : end) - start);
        if (!partial.empty()) {
            if (::mkdir(partial.c_str(), 0770) != 0 && errno != EEXIST) {
                return false;
            }
        }
        if (end == std::string::npos) {
            break;
        }
        partial.push_back('/');
        start = end + 1;
    }
    return true;
}

bool Backend::copyFdToFile(int fd, const std::string& path) {
    if (fd < 0) {
        return false;
    }
    std::FILE* out = std::fopen(path.c_str(), "wb");
    if (out == nullptr) {
        return false;
    }
    char buffer[8192];
    bool ok = true;
    for (;;) {
        const ssize_t n = ::read(fd, buffer, sizeof(buffer));
        if (n < 0) {
            ok = false;
            break;
        }
        if (n == 0) {
            break;
        }
        if (std::fwrite(buffer, 1, static_cast<size_t>(n), out)
                != static_cast<size_t>(n)) {
            ok = false;
            break;
        }
    }
    std::fclose(out);
    return ok;
}

void Backend::deleteAllIn(const std::string& dir) {
    DIR* directory = ::opendir(dir.c_str());
    if (directory == nullptr) {
        return;
    }
    struct dirent* entry;
    while ((entry = ::readdir(directory)) != nullptr) {
        if (std::strcmp(entry->d_name, ".") == 0
                || std::strcmp(entry->d_name, "..") == 0) {
            continue;
        }
        const std::string child = dir + "/" + entry->d_name;
        struct stat st;
        if (::stat(child.c_str(), &st) == 0 && S_ISDIR(st.st_mode)) {
            deleteAllIn(child);
            ::rmdir(child.c_str());
        } else {
            ::unlink(child.c_str());
        }
    }
    ::closedir(directory);
}

} // namespace bips
} // namespace cdroid
