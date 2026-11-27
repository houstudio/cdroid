// Port of AOSP CTS ActionMenuViewTest (android-12)
// (cts/tests/tests/widget/src/android/widget/cts/ActionMenuViewTest.java).
//
// The android-12 test drives an ActionMenuView from the activity layout
// (ActionMenuViewCtsActivity) and inflates R.menu.toolbar_menu — six items:
// highlight/edit "always", delete/ignore/share/print "never", share carrying a
// two-item submenu. The test tree has no such menu resource, so the suite
// rebuilds that exact shape through the Menu::add / Menu::addSubMenu
// overloads (the same shape MenuInflater produces), and hosts the view on the
// shared GUIEnvironment stage; pumpFor stands in for the activity choreography.
//
// Ported:
//  - testConstructor: both Context/AttributeSet constructor flavors.
//  - testMenuContent: getMenu() contract (built once), programmatic
//    toolbar_menu build (size / id order / title / checkable / submenu), the
//    presenter's child layout after stage attach, and
//    setOnMenuItemClickListener dispatch through performIdentifierAction.
//  - testMenuOverflowIcon: the setOverflowIcon/getOverflowIcon round-trip.
//    AOSP's assertAllPixelsOfColor on the icon is visual tier — skipped.
//  - testPopupTheme: setPopupTheme/getPopupTheme round-trip with a real
//    framework style id.
//
// Deferred (DISABLED_ below with per-case notes): the two overflow-popup
// choreography legs (testMenuOverflowShowHide, testMenuOverflowSubmenu) —
// they need the activity draw-sync (WidgetTestUtils.runOnMainAndDrawSync)
// stand-in to drive the ActionMenuPresenter overflow wiring end to end.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <guienvironment.h>
#include <menu/actionmenuview.h>
#include <menu/actionmenuitemview.h>
#include <menu/menubuilder.h>
#include <menu/menuitem.h>
#include <menu/submenu.h>
#include <drawable/drawables.h>
#include <widget/internal_R.h>

using namespace cdroid;

namespace {

// AOSP R.id.action_* from toolbar_menu.xml — locally scoped ids (the test pak
// has no such resources).
enum : int {
    ID_HIGHLIGHT     = 0x1001,
    ID_EDIT          = 0x1002,
    ID_DELETE        = 0x1003,
    ID_IGNORE        = 0x1004,
    ID_SHARE         = 0x1005,
    ID_SHARE_EMAIL   = 0x1006,
    ID_SHARE_CIRCLES = 0x1007,
    ID_PRINT         = 0x1008,
};

class ActionMenuViewCts : public testing::Test {
protected:
    ActionMenuView* mActionMenuView = nullptr;

    void SetUp() override {
        // AOSP setup: the activity layout hosts the ActionMenuView full-width.
        mActionMenuView = new ActionMenuView(&App::getInstance(), nullptr);
        mActionMenuView->setLayoutParams(new ViewGroup::LayoutParams(
                ViewGroup::LayoutParams::MATCH_PARENT,
                ViewGroup::LayoutParams::WRAP_CONTENT));
        GUIEnvironment::content()->addView(mActionMenuView, 0);
        pumpFor(100);
    }

    void TearDown() override {
        // Any popup still up must be dismissed and its posted self-delete
        // drained BEFORE its anchor view dies.
        mActionMenuView->dismissPopupMenus();
        pumpFor(100);
        GUIEnvironment::content()->removeView(mActionMenuView);
        pumpFor(50);
        // The view owns its MenuBuilder and ActionMenuPresenter
        // (~ActionMenuView frees both) — the test deletes only the view.
        delete mActionMenuView;
        pumpFor(50);
    }

    // Rebuilds the CTS toolbar_menu.xml content (titles from the CTS strings
    // popup_menu_*): highlight/edit "always", delete/ignore/share/print
    // "never", share with the email/circles submenu.
    void addToolbarMenu(Menu* menu) {
        menu->add(0, ID_HIGHLIGHT, 0, "Highlight")
                ->setShowAsAction(MenuItem::SHOW_AS_ACTION_ALWAYS);
        menu->add(0, ID_EDIT, 1, "Edit")
                ->setShowAsAction(MenuItem::SHOW_AS_ACTION_ALWAYS);
        menu->add(0, ID_DELETE, 2, "Delete")
                ->setShowAsAction(MenuItem::SHOW_AS_ACTION_NEVER);
        menu->add(0, ID_IGNORE, 3, "Ignore")
                ->setShowAsAction(MenuItem::SHOW_AS_ACTION_NEVER);
        // share: "never" + nested submenu
        SubMenu* share = menu->addSubMenu(0, ID_SHARE, 4, "Share");
        share->getInvokerItem()->setShowAsAction(MenuItem::SHOW_AS_ACTION_NEVER);
        share->add(0, ID_SHARE_EMAIL, 0, "Via email");
        share->add(0, ID_SHARE_CIRCLES, 1, "To my circles");
        menu->add(0, ID_PRINT, 5, "Print")
                ->setShowAsAction(MenuItem::SHOW_AS_ACTION_NEVER);
    }
};

TEST_F(ActionMenuViewCts, Constructor) {
    // AOSP: new ActionMenuView(mActivity) / new ActionMenuView(mActivity, null)
    // — must not throw.
    ActionMenuView* twoArg = new ActionMenuView(&App::getInstance(), nullptr);
    EXPECT_NE(nullptr, twoArg);
    delete twoArg;

    ActionMenuView* threeArg =
            new ActionMenuView(&App::getInstance(), nullptr, 0);
    EXPECT_NE(nullptr, threeArg);
    delete threeArg;
    pumpFor(50);
}

TEST_F(ActionMenuViewCts, MenuContent) {
    Menu* menu = mActionMenuView->getMenu();
    ASSERT_NE(nullptr, menu);
    // getMenu() builds the backing MenuBuilder exactly once; later calls
    // hand back the same menu.
    ASSERT_EQ(menu, mActionMenuView->getMenu());

    addToolbarMenu(menu);
    pumpFor(150);  // presenter binds item views, stage relayouts

    // Item set and order, mirroring the inflated toolbar_menu.
    EXPECT_EQ(6, menu->size());
    EXPECT_EQ(ID_HIGHLIGHT, menu->getItem(0)->getItemId());
    EXPECT_EQ(ID_EDIT,      menu->getItem(1)->getItemId());
    EXPECT_EQ(ID_DELETE,    menu->getItem(2)->getItemId());
    EXPECT_EQ(ID_IGNORE,    menu->getItem(3)->getItemId());
    EXPECT_EQ(ID_SHARE,     menu->getItem(4)->getItemId());
    EXPECT_EQ(ID_PRINT,     menu->getItem(5)->getItemId());

    // findItem resolves the same instance getItem hands out.
    EXPECT_EQ(menu->getItem(0), menu->findItem(ID_HIGHLIGHT));
    EXPECT_EQ(menu->getItem(4), menu->findItem(ID_SHARE));

    // Contracts of the Menu::add overloads' returned MenuItem.
    EXPECT_EQ(std::string("Highlight"), menu->getItem(0)->getTitle());
    EXPECT_FALSE(menu->getItem(0)->isCheckable());
    menu->getItem(0)->setCheckable(true);
    EXPECT_TRUE(menu->getItem(0)->isCheckable());
    menu->getItem(0)->setCheckable(false);
    EXPECT_FALSE(menu->getItem(0)->isCheckable());

    // The share item carries a two-item submenu; the submenu's items do NOT
    // count toward the parent's size() (asserted above).
    SubMenu* shareSubMenu = menu->findItem(ID_SHARE)->getSubMenu();
    ASSERT_NE(nullptr, shareSubMenu);
    EXPECT_EQ(2, shareSubMenu->size());
    EXPECT_EQ(ID_SHARE_EMAIL,   shareSubMenu->getItem(0)->getItemId());
    EXPECT_EQ(ID_SHARE_CIRCLES, shareSubMenu->getItem(1)->getItemId());

    // Child layout (stage attach): the presenter binds the two "always" items
    // as action buttons and appends the overflow button for the four "never"
    // items.
    ASSERT_EQ(3, mActionMenuView->getChildCount());
    EXPECT_NE(nullptr, dynamic_cast<ActionMenuItemView*>(
            mActionMenuView->getChildAt(0)));
    EXPECT_NE(nullptr, dynamic_cast<ActionMenuItemView*>(
            mActionMenuView->getChildAt(1)));
    for (int i = 0; i < 3; i++) {
        EXPECT_GT(mActionMenuView->getChildAt(i)->getWidth(), 0);
        EXPECT_GT(mActionMenuView->getChildAt(i)->getHeight(), 0);
    }

    // Click dispatch: performIdentifierAction routes through the
    // ActionMenuView's OnMenuItemClickListener with the matching item.
    int clicks = 0;
    MenuItem* lastClicked = nullptr;
    mActionMenuView->setOnMenuItemClickListener(
            [&clicks, &lastClicked](MenuItem& item) {
                clicks++;
                lastClicked = &item;
                return false;  // Mockito mock default: false
            });

    menu->performIdentifierAction(ID_HIGHLIGHT, 0);
    EXPECT_EQ(1, clicks);
    EXPECT_EQ(menu->findItem(ID_HIGHLIGHT), lastClicked);

    menu->performIdentifierAction(ID_SHARE, 0);
    EXPECT_EQ(2, clicks);
    EXPECT_EQ(menu->findItem(ID_SHARE), lastClicked);
    pumpFor(100);
}

// AOSP testMenuOverflowShowHide. Deferred — window/activity choreography:
// WidgetTestUtils.runOnMainAndDrawSync wraps each show/hide so the posted
// ActionMenuPresenter open runnable runs against a drawn anchor before the
// assertion. The port stand-in would be stage attach + pumpFor (as in the
// ListPopupWindow suite), but that has to drive the presenter's overflow
// wiring end to end — showOverflowMenu posts the open runnable (mContainer
// ->post), the OverflowPopup then shows through MenuPopupHelper ->
// CascadingMenuPopup -> MenuPopupWindow, and hideOverflowMenu re-enters the
// presenter through OverflowPopup::onDismiss -> MenuBuilder::close ->
// onCloseMenu -> dismissPopupMenus before the helper's posted self-delete
// runs. That chain has no in-tree test coverage yet; enable after a manual
// smoke run of exactly this body on the stage.
TEST_F(ActionMenuViewCts, DISABLED_MenuOverflowShowHide) {
    addToolbarMenu(mActionMenuView->getMenu());
    pumpFor(150);

    // Inflate menu and check that we're not showing overflow menu yet.
    ASSERT_FALSE(mActionMenuView->isOverflowMenuShowing());

    // Ask to show overflow menu and check that it's showing.
    ASSERT_TRUE(mActionMenuView->showOverflowMenu());
    pumpFor(600);  // posted open runnable + popup enter
    ASSERT_TRUE(mActionMenuView->isOverflowMenuShowing());

    // Ask to hide the overflow menu and check that it's not showing.
    ASSERT_TRUE(mActionMenuView->hideOverflowMenu());
    pumpFor(600);  // dismiss cascade + posted helper self-delete
    ASSERT_FALSE(mActionMenuView->isOverflowMenuShowing());
}

// AOSP testMenuOverflowSubmenu. Deferred for the same reason as
// DISABLED_MenuOverflowShowHide: the leg asserts against a live overflow
// popup (runOnMainAndDrawSync choreography). The dispatch core it shares
// with testMenuContent (performIdentifierAction notifying the click
// listener) is covered enabled there; what remains here is the popup
// windowing — perform on the share item while the overflow is open, then
// dismissPopupMenus. Enable together with MenuOverflowShowHide.
TEST_F(ActionMenuViewCts, DISABLED_MenuOverflowSubmenu) {
    addToolbarMenu(mActionMenuView->getMenu());
    pumpFor(150);
    ASSERT_FALSE(mActionMenuView->isOverflowMenuShowing());

    ASSERT_TRUE(mActionMenuView->showOverflowMenu());
    pumpFor(600);
    ASSERT_TRUE(mActionMenuView->isOverflowMenuShowing());

    int clicks = 0;
    MenuItem* lastClicked = nullptr;
    mActionMenuView->setOnMenuItemClickListener(
            [&clicks, &lastClicked](MenuItem& item) {
                clicks++;
                lastClicked = &item;
                return false;
            });

    Menu* menu = mActionMenuView->getMenu();

    // "Perform" the share action; the click listener must be notified once.
    menu->performIdentifierAction(ID_SHARE, 0);
    pumpFor(300);
    EXPECT_EQ(1, clicks);
    EXPECT_EQ(menu->findItem(ID_SHARE), lastClicked);

    // Dismiss all popups; the overflow menu must no longer show.
    mActionMenuView->dismissPopupMenus();
    pumpFor(300);
    ASSERT_FALSE(mActionMenuView->isOverflowMenuShowing());
}

TEST_F(ActionMenuViewCts, MenuOverflowIcon) {
    addToolbarMenu(mActionMenuView->getMenu());
    pumpFor(150);

    // AOSP additionally asserts every pixel of the overflow icon is
    // Color.RED (TestUtils.assertAllPixelsOfColor) — visual tier, skipped.
    // Ported: the set/get contract — the exact Drawable instance round-trips.
    ColorDrawable* red = new ColorDrawable(0xFFFF0000);  // Color.RED
    mActionMenuView->setOverflowIcon(red);
    EXPECT_EQ(red, mActionMenuView->getOverflowIcon());
    // OWNERSHIP: setOverflowIcon forwards to the overflow button's
    // setImageDrawable, which owns (and eventually frees) the drawable —
    // the test must NOT delete it.
    pumpFor(100);
}

TEST_F(ActionMenuViewCts, PopupTheme) {
    addToolbarMenu(mActionMenuView->getMenu());
    pumpFor(150);

    // AOSP uses the test-app style R.style.ToolbarPopupTheme_Test; the port
    // stores the res id verbatim (no ContextThemeWrapper — the popup context
    // stays the view context), so round-trip a real framework style id.
    const int popupTheme = (int)internal::R::style::Theme_Material_Light;
    ASSERT_NE(0, popupTheme);
    mActionMenuView->setPopupTheme(popupTheme);
    EXPECT_EQ(popupTheme, mActionMenuView->getPopupTheme());

    // 0 clears it (the popup context falls back to the view context).
    mActionMenuView->setPopupTheme(0);
    EXPECT_EQ(0, mActionMenuView->getPopupTheme());
    pumpFor(50);
}

// CDROID rider (no AOSP counterpart — GC hides this there): the presenter's
// item-change animations (ActionMenuPresenter.runItemAnimations) arm
// MOVE/FADE_IN/FADE_OUT ObjectAnimators per menu edit and the end listener
// drops each ItemAnimationInfo. AOSP lets GC reclaim info+animator; the port
// leaked both per edit until the info dtor took ownership. Drive all three
// arms and churn past ITEM_ANIMATION_DURATION (150ms) so every end listener
// fires — a green run plus a clean vg pass IS the leak gate.
TEST_F(ActionMenuViewCts, ItemAnimationsChurn) {
    Menu* menu = mActionMenuView->getMenu();
    addToolbarMenu(menu);
    pumpFor(150);   // items bound + first layout settles

    // ITEM_ANIMATION_DURATION is 150ms (ActionMenuPresenter, AOSP :65) —
    // private there, spelled out here.
    const int settle = 150 + 100;

    // FADE_OUT + MOVE: removing one of the ALWAYS items fades it out and
    // shifts the remaining one left.
    menu->removeItem(ID_EDIT);
    pumpFor(settle);   // end listener fired

    // FADE_IN: a fresh item grows the menu again.
    menu->add(0, 0x1009, 6, "Extra")
            ->setShowAsAction(MenuItem::SHOW_AS_ACTION_ALWAYS);
    pumpFor(settle);

    // Second churn round while the previous round's listeners already ran —
    // exercises the re-arm path (old info freed, new info created).
    menu->removeItem(0x1009);
    menu->add(0, 0x100a, 7, "Later")
            ->setShowAsAction(MenuItem::SHOW_AS_ACTION_ALWAYS);
    pumpFor(settle);

    // The menu stays consistent after the churn.
    EXPECT_EQ(6, menu->size());
    EXPECT_NE(nullptr, menu->findItem(ID_HIGHLIGHT));
    EXPECT_EQ(nullptr, menu->findItem(ID_EDIT));
}

}  // namespace
