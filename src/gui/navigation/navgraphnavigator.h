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
#ifndef __NAVGRAPH_NAVIGATOR_H__
#define __NAVGRAPH_NAVIGATOR_H__
#include <core/cdroidefs.h>
#include <navigation/navigator.h>
#include <navigation/navgraph.h>

namespace cdroid{
class CDROID_PUBLIC_API NavGraphNavigator :public Navigator{
private:
    // androidx NavGraphNavigator (NavGraphNavigator.kt:34) holds the NavigatorProvider, NOT a
    // Context: the start destination's navigator is resolved BY NAME through the provider
    // (:117-120). The old Context* member was never read, and name-ctor destinations
    // (mNavigator == nullptr) crashed the getNavigator() dereference.
    NavigatorProvider* mNavigatorProvider;

    /**
     * Construct a Navigator capable of routing incoming navigation requests to the proper
     * destination within a {@link NavGraph}.
     * @param navigatorProvider the provider this navigator is registered in (androidx signature)
     */
public:
    // androidx @Navigator.Name("navigation") — the class-keyed getNavigator<T>() face.
    static constexpr const char* kNavigatorName = "navigation";
    NavGraphNavigator(NavigatorProvider* navigatorProvider);

    /**
     * Creates a new {@link NavGraph} associated with this navigator.
     * @return
     */
    NavGraph* createDestination() override;
    void navigate(/*@NonNull NavGraph*/NavDestination* destination, /*@Nullable*/Bundle* args,
            /*@Nullable*/ NavOptions* navOptions) override;
    // androidx NavGraphNavigator.kt:53-129: entries navigate = resolve the start destination
    // route-first and dispatch a fresh entry through the START's navigator.
    void navigate(std::vector<NavBackStackEntry*>& entries, NavOptions* navOptions, Extras* extras) override;

    bool popBackStack() override;
private:
    void navigateToStart(NavGraph* destination, Bundle* args, NavOptions* navOptions);
};
}/*endof namespace*/
#endif /*__NAVGRAPH_NAVIGATOR_H__*/


