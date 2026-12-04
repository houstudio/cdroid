// Port of AOSP CTS KeyboardShortcutGroupTest
// (cts/tests/tests/view/src/android/view/cts/KeyboardShortcutGroupTest.java).
//
// The class is ported (src/gui/view/keyboardshortcutgroup.{h,cc}, all four
// android-36 constructors incl. the system/packagename forms). Translation
// notes:
//  - CharSequence label maps to std::string; List<KeyboardShortcutInfo> maps
//    to std::vector<KeyboardShortcutInfo> stored BY VALUE (AOSP's ArrayList
//    holds references), so assertEquals(TEST_ITEMS, group.getItems()) - which
//    relies on list-copy + reference identity - maps to a size + per-element
//    field comparison (expectItemsEqual below).
//  - assertNotNull(group.getItems()): the port's getItems returns a reference
//    (always valid), so the AOSP null check has no equivalent to fail; the
//    remaining assertions carry the case.
//  - The null-items NPE case and the parcel case stay skipped (see their
//    skip messages).
#include <gtest/gtest.h>

#include <cstddef>
#include <string>
#include <vector>

#include <view/keyboardshortcutgroup.h>
#include <view/keyboardshortcutinfo.h>
#include <view/keyevent.h>

using namespace cdroid;

namespace {

class KeyboardShortcutGroupCts : public testing::Test {};

const std::string TEST_LABEL = "Test Group Label";

// CTS TEST_ITEMS static initializer (values instead of references; see the
// file header).
std::vector<KeyboardShortcutInfo> makeTestItems() {
    std::vector<KeyboardShortcutInfo> items;
    items.emplace_back("Item 1", KeyEvent::KEYCODE_U, KeyEvent::META_CTRL_ON);
    items.emplace_back("Item 2", KeyEvent::KEYCODE_F, KeyEvent::META_CTRL_ON);
    return items;
}

// assertEquals(List, List) with value-stored items: AOSP List.equals is
// element-wise over the same references the ctor copied; the port copies the
// values, so equality maps to size + per-element field comparison.
void expectItemsEqual(const std::vector<KeyboardShortcutInfo>& expected,
        const std::vector<KeyboardShortcutInfo>& actual) {
    ASSERT_EQ(expected.size(), actual.size());
    for (size_t i = 0; i < expected.size(); i++) {
        EXPECT_EQ(expected[i].getLabel(), actual[i].getLabel());
        EXPECT_EQ(expected[i].getKeycode(), actual[i].getKeycode());
        EXPECT_EQ(expected[i].getBaseCharacter(), actual[i].getBaseCharacter());
        EXPECT_EQ(expected[i].getModifiers(), actual[i].getModifiers());
    }
}

TEST_F(KeyboardShortcutGroupCts, testConstructor) {
    const std::vector<KeyboardShortcutInfo> TEST_ITEMS = makeTestItems();
    KeyboardShortcutGroup group(TEST_LABEL, TEST_ITEMS);

    EXPECT_EQ(TEST_LABEL, group.getLabel());
    expectItemsEqual(TEST_ITEMS, group.getItems());
    EXPECT_FALSE(group.isSystemGroup());
    EXPECT_EQ(0, group.describeContents());
}

TEST_F(KeyboardShortcutGroupCts, testShortConstructor) {
    KeyboardShortcutGroup group(TEST_LABEL);

    EXPECT_EQ(TEST_LABEL, group.getLabel());
    // assertNotNull(group.getItems()): getItems returns a reference (see the
    // file header) - the AOSP null check cannot fail here.
    EXPECT_FALSE(group.isSystemGroup());
    EXPECT_EQ(0, group.describeContents());
}

TEST_F(KeyboardShortcutGroupCts, testSystemConstructor) {
    const std::vector<KeyboardShortcutInfo> TEST_ITEMS = makeTestItems();
    KeyboardShortcutGroup group(TEST_LABEL, TEST_ITEMS, true);

    EXPECT_EQ(TEST_LABEL, group.getLabel());
    expectItemsEqual(TEST_ITEMS, group.getItems());
    EXPECT_TRUE(group.isSystemGroup());
    EXPECT_EQ(0, group.describeContents());
}

TEST_F(KeyboardShortcutGroupCts, testSystemShortConstructor) {
    KeyboardShortcutGroup group(TEST_LABEL, true);

    EXPECT_EQ(TEST_LABEL, group.getLabel());
    // assertNotNull(group.getItems()): see testShortConstructor.
    EXPECT_TRUE(group.isSystemGroup());
    EXPECT_EQ(0, group.describeContents());
}

TEST_F(KeyboardShortcutGroupCts, testConstructorChecksList) {
    GTEST_SKIP() << "KeyboardShortcutGroup is ported, but its items parameter "
                    "is a const std::vector<KeyboardShortcutInfo>& - a null "
                    "list (AOSP NullPointerException from checkNotNull, "
                    "KeyboardShortcutGroup.java:46) is structurally "
                    "unrepresentable through a reference; no null can be "
                    "passed to the ctor";
}

TEST_F(KeyboardShortcutGroupCts, testAddItem) {
    const std::vector<KeyboardShortcutInfo> TEST_ITEMS = makeTestItems();
    KeyboardShortcutGroup group(TEST_LABEL, TEST_ITEMS);

    group.addItem(KeyboardShortcutInfo(
            "Additional item", KeyEvent::KEYCODE_P, KeyEvent::META_CTRL_ON));

    const size_t newSize = group.getItems().size();
    EXPECT_EQ(TEST_ITEMS.size() + 1, newSize);
    EXPECT_EQ("Additional item", group.getItems().at(newSize - 1).getLabel());
}

TEST_F(KeyboardShortcutGroupCts, testWriteToParcelAndRead) {
    GTEST_SKIP() << "KeyboardShortcutGroup is ported, but its parcel face is "
                    "write-marker-only (Parcel::writeInt is a no-op stub, "
                    "readCharSequence returns an empty string and the typed "
                    "item list has no wire format, parcel.cc:77-79 / "
                    "keyboardshortcutgroup.cc:29-36) - the CTS "
                    "writeToParcel + CREATOR.createFromParcel round-trip "
                    "assertions have no read side to run against; the CTS "
                    "body carries no write-side assertions";
}

}  // namespace
