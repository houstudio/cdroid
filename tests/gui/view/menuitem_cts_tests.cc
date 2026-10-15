// Port of AOSP CTS MenuItemTest
// (cts/tests/tests/view/src/android/view/cts/MenuItemTest.java).
//
// The icon-tint API surface is ported (MenuItem::setIconTintList /
// setIconTintMode / getIconTintList / getIconTintMode, menuitem.h:68-74), and
// MenuInflater parses android:iconTint / iconTintMode from menu XML
// (menuinflater.cc:275-281, MenuItem_iconTint/iconTintMode styleables). What
// the case still lacks:
//  1. The test-side pak asset: a menu XML with XML-declared tints standing
//     for R.menu.menu_regular (tests/gui/assets/menu/ has no such file; the
//     CTS baseline is first item iconTint=@android:color/white + default
//     mode, second item iconTintMode=screen, third item neither). Reviving
//     needs the asset + R.h regen + pak rebuild (not done in this pass).
//  2. A signature-level gap for two baseline legs: android-36 declares
//     @Nullable PorterDuff.Mode getIconTintMode() (MenuItem.java:306), so
//     the CTS assertNull(getIconTintMode()) assertions for the untinted
//     items have no equivalent against the port's int getIconTintMode()
//     (no null/unset sentinel).
#include <gtest/gtest.h>

namespace {

class MenuItemCts : public testing::Test {};

TEST_F(MenuItemCts, testAccessIconTint) {
    GTEST_SKIP() << "only the test pak asset is missing: no menu XML with "
                    "iconTint/iconTintMode attributes exists in "
                    "tests/gui/assets/menu/ to stand in for R.menu."
                    "menu_regular (CTS baseline: iconTint=white + default "
                    "mode / iconTintMode=screen / neither), and the pak + "
                    "R.h would need a rebuild; additionally "
                    "assertNull(getIconTintMode()) is unrepresentable - the "
                    "port returns int, android-36 returns @Nullable "
                    "PorterDuff.Mode (MenuItem.java:306)";
}

}  // namespace
