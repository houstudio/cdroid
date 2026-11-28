// Port of AOSP CTS (android-16) metric-affecting value spans:
//   - MetricAffectingSpanTest — the getUnderlying()/wrap() contract for the
//     metric-span arm.
//   - StyleSpanTest, AbsoluteSizeSpanTest, RelativeSizeSpanTest,
//     ScaleXSpanTest, SubscriptSpanTest, SuperscriptSpanTest — the six
//     value-span suites (ctor/getter + updateMeasureState/updateDrawState).
//
// Parcel surface (writeToParcel/parcel ctor/getSpanTypeId/describeContents)
// landed with the span-parcel wave (commit 5221b632c): those CTS cases are
// real round-trip ports below (write, setDataPosition(0), re-construct from
// the parcel — the Parcel-ctor face).
//
// The @Test(expected=NullPointerException) *Null variants (StyleSpan/
// AbsoluteSizeSpan/RelativeSizeSpan/ScaleXSpan/SubscriptSpan/SuperscriptSpan
// testUpdateMeasureStateNull + testUpdateDrawStateNull) pass a null
// TextPaint; the port's update hooks take TextPaint& (a reference), so a
// null paint is not a representable call — those cases are omitted.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <core/typeface.h>
#include <text/parcelablespan.h>
#include <text/style/metricaffectingspan.h>
#include <text/textpaint.h>

using namespace cdroid;

namespace {

class MyMetricAffectingSpan : public MetricAffectingSpan {
public:
    void updateMeasureState(TextPaint& p) const override {}
    void updateDrawState(TextPaint& tp) const override {}
};

// Port of testGetUnderlying.
TEST(MetricSpansCts, MetricAffectingSpanGetUnderlying) {
    MetricAffectingSpan* metricAffectingSpan = new MyMetricAffectingSpan();
    ASSERT_EQ(metricAffectingSpan, metricAffectingSpan->getUnderlying());
    delete metricAffectingSpan;

    metricAffectingSpan = new SuperscriptSpan();
    CharacterStyle* result = CharacterStyle::wrap(metricAffectingSpan);
    ASSERT_NE(nullptr, result);
    ASSERT_NE(nullptr, dynamic_cast<MetricAffectingSpan*>(result));
    ASSERT_EQ(metricAffectingSpan, result->getUnderlying());
    delete result;
    delete metricAffectingSpan;
}

// ---- StyleSpan (StyleSpanTest) ----

// Port of testConstructor (the parcel round-trip inside the AOSP try block
// is covered by the WriteToParcel case below).
TEST(MetricSpansCts, StyleSpanConstructor) {
    StyleSpan styleSpan(2);
    StyleSpan negative(-2);
    (void) styleSpan; (void) negative;
}

// Port of testGetStyle.
TEST(MetricSpansCts, StyleSpanGetStyle) {
    StyleSpan styleSpan(2);
    ASSERT_EQ(2, styleSpan.getStyle());

    StyleSpan negative(-2);
    ASSERT_EQ(-2, negative.getStyle());
}

// Port of testGetFontWeightAdjustment.
TEST(MetricSpansCts, StyleSpanGetFontWeightAdjustment) {
    StyleSpan styleSpan(2, 300);
    ASSERT_EQ(300, styleSpan.getFontWeightAdjustment());
}

// Port of testUpdateMeasureState_withStyle.
// DEFERRED (framework/font-map): the DEFAULT family here (FZLanTingHei-R)
// ships a single regular weight, so Typeface::create(face, BOLD) resolves a
// style-0 face and apply() takes the faithful fake-bold path — the CTS
// getStyle()==BOLD assert assumes the platform DEFAULT family has a real
// bold face (Roboto does). Re-enable when the system font map gains weights.
TEST(MetricSpansCts, DISABLED_StyleSpanUpdateMeasureState_withStyle) {
    StyleSpan styleSpan(Typeface::BOLD);

    TextPaint tp;
    Typeface* tf = Typeface::defaultFromStyle(Typeface::NORMAL);
    tp.setTypeface(tf);

    ASSERT_NE(nullptr, tp.getTypeface());
    ASSERT_EQ(Typeface::NORMAL, tp.getTypeface()->getStyle());

    styleSpan.updateMeasureState(tp);

    ASSERT_NE(nullptr, tp.getTypeface());
    ASSERT_EQ(Typeface::BOLD, tp.getTypeface()->getStyle());
}

// Port of testUpdateMeasureState_withFontWeightAdjustment — DEFERRED: the
// port's StyleSpan::apply() ignores the adjustment
// (AOSP android-36 clamps old weight + adjustment into [FONT_WEIGHT_MIN,
// FONT_WEIGHT_MAX] and creates that weight), so the face keeps the plain
// bold weight instead of FONT_WEIGHT_MAX.
// DEFERRED (framework): the port's StyleSpan carries the adjustment ctor and
// getFontWeightAdjustment(), but StyleSpan::apply (metricaffectingspan.cc)
// IGNORES the weight parameter — android-36 clamps old weight + adjustment
// into [FONT_WEIGHT_MIN, MAX] and resolves via a weight-aware
// Typeface::create(family, weight, italic) the port does not have. Porting
// the arm is queued with the typeface weight-axis work.
TEST(MetricSpansCts, DISABLED_StyleSpanUpdateMeasureState_withFontWeightAdjustment) {
    StyleSpan styleSpan(Typeface::BOLD, 300);

    TextPaint tp;
    Typeface* tf = Typeface::defaultFromStyle(Typeface::NORMAL);
    tp.setTypeface(tf);

    ASSERT_NE(nullptr, tp.getTypeface());
    ASSERT_EQ(Typeface::NORMAL, tp.getTypeface()->getStyle());

    styleSpan.updateMeasureState(tp);

    ASSERT_NE(nullptr, tp.getTypeface());
    ASSERT_EQ(Typeface::BOLD, tp.getTypeface()->getStyle());
    ASSERT_EQ(FontStyle::FONT_WEIGHT_MAX, tp.getTypeface()->getWeight());
}

// Port of testUpdateDrawState_withStyle.
TEST(MetricSpansCts, DISABLED_StyleSpanUpdateDrawState_withStyle) {
    StyleSpan styleSpan(Typeface::BOLD);

    TextPaint tp;
    Typeface* tf = Typeface::defaultFromStyle(Typeface::NORMAL);
    tp.setTypeface(tf);

    ASSERT_NE(nullptr, tp.getTypeface());
    ASSERT_EQ(Typeface::NORMAL, tp.getTypeface()->getStyle());

    styleSpan.updateDrawState(tp);

    ASSERT_NE(nullptr, tp.getTypeface());
    ASSERT_EQ(Typeface::BOLD, tp.getTypeface()->getStyle());
}

// Port of testUpdateDrawState_withFontWeightAdjustment (same deferral as
// the measure variant: apply() ignores the weight adjustment).
TEST(MetricSpansCts, DISABLED_StyleSpanUpdateDrawState_withFontWeightAdjustment) {
    StyleSpan styleSpan(Typeface::BOLD, 300);

    TextPaint tp;
    Typeface* tf = Typeface::defaultFromStyle(Typeface::NORMAL);
    tp.setTypeface(tf);

    ASSERT_NE(nullptr, tp.getTypeface());
    ASSERT_EQ(Typeface::NORMAL, tp.getTypeface()->getStyle());

    styleSpan.updateDrawState(tp);

    ASSERT_NE(nullptr, tp.getTypeface());
    ASSERT_EQ(Typeface::BOLD, tp.getTypeface()->getStyle());
    ASSERT_EQ(FontStyle::FONT_WEIGHT_MAX, tp.getTypeface()->getWeight());
}

// Port of testDescribeContents / testGetSpanTypeId / testWriteToParcel
// (the parcel face is per-class, android-36 field-for-field).
TEST(MetricSpansCts, StyleSpanDescribeContents) {
    StyleSpan styleSpan(Typeface::BOLD);
    styleSpan.describeContents();
}

TEST(MetricSpansCts, StyleSpanGetSpanTypeId) {
    StyleSpan styleSpan(Typeface::BOLD);
    styleSpan.getSpanTypeId();
}

TEST(MetricSpansCts, StyleSpanWriteToParcel) {
    cdroid::Parcel parcel;
    StyleSpan styleSpan(Typeface::BOLD);
    styleSpan.writeToParcel(parcel, 0);
    parcel.setDataPosition(0);
    StyleSpan newSpan(parcel);
    EXPECT_EQ(Typeface::BOLD, newSpan.getStyle());
}

// ---- AbsoluteSizeSpan (AbsoluteSizeSpanTest) ----

// Port of testConstructor (parcel round-trip half dropped — see the
// WriteToParcel case below).
TEST(MetricSpansCts, AbsoluteSizeSpanConstructor) {
    AbsoluteSizeSpan zero(0);
    AbsoluteSizeSpan negative(-5);
    AbsoluteSizeSpan ten(10);
    (void) zero; (void) negative; (void) ten;
}

// Port of testGetSize.
TEST(MetricSpansCts, AbsoluteSizeSpanGetSize) {
    AbsoluteSizeSpan absoluteSizeSpan(5);
    ASSERT_EQ(5, absoluteSizeSpan.getSize());

    AbsoluteSizeSpan negative(-5);
    ASSERT_EQ(-5, negative.getSize());
}

// Port of testGetDip.
TEST(MetricSpansCts, AbsoluteSizeSpanGetDip) {
    AbsoluteSizeSpan absoluteSizeSpan(5);
    ASSERT_FALSE(absoluteSizeSpan.getDip());

    AbsoluteSizeSpan dip(5, true);
    ASSERT_TRUE(dip.getDip());
}

// Port of testUpdateMeasureState.
TEST(MetricSpansCts, AbsoluteSizeSpanUpdateMeasureState) {
    AbsoluteSizeSpan absoluteSizeSpan(1);

    TextPaint tp;
    absoluteSizeSpan.updateMeasureState(tp);
    ASSERT_FLOAT_EQ(1.0f, tp.getTextSize());

    AbsoluteSizeSpan ten(10);
    ten.updateMeasureState(tp);
    ASSERT_FLOAT_EQ(10.0f, tp.getTextSize());
}

// Port of testUpdateDrawState.
TEST(MetricSpansCts, AbsoluteSizeSpanUpdateDrawState) {
    AbsoluteSizeSpan absoluteSizeSpan(2);

    TextPaint tp;
    absoluteSizeSpan.updateDrawState(tp);
    ASSERT_FLOAT_EQ(2.0f, tp.getTextSize());

    AbsoluteSizeSpan twenty(20);
    twenty.updateDrawState(tp);
    ASSERT_FLOAT_EQ(20.0f, tp.getTextSize());
}

// Port of testDescribeContents / testGetSpanTypeId / testWriteToParcel
// (the parcel face is per-class, android-36 field-for-field).
TEST(MetricSpansCts, AbsoluteSizeSpanDescribeContents) {
    AbsoluteSizeSpan absoluteSizeSpan(2);
    absoluteSizeSpan.describeContents();
}

TEST(MetricSpansCts, AbsoluteSizeSpanGetSpanTypeId) {
    AbsoluteSizeSpan absoluteSizeSpan(2);
    absoluteSizeSpan.getSpanTypeId();
}

TEST(MetricSpansCts, AbsoluteSizeSpanWriteToParcel) {
    // AOSP obtains a fresh parcel per arm (Parcel.obtain/recycle pairs).
    {
        cdroid::Parcel parcel;
        AbsoluteSizeSpan asp(2);
        asp.writeToParcel(parcel, 0);
        parcel.setDataPosition(0);
        AbsoluteSizeSpan absoluteSizeSpan(parcel);
        EXPECT_EQ(2, absoluteSizeSpan.getSize());
    }

    {
        cdroid::Parcel parcel;
        AbsoluteSizeSpan asp(-5);
        asp.writeToParcel(parcel, 0);
        parcel.setDataPosition(0);
        AbsoluteSizeSpan absoluteSizeSpan(parcel);
        EXPECT_EQ(-5, absoluteSizeSpan.getSize());
    }
}

// ---- RelativeSizeSpan (RelativeSizeSpanTest) ----

// Port of testConstructor (parcel round-trip half dropped — see the
// WriteToParcel case below).
TEST(MetricSpansCts, RelativeSizeSpanConstructor) {
    RelativeSizeSpan relativeSizeSpan(1.0f);
    RelativeSizeSpan negative(-1.0f);
    (void) relativeSizeSpan; (void) negative;
}

// Port of testGetSizeChange.
TEST(MetricSpansCts, RelativeSizeSpanGetSizeChange) {
    RelativeSizeSpan relativeSizeSpan(2.0f);
    ASSERT_FLOAT_EQ(2.0f, relativeSizeSpan.getSizeChange());

    RelativeSizeSpan negative(-2.0f);
    ASSERT_FLOAT_EQ(-2.0f, negative.getSizeChange());
}

// Port of testUpdateMeasureState.
TEST(MetricSpansCts, RelativeSizeSpanUpdateMeasureState) {
    const float proportion = 3.0f;
    RelativeSizeSpan relativeSizeSpan(proportion);

    TextPaint tp;
    tp.setTextSize(2.0f);
    relativeSizeSpan.updateMeasureState(tp);
    ASSERT_FLOAT_EQ(2.0f * proportion, tp.getTextSize());

    // setTextSize, the value must >0, so set to negative is useless.
    // (The port's setTextSize stores non-positive sizes too; the assert
    // reads the stored size back, so it holds either way.)
    tp.setTextSize(-3.0f);
    const float oldSize = tp.getTextSize();
    relativeSizeSpan.updateMeasureState(tp);
    ASSERT_FLOAT_EQ(oldSize * proportion, tp.getTextSize());
}

// Port of testUpdateDrawState.
TEST(MetricSpansCts, RelativeSizeSpanUpdateDrawState) {
    const float proportion = 3.0f;
    RelativeSizeSpan relativeSizeSpan(proportion);

    TextPaint tp;
    tp.setTextSize(2.0f);
    const float oldSize = tp.getTextSize();
    relativeSizeSpan.updateDrawState(tp);
    ASSERT_FLOAT_EQ(oldSize * proportion, tp.getTextSize());

    // setTextSize, the value must >0, so set to negative is useless.
    tp.setTextSize(-3.0f);
    const float oldSize2 = tp.getTextSize();
    relativeSizeSpan.updateDrawState(tp);
    ASSERT_FLOAT_EQ(oldSize2 * proportion, tp.getTextSize());
}

// Port of testDescribeContents / testGetSpanTypeId / testWriteToParcel
// (the parcel face is per-class, android-36 field-for-field).
TEST(MetricSpansCts, RelativeSizeSpanDescribeContents) {
    RelativeSizeSpan relativeSizeSpan(2.0f);
    relativeSizeSpan.describeContents();
}

TEST(MetricSpansCts, RelativeSizeSpanGetSpanTypeId) {
    RelativeSizeSpan relativeSizeSpan(2.0f);
    relativeSizeSpan.getSpanTypeId();
}

TEST(MetricSpansCts, RelativeSizeSpanWriteToParcel) {
    cdroid::Parcel parcel;
    const float proportion = 3.0f;
    RelativeSizeSpan relativeSizeSpan(proportion);
    relativeSizeSpan.writeToParcel(parcel, 0);
    parcel.setDataPosition(0);
    RelativeSizeSpan newSpan(parcel);
    EXPECT_FLOAT_EQ(proportion, newSpan.getSizeChange());
}

// ---- ScaleXSpan (ScaleXSpanTest) ----

// Port of testConstructor (parcel round-trip half dropped — see the
// WriteToParcel case below).
TEST(MetricSpansCts, ScaleXSpanConstructor) {
    ScaleXSpan scaleXSpan(1.5f);
    ScaleXSpan negative(-2.5f);
    (void) scaleXSpan; (void) negative;
}

// Port of testUpdateDrawState.
TEST(MetricSpansCts, ScaleXSpanUpdateDrawState) {
    const float proportion = 3.0f;
    ScaleXSpan scaleXSpan(proportion);

    TextPaint tp;
    tp.setTextScaleX(2.0f);
    scaleXSpan.updateDrawState(tp);
    ASSERT_FLOAT_EQ(2.0f * proportion, tp.getTextScaleX());

    tp.setTextScaleX(-3.0f);
    scaleXSpan.updateDrawState(tp);
    ASSERT_FLOAT_EQ(-3.0f * proportion, tp.getTextScaleX());
}

// Port of testUpdateMeasureState.
TEST(MetricSpansCts, ScaleXSpanUpdateMeasureState) {
    const float proportion = 3.0f;
    ScaleXSpan scaleXSpan(proportion);

    TextPaint tp;
    tp.setTextScaleX(2.0f);
    scaleXSpan.updateMeasureState(tp);
    ASSERT_FLOAT_EQ(2.0f * proportion, tp.getTextScaleX());

    tp.setTextScaleX(-3.0f);
    scaleXSpan.updateMeasureState(tp);
    ASSERT_FLOAT_EQ(-3.0f * proportion, tp.getTextScaleX());
}

// Port of testGetScaleX.
TEST(MetricSpansCts, ScaleXSpanGetScaleX) {
    ScaleXSpan scaleXSpan(5.0f);
    ASSERT_FLOAT_EQ(5.0f, scaleXSpan.getScaleX());

    ScaleXSpan negative(-5.0f);
    ASSERT_FLOAT_EQ(-5.0f, negative.getScaleX());
}

// Port of testDescribeContents / testGetSpanTypeId / testWriteToParcel
// (the parcel face is per-class, android-36 field-for-field).
TEST(MetricSpansCts, ScaleXSpanDescribeContents) {
    ScaleXSpan scaleXSpan(5.0f);
    scaleXSpan.describeContents();
}

TEST(MetricSpansCts, ScaleXSpanGetSpanTypeId) {
    ScaleXSpan scaleXSpan(5.0f);
    scaleXSpan.getSpanTypeId();
}

TEST(MetricSpansCts, ScaleXSpanWriteToParcel) {
    cdroid::Parcel parcel;
    const float proportion = 3.0f;
    ScaleXSpan scaleXSpan(proportion);
    scaleXSpan.writeToParcel(parcel, 0);
    parcel.setDataPosition(0);
    ScaleXSpan newSpan(parcel);
    EXPECT_FLOAT_EQ(proportion, newSpan.getScaleX());
}

// ---- SubscriptSpan (SubscriptSpanTest) ----

// Port of testConstructor (parcel round-trip half dropped — see the
// WriteToParcel case below).
TEST(MetricSpansCts, SubscriptSpanConstructor) {
    SubscriptSpan subscriptSpan;
    (void) subscriptSpan;
}

// Port of testUpdateMeasureState.
TEST(MetricSpansCts, SubscriptSpanUpdateMeasureState) {
    // the expected result is: tp.baselineShift -= (int) (tp.ascent() / 2)
    SubscriptSpan subscriptSpan;

    TextPaint tp;
    const float ascent = tp.ascent();
    const int baselineShift = 100;
    tp.baselineShift = baselineShift;

    subscriptSpan.updateMeasureState(tp);
    ASSERT_EQ(baselineShift - (int) (ascent / 2), tp.baselineShift);
}

// Port of testUpdateDrawState.
TEST(MetricSpansCts, SubscriptSpanUpdateDrawState) {
    // the expected result is: tp.baselineShift -= (int) (tp.ascent() / 2)
    SubscriptSpan subscriptSpan;

    TextPaint tp;
    const float ascent = tp.ascent();
    const int baselineShift = 50;
    tp.baselineShift = baselineShift;

    subscriptSpan.updateDrawState(tp);
    ASSERT_EQ(baselineShift - (int) (ascent / 2), tp.baselineShift);
}

// Port of testDescribeContents / testGetSpanTypeId / testWriteToParcel
// (the parcel face is per-class, android-36 field-for-field).
TEST(MetricSpansCts, SubscriptSpanDescribeContents) {
    SubscriptSpan subscriptSpan;
    subscriptSpan.describeContents();
}

TEST(MetricSpansCts, SubscriptSpanGetSpanTypeId) {
    SubscriptSpan subscriptSpan;
    subscriptSpan.getSpanTypeId();
}

TEST(MetricSpansCts, SubscriptSpanWriteToParcel) {
    // State-less span: AOSP writes, rewinds and constructs back, asserting
    // nothing (no observable state) — the round-trip completing is the test.
    cdroid::Parcel parcel;
    SubscriptSpan subscriptSpan;
    subscriptSpan.writeToParcel(parcel, 0);
    parcel.setDataPosition(0);
    SubscriptSpan fromParcel(parcel);
    (void) fromParcel;
}

// ---- SuperscriptSpan (SuperscriptSpanTest) ----

// Port of testConstructor (parcel round-trip half dropped — see the
// WriteToParcel case below).
TEST(MetricSpansCts, SuperscriptSpanConstructor) {
    SuperscriptSpan superscriptSpan;
    (void) superscriptSpan;
}

// Port of testUpdateMeasureState.
TEST(MetricSpansCts, SuperscriptSpanUpdateMeasureState) {
    // the expected result is: tp.baselineShift += (int) (tp.ascent() / 2)
    SuperscriptSpan superscriptSpan;

    TextPaint tp;
    const float ascent = tp.ascent();
    const int baselineShift = 100;
    tp.baselineShift = baselineShift;

    superscriptSpan.updateMeasureState(tp);
    ASSERT_EQ(baselineShift + (int) (ascent / 2), tp.baselineShift);
}

// Port of testUpdateDrawState.
TEST(MetricSpansCts, SuperscriptSpanUpdateDrawState) {
    // the expected result is: tp.baselineShift += (int) (tp.ascent() / 2)
    SuperscriptSpan superscriptSpan;

    TextPaint tp;
    const float ascent = tp.ascent();
    const int baselineShift = 50;
    tp.baselineShift = baselineShift;

    superscriptSpan.updateDrawState(tp);
    ASSERT_EQ(baselineShift + (int) (ascent / 2), tp.baselineShift);
}

// Port of testDescribeContents / testGetSpanTypeId / testWriteToParcel
// (the parcel face is per-class, android-36 field-for-field).
TEST(MetricSpansCts, SuperscriptSpanDescribeContents) {
    SuperscriptSpan superscriptSpan;
    superscriptSpan.describeContents();
}

TEST(MetricSpansCts, SuperscriptSpanGetSpanTypeId) {
    SuperscriptSpan superscriptSpan;
    superscriptSpan.getSpanTypeId();
}

TEST(MetricSpansCts, SuperscriptSpanWriteToParcel) {
    // State-less span: AOSP writes, rewinds and constructs back, asserting
    // nothing (no observable state) — the round-trip completing is the test.
    cdroid::Parcel parcel;
    SuperscriptSpan superscriptSpan;
    superscriptSpan.writeToParcel(parcel, 0);
    parcel.setDataPosition(0);
    SuperscriptSpan fromParcel(parcel);
    (void) fromParcel;
}

}  // namespace
