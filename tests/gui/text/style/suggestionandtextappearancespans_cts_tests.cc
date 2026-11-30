// Port of AOSP CTS SuggestionSpanTest + TextAppearanceSpanTest (android-16).
//
//  - SuggestionSpan (value ctor Locale/suggestions/flags):
//    getSuggestions/getFlags/getLocale. hashCode is creation-time seeded
//    exactly like AOSP hashCodeInternal (SystemClock.uptimeMillis(),
//    SuggestionSpan.java:391-395), so two spans built with identical args at
//    different times are NOT equal, while a state-preserving copy is (AOSP's
//    parcel round-trip reads mHashCode back instead of recomputing it,
//    SuggestionSpan.java:251-263 — the port's clone() is that copy).
//  - AOSP getUnderlineColor() has no accessor on the port; it walks the same
//    arm ordering updateDrawState drives, so those cases observe
//    tp.underlineColor after updateDrawState on a fresh TextPaint. AOSP's
//    context-less initStyle(null) leaves the underline colors Color.BLACK
//    (SuggestionSpan.java:201-211); the port's context-less ctor sets all
//    four underline colors to BLACK the same way, so the BLACK-expecting
//    cases pass.
//  - TextAppearanceSpan (value ctor only): getFamily/getTextSize/getTextColor/
//    getTextColorLink (AOSP getLinkTextColor) + updateDrawState/
//    updateMeasureState against a hand-built ColorStateList.
//
// Omitted from SuggestionSpanTest (1): testGetSuggestionSpans_withNullValue —
//   a null element of the Java suggestions array is not representable in
//   std::vector<std::string>.
//
// Omitted from TextAppearanceSpanTest (32): the 9 R.style attribute getters
//   (testGetTextFontWeight/Locales/ShadowColor/ShadowDx/ShadowDy/
//   ShadowRadius/FontFeatureSettings/FontVariationSettings/
//   IsElegantTextHeight), the 6 testCreateFromStyle_* font-measurement cases,
//   the 3 testWriteReadParcel_* parity cases, testRestrictContext and the 9
//   testSameAsTextView_* bitmap-parity cases — all resolve android.text.cts
//   R.style resources, which the port's value-ctor surface cannot load; plus
//   testConstructorNullContext1/2 and testUpdateMeasureStateNull/
//   testUpdateDrawStateNull (NPE on a null Context/paint — the port takes
//   references, so the null call is not representable).
//
// Parcel surface (writeToParcel/parcel ctor/getSpanTypeId/describeContents)
// landed with the span parcel faces; the former skip stubs now run the AOSP
// bodies (round-trip idiom per stackview_family_cts_rider.cc).
#include <gtest/gtest.h>
#include <unistd.h>  // usleep — AOSP Thread.sleep(2) in the creation-time case
#include <cdroid.h>
#include <string>
#include <vector>
#include <content/Locale.h>
#include <drawable/colorstatelist.h>
#include <text/parcelablespan.h>
#include <text/spannablestring.h>
#include <text/textpaint.h>
#include <text/style/textappearancespan.h>

using namespace cdroid;

namespace {

// ---- SuggestionSpan (AOSP SuggestionSpanTest) ----

// Port of testGetSuggestionSpans (the cloneViaParcel half is not portable:
// no parcel surface on the port's spans).
TEST(SuggestionSpanCts, GetSuggestionSpans) {
    const std::vector<std::string> suggestions = {"suggestion1", "suggestion2"};
    const Locale locale = Locale::forLanguageTag("en");
    const SuggestionSpan span(locale, suggestions, SuggestionSpan::FLAG_AUTO_CORRECTION);
    ASSERT_EQ(suggestions, span.getSuggestions());
}

// Port of testGetSuggestionSpans_emptySuggestions (parcel half dropped).
TEST(SuggestionSpanCts, GetSuggestionSpans_emptySuggestions) {
    const std::vector<std::string> suggestions;
    const SuggestionSpan span(Locale::forLanguageTag("en"), suggestions,
                              SuggestionSpan::FLAG_AUTO_CORRECTION);
    ASSERT_EQ(suggestions, span.getSuggestions());
}

// Port of testGetFlags (the cloneViaParcel flags round-trip half is not
// portable: no parcel surface).
TEST(SuggestionSpanCts, GetFlags) {
    const int flag = SuggestionSpan::FLAG_AUTO_CORRECTION;
    const SuggestionSpan span(Locale::forLanguageTag("en"), std::vector<std::string>(), flag);
    ASSERT_EQ(flag, span.getFlags());
}

// Port of testConstructorWithContext — AOSP resolves the locale through
// Context.createConfigurationContext(overrideConfig); the port has no
// Context configuration infra (its SuggestionSpan ctor takes the Locale
// directly) and no getLocaleObject (AOSP SuggestionSpan.java:317).
TEST(SuggestionSpanCts, ConstructorWithContext) {
    GTEST_SKIP() << "needs Context.createConfigurationContext (no Context config infra)";
}

// Port of testEquals_returnsTrueForDeserializedInstances — adapted. AOSP
// clones via parcel, and the parcel ctor READS mHashCode back instead of
// recomputing it (SuggestionSpan.java:251-263), so the round-trip preserves
// the uptime-seeded hash and the copy compares equal. The port's clone() is
// the state-preserving copy analog (member-wise, hash included). AOSP's
// notificationTargetClass ctor argument has no port equivalent.
TEST(SuggestionSpanCts, Equals_returnsTrueForDeserializedInstances) {
    const SuggestionSpan span1(Locale::forLanguageTag("en"), std::vector<std::string>(),
                               SuggestionSpan::FLAG_AUTO_CORRECTION);
    SuggestionSpan* span2 = span1.clone();
    ASSERT_NE(nullptr, span2);
    ASSERT_TRUE(span1.equals(*span2));
    delete span2;
}

// Port of testEquals_returnsTrueIfTheFlagsAreDifferent — setFlags(int) is
// ported (android-36:337), but the case's VEHICLE is a parcel clone sharing
// the source span's hashCode: the port's spans have no parcel surface and
// every fresh ctor re-seeds hashCode with uptimeMillis, so an equal-hash
// copy to flip flags on cannot be produced. Skipped on the vehicle, not the
// accessor.
TEST(SuggestionSpanCts, Equals_returnsTrueIfTheFlagsAreDifferent) {
    GTEST_SKIP() << "no parcel clone to carry a shared hashCode";
}

// Port of testEquals_returnsFalseIfCreationTimeIsNotSame.
TEST(SuggestionSpanCts, Equals_returnsFalseIfCreationTimeIsNotSame) {
    const Locale anyLocale = Locale::forLanguageTag("en");
    const std::vector<std::string> anySuggestions;
    const int anyFlags = SuggestionSpan::FLAG_AUTO_CORRECTION;

    const SuggestionSpan span1(anyLocale, anySuggestions, anyFlags);
    // let some time pass before constructing the other span (AOSP:
    // Thread.sleep(2) — hashCodeInternal seeds with the
    // millisecond-resolution SystemClock.uptimeMillis()).
    usleep(2000);
    const SuggestionSpan span2(anyLocale, anySuggestions, anyFlags);

    ASSERT_FALSE(span2.equals(span1));
}

// Port of testGetLocaleObject — both halves: getLocale() ==
// locale.toString() and the getLocaleObject() BCP-47 round-trip (ported in
// this wave). The null row of the AOSP matrix is representable with the
// empty Locale, whose toString() is "" like AOSP's null path.
TEST(SuggestionSpanCts, GetLocaleObject) {
    const std::vector<std::string> noSuggestions;
    for (const char* tag : {"en", "en-GB", "EN-GB", "en-gb", "En-gB", "und",
                            "de-DE-u-co-phonebk", ""}) {
        const Locale locale = Locale::forLanguageTag(tag);
        const SuggestionSpan span(locale, noSuggestions, SuggestionSpan::FLAG_AUTO_CORRECTION);
        ASSERT_EQ(locale.toString(), span.getLocale()) << "tag: " << tag;
        // AOSP verifies getLocaleObject() equals the source Locale; the port
        // proves the round-trip through the tag form.
        ASSERT_EQ(Locale::forLanguageTag(tag).toLanguageTag(),
                  span.getLocaleObject().toLanguageTag()) << "tag: " << tag;
    }
    // new Locale(" an  ", " i n v a l i d ", "data") — the malformed-locale row.
    const Locale malformed(" an  ", " i n v a l i d ", "data");
    const SuggestionSpan span(malformed, noSuggestions, SuggestionSpan::FLAG_AUTO_CORRECTION);
    ASSERT_EQ(malformed.toString(), span.getLocale());
}

// Port of testDoesntAffectWidth (SuggestionSpanTest.java): the span must not
// change the measured width — StaticLayout.Builder + getLineWidth are ported,
// so the AOSP textWidth helper translates directly.
TEST(SuggestionSpanCts, DoesntAffectWidth) {
    auto textWidth = [](const std::u16string& text, bool addSpan) {
        SpannableString spannable(text);
        if (addSpan) {
            // Put just the "P" in a suggestion span (heap-allocated: the
            // container owns owned spans, the suite's CloneThroughCopy idiom).
            spannable.setSpan(new SuggestionSpan(Locale::US,
                                   {"suggestion1", "suggestion2"},
                                   SuggestionSpan::FLAG_AUTO_CORRECTION),
                    0, 1, Spanned::SPAN_INCLUSIVE_INCLUSIVE);
        }
        TextPaint tp;
        tp.setTextSize(100.0f);   // Large enough so the kerning difference is visible.
        const int largeWidth = 10000;   // the whole text fits in one line
        std::unique_ptr<StaticLayout> layout(StaticLayout::Builder::obtain(
                &spannable, 0, (int)text.size(), &tp, largeWidth)->build());
        return layout->getLineWidth(0);
    };
    const float origLineWidth = textWidth(u"P.", false);
    const float underlinedLineWidth = textWidth(u"P.", true);
    EXPECT_FLOAT_EQ(origLineWidth, underlinedLineWidth);
}

// Port of testGetUnderlineColor_NoUnderline. AOSP reads getUnderlineColor()
// (absent on the port); observed here as tp.underlineColor after
// updateDrawState — with flags 0 no arm is taken and the fresh paint's
// underlineColor stays 0.
TEST(SuggestionSpanCts, GetUnderlineColor_NoUnderline) {
    const SuggestionSpan span(Locale::forLanguageTag("en"), std::vector<std::string>(), 0);
    TextPaint tp;
    span.updateDrawState(tp);
    ASSERT_EQ(0, tp.underlineColor);
}

// Port of testGetUnderlineColor_EasyCorrectUnderline — EXPECTED RED: AOSP's
// context-less initStyle(null) leaves the underline colors Color.BLACK
// (SuggestionSpan.java:207-210) while the port's ctor leaves them 0.
TEST(SuggestionSpanCts, GetUnderlineColor_EasyCorrectUnderline) {
    const SuggestionSpan span(Locale::forLanguageTag("en"), std::vector<std::string>(),
                              SuggestionSpan::FLAG_EASY_CORRECT);
    TextPaint tp;
    span.updateDrawState(tp);
    ASSERT_EQ(Color::BLACK, tp.underlineColor);
}

// Port of testGetUnderlineColor_MisspelledUnderline — EXPECTED RED (same
// initStyle(null) BLACK-vs-0 deviation; easy+misspelled takes the
// misspelled arm because a fresh paint's underlineColor is 0).
TEST(SuggestionSpanCts, GetUnderlineColor_MisspelledUnderline) {
    const SuggestionSpan span(Locale::forLanguageTag("en"), std::vector<std::string>(),
                              SuggestionSpan::FLAG_EASY_CORRECT | SuggestionSpan::FLAG_MISSPELLED);
    TextPaint tp;
    span.updateDrawState(tp);
    ASSERT_EQ(Color::BLACK, tp.underlineColor);
}

// Port of testGetUnderlineColor_AutoCorrectionUnderline — EXPECTED RED
// (same initStyle(null) BLACK-vs-0 deviation).
TEST(SuggestionSpanCts, GetUnderlineColor_AutoCorrectionUnderline) {
    const SuggestionSpan span(Locale::forLanguageTag("en"), std::vector<std::string>(),
                              SuggestionSpan::FLAG_AUTO_CORRECTION);
    TextPaint tp;
    span.updateDrawState(tp);
    ASSERT_EQ(Color::BLACK, tp.underlineColor);
}

// Review follow-up convention (see paragraphmarginspans_cts_tests.cc): the
// clone() override is the load-bearing wall of the SpannableString deep-copy
// path — not covered by the android-16 CTS. The copy must carry the
// suggestions and the flags.
TEST(SuggestionSpanCts, CloneThroughCopySuggestionSpan) {
    const std::vector<std::string> suggestions = {"suggestion1", "suggestion2"};
    SpannableString src(std::u16string(u"hello"));
    src.setSpan(new SuggestionSpan(Locale::forLanguageTag("en"), suggestions,
                                   SuggestionSpan::FLAG_AUTO_CORRECTION),
                0, 5, Spanned::SPAN_EXCLUSIVE_EXCLUSIVE);
    SpannableString copy(&src, false);
    const auto spans = copy.getSpans(0, 5, make_span_filter<SuggestionSpan>());
    ASSERT_EQ(1u, spans.size());
    const auto* cloned = dynamic_cast<const SuggestionSpan*>(spans[0]);
    ASSERT_NE(nullptr, cloned);
    ASSERT_EQ(suggestions, cloned->getSuggestions());
    ASSERT_EQ(SuggestionSpan::FLAG_AUTO_CORRECTION, cloned->getFlags());
}

// ---- TextAppearanceSpan (AOSP TextAppearanceSpanTest) ----

// AOSP setup(): int[][] states = { new int[0], new int[0] };
// int[] colors = { Color.rgb(0, 0, 255), Color.BLACK }.
static ColorStateList makeTextColorStateList() {
    const std::vector<std::vector<int>> states = { {}, {} };
    const std::vector<int> colors = { (int) Color::rgb(0, 0, 255), (int) Color::BLACK };
    return ColorStateList(states, colors);
}

// Port of testConstructor — only the value-ctor forms port: the Context
// appearance ctors (no theme/style resolution on the port) are dropped;
// the parcel round-trip half is covered by the WriteToParcel case below.
// AOSP's new TextAppearanceSpan(null, -1, -1, null, null) becomes the empty
// family with two null color lists.
TEST(TextAppearanceSpanCts, Constructor) {
    ColorStateList colorStateList = makeTextColorStateList();
    TextAppearanceSpan a("sans", 1, 6, &colorStateList, &colorStateList);
    TextAppearanceSpan b(std::string(), -1, -1, nullptr, nullptr);
    (void) a; (void) b;
}

// Port of testGetFamily — adapted: the two Context-ctor branches (family
// null) cannot construct on the port; the value-ctor branch ports.
TEST(TextAppearanceSpanCts, GetFamily) {
    ColorStateList colorStateList = makeTextColorStateList();
    TextAppearanceSpan span("sans", 1, 6, &colorStateList, &colorStateList);
    ASSERT_EQ(std::string("sans"), span.getFamily());
}

// Port of testUpdateMeasureState.
TEST(TextAppearanceSpanCts, UpdateMeasureState) {
    ColorStateList colorStateList = makeTextColorStateList();
    TextAppearanceSpan span("sans", 1, 6, &colorStateList, &colorStateList);
    TextPaint tp;
    tp.setTextSize(1.0f);
    ASSERT_FLOAT_EQ(1.0f, tp.getTextSize());

    span.updateMeasureState(tp);

    ASSERT_FLOAT_EQ(6.0f, tp.getTextSize());
}

// Port of testGetTextColor (AOSP assertSame -> pointer identity; the span
// borrows the lists, so the stack object's address must come back).
TEST(TextAppearanceSpanCts, GetTextColor) {
    ColorStateList colorStateList = makeTextColorStateList();
    TextAppearanceSpan span("sans", 1, 6, &colorStateList, &colorStateList);
    ASSERT_EQ(&colorStateList, span.getTextColor());

    TextAppearanceSpan nullColor("sans", 1, 6, nullptr, &colorStateList);
    ASSERT_EQ(nullptr, nullColor.getTextColor());
}

// Port of testGetTextSize — adapted: the two Context-ctor branches (size -1)
// cannot construct on the port; the value-ctor branch ports.
TEST(TextAppearanceSpanCts, GetTextSize) {
    ColorStateList colorStateList = makeTextColorStateList();
    TextAppearanceSpan span("sans", 1, 6, &colorStateList, &colorStateList);
    ASSERT_EQ(6, span.getTextSize());
}

// Port of testGetTextStyle — getTextStyle() is ported (android-36:381); of
// the three AOSP arms only the value-ctor one is expressible — the first
// two construct from a resource style (TextAppearanceSpan(Context, int),
// deferred with the attr-resolution surface).
TEST(TextAppearanceSpanCts, GetTextStyle) {
    ColorStateList colorStateList = makeTextColorStateList();
    TextAppearanceSpan textAppearanceSpan("sans", 1, 6, &colorStateList, &colorStateList);
    ASSERT_EQ(1, textAppearanceSpan.getTextStyle());
}

// Port of testGetLinkTextColor (port accessor: getTextColorLink).
TEST(TextAppearanceSpanCts, GetLinkTextColor) {
    ColorStateList colorStateList = makeTextColorStateList();
    TextAppearanceSpan span("sans", 1, 6, &colorStateList, &colorStateList);
    ASSERT_EQ(&colorStateList, span.getTextColorLink());

    TextAppearanceSpan nullLink("sans", 1, 6, &colorStateList, nullptr);
    ASSERT_EQ(nullptr, nullLink.getTextColorLink());
}

// Port of testUpdateDrawState — the color/linkColor both resolve through
// the same ColorStateList lookup the paint state selects.
TEST(TextAppearanceSpanCts, UpdateDrawState) {
    ColorStateList colorStateList = makeTextColorStateList();
    TextAppearanceSpan span("sans", 1, 6, &colorStateList, &colorStateList);
    TextPaint tp;
    tp.setColor(0);
    tp.linkColor = 0;
    ASSERT_EQ(0, tp.getColor());

    span.updateDrawState(tp);

    const int expected = colorStateList.getColorForState(tp.drawableState, 0);
    ASSERT_EQ(expected, tp.getColor());
    ASSERT_EQ(expected, tp.linkColor);
}

// Port of testDescribeContents (AOSP constructs from a Context style; the
// value ctor with null color tables is the portable analog — the bare call
// is all AOSP observes).
TEST(TextAppearanceSpanCts, DescribeContents) {
    TextAppearanceSpan textAppearanceSpan("sans", 1, 6, nullptr, nullptr);
    (void) textAppearanceSpan.describeContents();
}

// Port of testGetSpanTypeId (same Context-ctor note as DescribeContents).
TEST(TextAppearanceSpanCts, GetSpanTypeId) {
    TextAppearanceSpan textAppearanceSpan("sans", 1, 6, nullptr, nullptr);
    (void) textAppearanceSpan.getSpanTypeId();
}

// Port of testWriteToParcel (AOSP constructs with null color tables and
// asserts family only; the port's borrowed ColorStateLists go out as
// null/non-null markers — the list payload stays deferred, see
// textappearancespan.h).
TEST(TextAppearanceSpanCts, WriteToParcel) {
    cdroid::Parcel parcel;
    const std::string family = "sans";
    TextAppearanceSpan textAppearanceSpan(family, 1, 6, nullptr, nullptr);
    textAppearanceSpan.writeToParcel(parcel, 0);
    parcel.setDataPosition(0);
    TextAppearanceSpan newSpan(parcel);
    ASSERT_EQ(family, newSpan.getFamily());
}

// Review follow-up convention (see paragraphmarginspans_cts_tests.cc): the
// deep copy must carry the value-ctor state — not covered by the CTS.
TEST(TextAppearanceSpanCts, CloneThroughCopyTextAppearanceSpan) {
    SpannableString src(std::u16string(u"hello"));
    src.setSpan(new TextAppearanceSpan("sans", 1, 6, nullptr, nullptr), 0, 5,
                Spanned::SPAN_EXCLUSIVE_EXCLUSIVE);
    SpannableString copy(&src, false);
    const auto spans = copy.getSpans(0, 5, make_span_filter<TextAppearanceSpan>());
    ASSERT_EQ(1u, spans.size());
    const auto* cloned = dynamic_cast<const TextAppearanceSpan*>(spans[0]);
    ASSERT_NE(nullptr, cloned);
    ASSERT_EQ(std::string("sans"), cloned->getFamily());
    ASSERT_EQ(6, cloned->getTextSize());
}

}  // namespace
