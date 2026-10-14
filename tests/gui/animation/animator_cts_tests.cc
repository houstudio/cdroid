// Port of AOSP CTS AnimatorTest (android-12) — Animator lifecycle surface:
// clone/start-delay/started-vs-running, interpolator, cancel/end, and the
// listener add/remove contract.
//
// Adaptations:
//  - getListeners() returns an empty vector where AOSP returns null.
//  - testEnd drives a repeating ValueAnimator and asserts via
//    getAnimatedFraction() (typed) instead of reading the animated value
//    (AnimateValue return crosses the gnu++14/17 variant ABI seam).
//  - The null-target case uses a View with the "alpha" property (the port
//    resolves named properties on View).
#include <gtest/gtest.h>
#include <cdroid.h>
#include <guienvironment.h>
#include <animation/animator.h>
#include <animation/valueanimator.h>
#include <animation/objectanimator.h>
#include <animation/interpolators.h>
#include <unistd.h>

using namespace cdroid;

namespace {

class AnimatorCts : public testing::Test {
protected:
    void TearDown() override {
        for (Animator* a : mOwned) {
            if (a->isStarted()) a->end();
            delete a;
        }
        mOwned.clear();
        // Interpolators are borrowed pointers (caller-owned, AOSP contract):
        // free them only after every animator above has ended.
        for (TimeInterpolator* i : mInterpolators) delete i;
        mInterpolators.clear();
        pumpFor(100);
    }
    std::vector<Animator*> mOwned;
    std::vector<TimeInterpolator*> mInterpolators;

    struct Flags {
        bool start = false;
        bool end = false;
        bool cancel = false;
        int repeat = 0;
    };
};

TEST_F(AnimatorCts, Constructor) {
    ValueAnimator* va = new ValueAnimator();
    ASSERT_NE(nullptr, va);
    mOwned.push_back(va);
}

TEST_F(AnimatorCts, Clone) {
    ValueAnimator* va = ValueAnimator::ofFloat({0.f, 1.f});
    va->setDuration(1000);
    Animator* clone = va->clone();
    ASSERT_EQ(1000, clone->getDuration());
    mOwned.push_back(va);
    mOwned.push_back(clone);
}

TEST_F(AnimatorCts, StartDelay) {
    ValueAnimator* va = ValueAnimator::ofFloat({0.f, 1.f});
    va->setStartDelay(1000);
    ASSERT_EQ(1000, va->getStartDelay());
    mOwned.push_back(va);
}

TEST_F(AnimatorCts, Start) {
    ValueAnimator* va = ValueAnimator::ofFloat({0.f, 1.f});
    va->setDuration(1000);
    va->start();
    ASSERT_TRUE(va->isRunning());
    ASSERT_TRUE(va->isStarted());
    mOwned.push_back(va);
}

TEST_F(AnimatorCts, GetDuration) {
    ValueAnimator* va = ValueAnimator::ofFloat({0.f, 1.f});
    va->setDuration(2000);
    va->start();
    ASSERT_EQ(2000, va->getDuration());
    mOwned.push_back(va);
}

TEST_F(AnimatorCts, IsRunning) {
    ValueAnimator* va = ValueAnimator::ofFloat({0.f, 1.f});
    va->setDuration(1000);
    ASSERT_FALSE(va->isRunning());
    va->start();
    ASSERT_TRUE(va->isRunning());
    mOwned.push_back(va);
}

TEST_F(AnimatorCts, IsStarted) {
    ValueAnimator* va = ValueAnimator::ofFloat({0.f, 1.f});
    va->setDuration(1000);
    ASSERT_FALSE(va->isRunning());
    ASSERT_FALSE(va->isStarted());
    va->setStartDelay(10000);
    va->start();
    // Delayed: started but not yet running.
    ASSERT_FALSE(va->isRunning());
    ASSERT_TRUE(va->isStarted());
    mOwned.push_back(va);
}

TEST_F(AnimatorCts, SetInterpolator) {
    ValueAnimator* va = ValueAnimator::ofFloat({0.f, 1.f});
    auto* interpolator = new AccelerateInterpolator();
    mInterpolators.push_back(interpolator);
    va->setInterpolator(interpolator);
    va->start();
    ASSERT_EQ((const TimeInterpolator*) interpolator, va->getInterpolator());
    mOwned.push_back(va);
}

TEST_F(AnimatorCts, Cancel) {
    ValueAnimator* va = ValueAnimator::ofFloat({0.f, 1.f});
    va->setDuration(1000);
    Flags flags;
    Animator::AnimatorListener listener;
    listener.onAnimationCancel = [&flags](Animator&){ flags.cancel = true; };
    va->addListener(listener);

    va->start();
    usleep(100 * 1000);
    va->cancel();
    ASSERT_FALSE(va->isRunning());
    ASSERT_TRUE(flags.cancel);
    mOwned.push_back(va);
}

TEST_F(AnimatorCts, End) {
    // AOSP uses a repeating reversing ObjectAnimator on a view's y; the
    // port drives the same contract through a repeating ValueAnimator and
    // asserts the snap-to-end via the animated fraction.
    ValueAnimator* va = ValueAnimator::ofFloat({0.f, 100.f});
    va->setDuration(1000);
    va->setRepeatCount(ValueAnimator::INFINITE);
    va->setRepeatMode(ValueAnimator::REVERSE);
    Flags flags;
    Animator::AnimatorListener listener;
    listener.onAnimationEnd = [&flags](Animator&, bool){ flags.end = true; };
    va->addListener(listener);

    va->start();
    usleep(100 * 1000);
    ASSERT_LT(va->getAnimatedFraction(), 1.f);
    va->end();
    ASSERT_FLOAT_EQ(1.f, va->getAnimatedFraction());
    ASSERT_TRUE(flags.end);
    mOwned.push_back(va);
}

TEST_F(AnimatorCts, SetListener) {
    ValueAnimator* va = ValueAnimator::ofFloat({0.f, 1.f});
    va->setDuration(5000);
    Flags flags;
    Animator::AnimatorListener listener;
    listener.onAnimationStart = [&flags](Animator&, bool){ flags.start = true; };
    listener.onAnimationEnd = [&flags](Animator&, bool){ flags.end = true; };
    listener.onAnimationCancel = [&flags](Animator&){ flags.cancel = true; };
    listener.onAnimationRepeat = [&flags](Animator&){ flags.repeat++; };
    va->addListener(listener);

    ASSERT_FALSE(flags.start);
    ASSERT_FALSE(flags.end);
    va->start();
    usleep(200 * 1000);

    ASSERT_TRUE(flags.start);
    ASSERT_FALSE(flags.end);
    va->cancel();
    pumpFor(50);
    ASSERT_TRUE(flags.cancel);

    va->end();
    pumpFor(50);
    ASSERT_TRUE(flags.end);
    mOwned.push_back(va);
}

TEST_F(AnimatorCts, RemoveListener) {
    ValueAnimator* va = ValueAnimator::ofFloat({0.f, 1.f});
    ASSERT_TRUE(va->getListeners().empty());

    Animator::AnimatorListener listener;
    va->addListener(listener);
    ASSERT_EQ(1u, va->getListeners().size());
    va->removeListener(listener);
    ASSERT_TRUE(va->getListeners().empty());
    mOwned.push_back(va);
}

TEST_F(AnimatorCts, RemoveAllListeners) {
    ValueAnimator* va = ValueAnimator::ofFloat({0.f, 1.f});
    Animator::AnimatorListener l1, l2;
    va->addListener(l1);
    va->addListener(l2);
    ASSERT_EQ(2u, va->getListeners().size());
    va->removeAllListeners();
    ASSERT_TRUE(va->getListeners().empty());
    mOwned.push_back(va);
}

TEST_F(AnimatorCts, NullObjectAnimatorTarget) {
    View view(&App::getInstance());
    view.setLayoutParams(new ViewGroup::LayoutParams(50, 50));
    GUIEnvironment::content()->addView(&view, 0);
    pumpFor(100);

    ObjectAnimator* animator = ObjectAnimator::ofFloat(&view, "alpha", {0.f, 1.f});
    animator->setDuration(5000);
    Flags flags;
    Animator::AnimatorListener listener;
    listener.onAnimationCancel = [&flags](Animator&){ flags.cancel = true; };
    animator->addListener(listener);

    animator->start();
    animator->setTarget(nullptr);
    pumpFor(100);
    GUIEnvironment::content()->removeView(&view);
    mOwned.push_back(animator);
    ASSERT_TRUE(flags.cancel);
}

}  // namespace
