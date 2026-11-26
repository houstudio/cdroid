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
#include <fragment/fragment.h>
#include <fragment/fragmentmanager.h>
#include <fragment/fragmentstate.h>
#include <fragment/fragmenthostcallback.h>
#include <fragment/fragmentviewlifecycleowner.h>
#include <fragment/specialeffectscontroller.h>
#include <view/view.h>
#include <view/viewgroup.h>
#include <view/layoutinflater.h>
#include <widget/cdwindow.h>
#include <core/bundle.h>
#include <core/context.h>
#include <atomic>
#include <stdexcept>

namespace cdroid{

std::string Fragment::generateWho(){
    static std::atomic<long> sCounter{0};
    return "android:fragment:" + std::to_string(++sCounter);
}

namespace{
// Nested-fragment host: a Fragment's childFragmentManager sees this Fragment as host.
// Child fragments live inside this Fragment's own view (whose id == getId()).
class FragmentChildHost : public FragmentHostCallback{
    Fragment* mFragment;
public:
    explicit FragmentChildHost(Fragment* f) : mFragment(f){}
    cdroid::Context* getContext() override { return mFragment->getContext(); }
    // Reuse the host chain's Handler (the activity's) rather than minting one. A nested child
    // FragmentManager resolves the same host Handler up to the activity, matching androidx.
    // Needed so a deferred child-FM commit (NavHostFragment.onCreate -> setGraph -> navigate)
    // can reach the looper via mHost->getHandler().
    cdroid::Handler* getHandler() override {
        return mFragment->mHost ? mFragment->mHost->getHandler() : nullptr;
    }
    cdroid::LayoutInflater* onGetLayoutInflater() override { return cdroid::LayoutInflater::from(getContext()); }
    cdroid::Window* onGetHost() override { return mFragment->mHost ? mFragment->mHost->onGetHost() : nullptr; }
    cdroid::View* onFindViewById(int id) override {
        if(mFragment->mView && id == mFragment->getId()) return mFragment->mView;
        return mFragment->mView ? mFragment->mView->findViewById(id) : nullptr;
    }
    bool onHasView() override { return mFragment->mView != nullptr; }
};
}//anonymous

Fragment::Fragment(){
    mWho = generateWho();
    mLifecycleRegistry = new lifecycle::LifecycleRegistry(this);
    mSavedStateRegistryController = new savedstate::SavedStateRegistryController(this);
    // No eager store: upstream has no per-fragment field at all (Fragment.java:434
    // delegates to the manager's lazy per-who store); the port keeps a member but
    // materializes it only on first getViewModelStore().
    mChildFragmentManager.reset(new FragmentManager());
}

Fragment::Fragment(int contentLayoutId) : Fragment(){
    mContentLayoutId = contentLayoutId;
}

Fragment::~Fragment(){
    // Flip the alive flag FIRST: deferred posts holding the weak capture must observe death
    // before any member goes away (review 1004: make_shared<bool>() left it false from birth,
    // making every *flag liveness check dead code).
    *mAliveFlag = false;
    // The 6 Fragment Transitions are owned (androidx holds them in fields; GC reclaims). CDROID has
    // no GC, so ~Fragment must delete them. collectEffects clones them (mEnterTransition->clone())
    // into a TransitionEffect; the clone self-deletes (setDeleteWhenEnded). This original/template
    // transition is owned by the Fragment.
    delete mEnterTransition;
    delete mExitTransition;
    delete mReenterTransition;
    delete mReturnTransition;
    delete mSharedElementEnterTransition;
    delete mSharedElementReturnTransition;
    // Owned saved-state members (header contract) — never freed before: the restore path's
    // SparseArray copy (fragmentstatemanager.cc restoreState) and the initial-saved-state
    // transfer both leaked at fragment death (valgrind: definite, 4+ blocks per restore).
    deleteViewStateArray(mSavedViewState);
    delete mSavedFragmentState;
    delete mLifecycleRegistry;
    delete mSavedStateRegistryController;
    delete mViewModelStore;
    delete mDefaultFactory;
    delete mChildHost;
    delete mViewLifecycleOwner;
    // Lazy nullable string slots (mTag/mTargetWho/mPreviousWho).
    delete mTag;
    delete mTargetWho;
    delete mPreviousWho;
    // mChildFragmentManager (unique_ptr) releases automatically.
    // Last-resort reclaim for the fragment view. Its sole deleter is the exit effect's
    // scheduleDelete post (SpecialEffectsController), which needs the transition clone to end
    // and the looper to still run. At process exit neither holds: App::exit drains the queue
    // while the clone never gets another frame, so a view that was already detached by
    // TransitionEffect (removeView) is orphaned — the host window's view-tree teardown cannot
    // see it either. A non-null mView with no parent here IS that orphan tree; one still
    // parented (normal close, effect never detached it) stays owned by the container and must
    // not be freed here (the tree teardown would double-free it). The EXTERNAL flag check
    // drops a slot left pointing at a tree that some exit-effect path freed without clearing
    // (app-exit drain ordering produced exactly that: SubBFragment SIGSEGV here) — reading
    // the corpse's own members to test liveness would itself be the invalid access.
    std::shared_ptr<bool> viewAlive = mViewFlag.lock();
    if (mView != nullptr && viewAlive && *viewAlive && mView->getParent() == nullptr) {
        // A sibling transition clone's ObjectAnimator (per-view Fade
        // transitionAlpha) can still be ticking for a view in this tree when
        // the fragment is reclaimed mid-transition — freeing first leaves the
        // animator dereferencing dead memory (valgrind: invalid read/write in
        // View::setTransitionAlpha; escalates to SIGSEGV under --auto-test
        // sweeps). End every running animator over the subtree, same as
        // scheduleViewReclaim/reclaimDeferredExitViews, before the delete.
        endAnimatorsOver(mView);
        endTransitionsOver(mView);
        // The exit effect's removeView may have parked this tree in the parent's
        // mDisappearingChildren (mParent cleared, no detach dispatch): posted
        // callbacks holding raw view pointers (a11y scrolled/content-changed)
        // would fire after the delete and read freed memory. Dispatch the detach
        // so onDetachedFromWindowInternal cancels them before we free the tree.
        if (mView->isAttachedToWindow()) mView->dispatchDetachedFromWindow();
        delete mView;
        mView = nullptr;
    }
    // setArguments owns (delete-then-assign); the dtor must close that ownership
    // too or every fragment created with arguments leaks its Bundle (valgrind:
    // the newInstance 56B records).
    delete mArguments;
    mArguments = nullptr;
}

// Fragment owns its 6 Transition* (androidx fields; GC reclaims there). On replace, delete the
// previous; ~Fragment deletes whatever remains. collectEffects clones these (->clone() into a
// TransitionEffect); the clone self-deletes via setDeleteWhenEnded.
void Fragment::setEnterTransition(Transition* t){
    if(mEnterTransition != t){
        delete mEnterTransition;
        mEnterTransition = t;
    }
}
void Fragment::setExitTransition(Transition* t){
    if(mExitTransition != t){
        delete mExitTransition;
        mExitTransition = t;
    }
}
void Fragment::setReenterTransition(Transition* t){
    if(mReenterTransition != t){
        delete mReenterTransition;
        mReenterTransition = t;
    }
}
void Fragment::setReturnTransition(Transition* t){
    if(mReturnTransition != t){
        delete mReturnTransition;
        mReturnTransition = t;
    }
}

// --- owner interface ---
lifecycle::Lifecycle& Fragment::getLifecycle(){
    return *mLifecycleRegistry;
}

lifecycle::ViewModelStore& Fragment::getViewModelStore(){
    // Null-until-set (the campaign lazy-pointer rule; upstream creates the
    // per-who store lazily on first request, FragmentManagerViewModel.java:172-175).
    if (!mViewModelStore) mViewModelStore = new lifecycle::ViewModelStore();
    return *mViewModelStore;
}

savedstate::SavedStateRegistry& Fragment::getSavedStateRegistry(){
    return mSavedStateRegistryController->getSavedStateRegistry();
}

lifecycle::ViewModelProvider::Factory& Fragment::getDefaultViewModelProviderFactory(){
    if(mDefaultFactory) return *mDefaultFactory;
    return lifecycle::HasDefaultViewModelProviderFactory::getDefaultViewModelProviderFactory();
}

// --- accessors ---
cdroid::Context* Fragment::getContext(){
    if(mHost) return mHost->getContext();
    if(mParentFragment) return mParentFragment->getContext();
    return nullptr;
}

cdroid::Window* Fragment::getActivity() const {
    return mHost ? mHost->onGetHost() : nullptr;
}
cdroid::Context* Fragment::requireContext(){
    cdroid::Context* c = getContext();
    if(!c) throw std::runtime_error("Fragment " + mWho + " not attached to a context");
    return c;
}
cdroid::View* Fragment::requireView(){
    if(!mView) throw std::runtime_error("Fragment " + mWho + " did not return a View");
    return mView;
}
void Fragment::setArguments(cdroid::Bundle* args){
    if(mFragmentManager != nullptr) throw std::runtime_error("Fragment already active");
    /* Identity-guarded (survey latent-UAF): setArguments(getArguments()) safe. */
    if (mArguments != args) {
        delete mArguments;
    }
    mArguments = args;
}
FragmentManager* Fragment::getParentFragmentManager(){
    if(mFragmentManager == nullptr){
        throw std::runtime_error("Fragment " + mWho + " not associated with a FragmentManager");
    }
    return mFragmentManager;
}

FragmentManager* Fragment::getChildFragmentManager(){
    return mChildFragmentManager.get();
}

bool Fragment::isVisible() const{
    return mHost != nullptr && !mHidden && mView != nullptr && mUserVisibleHint;
}

// --- perform* (lifecycle dispatch + nested childFragmentManager) ---
void Fragment::performAttach(){
    onAttach(getContext());
    // Attach the child FragmentManager here (androidx attaches it during onAttach) so it has a
    // live host — and thus a resolvable Handler — before onCreate. NavHostFragment::onCreate
    // commits on the child FM (setGraph -> navigate); with a deferred commit that commit must be
    // able to reach the host Handler. Attaching in performCreate (the old site, after onCreate)
    // left the child FM's mHost null during onCreate.
    if(mChildFragmentManager && !mChildHost){
        mChildHost = new FragmentChildHost(this);
        mChildFragmentManager->attachController(mChildHost, mChildHost, this);
    }
}

void Fragment::performCreate(cdroid::Bundle* savedInstanceState){
    onCreate(savedInstanceState);
    mLifecycleRegistry->handleLifecycleEvent(lifecycle::Lifecycle::Event::ON_CREATE);
    mIsCreated = true;
    if(mChildFragmentManager){
        mChildFragmentManager->dispatchCreate();
    }
}

void Fragment::performCreateView(cdroid::LayoutInflater* inflater, cdroid::ViewGroup* container,
                                 cdroid::Bundle* savedInstanceState){
    mView = onCreateView(inflater, container, savedInstanceState);
    // External liveness flag for the slot: ~Fragment must never dereference a view that an
    // exit-effect path freed without clearing the slot — checking the view's OWN members is
    // already an invalid read on a corpse, so capture the flag while the view is alive.
    mViewFlag = mView ? mView->getAliveFlag() : std::weak_ptr<bool>();
    // The view-scoped lifecycle owner is created with the view, borrowing the
    // Fragment's single store (Fragment.java:3080 passes getViewModelStore()).
    if(!mViewLifecycleOwner) mViewLifecycleOwner = new FragmentViewLifecycleOwner(this, &getViewModelStore());
    mViewLifecycleOwner->handleLifecycleEvent(lifecycle::Lifecycle::Event::ON_CREATE);
}

void Fragment::performViewCreated(cdroid::Bundle* savedInstanceState){
    onViewCreated(mView, savedInstanceState);
}

void Fragment::performActivityCreated(cdroid::Bundle* savedInstanceState){
    onActivityCreated(savedInstanceState);
    if(mChildFragmentManager) mChildFragmentManager->dispatchActivityCreated();
}

void Fragment::performStart(){
    onStart();
    mLifecycleRegistry->handleLifecycleEvent(lifecycle::Lifecycle::Event::ON_START);
    if(mViewLifecycleOwner) mViewLifecycleOwner->handleLifecycleEvent(lifecycle::Lifecycle::Event::ON_START);
    if(mChildFragmentManager) mChildFragmentManager->dispatchStart();
}

void Fragment::performResume(){
    onResume();
    mLifecycleRegistry->handleLifecycleEvent(lifecycle::Lifecycle::Event::ON_RESUME);
    if(mViewLifecycleOwner) mViewLifecycleOwner->handleLifecycleEvent(lifecycle::Lifecycle::Event::ON_RESUME);
    if(mChildFragmentManager) mChildFragmentManager->dispatchResume();
}

void Fragment::performPause(){
    if(mChildFragmentManager) mChildFragmentManager->dispatchPause();
    if(mViewLifecycleOwner) mViewLifecycleOwner->handleLifecycleEvent(lifecycle::Lifecycle::Event::ON_PAUSE);
    mLifecycleRegistry->handleLifecycleEvent(lifecycle::Lifecycle::Event::ON_PAUSE);
    onPause();
}

void Fragment::performStop(){
    if(mChildFragmentManager) mChildFragmentManager->dispatchStop();
    if(mViewLifecycleOwner) mViewLifecycleOwner->handleLifecycleEvent(lifecycle::Lifecycle::Event::ON_STOP);
    mLifecycleRegistry->handleLifecycleEvent(lifecycle::Lifecycle::Event::ON_STOP);
    onStop();
}

void Fragment::performDestroyView(){
    if(mChildFragmentManager) mChildFragmentManager->dispatchDestroyView();
    onDestroyView();
    if(mViewLifecycleOwner){
        mViewLifecycleOwner->handleLifecycleEvent(lifecycle::Lifecycle::Event::ON_DESTROY);
        delete mViewLifecycleOwner;
        mViewLifecycleOwner = nullptr;
    }
}

void Fragment::performDestroy(){
    if(mChildFragmentManager) mChildFragmentManager->dispatchDestroy();
    mLifecycleRegistry->handleLifecycleEvent(lifecycle::Lifecycle::Event::ON_DESTROY);
    onDestroy();
    mIsCreated = false;
}

void Fragment::performDetach(){
    onDetach();
}

// --- options-menu participation (androidx Fragment) ---
bool Fragment::isMenuVisible() const {
    return mMenuVisible && (mFragmentManager == nullptr
           || mFragmentManager->isParentMenuVisible(mParentFragment));
}

void Fragment::setHasOptionsMenu(bool hasMenu){
    if(mHasMenu != hasMenu){
        mHasMenu = hasMenu;
        // androidx: if(isAdded() && !isHidden()) mHost.onSupportInvalidateOptionsMenu();
        if(mHost && !mHidden) mHost->onSupportInvalidateOptionsMenu();
    }
}

void Fragment::setUserVisibleHint(bool isVisibleToUser){
    mUserVisibleHint = isVisibleToUser;
}

Fragment::SavedState::SavedState(FragmentState* state){
    mState = state;
}

Fragment::SavedState::~SavedState(){
    delete mState;
}

void Fragment::setInitialSavedState(SavedState* state){
    if (mState > INITIALIZING) {
        throw std::runtime_error("Fragment already active");
    }
    mSavedFragmentState = state != nullptr ? state->mState : nullptr;
    if (state != nullptr) state->mState = nullptr;
}

void Fragment::setMenuVisibility(bool menuVisible){
    if(mMenuVisible != menuVisible){
        mMenuVisible = menuVisible;
        if(mHasMenu && mHost && !mHidden) mHost->onSupportInvalidateOptionsMenu();
    }
}

bool Fragment::performCreateOptionsMenu(Menu& menu, MenuInflater& inflater){
    bool show = false;
    if(!mHidden){
        if(mHasMenu && mMenuVisible){
            show = true;
            onCreateOptionsMenu(menu, inflater);
        }
        if(mChildFragmentManager) show |= mChildFragmentManager->dispatchCreateOptionsMenu(menu, inflater);
    }
    return show;
}

bool Fragment::performPrepareOptionsMenu(Menu& menu){
    bool show = false;
    if(!mHidden){
        if(mHasMenu && mMenuVisible){
            show = true;
            onPrepareOptionsMenu(menu);
        }
        if(mChildFragmentManager) show |= mChildFragmentManager->dispatchPrepareOptionsMenu(menu);
    }
    return show;
}

bool Fragment::performOptionsItemSelected(MenuItem& item){
    if(!mHidden){
        if(mHasMenu && mMenuVisible){
            if(onOptionsItemSelected(item)) return true;
        }
        if(mChildFragmentManager) return mChildFragmentManager->dispatchOptionsItemSelected(item);
    }
    return false;
}

bool Fragment::performContextItemSelected(MenuItem& item){
    if(!mHidden){
        if(onContextItemSelected(item)) return true;
        if(mChildFragmentManager) return mChildFragmentManager->dispatchContextItemSelected(item);
    }
    return false;
}

void Fragment::setSharedElementEnterTransition(Transition* t){
    if(mSharedElementEnterTransition != t){
        delete mSharedElementEnterTransition;
        mSharedElementEnterTransition = t;
    }
}

void Fragment::setSharedElementReturnTransition(Transition* t){
    if(mSharedElementReturnTransition != t){
        delete mSharedElementReturnTransition;
        mSharedElementReturnTransition = t;
    }
}

void Fragment::setEnterSharedElementCallback(const SharedElementCallback& callback){
    mEnterSharedElementCallback = callback;
}

void Fragment::setExitSharedElementCallback(const SharedElementCallback& callback){
    mExitSharedElementCallback = callback;
}

void Fragment::performOptionsMenuClosed(Menu& menu){
    if(!mHidden){
        if(mHasMenu && mMenuVisible){
            onOptionsMenuClosed(menu);
        }
        if(mChildFragmentManager) mChildFragmentManager->dispatchOptionsMenuClosed(menu);
    }
}

}//namespace cdroid
