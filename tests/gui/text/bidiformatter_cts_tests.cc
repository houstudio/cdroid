// Port of AOSP CTS BidiFormatterTest (android-12,
// cts/tests/tests/text/src/android/text/cts/BidiFormatterTest.java).
// Pure-logic bidi wrapping: RLE/PDF/LRM mark assertions are plain string
// compares, plus instance caching, builder options and span preservation
// through the CharSequence unicodeWrap path.
//
// Adaptations:
//  - Java String overloads -> std::u16string (CDROID's primary string form).
//    Expected values are built with cat({...}) mirroring Java's "+" concat.
//  - assertEquals identity checks on the cached instances become pointer
//    equality on the const& returned by getInstance() (the shared instances
//    are the C++ analog of Java's static finals).
//  - unicodeWrap(null) -> unicodeWrap((const CharSequence*)nullptr) == nullptr.
//  - AOSP's assertEquals(RELATIVE_SIZE_SPAN, spans[0]) is reference equality;
//    under CDROID's owned-span model SSB::replace propagates a deep CLONE of
//    the source span, so the identity check becomes type + value + bounds
//    checks (RelativeSizeSpan with proportion 1.2f at [0, EN.length())).
#include <gtest/gtest.h>
#include <cdroid.h>
#include <guienvironment.h>

#include <text/bidiformatter.h>
#include <text/spannablestring.h>
#include <text/style/metricaffectingspan.h>
#include <text/textdirectionheuristics.h>
#include <text/textutils.h>
#include <content/Locale.h>
#include <view/view.h>

#include <initializer_list>
#include <string>
#include <utility>
#include <vector>

using namespace cdroid;

namespace {

// AOSP: EN = "abba"; HE = the two Hebrew letters U+05E0 U+05E1.
const std::u16string EN = u"abba";
const std::u16string HE = u"\u05E0\u05E1";

const std::u16string LRM = u"\u200E";
const std::u16string RLM = u"\u200F";
const std::u16string LRE = u"\u202A";
const std::u16string RLE = u"\u202B";
const std::u16string PDF = u"\u202C";

// Java's expected-value concatenation ("RLE + "." + HE + "." + PDF + LRM").
std::u16string cat(std::initializer_list<std::u16string> parts) {
    std::u16string out;
    for (const auto& p : parts) out += p;
    return out;
}

class BidiFormatterCts : public testing::Test {
protected:
    void TearDown() override {
        pumpFor(50);
    }

    // AOSP's static finals (bound to the shared cached instances).
    const BidiFormatter& LTR_FMT = BidiFormatter::getInstance(false /* LTR context */);
    const BidiFormatter& RTL_FMT = BidiFormatter::getInstance(true /* RTL context */);
    const BidiFormatter LTR_FMT_EXIT_RESET =
            BidiFormatter::Builder(false /* LTR context */).stereoReset(false).build();
    const BidiFormatter RTL_FMT_EXIT_RESET =
            BidiFormatter::Builder(true /* RTL context */).stereoReset(false).build();
};

TEST_F(BidiFormatterCts, TestIsRtlContext) {
    EXPECT_FALSE(LTR_FMT.isRtlContext());
    EXPECT_TRUE(RTL_FMT.isRtlContext());

    EXPECT_FALSE(BidiFormatter::getInstance(Locale::ENGLISH).isRtlContext());
    EXPECT_TRUE(BidiFormatter::getInstance(true).isRtlContext());
}

TEST_F(BidiFormatterCts, TestCachedInstances) {
    // Test that we get the same cached static instances for simple cases
    const BidiFormatter& defaultFormatterInstance = BidiFormatter::getInstance();
    EXPECT_TRUE(&defaultFormatterInstance == &LTR_FMT
             || &defaultFormatterInstance == &RTL_FMT);

    EXPECT_EQ(&LTR_FMT, &BidiFormatter::getInstance(false));
    EXPECT_EQ(&RTL_FMT, &BidiFormatter::getInstance(true));

    EXPECT_EQ(&LTR_FMT, &BidiFormatter::getInstance(false));
    EXPECT_EQ(&RTL_FMT, &BidiFormatter::getInstance(Locale::forLanguageTag("ar")));
}

TEST_F(BidiFormatterCts, TestBuilderIsRtlContext) {
    EXPECT_FALSE(BidiFormatter::Builder(false).build().isRtlContext());
    EXPECT_TRUE(BidiFormatter::Builder(true).build().isRtlContext());
}

TEST_F(BidiFormatterCts, TestIsRtl) {
    EXPECT_TRUE(BidiFormatter::getInstance(true).isRtl(HE));
    EXPECT_TRUE(BidiFormatter::getInstance(false).isRtl(HE));

    EXPECT_FALSE(BidiFormatter::getInstance(true).isRtl(EN));
    EXPECT_FALSE(BidiFormatter::getInstance(false).isRtl(EN));
}

TEST_F(BidiFormatterCts, TestUnicodeWrap) {
    // Make sure an input of null doesn't crash anything.
    EXPECT_EQ(nullptr, LTR_FMT.unicodeWrap((const CharSequence*)nullptr));

    // Uniform directionality in opposite context.
    EXPECT_EQ(cat({RLE, u".", HE, u".", PDF, LRM}), // uniform dir opposite to LTR context
            LTR_FMT_EXIT_RESET.unicodeWrap(cat({u".", HE, u"."})));
    EXPECT_EQ(cat({LRM, RLE, u".", HE, u".", PDF, LRM}), // ..., stereo reset
            LTR_FMT.unicodeWrap(cat({u".", HE, u"."})));
    EXPECT_EQ(cat({RLE, u".", HE, u".", PDF}), // ..., no isolation
            LTR_FMT.unicodeWrap(cat({u".", HE, u"."}), false));
    EXPECT_EQ(cat({RLE, u".", PDF, LRM}), // neutral treated as opposite to LTR context
            LTR_FMT_EXIT_RESET.unicodeWrap(u".", TextDirectionHeuristics::RTL));
    EXPECT_EQ(cat({LRE, u".", EN, u".", PDF, RLM}), // uniform dir opposite to RTL context
            RTL_FMT_EXIT_RESET.unicodeWrap(cat({u".", EN, u"."})));
    EXPECT_EQ(cat({RLM, LRE, u".", EN, u".", PDF, RLM}), // ..., stereo reset
            RTL_FMT.unicodeWrap(cat({u".", EN, u"."})));
    EXPECT_EQ(cat({LRE, u".", EN, u".", PDF}), // ..., no isolation
            RTL_FMT.unicodeWrap(cat({u".", EN, u"."}), false));
    EXPECT_EQ(cat({LRE, u".", PDF, RLM}), // neutral treated as opposite to RTL context
            RTL_FMT_EXIT_RESET.unicodeWrap(u".", TextDirectionHeuristics::LTR));

    // We test mixed-directionality cases only with an explicit overall
    // directionality parameter because the estimation logic is outside the
    // sphere of BidiFormatter, and different estimators will treat them
    // differently.

    // Overall directionality matching context, but with opposite exit directionality.
    EXPECT_EQ(cat({EN, HE, LRM}), // exit dir opposite to LTR context
            LTR_FMT_EXIT_RESET.unicodeWrap(cat({EN, HE}), TextDirectionHeuristics::LTR));
    EXPECT_EQ(cat({EN, HE, LRM}), // ..., stereo reset
            LTR_FMT.unicodeWrap(cat({EN, HE}), TextDirectionHeuristics::LTR));
    EXPECT_EQ(cat({EN, HE}), // ..., no isolation
            LTR_FMT.unicodeWrap(cat({EN, HE}), TextDirectionHeuristics::LTR, false));

    EXPECT_EQ(cat({HE, EN, RLM}), // exit dir opposite to RTL context
            RTL_FMT_EXIT_RESET.unicodeWrap(cat({HE, EN}), TextDirectionHeuristics::RTL));
    EXPECT_EQ(cat({HE, EN, RLM}), // ..., stereo reset
            RTL_FMT.unicodeWrap(cat({HE, EN}), TextDirectionHeuristics::RTL));
    EXPECT_EQ(cat({HE, EN}), // ..., no isolation
            RTL_FMT.unicodeWrap(cat({HE, EN}), TextDirectionHeuristics::RTL, false));

    // Overall directionality matching context, but with opposite entry directionality.
    EXPECT_EQ(cat({HE, EN}), // entry dir opposite to LTR context
            LTR_FMT_EXIT_RESET.unicodeWrap(cat({HE, EN}), TextDirectionHeuristics::LTR));
    EXPECT_EQ(cat({LRM, HE, EN}), // ..., stereo reset
            LTR_FMT.unicodeWrap(cat({HE, EN}), TextDirectionHeuristics::LTR));
    EXPECT_EQ(cat({HE, EN}), // ..., no isolation
            LTR_FMT.unicodeWrap(cat({HE, EN}), TextDirectionHeuristics::LTR, false));

    EXPECT_EQ(cat({EN, HE}), // entry dir opposite to RTL context
            RTL_FMT_EXIT_RESET.unicodeWrap(cat({EN, HE}), TextDirectionHeuristics::RTL));
    EXPECT_EQ(cat({RLM, EN, HE}), // ..., stereo reset
            RTL_FMT.unicodeWrap(cat({EN, HE}), TextDirectionHeuristics::RTL));
    EXPECT_EQ(cat({EN, HE}), // ..., no isolation
            RTL_FMT.unicodeWrap(cat({EN, HE}), TextDirectionHeuristics::RTL, false));

    // Overall directionality matching context, but with opposite entry and
    // exit directionality.
    EXPECT_EQ(cat({HE, EN, HE, LRM}), // entry and exit dir opposite to LTR context
            LTR_FMT_EXIT_RESET.unicodeWrap(cat({HE, EN, HE}), TextDirectionHeuristics::LTR));
    EXPECT_EQ(cat({LRM, HE, EN, HE, LRM}), // ..., stereo reset
            LTR_FMT.unicodeWrap(cat({HE, EN, HE}), TextDirectionHeuristics::LTR));
    EXPECT_EQ(cat({HE, EN, HE}), // ..., no isolation
            LTR_FMT_EXIT_RESET.unicodeWrap(cat({HE, EN, HE}),
                    TextDirectionHeuristics::LTR, false));

    EXPECT_EQ(cat({EN, HE, EN, RLM}), // entry and exit dir opposite to RTL context
            RTL_FMT_EXIT_RESET.unicodeWrap(cat({EN, HE, EN}), TextDirectionHeuristics::RTL));
    EXPECT_EQ(cat({EN, HE, EN}), // ..., no isolation
            RTL_FMT_EXIT_RESET.unicodeWrap(cat({EN, HE, EN}),
                    TextDirectionHeuristics::RTL, false));

    // Entry and exit directionality matching context, but with opposite
    // overall directionality.
    EXPECT_EQ(cat({RLE, EN, HE, EN, PDF, LRM}), // overall dir opposite to LTR context
            LTR_FMT_EXIT_RESET.unicodeWrap(cat({EN, HE, EN}), TextDirectionHeuristics::RTL));
    EXPECT_EQ(cat({LRM, RLE, EN, HE, EN, PDF, LRM}), // ..., stereo reset
            LTR_FMT.unicodeWrap(cat({EN, HE, EN}), TextDirectionHeuristics::RTL));
    EXPECT_EQ(cat({RLE, EN, HE, EN, PDF}), // ..., no isolation
            LTR_FMT_EXIT_RESET.unicodeWrap(cat({EN, HE, EN}),
                    TextDirectionHeuristics::RTL, false));

    EXPECT_EQ(cat({LRE, HE, EN, HE, PDF, RLM}), // overall dir opposite to RTL context
            RTL_FMT_EXIT_RESET.unicodeWrap(cat({HE, EN, HE}), TextDirectionHeuristics::LTR));
    EXPECT_EQ(cat({RLM, LRE, HE, EN, HE, PDF, RLM}), // ..., stereo reset
            RTL_FMT.unicodeWrap(cat({HE, EN, HE}), TextDirectionHeuristics::LTR));
    EXPECT_EQ(cat({LRE, HE, EN, HE, PDF}), // ..., no isolation
            RTL_FMT_EXIT_RESET.unicodeWrap(cat({HE, EN, HE}),
                    TextDirectionHeuristics::LTR, false));
}

TEST_F(BidiFormatterCts, TestGetStereoReset) {
    EXPECT_TRUE(LTR_FMT.getStereoReset());
    EXPECT_TRUE(RTL_FMT.getStereoReset());
    EXPECT_FALSE(LTR_FMT_EXIT_RESET.getStereoReset());
    EXPECT_FALSE(RTL_FMT_EXIT_RESET.getStereoReset());
}

TEST_F(BidiFormatterCts, TestBuilder_construction) {
    const BidiFormatter defaultFmt = BidiFormatter::Builder().build();
    // Test that the default locale and the BidiFormatter's locale have the
    // same direction (AOSP: ULocale.getDefault().isRightToLeft()).
    const bool defaultRtl = TextUtils::getLayoutDirectionFromLocale(Locale::getDefault())
            == View::LAYOUT_DIRECTION_RTL;
    EXPECT_EQ(defaultRtl, defaultFmt.isRtlContext());

    const BidiFormatter ltrFmt = BidiFormatter::Builder(false).build();
    EXPECT_FALSE(ltrFmt.isRtlContext());

    const BidiFormatter rtlFmt = BidiFormatter::Builder(true).build();
    EXPECT_TRUE(rtlFmt.isRtlContext());

    const BidiFormatter englishFmt = BidiFormatter::Builder(Locale::ENGLISH).build();
    EXPECT_FALSE(englishFmt.isRtlContext());

    const BidiFormatter arabicFmt =
            BidiFormatter::Builder(Locale::forLanguageTag("ar")).build();
    EXPECT_TRUE(arabicFmt.isRtlContext());
}

TEST_F(BidiFormatterCts, TestBuilder_setTextDirectionHeuristic) {
    const BidiFormatter defaultFmt = BidiFormatter::Builder().build();
    EXPECT_FALSE(defaultFmt.isRtl(cat({EN, HE, EN})));

    const BidiFormatter modifiedFmt = BidiFormatter::Builder().setTextDirectionHeuristic(
            TextDirectionHeuristics::ANYRTL_LTR).build();
    EXPECT_TRUE(modifiedFmt.isRtl(cat({EN, HE, EN})));
}

// Common tail of TestCharSequenceApis: wrap src with the unicodeWrap variant
// selected by args..., then check the wrapped text, the single propagated
// span (a clone of the source RelativeSizeSpan — see header note) and its
// bounds.
template <typename... Args>
static void checkWrappedSpanned(const BidiFormatter& fmt, const SpannableString& src,
        const std::u16string& expected, Args&&... args) {
    CharSequence* wrapped = fmt.unicodeWrap(&src, std::forward<Args>(args)...);
    ASSERT_NE(nullptr, wrapped);
    EXPECT_EQ(expected, wrapped->toUTF16());

    const Spanned* spanned = dynamic_cast<const Spanned*>(wrapped);
    ASSERT_NE(nullptr, spanned);
    const auto spans = spanned->getSpans(0, (int)spanned->length(),
            make_span_filter<ParcelableSpan>());
    ASSERT_EQ(1u, spans.size());
    // AOSP asserts span identity; CDROID's owned-span model propagates a
    // clone, so verify type and value instead.
    const RelativeSizeSpan* sizeSpan = dynamic_cast<const RelativeSizeSpan*>(spans[0]);
    ASSERT_NE(nullptr, sizeSpan);
    EXPECT_FLOAT_EQ(1.2f, sizeSpan->getSizeChange());
    EXPECT_EQ(0, spanned->getSpanStart(spans[0]));
    EXPECT_EQ((int)EN.length(), spanned->getSpanEnd(spans[0]));

    delete wrapped; // caller-owned result
}

TEST_F(BidiFormatterCts, TestCharSequenceApis) {
    const SpannableString CS_HE(HE);
    EXPECT_TRUE(BidiFormatter::getInstance(true).isRtl(&CS_HE));

    // The SpannableString owns the span (non-NoCopySpan -> container-owned).
    SpannableString CS_EN_HE(cat({EN, HE}));
    RelativeSizeSpan* RELATIVE_SIZE_SPAN = new RelativeSizeSpan(1.2f);
    CS_EN_HE.setSpan(RELATIVE_SIZE_SPAN, 0, (int)EN.length(),
            Spanned::SPAN_INCLUSIVE_INCLUSIVE);

    checkWrappedSpanned(LTR_FMT, CS_EN_HE, cat({EN, HE, LRM})); // unicodeWrap(cs)
    checkWrappedSpanned(LTR_FMT, CS_EN_HE, cat({EN, HE, LRM}), // unicodeWrap(cs, heuristic)
            TextDirectionHeuristics::LTR);
    checkWrappedSpanned(LTR_FMT, CS_EN_HE, cat({EN, HE}), false); // unicodeWrap(cs, isolate)
    checkWrappedSpanned(LTR_FMT, CS_EN_HE, cat({EN, HE}), // unicodeWrap(cs, heuristic, isolate)
            TextDirectionHeuristics::LTR, false);
}

} // namespace
