// AOSP coretests android.text families whose production APIs are not ported
// to cdroid yet. Each AOSP test is kept as a GTEST_SKIP so the gap stays
// visible in the suite output instead of silently vanishing.
//
//  - AndroidCharacterTest (2 tests): AndroidCharacter.getDirectionalities
//    (native table walk) is not ported; Character.getDirectionality IS.
//  - BidiFormatterTest: ported (bidiformatter.{h,cc}, commit 023a9ccf0) —
//    testMarkAfter/testMarkBefore run live below.
//  - EmojiTest (3 tests): android.text.Emoji is not ported.
//  - VariationParserTest: FontVariationAxis is ported — both run live below.
//
// Originals: frameworks/base/core/tests/coretests/src/android/text/
//   {AndroidCharacter,BidiFormatter,Emoji,VariationParser}Test.java (Apache 2.0)
#include <gtest/gtest.h>
#include <text/bidiformatter.h>
#include <text/textdirectionheuristics.h>
#include <text/String.h>
#include <core/fontvariationaxis.h>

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
    GTEST_SKIP() << "android.text.Emoji not ported";
}

TEST(EmojiTest, testisEmojiModifierBase_LegacyCompat) {
    GTEST_SKIP() << "android.text.Emoji not ported";
}

TEST(EmojiTest, testisEmojiModifierBase) {
    GTEST_SKIP() << "android.text.Emoji not ported";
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
