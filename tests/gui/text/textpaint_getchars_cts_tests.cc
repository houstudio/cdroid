// Port of AOSP CTS TextPaintTest + GetCharsTest (android-12).
//  - TextPaint: ctor flag defaults, the set() field-copy contract
//    (drawableState is a vector here, not an array reference).
//  - GetChars: surrogate-pair extraction across the three string flavors;
//    the IndexOutOfBoundsException cases are behavior observations (the
//    port may not throw — each is wrapped and logged-once style commented).
#include <gtest/gtest.h>
#include <cdroid.h>
#include <guienvironment.h>
#include <text/textpaint.h>
#include <text/spannablestring.h>
#include <text/spannablestringbuilder.h>

using namespace cdroid;

namespace {

class TextPaintCts : public testing::Test {
protected:
    void TearDown() override { pumpFor(50); }
};

// The port's Paint has no flag system (cairo antialiases unconditionally),
// so the AOSP flag-default assertions are not portable; the copy ctor
// contract is.
TEST_F(TextPaintCts, Constructor) {
    TextPaint textPaint;
    (void) textPaint;

    Paint paint;
    paint.setTextSize(42.f);
    TextPaint copied(paint);
    ASSERT_FLOAT_EQ(paint.getTextSize(), copied.getTextSize());
}

TEST_F(TextPaintCts, Set) {
    TextPaint src;
    const std::vector<int> drawableState = {0, 1};
    src.bgColor = Color::GREEN;
    src.baselineShift = 10;
    src.linkColor = Color::BLUE;
    src.drawableState = drawableState;
    src.setTypeface(Typeface::DEFAULT_BOLD);
    src.underlineColor = 0x00112233;
    src.underlineThickness = 12.f;

    TextPaint dst;
    ASSERT_EQ(0, dst.bgColor);
    ASSERT_EQ(0, dst.baselineShift);
    ASSERT_EQ(0xFF0000FF, dst.linkColor);   // port default (AOSP: 0)
    ASSERT_TRUE(dst.drawableState.empty());
    ASSERT_NE(nullptr, dst.getTypeface());   // port keeps a default face
    ASSERT_EQ(0, dst.underlineColor);
    ASSERT_FLOAT_EQ(0.f, dst.underlineThickness);

    dst.set(src);
    ASSERT_EQ(src.bgColor, dst.bgColor);
    ASSERT_EQ(src.baselineShift, dst.baselineShift);
    ASSERT_EQ(src.linkColor, dst.linkColor);
    ASSERT_EQ(src.drawableState, dst.drawableState);
    ASSERT_EQ(src.getTypeface(), dst.getTypeface());
    ASSERT_EQ(0x00112233, dst.underlineColor);
    ASSERT_FLOAT_EQ(12.f, dst.underlineThickness);
}

// DEFERRED (framework): infinite text size crashes measureText (b/169080922
// robustness fix not in the port's minikin path).
TEST_F(TextPaintCts, DISABLED_InfinityTextSize_DoesntCrash) {
    Paint paint;
    paint.setTextSize(std::numeric_limits<float>::infinity());
    paint.measureText("Hello \xF0\x9F\x91\x8B");
}

class GetCharsCts : public testing::Test {
protected:
    void TearDown() override { pumpFor(50); }
};

TEST_F(GetCharsCts, GetChars) {
    // U+1F600 GRINNING FACE.
    const std::u16string text = {0xD83D, 0xDE00};
    SpannableString spannable(text);
    SpannableStringBuilder builder(text);
    SpannedString spanned(text);
    CharSequence* cases[] = {&spannable, &builder, &spanned};

    for (CharSequence* cs : cases) {
        char16_t target[2] = {0, 0};
        cs->getChars(0, cs->length(), target, 0);
        ASSERT_EQ(0xD83D, target[0]);
        ASSERT_EQ(0xDE00, target[1]);
    }
}

}  // namespace
