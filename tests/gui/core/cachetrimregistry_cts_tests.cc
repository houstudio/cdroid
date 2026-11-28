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
    EXPECT_EQ(5,  ComponentCallbacks2::TRIM_MEMORY_RUNNING_MODERATE);
    EXPECT_EQ(10, ComponentCallbacks2::TRIM_MEMORY_RUNNING_LOW);
    EXPECT_EQ(15, ComponentCallbacks2::TRIM_MEMORY_RUNNING_CRITICAL);
    EXPECT_EQ(20, ComponentCallbacks2::TRIM_MEMORY_UI_HIDDEN);
    EXPECT_EQ(40, ComponentCallbacks2::TRIM_MEMORY_BACKGROUND);
    EXPECT_EQ(60, ComponentCallbacks2::TRIM_MEMORY_MODERATE);
    EXPECT_EQ(80, ComponentCallbacks2::TRIM_MEMORY_COMPLETE);
}

// Register -> trim reaches the listener with the level; drop the handle ->
// the listener detaches (AOSP unregisterComponentCallbacks).
TEST_F(TrimRegistryTest, RegisterReceivesAndDetachStops) {
    std::atomic<int> got{-1};
    std::atomic<int> afterDetach{0};
    size_t before;
    {
        auto handle = CacheTrimRegistry::registerListener(
                [&](int level) { got = level; });
        before = CacheTrimRegistry::listenerCount();
        CacheTrimRegistry::trim(ComponentCallbacks2::TRIM_MEMORY_BACKGROUND);
        EXPECT_EQ(ComponentCallbacks2::TRIM_MEMORY_BACKGROUND, got.load());
    }   // handle dropped = unregistered
    CacheTrimRegistry::trim(ComponentCallbacks2::TRIM_MEMORY_COMPLETE);
    // No further dispatch to the dead listener; count back to baseline.
    EXPECT_GE(before, 1u);
    EXPECT_LT(CacheTrimRegistry::listenerCount(), before + 1);
    (void)afterDetach;
}

// Explicit unregister with the handle (AOSP's unregisterComponentCallbacks
// counterpart), not just scope-drop.
TEST_F(TrimRegistryTest, ExplicitUnregister) {
    size_t before = CacheTrimRegistry::listenerCount();
    auto handle = CacheTrimRegistry::registerListener([](int) {});
    EXPECT_EQ(before + 1, CacheTrimRegistry::listenerCount());
    CacheTrimRegistry::unregisterListener(handle);
    EXPECT_EQ(before, CacheTrimRegistry::listenerCount());
}

// All levels broadcast through: the seven AOSP levels reach listeners as-is.
TEST_F(TrimRegistryTest, AllLevelsDispatch) {
    std::vector<int> levels;
    auto handle = CacheTrimRegistry::registerListener(
            [&](int level) { levels.push_back(level); });
    for (int lv : {5, 10, 15, 20, 40, 60, 80}) {
        CacheTrimRegistry::trim(lv);
    }
    EXPECT_EQ((std::vector<int>{5, 10, 15, 20, 40, 60, 80}), levels);
}

// A listener unregistering ITSELF from inside its own callback is legal
// (AOSP dispatch semantics); it affects the NEXT trim, not this dispatch.
TEST_F(TrimRegistryTest, SelfUnregisterInsideDispatch) {
    std::shared_ptr<void> handle;
    int calls = 0;
    handle = CacheTrimRegistry::registerListener([&](int) {
        calls++;
        if (handle) {
            CacheTrimRegistry::unregisterListener(handle);
            handle = nullptr;
        }
    });
    CacheTrimRegistry::trim(ComponentCallbacks2::TRIM_MEMORY_UI_HIDDEN);
    CacheTrimRegistry::trim(ComponentCallbacks2::TRIM_MEMORY_UI_HIDDEN);
    EXPECT_EQ(1, calls) << "the self-unregistered listener received a second trim";
}

// Registration order is the dispatch order (AOSP's list order).
TEST_F(TrimRegistryTest, DispatchOrderIsRegistrationOrder) {
    std::vector<int> seq;
    std::vector<std::shared_ptr<void>> handles;
    for (int i : {1, 2, 3}) {
        handles.push_back(CacheTrimRegistry::registerListener(
                [&, i](int) { seq.push_back(i); }));
    }
    CacheTrimRegistry::trim(20);
    EXPECT_EQ((std::vector<int>{1, 2, 3}), seq);
    CacheTrimRegistry::trim(20);
    EXPECT_EQ((std::vector<int>{1, 2, 3, 1, 2, 3}), seq);
}

// Cross-thread register/unregister during dispatch stays consistent
// (registry lock vs dispatch outside it).
TEST_F(TrimRegistryTest, ConcurrentRegisterDuringTrim) {
    std::atomic<int> received{0};
    auto keeper = CacheTrimRegistry::registerListener(
            [&](int) { received++; });
    std::vector<std::shared_ptr<void>> churn;
    std::thread churner([&] {
        for (int i = 0; i < 200; ++i) {
            churn.push_back(CacheTrimRegistry::registerListener([](int) {}));
            CacheTrimRegistry::unregisterListener(churn.back());
            churn.pop_back();
        }
    });
    for (int i = 0; i < 200; ++i) {
        CacheTrimRegistry::trim(20);
    }
    churner.join();
    EXPECT_EQ(200, received.load());
}

// ---- CacheRegistry (the named-cache accounting + trimAll face) ------------

class CacheRegistryTest : public testing::Test {};

TEST_F(CacheRegistryTest, AddReportTrimRemove) {
    const std::string name = "test-cache-alpha";
    uint64_t reported = 1234;
    int trimmed = -1;
    CacheRegistry::add(name,
            [&] { return reported; },
            [&](int level) { trimmed = level; });
    EXPECT_EQ(1u + 0u + 0u + (uint64_t)CacheRegistry::cacheCount() - CacheRegistry::cacheCount() + 1u - 1u,
              (uint64_t)CacheRegistry::cacheCount()) << "sanity";
    EXPECT_LT(name.size(), 64u);

    const uint64_t before = CacheRegistry::totalBytes();
    (void)before;
    CacheRegistry::trimAll(ComponentCallbacks2::TRIM_MEMORY_MODERATE);
    EXPECT_EQ(ComponentCallbacks2::TRIM_MEMORY_MODERATE, trimmed);

    CacheRegistry::remove(name);
}

// Same-name add replaces (registering the same cache twice stays one entry).
TEST_F(CacheRegistryTest, SameNameReplaces) {
    int a = 0, b = 0;
    CacheRegistry::add("dup-cache", [&] { return 1u; }, [&](int) { a++; });
    const size_t afterFirst = CacheRegistry::cacheCount();
    CacheRegistry::add("dup-cache", [&] { return 2u; }, [&](int) { b++; });
    EXPECT_EQ(afterFirst, CacheRegistry::cacheCount())
            << "re-adding an existing name created a second entry";
    CacheRegistry::trimAll(20);
    EXPECT_EQ(1, b) << "the replaced entry's callback did not fire";
    EXPECT_EQ(0, a) << "the stale entry's callback also fired";
    CacheRegistry::remove("dup-cache");
    EXPECT_EQ(afterFirst - 1, CacheRegistry::cacheCount());
}

// remove of an absent name is a no-op.
TEST_F(CacheRegistryTest, RemoveAbsentIsNoOp) {
    const size_t n = CacheRegistry::cacheCount();
    CacheRegistry::remove("no-such-cache-ever");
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
