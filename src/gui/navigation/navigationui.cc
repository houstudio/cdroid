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
#include <widget/internal_R.h>  // cdroid::internal::R (framework res ids)
#include <core/cdroidefs.h>   // CDROID_PUBLIC_API (widgetex_styleable.h is this TU's first cdroid header)
#include <widgetEx/widgetex_styleable.h>  // R::string::nav_app_bar_* (0x02 shared-lib res)
#include <navigation/navigationui.h>
#include <navigation/appbarconfiguration.h>
#include <navigation/navdestination.h>
#include <navigation/navgraph.h>
#include <navigation/navoptions.h>
#include <transition/transitionmanager.h>
#include <menu/menu.h>
#include <menu/menuitem.h>
#include <widget/openable.h>
#include <widgetEx/navigationview/navigationview.h>
#include <widgetEx/navigationview/navigationbarview.h>
#include <menu/menuitem.h>
#include <widget/actionbar.h>
#include <widget/toolbar.h>
#include <view/view.h>
#include <porting/cdlog.h>

namespace cdroid{

// androidx navigateUp(NavController, Openable): delegate to the configuration
// form with an on-the-fly configuration (its sole openable is the given layout).
bool NavigationUI::navigateUp(NavController* navController, Openable* openableLayout){
    if (!navController) return false;
    std::unique_ptr<AppBarConfiguration> configuration(
            AppBarConfiguration::Builder().setOpenableLayout(openableLayout).build());
    return navigateUp(navController, configuration.get());
}

bool NavigationUI::navigateUp(NavController* navController, AppBarConfiguration* configuration){
    if (!navController) return false;
    Openable* openableLayout = configuration ? configuration->getOpenableLayout() : nullptr;
    NavDestination* currentDestination = navController->getCurrentDestination();
    if (openableLayout != nullptr && currentDestination != nullptr
            && configuration->isTopLevelDestination(currentDestination->getRoute())) {
        openableLayout->open();
        return true;
    }
    if (navController->navigateUp()) {
        return true;
    }
    return configuration && configuration->getFallbackOnNavigateUpListener()
        ? configuration->getFallbackOnNavigateUpListener()() : false;
}

// --- androidx listener classes -------------------------------------------------
// Abstract: title + Up affordance. androidx animates a DrawerArrowDrawable;
// CDROID has none, so the built-in Up indicator asset (ic_ab_back) stands in,
// and with an openable layout configured top-level destinations show no icon
// (the drawer toggle is the app chrome's job) — same net behavior as before.
AbstractAppBarOnDestinationChangedListener::AbstractAppBarOnDestinationChangedListener(
        Context* context, AppBarConfiguration* configuration)
    : mContext(context), mConfiguration(configuration ? *configuration : AppBarConfiguration()){}

void AbstractAppBarOnDestinationChangedListener::attach(NavController* controller){
    if (controller != nullptr) {
        // androidx: navController.addOnDestinationChangedListener(listener) — the controller's
        // CopyOnWriteArrayList owns the listener, which holds its view in a WeakReference. No GC
        // here, so the pins are mirrored: this functor keeps only a weak_ptr to the object (its
        // owner — for NavigationUI's setups, the view's attach-state listener — decides how long
        // it dispatches), and the view-side pointer clearing stands in for the reference
        // clearing. Requires *this to already live in a shared_ptr (enable_shared_from_this).
        std::weak_ptr<AbstractAppBarOnDestinationChangedListener> self = shared_from_this();
        mDestinationChangedListener = [self](NavController& controller,
            NavDestination& destination, Bundle* arguments) {
            if (auto locked = self.lock()) {
                locked->onDestinationChanged(controller, destination, arguments);
            }
        };
        controller->addOnDestinationChangedListener(mDestinationChangedListener);
    }
}

void AbstractAppBarOnDestinationChangedListener::onDestinationChanged(
    NavController& /*controller*/, NavDestination& destination, Bundle* /*arguments*/){
    // androidx skips FloatingWindow destinations (dialogs); CDROID has no
    // FloatingWindow marker yet.
    const std::string& label = destination.getLabel();
    if (!label.empty()) {
        setTitle(label);
    }
    const bool isTopLevel = mConfiguration.isTopLevelDestination(destination.getRoute());
    // androidx (AbstractAppBarOnDestinationChangedListener.kt:82-87): the description follows
    // the destination — "open drawer" on a top-level destination with an openable layout
    // configured, "navigate up" everywhere else (also installed with a null icon so the drawer
    // toggle chrome reads the right label).
    const int contentDescription = isTopLevel && mConfiguration.getOpenableLayout() != nullptr
            ? (int)cdroid::internal::R::string::nav_app_bar_open_drawer_description
            : (int)cdroid::internal::R::string::nav_app_bar_navigate_up_description;
    if (isTopLevel) {
        // top-level: no Up icon (with an openable, the drawer toggle owns it)
        setNavigationIcon(nullptr, contentDescription);
    } else {
        setNavigationIcon(mContext->getDrawable(cdroid::internal::R::drawable::ic_ab_back_holo_dark),
                          contentDescription);
    }
}

void AbstractAppBarOnDestinationChangedListener::detach(NavController* controller){
    if (controller != nullptr) {
        controller->removeOnDestinationChangedListener(mDestinationChangedListener);
    }
}

ToolbarOnDestinationChangedListener::ToolbarOnDestinationChangedListener(
        Toolbar* toolbar, AppBarConfiguration* configuration)
    : AbstractAppBarOnDestinationChangedListener(toolbar ? toolbar->getContext() : nullptr, configuration),
      mToolbar(toolbar){}

void ToolbarOnDestinationChangedListener::onDestinationChanged(
    NavController& controller, NavDestination& destination, Bundle* arguments){
    if (mToolbar == nullptr) {
        // androidx ToolbarOnDestinationChangedListener: the WeakReference is cleared — the
        // toolbar is gone — remove ourselves and stop. clearToolbar() (the view's detach
        // signal) plays the role of the reference clearing; the controller argument plays
        // removeOnDestinationChangedListener(this).
        controller.removeOnDestinationChangedListener(mDestinationChangedListener);
        mDestinationChangedListener = NavController::OnDestinationChangedListener();
        return;
    }
    AbstractAppBarOnDestinationChangedListener::onDestinationChanged(controller, destination, arguments);
}

void ToolbarOnDestinationChangedListener::clearToolbar(){
    mToolbar = nullptr;
}

void ToolbarOnDestinationChangedListener::setTitle(const std::string& title){
    if (mToolbar) mToolbar->setTitle(title);
}

void ToolbarOnDestinationChangedListener::setNavigationIcon(Drawable* icon, int contentDescriptionRes){
    // androidx ToolbarOnDestinationChangedListener (:56-63): going from an Up arrow back to the
    // top-level state (icon == null while one is showing) crossfades via a delayed transition
    // instead of snapping; other icon changes apply immediately. The content description rides
    // along (setNavigationContentDescription).
    if (mToolbar) {
        const bool useTransition = icon == nullptr && mToolbar->getNavigationIcon() != nullptr;
        mToolbar->setNavigationIcon(icon);
        if (contentDescriptionRes != 0 && mContext) {
            mToolbar->setNavigationContentDescription(mContext->getString(contentDescriptionRes));
        }
        if (useTransition) {
            TransitionManager::beginDelayedTransition(mToolbar);
        }
    }
}

ActionBarOnDestinationChangedListener::ActionBarOnDestinationChangedListener(
        Context* context, ActionBar* actionBar, AppBarConfiguration* configuration)
    : AbstractAppBarOnDestinationChangedListener(context, configuration), mActionBar(actionBar){}

void ActionBarOnDestinationChangedListener::onDestinationChanged(
    NavController& controller, NavDestination& destination, Bundle* arguments){
    if (mActionBar == nullptr) return;
    AbstractAppBarOnDestinationChangedListener::onDestinationChanged(controller, destination, arguments);
}

void ActionBarOnDestinationChangedListener::setTitle(const std::string& title){
    if (mActionBar) mActionBar->setTitle(title);
}

void ActionBarOnDestinationChangedListener::setNavigationIcon(Drawable* icon, int contentDescriptionRes){
    // androidx: setDisplayHomeAsUpEnabled(icon != null) + drawer-toggle delegate; the home
    // description follows the contentDescriptionRes (ActionBar.setHomeActionContentDescription).
    if (mActionBar) {
        mActionBar->setDisplayHomeAsUpEnabled(icon != nullptr);
        if (contentDescriptionRes != 0 && mContext) {
            mActionBar->setHomeActionContentDescription(mContext->getString(contentDescriptionRes));
        }
    }
}

void NavigationUI::setupActionBarWithNavController(ActionBar* actionBar,
                                                   NavController* navController,
                                                   AppBarConfiguration* configuration){
    if(!actionBar || !navController) return;
    // androidx NavigationUI.kt:296-300: register the listener and do NO dedicated cleanup — the
    // activity-scoped controller dies with the activity and takes its listener list along. The
    // functor below owns the object the same way the CopyOnWriteArrayList does. No view hook
    // exists for an ActionBar, so unlike the Toolbar variant there is no deterministic
    // clearing: an ActionBar dying before its controller keeps the exposure the null guards
    // already model (androidx holds the activity strongly; a raw pointer cannot).
    // androidx ActionBarOnDestinationChangedListener(activity, configuration) — the base
    // class resolves the Up icon through the context, so a null context crashes on the first
    // non-top-level dispatch. The ActionBar's themed context is the CDROID face of the
    // activity context here.
    auto listener = std::make_shared<ActionBarOnDestinationChangedListener>(
            actionBar->getThemedContext(), actionBar, configuration);
    navController->addOnDestinationChangedListener(
            [listener](NavController& controller, NavDestination& destination, Bundle* arguments){
                listener->onDestinationChanged(controller, destination, arguments);
            });
}

void NavigationUI::setupWithNavController(Toolbar* toolbar, NavController* navController,
                                          AppBarConfiguration* configuration){
    if(!toolbar || !navController) return;
    // androidx NavigationUI.setupWithNavController(Toolbar, NavController, AppBarConfiguration)
    // attaches a ToolbarOnDestinationChangedListener (title + Up indicator, via
    // AbstractAppBarOnDestinationChangedListener) and wires the navigation click UNCONDITIONALLY
    // to navigateUp(navController, configuration). With no Openable/drawer configured (CDROID
    // wires no drawer here) the icon logic clears the nav icon on top-level destinations and
    // shows the Up indicator otherwise — androidx uses a DrawerArrowDrawable at progress 1; CDROID
    // has no DrawerArrowDrawable, so the built-in homeAsUpIndicator asset stands in.
    // The 2-arg overload passes no AppBarConfiguration; androidx then builds a default whose sole
    // top-level destination is the graph's start destination. Mirror that so the start screen
    // shows no Up arrow (and the existing 2-arg callers don't regress to an arrow on home).
    // androidx attaches a ToolbarOnDestinationChangedListener; with no explicit
    // configuration the default's sole top-level destination is the graph's start
    // destination (so home shows no Up arrow) — build that config here.
    std::unique_ptr<AppBarConfiguration> defaultConfig;
    if (configuration == nullptr && navController->getGraph() != nullptr) {
        const std::string& startRoute = navController->getGraph()->getStartDestinationRoute();
        if (!startRoute.empty()) {
            defaultConfig.reset(AppBarConfiguration::Builder()
                    .addTopLevelRoute(startRoute).build());
            configuration = defaultConfig.get();
        }
    }
    // androidx NavigationUI.kt:361-364, translated for a no-GC world:
    //   navController.addOnDestinationChangedListener(ToolbarOnDestinationChangedListener(...))
    //   toolbar.setNavigationOnClickListener { navigateUp(navController, configuration) }
    // androidx relies on GC for both pins: the controller owns the listener, and the listener
    // holds the toolbar in a WeakReference, removing itself on the first dispatch after the
    // toolbar is gone. The pins are mirrored here: the listener object is owned by the
    // attach-state listener registered on the toolbar below (it dies with the view's
    // ListenerInfo), and the controller-side functor holds only a weak_ptr to it.
    // clearToolbar() at the view's detach is the deterministic "reference cleared"; the
    // self-removal lives in ToolbarOnDestinationChangedListener::onDestinationChanged, exactly
    // where androidx put it. (The previous implementation parked listeners in app-lifetime
    // static arenas and captured a raw listener pointer in the click lambda: one leaked
    // listener per setup — per theme recreate — with no bound.)
    auto listener = std::make_shared<ToolbarOnDestinationChangedListener>(toolbar, configuration);
    listener->attach(navController);
    // androidx captures (navController, configuration) strongly in the view-owned click lambda;
    // it never captures the listener. Mirror that so the closure never dangles into the listener.
    auto clickConfig = std::make_shared<AppBarConfiguration>(
            configuration ? *configuration : AppBarConfiguration());
    // Wired once, unconditionally — navigateUp itself decides drawer-vs-pop from the configuration.
    toolbar->setNavigationOnClickListener([navController, clickConfig](View&){
        navigateUp(navController, clickConfig.get());
    });
    // The deterministic WeakReference: null the listener's toolbar when the view detaches
    // (window teardown dispatches this synchronously while the whole tree is still alive).
    View::OnAttachStateChangeListener hook;
    hook.onViewAttachedToWindow = [](View&){};
    hook.onViewDetachedFromWindow = [listener](View&){ listener->clearToolbar(); };
    toolbar->addOnAttachStateChangeListener(hook);
}

// androidx NavigationUI.matchDestination (internal): the destination's id or
// any ANCESTOR graph's id matches (hierarchy = self -> root).
static bool matchDestination(NavDestination* destination, int destId) {
    for (NavDestination* node : destination->hierarchy()) {
        if (node->getId() == destId) return true;
    }
    return false;
}

bool NavigationUI::onNavDestinationSelected(MenuItem* item, NavController* navController){
    if (item == nullptr || navController == nullptr) return false;

    NavOptions::Builder builder;
    builder.setLaunchSingleTop(true).setRestoreState(true);
    // androidx picks view animations for ActivityNavigator destinations and
    // animator resources otherwise; CDROID ships neither nav_default_* set, so
    // no explicit animations are set here (the nav transition keeps defaults).
    if ((item->getOrder() & Menu::CATEGORY_SECONDARY) == 0) {
        // Primary menu items pop back to the start destination, saving its state.
        NavDestination* start = navController->getGraph()
                ? NavGraph::findStartDestination(navController->getGraph()) : nullptr;
        if (start) {
            builder.setPopUpTo(start->getId(), /*inclusive*/ false, /*saveState*/ true);
        }
    }
    NavOptions* options = builder.build();

    // androidx throws/catches IllegalArgumentException when the id cannot be
    // resolved from the current destination; CDROID's navigate(int) returns
    // silently, and matchDestination decides success below.
    // navigate() only READS the options (popUpTo/singleTop/restoreState) and
    // never stores the pointer - CDROID has no GC, so free it here.
    navController->navigate(item->getItemId(), nullptr, options);
    delete options;
    // Return true only if the destination we've navigated to matches the MenuItem.
    NavDestination* current = navController->getCurrentDestination();
    const bool matched = current != nullptr && matchDestination(current, item->getItemId());
    if (!matched) {
        LOGD("NavigationUI: ignoring onNavDestinationSelected for MenuItem 0x%x "
             "as it cannot be found from the current destination", item->getItemId());
    }
    return matched;
}


// androidx NavigationUI.setupWithNavController(NavigationView, NavController):
// item clicks navigate (and close the Openable parent — a drawer), destination
// changes check the matching menu items (matchDestination over the hierarchy).
void NavigationUI::setupWithNavController(NavigationView* navigationView, NavController* navController){
    if (navigationView == nullptr || navController == nullptr) return;

    // androidx NavigationUI.kt:469-505: the view owns the item-selected lambda; the controller
    // holds an anonymous destination-changed listener carrying a WeakReference(view) that
    // removes itself on the first dispatch after the view is gone. CDROID's item-listener face
    // is a borrowed raw pointer (not a value lambda), so both roles share one session object
    // whose only strong owner is the attach-state listener below — it dispatches exactly as
    // long as the view exists, and the controller-side functor holds a weak_ptr to it.
    class NavSession : public NavigationView::OnNavigationItemSelectedListener {
    public:
        NavigationView* mView;
        NavController* mController;
        NavController::OnDestinationChangedListener mRegistered;
        explicit NavSession(NavigationView* v, NavController* c) : mView(v), mController(c) {}
        bool onNavigationItemSelected(MenuItem* item) override {
            const bool handled = NavigationUI::onNavDestinationSelected(item, mController);
            if (handled) {
                // androidx: close the Openable parent (a DrawerLayout); the
                // bottom-sheet branch is not ported.
                Openable* openable = dynamic_cast<Openable*>(mView->getParent());
                if (openable != nullptr) {
                    openable->close();
                }
            }
            return handled;
        }
        void onDestinationChanged(NavController& controller, NavDestination& destination){
            if (mView == nullptr) {
                // androidx: the WeakReference is cleared — remove ourselves and stop.
                controller.removeOnDestinationChangedListener(mRegistered);
                mRegistered = NavController::OnDestinationChangedListener();
                return;
            }
            Menu* menu = mView->getMenu();
            for (int i = 0; i < menu->size(); i++) {
                MenuItem* item = menu->getItem(i);
                item->setChecked(matchDestination(&destination, item->getItemId()));
            }
        }
    };
    auto session = std::make_shared<NavSession>(navigationView, navController);
    navigationView->setNavigationItemSelectedListener(session.get());
    std::weak_ptr<NavSession> weakSession = session;
    session->mRegistered = [weakSession](NavController& controller, NavDestination& destination, Bundle*){
        if (auto locked = weakSession.lock()) {
            locked->onDestinationChanged(controller, destination);
        }
    };
    navController->addOnDestinationChangedListener(session->mRegistered);
    View::OnAttachStateChangeListener hook;
    hook.onViewAttachedToWindow = [](View&){};
    hook.onViewDetachedFromWindow = [navigationView, session](View&){
        // Release the view's borrowed interface pointer first, then clear the session's
        // view pointer — the deterministic WeakReference clearing.
        navigationView->setNavigationItemSelectedListener(nullptr);
        session->mView = nullptr;
    };
    navigationView->addOnAttachStateChangeListener(hook);
}


// androidx NavigationUI.setupWithNavController(NavigationBarView, NavController)
// — the BottomNavigationView family: item clicks navigate, destination changes
// CHECK matching items only (androidx NavigationUI.kt:639-643 writes no uncheck
// pass — the full isChecked assignment is the NavigationView variant's loop above).
void NavigationUI::setupWithNavController(NavigationBarView* navigationBarView, NavController* navController){
    if (navigationBarView == nullptr || navController == nullptr) return;

    class BarSession : public NavigationBarView::OnItemSelectedListener {
    public:
        NavigationBarView* mView;
        NavController* mController;
        NavController::OnDestinationChangedListener mRegistered;
        explicit BarSession(NavigationBarView* v, NavController* c) : mView(v), mController(c) {}
        bool onNavigationItemSelected(MenuItem* item) override {
            return NavigationUI::onNavDestinationSelected(item, mController);
        }
        void onDestinationChanged(NavController& controller, NavDestination& destination){
            if (mView == nullptr) {
                // androidx: the WeakReference is cleared — remove ourselves and stop.
                controller.removeOnDestinationChangedListener(mRegistered);
                mRegistered = NavController::OnDestinationChangedListener();
                return;
            }
            Menu* menu = mView->getMenu();
            for (int i = 0; i < menu->size(); i++) {
                MenuItem* item = menu->getItem(i);
                // androidx checks matching items only — no uncheck pass here.
                if (matchDestination(&destination, item->getItemId())) {
                    item->setChecked(true);
                }
            }
            // Not in androidx: CDROID's BottomNavigationView needs the explicit
            // repaint after setChecked.
            mView->refreshMenuView();
        }
    };
    auto session = std::make_shared<BarSession>(navigationBarView, navController);
    navigationBarView->setOnItemSelectedListener(session.get());
    std::weak_ptr<BarSession> weakSession = session;
    session->mRegistered = [weakSession](NavController& controller, NavDestination& destination, Bundle*){
        if (auto locked = weakSession.lock()) {
            locked->onDestinationChanged(controller, destination);
        }
    };
    navController->addOnDestinationChangedListener(session->mRegistered);
    View::OnAttachStateChangeListener hook;
    hook.onViewAttachedToWindow = [](View&){};
    hook.onViewDetachedFromWindow = [navigationBarView, session](View&){
        navigationBarView->setOnItemSelectedListener(nullptr);
        session->mView = nullptr;
    };
    navigationBarView->addOnAttachStateChangeListener(hook);
}

}//namespace cdroid
