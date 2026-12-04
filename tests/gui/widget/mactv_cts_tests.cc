// AOSP CTS MultiAutoCompleteTextView_CommaTokenizerTest port (android-16).
// Source: cts/tests/tests/widget/src/android/widget/cts/
// MultiAutoCompleteTextView_CommaTokenizerTest.java (Apache 2.0)
//
// Full census vs AOSP MultiAutoCompleteTextView_CommaTokenizerTest.java
// (9 @Test): testConstructor / testFindTokenStart / testFindTokenStartInvalidCursor
// / testFindTokenEnd / testFindTokenEndInvalidCursor / testTerminateToken are
// executable below. The three null-text arms — testFindTokenStartNullText
// (:73), testFindTokenEndNullText (:99), testTerminateTokenNullText (:136) —
// stay ledgered (notes at each site): the Tokenizer face takes
// const std::string& (multiautocompletetextview.h:39-45), and a null
// reference cannot be formed in well-formed C++, so the AOSP NPE arms have
// no compilable body here (forming *(std::string*)nullptr is UB at the call
// site itself, before the framework is reached).
//
// CDROID mappings:
//   - the Tokenizer interface speaks std::string (UTF-8) — the CharSequence
//     arms map directly.
//   - IndexOutOfBoundsException arms throw std::out_of_range.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <widget/multiautocompletetextview.h>
#include <guienvironment.h>
#include <memory>
#include <string>

using namespace cdroid;

namespace {
const std::string TEST_TEXT = "first token, second token";
}  // namespace

TEST(MactvCommaTokenizerCts, Constructor) {
    MultiAutoCompleteTextView::CommaTokenizer t;
    (void)t;
}

TEST(MactvCommaTokenizerCts, FindTokenStart) {
    MultiAutoCompleteTextView::CommaTokenizer t;
    const size_t second = TEST_TEXT.find("second");
    EXPECT_EQ((int)second, t.findTokenStart(TEST_TEXT, second));
    // cursor points to the space before "second".
    EXPECT_EQ((int)second - 1, t.findTokenStart(TEST_TEXT, second - 1));
    EXPECT_EQ((int)second, t.findTokenStart(TEST_TEXT, TEST_TEXT.length()));

    // cursor points to the comma before "second".
    EXPECT_EQ(0, t.findTokenStart(TEST_TEXT, second - 2));
    EXPECT_EQ(0, t.findTokenStart(TEST_TEXT, 1));

    EXPECT_EQ(-1, t.findTokenStart(TEST_TEXT, -1));
    EXPECT_EQ(-2, t.findTokenStart(TEST_TEXT, -2));
}

TEST(MactvCommaTokenizerCts, FindTokenStartInvalidCursor) {
    MultiAutoCompleteTextView::CommaTokenizer t;
    // AOSP IndexOutOfBoundsException.
    EXPECT_ANY_THROW(t.findTokenStart(TEST_TEXT, TEST_TEXT.length() + 1));
}

// testFindTokenStartNullText (CommaTokenizerTest.java:73-76): AOSP NPEs on a
// null CharSequence; the port's const std::string& face cannot express null —
// not portable (see header census).

TEST(MactvCommaTokenizerCts, FindTokenEnd) {
    MultiAutoCompleteTextView::CommaTokenizer t;
    const size_t comma = TEST_TEXT.find(",");

    EXPECT_EQ((int)comma, t.findTokenEnd(TEST_TEXT, 0));
    EXPECT_EQ((int)comma, t.findTokenEnd(TEST_TEXT, comma - 1));
    EXPECT_EQ((int)comma, t.findTokenEnd(TEST_TEXT, comma));

    EXPECT_EQ((int)TEST_TEXT.length(), t.findTokenEnd(TEST_TEXT, comma + 1));
    EXPECT_EQ((int)TEST_TEXT.length(), t.findTokenEnd(TEST_TEXT, TEST_TEXT.length()));
    EXPECT_EQ((int)TEST_TEXT.length(), t.findTokenEnd(TEST_TEXT, TEST_TEXT.length() + 1));
}

TEST(MactvCommaTokenizerCts, FindTokenEndInvalidCursor) {
    MultiAutoCompleteTextView::CommaTokenizer t;
    EXPECT_ANY_THROW(t.findTokenEnd(TEST_TEXT, -1));
}

// testFindTokenEndNullText (CommaTokenizerTest.java:99-102): same
// not-portable note as FindTokenStartNullText.

TEST(MactvCommaTokenizerCts, TerminateToken) {
    MultiAutoCompleteTextView::CommaTokenizer t;

    std::string text = "end with comma,";
    EXPECT_EQ(text, t.terminateToken(text));

    text = "end without comma";
    EXPECT_EQ(text + ", ", t.terminateToken(text));   // comma + space appended

    text = "end without comma!";
    EXPECT_EQ(text + ", ", t.terminateToken(text));

    text = "has ending spaces   ";
    EXPECT_EQ(text + ", ", t.terminateToken(text));

    text = "has ending spaces ,   ";
    EXPECT_EQ(text, t.terminateToken(text));

    // The SpannableString arm (span bounds stretched through the append) is
    // not portable: the port's Tokenizer speaks std::string only — the AOSP
    // CharSequence overload has no face here (noted).
}

// testTerminateTokenNullText (CommaTokenizerTest.java:136-139): same
// not-portable note.
