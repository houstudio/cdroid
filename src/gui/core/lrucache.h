/*********************************************************************************
 * AOSP android.util.LruCache, line-by-line C++ port (LruCache.java, android-37.2).
 * The memlimiter campaign's layer-1 primitive: a cache holding STRONG references
 * to a limited total size, LRU-ordered, thread-safe, with the AOSP eviction
 * contract — entryRemoved() hands the value OUT (drop the reference, the caller
 * decides lifetime), never deletes inside the cache (the drawable shared-state
 * family rule).
 *********************************************************************************/
#ifndef __CDROID_CORE_LRUCACHE_H__
#define __CDROID_CORE_LRUCACHE_H__

#include <core/cdroidefs.h>
#include <list>
#include <unordered_map>
#include <mutex>
#include <stdexcept>
#include <utility>
#include <vector>

namespace cdroid {

/**
 * A cache that holds strong references to a limited number of values. Each time
 * a value is accessed, it is moved to the head of a queue. When a value is
 * added to a full cache, the value at the end of that queue is evicted and may
 * become eligible for garbage collection.
 *
 * If your cached values hold resources that need to be explicitly released,
 * override entryRemoved.
 *
 * If a cache miss should be computed on demand for the corresponding keys,
 * override create. This simplifies the calling code, allowing it to assume a
 * value will always be returned, even when there's a cache miss.
 *
 * By default, the cache size is measured in the number of entries. Override
 * sizeOf to size the cache in different units. For example, this cache is
 * limited to 4MiB of bitmaps:
 * @code
 *   int cacheSize = 4 * 1024 * 1024; // 4MiB
 *   LruCache<std::string, Bitmap*> bitmapCache(cacheSize);
 *   // with sizeOf(key, value) { return value->getByteCount(); }
 * @endcode
 *
 * This class is thread-safe. Perform multiple cache operations atomically by
 * holding the cache's mutex (Java: synchronizing on the cache):
 * @code
 *   std::lock_guard<std::mutex> lock(cache.mutex());
 *   if (cache.get(key) == nullptr) cache.put(key, value);
 * @endcode
 *
 * This class does not allow null values (Java's null V maps to the caller's
 * null pointer, so a null return from get/put/remove is unambiguous: the key
 * was not in the cache). V is therefore a POINTER type (raw or smart): the
 * framework caches hold pointers, and the null sentinel is the API contract.
 *
 * Port notes (C++ shape decisions, each AOSP-anchored):
 *  - Java's LinkedHashMap(accessOrder=true) becomes std::list + an index map:
 *    the list IS the access order (front = eldest), splice moves to the back.
 *  - The subclass-overridable protected hooks (create/entryRemoved/sizeOf)
 *    stay virtual functions on the CRTP-free base — same override face as Java.
 *  - Java's synchronized(this) becomes std::mutex; entryRemoved/create are
 *    invoked WITHOUT the lock held (AOSP javadoc: "called without
 *    synchronization"), preserved so re-entrant put() inside create() works
 *    (the concurrent-create CTS case).
 */
template <typename K, typename V>
class CDROID_PUBLIC_API LruCache {
private:
    // One node of the access-ordered list: eldest at front, newest at back.
    // Java's LinkedHashMap entries; the indirection through the list iterator
    // gives splice-to-back in O(1).
    struct Entry {
        K first;
        V second;
        /* INTENTIONAL DIVERGENCE from android-37.2 LruCache.java: AOSP
         * re-calls sizeOf(key, value) at removal and relies on the sizeOf
         * contract ("the size must not change while the value is in the
         * cache"). The port's DrawableCache sizeOf deliberately reads LIVE
         * byte accounting that grows after the put (VectorDrawableState's
         * raster bake lands on first draw), so the cache instead latches the
         * put-time charge here and subtracts exactly the latch — add-what-you-
         * charge accounting. A re-put re-charges the (possibly grown) value. */
        int chargedSize = 0;
    };
    // LinkedHashMap parity: the hash index beside the access-ordered list.
    // get/put/remove are O(1); the list alone carries the order.
    // K needs std::hash<K> and operator== (Java's LinkedHashMap requires
    // equals/hashCode — same contract).
    std::unordered_map<K, typename std::list<Entry>::iterator> mIndex;

    std::list<Entry> mMap;              // access order, front = eldest

protected:
    mutable std::mutex mMutex;
    /** Size of this cache in units. Not necessarily the number of elements. */
    int mSize = 0;
    int mMaxSize;

    int mPutCount = 0;
    int mCreateCount = 0;
    int mEvictionCount = 0;
    int mHitCount = 0;
    int mMissCount = 0;

public:
    /**
     * @param maxSize for caches that do not override sizeOf, this is the
     *     maximum number of entries in the cache. For all other caches, this
     *     is the maximum sum of the sizes of the entries in this cache.
     */
    explicit LruCache(int maxSize)
        : mMaxSize(maxSize) {
        if (maxSize <= 0) {
            throw std::invalid_argument("maxSize <= 0");
        }
    }
    virtual ~LruCache() = default;

    /**
     * Sets the size of the cache.
     * @param maxSize The new maximum size.
     */
    void resize(int maxSize) {
        if (maxSize <= 0) {
            throw std::invalid_argument("maxSize <= 0");
        }
        {
            std::lock_guard<std::mutex> lock(mMutex);
            mMaxSize = maxSize;
        }
        trimToSize(maxSize);
    }

    /**
     * Returns the value for key if it exists in the cache or can be created
     * by create(). If a value was returned, it is moved to the head of the
     * queue. This returns a null V if a value is not cached and cannot be
     * created.
     */
    V get(const K& key) {
        V mapValue;
        {
            std::lock_guard<std::mutex> lock(mMutex);
            mapValue = findByKey(key);
            if (mapValue != nullptr) {
                mHitCount++;
                return mapValue;
            }
            mMissCount++;
        }

        /*
         * Attempt to create a value. This may take a long time, and the map
         * may be different when create() returns. If a conflicting value was
         * added to the map while create() was working, we leave that value in
         * the map and release the created value.
         */
        V createdValue = create(key);
        if (createdValue == nullptr) {
            return nullptr;
        }

        {
            std::lock_guard<std::mutex> lock(mMutex);
            mCreateCount++;
            const int createdCharge = safeSizeOf(key, createdValue);
            int previousCharge = 0;
            mapValue = putLocked(key, createdValue, createdCharge, &previousCharge);
            if (mapValue != nullptr) {
                // There was a conflict so undo that last put (value AND latch)
                unputLocked(key, mapValue, previousCharge);
            } else {
                mSize += createdCharge;
            }
        }

        if (mapValue != nullptr) {
            entryRemoved(false, key, createdValue, mapValue);
            return mapValue;
        } else {
            trimToSize(mMaxSize);
            return createdValue;
        }
    }

    /**
     * Caches value for key. The value is moved to the head of the queue.
     * @return the previous value mapped by key, or a null V if there was none.
     */
    V put(const K& key, V value) {
        if (value == nullptr) {
            throw std::invalid_argument("value == null");
        }

        V previous;
        {
            std::lock_guard<std::mutex> lock(mMutex);
            mPutCount++;
            const int charge = safeSizeOf(key, value);
            int previousCharge = 0;
            previous = putLocked(key, value, charge, &previousCharge);
            mSize += charge;
            if (previous != nullptr) {
                mSize -= previousCharge;   // the replaced entry's put-time latch
            }
        }

        if (previous != nullptr) {
            entryRemoved(false, key, previous, value);
        }

        trimToSize(mMaxSize);
        return previous;
    }

    /**
     * Remove the eldest entries until the total of remaining entries is at or
     * below the requested size.
     * @param maxSize the maximum size of the cache before returning. May be
     *     -1 to evict even 0-sized elements.
     */
    void trimToSize(int maxSize) {
        while (true) {
            K key;
            V value;
            {
                std::lock_guard<std::mutex> lock(mMutex);
                if (mSize < 0 || (mMap.empty() && mSize != 0)) {
                    throw std::logic_error(
                            "sizeOf() is reporting inconsistent results!");
                }

                if (mSize <= maxSize) {
                    break;
                }

                if (mMap.empty()) {   // eldest() == null
                    break;
                }

                key = mMap.front().first;
                value = mMap.front().second;
                mSize -= mMap.front().chargedSize;   // the put-time latch
                mMap.pop_front();
                mIndex.erase(key);
                mEvictionCount++;
            }

            entryRemoved(true, key, value, nullptr);
        }
    }

    /**
     * Removes the entry for key if it exists.
     * @return the previous value mapped by key, or a null V if there was none.
     */
    V remove(const K& key) {
        V previous;
        {
            std::lock_guard<std::mutex> lock(mMutex);
            int previousCharge = 0;
            previous = eraseByKey(key, &previousCharge);
            if (previous != nullptr) {
                mSize -= previousCharge;   // the removed entry's put-time latch
            }
        }

        if (previous != nullptr) {
            entryRemoved(false, key, previous, nullptr);
        }

        return previous;
    }

    /**
     * Called for entries that have been evicted or removed. This method is
     * invoked when a value is evicted to make space, removed by a call to
     * remove, or replaced by a call to put. The default implementation does
     * nothing.
     *
     * The method is called without synchronization: other threads may access
     * the cache while this method is executing.
     *
     * @param evicted true if the entry is being removed to make space, false
     *     if the removal was caused by a put or a remove.
     * @param newValue the new value for key, if it exists. If non-null, this
     *     removal was caused by a put or a get. Otherwise it was caused by an
     *     eviction or a remove.
     */
    virtual void entryRemoved(bool evicted, const K& key, V oldValue, V newValue) {
        (void)evicted; (void)key; (void)oldValue; (void)newValue;
    }

    /**
     * Called after a cache miss to compute a value for the corresponding key.
     * Returns the computed value or a null V if no value can be computed. The
     * default implementation returns null.
     *
     * The method is called without synchronization: other threads may access
     * the cache while this method is executing.
     */
    virtual V create(const K& key) {
        (void)key;
        return nullptr;
    }

    /**
     * Returns the size of the entry for key and value in user-defined units.
     * The default implementation returns 1 so that size is the number of
     * entries and maxSize is the maximum number of entries.
     *
     * An entry's size must not change while it is in the cache.
     */
    virtual int sizeOf(const K& key, V value) {
        (void)key; (void)value;
        return 1;
    }

    /**
     * Clear the cache, calling entryRemoved on each removed entry.
     */
    void evictAll() {
        trimToSize(-1); // -1 will evict 0-sized elements
    }

    /** For caches that do not override sizeOf, this returns the number of
     * entries. For all other caches, this returns the sum of the sizes of the
     * entries in this cache. */
    int size() const {
        std::lock_guard<std::mutex> lock(mMutex);
        return mSize;
    }

    /** For caches that do not override sizeOf, this returns the maximum
     * number of entries. For all other caches, this returns the maximum sum
     * of the sizes of the entries in this cache. */
    int maxSize() const {
        std::lock_guard<std::mutex> lock(mMutex);
        return mMaxSize;
    }

    /** Returns the number of times get returned a value that was already
     * present in the cache. */
    int hitCount() const {
        std::lock_guard<std::mutex> lock(mMutex);
        return mHitCount;
    }

    /** Returns the number of times get returned null or required a new value
     * to be created. */
    int missCount() const {
        std::lock_guard<std::mutex> lock(mMutex);
        return mMissCount;
    }

    /** Returns the number of times create returned a value. */
    int createCount() const {
        std::lock_guard<std::mutex> lock(mMutex);
        return mCreateCount;
    }

    /** Returns the number of times put was called. */
    int putCount() const {
        std::lock_guard<std::mutex> lock(mMutex);
        return mPutCount;
    }

    /** Returns the number of values that have been evicted. */
    int evictionCount() const {
        std::lock_guard<std::mutex> lock(mMutex);
        return mEvictionCount;
    }

    /** Java's snapshot(): a copy of the current contents, ordered from least
     * recently accessed to most recently accessed. */
    std::vector<std::pair<K, V>> snapshot() const {
        std::lock_guard<std::mutex> lock(mMutex);
        std::vector<std::pair<K, V>> out;
        out.reserve(mMap.size());
        for (const Entry& e : mMap) out.emplace_back(e.first, e.second);
        return out;
    }

    std::string toString() const {
        const int accesses = hitCount() + missCount();
        const int hitPercent = accesses != 0 ? (100 * hitCount() / accesses) : 0;
        char buf[96];
        snprintf(buf, sizeof(buf), "LruCache[maxSize=%d,hits=%d,misses=%d,hitRate=%d%%]",
                 maxSize(), hitCount(), missCount(), hitPercent);
        return std::string(buf);
    }

private:
    int safeSizeOf(const K& key, V value) {
        const int result = sizeOf(key, value);
        if (result < 0) {
            throw std::logic_error("Negative size");
        }
        return result;
    }

    // --- the LinkedHashMap access-order machinery, mutex held ---
    V findByKey(const K& key) {
        const auto idx = mIndex.find(key);
        if (idx == mIndex.end()) return nullptr;
        // accessOrder=true: move to the tail (most recent)
        mMap.splice(mMap.end(), mMap, idx->second);
        idx->second = std::prev(mMap.end());
        return mMap.back().second;
    }

    V putLocked(const K& key, V value, int charge, int* previousCharge = nullptr) {
        const auto idx = mIndex.find(key);
        if (idx != mIndex.end()) {
            V previous = idx->second->second;
            if (previousCharge != nullptr) {
                *previousCharge = idx->second->chargedSize;
            }
            mMap.erase(idx->second);           // re-append as newest (access order)
            mMap.push_back(Entry{key, value, charge});
            idx->second = std::prev(mMap.end());
            return previous;
        }
        mMap.push_back(Entry{key, value, charge});
        mIndex.emplace(key, std::prev(mMap.end()));
        return nullptr;
    }

    void unputLocked(const K& key, V previous, int charge) {
        // get()'s create-conflict undo: restore the pre-existing value AND
        // its put-time charge (putLocked handed it back in previousCharge).
        const auto idx = mIndex.find(key);
        if (idx != mIndex.end()) {
            idx->second->second = previous;
            idx->second->chargedSize = charge;
        }
    }

    V eraseByKey(const K& key, int* charged = nullptr) {
        const auto idx = mIndex.find(key);
        if (idx == mIndex.end()) return nullptr;
        V previous = idx->second->second;
        if (charged != nullptr) {
            *charged = idx->second->chargedSize;
        }
        mMap.erase(idx->second);
        mIndex.erase(idx);
        return previous;
    }
};

} // namespace cdroid
#endif/*__CDROID_CORE_LRUCACHE_H__*/
