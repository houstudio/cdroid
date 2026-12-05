// Port of AOSP CTS IntFlagMappingTest
// (cts/tests/tests/view/src/android/view/inspector/cts/IntFlagMappingTest.java).
//
// Framework gap (re-checked 2026-10-15): the class
// android.view.inspector.IntFlagMapping does not exist anywhere under src/gui
// (grep for "inspector"/"IntFlagMapping" over src/gui returns nothing - there
// is no android.view.inspector surface at all in the port).
//
// Missing surface, android-36 signatures
// (~/Android/Sdk/sources/android-36/android/view/inspector/IntFlagMapping.java):
//   :41  public final class IntFlagMapping
//   :51  public Set<String> get(int value)
//   :70  public void add(int mask, int target, @NonNull String name)
#include <gtest/gtest.h>

namespace {

class IntFlagMappingCts : public testing::Test {};

TEST_F(IntFlagMappingCts, testNonExclusiveFlags) {
    GTEST_SKIP() << "android.view.inspector.IntFlagMapping is not ported: the "
                    "class does not exist under src/gui (no "
                    "android.view.inspector surface at all) - needed "
                    "IntFlagMapping.java:41 class, :51 Set<String> get(int), "
                    ":70 add(int mask, int target, String name) "
                    "(AOSP body: add(1,1,ONE)/add(2,2,TWO), get() unions "
                    "matched flags)";
}

TEST_F(IntFlagMappingCts, testMutuallyExclusiveFlags) {
    GTEST_SKIP() << "android.view.inspector.IntFlagMapping is not ported: the "
                    "class does not exist under src/gui (no "
                    "android.view.inspector surface at all) - needed "
                    "IntFlagMapping.java:41 class, :51 Set<String> get(int), "
                    ":70 add(int mask, int target, String name) "
                    "(AOSP body: same mask, different targets never match "
                    "together)";
}

TEST_F(IntFlagMappingCts, testMixedFlags) {
    GTEST_SKIP() << "android.view.inspector.IntFlagMapping is not ported: the "
                    "class does not exist under src/gui (no "
                    "android.view.inspector surface at all) - needed "
                    "IntFlagMapping.java:41 class, :51 Set<String> get(int), "
                    ":70 add(int mask, int target, String name)";
}

TEST_F(IntFlagMappingCts, testNullName) {
    GTEST_SKIP() << "android.view.inspector.IntFlagMapping is not ported: the "
                    "class does not exist under src/gui (no "
                    "android.view.inspector surface at all) - needed "
                    "IntFlagMapping.java:41 class, :51 Set<String> get(int), "
                    ":70 add(int mask, int target, String name) "
                    "(AOSP body: add(0, 0, null) throws NullPointerException "
                    "from the @NonNull name check)";
}

}  // namespace
