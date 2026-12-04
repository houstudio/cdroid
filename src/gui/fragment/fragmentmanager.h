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
#ifndef __FRAGMENTMANAGER_H__
#define __FRAGMENTMANAGER_H__
#include <core/cdroidefs.h>
/*********************************************************************************
 * Port of androidx.fragment.app.FragmentManager (MVP). Drives Fragment lifecycle
 * via dispatchXxx -> dispatchStateChange -> moveToState -> ensureFragmentState.
 * FragmentStore/FragmentStateManager are inlined into a simplified per-fragment
 * state loop for MVP (no special-effects/animation intermediate states); they can
 * be split out later. BackStack/Transaction execution is wired in the next batch.
 *********************************************************************************/
#include <string>
#include <vector>
#include <unordered_map>
#include <memory>
#include <lifecycle/lifecycle.h>
#include <core/handler.h>
#include <fragment/fragment.h>
#include <core/callbackbase.h>
#include <fragment/fragmentstate.h>
#include <view/layoutinflater.h>
namespace cdroid{
class AttributeSet;
class LayoutInflater;
class View;
class Menu;
class MenuInflater;
class MenuItem;

class Fragment;
class FragmentHostCallback;
class FragmentContainer;
class FragmentFactory;
class FragmentTransaction;
class BackStackRecord;
class FragmentStateManager;
struct FragmentState;

class CDROID_PUBLIC_API FragmentManager{
public:
    static const int POP_BACK_STACK_INCLUSIVE = 1;

    FragmentManager();
    virtual ~FragmentManager();

    // --- host attachment + lifecycle dispatch ---
    void attachController(FragmentHostCallback* host, FragmentContainer* container, Fragment* parent);
    void dispatchStateChange(int state); // sets mCurState + drives all added fragments
    void dispatchAttach();
    void dispatchCreate();
    void dispatchViewCreated();
    void dispatchActivityCreated();
    void dispatchStart();
    void dispatchResume();
    void dispatchPause();
    void dispatchStop();
    void dispatchDestroyView();
    void dispatchDestroy();
    int getCurState() const { return mCurState; }
    bool isDestroyed() const { return mDestroyed; } // androidx FragmentManager.isDestroyed()

    // --- options-menu dispatch (androidx FragmentManager.dispatch*OptionsMenu) ---
    bool isParentMenuVisible(Fragment* parent) const; // parent is @Nullable (host Activity)
    bool dispatchCreateOptionsMenu(Menu& menu, MenuInflater& inflater);
    bool dispatchPrepareOptionsMenu(Menu& menu);
    bool dispatchOptionsItemSelected(MenuItem& item);
    bool dispatchContextItemSelected(MenuItem& item);
    void dispatchOptionsMenuClosed(Menu& menu);

    // --- transactions (BackStackRecord-backed) ---
    // A deferred commit, mirroring androidx FragmentManager: commit() enqueues a record and
    // scheduleCommit() posts mExecCommit to the host Handler; the real executeOps()+state
    // sweep runs on the next main-loop iteration (execPendingActions).
    class OpGenerator{
    public:
        virtual ~OpGenerator() = default;
        // Append this generator's BackStackRecord(s) to records and whether each is a pop.
        virtual bool generateOps(std::vector<BackStackRecord*>& records,
                                 std::vector<bool>& isRecordPop) = 0;
    };

    FragmentTransaction* beginTransaction();
    bool executePendingTransactions();
    bool popBackStackImmediate();
    bool popBackStackImmediate(const std::string& name, int flags);
    // androidx FragmentManager.popBackStackImmediate(int id, int flags) (FragmentManager.java:769-774
    // -> popBackStackState -> findBackStackIndex :2701-2709 `id >= 0 && id == bss.mIndex`): pop
    // every record above the topmost record whose back-stack entry id matches, plus that record
    // itself when POP_BACK_STACK_INCLUSIVE. Unnamed records (addToBackStack(null)) are reachable
    // ONLY by id — the name overload can never match them. androidx throws IllegalArgumentException
    // on id < 0; CDROID stays tolerant (returns false), matching the name overload's contract.
    bool popBackStackImmediate(int id, int flags);
    // androidx FragmentManager.saveBackStack/restoreBackStack/clearBackStack (in-memory, no Parcel):
    // save = pop the records named `name`, capturing each fragment's state into mSavedState, and
    // store a BackStackState in mBackStackStates[name]; restore = re-instantiate the fragments and
    // re-run the transactions forward; clear = restore then pop (discard). All synchronous (CDROID
    // single-threaded; androidx batches these as OpGenerators — same logical effect).
    bool saveBackStack(const std::string& name);
    bool restoreBackStack(const std::string& name);
    bool clearBackStack(const std::string& name);
    // Enqueue a record for deferred execution (androidx enqueueAction). Transfers ownership of
    // `action` to this FragmentManager (freed after execution, or held in mBackStack if added
    // to the back stack).
    void enqueueAction(BackStackRecord* action, bool allowStateLoss);
    // Run all pending commits synchronously now (androidx execPendingActions). Returns whether
    // anything ran. Also used as the safety valve at call sites that need a commit's effect
    // immediately (executePendingTransactions / commitNow drains).
    bool execPendingActions(bool allowStateLoss);
    // Execute a single record synchronously (androidx execSingleAction, the commitNow path):
    // drains pending first, then runs this record's ops + state sweep without enqueueing.
    void execSingleAction(BackStackRecord* action, bool allowStateLoss);
    void addBackStackState(BackStackRecord* state){ mBackStack.push_back(state); }
    // androidx FragmentManager.allocBackStackIndex (FragmentManager.java:1939-1941): monotonic,
    // never-reused back-stack entry ids. Assigned when a back-stacked record commits so
    // popBackStackImmediate(id) resolves to exactly the record commit() returned. Plain int,
    // not androidx's AtomicInteger: CDROID's FragmentManager is main-thread-only.
    int allocBackStackIndex(){ return mBackStackIndex++; }

    // --- lookups ---
    Fragment* findFragmentById(int id);
    Fragment* findFragmentByTag(const std::string& tag);
    std::vector<Fragment*> getFragments() const;
    Fragment* getPrimaryNavigationFragment() const;

    void setFragmentFactory(FragmentFactory* factory);
    FragmentFactory* getFragmentFactory() const;

    // Drives a single fragment to newState (simplified state machine for MVP).
    void moveToState(Fragment* f, int newState);
    // Cap a fragment's lifecycle at `state` (androidx FragmentManager.setMaxLifecycle): sets
    // mMaxState and re-drives so moveToState's clamp takes effect.
    void setMaxLifecycle(Fragment* f, lifecycle::Lifecycle::State state);

    FragmentHostCallback* getHost() const { return mHost; }
    Fragment* getParent() const { return mParent; }

    // androidx FragmentManager.getLayoutInflaterFactory(): the Factory2 this manager hands
    // to the host's LayoutInflater (androidx composes it as FragmentLayoutInflaterFactory,
    // whose body is onCreateView below — the <fragment> XML tag handler).
    LayoutInflater::Factory2 getLayoutInflaterFactory();
    View* onCreateView(View* parent, const std::string& name, Context* context,
                       const AttributeSet& attrs);

    // Alive-guard for posted fragment-reclaim hooks: a shared_ptr<bool> whose weak alias is captured
    // into each SEC reclaim hook. ~FragmentManager releases the shared_ptr, expiring the weak, so a
    // hook posted during navigation but fired after Activity/host teardown (FM already destroyed) is
    // a safe no-op rather than a use-after-free on this FragmentManager.
    std::shared_ptr<bool> getAlive() const { return mAlive; }
    // Reclaim a hard-removed fragment (driven to INITIALIZING, not referenced by any back-stack
    // record) once its SEC exit effect has truly ended. Idempotent via the mStateManagers sentinel.
    // Called from the SEC reclaim hook (effect-end) and the destroy-sweep; never calls back into the
    // FSM, so it cannot busy-loop.
    void reclaimFragment(Fragment* f);

    // Shared-element transition: the active BackStackRecord declares shared element names;
    // FragmentManager resolves them to target views (by transitionName) in the entering fragment.
    void setPendingSharedElementNames(const std::vector<std::string>& names){ mPendingSharedNames = names; }

    // androidx FragmentManager.saveFragmentInstanceState(Fragment): capture a live fragment's
    // state as Fragment::SavedState; null if the fragment is not yet added.
    Fragment::SavedState* saveFragmentInstanceState(Fragment* fragment);

private:
    friend class FragmentStateManager; // FSM drives the per-fragment state machine
    friend class BackStackRecord;      // records call enqueueAction/execSingleAction/generateOps

    // --- private methods ---
    // Internal fragment ops (used only by BackStackRecord.executeOps — friend). android keeps these
    // package-private; C++ has no package visibility, so private + friend BackStackRecord. External
    // code must go through FragmentTransaction, never these directly.
    void addFragment(Fragment* fragment, bool hidden);
    void removeFragment(Fragment* fragment);
    // Retain/restore a fragment across a reversible (back-stack) transaction — see .cc.
    void retainFragment(Fragment* fragment);
    void unretainFragment(Fragment* fragment);
    void showFragment(Fragment* fragment);
    void hideFragment(Fragment* fragment);
    void attachFragment(Fragment* fragment);
    void detachFragment(Fragment* fragment);
    FragmentStateManager* getOrCreateStateManager(Fragment* f);
    // --- deferred-commit machinery (androidx FragmentManager) ---
    void scheduleCommit();
    bool generateOpsForPendingActions(std::vector<BackStackRecord*>& records,
                                      std::vector<bool>& isRecordPop);
    void removeRedundantOperationsAndExecute(std::vector<BackStackRecord*>& records,
                                             std::vector<bool>& isRecordPop);
    void executeOpsTogether(std::vector<BackStackRecord*>& records,
                            std::vector<bool>& isRecordPop, int startIndex, int endIndex);
    void ensureExecReady(bool allowStateLoss);
    void cleanupExec();
    // androidx SpecialEffectsController.forceCompleteAll across this FM's containers: retire every
    // pending/running effect op so awaiting clamps lift. Called on the teardown paths so a fragment
    // mid-effect is not left stranded in mRunningOperations.
    void forceCompleteAllSpecialEffects();
    // androidx FragmentStore.mSavedState + setSavedState/getSavedState: per-fragment saved state
    // keyed by mWho. setSavedState(who, nullptr) retrieves-and-clears (returns the previous value);
    // setSavedState(who, s) stores s (returns the previous value). CDROID inlines FragmentStore here.
    FragmentState* setSavedState(const std::string& who, FragmentState* s);
    FragmentState* getSavedState(const std::string& who) const;
    static cdroid::View* findViewByTransitionName(cdroid::View* root, const std::string& name);
    // True if any record in mBackStack or mPendingActions still holds `f` in an Op (mFragment or
    // mOldFragment) — i.e. a future popBackStack will reuse this exact instance. LOAD-BEARING guard
    // for reclaimFragment: OP_REMOVE+addToBackStack drives a fragment to INITIALIZING while its record
    // still points at it, and executePopOps reuses that pointer; deleting it would UAF on pop.
    bool isFragmentReferencedByBackStack(Fragment* f) const;
    // No-GC orphan sweep for hard-removed container-less fragments (DialogFragments shown via
    // show(FragmentManager, tag)): they can never own an SEC operation, so no effect-end hook
    // ever calls reclaimFragment for them — without this sweep they leak until dispatchDestroy.
    void reclaimContainerlessOrphans();

    // --- private data ---
    /* CDROID has no GC: a destroyed Fragment stays a valid object until its
     * manager dies (the conservative floor of Java's reachability — it cannot
     * know when the last user reference drops). reclaimFragment parks the
     * object here instead of deleting it; ~FragmentManager frees the list;
     * re-activation (getOrCreateStateManager) un-parks. */
    std::vector<Fragment*> mReclaimedFragments;
    std::unordered_map<Fragment*, FragmentStateManager*> mStateManagers;
    FragmentHostCallback* mHost = nullptr;
    FragmentContainer* mContainer = nullptr;
    Fragment* mParent = nullptr;
    int mCurState = -1; // Fragment::INITIALIZING
    FragmentFactory* mFragmentFactory = nullptr;
    std::vector<Fragment*> mAdded;
    std::vector<Fragment*> mCreatedMenus; // fragments that contributed to the last options menu
    std::unordered_map<std::string, Fragment*> mActive; // who -> Fragment
    std::unordered_map<std::string, FragmentState*> mSavedState; // who -> saved state (androidx FragmentStore.mSavedState)
    std::unordered_map<std::string, BackStackState> mBackStackStates; // name -> saved back stack (androidx FragmentManager.mBackStackStates)
    std::vector<BackStackRecord*> mBackStack;
    int mBackStackIndex = 0; // next back-stack entry id (androidx allocBackStackIndex counter)
    std::vector<std::string> mPendingSharedNames;
    bool mDestroyed = false;
    bool mStateSaved = false;
    bool mStopped = true;
    bool mExecutingActions = false;                // re-entrancy guard for execPendingActions
    std::vector<BackStackRecord*> mPendingActions; // records enqueued by commit(), awaiting exec
    cdroid::Runnable mExecCommit;                  // posted to host Handler -> execPendingActions(true)
    std::vector<BackStackRecord*> mTmpRecords;     // scratch buffers for batched execution
    std::vector<bool> mTmpIsPop;
    std::shared_ptr<bool> mAlive = std::make_shared<bool>(true);  // see getAlive()
};

}//namespace cdroid
#endif
