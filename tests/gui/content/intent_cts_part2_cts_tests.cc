// Port of AOSP CTS IntentTest — PART 2 of 2 (alphabetical by CTS method
// name; boundary: everything sorting at/after the coordinator's "testEquals"
// marker, i.e. from testFillIn_action through the file end — there is no
// literal testEquals in the CTS source; the sibling part-1 file
// (intent_cts_tests.cc, suite IntentCts) carries the testA*..testE* slice
// through testEncoding). 131 of the 145 cases live here.
// Source: tests/tests/content/src/android/content/cts/IntentTest.java
// (android-16.0.0_r4 tree at ~/Android/Cts).
//
// IntentTest is a POJO suite — no Activity instrumentation. Cases are kept
// in CTS file order so related waves (testPutExtra1..24, testFillIn_*)
// stay adjacent.
//
// Adaptations (Java -> CDROID), matching the part-1 file:
//  - Uri::parse returns a caller-owned heap Uri and Intent TAKES OWNERSHIP
//    of every Uri it is handed (setData/ctor store the pointer, ~Intent
//    deletes it). The Java statics TEST_URI / ANOTHER_TEST_URI become
//    functions minting a fresh parse per use; where two intents must hold
//    the SAME Uri (the AOSP reference-equality legs of filterEquals), the
//    pointer is shared deliberately and the alias broken before teardown.
//    setData(null)/setType(null) drop the old pointer WITHOUT freeing (the
//    port has no GC); where Java relied on GC this port deletes explicitly.
//  - getExtras() returns a fresh CLONE on every call (intent.cc:1123) —
//    read it through a scoped pointer and delete; nullptr == Java null.
//  - AOSP null faces map to the port's empty values and are asserted as
//    such: getStringExtra "" (intent.cc:1039), getDataString "" (:918),
//    getType "" (:926), getScheme "" (:922), absent array extras as empty
//    vectors, getCategories() as an empty set (never null, :957), unset
//    ComponentName as the default-constructed ComponentName.
//  - assertEquals(Uri, getData()) goes through Uri::equals (encoded-string
//    value equality — the exact Java Uri.equals port), via expectUriEquals.
//  - The CTS stores Intents as Parcelable extras; the port's Intent does
//    NOT implement Parcelable (android-36 Intent.java: "public class Intent
//    implements Parcelable, Cloneable"; src/gui/core/intent.h has no base).
//    Those cases store the suite's own TestParcelable (IntentTest.java:2306)
//    instead — ported below as a local class.
//  - MockActivity.class.getName() is spelled TEST_ACTIVITY; the Context for
//    setClassName(Context, String) is the App singleton (the process-wide
//    Context the gui_test harness boots).
//  - Missing surface -> GTEST_SKIP() at the point of first use, naming the
//    android-36 signature (~/Android/Sdk/sources/android-36/android/content/
//    Intent.java). Never pre-disabled; nothing here edits src/gui.
//
// Live expected reds (framework gaps carried by ported cases; NOT
// pre-disabled):
//  - testGetIntegerArrayListExtra / testPutIntegerArrayListExtra /
//    testGetStringArrayListExtra / testPutStringArrayListExtra:
//    getIntegerArrayListExtra/getStringArrayListExtra are stubbed to return
//    an empty list (intent.cc:1080/1089 — the mExtras->get*ArrayList calls
//    are commented out) while the put side stores.
//  - testGetBundleExtra / testPutExtra23 / testPutExtras2: putExtra(String,
//    Bundle) stores nothing (putBundle commented, intent.cc:1516) and
//    getBundleExtra is stubbed to nullptr (intent.cc:1119).
//  - testPutExtra11/12, testGetParcelableExtra, testGetParcelableArrayExtra:
//    putExtra(String, Parcelable/Parcelable[]) store nothing (putParcelable
//    commented, intent.cc:1387/1395) and both getters are stubbed
//    (intent.cc:1048/1052).
//  - testFillIn_componentOverride: fillIn's component leg sits inside #if 0
//    (intent.cc:1645-1648) — FILL_IN_COMPONENT is never returned/copied.
//  - testFillIn_extras: fillIn's extras copy also sits inside the #if 0
//    block (intent.cc:1648-1684) — guarded with ASSERT_NE so the case goes
//    red instead of dereferencing null.
//  - testFilterEquals: the port's filterEquals POINTER-compares mData
//    (AOSP reference-compares too — handled by sharing one Uri) but SKIPS
//    the component compare (commented at intent.cc:1729) — the three
//    component assertFalse legs go red.
//  - testGetIntentOld: the component(pkg!cls) unflatten leg is commented
//    (intent.cc:352-357) and the 'c' (char) extra leg too (:419).
//  - testToURI / testUris: toUriInner writes "action=;" / "type=;" without
//    values (the Uri::encode calls are commented, intent.cc:2074/2083), the
//    category loop body is commented (:2077-2080), and the component +
//    extras blocks are inside #if 0 (:2096-2134) — the encoding/decoding
//    round-trip legs are red while the data/scheme legs stay live.
//  - testNormalizeMimeType: the port only strips at ';' (intent.cc:2323) —
//    no trim() and no toLowerCase(), so the vCard and whitespace legs are
//    red.
//  - testMalformedUris is expected GREEN: the port's parseUri throws
//    std::logic_error/std::invalid_argument from the unterminated
//    "#Intent;" fragment (intent.cc:196/236), matching the Java
//    URISyntaxException expectation.
#include <gtest/gtest.h>

#include <cstdint>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include <core/app.h>           // App::getInstance() — the concrete Context
#include <core/bundle.h>
#include <core/componentname.h>
#include <core/context.h>
#include <core/intent.h>
#include <core/parcel.h>        // TestParcelable::writeToParcel
#include <core/parcelable.h>
#include <core/uri.h>

using namespace cdroid;

namespace {

// IntentTest.java:91-108 constants.
const std::string TEST_ACTION = "android.content.IntentTest_test";
const std::string TEST_URI_STRING = "content://com.example/people";
const std::string ANOTHER_TEST_URI_STRING = "content://com.example/places";
const std::string TEST_EXTRA_NAME = "testExtraName";
const std::string TEST_TYPE = "testType";
const std::string ANOTHER_TEST_TYPE = "anotherTestType";
const std::string TEST_IDENTIFIER = "testIdentifier";
const std::string ANOTHER_TEST_IDENTIFIER = "anotherTestIdentifier";
const std::string TEST_CATEGORY = "testCategory";
const std::string ANOTHER_TEST_CATEGORY = "testAnotherCategory";
const std::string TEST_PACKAGE = "android.content.cts";
const std::string TEST_ACTIVITY = TEST_PACKAGE + ".MockActivity";
const std::string ANOTHER_TEST_PACKAGE = "android.database.cts";
constexpr double DELTA_FLOAT = 0.0;
constexpr double DELTA_DOUBLE = 0.0;

// Java: private static final Uri TEST_URI = Uri.parse("content://com.example/people");
// CDROID Uri::parse returns a caller-owned Uri; each call mints a fresh
// instance because Intent deletes whatever Uri it is handed.
Uri* TEST_URI() { return Uri::parse(TEST_URI_STRING); }
Uri* ANOTHER_TEST_URI() { return Uri::parse(ANOTHER_TEST_URI_STRING); }

// assertEquals(Uri, intent.getData()) — Uri value equality + null check.
void expectUriEquals(const std::string& uriString, const Uri* actual) {
    ASSERT_NE(nullptr, actual) << "expected uri: " << uriString;
    std::unique_ptr<Uri> expected(Uri::parse(uriString));
    EXPECT_TRUE(expected->equals(*actual))
        << "expected " << uriString << ", actual " << actual->toString();
}

// ComponentName.flattenToShortString (android-36 ComponentName.java:214) —
// not ported (core/componentname.h only has the full flattenToString); the
// toURI expectation computes the same "pkg/.Cls" short form test-side.
std::string flattenToShortString(const ComponentName& name) {
    const std::string& pkg = name.getPackageName();
    const std::string& cls = name.getClassName();
    if (!pkg.empty() && cls.compare(0, pkg.size(), pkg) == 0) {
        return pkg + "/" + cls.substr(pkg.size());
    }
    return name.flattenToString();
}

// CTS TestParcelable (IntentTest.java:2306) — the Parcelable the suite
// round-trips. CREATOR is parcel-family, omitted.
class TestParcelable : public Parcelable {
public:
    explicit TestParcelable(int v) : value(v) {}

    int describeContents() override { return 0; }
    void writeToParcel(Parcel& dest, int) override { dest.writeInt(value); }

    bool operator==(const TestParcelable& other) const { return value == other.value; }

    const int value;
};

// CTS fixture: @Before setUp() (IntentTest.java:111) — fresh Intent per
// test; mComponentName = new ComponentName(mContext, MockActivity.class)
// inlines the pkg+cls pair (ComponentName(Context, Class) is not ported).
class IntentCts2 : public testing::Test {
protected:
    Intent mIntent;
    ComponentName mComponentName{TEST_PACKAGE, TEST_ACTIVITY};
    // Java: new ComponentName(mContext, "tmp").
    ComponentName mAnotherComponentName{TEST_PACKAGE, "tmp"};
};

// ---------------------------------------------------------------------------
// IntentTest.java:164 testRemoveExtra
TEST_F(IntentCts2, testRemoveExtra) {
    // Java: mIntent = new Intent(); — the fixture member is fresh.
    mIntent.putExtra(TEST_EXTRA_NAME, "testvalue");
    // Java assertNotNull(getStringExtra) — covered by the value check.
    EXPECT_EQ("testvalue", mIntent.getStringExtra(TEST_EXTRA_NAME));
    mIntent.removeExtra(TEST_EXTRA_NAME);
    // Java assertNull — "" is CDROID's absent string (intent.cc:1039).
    EXPECT_EQ("", mIntent.getStringExtra(TEST_EXTRA_NAME));
}

// IntentTest.java:173 testGetCharSequenceExtra
TEST_F(IntentCts2, testGetCharSequenceExtra) {
    GTEST_SKIP() << "not portable: Intent.getCharSequenceExtra(String name)"
                    " (android-36 Intent.java:9556) and putExtra(String name,"
                    " CharSequence value) (Intent.java:10768) are not ported";
}

// IntentTest.java:181 testReadFromParcel
TEST_F(IntentCts2, testReadFromParcel) {
    GTEST_SKIP() << "parcel-family standard skip: Intent.writeToParcel(Parcel, int)"
                    " / readFromParcel(Parcel) (android-36 Intent.java:12745)"
                    " round-trip needs the Parcel machinery (Parcel.obtain /"
                    " setDataPosition + the Bundle parcel format) which the"
                    " CDROID Parcel stub does not carry";
}

// IntentTest.java:204 testGetParcelableArrayListExtra
TEST_F(IntentCts2, testGetParcelableArrayListExtra) {
    // Java: ArrayList<Intent> expected = ...; putParcelableArrayListExtra /
    // putExtra(name, ArrayList) then getParcelableArrayListExtra reads it back.
    GTEST_SKIP() << "not portable: Intent.getParcelableArrayListExtra(String name)"
                    " (android-36 Intent.java:9643) is not ported, and the CTS"
                    " put leg resolves to putExtra(String, Serializable)"
                    " (Intent.java:10932), also not ported. Note"
                    " putParcelableArrayListExtra (Intent.java:10837) is declared"
                    " at src/gui/core/intent.h:366 but its definition is commented"
                    " out (intent.cc:1405) — a call would not link";
}

// IntentTest.java:217 testGetParcelableArrayListExtraTypeSafe_withMismatchingType_returnsNull
TEST_F(IntentCts2, testGetParcelableArrayListExtraTypeSafe_withMismatchingType_returnsNull) {
    GTEST_SKIP() << "parcel-family standard skip: the case roundtrips through"
                    " Parcel.writeParcelable/readParcelable; also needs"
                    " getParcelableArrayListExtra(String name, Class<T> clazz)"
                    " (android-36 Intent.java:9661) — not ported";
}

// IntentTest.java:227 testGetParcelableArrayListExtraTypeSafe_withMatchingType_returnsObject
TEST_F(IntentCts2, testGetParcelableArrayListExtraTypeSafe_withMatchingType_returnsObject) {
    GTEST_SKIP() << "parcel-family standard skip: the case roundtrips through"
                    " Parcel.writeParcelable/readParcelable; also needs"
                    " getParcelableArrayListExtra(String name, Class<T> clazz)"
                    " (android-36 Intent.java:9661) — not ported";
}

// IntentTest.java:239 testGetParcelableArrayListExtraTypeSafe_withBaseType_returnsObject
TEST_F(IntentCts2, testGetParcelableArrayListExtraTypeSafe_withBaseType_returnsObject) {
    GTEST_SKIP() << "parcel-family standard skip: the case roundtrips through"
                    " Parcel.writeParcelable/readParcelable; also needs"
                    " getParcelableArrayListExtra(String name, Class<T> clazz)"
                    " (android-36 Intent.java:9661) — not ported";
}

// IntentTest.java:250 testFilterHashCode
TEST_F(IntentCts2, testFilterHashCode) {
    // No assertions in the CTS — the call itself is the case.
    mIntent.filterHashCode();
}

// IntentTest.java:255 testGetCategories
TEST_F(IntentCts2, testGetCategories) {
    mIntent.addCategory(TEST_CATEGORY);
    std::set<std::string> target = mIntent.getCategories();
    ASSERT_EQ(1u, target.size());
    EXPECT_EQ(TEST_CATEGORY, *target.begin());
}

// IntentTest.java:262 testGetScheme
TEST_F(IntentCts2, testGetScheme) {
    // Java assertNull — getScheme returns "" with no data (intent.cc:922).
    EXPECT_EQ("", mIntent.getScheme());
    mIntent.setData(TEST_URI());
    // Java: TEST_URI.getScheme().
    EXPECT_EQ("content", mIntent.getScheme());
}

// IntentTest.java:269 testGetIntegerArrayListExtra
TEST_F(IntentCts2, testGetIntegerArrayListExtra) {
    std::vector<int32_t> expected = {0};
    mIntent.putIntegerArrayListExtra(TEST_EXTRA_NAME, expected);
    // LIVE RED: getIntegerArrayListExtra is stubbed to return an empty list
    // (intent.cc:1080 — the mExtras->getIntegerArrayList call is commented
    // out) while putIntegerArrayListExtra stores.
    EXPECT_EQ(expected, mIntent.getIntegerArrayListExtra(TEST_EXTRA_NAME));
}

// IntentTest.java:277 testHasExtra
TEST_F(IntentCts2, testHasExtra) {
    // Java: mIntent = new Intent(); — the fixture member is fresh.
    EXPECT_FALSE(mIntent.hasExtra(TEST_EXTRA_NAME));
    mIntent.putExtra(TEST_EXTRA_NAME, "test");
    EXPECT_TRUE(mIntent.hasExtra(TEST_EXTRA_NAME));
}

// IntentTest.java:285 testGetIntArrayExtra
TEST_F(IntentCts2, testGetIntArrayExtra) {
    std::vector<int32_t> expected = {1, 2, 3};
    // Java assertNull — absent array extras come back empty (intent.cc:1064).
    EXPECT_TRUE(mIntent.getIntArrayExtra(TEST_EXTRA_NAME).empty());
    mIntent.putExtra(TEST_EXTRA_NAME, expected);
    EXPECT_EQ(expected, mIntent.getIntArrayExtra(TEST_EXTRA_NAME));
}

// IntentTest.java:293 testSetClassName1
TEST_F(IntentCts2, testSetClassName1) {
    // The App singleton is the test Context; Java's mComponentName fixture
    // is ComponentName(mContext, MockActivity.class) — with this context the
    // package is whatever getPackageName() returns.
    const std::string contextPackage = App::getInstance().getPackageName();
    Intent& intent = mIntent.setClassName(&App::getInstance(), TEST_ACTIVITY);
    EXPECT_TRUE(ComponentName(contextPackage, TEST_ACTIVITY) == mIntent.getComponent());
    EXPECT_EQ(&mIntent, &intent);  // Java assertSame(mIntent, intent)
}

// IntentTest.java:300 testSetClassName2
TEST_F(IntentCts2, testSetClassName2) {
    // Java: mIntent.setClassName(mContext.getPackageName(), MockActivity.class.getName());
    const std::string contextPackage = App::getInstance().getPackageName();
    mIntent.setClassName(contextPackage, TEST_ACTIVITY);
    EXPECT_TRUE(ComponentName(contextPackage, TEST_ACTIVITY) == mIntent.getComponent());
}

// IntentTest.java:306 testGetIntExtra
TEST_F(IntentCts2, testGetIntExtra) {
    const int expected = 0;
    // Java: mIntent = new Intent(); — the fixture member is fresh.
    EXPECT_EQ(expected, mIntent.getIntExtra(TEST_EXTRA_NAME, expected));
    mIntent.putExtra(TEST_EXTRA_NAME, 100);
    EXPECT_EQ(100, mIntent.getIntExtra(TEST_EXTRA_NAME, 1));
}

// IntentTest.java:316 testPutIntegerArrayListExtra
TEST_F(IntentCts2, testPutIntegerArrayListExtra) {
    std::vector<int32_t> expected = {0};
    // Java: mIntent = new Intent(); — the fixture member is fresh.
    mIntent.putIntegerArrayListExtra(TEST_EXTRA_NAME, expected);
    // LIVE RED: stubbed getter (see testGetIntegerArrayListExtra).
    EXPECT_EQ(expected, mIntent.getIntegerArrayListExtra(TEST_EXTRA_NAME));
}

// IntentTest.java:331 testGetBundleExtra
TEST_F(IntentCts2, testGetBundleExtra) {
    Bundle expected;
    expected.putBoolean("testTrue", true);
    mIntent.putExtras(&expected);
    mIntent.putExtra(TEST_EXTRA_NAME, &expected);
    // Java assertEquals(expected, getBundleExtra(...)) — AOSP stores the
    // same Bundle object, so identity is the ported comparison face.
    // LIVE RED: putExtra(String, Bundle) stores nothing (putBundle commented
    // at intent.cc:1516) and getBundleExtra is stubbed to nullptr
    // (intent.cc:1119).
    EXPECT_EQ(&expected, mIntent.getBundleExtra(TEST_EXTRA_NAME));
}

// IntentTest.java:341 testGetCharArrayExtra
TEST_F(IntentCts2, testGetCharArrayExtra) {
    GTEST_SKIP() << "not portable: Intent.getCharArrayExtra(String name)"
                    " (android-36 Intent.java:9796) is declared at"
                    " src/gui/core/intent.h:278 but its definition is commented"
                    " out in intent.cc, so a call would not link; the CTS"
                    " get leg also needs putExtra(String, char[])"
                    " (Intent.java:11024), in the same declared-but-commented"
                    " state (intent.h:380 / intent.cc:1454)";
}

// IntentTest.java:352 testGetDoubleArrayExtra
TEST_F(IntentCts2, testGetDoubleArrayExtra) {
    std::vector<double> expected = {1.0, 2.0};
    mIntent.putExtra(TEST_EXTRA_NAME, expected);
    EXPECT_EQ(expected, mIntent.getDoubleArrayExtra(TEST_EXTRA_NAME));
}

// IntentTest.java:359 testPutStringArrayListExtra
TEST_F(IntentCts2, testPutStringArrayListExtra) {
    std::vector<std::string> expected = {"testString"};
    mIntent.putStringArrayListExtra(TEST_EXTRA_NAME, expected);
    // LIVE RED: getStringArrayListExtra is stubbed to return an empty list
    // (intent.cc:1089) while putStringArrayListExtra stores.
    EXPECT_EQ(expected, mIntent.getStringArrayListExtra(TEST_EXTRA_NAME));
}

// IntentTest.java:368 testResolveType1
TEST_F(IntentCts2, testResolveType1) {
    GTEST_SKIP() << "not portable: Context.getContentResolver() (android-36"
                    " Context.java:861) — CDROID has no ContentResolver, so the"
                    " contentResolver.getType(TEST_URI) oracle leg cannot run;"
                    " Intent.resolveType(ContentResolver) (Intent.java:9226) is"
                    " commented out of the port (intent.h:217), and the ported"
                    " resolveType(Context*) (intent.cc:930) is itself stubbed"
                    " to return \"\"";
}

// IntentTest.java:382 testResolveType2
TEST_F(IntentCts2, testResolveType2) {
    GTEST_SKIP() << "not portable: Intent.resolveType(ContentResolver resolver)"
                    " (android-36 Intent.java:9226) is commented out of the"
                    " port (src/gui/core/intent.h:217); no ContentResolver"
                    " exists (Context.getContentResolver — Context.java:861)";
}

// IntentTest.java:401 testGetDataString
TEST_F(IntentCts2, testGetDataString) {
    // Java assertNull — "" with no data (intent.cc:918).
    EXPECT_EQ("", mIntent.getDataString());
    mIntent.setData(TEST_URI());
    EXPECT_EQ(TEST_URI_STRING, mIntent.getDataString());
}

// IntentTest.java:408 testGetIdentifer
TEST_F(IntentCts2, testGetIdentifer) {
    GTEST_SKIP() << "not portable: Intent.setIdentifier(@Nullable String"
                    " identifier) (android-36 Intent.java:10413) and"
                    " getIdentifier() (Intent.java:9268) are not ported";
}

// IntentTest.java:415 testHasCategory
TEST_F(IntentCts2, testHasCategory) {
    EXPECT_FALSE(mIntent.hasCategory(TEST_CATEGORY));
    mIntent.addCategory(TEST_CATEGORY);
    EXPECT_TRUE(mIntent.hasCategory(TEST_CATEGORY));
}

// IntentTest.java:422 testGetLongArrayExtra
TEST_F(IntentCts2, testGetLongArrayExtra) {
    std::vector<int64_t> expected = {1, 2, 3};
    mIntent.putExtra(TEST_EXTRA_NAME, expected);
    EXPECT_EQ(expected, mIntent.getLongArrayExtra(TEST_EXTRA_NAME));
}

// IntentTest.java:430 testParseIntent
TEST_F(IntentCts2, testParseIntent) {
    GTEST_SKIP() << "not portable: the driver is PackageManager.getActivityInfo"
                    " + ActivityInfo.loadXmlMetaData(pm, \"android.app.intent\") +"
                    " XmlResourceParser / Xml.asAttributeSet / XmlUtils.skipCurrentTag"
                    " — none ported. Intent.parseIntent(Resources, XmlPullParser,"
                    " AttributeSet) (android-36 Intent.java:12821) exists in the"
                    " port only as parseIntent(XmlPullParser&, const AttributeSet&)"
                    " (src/gui/core/intent.h:487, intent.cc:2205)";
}

// IntentTest.java:493 testSetClass
TEST_F(IntentCts2, testSetClass) {
    GTEST_SKIP() << "not portable: Intent.setClass(Context packageContext,"
                    " Class<?> cls) (android-36 Intent.java:11500) is not"
                    " ported (commented at src/gui/core/intent.h:420); its"
                    " behavior is exactly setClassName(packageContext"
                    ".getPackageName(), cls.getName()) (Intent.java:11501),"
                    " which testSetClassName1/2 below cover";
}

// IntentTest.java:501 testResolveTypeIfNeeded
TEST_F(IntentCts2, testResolveTypeIfNeeded) {
    GTEST_SKIP() << "not portable: Intent.resolveTypeIfNeeded(ContentResolver"
                    " resolver) (android-36 Intent.java:9250) is commented out"
                    " of the port (src/gui/core/intent.h:218); no"
                    " ContentResolver exists (Context.java:861)";
}

// IntentTest.java:521 testPutExtra1 (boolean)
TEST_F(IntentCts2, testPutExtra1) {
    EXPECT_FALSE(mIntent.getBooleanExtra(TEST_EXTRA_NAME, false));
    mIntent.putExtra(TEST_EXTRA_NAME, true);
    EXPECT_TRUE(mIntent.getBooleanExtra(TEST_EXTRA_NAME, false));
    mIntent.putExtra(TEST_EXTRA_NAME, false);
    EXPECT_FALSE(mIntent.getBooleanExtra(TEST_EXTRA_NAME, false));
}

// IntentTest.java:530 testPutExtra2 (byte)
TEST_F(IntentCts2, testPutExtra2) {
    const uint8_t expected = 1;  // Java: Byte.valueOf("1")
    mIntent.putExtra(TEST_EXTRA_NAME, static_cast<int8_t>(1));
    EXPECT_EQ(expected, mIntent.getByteExtra(TEST_EXTRA_NAME, 1));
}

// IntentTest.java:537 testPutExtra3 (char)
TEST_F(IntentCts2, testPutExtra3) {
    GTEST_SKIP() << "not portable: Intent.putExtra(String name, char value)"
                    " (android-36 Intent.java:10607) is not ported (declared-"
                    " commented at src/gui/core/intent.h:341 / intent.cc:1320);"
                    " getCharExtra (intent.cc:1032) exists but has no put face";
}

// IntentTest.java:545 testPutExtra4 (short)
TEST_F(IntentCts2, testPutExtra4) {
    const short expected = 2;  // Java: Short.valueOf("2")
    // Java: assertEquals(Short.valueOf("1").shortValue(), getShortExtra(name, Short.valueOf("1")))
    EXPECT_EQ(static_cast<short>(1), mIntent.getShortExtra(TEST_EXTRA_NAME, 1));
    mIntent.putExtra(TEST_EXTRA_NAME, expected);
    EXPECT_EQ(expected, mIntent.getShortExtra(TEST_EXTRA_NAME, 1));
}

// IntentTest.java:554 testPutExtra5 (int)
TEST_F(IntentCts2, testPutExtra5) {
    const int expected = 2;
    EXPECT_EQ(1, mIntent.getIntExtra(TEST_EXTRA_NAME, 1));
    mIntent.putExtra(TEST_EXTRA_NAME, expected);
    EXPECT_EQ(expected, mIntent.getIntExtra(TEST_EXTRA_NAME, 1));
}

// IntentTest.java:562 testPutExtra6 (long)
TEST_F(IntentCts2, testPutExtra6) {
    const int64_t expected = 2;
    EXPECT_EQ(int64_t{1}, mIntent.getLongExtra(TEST_EXTRA_NAME, 1));
    mIntent.putExtra(TEST_EXTRA_NAME, expected);
    EXPECT_EQ(expected, mIntent.getLongExtra(TEST_EXTRA_NAME, 1));
}

// IntentTest.java:570 testPutExtra7 (float)
TEST_F(IntentCts2, testPutExtra7) {
    const float expected = 2.f;
    EXPECT_NEAR(1.f, mIntent.getFloatExtra(TEST_EXTRA_NAME, 1.f), DELTA_FLOAT);
    mIntent.putExtra(TEST_EXTRA_NAME, expected);
    EXPECT_NEAR(expected, mIntent.getFloatExtra(TEST_EXTRA_NAME, 1.f), DELTA_FLOAT);
}

// IntentTest.java:578 testPutExtra8 (double)
TEST_F(IntentCts2, testPutExtra8) {
    const double expected = 2.0;
    EXPECT_NEAR(1.0, mIntent.getDoubleExtra(TEST_EXTRA_NAME, 1.0), DELTA_DOUBLE);
    mIntent.putExtra(TEST_EXTRA_NAME, expected);
    EXPECT_NEAR(expected, mIntent.getDoubleExtra(TEST_EXTRA_NAME, 1.0), DELTA_DOUBLE);
}

// IntentTest.java:586 testPutExtra9 (String)
TEST_F(IntentCts2, testPutExtra9) {
    const std::string expected = "testString";
    // Java assertNull — "" is CDROID's absent string (intent.cc:1039).
    EXPECT_EQ("", mIntent.getStringExtra(TEST_EXTRA_NAME));
    mIntent.putExtra(TEST_EXTRA_NAME, expected);
    EXPECT_EQ(expected, mIntent.getStringExtra(TEST_EXTRA_NAME));
}

// IntentTest.java:594 testPutExtra10 (CharSequence)
TEST_F(IntentCts2, testPutExtra10) {
    GTEST_SKIP() << "not portable: Intent.putExtra(String name, CharSequence"
                    " value) (android-36 Intent.java:10768) and"
                    " getCharSequenceExtra(String) (Intent.java:9556) are not"
                    " ported";
}

// IntentTest.java:602 testPutExtra11 (Parcelable)
TEST_F(IntentCts2, testPutExtra11) {
    // Java stores new Intent(TEST_ACTION); the port's Intent is not
    // Parcelable, so the suite's own TestParcelable stands in.
    TestParcelable expected(42);
    mIntent.putExtra(TEST_EXTRA_NAME, &expected);
    // Java assertEquals(expected, getParcelableExtra(...)).
    // LIVE RED: putExtra(String, Parcelable) stores nothing (putParcelable
    // commented at intent.cc:1387) and getParcelableExtra is stubbed to
    // nullptr (intent.cc:1048).
    EXPECT_EQ(static_cast<Parcelable*>(&expected), mIntent.getParcelableExtra(TEST_EXTRA_NAME));
}

// IntentTest.java:609 testPutExtra12 (Parcelable[])
TEST_F(IntentCts2, testPutExtra12) {
    // Java: { new Intent(TEST_ACTION), new Intent(mContext, MockActivity.class) }.
    TestParcelable first(0), second(1);
    std::vector<Parcelable*> expected = {&first, &second};
    mIntent.putExtra(TEST_EXTRA_NAME, expected);
    // LIVE RED: putExtra(String, Parcelable[]) stores nothing (intent.cc:1395)
    // and getParcelableArrayExtra is stubbed to an empty vector (intent.cc:1052).
    EXPECT_EQ(expected, mIntent.getParcelableArrayExtra(TEST_EXTRA_NAME));
}

// IntentTest.java:616 testPutExtra13 (Serializable)
TEST_F(IntentCts2, testPutExtra13) {
    GTEST_SKIP() << "not portable: Intent.putExtra(String name, Serializable"
                    " value) (android-36 Intent.java:10932) and"
                    " getSerializableExtra(String) (Intent.java:9679) are not"
                    " ported";
}

// IntentTest.java:626 testPutExtra14 (boolean[])
TEST_F(IntentCts2, testPutExtra14) {
    std::vector<bool> expected = {true, true, false};
    mIntent.putExtra(TEST_EXTRA_NAME, expected);
    EXPECT_EQ(expected, mIntent.getBooleanArrayExtra(TEST_EXTRA_NAME));
}

// IntentTest.java:633 testPutExtra15 (byte[])
TEST_F(IntentCts2, testPutExtra15) {
    // Java: TEST_ACTION.getBytes().
    std::vector<int8_t> expected;
    for (char c : TEST_ACTION) expected.push_back(static_cast<int8_t>(c));
    mIntent.putExtra(TEST_EXTRA_NAME, expected);
    EXPECT_EQ(expected, mIntent.getByteArrayExtra(TEST_EXTRA_NAME));
}

// IntentTest.java:640 testPutExtra16 (short[])
TEST_F(IntentCts2, testPutExtra16) {
    std::vector<int16_t> expected = {1, 2, 3};
    mIntent.putExtra(TEST_EXTRA_NAME, expected);
    EXPECT_EQ(expected, mIntent.getShortArrayExtra(TEST_EXTRA_NAME));
}

// IntentTest.java:647 testPutExtra17 (char[])
TEST_F(IntentCts2, testPutExtra17) {
    GTEST_SKIP() << "not portable: Intent.putExtra(String name, char[] value)"
                    " (android-36 Intent.java:11024) is declared at"
                    " src/gui/core/intent.h:380 but its definition is commented"
                    " out (intent.cc:1454) — a call would not link; the get leg"
                    " getCharArrayExtra (Intent.java:9796) is in the same state"
                    " (see testGetCharArrayExtra)";
}

// IntentTest.java:654 testPutExtra18 (int[])
TEST_F(IntentCts2, testPutExtra18) {
    std::vector<int32_t> expected = {1, 2, 3};
    mIntent.putExtra(TEST_EXTRA_NAME, expected);
    EXPECT_EQ(expected, mIntent.getIntArrayExtra(TEST_EXTRA_NAME));
}

// IntentTest.java:661 testPutExtra19 (long[])
TEST_F(IntentCts2, testPutExtra19) {
    std::vector<int64_t> expected = {1, 2, 3};
    mIntent.putExtra(TEST_EXTRA_NAME, expected);
    EXPECT_EQ(expected, mIntent.getLongArrayExtra(TEST_EXTRA_NAME));
}

// IntentTest.java:668 testPutExtra20 (float[])
TEST_F(IntentCts2, testPutExtra20) {
    std::vector<float> expected = {1.f, 2.f, 3.f};
    mIntent.putExtra(TEST_EXTRA_NAME, expected);
    EXPECT_EQ(expected, mIntent.getFloatArrayExtra(TEST_EXTRA_NAME));
}

// IntentTest.java:675 testPutExtra21 (double[])
TEST_F(IntentCts2, testPutExtra21) {
    std::vector<double> expected = {1.0, 2.0, 3.0};
    mIntent.putExtra(TEST_EXTRA_NAME, expected);
    EXPECT_EQ(expected, mIntent.getDoubleArrayExtra(TEST_EXTRA_NAME));
}

// IntentTest.java:682 testPutExtra22 (String[])
TEST_F(IntentCts2, testPutExtra22) {
    std::vector<std::string> expected = {"1d", "2d", "3d"};
    mIntent.putExtra(TEST_EXTRA_NAME, expected);
    EXPECT_EQ(expected, mIntent.getStringArrayExtra(TEST_EXTRA_NAME));
}

// IntentTest.java:689 testPutExtra23 (Bundle)
TEST_F(IntentCts2, testPutExtra23) {
    Bundle expected;
    expected.putString("key", "value");
    mIntent.putExtra(TEST_EXTRA_NAME, &expected);
    // LIVE RED: getBundleExtra is stubbed to nullptr (intent.cc:1119) and
    // the put leg stores nothing (intent.cc:1516).
    EXPECT_EQ(&expected, mIntent.getBundleExtra(TEST_EXTRA_NAME));
}

// IntentTest.java:698 testPutExtra24 (IBinder)
TEST_F(IntentCts2, testPutExtra24) {
    GTEST_SKIP() << "not portable: Intent.putExtra(String name, IBinder value)"
                    " (android-36 Intent.java:11213), getIBinderExtra(String)"
                    " (Intent.java:9913) and android.os.Binder are not ported";
}

// IntentTest.java:712 testPutParcelableArrayListExtra
TEST_F(IntentCts2, testPutParcelableArrayListExtra) {
    // Java: ArrayList<Intent> expected; mIntent.putExtra(name, expected) —
    // resolves to putExtra(String, Serializable) (Intent.java:10932);
    // getParcelableArrayListExtra (Intent.java:9643) reads it back.
    GTEST_SKIP() << "not portable: putExtra(String, Serializable) (android-36"
                    " Intent.java:10932) and getParcelableArrayListExtra(String)"
                    " (Intent.java:9643) are not ported; putParcelableArrayList"
                    "Extra (Intent.java:10837) is declared at src/gui/core/"
                    "intent.h:366 but commented out at intent.cc:1405 (would"
                    " not link)";
}

// IntentTest.java:719 testToString
TEST_F(IntentCts2, testToString) {
    // Java assertNotNull(mIntent.toString()) — a std::string is never null;
    // the empty intent still formats a non-empty dump (intent.cc:1759).
    EXPECT_FALSE(mIntent.toString().empty());
}

// IntentTest.java:730 testSetExtrasClassLoader
TEST_F(IntentCts2, testSetExtrasClassLoader) {
    // The Java body is empty (setExtrasClassLoader — commented out of the
    // port at src/gui/core/intent.h:234); kept as an empty case so the CTS
    // case count lines up.
}

// IntentTest.java:734 testGetStringArrayListExtra
TEST_F(IntentCts2, testGetStringArrayListExtra) {
    std::vector<std::string> expected = {"testString"};
    mIntent.putStringArrayListExtra(TEST_EXTRA_NAME, expected);
    // LIVE RED: stubbed getter (intent.cc:1089).
    EXPECT_EQ(expected, mIntent.getStringArrayListExtra(TEST_EXTRA_NAME));
}

// IntentTest.java:742 testGetCharSequenceArrayListExtra
TEST_F(IntentCts2, testGetCharSequenceArrayListExtra) {
    GTEST_SKIP() << "not portable: Intent.getCharSequenceArrayListExtra(String"
                    " name) (android-36 Intent.java:9740) and putCharSequence-"
                    "ArrayListExtra(String, ArrayList<CharSequence>)"
                    " (Intent.java:10908) are not ported";
}

// IntentTest.java:751 testResolveActivityInfo
TEST_F(IntentCts2, testResolveActivityInfo) {
    GTEST_SKIP() << "not portable: Intent.resolveActivityInfo(PackageManager,"
                    " int) (android-36 Intent.java:10145) is not ported"
                    " (commented at src/gui/core/intent.h:311); also needs"
                    " PackageManager + ActivityInfo.targetActivity";
}

// IntentTest.java:764 testGetParcelableExtra
TEST_F(IntentCts2, testGetParcelableExtra) {
    // Java stores new Intent(TEST_ACTION); TestParcelable stands in (the
    // port's Intent is not Parcelable).
    TestParcelable expected(42);
    mIntent.putExtra(TEST_EXTRA_NAME, &expected);
    // LIVE RED: stubbed put/get pair (intent.cc:1387 / intent.cc:1048).
    EXPECT_EQ(static_cast<Parcelable*>(&expected), mIntent.getParcelableExtra(TEST_EXTRA_NAME));
}

// IntentTest.java:771 testGetParcelableExtraTypeSafe_withMismatchingType_returnsNull
TEST_F(IntentCts2, testGetParcelableExtraTypeSafe_withMismatchingType_returnsNull) {
    GTEST_SKIP() << "not portable: Intent.getParcelableExtra(String name,"
                    " Class<T> clazz) (android-36 Intent.java:9589) is not"
                    " ported";
}

// IntentTest.java:777 testGetParcelableExtraTypeSafe_withMatchingType_returnsObject
TEST_F(IntentCts2, testGetParcelableExtraTypeSafe_withMatchingType_returnsObject) {
    GTEST_SKIP() << "not portable: Intent.getParcelableExtra(String name,"
                    " Class<T> clazz) (android-36 Intent.java:9589) is not"
                    " ported";
}

// IntentTest.java:784 testGetParcelableExtraTypeSafe_withBaseType_returnsObject
TEST_F(IntentCts2, testGetParcelableExtraTypeSafe_withBaseType_returnsObject) {
    GTEST_SKIP() << "not portable: Intent.getParcelableExtra(String name,"
                    " Class<T> clazz) (android-36 Intent.java:9589) is not"
                    " ported";
}

// IntentTest.java:816 testIsMismatchingFilter
TEST_F(IntentCts2, testIsMismatchingFilter) {
    // Also gated by @RequiresFlagsEnabled(FLAG_ENFORCE_INTENT_FILTER_MATCH).
    GTEST_SKIP() << "not portable: Intent.isMismatchingFilter() (android-36"
                    " Intent.java:13236), addExtendedFlags (Intent.java:11362)"
                    " and EXTENDED_FLAG_FILTER_MISMATCH are not ported";
}

// IntentTest.java:831 testGetShortExtra
TEST_F(IntentCts2, testGetShortExtra) {
    const short expected = 2;  // Java: Short.valueOf("2")
    EXPECT_EQ(static_cast<short>(1), mIntent.getShortExtra(TEST_EXTRA_NAME, 1));
    mIntent.putExtra(TEST_EXTRA_NAME, expected);
    EXPECT_EQ(expected, mIntent.getShortExtra(TEST_EXTRA_NAME, 1));
}

// IntentTest.java:863 testGetDoubleExtra
TEST_F(IntentCts2, testGetDoubleExtra) {
    const double expected = 2.0;
    EXPECT_NEAR(1.0, mIntent.getDoubleExtra(TEST_EXTRA_NAME, 1.0), DELTA_DOUBLE);
    mIntent.putExtra(TEST_EXTRA_NAME, expected);
    EXPECT_NEAR(expected, mIntent.getDoubleExtra(TEST_EXTRA_NAME, 1.0), DELTA_DOUBLE);
}

// IntentTest.java:892 testGetIntentOld
TEST_F(IntentCts2, testGetIntentOld) {
    std::string uri = "test";
    std::unique_ptr<Intent> intent(Intent::getIntentOld(uri));
    EXPECT_EQ(Intent::ACTION_VIEW, intent->getAction());

    uri = "test#action(test)categories(test)type(mtype)launchFlags(test)extras(test";
    // Java expects URISyntaxException; the port throws std::invalid_argument
    // (launchFlags stoi) / std::logic_error (missing ')') from the same legs
    // (intent.cc:340 / intent.cc:371).
    Intent* bad = nullptr;
    try {
        bad = Intent::getIntentOld(uri);
        FAIL() << "should throw URISyntaxException.";
    } catch (const std::exception&) {
        // expected
    }
    delete bad;

    // Java: "component(" + mContext.getPackageName() + "!" + MockActivity.class.getName() + ")".
    const std::string component =
            "component(" + TEST_PACKAGE + "!" + TEST_ACTIVITY + ")";
    uri = "testdata#action(test)categories(test!test2)type(mtype)launchFlags(5)" + component
            + "extras(Stest=testString!btestbyte=1!"
            + "Btestboolean=true!ctestchar=a!dtestdouble=1d!"
            + "itestint=1!ltestlong=1!stestshort=1!ftestfloat=1f)";
    intent.reset(Intent::getIntentOld(uri));
    EXPECT_EQ("test", intent->getAction());
    EXPECT_EQ("testdata", intent->getData()->toString());
    // LIVE RED: the component(pkg!cls) leg of getIntentOld is commented out
    // (intent.cc:352-357) — the component never round-trips.
    EXPECT_TRUE(mComponentName == intent->getComponent());
    ASSERT_FALSE(intent->getCategories().empty());
    EXPECT_EQ("test", *intent->getCategories().begin());
    EXPECT_EQ("mtype", intent->getType());
    // launchFlags(5) with IMMUTABLE_FLAGS stripped -> 4 (intent.cc:341).
    EXPECT_EQ(4, intent->getFlags());
    EXPECT_EQ("testString", intent->getStringExtra("test"));
    EXPECT_TRUE(intent->getBooleanExtra("testboolean", false));
    EXPECT_EQ(1, intent->getByteExtra("testbyte", 2));
    // LIVE RED: the 'c' (char) extra leg of getIntentOld is commented out
    // (intent.cc:419) — getCharExtra returns the default.
    EXPECT_EQ('a', intent->getCharExtra("testchar", 'b'));
    EXPECT_NEAR(1.f, intent->getFloatExtra("testfloat", 2.f), DELTA_FLOAT);
    EXPECT_NEAR(1.0, intent->getDoubleExtra("testdouble", 2.0), DELTA_DOUBLE);
    EXPECT_EQ(int64_t{1}, intent->getLongExtra("testlong", 2));
    EXPECT_EQ(static_cast<short>(1), intent->getShortExtra("testshort", 2));
    EXPECT_EQ(1, intent->getIntExtra("testint", 2));
}

// IntentTest.java:940 testGetParcelableArrayExtra
TEST_F(IntentCts2, testGetParcelableArrayExtra) {
    // Java: { new Intent(TEST_ACTION), new Intent(mContext, MockActivity.class) }.
    TestParcelable first(0), second(1);
    std::vector<Parcelable*> expected = {&first, &second};
    mIntent.putExtra(TEST_EXTRA_NAME, expected);
    // Java assertArrayEquals — element-wise comparison is the port face.
    // LIVE RED: stubbed put/get pair (intent.cc:1395 / intent.cc:1052).
    EXPECT_EQ(expected, mIntent.getParcelableArrayExtra(TEST_EXTRA_NAME));
}

// IntentTest.java:948 testGetParcelableArrayExtraTypeSafe_withMismatchingType_returnsNull
TEST_F(IntentCts2, testGetParcelableArrayExtraTypeSafe_withMismatchingType_returnsNull) {
    GTEST_SKIP() << "parcel-family standard skip: the case roundtrips through"
                    " Parcel.writeParcelable/readParcelable; also needs"
                    " getParcelableArrayExtra(String name, Class<T> clazz)"
                    " (android-36 Intent.java:9623) — not ported";
}

// IntentTest.java:956 testGetParcelableArrayExtraTypeSafe_withMatchingType_returnsObject
TEST_F(IntentCts2, testGetParcelableArrayExtraTypeSafe_withMatchingType_returnsObject) {
    GTEST_SKIP() << "parcel-family standard skip: the case roundtrips through"
                    " Parcel.writeParcelable/readParcelable; also needs"
                    " getParcelableArrayExtra(String name, Class<T> clazz)"
                    " (android-36 Intent.java:9623) — not ported";
}

// IntentTest.java:966 testGetParcelableArrayExtraTypeSafe_withBaseType_returnsObject
TEST_F(IntentCts2, testGetParcelableArrayExtraTypeSafe_withBaseType_returnsObject) {
    GTEST_SKIP() << "parcel-family standard skip: the case roundtrips through"
                    " Parcel.writeParcelable/readParcelable; also needs"
                    " getParcelableArrayExtra(String name, Class<T> clazz)"
                    " (android-36 Intent.java:9623) — not ported";
}

// IntentTest.java:976 testResolveActivityEmpty
TEST_F(IntentCts2, testResolveActivityEmpty) {
    GTEST_SKIP() << "not portable: Intent.resolveActivity(PackageManager)"
                    " (android-36 Intent.java:10113) is not ported (commented"
                    " at src/gui/core/intent.h:310); no PackageManager exists";
}

// IntentTest.java:986 testResolveActivitySingleMatch
TEST_F(IntentCts2, testResolveActivitySingleMatch) {
    GTEST_SKIP() << "not portable: Intent.resolveActivity(PackageManager)"
                    " (android-36 Intent.java:10113) is not ported; needs the"
                    " CTS app manifest's intent-filter resolution";
}

// IntentTest.java:998 testResolveActivityShortcutMatch
TEST_F(IntentCts2, testResolveActivityShortcutMatch) {
    GTEST_SKIP() << "not portable: Intent.resolveActivity(PackageManager)"
                    " (android-36 Intent.java:10113) is not ported; needs the"
                    " CTS app manifest's activity-alias resolution";
}

// IntentTest.java:1012 testResolveActivityMultipleMatch
TEST_F(IntentCts2, testResolveActivityMultipleMatch) {
    GTEST_SKIP() << "not portable: Intent.resolveActivity(PackageManager)"
                    " (android-36 Intent.java:10113) is not ported; the case"
                    " additionally drives the resolver dialog +"
                    " SET_PREFERRED_APPLICATIONS permission checks";
}

// IntentTest.java:1031 testGetCharExtra
TEST_F(IntentCts2, testGetCharExtra) {
    GTEST_SKIP() << "not portable: the case needs putExtra(String name, char"
                    " value) (android-36 Intent.java:10607) — not ported"
                    " (intent.h:341 / intent.cc:1320 are declared-commented);"
                    " getCharExtra itself is ported (intent.cc:1032)";
}

// IntentTest.java:1039 testGetIntent
TEST_F(IntentCts2, testGetIntent) {
    GTEST_SKIP() << "not portable: Intent.getIntent(String uri) (android-36"
                    " Intent.java:8178) is not ported. Revival is a one-line"
                    " wrapper over the ported parseUri(uri, URI_INTENT_SCHEME)"
                    " (intent.cc:113) — revive the case with it";
}

// CTS getString (IntentTest.java:1210): "<entryType>.<Uri.encode(key)>=<Uri.encode(value)>".
std::string extraEntryString(const std::string& entryType, const std::string& key,
                             const std::string& value) {
    std::string uri;
    uri += entryType;
    uri += '.';
    uri += Uri::encode(key);
    uri += '=';
    uri += Uri::encode(value);
    return uri;
}

// IntentTest.java:1149 testToURI
TEST_F(IntentCts2, testToURI) {
    // Java: mIntent = new Intent(); — the fixture member is fresh.
    EXPECT_EQ("", mIntent.toURI());

    mIntent.setData(TEST_URI());
    EXPECT_NE(std::string::npos, mIntent.toURI().find(TEST_URI_STRING));

    mIntent.setAction(TEST_ACTION);
    // LIVE RED: toUriInner writes "action=;" — the Uri::encode(mAction) value
    // is commented out (intent.cc:2074).
    EXPECT_NE(std::string::npos, mIntent.toURI().find("action=" + TEST_ACTION));

    mIntent.addCategory(TEST_CATEGORY);
    // LIVE RED: the category loop body is commented out (intent.cc:2077-2080).
    EXPECT_NE(std::string::npos, mIntent.toURI().find("category="));

    mIntent.setType(TEST_TYPE);
    // LIVE RED: "type=;" without the value (intent.cc:2083).
    EXPECT_NE(std::string::npos, mIntent.toURI().find("type=" + TEST_TYPE));

    // Java continues: setIdentifier(TEST_IDENTIFIER) + indexOf("identifier="
    // + TEST_IDENTIFIER) — setIdentifier/getIdentifier (android-36
    // Intent.java:10413/:9268) are not ported; leg dropped with that gap.

    mIntent.setFlags(1);
    // Java: assertFalse(indexOf("launchFlags=" + Integer.toHexString(1)) != -1)
    // — the port writes "launchFlags=0x1" (0x-prefixed hex, intent.cc:2086),
    // so the decimal-keyed probe still misses.
    EXPECT_EQ(std::string::npos, mIntent.toURI().find("launchFlags=1"));

    mIntent.setComponent(mComponentName);
    // LIVE RED: the component leg of toUriInner sits inside #if 0
    // (intent.cc:2096-2099); the expected key is the AOSP
    // flattenToShortString form (computed test-side, see helper above).
    EXPECT_NE(std::string::npos,
              mIntent.toURI().find("component=" + flattenToShortString(mComponentName)));

    const std::string stringValue = "testString";
    mIntent.putExtra(TEST_EXTRA_NAME, stringValue);
    // LIVE RED from here down: the extras loop of toUriInner is inside #if 0
    // (intent.cc:2102-2134) — no "S./B./b./c./d./i./l./s." entries appear.
    // CTS getString (IntentTest.java:1210): "<type>.<encodedKey>=<encodedValue>".
    EXPECT_NE(std::string::npos,
              mIntent.toURI().find(extraEntryString("S", TEST_EXTRA_NAME, stringValue)));

    mIntent.putExtra(TEST_EXTRA_NAME, true);
    EXPECT_NE(std::string::npos,
              mIntent.toURI().find(extraEntryString("B", TEST_EXTRA_NAME, "true")));

    const uint8_t b = 1;  // Java: byte b = 1; value.toString() == "1"
    mIntent.putExtra(TEST_EXTRA_NAME, static_cast<int8_t>(b));
    EXPECT_NE(std::string::npos,
              mIntent.toURI().find(extraEntryString("b", TEST_EXTRA_NAME, "1")));

    // Java: putExtra(TEST_EXTRA_NAME, 'a') — the char leg is dropped with
    // the putExtra(String, char) gap (android-36 Intent.java:10607).

    const double testDouble = 1;  // Java: Double.toString(1d) == "1.0"
    mIntent.putExtra(TEST_EXTRA_NAME, testDouble);
    EXPECT_NE(std::string::npos,
              mIntent.toURI().find(extraEntryString("d", TEST_EXTRA_NAME, "1.0")));

    const int testInt = 1;
    mIntent.putExtra(TEST_EXTRA_NAME, testInt);
    EXPECT_NE(std::string::npos,
              mIntent.toURI().find(extraEntryString("i", TEST_EXTRA_NAME, "1")));

    const int64_t testLong = 1;
    mIntent.putExtra(TEST_EXTRA_NAME, testLong);
    EXPECT_NE(std::string::npos,
              mIntent.toURI().find(extraEntryString("l", TEST_EXTRA_NAME, "1")));

    const short testShort = 1;
    mIntent.putExtra(TEST_EXTRA_NAME, testShort);
    EXPECT_NE(std::string::npos,
              mIntent.toURI().find(extraEntryString("s", TEST_EXTRA_NAME, "1")));

    EXPECT_NE(std::string::npos, mIntent.toURI().find("end"));
}

// CTS makeSelector (IntentTest.java:1220).
Intent* makeSelector(Intent* baseIntent, Intent* selectorIntent) {
    baseIntent->setSelector(selectorIntent);
    return baseIntent;
}

// CTS compareIntents (IntentTest.java:1444) — Objects.equals on each face.
// The port's Intent exposes the getters non-const, so both sides are
// mutable pointers. Uri equality goes through the encoded-string equals
// port (the Java Uri.equals); extras compare key-by-key (Objects.equals ->
// typed probes; a type mismatch counts as unequal).
template <typename T>
bool tryCompareExtraAs(Bundle* a, Bundle* b, const std::string& key) {
    try {
        return a->getValue<T>(key) == b->getValue<T>(key);
    } catch (...) {
        return false;
    }
}

bool sameExtraValue(Bundle* a, Bundle* b, const std::string& key) {
    return tryCompareExtraAs<bool>(a, b, key)
            || tryCompareExtraAs<double>(a, b, key)
            || tryCompareExtraAs<float>(a, b, key)
            || tryCompareExtraAs<int64_t>(a, b, key)
            || tryCompareExtraAs<int32_t>(a, b, key)
            || tryCompareExtraAs<int16_t>(a, b, key)
            || tryCompareExtraAs<uint8_t>(a, b, key)
            || tryCompareExtraAs<std::string>(a, b, key);
}

bool compareIntents(Intent* expected, Intent* actual) {
    if (expected->getAction() != actual->getAction()) {
        return false;
    }
    const Uri* expectedData = expected->getData();
    const Uri* actualData = actual->getData();
    if (expectedData != actualData) {
        if (expectedData == nullptr || actualData == nullptr) {
            return false;
        }
        if (!expectedData->equals(*actualData)) {
            return false;
        }
    }
    if (expected->getType() != actual->getType()) {
        return false;
    }
    // Java: Objects.equals(expected.getIdentifier(), actual.getIdentifier())
    // — setIdentifier (android-36 Intent.java:10413) is not ported; the
    // identifier face of the comparison is dropped with it.
    if (expected->getPackage() != actual->getPackage()) {
        return false;
    }
    if (!(expected->getComponent() == actual->getComponent())) {
        return false;
    }
    if (expected->getFlags() != actual->getFlags()) {
        return false;
    }
    const std::set<std::string> expectedCat = expected->getCategories();
    const std::set<std::string> actualCat = actual->getCategories();
    if (expectedCat != actualCat) {
        for (const std::string& cat : expectedCat) {
            if (!actual->hasCategory(cat)) {
                return false;
            }
        }
        for (const std::string& cat : actualCat) {
            if (!expected->hasCategory(cat)) {
                return false;
            }
        }
    }
    // getExtras() returns a fresh clone per call (intent.cc:1123) — never
    // pointer-equal, so the Java "extras1 != extras2" guard always enters
    // the comparison body here; null-vs-present still fails as in Java.
    std::unique_ptr<Bundle> extras1(expected->getExtras());
    std::unique_ptr<Bundle> extras2(actual->getExtras());
    if (extras1.get() != extras2.get()) {
        if (!extras1 || !extras2) {
            return false;
        }
        for (const std::string& key : extras1->keySet()) {
            if (!sameExtraValue(extras1.get(), extras2.get(), key)) {
                return false;
            }
        }
        for (const std::string& key : extras2->keySet()) {
            if (!sameExtraValue(extras1.get(), extras2.get(), key)) {
                return false;
            }
        }
    }
    return true;
}

// CTS failNotEquals (IntentTest.java:1519).
void failNotEquals(const std::string& msg, Intent* expected, Intent* actual) {
    FAIL() << msg << ": expected "
           << (expected != nullptr ? expected->toString() : std::string("null"))
           << " actual "
           << (actual != nullptr ? actual->toString() : std::string("null"));
}

// CTS assertEqualsIntent (IntentTest.java:1503).
void assertEqualsIntent(const std::string& msg, Intent* expected, Intent* actual) {
    if (!compareIntents(expected, actual)) {
        failNotEquals(msg, expected, actual);
    }
    Intent* expectedSel = expected->getSelector();
    Intent* actualSel = actual->getSelector();
    if (expectedSel != actualSel) {
        if (expectedSel == nullptr || actualSel == nullptr) {
            failNotEquals(msg, expected, actual);
        } else if (!compareIntents(expectedSel, actualSel)) {
            failNotEquals(msg, expected, actual);
        }
    }
}

// CTS checkIntentUri (IntentTest.java:1524). androidAppSchemeUri is null in
// Java — nullptr here.
void checkIntentUri(const std::string& intentSchemeUri, const char* androidAppSchemeUri,
                    Intent* intent) {
    if (!intentSchemeUri.empty()) {
        Intent* genIntent = Intent::parseUri(intentSchemeUri, 0);
        assertEqualsIntent("Implicitly converting " + intentSchemeUri + " to Intent",
                           intent, genIntent);
        delete genIntent;
        genIntent = Intent::parseUri(intentSchemeUri, Intent::URI_INTENT_SCHEME);
        assertEqualsIntent("Explicitly converting " + intentSchemeUri + " to Intent",
                           intent, genIntent);
        delete genIntent;
        const std::string genUri = intent->toUri(Intent::URI_INTENT_SCHEME);
        EXPECT_EQ(intentSchemeUri, genUri) << "Converting intent to intent: uri";
    }
    if (androidAppSchemeUri != nullptr) {
        Intent* genIntent = Intent::parseUri(androidAppSchemeUri, 0);
        assertEqualsIntent(
                std::string("Implicitly converting ") + androidAppSchemeUri + " to Intent",
                intent, genIntent);
        delete genIntent;
        // Java quirk kept verbatim: the explicit android-app parse feeds the
        // intent-scheme URI with URI_ANDROID_APP_SCHEME (IntentTest.java:1545).
        genIntent = Intent::parseUri(intentSchemeUri, Intent::URI_ANDROID_APP_SCHEME);
        assertEqualsIntent(
                std::string("Explicitly converting ") + androidAppSchemeUri + " to Intent",
                intent, genIntent);
        delete genIntent;
        const std::string genUri = intent->toUri(Intent::URI_ANDROID_APP_SCHEME);
        EXPECT_EQ(std::string(androidAppSchemeUri), genUri)
                << "Converting intent to android-app: uri";
    }
}

// IntentTest.java:1226 testUris
TEST_F(IntentCts2, testUris) {
    // LIVE (heavily red): parseUri's component= leg is commented out
    // (intent.cc:181-182), the selector scheme= leg too (:198-199), extra
    // keys parse as "" (the Uri::decode(key) line is commented, :215), and
    // toUriInner omits action/category/type values + the whole
    // component/extras encoding (#if 0, intent.cc:2096-2134). Every leg is
    // still asserted verbatim; see the file header for the full red map.
    {
        Intent intent;
        intent.setAction("android.test.FOO");
        checkIntentUri("intent:#Intent;action=android.test.FOO;end", nullptr, &intent);
    }
    {
        Intent intent;
        intent.setAction(Intent::ACTION_VIEW);
        intent.addCategory("android.test.FOO");
        checkIntentUri("intent:#Intent;category=android.test.FOO;end", nullptr, &intent);
    }
    {
        Intent intent;
        intent.setAction("android.test.FOO");
        intent.setFlags(0x20);
        checkIntentUri("intent:#Intent;action=android.test.FOO;launchFlags=0x20;end",
                       nullptr, &intent);
    }
    {
        Intent intent;
        intent.setAction(Intent::ACTION_VIEW);
        intent.setData(Uri::parse("http://www.example.com/blah"));
        checkIntentUri("intent://www.example.com/blah#Intent;scheme=http;end",
                       nullptr, &intent);
    }
    {
        Intent intent;
        intent.setAction(Intent::ACTION_VIEW);
        intent.setData(Uri::parse("http://www.example.com/blah"));
        intent.setComponent(ComponentName("com.exfoo", "com.argh.Bar"));
        checkIntentUri(
                "intent://www.example.com/blah#Intent;scheme=http;component=com.exfoo/com.argh.Bar;end",
                nullptr, &intent);
    }
    {
        Intent intent;
        intent.setAction(Intent::ACTION_VIEW);
        intent.setData(Uri::parse("http://www.example.com/blah#fragment"));
        checkIntentUri("intent://www.example.com/blah#fragment#Intent;scheme=http;end",
                       nullptr, &intent);
    }
    {
        Intent intent;
        intent.setAction("android.test.foo");
        intent.setData(Uri::parse("http://www.example.com/blah"));
        checkIntentUri(
                "intent://www.example.com/blah#Intent;scheme=http;action=android.test.foo;end",
                nullptr, &intent);
    }
    {
        Intent intent;
        intent.setAction(Intent::ACTION_VIEW);
        intent.setDataAndType(Uri::parse("mailto:foo"), "image/foo");
        checkIntentUri("intent:foo#Intent;scheme=mailto;type=image/foo;end",
                       nullptr, &intent);
    }
    {
        Intent intent;
        intent.setAction(Intent::ACTION_VIEW);
        intent.setData(Uri::parse("mailto:foo"));
        intent.putExtra("string", "text");
        checkIntentUri("intent:foo#Intent;scheme=mailto;S.string=text;end",
                       nullptr, &intent);
    }
    {
        Intent intent;
        intent.setAction("android.test.FOO");
        intent.putExtra("string", "text");
        checkIntentUri("intent:#Intent;action=android.test.FOO;S.string=text;end",
                       nullptr, &intent);
    }
    {
        Intent intent;
        intent.setAction(Intent::ACTION_VIEW);
        intent.setData(Uri::parse("mailto:foo"));
        intent.putExtra("int", 1000);
        checkIntentUri("intent:foo#Intent;scheme=mailto;i.int=1000;end",
                       nullptr, &intent);
    }
    {
        Intent intent;
        intent.setAction(Intent::ACTION_VIEW);
        intent.setData(Uri::parse("mailto:foo"));
        intent.putExtra("long", static_cast<int64_t>(1000));
        checkIntentUri("intent:foo#Intent;scheme=mailto;l.long=1000;end",
                       nullptr, &intent);
    }
    {
        Intent intent;
        intent.setAction(Intent::ACTION_VIEW);
        intent.setData(Uri::parse("mailto:foo"));
        intent.putExtra("boolean", true);
        checkIntentUri("intent:foo#Intent;scheme=mailto;B.boolean=true;end",
                       nullptr, &intent);
    }
    {
        Intent intent;
        intent.setAction(Intent::ACTION_VIEW);
        intent.setData(Uri::parse("mailto:foo"));
        intent.putExtra("float", 10.4f);
        checkIntentUri("intent:foo#Intent;scheme=mailto;f.float=10.4;end",
                       nullptr, &intent);
    }
    {
        Intent intent;
        intent.setAction(Intent::ACTION_VIEW);
        intent.setData(Uri::parse("mailto:foo"));
        intent.putExtra("double", static_cast<double>(10.4));
        checkIntentUri("intent:foo#Intent;scheme=mailto;d.double=10.4;end",
                       nullptr, &intent);
    }
    {
        Intent intent;
        intent.setAction(Intent::ACTION_VIEW);
        intent.putExtra("string", "text");
        intent.putExtra("int", 1000);
        intent.putExtra("long", static_cast<int64_t>(1000));
        intent.putExtra("boolean", true);
        intent.putExtra("float", 10.4f);
        checkIntentUri(
                "intent:#Intent;S.string=text;i.int=1000;l.long=1000;B.boolean=true;f.float=10.4;end",
                nullptr, &intent);
    }
    // The SEL selectors are heap-allocated: ~Intent deletes its mSelector,
    // so a stack selector would be double-destroyed (stack unwinding first,
    // then the base's delete). The base intent owns and frees the heap one.
    {
        Intent base;
        base.setAction(Intent::ACTION_VIEW);
        base.setData(Uri::parse("mailto:foo"));
        Intent* selector = new Intent();
        selector->setAction("android.test.FOO");
        selector->setData(Uri::parse("foobar:"));
        checkIntentUri(
                "intent:foo#Intent;scheme=mailto;SEL;scheme=foobar;action=android.test.FOO;end",
                nullptr, makeSelector(&base, selector));
    }
    {
        Intent base;
        base.setAction(Intent::ACTION_VIEW);
        base.setData(Uri::parse("mailto:foo"));
        Intent* selector = new Intent();
        selector->setAction("android.test.FOO");
        selector->setPackage("com.myapp");
        checkIntentUri(
                "intent:foo#Intent;scheme=mailto;SEL;action=android.test.FOO;package=com.myapp;end",
                nullptr, makeSelector(&base, selector));
    }
    {
        Intent base;
        base.setAction(Intent::ACTION_VIEW);
        base.setData(Uri::parse("mailto:foo"));
        Intent* selector = new Intent();
        selector->setAction("android.test.FOO");
        selector->setComponent(ComponentName("com.exfoo", "com.argh.Bar"));
        checkIntentUri(
                "intent:foo#Intent;scheme=mailto;SEL;action=android.test.FOO;component=com.exfoo/com.argh.Bar;end",
                nullptr, makeSelector(&base, selector));
    }

    {
        Intent intent;
        intent.setAction("android.test.FOO");
        intent.setPackage("com.myapp");
        checkIntentUri("intent:#Intent;action=android.test.FOO;package=com.myapp;end",
                       "android-app://com.myapp#Intent;action=android.test.FOO;end", &intent);
    }
    {
        Intent intent;
        intent.setAction(Intent::ACTION_MAIN);
        intent.setPackage("com.myapp");
        checkIntentUri("intent:#Intent;action=android.intent.action.MAIN;package=com.myapp;end",
                       "android-app://com.myapp", &intent);
    }
    {
        Intent intent;
        intent.setAction(Intent::ACTION_VIEW);
        intent.setPackage("com.myapp");
        checkIntentUri("intent:#Intent;package=com.myapp;end",
                       "android-app://com.myapp#Intent;action=android.intent.action.VIEW;end",
                       &intent);
    }
    {
        Intent intent;
        intent.setAction(Intent::ACTION_VIEW);
        intent.addCategory("android.test.FOO");
        intent.setPackage("com.myapp");
        checkIntentUri(
                "intent:#Intent;category=android.test.FOO;package=com.myapp;end",
                "android-app://com.myapp#Intent;action=android.intent.action.VIEW;category=android.test.FOO;end",
                &intent);
    }
    {
        Intent intent;
        intent.setAction("android.test.FOO");
        intent.setFlags(0x20);
        intent.setPackage("com.myapp");
        checkIntentUri(
                "intent:#Intent;action=android.test.FOO;launchFlags=0x20;package=com.myapp;end",
                "android-app://com.myapp#Intent;action=android.test.FOO;launchFlags=0x20;end",
                &intent);
    }
    {
        Intent intent;
        intent.setAction(Intent::ACTION_VIEW);
        intent.setData(Uri::parse("http://www.example.com/blah"));
        intent.setPackage("com.myapp");
        checkIntentUri(
                "intent://www.example.com/blah#Intent;scheme=http;package=com.myapp;end",
                "android-app://com.myapp/http/www.example.com/blah", &intent);
    }
    {
        Intent intent;
        intent.setAction(Intent::ACTION_VIEW);
        intent.setData(Uri::parse("http://www.example.com/blah"));
        intent.setComponent(ComponentName("com.exfoo", "com.argh.Bar"));
        intent.setPackage("com.myapp");
        checkIntentUri(
                "intent://www.example.com/blah#Intent;scheme=http;package=com.myapp;component=com.exfoo/com.argh.Bar;end",
                "android-app://com.myapp/http/www.example.com/blah#Intent;component=com.exfoo/com.argh.Bar;end",
                &intent);
    }
    {
        Intent intent;
        intent.setAction(Intent::ACTION_VIEW);
        intent.setData(Uri::parse("http://www.example.com/blah#fragment"));
        intent.setPackage("com.myapp");
        checkIntentUri(
                "intent://www.example.com/blah#fragment#Intent;scheme=http;package=com.myapp;end",
                "android-app://com.myapp/http/www.example.com/blah#fragment", &intent);
    }
    {
        Intent intent;
        intent.setAction("android.test.FOO");
        intent.setData(Uri::parse("http://www.example.com/blah#fragment"));
        intent.setPackage("com.myapp");
        checkIntentUri(
                "intent://www.example.com/blah#fragment#Intent;scheme=http;action=android.test.FOO;package=com.myapp;end",
                "android-app://com.myapp/http/www.example.com/blah#fragment#Intent;action=android.test.FOO;end",
                &intent);
    }
    {
        // Duplicate of the plain http+package case in the CTS (kept verbatim).
        Intent intent;
        intent.setAction(Intent::ACTION_VIEW);
        intent.setData(Uri::parse("http://www.example.com/blah"));
        intent.setPackage("com.myapp");
        checkIntentUri(
                "intent://www.example.com/blah#Intent;scheme=http;package=com.myapp;end",
                "android-app://com.myapp/http/www.example.com/blah", &intent);
    }
    {
        Intent intent;
        intent.setAction(Intent::ACTION_VIEW);
        intent.setDataAndType(Uri::parse("mailto:"), "image/foo");
        intent.setPackage("com.myapp");
        checkIntentUri(
                "intent:#Intent;scheme=mailto;type=image/foo;package=com.myapp;end",
                "android-app://com.myapp/mailto#Intent;type=image/foo;end", &intent);
    }
    {
        Intent intent;
        intent.setAction(Intent::ACTION_VIEW);
        intent.putExtra("string", "text");
        intent.setData(Uri::parse("mailto:"));
        intent.setPackage("com.myapp");
        checkIntentUri(
                "intent:#Intent;scheme=mailto;package=com.myapp;S.string=text;end",
                "android-app://com.myapp/mailto#Intent;S.string=text;end", &intent);
    }
    {
        Intent intent;
        intent.setAction("android.test.FOO");
        intent.putExtra("string", "text");
        intent.setPackage("com.myapp");
        checkIntentUri(
                "intent:#Intent;action=android.test.FOO;package=com.myapp;S.string=text;end",
                "android-app://com.myapp#Intent;action=android.test.FOO;S.string=text;end",
                &intent);
    }
    {
        Intent intent;
        intent.setAction(Intent::ACTION_VIEW);
        intent.putExtra("int", 1000);
        intent.setData(Uri::parse("mailto:"));
        intent.setPackage("com.myapp");
        checkIntentUri(
                "intent:#Intent;scheme=mailto;package=com.myapp;i.int=1000;end",
                "android-app://com.myapp/mailto#Intent;i.int=1000;end", &intent);
    }
    {
        Intent intent;
        intent.setAction(Intent::ACTION_VIEW);
        intent.putExtra("long", static_cast<int64_t>(1000));
        intent.setData(Uri::parse("mailto:"));
        intent.setPackage("com.myapp");
        checkIntentUri(
                "intent:#Intent;scheme=mailto;package=com.myapp;l.long=1000;end",
                "android-app://com.myapp/mailto#Intent;l.long=1000;end", &intent);
    }
    {
        Intent intent;
        intent.setAction(Intent::ACTION_VIEW);
        intent.putExtra("boolean", true);
        intent.setData(Uri::parse("mailto:"));
        intent.setPackage("com.myapp");
        checkIntentUri(
                "intent:#Intent;scheme=mailto;package=com.myapp;B.boolean=true;end",
                "android-app://com.myapp/mailto#Intent;B.boolean=true;end", &intent);
    }
    {
        Intent intent;
        intent.setAction(Intent::ACTION_VIEW);
        intent.putExtra("float", 10.4f);
        intent.setData(Uri::parse("mailto:"));
        intent.setPackage("com.myapp");
        checkIntentUri(
                "intent:#Intent;scheme=mailto;package=com.myapp;f.float=10.4;end",
                "android-app://com.myapp/mailto#Intent;f.float=10.4;end", &intent);
    }
    {
        Intent intent;
        intent.setAction(Intent::ACTION_VIEW);
        intent.putExtra("double", static_cast<double>(10.4));
        intent.setData(Uri::parse("mailto:"));
        intent.setPackage("com.myapp");
        checkIntentUri(
                "intent:#Intent;scheme=mailto;package=com.myapp;d.double=10.4;end",
                "android-app://com.myapp/mailto#Intent;d.double=10.4;end", &intent);
    }
    {
        Intent intent;
        intent.setAction(Intent::ACTION_VIEW);
        intent.putExtra("string", "text");
        intent.putExtra("int", 1000);
        intent.putExtra("long", static_cast<int64_t>(1000));
        intent.putExtra("boolean", true);
        intent.putExtra("float", 10.4f);
        intent.setPackage("com.myapp");
        checkIntentUri(
                "intent:#Intent;package=com.myapp;S.string=text;i.int=1000;l.long=1000;B.boolean=true;f.float=10.4;end",
                "android-app://com.myapp#Intent;action=android.intent.action.VIEW;S.string=text;i.int=1000;l.long=1000;B.boolean=true;f.float=10.4;end",
                &intent);
    }
    {
        Intent intent;
        intent.setAction(Intent::ACTION_VIEW);
        intent.setData(Uri::parse("z39.50r://example.org/db?123"));
        checkIntentUri("intent://example.org/db?123#Intent;scheme=z39.50r;end",
                       nullptr, &intent);
    }
}

// IntentTest.java:1437 testMalformedUris
TEST_F(IntentCts2, testMalformedUris) {
    // Java: assertThrows(URISyntaxException.class, ...) — the port's
    // parseUri throws std::logic_error / std::invalid_argument from the
    // unterminated "#Intent;" fragment (intent.cc:196 unknown EXTRA type /
    // :236 std::stod on the empty tail value).
    Intent* parsed = nullptr;
    try {
        parsed = Intent::parseUri(
                "intent:#Intent;scheme=mailto;package=com.myapp;d.double=10.4", 0);
        delete parsed;
        FAIL() << "expected URISyntaxException (port: std::logic_error)";
    } catch (const std::exception&) {
        // expected
    }
    try {
        parsed = Intent::parseUri(
                "android-app://com.myapp/mailto#Intent;d.double=10.4", 0);
        delete parsed;
        FAIL() << "expected URISyntaxException (port: std::logic_error)";
    } catch (const std::exception&) {
        // expected
    }
}

// IntentTest.java:1623 testGetFloatArrayExtra
TEST_F(IntentCts2, testGetFloatArrayExtra) {
    std::vector<float> expected = {1.f, 2.f, 3.f};
    mIntent.putExtra(TEST_EXTRA_NAME, expected);
    EXPECT_EQ(expected, mIntent.getFloatArrayExtra(TEST_EXTRA_NAME));
}

// IntentTest.java:1630 testSetDataAndType
TEST_F(IntentCts2, testSetDataAndType) {
    mIntent.setDataAndType(TEST_URI(), TEST_TYPE);
    expectUriEquals(TEST_URI_STRING, mIntent.getData());
    EXPECT_EQ(TEST_TYPE, mIntent.getType());
}

// IntentTest.java:1637 testSetData
TEST_F(IntentCts2, testSetData) {
    Uri* first = TEST_URI();
    mIntent.setData(first);
    expectUriEquals(TEST_URI_STRING, mIntent.getData());
    // Java assertNull — getType returns "" when unset (intent.cc:926).
    EXPECT_EQ("", mIntent.getType());

    mIntent.setType(TEST_TYPE);
    // setType clears mData without freeing (intent.cc:1249) — the port has
    // no GC, so the orphaned Uri is deleted here.
    delete first;
    mIntent.setData(TEST_URI());
    expectUriEquals(TEST_URI_STRING, mIntent.getData());
    EXPECT_EQ("", mIntent.getType());
}

// IntentTest.java:1649 testSetType
TEST_F(IntentCts2, testSetType) {
    mIntent.setType(TEST_TYPE);
    EXPECT_EQ(TEST_TYPE, mIntent.getType());
    EXPECT_EQ(nullptr, mIntent.getData());

    Uri* data = TEST_URI();
    mIntent.setData(data);
    mIntent.setType(TEST_TYPE);
    // setType cleared mData (AOSP parity) — delete the orphaned Uri here.
    delete data;
    EXPECT_EQ(TEST_TYPE, mIntent.getType());
    EXPECT_EQ(nullptr, mIntent.getData());
}

// IntentTest.java:1661 testGetStringExtra
TEST_F(IntentCts2, testGetStringExtra) {
    const std::string expected = "testString";
    // Java assertNull — "" is CDROID's absent string.
    EXPECT_EQ("", mIntent.getStringExtra(TEST_EXTRA_NAME));
    mIntent.putExtra(TEST_EXTRA_NAME, expected);
    EXPECT_EQ(expected, mIntent.getStringExtra(TEST_EXTRA_NAME));
}

// IntentTest.java:1672 testFillIn_blank
TEST_F(IntentCts2, testFillIn_blank) {
    Intent sourceIntent;
    Intent destIntent;
    EXPECT_EQ(0, destIntent.fillIn(sourceIntent, Intent::FILL_IN_ACTION));
    EXPECT_EQ(0, destIntent.fillIn(sourceIntent, 0));
    // Java assertNull — "" is the port's unset action.
    EXPECT_EQ("", destIntent.getAction());
}

// IntentTest.java:1684 testFillIn_action
TEST_F(IntentCts2, testFillIn_action) {
    Intent sourceIntent;
    Intent destIntent;
    sourceIntent.setAction(TEST_ACTION);
    EXPECT_EQ(Intent::FILL_IN_ACTION, destIntent.fillIn(sourceIntent, 0));
    EXPECT_EQ(TEST_ACTION, destIntent.getAction());
}

// IntentTest.java:1697 testFillIn_actionSet
TEST_F(IntentCts2, testFillIn_actionSet) {
    Intent sourceIntent;
    Intent destIntent;
    sourceIntent.setAction("foo");
    destIntent.setAction(TEST_ACTION);
    EXPECT_EQ(0, destIntent.fillIn(sourceIntent, 0));
    EXPECT_EQ(TEST_ACTION, destIntent.getAction());
}

// IntentTest.java:1713 testFillIn_actionOverride
TEST_F(IntentCts2, testFillIn_actionOverride) {
    Intent sourceIntent;
    Intent destIntent;
    sourceIntent.setAction("foo");
    destIntent.setAction(TEST_ACTION);
    EXPECT_EQ(Intent::FILL_IN_ACTION, destIntent.fillIn(sourceIntent, Intent::FILL_IN_ACTION));
    EXPECT_EQ("foo", destIntent.getAction());
}

// IntentTest.java:1729 testFillIn_data
TEST_F(IntentCts2, testFillIn_data) {
    Intent sourceIntent;
    Intent destIntent;
    sourceIntent.setData(TEST_URI());
    EXPECT_EQ(Intent::FILL_IN_DATA, destIntent.fillIn(sourceIntent, 0));
    expectUriEquals(TEST_URI_STRING, destIntent.getData());
    // fillIn copies the mData POINTER (intent.cc:1612) — break the alias
    // before teardown so exactly one Intent deletes the Uri.
    sourceIntent.setData(nullptr);
}

// IntentTest.java:1741 testFillIn_dataSet
TEST_F(IntentCts2, testFillIn_dataSet) {
    Intent sourceIntent;
    Intent destIntent;
    sourceIntent.setData(TEST_URI());
    destIntent.setData(ANOTHER_TEST_URI());
    EXPECT_EQ(0, destIntent.fillIn(sourceIntent, 0));
    expectUriEquals(ANOTHER_TEST_URI_STRING, destIntent.getData());
}

// IntentTest.java:1754 testFillIn_dataOverride
TEST_F(IntentCts2, testFillIn_dataOverride) {
    Intent sourceIntent;
    Intent destIntent;
    sourceIntent.setData(TEST_URI());
    destIntent.setData(ANOTHER_TEST_URI());
    EXPECT_EQ(Intent::FILL_IN_DATA, destIntent.fillIn(sourceIntent, Intent::FILL_IN_DATA));
    expectUriEquals(TEST_URI_STRING, destIntent.getData());
    // Pointer-alias break (fillIn assigned source's Uri over dest's — the
    // displaced ANOTHER Uri leaked by the port; only the alias is broken
    // here). sourceIntent.setData(nullptr) drops its reference without
    // freeing, leaving destIntent the single owner.
    sourceIntent.setData(nullptr);
}

// IntentTest.java:1767 testFillIn_dataType
TEST_F(IntentCts2, testFillIn_dataType) {
    Intent sourceIntent;
    Intent destIntent;
    sourceIntent.setType(TEST_TYPE);
    EXPECT_EQ(Intent::FILL_IN_DATA, destIntent.fillIn(sourceIntent, 0));
    EXPECT_EQ(TEST_TYPE, destIntent.getType());
}

// IntentTest.java:1779 testFillIn_dataTypeSet
TEST_F(IntentCts2, testFillIn_dataTypeSet) {
    Intent sourceIntent;
    Intent destIntent;
    sourceIntent.setType(TEST_TYPE);
    destIntent.setType(ANOTHER_TEST_TYPE);
    EXPECT_EQ(0, destIntent.fillIn(sourceIntent, 0));
    EXPECT_EQ(ANOTHER_TEST_TYPE, destIntent.getType());
}

// IntentTest.java:1792 testFillIn_dataTypeOverride
TEST_F(IntentCts2, testFillIn_dataTypeOverride) {
    Intent sourceIntent;
    Intent destIntent;
    sourceIntent.setType(TEST_TYPE);
    destIntent.setType(ANOTHER_TEST_TYPE);
    EXPECT_EQ(Intent::FILL_IN_DATA, destIntent.fillIn(sourceIntent, Intent::FILL_IN_DATA));
    EXPECT_EQ(TEST_TYPE, destIntent.getType());
}

// IntentTest.java:1805 testFillIn_identifier
TEST_F(IntentCts2, testFillIn_identifier) {
    GTEST_SKIP() << "not portable: Intent.setIdentifier(@Nullable String"
                    " identifier) (android-36 Intent.java:10413),"
                    " getIdentifier() (Intent.java:9268) and FILL_IN_IDENTIFIER"
                    " (Intent.java:11584) are not ported";
}

// IntentTest.java:1817 testFillIn_identifierSet
TEST_F(IntentCts2, testFillIn_identifierSet) {
    GTEST_SKIP() << "not portable: Intent.setIdentifier/getIdentifier and"
                    " FILL_IN_IDENTIFIER (android-36 Intent.java:10413/:9268/:11584)"
                    " are not ported";
}

// IntentTest.java:1830 testFillIn_identifierOverride
TEST_F(IntentCts2, testFillIn_identifierOverride) {
    GTEST_SKIP() << "not portable: Intent.setIdentifier/getIdentifier and"
                    " FILL_IN_IDENTIFIER (android-36 Intent.java:10413/:9268/:11584)"
                    " are not ported";
}

// IntentTest.java:1845 testFillIn_componentNoCopy
TEST_F(IntentCts2, testFillIn_componentNoCopy) {
    Intent sourceIntent;
    Intent destIntent;
    sourceIntent.setComponent(mComponentName);
    EXPECT_EQ(0, destIntent.fillIn(sourceIntent, 0));
    // Java assertNull — the port's unset component is the default-constructed
    // ComponentName (empty pkg/cls).
    EXPECT_EQ(ComponentName(), destIntent.getComponent());
}

// IntentTest.java:1857 testFillIn_componentOverride
TEST_F(IntentCts2, testFillIn_componentOverride) {
    Intent sourceIntent;
    Intent destIntent;
    sourceIntent.setComponent(mComponentName);
    destIntent.setComponent(mAnotherComponentName);
    // LIVE RED x2: fillIn's component leg sits inside #if 0 (intent.cc:1645)
    // — FILL_IN_COMPONENT is never reported and the component never copied.
    EXPECT_EQ(Intent::FILL_IN_COMPONENT,
              destIntent.fillIn(sourceIntent, Intent::FILL_IN_COMPONENT));
    EXPECT_TRUE(mComponentName == destIntent.getComponent());
}

// IntentTest.java:1871 testFillIn_category
TEST_F(IntentCts2, testFillIn_category) {
    Intent sourceIntent;
    Intent destIntent;
    sourceIntent.addCategory(TEST_CATEGORY);
    sourceIntent.addCategory(ANOTHER_TEST_CATEGORY);
    EXPECT_EQ(Intent::FILL_IN_CATEGORIES, destIntent.fillIn(sourceIntent, 0));
    EXPECT_EQ(2u, destIntent.getCategories().size());
    EXPECT_TRUE(destIntent.getCategories().count(TEST_CATEGORY) > 0);
    EXPECT_TRUE(destIntent.getCategories().count(ANOTHER_TEST_CATEGORY) > 0);
}

// IntentTest.java:1887 testFillIn_categorySet
TEST_F(IntentCts2, testFillIn_categorySet) {
    Intent sourceIntent;
    Intent destIntent;
    sourceIntent.addCategory(TEST_CATEGORY);
    destIntent.addCategory(ANOTHER_TEST_CATEGORY);
    EXPECT_EQ(0, destIntent.fillIn(sourceIntent, 0));
    EXPECT_EQ(1u, destIntent.getCategories().size());
    EXPECT_TRUE(destIntent.getCategories().count(ANOTHER_TEST_CATEGORY) > 0);
    EXPECT_TRUE(destIntent.getCategories().count(TEST_CATEGORY) == 0);
}

// IntentTest.java:1904 testFillIn_categoryOverride
TEST_F(IntentCts2, testFillIn_categoryOverride) {
    Intent sourceIntent;
    Intent destIntent;
    sourceIntent.addCategory(TEST_CATEGORY);
    destIntent.addCategory(ANOTHER_TEST_CATEGORY);
    EXPECT_EQ(Intent::FILL_IN_CATEGORIES,
              destIntent.fillIn(sourceIntent, Intent::FILL_IN_CATEGORIES));
    EXPECT_EQ(1u, destIntent.getCategories().size());
    EXPECT_TRUE(destIntent.getCategories().count(ANOTHER_TEST_CATEGORY) == 0);
    EXPECT_TRUE(destIntent.getCategories().count(TEST_CATEGORY) > 0);
}

// IntentTest.java:1921 testFillIn_package
TEST_F(IntentCts2, testFillIn_package) {
    Intent sourceIntent;
    Intent destIntent;
    sourceIntent.setPackage(TEST_PACKAGE);
    EXPECT_EQ(Intent::FILL_IN_PACKAGE, destIntent.fillIn(sourceIntent, 0));
    EXPECT_EQ(TEST_PACKAGE, destIntent.getPackage());
}

// IntentTest.java:1933 testFillIn_packageSet
TEST_F(IntentCts2, testFillIn_packageSet) {
    Intent sourceIntent;
    Intent destIntent;
    sourceIntent.setPackage(TEST_PACKAGE);
    destIntent.setPackage(ANOTHER_TEST_PACKAGE);
    EXPECT_EQ(0, destIntent.fillIn(sourceIntent, 0));
    EXPECT_EQ(ANOTHER_TEST_PACKAGE, destIntent.getPackage());
}

// IntentTest.java:1946 testFillIn_packageOverride
TEST_F(IntentCts2, testFillIn_packageOverride) {
    Intent sourceIntent;
    Intent destIntent;
    sourceIntent.setPackage(TEST_PACKAGE);
    destIntent.setPackage(ANOTHER_TEST_PACKAGE);
    EXPECT_EQ(Intent::FILL_IN_PACKAGE,
              destIntent.fillIn(sourceIntent, Intent::FILL_IN_PACKAGE));
    EXPECT_EQ(TEST_PACKAGE, destIntent.getPackage());
}

// IntentTest.java:1959 testFillIn_extras
TEST_F(IntentCts2, testFillIn_extras) {
    Intent sourceIntent;
    Intent destIntent;
    Bundle bundle;
    bundle.putBoolean(TEST_EXTRA_NAME, true);
    sourceIntent.putExtras(&bundle);
    EXPECT_EQ(0, destIntent.fillIn(sourceIntent, 0));
    // LIVE RED (guarded): fillIn's extras copy sits inside #if 0
    // (intent.cc:1648-1684), so destIntent.getExtras() stays nullptr — the
    // Java dereference is guarded here so the case goes red, not SIGSEGV.
    // (putExtras(Bundle*) itself is also a no-op past allocation: putAll is
    // commented at intent.cc:1537 — sourceIntent.mExtras is empty too.)
    std::unique_ptr<Bundle> extras(destIntent.getExtras());
    ASSERT_NE(nullptr, extras) << "fillIn did not copy extras (framework gap)";
    EXPECT_TRUE(extras->getBoolean(TEST_EXTRA_NAME));
}

// IntentTest.java:1970 testGetExtras
TEST_F(IntentCts2, testGetExtras) {
    EXPECT_EQ(nullptr, mIntent.getExtras());
    const std::string expected = "testString";
    mIntent.putExtra(TEST_EXTRA_NAME, expected);
    // getExtras() returns a fresh CLONE per call (intent.cc:1123).
    std::unique_ptr<Bundle> extras(mIntent.getExtras());
    ASSERT_NE(nullptr, extras);
    EXPECT_EQ(expected, extras->getString(TEST_EXTRA_NAME));
}

// IntentTest.java:1979 testGetBooleanExtra
TEST_F(IntentCts2, testGetBooleanExtra) {
    EXPECT_FALSE(mIntent.getBooleanExtra(TEST_EXTRA_NAME, false));
    mIntent.putExtra(TEST_EXTRA_NAME, true);
    EXPECT_TRUE(mIntent.getBooleanExtra(TEST_EXTRA_NAME, false));
    mIntent.putExtra(TEST_EXTRA_NAME, false);
    EXPECT_FALSE(mIntent.getBooleanExtra(TEST_EXTRA_NAME, false));
}

// IntentTest.java:1988 testGetFloatExtra
TEST_F(IntentCts2, testGetFloatExtra) {
    const float expected = 2.f;
    EXPECT_NEAR(1.f, mIntent.getFloatExtra(TEST_EXTRA_NAME, 1.f), DELTA_FLOAT);
    mIntent.putExtra(TEST_EXTRA_NAME, expected);
    EXPECT_NEAR(expected, mIntent.getFloatExtra(TEST_EXTRA_NAME, 1.f), DELTA_FLOAT);
}

// IntentTest.java:1996 testGetShortArrayExtra
TEST_F(IntentCts2, testGetShortArrayExtra) {
    std::vector<int16_t> expected = {1, 2, 3};
    mIntent.putExtra(TEST_EXTRA_NAME, expected);
    EXPECT_EQ(expected, mIntent.getShortArrayExtra(TEST_EXTRA_NAME));
}

// IntentTest.java:2003 testGetStringArrayExtra
TEST_F(IntentCts2, testGetStringArrayExtra) {
    std::vector<std::string> expected = {"1d", "2d", "3d"};
    mIntent.putExtra(TEST_EXTRA_NAME, expected);
    EXPECT_EQ(expected, mIntent.getStringArrayExtra(TEST_EXTRA_NAME));
}

// IntentTest.java:2010 testGetCharSequenceArrayExtra
TEST_F(IntentCts2, testGetCharSequenceArrayExtra) {
    GTEST_SKIP() << "not portable: Intent.getCharSequenceArrayExtra(String"
                    " name) (android-36 Intent.java:9880) is not ported (the"
                    " CTS put leg uses putExtra(String, String[]), which IS"
                    " ported — the getter is the gap)";
}

// IntentTest.java:2017 testGetByteArrayExtra
TEST_F(IntentCts2, testGetByteArrayExtra) {
    // Java: TEST_ACTION.getBytes().
    std::vector<int8_t> expected;
    for (char c : TEST_ACTION) expected.push_back(static_cast<int8_t>(c));
    mIntent.putExtra(TEST_EXTRA_NAME, expected);
    EXPECT_EQ(expected, mIntent.getByteArrayExtra(TEST_EXTRA_NAME));
}

// IntentTest.java:2024 testHasFileDescriptors
TEST_F(IntentCts2, testHasFileDescriptors) {
    {
        // Java: Bundle bundle = mIntent.getExtras();
        //       assertEquals(bundle != null && bundle.hasFileDescriptors(),
        //                    mIntent.hasFileDescriptors());
        std::unique_ptr<Bundle> bundle(mIntent.getExtras());  // nullptr here
        EXPECT_EQ(bundle != nullptr, mIntent.hasFileDescriptors());
    }
    std::vector<int8_t> expected;
    for (char c : TEST_ACTION) expected.push_back(static_cast<int8_t>(c));
    mIntent.putExtra(TEST_EXTRA_NAME, expected);
    {
        std::unique_ptr<Bundle> bundle(mIntent.getExtras());
        // Bundle.hasFileDescriptors() (android-36 Bundle.java:3417) is not
        // ported and Intent::hasFileDescriptors is hard-wired false
        // (intent.cc:991-992); a byte[] extra never carries fds, so false is
        // the expected value on both sides of the Java comparison.
        EXPECT_FALSE(mIntent.hasFileDescriptors());
    }
}

// IntentTest.java:2034 testGetBooleanArrayExtra
TEST_F(IntentCts2, testGetBooleanArrayExtra) {
    std::vector<bool> expected = {true, true, false};
    mIntent.putExtra(TEST_EXTRA_NAME, expected);
    EXPECT_EQ(expected, mIntent.getBooleanArrayExtra(TEST_EXTRA_NAME));
}

// IntentTest.java:2041 testGetLongExtra
TEST_F(IntentCts2, testGetLongExtra) {
    const int64_t expected = 2;
    EXPECT_EQ(int64_t{1}, mIntent.getLongExtra(TEST_EXTRA_NAME, 1));
    mIntent.putExtra(TEST_EXTRA_NAME, expected);
    EXPECT_EQ(expected, mIntent.getLongExtra(TEST_EXTRA_NAME, 1));
}

// IntentTest.java:2049 testRemoveCategory
TEST_F(IntentCts2, testRemoveCategory) {
    // Java assertNull — getCategories never returns null in the port
    // (intent.cc:957); the empty set is the null face.
    EXPECT_TRUE(mIntent.getCategories().empty());
    mIntent.addCategory(TEST_CATEGORY);
    EXPECT_EQ(1u, mIntent.getCategories().size());
    EXPECT_EQ(TEST_CATEGORY, *mIntent.getCategories().begin());
    mIntent.removeCategory(TEST_CATEGORY);
    EXPECT_FALSE(mIntent.hasCategory(TEST_CATEGORY));
}

// IntentTest.java:2060 testFilterEquals
TEST_F(IntentCts2, testFilterEquals) {
    EXPECT_FALSE(mIntent.filterEquals(nullptr));

    Intent target;
    EXPECT_TRUE(mIntent.filterEquals(&target));

    target.setAction(TEST_ACTION);
    EXPECT_FALSE(mIntent.filterEquals(&target));
    mIntent.setAction(TEST_ACTION + "test");
    EXPECT_FALSE(mIntent.filterEquals(&target));
    mIntent.setAction("");  // Java setAction(null) — "" is the port's unset action
    EXPECT_FALSE(mIntent.filterEquals(&target));
    mIntent.setAction(TEST_ACTION);
    EXPECT_TRUE(mIntent.filterEquals(&target));

    // Data legs — the port's filterEquals POINTER-compares mData
    // (intent.cc:1726), matching AOSP's reference compare: the "true" leg
    // needs both intents holding the SAME Uri, so one Uri is shared
    // deliberately (alias broken below before either destructor runs).
    Uri* sharedTestUri = TEST_URI();
    target.setData(sharedTestUri);
    EXPECT_FALSE(mIntent.filterEquals(&target));
    Uri* myUri = Uri::parse("myURI");
    mIntent.setData(myUri);
    EXPECT_FALSE(mIntent.filterEquals(&target));
    mIntent.setData(nullptr);  // Java setData(null); drops the old pointer
    delete myUri;              // Java GC — explicit here
    EXPECT_FALSE(mIntent.filterEquals(&target));
    mIntent.setData(sharedTestUri);  // the same object target holds
    EXPECT_TRUE(mIntent.filterEquals(&target));

    target.setType(TEST_TYPE);
    EXPECT_FALSE(mIntent.filterEquals(&target));
    mIntent.setType(TEST_TYPE + "test");  // setType clears mData (AOSP parity)
    delete sharedTestUri;  // both intents dropped the shared Uri — free it here
    EXPECT_FALSE(mIntent.filterEquals(&target));
    mIntent.setType("");  // Java setType(null)
    EXPECT_FALSE(mIntent.filterEquals(&target));
    mIntent.setType(TEST_TYPE);
    EXPECT_TRUE(mIntent.filterEquals(&target));

    // Java continues: identifier legs (setIdentifier(TEST_IDENTIFIER),
    // setIdentifier(TEST_IDENTIFIER + "test"), setIdentifier(null)) —
    // setIdentifier/getIdentifier (android-36 Intent.java:10413/:9268) are
    // not ported; the three legs are dropped with that gap.

    target.setComponent(mComponentName);
    // LIVE RED: the port's filterEquals SKIPS the component compare
    // (commented at intent.cc:1729), so these three assertFalse legs see
    // "equal" intents.
    EXPECT_FALSE(mIntent.filterEquals(&target));
    // Java: new ComponentName(mContext, MockReceiver.class)
    mIntent.setComponent(ComponentName(TEST_PACKAGE, TEST_PACKAGE + ".MockReceiver"));
    EXPECT_FALSE(mIntent.filterEquals(&target));
    mIntent.setComponent(ComponentName());  // Java setComponent(null)
    EXPECT_FALSE(mIntent.filterEquals(&target));
    mIntent.setComponent(mComponentName);
    EXPECT_TRUE(mIntent.filterEquals(&target));

    target.addCategory(TEST_CATEGORY);
    EXPECT_FALSE(mIntent.filterEquals(&target));
    mIntent.addCategory(TEST_CATEGORY + "test");
    EXPECT_FALSE(mIntent.filterEquals(&target));
    mIntent.addCategory(TEST_CATEGORY);
    EXPECT_FALSE(mIntent.filterEquals(&target));
}

// IntentTest.java:2120 testPutExtras1
TEST_F(IntentCts2, testPutExtras1) {
    Intent intent;
    mIntent.putExtras(intent);
    // Java: assertEquals(intent.getExtras(), mIntent.getExtras()) — both
    // null (the port's putExtras leaves mExtras null when src has none).
    {
        std::unique_ptr<Bundle> a(intent.getExtras());
        std::unique_ptr<Bundle> b(mIntent.getExtras());
        EXPECT_EQ(a == nullptr, b == nullptr);
    }
    intent.putExtra("test2", true);
    mIntent.putExtras(intent);
    // Java: assertEquals(intent.getExtras().toString(), mIntent.getExtras()
    // .toString()) — Bundle.toString is not ported; compare through the
    // (single) key instead.
    std::unique_ptr<Bundle> a(intent.getExtras());
    std::unique_ptr<Bundle> b(mIntent.getExtras());
    ASSERT_NE(nullptr, a);
    ASSERT_NE(nullptr, b);
    EXPECT_EQ(a->size(), b->size());
    EXPECT_EQ(a->getBoolean("test2"), b->getBoolean("test2"));
}

// IntentTest.java:2130 testPutExtras2
TEST_F(IntentCts2, testPutExtras2) {
    Bundle bundle;
    mIntent.putExtras(&bundle);
    {
        std::unique_ptr<Bundle> extras(mIntent.getExtras());
        ASSERT_NE(nullptr, extras);
        EXPECT_EQ(0u, extras->size());
    }
    const std::string expected = "testString";
    bundle.putString(TEST_EXTRA_NAME, expected);
    mIntent.putExtras(&bundle);
    // LIVE RED x3: putExtras(Bundle*) allocates mExtras but the putAll copy
    // is commented out (intent.cc:1537) — the added key never lands.
    {
        std::unique_ptr<Bundle> extras(mIntent.getExtras());
        ASSERT_NE(nullptr, extras);
        EXPECT_EQ(1u, extras->size());
        EXPECT_EQ(expected, extras->getString(TEST_EXTRA_NAME));
    }
    mIntent.putExtra(TEST_EXTRA_NAME, &bundle);
    // LIVE RED: getBundleExtra stubbed to nullptr (intent.cc:1119).
    EXPECT_EQ(&bundle, mIntent.getBundleExtra(TEST_EXTRA_NAME));
}

// IntentTest.java:2144 testGetByteExtra
TEST_F(IntentCts2, testGetByteExtra) {
    const uint8_t expected = 1;  // Java: Byte.valueOf("1")
    mIntent.putExtra(TEST_EXTRA_NAME, static_cast<int8_t>(1));
    EXPECT_EQ(expected, mIntent.getByteExtra(TEST_EXTRA_NAME, 1));
}

// IntentTest.java:2151 testGetSerializableExtra
TEST_F(IntentCts2, testGetSerializableExtra) {
    GTEST_SKIP() << "not portable: Intent.putExtra(String name, Serializable"
                    " value) (android-36 Intent.java:10932) and"
                    " getSerializableExtra(String) (Intent.java:9679) are not"
                    " ported";
}

// IntentTest.java:2162 testGetSerializableExtraTypeSafe_withMismatchingType_returnsNull
TEST_F(IntentCts2, testGetSerializableExtraTypeSafe_withMismatchingType_returnsNull) {
    GTEST_SKIP() << "parcel-family standard skip: the case roundtrips through"
                    " Parcel.writeParcelable/readParcelable; also needs"
                    " getSerializableExtra(String name, Class<T> clazz)"
                    " (android-36 Intent.java:9694) — not ported";
}

// IntentTest.java:2170 testGetSerializableExtraTypeSafe_withMatchingType_returnsObject
TEST_F(IntentCts2, testGetSerializableExtraTypeSafe_withMatchingType_returnsObject) {
    GTEST_SKIP() << "parcel-family standard skip: the case roundtrips through"
                    " Parcel.writeParcelable/readParcelable; also needs"
                    " getSerializableExtra(String name, Class<T> clazz)"
                    " (android-36 Intent.java:9694) — not ported";
}

// IntentTest.java:2179 testGetSerializableExtraTypeSafe_withBaseType_returnsObject
TEST_F(IntentCts2, testGetSerializableExtraTypeSafe_withBaseType_returnsObject) {
    GTEST_SKIP() << "parcel-family standard skip: the case roundtrips through"
                    " Parcel.writeParcelable/readParcelable; also needs"
                    " getSerializableExtra(String name, Class<T> clazz)"
                    " (android-36 Intent.java:9694) — not ported";
}

// IntentTest.java:2187 testReplaceExtras
TEST_F(IntentCts2, testReplaceExtras) {
    Bundle extras;
    const std::string bundleKey = "testKey";
    const std::string bundleValue = "testValue";
    extras.putString(bundleKey, bundleValue);

    Intent* intent = &mIntent.replaceExtras(&extras);
    EXPECT_EQ(&mIntent, intent);  // Java assertSame(mIntent, intent)
    {
        std::unique_ptr<Bundle> got(mIntent.getExtras());
        ASSERT_NE(nullptr, got);
        EXPECT_EQ(bundleValue, got->getString(bundleKey));
    }

    Intent src;
    const std::string intentName = "srcName";
    const std::string intentValue = "srcValue";
    src.putExtra(intentName, intentValue);

    intent = &mIntent.replaceExtras(src);
    EXPECT_EQ(&mIntent, intent);
    {
        std::unique_ptr<Bundle> got(mIntent.getExtras());
        ASSERT_NE(nullptr, got);
        EXPECT_EQ(intentValue, got->getString(intentName));
    }
}

// IntentTest.java:2210 testNormalizeMimeType
TEST_F(IntentCts2, testNormalizeMimeType) {
    // Java: assertEquals(null, Intent.normalizeMimeType(null)) — the port
    // takes/returns std::string ("" for null).
    EXPECT_EQ("", Intent::normalizeMimeType(""));
    EXPECT_EQ("text/plain", Intent::normalizeMimeType("text/plain; charset=UTF-8"));
    // LIVE RED x2: the port only strips at ';' (intent.cc:2323) — AOSP also
    // does type.trim().toLowerCase(Locale.ROOT).
    EXPECT_EQ("text/x-vcard", Intent::normalizeMimeType("text/x-vCard"));
    EXPECT_EQ("foo/bar", Intent::normalizeMimeType("   foo/bar    "));
}

// IntentTest.java:2218 testIntegerEncoding
TEST_F(IntentCts2, testIntegerEncoding) {
    GTEST_SKIP() << "not portable: Intent.addExtendedFlags (android-36"
                    " Intent.java:11362) and getExtendedFlags (Intent.java:10017)"
                    " are not ported, and the URI legs need the"
                    " extendedLaunchFlags= encoding which toUriInner/parseUri"
                    " do not carry";
}

// IntentTest.java:2284 testRemoveLaunchSecurityProtection
TEST_F(IntentCts2, testRemoveLaunchSecurityProtection) {
    // Also gated by @RequiresFlagsEnabled(Flags.FLAG_PREVENT_INTENT_REDIRECT).
    GTEST_SKIP() << "not portable: Intent.removeLaunchSecurityProtection()"
                    " (android-36 Intent.java:12649), setCreatorToken"
                    " (Intent.java:12394), getCreatorToken (Intent.java:12384),"
                    " EXTENDED_FLAG_MISSING_CREATOR_OR_INVALID_TOKEN and"
                    " android.os.Binder are not ported";
}

} // namespace
