// Port of the six legacy android.view.animation interpolator CTS suites
// (CTS android-16.0.0_r4, tests/tests/view/src/android/view/animation/cts/):
//   AccelerateDecelerateInterpolatorTest.java
//   AccelerateInterpolatorTest.java
//   AnticipateInterpolatorTest.java
//   CycleInterpolatorTest.java
//   DecelerateInterpolatorTest.java
//   LinearInterpolatorTest.java
//
// All cases are deterministic sampling math, so they run on the detached
// fixture (App::getInstance() only — no attached views, no pumping).
//
// Adaptations (shared by every full-run case):
//  - AnimationTestUtils.assertRunAnimation (ActivityTestRule +
//    view.startAnimation + PollingCheck against the live clock) becomes
//    deterministic: View.startAnimation sets START_ON_FIRST_FRAME and the
//    view-driven getTransformation poll pins mStartTime to the animation
//    clock; here the start time is pinned explicitly via setStartTime(now)
//    and one getTransformation at start+duration drives the run to its end
//    (firing the start/end transitions the AOSP polls wait on). The alpha
//    values then read through direct getTransformation sampling are the
//    same closed-form math AOSP samples off the ended animation.
//  - On the second run of the same Animation (the factor/cycles variants),
//    AOSP re-polls hasStarted/hasEnded without ever resetting them, so those
//    polls pass vacuously; the port keeps only the first run's flag asserts.
//  - The XML-ctor arms: AOSP wraps the parser returned by
//    Resources.getAnimation in Xml.asAttributeSet and hands it to the
//    (Context, AttributeSet) ctor at the parser's initial position (before
//    the root tag — an empty attribute view, so the factor/tension/cycles
//    reads fall back to their defaults). The port mirrors this one-to-one:
//    Resources::getAnimation returns the merged parser/AttributeSet at its
//    initial position and the (Resources*, Theme*, AttributeSet&) ctor is
//    handed it as-is.
//  - LinearInterpolator(mActivity, null)'s null AttributeSet maps to a
//    synthetic empty AttributeSet (the port's parameter is a reference).
#include <gtest/gtest.h>
#include <core/app.h>
#include <animation/animation.h>
#include <animation/animationutils.h>
#include <animation/alphaanimation.h>
#include <animation/interpolators.h>
#include <animation/transformation.h>
#include <core/attributeset.h>
#include <content/resources.h>
#include "R.h"

using namespace cdroid;

namespace {

// AOSP suites' shared tolerance (assertEquals(expected, actual, ALPHA_DELTA)).
static constexpr float ALPHA_DELTA = 0.001f;

// Deterministic replacement for AnimationTestUtils.assertRunAnimation(...
// animation) (timeout = animation.getDuration()): pin the start time, drive
// the run to its end, assert the flags the AOSP PollingChecks wait on, and
// return the pinned start time (AOSP reads anim.getStartTime() right after
// the run).
static int64_t runAnimationDeterministically(Animation* anim) {
    const int64_t start = AnimationUtils::currentAnimationTimeMillis();
    anim->setStartTime(start);
    Transformation driver;
    anim->getTransformation(start + anim->getDuration(), driver);
    EXPECT_TRUE(anim->hasStarted());
    EXPECT_TRUE(anim->hasEnded());
    return anim->getStartTime();
}

// ---- AccelerateDecelerateInterpolatorTest ----

static constexpr int64_t ACC_DEC_ALPHA_DURATION = 2000;  // R.anim.accelerate_decelerate_alpha

// Port of testConstructor.
TEST(AccelerateDecelerateInterpolatorCts, Constructor) {
    AccelerateDecelerateInterpolator defaultCtor;

    App& app = App::getInstance();
    Resources& res = app.getResources();
    Resources::Theme theme = app.getTheme();
    auto parser = res.getAnimation(gui_test::R::anim::accelerate_decelerate_alpha);
    ASSERT_NE(parser.get(), (void*)nullptr);
    AccelerateDecelerateInterpolator fromXml(&res, &theme, *parser);
}

// Port of testAccelerateDecelerateInterpolator (assertRunAnimation -> see
// the file-header adaptation note).
TEST(AccelerateDecelerateInterpolatorCts, AccelerateDecelerateInterpolator) {
    App& app = App::getInstance();
    Animation* anim = AnimationUtils::loadAnimation(&app,
            gui_test::R::anim::accelerate_decelerate_alpha);
    ASSERT_NE(anim, (void*)nullptr);
    EXPECT_EQ(ACC_DEC_ALPHA_DURATION, anim->getDuration());
    ASSERT_NE(dynamic_cast<AlphaAnimation*>(anim), (void*)nullptr);
    EXPECT_FALSE(anim->hasStarted());

    const int64_t start = runAnimationDeterministically(anim);

    Transformation transformation;
    anim->getTransformation(start, transformation);
    const float alpha1 = transformation.getAlpha();
    EXPECT_NEAR(0.0f, alpha1, ALPHA_DELTA);

    anim->getTransformation(start + 500, transformation);
    const float alpha2 = transformation.getAlpha();

    anim->getTransformation(start + 1000, transformation);
    const float alpha3 = transformation.getAlpha();

    anim->getTransformation(start + 1500, transformation);
    const float alpha4 = transformation.getAlpha();

    anim->getTransformation(start + ACC_DEC_ALPHA_DURATION, transformation);
    const float alpha5 = transformation.getAlpha();
    EXPECT_NEAR(1.0f, alpha5, ALPHA_DELTA);

    // check accelerating and decelerating delta alpha
    // starts and ends slowly, accelerates through middle
    const float delta1 = alpha2 - alpha1;
    const float delta2 = alpha3 - alpha2;
    const float delta3 = alpha4 - alpha3;
    const float delta4 = alpha5 - alpha4;
    EXPECT_LT(delta1, delta2);
    EXPECT_GT(delta3, delta4);

    delete anim;
}

// Port of testGetInterpolation.
TEST(AccelerateDecelerateInterpolatorCts, GetInterpolation) {
    AccelerateDecelerateInterpolator interpolator;

    const float alpha1 = interpolator.getInterpolation(0.0f);
    const float alpha2 = interpolator.getInterpolation(0.25f);
    const float alpha3 = interpolator.getInterpolation(0.5f);
    const float alpha4 = interpolator.getInterpolation(0.75f);
    const float alpha5 = interpolator.getInterpolation(1.0f);
    // check accelerating and decelerating delta alpha
    // starts and ends slowly, accelerates through middle
    const float delta1 = alpha2 - alpha1;
    const float delta2 = alpha3 - alpha2;
    const float delta3 = alpha4 - alpha3;
    const float delta4 = alpha5 - alpha4;
    EXPECT_LT(delta1, delta2);
    EXPECT_GT(delta3, delta4);
}

// ---- AccelerateInterpolatorTest ----

static constexpr int64_t ACCELERATE_ALPHA_DURATION = 1000;  // R.anim.accelerate_alpha

// Port of testConstructor.
TEST(AccelerateInterpolatorCts, Constructor) {
    AccelerateInterpolator defaultCtor;
    AccelerateInterpolator withFactor(1.0f);

    App& app = App::getInstance();
    Resources& res = app.getResources();
    Resources::Theme theme = app.getTheme();
    auto parser = res.getAnimation(gui_test::R::anim::accelerate_alpha);
    ASSERT_NE(parser.get(), (void*)nullptr);
    AccelerateInterpolator fromXml(&res, &theme, *parser);
}

// Port of testAccelerateInterpolator (assertRunAnimation -> see the
// file-header adaptation note; two runs off the same Animation like AOSP).
TEST(AccelerateInterpolatorCts, AccelerateInterpolator) {
    App& app = App::getInstance();
    Animation* anim = AnimationUtils::loadAnimation(&app,
            gui_test::R::anim::accelerate_alpha);
    ASSERT_NE(anim, (void*)nullptr);
    EXPECT_EQ(ACCELERATE_ALPHA_DURATION, anim->getDuration());
    ASSERT_NE(dynamic_cast<AlphaAnimation*>(anim), (void*)nullptr);

    // factor is 1.0f
    AccelerateInterpolator factorOne(1.0f);
    anim->setInterpolator(&factorOne);
    EXPECT_FALSE(anim->hasStarted());

    int64_t start = runAnimationDeterministically(anim);

    Transformation transformation;
    anim->getTransformation(start, transformation);
    const float alpha1 = transformation.getAlpha();
    EXPECT_NEAR(0.1f, alpha1, ALPHA_DELTA);

    anim->getTransformation(start + 250, transformation);
    const float alpha2 = transformation.getAlpha();

    anim->getTransformation(start + 500, transformation);
    const float alpha3 = transformation.getAlpha();

    anim->getTransformation(start + 750, transformation);
    const float alpha4 = transformation.getAlpha();

    anim->getTransformation(start + ACCELERATE_ALPHA_DURATION, transformation);
    const float alpha5 = transformation.getAlpha();
    EXPECT_NEAR(0.9f, alpha5, ALPHA_DELTA);

    // check accelerating delta alpha
    const float delta1 = alpha2 - alpha1;
    const float delta2 = alpha3 - alpha2;
    const float delta3 = alpha4 - alpha3;
    const float delta4 = alpha5 - alpha4;
    EXPECT_LT(delta1, delta2);
    EXPECT_LT(delta2, delta3);
    EXPECT_LT(delta3, delta4);

    // factor is 1.5f, it starts even slower and ends even faster than 1.0f
    AccelerateInterpolator factorOnePointFive(1.5f);
    anim->setInterpolator(&factorOnePointFive);
    start = runAnimationDeterministically(anim);

    anim->getTransformation(start, transformation);
    const float alpha6 = transformation.getAlpha();
    EXPECT_NEAR(0.1f, alpha1, ALPHA_DELTA);

    anim->getTransformation(start + 250, transformation);
    const float alpha7 = transformation.getAlpha();

    anim->getTransformation(start + 500, transformation);
    const float alpha8 = transformation.getAlpha();

    anim->getTransformation(start + 750, transformation);
    const float alpha9 = transformation.getAlpha();

    anim->getTransformation(start + ACCELERATE_ALPHA_DURATION, transformation);
    const float alpha10 = transformation.getAlpha();
    EXPECT_NEAR(0.9f, alpha5, ALPHA_DELTA);

    // check accelerating delta alpha
    const float delta5 = alpha7 - alpha6;
    const float delta6 = alpha8 - alpha7;
    const float delta7 = alpha9 - alpha8;
    const float delta8 = alpha10 - alpha9;
    EXPECT_LT(delta5, delta6);
    EXPECT_LT(delta6, delta7);
    EXPECT_LT(delta7, delta8);

    // check whether it starts even slower
    EXPECT_LT(delta5, delta1);

    delete anim;
}

// Port of testGetInterpolation.
TEST(AccelerateInterpolatorCts, GetInterpolation) {
    const float input = 0.25f;
    AccelerateInterpolator interpolator1(1.0f);
    // factor is 2.0f, it starts even slower and ends even faster than 1.0f
    AccelerateInterpolator interpolator2(2.0f);

    const float delta1 = interpolator1.getInterpolation(input);
    const float delta2 = interpolator2.getInterpolation(input);

    // check whether it starts even slower
    EXPECT_LT(delta2, delta1);

    // call directly
    AccelerateInterpolator interpolator;

    const float alpha1 = interpolator.getInterpolation(0.0f);
    const float alpha2 = interpolator.getInterpolation(0.25f);
    const float alpha3 = interpolator.getInterpolation(0.5f);
    const float alpha4 = interpolator.getInterpolation(0.75f);
    const float alpha5 = interpolator.getInterpolation(1.0f);
    // check accelerating delta alpha
    const float delta3 = alpha2 - alpha1;
    const float delta4 = alpha3 - alpha2;
    const float delta5 = alpha4 - alpha3;
    const float delta6 = alpha5 - alpha4;
    EXPECT_LT(delta3, delta4);
    EXPECT_LT(delta4, delta5);
    EXPECT_LT(delta5, delta6);
}

// ---- AnticipateInterpolatorTest ----

// Port of testConstructor (the android-16 suite carries this single arm).
TEST(AnticipateInterpolatorCts, Constructor) {
    AnticipateInterpolator defaultCtor;
}

// ---- CycleInterpolatorTest ----

static constexpr int64_t CYCLE_ALPHA_DURATION = 2000;  // R.anim.cycle_alpha

// Port of testConstructors.
TEST(CycleInterpolatorCts, Constructors) {
    CycleInterpolator oneCycle(1.0f);

    App& app = App::getInstance();
    Resources& res = app.getResources();
    Resources::Theme theme = app.getTheme();
    auto parser = res.getAnimation(gui_test::R::anim::cycle_alpha);
    ASSERT_NE(parser.get(), (void*)nullptr);
    CycleInterpolator fromXml(&res, &theme, *parser);
}

// Port of testCycleInterpolator (assertRunAnimation -> see the file-header
// adaptation note; two runs off the same Animation like AOSP).
TEST(CycleInterpolatorCts, CycleInterpolator) {
    App& app = App::getInstance();
    Animation* anim = AnimationUtils::loadAnimation(&app, gui_test::R::anim::cycle_alpha);
    ASSERT_NE(anim, (void*)nullptr);
    EXPECT_EQ(CYCLE_ALPHA_DURATION, anim->getDuration());
    ASSERT_NE(dynamic_cast<AlphaAnimation*>(anim), (void*)nullptr);

    // cycle only once.
    CycleInterpolator oneCycle(1.0f);
    anim->setInterpolator(&oneCycle);
    EXPECT_FALSE(anim->hasStarted());

    int64_t start = runAnimationDeterministically(anim);

    Transformation transformation;
    anim->getTransformation(start, transformation);
    const float alpha1 = transformation.getAlpha();
    EXPECT_NEAR(0.0f, alpha1, ALPHA_DELTA);

    anim->getTransformation(start + 500, transformation);
    const float alpha2 = transformation.getAlpha();
    EXPECT_NEAR(1.0f, alpha2, ALPHA_DELTA);

    anim->getTransformation(start + 1000, transformation);
    const float alpha3 = transformation.getAlpha();

    anim->getTransformation(start + 1500, transformation);
    const float alpha4 = transformation.getAlpha();
    EXPECT_NEAR(-1.0f, alpha4, ALPHA_DELTA);

    anim->getTransformation(start + CYCLE_ALPHA_DURATION, transformation);
    const float alpha5 = transformation.getAlpha();
    EXPECT_NEAR(0.0f, alpha5, ALPHA_DELTA);

    // check cycle sinusoidal delta alpha
    const float delta1 = alpha2 - alpha1;
    const float delta2 = alpha3 - alpha2;
    const float delta3 = alpha4 - alpha3;
    const float delta4 = alpha5 - alpha4;
    EXPECT_NEAR(alpha1, alpha3, ALPHA_DELTA);
    EXPECT_NEAR(alpha3, alpha5, ALPHA_DELTA);
    EXPECT_NEAR(alpha2, -alpha4, ALPHA_DELTA);
    EXPECT_NEAR(delta1, -delta2, ALPHA_DELTA);
    EXPECT_NEAR(delta2, delta3, ALPHA_DELTA);
    EXPECT_NEAR(delta3, -delta4, ALPHA_DELTA);

    // cycle twice.
    CycleInterpolator twoCycles(2.0f);
    anim->setInterpolator(&twoCycles);
    start = runAnimationDeterministically(anim);

    anim->getTransformation(start, transformation);
    const float alpha6 = transformation.getAlpha();
    EXPECT_NEAR(0.0f, alpha1, ALPHA_DELTA);

    anim->getTransformation(start + 250, transformation);
    const float alpha7 = transformation.getAlpha();
    EXPECT_NEAR(1.0f, alpha7, ALPHA_DELTA);

    anim->getTransformation(start + 500, transformation);
    const float alpha8 = transformation.getAlpha();

    anim->getTransformation(start + 750, transformation);
    const float alpha9 = transformation.getAlpha();
    EXPECT_NEAR(-1.0f, alpha9, ALPHA_DELTA);

    anim->getTransformation(start + 1000, transformation);
    const float alpha10 = transformation.getAlpha();

    anim->getTransformation(start + 1250, transformation);
    const float alpha11 = transformation.getAlpha();

    anim->getTransformation(start + 1500, transformation);
    const float alpha12 = transformation.getAlpha();

    anim->getTransformation(start + 1750, transformation);
    const float alpha13 = transformation.getAlpha();

    anim->getTransformation(start + CYCLE_ALPHA_DURATION, transformation);
    const float alpha14 = transformation.getAlpha();
    EXPECT_NEAR(0.0f, alpha14, ALPHA_DELTA);

    // check cycle sinusoidal delta alpha
    const float delta5 = alpha7 - alpha6;
    const float delta6 = alpha8 - alpha7;
    const float delta7 = alpha9 - alpha8;
    const float delta8 = alpha10 - alpha9;
    const float delta9 = alpha11 - alpha10;
    const float delta10 = alpha12 - alpha11;
    const float delta11 = alpha13 - alpha12;
    const float delta12 = alpha14 - alpha13;
    EXPECT_NEAR(alpha6, alpha8, ALPHA_DELTA);
    EXPECT_NEAR(alpha8, alpha10, ALPHA_DELTA);
    EXPECT_NEAR(alpha10, alpha12, ALPHA_DELTA);
    EXPECT_NEAR(alpha12, alpha14, ALPHA_DELTA);
    EXPECT_NEAR(alpha7, -alpha9, ALPHA_DELTA);
    EXPECT_NEAR(alpha9, -alpha11, ALPHA_DELTA);
    EXPECT_NEAR(alpha11, -alpha13, ALPHA_DELTA);
    EXPECT_NEAR(delta6, -delta5, ALPHA_DELTA);
    EXPECT_NEAR(delta7, delta6, ALPHA_DELTA);
    EXPECT_NEAR(delta8, -delta7, ALPHA_DELTA);
    EXPECT_NEAR(delta9, delta8, ALPHA_DELTA);
    EXPECT_NEAR(delta10, -delta9, ALPHA_DELTA);
    EXPECT_NEAR(delta11, delta10, ALPHA_DELTA);
    EXPECT_NEAR(delta12, -delta11, ALPHA_DELTA);

    // check whether it cycle the same
    EXPECT_NEAR(alpha6, alpha1, ALPHA_DELTA);
    EXPECT_NEAR(alpha7, alpha2, ALPHA_DELTA);
    EXPECT_NEAR(alpha8, alpha3, ALPHA_DELTA);
    EXPECT_NEAR(alpha9, alpha4, ALPHA_DELTA);
    EXPECT_NEAR(alpha10, alpha5, ALPHA_DELTA);
    EXPECT_NEAR(alpha10, alpha1, ALPHA_DELTA);
    EXPECT_NEAR(alpha11, alpha2, ALPHA_DELTA);
    EXPECT_NEAR(alpha12, alpha3, ALPHA_DELTA);
    EXPECT_NEAR(alpha13, alpha4, ALPHA_DELTA);
    EXPECT_NEAR(alpha14, alpha5, ALPHA_DELTA);
    EXPECT_NEAR(delta5, delta1, ALPHA_DELTA);
    EXPECT_NEAR(delta6, delta2, ALPHA_DELTA);
    EXPECT_NEAR(delta7, delta3, ALPHA_DELTA);
    EXPECT_NEAR(delta8, delta4, ALPHA_DELTA);
    EXPECT_NEAR(delta9, delta1, ALPHA_DELTA);
    EXPECT_NEAR(delta10, delta2, ALPHA_DELTA);
    EXPECT_NEAR(delta11, delta3, ALPHA_DELTA);
    EXPECT_NEAR(delta12, delta4, ALPHA_DELTA);

    delete anim;
}

// Port of testGetInterpolation.
TEST(CycleInterpolatorCts, GetInterpolation) {
    CycleInterpolator cycleInterpolator(2.0f);
    const float out1 = cycleInterpolator.getInterpolation(0.0f);
    const float out2 = cycleInterpolator.getInterpolation(0.125f);
    const float out3 = cycleInterpolator.getInterpolation(0.25f);
    const float out4 = cycleInterpolator.getInterpolation(0.375f);
    const float out5 = cycleInterpolator.getInterpolation(0.5f);
    const float out6 = cycleInterpolator.getInterpolation(0.625f);
    const float out7 = cycleInterpolator.getInterpolation(0.75f);
    const float out8 = cycleInterpolator.getInterpolation(0.875f);
    const float out9 = cycleInterpolator.getInterpolation(1.0f);
    const float delta1 = out2 - out1;
    const float delta2 = out3 - out2;
    const float delta3 = out4 - out3;
    const float delta4 = out5 - out4;
    const float delta5 = out6 - out5;
    const float delta6 = out7 - out6;
    const float delta7 = out8 - out7;
    const float delta8 = out9 - out8;
    EXPECT_NEAR(out1, out3, ALPHA_DELTA);
    EXPECT_NEAR(out3, out5, ALPHA_DELTA);
    EXPECT_NEAR(out5, out7, ALPHA_DELTA);
    EXPECT_NEAR(out7, out9, ALPHA_DELTA);
    EXPECT_NEAR(delta1, -delta2, ALPHA_DELTA);
    EXPECT_NEAR(delta2, delta3, ALPHA_DELTA);
    EXPECT_NEAR(delta3, -delta4, ALPHA_DELTA);
    EXPECT_NEAR(delta4, delta5, ALPHA_DELTA);
    EXPECT_NEAR(delta5, -delta6, ALPHA_DELTA);
    EXPECT_NEAR(delta6, delta7, ALPHA_DELTA);
    EXPECT_NEAR(delta7, -delta8, ALPHA_DELTA);

    const float timeDelta = 0.015f;
    EXPECT_NEAR(cycleInterpolator.getInterpolation(0.0f + timeDelta),
            cycleInterpolator.getInterpolation(0.5f + timeDelta), ALPHA_DELTA);
    EXPECT_NEAR(cycleInterpolator.getInterpolation(0.25f + timeDelta),
            cycleInterpolator.getInterpolation(0.75f + timeDelta), ALPHA_DELTA);
}

// ---- DecelerateInterpolatorTest ----

static constexpr int64_t DECELERATE_ALPHA_DURATION = 2000;  // R.anim.decelerate_alpha

// Port of testConstructor.
TEST(DecelerateInterpolatorCts, Constructor) {
    DecelerateInterpolator defaultCtor;
    DecelerateInterpolator withFactor(1.0f);

    App& app = App::getInstance();
    Resources& res = app.getResources();
    Resources::Theme theme = app.getTheme();
    auto parser = res.getAnimation(gui_test::R::anim::decelerate_alpha);
    ASSERT_NE(parser.get(), (void*)nullptr);
    DecelerateInterpolator fromXml(&res, &theme, *parser);
}

// Port of testDecelerateInterpolator (assertRunAnimation -> see the
// file-header adaptation note; two runs off the same Animation like AOSP).
TEST(DecelerateInterpolatorCts, DecelerateInterpolator) {
    App& app = App::getInstance();
    Animation* anim = AnimationUtils::loadAnimation(&app,
            gui_test::R::anim::decelerate_alpha);
    ASSERT_NE(anim, (void*)nullptr);
    EXPECT_EQ(DECELERATE_ALPHA_DURATION, anim->getDuration());
    ASSERT_NE(dynamic_cast<AlphaAnimation*>(anim), (void*)nullptr);

    // factor is 1.0f
    DecelerateInterpolator factorOne(1.0f);
    anim->setInterpolator(&factorOne);
    EXPECT_FALSE(anim->hasStarted());

    int64_t start = runAnimationDeterministically(anim);

    Transformation transformation;
    anim->getTransformation(start, transformation);
    const float alpha1 = transformation.getAlpha();
    EXPECT_NEAR(0.0f, alpha1, ALPHA_DELTA);

    anim->getTransformation(start + 500, transformation);
    const float alpha2 = transformation.getAlpha();

    anim->getTransformation(start + 1000, transformation);
    const float alpha3 = transformation.getAlpha();

    anim->getTransformation(start + 1500, transformation);
    const float alpha4 = transformation.getAlpha();

    anim->getTransformation(start + DECELERATE_ALPHA_DURATION, transformation);
    const float alpha5 = transformation.getAlpha();
    EXPECT_NEAR(1.0f, alpha5, ALPHA_DELTA);

    // check decelerating delta alpha
    const float delta1 = alpha2 - alpha1;
    const float delta2 = alpha3 - alpha2;
    const float delta3 = alpha4 - alpha3;
    const float delta4 = alpha5 - alpha4;
    EXPECT_GT(delta1, delta2);
    EXPECT_GT(delta2, delta3);
    EXPECT_GT(delta3, delta4);

    // factor is 1.5f, it starts even faster and ends evens slower than 1.0f
    DecelerateInterpolator factorOnePointFive(1.5f);
    anim->setInterpolator(&factorOnePointFive);
    start = runAnimationDeterministically(anim);

    anim->getTransformation(start, transformation);
    const float alpha6 = transformation.getAlpha();
    EXPECT_NEAR(0.0f, alpha1, ALPHA_DELTA);

    anim->getTransformation(start + 500, transformation);
    const float alpha7 = transformation.getAlpha();

    anim->getTransformation(start + 1000, transformation);
    const float alpha8 = transformation.getAlpha();

    anim->getTransformation(start + 1500, transformation);
    const float alpha9 = transformation.getAlpha();

    anim->getTransformation(start + DECELERATE_ALPHA_DURATION, transformation);
    const float alpha10 = transformation.getAlpha();
    EXPECT_NEAR(1.0f, alpha5, ALPHA_DELTA);

    // check decelerating delta alpha
    const float delta5 = alpha7 - alpha6;
    const float delta6 = alpha8 - alpha7;
    const float delta7 = alpha9 - alpha8;
    const float delta8 = alpha10 - alpha9;
    EXPECT_GT(delta5, delta6);
    EXPECT_GT(delta6, delta7);
    EXPECT_GT(delta7, delta8);

    // check whether it starts even faster
    EXPECT_GT(delta5, delta1);

    delete anim;
}

// Port of testGetInterpolation.
TEST(DecelerateInterpolatorCts, GetInterpolation) {
    const float input = 0.25f;
    DecelerateInterpolator interpolator1(1.0f);
    // factor is 2.0f, it starts even faster and ends evens slower than 1.0f
    DecelerateInterpolator interpolator2(2.0f);

    const float delta1 = interpolator1.getInterpolation(input);
    const float delta2 = interpolator2.getInterpolation(input);

    // check whether it starts even faster
    EXPECT_GT(delta2, delta1);
}

// ---- LinearInterpolatorTest ----

static constexpr int64_t LINEAR_ALPHA_DURATION = 500;              // R.anim.alpha
static constexpr int64_t LINEAR_ALPHA_TIME_STEP = LINEAR_ALPHA_DURATION / 5;

// Port of testConstructor (AOSP's second arm passes a null AttributeSet;
// the port's parameter is a reference, so a synthetic empty set stands in —
// the ctor reads no attributes either way).
TEST(LinearInterpolatorCts, Constructor) {
    LinearInterpolator defaultCtor;

    App& app = App::getInstance();
    Resources& res = app.getResources();
    AttributeSet nullAttrs;  // AOSP: new LinearInterpolator(mActivity, null)
    LinearInterpolator fromNullAttrs(&res, nullptr, nullAttrs);
}

// Port of testGetInterpolation.
TEST(LinearInterpolatorCts, GetInterpolation) {
    LinearInterpolator interpolator;
    const float delta1 = interpolator.getInterpolation(0.1f)
            - interpolator.getInterpolation(0.0f);
    const float delta2 = interpolator.getInterpolation(0.2f)
            - interpolator.getInterpolation(0.1f);
    const float delta3 = interpolator.getInterpolation(0.3f)
            - interpolator.getInterpolation(0.2f);
    EXPECT_NEAR(delta1, delta2, ALPHA_DELTA);
    EXPECT_NEAR(delta2, delta3, ALPHA_DELTA);
}

// Port of testLinearInterpolator (assertRunAnimation -> see the file-header
// adaptation note).
TEST(LinearInterpolatorCts, LinearInterpolator) {
    App& app = App::getInstance();
    Animation* anim = AnimationUtils::loadAnimation(&app, gui_test::R::anim::alpha);
    ASSERT_NE(anim, (void*)nullptr);
    EXPECT_EQ(LINEAR_ALPHA_DURATION, anim->getDuration());
    ASSERT_NE(dynamic_cast<AlphaAnimation*>(anim), (void*)nullptr);

    LinearInterpolator interpolator;
    anim->setInterpolator(&interpolator);
    EXPECT_FALSE(anim->hasStarted());

    const int64_t start = runAnimationDeterministically(anim);

    Transformation transformation;
    anim->getTransformation(start, transformation);
    const float alpha1 = transformation.getAlpha();
    EXPECT_NEAR(0.0f, alpha1, ALPHA_DELTA);

    anim->getTransformation(start + LINEAR_ALPHA_TIME_STEP, transformation);
    const float alpha2 = transformation.getAlpha();

    anim->getTransformation(start + LINEAR_ALPHA_TIME_STEP * 2, transformation);
    const float alpha3 = transformation.getAlpha();

    anim->getTransformation(start + LINEAR_ALPHA_TIME_STEP * 3, transformation);
    const float alpha4 = transformation.getAlpha();

    anim->getTransformation(start + LINEAR_ALPHA_TIME_STEP * 4, transformation);
    const float alpha5 = transformation.getAlpha();

    anim->getTransformation(start + LINEAR_ALPHA_DURATION, transformation);
    const float alpha6 = transformation.getAlpha();
    EXPECT_NEAR(1.0f, alpha6, ALPHA_DELTA);

    const float delta1 = alpha2 - alpha1;
    const float delta2 = alpha3 - alpha2;
    const float delta3 = alpha4 - alpha3;
    const float delta4 = alpha5 - alpha4;
    const float delta5 = alpha6 - alpha5;
    EXPECT_NEAR(delta1, delta2, ALPHA_DELTA);
    EXPECT_NEAR(delta2, delta3, ALPHA_DELTA);
    EXPECT_NEAR(delta3, delta4, ALPHA_DELTA);
    EXPECT_NEAR(delta4, delta5, ALPHA_DELTA);

    delete anim;
}

}  // namespace
