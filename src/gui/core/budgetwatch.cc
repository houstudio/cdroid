/*********************************************************************************
 * BudgetWatch implementation (header: budgetwatch.h).
 * The memlimiter pressure loop — wired per user directive (A knife).
 *********************************************************************************/
#include <core/budgetwatch.h>
#include <core/cachetrimregistry.h>
#include <core/handler.h>
#include <core/app.h>     // App::onTrimMemory (the ComponentCallbacks2 app-level face)
#include <core/looper.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace cdroid {

struct BudgetWatch::State {
    uint64_t budgetBytes = 0;      // 0 = off
    int intervalMillis = 60000;    // user verdict: 30-60s pressure cadence
                                   // (a slow memory watch, not a meter; 5s
                                   // polled far more often than RSS can move)
    bool armed = false;
    int soft = 0;
    int hard = 0;
    bool overBudgetLastTick = false;
};

BudgetWatch::State& BudgetWatch::state() {
    static State s;
    return s;
}

void BudgetWatch::setBudget(uint64_t bytes) {
    State& s = state();
    s.budgetBytes = bytes;
    if (bytes > 0) {
        arm();
    } else {
        s.armed = false;   // off: the next tick re-arms nothing
    }
}

uint64_t BudgetWatch::budget() {
    return state().budgetBytes;
}

void BudgetWatch::setInterval(int millis) {
    if (millis < 1000) return;   // a slow pressure loop, not a frame meter
    state().intervalMillis = millis;
}

uint64_t BudgetWatch::currentFootprint() {
    // /proc/self/smaps_rollup: one line "Rss_Anon:  <kB> kB". The rollup is
    // the kernel's own aggregate — no per-mapping walk.
    FILE* f = fopen("/proc/self/smaps_rollup", "r");
    if (f == nullptr) return 0;
    char line[128];
    uint64_t anonKb = 0;
    while (fgets(line, sizeof(line), f) != nullptr) {
        if (strncmp(line, "Rss_Anon:", 9) == 0) {
            anonKb = (uint64_t)strtoull(line + 9, nullptr, 10);
            break;
        }
    }
    fclose(f);
    return anonKb * 1024;
}

int BudgetWatch::softFires()  { return state().soft; }
int BudgetWatch::hardFires()  { return state().hard; }

void BudgetWatch::forceSoft() {
    // --trim-level=soft: one SOFT broadcast (RUNNING_MODERATE - the level
    // the tick's soft arm uses), synchronously, same dispatch shape as
    // forceTrim below.
    CacheTrimRegistry::trim(ComponentCallbacks2::TRIM_MEMORY_RUNNING_MODERATE);
    App::getInstance().onTrimMemory(ComponentCallbacks2::TRIM_MEMORY_RUNNING_MODERATE);
}

void BudgetWatch::forceTrim() {
    // --trim-level=force: one COMPLETE broadcast, synchronously. The
    // registry copies its listener list under the lock and dispatches outside
    // it — same thread is fine. Then the app-level face (AOSP order: caches
    // first, Application.onTrimMemory after).
    CacheTrimRegistry::trim(ComponentCallbacks2::TRIM_MEMORY_COMPLETE);
    App::getInstance().onTrimMemory(ComponentCallbacks2::TRIM_MEMORY_COMPLETE);
}

void BudgetWatch::arm() {
    State& s = state();
    if (s.armed || s.budgetBytes == 0) return;
    s.armed = true;
    // The App-looper periodic leg: the sAutoTestHandler shape (app.cc:293) —
    // a static Handler on the main looper, postDelayed self-rechain.
    static Handler watchHandler(Looper::getMainLooper());
    watchHandler.postDelayed([] { tick(); }, s.intervalMillis);
}

void BudgetWatch::tick() {
    State& s = state();
    if (s.budgetBytes == 0) {
        s.armed = false;   // turned off between ticks: stop re-arming
        return;
    }
    const uint64_t footprint = currentFootprint();
    if (footprint > s.budgetBytes) {
        if (s.overBudgetLastTick) {
            // A second consecutive over-budget tick: hard level (AOSP's
            // "once a level is received it may not receive lower ones").
            s.hard++;
            CacheTrimRegistry::trim(ComponentCallbacks2::TRIM_MEMORY_COMPLETE);
            App::getInstance().onTrimMemory(ComponentCallbacks2::TRIM_MEMORY_COMPLETE);
        } else {
            s.soft++;
            CacheTrimRegistry::trim(ComponentCallbacks2::TRIM_MEMORY_RUNNING_MODERATE);
            App::getInstance().onTrimMemory(ComponentCallbacks2::TRIM_MEMORY_RUNNING_MODERATE);
        }
        s.overBudgetLastTick = true;
    } else {
        // Pressure cleared. AOSP keeps app callbacks one-shot per episode;
        // the watch re-arms the SOFT level for the next crossing episode.
        s.overBudgetLastTick = false;
    }
    // Self-rechain: the watch runs as long as the budget is set.
    static Handler watchHandler(Looper::getMainLooper());
    watchHandler.postDelayed([] { tick(); }, s.intervalMillis);
}

} // namespace cdroid
