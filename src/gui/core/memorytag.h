/*********************************************************************************
 * MemoryTag: per-tag {bytes, objects, highwater} accounting, the memlimiter
 * campaign's P0 observation layer (memorytag.{h,cc} in the plan).
 *
 * Purpose: allocation-site accounting per the plan — "per-tag {atomic bytes,
 * objects, highwater}, 分配点 add/sub" — so a soak can attribute growth by
 * allocation family ("which cache is churning?") instead of by process. The
 * accounting layer observes; it never limits (the budgets live in the caches).
 *
 * Shape per the plan + AOSP Android 17 MemoryLimiter's tag model
 * (MemoryBudgetManager.java: tag = named accounting domain):
 *  - Tags are registered ONCE (registry canonicalizes by name); every tag is a
 *    small atomic block — the hot path is two relaxed atomics (add/sub).
 *  - Tag totals are read by --mem-report (the dump side of the campaign CLI).
 *  - The accounting objects are static-registry-owned (shared_ptr held by the
 *    registry) — allocation sites keep a raw pointer; the registry never frees
 *    a live tag (process-lifetime accounting, like AOSP's service-side tags).
 *
 * Unwired per user directive: NO framework allocation site calls these today;
 * tests exercise the accounting machinery itself.
 *********************************************************************************/
#ifndef __CDROID_CORE_MEMORYTAG_H__
#define __CDROID_CORE_MEMORYTAG_H__

#include <core/cdroidefs.h>
#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace cdroid {

/** One accounting domain: cumulative bytes, live objects, high-water marks.
 * All fields are atomic — allocation sites may add/sub from any thread
 * (relaxed: accounting precision, not synchronization). */
struct CDROID_PUBLIC_API MemoryTag {
    std::string name;
    std::atomic<uint64_t> bytes{0};
    std::atomic<uint64_t> objects{0};
    std::atomic<uint64_t> highWaterBytes{0};
    std::atomic<uint64_t> highWaterObjects{0};

    /** Charge `b` bytes (and one object) — the allocation-site entry point.
     * Relaxed atomics: this is observation, not ordering. */
    void add(uint64_t b);
    /** Uncharge (free path). */
    void sub(uint64_t b);
    /** Bulk: `n` objects of `b` bytes total. */
    void addBulk(uint64_t b, uint64_t n);
    void subBulk(uint64_t b, uint64_t n);

    uint64_t currentBytes() const { return bytes.load(); }
    uint64_t currentObjects() const { return objects.load(); }
    uint64_t peakBytes() const { return highWaterBytes.load(); }
};

/** The tag registry: canonical by name (first registration wins; later
 * find-or-create calls return the same MemoryTag). Process-lifetime — the
 * registry keeps every tag alive (an accounting domain that disappears would
 * silently drop its history; the plan's dumps assume persistence). */
class CDROID_PUBLIC_API MemoryTagRegistry {
public:
    /** Find-or-create the named tag. Thread-safe; returns a stable pointer
     * (registry-owned, valid for the process lifetime). */
    static MemoryTag* findOrCreate(const std::string& name);

    /** All tags (inspection/dump): snapshot of name+counters, ordered by
     * registration. */
    struct Entry {
        std::string name;
        uint64_t bytes;
        uint64_t objects;
        uint64_t highWaterBytes;
    };
    static std::vector<Entry> report();

    /** Test hook: total registered tags. */
    static size_t tagCount();

    /** Test hook: clear all counters (NOT the tags — identity persists, so a
     * tagged site's pointer stays valid across test resets). */
    static void resetCountersForTest();

private:
    struct Node {
        std::unique_ptr<MemoryTag> tag;
    };

    static std::mutex sMutex;
    static std::vector<std::unique_ptr<Node>> sTags;
    MemoryTagRegistry() = delete;
};

/** The RAII charge for scope-owned allocations:
 *   void* p = malloc(n); MemoryTag::ScopeCharge c(MemoryTagRegistry::findOrCreate("decode"), n);
 * — add on construction, sub on destruction. For allocations whose free site
 * is a different function, call add/sub manually instead. */
class CDROID_PUBLIC_API MemoryTagCharge {
public:
    MemoryTagCharge(MemoryTag* tag, uint64_t bytes) : mTag(tag), mBytes(bytes) {
        if (mTag) mTag->add(mBytes);
    }
    ~MemoryTagCharge() {
        if (mTag) mTag->sub(mBytes);
    }
    MemoryTagCharge(const MemoryTagCharge&) = delete;
    MemoryTagCharge& operator=(const MemoryTagCharge&) = delete;
private:
    MemoryTag* mTag;
    uint64_t mBytes;
};

/** Charge a tag by SURFACE pointer: pixel surfaces are RefPtr-shared across
 * state copies (AOSP's GC + registerNativeAllocation sees one native
 * allocation; the C++ port must dedupe or shared pixels charge once per owner).
 * The guard set remembers the charged pointer; a second adoption of the same
 * surface is a no-op, and releasing the last tag reference for a pointer
 * uncharges it. Designed for the big-memory drawables (BitmapState,
 * NinePatchState) whose bitmaps ride shared_ptr copies. */
class CDROID_PUBLIC_API MemoryTagBySurface {
public:
    /** Charge `bytes` to `tag` for `surface`. RefPtr-shared surfaces: the
     * PIXEL ALLOCATION charges once (the first adoption); every additional
     * holder (state copies) takes a reference — the tag balance unwinds only
     * when the LAST holder releases. This mirrors AOSP's native-allocation
     * lifetime (registerNativeAllocation sees one allocation, freed once by
     * the last RefPtr drop). */
    static void charge(MemoryTag* tag, const void* surface, uint64_t bytes);
    /** Drop one holder's reference for (tag, surface); the last drop
     * uncharges the pixels. Uncharging a never-charged pair is a no-op. */
    static void release(MemoryTag* tag, const void* surface);
};

} // namespace cdroid
#endif/*__CDROID_CORE_MEMORYTAG_H__*/
