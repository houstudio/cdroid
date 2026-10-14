// Port of AOSP CTS InputFilter_LengthFilterTest + InputFilter_AllCapsTest
// (android-12) — implicit filter application through Editable edits and the
// explicit filter() contract.
//
// Adaptations / gaps:
//  - AllCaps has no Locale ctor in the port (locale-insensitive, matching
//    AllCapsTransformationMethod) — testFilter_turkish is DEFERRED.
//  - filter() returns an OWNED CharSequence* (nullptr = accept original);
//    the ported explicit cases delete the returned object after comparing.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <guienvironment.h>
#include <text/inputfilter.h>
#include <text/spannablestringbuilder.h>

using namespace cdroid;

namespace {

class InputFilterCts : public testing::Test {
protected:
    void TearDown() override { pumpFor(50); }
};

TEST_F(InputFilterCts, LengthFilter) {
    InputFilter::LengthFilter lengthFilter(10);
    InputFilter* filters[] = {&lengthFilter};

    ASSERT_EQ(10, lengthFilter.getMax());

    // filter() implicitly invoked: edits through the filtered Editable cap
    // the total length at 10.
    SpannableStringBuilder source(u"abc");
    SpannableStringBuilder dest(u"abcdefgh");
    dest.setFilters(filters, 1);

    dest.insert(1, source);
    ASSERT_EQ(u"aabbcdefgh", std::u16string(dest.toUTF16()));

    dest.replace(5, 8, source);
    ASSERT_EQ(u"aabbcabcgh", std::u16string(dest.toUTF16()));

    // AOSP dest.delete(1, 3) == replace(1, 3, "").
    SpannableStringBuilder empty;
    dest.replace(1, 3, empty);
    ASSERT_EQ(u"abcabcgh", std::u16string(dest.toUTF16()));

    // filter() explicitly invoked.
    SpannableStringBuilder dest2(u"abcdefgh");
    SpannableStringBuilder beforeFilter(u"TestLengthFilter");
    CharSequence* afterFilter = lengthFilter.filter(&beforeFilter, 0,
            beforeFilter.length(), &dest2, 0, dest2.length());
    ASSERT_NE(nullptr, afterFilter);
    ASSERT_EQ(u"TestLength", std::u16string(afterFilter->toUTF16()));
    delete afterFilter;
}

TEST_F(InputFilterCts, AllCaps) {
    InputFilter::AllCaps allCaps;
    InputFilter* filters[] = {&allCaps};

    SpannableStringBuilder source(u"Caps");
    SpannableStringBuilder dest(u"AllTest");
    dest.setFilters(filters, 1);

    dest.insert(3, source);
    ASSERT_EQ(u"AllCAPSTest", std::u16string(dest.toUTF16()));

    dest.replace(7, 11, source);
    ASSERT_EQ(u"AllCAPSCAPS", std::u16string(dest.toUTF16()));

    SpannableStringBuilder empty;
    dest.replace(0, 4, empty);
    ASSERT_EQ(u"APSCAPS", std::u16string(dest.toUTF16()));

    // Explicit: filter("TestFilter", 2, 7, ...) -> "STFIL".
    SpannableStringBuilder dest2;
    SpannableStringBuilder beforeFilter(u"TestFilter");
    CharSequence* afterFilter = allCaps.filter(&beforeFilter, 2, 7, &dest2, 0,
            beforeFilter.length());
    ASSERT_NE(nullptr, afterFilter);
    ASSERT_EQ(u"STFIL", std::u16string(afterFilter->toUTF16()));
    delete afterFilter;
}

// AOSP testFilter_nonBMP: a full surrogate pair uppercases; an isolated
// trailing half is left alone (nullptr = keep original).
TEST_F(InputFilterCts, AllCaps_NonBMP) {
    InputFilter::AllCaps allCaps;
    // DESERET SMALL LETTER BEE (U+1043A) / CAPITAL (U+10412) as pairs.
    const std::u16string lowerBee = {0xD801, 0xDC3A};
    const std::u16string upperBee = {0xD801, 0xDC12};
    SpannableStringBuilder source(lowerBee);
    SpannableStringBuilder dest;

    CharSequence* whole = allCaps.filter(&source, 0, source.length(), &dest, 0, 0);
    ASSERT_NE(nullptr, whole);
    ASSERT_EQ(upperBee, std::u16string(whole->toUTF16()));
    delete whole;

    CharSequence* half = allCaps.filter(&source, 0, 1, &dest, 0, 0);
    ASSERT_EQ(nullptr, half);
}

// AOSP testFilter_titlecase: ǈ (U+01C8) uppercases to Ǉ (U+01C7).
TEST_F(InputFilterCts, AllCaps_Titlecase) {
    InputFilter::AllCaps allCaps;
    const std::u16string sourceText = {0x01C8};
    const std::u16string expected = {0x01C7};
    SpannableStringBuilder source(sourceText);
    SpannableStringBuilder dest;

    CharSequence* result = allCaps.filter(&source, 0, source.length(), &dest, 0, 0);
    ASSERT_NE(nullptr, result);
    ASSERT_EQ(expected, std::u16string(result->toUTF16()));
    delete result;
}

// DEFERRED (framework): AllCaps has no Locale ctor (locale-insensitive port)
// — the Turkish dotted-I and Greek decomposed-accent cases
// (testFilter_turkish / testFilter_greekWithSpans) need locale wiring first.

}  // namespace
