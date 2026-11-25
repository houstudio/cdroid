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
#ifndef __LIFECYCLEREGISTRY_H__
#define __LIFECYCLEREGISTRY_H__
#include <core/cdroidefs.h>
/*********************************************************************************
 * Port of androidx.lifecycle.LifecycleRegistry. Manages multiple observers and
 * drives them through the lifecycle state machine with the upstream sync
 * algorithm (forward/backward passes converging on the registry's state).
 * Coroutine/Flow/StateFlow and LifecycleTracer are omitted.
 *
 * Storage is the port's EventSet value semantics (the observer migration the
 * DataSetObserver / AdapterDataObserver families already went through): entries
 * hold the observer BY VALUE, EventSet identity is the removal key, and
 * add/remove from inside a callback is identity-checked per dispatched event
 * (the old SafeIterableMap/Lifecycling pointer machinery retired with it).
 *********************************************************************************/
#include <memory>
#include <vector>
#include <lifecycle/lifecycle.h>
#include <lifecycle/lifecycleowner.h>
#include <lifecycle/lifecycleeventobserver.h>

namespace cdroid{
namespace lifecycle{

class CDROID_PUBLIC_API LifecycleRegistry : public Lifecycle{
public:
    explicit LifecycleRegistry(LifecycleOwner* provider);
    // Creates a registry without main-thread enforcement (for tests).
    static LifecycleRegistry* createUnsafe(LifecycleOwner* owner);

    // Deprecated; equivalent to setCurrentState.
    void markState(State state);
    void setCurrentState(State state);
    void handleLifecycleEvent(Event event);

    void addObserver(const LifecycleEventObserver& observer) override;
    void removeObserver(const LifecycleEventObserver& observer) override;
    State getCurrentState() const override;
    int getObserverCount();

private:
    // Couples an observer (BY VALUE — its EventSet identity is the removal key) with its
    // bring-up state. No raw observer pointers, no adapter ownership.
    struct CDROID_PUBLIC_API ObserverWithState{
        LifecycleEventObserver observer;
        State state;
    };

    // Registration order (androidx map order). Entries are heap-stable shared_ptrs — like
    // upstream, an in-flight dispatch keeps its entry alive across a removeObserver from
    // inside its own callback (the detached entry's post-callback state write is harmless).
    // Registration is re-checked by identity before every event.
    std::vector<std::shared_ptr<ObserverWithState>> mObservers;
    LifecycleOwner* mLifecycleOwner; // owner outlives the registry (no GC in C++)
    std::vector<State> mParentStates;
    State mInternalState = State::INITIALIZED;
    int mAddingObserverCounter = 0;
    bool mHandlingEvent = false;
    bool mNewEventOccurred = false;
    bool mEnforceMainThread;

    LifecycleRegistry(LifecycleOwner* provider, bool enforceMainThread);

    std::shared_ptr<ObserverWithState> findObserver(const LifecycleEventObserver& by);
    static void dispatchEvent(const std::shared_ptr<ObserverWithState>& ows, LifecycleOwner* owner, Event event);
    void moveToState(State next);
    bool isSynced() const;
    State calculateTargetState(const std::shared_ptr<ObserverWithState>& ows) const;
    void forwardPass(LifecycleOwner* owner);
    void backwardPass(LifecycleOwner* owner);
    void sync();
    void enforceMainThreadIfNeeded(const char* method);
    void checkLifecycleStateTransition(State current, State next);
};

}//namespace lifecycle
}//namespace cdroid
#endif
