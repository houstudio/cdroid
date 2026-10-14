// Port of AOSP CTS RatingBarTest
// (cts/tests/tests/widget/src/android/widget/cts/RatingBarTest.java).
//
// Cases (9): ctor matrix, numStars/rating/stepSize/isIndicator accessors, the
// setMax interplay (ProgressBar clamp dance + the RatingBar max<=0 guard),
// listener set/get + fire on setRating.
//
// Not ported (named stubs):
//  - testAttributesFromLayout — the CTS RatingBarCtsActivity layout XML
//    (numStars=50/rating=1.2/stepSize=0.2) is not ported into the gui_test
//    assets; the attribute values are driven programmatically instead.
//  - testOnInitializeAccessibilityNodeInfo — a11y state description
//    ("One star out of 5" phrasing), out of scope for this suite.
//
// Expected red (ported faithfully):
//  - testAccessRating's setRating(Float.MAX_VALUE) leg — Java Math.round
//    saturates at Integer.MAX_VALUE (rating clamps up to numStars); the port's
//    float->int conversion of the rounded value is UB (x86: INT_MIN), so the
//    rating clamps down to 0.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <widget/ratingbar.h>
#include <guienvironment.h>
#include <widget/internal_R.h>
#include <climits>
#include <cfloat>

using namespace cdroid;

namespace {

class RatingBarCts : public testing::Test {
protected:
    void SetUp() override {}
    void TearDown() override { pumpFor(50); }
};

TEST_F(RatingBarCts, Constructor) {
    // CTS builds 12 ctor forms (nine of them defStyleRes styles); the port
    // has 3 ctor forms and no DeviceDefault/Material style resources.
    // adapted: the three expressible forms.
    RatingBar a(&App::getInstance());
    RatingBar b(&App::getInstance(), nullptr);
    RatingBar c(&App::getInstance(), nullptr,
                cdroid::internal::R::attr::ratingBarStyle);
}

TEST_F(RatingBarCts, AccessOnRatingBarChangeListener) {
    RatingBar rb(&App::getInstance());
    // The CTS bar has stepSize 0.2 from its layout; the same granularity is
    // set programmatically so setRating(2.2) quantizes exactly (pps = 5).
    rb.setStepSize(0.2f);
    rb.setLayoutParams(new ViewGroup::LayoutParams(200, 60));
    GUIEnvironment::content()->addView(&rb, 0);
    pumpFor(150);

    int changes = 0;
    float lastRating = -1.f;
    bool lastFromUser = true;
    RatingBar* lastBar = nullptr;
    rb.setOnRatingBarChangeListener(
            [&](RatingBar& bar, float rating, bool fromUser) {
                changes++;
                lastRating = rating;
                lastFromUser = fromUser;
                lastBar = &bar;
            });
    // assertSame(listener, ...) adapted to the std::function seam: a live
    // listener is registered (readable as non-empty).
    ASSERT_TRUE((bool) rb.getOnRatingBarChangeListener());
    ASSERT_EQ(0, changes);

    // normal value — fires exactly once, not from user
    rb.setRating(2.2f);
    pumpFor(100);
    ASSERT_EQ(1, changes);
    ASSERT_FLOAT_EQ(2.2f, lastRating);
    ASSERT_FALSE(lastFromUser);
    ASSERT_EQ(&rb, lastBar);

    // exceptional value — listener cleared: no further callbacks
    rb.setOnRatingBarChangeListener(RatingBar::OnRatingBarChangeListener());
    ASSERT_FALSE((bool) rb.getOnRatingBarChangeListener());
    rb.setRating(1.2f);
    pumpFor(100);
    ASSERT_EQ(1, changes);

    GUIEnvironment::content()->removeView(&rb);
}

TEST_F(RatingBarCts, AccessIndicator) {
    RatingBar rb(&App::getInstance());

    rb.setIsIndicator(true);
    ASSERT_TRUE(rb.isIndicator());

    rb.setIsIndicator(false);
    ASSERT_FALSE(rb.isIndicator());
}

TEST_F(RatingBarCts, AccessNumStars) {
    RatingBar rb(&App::getInstance());

    // normal value
    rb.setNumStars(20);
    ASSERT_EQ(20, rb.getNumStars());

    // invalid value - the currently set one stays
    rb.setNumStars(-10);
    ASSERT_EQ(20, rb.getNumStars());

    rb.setNumStars(INT_MAX);
    ASSERT_EQ(INT_MAX, rb.getNumStars());
}

TEST_F(RatingBarCts, AccessRating) {
    RatingBar rb(&App::getInstance());

    // normal value (fresh bar: step 0.5 -> max 10, two progress units/star)
    rb.setRating(2.0f);
    ASSERT_FLOAT_EQ(2.0f, rb.getRating());

    // exceptional value
    rb.setRating(-2.0f);
    ASSERT_FLOAT_EQ(0.0f, rb.getRating());

    // EXPECTED RED leg: AOSP Math.round saturates the huge rating to
    // Integer.MAX_VALUE, setProgress clamps to max, so the rating reads back
    // as numStars (5). The port's float->int conversion is UB instead.
    rb.setRating(FLT_MAX);
    ASSERT_FLOAT_EQ((float) rb.getNumStars(), rb.getRating());
}

TEST_F(RatingBarCts, SetMax) {
    RatingBar rb(&App::getInstance());

    // normal value
    rb.setMax(10);
    ASSERT_EQ(10, rb.getMax());

    rb.setProgress(10);

    // exceptional values — RatingBar.setMax (android-36 RatingBar.java:354)
    // ignores max <= 0, so both max and progress are untouched
    rb.setMax(-10);
    ASSERT_EQ(10, rb.getMax());
    ASSERT_EQ(10, rb.getProgress());

    rb.setMax(INT_MAX);
    ASSERT_EQ(INT_MAX, rb.getMax());
}

TEST_F(RatingBarCts, AccessStepSize) {
    RatingBar rb(&App::getInstance());

    // normal value
    rb.setStepSize(1.5f);
    const float expectedMax = rb.getNumStars() / rb.getStepSize();
    const float expectedProgress = expectedMax / rb.getMax() * rb.getProgress();
    ASSERT_EQ((int) expectedMax, rb.getMax());
    ASSERT_EQ((int) expectedProgress, rb.getProgress());
    ASSERT_FLOAT_EQ((float) rb.getNumStars() / (int) (rb.getNumStars() / 1.5f),
                    rb.getStepSize());

    const int currentMax = rb.getMax();
    const int currentProgress = rb.getProgress();
    const float currentStepSize = rb.getStepSize();
    // exceptional values — setStepSize ignores <= 0, and a step larger than
    // numStars maps to max 0 which RatingBar.setMax rejects
    rb.setStepSize(-1.5f);
    ASSERT_EQ(currentMax, rb.getMax());
    ASSERT_EQ(currentProgress, rb.getProgress());
    ASSERT_FLOAT_EQ(currentStepSize, rb.getStepSize());

    rb.setStepSize(0.f);
    ASSERT_EQ(currentMax, rb.getMax());
    ASSERT_EQ(currentProgress, rb.getProgress());
    ASSERT_FLOAT_EQ(currentStepSize, rb.getStepSize());

    rb.setStepSize(rb.getNumStars() + 0.1f);
    ASSERT_EQ(currentMax, rb.getMax());
    ASSERT_EQ(currentProgress, rb.getProgress());
    ASSERT_FLOAT_EQ(currentStepSize, rb.getStepSize());

    rb.setStepSize(FLT_MAX);
    ASSERT_EQ(currentMax, rb.getMax());
    ASSERT_EQ(currentProgress, rb.getProgress());
    ASSERT_FLOAT_EQ(currentStepSize, rb.getStepSize());
}

// Not ported: testAttributesFromLayout / testOnInitializeAccessibilityNodeInfo
// (see the file header).

}  // namespace
