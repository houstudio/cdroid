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
#include <content/androidfw/assetmanager2.h>   // cdroid::Theme (cacheGeneration) — test-only engine access
#include <widget/internal_R.h>   // cdroid::internal::R::style (framework theme ids)
#include <memory>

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

TEST_F(DrawableCacheTest, CacheKeyDoesNotTruncateDensity) {
    App& ctx = App::getInstance();
    Resources& resources = ctx.getResources();
    constexpr int kDensity = 123;
    constexpr int kDensityWithSameLow16Bits = kDensity + 0x10000;

    Drawable* lowDensity = resources.getDrawableForDensity(
        gui_test::R::color::color1, kDensity, nullptr);
    ASSERT_NE(nullptr, lowDensity);
    const auto lowDensityState = lowDensity->getConstantState();
    delete lowDensity;

    Drawable* highDensity = resources.getDrawableForDensity(
        gui_test::R::color::color1, kDensityWithSameLow16Bits, nullptr);
    ASSERT_NE(nullptr, highDensity);
    const auto highDensityState = highDensity->getConstantState();
    delete highDensity;

    EXPECT_NE(lowDensityState.get(), highDensityState.get())
        << "density values sharing their low 16 bits must not alias cache entries";

    Drawable* repeatedHighDensity = resources.getDrawableForDensity(
        gui_test::R::color::color1, kDensityWithSameLow16Bits, nullptr);
    ASSERT_NE(nullptr, repeatedHighDensity);
    EXPECT_EQ(highDensityState.get(), repeatedHighDensity->getConstantState().get());
    delete repeatedHighDensity;
}

TEST_F(DrawableCacheTest, CacheKeyKeepsResourceTypeBits) {
    App& ctx = App::getInstance();
    Resources& resources = ctx.getResources();

    // Both IDs have package 0x7f and entry index 0, but different type bytes.
    std::unique_ptr<Drawable> color(resources.getDrawable(gui_test::R::color::color1));
    std::unique_ptr<Drawable> adaptiveIcon(
            resources.getDrawable(gui_test::R::drawable::adaptive_icon));
    ASSERT_NE(nullptr, color);
    ASSERT_NE(nullptr, adaptiveIcon);
    EXPECT_NE(color->getConstantState().get(), adaptiveIcon->getConstantState().get());
}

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

// Retired-theme-generation prune × LRU/byte books (review follow-up): when the
// 64-entry prune gate opens, entries keyed under a dead theme's generation must
// vanish AND the LRU node + byte accounting must go with them — pruning
// mEntries alone would leave mLru/mBytes diverged (bytes stuck on the books,
// later evictions unbalanced). Also pins the key layout: the generation lives
// in the HIGH 16 bits, so a generation-0 (unthemed) entry must SURVIVE a prune
// that kills the themed family.
TEST_F(DrawableCacheTest, testRetiredGenerationPruneKeepsLruAndBytesConsistent) {
    App& ctx = App::getInstance();
    ResourcesImpl& impl = ctx.getResources().impl();

    size_t countThemed;
    uint64_t bytesThemed;
    {
        // One disposable theme; 70 fresh keys under its generation (one id × 70
        // densities nothing else uses — real densities like 120/160 are fine,
        // the theme generation makes every key unique).
        Resources::Theme theme = ctx.getResources().newTheme();
        for (int density = 91; density <= 160; ++density) {
            Drawable* d = ctx.getResources().getDrawableForDensity(kDrawableA, density, &theme);
            ASSERT_NE(nullptr, d);
            delete d;
        }
        countThemed = impl.drawableCacheCountForTest();
        bytesThemed = impl.drawableCacheBytesForTest();
        ASSERT_GE(countThemed, 70u)
                << "themed puts did not land in the cache (prune gate can't open)";
    }   // ~Theme: the generation retires, registry version advances

    // Lazy prune trigger: one more fresh PUT (unthemed, density 161 — a plain
    // load of an already-cached id would hit and never reach put()).
    Drawable* d = ctx.getResources().getDrawableForDensity(kDrawableA, 161, nullptr);
    ASSERT_NE(nullptr, d);
    delete d;

    const size_t countAfter = impl.drawableCacheCountForTest();
    // Slack 5: the mid-fill prune pass may coincidentally retire an earlier
    // suite's dead-theme entry (shrinking countThemed), but OUR 70 must go.
    EXPECT_LE(countAfter + 65, countThemed)
            << "the retired theme's entries survived the prune";
    // The books followed the entries out: ≥70 entries × ≥16B overhead each
    // unwound. Stuck bytes here = LRU/byte accounting diverged from mEntries.
    const uint64_t bytesAfter = impl.drawableCacheBytesForTest();
    EXPECT_LT(bytesAfter + 70u * 16u, bytesThemed)
            << "pruned entries' bytes stayed on the books";

    // The just-put unthemed entry (generation 0) survived that same prune.
    EXPECT_GE(impl.drawableCacheCountForTest(), 1u);

    // Post-prune the cache must still behave: shrink the budget, put, and the
    // eviction walk stays bounded — orphaned LRU nodes or unbalanced bytes
    // would surface here as a stuck footprint.
    const uint64_t prevBudget = impl.setDrawableCacheBudgetForTest(256);
    Drawable* d2 = ctx.getResources().getDrawableForDensity(kDrawableB, 162, nullptr);
    ASSERT_NE(nullptr, d2);
    delete d2;
    EXPECT_LE(impl.drawableCacheBytesForTest(), 4u << 10);
    impl.setDrawableCacheBudgetForTest(prevBudget);   // restore for other suites
}

// ---------------------------------------------------------------------------
// Theme CONTENT identity (AOSP ThemeKey semantics). The cache key's theme
// axis is the theme's generation, and a generation now denotes a theme
// CONTENT: two themes that resolve every attribute identically share one, so
// the caches hit across them. The motivating shape is a ContextThemeWrapper
// over the app context that re-applies the app's own style — every window
// built on the app context — which used to decode each drawable twice.
// ---------------------------------------------------------------------------

// The theme's cache generation (its content identity). Resources::Theme
// exposes the engine as void*; cdroid::Theme carries the generation.
uint32_t generationOf(const Resources::Theme& theme) {
    return static_cast<cdroid::Theme*>(theme._engineHandle())->cacheGeneration();
}

// Loads kDrawableA through `theme` and returns the ConstantState it was
// served (nullptr = load failed).
Drawable::ConstantState* loadThemed(Resources& res, const Resources::Theme& theme) {
    Drawable* d = res.getDrawable(kDrawableA, &theme);
    if (d == nullptr) return nullptr;
    Drawable::ConstantState* cs = d->getConstantState().get();
    delete d;
    return cs;
}

// Content-identical themes share a generation and hit the same cache entry.
TEST_F(DrawableCacheTest, testContentIdenticalThemesShareCache) {
    App& ctx = App::getInstance();
    Resources& res = ctx.getResources();
    // Baseline = the style the app theme was actually built from: earlier
    // suites may have setTheme'd (DIALOG applies Light, no restore), and only
    // re-applying the engine's own style is content-identical.
    const uint32_t appStyle = (uint32_t)ctx.getApplicationTheme();
    ASSERT_NE(appStyle, 0u) << "no application theme recorded - baseline unusable";
    Resources::Theme appTheme = ctx.getTheme();
    Resources::Theme wrapper = res.newTheme();
    wrapper.setTo(appTheme);
    wrapper.applyStyle(appStyle, true);

    EXPECT_EQ(generationOf(appTheme), generationOf(wrapper))
            << "content-identical themes got different generations";

    Drawable::ConstantState* viaApp = loadThemed(res, appTheme);
    Drawable::ConstantState* viaWrapper = loadThemed(res, wrapper);
    ASSERT_NE(nullptr, viaApp);
    ASSERT_NE(nullptr, viaWrapper);
    EXPECT_EQ(viaApp, viaWrapper)
            << "the wrapper re-decoded a drawable the app theme already cached";
}

// Different content is NEVER merged, even off by a single attribute — a
// merged key here would bleed one theme's drawables into the other.
TEST_F(DrawableCacheTest, testDifferentThemesStayApart) {
    App& ctx = App::getInstance();
    Resources& res = ctx.getResources();

    Resources::Theme light = res.newTheme();
    light.applyStyle(cdroid::internal::R::style::Theme_Material_Light, true);
    Resources::Theme dark = res.newTheme();
    dark.applyStyle(cdroid::internal::R::style::Theme_Material, true);

    EXPECT_NE(generationOf(light), generationOf(dark))
            << "Material and Material.Light shared a cache generation";

    Drawable::ConstantState* csLight = loadThemed(res, light);
    Drawable::ConstantState* csDark = loadThemed(res, dark);
    ASSERT_NE(nullptr, csLight);
    ASSERT_NE(nullptr, csDark);
    EXPECT_NE(csLight, csDark) << "two different themes were served one entry";
}

// A SHARED generation must survive one of its themes dying: the cache
// entries keyed on it are still reachable through the other theme, so a
// prune triggered right after must not take them. Then the LAST holder dies
// and the very same entries must go.
//
// The style must be one NO resident theme carries: the app context's theme
// is Theme_Material and lives for the whole process, so two themes sharing
// THAT content keep their generation alive forever (correct, but it makes
// the "last holder" half unobservable). Theme_DeviceDefault is not applied
// by the test environment's app theme.
TEST_F(DrawableCacheTest, testSharedGenerationLivesWhileOneHolderRemains) {
    App& ctx = App::getInstance();
    Resources& res = ctx.getResources();
    ResourcesImpl& impl = res.impl();

    const uint32_t style = cdroid::internal::R::style::Theme_DeviceDefault;
    uint32_t shared = 0;
    size_t countThemed = 0;
    {
        Resources::Theme a = res.newTheme();
        a.applyStyle(style, true);
        // Guard the premise: this content is the app theme's neither.
        ASSERT_NE(generationOf(a), generationOf(ctx.getTheme()))
                << "test style collides with the resident app theme";
        {
            Resources::Theme b = res.newTheme();
            b.applyStyle(style, true);
            shared = generationOf(a);
            ASSERT_EQ(shared, generationOf(b));
        }   // b dies: `a` still holds `shared`

        // 70 entries under the shared generation open the 64-entry prune gate.
        for (int density = 171; density <= 240; ++density) {
            Drawable* d = res.getDrawableForDensity(kDrawableA, density, &a);
            ASSERT_NE(nullptr, d);
            delete d;
        }
        countThemed = impl.drawableCacheCountForTest();
        ASSERT_GE(countThemed, 70u);

        // One more put runs the prune while `a` is alive.
        Drawable* d = res.getDrawableForDensity(kDrawableA, 241, nullptr);
        ASSERT_NE(nullptr, d);
        delete d;
        EXPECT_GE(impl.drawableCacheCountForTest(), 70u)
                << "entries of a STILL-LIVE shared generation were pruned "
                   "after one holder died";
    }   // a dies: the last holder of `shared` is gone

    Drawable* d = res.getDrawableForDensity(kDrawableA, 242, nullptr);
    ASSERT_NE(nullptr, d);
    delete d;
    const size_t countAfter = impl.drawableCacheCountForTest();
    // OUR 70 must be gone. Measured against the count right after the 70
    // were put, slack 5 for an unrelated concurrent prune.
    EXPECT_LE(countAfter + 65, countThemed)
            << "entries of a generation with NO live holder survived";
}

// Mutating a theme must move it to its new content's generation: the
// generation tracks the CURRENT content, not the object. Otherwise a theme
// that later gains an overlay would keep hitting entries cached for its
// previous content.
TEST_F(DrawableCacheTest, testMutationRetracksGeneration) {
    App& ctx = App::getInstance();
    Resources& res = ctx.getResources();

    Resources::Theme t = res.newTheme();
    t.applyStyle(cdroid::internal::R::style::Theme_Material, true);
    const uint32_t asDark = generationOf(t);

    t.applyStyle(cdroid::internal::R::style::Theme_Material_Light_Dialog_Alert, true);
    const uint32_t asOverlay = generationOf(t);
    EXPECT_NE(asDark, asOverlay)
            << "applying a style did not re-identify the theme";

    // And it matches a theme that has that very content from the start.
    Resources::Theme same = res.newTheme();
    same.applyStyle(cdroid::internal::R::style::Theme_Material, true);
    same.applyStyle(cdroid::internal::R::style::Theme_Material_Light_Dialog_Alert, true);
    EXPECT_EQ(asOverlay, generationOf(same))
            << "same content reached by the same path got different generations";
}
