#include <gtest/gtest.h>
#include <cdroid.h>
#include <content/Locale.h>
#include <content/numberformat.h>
#include <content/localedata.h>
#include <content/i18nbridge.h>

// java.text.NumberFormat percent face: the CLDR percent pattern's literal
// affixes ride along (en suffix "%", de suffix U+00A0+"%", tr PREFIX "%"),
// and parse() inverts the affix+multiplier pair.

class NUMBERFORMAT:public testing::Test{
   public:
   virtual void SetUp(){}
   virtual void TearDown(){}
};

TEST_F(NUMBERFORMAT, percent_suffix_en_zh){
    EXPECT_EQ(NumberFormat::getPercentInstance(Locale("en", "US"))->format(0.5), "50%");
    EXPECT_EQ(NumberFormat::getPercentInstance(Locale("zh", "CN"))->format(0.5), "50%");
}

TEST_F(NUMBERFORMAT, percent_suffix_de_nbsp){
    // de "#,##0 %": narrow (no-break) space before the percent sign.
    EXPECT_EQ(NumberFormat::getPercentInstance(Locale("de", "DE"))->format(0.5),
            "50 %");
}

TEST_F(NUMBERFORMAT, percent_prefix_tr){
    // tr "%#,##0": the percent sign leads the digits.
    EXPECT_EQ(NumberFormat::getPercentInstance(Locale("tr", "TR"))->format(0.5), "%50");
}

TEST_F(NUMBERFORMAT, percent_parse_round_trip){
    auto nf = NumberFormat::getPercentInstance(Locale("en", "US"));
    const auto parsed = nf->parse("50%");
    EXPECT_DOUBLE_EQ(parsed.first, 0.5);   // parse divides by the multiplier
}

TEST_F(NUMBERFORMAT, number_instance_has_no_affixes){
    // Only the percent face carries literal affixes.
    EXPECT_EQ(NumberFormat::getNumberInstance(Locale("en", "US"))->format(0.5), "0.5");
}

// ---- DecimalFormat scientific subpatterns ("0.##E0") ----

TEST_F(NUMBERFORMAT, decimalformat_scientific_format){
    DecimalFormat two("0.##E0");
    EXPECT_EQ(two.format(12345.0), "1.23E4");
    EXPECT_EQ(two.format(0.000123), "1.23E-4");
    DecimalFormat three("0.###E0");
    EXPECT_EQ(three.format(12350.0), "1.235E4");
}

TEST_F(NUMBERFORMAT, decimalformat_scientific_parse){
    DecimalFormat fmt("0.##E0");
    const auto parsed = fmt.parse("1.23E4");
    EXPECT_DOUBLE_EQ(parsed.first, 12300.0);
    EXPECT_EQ(parsed.second, 6u);   // "1.23" digits + "E4"
}

// The old unconditional "/100" in DecimalFormat::formatNumber (nothing
// compensated it on the parse side) — plain patterns now format unscaled.
TEST_F(NUMBERFORMAT, decimalformat_plain_no_stray_scaling){
    DecimalFormat fmt("0.00");
    EXPECT_EQ(fmt.format(1.5), "1.50");
}

// ---- Currency instances (CLDR rows: symbol placement + fraction digits) ----

TEST_F(NUMBERFORMAT, currency_symbol_placement){
    EXPECT_EQ(NumberFormat::getCurrencyInstance(Locale("en", "US"))->format(1234.5), "$1,234.50");
    EXPECT_EQ(NumberFormat::getCurrencyInstance(Locale("zh", "CN"))->format(1234.5), "¥1,234.50");
    // de "#,##0.00 ¤": the Euro trails with a U+00A0 join.
    EXPECT_EQ(NumberFormat::getCurrencyInstance(Locale("de", "DE"))->format(1234.5),
            "1.234,50 €");
}

TEST_F(NUMBERFORMAT, currency_fraction_digits_from_pattern){
    // JPY "¤#,##0": no fraction digits in the CLDR pattern.
    auto jpy = NumberFormat::getCurrencyInstance(Locale("ja", "JP"));
    EXPECT_EQ(jpy->format(1234.5), "￥1,235");
}

TEST_F(NUMBERFORMAT, locale_data_currency_fields){
    const LocaleData& us = LocaleData::get(Locale("en", "US"));
    EXPECT_EQ(us.currencySymbol, "$");
    EXPECT_EQ(us.internationalCurrencySymbol, "USD");
}

// MeasureFormat WIDE duration words (the Chronometer content-description
// path); the pool covers the mined locale set. Units are SINGULAR — the
// engine pluralizes through the CLDR slots.
TEST_F(NUMBERFORMAT, measure_wide_words){
    const LocaleData& en = LocaleData::get(Locale("en", "US"));
    EXPECT_EQ(en.measureUnitWide(1, "hour"), "1 hour");
    EXPECT_EQ(en.measureUnitWide(2, "minute"), "2 minutes");
    const LocaleData& ru = LocaleData::get(Locale("ru", "RU"));
    EXPECT_EQ(ru.measureUnitWide(2, "hour"), "2 часа");
}
