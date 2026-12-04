// Port of AOSP CTS MenuTest
// (cts/tests/tests/view/src/android/view/cts/MenuTest.java): shortcut
// trigger / isShortcutKey matching with modifiers, shortcut getters.
//
// Setup translation (per the MenuInflaterCts precedent): the AOSP activity's
// PopupMenu.getMenu() MenuBuilder is constructed directly, and the
// R.menu.shortcut_modifiers fixture (four items with alphabetic shortcuts +
// CTRL/SHIFT modifier attributes; absent modifiers default to CTRL) is
// rebuilt in code — the item ids stand for R.id.no_modifiers and siblings.
// The activity's handleMenuItem onClick tracker (which records the last
// clicked item id) is a per-item OnMenuItemClickListener recording into a
// shared struct.
//
// (History: the isShortcutKey/performShortcut cases were expected reds while
// MenuBuilder's shortcut matching sat #if 0'd; the machinery is ported now
// (36 MenuBuilder.java:833-923) and they run green. Old ledger line:) The port's
// MenuBuilder::findItemsWithShortcutForKey body is #if 0'd out
// (src/gui/menu/menubuilder.cc:555-620), so no shortcut ever matches — the
// AOSP KeyData-based matching (MenuBuilder.findItemsWithShortcutForKey /
// findItemWithShortcutForKey) still needs a real port. The Mockito-free
// getter round-trip (testGetShortcutModifiers) is expected green.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <guienvironment.h>
#include <menu/menubuilder.h>
#include <menu/menuinflater.h>
#include <menu/menuitem.h>
#include <view/keyevent.h>
#include <core/systemclock.h>
#include "R.h"

using namespace cdroid;

namespace {

// Fixture ids standing for R.id.no_modifiers / default_modifiers /
// single_modifier / multiple_modifiers (values are opaque).
constexpr int ID_NO_MODIFIERS = 0x1001;
constexpr int ID_DEFAULT_MODIFIERS = 0x1002;
constexpr int ID_SINGLE_MODIFIER = 0x1003;
constexpr int ID_MULTIPLE_MODIFIERS = 0x1004;

// MenuTestActivity.getMenuItemIdTracker() equivalent: records the id of the
// last item whose onClick handler ran.
struct MenuItemIdTracker {
    int lastItemId = 0;
};

class MenuCts : public testing::Test {
protected:
    MenuInflater* mMenuInflater = nullptr;
    MenuBuilder* mMenu = nullptr;
    MenuItemIdTracker mTracker;

    void SetUp() override {
        mMenuInflater = new MenuInflater(&App::getInstance());
        mMenu = new MenuBuilder(&App::getInstance());
    }

    void TearDown() override {
        delete mMenu;
        delete mMenuInflater;
        pumpFor(50);
    }

    // AOSP: new KeyEvent(downTime, downTime, ACTION_DOWN, keyCode, 0, meta).
    static KeyEvent* generateKeyEvent(int keyCodeToSend, int metaState) {
        int64_t downTime = SystemClock::uptimeMillis();
        return KeyEvent::obtain(downTime, downTime, KeyEvent::ACTION_DOWN,
                keyCodeToSend, 0, metaState, 0, 0, 0, 0);
    }

    // Wires the activity onClick handler (handleMenuItem records the item id)
    // onto a code-built item.
    void trackClicks(MenuItem* item) {
        item->setOnMenuItemClickListener([this](MenuItem& clicked) {
            mTracker.lastItemId = clicked.getItemId();
            return true;
        });
    }
};

TEST_F(MenuCts, testPerformShortcut) {
    // AOSP inflates R.menu.shortcut_modifiers; identical fixture in code.
    trackClicks(&(mMenu->add(0, ID_NO_MODIFIERS, 0, "no_modifiers")
            ->setAlphabeticShortcut('a', KeyEvent::META_CTRL_ON)));
    trackClicks(&(mMenu->add(0, ID_DEFAULT_MODIFIERS, 0, "default_modifiers")
            ->setAlphabeticShortcut('b', KeyEvent::META_CTRL_ON)));
    trackClicks(&(mMenu->add(0, ID_SINGLE_MODIFIER, 0, "single_modifier")
            ->setAlphabeticShortcut('c', KeyEvent::META_SHIFT_ON)));
    trackClicks(&(mMenu->add(0, ID_MULTIPLE_MODIFIERS, 0, "multiple_modifiers")
            ->setAlphabeticShortcut('d',
                    KeyEvent::META_CTRL_ON | KeyEvent::META_SHIFT_ON)));
    mMenu->setQwertyMode(true);

    // Test shortcut trigger in case of no modifier
    KeyEvent* keyEventToSend = generateKeyEvent(KeyEvent::KEYCODE_A,
            KeyEvent::META_CTRL_ON);
    EXPECT_TRUE(mMenu->performShortcut(KeyEvent::KEYCODE_A, *keyEventToSend, 0));
    EXPECT_EQ(mTracker.lastItemId, mMenu->findItem(ID_NO_MODIFIERS)->getItemId());
    keyEventToSend->recycle();

    // Test shortcut trigger in case of default modifier
    keyEventToSend = generateKeyEvent(KeyEvent::KEYCODE_B, KeyEvent::META_CTRL_ON);
    EXPECT_TRUE(mMenu->performShortcut(KeyEvent::KEYCODE_B, *keyEventToSend, 0));
    EXPECT_EQ(mTracker.lastItemId,
            mMenu->findItem(ID_DEFAULT_MODIFIERS)->getItemId());
    keyEventToSend->recycle();

    // Test shortcut trigger in case of non-default single modifier
    keyEventToSend = generateKeyEvent(KeyEvent::KEYCODE_C, KeyEvent::META_SHIFT_ON);
    EXPECT_TRUE(mMenu->performShortcut(KeyEvent::KEYCODE_C, *keyEventToSend, 0));
    EXPECT_EQ(mTracker.lastItemId, mMenu->findItem(ID_SINGLE_MODIFIER)->getItemId());
    keyEventToSend->recycle();

    // Test shortcut trigger in case of multiple modifiers
    keyEventToSend = generateKeyEvent(KeyEvent::KEYCODE_D,
            KeyEvent::META_CTRL_ON | KeyEvent::META_SHIFT_ON);
    EXPECT_TRUE(mMenu->performShortcut(KeyEvent::KEYCODE_D, *keyEventToSend, 0));
    EXPECT_EQ(mTracker.lastItemId,
            mMenu->findItem(ID_MULTIPLE_MODIFIERS)->getItemId());
    keyEventToSend->recycle();

    // Test no shortcut trigger in case of incorrect modifier
    keyEventToSend = generateKeyEvent(KeyEvent::KEYCODE_E, KeyEvent::META_CTRL_ON);
    EXPECT_FALSE(mMenu->performShortcut(KeyEvent::KEYCODE_E, *keyEventToSend, 0));
    keyEventToSend->recycle();
}

TEST_F(MenuCts, testSetShortcutWithAlpha) {
    mMenu->setQwertyMode(true);
    // Test default modifier (CTRL) when unspecified in setShortcut
    mMenu->add(0, 0, 0, "test")->setShortcut('2', 'a');
    KeyEvent* ctrlA = generateKeyEvent(KeyEvent::KEYCODE_A, KeyEvent::META_CTRL_ON);
    KeyEvent* shiftA = generateKeyEvent(KeyEvent::KEYCODE_A, KeyEvent::META_SHIFT_ON);
    KeyEvent* ctrlB = generateKeyEvent(KeyEvent::KEYCODE_B, KeyEvent::META_CTRL_ON);
    EXPECT_TRUE(mMenu->isShortcutKey(KeyEvent::KEYCODE_A, *ctrlA));
    EXPECT_FALSE(mMenu->isShortcutKey(KeyEvent::KEYCODE_A, *shiftA));
    EXPECT_FALSE(mMenu->isShortcutKey(KeyEvent::KEYCODE_B, *ctrlB));
    ctrlA->recycle();
    shiftA->recycle();
    ctrlB->recycle();

    // Test setShortcut with modifier
    mMenu->add(0, 0, 0, "test")->setShortcut('3', 'b',
            KeyEvent::META_ALT_ON, KeyEvent::META_ALT_ON);
    KeyEvent* altB = generateKeyEvent(KeyEvent::KEYCODE_B, KeyEvent::META_ALT_ON);
    ctrlB = generateKeyEvent(KeyEvent::KEYCODE_B, KeyEvent::META_CTRL_ON);
    KeyEvent* altC = generateKeyEvent(KeyEvent::KEYCODE_C, KeyEvent::META_ALT_ON);
    EXPECT_TRUE(mMenu->isShortcutKey(KeyEvent::KEYCODE_B, *altB));
    EXPECT_FALSE(mMenu->isShortcutKey(KeyEvent::KEYCODE_B, *ctrlB));
    EXPECT_FALSE(mMenu->isShortcutKey(KeyEvent::KEYCODE_C, *altC));
    altB->recycle();
    ctrlB->recycle();
    altC->recycle();
}

TEST_F(MenuCts, testSetShortcutWithNumeric) {
    mMenu->setQwertyMode(false);
    // Test default modifier (CTRL) when unspecified in setShortcut
    mMenu->add(0, 0, 0, "test")->setShortcut('2', 'a');
    KeyEvent* ctrl2 = generateKeyEvent(KeyEvent::KEYCODE_2, KeyEvent::META_CTRL_ON);
    KeyEvent* alt2 = generateKeyEvent(KeyEvent::KEYCODE_2, KeyEvent::META_ALT_ON);
    KeyEvent* ctrl3 = generateKeyEvent(KeyEvent::KEYCODE_3, KeyEvent::META_CTRL_ON);
    EXPECT_TRUE(mMenu->isShortcutKey(KeyEvent::KEYCODE_2, *ctrl2));
    EXPECT_FALSE(mMenu->isShortcutKey(KeyEvent::KEYCODE_2, *alt2));
    EXPECT_FALSE(mMenu->isShortcutKey(KeyEvent::KEYCODE_3, *ctrl3));
    ctrl2->recycle();
    alt2->recycle();
    ctrl3->recycle();

    // Test setShortcut with modifier
    mMenu->add(0, 0, 0, "test")->setShortcut('3', 'b',
            KeyEvent::META_ALT_ON, KeyEvent::META_ALT_ON);
    KeyEvent* alt3 = generateKeyEvent(KeyEvent::KEYCODE_3, KeyEvent::META_ALT_ON);
    ctrl3 = generateKeyEvent(KeyEvent::KEYCODE_3, KeyEvent::META_CTRL_ON);
    KeyEvent* alt4 = generateKeyEvent(KeyEvent::KEYCODE_4, KeyEvent::META_ALT_ON);
    EXPECT_TRUE(mMenu->isShortcutKey(KeyEvent::KEYCODE_3, *alt3));
    EXPECT_FALSE(mMenu->isShortcutKey(KeyEvent::KEYCODE_3, *ctrl3));
    EXPECT_FALSE(mMenu->isShortcutKey(KeyEvent::KEYCODE_4, *alt4));
    alt3->recycle();
    ctrl3->recycle();
    alt4->recycle();
}

TEST_F(MenuCts, testSetAlphabeticShortcut) {
    mMenu->setQwertyMode(true);
    // Test default modifier when unspecified in setAlphabeticShortcut
    mMenu->add(0, 0, 0, "test")->setAlphabeticShortcut('a');
    KeyEvent* ctrlA = generateKeyEvent(KeyEvent::KEYCODE_A, KeyEvent::META_CTRL_ON);
    KeyEvent* shiftA = generateKeyEvent(KeyEvent::KEYCODE_A, KeyEvent::META_SHIFT_ON);
    KeyEvent* ctrlB = generateKeyEvent(KeyEvent::KEYCODE_B, KeyEvent::META_CTRL_ON);
    EXPECT_TRUE(mMenu->isShortcutKey(KeyEvent::KEYCODE_A, *ctrlA));
    EXPECT_FALSE(mMenu->isShortcutKey(KeyEvent::KEYCODE_A, *shiftA));
    EXPECT_FALSE(mMenu->isShortcutKey(KeyEvent::KEYCODE_B, *ctrlB));
    ctrlA->recycle();
    shiftA->recycle();
    ctrlB->recycle();

    // Test setAlphabeticShortcut with single modifier
    mMenu->add(0, 0, 0, "test")->setAlphabeticShortcut('b', KeyEvent::META_ALT_ON);
    KeyEvent* altB = generateKeyEvent(KeyEvent::KEYCODE_B, KeyEvent::META_ALT_ON);
    ctrlB = generateKeyEvent(KeyEvent::KEYCODE_B, KeyEvent::META_CTRL_ON);
    KeyEvent* altC = generateKeyEvent(KeyEvent::KEYCODE_C, KeyEvent::META_ALT_ON);
    EXPECT_TRUE(mMenu->isShortcutKey(KeyEvent::KEYCODE_B, *altB));
    EXPECT_FALSE(mMenu->isShortcutKey(KeyEvent::KEYCODE_B, *ctrlB));
    EXPECT_FALSE(mMenu->isShortcutKey(KeyEvent::KEYCODE_C, *altC));
    altB->recycle();
    ctrlB->recycle();
    altC->recycle();

    // Test setAlphabeticShortcut with multiple modifiers
    mMenu->add(0, 0, 0, "test")->setAlphabeticShortcut('c',
            KeyEvent::META_ALT_ON | KeyEvent::META_SHIFT_ON);
    KeyEvent* altShiftC = generateKeyEvent(KeyEvent::KEYCODE_C,
            KeyEvent::META_ALT_ON | KeyEvent::META_SHIFT_ON);
    KeyEvent* ctrlShiftC = generateKeyEvent(KeyEvent::KEYCODE_C,
            KeyEvent::META_CTRL_ON | KeyEvent::META_SHIFT_ON);
    KeyEvent* altShiftD = generateKeyEvent(KeyEvent::KEYCODE_D,
            KeyEvent::META_ALT_ON | KeyEvent::META_SHIFT_ON);
    EXPECT_TRUE(mMenu->isShortcutKey(KeyEvent::KEYCODE_C, *altShiftC));
    EXPECT_FALSE(mMenu->isShortcutKey(KeyEvent::KEYCODE_C, *ctrlShiftC));
    EXPECT_FALSE(mMenu->isShortcutKey(KeyEvent::KEYCODE_D, *altShiftD));
    altShiftC->recycle();
    ctrlShiftC->recycle();
    altShiftD->recycle();
}

TEST_F(MenuCts, testSetNumericShortcut) {
    mMenu->setQwertyMode(false);
    // Test default modifier when unspecified in setNumericShortcut
    mMenu->add(0, 0, 0, "test")->setNumericShortcut('2');
    KeyEvent* ctrl2 = generateKeyEvent(KeyEvent::KEYCODE_2, KeyEvent::META_CTRL_ON);
    KeyEvent* alt2 = generateKeyEvent(KeyEvent::KEYCODE_2, KeyEvent::META_ALT_ON);
    KeyEvent* ctrl3 = generateKeyEvent(KeyEvent::KEYCODE_3, KeyEvent::META_CTRL_ON);
    EXPECT_TRUE(mMenu->isShortcutKey(KeyEvent::KEYCODE_2, *ctrl2));
    EXPECT_FALSE(mMenu->isShortcutKey(KeyEvent::KEYCODE_2, *alt2));
    EXPECT_FALSE(mMenu->isShortcutKey(KeyEvent::KEYCODE_3, *ctrl3));
    ctrl2->recycle();
    alt2->recycle();
    ctrl3->recycle();

    // Test setNumericShortcut with single modifier
    mMenu->add(0, 0, 0, "test")->setNumericShortcut('3', KeyEvent::META_ALT_ON);
    KeyEvent* alt3 = generateKeyEvent(KeyEvent::KEYCODE_3, KeyEvent::META_ALT_ON);
    ctrl3 = generateKeyEvent(KeyEvent::KEYCODE_3, KeyEvent::META_CTRL_ON);
    KeyEvent* alt4 = generateKeyEvent(KeyEvent::KEYCODE_4, KeyEvent::META_ALT_ON);
    EXPECT_TRUE(mMenu->isShortcutKey(KeyEvent::KEYCODE_3, *alt3));
    EXPECT_FALSE(mMenu->isShortcutKey(KeyEvent::KEYCODE_3, *ctrl3));
    EXPECT_FALSE(mMenu->isShortcutKey(KeyEvent::KEYCODE_4, *alt4));
    alt3->recycle();
    ctrl3->recycle();
    alt4->recycle();

    // Test setNumericShortcut with multiple modifiers
    mMenu->add(0, 0, 0, "test")->setNumericShortcut('4',
            KeyEvent::META_ALT_ON | KeyEvent::META_SHIFT_ON);
    KeyEvent* altShift4 = generateKeyEvent(KeyEvent::KEYCODE_4,
            KeyEvent::META_ALT_ON | KeyEvent::META_SHIFT_ON);
    KeyEvent* ctrlShift4 = generateKeyEvent(KeyEvent::KEYCODE_4,
            KeyEvent::META_CTRL_ON | KeyEvent::META_SHIFT_ON);
    KeyEvent* altShift5 = generateKeyEvent(KeyEvent::KEYCODE_5,
            KeyEvent::META_ALT_ON | KeyEvent::META_SHIFT_ON);
    EXPECT_TRUE(mMenu->isShortcutKey(KeyEvent::KEYCODE_4, *altShift4));
    EXPECT_FALSE(mMenu->isShortcutKey(KeyEvent::KEYCODE_4, *ctrlShift4));
    EXPECT_FALSE(mMenu->isShortcutKey(KeyEvent::KEYCODE_5, *altShift5));
    altShift4->recycle();
    ctrlShift4->recycle();
    altShift5->recycle();
}

TEST_F(MenuCts, testGetShortcutModifiers) {
    MenuItem* item = mMenu->add(0, 0, 0, "test");
    // Test shortcut getters and setters
    item->setShortcut('2', 'a', KeyEvent::META_ALT_ON,
            KeyEvent::META_CTRL_ON | KeyEvent::META_SHIFT_ON);
    EXPECT_EQ('2', item->getNumericShortcut());
    EXPECT_EQ(KeyEvent::META_ALT_ON, item->getNumericModifiers());
    EXPECT_EQ('a', item->getAlphabeticShortcut());
    EXPECT_EQ(KeyEvent::META_CTRL_ON | KeyEvent::META_SHIFT_ON,
            item->getAlphabeticModifiers());
}

TEST_F(MenuCts, testIsShortcutWithBackspace) {
    mMenu->setQwertyMode(true);
    mMenu->add(0, 0, 0, "test")->setShortcut('2', '\b');
    KeyEvent* delCtrl = generateKeyEvent(KeyEvent::KEYCODE_DEL, KeyEvent::META_CTRL_ON);
    EXPECT_TRUE(mMenu->isShortcutKey(KeyEvent::KEYCODE_DEL, *delCtrl));
    delCtrl->recycle();
}

TEST_F(MenuCts, testIsShortcutWithNewline) {
    mMenu->setQwertyMode(true);
    mMenu->add(0, 0, 0, "test")->setShortcut('2', '\n');
    KeyEvent* enterCtrl = generateKeyEvent(KeyEvent::KEYCODE_ENTER,
            KeyEvent::META_CTRL_ON);
    EXPECT_TRUE(mMenu->isShortcutKey(KeyEvent::KEYCODE_ENTER, *enterCtrl));
    enterCtrl->recycle();
}

}  // namespace
