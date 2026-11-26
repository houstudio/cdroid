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
#include <navigation/navbackstackentry.h>
#include <atomic>

namespace cdroid{

std::string NavBackStackEntry::generateId(){
    static std::atomic<long> sCounter{0};
    return "nav-back-stack-entry:" + std::to_string(++sCounter);
}

NavBackStackEntry::NavBackStackEntry(NavDestination* destination, Bundle* arguments)
    : mDestination(destination)
    , mArguments(arguments){
    mId = generateId();
    mLifecycleRegistry = new lifecycle::LifecycleRegistry(this);
    // No eager store: upstream's viewModelStore is a computed property on the
    // injected provider (NavBackStackEntry.kt:172-187, getOrCreate per id on the
    // provider side); with no provider wiring the port lazily materializes a
    // member on first getViewModelStore() instead.
    mSavedStateRegistryController = new savedstate::SavedStateRegistryController(this);
}

NavBackStackEntry::~NavBackStackEntry(){
    delete mLifecycleRegistry;
    if(mViewModelStore) mViewModelStore->clear();
    delete mViewModelStore;
    delete mSavedStateRegistryController;
    // Owns the args Bundle (ctor takes ownership: mArguments(arguments)). CDROID has no GC.
    delete mArguments;
}

lifecycle::Lifecycle& NavBackStackEntry::getLifecycle(){
    return *mLifecycleRegistry;
}

lifecycle::ViewModelStore& NavBackStackEntry::getViewModelStore(){
    // Null-until-set (upstream getOrCreate shape, NavViewModelStoreProvider.kt).
    if (!mViewModelStore) mViewModelStore = new lifecycle::ViewModelStore();
    return *mViewModelStore;
}

savedstate::SavedStateRegistry& NavBackStackEntry::getSavedStateRegistry(){
    return mSavedStateRegistryController->getSavedStateRegistry();
}

lifecycle::ViewModelProvider::Factory& NavBackStackEntry::getDefaultViewModelProviderFactory(){
    return lifecycle::HasDefaultViewModelProviderFactory::getDefaultViewModelProviderFactory();
}

void NavBackStackEntry::handleLifecycleEvent(lifecycle::Lifecycle::Event event){
    // androidx NavBackStackEntry.handleLifecycleEvent (:139-143): record the host state, then
    // clamp through updateState — the event target caps at maxLifecycle instead of forwarding raw.
    using E = lifecycle::Lifecycle::Event;
    switch(event){
        case E::ON_CREATE: mHostLifecycleState = lifecycle::Lifecycle::State::CREATED; break;
        case E::ON_START:  mHostLifecycleState = lifecycle::Lifecycle::State::STARTED; break;
        case E::ON_RESUME: mHostLifecycleState = lifecycle::Lifecycle::State::RESUMED; break;
        case E::ON_PAUSE:  mHostLifecycleState = lifecycle::Lifecycle::State::STARTED; break;
        case E::ON_STOP:   mHostLifecycleState = lifecycle::Lifecycle::State::CREATED; break;
        case E::ON_DESTROY:mHostLifecycleState = lifecycle::Lifecycle::State::DESTROYED; break;
    }
    updateState();
}

void NavBackStackEntry::setCurrentState(lifecycle::Lifecycle::State s){
    // Host-state driver (androidx has no direct equivalent — the host lifecycle arrives via
    // events; CDROID's controller computes target states synchronously). Clamped by updateState.
    mHostLifecycleState = s;
    updateState();
}

void NavBackStackEntry::updateState(){
    // androidx NavBackStackEntry.kt:158-162: min(hostLifecycleState, maxLifecycle). The State
    // enum is ordered DESTROYED < INITIALIZED < CREATED < STARTED < RESUMED (lifecycle.h:37).
    mLifecycleRegistry->setCurrentState(mHostLifecycleState < mMaxLifecycle ? mHostLifecycleState
                                                                            : mMaxLifecycle);
}

void NavBackStackEntry::saveState(savedstate::SavedState& out){
    if(mSavedStateRegistryController) mSavedStateRegistryController->performSave(out);
}

void NavBackStackEntry::restoreState(const savedstate::SavedState& in){
    if(mSavedStateRegistryController) mSavedStateRegistryController->performRestore(const_cast<savedstate::SavedState*>(&in));
}

}//namespace cdroid
