// Port of AOSP CTS RatingBarTest
// (cts/tests/tests/widget/src/android/widget/cts/RatingBarTest.java,
// android-16.0.0_r4) — 8 of the 9 @Test methods EXECUTABLE.
//
// FULL @Test LEDGER (AOSP method -> status/mapping):
//   testConstructor ...................... EXECUTABLE Constructor
//        CTS builds 12 ctor forms (nine of them defStyleRes styles); the
//        port has 3 ctor forms and no DeviceDefault/Material style
//        resources — adapted to the three expressible forms.
//   testAttributesFromLayout ............. NOT-PORTABLE (test asset gap)
//        The CTS RatingBarCtsActivity layout (ratingbar_layout.xml:
//        isIndicator=false/numStars=50/rating=1.2/stepSize=0.2) is not in
//        the gui_test pak, and styled-attribute resolution only honors a
//        binary XmlBlock::Parser AttributeSet (resources.cc:591-605) — a
//        code-built AttributeSet cannot drive the XML ctor arm, so the
//        attribute values are driven programmatically instead.
//   testAccessOnRatingBarChangeListener .. EXECUTABLE AccessOnRatingBarChangeListener
//   testAccessIndicator ................. EXECUTABLE AccessIndicator
//   testAccessNumStars .................. EXECUTABLE AccessNumStars
//   testAccessRating .................... EXECUTABLE AccessRating
//        The FLT_MAX leg formerly expected red (plain float->int conversion
//        is UB); setRating now saturates explicitly like AOSP's Math.round
//        (ratingbar.cc:92-100), so the huge rating clamps up through
//        setProgress to numStars — the Java behavior.
//   testSetMax .......................... EXECUTABLE SetMax
//   testAccessStepSize .................. EXECUTABLE AccessStepSize
//   testOnInitializeAccessibilityNodeInfo  EXECUTABLE OnInitializeAccessibilityNodeInfo
//        The a11y state-description chain exists end-to-end: RatingBar::
//        onInitializeAccessibilityNodeInfoInternal (ratingbar.cc:196-212,
//        AOSP RatingBar.java:370-386) formats the framework
//        R.string.rating_label plural through PluralsMessageFormatter,
//        overwriting ProgressBar's default description (it runs after the
//        super chain); the base values/ template is the English
//        "{rating,plural, =1{One star out of {max}}other{# stars out of
//        {max}}}" (strings.xml:3502).
#include <gtest/gtest.h>
#include <cdroid.h>
#include <widget/ratingbar.h>
#include <guienvironment.h>
#include <widget/internal_R.h>
#include <view/accessibility/accessibilitynodeinfo.h>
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

// CTS testOnInitializeAccessibilityNodeInfo (RatingBarTest.java:218-243):
// the localized "{rating} of {max} stars" state description. AOSP drives a
// Locale.ENGLISH configuration context; the test env's default config
// resolves the English base values/ template. CTS's waitForIdleSync maps to
// pumpFor; the CTS `new AccessibilityNodeInfo()` maps to the pooled
// obtain()/recycle() pair (the edittext_cts idiom).
TEST_F(RatingBarCts, OnInitializeAccessibilityNodeInfo) {
    RatingBar rb(&App::getInstance());
    pumpFor(80);   // instrumentation.waitForIdleSync()
    rb.setRating(1.f);

    AccessibilityNodeInfo* info = AccessibilityNodeInfo::obtain();
    rb.onInitializeAccessibilityNodeInfo(*info);
    // fresh bar: 5 stars, step 0.5 -> max 10; rating 1.0 -> progress 2;
    // scaledMax = 10 * 0.5 = 5 -> the plural's =1 branch, {max} renders "5".
    EXPECT_EQ("One star out of 5", info->getStateDescription());
    info->recycle();

    rb.setNumStars(20);
    pumpFor(80);   // waitForIdleSync before the step re-scale
    rb.setStepSize(0.5f);
    rb.setRating(5.5f);

    info = AccessibilityNodeInfo::obtain();
    rb.onInitializeAccessibilityNodeInfo(*info);
    // numStars 20, step 0.5 -> max 40; rating 5.5 -> progress 11 (5.5 * 2
    // progress-per-star); scaledMax = 40 * 0.5 = 20 -> the other branch.
    // PluralsMessageFormatter renders the non-integral plural number with
    // one digit ("5.5") and the integral max without a tail ("20").
    EXPECT_EQ("5.5 stars out of 20", info->getStateDescription());
    info->recycle();
}

// Not ported: testAttributesFromLayout (see the file header ledger).

}  // namespace
