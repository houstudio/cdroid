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
std::vector<std::weak_ptr<CacheTrimRegistry::Node>> CacheTrimRegistry::sListeners;

std::shared_ptr<void> CacheTrimRegistry::registerListener(Listener listener) {
    auto node = std::make_shared<Node>();
    node->listener = std::move(listener);
    std::lock_guard<std::mutex> lock(sMutex);
    sListeners.emplace_back(node);
    return node;   // the shared_ptr<Node> IS the registration handle
}

void CacheTrimRegistry::unregisterListener(const std::shared_ptr<void>& handle) {
    // The handle is the shared_ptr<Node>; find the matching weak_ptr and drop
    // it. The Node itself dies when the handle (or our reference) goes.
    std::lock_guard<std::mutex> lock(sMutex);
    for (auto it = sListeners.begin(); it != sListeners.end(); ++it) {
        // Owner-equivalence: same control block.
        if (!handle.owner_before(*it) && !it->owner_before(handle)) {
            sListeners.erase(it);
            return;
        }
    }
}

void CacheTrimRegistry::trim(int level) {
    // Copy the LIVE nodes under the lock; dispatch outside it (AOSP semantics:
    // a listener unregistering itself mid-dispatch is legal and affects the
    // next trim).
    std::vector<std::shared_ptr<Node>> live;
    {
        std::lock_guard<std::mutex> lock(sMutex);
        live.reserve(sListeners.size());
        for (auto it = sListeners.begin(); it != sListeners.end();) {
            std::shared_ptr<Node> node = it->lock();
            if (node) {
                live.push_back(std::move(node));
                ++it;
            } else {
                it = sListeners.erase(it);   // handle dropped: reap now
            }
        }
    }
    for (const auto& node : live) {
        node->listener(level);
    }
}

size_t CacheTrimRegistry::listenerCount() {
    std::lock_guard<std::mutex> lock(sMutex);
    size_t n = 0;
    for (auto& w : sListeners) {
        if (!w.expired()) ++n;
    }
    return n;
}

// ---- CacheRegistry ------------------------------------------------------------

std::mutex CacheRegistry::sMutex;
std::vector<CacheRegistry::Node> CacheRegistry::sCaches;

void CacheRegistry::add(const std::string& name,
        std::function<uint64_t()> bytes, std::function<void(int)> trim) {
    std::lock_guard<std::mutex> lock(sMutex);
    // Replace-or-append by name (AOSP registerComponentCallbacks on the same
    // object twice stays one entry; here the NAME is the identity).
    for (auto& n : sCaches) {
        if (n.name == name) {
            n.bytes = std::move(bytes);
            n.trim = std::move(trim);
            return;
        }
    }
    sCaches.push_back(Node{name, std::move(bytes), std::move(trim)});
}

void CacheRegistry::remove(const std::string& name) {
    std::lock_guard<std::mutex> lock(sMutex);
    for (auto it = sCaches.begin(); it != sCaches.end(); ++it) {
        if (it->name == name) {
            sCaches.erase(it);
            return;
        }
    }
}

void CacheRegistry::trimAll(int level) {
    std::vector<Node> snapshot;
    {
        std::lock_guard<std::mutex> lock(sMutex);
        snapshot = sCaches;   // copy the functors out; dispatch outside the lock
    }
    for (auto& n : snapshot) {
        n.trim(level);
    }
}

uint64_t CacheRegistry::totalBytes() {
    std::vector<Node> snapshot;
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
