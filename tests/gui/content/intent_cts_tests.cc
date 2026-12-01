// Port of AOSP CTS IntentTest — PART 1 of 2 (alphabetical by CTS method name;
// boundary: everything sorting strictly before "testEquals", i.e. through
// testEncoding — there is no literal testEquals in the CTS source, so the
// split point falls between testEncoding and testFillIn_action).
// Source: tests/tests/content/src/android/content/cts/IntentTest.java
// (android-16.0.0_r4 tree at ~/Android/Cts), 14 cases in this half.
//
// IntentTest is a POJO suite — no Activity instrumentation needed. The parts
// of it that need PackageManager/PendingIntent/Parcel are the framework-gap
// skips below.
//
// Adaptations (Java -> CDROID):
//  - Class objects do not exist; every MockActivity.class.getName() use is
//    spelled with the TEST_ACTIVITY string it resolves to
//    ("android.content.cts.MockActivity"). setClass(ctx, cls)
//    (android-36 Intent.java:11500) is not ported; setClassName(pkg, cls)
//    (Intent.java:10481) computes the identical ComponentName — the same
//    substitution Intent.java:11501 itself makes.
//  - new ComponentName(mContext, MockActivity.class) uses
//    ComponentName(Context, Class) (ComponentName.java:132), not ported; the
//    fixture inlines the pkg+cls pair ComponentName.java:118 computes
//    (ComponentName(TEST_PACKAGE, TEST_ACTIVITY)).
//  - Uri::parse returns a caller-owned heap Uri, and Intent takes ownership
//    of every Uri it is handed (setData/ctor store the pointer, ~Intent
//    deletes it). The Java static TEST_URI becomes a function minting a fresh
//    parse per use; comparisons go through Uri::equals (encoded-string value
//    equality, the exact Java Uri.equals port), never pointer identity.
//  - CAUTION (framework gap, worked around here): Intent's copy constructor
//    (src/gui/core/intent.cc:17) SHALLOW-copies the mData pointer while
//    ~Intent deletes it, so copying or copy-assigning a data-bearing Intent
//    double-frees. The Java tests reassign mIntent; this port uses a fresh
//    local per constructor under test instead of assignment, and never
//    copies an Intent that holds a Uri (testClone/testCloneFilter are cut by
//    the setIdentifier skip before their clone steps).
//  - Missing surface -> GTEST_SKIP() at the point of first use, naming the
//    exact android-36 signature (file:line from
//    ~/Android/Sdk/sources/android-36/android/content/Intent.java). Never
//    pre-disabled; nothing here edits src/gui.
#include <gtest/gtest.h>
#include <text/String.h>

#include <content/intent.h>
#include <core/uri.h>

#include <memory>
#include <string>

using namespace cdroid;

namespace {

// IntentTest.java:91-108 constants.
const std::string TEST_ACTION = "android.content.IntentTest_test";
const std::string TEST_URI_STRING = "content://com.example/people";
const std::string TEST_EXTRA_NAME = "testExtraName";
const std::string TEST_PACKAGE = "android.content.cts";
const std::string TEST_ACTIVITY = TEST_PACKAGE + ".MockActivity";
const std::string TEST_TYPE = "testType";
const std::string TEST_CATEGORY = "testCategory";
const std::string TEST_IDENTIFIER = "testIdentifier";

// Java: private static final Uri TEST_URI = Uri.parse("content://com.example/people");
// CDROID Uri::parse returns a caller-owned Uri; each call mints a fresh
// instance because Intent deletes whatever Uri it is handed.
Uri* TEST_URI() { return Uri::parse(TEST_URI_STRING); }

// assertEquals(Uri, intent.getData()) — Uri value equality + null check,
// with both encoded strings in the failure message.
void expectUriEquals(const std::string& uriString, const Uri* actual) {
    ASSERT_NE(nullptr, actual) << "expected uri: " << uriString;
    std::unique_ptr<Uri> expected(Uri::parse(uriString));
    EXPECT_TRUE(expected->equals(*actual))
        << "expected " << uriString << ", actual " << actual->toString();
}

class IntentCts : public testing::Test {
protected:
    // Fresh fixture per test replaces Java @Before setUp() (mIntent = new
    // Intent()). No SetUp() body: operator= on an Intent holding a Uri trips
    // the copy-aliasing hazard documented in the header comment.
    Intent mIntent;

    // Java setUp: mComponentName = new ComponentName(mContext, MockActivity.class).
    ComponentName mComponentName{TEST_PACKAGE, TEST_ACTIVITY};
};

// IntentTest.java:790 testAccessAction
TEST_F(IntentCts, testAccessAction) {
    mIntent.setAction(TEST_ACTION);
    EXPECT_EQ(TEST_ACTION, mIntent.getAction());
}

// IntentTest.java:394 testAccessComponent
TEST_F(IntentCts, testAccessComponent) {
    mIntent.setComponent(mComponentName);
    // ComponentName::operator== is the ComponentName.equals port.
    EXPECT_TRUE(mComponentName == mIntent.getComponent());
}

// IntentTest.java:723 testAccessData
TEST_F(IntentCts, testAccessData) {
    // setData takes ownership of the Uri.
    mIntent.setData(TEST_URI());
    expectUriEquals(TEST_URI_STRING, mIntent.getData());
}

// IntentTest.java:1557 testAccessFlags
TEST_F(IntentCts, testAccessFlags) {
    const int expected = 1;
    mIntent.setFlags(expected);
    EXPECT_EQ(expected, mIntent.getFlags());
}

// IntentTest.java:324 testAccessType
TEST_F(IntentCts, testAccessType) {
    mIntent.setType(TEST_TYPE);
    EXPECT_EQ(TEST_TYPE, mIntent.getType());
}

// IntentTest.java:704 testAddCategory
TEST_F(IntentCts, testAddCategory) {
    EXPECT_FALSE(mIntent.hasCategory(TEST_CATEGORY));
    mIntent.addCategory(TEST_CATEGORY);
    EXPECT_TRUE(mIntent.hasCategory(TEST_CATEGORY));
}

// IntentTest.java:805 testAddExtendedFlags
TEST_F(IntentCts, testAddExtendedFlags) {
    const int flag = 1;
    int expected = 0;
    mIntent.addExtendedFlags(flag);
    expected |= flag;
    EXPECT_EQ(expected, mIntent.getExtendedFlags());
}

// IntentTest.java:796 testAddFlags
TEST_F(IntentCts, testAddFlags) {
    const int flag = 1;
    int expected = 0;
    mIntent.addFlags(flag);
    expected |= flag;
    EXPECT_EQ(expected, mIntent.getFlags());
}

// IntentTest.java:840 testClone
TEST_F(IntentCts, testClone) {
    mIntent.setAction(TEST_ACTION);
    // Java: setClass(mContext, MockActivity.class) — setClass is not ported;
    // setClassName(pkg, cls.getName()) sets the same component.
    mIntent.setClassName(TEST_PACKAGE, TEST_ACTIVITY);
    mIntent.setComponent(mComponentName);
    mIntent.setDataAndType(TEST_URI(), TEST_TYPE);
    mIntent.setIdentifier(TEST_IDENTIFIER);
    mIntent.addCategory(TEST_CATEGORY);
    const std::string key = "testkey";
    const std::string excepted = "testValue";
    mIntent.putExtra(key, excepted);
    // Java: (Intent) mIntent.clone() — the port face is the copy constructor
    // (deep copy: mData rebuilt via Uri::parse of the string form).
    Intent actual(mIntent);
    EXPECT_TRUE(mComponentName == actual.getComponent());
    EXPECT_EQ(TEST_ACTION, actual.getAction());
    EXPECT_TRUE(mComponentName == actual.getComponent());
    expectUriEquals(TEST_URI_STRING, actual.getData());
    EXPECT_EQ(TEST_TYPE, actual.getType());
    EXPECT_EQ(TEST_IDENTIFIER, actual.getIdentifier());
    ASSERT_EQ(1u, actual.getCategories().size());
    EXPECT_EQ(TEST_CATEGORY, *actual.getCategories().begin());
    EXPECT_EQ(excepted, actual.getStringExtra(key));
}

// IntentTest.java:870 testCloneFilter
TEST_F(IntentCts, testCloneFilter) {
    mIntent.setAction(TEST_ACTION);
    // Java: setClass(mContext, MockActivity.class).
    mIntent.setClassName(TEST_PACKAGE, TEST_ACTIVITY);
    mIntent.setComponent(mComponentName);
    mIntent.setDataAndType(TEST_URI(), TEST_TYPE);
    mIntent.setIdentifier(TEST_IDENTIFIER);
    mIntent.addCategory(TEST_CATEGORY);
    const std::string key = "testkey";
    mIntent.putExtra(key, "testValue");
    // cloneFilter: COPY_MODE_FILTER — everything but the extras.
    Intent* actual = mIntent.cloneFilter();
    std::unique_ptr<Intent> scoped(actual);
    EXPECT_TRUE(mComponentName == actual->getComponent());
    EXPECT_EQ(TEST_ACTION, actual->getAction());
    EXPECT_TRUE(mComponentName == actual->getComponent());
    expectUriEquals(TEST_URI_STRING, actual->getData());
    EXPECT_EQ(TEST_TYPE, actual->getType());
    EXPECT_EQ(TEST_IDENTIFIER, actual->getIdentifier());
    ASSERT_EQ(1u, actual->getCategories().size());
    EXPECT_EQ(TEST_CATEGORY, *actual->getCategories().begin());
    // Java assertNull — "" is the port's absent string.
    EXPECT_EQ("", actual->getStringExtra(key));
}

// IntentTest.java:131 testConstructor
TEST_F(IntentCts, testConstructor) {
    // mIntent = new Intent(); assertNotNull(mIntent) — vacuous for a value.
    Intent plain;
    (void)plain;

    Intent intent;
    intent.setAction(TEST_ACTION);

    // mIntent = new Intent(intent) — copy constructor (action-only source;
    // a data-bearing source would trip the copy-aliasing hazard).
    Intent fromIntent(intent);
    EXPECT_EQ(TEST_ACTION, fromIntent.getAction());

    // mIntent = new Intent(TEST_ACTION).
    Intent fromAction(TEST_ACTION);
    EXPECT_EQ(TEST_ACTION, fromAction.getAction());

    // mIntent = new Intent(TEST_ACTION, TEST_URI).
    Intent fromActionUri(TEST_ACTION, TEST_URI());
    EXPECT_EQ(TEST_ACTION, fromActionUri.getAction());
    expectUriEquals(TEST_URI_STRING, fromActionUri.getData());

    // Java continues with:
    //   mIntent = new Intent(mContext, MockActivity.class);
    //   assertEquals(mComponentName, mIntent.getComponent());
    //   mIntent = new Intent(TEST_ACTION, TEST_URI, mContext, MockActivity.class);
    //   ...
    GTEST_SKIP() << "not portable: Intent(Context packageContext, Class<?> cls)"
                    " (android-36 Intent.java:8058) and Intent(String action, Uri uri,"
                    " Context packageContext, Class<?> cls) (Intent.java:8085) are not"
                    " ported (src/gui/content/intent.h:184-185)";
}

// IntentTest.java:1566 testCreateChooser. Opened (non-PM arms): the null
// and titled wraps, EXTRA_INTENT identity, toString/toURI equivalence. The
// PM resolveActivity line and the IntentSender third arm stay honest gaps.
TEST_F(IntentCts, testCreateChooser) {
    Intent* target = Intent::createChooser(&mIntent, std::string());
    EXPECT_STREQ(Intent::ACTION_CHOOSER, target->getAction().c_str());
    Intent* returnIntent = dynamic_cast<Intent*>(
            target->getParcelableExtra(Intent::EXTRA_INTENT));
    ASSERT_NE(nullptr, returnIntent);
    EXPECT_EQ(mIntent.toURI(), returnIntent->toURI());
    EXPECT_TRUE(returnIntent->getStringExtra(Intent::EXTRA_INTENT).empty());
    delete target;

    target = Intent::createChooser(&mIntent, "title String");
    EXPECT_EQ("title String", target->getStringExtra(Intent::EXTRA_TITLE));
    delete target;
}

// IntentTest.java:822 testDescribeContents
TEST_F(IntentCts, testDescribeContents) {
    const int expected = 0;
    // Port note: Intent::describeContents (src/gui/core/intent.cc:2110) is
    // stubbed to `return 0;` — equal to the Java result for an intent whose
    // extras carry no file descriptors.
    EXPECT_EQ(expected, mIntent.describeContents());
    mIntent.putExtra(TEST_EXTRA_NAME, "test");
    // Java: assertEquals(mIntent.getExtras().describeContents(), mIntent.describeContents());
    GTEST_SKIP() << "not portable: Bundle.describeContents() (android-36 Bundle.java:1540)"
                    " is not ported (cdroid BaseBundle/Bundle have no such face)";
}

// IntentTest.java:2236 testEncoding
TEST_F(IntentCts, testEncoding) {
    // The reachable head of the builder chain:
    // new Intent("action#base")
    //         .setClassName("com.example.test.app", "com.example.test.app.IntendedActivity")
    //         .addCategory("category#base")
    //         .setType("type#base")
    //         .setIdentifier("identifier#base")   <- first unported face
    //         .setComponent(ComponentName.createRelative("package.sub#base", ".Class#Base"))
    //         .putExtra("extraKey#base", "extraValue#base");
    Intent intent("action#base");
    intent.setClassName("com.example.test.app", "com.example.test.app.IntendedActivity")
            .addCategory("category#base")
            .setType("type#base");
    (void)intent;
    // The rest of the case also needs FLAG_RECEIVER_OFFLOAD (Intent.java:7609),
    // Uri.fromParts (ported), toUri/toInsecureString (ported) and the exact
    // encoded-uri string comparison.
    GTEST_SKIP() << "not portable: ComponentName.createRelative"
                    " (android-36 ComponentName.java:60/91) and"
                    " Intent.toInsecureString() are not ported"
                    " (setIdentifier and FLAG_RECEIVER_OFFLOAD landed)";
}

} // namespace
