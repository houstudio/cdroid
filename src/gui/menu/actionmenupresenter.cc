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
#include <view/actionprovider.h>
#include <menu/menuview.h>
#include <menu/menupopup.h>
#include <menu/menubuilder.h>
#include <menu/submenubuilder.h>
#include <menu/actionmenuview.h>
#include <menu/actionmenuitemview.h>
#include <menu/actionmenupresenter.h>
#include <core/cdroidefs.h>   // CDROID_PUBLIC_API (internal_R.h is this TU's first cdroid header)
#include <widget/internal_R.h>
#include <core/handler.h>
#include <core/looper.h>
namespace cdroid{
using namespace cdroid::internal;

ActionMenuPresenter::~ActionMenuPresenter() {
    // No GC. Popups first: a showing overflow/submenu popup self-deletes only
    // through its dismiss listener, so dismiss it here while the container
    // and menu are still alive (both outlive this delete in ~ActionMenuView).
    // A still-queued open-runnable means its popup was never shown — pull the
    // post and free the popup the closure captured raw.
    if (mPostedOpenRunnable != nullptr && mContainer != nullptr) {
        mContainer->removeCallbacks(mPostedOpenRunnable);
    }
    // The last setMenuView registration: setMenuView only removes when a NEW
    // view replaces the old one, so the presenter dying with a live menu view
    // stranded one copy on it (+68 attach13 ledger, 11-05).
    if (mContainer != nullptr) {
        mContainer->removeOnAttachStateChangeListener(mAttachStateChangeListener);
    }
    mPostedOpenRunnable = nullptr;
    delete mPendingPopup;
    mPendingPopup = nullptr;
    if (mOverflowPopup != nullptr) mOverflowPopup->dismiss();
    if (mActionButtonPopup != nullptr) mActionButtonPopup->dismiss();

    // The overflow button: if it never got attached (updateMenuView), the
    // ActionMenuView's child sweep never sees it — free it here. While
    // attached the container owns it (the sweep in ~ViewGroup runs after
    // ~ActionMenuView's delete of this presenter, so deleting an attached
    // button here would double-free in that sweep).
    if (mOverflowButton != nullptr && mOverflowButton->getParent() == nullptr) {
        delete mOverflowButton;
    }

    // In-flight item animations: AOSP lets GC reclaim the infos (and their
    // animators). The vector is emptied BEFORE the cancels — each cancel
    // fires its end listener, which would otherwise erase from the vector
    // this loop walks. The info's sp frees its animator.
    std::vector<ItemAnimationInfo*> running = mRunningItemAnimations;
    mRunningItemAnimations.clear();
    for (ItemAnimationInfo* info : running) {
        info->animator->cancel();
        delete info;
    }
}

ActionMenuPresenter::ActionMenuPresenter(Context* context)
    :BaseMenuPresenter(context, R::layout::action_menu_layout, R::layout::action_menu_item_layout){
    mMaxItemsSet = 0;
    mMinCellSize = 0;
    mOpenSubMenuId = 0;
    mWidthLimitSet = false;
    mStrictWidthLimit= false;
    // AOSP field default (ActionMenuPresenter.java:79): Java false. Missed by
    // this ctor's manual defaults; flagActionItems() reads it before any
    // setExpandedActionViewsExclusive() call on the never-configured path.
    mExpandedActionViewsExclusive = false;
    mReserveOverflow = false;
    mPendingOverflowIconSet = false;
    mOverflowButton= nullptr;
    mOverflowPopup = nullptr;
    mActionButtonPopup = nullptr;
    mPendingOverflowIcon = nullptr;

    mItemAnimationPreDrawListener=[this]()->bool{
        computeMenuItemAnimationInfo(false);
         ((ActionMenuView*)mMenuView)->getViewTreeObserver()->removeOnPreDrawListener(mItemAnimationPreDrawListener);
         runItemAnimations();
         return true;
    };
    mAttachStateChangeListener.onViewAttachedToWindow=[](View&){};
    mAttachStateChangeListener.onViewDetachedFromWindow=[this](View&){
        ((ActionMenuView*)mMenuView)->getViewTreeObserver()->removeOnPreDrawListener( mItemAnimationPreDrawListener);
        mPreLayoutItems.clear();
        mPostLayoutItems.clear();
    };
}

void ActionMenuPresenter::initForMenu(Context* context, MenuBuilder* menu) {
    BaseMenuPresenter::initForMenu(context, menu);

    //Resources res = context.getResources();
    //ActionBarPolicy abp = ActionBarPolicy.get(context);
    if (!mReserveOverflowSet) {
        mReserveOverflow = true;//abp.showsOverflowMenuButton();
    }

    if (!mWidthLimitSet) {
        mWidthLimit = context->getDisplayMetrics().widthPixels/2 ;//abp.getEmbeddedMenuWidthLimit();
    }

    // Measure for initial configuration
    if (!mMaxItemsSet) {
        mMaxItems = context->getDisplayMetrics().widthPixels/120;//abp.getMaxActionButtons();
    }

    int width = mWidthLimit;
    if (mReserveOverflow) {
        if (mOverflowButton == nullptr) {
            mOverflowButton = new OverflowMenuButton(this,mSystemContext);
            if (mPendingOverflowIconSet) {
                mOverflowButton->setImageDrawable(mPendingOverflowIcon);
                mPendingOverflowIcon = nullptr;
                mPendingOverflowIconSet = false;
            }
            const int spec = MeasureSpec::makeMeasureSpec(0, MeasureSpec::UNSPECIFIED);
            mOverflowButton->measure(spec, spec);
        }
        width -= mOverflowButton->getMeasuredWidth();
    } else {
        // AOSP nulls the reference; without GC this presenter keeps owning
        // the button it created — detach (the container's sweep stops
        // covering it) and free it here.
        if (mOverflowButton != nullptr) {
            ViewGroup* parent = (ViewGroup*) mOverflowButton->getParent();
            if (parent != nullptr) parent->removeView(mOverflowButton);
            delete mOverflowButton;
            mOverflowButton = nullptr;
        }
    }

    mActionItemWidthLimit = width;

    mMinCellSize = (int) (ActionMenuView::MIN_CELL_SIZE * context->getDisplayMetrics().density);
}

void ActionMenuPresenter::setWidthLimit(int width, bool strict) {
    mWidthLimit = width;
    mStrictWidthLimit = strict;
    mWidthLimitSet = true;
}

void ActionMenuPresenter::setReserveOverflow(bool reserveOverflow) {
    mReserveOverflow = reserveOverflow;
    mReserveOverflowSet = true;
}

void ActionMenuPresenter::setItemLimit(int itemCount) {
    mMaxItems = itemCount;
    mMaxItemsSet = true;
}

void ActionMenuPresenter::setExpandedActionViewsExclusive(bool isExclusive) {
    mExpandedActionViewsExclusive = isExclusive;
}

void ActionMenuPresenter::setOverflowIcon(Drawable* icon) {
    if (mOverflowButton != nullptr) {
        mOverflowButton->setImageDrawable(icon);
    } else {
        mPendingOverflowIconSet = true;
        mPendingOverflowIcon = icon;
    }
}

Drawable* ActionMenuPresenter::getOverflowIcon() {
    if (mOverflowButton != nullptr) {
        return mOverflowButton->getDrawable();
    } else if (mPendingOverflowIconSet) {
        return mPendingOverflowIcon;
    }
    return nullptr;
}

ViewGroup* ActionMenuPresenter::getMenuView(ViewGroup* root) {
    ViewGroup* oldMenuView = mContainer;//mMenuView;
    ViewGroup* result = BaseMenuPresenter::getMenuView(root);
    if (oldMenuView != result) {
        ((ActionMenuView*) result)->setPresenter(this);
        if (oldMenuView != nullptr) {
            oldMenuView->removeOnAttachStateChangeListener(mAttachStateChangeListener);
        }
        result->addOnAttachStateChangeListener(mAttachStateChangeListener);
    }
    return result;
}

View* ActionMenuPresenter::getItemView(MenuItemImpl* item, View* convertView, ViewGroup* parent) {
    View* actionView = item->getActionView();
    if ((actionView == nullptr) || item->hasCollapsibleActionView()) {
        actionView = BaseMenuPresenter::getItemView(item, convertView, parent);
    }
    actionView->setVisibility(item->isActionViewExpanded() ? View::GONE : View::VISIBLE);

    ActionMenuView* menuParent = (ActionMenuView*) parent;
    ViewGroup::LayoutParams* lp = actionView->getLayoutParams();
    if (!menuParent->checkLayoutParams(lp)) {
        actionView->setLayoutParams(menuParent->generateLayoutParams(lp));
    }
    return actionView;
}

void ActionMenuPresenter::bindItemView(MenuItemImpl* item, View* itemView) {
    ((ActionMenuItemView*)itemView)->initialize(item, 0);

    ActionMenuView* menuView = (ActionMenuView*) mMenuView;
    ActionMenuItemView* actionItemView = (ActionMenuItemView*) itemView;
    auto invoker=[this](MenuItemImpl&item)->bool{return ((ActionMenuView*)mMenuView)->invokeItem(item);};
    actionItemView->setItemInvoker(invoker);//menuView);
    //mPopupCallback=[this](){ return mActionButtonPopup != nullptr ? mActionButtonPopup->getPopup() : nullptr; }
    if (mPopupCallback == nullptr) mPopupCallback = [this]()->ShowableListMenu{
        ShowableListMenu lm={};
        if(mActionButtonPopup != nullptr){
            auto p=mActionButtonPopup->getPopup();
            lm.show=[p](){p->show();};
            lm.dismiss=[p](){p->dismiss();};
            lm.isShowing=[p](){return p->isShowing();};
            lm.getListView=[p](){return p->getListView();};
        }
        return lm;
    };
    actionItemView->setPopupCallback(mPopupCallback);
}

bool ActionMenuPresenter::shouldIncludeItem(int childIndex, MenuItemImpl* item) {
    return item->isActionButton();
}

void ActionMenuPresenter::computeMenuItemAnimationInfo(bool preLayout) {
    ViewGroup* menuView = mContainer;//(ViewGroup*) mMenuView;
    const int count = menuView->getChildCount();
    auto& items = preLayout ? mPreLayoutItems : mPostLayoutItems;
    for (int i = 0; i < count; ++i) {
        View* child = menuView->getChildAt(i);
        const int id = child->getId();
        if ((id > 0) && (child->getWidth() != 0) && (child->getHeight() != 0)) {
            MenuItemLayoutInfo* info = new MenuItemLayoutInfo(child, preLayout);
            items.put(id, info);
        }
    }
}

void ActionMenuPresenter::runItemAnimations() {
    for (int i = 0; i < mPreLayoutItems.size(); ++i) {
        int id = mPreLayoutItems.keyAt(i);
        MenuItemLayoutInfo* menuItemLayoutInfoPre = mPreLayoutItems.get(id);
        const int postLayoutIndex = mPostLayoutItems.indexOfKey(id);
        if (postLayoutIndex >= 0) {
            // item exists pre and post: see if it's changed
            MenuItemLayoutInfo* menuItemLayoutInfoPost = mPostLayoutItems.valueAt(postLayoutIndex);
            PropertyValuesHolder* pvhX = nullptr;
            PropertyValuesHolder* pvhY = nullptr;
            if (menuItemLayoutInfoPre->left != menuItemLayoutInfoPost->left) {
                pvhX = PropertyValuesHolder::ofFloat(View::TRANSLATION_X,
                        {float(menuItemLayoutInfoPre->left - menuItemLayoutInfoPost->left), 0.f});
            }
            if (menuItemLayoutInfoPre->top != menuItemLayoutInfoPost->top) {
                pvhY = PropertyValuesHolder::ofFloat(View::TRANSLATION_Y,
                        {float(menuItemLayoutInfoPre->top - menuItemLayoutInfoPost->top), 0.f});
            }
            if (pvhX != nullptr || pvhY != nullptr) {
                for (int j = 0; j < mRunningItemAnimations.size(); ++j) {
                    ItemAnimationInfo* oldInfo = mRunningItemAnimations.at(j);
                    if (oldInfo->id == id && oldInfo->animType == ItemAnimationInfo::MOVE) {
                        oldInfo->animator->cancel();
                    }
                }
                ObjectAnimator* anim;
                if (pvhX != nullptr) {
                    if (pvhY != nullptr) {
                        anim = ObjectAnimator::ofPropertyValuesHolder(menuItemLayoutInfoPost->view,{pvhX, pvhY});
                    } else {
                        anim = ObjectAnimator::ofPropertyValuesHolder(menuItemLayoutInfoPost->view,{pvhX});
                    }
                } else {
                    anim = ObjectAnimator::ofPropertyValuesHolder(menuItemLayoutInfoPost->view,{pvhY});
                }
                anim->setDuration(ITEM_ANIMATION_DURATION);
                anim->start();
                ItemAnimationInfo* info = new ItemAnimationInfo(id, menuItemLayoutInfoPost, anim,ItemAnimationInfo::MOVE);
                mRunningItemAnimations.push_back(info);
                Animator::AnimatorListener als;
                als.onAnimationEnd =[this](Animator&animation,bool isReverse){
                    for (auto it= mRunningItemAnimations.begin();it!=mRunningItemAnimations.end(); it++) {
                        if ((*it)->animator == &animation) {
                            ItemAnimationInfo* done = *it;
                            mRunningItemAnimations.erase(it);
                            delete done;   // frees the animator too (info dtor)
                            break;
                        }
                    }
                };
                anim->addListener(als);
            }
            mPostLayoutItems.remove(id);
        } else {
            // item used to be there, is now gone
            float oldAlpha = 1;
            for (int j = 0; j < mRunningItemAnimations.size(); ++j) {
                ItemAnimationInfo* oldInfo = mRunningItemAnimations.at(j);
                if (oldInfo->id == id && oldInfo->animType == ItemAnimationInfo::FADE_IN) {
                    oldAlpha = oldInfo->menuItemLayoutInfo->view->getAlpha();
                    oldInfo->animator->cancel();
                }
            }
            ObjectAnimator* anim = ObjectAnimator::ofFloat((void*)menuItemLayoutInfoPre->view,View::ALPHA, {oldAlpha, 0.f});
            // Re-using the view from pre-layout assumes no view recycling
            /*(mMenuView)*/mContainer->getOverlay()->add(menuItemLayoutInfoPre->view);
            anim->setDuration(ITEM_ANIMATION_DURATION);
            anim->start();
            ItemAnimationInfo* info = new ItemAnimationInfo(id, menuItemLayoutInfoPre, anim, ItemAnimationInfo::FADE_OUT);
            mRunningItemAnimations.push_back(info);
            Animator::AnimatorListener als;
            als.onAnimationEnd=[this,menuItemLayoutInfoPre](Animator&animation,bool isReverse){
                for (auto it=mRunningItemAnimations.begin();it!=mRunningItemAnimations.end(); it++) {
                    if ((*it)->animator == &animation) {
                        ItemAnimationInfo* done = *it;
                        mRunningItemAnimations.erase(it);
                        delete done;   // frees the animator too (info dtor)
                        break;
                    }
                }
                /*(MenuView*)*/mContainer->getOverlay()->remove(menuItemLayoutInfoPre->view);
            };
            anim->addListener(als);
        }
    }
    for (int i = 0; i < mPostLayoutItems.size(); ++i) {
        int id = mPostLayoutItems.keyAt(i);
        const int postLayoutIndex = mPostLayoutItems.indexOfKey(id);
        if (postLayoutIndex >= 0) {
            // item is new
            MenuItemLayoutInfo* menuItemLayoutInfo = mPostLayoutItems.valueAt(postLayoutIndex);
            float oldAlpha = 0;
            for (int j = 0; j < mRunningItemAnimations.size(); ++j) {
                ItemAnimationInfo* oldInfo = mRunningItemAnimations.at(j);
                if (oldInfo->id == id && oldInfo->animType == ItemAnimationInfo::FADE_OUT) {
                    oldAlpha = oldInfo->menuItemLayoutInfo->view->getAlpha();
                    oldInfo->animator->cancel();
                }
            }
            ObjectAnimator* anim = ObjectAnimator::ofFloat(menuItemLayoutInfo->view,View::ALPHA,{oldAlpha, 1.f});
            anim->start();
            anim->setDuration(ITEM_ANIMATION_DURATION);
            ItemAnimationInfo* info = new ItemAnimationInfo(id, menuItemLayoutInfo, anim, ItemAnimationInfo::FADE_IN);
            mRunningItemAnimations.push_back(info);
            Animator::AnimatorListener als;
            als.onAnimationEnd=[this](Animator&animation,bool isReverse){
                for (auto it=mRunningItemAnimations.begin(); it != mRunningItemAnimations.end(); it++) {
                    if ((*it)->animator == &animation) {
                        ItemAnimationInfo* done = *it;
                        mRunningItemAnimations.erase(it);
                        delete done;   // frees the animator too (info dtor)
                        break;
                    }
                }
            };
            anim->addListener(als);
        }
    }
    mPreLayoutItems.clear();
    mPostLayoutItems.clear();
}

void ActionMenuPresenter::setupItemAnimations() {
    computeMenuItemAnimationInfo(true);
    /*((View*) mMenuView)*/mContainer->getViewTreeObserver()->addOnPreDrawListener(mItemAnimationPreDrawListener);
}

// AOSP ActionMenuPresenter.onConfigurationChanged: re-read the max action
// button count (width-configuration dependent — CDROID derives it from the
// display width like initForMenu does) and rebuild the items.
void ActionMenuPresenter::onConfigurationChanged(Configuration& newConfig){
    if (!mMaxItemsSet) {
        mMaxItems = mContext->getDisplayMetrics().widthPixels / 120;   // abp.getMaxActionButtons()
    }
    if (mMenu != nullptr) {
        mMenu->onItemsChanged(true);
    }
}

void ActionMenuPresenter::updateMenuView(bool cleared) {
    ViewGroup* menuViewParent = mContainer->getParent();
    if ((menuViewParent != nullptr) && ACTIONBAR_ANIMATIONS_ENABLED) {
        setupItemAnimations();
    }
    BaseMenuPresenter::updateMenuView(cleared);

    mContainer->requestLayout();

    if (mMenu != nullptr) {
        std::vector<MenuItemImpl*> actionItems = mMenu->getActionItems();
        const int count = actionItems.size();
        for (int i = 0; i < count; i++) {
            ActionProvider* provider = actionItems.at(i)->getActionProvider();
            if (provider != nullptr) {
                provider->setSubUiVisibilityListener([this](bool isVisible){
                    onSubUiVisibilityChanged(isVisible);
                });//this);*/
            }
        }
    }

    std::vector<MenuItemImpl*> nonActionItems;// = mMenu != nullptr ? mMenu->getNonActionItems() : nullptr;
    if(mMenu)nonActionItems=mMenu->getNonActionItems();
    bool hasOverflow = false;
    if (mReserveOverflow && nonActionItems.size()){// != nullptr) {
        const int count = nonActionItems.size();
        if (count == 1) {
            hasOverflow = !nonActionItems.at(0)->isActionViewExpanded();
        } else {
            hasOverflow = count > 0;
        }
    }

    if (hasOverflow) {
        if (mOverflowButton == nullptr) {
            mOverflowButton = new OverflowMenuButton(this,mSystemContext);
        }
        ViewGroup* parent = (ViewGroup*) mOverflowButton->getParent();
        if (parent != mContainer) {
            if (parent != nullptr) {
                parent->removeView(mOverflowButton);
            }
            ActionMenuView* menuView = (ActionMenuView*) mContainer;
            menuView->addView(mOverflowButton, menuView->generateOverflowButtonLayoutParams());
        }
    } else if ((mOverflowButton != nullptr) && (mOverflowButton->getParent() == mContainer)) {
        mContainer->removeView(mOverflowButton);
    }

    ((ActionMenuView*) mContainer)->setOverflowReserved(mReserveOverflow);
}

bool ActionMenuPresenter::filterLeftoverView(ViewGroup* parent, int childIndex) {
    if (parent->getChildAt(childIndex) == mOverflowButton) return false;
    return BaseMenuPresenter::filterLeftoverView(parent, childIndex);
}

bool ActionMenuPresenter::onSubMenuSelected(SubMenuBuilder* subMenu) {
    if (!subMenu->hasVisibleItems()) return false;

    SubMenuBuilder* topSubMenu = subMenu;
    while (topSubMenu->getParentMenu() != mMenu) {
        LOGD("TODO");
        //topSubMenu = (SubMenuBuilder*)topSubMenu->getParentMenu();
    }
    View* anchor = findViewForItem(topSubMenu->getInvokerItem());
    if (anchor == nullptr) {
        // This means the submenu was opened from an overflow menu item, indicating the
        // MenuPopupHelper will handle opening the submenu via its MenuPopup. Return false to
        // ensure that the MenuPopup acts as presenter for the submenu, and acts on its
        // responsibility to display the new submenu.
        return false;
    }

    mOpenSubMenuId = subMenu->getInvokerItem()->getItemId();

    bool preserveIconSpacing = false;
    const int count = subMenu->size();
    for (int i = 0; i < count; i++) {
        MenuItem* childItem = subMenu->getItem(i);
        if (childItem->isVisible() && childItem->getIcon() != nullptr) {
            preserveIconSpacing = true;
            break;
        }
    }

    mActionButtonPopup = new ActionButtonSubmenu(mContext, subMenu, anchor,this);
    mActionButtonPopup->setForceShowIcon(preserveIconSpacing);
    mActionButtonPopup->show();

    BaseMenuPresenter::onSubMenuSelected(subMenu);
    return true;
}

View* ActionMenuPresenter::findViewForItem(MenuItem* item) {
    ViewGroup* parent = mContainer;//(ViewGroup*) mMenuView;
    if (parent == nullptr) return nullptr;

    const int count = parent->getChildCount();
    for (int i = 0; i < count; i++) {
        View* child = parent->getChildAt(i);
        if (dynamic_cast<MenuView::ItemView*>(child) &&
                ((MenuView::ItemView*) child)->getItemData() == item) {
            return child;
        }
    }
    return nullptr;
}

/**
 * Display the overflow menu if one is present.
 * @return true if the overflow menu was shown, false otherwise.
 */
bool ActionMenuPresenter::showOverflowMenu() {
    if (mReserveOverflow && !isOverflowMenuShowing() && (mMenu != nullptr) && (mMenuView != nullptr) &&
            (mPostedOpenRunnable == nullptr) && !mMenu->getNonActionItems().empty()) {
        OverflowPopup* popup = new OverflowPopup(mContext, mMenu, mOverflowButton, this,true);
        mPendingPopup = popup;
        mPostedOpenRunnable = [this,popup](){//new OpenOverflowRunnable(popup);
            if (mMenu != nullptr) {
                mMenu->changeMenuMode();
            }
            View* menuView = (View*) mMenuView;
            if (menuView != nullptr && /*menuView->getWindowToken() != nullptr &&*/ popup->tryShow()) {
                mOverflowPopup = popup;
            } else {
                // Never shown: this closure was its only owner (AOSP leans
                // on GC) — free it instead of orphaning it.
                delete popup;
            }
            mPendingPopup = nullptr;
            mPostedOpenRunnable = nullptr;
        };
        // Post this for later; we might still need a layout for the anchor to be right.
        /*((View*) mMenuView)*/mContainer->post(mPostedOpenRunnable);

        // ActionMenuPresenter uses null as a callback argument here
        // to indicate overflow is opening.
        BaseMenuPresenter::onSubMenuSelected(nullptr);

        return true;
    }
    return false;
}

/**
 * Hide the overflow menu if it is currently showing.
 *
 * @return true if the overflow menu was hidden, false otherwise.
 */
bool ActionMenuPresenter::hideOverflowMenu() {
    if ((mPostedOpenRunnable != nullptr) && (mMenuView != nullptr)) {
        /*((View*) mMenuView)*/mContainer->removeCallbacks(mPostedOpenRunnable);
        mPostedOpenRunnable = nullptr;
        // The queued closure was the popup's only owner (AOSP drops the
        // runnable and lets GC take it).
        delete mPendingPopup;
        mPendingPopup = nullptr;
        return true;
    }

    MenuPopupHelper* popup = mOverflowPopup;
    if (popup != nullptr) {
        popup->dismiss();
        return true;
    }
    return false;
}

bool ActionMenuPresenter::dismissPopupMenus() {
    bool result = hideOverflowMenu();
    result |= hideSubMenus();
    return result;
}

bool ActionMenuPresenter::hideSubMenus() {
    if (mActionButtonPopup != nullptr) {
        mActionButtonPopup->dismiss();
        return true;
    }
    return false;
}

bool ActionMenuPresenter::isOverflowMenuShowing() const{
    return (mOverflowPopup != nullptr) && mOverflowPopup->isShowing();
}

bool ActionMenuPresenter::isOverflowMenuShowPending() const{
    return (mPostedOpenRunnable != nullptr) || isOverflowMenuShowing();
}

bool ActionMenuPresenter::isOverflowReserved() const{
    return mReserveOverflow;
}

bool ActionMenuPresenter::flagActionItems() {
    std::vector<MenuItemImpl*> visibleItems;
    int itemsSize;
    if (mMenu != nullptr) {
        visibleItems = mMenu->getVisibleItems();
        itemsSize = visibleItems.size();
    } else {
        visibleItems.clear();//=nullptr;
        itemsSize = 0;
    }

    int maxActions = mMaxItems;
    int widthLimit = mActionItemWidthLimit;
    const int querySpec = MeasureSpec::makeMeasureSpec(0, MeasureSpec::UNSPECIFIED);
    ViewGroup* parent = mContainer;//(ViewGroup*) mMenuView;

    int requiredItems = 0;
    int requestedItems = 0;
    int firstActionWidth = 0;
    bool hasOverflow = false;
    for (int i = 0; i < itemsSize; i++) {
        MenuItemImpl* item = visibleItems.at(i);
        if (item->requiresActionButton()) {
            requiredItems++;
        } else if (item->requestsActionButton()) {
            requestedItems++;
        } else {
            hasOverflow = true;
        }
        if (mExpandedActionViewsExclusive && item->isActionViewExpanded()) {
            // Overflow everything if we have an expanded action view and we're
            // space constrained.
            maxActions = 0;
        }
    }

    // Reserve a spot for the overflow item if needed.
    if (mReserveOverflow &&
            (hasOverflow || (requiredItems + requestedItems > maxActions))) {
        maxActions--;
    }
    maxActions -= requiredItems;

    SparseBooleanArray& seenGroups = mActionButtonGroups;
    seenGroups.clear();

    int cellSize = 0;
    int cellsRemaining = 0;
    if (mStrictWidthLimit) {
        cellsRemaining = widthLimit / mMinCellSize;
        const int cellSizeRemaining = widthLimit % mMinCellSize;
        cellSize = mMinCellSize + cellSizeRemaining / cellsRemaining;
    }

    // Flag as many more requested items as will fit.
    for (int i = 0; i < itemsSize; i++) {
        MenuItemImpl* item = visibleItems.at(i);

        if (item->requiresActionButton()) {
            View* v = getItemView(item, nullptr, parent);
            if (mStrictWidthLimit) {
                cellsRemaining -= ActionMenuView::measureChildForCells(v,
                        cellSize, cellsRemaining, querySpec, 0);
            } else {
                v->measure(querySpec, querySpec);
            }
            const int measuredWidth = v->getMeasuredWidth();
            widthLimit -= measuredWidth;
            if (firstActionWidth == 0) {
                firstActionWidth = measuredWidth;
            }
            const int groupId = item->getGroupId();
            if (groupId != 0) {
                seenGroups.put(groupId, true);
            }
            item->setIsActionButton(true);
            /* AOSP's GC discards this measure-only probe view once
             * flagActionItems returns; here the probe is freed on the spot -
             * unless getItemView handed back the item's OWN setActionView
             * instance (that one belongs to the item, not to us). */
            if (item->getActionView() == nullptr || item->hasCollapsibleActionView()) {
                delete v;
            }
        } else if (item->requestsActionButton()) {
            // Items in a group with other items that already have an action slot
            // can break the max actions rule, but not the width limit.
            const int groupId = item->getGroupId();
            const bool inGroup = seenGroups.get(groupId);
            bool isAction = (maxActions > 0 || inGroup) && widthLimit > 0 &&
                    (!mStrictWidthLimit || cellsRemaining > 0);

            if (isAction) {
                View* v = getItemView(item, nullptr, parent);
                if (mStrictWidthLimit) {
                    const int cells = ActionMenuView::measureChildForCells(v,
                            cellSize, cellsRemaining, querySpec, 0);
                    cellsRemaining -= cells;
                    if (cells == 0) {
                        isAction = false;
                    }
                } else {
                    v->measure(querySpec, querySpec);
                }
                const int measuredWidth = v->getMeasuredWidth();
                widthLimit -= measuredWidth;
                if (firstActionWidth == 0) {
                    firstActionWidth = measuredWidth;
                }
                /* Same measure-only probe ownership as the requires arm
                 * above: free the fresh view; the item's own actionView
                 * instance (when one is set) is the item's to keep. */
                if (item->getActionView() == nullptr || item->hasCollapsibleActionView()) {
                    delete v;
                }

                if (mStrictWidthLimit) {
                    isAction &= widthLimit >= 0;
                } else {
                    // Did this push the entire first item past the limit?
                    isAction &= widthLimit + firstActionWidth > 0;
                }
            }

            if (isAction && groupId != 0) {
                seenGroups.put(groupId, true);
            } else if (inGroup) {
                // We broke the width limit. Demote the whole group, they all overflow now.
                seenGroups.put(groupId, false);
                for (int j = 0; j < i; j++) {
                    MenuItemImpl* areYouMyGroupie = visibleItems.at(j);
                    if (areYouMyGroupie->getGroupId() == groupId) {
                        // Give back the action slot
                        if (areYouMyGroupie->isActionButton()) maxActions++;
                        areYouMyGroupie->setIsActionButton(false);
                    }
                }
            }

            if (isAction) maxActions--;

            item->setIsActionButton(isAction);
        } else {
            // Neither requires nor requests an action button.
            item->setIsActionButton(false);
        }
    }
    return true;
}

void ActionMenuPresenter::onCloseMenu(MenuBuilder* menu, bool allMenusAreClosing) {
    dismissPopupMenus();
    BaseMenuPresenter::onCloseMenu(menu, allMenusAreClosing);
}

Parcelable* ActionMenuPresenter::onSaveInstanceState() {
    // AOSP ActionMenuPresenter.java:774 — a bare SavedState, no super chain.
    SavedState* state = new SavedState();
    state->openSubMenuId = mOpenSubMenuId;
    state->setParcelName("android.widget.ActionMenuPresenter$SavedState");
    return state;
}

void ActionMenuPresenter::onRestoreInstanceState(Parcelable& state) {
    // AOSP casts raw (a wrong type would CCE); the port lenient-casts and
    // skips — same observable result for the states this presenter writes.
    auto* saved = dynamic_cast<SavedState*>(&state);
    if (saved == nullptr) return;
    if (saved->openSubMenuId > 0 && mMenu != nullptr) {
        MenuItem* item = mMenu->findItem(saved->openSubMenuId);
        if (item != nullptr) {
            SubMenuBuilder* subMenu = dynamic_cast<SubMenuBuilder*>(item->getSubMenu());
            if (subMenu != nullptr) {
                onSubMenuSelected(subMenu);
            }
        }
    }
}

// AOSP ActionMenuPresenter.SavedState.CREATOR.
REGISTER_PARCEL_CREATOR_NESTED(ActionMenuPresenter::SavedState, ActionMenuPresenterSavedState,
        "android.widget.ActionMenuPresenter$SavedState")

void ActionMenuPresenter::onSubUiVisibilityChanged(bool isVisible) {
    if (isVisible) {
        // Not a submenu, but treat it like one.
        BaseMenuPresenter::onSubMenuSelected(nullptr);
    } else if (mMenu != nullptr) {
        mMenu->close(false /* closeAllMenus */);
    }
}

void ActionMenuPresenter::setMenuView(ActionMenuView* menuView) {
    if (menuView != mMenuView) {
        if (mMenuView != nullptr) {
            /*((View*) mMenuView)*/mContainer->removeOnAttachStateChangeListener(mAttachStateChangeListener);
        }
        mMenuView = menuView;
        mContainer=dynamic_cast<ViewGroup*>(menuView);
        menuView->initialize(mMenu);
        menuView->addOnAttachStateChangeListener(mAttachStateChangeListener);
    }
}

///////////////////////////////////////////////////////////////////////////////////////////////


/*static class SavedState implements Parcelable {
    public int openSubMenuId;

    SavedState() {
    }

    SavedState(Parcel in) {
        openSubMenuId = in.readInt();
    }

    @Override
    public int describeContents() {
        return 0;
    }

    @Override
    public void writeToParcel(Parcel dest, int flags) {
        dest.writeInt(openSubMenuId);
    }

    public static final @android.annotation.NonNull Parcelable.Creator<SavedState> CREATOR
            = new Parcelable.Creator<SavedState>() {
        public SavedState createFromParcel(Parcel in) {
            return new SavedState(in);
        }

        public SavedState[] newArray(int size) {
            return new SavedState[size];
        }
    };
};*/

//class OverflowMenuButton extends ImageButton implements ActionMenuView.ActionMenuChildView
class ActionMenuPresenter::OverflowMenuButtonForwardingListener:public ForwardingListener{
private:
    ActionMenuPresenter*mPresenter;
    OverflowMenuButton*mBtn;
public:
    OverflowMenuButtonForwardingListener(OverflowMenuButton*v,ActionMenuPresenter*p):ForwardingListener(v),mPresenter(p){
    }
    ShowableListMenu getPopup()override{
        ShowableListMenu lm;
        return lm;//mPresenter->mOverflowPopup->getPopup();
    }
    bool onForwardingStarted()override{
        mPresenter->showOverflowMenu();
        return true;
    }
    bool onForwardingStopped()override{
        if(mPresenter->mPostedOpenRunnable!=nullptr)return false;
        mPresenter->hideOverflowMenu();
        return true;
    }
};

ActionMenuPresenter::OverflowMenuButton::OverflowMenuButton(ActionMenuPresenter*p,Context* context)
    :ImageButton(context,nullptr,cdroid::internal::R::attr::actionOverflowButtonStyle){

    mPresenter = p;
    setClickable(true);
    setFocusable(true);
    setVisibility(VISIBLE);
    setEnabled(true);
    mForwardListener = new OverflowMenuButtonForwardingListener(this,p);
};

ActionMenuPresenter::OverflowMenuButton::~OverflowMenuButton(){
    delete mForwardListener;
}

bool ActionMenuPresenter::OverflowMenuButton::performClick() {
    if (ImageButton::performClick()) {
        return true;
    }
    playSoundEffect(SoundEffectConstants::CLICK);
    mPresenter->showOverflowMenu();
    return true;
}

bool ActionMenuPresenter::OverflowMenuButton::needsDividerBefore() {
    return false;
}

bool ActionMenuPresenter::OverflowMenuButton::needsDividerAfter() {
    return false;
}

void ActionMenuPresenter::OverflowMenuButton::onInitializeAccessibilityNodeInfoInternal(AccessibilityNodeInfo& info) {
    ImageButton::onInitializeAccessibilityNodeInfoInternal(info);
    info.setCanOpenPopup(true);
}

bool ActionMenuPresenter::OverflowMenuButton::setFrame(int l, int t, int w, int h) {
    const bool changed = ImageButton::setFrame(l, t, w, h);

    // Set up the hotspot bounds to square and centered on the image.
    Drawable* d = getDrawable();
    Drawable* bg = getBackground();
    if ((d != nullptr) && (bg != nullptr)) {
        const int width = getWidth();
        const int height = getHeight();
        const int halfEdge = std::max(width, height) / 2;
        const int offsetX = getPaddingLeft() - getPaddingRight();
        const int offsetY = getPaddingTop() - getPaddingBottom();
        const int centerX = (width + offsetX) / 2;
        const int centerY = (height + offsetY) / 2;
        bg->setHotspotBounds(centerX - halfEdge, centerY - halfEdge,
                2*halfEdge, 2*halfEdge);
    }
    return changed;
}

ActionMenuPresenter::OverflowPopup::OverflowPopup(Context* context, MenuBuilder* menu, View* anchorView,ActionMenuPresenter*p,bool overflowOnly)
    :MenuPopupHelper(context, menu, anchorView, overflowOnly, R::attr::actionOverflowMenuStyle){
    setGravity(Gravity::END);
    mPresenter = p;
    setPresenterCallback(mPresenter->mPopupPresenterCallback);
}

void ActionMenuPresenter::OverflowPopup::onDismiss() {
    if (mPresenter->mMenu != nullptr) {
        mPresenter->mMenu->close();
    }
    mPresenter->mOverflowPopup = nullptr;
    MenuPopupHelper::onDismiss();
    // We are inside the popup window's dismiss() listener chain. Freeing this
    // helper now would run ~MenuPopupHelper -> delete mPopup -> free the popup
    // windows from within the very window's own dismiss() (use-after-free:
    // ListPopupWindow::dismiss touches its members after firing the listener).
    // The presenter has already dropped its reference above, so this object is
    // owned only by the pending message. Defer self-deletion to the main
    // looper's MessageQueue (Window::close-style); it runs after the call stack
    // unwinds. CDROID's looper supports deleting the transient Handler at the
    // end of its own callback: after dispatch it only recycles the Message
    // (clears target, no deref) and ~Handler removes itself from the looper.
    OverflowPopup* self = this;
    Handler* h = new Handler(Looper::getMainLooper());
    h->post([self, h](){ delete self; delete h; });
}

ActionMenuPresenter::ActionButtonSubmenu::ActionButtonSubmenu(Context* context, SubMenuBuilder* subMenu, View* anchorView,ActionMenuPresenter*p)
    :MenuPopupHelper(context, subMenu, anchorView, false, R::attr::actionOverflowMenuStyle){
    mPresenter= p;
    MenuItemImpl* item = (MenuItemImpl*) subMenu->getInvokerItem();//(MenuItemImpl*) subMenu->getItem();
    if (!item->isActionButton()) {
        // Give a reasonable anchor to nested submenus.
        setAnchorView(mPresenter->mOverflowButton == nullptr ? (View*)mPresenter->mContainer/*mMenuView*/ : mPresenter->mOverflowButton);
    }
    setPresenterCallback(mPresenter->mPopupPresenterCallback);
}

void ActionMenuPresenter::ActionButtonSubmenu::onDismiss() {
    mPresenter->mActionButtonPopup = nullptr;
    mPresenter->mOpenSubMenuId = 0;

    MenuPopupHelper::onDismiss();
    // Same deferred self-deletion as OverflowPopup::onDismiss (see note there):
    // we are inside the window's dismiss() listener chain, so the helper -- and
    // the popup windows it transitively owns -- cannot be freed synchronously.
    ActionButtonSubmenu* self = this;
    Handler* h = new Handler(Looper::getMainLooper());
    h->post([self, h](){ delete self; delete h; });
}
#if 0
class PopupPresenterCallback implements Callback {

    @Override
    public bool onOpenSubMenu(MenuBuilder subMenu) {
        if (subMenu == null) return false;

        mOpenSubMenuId = ((SubMenuBuilder) subMenu).getItem().getItemId();
        final Callback cb = getCallback();
        return cb != null ? cb.onOpenSubMenu(subMenu) : false;
    }

    @Override
    public void onCloseMenu(MenuBuilder& menu, bool allMenusAreClosing) {
        if (menu instanceof SubMenuBuilder) {
            menu.getRootMenu().close(false /* closeAllMenus */);
        }
        final Callback cb = getCallback();
        if (cb != null) {
            cb.onCloseMenu(menu, allMenusAreClosing);
        }
    }
};

class ActionMenuPopupCallback extends ActionMenuItemView.PopupCallback {
    @Override
    public ShowableListMenu getPopup() {
        return mActionButtonPopup != null ? mActionButtonPopup.getPopup() : null;
    }
};
#endif
ActionMenuPresenter::MenuItemLayoutInfo::MenuItemLayoutInfo(View* view, bool preLayout) {
    left = view->getLeft();
    top = view->getTop();
    if (preLayout) {
        // We track translation for pre-layout because a view might be mid-animation
        // and we need this information to know where to animate from
        left += view->getTranslationX();
        top += view->getTranslationY();
    }
    this->view = view;
}

ActionMenuPresenter::ItemAnimationInfo::ItemAnimationInfo(int id, MenuItemLayoutInfo* info, sp<Animator> anim, int animType) {
    this->id = id;
    menuItemLayoutInfo = info;
    animator = std::move(anim);
    this->animType = animType;
}

ActionMenuPresenter::ItemAnimationInfo::~ItemAnimationInfo() {
    // animator is sp-held: released here (the end-listener's `delete done`
    // path) after the end unwind — the base's conditional self-pin owns
    // the dispatch window.
}
}/*endof namespace*/
