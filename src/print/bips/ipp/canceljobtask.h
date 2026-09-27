/*
 * C++ port of com.android.bips.ipp.CancelJobTask: a background task that
 * requests cancellation of a specific job (net::ipp::cancelJob replaces the
 * nativeCancelJob call).
 */
#ifndef __CDROID_BIPS_IPP_CANCELJOBTASK_H__
#define __CDROID_BIPS_IPP_CANCELJOBTASK_H__

#include <bips/discoveredprinter.h>
#include <net/ipp/ipphelper.h>
#include <os/asynctask.h>

#include <memory>
#include <string>

namespace cdroid {
namespace bips {

class Backend;

class CancelJobTask : public cdroid::os::AsyncTask<void*, void, void*> {
public:
    CancelJobTask(std::weak_ptr<Backend> backend, const std::string& destination, int jobId)
        : mBackend(backend)
        , mDestination(destination)
        , mJobId(jobId)
    {
    }

    void* doInBackground() override {
        std::shared_ptr<Backend> backend = mBackend.lock();
        if (backend == nullptr) {
            return nullptr;
        }

        std::string scheme;
        std::string host;
        int port = -1;
        std::string path;
        if (!DiscoveredPrinter::parseUri(mDestination, &scheme, &host, &port, &path)) {
            return nullptr;
        }
        if (port <= 0) {
            port = 631; // ippPort() default
        }

        // Success will result in a jobCallback (upstream comment). The
        // requesting user must match the name StartJobTask created the job
        // with, or RFC 8011 originator-checked printers refuse the cancel.
        cdroid::net::ipp::cancelJob(host, port, path, mJobId,
                cdroid::net::ipp::REQUESTING_USER_NAME);
        return nullptr;
    }

private:
    std::weak_ptr<Backend> mBackend;
    std::string mDestination;
    int mJobId;
};

} // namespace bips
} // namespace cdroid

#endif /* __CDROID_BIPS_IPP_CANCELJOBTASK_H__ */
