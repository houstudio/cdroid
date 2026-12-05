/*
 * C++ port of com.android.bips.ipp.CapabilitiesCache: a cache of printer
 * paths to printer capabilities, with the ability to fetch them on cache
 * misses. close() must be called when use is complete.
 *
 * Deviations from upstream:
 *  - The Java OnLocalPrinterCapabilities interface becomes a std::function
 *    plus an opaque RequestHandle: C++ std::function has no identity, so
 *    the handle doubles as the cancel token (upstream: cancel(listener)
 *    matches the listener object). Callers whose lifetime may end before
 *    the request completes cancel their handle in their destructor; a
 *    handle cancelled before delivery is never invoked.
 *  - The WifiMonitor / P2P BroadcastMonitor eviction hooks are not ported
 *    (no wifi stack link); callers evict through remove()/printerLost as
 *    LocalDiscoverySession does.
 *  - Persistence (upstream never persists this cache either) is a no-op;
 *    the TTL the module plan mentions is likewise deferred -- entries live
 *    until evicted by LRU capacity or remove().
 *
 * Threading: like upstream, all entry points and completions run on the
 * service thread (the GetCapabilitiesTask completions arrive through the
 * module EventDispatcher); no internal locking.
 */
#ifndef __CDROID_BIPS_IPP_CAPABILITIESCACHE_H__
#define __CDROID_BIPS_IPP_CAPABILITIESCACHE_H__

#include <bips/discoveredprinter.h>
#include <net/ipp/localprintercapabilities.h>

#include <functional>
#include <list>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace cdroid {
namespace bips {

class BuiltInPrintService;
class Backend;
class GetCapabilitiesTask;

class CapabilitiesCache final {
public:
    /** Maximum number of capability queries to perform at any one time. */
    static const int DEFAULT_MAX_CONCURRENT = 3;

    /** Callback for receiving capabilities; nullptr = the attempt failed.
     *  A non-null pointee is owned by the callee (delete after use). */
    using CapabilitiesCallback = std::function<void(cdroid::net::ipp::LocalPrinterCapabilities*)>;

    /** Opaque handle of one registration (the cancel token). */
    struct RequestHandle {
        CapabilitiesCallback callback;
        bool cancelled = false;
    };

    /**
     * @param maxConcurrent Maximum number of capabilities requests to make
     *        at any one time
     */
    CapabilitiesCache(BuiltInPrintService* service, Backend* backend, int maxConcurrent);

    ~CapabilitiesCache();

    /**
     * Query capabilities and return full results to the callback. A full
     * result is suitable for printing. If full data is already available
     * it will be returned to the callback immediately (through the module
     * dispatcher, keeping the no-inline-callbacks rule).
     *
     * @param highPriority if true, perform this query before others
     * @param callback listener to receive capabilities; receives nullptr
     *                 if the attempt fails
     * @return handle for cancel(); may be dropped by fire-and-forget users
     */
    std::shared_ptr<RequestHandle> request(const DiscoveredPrinter& printer, bool highPriority,
            CapabilitiesCallback callback);

    /** Returns capabilities for the specified printer, or nullptr. */
    const cdroid::net::ipp::LocalPrinterCapabilities* get(const DiscoveredPrinter& printer) const;

    /** Remove capabilities corresponding to a printer path. */
    void remove(const std::string& printerPath);

    /** Cancel an outstanding attempt to get capabilities for this handle. */
    void cancel(const std::shared_ptr<RequestHandle>& handle);

    /** Stop all querying and notification (upstream close()). */
    void close();

private:
    /** Holds an outstanding capabilities request. */
    struct Request : public std::enable_shared_from_this<Request> {
        explicit Request(const DiscoveredPrinter& printer, int64_t timeout)
            : mPrinter(printer)
            , mTimeout(timeout)
        {
        }

        void start(CapabilitiesCache* cache);
        void cancelQuery();

        DiscoveredPrinter mPrinter;
        std::vector<std::shared_ptr<RequestHandle>> mCallbacks;
        std::shared_ptr<GetCapabilitiesTask> mQuery;
        bool mHighPriority = false;
        int64_t mTimeout;
    };

    /** Look for the next query and launch it. */
    void startNextRequest();

    /** Return the next request if it is appropriate to perform one. */
    Request* getNextRequest();

    /** Request completion (upstream Request.accept). */
    void onRequestComplete(const std::shared_ptr<Request>& request,
            cdroid::net::ipp::LocalPrinterCapabilities* capabilities);

    /** LRU access: move key to most-recently-used. */
    void touch(const std::string& pathUri);

    // Maximum number of printers expected on a single network
    static const int CACHE_SIZE = 100;

    // Maximum time per retry before giving up on first pass
    static const int64_t FIRST_PASS_TIMEOUT = 500;

    // Maximum time per retry before giving up on second pass; must differ
    // from FIRST_PASS_TIMEOUT.
    static const int64_t SECOND_PASS_TIMEOUT = 8000;

    int mMaxConcurrent;
    BuiltInPrintService* mService;
    Backend* mBackend;
    bool mIsStopped = false;

    /* LRU of printer path uri -> capabilities (upstream: LruCache<Uri, ...>) */
    std::list<std::pair<std::string, cdroid::net::ipp::LocalPrinterCapabilities>> mCache;
    std::unordered_map<std::string,
            std::list<std::pair<std::string,
                    cdroid::net::ipp::LocalPrinterCapabilities>>::iterator> mCacheIndex;

    /* Outstanding requests based on printer path */
    std::unordered_map<std::string, std::shared_ptr<Request>> mRequests;
};

} // namespace bips
} // namespace cdroid

#endif /* __CDROID_BIPS_IPP_CAPABILITIESCACHE_H__ */
