// Port of AOSP CTS Intent_FilterComparisonTest
// (cts/tests/tests/content/src/android/content/cts/
// Intent_FilterComparisonTest.java, android-16.0.0_r4 tree at ~/Android/Cts).
//
// All four cases are framework-gap skips: Intent.FilterComparison —
// `public static final class FilterComparison` (android-36 Intent.java:11791)
// with `public FilterComparison(Intent intent)`, `public Intent getIntent()`,
// `public boolean equals(Object obj)` and `public int hashCode()` — exists in
// the CDROID port only as the commented-out verbatim Java block at
// src/gui/content/intent.h:435-459 / intent.cc:1692-1716. Reviving the suite
// needs that shell class plus the filter faces it delegates to; note two of
// those are themselves partial in the port and would redden the cases the
// moment the shell lands:
//  - filterHashCode (intent.cc:1735) drops the mData/mComponent/mCategories
//    contributions (commented out) — testHashCode's
//    `assertEquals(mIntent.filterHashCode(), mFilterComparison.hashCode())`
//    still passes (both sides use the same partial hash), but the hash is
//    not the AOSP one;
//  - filterEquals (intent.cc:1720) POINTER-compares mData (AOSP also
//    reference-compares) but SKIPS the component compare (commented at
//    intent.cc:1729) — testEquals' cross-intent legs hold under the shared
//    fixture Uri but the class is not AOSP-faithful yet.
// Nothing here edits src/gui (TEST-ONLY wave); no setUp state can be built
// without the class, so each case skips at the point of first use.
#include <gtest/gtest.h>

#include <content/intent.h>

using namespace cdroid;

namespace {

// Intent_FilterComparisonTest.java:27-35 setUp(): mFilterComparison = null;
// mIntent = new Intent(); — the fixture keeps the fresh Intent half.
class IntentFilterComparisonCts : public testing::Test {
protected:
    Intent mIntent;
};

// Intent_FilterComparisonTest.java:37 testConstructor
TEST_F(IntentFilterComparisonCts, testConstructor) {
    // Java: mFilterComparison = new Intent.FilterComparison(mIntent);
    // assertNotNull(mFilterComparison);
    GTEST_SKIP() << "not portable: Intent.FilterComparison (android-36"
                    " Intent.java:11791 `public static final class"
                    " FilterComparison`, ctor `public FilterComparison(Intent"
                    " intent)`) is commented out of the port (src/gui/core/"
                    "intent.h:435-459 / intent.cc:1692-1716)";
}

// Intent_FilterComparisonTest.java:45 testHashCode
TEST_F(IntentFilterComparisonCts, testHashCode) {
    // Java: mFilterComparison = new Intent.FilterComparison(mIntent);
    //       assertEquals(mIntent.filterHashCode(), mFilterComparison.hashCode());
    GTEST_SKIP() << "not portable: Intent.FilterComparison.hashCode()"
                    " (android-36 Intent.java:11791 class; the port keeps the"
                    " whole nested class commented at src/gui/content/intent.h:435)"
                    " is not ported — also note Intent::filterHashCode itself"
                    " is partial (intent.cc:1735: the data/component/categories"
                    " hash legs are commented out)";
}

// Intent_FilterComparisonTest.java:51 testEquals
TEST_F(IntentFilterComparisonCts, testEquals) {
    // Java: two FilterComparisons over equal Intents are equal; one built
    // from new Intent("test") is not.
    GTEST_SKIP() << "not portable: Intent.FilterComparison.equals(Object)"
                    " (android-36 Intent.java:11791 class; commented out of the"
                    " port at src/gui/core/intent.cc:1692-1716) — it delegates"
                    " to Intent.filterEquals, which the port carries but with"
                    " the component compare commented (intent.cc:1729)";
}

// Intent_FilterComparisonTest.java:61 testGetIntent
TEST_F(IntentFilterComparisonCts, testGetIntent) {
    // Java: assertTrue(mFilterComparison.getIntent().equals(mIntent));
    GTEST_SKIP() << "not portable: Intent.FilterComparison.getIntent()"
                    " (android-36 Intent.java:11791 class; commented out of the"
                    " port at src/gui/content/intent.h:435-459) — also needs"
                    " Intent.equals(Object) semantics, which the port does not"
                    " define (no operator== on Intent)";
}

} // namespace
