// Port of AOSP CTS FilterTest
// (cts/tests/tests/widget/src/android/widget/cts/FilterTest.java).
//
// The CTS drives an Activity + runOnMainAndDrawSync; here the gtest main
// thread IS the main looper thread and pumpUntil() (guienvironment.h) plays
// PollingCheck.waitFor(TIME_OUT, …). The port's Filter publishes results
// through the main looper (filterable.cc seam: ResultsHandler always binds
// the main looper), so the pumping drives publishResults delivery.
//
// Suite FilterCts is distinct from the in-tree FILTER revival suite
// (filter_tests.cc) — no case duplication.
#include <gtest/gtest.h>
#include <guienvironment.h>
#include <widget/filterable.h>
#include <atomic>
#include <mutex>
#include <string>

using namespace cdroid;

namespace {

constexpr int TIME_OUT = 10000;  // CTS PollingCheck timeout (ms)
const std::string TEST_CONSTRAINT = "filter test";

// CTS MockFilter (FilterTest.java:129): records what the async round
// delivered. Java `synchronized (this)` blocks map to a mutex; the two
// had* flags are read cross-thread by the polling checks (atomics).
class MockFilter : public Filter {
private:
    std::mutex mThis;  // CTS `synchronized (this)`
protected:
    FilterResults performFiltering(const std::string& constraint) override {
        std::lock_guard<std::mutex> lock(mThis);
            mHadPerformedFiltering = true;
            mPerformFilteringConstraint = constraint;
            return mExpectResults;
    }
    void publishResults(const std::string& constraint, FilterResults& results) override {
        std::lock_guard<std::mutex> lock(mThis);
            mPublishResultsConstraint = constraint;
            mResults = &results;
            mHadPublishedResults = true;
    }
public:
    std::atomic<bool> mHadPublishedResults{false};
    std::atomic<bool> mHadPerformedFiltering{false};
    FilterResults mExpectResults;  // CTS: new FilterResults() (count 0)

    bool hadPublishedResults() const { return mHadPublishedResults.load(); }
    bool hadPerformedFiltering() const { return mHadPerformedFiltering.load(); }
    std::string getPerformFilteringConstraint() {
        std::lock_guard<std::mutex> lock(mThis);
        return mPerformFilteringConstraint;
    }
    std::string getPublishResultsConstraint() {
        std::lock_guard<std::mutex> lock(mThis);
        return mPublishResultsConstraint;
    }
    // CTS getResults/getExpectResults: publishResults received the SAME
    // FilterResults object performFiltering returned (Java reference
    // semantics). The port's FilterResults travels BY VALUE through the
    // message chain, so only the delivered object's ADDRESS can be recorded.
    const void* getResults() {
        std::lock_guard<std::mutex> lock(mThis);
        return mResults;
    }
    const void* getExpectResults() { return &mExpectResults; }

private:
    std::string mPerformFilteringConstraint;
    std::string mPublishResultsConstraint;
    const FilterResults* mResults = nullptr;
};

}  // namespace

TEST(FilterCts, Constructor) {
    // CTS: TestThread { Looper.prepare(); new MockFilter(); }.runTest(1000) —
    // constructing a Filter must not hang or crash. The port's ctor binds
    // its ResultsHandler to the MAIN looper unconditionally (no
    // constructing-thread looper needed), so plain construction on the test
    // thread is the faithful equivalent.
    MockFilter filter;
    SUCCEED();
}

TEST(FilterCts, ConvertResultToString) {
    const std::string testStr = "Test";
    MockFilter filter;
    // AOSP: resultValue == null ? "" : resultValue.toString().
    EXPECT_EQ("", filter.convertResultToString(nullptr));
    // AOSP returns "Test" (String.toString() is the identity). The port's
    // void* parameter has no reflection hook: the base
    // Filter::convertResultToString returns "" for EVERY value
    // (filterable.cc:223) — typed owners override (e.g. ArrayAdapter's
    // ArrayFilter). EXPECTED RED.
    EXPECT_EQ(testStr, filter.convertResultToString((void*)testStr.c_str()));
}

TEST(FilterCts, Filter1) {
    MockFilter mMockFilter;

    mMockFilter.filter(TEST_CONSTRAINT);

    pumpUntil([&] { return mMockFilter.hadPerformedFiltering(); }, TIME_OUT);
    EXPECT_EQ(TEST_CONSTRAINT, mMockFilter.getPerformFilteringConstraint());

    pumpUntil([&] { return mMockFilter.hadPublishedResults(); }, TIME_OUT);
    EXPECT_EQ(TEST_CONSTRAINT, mMockFilter.getPublishResultsConstraint());
    // CTS: assertSame(mExpectResults, mResults). By-value FilterResults seam
    // (see MockFilter note) — the identity cannot survive the message round.
    // EXPECTED RED.
    EXPECT_EQ(mMockFilter.getExpectResults(), mMockFilter.getResults());
}

TEST(FilterCts, Filter2) {
    // mock(Filter.FilterListener.class); verify(listener,
    // within(TIME_OUT)).onFilterComplete(anyInt()) — a counting listener.
    std::atomic<int> completeCalls{0};
    Filter::FilterListener mockFilterListener =
            [&completeCalls](int) { completeCalls++; };

    MockFilter mMockFilter;
    mMockFilter.filter(TEST_CONSTRAINT, mockFilterListener);

    pumpUntil([&] { return mMockFilter.hadPerformedFiltering(); }, TIME_OUT);
    EXPECT_EQ(TEST_CONSTRAINT, mMockFilter.getPerformFilteringConstraint());

    pumpUntil([&] { return mMockFilter.hadPublishedResults(); }, TIME_OUT);
    EXPECT_EQ(TEST_CONSTRAINT, mMockFilter.getPublishResultsConstraint());
    // assertSame — see Filter1. EXPECTED RED.
    EXPECT_EQ(mMockFilter.getExpectResults(), mMockFilter.getResults());

    // verify(mockFilterListener, within(TIME_OUT)).onFilterComplete(anyInt())
    pumpUntil([&] { return completeCalls.load() > 0; }, TIME_OUT);
    EXPECT_EQ(1, completeCalls.load());
}
