// Port of AOSP CTS KeyCharacterMapTest (android-12) — the default-map
// surface: load, keyboard type, number-key mapping, getMatch (with the
// getEvents-derived key codes), and getEvents.
//
// Not ported (framework gaps, recorded for the framework wave):
//  - isPrintingKey(keyCode) is not ported (android-36 classifies by
//    Character.getType of the display label, excluding SPACE/LINE/
//    PARAGRAPH_SEPARATOR, CONTROL, FORMAT). The port has getDisplayLabel but
//    no character-type source; the CTS's 150-assertion table is DEFERRED
//    until the API lands.
//  - deviceHasKey / deviceHasKeys statics are not ported.
//  - getKeyData + KeyData (deprecated in AOSP) not ported.
//  - null-argument IllegalArgumentException cases are not expressible with
//    C++ pointers-with-count signatures.
//  - The AOSP load(VIRTUAL_KEYBOARD/BUILT_IN_KEYBOARD) device-id forms map
//    to the port's shared getDefault() map (Generic.kcm / qwerty.kcm).
#include <gtest/gtest.h>
#include <cdroid.h>
#include <private/keycharactermap.h>
#include <view/keyevent.h>
#include <guienvironment.h>

using namespace cdroid;

namespace {

class KeyCharacterMapCts : public testing::Test {
protected:
    KeyCharacterMap* mKcm = nullptr;
    const char16_t chars[3] = {u'A', u'B', u'C'};

    void SetUp() override { mKcm = KeyCharacterMap::getDefault(); }
    void TearDown() override { pumpFor(50); }
};

TEST_F(KeyCharacterMapCts, Load) {
    ASSERT_NE(nullptr, KeyCharacterMap::getDefault());
    // Repeated getDefault is the shared instance (AOSP: per-device cache).
    ASSERT_EQ(KeyCharacterMap::getDefault(), mKcm);
}

TEST_F(KeyCharacterMapCts, GetKeyboardType) {
    // Callable and a known value (the default map is FULL on qwerty).
    ASSERT_NE((int32_t) KeyCharacterMap::KEYBOARD_TYPE_UNKNOWN, mKcm->getKeyboardType());
}

TEST_F(KeyCharacterMapCts, GetNumber) {
    EXPECT_EQ(u'0', mKcm->getNumber(KeyEvent::KEYCODE_0));
    EXPECT_EQ(u'1', mKcm->getNumber(KeyEvent::KEYCODE_1));
    EXPECT_EQ(u'2', mKcm->getNumber(KeyEvent::KEYCODE_2));
    EXPECT_EQ(u'3', mKcm->getNumber(KeyEvent::KEYCODE_3));
    EXPECT_EQ(u'4', mKcm->getNumber(KeyEvent::KEYCODE_4));
    EXPECT_EQ(u'5', mKcm->getNumber(KeyEvent::KEYCODE_5));
    EXPECT_EQ(u'6', mKcm->getNumber(KeyEvent::KEYCODE_6));
    EXPECT_EQ(u'7', mKcm->getNumber(KeyEvent::KEYCODE_7));
    EXPECT_EQ(u'8', mKcm->getNumber(KeyEvent::KEYCODE_8));
    EXPECT_EQ(u'9', mKcm->getNumber(KeyEvent::KEYCODE_9));
    EXPECT_EQ(u'*', mKcm->getNumber(KeyEvent::KEYCODE_STAR));
    EXPECT_EQ(u'#', mKcm->getNumber(KeyEvent::KEYCODE_POUND));
}

// AOSP getCharacterKeyCode: lowercase the char, run getEvents, take the
// first event's key code (avoids modifier-laden combinations).
int characterKeyCode(KeyCharacterMap* kcm, char16_t oneChar) {
    const char16_t lowered[1] = {
            (oneChar >= u'A' && oneChar <= u'Z') ? (char16_t) (oneChar - u'A' + u'a')
                                                 : oneChar};
    std::vector<KeyEvent> events;
    const bool ok = kcm->getEvents(0, lowered, 1, events);
    EXPECT_TRUE(ok);
    EXPECT_FALSE(events.empty());
    return events.empty() ? -1 : events.front().getKeyCode();
}

TEST_F(KeyCharacterMapCts, GetMatch) {
    EXPECT_EQ(u'\0', mKcm->getMatch(characterKeyCode(mKcm, u'E'), chars, 3, 0));
    EXPECT_EQ(u'A', mKcm->getMatch(characterKeyCode(mKcm, u'A'), chars, 3, 0));
    EXPECT_EQ(u'B', mKcm->getMatch(characterKeyCode(mKcm, u'B'), chars, 3, 0));
}

// AOSP testGetMatchMetaState: out-of-range key codes and a metaState variant.
TEST_F(KeyCharacterMapCts, GetMatchMetaState) {
    EXPECT_EQ(u'\0', mKcm->getMatch(1000, chars, 3, 2));
    EXPECT_EQ(u'\0', mKcm->getMatch(10000, chars, 3, 2));
    EXPECT_EQ(u'\0', mKcm->getMatch(characterKeyCode(mKcm, u'E'), chars, 3, 0));
    EXPECT_EQ(u'A', mKcm->getMatch(characterKeyCode(mKcm, u'A'), chars, 3, 0));
    EXPECT_EQ(u'B', mKcm->getMatch(characterKeyCode(mKcm, u'B'), chars, 3, 0));
}

TEST_F(KeyCharacterMapCts, GetEvents) {
    const std::u16string text = u"estMessage123";
    std::vector<KeyEvent> events;
    ASSERT_TRUE(mKcm->getEvents(0, text.c_str(), (int) text.size(), events));
    ASSERT_FALSE(events.empty());
}

// --- Remaining CTS KeyCharacterMapTest cases: framework gaps (GTEST_SKIP with
//     the android-36 signatures) or non-expressible Java contracts. ---

TEST_F(KeyCharacterMapCts, IsPrintingKey) {
    GTEST_SKIP() << "framework gap: printing-key classifier not ported. android-36 "
                    "KeyCharacterMap.java:703: public boolean isPrintingKey(int keyCode) "
                    "(classifies by Character.getType of the display label); the ~150-assertion "
                    "CTS table lands when the API does.";
}

TEST_F(KeyCharacterMapCts, GetMatchNull) {
    GTEST_SKIP() << "not expressible: the Java null-array IllegalArgumentException contract has no "
                    "CDROID surface. android-36 KeyCharacterMap.java: public char getMatch(int "
                    "keyCode, char[] chars) throws on chars == null; the port's signature is "
                    "getMatch(int, const char16_t*, size_t, int) (pointer + explicit length, no "
                    "null validation).";
}

TEST_F(KeyCharacterMapCts, GetMatchMetaStateNull) {
    GTEST_SKIP() << "not expressible: the Java null-array IllegalArgumentException contract has no "
                    "CDROID surface. android-36 KeyCharacterMap.java: public char getMatch(int "
                    "keyCode, char[] chars, int metaState) throws on chars == null.";
}

TEST_F(KeyCharacterMapCts, GetEventsNull) {
    GTEST_SKIP() << "not expressible: the Java null-array IllegalArgumentException contract has no "
                    "CDROID surface. android-36 KeyCharacterMap.java: public KeyEvent[] "
                    "getEvents(char[] chars) throws on chars == null; the port's signature is "
                    "getEvents(int, const char16_t*, size_t, std::vector<KeyEvent>&).";
}

TEST_F(KeyCharacterMapCts, GetKeyData) {
    GTEST_SKIP() << "framework gap: KeyCharacterMap.getKeyData + KeyData not ported (deprecated "
                    "upstream; CDROID keeps the KeyData struct + filler on KeyEvent::getKeyData "
                    "instead). android-36 KeyCharacterMap.java: public boolean getKeyData(int "
                    "keyCode, KeyData results); also needs the unported statics "
                    "public static boolean deviceHasKey(int keyCode) / public static boolean[] "
                    "deviceHasKeys(int[] keyCodes) exercised by the same CTS case.";
}

TEST_F(KeyCharacterMapCts, GetDeadChar) {
    GTEST_SKIP() << "framework gap: dead-key combination table not ported. android-36 "
                    "KeyCharacterMap.java:562: public static int getDeadChar(int accent, int c).";
}

}  // namespace
