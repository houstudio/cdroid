/*********************************************************************************
 * CacheTrimRegistry + onTrimMemory face (ComponentCallbacks2, android-36), the
 * memlimiter campaign's P2 trim-broadcast primitive.
 *
 * AOSP shape: the system dispatches ComponentCallbacks2.onTrimMemory(level) to
 * registered ComponentCallbacks; caches implement onTrimMemory and release by
 * level (ComponentCallbacks2.java:89-191). The memlimiter plan's layer-2
 * pressure broadcast: sources (budgetwatch) call trim(level); registered
 * caches react.
 *
 * Porting notes (per user directive this lands WITH TESTS ONLY — no framework
 * module is registered to it yet):
 *  - The seven AOSP levels keep their numeric values (ComponentCallbacks2.java:
 *    RUNNING_MODERATE=5/RUNNING_LOW=10/RUNNING_CRITICAL=15/UI_HIDDEN=20/
 *    BACKGROUND=40/MODERATE=60/COMPLETE=80).
 *  - The registry is process-wide (AOSP dispatches app-wide from
 *    Context::registerComponentCallbacks' Application). Singleton, mutex-guarded;
 *    listeners are shared_ptr-held (register/unregister from any thread, AOSP
 *    holds strong refs until unregistration).
 *  - AOSP dispatches on the main thread; the port keeps the caller's thread and
 *    requires NO re-entrancy from inside onTrimMemory (AOSP callbacks that
 *    unregister themselves mid-dispatch are legal — handled by copying the list
 *    under the lock, dispatching outside it).
 *********************************************************************************/
#ifndef __CDROID_CORE_TRIMREGISTRY_H__
#define __CDROID_CORE_TRIMREGISTRY_H__

#include <core/cdroidefs.h>
#include <functional>
#include <memory>
#include <mutex>
#include <vector>

namespace cdroid {

/** ComponentCallbacks2 constants (android-36 ComponentCallbacks2.java:112-173).
 * Numeric values preserved: caches switch on these levels. */
struct ComponentCallbacks2 {
    static constexpr int TRIM_MEMORY_RUNNING_MODERATE = 5;
    static constexpr int TRIM_MEMORY_RUNNING_LOW = 10;
    static constexpr int TRIM_MEMORY_RUNNING_CRITICAL = 15;
    static constexpr int TRIM_MEMORY_UI_HIDDEN = 20;
    static constexpr int TRIM_MEMORY_BACKGROUND = 40;
    static constexpr int TRIM_MEMORY_MODERATE = 60;
    static constexpr int TRIM_MEMORY_COMPLETE = 80;

    /** The trim callback face (ComponentCallbacks2.onTrimMemory, :191). The
     * name is the AOSP method: implement onTrimMemory(level) and release by
     * level. Semantics per AOSP javadoc: levels are not a strict progression;
     * the process may receive any level at any time, and once a level is
     * received it may not receive lower ones. */
    using OnTrimMemory = std::function<void(int level)>;
};

/** The process-wide trim broadcaster. Sources (the budgetwatch pressure loop,
 * a CLI --trim-level, the future MemoryLimiter) call trim(level); every
 * registered listener receives it. This registry itself carries no policy —
 * WHO calls trim and WHEN is the pressure source's business.
 *
 * Thread-safety: register/unregister take the registry lock; trim() copies
 * the listener list under the lock and dispatches WITHOUT it (listeners may
 * register/unregister — including themselves — from inside onTrimMemory,
 * AOSP's dispatch semantics). */
class CDROID_PUBLIC_API CacheTrimRegistry {
public:
    using Listener = ComponentCallbacks2::OnTrimMemory;

    /** Register a trim listener; the handle keeps it alive. AOSP
     * Context.registerComponentCallbacks holds a strong ref until the
     * unregistering counterpart.
     * @return a registration handle; drop it (or call unregister) to detach. */
    static std::shared_ptr<void> registerListener(Listener listener);

    /** The unregistering counterpart (AOSP unregisterComponentCallbacks).
     * Idempotent: unregistering an already-detached handle is a no-op. */
    static void unregisterListener(const std::shared_ptr<void>& handle);

    /** Dispatch one trim level to every live listener, in registration
     * order. Listeners are copied out first: self-unregistration from
     * inside a callback affects the NEXT trim, not this dispatch. */
    static void trim(int level);

    /** Test/inspection hook: how many listeners are registered. */
    static size_t listenerCount();

    struct Node {
        Listener listener;
    };

private:
    static std::mutex sMutex;
    static std::vector<std::weak_ptr<Node>> sListeners;   // weak: the handle owns
    CacheTrimRegistry() = delete;   // static face only
};

/** A CacheRegistry entry per the memlimiter plan's layer-2: a named cache
 * that can report its bytes and trim by level. The trim registry broadcasts
 * levels; THIS face lets the (future) pressure loop ask each registered cache
 * what it holds — the accounting half of the broadcast. */
struct CDROID_PUBLIC_API CacheReportEntry {
    std::string name;                                   // cache identity (logs/dumps)
    std::function<uint64_t()> bytes;                    // current footprint
    std::function<void(int level)> trim;                // ComponentCallbacks2 level
};

/** The cache registry proper: named caches with bytes() + trim(level).
 * Deliberately separate from CacheTrimRegistry (broadcast) — the memlimiter
 * plan's CacheRegistry shape. Unwired per user directive: nothing in the
 * framework registers today. */
class CDROID_PUBLIC_API CacheRegistry {
public:
    static void add(const std::string& name,
                    std::function<uint64_t()> bytes,
                    std::function<void(int)> trim);
    static void remove(const std::string& name);
    /** Broadcast one trim level to every registered cache. */
    static void trimAll(int level);
    /** Test/inspection: total bytes across registered caches. */
    static uint64_t totalBytes();
    static size_t cacheCount();

    struct Node {
        std::string name;
        std::function<uint64_t()> bytes;
        std::function<void(int)> trim;
    };

private:
    static std::mutex sMutex;
    static std::vector<Node> sCaches;
    CacheRegistry() = delete;
};

} // namespace cdroid
#endif/*__CDROID_CORE_TRIMREGISTRY_H__*/
