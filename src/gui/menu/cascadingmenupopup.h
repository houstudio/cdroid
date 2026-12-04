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
#ifndef __CASCADING_MENU_POPUP_H__
#define __CASCADING_MENU_POPUP_H__
#include <core/cdroidefs.h>
#include <widget/listview.h>
#include <widget/popupwindow.h>
#include <menu/menupopup.h>
#include <menu/menuitemhoverlistener.h>
namespace cdroid{
class MenuAdapter;
class MenuPopupWindow;
class CDROID_PUBLIC_API CascadingMenuPopup:public MenuPopup{// implements MenuPresenter, OnKeyListener,PopupWindow.OnDismissListener {
private:
    static constexpr int HORIZ_POSITION_LEFT = 0;
    static constexpr int HORIZ_POSITION_RIGHT = 1;
    static constexpr int SUBMENU_TIMEOUT_MS = 200;
    class CascadingMenuInfo;
private:
    Context* mContext;
    int mMenuMaxWidth = 0;
    int mPopupStyleAttr = 0;
    int mPopupStyleRes = 0;
    Handler* mSubMenuHoverHandler;
    std::vector<MenuBuilder*> mPendingMenus;
    std::vector<CascadingMenuInfo*> mShowingMenus;
    // Infos whose window has been dismissed but not yet freed. They cannot be
    // deleted synchronously inside onCloseMenu because that call may run from
    // within the window's own dismiss() listener (ListPopupWindow::dismiss
    // touches its members after firing the listener); they are reclaimed when
    // the popup itself is destroyed.
    std::vector<CascadingMenuInfo*> mRecycledMenus;
    ViewTreeObserver::OnGlobalLayoutListener mGlobalLayoutListener;
    View::OnAttachStateChangeListener mAttachStateChangeListener;
    MenuItemHoverListener mMenuItemHoverListener;

    int mRawDropDownGravity = Gravity::NO_GRAVITY;
    int mDropDownGravity = Gravity::NO_GRAVITY;
    View* mAnchorView;
    View* mShownAnchorView;
    int mLastPosition = 0;
    int mXOffset = 0;
    int mYOffset = 0;
    bool mOverflowOnly = false;
    bool mHasXOffset = false;
    bool mHasYOffset = false;
    bool mForceShowIcon = false;
    bool mShowTitle = false;
    Callback mPresenterCallback;
    ViewTreeObserver* mTreeObserver=nullptr;
    PopupWindow::OnDismissListener mOnDismissListener;
    int mItemLayout = 0;

    /** Whether popup menus should disable exit animations when closing. */
    bool mShouldCloseImmediately = false;
private:
    void onGlobalLayout();
    void onViewAttachedToWindow(View&);
    void onViewDetachedFromWindow(View&);
    void onItemHoverExit(MenuBuilder& menu,MenuItem& item);
    void onItemHoverEnter(MenuBuilder& menu,MenuItem& item);
    MenuPopupWindow* createPopupWindow();
    int getInitialMenuPosition()const;
    int getNextMenuPosition(int nextMenuWidth);
    void showMenu(MenuBuilder* menu);
    MenuItem* findMenuItemForSubmenu(MenuBuilder* parent, MenuBuilder* submenu);
    View* findParentViewForSubmenu(CascadingMenuInfo* parentInfo, MenuBuilder* submenu);
    int findIndexOfAddedMenu(MenuBuilder* menu);
public:
    CascadingMenuPopup(Context* context,View* anchor, int popupStyleAttr, int popupStyleRes, bool overflowOnly);
    ~CascadingMenuPopup()override;
    void setForceShowIcon(bool forceShow)override;

    void show() override;
    void dismiss() override;
    bool isShowing() override;
    void addMenu(MenuBuilder* menu)override;

    bool onKey(View& v, int keyCode, KeyEvent& event);
    void onDismiss();
    void updateMenuView(bool cleared)override;

    void setCallback(const Callback& cb) override;
    bool onSubMenuSelected(SubMenuBuilder* subMenu)override;
    void onCloseMenu(MenuBuilder* menu, bool allMenusAreClosing)override;

    bool flagActionItems()override;

    Parcelable* onSaveInstanceState()override;
    void onRestoreInstanceState(Parcelable& state)override;

    void setGravity(int dropDownGravity)override;
    void setAnchorView(View* anchor)override;

    void setOnDismissListener(const PopupWindow::OnDismissListener& listener)override;

    ListView* getListView()const override;

    void setHorizontalOffset(int x)override;
    void setVerticalOffset(int y)override;
    void setShowTitle(bool showTitle) override;
};
class CDROID_PUBLIC_API CascadingMenuPopup::CascadingMenuInfo {
public:
    MenuPopupWindow* window;
    MenuAdapter* adapter;
    MenuBuilder* menu;
    int position;
public:
    CascadingMenuInfo(MenuPopupWindow* window,MenuAdapter* adapter,MenuBuilder* menu,int position);
    ~CascadingMenuInfo();
    ListView* getListView();
};
}/*endof namespace*/
#endif/*__CASCADING_MENU_POPUP_H__*/
