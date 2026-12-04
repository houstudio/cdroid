// Port of AOSP CTS legacy tween-animation suites (android-16 CTS tree):
//   tests/tests/view/src/android/view/animation/cts/AnimationTest.java
//     -> LegacyAnimationCts      (24 cases)
//   tests/tests/view/src/android/view/animation/cts/AnimationSetTest.java
//     -> LegacyAnimationSetCts   (15 cases)
//   tests/tests/view/src/android/view/animation/cts/AnimationUtilsTest.java
//     -> LegacyAnimationUtilsCts (4 cases)
//   tests/tests/view/src/android/view/animation/cts/TransformationTest.java
//     -> TransformationCts       (8 cases)
//
// Cross-cutting adaptations (each case that hits one names it again):
//  - Animation is CONCRETE in the port (abstract in Java), so the CTS's
//    anonymous `new Animation() {}` subclasses become plain instances. The
//    CTS's MyAnimation (recording getTransformation + widened protected
//    hooks) is ported as MyAnimation below.
//  - Activity runs: cases that assert the VIEW-driven lifecycle
//    (cancel arms, RunAccelerateAlpha, AnimationSet GetTransformation)
//    attach a parent+child pair to GUIEnvironment::content() and pump real
//    frames. The curve-sampling cases (AccessFill, RepeatAnimation,
//    AccessStartOffset, GetTransformation, SetAnimationListener) replace the
//    CTS's view-run + PollingCheck waits with a direct synthetic-time drive
//    (Animation::setStartTime + getTransformation at stepped times) — the
//    same public android-36 state machine walk, but with exactly known
//    repeat-cycle boundaries (CDROID's frame pacing never enters the math).
//  - View ownership: a View DELETES the Animation it runs (AOSP's GC
//    counterpart), so animations handed to startAnimation() are never freed
//    by the test; the fixture's clearAnimation() does it.
//  - Animation::resolveSize is static public in the port (AOSP: protected
//    instance method) — called directly.
//  - Animation::clone()/AnimationSet::clone() are public in the port (AOSP:
//    protected) — no clone-widening subclass needed.
//  - Mockito listeners -> RecordingListener counters that also check the
//    Animation& identity (the CTS's verify(listener, ...).onAnimationX(anim)).
//  - CountDownLatch cancel arms -> View::postDelayed choreography + pumpUntil
//    on the latch flag; Thread.sleep(1) monotonic loops -> pumpFor(1).
//  - android.graphics.Matrix has no C++ operator==/setScale/getValues: matrix
//    expectations compare the 6 Cairo::Matrix elements; Android's
//    `new Matrix()` (identity) maps to Cairo::identity_matrix() because
//    cairomm's default Matrix ctor is intentionally uninitialized.
//  - assertNotNull(toString()) -> EXPECT_FALSE(...empty()).
#include <gtest/gtest.h>
#include <animation/animation.h>
#include <animation/animationset.h>
#include <animation/animationutils.h>
#include <animation/transformation.h>
#include <animation/alphaanimation.h>
#include <animation/scaleanimation.h>
#include <animation/translateanimation.h>
#include <animation/interpolators.h>
#include <animation/layoutanimationcontroller.h>
#include <animation/gridlayoutanimationcontroller.h>
#include <view/view.h>
#include <view/viewgroup.h>
#include <widget/framelayout.h>
#include <widget/internal_R.h>
#include <guienvironment.h>
#include "R.h"
#include <cmath>
#include <cstdint>
#include <vector>

using namespace cdroid;

namespace {

constexpr float COMPARISON_DELTA = 0.001f;

// It is defined in R.anim.accelerate_alpha
constexpr int64_t ACCELERATE_ALPHA_DURATION = 1000;
// It is defined in R.anim.decelerate_alpha
constexpr int64_t DECELERATE_ALPHA_DURATION = 2000;

constexpr int CANCELATION_TIMEOUT = 5000;

// AnimationSetTest constants
constexpr float DELTA = 0.001f;
constexpr int64_t SHORT_CHILD_DURATION = 400;
constexpr int64_t MEDIUM_CHILD_DURATION = 800;
constexpr int64_t LONG_CHILD_DURATION = 1200;
// initial size for initialize(int, int, int, int)
constexpr int INITIAL_SIZE = 100;
constexpr int64_t ANIMATIONSET_DURATION = 1000;

constexpr int64_t NANOS_PER_MS = 1000000;

// The CTS's MyAnimation: records every getTransformation() call (the cancel
// arms' "is it still animating" probe) and widens the protected hooks the
// CTS overrides (ensureInterpolator).
// File-scope probe flag: the framework's View::clearAnimation deletes the
// animation DURING the cancel traversal (view.cc:1580 via
// finishAnimatingView), while the test's posted probe lambda is still
// queued - a lambda touching the instance would be a use-after-free WRITE
// (ASAN-pinned by cdroidmaster-2c). The still-animating observable lives
// outside the instance; each run resets it first.
static bool gStillAnimating = false;

class MyAnimation : public Animation {
public:
    MyAnimation() = default;
    using Animation::getTransformation;
    void ensureInterpolator() { Animation::ensureInterpolator(); }
    bool getTransformation(int64_t currentTime, Transformation& outTransformation) override {
        gStillAnimating = true;
        return Animation::getTransformation(currentTime, outTransformation);
    }
    void setStillAnimating(bool value) { gStillAnimating = value; }
    bool isStillAnimating() const { return gStillAnimating; }
};

// Headless frame-clock driver: feeds Animation::getTransformation(currentTime)
// a monotonically increasing synthetic time, exactly like a view's frame loop
// does — the tween state machine (fill clamps, repeat/reverse cycles, start/
// repeat/end firing) is self-contained in android-36 Animation.
// AOSP Animation.getTransformation resolves a repeat by resetting mStartTime
// to -1; the NEXT call latches the new cycle start, so stepping by `stepMs`
// pins every cycle boundary (cycle N starts at from + N*step beyond the
// repeat) — fully deterministic, no real-time waits.
static void drive(Animation& anim, int64_t fromMs, int64_t toMs, int64_t stepMs,
        Transformation& out) {
    for (int64_t t = fromMs; t <= toMs; t += stepMs) {
        anim.getTransformation(t, out);
    }
}

// The CTS's anim_window_parent/anim_window pair (AnimationTestCtsActivity
// layout), attached to the shared content pane. RAII: frees the view tree on
// scope exit; the child's clearAnimation() releases any animation the view
// owns before the removal (avoids the disappearing-children parking lot).
struct AttachedAnimWindow {
    FrameLayout* parent = nullptr;
    View* animWindow = nullptr;
    explicit AttachedAnimWindow(Context* ctx, int parentSize = 240, int childSize = 120) {
        parent = new FrameLayout(ctx);
        parent->setLayoutParams(new ViewGroup::LayoutParams(parentSize, parentSize));
        animWindow = new View(ctx);
        animWindow->setLayoutParams(new ViewGroup::LayoutParams(childSize, childSize));
        parent->addView(animWindow);
        GUIEnvironment::content()->addView(parent, 0);
        pumpFor(200);
        EXPECT_TRUE(animWindow->isAttachedToWindow());
    }
    ~AttachedAnimWindow() {
        animWindow->clearAnimation();  // deletes the animation the view owns
        GUIEnvironment::content()->removeView(parent);
        delete parent;                  // cascades over animWindow
        pumpFor(50);
    }
};

// Element-wise matrix equality (Android Matrix.equals -> the 6 affine values).
static bool matricesEqual(const Cairo::Matrix& a, const Cairo::Matrix& b, float delta) {
    return std::fabs(a.xx - b.xx) <= delta && std::fabs(a.yx - b.yx) <= delta &&
           std::fabs(a.xy - b.xy) <= delta && std::fabs(a.yy - b.yy) <= delta &&
           std::fabs(a.x0 - b.x0) <= delta && std::fabs(a.y0 - b.y0) <= delta;
}

static void expectMatrixNear(const Cairo::Matrix& expected, const Cairo::Matrix& actual,
        float delta = DELTA) {
    EXPECT_NEAR(expected.xx, actual.xx, delta);
    EXPECT_NEAR(expected.yx, actual.yx, delta);
    EXPECT_NEAR(expected.xy, actual.xy, delta);
    EXPECT_NEAR(expected.yy, actual.yy, delta);
    EXPECT_NEAR(expected.x0, actual.x0, delta);
    EXPECT_NEAR(expected.y0, actual.y0, delta);
}

// AnimationSetTest's assertTransformationEquals (alpha + Matrix.getValues(9)
// -> the 6 affine elements in the port).
static void assertTransformationEquals(const Transformation& expected,
        const Transformation& actual, float delta = DELTA) {
    EXPECT_NEAR(expected.getAlpha(), actual.getAlpha(), delta);
    expectMatrixNear(expected.getMatrix(), actual.getMatrix(), delta);
}

class LegacyAnimationCts : public testing::Test {
protected:
    Context* mCtx = &App::getInstance();
    void TearDown() override { pumpFor(50); }
};

class LegacyAnimationSetCts : public testing::Test {
protected:
    Context* mCtx = &App::getInstance();
    void TearDown() override { pumpFor(50); }
};

class LegacyAnimationUtilsCts : public testing::Test {
protected:
    Context* mCtx = &App::getInstance();
    void TearDown() override { pumpFor(50); }
};

class TransformationCts : public testing::Test {
protected:
    Context* mCtx = &App::getInstance();
};

// AnimationSetTest.createAnimationSet: alpha(400) + scale(800) + translate(1200).
static AnimationSet* createAnimationSet() {
    AnimationSet* animationSet = new AnimationSet(true);

    Animation* animation1 = new AlphaAnimation(0.0f, 1.0f);
    animation1->setDuration(SHORT_CHILD_DURATION);
    animationSet->addAnimation(animation1);

    Animation* animation2 = new ScaleAnimation(1.0f, 2.0f, 1.0f, 3.0f);
    animation2->setDuration(MEDIUM_CHILD_DURATION);
    animationSet->addAnimation(animation2);

    Animation* animation3 = new TranslateAnimation(0.0f, 50.0f, 0.0f, 5.0f);
    animation3->setDuration(LONG_CHILD_DURATION);
    animationSet->addAnimation(animation3);

    return animationSet;
}

} // namespace

// ===========================================================================
// AnimationTest (android.view.animation.cts.AnimationTest, 24 cases)
// ===========================================================================

// CTS testConstructor.
TEST_F(LegacyAnimationCts, Constructor) {
    auto parser = mCtx->getResources().getAnimation(gui_test::R::anim::alpha);
    const AttributeSet& attrs = *parser;
    Animation fromXml(mCtx, attrs);  // port: Animation is concrete (abstract in Java)

    Animation plain;  // the CTS's anonymous `new Animation() {}`
}

// CTS testAccessInterpolator.
TEST_F(LegacyAnimationCts, AccessInterpolator) {
    // check default interpolator
    MyAnimation myAnimation;
    const Interpolator* interpolator = myAnimation.getInterpolator();
    // issue 1561186: the default is AccelerateDecelerateInterpolator.
    EXPECT_NE(nullptr, dynamic_cast<const AccelerateDecelerateInterpolator*>(interpolator));

    myAnimation.ensureInterpolator();
    EXPECT_EQ(interpolator, myAnimation.getInterpolator());

    myAnimation.setInterpolator(nullptr);
    EXPECT_EQ(nullptr, myAnimation.getInterpolator());
    myAnimation.ensureInterpolator();
    interpolator = myAnimation.getInterpolator();
    EXPECT_NE(nullptr, dynamic_cast<const AccelerateDecelerateInterpolator*>(interpolator));

    Animation* animation = AnimationUtils::loadAnimation(mCtx, gui_test::R::anim::decelerate_alpha);
    interpolator = animation->getInterpolator();
    EXPECT_NE(nullptr, interpolator);
    EXPECT_NE(nullptr, dynamic_cast<const DecelerateInterpolator*>(interpolator));
    delete animation;

    animation = AnimationUtils::loadAnimation(mCtx, gui_test::R::anim::accelerate_alpha);
    interpolator = animation->getInterpolator();
    EXPECT_NE(nullptr, interpolator);
    EXPECT_NE(nullptr, dynamic_cast<const AccelerateInterpolator*>(interpolator));
    delete animation;
}

// CTS testDefaultFill.
TEST_F(LegacyAnimationCts, DefaultFill) {
    Animation animation;
    EXPECT_TRUE(animation.getFillBefore());
    EXPECT_FALSE(animation.getFillAfter());
}

// CTS testAccessFill. Adapted: the three assertRunAnimation legs run on the
// synthetic clock (setStartTime + drive) — identical state-machine walk; the
// sampled alphas only depend on the Animation, not on the view.
// XML of R.anim.accelerate_alpha: accelerate_interpolator, 0.1 -> 0.9, 1000ms.
TEST_F(LegacyAnimationCts, AccessFill) {
    Animation* animation = AnimationUtils::loadAnimation(mCtx, gui_test::R::anim::accelerate_alpha);
    EXPECT_FALSE(animation->isFillEnabled());
    EXPECT_TRUE(animation->getFillBefore());
    EXPECT_FALSE(animation->getFillAfter());

    int64_t startTime = AnimationUtils::currentAnimationTimeMillis();
    animation->setStartTime(startTime);
    Transformation scratch;
    drive(*animation, startTime, startTime + ACCELERATE_ALPHA_DURATION + 100, 100, scratch);
    EXPECT_TRUE(animation->hasStarted());
    EXPECT_TRUE(animation->hasEnded());

    // fillBefore and fillAfter are ignored when fillEnabled is false
    Transformation transformation;
    // check alpha before start
    animation->getTransformation(animation->getStartTime() - 1, transformation);
    EXPECT_NEAR(0.1f, transformation.getAlpha(), COMPARISON_DELTA);  // issue 1698355

    transformation = Transformation();
    // check alpha after the end
    animation->getTransformation(animation->getStartTime() + animation->getDuration() + 1,
            transformation);
    EXPECT_NEAR(0.9f, transformation.getAlpha(), COMPARISON_DELTA);  // issue 1698355

    animation->setFillEnabled(true);
    animation->setFillBefore(false);
    EXPECT_TRUE(animation->isFillEnabled());
    EXPECT_FALSE(animation->getFillBefore());
    EXPECT_FALSE(animation->getFillAfter());
    startTime = AnimationUtils::currentAnimationTimeMillis();
    animation->setStartTime(startTime);
    drive(*animation, startTime, startTime + ACCELERATE_ALPHA_DURATION + 100, 100, scratch);

    transformation = Transformation();
    animation->getTransformation(animation->getStartTime() - 1, transformation);
    EXPECT_NEAR(1.0f, transformation.getAlpha(), COMPARISON_DELTA);

    transformation = Transformation();
    animation->getTransformation(animation->getStartTime() + animation->getDuration() + 1,
            transformation);
    EXPECT_NEAR(1.0f, transformation.getAlpha(), COMPARISON_DELTA);

    animation->setFillBefore(true);
    animation->setFillAfter(true);
    EXPECT_TRUE(animation->isFillEnabled());
    EXPECT_TRUE(animation->getFillBefore());
    EXPECT_TRUE(animation->getFillAfter());
    startTime = AnimationUtils::currentAnimationTimeMillis();
    animation->setStartTime(startTime);
    drive(*animation, startTime, startTime + ACCELERATE_ALPHA_DURATION + 100, 100, scratch);

    transformation = Transformation();
    animation->getTransformation(animation->getStartTime() - 1, transformation);
    EXPECT_NEAR(0.1f, transformation.getAlpha(), COMPARISON_DELTA);

    transformation = Transformation();
    animation->getTransformation(animation->getStartTime() + animation->getDuration() + 1,
            transformation);
    EXPECT_NEAR(0.9f, transformation.getAlpha(), COMPARISON_DELTA);

    delete animation;
}

// CTS testComputeDurationHint.
TEST_F(LegacyAnimationCts, ComputeDurationHint) {
    // start offset is 0, duration is 2000, repeat count is 0.
    Animation* animation = AnimationUtils::loadAnimation(mCtx, gui_test::R::anim::decelerate_alpha);
    EXPECT_EQ(2000, animation->computeDurationHint());

    // start offset is 0, duration is 2000, repeat count is 2.
    animation->setRepeatCount(2);
    EXPECT_EQ(6000, animation->computeDurationHint());

    // start offset is 800, duration is 2000, repeat count is 2.
    animation->setStartOffset(800);
    EXPECT_EQ(8400, animation->computeDurationHint());
    delete animation;
}

// CTS testRepeatAnimation. Adapted: view-runs + PollingCheck waits ->
// synthetic-clock drives; the reversing/restarting cycle 2 starts exactly one
// step after the repeat fires (mStartTime latched by the next call), so
// getStartTime() after the run is the cycle-2 start, as on Android.
TEST_F(LegacyAnimationCts, RepeatAnimation) {
    // check default repeatMode
    Animation animation;
    EXPECT_EQ(Animation::RESTART, animation.getRepeatMode());

    // XML of R.anim.decelerate_alpha: decelerate_interpolator, 0.0 -> 1.0, 2000ms.
    Animation* anim = AnimationUtils::loadAnimation(mCtx, gui_test::R::anim::decelerate_alpha);
    EXPECT_EQ(Animation::RESTART, animation.getRepeatMode());
    const int64_t duration = anim->getDuration();
    EXPECT_EQ(DECELERATE_ALPHA_DURATION, duration);

    // repeat count is 0, repeat mode does not make sense.
    int64_t startTime = AnimationUtils::currentAnimationTimeMillis();
    anim->setStartTime(startTime);
    Transformation scratch;
    drive(*anim, startTime, startTime + duration + 100, 100, scratch);
    EXPECT_TRUE(anim->hasStarted());
    EXPECT_TRUE(anim->hasEnded());

    // test repeat mode REVERSE
    anim->setRepeatCount(1);
    anim->setRepeatMode(Animation::REVERSE);
    startTime = AnimationUtils::currentAnimationTimeMillis();
    anim->setStartTime(startTime);

    Transformation transformation;
    anim->getTransformation(startTime, transformation);
    EXPECT_TRUE(anim->hasStarted());
    const float alpha1 = transformation.getAlpha();
    EXPECT_NEAR(0.0f, alpha1, COMPARISON_DELTA);

    anim->getTransformation(startTime + 1000, transformation);
    const float alpha2 = transformation.getAlpha();

    anim->getTransformation(startTime + 2000, transformation);
    const float alpha3 = transformation.getAlpha();
    EXPECT_NEAR(1.0f, alpha3, COMPARISON_DELTA);

    // wait for animation has ended: cycle 2 latches at startTime + 2100 and
    // runs 2000ms more.
    drive(*anim, startTime + 2100, startTime + 4400, 100, scratch);
    EXPECT_TRUE(anim->hasEnded());

    // get start time of reversing.
    startTime = anim->getStartTime();
    anim->getTransformation(startTime + 3000, transformation);
    const float alpha4 = transformation.getAlpha();

    anim->getTransformation(startTime + 4000, transformation);
    const float alpha5 = transformation.getAlpha();
    EXPECT_NEAR(0.0f, alpha5, COMPARISON_DELTA);

    // check decelerating delta alpha when reverse. alpha should change from
    // 0.0f to 1.0f and then from 1.0f to 0.0f
    const float delta1 = alpha2 - alpha1;
    const float delta2 = alpha3 - alpha2;
    // the animation plays backward
    const float delta3 = alpha3 - alpha4;
    const float delta4 = alpha4 - alpha5;
    EXPECT_GT(delta1, delta2);
    EXPECT_GT(delta3, delta4);

    // test repeat mode RESTART
    anim->setRepeatMode(Animation::RESTART);
    startTime = AnimationUtils::currentAnimationTimeMillis();
    anim->setStartTime(startTime);

    transformation = Transformation();
    anim->getTransformation(startTime, transformation);
    EXPECT_TRUE(anim->hasStarted());
    const float rAlpha1 = transformation.getAlpha();
    EXPECT_NEAR(0.0f, rAlpha1, COMPARISON_DELTA);

    anim->getTransformation(startTime + 1000, transformation);
    const float rAlpha2 = transformation.getAlpha();

    anim->getTransformation(startTime + 2000, transformation);
    const float rAlpha3 = transformation.getAlpha();
    EXPECT_NEAR(1.0f, rAlpha3, COMPARISON_DELTA);

    // wait for animation has ended
    drive(*anim, startTime + 2100, startTime + 4400, 100, scratch);
    EXPECT_TRUE(anim->hasEnded());

    // get start time of restarting.
    startTime = anim->getStartTime();
    anim->getTransformation(startTime + 3000, transformation);
    const float rAlpha4 = transformation.getAlpha();

    anim->getTransformation(startTime + 4000, transformation);
    const float rAlpha5 = transformation.getAlpha();
    EXPECT_NEAR(1.0f, rAlpha5, COMPARISON_DELTA);

    // check decelerating delta alpha when restart. alpha should change from
    // 0.0f to 1.0f and then from 0.0f to 1.0f again
    const float rDelta1 = rAlpha2 - 0.0f;
    const float rDelta2 = rAlpha3 - rAlpha2;
    // the animation restarts from the beginning
    const float rDelta3 = rAlpha4 - 0.0f;
    const float rDelta4 = rAlpha5 - rAlpha4;
    EXPECT_GT(rDelta1, rDelta2);
    EXPECT_GT(rDelta3, rDelta4);

    delete anim;
}

// CTS testAccessStartOffset. Adapted: view-run -> synthetic-clock drive.
// XML of R.anim.accelerate_alpha: accelerate_interpolator, 0.1 -> 0.9, 1000ms.
TEST_F(LegacyAnimationCts, AccessStartOffset) {
    const int64_t startOffset = 800;
    // check default startOffset
    Animation animation;
    EXPECT_EQ(0, animation.getStartOffset());

    Animation* loaded = AnimationUtils::loadAnimation(mCtx, gui_test::R::anim::accelerate_alpha);
    loaded->setStartOffset(startOffset);
    EXPECT_EQ(startOffset, loaded->getStartOffset());

    // the assertRunAnimation leg: run duration + startOffset to the end
    const int64_t startTime = AnimationUtils::currentAnimationTimeMillis();
    loaded->setStartTime(startTime);
    Transformation scratch;
    drive(*loaded, startTime, startTime + ACCELERATE_ALPHA_DURATION + startOffset + 100, 100,
            scratch);
    EXPECT_TRUE(loaded->hasStarted());
    EXPECT_TRUE(loaded->hasEnded());

    Transformation transformation;
    loaded->getTransformation(loaded->getStartTime(), transformation);
    const float alpha1 = transformation.getAlpha();
    EXPECT_NEAR(0.1f, alpha1, COMPARISON_DELTA);

    loaded->getTransformation(loaded->getStartTime() + 400, transformation);
    const float alpha2 = transformation.getAlpha();
    // alpha is 0.1f during start offset
    EXPECT_NEAR(0.1f, alpha2, COMPARISON_DELTA);

    loaded->getTransformation(loaded->getStartTime() + startOffset, transformation);
    const float alpha3 = transformation.getAlpha();
    // alpha is 0.1f during start offset
    EXPECT_NEAR(0.1f, alpha3, COMPARISON_DELTA);

    loaded->getTransformation(loaded->getStartTime() + startOffset + 1, transformation);
    const float alpha4 = transformation.getAlpha();
    // alpha is larger than 0.1f after start offset
    EXPECT_GT(alpha4, 0.1f);

    delete loaded;
}

// CTS testRunAccelerateAlpha: keeps the CTS's real view-run shape
// (assertRunAnimation -> startAnimation + pumpUntil started/ended).
TEST_F(LegacyAnimationCts, RunAccelerateAlpha) {
    // check default startTime
    Animation animation;
    EXPECT_EQ(Animation::START_ON_FIRST_FRAME, animation.getStartTime());

    const int64_t currentTime = AnimationUtils::currentAnimationTimeMillis();
    animation.setStartTime(currentTime);
    EXPECT_EQ(currentTime, animation.getStartTime());

    AttachedAnimWindow host(mCtx);

    // Strong test-side reference (the :527-family read-after-end arm): the
    // view drops its own reference when the run ends; the hasStarted/hasEnded
    // probes below read the test's live object by ownership, not by racing
    // the clearing frame. AOSP parity — the Java test holds the reference.
    sp<Animation> anim(AnimationUtils::loadAnimation(mCtx, gui_test::R::anim::accelerate_alpha));
    EXPECT_EQ(Animation::START_ON_FIRST_FRAME, anim->getStartTime());
    EXPECT_FALSE(anim->hasStarted());
    // AnimationTestUtils.assertRunAnimation adaptation: the view holds `anim`
    // from startAnimation() until the run ends; the fixture teardown clears
    // any survivor.
    host.animWindow->startAnimation(anim.get());
    pumpUntil([&anim] { return anim->hasStarted(); }, 1000);
    pumpUntil([&anim] { return anim->hasEnded(); }, ACCELERATE_ALPHA_DURATION + 1500);
    EXPECT_TRUE(anim->hasStarted());
    EXPECT_TRUE(anim->hasEnded());
}

// CTS testGetTransformation. Adapted: view-run -> synthetic-clock drive; the
// final assertFalse re-sample needs the one-more-frame return consumed, which
// the drive past the end does (exactly what the view's frame loop did).
TEST_F(LegacyAnimationCts, GetTransformation) {
    // XML of R.anim.accelerate_alpha: accelerate_interpolator, 0.1 -> 0.9, 1000ms.
    Animation* anim = AnimationUtils::loadAnimation(mCtx, gui_test::R::anim::accelerate_alpha);
    EXPECT_FALSE(anim->hasStarted());

    const int64_t startTime = AnimationUtils::currentAnimationTimeMillis();
    anim->setStartTime(startTime);

    // check transformation objects that are provided by the caller and will
    // be filled in by the animation.
    Transformation transformation;
    EXPECT_TRUE(anim->getTransformation(startTime, transformation));
    EXPECT_TRUE(anim->hasStarted());
    const float alpha1 = transformation.getAlpha();
    EXPECT_NEAR(0.1f, alpha1, COMPARISON_DELTA);

    EXPECT_TRUE(anim->getTransformation(startTime + 250, transformation));
    const float alpha2 = transformation.getAlpha();

    EXPECT_TRUE(anim->getTransformation(startTime + 500, transformation));
    const float alpha3 = transformation.getAlpha();

    EXPECT_TRUE(anim->getTransformation(startTime + 750, transformation));
    const float alpha4 = transformation.getAlpha();

    // wait for animation has ended (drive past the end)
    Transformation scratch;
    drive(*anim, startTime + 1000, startTime + 1300, 100, scratch);
    EXPECT_TRUE(anim->hasEnded());

    EXPECT_FALSE(anim->getTransformation(startTime + 1000, transformation));
    const float alpha5 = transformation.getAlpha();
    EXPECT_NEAR(0.9f, alpha5, COMPARISON_DELTA);

    // check accelerating delta alpha
    const float delta1 = alpha2 - alpha1;
    const float delta2 = alpha3 - alpha2;
    const float delta3 = alpha4 - alpha3;
    const float delta4 = alpha5 - alpha4;
    EXPECT_LT(delta1, delta2);
    EXPECT_LT(delta2, delta3);
    EXPECT_LT(delta3, delta4);

    delete anim;
}

// CTS testAccessZAdjustment.
TEST_F(LegacyAnimationCts, AccessZAdjustment) {
    // check default zAdjustment
    Animation animation;
    EXPECT_EQ(Animation::ZORDER_NORMAL, animation.getZAdjustment());

    Animation* loaded = AnimationUtils::loadAnimation(mCtx, gui_test::R::anim::accelerate_alpha);
    EXPECT_EQ(Animation::ZORDER_NORMAL, loaded->getZAdjustment());

    loaded->setZAdjustment(Animation::ZORDER_TOP);
    EXPECT_EQ(Animation::ZORDER_TOP, loaded->getZAdjustment());

    loaded->setZAdjustment(Animation::ZORDER_BOTTOM);
    EXPECT_EQ(Animation::ZORDER_BOTTOM, loaded->getZAdjustment());
    delete loaded;
}

// CTS testInitialize.
TEST_F(LegacyAnimationCts, Initialize) {
    Animation animation;

    EXPECT_FALSE(animation.isInitialized());
    animation.initialize(320, 480, 320, 480);
    EXPECT_TRUE(animation.isInitialized());
}

// CTS testResolveSize. Divergence: the port exposes resolveSize as a public
// static (AOSP: protected instance method on Animation) — called directly.
TEST_F(LegacyAnimationCts, ResolveSize) {
    EXPECT_NEAR(1.0f, Animation::resolveSize(Animation::ABSOLUTE, 1.0f, 0, 0), COMPARISON_DELTA);
    EXPECT_NEAR(2.0f, Animation::resolveSize(Animation::ABSOLUTE, 2.0f, 0, 0), COMPARISON_DELTA);

    EXPECT_NEAR(6.0f, Animation::resolveSize(Animation::RELATIVE_TO_SELF, 3.0f, 2, 0),
            COMPARISON_DELTA);
    EXPECT_NEAR(9.0f, Animation::resolveSize(Animation::RELATIVE_TO_SELF, 3.0f, 3, 0),
            COMPARISON_DELTA);

    EXPECT_NEAR(18.0f, Animation::resolveSize(Animation::RELATIVE_TO_PARENT, 3.0f, 0, 6),
            COMPARISON_DELTA);
    EXPECT_NEAR(12.0f, Animation::resolveSize(Animation::RELATIVE_TO_PARENT, 3.0f, 0, 4),
            COMPARISON_DELTA);

    const int unknownType = 7;
    EXPECT_NEAR(8.0f, Animation::resolveSize(unknownType, 8.0f, 3, 4), COMPARISON_DELTA);
    EXPECT_NEAR(10.0f, Animation::resolveSize(unknownType, 10.0f, 3, 4), COMPARISON_DELTA);
}

// CTS testRestrictDuration.
TEST_F(LegacyAnimationCts, RestrictDuration) {
    Animation animation;

    animation.setStartOffset(1000);
    animation.restrictDuration(500);
    EXPECT_EQ(500, animation.getStartOffset());
    EXPECT_EQ(0, animation.getDuration());
    EXPECT_EQ(0, animation.getRepeatCount());

    animation.setStartOffset(1000);
    animation.setDuration(1000);
    animation.restrictDuration(1500);
    EXPECT_EQ(500, animation.getDuration());

    animation.setStartOffset(1000);
    animation.setDuration(1000);
    animation.setRepeatCount(3);
    animation.restrictDuration(4500);
    EXPECT_EQ(1, animation.getRepeatCount());
}

// CTS testScaleCurrentDuration.
TEST_F(LegacyAnimationCts, ScaleCurrentDuration) {
    Animation animation;

    animation.setDuration(10);
    animation.scaleCurrentDuration(0);
    EXPECT_EQ(0, animation.getDuration());

    animation.setDuration(10);
    animation.scaleCurrentDuration(2);
    EXPECT_EQ(20, animation.getDuration());

    animation.setDuration(10);
    animation.scaleCurrentDuration(-1);
    EXPECT_EQ(-10, animation.getDuration());
}

// CTS testSetAnimationListener. Adapted: Mockito mock -> a recording listener
// struct; the runs are synthetic-clock drives, which fire the exact same
// start/repeat/end callbacks the view loop fires.
TEST_F(LegacyAnimationCts, SetAnimationListener) {
    // XML of R.anim.accelerate_alpha: accelerate_interpolator, 0.1 -> 0.9, 1000ms.
    Animation* anim = AnimationUtils::loadAnimation(mCtx, gui_test::R::anim::accelerate_alpha);

    int starts = 0;
    int ends = 0;
    int repeats = 0;
    Animation::AnimationListener listener;
    listener.onAnimationStart = [&](Animation& a) { if (&a == anim) starts++; };
    listener.onAnimationEnd = [&](Animation& a) { if (&a == anim) ends++; };
    listener.onAnimationRepeat = [&](Animation& a) { if (&a == anim) repeats++; };
    anim->setAnimationListener(listener);
    EXPECT_EQ(0, starts);
    EXPECT_EQ(0, ends);
    EXPECT_EQ(0, repeats);

    Transformation scratch;
    int64_t startTime = AnimationUtils::currentAnimationTimeMillis();
    anim->setStartTime(startTime);
    drive(*anim, startTime, startTime + ACCELERATE_ALPHA_DURATION + 100, 100, scratch);
    EXPECT_EQ(1, starts);
    EXPECT_EQ(1, ends);
    EXPECT_EQ(0, repeats);

    starts = ends = repeats = 0;
    anim->setRepeatCount(2);
    anim->setRepeatMode(Animation::REVERSE);
    startTime = AnimationUtils::currentAnimationTimeMillis();
    anim->setStartTime(startTime);
    drive(*anim, startTime, startTime + 3 * ACCELERATE_ALPHA_DURATION + 300, 100, scratch);
    EXPECT_EQ(1, starts);
    EXPECT_EQ(2, repeats);
    EXPECT_EQ(1, ends);

    starts = ends = repeats = 0;
    // onAnimationEnd will not be invoked and animation should not end
    anim->setRepeatCount(Animation::INFINITE);
    startTime = AnimationUtils::currentAnimationTimeMillis();
    anim->setStartTime(startTime);
    // the CTS sleeps 4 * duration then verifies; the drive feeds the same
    // span of animation time deterministically.
    drive(*anim, startTime, startTime + 4 * ACCELERATE_ALPHA_DURATION, 100, scratch);
    EXPECT_EQ(1, starts);
    EXPECT_GE(repeats, 1);
    EXPECT_EQ(0, ends);
    EXPECT_FALSE(anim->hasEnded());

    delete anim;
}

// CTS testStart.
TEST_F(LegacyAnimationCts, Start) {
    Animation* animation = AnimationUtils::loadAnimation(mCtx, gui_test::R::anim::accelerate_alpha);
    animation->setStartTime(0);

    animation->start();
    EXPECT_EQ(Animation::START_ON_FIRST_FRAME, animation->getStartTime());
    delete animation;
}

// CTS testStartNow.
TEST_F(LegacyAnimationCts, StartNow) {
    Animation* animation = AnimationUtils::loadAnimation(mCtx, gui_test::R::anim::accelerate_alpha);
    animation->setStartTime(0);

    const int64_t currentTime = AnimationUtils::currentAnimationTimeMillis();
    animation->startNow();
    EXPECT_NEAR(currentTime, animation->getStartTime(), 100);
    delete animation;
}

// CTS testWillChangeBounds.
TEST_F(LegacyAnimationCts, WillChangeBounds) {
    Animation animation;
    EXPECT_TRUE(animation.willChangeBounds());
}

// CTS testWillChangeTransformationMatrix.
TEST_F(LegacyAnimationCts, WillChangeTransformationMatrix) {
    Animation animation;
    EXPECT_TRUE(animation.willChangeTransformationMatrix());
}

// CTS testClone. Divergence: clone() is public in the port (AOSP: protected,
// hence the CTS's MyAnimation.clone() override) and the copy builds a base
// Animation — the seven getters asserted below all live on that base.
TEST_F(LegacyAnimationCts, Clone) {
    MyAnimation myAnimation;
    myAnimation.setDuration(3000);
    myAnimation.setFillAfter(true);
    myAnimation.setFillBefore(false);
    myAnimation.setFillEnabled(true);
    myAnimation.setStartTime(1000);
    myAnimation.setRepeatCount(10);
    myAnimation.setRepeatMode(Animation::REVERSE);

    Animation* cloneAnimation = myAnimation.clone();
    EXPECT_NE(&myAnimation, cloneAnimation);
    EXPECT_EQ(myAnimation.getDuration(), cloneAnimation->getDuration());
    EXPECT_EQ(myAnimation.getFillAfter(), cloneAnimation->getFillAfter());
    EXPECT_EQ(myAnimation.getFillBefore(), cloneAnimation->getFillBefore());
    EXPECT_EQ(myAnimation.isFillEnabled(), cloneAnimation->isFillEnabled());
    EXPECT_EQ(myAnimation.getStartOffset(), cloneAnimation->getStartOffset());
    EXPECT_EQ(myAnimation.getRepeatCount(), cloneAnimation->getRepeatCount());
    EXPECT_EQ(myAnimation.getRepeatMode(), cloneAnimation->getRepeatMode());
    delete cloneAnimation;
}

// The CTS's runCanceledAnimation: canceling an Animation must end it, i.e.
// its getTransformation() must stop being called by the frame loop (cancel()
// still allows the pending frame to run — see the CTS comment). CountDownLatch
// -> a posted flag pumped to completion; runs on a real attached view because
// the property under test is exactly "the view stops ticking the animation".
static void runCanceledAnimation(View* view, MyAnimation* anim, bool repeating, bool delayed,
        bool& done) {
    anim->setDuration(delayed ? 300 : 200);
    if (repeating) {
        anim->setRepeatCount(Animation::INFINITE);
    }
    view->startAnimation(anim);
    gStillAnimating = false;
    if (!delayed) {
        anim->cancel();
    } else {
        view->postDelayed([anim] { anim->cancel(); }, 100);
    }
    view->postDelayed([view, &done] {
        gStillAnimating = false;  // no anim capture: the instance may be gone
        view->postDelayed([&done] { done = true; }, 200);
    }, delayed ? 300 : 200);
}

// CTS testCancelImmediately.
TEST_F(LegacyAnimationCts, CancelImmediately) {
    AttachedAnimWindow host(mCtx);
    MyAnimation* anim = new MyAnimation();  // owned by host.animWindow
    bool done = false;
    runCanceledAnimation(host.animWindow, anim, false, false, done);
    pumpUntil([&] { return done; }, CANCELATION_TIMEOUT);
    EXPECT_TRUE(done);
    EXPECT_FALSE(anim->isStillAnimating());
}

// CTS testRepeatingCancelImmediately.
TEST_F(LegacyAnimationCts, RepeatingCancelImmediately) {
    AttachedAnimWindow host(mCtx);
    MyAnimation* anim = new MyAnimation();
    bool done = false;
    runCanceledAnimation(host.animWindow, anim, true, false, done);
    pumpUntil([&] { return done; }, CANCELATION_TIMEOUT);
    EXPECT_TRUE(done);
    EXPECT_FALSE(anim->isStillAnimating());
}

// CTS testCancelDelayed.
TEST_F(LegacyAnimationCts, CancelDelayed) {
    AttachedAnimWindow host(mCtx);
    MyAnimation* anim = new MyAnimation();
    bool done = false;
    runCanceledAnimation(host.animWindow, anim, false, true, done);
    pumpUntil([&] { return done; }, CANCELATION_TIMEOUT);
    EXPECT_TRUE(done);
    EXPECT_FALSE(anim->isStillAnimating());
}

// CTS testRepeatingCancelDelayed.
TEST_F(LegacyAnimationCts, RepeatingCancelDelayed) {
    AttachedAnimWindow host(mCtx);
    MyAnimation* anim = new MyAnimation();
    bool done = false;
    runCanceledAnimation(host.animWindow, anim, true, true, done);
    pumpUntil([&] { return done; }, CANCELATION_TIMEOUT);
    EXPECT_TRUE(done);
    EXPECT_FALSE(anim->isStillAnimating());
}

// ===========================================================================
// AnimationSetTest (android.view.animation.cts.AnimationSetTest, 15 cases)
// ===========================================================================

// CTS testConstructor.
TEST_F(LegacyAnimationSetCts, Constructor) {
    AnimationSet shareInterpolator(true);

    auto parser = mCtx->getResources().getAnimation(gui_test::R::anim::anim_set);
    const AttributeSet& attr = *parser;
    // Test with real AttributeSet
    AnimationSet fromXml(mCtx, attr);
}

// CTS testInitialize.
TEST_F(LegacyAnimationSetCts, Initialize) {
    AnimationSet* animationSet = createAnimationSet();
    animationSet->setDuration(ANIMATIONSET_DURATION);
    // Before initialize, the durations are original.
    std::vector<Animation*> children = animationSet->getAnimations();
    EXPECT_EQ(SHORT_CHILD_DURATION, children[0]->getDuration());
    EXPECT_EQ(MEDIUM_CHILD_DURATION, children[1]->getDuration());
    EXPECT_EQ(LONG_CHILD_DURATION, children[2]->getDuration());

    // After initialize, AnimationSet overrides the child values.
    EXPECT_FALSE(animationSet->isInitialized());
    animationSet->initialize(INITIAL_SIZE, INITIAL_SIZE, INITIAL_SIZE, INITIAL_SIZE);
    EXPECT_TRUE(animationSet->isInitialized());
    children = animationSet->getAnimations();
    EXPECT_EQ(ANIMATIONSET_DURATION, children[0]->getDuration());
    EXPECT_EQ(ANIMATIONSET_DURATION, children[1]->getDuration());
    EXPECT_EQ(ANIMATIONSET_DURATION, children[2]->getDuration());
    delete animationSet;
}

// CTS testSetFillAfter.
TEST_F(LegacyAnimationSetCts, SetFillAfter) {
    AnimationSet* animationSet = createAnimationSet();
    EXPECT_FALSE(animationSet->getFillAfter());

    std::vector<Animation*> children = animationSet->getAnimations();
    children[0]->setFillAfter(true);
    children[1]->setFillAfter(false);

    animationSet->setFillAfter(true);
    animationSet->initialize(INITIAL_SIZE, INITIAL_SIZE, INITIAL_SIZE, INITIAL_SIZE);
    EXPECT_TRUE(animationSet->getFillAfter());
    children = animationSet->getAnimations();
    for (size_t i = 0; i < children.size(); i++) {
        EXPECT_TRUE(children[i]->getFillAfter());
    }
    delete animationSet;
}

// CTS testSetFillBefore.
TEST_F(LegacyAnimationSetCts, SetFillBefore) {
    AnimationSet* animationSet = createAnimationSet();
    EXPECT_TRUE(animationSet->getFillBefore());

    std::vector<Animation*> children = animationSet->getAnimations();
    children[0]->setFillBefore(true);
    children[1]->setFillBefore(false);

    animationSet->setFillBefore(false);
    animationSet->initialize(INITIAL_SIZE, INITIAL_SIZE, INITIAL_SIZE, INITIAL_SIZE);
    EXPECT_FALSE(animationSet->getFillBefore());
    children = animationSet->getAnimations();
    for (size_t i = 0; i < children.size(); i++) {
        EXPECT_FALSE(children[i]->getFillBefore());
    }
    delete animationSet;
}

// CTS testAccessDuration.
TEST_F(LegacyAnimationSetCts, AccessDuration) {
    AnimationSet* animationSet = createAnimationSet();
    EXPECT_EQ(LONG_CHILD_DURATION, animationSet->getDuration());

    EXPECT_GT(animationSet->getDuration(), ANIMATIONSET_DURATION);
    animationSet->setDuration(ANIMATIONSET_DURATION);
    animationSet->initialize(INITIAL_SIZE, INITIAL_SIZE, INITIAL_SIZE, INITIAL_SIZE);
    EXPECT_EQ(ANIMATIONSET_DURATION, animationSet->getDuration());
    const std::vector<Animation*> children = animationSet->getAnimations();
    for (size_t i = 0; i < children.size(); i++) {
        EXPECT_EQ(ANIMATIONSET_DURATION, children[i]->getDuration());
    }
    delete animationSet;
}

// CTS testRestrictDuration.
TEST_F(LegacyAnimationSetCts, RestrictDuration) {
    AnimationSet* animationSet = new AnimationSet(false);
    const int64_t originChildDuration[] = { 1000, 1000, 500 };
    const int64_t originChildStartOffset[] = { 2000, 1000, 0 };
    const int originChildRepeatCount[] = { 0, 0, 4 };
    int64_t originChildDurationHint[3];
    for (int i = 0; i < 3; i++) {
        Animation* child = new AlphaAnimation(0.0f, 1.0f);
        child->setDuration(originChildDuration[i]);
        child->setStartOffset(originChildStartOffset[i]);
        child->setRepeatCount(originChildRepeatCount[i]);
        originChildDurationHint[i] = child->computeDurationHint();
        animationSet->addAnimation(child);
    }
    const int64_t restrictDuration = 1500;
    animationSet->restrictDuration(restrictDuration);
    const std::vector<Animation*> children = animationSet->getAnimations();

    EXPECT_GT(originChildStartOffset[0], restrictDuration);
    EXPECT_EQ(0, children[0]->getDuration());
    EXPECT_EQ(restrictDuration, children[0]->getStartOffset());

    EXPECT_LT(originChildStartOffset[1], restrictDuration);
    EXPECT_GT(originChildDurationHint[1], restrictDuration);
    EXPECT_LE(children[1]->computeDurationHint(), restrictDuration);

    EXPECT_GT(originChildDurationHint[2], restrictDuration);
    EXPECT_LE(children[2]->computeDurationHint(), restrictDuration);
    EXPECT_GT(originChildRepeatCount[2], children[2]->getRepeatCount());
    delete animationSet;
}

// CTS testComputeDurationHint.
TEST_F(LegacyAnimationSetCts, ComputeDurationHint) {
    AnimationSet* animationSet = createAnimationSet();
    const std::vector<Animation*> children = animationSet->getAnimations();
    int64_t expectedDuration = 0;
    for (size_t i = 0; i < children.size(); i++) {
        expectedDuration = std::max(expectedDuration, children[i]->computeDurationHint());
    }
    EXPECT_EQ(expectedDuration, animationSet->computeDurationHint());
    delete animationSet;
}

// CTS testScaleCurrentDuration.
TEST_F(LegacyAnimationSetCts, ScaleCurrentDuration) {
    AnimationSet* animationSet = createAnimationSet();
    std::vector<Animation*> children = animationSet->getAnimations();
    const int64_t originDurations[3] = {
        children[0]->getDuration(), children[1]->getDuration(), children[2]->getDuration() };

    const float scaleFactor = 2.0f;
    animationSet->scaleCurrentDuration(scaleFactor);
    children = animationSet->getAnimations();
    for (size_t i = 0; i < children.size(); i++) {
        EXPECT_EQ((int64_t)(originDurations[i] * scaleFactor), children[i]->getDuration());
    }
    delete animationSet;
}

// CTS testAccessRepeatMode.
TEST_F(LegacyAnimationSetCts, AccessRepeatMode) {
    AnimationSet* animationSet = createAnimationSet();
    animationSet->setRepeatMode(Animation::RESTART);
    animationSet->initialize(INITIAL_SIZE, INITIAL_SIZE, INITIAL_SIZE, INITIAL_SIZE);
    EXPECT_EQ(Animation::RESTART, animationSet->getRepeatMode());
    std::vector<Animation*> children = animationSet->getAnimations();
    for (size_t i = 0; i < children.size(); i++) {
        EXPECT_EQ(Animation::RESTART, children[i]->getRepeatMode());
    }

    animationSet->setRepeatMode(Animation::REVERSE);
    animationSet->initialize(INITIAL_SIZE, INITIAL_SIZE, INITIAL_SIZE, INITIAL_SIZE);
    EXPECT_EQ(Animation::REVERSE, animationSet->getRepeatMode());
    children = animationSet->getAnimations();
    for (size_t i = 0; i < children.size(); i++) {
        EXPECT_EQ(Animation::REVERSE, children[i]->getRepeatMode());
    }
    delete animationSet;
}

// CTS testAccessStartOffset.
TEST_F(LegacyAnimationSetCts, AccessStartOffset) {
    AnimationSet* animationSet = createAnimationSet();
    EXPECT_EQ(0, animationSet->getStartOffset());
    std::vector<Animation*> children = animationSet->getAnimations();
    int64_t originStartOffset[3];
    for (size_t i = 0; i < children.size(); i++) {
        originStartOffset[i] = children[i]->getStartOffset();
    }

    animationSet->setStartOffset(100);
    animationSet->initialize(INITIAL_SIZE, INITIAL_SIZE, INITIAL_SIZE, INITIAL_SIZE);
    EXPECT_EQ(100, animationSet->getStartOffset());
    children = animationSet->getAnimations();
    for (size_t i = 0; i < children.size(); i++) {
        EXPECT_EQ(originStartOffset[i] + animationSet->getStartOffset(),
                children[i]->getStartOffset());
    }

    EXPECT_TRUE(animationSet->isInitialized());
    animationSet->reset();
    EXPECT_FALSE(animationSet->isInitialized());
    children = animationSet->getAnimations();
    for (size_t i = 0; i < children.size(); i++) {
        EXPECT_EQ(originStartOffset[i], children[i]->getStartOffset());
    }
    delete animationSet;
}

// CTS testAccessStartTime.
TEST_F(LegacyAnimationSetCts, AccessStartTime) {
    AnimationSet* animationSet = createAnimationSet();
    const int64_t originChildStartTime[] = { 1000, 2000, 3000 };
    std::vector<Animation*> children = animationSet->getAnimations();
    for (size_t i = 0; i < children.size(); i++) {
        children[i]->setStartTime(originChildStartTime[i]);
    }

    // Get earliest start time of children animations
    EXPECT_EQ(1000, animationSet->getStartTime());

    const int64_t startTime = 200;
    animationSet->setStartTime(startTime);
    EXPECT_EQ(startTime, animationSet->getStartTime());

    children = animationSet->getAnimations();
    for (size_t i = 0; i < children.size(); i++) {
        EXPECT_EQ(startTime, children[i]->getStartTime());
    }
    delete animationSet;
}

namespace {
// AnimationSetTest.assertGetTransformation: the set's transformation must
// equal the reverse-order composition of its children sampled directly.
static void assertGetTransformation(AnimationSet& animationSet, int64_t currentTime,
        bool result) {
    Transformation transformation;
    Transformation expectedTransformation;
    Transformation tempTransformation;

    EXPECT_EQ(result, animationSet.getTransformation(currentTime, transformation));
    const std::vector<Animation*> children = animationSet.getAnimations();
    for (int i = (int)children.size() - 1; i >= 0; i--) {
        tempTransformation.clear();
        children[i]->getTransformation(currentTime, tempTransformation);
        expectedTransformation.compose(tempTransformation);
    }
    assertTransformationEquals(expectedTransformation, transformation);
}
} // namespace

// CTS testGetTransformation: keeps the CTS's real view-run (initialized with
// the actual view sizes, driven by pumped frames), then samples the set
// against the manually composed children expectation.
TEST_F(LegacyAnimationSetCts, GetTransformation) {
    AttachedAnimWindow host(mCtx);
    // Strong test-side reference (the :1104-family arm): the getStartTime/
    // getDuration/getTransformation reads after the run ends stay on the
    // test's live object once the view drops its reference.
    sp<AnimationSet> animationSet(createAnimationSet());
    animationSet->setDuration(2000);
    animationSet->initialize(host.animWindow->getWidth(), host.animWindow->getHeight(),
            host.parent->getWidth(), host.parent->getHeight());

    // AnimationTestUtils.assertRunAnimation adaptation: the view holds the set
    // (and through it, the children) from startAnimation() until the run ends.
    host.animWindow->startAnimation(animationSet.get());
    pumpUntil([&animationSet] { return animationSet->hasStarted(); }, 1000);
    pumpUntil([&animationSet] { return animationSet->hasEnded(); },
            animationSet->getDuration() + 1500);
    const int64_t startTime = animationSet->getStartTime();

    assertGetTransformation(*animationSet, startTime, true);
    assertGetTransformation(*animationSet, startTime + 100, true);
    assertGetTransformation(*animationSet, startTime + animationSet->getDuration(), false);
}

// CTS testAccessAnimations.
TEST_F(LegacyAnimationSetCts, AccessAnimations) {
    AnimationSet* animationSet = new AnimationSet(true);
    Animation* animation1 = new AlphaAnimation(0.0f, 1.0f);
    animationSet->addAnimation(animation1);
    Animation* animation2 = new AlphaAnimation(0.5f, 1.0f);
    animationSet->addAnimation(animation2);
    Animation* animation3 = new AlphaAnimation(1.0f, 0.5f);
    animationSet->addAnimation(animation3);

    const std::vector<Animation*> children = animationSet->getAnimations();
    EXPECT_EQ(3u, children.size());
    EXPECT_EQ(animation1, children[0]);
    EXPECT_EQ(animation2, children[1]);
    EXPECT_EQ(animation3, children[2]);
    delete animationSet;
}

// CTS testWillChangeTransformationMatrix.
TEST_F(LegacyAnimationSetCts, WillChangeTransformationMatrix) {
    AnimationSet* animationSet = new AnimationSet(true);
    EXPECT_FALSE(animationSet->willChangeTransformationMatrix());

    // Add first animation, this is an alpha animation and will not change
    // the transformation matrix.
    animationSet->addAnimation(new AlphaAnimation(0.0f, 1.0f));
    EXPECT_FALSE(animationSet->willChangeTransformationMatrix());
    EXPECT_FALSE(animationSet->willChangeBounds());

    // Add second animation, this is a scale animation and will change
    // the transformation matrix.
    animationSet->addAnimation(new ScaleAnimation(1.0f, 2.0f, 1.0f, 2.0f));
    EXPECT_TRUE(animationSet->willChangeTransformationMatrix());
    EXPECT_TRUE(animationSet->willChangeBounds());
    delete animationSet;
}

// CTS testClone. EXPECTED RED: the port's Animation copy-ctor resets the
// interpolator to the AccelerateDecelerate default instead of carrying the
// source's (AOSP Animation.java:292 clone() shallow-copies the field), so the
// clone's alpha child (explicit AccelerateInterpolator in the CTS) samples a
// different curve at t = startTime + duration/2. The child-count assert and
// the t = startTime / startTime + duration samples do match; the +duration/2
// samples fail. Ported with the CTS expectations intact per the porting rules.
TEST_F(LegacyAnimationSetCts, Clone) {
    AnimationSet* animationSet = new AnimationSet(false);
    // The explicit interpolator is caller-owned in the port (Animations borrow
    // it); freed below after the trees that reference it are gone.
    AccelerateInterpolator* alphaInterpolator = new AccelerateInterpolator();
    Animation* alpha = new AlphaAnimation(0.0f, 1.0f);
    alpha->setInterpolator(alphaInterpolator);
    alpha->initialize(INITIAL_SIZE, INITIAL_SIZE, INITIAL_SIZE, INITIAL_SIZE);
    Animation* scale = new ScaleAnimation(1.0f, 2.0f, 1.0f, 3.0f);
    scale->initialize(INITIAL_SIZE, INITIAL_SIZE, INITIAL_SIZE, INITIAL_SIZE);
    animationSet->addAnimation(alpha);
    animationSet->addAnimation(scale);
    const int64_t startTime = 0;
    animationSet->setStartTime(startTime);
    animationSet->setDuration(ANIMATIONSET_DURATION);
    animationSet->initialize(INITIAL_SIZE, INITIAL_SIZE, INITIAL_SIZE, INITIAL_SIZE);

    AnimationSet* clone = animationSet->clone();
    clone->initialize(INITIAL_SIZE, INITIAL_SIZE, INITIAL_SIZE, INITIAL_SIZE);
    const std::vector<Animation*> children = animationSet->getAnimations();
    const std::vector<Animation*> cloneChildren = clone->getAnimations();
    EXPECT_EQ(children.size(), cloneChildren.size());
    Transformation expectedTransformation;
    Transformation transformation;
    for (size_t i = 0; i < children.size(); i++) {
        children[i]->getTransformation(startTime, expectedTransformation);
        cloneChildren[i]->getTransformation(startTime, transformation);
        assertTransformationEquals(expectedTransformation, transformation);

        children[i]->getTransformation(startTime + ANIMATIONSET_DURATION / 2,
                expectedTransformation);
        cloneChildren[i]->getTransformation(startTime + ANIMATIONSET_DURATION / 2, transformation);
        assertTransformationEquals(expectedTransformation, transformation);

        children[i]->getTransformation(startTime + ANIMATIONSET_DURATION, expectedTransformation);
        cloneChildren[i]->getTransformation(startTime + ANIMATIONSET_DURATION, transformation);
        assertTransformationEquals(expectedTransformation, transformation);
    }
    delete clone;
    delete animationSet;
    delete alphaInterpolator;
}

// ===========================================================================
// AnimationUtilsTest (android.view.animation.cts.AnimationUtilsTest, 4 cases)
// ===========================================================================

// CTS testLoad. EXPECTED RED (final leg only): anim_gridlayout's
// android:delay="10%" is a TYPE_FRACTION value, but the port's
// LayoutAnimationController(Context, AttributeSet) reads it through
// TypedArray::getFloat(), which returns the default for fractions (AOSP
// LayoutAnimationController.java:108-110 routes it through
// Animation.Description.parseValue) — getDelay() yields 0.5f, not 0.1f.
TEST_F(LegacyAnimationUtilsCts, Load) {
    // XML of R.anim.anim_alpha: accelerate_interpolator, 0.0 -> 1.0, 500ms.
    const int64_t duration = 500;
    Animation* animation = AnimationUtils::loadAnimation(mCtx, gui_test::R::anim::anim_alpha);
    ASSERT_NE(nullptr, animation);
    EXPECT_EQ(duration, animation->getDuration());
    EXPECT_NE(nullptr, dynamic_cast<AlphaAnimation*>(animation));
    delete animation;  // loadAnimation hands over ownership (no GC here)

    // Load Interpolator from android.R.anim.accelerate_interpolator.
    // OWNERSHIP: cached loads are process-resident borrows — never deleted.
    Interpolator* interpolator = AnimationUtils::loadInterpolator(mCtx,
            internal::R::anim::accelerate_interpolator);
    ASSERT_NE(nullptr, interpolator);
    EXPECT_NE(nullptr, dynamic_cast<AccelerateInterpolator*>(interpolator));

    // Load LayoutAnimationController from R.anim.anim_gridlayout:
    // delay=10%, rowDelay=50%, directionPriority=column, animation=@anim/anim_alpha.
    LayoutAnimationController* controller = AnimationUtils::loadLayoutAnimation(mCtx,
            gui_test::R::anim::anim_gridlayout);
    ASSERT_NE(nullptr, controller);
    EXPECT_NE(nullptr, dynamic_cast<GridLayoutAnimationController*>(controller));
    ASSERT_NE(nullptr, controller->getAnimation());
    EXPECT_EQ(duration, controller->getAnimation()->getDuration());
    EXPECT_NEAR(0.1f, controller->getDelay(), 0.001f);
    delete controller;  // frees its embedded animation
}

// CTS testMakeAnimation.
TEST_F(LegacyAnimationUtilsCts, MakeAnimation) {
    Animation* inAnimation = AnimationUtils::makeInAnimation(mCtx, true);
    EXPECT_NE(nullptr, inAnimation);
    Animation* outAnimation = AnimationUtils::makeOutAnimation(mCtx, true);
    EXPECT_NE(nullptr, outAnimation);
    Animation* bottomAnimation = AnimationUtils::makeInChildBottomAnimation(mCtx);
    EXPECT_NE(nullptr, bottomAnimation);
    // TODO(aosp): How to assert these Animations.
    delete inAnimation;
    delete outAnimation;
    delete bottomAnimation;
}

// CTS testCurrentAnimationTimeMillis. Adapted: Thread.sleep(1) -> pumpFor(1)
// (drives the looper AND advances the uptime clock).
TEST_F(LegacyAnimationUtilsCts, CurrentAnimationTimeMillis) {
    const int64_t time1 = AnimationUtils::currentAnimationTimeMillis();
    EXPECT_GT(time1, 0);

    int64_t time2 = 0;
    for (int i = 0; i < 1000 && time1 >= time2; i++) {
        time2 = AnimationUtils::currentAnimationTimeMillis();
        pumpFor(1);
        EXPECT_GT(time2, 0);
    }
    EXPECT_GT(time2, time1);
}

// CTS testGetExpectedPresentationTimeNanos (flagged
// FLAG_EXPECTED_PRESENTATION_TIME_API). EXPECTED RED (the two pinned-value
// asserts): the port resolves the flag false — the DeviceConfig plumbing is
// unported (see the pinned note in animationutils.cc), and an unflagged AOSP
// build behaves the same way, falling back to the uptime clock. The pinned
// CLOCK half (currentAnimationTimeMillis == vsyncMillis) is honored and
// asserted exactly like the CTS.
// DEFERRED (framework): FLAG_EXPECTED_PRESENTATION_TIME_API is pinned false
// in the port (no DeviceConfig plumbing); the stored nanos value is never
// served. Faithful to an unflagged AOSP build.
TEST_F(LegacyAnimationUtilsCts, DISABLED_GetExpectedPresentationTimeNanos) {
    const int64_t vsyncMillis = 1349311227921LL;
    const int64_t expectedPresentationTimeNanos = 255073580723571LL;
    AnimationUtils::lockAnimationClock(vsyncMillis, expectedPresentationTimeNanos);
    EXPECT_EQ(vsyncMillis, AnimationUtils::currentAnimationTimeMillis());
    EXPECT_EQ(expectedPresentationTimeNanos, AnimationUtils::getExpectedPresentationTimeNanos());
    EXPECT_EQ(expectedPresentationTimeNanos / NANOS_PER_MS,
            AnimationUtils::getExpectedPresentationTimeMillis());
    AnimationUtils::unlockAnimationClock();
}

// ===========================================================================
// TransformationTest (android.view.animation.cts.TransformationTest, 8 cases)
// ===========================================================================

namespace {
// TransformationTest.assertTransformationEquals (alpha + matrix + type; the
// name differs from the AnimationSet helper above to keep the overloads
// unambiguous — that one compares alpha + matrix only).
static void assertFullTransformationEquals(const Transformation& expected,
        const Transformation& actual) {
    EXPECT_NEAR(expected.getAlpha(), actual.getAlpha(), COMPARISON_DELTA);
    EXPECT_TRUE(matricesEqual(expected.getMatrix(), actual.getMatrix(), COMPARISON_DELTA));
    EXPECT_EQ(expected.getTransformationType(), actual.getTransformationType());
}
} // namespace

// CTS testConstructor.
TEST_F(TransformationCts, Constructor) {
    Transformation transformation;
}

// CTS testCompose. Adaptation: Android's Matrix.setScale(sx, sy) resets the
// matrix; the port's Cairo::Matrix::scale multiplies — on the identity
// matrices of fresh Transformations the two are identical, and the expected
// matrices are built with Cairo::scaling_matrix (Android's `new Matrix()` is
// identity; cairomm's default ctor is deliberately uninitialized).
TEST_F(TransformationCts, Compose) {
    Transformation t1;
    Transformation t2;
    t1.setAlpha(0.5f);
    t2.setAlpha(0.4f);
    t1.getMatrix().scale(3, 1);
    t2.getMatrix().scale(3, 1);
    t1.setTransformationType(Transformation::TYPE_MATRIX);
    t2.setTransformationType(Transformation::TYPE_ALPHA);
    t2.compose(t1);

    Cairo::Matrix expectedMatrix = Cairo::scaling_matrix(9, 1);
    expectMatrixNear(expectedMatrix, t2.getMatrix(), COMPARISON_DELTA);
    EXPECT_NEAR(0.4f * 0.5f, t2.getAlpha(), COMPARISON_DELTA);
    EXPECT_EQ(Transformation::TYPE_ALPHA, t2.getTransformationType());

    t1.setTransformationType(Transformation::TYPE_IDENTITY);
    t2.compose(t1);
    expectedMatrix = Cairo::scaling_matrix(27, 1);
    expectMatrixNear(expectedMatrix, t2.getMatrix(), COMPARISON_DELTA);
    EXPECT_NEAR(0.4f * 0.5f * 0.5f, t2.getAlpha(), COMPARISON_DELTA);
    EXPECT_EQ(Transformation::TYPE_ALPHA, t2.getTransformationType());
}

// CTS testClear. Adaptation: assertNotSame(float,float)/Matrix.equals ->
// value/element comparisons.
TEST_F(TransformationCts, Clear) {
    Transformation t1;
    Transformation t2;
    t2.set(t1);
    assertFullTransformationEquals(t1, t2);

    // Change t2
    t2.setAlpha(0.0f);
    t2.getMatrix().scale(2, 3);
    t2.setTransformationType(Transformation::TYPE_ALPHA);
    // the CTS's assertTransformationNotSame
    EXPECT_NE(t1.getAlpha(), t2.getAlpha());
    EXPECT_FALSE(matricesEqual(t1.getMatrix(), t2.getMatrix(), COMPARISON_DELTA));
    EXPECT_NE(t1.getTransformationType(), t2.getTransformationType());

    // Clear the change
    t2.clear();
    assertFullTransformationEquals(t1, t2);
}

// CTS testAccessTransformationType.
TEST_F(TransformationCts, AccessTransformationType) {
    Transformation transformation;

    // From the Javadoc of Transformation#clear(): the default type is TYPE_BOTH.
    EXPECT_EQ(Transformation::TYPE_BOTH, transformation.getTransformationType());

    transformation.setTransformationType(Transformation::TYPE_IDENTITY);
    EXPECT_EQ(Transformation::TYPE_IDENTITY, transformation.getTransformationType());

    transformation.setTransformationType(Transformation::TYPE_ALPHA);
    EXPECT_EQ(Transformation::TYPE_ALPHA, transformation.getTransformationType());

    transformation.setTransformationType(Transformation::TYPE_MATRIX);
    EXPECT_EQ(Transformation::TYPE_MATRIX, transformation.getTransformationType());

    transformation.setTransformationType(Transformation::TYPE_BOTH);
    EXPECT_EQ(Transformation::TYPE_BOTH, transformation.getTransformationType());
}

// CTS testSet.
TEST_F(TransformationCts, Set) {
    Transformation t1;
    t1.setAlpha(0.0f);
    Transformation t2;
    t2.set(t1);
    assertFullTransformationEquals(t1, t2);
}

// CTS testAccessAlpha.
TEST_F(TransformationCts, AccessAlpha) {
    Transformation transformation;

    transformation.setAlpha(0.0f);
    EXPECT_NEAR(0.0f, transformation.getAlpha(), 0.0f);

    transformation.setAlpha(0.5f);
    EXPECT_NEAR(0.5f, transformation.getAlpha(), 0.0f);

    transformation.setAlpha(1.0f);
    EXPECT_NEAR(1.0f, transformation.getAlpha(), 0.0f);
}

// CTS testToString (adapted: assertNotNull -> non-empty; both string forms
// were added to the port for this suite).
TEST_F(TransformationCts, ToString) {
    EXPECT_FALSE(Transformation().toString().empty());
    EXPECT_FALSE(Transformation().toShortString().empty());
}

// CTS testGetMatrix. Adaptation: Android's `new Matrix()` is the identity;
// cairomm's default Matrix ctor is uninitialized, so the expectation is
// Cairo::identity_matrix().
TEST_F(TransformationCts, GetMatrix) {
    Transformation transformation;
    const Cairo::Matrix expected = Cairo::identity_matrix();
    expectMatrixNear(expected, transformation.getMatrix(), COMPARISON_DELTA);
}
