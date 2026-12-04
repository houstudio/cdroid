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
        // AOSP pause() dispatch (Animator.java:211).
        notifyPauseListeners(Animator::ON_PAUSE);
    }
}

void Animator::resume() {
    if (mPaused) {
        mPaused = false;
        // AOSP resume() dispatch (Animator.java:228).
        notifyPauseListeners(Animator::ON_RESUME);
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
    /* AOSP addListener (Animator.java:343-348): unconditional add — a
     * duplicate registration is legal and double-notifies; removeListener
     * (java:360) removes one copy per call. The old same-identity dedup arm
     * was a no-GC-era patch (11-05 creep fix) whose functor-pointer compare
     * missed re-assigned lambdas anyway — a half-guard. Retired per the
     * audit's A2 verdict: a half-guard is less faithful than no guard. */
    if (!mListeners) {
        mListeners.reset(new std::vector<AnimatorListener>());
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

/* AOSP Animator.java:739-748 callOnList — the snapshot IS the GC translation
 * there (list.toArray before dispatch); the port copies the vector before
 * the loop for the same mid-dispatch mutation safety. AOSP's mCachedList
 * array-reuse arm is omitted (fresh vector per call — the wave's standing
 * exemption). The caller codes mirror AOSP's AnimatorCaller enum
 * (Animator.java:66-70: ON_START/END/CANCEL/REPEAT + pause pair). */
void Animator::callOnList(std::vector<AnimatorListener>& list, int which, bool isReverse) {
    const size_t size = list.size();
    if (size == 0) return;
    std::vector<AnimatorListener> snapshot = list;
    for (size_t i = 0; i < snapshot.size(); i++) {
        AnimatorListener& l = snapshot[i];
        switch (which) {
        case ON_START:  if (l.onAnimationStart)  l.onAnimationStart(*this, isReverse); break;
        case ON_END:    if (l.onAnimationEnd)    l.onAnimationEnd(*this, isReverse);   break;
        case ON_CANCEL: if (l.onAnimationCancel) l.onAnimationCancel(*this);          break;
        case ON_REPEAT: if (l.onAnimationRepeat)  l.onAnimationRepeat(*this);          break;
        }
    }
}

void Animator::callOnList(std::vector<AnimatorPauseListener>& list, int which) {
    const size_t size = list.size();
    if (size == 0) return;
    std::vector<AnimatorPauseListener> snapshot = list;
    for (size_t i = 0; i < snapshot.size(); i++) {
        AnimatorPauseListener& l = snapshot[i];
        if (which == ON_PAUSE)  { if (l.onAnimationPause)  l.onAnimationPause(*this);  }
        else                    { if (l.onAnimationResume) l.onAnimationResume(*this); }
    }
}

/* AOSP Animator.java:636-641 */
void Animator::notifyListeners(int which, bool isReverse) {
    if (mListeners) callOnList(*mListeners, which, isReverse);
}

/* AOSP Animator.java:649-651 */
void Animator::notifyPauseListeners(int which) {
    if (mPauseListeners) callOnList(*mPauseListeners, which);
}

/* AOSP Animator.java:653-660 — flag flips BEFORE the dispatch (the port's
 * ValueAnimator copy flipped after; single-thread equivalent but the AOSP
 * order re-entrant-correct: a listener starting the animator again sees the
 * gate closed). */
void Animator::notifyStartListeners(bool isReversing) {
    const bool startListenersCalled = mStartListenersCalled;
    mStartListenersCalled = true;
    if (mListeners && !startListenersCalled) {
        notifyListeners(ON_START, isReversing);
    }
}

/* AOSP Animator.java:662-667 */
void Animator::notifyEndListeners(bool isReverse) {
    const bool startListenersCalled = mStartListenersCalled;
    mStartListenersCalled = false;
    if (mListeners && startListenersCalled) {
        notifyListeners(ON_END, isReverse);
    }
}

/* AOSP Animator.java:689-699 — the post-notify arm (java:82 flag, default
 * FALSE) is not ported; the completeEndAnimation call is inline as the
 * flagless path always is. The sp self-pin around the dispatch is the GC
 * reachability window translation: AOSP keeps the animator reachable for
 * the whole end unwind (an in-dispatch listener dropping the last holder
 * cannot collect it mid-call); without the pin, an end listener erasing
 * the last sp slot (LayoutTransition's current-map entries) freed the
 * animator INSIDE its own end dispatch, and the post-dispatch field resets
 * (completeEndAnimation:655's mReversing) wrote freed memory.
 *
 * CONDITIONAL pin: adopt this animator only when it is already sp-held
 * (count > 0). A count of 0 means a raw holder owns it with an explicit
 * delete in its future — sp<T>(T*) is adopting, so pinning a count-0
 * animator makes this temporary the LAST reference and deletes the
 * object at scope exit, out from under the holder (the gdb probe: a
 * raw-held AnimatorSet died inside end()'s dispatch and the test's
 * `delete set` double-freed). Raw new/delete pairs never route through
 * the counter (the Wave-1 invariant); the raw holder is itself the
 * reachability guarantee across this call. */
void Animator::notifyEndListenersFromEndAnimation(bool isReversing) {
    sp<Animator> selfPin(getStrongCount() > 0 ? this : nullptr);
    completeEndAnimation(isReversing);
}

/* AOSP Animator.java:702-708 (@CallSuper) */
void Animator::completeEndAnimation(bool isReversing) {
    // The base's flag flip + gated ON_END dispatch; subclasses override to
    // add their resets around it (ValueAnimator.java:1325-1334) and pass the
    // caller-captured reversing flag through (the base has no mReversing —
    // AOSP Animator.java:707 calls notifyEndListeners with the parameter).
    notifyEndListeners(isReversing);
}

/* AOSP Animator.java:603/609 — default-empty seek bodies. */
void Animator::animateValuesInRange(int64_t /*currentPlayTime*/, int64_t /*lastPlayTime*/) {
}

void Animator::animateSkipToEnds(int64_t /*currentPlayTime*/, int64_t /*lastPlayTime*/) {
}

/* AOSP Animator.java:615-627 — the leaf default contributes its own start
 * and end times (offset-shifted); the LongArray dedupes. */
void Animator::getStartAndEndTimes(std::vector<int64_t>& times, int64_t offset) {
    const int64_t startTime = offset + getStartDelay();
    if (std::find(times.begin(), times.end(), startTime) == times.end()) {
        times.push_back(startTime);
    }
    const int64_t duration = getTotalDuration();
    if (duration != DURATION_INFINITE) {
        const int64_t endTime = duration + offset;
        if (std::find(times.begin(), times.end(), endTime) == times.end()) {
            times.push_back(endTime);
        }
    }
}
}//endof namespace
