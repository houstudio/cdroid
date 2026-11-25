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
#ifndef __FRAGMENTSTATE_H__
#define __FRAGMENTSTATE_H__
#include <core/cdroidefs.h>
/*********************************************************************************
 * Port of androidx.fragment.app.FragmentState — the per-fragment saved state used by
 * saveBackStack/restoreBackStack.
 *
 * androidx FragmentState is the structural identity (className, who, ids, lifecycle/visibility
 * flags) and is Parcelable; the user/view saved-state slices (onSaveInstanceState Bundle,
 * SavedStateRegistry state, view-hierarchy SparseArray, arguments) live in the SURROUNDING Bundle
 * that FragmentStateManager.saveState() returns and FragmentStore.mSavedState[who] stores.
 *
 * CDROID holds these in one struct because (a) BaseBundle is map<string,any> and does not nest
 * Bundles, and (b) the slice pointers (viewState, savedInstanceState, arguments) need explicit
 * ownership, which a Bundle of `any` cannot provide. The fields below named like the androidx
 * FragmentState fields are an exact 1:1 port; the trailing "saved-state slices" section is the
 * CDROID folding of that surrounding Bundle (no Parcel — in-memory only).
 *********************************************************************************/
#include <string>
#include <core/bundle.h>
#include <core/parcelable.h>
#include <core/sparsearray.h>
#include <savedstate/savedstate.h>
#include <view/abssavedstate.h>
#include <lifecycle/lifecycle.h>
namespace cdroid{

/* SparseArray<Parcelable*> stores raw pointers; a view-state array OWNS its
 * values (View::onSaveInstanceState news each Parcelable straight into the
 * container). Deleting the array alone leaks every view's SavedState
 * (valgrind printerdemo: ProgressBar/Spinner/AbsListView families) — this
 * is the single owning-delete point for that shape.
 */
inline void deleteViewStateArray(SparseArray<Parcelable*>*& arr){
    if(arr == nullptr) return;
    for(size_t i = 0; i < arr->size(); i++){
        /* View::saveHierarchyState stores the static EMPTY_STATE sentinel for
         * stateless views with ids (AOSP relies on GC) — the sentinel is never
         * owned; deleting it is an invalid free on a data symbol. */
        if (arr->valueAt(i) == &AbsSavedState::EMPTY_STATE) continue;
        delete arr->valueAt(i);
    }
    delete arr;
    arr = nullptr;
}

struct CDROID_PUBLIC_API FragmentState{
    // --- androidx FragmentState fields (FragmentState.java:29-43), exact port ---
    std::string className;
    std::string who;
    bool fromLayout = false;
    bool inDynamicContainer = false;
    int fragmentId = 0;
    int containerId = 0;
    std::string tag;
    bool retainInstance = false;
    bool removing = false;
    bool detached = false;
    bool hidden = false;
    lifecycle::Lifecycle::State maxLifecycleState = lifecycle::Lifecycle::State::RESUMED;
    std::string targetWho;
    int targetRequestCode = 0;
    bool userVisibleHint = true;

    // --- CDROID saved-state slices (androidx packs these into the surrounding Bundle keyed by
    //     FRAGMENT_STATE_KEY / SAVED_INSTANCE_STATE_KEY / REGISTRY_STATE_KEY / VIEW_STATE_KEY /
    //     ARGUMENTS_KEY). Owned by this struct. ---
    SparseArray<Parcelable*>* viewState = nullptr;        // mView->saveHierarchyState
    Bundle* savedInstanceState = nullptr;                  // fragment.onSaveInstanceState
    savedstate::SavedState registryState;                  // SavedStateRegistry performSave
    Bundle* arguments = nullptr;                           // mArguments (owned copy)

    FragmentState() = default;
    ~FragmentState(){
        deleteViewStateArray(viewState);   // owns the SavedState values (see fragment.h)
        delete savedInstanceState;
        delete arguments;
    }
    FragmentState(const FragmentState&) = delete;
    FragmentState& operator=(const FragmentState&) = delete;
};

// Port of androidx.fragment.app.BackStackRecordState — one saved transaction's ops. CDROID stores
// the op list directly (no Parcel). Built from a BackStackRecord at save time; used to rebuild a
// BackStackRecord at restore time (the per-op fragment resolved by mWho against re-created fragments).
struct CDROID_PUBLIC_API BackStackRecordState{
    struct CDROID_PUBLIC_API OpState{
        int cmd = 0;                                       // FragmentTransaction OP_* code
        std::string fragmentWho;                           // mWho of the op's fragment ("" if none)
        int enterAnim = 0, exitAnim = 0, popEnterAnim = 0, popExitAnim = 0;
        lifecycle::Lifecycle::State currentMaxState = lifecycle::Lifecycle::State::RESUMED;
        lifecycle::Lifecycle::State oldMaxState     = lifecycle::Lifecycle::State::RESUMED;
    };
    std::vector<OpState> ops;
    std::string name;                                       // addToBackStack name
};

// Port of androidx.fragment.app.BackStackState — a saved back-stack chain: the mWho of every
// fragment touched + the ordered transactions. Held in FragmentManager.mBackStackStates[name].
struct CDROID_PUBLIC_API BackStackState{
    std::vector<std::string> fragmentWhos;
    std::vector<BackStackRecordState> transactions;
};

}//namespace cdroid
#endif/*__FRAGMENTSTATE_H__*/
