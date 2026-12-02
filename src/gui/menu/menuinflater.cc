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
#include <drawable/drawable.h>
#include <menu/menuinflater.h>
#include <core/attributeset.h>
#include <core/xmlpullparser.h>
#include <menu/menuitem.h>
#include <menu/submenu.h>
#include <menu/menuitemimpl.h>
#include <menu/menubuilder.h>
#include <view/actionprovider.h>
#include <view/layoutinflater.h>
#include <content/typedarray.h>
#include <core/cdroidefs.h>   // CDROID_PUBLIC_API (internal_R.h is this TU's first cdroid header)
#include <widget/internal_R.h>
#include <core/cdroidefs.h>   // CDROID_PUBLIC_API (framework_styleable.h is this TU's first cdroid header)
#include <widget/framework_styleable.h>
#include <porting/cdlog.h>
namespace cdroid{
using namespace cdroid::internal;

MenuInflater::MenuInflater(Context* context) {
    mContext = context;
    //mActionViewConstructorArguments = new Object[] {context};
    //mActionProviderConstructorArguments = mActionViewConstructorArguments;
}

MenuInflater::MenuInflater(Context* context, void* realOwner) {
    mContext = context;
    mRealOwner = realOwner;
    //mActionViewConstructorArguments = new Object[] {context};
    //mActionProviderConstructorArguments = mActionViewConstructorArguments;
}

void MenuInflater::inflate(int menuRes, Menu* menu) {
    // AOSP throws NPE when the menu is null; the port would dereference it
    // deep in MenuState::addItem.
    if (menu == nullptr) {
        throw std::invalid_argument("menu must not be null");
    }
    // Suppress per-add item-change dispatch while inflating (the AOSP panel
    // idiom wraps inflate this way): menu->add() and the item attr writes in
    // MenuState::setItem each notify, and an eager presenter rebuild in the
    // middle re-runs createMenuItem whose setCheckable(true) is then
    // overwritten by setItem's XML defaults — the last item never got a
    // following rebuild and stayed non-checkable (bottom nav's final tab
    // never tinted). One dispatch fires on startDispatchingItemsChanged if
    // anything changed.
    MenuBuilder* builder = dynamic_cast<MenuBuilder*>(menu);
    if (builder) builder->stopDispatchingItemsChanged();
    auto parser = mContext->getResources().getXml(menuRes);
    AttributeSet& attrs = *parser;
    parseMenu(*parser, attrs, menu);
    if (builder) builder->startDispatchingItemsChanged();
}

void MenuInflater::parseMenu(XmlPullParser& parser,const AttributeSet& attrs, Menu* menu){
    std::unique_ptr<MenuState> menuState = std::make_unique<MenuState>(menu,mContext);

    int eventType = parser.getEventType();
    bool lookingForEndOfUnknownTag = false;
    bool reachedEndOfMenu = false;
    std::string tagName;
    std::string unknownTagName;

    // This loop will skip to the menu start tag
    do {
        if (eventType == XmlPullParser::START_TAG) {
            tagName = parser.getName();
            if (tagName.compare("menu")==0) {
                // Go to next tag
                eventType = parser.next();
                break;
            }
            throw std::runtime_error("Expecting menu, got " + tagName);
        }
        eventType = parser.next();
    } while (eventType != XmlPullParser::END_DOCUMENT);

    while (!reachedEndOfMenu) {
        switch (eventType) {
        case XmlPullParser::START_TAG:
            if (lookingForEndOfUnknownTag) {
                break;
            }

            tagName = parser.getName();
            if (tagName.compare("group")==0) {
                menuState->readGroup(attrs);
            } else if (tagName.compare("item")==0) {
                menuState->readItem(attrs);
            } else if (tagName.compare("menu")==0) {
                // A menu start tag denotes a submenu for an item
                SubMenu* subMenu = menuState->addSubMenuItem();
                registerMenu(subMenu, attrs);

                // Parse the submenu into returned SubMenu
                parseMenu(parser, attrs, subMenu);
            } else {
                lookingForEndOfUnknownTag = true;
                unknownTagName = tagName;
            }
            break;

        case XmlPullParser::END_TAG:
            tagName = parser.getName();
            if (lookingForEndOfUnknownTag && tagName.compare(unknownTagName)==0) {
                lookingForEndOfUnknownTag = false;
                unknownTagName.clear();
            } else if (tagName.compare("group")==0) {
                menuState->resetGroup();
            } else if (tagName.compare("item")==0) {
                // Add the item if it hasn't been added (if the item was
                // a submenu, it would have been added already)
                if (!menuState->hasAddedItem()) {
                    if ((menuState->itemActionProvider != nullptr) &&
                            menuState->itemActionProvider->hasSubMenu()) {
                        registerMenu(menuState->addSubMenuItem(), attrs);
                    } else {
                        registerMenu(menuState->addItem(), attrs);
                    }
                }
            } else if (tagName.compare("menu")==0) {
                reachedEndOfMenu = true;
            }
            break;

        case XmlPullParser::END_DOCUMENT:
            throw std::runtime_error("Unexpected end of document");
        }

        eventType = parser.next();
    }
}

/**
 * The method is a hook for layoutlib to do its magic.
 * Nothing is needed outside of LayoutLib. However, it should not be deleted because it
 * appears to do nothing.
 */
void MenuInflater::registerMenu(MenuItem* item,const AttributeSet& set) {
}

/**
 * The method is a hook for layoutlib to do its magic.
 * Nothing is needed outside of LayoutLib. However, it should not be deleted because it
 * appears to do nothing.
 */
void MenuInflater::registerMenu(SubMenu* subMenu,const AttributeSet& set) {
}

Context* MenuInflater::getContext() {
    return mContext;
}

/*private static class InflatedOnMenuItemClickListener
        implements MenuItem::OnMenuItemClickListener {
    private static final Class<?>[] PARAM_TYPES = new Class[] { MenuItem.class };

    private Object mRealOwner;
    private Method mMethod;

    public InflatedOnMenuItemClickListener(Object realOwner, const std::string& methodName) {
        mRealOwner = realOwner;
        Class<?> c = realOwner.getClass();
        try {
            mMethod = c.getMethod(methodName, PARAM_TYPES);
        } catch (Exception e) {
            InflateException ex = new InflateException(
                    "Couldn't resolve menu item onClick handler " + methodName +
                    " in class " + c.getName());
            ex.initCause(e);
            throw ex;
        }
    }

    public bool onMenuItemClick(MenuItem& item) {
        try {
            if (mMethod.getReturnType() == Boolean.TYPE) {
                return (Boolean) mMethod.invoke(mRealOwner, item);
            } else {
                mMethod.invoke(mRealOwner, item);
                return true;
            }
        } catch (Exception e) {
            throw new RuntimeException(e);
        }
    }
}*/

Object* MenuInflater::getRealOwner() {
    if (mRealOwner == nullptr) {
        mRealOwner = findRealOwner((Object*)mContext);
    }
    return (Object*)mRealOwner;
}

Object* MenuInflater::findRealOwner(Object* owner) {
    /*if (owner instanceof Activity) {
        return owner;
    }
    if (owner instanceof ContextWrapper) {
        return findRealOwner(((ContextWrapper) owner).getBaseContext());
    }*/
    return owner;
}

////////////////////////////////////////////////////////////////////////////////////////////

MenuInflater::MenuState::MenuState(Menu* menu,Context*ctx) {
    this->menu = menu;
    this->mContext = ctx;
    resetGroup();
}

MenuInflater::MenuState::~MenuState(){
}

void MenuInflater::MenuState::resetGroup() {
    groupId = defaultGroupId;
    mItemIconBlendMode = PorterDuff::Mode::NOOP;
    groupCategory = defaultItemCategory;
    groupOrder = defaultItemOrder;
    groupCheckable = defaultItemCheckable;
    groupVisible = defaultItemVisible;
    groupEnabled = defaultItemEnabled;
}

/**
 * Called when the parser is pointing to a group tag.
 */
void MenuInflater::MenuState::readGroup(const AttributeSet& attrs) {
    // AOSP readGroup: obtainStyledAttributes(attrs, R.styleable.MenuGroup).
    auto a = mContext->obtainStyledAttributes(attrs, R::styleable::MenuGroup);

    groupId = a->getResourceId(R::styleable::MenuGroup_id, defaultGroupId);
    groupCategory = a->getInt(R::styleable::MenuGroup_menuCategory, defaultItemCategory);
    groupOrder = a->getInt(R::styleable::MenuGroup_orderInCategory, defaultItemOrder);
    groupCheckable = a->getInt(R::styleable::MenuGroup_checkableBehavior, defaultItemCheckable);
    groupVisible = a->getBoolean(R::styleable::MenuGroup_visible, defaultItemVisible);
    groupEnabled = a->getBoolean(R::styleable::MenuGroup_enabled, defaultItemEnabled);
}

/**
 * Called when the parser is pointing to an item tag.
 */
void MenuInflater::MenuState::readItem(const AttributeSet& attrs) {
    // AOSP readItem: obtainStyledAttributes(attrs, R.styleable.MenuItem).
    auto a = mContext->obtainStyledAttributes(attrs, R::styleable::MenuItem);

    // Inherit attributes from the group as default value
    itemId = a->getResourceId(R::styleable::MenuItem_id, defaultItemId);
    const int category = a->getInt(R::styleable::MenuItem_menuCategory, groupCategory);
    const int order = a->getInt(R::styleable::MenuItem_orderInCategory, groupOrder);
    itemCategoryOrder = (category & Menu::CATEGORY_MASK) | (order & Menu::USER_MASK);

    itemTitle = a->getString(R::styleable::MenuItem_title);   // cold utf8-stored menu chain
    itemTitleCondensed = a->getString(R::styleable::MenuItem_titleCondensed);   // cold utf8-stored menu chain

    itemIconResId = a->getResourceId(R::styleable::MenuItem_icon, 0);

    if (a->hasValue(R::styleable::MenuItem_iconTintMode)) {
        /* The 6-value tintMode enum pre-resolves to a mode int (valid as
         * BlendMode — PorterDuff and BlendMode coincide for these 6). */
        mItemIconBlendMode = a->getInt(R::styleable::MenuItem_iconTintMode, -1);
    }
    if (a->hasValue(R::styleable::MenuItem_iconTint)) {
        itemIconTintList = a->getColorStateList(R::styleable::MenuItem_iconTint);
    } else {
        // Reset to null so that it's not carried over to the next item
        itemIconTintList = nullptr;
    }

    itemAlphabeticShortcut = getShortcut(a->getString(R::styleable::MenuItem_alphabeticShortcut));
    itemAlphabeticModifiers = a->getInt(R::styleable::MenuItem_alphabeticModifiers, KeyEvent::META_CTRL_ON);
    itemNumericShortcut = getShortcut(a->getString(R::styleable::MenuItem_numericShortcut));
    itemNumericModifiers = a->getInt(R::styleable::MenuItem_numericModifiers, KeyEvent::META_CTRL_ON);

    if (a->hasValue(R::styleable::MenuItem_checkable)) {
        // Item has attribute checkable, use it
        itemCheckable = a->getBoolean(R::styleable::MenuItem_checkable, false) ? 1 : 0;
    } else {
        // Item does not have attribute, use the group's (group can have one more state
        // for checkable that represents the exclusive checkable)
        itemCheckable = groupCheckable;
    }
    itemChecked = a->getBoolean(R::styleable::MenuItem_checked, defaultItemChecked);
    itemVisible = a->getBoolean(R::styleable::MenuItem_visible, groupVisible);
    itemEnabled = a->getBoolean(R::styleable::MenuItem_enabled, groupEnabled);

    // showAsAction flag values pre-resolve to ints by aapt2.
    itemShowAsAction = a->getInt(R::styleable::MenuItem_showAsAction, -1);

    itemListenerMethodName = a->getString(R::styleable::MenuItem_onClick);
    itemActionViewLayout = a->getResourceId(R::styleable::MenuItem_actionLayout, 0);
    itemActionViewClassName = a->getString(R::styleable::MenuItem_actionViewClass);
    itemActionProviderClassName = a->getString(R::styleable::MenuItem_actionProviderClass);

    const bool hasActionProvider = !itemActionProviderClassName.empty();
    if (hasActionProvider && itemActionViewLayout == 0 && itemActionViewClassName.empty()) {
        // Class.forName(...).newInstance() (MenuInflater.java:448), (Context) signature.
        itemActionProvider = ClassLoader<ActionProvider, Context*>::instance()
                .create(itemActionProviderClassName, mContext).release();
        if (itemActionProvider == nullptr)
            LOGW("Cannot instantiate action provider class: %s",
                 itemActionProviderClassName.c_str());
    } else {
        LOGW_IF(hasActionProvider,"Ignoring attribute 'actionProviderClass'. Action view already specified.");
        itemActionProvider = nullptr;
    }

    itemContentDescription = a->getString(R::styleable::MenuItem_contentDescription);   // cold utf8-stored menu chain
    itemTooltipText = a->getString(R::styleable::MenuItem_tooltipText);   // cold utf8-stored menu chain

    itemAdded = false;
}

char MenuInflater::MenuState::getShortcut(const std::string& shortcutString) {
    if (shortcutString.empty()) {
        return 0;
    } else {
        return shortcutString.at(0);
    }
}

void MenuInflater::MenuState::setItem(MenuItem* item) {
    item->setChecked(itemChecked)
        .setVisible(itemVisible)
        .setEnabled(itemEnabled)
        .setCheckable(itemCheckable >= 1)
        .setTitleCondensed(itemTitleCondensed)
        .setIcon(itemIconResId)
        .setAlphabeticShortcut(itemAlphabeticShortcut, itemAlphabeticModifiers)
        .setNumericShortcut(itemNumericShortcut, itemNumericModifiers);

    if (itemShowAsAction >= 0) {
        item->setShowAsAction(itemShowAsAction);
    }

    if (mItemIconBlendMode != -1) {
        item->setIconTintMode(mItemIconBlendMode);
    }

    if (itemIconTintList != nullptr) {
        item->setIconTintList(itemIconTintList);
    }

    if (!itemListenerMethodName.empty()) {
        /*if (mContext.isRestricted()) {
            throw new IllegalStateException("The android:onClick attribute cannot be used within a restricted context");
        }*/
        //item->setOnMenuItemClickListener(new InflatedOnMenuItemClickListener(getRealOwner(), itemListenerMethodName));
    }

    if (dynamic_cast<MenuItemImpl*>(item)) {
        MenuItemImpl* impl = (MenuItemImpl*) item;
        if (itemCheckable >= 2) {
            impl->setExclusiveCheckable(true);
        }
    }

    bool actionViewSpecified = false;
    if (!itemActionViewClassName.empty()) {
        // AOSP constructs the action view with the (Context) ctor signature —
        // no XML attributes. Feed the typed path an empty AttributeSet.
        AttributeSet atts;
        View* actionView = LayoutInflater::from(mContext)->createViewFromTag(nullptr,itemActionViewClassName,mContext,atts,true);
            //(View*) newInstance(itemActionViewClassName,ACTION_VIEW_CONSTRUCTOR_SIGNATURE, mActionViewConstructorArguments);
        item->setActionView(actionView);
        actionViewSpecified = true;
    }
    if (itemActionViewLayout != 0) {
        if (!actionViewSpecified) {
            item->setActionView(itemActionViewLayout);
            actionViewSpecified = true;
        } else {
            LOGW("Ignoring attribute 'itemActionViewLayout'. Action view already specified.");
        }
    }
    if (itemActionProvider != nullptr) {
        item->setActionProvider(itemActionProvider);
    }

    item->setContentDescription(itemContentDescription);
    item->setTooltipText(itemTooltipText);
}

MenuItem* MenuInflater::MenuState::addItem() {
    itemAdded = true;
    MenuItem* item = menu->add(groupId, itemId, itemCategoryOrder, itemTitle);
    setItem(item);
    return item;
}

SubMenu* MenuInflater::MenuState::addSubMenuItem() {
    itemAdded = true;
    SubMenu* subMenu = menu->addSubMenu(groupId, itemId, itemCategoryOrder, itemTitle);
    setItem(subMenu->getInvokerItem());
    return subMenu;
}

bool MenuInflater::MenuState::hasAddedItem() const{
    return itemAdded;
}

}/*endof namespace*/
