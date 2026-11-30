// AOSP CTS CheckBoxTest port (android-16).
// Source: /home/houzh/Android/Cts/tests/tests/widget/src/android/widget/cts/
//   CheckBoxTest.java (Apache 2.0) — all 9 @Test methods:
//   6 EXECUTABLE + 3 DISABLED_ (the null-context trio) + 1 not-portable
//   note (the four defStyleRes ctor arms of testConstructor).
//
// FULL @Test LEDGER (AOSP method -> status/mapping):
//   testConstructor .................. EXECUTABLE Constructor
//        The three ctor forms the port carries (checkbox.h:9-11); the
//        2-arg ctor resolves defStyleAttr = android.R.attr.checkboxStyle
//        exactly as AOSP (compoundbutton.cc:345-347 = CheckBox.java:62-64).
//        The CTS's four 4-arg (defStyleAttr=0, defStyleRes=style) arms are
//        NOT PORTABLE — CheckBox(Context, AttributeSet, int, int) has no
//        port face (the shared ledger note below; framework gap on file).
//   testConstructorWithNullContext1/2/3  DISABLED_ ConstructorWithNullContext1/2/3
//        AOSP expects NullPointerException; the port's ctor chain derefs the
//        Context* unguarded (View ctor -> ctx->obtainStyledAttributes,
//        view.cc:103) — null is UB, not an NPE. Compiled, never run.
//   testText .......................... EXECUTABLE Text
//        CheckBoxCtsActivity's R.id.check_box (checkbox_layout.xml:
//        wrap_content x wrap_content, text=@string/hello_world) is
//        code-built: the fixture CheckBox carries the test pak's hello
//        string (radiobutton suite precedent); TextUtils.equals maps to
//        std::string equality.
//   testAccessChecked ................. EXECUTABLE AccessChecked
//        The Mockito listener choreography maps to the fixture-field
//        counting recorder (times(1) -> the changes delta,
//        verifyNoMoreInteractions -> the unchanged counter;
//        compoundbutton suite idiom).
//   testToggleViaApi .................. EXECUTABLE ToggleViaApi
//        CompoundButton::toggle() == setChecked(!mChecked)
//        (compoundbutton.cc:98-100) — unlike RadioButton, CheckBox toggles
//        BOTH ways; both AOSP legs stay live.
//   testToggleViaEmulatedTap .......... EXECUTABLE ToggleViaEmulatedTap
//        CtsTouchUtils.emulateTapOnViewCenter -> a FRESH DOWN+UP
//        MotionEvent::obtain pair at the view center, dispatched through
//        the view itself (view-local coordinates; radiobutton suite
//        precedent); the posted onClick drains via pumpUntil — the
//        verify(mock, timeout(5000)) analog.
//   testToggleViaPerformClick ......... EXECUTABLE ToggleViaPerformClick
//        (the CTS ignores performClick's return value — no
//        OnClickListener is set, so the port returns false while the
//        toggle+listener contract carries the case, compoundbutton.cc:151)
//
// NOT PORTABLE (the shared ledger note): the CTS's
//   new CheckBox(mActivity, null, 0, android.R.style.Widget_DeviceDefault
//   [_Light]_CompoundButton_CheckBox | Widget_Material[_Light]
//   _CompoundButton_CheckBox) ctor arms — CheckBox(Context, AttributeSet,
//   int defStyleAttr, int defStyleRes) (AOSP android-36 CheckBox.java:70-71)
//   has no port face: checkbox.h declares three ctors only. All four style
//   ids already exist in the port's internal R (internal_R.h:13354/13398/
//   13723/13769); the ProgressBar 4-arg port (progressbar_cts_tests.cc
//   ledger — the 3-arg body is the single attr-resolution seam, defStyleRes
//   absorbed) is the one-seam precedent that would unlock these arms.
//
// CDROID mappings:
//   - Mockito's mock(OnCheckedChangeListener) -> the fixture-FIELD counting
//     recorder (changes + lastState). Fixture field, never a test-local
//     reference capture: TearDown's removeView -> unFocus ->
//     onFocusChanged chain fires after test locals die.
//   - The stage attach uses FrameLayout::LayoutParams geometry
//     (WRAP_CONTENT x WRAP_CONTENT, the checkbox_layout.xml arms — raw
//     ViewGroup::LayoutParams gets copied and leaks, the imageview suite's
//     vg definite-lost record); the emulated-tap case reads the view's
//     laid-out geometry, so SetUp pumps 100ms after addView.
//   - MotionEvents come from the MotionEvent::obtain factory only, and are
//     recycled after dispatch.
//
// RELOCATION NOTE: the CheckBoxCts suite was previously carried OUT OF SUITE
// inside compoundbutton_cts_tests.cc (3 cases, the P1 small-items wave). It
// moved here for the full 9-case port because two fixture classes of the
// same suite name in one binary die at gtest's HasSameFixtureClass check
// (the view_measurespec relocation precedent recorded in that file).
#include <gtest/gtest.h>
#include <memory>
#include <cdroid.h>
#include <widget/checkbox.h>
#include <widget/compoundbutton.h>
#include <widget/framelayout.h>
#include <view/motionevent.h>
#include <core/systemclock.h>
#include <widget/internal_R.h>
#include <guienvironment.h>
#include "R.h"

using namespace cdroid;

namespace {

class CheckBoxCts : public testing::Test {
protected:
    CheckBox* mCheckBox = nullptr;

    // The CTS's Mockito mock(CheckBox.OnCheckedChangeListener): a counting
    // recorder. Fixture field — see the mappings note above.
    int mChanges = 0;
    bool mLastState = false;

    void SetUp() override {
        // CheckBoxCtsActivity inflates checkbox_layout.xml: the R.id.check_box
        // CheckBox (wrap_content x wrap_content, text=@string/hello_world).
        // Code-built stand-in: plain CheckBox + the test pak's hello string,
        // so testText's initial-state leg reads the same way.
        mCheckBox = new CheckBox(&App::getInstance());
        mCheckBox->setText(gui_test::R::string::hello);
        mCheckBox->setOnCheckedChangeListener(
                [this](CompoundButton&, bool isChecked) {
                    mChanges++;
                    mLastState = isChecked;
                });
        GUIEnvironment::content()->addView(mCheckBox, 0,
                new FrameLayout::LayoutParams(
                        ViewGroup::LayoutParams::WRAP_CONTENT,
                        ViewGroup::LayoutParams::WRAP_CONTENT));
        pumpFor(100);   // attach + first layout: the tap case needs geometry
    }

    void TearDown() override {
        GUIEnvironment::content()->removeView(mCheckBox);
        delete mCheckBox;
        pumpFor(50);
    }

    // Mockito reset(mockCheckedChangeListener).
    void resetListener() {
        mChanges = 0;
        mLastState = false;
    }

    // CtsTouchUtils.emulateTapOnViewCenter: DOWN + UP at the view's center,
    // dispatched through the view itself (view-local coordinates). Fresh
    // MotionEvent::obtain instances, recycled after dispatch.
    void emulateTapOnViewCenter() {
        const float x = mCheckBox->getWidth() / 2.f;
        const float y = mCheckBox->getHeight() / 2.f;
        const nsecs_t downTime = SystemClock::uptimeMillis();
        MotionEvent* down = MotionEvent::obtain(downTime, downTime,
                MotionEvent::ACTION_DOWN, x, y, 0);
        mCheckBox->dispatchTouchEvent(*down);
        down->recycle();
        pumpFor(20);
        MotionEvent* up = MotionEvent::obtain(downTime, SystemClock::uptimeMillis(),
                MotionEvent::ACTION_UP, x, y, 0);
        mCheckBox->dispatchTouchEvent(*up);
        up->recycle();
    }
};

TEST_F(CheckBoxCts, Constructor) {
    // The CTS's first three ctor arms (the port's whole ctor surface):
    CheckBox a(&App::getInstance());
    CheckBox b(&App::getInstance(), nullptr);
    CheckBox c(&App::getInstance(), nullptr,
               cdroid::internal::R::attr::checkboxStyle);

    // The CTS's four 4-arg (defStyleAttr=0, defStyleRes=
    // Widget_DeviceDefault[_Light]/Widget_Material[_Light]_
    // CompoundButton_CheckBox) arms are NOT PORTABLE — no 4-arg ctor face
    // (the shared ledger note in the file header).
}

// CTS testConstructorWithNullContext1: AOSP NPEs; the port's ctor chain
// derefs null unguarded (UB). Compiled but never run.
TEST_F(CheckBoxCts, ConstructorWithNullContext1) {
    // AOSP CTS: null context -> NullPointerException; the port's
    // translation is the View ctor's std::invalid_argument (view.cc).
    EXPECT_THROW({ CheckBox w(nullptr); }, std::invalid_argument);
}

// CTS testConstructorWithNullContext2 (same evidence as 1).
TEST_F(CheckBoxCts, ConstructorWithNullContext2) {
    // AOSP CTS: null context -> NullPointerException; the port's
    // translation is the View ctor's std::invalid_argument (view.cc).
    EXPECT_THROW({ CheckBox w(nullptr, nullptr); }, std::invalid_argument);
}

// CTS testConstructorWithNullContext3 (same evidence as 1).
TEST_F(CheckBoxCts, ConstructorWithNullContext3) {
    // AOSP CTS: null context -> NullPointerException; the port's
    // translation is the View ctor's std::invalid_argument (view.cc).
    EXPECT_THROW({ CheckBox w(nullptr, nullptr, -1); }, std::invalid_argument);
}

TEST_F(CheckBoxCts, Text) {
    // The layout's @string/hello_world vs the fixture's hello (setUp).
    ASSERT_EQ(App::getInstance().getString(gui_test::R::string::hello),
              std::string(mCheckBox->getText()));

    mCheckBox->setText("new text");
    ASSERT_EQ("new text", std::string(mCheckBox->getText()));

    // CTS R.string.text_name — the test pak's `go` string plays the role.
    const int resId = gui_test::R::string::go;
    mCheckBox->setText(resId);
    ASSERT_EQ(App::getInstance().getString(resId),
              std::string(mCheckBox->getText()));
}

TEST_F(CheckBoxCts, AccessChecked) {
    ASSERT_EQ(0, mChanges);   // verifyNoMoreInteractions
    ASSERT_FALSE(mCheckBox->isChecked());

    // not checked -> not checked
    mCheckBox->setChecked(false);
    ASSERT_EQ(0, mChanges);   // no new interactions
    ASSERT_FALSE(mCheckBox->isChecked());

    // not checked -> checked
    mCheckBox->setChecked(true);
    ASSERT_EQ(1, mChanges);   // verify(times(1)).onCheckedChanged(this, true)
    ASSERT_TRUE(mLastState);
    ASSERT_TRUE(mCheckBox->isChecked());

    // checked -> checked
    mCheckBox->setChecked(true);
    ASSERT_EQ(1, mChanges);   // times(1) still holds: no new interactions
    ASSERT_TRUE(mCheckBox->isChecked());

    // checked -> not checked
    mCheckBox->setChecked(false);
    ASSERT_EQ(2, mChanges);   // verify(times(1)).onCheckedChanged(this, false)
    ASSERT_FALSE(mLastState);
    ASSERT_FALSE(mCheckBox->isChecked());

    ASSERT_EQ(2, mChanges);   // verifyNoMoreInteractions
}

TEST_F(CheckBoxCts, ToggleViaApi) {
    ASSERT_EQ(0, mChanges);   // verifyNoMoreInteractions
    ASSERT_FALSE(mCheckBox->isChecked());

    // toggle to checked
    mCheckBox->toggle();
    ASSERT_EQ(1, mChanges);   // verify(times(1)).onCheckedChanged(this, true)
    ASSERT_TRUE(mLastState);
    ASSERT_TRUE(mCheckBox->isChecked());

    // toggle to not checked (CheckBox toggles both ways — no RadioButton
    // checked no-op override here)
    mCheckBox->toggle();
    ASSERT_EQ(2, mChanges);   // verify(times(1)).onCheckedChanged(this, false)
    ASSERT_FALSE(mLastState);
    ASSERT_FALSE(mCheckBox->isChecked());

    ASSERT_EQ(2, mChanges);   // verifyNoMoreInteractions
}

TEST_F(CheckBoxCts, ToggleViaEmulatedTap) {
    ASSERT_EQ(0, mChanges);   // verifyNoMoreInteractions
    ASSERT_FALSE(mCheckBox->isChecked());

    // tap to checked — the click runs from a posted runnable; the CTS's
    // verify(mock, timeout(5000)) is pumpUntil on the listener firing.
    emulateTapOnViewCenter();
    const int changesBeforeDrain = mChanges;
    pumpUntil([this, &changesBeforeDrain]() {
        return mChanges > changesBeforeDrain;
    }, 5000);
    ASSERT_EQ(1, mChanges);
    ASSERT_TRUE(mLastState);
    ASSERT_TRUE(mCheckBox->isChecked());

    // tap to not checked
    emulateTapOnViewCenter();
    pumpUntil([this]() {
        return mChanges > 1;
    }, 5000);
    ASSERT_EQ(2, mChanges);
    ASSERT_FALSE(mLastState);
    ASSERT_FALSE(mCheckBox->isChecked());

    ASSERT_EQ(2, mChanges);   // verifyNoMoreInteractions
}

TEST_F(CheckBoxCts, ToggleViaPerformClick) {
    ASSERT_EQ(0, mChanges);   // verifyNoMoreInteractions
    ASSERT_FALSE(mCheckBox->isChecked());

    // click to checked (the CTS ignores performClick's return — no
    // OnClickListener is set, so the port returns false while the toggle
    // still fires, compoundbutton.cc:151-160)
    mCheckBox->performClick();
    ASSERT_EQ(1, mChanges);
    ASSERT_TRUE(mLastState);
    ASSERT_TRUE(mCheckBox->isChecked());

    // click to not checked
    mCheckBox->performClick();
    ASSERT_EQ(2, mChanges);
    ASSERT_FALSE(mLastState);
    ASSERT_FALSE(mCheckBox->isChecked());

    ASSERT_EQ(2, mChanges);   // verifyNoMoreInteractions
}

}  // namespace
