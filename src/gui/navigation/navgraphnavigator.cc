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
#include <navigation/navgraph.h>
#include <navigation/navdestination.h>
#include <navigation/navgraphnavigator.h>
#include <navigation/navigatorprovider.h>
#include <navigation/navigatorstate.h>
#include <navigation/navbackstackentry.h>
#include <navigation/navoptions.h>
#include <memory>

namespace cdroid{

/**
    @Override
 * Construct a Navigator capable of routing incoming navigation requests to the proper
 * destination within a {@link NavGraph}.
 * @param context
 */
NavGraphNavigator::NavGraphNavigator(NavigatorProvider* navigatorProvider):Navigator() {
    mNavigatorProvider = navigatorProvider;
    mName = kNavigatorName;
}

/**
 * Creates a new {@link NavGraph} associated with this navigator.
 * @return
 */
NavGraph* NavGraphNavigator::createDestination() {
    return new NavGraph(this);
}

// androidx NavGraphNavigator.kt:53-129 (entries navigate) reduced to its resolution core and
// shared by both faces: resolve the graph's start destination ROUTE-first, build a FRESH entry
// for it, and dispatch through the START destination's navigator. The graph entry itself is
// never pushed on any state — the controller's addEntryToBackStack inserts the parent graph
// entries when the start entry lands on the back queue.
void NavGraphNavigator::navigateToStart(NavGraph* destination, Bundle* args, NavOptions* navOptions) {
    const int startId = destination->getStartDestination();
    const std::string& startRoute = destination->getStartDestinationRoute();
    // androidx check(startId != 0 || startRoute != null) — CDROID navigation APIs fail soft
    // (reject + LOGE) instead of throwing.
    if (startId == 0 && startRoute.empty()) {
        LOGE("NavGraphNavigator: no start destination defined for graph '%s'",
             destination->getRoute().c_str());
        return;
    }
    NavDestination* startDestination = nullptr;
    if (!startRoute.empty()) {
        startDestination = destination->findNode(startRoute, false);
    }
    if (startDestination == nullptr && startId != 0) {
        startDestination = destination->findNode(startId, false);
    }
    if (startDestination == nullptr) {
        // androidx requireNotNull("...is not a direct child of this NavGraph") — fail soft here.
        LOGE("NavGraphNavigator: start destination of graph '%s' is not a direct child",
             destination->getRoute().c_str());
        return;
    }
    // androidx (:117-120): resolve the start destination's navigator BY NAME through the held
    // provider. Pointer-ctor destinations keep their direct pointer (avoids a provider lookup
    // for the common inflated case); name-ctor ones have no pointer to dereference.
    Navigator* direct = startDestination->directNavigator();
    Navigator* resolved = direct ? direct
            : mNavigatorProvider->getNavigator(startDestination->getNavigatorName());
    Navigator& navigator = *resolved;
    // createBackStackEntry deep-copies; addInDefaultArgs' fresh result is freed locally
    // (the args contract through this path is borrowed, like everywhere else).
    Bundle* merged = startDestination->addInDefaultArgs(args);
    std::unique_ptr<Bundle> mergedOwner(merged == args ? nullptr : merged);
    NavigatorState* state = getState();
    if (!state) return;
    NavBackStackEntry* startEntry = state->createBackStackEntry(startDestination, merged);
    std::vector<NavBackStackEntry*> list = { startEntry };
    navigator.navigate(list, navOptions, nullptr);
}

void NavGraphNavigator::navigate(std::vector<NavBackStackEntry*>& entries, NavOptions* navOptions,
        Extras* /*navigatorExtras*/) {
    // androidx navigate(entries) (:53-62): per entry, resolve the start destination and hand a
    // new entry to the start's navigator.
    for (NavBackStackEntry* entry : entries) {
        if (!entry) continue;
        NavGraph* graph = dynamic_cast<NavGraph*>(entry->getDestination());
        if (!graph) continue;
        navigateToStart(graph, entry->getArguments(), navOptions);
    }
}

void NavGraphNavigator::navigate(/*@NonNull NavGraph*/NavDestination* destination, /*@Nullable*/Bundle* args,
        /*@Nullable*/ NavOptions* navOptions) {
    // Legacy face (androidx removed it; CDROID keeps it for NavDestination::navigate callers)
    // — same resolution, so a route-based start destination (setStartDestination("route") never
    // assigns an id) resolves exactly like the entries form instead of dereferencing null.
    NavGraph* graph = dynamic_cast<NavGraph*>(destination);
    if (!graph) return;
    navigateToStart(graph, args, navOptions);
}

bool NavGraphNavigator::popBackStack() {
    return false;
}
}/*endof namespace*/
