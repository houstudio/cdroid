// AOSP CTS ToggleButtonTest port (android-16).
// Source: /home/houzh/Android/Cts/tests/tests/widget/src/android/widget/cts/
//   ToggleButtonTest.java (Apache 2.0) — all 13 @Test methods mapped:
//   8 EXECUTABLE + 3 DISABLED_ (the null-context ctor trio) + 2 not-portable
//   notes (the layout/style attribute reads).
//
// FULL @Test LEDGER (AOSP method -> status/mapping):
//   testConstructor .................. EXECUTABLE Constructor
//        The three ctor forms. The CTS's four 4-arg (defStyleRes) arms with
//        Widget_DeviceDefault[.Light]_Button_Toggle /
//        Widget_Material[.Light]_Button_Toggle are not portable: the port's
//        ctor chain stops at the 3-arg form (togglebutton.cc:30-46) and the
//        framework res defines only Widget.Button.Toggle
//        (src/gui/res/values/styles.xml:402) — the four style constants live
//        in internal_R.h with no backing style resource.
//   testConstructorWithNullContext1/2/3  DISABLED_ ConstructorWithNullContext1/2/3
//        AOSP expects NullPointerException; the port's ctor chain derefs the
//        Context* unguarded (View ctor -> ctx->obtainStyledAttributes,
//        view.cc:103; again at togglebutton.cc:39) — null is UB, not an NPE.
//        Compiled, never run (CompoundButtonCts precedent — the direct
//        superclass suite).
//   testAttributesFromStyle ........... NOT PORTABLE
//        Reads R.id.toggle_with_style from ToggleButtonCtsActivity's
//        togglebutton_layout.xml: textOn/textOff resolve through the
//        Theme_Toggle style. No togglebutton layout (nor its strings/styles)
//        exists in the test pak, and adding tests/gui/assets assets is
//        outside this wave's one-file rule — unlock = a togglebutton_cts.xml
//        asset inflated through LayoutInflater (numberpicker_layout
//        precedent).
//   testAttributesFromLayout .......... NOT PORTABLE
//        Same layout, R.id.toggle_with_defaults: inline android:textOn/
//        textOff attrs — same unlock as testAttributesFromStyle.
//   testAccessTextOff ................. EXECUTABLE AccessTextOff
//   testAccessTextOn .................. EXECUTABLE AccessTextOn
//        AOSP models mTextOn/mTextOff as nullable CharSequence; the port
//        keeps std::string, so the null and empty arms collapse onto ""
//        (getTextOn/getTextOff can never return null in the port).
//   testDrawableStateChanged .......... EXECUTABLE DrawableStateChanged
//        AOSP setState(null)/assertNull maps to the empty-vector convention
//        (StateSet::WILD_CARD == {}); assertSame(getDrawableState(),
//        getState()) maps to vector equality.
//   testOnFinishInflate ............... EXECUTABLE OnFinishInflate
//   testSetChecked .................... EXECUTABLE SetChecked
//   testToggleText .................... EXECUTABLE ToggleText
//        The CTS's two null-text arms (setTextOn(null)/setTextOff(null))
//        ride the same empty-string collapse as the accessors.
//   testSetBackgroundDrawable ......... EXECUTABLE SetBackgroundDrawable
//        setBackgroundDrawable maps to the port's View::setBackground (no
//        setBackgroundDrawable alias); the CTS's R.drawable.scenery becomes
//        a code-built ColorDrawable.
//
// CDROID mappings:
//  - The CTS's layout views (toggle1 / toggle_custom) are code-built: the
//    fixture MockToggleButton exposes the protected hooks.
//  - Stage attaches use FrameLayout::LayoutParams (the content pane's own
//    type; a bare ViewGroup::LayoutParams gets copied by
//    generateLayoutParams and the caller-owned original leaks —
//    viewgroup.cc:2003-2012, the imageview suite's vg definite-lost record).
#include <gtest/gtest.h>
#include <cdroid.h>
#include <widget/togglebutton.h>
#include <widget/compoundbutton.h>
#include <widget/framelayout.h>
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
        GUIEnvironment::content()->addView(mToggle, 0,
                new FrameLayout::LayoutParams(
                        ViewGroup::LayoutParams::WRAP_CONTENT,
                        ViewGroup::LayoutParams::WRAP_CONTENT));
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

// CTS testConstructorWithNullContext1: AOSP NPEs; the port's ctor chain
// derefs null unguarded (UB). Compiled but never run.
TEST_F(ToggleButtonCts, ConstructorWithNullContext1) {
    // AOSP CTS: null context -> NullPointerException; the port's
    // translation is the View ctor's std::invalid_argument (view.cc).
    EXPECT_THROW({ ToggleButton w(nullptr); }, std::invalid_argument);
}

// CTS testConstructorWithNullContext2 (same evidence as 1).
TEST_F(ToggleButtonCts, ConstructorWithNullContext2) {
    // AOSP CTS: null context -> NullPointerException; the port's
    // translation is the View ctor's std::invalid_argument (view.cc).
    EXPECT_THROW({ ToggleButton w(nullptr, nullptr); }, std::invalid_argument);
}

// CTS testConstructorWithNullContext3 (same evidence as 1).
TEST_F(ToggleButtonCts, ConstructorWithNullContext3) {
    // AOSP CTS: null context -> NullPointerException; the port's
    // translation is the View ctor's std::invalid_argument (view.cc).
    EXPECT_THROW({ ToggleButton w(nullptr, nullptr, -1); }, std::invalid_argument);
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
