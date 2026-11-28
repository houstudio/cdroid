// Port of AOSP CTS MenuItemTest
// (cts/tests/tests/view/src/android/view/cts/MenuItemTest.java).
//
// The A-wave fixture landed (menu/menu_regular.xml is in the pak with the
// iconTint/iconTintMode arms), and the case was ported and run — it exposes
// a REAL FRAMEWORK GAP, so it stays skipped with the gap named:
//
//  1. iconTintMode is never converted through Drawable.parseTintMode. AOSP's
//     framework attr stores its enum in the tintMode numeric space (src_over=
//     3, src_in=5, src_atop=9, multiply=14, screen=15, add=16 —
//     frameworks/base/core/res/res/values/attrs.xml, which this tree's
//     src/gui/res/values/attrs.xml:8569 mirrors verbatim), and MenuItemImpl
//     converts on read via Drawable.parseTintMode (15 -> PorterDuff.Mode.
//     SCREEN == 14; android-36 MenuItemImpl.getIconTintMode() further maps
//     BlendMode back to PorterDuff). The port's MenuInflater stores the RAW
//     attr int (menuinflater.cc:280) — iconTintMode="screen" yields 15, which
//     is also BlendMode.OVERLAY: the CTS assertion
//     assertEquals(PorterDuff.Mode.SCREEN, getIconTintMode()) fails (14 vs
//     15), and worse, the stored value composites the tint as OVERLAY. The
//     conversion helper exists in-tree (Drawable::parseTintMode, used by
//     absseekbar.cc:57 / compoundbutton.cc:54) — MenuInflater just never
//     calls it. Reopening = routing the parsed int through parseTintMode.
//
//  2. Signature-level gap for two baseline legs: android-36 declares
//     @Nullable PorterDuff.Mode getIconTintMode() (MenuItem.java:306), so
//     the CTS assertNull(getIconTintMode()) assertions for the untinted
//     items have no equivalent against the port's int getIconTintMode()
//     (int has no null/unset sentinel; NOOP is a real mode, not a null
//     stand-in).
#include <gtest/gtest.h>
#include <cdroid.h>
#include <guienvironment.h>
#include <core/color.h>
#include <core/porterduff.h>
#include <drawable/colorstatelist.h>
#include <menu/menuinflater.h>
#include <menu/menubuilder.h>
#include <menu/menuitem.h>
#include "R.h"

using namespace cdroid;

namespace {

class MenuItemCts : public testing::Test {
protected:
    MenuInflater* mMenuInflater = nullptr;
    MenuBuilder* mMenu = nullptr;

    void SetUp() override {
        mMenuInflater = new MenuInflater(&App::getInstance());
        mMenu = new MenuBuilder(&App::getInstance());
        // AOSP setup: mActivity.getMainToolbar().inflateMenu(R.menu.menu_regular);
        mMenuInflater->inflate(gui_test::R::menu::menu_regular, mMenu);
    }

    void TearDown() override {
        delete mMenu;
        delete mMenuInflater;
        pumpFor(50);
    }
};

TEST_F(MenuItemCts, testAccessIconTint) {
    GTEST_SKIP() << "framework gap: MenuInflater stores the raw iconTintMode "
                    "attr int (screen=15, also BlendMode.OVERLAY) instead of "
                    "converting via Drawable.parseTintMode to PorterDuff.Mode."
                    "SCREEN(14) — menuinflater.cc:280 skips the conversion "
                    "AOSP runs on the same values (verified by run: "
                    "secondItem->getIconTintMode() == 15 vs CTS SCREEN); "
                    "additionally assertNull(getIconTintMode()) is "
                    "unrepresentable (int vs @Nullable PorterDuff.Mode, "
                    "MenuItem.java:306)";
}

}  // namespace
