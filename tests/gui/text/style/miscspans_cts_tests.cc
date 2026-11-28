// Port of AOSP CTS CharacterStyleTest + ClickableSpanTest + URLSpanTest
// (android-16).
//
//  - CharacterStyle.wrap/getUnderlying: android-36 wrap is TWO-armed — a
//    MetricAffectingSpan is wrapped in a MetricAffectingSpan passthrough
//    (the wrapper still reports instanceof MetricAffectingSpan), anything
//    else in a plain Passthrough; wrap(null) returns a NON-null wrapper.
//  - ClickableSpan.updateDrawState: underline + paint color = linkColor.
//  - URLSpan: ctor/getURL round-trip. onClick is an intentional no-op stub
//    on the port (AOSP verifies the MockURLSpanTestActivity launch through
//    Instrumentation/ActivityMonitor — no Activity infra here).
//
// Parcel surface (writeToParcel/parcel ctor) landed with the span parcel
// faces; the former URLSpan skip stubs now run the AOSP bodies (round-trip
// idiom per stackview_family_cts_rider.cc).
#include <gtest/gtest.h>
#include <cdroid.h>
#include <string>
#include <text/parcelablespan.h>
#include <text/style/metricaffectingspan.h>
#include <text/style/clickablespan.h>
#include <text/spannablestring.h>

using namespace cdroid;

namespace {

class MyCharacterStyle : public CharacterStyle {
public:
    void updateDrawState(TextPaint& tp) const override {}
};

class MyClickableSpan : public ClickableSpan {
public:
    void onClick(View& widget) const override {}
};

// Port of testWrap.
TEST(MiscSpansCts, CharacterStyleWrap) {
    // use a MetricAffectingSpan
    MetricAffectingSpan* metricAffectingSpan = new SuperscriptSpan();
    CharacterStyle* result = CharacterStyle::wrap(metricAffectingSpan);
    ASSERT_NE(nullptr, result);
    ASSERT_EQ(metricAffectingSpan, result->getUnderlying());
    ASSERT_NE((ParcelableSpan*) metricAffectingSpan, (ParcelableSpan*) result);
    // The wrapper must still be a MetricAffectingSpan (android-36 two-arm wrap).
    ASSERT_NE(nullptr, dynamic_cast<MetricAffectingSpan*>(result));
    delete result;
    delete metricAffectingSpan;

    // use a no-MetricAffectingSpan
    CharacterStyle* characterStyle = new MyCharacterStyle();
    result = CharacterStyle::wrap(characterStyle);
    ASSERT_NE(nullptr, result);
    ASSERT_NE(nullptr, dynamic_cast<CharacterStyle*>(result));
    ASSERT_EQ((CharacterStyle*) characterStyle, result->getUnderlying());
    ASSERT_NE((ParcelableSpan*) characterStyle, (ParcelableSpan*) result);
    delete result;
    delete characterStyle;

    // AOSP passes (MetricAffectingSpan) null and (CharacterStyle) null and
    // asserts a non-null wrapper comes back (Passthrough(null)); `null
    // instanceof MetricAffectingSpan` is false, so both nulls take the
    // plain-passthrough arm.
    result = CharacterStyle::wrap((MetricAffectingSpan*) nullptr);
    ASSERT_NE(nullptr, result);
    ASSERT_NE(nullptr, dynamic_cast<CharacterStylePassthrough*>(result));
    delete result;

    result = CharacterStyle::wrap((CharacterStyle*) nullptr);
    ASSERT_NE(nullptr, result);
    ASSERT_NE(nullptr, dynamic_cast<CharacterStylePassthrough*>(result));
    delete result;
}

// Port of testGetUnderlying.
TEST(MiscSpansCts, CharacterStyleGetUnderlying) {
    CharacterStyle* expected = new MyCharacterStyle();
    ASSERT_EQ((CharacterStyle*) expected, expected->getUnderlying());
    delete expected;

    MetricAffectingSpan* metricAffectingSpan = new SuperscriptSpan();
    CharacterStyle* result = CharacterStyle::wrap(metricAffectingSpan);
    ASSERT_NE(nullptr, result);
    ASSERT_NE(nullptr, dynamic_cast<MetricAffectingSpan*>(result));
    ASSERT_EQ(metricAffectingSpan, result->getUnderlying());
    delete result;
    delete metricAffectingSpan;
}

// Port of testUpdateDrawState.
TEST(MiscSpansCts, ClickableSpanUpdateDrawState) {
    MyClickableSpan clickableSpan;

    TextPaint tp;
    tp.linkColor = Color::RED;
    tp.setUnderlineText(false);
    ASSERT_FALSE(tp.isUnderlineText());

    clickableSpan.updateDrawState(tp);
    ASSERT_EQ(Color::RED, tp.getColor());
    ASSERT_TRUE(tp.isUnderlineText());

    tp.linkColor = Color::BLUE;
    clickableSpan.updateDrawState(tp);
    ASSERT_EQ(Color::BLUE, tp.getColor());
    ASSERT_TRUE(tp.isUnderlineText());
}

// AOSP testUpdateDrawStateNull expects a NullPointerException; the port's
// updateDrawState takes TextPaint& (a reference), so a null paint is not a
// representable call — the case is not portable and is skipped by omission.

// ---- URLSpan (AOSP URLSpanTest) ----

// The scheme must be "ctstesttext" in AOSP so the URL launches
// MockURLSpanTestActivity; the string is otherwise opaque to the span.
static const std::string URL_SPAN_TEST_URL = "ctstesttext://urlSpan/test";

// Port of testConstructor (the parcel-ctor half inside the AOSP try block
// is covered by the URLSpanWriteToParcel case below).
TEST(MiscSpansCts, URLSpanConstructor) {
    URLSpan urlSpan(URL_SPAN_TEST_URL);
    (void) urlSpan;
}

// Port of testGetURL.
TEST(MiscSpansCts, URLSpanGetURL) {
    URLSpan urlSpan(URL_SPAN_TEST_URL);
    ASSERT_EQ(URL_SPAN_TEST_URL, urlSpan.getURL());
}

// Port of testOnClick: AOSP asserts the MockURLSpanTestActivity launch via
// Instrumentation.addMonitor + runOnUiThread — no Activity/intent-scheme
// infrastructure in the port (the port's URLSpan::onClick is a no-op stub).
TEST(MiscSpansCts, URLSpanOnClick) {
    GTEST_SKIP() << "needs Activity/Instrumentation intent-launch infra";
}

// AOSP testOnClickFailure expects a NullPointerException for onClick(null);
// the port's onClick takes View& (a reference), so the null call is not a
// representable call — skipped by omission.

// Port of testDescribeContents (AOSP just calls the method).
TEST(MiscSpansCts, URLSpanDescribeContents) {
    URLSpan urlSpan(URL_SPAN_TEST_URL);
    (void) urlSpan.describeContents();
}

// Port of testGetSpanTypeId (AOSP just calls the method).
TEST(MiscSpansCts, URLSpanGetSpanTypeId) {
    URLSpan urlSpan(URL_SPAN_TEST_URL);
    (void) urlSpan.getSpanTypeId();
}

// Port of testWriteToParcel (AOSP round-trips the URL string).
TEST(MiscSpansCts, URLSpanWriteToParcel) {
    cdroid::Parcel parcel;
    URLSpan urlSpan(URL_SPAN_TEST_URL);
    urlSpan.writeToParcel(parcel, 0);
    parcel.setDataPosition(0);
    URLSpan u(parcel);
    ASSERT_EQ(URL_SPAN_TEST_URL, u.getURL());
}

// Review follow-up convention (see paragraphmarginspans_cts_tests.cc): the
// clone() override is the load-bearing wall of the SpannableString deep-copy
// path — not covered by the android-16 CTS.
TEST(MiscSpansCts, CloneThroughCopyURLSpan) {
    SpannableString src(std::u16string(u"hello"));
    src.setSpan(new URLSpan(URL_SPAN_TEST_URL), 0, 5,
                Spanned::SPAN_EXCLUSIVE_EXCLUSIVE);
    SpannableString copy(&src, false);
    const auto spans = copy.getSpans(0, 5, make_span_filter<URLSpan>());
    ASSERT_EQ(1u, spans.size());
    const auto* cloned = dynamic_cast<const URLSpan*>(spans[0]);
    ASSERT_NE(nullptr, cloned);
    ASSERT_EQ(URL_SPAN_TEST_URL, cloned->getURL());
}

}  // namespace
