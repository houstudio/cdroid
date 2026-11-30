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
#ifndef __ACTION_MENU_PRESENTER_H__
#define __ACTION_MENU_PRESENTER_H__
#include <core/cdroidefs.h>
#include <menu/menupopuphelper.h>
#include <menu/basemenupresenter.h>
#include <menu/menubuilder.h>
#include <widget/imagebutton.h>
#include <animation/animator.h>
namespace cdroid{
class ActionMenuView;
class ActionMenuItemView;
class CDROID_PUBLIC_API ActionMenuPresenter:public BaseMenuPresenter{//implements ActionProvider.SubUiVisibilityListener {
private:
    static constexpr int ITEM_ANIMATION_DURATION = 150;
    static constexpr bool ACTIONBAR_ANIMATIONS_ENABLED = false;
    /* AOSP keeps SavedState private (Java's CREATOR protocol is reachable
     * regardless); the port's creator registration is a namespace-scope
     * struct that must name the type, so the name rides public. */
public:
    class SavedState;
private:
    class OverflowMenuButton;
    class OverflowPopup;
    class ActionButtonSubmenu;
    class ItemAnimationInfo;
    class MenuItemLayoutInfo;
    class OverflowMenuButtonForwardingListener;

    OverflowMenuButton* mOverflowButton;
    Drawable* mPendingOverflowIcon;
    bool mPendingOverflowIconSet;
    bool mReserveOverflow;
    bool mReserveOverflowSet;
    bool mMaxItemsSet;
    bool mStrictWidthLimit;
    bool mWidthLimitSet;
    bool mExpandedActionViewsExclusive;
    int mWidthLimit;
    int mActionItemWidthLimit;
    int mMaxItems;
    int mMinCellSize;
    int mOpenSubMenuId;

    // Group IDs that have been added as actions - used temporarily, allocated here for reuse.
    SparseBooleanArray mActionButtonGroups;

    OverflowPopup* mOverflowPopup;
    ActionButtonSubmenu* mActionButtonPopup;
    // The overflow popup while its open-runnable is still queued (androidx
    // OpenOverflowRunnable.mPopup — the pointer must stay reachable so the
    // drop points can free the popup the closure captured raw).
    OverflowPopup* mPendingPopup = nullptr;

    Runnable mPostedOpenRunnable;
    //ActionMenuPopupCallback mPopupCallback;
    ActionMenuItemView::PopupCallback mPopupCallback;

    //PopupPresenterCallback mPopupPresenterCallback = new PopupPresenterCallback();
    MenuPresenter::Callback mPopupPresenterCallback;

    // These collections are used to store pre- and post-layout information for menu items,
    // which is used to determine appropriate animations to run for changed items.
    SparseArray<MenuItemLayoutInfo*> mPreLayoutItems;
    SparseArray<MenuItemLayoutInfo*> mPostLayoutItems;
    // The list of currently running animations on menu items.
    std::vector<ItemAnimationInfo*> mRunningItemAnimations;
    ViewTreeObserver::OnPreDrawListener mItemAnimationPreDrawListener;
    View::OnAttachStateChangeListener mAttachStateChangeListener;
private:
    void computeMenuItemAnimationInfo(bool preLayout);
    void runItemAnimations();
    void setupItemAnimations();
    View* findViewForItem(MenuItem* item);
public:
    ActionMenuPresenter(Context* context);
    ~ActionMenuPresenter() override;
    void initForMenu(Context* context, MenuBuilder* menu)override;
    // AOSP ActionMenuPresenter.onConfigurationChanged — not a View override
    // (MenuPresenter has no base here); driven by the owning ActionMenuView.
    void onConfigurationChanged(Configuration& newConfig);
    void setWidthLimit(int width, bool strict);
    void setReserveOverflow(bool reserveOverflow);

    void setItemLimit(int itemCount);

    void setExpandedActionViewsExclusive(bool isExclusive);

    void setOverflowIcon(Drawable* icon);
    Drawable* getOverflowIcon();

    ViewGroup* getMenuView(ViewGroup* root) override;

    View* getItemView(MenuItemImpl* item, View* convertView, ViewGroup* parent)override;

    void bindItemView(MenuItemImpl* item, View* itemView)override;

    bool shouldIncludeItem(int childIndex, MenuItemImpl* item)override;

    void updateMenuView(bool cleared) override;

    bool filterLeftoverView(ViewGroup* parent, int childIndex) override;

    bool onSubMenuSelected(SubMenuBuilder* subMenu)override;

    bool showOverflowMenu();
    bool hideOverflowMenu();

    /**
     * Dismiss all popup menus - overflow and submenus.
     * @return true if popups were dismissed, false otherwise. (This can be because none were open.)
     */
    bool dismissPopupMenus();
    /**
     * Dismiss all submenu popups.
     *
     * @return true if popups were dismissed, false otherwise. (This can be because none were open.)
     */
    bool hideSubMenus();

    bool isOverflowMenuShowing()const;
    bool isOverflowMenuShowPending()const;

    bool isOverflowReserved() const;

    bool flagActionItems()override;

    void onCloseMenu(MenuBuilder* menu, bool allMenusAreClosing)override;

    Parcelable* onSaveInstanceState() override;
    void onRestoreInstanceState(Parcelable& state) override;
    virtual void onSubUiVisibilityChanged(bool isVisible);

    void setMenuView(ActionMenuView* menuView);
};/*endof ActionMenuPresenter*/

/* AOSP ActionMenuPresenter.SavedState (ActionMenuPresenter.java:814): a bare
 * Parcelable (NOT AbsSavedState upstream — no superState rides along) holding
 * the open submenu's item id. */
class CDROID_PUBLIC_API ActionMenuPresenter::SavedState:public Parcelable {
public:
    int openSubMenuId = 0;
    SavedState() = default;
    explicit SavedState(Parcel& in) : openSubMenuId(in.readInt()) {}
    void writeToParcel(Parcel& dest, int flags) override {
        dest.writeInt(openSubMenuId);
    }
};

class CDROID_PUBLIC_API ActionMenuPresenter::OverflowMenuButton:public ImageButton,ActionMenuView::ActionMenuChildView {
private:
    ActionMenuPresenter*mPresenter;
    ForwardingListener*mForwardListener;
protected:
    bool setFrame(int l, int t, int r, int b)override;
public:
    OverflowMenuButton(ActionMenuPresenter*p,Context* context);
    ~OverflowMenuButton()override;
    bool performClick() override;
    bool needsDividerBefore() override;
    bool needsDividerAfter() override;
    void onInitializeAccessibilityNodeInfoInternal(AccessibilityNodeInfo& info)override;
};

class CDROID_PUBLIC_API ActionMenuPresenter::OverflowPopup:public MenuPopupHelper {
private:
    ActionMenuPresenter*mPresenter;
protected:
    void onDismiss() override;
public:
    OverflowPopup(Context* context, MenuBuilder* menu, View* anchorView,ActionMenuPresenter*p,bool overflowOnly);
};

class CDROID_PUBLIC_API ActionMenuPresenter::ActionButtonSubmenu:public MenuPopupHelper {
private:
    ActionMenuPresenter*mPresenter;
protected:
    void onDismiss()override;
public:
    ActionButtonSubmenu(Context* context, SubMenuBuilder* subMenu, View* anchorView,ActionMenuPresenter*p);
};

/*class ActionMenuPresenter::PopupPresenterCallback:public MenuPresenter::Callback {
public:
    bool onOpenSubMenu(MenuBuilder& subMenu) override;
    void onCloseMenu(MenuBuilder& menu, bool allMenusAreClosing) override;
};

class CDROID_PUBLIC_API ActionMenuPresenter::OpenOverflowRunnable:public Runnable {
private:
    OverflowPopup* mPopup;
public:
    OpenOverflowRunnable(OverflowPopup* popup) {
        mPopup = popup;
    }
    void run();
};

class CDROID_PUBLIC_API ActionMenuPresenter::ActionMenuPopupCallback:public ActionMenuItemView::PopupCallback {
public:
    ShowableListMenu* getPopup() override{
        return mActionButtonPopup != nullptr ? mActionButtonPopup->getPopup() : nullptr;
    }
};*/

class CDROID_PUBLIC_API ActionMenuPresenter::MenuItemLayoutInfo {
public:
    View* view;
    int left;
    int top;
public:
    MenuItemLayoutInfo(View* view, bool preLayout);
};

class CDROID_PUBLIC_API ActionMenuPresenter::ItemAnimationInfo {
public:
    int id;
    MenuItemLayoutInfo* menuItemLayoutInfo;
    sp<Animator> animator;   // AOSP: GC-owned; sp drop frees after the end unwind
    int animType;
    static constexpr int MOVE = 0;
    static constexpr int FADE_IN = 1;
    static constexpr int FADE_OUT = 2;
public:
    ItemAnimationInfo(int id, MenuItemLayoutInfo* info, sp<Animator> anim, int animType);
    /* AOSP's ItemAnimationInfo holds the animator and both drop together
     * when the end listener removes the info from mRunningItemAnimations
     * (GC does the reclamation there). Here the info owns the animator and
     * its dtor IS that reclamation. */
    ~ItemAnimationInfo();
};
}/*endof namespace*/
#endif/*__ACTION_MENU_PRESENTER_H__*/
