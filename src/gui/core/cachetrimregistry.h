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
#include <core/callbackbase.h>   // OnTrimMemory: the tree's listener functor
#include <functional>
#include <memory>
#include <mutex>
#include <vector>

namespace cdroid {

/* The trim levels (android-36 ComponentCallbacks2.java:112-173) live as
 * CacheTrimRegistry nesting per the tree's single-face rule: the AOSP class
 * is a constants+typedef bag only (no virtual, no state) - an independent
 * struct in the port added a second name for the same face. Numeric values
 * preserved: caches switch on these levels. */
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
    /* The seven AOSP trim levels (ComponentCallbacks2.java:112-173), numeric
     * values preserved. Semantics per AOSP javadoc: levels are not a strict
     * progression; the process may receive any level at any time, and once a
     * level is received it may not receive lower ones. */
    static constexpr int TRIM_MEMORY_RUNNING_MODERATE = 5;
    static constexpr int TRIM_MEMORY_RUNNING_LOW      = 10;
    static constexpr int TRIM_MEMORY_RUNNING_CRITICAL = 15;
    static constexpr int TRIM_MEMORY_UI_HIDDEN        = 20;
    static constexpr int TRIM_MEMORY_BACKGROUND       = 40;
    static constexpr int TRIM_MEMORY_MODERATE         = 60;
    static constexpr int TRIM_MEMORY_COMPLETE         = 80;

    /** The trim callback face (AOSP onTrimMemory(level), the ComponentCallbacks2
     * method whose name this keeps). CallbackBase: copies share the functor
     * identity like every other listener slot in this tree (Handler callbacks,
     * View listeners) - the std::function value-erasure had no remove/compare
     * face at all. */
    using OnTrimMemory = CallbackBase<void, int>;
    using Listener = OnTrimMemory;

    /** Register a trim listener (AOSP registerComponentCallbacks). The
     * registry's node copy shares the functor identity with the caller's
     * original (CallbackBase semantics), so a later unregisterListener with
     * an identity-equal copy detaches it. No handle: registration is
     * identity-owned, the unregistering counterpart is the only detach. */
    static void registerListener(const Listener& listener);

    /** The unregistering counterpart (AOSP unregisterComponentCallbacks):
     * detach by LISTENER IDENTITY - CallbackBase copies share the functor,
     * and every registry node holding an identity-equal copy is removed.
     * Idempotent: unregistering an unregistered listener is a no-op. */
    static void unregisterListener(const Listener& listener);

    /** Dispatch one trim level to every live listener, in registration
     * order. Listeners are copied out first: self-unregistration from
     * inside a callback affects the NEXT trim, not this dispatch. */
    static void trim(int level);

    /** Test/inspection hook: how many listeners are registered. */
    static size_t listenerCount();

private:
    static std::mutex sMutex;
    /* Strong listener table (the handle/weak_ptr machinery retired with the
     * handle-less register: identity in, identity out - the vector owns the
     * registrations for the process lifetime, like every other EventSet-style
     * listener table in this tree). */
    static std::vector<Listener> sListeners;
    CacheTrimRegistry() = delete;   // static face only
};

/** A CacheRegistry entry per the memlimiter plan's layer-2: a named cache
 * that can report its bytes and trim by level. The trim registry broadcasts
 * levels; THIS face lets the (future) pressure loop ask each registered cache
 * what it holds — the accounting half of the broadcast. */
/** The per-cache listener the registry stores: the cache's accounting and
 * trim faces bundled as ONE EventSet object (the tree's listener-family
 * convention — AnimatorListener/DrawerListener shape: identity-comparable,
 * copies share the aggregate). The user's sketch: plain std::function slots
 * on an EventSet body — the EventSet identity is the remove key, the
 * CallbackBase slots stay private to the registry's dispatch. */
struct CDROID_PUBLIC_API CacheReportEntry : public EventSet {
    std::string name;                                   // cache identity (logs/dumps)
    std::function<uint64_t()> bytes;                    // current footprint
    std::function<void(int level)> trim;                 // trim level
};

/** The cache registry proper: named caches with bytes() + trim(level).
 * Deliberately separate from CacheTrimRegistry (broadcast) — the memlimiter
 * plan's CacheRegistry shape. Unwired per user directive: nothing in the
 * framework registers today. */
class CDROID_PUBLIC_API CacheRegistry {
public:
    static void add(const CacheReportEntry& entry);
    static void remove(const CacheReportEntry& entry);   // by EventSet identity (name alone is a log label)
    /** Broadcast one trim level to every registered cache. */
    static void trimAll(int level);
    /** Test/inspection: total bytes across registered caches. */
    static uint64_t totalBytes();
    static size_t cacheCount();

private:
    static std::mutex sMutex;
    static std::vector<CacheReportEntry> sCaches;
    CacheRegistry() = delete;
};

} // namespace cdroid
#endif/*__CDROID_CORE_TRIMREGISTRY_H__*/
