/*********************************************************************************
 * Copyright (C) 2026 houzh@msn.com
 *
 * C++ port of android.net.nsd.NsdManager, discovery half (android-35).
 * See nsdmanager.h for the singleton seam and listener-identity notes.
 *********************************************************************************/
#include <net/nsd/nsdmanager.h>

#include <cstdarg>
#include <cstdio>

#include <net/nsd/mdnsengine.h>

namespace cdroid {
namespace net {
namespace nsd {

const int NsdManager::PROTOCOL_DNS_SD;
const int NsdManager::FAILURE_INTERNAL_ERROR;
const int NsdManager::FAILURE_ALREADY_ACTIVE;
const int NsdManager::FAILURE_MAX_LIMIT;
const int NsdManager::FAILURE_OPERATION_NOT_RUNNING;
const int NsdManager::FAILURE_BAD_PARAMETERS;

namespace {

void logw(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    fprintf(stderr, "NsdManager: ");
    vfprintf(stderr, fmt, ap);
    fputc('\n', stderr);
    va_end(ap);
}

} // namespace

NsdManager& NsdManager::getInstance() {
    static NsdManager sInstance;
    return sInstance;
}

NsdManager::NsdManager() : mNextListenerKey(1) {}

NsdManager::~NsdManager() = default;

void NsdManager::setEventDispatcher(const EventDispatcher& dispatcher) {
    std::lock_guard<std::mutex> lock(mMutex);
    mDispatcher = dispatcher;
    /* The engine owns the background thread every notification comes from;
     * install the same seam there so nothing is ever dispatched inline. */
    MdnsEngine::getInstance().setEventDispatcher(dispatcher);
}

void NsdManager::post(const std::function<void()>& f) {
    EventDispatcher dispatcher;
    {
        std::lock_guard<std::mutex> lock(mMutex);
        dispatcher = mDispatcher;
    }
    if (dispatcher)
        dispatcher(f);
    else
        f();
}

void NsdManager::discoverServices(const std::string& serviceType, int protocolType,
                                  DiscoveryListener& listener) {
    /* NsdManager.java:1476: Java throws IllegalArgumentException for an
     * empty type; the daemon backend rejects anything but DNS-SD. The C++
     * port reports through the failure callback (no exceptions across the
     * module seam). */
    if (serviceType.empty() || protocolType != PROTOCOL_DNS_SD) {
        logw("discoverServices: bad request (type \"%s\", protocol 0x%x)", serviceType.c_str(),
             protocolType);
        if (listener.onStartDiscoveryFailed) {
            auto cb = listener.onStartDiscoveryFailed;
            post([cb, serviceType]() { cb(serviceType, FAILURE_BAD_PARAMETERS); });
        }
        return;
    }

    /* Java: "Cannot be in use for an active service discovery" -> throw;
     * here reported as onStartDiscoveryFailed(FAILURE_ALREADY_ACTIVE). */
    bool alreadyActive = false;
    int key = 0;
    {
        std::lock_guard<std::mutex> lock(mMutex);
        alreadyActive = listener.listenerKey != 0 &&
                        mDiscoveries.find(listener.listenerKey) != mDiscoveries.end();
        if (!alreadyActive) {
            DiscoveryRecord record;
            record.key = ++mNextListenerKey;
            record.browseId = -1;
            record.serviceType = serviceType;
            record.listener = listener;
            record.listener.listenerKey = record.key;
            mDiscoveries[record.key] = record;
            key = record.key;
            /* Stamp the caller's struct so stopServiceDiscovery matches. */
            listener.listenerKey = record.key;
        }
    }
    if (alreadyActive) {
        logw("discoverServices: listener already in use");
        if (listener.onStartDiscoveryFailed) {
            auto cb = listener.onStartDiscoveryFailed;
            post([cb, serviceType]() { cb(serviceType, FAILURE_ALREADY_ACTIVE); });
        }
        return;
    }

    MdnsEngine::ServiceCallbacks callbacks;
    auto foundKey = key;
    callbacks.onServiceFound = [foundKey](const NsdServiceInfo& info) {
        NsdManager::getInstance().fireServiceFound(foundKey, info);
    };
    callbacks.onServiceLost = [foundKey](const NsdServiceInfo& info) {
        NsdManager::getInstance().fireServiceLost(foundKey, info);
    };

    int browseId = MdnsEngine::getInstance().browse(serviceType, callbacks);
    if (browseId < 0) {
        {
            std::lock_guard<std::mutex> lock(mMutex);
            mDiscoveries.erase(key);
        }
        listener.listenerKey = 0;
        if (listener.onStartDiscoveryFailed) {
            auto cb = listener.onStartDiscoveryFailed;
            post([cb, serviceType]() { cb(serviceType, FAILURE_INTERNAL_ERROR); });
        }
        return;
    }
    {
        std::lock_guard<std::mutex> lock(mMutex);
        auto it = mDiscoveries.find(key);
        if (it != mDiscoveries.end()) it->second.browseId = browseId;
    }
    if (listener.onDiscoveryStarted) {
        auto cb = listener.onDiscoveryStarted;
        post([cb, serviceType]() { cb(serviceType); });
    }
}

void NsdManager::stopServiceDiscovery(const DiscoveryListener& listener) {
    DiscoveryRecord record;
    bool found = false;
    {
        std::lock_guard<std::mutex> lock(mMutex);
        auto it = mDiscoveries.find(listener.listenerKey);
        if (it != mDiscoveries.end()) {
            record = it->second;
            mDiscoveries.erase(it);
            found = true;
        }
    }
    if (!found) {
        /* Java throws IllegalArgumentException("Unknown listener"). */
        logw("stopServiceDiscovery: unknown listener");
        if (listener.onStopDiscoveryFailed) {
            auto cb = listener.onStopDiscoveryFailed;
            post([cb]() { cb(std::string(), FAILURE_INTERNAL_ERROR); });
        }
        return;
    }
    MdnsEngine::getInstance().stopBrowse(record.browseId);
    if (record.listener.onDiscoveryStopped) {
        auto cb = record.listener.onDiscoveryStopped;
        std::string serviceType = record.serviceType;
        post([cb, serviceType]() { cb(serviceType); });
    }
}

void NsdManager::resolveService(const NsdServiceInfo& service, ResolveListener listener) {
    /* checkServiceInfoForResolution: a resolve needs name and type. */
    if (service.getServiceName().empty() || service.getServiceType().empty()) {
        logw("resolveService: service name and type are required");
        if (listener.onResolveFailed) {
            auto cb = listener.onResolveFailed;
            post([cb, service]() { cb(service, FAILURE_BAD_PARAMETERS); });
        }
        return;
    }
    MdnsEngine::getInstance().resolve(service, [listener](bool ok, const NsdServiceInfo& info) {
        /* The engine dispatched already; this is its callback thread. */
        if (ok) {
            if (listener.onServiceResolved) listener.onServiceResolved(info);
        } else if (listener.onResolveFailed) {
            listener.onResolveFailed(info, NsdManager::FAILURE_INTERNAL_ERROR);
        }
    });
}

void NsdManager::registerService(const NsdServiceInfo& service, int protocolType,
                                 RegistrationListener& listener) {
    (void)protocolType;
    logw("registerService: advertiser not ported (print stack only discovers)");
    if (listener.onRegistrationFailed) {
        auto cb = listener.onRegistrationFailed;
        post([cb, service]() { cb(service, FAILURE_INTERNAL_ERROR); });
    }
}

void NsdManager::unregisterService(const RegistrationListener& listener) {
    logw("unregisterService: advertiser not ported (print stack only discovers)");
    if (listener.onUnregistrationFailed) {
        auto cb = listener.onUnregistrationFailed;
        post([cb]() { cb(NsdServiceInfo(), FAILURE_OPERATION_NOT_RUNNING); });
    }
}

void NsdManager::fireServiceFound(int key, const NsdServiceInfo& info) {
    std::function<void(const NsdServiceInfo&)> cb;
    {
        std::lock_guard<std::mutex> lock(mMutex);
        auto it = mDiscoveries.find(key);
        if (it == mDiscoveries.end()) return;
        cb = it->second.listener.onServiceFound;
    }
    if (cb) cb(info);
}

void NsdManager::fireServiceLost(int key, const NsdServiceInfo& info) {
    std::function<void(const NsdServiceInfo&)> cb;
    {
        std::lock_guard<std::mutex> lock(mMutex);
        auto it = mDiscoveries.find(key);
        if (it == mDiscoveries.end()) return;
        cb = it->second.listener.onServiceLost;
    }
    if (cb) cb(info);
}

} // namespace nsd
} // namespace net
} // namespace cdroid
