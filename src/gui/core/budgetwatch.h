/*********************************************************************************
 * BudgetWatch: the memlimiter campaign's pressure source — the loop that reads
 * the process footprint and fires CacheTrimRegistry broadcasts when it crosses
 * the budget (the plan's "进程内 budgetwatch: App looper 5s 读
 * /proc/self/smaps_rollup; WARN → trim 广播;绝不 kill").
 *
 * AOSP anchor: the system side (ActivityManager / lmkd) dispatches onTrimMemory
 * to apps under device pressure; a single-process GUI stack has no
 * system_server, so the process WATCHES ITSELF — same callback contract
 * (ComponentCallbacks2 levels), in-process source. The budget is a product
 * knob: --mem-budget=BYTES sets the pressure line; crossing it broadcasts
 * TRIM_MEMORY_RUNNING_MODERATE (soft), a second consecutive crossing fires
 * TRIM_MEMORY_COMPLETE (hard) — the caches decide what to release, per AOSP
 * level semantics. NEVER kills, never refuses an allocation.
 *********************************************************************************/
#ifndef __CDROID_CORE_BUDGETWATCH_H__
#define __CDROID_CORE_BUDGETWATCH_H__

#include <core/cdroidefs.h>
#include <cstdint>

namespace cdroid {

class CDROID_PUBLIC_API BudgetWatch {
public:
    /** The pressure line in BYTES (anonymous-RSS it watches). 0 = watch off
     * (the default; --mem-budget turns it on). */
    static void setBudget(uint64_t bytes);
    static uint64_t budget();

    /** The watch interval (default 60000ms — a slow pressure loop at the
     * 30-60s cadence, not a per-frame meter; setInterval(30000) tightens).
     * Sub-second intervals are rejected. */
    static void setInterval(int millis);

    /** Current anonymous-RSS off /proc/self/smaps_rollup (Rss_Anon).
     * Returns 0 when the file is unreadable (non-Linux / early boot). */
    static uint64_t currentFootprint();

    /** Test/inspection: levels the watch has fired so far. */
    static int softFires();
    static int hardFires();

    /** One manual broadcast regardless of the pressure line — the
     * --trim-level=force entry: trim(COMPLETE) once, synchronously. */
    static void forceTrim();

    /** The --trim-level=soft entry: one manual SOFT-level broadcast
     * (TRIM_MEMORY_RUNNING_MODERATE — the same level the pressure tick's
     * soft arm fires), synchronously. */
    static void forceSoft();

private:
    BudgetWatch() = delete;   // static face only
    struct State;
    static State& state();
    static void tick();       // the Handler loop body (self-rearming)
    static void arm();        // start the periodic tick (setBudget > 0)
};

} // namespace cdroid
#endif/*__CDROID_CORE_BUDGETWATCH_H__*/
