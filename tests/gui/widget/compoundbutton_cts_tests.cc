// Port of AOSP CTS CompoundButtonTest + CheckBoxTest + SpaceTest +
// View_MeasureSpecTest + SoundEffectConstantsTest (android-12 tree) — the
// pure-assertion core of the P1 small-items wave, plus the CheckBoxCts suite
// below for CheckBoxTest's own cases.
//
// Not ported (CompoundButton/CheckBox): ctor-null trio, drawable async load,
// tint blend-mode (no BlendMode seam), onDraw pixel asserts (draw coverage
// rides the widget smoke suites), CheckBox emulated-tap (touch injection).
// CheckBoxTest.testAccessChecked / testToggleViaApi are covered 1:1 by
// CompoundButtonCts.AccessChecked / SetOnCheckedChangeListener / Toggle.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <widget/compoundbutton.h>
#include <widget/checkbox.h>
#include <widget/space.h>
#include <view/soundeffectconstants.h>
#include <guienvironment.h>
#include <widget/internal_R.h>
#include "R.h"

using namespace cdroid;

namespace {

class CompoundButtonCts : public testing::Test {
protected:
    CheckBox* mButton = nullptr;

    void SetUp() override {
        mButton = new CheckBox(&App::getInstance());
        mButton->setLayoutParams(new ViewGroup::LayoutParams(
                ViewGroup::LayoutParams::WRAP_CONTENT,
                ViewGroup::LayoutParams::WRAP_CONTENT));
        GUIEnvironment::content()->addView(mButton, 0);
        pumpFor(100);
    }

    void TearDown() override {
        GUIEnvironment::content()->removeView(mButton);
        delete mButton;
        pumpFor(50);
    }
};

TEST_F(CompoundButtonCts, AccessChecked) {
    ASSERT_FALSE(mButton->isChecked());
    mButton->setChecked(true);
    ASSERT_TRUE(mButton->isChecked());
    mButton->setChecked(false);
    ASSERT_FALSE(mButton->isChecked());
}

TEST_F(CompoundButtonCts, SetOnCheckedChangeListener) {
    int changes = 0;
    bool lastState = false;
    CompoundButton::OnCheckedChangeListener listener =
            [&changes, &lastState](CompoundButton& b, bool isChecked) {
                changes++;
                lastState = isChecked;
            };
    mButton->setOnCheckedChangeListener(listener);
    ASSERT_EQ(0, changes);

    // setChecked with a CHANGED value fires; same value does not (AOSP).
    mButton->setChecked(true);
    ASSERT_EQ(1, changes);
    ASSERT_TRUE(lastState);
    mButton->setChecked(true);
    ASSERT_EQ(1, changes);
    mButton->setChecked(false);
    ASSERT_EQ(2, changes);
    ASSERT_FALSE(lastState);
}

TEST_F(CompoundButtonCts, Toggle) {
    ASSERT_FALSE(mButton->isChecked());
    mButton->toggle();
    ASSERT_TRUE(mButton->isChecked());
    mButton->toggle();
    ASSERT_FALSE(mButton->isChecked());
}

TEST_F(CompoundButtonCts, PerformClick) {
    int clicks = 0;
    mButton->setOnClickListener([&clicks](View&) { clicks++; });
    int toggles = 0;
    mButton->setOnCheckedChangeListener(
            [&toggles](CompoundButton&, bool) { toggles++; });
    // performClick both fires the click listener AND toggles (AOSP
    // CompoundButton.performClick).
    const bool handled = mButton->performClick();
    ASSERT_TRUE(handled);
    ASSERT_EQ(1, clicks);
    ASSERT_TRUE(mButton->isChecked());
    ASSERT_GE(toggles, 1);
}

// Port of testSetButtonDrawableByDrawable — the CTS visibility-orchestration
// chain restored (GONE keeps the new drawable invisible, VISIBLE shows it).
// The CTS's final "firstDrawable is not active" leg reads a replaced
// drawable: the port's setButtonDrawable DELETES the replaced drawable
// (ownership transfer, compoundbutton.cc), so that leg is unrepresentable
// and noted here instead of dereferencing freed memory.
TEST_F(CompoundButtonCts, SetButtonDrawableByDrawable) {
    // set null drawable
    mButton->setButtonDrawable(nullptr);
    ASSERT_EQ(nullptr, mButton->getButtonDrawable());

    // set drawable when button is GONE
    mButton->setVisibility(View::GONE);
    Drawable* firstDrawable = new ColorDrawable(0xFF00FF00);
    firstDrawable->setVisible(true, false);

    mButton->setButtonDrawable(firstDrawable);
    ASSERT_EQ(firstDrawable, mButton->getButtonDrawable());
    ASSERT_FALSE(firstDrawable->isVisible());

    // update drawable when button is VISIBLE
    mButton->setVisibility(View::VISIBLE);
    Drawable* secondDrawable = new ColorDrawable(0xFF0000FF);
    secondDrawable->setVisible(true, false);

    mButton->setButtonDrawable(secondDrawable);
    ASSERT_EQ(secondDrawable, mButton->getButtonDrawable());
    ASSERT_TRUE(secondDrawable->isVisible());
}

TEST_F(CompoundButtonCts, OnCreateDrawableState) {
    // Checked state contributes the checked flag to the drawable state.
    mButton->setChecked(true);
    pumpFor(50);
    const std::vector<int> checkedState = mButton->getDrawableState();
    bool hasChecked = false;
    for (int s : checkedState) hasChecked |= (s == cdroid::internal::R::attr::state_checked);
    ASSERT_TRUE(hasChecked);

    mButton->setChecked(false);
    pumpFor(50);
    const std::vector<int> uncheckedState = mButton->getDrawableState();
    for (int s : uncheckedState) ASSERT_NE(cdroid::internal::R::attr::state_checked, s);
}

// --- SpaceTest ---------------------------------------------------------------

class SpaceCts : public testing::Test {
protected:
    Space* mSpace = nullptr;
    void SetUp() override { mSpace = new Space(&App::getInstance()); }
    void TearDown() override { delete mSpace; }
};

TEST_F(SpaceCts, Constructor) {
    Space a(&App::getInstance());
    Space b(&App::getInstance(), nullptr);
    Space c(&App::getInstance(), nullptr, 0);
}

TEST_F(SpaceCts, InvisibleDefault) {
    ASSERT_EQ(View::INVISIBLE, mSpace->getVisibility());
}

TEST_F(SpaceCts, MeasureSpecs) {
    mSpace->setMinimumWidth(100);
    mSpace->setMinimumHeight(100);

    mSpace->measure(View::MeasureSpec::UNSPECIFIED, View::MeasureSpec::UNSPECIFIED);
    ASSERT_EQ(100, mSpace->getMeasuredWidth());
    ASSERT_EQ(100, mSpace->getMeasuredHeight());

    mSpace->measure(200 | View::MeasureSpec::AT_MOST, 200 | View::MeasureSpec::AT_MOST);
    ASSERT_EQ(100, mSpace->getMeasuredWidth());
    ASSERT_EQ(100, mSpace->getMeasuredHeight());

    mSpace->measure(200 | View::MeasureSpec::EXACTLY, 200 | View::MeasureSpec::EXACTLY);
    ASSERT_EQ(200, mSpace->getMeasuredWidth());
    ASSERT_EQ(200, mSpace->getMeasuredHeight());
}

// --- View_MeasureSpecTest ----------------------------------------------------

TEST(ViewMeasureSpecCts, SpecMathRoundTrip) {
    using MS = View::MeasureSpec;
    const int modes[] = {MS::UNSPECIFIED, MS::EXACTLY, MS::AT_MOST};
    const int sizes[] = {0, 1, 777, 1 << 20, (1 << MS::MODE_SHIFT) - 1};
    for (int mode : modes) {
        for (int size : sizes) {
            const int spec = MS::makeMeasureSpec(size, mode);
            ASSERT_EQ(mode, MS::getMode(spec)) << "size=" << size;
            ASSERT_EQ(size, MS::getSize(spec)) << "mode=" << mode;
        }
    }
}

TEST(ViewMeasureSpecCts, ModeSizeMasking) {
    using MS = View::MeasureSpec;
    // Size occupies the low MODE_SHIFT bits; a size past the mask bleeds
    // into the mode — AOSP keeps that behavior (spec math is raw bits).
    const int spec = MS::makeMeasureSpec(300, MS::EXACTLY);
    ASSERT_EQ(MS::EXACTLY, MS::getMode(spec));
    ASSERT_EQ(300, MS::getSize(spec));
    // getMode/getSize of a raw zero spec.
    ASSERT_EQ(MS::UNSPECIFIED, MS::getMode(0));
    ASSERT_EQ(0, MS::getSize(0));
}

// --- SoundEffectConstantsTest ------------------------------------------------

TEST(SoundEffectConstantsTest, Constants) {
    // AOSP SoundEffectConstants: CLICK/LEFT/RIGHT/UP/DOWN.
    ASSERT_EQ(0, SoundEffectConstants::CLICK);
    // android-36 order (SoundEffectConstants.java:41-47): LEFT=1, UP=2,
    // RIGHT=3, DOWN=4 — the android-12 CTS order (RIGHT=2/UP=3) was
    // reordered upstream; the port matches 36.
    ASSERT_EQ(1, SoundEffectConstants::NAVIGATION_LEFT);
    ASSERT_EQ(2, SoundEffectConstants::NAVIGATION_UP);
    ASSERT_EQ(3, SoundEffectConstants::NAVIGATION_RIGHT);
    ASSERT_EQ(4, SoundEffectConstants::NAVIGATION_DOWN);
}

// Not ported: SoundEffectConstants#getContrastForSoundEnabled was removed
// upstream in android-36 — no case exists to port.

// --- CheckBoxTest (CheckBoxCts suite) ----------------------------------------
// CTS CheckBoxTest.java: 9 cases. ctor-null trio skipped like CompoundButton's
// (pointer UB, not NPE); AccessChecked/ToggleViaApi already covered by the
// CompoundButtonCts cases above; ToggleViaEmulatedTap needs touch injection.

class CheckBoxCts : public testing::Test {
protected:
    CheckBox* mCheckBox = nullptr;

    void SetUp() override {
        mCheckBox = new CheckBox(&App::getInstance());
        mCheckBox->setLayoutParams(new ViewGroup::LayoutParams(
                ViewGroup::LayoutParams::WRAP_CONTENT,
                ViewGroup::LayoutParams::WRAP_CONTENT));
        GUIEnvironment::content()->addView(mCheckBox, 0);
        pumpFor(100);
    }

    void TearDown() override {
        GUIEnvironment::content()->removeView(mCheckBox);
        delete mCheckBox;
        pumpFor(50);
    }
};

TEST_F(CheckBoxCts, Constructor) {
    // CTS builds 7 ctor forms; the port has 3 (no defStyleRes 4-arg form and
    // no DeviceDefault/Material style resources). adapted: the expressible
    // three, including the checkboxStyle defStyleAttr of the 3-arg form.
    CheckBox a(&App::getInstance());
    CheckBox b(&App::getInstance(), nullptr);
    CheckBox c(&App::getInstance(), nullptr,
               cdroid::internal::R::attr::checkboxStyle);
}

TEST_F(CheckBoxCts, Text) {
    // CTS starts from the layout-inflated hello_world text; adapted: a
    // code-built CheckBox starts empty, then the two setText forms round-trip.
    ASSERT_TRUE(std::string(mCheckBox->getText()).empty());

    mCheckBox->setText("new text");
    ASSERT_EQ("new text", std::string(mCheckBox->getText()));

    const int resId = gui_test::R::string::go;
    mCheckBox->setText(resId);
    ASSERT_EQ(App::getInstance().getString(resId), std::string(mCheckBox->getText()));
}

TEST_F(CheckBoxCts, ToggleViaPerformClick) {
    int changes = 0;
    bool lastState = false;
    mCheckBox->setOnCheckedChangeListener(
            [&changes, &lastState](CompoundButton&, bool isChecked) {
                changes++;
                lastState = isChecked;
            });
    ASSERT_EQ(0, changes);
    ASSERT_FALSE(mCheckBox->isChecked());

    // click to checked (the CTS ignores performClick's return — AOSP
    // View.performClick returns false when no OnClickListener is set)
    mCheckBox->performClick();
    ASSERT_EQ(1, changes);
    ASSERT_TRUE(lastState);
    ASSERT_TRUE(mCheckBox->isChecked());

    // click to not checked
    mCheckBox->performClick();
    ASSERT_EQ(2, changes);
    ASSERT_FALSE(lastState);
    ASSERT_FALSE(mCheckBox->isChecked());
}

}  // namespace
