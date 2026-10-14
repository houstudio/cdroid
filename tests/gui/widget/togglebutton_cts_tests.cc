// Port of AOSP CTS ToggleButtonTest.java (android.widget.cts.
// ToggleButtonTest, android-16.0.0_r4) — the ctor matrix, textOn/textOff
// accessors, the checked toggle's displayed-text swap (syncTextState via
// getText readback), drawableStateChanged state forwarding through the
// button drawable, onFinishInflate smoke, setChecked state transitions and
// the setBackground(Drawable*) smoke.
//
// Not ported:
//  - the three null-context ctor NPE cases — the port ctors dereference the
//    Context* in obtainStyledAttributes with no guard; a null call would
//    segfault, not throw.
//  - testAttributesFromStyle / testAttributesFromLayout — the CTS reads
//    toggle_with_style / toggle_with_defaults from the activity layout; no
//    togglebutton layout exists in the test pak.
//  - the 4-arg (defStyleRes) ctor arms of testConstructor with the
//    Widget_DeviceDefault/Material_Button_Toggle styles — the port has only
//    the 3-arg ctor chain and no such styles in the framework res.
//
// Adapted:
//  - AOSP models mTextOn/mTextOff as nullable CharSequence; the port keeps
//    std::string, so the setTextOn(null)/assertNull arms collapse onto ""
//    (getTextOn/getTextOff can never return null in the port).
//  - testSetBackgroundDrawable maps to the port's View::setBackground
//    (no setBackgroundDrawable alias); the CTS's R.drawable.scenery becomes
//    a code-built ColorDrawable.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <widget/togglebutton.h>
#include <widget/compoundbutton.h>
#include <drawable/colordrawable.h>
#include <drawable/statelistdrawable.h>
#include <widget/internal_R.h>
#include <guienvironment.h>

using namespace cdroid;

namespace {

constexpr const char* TEXT_OFF = "text off";
constexpr const char* TEXT_ON = "text on";

// The CTS's MockToggleButton: exposes the protected hooks.
class MockToggleButton : public ToggleButton {
public:
    using ToggleButton::ToggleButton;
    void pokeDrawableStateChanged() { drawableStateChanged(); }
    void pokeOnFinishInflate() { onFinishInflate(); }
};

class ToggleButtonCts : public testing::Test {
protected:
    MockToggleButton* mToggle = nullptr;

    void SetUp() override {
        mToggle = new MockToggleButton(&App::getInstance());
        mToggle->setLayoutParams(new ViewGroup::LayoutParams(
                ViewGroup::LayoutParams::WRAP_CONTENT,
                ViewGroup::LayoutParams::WRAP_CONTENT));
        GUIEnvironment::content()->addView(mToggle, 0);
        pumpFor(100);
    }

    void TearDown() override {
        GUIEnvironment::content()->removeView(mToggle);
        delete mToggle;
        pumpFor(50);
    }
};

TEST_F(ToggleButtonCts, Constructor) {
    ToggleButton a(&App::getInstance());
    ToggleButton b(&App::getInstance(), nullptr);
    ToggleButton c(&App::getInstance(), nullptr, cdroid::internal::R::attr::buttonStyleToggle);
    ToggleButton d(&App::getInstance(), nullptr, 0);
    // The CTS's remaining arms use the 4-arg (defStyleRes) ctor with
    // Widget_DeviceDefault/Material_Button_Toggle styles — see file header.
}

TEST_F(ToggleButtonCts, AccessTextOn) {
    mToggle->setTextOn("cts");
    ASSERT_EQ("cts", mToggle->getTextOn());

    // setTextOn(null): std::string has no null, so the CTS's null and empty
    // arms collapse here (see file header).
    mToggle->setTextOn("");
    ASSERT_EQ("", mToggle->getTextOn());
}

TEST_F(ToggleButtonCts, AccessTextOff) {
    mToggle->setTextOff("android");
    ASSERT_EQ("android", mToggle->getTextOff());
    mToggle->setChecked(false);

    // setTextOff(null): std::string has no null, so the CTS's null and
    // empty arms collapse here (see file header).
    mToggle->setTextOff("");
    ASSERT_EQ("", mToggle->getTextOff());
}

TEST_F(ToggleButtonCts, DrawableStateChanged) {
    // drawableStateChanged without any drawable — must not crash.
    mToggle->pokeDrawableStateChanged();

    StateListDrawable* drawable = new StateListDrawable();
    drawable->addState(std::vector<int>{cdroid::internal::R::attr::state_pressed},
                       new ColorDrawable(0xFF00FF00));
    drawable->addState(std::vector<int>{}, new ColorDrawable(0xFF0000FF));

    // drawableStateChanged when the button drawable is not null. The port's
    // setButtonDrawable takes ownership of the drawable.
    mToggle->setButtonDrawable(drawable);
    // AOSP setState(null): the port's "null" state is the empty set.
    drawable->setState(std::vector<int>{});
    ASSERT_TRUE(drawable->getState().empty());

    mToggle->pokeDrawableStateChanged();
    ASSERT_FALSE(drawable->getState().empty());
    ASSERT_EQ(mToggle->getDrawableState(), drawable->getState());
}

TEST_F(ToggleButtonCts, OnFinishInflate) {
    // The CTS only asserts that onFinishInflate returns without throwing.
    mToggle->pokeOnFinishInflate();
    SUCCEED();
}

TEST_F(ToggleButtonCts, SetChecked) {
    int changes = 0;
    bool lastState = false;
    mToggle->setOnCheckedChangeListener(
            [&changes, &lastState](CompoundButton& button, bool isChecked) {
                changes++;
                lastState = isChecked;
            });
    ASSERT_FALSE(mToggle->isChecked());

    mToggle->setChecked(true);
    ASSERT_TRUE(mToggle->isChecked());
    // ToggleButton.setChecked -> CompoundButton.setChecked notifies each
    // listener exactly once per state change.
    ASSERT_EQ(1, changes);
    ASSERT_TRUE(lastState);

    mToggle->setChecked(false);
    ASSERT_FALSE(mToggle->isChecked());
    ASSERT_EQ(2, changes);
    ASSERT_FALSE(lastState);
}

TEST_F(ToggleButtonCts, ToggleText) {
    mToggle->setText("default text");
    mToggle->setTextOn(TEXT_ON);
    mToggle->setTextOff(TEXT_OFF);

    mToggle->setChecked(true);
    ASSERT_EQ(TEXT_ON, std::string(mToggle->getText()));
    mToggle->setChecked(false);
    ASSERT_FALSE(mToggle->isChecked());
    ASSERT_EQ(TEXT_OFF, std::string(mToggle->getText()));

    // The currently displayed text is TEXT_OFF; checking with a null
    // (port: empty) textOn keeps the current text.
    mToggle->setTextOff(TEXT_OFF);
    mToggle->setChecked(false);
    mToggle->setTextOn("");
    mToggle->setChecked(true);
    ASSERT_EQ(TEXT_OFF, std::string(mToggle->getText()));

    // The currently displayed text is TEXT_ON; unchecking with a null
    // (port: empty) textOff keeps the current text.
    mToggle->setTextOn(TEXT_ON);
    mToggle->setChecked(true);
    mToggle->setTextOff("");
    mToggle->setChecked(false);
    ASSERT_EQ(TEXT_ON, std::string(mToggle->getText()));
}

TEST_F(ToggleButtonCts, SetBackgroundDrawable) {
    // The CTS's R.drawable.scenery; a code-built ColorDrawable is the
    // equivalent smoke (the port's setBackground owns the drawable).
    ColorDrawable* drawable = new ColorDrawable(0xFF102030);

    mToggle->setBackground(drawable);
    ASSERT_EQ(drawable, mToggle->getBackground());

    // remove the background (the old background is deleted by the port)
    mToggle->setBackground(nullptr);
    ASSERT_EQ(nullptr, mToggle->getBackground());
}

}  // namespace
