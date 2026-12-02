// Port of AOSP CTS LayoutAnimationControllerTest, GridLayoutAnimationControllerTest
// and GridLayoutAnimationController_AnimationParametersTest
// (cts/tests/tests/view/src/android/view/animation/cts/*.java, android-16.0.0_r4).
//
// Adaptations (each leg affected carries a note at the call site):
//  - AnimationTestUtils.assertRunController(view, controller, duration) slept
//    duration+1000ms on wall clock because isDone() is unreliable (CTS issue
//    1799434). Here the shared stage is pumped until the first drawn frame has
//    bound and started every child animation (View::applyLegacyAnimation pins
//    each clone's start time to the frame's drawing time), then a couple more
//    frames run. All sampling is startTime-relative, so this is the
//    deterministic equivalent of the blind sleep.
//  - GridLayoutAnimationController run arms (the CTS drives a real 3x3
//    GridView): the port's GridView does NOT override
//    attachLayoutAnimationParameters, so a real run would C-cast the base
//    AnimationParameters and read uninitialized column/row/rowsCount/
//    columnsCount (UB). Those arms assert the same arithmetic through
//    hand-set GridLayoutAnimationController.AnimationParameters (exactly what
//    AOSP GridView.java:1148-1172 fills for the CTS 3x3 grid) +
//    controller.getAnimationForView(child), which produces the same per-child
//    clones the bound run would produce.
//  - GridLayoutAnimationController's Animation ctors leave mDirection and
//    mDirectionPriority uninitialized (AOSP Java field default is 0); the
//    tests pin the Java defaults explicitly.
//  - CTS hands the SAME Animation instance to several controllers; the port's
//    controllers own their animation, so each construction gets a fresh
//    AnimationUtils::loadAnimation.
//  - Interpolators passed to setInterpolator stay caller-owned in the port
//    (borrow contract) — the CTS "new DecelerateInterpolator" lives on the
//    stack here instead.
//  - MyLayoutAnimationController / MyGridLayoutAnimationController expose the
//    protected getDelayForView / getTransformedIndex (port convention).
#include <gtest/gtest.h>
#include <guienvironment.h>
#include <animation/animation.h>
#include <animation/transformation.h>
#include <animation/animationutils.h>
#include <animation/layoutanimationcontroller.h>
#include <animation/gridlayoutanimationcontroller.h>
#include <animation/interpolators.h>
#include <animation/scaleanimation.h>
#include <view/viewgroup.h>
#include <widget/abslistview.h>
#include <widget/listview.h>
#include <widget/textview.h>
#include <widget/adapter.h>
#include <widget/internal_R.h>   // framework R::anim::accelerate_interpolator
#include "R.h"

#include <vector>

using namespace cdroid;

namespace {

/** Duration defined in layout_anim_controller_animation.xml is 1000 */
constexpr int DURATION = 1000;
constexpr float DELTA = 0.1f;
const int INDEX_OF_CHILD1 = 0;
const int INDEX_OF_CHILD2 = 1;
const int INDEX_OF_CHILD3 = 2;
/** Default delay of LayoutAnimationController */
constexpr float DEFAULT_DELAY = 0.5f;
/** Default max duration of the three ListView children */
constexpr int64_t DEFAULT_MAX_DURATION = 2000;
/** AnimationTestUtils.TIMEOUT_DELTA when waiting, in case the system is sluggish */
constexpr int TIMEOUT_DELTA = 1000;

// LayoutAnimCtsActivity's ArrayAdapter<String> over {"Android", "CTS", "Test"}.
// The view borrows the adapter (test-owned), per the AdapterView suite idiom.
class StringAdapter : public BaseAdapter {
    std::vector<std::string> mItems;
public:
    explicit StringAdapter(std::vector<std::string> items) : mItems(std::move(items)) {}
    int getCount() const override { return (int)mItems.size(); }
    void* getItem(int position) const override {
        return const_cast<void*>(static_cast<const void*>(&mItems[position]));
    }
    long getItemId(int position) const override { return position; }
    bool hasStableIds() const override { return true; }
    View* getView(int position, View* convertView, ViewGroup* parent) override {
        TextView* tv = dynamic_cast<TextView*>(convertView);
        if (!tv) {
            tv = new TextView(parent->getContext());
            tv->setMinHeight(40);
        }
        tv->setText(mItems.at(position));
        return tv;
    }
};

// CTS MyLayoutAnimationController: exposes the protected hooks.
class MyLayoutAnimationController : public LayoutAnimationController {
public:
    explicit MyLayoutAnimationController(Animation* animation) : LayoutAnimationController(animation) {}
    int64_t getDelayForViewPublic(View* view) { return getDelayForView(view); }
    int getTransformedIndexPublic(const AnimationParameters* params) {
        return getTransformedIndex(params);
    }
};

// CTS MyGridLayoutAnimationController: exposes the protected hook.
class MyGridLayoutAnimationController : public GridLayoutAnimationController {
public:
    using GridLayoutAnimationController::GridLayoutAnimationController;
    int64_t getDelayForViewPublic(View* view) { return getDelayForView(view); }
};

void assertIsRunningAnimation(float alpha) {
    EXPECT_GT(alpha, 0.0f);
    EXPECT_LT(alpha, 1.0f);
}

// CTS LayoutAnimationControllerTest.assertAnimation: alpha deltas of an
// accelerate / decelerate animation must be monotonic over quarters of the run.
void assertAnimation(Animation* animation, bool isAccelerate, int64_t duration) {
    Transformation transformation;
    const int64_t baseTime = animation->getStartTime() + animation->getStartOffset();
    animation->getTransformation(baseTime, transformation);
    const int64_t step = duration / 4;
    const float alpha1 = transformation.getAlpha();
    animation->getTransformation(baseTime + step * 1, transformation);
    const float alpha2 = transformation.getAlpha();
    animation->getTransformation(baseTime + step * 2, transformation);
    const float alpha3 = transformation.getAlpha();
    animation->getTransformation(baseTime + step * 3, transformation);
    const float alpha4 = transformation.getAlpha();
    animation->getTransformation(baseTime + step * 4, transformation);
    const float alpha5 = transformation.getAlpha();

    // check accelerating / decelerating delta alpha
    const float delta1 = alpha2 - alpha1;
    const float delta2 = alpha3 - alpha2;
    const float delta3 = alpha4 - alpha3;
    const float delta4 = alpha5 - alpha4;
    if (isAccelerate) {
        EXPECT_LT(delta1, delta2);
        EXPECT_LT(delta2, delta3);
        EXPECT_LT(delta3, delta4);
    } else {
        EXPECT_GT(delta1, delta2);
        EXPECT_GT(delta2, delta3);
        EXPECT_GT(delta3, delta4);
    }
}

// CTS GridLayoutAnimationControllerTest.assertChildrenDelay: three children
// whose delays step by 1500ms (delay 1.5f x 1000ms duration).
void assertChildrenDelay(Animation* child1, Animation* child2, Animation* child3) {
    const int64_t startTime = child1->getStartTime();
    const int64_t offsetTime1 = child1->getStartOffset();
    const int64_t offsetTime2 = child2->getStartOffset();
    const int64_t offsetTime3 = child3->getStartOffset();
    EXPECT_EQ(0, offsetTime1);
    EXPECT_EQ(1500, offsetTime2);
    EXPECT_EQ(3000, offsetTime3);

    Transformation transformation1, transformation2, transformation3;

    // child1 has started animation, child2 and child3 haven't started
    child1->getTransformation(startTime + 500, transformation1);
    child2->getTransformation(startTime + 500, transformation2);
    child3->getTransformation(startTime + 500, transformation3);
    assertIsRunningAnimation(transformation1.getAlpha());
    EXPECT_NEAR(0.0f, transformation2.getAlpha(), DELTA);
    EXPECT_NEAR(0.0f, transformation3.getAlpha(), DELTA);

    // child1 has finished, child2 and child3 haven't started
    child1->getTransformation(startTime + 1200, transformation1);
    child2->getTransformation(startTime + 1200, transformation2);
    child3->getTransformation(startTime + 1200, transformation3);
    EXPECT_NEAR(1.0f, transformation1.getAlpha(), DELTA);
    EXPECT_NEAR(0.0f, transformation2.getAlpha(), DELTA);
    EXPECT_NEAR(0.0f, transformation3.getAlpha(), DELTA);

    // child1 has finished, child2 has started animation, child3 hasn't started.
    child1->getTransformation(startTime + 2000, transformation1);
    child2->getTransformation(startTime + 2000, transformation2);
    child3->getTransformation(startTime + 2000, transformation3);
    EXPECT_NEAR(1.0f, transformation1.getAlpha(), DELTA);
    assertIsRunningAnimation(transformation2.getAlpha());
    EXPECT_NEAR(0.0f, transformation3.getAlpha(), DELTA);

    // child1 and child2 have finished, child3 hasn't started
    child1->getTransformation(startTime + 2700, transformation1);
    child2->getTransformation(startTime + 2700, transformation2);
    child3->getTransformation(startTime + 2700, transformation3);
    EXPECT_NEAR(1.0f, transformation1.getAlpha(), DELTA);
    EXPECT_NEAR(1.0f, transformation2.getAlpha(), DELTA);
    EXPECT_NEAR(0.0f, transformation3.getAlpha(), DELTA);

    // child1 and child2 have finished, child3 has started animation
    child1->getTransformation(startTime + 3500, transformation1);
    child2->getTransformation(startTime + 3500, transformation2);
    child3->getTransformation(startTime + 3500, transformation3);
    assertIsRunningAnimation(transformation3.getAlpha());
}

// ===========================================================================
// LayoutAnimationControllerTest — run arms drive a real ListView (the CTS
// activity's 3-item list) on the shared stage.
// ===========================================================================
class LayoutAnimationControllerCts : public testing::Test {
protected:
    static constexpr int CHILD_COUNT = 3;

    ListView* mListView = nullptr;
    Adapter* mActiveAdapter = nullptr;              // test-owned; the view borrows it
    LayoutAnimationController* mController = nullptr;  // test-owned until installed

    void SetUp() override {
        App& app = App::getInstance();
        mListView = new ListView(&app);
        mActiveAdapter = new StringAdapter({"Android", "CTS", "Test"});
        mListView->setAdapter(mActiveAdapter);
        mController = new LayoutAnimationController(
                AnimationUtils::loadAnimation(&app, gui_test::R::anim::layout_anim_controller_animation),
                DEFAULT_DELAY);
        GUIEnvironment::content()->addView(mListView, 0, new FrameLayout::LayoutParams(
                ViewGroup::LayoutParams::MATCH_PARENT, 240));
        pumpFor(150);   // initial fill: 3 children laid out
    }

    void TearDown() override {
        // The view owns (and deletes) the controller once installed.
        const bool installed = (mListView->getLayoutAnimation() == mController);
        GUIEnvironment::content()->removeView(mListView);
        delete mListView;
        if (!installed) delete mController;
        delete mActiveAdapter;
        pumpFor(50);
    }

    // AnimationTestUtils.assertRunController: setLayoutAnimation + requestLayout
    // (the CTS then slept duration + TIMEOUT_DELTA). Here: pump until the first
    // drawn frame has bound and started every child's animation — sampling is
    // startTime-relative so this is the deterministic equivalent.
    bool assertRunController(LayoutAnimationController* controller, int64_t duration) {
        mListView->setLayoutAnimation(controller);
        mListView->requestLayout();
        auto allStarted = [&] {
            if (mListView->getChildCount() < CHILD_COUNT) return false;
            for (int i = 0; i < CHILD_COUNT; i++) {
                Animation* a = mListView->getChildAt(i)->getAnimation();
                if (a == nullptr || !a->hasStarted()) return false;
            }
            return true;
        };
        pumpUntil(allStarted, (int)(duration + TIMEOUT_DELTA));
        pumpFor(50);   // a couple more frames through dispatchDraw
        return allStarted();
    }

    Animation* childAnimation(int index) {
        Animation* a = mListView->getChildAt(index)->getAnimation();
        EXPECT_NE(nullptr, a) << "child " << index << " has no bound animation";
        return a;
    }
};

// CTS testAccessOrder: normal and reverse orders stagger the three children by
// delay*duration and the alphas sample accordingly.
TEST_F(LayoutAnimationControllerCts, AccessOrder) {
    mController->setOrder(LayoutAnimationController::ORDER_NORMAL);
    EXPECT_EQ(LayoutAnimationController::ORDER_NORMAL, mController->getOrder());
    ASSERT_TRUE(assertRunController(mController, DEFAULT_MAX_DURATION));

    Animation* childAnimation1 = childAnimation(INDEX_OF_CHILD1);
    Animation* childAnimation2 = childAnimation(INDEX_OF_CHILD2);
    Animation* childAnimation3 = childAnimation(INDEX_OF_CHILD3);
    ASSERT_NE(nullptr, childAnimation1);

    // Test normal order
    const int64_t startTime = childAnimation1->getStartTime();
    EXPECT_EQ(0, childAnimation1->getStartOffset());
    EXPECT_EQ(500, childAnimation2->getStartOffset());
    EXPECT_EQ(1000, childAnimation3->getStartOffset());

    Transformation transformation1, transformation2, transformation3;

    // child1 has started animation, child2 and child3 haven't started
    childAnimation1->getTransformation(startTime + 500, transformation1);
    childAnimation2->getTransformation(startTime + 500, transformation2);
    childAnimation3->getTransformation(startTime + 500, transformation3);
    assertIsRunningAnimation(transformation1.getAlpha());
    EXPECT_NEAR(0.0f, transformation2.getAlpha(), DELTA);
    EXPECT_NEAR(0.0f, transformation3.getAlpha(), DELTA);

    // child2 has started animation, child1 has finished and child3 hasn't started
    childAnimation1->getTransformation(startTime + 1000, transformation1);
    childAnimation2->getTransformation(startTime + 1000, transformation2);
    childAnimation3->getTransformation(startTime + 1000, transformation3);
    EXPECT_NEAR(1.0f, transformation1.getAlpha(), DELTA);
    assertIsRunningAnimation(transformation2.getAlpha());
    EXPECT_NEAR(0.0f, transformation3.getAlpha(), DELTA);

    // child3 has started animation, child1, child2 have finished
    childAnimation1->getTransformation(startTime + 1500, transformation1);
    childAnimation2->getTransformation(startTime + 1500, transformation2);
    childAnimation3->getTransformation(startTime + 1500, transformation3);
    EXPECT_NEAR(1.0f, transformation1.getAlpha(), DELTA);
    EXPECT_NEAR(1.0f, transformation2.getAlpha(), DELTA);
    assertIsRunningAnimation(transformation3.getAlpha());

    // Test reverse order
    mController->setOrder(LayoutAnimationController::ORDER_REVERSE);
    EXPECT_EQ(LayoutAnimationController::ORDER_REVERSE, mController->getOrder());
    ASSERT_TRUE(assertRunController(mController, DEFAULT_MAX_DURATION));

    transformation1 = Transformation();
    transformation2 = Transformation();
    transformation3 = Transformation();
    childAnimation1 = childAnimation(INDEX_OF_CHILD1);
    childAnimation2 = childAnimation(INDEX_OF_CHILD2);
    childAnimation3 = childAnimation(INDEX_OF_CHILD3);
    const int64_t reverseStartTime = childAnimation1->getStartTime();
    EXPECT_EQ(1000, childAnimation1->getStartOffset());
    EXPECT_EQ(500, childAnimation2->getStartOffset());
    EXPECT_EQ(0, childAnimation3->getStartOffset());

    // child3 has started animation, child1 and child2 haven't started
    childAnimation1->getTransformation(reverseStartTime + 500, transformation1);
    childAnimation2->getTransformation(reverseStartTime + 500, transformation2);
    childAnimation3->getTransformation(reverseStartTime + 500, transformation3);
    EXPECT_NEAR(0.0f, transformation1.getAlpha(), DELTA);
    EXPECT_NEAR(0.0f, transformation2.getAlpha(), DELTA);
    assertIsRunningAnimation(transformation3.getAlpha());

    // child2 has started animation, child3 has finished and child1 hasn't started
    childAnimation1->getTransformation(reverseStartTime + 1000, transformation1);
    childAnimation2->getTransformation(reverseStartTime + 1000, transformation2);
    childAnimation3->getTransformation(reverseStartTime + 1000, transformation3);
    EXPECT_NEAR(0.0f, transformation1.getAlpha(), DELTA);
    assertIsRunningAnimation(transformation2.getAlpha());
    EXPECT_NEAR(1.0f, transformation3.getAlpha(), DELTA);

    // child1 has started animation, child2 and child3 have finished
    childAnimation1->getTransformation(reverseStartTime + 1500, transformation1);
    childAnimation2->getTransformation(reverseStartTime + 1500, transformation2);
    childAnimation3->getTransformation(reverseStartTime + 1500, transformation3);
    assertIsRunningAnimation(transformation1.getAlpha());
    EXPECT_NEAR(1.0f, transformation2.getAlpha(), DELTA);
    EXPECT_NEAR(1.0f, transformation3.getAlpha(), DELTA);
}

// CTS testAccessDelay: child animation delay = child index * delay * duration.
TEST_F(LayoutAnimationControllerCts, AccessDelay) {
    mController->setOrder(LayoutAnimationController::ORDER_NORMAL);
    const float delay = 1.5f;
    mController->setDelay(delay);
    EXPECT_FLOAT_EQ(delay, mController->getDelay());
    const int64_t maxDuration = (int64_t)(delay * INDEX_OF_CHILD3 * DURATION + DURATION);
    ASSERT_TRUE(assertRunController(mController, maxDuration));

    Animation* childAnimation1 = childAnimation(INDEX_OF_CHILD1);
    Animation* childAnimation2 = childAnimation(INDEX_OF_CHILD2);
    Animation* childAnimation3 = childAnimation(INDEX_OF_CHILD3);
    ASSERT_NE(nullptr, childAnimation1);

    const int64_t startTime = childAnimation1->getStartTime();
    const int64_t offsetTime1 = childAnimation1->getStartOffset();
    const int64_t offsetTime2 = childAnimation2->getStartOffset();
    const int64_t offsetTime3 = childAnimation3->getStartOffset();
    // child animation delay = child index * delay * animation duration
    EXPECT_EQ(0, offsetTime1);
    EXPECT_EQ(1500, offsetTime2);
    EXPECT_EQ(3000, offsetTime3);

    Transformation transformation1, transformation2, transformation3;

    // child1 has started animation, child2 and child3 haven't started
    childAnimation1->getTransformation(startTime + 500, transformation1);
    childAnimation2->getTransformation(startTime + 500, transformation2);
    childAnimation3->getTransformation(startTime + 500, transformation3);
    assertIsRunningAnimation(transformation1.getAlpha());
    EXPECT_NEAR(0.0f, transformation2.getAlpha(), DELTA);
    EXPECT_NEAR(0.0f, transformation3.getAlpha(), DELTA);

    // child1 has finished, child2 and child3 haven't started
    childAnimation1->getTransformation(startTime + 1200, transformation1);
    childAnimation2->getTransformation(startTime + 1200, transformation2);
    childAnimation3->getTransformation(startTime + 1200, transformation3);
    EXPECT_NEAR(1.0f, transformation1.getAlpha(), DELTA);
    EXPECT_NEAR(0.0f, transformation2.getAlpha(), DELTA);
    EXPECT_NEAR(0.0f, transformation3.getAlpha(), DELTA);

    // child1 has finished, child2 has started animation, child3 hasn't started.
    childAnimation1->getTransformation(startTime + 2000, transformation1);
    childAnimation2->getTransformation(startTime + 2000, transformation2);
    childAnimation3->getTransformation(startTime + 2000, transformation3);
    EXPECT_NEAR(1.0f, transformation1.getAlpha(), DELTA);
    assertIsRunningAnimation(transformation2.getAlpha());
    EXPECT_NEAR(0.0f, transformation3.getAlpha(), DELTA);

    // child1 and child2 have finished, child3 hasn't started
    childAnimation1->getTransformation(startTime + 2700, transformation1);
    childAnimation2->getTransformation(startTime + 2700, transformation2);
    childAnimation3->getTransformation(startTime + 2700, transformation3);
    EXPECT_NEAR(1.0f, transformation1.getAlpha(), DELTA);
    EXPECT_NEAR(1.0f, transformation2.getAlpha(), DELTA);
    EXPECT_NEAR(0.0f, transformation3.getAlpha(), DELTA);

    // child1 and child2 have finished, child3 has started animation
    childAnimation1->getTransformation(startTime + 3500, transformation1);
    childAnimation2->getTransformation(startTime + 3500, transformation2);
    childAnimation3->getTransformation(startTime + 3500, transformation3);
    assertIsRunningAnimation(transformation3.getAlpha());
}

// CTS testAccessAnimation: setAnimation replaces the child animation (and its
// interpolator: decelerating then accelerating alpha deltas).
TEST_F(LayoutAnimationControllerCts, AccessAnimation) {
    App& app = App::getInstance();
    Animation* animation = AnimationUtils::loadAnimation(&app, gui_test::R::anim::decelerate_alpha);
    animation->setFillAfter(true);
    // duration defined in decelerate_alpha.xml is 2000
    const int64_t duration = 2000;
    mController->setAnimation(animation);   // the controller takes ownership
    EXPECT_EQ(animation, mController->getAnimation());
    const int64_t maxDuration = (int64_t)(DEFAULT_DELAY * INDEX_OF_CHILD3 * duration + duration);
    ASSERT_TRUE(assertRunController(mController, maxDuration));

    Animation* childAnimation1 = childAnimation(INDEX_OF_CHILD1);
    Animation* childAnimation2 = childAnimation(INDEX_OF_CHILD2);
    Animation* childAnimation3 = childAnimation(INDEX_OF_CHILD3);
    ASSERT_NE(nullptr, childAnimation1);
    assertAnimation(childAnimation1, false, duration);
    assertAnimation(childAnimation2, false, duration);
    assertAnimation(childAnimation3, false, duration);

    mController->setAnimation(&app, gui_test::R::anim::layout_anim_controller_animation);
    Animation* actualAnimation = mController->getAnimation();
    EXPECT_EQ((int64_t)DURATION, actualAnimation->getDuration());
    EXPECT_NE(nullptr, dynamic_cast<const AccelerateInterpolator*>(actualAnimation->getInterpolator()));
    ASSERT_TRUE(assertRunController(mController, DEFAULT_MAX_DURATION));

    childAnimation1 = childAnimation(INDEX_OF_CHILD1);
    childAnimation2 = childAnimation(INDEX_OF_CHILD2);
    childAnimation3 = childAnimation(INDEX_OF_CHILD3);
    ASSERT_NE(nullptr, childAnimation1);
    assertAnimation(childAnimation1, true, DURATION);
    assertAnimation(childAnimation2, true, DURATION);
    assertAnimation(childAnimation3, true, DURATION);
}

// CTS testAccessInterpolator: a decelerating interpolator front-loads the
// stagger, an accelerating one back-loads it. The port borrows interpolators —
// the CTS "new DecelerateInterpolator(1.0f)" lives on the stack here.
TEST_F(LayoutAnimationControllerCts, AccessInterpolator) {
    App& app = App::getInstance();
    DecelerateInterpolator decelerate(1.0f);
    mController->setInterpolator(&decelerate);
    EXPECT_EQ(static_cast<const Interpolator*>(&decelerate), mController->getInterpolator());
    ASSERT_TRUE(assertRunController(mController, DEFAULT_MAX_DURATION));

    Animation* childAnimation1 = childAnimation(INDEX_OF_CHILD1);
    Animation* childAnimation2 = childAnimation(INDEX_OF_CHILD2);
    Animation* childAnimation3 = childAnimation(INDEX_OF_CHILD3);
    ASSERT_NE(nullptr, childAnimation1);

    int64_t delta1 = childAnimation2->getStartOffset() - childAnimation1->getStartOffset();
    int64_t delta2 = childAnimation3->getStartOffset() - childAnimation2->getStartOffset();
    EXPECT_LT(delta2, delta1);

    // CTS android.R.anim.accelerate_interpolator — the framework resource id.
    mController->setInterpolator(&app, internal::R::anim::accelerate_interpolator);
    EXPECT_NE(nullptr, dynamic_cast<const AccelerateInterpolator*>(mController->getInterpolator()));
    ASSERT_TRUE(assertRunController(mController, DEFAULT_MAX_DURATION));

    childAnimation1 = childAnimation(INDEX_OF_CHILD1);
    childAnimation2 = childAnimation(INDEX_OF_CHILD2);
    childAnimation3 = childAnimation(INDEX_OF_CHILD3);
    ASSERT_NE(nullptr, childAnimation1);

    delta1 = childAnimation2->getStartOffset() - childAnimation1->getStartOffset();
    delta2 = childAnimation3->getStartOffset() - childAnimation2->getStartOffset();
    EXPECT_GT(delta2, delta1);
}

// CTS testConstructor: XML AttributeSet form, (animation, delay) form, and the
// animation-only form defaulting the delay to 0.5f. The port's controllers own
// their animation, so each construction loads a fresh instance.
TEST_F(LayoutAnimationControllerCts, Constructor) {
    App& app = App::getInstance();
    auto parser = app.getResources().getAnimation(gui_test::R::anim::accelerate_decelerate_alpha);
    const AttributeSet& attrs = *parser;
    {
        LayoutAnimationController fromXml(&app, attrs);
    }
    {
        LayoutAnimationController withDelay(
                AnimationUtils::loadAnimation(&app, gui_test::R::anim::layout_anim_controller_animation),
                DEFAULT_DELAY);
        LayoutAnimationController defaultDelay(
                AnimationUtils::loadAnimation(&app, gui_test::R::anim::layout_anim_controller_animation));
        EXPECT_FLOAT_EQ(DEFAULT_DELAY, defaultDelay.getDelay());
    }
}

// CTS testGetDelayForView: hand-set AnimationParameters on the three children,
// run the controller, then the exposed protected hook returns
// transformedIndex * delay * duration.
TEST_F(LayoutAnimationControllerCts, GetDelayForView) {
    App& app = App::getInstance();
    MyLayoutAnimationController* controller = new MyLayoutAnimationController(
            AnimationUtils::loadAnimation(&app, gui_test::R::anim::decelerate_alpha));
    controller->getAnimation()->setFillAfter(true);

    // each child's animationParams (index = list position, count = 3)
    for (int index = 0; index < CHILD_COUNT; index++) {
        auto* animationParams = new LayoutAnimationController::AnimationParameters();
        animationParams->index = index;
        animationParams->count = CHILD_COUNT;
        auto* layoutParams = new AbsListView::LayoutParams(
                ViewGroup::LayoutParams::MATCH_PARENT, ViewGroup::LayoutParams::MATCH_PARENT);
        layoutParams->layoutAnimationParameters = animationParams;
        mListView->getChildAt(index)->setLayoutParams(layoutParams);
    }

    ASSERT_TRUE(assertRunController(controller, DEFAULT_MAX_DURATION));

    EXPECT_EQ(0, controller->getDelayForViewPublic(mListView->getChildAt(INDEX_OF_CHILD1)));
    EXPECT_EQ(1000, controller->getDelayForViewPublic(mListView->getChildAt(INDEX_OF_CHILD2)));
    EXPECT_EQ(2000, controller->getDelayForViewPublic(mListView->getChildAt(INDEX_OF_CHILD3)));
    // the controller was installed on the list: the list now owns it
}

// CTS testGetTransformedIndex: identity under ORDER_NORMAL,
// count-1-index under ORDER_REVERSE.
TEST_F(LayoutAnimationControllerCts, GetTransformedIndex) {
    App& app = App::getInstance();
    MyLayoutAnimationController controller(
            AnimationUtils::loadAnimation(&app, gui_test::R::anim::decelerate_alpha));
    controller.getAnimation()->setFillAfter(true);
    LayoutAnimationController::AnimationParameters animationParams;
    animationParams.count = 3;

    // Test getTransformedIndex in ORDER_NORMAL condition, child1_index == 0,
    // child2_index == 1, child3_index == 2
    animationParams.index = 0;
    EXPECT_EQ(0, controller.getTransformedIndexPublic(&animationParams));
    animationParams.index = 1;
    EXPECT_EQ(1, controller.getTransformedIndexPublic(&animationParams));
    animationParams.index = 2;
    EXPECT_EQ(2, controller.getTransformedIndexPublic(&animationParams));
    // Test getTransformedIndex in ORDER_REVERSE condition, child1_index == 2,
    // child2_index == 1, child3_index == 0
    controller.setOrder(LayoutAnimationController::ORDER_REVERSE);
    animationParams.index = 0;
    EXPECT_EQ(2, controller.getTransformedIndexPublic(&animationParams));
    animationParams.index = 1;
    EXPECT_EQ(1, controller.getTransformedIndexPublic(&animationParams));
    animationParams.index = 2;
    EXPECT_EQ(0, controller.getTransformedIndexPublic(&animationParams));
}

// CTS testStart: start() re-arms the animation to START_ON_FIRST_FRAME.
TEST_F(LayoutAnimationControllerCts, Start) {
    Animation* animation = new ScaleAnimation(0.0f, 10.0f, 0.0f, 20.0f);
    animation->setStartTime(500);
    LayoutAnimationController controller(animation);

    EXPECT_NE((int64_t)Animation::START_ON_FIRST_FRAME, controller.getAnimation()->getStartTime());

    controller.start();
    EXPECT_EQ((int64_t)Animation::START_ON_FIRST_FRAME, controller.getAnimation()->getStartTime());
}

// CTS testIsDone: after the run has completed the controller is done. The CTS
// slept duration + TIMEOUT_DELTA inside assertRunController — kept here since
// isDone() reads the wall clock.
TEST_F(LayoutAnimationControllerCts, IsDone) {
    ASSERT_TRUE(assertRunController(mController, DEFAULT_MAX_DURATION));
    pumpFor((int)(DEFAULT_MAX_DURATION + TIMEOUT_DELTA));
    EXPECT_TRUE(mController->isDone());
}

// CTS testGetAnimationForView: the children carry the set animation
// (decelerating, 2000ms) staggered by 1000ms steps.
TEST_F(LayoutAnimationControllerCts, GetAnimationForView) {
    App& app = App::getInstance();
    Animation* animation = AnimationUtils::loadAnimation(&app, gui_test::R::anim::decelerate_alpha);
    animation->setFillAfter(true);
    mController->setAnimation(animation);
    ASSERT_TRUE(assertRunController(mController, DEFAULT_MAX_DURATION));
    Animation* childAnimation1 = childAnimation(INDEX_OF_CHILD1);
    Animation* childAnimation2 = childAnimation(INDEX_OF_CHILD2);
    Animation* childAnimation3 = childAnimation(INDEX_OF_CHILD3);
    ASSERT_NE(nullptr, childAnimation1);
    // duration defined in decelerate_alpha.xml is 2000
    const int64_t duration = 2000;
    assertAnimation(childAnimation1, false, duration);
    assertAnimation(childAnimation2, false, duration);
    assertAnimation(childAnimation3, false, duration);
    EXPECT_EQ(0, childAnimation1->getStartOffset());
    EXPECT_EQ(1000, childAnimation2->getStartOffset());
    EXPECT_EQ(2000, childAnimation3->getStartOffset());
}

// CTS testWillOverlap: overlap iff the delay is under 1.0.
TEST_F(LayoutAnimationControllerCts, WillOverlap) {
    App& app = App::getInstance();
    LayoutAnimationController controller(
            AnimationUtils::loadAnimation(&app, gui_test::R::anim::layout_anim_controller_animation));

    controller.setDelay(0.5f);
    EXPECT_TRUE(controller.willOverlap());

    controller.setDelay(1.0f);
    EXPECT_FALSE(controller.willOverlap());

    controller.setDelay(1.5f);
    EXPECT_FALSE(controller.willOverlap());
}

// ===========================================================================
// GridLayoutAnimationControllerTest — the CTS drives a real 3x3 GridView; the
// port's GridView does not override attachLayoutAnimationParameters (AOSP
// GridView.java:1148 fills column/row/columnsCount/rowsCount), so a real run
// would read uninitialized grid fields (UB). The run-controller arms assert the
// identical arithmetic through hand-set grid AnimationParameters +
// getAnimationForView — the same clones a bound run would produce.
// ===========================================================================
class GridLayoutAnimationControllerCts : public testing::Test {
protected:
    static constexpr int GRID_NUM = 9;   // the CTS activity's 3x3 GridView
    static constexpr int NUM_COLUMNS = 3;

    GridLayoutAnimationController* mController = nullptr;   // test-owned

    void SetUp() override {
        App& app = App::getInstance();
        mController = new GridLayoutAnimationController(
                AnimationUtils::loadAnimation(&app, gui_test::R::anim::layout_anim_controller_animation),
                DEFAULT_DELAY, DEFAULT_DELAY);
        // DIVERGENCE: AOSP's Java field defaults are 0 (LEFT_TO_RIGHT |
        // TOP_TO_BOTTOM, PRIORITY_NONE); the port's Animation ctors leave
        // mDirection and mDirectionPriority uninitialized — pin the defaults.
        mController->setDirection(GridLayoutAnimationController::DIRECTION_LEFT_TO_RIGHT
                | GridLayoutAnimationController::DIRECTION_TOP_TO_BOTTOM);
        mController->setDirectionPriority(GridLayoutAnimationController::PRIORITY_NONE);
    }

    void TearDown() override {
        delete mController;   // owns its animation
    }

    // What AOSP GridView.attachLayoutAnimationParameters computes for the CTS
    // 3x3 grid (column = index % 3, row = index / 3), plus the index/count the
    // base hook fills. The child never needs a parent: getDelayForView only
    // reads view.getLayoutParams().
    TextView* makeGridChild(int index) {
        auto* layoutParams = new AbsListView::LayoutParams(
                ViewGroup::LayoutParams::MATCH_PARENT, ViewGroup::LayoutParams::MATCH_PARENT);
        auto* animationParams = new GridLayoutAnimationController::AnimationParameters();
        animationParams->index = index;
        animationParams->count = GRID_NUM;
        animationParams->column = index % NUM_COLUMNS;
        animationParams->row = index / NUM_COLUMNS;
        animationParams->columnsCount = NUM_COLUMNS;
        animationParams->rowsCount = GRID_NUM / NUM_COLUMNS;
        layoutParams->layoutAnimationParameters = animationParams;
        TextView* child = new TextView(&App::getInstance());
        child->setLayoutParams(layoutParams);
        return child;
    }

    // The run-controller replacement: produce the per-child clone the bound
    // run would attach (getAnimationForView applies getDelayForView), pin its
    // start time at a fixed epoch (the first drawn frame pins it on device),
    // then return it for startTime-relative sampling.
    Animation* bindChildAnimation(LayoutAnimationController* controller, View* child,
            int64_t startTime, std::vector<Animation*>& owned) {
        Animation* animation = controller->getAnimationForView(child);
        EXPECT_NE(nullptr, animation);
        Transformation scratch;
        animation->getTransformation(startTime, scratch);   // pins mStartTime
        owned.push_back(animation);
        return animation;
    }
};

// CTS testConstructor: XML AttributeSet form, and the animation-only form
// defaulting rowDelay and columnDelay to 0.5f. (The port's controllers own
// their animation, so each construction loads a fresh instance.)
TEST_F(GridLayoutAnimationControllerCts, Constructor) {
    App& app = App::getInstance();
    auto parser = app.getResources().getAnimation(gui_test::R::anim::accelerate_decelerate_alpha);
    const AttributeSet& attrs = *parser;
    {
        GridLayoutAnimationController fromXml(&app, attrs);
    }
    {
        GridLayoutAnimationController controller(
                AnimationUtils::loadAnimation(&app, gui_test::R::anim::layout_anim_controller_animation));
        // Default rowDelay and columnDelay is 0.5f
        EXPECT_FLOAT_EQ(DEFAULT_DELAY, controller.getRowDelay());
        EXPECT_FLOAT_EQ(DEFAULT_DELAY, controller.getColumnDelay());
    }
    {
        GridLayoutAnimationController controller(
                AnimationUtils::loadAnimation(&app, gui_test::R::anim::layout_anim_controller_animation),
                0.5f, 0.5f);
    }
}

// CTS testAccessDelay (run arm adapted to the hand-set-parameter form):
// rowDelay 1.5f staggers the first column (children 1, 4, 7) by 1500ms;
// columnDelay 1.5f staggers the first row (children 1, 2, 3) the same way.
TEST_F(GridLayoutAnimationControllerCts, AccessDelay) {
    std::vector<TextView*> children;
    for (int i = 0; i < GRID_NUM; i++) children.push_back(makeGridChild(i));
    std::vector<Animation*> owned;
    const int64_t startTime = 100000;   // fixed epoch: sampling is relative

    const float delay = 1.5f;
    mController->setRowDelay(delay);
    EXPECT_FLOAT_EQ(delay, mController->getRowDelay());
    {
        Animation* child1 = bindChildAnimation(mController, children[INDEX_OF_CHILD1], startTime, owned);
        Animation* child4 = bindChildAnimation(mController, children[INDEX_OF_CHILD3 + 1], startTime, owned);
        Animation* child7 = bindChildAnimation(mController, children[INDEX_OF_CHILD3 + 4], startTime, owned);
        ASSERT_NE(nullptr, child1);
        assertChildrenDelay(child1, child4, child7);
    }

    mController->setColumnDelay(delay);
    EXPECT_FLOAT_EQ(delay, mController->getColumnDelay());
    {
        Animation* child1 = bindChildAnimation(mController, children[INDEX_OF_CHILD1], startTime, owned);
        Animation* child2 = bindChildAnimation(mController, children[INDEX_OF_CHILD2], startTime, owned);
        Animation* child3 = bindChildAnimation(mController, children[INDEX_OF_CHILD3], startTime, owned);
        ASSERT_NE(nullptr, child1);
        assertChildrenDelay(child1, child2, child3);
    }

    for (Animation* a : owned) delete a;
    for (TextView* c : children) delete c;
}

// CTS testAccessDirection (run arm adapted): bottom_to_top reverses the first
// column's stagger (child7 first, child1 last); top_to_bottom restores it.
TEST_F(GridLayoutAnimationControllerCts, AccessDirection) {
    std::vector<TextView*> children;
    for (int i = 0; i < GRID_NUM; i++) children.push_back(makeGridChild(i));
    std::vector<Animation*> owned;
    const int64_t startTime = 100000;
    Animation* childAnimation1 = nullptr;
    Animation* childAnimation4 = nullptr;
    Animation* childAnimation7 = nullptr;
    Transformation transformation1, transformation2, transformation3;

    mController->setDirection(GridLayoutAnimationController::DIRECTION_BOTTOM_TO_TOP);
    EXPECT_EQ(GridLayoutAnimationController::DIRECTION_BOTTOM_TO_TOP, mController->getDirection());
    childAnimation1 = bindChildAnimation(mController, children[INDEX_OF_CHILD1], startTime, owned);
    childAnimation4 = bindChildAnimation(mController, children[INDEX_OF_CHILD3 + 1], startTime, owned);
    childAnimation7 = bindChildAnimation(mController, children[INDEX_OF_CHILD3 + 4], startTime, owned);
    ASSERT_NE(nullptr, childAnimation1);

    // Test bottom_to_top direction
    const int64_t bottomToTopStartTime = childAnimation7->getStartTime();
    EXPECT_EQ(1000, childAnimation1->getStartOffset());
    EXPECT_EQ(500, childAnimation4->getStartOffset());
    EXPECT_EQ(0, childAnimation7->getStartOffset());

    // childAnimation7 has started animation, childAnimation4 and childAnimation1
    // haven't started
    childAnimation1->getTransformation(bottomToTopStartTime + 500, transformation1);
    childAnimation4->getTransformation(bottomToTopStartTime + 500, transformation2);
    childAnimation7->getTransformation(bottomToTopStartTime + 500, transformation3);
    EXPECT_NEAR(0.0f, transformation1.getAlpha(), DELTA);
    EXPECT_NEAR(0.0f, transformation2.getAlpha(), DELTA);
    assertIsRunningAnimation(transformation3.getAlpha());

    // childAnimation4 has started animation, childAnimation7 has finished and
    // childAnimation1 hasn't started
    childAnimation1->getTransformation(bottomToTopStartTime + 1000, transformation1);
    childAnimation4->getTransformation(bottomToTopStartTime + 1000, transformation2);
    childAnimation7->getTransformation(bottomToTopStartTime + 1000, transformation3);
    EXPECT_NEAR(0.0f, transformation1.getAlpha(), DELTA);
    assertIsRunningAnimation(transformation2.getAlpha());
    EXPECT_NEAR(1.0f, transformation3.getAlpha(), DELTA);

    // childAnimation1 has started animation, childAnimation4, childAnimation7
    // have finished
    childAnimation1->getTransformation(bottomToTopStartTime + 1500, transformation1);
    childAnimation4->getTransformation(bottomToTopStartTime + 1500, transformation2);
    childAnimation7->getTransformation(bottomToTopStartTime + 1500, transformation3);
    assertIsRunningAnimation(transformation1.getAlpha());
    EXPECT_NEAR(1.0f, transformation2.getAlpha(), DELTA);
    EXPECT_NEAR(1.0f, transformation3.getAlpha(), DELTA);

    // Test top_to_bottom direction
    mController->setDirection(GridLayoutAnimationController::DIRECTION_TOP_TO_BOTTOM);
    EXPECT_EQ(GridLayoutAnimationController::DIRECTION_TOP_TO_BOTTOM, mController->getDirection());
    transformation1 = Transformation();
    transformation2 = Transformation();
    transformation3 = Transformation();
    childAnimation1 = bindChildAnimation(mController, children[INDEX_OF_CHILD1], startTime, owned);
    childAnimation4 = bindChildAnimation(mController, children[INDEX_OF_CHILD3 + 1], startTime, owned);
    childAnimation7 = bindChildAnimation(mController, children[INDEX_OF_CHILD3 + 4], startTime, owned);
    ASSERT_NE(nullptr, childAnimation1);
    const int64_t topToBottomStartTime = childAnimation1->getStartTime();
    EXPECT_EQ(0, childAnimation1->getStartOffset());
    EXPECT_EQ(500, childAnimation4->getStartOffset());
    EXPECT_EQ(1000, childAnimation7->getStartOffset());

    // childAnimation1 has started animation, childAnimation4 and childAnimation7
    // haven't started
    childAnimation1->getTransformation(topToBottomStartTime + 500, transformation1);
    childAnimation4->getTransformation(topToBottomStartTime + 500, transformation2);
    childAnimation7->getTransformation(topToBottomStartTime + 500, transformation3);
    assertIsRunningAnimation(transformation1.getAlpha());
    EXPECT_NEAR(0.0f, transformation2.getAlpha(), DELTA);
    EXPECT_NEAR(0.0f, transformation3.getAlpha(), DELTA);

    // childAnimation4 has started animation, childAnimation1 has finished and
    // childAnimation7 hasn't started
    childAnimation1->getTransformation(topToBottomStartTime + 1000, transformation1);
    childAnimation4->getTransformation(topToBottomStartTime + 1000, transformation2);
    childAnimation7->getTransformation(topToBottomStartTime + 1000, transformation3);
    EXPECT_NEAR(1.0f, transformation1.getAlpha(), DELTA);
    assertIsRunningAnimation(transformation2.getAlpha());
    EXPECT_NEAR(0.0f, transformation3.getAlpha(), DELTA);

    // childAnimation7 has started animation, childAnimation1 and childAnimation4
    // have finished
    childAnimation1->getTransformation(topToBottomStartTime + 1500, transformation1);
    childAnimation4->getTransformation(topToBottomStartTime + 1500, transformation2);
    childAnimation7->getTransformation(topToBottomStartTime + 1500, transformation3);
    EXPECT_NEAR(1.0f, transformation1.getAlpha(), DELTA);
    EXPECT_NEAR(1.0f, transformation2.getAlpha(), DELTA);
    assertIsRunningAnimation(transformation3.getAlpha());

    for (Animation* a : owned) delete a;
    for (TextView* c : children) delete c;
}

// CTS testGetDelayForView: the CTS hand-set AnimationParameters{index, count}
// on all nine children, ran the controller (AOSP's GridView then filled
// column/row/columnsCount/rowsCount for its 3x3 grid) and asserted
// (column + row) * columnDelay. The port's GridView never fills the grid
// fields, so they are hand-set here to the same 3x3 values.
TEST_F(GridLayoutAnimationControllerCts, GetDelayForView) {
    App& app = App::getInstance();
    MyGridLayoutAnimationController controller(
            AnimationUtils::loadAnimation(&app, gui_test::R::anim::decelerate_alpha));
    controller.getAnimation()->setFillAfter(true);
    // DIVERGENCE: pin the Java-default direction / priority (uninitialized in
    // the port's Animation ctors).
    controller.setDirection(GridLayoutAnimationController::DIRECTION_LEFT_TO_RIGHT
            | GridLayoutAnimationController::DIRECTION_TOP_TO_BOTTOM);
    controller.setDirectionPriority(GridLayoutAnimationController::PRIORITY_NONE);

    std::vector<TextView*> children;
    for (int i = 0; i < GRID_NUM; i++) children.push_back(makeGridChild(i));

    EXPECT_EQ(0, controller.getDelayForViewPublic(children[0]));
    EXPECT_EQ(1000, controller.getDelayForViewPublic(children[1]));
    EXPECT_EQ(2000, controller.getDelayForViewPublic(children[2]));
    EXPECT_EQ(1000, controller.getDelayForViewPublic(children[3]));
    EXPECT_EQ(2000, controller.getDelayForViewPublic(children[4]));
    EXPECT_EQ(3000, controller.getDelayForViewPublic(children[5]));
    EXPECT_EQ(2000, controller.getDelayForViewPublic(children[6]));
    EXPECT_EQ(3000, controller.getDelayForViewPublic(children[7]));
    EXPECT_EQ(4000, controller.getDelayForViewPublic(children[8]));

    for (TextView* c : children) delete c;
}

// CTS testAccessDirectionPriority (run arm adapted): under PRIORITY_NONE
// children 7 and 8 lag children 2 and 3 by one row step; under PRIORITY_COLUMN
// the whole first row (children 2, 3) is delayed behind later rows.
TEST_F(GridLayoutAnimationControllerCts, AccessDirectionPriority) {
    std::vector<TextView*> children;
    for (int i = 0; i < GRID_NUM; i++) children.push_back(makeGridChild(i));
    std::vector<Animation*> owned;
    const int64_t startTime = 100000;
    Transformation transformation1, transformation2;

    // Before setting DirectionPriority, childAnimation7 will be later than
    // childAnimation2, and childAnimation8 will be later than childAnimation3
    Animation* childAnimation1 = bindChildAnimation(mController, children[INDEX_OF_CHILD1], startTime, owned);
    Animation* childAnimation2 = bindChildAnimation(mController, children[INDEX_OF_CHILD2], startTime, owned);
    Animation* childAnimation3 = bindChildAnimation(mController, children[INDEX_OF_CHILD3], startTime, owned);
    Animation* childAnimation7 = bindChildAnimation(mController, children[INDEX_OF_CHILD3 + 4], startTime, owned);
    Animation* childAnimation8 = bindChildAnimation(mController, children[INDEX_OF_CHILD3 + 5], startTime, owned);
    ASSERT_NE(nullptr, childAnimation1);
    const int64_t noneStartTime = childAnimation1->getStartTime();
    EXPECT_EQ(500, childAnimation2->getStartOffset());
    EXPECT_EQ(1000, childAnimation3->getStartOffset());
    EXPECT_EQ(1000, childAnimation7->getStartOffset());
    EXPECT_EQ(1500, childAnimation8->getStartOffset());

    childAnimation2->getTransformation(noneStartTime + 700, transformation1);
    childAnimation7->getTransformation(noneStartTime + 700, transformation2);
    assertIsRunningAnimation(transformation1.getAlpha());
    EXPECT_NEAR(0.0f, transformation2.getAlpha(), DELTA);

    childAnimation3->getTransformation(noneStartTime + 1200, transformation1);
    childAnimation8->getTransformation(noneStartTime + 1200, transformation2);
    assertIsRunningAnimation(transformation1.getAlpha());
    EXPECT_NEAR(0.0f, transformation2.getAlpha(), DELTA);

    // After setting DirectionPriority to PRIORITY_COLUMN, childAnimation7 will
    // be earlier than childAnimation2, and childAnimation8 will be earlier than
    // childAnimation3
    mController->setDirectionPriority(GridLayoutAnimationController::PRIORITY_COLUMN);
    EXPECT_EQ(GridLayoutAnimationController::PRIORITY_COLUMN, mController->getDirectionPriority());
    childAnimation1 = bindChildAnimation(mController, children[INDEX_OF_CHILD1], startTime, owned);
    childAnimation2 = bindChildAnimation(mController, children[INDEX_OF_CHILD2], startTime, owned);
    childAnimation3 = bindChildAnimation(mController, children[INDEX_OF_CHILD3], startTime, owned);
    childAnimation7 = bindChildAnimation(mController, children[INDEX_OF_CHILD3 + 4], startTime, owned);
    childAnimation8 = bindChildAnimation(mController, children[INDEX_OF_CHILD3 + 5], startTime, owned);
    ASSERT_NE(nullptr, childAnimation1);
    const int64_t columnStartTime = childAnimation1->getStartTime();
    EXPECT_EQ(1500, childAnimation2->getStartOffset());
    EXPECT_EQ(3000, childAnimation3->getStartOffset());
    EXPECT_EQ(1000, childAnimation7->getStartOffset());
    EXPECT_EQ(2500, childAnimation8->getStartOffset());

    transformation1 = Transformation();
    transformation2 = Transformation();

    childAnimation2->getTransformation(columnStartTime + 1200, transformation1);
    childAnimation7->getTransformation(columnStartTime + 1200, transformation2);
    EXPECT_NEAR(0.0f, transformation1.getAlpha(), DELTA);
    assertIsRunningAnimation(transformation2.getAlpha());

    childAnimation3->getTransformation(columnStartTime + 2700, transformation1);
    childAnimation8->getTransformation(columnStartTime + 2700, transformation2);
    EXPECT_NEAR(0.0f, transformation1.getAlpha(), DELTA);
    assertIsRunningAnimation(transformation2.getAlpha());

    for (Animation* a : owned) delete a;
    for (TextView* c : children) delete c;
}

// CTS testWillOverlap: overlap iff either delay is under 1.0.
TEST_F(GridLayoutAnimationControllerCts, WillOverlap) {
    App& app = App::getInstance();
    GridLayoutAnimationController controller(
            AnimationUtils::loadAnimation(&app, gui_test::R::anim::layout_anim_controller_animation));

    controller.setColumnDelay(0.5f);
    controller.setRowDelay(0.5f);
    EXPECT_TRUE(controller.willOverlap());

    controller.setColumnDelay(0.5f);
    controller.setRowDelay(1.0f);
    EXPECT_TRUE(controller.willOverlap());

    controller.setColumnDelay(1.0f);
    controller.setRowDelay(0.5f);
    EXPECT_TRUE(controller.willOverlap());

    controller.setColumnDelay(1.0f);
    controller.setRowDelay(1.0f);
    EXPECT_FALSE(controller.willOverlap());
}

// ===========================================================================
// GridLayoutAnimationController_AnimationParametersTest
// ===========================================================================
// CTS testConstructor: the parameters object is constructible (all fields are
// plain ints set by the grid / the test afterwards; value-initialized here so
// the construction is not an uninitialized read).
TEST(GridLayoutAnimationController_AnimationParameters, Constructor) {
    GridLayoutAnimationController::AnimationParameters animationParams{};
    (void)animationParams;
    SUCCEED();
}

}  // namespace
