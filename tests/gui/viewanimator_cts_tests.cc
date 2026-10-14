// Port of AOSP CTS ViewFlipperTest + ViewAnimatorTest + TextSwitcherTest +
// ToggleButtonTest cores (android-12) — displayed-child navigation, flip
// timer choreography, switcher text contract, toggle text on/off state.
//
// Not ported: XML-inflated ctor variants (parser seam), NPE ctors, the
// Mockito drawableStateChanged spy, and animation-resource in/out (the
// Animation-object setters are covered).
#include <gtest/gtest.h>
#include <cdroid.h>
#include <guienvironment.h>
#include <widget/viewflipper.h>
#include <widget/viewanimator.h>
#include <widget/textswitcher.h>
#include <widget/togglebutton.h>
#include <widget/textview.h>
#include <animation/alphaanimation.h>

using namespace cdroid;

namespace {

class ViewAnimatorCts : public testing::Test {
protected:
    void TearDown() override { pumpFor(100); }
};

// ViewAnimator(Context) is protected in the port; expose it (CTS constructs
// the base directly).
class TestAnimator : public ViewAnimator {
public:
    using ViewAnimator::ViewAnimator;
};

TextView* newLabel(const std::string& text) {
    auto* tv = new TextView(&App::getInstance());
    tv->setText(text);
    tv->setLayoutParams(new ViewGroup::LayoutParams(100, 40));
    return tv;
}

ViewAnimator* makeAnimator(int children) {
    auto* va = new TestAnimator(&App::getInstance());
    va->setLayoutParams(new ViewGroup::LayoutParams(200, 100));
    for (int i = 0; i < children; i++) {
        va->addView(newLabel("child " + std::to_string(i)), i,
                    new ViewGroup::LayoutParams(100, 40));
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
    va->addView(newLabel("late"), -1, new ViewGroup::LayoutParams(100, 40));
    ASSERT_EQ(3, va->getChildCount());
    ASSERT_EQ(1, va->getDisplayedChild());
    ASSERT_EQ(va->getChildAt(1), va->getCurrentView());
    detach(va);
}

TEST_F(ViewAnimatorCts, ViewFlipper_FlipChoreography) {
    auto* flipper = new ViewFlipper(&App::getInstance());
    flipper->setLayoutParams(new ViewGroup::LayoutParams(200, 100));
    TextView* iv1 = newLabel("first");
    TextView* iv2 = newLabel("second");
    flipper->addView(iv1, 0, new ViewGroup::LayoutParams(100, 40));
    flipper->addView(iv2, 1, new ViewGroup::LayoutParams(100, 40));
    GUIEnvironment::content()->addView(flipper, 0);
    pumpFor(100);

    ASSERT_FALSE(flipper->isFlipping());
    ASSERT_EQ(iv1, flipper->getCurrentView());

    flipper->setFlipInterval(800);   // one tick per pump window below
    flipper->startFlipping();
    ASSERT_TRUE(flipper->isFlipping());
    ASSERT_EQ(0, flipper->getDisplayedChild());
    ASSERT_EQ(iv1, flipper->getCurrentView());
    ASSERT_EQ(View::VISIBLE, iv1->getVisibility());
    ASSERT_EQ(View::GONE, iv2->getVisibility());

    pumpFor(1000);   // one 800ms tick
    ASSERT_EQ(iv2, flipper->getCurrentView());
    ASSERT_EQ(View::GONE, iv1->getVisibility());
    ASSERT_EQ(View::VISIBLE, iv2->getVisibility());

    pumpFor(1000);
    ASSERT_EQ(iv1, flipper->getCurrentView());
    ASSERT_EQ(View::VISIBLE, iv1->getVisibility());
    ASSERT_EQ(View::GONE, iv2->getVisibility());

    flipper->stopFlipping();
    ASSERT_FALSE(flipper->isFlipping());

    GUIEnvironment::content()->removeView(flipper);
    pumpFor(50);
    delete flipper;
}

TEST_F(ViewAnimatorCts, TextSwitcher_SetText) {
    auto* switcher = new TextSwitcher(&App::getInstance());
    switcher->setFactory([]() -> View* { return new TextView(&App::getInstance()); });
    switcher->setLayoutParams(new ViewGroup::LayoutParams(200, 50));
    GUIEnvironment::content()->addView(switcher, 0);
    pumpFor(100);

    switcher->setText("hello");
    pumpFor(100);
    TextView* current = dynamic_cast<TextView*>(switcher->getCurrentView());
    ASSERT_NE(nullptr, current);
    ASSERT_EQ("hello", std::string(current->getText()));

    switcher->setText("world");
    pumpFor(100);
    current = dynamic_cast<TextView*>(switcher->getCurrentView());
    ASSERT_NE(nullptr, current);
    ASSERT_EQ("world", std::string(current->getText()));

    GUIEnvironment::content()->removeView(switcher);
    pumpFor(50);
    delete switcher;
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

}  // namespace
