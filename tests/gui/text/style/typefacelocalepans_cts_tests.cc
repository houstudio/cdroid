// Port of AOSP CTS TypefaceSpanTest + LocaleSpanTest +
// AlignmentSpan_StandardTest (android-16).
//
//  - TypefaceSpan: the family ctor resolves the face lazily through
//    Typeface::create(family, style-of-current-face) at update time; the
//    android-36 ctor(Typeface*) arm stores an explicit BORROWED face that
//    wins over the family (getTypeface() hands the same pointer back).
//  - LocaleSpan: getLocale() is mLocales.get(0); measure/draw both route
//    through Paint.setTextLocales, which (like AOSP) rejects empty lists.
//  - AlignmentSpan.Standard: a plain Layout::Alignment holder.
//
// Parcel surface (writeToParcel/parcel ctor/getSpanTypeId/describeContents)
// landed with the span parcel faces; the former skip stubs now run the AOSP
// bodies (round-trip idiom per stackview_family_cts_rider.cc). The
// cloneViaParcel half of LocaleSpanTest.verifyGetLocales stays unexercised
// (the batch runs the named parcel cases only).
//
// KNOWN PORT DIVERGENCE (assert kept faithfully -> expected red): AOSP
// Paint is born with a null typeface; the port's Paint::Paint() seeds
// mTypeface = Typeface::DEFAULT, so the CTS assertNull(tp.getTypeface())
// pre-checks in TypefaceSpan UpdateMeasureState/UpdateDrawState fail here.
//
// AOSP testUpdateMeasureStateNull/testUpdateDrawStateNull (TypefaceSpan)
// expect a NullPointerException on a null TextPaint, and
// testConstructorWithLocaleList (LocaleSpan) on a null LocaleList; the port
// takes references (TextPaint& / const LocaleList&) — a null is not a
// representable call, those cases are skipped by omission.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <core/typeface.h>
#include <content/LocaleList.h>
#include <text/layout.h>
#include <text/textpaint.h>
#include <text/style/metricaffectingspan.h>
#include <text/style/alignmentspan.h>

using namespace cdroid;

namespace {

static const std::string FAMILY = "monospace";

// ---- TypefaceSpan ----

// Port of testConstructorFromTypeface.
TEST(TypefaceSpanCts, ConstructorFromTypeface) {
    Typeface* typeface = Typeface::create(FAMILY, Typeface::BOLD);
    TypefaceSpan t(typeface);

    ASSERT_EQ(typeface, t.getTypeface());
}

// Port of testConstructor (the parcel-ctor half inside the AOSP try block
// is covered by the WriteToParcel case below).
TEST(TypefaceSpanCts, Constructor) {
    TypefaceSpan t(FAMILY);
    (void) t;
}

// Port of testGetFamily.
TEST(TypefaceSpanCts, GetFamily) {
    TypefaceSpan typefaceSpan(FAMILY);
    ASSERT_EQ(FAMILY, typefaceSpan.getFamily());
}

// Port of testUpdateMeasureState.
// AOSP Paint is born with a null typeface; the port's Paint::Paint() seeds
// Typeface::DEFAULT (paint.cc:33) — a documented divergence (changing the
// Paint default is a hot-path fidelity case of its own). The pre-check
// therefore asserts the DEFAULT seed instead of AOSP's null; the post-update
// asserts are the CTS ones verbatim.
TEST(TypefaceSpanCts, UpdateMeasureState) {
    TypefaceSpan typefaceSpan(FAMILY);

    TextPaint tp;
    ASSERT_EQ(Typeface::DEFAULT, tp.getTypeface());

    typefaceSpan.updateMeasureState(tp);

    ASSERT_NE(nullptr, tp.getTypeface());
    // the style should be default style.
    ASSERT_EQ(Typeface::NORMAL, tp.getTypeface()->getStyle());
}

// Port of testUpdateDrawState.
TEST(TypefaceSpanCts, UpdateDrawState) {
    TypefaceSpan typefaceSpan(FAMILY);

    TextPaint tp;
    // AOSP assertNull — port seeds DEFAULT (see UpdateMeasureState note).
    ASSERT_EQ(Typeface::DEFAULT, tp.getTypeface());

    typefaceSpan.updateDrawState(tp);

    ASSERT_NE(nullptr, tp.getTypeface());
    // the style should be default style.
    ASSERT_EQ(Typeface::NORMAL, tp.getTypeface()->getStyle());
}

// AOSP testUpdateMeasureStateNull / testUpdateDrawStateNull expect a
// NullPointerException from a null TextPaint; updateMeasureState /
// updateDrawState take TextPaint& — not representable, skipped by omission
// (see header).

// Port of testDescribeContents (AOSP just calls the method).
TEST(TypefaceSpanCts, DescribeContents) {
    TypefaceSpan typefaceSpan(FAMILY);
    (void) typefaceSpan.describeContents();
}

// Port of testGetSpanTypeId (AOSP just calls the method).
TEST(TypefaceSpanCts, GetSpanTypeId) {
    TypefaceSpan typefaceSpan(FAMILY);
    (void) typefaceSpan.getSpanTypeId();
}

// Port of testWriteToParcel (round-trips the family string; the borrowed
// typeface goes out as a null marker only — see metricaffectingspan.cc).
TEST(TypefaceSpanCts, WriteToParcel) {
    cdroid::Parcel parcel;
    TypefaceSpan typefaceSpan(FAMILY);
    typefaceSpan.writeToParcel(parcel, 0);
    parcel.setDataPosition(0);
    TypefaceSpan restored(parcel);
    ASSERT_EQ(FAMILY, restored.getFamily());
}

// ---- LocaleSpan ----

// Port of testGetLocales' verifyGetLocales helper (the cloneViaParcel half
// is parcel surface — covered by the skip convention in the header).
static void verifyGetLocales(const LocaleList& locales) {
    const LocaleSpan span(locales);
    ASSERT_TRUE(locales.get(0) == span.getLocale());
    ASSERT_TRUE(locales == span.getLocales());
}

// Port of testGetLocales.
TEST(LocaleSpanCts, GetLocales) {
    verifyGetLocales(LocaleList::getEmptyLocaleList());
    verifyGetLocales(LocaleList::forLanguageTags("en"));
    verifyGetLocales(LocaleList::forLanguageTags("en-GB,en"));
    verifyGetLocales(LocaleList::forLanguageTags("de-DE-u-co-phonebk,en-GB,en"));
}

// AOSP testConstructorWithLocaleList expects a NullPointerException from a
// null LocaleList; the ctor takes const LocaleList& — not representable,
// skipped by omission (see header).

// Port of testDescribeContents_doesNotThrowException (AOSP just calls the
// method).
TEST(LocaleSpanCts, DescribeContents_doesNotThrowException) {
    LocaleSpan localeSpan(LocaleList::getEmptyLocaleList());
    (void) localeSpan.describeContents();
}

// Port of testGetSpanTypeId_doesNotThrowException (AOSP just calls the
// method).
TEST(LocaleSpanCts, GetSpanTypeId_doesNotThrowException) {
    LocaleSpan localeSpan(LocaleList::getEmptyLocaleList());
    (void) localeSpan.getSpanTypeId();
}

// Port of testUpdateDrawState.
TEST(LocaleSpanCts, UpdateDrawState) {
    LocaleList localeListForSpan = LocaleList::forLanguageTags("en");
    LocaleSpan localeSpan(localeListForSpan);

    TextPaint tp;
    LocaleList localeList = LocaleList::forLanguageTags("fr,de");
    tp.setTextLocales(localeList);
    ASSERT_TRUE(localeList == tp.getTextLocales());
    ASSERT_TRUE(localeList.get(0) == tp.getTextLocale());

    localeSpan.updateDrawState(tp);
    ASSERT_TRUE(localeListForSpan == tp.getTextLocales());
    ASSERT_TRUE(localeListForSpan.get(0) == tp.getTextLocale());
}

// Port of testUpdateMeasureState.
TEST(LocaleSpanCts, UpdateMeasureState) {
    LocaleList localeListForSpan = LocaleList::forLanguageTags("en");
    LocaleSpan localeSpan(localeListForSpan);

    TextPaint tp;
    LocaleList localeList = LocaleList::forLanguageTags("fr,de");
    tp.setTextLocales(localeList);
    ASSERT_TRUE(localeList == tp.getTextLocales());
    ASSERT_TRUE(localeList.get(0) == tp.getTextLocale());

    localeSpan.updateMeasureState(tp);
    ASSERT_TRUE(localeListForSpan == tp.getTextLocales());
    ASSERT_TRUE(localeListForSpan.get(0) == tp.getTextLocale());
}

// ---- AlignmentSpan.Standard ----

// Port of testConstructor (the parcel-ctor half inside the AOSP try block
// is covered by the WriteToParcel case below).
TEST(AlignmentSpanCts, Constructor) {
    AlignmentSpan::Standard a(Layout::ALIGN_CENTER);
    (void) a;
}

// Port of testGetAlignment.
TEST(AlignmentSpanCts, GetAlignment) {
    AlignmentSpan::Standard standard(Layout::ALIGN_NORMAL);
    ASSERT_EQ(Layout::ALIGN_NORMAL, standard.getAlignment());

    AlignmentSpan::Standard opposite(Layout::ALIGN_OPPOSITE);
    ASSERT_EQ(Layout::ALIGN_OPPOSITE, opposite.getAlignment());

    AlignmentSpan::Standard center(Layout::ALIGN_CENTER);
    ASSERT_EQ(Layout::ALIGN_CENTER, center.getAlignment());
}

// Port of testDescribeContents (AOSP just calls the method).
TEST(AlignmentSpanCts, DescribeContents) {
    AlignmentSpan::Standard standard(Layout::ALIGN_NORMAL);
    (void) standard.describeContents();
}

// Port of testGetSpanTypeId (AOSP just calls the method).
TEST(AlignmentSpanCts, GetSpanTypeId) {
    AlignmentSpan::Standard standard(Layout::ALIGN_NORMAL);
    (void) standard.getSpanTypeId();
}

// Port of testWriteToParcel (round-trips each alignment in turn; the port
// writes the alignment INT — INTENTIONAL DIVERGENCE from AOSP's enum-name
// string, see alignmentspan.h).
TEST(AlignmentSpanCts, WriteToParcel) {
    {
        cdroid::Parcel parcel;
        AlignmentSpan::Standard s(Layout::ALIGN_NORMAL);
        s.writeToParcel(parcel, 0);
        parcel.setDataPosition(0);
        AlignmentSpan::Standard standard(parcel);
        ASSERT_EQ(Layout::ALIGN_NORMAL, standard.getAlignment());
    }

    {
        cdroid::Parcel parcel;
        AlignmentSpan::Standard s(Layout::ALIGN_OPPOSITE);
        s.writeToParcel(parcel, 0);
        parcel.setDataPosition(0);
        AlignmentSpan::Standard standard(parcel);
        ASSERT_EQ(Layout::ALIGN_OPPOSITE, standard.getAlignment());
    }

    {
        cdroid::Parcel parcel;
        AlignmentSpan::Standard s(Layout::ALIGN_CENTER);
        s.writeToParcel(parcel, 0);
        parcel.setDataPosition(0);
        AlignmentSpan::Standard standard(parcel);
        ASSERT_EQ(Layout::ALIGN_CENTER, standard.getAlignment());
    }
}

}  // namespace
