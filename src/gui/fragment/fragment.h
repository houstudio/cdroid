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
#ifndef __FRAGMENT_H__
#define __FRAGMENT_H__
/*********************************************************************************
 * Port of androidx.fragment.app.Fragment (skeleton). Fragment is a LifecycleOwner
 * (via SavedStateRegistryOwner), ViewModelStoreOwner, HasDefaultViewModelProviderFactory.
 *
 * C++ notes: mWho is public (same-package access in androidx); reflection-based
 * instantiate is replaced by FragmentFactory; mChildFragmentManager uses unique_ptr
 * (definition of ~Fragment() lives in fragment.cc to break the Fragment<->FragmentManager
 * cycle). Menu/permission/Loader/transition branches are stubbed for MVP.
 *********************************************************************************/
#include <string>
#include <memory>
#include <lifecycle/lifecycle.h>
#include <lifecycle/lifecycleowner.h>
#include <transition/transition.h>
#include <lifecycle/viewmodelstoreowner.h>
#include <lifecycle/hasdefaultviewmodelproviderfactory.h>
#include <lifecycle/viewmodelprovider.h>
#include <core/sparsearray.h>
#include <lifecycle/viewmodelstore.h>
#include <lifecycle/lifecycleregistry.h>
#include <savedstate/savedstateregistryowner.h>
#include <savedstate/savedstateregistrycontroller.h>
#include <core/parcelable.h>
#include <core/sparsearray.h>
#include <menu/menu.h>
#include <menu/menuitem.h>
#include <menu/menuinflater.h>
#include <fragment/sharedelementcallback.h>

namespace cdroid{

/* SparseArray<Parcelable*> stores raw pointers; the view-state arrays OWN
 * their values (View::onSaveInstanceState news each Parcelable straight
 * into the container). Deleting the array alone leaks every view's
 * SavedState (valgrind printerdemo: ProgressBar/Spinner/AbsListView
 * families, 133+ blocks per run) — this is the single delete point.
 */
inline void deleteViewStateArray(SparseArray<Parcelable*>*& arr){
    if(arr == nullptr) return;
    for(size_t i = 0; i < arr->size(); i++) delete arr->valueAt(i);
    delete arr;
    arr = nullptr;
}

struct FragmentState;
class Context;
class Bundle;
class View;
class ViewGroup;
class LayoutInflater;
class AttributeSet;
class Handler;

class FragmentManager;
class Window;
class FragmentHostCallback;
class FragmentViewLifecycleOwner;

class Fragment : public savedstate::SavedStateRegistryOwner,
                 public lifecycle::ViewModelStoreOwner,
                 public lifecycle::HasDefaultViewModelProviderFactory{
    friend class FragmentStateManager; // androidx same-package access to Fragment internals
public:
    // Fragment state constants (verbatim from androidx).
    static const int INITIALIZING        = -1;
    static const int ATTACHED            = 0;
    static const int CREATED             = 1;
    static const int VIEW_CREATED        = 2;
    static const int AWAITING_EXIT_EFFECTS = 3;
    static const int ACTIVITY_CREATED    = 4;
    static const int STARTED             = 5;
    static const int AWAITING_ENTER_EFFECTS = 6;
    static const int RESUMED             = 7;

    Fragment();
    explicit Fragment(int contentLayoutId);
    ~Fragment() override;

    // --- identity / state (public for same-package access, as in androidx) ---
    int mState = INITIALIZING;
    // Alive-flag: deferred-cleanup posts (TransitionEffect clone-end performDestroyView) capture a
    // weak_ptr to this; ~Fragment resets it, so a late post (e.g. after destroy-sweep reclaimFragment
    // deleted this Fragment) becomes a no-op instead of UAF.
    std::shared_ptr<bool> mAliveFlag = std::make_shared<bool>(true);
    std::string mWho;                 // unique id (assigned in ctor)
    std::string mClassName;           // class name (stamped by FragmentFactory.instantiate; androidx uses Fragment.getClass())
    cdroid::Bundle* mArguments = nullptr;
    std::string mTag;
    std::string mTargetWho;
    // Runtime target-fragment pointer (androidx Fragment.setTargetFragment
    // keeps the object reference; mTargetWho is the save-state who-string).
    Fragment* mTargetFragment = nullptr;
    std::string mPreviousWho;
    int mFragmentId = 0;
    int mContainerId = 0;
    int mTargetRequestCode = 0;
    int mBackStackNesting = 0;
    bool mAdded = false;
    bool mRemoving = false;
    bool mFromLayout = false;
    bool mInLayout = false;
    bool mInDynamicContainer = false;
    bool mRestored = false;
    bool mHidden = false;
    bool mDetached = false;
    bool mHasMenu = false;
    bool mMenuVisible = true;
    bool mHiddenChanged = false;
    bool mRetainInstance = false;
    bool mIsCreated = false;
    bool mUserVisibleHint = true;
    lifecycle::Lifecycle::State mMaxState = lifecycle::Lifecycle::State::RESUMED;
    // --- saved state (androidx Fragment.mSavedViewState / mSavedFragmentState / mBeingSaved) ---
    // View hierarchy state captured by FragmentStateManager.saveViewState (owned).
    SparseArray<Parcelable*>* mSavedViewState = nullptr;
    // External liveness flag captured when mView is assigned (performCreateView): lets the
    // destructor skip a slot left dangling by a view free that could not clear it.
    std::weak_ptr<bool> mViewFlag;
    // The full per-fragment saved state, set on restore so lifecycle callbacks get it; owned.
    FragmentState* mSavedFragmentState = nullptr;
    // Set while a saveBackStack pop tears this fragment down: FragmentStateManager saves its state
    // into FragmentManager.mSavedState instead of discarding it (androidx Fragment.mBeingSaved).
    bool mBeingSaved = false;
    // Custom transition animations pushed by FragmentTransaction.executeOps (androidx
    // Fragment.setAnimations -> AnimationInfo). Empty = use the default Fade transition.
    int mEnterAnim = 0, mExitAnim = 0, mPopEnterAnim = 0, mPopExitAnim = 0;
    void setAnimations(int enter, int exit, int popEnter, int popExit){
        mEnterAnim = enter; mExitAnim = exit; mPopEnterAnim = popEnter; mPopExitAnim = popExit;
    }
    // Fragment Transition API (androidx Fragment.enterTransition etc.). nullptr = not set.
    // SEC collectEffects checks these FIRST (Transition > Animation > default Fade).
    Transition* mEnterTransition = nullptr;
    Transition* mExitTransition = nullptr;
    Transition* mReenterTransition = nullptr;      // pop enter
    Transition* mReturnTransition = nullptr;       // pop exit
    Transition* mSharedElementEnterTransition = nullptr;
    Transition* mSharedElementReturnTransition = nullptr;
    // Shared-element callbacks (value semantics, app fills the slots).
    SharedElementCallback mEnterSharedElementCallback;
    SharedElementCallback mExitSharedElementCallback;
    void setEnterTransition(Transition* t);
    void setExitTransition(Transition* t);
    void setReenterTransition(Transition* t);
    void setReturnTransition(Transition* t);
    // androidx Fragment.java:2662 — the shared-element pair. The SEC's default
    // effect prefers these over the built-in ChangeBounds+Fade merge when the
    // transaction declared shared elements (FragmentTransaction::addSharedElement).
    void setSharedElementEnterTransition(Transition* t);
    void setSharedElementReturnTransition(Transition* t);
    // androidx Fragment.java:2488-2502 — shared-element callback slots (value
    // semantics: fill the std::function members directly, e.g.
    //   cb.onMapSharedElements = [](auto& names, auto& map){ ... };
    //   f->setEnterSharedElementCallback(cb);
    // A default-constructed SharedElementCallback clears the slots).
    void setEnterSharedElementCallback(const SharedElementCallback& callback);
    void setExitSharedElementCallback(const SharedElementCallback& callback);
    const SharedElementCallback& getEnterSharedElementCallback() const { return mEnterSharedElementCallback; }
    SharedElementCallback& getEnterSharedElementCallback() { return mEnterSharedElementCallback; }
    const SharedElementCallback& getExitSharedElementCallback() const { return mExitSharedElementCallback; }
    SharedElementCallback& getExitSharedElementCallback() { return mExitSharedElementCallback; }
    Transition* getEnterTransition() const { return mEnterTransition; }
    Transition* getExitTransition() const { return mExitTransition; }
    Transition* getReenterTransition() const { return mReenterTransition; }
    Transition* getReturnTransition() const { return mReturnTransition; }
    Transition* getSharedElementEnterTransition() const { return mSharedElementEnterTransition; }
    Transition* getSharedElementReturnTransition() const { return mSharedElementReturnTransition; }

    // links (set by FragmentManager)
    FragmentManager* mFragmentManager = nullptr;
    FragmentHostCallback* mHost = nullptr;
    Fragment* mParentFragment = nullptr;
    cdroid::ViewGroup* mContainer = nullptr;
    cdroid::View* mView = nullptr;

    // --- lifecycle callbacks (override in subclasses) ---
    virtual void onInflate(cdroid::Context* ctx, cdroid::AttributeSet* attrs, cdroid::Bundle* savedInstanceState){}
    virtual void onAttach(cdroid::Context* context){}
    virtual void onCreate(cdroid::Bundle* savedInstanceState){}
    virtual cdroid::View* onCreateView(cdroid::LayoutInflater* inflater, cdroid::ViewGroup* container,
                                       cdroid::Bundle* savedInstanceState){ return nullptr; }
    virtual void onViewCreated(cdroid::View* view, cdroid::Bundle* savedInstanceState){}
    virtual void onActivityCreated(cdroid::Bundle* savedInstanceState){}
    virtual void onStart(){}
    virtual void onResume(){}
    virtual void onSaveInstanceState(cdroid::Bundle* outState){}
    virtual void onPause(){}
    virtual void onStop(){}
    virtual void onDestroyView(){}
    virtual void onDestroy(){}
    virtual void onDetach(){}
    virtual void onHiddenChanged(bool hidden){}
    virtual void onLowMemory(){}
    virtual void onConfigurationChanged(){}

    // --- options-menu callbacks (override in subclasses that call setHasOptionsMenu(true)) ---
    virtual void onCreateOptionsMenu(Menu& menu, MenuInflater& inflater){}
    virtual void onPrepareOptionsMenu(Menu& menu){}
    virtual bool onOptionsItemSelected(MenuItem& item){ return false; }
    virtual bool onContextItemSelected(MenuItem& item){ return false; }
    virtual void onDestroyOptionsMenu(){}
    virtual void onOptionsMenuClosed(Menu& menu){}

    // --- owner interface implementations ---
    lifecycle::Lifecycle& getLifecycle() override; // returns mLifecycleRegistry
    lifecycle::ViewModelStore& getViewModelStore() override;
    savedstate::SavedStateRegistry& getSavedStateRegistry() override;
    lifecycle::ViewModelProvider::Factory& getDefaultViewModelProviderFactory() override;
    // View-scoped owner (null before onCreateView / after onDestroyView).
    FragmentViewLifecycleOwner* getViewLifecycleOwner() const { return mViewLifecycleOwner; }

    // --- accessors ---
    cdroid::Context* getContext();
    cdroid::Context* requireContext();
    // androidx Fragment.getActivity: the host Activity. CDROID host type is Window (typedef Window
    // Activity), reached via the FragmentHostCallback.
    cdroid::Window* getActivity() const;
    cdroid::View* requireView();
    cdroid::View* getView() const { return mView; }
    cdroid::Bundle* getArguments() const { return mArguments; }
    void setArguments(cdroid::Bundle* args);
    // androidx Fragment.setTargetFragment/getTargetFragment (Fragment.java):
    // optional target for result-flow between fragments. Borrowed pointer —
    // the target fragment must outlive this fragment's dialog use of it.
    void setTargetFragment(Fragment* fragment, int requestCode) {
        mTargetFragment = fragment;
        mTargetRequestCode = requestCode;
    }
    Fragment* getTargetFragment() const { return mTargetFragment; }
    int getTargetRequestCode() const { return mTargetRequestCode; }
    FragmentManager* getParentFragmentManager();
    FragmentManager* getChildFragmentManager();
    Fragment* getParentFragment() const { return mParentFragment; }
    bool isAdded() const { return mHost != nullptr; }

    // --- options-menu participation (mirrors androidx Fragment) ---
    bool hasOptionsMenu() const { return mHasMenu; }
    bool isMenuVisible() const;
    void setHasOptionsMenu(bool hasMenu);
    void setMenuVisibility(bool menuVisible);
    /* @deprecated androidx Fragment.setUserVisibleHint: flag-only port — the hint-driven
     * menu/loader machinery is superseded by FragmentTransaction.setMaxLifecycle. */
    void setUserVisibleHint(bool isVisibleToUser);
    bool getUserVisibleHint() const { return mUserVisibleHint; }

    /* androidx Fragment.SavedState: state captured by FragmentManager.saveFragmentInstanceState,
     * re-applied with setInitialSavedState before the fragment is (re)added. CDROID backs it
     * with the FragmentState DTO (the port's round-trip unit) instead of a Bundle. */
    class SavedState{
    public:
        explicit SavedState(FragmentState* state);
        ~SavedState();
    private:
        friend class Fragment;
        friend class FragmentManager;
        FragmentState* mState;
    };
    /*androidx: set the initial saved state before the fragment is added (mState must be
     * INITIALIZING). Takes ownership of the wrapped state (androidx shares the Bundle).*/
    void setInitialSavedState(SavedState* state);
    bool isDetached() const { return mDetached; }
    bool isRemoving() const { return mRemoving; }
    bool isResumed() const { return mState == RESUMED; }
    bool isVisible() const;
    bool isInLayout() const { return mInLayout; }
    int getId() const { return mFragmentId; }
    const std::string& getTag() const { return mTag; }

    // --- perform* (driven by FragmentStateManager; defined in fragment.cc) ---
    void performAttach();
    void performCreate(cdroid::Bundle* savedInstanceState);
    void performCreateView(cdroid::LayoutInflater* inflater, cdroid::ViewGroup* container,
                           cdroid::Bundle* savedInstanceState);
    void performViewCreated(cdroid::Bundle* savedInstanceState);
    void performActivityCreated(cdroid::Bundle* savedInstanceState);
    void performStart();
    void performResume();
    void performPause();
    void performStop();
    void performDestroyView();
    void performDestroy();
    void performDetach();

    // --- options-menu perform (driven by FragmentManager.dispatch*OptionsMenu) ---
    bool performCreateOptionsMenu(Menu& menu, MenuInflater& inflater);
    bool performPrepareOptionsMenu(Menu& menu);
    bool performOptionsItemSelected(MenuItem& item);
    bool performContextItemSelected(MenuItem& item);
    void performOptionsMenuClosed(Menu& menu);

protected:
    lifecycle::LifecycleRegistry* mLifecycleRegistry = nullptr; // owned
    lifecycle::ViewModelStore* mViewModelStore = nullptr;        // owned (MVP: per-Fragment)
    savedstate::SavedStateRegistryController* mSavedStateRegistryController = nullptr; // owned
    FragmentViewLifecycleOwner* mViewLifecycleOwner = nullptr;  // owned
    lifecycle::ViewModelProvider::Factory* mDefaultFactory = nullptr; // owned
    std::unique_ptr<FragmentManager> mChildFragmentManager;      // owned; breaks the FM cycle
    FragmentHostCallback* mChildHost = nullptr;                  // nested-fragment host (owned)      // owned; breaks the FM cycle
    int mContentLayoutId = 0;

private:
    // Generates a unique mWho.
    static std::string generateWho();
};

}//namespace cdroid
#endif
