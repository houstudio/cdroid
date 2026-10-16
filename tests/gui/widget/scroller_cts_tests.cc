// Port of AOSP CTS ScrollerTest
// (cts/tests/tests/widget/src/android/widget/cts/ScrollerTest.java, android-12).
// Pure math, no view attachment — a fresh Scroller per case like the CTS
// setUp. SystemClock.sleep maps to a plain sleep (the scroller runs on wall
// time, no looper involvement).
#include <gtest/gtest.h>
#include <cdroid.h>
#include <widget/scroller.h>
#include <animation/interpolators.h>
#include <chrono>

using namespace cdroid;

namespace {

class ScrollerCts : public testing::Test {
protected:
    Scroller* mScroller = nullptr;

    void SetUp() override {
        mScroller = new Scroller(&App::getInstance());
    }
    void TearDown() override {
        delete mScroller;
    }
};

TEST_F(ScrollerCts, Constructor) {
    // Both ctor overloads construct cleanly.
    delete mScroller;
    mScroller = new Scroller(&App::getInstance());
    // mInterpolator is BORROWED (scroller.h: const Interpolator*) — the
    // caller keeps ownership.
    Interpolator* interp = new LinearInterpolator();
    Scroller withInterpolator(&App::getInstance(), interp);
    delete interp;
}

TEST_F(ScrollerCts, IsFinished) {
    mScroller->forceFinished(true);
    ASSERT_TRUE(mScroller->isFinished());
    mScroller->forceFinished(false);
    ASSERT_FALSE(mScroller->isFinished());
}

TEST_F(ScrollerCts, GetDuration) {
    ASSERT_EQ(0, mScroller->getDuration());

    // Default duration when unspecified: implementation-defined but positive.
    mScroller->startScroll(0, 0, 10000, 100);
    ASSERT_GT(mScroller->getDuration(), 0);

    mScroller->startScroll(0, 0, 10000, 100, 50000);
    ASSERT_EQ(50000, mScroller->getDuration());

    delete mScroller;
    mScroller = new Scroller(&App::getInstance());
    ASSERT_EQ(0, mScroller->getDuration());

    mScroller->fling(0, 0, 10, 4000, 0, 100, 0, 0);
    ASSERT_GT(mScroller->getDuration(), 0);
}

TEST_F(ScrollerCts, AccessFinalX) {
    ASSERT_EQ(0, mScroller->getFinalX());
    ASSERT_TRUE(mScroller->isFinished());

    mScroller->abortAnimation();
    ASSERT_TRUE(mScroller->isFinished());

    mScroller->setFinalX(5000);
    ASSERT_EQ(5000, mScroller->getFinalX());
    // Side effect: setting a final position restarts the finished flag.
    ASSERT_FALSE(mScroller->isFinished());
}

TEST_F(ScrollerCts, AccessFinalY) {
    ASSERT_EQ(0, mScroller->getFinalY());
    ASSERT_TRUE(mScroller->isFinished());

    mScroller->abortAnimation();
    ASSERT_TRUE(mScroller->isFinished());

    mScroller->setFinalY(5000);
    ASSERT_EQ(5000, mScroller->getFinalY());
    ASSERT_FALSE(mScroller->isFinished());
}

TEST_F(ScrollerCts, ScrollMode) {
    ASSERT_EQ(0, mScroller->getFinalX());
    ASSERT_EQ(0, mScroller->getFinalY());
    ASSERT_EQ(0, mScroller->getDuration());
    ASSERT_TRUE(mScroller->isFinished());

    mScroller->startScroll(0, 0, 2000, -2000, 5000);
    ASSERT_EQ(0, mScroller->getStartX());
    ASSERT_EQ(0, mScroller->getStartY());
    ASSERT_EQ(2000, mScroller->getFinalX());
    ASSERT_EQ(-2000, mScroller->getFinalY());
    ASSERT_EQ(5000, mScroller->getDuration());
    ASSERT_FALSE(mScroller->isFinished());

    std::this_thread::sleep_for(std::chrono::milliseconds(1000));

    ASSERT_TRUE(mScroller->computeScrollOffset());
    // Between the start and final position at t = 1/5 with linear-ish ramp.
    ASSERT_GT(mScroller->getCurrX(), 0);
    ASSERT_LT(mScroller->getCurrX(), 2000);
    ASSERT_GT(mScroller->getCurrY(), -2000);
    ASSERT_LE(mScroller->getCurrY(), 0);

    std::this_thread::sleep_for(std::chrono::milliseconds(4500));
    // Finished: the first post-end call FINISHES (returns true); the next
    // returns false. Converge like FlingMode.
    bool done = false;
    for (int i = 0; i < 10 && !done; i++) {
        done = !mScroller->computeScrollOffset();
    }
    ASSERT_TRUE(done);
    ASSERT_TRUE(mScroller->isFinished());
    ASSERT_EQ(2000, mScroller->getCurrX());
    ASSERT_EQ(-2000, mScroller->getCurrY());
}

TEST_F(ScrollerCts, FlingMode) {
    mScroller->fling(0, 0, -3000, 4000, INT_MIN, INT_MAX, INT_MIN, INT_MAX);
    ASSERT_EQ(0, mScroller->getStartX());
    ASSERT_EQ(0, mScroller->getStartY());
    const int duration = mScroller->getDuration();
    ASSERT_LT(mScroller->getFinalX(), 0);
    ASSERT_GT(mScroller->getFinalY(), 0);
    ASSERT_GT(duration, 0);
    ASSERT_FALSE(mScroller->isFinished());

    std::this_thread::sleep_for(std::chrono::milliseconds(duration / 3));
    ASSERT_TRUE(mScroller->computeScrollOffset());
    const int currX = mScroller->getCurrX();
    const int currY = mScroller->getCurrY();
    ASSERT_LT(currX, 0);
    ASSERT_GT(currY, 0);

    // AOSP semantics: the FIRST call past the end is the "finishing call"
    // (returns true, sets finished); only subsequent calls return false.
    // Converge: bounded polling until finished.
    std::this_thread::sleep_for(std::chrono::milliseconds(duration + 200));
    bool done = false;
    for (int i = 0; i < 20 && !done; i++) {
        done = !mScroller->computeScrollOffset();
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    ASSERT_TRUE(done);
    ASSERT_TRUE(mScroller->isFinished());
    // Monotone progress toward the final position.
    ASSERT_LE(mScroller->getCurrX(), currX);
    ASSERT_GE(mScroller->getCurrY(), currY);
}

TEST_F(ScrollerCts, AbortAnimation) {
    mScroller->startScroll(0, 0, 2000, -2000, 5000);
    mScroller->computeScrollOffset();
    ASSERT_NE(mScroller->getCurrX(), mScroller->getFinalX());
    ASSERT_NE(mScroller->getCurrY(), mScroller->getFinalY());
    ASSERT_FALSE(mScroller->isFinished());
    mScroller->abortAnimation();
    ASSERT_EQ(mScroller->getCurrX(), mScroller->getFinalX());
    ASSERT_EQ(mScroller->getCurrY(), mScroller->getFinalY());
    ASSERT_TRUE(mScroller->isFinished());

    mScroller->fling(0, 0, -3000, 4000, INT_MIN, INT_MAX, INT_MIN, INT_MAX);
    mScroller->computeScrollOffset();
    ASSERT_NE(mScroller->getCurrX(), mScroller->getFinalX());
    ASSERT_NE(mScroller->getCurrY(), mScroller->getFinalY());
    ASSERT_FALSE(mScroller->isFinished());
    mScroller->abortAnimation();
    ASSERT_EQ(mScroller->getCurrX(), mScroller->getFinalX());
    ASSERT_EQ(mScroller->getCurrY(), mScroller->getFinalY());
    ASSERT_TRUE(mScroller->isFinished());
}

TEST_F(ScrollerCts, ExtendDuration) {
    mScroller->startScroll(0, 0, 0, 0, 5000);
    ASSERT_EQ(5000, mScroller->getDuration());

    // New duration = passed time (unknown) + extend time; lower-bounded.
    mScroller->extendDuration(5000);
    ASSERT_GE(mScroller->getDuration(), 5000);
    ASSERT_FALSE(mScroller->isFinished());

    mScroller->startScroll(0, 0, 0, 0, 500);
    ASSERT_EQ(500, mScroller->getDuration());

    std::this_thread::sleep_for(std::chrono::milliseconds(1500));
    mScroller->abortAnimation();
    mScroller->extendDuration(500);
    ASSERT_GE(mScroller->getDuration(), 2000);
    ASSERT_FALSE(mScroller->isFinished());
}

TEST_F(ScrollerCts, TimePassed) {
    std::this_thread::sleep_for(std::chrono::milliseconds(1000));
    mScroller->startScroll(0, 0, 2000, -2000, 5000);
    std::this_thread::sleep_for(std::chrono::milliseconds(1000));
    // At least the slept interval has passed since start.
    ASSERT_GE(mScroller->timePassed(), 1000);
}

}  // namespace
