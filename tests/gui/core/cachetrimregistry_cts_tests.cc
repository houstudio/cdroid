/*********************************************************************************
 * CacheTrimRegistry + CacheRegistry + MemoryTag unit tests — the memlimiter
 * campaign's P2 (trim broadcast) and P0 (accounting) primitives, landed
 * UNWIRED per user directive: nothing in the framework registers or charges
 * yet, so these tests exercise the machinery itself.
 *
 * Not an AOSP CTS port — upstream dispatches trim from system_server, which
 * the port has no counterpart of; the CONTRACTS here are the port's own,
 * AOSP-anchored where they exist (ComponentCallbacks2 levels and dispatch
 * semantics; MemoryLimiter's tag-domain model).
 *********************************************************************************/
#include <gtest/gtest.h>
#include <cdroid.h>
#include <core/cachetrimregistry.h>
#include <core/memorytag.h>
#include <atomic>
#include <string>
#include <thread>
#include <vector>

using namespace cdroid;

namespace {

class TrimRegistryTest : public testing::Test {
protected:
    void SetUp() override {
        // The registry is process-global; each test starts from a known
        // listener set by dropping every handle it created.
    }
    // No global teardown: OTHER suites may hold handles; count assertions are
    // written as DELTAS, never absolutes.
};

// ComponentCallbacks2 levels preserve AOSP numeric values — caches switch on
// these; a renumbering would silently re-route every future switch.
TEST_F(TrimRegistryTest, TrimLevelsMatchAOSPValues) {
    EXPECT_EQ(5,  CacheTrimRegistry::TRIM_MEMORY_RUNNING_MODERATE);
    EXPECT_EQ(10, CacheTrimRegistry::TRIM_MEMORY_RUNNING_LOW);
    EXPECT_EQ(15, CacheTrimRegistry::TRIM_MEMORY_RUNNING_CRITICAL);
    EXPECT_EQ(20, CacheTrimRegistry::TRIM_MEMORY_UI_HIDDEN);
    EXPECT_EQ(40, CacheTrimRegistry::TRIM_MEMORY_BACKGROUND);
    EXPECT_EQ(60, CacheTrimRegistry::TRIM_MEMORY_MODERATE);
    EXPECT_EQ(80, CacheTrimRegistry::TRIM_MEMORY_COMPLETE);
}

// Register -> trim reaches the listener with the level; unregister by the
// IDENTITY copy -> the listener detaches (AOSP unregisterComponentCallbacks).
TEST_F(TrimRegistryTest, RegisterReceivesAndDetachStops) {
    std::atomic<int> got{-1};
    CacheTrimRegistry::Listener listener([&](int level) { got = level; });
    CacheTrimRegistry::registerListener(listener);
    const size_t before = CacheTrimRegistry::listenerCount();
    CacheTrimRegistry::trim(CacheTrimRegistry::TRIM_MEMORY_BACKGROUND);
    EXPECT_EQ(CacheTrimRegistry::TRIM_MEMORY_BACKGROUND, got.load());
    CacheTrimRegistry::unregisterListener(listener);   // identity detach
    CacheTrimRegistry::trim(CacheTrimRegistry::TRIM_MEMORY_COMPLETE);
    // No further dispatch to the detached listener; count back to baseline.
    EXPECT_GE(before, 1u);
    EXPECT_LT(CacheTrimRegistry::listenerCount(), before);
}

// Unregister with a DIFFERENT-identity lambda is a no-op (identity model:
// CallbackBase compares shared functor identity, not behavior).
TEST_F(TrimRegistryTest, ExplicitUnregister) {
    size_t before = CacheTrimRegistry::listenerCount();
    CacheTrimRegistry::Listener a([](int) {});
    CacheTrimRegistry::registerListener(a);
    EXPECT_EQ(before + 1, CacheTrimRegistry::listenerCount());
    CacheTrimRegistry::unregisterListener(a);
    EXPECT_EQ(before, CacheTrimRegistry::listenerCount());
    // A fresh lambda never shares a with a's identity: no-op.
    CacheTrimRegistry::unregisterListener(CacheTrimRegistry::Listener([](int) {}));
    EXPECT_EQ(before, CacheTrimRegistry::listenerCount());
}

// All levels broadcast through: the seven AOSP levels reach listeners as-is.
TEST_F(TrimRegistryTest, AllLevelsDispatch) {
    std::vector<int> levels;
    CacheTrimRegistry::Listener listener([&](int level) { levels.push_back(level); });
    CacheTrimRegistry::registerListener(listener);
    for (int lv : {5, 10, 15, 20, 40, 60, 80}) {
        CacheTrimRegistry::trim(lv);
    }
    EXPECT_EQ((std::vector<int>{5, 10, 15, 20, 40, 60, 80}), levels);
    CacheTrimRegistry::unregisterListener(listener);
}

// A listener unregistering ITSELF from inside its own callback is legal
// (AOSP dispatch semantics); it affects the NEXT trim, not this dispatch.
TEST_F(TrimRegistryTest, SelfUnregisterInsideDispatch) {
    int calls = 0;
    CacheTrimRegistry::Listener listener([&](int) {
        calls++;
        CacheTrimRegistry::unregisterListener(listener);   // self-detach by identity
    });
    CacheTrimRegistry::registerListener(listener);
    CacheTrimRegistry::trim(CacheTrimRegistry::TRIM_MEMORY_UI_HIDDEN);
    CacheTrimRegistry::trim(CacheTrimRegistry::TRIM_MEMORY_UI_HIDDEN);
    EXPECT_EQ(1, calls) << "the self-unregistered listener received a second trim";
}

// Registration order is the dispatch order (AOSP's list order).
TEST_F(TrimRegistryTest, DispatchOrderIsRegistrationOrder) {
    std::vector<int> seq;
    std::vector<CacheTrimRegistry::Listener> listeners;
    for (int i : {1, 2, 3}) {
        listeners.push_back(CacheTrimRegistry::Listener([&, i](int) { seq.push_back(i); }));
        CacheTrimRegistry::registerListener(listeners.back());
    }
    CacheTrimRegistry::trim(20);
    EXPECT_EQ((std::vector<int>{1, 2, 3}), seq);
    CacheTrimRegistry::trim(20);
    EXPECT_EQ((std::vector<int>{1, 2, 3, 1, 2, 3}), seq);
    for (auto& l : listeners) CacheTrimRegistry::unregisterListener(l);
}

// Cross-thread register/unregister during dispatch stays consistent
// (registry lock vs dispatch outside it).
TEST_F(TrimRegistryTest, ConcurrentRegisterDuringTrim) {
    std::atomic<int> received{0};
    CacheTrimRegistry::Listener keeper([&](int) { received++; });
    CacheTrimRegistry::registerListener(keeper);
    std::thread churner([&] {
        for (int i = 0; i < 200; ++i) {
            CacheTrimRegistry::Listener ephemeral([](int) {});
            CacheTrimRegistry::registerListener(ephemeral);
            CacheTrimRegistry::unregisterListener(ephemeral);
        }
    });
    for (int i = 0; i < 200; ++i) {
        CacheTrimRegistry::trim(20);
    }
    churner.join();
    EXPECT_EQ(200, received.load());
    // The registry would outlive this test's stack frame holding keeper's
    // by-ref capture — any later trim() (e.g. a typeface-eviction test) wrote
    // into the dead frame (ASan stack-buffer-overflow).
    CacheTrimRegistry::unregisterListener(keeper);
}

// ---- CacheRegistry (the named-cache accounting + trimAll face) ------------

class CacheRegistryTest : public testing::Test {};

TEST_F(CacheRegistryTest, AddReportTrimRemove) {
    uint64_t reported = 1234;
    int trimmed = -1;
    CacheReportEntry entry;
    entry.name = "test-cache-alpha";
    entry.bytes = [&] { return reported; };
    entry.trim = [&](int level) { trimmed = level; };
    const size_t before = CacheRegistry::cacheCount();
    CacheRegistry::add(entry);
    EXPECT_EQ(before + 1, CacheRegistry::cacheCount());

    CacheRegistry::trimAll(CacheTrimRegistry::TRIM_MEMORY_MODERATE);
    EXPECT_EQ(CacheTrimRegistry::TRIM_MEMORY_MODERATE, trimmed);

    CacheRegistry::remove(entry);
    EXPECT_EQ(before, CacheRegistry::cacheCount());
}

// Same-OBJECT add replaces (registering the same cache twice stays one entry);
// a DIFFERENT object with the same NAME is a distinct cache (identity, not
// the log label, is the key).
TEST_F(CacheRegistryTest, SameObjectReplaces) {
    int a = 0, b = 0;
    CacheReportEntry first;
    first.name = "dup-cache";
    first.bytes = [&] { return 1u; };
    first.trim = [&](int) { a++; };
    CacheRegistry::add(first);
    const size_t afterFirst = CacheRegistry::cacheCount();

    CacheReportEntry second;   // same name, different EventSet identity
    second.name = "dup-cache";
    second.bytes = [&] { return 2u; };
    second.trim = [&](int) { b++; };
    CacheRegistry::add(second);
    EXPECT_EQ(afterFirst + 1, CacheRegistry::cacheCount())
            << "a different cache object with a reused name must be its own entry";

    CacheRegistry::trimAll(20);
    EXPECT_EQ(1, a);
    EXPECT_EQ(1, b);

    // Re-adding the SAME object refreshes its slots in place (one entry).
    CacheReportEntry refreshed;   // copies of FIRST share its identity
    refreshed = first;
    refreshed.bytes = [&] { return 3u; };
    CacheRegistry::add(refreshed);
    EXPECT_EQ(afterFirst + 1, CacheRegistry::cacheCount())
            << "re-registering the same cache object created a second entry";

    CacheRegistry::remove(first);
    CacheRegistry::remove(second);
    EXPECT_EQ(afterFirst - 1, CacheRegistry::cacheCount());
}

// remove of an unregistered identity is a no-op.
TEST_F(CacheRegistryTest, RemoveAbsentIsNoOp) {
    const size_t n = CacheRegistry::cacheCount();
    CacheReportEntry stranger;
    stranger.name = "no-such-cache-ever";
    CacheRegistry::remove(stranger);
    EXPECT_EQ(n, CacheRegistry::cacheCount());
}

// ---- MemoryTag ---------------------------------------------------------------

class MemoryTagTest : public testing::Test {
protected:
    void SetUp() override {
        MemoryTagRegistry::resetCountersForTest();
    }
};

TEST_F(MemoryTagTest, AddSubTracksBytesAndObjects) {
    MemoryTag* t = MemoryTagRegistry::findOrCreate("test-tag-a");
    t->add(100);
    EXPECT_EQ(100u, t->currentBytes());
    EXPECT_EQ(1u, t->currentObjects());
    t->add(50);
    EXPECT_EQ(150u, t->currentBytes());
    EXPECT_EQ(2u, t->currentObjects());
    t->sub(150);   // one free of the merged block — the object count follows
                    // the CALL count (one add = one object live), not byte math
    EXPECT_EQ(0u, t->currentBytes());
    EXPECT_EQ(1u, t->currentObjects()) << "sub() drops one object per call";
}

TEST_F(MemoryTagTest, BulkVariants) {
    MemoryTag* t = MemoryTagRegistry::findOrCreate("test-tag-bulk");
    t->addBulk(1000, 10);
    EXPECT_EQ(1000u, t->currentBytes());
    EXPECT_EQ(10u, t->currentObjects());
    t->subBulk(600, 6);
    EXPECT_EQ(400u, t->currentBytes());
    EXPECT_EQ(4u, t->currentObjects());
}

TEST_F(MemoryTagTest, HighWaterRatchets) {
    MemoryTag* t = MemoryTagRegistry::findOrCreate("test-tag-hw");
    t->add(100);
    t->add(100);
    EXPECT_EQ(200u, t->peakBytes());
    t->sub(200);
    EXPECT_EQ(200u, t->peakBytes()) << "high-water fell with the balance";
    t->add(50);
    EXPECT_EQ(200u, t->peakBytes()) << "smaller charge lowered the high-water";
}

TEST_F(MemoryTagTest, RegistryCanonicalizesByName) {
    MemoryTag* a = MemoryTagRegistry::findOrCreate("test-tag-canonical");
    MemoryTag* b = MemoryTagRegistry::findOrCreate("test-tag-canonical");
    EXPECT_EQ(a, b) << "two findOrCreate calls for one name made two tags";
    a->add(7);
    EXPECT_EQ(7u, b->currentBytes()) << "the duplicate tag did not share state";
    const size_t before = MemoryTagRegistry::tagCount();
    MemoryTagRegistry::findOrCreate("test-tag-canonical");
    EXPECT_EQ(before, MemoryTagRegistry::tagCount())
            << "re-lookup created a registry entry";
}

TEST_F(MemoryTagTest, ReportListsTagsWithCounters) {
    MemoryTag* t = MemoryTagRegistry::findOrCreate("test-tag-report");
    t->add(42);
    auto entries = MemoryTagRegistry::report();
    bool found = false;
    for (const auto& e : entries) {
        if (e.name == "test-tag-report") {
            found = true;
            EXPECT_EQ(42u, e.bytes);
        }
    }
    EXPECT_TRUE(found);
}

// The RAII charge: add on construction, sub on scope exit.
TEST_F(MemoryTagTest, ScopeChargeBalances) {
    MemoryTag* t = MemoryTagRegistry::findOrCreate("test-tag-charge");
    {
        MemoryTagCharge charge(t, 999);
        EXPECT_EQ(999u, t->currentBytes());
    }
    EXPECT_EQ(0u, t->currentBytes()) << "the scope charge did not unwind";
}

// Multi-threaded add/sub converges to zero (relaxed atomics balance).
TEST_F(MemoryTagTest, ConcurrentAddSubConverges) {
    MemoryTag* t = MemoryTagRegistry::findOrCreate("test-tag-concurrent");
    std::vector<std::thread> threads;
    for (int th = 0; th < 4; ++th) {
        threads.emplace_back([t] {
            for (int i = 0; i < 2500; ++i) {
                t->add(8);
                t->sub(8);
            }
        });
    }
    for (auto& th : threads) th.join();
    EXPECT_EQ(0u, t->currentBytes());
    EXPECT_EQ(0u, t->currentObjects());
}

// ---- MemoryTagBySurface (the shared-pixel guard) ---------------------------

class MemoryTagBySurfaceTest : public testing::Test {
protected:
    void SetUp() override {
        MemoryTagRegistry::resetCountersForTest();
    }
};

// First adoption charges; the second adoption of the SAME surface (a RefPtr
// state copy) takes a reference, not a second charge.
TEST_F(MemoryTagBySurfaceTest, SharedSurfaceChargesOnce) {
    MemoryTag* t = MemoryTagRegistry::findOrCreate("test-surface-tag");
    int fakeSurface = 0;
    MemoryTagBySurface::charge(t, &fakeSurface, 1000);
    EXPECT_EQ(1000u, t->currentBytes());
    MemoryTagBySurface::charge(t, &fakeSurface, 1000);   // state copy
    EXPECT_EQ(1000u, t->currentBytes()) << "re-adoption double-charged shared pixels";
    MemoryTagBySurface::release(t, &fakeSurface);        // one holder drops
    EXPECT_EQ(1000u, t->currentBytes()) << "the last-holder rule uncharged early";
    MemoryTagBySurface::release(t, &fakeSurface);        // last holder
    EXPECT_EQ(0u, t->currentBytes());
}

// Two distinct surfaces are two charges.
TEST_F(MemoryTagBySurfaceTest, DistinctSurfacesBothCharge) {
    MemoryTag* t = MemoryTagRegistry::findOrCreate("test-surface-tag-2");
    int a = 0, b = 0;
    MemoryTagBySurface::charge(t, &a, 100);
    MemoryTagBySurface::charge(t, &b, 200);
    EXPECT_EQ(300u, t->currentBytes());
    MemoryTagBySurface::release(t, &a);
    EXPECT_EQ(200u, t->currentBytes());
}

// Release of a never-charged pair is a no-op (drop safety).
TEST_F(MemoryTagBySurfaceTest, ReleaseUnknownIsNoOp) {
    MemoryTag* t = MemoryTagRegistry::findOrCreate("test-surface-tag-3");
    int a = 0;
    MemoryTagBySurface::release(t, &a);
    EXPECT_EQ(0u, t->currentBytes());
}

} // namespace
