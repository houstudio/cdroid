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
// RC Wave 2 base: same libutils LightRefBase seam Wave 1 put under the
// legacy Animation family. A raw new/delete pair never routes through the
// counter (mCount stays 0), so raw-side holders keep working untouched; sp
// holders share an instance the way AOSP's GC does.
#include <utils/LightRefBase.h>
#include <utils/StrongPointer.h>
namespace cdroid{

template <class T>
class ConstantState{
public:
    virtual int getChangingConfigurations()=0;
    virtual T newInstance()=0;
};

class CDROID_PUBLIC_API Animator : public LightRefBase<Animator>{
private:
    class AnimatorConstantState;
public: 
    static constexpr long DURATION_INFINITE = -1;
    
    class AnimatorListener:public EventSet{
    public:
        CallbackBase<void,Animator& /*animation*/, bool/*isReverse*/>onAnimationStart;
        CallbackBase<void,Animator& /*animation*/, bool/*isReverse*/>onAnimationEnd;
        CallbackBase<void,Animator& /*animation*/>onAnimationCancel;
        CallbackBase<void,Animator& /*animation*/>onAnimationRepeat;
    };
    class AnimatorPauseListener:public EventSet{
    public:
         CallbackBase<void,Animator&> onAnimationPause;
         CallbackBase<void,Animator&> onAnimationResume;
    };
private:
    // AOSP keeps a weak back-ref to the constant state so a clone knows it is
    // a cache clone; a strong back-ref would form a cycle and leak. The
    // constant state itself stays on the shared_ptr regime (the cache tables
    // hold shared_ptr<ConstantState<...>>, and the state is NOT a
    // LightRefBase class), so this weak_ptr is exactly the AOSP
    // WeakReference translation and stays as-is under RC Wave 2 - only the
    // SOURCE-ANIMATOR slot inside the state crosses to sp (see the ACS note).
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
    /* AOSP relies on GC; in C++ the constant state OWNS the source animator
     * so cached entries stay valid and are freed when the last cache/clone
     * reference goes away. Callers must not delete an animator after handing
     * it to createConstantState().
     *
     * RC Wave 2 regime split (per-domain, not per-class-tree): the state
     * itself and the cache tables stay on shared_ptr (this class is NOT a
     * LightRefBase object, shared_ptr is its only counter - same regime as
     * the Drawable ConstantState family). The ONE crossing point is the
     * source-animator slot below: the Animator it holds now carries the
     * LightRefBase counter, so this slot must speak sp<Animator> - a
     * shared_ptr here would claim the same delete as decStrong whenever the
     * source is also sp-held (createConstantState on an sp-held animator
     * would double-free), while sp adopting a raw or sp-held animator is
     * safe on every path. Per-object, one counting system claims the final
     * delete: the source - this slot; the clones - whoever adopts them. */
    sp<Animator> mAnimator;
    int mChangingConf;
public:
    AnimatorConstantState(Animator* animator);
    int getChangingConfigurations()override;
    Animator* newInstance()override;
};
}//endof namespace
#endif //__ANIMATOR_H__
