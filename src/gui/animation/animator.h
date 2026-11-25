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
#ifndef __ANIMATOR_H__
#define __ANIMATOR_H__
#include <core/cdroidefs.h>
#include <vector>
#include <memory>
#include <functional>
#include <animation/interpolators.h>
#include <core/callbackbase.h>
namespace cdroid{

template <class T>
class ConstantState{
public:
    virtual int getChangingConfigurations()=0;
    virtual T newInstance()=0;
};

class CDROID_PUBLIC_API Animator{
private:
    class AnimatorConstantState;
public: 
    static constexpr long DURATION_INFINITE = -1;
    
    class CDROID_PUBLIC_API AnimatorListener:public EventSet{
    public:
        CallbackBase<void,Animator& /*animation*/, bool/*isReverse*/>onAnimationStart;
        CallbackBase<void,Animator& /*animation*/, bool/*isReverse*/>onAnimationEnd;
        CallbackBase<void,Animator& /*animation*/>onAnimationCancel;
        CallbackBase<void,Animator& /*animation*/>onAnimationRepeat;
    };
    class CDROID_PUBLIC_API AnimatorPauseListener:public EventSet{
    public:
         CallbackBase<void,Animator&> onAnimationPause;
         CallbackBase<void,Animator&> onAnimationResume;
    };
private:
    // weak on purpose: the constant state owns this animator (see
    // AnimatorConstantState), a shared back-ref would form a cycle and leak.
    std::weak_ptr<AnimatorConstantState> mConstantState;
protected:
    friend class AnimatorSet;
    bool mPaused = false;
    bool mStartListenersCalled = false;
    int mChangingConfigurations = 0;
    // AOSP Animator.java:40/46 — null until the first add; a list emptied by
    // removal goes back to null (Animator.java:281-282). Lazy heap slots.
    std::unique_ptr<std::vector<AnimatorListener>> mListeners;
    std::unique_ptr<std::vector<AnimatorPauseListener>> mPauseListeners;
    virtual void skipToEndValue(bool inReverse);
    virtual bool isInitialized();
public:
    virtual bool pulseAnimationFrame(int64_t frameTime);
    virtual void startWithoutPulsing(bool inReverse);
    virtual void animateBasedOnPlayTime(int64_t currentPlayTime, int64_t lastPlayTime, bool inReverse);
public:
    virtual ~Animator();
    virtual void start();
    virtual void cancel();
    virtual void end();
    virtual void pause();
    virtual void resume();
    bool isPaused();
    virtual Animator*clone()const;
    virtual int64_t getStartDelay()=0;
    virtual void setStartDelay(int64_t startDelay)=0;
    virtual Animator& setDuration(int64_t duration)=0;
    virtual int64_t getDuration()const=0;
    virtual int64_t getTotalDuration();
    virtual void setInterpolator(const TimeInterpolator* value)=0;
    virtual const TimeInterpolator* getInterpolator()const;
    virtual bool isRunning()=0;
    virtual bool isStarted();
    void addListener(const AnimatorListener& listener);
    void removeListener(const AnimatorListener& listener);
    std::vector<AnimatorListener> getListeners();
    void addPauseListener(const AnimatorPauseListener& listener);
    void removePauseListener(const AnimatorPauseListener& listener);
    void removeAllListeners();
    virtual int getChangingConfigurations();
    void setChangingConfigurations(int configs);
    void appendChangingConfigurations(int configs);
    virtual std::shared_ptr<AnimatorConstantState> createConstantState();
    virtual void setupStartValues();
    virtual void setupEndValues();
    virtual void setTarget(void*target);
    virtual bool canReverse();
    virtual void reverse();
    virtual void setAllowRunningAsynchronously(bool);
    virtual std::string toString()const{return "";}
};

class CDROID_PUBLIC_API AnimatorListenerAdapter:public Animator::AnimatorListener,public Animator::AnimatorPauseListener{
public:
    AnimatorListenerAdapter();
};

class CDROID_PUBLIC_API Animator::AnimatorConstantState:public std::enable_shared_from_this<AnimatorConstantState>,public ConstantState<Animator*> {
    // AOSP relies on GC; in C++ the constant state OWNS the source animator
    // (shared_ptr adopts the raw pointer) so cached entries stay valid and are
    // freed when the last cache/clone reference goes away. Callers must not
    // delete an animator after handing it to createConstantState().
    std::shared_ptr<Animator> mAnimator;
    int mChangingConf;
public:
    AnimatorConstantState(Animator* animator);
    int getChangingConfigurations()override;
    Animator* newInstance()override;
};
}//endof namespace
#endif //__ANIMATOR_H__
