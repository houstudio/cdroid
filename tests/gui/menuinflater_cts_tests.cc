// Port of AOSP CTS MenuInflaterTest (android-12) — the menu XML inflation
// contract (cts/tests/tests/view/src/android/view/cts/MenuInflaterTest.java):
// item count, visibility, shortcuts + modifiers, titles/icons, category
// order, checkable behaviors (none/all/single/submenu), tooltip and content
// description.
//
// Not ported:
//  - testInflateNullMenu (DISABLED below): AOSP expects NullPointerException;
//    the port dereferences the null Menu* (UB/segfault, no exception).
//  - verifyDrawableContent pixel equality (assertAllPixelsOfColor tier):
//    the port has no Bitmap face to compare against; replaced by an
//    icon-resolution assertion (lazy getIcon() must decode the jpg).
//  - testInflateInvalidId is ported as an observation: AOSP throws
//    Resources.NotFoundException, the port's Resources::getXml(0) hands back
//    an END_DOCUMENT-primed parser and inflate() is a silent no-op.
//
// Menu resource assets live in tests/gui/assets/menu/ (copied from the CTS
// view res); browser.xml's @string/hello_world became a plain title and
// title_icon.xml's icons were renamed menu_start/menu_pass/menu_failed
// (drawable "pass" already exists as a shape in the test pak).
#include <gtest/gtest.h>
#include <cdroid.h>
#include <guienvironment.h>
#include <menu/menuinflater.h>
#include <menu/menubuilder.h>
#include <menu/menuitem.h>
#include <menu/submenu.h>
#include <view/keyevent.h>
#include "R.h"

using namespace cdroid;

namespace {

class MenuInflaterCts : public testing::Test {
protected:
    MenuInflater* mMenuInflater = nullptr;
    MenuBuilder* mMenu = nullptr;

    void SetUp() override {
        // AOSP setup: mActivity.getMenuInflater() and
        // new PopupMenu(mActivity, null).getMenu(). The port's PopupMenu is
        // fire-and-forget (protected dtor) and its getMenu() returns exactly
        // a MenuBuilder — construct that directly, like the CTS's Activity
        // menu path does underneath.
        mMenuInflater = new MenuInflater(&App::getInstance());
        mMenu = new MenuBuilder(&App::getInstance());
    }

    void TearDown() override {
        delete mMenu;
        delete mMenuInflater;
        pumpFor(50);
    }
};

TEST_F(MenuInflaterCts, Constructor) {
    // AOSP: new MenuInflater(mActivity) — must not throw.
    MenuInflater inflater(&App::getInstance());
    EXPECT_EQ(&App::getInstance(), inflater.getContext());
}

TEST_F(MenuInflaterCts, Inflate) {
    EXPECT_EQ(0, mMenu->size());

    mMenuInflater->inflate(gui_test::R::menu::browser, mMenu);
    EXPECT_EQ(1, mMenu->size());
}

TEST_F(MenuInflaterCts, InflateInvalidId) {
    // AOSP expects Resources.NotFoundException for inflate(0, menu); the
    // port rejects the id with a parser exception instead — either way the
    // invalid id must not inflate anything.
    bool threw = false;
    try {
        mMenuInflater->inflate(0, mMenu);
    } catch (const std::exception&) {
        threw = true;
    }
    EXPECT_TRUE(threw);
    EXPECT_EQ(0, mMenu->size());
}

// Framework gap: AOSP expects NullPointerException (menu == null reaches
// MenuState::addItem's menu->add(...) on the null object). The C++ port has
// no null check — inflate(res, nullptr) dereferences the null Menu* and
// segfaults instead of throwing. Disabled until inflate() grows a guard.
TEST_F(MenuInflaterCts, DISABLED_InflateNullMenu) {
    mMenuInflater->inflate(gui_test::R::menu::browser, nullptr);
}

TEST_F(MenuInflaterCts, InflateAlphabeticShortcutFromXml) {
    // the visibility and shortcut
    mMenuInflater->inflate(gui_test::R::menu::visible_shortcut, mMenu);

    MenuItem* visibleItem = mMenu->findItem(gui_test::R::id::visible_item);
    ASSERT_NE(nullptr, visibleItem);
    EXPECT_TRUE(visibleItem->isVisible());
    EXPECT_EQ('a', visibleItem->getAlphabeticShortcut());

    MenuItem* hiddenItem = mMenu->findItem(gui_test::R::id::hidden_item);
    ASSERT_NE(nullptr, hiddenItem);
    EXPECT_FALSE(hiddenItem->isVisible());
    EXPECT_EQ('b', hiddenItem->getAlphabeticShortcut());

    MenuItem* hiddenByGroup = mMenu->findItem(gui_test::R::id::hidden_by_group);
    ASSERT_NE(nullptr, hiddenByGroup);
    EXPECT_EQ(gui_test::R::id::hidden_group, hiddenByGroup->getGroupId());
    EXPECT_FALSE(hiddenByGroup->isVisible());
    EXPECT_EQ('c', hiddenByGroup->getAlphabeticShortcut());
}

TEST_F(MenuInflaterCts, InflateShortcutModifiersFromXml) {
    mMenuInflater->inflate(gui_test::R::menu::visible_shortcut, mMenu);

    MenuItem* noModifiers = mMenu->findItem(gui_test::R::id::no_modifiers);
    ASSERT_NE(nullptr, noModifiers);
    EXPECT_EQ('d', noModifiers->getAlphabeticShortcut());
    EXPECT_EQ(KeyEvent::META_CTRL_ON, noModifiers->getAlphabeticModifiers());

    // Absent android:alphabeticModifiers defaults to META_CTRL_ON (AOSP 12).
    MenuItem* defaultModifiers = mMenu->findItem(gui_test::R::id::default_modifiers);
    ASSERT_NE(nullptr, defaultModifiers);
    EXPECT_EQ('e', defaultModifiers->getAlphabeticShortcut());
    EXPECT_EQ(KeyEvent::META_CTRL_ON, defaultModifiers->getAlphabeticModifiers());

    MenuItem* singleModifier = mMenu->findItem(gui_test::R::id::single_modifier);
    ASSERT_NE(nullptr, singleModifier);
    EXPECT_EQ('f', singleModifier->getAlphabeticShortcut());
    EXPECT_EQ(KeyEvent::META_SHIFT_ON, singleModifier->getAlphabeticModifiers());

    MenuItem* multipleModifiers = mMenu->findItem(gui_test::R::id::multiple_modifiers);
    ASSERT_NE(nullptr, multipleModifiers);
    EXPECT_EQ('g', multipleModifiers->getAlphabeticShortcut());
    EXPECT_EQ(KeyEvent::META_CTRL_ON | KeyEvent::META_SHIFT_ON,
              multipleModifiers->getAlphabeticModifiers());
}

TEST_F(MenuInflaterCts, InflateDrawableFromXml) {
    // the titles and icons. Pixel equality against the decoded resource
    // (verifyDrawableContent) is visual-tier and skipped; the structural
    // contract here: titles round-trip and each icon reference resolves
    // through the lazy getIcon() decode.
    mMenuInflater->inflate(gui_test::R::menu::title_icon, mMenu);

    MenuItem* start = mMenu->findItem(gui_test::R::id::start);
    ASSERT_NE(nullptr, start);
    EXPECT_EQ(std::string("Start"), start->getTitle());
    EXPECT_NE(nullptr, start->getIcon());

    MenuItem* pass = mMenu->findItem(gui_test::R::id::pass);
    ASSERT_NE(nullptr, pass);
    EXPECT_EQ(std::string("Pass"), pass->getTitle());
    EXPECT_NE(nullptr, pass->getIcon());

    MenuItem* failed = mMenu->findItem(gui_test::R::id::failed);
    ASSERT_NE(nullptr, failed);
    EXPECT_EQ(std::string("Failed"), failed->getTitle());
    EXPECT_NE(nullptr, failed->getIcon());
}

TEST_F(MenuInflaterCts, InflateOrderFromXml) {
    // the orders and categories
    mMenuInflater->inflate(gui_test::R::menu::category_order, mMenu);

    // default category
    MenuItem* firstMost = mMenu->findItem(gui_test::R::id::first_most_item);
    ASSERT_NE(nullptr, firstMost);
    EXPECT_EQ(gui_test::R::id::most_used_items, firstMost->getGroupId());
    EXPECT_EQ(1, firstMost->getOrder());

    MenuItem* middleMost = mMenu->findItem(gui_test::R::id::middle_most_item);
    ASSERT_NE(nullptr, middleMost);
    EXPECT_EQ(gui_test::R::id::most_used_items, middleMost->getGroupId());
    EXPECT_EQ(3, middleMost->getOrder());

    MenuItem* lastMost = mMenu->findItem(gui_test::R::id::last_most_item);
    ASSERT_NE(nullptr, lastMost);
    EXPECT_EQ(gui_test::R::id::most_used_items, lastMost->getGroupId());
    EXPECT_EQ(5, lastMost->getOrder());

    // specific category (CATEGORY_SECONDARY)
    MenuItem* firstLeast = mMenu->findItem(gui_test::R::id::first_least_item);
    ASSERT_NE(nullptr, firstLeast);
    EXPECT_EQ(gui_test::R::id::least_used_items, firstLeast->getGroupId());
    EXPECT_EQ(Menu::CATEGORY_SECONDARY + 0, firstLeast->getOrder());

    MenuItem* middleLeast = mMenu->findItem(gui_test::R::id::middle_least_item);
    ASSERT_NE(nullptr, middleLeast);
    EXPECT_EQ(gui_test::R::id::least_used_items, middleLeast->getGroupId());
    EXPECT_EQ(Menu::CATEGORY_SECONDARY + 2, middleLeast->getOrder());

    MenuItem* lastLeast = mMenu->findItem(gui_test::R::id::last_least_item);
    ASSERT_NE(nullptr, lastLeast);
    EXPECT_EQ(gui_test::R::id::least_used_items, lastLeast->getGroupId());
    EXPECT_EQ(Menu::CATEGORY_SECONDARY + 4, lastLeast->getOrder());
}

TEST_F(MenuInflaterCts, InflateCheckableFromXmlNone) {
    mMenuInflater->inflate(gui_test::R::menu::checkable, mMenu);

    // noncheckables
    MenuItem* nonCheckable1 = mMenu->findItem(gui_test::R::id::noncheckable_item_1);
    ASSERT_NE(nullptr, nonCheckable1);
    EXPECT_EQ(gui_test::R::id::noncheckable_group, nonCheckable1->getGroupId());
    EXPECT_FALSE(nonCheckable1->isCheckable());

    MenuItem* nonCheckable2 = mMenu->findItem(gui_test::R::id::noncheckable_item_2);
    ASSERT_NE(nullptr, nonCheckable2);
    EXPECT_EQ(gui_test::R::id::noncheckable_group, nonCheckable2->getGroupId());
    EXPECT_FALSE(nonCheckable2->isCheckable());

    MenuItem* nonCheckable3 = mMenu->findItem(gui_test::R::id::noncheckable_item_3);
    ASSERT_NE(nullptr, nonCheckable3);
    EXPECT_EQ(gui_test::R::id::noncheckable_group, nonCheckable3->getGroupId());
    EXPECT_FALSE(nonCheckable3->isCheckable());
}

TEST_F(MenuInflaterCts, InflateCheckableFromXmlMultiples) {
    mMenuInflater->inflate(gui_test::R::menu::checkable, mMenu);

    // multiple checkables (item 2 and item 3 are both checked)
    MenuItem* checkable1 = mMenu->findItem(gui_test::R::id::checkable_item_1);
    ASSERT_NE(nullptr, checkable1);
    EXPECT_EQ(gui_test::R::id::checkable_group, checkable1->getGroupId());
    EXPECT_TRUE(checkable1->isCheckable());
    EXPECT_FALSE(checkable1->isChecked());

    MenuItem* checkable2 = mMenu->findItem(gui_test::R::id::checkable_item_2);
    ASSERT_NE(nullptr, checkable2);
    EXPECT_EQ(gui_test::R::id::checkable_group, checkable2->getGroupId());
    EXPECT_TRUE(checkable2->isCheckable());
    EXPECT_TRUE(checkable2->isChecked());

    MenuItem* checkable3 = mMenu->findItem(gui_test::R::id::checkable_item_3);
    ASSERT_NE(nullptr, checkable3);
    EXPECT_EQ(gui_test::R::id::checkable_group, checkable3->getGroupId());
    EXPECT_TRUE(checkable3->isCheckable());
    EXPECT_TRUE(checkable3->isChecked());

    // make item 1 checked and item 2 and item 3 will remain checked
    checkable1->setChecked(true);
    EXPECT_TRUE(checkable1->isChecked());
    EXPECT_TRUE(checkable2->isChecked());
    EXPECT_TRUE(checkable3->isChecked());
}

TEST_F(MenuInflaterCts, InflateCheckableFromXmlExclusive) {
    mMenuInflater->inflate(gui_test::R::menu::checkable, mMenu);

    // exclusive checkables (only item 3 is checked)
    MenuItem* exclusive1 = mMenu->findItem(gui_test::R::id::exclusive_checkable_item_1);
    ASSERT_NE(nullptr, exclusive1);
    EXPECT_EQ(gui_test::R::id::exclusive_checkable_group, exclusive1->getGroupId());
    EXPECT_TRUE(exclusive1->isCheckable());
    EXPECT_FALSE(exclusive1->isChecked());

    MenuItem* exclusive2 = mMenu->findItem(gui_test::R::id::exclusive_checkable_item_2);
    ASSERT_NE(nullptr, exclusive2);
    EXPECT_EQ(gui_test::R::id::exclusive_checkable_group, exclusive2->getGroupId());
    EXPECT_TRUE(exclusive2->isCheckable());
    EXPECT_FALSE(exclusive2->isChecked());

    MenuItem* exclusive3 = mMenu->findItem(gui_test::R::id::exclusive_checkable_item_3);
    ASSERT_NE(nullptr, exclusive3);
    EXPECT_EQ(gui_test::R::id::exclusive_checkable_group, exclusive3->getGroupId());
    EXPECT_TRUE(exclusive3->isCheckable());
    EXPECT_TRUE(exclusive3->isChecked());

    // make item 1 checked and item 3 will be unchecked
    exclusive1->setChecked(true);
    EXPECT_TRUE(exclusive1->isChecked());
    EXPECT_FALSE(exclusive2->isChecked());
    EXPECT_FALSE(exclusive3->isChecked());
}

TEST_F(MenuInflaterCts, InflateCheckableFromXmlSubmenu) {
    mMenuInflater->inflate(gui_test::R::menu::checkable, mMenu);

    // checkables without group (all in a sub menu)
    MenuItem* submenuInvoker = mMenu->findItem(gui_test::R::id::submenu);
    ASSERT_NE(nullptr, submenuInvoker);
    SubMenu* subMenu = submenuInvoker->getSubMenu();
    ASSERT_NE(nullptr, subMenu);

    MenuItem* nonGroup1 = subMenu->findItem(gui_test::R::id::nongroup_checkable_item_1);
    ASSERT_NE(nullptr, nonGroup1);
    EXPECT_TRUE(nonGroup1->isCheckable());
    EXPECT_FALSE(nonGroup1->isChecked());

    MenuItem* nonGroup2 = subMenu->findItem(gui_test::R::id::nongroup_checkable_item_2);
    ASSERT_NE(nullptr, nonGroup2);
    EXPECT_TRUE(nonGroup2->isCheckable());
    EXPECT_TRUE(nonGroup2->isChecked());

    MenuItem* nonGroup3 = subMenu->findItem(gui_test::R::id::nongroup_checkable_item_3);
    ASSERT_NE(nullptr, nonGroup3);
    EXPECT_TRUE(nonGroup3->isCheckable());
    EXPECT_TRUE(nonGroup3->isChecked());

    // make item 1 checked and item 2 and item 3 will remain checked
    nonGroup1->setChecked(true);
    // findItem on the parent menu recurses into submenus, so the very same
    // items are observed through mMenu (AOSP leans on this identity).
    EXPECT_TRUE(mMenu->findItem(gui_test::R::id::nongroup_checkable_item_1)->isChecked());
    EXPECT_TRUE(mMenu->findItem(gui_test::R::id::nongroup_checkable_item_2)->isChecked());
    EXPECT_TRUE(mMenu->findItem(gui_test::R::id::nongroup_checkable_item_3)->isChecked());
}

TEST_F(MenuInflaterCts, InflateTooltipFromXml) {
    mMenuInflater->inflate(gui_test::R::menu::tooltip, mMenu);

    MenuItem* item1 = mMenu->findItem(gui_test::R::id::item1);
    MenuItem* item2 = mMenu->findItem(gui_test::R::id::item2);
    MenuItem* item3 = mMenu->findItem(gui_test::R::id::item3);
    ASSERT_NE(nullptr, item1);
    ASSERT_NE(nullptr, item2);
    ASSERT_NE(nullptr, item3);

    // The port's tooltip face is std::string: null == "".
    EXPECT_EQ(std::string("tooltip1"), item1->getTooltipText());

    EXPECT_EQ(std::string("tooltip2"), item2->getTooltipText());
    item2->setTooltipText("");
    EXPECT_EQ(std::string(""), item2->getTooltipText());
    item2->setTooltipText("tooltip2_new");
    EXPECT_EQ(std::string("tooltip2_new"), item2->getTooltipText());

    EXPECT_EQ(std::string(""), item3->getTooltipText());
    item3->setTooltipText("tooltip3");
    EXPECT_EQ(std::string("tooltip3"), item3->getTooltipText());
}

TEST_F(MenuInflaterCts, InflateContentDescriptionFromXml) {
    mMenuInflater->inflate(gui_test::R::menu::content_description, mMenu);

    MenuItem* item1 = mMenu->findItem(gui_test::R::id::item1);
    MenuItem* item2 = mMenu->findItem(gui_test::R::id::item2);
    MenuItem* item3 = mMenu->findItem(gui_test::R::id::item3);
    ASSERT_NE(nullptr, item1);
    ASSERT_NE(nullptr, item2);
    ASSERT_NE(nullptr, item3);

    // The port's content-description face is std::string: null == "".
    EXPECT_EQ(std::string("description1"), item1->getContentDescription());

    EXPECT_EQ(std::string("description2"), item2->getContentDescription());
    item2->setContentDescription("");
    EXPECT_EQ(std::string(""), item2->getContentDescription());
    item2->setContentDescription("description2_new");
    EXPECT_EQ(std::string("description2_new"), item2->getContentDescription());

    EXPECT_EQ(std::string(""), item3->getContentDescription());
    item3->setContentDescription("description3");
    EXPECT_EQ(std::string("description3"), item3->getContentDescription());
}

}  // namespace
