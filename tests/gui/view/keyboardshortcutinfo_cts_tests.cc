// Port of AOSP CTS KeyboardShortcutInfoTest
// (cts/tests/tests/view/src/android/view/cts/KeyboardShortcutInfoTest.java).
//
// The class is ported (src/gui/view/keyboardshortcutinfo.{h,cc}, all four
// android-36 constructors). Translation notes:
//  - CharSequence label maps to std::string; Character.MIN_VALUE maps to '\0'.
//  - assertNotNull(info): the case constructs the object on the stack, so the
//    construction itself carries the assertion.
//  - AOSP IllegalArgumentException (checkArgument) maps to
//    std::invalid_argument in the port.
//  - The parcel cases stay skipped: the port's Parcel is write-marker-only
//    (Parcel::writeInt is a no-op and reads return nothing, parcel.cc:77-79),
//    so the CREATOR round-trip has nothing to assert; the CTS bodies carry no
//    write-side assertions that could run live.
#include <gtest/gtest.h>

#include <stdexcept>
#include <string>

#include <view/keyboardshortcutinfo.h>
#include <view/keyevent.h>

using namespace cdroid;

namespace {

class KeyboardShortcutInfoCts : public testing::Test {};

const std::string TEST_LABEL = "Test Label";
constexpr char TEST_BASE_CHARACTER = 't';
constexpr int TEST_KEYCODE = KeyEvent::KEYCODE_T;
constexpr int TEST_MODIFIERS = KeyEvent::META_ALT_ON | KeyEvent::META_CTRL_ON;

TEST_F(KeyboardShortcutInfoCts, testCharacterConstructor) {
    KeyboardShortcutInfo info(TEST_LABEL, TEST_BASE_CHARACTER, TEST_MODIFIERS);
    EXPECT_EQ(TEST_LABEL, info.getLabel());
    EXPECT_EQ(TEST_BASE_CHARACTER, info.getBaseCharacter());
    EXPECT_EQ(KeyEvent::KEYCODE_UNKNOWN, info.getKeycode());
    EXPECT_EQ(TEST_MODIFIERS, info.getModifiers());
    EXPECT_EQ(0, info.describeContents());
}

TEST_F(KeyboardShortcutInfoCts, testKeycodeConstructor) {
    KeyboardShortcutInfo info(TEST_LABEL, TEST_KEYCODE, TEST_MODIFIERS);
    EXPECT_EQ(TEST_LABEL, info.getLabel());
    // Character.MIN_VALUE
    EXPECT_EQ('\0', info.getBaseCharacter());
    EXPECT_EQ(TEST_KEYCODE, info.getKeycode());
    EXPECT_EQ(TEST_MODIFIERS, info.getModifiers());
    EXPECT_EQ(0, info.describeContents());
}

// AOSP expects IllegalArgumentException for Character.MIN_VALUE.
TEST_F(KeyboardShortcutInfoCts, testConstructorChecksBaseCharacter) {
    EXPECT_THROW((KeyboardShortcutInfo(TEST_LABEL, '\0', TEST_MODIFIERS)),
            std::invalid_argument);
}

// AOSP expects IllegalArgumentException for keycode < KEYCODE_UNKNOWN.
TEST_F(KeyboardShortcutInfoCts, testConstructorChecksKeycode) {
    EXPECT_THROW((KeyboardShortcutInfo(TEST_LABEL, KeyEvent::KEYCODE_UNKNOWN - 1,
            TEST_MODIFIERS)), std::invalid_argument);
}

// CTS :79 — Parcel got a real byte buffer (6fcd0f9d3), so the
// writeToParcel + createFromParcel round-trip runs live now.
TEST_F(KeyboardShortcutInfoCts, testWriteToParcelAndReadCharacter) {
    Parcel* dest = Parcel::obtain();
    KeyboardShortcutInfo info(TEST_LABEL, TEST_BASE_CHARACTER, TEST_MODIFIERS);
    info.writeToParcel(*dest, 0);

    dest->setDataPosition(0);
    std::unique_ptr<KeyboardShortcutInfo> result(
            KeyboardShortcutInfo::createFromParcel(*dest));

    EXPECT_EQ(TEST_LABEL, result->getLabel());
    EXPECT_EQ(TEST_BASE_CHARACTER, result->getBaseCharacter());
    EXPECT_EQ(KeyEvent::KEYCODE_UNKNOWN, result->getKeycode());
    EXPECT_EQ(TEST_MODIFIERS, result->getModifiers());
    dest->recycle();
}

// CTS :95.
TEST_F(KeyboardShortcutInfoCts, testWriteToParcelAndReadKeycode) {
    Parcel* dest = Parcel::obtain();
    KeyboardShortcutInfo info(TEST_LABEL, TEST_KEYCODE, TEST_MODIFIERS);
    info.writeToParcel(*dest, 0);

    dest->setDataPosition(0);
    std::unique_ptr<KeyboardShortcutInfo> result(
            KeyboardShortcutInfo::createFromParcel(*dest));

    EXPECT_EQ(TEST_LABEL, result->getLabel());
    EXPECT_EQ((char)0, result->getBaseCharacter());   // Character.MIN_VALUE
    EXPECT_EQ(TEST_KEYCODE, result->getKeycode());
    EXPECT_EQ(TEST_MODIFIERS, result->getModifiers());
    dest->recycle();
}

}  // namespace
