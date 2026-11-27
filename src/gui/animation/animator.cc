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
#include <animation/animator.h>
#include <algorithm>
#include <stdexcept>

namespace cdroid{
Animator::~Animator(){
}

Animator*Animator::clone()const{
    // Java's Object.clone() has no C++ equivalent for an abstract base; every
    // concrete subclass (ValueAnimator/ObjectAnimator/AnimatorSet/
    // StateListAnimator) overrides clone(). Returning null here would break
    // AnimatorConstantState::newInstance for any animator that forgets to.
    return nullptr;
}

void Animator::start() {
}

void Animator::cancel() {
}

void Animator::end() {
}

void Animator::pause() {
    // Only started animators, or animators setCurrentPlayTime() has been
    // called on, can be paused — mStartListenersCalled will be true if a
    // seek has happened (Animator.java:206-213).
    if ((isStarted() || mStartListenersCalled) && !mPaused) {
        mPaused = true;
        // AOSP Animator.pause() CLONES the list before dispatching
        // (Animator.java: "final int numListeners = mPauseListeners.size();
        // for (int i = 0; i < numListeners; i++) mPauseListeners.get(i)...",
        // iterating a snapshot): a listener may remove itself (or call
        // removeAllListeners()) mid-callback, and with the lazy heap slot the
        // removal DELETES the very buffer this loop would otherwise walk.
        // Snapshot-then-dispatch — the fourth member of the
        // dispatch-loop-by-value = GC-equivalence family (2026-11-25 fix,
        // flagged by the pool x callback UAF audit; the original range-for
        // over the live buffer was a latent UAF the lazification would have
        // turned from UB into a guaranteed wild pointer).
        if (mPauseListeners) {
            std::vector<AnimatorPauseListener> tmpListeners = *mPauseListeners; // snapshot
            for (auto l:tmpListeners) {
                if(l.onAnimationPause)l.onAnimationPause(*this);
            }
        }
    }
}

void Animator::resume() {
    if (mPaused) {
        mPaused = false;
        // Same AOSP clone-before-dispatch as pause() (Animator.java:resume).
        if (mPauseListeners) {
            std::vector<AnimatorPauseListener> tmpListeners = *mPauseListeners; // snapshot
            for (auto l:tmpListeners)
                if(l.onAnimationResume)l.onAnimationResume(*this);
        }
    }
}

bool Animator::isPaused() {
   return mPaused;
}

int64_t Animator::getTotalDuration() {
    const int64_t duration = getDuration();
    if (duration == DURATION_INFINITE) {
        return DURATION_INFINITE;
    } else {
        return getStartDelay() + duration;
    }
}

const TimeInterpolator* Animator::getInterpolator()const{
    return nullptr;
}

bool Animator::isStarted() {
    // Default method returns value for isRunning(). Subclasses should override to return a
    // real value.
    return isRunning();
}

std::shared_ptr<Animator::AnimatorConstantState> Animator::createConstantState(){
    // Ownership transfer: the constant state adopts this animator (the ACS
    // ctor takes the raw pointer into its sp<Animator> slot - RC Wave 2's
    // single regime crossing). The weak back-ref must be assigned here,
    // after construction — shared_from_this() inside the constructor throws
    // bad_weak_ptr (weak_this is only set once the shared_ptr has taken
    // ownership, i.e. after the ctor returns).
    std::shared_ptr<AnimatorConstantState> cs = std::make_shared<AnimatorConstantState>(this);
    mConstantState = cs;
    return cs;
}

void Animator::addListener(const AnimatorListener& listener) {
    // Same-identity dedup: remove is single-entry, a duplicate registration
    // strands one copy (the 11-05 attach-listener creep class).
    if (!mListeners) {
        mListeners.reset(new std::vector<AnimatorListener>());
    } else if (std::find(mListeners->begin(), mListeners->end(), listener) != mListeners->end()) {
        return;
    }
    mListeners->push_back(listener);
}

void Animator::removeListener(const AnimatorListener& listener){
    if (mListeners) {
        auto it = std::find(mListeners->begin(), mListeners->end(), listener);
        if (it != mListeners->end()) {
            mListeners->erase(it);
            // Animator.java:281-282: a list emptied by removal goes back to null.
            if (mListeners->empty()) mListeners.reset();
        }
    }
}

std::vector<Animator::AnimatorListener> Animator::getListeners() {
    // AOSP returns null; C++ face: an empty vector (by value, as before).
    return mListeners ? *mListeners : std::vector<AnimatorListener>();
}

void Animator::addPauseListener(const AnimatorPauseListener& listener) {
    if (!mPauseListeners) {
        mPauseListeners.reset(new std::vector<AnimatorPauseListener>());
    } else if (std::find(mPauseListeners->begin(), mPauseListeners->end(), listener) != mPauseListeners->end()) {
        return;
    }
    mPauseListeners->push_back(listener);
}

void Animator::removePauseListener(const AnimatorPauseListener& listener){
    if (mPauseListeners) {
        auto it = std::find(mPauseListeners->begin(), mPauseListeners->end(), listener);
        if (it != mPauseListeners->end()) {
            mPauseListeners->erase(it);
            if (mPauseListeners->empty()) mPauseListeners.reset();
        }
    }
}

void Animator::removeAllListeners() {
    // Animator.java:333/337: both lists drop back to null.
    mListeners.reset();
    mPauseListeners.reset();
}

int Animator::getChangingConfigurations() {
    return mChangingConfigurations;
}

void Animator::setChangingConfigurations(int configs) {
    mChangingConfigurations = configs;
}

void Animator::appendChangingConfigurations(int configs) {
    mChangingConfigurations |= configs;
}

void Animator::setupStartValues() {
    //NOTHING
}

void Animator::setupEndValues() {
    //NOTHING
}

void Animator::setTarget(void*target){
    //NOTHING
}

bool Animator::canReverse() {
    return false;
}

void Animator::reverse(){
    throw std::runtime_error("Reverse is not supported");
}

void Animator::setAllowRunningAsynchronously(bool){
    //NOTHING
}

bool Animator::pulseAnimationFrame(int64_t frameTime) {
    // TODO: Need to find a better signal than this. There's a bug in SystemUI that's preventing
    // returning !isStarted() from working.
    return false;
}

void Animator::startWithoutPulsing(bool inReverse) {
    if (inReverse) {
        reverse();
    } else {
        start();
    }
}

void Animator::skipToEndValue(bool inReverse) {
    //NOTHING
}

bool Animator::isInitialized(){
    return true;
}

void Animator::animateBasedOnPlayTime(int64_t currentPlayTime, int64_t lastPlayTime, bool inReverse) {
    //NOTHING
}

AnimatorListenerAdapter::AnimatorListenerAdapter(){
    onAnimationCancel=onAnimationRepeat=onAnimationPause=onAnimationResume=[](Animator&anim){};
    onAnimationEnd=onAnimationStart=[](Animator&aim,bool reverse){};
}

Animator::AnimatorConstantState::AnimatorConstantState(Animator* animator)
    :mAnimator(animator){
    mChangingConf = mAnimator->getChangingConfigurations();
}

int Animator::AnimatorConstantState::getChangingConfigurations() {
    return mChangingConf;
}

Animator* Animator::AnimatorConstantState::newInstance() {
    Animator* clone = mAnimator->clone();
    clone->mConstantState = shared_from_this();
    return clone;
}

}//endof namespace
