// Port of AOSP CTS KeyCharacterMapTest (android-12) — the default-map
// surface: load, keyboard type, number-key mapping, getMatch (with the
// getEvents-derived key codes), and getEvents.
//
// Ported surface: load, keyboard type, number-key mapping, getMatch,
// getEvents, isPrintingKey, getDeadChar, and the null-argument contract.
//
// Still open (recorded framework gaps):
//  - deviceHasKey / deviceHasKeys statics are not ported.
//  - getKeyData + KeyData (deprecated in AOSP) live on KeyEvent in the port.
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
    /* android-36 KeyCharacterMapTest.java testIsPrintingKey: classified by the
     * display label's Character.getType (separators/controls/formats excluded). */
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_UNKNOWN));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_SOFT_LEFT));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_SOFT_RIGHT));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_HOME));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_BACK));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_CALL));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_ENDCALL));
    EXPECT_TRUE(mKcm->isPrintingKey(KeyEvent::KEYCODE_0));
    EXPECT_TRUE(mKcm->isPrintingKey(KeyEvent::KEYCODE_1));
    EXPECT_TRUE(mKcm->isPrintingKey(KeyEvent::KEYCODE_2));
    EXPECT_TRUE(mKcm->isPrintingKey(KeyEvent::KEYCODE_3));
    EXPECT_TRUE(mKcm->isPrintingKey(KeyEvent::KEYCODE_4));
    EXPECT_TRUE(mKcm->isPrintingKey(KeyEvent::KEYCODE_5));
    EXPECT_TRUE(mKcm->isPrintingKey(KeyEvent::KEYCODE_6));
    EXPECT_TRUE(mKcm->isPrintingKey(KeyEvent::KEYCODE_7));
    EXPECT_TRUE(mKcm->isPrintingKey(KeyEvent::KEYCODE_8));
    EXPECT_TRUE(mKcm->isPrintingKey(KeyEvent::KEYCODE_9));
    EXPECT_TRUE(mKcm->isPrintingKey(KeyEvent::KEYCODE_STAR));
    EXPECT_TRUE(mKcm->isPrintingKey(KeyEvent::KEYCODE_POUND));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_DPAD_UP));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_DPAD_DOWN));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_DPAD_LEFT));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_DPAD_RIGHT));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_DPAD_CENTER));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_VOLUME_UP));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_VOLUME_DOWN));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_POWER));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_CAMERA));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_CLEAR));
    EXPECT_TRUE(mKcm->isPrintingKey(KeyEvent::KEYCODE_A));
    EXPECT_TRUE(mKcm->isPrintingKey(KeyEvent::KEYCODE_B));
    EXPECT_TRUE(mKcm->isPrintingKey(KeyEvent::KEYCODE_C));
    EXPECT_TRUE(mKcm->isPrintingKey(KeyEvent::KEYCODE_D));
    EXPECT_TRUE(mKcm->isPrintingKey(KeyEvent::KEYCODE_E));
    EXPECT_TRUE(mKcm->isPrintingKey(KeyEvent::KEYCODE_F));
    EXPECT_TRUE(mKcm->isPrintingKey(KeyEvent::KEYCODE_G));
    EXPECT_TRUE(mKcm->isPrintingKey(KeyEvent::KEYCODE_H));
    EXPECT_TRUE(mKcm->isPrintingKey(KeyEvent::KEYCODE_I));
    EXPECT_TRUE(mKcm->isPrintingKey(KeyEvent::KEYCODE_J));
    EXPECT_TRUE(mKcm->isPrintingKey(KeyEvent::KEYCODE_K));
    EXPECT_TRUE(mKcm->isPrintingKey(KeyEvent::KEYCODE_L));
    EXPECT_TRUE(mKcm->isPrintingKey(KeyEvent::KEYCODE_M));
    EXPECT_TRUE(mKcm->isPrintingKey(KeyEvent::KEYCODE_N));
    EXPECT_TRUE(mKcm->isPrintingKey(KeyEvent::KEYCODE_O));
    EXPECT_TRUE(mKcm->isPrintingKey(KeyEvent::KEYCODE_P));
    EXPECT_TRUE(mKcm->isPrintingKey(KeyEvent::KEYCODE_Q));
    EXPECT_TRUE(mKcm->isPrintingKey(KeyEvent::KEYCODE_R));
    EXPECT_TRUE(mKcm->isPrintingKey(KeyEvent::KEYCODE_S));
    EXPECT_TRUE(mKcm->isPrintingKey(KeyEvent::KEYCODE_T));
    EXPECT_TRUE(mKcm->isPrintingKey(KeyEvent::KEYCODE_U));
    EXPECT_TRUE(mKcm->isPrintingKey(KeyEvent::KEYCODE_V));
    EXPECT_TRUE(mKcm->isPrintingKey(KeyEvent::KEYCODE_W));
    EXPECT_TRUE(mKcm->isPrintingKey(KeyEvent::KEYCODE_X));
    EXPECT_TRUE(mKcm->isPrintingKey(KeyEvent::KEYCODE_Y));
    EXPECT_TRUE(mKcm->isPrintingKey(KeyEvent::KEYCODE_Z));
    EXPECT_TRUE(mKcm->isPrintingKey(KeyEvent::KEYCODE_COMMA));
    EXPECT_TRUE(mKcm->isPrintingKey(KeyEvent::KEYCODE_PERIOD));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_ALT_LEFT));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_ALT_RIGHT));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_SHIFT_LEFT));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_SHIFT_RIGHT));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_TAB));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_SPACE));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_SYM));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_NUM));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_EXPLORER));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_ENVELOPE));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_ENTER));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_DEL));
    EXPECT_TRUE(mKcm->isPrintingKey(KeyEvent::KEYCODE_GRAVE));
    EXPECT_TRUE(mKcm->isPrintingKey(KeyEvent::KEYCODE_MINUS));
    EXPECT_TRUE(mKcm->isPrintingKey(KeyEvent::KEYCODE_EQUALS));
    EXPECT_TRUE(mKcm->isPrintingKey(KeyEvent::KEYCODE_LEFT_BRACKET));
    EXPECT_TRUE(mKcm->isPrintingKey(KeyEvent::KEYCODE_RIGHT_BRACKET));
    EXPECT_TRUE(mKcm->isPrintingKey(KeyEvent::KEYCODE_BACKSLASH));
    EXPECT_TRUE(mKcm->isPrintingKey(KeyEvent::KEYCODE_SEMICOLON));
    EXPECT_TRUE(mKcm->isPrintingKey(KeyEvent::KEYCODE_APOSTROPHE));
    EXPECT_TRUE(mKcm->isPrintingKey(KeyEvent::KEYCODE_SLASH));
    EXPECT_TRUE(mKcm->isPrintingKey(KeyEvent::KEYCODE_AT));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_NUM));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_HEADSETHOOK));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_FOCUS));
    EXPECT_TRUE(mKcm->isPrintingKey(KeyEvent::KEYCODE_PLUS));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_MENU));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_NOTIFICATION));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_SEARCH));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_MEDIA_PLAY_PAUSE));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_MEDIA_STOP));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_MEDIA_NEXT));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_MEDIA_PREVIOUS));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_MEDIA_REWIND));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_MEDIA_FAST_FORWARD));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_MUTE));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_PAGE_UP));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_PAGE_DOWN));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_PICTSYMBOLS));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_SWITCH_CHARSET));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_BUTTON_A));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_BUTTON_B));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_BUTTON_C));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_BUTTON_X));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_BUTTON_Y));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_BUTTON_Z));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_BUTTON_L1));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_BUTTON_R1));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_BUTTON_L2));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_BUTTON_R2));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_BUTTON_THUMBL));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_BUTTON_THUMBR));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_BUTTON_START));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_BUTTON_SELECT));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_BUTTON_MODE));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_ESCAPE));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_FORWARD_DEL));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_CTRL_LEFT));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_CTRL_RIGHT));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_CAPS_LOCK));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_SCROLL_LOCK));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_META_LEFT));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_META_RIGHT));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_FUNCTION));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_SYSRQ));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_BREAK));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_MOVE_HOME));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_MOVE_END));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_INSERT));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_FORWARD));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_MEDIA_PLAY));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_MEDIA_PAUSE));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_MEDIA_CLOSE));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_MEDIA_EJECT));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_MEDIA_RECORD));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_F1));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_F2));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_F3));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_F4));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_F5));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_F6));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_F7));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_F8));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_F9));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_F10));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_F11));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_F12));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_NUM_LOCK));
    EXPECT_TRUE(mKcm->isPrintingKey(KeyEvent::KEYCODE_NUMPAD_0));
    EXPECT_TRUE(mKcm->isPrintingKey(KeyEvent::KEYCODE_NUMPAD_1));
    EXPECT_TRUE(mKcm->isPrintingKey(KeyEvent::KEYCODE_NUMPAD_2));
    EXPECT_TRUE(mKcm->isPrintingKey(KeyEvent::KEYCODE_NUMPAD_3));
    EXPECT_TRUE(mKcm->isPrintingKey(KeyEvent::KEYCODE_NUMPAD_4));
    EXPECT_TRUE(mKcm->isPrintingKey(KeyEvent::KEYCODE_NUMPAD_5));
    EXPECT_TRUE(mKcm->isPrintingKey(KeyEvent::KEYCODE_NUMPAD_6));
    EXPECT_TRUE(mKcm->isPrintingKey(KeyEvent::KEYCODE_NUMPAD_7));
    EXPECT_TRUE(mKcm->isPrintingKey(KeyEvent::KEYCODE_NUMPAD_8));
    EXPECT_TRUE(mKcm->isPrintingKey(KeyEvent::KEYCODE_NUMPAD_9));
    EXPECT_TRUE(mKcm->isPrintingKey(KeyEvent::KEYCODE_NUMPAD_DIVIDE));
    EXPECT_TRUE(mKcm->isPrintingKey(KeyEvent::KEYCODE_NUMPAD_MULTIPLY));
    EXPECT_TRUE(mKcm->isPrintingKey(KeyEvent::KEYCODE_NUMPAD_SUBTRACT));
    EXPECT_TRUE(mKcm->isPrintingKey(KeyEvent::KEYCODE_NUMPAD_ADD));
    EXPECT_TRUE(mKcm->isPrintingKey(KeyEvent::KEYCODE_NUMPAD_DOT));
    EXPECT_TRUE(mKcm->isPrintingKey(KeyEvent::KEYCODE_NUMPAD_COMMA));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_NUMPAD_ENTER));
    EXPECT_TRUE(mKcm->isPrintingKey(KeyEvent::KEYCODE_NUMPAD_EQUALS));
    EXPECT_TRUE(mKcm->isPrintingKey(KeyEvent::KEYCODE_NUMPAD_LEFT_PAREN));
    EXPECT_TRUE(mKcm->isPrintingKey(KeyEvent::KEYCODE_NUMPAD_RIGHT_PAREN));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_VOLUME_MUTE));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_INFO));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_CHANNEL_UP));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_CHANNEL_DOWN));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_ZOOM_IN));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_ZOOM_OUT));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_TV));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_WINDOW));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_GUIDE));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_DVR));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_BOOKMARK));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_CAPTIONS));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_SETTINGS));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_TV_POWER));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_TV_INPUT));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_STB_POWER));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_STB_INPUT));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_AVR_POWER));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_AVR_INPUT));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_PROG_RED));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_PROG_GREEN));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_PROG_YELLOW));
    EXPECT_FALSE(mKcm->isPrintingKey(KeyEvent::KEYCODE_PROG_BLUE));
}

TEST_F(KeyCharacterMapCts, GetMatchNull) {
    /* android-36 KeyCharacterMap.java:532-535: chars == null throws. The port's
     * pointer+count signature carries the null array as nullptr; invalid_argument
     * is the house IllegalArgumentException translation. */
    EXPECT_THROW(mKcm->getMatch(KeyEvent::KEYCODE_A, nullptr, 0, 0), std::invalid_argument);
}

TEST_F(KeyCharacterMapCts, GetMatchMetaStateNull) {
    /* android-36 KeyCharacterMap.java:532-535 (metaState form). */
    EXPECT_THROW(mKcm->getMatch(KeyEvent::KEYCODE_A, nullptr, 0, KeyEvent::META_SHIFT_ON),
                 std::invalid_argument);
}

TEST_F(KeyCharacterMapCts, GetEventsNull) {
    /* android-36 KeyCharacterMap.java:690-694: chars == null throws. */
    std::vector<KeyEvent> events;
    EXPECT_THROW(mKcm->getEvents(0, nullptr, 0, events), std::invalid_argument);
}

TEST_F(KeyCharacterMapCts, GetKeyData) {
    /* android-36 KeyCharacterMapTest.java testGetKeyData. java:648-651's
     * "meta.length < 4 throws" leg has no C++ expression (KeyData.meta is a
     * fixed char[4]); the filler and the deviceHasKey(s) shape are ported. */
    KeyCharacterMap::KeyData result;
    EXPECT_FALSE(mKcm->getKeyData(KeyEvent::KEYCODE_HOME, result));
    EXPECT_TRUE(mKcm->getKeyData(KeyEvent::KEYCODE_0, result));
    EXPECT_EQ(48, result.meta[0]);

    EXPECT_TRUE(KeyCharacterMap::deviceHasKey(KeyEvent::KEYCODE_0));
    const std::vector<int> keyChar = {KeyEvent::KEYCODE_0, KeyEvent::KEYCODE_1,
                                      KeyEvent::KEYCODE_3};
    const std::vector<bool> keys = KeyCharacterMap::deviceHasKeys(keyChar);
    EXPECT_EQ(keyChar.size(), keys.size());
}

TEST_F(KeyCharacterMapCts, GetDeadChar) {
    /* android-36 KeyCharacterMapTest.java testGetDeadChar: the stroke modifier's
     * non-standard pairs plus the NFC grave compositions. */
    EXPECT_EQ(0x0110, KeyCharacterMap::getDeadChar('-', 'D'));
    EXPECT_EQ(0x01E4, KeyCharacterMap::getDeadChar('-', 'G'));
    EXPECT_EQ(0x0126, KeyCharacterMap::getDeadChar('-', 'H'));
    EXPECT_EQ(0x0197, KeyCharacterMap::getDeadChar('-', 'I'));
    EXPECT_EQ(0x0141, KeyCharacterMap::getDeadChar('-', 'L'));
    EXPECT_EQ(0x00D8, KeyCharacterMap::getDeadChar('-', 'O'));
    EXPECT_EQ(0x0166, KeyCharacterMap::getDeadChar('-', 'T'));
    EXPECT_EQ(0x0111, KeyCharacterMap::getDeadChar('-', 'd'));
    EXPECT_EQ(0x01E5, KeyCharacterMap::getDeadChar('-', 'g'));
    EXPECT_EQ(0x0127, KeyCharacterMap::getDeadChar('-', 'h'));
    EXPECT_EQ(0x0268, KeyCharacterMap::getDeadChar('-', 'i'));
    EXPECT_EQ(0x0142, KeyCharacterMap::getDeadChar('-', 'l'));
    EXPECT_EQ(0x00F8, KeyCharacterMap::getDeadChar('-', 'o'));
    EXPECT_EQ(0x0167, KeyCharacterMap::getDeadChar('-', 't'));
    EXPECT_EQ(0x00E0, KeyCharacterMap::getDeadChar('`', 'a'));
    EXPECT_EQ(0x00C0, KeyCharacterMap::getDeadChar('`', 'A'));
    EXPECT_EQ(0x00E8, KeyCharacterMap::getDeadChar('`', 'e'));
    EXPECT_EQ(0x00C8, KeyCharacterMap::getDeadChar('`', 'E'));
    /* java:599-601: the accent's combining char, and the identity/space arms. */
    EXPECT_EQ(0x0300, KeyCharacterMap::getCombiningChar('`'));
    EXPECT_EQ(0x0301, KeyCharacterMap::getCombiningChar('\''));
    EXPECT_EQ(0, KeyCharacterMap::getCombiningChar('a'));
    EXPECT_EQ(0x02CB, KeyCharacterMap::getDeadChar(0x02CB, 0x02CB));
    EXPECT_EQ(0x02CB, KeyCharacterMap::getDeadChar(0x02CB, ' '));
}

}  // namespace
