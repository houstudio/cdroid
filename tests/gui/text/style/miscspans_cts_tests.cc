// Port of AOSP CTS CharacterStyleTest + ClickableSpanTest (android-16).
//
//  - CharacterStyle.wrap/getUnderlying: android-36 wrap is TWO-armed — a
//    MetricAffectingSpan is wrapped in a MetricAffectingSpan passthrough
//    (the wrapper still reports instanceof MetricAffectingSpan), anything
//    else in a plain Passthrough; wrap(null) returns a NON-null wrapper.
//  - ClickableSpan.updateDrawState: underline + paint color = linkColor.
//
// Parcel surface (writeToParcel/parcel ctor) is absent from the port's
// spans; parcel cases across the span suites are skipped by omission (see
// paragraphmarginspans_cts_tests.cc for the named skip stubs).
#include <gtest/gtest.h>
#include <cdroid.h>
#include <text/parcelablespan.h>
#include <text/style/metricaffectingspan.h>
#include <text/style/clickablespan.h>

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

}  // namespace
