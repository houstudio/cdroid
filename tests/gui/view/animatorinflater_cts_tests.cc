// Port of AOSP CTS AnimatorInflaterTest (android.view.animation.cts — the
// CTS tree keeps it under tests/tests/view/: AnimatorInflaterTest.java, 6
// test methods).
//
// Adaptations (cdroid environment):
//  - Runtime rotation does not exist (orientation config folding is an open
//    gap, user-undecided). CTS self-cancels those bodies when rotate() fails;
//    here the default-config halves are ported live and every orientation
//    re-run leg is noted inline. testLoadAnimatorWithDifferentInterpolators
//    asserts ONLY across a rotation, so it is parked DISABLED behind the gap.
//  - DummyObject (x/y bean driven by Java reflection) becomes a plain View:
//    the animator applies the same named "x"/"y" properties through the
//    Property registry (View::X/View::Y), the identical write path minus
//    reflection.
//  - runOnUiThread/waitForIdleSync become direct calls on the test (main)
//    thread; the CountDownLatch await becomes pumpUntil(flag).
//  - Assets mirror the CTS res/anim files 1:1 (portrait variants) under
//    tests/gui/assets/anim/, dimens in values/animatorinflater_cts_dimens.xml.
#include <gtest/gtest.h>
#include <set>
#include <vector>
#include <cdroid.h>
#include <guienvironment.h>
#include <animation/animatorinflater.h>
#include <animation/animatorset.h>
#include <animation/objectanimator.h>
#include <animation/statelistanimator.h>
#include <content/resources.h>
#include <view/view.h>
#include "R.h"

using namespace cdroid;

namespace {

class AnimatorInflaterCts : public testing::Test {
protected:
    void TearDown() override {
        for (Animator* a : mOwned) {
            if (a->isStarted()) a->end();
            delete a;  // AnimatorSet/StateListAnimator own their children
        }
        mOwned.clear();
        pumpFor(50);
    }
    std::vector<Animator*> mOwned;
};

// CTS testLoadAnimator (java:125) "Tests animators with dimension
// references": loads test_animator — a <set> of 3 objectAnimators (x ->
// @dimen/test_animator_target_x, y -> @dimen/test_animator_target_y, left ->
// 2 intType) — twice. Distinct AnimatorSet instances, a shallow-cloned
// (pointer-equal) interpolator, 3 unique ObjectAnimator children, and the x/y
// children must land the dimension end values on the target after
// setupStartValues/start/end. The CTS second iteration (y becomes 30dp in
// -land) is the deferred rotation leg; this is the complete first one.
TEST_F(AnimatorInflaterCts, loadAnimator) {
    App& app = App::getInstance();
    Resources& res = app.getResources();
    const float targetX = res.getDimension(gui_test::R::dimen::test_animator_target_x);
    const float targetY = res.getDimension(gui_test::R::dimen::test_animator_target_y);

    Animator* anim1 = AnimatorInflater::loadAnimator(&app, gui_test::R::anim::test_animator);
    Animator* anim2 = AnimatorInflater::loadAnimator(&app, gui_test::R::anim::test_animator);
    ASSERT_NE(anim1, (void*)nullptr);
    ASSERT_NE(anim2, (void*)nullptr);
    mOwned = {anim1, anim2};
    EXPECT_NE(anim1, anim2) << "a different animation should be returned";
    EXPECT_EQ(anim1->getInterpolator(), anim2->getInterpolator())
            << "interpolator should be shallow cloned";

    for (Animator* anim : {anim1, anim2}) {
        auto* set = dynamic_cast<AnimatorSet*>(anim);
        ASSERT_NE(set, (AnimatorSet*)nullptr);
        const std::vector<Animator*> children = set->getChildAnimations();
        ASSERT_EQ(children.size(), (size_t)3) << "should have 3 sub animations";
        std::set<void*> unique;
        for (Animator* subAnim : children) {  // CTS assertUnique(subAnim)
            EXPECT_TRUE(unique.insert(subAnim).second) << "sub animations should be unique";
            EXPECT_NE(dynamic_cast<ObjectAnimator*>(subAnim), (ObjectAnimator*)nullptr);
        }
        auto* child1 = dynamic_cast<ObjectAnimator*>(children[0]);
        auto* child2 = dynamic_cast<ObjectAnimator*>(children[1]);
        ASSERT_NE(child1, (ObjectAnimator*)nullptr);
        ASSERT_NE(child2, (ObjectAnimator*)nullptr);
        // CTS DummyObject -> a View target; end() applies the end value.
        View dummy(&app);
        for (ObjectAnimator* animator : {child1, child2}) {
            animator->setTarget(&dummy);
            animator->setupStartValues();
            animator->start();
            animator->end();
        }
        EXPECT_FLOAT_EQ(targetX, dummy.getX());
        EXPECT_FLOAT_EQ(targetY, dummy.getY());
    }
}

// CTS testLoadStateListAnimator (java:221) "Simple state list animator test
// that checks for cloning": two loads of test_state_list_animator must be
// distinct objects (assertUnique x2).
TEST_F(AnimatorInflaterCts, loadStateListAnimator) {
    App& app = App::getInstance();
    StateListAnimator* sla1 = AnimatorInflater::loadStateListAnimator(&app,
            gui_test::R::anim::test_state_list_animator);
    StateListAnimator* sla2 = AnimatorInflater::loadStateListAnimator(&app,
            gui_test::R::anim::test_state_list_animator);
    ASSERT_NE(sla1, (void*)nullptr);
    ASSERT_NE(sla2, (void*)nullptr);
    EXPECT_NE(sla1, sla2);  // CTS assertUnique(sla1); assertUnique(sla2)
    delete sla1;
    delete sla2;
}

// CTS testLoadStateListAnimatorWithChangingResetState (java:235): a state
// list animator whose base item references @anim/changing_reset_state_anim
// (x/y/z -> 50dp default config, 100dp in -land). Attaching the SLA and
// jumping to the current state must land the view on the reset dimension for
// x/y/z. The rotation re-run (100dp leg) is deferred with the orientation
// gap; this is the complete default-config leg.
TEST_F(AnimatorInflaterCts, loadStateListAnimatorWithChangingResetState) {
    App& app = App::getInstance();
    Resources& res = app.getResources();
    StateListAnimator* sla = AnimatorInflater::loadStateListAnimator(&app,
            gui_test::R::anim::test_state_list_animator_2);
    ASSERT_NE(sla, (void*)nullptr);

    View* v = new View(&app);
    GUIEnvironment::content()->addView(v);
    // CTS runs setStateListAnimator + jumpDrawablesToCurrentState on the UI
    // thread against an already-settled activity view. Here the state poke
    // (setActivated: not pressed, so the base item still matches) replaces
    // the activity's initial drawableStateChanged pass; the jump then ends
    // the just-started base animator, applying its end values synchronously.
    v->setStateListAnimator(sla);  // takes ownership, sets the target
    v->setActivated(true);
    v->jumpDrawablesToCurrentState();

    const float resetValue = res.getDimension(gui_test::R::dimen::reset_state_value);
    EXPECT_FLOAT_EQ(resetValue, v->getX());
    EXPECT_FLOAT_EQ(resetValue, v->getY());
    EXPECT_FLOAT_EQ(resetValue, v->getZ());
    GUIEnvironment::content()->removeView(v);  // detach before delete (dangling child)
    delete v;  // deletes the SLA it owns
}

// CTS testLoadChangingStateListAnimator (java:262): a state list animator
// with different xml per orientation; the base item animates x to 100dp
// (200dp in -land). Attaching + jumping lands targetX on the view. The
// rotation re-run is deferred with the orientation gap; this is the complete
// default-config leg.
TEST_F(AnimatorInflaterCts, loadChangingStateListAnimator) {
    App& app = App::getInstance();
    Resources& res = app.getResources();
    StateListAnimator* sla = AnimatorInflater::loadStateListAnimator(&app,
            gui_test::R::anim::changing_state_list_animator);
    ASSERT_NE(sla, (void*)nullptr);

    View* v = new View(&app);
    GUIEnvironment::content()->addView(v);
    v->setStateListAnimator(sla);  // takes ownership, sets the target
    v->setActivated(true);         // not pressed -> base item matches
    v->jumpDrawablesToCurrentState();

    const float targetValue = res.getDimension(
            gui_test::R::dimen::changing_state_list_anim_target_x_value);
    EXPECT_FLOAT_EQ(targetValue, v->getX());
    GUIEnvironment::content()->removeView(v);  // detach before delete (dangling child)
    delete v;  // deletes the SLA it owns
}

// CTS testReloadedAnimatorIsNotModified (java:287) "makes sure that reloaded
// animator is not affected by previous changes": while anim1 runs on the
// test view with a listener attached, a fresh load of the same id is not
// started, carries no listeners, and never runs.
TEST_F(AnimatorInflaterCts, reloadedAnimatorIsNotModified) {
    App& app = App::getInstance();
    Animator* anim1 = AnimatorInflater::loadAnimator(&app, gui_test::R::anim::test_animator);
    ASSERT_NE(anim1, (void*)nullptr);
    bool started = false;  // CTS CountDownLatch mStarted
    Animator::AnimatorListener listener;
    listener.onAnimationStart = [&started](Animator&, bool) { started = true; };

    View* v = new View(&app);
    GUIEnvironment::content()->addView(v);
    anim1->setTarget(v);  // AnimatorSet::setTarget propagates to children
    anim1->addListener(listener);
    anim1->start();

    Animator* anim2 = AnimatorInflater::loadAnimator(&app, gui_test::R::anim::test_animator);
    ASSERT_NE(anim2, (void*)nullptr);
    EXPECT_TRUE(anim1->isStarted());
    EXPECT_FALSE(anim2->isStarted());
    // CTS: anim2.getListeners() must not contain `listener`.
    EXPECT_TRUE(anim2->getListeners().empty()) << "anim2 should not include the listener";
    // CTS mStarted.await(10s): the start callback fires on a pumped frame.
    pumpUntil([&] { return started; }, 2000);
    EXPECT_TRUE(started) << "animator should start";
    EXPECT_FALSE(anim2->isRunning());

    // End against the still-alive target before teardown (the fixture's
    // end()-after-delete would write properties into a freed View).
    anim1->end();
    pumpFor(100);
    GUIEnvironment::content()->removeView(v);  // detach before delete (dangling child)
    delete v;
    delete anim1;
    delete anim2;
}

// CTS testLoadAnimatorWithDifferentInterpolators (java:110): loads
// changing_test_animator across a device rotation and asserts the two loads
// carry DIFFERENT interpolators (accelerate_decelerate in the default
// config, bounce in -land). CDROID cannot rotate at runtime
// (orientation config folding is an open gap, user-undecided) and the CTS
// body self-cancels before any assertion when rotate() fails — the
// meaningful assertion is unreachable today. Parked DISABLED behind that
// gap; the body keeps the CTS assertions so enabling it once rotation exists
// is a real test.
TEST_F(AnimatorInflaterCts, DISABLED_loadAnimatorWithDifferentInterpolators) {
    App& app = App::getInstance();
    Animator* anim1 = AnimatorInflater::loadAnimator(&app, gui_test::R::anim::changing_test_animator);
    Animator* anim2 = AnimatorInflater::loadAnimator(&app, gui_test::R::anim::changing_test_animator);
    ASSERT_NE(anim1, (void*)nullptr);
    ASSERT_NE(anim2, (void*)nullptr);
    EXPECT_NE(anim1, anim2);
    EXPECT_NE(anim1->getInterpolator(), anim2->getInterpolator())
            << "interpolater is orientation dependent, should change";
    delete anim1;
    delete anim2;
}

}  // namespace
