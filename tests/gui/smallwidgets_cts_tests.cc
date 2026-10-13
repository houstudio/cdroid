// Port of AOSP CTS CheckedTextViewTest + ChronometerTest + ViewSwitcherTest +
// RatingBarTest + ViewStubTest core (android-12 tree) — assertion-only heads.
//
// Not ported: ctor-null trios, constructorFromAttr/Style (parser seam),
// Chronometer count-up/down timing bodies (wall-clock flaky headless — the
// start/stop + listener contract IS covered), RatingBar XML-attr variants,
// ViewStub inflate-visible pixel choreography.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <widget/checkedtextview.h>
#include <widget/chronometer.h>
#include <widget/viewswitcher.h>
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
    chrono.setLayoutParams(new ViewGroup::LayoutParams(200, 60));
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

// --- ViewSwitcher -------------------------------------------------------------

TEST_F(SmallWidgetsCts, ViewSwitcher_FactoryAndNext) {
    ViewSwitcher vs(&App::getInstance());
    int made = 0;
    ViewSwitcher::ViewFactory factory = [&made]() {
        made++;
        return new TextView(&App::getInstance());
    };
    vs.setFactory(factory);
    // The factory populates both children lazily on measure/layout.
    vs.setLayoutParams(new ViewGroup::LayoutParams(200, 100));
    GUIEnvironment::content()->addView(&vs, 0);
    pumpFor(150);
    ASSERT_GE(made, 1);
    ASSERT_NE(nullptr, vs.getNextView());
    GUIEnvironment::content()->removeView(&vs);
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
    rb.setLayoutParams(new ViewGroup::LayoutParams(200, 60));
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
