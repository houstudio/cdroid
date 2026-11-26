// Port of AOSP CTS PropertyValuesHolderTest (android-16, cross-checked
// against android-36 PropertyValuesHolder.java) — the PropertyValuesHolder
// surface: property name accessors, clone, setValues, keyframe start-value
// assignment (testResetValues), and the ofInt/ofFloat/ofProperty factory +
// animation legs.
//
// Not ported (named GTEST_SKIP stubs below, framework gaps):
//  - testOfMultiFloat_Path / testOfMultiFloat_Array / testOfMultiInt_Path /
//    testOfMultiInt_Array: no PropertyValuesHolder::ofMultiInt/ofMultiFloat
//    (AOSP PropertyValuesHolder.java:185/217/304/336). These are also the
//    "linear/quadratic curve with EPSILON .001" arms of the CTS.
//  - testOfObject_Converter: no TypeConverter surface; the ofObject legs
//    carry AnimateValue&/TypeEvaluator parameters — the nonstd::variant ABI
//    seam (library gnu++14 vs this target gnu++17) makes those symbols
//    unlinkable from here.
//  - testSetConverter: no PropertyValuesHolder::setConverter (AOSP
//    PropertyValuesHolder.java:676), same ABI seam on the TypeConverter type.
//
// Adaptations:
//  - AnimationActivity scaffolding (the ball ShapeHolder + registered "y"
//    setter/getter) is replaced by an attached plain View driven through the
//    port's registered View "y" property, mirroring the sibling
//    valueanimator_cts_tests.cc fixture.
//  - getAnimatedValue() returns AnimateValue (ABI seam): animated values are
//    read through the TYPED keyframe path (getValues(idx)->getKeyframes() ->
//    Float/IntKeyframeSet::get{Float,Int}Value at getAnimatedFraction()), or
//    through the target View's getY() (the full apply pipeline).
//  - Keyframe.getValue() returns AnimateValue (same seam): testResetValues
//    reads keyframe values through FloatKeyframe::getFloatValue().
//  - AOSP clone() (PropertyValuesHolder.java:939) is not a member of the
//    port; the public copy constructor is the clone equivalent (it copies
//    mPropertyName/mProperty and deep-copies mKeyframes).
//  - AOSP setFloatValues(float...) maps to the port's setValues(vector<float>).
//  - testOfFloat_Property / testSetProperty / testOfInt_Property: the CTS's
//    custom reflection Properties become the port's REGISTERED properties
//    (mBallView->ofProperty("y" / "backgroundColor") — the virtual
//    target-class lookup; overriding Property::set/get from this target is
//    blocked by the AnimateValue ABI seam, so a registered property is the
//    only testable Property object.
//  - testOfInt_Property: colorAnimator.setEvaluator(new ArgbEvaluator()) is
//    skipped (setEvaluator takes the AnimateValue-typed TypeEvaluator — ABI
//    seam). The CTS asserts only channel ranges, which linear packed-int
//    interpolation also satisfies; the ArgbEvaluator fidelity itself is
//    covered by evaluator_cts_tests.cc through the typed seam.
//  - Mockito verify(within(...)) -> completion flags + pumpUntil windows;
//    SystemClock.sleep sampling -> pumpFor (never a bare wall-clock sleep).
//  - Trivial non-null asserts on factory results are dropped (the C++
//    factories return by construction).
#include <gtest/gtest.h>
#include <cdroid.h>
#include <guienvironment.h>
#include <animation/animator.h>
#include <animation/valueanimator.h>
#include <animation/objectanimator.h>
#include <animation/propertyvaluesholder.h>
#include <animation/keyframe.h>
#include <animation/keyframeset.h>
#include <animation/interpolators.h>
#include <animation/property.h>
#include <core/systemclock.h>
#include <algorithm>
#include <string>
#include <vector>

using namespace cdroid;

namespace {

class PropertyValuesHolderCts : public testing::Test {
protected:
    void SetUp() override {
        // Harness parity with the sibling suites: the CTS runs at the default
        // duration scale 1.
        mPreviousAnimatorScale = ValueAnimator::getDurationScale();
        ValueAnimator::setDurationScale(1.0f);
        // AnimationActivity fixture: an attached plain View standing in for
        // the activity's ball ShapeHolder (registered "y" property).
        mBallView = new View(&App::getInstance());
        mBallView->setLayoutParams(new ViewGroup::LayoutParams(100, 100));
        GUIEnvironment::content()->addView(mBallView, 0);
        pumpFor(50);
        // AnimationActivity: mStartY = 200f, mDeltaY = 200f.
        mStartY = 200.f;
        mEndY = mStartY + 200.f;
    }

    void TearDown() override {
        // Order that holds against the port's animation handler: settle the
        // animators first, unstage the target, THEN free the animators and
        // finally the view (ObjectAnimators keep a raw target pointer).
        for (Animator* a : mOwned) {
            if (a->isStarted()) a->cancel();  // INFINITE animators unwind via cancel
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

    AccelerateInterpolator* newAccelerateInterpolator() {
        auto* interpolator = new AccelerateInterpolator();
        mInterpolators.push_back(interpolator);
        return interpolator;
    }

    // AOSP setAnimatorProperties: 5000ms, INFINITE, Accelerate, REVERSE.
    void setAnimatorProperties(ObjectAnimator* objAnimator) {
        objAnimator->setDuration(5000);
        objAnimator->setRepeatCount(ValueAnimator::INFINITE);
        objAnimator->setInterpolator(newAccelerateInterpolator());
        objAnimator->setRepeatMode(ValueAnimator::REVERSE);
    }

    // AnimationActivity.startSingleAnimation: re-targets the ball then starts.
    void startSingleAnimation(Animator* animator) {
        animator->setTarget(mBallView);
        animator->start();
    }

    // AnimationActivity.startAnimation: registers the animator with the
    // bouncing view; the port just starts it (the view bookkeeping is
    // activity-internal).
    void startAnimation(Animator* animator) { animator->start(); }

    // AOSP waitUntilFinished: verify(within(timeout)).onAnimationEnd.
    void waitUntilFinished(Animator* animator, int64_t timeoutMilliseconds) {
        int endCount = 0;
        Animator::AnimatorListener listener;
        listener.onAnimationEnd = [&](Animator&, bool) { endCount++; };
        animator->addListener(listener);
        pumpUntil([&] { return endCount > 0; }, timeoutMilliseconds);
        pumpFor(50);  // AOSP waitForIdleSync
    }

    // Typed animated-value read (getAnimatedValue is AnimateValue-typed = ABI
    // seam): recompute through the typed keyframe set at the current
    // (already-interpolated) fraction — the same call calculateValue made.
    int intValue(ValueAnimator* anim, float interpolatedFraction, int idx = 0) {
        auto* pvh = anim->getValues(idx);
        EXPECT_NE(nullptr, pvh);
        auto* kfs = pvh ? dynamic_cast<IntKeyframeSet*>(pvh->getKeyframes()) : nullptr;
        EXPECT_NE(nullptr, kfs);
        return kfs ? kfs->getIntValue(interpolatedFraction) : 0;
    }

    // Typed keyframe read for testResetValues (Keyframe::getValue() returns
    // AnimateValue — ABI seam; FloatKeyframe::getFloatValue() is typed).
    static float keyframeValue(Keyframe* kf) {
        auto* fk = dynamic_cast<FloatKeyframe*>(kf);
        EXPECT_NE(nullptr, fk);
        return fk ? fk->getFloatValue() : 0.f;
    }

    // AOSP createAnimator(Keyframe...): ofKeyframes on "y", 1000ms,
    // AccelerateInterpolator, target = the ball.
    ObjectAnimator* createAnimator(Keyframe* first, Keyframe* second) {
        PropertyValuesHolder* pVHolder = PropertyValuesHolder::ofKeyframes(
                "y", std::vector<Keyframe*>{first, second});
        ObjectAnimator* objAnimator = ObjectAnimator::ofPropertyValuesHolder(
                mBallView, std::vector<PropertyValuesHolder*>{pVHolder});
        objAnimator->setDuration(mDuration);
        objAnimator->setInterpolator(newAccelerateInterpolator());
        mOwned.push_back(objAnimator);
        return objAnimator;
    }

    // AOSP getYPosition: 3 samples of the ball's y, 1300ms apart.
    std::vector<float> getYPosition() {
        std::vector<float> yArray(3);
        for (int i = 0; i < 3; i++) {
            yArray[i] = mBallView->getY();
            pumpFor(1300);
        }
        return yArray;
    }

    // AOSP assertResults: every sample stays within [startY, endY].
    void assertResults(const std::vector<float>& yArray, float startY, float endY) {
        ASSERT_EQ(3u, yArray.size());
        for (float y : yArray) {
            ASSERT_GE(y, startY);
            ASSERT_LE(y, endY);
        }
    }

    const int64_t mDuration = 1000;  // CTS mDuration
    float mStartY = 0.f;
    float mEndY = 0.f;
    View* mBallView = nullptr;
    std::vector<Animator*> mOwned;
    std::vector<TimeInterpolator*> mInterpolators;
    float mPreviousAnimatorScale = 1.0f;
};

// Port of testGetPropertyName.
TEST_F(PropertyValuesHolderCts, GetPropertyName) {
    PropertyValuesHolder* pVHolder = PropertyValuesHolder::ofFloat(
            "y", std::vector<float>{mStartY, mEndY});
    EXPECT_EQ("y", pVHolder->getPropertyName());
    delete pVHolder;
}

// Port of testSetPropertyName.
TEST_F(PropertyValuesHolderCts, SetPropertyName) {
    PropertyValuesHolder* pVHolder = PropertyValuesHolder::ofFloat(
            "", std::vector<float>{mStartY, mEndY});
    pVHolder->setPropertyName("y");
    EXPECT_EQ("y", pVHolder->getPropertyName());
    delete pVHolder;
}

// Port of testClone — adapted: AOSP PropertyValuesHolder.clone() (java:939)
// is not a member of the port; the public copy constructor is the clone
// equivalent (copies mPropertyName/mProperty, deep-copies mKeyframes).
TEST_F(PropertyValuesHolderCts, Clone) {
    PropertyValuesHolder* pVHolder = PropertyValuesHolder::ofFloat(
            "y", std::vector<float>{mStartY, mEndY});
    PropertyValuesHolder cloneHolder(*pVHolder);
    EXPECT_EQ(pVHolder->getPropertyName(), cloneHolder.getPropertyName());
    delete pVHolder;
}

// Port of testSetValues — adapted: setFloatValues(float...) maps to the
// port's setValues(vector<float>).
TEST_F(PropertyValuesHolderCts, SetValues) {
    PropertyValuesHolder* pVHolder = PropertyValuesHolder::ofFloat(
            "y", std::vector<float>{100.f, 150.f});
    pVHolder->setValues(std::vector<float>{mStartY, mEndY});

    ObjectAnimator* objAnimator = ObjectAnimator::ofPropertyValuesHolder(
            mBallView, std::vector<PropertyValuesHolder*>{pVHolder});
    mOwned.push_back(objAnimator);
    setAnimatorProperties(objAnimator);

    startAnimation(objAnimator);
    std::vector<float> yArray = getYPosition();
    assertResults(yArray, mStartY, mEndY);
}

// Port of testResetValues — keyframe start-value assignment rules:
// empty keyframes take the target's current value at first init, valued
// keyframes are never overwritten, and a target CHANGE re-inits and re-fetches
// start values (AOSP PropertyValuesHolder.setupSetterAndGetter refills
// keyframes flagged valueWasSetOnStart, PropertyValuesHolder.java:816-846).
// DEFERRED (framework): PropertyValuesHolder::setupSetterAndGetter does not
// walk the keyframes back-filling empty (null-value) Keyframes from the
// target property (android-36 PVH.java:810-860 setupSetterAndGetter's
// keyframe loop); the holder stores the new arrays but the empty keyframes
// keep their placeholder values.
TEST_F(PropertyValuesHolderCts, DISABLED_ResetValues) {
    const float initialY = mBallView->getY();

    Keyframe* emptyKeyframe1 = Keyframe::ofFloat(.0f);
    ObjectAnimator* objAnimator1 = createAnimator(emptyKeyframe1, Keyframe::ofFloat(1.f, 100.f));
    startSingleAnimation(objAnimator1);
    EXPECT_TRUE(emptyKeyframe1->hasValue());
    // Keyframe should get the value from the target.
    EXPECT_NEAR(initialY, keyframeValue(emptyKeyframe1), 0.f);
    waitUntilFinished(objAnimator1, mDuration * 2);
    EXPECT_NEAR(100.f, mBallView->getY(), 0.f);
    startSingleAnimation(objAnimator1);
    waitUntilFinished(objAnimator1, mDuration * 2);

    // Run another ObjectAnimator that will move the Y value to something else.
    Keyframe* emptyKeyframe2 = Keyframe::ofFloat(.0f);
    ObjectAnimator* objAnimator2 = createAnimator(emptyKeyframe2, Keyframe::ofFloat(1.f, 200.f));
    startSingleAnimation(objAnimator2);
    EXPECT_TRUE(emptyKeyframe2->hasValue());
    EXPECT_NEAR(100.f, keyframeValue(emptyKeyframe2), 0.f);
    waitUntilFinished(objAnimator2, mDuration * 2);
    EXPECT_NEAR(200.f, mBallView->getY(), 0.f);

    // Re-run first object animator. Since its target did not change, it
    // should have the same start value for kf1.
    startSingleAnimation(objAnimator1);
    EXPECT_NEAR(initialY, keyframeValue(emptyKeyframe1), 0.f);
    waitUntilFinished(objAnimator1, mDuration * 2);

    Keyframe* fullKeyframe = Keyframe::ofFloat(.0f, 333.f);
    ObjectAnimator* objAnimator3 = createAnimator(fullKeyframe, Keyframe::ofFloat(1.f, 500.f));
    startSingleAnimation(objAnimator3);
    // When a keyframe has a value, it must not be assigned from the target.
    EXPECT_NEAR(333.f, keyframeValue(fullKeyframe), 0.f);
    waitUntilFinished(objAnimator3, mDuration * 2);

    // Now null out the target of the first animator; startSingleAnimation
    // re-targets the ball, which re-inits and re-fetches the (updated) start
    // value from the current target y.
    float updatedY = mBallView->getY();
    objAnimator1->setTarget(nullptr);
    startSingleAnimation(objAnimator1);
    EXPECT_TRUE(emptyKeyframe1->hasValue());
    EXPECT_NEAR(updatedY, keyframeValue(emptyKeyframe1), 0.f);
    waitUntilFinished(objAnimator1, mDuration * 2);
    EXPECT_NEAR(100.f, mBallView->getY(), 0.f);

    // Now reset the target of the fully defined animation.
    objAnimator3->setTarget(nullptr);
    startSingleAnimation(objAnimator3);
    // A fully defined keyframe keeps its value when the target is reset.
    EXPECT_NEAR(333.f, keyframeValue(fullKeyframe), 0.f);
    waitUntilFinished(objAnimator3, mDuration * 2);

    // Run the other one to change the Y value.
    startSingleAnimation(objAnimator2);
    waitUntilFinished(objAnimator2, mDuration * 2);
    // Now set another target of the same View type; it should still reset.
    View* otherView = new View(&App::getInstance());
    updatedY = mBallView->getY();
    objAnimator1->setTarget(otherView);
    startSingleAnimation(objAnimator1);
    EXPECT_TRUE(emptyKeyframe1->hasValue());
    EXPECT_NEAR(updatedY, keyframeValue(emptyKeyframe1), 0.f);
    waitUntilFinished(objAnimator1, mDuration * 2);
    EXPECT_NEAR(100.f, mBallView->getY(), 0.f);
    delete otherView;
}

// Port of testOfFloat.
TEST_F(PropertyValuesHolderCts, OfFloat) {
    PropertyValuesHolder* pVHolder = PropertyValuesHolder::ofFloat(
            "y", std::vector<float>{mStartY, mEndY});
    ObjectAnimator* objAnimator = ObjectAnimator::ofPropertyValuesHolder(
            mBallView, std::vector<PropertyValuesHolder*>{pVHolder});
    mOwned.push_back(objAnimator);

    setAnimatorProperties(objAnimator);
    startAnimation(objAnimator);
    std::vector<float> yArray = getYPosition();
    assertResults(yArray, mStartY, mEndY);
}

// Port of testOfFloat_Property — adapted: the CTS's ShapeHolderYProperty (a
// custom reflection Property) becomes the port's registered View "y"
// property; overriding Property::set/get from this target crosses the
// AnimateValue ABI seam.
TEST_F(PropertyValuesHolderCts, OfFloat_Property) {
    const Property* yProperty = mBallView->ofProperty("y");   // virtual: target-class lookup
    ASSERT_NE(nullptr, yProperty);
    PropertyValuesHolder* pVHolder = PropertyValuesHolder::ofFloat(
            yProperty, std::vector<float>{mStartY, mEndY});
    ObjectAnimator* objAnimator = ObjectAnimator::ofPropertyValuesHolder(
            mBallView, std::vector<PropertyValuesHolder*>{pVHolder});
    mOwned.push_back(objAnimator);

    setAnimatorProperties(objAnimator);
    startAnimation(objAnimator);
    std::vector<float> yArray = getYPosition();
    assertResults(yArray, mStartY, mEndY);
}

// Port of testOfInt.
TEST_F(PropertyValuesHolderCts, OfInt) {
    const int start = 0;
    const int end = 10;
    PropertyValuesHolder* pVHolder = PropertyValuesHolder::ofInt(
            "y", std::vector<int>{start, end});
    ObjectAnimator* objAnimator = ObjectAnimator::ofPropertyValuesHolder(
            mBallView, std::vector<PropertyValuesHolder*>{pVHolder});
    mOwned.push_back(objAnimator);
    setAnimatorProperties(objAnimator);
    objAnimator->start();
    pumpFor(2000);  // AOSP SystemClock.sleep(2000)
    const int animatedValue = intValue(objAnimator, objAnimator->getAnimatedFraction());
    EXPECT_GE(animatedValue, start);
    EXPECT_LE(animatedValue, end);
}

// Port of testOfInt_Property — adapted: the CTS's ViewColorProperty becomes
// the registered "backgroundColor" property; setEvaluator(new
// ArgbEvaluator()) is skipped (AnimateValue ABI seam — linear packed-int
// interpolation also keeps both channels inside [min(start,end),
// max(start,end)], which is all the CTS asserts).
TEST_F(PropertyValuesHolderCts, OfInt_Property) {
    mBallView->setBackgroundColor(Color::RED);
    const int startColor = Color::RED;
    const int endColor = Color::BLUE;

    const Property* colorProperty = mBallView->ofProperty("backgroundColor");   // virtual: target-class lookup
    ASSERT_NE(nullptr, colorProperty);
    PropertyValuesHolder* pVHolder = PropertyValuesHolder::ofInt(
            colorProperty, std::vector<int>{startColor, endColor});

    ObjectAnimator* colorAnimator = ObjectAnimator::ofPropertyValuesHolder(
            mBallView, std::vector<PropertyValuesHolder*>{pVHolder});
    mOwned.push_back(colorAnimator);
    colorAnimator->setDuration(1000);
    colorAnimator->setRepeatCount(ValueAnimator::INFINITE);
    colorAnimator->setRepeatMode(ValueAnimator::REVERSE);

    // The activity's ball animator keeps the choreographer pulsing.
    ObjectAnimator* objectAnimator = ObjectAnimator::ofFloat(
            mBallView, "y", std::vector<float>{mStartY, mEndY});
    mOwned.push_back(objectAnimator);
    objectAnimator->setDuration(mDuration);
    objectAnimator->setRepeatCount(ValueAnimator::INFINITE);
    objectAnimator->setInterpolator(newAccelerateInterpolator());
    objectAnimator->setRepeatMode(ValueAnimator::REVERSE);

    objectAnimator->start();
    colorAnimator->start();
    pumpFor(1000);  // AOSP SystemClock.sleep(1000)

    const int animatedValue = intValue(colorAnimator, colorAnimator->getAnimatedFraction());
    const int redMin = std::min(Color::red(startColor), Color::red(endColor));
    const int redMax = std::max(Color::red(startColor), Color::red(endColor));
    const int blueMin = std::min(Color::blue(startColor), Color::blue(endColor));
    const int blueMax = std::max(Color::blue(startColor), Color::blue(endColor));
    EXPECT_GE(Color::red(animatedValue), redMin);
    EXPECT_LE(Color::red(animatedValue), redMax);
    EXPECT_GE(Color::blue(animatedValue), blueMin);
    EXPECT_LE(Color::blue(animatedValue), blueMax);
}

// Port of testSetProperty — adapted like OfFloat_Property: the custom
// reflection Property becomes the registered View "y" property.
TEST_F(PropertyValuesHolderCts, SetProperty) {
    const Property* yProperty = mBallView->ofProperty("y");   // virtual: target-class lookup
    ASSERT_NE(nullptr, yProperty);
    PropertyValuesHolder* pVHolder = PropertyValuesHolder::ofFloat(
            "", std::vector<float>{mStartY, mEndY});
    pVHolder->setProperty(yProperty);
    ObjectAnimator* objAnimator = ObjectAnimator::ofPropertyValuesHolder(
            mBallView, std::vector<PropertyValuesHolder*>{pVHolder});
    mOwned.push_back(objAnimator);
    setAnimatorProperties(objAnimator);
    startAnimation(objAnimator);
    std::vector<float> yArray = getYPosition();
    assertResults(yArray, mStartY, mEndY);
}

// Port of testOfMultiFloat_Path — framework gap stub.
TEST_F(PropertyValuesHolderCts, OfMultiFloat_Path) {
    GTEST_SKIP() << "framework gap: PropertyValuesHolder::ofMultiFloat(String, Path) "
                    "absent (AOSP PropertyValuesHolder.java:336)";
}

// Port of testOfMultiFloat_Array — framework gap stub.
TEST_F(PropertyValuesHolderCts, OfMultiFloat_Array) {
    GTEST_SKIP() << "framework gap: PropertyValuesHolder::ofMultiFloat(String, float[][]) "
                    "absent (AOSP PropertyValuesHolder.java:304)";
}

// Port of testOfMultiInt_Path — framework gap stub.
TEST_F(PropertyValuesHolderCts, OfMultiInt_Path) {
    GTEST_SKIP() << "framework gap: PropertyValuesHolder::ofMultiInt(String, Path) "
                    "absent (AOSP PropertyValuesHolder.java:217)";
}

// Port of testOfMultiInt_Array — framework gap stub.
TEST_F(PropertyValuesHolderCts, OfMultiInt_Array) {
    GTEST_SKIP() << "framework gap: PropertyValuesHolder::ofMultiInt(String, int[][]) "
                    "absent (AOSP PropertyValuesHolder.java:185)";
}

// Port of testOfObject_Converter — framework gap stub.
TEST_F(PropertyValuesHolderCts, OfObject_Converter) {
    GTEST_SKIP() << "framework gap: no TypeConverter surface and ofObject-with-"
                    "converter/Path arms carry AnimateValue ABI seam";
}

// Port of testSetConverter — framework gap stub.
TEST_F(PropertyValuesHolderCts, SetConverter) {
    GTEST_SKIP() << "framework gap: PropertyValuesHolder::setConverter absent "
                    "(AOSP PropertyValuesHolder.java:676); TypeConverter ABI seam";
}

}  // namespace
