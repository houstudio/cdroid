/* Port of com.android.bips.discovery.NsdResolveQueue. */
#include <bips/discovery/nsdresolvequeue.h>

#include <chrono>

#include <bips/builtinprintservice.h>
#include <porting/cdlog.h>

namespace cdroid {
namespace bips {

NsdResolveQueue::NsdResolveQueue(BuiltInPrintService* printService)
    : mPrintService(printService)
{
}

cdroid::net::nsd::NsdManager& NsdResolveQueue::getNsdManager() {
    // CDROID seam: upstream gets this from Context.getSystemService; the
    // landed port exposes the process singleton (the same way the wifi
    // stack's managers do).
    return cdroid::net::nsd::NsdManager::getInstance();
}

std::shared_ptr<NsdResolveQueue::NsdResolveRequest> NsdResolveQueue::resolve(
        const cdroid::net::nsd::NsdServiceInfo& serviceInfo, Listener listener) {
    std::shared_ptr<NsdResolveRequest> request(
            new NsdResolveRequest(this, serviceInfo, std::move(listener)));
    mResolveRequests.push_back(request);
    if (mResolveRequests.size() == 1) {
        resolveNextRequest();
    }
    return request;
}

void NsdResolveQueue::resolveNextRequest() {
    if (!mResolveRequests.empty()) {
        mResolveRequests.front()->start();
    }
}

void NsdResolveQueue::popFront() {
    if (!mResolveRequests.empty()) {
        mResolveRequests.erase(mResolveRequests.begin());
    }
    resolveNextRequest();
}

NsdResolveQueue::NsdResolveRequest::NsdResolveRequest(NsdResolveQueue* queue,
        cdroid::net::nsd::NsdServiceInfo serviceInfo, Listener listener)
    : mQueue(queue)
    , mServiceInfo(std::move(serviceInfo))
    , mListener(std::move(listener))
{
}

NsdResolveQueue::NsdResolveRequest::~NsdResolveRequest() = default;

void NsdResolveQueue::NsdResolveRequest::start() {
    mStarted = true;

    // Keep the request alive until the (fire-once) completion surfaces on
    // the bips dispatcher thread (upstream: the queue owns the request).
    std::shared_ptr<NsdResolveRequest> self = shared_from_this();
    NsdResolveQueue* queue = mQueue;
    const std::shared_ptr<std::atomic<bool>> serviceAlive =
            queue->mPrintService->getAliveToken();
    cdroid::net::nsd::NsdManager& nsdManager = getNsdManager();
    nsdManager.resolveService(mServiceInfo,
            cdroid::net::nsd::NsdManager::ResolveListener{
                [self, queue, serviceAlive](const cdroid::net::nsd::NsdServiceInfo& info,
                        int errorCode) {
                    if (!serviceAlive->load()) {
                        return; // The service died; post() itself would be a UAF
                    }
                    // The token check runs INSIDE the posted body: the body
                    // touches queue- and service-owned state, which may die
                    // while it sits in the dispatcher queue.
                    queue->mPrintService->post(
                            [self, queue, serviceAlive, info, errorCode] {
                                if (!serviceAlive->load()) {
                                    return; // Marshalled past teardown; drop
                                }
                                if (self->mListener.onResolveFailed) {
                                    self->mListener.onResolveFailed(info, errorCode);
                                }
                                queue->popFront();
                            });
                },
                [self, queue, serviceAlive](const cdroid::net::nsd::NsdServiceInfo& info) {
                    if (!serviceAlive->load()) {
                        return; // The service died; post() itself would be a UAF
                    }
                    queue->mPrintService->post([self, queue, serviceAlive, info] {
                        if (!serviceAlive->load()) {
                            return; // Marshalled past teardown; drop
                        }
                        if (self->mListener.onServiceResolved) {
                            self->mListener.onServiceResolved(info);
                        }
                        queue->popFront();
                    });
                },
                nullptr, nullptr});
}

void NsdResolveQueue::NsdResolveRequest::cancel() {
    // Note: resolve requests can only be cancelled if they have not yet begun
    if (!mQueue->mResolveRequests.empty() && mQueue->mResolveRequests.front().get() != this) {
        for (auto it = mQueue->mResolveRequests.begin(); it != mQueue->mResolveRequests.end();
                ++it) {
            if (it->get() == this) {
                mCancelled = true;
                mQueue->mResolveRequests.erase(it);
                return;
            }
        }
    }
}

} // namespace bips
} // namespace cdroid
