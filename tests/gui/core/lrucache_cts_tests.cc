// AOSP CTS LruCacheTest, line-by-line port (android-37.2 android.util.LruCache).
// Original: cts/tests/tests/util/src/android/util/cts/LruCacheTest.java (401-526,
// Apache 2.0). The memlimiter campaign's layer-1 primitive — this suite pins the
// AOSP contract before any framework cache adopts it.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <core/lrucache.h>
#include <string>
#include <vector>

using namespace cdroid;

namespace {

using String = std::string;
using StringPtr = String*;

// CTS newCreatingCache(): create() returns "created-<key>" for multi-char keys.
class CreatingCache : public LruCache<String, StringPtr> {
public:
    using LruCache::LruCache;
    CreatingCache() : LruCache(3) {}
protected:
    StringPtr create(const String& key) override {
        if (key.size() > 1) {
            static thread_local String created;
            created = "created-" + key;
            return &created;
        }
        return nullptr;
    }
};

// CTS newRemovalLogCache(): entryRemoved appends "k=old" (evicted) or
// "k=old>new" (replaced/removed) to the log.
class RemovalLogCache : public LruCache<String, StringPtr> {
public:
    std::vector<String>* log;
    explicit RemovalLogCache(std::vector<String>* l) : LruCache(3), log(l) {}
protected:
    void entryRemoved(bool evicted, const String& key, StringPtr oldValue,
            StringPtr newValue) override {
        // Java's string concat renders a null operand as "null" — the CTS
        // expectations rely on it ("a=A>null" from remove, "a=A" from evict).
        const String oldS = oldValue ? *oldValue : "null";
        const String newS = newValue ? *newValue : "null";
        if (evicted) {
            log->push_back(key + "=" + oldS);
        } else {
            log->push_back(key + "=" + oldS + ">" + newS);
        }
    }
};

static void assertSnapshot(LruCache<String, StringPtr>& cache,
        const std::vector<std::pair<String, String>>& expect) {
    const auto snap = cache.snapshot();
    ASSERT_EQ(expect.size(), snap.size());
    for (size_t i = 0; i < expect.size(); ++i) {
        EXPECT_EQ(expect[i].first, snap[i].first);
        EXPECT_EQ(expect[i].second, *snap[i].second);
    }
}

// CTS assertStatistics: all five counters at once.
struct Expected {
    int create = 0, put = 0, hit = 0, miss = 0, eviction = 0;
    void check(LruCache<String, StringPtr>& cache) const {
        EXPECT_EQ(create, cache.createCount());
        EXPECT_EQ(put, cache.putCount());
        EXPECT_EQ(hit, cache.hitCount());
        EXPECT_EQ(miss, cache.missCount());
        EXPECT_EQ(eviction, cache.evictionCount());
    }
};

class LruCacheCts : public testing::Test {
protected:
    // Fresh values: AOSP's boxed literals; the cache contract never deletes,
    // so plain heap strings owned by the test are exact.
    static String* s(const char* v) { return new String(v); }
    static void freeAll(const std::vector<String*>& v) {
        for (String* p : v) delete p;
    }
};

// testStatistics
TEST_F(LruCacheCts, Statistics) {
    LruCache<String, StringPtr> cache(3);
    Expected e;

    String* A = s("A"); String* B = s("B"); String* C = s("C");
    String* D = s("D"); String* E = s("E");

    (void)cache.put("a", A); e.put++;
    e.check(cache);
    EXPECT_EQ(A, cache.get("a")); e.hit++;
    e.check(cache);
    assertSnapshot(cache, {{"a", "A"}});

    (void)cache.put("b", B); e.put++;
    e.check(cache);
    EXPECT_EQ(A, cache.get("a")); e.hit++;
    EXPECT_EQ(B, cache.get("b")); e.hit++;
    e.check(cache);
    assertSnapshot(cache, {{"a", "A"}, {"b", "B"}});

    (void)cache.put("c", C); e.put++;
    e.check(cache);
    EXPECT_EQ(A, cache.get("a")); e.hit++;
    EXPECT_EQ(B, cache.get("b")); e.hit++;
    EXPECT_EQ(C, cache.get("c")); e.hit++;
    e.check(cache);
    assertSnapshot(cache, {{"a", "A"}, {"b", "B"}, {"c", "C"}});

    (void)cache.put("d", D); e.put++;
    e.eviction++;   // a should have been evicted
    e.check(cache);
    EXPECT_EQ(nullptr, cache.get("a")); e.miss++;
    EXPECT_EQ(B, cache.get("b")); e.hit++;
    EXPECT_EQ(C, cache.get("c")); e.hit++;
    EXPECT_EQ(D, cache.get("d")); e.hit++;
    EXPECT_EQ(B, cache.get("b")); e.hit++;
    EXPECT_EQ(C, cache.get("c")); e.hit++;
    e.check(cache);
    assertSnapshot(cache, {{"d", "D"}, {"b", "B"}, {"c", "C"}});

    (void)cache.put("e", E); e.put++;
    e.eviction++;   // d should have been evicted
    e.check(cache);
    EXPECT_EQ(nullptr, cache.get("d")); e.miss++;
    EXPECT_EQ(nullptr, cache.get("a")); e.miss++;
    EXPECT_EQ(E, cache.get("e")); e.hit++;
    EXPECT_EQ(B, cache.get("b")); e.hit++;
    EXPECT_EQ(C, cache.get("c")); e.hit++;
    e.check(cache);
    assertSnapshot(cache, {{"e", "E"}, {"b", "B"}, {"c", "C"}});

    cache.evictAll();
    freeAll({A, B, C, D, E});
}

// testCreateOnCacheMiss
TEST_F(LruCacheCts, CreateOnCacheMiss) {
    CreatingCache cache;
    StringPtr created = cache.get("aa");
    ASSERT_NE(nullptr, created);
    EXPECT_EQ("created-aa", *created);
}

// testNoCreateOnCacheHit
TEST_F(LruCacheCts, NoCreateOnCacheHit) {
    CreatingCache cache;
    String putA("put-aa");
    cache.put("aa", &putA);
    EXPECT_EQ(&putA, cache.get("aa"));
}

// testConstructorDoesNotAllowZeroCacheSize
TEST_F(LruCacheCts, ConstructorDoesNotAllowZeroCacheSize) {
    EXPECT_THROW((LruCache<String, StringPtr>(0)), std::invalid_argument);
}

// testCannotPutNullValue
TEST_F(LruCacheCts, CannotPutNullValue) {
    LruCache<String, StringPtr> cache(3);
    EXPECT_THROW(cache.put("a", nullptr), std::invalid_argument);
}

// testEvictionWithSingletonCache
TEST_F(LruCacheCts, EvictionWithSingletonCache) {
    LruCache<String, StringPtr> cache(1);
    String A("A"), B("B");
    cache.put("a", &A);
    cache.put("b", &B);
    assertSnapshot(cache, {{"b", "B"}});
}

// testEntryEvictedWhenFull
TEST_F(LruCacheCts, EntryEvictedWhenFull) {
    std::vector<String> log;
    RemovalLogCache cache(&log);
    String A("A"), B("B"), C("C"), D("D");
    cache.put("a", &A);
    cache.put("b", &B);
    cache.put("c", &C);
    EXPECT_TRUE(log.empty());
    cache.put("d", &D);
    EXPECT_EQ((std::vector<String>{"a=A"}), log);
}

// testPutCauseEviction: replacing a value doesn't evict but brings the
// replaced entry to the front (java:192-203).
TEST_F(LruCacheCts, PutCauseEviction) {
    std::vector<String> log;
    RemovalLogCache cache(&log);
    String A("A"), B("B"), C("C"), B2("B2");
    cache.put("a", &A);
    cache.put("b", &B);
    cache.put("c", &C);
    cache.put("b", &B2);
    EXPECT_EQ((std::vector<String>{"b=B>B2"}), log);
    assertSnapshot(cache, {{"a", "A"}, {"c", "C"}, {"b", "B2"}});
}

// testCustomSizesImpactsSize (sizeOf override)
TEST_F(LruCacheCts, CustomSizesImpactsSize) {
    class LenCache : public LruCache<String, StringPtr> {
    public:
        using LruCache::LruCache;
    protected:
        int sizeOf(const String& key, StringPtr value) override {
            return (int)key.size() + (int)value->size();
        }
    };
    LenCache cache(10);
    String A("AA"), B("BBBB"), empty("");
    EXPECT_EQ(0, cache.size());
    cache.put("a", &A);
    EXPECT_EQ(3, cache.size());
    cache.put("b", &B);
    EXPECT_EQ(8, cache.size());
    cache.put("a", &empty);
    EXPECT_EQ(6, cache.size());
}

// testEvictionWithCustomSizes (java:222-251)
TEST_F(LruCacheCts, EvictionWithCustomSizes) {
    class ValueLenCache : public LruCache<String, StringPtr> {
    public:
        using LruCache::LruCache;
    protected:
        int sizeOf(const String&, StringPtr value) override {
            return (int)value->size();
        }
    };
    ValueLenCache cache(4);
    String AAAA("AAAA"), BBBB("BBBB"), CC("CC"), DD("DD"), E("E"), F("F"),
           G("G"), H("H"), III("III"), JJJ("JJJ");
    cache.put("a", &AAAA);
    assertSnapshot(cache, {{"a", "AAAA"}});
    cache.put("b", &BBBB);   // should evict a
    assertSnapshot(cache, {{"b", "BBBB"}});
    cache.put("c", &CC);     // should evict b
    assertSnapshot(cache, {{"c", "CC"}});
    cache.put("d", &DD);
    assertSnapshot(cache, {{"c", "CC"}, {"d", "DD"}});
    cache.put("e", &E);      // should evict c
    assertSnapshot(cache, {{"d", "DD"}, {"e", "E"}});
    cache.put("f", &F);
    assertSnapshot(cache, {{"d", "DD"}, {"e", "E"}, {"f", "F"}});
    cache.put("g", &G);      // should evict d
    assertSnapshot(cache, {{"e", "E"}, {"f", "F"}, {"g", "G"}});
    cache.put("h", &H);
    assertSnapshot(cache, {{"e", "E"}, {"f", "F"}, {"g", "G"}, {"h", "H"}});
    cache.put("i", &III);    // should evict e, f, and g
    assertSnapshot(cache, {{"h", "H"}, {"i", "III"}});
    cache.put("j", &JJJ);    // should evict h and i
    assertSnapshot(cache, {{"j", "JJJ"}});
}

/* testEvictionThrowsWhenSizesAreInconsistent (java:252-274) — INTENTIONAL
 * DIVERGENCE, re-pinned to the port's contract: AOSP re-calls sizeOf at
 * removal, so a value mutated behind the cache's back drifts size and the
 * eviction throws IllegalStateException (java:273). The port's cache LATCHES
 * each entry's put-time charge (see lrucache.h Entry::chargedSize — the
 * DrawableCache byte budget deliberately reads live raster accounting that
 * grows post-put, VectorDrawableState's bake on first draw; the AOSP
 * invariant kept killing printerdemo/widgetsDemo on every locale churn).
 * So the drift this AOSP case manufactures is now TOLERATED: nothing throws,
 * the accounting subtracts exactly the put-time charge, and evictAll returns
 * size() to a clean 0. The trimToSize invariant check stays as an internal
 * tripwire (it can only trip on a genuine cache bug now, not sizeOf drift). */
TEST_F(LruCacheCts, LatchedChargeToleratesMutatedValueSizes) {
    class FirstIntCache : public LruCache<String, String*> {
    public:
        using LruCache::LruCache;
    protected:
        int sizeOf(const String&, String* value) override {
            return (*value)[0] - '0';
        }
    };
    FirstIntCache cache(4);
    String a("4");
    cache.put("a", &a);
    EXPECT_EQ(4, cache.size());
    a[0] = '1';              // same mutation the AOSP case uses to drift size
    EXPECT_EQ(4, cache.size());   // the latch still carries the put-time 4
    String two("2");
    cache.put("b", &two);   // 4(latched a) + 2 > 4: evicts a by its LATCH, no throw
    EXPECT_EQ(2, cache.size());   // exact accounting, never negative
    cache.evictAll();        // "may be -1 to evict even 0-sized elements"
    EXPECT_EQ(0, cache.size());   // clean zero — the invariant holds by construction
}

// testEvictionThrowsWhenSizesAreNegative (java:275-294)
TEST_F(LruCacheCts, EvictionThrowsWhenSizesAreNegative) {
    class NegCache : public LruCache<String, StringPtr> {
    public:
        using LruCache::LruCache;
    protected:
        int sizeOf(const String&, StringPtr) override { return -1; }
    };
    NegCache cache(4);
    String A("A");
    EXPECT_THROW(cache.put("a", &A), std::logic_error);
}

// testDifferentElementSizes (java:295-312): naive one-at-a-time eviction is
// insufficient — a small element may not make room for a large one.
TEST_F(LruCacheCts, DifferentElementSizes) {
    class ValueLenCache : public LruCache<String, StringPtr> {
    public:
        using LruCache::LruCache;
    protected:
        int sizeOf(const String&, StringPtr value) override {
            return (int)value->size();
        }
    };
    ValueLenCache cache(10);
    String one("1"), big("12345678");
    cache.put("a", &one);
    cache.put("b", &big);
    cache.put("c", &one);
    assertSnapshot(cache, {{"a", "1"}, {"b", "12345678"}, {"c", "1"}});
    String big2("12345678");
    cache.put("d", &big2);   // should evict a and b
    assertSnapshot(cache, {{"c", "1"}, {"d", "12345678"}});
    String big3("12345678");
    cache.put("e", &big3);   // should evict c and d
    assertSnapshot(cache, {{"e", "12345678"}});
}

// testEvictAll
TEST_F(LruCacheCts, EvictAll) {
    std::vector<String> log;
    RemovalLogCache cache(&log);
    String A("A"), B("B"), C("C");
    cache.put("a", &A);
    cache.put("b", &B);
    cache.put("c", &C);
    cache.evictAll();
    EXPECT_EQ(0, cache.size());
    EXPECT_EQ((std::vector<String>{"a=A", "b=B", "c=C"}), log);
}

// testEvictAllEvictsSizeZeroElements
TEST_F(LruCacheCts, EvictAllEvictsSizeZeroElements) {
    class ZeroCache : public LruCache<String, StringPtr> {
    public:
        using LruCache::LruCache;
    protected:
        int sizeOf(const String&, StringPtr) override { return 0; }
    };
    ZeroCache cache(10);
    String A("A"), B("B");
    cache.put("a", &A);
    cache.put("b", &B);
    cache.evictAll();
    assertSnapshot(cache, {});
}

// testRemoveWithCustomSizes
TEST_F(LruCacheCts, RemoveWithCustomSizes) {
    class ValueLenCache : public LruCache<String, StringPtr> {
    public:
        using LruCache::LruCache;
    protected:
        int sizeOf(const String&, StringPtr value) override {
            return (int)value->size();
        }
    };
    ValueLenCache cache(10);
    String six("123456"), four("1234");
    cache.put("a", &six);
    cache.put("b", &four);
    (void)cache.remove("a");
    EXPECT_EQ(4, cache.size());
}

// testRemoveAbsentElement
TEST_F(LruCacheCts, RemoveAbsentElement) {
    LruCache<String, StringPtr> cache(10);
    String A("A"), B("B");
    cache.put("a", &A);
    cache.put("b", &B);
    EXPECT_EQ(nullptr, cache.remove("c"));
    EXPECT_EQ(2, cache.size());
}

// testRemoveCallsEntryRemoved
TEST_F(LruCacheCts, RemoveCallsEntryRemoved) {
    std::vector<String> log;
    RemovalLogCache cache(&log);
    String A("A");
    cache.put("a", &A);
    (void)cache.remove("a");
    EXPECT_EQ((std::vector<String>{"a=A>null"}), log);
}

// testPutCallsEntryRemoved
TEST_F(LruCacheCts, PutCallsEntryRemoved) {
    std::vector<String> log;
    RemovalLogCache cache(&log);
    String A("A"), A2("A2");
    cache.put("a", &A);
    cache.put("a", &A2);
    EXPECT_EQ((std::vector<String>{"a=A>A2"}), log);
}

// testEntryRemovedIsCalledWithoutSynchronization (java:389-406): the hook may
// re-enter the cache — AOSP's "without synchronization" guarantee. A
// std::mutex is non-recursive, so re-entrant get() inside entryRemoved would
// deadlock if the port held the lock; this pins that it does NOT.
TEST_F(LruCacheCts, EntryRemovedIsCalledWithoutSynchronization) {
    class ReentrantCache : public LruCache<String, StringPtr> {
    public:
        using LruCache::LruCache;
        bool sawSelf = false;
    protected:
        void entryRemoved(bool, const String&, StringPtr, StringPtr) override {
            if (get("nonexistent") != nullptr) {}   // re-enter: must not deadlock
            sawSelf = true;
        }
    };
    ReentrantCache cache(3);
    String A("A"), A2("A2"), B("B"), C("C"), D("D");
    cache.put("a", &A);
    cache.put("a", &A2);   // replaced
    cache.put("b", &B);
    cache.put("c", &C);
    cache.put("d", &D);    // single eviction
    (void)cache.remove("a");   // removed
    cache.evictAll();      // multiple eviction
    EXPECT_TRUE(cache.sawSelf);
}

// testCreateWithConcurrentPut (java:424-446): a value added while create()
// works — the map value wins, the created value is released via entryRemoved.
TEST_F(LruCacheCts, CreateWithConcurrentPut) {
    class ConcurrentPutCache : public LruCache<String, StringPtr> {
    public:
        using LruCache::LruCache;
        std::vector<String>* log;
        explicit ConcurrentPutCache(std::vector<String>* l) : LruCache(3), log(l) {}
    protected:
        StringPtr create(const String& key) override {
            String* B = new String("B");
            put(key, B);        // the "concurrent" put, inside create
            return new String("A");
        }
        void entryRemoved(bool, const String& key, StringPtr oldValue,
                StringPtr newValue) override {
            log->push_back(key + "=" + *oldValue + ">" + *newValue);
        }
    };
    std::vector<String> log;
    ConcurrentPutCache cache(&log);
    StringPtr got = cache.get("a");
    ASSERT_NE(nullptr, got);
    EXPECT_EQ("B", *got);
    EXPECT_EQ((std::vector<String>{"a=A>B"}), log);
}

// testCreateWithConcurrentCreate (java:447-476): two creates race — the first
// create's get() triggers the second, the second's value wins (it landed in
// the map first), the first is released via entryRemoved.
TEST_F(LruCacheCts, CreateWithConcurrentCreate) {
    class NestedCreateCache : public LruCache<String, String*> {
    public:
        using LruCache::LruCache;
        std::vector<String>* log;
        explicit NestedCreateCache(std::vector<String>* l) : LruCache(3), log(l) {}
        int callCount = 0;
    protected:
        String* create(const String& key) override {
            if (callCount++ == 0) {
                String* existing = get(key);   // nested create path
                EXPECT_NE(nullptr, existing);
                if (existing) EXPECT_EQ("2", *existing);
                return new String("1");
            }
            return new String("2");
        }
        void entryRemoved(bool, const String& key, String* oldValue,
                String* newValue) override {
            log->push_back(key + "=" + *oldValue + ">" + *newValue);
        }
    };
    std::vector<String> log;
    NestedCreateCache cache(&log);
    String* got = cache.get("a");
    ASSERT_NE(nullptr, got);
    EXPECT_EQ("2", *got);
    EXPECT_EQ((std::vector<String>{"a=1>2"}), log);
}

} // namespace
