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
#ifndef __FRAGMENTTRANSACTION_H__
#define __FRAGMENTTRANSACTION_H__
#include <core/cdroidefs.h>
/*********************************************************************************
 * Port of androidx.fragment.app.FragmentTransaction (abstract base). Records a
 * list of Ops (add/replace/remove/hide/show/attach/detach). Concrete commit/
 * executeOps is implemented by BackStackRecord.
 *********************************************************************************/
#include <vector>
#include <string>
#include <lifecycle/lifecycle.h>
namespace cdroid{
class View;

class Fragment;
class FragmentFactory;

class CDROID_PUBLIC_API FragmentTransaction{
public:
    // Op commands (verbatim from androidx).
    static const int OP_NULL = 0;
    static const int OP_ADD = 1;
    static const int OP_REPLACE = 2;
    static const int OP_REMOVE = 3;
    static const int OP_HIDE = 4;
    static const int OP_SHOW = 5;
    static const int OP_DETACH = 6;
    static const int OP_ATTACH = 7;
    static const int OP_SET_PRIMARY_NAV = 8;
    static const int OP_UNSET_PRIMARY_NAV = 9;
    static const int OP_SET_MAX_LIFECYCLE = 10;

    struct CDROID_PUBLIC_API Op{
        int mCmd = OP_NULL;
        Fragment* mFragment = nullptr;
        Fragment* mOldFragment = nullptr; // OP_REPLACE: the fragment removed, restored on pop
        int mEnterAnim = 0;
        int mExitAnim = 0;
        int mPopEnterAnim = 0;
        int mPopExitAnim = 0;
        // OP_SET_MAX_LIFECYCLE: the new ceiling (and the prior one, restored on pop).
        lifecycle::Lifecycle::State mCurrentMaxState = lifecycle::Lifecycle::State::RESUMED;
        lifecycle::Lifecycle::State mOldMaxState     = lifecycle::Lifecycle::State::RESUMED;
    };

    virtual ~FragmentTransaction() = default;

    FragmentTransaction& add(Fragment* fragment, const std::string& tag = "");
    FragmentTransaction& add(int containerViewId, Fragment* fragment);
    FragmentTransaction& add(int containerViewId, Fragment* fragment, const std::string& tag);
    FragmentTransaction& replace(int containerViewId, Fragment* fragment);
    FragmentTransaction& replace(int containerViewId, Fragment* fragment, const std::string& tag);
    FragmentTransaction& remove(Fragment* fragment);
    FragmentTransaction& hide(Fragment* fragment);
    FragmentTransaction& show(Fragment* fragment);
    FragmentTransaction& detach(Fragment* fragment);
    FragmentTransaction& attach(Fragment* fragment);
    FragmentTransaction& setPrimaryNavigationFragment(Fragment* fragment);
    FragmentTransaction& setMaxLifecycle(Fragment* fragment, lifecycle::Lifecycle::State state);
    FragmentTransaction& addToBackStack(const std::string& name);
    // AOSP addToBackStack(@Nullable String): a null name is a legal unnamed
    // back-stack entry (e.g. LabelDialogFragment's addToBackStack(null)).
    // std::string(nullptr) throws, so nullptr needs its own route.
    FragmentTransaction& addToBackStack(std::nullptr_t) {
        return addToBackStack(std::string());
    }
    FragmentTransaction& disallowAddToBackStack();
    FragmentTransaction& setReorderingAllowed(bool reorderingAllowed);
    FragmentTransaction& setCustomAnimations(int enterAnim, int exitAnim,
                                             int popEnterAnim = 0, int popExitAnim = 0);
    // Declare a shared element (used by shared-element transitions via FragmentTransitionImpl).
    FragmentTransaction& addSharedElement(cdroid::View* sharedElement, const std::string& name);

    struct CDROID_PUBLIC_API SharedElement{ cdroid::View* view = nullptr; std::string name; };
    const std::vector<SharedElement>& getSharedElements() const { return mSharedElements; }

    bool isEmpty() const { return mOps.empty(); }
    // Read-only access for FragmentManager's batched execution / ownership handling.
    bool isAddedToBackStack() const { return mAddToBackStack; }
    const std::vector<Op>& getOps() const { return mOps; }

    // Concrete subclasses (BackStackRecord) implement commit semantics.
    virtual int commit() = 0;
    virtual int commitAllowingStateLoss() = 0;
    virtual void commitNow() = 0;
    virtual void commitNowAllowingStateLoss() = 0;

protected:
    FragmentTransaction& addOp(const Op& op);
    std::vector<Op> mOps;
    bool mAddToBackStack = false;
    std::string mName;
    bool mReorderingAllowed = false;
    std::vector<SharedElement> mSharedElements;
    int mEnterAnim = 0, mExitAnim = 0, mPopEnterAnim = 0, mPopExitAnim = 0;
};

}//namespace cdroid
#endif
