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
#ifndef __MENUITEM_IMPL_H__
#define __MENUITEM_IMPL_H__
#include <core/cdroidefs.h>
#include <core/context.h>
#include <menu/menuitem.h>
#include <menu/menuview.h>
#include <menu/menubuilder.h>
namespace cdroid{
class CDROID_PUBLIC_API MenuItemImpl:public MenuItem {
private:
    static constexpr int SHOW_AS_ACTION_MASK = SHOW_AS_ACTION_NEVER |
            SHOW_AS_ACTION_IF_ROOM |
            SHOW_AS_ACTION_ALWAYS;
    static constexpr int CHECKABLE      = 0x00000001;
    static constexpr int CHECKED        = 0x00000002;
    static constexpr int EXCLUSIVE      = 0x00000004;
    static constexpr int HIDDEN         = 0x00000008;
    static constexpr int ENABLED        = 0x00000010;
    static constexpr int IS_ACTION      = 0x00000020;
    static constexpr int NO_ICON = 0;

    int mId;
    int mGroup;
    int mCategoryOrder;
    int mOrdering;
    std::string mTitle;   // resident: the ctor always sets it
    // AOSP MenuItemImpl keeps these @Nullable (null until set); lazy heap slots,
    // freed in ~MenuItemImpl. An empty assignment clears the slot (empty == null,
    // the codebase-wide convention) so never-set items carry 8 nullptr bits each.
    std::string* mTitleCondensed = nullptr;
    Intent* mIntent = nullptr;
    int mShortcutNumericChar;
    int mShortcutNumericModifiers = KeyEvent::META_CTRL_ON;
    int mShortcutAlphabeticChar;
    int mShortcutAlphabeticModifiers = KeyEvent::META_CTRL_ON;

    Drawable* mIconDrawable;
    int mIconResId = NO_ICON;

    RefPtr<ColorStateList> mIconTintList;
    int mIconTintMode;
    bool mHasIconTint = false;
    bool mHasIconTintMode = false;
    bool mNeedToApplyIconTint = false;
    bool mIsActionViewExpanded = false;

    /** The menu to which this item belongs */
    MenuBuilder* mMenu;
    /** If this item should launch a sub menu, this is the sub menu to launch */
    SubMenuBuilder* mSubMenu;

    Runnable mItemCallback;
    MenuItem::OnMenuItemClickListener mClickListener;

    int mFlags = ENABLED;

    int mShowAsAction = SHOW_AS_ACTION_NEVER;

    View* mActionView;
    ActionProvider* mActionProvider;
    OnActionExpandListener mOnActionExpandListener;

    ContextMenuInfo* mMenuInfo;

    std::string* mContentDescription = nullptr;
    std::string* mTooltipText = nullptr;
private:
    static void appendModifier(std::string& sb, int mask, int modifier, const std::string& label);
    Drawable* applyIconTintIfNecessary(Drawable* icon);
public:
    MenuItemImpl(MenuBuilder* menu, int group, int id, int categoryOrder, int ordering,
            const std::string& title, int showAsAction);
    ~MenuItemImpl()override;
    bool invoke();

    bool isEnabled()const override;
    MenuItem& setEnabled(bool enabled)override;

    int getGroupId()const override;
    int getItemId()const override;
    int getOrder()const override;
    int getOrdering()const;

    Intent* getIntent()override;
    MenuItem& setIntent(Intent* intent)override;

    Runnable getCallback();
    MenuItem& setCallback(Runnable callback);

    int getAlphabeticShortcut()const override;
    int getAlphabeticModifiers()const override;

    MenuItem& setAlphabeticShortcut(int alphaChar)override;
    MenuItem& setAlphabeticShortcut(int alphaChar, int alphaModifiers)override;

    int getNumericShortcut()const override;
    int getNumericModifiers()const override;

    MenuItem& setNumericShortcut(int numericChar) override;
    MenuItem& setNumericShortcut(int numericChar, int numericModifiers) override;
    MenuItem& setShortcut(int numericChar, int alphaChar) override;
    MenuItem& setShortcut(int numericChar, int alphaChar, int numericModifiers,int alphaModifiers) override;

    int getShortcut()const;
    std::string getShortcutLabel();
    bool shouldShowShortcut();

    SubMenu* getSubMenu()override;
    bool hasSubMenu()const override;
    void setSubMenu(SubMenuBuilder* subMenu);

    std::string getTitle()override;
    std::string getTitleForItemView(MenuView::ItemView* itemView);
    MenuItem& setTitle(const std::string& title)override;

    std::string getTitleCondensed()override;
    MenuItem& setTitleCondensed(const std::string& title)override;

    Drawable* getIcon()override;
    MenuItem& setIcon(Drawable* icon)override;
    MenuItem& setIcon(int iconResId)override;

    MenuItem& setIconTintList(const RefPtr<ColorStateList>& iconTintList)override;
    const RefPtr<ColorStateList> getIconTintList()override;

    MenuItem& setIconTintMode(int iconTintMode)override;
    int getIconTintMode()const override;

    bool isCheckable() const override;
    MenuItem& setCheckable(bool checkable)override;

    void setExclusiveCheckable(bool exclusive);
    bool isExclusiveCheckable()const;

    bool isChecked() const override;
    MenuItem& setChecked(bool checked)override;
    void setCheckedInt(bool checked);

    bool isVisible()const override;
    bool setVisibleInt(bool shown);
    MenuItem& setVisible(bool shown)override;

    MenuItem& setOnMenuItemClickListener(const MenuItem::OnMenuItemClickListener& clickListener)override;

    void setMenuInfo(ContextMenuInfo* menuInfo);
    ContextMenuInfo* getMenuInfo()override;

    void actionFormatChanged();

    bool shouldShowIcon()const;

    bool isActionButton()const;

    bool requestsActionButton();
    bool requiresActionButton()override;

    bool requiresOverflow()override;

    void setIsActionButton(bool isActionButton);

    bool showsTextAsAction()const;

    void setShowAsAction(int actionEnum) override;

    MenuItem& setActionView(View* view)override;
    MenuItem& setActionView(int resId)override;

    View* getActionView()override;

    ActionProvider* getActionProvider()override;
    MenuItem& setActionProvider(ActionProvider* actionProvider)override;

    MenuItem& setShowAsActionFlags(int actionEnum)override;

    bool expandActionView()override;
    bool collapseActionView()override;

    MenuItem& setOnActionExpandListener(const OnActionExpandListener& listener)override;

    bool hasCollapsibleActionView();
    void setActionViewExpanded(bool isExpanded);

    bool isActionViewExpanded()const override;
    
    MenuItem& setContentDescription(const std::string&contentDescription)override;
    std::string getContentDescription()override;

    MenuItem& setTooltipText(const std::string& tooltipText)override;
    std::string getTooltipText()override;
};
}/*endof namespace*/
#endif/*__MENUITEM_IMPL_H__*/
