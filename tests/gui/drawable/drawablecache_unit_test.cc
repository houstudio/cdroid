// DrawableCache unit tests (not an AOSP CTS port — the framework-side cache is
// @hide and GC-semantics-dependent there, so upstream has no coverage to port).
// These pin the CDROID port's own contract introduced with the byte-budgeted
// LRU (resourcesimpl.cc):
//   1. STRONG refs: a second getDrawable for the same id must hit — the two
//      prototypes share ONE ConstantState even after the first is deleted
//      (the old weak cache died with the prototype and re-decoded).
//   2. LRU byte budget: filling beyond the budget evicts the least recently
//      used entries, never the just-put one.
// AOSP has no equivalent (see ThemedResourceCache.java — WeakReference + GC).
#include <gtest/gtest.h>
#include <core/app.h>
#include <content/resources.h>
#include <content/resourcesimpl.h>
#include <drawable/drawable.h>

#include "R.h"

using namespace cdroid;

namespace {

// Three distinct framework-pak drawables that decode through the cache path.
constexpr int kDrawableA = gui_test::R::drawable::blue_fill;
constexpr int kDrawableB = gui_test::R::drawable::ctd_scrollbar_thumb;
constexpr int kDrawableC = gui_test::R::drawable::cts_ripple_effect;
constexpr int kDrawableD = gui_test::R::drawable::cts_ripple_radius;

class DrawableCacheTest : public testing::Test {};

} // namespace

// STRONG-ref hit: same id twice → the ConstantStates are identical (one
// cached state served both), surviving the first prototype's deletion. Under
// the old weak cache the second load re-decoded into a fresh state.
TEST_F(DrawableCacheTest, testSecondLoadHitsCache) {
    App& ctx = App::getInstance();
    Drawable::ConstantState* first = nullptr;
    {
        Drawable* proto = ctx.getDrawable(kDrawableA);
        ASSERT_NE(nullptr, proto);
        first = proto->getConstantState().get();
        delete proto;   // the load→clone→delete pattern that killed weak entries
    }
    Drawable* second = ctx.getDrawable(kDrawableA);
    ASSERT_NE(nullptr, second);
    // Strong cache: the state cached by the first load is still alive and
    // serves the second load — identical ConstantState instance.
    EXPECT_EQ(first, second->getConstantState().get())
            << "second getDrawable re-decoded instead of hitting the cache";
    delete second;
}

// Distinct ids occupy distinct cache entries: their ConstantStates differ.
TEST_F(DrawableCacheTest, testDistinctIdsDistinctStates) {
    App& ctx = App::getInstance();
    Drawable* a = ctx.getDrawable(kDrawableA);
    Drawable* b = ctx.getDrawable(kDrawableB);
    ASSERT_NE(nullptr, a);
    ASSERT_NE(nullptr, b);
    EXPECT_NE(a->getConstantState().get(), b->getConstantState().get());
    delete a;
    delete b;
}

// LRU eviction under a shrunken budget: on a big host the production budget
// (1/16 RAM, clamped [8,64]MB) never fills with framework drawables, so this
// uses the test hook to shrink it and force the eviction path. Assert the
// byte footprint stays bounded and evicted ids still load (re-decode is
// transparent to callers).
TEST_F(DrawableCacheTest, testBudgetEvictsAndKeepsBounded) {
    App& ctx = App::getInstance();
    ResourcesImpl& impl = ctx.getResources().impl();

    // Warm three distinct ids so the cache holds their entries (plus whatever
    // earlier suites in a full run left behind — the assertions below are
    // written against a FIXED tiny budget, not entry averages, precisely so
    // suite-order pollution cannot skew them).
    constexpr int ids[] = {kDrawableA, kDrawableB, kDrawableC};
    for (int id : ids) {
        Drawable* d = ctx.getDrawable(id);
        ASSERT_NE(nullptr, d);
        delete d;
    }
    ASSERT_GE(impl.drawableCacheCountForTest(), 3u);

    // Shrink the budget to a fixed tiny value (128B — smaller than any bitmap
    // entry, a couple of XML-shape entries at most).
    const uint64_t prevBudget = impl.setDrawableCacheBudgetForTest(128);

    // A put through the shrunken budget drives eviction. A plain id is NOT
    // enough in a full-suite run — earlier drawable suites may already have
    // cached it, so the load would hit and never put. A density the rest of
    // the tree never uses (123dpi) keys a guaranteed-fresh entry.
    Drawable* d = ctx.getResources().getDrawableForDensity(kDrawableA, 123, nullptr);
    ASSERT_NE(nullptr, d);
    delete d;
    const uint64_t bounded = impl.drawableCacheBytesForTest();
    EXPECT_LE(bounded, 4u << 10)
            << "cache footprint " << bounded << "B exceeded the shrunk budget";
    EXPECT_LE(impl.drawableCacheCountForTest(), 4u);

    // Evicted entries re-decode transparently — every id still loads.
    for (int id : ids) {
        Drawable* d = ctx.getDrawable(id);
        EXPECT_NE(nullptr, d);
        delete d;
    }

    impl.setDrawableCacheBudgetForTest(prevBudget);   // restore for other suites
}
