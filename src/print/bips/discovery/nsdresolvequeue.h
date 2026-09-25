/*
 * C++ port of com.android.bips.discovery.NsdResolveQueue: queues Nsd
 * resolve requests to prevent multiple simultaneous requests to NsdManager.
 *
 * Deviation from upstream: the landed cdroid::net::nsd::NsdManager already
 * serializes resolves internally (one in flight at a time, Android parity),
 * so this class is a thin fidelity facade -- it dedups nothing upstream
 * didn't, but keeps the request ordering, the caller-facing cancel token
 * (NsdResolveRequest) and the marshalling of completions onto the bips
 * dispatcher (upstream: mMainHandler.post).
 */
#ifndef __CDROID_BIPS_DISCOVERY_NSDRESOLVEQUEUE_H__
#define __CDROID_BIPS_DISCOVERY_NSDRESOLVEQUEUE_H__

#include <net/nsd/nsdmanager.h>
#include <net/nsd/nsdserviceinfo.h>

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace cdroid {
namespace bips {

class BuiltInPrintService;

class NsdResolveQueue final {
public:
    /** Port of the NsdManager.ResolveListener surface bips consumes. */
    struct Listener {
        std::function<void(const cdroid::net::nsd::NsdServiceInfo&, int)> onResolveFailed;
        std::function<void(const cdroid::net::nsd::NsdServiceInfo&)> onServiceResolved;
    };

    /** Holds a request to resolve an NsdServiceInfo (cancel token). */
    class NsdResolveRequest final : public std::enable_shared_from_this<NsdResolveRequest> {
    public:
        ~NsdResolveRequest();

        /**
         * Note: resolve requests can only be cancelled if they have not
         * yet begun (same caveat as upstream).
         */
        void cancel();

    private:
        friend class NsdResolveQueue;
        NsdResolveRequest(NsdResolveQueue* queue, cdroid::net::nsd::NsdServiceInfo serviceInfo,
                Listener listener);

        void start();

        NsdResolveQueue* mQueue;
        cdroid::net::nsd::NsdServiceInfo mServiceInfo;
        Listener mListener;
        bool mStarted = false;
        bool mCancelled = false;
    };

    explicit NsdResolveQueue(BuiltInPrintService* printService);

    /** Return the NsdManager used by this queue (process singleton). */
    static cdroid::net::nsd::NsdManager& getNsdManager();

    /**
     * Resolve a serviceInfo or queue the request if there is a request
     * currently in flight.
     *
     * @param serviceInfo The service info to resolve
     * @param listener    The listener to call back once the info is resolved
     * @return the request handle (upstream returns the same object)
     */
    std::shared_ptr<NsdResolveRequest> resolve(const cdroid::net::nsd::NsdServiceInfo& serviceInfo,
            Listener listener);

private:
    void resolveNextRequest();
    /** Drop a request from the queue (completion path). */
    void popFront();

    BuiltInPrintService* mPrintService;

    /** Current set of registered service info resolve attempts. */
    std::vector<std::shared_ptr<NsdResolveRequest>> mResolveRequests;
};

} // namespace bips
} // namespace cdroid

#endif /* __CDROID_BIPS_DISCOVERY_NSDRESOLVEQUEUE_H__ */
