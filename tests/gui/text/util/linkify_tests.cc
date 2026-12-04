/*********************************************************************************
 * Ported from AOSP coretests android.text.util.LinkifyTest (Apache 2.0).
 *
 * CDROID adaptation notes:
 *  - AOSP forces an en-US context via createConfigurationContext; CDROID has
 *    no configuration contexts, so the TextView cases run on the harness' App
 *    context and default locale (en in the test environment).
 *  - TextView.getUrls() is not ported; its AOSP body is exactly
 *    mText.getSpans(0, length, URLSpan), which is what the helper below does.
 *  - The four addLinks-withTextView pattern cases were skips until the
 *    android-36 pattern overloads landed; names realigned to the latest CTS.
 *********************************************************************************/
#include <text/linkify.h>
#include <text/spannablestring.h>
#include <text/spannablestringbuilder.h>
#include <text/style/clickablespan.h>
#include <text/method/linkmovementmethod.h>
#include <widget/textview.h>
#include <cdroid.h>
#include <regex>
#include <gtest/gtest.h>

using namespace cdroid;

namespace {

// AOSP TextView.getUrls(): all URLSpans over the text.
static std::vector<const URLSpan*> getUrls(TextView& tv) {
    std::vector<const URLSpan*> urls;
    CharSequence& text = tv.getText();
    Spanned* spanned = dynamic_cast<Spanned*>(&text);
    if (spanned == nullptr) return urls;   // plain (non-spanned) buffer: no urls
    for (const ParcelableSpan* s : spanned->getSpans(0, (int) text.length(),
            make_span_filter<URLSpan>())) {
        // dynamic_cast is required: ParcelableSpan is a virtual base.
        urls.push_back(dynamic_cast<const URLSpan*>(s));
    }
    return urls;
}

TEST(CoreLinkifyTest, testNothing) {
    TextView tv(&App::getInstance());
    tv.setText("Hey, foo@google.com, call 415-555-1212.");

    EXPECT_FALSE(dynamic_cast<LinkMovementMethod*>(tv.getMovementMethod()) != nullptr);
    EXPECT_TRUE(getUrls(tv).empty());
}

TEST(CoreLinkifyTest, testNormal) {
    TextView tv(&App::getInstance());
    tv.setAutoLinkMask(Linkify::ALL);
    tv.setText("Hey, foo@google.com, call +1-415-555-1212.");

    EXPECT_TRUE(dynamic_cast<LinkMovementMethod*>(tv.getMovementMethod()) != nullptr);
    EXPECT_EQ(2u, getUrls(tv).size());
}

// Regression: the regex pass runs on the UTF-8 byte domain, but span offsets
// are UTF-16 code-unit indices. The old code stored byte offsets verbatim, so
// a 2-char CJK prefix (6 bytes / 2 code units + space) shifted every link by
// 5 units onto the wrong characters.
TEST(CoreLinkifyTest, testAddLinks_spanOffsetsAreUtf16WithNonAsciiPrefix) {
    const std::u16string prefix = u"中文 ";
    const std::u16string url = u"http://example.com/page";
    SpannableString text(prefix + url + u" end");
    ASSERT_TRUE(Linkify::addLinks(&text, Linkify::WEB_URLS));
    auto spans = text.getSpans(0, (int) text.length(), make_span_filter<URLSpan>());
    ASSERT_EQ(1u, spans.size());
    EXPECT_EQ((int) prefix.size(), text.getSpanStart(spans[0]));
    EXPECT_EQ((int) (prefix.size() + url.size()), text.getSpanEnd(spans[0]));
}

TEST(CoreLinkifyTest, testUnclickable) {
    TextView tv(&App::getInstance());
    tv.setAutoLinkMask(Linkify::ALL);
    tv.setLinksClickable(false);
    tv.setText("Hey, foo@google.com, call +1-415-555-1212.");

    EXPECT_FALSE(dynamic_cast<LinkMovementMethod*>(tv.getMovementMethod()) != nullptr);
    EXPECT_EQ(2u, getUrls(tv).size());
}

// CTS LinkifyTest.testAddLinks_withTextView_* (names realigned to the latest
// CTS — the old coretests spellings had no withTextView segment). The four
// cases were skips until the android-36 pattern overloads landed in Linkify.

TEST(CoreLinkifyTest, testAddLinks_withTextView_addsLinksWhenDefaultSchemeIsNull) {
    std::regex pattern(R"(\b((http|https)://)?android\.com+\b)");
    TextView tv(&App::getInstance());
    tv.setText("any https://android.com any android.com any");

    Linkify::addLinks(&tv, pattern, "", nullptr, nullptr);

    auto spans = getUrls(tv);
    ASSERT_EQ(2u, spans.size());
    EXPECT_EQ("https://android.com", spans[0]->getURL());
    EXPECT_EQ("android.com", spans[1]->getURL());
}

TEST(CoreLinkifyTest, testAddLinks_withTextView_addsLinksWhenSchemesArrayIsNull) {
    std::regex pattern(R"(\b((http|https)://)?android\.com+\b)");
    TextView tv(&App::getInstance());
    tv.setText("any https://android.com any android.com any");

    Linkify::addLinks(&tv, pattern, "http://", nullptr, nullptr);

    auto spans = getUrls(tv);
    ASSERT_EQ(2u, spans.size());
    // expected behavior, passing null schemes array means: prepend
    // defaultScheme to all links.
    EXPECT_EQ("http://https://android.com", spans[0]->getURL());
    EXPECT_EQ("http://android.com", spans[1]->getURL());
}

TEST(CoreLinkifyTest, testAddLinks_withTextView_prependsDefaultSchemeToBeginingOfLink) {
    std::regex pattern(R"(\b((http|https)://)?android\.com+\b)");
    TextView tv(&App::getInstance());
    tv.setText("any android.com any");

    Linkify::addLinks(&tv, pattern, "http://", {"http://", "https://"}, nullptr, nullptr);

    auto spans = getUrls(tv);
    ASSERT_EQ(1u, spans.size());
    EXPECT_EQ("http://android.com", spans[0]->getURL());
}

TEST(CoreLinkifyTest, testAddLinks_withTextView_doesNotPrependSchemeIfSchemeExists) {
    std::regex pattern(R"(\b((http|https)://)?android\.com+\b)");
    TextView tv(&App::getInstance());
    tv.setText("any https://android.com any");

    Linkify::addLinks(&tv, pattern, "http://", {"http://", "https://"}, nullptr, nullptr);

    auto spans = getUrls(tv);
    ASSERT_EQ(1u, spans.size());
    EXPECT_EQ("https://android.com", spans[0]->getURL());
}

} // namespace
