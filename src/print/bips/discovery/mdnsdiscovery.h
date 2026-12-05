/*
 * C++ port of com.android.bips.discovery.MdnsDiscovery: search the local
 * network for devices advertising IPP print services ("_ipp._tcp").
 *
 * IPPS seam: upstream browses "_ipps._tcp" in parallel (via a second
 * MdnsDiscovery wrapped in a DelayedDiscovery inside a MultiDiscovery) and
 * upgrades print paths to ipps:// when TLS is available. This port has no
 * TLS, so kBrowseIpps disables the "_ipps._tcp" browse by default; flipping
 * it to true constructs the SCHEME_IPPS instance in BuiltInPrintService
 * (without the 150 ms DelayedDiscovery find-delay, which is not ported --
 * see the deviations note in builtinprintservice.cc).
 *
 * The WifiManager MulticastLock upstream acquired in onStart() is not
 * ported (no WifiManager link in this library; the mDNS engine manages its
 * own sockets).
 */
#ifndef __CDROID_BIPS_DISCOVERY_MDNSDISCOVERY_H__
#define __CDROID_BIPS_DISCOVERY_MDNSDISCOVERY_H__

#include <bips/discovery/discovery.h>
#include <bips/discovery/nsdresolvequeue.h>
#include <net/nsd/nsdmanager.h>
#include <net/nsd/nsdserviceinfo.h>

#include <memory>
#include <vector>

namespace cdroid {
namespace bips {

class MdnsDiscovery : public Discovery {
public:
    static constexpr const char* SCHEME_IPP = "ipp";
    static constexpr const char* SCHEME_IPPS = "ipps";

    /**
     * Browse "_ipps._tcp" as well (DISABLED: no TLS in this port; see the
     * header comment). Upstream: BuiltInPrintService always runs both.
     */
    static const bool kBrowseIpps = false;

    /**
     * @param scheme SCHEME_IPP ("_ipp._tcp") or SCHEME_IPPS ("_ipps._tcp");
     *               anything else throws like upstream.
     */
    MdnsDiscovery(BuiltInPrintService* printService, const std::string& scheme);

    /** Return a valid DiscoveredPrinter from the info, or nullptr if invalid. */
    static DiscoveredPrinter* toNetworkPrinter(const cdroid::net::nsd::NsdServiceInfo& info);

protected:
    void onStart() override;
    void onStop() override;

private:
    /**
     * Handle individual attempts to resolve (port of the inner Resolver
     * class; it removes itself from mResolvers when the attempt finishes).
     */
    class Resolver final {
    public:
        Resolver(MdnsDiscovery* discovery, const cdroid::net::nsd::NsdServiceInfo& info);
        void cancel();

    private:
        std::shared_ptr<NsdResolveQueue::NsdResolveRequest> mResolveAttempt;
    };

    std::string mServiceName;
    std::vector<std::unique_ptr<Resolver>> mResolvers;
    NsdResolveQueue* mNsdResolveQueue;
    cdroid::net::nsd::NsdManager::DiscoveryListener mServiceListener;
    bool mServiceListenerAdded = false;

    /** Resolver completion relays (upstream: the resolver removes itself). */
    void handleResolverDone(Resolver* resolver);
    void handleResolverResolved(Resolver* resolver,
            const cdroid::net::nsd::NsdServiceInfo& info);
};

} // namespace bips
} // namespace cdroid

#endif /* __CDROID_BIPS_DISCOVERY_MDNSDISCOVERY_H__ */
