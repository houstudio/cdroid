// Port of AOSP CTS CheckedTextViewTest + ChronometerTest + RatingBarTest +
// ViewStubTest core. Sources (android-16 tree):
//   /home/houzh/Android/Cts/tests/tests/widget/src/android/widget/cts/
//     CheckedTextViewTest.java (14 @Test) / ChronometerTest.java (9 @Test).
// RETIRED 2026-10-20: ViewSwitcher_FactoryAndNext — superseded by the full
// android-16 account in viewswitcher_cts_tests.cc.
//
// Each AOSP suite is served by TWO heads: this file's coarse cases plus a
// dedicated CTS-named file (checkedtextview_cts_tests.cc /
// chronometer_cts_tests.cc, referenced as DEDICATED below). The ledgers are
// the FULL android-16 account across both heads.
//
// CheckedTextViewTest ledger (AOSP method -> status/home):
//   testConstructor ................ DEDICATED Constructor (the 3
//        expressible arms); the four 4-arg style arms are a FRAMEWORK GAP:
//        no (Context, AttributeSet, int, int) ctor in the port
//        (checkedtextview.h:41 vs AOSP CheckedTextView.java 4-arg ctor)
//   testConstructorWithNullContext1/2/3  NOTE (DEDICATED header): null
//        Context* in the port ctor chain is pointer UB, not an NPE
//   testChecked .................... DISABLED_ DEDICATED Checked (framework
//        UAF: AbsListView positionSelector keeps a dangling sel through the
//        re-layout, abslistview.cc:622)
//   testToggle ..................... EXECUTABLE here
//        CheckedTextView_CheckedAndToggle + DEDICATED Toggle
//   testDrawableStateChanged ....... EXECUTABLE DEDICATED DrawableStateChanged
//   testSetPadding ................. EXECUTABLE DEDICATED SetPadding
//   testSetCheckMarkDrawableByDrawable  EXECUTABLE DEDICATED
//        SetCheckMarkDrawableByDrawable (+ the coarse head here)
//   testSetCheckMarkDrawableById ... EXECUTABLE DEDICATED SetCheckMarkDrawableById
//   testSetCheckMarkByMixedTypes ... EXECUTABLE DEDICATED SetCheckMarkByMixedTypes
//   testAccessInstanceState ........ DISABLED_ DEDICATED (CheckedTextView
//        SavedState not ported; TextView getFreezesText also absent)
//   testCheckMarkTinting ........... EXECUTABLE DEDICATED CheckMarkTinting
//        (recording-drawable adaptation of the pixel asserts)
//   testCheckMarkTintBlendMode ..... NOTE (DEDICATED header): no BlendMode-
//        typed seam; the int-encoded setCheckMarkTintMode twin carries it
//
// ChronometerTest ledger (AOSP method -> status/home):
//   testConstructor ................ EXECUTABLE DEDICATED Constructor
//   testConstructorFromAttr ........ NOTE (DEDICATED header): the CTS app's
//        R.attr.chronometerStyle fixture is not in the gui_test assets
//   testConstructorFromStyle ....... NOTE (same style/attr fixture seam)
//   testAccessBase ................. EXECUTABLE DEDICATED AccessBase
//        (+ the coarse head here Chronometer_AccessBaseAndFormat)
//   testAccessFormat ............... EXECUTABLE DEDICATED AccessFormat
//        (+ the coarse head here)
//   testStartAndStop ............... EXECUTABLE here Chronometer_StartStopAndListener
//        (tick contract) + Chronometer_StartStopTextCadence (text cadence —
//        2026-10-20 wave; supersedes the old "wall-clock not portable" note)
//   testAccessOnChronometerTickListener  EXECUTABLE DEDICATED
//        AccessOnChronometerTickListener (+ here StartStopAndListener; the
//        sleep(1500) re-verify half rides the pump windows)
//   testCountDown .................. EXECUTABLE here Chronometer_CountDown
//        (2026-10-20 wave — pumpable: postTickOnNextSecond fires < 1s after
//        start and updateRunning dispatches the first tick immediately, so
//        AOSP's 5000ms wall-clock window shrinks to a deterministic pump)
//   testCountUp .................... EXECUTABLE here Chronometer_CountUp
//        (2026-10-20 wave, same mapping)
//
// RatingBar / ViewStub sections (below) keep their original status: the
// RatingBar XML-attr variants and the ViewStub inflate-visible pixel
// choreography remain not-portable.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <widget/checkedtextview.h>
#include <widget/chronometer.h>
#include <widget/framelayout.h>
#include <widget/ratingbar.h>
#include <view/viewstub.h>
#include <guienvironment.h>
#include <widget/internal_R.h>
#include "R.h"

using namespace cdroid;

namespace {

class SmallWidgetsCts : public testing::Test {
protected:
    void SetUp() override { }
    void TearDown() override { pumpFor(50); }
};

// --- CheckedTextView ---------------------------------------------------------

TEST_F(SmallWidgetsCts, CheckedTextView_CheckedAndToggle) {
    CheckedTextView ctv(&App::getInstance());
    ASSERT_FALSE(ctv.isChecked());
    ctv.setChecked(true);
    ASSERT_TRUE(ctv.isChecked());
    ctv.toggle();
    ASSERT_FALSE(ctv.isChecked());
}

TEST_F(SmallWidgetsCts, CheckedTextView_SetCheckMarkDrawable) {
    CheckedTextView ctv(&App::getInstance());
    Drawable* d = new ColorDrawable(0xFFFF0000);
    ctv.setCheckMarkDrawable(d);
    ASSERT_EQ(d, ctv.getCheckMarkDrawable());
}

// --- Chronometer --------------------------------------------------------------

TEST_F(SmallWidgetsCts, Chronometer_AccessBaseAndFormat) {
    Chronometer chrono(&App::getInstance());
    // AOSP: base defaults to the construction-time elapsedRealtime().
    ASSERT_GT(chrono.getBase(), 0);
    chrono.setBase(12345);
    ASSERT_EQ(12345, chrono.getBase());

    ASSERT_TRUE(chrono.getFormat().empty());
    chrono.setFormat("MM:SS");
    ASSERT_EQ("MM:SS", std::string(chrono.getFormat()));
}

TEST_F(SmallWidgetsCts, Chronometer_StartStopAndListener) {
    Chronometer chrono(&App::getInstance());
    chrono.setBase(SystemClock::elapsedRealtime());   // ticks immediately
    int ticks = 0;
    chrono.setOnChronometerTickListener([&ticks](Chronometer& c) { ticks++; });
    // updateRunning gates on isShown() — attach to the shared stage.
    chrono.setLayoutParams(new ViewGroup::LayoutParams(ViewGroup::LayoutParams::MATCH_PARENT, 60));
    GUIEnvironment::content()->addView(&chrono, 0);
    pumpFor(100);

    chrono.start();
    pumpFor(1200);
    chrono.stop();
    const int afterRun = ticks;
    ASSERT_GE(afterRun, 1);   // at least one tick ran
    pumpFor(300);
    ASSERT_EQ(afterRun, ticks);   // stopped: no more ticks
    GUIEnvironment::content()->removeView(&chrono);
    // AOSP has no isRunning() getter; stopped means no more ticks (proven above).
}

TEST_F(SmallWidgetsCts, Chronometer_StartStopTextCadence) {
    // AOSP testStartAndStop (text half): start() recomputes the text
    // immediately and at every 1s boundary while running; stop() freezes it.
    // StartStopAndListener above proves the cadence through the tick
    // listener; this head proves it on the rendered text.
    Chronometer chrono(&App::getInstance());
    // Base half a second behind: the first second boundary lands < 1s after
    // start, so one pump window crosses it deterministically.
    chrono.setBase(SystemClock::elapsedRealtime() - 500);
    // FrameLayout::LayoutParams: the content pane's own type (bare
    // ViewGroup::LayoutParams converts caller-owned and leaks).
    GUIEnvironment::content()->addView(&chrono, new FrameLayout::LayoutParams(ViewGroup::LayoutParams::MATCH_PARENT, 60));
    pumpFor(80);   // attach traversal before driving the view

    chrono.start();
    pumpFor(50);
    const std::string afterStart(chrono.getText());   // immediate recompute
    /* Pump past TWO whole-second boundaries: whatever sub-second phase the
       start snapshot landed on (the port's floor/ceil formatting of the
       500ms-behind base differs from AOSP's floor), 2500ms guarantees the
       text moves - the cadence claim under test. */
    pumpFor(2500);
    ASSERT_NE(afterStart, std::string(chrono.getText()));   // boundary crossed

    chrono.stop();   // cancels the pending tick (removeCallbacks)
    const std::string afterStop(chrono.getText());
    pumpFor(300);
    ASSERT_EQ(afterStop, std::string(chrono.getText()));   // frozen
    GUIEnvironment::content()->removeView(&chrono);
}

TEST_F(SmallWidgetsCts, Chronometer_CountDown) {
    // AOSP testCountDown: setCountDown(true) then start(); the mock listener
    // verifies atLeastOnce() over a 5000ms window. Headless mapping:
    // updateRunning dispatches the first tick immediately and
    // postTickOnNextSecond aims at the second boundary (< 1s away for a base
    // a whole second off), so a 1200ms pump carries the same evidence.
    Chronometer chrono(&App::getInstance());
    chrono.setBase(SystemClock::elapsedRealtime() + 61000);   // 61s ahead
    chrono.setCountDown(true);
    ASSERT_TRUE(chrono.isCountDown());

    int ticks = 0;
    chrono.setOnChronometerTickListener([&ticks](Chronometer&) { ticks++; });
    GUIEnvironment::content()->addView(&chrono, new FrameLayout::LayoutParams(ViewGroup::LayoutParams::MATCH_PARENT, 60));
    pumpFor(80);   // attach traversal before start

    chrono.start();
    pumpFor(1200);
    chrono.stop();
    ASSERT_GE(ticks, 1);   // AOSP: verify(atLeastOnce()).onChronometerTick
    GUIEnvironment::content()->removeView(&chrono);
}

TEST_F(SmallWidgetsCts, Chronometer_CountUp) {
    // AOSP testCountUp: setCountDown(false) then start(); atLeastOnce()
    // verify (same headless mapping as Chronometer_CountDown).
    Chronometer chrono(&App::getInstance());
    chrono.setCountDown(false);
    ASSERT_FALSE(chrono.isCountDown());
    chrono.setBase(SystemClock::elapsedRealtime() - 61000);   // 61s behind

    int ticks = 0;
    chrono.setOnChronometerTickListener([&ticks](Chronometer&) { ticks++; });
    GUIEnvironment::content()->addView(&chrono, new FrameLayout::LayoutParams(ViewGroup::LayoutParams::MATCH_PARENT, 60));
    pumpFor(80);   // attach traversal before start

    chrono.start();
    pumpFor(1200);
    chrono.stop();
    ASSERT_GE(ticks, 1);
    GUIEnvironment::content()->removeView(&chrono);
}

// --- RatingBar ------------------------------------------------------------------

TEST_F(SmallWidgetsCts, RatingBar_Accessors) {
    RatingBar rb(&App::getInstance());
    ASSERT_GT(rb.getNumStars(), 0);
    rb.setNumStars(7);
    ASSERT_EQ(7, rb.getNumStars());

    rb.setRating(3.5f);
    ASSERT_FLOAT_EQ(3.5f, rb.getRating());

    rb.setStepSize(0.5f);
    ASSERT_FLOAT_EQ(0.5f, rb.getStepSize());

    ASSERT_FALSE(rb.isIndicator());
    rb.setIsIndicator(true);
    ASSERT_TRUE(rb.isIndicator());
}

TEST_F(SmallWidgetsCts, RatingBar_ListenerFiresOnSet) {
    RatingBar rb(&App::getInstance());
    // The progress-notify chain runs on the attached/visible path — attach
    // to the shared stage like the Chronometer case.
    rb.setLayoutParams(new ViewGroup::LayoutParams(ViewGroup::LayoutParams::MATCH_PARENT, 60));
    GUIEnvironment::content()->addView(&rb, 0);
    pumpFor(150);

    int changes = 0;
    float lastRating = -1.f;
    rb.setOnRatingBarChangeListener(
            [&changes, &lastRating](RatingBar&, float rating, bool fromUser) {
                changes++;
                lastRating = rating;
            });
    rb.setRating(2.5f);
    pumpFor(100);
    GUIEnvironment::content()->removeView(&rb);
    ASSERT_GE(changes, 1);
    ASSERT_FLOAT_EQ(2.5f, lastRating);
}

// --- ViewStub -------------------------------------------------------------------

TEST_F(SmallWidgetsCts, ViewStub_LayoutResourceContract) {
    ViewStub stub(&App::getInstance());
    ASSERT_EQ(0, stub.getLayoutResource());
    stub.setLayoutResource(gui_test::R::layout::abslistview_layout);
    ASSERT_EQ(gui_test::R::layout::abslistview_layout, stub.getLayoutResource());

    // Inflated id contract: the default is NO_ID until inflated.
    ASSERT_EQ(View::NO_ID, stub.getInflatedId());
}

}  // namespace
