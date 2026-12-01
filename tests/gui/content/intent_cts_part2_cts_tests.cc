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
//    implements Parcelable, Cloneable"; src/gui/content/intent.h has no base).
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
// pre-disabled) — RESOLVED 2026-10-15/16 night: the whole map below was
// wired in the "Intent 18 red stubs" pass (bundle/char/parcelable put-get
// pairs, fillIn component/extras legs, filterEquals component+identifier,
// getIntentOld component/char legs, toUriInner full encoding, parseUri
// component/selector/key-decode legs, normalizeMimeType trim+lower) and
// every case now runs green. Kept as the historical gap ledger:
//  - testGetIntegerArrayListExtra / testPutIntegerArrayListExtra /
//    testGetStringArrayListExtra / testPutStringArrayListExtra:
//    getIntegerArrayListExtra/getStringArrayListExtra were stubbed to return
//    an empty list while the put side stored.
//  - testGetBundleExtra / testPutExtra23 / testPutExtras2: putExtra(String,
//    Bundle) stored nothing and getBundleExtra was stubbed to nullptr
//    (putExtras(Bundle) never putAll'd either).
//  - testPutExtra11/12, testGetParcelableExtra, testGetParcelableArrayExtra:
//    putExtra(String, Parcelable/Parcelable[]) stored nothing and both
//    getters were stubbed.
//  - testFillIn_componentOverride: fillIn's component leg sat inside #if 0 —
//    FILL_IN_COMPONENT was never returned/copied.
//  - testFillIn_extras: fillIn's extras copy also sat inside the #if 0 block
//    — guarded with ASSERT_NE so the case went red, not SIGSEGV.
//  - testFilterEquals: the port's filterEquals POINTER-compares mData
//    (AOSP reference-compares too — handled by sharing one Uri) but SKIPPED
//    the component compare — the three component assertFalse legs went red.
//  - testGetIntentOld: the component(pkg!cls) unflatten leg and the 'c'
//    (char) extra leg were commented out.
//  - testToURI / testUris: toUriInner wrote "action=;" / "type=;" without
//    values, the category loop body was commented, and the component +
//    extras blocks sat inside #if 0; parseUri mirrored with commented
//    component/scheme-selector/key legs and compare()-inverted booleans.
//  - testNormalizeMimeType: the port only stripped at ';' — no trim() and
//    no toLowerCase(), so the vCard and whitespace legs were red.
//  - testMalformedUris is expected GREEN: the port's parseUri throws
//    std::logic_error/std::invalid_argument from the unterminated
//    "#Intent;" fragment (intent.cc:196/236), matching the Java
//    URISyntaxException expectation.
#include <gtest/gtest.h>
#include <text/String.h>

#include <cstdint>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include <core/app.h>           // App::getInstance() — the concrete Context
#include <core/bundle.h>
#include <content/componentname.h>
#include <core/context.h>
#include <content/intent.h>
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
// not ported (content/componentname.h only has the full flattenToString); the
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
class TestSerializable : public Serializable {
public:
    std::string Name;
    bool operator==(const TestSerializable& o) const { return Name == o.Name; }
};

class TestParcelable : public Parcelable {
public:
    static constexpr const char* kParcelName =
            "android.content.cts.IntentTest$TestParcelable";

    explicit TestParcelable(int v) : value(v) { setParcelName(kParcelName); }
    explicit TestParcelable(Parcel& in) : value(in.readInt()) { setParcelName(kParcelName); }

    int describeContents() override { return 0; }
    void writeToParcel(Parcel& dest, int) override { dest.writeInt(value); }

    static TestParcelable* createFromParcel(Parcel& in) { return new TestParcelable(in); }

    bool operator==(const TestParcelable& other) const { return value == other.value; }

    const int value;
};

// TestParcelable's CREATOR (AOSP TestParcelable.CREATOR, IntentTest.java:2306)
// — the roundtrip cases dispatch through the name->factory registry.
REGISTER_PARCEL_CREATOR(TestParcelable, "android.content.cts.IntentTest$TestParcelable")

// AOSP roundtrip() (IntentTest.java:2293): write the intent through the
// CREATOR registry and read it back. The reconstruction — and every
// parcelable its extras carry — is CALLER-OWNED (the port's extras slots
// borrow, bundle.h): each case deletes what it reads out.
Intent* roundtrip(Intent& from) {
    Parcel* p = Parcel::obtain();
    p->writeParcelable(&from, 0);
    p->setDataPosition(0);
    Intent* back = dynamic_cast<Intent*>(p->readParcelable());
    p->recycle();
    return back;
}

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

// IntentTest.java testGetCharSequenceExtra. Opened.
TEST_F(IntentCts2, testGetCharSequenceExtra) {
    String expected(u"CharSequencetest");
    mIntent.putExtra(TEST_EXTRA_NAME, &expected);
    CharSequence* target = mIntent.getCharSequenceExtra(TEST_EXTRA_NAME);
    ASSERT_NE(nullptr, target);
    EXPECT_EQ(expected.toUTF16(), target->toUTF16());
}

// Registry route (AOSP CREATOR dispatch): writeParcelable writes the class
// name as the token, readParcelable resolves it through the name->factory
// registry and rebuilds via Intent::createFromParcel.
TEST_F(IntentCts2, testParcelCreatorRegistryRoundTrip) {
    mIntent.setAction(TEST_ACTION);
    mIntent.setType(TEST_TYPE);

    Parcel* parcel = Parcel::obtain();
    parcel->writeParcelable(&mIntent, 0);
    parcel->setDataPosition(0);

    Parcelable* raw = parcel->readParcelable();
    parcel->recycle();
    ASSERT_NE(nullptr, raw);
    Intent* target = dynamic_cast<Intent*>(raw);
    ASSERT_NE(nullptr, target);
    EXPECT_EQ(TEST_ACTION, target->getAction());
    EXPECT_EQ(TEST_TYPE, target->getType());
    delete target;
}

// IntentTest.java:181 testReadFromParcel. Opened: Intent carries the
// Parcelable base with the android-36 field order translated; the byte
// buffer rewinds for the round-trip.
TEST_F(IntentCts2, testReadFromParcel) {
    mIntent.setAction(TEST_ACTION);
    mIntent.setData(TEST_URI());
    mIntent.setType(TEST_TYPE);
    mIntent.setIdentifier(TEST_IDENTIFIER);
    mIntent.setFlags(0);
    mIntent.setComponent(ComponentName("com.android.cts.intent", "com.android.cts.intent.IntentTest"));
    mIntent.addCategory(TEST_CATEGORY);

    Parcel* parcel = Parcel::obtain();
    mIntent.writeToParcel(*parcel, 0);
    parcel->setDataPosition(0);

    Intent target;
    target.readFromParcel(*parcel);

    EXPECT_EQ(mIntent.getAction(), target.getAction());
    // AOSP setType CLEARS the data (and setData the type): after the CTS's
    // own set order the data is null on BOTH sides — assertEquals(null,null)
    // is the oracle. The Uri string comparison rides toURI() below.
    EXPECT_EQ(mIntent.getData(), target.getData());
    EXPECT_EQ(mIntent.getIdentifier(), target.getIdentifier());
    EXPECT_EQ(mIntent.getFlags(), target.getFlags());
    EXPECT_EQ(flattenToShortString(mIntent.getComponent()),
              flattenToShortString(target.getComponent()));
    EXPECT_EQ(1u, target.getCategories().size());
    EXPECT_EQ(TEST_CATEGORY, *target.getCategories().begin());
    parcel->recycle();
}

// IntentTest.java:204 testGetParcelableArrayListExtra. Opened: the
// vector-backed ArrayList faces landed (Intent is Parcelable now — the CTS
// stores Intents themselves).
TEST_F(IntentCts2, testGetParcelableArrayListExtra) {
    std::vector<Parcelable*> expected;
    Intent intent(TEST_ACTION);
    expected.push_back(&intent);

    mIntent.putParcelableArrayListExtra(TEST_EXTRA_NAME, expected);
    std::vector<Parcelable*> target = mIntent.getParcelableArrayListExtra(TEST_EXTRA_NAME);
    EXPECT_EQ(1u, target.size());
    ASSERT_EQ(1u, target.size());
    EXPECT_EQ(&intent, target[0]);
}

// IntentTest.java:217 testGetParcelableArrayListExtraTypeSafe_withMismatchingType_returnsNull
TEST_F(IntentCts2, testGetParcelableArrayListExtraTypeSafe_withMismatchingType_returnsNull) {
    TestParcelable element(0);
    mIntent.putParcelableArrayListExtra(TEST_EXTRA_NAME, {&element});
    Intent* r = roundtrip(mIntent);
    ASSERT_NE(nullptr, r);
    // typed as Intent: AOSP null (the port's empty vector)
    EXPECT_TRUE(r->getParcelableArrayListExtra<Intent>(TEST_EXTRA_NAME).empty());
    for (Parcelable* p : r->getParcelableArrayListExtra(TEST_EXTRA_NAME)) delete p;
    delete r;
}

// IntentTest.java:227 testGetParcelableArrayListExtraTypeSafe_withMatchingType_returnsObject
TEST_F(IntentCts2, testGetParcelableArrayListExtraTypeSafe_withMatchingType_returnsObject) {
    TestParcelable first(0), second(1);
    mIntent.putParcelableArrayListExtra(TEST_EXTRA_NAME, {&first, &second});
    Intent* r = roundtrip(mIntent);
    ASSERT_NE(nullptr, r);
    std::vector<TestParcelable*> target =
            r->getParcelableArrayListExtra<TestParcelable>(TEST_EXTRA_NAME);
    ASSERT_EQ(2u, target.size());
    EXPECT_EQ(first, *target[0]);
    EXPECT_EQ(second, *target[1]);
    for (Parcelable* p : target) delete p;
    delete r;
}

// IntentTest.java:239 testGetParcelableArrayListExtraTypeSafe_withBaseType_returnsObject
TEST_F(IntentCts2, testGetParcelableArrayListExtraTypeSafe_withBaseType_returnsObject) {
    TestParcelable first(0), second(1);
    mIntent.putParcelableArrayListExtra(TEST_EXTRA_NAME, {&first, &second});
    Intent* r = roundtrip(mIntent);
    ASSERT_NE(nullptr, r);
    std::vector<Parcelable*> target =
            r->getParcelableArrayListExtra<Parcelable>(TEST_EXTRA_NAME);
    ASSERT_EQ(2u, target.size());
    for (Parcelable* p : target) delete p;
    delete r;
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
    EXPECT_EQ(&expected, mIntent.getBundleExtra(TEST_EXTRA_NAME));
}

// IntentTest.java:341 testGetCharArrayExtra
TEST_F(IntentCts2, testGetCharArrayExtra) {
    // Java char[] — the port face is std::vector<char>.
    const std::vector<char> expected = { 'a', 'b', 'c' };
    mIntent.putExtra(TEST_EXTRA_NAME, expected);
    const std::vector<char> actual = mIntent.getCharArrayExtra(TEST_EXTRA_NAME);
    EXPECT_EQ(expected.size(), actual.size());
    EXPECT_EQ(expected[0], actual[0]);
    EXPECT_EQ(expected[1], actual[1]);
    EXPECT_EQ(expected[2], actual[2]);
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
                    " port (src/gui/content/intent.h:217); no ContentResolver"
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
    // Java assertNull — "" is the port's unset identifier.
    EXPECT_EQ("", mIntent.getIdentifier());
    mIntent.setIdentifier(TEST_IDENTIFIER);
    EXPECT_EQ(TEST_IDENTIFIER, mIntent.getIdentifier());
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
                    " (src/gui/content/intent.h:487, intent.cc:2205)";
}

// IntentTest.java:493 testSetClass
TEST_F(IntentCts2, testSetClass) {
    EXPECT_TRUE(mIntent.getComponent().isEmpty());
    // The App singleton is the test Context (testSetClassName1's precedent):
    // Java's mComponentName fixture is ComponentName(mContext,
    // MockActivity.class), so the expected component carries this context's
    // package. setClass takes the class NAME — C++ has no Class objects to
    // reflect (the CREATOR-registry convention).
    const std::string contextPackage = App::getInstance().getPackageName();
    mIntent.setClass(&App::getInstance(), TEST_ACTIVITY);
    EXPECT_TRUE(ComponentName(contextPackage, TEST_ACTIVITY) == mIntent.getComponent());
}

// IntentTest.java:501 testResolveTypeIfNeeded
TEST_F(IntentCts2, testResolveTypeIfNeeded) {
    GTEST_SKIP() << "not portable: Intent.resolveTypeIfNeeded(ContentResolver"
                    " resolver) (android-36 Intent.java:9250) is commented out"
                    " of the port (src/gui/content/intent.h:218); no"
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
    EXPECT_EQ('a', mIntent.getCharExtra(TEST_EXTRA_NAME, 'a'));
    const char expected = 'a';
    mIntent.putExtra(TEST_EXTRA_NAME, expected);
    EXPECT_EQ(expected, mIntent.getCharExtra(TEST_EXTRA_NAME, 'a'));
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

// IntentTest.java testPutExtra10. Opened: the CharSequence extra pair.
TEST_F(IntentCts2, testPutExtra10) {
    String expected(u"testString");
    EXPECT_EQ(nullptr, mIntent.getCharSequenceExtra(TEST_EXTRA_NAME));
    mIntent.putExtra(TEST_EXTRA_NAME, &expected);
    EXPECT_EQ(&expected, mIntent.getCharSequenceExtra(TEST_EXTRA_NAME));
}

// IntentTest.java:602 testPutExtra11 (Parcelable)
TEST_F(IntentCts2, testPutExtra11) {
    // Java stores new Intent(TEST_ACTION); the port's Intent is not
    // Parcelable, so the suite's own TestParcelable stands in.
    TestParcelable expected(42);
    mIntent.putExtra(TEST_EXTRA_NAME, &expected);
    // Java assertEquals(expected, getParcelableExtra(...)).
    EXPECT_EQ(static_cast<Parcelable*>(&expected), mIntent.getParcelableExtra(TEST_EXTRA_NAME));
}

// IntentTest.java:609 testPutExtra12 (Parcelable[])
TEST_F(IntentCts2, testPutExtra12) {
    // Java: { new Intent(TEST_ACTION), new Intent(mContext, MockActivity.class) }.
    TestParcelable first(0), second(1);
    std::vector<Parcelable*> expected = {&first, &second};
    mIntent.putExtra(TEST_EXTRA_NAME, expected);
    EXPECT_EQ(expected, mIntent.getParcelableArrayExtra(TEST_EXTRA_NAME));
}

// IntentTest.java testPutExtra13. Opened: the Serializable extra pair.
TEST_F(IntentCts2, testPutExtra13) {
    TestSerializable expected;
    expected.Name = "testName";
    mIntent.putExtra(TEST_EXTRA_NAME, &expected);
    TestSerializable* target =
            dynamic_cast<TestSerializable*>(mIntent.getSerializableExtra(TEST_EXTRA_NAME));
    ASSERT_NE(nullptr, target);
    EXPECT_TRUE(expected == *target);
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
    const std::vector<char> expected = { '1', '2', '3' };
    mIntent.putExtra(TEST_EXTRA_NAME, expected);
    EXPECT_EQ(expected, mIntent.getCharArrayExtra(TEST_EXTRA_NAME));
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
    EXPECT_EQ(&expected, mIntent.getBundleExtra(TEST_EXTRA_NAME));
}

// IntentTest.java:698 testPutExtra24 (IBinder)
TEST_F(IntentCts2, testPutExtra24) {
    GTEST_SKIP() << "not portable: Intent.putExtra(String name, IBinder value)"
                    " (android-36 Intent.java:11213), getIBinderExtra(String)"
                    " (Intent.java:9913) and android.os.Binder are not ported";
}

// IntentTest.java testPutParcelableArrayListExtra. Opened: the CTS's
// putExtra(String, ArrayList<Intent>) rides the vector<Parcelable*> overload.
TEST_F(IntentCts2, testPutParcelableArrayListExtra) {
    Intent intent(TEST_ACTION);
    std::vector<Parcelable*> expected{&intent};
    mIntent.putExtra(TEST_EXTRA_NAME, expected);
    std::vector<Parcelable*> target = mIntent.getParcelableArrayListExtra(TEST_EXTRA_NAME);
    ASSERT_EQ(1u, target.size());
    EXPECT_EQ(&intent, target[0]);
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
    // port at src/gui/content/intent.h:234); kept as an empty case so the CTS
    // case count lines up.
}

// IntentTest.java:734 testGetStringArrayListExtra
TEST_F(IntentCts2, testGetStringArrayListExtra) {
    std::vector<std::string> expected = {"testString"};
    mIntent.putStringArrayListExtra(TEST_EXTRA_NAME, expected);
    EXPECT_EQ(expected, mIntent.getStringArrayListExtra(TEST_EXTRA_NAME));
}

// IntentTest.java testGetCharSequenceArrayListExtra. Opened.
TEST_F(IntentCts2, testGetCharSequenceArrayListExtra) {
    String element(u"testCharSequence");
    std::vector<CharSequence*> expected{&element};
    mIntent.putCharSequenceArrayListExtra(TEST_EXTRA_NAME, expected);
    std::vector<CharSequence*> target = mIntent.getCharSequenceArrayListExtra(TEST_EXTRA_NAME);
    ASSERT_EQ(1u, target.size());
    EXPECT_EQ(&element, target[0]);
}

// IntentTest.java:751 testResolveActivityInfo
TEST_F(IntentCts2, testResolveActivityInfo) {
    GTEST_SKIP() << "not portable: Intent.resolveActivityInfo(PackageManager,"
                    " int) (android-36 Intent.java:10145) is not ported"
                    " (commented at src/gui/content/intent.h:311); also needs"
                    " PackageManager + ActivityInfo.targetActivity";
}

// IntentTest.java:764 testGetParcelableExtra
TEST_F(IntentCts2, testGetParcelableExtra) {
    // Java stores new Intent(TEST_ACTION); TestParcelable stands in (the
    // port's Intent is not Parcelable).
    TestParcelable expected(42);
    mIntent.putExtra(TEST_EXTRA_NAME, &expected);
    EXPECT_EQ(static_cast<Parcelable*>(&expected), mIntent.getParcelableExtra(TEST_EXTRA_NAME));
}

// IntentTest.java:771 testGetParcelableExtraTypeSafe_withMismatchingType_returnsNull
TEST_F(IntentCts2, testGetParcelableExtraTypeSafe_withMismatchingType_returnsNull) {
    TestParcelable extra(42);
    mIntent.putExtra(TEST_EXTRA_NAME, &extra);
    EXPECT_EQ(nullptr, mIntent.getParcelableExtra<Intent>(TEST_EXTRA_NAME));
}

// IntentTest.java:777 testGetParcelableExtraTypeSafe_withMatchingType_returnsObject
TEST_F(IntentCts2, testGetParcelableExtraTypeSafe_withMatchingType_returnsObject) {
    TestParcelable original(42);
    mIntent.putExtra(TEST_EXTRA_NAME, &original);
    TestParcelable* target = mIntent.getParcelableExtra<TestParcelable>(TEST_EXTRA_NAME);
    ASSERT_NE(nullptr, target);
    EXPECT_EQ(original, *target);
}

// IntentTest.java:784 testGetParcelableExtraTypeSafe_withBaseType_returnsObject
TEST_F(IntentCts2, testGetParcelableExtraTypeSafe_withBaseType_returnsObject) {
    TestParcelable original(42);
    mIntent.putExtra(TEST_EXTRA_NAME, &original);
    Parcelable* target = mIntent.getParcelableExtra<Parcelable>(TEST_EXTRA_NAME);
    ASSERT_NE(nullptr, target);
    EXPECT_EQ(original, *dynamic_cast<TestParcelable*>(target));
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
    EXPECT_TRUE(mComponentName == intent->getComponent());
    ASSERT_FALSE(intent->getCategories().empty());
    EXPECT_EQ("test", *intent->getCategories().begin());
    EXPECT_EQ("mtype", intent->getType());
    // launchFlags(5) with IMMUTABLE_FLAGS stripped -> 4 (intent.cc:341).
    EXPECT_EQ(4, intent->getFlags());
    EXPECT_EQ("testString", intent->getStringExtra("test"));
    EXPECT_TRUE(intent->getBooleanExtra("testboolean", false));
    EXPECT_EQ(1, intent->getByteExtra("testbyte", 2));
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
    EXPECT_EQ(expected, mIntent.getParcelableArrayExtra(TEST_EXTRA_NAME));
}

// IntentTest.java:948 testGetParcelableArrayExtraTypeSafe_withMismatchingType_returnsNull
TEST_F(IntentCts2, testGetParcelableArrayExtraTypeSafe_withMismatchingType_returnsNull) {
    TestParcelable original(42);
    mIntent.putExtra(TEST_EXTRA_NAME, std::vector<Parcelable*>{&original});
    Intent* r = roundtrip(mIntent);
    ASSERT_NE(nullptr, r);
    EXPECT_TRUE(r->getParcelableArrayExtra<Intent>(TEST_EXTRA_NAME).empty());
    for (Parcelable* p : r->getParcelableArrayExtra(TEST_EXTRA_NAME)) delete p;
    delete r;
}

// IntentTest.java:956 testGetParcelableArrayExtraTypeSafe_withMatchingType_returnsObject
TEST_F(IntentCts2, testGetParcelableArrayExtraTypeSafe_withMatchingType_returnsObject) {
    TestParcelable first(0), second(1);
    mIntent.putExtra(TEST_EXTRA_NAME, std::vector<Parcelable*>{&first, &second});
    Intent* r = roundtrip(mIntent);
    ASSERT_NE(nullptr, r);
    std::vector<TestParcelable*> target =
            r->getParcelableArrayExtra<TestParcelable>(TEST_EXTRA_NAME);
    ASSERT_EQ(2u, target.size());
    EXPECT_EQ(first, *target[0]);
    EXPECT_EQ(second, *target[1]);
    for (Parcelable* p : target) delete p;
    delete r;
}

// IntentTest.java:966 testGetParcelableArrayExtraTypeSafe_withBaseType_returnsObject
TEST_F(IntentCts2, testGetParcelableArrayExtraTypeSafe_withBaseType_returnsObject) {
    TestParcelable first(0), second(1);
    mIntent.putExtra(TEST_EXTRA_NAME, std::vector<Parcelable*>{&first, &second});
    Intent* r = roundtrip(mIntent);
    ASSERT_NE(nullptr, r);
    std::vector<Parcelable*> target =
            r->getParcelableArrayExtra<Parcelable>(TEST_EXTRA_NAME);
    ASSERT_EQ(2u, target.size());
    for (Parcelable* p : target) delete p;
    delete r;
}

// IntentTest.java:976 testResolveActivityEmpty
TEST_F(IntentCts2, testResolveActivityEmpty) {
    GTEST_SKIP() << "not portable: Intent.resolveActivity(PackageManager)"
                    " (android-36 Intent.java:10113) is not ported (commented"
                    " at src/gui/content/intent.h:310); no PackageManager exists";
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
    EXPECT_EQ('a', mIntent.getCharExtra(TEST_EXTRA_NAME, 'a'));
    const char expected = 'b';
    mIntent.putExtra(TEST_EXTRA_NAME, expected);
    EXPECT_EQ(expected, mIntent.getCharExtra(TEST_EXTRA_NAME, 'a'));
}

// IntentTest.java:1039 testGetIntent
TEST_F(IntentCts2, testGetIntent) {
    // Intent.getIntent(uri) is the deprecated parseUri(uri, 0) wrapper.
    std::unique_ptr<Intent> intent(Intent::getIntent("test#"));
    EXPECT_EQ(Intent::ACTION_VIEW, intent->getAction());

    // Java expects URISyntaxException; the port throws std::logic_error
    // (unknown EXTRA type "K." / launchFlags decode) from the same legs.
    const std::string badUri = "#Intent;action=android.content.IntentTest_test;"
            "category=testCategory;type=testtype;identifier=testident;launchFlags=0x1;"
            "component=com.android/.app.MockActivity;K.testExtraName=1;end";
    Intent* bad = nullptr;
    try {
        bad = Intent::getIntent(badUri);
        FAIL() << "should throw URISyntaxException.";
    } catch (const std::exception&) {
        // expected
    }
    delete bad;

    // The round-trip tail (IntentTest.java:1053-1140): progressive
    // toURI()/getIntent() legs over one intent (ported in full — review 3c
    // M5; the earlier revival carried only the head).
    Intent src;
    std::string uri = src.toURI();
    std::unique_ptr<Intent> target(Intent::getIntent(uri));
    EXPECT_EQ(Intent::ACTION_VIEW, target->getAction());

    src.setAction(TEST_ACTION);
    uri = src.toURI();
    target.reset(Intent::getIntent(uri));
    EXPECT_EQ(TEST_ACTION, target->getAction());

    // setData OWNS the Uri now (setDataInternal): setType below frees it
    // at the drop moment — no manual custody delete anymore.
    Uri* dataUri = TEST_URI();
    src.setData(dataUri);
    uri = src.toURI();
    target.reset(Intent::getIntent(uri));
    expectUriEquals(TEST_URI_STRING, target->getData());

    src.setComponent(mComponentName);
    uri = src.toURI();
    target.reset(Intent::getIntent(uri));
    EXPECT_TRUE(mComponentName == target->getComponent());

    src.addCategory(TEST_CATEGORY);
    uri = src.toURI();
    target.reset(Intent::getIntent(uri));
    ASSERT_EQ(1u, target->getCategories().size());
    EXPECT_EQ(TEST_CATEGORY, *target->getCategories().begin());

    src.setType(TEST_TYPE);  // frees dataUri (setDataInternal owns it)
    uri = src.toURI();
    target.reset(Intent::getIntent(uri));
    EXPECT_EQ(TEST_TYPE, target->getType());

    src.setIdentifier(TEST_IDENTIFIER);
    uri = src.toURI();
    target.reset(Intent::getIntent(uri));
    EXPECT_EQ(TEST_IDENTIFIER, target->getIdentifier());

    src.setFlags(Intent::FLAG_ACTIVITY_NEW_DOCUMENT
            | Intent::FLAG_GRANT_WRITE_URI_PERMISSION | Intent::FLAG_GRANT_READ_URI_PERMISSION
            | Intent::FLAG_GRANT_PREFIX_URI_PERMISSION
            | Intent::FLAG_GRANT_PERSISTABLE_URI_PERMISSION);
    uri = src.toURI();
    target.reset(Intent::getIntent(uri));
    // The IMMUTABLE_FLAGS are stripped on parse (URI_ALLOW_UNSAFE unset).
    EXPECT_EQ(Intent::FLAG_ACTIVITY_NEW_DOCUMENT, target->getFlags());

    const std::string stringValue = "testString";
    src.putExtra(TEST_EXTRA_NAME, stringValue);
    uri = src.toURI();
    target.reset(Intent::getIntent(uri));
    EXPECT_EQ(stringValue, target->getStringExtra(TEST_EXTRA_NAME));

    src.putExtra(TEST_EXTRA_NAME, true);
    uri = src.toURI();
    target.reset(Intent::getIntent(uri));
    EXPECT_TRUE(target->getBooleanExtra(TEST_EXTRA_NAME, false));

    src.putExtra(TEST_EXTRA_NAME, static_cast<int8_t>(1));
    uri = src.toURI();
    target.reset(Intent::getIntent(uri));
    EXPECT_EQ(1, target->getByteExtra(TEST_EXTRA_NAME, 2));

    src.putExtra(TEST_EXTRA_NAME, 'a');
    uri = src.toURI();
    target.reset(Intent::getIntent(uri));
    EXPECT_EQ('a', target->getCharExtra(TEST_EXTRA_NAME, 'b'));

    src.putExtra(TEST_EXTRA_NAME, 1.0);
    uri = src.toURI();
    target.reset(Intent::getIntent(uri));
    EXPECT_NEAR(1.0, target->getDoubleExtra(TEST_EXTRA_NAME, 2.0), DELTA_DOUBLE);

    src.putExtra(TEST_EXTRA_NAME, 1);
    uri = src.toURI();
    target.reset(Intent::getIntent(uri));
    EXPECT_EQ(1, target->getIntExtra(TEST_EXTRA_NAME, 2));

    src.putExtra(TEST_EXTRA_NAME, int64_t{1});
    uri = src.toURI();
    target.reset(Intent::getIntent(uri));
    EXPECT_EQ(int64_t{1}, target->getLongExtra(TEST_EXTRA_NAME, 2));

    src.putExtra(TEST_EXTRA_NAME, static_cast<int16_t>(1));
    uri = src.toURI();
    target.reset(Intent::getIntent(uri));
    EXPECT_EQ(static_cast<int16_t>(1), target->getShortExtra(TEST_EXTRA_NAME, 2));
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

    // setType below drops the Uri WITHOUT freeing (the port's documented
    // drop face — see the file header); hold the pointer and free it there.
    Uri* dataUri = TEST_URI();
    mIntent.setData(dataUri);
    EXPECT_NE(std::string::npos, mIntent.toURI().find(TEST_URI_STRING));

    mIntent.setAction(TEST_ACTION);
    EXPECT_NE(std::string::npos, mIntent.toURI().find("action=" + TEST_ACTION));

    mIntent.addCategory(TEST_CATEGORY);
    EXPECT_NE(std::string::npos, mIntent.toURI().find("category="));

    mIntent.setType(TEST_TYPE);  // frees dataUri (setDataInternal owns it)
    EXPECT_NE(std::string::npos, mIntent.toURI().find("type=" + TEST_TYPE));

    mIntent.setIdentifier(TEST_IDENTIFIER);
    EXPECT_NE(std::string::npos, mIntent.toURI().find("identifier=" + TEST_IDENTIFIER));

    mIntent.setFlags(1);
    // Java: assertFalse(indexOf("launchFlags=" + Integer.toHexString(1)) != -1)
    // — the port writes "launchFlags=0x1" (0x-prefixed hex, intent.cc:2086),
    // so the decimal-keyed probe still misses.
    EXPECT_EQ(std::string::npos, mIntent.toURI().find("launchFlags=1"));

    mIntent.setComponent(mComponentName);
    EXPECT_NE(std::string::npos,
              mIntent.toURI().find("component=" + flattenToShortString(mComponentName)));

    const std::string stringValue = "testString";
    mIntent.putExtra(TEST_EXTRA_NAME, stringValue);
    EXPECT_NE(std::string::npos,
              mIntent.toURI().find(extraEntryString("S", TEST_EXTRA_NAME, stringValue)));

    mIntent.putExtra(TEST_EXTRA_NAME, true);
    EXPECT_NE(std::string::npos,
              mIntent.toURI().find(extraEntryString("B", TEST_EXTRA_NAME, "true")));

    const uint8_t b = 1;  // Java: byte b = 1; value.toString() == "1"
    mIntent.putExtra(TEST_EXTRA_NAME, static_cast<int8_t>(b));
    EXPECT_NE(std::string::npos,
              mIntent.toURI().find(extraEntryString("b", TEST_EXTRA_NAME, "1")));

    const char testChar = 'a';  // Java Character.toString('a') == "a"
    mIntent.putExtra(TEST_EXTRA_NAME, testChar);
    EXPECT_NE(std::string::npos,
              mIntent.toURI().find(extraEntryString("c", TEST_EXTRA_NAME, "a")));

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
    // Java: Objects.equals(expected.getIdentifier(), actual.getIdentifier()).
    if (expected->getIdentifier() != actual->getIdentifier()) {
        return false;
    }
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
    // Port-note leg: a selector dropped because the base carries a package
    // (AOSP discards it — GC; the port frees it). The selector never
    // surfaces; the package survives. Leak regression lock (reviewer 3c).
    {
        std::unique_ptr<Intent> parsed(Intent::parseUri(
                "intent:#Intent;package=x;SEL;action=y;end", 0));
        ASSERT_NE(nullptr, parsed);
        EXPECT_EQ("x", parsed->getPackage());
        EXPECT_EQ(nullptr, parsed->getSelector());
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
    // Port-note leg (beyond the CTS pair): a short android-app data part
    // after an attached SEL selector — the selector is already owned by the
    // base intent when the data section's charAt(12) ⇔ data.at(12) throws
    // (Java: IndexOutOfBounds wrapped into URISyntaxException). Regression
    // lock for the ParseGuard double-free (reviewer 3c).
    try {
        parsed = Intent::parseUri(
                "android-app:#Intent;SEL;scheme=x;end", 0);
        delete parsed;
        FAIL() << "expected URISyntaxException (port: std::out_of_range)";
    } catch (const std::exception&) {
        // expected
    }
    // Port-note leg: an unterminated entry (no ';' before "end"/EOF) —
    // android-36 throws URISyntaxException "uri end not found"; the port
    // used to wrap i back to 0 and rescan forever (review 3c M1).
    try {
        parsed = Intent::parseUri("intent:#Intent;action=9", 0);
        delete parsed;
        FAIL() << "expected URISyntaxException (port: uri end not found)";
    } catch (const std::exception&) {
        // expected
    }
    // Port-note leg: old-format categories without a closing ')' — the
    // categories loop's int comparison must simply skip (the size_t/int
    // mix used to promote -1 to SIZE_MAX and spin forever; review 3c M2).
    parsed = Intent::getIntentOld("data#categories(x");
    ASSERT_NE(nullptr, parsed);
    EXPECT_EQ(Intent::ACTION_VIEW, parsed->getAction());
    delete parsed;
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

    mIntent.setType(TEST_TYPE);  // frees `first` (setDataInternal owns it)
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
    mIntent.setType(TEST_TYPE);  // frees data (setDataInternal owns it)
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
    // fillIn deep-copies the Uri (single-owner port model): each intent
    // owns its own after the fill; no alias to break.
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
    // fillIn deep-copies the Uri (single-owner port model — the raw alias
    // both leaked the displaced ANOTHER Uri and double-owned source's), so
    // each intent owns its own after the fill; no alias to break anymore.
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
    Intent sourceIntent;
    Intent destIntent;
    sourceIntent.setIdentifier(TEST_IDENTIFIER);
    EXPECT_EQ(Intent::FILL_IN_IDENTIFIER, destIntent.fillIn(sourceIntent, 0));
    EXPECT_EQ(TEST_IDENTIFIER, destIntent.getIdentifier());
}

// IntentTest.java:1817 testFillIn_identifierSet
TEST_F(IntentCts2, testFillIn_identifierSet) {
    Intent sourceIntent;
    Intent destIntent;
    sourceIntent.setIdentifier(TEST_IDENTIFIER);
    destIntent.setIdentifier(ANOTHER_TEST_IDENTIFIER);
    EXPECT_EQ(0, destIntent.fillIn(sourceIntent, 0));
    EXPECT_EQ(ANOTHER_TEST_IDENTIFIER, destIntent.getIdentifier());
}

// IntentTest.java:1830 testFillIn_identifierOverride
TEST_F(IntentCts2, testFillIn_identifierOverride) {
    Intent sourceIntent;
    Intent destIntent;
    sourceIntent.setIdentifier(TEST_IDENTIFIER);
    destIntent.setIdentifier(TEST_IDENTIFIER);
    EXPECT_EQ(Intent::FILL_IN_IDENTIFIER,
              destIntent.fillIn(sourceIntent, Intent::FILL_IN_IDENTIFIER));
    EXPECT_EQ(TEST_IDENTIFIER, destIntent.getIdentifier());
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

// IntentTest.java testGetCharSequenceArrayExtra. Opened (string-array slot:
// CharSequence[] vs String[] is a toString equivalence in the oracle).
TEST_F(IntentCts2, testGetCharSequenceArrayExtra) {
    mIntent.putExtra(TEST_EXTRA_NAME, std::vector<std::string>{"1d", "2d", "3d"});
    std::vector<std::string> target = mIntent.getCharSequenceArrayExtra(TEST_EXTRA_NAME);
    ASSERT_EQ(3u, target.size());
    EXPECT_EQ("1d", target[0]);
    EXPECT_EQ("2d", target[1]);
    EXPECT_EQ("3d", target[2]);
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

    // Data legs — filterEquals VALUE-compares Uris (Objects.equals, the 3c-m7
    // fix), so each intent owns its own Uri; no shared-object choreography.
    target.setData(TEST_URI());
    EXPECT_FALSE(mIntent.filterEquals(&target));
    mIntent.setData(Uri::parse("myURI"));
    EXPECT_FALSE(mIntent.filterEquals(&target));
    mIntent.setData(nullptr);  // frees "myURI" (setDataInternal owns it)
    EXPECT_FALSE(mIntent.filterEquals(&target));
    mIntent.setData(TEST_URI());  // same VALUE as target's
    EXPECT_TRUE(mIntent.filterEquals(&target));

    target.setType(TEST_TYPE);
    EXPECT_FALSE(mIntent.filterEquals(&target));
    mIntent.setType(TEST_TYPE + "test");  // frees the Uri (setDataInternal)
    EXPECT_FALSE(mIntent.filterEquals(&target));
    mIntent.setType("");  // Java setType(null)
    EXPECT_FALSE(mIntent.filterEquals(&target));
    mIntent.setType(TEST_TYPE);
    EXPECT_TRUE(mIntent.filterEquals(&target));

    target.setIdentifier(TEST_IDENTIFIER);
    EXPECT_FALSE(mIntent.filterEquals(&target));
    mIntent.setIdentifier(TEST_IDENTIFIER + "test");
    EXPECT_FALSE(mIntent.filterEquals(&target));
    mIntent.setIdentifier("");  // Java setIdentifier(null)
    EXPECT_FALSE(mIntent.filterEquals(&target));
    mIntent.setIdentifier(TEST_IDENTIFIER);
    EXPECT_TRUE(mIntent.filterEquals(&target));

    target.setComponent(mComponentName);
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
    {
        std::unique_ptr<Bundle> extras(mIntent.getExtras());
        ASSERT_NE(nullptr, extras);
        EXPECT_EQ(1u, extras->size());
        EXPECT_EQ(expected, extras->getString(TEST_EXTRA_NAME));
    }
    mIntent.putExtra(TEST_EXTRA_NAME, &bundle);
    EXPECT_EQ(&bundle, mIntent.getBundleExtra(TEST_EXTRA_NAME));
}

// IntentTest.java:2144 testGetByteExtra
TEST_F(IntentCts2, testGetByteExtra) {
    const uint8_t expected = 1;  // Java: Byte.valueOf("1")
    mIntent.putExtra(TEST_EXTRA_NAME, static_cast<int8_t>(1));
    EXPECT_EQ(expected, mIntent.getByteExtra(TEST_EXTRA_NAME, 1));
}

// IntentTest.java testGetSerializableExtra. Opened.
TEST_F(IntentCts2, testGetSerializableExtra) {
    TestSerializable expected;
    expected.Name = "testName";
    mIntent.putExtra(TEST_EXTRA_NAME, &expected);
    TestSerializable* target =
            dynamic_cast<TestSerializable*>(mIntent.getSerializableExtra(TEST_EXTRA_NAME));
    ASSERT_NE(nullptr, target);
    EXPECT_EQ("testName", target->Name);
}

// IntentTest.java:2162 testGetSerializableExtraTypeSafe_withMismatchingType_returnsNull
TEST_F(IntentCts2, testGetSerializableExtraTypeSafe_withMismatchingType_returnsNull) {
    GTEST_SKIP() << "the parcel roundtrip leg is live now (Bundle IO + the"
                    " CREATOR registry), but the Serializable PAYLOAD cannot"
                    " cross it: java.io ObjectOutputStream is not ported and"
                    " writeBundle drops Serializable entries with a warning"
                    " (the registry covers Parcelable only). Also needs"
                    " getSerializableExtra(String name, Class<T> clazz)"
                    " (android-36 Intent.java:9694). Parked with the"
                    " java-serialization domain";
}

// IntentTest.java:2170 testGetSerializableExtraTypeSafe_withMatchingType_returnsObject
TEST_F(IntentCts2, testGetSerializableExtraTypeSafe_withMatchingType_returnsObject) {
    GTEST_SKIP() << "the parcel roundtrip leg is live now (Bundle IO + the"
                    " CREATOR registry), but the Serializable PAYLOAD cannot"
                    " cross it: java.io ObjectOutputStream is not ported and"
                    " writeBundle drops Serializable entries with a warning"
                    " (the registry covers Parcelable only). Also needs"
                    " getSerializableExtra(String name, Class<T> clazz)"
                    " (android-36 Intent.java:9694). Parked with the"
                    " java-serialization domain";
}

// IntentTest.java:2179 testGetSerializableExtraTypeSafe_withBaseType_returnsObject
TEST_F(IntentCts2, testGetSerializableExtraTypeSafe_withBaseType_returnsObject) {
    GTEST_SKIP() << "the parcel roundtrip leg is live now (Bundle IO + the"
                    " CREATOR registry), but the Serializable PAYLOAD cannot"
                    " cross it: java.io ObjectOutputStream is not ported and"
                    " writeBundle drops Serializable entries with a warning"
                    " (the registry covers Parcelable only). Also needs"
                    " getSerializableExtra(String name, Class<T> clazz)"
                    " (android-36 Intent.java:9694). Parked with the"
                    " java-serialization domain";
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
    EXPECT_EQ("text/x-vcard", Intent::normalizeMimeType("text/x-vCard"));
    EXPECT_EQ("foo/bar", Intent::normalizeMimeType("   foo/bar    "));
}

// IntentTest.java:2218 testIntegerEncoding
TEST_F(IntentCts2, testIntegerEncoding) {
    Intent intent("action#action");
    intent.setFlags(Intent::FLAG_RECEIVER_OFFLOAD | Intent::FLAG_RECEIVER_FOREGROUND)
            .addExtendedFlags(Intent::FLAG_RECEIVER_OFFLOAD)
            .addExtendedFlags(Intent::FLAG_RECEIVER_FOREGROUND);
    const std::string uri = intent.toUri(Intent::URI_INTENT_SCHEME);
    std::unique_ptr<Intent> otherIntent(Intent::parseUri(uri, Intent::URI_INTENT_SCHEME));

    EXPECT_EQ(intent.getFlags(), otherIntent->getFlags());
    EXPECT_EQ(intent.getExtendedFlags(), otherIntent->getExtendedFlags());

    // Java expects NumberFormatException from Integer.decode overflow; the
    // port throws std::out_of_range from std::stoi on the same leg.
    const std::string badUri = "intent:#Intent;action=action%23action;launchFlags=0x990000000;"
            "extendedLaunchFlags=0x890000000;end";
    Intent* bad = nullptr;
    try {
        bad = Intent::parseUri(badUri, Intent::URI_INTENT_SCHEME);
        FAIL() << "should throw NumberFormatException.";
    } catch (const std::exception&) {
        // expected
    }
    delete bad;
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
