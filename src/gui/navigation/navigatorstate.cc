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
#include <navigation/navigatorstate.h>
#include <navigation/navcontroller.h>
#include <navigation/navdestination.h>
#include <algorithm>

namespace cdroid{

NavigatorState::NavigatorState(NavController* controller, Navigator* navigator)
    : mController(controller), mNavigator(navigator){
}

void NavigatorState::push(NavBackStackEntry* entry){
    // androidx NavControllerNavigatorState.push -> impl.push(this, entry): route through the
    // NavController so its installed push handler mutates the merged back queue, then this state's
    // own back stack is appended (addInternal) on the controller side.
    if(mController) mController->push(this, entry);
}

void NavigatorState::pop(NavBackStackEntry* popUpTo, bool saveState){
    // androidx NavControllerNavigatorState.pop -> impl.pop(this, popUpTo, saveState){ super.pop }:
    // route through the NavController's pop handler, then this state's own back stack is trimmed
    // (popInternal) on the controller side.
    if(mController) mController->pop(this, popUpTo, saveState);
}

NavBackStackEntry* NavigatorState::createBackStackEntry(NavDestination* destination, Bundle* arguments){
    // `arguments` is borrowed (androidx hands the caller's reference to the new entry under GC);
    // the entry owns — and its dtor deletes — its own deep copy.
    return new NavBackStackEntry(destination, arguments ? new Bundle(*arguments) : nullptr);
}

void NavigatorState::pushWithTransition(NavBackStackEntry* entry){
    // androidx NavigatorState.kt:72-92: an entry already transitioning AND already on the back
    // stack is a duplicate push — ignore (we are already moving to the proper state).
    if(mTransitionsInProgress.count(entry) != 0
            && std::find(mBackStack.begin(), mBackStack.end(), entry) != mBackStack.end()){
        return;
    }
    // The outgoing top entry is transitioning until its outgoing animation finishes.
    if(!mBackStack.empty()){
        mTransitionsInProgress.insert(mBackStack.back());
    }
    mTransitionsInProgress.insert(entry);
    push(entry);
}

void NavigatorState::popWithTransition(NavBackStackEntry* popUpTo, bool saveState){
    // androidx NavigatorState.kt:107-142: an entry already transitioning AND already OFF the
    // back stack is a duplicate pop — ignore.
    if(mTransitionsInProgress.count(popUpTo) != 0
            && std::find(mBackStack.begin(), mBackStack.end(), popUpTo) == mBackStack.end()){
        return;
    }
    mTransitionsInProgress.insert(popUpTo);
    // The incoming entry (the one revealed by this pop, below the popped run) stays STARTED
    // until the transition completes.
    NavBackStackEntry* incomingEntry = nullptr;
    const auto popIdx = std::find(mBackStack.begin(), mBackStack.end(), popUpTo);
    if(popIdx != mBackStack.end()){
        for(auto it = mBackStack.begin(); it != popIdx; ++it){
            incomingEntry = *it; // the LAST entry below the popped run is the incoming one
        }
    }
    if(incomingEntry != nullptr){
        mTransitionsInProgress.insert(incomingEntry);
    }
    pop(popUpTo, saveState);
}

void NavigatorState::markTransitionComplete(NavBackStackEntry* entry){
    // androidx NavigatorState.kt:196-204: remove from the in-progress set; the controller
    // recomputes lifecycles when a set was actually shrunk.
    if(mTransitionsInProgress.erase(entry) != 0 && mController){
        mController->onTransitionSettle();
    }
}

void NavigatorState::prepareForTransition(NavBackStackEntry* entry){
    // androidx NavigatorState.kt:213-222.
    mTransitionsInProgress.insert(entry);
}

void NavigatorState::onLaunchSingleTopWithTransition(NavBackStackEntry* entry){
    // androidx NavigatorState.kt:176-194: the replaced entry and the fresh one both transition.
    for(auto it = mBackStack.rbegin(); it != mBackStack.rend(); ++it){
        if((*it)->getId() == entry->getId()){
            mTransitionsInProgress.insert(*it);
            break;
        }
    }
    mTransitionsInProgress.insert(entry);
    onLaunchSingleTop(entry);
}

void NavigatorState::addInternal(NavBackStackEntry* entry){
    // androidx addInternal = super.push: append to this navigator's own back stack only.
    if(entry) mBackStack.push_back(entry);
}

void NavigatorState::onLaunchSingleTop(NavBackStackEntry* entry){
    // androidx NavigatorState.onLaunchSingleTop: singleTop replaced the controller's entry
    // OBJECT — swap the matching entry here so the navigator's back stack stays in sync.
    for(auto it = mBackStack.rbegin(); it != mBackStack.rend(); ++it){
        if((*it)->getDestination() == entry->getDestination()){
            *it = entry;
            return;
        }
    }
}

void NavigatorState::popInternal(NavBackStackEntry* popUpTo){
    // androidx super.pop(popUpTo, saveState): drop popUpTo and everything above it from this
    // navigator's own back stack.
    if(popUpTo == nullptr){ mBackStack.clear(); return; }
    auto it = std::find(mBackStack.begin(), mBackStack.end(), popUpTo);
    if(it != mBackStack.end()) mBackStack.erase(it, mBackStack.end());
}

}//namespace cdroid
