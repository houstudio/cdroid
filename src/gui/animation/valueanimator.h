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
#ifndef __VALUEANIMATOR_H__
#define __VALUEANIMATOR_H__
#include <core/cdroidefs.h>
#include <animation/animatorset.h>
#include <animation/propertyvaluesholder.h>
#include <animation/animationhandler.h>
#include <unordered_map>

namespace cdroid{

class CDROID_PUBLIC_API ValueAnimator:public Animator,public AnimationHandler::AnimationFrameCallback{
public:
    static constexpr int RESTART = 1;
    static constexpr int REVERSE = 2;
    static constexpr int INFINITE= -1;
    typedef CallbackBase<void,ValueAnimator&>AnimatorUpdateListener;
private:
    friend class AnimatorSet;
    static float sDurationScale;
    bool mResumed = false;
    bool mReversing;
    bool mRunning = false;
    bool mStarted = false;
    /* AOSP keeps ONE mStartListenersCalled (Animator.java:102, the base's
     * protected field — the audit's B1 name-hiding bug: this private shadow
     * made ValueAnimator write the shadow while Animator::pause() read the
     * base copy, so the two never synced and pause()'s seek arm was dead
     * for every ValueAnimator). Shadow removed; the five use sites in the
     * .cc resolve to the base field (same access AnimatorSet already uses). */
    bool mAnimationEndRequested = false;
    bool mSelfPulse = true;
    bool mSuppressSelfPulseRequested = false;

    float mOverallFraction = 0.f;
    float mCurrentFraction = 0.f;
    float mDurationScale = -1.f;

    int64_t mPauseTime;
    int64_t mLastFrameTime = -1;
    int64_t mFirstFrameTime= -1;

    int64_t mDuration = 300;
    int64_t mStartDelay = 0;
    int mRepeatCount = 0;
    int mRepeatMode = RESTART;
    const TimeInterpolator* mInterpolator = nullptr;
    static const TimeInterpolator* sDefaultInterpolator;
    // AOSP Animator.java:104 mUpdateListeners = null until the first add; emptied
    // by removal -> back to null. Lazy heap slot.
    std::unique_ptr<std::vector<AnimatorUpdateListener>> mUpdateListeners;
    // Reusable per-frame snapshot of mUpdateListeners (AOSP Animator.mCachedList,
    // Animator.java:95): animateValue iterates the snapshot so listeners may
    // add/remove themselves mid-callback without invalidating the loop, and
    // the capacity is reused across frames (warm path: zero allocation).
    // Materialized on the first animateValue() with listeners; born clean on
    // copy, same rule as mUpdateListeners (see the copy ctor).
    std::unique_ptr<std::vector<AnimatorUpdateListener>> mCallerScratch;
protected:
    bool mStartTimeCommitted;
    bool mInitialized = false;
    int64_t mStartTime = -1;
    float mSeekFraction = -1;
    std::vector<PropertyValuesHolder*>mValues;
    std::unordered_map<std::string,PropertyValuesHolder*>mValuesMap;
private:
    float resolveDurationScale()const;
    int64_t getScaledDuration()const;
    int getCurrentIteration(float fraction);
    float getCurrentIterationFraction(float fraction, bool inReverse);
    float clampFraction(float fraction);
    bool shouldPlayBackward(int iteration, bool inReverse);
    bool isPulsingInternal();
    void notifyStartListeners();
    /* AOSP ValueAnimator.java:1325-1334 — the completeEndAnimation override
     * (reset run flags before the base's end dispatch, mReversing after). */
    void completeEndAnimation(bool isReversing) override;
    /* AOSP ValueAnimator.java:1441/1486 — the seek-family overrides the
     * set walk dispatches into. */
    void animateValuesInRange(int64_t currentPlayTime, int64_t lastPlayTime) override;
    void animateSkipToEnds(int64_t currentPlayTime, int64_t lastPlayTime) override;
    void start(bool playBackwards);
    void startAnimation();
    void endAnimation();
    void addOneShotCommitCallback();
    void removeAnimationCallback();
    void addAnimationCallback(int64_t delay);
protected:
    virtual void animateValue(float fraction);
    void startWithoutPulsing(bool inReverse)override;
    virtual bool animateBasedOnTime(int64_t currentTime);
    void animateBasedOnPlayTime(int64_t currentPlayTime, int64_t lastPlayTime, bool inReverse)override;
    void skipToEndValue(bool inReverse)override;
    bool isInitialized()override;
    bool pulseAnimationFrame(int64_t frameTime)override;
public:
    ValueAnimator();
    ValueAnimator(const ValueAnimator&);
    ~ValueAnimator()override;
    static void setDurationScale(float durationScale);
    static float getDurationScale();
    static bool areAnimatorsEnabled();
    static ValueAnimator* ofInt(const std::vector<int>&);
    static ValueAnimator* ofArgb(const std::vector<int>&);
    static ValueAnimator* ofFloat(const std::vector<float>&);
    static ValueAnimator* ofPropertyValuesHolder(const std::vector<PropertyValuesHolder*>&);

    virtual void setValues(const std::vector<PropertyValuesHolder*>&);
    virtual void setIntValues(const std::vector<int>&);
    virtual void setFloatValues(const std::vector<float>&);
    // AOSP setObjectValues (ValueAnimator.java:596) — the AnimateValue (=
    // java Object) form; a custom evaluator is assignable through
    // setEvaluator afterwards. Deliberately NOT virtual, unlike the
    // setInt/FloatValues siblings above: the parameter carries AnimateValue
    // — nonstd::variant when the library builds at gnu++14, std::variant at
    // a gnu++17 consumer — and a vtable slot is referenced from EVERY
    // subclass-vtable emission, which would break the link of any gnu++17
    // TU deriving ValueAnimator/ObjectAnimator (the test tree) against the
    // gnu++14 library, callers or not. No in-tree call site dispatches
    // through a base pointer (AnimatorInflater et al. are statically
    // typed), so static linkage is observationally identical; the vtable
    // layout also stays untouched for existing C++14 consumers.
    void setObjectValues(const std::vector<AnimateValue>&values);
    std::vector<PropertyValuesHolder*>&getValues();
    const std::vector<PropertyValuesHolder*>&getValues()const;
    PropertyValuesHolder*getValues(int idx);
    PropertyValuesHolder*getValues(const std::string&propname);
    virtual void initAnimation();
    ValueAnimator& setDuration(int64_t duration)override;
    int64_t getDuration()const override;
    int64_t getTotalDuration()override;
    void overrideDurationScale(float durationScale);
    void setCurrentFraction(float fraction);
    virtual void setCurrentPlayTime(int64_t playTime);
    int64_t getCurrentPlayTime();
    int64_t getStartDelay()override;
    void setStartDelay(int64_t startDelay)override;
    static long getFrameDelay();
    static void setFrameDelay(long frameDelay);
    AnimateValue getAnimatedValue();
    AnimateValue getAnimatedValue(const std::string&propertyName);
    void setRepeatCount(int value);
    int  getRepeatCount()const;
    void setRepeatMode(int value);
    int  getRepeatMode()const;
    void addUpdateListener(const AnimatorUpdateListener& listener);
    void removeUpdateListener(const AnimatorUpdateListener& listener);
    void removeAllUpdateListeners();
    void setInterpolator(const TimeInterpolator* value)override;
    const TimeInterpolator* getInterpolator()const override;
    void setEvaluator(TypeEvaluator value);
    void start()override;
    void cancel()override;
    void end()override;
    void resume()override;
    void pause()override;
    bool isRunning()override;
    bool isStarted()override;
    void reverse()override;
    bool canReverse()override;

    void commitAnimationFrame(int64_t frameTime)override;
    bool doAnimationFrame(int64_t frameTime)override;
    float getAnimatedFraction();
    ValueAnimator* clone()const override;
    AnimationHandler& getAnimationHandler()const;
    std::string toString()const override;
};

}//endof namespace
#endif//__VALUEANIMATOR_H__
