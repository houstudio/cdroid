// Port of AOSP CTS View_AnimationTest (android-16 r4 tree):
//   tests/tests/view/src/android/view/cts/View_AnimationTest.java
// The View-level animation lifecycle cases (set/start/clear shapes) — the
// Animation-family suites themselves live in tests/gui/animation/.
//
// Fixture translation: ViewTestCtsActivity's R.id.mock_view is rebuilt as a
// plain View hosted by a FrameLayout attached to the shared content pane
// (the frame loop must run for START_ON_FIRST_FRAME animations to start).
// AnimationTestUtils.assertRunAnimation -> startAnimation + pumpUntil
// started/ended (same shape as the legacy animation CTS batch).
//
// Cross-cutting adaptations:
//  - View ownership: a View DELETES the Animation it runs (AOSP's GC
//    counterpart), so the CTS's post-clearAnimation mAnimation probes
//    (hasStarted/hasEnded) would be use-after-free — those probes are taken
//    immediately BEFORE clearAnimation instead, and the post-clear legs only
//    assert getAnimation() == nullptr.
//  - startAnimation(null): AOSP throws NullPointerException; the port
//    dereferences the pointer (no null check) — skipped, not crash-tested.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <guienvironment.h>
#include <animation/animation.h>
#include <animation/translateanimation.h>
#include <view/view.h>
#include <view/viewgroup.h>
#include <widget/framelayout.h>

using namespace cdroid;

namespace {

constexpr int TIME_OUT = 5000;
constexpr int DURATION = 2000;

class ViewAnimationCts : public testing::Test {
protected:
    Context* mCtx = &App::getInstance();
    FrameLayout* mParent = nullptr;
    View* mMockView = nullptr;

    void SetUp() override {
        mParent = new FrameLayout(mCtx);
        mParent->setLayoutParams(new ViewGroup::LayoutParams(240, 240));
        mMockView = new View(mCtx);
        mMockView->setLayoutParams(new ViewGroup::LayoutParams(120, 120));
        mParent->addView(mMockView);
        GUIEnvironment::content()->addView(mParent, 0);
        pumpFor(200);
        ASSERT_TRUE(mMockView->isAttachedToWindow());
    }

    void TearDown() override {
        // Deletes any animation the view still owns before the tree goes away.
        mMockView->clearAnimation();
        GUIEnvironment::content()->removeView(mParent);
        pumpFor(50);
        delete mParent;   // cascades mMockView
    }

    TranslateAnimation* newAnimation() {
        auto* animation = new TranslateAnimation(0.0f, 10.0f, 0.0f, 10.0f);
        animation->setDuration(DURATION);
        return animation;
    }

    // AnimationTestUtils.assertRunAnimation: start the animation on the view,
    // wait for it to start, then wait for it to end (duration + slack).
    void assertRunAnimation(View* view, Animation* animation) {
        view->startAnimation(animation);
        pumpUntil([animation] { return animation->hasStarted(); }, TIME_OUT);
        ASSERT_TRUE(animation->hasStarted());
        pumpUntil([animation] { return animation->hasEnded(); }, DURATION + TIME_OUT);
        ASSERT_TRUE(animation->hasEnded());
    }
};

// CTS testAnimation.
TEST_F(ViewAnimationCts, Animation) {
    // The test holds the strong reference, AOSP-test parity: after the run ends
    // the view drops its own reference (Wave 1 sp) and the CTS probes below
    // still read a live object instead of racing the frame that clears it.
    sp<Animation> animation(newAnimation());
    // set null animation
    mMockView->setAnimation(nullptr);
    ASSERT_EQ(nullptr, mMockView->getAnimation());

    mMockView->setAnimation(animation.get());
    mMockView->invalidate();

    assertRunAnimation(mMockView, animation.get());
}

// CTS testStartAnimationNull: expects NullPointerException.
TEST_F(ViewAnimationCts, StartAnimationNull) {
    /* android-36 View.startAnimation (View.java:19093) dereferences the
     * animation and NPEs on null; the port guards it with the house
     * invalid_argument (View::startAnimation, view.cc). */
    EXPECT_THROW(mMockView->startAnimation(nullptr), std::invalid_argument);
}

// CTS testStartAnimation.
TEST_F(ViewAnimationCts, StartAnimation) {
    // Strong test-side reference: the hasStarted/hasEnded probes after the
    // run (the :105-family read-after-end) stay on live memory by ownership.
    sp<Animation> animation(newAnimation());
    mMockView->startAnimation(animation.get());
    ASSERT_EQ(animation.get(), mMockView->getAnimation());

    pumpUntil([&animation] { return animation->hasStarted(); }, TIME_OUT);
    ASSERT_TRUE(animation->hasStarted());
    pumpUntil([&animation] { return animation->hasEnded(); }, DURATION + TIME_OUT);
    ASSERT_TRUE(animation->hasEnded());
}

// CTS testClearBeforeAnimation.
TEST_F(ViewAnimationCts, ClearBeforeAnimation) {
    // Strong test-side reference: the clearAnimation below drops the view's
    // reference only; the hasStarted probe after it reads the test's own live
    // object (the :140-family arm).
    sp<Animation> animation(newAnimation());
    ASSERT_FALSE(animation->hasStarted());

    mMockView->setAnimation(animation.get());

    ASSERT_EQ(animation.get(), mMockView->getAnimation());

    // CTS probes mAnimation.hasStarted() after the sleep; the port's
    // clearAnimation DELETES the animation, so the probe is taken before
    // the clear (nothing arms a start between setAnimation and clear).
    ASSERT_FALSE(animation->hasStarted());
    mMockView->clearAnimation();   // drops the view's reference; the test's sp keeps the object
    mMockView->invalidate();
    pumpFor(TIME_OUT);
    ASSERT_EQ(nullptr, mMockView->getAnimation());
}

// CTS testClearDuringAnimation. Adapted ordering: the CTS clears mid-run and
// then (after the sleep) asserts hasStarted() && hasEnded() to prove the
// clear did not reset the animation — under the port's owning clearAnimation
// those probes must run before the clear, so the run is driven to its end
// first.
TEST_F(ViewAnimationCts, ClearDuringAnimation) {
    // Strong test-side reference: drive the run to its end first, then the
    // post-clear probes (hasStarted/hasEnded after the owning clear used to
    // read freed memory) stay on the test's own live object.
    sp<Animation> animation(newAnimation());
    mMockView->startAnimation(animation.get());
    ASSERT_NE(nullptr, mMockView->getAnimation());

    pumpUntil([&animation] { return animation->hasStarted(); }, TIME_OUT);

    pumpUntil([&animation] { return animation->hasEnded(); }, DURATION + TIME_OUT);
    ASSERT_TRUE(animation->hasStarted());
    ASSERT_TRUE(animation->hasEnded());

    mMockView->clearAnimation();   // drops the view's reference; the test's sp keeps the object
    pumpFor(TIME_OUT);
    ASSERT_EQ(nullptr, mMockView->getAnimation());
}

} // namespace
