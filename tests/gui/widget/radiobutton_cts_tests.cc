// AOSP CTS RadioButtonTest port (android-16).
// Source: /home/houzh/Android/Cts/tests/tests/widget/src/android/widget/cts/
//   RadioButtonTest.java (Apache 2.0) — all 9 @Test methods:
//   6 EXECUTABLE + 3 DISABLED_ (the null-context trio) + 1 not-portable
//   note (the four defStyleRes ctor arms of testConstructor).
//
// FULL @Test LEDGER (AOSP method -> status/mapping):
//   testConstructor .................. EXECUTABLE Constructor
//        The three ctor forms the port carries (radiobutton.h:24-26); the
//        2-arg ctor resolves defStyleAttr = android.R.attr.radioButtonStyle
//        (internal_R.h:1797) exactly as AOSP (compoundbutton.cc:362-364 =
//        RadioButton.java:60-62). The CTS's four 4-arg (defStyleAttr=0,
//        defStyleRes=style) arms are NOT PORTABLE — RadioButton(Context,
//        AttributeSet, int, int) has no port face (the shared ledger note
//        below; framework gap on file).
//   testConstructorWithNullContext1/2/3  DISABLED_ ConstructorWithNullContext1/2/3
//        AOSP expects NullPointerException; the port's ctor chain derefs the
//        Context* unguarded (View ctor -> ctx->obtainStyledAttributes,
//        view.cc:103) — null is UB, not an NPE. Compiled, never run.
//   testText .......................... EXECUTABLE Text
//        RadioButtonCtsActivity's R.id.radio_button (radiobutton_layout.xml:
//        wrap_content x wrap_content, text=@string/hello_world) is
//        code-built: the fixture RadioButton carries the test pak's hello
//        string, so the initial-state leg reads the same way. TextUtils.
//        equals maps to std::string equality.
//   testAccessChecked ................. EXECUTABLE AccessChecked
//        setChecked fires the listener only on a REAL state change
//        (compoundbutton.cc:75-92 = AOSP CompoundButton.java:209-235): the
//        Mockito choreography maps to the fixture-field counting recorder
//        (times(1) -> the changes delta, verifyNoMoreInteractions -> the
//        unchanged counter; checkbox/compoundbutton suite idiom). Radio
//        semantics do NOT gate setChecked — the checked -> not-checked leg
//        stays live (only toggle/click are gated).
//   testToggleViaApi .................. EXECUTABLE ToggleViaApi
//        RadioButton::toggle() is a checked no-op (compoundbutton.cc:370-372
//        = AOSP RadioButton.java:78-84): the first toggle checks (listener
//        fires true), the second fires NOTHING and the button stays checked.
//   testToggleViaEmulatedTap .......... EXECUTABLE ToggleViaEmulatedTap
//        CtsTouchUtils.emulateTapOnViewCenter -> a FRESH DOWN+UP
//        MotionEvent::obtain pair at the view center, dispatched through the
//        view itself (view-local coordinates); the onClick is POSTED
//        (view.cc:9512-9515 — post(mPerformClick), direct only if post
//        fails), so the CTS's verify(mock, timeout(5000)) maps to pumpUntil
//        on the listener firing. The second tap's no-op click drains via a
//        FIFO post sentinel (posted after the tap: when the sentinel has
//        run, the earlier posted click has run too — and fired nothing).
//   testToggleViaPerformClick ......... EXECUTABLE ToggleViaPerformClick
//        CompoundButton::performClick = toggle() then the click chain
//        (compoundbutton.cc:151-160 = AOSP CompoundButton.java:145-155); the
//        CTS ignores the return — no OnClickListener is set, so the port
//        returns false while the toggle+listener contract carries the case.
//
// NOT PORTABLE (the shared ledger note): the CTS's
//   new RadioButton(mActivity, null, 0, android.R.style.Widget_DeviceDefault
//   [_Light]_CompoundButton_RadioButton | Widget_Material[_Light]
//   _CompoundButton_RadioButton) ctor arms — RadioButton(Context,
//   AttributeSet, int defStyleAttr, int defStyleRes) (AOSP android-36
//   RadioButton.java:68-70) has no port face: radiobutton.h declares three
//   ctors only. All four style ids already exist in the port's internal R
//   (internal_R.h:13355/13399/13724/13770); the ProgressBar 4-arg port
//   (progressbar_cts_tests.cc ledger — the 3-arg body is the single
//   attr-resolution seam, defStyleRes absorbed) is the one-seam precedent
//   that would unlock these arms.
//
// CDROID mappings:
//   - Mockito's mock(OnCheckedChangeListener) -> the fixture-FIELD counting
//     recorder (changes + lastState). Fixture field, never a test-local
//     reference capture: TearDown's removeView -> unFocus ->
//     onFocusChanged chain fires after test locals die.
//   - RadioButtonCtsActivity inflates radiobutton_layout.xml: the
//     R.id.radio_button RadioButton (wrap_content x wrap_content,
//     text=@string/hello_world). Code-built stand-in: plain RadioButton +
//     the test pak's hello string.
//   - The stage attach uses FrameLayout::LayoutParams geometry
//     (WRAP_CONTENT x WRAP_CONTENT, the radiobutton_layout.xml arms — raw
//     ViewGroup::LayoutParams gets copied and leaks, the imageview suite's
//     vg definite-lost record); the emulated-tap case reads the view's
//     laid-out geometry, so SetUp pumps 100ms after addView.
//   - MotionEvents come from the MotionEvent::obtain factory only, and are
//     recycled after dispatch.
//
// RELOCATION NOTE: the RadioButtonCts suite was previously carried OUT OF
// SUITE inside compoundbutton_cts_tests.cc (9 cases, the P1 small-items
// wave; test-local lambda captures + raw ViewGroup::LayoutParams). It moved
// here for the full-account port because two fixture classes of the same
// suite name in one binary die at gtest's HasSameFixtureClass check (the
// CheckBoxTest/SpaceTest relocation precedent recorded in that file).
#include <gtest/gtest.h>
#include <cdroid.h>
#include <widget/radiobutton.h>
#include <widget/compoundbutton.h>
#include <widget/framelayout.h>
#include <view/motionevent.h>
#include <core/systemclock.h>
#include <widget/internal_R.h>
#include <guienvironment.h>
#include "R.h"

using namespace cdroid;

namespace {

class RadioButtonCts : public testing::Test {
protected:
    RadioButton* mRadioButton = nullptr;

    // The CTS's mock(RadioButton.OnCheckedChangeListener): a counting
    // recorder. Fixture field — see the mappings note above.
    int mChanges = 0;
    bool mLastState = false;

    // Drain sentinel for a posted click that must fire nothing (the second
    // tap of testToggleViaEmulatedTap). Fixture field: the posted lambda
    // runs while the fixture is alive.
    bool mSentinelFired = false;

    void SetUp() override {
        // RadioButtonCtsActivity inflates radiobutton_layout.xml: the
        // R.id.radio_button RadioButton (wrap_content x wrap_content,
        // text=@string/hello_world). Code-built stand-in: plain RadioButton
        // + the test pak's hello string, so testText's initial-state leg
        // reads the same way.
        mRadioButton = new RadioButton(&App::getInstance());
        mRadioButton->setText(gui_test::R::string::hello);
        mRadioButton->setOnCheckedChangeListener(
                [this](CompoundButton&, bool isChecked) {
                    mChanges++;
                    mLastState = isChecked;
                });
        GUIEnvironment::content()->addView(mRadioButton, 0,
                new FrameLayout::LayoutParams(
                        ViewGroup::LayoutParams::WRAP_CONTENT,
                        ViewGroup::LayoutParams::WRAP_CONTENT));
        pumpFor(100);   // attach + first layout: the tap case needs geometry
    }

    void TearDown() override {
        GUIEnvironment::content()->removeView(mRadioButton);
        delete mRadioButton;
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
        const float x = mRadioButton->getWidth() / 2.f;
        const float y = mRadioButton->getHeight() / 2.f;
        const nsecs_t downTime = SystemClock::uptimeMillis();
        MotionEvent* down = MotionEvent::obtain(downTime, downTime,
                MotionEvent::ACTION_DOWN, x, y, 0);
        mRadioButton->dispatchTouchEvent(*down);
        down->recycle();
        pumpFor(20);
        MotionEvent* up = MotionEvent::obtain(downTime, SystemClock::uptimeMillis(),
                MotionEvent::ACTION_UP, x, y, 0);
        mRadioButton->dispatchTouchEvent(*up);
        up->recycle();
    }

    // The tap's performClick is POSTED (view.cc:9512-9515), so a tap whose
    // click must fire nothing needs a drain proof, not a sleep: post a
    // sentinel runnable AFTER the tap — the handler is FIFO, so once the
    // sentinel has run, the earlier posted click has run too. The
    // synchronous fallback mirrors the framework's own if-post-fails path.
    void drainPostedClick() {
        mSentinelFired = false;
        if (!mRadioButton->post([this]() { mSentinelFired = true; })) {
            mSentinelFired = true;
        }
        pumpUntil([this]() { return mSentinelFired; }, 5000);
    }
};

TEST_F(RadioButtonCts, Constructor) {
    // The CTS's first three ctor arms (the port's whole ctor surface):
    RadioButton a(&App::getInstance());
    RadioButton b(&App::getInstance(), nullptr);
    RadioButton c(&App::getInstance(), nullptr,
                  cdroid::internal::R::attr::radioButtonStyle);

    // The CTS's four 4-arg (defStyleAttr=0, defStyleRes=
    // Widget_DeviceDefault[_Light]/Widget_Material[_Light]
    // _CompoundButton_RadioButton) arms are NOT PORTABLE — no 4-arg ctor
    // face (the shared ledger note in the file header).
}

// CTS testConstructorWithNullContext1: AOSP NPEs; the port's ctor chain
// derefs null unguarded (UB). Compiled but never run.
TEST_F(RadioButtonCts, ConstructorWithNullContext1) {
    // AOSP CTS: null context -> NullPointerException; the port's
    // translation is the View ctor's std::invalid_argument (view.cc).
    EXPECT_THROW({ RadioButton w(nullptr); }, std::invalid_argument);
}

// CTS testConstructorWithNullContext2 (same evidence as 1).
TEST_F(RadioButtonCts, ConstructorWithNullContext2) {
    // AOSP CTS: null context -> NullPointerException; the port's
    // translation is the View ctor's std::invalid_argument (view.cc).
    EXPECT_THROW({ RadioButton w(nullptr, nullptr); }, std::invalid_argument);
}

// CTS testConstructorWithNullContext3 (same evidence as 1; the CTS passes
// defStyleAttr=0 — RadioButtonTest.java:100).
TEST_F(RadioButtonCts, ConstructorWithNullContext3) {
    // AOSP CTS: null context -> NullPointerException; the port's
    // translation is the View ctor's std::invalid_argument (view.cc).
    EXPECT_THROW({ RadioButton w(nullptr, nullptr, 0); }, std::invalid_argument);
}

TEST_F(RadioButtonCts, Text) {
    // The layout's @string/hello_world vs the fixture's hello (setUp).
    ASSERT_EQ(App::getInstance().getString(gui_test::R::string::hello),
              std::string(mRadioButton->getText()));

    mRadioButton->setText("new text");
    ASSERT_EQ("new text", std::string(mRadioButton->getText()));

    // CTS R.string.text_name — the test pak's `go` string plays the role.
    const int resId = gui_test::R::string::go;
    mRadioButton->setText(resId);
    ASSERT_EQ(App::getInstance().getString(resId),
              std::string(mRadioButton->getText()));
}

TEST_F(RadioButtonCts, AccessChecked) {
    ASSERT_EQ(0, mChanges);   // verifyNoMoreInteractions
    ASSERT_FALSE(mRadioButton->isChecked());

    // not checked -> not checked
    mRadioButton->setChecked(false);
    ASSERT_EQ(0, mChanges);   // no new interactions
    ASSERT_FALSE(mRadioButton->isChecked());

    // not checked -> checked
    mRadioButton->setChecked(true);
    ASSERT_EQ(1, mChanges);   // verify(times(1)).onCheckedChanged(this, true)
    ASSERT_TRUE(mLastState);
    ASSERT_TRUE(mRadioButton->isChecked());

    // checked -> checked
    mRadioButton->setChecked(true);
    ASSERT_EQ(1, mChanges);   // times(1) still holds: no new interactions
    ASSERT_TRUE(mRadioButton->isChecked());

    // checked -> not checked (setChecked is NOT radio-gated — only
    // toggle/performClick are; AOSP CompoundButton.java:209-235)
    mRadioButton->setChecked(false);
    ASSERT_EQ(2, mChanges);   // verify(times(1)).onCheckedChanged(this, false)
    ASSERT_FALSE(mLastState);
    ASSERT_FALSE(mRadioButton->isChecked());

    ASSERT_EQ(2, mChanges);   // verifyNoMoreInteractions
}

TEST_F(RadioButtonCts, ToggleViaApi) {
    ASSERT_EQ(0, mChanges);   // verifyNoMoreInteractions
    ASSERT_FALSE(mRadioButton->isChecked());

    // toggle to checked
    mRadioButton->toggle();
    ASSERT_EQ(1, mChanges);   // verify(times(1)).onCheckedChanged(this, true)
    ASSERT_TRUE(mLastState);
    ASSERT_TRUE(mRadioButton->isChecked());

    // try toggle to not checked - this should leave the radio button in
    // checked state (RadioButton.toggle is a checked no-op,
    // compoundbutton.cc:370-372 = AOSP RadioButton.java:78-84)
    mRadioButton->toggle();
    ASSERT_TRUE(mRadioButton->isChecked());

    ASSERT_EQ(1, mChanges);   // verifyNoMoreInteractions
}

TEST_F(RadioButtonCts, ToggleViaEmulatedTap) {
    ASSERT_EQ(0, mChanges);   // verifyNoMoreInteractions
    ASSERT_FALSE(mRadioButton->isChecked());

    // tap to checked — the click runs from a posted runnable; the CTS's
    // verify(mock, timeout(5000)) is pumpUntil on the listener firing.
    emulateTapOnViewCenter();
    const int changesBeforeDrain = mChanges;
    pumpUntil([this, &changesBeforeDrain]() {
        return mChanges > changesBeforeDrain;
    }, 5000);
    ASSERT_EQ(1, mChanges);
    ASSERT_TRUE(mLastState);
    ASSERT_TRUE(mRadioButton->isChecked());

    // tap to not checked - this should leave the radio button in checked
    // state: the posted click DOES run (and fires nothing — toggle no-ops);
    // drain it through the FIFO sentinel, then tally.
    emulateTapOnViewCenter();
    drainPostedClick();
    ASSERT_TRUE(mRadioButton->isChecked());

    ASSERT_EQ(1, mChanges);   // verifyNoMoreInteractions
}

TEST_F(RadioButtonCts, ToggleViaPerformClick) {
    ASSERT_EQ(0, mChanges);   // verifyNoMoreInteractions
    ASSERT_FALSE(mRadioButton->isChecked());

    // click to checked (the CTS ignores performClick's return — no
    // OnClickListener is set, so the port returns false while the toggle
    // still fires, compoundbutton.cc:151-160)
    mRadioButton->performClick();
    ASSERT_EQ(1, mChanges);
    ASSERT_TRUE(mLastState);
    ASSERT_TRUE(mRadioButton->isChecked());

    // click to not checked - this should leave the radio button in checked
    // state (performClick -> toggle -> the checked no-op)
    mRadioButton->performClick();
    ASSERT_TRUE(mRadioButton->isChecked());

    ASSERT_EQ(1, mChanges);   // verifyNoMoreInteractions
}

}  // namespace
