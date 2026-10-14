// Port of AOSP CTS LoginFilterTest, LoginFilter_UsernameFilterGenericTest,
// LoginFilter_UsernameFilterGMailTest and LoginFilter_PasswordFilterGMailTest
// (android-12) — the login InputFilter family: the three-scan filter() pass
// (dest prefix / replacement / dest suffix) with its onStart/onStop/
// onInvalidCharacter callbacks, plus each subclass's accepted charset.
//
// Adaptations:
//  - Mockito's spy() is replaced by SpyUsernameFilter, a counting subclass
//    that records onStart/onStop/onInvalidCharacter invocations (the AOSP
//    verify(...) counts map to member counters).
//  - AOSP's `assertFalse(result instanceof SpannableString)`: in Java SSB and
//    SpannableString are siblings, in CDROID SpannableStringBuilder derives
//    from SpannableString (implementation convenience), so the test pins the
//    concrete mutable type (SpannableStringBuilder*) instead.
//  - NullPointerException expectations (null source / null dest) are SKIPPED:
//    C++ takes pointers and a null dereference is UB, not a catchable
//    exception (language boundary, same stance as the KeyListener suites).
//  - StringIndexOutOfBoundsException from filter(source, -1, len+1, ...):
//    the port's String::charAt is relaxed (returns 0 out of bounds instead
//    of throwing), so a String source raises nothing (recorded as a no-throw
//    observation); through a Spanned source the same bounds violation throws
//    std::out_of_range, which is pinned here.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <guienvironment.h>
#include <text/String.h>
#include <text/method/loginfilter.h>
#include <text/spannablestring.h>
#include <text/spannablestringbuilder.h>

using namespace cdroid;

namespace {

// AOSP Mockito spy stand-in: counts the LoginFilter hook invocations while
// delegating filter()/isAllowed() to the real UsernameFilterGeneric.
class SpyUsernameFilter : public LoginFilter::UsernameFilterGeneric {
public:
    using UsernameFilterGeneric::UsernameFilterGeneric;

    int mOnStart = 0;
    int mOnStop = 0;
    std::vector<char16_t> mInvalidChars;

    void onStart() override { mOnStart++; }
    void onStop() override { mOnStop++; }
    void onInvalidCharacter(char16_t c) override { mInvalidChars.push_back(c); }

    // Mockito reset(): zero the recorded invocations.
    void reset() {
        mOnStart = 0;
        mOnStop = 0;
        mInvalidChars.clear();
    }
};

class LoginFilterCts : public testing::Test {
protected:
    void TearDown() override { pumpFor(50); }
};

class UsernameFilterGenericCts : public testing::Test {
protected:
    void TearDown() override { pumpFor(50); }
};

class UsernameFilterGMailCts : public testing::Test {
protected:
    void TearDown() override { pumpFor(50); }
};

class PasswordFilterGMailCts : public testing::Test {
protected:
    void TearDown() override { pumpFor(50); }
};

} // namespace

// ---- LoginFilterTest ----

// LoginFilterTest.testFilter
TEST_F(LoginFilterCts, Filter) {
    CharSequence* result;
    SpyUsernameFilter loginFilter(false);
    SpannedString dest1(u"dest_without_invalid_char");
    SpannedString dest2(u"&*dest_with_invalid_char#$");
    String source1(u"source_without_invalid_char");
    String source2(u"+=source_with_invalid_char%!");
    SpannedString spannedSource(u"&*spanned_source_with_invalid_char#$");

    // verify(never()) before the first filter() pass.
    EXPECT_EQ(0, loginFilter.mOnStart);
    EXPECT_EQ(0, loginFilter.mOnStop);
    EXPECT_TRUE(loginFilter.mInvalidChars.empty());

    // Clean source into the whole of a clean dest: accepted as-is (null).
    EXPECT_EQ(nullptr, loginFilter.filter(&source1, 0, (int)source1.length(),
            &dest1, 0, (int)dest1.length()));
    EXPECT_EQ(1, loginFilter.mOnStart);
    EXPECT_EQ(1, loginFilter.mOnStop);
    EXPECT_TRUE(loginFilter.mInvalidChars.empty());

    // Replacing [5,6) of dest2: the '&','*' prefix and '#','$' suffix of dest
    // are scanned too, so onInvalidCharacter fires 4 times; source is clean.
    loginFilter.reset();
    EXPECT_EQ(nullptr, loginFilter.filter(&source1, 0, (int)source1.length(),
            &dest2, 5, 6));
    EXPECT_EQ(1, loginFilter.mOnStart);
    EXPECT_EQ(1, loginFilter.mOnStop);
    EXPECT_EQ(4u, loginFilter.mInvalidChars.size());

    // appendInvalid=true: invalid characters are reported but kept, so the
    // replacement is unchanged (null) — 3 invalid in source2 ('=','%','!').
    SpyUsernameFilter appendFilter(true);
    EXPECT_EQ(nullptr, appendFilter.filter(&source2, 0, (int)source2.length(),
            &dest1, 0, (int)dest1.length()));
    EXPECT_EQ(1, appendFilter.mOnStart);
    EXPECT_EQ(1, appendFilter.mOnStop);
    EXPECT_EQ(3u, appendFilter.mInvalidChars.size());

    appendFilter.reset();
    EXPECT_EQ(nullptr, appendFilter.filter(&spannedSource, 0, (int)spannedSource.length(),
            &dest1, 0, (int)dest1.length()));
    EXPECT_EQ(1, appendFilter.mOnStart);
    EXPECT_EQ(1, appendFilter.mOnStop);
    EXPECT_EQ(4u, appendFilter.mInvalidChars.size());

    // appendInvalid=false: the invalid characters are stripped from a copy of
    // the replacement, which is returned (owned by the caller).
    SpyUsernameFilter stripFilter(false);
    result = stripFilter.filter(&source2, 0, (int)source2.length(),
            &dest1, 0, (int)dest1.length());
    // AOSP: assertFalse(result instanceof SpannableString) — see header note.
    EXPECT_NE(nullptr, dynamic_cast<SpannableStringBuilder*>(result));
    EXPECT_EQ(u"+source_with_invalid_char", result->toUTF16());
    delete result;
    EXPECT_EQ(1, stripFilter.mOnStart);
    EXPECT_EQ(1, stripFilter.mOnStop);
    EXPECT_EQ(3u, stripFilter.mInvalidChars.size());

    // Same through a Spanned source: the pruned copy drops '&','*','#','$'.
    stripFilter.reset();
    result = stripFilter.filter(&spannedSource, 0, (int)spannedSource.length(),
            &dest1, 0, (int)dest1.length());
    EXPECT_EQ(u"spanned_source_with_invalid_char", result->toUTF16());
    delete result;
    EXPECT_EQ(1, stripFilter.mOnStart);
    EXPECT_EQ(1, stripFilter.mOnStop);
    EXPECT_EQ(4u, stripFilter.mInvalidChars.size());

    // filter(null, ...): AOSP expects NullPointerException — SKIPPED (a null
    // CharSequence* dereference is UB in C++, not a catchable exception).

    // filter(source1, -1, len+1, ...): AOSP expects
    // StringIndexOutOfBoundsException from String.charAt(-1). The port's
    // String::charAt is relaxed (returns 0 out of bounds), so the String
    // source completes without throwing; the equivalent violation through a
    // Spanned source throws std::out_of_range, pinned below.
    EXPECT_NO_THROW({
        result = stripFilter.filter(&source1, -1, (int)source1.length() + 1,
                &dest1, 0, (int)dest1.length());
    });
    delete result;
    EXPECT_THROW(stripFilter.filter(&spannedSource, -1, (int)spannedSource.length() + 1,
            &dest1, 0, (int)dest1.length()), std::out_of_range);

    // start larger than end: nothing is scanned, null result.
    EXPECT_EQ(nullptr, stripFilter.filter(&source1, (int)source1.length(), 0,
            &dest1, 0, (int)dest1.length()));

    // filter(source1, ..., null, 2, len): AOSP expects NullPointerException
    // for the null dest — SKIPPED (null Spanned* dereference is UB).

    // dstart/dend out of bound: both dest scans clamp away, null result.
    EXPECT_EQ(nullptr, stripFilter.filter(&source1, 0, (int)source1.length(),
            &dest1, -1, (int)dest1.length() + 1));

    // dstart larger than dend: prefix and suffix scans overlap, but dest1 is
    // all-valid, null result.
    EXPECT_EQ(nullptr, stripFilter.filter(&source1, 0, (int)source1.length(),
            &dest1, (int)dest1.length(), 0));
}

// LoginFilterTest.testOnInvalidCharacter — the base hook is a no-op; the
// callback counts are covered by Filter above.
TEST_F(LoginFilterCts, OnInvalidCharacter) {
    LoginFilter::UsernameFilterGeneric loginFilter;
    loginFilter.onInvalidCharacter(u'a');
}

// LoginFilterTest.testOnStop
TEST_F(LoginFilterCts, OnStop) {
    LoginFilter::UsernameFilterGeneric loginFilter;
    loginFilter.onStop();
}

// LoginFilterTest.testOnStart
TEST_F(LoginFilterCts, OnStart) {
    LoginFilter::UsernameFilterGeneric loginFilter;
    loginFilter.onStart();
}

// ---- LoginFilter_UsernameFilterGenericTest ----

// LoginFilter_UsernameFilterGenericTest.testConstructor
TEST_F(UsernameFilterGenericCts, Constructor) {
    LoginFilter::UsernameFilterGeneric genericDefault;
    LoginFilter::UsernameFilterGeneric genericTrue(true);
    LoginFilter::UsernameFilterGeneric genericFalse(false);
    (void)genericDefault;
    (void)genericTrue;
    (void)genericFalse;
}

// LoginFilter_UsernameFilterGenericTest.testIsAllowed
TEST_F(UsernameFilterGenericCts, IsAllowed) {
    LoginFilter::UsernameFilterGeneric usernameFilterGeneric;

    EXPECT_TRUE(usernameFilterGeneric.isAllowed(u'b'));
    EXPECT_TRUE(usernameFilterGeneric.isAllowed(u'B'));
    EXPECT_TRUE(usernameFilterGeneric.isAllowed(u'2'));
    EXPECT_FALSE(usernameFilterGeneric.isAllowed(u'*'));
    EXPECT_FALSE(usernameFilterGeneric.isAllowed(u'!'));

    // boundary test
    EXPECT_TRUE(usernameFilterGeneric.isAllowed(u'0'));
    EXPECT_TRUE(usernameFilterGeneric.isAllowed(u'9'));

    EXPECT_TRUE(usernameFilterGeneric.isAllowed(u'a'));
    EXPECT_TRUE(usernameFilterGeneric.isAllowed(u'z'));

    EXPECT_TRUE(usernameFilterGeneric.isAllowed(u'A'));
    EXPECT_TRUE(usernameFilterGeneric.isAllowed(u'Z'));

    // test additional characters
    EXPECT_TRUE(usernameFilterGeneric.isAllowed(u'@'));
    EXPECT_TRUE(usernameFilterGeneric.isAllowed(u'_'));
    EXPECT_TRUE(usernameFilterGeneric.isAllowed(u'-'));
    EXPECT_TRUE(usernameFilterGeneric.isAllowed(u'.'));

    EXPECT_FALSE(usernameFilterGeneric.isAllowed(u'/'));
    EXPECT_FALSE(usernameFilterGeneric.isAllowed(u':'));
    EXPECT_FALSE(usernameFilterGeneric.isAllowed(u'`'));
    EXPECT_FALSE(usernameFilterGeneric.isAllowed(u'{'));
    EXPECT_FALSE(usernameFilterGeneric.isAllowed(u'?'));
    EXPECT_FALSE(usernameFilterGeneric.isAllowed(u'['));
}

// ---- LoginFilter_UsernameFilterGMailTest ----

// LoginFilter_UsernameFilterGMailTest.testConstructor
TEST_F(UsernameFilterGMailCts, Constructor) {
    LoginFilter::UsernameFilterGMail gmailDefault;
    LoginFilter::UsernameFilterGMail gmailTrue(true);
    LoginFilter::UsernameFilterGMail gmailFalse(false);
    (void)gmailDefault;
    (void)gmailTrue;
    (void)gmailFalse;
}

// LoginFilter_UsernameFilterGMailTest.testIsAllowed
TEST_F(UsernameFilterGMailCts, IsAllowed) {
    LoginFilter::UsernameFilterGMail usernameFilterGMail;

    EXPECT_TRUE(usernameFilterGMail.isAllowed(u'c'));
    EXPECT_TRUE(usernameFilterGMail.isAllowed(u'C'));
    EXPECT_TRUE(usernameFilterGMail.isAllowed(u'3'));
    EXPECT_FALSE(usernameFilterGMail.isAllowed(u'#'));
    EXPECT_FALSE(usernameFilterGMail.isAllowed(u'%'));

    // boundary test
    EXPECT_TRUE(usernameFilterGMail.isAllowed(u'0'));
    EXPECT_TRUE(usernameFilterGMail.isAllowed(u'9'));

    EXPECT_TRUE(usernameFilterGMail.isAllowed(u'a'));
    EXPECT_TRUE(usernameFilterGMail.isAllowed(u'z'));

    EXPECT_TRUE(usernameFilterGMail.isAllowed(u'A'));
    EXPECT_TRUE(usernameFilterGMail.isAllowed(u'Z'));

    EXPECT_TRUE(usernameFilterGMail.isAllowed(u'.'));

    EXPECT_FALSE(usernameFilterGMail.isAllowed(u'/'));
    EXPECT_FALSE(usernameFilterGMail.isAllowed(u':'));
    EXPECT_FALSE(usernameFilterGMail.isAllowed(u'`'));
    EXPECT_FALSE(usernameFilterGMail.isAllowed(u'{'));
    // GMail variant rejects the extra generic characters ('@' etc.).
    EXPECT_FALSE(usernameFilterGMail.isAllowed(u'@'));
    EXPECT_FALSE(usernameFilterGMail.isAllowed(u'['));
}

// ---- LoginFilter_PasswordFilterGMailTest ----

// LoginFilter_PasswordFilterGMailTest.testConstructor
TEST_F(PasswordFilterGMailCts, Constructor) {
    LoginFilter::PasswordFilterGMail passwordDefault;
    LoginFilter::PasswordFilterGMail passwordTrue(true);
    LoginFilter::PasswordFilterGMail passwordFalse(false);
    (void)passwordDefault;
    (void)passwordTrue;
    (void)passwordFalse;
}

// LoginFilter_PasswordFilterGMailTest.testIsAllowed
TEST_F(PasswordFilterGMailCts, IsAllowed) {
    LoginFilter::PasswordFilterGMail passwordFilterGMail;

    EXPECT_TRUE(passwordFilterGMail.isAllowed(u'a'));
    EXPECT_TRUE(passwordFilterGMail.isAllowed((char16_t)200));
    EXPECT_FALSE(passwordFilterGMail.isAllowed(u'\n'));
    EXPECT_FALSE(passwordFilterGMail.isAllowed((char16_t)150));

    // boundary test
    EXPECT_FALSE(passwordFilterGMail.isAllowed((char16_t)0));

    EXPECT_FALSE(passwordFilterGMail.isAllowed((char16_t)31));
    EXPECT_TRUE(passwordFilterGMail.isAllowed((char16_t)32));

    EXPECT_TRUE(passwordFilterGMail.isAllowed((char16_t)127));
    EXPECT_FALSE(passwordFilterGMail.isAllowed((char16_t)128));

    EXPECT_FALSE(passwordFilterGMail.isAllowed((char16_t)159));
    EXPECT_TRUE(passwordFilterGMail.isAllowed((char16_t)160));

    EXPECT_TRUE(passwordFilterGMail.isAllowed((char16_t)255));
}
