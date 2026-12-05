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
#include <lifecycle/lifecycleregistry.h>
#include <core/looper.h>
#include <algorithm>
#include <stdexcept>
#include <porting/cdlog.h>

namespace cdroid{
namespace lifecycle{
namespace{
bool isMainThread(){
    return cdroid::Looper::getMainLooper() == cdroid::Looper::myLooper();
}
}//anonymous

void LifecycleRegistry::dispatchEvent(const std::shared_ptr<ObserverWithState>& ows, LifecycleOwner* owner, Event event){
    State newState = Lifecycle::getTargetState(event);
    ows->state = std::min(ows->state, newState);
    if(owner && ows->observer.onStateChanged) ows->observer.onStateChanged(*owner, event);
    // The entry may have been REMOVED by the callback (detached, heap-stable); the final
    // state write is then harmless and discarded with the entry (upstream identical).
    ows->state = newState;
}

LifecycleRegistry::LifecycleRegistry(LifecycleOwner* provider)
    : LifecycleRegistry(provider, true){}

LifecycleRegistry::LifecycleRegistry(LifecycleOwner* provider, bool enforceMainThread)
    : mLifecycleOwner(provider), mEnforceMainThread(enforceMainThread){}

LifecycleRegistry* LifecycleRegistry::createUnsafe(LifecycleOwner* owner){
    return new LifecycleRegistry(owner, false);
}

void LifecycleRegistry::enforceMainThreadIfNeeded(const char* method){
    if(mEnforceMainThread && !isMainThread()){
        LOGE("Method %s must be called on the main thread", method);
    }
}

void LifecycleRegistry::checkLifecycleStateTransition(State current, State next){
    // androidx LifecycleRegistry.kt:448-457 (checkLifecycleStateTransition) — BOTH checks.
    // The first one was dropped in the nav batch-2 rework on the claim that androidx has no
    // such validation; the original CommonLifecycleRegistryTest.moveInitializedToDestroyed
    // asserts exactly this throw ("State must be at least 'CREATED'..."). Callers that
    // legitimately tear down a never-created owner must not route the registry through
    // INITIALIZED -> DESTROYED (the fragment teardown paths were fixed to match).
    if(current == State::INITIALIZED && next == State::DESTROYED){
        throw std::runtime_error("State must be at least 'CREATED' to be moved to 'DESTROYED'");
    }
    if(current == State::DESTROYED && current != next){
        throw std::runtime_error("State is DESTROYED and cannot be moved to a new state");
    }
}

void LifecycleRegistry::markState(State state){
    enforceMainThreadIfNeeded("markState");
    setCurrentState(state);
}

void LifecycleRegistry::setCurrentState(State state){
    enforceMainThreadIfNeeded("setCurrentState");
    moveToState(state);
}

void LifecycleRegistry::handleLifecycleEvent(Event event){
    enforceMainThreadIfNeeded("handleLifecycleEvent");
    moveToState(Lifecycle::getTargetState(event));
}

Lifecycle::State LifecycleRegistry::getCurrentState() const{
    return mInternalState;
}

int LifecycleRegistry::getObserverCount(){
    enforceMainThreadIfNeeded("getObserverCount");
    return (int)mObservers.size();
}

std::shared_ptr<LifecycleRegistry::ObserverWithState> LifecycleRegistry::findObserver(const LifecycleEventObserver& by){
    for(auto& ows : mObservers){
        if(ows->observer == by) return ows;   // EventSet identity: a caller's copy matches
    }
    return nullptr;
}

bool LifecycleRegistry::isSynced() const{
    if(mObservers.empty()) return true;
    const State eldest = mObservers.front()->state;
    const State newest = mObservers.back()->state;
    return eldest == newest && mInternalState == newest;
}

Lifecycle::State LifecycleRegistry::calculateTargetState(const std::shared_ptr<ObserverWithState>& ows) const{
    // androidx takes the PREDECESSOR's state (SafeIterableMap.ceil returned entry.prev — the
    // registration-order previous observer); a first observer has none and inherits RESUMED.
    State siblingState = State::RESUMED;
    if(ows){
        for(size_t i = 0; i < mObservers.size(); ++i){
            if(mObservers[i] == ows){
                siblingState = (i > 0) ? mObservers[i - 1]->state : State::RESUMED;
                break;
            }
        }
    }
    State parentState = mParentStates.empty() ? State::RESUMED : mParentStates.back();
    return std::min({mInternalState, siblingState, parentState});
}

void LifecycleRegistry::addObserver(const LifecycleEventObserver& observer){
    enforceMainThreadIfNeeded("addObserver");
    if(findObserver(observer) != nullptr){
        return; // already registered (putIfAbsent semantics)
    }
    State initialState = (mInternalState == State::DESTROYED) ? State::DESTROYED : State::INITIALIZED;
    auto stateful = std::make_shared<ObserverWithState>(ObserverWithState{observer, initialState});
    mObservers.push_back(stateful);
    if(!mLifecycleOwner) return; // owner gone (defensive; does not happen in C++)
    const bool isReentrance = (mAddingObserverCounter != 0) || mHandlingEvent;
    mAddingObserverCounter++;
    // Drive the new observer up to targetState (upstream drives its own `stateful` handle —
    // heap-stable, so a self-removal from inside a callback cannot dangle the loop).
    State targetState = calculateTargetState(stateful);
    while(stateful->state < targetState && findObserver(observer) != nullptr){
        mParentStates.push_back(stateful->state);
        Event event;
        if(!Lifecycle::upFrom(stateful->state, &event)){
            LOGE("no event up from state %d", (int)stateful->state);
            mParentStates.pop_back();
            break;
        }
        dispatchEvent(stateful, mLifecycleOwner, event);
        mParentStates.pop_back();
        targetState = calculateTargetState(stateful);
    }
    if(!isReentrance){
        sync();
    }
    mAddingObserverCounter--;
}

void LifecycleRegistry::removeObserver(const LifecycleEventObserver& observer){
    enforceMainThreadIfNeeded("removeObserver");
    // No destruction events dispatched (matches upstream). Erase by identity; in-flight
    // dispatches re-check registration before each event.
    for(auto it = mObservers.begin(); it != mObservers.end(); ++it){
        if((*it)->observer == observer){
            mObservers.erase(it);
            return;
        }
    }
}

void LifecycleRegistry::moveToState(State next){
    if(mInternalState == next){
        return;
    }
    checkLifecycleStateTransition(mInternalState, next);
    mInternalState = next;
    if(mHandlingEvent || mAddingObserverCounter != 0){
        mNewEventOccurred = true;
        return; // active top-level loop will restart sync
    }
    mHandlingEvent = true;
    sync();
    mHandlingEvent = false;
    if(mInternalState == State::DESTROYED){
        mObservers.clear(); // drop all observers (equivalent to observerMap = new())
    }
}

void LifecycleRegistry::forwardPass(LifecycleOwner* owner){
    // androidx iterates the observer map in registration order, VISITING ADDITIONS made
    // during the pass (forEachWithAdditions). Emulated with an identity worklist seeded from
    // the live entries: entries added by callbacks join the tail (scanned after every step),
    // removed entries fail the identity lookup — no index-shifting skips (a position cursor
    // would skip an observer whose predecessor was removed, and the sync loop's forward gate
    // then never re-arms: an infinite loop, caught by deadParentWhileTraversing).
    std::vector<LifecycleEventObserver> work;
    for(auto& ows : mObservers) work.push_back(ows->observer);   // copies share identity
    for(size_t i = 0; i < work.size(); ++i){
        auto ows = findObserver(work[i]);
        if(!ows) continue;
        while(ows && ows->state < mInternalState && !mNewEventOccurred){
            mParentStates.push_back(ows->state);
            Event event;
            if(!Lifecycle::upFrom(ows->state, &event)){
                LOGE("no event up from state %d", (int)ows->state);
                mParentStates.pop_back();
                break;
            }
            dispatchEvent(ows, owner, event);
            mParentStates.pop_back();
            ows = findObserver(work[i]);
        }
        // Additions made during this entry's dispatch join the worklist tail.
        for(auto& entry : mObservers){
            bool queued = false;
            for(const auto& token : work){
                if(token == entry->observer){ queued = true; break; }
            }
            if(!queued) work.push_back(entry->observer);
        }
    }
}

void LifecycleRegistry::backwardPass(LifecycleOwner* owner){
    // Reverse registration order over an identity snapshot (upstream forEachReversed does not
    // visit additions; the sync loop handles them on its next iteration).
    std::vector<LifecycleEventObserver> work;
    for(auto& ows : mObservers) work.push_back(ows->observer);
    for(size_t k = work.size(); k > 0; --k){
        if(mObservers.empty()) break;   // a callback removed everyone
        auto ows = findObserver(work[k - 1]);
        if(!ows) continue;
        while(ows && ows->state > mInternalState && !mNewEventOccurred){
            Event event;
            if(!Lifecycle::downFrom(ows->state, &event)){
                LOGE("no event down from state %d", (int)ows->state);
                break;
            }
            mParentStates.push_back(Lifecycle::getTargetState(event));
            dispatchEvent(ows, owner, event);
            mParentStates.pop_back();
            ows = findObserver(work[k - 1]);
        }
    }
}

void LifecycleRegistry::sync(){
    if(!mLifecycleOwner){
        throw std::runtime_error("LifecycleOwner of this LifecycleRegistry is gone; "
                                 "too late to change lifecycle state.");
    }
    while(!isSynced()){
        mNewEventOccurred = false;
        // If registry state is lower than the oldest observer, bring observers down.
        if(mInternalState < mObservers.front()->state){
            backwardPass(mLifecycleOwner);
        }
        // If registry state is higher than the newest observer, bring observers up.
        if(!mNewEventOccurred && !mObservers.empty() && mInternalState > mObservers.back()->state){
            forwardPass(mLifecycleOwner);
        }
    }
    mNewEventOccurred = false;
}

}//namespace lifecycle
}//namespace cdroid
