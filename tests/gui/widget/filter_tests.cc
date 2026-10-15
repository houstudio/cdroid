/* Filter revival tests (pure logic, no UI). Exercises the revived message
   chain end to end: filter() -> worker HandlerThread performFiltering ->
   ResultsHandler (main looper) publishResults + FilterListener. Suite name
   FILTER is not in VISUAL_SUITES, so it runs in the default pure mode. */
#include <gtest/gtest.h>
#include <guienvironment.h>
#include <widget/filterable.h>
#include <atomic>
#include <chrono>
#include <string>
#include <thread>
#include <vector>

using namespace cdroid;

namespace {

size_t tidOf(){ return std::hash<std::thread::id>()(std::this_thread::get_id()); }

/* Minimal Filter subclass: case-insensitive ASCII prefix match over a word
   list; an EMPTY constraint restores the full list (the null-constraint
   contract). Optionally stalls performFiltering to widen the in-flight
   window for the supersede test. */
class ListFilter:public Filter{
public:
    std::vector<std::string> words;
    int stallMs = 0;                       // main-thread setup only, read on worker
    std::atomic<int>  performCalls{0};
    std::atomic<int>  publishCalls{0};
    std::atomic<size_t> performTid{0};
    std::atomic<size_t> publishTid{0};
    std::string lastConstraint;            // written on main (publish) only
    int lastCount = -2;                    // written on main (publish) only
protected:
    std::shared_ptr<FilterResults> performFiltering(const std::string& constraint) override {
        if (stallMs > 0)
            std::this_thread::sleep_for(std::chrono::milliseconds(stallMs));
        performTid = tidOf();
        performCalls++;
        FilterResults r;
        std::string want;
        for (char c : constraint) want += (char)tolower((unsigned char)c);
        for (const std::string& w : words) {
            std::string lw;
            for (char c : w) lw += (char)tolower((unsigned char)c);
            const bool hit = want.empty() || lw.compare(0, want.size(), want) == 0;
            if (hit) { r.values.push_back((void*)&w); r.count++; }
        }
        return std::make_shared<FilterResults>(std::move(r));
    }
    void publishResults(const std::string& constraint, FilterResults& results) override {
        publishTid = tidOf();
        publishCalls++;
        lastConstraint = constraint;
        lastCount = results.count;
    }
};

void fillCountries(ListFilter& f){
    f.words = {"Belgium","France","Italy","Germany","Spain"};
}

} // namespace

/* Round trip: worker filters off-main, results publish on main, listener
   gets the real count. */
TEST(FILTER,BasicRound){
    const size_t main = tidOf();
    ListFilter f; fillCountries(f);
    std::atomic<int> got{-1};
    f.filter("be", [&](int count){ got = count; });
    pumpUntil([&]{ return got.load() >= 0; }, 2000);
    EXPECT_EQ(got.load(), 1);                 // Belgium
    EXPECT_GE(f.performCalls.load(), 1);
    EXPECT_GE(f.publishCalls.load(), 1);
    EXPECT_NE(f.performTid.load(), main);     // performFiltering ran on the worker
    EXPECT_EQ(f.publishTid.load(), main);     // publishResults ran on main
    EXPECT_EQ(f.lastCount, 1);
    EXPECT_EQ(f.convertResultToString(nullptr), "");
}

/* Empty constraint == AOSP null: the original data must come back. */
TEST(FILTER,EmptyConstraintRestoresOriginal){
    ListFilter f; fillCountries(f);
    std::atomic<int> got{-1};
    f.filter("", [&](int count){ got = count; });
    pumpUntil([&]{ return got.load() >= 0; }, 2000);
    EXPECT_EQ(got.load(), 5);
    EXPECT_EQ(f.lastCount, 5);
}

/* Zero matches must report 0 to the listener — the old ternary misreported
   it as -1 (AOSP reserves -1 for a null results object, which cannot happen
   with the by-value FilterResults member). */
TEST(FILTER,ZeroResultsReportZero){
    ListFilter f; fillCountries(f);
    std::atomic<int> got{-3};
    f.filter("zz", [&](int count){ got = count; });
    pumpUntil([&]{ return got.load() != -3; }, 2000);
    EXPECT_EQ(got.load(), 0);
    EXPECT_EQ(f.lastCount, 0);
}

/* Rapid re-filter while a slow round is in flight: the pending request is
   superseded (removeMessages) and the LAST constraint eventually wins. */
TEST(FILTER,SupersedeInFlight){
    ListFilter f; fillCountries(f);
    f.stallMs = 120;
    std::atomic<int> lastSeen{-1};
    f.filter("be", [&](int){ });
    pumpFor(20);                              // first round now in flight on worker
    f.filter("ge", [&](int count){ lastSeen = count; });
    pumpUntil([&]{ return lastSeen.load() >= 0; }, 3000);
    EXPECT_EQ(lastSeen.load(), 1);            // Germany
    EXPECT_EQ(f.lastConstraint, "ge");
}

/* FINISH_TOKEN retires the worker after the 3s idle window; the next
   filter() must reap the retired pair (join) and keep working. Note: the
   new worker's thread id is NOT a valid oracle here — the old thread just
   exited, so the kernel/glibc commonly recycle its tid (and std::thread::id
   hashes the pthread descriptor address, also recycled); probe runs showed
   retire+respawn happening exactly on schedule with a colliding id. */
TEST(FILTER,RetireAndRespawnAfterIdle){
    ListFilter f; fillCountries(f);
    std::atomic<int> got1{-1}, got2{-1};
    f.filter("be", [&](int){ got1 = 1; });
    pumpUntil([&]{ return got1.load() >= 0; }, 2000);

    pumpFor(3600);                            // > 3000ms FINISH_TOKEN idle timer

    f.filter("fr", [&](int){ got2 = 1; });
    pumpUntil([&]{ return got2.load() >= 0; }, 3000); // reap + respawn + round
    EXPECT_EQ(f.lastConstraint, "fr");
    EXPECT_EQ(f.lastCount, 1);                // France — the new round delivered
}

/* Destroy right after activity (no crash / no hang = the audited dtor order:
   join the thread first, then delete handlers). */
TEST(FILTER,DestroyAfterRound){
    ListFilter f; fillCountries(f);
    std::atomic<int> got{-1};
    f.filter("it", [&](int count){ got = count; });
    pumpUntil([&]{ return got.load() >= 0; }, 2000);
    SUCCEED();                                // dtor runs at scope exit
}

/* Destroy while idle-retired (the retire path left a reaped-later pair). */
TEST(FILTER,DestroyWhileRetired){
    ListFilter f; fillCountries(f);
    std::atomic<int> got{-1};
    f.filter("sp", [&](int){ got = 1; });
    pumpUntil([&]{ return got.load() >= 0; }, 2000);
    pumpFor(3600);                            // FINISH_TOKEN has retired the worker
    SUCCEED();
}

/* Listener-free overload (AOSP filter(constraint)) still publishes. */
TEST(FILTER,ListenerFreeOverload){
    ListFilter f; fillCountries(f);
    f.filter("ita");
    pumpUntil([&]{ return f.publishCalls.load() >= 1; }, 2000);
    EXPECT_EQ(f.lastCount, 1);
    EXPECT_EQ(f.lastConstraint, "ita");
}

/* Delayer (AOSP debounce): a superseded request that was still QUEUED (never
   dispatched) exercises the mQueuedArgs payload-tracker path — the last
   constraint wins and nothing is left behind. */
TEST(FILTER,DelayedSupersedeDropsQueued){
    ListFilter f; fillCountries(f);
    f.setDelayer([](const std::string&){ return 250; });
    f.filter("be", [&](int){ });
    pumpFor(40);                              // 'be' still queued (delay 250ms)
    std::atomic<int> got{-1};
    f.filter("fr", [&](int count){ got = count; });
    pumpUntil([&]{ return got.load() >= 0; }, 3000);
    EXPECT_EQ(f.lastConstraint, "fr");
    EXPECT_EQ(f.lastCount, 1);                // France
}

/* quiesce() while a round is in flight (slow performFiltering): the join
   must let the worker finish reading subclass state BEFORE the owner tears
   it down; the Filter also stays usable afterwards (fresh worker+mailbox). */
TEST(FILTER,QuiesceJoinsInFlight){
    ListFilter f; fillCountries(f);
    f.stallMs = 400;
    std::atomic<int> got{-1};
    f.filter("be", [&](int count){ got = count; });
    pumpFor(30);                              // worker now inside performFiltering
    f.quiesce();                              // blocks until the round drains
    std::atomic<int> got2{-1};
    f.filter("fr", [&](int count){ got2 = count; });
    pumpUntil([&]{ return got2.load() >= 0; }, 3000);
    EXPECT_EQ(f.lastConstraint, "fr");
    EXPECT_EQ(f.lastCount, 1);
}

/* Destroy while a delayed request is still queued (never dispatched): the
   dtor's quit-flush drops its message — the payload tracker must free it. */
TEST(FILTER,DestroyWithQueuedRequest){
    ListFilter f; fillCountries(f);
    f.setDelayer([](const std::string&){ return 600; });
    std::atomic<int> got{-1};
    f.filter("be", [&](int count){ got = count; });
    pumpFor(40);                              // message queued, not dispatched
    SUCCEED();                                // dtor runs at scope exit
}
