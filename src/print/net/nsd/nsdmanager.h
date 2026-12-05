/*********************************************************************************
 * Copyright (C) 2026 houzh@msn.com
 *
 * C++ port of android.net.nsd.NsdManager (discovery half).
 * Reference: frameworks/base/core/java/android/net/nsd/NsdManager.java
 * (android-35).
 *
 * CDROID seam: upstream obtains this from
 * Context.getSystemService(Context.NSD_SERVICE), which fronts INsdService
 * in system_server (the netd mdns backend) over binder. lib cdprintnet is
 * headless (no cdroid, no service registry), so NsdManager is a process
 * singleton backed by the in-process MdnsEngine -- pattern of
 * src/gui/app/alarmmanager.h. Only discovery and resolution are ported:
 * that is the entire surface bips uses (MdnsDiscovery + NsdResolveQueue).
 * Registration is a documented stub (see registerService).
 *
 * Listener identity: Java matches listener objects by identity to stop a
 * discovery; a struct of std::functions has none. discoverServices takes
 * the listener by reference and stamps listenerKey into it;
 * stopServiceDiscovery matches on that key. The resolve listener is
 * fire-once (the engine guarantees exactly one callback), so it travels by
 * value like any other parameter.
 *
 * Threading: every listener notification is dispatched through the
 * optional EventDispatcher (setEventDispatcher) -- the analog of AOSP's
 * executor-taking overloads, which run callbacks on the caller's executor
 * while the legacy ones run on an internal thread. Without a dispatcher
 * installed, notifications run inline on the engine's rx thread (headless
 * module tests).
 *********************************************************************************/
#ifndef __CDROID_NET_NSD_NSDMANAGER_H__
#define __CDROID_NET_NSD_NSDMANAGER_H__

#include <functional>
#include <map>
#include <mutex>
#include <string>

#include <net/nsd/netdispatcher.h>
#include <net/nsd/nsdserviceinfo.h>

namespace cdroid {
namespace net {
namespace nsd {

class NsdManager {
public:
    /** Dns based service discovery protocol (NsdManager.java:330). */
    static const int PROTOCOL_DNS_SD = 0x0001;

    /** Failure: internal error (NsdManager.java:873). */
    static const int FAILURE_INTERNAL_ERROR = 0;
    /** Failure: the operation is already active (NsdManager.java:878). */
    static const int FAILURE_ALREADY_ACTIVE = 3;
    /** Failure: max outstanding requests reached (NsdManager.java:884). */
    static const int FAILURE_MAX_LIMIT = 4;
    /** Failure: the stop hit a non-running operation (NsdManager.java:890). */
    static const int FAILURE_OPERATION_NOT_RUNNING = 5;
    /** Failure: bad parameters (NsdManager.java:898). */
    static const int FAILURE_BAD_PARAMETERS = 6;

    /** Interface for callback invocation for service discovery. */
    struct DiscoveryListener {
        std::function<void(const std::string& serviceType, int errorCode)> onStartDiscoveryFailed;
        std::function<void(const std::string& serviceType, int errorCode)> onStopDiscoveryFailed;
        std::function<void(const std::string& serviceType)> onDiscoveryStarted;
        std::function<void(const std::string& serviceType)> onDiscoveryStopped;
        std::function<void(const NsdServiceInfo& serviceInfo)> onServiceFound;
        std::function<void(const NsdServiceInfo& serviceInfo)> onServiceLost;
        /* CDROID seam for listener identity; stamped by discoverServices. */
        int listenerKey;

        DiscoveryListener() : listenerKey(0) {}
    };

    /** Callback for use with resolveService. */
    struct ResolveListener {
        std::function<void(const NsdServiceInfo& serviceInfo, int errorCode)> onResolveFailed;
        std::function<void(const NsdServiceInfo& serviceInfo)> onServiceResolved;
        std::function<void(const NsdServiceInfo& serviceInfo)> onResolutionStopped;
        std::function<void(const NsdServiceInfo& serviceInfo, int errorCode)> onStopResolutionFailed;
    };

    /** Interface for callback invocation for service registration. */
    struct RegistrationListener {
        std::function<void(const NsdServiceInfo& serviceInfo, int errorCode)> onRegistrationFailed;
        std::function<void(const NsdServiceInfo& serviceInfo, int errorCode)>
                onUnregistrationFailed;
        std::function<void(const NsdServiceInfo& serviceInfo)> onServiceRegistered;
        std::function<void(const NsdServiceInfo& serviceInfo)> onServiceUnregistered;
    };

    static NsdManager& getInstance();

    /* Threading seam: engine callbacks are dispatched through it. */
    void setEventDispatcher(const EventDispatcher& dispatcher);

    /**
     * Initiate service discovery to browse for instances of a service
     * type ("_ipp._tcp" for printers). Runs until stopServiceDiscovery.
     * Success is reported with onDiscoveryStarted, failure with
     * onStartDiscoveryFailed; services arrive on onServiceFound /
     * onServiceLost. Upon failure to start, discovery is not active and
     * stopServiceDiscovery must not be called for it.
     */
    void discoverServices(const std::string& serviceType, int protocolType,
                          DiscoveryListener& listener);

    /**
     * Stop service discovery initiated with discoverServices. A successful
     * stop is notified with onDiscoveryStopped.
     */
    void stopServiceDiscovery(const DiscoveryListener& listener);

    /**
     * Resolve a discovered service: fills the host, port and TXT attributes
     * on the reported NsdServiceInfo. Requests are serialized (one resolve
     * in flight at a time -- Android parity); the listener fires exactly
     * once, onServiceResolved or onResolveFailed.
     */
    void resolveService(const NsdServiceInfo& service, ResolveListener listener);

    /**
     * DEFERRED: registerService needs the advertiser half of the engine
     * (announcement/probing, RFC 6762 8/9), which the print port does not
     * have -- CDROID only discovers printers. Faithful stub: the request
     * always reports onRegistrationFailed(FAILURE_INTERNAL_ERROR), like a
     * dead backend would.
     */
    void registerService(const NsdServiceInfo& service, int protocolType,
                         RegistrationListener& listener);

    /** DEFERRED: see registerService. */
    void unregisterService(const RegistrationListener& listener);

private:
    NsdManager();
    ~NsdManager();
    NsdManager(const NsdManager&) = delete;
    NsdManager& operator=(const NsdManager&) = delete;

    struct DiscoveryRecord {
        int key;
        int browseId; /* engine session, -1 until started */
        std::string serviceType;
        DiscoveryListener listener;
    };

    /* Dispatch through the installed EventDispatcher, or inline. Callers
     * must not hold mMutex. */
    void post(const std::function<void()>& f);

    /* Engine -> app relays; the engine already dispatched, these only do
     * the listener-key lookup (a discovery stopped before the event
     * surfaces is dropped, like the upstream listener map). */
    void fireServiceFound(int key, const NsdServiceInfo& info);
    void fireServiceLost(int key, const NsdServiceInfo& info);

    std::mutex mMutex;
    EventDispatcher mDispatcher;
    std::map<int, DiscoveryRecord> mDiscoveries;
    int mNextListenerKey;
};

} // namespace nsd
} // namespace net
} // namespace cdroid

#endif /* __CDROID_NET_NSD_NSDMANAGER_H__ */
