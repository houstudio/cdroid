// AOSP coretests android.text families whose production APIs are not ported
// to cdroid yet. Each AOSP test is kept as a GTEST_SKIP so the gap stays
// visible in the suite output instead of silently vanishing.
//
//  - AndroidCharacterTest (2 tests): AndroidCharacter.getDirectionalities
//    (native table walk) is not ported; Character.getDirectionality IS.
//  - BidiFormatterTest: ported (bidiformatter.{h,cc}, commit 023a9ccf0) —
//    testMarkAfter/testMarkBefore run live below.
//  - EmojiTest: android.text.Emoji delegates to the shared Minikin Unicode data.
//  - VariationParserTest: FontVariationAxis is ported — both run live below.
//
// Originals: frameworks/base/core/tests/coretests/src/android/text/
//   {AndroidCharacter,BidiFormatter,Emoji,VariationParser}Test.java (Apache 2.0)
#include <gtest/gtest.h>
#include <text/bidiformatter.h>
#include <text/character.h>
#include <text/emoji.h>
#include <text/textdirectionheuristics.h>
#include <text/String.h>
#include <core/fontvariationaxis.h>
#include <unicode/ubidi.h>
#include <memory>
#include <utility>

using namespace cdroid;

namespace {
// BidiFormatterTest.java fixtures.
BidiFormatter& LTR_FMT = const_cast<BidiFormatter&>(BidiFormatter::getInstance(false));
BidiFormatter& RTL_FMT = const_cast<BidiFormatter&>(BidiFormatter::getInstance(true));
const std::u16string EN = u"abba";
const std::u16string HE = u"נס";
const std::u16string LRM = u"‎";
const std::u16string RLM = u"‏";
// The port's markAfter/markBefore take CharSequence* + heuristic; u16string
// wraps via String(u16string) which holds its own copy for the call.
std::u16string mark(const BidiFormatter& fmt, bool after,
                   const std::u16string& s, const TextDirectionHeuristic* h) {
    String cs(s);
    return after ? fmt.markAfter(&cs, h) : fmt.markBefore(&cs, h);
}
} // namespace

TEST(AndroidCharacterTest, testGetDirectionalities_nonSupplementaryCharacters) {
    GTEST_SKIP() << "AndroidCharacter.getDirectionalities not ported";
}

TEST(AndroidCharacterTest, testGetDirectionalities_supplementaryCharacters) {
    GTEST_SKIP() << "AndroidCharacter.getDirectionalities not ported";
}

// BidiFormatterTest.java:43 — LRM/RLM isolation marks around mixed runs.
TEST(BidiFormatterTest, testMarkAfter) {
    EXPECT_EQ(u"", mark(LTR_FMT, true, EN, TextDirectionHeuristics::LTR));
    EXPECT_EQ(u"", mark(RTL_FMT, true, HE, TextDirectionHeuristics::RTL));

    EXPECT_EQ(LRM, mark(LTR_FMT, true, EN + HE, TextDirectionHeuristics::LTR));
    EXPECT_EQ(RLM, mark(RTL_FMT, true, HE + EN, TextDirectionHeuristics::RTL));

    EXPECT_EQ(LRM, mark(LTR_FMT, true, HE + EN, TextDirectionHeuristics::RTL));
    EXPECT_EQ(RLM, mark(RTL_FMT, true, EN + HE, TextDirectionHeuristics::LTR));

    EXPECT_EQ(u"", mark(LTR_FMT, true, u".", TextDirectionHeuristics::LTR));
    EXPECT_EQ(u"", mark(RTL_FMT, true, u".", TextDirectionHeuristics::RTL));
}

// BidiFormatterTest.java:66.
TEST(BidiFormatterTest, testMarkBefore) {
    EXPECT_EQ(u"", mark(LTR_FMT, false, EN, TextDirectionHeuristics::LTR));
    EXPECT_EQ(u"", mark(RTL_FMT, false, HE, TextDirectionHeuristics::RTL));

    EXPECT_EQ(LRM, mark(LTR_FMT, false, HE + EN, TextDirectionHeuristics::LTR));
    EXPECT_EQ(RLM, mark(RTL_FMT, false, EN + HE, TextDirectionHeuristics::RTL));

    EXPECT_EQ(LRM, mark(LTR_FMT, false, EN + HE, TextDirectionHeuristics::RTL));
    EXPECT_EQ(RLM, mark(RTL_FMT, false, HE + EN, TextDirectionHeuristics::LTR));

    EXPECT_EQ(u"", mark(LTR_FMT, false, u".", TextDirectionHeuristics::LTR));
    EXPECT_EQ(u"", mark(RTL_FMT, false, u".", TextDirectionHeuristics::RTL));
}

TEST(EmojiTest, testIsNewEmoji_Emoji) {
    // Port of coretests EmojiTest: Emoji 5.0, 11.0, 12.0 and 13.0 additions.
    const std::pair<int, int> ranges[] = {
        {0x1F6F7, 0x1F6F8}, {0x1F91F, 0x1F91F}, {0x1F928, 0x1F92F},
        {0x1F94C, 0x1F94C}, {0x1F95F, 0x1F96B}, {0x1F992, 0x1F997},
        {0x1F9D0, 0x1F9E6},
        {0x265F, 0x265F}, {0x267E, 0x267E}, {0x1F6F9, 0x1F6F9},
        {0x1F94D, 0x1F94F}, {0x1F96C, 0x1F970}, {0x1F973, 0x1F976},
        {0x1F97A, 0x1F97A}, {0x1F97C, 0x1F97F}, {0x1F998, 0x1F9A2},
        {0x1F9B0, 0x1F9B9}, {0x1F9C1, 0x1F9C2}, {0x1F9E7, 0x1F9FF},
        {0x1F6D5, 0x1F6D5}, {0x1F6FA, 0x1F6FA}, {0x1F93F, 0x1F93F},
        {0x1F971, 0x1F971}, {0x1F97B, 0x1F97B}, {0x1F7E0, 0x1F7EB},
        {0x1F90D, 0x1F90F}, {0x1F9A5, 0x1F9AA}, {0x1F9AE, 0x1F9AF},
        {0x1F9BA, 0x1F9BF}, {0x1F9C3, 0x1F9CA}, {0x1F9CD, 0x1F9CF},
        {0x1FA70, 0x1FA73}, {0x1FA78, 0x1FA7A}, {0x1FA80, 0x1FA82},
        {0x1FA90, 0x1FA95},
        {0x1F6D6, 0x1F6D7}, {0x1F6FB, 0x1F6FC}, {0x1F90C, 0x1F90C},
        {0x1F972, 0x1F972}, {0x1F977, 0x1F978}, {0x1F9A3, 0x1F9A4},
        {0x1F9AB, 0x1F9AD}, {0x1F9CB, 0x1F9CB}, {0x1FA74, 0x1FA74},
        {0x1FA83, 0x1FA86}, {0x1FA96, 0x1FAA8}, {0x1FAB0, 0x1FAB6},
        {0x1FAC0, 0x1FAC2}, {0x1FAD0, 0x1FAD6},
    };

    UErrorCode error = U_ZERO_ERROR;
    std::unique_ptr<UBiDi, decltype(&ubidi_close)> bidi(
            ubidi_openSized(0, 0, &error), &ubidi_close);
    ASSERT_EQ(U_ZERO_ERROR, error);
    ASSERT_NE(nullptr, bidi.get());

    for (const auto& range : ranges) {
        for (int codePoint = range.first; codePoint < range.second; ++codePoint) {
            EXPECT_TRUE(Emoji::isEmoji(codePoint)) << std::hex << codePoint;
            EXPECT_EQ(Character::DIRECTIONALITY_OTHER_NEUTRALS,
                    Character::getDirectionality(codePoint)) << std::hex << codePoint;
            EXPECT_EQ(Character::DIRECTIONALITY_OTHER_NEUTRALS,
                    BidiFormatter::DirectionalityEstimator::getDirectionality(codePoint))
                    << std::hex << codePoint;
            EXPECT_EQ(U_OTHER_NEUTRAL, ubidi_getCustomizedClass(bidi.get(), codePoint))
                    << std::hex << codePoint;
        }
    }
}

TEST(EmojiTest, testisEmojiModifierBase_LegacyCompat) {
    EXPECT_TRUE(Emoji::isEmojiModifierBase(0x1F91D));
    EXPECT_TRUE(Emoji::isEmojiModifierBase(0x1F93C));
}

TEST(EmojiTest, testisEmojiModifierBase) {
    // Port of coretests EmojiTest: modifier bases introduced in Emoji 5.0,
    // 11.0, 12.0 and 13.0.
    const std::pair<int, int> ranges[] = {
        {0x1F91F, 0x1F91F}, {0x1F931, 0x1F932}, {0x1F9D1, 0x1F9DD},
        {0x1F9B5, 0x1F9B6}, {0x1F9B8, 0x1F9B9},
        {0x1F90F, 0x1F90F}, {0x1F9BB, 0x1F9BB}, {0x1F9CD, 0x1F9CF},
        {0x1F90C, 0x1F90C}, {0x1F977, 0x1F977},
    };
    for (const auto& range : ranges) {
        for (int codePoint = range.first; codePoint < range.second; ++codePoint) {
            EXPECT_TRUE(Emoji::isEmojiModifierBase(codePoint)) << std::hex << codePoint;
        }
    }
}

// VariationParserTest.java:41 — the parser throws on invalid style values
// (the port raises std::invalid_argument, verified at fontvariationaxis.cc:56-79).
TEST(VariationParserTest, testFromFontVariationSetting_InvalidStyleValue) {
    static const std::string INVALID_STYLE_VALUES[] = {"", "x", "\t", "\n"};
    for (const std::string& invalidStyle : INVALID_STYLE_VALUES) {
        EXPECT_THROW(FontVariationAxis::fromFontVariationSettings(
                "'wdth' " + invalidStyle), std::invalid_argument);
    }
    for (const std::string& invalidStyle : INVALID_STYLE_VALUES) {
        EXPECT_THROW(FontVariationAxis::fromFontVariationSettings(
                "'wght' 1, 'wdth' " + invalidStyle), std::invalid_argument);
    }
}

// VariationParserTest.java:66 — OpenType tag packing (first byte = high).
TEST(VariationParserTest, testOpenTypeTagValue) {
    EXPECT_EQ(0x77647468u,
            (unsigned)FontVariationAxis("wdth", 0).getOpenTypeTagValue());
    EXPECT_EQ(0x41582020u,
            (unsigned)FontVariationAxis("AX  ", 0).getOpenTypeTagValue());
    EXPECT_EQ(0x20202020u,
            (unsigned)FontVariationAxis("    ", 0).getOpenTypeTagValue());
}
