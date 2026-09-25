/* Port of com.android.bips.ipp.CapabilitiesCache. */
#include <bips/ipp/capabilitiescache.h>

#include <bips/builtinprintservice.h>
#include <bips/ipp/backend.h>
#include <bips/ipp/getcapabilitiestask.h>
#include <porting/cdlog.h>

namespace cdroid {
namespace bips {

CapabilitiesCache::CapabilitiesCache(BuiltInPrintService* service, Backend* backend,
        int maxConcurrent)
    : mMaxConcurrent(maxConcurrent)
    , mService(service)
    , mBackend(backend)
{
}

CapabilitiesCache::~CapabilitiesCache() {
    close();
}

std::shared_ptr<CapabilitiesCache::RequestHandle> CapabilitiesCache::request(
        const DiscoveredPrinter& printer, bool highPriority, CapabilitiesCallback callback) {
    std::shared_ptr<RequestHandle> handle(new RequestHandle());
    handle->callback = std::move(callback);

    const cdroid::net::ipp::LocalPrinterCapabilities* cached = get(printer);
    if (cached != nullptr) {
        // Full data already available: hand a copy to the callback through
        // the module dispatcher (upstream calls it inline; the no-inline
        // rule wins here).
        CapabilitiesCache* cache = this;
        const cdroid::net::ipp::LocalPrinterCapabilities copy = *cached;
        std::shared_ptr<RequestHandle> heldHandle = handle;
        // The cache dies with the service (unique_ptr member); the token is
        // cleared in ~BuiltInPrintService before member destruction, so
        // checking it INSIDE the posted body proves `cache` is still alive
        // when the body surfaces (it may sit in the queue across teardown).
        const std::shared_ptr<std::atomic<bool>> serviceAlive =
                mService->getAliveToken();
        mService->post([cache, heldHandle, copy, serviceAlive] {
            if (!serviceAlive->load() || cache->mIsStopped || heldHandle->cancelled
                    || !heldHandle->callback) {
                return;
            }
            heldHandle->callback(new cdroid::net::ipp::LocalPrinterCapabilities(copy));
        });
        return handle;
    }

    // Create a new request with timeout based on priority
    std::shared_ptr<Request>& request = mRequests[printer.getPath()];
    if (!request) {
        request.reset(new Request(printer,
                highPriority ? SECOND_PASS_TIMEOUT : FIRST_PASS_TIMEOUT));
    }

    if (highPriority) {
        request->mHighPriority = true;
    }

    request->mCallbacks.push_back(handle);

    startNextRequest();
    return handle;
}

const cdroid::net::ipp::LocalPrinterCapabilities* CapabilitiesCache::get(
        const DiscoveredPrinter& printer) const {
    // const LRU: lookup without reordering (mutation happens on the
    // service thread only; touch() is applied by the mutating paths).
    auto it = mCacheIndex.find(printer.getPath());
    if (it == mCacheIndex.end()) {
        return nullptr;
    }
    return &it->second->second;
}

void CapabilitiesCache::remove(const std::string& printerPath) {
    auto it = mCacheIndex.find(printerPath);
    if (it != mCacheIndex.end()) {
        mCache.erase(it->second);
        mCacheIndex.erase(it);
    }
}

void CapabilitiesCache::cancel(const std::shared_ptr<RequestHandle>& handle) {
    if (!handle) {
        return;
    }
    handle->cancelled = true;
    handle->callback = nullptr;

    std::vector<std::string> toDrop;
    for (const auto& entry : mRequests) {
        Request& request = *entry.second;
        auto it = std::find(request.mCallbacks.begin(), request.mCallbacks.end(), handle);
        if (it != request.mCallbacks.end()) {
            request.mCallbacks.erase(it);
        }
        if (request.mCallbacks.empty()) {
            toDrop.push_back(entry.first);
            request.cancelQuery();
        }
    }
    for (const std::string& key : toDrop) {
        mRequests.erase(key);
    }
}

void CapabilitiesCache::close() {
    mIsStopped = true;
    for (auto& entry : mRequests) {
        entry.second->cancelQuery();
    }
    mRequests.clear();
}

void CapabilitiesCache::startNextRequest() {
    Request* request = getNextRequest();
    if (request == nullptr) {
        return;
    }

    request->start(this);
}

CapabilitiesCache::Request* CapabilitiesCache::getNextRequest() {
    Request* found = nullptr;
    int total = 0;
    for (auto& entry : mRequests) {
        Request* request = entry.second.get();
        if (request->mQuery) {
            total++;
        } else if (found == nullptr || (!found->mHighPriority && request->mHighPriority)
                || (found->mHighPriority == request->mHighPriority
                        && request->mTimeout < found->mTimeout)) {
            // First valid or higher priority request
            found = request;
        }
    }

    if (total >= mMaxConcurrent) {
        return nullptr;
    }

    return found;
}

void CapabilitiesCache::Request::start(CapabilitiesCache* cache) {
    CapabilitiesCache* owner = cache;
    std::weak_ptr<Request> self = shared_from_this();
    mQuery = owner->mBackend->getCapabilities(mPrinter.getPath(), mTimeout, mHighPriority,
            [owner, self](cdroid::net::ipp::LocalPrinterCapabilities* capabilities) {
                std::shared_ptr<Request> request = self.lock();
                if (request != nullptr) {
                    owner->onRequestComplete(request, capabilities);
                } else {
                    delete capabilities;
                }
            });
}

void CapabilitiesCache::Request::cancelQuery() {
    if (mQuery) {
        mQuery->forceCancel();
        mQuery = nullptr;
    }
}

void CapabilitiesCache::onRequestComplete(const std::shared_ptr<Request>& request,
        cdroid::net::ipp::LocalPrinterCapabilities* capabilities) {
    std::unique_ptr<cdroid::net::ipp::LocalPrinterCapabilities> owned(capabilities);

    if (mIsStopped) {
        return;
    }
    const DiscoveredPrinter printer = request->mPrinter;
    mRequests.erase(printer.getPath());

    // Grab uuid from capabilities if possible
    if (owned != nullptr) {
        if (!printer.getUuid().empty() && printer.getUuid() != owned->uuid) {
            LOGW("CapabilitiesCache: UUID mismatch for %s; rejecting capabilities",
                    printer.toString().c_str());
            owned.reset();
        }
    }

    if (owned == nullptr) {
        if (request->mTimeout == FIRST_PASS_TIMEOUT) {
            // Printer did not respond quickly, try again in the slow lane
            request->mTimeout = SECOND_PASS_TIMEOUT;
            request->mQuery = nullptr;
            mRequests[printer.getPath()] = request;
            startNextRequest();
            return;
        }
        remove(printer.getUri());
    } else {
        touch(printer.getPath());
        mCache.push_back(std::make_pair(printer.getPath(), *owned));
        mCacheIndex[printer.getPath()] = std::prev(mCache.end());
        while (static_cast<int>(mCache.size()) > CACHE_SIZE) {
            mCacheIndex.erase(mCache.front().first);
            mCache.pop_front();
        }
    }

    // Fan out (a copy per callback; each owns its pointer). The consumers
    // run inline on this thread and re-enter the cache (LocalPrinter ->
    // session -> handlePrinter -> request()/cancel(); LocalPrintJob ->
    // finish() -> cancel()), so iterate a snapshot and drain the request's
    // list first: a re-entrant cancel() must not be able to mutate the very
    // vector being iterated, and close() during the fan-out must stop the
    // dispensing.
    std::vector<std::shared_ptr<RequestHandle>> callbacks;
    callbacks.swap(request->mCallbacks);
    for (const std::shared_ptr<RequestHandle>& callback : callbacks) {
        if (mIsStopped || callback->cancelled || !callback->callback) {
            continue;
        }
        callback->callback(
                owned != nullptr
                        ? new cdroid::net::ipp::LocalPrinterCapabilities(*owned)
                        : nullptr);
    }
    startNextRequest();
}

void CapabilitiesCache::touch(const std::string& pathUri) {
    auto it = mCacheIndex.find(pathUri);
    if (it == mCacheIndex.end()) {
        return;
    }
    mCache.splice(mCache.end(), mCache, it->second);
    it->second = std::prev(mCache.end());
}

} // namespace bips
} // namespace cdroid
