/*********************************************************************************
 * CacheTrimRegistry / CacheRegistry implementation (header: cachetrimregistry.h).
 * The memlimiter P2 primitive — landed unwired per user directive.
 *********************************************************************************/
#include <core/cachetrimregistry.h>
#include <algorithm>
#include <string>
#include <utility>
#include <vector>

namespace cdroid {

// ---- CacheTrimRegistry -------------------------------------------------------

std::mutex CacheTrimRegistry::sMutex;
std::vector<CacheTrimRegistry::Listener> CacheTrimRegistry::sListeners;

void CacheTrimRegistry::registerListener(const Listener& listener) {
    if (listener == nullptr) return;   // AOSP registers nothing for a null callback
    std::lock_guard<std::mutex> lock(sMutex);
    sListeners.push_back(listener);   // identity-sharing copy (CallbackBase)
}

void CacheTrimRegistry::unregisterListener(const Listener& listener) {
    // Identity match (CallbackBase operator==): every registration whose
    // functor shares the caller's identity is detached - a listener may have
    // been registered twice, and AOSP's unregister detaches the object, not
    // one slot of it.
    std::lock_guard<std::mutex> lock(sMutex);
    sListeners.erase(std::remove_if(sListeners.begin(), sListeners.end(),
            [&listener](const Listener& l) { return l == listener; }),
            sListeners.end());
}

void CacheTrimRegistry::trim(int level) {
    // Snapshot the table under the lock; dispatch outside it (AOSP semantics:
    // a listener unregistering itself mid-dispatch is legal and affects the
    // NEXT trim, not this dispatch).
    std::vector<Listener> live;
    {
        std::lock_guard<std::mutex> lock(sMutex);
        live = sListeners;
    }
    for (auto& listener : live) {
        listener(level);   // CallbackBase::operator() is non-const (tree-wide)
    }
}

size_t CacheTrimRegistry::listenerCount() {
    std::lock_guard<std::mutex> lock(sMutex);
    return sListeners.size();
}

// ---- CacheRegistry ------------------------------------------------------------

std::mutex CacheRegistry::sMutex;
std::vector<CacheReportEntry> CacheRegistry::sCaches;

void CacheRegistry::add(const CacheReportEntry& entry) {
    std::lock_guard<std::mutex> lock(sMutex);
    // Replace-or-append by EventSet identity (registering the same cache
    // object twice stays one entry; the identity is the mID the copies share,
    // the name is a log label only).
    for (auto& n : sCaches) {
        if (n == entry) {
            n = entry;   // re-registration refreshes the slots
            return;
        }
    }
    sCaches.push_back(entry);   // copy shares the EventSet identity
}

void CacheRegistry::remove(const CacheReportEntry& entry) {
    std::lock_guard<std::mutex> lock(sMutex);
    sCaches.erase(std::remove_if(sCaches.begin(), sCaches.end(),
            [&entry](const CacheReportEntry& n) { return n == entry; }),
            sCaches.end());
}

void CacheRegistry::trimAll(int level) {
    std::vector<CacheReportEntry> snapshot;
    {
        std::lock_guard<std::mutex> lock(sMutex);
        snapshot = sCaches;   // copy the functors out; dispatch outside the lock
    }
    for (auto& n : snapshot) {
        n.trim(level);
    }
}

uint64_t CacheRegistry::totalBytes() {
    std::vector<CacheReportEntry> snapshot;
    {
        std::lock_guard<std::mutex> lock(sMutex);
        snapshot = sCaches;
    }
    uint64_t total = 0;
    for (auto& n : snapshot) {
        total += n.bytes();
    }
    return total;
}

size_t CacheRegistry::cacheCount() {
    std::lock_guard<std::mutex> lock(sMutex);
    return sCaches.size();
}

} // namespace cdroid
