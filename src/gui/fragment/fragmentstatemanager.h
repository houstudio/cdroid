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
#ifndef __FRAGMENTSTATEMANAGER_H__
#define __FRAGMENTSTATEMANAGER_H__
#include <core/cdroidefs.h>
/*********************************************************************************
 * Port of androidx.fragment.app.FragmentStateManager (simplified). Owns one
 * Fragment's state machine: computeExpectedState (clamps the manager state by
 * mMaxState/mAdded) + moveToExpectedState (re-entrancy guard via mMovingToState +
 * a while-recompute engine, exactly like androidx FragmentStateManager). Step
 * bodies (perform* + Fade transition) mirror the former FragmentManager::moveToState
 * loop. Replaces the inlined-in-FM MVP loop.
 *
 * Deferred (not ported yet): SpecialEffectsController, FragmentStore, mFromLayout,
 * mInDynamicContainer, mDeferStart, mTransitioning, saved-state plumbing.
 *********************************************************************************/
#include <map>
namespace cdroid{
class Bundle; // cdroid::Bundle forward decl (NOT cdroid::Bundle)

class Fragment;
class FragmentManager;
class SpecialEffectsController;
class View;
struct FragmentState;

class CDROID_PUBLIC_API FragmentStateManager{
public:
    explicit FragmentStateManager(FragmentManager* fm, Fragment* f);
    // Shared-element targets resolved at stepUp (entering view tree, by
    // transitionName, from the transaction's pending names). Consumed by the
    // SEC's default effect to build the shared-element enter transition.
    const std::map<std::string, View*>& getSharedElements() const { return mSharedElements; }
    // The owning FragmentManager feeds its current host state (mCurState) here so that
    // computeExpectedState can clamp against it.
    void setFragmentManagerState(int s){ mFragmentManagerState = s; }
    int  getFragmentManagerState() const { return mFragmentManagerState; }
    Fragment* getFragment() const { return mFragment; }
    // The owning FragmentManager. Used by the SEC reclaim hook (built in SpecialEffectsController::
    // enqueue) to route fragment reclamation through FragmentManager::reclaimFragment without the
    // hook capturing this FSM (which destroy-sweep may delete → UAF on a late posted hook).
    FragmentManager* getFragmentManager() const { return mFragmentManager; }

    // androidx FragmentStateManager.computeExpectedState (CDROID subset).
    int  computeExpectedState();
    // Re-entrancy-guarded driver: while(computeExpectedState() != mState) step. Use for the
    // normal lifecycle path (add/dispatch/setMaxLifecycle). setMaxLifecycle called from inside
    // a lifecycle callback (e.g. onViewCreated) hits the guard and returns; the outer loop's
    // next computeExpectedState() picks up the new mMaxState — no infinite recursion.
    void moveToExpectedState();
    // Drive to an explicit target state (used by remove/retain which want INITIALIZING/CREATED
    // regardless of computeExpectedState). Also re-entrancy-guarded.
    void moveToState(int explicitTarget);
    // androidx FragmentStateManager.ensureInflatedView: the <fragment>-tag inflation path.
    // A fragment inflated from a layout (mFromLayout + mInLayout) creates its view here —
    // during layout inflation, with a null container (the LayoutInflater places the returned
    // view into the XML parent itself) — instead of the regular CREATED-step route.
    void ensureInflatedView();
    // androidx SpecialEffectsController.forceCompleteAll: complete every pending/running effect op
    // for this fragment's container so awaiting-effect clamps lift and the ops retire. Used by the
    // FragmentManager teardown paths so a fragment mid-effect is not left stranded.
    void forceCompleteSpecialEffects();
    // Reclaim this fragment's per-container SpecialEffectsController (cached on the container tag,
    // see getSpecialEffectsController). Called by FragmentManager::dispatchDestroy after all effects
    // are force-completed; idempotent across FSMs that share a container.
    void destroySpecialEffectsController();
    // androidx FragmentStateManager.saveState(): gather this fragment's saved state (FragmentState
    // meta + onSaveInstanceState + SavedStateRegistry + view-hierarchy state + arguments) into one
    // FragmentState. Caller owns the result. Used by the saveBackStack teardown.
    FragmentState* saveState();
    // androidx FragmentStateManager.saveViewState(): capture mView's hierarchy state into
    // mFragment->mSavedViewState.
    void saveViewState();
    // androidx FragmentStateManager.restoreState(): re-apply a saved state onto this fragment
    // (arguments + view state; the lifecycle callbacks consume the rest when re-created).
    // Non-const: the view-state array is MOVED out (single ownership lands in
    // the fragment's mSavedViewState; the FragmentState keeps its other slices).
    void restoreState(FragmentState& state);
private:
    FragmentManager* mFragmentManager;
    Fragment* mFragment;
    // Resolved shared-element targets for the entering view (name -> view in
    // mFragment->mView's tree). Built in stepUp from the manager's pending
    // names; empty when the transaction declared none.
    std::map<std::string, View*> mSharedElements;
    int mFragmentManagerState = -1; // Fragment::INITIALIZING; mirrors FragmentManager::mCurState
    bool mMovingToState = false;    // re-entrancy guard (androidx FragmentStateManager.mMovingToState)
    void stepUp();
    void stepDown();
    SpecialEffectsController* getSpecialEffectsController();
    // The saved instance-state Bundle sliced out of mFragment->mSavedFragmentState (set on restore),
    // passed to onCreate/onCreateView/onActivityCreated (androidx FragmentStateManager). Null for a
    // freshly created fragment (no saved state).
    Bundle* savedInstanceState() const;
};

}//namespace cdroid
#endif/*__FRAGMENTSTATEMANAGER_H__*/
