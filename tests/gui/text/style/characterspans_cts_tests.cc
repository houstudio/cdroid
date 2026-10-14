// Port of AOSP CTS ForegroundColorSpanTest + BackgroundColorSpanTest +
// StrikethroughSpanTest (android-16) — the three color/strike character
// spans.
//
// Parcel surface (writeToParcel/parcel ctor/getSpanTypeId/describeContents)
// is absent from the port's spans; those CTS cases are kept as named
// GTEST_SKIP stubs for the audit trail (same convention as
// paragraphmarginspans_cts_tests.cc).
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
// covered by the skipped WriteToParcel case below).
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

// Port of testDescribeContents (no parcel surface on the port's spans).
TEST(CharacterSpansCts, ForegroundColorDescribeContents) {
    GTEST_SKIP() << "port spans have no describeContents";
}

// Port of testGetSpanTypeId (no parcel surface on the port's spans).
TEST(CharacterSpansCts, ForegroundColorGetSpanTypeId) {
    GTEST_SKIP() << "port spans have no getSpanTypeId";
}

// Port of testWriteToParcel (no parcel surface on the port's spans).
TEST(CharacterSpansCts, ForegroundColorWriteToParcel) {
    GTEST_SKIP() << "port spans have no writeToParcel/parcel ctor";
}

// ---- BackgroundColorSpan ----

// Port of testConstructor (the parcel-ctor half inside the AOSP try block is
// covered by the skipped WriteToParcel case below).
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

// Port of testDescribeContents (no parcel surface on the port's spans).
TEST(CharacterSpansCts, BackgroundColorDescribeContents) {
    GTEST_SKIP() << "port spans have no describeContents";
}

// Port of testGetSpanTypeId (no parcel surface on the port's spans).
TEST(CharacterSpansCts, BackgroundColorGetSpanTypeId) {
    GTEST_SKIP() << "port spans have no getSpanTypeId";
}

// Port of testWriteToParcel (no parcel surface on the port's spans).
TEST(CharacterSpansCts, BackgroundColorWriteToParcel) {
    GTEST_SKIP() << "port spans have no writeToParcel/parcel ctor";
}

// ---- StrikethroughSpan ----

// Port of testConstructor (the parcel-ctor half inside the AOSP try block is
// covered by the skipped WriteToParcel case below).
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

// Port of testDescribeContents (no parcel surface on the port's spans).
TEST(CharacterSpansCts, StrikethroughDescribeContents) {
    GTEST_SKIP() << "port spans have no describeContents";
}

// Port of testGetSpanTypeId (no parcel surface on the port's spans).
TEST(CharacterSpansCts, StrikethroughGetSpanTypeId) {
    GTEST_SKIP() << "port spans have no getSpanTypeId";
}

// Port of testWriteToParcel (no parcel surface on the port's spans).
TEST(CharacterSpansCts, StrikethroughWriteToParcel) {
    GTEST_SKIP() << "port spans have no writeToParcel/parcel ctor";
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
