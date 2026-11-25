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
#ifndef __LIST_MENU_PRESENTER_H__
#define __LIST_MENU_PRESENTER_H__
#include <core/cdroidefs.h>
#include <menu/menupresenter.h>
#include <widget/adapter.h>
#include <widget/adapterview.h>
namespace cdroid{
class MenuBuilder;
class ExpandedMenuView;
class CDROID_PUBLIC_API ListMenuPresenter:public MenuPresenter{//, AdapterView.OnItemClickListener {
protected:
    class MenuAdapter;
    friend MenuAdapter;
    friend class MenuPopupWindow;
    Context* mContext = nullptr;
    LayoutInflater* mInflater = nullptr;
    MenuBuilder* mMenu = nullptr;
    ExpandedMenuView* mMenuView = nullptr;
    int mThemeRes = 0;
    int mItemLayoutRes = 0;
    MenuAdapter* mAdapter = nullptr;
private:
    int mItemIndexOffset = 0;
    Callback mCallback;
    int mId = 0;
public:
    static constexpr const char* VIEWS_TAG = "android:menu:list";

    ListMenuPresenter(Context* context,int itemLayoutRes);
    ListMenuPresenter(int itemLayoutRes, int themeRes);

    void initForMenu(Context* context,MenuBuilder* menu)override;

    ViewGroup* getMenuView(ViewGroup* root)override;

    ListAdapter* getAdapter();
    void updateMenuView(bool cleared)override;

    void setCallback(const Callback& cb)override;

    bool onSubMenuSelected(SubMenuBuilder* subMenu)override;
    void onCloseMenu(MenuBuilder* menu, bool allMenusAreClosing)override;

    int getItemIndexOffset();
    void setItemIndexOffset(int offset);

    void onItemClick(AdapterView& parent, View& view, int position, long id);

    bool flagActionItems() override;

    bool expandItemActionView(MenuBuilder& menu, MenuItemImpl& item)override;
    bool collapseItemActionView(MenuBuilder& menu, MenuItemImpl& item)override;

    void saveHierarchyState(Bundle& outState);
    void restoreHierarchyState(Bundle& inState);

    void setId(int id);
    int getId()const override;

    Parcelable* onSaveInstanceState() override;
    void onRestoreInstanceState(Parcelable& state)override;
};
class CDROID_PUBLIC_API ListMenuPresenter::MenuAdapter:public BaseAdapter {
private:
    ListMenuPresenter*mPresenter;
    int mExpandedIndex = -1;
public:
    MenuAdapter(ListMenuPresenter*presenter);
    int getCount()const override;
    MenuBuilder*getAdapterMenu();
    void* getItem(int position)const override;
    long getItemId(int position)const override;
    View* getView(int position, View* convertView, ViewGroup* parent)override;
    void findExpandedIndex();
    void notifyDataSetChanged() override;
};
}/*endof namespace*/
#endif/*__LIST_MENU_PRESENTER_H__*/
