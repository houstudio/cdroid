// Port of AOSP CTS Intent_ShortcutIconResourceTest
// (cts/tests/tests/content/src/android/content/cts/
// Intent_ShortcutIconResourceTest.java, android-16.0.0_r4 tree at
// ~/Android/Cts).
//
// All four cases are framework-gap skips: Intent.ShortcutIconResource —
// `public static class ShortcutIconResource implements Parcelable`
// (android-36 Intent.java:931), with `public static ShortcutIconResource
// fromContext(Context context, int resourceId)` (Intent.java:951), the
// public packageName/resourceName fields, toString(), describeContents()
// and writeToParcel + CREATOR — is entirely absent from the CDROID port
// (no trace anywhere under src/gui; content/intent.h has no such nested
// class). The cases additionally ride the resource stack:
//   - testToString / testFromContext need
//     Context.getResources().getResourceName(R.string.notify)
//     (android-36 Resources.java:2350 `public String getResourceName(
//     @AnyRes int resid)`) — the CDROID counterpart is ported as
//     Context::getResourceName (src/gui/core/context.h:148, default returns
//     ""), but the CTS app's R.string.notify resource does not exist in the
//     gui_test tree (framework resources are never invented), so even that
//     face has nothing to resolve;
//   - testWriteToParcel is parcel-family on top of the missing class.
// Nothing here edits src/gui (TEST-ONLY wave); no setUp state can be built
// without the class, so each case skips at the point of first use.
#include <gtest/gtest.h>

#include <core/app.h>       // App::getInstance() — the Context stand-in
#include <core/context.h>
#include <content/intent.h>

using namespace cdroid;

namespace {

// Intent_ShortcutIconResourceTest.java:32-41 setUp():
// mShortcutIconResource = null; mContext = getContext();
class IntentShortcutIconResourceCts : public testing::Test {
protected:
    // The App singleton is the process-wide Context the gui_test harness
    // boots (Java: getContext()).
    Context* mContext = &App::getInstance();
};

// Intent_ShortcutIconResourceTest.java:43 testToString
TEST_F(IntentShortcutIconResourceCts, testToString) {
    // Java: resourceName = mContext.getResources().getResourceName(
    //             android.content.cts.R.string.notify);
    //       mShortcutIconResource = ShortcutIconResource.fromContext(
    //             mContext, resourceId);
    //       assertNotNull(mShortcutIconResource);
    //       assertNotNull(mShortcutIconResource.toString());
    GTEST_SKIP() << "not portable: Intent.ShortcutIconResource (android-36"
                    " Intent.java:931) and its static"
                    " fromContext(Context, int) (Intent.java:951) are not"
                    " ported; the case also needs the CTS app resource"
                    " R.string.notify resolvable through getResourceName"
                    " (the port's face is Context::getResourceName,"
                    " context.h:148)";
}

// Intent_ShortcutIconResourceTest.java:52 testFromContext
TEST_F(IntentShortcutIconResourceCts, testFromContext) {
    // Java: fromContext(mContext, R.string.notify); assertEquals(
    //       resourceName, mShortcutIconResource.resourceName);
    //       assertEquals(mContext.getPackageName(),
    //                     mShortcutIconResource.packageName);
    GTEST_SKIP() << "not portable: Intent.ShortcutIconResource.fromContext("
                    "Context, int) (android-36 Intent.java:951) and the"
                    " packageName/resourceName fields (Intent.java:931 class)"
                    " are not ported";
}

// Intent_ShortcutIconResourceTest.java:65 testWriteToParcel
TEST_F(IntentShortcutIconResourceCts, testWriteToParcel) {
    // Java: fromContext(...); writeToParcel(parce, 1);
    //       ShortcutIconResource.CREATOR.createFromParcel(parce) round-trip.
    GTEST_SKIP() << "parcel-family standard skip on a missing class:"
                    " Intent.ShortcutIconResource.writeToParcel/CREATOR"
                    " (android-36 Intent.java:931) are not ported and the"
                    " round-trip needs the Parcel machinery the CDROID stub"
                    " does not carry";
}

// Intent_ShortcutIconResourceTest.java:79 testDescribeContents
TEST_F(IntentShortcutIconResourceCts, testDescribeContents) {
    // Java: new Intent.ShortcutIconResource();
    //       assertEquals(0, mShortcutIconResource.describeContents());
    GTEST_SKIP() << "not portable: Intent.ShortcutIconResource and its"
                    " no-arg constructor / describeContents() (android-36"
                    " Intent.java:931) are not ported";
}

} // namespace
