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
#ifndef __NAV_CONTROLLER_H__
#define __NAV_CONTROLLER_H__
#include <core/cdroidefs.h>
/*********************************************************************************
 * Port of androidx.navigation.NavController (rewritten, modern route model).
 * Holds a NavGraph + a back stack of NavBackStackEntry; navigate(route) resolves a
 * destination, pushes an entry, drives its Lifecycle, and delegates execution to the
 * destination's Navigator. Keeps navigate(int) legacy overload for Navigation helper.
 *********************************************************************************/
#include <vector>
#include <string>
#include <unordered_map>
#include <functional>
#include <lifecycle/lifecycle.h>
#include <lifecycle/lifecycleowner.h>
#include <lifecycle/viewmodelstore.h>
#include <core/bundle.h>
#include <core/callbackbase.h> // CallbackBase (OnDestinationChangedListener value type)
#include <navigation/navdestination.h>
#include <navigation/navbackstackentry.h>
namespace cdroid{
class Context;
class Navigator;
class NavigatorState;
class NavGraph;
class NavInflater;
class NavigatorProvider;
class NavBackStackEntry;
class NavOptions;
class NavDeepLinkRequest;
class NavDirections;

class CDROID_PUBLIC_API NavController{
    friend class NavigatorState; // androidx NavControllerNavigatorState is an inner class with
                                 // access to push()/pop(); in C++ it calls back via these privates.
public:
    // OnDestinationChangedListener: a single-callback listener (androidx
    // NavController.OnDestinationChangedListener#onDestinationChanged). Expressed as a CallbackBase
    // value (CDROID style, like Animator::AnimatorListener): addOn/removeOn take it by const ref and
    // the NavController owns its listeners (stored by value in mOnDestinationChangedListeners), so no
    // caller new/delete. Identity for removeOnDestinationChangedListener is the CallbackBase shared-
    // functor pointer — a copy compares equal to its original.
    using OnDestinationChangedListener = CallbackBase<void, NavController&, NavDestination&, Bundle*>;

    NavController(Context* context);
    ~NavController();
    Context* getContext() const { return mContext; }
    NavigatorProvider* getNavigatorProvider() const { return mNavigatorProvider; }

    NavGraph* getGraph() const { return mGraph; }
    void setGraph(NavGraph* graph, Bundle* startDestinationArgs = nullptr);
    // Inflate the graph from a resource ref (e.g. "@navigation/nav_graph") and set it —
    // mirrors androidx NavController#setGraph(@NavigationRes int). Used by NavHostFragment
    // so declaring the graph (with its startDestination) loads the first destination with
    // no app-side inflate/navigate code.
    void setGraph(int graphResId, Bundle* startDestinationArgs = nullptr);

    NavDestination* getCurrentDestination();
    NavBackStackEntry* getCurrentBackStackEntry() const;
    // Read-only access to the back stack (androidx exposes NavController.currentBackStack /
    // getBackStackEntryAt). Used by tests to assert size and per-entry lifecycle.
    const std::vector<NavBackStackEntry*>& getBackStack() const { return mBackStack; }

    void setLifecycleOwner(lifecycle::LifecycleOwner* owner){ mLifecycleOwner = owner; }
    void setViewModelStore(lifecycle::ViewModelStore* store){ mViewModelStore = store; }

    // Modern route navigation. args (optional) carries programmatic arguments; route params (e.g.
    // "detail/42" against "detail/{id}") are auto-extracted and merged. (androidx navigate(route).)
    void navigate(const std::string& route, Bundle* args = nullptr, NavOptions* options = nullptr);
    // Legacy int-id navigation (kept for Navigation.createNavigateOnClickListener).
    void navigate(int resId, Bundle* args = nullptr, NavOptions* options = nullptr);
    void navigate(NavDeepLinkRequest* request, NavOptions* options = nullptr);
    // androidx navigate(NavDirections) (NavController.kt primary API): action id + its arguments.
    // The directions object is BORROWED for the call (its arguments Bundle too — the entry
    // deep-copies), like every other args-bearing navigate overload.
    void navigate(NavDirections* directions, NavOptions* options = nullptr);

    bool popBackStack();
    bool popBackStack(const std::string& route, bool inclusive, bool saveState);
    bool popBackStack(int destinationId, bool inclusive, bool saveState);
    bool navigateUp();
    // androidx clearBackStack(route) (NavController.kt:259): restore a previously saved stack for
    // the route, then pop it inclusive — true when a saved stack existed and was cleared.
    bool clearBackStack(const std::string& route);
    // androidx handleDeepLink(NavDeepLinkRequest) (:339): match the graph's deep links and
    // navigate to the best match; checkDeepLinkHandled() reports (and clears) the outcome.
    bool handleDeepLink(NavDeepLinkRequest* request);
    bool checkDeepLinkHandled();

    NavDestination* findDestination(const std::string& route);

    // androidx side-effect of NavigatorState.markTransitionComplete (the StateFlow emissions the
    // controller observes): recompute every entry's lifecycle — entries still in a navigator
    // state's transitionsInProgress stay capped at STARTED, settled ones reach their target.
    void onTransitionSettle();

    // androidx getBackStackEntry(route/id) (NavController.kt:543): the topmost entry whose
    // destination matches, searching nested graphs (destination.hierarchy.hasRoute). Throws
    // std::invalid_argument when no entry matches (androidx IllegalArgumentException).
    NavBackStackEntry* getBackStackEntry(const std::string& route);
    NavBackStackEntry* getBackStackEntry(int destinationId);
    // androidx previousBackStackEntry (:607): the entry just below the current one.
    NavBackStackEntry* getPreviousBackStackEntry();

    void addOnDestinationChangedListener(const OnDestinationChangedListener& listener);
    void removeOnDestinationChangedListener(const OnDestinationChangedListener& listener);

private:
    Context* mContext;
    NavigatorProvider* mNavigatorProvider = nullptr;
    NavGraph* mGraph = nullptr;
    std::vector<NavBackStackEntry*> mBackStack;
    lifecycle::LifecycleOwner* mLifecycleOwner = nullptr;
    lifecycle::ViewModelStore* mViewModelStore = nullptr;
    std::vector<OnDestinationChangedListener> mOnDestinationChangedListeners;
    // androidx mDeepLinkHandled — set by handleDeepLink(), read/cleared by checkDeepLinkHandled().
    bool mDeepLinkHandled = false;
    // androidx dispatchOnDestinationChanged reentrancy (:661-710): nested navigate/pop during a
    // dispatch (from a listener or a lifecycle observer) accumulate here; only the OUTERMOST call
    // delivers them, after lifecycles settle, in order.
    int mDispatchReentrantCount = 0;
    std::vector<NavBackStackEntry*> mBackStackEntriesToDispatch;

    void navigate(NavDestination* node, Bundle* args, NavOptions* navOptions);
    // androidx NavControllerImpl.launchSingleTopInternal (:1234-1277).
    bool launchSingleTopInternal(NavDestination* node, Bundle* args);
    // androidx dispatchOnDestinationChanged(): dispatches the CURRENT top entry to every
    // listener and returns whether anything was dispatched (an empty back stack dispatches
    // nothing — popBackStack reports "no navigation happened" through that).
    bool dispatchOnDestinationChanged();
    // V2 nested-graph back stack (androidx NavControllerImpl.addEntryToBackStack etc.).
    void addEntryToBackStack(NavDestination* node, Bundle* args, NavBackStackEntry* leafEntry);
    void popEntryFromBackStack(NavBackStackEntry* entry);
    void updateBackStackLifecycle();
    void linkChildToParent(NavBackStackEntry* child, NavBackStackEntry* parent);
    NavBackStackEntry* unlinkChildFromParent(NavBackStackEntry* child);
    NavBackStackEntry* findBackStackEntry(int destinationId);
    std::unordered_map<NavBackStackEntry*, NavBackStackEntry*> mChildToParent;
    std::unordered_map<NavBackStackEntry*, int> mParentToChildCount;

    // --- navigator-state pop model (androidx NavControllerImpl navigatorState + handlers) ---
    // One NavigatorState per registered Navigator, created/attached in onGraphCreated (setGraph).
    NavigatorState* getOrCreateNavigatorState(Navigator* navigator);
    // androidx NavControllerImpl.push(state, entry): the installed push handler mutates the merged
    // back queue (addEntryToBackStack), then the navigator's own state is appended (addInternal).
    void push(NavigatorState* state, NavBackStackEntry* entry);
    // androidx NavControllerImpl.pop(state, popUpTo, saveState, superCallback): the installed pop
    // handler mutates the merged back queue (popEntryFromBackStack), then the navigator's own state
    // is trimmed (popInternal).
    void pop(NavigatorState* state, NavBackStackEntry* popUpTo, bool saveState);
    // androidx NavControllerImpl.executePopOperations: pop each entry (top-first) via its own
    // Navigator's entry-based popBackStack, breaking on the first that doesn't fire the pop handler
    // (!receivedPop). Returns whether anything was popped. saveState captures each popped entry's
    // NavBackStackEntryState into mBackStackStates (Level A).
    bool executePopOperations(std::vector<Navigator*>& popOperations, bool saveState);
    // GC-parity guard for the transitions-in-progress sets: an entry deleted by the controller
    // (pop / singleTop rebuild / teardown) must leave every NavigatorState's set FIRST —
    // otherwise a later markTransitionComplete or lifecycle pass would touch freed memory
    // (androidx holds the same references safely under GC).
    void scrubTransitionsInProgress(NavBackStackEntry* entry);
    // androidx NavControllerImpl.restoreStateInternal: rebuild + re-run a saved back-stack chain
    // (keyed by destination id in mBackStackMap) with its original entry ids, so the navigator-side
    // restore (FragmentNavigator.restoreBackStack via savedIds) fires. Returns false if none saved.
    bool restoreStateInternal(int destinationId, Bundle* args, NavOptions* options);
    std::unordered_map<Navigator*, NavigatorState*> mNavigatorStates;
    // Transient handler slots installed around a single Navigator.navigate / popBackStack call
    // (androidx addToBackStackHandler / popFromBackStackHandler). Null outside that scope.
    std::function<void(NavBackStackEntry*)> mAddToBackStackHandler;
    std::function<void(NavBackStackEntry*)> mPopFromBackStackHandler;
    // --- Level A saveState bookkeeping (androidx NavControllerImpl backStackMap / backStackStates) ---
    std::unordered_map<int, std::string> mBackStackMap;   // destinationId -> saved chain id (bottom entry id)
    std::unordered_map<std::string, std::vector<NavBackStackEntryState>> mBackStackStates; // chain id -> saved entry chain
};

}//namespace cdroid
#endif/*__NAV_CONTROLLER_H__*/
