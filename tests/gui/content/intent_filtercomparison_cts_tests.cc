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

TEST_F(IntentFilterComparisonCts, testConstructor) {
    // Opened: FilterComparison translated (android-36 Intent.java:11791).
    Intent::FilterComparison comparison(&mIntent);
    EXPECT_EQ(&mIntent, comparison.getIntent());
}

TEST_F(IntentFilterComparisonCts, testHashCode) {
    Intent::FilterComparison comparison(&mIntent);
    EXPECT_EQ(mIntent.filterHashCode(), comparison.hashCode());
}

TEST_F(IntentFilterComparisonCts, testEquals) {
    Intent::FilterComparison comparison(&mIntent);
    Intent::FilterComparison target(&mIntent);
    EXPECT_TRUE(comparison == target);

    Intent other(std::string("test"));
    Intent::FilterComparison different(&other);
    EXPECT_FALSE(comparison == different);
}

TEST_F(IntentFilterComparisonCts, testGetIntent) {
    Intent::FilterComparison comparison(&mIntent);
    EXPECT_EQ(&mIntent, comparison.getIntent());
    EXPECT_TRUE(comparison.getIntent()->filterEquals(&mIntent));
}

} // namespace
