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
#ifndef __TOOLBAR_H__
#define __TOOLBAR_H__
#include <core/cdroidefs.h>
#include <widget/textview.h>
#include <widget/imageview.h>
#include <widget/imagebutton.h>
#include <view/viewgroup.h>
#include <menu/menu.h>
#include <menu/menuitem.h>
#include <menu/menuitemimpl.h>
#include <menu/menupresenter.h>
#include <menu/actionmenuitemview.h>
#include <menu/actionmenupresenter.h>
#include <widget/actionbar.h>
#include <widget/rtlspacinghelper.h>

namespace cdroid{
class ActionMenuView;
class Menu;
class MenuInflater;
class CDROID_PUBLIC_API Toolbar:public ViewGroup{
public:
    class LayoutParams:public ActionBar::LayoutParams{
    public:
        static constexpr int CUSTOM = 0;
        static constexpr int SYSTEM = 1;
        static constexpr int EXPANDED = 2;
        int mViewType = CUSTOM;
    public:
        LayoutParams(Context* c,const AttributeSet& attrs);
        LayoutParams(int width, int height);
        LayoutParams(int width, int height, int gravity);
        LayoutParams(int gravity);
        LayoutParams(const LayoutParams& source);
        LayoutParams(const ActionBar::LayoutParams& source);
        LayoutParams(const MarginLayoutParams& source);
        LayoutParams(const ViewGroup::LayoutParams& source);
    };
private:
    class ExpandedActionViewMenuPresenter;
    ActionMenuView* mMenuView;
    TextView* mTitleTextView;
    TextView* mSubtitleTextView;
    ImageButton* mNavButtonView;
    ImageView* mLogoView;

    Context* mPopupContext;
    Drawable* mCollapseIcon;
    std::string mCollapseDescription;
    ImageButton* mCollapseButtonView;
    View*mExpandedActionView;

    int mPopupTheme;

    int mTitleTextAppearance = 0;
    int mSubtitleTextAppearance = 0;
    int mNavButtonStyle = 0;

    int mButtonGravity;

    int mMaxButtonHeight;

    int mTitleMarginStart;
    int mTitleMarginEnd;
    int mTitleMarginTop;
    int mTitleMarginBottom;

    RtlSpacingHelper* mContentInsets;
    int mContentInsetStartWithNavigation;
    int mContentInsetEndWithActions;

    int mGravity = Gravity::START | Gravity::CENTER_VERTICAL;

    std::u16string mTitleText;   // u16: pool-native, title TextView binds exact
    std::u16string mSubtitleText;

    int mTitleTextColor;
    int mSubtitleTextColor;

    bool mCollapsible;
    bool mEatingTouch;
    std::vector<View*> mHiddenViews; 
    Runnable mShowOverflowMenuRunnable;
    MenuItem::OnMenuItemClickListener mOnMenuItemClickListener;
    //ToolbarWidgetWrapper mWrapper;
    ActionMenuPresenter* mOuterActionMenuPresenter;
    ExpandedActionViewMenuPresenter* mExpandedMenuPresenter;
    MenuPresenter::Callback mActionMenuPresenterCallback;
    MenuBuilder::Callback mMenuBuilderCallback;
private:
    void initToolbar();
    void ensureLogoView();
    void ensureNavButtonView();
    void ensureCollapseButtonView();
    void addSystemView(View* v, bool allowHide);
    void postShowOverflowMenu();
    void ensureMenu();
    void ensureMenuView();
    MenuInflater*getMenuInflater();
    void measureChildConstrained(View* child, int parentWidthSpec, int widthUsed,
         int parentHeightSpec, int heightUsed, int heightConstraint)const;
    int measureChildCollapseMargins(View* child,int parentWidthMeasureSpec, int widthUsed,
         int parentHeightMeasureSpec, int heightUsed, int*collapsingMargins)const;
    int getViewListMeasuredWidth(const std::vector<View*>& views, int*collapsingMargins)const;
    int layoutChildLeft(View* child, int left, int*collapsingMargins,int alignmentHeight);
    int layoutChildRight(View* child, int right, int*collapsingMargins,int alignmentHeight);
    int getChildTop(View* child, int alignmentHeight);
    int getChildVerticalGravity(int gravity)const;
    void addCustomViewsWithGravity(std::vector<View*>& views, int gravity);
    int getChildHorizontalGravity(int gravity)const;
    bool shouldCollapse()const;
    bool shouldLayout(View* view)const;
    int getHorizontalMargins(View* v)const;
    int getVerticalMargins(View* v)const;
    static bool isCustomView(View*);
    void ensureContentInsets();
protected:
    void onAttachedToWindow()override;
    void onDetachedFromWindow()override;
    void onSetLayoutParams(View* child, ViewGroup::LayoutParams* lp);
    void onMeasure(int widthMeasureSpec, int heightMeasureSpec)override;
    void onLayout(bool changed, int l, int t, int w, int h)override;
    LayoutParams* generateLayoutParams(const ViewGroup::LayoutParams* p)const override;
    LayoutParams* generateDefaultLayoutParams()const override;
    bool checkLayoutParams(const ViewGroup::LayoutParams* p)const override;
    void removeChildrenForExpandedActionView();
    void addChildrenForExpandedActionView();
    bool isChildOrHidden(View* child)const;
    ActionMenuPresenter* getOuterActionMenuPresenter()const;
    Context*getPopupContext();
public:
    Toolbar(Context*ctx);   // AOSP Toolbar(Context)
    Toolbar(Context*,const AttributeSet*);
    Toolbar(Context*,const AttributeSet* attrs,int defStyleAttr);
    Toolbar(Context*,const AttributeSet* attrs,int defStyleAttr,int defStyleRes);
    ~Toolbar()override;
    void setPopupTheme(int resId);
    int getPopupTheme()const;
    void setTitleMargin(int start, int top, int end, int bottom);
    int getTitleMarginStart()const;
    void setTitleMarginStart(int margin);
    int getTitleMarginTop()const;
    void setTitleMarginTop(int margin);
    int getTitleMarginEnd()const;
    void setTitleMarginEnd(int margin);
    int getTitleMarginBottom()const;
    void setTitleMarginBottom(int margin);
    void onRtlPropertiesChanged(int layoutDirection)override;
    bool canShowOverflowMenu()const;
    bool isOverflowMenuShowing()const;
    class SavedState;   // defined after the class (AOSP's static inner class)
    // AOSP protected pair made public with the View base (Toolbar.java:1542/
    // :1555); CTS drives them directly.
    Parcelable* onSaveInstanceState()override;
    void onRestoreInstanceState(Parcelable& state)override;
    bool isOverflowMenuShowPending()const;
    bool showOverflowMenu();
    bool hideOverflowMenu();
    void setMenu(MenuBuilder* menu, ActionMenuPresenter& outerPresenter);
    void dismisssPopupMenus();
    bool isTitleTruncated()const;
    void setLogo(int resId);
    void setLogo(Drawable* drawable);
    Drawable* getLogo()const;
    void setLogoDescription(const std::string& description);
    std::string getLogoDescription()const;
    bool hasExpandedActionView()const;
    void collapseActionView();
    std::string getTitle()const;
    void setTitle(int resId);
    void setTitle(const std::string&);
    void setTitle(const std::u16string&);   // u16 door: member + TextView bind exact
    std::string getSubtitle()const;
    void setSubtitle(int resId);
    void setSubtitle(const std::string&);
    void setSubtitle(const std::u16string&);
    void setTitleTextAppearance(Context* context,int resId);
    void setTitleTextAppearance(int resId);
    void setSubtitleTextAppearance(Context* context,int resId);
    void setSubtitleTextAppearance(int resId);
    void setTitleTextColor(int);
    void setSubtitleTextColor(int);
    View*getNavigationView()const;
    std::string getNavigationContentDescription()const;
    std::string getCollapseContentDescription()const;
    void setCollapseContentDescription(const std::string&);
    Drawable* getCollapseIcon() const;
    void setCollapseIcon(int resId);
    void setCollapseIcon(Drawable* icon);
    Drawable* getOverflowIcon();
    void setOverflowIcon(Drawable* icon);
    void setNavigationContentDescription(const std::string&);
    void setNavigationIcon(int resId);
    void setNavigationIcon(Drawable*);
    Drawable*getNavigationIcon()const;
    void setNavigationOnClickListener(const View::OnClickListener&);
    Menu*getMenu();
    void inflateMenu(int resId);
    void inflateMenu(const std::string&);
    void setOnMenuItemClickListener(const MenuItem::OnMenuItemClickListener& listener);
    void setContentInsetsRelative(int contentInsetStart, int contentInsetEnd);
    int getContentInsetStart()const;
    int getContentInsetEnd()const;
    void setContentInsetsAbsolute(int contentInsetLeft, int contentInsetRight);
    int getContentInsetLeft()const;
    int getContentInsetRight()const;
    int getContentInsetStartWithNavigation()const;
    void setContentInsetStartWithNavigation(int insetStartWithNavigation);
    int getContentInsetEndWithActions()const;
    void setContentInsetEndWithActions(int insetEndWithActions);
    int getCurrentContentInsetStart()const;
    int getCurrentContentInsetEnd()const;
    int getCurrentContentInsetLeft()const;
    int getCurrentContentInsetRight()const;
    bool onTouchEvent(MotionEvent&)override;
    LayoutParams* generateLayoutParams(const AttributeSet& attrs)const override;
    void setCollapsible(bool);
    void setMenuCallbacks(const MenuPresenter::Callback& pcb,const MenuBuilder::Callback& mcb);
};

class CDROID_PUBLIC_API Toolbar::ExpandedActionViewMenuPresenter:public MenuPresenter {
private:
    friend Toolbar;
    MenuBuilder* mMenu;
    Toolbar*mToolbar;
    MenuItemImpl* mCurrentExpandedItem;
public:
    ExpandedActionViewMenuPresenter(Toolbar*tb);
    ~ExpandedActionViewMenuPresenter()override;
    void initForMenu(Context* context,MenuBuilder* menu)override;
    ViewGroup* getMenuView(ViewGroup* root)override;
    void updateMenuView(bool cleared)override;

    void setCallback(const Callback& cb)override;
    bool onSubMenuSelected(SubMenuBuilder* subMenu)override;
    void onCloseMenu(MenuBuilder* menu, bool allMenusAreClosing)override;

    bool flagActionItems()override;

    bool expandItemActionView(MenuBuilder& menu, MenuItemImpl& item)override;
    bool collapseItemActionView(MenuBuilder& menu, MenuItemImpl& item)override;

    int getId()const override;

    Parcelable* onSaveInstanceState()override;
    void onRestoreInstanceState(Parcelable& state)override;
};

class CDROID_PUBLIC_API ToolbarUtils{
private:
    ToolbarUtils()=default;
public:
    static View*getSecondaryActionMenuItemView(Toolbar* toolbar);
    static ActionMenuView*getActionMenuView(Toolbar* toolbar);
    static ImageButton*getNavigationIconButton(Toolbar* toolbar);
    static ActionMenuItemView*getActionMenuItemView(Toolbar* toolbar, int menuItemId);
};

/* AOSP Toolbar.SavedState (Toolbar.java:2366): the expanded action-view item
 * id and the overflow-open flag that survive save/restore. */
class CDROID_PUBLIC_API Toolbar::SavedState:public View::BaseSavedState {
public:
    int expandedMenuItemId = 0;
    bool isOverflowOpen = false;
    explicit SavedState(Parcelable* superState) : View::BaseSavedState(superState) {}
    explicit SavedState(Parcel& source) : View::BaseSavedState(source),
            expandedMenuItemId(source.readInt()), isOverflowOpen(source.readInt() != 0) {}
    void writeToParcel(Parcel& out, int flags)override{
        View::BaseSavedState::writeToParcel(out, flags);
        out.writeInt(expandedMenuItemId);
        out.writeInt(isOverflowOpen ? 1 : 0);
    }
};

}/*endof namespace*/
#endif
