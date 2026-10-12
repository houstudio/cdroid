#include <gtest/gtest.h>
#include <cdroid.h>
#include <content/Locale.h>
#include <content/numberformat.h>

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
