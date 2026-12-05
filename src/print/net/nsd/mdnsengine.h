/*********************************************************************************
 * Copyright (C) 2026 houzh@msn.com
 *
 * The mDNS/DNS-SD engine behind the android.net.nsd.NsdManager port.
 *
 * Upstream NsdManager talks to NsdService in system_server over binder,
 * which drives the mdns backend in netd. CDROID stands the stack up
 * in-process instead: one IPv4 UDP socket joined to the 224.0.0.251:5353
 * multicast group, bound to the default-route interface (auto-detected
 * from /proc/net/route + getifaddrs, no subprocess), and one dedicated rx
 * thread running the recv loop of the vendored single-header library
 * src/3rdparty/mdns/mdns.h (mjansson/mdns, public domain).
 *
 * Browsing sends PTR queries for the service type and keeps a per-session
 * instance table: new PTR rdata names fire onServiceFound, goodbye packets
 * (ttl 0) and TTL expiry fire onServiceLost. Resolving unicast-queries --
 * in practice multicast, since the shared socket is bound to 5353 -- SRV +
 * TXT for the instance name, then A/AAAA for the SRV target, and completes
 * as soon as the port and an IPv4 address are in (the common case: address
 * records ride along as additional data in the same response). Requests
 * are queued and executed one at a time; Android's NsdService serializes
 * resolves the same way, and bips' NsdResolveQueue is built on that.
 *
 * Threading seam: engine callbacks never run on the rx thread when an
 * EventDispatcher is installed (see netdispatcher.h); without one they run
 * inline on it, which is the headless-test mode. Callbacks are handed
 * copies -- re-entering the engine from inside a callback (stopBrowse,
 * resolve, ...) is safe.
 *********************************************************************************/
#ifndef __CDROID_NET_NSD_MDNSENGINE_H__
#define __CDROID_NET_NSD_MDNSENGINE_H__

#include <atomic>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <mdns.h> /* vendored mjansson/mdns; only this header of the nsd
                   * port exposes it -- nsdmanager.h stays clean */

#include <net/nsd/netdispatcher.h>
#include <net/nsd/nsdserviceinfo.h>

namespace cdroid {
namespace net {
namespace nsd {

class MdnsEngine {
public:
    struct ServiceCallbacks {
        std::function<void(const NsdServiceInfo&)> onServiceFound;
        std::function<void(const NsdServiceInfo&)> onServiceLost;
    };

    /** ok=false reports a failed resolve (engine down or no SRV answer). */
    using ResolveCallback = std::function<void(bool ok, const NsdServiceInfo& info)>;

    static MdnsEngine& getInstance();

    void setEventDispatcher(const EventDispatcher& dispatcher);

    /**
     * Browse for instances of serviceType ("_ipp._tcp"; a trailing
     * ".local." is tolerated). Returns a browse id > 0, or -1 when the
     * engine could not start (no usable IPv4 multicast interface).
     */
    int browse(const std::string& serviceType, const ServiceCallbacks& callbacks);

    /** Drops the session (no further callbacks). False for an unknown id. */
    bool stopBrowse(int browseId);

    /**
     * Queue a resolve for a discovered service (name + type). Only one
     * resolve is in flight at a time; queued requests execute one by one.
     * The callback fires exactly once.
     */
    void resolve(const NsdServiceInfo& service, const ResolveCallback& callback);

    /**
     * Test/teardown hook: stops the rx thread and closes the socket
     * WITHOUT firing any pending callback. A later browse/resolve
     * restarts the engine. Must not be called from inside an engine
     * callback (it joins the rx thread).
     */
    void shutdown();

private:
    MdnsEngine();
    ~MdnsEngine();
    MdnsEngine(const MdnsEngine&) = delete;
    MdnsEngine& operator=(const MdnsEngine&) = delete;

    struct InstanceEntry {
        std::string label;    /* first label, the DNS-SD instance name */
        std::string fullName; /* "<label>.<type>.local." as on the wire */
        long long expiryMs;   /* TTL deadline, monotonic milliseconds */
    };
    struct BrowseSession {
        int id;
        std::string serviceType; /* as given by the client */
        std::string queryName;   /* wire form, "<type>.local." */
        ServiceCallbacks callbacks;
        std::map<std::string, InstanceEntry> instances; /* key: lc(fullName) */
        long long nextQueryMs;
        int queryCount;
    };
    struct ResolveRequest {
        std::string fullName; /* "<instance>.<type>.local." */
        NsdServiceInfo info;  /* the client's service, filled as records land */
        ResolveCallback callback;
        std::string hostnameWire; /* SRV target, wire form */
        long long deadlineMs;
        long long lastQueryMs;
        bool gotSrv;
    };

    /* mdns.h record sink; exact mdns_record_callback_fn shape (the enum
     * parameter types must match for the pointer conversion). */
    static int recordCallback(int sock, const struct sockaddr* from, size_t addrlen,
                              mdns_entry_type_t entry, uint16_t queryId, uint16_t rtype,
                              uint16_t rclass, uint32_t ttl, const void* data, size_t size,
                              size_t nameOffset, size_t nameLength, size_t recordOffset,
                              size_t recordLength, void* userData);
    void handleRecord(uint16_t rtype, uint32_t ttl, const void* data, size_t size,
                      size_t nameOffset, size_t recordOffset, size_t recordLength);
    void handlePtrRecord(const std::string& recordName, const std::string& instanceFull,
                         uint32_t ttl);
    void handleSrvRecord(const std::string& recordName, int port, const std::string& target);
    void handleTxtRecord(const std::string& recordName, const uint8_t* rdata, size_t size);
    void handleHostRecord(const std::string& recordName, const std::string& ip, bool complete);

    /* Lifecycle: lazily opens socket + rx thread; idempotent. */
    bool ensureStarted();
    void run();
    void sweep(long long now);

    /* Send helpers (caller holds mMutex; sendto is safe under it). */
    void sendBrowseQueryLocked(BrowseSession& session, long long now);
    void sendResolveQueryLocked(ResolveRequest& request, long long now);
    void sendHostQueryLocked(const std::string& hostnameWire);
    void pumpResolvesLocked(long long now);
    void finishActiveResolve(bool ok);

    /* Dispatch through the installed EventDispatcher, or inline. Callers
     * must NOT hold mMutex (post takes it). */
    void post(const std::function<void()>& f);

    std::mutex mMutex;
    EventDispatcher mDispatcher;
    int mSock;
    int mPipe[2]; /* stop pipe for the rx thread */
    std::thread mThread;
    std::atomic<bool> mRunning;
    int mNextBrowseId;
    std::map<int, BrowseSession> mSessions;
    std::deque<ResolveRequest> mResolveQueue;
    std::unique_ptr<ResolveRequest> mActiveResolve;
};

} // namespace nsd
} // namespace net
} // namespace cdroid

#endif /* __CDROID_NET_NSD_MDNSENGINE_H__ */
