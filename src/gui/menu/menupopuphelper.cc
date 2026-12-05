/*********************************************************************************
 * Copyright (C) [2019] [houzh@msn.com]
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
 *********************************************************************************/
#include <core/cdroidefs.h>   // CDROID_PUBLIC_API (internal_R.h is this TU's first cdroid header)
#include <widget/internal_R.h>
#include <menu/menupopup.h>
#include <menu/menupopuphelper.h>
#include <menu/standardmenupopup.h>
#include <menu/cascadingmenupopup.h>
namespace cdroid{
using namespace cdroid::internal;

MenuPopupHelper::MenuPopupHelper(Context* context, MenuBuilder* menu)
    :MenuPopupHelper(context, menu, nullptr, false, R::attr::popupMenuStyle, 0){
}

MenuPopupHelper::MenuPopupHelper(Context* context, MenuBuilder* menu, View* anchorView)
    :MenuPopupHelper(context, menu, anchorView, false, R::attr::popupMenuStyle, 0){
}

MenuPopupHelper::MenuPopupHelper(Context* context, MenuBuilder* menu, View* anchorView,
        bool overflowOnly, int popupStyleAttr)
    :MenuPopupHelper(context, menu, anchorView, overflowOnly, popupStyleAttr, 0){
}

MenuPopupHelper::MenuPopupHelper(Context* context,MenuBuilder* menu, View* anchorView, bool overflowOnly,
        int popupStyleAttr, int popupStyleRes) {
    mContext = context;
    mMenu = menu;
    mPopup= nullptr;
    mAnchorView = anchorView;
    mOverflowOnly = overflowOnly;
    mPopupStyleAttr= popupStyleAttr;
    mPopupStyleRes = popupStyleRes;
}

MenuPopupHelper::~MenuPopupHelper(){
    delete mPopup;
}

void MenuPopupHelper::setOnDismissListener(const PopupWindow::OnDismissListener& listener) {
    mOnDismissListener = listener;
}

void MenuPopupHelper::setAnchorView(View* anchor) {
    mAnchorView = anchor;
}

void MenuPopupHelper::setForceShowIcon(bool forceShowIcon) {
    mForceShowIcon = forceShowIcon;
    if (mPopup != nullptr) {
        mPopup->setForceShowIcon(forceShowIcon);
    }
}

void MenuPopupHelper::setGravity(int gravity) {
    mDropDownGravity = gravity;
}

int MenuPopupHelper::getGravity()const{
    return mDropDownGravity;
}

void MenuPopupHelper::show() {
    if (!tryShow()) {
        throw std::logic_error("MenuPopupHelper cannot be used without an anchor");
    }
}

void MenuPopupHelper::show(int x, int y) {
    if (!tryShow(x, y)) {
        throw std::logic_error("MenuPopupHelper cannot be used without an anchor");
    }
}

MenuPopup* MenuPopupHelper::getPopup() {
    if (mPopup != nullptr && !mPopup->isShowing()) {
        // The previous popup was dismissed; reclaim it before building a fresh
        // one. This is a safe point (no dismiss() on the call stack), so the
        // destructor may free the popup windows without re-entering a listener.
        delete mPopup;
        mPopup = nullptr;
    }
    if (mPopup == nullptr) {
        mPopup = createPopup();
    }
    return mPopup;
}

bool MenuPopupHelper::tryShow() {
    if (isShowing()) {
        return true;
    }

    if (mAnchorView == nullptr) {
        return false;
    }

    showPopup(0, 0, false, false);
    return true;
}

bool MenuPopupHelper::tryShow(int x, int y) {
    if (isShowing()) {
        return true;
    }

    if (mAnchorView == nullptr) {
        return false;
    }

    showPopup(x, y, true, true);
    return true;
}

MenuPopup* MenuPopupHelper::createPopup() {
    Point size;
    WindowManager::getInstance().getDefaultDisplay().getSize(size);
    Rect maxWindowBounds = {0,0,size.x,size.y};

    const int smallestWidth = std::min(maxWindowBounds.width, maxWindowBounds.height);
    const int minSmallestWidthCascading = mContext->getDimensionPixelSize(R::dimen::cascading_menus_min_smallest_width);
    const bool enableCascadingSubmenus = (smallestWidth >= minSmallestWidthCascading);

    MenuPopup* popup = nullptr;
    if (enableCascadingSubmenus||1) {
        popup = new CascadingMenuPopup(mContext, mAnchorView, mPopupStyleAttr,mPopupStyleRes, mOverflowOnly);
    } else {
        popup = new StandardMenuPopup(mContext, mMenu, mAnchorView, mPopupStyleAttr, mPopupStyleRes, mOverflowOnly);
    }
    // Assign immutable properties.
    popup->addMenu(mMenu);
    popup->setOnDismissListener([this](){
        onDismiss();
    });//mInternalOnDismissListener);

    // Assign mutable properties. These may be reassigned later.
    popup->setAnchorView(mAnchorView);
    popup->setCallback(mPresenterCallback);
    popup->setForceShowIcon(mForceShowIcon);
    popup->setGravity(mDropDownGravity);

    return popup;
}

void MenuPopupHelper::showPopup(int xOffset, int yOffset, bool useOffsets, bool showTitle) {
    MenuPopup* popup = getPopup();
    popup->setShowTitle(showTitle);

    if (useOffsets) {
        // If the resolved drop-down gravity is RIGHT, the popup's right
        // edge will be aligned with the anchor view. Adjust by the anchor
        // width such that the top-right corner is at the X offset.
        const int hgrav = Gravity::getAbsoluteGravity(mDropDownGravity,
                mAnchorView->getLayoutDirection()) & Gravity::HORIZONTAL_GRAVITY_MASK;
        if (hgrav == Gravity::RIGHT) {
            xOffset -= mAnchorView->getWidth();
        }

        popup->setHorizontalOffset(xOffset);
        popup->setVerticalOffset(yOffset);

        // Set the transition epicenter to be roughly finger (or mouse cursor)
        // sized and centered around the offset position. This will give
        // the appearance that the window is emerging from the touch point.
        const float density = mContext->getDisplayMetrics().density;
        const int halfSize = (int) (TOUCH_EPICENTER_SIZE_DP * density / 2);
        Rect epicenter={xOffset - halfSize, yOffset - halfSize, 2*halfSize, 2*halfSize};
        popup->setEpicenterBounds(epicenter);
    }
    popup->show();
}

void MenuPopupHelper::dismiss() {
    if (isShowing()) {
        mPopup->dismiss();
    }
}

void MenuPopupHelper::onDismiss() {
    // NOTE: do not null out mPopup here. AOSP drops the reference so the GC
    // can reclaim it; in C++ the helper owns mPopup, and freeing it now would
    // run ~CascadingMenuPopup (which releases the popup windows) from inside
    // the window's own dismiss() listener -- a use-after-free, since
    // ListPopupWindow::dismiss touches its members after firing the listener.
    // The dismissed popup is reclaimed lazily by getPopup() before the next
    // show, or by ~MenuPopupHelper. isShowing() still returns false because
    // CascadingMenuPopup::isShowing() checks its (now empty) shown-menu list.
    if (mOnDismissListener != nullptr) {
        mOnDismissListener();//.onDismiss();
    }
}

bool MenuPopupHelper::isShowing() {
    return (mPopup != nullptr) && mPopup->isShowing();
}

void MenuPopupHelper::setPresenterCallback(const MenuPresenter::Callback& cb) {
    mPresenterCallback = cb;
    if (mPopup != nullptr) {
        mPopup->setCallback(cb);
    }
}

}/*endof namespace*/
