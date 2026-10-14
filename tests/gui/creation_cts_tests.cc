// Port of AOSP CTS CreationTest (android-12) — AnimatorInflater resource
// creation across the XML shapes (plain animator / propertyValuesHolder /
// keyframe sets), verifying the interpolated values.
//
// Adaptations:
//  - AOSP reads getAnimatedValue(); that returns the AnimateValue variant,
//    which mangles differently at the library's gnu++14 vs this target's
//    gnu++17 (ABI seam) — the ValueAnimator cases verify through the TYPED
//    keyframe path (getValues(0)->getKeyframes() -> FloatKeyframeSet::
//    getFloatValue), and the ObjectAnimator cases through a View target's
//    getX()/getY() after setCurrentFraction (the full apply pipeline).
#include <gtest/gtest.h>
#include <cdroid.h>
#include <guienvironment.h>
#include <animation/animatorinflater.h>
#include <animation/valueanimator.h>
#include <animation/objectanimator.h>
#include <animation/keyframeset.h>
#include <view/view.h>
#include "R.h"

using namespace cdroid;

namespace {

constexpr float EPSILON = 0.0001f;

class CreationCts : public testing::Test {
protected:
    void TearDown() override {
        for (Animator* a : mOwned) {
            if (a->isStarted()) a->end();
            delete a;
        }
        mOwned.clear();
        pumpFor(50);
    }
    std::vector<Animator*> mOwned;

    // AOSP verifyValues(ValueAnimator, values...): raw-fraction lerp through
    // the typed keyframe set.
    void verifyKeyframeValues(ValueAnimator* anim, std::vector<float> expected) {
        ASSERT_NE(nullptr, anim);
        auto* pvh = anim->getValues(0);
        ASSERT_NE(nullptr, pvh);
        auto* kfs = dynamic_cast<FloatKeyframeSet*>(pvh->getKeyframes());
        ASSERT_NE(nullptr, kfs);
        const int n = (int) expected.size();
        for (int i = 0; i < n; i++) {
            const float fraction = (float) i / (n - 1);
            ASSERT_NEAR(expected[i], kfs->getFloatValue(fraction), EPSILON)
                    << "at fraction " << fraction;
        }
    }

    // AOSP verifyValues(ObjectAnimator, property, values...): drive the full
    // apply pipeline and read the property off a View target.
    void verifyViewProperty(ObjectAnimator* anim, View& view,
                            float (View::*getter)() const, std::vector<float> expected) {
        anim->setTarget(&view);
        const int n = (int) expected.size();
        for (int i = 0; i < n; i++) {
            anim->setCurrentFraction((float) i / (n - 1));
            ASSERT_NEAR(expected[i], (view.*getter)(), EPSILON)
                    << "at fraction " << ((float) i / (n - 1));
        }
    }
};

TEST_F(CreationCts, ValueAnimatorCreation) {
    ValueAnimator* animator = ValueAnimator::ofFloat({0.f, 1.f});
    verifyKeyframeValues(animator, {0.f, 1.f});
    mOwned.push_back(animator);
}

TEST_F(CreationCts, ValueAnimatorResourceCreation) {
    ValueAnimator* animator = dynamic_cast<ValueAnimator*>(AnimatorInflater::loadAnimator(
            &App::getInstance(), gui_test::R::animator::value_animator));
    verifyKeyframeValues(animator, {0.f, 1.f});
    mOwned.push_back(animator);
}

TEST_F(CreationCts, ValueAnimatorPvh1) {
    ValueAnimator* animator = dynamic_cast<ValueAnimator*>(AnimatorInflater::loadAnimator(
            &App::getInstance(), gui_test::R::animator::value_animator_pvh1));
    verifyKeyframeValues(animator, {0.f, 1.f});
    mOwned.push_back(animator);
}

TEST_F(CreationCts, ValueAnimatorPvh2) {
    ValueAnimator* animator = dynamic_cast<ValueAnimator*>(AnimatorInflater::loadAnimator(
            &App::getInstance(), gui_test::R::animator::value_animator_pvh2));
    verifyKeyframeValues(animator, {0.f, 1.f});
    mOwned.push_back(animator);
}

TEST_F(CreationCts, ValueAnimatorPvhKf1) {
    ValueAnimator* animator = dynamic_cast<ValueAnimator*>(AnimatorInflater::loadAnimator(
            &App::getInstance(), gui_test::R::animator::value_animator_pvh_kf1));
    verifyKeyframeValues(animator, {0.f, 1.f});
    mOwned.push_back(animator);
}

TEST_F(CreationCts, ValueAnimatorPvhKf2) {
    ValueAnimator* animator = dynamic_cast<ValueAnimator*>(AnimatorInflater::loadAnimator(
            &App::getInstance(), gui_test::R::animator::value_animator_pvh_kf2));
    verifyKeyframeValues(animator, {0.f, 1.f});
    mOwned.push_back(animator);
}

TEST_F(CreationCts, ValueAnimatorPvhKf3) {
    ValueAnimator* animator = dynamic_cast<ValueAnimator*>(AnimatorInflater::loadAnimator(
            &App::getInstance(), gui_test::R::animator::value_animator_pvh_kf3));
    // Keyframes 0@0 / .2@.4 / .2@.6 / 1@1 — the mid fraction lands on the
    // flat .2 plateau.
    verifyKeyframeValues(animator, {0.f, .2f, 1.f});
    mOwned.push_back(animator);
}

TEST_F(CreationCts, ValueAnimatorPvhKf4) {
    ValueAnimator* animator = dynamic_cast<ValueAnimator*>(AnimatorInflater::loadAnimator(
            &App::getInstance(), gui_test::R::animator::value_animator_pvh_kf4));
    verifyKeyframeValues(animator, {0.f, .2f, 1.f});
    mOwned.push_back(animator);
}

TEST_F(CreationCts, ObjectAnimator) {
    ObjectAnimator* animator = dynamic_cast<ObjectAnimator*>(AnimatorInflater::loadAnimator(
            &App::getInstance(), gui_test::R::animator::object_animator));
    View view(&App::getInstance());
    verifyViewProperty(animator, view, &View::getX, {0.f, 1.f});
    mOwned.push_back(animator);
}

TEST_F(CreationCts, ObjectAnimatorPvh1) {
    ObjectAnimator* animator = dynamic_cast<ObjectAnimator*>(AnimatorInflater::loadAnimator(
            &App::getInstance(), gui_test::R::animator::object_animator_pvh1));
    View view(&App::getInstance());
    verifyViewProperty(animator, view, &View::getX, {0.f, 1.f});
    verifyViewProperty(animator, view, &View::getY, {10.f, 11.f});
    mOwned.push_back(animator);
}

TEST_F(CreationCts, ObjectAnimatorPvhKf1) {
    ObjectAnimator* animator = dynamic_cast<ObjectAnimator*>(AnimatorInflater::loadAnimator(
            &App::getInstance(), gui_test::R::animator::object_animator_pvh_kf1));
    View view(&App::getInstance());
    verifyViewProperty(animator, view, &View::getX, {0.f, 1.f});
    verifyViewProperty(animator, view, &View::getY, {10.f, 11.f});
    mOwned.push_back(animator);
}

}  // namespace
