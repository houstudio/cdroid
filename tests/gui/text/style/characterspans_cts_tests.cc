// Port of AOSP CTS ForegroundColorSpanTest + BackgroundColorSpanTest +
// StrikethroughSpanTest (android-16) — the three color/strike character
// spans.
//
// Parcel surface (writeToParcel/parcel ctor/getSpanTypeId/describeContents)
// landed with the span parcel faces; the former skip stubs now run the AOSP
// bodies (round-trip idiom per stackview_family_cts_rider.cc).
//
// StrikethroughSpan testDoesntAffectWidth keeps the StaticLayout measurement
// (StaticLayout.Builder.obtain pattern per underlinespan_tests.cc); the
// layout is deleted inside the helper before the stack TextPaint dies.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <text/textpaint.h>
#include <text/style/characterstyles.h>
#include <text/spannablestring.h>
#include <text/staticlayout.h>
#include <text/String.h>

using namespace cdroid;

namespace {

// ---- ForegroundColorSpan ----

// Port of testConstructor (the parcel-ctor half inside the AOSP try block is
// covered by the WriteToParcel case below).
TEST(CharacterSpansCts, ForegroundColorConstructor) {
    ForegroundColorSpan f(Color::GREEN);
    (void) f;
}

// Port of testGetForegroundColor.
TEST(CharacterSpansCts, ForegroundColorGetForegroundColor) {
    ForegroundColorSpan foregroundColorSpan(Color::BLUE);
    ASSERT_EQ(Color::BLUE, foregroundColorSpan.getForegroundColor());

    ForegroundColorSpan black(Color::BLACK);
    ASSERT_EQ(Color::BLACK, black.getForegroundColor());
}

// Port of testUpdateDrawState.
TEST(CharacterSpansCts, ForegroundColorUpdateDrawState) {
    ForegroundColorSpan foregroundColorSpan(Color::CYAN);

    TextPaint tp;
    tp.setColor(0);
    ASSERT_EQ(0, tp.getColor());
    foregroundColorSpan.updateDrawState(tp);
    ASSERT_EQ(Color::CYAN, tp.getColor());

    ForegroundColorSpan dkgray(Color::DKGRAY);
    dkgray.updateDrawState(tp);
    ASSERT_EQ(Color::DKGRAY, tp.getColor());
}

// AOSP testUpdateDrawStateNull expects a NullPointerException; the port's
// updateDrawState takes TextPaint& (a reference), so a null paint is not a
// representable call — the case is not portable and is skipped by omission.

// Port of testDescribeContents (AOSP just calls the method).
TEST(CharacterSpansCts, ForegroundColorDescribeContents) {
    ForegroundColorSpan foregroundColorSpan(Color::RED);
    (void) foregroundColorSpan.describeContents();
}

// Port of testGetSpanTypeId (AOSP just calls the method).
TEST(CharacterSpansCts, ForegroundColorGetSpanTypeId) {
    ForegroundColorSpan foregroundColorSpan(Color::RED);
    (void) foregroundColorSpan.getSpanTypeId();
}

// Port of testWriteToParcel (AOSP round-trips RED, then MAGENTA).
TEST(CharacterSpansCts, ForegroundColorWriteToParcel) {
    {
        cdroid::Parcel parcel;
        ForegroundColorSpan foregroundColorSpan(Color::RED);
        foregroundColorSpan.writeToParcel(parcel, 0);
        parcel.setDataPosition(0);
        ForegroundColorSpan f(parcel);
        ASSERT_EQ(Color::RED, f.getForegroundColor());
    }

    {
        cdroid::Parcel parcel;
        ForegroundColorSpan foregroundColorSpan(Color::MAGENTA);
        foregroundColorSpan.writeToParcel(parcel, 0);
        parcel.setDataPosition(0);
        ForegroundColorSpan f(parcel);
        ASSERT_EQ(Color::MAGENTA, f.getForegroundColor());
    }
}

// ---- BackgroundColorSpan ----

// Port of testConstructor (the parcel-ctor half inside the AOSP try block is
// covered by the WriteToParcel case below).
TEST(CharacterSpansCts, BackgroundColorConstructor) {
    BackgroundColorSpan b(Color::GREEN);
    (void) b;
}

// Port of testUpdateDrawState.
TEST(CharacterSpansCts, BackgroundColorUpdateDrawState) {
    BackgroundColorSpan backgroundColorSpan(Color::BLACK);

    TextPaint tp;
    backgroundColorSpan.updateDrawState(tp);
    ASSERT_EQ(Color::BLACK, tp.bgColor);

    BackgroundColorSpan blue(Color::BLUE);
    blue.updateDrawState(tp);
    ASSERT_EQ(Color::BLUE, tp.bgColor);
}

// AOSP testUpdateDrawStateNull expects a NullPointerException; the port's
// updateDrawState takes TextPaint& (a reference), so a null paint is not a
// representable call — the case is not portable and is skipped by omission.

// Port of testGetBackgroundColor.
TEST(CharacterSpansCts, BackgroundColorGetBackgroundColor) {
    BackgroundColorSpan backgroundColorSpan(Color::CYAN);
    ASSERT_EQ(Color::CYAN, backgroundColorSpan.getBackgroundColor());

    BackgroundColorSpan gray(Color::GRAY);
    ASSERT_EQ(Color::GRAY, gray.getBackgroundColor());
}

// Port of testDescribeContents (AOSP just calls the method).
TEST(CharacterSpansCts, BackgroundColorDescribeContents) {
    BackgroundColorSpan backgroundColorSpan(Color::RED);
    (void) backgroundColorSpan.describeContents();
}

// Port of testGetSpanTypeId (AOSP just calls the method).
TEST(CharacterSpansCts, BackgroundColorGetSpanTypeId) {
    BackgroundColorSpan backgroundColorSpan(Color::RED);
    (void) backgroundColorSpan.getSpanTypeId();
}

// Port of testWriteToParcel (AOSP round-trips RED, then MAGENTA).
TEST(CharacterSpansCts, BackgroundColorWriteToParcel) {
    {
        cdroid::Parcel parcel;
        BackgroundColorSpan backgroundColorSpan(Color::RED);
        backgroundColorSpan.writeToParcel(parcel, 0);
        parcel.setDataPosition(0);
        BackgroundColorSpan b(parcel);
        ASSERT_EQ(Color::RED, b.getBackgroundColor());
    }

    {
        cdroid::Parcel parcel;
        BackgroundColorSpan backgroundColorSpan(Color::MAGENTA);
        backgroundColorSpan.writeToParcel(parcel, 0);
        parcel.setDataPosition(0);
        BackgroundColorSpan b(parcel);
        ASSERT_EQ(Color::MAGENTA, b.getBackgroundColor());
    }
}

// ---- StrikethroughSpan ----

// Port of testConstructor (the parcel-ctor half inside the AOSP try block is
// covered by the WriteToParcel case below).
TEST(CharacterSpansCts, StrikethroughConstructor) {
    StrikethroughSpan strikethroughSpan;
    (void) strikethroughSpan;
}

// Port of testUpdateDrawState.
TEST(CharacterSpansCts, StrikethroughUpdateDrawState) {
    StrikethroughSpan strikethroughSpan;

    TextPaint tp;
    tp.setStrikeThruText(false);
    ASSERT_FALSE(tp.isStrikeThruText());

    strikethroughSpan.updateDrawState(tp);
    ASSERT_TRUE(tp.isStrikeThruText());
}

// AOSP testUpdateDrawStateNull expects a NullPointerException; the port's
// updateDrawState takes TextPaint& (a reference), so a null paint is not a
// representable call — the case is not portable and is skipped by omission.

// Port of testDescribeContents (AOSP just calls the method).
TEST(CharacterSpansCts, StrikethroughDescribeContents) {
    StrikethroughSpan strikethroughSpan;
    (void) strikethroughSpan.describeContents();
}

// Port of testGetSpanTypeId (AOSP just calls the method).
TEST(CharacterSpansCts, StrikethroughGetSpanTypeId) {
    StrikethroughSpan strikethroughSpan;
    (void) strikethroughSpan.getSpanTypeId();
}

// Port of testWriteToParcel (state-less span: AOSP writes, rewinds, and
// re-constructs — no observable state beyond the round-trip completing).
TEST(CharacterSpansCts, StrikethroughWriteToParcel) {
    cdroid::Parcel parcel;
    StrikethroughSpan strikethroughSpan;
    strikethroughSpan.writeToParcel(parcel, 0);
    parcel.setDataPosition(0);
    StrikethroughSpan restored(parcel);
    (void) restored;
}

// Measures the width of some potentially-spanned text, assuming it's not too wide.
static float textWidth(const CharSequence& text) {
    TextPaint tp;
    tp.setTextSize(100.0f); // Large enough so that the difference in kerning is visible.
    const int largeWidth = 10000; // Enough width so the whole text fits in one line.
    StaticLayout* layout = StaticLayout::Builder::obtain(
            const_cast<CharSequence*>(&text), 0, (int) text.length(), &tp, largeWidth)->build();
    const float width = layout->getLineWidth(0);
    delete layout;   // build() returns an owned layout (only the Builder is pooled)
    return width;
}

// Port of testDoesntAffectWidth (AOSP assertEquals with delta 0.0f;
// StrikethroughSpan is a draw-only CharacterStyle, so both measurements take
// the identical metric path).
TEST(CharacterSpansCts, StrikethroughDoesntAffectWidth) {
    // Roboto kerns between "P" and "."
    SpannableString text(u"P.");
    const float origLineWidth = textWidth(text);
    // Strike through just the "P".
    text.setSpan(new StrikethroughSpan(), 0, 1, Spanned::SPAN_INCLUSIVE_INCLUSIVE);
    const float strikethroughLineWidth = textWidth(text);
    EXPECT_FLOAT_EQ(origLineWidth, strikethroughLineWidth);
}

}  // namespace
