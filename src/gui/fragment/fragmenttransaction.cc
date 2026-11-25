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
#include <fragment/fragmenttransaction.h>
#include <fragment/fragment.h>
namespace cdroid{

FragmentTransaction& FragmentTransaction::addOp(const Op& op){
    Op o = op;
    if(mEnterAnim != 0 || mExitAnim != 0 || mPopEnterAnim != 0 || mPopExitAnim != 0){
        if(o.mEnterAnim == 0)     o.mEnterAnim = mEnterAnim;
        if(o.mExitAnim == 0)      o.mExitAnim = mExitAnim;
        if(o.mPopEnterAnim == 0)  o.mPopEnterAnim = mPopEnterAnim;
        if(o.mPopExitAnim == 0)   o.mPopExitAnim = mPopExitAnim;
    }
    mOps.push_back(o);
    return *this;
}

FragmentTransaction& FragmentTransaction::add(Fragment* fragment, const std::string& tag){
    Op op; op.mCmd = OP_ADD; op.mFragment = fragment;
    if(!tag.empty()) { if (!fragment->mTag) fragment->mTag = new std::string(); *fragment->mTag = tag; }
    return addOp(op);
}

FragmentTransaction& FragmentTransaction::add(int containerViewId, Fragment* fragment){
    return add(containerViewId, fragment, std::string());
}

FragmentTransaction& FragmentTransaction::add(int containerViewId, Fragment* fragment, const std::string& tag){
    fragment->mContainerId = containerViewId;
    if(fragment->mFragmentId == 0) fragment->mFragmentId = containerViewId;
    if(!tag.empty()) { if (!fragment->mTag) fragment->mTag = new std::string(); *fragment->mTag = tag; }
    Op op; op.mCmd = OP_ADD; op.mFragment = fragment;
    return addOp(op);
}

FragmentTransaction& FragmentTransaction::replace(int containerViewId, Fragment* fragment){
    return replace(containerViewId, fragment, std::string());
}

FragmentTransaction& FragmentTransaction::replace(int containerViewId, Fragment* fragment, const std::string& tag){
    fragment->mContainerId = containerViewId;
    if(fragment->mFragmentId == 0) fragment->mFragmentId = containerViewId;
    if(!tag.empty()) { if (!fragment->mTag) fragment->mTag = new std::string(); *fragment->mTag = tag; }
    Op op; op.mCmd = OP_REPLACE; op.mFragment = fragment;
    return addOp(op);
}

FragmentTransaction& FragmentTransaction::remove(Fragment* fragment){
    Op op;
    op.mCmd = OP_REMOVE;
    op.mFragment = fragment;
    return addOp(op);
}

FragmentTransaction& FragmentTransaction::hide(Fragment* fragment){
    Op op;
    op.mCmd = OP_HIDE;
    op.mFragment = fragment;
    return addOp(op);
}

FragmentTransaction& FragmentTransaction::show(Fragment* fragment){
    Op op;
    op.mCmd = OP_SHOW;
    op.mFragment = fragment;
    return addOp(op);
}

FragmentTransaction& FragmentTransaction::detach(Fragment* fragment){
    Op op; op.mCmd = OP_DETACH;
    op.mFragment = fragment;
    return addOp(op);
}

FragmentTransaction& FragmentTransaction::attach(Fragment* fragment){
    Op op;
    op.mCmd = OP_ATTACH;
    op.mFragment = fragment;
    return addOp(op);
}

FragmentTransaction& FragmentTransaction::setPrimaryNavigationFragment(Fragment* fragment){
    Op op;
    op.mCmd = OP_SET_PRIMARY_NAV;
    op.mFragment = fragment;
    return addOp(op);
}
FragmentTransaction& FragmentTransaction::setMaxLifecycle(Fragment* fragment, lifecycle::Lifecycle::State state){
    Op op;
    op.mCmd = OP_SET_MAX_LIFECYCLE;
    op.mFragment = fragment;
    op.mCurrentMaxState = state;
    return addOp(op);
}

FragmentTransaction& FragmentTransaction::addToBackStack(const std::string& name){
    mAddToBackStack = true;
    mName = name;
    return *this;
}

FragmentTransaction& FragmentTransaction::disallowAddToBackStack(){
    mAddToBackStack = false;
    return *this;
}

FragmentTransaction& FragmentTransaction::setReorderingAllowed(bool reorderingAllowed){
    mReorderingAllowed = reorderingAllowed;
    return *this;
}

FragmentTransaction& FragmentTransaction::setCustomAnimations(int enterAnim, int exitAnim, int popEnterAnim, int popExitAnim){
    mEnterAnim = enterAnim;
    mExitAnim = exitAnim;
    mPopEnterAnim = popEnterAnim; mPopExitAnim = popExitAnim;
    return *this;
}

FragmentTransaction& FragmentTransaction::addSharedElement(cdroid::View* sharedElement, const std::string& name){
    if(sharedElement){
        mSharedElements.push_back({sharedElement, name});
    }
    return *this;
}

}//namespace cdroid
