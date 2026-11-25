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
#ifndef __STATELIST_ANIMATOR_H__
#define __STATELIST_ANIMATOR_H__
#include <core/cdroidefs.h>
#include <animation/valueanimator.h>
namespace cdroid{

class CDROID_PUBLIC_API StateListAnimator{
protected:
    class Tuple;
private:
    friend class AnimatorInflater;
    class CDROID_PUBLIC_API StateListAnimatorConstantState: public std::enable_shared_from_this<StateListAnimatorConstantState>,public ConstantState<StateListAnimator*>{
    protected:
        // Owns the source animator (AOSP relies on GC); see Animator's
        // AnimatorConstantState for the ownership contract.
        std::shared_ptr<StateListAnimator> mAnimator;
        int mChangingConf;
    public:
        StateListAnimatorConstantState(StateListAnimator*animator);
        int getChangingConfigurations()override;
        StateListAnimator*newInstance()override;
    };
private:
    std::vector<Tuple*>mTuples;
    Tuple* mLastMatch;
    Animator*mRunningAnimator;
    class View*mView;
    // weak: the constant state owns the animator, a shared back-ref would cycle.
    std::weak_ptr<StateListAnimatorConstantState> mConstantState;
    ValueAnimator::AnimatorListener mAnimatorListener;
    int mChangingConfigurations;

    void initAnimatorListener();
    void clearTarget();
    void start(Tuple* match);
    void cancel();

public:
    StateListAnimator();
    StateListAnimator(const StateListAnimator&);
    ~StateListAnimator();
    void addState(const std::vector<int>&specs, Animator* animator);
    void setState(const std::vector<int>&state);
    Animator* getRunningAnimator();
    View* getTarget();
    void setTarget(View* view);
    void jumpToCurrentState();
    int getChangingConfigurations()const;
    void setChangingConfigurations(int configs);
    void appendChangingConfigurations(int configs);
    std::shared_ptr<ConstantState<StateListAnimator*>>createConstantState();
};

class CDROID_PUBLIC_API StateListAnimator::Tuple{
public:
    std::vector<int>mSpecs;
    Animator* mAnimator;
    Tuple(const std::vector<int>&specs, Animator* animator);
    ~Tuple();
};

}/*endof namespace*/
#endif//__STATELIST_ANIMATOR_H__
