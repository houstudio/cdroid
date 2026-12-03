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
#include <fragment/fragmentmanager.h>
#include <fragment/fragment.h>
#include <fragment/fragmenthostcallback.h>
#include <fragment/fragmentcontainer.h>
#include <fragment/fragmentfactory.h>
#include <fragment/fragmenttransaction.h>
#include <fragment/backstackrecord.h>
#include <fragment/fragmentstatemanager.h>
#include <fragment/fragmentstate.h>
#include <fragment/fragmentanim.h>
#include <fragment/fragmenttransitionimpl.h>
#include <transition/transitionmanager.h>
#include <animation/animation.h>
#include <transition/transitionmanager.h>
#include <transition/fade.h>
#include <transition/changebounds.h>
#include <view/view.h>
#include <view/viewgroup.h>
#include <view/layoutinflater.h>
#include <core/attributeset.h>
#include <algorithm>
#include <stdexcept>
#include <porting/cdlog.h>

namespace cdroid{

FragmentManager::FragmentManager(){
    // mExecCommit is assigned exactly once and never rebound. Runnable identity is its shared
    // Functor pointer (CallbackBase::operator==), and Handler::removeCallbacks matches posted
    // runnables by that pointer — a stable identity is required for dedup (R4).
    mExecCommit = [this]{ execPendingActions(true); };
    // androidx FragmentManager: the default factory (Class.forName instantiation replaced
    // by the registry). Owned — setFragmentFactory() replaces it and transfers ownership.
    mFragmentFactory = new FragmentFactory();
}

FragmentManager::~FragmentManager(){
    LOGD("FragmentManager %p Destroied",this);
    delete mFragmentFactory; // owned (default-constructed or setFragmentFactory-transferred)
    for(BackStackRecord* r : mBackStack) delete r;
    mBackStack.clear();
    // Pending records are owned by this FM (commit transferred ownership); free any that never
    // executed.
    for(BackStackRecord* r : mPendingActions) delete r;
    mPendingActions.clear();
    // CDROID has no GC: FM owns every Fragment it added (mActive/mAdded/mStateManagers). The
    // BackStackRecords (which may hold Fragment* in op.mFragment for pop) are deleted above, so
    // those pointers are defunct. mStateManagers keys are exactly the not-yet-reclaimed fragments
    // (added / retained / removed-but-effect-pending); reclaimFragment erased the rest into the
    // parked list (freed below), so deleting each key here is sole-owner — no double-free.
    // ~Fragment does NOT delete
    // mView (reclaimed by the effect-end path / the host window's view-tree teardown). Deleting
    // NavHostFragment runs ~NavHostFragment -> deletes NavController -> ~NavController deletes
    // mGraph, releasing the whole nav chain at exit.
    mDestroyed = true;   // block re-entrant transaction execution while the
                         // fragment destructors below run (TimerFragment's
                         // setAdapter(null) re-enters executePendingTransactions)
    for(auto& kv : mStateManagers){
        delete kv.second;  // FragmentStateManager
        delete kv.first;   // Fragment
    }
    mStateManagers.clear();
    // Parked (reclaimed) fragments: freed now, so a running app still holding one is safe until
    // its manager dies, and nothing leaks past the host.
    for(Fragment* f : mReclaimedFragments) delete f;
    mReclaimedFragments.clear();
    mAdded.clear();
    mActive.clear();
    // Per-fragment saved state (androidx FragmentStore.mSavedState) — owned by this FM.
    for(auto& kv : mSavedState) delete kv.second;
    mSavedState.clear();
}

void FragmentManager::attachController(FragmentHostCallback* host, FragmentContainer* container, Fragment* parent){
    mHost = host;
    mContainer = container;
    mParent = parent;
    // androidx instanceof probes for ViewModelStoreOwner / SavedStateRegistryOwner /
    // OnBackPressedDispatcherOwner / FragmentOnAttachListener are deferred until the
    // corresponding host interfaces are wired on FragmentActivity (stage 2b-5).
}

// androidx FragmentManager.saveFragmentInstanceState: capture a live fragment's state
// as Fragment.SavedState for later re-application (FragmentStatePagerAdapter et al).
Fragment::SavedState* FragmentManager::saveFragmentInstanceState(Fragment* fragment){
    if (fragment->mState > Fragment::INITIALIZING) {
        // Upstream looks up only and throws on a fragment not currently in this
        // manager (FragmentManager.java:1466-1474); the port's documented
        // tolerance (header: "null if not yet added") returns null instead.
        // Never mint an FSM here — a cross-manager save would park an orphan
        // in mStateManagers for this manager's lifetime.
        auto it = mStateManagers.find(fragment);
        if (it != mStateManagers.end()) {
            return new Fragment::SavedState(it->second->saveState());
        }
    }
    return nullptr;
}

FragmentStateManager* FragmentManager::getOrCreateStateManager(Fragment* f){
    auto it = mStateManagers.find(f);
    if(it != mStateManagers.end()) return it->second;
    // Re-activation un-parks: a fragment minting a fresh FSM hands its
    // ownership back to mStateManagers, or ~FM would delete it twice
    // (map loop + parked loop).
    mReclaimedFragments.erase(std::remove(mReclaimedFragments.begin(),
            mReclaimedFragments.end(), f), mReclaimedFragments.end());
    FragmentStateManager* fsm = new FragmentStateManager(this, f);
    fsm->setFragmentManagerState(mCurState);
    mStateManagers[f] = fsm;
    return fsm;
}

// --- lifecycle dispatch (host -> FM -> each added fragment) ---
void FragmentManager::dispatchStateChange(int state){
    // androidx FragmentManager.dispatchStateChange: guard the sweep so commits issued inside
    // lifecycle callbacks enqueue rather than re-enter, then drain pending at the end (at the new
    // state). Draining in dispatch also makes deferred constructor-time commits converge: the
    // first dispatch drains them instead of depending on the posted mExecCommit firing at the
    // right mCurState (which would otherwise add fragments at INITIALIZING).
    mExecutingActions = true;
    mCurState = state;
    /* androidx FragmentStore.dispatchStateChange drives EVERY active
     * FragmentStateManager; the port iterated mAdded only, so RETAINED
     * fragments (an OP_REPLACE-displaced fragment parked at CREATED for
     * pop-restore) never received the destroy transition — dispatchDestroy's
     * sweep then refused them (reclaimFragment requires INITIALIZING) and
     * ~FragmentManager's sole-owner delete skipped performDestroy/
     * performDetach: no onDestroy, ever (the P12 purge hole; every
     * "unregister in onDestroy" contract dangles on this path). Driving all
     * FSMs is safe for normal transitions too: computeExpectedState caps
     * non-added fragments at CREATED, and the INITIALIZING pass steps every
     * state down the full ladder.
     * Snapshot first (dispatchDestroy's idiom): a lifecycle callback that
     * commitNow()s can insert into mStateManagers mid-drive (execSingleAction
     * bypasses the mExecutingActions guard) — an FSM created during this
     * pass simply rides the next dispatch. The mFragmentManager filter keeps
     * a lazily-created FSM for a FOREIGN manager's fragment (a
     * saveFragmentInstanceState caller's) from being double-driven. */
    std::vector<FragmentStateManager*> managers;
    managers.reserve(mStateManagers.size());
    for(auto& kv : mStateManagers){
        if(kv.second && kv.first->mFragmentManager == this) managers.push_back(kv.second);
    }
    for(FragmentStateManager* fsm : managers){
        fsm->setFragmentManagerState(state);
        fsm->moveToExpectedState();
    }
    mExecutingActions = false;
    execPendingActions(true);
}

void FragmentManager::dispatchAttach(){
    dispatchStateChange(Fragment::ATTACHED);
}

void FragmentManager::dispatchCreate(){
    dispatchStateChange(Fragment::CREATED);
}

void FragmentManager::dispatchViewCreated(){
    dispatchStateChange(Fragment::VIEW_CREATED);
}

void FragmentManager::dispatchActivityCreated(){
    dispatchStateChange(Fragment::ACTIVITY_CREATED);
}

void FragmentManager::dispatchStart(){
    mStopped = false;
    dispatchStateChange(Fragment::STARTED);
}

void FragmentManager::dispatchResume(){
    dispatchStateChange(Fragment::RESUMED);
}

void FragmentManager::dispatchPause(){
    dispatchStateChange(Fragment::STARTED);
}

void FragmentManager::dispatchStop(){
    mStopped = true; 
    dispatchStateChange(Fragment::ACTIVITY_CREATED);
}

void FragmentManager::dispatchDestroyView(){
    // Retire any in-flight special-effects ops before tearing views down, so a fragment mid-effect
    // does not strand its op in mRunningOperations and hold the awaiting clamp (androidx
    // SpecialEffectsController.forceCompleteAll on destroy).
    forceCompleteAllSpecialEffects();
    dispatchStateChange(Fragment::CREATED);
}

void FragmentManager::dispatchDestroy(){
    mDestroyed = true;
    forceCompleteAllSpecialEffects();
    // Reclaim the per-container SpecialEffectsControllers cached on container tags (androidx relies
    // on GC). Done here while fragments still reference their containers — INITIALIZING below
    // detaches them; the SEC_TAG delete is idempotent across FSMs sharing one container.
    for(auto& kv : mStateManagers){
        if(kv.second) kv.second->destroySpecialEffectsController();
    }
    dispatchStateChange(Fragment::INITIALIZING);
    // Destroy-sweep: reclaim every irreversibly-destroyed fragment (INITIALIZING + not held by a
    // back-stack record). endTransitions (inside forceCompleteAllSpecialEffects) synchronously ended
    // the running clones and POSTED the view-delete + reclaim hooks; those posts fire later and are
    // made no-op by the mStateManagers sentinel (reclaimFragment's find(f)==end after this sweep) and
    // the mAlive weak guard (if the FM is destroyed first). Snapshot the keys first — reclaimFragment
    // erases the very map being iterated.
    std::vector<Fragment*> snapshot;
    snapshot.reserve(mStateManagers.size());
    for(auto& kv : mStateManagers) snapshot.push_back(kv.first);
    for(Fragment* f : snapshot) reclaimFragment(f);
}

void FragmentManager::forceCompleteAllSpecialEffects(){
    // One SEC per container; forceCompleteAll is idempotent, so dedup is optional — call it for
    // every active fragment's container (redundant calls on a shared SEC are no-ops).
    for(auto& kv : mActive){
        Fragment* f = kv.second;
        if(!f || !f->mContainer) continue;
        // Force any running Transition clone (and its animators) on this container to end BEFORE the
        // SEC completes. Without this, a clone's animators (e.g. the Fade's transitionAlpha Object-
        // Animator) keep running during Activity destroy; the overlay/container teardown then frees
        // the animating view while the animator still dereferences it -> UAF. endTransitions runs
        // forceToEnd on every running transition on this sceneRoot.
        TransitionManager::endTransitions(f->mContainer);
        if(FragmentStateManager* fsm = getOrCreateStateManager(f)){
            fsm->forceCompleteSpecialEffects();
        }
    }
}

// androidx FragmentStore.setSavedState: store-or-remove-and-return. setSavedState(who, nullptr) is
// the retrieve-and-clear used by BackStackState.instantiate on restore; setSavedState(who, s) stores
// s and returns the previous value (nullptr if none). FM takes ownership of stored FragmentState.
FragmentState* FragmentManager::setSavedState(const std::string& who, FragmentState* s){
    if(s != nullptr){
        FragmentState* prev = nullptr;
        auto it = mSavedState.find(who);
        if(it != mSavedState.end()) prev = it->second;
        mSavedState[who] = s;
        return prev;
    }
    FragmentState* prev = nullptr;
    auto it = mSavedState.find(who);
    if(it != mSavedState.end()){ prev = it->second; mSavedState.erase(it); }
    return prev;
}

FragmentState* FragmentManager::getSavedState(const std::string& who) const{
    auto it = mSavedState.find(who);
    return it != mSavedState.end() ? it->second : nullptr;
}

// --- internal fragment ops ---
void FragmentManager::addFragment(Fragment* f, bool hidden){
    if(!f) return;
    if(mActive.count(f->mWho)) return;
    f->mFragmentManager = this;
    f->mHost = mHost;
    f->mParentFragment = mParent; // nested: set when this FM is a childFragmentManager (parent = NavHostFragment)
    f->mAdded = true;
    f->mHidden = hidden;
    // Resolve the container ViewGroup fragments inflate into / are added to. androidx
    // FragmentManager.getFragmentContainer resolves a container ONLY for a real container id
    // (mContainerId > 0); a container-less fragment (DialogFragment via add(fragment, tag),
    // mContainerId == 0) stays null. Without the guard the lookup runs findViewById(0) and binds
    // an arbitrary id-less view as mContainer — that view dies with e.g. RecycledViewPool::clear
    // and the FSM's mContainer dangles (destroySpecialEffectsController getTag UAF).
    f->mContainer = (mContainer && f->mContainerId > 0)
        ? dynamic_cast<cdroid::ViewGroup*>(mContainer->onFindViewById(f->mContainerId)) : nullptr;
    mAdded.push_back(f);
    mActive[f->mWho] = f;
    FragmentStateManager* fsm = getOrCreateStateManager(f);
    fsm->setFragmentManagerState(mCurState);
    fsm->moveToExpectedState();
}

// --- <fragment> XML tag inflation (androidx FragmentLayoutInflaterFactory) ---
LayoutInflater::Factory2 FragmentManager::getLayoutInflaterFactory(){
    // androidx FragmentManager.mLayoutInflaterFactory (a FragmentLayoutInflaterFactory holding
    // this manager). CDROID composes the same thing from onCreateView directly.
    return [this](View* parent, const std::string& name, Context* context,
                  const AttributeSet& attrs) -> View* {
        return onCreateView(parent, name, context, attrs);
    };
}

View* FragmentManager::onCreateView(View* parent, const std::string& name, Context* context,
                                     const AttributeSet& attrs){
    // androidx FragmentLayoutInflaterFactory.onCreateView, verbatim structure. The
    // FragmentContainerView fast path is omitted (CDROID has no FragmentContainerView yet).
    if(name.compare("fragment") != 0) return nullptr;

    std::string fname = attrs.getClassAttribute();
    if(fname.empty()) fname = attrs.getAttributeValue("", "name");
    const int id = attrs.getIdAttributeResourceValue(cdroid::View::NO_ID);
    const std::string tag = attrs.getAttributeValue("", "tag");

    if(fname.empty() || !FragmentFactory::isFragmentClass(fname)){
        // Not a class registered with the FragmentFactory — let normal inflation proceed
        // (androidx: "let the device's framework handle it").
        return nullptr;
    }

    const int containerId = parent ? parent->getId() : cdroid::View::NO_ID;
    if(containerId == cdroid::View::NO_ID && id == cdroid::View::NO_ID && tag.empty()){
        throw std::invalid_argument(attrs.getPositionDescription()
            + ": Must specify unique android:id, android:tag, or have a parent with an id for "
            + fname);
    }

    // If we restored from a previous state, we may already have instantiated this
    // fragment from the state and should use that instance instead of making a new one.
    Fragment* fragment = (id != cdroid::View::NO_ID) ? findFragmentById(id) : nullptr;
    if(fragment == nullptr && !tag.empty()) fragment = findFragmentByTag(tag);
    if(fragment == nullptr && containerId != cdroid::View::NO_ID) fragment = findFragmentById(containerId);

    FragmentStateManager* fragmentStateManager = nullptr;
    if(fragment == nullptr){
        fragment = getFragmentFactory()->instantiate(fname);
        fragment->mFromLayout = true;
        fragment->mFragmentId = id != 0 ? id : containerId;
        fragment->mContainerId = containerId;
        if (tag.empty()) { delete fragment->mTag; fragment->mTag = nullptr; }  // lazy slot: empty == null
        else { if (!fragment->mTag) fragment->mTag = new std::string(); *fragment->mTag = tag; }
        fragment->mInLayout = true;
        fragment->mFragmentManager = this;
        fragment->mHost = mHost;
        // androidx passes fragment.mSavedFragmentState's inner bundle; a fresh inflate
        // (no restore) has none. CDROID onInflate takes the raw state pointer.
        fragment->onInflate(context, const_cast<AttributeSet*>(&attrs),
                            fragment->mSavedFragmentState ? fragment->mSavedFragmentState->savedInstanceState : nullptr);
        // androidx: fragmentStateManager = mFragmentManager.addFragment(fragment) —
        // registers without driving. CDROID's addFragment also drives one
        // moveToExpectedState (harmless: idempotent, and <fragment> fragments are
        // steered through ensureInflatedView by the FSM's CREATED step).
        addFragment(fragment, false);
        fragmentStateManager = getOrCreateStateManager(fragment);
    } else if(fragment->mInLayout){
        // A fragment already exists and it is not one we restored from previous state.
        throw std::invalid_argument(attrs.getPositionDescription()
            + ": Duplicate id 0x" + std::to_string(id) + ", tag " + tag
            + ", or parent id 0x" + std::to_string(containerId)
            + " with another fragment for " + fname);
    } else {
        // This fragment was retained from a previous instance; get it going now.
        fragment->mInLayout = true;
        fragment->mFragmentManager = this;
        fragment->mHost = mHost;
        fragment->onInflate(context, const_cast<AttributeSet*>(&attrs),
                            fragment->mSavedFragmentState ? fragment->mSavedFragmentState->savedInstanceState : nullptr);
        fragmentStateManager = getOrCreateStateManager(fragment);
    }

    // Explicitly set the container for the fragment as we already know the parent that
    // the fragment will be added to by the LayoutInflater.
    fragment->mContainer = dynamic_cast<cdroid::ViewGroup*>(parent);

    // The <fragment> tag is the one case where we:
    // 1) Move the Fragment to CREATED even if the FragmentManager isn't yet CREATED
    fragmentStateManager->moveToExpectedState();
    // 2) Create the Fragment's view despite not always moving to ACTIVITY_CREATED
    fragmentStateManager->ensureInflatedView();

    if(fragment->mView == nullptr){
        throw std::runtime_error("Fragment " + fname + " did not create a view.");
    }
    if(id != 0){
        fragment->mView->setId(id);
    }
    // androidx also mirrors the fragment tag onto the view (mView.setTag(tag)) — CDROID
    // View tags are void*-keyed with no string variant; findFragmentByTag goes through
    // this manager's registry instead, so the mirror is skipped.

    // Fragments added via the <fragment> tag cannot move above VIEW_CREATED during
    // inflation. Instead, wait for the view to be attached to the window and its parent
    // view and drive the state machine at that point (androidx OnAttachStateChangeListener).
    FragmentStateManager* fsm = fragmentStateManager;
    std::weak_ptr<bool> alive = mAlive;
    cdroid::View::OnAttachStateChangeListener listener;
    listener.onViewAttachedToWindow = [fsm, alive](cdroid::View&){
        if(alive.expired()) return; // FragmentManager destroyed — nothing left to drive
        fsm->moveToExpectedState();
        fsm->forceCompleteSpecialEffects();
    };
    listener.onViewDetachedFromWindow = [](cdroid::View&){};
    fragment->mView->addOnAttachStateChangeListener(listener);
    return fragment->mView;
}

void FragmentManager::removeFragment(Fragment* f){
    if(!f) return;
    f->mRemoving = true;
    f->mAdded = false;
    if(FragmentStateManager* fsm = getOrCreateStateManager(f)) fsm->moveToState(Fragment::INITIALIZING);
    mAdded.erase(std::remove(mAdded.begin(), mAdded.end(), f), mAdded.end());
    mActive.erase(f->mWho);
    f->mFragmentManager = nullptr;
    f->mHost = nullptr;
    // NOTE: the fragment instance is intentionally NOT deleted here. android reclaims it via GC once
    // unreachable (after DESTROYED); CDROID has no GC, but deleting synchronously in removeFragment
    // UAFs: SEC Operations (FragmentStateManagerOperation) hold a copy of the FSM, and an exit
    // AnimationEffect's onAnimationEnd (posted async) calls completeEffect->complete->fsm->
    // moveToExpectedState after this returns — if we deleted the fragment/FSM now that callback
    // would dereference freed memory (observed: getSpecialEffectsController->mContainer dangling).
    // Reclamation instead: container-ed fragments via the SEC effect-end hook (TransitionEffect /
    // AnimationEffect end); container-less fragments (DialogFragments, which can never own an SEC
    // operation) via reclaimContainerlessOrphans() at the end of the exec/pop paths.
}

// Effect-end-gated reclamation of a hard-removed Fragment instance (CDROID has no GC). Called from
// the SEC reclaim hook (TransitionEffect clone-end / AnimationEffect anim-end) once the exit effect
// has truly finished, and from the dispatchDestroy destroy-sweep. Idempotent and UAF-safe:
void FragmentManager::reclaimFragment(Fragment* f){
    if(!f) return;
    // Sentinel: no FragmentStateManager ⇒ already reclaimed (e.g. by the destroy-sweep) or never
    // added. unordered_map::find compares pointer VALUES only (no deref of a possibly-freed f), so a
    // late posted hook reaching us after the sweep is a safe no-op.
    auto it = mStateManagers.find(f);
    if(it == mStateManagers.end()) return;
    // Only irreversibly-destroyed fragments (driven to INITIALIZING, performDetach done) qualify.
    // Retained fragments sit at CREATED and must survive — a future pop reuses the instance.
    if(f->mState != Fragment::INITIALIZING) return;
    // LOAD-BEARING: a back-stack record may still hold this exact pointer. OP_REMOVE+addToBackStack
    // reaches INITIALIZING while its record lives, and executePopOps reuses the pointer via addFragment
    // — deleting would UAF on the next pop.
    if(isFragmentReferencedByBackStack(f)) return;
    FragmentStateManager* fsm = it->second;
    mStateManagers.erase(it);
    delete fsm;  // ~FragmentStateManager is compiler-generated; it does NOT delete mFragment.
    mActive.erase(f->mWho);  // defensive (removeFragment already erased for the hard-remove path)
    mAdded.erase(std::remove(mAdded.begin(), mAdded.end(), f), mAdded.end());
    // Else the next dispatchCreateOptionsMenu calls onDestroyOptionsMenu on freed memory.
    mCreatedMenus.erase(std::remove(mCreatedMenus.begin(), mCreatedMenus.end(), f), mCreatedMenus.end());
    // NOTE: deliberately does NOT touch f->mView. ~Fragment doesn't either, and by now mView is
    // already null (stepDown VIEW_CREATED clears it) or reclaimed by the same effect-end path that
    // invoked this hook. Never calls back into the FSM — no busy-loop, no synchronous-completeEffect
    // invariant violation.
    // AOSP parity on lifetime: Java's Fragment dies only when unreachable (GC). The port cannot
    // prove unreachability, so the object is parked here and freed with the manager instead of
    // deleted eagerly — an app/test reference to a torn-down fragment stays valid (ASan: the
    // fragment_tests BasicLifecycle body read a reclaimed CountingFragment).
    mReclaimedFragments.push_back(f);
    // The park is deliberately BOUNDED: it is a short liveness grace for stragglers, not a
    // lifetime guarantee. A dialog-heavy app mints one DialogFragment per open/close
    // (DialogFragments reclaim through reclaimContainerlessOrphans), and an unbounded park shows
    // up as a slow malloc InUse climb - ~2.6KB per dismissed dialog, preferencedemo +3MB/h under
    // --auto-test. The oldest parked objects are the least likely to be read by a straggler, so
    // keep only the most recent few and free the rest.
    static constexpr size_t kMaxParkedFragments = 16;
    while (mReclaimedFragments.size() > kMaxParkedFragments) {
        delete mReclaimedFragments.front();
        mReclaimedFragments.erase(mReclaimedFragments.begin());
    }
}

bool FragmentManager::isFragmentReferencedByBackStack(Fragment* f) const {
    if(!f) return false;
    auto recordHolds = [f](const BackStackRecord* r) -> bool {
        for(const auto& op : r->getOps()){
            if(op.mFragment == f || op.mOldFragment == f) return true;
        }
        return false;
    };
    for(const BackStackRecord* r : mBackStack) if(recordHolds(r)) return true;
    // mPendingActions: records enqueued by commit() but not yet executed — a future pop could reuse
    // the pointer once they run. Small window, but scanning it keeps the guard sound.
    for(const BackStackRecord* r : mPendingActions) if(recordHolds(r)) return true;
    return false;
}

// Hard-removed container-less fragments have no reclamation path of their own: removeFragment
// deliberately defers the delete to the SEC effect-end hook, but getSpecialEffectsController
// returns null without a container — a DialogFragment added via add(fragment, tag) never gets an
// operation, so the hook never fires and the fragment (+ its FragmentStateManager) sits in
// mStateManagers until the dispatchDestroy destroy-sweep. In a long soak that is one leaked
// fragment per dialog open/close (e.g. every ListPreferenceDialogFragment). The guards together
// mean "irreversibly removed, nothing can still reach it":
//   mRemoving     — went through removeFragment (not a fresh pre-add instance, not a detach)
//   INITIALIZING  — fully stepped down (not a retainFragment instance parked at CREATED)
//   not in mActive — dropped from the live registry (not merely added-but-lagging the FM state)
//   no container  — no SEC operation / exit effect can still hold it (the deferred-delete reason)
//   not back-stack-referenced — no future pop reuses this exact instance
// reclaimFragment re-checks its own sentinels, so this is idempotent with the destroy-sweep.
void FragmentManager::reclaimContainerlessOrphans(){
    std::vector<Fragment*> orphans;
    for(auto& kv : mStateManagers){
        Fragment* f = kv.first;
        if(f->mRemoving && f->mState == Fragment::INITIALIZING && f->mContainer == nullptr
           && !mActive.count(f->mWho) && !isFragmentReferencedByBackStack(f)){
            orphans.push_back(f);
        }
    }
    for(Fragment* f : orphans) reclaimFragment(f);
}

// Retain a fragment removed by a *reversible* (added-to-back-stack) transaction. androidx
// does NOT destroy such a fragment: it tears down the view but keeps the instance (and its
// LifecycleRegistry, held at CREATED) in mActive so popBackStack can restore it. Destroying
// it would drive the registry to DESTROYED, which can never be advanced again — the exact
// crash "State is DESTROYED and cannot be moved to a new state" on pop.
void FragmentManager::retainFragment(Fragment* f){
    if(!f) return;
    f->mRemoving = true;
    f->mAdded = false;
    if(FragmentStateManager* fsm = getOrCreateStateManager(f)) fsm->moveToState(Fragment::CREATED);
    mAdded.erase(std::remove(mAdded.begin(), mAdded.end(), f), mAdded.end());
    // deliberately kept in mActive with mFragmentManager/mHost intact so pop can restore it
}

// Re-add a fragment retained by retainFragment when its back-stack record is popped.
// It is already in mActive (never dropped); just re-insert into mAdded and walk it back up
// to the FragmentManager's current state (onCreateView rebuilds the view; onCreate is NOT
// re-invoked — the fragment stayed at CREATED).
void FragmentManager::unretainFragment(Fragment* f){
    if(!f) return;
    f->mRemoving = false;
    f->mAdded = true;
    f->mFragmentManager = this;
    f->mHost = mHost;
    f->mContainer = (mContainer && f->mContainerId > 0)   // getFragmentContainer: cid > 0 only
        ? dynamic_cast<cdroid::ViewGroup*>(mContainer->onFindViewById(f->mContainerId)) : nullptr;
    mAdded.push_back(f);
    FragmentStateManager* fsm = getOrCreateStateManager(f);
    fsm->setFragmentManagerState(mCurState);
    fsm->moveToExpectedState();
}

void FragmentManager::showFragment(Fragment* f){
    if(!f) return;
    f->mHidden = false;
    f->mHiddenChanged = true;
    if(f->mView) f->mView->setVisibility(cdroid::View::VISIBLE);
}

void FragmentManager::hideFragment(Fragment* f){
    if(!f) return;
    f->mHidden = true;
    f->mHiddenChanged = true;
    if(f->mView) f->mView->setVisibility(cdroid::View::GONE);
}

void FragmentManager::attachFragment(Fragment* f){
    if(!f) return;
    f->mDetached = false;
    // The detach cap in FragmentStateManager::computeExpectedState froze this
    // fragment at CREATED (view destroyed). Lifting it must re-drive the FSM so
    // the view is re-created (androidx: attach() re-adds and re-creates views).
    getOrCreateStateManager(f)->moveToExpectedState();
}

void FragmentManager::detachFragment(Fragment* f){
    if(!f) return;
    f->mDetached = true;
    // No manual view removal here: the DETACHED cap in computeExpectedState
    // steps the fragment down through the normal path, whose DESTROY_VIEW step
    // removes the view from the container (SpecialEffects included).
    getOrCreateStateManager(f)->moveToExpectedState();
}

// Drive a fragment to newState. Delegates to its FragmentStateManager (explicit target,
// used by remove/retain and any legacy caller; the normal lifecycle path goes through
// FSM.moveToExpectedState / computeExpectedState instead).
void FragmentManager::moveToState(Fragment* f, int newState){
    if(!f) return;
    getOrCreateStateManager(f)->moveToState(newState);
}

void FragmentManager::setMaxLifecycle(Fragment* f, lifecycle::Lifecycle::State state){
    if(!f) return;
    f->mMaxState = state;
    // Re-drive via FSM: computeExpectedState folds in the new mMaxState. The mMovingToState guard
    // makes this safe even when called from inside a lifecycle callback (e.g. onViewCreated).
    getOrCreateStateManager(f)->moveToExpectedState();
}

// --- lookups ---
Fragment* FragmentManager::findFragmentById(int id){
    for(Fragment* f : mAdded){ if(f && f->mFragmentId == id) return f; }
    return nullptr;
}

Fragment* FragmentManager::findFragmentByTag(const std::string& tag){
    for(Fragment* f : mAdded){ if(f && f->mTag && *f->mTag == tag) return f; }
    return nullptr;
}

std::vector<Fragment*> FragmentManager::getFragments() const{ return mAdded; }

// --- options-menu dispatch (androidx FragmentManager.dispatch*OptionsMenu) ---
bool FragmentManager::isParentMenuVisible(Fragment* parent) const{
    // androidx: parent == null (host Activity) -> true; else parent.isMenuVisible().
    if(parent == nullptr) return true;
    return parent->isMenuVisible();
}

bool FragmentManager::dispatchCreateOptionsMenu(Menu& menu, MenuInflater& inflater){
    if(mCurState < Fragment::CREATED) return false;
    bool show = false;
    std::vector<Fragment*> newMenus;
    for(Fragment* f : getFragments()){
        if(f && isParentMenuVisible(f->getParentFragment()) && f->performCreateOptionsMenu(menu, inflater)){
            show = true;
            newMenus.push_back(f);
        }
    }
    // Notify fragments that contributed last time but no longer do. Snapshot first:
    // onDestroyOptionsMenu may invalidateOptionsMenu() re-entrantly (CDROID rebuilds
    // synchronously), which rebinds mCreatedMenus mid-walk (androidx rebinds the
    // field; GC keeps the old list alive — lost clone restored here).
    std::vector<Fragment*> createdMenus = mCreatedMenus;
    for(Fragment* f : createdMenus){
        bool still = false;
        for(Fragment* n : newMenus){ if(n == f){ still = true; break; } }
        if(!still) f->onDestroyOptionsMenu();
    }
    mCreatedMenus = newMenus;
    return show;
}

bool FragmentManager::dispatchPrepareOptionsMenu(Menu& menu){
    if(mCurState < Fragment::CREATED) return false;
    bool show = false;
    for(Fragment* f : getFragments()){
        if(f && isParentMenuVisible(f->getParentFragment()) && f->performPrepareOptionsMenu(menu)){
            show = true;
        }
    }
    return show;
}

bool FragmentManager::dispatchOptionsItemSelected(MenuItem& item){
    if(mCurState < Fragment::CREATED) return false;
    for(Fragment* f : getFragments()){
        if(f && f->performOptionsItemSelected(item)) return true;
    }
    return false;
}

bool FragmentManager::dispatchContextItemSelected(MenuItem& item){
    if(mCurState < Fragment::CREATED) return false;
    for(Fragment* f : getFragments()){
        if(f && f->performContextItemSelected(item)) return true;
    }
    return false;
}

void FragmentManager::dispatchOptionsMenuClosed(Menu& menu){
    if(mCurState < Fragment::CREATED) return;
    for(Fragment* f : getFragments()){
        if(f) f->performOptionsMenuClosed(menu);
    }
}

Fragment* FragmentManager::getPrimaryNavigationFragment() const{
    // MVP: not tracked yet.
    return nullptr;
}

void FragmentManager::setFragmentFactory(FragmentFactory* factory){
    /* Guarded takeover (the dtor deletes the factory, incl. the
     * default-constructed one - survey cat-1): free the displaced factory. */
    if (mFragmentFactory != factory) {
        delete mFragmentFactory;
    }
    mFragmentFactory = factory;
}

FragmentFactory* FragmentManager::getFragmentFactory() const{
    return mFragmentFactory;
}

// --- transactions (BackStackRecord-backed) ---
FragmentTransaction* FragmentManager::beginTransaction(){
    return new BackStackRecord(this);
}

bool FragmentManager::executePendingTransactions(){
    if (mDestroyed) return false;   // androidx mDestroyed guard: no
                                    // transaction executes once teardown began
    return execPendingActions(true);
}

bool FragmentManager::popBackStackImmediate(){
    // Drain pending forward commits first so records added via addToBackStack have landed in
    // mBackStack before we pop the top (androidx popBackStackImmediate: execPendingActions first).
    execPendingActions(false);
    // androidx mDestroyed guard: a pop driven from inside the destroy sweep
    // (Fragment teardown callbacks) must not execute ops; gate BEFORE the
    // pop so the record stays listed for the dtor's cleanup.
    if (mDestroyed) return false;
    if(mBackStack.empty()) return false;
    BackStackRecord* record = mBackStack.back();
    mBackStack.pop_back();
    record->executePopOps();
    delete record;
    reclaimContainerlessOrphans(); // a popped ADD removes container-less fragments with no hook
    return true;
}

bool FragmentManager::popBackStackImmediate(const std::string& name, int flags){
    // androidx FragmentManager.popBackStackState(name, id, flags): pop every record above the
    // topmost record whose name matches `name`; if POP_BACK_STACK_INCLUSIVE, pop that record too.
    // A name that was never addToBackStack'd (e.g. the FragmentNavigator initial fragment) is not
    // found → return false (no-op), which is exactly what lets the initial fragment linger.
    execPendingActions(false);
    if(mBackStack.empty()) return false;
    int index = -1;
    for(int i = (int)mBackStack.size() - 1; i >= 0; --i){
        if(mBackStack[i]->getName() == name){ index = i; break; }
    }
    if(index < 0) return false;  // name not on this FragmentManager's back stack
    int stop = (flags & POP_BACK_STACK_INCLUSIVE) ? index - 1 : index;
    while((int)mBackStack.size() > stop + 1){
        BackStackRecord* record = mBackStack.back();
        mBackStack.pop_back();
        record->executePopOps();
        delete record;
    }
    reclaimContainerlessOrphans(); // DialogFragment.dismissInternal pops by tag through here
    return true;
}

bool FragmentManager::popBackStackImmediate(int id, int flags){
    // androidx FragmentManager.popBackStackImmediate(int id, int flags) (FragmentManager.java:769-774)
    // -> popBackStackState(null, id, flags): scan the stack top-down for the record whose entry id
    // matches (findBackStackIndex :2701-2709 `id >= 0 && id == bss.mIndex`), then pop it (INCLUSIVE)
    // or just what sits above it. DialogFragment.dismissInternal pops by id — its record is usually
    // UNNAMED (addToBackStack(null), the AOSP-DeskClock pattern), which the name overload can never
    // match. Body mirrors the name overload above 1:1; only the match predicate differs.
    execPendingActions(false);
    if(id < 0 || mBackStack.empty()) return false;
    int index = -1;
    for(int i = (int)mBackStack.size() - 1; i >= 0; --i){
        if(mBackStack[i]->getIndex() == id){ index = i; break; }
    }
    if(index < 0) return false;  // id not on this FragmentManager's back stack
    int stop = (flags & POP_BACK_STACK_INCLUSIVE) ? index - 1 : index;
    while((int)mBackStack.size() > stop + 1){
        BackStackRecord* record = mBackStack.back();
        mBackStack.pop_back();
        record->executePopOps();
        delete record;
    }
    reclaimContainerlessOrphans(); // a popped ADD removes container-less fragments with no hook
    return true;
}

bool FragmentManager::saveBackStack(const std::string& name){
    // androidx FragmentManager.saveBackStackState: find the records named `name`, capture each one's
    // ops + fragment whos, mark them mBeingSaved, then pop them (top-down). Popping runs executePopOps
    // → FragmentStateManager tears the fragments down → since mBeingSaved, saveState() writes each
    // fragment's state into mSavedState[who]. The BackStackState is stored in mBackStackStates[name].
    execPendingActions(false);
    int index = -1;
    for(int i = 0; i < (int)mBackStack.size(); ++i){
        if(mBackStack[i]->getName() == name){ index = i; break; }   // lowest match (inclusive)
    }
    if(index < 0) return false;
    BackStackState bs;
    for(int i = index; i < (int)mBackStack.size(); ++i){
        BackStackRecord* record = mBackStack[i];
        record->mBeingSaved = true;
        bs.transactions.push_back(record->captureState());
        for(const auto& op : record->getOps()){
            if(op.mFragment && !op.mFragment->mWho.empty()) bs.fragmentWhos.push_back(op.mFragment->mWho);
        }
    }
    for(int i = (int)mBackStack.size() - 1; i >= index; --i){
        BackStackRecord* record = mBackStack[i];
        mBackStack.erase(mBackStack.begin() + i);
        record->executePopOps();   // fragments torn down; FSM.saveState (mBeingSaved) → mSavedState
        delete record;
    }
    // Saved state is captured values (restoreBackStack re-instantiates via the FragmentFactory),
    // so the old container-less instances can be reclaimed right away.
    reclaimContainerlessOrphans();
    mBackStackStates[name] = std::move(bs);
    return true;
}

bool FragmentManager::restoreBackStack(const std::string& name){
    // androidx FragmentManager.restoreBackStackState: take the BackStackState, re-instantiate each
    // fragment from its saved state, rebuild the BackStackRecords, and re-run them forward.
    execPendingActions(false);
    auto it = mBackStackStates.find(name);
    if(it == mBackStackStates.end()) return false;
    BackStackState bs = std::move(it->second);
    mBackStackStates.erase(it);
    // Phase A — re-create the Fragment objects from their saved state.
    std::unordered_map<std::string, Fragment*> fragments;
    for(const std::string& who : bs.fragmentWhos){
        if(fragments.count(who)) continue;
        FragmentState* fs = setSavedState(who, nullptr);   // retrieve-and-clear
        if(!fs || fs->className.empty()){ delete fs; continue; }
        FragmentFactory factory;                            // uses the global REGISTER_FRAGMENT registry
        Fragment* f = factory.instantiate(fs->className);
        if(!f){ delete fs; continue; }
        // Restore FragmentState meta (androidx FragmentState.instantiate copies these back).
        f->mWho = fs->who;
        f->mFragmentId = fs->fragmentId;
        f->mContainerId = fs->containerId;
        if (fs->tag.empty()) { delete f->mTag; f->mTag = nullptr; }  // lazy slot: empty == null
        else { if (!f->mTag) f->mTag = new std::string(); *f->mTag = fs->tag; }
        f->mHidden = fs->hidden;
        f->mMaxState = fs->maxLifecycleState;
        if(FragmentStateManager* fsm = getOrCreateStateManager(f)) fsm->restoreState(*fs); // args + view state
        f->mSavedFragmentState = fs;                        // lifecycle consumes savedInstanceState/registry
        fragments[who] = f;
    }
    // Phase B — rebuild + re-run the transactions forward (adds the fragments, moves them up).
    for(BackStackRecordState& brs : bs.transactions){
        BackStackRecord* record = new BackStackRecord(this);
        record->restoreFromState(brs, fragments);
        record->executeOps();
        record->mBeingSaved = false;
        mBackStack.push_back(record);
    }
    return true;
}

bool FragmentManager::clearBackStack(const std::string& name){
    // androidx FragmentManager.clearBackStackState = restore then pop (discard).
    if(!restoreBackStack(name)) return false;
    return popBackStackImmediate(name, POP_BACK_STACK_INCLUSIVE);
}

// Enqueue a record for deferred execution (androidx enqueueAction). Ownership of `action`
// transfers to this FragmentManager.
void FragmentManager::enqueueAction(BackStackRecord* action, bool /*allowStateLoss*/){
    if(!action) return;
    // androidx BackStackRecord.commitInternal (BackStackRecord.java:324-330): a back-stacked
    // record receives its monotonic entry id BEFORE enqueueing, so commit() returns it and a later
    // popBackStackImmediate(id) resolves to exactly this record. CDROID originally omitted this —
    // commit() always returned -1 (mBackStackId never >= 0) and unnamed records (addToBackStack
    // (null), e.g. deskclock's LabelDialogFragment) were unpoppable, vetoing fragment reclamation.
    if(action->isAddedToBackStack() && action->getIndex() < 0){
        action->setIndex(allocBackStackIndex());
    }
    mPendingActions.push_back(action);
    scheduleCommit();
}

// androidx scheduleCommit: on the first pending action post mExecCommit to the host Handler so the
// queue is flushed on the next main-loop iteration. removeCallbacks dedups repeat posts.
void FragmentManager::scheduleCommit(){
    if(mPendingActions.size() != 1) return;   // already scheduled, or empty
    cdroid::Handler* h = mHost ? mHost->getHandler() : nullptr;
    if(h){
        h->removeCallbacks(mExecCommit);
        h->post(mExecCommit);
    } else {
        // No host handler: fall back to a synchronous drain so the commit is not lost.
        execPendingActions(true);
    }
}

void FragmentManager::ensureExecReady(bool /*allowStateLoss*/){
    // androidx checks host/destroyed/main-thread here and throws. CDROID is single-threaded and
    // tolerant; the mExecutingActions re-entrancy guard is handled at execPendingActions entry.
}

void FragmentManager::cleanupExec(){
    mExecutingActions = false;
    mTmpRecords.clear();
    mTmpIsPop.clear();
}

// Drain all pending commits synchronously (androidx execPendingActions). Re-entrancy guarded by
// mExecutingActions; a while-loop keeps draining records enqueued during execution (commits issued
// inside lifecycle callbacks), the androidx non-recursive drain.
bool FragmentManager::execPendingActions(bool allowStateLoss){
    if (mDestroyed) return false;
    if(mExecutingActions) return false;
    ensureExecReady(allowStateLoss);
    bool didSomething = false;
    mExecutingActions = true;
    while(generateOpsForPendingActions(mTmpRecords, mTmpIsPop)){
        removeRedundantOperationsAndExecute(mTmpRecords, mTmpIsPop);
        didSomething = true;
    }
    cleanupExec();
    return didSomething;
}

// Execute a single record synchronously without enqueueing (androidx execSingleAction, the
// commitNow path): drain pending first, then run this record's ops + state convergence.
void FragmentManager::execSingleAction(BackStackRecord* action, bool allowStateLoss){
    if(!action) return;
    // androidx mDestroyed guard (FragmentManager.java:1952 neighborhood): a
    // commitNow issued while the manager's destroy sweep already runs must
    // not execute — execPendingActions' own gate does not stop THIS record.
    if (mDestroyed) return;
    // Same id assignment as enqueueAction (androidx commitInternal runs for commitNow too, so
    // a back-stacked commitNow record is still id-addressable on the stack).
    if(action->isAddedToBackStack() && action->getIndex() < 0){
        action->setIndex(allocBackStackIndex());
    }
    execPendingActions(allowStateLoss);
    mExecutingActions = true;
    mTmpRecords.clear();
    mTmpIsPop.clear();
    action->generateOps(mTmpRecords, mTmpIsPop);
    removeRedundantOperationsAndExecute(mTmpRecords, mTmpIsPop);
    cleanupExec();
}

// Move all pending actions into the scratch buffers (androidx generateOpsForPendingActions).
bool FragmentManager::generateOpsForPendingActions(std::vector<BackStackRecord*>& records,
                                                   std::vector<bool>& isRecordPop){
    if(mPendingActions.empty()) return false;
    records.clear();
    isRecordPop.clear();
    for(BackStackRecord* r : mPendingActions) r->generateOps(records, isRecordPop);
    mPendingActions.clear();
    if(cdroid::Handler* h = mHost ? mHost->getHandler() : nullptr) h->removeCallbacks(mExecCommit);
    return !records.empty();
}

// androidx removeRedundantOperationsAndExecute merges reordering-allowed records. CDROID never
// enables reordering (mReorderingAllowed is unused), so the merge collapses to one pass.
void FragmentManager::removeRedundantOperationsAndExecute(std::vector<BackStackRecord*>& records,
                                                          std::vector<bool>& isRecordPop){
    if(records.empty()) return;
    executeOpsTogether(records, isRecordPop, 0, (int)records.size());
}

void FragmentManager::executeOpsTogether(std::vector<BackStackRecord*>& records,
                                         std::vector<bool>& isRecordPop, int startIndex, int endIndex){
    // 1) Run each record's ops. Forward: executeOps + push to back stack if addToBackStack.
    //    Pop: executePopOps (reverses). The deferred path only carries forward records today (pop
    //    is synchronous via popBackStackImmediate), but the isPop branch is kept for parity.
    for(int i = startIndex; i < endIndex; i++){
        BackStackRecord* record = records[i];
        if(isRecordPop[i]){
            record->executePopOps();
        } else {
            record->executeOps();
            if(record->isAddedToBackStack()) addBackStackState(record);
        }
    }
    // 2) Drive every fragment touched by these ops to its expected state (androidx per-op
    //    moveToExpectedState), then sweep all added fragments to mCurState (androidx
    //    moveToState(mCurState, true)) so deferred-added fragments catch up to the host lifecycle.
    for(int i = startIndex; i < endIndex; i++){
        for(const FragmentTransaction::Op& op : records[i]->getOps()){
            if(op.mFragment) getOrCreateStateManager(op.mFragment)->moveToExpectedState();
        }
    }
    // Snapshot first (dispatchStateChange's idiom): a lifecycle callback that
    // commitNow()s can push/erase mAdded mid-drive (execSingleAction bypasses the
    // mExecutingActions guard).
    std::vector<Fragment*> added = mAdded;
    for(Fragment* f : added){
        if(!f) continue;
        FragmentStateManager* fsm = getOrCreateStateManager(f);
        fsm->setFragmentManagerState(mCurState);
        fsm->moveToExpectedState();
    }
    // 3) Ownership: forward non-back-stack records are owned by the FM and freed now. Back-stack
    //    records are retained in mBackStack (freed on pop). (Pop records are owned/freed by the
    //    pop path.) Must happen before the scratch buffers are reused next round.
    for(int i = startIndex; i < endIndex; i++){
        if(!isRecordPop[i] && !records[i]->isAddedToBackStack()) delete records[i];
    }
    // 4) No-GC orphan sweep: container-less fragments hard-removed by these records have no SEC
    //    effect-end hook to reclaim them (see reclaimContainerlessOrphans). Must run after step 2
    //    — the state convergence pass re-registers every op.mFragment, so freeing earlier would
    //    insert a fresh FSM keyed by a dangling pointer.
    reclaimContainerlessOrphans();
}

cdroid::View* FragmentManager::findViewByTransitionName(cdroid::View* root, const std::string& name){
    if(!root) return nullptr;
    if(root->getTransitionName() == name) return root;
    cdroid::ViewGroup* vg = dynamic_cast<cdroid::ViewGroup*>(root);
    if(vg){
        for(int i = 0; i < vg->getChildCount(); i++){
            cdroid::View* found = findViewByTransitionName(vg->getChildAt(i), name);
            if(found) return found;
        }
    }
    return nullptr;
}

}//namespace cdroid
