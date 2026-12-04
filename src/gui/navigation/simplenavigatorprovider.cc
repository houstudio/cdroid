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
#include <navigation/simplenavigatorprovider.h>

namespace cdroid{

Navigator*SimpleNavigatorProvider::getNavigator(const std::string& name) {
    LOGE_IF(!validateName(name),"navigator name cannot be an empty string");
    auto it = mNavigators.find(name);
    FATAL_IF(it == mNavigators.end(),"Could not find Navigator with name %s "
        "You must call NavController.addNavigator() for each navigation type.",name.c_str());
    if (it == mNavigators.end()) return nullptr;  // androidx throws here; never hand out end()->second
    return  it->second;
}

Navigator*SimpleNavigatorProvider::addNavigator(Navigator*navigator) {
    return addNavigator(navigator->getName(), navigator);
}

Navigator*SimpleNavigatorProvider::addNavigator(const std::string& name,Navigator*navigator) {
    FATAL_IF(!validateName(name),"navigator name cannot be an empty string");
    // androidx uses HashMap.put — a later addNavigator with the same name replaces
    // the previous navigator (std::map::insert would keep the old one forever).
    auto it = mNavigators.find(name);
    if(it != mNavigators.end()){
        if(it->second == navigator) return navigator; // re-adding same instance: no-op
        // androidx NavigatorProvider.android.kt:80-85 check()s that neither the navigator
        // being replaced nor the new one is attached before the put — an attached navigator
        // is still referenced by live NavDestinations, so replacing/deleting it would leave
        // them calling into freed memory. androidx throws IllegalStateException; CDROID
        // keeps the UI alive and REJECTS the replacement instead (documented deviation
        // from the crash-style contract).
        if(it->second->isAttached()){
            LOGE("Navigator %s is already attached to a NavController and cannot be reused", name.c_str());
            return nullptr;
        }
        if(navigator->isAttached()){
            LOGE("Navigator %s is already attached to a NavController and cannot be removed or reused", name.c_str());
            return nullptr;
        }
        // androidx Map.put returns the PREVIOUS navigator and hands its ownership back to the
        // caller (GC on android); the old code deleted it here and returned the NEW one,
        // contradicting the base-class javadoc. Callers that ignore the return now own a
        // dangling-free but unreferenced navigator — no in-tree caller replaces a navigator.
        Navigator* previous = it->second;
        it->second = navigator;
        return previous;
    }
    mNavigators[name] = navigator;
    return navigator;
}

const std::map<const std::string, Navigator*>& SimpleNavigatorProvider::getNavigators() {
    return mNavigators;
}

bool SimpleNavigatorProvider::validateName(const std::string& name) {
    return !name.empty();
}

}/*endof namespace*/

