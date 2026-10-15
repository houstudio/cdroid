// Port of AOSP CTS ToolbarTest
// (cts/tests/tests/widget/src/android/widget/cts/ToolbarTest.java, 19 cases).
//
// Adaptations (following the ActionMenuView CTS port):
//  - The CTS activity hosts the toolbar and inflates R.menu.toolbar_menu /
//    R.menu.toolbar_menu_search. Toolbar::inflateMenu(const std::string&) is
//    declared but has no definition in the port (link error), and the test pak
//    has no menu resources, so the exact menu shapes are rebuilt through
//    Menu::add / addSubMenu (ids from a local enum standing in for R.id.*;
//    titles/descriptions are the CTS popup_menu_* string values).
//  - R.string.toolbar_title/subtitle/navigation/collapse/logo map to the
//    gui_test strings hello/world/go (the CTS only round-trips
//    getString(resId) against the getter).
//  - The solid-color icon drawables (icon_red/green/blue/yellow) have no test
//    pak assets and the port lacks the setNavigationIcon(int)/setCollapseIcon
//    (int) overloads, so ColorDrawables of the same colors stand in; the
//    TestUtils.assertAllPixelsOfColor arms render the drawable into a
//    Cairo::ImageSurface and require every pixel to be that color (the
//    shapes_cts_tests.cc readback pattern).
//  - runOnMainAndDrawSync -> direct call + pumpFor; PollingCheck.waitFor ->
//    pumpUntil(pred). Toolbar::dismisssPopupMenus() is the port's (triple-s)
//    spelling of dismissPopupMenus().
//
// Skipped (missing surface, with the android-36 signatures):
//  - KeyShortcuts: needs Activity.dispatchKeyShortcutEvent + key injection -
//    android/app/Activity.java:4580; CDROID has no Activity.
//
// Landed since (revived 2026-10-15): the 4-arg ctor (Toolbar.java:235),
// setTitleTextAppearance/setSubtitleTextAppearance (Toolbar.java:859/870,
// both the (Context*, int) and (int) forms), and
// setPopupTheme(int)/getPopupTheme() (Toolbar.java:373/390 - stores the id
// and pushes it into the ActionMenuView; no themed popup context, see
// toolbar.cc:198-212).
//
// (History: ItemViewAttributes was an expected red; the framework path was
// already 36-faithful and the red was test-side - see the FIXED note at the
// case. The overflow/submenu choreography cases below run crash-guarded.)
//  - ItemViewAttributes: ActionMenuItemView::initialize does not push the
//    item's contentDescription/tooltipText onto the item view
//    (actionmenuitemview.cc:78-93); android-36 fills them at initialize.
//  - MenuOverflowShowHide / MenuOverflowSubmenu / the ActionView and icon
//    legs: the overflow/action-view choreography has no in-tree coverage;
//    any failure is an honest report, not a pre-disabled case.
#include <gtest/gtest.h>

#include <cdroid.h>
#include <guienvironment.h>
#include <widget/toolbar.h>
#include <menu/menu.h>
#include <menu/menuitem.h>
#include <menu/submenu.h>
#include <drawable/colordrawable.h>
#include <widget/internal_R.h>

#include "R.h"

using namespace cdroid;

namespace {

// AOSP R.id.action_* from toolbar_menu.xml / toolbar_menu_search.xml —
// locally scoped ids (the test pak has no such resources).
enum : int {
    ID_HIGHLIGHT     = 0x1001,
    ID_EDIT          = 0x1002,
    ID_DELETE        = 0x1003,
    ID_IGNORE        = 0x1004,
    ID_SHARE         = 0x1005,
    ID_SHARE_EMAIL   = 0x1006,
    ID_SHARE_CIRCLES = 0x1007,
    ID_PRINT         = 0x1008,
    ID_SEARCH        = 0x1009,
};

constexpr uint32_t COLOR_RED    = 0xFFFF0000;  // android.graphics.Color.RED
constexpr uint32_t COLOR_GREEN  = 0xFF00FF00;  // Color.GREEN
constexpr uint32_t COLOR_BLUE   = 0xFF0000FF;  // Color.BLUE
constexpr uint32_t COLOR_YELLOW = 0xFFFFFF00;  // Color.YELLOW

// Bitmap.createBitmap(w, h, ARGB_8888) equivalent (shapes_cts_tests pattern).
static Cairo::RefPtr<Cairo::ImageSurface> makeBitmap(int width, int height) {
    return Cairo::ImageSurface::create(Cairo::Surface::Format::ARGB32, width, height);
}

// Bitmap.getPixel(x, y) equivalent (native-endian ARGB32 read).
static uint32_t pixelAt(const Cairo::RefPtr<Cairo::ImageSurface>& surface, int x, int y) {
    const auto* row = surface->get_data() + (size_t) y * surface->get_stride();
    return *(const uint32_t*) (row + (size_t) x * 4);
}

// TestUtils.assertAllPixelsOfColor(description, drawable, width, height,
// checkPixelsOfSize, color, tolerance, throwIfDifferent) port: render the
// drawable sized from its intrinsic size (the CTS icons are solid-color
// bitmaps; a ColorDrawable reports none, so a fixed cell is used) and
// require every pixel to be exactly `color`.
void assertAllPixelsOfColor(const std::string& what, Drawable* drawable, uint32_t color) {
    ASSERT_NE(nullptr, drawable) << what;
    int width = drawable->getIntrinsicWidth();
    int height = drawable->getIntrinsicHeight();
    if (width <= 0) width = 32;
    if (height <= 0) height = 32;
    auto bitmap = makeBitmap(width, height);
    Canvas canvas(bitmap);
    drawable->setBounds(0, 0, width, height);
    drawable->draw(canvas);
    bitmap->flush();
    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) {
            EXPECT_EQ(color, pixelAt(bitmap, x, y)) << what << " (" << x << "," << y << ")";
        }
    }
}

class ToolbarCts : public testing::Test {
protected:
    Toolbar* mMainToolbar = nullptr;

    void SetUp() override {
        // ToolbarCtsActivity hosts R.id.toolbar_main full-width.
        mMainToolbar = new Toolbar(&App::getInstance());
        mMainToolbar->setLayoutParams(new ViewGroup::LayoutParams(
                ViewGroup::LayoutParams::MATCH_PARENT, 96));
        GUIEnvironment::content()->addView(mMainToolbar, 0);
        pumpFor(150);
    }

    void TearDown() override {
        // Any popup still up must be dismissed and its posted self-delete
        // drained BEFORE the anchor view dies (ActionMenuViewCts policy).
        mMainToolbar->dismisssPopupMenus();
        pumpFor(100);
        GUIEnvironment::content()->removeView(mMainToolbar);
        pumpFor(50);
        delete mMainToolbar;
        pumpFor(50);
    }

    // Rebuilds the CTS toolbar_menu.xml content through the Menu::add
    // overloads: highlight/edit "always" (highlight carrying the CTS
    // description/tooltip strings), delete/ignore/share/print "never",
    // share with the email/circles submenu and the 's' alphabetic shortcut.
    void addToolbarMenu(Menu* menu) {
        MenuItem* highlight = menu->add(0, ID_HIGHLIGHT, 0, "Highlight");
        highlight->setShowAsAction(MenuItem::SHOW_AS_ACTION_ALWAYS);
        highlight->setContentDescription("Highlight description");
        highlight->setTooltipText("Highlight tooltip");
        // AOSP toolbar_menu.xml gives EVERY item an icon; with one, 36's
        // updateTextButtonVisibility hides the text and the title-fallback
        // fires for the content description/tooltip (without an icon the
        // item is "text visible" and 36 correctly sets both to null).
        highlight->setIcon(new ColorDrawable(0xFF00FF00));

        MenuItem* edit = menu->add(0, ID_EDIT, 1, "Edit");
        edit->setShowAsAction(MenuItem::SHOW_AS_ACTION_ALWAYS);
        edit->setIcon(new ColorDrawable(0xFF0000FF));
        menu->add(0, ID_DELETE, 2, "Delete")
                ->setShowAsAction(MenuItem::SHOW_AS_ACTION_NEVER);
        menu->add(0, ID_IGNORE, 3, "Ignore")
                ->setShowAsAction(MenuItem::SHOW_AS_ACTION_NEVER);
        // share: "never" + nested submenu
        SubMenu* share = menu->addSubMenu(0, ID_SHARE, 4, "Share");
        share->getInvokerItem()->setShowAsAction(MenuItem::SHOW_AS_ACTION_NEVER);
        share->getInvokerItem()->setAlphabeticShortcut('s');
        share->add(0, ID_SHARE_EMAIL, 0, "Via email");
        share->add(0, ID_SHARE_CIRCLES, 1, "To my circles");
        menu->add(0, ID_PRINT, 5, "Print")
                ->setShowAsAction(MenuItem::SHOW_AS_ACTION_NEVER);
    }

    // Rebuilds toolbar_menu_search.xml: one "always|collapseActionView"
    // search item with an action view (android.widget.SearchView is not
    // ported; a plain View carries the expand/collapse plumbing).
    MenuItem* addSearchMenu(Menu* menu) {
        MenuItem* search = menu->add(0, ID_SEARCH, 0, "Search");
        search->setShowAsAction(MenuItem::SHOW_AS_ACTION_ALWAYS
                | MenuItem::SHOW_AS_ACTION_COLLAPSE_ACTION_VIEW);
        search->setActionView(new View(&App::getInstance()));
        return search;
    }
};

TEST_F(ToolbarCts, Constructor) {
    Toolbar a(&App::getInstance());
    Toolbar b(&App::getInstance(), nullptr);
    Toolbar c(&App::getInstance(), nullptr, internal::R::attr::toolbarStyle);
    // android.R.style.Widget_Material_Toolbar as the defStyleRes.
    Toolbar d(&App::getInstance(), nullptr, 0, internal::R::style::Widget_Material_Toolbar);
    (void) a;
    (void) b;
    (void) c;
    (void) d;
}

TEST_F(ToolbarCts, TitleAndSubtitleContent) {
    // setTitle(R.string.toolbar_title) — mapped resource (see file header).
    const std::string titleRes = App::getInstance().getString(gui_test::R::string::hello);
    mMainToolbar->setTitle(titleRes);
    pumpFor(150);
    EXPECT_EQ(titleRes, mMainToolbar->getTitle());

    mMainToolbar->setTitle("New title");
    pumpFor(150);
    EXPECT_EQ("New title", mMainToolbar->getTitle());

    const std::string subtitleRes = App::getInstance().getString(gui_test::R::string::world);
    mMainToolbar->setSubtitle(subtitleRes);
    pumpFor(150);
    EXPECT_EQ(subtitleRes, mMainToolbar->getSubtitle());

    mMainToolbar->setSubtitle("New subtitle");
    pumpFor(150);
    EXPECT_EQ("New subtitle", mMainToolbar->getSubtitle());
}

TEST_F(ToolbarCts, TitleAndSubtitleAppearance) {
    const std::string titleRes = App::getInstance().getString(gui_test::R::string::hello);
    mMainToolbar->setTitle(titleRes);
    pumpFor(150);
    const std::string subtitleRes = App::getInstance().getString(gui_test::R::string::world);
    mMainToolbar->setSubtitle(subtitleRes);
    pumpFor(150);

    // Since there are no APIs to get reference to the underlying
    // implementation of title and subtitle, here we are testing that calling
    // the relevant APIs doesn't crash
    mMainToolbar->setTitleTextColor(COLOR_RED);
    pumpFor(150);
    mMainToolbar->setSubtitleTextColor(COLOR_BLUE);
    pumpFor(150);

    // AOSP: setTitleTextAppearance(mActivity, R.style.TextAppearance_NotColors)
    // / setSubtitleTextAppearance(mActivity, R.style.TextAppearance_WithColor)
    // - test-app styles absent from the gui test pak; the framework's own
    // Material toolbar TextAppearance styles stand in (the case only checks
    // the calls don't crash - see the AOSP comment above).
    mMainToolbar->setTitleTextAppearance(&App::getInstance(),
            internal::R::style::TextAppearance_Material_Widget_Toolbar_Title);
    pumpFor(150);
    mMainToolbar->setSubtitleTextAppearance(&App::getInstance(),
            internal::R::style::TextAppearance_Material_Widget_Toolbar_Subtitle);
    pumpFor(150);
}

TEST_F(ToolbarCts, MenuContent) {
    Menu* menu = mMainToolbar->getMenu();
    addToolbarMenu(menu);
    pumpFor(200);  // presenter binds item views

    ASSERT_EQ(6, menu->size());
    EXPECT_EQ(ID_HIGHLIGHT, menu->getItem(0)->getItemId());
    EXPECT_EQ(ID_EDIT,      menu->getItem(1)->getItemId());
    EXPECT_EQ(ID_DELETE,    menu->getItem(2)->getItemId());
    EXPECT_EQ(ID_IGNORE,    menu->getItem(3)->getItemId());
    EXPECT_EQ(ID_SHARE,     menu->getItem(4)->getItemId());
    EXPECT_EQ(ID_PRINT,     menu->getItem(5)->getItemId());

    EXPECT_FALSE(mMainToolbar->hasExpandedActionView());

    int clicks = 0;
    MenuItem* lastClicked = nullptr;
    mMainToolbar->setOnMenuItemClickListener(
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

TEST_F(ToolbarCts, MenuOverflowShowHide) {
    // Inflate menu and check that we're not showing overflow menu yet
    addToolbarMenu(mMainToolbar->getMenu());
    pumpFor(200);
    EXPECT_FALSE(mMainToolbar->isOverflowMenuShowing());

    // Ask to show overflow menu and check that it's showing
    mMainToolbar->showOverflowMenu();
    pumpUntil([this] { return mMainToolbar->isOverflowMenuShowing(); }, 2000);
    EXPECT_TRUE(mMainToolbar->isOverflowMenuShowing());

    // Ask to hide the overflow menu and check that it's not showing
    mMainToolbar->hideOverflowMenu();
    pumpUntil([this] { return !mMainToolbar->isOverflowMenuShowing(); }, 2000);
    EXPECT_FALSE(mMainToolbar->isOverflowMenuShowing());
}

TEST_F(ToolbarCts, MenuOverflowSubmenu) {
    // Inflate menu and check that we're not showing overflow menu yet
    addToolbarMenu(mMainToolbar->getMenu());
    pumpFor(200);
    EXPECT_FALSE(mMainToolbar->isOverflowMenuShowing());

    // Ask to show overflow menu and check that it's showing
    mMainToolbar->showOverflowMenu();
    pumpUntil([this] { return mMainToolbar->isOverflowMenuShowing(); }, 2000);
    EXPECT_TRUE(mMainToolbar->isOverflowMenuShowing());

    // Register a mock menu item click listener on the toolbar
    int clicks = 0;
    MenuItem* lastClicked = nullptr;
    mMainToolbar->setOnMenuItemClickListener(
            [&clicks, &lastClicked](MenuItem& item) {
                clicks++;
                lastClicked = &item;
                return false;
            });

    Menu* menu = mMainToolbar->getMenu();

    // Ask to "perform" the share action and check that the menu click
    // listener has been notified
    menu->performIdentifierAction(ID_SHARE, 0);
    pumpFor(200);
    EXPECT_EQ(1, clicks);
    EXPECT_EQ(menu->findItem(ID_SHARE), lastClicked);

    // Ask to dismiss all the popups and check that we're not showing the
    // overflow menu (port name: dismisssPopupMenus)
    mMainToolbar->dismisssPopupMenus();
    pumpUntil([this] { return !mMainToolbar->isOverflowMenuShowing(); }, 2000);
    EXPECT_FALSE(mMainToolbar->isOverflowMenuShowing());
}

TEST_F(ToolbarCts, MenuOverflowIcon) {
    addToolbarMenu(mMainToolbar->getMenu());
    pumpFor(200);

    // icon_red: a solid red drawable stands in (no test pak asset).
    Drawable* overflowIcon = new ColorDrawable(COLOR_RED);
    mMainToolbar->setOverflowIcon(overflowIcon);
    pumpFor(150);  // setOverflowIcon forwards to the overflow button (owns it)

    Drawable* toolbarOverflowIcon = mMainToolbar->getOverflowIcon();
    assertAllPixelsOfColor("Overflow icon is red", toolbarOverflowIcon, COLOR_RED);
}

TEST_F(ToolbarCts, ActionView) {
    // Inflate menu and check that we don't have an expanded action view
    Menu* menu = mMainToolbar->getMenu();
    MenuItem* searchMenuItem = addSearchMenu(menu);
    pumpFor(200);
    EXPECT_FALSE(mMainToolbar->hasExpandedActionView());

    // Expand search menu item's action view and verify that main toolbar has
    // an expanded action view
    searchMenuItem->expandActionView();
    pumpUntil([this, searchMenuItem] {
        return searchMenuItem->isActionViewExpanded() && mMainToolbar->hasExpandedActionView();
    }, 2000);
    EXPECT_TRUE(searchMenuItem->isActionViewExpanded());
    EXPECT_TRUE(mMainToolbar->hasExpandedActionView());

    // Collapse search menu item's action view and verify that main toolbar
    // doesn't have an expanded action view
    searchMenuItem->collapseActionView();
    pumpUntil([this, searchMenuItem] {
        return !searchMenuItem->isActionViewExpanded() && !mMainToolbar->hasExpandedActionView();
    }, 2000);
    EXPECT_FALSE(searchMenuItem->isActionViewExpanded());
    EXPECT_FALSE(mMainToolbar->hasExpandedActionView());

    // Expand search menu item's action view again
    searchMenuItem->expandActionView();
    pumpUntil([this, searchMenuItem] {
        return searchMenuItem->isActionViewExpanded() && mMainToolbar->hasExpandedActionView();
    }, 2000);
    EXPECT_TRUE(searchMenuItem->isActionViewExpanded());
    EXPECT_TRUE(mMainToolbar->hasExpandedActionView());

    // Now collapse search menu item's action view via toolbar's API
    mMainToolbar->collapseActionView();
    pumpUntil([this, searchMenuItem] {
        return !searchMenuItem->isActionViewExpanded() && !mMainToolbar->hasExpandedActionView();
    }, 2000);
    EXPECT_FALSE(searchMenuItem->isActionViewExpanded());
    EXPECT_FALSE(mMainToolbar->hasExpandedActionView());
}

TEST_F(ToolbarCts, NavigationConfiguration) {
    // setNavigationIcon(R.drawable.icon_green): the resId overload is not
    // ported, so the resolved drawable (solid green) is set directly.
    mMainToolbar->setNavigationIcon(new ColorDrawable(COLOR_GREEN));
    pumpFor(150);
    Drawable* toolbarNavigationIcon = mMainToolbar->getNavigationIcon();
    assertAllPixelsOfColor("Navigation icon is green", toolbarNavigationIcon, COLOR_GREEN);

    mMainToolbar->setNavigationIcon(new ColorDrawable(COLOR_BLUE));
    pumpFor(150);
    toolbarNavigationIcon = mMainToolbar->getNavigationIcon();
    assertAllPixelsOfColor("Navigation icon is blue", toolbarNavigationIcon, COLOR_BLUE);

    // setNavigationContentDescription(R.string.toolbar_navigation)
    const std::string navRes = App::getInstance().getString(gui_test::R::string::go);
    mMainToolbar->setNavigationContentDescription(navRes);
    EXPECT_EQ(navRes, mMainToolbar->getNavigationContentDescription());

    mMainToolbar->setNavigationContentDescription("Navigation legend");
    EXPECT_EQ("Navigation legend", mMainToolbar->getNavigationContentDescription());
}

TEST_F(ToolbarCts, CollapseConfiguration) {
    // Inflate menu and expand action view to display collapse button
    MenuItem* searchMenuItem = addSearchMenu(mMainToolbar->getMenu());
    searchMenuItem->expandActionView();
    pumpUntil([this, searchMenuItem] {
        return searchMenuItem->isActionViewExpanded() && mMainToolbar->hasExpandedActionView();
    }, 2000);

    // setCollapseIcon(R.drawable.icon_green): resId overload not ported.
    mMainToolbar->setCollapseIcon(new ColorDrawable(COLOR_GREEN));
    pumpFor(150);
    Drawable* toolbarCollapseIcon = mMainToolbar->getCollapseIcon();
    assertAllPixelsOfColor("Collapse icon is green", toolbarCollapseIcon, COLOR_GREEN);

    mMainToolbar->setCollapseIcon(new ColorDrawable(COLOR_BLUE));
    pumpFor(150);
    toolbarCollapseIcon = mMainToolbar->getCollapseIcon();
    assertAllPixelsOfColor("Collapse icon is blue", toolbarCollapseIcon, COLOR_BLUE);

    // setCollapseContentDescription(R.string.toolbar_collapse)
    const std::string collapseRes = App::getInstance().getString(gui_test::R::string::go);
    mMainToolbar->setCollapseContentDescription(collapseRes);
    EXPECT_EQ(collapseRes, mMainToolbar->getCollapseContentDescription());

    mMainToolbar->setCollapseContentDescription("Collapse legend");
    EXPECT_EQ("Collapse legend", mMainToolbar->getCollapseContentDescription());
}

TEST_F(ToolbarCts, LogoConfiguration) {
    // setLogo(R.drawable.icon_yellow): setLogo(int) exists but the test pak
    // has no monochrome-yellow asset, so the solid-color drawable is set
    // directly (the int overload forwards to this same path).
    mMainToolbar->setLogo(new ColorDrawable(COLOR_YELLOW));
    pumpFor(150);
    Drawable* toolbarLogo = mMainToolbar->getLogo();
    assertAllPixelsOfColor("Logo is yellow", toolbarLogo, COLOR_YELLOW);

    mMainToolbar->setLogo(new ColorDrawable(COLOR_RED));
    pumpFor(150);
    toolbarLogo = mMainToolbar->getLogo();
    assertAllPixelsOfColor("Logo is red", toolbarLogo, COLOR_RED);

    // setLogoDescription(R.string.toolbar_logo)
    const std::string logoRes = App::getInstance().getString(gui_test::R::string::go);
    mMainToolbar->setLogoDescription(logoRes);
    EXPECT_EQ(logoRes, mMainToolbar->getLogoDescription());

    mMainToolbar->setLogoDescription("Logo legend");
    EXPECT_EQ("Logo legend", mMainToolbar->getLogoDescription());
}

TEST_F(ToolbarCts, ContentInsetsLtr) {
    mMainToolbar->setLayoutDirection(View::LAYOUT_DIRECTION_LTR);

    mMainToolbar->setContentInsetsAbsolute(20, 25);
    EXPECT_EQ(20, mMainToolbar->getContentInsetLeft());
    EXPECT_EQ(20, mMainToolbar->getContentInsetStart());
    EXPECT_EQ(25, mMainToolbar->getContentInsetRight());
    EXPECT_EQ(25, mMainToolbar->getContentInsetEnd());

    mMainToolbar->setContentInsetsRelative(40, 20);
    EXPECT_EQ(40, mMainToolbar->getContentInsetLeft());
    EXPECT_EQ(40, mMainToolbar->getContentInsetStart());
    EXPECT_EQ(20, mMainToolbar->getContentInsetRight());
    EXPECT_EQ(20, mMainToolbar->getContentInsetEnd());
}

TEST_F(ToolbarCts, ContentInsetsRtl) {
    mMainToolbar->setLayoutDirection(View::LAYOUT_DIRECTION_RTL);
    pumpFor(100);  // resolve RTL properties (onRtlPropertiesChanged)

    mMainToolbar->setContentInsetsAbsolute(20, 25);
    EXPECT_EQ(20, mMainToolbar->getContentInsetLeft());
    EXPECT_EQ(25, mMainToolbar->getContentInsetStart());
    EXPECT_EQ(25, mMainToolbar->getContentInsetRight());
    EXPECT_EQ(20, mMainToolbar->getContentInsetEnd());

    mMainToolbar->setContentInsetsRelative(40, 20);
    EXPECT_EQ(20, mMainToolbar->getContentInsetLeft());
    EXPECT_EQ(40, mMainToolbar->getContentInsetStart());
    EXPECT_EQ(40, mMainToolbar->getContentInsetRight());
    EXPECT_EQ(20, mMainToolbar->getContentInsetEnd());
}

TEST_F(ToolbarCts, CurrentContentInsetsLtr) {
    mMainToolbar->setLayoutDirection(View::LAYOUT_DIRECTION_LTR);

    mMainToolbar->setContentInsetsRelative(20, 25);
    EXPECT_EQ(20, mMainToolbar->getCurrentContentInsetLeft());
    EXPECT_EQ(20, mMainToolbar->getCurrentContentInsetStart());
    EXPECT_EQ(25, mMainToolbar->getCurrentContentInsetRight());
    EXPECT_EQ(25, mMainToolbar->getCurrentContentInsetEnd());

    mMainToolbar->setContentInsetStartWithNavigation(50);
    EXPECT_EQ(50, mMainToolbar->getContentInsetStartWithNavigation());
    // Since we haven't configured the navigation icon itself, the current
    // content insets should stay the same
    EXPECT_EQ(20, mMainToolbar->getCurrentContentInsetLeft());
    EXPECT_EQ(20, mMainToolbar->getCurrentContentInsetStart());
    EXPECT_EQ(25, mMainToolbar->getCurrentContentInsetRight());
    EXPECT_EQ(25, mMainToolbar->getCurrentContentInsetEnd());

    mMainToolbar->setNavigationIcon(new ColorDrawable(COLOR_GREEN));
    pumpFor(150);
    EXPECT_EQ(50, mMainToolbar->getContentInsetStartWithNavigation());
    // Since we have configured the navigation icon, and the currently set
    // start inset with navigation is bigger than currently set start content
    // inset, we should be getting that bigger value now
    EXPECT_EQ(50, mMainToolbar->getCurrentContentInsetLeft());
    EXPECT_EQ(50, mMainToolbar->getCurrentContentInsetStart());
    EXPECT_EQ(25, mMainToolbar->getCurrentContentInsetRight());
    EXPECT_EQ(25, mMainToolbar->getCurrentContentInsetEnd());

    mMainToolbar->setContentInsetEndWithActions(35);
    EXPECT_EQ(35, mMainToolbar->getContentInsetEndWithActions());
    // Since we haven't configured the menu content, the current content
    // insets should stay the same
    EXPECT_EQ(50, mMainToolbar->getCurrentContentInsetLeft());
    EXPECT_EQ(50, mMainToolbar->getCurrentContentInsetStart());
    EXPECT_EQ(25, mMainToolbar->getCurrentContentInsetRight());
    EXPECT_EQ(25, mMainToolbar->getCurrentContentInsetEnd());

    addToolbarMenu(mMainToolbar->getMenu());
    pumpFor(200);
    EXPECT_EQ(35, mMainToolbar->getContentInsetEndWithActions());
    // Since we have configured the menu content, and the currently set end
    // inset with actions is bigger than the currently set end content inset,
    // we should be getting that bigger value now
    EXPECT_EQ(50, mMainToolbar->getCurrentContentInsetLeft());
    EXPECT_EQ(50, mMainToolbar->getCurrentContentInsetStart());
    EXPECT_EQ(35, mMainToolbar->getCurrentContentInsetRight());
    EXPECT_EQ(35, mMainToolbar->getCurrentContentInsetEnd());
}

TEST_F(ToolbarCts, CurrentContentInsetsRtl) {
    mMainToolbar->setLayoutDirection(View::LAYOUT_DIRECTION_RTL);

    mMainToolbar->setContentInsetsRelative(20, 25);
    EXPECT_EQ(25, mMainToolbar->getCurrentContentInsetLeft());
    EXPECT_EQ(20, mMainToolbar->getCurrentContentInsetStart());
    EXPECT_EQ(20, mMainToolbar->getCurrentContentInsetRight());
    EXPECT_EQ(25, mMainToolbar->getCurrentContentInsetEnd());

    mMainToolbar->setContentInsetStartWithNavigation(50);
    EXPECT_EQ(50, mMainToolbar->getContentInsetStartWithNavigation());
    // Since we haven't configured the navigation icon itself, the current
    // content insets should stay the same
    EXPECT_EQ(25, mMainToolbar->getCurrentContentInsetLeft());
    EXPECT_EQ(20, mMainToolbar->getCurrentContentInsetStart());
    EXPECT_EQ(20, mMainToolbar->getCurrentContentInsetRight());
    EXPECT_EQ(25, mMainToolbar->getCurrentContentInsetEnd());

    mMainToolbar->setNavigationIcon(new ColorDrawable(COLOR_GREEN));
    pumpFor(150);
    EXPECT_EQ(50, mMainToolbar->getContentInsetStartWithNavigation());
    // Since we have configured the navigation icon, and the currently set
    // start inset with navigation is bigger than the currently set start
    // content inset, we should be getting that bigger value now
    EXPECT_EQ(25, mMainToolbar->getCurrentContentInsetLeft());
    EXPECT_EQ(50, mMainToolbar->getCurrentContentInsetStart());
    EXPECT_EQ(50, mMainToolbar->getCurrentContentInsetRight());
    EXPECT_EQ(25, mMainToolbar->getCurrentContentInsetEnd());

    mMainToolbar->setContentInsetEndWithActions(35);
    EXPECT_EQ(35, mMainToolbar->getContentInsetEndWithActions());
    // Since we haven't configured the menu content, the current content
    // insets should stay the same
    EXPECT_EQ(25, mMainToolbar->getCurrentContentInsetLeft());
    EXPECT_EQ(50, mMainToolbar->getCurrentContentInsetStart());
    EXPECT_EQ(50, mMainToolbar->getCurrentContentInsetRight());
    EXPECT_EQ(25, mMainToolbar->getCurrentContentInsetEnd());

    addToolbarMenu(mMainToolbar->getMenu());
    pumpFor(200);
    EXPECT_EQ(35, mMainToolbar->getContentInsetEndWithActions());
    // Since we have configured the menu content, and the currently set start
    // inset with navigation is bigger than the currently set end content
    // inset, we should be getting that bigger value now
    EXPECT_EQ(35, mMainToolbar->getCurrentContentInsetLeft());
    EXPECT_EQ(50, mMainToolbar->getCurrentContentInsetStart());
    EXPECT_EQ(50, mMainToolbar->getCurrentContentInsetRight());
    EXPECT_EQ(35, mMainToolbar->getCurrentContentInsetEnd());
}

TEST_F(ToolbarCts, PopupTheme) {
    // AOSP: R.style.ToolbarPopupTheme_Test - a test-app style absent from
    // the gui test pak; a real gui_test style id stands in.
    mMainToolbar->setPopupTheme(gui_test::R::style::Theme_Empty);
    // The port's setPopupTheme stores the id (it re-wraps no popup context -
    // toolbar.cc:198-212, no ContextThemeWrapper), so AOSP's
    // assertEquals(resId, getPopupTheme()) is exactly the stored-id
    // round-trip.
    EXPECT_EQ(gui_test::R::style::Theme_Empty, mMainToolbar->getPopupTheme());
}

TEST_F(ToolbarCts, NavigationOnClickListener) {
    int clicks = 0;
    mMainToolbar->setNavigationOnClickListener([&clicks](View&) { clicks++; });

    EXPECT_EQ(0, clicks);  // verify(listener, never()).onClick(any(View.class))

    mMainToolbar->getNavigationView()->performClick();
    EXPECT_EQ(1, clicks);  // verify(listener, times(1)).onClick(any(View.class))

    EXPECT_EQ(1, clicks);  // verifyNoMoreInteractions(mockListener)
}

// FIXED (2026-10-15): the framework path was already 36-faithful (the pushes
// live in ActionMenuItemView::updateTextButtonVisibility, reached via
// initialize -> setIcon/setTitle); the original red was TEST-SIDE - the menu
// rebuild dropped the icons AOSP's toolbar_menu.xml gives every item, under
// which 36 correctly reports null description (title-fallback needs the
// icon). Icons restored above; the case now exercises the real 36 semantics.
TEST_F(ToolbarCts, ItemViewAttributes) {
    addToolbarMenu(mMainToolbar->getMenu());
    pumpFor(200);

    Menu* menu = mMainToolbar->getMenu();

    MenuItem* menuItem1 = menu->findItem(ID_HIGHLIGHT);
    ASSERT_NE(nullptr, menuItem1);
    EXPECT_FALSE(menuItem1->getContentDescription().empty());
    EXPECT_FALSE(menuItem1->getTooltipText().empty());

    View* itemView1 = GUIEnvironment::content()->findViewById(menuItem1->getItemId());
    ASSERT_NE(nullptr, itemView1);
    EXPECT_EQ(menuItem1->getContentDescription(), itemView1->getContentDescription());
    EXPECT_EQ(menuItem1->getTooltipText(), itemView1->getTooltipText());

    MenuItem* menuItem2 = menu->findItem(ID_EDIT);
    ASSERT_NE(nullptr, menuItem2);
    EXPECT_TRUE(menuItem2->getContentDescription().empty());
    EXPECT_TRUE(menuItem2->getTooltipText().empty());

    View* itemView2 = GUIEnvironment::content()->findViewById(menuItem2->getItemId());
    ASSERT_NE(nullptr, itemView2);
    EXPECT_EQ(menuItem2->getTitle(), itemView2->getContentDescription());
    EXPECT_EQ(menuItem2->getTitle(), itemView2->getTooltipText());
}

TEST_F(ToolbarCts, KeyShortcuts) {
    GTEST_SKIP() << "not portable yet: the case drives Activity.dispatchKeyShortcut"
            "Event(KeyEvent) from the instrumentation and counts the activity's "
            "onKeyShortcut/onPrepareOptionsMenu/onCreateOptionsMenu callbacks; "
            "CDROID has no Activity layer. android-36 signature: android/app/"
            "Activity.java:4580 public boolean dispatchKeyShortcutEvent(KeyEvent event)";
}

}  // namespace
