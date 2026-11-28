// Port of AOSP CTS AnnotationTest (android.text.cts — NB: not under
// style/cts) + EasyEditSpanTest + SuggestionRangeSpanTest
// (android.text.style.cts) (android-16.0.0_r4).
//
//  - Annotation: plain key/value owned ParcelableSpan; getKey/getValue
//    round-trip the ctor.
//  - EasyEditSpan: only the no-arg ctor half of the CTS testConstructor is
//    portable — the PendingIntent ctor (no PendingIntent in the port) is
//    dropped (see frameworkGaps); the parcel-ctor half rides the
//    WriteToParcel case below. The ported
//    delete-enable flag (default true, android-36 EasyEditSpan.java:68) and
//    the clone overrides are exercised per the exemplar follow-up
//    convention (paragraphmarginspans_cts_tests.cc): AOSP new
//    SpannableString(source) deep-clones owned spans — all three classes are
//    plain ParcelableSpan (not NoCopySpan) in android-36, so the copies must
//    carry their state.
//  - SuggestionRangeSpan: ctor default background 0, set/getBackgroundColor,
//    updateDrawState writes tp.bgColor (android-36:92).
//
// Parcel surface (writeToParcel/parcel ctor/getSpanTypeId/describeContents)
// landed with the span parcel faces; the former skip stubs now run the AOSP
// bodies (round-trip idiom per stackview_family_cts_rider.cc).
#include <gtest/gtest.h>
#include <cdroid.h>
#include <string>
#include <text/annotation.h>
#include <text/style/easyeditspan.h>
#include <text/style/suggestionrangespan.h>
#include <text/spannablestring.h>
#include <text/textpaint.h>

using namespace cdroid;

namespace {

// ---- Annotation (android.text.cts.AnnotationTest) ----

static const std::string KEY1 = "name";
static const std::string KEY2 = "family name";
static const std::string VALUE1 = "John";
static const std::string VALUE2 = "Smith";

// Port of testConstructor.
TEST(AnnotationCts, Constructor) {
    // new the Annotation instance
    Annotation annotation(KEY1, VALUE1);
    (void) annotation;
}

// Port of testGetValue.
TEST(AnnotationCts, GetValue) {
    // new the Annotation instance
    Annotation annotation(KEY1, VALUE1);
    ASSERT_EQ(VALUE1, annotation.getValue());
    Annotation annotation2(KEY2, VALUE2);
    ASSERT_EQ(VALUE2, annotation2.getValue());
}

// Port of testGetKey.
TEST(AnnotationCts, GetKey) {
    // new the Annotation instance
    Annotation annotation(KEY1, VALUE1);
    ASSERT_EQ(KEY1, annotation.getKey());
    Annotation annotation2(KEY2, VALUE2);
    ASSERT_EQ(KEY2, annotation2.getKey());
}

// Port of testGetSpanTypeId (the return value is a hidden value; AOSP only
// asserts it isn't 0).
TEST(AnnotationCts, GetSpanTypeId) {
    Annotation annotation(KEY1, VALUE1);
    ASSERT_NE(0, annotation.getSpanTypeId());
}

// Port of testWriteToParcel (round-trips KEY1/VALUE1; AOSP also asserts
// describeContents == 0).
TEST(AnnotationCts, WriteToParcel) {
    cdroid::Parcel dest;
    Annotation annotation(KEY1, VALUE1);
    annotation.writeToParcel(dest, 0);
    dest.setDataPosition(0);
    Annotation out(dest);
    ASSERT_EQ(annotation.getKey(), out.getKey());
    ASSERT_EQ(annotation.getValue(), out.getValue());

    ASSERT_EQ(0, out.describeContents());
}

// Exemplar follow-up convention: the clone() override is the load-bearing
// wall of the SpannableString deep-copy path.
TEST(AnnotationCts, CloneThroughCopyAnnotation) {
    SpannableString src(std::u16string(u"hello"));
    src.setSpan(new Annotation(KEY2, VALUE2), 0, 5, Spanned::SPAN_EXCLUSIVE_EXCLUSIVE);
    SpannableString copy(&src, false);
    const auto spans = copy.getSpans(0, 5, make_span_filter<Annotation>());
    ASSERT_EQ(1u, spans.size());
    const auto* cloned = dynamic_cast<const Annotation*>(spans[0]);
    ASSERT_NE(nullptr, cloned);
    ASSERT_EQ(KEY2, cloned->getKey());
    ASSERT_EQ(VALUE2, cloned->getValue());
}

// ---- EasyEditSpan (android.text.style.cts.EasyEditSpanTest) ----

// Port of testConstructor — only the no-arg ctor is portable. AOSP also
// constructs EasyEditSpan(PendingIntent.getActivity(...)) (no PendingIntent
// in the port); the parcel-ctor half is covered by the WriteToParcel case
// below.
TEST(EasyEditSpanCts, Constructor) {
    EasyEditSpan span;
    (void) span;
}

// Port of testDescribeContents_doesNotThrowException (AOSP just calls the
// method).
TEST(EasyEditSpanCts, DescribeContents_doesNotThrowException) {
    EasyEditSpan easyEditSpan;
    (void) easyEditSpan.describeContents();
}

// Port of testGetSpanTypeId_doesNotThrowException (AOSP just calls the
// method).
TEST(EasyEditSpanCts, GetSpanTypeId_doesNotThrowException) {
    EasyEditSpan easyEditSpan;
    (void) easyEditSpan.getSpanTypeId();
}

// Port of testWriteToParcel (AOSP writes, rewinds, and re-constructs —
// no assertion beyond the round-trip completing).
TEST(EasyEditSpanCts, WriteToParcel) {
    cdroid::Parcel parcel;
    EasyEditSpan easyEditSpan;
    easyEditSpan.writeToParcel(parcel, 0);
    parcel.setDataPosition(0);
    EasyEditSpan restored(parcel);
    (void) restored;
}

// Not covered by the android-16 CTS (which predates the flag asserts):
// android-36 EasyEditSpan.java:68 leaves the flag enabled after the no-arg
// ctor; setDeleteEnabled toggles it. Exemplar follow-up convention.
TEST(EasyEditSpanCts, DeleteEnableFlag) {
    EasyEditSpan span;
    ASSERT_TRUE(span.isDeleteEnabled());

    span.setDeleteEnabled(false);
    ASSERT_FALSE(span.isDeleteEnabled());

    span.setDeleteEnabled(true);
    ASSERT_TRUE(span.isDeleteEnabled());
}

// Exemplar follow-up convention: the deep copy must carry the disabled flag
// (a default-constructed clone would not prove the clone path).
TEST(EasyEditSpanCts, CloneThroughCopyEasyEditSpan) {
    SpannableString src(std::u16string(u"hello"));
    EasyEditSpan* span = new EasyEditSpan();
    span->setDeleteEnabled(false);
    src.setSpan(span, 0, 5, Spanned::SPAN_EXCLUSIVE_EXCLUSIVE);
    SpannableString copy(&src, false);
    const auto spans = copy.getSpans(0, 5, make_span_filter<EasyEditSpan>());
    ASSERT_EQ(1u, spans.size());
    const auto* cloned = dynamic_cast<const EasyEditSpan*>(spans[0]);
    ASSERT_NE(nullptr, cloned);
    ASSERT_FALSE(cloned->isDeleteEnabled());
}

// ---- SuggestionRangeSpan (android.text.style.cts.SuggestionRangeSpanTest) ----

// Port of testConstructor.
TEST(SuggestionRangeSpanCts, Constructor) {
    const SuggestionRangeSpan span;
    ASSERT_EQ(0, span.getBackgroundColor());
}

// Port of testSerializationDeserialization (AOSP's CREATOR maps to the
// direct parcel ctor — round-trips the background color).
TEST(SuggestionRangeSpanCts, SerializationDeserialization) {
    SuggestionRangeSpan original;
    original.setBackgroundColor(1);
    cdroid::Parcel parcel;
    original.writeToParcel(parcel, 0);
    parcel.setDataPosition(0);
    SuggestionRangeSpan restored(parcel);
    ASSERT_EQ(original.getBackgroundColor(), restored.getBackgroundColor());
}

// Port of testSetAndGetBackgroundColor.
TEST(SuggestionRangeSpanCts, SetAndGetBackgroundColor) {
    SuggestionRangeSpan span;
    ASSERT_EQ(0, span.getBackgroundColor());

    span.setBackgroundColor(1);
    ASSERT_EQ(1, span.getBackgroundColor());
}

// Port of testUpdateDrawState.
TEST(SuggestionRangeSpanCts, UpdateDrawState) {
    SuggestionRangeSpan span;
    span.setBackgroundColor(1);
    TextPaint tp;
    span.updateDrawState(tp);
    ASSERT_EQ(1, tp.bgColor);
}

// Exemplar follow-up convention: the deep copy must carry the background
// color set before the copy.
TEST(SuggestionRangeSpanCts, CloneThroughCopySuggestionRangeSpan) {
    SpannableString src(std::u16string(u"hello"));
    SuggestionRangeSpan* span = new SuggestionRangeSpan();
    span->setBackgroundColor(7);
    src.setSpan(span, 0, 5, Spanned::SPAN_EXCLUSIVE_EXCLUSIVE);
    SpannableString copy(&src, false);
    const auto spans = copy.getSpans(0, 5, make_span_filter<SuggestionRangeSpan>());
    ASSERT_EQ(1u, spans.size());
    const auto* cloned = dynamic_cast<const SuggestionRangeSpan*>(spans[0]);
    ASSERT_NE(nullptr, cloned);
    ASSERT_EQ(7, cloned->getBackgroundColor());
}

}  // namespace
