// Port of AOSP CTS ValueAnimatorTest (android-12) — ValueAnimator-specific
// surface beyond the Animator lifecycle basics: seek (setCurrentPlayTime /
// setCurrentFraction), pause listeners, reverse-right-after-start, frame
// delay, update-listener add/remove, values setter/getter, ofInt/ofFloat/
// ofArgb stepping, duration scale (areAnimatorsEnabled), and start-delay
// listener timing.
//
// Not ported:
//  - testDuration, testIsRunning, testIsStarted, testStartDelay, testCancel,
//    testSetInterpolator: already covered 1:1 by animation/valueanimator_cts_tests.cc
//    (the AnimatorTest port) — not duplicated per suite-split convention.
//  - testSetObjectValues: the surface IS ported (ValueAnimator::setObject-
//    Values — non-virtual, present for C++11/14 consumers — PVH::setObject-
//    Values + ofObject(name, evaluator, values), the ObjectAnimator
//    piecemeal variant), but the case cannot link here: the body's calls
//    carry AnimateValue& = nonstd::variant under this tree's gnu++14
//    library, which mangles differently from this TU's gnu++17
//    std::variant. One file, macro-decided: CDROID_CPP17_LIBABI (defined
//    when the library itself is built C++17) compiles the live case;
//    without it the name degrades to an empty DISABLED (SKIP) stub —
//    today's state against the stock gnu++14 library. Verified green in
//    the cdroidTest experiment (C++17 library): SetObjectValues + suite
//    38/38.
//  - setEvaluator (newer-AOSP surface): no standalone case; the setter is
//    exercised inside SetObjectValues' body under the same gate.
//
// Second wave (cases below AnimationDurationNoShortenByTinkeredScale): the
// android-12 @Test surface above is complete, so the file extends to the
// newer-AOSP ValueAnimator CTS surface — getTotalDuration math, clone
// independence, delay-phase end()/cancel() listener contracts, run-phase
// cancel counts, RESTART/REVERSE listener sequencing, reverse() mid-run,
// seek after end, seek-before-start continuation, setFloatValues/
// setIntValues value reset, and the delay->running transition.
//
// Adaptations:
//  - AOSP reads getAnimatedValue() / getAnimatedValue(name); both return the
//    AnimateValue variant, which mangles differently at the library's
//    gnu++14 vs this target's gnu++17 (ABI seam) — values are verified
//    through the TYPED keyframe path (getValues(idx/name)->getKeyframes() ->
//    Float/IntKeyframeSet::get{Float,Int}Value at getAnimatedFraction()), or
//    through a View target's getY() (the full apply pipeline).
//  - AnimationActivity scaffolding (ball ShapeHolder + bounce/color
//    animators) is replaced by an attached plain View driven through its
//    registered "y" property, mirroring the activity's fixture animator
//    (ObjectAnimator ofFloat(view, "y", 200, 400), AccelerateInterpolator).
//  - Mockito verify(timeout/within) -> flags/counters + pumpUntil windows.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <guienvironment.h>
#include <animation/animator.h>
#include <animation/valueanimator.h>
#include <animation/objectanimator.h>
#include <animation/propertyvaluesholder.h>
#include <animation/keyframeset.h>
#include <animation/interpolators.h>
#include <core/systemclock.h>
#include <algorithm>
#include <unistd.h>

using namespace cdroid;

namespace {

constexpr float EPSILON = 0.0001f;

// AOSP ValueAnimatorTest.TestInterpolator: input * input.
class TestInterpolator : public BaseInterpolator {
public:
    float getInterpolation(float input) const override { return input * input; }
};

class ValueAnimatorCts : public testing::Test {
protected:
    void SetUp() override {
        // AOSP @BeforeClass: pin the duration scale at 1 for the whole class.
        mPreviousAnimatorScale = ValueAnimator::getDurationScale();
        ValueAnimator::setDurationScale(1.0f);
        // AOSP @Before: mActivity.createAnimatorWithDuration(mDuration) —
        // the activity animates its ball holder's "y" property.
        mBallView = new View(&App::getInstance());
        mBallView->setLayoutParams(new ViewGroup::LayoutParams(100, 100));
        GUIEnvironment::content()->addView(mBallView, 0);
        pumpFor(50);
        // createAnimator already registers in mOwned.
        mValueAnimator = createAnimatorWithDuration(mDuration);
    }

    void TearDown() override {
        // Order that holds against the port's animation handler: settle the
        // animators first, unstage the target, THEN free the animators and
        // finally the view (ObjectAnimators keep a raw target pointer).
        for (Animator* a : mOwned) {
            // INFINITE-repeat animators: end() applies the final value
            // through the port's handler and faults during teardown;
            // cancel() unwinds cleanly.
            if (a->isStarted()) a->cancel();
        }
        pumpFor(50);
        if (mBallView) {
            GUIEnvironment::content()->removeView(mBallView);
            pumpFor(50);
        }
        for (Animator* a : mOwned) delete a;
        mOwned.clear();
        for (TimeInterpolator* i : mInterpolators) delete i;
        mInterpolators.clear();
        if (mBallView) {
            delete mBallView;
            mBallView = nullptr;
        }
        ValueAnimator::setDurationScale(mPreviousAnimatorScale);
        pumpFor(50);
    }

    // AnimationActivity.createAnimator* equivalents (view + "y", start 200,
    // delta 200, AccelerateInterpolator).
    ValueAnimator* createAnimator(int64_t duration, int repeatCount, int repeatMode) {
        ValueAnimator* anim = ObjectAnimator::ofFloat(
                mBallView, "y", {mActivityStartY, mActivityStartY + mActivityDeltaY});
        anim->setDuration(duration);
        anim->setRepeatCount(repeatCount);
        auto* interpolator = new AccelerateInterpolator();
        mInterpolators.push_back(interpolator);
        anim->setInterpolator(interpolator);
        anim->setRepeatMode(repeatMode);
        mOwned.push_back(anim);
        return anim;
    }
    ValueAnimator* createAnimatorWithDuration(int64_t duration) {
        return createAnimator(duration, ValueAnimator::INFINITE, ValueAnimator::REVERSE);
    }
    ValueAnimator* createAnimatorWithRepeatMode(int repeatMode) {
        return createAnimator(1000, ValueAnimator::INFINITE, repeatMode);
    }
    ValueAnimator* createAnimatorWithRepeatCount(int repeatCount) {
        return createAnimator(1000, repeatCount, ValueAnimator::REVERSE);
    }

    // Typed animated-value read (getAnimatedValue is AnimateValue-typed = ABI
    // seam): recompute through the typed keyframe set at the current
    // (already-interpolated) fraction — the same call calculateValue made.
    float floatValue(ValueAnimator* anim, float interpolatedFraction, int idx = 0) {
        auto* pvh = anim->getValues(idx);
        EXPECT_NE(nullptr, pvh);
        auto* kfs = pvh ? dynamic_cast<FloatKeyframeSet*>(pvh->getKeyframes()) : nullptr;
        EXPECT_NE(nullptr, kfs);
        return kfs ? kfs->getFloatValue(interpolatedFraction) : 0.f;
    }
    int intValue(ValueAnimator* anim, float interpolatedFraction, int idx = 0) {
        auto* pvh = anim->getValues(idx);
        EXPECT_NE(nullptr, pvh);
        auto* kfs = pvh ? dynamic_cast<IntKeyframeSet*>(pvh->getKeyframes()) : nullptr;
        EXPECT_NE(nullptr, kfs);
        return kfs ? kfs->getIntValue(interpolatedFraction) : 0;
    }

    const int64_t mDuration = 2000;
    const float mActivityStartY = 200.f;
    const float mActivityDeltaY = 200.f;
    View* mBallView = nullptr;
    ValueAnimator* mValueAnimator = nullptr;
    std::vector<Animator*> mOwned;
    std::vector<TimeInterpolator*> mInterpolators;
    float mPreviousAnimatorScale = 1.0f;
};

TEST_F(ValueAnimatorCts, RepeatMode) {
    ValueAnimator* animator = createAnimatorWithRepeatMode(ValueAnimator::RESTART);
    animator->start();
    pumpFor(50);
    ASSERT_EQ(ValueAnimator::RESTART, animator->getRepeatMode());
}

TEST_F(ValueAnimatorCts, RepeatCount) {
    const int repeatCount = 2;
    ValueAnimator* animator = createAnimatorWithRepeatCount(repeatCount);
    animator->start();
    pumpFor(50);
    ASSERT_EQ(repeatCount, animator->getRepeatCount());
}

// An animator with a start delay must call onAnimationStart(...) only when
// the delay ends and onAnimationEnd(...) when the duration runs out.
TEST_F(ValueAnimatorCts, ListenerCallbackWithStartDelay) {
    ValueAnimator* anim = ValueAnimator::ofFloat({0.f, 1.f});
    mOwned.push_back(anim);
    anim->setStartDelay(300);
    anim->setDuration(300);
    int startCount = 0, endCount = 0;
    bool startIsReverse = true, endIsReverse = true;
    Animator::AnimatorListener listener;
    listener.onAnimationStart = [&](Animator&, bool isReverse) {
        startCount++;
        startIsReverse = isReverse;
    };
    listener.onAnimationEnd = [&](Animator&, bool isReverse) {
        endCount++;
        endIsReverse = isReverse;
    };
    anim->addListener(listener);

    anim->start();
    // AOSP: verify(..., timeout(450)).onAnimationStart(anim, false) and
    // onAnimationEnd(anim, false) — delay 300 + duration 300.
    pumpUntil([&] { return startCount == 1 && endCount == 1; }, 1500);
    ASSERT_EQ(1, startCount);
    ASSERT_FALSE(startIsReverse);
    ASSERT_EQ(1, endCount);
    ASSERT_FALSE(endIsReverse);
}

TEST_F(ValueAnimatorCts, GetCurrentPlayTime) {
    mValueAnimator->start();
    pumpFor(100);
    ASSERT_GT(mValueAnimator->getCurrentPlayTime(), 0);
}

TEST_F(ValueAnimatorCts, SetCurrentPlayTime) {
    ValueAnimator* anim = ValueAnimator::ofFloat({0.f, 100.f});
    anim->setDuration(mDuration);
    ValueAnimator* delayedAnim = ValueAnimator::ofFloat({0.f, 100.f});
    delayedAnim->setDuration(mDuration);
    delayedAnim->setStartDelay(mDuration);
    mOwned.push_back(anim);
    mOwned.push_back(delayedAnim);

    const int64_t proposedCurrentPlayTime = mDuration / 2;
    anim->setCurrentPlayTime(mDuration / 2);
    ASSERT_EQ(proposedCurrentPlayTime, anim->getCurrentPlayTime());
    ASSERT_NEAR(.5f, anim->getAnimatedFraction(), EPSILON);
    ASSERT_NEAR(50.f, floatValue(anim, anim->getAnimatedFraction()), EPSILON);

    delayedAnim->setCurrentPlayTime(mDuration / 2);
    ASSERT_EQ(proposedCurrentPlayTime, delayedAnim->getCurrentPlayTime());
    ASSERT_NEAR(.5f, delayedAnim->getAnimatedFraction(), EPSILON);
    ASSERT_NEAR(50.f, floatValue(delayedAnim, delayedAnim->getAnimatedFraction()), EPSILON);

    // Still true a little later: the seek result must be based on the seek
    // time, not the wall clock (AOSP SystemClock.sleep with no frames).
    usleep(100 * 1000);
    ASSERT_EQ(proposedCurrentPlayTime, anim->getCurrentPlayTime());
    ASSERT_NEAR(.5f, anim->getAnimatedFraction(), EPSILON);
    ASSERT_NEAR(50.f, floatValue(anim, anim->getAnimatedFraction()), EPSILON);

    ASSERT_EQ(proposedCurrentPlayTime, delayedAnim->getCurrentPlayTime());
    ASSERT_NEAR(.5f, delayedAnim->getAnimatedFraction(), EPSILON);
    ASSERT_NEAR(50.f, floatValue(delayedAnim, delayedAnim->getAnimatedFraction()), EPSILON);

    // Start the delayed animation: the play time must not be affected by
    // playing during the delay.
    delayedAnim->start();
    ASSERT_EQ(proposedCurrentPlayTime, delayedAnim->getCurrentPlayTime());
    ASSERT_NEAR(.5f, delayedAnim->getAnimatedFraction(), EPSILON);
    ASSERT_NEAR(50.f, floatValue(delayedAnim, delayedAnim->getAnimatedFraction()), EPSILON);

    pumpFor(100);
    ASSERT_GT(delayedAnim->getCurrentPlayTime(), proposedCurrentPlayTime);
    ASSERT_GT(delayedAnim->getAnimatedFraction(), .5f);
    ASSERT_GT(floatValue(delayedAnim, delayedAnim->getAnimatedFraction()), 50.f);

    delayedAnim->cancel();
}

TEST_F(ValueAnimatorCts, PauseListener) {
    // Two pause listeners; the second one is removed after pause.
    int l1Pause = 0, l2Pause = 0, l1Resume = 0, l2Resume = 0;
    Animator::AnimatorPauseListener l1, l2;
    l1.onAnimationPause = [&](Animator&) { l1Pause++; };
    l2.onAnimationPause = [&](Animator&) { l2Pause++; };
    l1.onAnimationResume = [&](Animator&) { l1Resume++; };
    l2.onAnimationResume = [&](Animator&) { l2Resume++; };

    ValueAnimator* a1 = ValueAnimator::ofFloat({0.f, 1.f});
    mOwned.push_back(a1);
    a1->addPauseListener(l1);
    a1->addPauseListener(l2);
    a1->start();
    a1->pause();
    ASSERT_EQ(1, l1Pause);
    ASSERT_EQ(1, l2Pause);
    // Removal takes a copy of the SAME listener variable (identity-based).
    a1->removePauseListener(l2);
    a1->resume();
    pumpFor(50);
    ASSERT_EQ(1, l1Resume);
    ASSERT_EQ(0, l2Resume);
}

TEST_F(ValueAnimatorCts, SetCurrentPlayTimeAfterStart) {
    // Set current play time right after start() on a non-delayed animation.
    const int64_t duration = 100;
    const float seekFraction = 0.2f;

    ValueAnimator* anim = ValueAnimator::ofFloat({0.f, 1.f});
    mOwned.push_back(anim);
    anim->setDuration(duration);
    anim->setInterpolator(nullptr);  // port maps null to LinearInterpolator

    int endCount = 0;
    bool endIsReverse = true;
    Animator::AnimatorListener listener;
    listener.onAnimationEnd = [&](Animator&, bool isReverse) {
        endCount++;
        endIsReverse = isReverse;
    };
    anim->addListener(listener);

    float fractionOnFirstFrame = -1.f;
    bool firstFrameChecked = false;
    bool laterFractionsMonotonic = true;
    ValueAnimator::AnimatorUpdateListener update;
    update = [&](ValueAnimator& animation) {
        if (fractionOnFirstFrame < 0) {
            fractionOnFirstFrame = animation.getAnimatedFraction();
            firstFrameChecked = true;
        } else if (animation.getAnimatedFraction() < fractionOnFirstFrame) {
            laterFractionsMonotonic = false;
        }
    };
    anim->start();
    anim->addUpdateListener(update);
    anim->setCurrentPlayTime((int64_t)(seekFraction * (float)duration));

    const int64_t beganAt = SystemClock::uptimeMillis();
    pumpUntil([&] { return endCount > 0; }, 400);
    const int64_t elapsed = SystemClock::uptimeMillis() - beganAt;
    ASSERT_TRUE(firstFrameChecked);
    ASSERT_NEAR(seekFraction, fractionOnFirstFrame, EPSILON);
    ASSERT_TRUE(laterFractionsMonotonic);
    ASSERT_EQ(1, endCount);
    ASSERT_FALSE(endIsReverse);
    // AOSP: onAnimationEnd verified within(200) of the first frame.
    EXPECT_LE(elapsed, 250);
}

TEST_F(ValueAnimatorCts, SetCurrentFraction) {
    ValueAnimator* anim = ValueAnimator::ofFloat({0.f, 100.f});
    anim->setDuration(mDuration);
    mOwned.push_back(anim);
    const int64_t proposedCurrentPlayTime = mDuration / 2;

    anim->setCurrentFraction(.5f);
    ASSERT_EQ(proposedCurrentPlayTime, anim->getCurrentPlayTime());
    ASSERT_NEAR(.5f, anim->getAnimatedFraction(), EPSILON);
    ASSERT_NEAR(50.f, floatValue(anim, anim->getAnimatedFraction()), EPSILON);

    // Still true a little later: seek-based, not wall-clock based.
    usleep(100 * 1000);
    ASSERT_EQ(proposedCurrentPlayTime, anim->getCurrentPlayTime());
    ASSERT_NEAR(.5f, anim->getAnimatedFraction(), EPSILON);
    ASSERT_NEAR(50.f, floatValue(anim, anim->getAnimatedFraction()), EPSILON);
}

TEST_F(ValueAnimatorCts, ReverseRightAfterStart) {
    // reverse() right after start() triggers an immediate end() at fraction 0.
    ValueAnimator* anim = ValueAnimator::ofFloat({0.f, 100.f});
    anim->setDuration(mDuration);
    mOwned.push_back(anim);
    anim->start();
    ASSERT_TRUE(anim->isStarted());
    anim->reverse();
    ASSERT_FALSE(anim->isStarted());
    ASSERT_FLOAT_EQ(0.f, anim->getAnimatedFraction());
}

TEST_F(ValueAnimatorCts, GetFrameDelay) {
    const long previousFrameDelay = ValueAnimator::getFrameDelay();
    const long frameDelay = 10;
    mValueAnimator->setFrameDelay(frameDelay);
    mValueAnimator->start();
    pumpFor(100);
    const long actualFrameDelay = mValueAnimator->getFrameDelay();
    // AOSP leaves the frame delay set; restore it for suite hygiene.
    ValueAnimator::setFrameDelay(previousFrameDelay);
    ASSERT_EQ(frameDelay, actualFrameDelay);
}

TEST_F(ValueAnimatorCts, UpdateListeners) {
    int l1Calls = 0, l2Calls = 0, l3Calls = 0, l4Calls = 0;
    ValueAnimator::AnimatorUpdateListener l1, l2, l3, l4;
    l1 = [&](ValueAnimator&) { l1Calls++; };
    l2 = [&](ValueAnimator&) { l2Calls++; };
    l3 = [&](ValueAnimator&) { l3Calls++; };
    l4 = [&](ValueAnimator&) { l4Calls++; };

    int endCount = 0;
    bool endIsReverse = true;
    Animator::AnimatorListener listener;
    listener.onAnimationEnd = [&](Animator&, bool isReverse) {
        endCount++;
        endIsReverse = isReverse;
    };

    ValueAnimator* a1 = ValueAnimator::ofFloat({0.f, 1.f});
    mOwned.push_back(a1);
    a1->setDuration(50);
    a1->addUpdateListener(l1);
    a1->addUpdateListener(l2);
    a1->removeAllUpdateListeners();

    a1->addUpdateListener(l3);
    a1->addUpdateListener(l4);
    // Removal takes a copy of the SAME listener variable (identity-based).
    a1->removeUpdateListener(l3);

    a1->addListener(listener);
    a1->start();
    pumpUntil([&] { return endCount > 0; }, 400);
    ASSERT_EQ(1, endCount);
    ASSERT_FALSE(endIsReverse);

    ASSERT_EQ(0, l1Calls);
    ASSERT_EQ(0, l2Calls);
    ASSERT_EQ(0, l3Calls);
    ASSERT_GE(l4Calls, 1);
}

TEST_F(ValueAnimatorCts, ValuesSetterAndGetter) {
    ValueAnimator* a2 = ValueAnimator::ofPropertyValuesHolder({});
    mOwned.push_back(a2);
    PropertyValuesHolder* p1 = PropertyValuesHolder::ofFloat("scaleX", {0.f, 1.f});
    PropertyValuesHolder* p2 = PropertyValuesHolder::ofFloat("scaleY", {1.f, 2.f});
    a2->setValues({p1, p2});  // a2 owns p1/p2 from here on
    ASSERT_EQ(2u, a2->getValues().size());

    // AOSP reuses the SAME holder objects in a second animator (GC handles
    // sharing); the C++ port's animators own their holders, so a1 gets deep
    // copies — exercising the getter contract the same way.
    ValueAnimator* a1 = ValueAnimator::ofPropertyValuesHolder(
            {new PropertyValuesHolder(*p1), new PropertyValuesHolder(*p2)});
    mOwned.push_back(a1);
    a1->setDuration(50);

    float minX = 1e9f, maxX = -1e9f, minY = 1e9f, maxY = -1e9f;
    ValueAnimator::AnimatorUpdateListener update;
    update = [&](ValueAnimator& animation) {
        const float t = animation.getAnimatedFraction();
        auto* hx = animation.getValues("scaleX");
        auto* hy = animation.getValues("scaleY");
        EXPECT_NE(nullptr, hx);
        EXPECT_NE(nullptr, hy);
        if (!hx || !hy) return;
        auto* kx = dynamic_cast<FloatKeyframeSet*>(hx->getKeyframes());
        auto* ky = dynamic_cast<FloatKeyframeSet*>(hy->getKeyframes());
        EXPECT_NE(nullptr, kx);
        EXPECT_NE(nullptr, ky);
        if (!kx || !ky) return;
        const float scaleX = kx->getFloatValue(t);
        const float scaleY = ky->getFloatValue(t);
        minX = std::min(minX, scaleX);
        maxX = std::max(maxX, scaleX);
        minY = std::min(minY, scaleY);
        maxY = std::max(maxY, scaleY);
    };
    a1->addUpdateListener(update);

    int endCount = 0;
    bool endIsReverse = true;
    Animator::AnimatorListener l1;
    l1.onAnimationEnd = [&](Animator&, bool isReverse) {
        endCount++;
        endIsReverse = isReverse;
    };
    a1->addListener(l1);

    a1->start();
    pumpUntil([&] { return endCount > 0; }, 400);
    ASSERT_EQ(1, endCount);
    ASSERT_FALSE(endIsReverse);
    // Every observed update kept scaleX within [0, 1] and scaleY within [1, 2].
    ASSERT_GE(minX, 0.f);
    ASSERT_LE(maxX, 1.f);
    ASSERT_GE(minY, 1.f);
    ASSERT_LE(maxY, 2.f);
}

// AOSP testSetObjectValues (ValueAnimatorTest.java:424): setObjectValues(
// PointF(0,0), PointF(1,1)) with a custom TypeEvaluator — every update's
// animated PointF must stay within [0,1] and onAnimationEnd(false) must fire
// inside the verify window. The entry point ships for all consumers
// (non-virtual ValueAnimator::setObjectValues — C++11/14 apps call it fine),
// but THIS CASE can only exist where the library itself is built C++17: the
// body's calls carry AnimateValue& = nonstd::variant under the stock gnu++14
// library, which mangles differently from this TU's gnu++17 std::variant —
// the symbols cannot link. So against the stock library the case compiles
// as an empty DISABLED (SKIP) stub, and comes alive whole under
// CDROID_CPP17_LIBABI (the library built C++17 — the cdroidTest experiment,
// where it runs green: SetObjectValues + suite 38/38).
#ifdef CDROID_CPP17_LIBABI
namespace {
// AOSP's anonymous TypeEvaluator<PointF> with its tmpValue scratch — the
// port's evaluator shape is the TypeEvaluatorFn free function; the out
// param IS the scratch (KeyframeSet::getValue hands its mAnimatedValue
// buffer in). The AOSP lerp formula kept verbatim — it is the
// reverse-direction blend (fraction*start + (1-fraction)*end), walking
// (1,1) -> (0,0); with symmetric endpoints both axes stay inside [0,1].
AnimateValue& testPointFEvaluator(float fraction, AnimateValue& out,
        const AnimateValue& startValue, const AnimateValue& endValue) {
    const PointF& s = GET_VARIANT(startValue, PointF);
    const PointF& e = GET_VARIANT(endValue, PointF);
    PointF tmpValue;
    tmpValue.x = fraction * s.x + (1.f - fraction) * e.x;
    tmpValue.y = fraction * s.y + (1.f - fraction) * e.y;
    out = tmpValue;
    return out;
}
} // namespace

TEST_F(ValueAnimatorCts, SetObjectValues) {
    ValueAnimator* a1 = new ValueAnimator();
    mOwned.push_back(a1);
    a1->setDuration(50);
    a1->setObjectValues({AnimateValue(PointF{0.f, 0.f}), AnimateValue(PointF{1.f, 1.f})});
    a1->setEvaluator(testPointFEvaluator);

    bool inBounds = true;
    ValueAnimator::AnimatorUpdateListener update;
    update = [&](ValueAnimator& animation) {
        // AOSP casts (PointF) animation.getAnimatedValue(); the port reads
        // the PointF alternative out of the AnimateValue variant.
        const PointF& point = GET_VARIANT(animation.getAnimatedValue(), PointF);
        if (!(point.x >= 0.f && point.x <= 1.f)) inBounds = false;
        if (!(point.y >= 0.f && point.y <= 1.f)) inBounds = false;
    };
    a1->addUpdateListener(update);

    int endCount = 0;
    bool endIsReverse = true;
    Animator::AnimatorListener l1;
    l1.onAnimationEnd = [&](Animator&, bool isReverse) {
        endCount++;
        endIsReverse = isReverse;
    };
    a1->addListener(l1);

    a1->start();
    pumpUntil([&] { return endCount > 0; }, 400);
    ASSERT_EQ(1, endCount);
    ASSERT_FALSE(endIsReverse);
    ASSERT_TRUE(inBounds);
}
#else
TEST_F(ValueAnimatorCts, DISABLED_SetObjectValues) {
}
#endif // CDROID_CPP17_LIBABI

// AOSP testEnd: a repeating REVERSE ObjectAnimator on the ball's "y" must
// snap the property to the end value on end().
TEST_F(ValueAnimatorCts, End) {
    const float startY = mActivityStartY;
    const float endY = mActivityStartY + mActivityDeltaY;
    ObjectAnimator* objAnimator = ObjectAnimator::ofFloat(mBallView, "y", {startY, endY});
    mOwned.push_back(objAnimator);
    objAnimator->setDuration(mDuration);
    objAnimator->setRepeatCount(ValueAnimator::INFINITE);
    auto* interpolator = new AccelerateInterpolator();
    mInterpolators.push_back(interpolator);
    objAnimator->setInterpolator(interpolator);
    objAnimator->setRepeatMode(ValueAnimator::REVERSE);
    objAnimator->start();
    pumpFor(100);
    objAnimator->end();
    pumpFor(50);
    ASSERT_FLOAT_EQ(endY, mBallView->getY());
}

TEST_F(ValueAnimatorCts, GetAnimatedFraction) {
    ValueAnimator* animator = ValueAnimator::ofFloat({0.f, 1.f});
    mOwned.push_back(animator);
    animator->setDuration(200);
    float lastFraction = 0.f;
    bool fractionMonotonic = true;
    bool fractionWithinBounds = true;
    ValueAnimator::AnimatorUpdateListener update;
    update = [&](ValueAnimator& animation) {
        const float currentFraction = animation.getAnimatedFraction();
        if (currentFraction < lastFraction) fractionMonotonic = false;
        lastFraction = currentFraction;
        if (currentFraction > 1.f) fractionWithinBounds = false;
    };
    int endCount = 0;
    Animator::AnimatorListener listener;
    listener.onAnimationEnd = [&](Animator&, bool) { endCount++; };
    animator->addUpdateListener(update);
    animator->addListener(listener);

    animator->start();
    pumpUntil([&] { return endCount > 0; }, 800);
    ASSERT_EQ(1, endCount);
    ASSERT_TRUE(fractionMonotonic);
    ASSERT_TRUE(fractionWithinBounds);
    ASSERT_FLOAT_EQ(1.0f, animator->getAnimatedFraction());
}

TEST_F(ValueAnimatorCts, GetAnimatedValue) {
    ValueAnimator* animator = ValueAnimator::ofFloat({0.f, 1.f});
    mOwned.push_back(animator);
    TestInterpolator interpolator;
    animator->setInterpolator(&interpolator);
    const int sliceNum = 10;
    for (int i = 0; i <= sliceNum; i++) {
        const float fraction = (float) i / sliceNum;
        animator->setCurrentFraction(fraction);
        // Values are 0..1, so the animated float equals the interpolated
        // fraction; the second line is the typed-value path (getAnimatedValue
        // crosses the ABI seam).
        EXPECT_NEAR(interpolator.getInterpolation(fraction),
                    animator->getAnimatedFraction(), EPSILON);
        EXPECT_NEAR(interpolator.getInterpolation(fraction),
                    floatValue(animator, animator->getAnimatedFraction()), EPSILON);
    }
}

TEST_F(ValueAnimatorCts, GetAnimatedValue_PropertyName) {
    PropertyValuesHolder* pvhX = PropertyValuesHolder::ofFloat("x", {100.f, -100.f});
    PropertyValuesHolder* pvhY = PropertyValuesHolder::ofFloat("y", {0.f, 1.f});
    ValueAnimator* animator = ValueAnimator::ofPropertyValuesHolder({pvhX, pvhY});
    mOwned.push_back(animator);
    TestInterpolator interpolator;
    animator->setInterpolator(&interpolator);
    const int sliceNum = 10;
    for (int i = 0; i <= sliceNum; i++) {
        const float fraction = (float) i / sliceNum;
        animator->setCurrentFraction(fraction);
        // "y" animates 0..1, so its value equals the interpolated fraction;
        // read through the typed keyframe path of the NAMED holder.
        auto* hy = animator->getValues("y");
        ASSERT_NE(nullptr, hy);
        auto* ky = dynamic_cast<FloatKeyframeSet*>(hy->getKeyframes());
        ASSERT_NE(nullptr, ky);
        EXPECT_NEAR(interpolator.getInterpolation(fraction),
                    ky->getFloatValue(animator->getAnimatedFraction()), EPSILON);
    }
}

TEST_F(ValueAnimatorCts, OfFloat) {
    const float start = 0.0f;
    const float end = 1.0f;
    ValueAnimator* animator = ValueAnimator::ofFloat({start, end});
    mOwned.push_back(animator);
    animator->setDuration(mDuration);
    animator->setRepeatCount(ValueAnimator::INFINITE);
    auto* interpolator = new AccelerateInterpolator();
    mInterpolators.push_back(interpolator);
    animator->setInterpolator(interpolator);
    animator->setRepeatMode(ValueAnimator::RESTART);

    animator->start();
    pumpFor(100);
    ASSERT_TRUE(animator->isRunning());

    const float animatedValue = floatValue(animator, animator->getAnimatedFraction());
    ASSERT_GE(animatedValue, start);
    ASSERT_LE(animatedValue, end);
}

TEST_F(ValueAnimatorCts, OfInt) {
    const int start = 0;
    const int end = 10;
    ValueAnimator* animator = ValueAnimator::ofInt({start, end});
    mOwned.push_back(animator);
    animator->setDuration(mDuration);
    animator->setRepeatCount(ValueAnimator::INFINITE);
    auto* interpolator = new AccelerateInterpolator();
    mInterpolators.push_back(interpolator);
    animator->setInterpolator(interpolator);
    animator->setRepeatMode(ValueAnimator::RESTART);

    animator->start();
    pumpFor(100);
    ASSERT_TRUE(animator->isRunning());

    const int animatedValue = intValue(animator, animator->getAnimatedFraction());
    ASSERT_GE(animatedValue, start);
    ASSERT_LE(animatedValue, end);
}

TEST_F(ValueAnimatorCts, OfArgb) {
    const int start = 0xffff0000;
    const int end = 0xff0000ff;
    const int startRed = Color::red(start);
    const int startBlue = Color::blue(start);
    const int endRed = Color::red(end);
    const int endBlue = Color::blue(end);

    ValueAnimator* animator = ValueAnimator::ofArgb({start, end});
    mOwned.push_back(animator);
    animator->setDuration(mDuration);

    volatile bool fractionPassed = false;
    ValueAnimator::AnimatorUpdateListener update;
    update = [&](ValueAnimator& animation) {
        if (animation.getAnimatedFraction() > .05f) fractionPassed = true;
    };
    animator->addUpdateListener(update);

    animator->start();
    ASSERT_TRUE(animator->isRunning());

    // Interpolated fraction must pass 0.05 (default accelerate-decelerate
    // needs overall fraction ~0.3, ~650 ms of the 2 s duration).
    pumpUntil([&] { return fractionPassed; }, 1200);
    ASSERT_TRUE(fractionPassed);

    // Typed animated-value read: ofArgb sets the ArgbEvaluator on the int
    // keyframe set, so getIntValue() walks the channels (the library-side
    // evaluator call is fine; the test only rides the typed int result).
    const int animatedValue = intValue(animator, animator->getAnimatedFraction());
    const int alpha = Color::alpha(animatedValue);
    const int red = Color::red(animatedValue);
    const int green = Color::green(animatedValue);
    const int blue = Color::blue(animatedValue);
    ASSERT_LT(red, startRed);
    ASSERT_GT(red, endRed);
    ASSERT_GT(blue, startBlue);
    ASSERT_LT(blue, endBlue);
    ASSERT_EQ(255, alpha);
    ASSERT_EQ(0, green);

    animator->cancel();
    pumpFor(50);
}

TEST_F(ValueAnimatorCts, NoDelayOnSeekAnimation) {
    ValueAnimator* animator = ValueAnimator::ofFloat({0.f, 1.f});
    mOwned.push_back(animator);
    animator->setInterpolator(LinearInterpolator::Instance);
    animator->setStartDelay(1000);
    animator->setDuration(300);
    animator->setCurrentPlayTime(150);
    int startCount = 0;
    Animator::AnimatorListener watcher;
    watcher.onAnimationStart = [&](Animator&, bool) { startCount++; };
    animator->addListener(watcher);
    animator->start();
    ASSERT_EQ(1, startCount);
    // The seek overrides the 1000 ms start delay: linear 150/300 = 0.5.
    ASSERT_GE(animator->getAnimatedFraction(), .5f);
    ASSERT_GE(floatValue(animator, animator->getAnimatedFraction()), .5f);
    animator->cancel();
}

TEST_F(ValueAnimatorCts, NotifiesAfterEnd) {
    ValueAnimator* animator = ValueAnimator::ofFloat({0.f, 1.f});
    mOwned.push_back(animator);
    bool startCalled = false, startStatesOk = false;
    bool endCalled = false, endStatesOk = false;
    Animator::AnimatorListener listener;
    listener.onAnimationStart = [&](Animator& animation, bool) {
        startCalled = true;
        startStatesOk = animation.isStarted() && animation.isRunning();
    };
    listener.onAnimationEnd = [&](Animator& animation, bool) {
        endCalled = true;
        endStatesOk = !animation.isRunning() && !animation.isStarted();
    };
    animator->addListener(listener);
    animator->start();
    animator->end();
    ASSERT_TRUE(startCalled);
    ASSERT_TRUE(startStatesOk);
    ASSERT_TRUE(endCalled);
    ASSERT_TRUE(endStatesOk);
}

TEST_F(ValueAnimatorCts, AnimatorsEnabled) {
    const float currentDurationScale = ValueAnimator::getDurationScale();
    // AOSP testAnimatorsEnabledImpl(true)
    {
        int endCount = 0;
        ValueAnimator* animator = ValueAnimator::ofFloat({0.f, 1.f});
        mOwned.push_back(animator);
        animator->setDuration(1000);
        Animator::AnimatorListener listener;
        listener.onAnimationEnd = [&](Animator&, bool) { endCount++; };
        animator->addListener(listener);
        animator->start();
        pumpFor(50);

        ValueAnimator::setDurationScale(1.f);
        ASSERT_TRUE(ValueAnimator::areAnimatorsEnabled());
        pumpFor(100);
        ASSERT_FALSE(endCount) << "Animator ended too early when animators enabled";
        animator->end();
    }
    // AOSP testAnimatorsEnabledImpl(false)
    {
        int endCount = 0;
        ValueAnimator* animator = ValueAnimator::ofFloat({0.f, 1.f});
        mOwned.push_back(animator);
        animator->setDuration(1000);
        Animator::AnimatorListener listener;
        listener.onAnimationEnd = [&](Animator&, bool) { endCount++; };
        animator->addListener(listener);
        animator->start();
        pumpFor(50);

        ValueAnimator::setDurationScale(0.f);
        ASSERT_FALSE(ValueAnimator::areAnimatorsEnabled());
        pumpFor(100);
        ASSERT_TRUE(endCount) << "Animator did not end when animators disabled";
        animator->end();
    }
    // AOSP finally: restore the scale for the rest of the tests.
    ValueAnimator::setDurationScale(currentDurationScale);
}

TEST_F(ValueAnimatorCts, AnimationDurationNoShortenByTinkeredScale) {
    const int64_t expectedDurationMs = 1000;
    const int64_t minDurationMs = expectedDurationMs;
    const int64_t maxDurationMs = expectedDurationMs + 200;

    const float currentDurationScale = ValueAnimator::getDurationScale();
    ValueAnimator* animator = ValueAnimator::ofFloat({0.f, 1.f});
    mOwned.push_back(animator);
    animator->setInterpolator(LinearInterpolator::Instance);
    animator->setDuration(expectedDurationMs);
    ASSERT_EQ(expectedDurationMs, animator->getDuration());

    int64_t endAnimationTime = -1;
    Animator::AnimatorListener listener;
    listener.onAnimationEnd = [&](Animator&, bool) {
        if (endAnimationTime < 0) endAnimationTime = SystemClock::uptimeMillis();
    };
    animator->addListener(listener);

    // AOSP: pin the scale at 1 and verify it stuck before timing the run.
    ValueAnimator::setDurationScale(1.0f);
    ASSERT_FLOAT_EQ(1.0f, ValueAnimator::getDurationScale());
    const int64_t startAnimationTime = SystemClock::uptimeMillis();
    animator->start();
    pumpUntil([&] { return endAnimationTime >= 0; }, 2100);
    // AOSP finally: restore the scale for the rest of the tests.
    ValueAnimator::setDurationScale(currentDurationScale);

    ASSERT_GE(endAnimationTime, startAnimationTime);
    const int64_t totalTime = endAnimationTime - startAnimationTime;
    ASSERT_GE(totalTime, minDurationMs)
            << "ValueAnimator duration shorter than " << minDurationMs << " ms";
    ASSERT_LE(totalTime, maxDurationMs)
            << "ValueAnimator duration longer than " << maxDurationMs << " ms";
}

// AOSP getTotalDuration(): INFINITE repeat count maps to DURATION_INFINITE,
// everything else is startDelay + duration * (repeatCount + 1).
TEST_F(ValueAnimatorCts, GetTotalDuration) {
    ValueAnimator* animator = ValueAnimator::ofFloat({0.f, 1.f});
    mOwned.push_back(animator);
    animator->setDuration(200);
    animator->setStartDelay(100);
    animator->setRepeatCount(2);
    ASSERT_EQ(700, animator->getTotalDuration());  // 100 + 200 * 3

    animator->setRepeatCount(0);
    ASSERT_EQ(300, animator->getTotalDuration());  // 100 + 200 * 1

    animator->setRepeatCount(ValueAnimator::INFINITE);
    ASSERT_EQ(Animator::DURATION_INFINITE, animator->getTotalDuration());
}

// AOSP clone() beyond AnimatorCts.Clone's duration copy: the clone carries
// the setup but fresh runtime state and deep-copied values; mutating or
// running the clone must not disturb the original.
TEST_F(ValueAnimatorCts, CloneIndependence) {
    ValueAnimator* orig = ValueAnimator::ofFloat({0.f, 100.f});
    mOwned.push_back(orig);
    orig->setDuration(1500);
    orig->setRepeatCount(1);
    orig->setRepeatMode(ValueAnimator::REVERSE);
    orig->setStartDelay(50);
    orig->setInterpolator(LinearInterpolator::Instance);

    ValueAnimator* copy = orig->clone();
    ASSERT_NE(orig, copy);
    mOwned.push_back(copy);

    // Copied setup...
    ASSERT_EQ(1500, copy->getDuration());
    ASSERT_EQ(1, copy->getRepeatCount());
    ASSERT_EQ(ValueAnimator::REVERSE, copy->getRepeatMode());
    ASSERT_EQ(50, copy->getStartDelay());
    ASSERT_EQ(orig->getInterpolator(), copy->getInterpolator());
    // ...but fresh runtime state and a deep copy of the values.
    ASSERT_FALSE(copy->isStarted());
    ASSERT_FALSE(copy->isRunning());
    ASSERT_FLOAT_EQ(0.f, copy->getAnimatedFraction());
    ASSERT_NEAR(50.f, floatValue(copy, .5f), EPSILON);

    // Mutating the clone's values leaves the original's keyframes untouched.
    copy->setFloatValues({0.f, 1.f});
    ASSERT_NEAR(.5f, floatValue(copy, .5f), EPSILON);
    ASSERT_NEAR(50.f, floatValue(orig, .5f), EPSILON);

    // Running the clone leaves the original un-started, and the clone's own
    // duration change does not leak back either.
    copy->setDuration(100);
    ASSERT_EQ(1500, orig->getDuration());
    int copyEnd = 0;
    Animator::AnimatorListener l;
    l.onAnimationEnd = [&](Animator&, bool) { copyEnd++; };
    copy->addListener(l);
    copy->start();
    ASSERT_TRUE(copy->isStarted());
    ASSERT_FALSE(orig->isStarted());
    // The clone copied the 50 ms start delay: it flips to running only once
    // that delay elapses.
    pumpUntil([&] { return copy->isRunning(); }, 400);
    ASSERT_TRUE(copy->isRunning());
    ASSERT_FALSE(orig->isStarted());
    copy->cancel();
    pumpFor(30);
    ASSERT_EQ(1, copyEnd);
}

// AOSP end() during the start delay: the animator skips the delay, notifies
// start then end exactly once each (no cancel), snaps to the end value, and
// is no longer started. The start listener stays postponed while the delay
// is still running.
TEST_F(ValueAnimatorCts, EndDuringDelay) {
    ValueAnimator* anim = ValueAnimator::ofFloat({0.f, 100.f});
    mOwned.push_back(anim);
    anim->setDuration(300);
    anim->setInterpolator(LinearInterpolator::Instance);
    anim->setStartDelay(10000);

    int startCount = 0, endCount = 0, cancelCount = 0;
    Animator::AnimatorListener listener;
    listener.onAnimationStart = [&](Animator&, bool) { startCount++; };
    listener.onAnimationEnd = [&](Animator&, bool) { endCount++; };
    listener.onAnimationCancel = [&](Animator&) { cancelCount++; };
    anim->addListener(listener);

    anim->start();
    ASSERT_TRUE(anim->isStarted());
    ASSERT_FALSE(anim->isRunning());
    // During the delay the start listener is still postponed.
    ASSERT_EQ(0, startCount);

    anim->end();
    ASSERT_EQ(1, startCount);
    ASSERT_EQ(1, endCount);
    ASSERT_EQ(0, cancelCount);
    ASSERT_FALSE(anim->isStarted());
    ASSERT_FLOAT_EQ(1.f, anim->getAnimatedFraction());
}

// AOSP cancel() during the start delay: the start notification that the
// delay postponed fires now, followed by cancel and end; cancel does not
// seek, so the fraction is untouched.
TEST_F(ValueAnimatorCts, CancelDuringDelay) {
    ValueAnimator* anim = ValueAnimator::ofFloat({0.f, 100.f});
    mOwned.push_back(anim);
    anim->setDuration(300);
    anim->setInterpolator(LinearInterpolator::Instance);
    anim->setStartDelay(10000);

    std::vector<std::string> events;
    Animator::AnimatorListener listener;
    listener.onAnimationStart = [&](Animator&, bool) { events.push_back("start"); };
    listener.onAnimationEnd = [&](Animator&, bool) { events.push_back("end"); };
    listener.onAnimationCancel = [&](Animator&) { events.push_back("cancel"); };
    anim->addListener(listener);

    anim->start();
    ASSERT_TRUE(anim->isStarted());
    anim->cancel();
    // AOSP order: the postponed start notification, then cancel, then end.
    ASSERT_EQ(3u, events.size());
    if (events.size() == 3u) {
        ASSERT_EQ("start", events[0]);
        ASSERT_EQ("cancel", events[1]);
        ASSERT_EQ("end", events[2]);
    }
    ASSERT_FALSE(anim->isStarted());
    ASSERT_FALSE(anim->isRunning());
    // No frame ever animated: the fraction stays at 0.
    ASSERT_FLOAT_EQ(0.f, anim->getAnimatedFraction());
}

// AOSP cancel() while running: exactly one start (from the beginning), then
// one cancel and one end; end fires on cancel.
TEST_F(ValueAnimatorCts, CancelDuringRun) {
    ValueAnimator* anim = ValueAnimator::ofFloat({0.f, 100.f});
    mOwned.push_back(anim);
    anim->setDuration(500);
    anim->setInterpolator(LinearInterpolator::Instance);

    int startCount = 0, endCount = 0, cancelCount = 0;
    bool startIsReverse = true;
    Animator::AnimatorListener listener;
    listener.onAnimationStart = [&](Animator&, bool isReverse) {
        startCount++;
        startIsReverse = isReverse;
    };
    listener.onAnimationEnd = [&](Animator&, bool) { endCount++; };
    listener.onAnimationCancel = [&](Animator&) { cancelCount++; };
    anim->addListener(listener);

    anim->start();
    pumpFor(120);
    ASSERT_TRUE(anim->isRunning());
    ASSERT_EQ(1, startCount);
    ASSERT_FALSE(startIsReverse);
    ASSERT_EQ(0, endCount);
    ASSERT_EQ(0, cancelCount);

    anim->cancel();
    pumpFor(50);
    ASSERT_EQ(1, cancelCount);
    ASSERT_EQ(1, endCount);
    ASSERT_EQ(1, startCount);
    ASSERT_FALSE(anim->isStarted());
}

// AOSP repeat semantics via listener sequencing: repeatCount = 1 with
// RESTART yields start -> repeat -> end, the repeat firing at the cycle
// boundary, and the second cycle wrapping the fraction back near 0.
TEST_F(ValueAnimatorCts, RepeatListenerSequencing) {
    ValueAnimator* anim = ValueAnimator::ofFloat({0.f, 1.f});
    mOwned.push_back(anim);
    anim->setDuration(100);
    anim->setInterpolator(LinearInterpolator::Instance);
    anim->setRepeatCount(1);
    anim->setRepeatMode(ValueAnimator::RESTART);

    std::vector<std::string> events;
    bool endIsReverse = true;
    float fractionAtRepeat = -1.f;
    float minFractionAfterRepeat = 1e9f;
    bool repeatSeen = false;
    Animator::AnimatorListener listener;
    listener.onAnimationStart = [&](Animator&, bool) { events.push_back("start"); };
    listener.onAnimationRepeat = [&](Animator&) {
        events.push_back("repeat");
        repeatSeen = true;
        fractionAtRepeat = anim->getAnimatedFraction();
    };
    listener.onAnimationEnd = [&](Animator&, bool isReverse) {
        events.push_back("end");
        endIsReverse = isReverse;
    };
    ValueAnimator::AnimatorUpdateListener update;
    update = [&](ValueAnimator& animation) {
        if (repeatSeen) {
            minFractionAfterRepeat = std::min(minFractionAfterRepeat,
                                              animation.getAnimatedFraction());
        }
    };
    anim->addUpdateListener(update);
    anim->addListener(listener);

    anim->start();
    pumpUntil([&] { return events.size() >= 3; }, 800);
    ASSERT_EQ(3u, events.size());
    if (events.size() == 3u) {
        ASSERT_EQ("start", events[0]);
        ASSERT_EQ("repeat", events[1]);
        ASSERT_EQ("end", events[2]);
    }
    // The repeat fires at the top of the first cycle, and the second cycle
    // then plays through low fractions again (RESTART wraps to the start).
    ASSERT_TRUE(repeatSeen);
    ASSERT_GT(fractionAtRepeat, .5f);
    ASSERT_LT(minFractionAfterRepeat, .5f);
    ASSERT_FALSE(endIsReverse);
}

// AOSP REVERSE repeat mode: an odd repeat count ends the animation back at
// the start value (fraction 0) after exactly one repeat notification.
TEST_F(ValueAnimatorCts, RepeatReverseEndsAtStart) {
    ValueAnimator* anim = ValueAnimator::ofFloat({0.f, 100.f});
    mOwned.push_back(anim);
    anim->setDuration(100);
    anim->setInterpolator(LinearInterpolator::Instance);
    anim->setRepeatCount(1);
    anim->setRepeatMode(ValueAnimator::REVERSE);

    int repeatCalls = 0, endCount = 0;
    bool endIsReverse = true;
    Animator::AnimatorListener listener;
    listener.onAnimationRepeat = [&](Animator&) { repeatCalls++; };
    listener.onAnimationEnd = [&](Animator&, bool isReverse) {
        endCount++;
        endIsReverse = isReverse;
    };
    anim->addListener(listener);

    anim->start();
    pumpUntil([&] { return endCount > 0; }, 800);
    ASSERT_EQ(1, endCount);
    ASSERT_EQ(1, repeatCalls);
    // Even number of half-cycles in REVERSE mode: ends on the start value.
    ASSERT_FLOAT_EQ(0.f, anim->getAnimatedFraction());
    // REVERSE repeat mode is not reverse(): the animator never played
    // backwards, so the end notification carries isReverse = false.
    ASSERT_FALSE(endIsReverse);
}

// AOSP reverse() mid-run: the animation plays the remaining fraction
// backwards down to 0 and ends with the reverse flag set on onAnimationEnd.
TEST_F(ValueAnimatorCts, ReverseDuringRun) {
    ValueAnimator* anim = ValueAnimator::ofFloat({0.f, 100.f});
    mOwned.push_back(anim);
    anim->setDuration(400);
    anim->setInterpolator(LinearInterpolator::Instance);

    int endCount = 0;
    bool endIsReverse = false;
    Animator::AnimatorListener listener;
    listener.onAnimationEnd = [&](Animator&, bool isReverse) {
        endCount++;
        endIsReverse = isReverse;
    };
    float minFractionAfterReverse = 1e9f;
    bool reverseApplied = false;
    ValueAnimator::AnimatorUpdateListener update;
    update = [&](ValueAnimator& animation) {
        if (reverseApplied) {
            minFractionAfterReverse = std::min(minFractionAfterReverse,
                                               animation.getAnimatedFraction());
        }
    };
    anim->addListener(listener);
    anim->addUpdateListener(update);

    anim->start();
    pumpFor(100);
    ASSERT_TRUE(anim->isRunning());
    const float fractionAtReverse = anim->getAnimatedFraction();
    ASSERT_GT(fractionAtReverse, 0.f);
    ASSERT_LT(fractionAtReverse, 1.f);
    ASSERT_TRUE(anim->canReverse());

    reverseApplied = true;
    anim->reverse();
    pumpUntil([&] { return endCount > 0; }, 800);
    ASSERT_EQ(1, endCount);
    // Ended by playing backwards: reverse end notification, fraction at 0.
    ASSERT_TRUE(endIsReverse);
    ASSERT_FLOAT_EQ(0.f, anim->getAnimatedFraction());
    ASSERT_LT(minFractionAfterReverse, fractionAtReverse);
    ASSERT_FALSE(anim->isStarted());
}

// AOSP seek on an ended animator (newer CTS setCurrentPlayTimeAfterEnd):
// the seek updates play time / fraction / value but does not restart the
// animation, and the result is seek-based (stable as time passes).
TEST_F(ValueAnimatorCts, SeekAfterEnd) {
    ValueAnimator* anim = ValueAnimator::ofFloat({0.f, 100.f});
    mOwned.push_back(anim);
    anim->setDuration(200);
    anim->setInterpolator(LinearInterpolator::Instance);

    int endCount = 0;
    Animator::AnimatorListener listener;
    listener.onAnimationEnd = [&](Animator&, bool) { endCount++; };
    anim->addListener(listener);

    anim->start();
    pumpUntil([&] { return endCount > 0; }, 600);
    ASSERT_EQ(1, endCount);
    ASSERT_FLOAT_EQ(1.f, anim->getAnimatedFraction());

    anim->setCurrentPlayTime(100);
    ASSERT_FALSE(anim->isStarted());
    ASSERT_EQ(100, anim->getCurrentPlayTime());
    ASSERT_NEAR(.5f, anim->getAnimatedFraction(), EPSILON);
    ASSERT_NEAR(50.f, floatValue(anim, anim->getAnimatedFraction()), EPSILON);

    // Still true a little later: seek-based, not wall-clock based.
    usleep(100 * 1000);
    ASSERT_FALSE(anim->isStarted());
    ASSERT_EQ(100, anim->getCurrentPlayTime());
    ASSERT_NEAR(.5f, anim->getAnimatedFraction(), EPSILON);
    ASSERT_NEAR(50.f, floatValue(anim, anim->getAnimatedFraction()), EPSILON);
}

// AOSP seek before start (newer CTS setCurrentFractionBeforeStart): the
// stored seek position carries into start(); the first animated update
// reports the seeked fraction and the run continues monotonically to end.
TEST_F(ValueAnimatorCts, SetCurrentFractionBeforeStartThenRun) {
    ValueAnimator* anim = ValueAnimator::ofFloat({0.f, 1.f});
    mOwned.push_back(anim);
    anim->setDuration(200);
    anim->setInterpolator(LinearInterpolator::Instance);

    anim->setCurrentFraction(.5f);
    ASSERT_EQ(100, anim->getCurrentPlayTime());
    ASSERT_NEAR(.5f, anim->getAnimatedFraction(), EPSILON);

    float firstFraction = -1.f;
    bool monotonic = true;
    ValueAnimator::AnimatorUpdateListener update;
    update = [&](ValueAnimator& animation) {
        const float fraction = animation.getAnimatedFraction();
        if (firstFraction < 0) {
            firstFraction = fraction;
        } else if (fraction < firstFraction - EPSILON) {
            monotonic = false;
        }
    };
    int endCount = 0;
    Animator::AnimatorListener listener;
    listener.onAnimationEnd = [&](Animator&, bool) { endCount++; };
    anim->addUpdateListener(update);
    anim->addListener(listener);

    anim->start();
    pumpUntil([&] { return endCount > 0; }, 600);
    ASSERT_EQ(1, endCount);
    // start() resumes from the stored seek fraction, not from 0.
    ASSERT_NEAR(.5f, firstFraction, EPSILON);
    ASSERT_TRUE(monotonic);
}

// AOSP setFloatValues (newer CTS): replaces the animated range on an
// existing animator; later seeks evaluate against the new keyframes.
TEST_F(ValueAnimatorCts, SetFloatValuesReset) {
    ValueAnimator* anim = ValueAnimator::ofFloat({0.f, 100.f});
    mOwned.push_back(anim);
    anim->setDuration(300);
    anim->setInterpolator(LinearInterpolator::Instance);

    anim->setCurrentFraction(.5f);
    ASSERT_NEAR(50.f, floatValue(anim, anim->getAnimatedFraction()), EPSILON);

    anim->setFloatValues({0.f, 1.f, 2.f});
    ASSERT_EQ(1u, anim->getValues().size());
    // Three values in, three keyframes out (the set was replaced, not
    // merged), and the value now follows the new 0..2 range.
    ASSERT_EQ(3u, anim->getValues(0)->getKeyframes()->getKeyframes().size());
    anim->setCurrentFraction(.5f);
    ASSERT_NEAR(1.f, floatValue(anim, anim->getAnimatedFraction()), EPSILON);
}

// Shape companion for the mInitialized tail (android-36:542/570). The
// reset itself is a verbatim line whose ABSENCE is not differentially
// observable in this configuration: the holder-level setValues already
// rebuilds the keyframes, and the default evaluator takes the same path
// either way. A true differential catcher needs the AnimateValue-typed
// evaluator path (ofObject/setEvaluator) — the C++14/17 variant ABI seam
// keeps that out of this TU. This verifies the swap-then-seek shape stays
// correct through a full initialize -> swap -> seek cycle.
TEST_F(ValueAnimatorCts, SetFloatValuesReinitializesAfterRun) {
    ValueAnimator* anim = ValueAnimator::ofFloat({0.f, 100.f});
    mOwned.push_back(anim);
    anim->setDuration(100);
    anim->setInterpolator(LinearInterpolator::Instance);

    anim->start();
    pumpUntil([] { return false; }, 200);   // let it finish (initializes)
    anim->end();   // full cycle: the swap below hits an initialized animator

    anim->setFloatValues({0.f, 2.f});
    anim->setCurrentFraction(.5f);
    ASSERT_NEAR(1.f, floatValue(anim, anim->getAnimatedFraction()), EPSILON);
}

// AOSP setIntValues (newer CTS): same replacement contract for int-valued
// animators.
TEST_F(ValueAnimatorCts, SetIntValuesReset) {
    ValueAnimator* anim = ValueAnimator::ofInt({0, 100});
    mOwned.push_back(anim);
    anim->setDuration(300);
    anim->setInterpolator(LinearInterpolator::Instance);

    anim->setCurrentFraction(.5f);
    ASSERT_EQ(50, intValue(anim, anim->getAnimatedFraction()));

    anim->setIntValues({0, 2, 4});
    ASSERT_EQ(3u, anim->getValues(0)->getKeyframes()->getKeyframes().size());
    anim->setCurrentFraction(.5f);
    ASSERT_EQ(2, intValue(anim, anim->getAnimatedFraction()));
}

// AOSP delayed start transition (newer CTS): once the start delay elapses
// the animator flips from started-only to running while staying started.
TEST_F(ValueAnimatorCts, IsRunningAfterDelayElapses) {
    ValueAnimator* anim = ValueAnimator::ofFloat({0.f, 1.f});
    mOwned.push_back(anim);
    anim->setDuration(300);
    anim->setInterpolator(LinearInterpolator::Instance);
    anim->setStartDelay(200);

    anim->start();
    ASSERT_TRUE(anim->isStarted());
    ASSERT_FALSE(anim->isRunning());
    pumpUntil([&] { return anim->isRunning(); }, 800);
    ASSERT_TRUE(anim->isRunning());
    ASSERT_TRUE(anim->isStarted());
    anim->cancel();
    pumpFor(30);
    ASSERT_FALSE(anim->isStarted());
}

}  // namespace
