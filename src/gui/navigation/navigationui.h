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
#ifndef __NAVIGATIONUI_H__
#define __NAVIGATIONUI_H__
#include <core/cdroidefs.h>
/*********************************************************************************
 * Port of androidx.navigation.ui.NavigationUI. Wires AppBar/Toolbar title + Up button
 * to a NavController. setupWithNavController(Toolbar) updates the title and the Up
 * indicator per destination (Up arrow on sub-pages, none on the start/top-level
 * destination) and routes the navigation click to navigateUp; setupActionBarWithNavController
 * drives an ActionBar's title + DISPLAY_HOME_AS_UP the same way. navigateUp works fully.
 *********************************************************************************/
#include <memory>
#include <navigation/navcontroller.h>
#include <navigation/appbarconfiguration.h>
namespace cdroid{
class Context;
class Drawable;
class ActionBar;
class Toolbar;
class MenuItem;
class Openable;

/** androidx AbstractAppBarOnDestinationChangedListener: title + Up affordance
 *  on destination change. androidx lets the controller's listener list own the
 *  listener while the listener holds its view in a WeakReference. CDROID has no
 *  GC, so the pins are mirrored: attach(NavController*) registers a CallbackBase
 *  functor that holds this object via weak_ptr (the WeakReference analog), and
 *  the object itself must live in a shared_ptr owned by something outliving the
 *  registration — NavigationUI's setup functions hang that ownership on the
 *  view's attach-state listener, so the listener dispatches exactly as long as
 *  the view exists, like androidx's weak view reference. */
class CDROID_PUBLIC_API AbstractAppBarOnDestinationChangedListener
    : public std::enable_shared_from_this<AbstractAppBarOnDestinationChangedListener>{
protected:
    Context* mContext;
    AppBarConfiguration mConfiguration;
    // Handle of the callback attach() registered. CallbackBase copies share the
    // functor, so this both detaches (removeOnDestinationChangedListener) and is
    // the self-removal handle for the weak-reference-cleared branches — the
    // translation of androidx removeOnDestinationChangedListener(this).
    NavController::OnDestinationChangedListener mDestinationChangedListener;
public:
    AbstractAppBarOnDestinationChangedListener(Context* context, AppBarConfiguration* configuration);
    virtual ~AbstractAppBarOnDestinationChangedListener() = default;
    void attach(NavController* controller);
    void detach(NavController* controller);
    AppBarConfiguration* getConfiguration() { return &mConfiguration; }
    virtual void onDestinationChanged(NavController& controller, NavDestination& destination, Bundle* arguments);
protected:
    virtual void setTitle(const std::string& title) = 0;
    // androidx (AbstractAppBarOnDestinationChangedListener.kt:47): the icon setter also carries
    // the @StringRes content description ("navigate up" / "open drawer").
    virtual void setNavigationIcon(Drawable* icon, int contentDescriptionRes = 0) = 0;
};

/** androidx ToolbarOnDestinationChangedListener. */
class CDROID_PUBLIC_API ToolbarOnDestinationChangedListener : public AbstractAppBarOnDestinationChangedListener{
    Toolbar* mToolbar;
public:
    ToolbarOnDestinationChangedListener(Toolbar* toolbar, AppBarConfiguration* configuration);
    // Deterministic WeakReference clearing: NavigationUI::setupWithNavController calls this
    // from the toolbar's detach signal (where the GC would have cleared the weak reference).
    void clearToolbar();
    void onDestinationChanged(NavController& controller, NavDestination& destination, Bundle* arguments) override;
protected:
    void setTitle(const std::string& title) override;
    void setNavigationIcon(Drawable* icon, int contentDescriptionRes = 0) override;
};

/** androidx ActionBarOnDestinationChangedListener. */
class CDROID_PUBLIC_API ActionBarOnDestinationChangedListener : public AbstractAppBarOnDestinationChangedListener{
    ActionBar* mActionBar;
public:
    ActionBarOnDestinationChangedListener(Context* context, ActionBar* actionBar, AppBarConfiguration* configuration);
    void onDestinationChanged(NavController& controller, NavDestination& destination, Bundle* arguments) override;
protected:
    void setTitle(const std::string& title) override;
    void setNavigationIcon(Drawable* icon, int contentDescriptionRes = 0) override;
};

class NavigationView;
class NavigationBarView;

class CDROID_PUBLIC_API NavigationUI{
public:
    static void setupActionBarWithNavController(ActionBar* actionBar, NavController* navController,
                                                AppBarConfiguration* configuration = nullptr);
    static void setupWithNavController(Toolbar* toolbar, NavController* navController,
                                       AppBarConfiguration* configuration = nullptr);
    static void setupWithNavController(NavigationView* navigationView, NavController* navController);
    static void setupWithNavController(NavigationBarView* navigationBarView, NavController* navController);
    // androidx navigateUp(NavController, Openable): opens the Openable on a
    // top-level destination instead of popping.
    static bool navigateUp(NavController* navController, Openable* openableLayout);
    static bool navigateUp(NavController* navController, AppBarConfiguration* configuration);
    static bool onNavDestinationSelected(MenuItem* item, NavController* navController);
};

}//namespace cdroid
#endif
