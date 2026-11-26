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
#include <navigation/fragmentnavigator.h>
#include <lifecycle/lifecycleeventobserver.h>
#include <lifecycle/lifecycleowner.h>
#include <core/handler.h>
#include <algorithm>
#include <core/cdroidefs.h>   // CDROID_PUBLIC_API (widgetex_styleable.h is this TU's first cdroid header)
#include <widgetEx/widgetex_styleable.h>
#include <navigation/navigatorstate.h>
#include <fragment/fragment.h>
#include <fragment/fragmentfactory.h>
#include <fragment/fragmenttransaction.h>
#include <fragment/fragmentmanager.h>

namespace cdroid{

FragmentNavigator::FragmentNavigator(FragmentManager* fm, int containerId)
    : mFragmentManager(fm), mContainerId(containerId){
    mName = kNavigatorName;
}

FragmentNavigator::~FragmentNavigator(){
    // Observer copies may outlive this navigator inside their fragments' registries; lowering
    // the token turns every surviving copy into a no-op (EventSet copies share identity, not
    // lifetime).
    mAlive->store(false);
    mTransitionObservers.clear();
}

void FragmentNavigator::attachTransitionObservers(NavBackStackEntry* entry, Fragment* fragment){
    // androidx attachObservers (:274-282), on the value-semantic observer face: the fragment's
    // lifecycle settles the transition. ON_RESUME completes the enter (androidx
    // fragmentViewObserver's ON_RESUME branch requires the entry on the back stack; this port
    // rides the fragment lifecycle — the legacy setCustomAnimations do not gate the view
    // lifecycle). ON_DESTROY completes every in-progress entry bound to the dying fragment
    // (androidx fragmentObserver :95-111; the fragment's tag IS the entry id — covers both
    // the popped entry and the replaced outgoing one).
    if(!entry || !fragment) return;
    const std::string id = entry->getId();
    auto alive = mAlive;
    NavBackStackEntry* observed = entry;
    lifecycle::LifecycleEventObserver observer;
    observer.onStateChanged = [alive, this, observed, id]
            (lifecycle::LifecycleOwner&, lifecycle::Lifecycle::Event event){
        if(!alive->load()) return;
        NavigatorState* state = getState();
        if(!state) return;
        if(event == lifecycle::Lifecycle::Event::ON_RESUME){
            const auto& stack = state->getBackStack();
            if(std::find(stack.begin(), stack.end(), observed) != stack.end()){
                state->markTransitionComplete(observed);
            }
        }else if(event == lifecycle::Lifecycle::Event::ON_DESTROY){
            const std::vector<NavBackStackEntry*> inProgress(
                    state->getTransitionsInProgress().begin(),
                    state->getTransitionsInProgress().end());
            for(NavBackStackEntry* e : inProgress){
                if(e->getId() == id) state->markTransitionComplete(e);
            }
            mTransitionObservers.erase(id);   // the registry never dispatches past DESTROYED
        }
    };
    fragment->getLifecycle().addObserver(observer);
    mTransitionObservers[id] = observer;   // master copy (EventSet identity); removal unused —
                                           // the registry dies with its fragment
}

NavDestination* FragmentNavigator::createDestination(){
    return new Destination(this);
}

void FragmentNavigator::Destination::onInflate(cdroid::Context* context, const AttributeSet& attrs){
    NavDestination::onInflate(context, attrs);
    namespace ns = internal::R::styleable;
    auto ta = context->obtainStyledAttributes(attrs, ns::FragmentNavigator);
    setClassName(ta->getString(ns::FragmentNavigator_name));
    LOGV("FragmentNavigator.Destination.onInflate route='%s' className='%s'",
         getRoute().c_str(), getClassName().c_str());
}

void FragmentNavigator::navigate(std::vector<NavBackStackEntry*>& entries, NavOptions* navOptions, Extras* /*navigatorExtras*/){
    // androidx FragmentNavigator.kt:414-426
    if(!mFragmentManager){ LOGD("FragmentNavigator.navigate: bail (fm null)"); return; }
    for(NavBackStackEntry* entry : entries){
        if(entry) navigate(entry, navOptions);
    }
}

void FragmentNavigator::navigate(NavBackStackEntry* entry, NavOptions* navOptions){
    // androidx FragmentNavigator.kt:428-470
    Destination* d = dynamic_cast<Destination*>(entry->getDestination());
    LOGD("FragmentNavigator.navigate className='%s' initial=%d",
         d ? d->getClassName().c_str() : "(null)", getState() ? (int)getState()->getBackStack().empty() : -1);
    if(!d || !mFragmentManager) return;
    // androidx :433 — initial navigation is when this navigator's back stack is empty (the start
    // fragment). It is committed directly, NOT addToBackStack, so it can never be popped by the
    // FragmentManager to a blank screen; its NavBackStackEntry still leaves the logical back stack
    // through state.pop (its fragment lingers until the next navigate()'s replace evicts it).
    const bool initialNavigation = !isAttached() || getState()->getBackStack().empty();
    // androidx FragmentNavigator.kt:433-444 — restore gate: if NavOptions asks to restore AND this
    // entry id was previously saved (consume it), re-run the saved transactions instead of building
    // a fresh FragmentTransaction. restoreBackStack re-creates the fragment + its view state.
    const bool restoreState = navOptions && !initialNavigation && navOptions->shouldRestoreState()
                              && (mSavedIds.erase(entry->getId()) > 0);
    if(restoreState){
        if(mFragmentManager) mFragmentManager->restoreBackStack(entry->getId());
        // androidx :441: restore goes through pushWithTransition too; the completion observer
        // binds to the RESTORED fragment (same tag = entry id).
        if(mFragmentManager){
            if(Fragment* restored = mFragmentManager->findFragmentByTag(entry->getId()))
                attachTransitionObservers(entry, restored);
        }
        if(getState()) getState()->pushWithTransition(entry);
        return;
    }
    FragmentFactory factory;
    Fragment* fragment = factory.instantiate(d->getClassName());
    if(!fragment) return;
    fragment->setArguments(entry->getArguments() ? new Bundle(*entry->getArguments()) : nullptr);
    FragmentTransaction* t = mFragmentManager->beginTransaction();
    // Apply custom animations from NavOptions (androidx createFragmentTransaction :530-539).
    if(navOptions){
        const int enter = navOptions->getEnterAnim();
        const int exit = navOptions->getExitAnim();
        const int popEnter = navOptions->getPopEnterAnim();
        const int popExit = navOptions->getPopExitAnim();
        // androidx gates on != -1 (the "none" sentinel), not != 0 — a ported -1 must not be
        // treated as a real animation resource id.
        if(enter != -1 || exit != -1 || popEnter != -1 || popExit != -1){
            t->setCustomAnimations(enter, exit, popEnter, popExit);
        }
    }
    t->replace(mContainerId, fragment, entry->getId());   // androidx :541 — tag = entry.id
    if(!initialNavigation){
        // androidx :447-457 — only non-initial navigations go on the FragmentManager back stack,
        // named with the entry id so popBackStack(entry.id, INCLUSIVE) can target them.
        t->addToBackStack(entry->getId());
    }
    t->commit();
    // androidx :467-469 — push through pushWithTransition (the entry and the outgoing top are
    // held at STARTED until the fragment lifecycle settles; attachTransitionObservers wires
    // the markTransitionComplete side).
    attachTransitionObservers(entry, fragment);
    if(getState()) getState()->pushWithTransition(entry);
}

void FragmentNavigator::popBackStack(NavBackStackEntry* popUpTo, bool savedState){
    // androidx FragmentNavigator.kt:317-369. With savedState=true, save the entry's back stack
    // (its fragment state) so it can be restored; the initial entry was never addToBackStack, so
    // saveBackStack returns false for it (can't save) and it is skipped. With savedState=false,
    // pop the FragmentManager back stack to (inclusive) the entry (destructive).
    if(savedState){
        if(mFragmentManager && mFragmentManager->saveBackStack(popUpTo->getId())){
            mSavedIds.insert(popUpTo->getId());
        }
    } else if(mFragmentManager){
        mFragmentManager->popBackStackImmediate(popUpTo->getId(), FragmentManager::POP_BACK_STACK_INCLUSIVE);
    }
    // androidx :363-368 — pop through popWithTransition: the popped entry stays in
    // transitionsInProgress until its fragment's ON_DESTROY completes it.
    if(getState()) getState()->popWithTransition(popUpTo, savedState);
}

bool FragmentNavigator::popBackStack(){
    // Legacy no-arg pop: pop the top of the FragmentManager back stack (false at the initial).
    return mFragmentManager ? mFragmentManager->popBackStackImmediate() : false;
}

Bundle FragmentNavigator::onSaveState(){
    // androidx FragmentNavigator.onSaveState: persist savedIds so restore-eligibility survives a
    // NavController state save/restore.
    Bundle b;
    std::vector<std::string> ids(mSavedIds.begin(), mSavedIds.end());
    b.putStringArray("androidx-nav-fragment:navigator:savedIds", ids);
    return b;
}

void FragmentNavigator::onRestoreState(const Bundle& savedState){
    mSavedIds.clear();
    for(const std::string& id : savedState.getStringArray("androidx-nav-fragment:navigator:savedIds")){
        mSavedIds.insert(id);
    }
}

}//namespace cdroid
