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
