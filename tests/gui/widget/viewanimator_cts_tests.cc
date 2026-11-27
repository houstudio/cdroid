// AOSP CTS ViewAnimatorTest port (android-16, full account) + the
// android-12-era ToggleButtonTest rider — displayed-child navigation,
// baseline/current-view delegation, removal bookkeeping, toggle text on/off.
// Source: /home/houzh/Android/Cts/tests/tests/widget/src/android/widget/cts/
//   ViewAnimatorTest.java (Apache 2.0) — 12/12 @Test methods EXECUTABLE
//   (4 carried from the android-12 wave, 8 appended 2026-10-20).
//
// RETIRED 2026-10-20: the android-12-era ViewFlipper_FlipChoreography and
// TextSwitcher_SetText heads — superseded by the full android-16 accounts in
// viewflipper_cts_tests.cc and textswitcher_cts_tests.cc (same retirement
// precedent as the clocks/AnalogClock half-suite).
//
// FULL @Test LEDGER (AOSP method -> status/mapping):
//   testConstructor ................. EXECUTABLE Constructor (carried)
//        The (Context, AttributeSet) arm is the null-attrs form — the port
//        hands out no parser-built AttributeSet (the actv/viewflipper seam);
//        the direct (Context) base ctor rides TestAnimator, with
//        ViewFlipper/TextSwitcher/ToggleButton as the public subtypes.
//   testAccessInAnimation ........... EXECUTABLE AccessInAnimation (carried)
//        The Animation-object pair drives showNext(). The identity/null arms
//        are the mirrored AccessOutAnimation structure (the same
//        getter/setter pair, viewanimator.cc:191-207); the resource arm
//        rides the same AnimationUtils::loadAnimation seam proven in
//        AccessOutAnimation's fade_out leg — the carried body is frozen
//        green under the no-edit rule.
//   testShowNext .................... EXECUTABLE ShowNext
//   testSetAnimateFirstView ......... EXECUTABLE SetAnimateFirstView
//        AOSP stops at the setter pair (its own "TODO: how to check"); the
//        port's public getAnimateFirstView (android-36 ViewAnimator.java
//        :353) upgrades it to a round-trip assertion.
//   testAccessDisplayedChild ........ EXECUTABLE AccessDisplayedChild (carried)
//   testAccessDisplayedChildBoundary  EXECUTABLE AccessDisplayedChildBoundary
//   testGetBaseline ................. EXECUTABLE GetBaseline
//   testShowPrevious ................ EXECUTABLE ShowPrevious
//   testGetCurrentView .............. EXECUTABLE GetCurrentView
//   testAddView ..................... EXECUTABLE AddView (carried)
//   testAccessOutAnimation .......... EXECUTABLE AccessOutAnimation
//        AOSP's third leg loads its CTS-app R.anim.anim_alpha (alpha,
//        AccelerateInterpolator, 500ms); the test tree has no CTS app res,
//        so the framework R::anim::fade_out carries the arm (fade_out.xml:
//        alpha 1.0->0.0, @interpolator/accelerate_quad ->
//        AccelerateInterpolator, duration @integer/config_mediumAnimTime
//        = 400, config.xml:150).
//   testRemoveViews ................. EXECUTABLE RemoveViews
//        AOSP re-adds the SAME instances after removal — portable because
//        the port's removal detaches without deleting (viewgroup.cc:2271
//        "can't delete mChildren[i]"); the case deletes the detached
//        instances itself to balance ownership.
//
// Not ported (arm-level): the parser-built AttributeSet ctor variant (seam
// above). The android-12-era "animation-resource in/out" not-portable note
// is superseded by the fade_out resource leg; the NPE-ctor/Mockito notes of
// that head belonged to the retired text and stay retired with it.
//
// Out-of-suite rider (android-12 wave, kept green): ToggleButton_TextOnOff —
// ToggleButtonTest textOn/textOff core; the port seeds the pair from the
// theme where AOSP leaves them null, so the case asserts the accessors.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <guienvironment.h>
#include <widget/viewflipper.h>
#include <widget/viewanimator.h>
#include <widget/textswitcher.h>
#include <widget/togglebutton.h>
#include <widget/textview.h>
#include <animation/alphaanimation.h>
#include <animation/animation.h>
#include <animation/interpolators.h>
#include <widget/internal_R.h>

using namespace cdroid;

namespace {

class ViewAnimatorCts : public testing::Test {
protected:
    void TearDown() override { pumpFor(100); }
};

// Direct ViewAnimator base construction for the CTS cases (the one-arg
// ctor is public in the port, matching AOSP; the subclass stays as the
// historical exposure seam used by makeAnimator).
class TestAnimator : public ViewAnimator {
public:
    using ViewAnimator::ViewAnimator;
};

TextView* newLabel(const std::string& text) {
    auto* tv = new TextView(&App::getInstance());
    tv->setText(text);
    tv->setLayoutParams(new FrameLayout::LayoutParams(100, 40));
    return tv;
}

ViewAnimator* makeAnimator(int children) {
    auto* va = new TestAnimator(&App::getInstance());
    va->setLayoutParams(new ViewGroup::LayoutParams(200, 100));
    for (int i = 0; i < children; i++) {
        va->addView(newLabel("child " + std::to_string(i)), i,
                    new FrameLayout::LayoutParams(100, 40));
    }
    GUIEnvironment::content()->addView(va, 0);
    pumpFor(100);
    return va;
}

void detach(ViewAnimator* va) {
    GUIEnvironment::content()->removeView(va);
    pumpFor(50);
    delete va;
}

TEST_F(ViewAnimatorCts, Constructor) {
    TestAnimator a(&App::getInstance());
    ViewFlipper b(&App::getInstance(), nullptr);
    TextSwitcher c(&App::getInstance());
    ToggleButton d(&App::getInstance());
    ToggleButton e(&App::getInstance(), nullptr);
}

TEST_F(ViewAnimatorCts, AccessDisplayedChild) {
    ViewAnimator* va = makeAnimator(3);
    ASSERT_EQ(0, va->getDisplayedChild());
    ASSERT_EQ(va->getChildAt(0), va->getCurrentView());

    va->setDisplayedChild(2);
    ASSERT_EQ(2, va->getDisplayedChild());
    ASSERT_EQ(va->getChildAt(2), va->getCurrentView());

    // Out of range clamps into [0, childCount).
    va->setDisplayedChild(5);
    ASSERT_EQ(0, va->getDisplayedChild());
    va->setDisplayedChild(-1);
    ASSERT_EQ(2, va->getDisplayedChild());

    va->setDisplayedChild(1);
    va->showNext();
    ASSERT_EQ(2, va->getDisplayedChild());
    va->showNext();
    // Wraps to first.
    ASSERT_EQ(0, va->getDisplayedChild());

    va->showPrevious();
    // Wraps to last.
    ASSERT_EQ(2, va->getDisplayedChild());
    detach(va);
}

TEST_F(ViewAnimatorCts, AccessInAnimation) {
    ViewAnimator* va = makeAnimator(2);
    // The animator owns (and deletes) the animations it is given.
    AlphaAnimation* in = new AlphaAnimation(0.f, 1.f);
    AlphaAnimation* out = new AlphaAnimation(1.f, 0.f);
    va->setInAnimation(in);
    va->setOutAnimation(out);

    va->showNext();
    ASSERT_EQ(1, va->getDisplayedChild());
    detach(va);
}

TEST_F(ViewAnimatorCts, AddView) {
    // AOSP: adding a view while a child is displayed keeps the displayed
    // child stable; the new view goes to the end.
    ViewAnimator* va = makeAnimator(2);
    va->setDisplayedChild(1);
    va->addView(newLabel("late"), -1, new FrameLayout::LayoutParams(100, 40));
    ASSERT_EQ(3, va->getChildCount());
    ASSERT_EQ(1, va->getDisplayedChild());
    ASSERT_EQ(va->getChildAt(1), va->getCurrentView());
    detach(va);
}

TEST_F(ViewAnimatorCts, ShowNext) {
    // AOSP testShowNext: four children walked forward, then cleared.
    ViewAnimator* va = makeAnimator(4);
    View* kids[4];
    for (int i = 0; i < 4; i++) kids[i] = va->getChildAt(i);
    ASSERT_EQ(4, va->getChildCount());

    va->setDisplayedChild(0);
    ASSERT_EQ(0, va->getDisplayedChild());

    va->showNext();
    ASSERT_EQ(1, va->getDisplayedChild());
    va->showNext();
    ASSERT_EQ(2, va->getDisplayedChild());
    va->showNext();
    ASSERT_EQ(3, va->getDisplayedChild());

    va->removeAllViews();
    ASSERT_EQ(0, va->getChildCount());
    // Removal detaches without deleting (viewgroup.cc:2271) — the case owns
    // the detached instances from here on.
    for (View* k : kids) delete k;
    detach(va);
}

TEST_F(ViewAnimatorCts, ShowPrevious) {
    // AOSP testShowPrevious: from the last child back down to the first.
    ViewAnimator* va = makeAnimator(4);
    View* kids[4];
    for (int i = 0; i < 4; i++) kids[i] = va->getChildAt(i);
    ASSERT_EQ(4, va->getChildCount());

    va->setDisplayedChild(3);
    ASSERT_EQ(3, va->getDisplayedChild());

    va->showPrevious();
    ASSERT_EQ(2, va->getDisplayedChild());
    va->showPrevious();
    ASSERT_EQ(1, va->getDisplayedChild());
    va->showPrevious();
    ASSERT_EQ(0, va->getDisplayedChild());

    va->removeAllViews();
    ASSERT_EQ(0, va->getChildCount());
    for (View* k : kids) delete k;
    detach(va);
}

TEST_F(ViewAnimatorCts, GetCurrentView) {
    ViewAnimator* va = makeAnimator(1);
    View* v = va->getChildAt(0);
    va->setDisplayedChild(0);
    ASSERT_EQ(v, va->getCurrentView());

    va->removeAllViews();
    ASSERT_EQ(0, va->getChildCount());
    delete v;
    detach(va);
}

TEST_F(ViewAnimatorCts, AccessDisplayedChildBoundary) {
    ViewAnimator* va = makeAnimator(2);
    View* v1 = va->getChildAt(0);
    View* v2 = va->getChildAt(1);
    ASSERT_EQ(2, va->getChildCount());

    // Negative wraps to the last child...
    va->setDisplayedChild(-1);
    ASSERT_EQ(1, va->getDisplayedChild());
    // ...and past-the-end wraps to the first.
    va->setDisplayedChild(2);
    ASSERT_EQ(0, va->getDisplayedChild());

    va->removeAllViews();
    ASSERT_EQ(0, va->getChildCount());
    delete v1;
    delete v2;
    detach(va);
}

TEST_F(ViewAnimatorCts, GetBaseline) {
    // getBaseline delegates to the displayed child (viewanimator.cc:225-227).
    ViewAnimator* va = makeAnimator(2);
    View* v1 = va->getChildAt(0);
    View* v2 = va->getChildAt(1);

    int expected = v1->getBaseline();
    va->setDisplayedChild(0);
    ASSERT_EQ(expected, va->getBaseline());

    expected = v2->getBaseline();
    va->setDisplayedChild(1);
    ASSERT_EQ(expected, va->getBaseline());

    va->removeAllViews();
    ASSERT_EQ(0, va->getChildCount());
    delete v1;
    delete v2;
    detach(va);
}

TEST_F(ViewAnimatorCts, SetAnimateFirstView) {
    // AOSP testSetAnimateFirstView stops at the setter pair (its own
    // "TODO: how to check"); the port's public getAnimateFirstView
    // (android-36 ViewAnimator.java:353) upgrades it to a round-trip.
    ViewAnimator* va = makeAnimator(2);
    ASSERT_TRUE(va->getAnimateFirstView());  // ctor default: true
    va->setAnimateFirstView(true);
    va->setAnimateFirstView(false);
    ASSERT_FALSE(va->getAnimateFirstView());
    va->setAnimateFirstView(true);
    ASSERT_TRUE(va->getAnimateFirstView());
    detach(va);
}

TEST_F(ViewAnimatorCts, AccessOutAnimation) {
    ViewAnimator* va = makeAnimator(2);
    ASSERT_EQ(nullptr, va->getOutAnimation());

    // The animator owns (and deletes) the animations it is given.
    AlphaAnimation* expected = new AlphaAnimation(1.f, 0.f);
    va->setOutAnimation(expected);
    ASSERT_EQ(expected, va->getOutAnimation());

    // Input null as param — frees `expected`; not touched afterwards.
    va->setOutAnimation(nullptr);
    ASSERT_EQ(nullptr, va->getOutAnimation());

    // Resource arm: AOSP loads its CTS-app R.anim.anim_alpha (alpha,
    // AccelerateInterpolator, 500ms); the framework fade_out resource
    // carries the same loadAnimation seam — fade_out.xml: alpha 1.0->0.0,
    // @interpolator/accelerate_quad -> AccelerateInterpolator, duration
    // @integer/config_mediumAnimTime = 400 (config.xml:150).
    va->setOutAnimation(&App::getInstance(),
                        cdroid::internal::R::anim::fade_out);
    Animation* animation = va->getOutAnimation();
    ASSERT_NE(nullptr, animation);
    ASSERT_NE(nullptr, dynamic_cast<const AccelerateInterpolator*>(
                               animation->getInterpolator()));
    ASSERT_EQ(400, animation->getDuration());
    detach(va);
}

TEST_F(ViewAnimatorCts, RemoveViews) {
    // AOSP testRemoveViews re-adds the SAME instances after removal —
    // portable because the port's removal detaches without deleting
    // (viewgroup.cc:2271); the case deletes the detached instances to
    // balance ownership.
    ViewAnimator* va = makeAnimator(4);
    View* v1 = va->getChildAt(0);
    View* v2 = va->getChildAt(1);
    View* v3 = va->getChildAt(2);
    View* v4 = va->getChildAt(3);

    va->removeViewAt(3);
    ASSERT_EQ(3, va->getChildCount());
    ASSERT_EQ(v1, va->getChildAt(0));
    ASSERT_EQ(v2, va->getChildAt(1));
    ASSERT_EQ(v3, va->getChildAt(2));

    va->removeView(v3);
    ASSERT_EQ(2, va->getChildCount());
    ASSERT_EQ(v1, va->getChildAt(0));
    ASSERT_EQ(v2, va->getChildAt(1));

    va->removeViewInLayout(v2);
    ASSERT_EQ(1, va->getChildCount());
    ASSERT_EQ(v1, va->getChildAt(0));

    // Re-attach the same instances. AOSP's plain addView(v) resolves to
    // ViewGroup.addView(View) (Java has no name hiding); the port's
    // 3-arg override hides the 1-arg base overload, so the equivalent
    // addView(v, -1, v.getLayoutParams()) form is spelled out. Each child
    // still carries its FrameLayout::LayoutParams from newLabel — no
    // LayoutParams conversion (the bare-params leak seam).
    va->addView(v2, -1, v2->getLayoutParams());
    va->addView(v3, -1, v3->getLayoutParams());
    va->addView(v4, -1, v4->getLayoutParams());
    ASSERT_EQ(4, va->getChildCount());

    va->removeViews(0, 2);
    ASSERT_EQ(2, va->getChildCount());
    // The remaining views are v3, v4.
    ASSERT_EQ(v3, va->getChildAt(0));
    ASSERT_EQ(v4, va->getChildAt(1));

    va->removeViewsInLayout(1, 1);
    ASSERT_EQ(1, va->getChildCount());
    // The remaining view is v3.
    ASSERT_EQ(v3, va->getChildAt(0));

    va->removeAllViews();
    ASSERT_EQ(0, va->getChildCount());

    delete v1;
    delete v2;
    delete v3;
    delete v4;
    detach(va);
}

TEST_F(ViewAnimatorCts, ToggleButton_TextOnOff) {
    ToggleButton tb(&App::getInstance());
    // The port seeds textOn/textOff from the theme (code-built default);
    // AOSP leaves them null — the contract under test is the accessors.

    tb.setTextOn("ON");
    tb.setTextOff("OFF");
    ASSERT_EQ("ON", tb.getTextOn());
    ASSERT_EQ("OFF", tb.getTextOff());

    tb.setChecked(true);
    tb.setChecked(false);
}

// Out-of-suite rider (CDROID clone-adaptation regression guard, added with
// the ViewAnimator-family wave): AOSP's showOnly clears a demoted child via
// the identity compare child.getAnimation() == mInAnimation, which works
// because Java hands the SAME instance to startAnimation. The port must
// hand clones (View owns/deletes mCurrentAnimation), so identity never
// matches — the guard has to anchor on the demoted child instead. Two past
// versions of that guard were dead (the raw identity compare, then a
// template hasStarted()/hasEnded() window — the template never runs, so
// its flags never move); this case pins the live one: a demoted child
// still holding an in-animation clone must come out with no animation at
// all, else the ended clone keeps the GONE child inside dispatchDraw's
// animate-or-visible set and its final fully-opaque frame ghosts on screen.
TEST_F(ViewAnimatorCts, ClearsDemotedChildInAnimationClone) {
    ViewAnimator* va = makeAnimator(2);
    // In-animation only: with no out-animation the demoted child takes the
    // else-if arm, not the startAnimation(out) arm.
    va->setInAnimation(new AlphaAnimation(0.f, 1.f));

    va->showNext();   // child 1 shown (in-clone attached to it)
    ASSERT_EQ(1, va->getDisplayedChild());
    ASSERT_TRUE(va->getChildAt(1)->getAnimation() != nullptr);  // flip 1 attached the in-clone
    va->showNext();   // wraps to child 0; child 1 demoted holding that in-clone
    ASSERT_EQ(0, va->getDisplayedChild());
    // The guard under test: showOnly's else-if arm must have cleared it.
    ASSERT_TRUE(va->getChildAt(1)->getAnimation() == nullptr);
    // The newly displayed child keeps its fresh in-clone (no over-clear).
    ASSERT_TRUE(va->getChildAt(0)->getAnimation() != nullptr);
    detach(va);
}

}  // namespace
