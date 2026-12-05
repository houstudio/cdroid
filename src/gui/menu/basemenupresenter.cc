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
#include <menu/menubuilder.h>
#include <menu/basemenupresenter.h>
#include <menu/submenubuilder.h> // complete type for SubMenuBuilder* -> MenuBuilder& upcast
namespace cdroid{ 
BaseMenuPresenter::BaseMenuPresenter(Context* context,int menuLayoutRes,int itemLayoutRes){
    mSystemContext = context;
    mMenu = nullptr;
    mMenuView = nullptr;
    mContainer= nullptr;
    mInflater = nullptr;
    mSystemInflater = nullptr;
    mSystemInflater = LayoutInflater::from(context);
    mMenuLayoutRes = menuLayoutRes;
    mItemLayoutRes = itemLayoutRes;
}

void BaseMenuPresenter::initForMenu(Context* context,MenuBuilder* menu) {
    mContext = context;
    mInflater = LayoutInflater::from(mContext);
    mMenu = menu;
}

ViewGroup* BaseMenuPresenter::getMenuView(ViewGroup* root) {
    if (mMenuView == nullptr) {
        mContainer = (ViewGroup*)mSystemInflater->inflate(mMenuLayoutRes, root, false);
        mMenuView = (MenuView*)mContainer;
        mMenuView->initialize(mMenu);
        updateMenuView(true);
    }

    return mContainer;//MenuView;
}

void BaseMenuPresenter::updateMenuView(bool cleared) {
    ViewGroup* parent = mContainer;//dynamic_cast<ViewGroup*>(mMenuView);
    if (parent == nullptr) return;

    int childIndex = 0;
    if (mMenu != nullptr) {
        mMenu->flagActionItems();
        std::vector<MenuItemImpl*> visibleItems = mMenu->getVisibleItems();
        const int itemCount = visibleItems.size();
        for (int i = 0; i < itemCount; i++) {
            MenuItemImpl* item = visibleItems.at(i);
            if (shouldIncludeItem(childIndex, item)) {
                View* convertView = parent->getChildAt(childIndex);
                MenuView::ItemView*menuItemView = dynamic_cast<MenuView::ItemView*>(convertView);
                MenuItemImpl* oldItem = menuItemView ? menuItemView->getItemData() : nullptr;
                View* itemView = getItemView(item, convertView, parent);
                if (item != oldItem) {
                    // Don't let old states linger with new data.
                    itemView->setPressed(false);
                    itemView->jumpDrawablesToCurrentState();
                }
                if (itemView != convertView) {
                    addItemView(itemView, childIndex);
                }
                childIndex++;
            }
        }
    }
    // Remove leftover views.
    while (childIndex < parent->getChildCount()) {
        if (!filterLeftoverView(parent, childIndex)) {
            childIndex++;
        }
    }
}

void BaseMenuPresenter::addItemView(View* itemView, int childIndex) {
    ViewGroup* currentParent = (ViewGroup*) itemView->getParent();
    if (currentParent != nullptr) {
        currentParent->removeView(itemView);
    }
    mContainer->addView(itemView, childIndex);//((ViewGroup*) mMenuView)->
}

bool BaseMenuPresenter::filterLeftoverView(ViewGroup* parent, int childIndex) {
    // AOSP drops the leftover view here and GC reclaims it. CDROID has no GC,
    // and a swept leftover has no other owner: subclasses that recycle or
    // protect their special button (ActionMenuPresenter/IconMenuPresenter)
    // early-return false BEFORE delegating here, so the sweep's removal is
    // the ownership point — free it.
    View* leftover = parent->getChildAt(childIndex);
    parent->removeViewAt(childIndex);
    delete leftover;
    return true;
}

void BaseMenuPresenter::setCallback(const Callback& cb) {
    mCallback = cb;
}

MenuPresenter::Callback BaseMenuPresenter::getCallback() {
    return mCallback;
}

View* BaseMenuPresenter::createItemView(ViewGroup* parent) {
    return mSystemInflater->inflate(mItemLayoutRes, parent, false);
}

View* BaseMenuPresenter::getItemView(MenuItemImpl* item, View* convertView, ViewGroup* parent) {
    View* itemView;
    if (dynamic_cast<MenuView::ItemView*>(convertView)) {
        itemView = convertView;
    } else {
        itemView = createItemView(parent);
    }
    bindItemView(item, itemView);
    return (View*)itemView;
}

bool BaseMenuPresenter::shouldIncludeItem(int childIndex, MenuItemImpl* item) {
    return true;
}

void BaseMenuPresenter::onCloseMenu(MenuBuilder* menu, bool allMenusAreClosing) {
    if (mCallback.onCloseMenu != nullptr) {
        mCallback.onCloseMenu(*menu, allMenusAreClosing);
    }
}

bool BaseMenuPresenter::onSubMenuSelected(SubMenuBuilder* menu) {
    if (mCallback.onOpenSubMenu != nullptr) {
        // menu may be null: showOverflowMenu passes null to advertise that the overflow
        // menu is opening (upstream onOpenSubMenu(null) contract) — pass the pointer
        // through; SubMenuBuilder* upcasts to MenuBuilder* implicitly (direct base).
        return mCallback.onOpenSubMenu(menu);
    }
    return false;
}

bool BaseMenuPresenter::flagActionItems() {
    return false;
}

bool BaseMenuPresenter::expandItemActionView(MenuBuilder& menu, MenuItemImpl& item) {
    return false;
}

bool BaseMenuPresenter::collapseItemActionView(MenuBuilder& menu, MenuItemImpl& item) {
    return false;
}

int BaseMenuPresenter::getId() const{
    return mId;
}

void BaseMenuPresenter::setId(int id) {
    mId = id;
}
}/*endof namespace*/
