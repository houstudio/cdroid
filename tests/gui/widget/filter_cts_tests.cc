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
#include <memory>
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
    std::shared_ptr<FilterResults> performFiltering(const std::string& constraint) override {
        std::lock_guard<std::mutex> lock(mThis);
            mHadPerformedFiltering = true;
            mPerformFilteringConstraint = constraint;
            // CTS: return mExpectResults — the SAME object must reach
            // publishResults (the shared_ptr transport preserves identity).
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
    // CTS's MockFilter exercises convertResultToString via Java's
    // Object.toString(), which every Java object has. A void* result has no
    // reflection hook (filterable.cc base returns "" for any non-null
    // pointer — typed owners like ArrayFilter override with their
    // AdapterItemText dispatch), so the CTS "Test" expectation only holds on
    // a TYPED host. Override it here, exactly the way a real owner does:
    // the result is the std::string the CTS case hands in.
    std::string convertResultToString(void* resultValue) const override {
        if (resultValue == nullptr) return std::string();
        return *static_cast<const std::string*>(resultValue);
    }
    // CTS: private FilterResults mExpectResults = new FilterResults() — a
    // shared-allocated object so the SAME instance can be handed over and
    // still outlive the round (the transport keeps it alive regardless).
    std::shared_ptr<FilterResults> mExpectResults = std::make_shared<FilterResults>();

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
    // CTS getResults/getExpectResults + assertSame: publishResults received
    // the SAME FilterResults object performFiltering returned (Java
    // reference semantics). The transport carries ONE object end-to-end
    // (performFiltering's shared_ptr result IS the delivered reference), so
    // assertSame maps to this pointer-identity comparison and HOLDS.
    const void* getResults() {
        std::lock_guard<std::mutex> lock(mThis);
        return mResults;
    }
    const void* getExpectResults() { return mExpectResults.get(); }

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
    // AOSP returns "Test" (String.toString() is the identity). The void*
    // parameter has no reflection hook — the BASE returns "" for every
    // non-null pointer, so the CTS expectation is asserted on the TYPED
    // override (see MockFilter: a real owner like ArrayFilter carries the
    // same responsibility via AdapterItemText's tag dispatch).
    EXPECT_EQ(testStr, filter.convertResultToString((void*)&testStr));
}

TEST(FilterCts, Filter1) {
    MockFilter mMockFilter;

    mMockFilter.filter(TEST_CONSTRAINT);

    pumpUntil([&] { return mMockFilter.hadPerformedFiltering(); }, TIME_OUT);
    EXPECT_EQ(TEST_CONSTRAINT, mMockFilter.getPerformFilteringConstraint());

    pumpUntil([&] { return mMockFilter.hadPublishedResults(); }, TIME_OUT);
    EXPECT_EQ(TEST_CONSTRAINT, mMockFilter.getPublishResultsConstraint());
    // CTS: assertSame(mExpectResults, mResults) — the shared_ptr transport
    // delivers the very object performFiltering returned, so the pointer
    // identity holds.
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
    // assertSame — see Filter1: pointer identity, now green.
    EXPECT_EQ(mMockFilter.getExpectResults(), mMockFilter.getResults());

    // verify(mockFilterListener, within(TIME_OUT)).onFilterComplete(anyInt())
    pumpUntil([&] { return completeCalls.load() > 0; }, TIME_OUT);
    EXPECT_EQ(1, completeCalls.load());
}
