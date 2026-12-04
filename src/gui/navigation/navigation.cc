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
#include <navigation/navigation.h>
#include <navigation/navcontroller.h>
#include <core/cdroidefs.h>   // CDROID_PUBLIC_API (internal_R.h is this TU's first cdroid header)
#include <widget/internal_R.h>
#include <cstdio>
#include <stdexcept>

namespace cdroid{
using namespace cdroid::internal;

Navigation::Navigation() {
}

/**
 * Find a {@link NavController} given the id of a View and its containing
 * {@link Activity}. This is a convenience wrapper around {@link #findNavController(View)}.
 *
 * <p>This method will locate the {@link NavController} associated with this view.
 * This is automatically populated for the id of a {@link NavHost} and its children.</p>
 *
 * @param activity The Activity hosting the view
 * @param viewId The id of the view to search from
 * @return the {@link NavController} associated with the view referenced by id
 * @throws IllegalStateException if the given viewId does not correspond with a
 * {@link NavHost} or is not within a NavHost.
 */
NavController* Navigation::findNavController(Activity*activity,int viewId) {
    View* view = activity->findViewById(viewId);//requireViewById( viewId);
    NavController* navController = findViewNavController(view);
    // androidx (Navigation.android.kt:40-46): a recoverable IllegalStateException, not a process
    // abort — ported catch blocks could never intercept the old FATAL.
    if (navController == nullptr) {
        char buf[128];
        snprintf(buf, sizeof(buf), "Activity %p does not have a NavController set on %d",activity,viewId);
        throw std::runtime_error(buf);
    }
    return navController;
}

/**
 * Find a {@link NavController} given a local {@link View}.
 *
 * <p>This method will locate the {@link NavController} associated with this view.
 * This is automatically populated for views that are managed by a {@link NavHost}
 * and is intended for use by various {@link android.view.View.OnClickListener listener}
 * interfaces.</p>
 *
 * @param view the view to search from
 * @return the locally scoped {@link NavController} to the given view
 * @throws IllegalStateException if the given view does not correspond with a
 * {@link NavHost} or is not within a NavHost.
 */
NavController* Navigation::findNavController(View* view) {
    NavController* navController = findViewNavController(view);
    // androidx: IllegalStateException (catchable), same as the (Activity, viewId) overload.
    if (navController == nullptr) {
        char buf[96];
        snprintf(buf, sizeof(buf), "View %p does not have a NavController set",view);
        throw std::runtime_error(buf);
    }
    return navController;
}

/**
 * Create an {@link android.view.View.OnClickListener} for navigating
 * to a destination. This supports both navigating via an
 * {@link NavDestination#getAction(int) action} and directly navigating to a destination.
 *
 * @param resId an {@link NavDestination#getAction(int) action} id or a destination id to
 *              navigate to when the view is clicked
 * @return a new click listener for setting on an arbitrary view
 */

View::OnClickListener Navigation::createNavigateOnClickListener(int resId) {
    return createNavigateOnClickListener(resId, nullptr);
}

/**
 * Create an {@link android.view.View.OnClickListener} for navigating
 * to a destination. This supports both navigating via an
 * {@link NavDestination#getAction(int) action} and directly navigating to a destination.
 *
 * @param resId an {@link NavDestination#getAction(int) action} id or a destination id to
 *              navigate to when the view is clicked
 * @param args arguments to pass to the final destination
 * @return a new click listener for setting on an arbitrary view
 */
View::OnClickListener Navigation::createNavigateOnClickListener(int resId,Bundle* args) {
    View::OnClickListener clk=[resId,args](View&view) {
        findNavController(&view)->navigate(resId, args);
    };
    return clk;
}

View::OnClickListener Navigation::createNavigateOnClickListener(NavDirections* directions) {
    // androidx (Navigation.android.kt:92-95): findNavController(view).navigate(directions).
    View::OnClickListener clk=[directions](View&view) {
        findNavController(&view)->navigate(directions);
    };
    return clk;
}

/**
 * Associates a NavController with the given View, allowing developers to use
 * {@link #findNavController(View)} and {@link #findNavController(Activity, int)} with that
 * View or any of its children to retrieve the NavController.
 * <p>
 * This is generally called for you by the hosting {@link NavHost}.
 * @param view View that should be associated with the given NavController
 * @param controller The controller you wish to later retrieve via
 *                   {@link #findNavController(View)}
 */
void Navigation::setViewNavController(View* view,/*@Nullable*/ NavController* controller) {
    view->setTag(R::id::nav_controller_view_tag, controller);
}

/**
 * Recurse up the view hierarchy, looking for the NavController
 * @param view the view to search from
 * @return the locally scoped {@link NavController} to the given view, if found
 */
NavController* Navigation::findViewNavController(View* view) {
    while (view != nullptr) {
        NavController* controller = getViewNavController(view);
        if (controller != nullptr) {
            return controller;
        }
        ViewGroup* parent = view->getParent();
        view = parent;
    }
    return nullptr;
}

NavController* Navigation::getViewNavController(View* view) {
    void* tag = view->getTag(R::id::nav_controller_view_tag);
    return (NavController*) tag;
}
}/*endof namespace*/
