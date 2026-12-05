// Port of AOSP CTS LayoutAnimationTest (android-16, cross-checked against
// android-36 LayoutTransition.java) — the LayoutTransition surface: the
// getter/setter round trips (duration / per-type duration / interpolator /
// animator / startDelay / stagger), isRunning / isChangingLayout booleans,
// the listener list, and the two custom-appearing-animator runtime arms —
// plus AnimatorListenerAdapterTest (android-16) as the second suite below.
//
// The CTS class name predates the API it exercises: LayoutAnimationTest
// tests android.animation.LayoutTransition (the legacy per-container layout
// transition), NOT view.animation.LayoutAnimationController (which has its
// own suites under tests/view/animation).
//
// Adaptations:
//  - LayoutAnimationActivity scaffolding (a vertical container whose button1
//    click appends a new Button) is replaced by an attached LinearLayout
//    holding one Button; clickButton() performs the onClick body directly
//    (container->addView). The new button is inserted at index 0 so the
//    EXISTING child's bounds change on the following layout pass — the CTS
//    activity appends into a wrap-content container whose own bounds then
//    move, promoting the pending CHANGE_APPEARING animation; a fixed-height
//    port container needs a child shift for the same promotion.
//  - AOSP clickButton(): latch on startTransition + await(5s). The port
//    fires startTransition synchronously inside ViewGroup::addView, so a
//    pump covers the layout pass and the latch reduces to a counter assert.
//  - AOSP SystemClock.sleep(200) sampling -> pumpFor(200), bounded by a
//    deadline so a port that never fires endTransition cannot hang the run.
//  - Ownership divergence: the port's ~LayoutTransition DELETES a non-default
//    animator installed via setAnimator (AOSP leans on GC). The custom
//    appearing animators below are therefore never freed by the test.
//  - AnimatorListenerAdapterTest: the adapter callbacks take Animator& (a
//    reference cannot be null in the port's callback ABI), so AOSP's
//    "survives null args" reduces to invoking the adapter's UNSET noop
//    callbacks with a benign animator argument.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <guienvironment.h>
#include <core/app.h>
#include <core/systemclock.h>
#include <view/view.h>
#include <view/viewgroup.h>
#include <widget/linearlayout.h>
#include <widget/button.h>
#include <animation/animator.h>
#include <animation/valueanimator.h>
#include <animation/objectanimator.h>
#include <animation/propertyvaluesholder.h>
#include <animation/interpolators.h>
#include <animation/layouttransition.h>
#include <string>
#include <vector>

using namespace cdroid;

namespace {

// AOSP MyTransitionListener: records the last start/end transition arguments
// and stays "in transition" between the two calls.
struct RecordingTransitionListener {
    LayoutTransition::TransitionListener listener;
    int startCount = 0;
    int endCount = 0;
    ViewGroup* startContainer = nullptr;
    View* startView = nullptr;
    int startTransitionType = -1;
    ViewGroup* endContainer = nullptr;
    View* endView = nullptr;
    int endTransitionType = -1;
    bool mTransition = false;  // AOSP field name: true between start and end

    RecordingTransitionListener() {
        listener.startTransition = [this](LayoutTransition&, ViewGroup* container,
                View* view, int transitionType) {
            startCount++;
            startContainer = container;
            startView = view;
            startTransitionType = transitionType;
            mTransition = true;
        };
        listener.endTransition = [this](LayoutTransition&, ViewGroup* container,
                View* view, int transitionType) {
            endCount++;
            endContainer = container;
            endView = view;
            endTransitionType = transitionType;
            mTransition = false;
        };
    }
};

class LayoutTransitionCts : public testing::Test {
protected:
    void SetUp() override {
        // AOSP @Before: pin the duration scale at 1.
        mOldAnimationScale = ValueAnimator::getDurationScale();
        ValueAnimator::setDurationScale(1.f);
        // LayoutAnimationActivity: a vertical container with button1 in it.
        mView = new LinearLayout(&App::getInstance());
        mView->setOrientation(LinearLayout::VERTICAL);
        mView->setLayoutParams(new ViewGroup::LayoutParams(
                ViewGroup::LayoutParams::MATCH_PARENT, 240));
        GUIEnvironment::content()->addView(mView, 0);
        pumpFor(50);
        mButton = new Button(&App::getInstance());
        mButton->setText("Button:0");
        // LinearLayout's own LayoutParams type: feeding a bare
        // ViewGroup::LayoutParams makes addViewInner copy-convert it (AOSP
        // java:5297-5299; the port keeps the source caller-owned) and strands
        // the source object here — 24B leaked on every SetUp.
        mView->addView(mButton, new LinearLayout::LayoutParams(
                LinearLayout::LayoutParams::MATCH_PARENT, 40));
        pumpFor(50);
        mLayoutTransition = new LayoutTransition();
    }

    void TearDown() override {
        mLayoutTransition->cancel();
        pumpFor(150);
        // Detach the transition before freeing anything: the container's
        // destructor would otherwise delete it (ViewGroup owns mTransition).
        mView->setLayoutTransition(nullptr);
        GUIEnvironment::content()->removeView(mView);
        pumpFor(50);
        // Also frees any custom animator installed via setAnimator() (the
        // port's ~LayoutTransition deletes non-default animators).
        delete mLayoutTransition;
        for (TimeInterpolator* i : mInterpolators) delete i;
        mInterpolators.clear();
        delete mView;  // deletes the remaining child views
        // AOSP @After: restore the duration scale.
        ValueAnimator::setDurationScale(mOldAnimationScale);
        pumpFor(50);
    }

    AccelerateInterpolator* newAccelerateInterpolator() {
        auto* interpolator = new AccelerateInterpolator();
        mInterpolators.push_back(interpolator);
        return interpolator;
    }

    // AOSP setDefaultTransition: 5000ms + AccelerateInterpolator on APPEARING.
    void setDefaultTransition() {
        const int64_t duration = 5000;
        mView->setLayoutTransition(mLayoutTransition);
        mLayoutTransition->setDuration(duration);
        mLayoutTransition->setInterpolator(LayoutTransition::APPEARING,
                newAccelerateInterpolator());
    }

    // AOSP clickButton(): the activity button's onClick appends a Button to
    // the container; the latch awaits startTransition. See the header note
    // for the index-0 insert and the synchronous latch.
    Button* clickButton() {
        Button* newButton = new Button(&App::getInstance());
        newButton->setText("Button:" + std::to_string(++mCount));
        // Same as SetUp: the LinearLayout's own type, no stranded source.
        mView->addView(newButton, 0, new LinearLayout::LayoutParams(
                LinearLayout::LayoutParams::MATCH_PARENT, 40));
        pumpFor(100);
        mLastButton = newButton;
        return newButton;
    }

    LinearLayout* mView = nullptr;
    Button* mButton = nullptr;
    Button* mLastButton = nullptr;
    LayoutTransition* mLayoutTransition = nullptr;
    int mCount = 0;
    float mOldAnimationScale = 1.f;
    std::vector<TimeInterpolator*> mInterpolators;
};

// Port of testAddTransitionListener (getTransitionListeners is public per
// android-36 LayoutTransition.java:1459).
TEST_F(LayoutTransitionCts, AddTransitionListener) {
    RecordingTransitionListener listener;
    // AOSP assertNull(getTransitionListeners()); the port's list is a vector,
    // so "null" maps to empty.
    EXPECT_TRUE(mLayoutTransition->getTransitionListeners().empty());
    mLayoutTransition->addTransitionListener(listener.listener);

    const std::vector<LayoutTransition::TransitionListener>&
            layoutTransitionList = mLayoutTransition->getTransitionListeners();
    ASSERT_EQ(1u, layoutTransitionList.size());
    // AOSP assertEquals(listener, actualListener): EventSet copies share the
    // identity token, so the stored entry IS the listener that was added.
    EXPECT_TRUE(layoutTransitionList[0] == listener.listener);
}

// Port of testIsRunning.
TEST_F(LayoutTransitionCts, IsRunning) {
    setDefaultTransition();
    EXPECT_FALSE(mLayoutTransition->isRunning());
    clickButton();
    EXPECT_TRUE(mLayoutTransition->isRunning());
}

// Port of testIsChangingLayout.
TEST_F(LayoutTransitionCts, IsChangingLayout) {
    const int64_t duration = 5000;
    mView->setLayoutTransition(mLayoutTransition);
    mLayoutTransition->setDuration(duration);
    mLayoutTransition->setInterpolator(LayoutTransition::CHANGE_APPEARING,
            newAccelerateInterpolator());

    EXPECT_FALSE(mLayoutTransition->isChangingLayout());
    clickButton();
    EXPECT_TRUE(mLayoutTransition->isChangingLayout());
}

// Port of testSetDuration — setDuration(long) applies to all four types.
TEST_F(LayoutTransitionCts, SetDuration) {
    const int64_t duration = 1000;
    mLayoutTransition->setDuration(duration);

    EXPECT_EQ(duration, mLayoutTransition->getDuration(LayoutTransition::APPEARING));
    EXPECT_EQ(duration, mLayoutTransition->getDuration(LayoutTransition::CHANGE_APPEARING));
    EXPECT_EQ(duration, mLayoutTransition->getDuration(LayoutTransition::CHANGE_DISAPPEARING));
    EXPECT_EQ(duration, mLayoutTransition->getDuration(LayoutTransition::DISAPPEARING));
}

// Port of testSetDurationForTransitionType.
TEST_F(LayoutTransitionCts, SetDurationForTransitionType) {
    const int64_t duration = 1000;
    mLayoutTransition->setDuration(LayoutTransition::APPEARING, duration);
    EXPECT_EQ(duration, mLayoutTransition->getDuration(LayoutTransition::APPEARING));
}

// Port of testSetInterpolator — same instance round-trips.
TEST_F(LayoutTransitionCts, SetInterpolator) {
    AccelerateInterpolator* interpolator = newAccelerateInterpolator();
    mLayoutTransition->setInterpolator(LayoutTransition::APPEARING, interpolator);
    EXPECT_EQ(interpolator, mLayoutTransition->getInterpolator(LayoutTransition::APPEARING));
}

// Port of testSetAnimator — same instance round-trips. Ownership: the port's
// ~LayoutTransition deletes this animator (see the header note).
TEST_F(LayoutTransitionCts, SetAnimator) {
    const float startAlpha = 0.0f;
    const float endAlpha = 0.5f;
    PropertyValuesHolder* pvhAlpha = PropertyValuesHolder::ofFloat(
            "alpha", std::vector<float>{startAlpha, endAlpha});
    ObjectAnimator* appearingAnimator = ObjectAnimator::ofPropertyValuesHolder(
            nullptr, std::vector<PropertyValuesHolder*>{pvhAlpha});
    appearingAnimator->setInterpolator(newAccelerateInterpolator());
    mLayoutTransition->setAnimator(LayoutTransition::APPEARING, appearingAnimator);
    EXPECT_EQ(appearingAnimator, mLayoutTransition->getAnimator(LayoutTransition::APPEARING));
}

// Port of testAnimationWithAnimator — the custom appearing animator drives
// the added button's alpha 0 -> 0.5 monotonically while the transition runs.
TEST_F(LayoutTransitionCts, AnimationWithAnimator) {
    const int64_t duration = 2000;
    const float startAlpha = 0.0f;
    const float endAlpha = 0.5f;

    RecordingTransitionListener listener;
    mLayoutTransition->addTransitionListener(listener.listener);
    mLayoutTransition->setAnimateParentHierarchy(false);
    mView->setLayoutTransition(mLayoutTransition);
    mLayoutTransition->setDuration(duration);

    PropertyValuesHolder* pvhAlpha = PropertyValuesHolder::ofFloat(
            "alpha", std::vector<float>{startAlpha, endAlpha});
    ObjectAnimator* appearingAnimator = ObjectAnimator::ofPropertyValuesHolder(
            nullptr, std::vector<PropertyValuesHolder*>{pvhAlpha});
    appearingAnimator->setInterpolator(newAccelerateInterpolator());
    mLayoutTransition->setAnimator(LayoutTransition::APPEARING, appearingAnimator);

    std::vector<float> alphaList;
    clickButton();
    // AOSP clickButton(): startLatch.await(5, SECONDS) — the port fires
    // startTransition synchronously inside addView.
    ASSERT_GT(listener.startCount, 0);
    // AOSP: while (listener.mTransition) { sample alpha; sleep(200); } — the
    // deadline bounds a port that never fires endTransition.
    const int64_t deadline = SystemClock::uptimeMillis() + duration * 3;
    while (listener.mTransition && SystemClock::uptimeMillis() < deadline) {
        const float alpha = mLastButton->getAlpha();
        alphaList.push_back(alpha);
        pumpFor(200);
    }
    float lastValue = 0.0f;
    for (float alphaValue : alphaList) {
        EXPECT_GE(alphaValue, lastValue);
        EXPECT_GE(alphaValue, startAlpha);
        EXPECT_LE(alphaValue, endAlpha);
        lastValue = alphaValue;
    }
}

// Port of testStartDelay.
TEST_F(LayoutTransitionCts, StartDelay) {
    const int64_t delay = 100;
    const int transitionType = LayoutTransition::APPEARING;
    mLayoutTransition->setStartDelay(transitionType, delay);
    EXPECT_EQ(delay, mLayoutTransition->getStartDelay(transitionType));
}

// Port of testSetStagger.
TEST_F(LayoutTransitionCts, SetStagger) {
    const int64_t duration = 100;
    const int transitionType = LayoutTransition::CHANGE_APPEARING;
    mLayoutTransition->setStagger(transitionType, duration);
    EXPECT_EQ(duration, mLayoutTransition->getStagger(transitionType));
}

// ---- AnimatorListenerAdapterTest ----

// AOSP MyAdapter: an empty AnimatorListenerAdapter subclass.
class MyAdapter : public AnimatorListenerAdapter {};

class AnimatorListenerAdapterCts : public testing::Test {};

// Port of testNullOk — AnimatorListenerAdapter has a noop implementation of
// the AnimatorListener interface; it should do nothing. Adapted: the port's
// callbacks take Animator& (references cannot be null), so "null args"
// becomes "unset noop callbacks + a benign animator argument".
TEST_F(AnimatorListenerAdapterCts, NullOk) {
    MyAdapter adapter;
    ValueAnimator* anim = ValueAnimator::ofFloat(std::vector<float>{0.f, 1.f});
    adapter.onAnimationStart(*anim, false);
    adapter.onAnimationEnd(*anim, false);
    adapter.onAnimationRepeat(*anim);
    adapter.onAnimationCancel(*anim);
    adapter.onAnimationPause(*anim);
    adapter.onAnimationResume(*anim);
    delete anim;
}

}  // namespace
