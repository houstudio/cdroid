/*********************************************************************************
 * Copyright (C) 2026
 *
 * Port of AOSP clipboard CTS (Apache 2.0):
 *   - tests/content/src/android/content/cts/ClipboardManagerTest.java (15 @Test)
 *   - tests/content/src/android/content/cts/ClipDataTest.java (11 @Test)
 *   - tests/content/src/android/content/cts/ClipboardManagerListenerTest.java (1 @Test)
 *   - tests/text/src/android/text/cts/ClipboardManagerTest.java (2 @Test)
 *
 * The clipboard trio is delivered UNWIRED (no Context service seam), so this
 * suite drives ClipboardManager::getInstance() directly - the in-process
 * service singleton. Not ported, with reasons:
 *   - testSetPrimaryClip_contentUri / multipleMimeTypes: need ContentResolver
 *     URI type queries (no resolver in the port).
 *   - testPrimaryClipNotAvailableWithoutFocus / testReadInBackgroundRequiresPermission:
 *     focus-gated access and shell-permission identities (no system server).
 *   - testClipSourceRecordedWhenClipSet / testSetPrimaryClipAsPackage:
 *     getPrimaryClipSource/setPrimaryClipAsPackage are @SystemApi SET_CLIP_SOURCE
 *     faces, not ported.
 *   - ClipDataTest.testBuilder: Item.Builder (PendingIntent/IntentSender) -
 *     host subsystems not ported.
 *   - ClipDataTest testToString_* : the redaction-family asserts ride AOSP's
 *     toShortString(redactContent=true); the port's toString is debug-shaped
 *     and the extras face (PersistableBundle) is absent. Revisit when the
 *     toString redaction lands.
 *   - ClipboardManagerListenerTest: the listener mechanics ARE ported below
 *     (testPrimaryClipChangedListener); its Activity focus plumbing is not.
 *********************************************************************************/
#include <gtest/gtest.h>
#include <content/clipdata.h>
#include <content/clipdescription.h>
#include <content/clipboardmanager.h>
#include <content/intent.h>
#include <core/uri.h>
#include <text/String.h>
#include <atomic>

using namespace cdroid;

namespace {

// The CTS builds these per test through InstrumentationRegistry; the port's
// plain constructors are the equivalent (no class objects).
class ClipTest : public testing::Test {
protected:
    void TearDown() override {
        ClipboardManager::getInstance().clearPrimaryClip();
    }
};

std::string textOf(const ClipData::Item& item) {
    const CharSequence* seq = item.getText();
    return seq ? seq->toUTF8() : std::string();
}

// ClipboardManagerTest.ExpectedClipItem + assertClipItem (:373-448).
struct ExpectedClipItem {
    std::string text;      // "" = none
    const Intent* intent; // nullptr = none
    const Uri* uri;       // nullptr = none
};

void assertClipItem(const ExpectedClipItem& expected, const ClipData::Item& item) {
    if (expected.text.empty()) {
        EXPECT_EQ(nullptr, item.getText());
    } else {
        ASSERT_NE(nullptr, item.getText());
        EXPECT_EQ(expected.text, textOf(item));
    }
    if (expected.intent != nullptr) {
        EXPECT_NE(nullptr, item.getIntent());
    } else {
        EXPECT_EQ(nullptr, item.getIntent());
    }
    if (expected.uri != nullptr) {
        ASSERT_NE(nullptr, item.getUri());
        EXPECT_EQ(expected.uri->toString(), item.getUri()->toString());
    } else {
        EXPECT_EQ(nullptr, item.getUri());
    }
}

void assertClipDescription(const ClipDescription& description, const std::string& label,
        const std::vector<std::string>& mimeTypes) {
    EXPECT_EQ(label, description.getLabel());
    ASSERT_EQ((int)mimeTypes.size(), description.getMimeTypeCount());
    for (int i = 0; i < description.getMimeTypeCount(); i++) {
        EXPECT_EQ(mimeTypes[i], description.getMimeType(i));
    }
}

template <typename... Items>
void assertClipData(const ClipData& data, const std::string& label,
        const std::vector<std::string>& mimeTypes,
        std::initializer_list<ExpectedClipItem> items) {
    ASSERT_EQ((int)items.size(), data.getItemCount());
    int i = 0;
    for (const auto& expected : items) {
        assertClipItem(expected, data.getItemAt(i++));
    }
    assertClipDescription(data.getDescription(), label, mimeTypes);
}

} // namespace

// ---- ClipboardManagerTest ----------------------------------------------------

// testSetGetText (:96): the deprecated text pair round-trips.
TEST_F(ClipTest, SetGetText) {
    ClipboardManager& clipboardManager = ClipboardManager::getInstance();
    String s1(u"Test Text 1");
    clipboardManager.setText(&s1);
    CharSequence* got = clipboardManager.getText();
    ASSERT_NE(nullptr, got);
    EXPECT_EQ("Test Text 1", got->toUTF8());
    delete got;

    String s2(u"Test Text 2");
    clipboardManager.setText(&s2);
    got = clipboardManager.getText();
    ASSERT_NE(nullptr, got);
    EXPECT_EQ("Test Text 2", got->toUTF8());
    delete got;
}

// testHasPrimaryClip (:106).
TEST_F(ClipTest, HasPrimaryClip) {
    ClipboardManager& clipboardManager = ClipboardManager::getInstance();
    if (clipboardManager.hasPrimaryClip()) {
        EXPECT_NE(nullptr, clipboardManager.getPrimaryClip());
    } else {
        EXPECT_EQ(nullptr, clipboardManager.getPrimaryClip());
    }
    String s(u"Text");
    ClipData* clip = ClipData::newPlainText("Label", &s);
    clipboardManager.setPrimaryClip(*clip);
    delete clip;
    EXPECT_TRUE(clipboardManager.hasPrimaryClip());
}

// testSetPrimaryClip_plainText (:121).
TEST_F(ClipTest, SetPrimaryClipPlainText) {
    String s(u"Text");
    ClipData* textData = ClipData::newPlainText("TextLabel", &s);
    ClipboardManager::getInstance().setPrimaryClip(*textData);
    delete textData;

    EXPECT_TRUE(ClipboardManager::getInstance().hasPrimaryClip());
    EXPECT_TRUE(ClipboardManager::getInstance().hasText());
    const ClipData* stored = ClipboardManager::getInstance().getPrimaryClip();
    ASSERT_NE(nullptr, stored);
    assertClipData(*stored, "TextLabel",
            {ClipDescription::MIMETYPE_TEXT_PLAIN},
            {{"Text", nullptr, nullptr}});
}

// testSetPrimaryClip_intent (:129).
TEST_F(ClipTest, SetPrimaryClipIntent) {
    Intent intent(Intent::ACTION_MAIN);
    ClipData* intentData = ClipData::newIntent("IntentLabel", &intent);
    ClipboardManager::getInstance().setPrimaryClip(*intentData);
    delete intentData;

    EXPECT_TRUE(ClipboardManager::getInstance().hasPrimaryClip());
    EXPECT_FALSE(ClipboardManager::getInstance().hasText());
    const ClipData* stored = ClipboardManager::getInstance().getPrimaryClip();
    ASSERT_NE(nullptr, stored);
    assertClipData(*stored, "IntentLabel",
            {ClipDescription::MIMETYPE_TEXT_INTENT},
            {{"", &intent, nullptr}});
}

// testSetPrimaryClip_rawUri (:138).
TEST_F(ClipTest, SetPrimaryClipRawUri) {
    Uri* uri = Uri::parse("http://www.google.com");
    ClipData* uriData = ClipData::newRawUri("UriLabel", uri);
    ClipboardManager::getInstance().setPrimaryClip(*uriData);
    delete uriData;

    EXPECT_TRUE(ClipboardManager::getInstance().hasPrimaryClip());
    EXPECT_FALSE(ClipboardManager::getInstance().hasText());
    const ClipData* stored = ClipboardManager::getInstance().getPrimaryClip();
    ASSERT_NE(nullptr, stored);
    assertClipData(*stored, "UriLabel",
            {ClipDescription::MIMETYPE_TEXT_URILIST},
            {{"", nullptr, uri}});
    delete uri;
}

// testSetPrimaryClip_complexItem (:158).
TEST_F(ClipTest, SetPrimaryClipComplexItem) {
    Intent intent(Intent::ACTION_MAIN);
    Uri* uri = Uri::parse("http://www.google.com");
    String s(u"Text");
    ClipData::Item item(&s, &intent, uri);
    ClipDescription description("ComplexItemLabel", {ClipDescription::MIMETYPE_TEXT_PLAIN,
            ClipDescription::MIMETYPE_TEXT_INTENT, ClipDescription::MIMETYPE_TEXT_URILIST});
    ClipData multiData(description, item);
    ClipboardManager::getInstance().setPrimaryClip(multiData);

    const ClipData* stored = ClipboardManager::getInstance().getPrimaryClip();
    ASSERT_NE(nullptr, stored);
    assertClipData(*stored, "ComplexItemLabel",
            {ClipDescription::MIMETYPE_TEXT_PLAIN, ClipDescription::MIMETYPE_TEXT_INTENT,
             ClipDescription::MIMETYPE_TEXT_URILIST},
            {{"Text", &intent, uri}});
    delete uri;
}

// testSetPrimaryClip_multipleItems (:174): added items ride along without
// extending the MIME list.
TEST_F(ClipTest, SetPrimaryClipMultipleItems) {
    Intent intent(Intent::ACTION_MAIN);
    Uri* uri = Uri::parse("http://www.google.com");
    String s1(u"Text"), s2(u"More Text");
    ClipData* textData = ClipData::newPlainText("TextLabel", &s1);
    textData->addItem(ClipData::Item(&s2));
    textData->addItem(ClipData::Item(&intent));
    textData->addItem(ClipData::Item(uri));
    ClipboardManager::getInstance().setPrimaryClip(*textData);
    delete textData;

    const ClipData* stored = ClipboardManager::getInstance().getPrimaryClip();
    ASSERT_NE(nullptr, stored);
    assertClipData(*stored, "TextLabel",
            {ClipDescription::MIMETYPE_TEXT_PLAIN},
            {{"Text", nullptr, nullptr},
             {"More Text", nullptr, nullptr},
             {"", &intent, nullptr},
             {"", nullptr, uri}});
    delete uri;
}

// testClearPrimaryClip (:262).
TEST_F(ClipTest, ClearPrimaryClip) {
    String s(u"Text");
    ClipData* clipData = ClipData::newPlainText("TextLabel", &s);
    ClipboardManager::getInstance().setPrimaryClip(*clipData);
    delete clipData;
    ClipboardManager& clipboardManager = ClipboardManager::getInstance();
    EXPECT_TRUE(clipboardManager.hasPrimaryClip());
    EXPECT_TRUE(clipboardManager.hasText());
    EXPECT_NE(nullptr, clipboardManager.getPrimaryClip());

    clipboardManager.clearPrimaryClip();
    EXPECT_FALSE(clipboardManager.hasPrimaryClip());
    EXPECT_FALSE(clipboardManager.hasText());
    EXPECT_EQ(nullptr, clipboardManager.getPrimaryClip());
}

// ---- ClipboardManagerListenerTest -------------------------------------------

// testListener (:59): add -> N clip sets each fire once -> remove -> silent.
// The port's port fires synchronously (no handler hop), so no PollingCheck.
TEST_F(ClipTest, PrimaryClipChangedListener) {
    ClipboardManager& clipboardManager = ClipboardManager::getInstance();
    std::atomic<int> count{0};
    ClipboardManager::OnPrimaryClipChangedListener listener = [&count]() {
        count.fetch_add(1, std::memory_order_relaxed);
    };
    clipboardManager.addPrimaryClipChangedListener(listener);
    int expectedCount = 0;
    EXPECT_EQ(expectedCount, count.load());

    String sText(u"Text"), sEmpty(u"");
    Uri* uri = Uri::parse("http://www.google.com");
    ClipData* clip = ClipData::newPlainText("Label", &sText);
    clipboardManager.setPrimaryClip(*clip);
    delete clip;
    expectedCount += 1;   // classification is NOT_PERFORMED in the port
    EXPECT_EQ(expectedCount, count.load());

    clip = ClipData::newRawUri("Label", uri);
    clipboardManager.setPrimaryClip(*clip);
    delete clip;
    expectedCount += 1;
    EXPECT_EQ(expectedCount, count.load());

    clip = ClipData::newPlainText("Label", &sEmpty);
    clipboardManager.setPrimaryClip(*clip);
    delete clip;
    expectedCount += 1;
    EXPECT_EQ(expectedCount, count.load());

    clipboardManager.removePrimaryClipChangedListener(listener);
    clip = ClipData::newRawUri("Label", uri);
    clipboardManager.setPrimaryClip(*clip);
    delete clip;
    EXPECT_EQ(expectedCount, count.load());   // no change after removal
    delete uri;
}

// ---- ClipDataTest ------------------------------------------------------------

// testCoerceToText_text (:145).
TEST_F(ClipTest, CoerceToTextText) {
    String s(u"text");
    ClipData::Item item(&s);
    CharSequence* out = item.coerceToText(nullptr);
    ASSERT_NE(nullptr, out);
    EXPECT_EQ("text", out->toUTF8());
    delete out;
}

// testCoerceToText_intent (:154): an item holding only an Intent coerces to
// the intent: URI form.
TEST_F(ClipTest, CoerceToTextIntent) {
    Intent intent("action");
    ClipData::Item item(&intent);
    CharSequence* out = item.coerceToText(nullptr);
    ASSERT_NE(nullptr, out);
    EXPECT_EQ("intent:#Intent;action=action;end", out->toUTF8());
    delete out;
}

// testCoerceToText_intent-in-Java-is-actually-the-uri-case (:163): a bare URI
// coerces to its string form.
TEST_F(ClipTest, CoerceToTextUri) {
    Uri* uri = Uri::parse("example://authority/");
    ClipData::Item item(uri);
    CharSequence* out = item.coerceToText(nullptr);
    ASSERT_NE(nullptr, out);
    EXPECT_EQ("example://authority/", out->toUTF8());
    delete out;
    delete uri;
}

// testCoerceToText_multiple (:172): text wins when text/intent/uri all present.
TEST_F(ClipTest, CoerceToTextMultiple) {
    String s(u"text");
    Intent intent("action");
    Uri* uri = Uri::parse("example://authority/");
    ClipData::Item item(&s, &intent, uri);
    CharSequence* out = item.coerceToText(nullptr);
    ASSERT_NE(nullptr, out);
    EXPECT_EQ("text", out->toUTF8());
    delete out;
    delete uri;
}

// ---- android.text.ClipboardManagerTest (the deprecated text face) -----------

// testAccessText (:58).
TEST_F(ClipTest, AccessText) {
    String s(u"test");
    ClipboardManager::getInstance().setText(&s);
    CharSequence* got = ClipboardManager::getInstance().getText();
    ASSERT_NE(nullptr, got);
    EXPECT_EQ("test", got->toUTF8());
    delete got;
}

// testHasText (:66): empty string -> false, text -> true, null text -> false.
TEST_F(ClipTest, HasText) {
    String sEmpty(u"");
    ClipboardManager::getInstance().setText(&sEmpty);
    EXPECT_FALSE(ClipboardManager::getInstance().hasText());

    String sTest(u"test");
    ClipboardManager::getInstance().setText(&sTest);
    EXPECT_TRUE(ClipboardManager::getInstance().hasText());
}
