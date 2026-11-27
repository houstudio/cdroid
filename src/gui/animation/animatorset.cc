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
#include <animation/animatorset.h>
#include <animation/objectanimator.h>
#include <porting/cdlog.h>
#include <algorithm>

namespace cdroid{

AnimatorSet::AnimatorSet():Animator(),mSeekState(this){
    mDelayAnim = ValueAnimator::ofFloat({0.f, 1.f});
    mDelayAnim->setDuration(0);
    mRootNode  = new Node(mDelayAnim);
    mNodeMap.insert({mDelayAnim, mRootNode});
    mNodes.push_back(mRootNode);
    // Set the flag to ignore calling end() without start() for pre-N releases
    //VERSION_CODES.N=24,VERSION_CODES.O=26,Android9(Pie)=28;
    mShouldIgnoreEndWithoutStart = false;
    const bool isPreO = false;//app.getApplicationInfo().targetSdkVersion < Build.VERSION_CODES.O
    mShouldResetValuesAtStart = !isPreO;
    mEndCanBeCalled = !isPreO;
    mTotalDuration = 0;
    mDummyListener.onAnimationEnd=[this](Animator&animation,bool isReverse){
        auto it = mNodeMap.find(&animation);
        if(it==mNodeMap.end()){
            throw std::runtime_error("Error: animation ended is not in the node map");
        }
        it->second->mEnded = true;
    };
}

AnimatorSet::AnimatorSet(const AnimatorSet&other)
  :Animator(),mSeekState(this){
    const int nodeCount = other.mNodes.size();
    mStarted = false;
    mLastFrameTime = -1;
    mFirstFrame = -1;
    mLastEventId = -1;
    mPaused = false;
    mPauseTime = -1;
    mSelfPulse = true;
    mStartListenersCalled = false;
    mReversing = false;
    mShouldResetValuesAtStart = other.mShouldResetValuesAtStart;
    mShouldIgnoreEndWithoutStart = other.mShouldIgnoreEndWithoutStart;
    // super.clone() carries the flag; without this every cloned set read an
    // indeterminate bool in forceToEnd() (UB).
    mEndCanBeCalled = other.mEndCanBeCalled;
    /* AOSP super.clone() carries the WHOLE field set (java:1505-1584);
     * the port's copy-ctor dropped four of them — a cloned set with
     * startDelay/duration/interpolator/totalDuration lost all four
     * (updateAnimatorsDuration then re-zeroed the delay anim's window). */
    mStartDelay = other.mStartDelay;
    mDuration = other.mDuration;   // audit B2: java:1512 setDuration round-trips
    mInterpolator = other.mInterpolator;
    mTotalDuration = other.mTotalDuration;
    mDependencyDirty = true;

    mDummyListener.onAnimationEnd=[this](Animator&animation,bool isReverse){
        auto it = mNodeMap.find(&animation);
        if(it==mNodeMap.end()){
            throw std::runtime_error("Error: animation ended is not in the node map");
        }
        it->second->mEnded = true;
    };

    // Walk through the old nodes list, cloning each node and adding it to the new nodemap.
    // One problem is that the old node dependencies point to nodes in the old AnimatorSet.
    // We need to track the old/new nodes in order to reconstruct the dependencies in the clone.

    std::unordered_map<Node*,Node*>clonesMap;
    for (Node*node:other.mNodes){
        Node* nodeClone = node->clone();
        // Remove the old internal listener from the cloned child
        nodeClone->mAnimation->removeListener(mDummyListener);
        clonesMap.insert({node, nodeClone});
        mNodes.push_back(nodeClone);
        mNodeMap.insert({nodeClone->mAnimation.get(), nodeClone});
    }

    mRootNode = clonesMap.find(other.mRootNode)->second;
    mDelayAnim = (ValueAnimator*) this->mRootNode->mAnimation.get();

    // Now that we've cloned all of the nodes, we're ready to walk through their
    // dependencies, mapping the old dependencies to the new nodes
    for (int i = 0; i < nodeCount; i++) {
        Node* node = other.mNodes.at(i);
        // Update dependencies for node's clone
        Node* nodeClone = clonesMap.find(node)->second;
        // AOSP uses Map#get() here, which tolerates a stale mLatestParent
        // (missing key -> null). find()->second dereferenced end() and crashed
        // when cloning a set whose nodes were mutated by a previous run.
        nodeClone->mLatestParent = nullptr;
        if (node->mLatestParent != nullptr) {
            auto parentIt = clonesMap.find(node->mLatestParent);
            if (parentIt != clonesMap.end()) nodeClone->mLatestParent = parentIt->second;
        }
        // AOSP remaps with List.set(j, clone): in-place REPLACEMENT of the
        // pointers Node::clone() copied from the source set. push_back would
        // keep the source pointers and append the remapped ones, so every
        // cloned node would still reference the source set's nodes — which
        // dangle once the source AnimatorSet is deleted (e.g. the
        // configuration-bound animator cache flush) and SIGSEGV
        // createDependencyGraph. Vector entries always come from
        // getNodeForAnimation, hence are in mNodes and in clonesMap; .at()
        // fails loudly if that invariant ever breaks.
        int size = node->mChildNodes.size();
        for (int j = 0; j < size; j++) {
            nodeClone->mChildNodes.at(j) = clonesMap.at(node->mChildNodes.at(j));
        }
        size = node->mSiblings.size();
        for (int j = 0; j < size; j++) {
            nodeClone->mSiblings.at(j) = clonesMap.at(node->mSiblings.at(j));
        }
        size = node->mParents.size();
        for (int j = 0; j < size; j++) {
            nodeClone->mParents.at(j) = clonesMap.at(node->mParents.at(j));
        }
    }
}

AnimatorSet::~AnimatorSet(){
    // The AnimationHandler's callback list holds raw AnimationFrameCallback*
    // entries: a set deleted while registered (running / paused / delayed)
    // would dangle there and the next ObjectAnimator::start() ->
    // autoCancelBasedOn() dynamic_casts freed memory. Java never hits this
    // (the handler's reference keeps a running set reachable); mirror that by
    // unregistering on destruction, exactly like ~ValueAnimator does.
    removeAnimationCallback();
    /* AOSP NEVER deletes user children (AnimatorSet.java frees nothing;
     * GC owns them). Node's sp<Animator> now carries that contract: each
     * node releases its child — a child another holder still shares (a
     * second set, or app code alongside) simply survives, and the OLD
     * "delete every nd.first" takeover loop is retired. mDummyListener's
     * raw [this] capture is safe in this order: cancel() has already
     * ended every running child above (its end listener fired while this
     * was alive — the dtor-cancel sequence, not the reference-cycle
     * translation the review banned). */
    for(auto nd:mNodes)
        delete nd;
    /* mEvents is a value vector; mSeekState is a member; mBuilders is gone
     * (the header note). */
    mNodeMap.clear();
    mNodes.clear();
}

void AnimatorSet::playTogether(const std::vector<Animator*>&items){
    const int size = (int)items.size();
    if(size){
        Builder builder(this,items[0]);
        for (int i = 1; i < size; ++i) {
            builder.with(items[i]);
        }
    }
}

void AnimatorSet::playSequentially(const std::vector<Animator*>&items){
    const size_t size = items.size();
    if(size==1){
        play(items[0]);
    } else {
        for (int i = 0; i < int(size - 1); ++i) {
            play(items[i]).before(items[i + 1]);
        }
    }
}

std::vector<Animator*> AnimatorSet::getChildAnimations()const{
    std::vector<Animator*> childList;
    size_t size = mNodes.size();
    for (size_t i = 0; i < size; i++) {
        Node* node = mNodes.at(i);
        if (node != mRootNode) {
            childList.push_back(node->mAnimation.get());
        }
    }
    return childList;
}

void AnimatorSet::setTarget(void*target){
    for (auto node:mNodes){//int i = 0; i < size; i++) {
        Animator* animation = node->mAnimation.get();
        if (dynamic_cast<AnimatorSet*>(animation)) {
            ((AnimatorSet*)animation)->setTarget(target);
        } else if (dynamic_cast<ObjectAnimator*>(animation)) {
            ((ObjectAnimator*)animation)->setTarget(target);
        }
    }
}

int AnimatorSet::getChangingConfigurations() {
    int conf = Animator::getChangingConfigurations();
    size_t nodeCount = mNodes.size();
    for (int i = 0; i < nodeCount; i ++) {
        conf |= mNodes.at(i)->mAnimation->getChangingConfigurations();
    }
    return conf;
}

void AnimatorSet::setInterpolator(const TimeInterpolator* interpolator) {
    mInterpolator = interpolator;
}

const TimeInterpolator* AnimatorSet::getInterpolator() const{
    return mInterpolator;
}

AnimatorSet::Builder AnimatorSet::play(Animator* anim){
    /* AOSP play() (java:403-408): a transient chaining helper — by value,
     * zero set-side storage (the heap Builder + mBuilders accumulation
     * was the leak-patch-on-leak this wave retires; see the header note).
     * The null arm returns a detached helper (AOSP throws; the port's
     * existing null-tolerance contract — callers test the node instead). */
    return Builder(this, anim);
}

void AnimatorSet::cancel(){
    if (isStarted()|| mStartListenersCalled) {
        if (mListeners) {
            std::vector<AnimatorListener>tmpListener = *mListeners;
            for (auto& ls:tmpListener) {
                if(ls.onAnimationCancel)ls.onAnimationCancel(*this);
            }
        }
        /* AOSP callOnPlayingSet (java:446-454): cached-size index walk over
         * the LIVE list — mid-walk additions wait out of the cached size;
         * removals don't strand (the finished-sweep below is the remover).
         * The old full-snapshot copy retired (audit: one AOSP pattern, the
         * file had two idioms). */
        const size_t playingCount = mPlayingSet.size();
        for (size_t i = 0; i < playingCount; i++) {
            mPlayingSet.at(i)->mAnimation->cancel();
        }
        mPlayingSet.clear();
        endAnimation();
    }
}

void AnimatorSet::forceToEnd() {
    if (mEndCanBeCalled) {
        end();
        return;
    }

    // Note: we don't want to combine this case with the end() method below because in
    // the case of developer calling end(), we still need to make sure end() is explicitly
    // called on the child animators to maintain the old behavior.
    if (mReversing) {
        handleAnimationEvents(mLastEventId, 0, getTotalDuration());
    } else {
        int64_t zeroScalePlayTime = getTotalDuration();
        if (zeroScalePlayTime == DURATION_INFINITE) {
            // Use a large number for the play time.
            zeroScalePlayTime = INT_MAX;//Integer.MAX_VALUE;
        }
        handleAnimationEvents(mLastEventId, int(mEvents.size() - 1), zeroScalePlayTime);
    }
    mPlayingSet.clear();
    endAnimation();
}

void AnimatorSet::end() {
    if (mShouldIgnoreEndWithoutStart && !isStarted()) {
        return;
    }
    if (isStarted()) {
        // android-35 AnimatorSet.java:484 — "mStarted = false; // don't allow
        // reentrancy": a child's end listener firing synchronously inside the
        // sweep below can call back into end() and re-run it. The port was
        // missing this guard (flagged in the audit as end()'s second
        // divergence).
        mStarted = false;
        // Iterate the animations that haven't finished or haven't started, and end them.
        if (mReversing) {
            // Between start() and first frame, mLastEventId would be unset (i.e. -1)
            mLastEventId = (mLastEventId == -1 )? int(mEvents.size()) : mLastEventId;
            // android-35 AnimatorSet.java:489: LOCAL loop variable — a child's
            // end/reverse listener re-entering end()/endAnimation() resets the
            // MEMBER to -1 mid-sweep, so looping on the member lets reentry
            // clobber the iteration (truncation, or a full re-scan from -1).
            for (int eventId = mLastEventId - 1; eventId >= 0; eventId--) {
                AnimationEvent& event = mEvents.at(eventId);
                Animator* anim = event.mNode->mAnimation.get();
                auto it=mNodeMap.find(anim);
                if (it->second->mEnded) {
                    continue;
                }
                if (event.mEvent == AnimationEvent::ANIMATION_END) {
                    anim->reverse();
                } else if (event.mEvent == AnimationEvent::ANIMATION_DELAY_ENDED
                        && anim->isStarted()) {
                    // Make sure anim hasn't finished before calling end() so that we don't end
                    // already ended animations, which will cause start and end callbacks to be
                    // triggered again.
                    anim->end();
                }
            }
        } else {
            // android-35 AnimatorSet.java:506: LOCAL loop variable — the member
            // is read once as the starting point and nothing is written back
            // (endAnimation() below owns the post-end state). Local also makes
            // the int-vs-int comparison naturally safe for the -1 sentinel that
            // the old size_t promotion wrapped into ULONG_MAX (zero-iteration
            // bug), and immune to the mid-sweep reentry reset above.
            for (int eventId = mLastEventId + 1; eventId < (int)mEvents.size(); eventId++) {
                // Avoid potential reentrant loop caused by child animators manipulating
                // AnimatorSet's lifecycle (i.e. not a recommended approach).
                AnimationEvent& event = mEvents.at(eventId);
                Animator* anim = event.mNode->mAnimation.get();
                auto it = mNodeMap.find(anim);
                if (it->second->mEnded) {
                    continue;
                }
                if (event.mEvent == AnimationEvent::ANIMATION_START) {
                    anim->start();
                } else if ((event.mEvent == AnimationEvent::ANIMATION_END) && anim->isStarted()) {
                    // Make sure anim hasn't finished before calling end() so that we don't end
                    // already ended animations, which will cause start and end callbacks to be
                    // triggered again.
                    anim->end();
                }
            }
        }
        mPlayingSet.clear();
    }
    endAnimation();
}

bool AnimatorSet::isRunning() {
    if (mStartDelay == 0) {
        return mStarted;
    }
    return mLastFrameTime > 0;
}

bool AnimatorSet::isStarted() {
    return mStarted;
}

int64_t AnimatorSet::getStartDelay() {
    return mStartDelay;
}

void AnimatorSet::setStartDelay(int64_t startDelay) {
    // Clamp start delay to non-negative range.
    if (startDelay < 0) {
        LOGW("Start delay should always be non-negative");
        startDelay = 0;
    }
    int64_t delta = startDelay - mStartDelay;
    if (delta == 0) {
        return;
    }
    mStartDelay = startDelay;
    if (!mDependencyDirty) {
        // Dependency graph already constructed, update all the nodes' start/end time
        for (Node*node:mNodes){//int i = 0; i < size; i++) {
            if (node == mRootNode) {
                node->mEndTime = mStartDelay;
            } else {
                node->mStartTime = (node->mStartTime == DURATION_INFINITE) ?
                        DURATION_INFINITE : node->mStartTime + delta;
                node->mEndTime = (node->mEndTime == DURATION_INFINITE) ?
                        DURATION_INFINITE : node->mEndTime + delta;
            }
        }
        // Update total duration, if necessary.
        if (mTotalDuration != DURATION_INFINITE) {
            mTotalDuration += delta;
        }
    }
}

int64_t AnimatorSet::getDuration()const{
    return mDuration;
}

Animator& AnimatorSet::setDuration(int64_t duration) {
    if (duration < 0) {
        // The temporary was constructed but never thrown — a dead expression
        // that silently accepted negative durations (AOSP throws
        // IllegalArgumentException; sibling ValueAnimator::setDuration throws).
        throw std::logic_error("duration must be a value of zero or greater");
    }
    mDependencyDirty = true;
    // Just record the value for now - it will be used later when the AnimatorSet starts
    mDuration = duration;
    return *this;
}

void AnimatorSet::setupStartValues() {
    LOGD("%d nodes",mNodes.size());
    for (Node*node:mNodes) {
        if (node != mRootNode) {
            node->mAnimation->setupStartValues();
        }
    }
}

void AnimatorSet::setupEndValues() {
    for (Node*node:mNodes){
        if (node != mRootNode) {
            node->mAnimation->setupEndValues();
        }
    }
}

void AnimatorSet::pause() {
    const bool previouslyPaused = mPaused;
    Animator::pause();
    if (!previouslyPaused && mPaused) {
        mPauseTime = -1;
        // android-36 callOnPlayingSet(Animator::pause): pause propagates to the
        // playing children (their pause state + pause listeners). AOSP
        // cached-size index walk (java:446-454), same as cancel().
        const size_t playingCount = mPlayingSet.size();
        for (size_t i = 0; i < playingCount; i++) {
            mPlayingSet.at(i)->mAnimation->pause();
        }
    }
}

void AnimatorSet::resume() {
    const bool previouslyPaused = mPaused;
    Animator::resume();
    if (previouslyPaused && !mPaused) {
        if (mPauseTime >= 0) {
            addAnimationCallback(0);
        }
        // android-36 callOnPlayingSet(Animator::resume): cached-size index
        // walk (java:446-454), same as cancel()/pause().
        const size_t playingCount = mPlayingSet.size();
        for (size_t i = 0; i < playingCount; i++) {
            mPlayingSet.at(i)->mAnimation->resume();
        }
    }
}

void AnimatorSet::start() {
    start(false, true);
}

void AnimatorSet::startWithoutPulsing(bool inReverse) {
    start(inReverse, false);
}

void AnimatorSet::initAnimation() {
    if (mInterpolator != nullptr) {
        for (int i = 0; i < mNodes.size(); i++) {
            Node* node = mNodes.at(i);
            node->mAnimation->setInterpolator(mInterpolator);
        }
    }
    updateAnimatorsDuration();
    createDependencyGraph();
}

void AnimatorSet::start(bool inReverse, bool selfPulse) {
    // android-36: an identical re-start of a started set is a complete no-op.
    if ((inReverse == mReversing) && (selfPulse == mSelfPulse) && mStarted) {
        return;
    }
    mStarted = true;
    mSelfPulse = selfPulse;
    mPaused = false;
    mPauseTime = -1;

    for (Node*node:mNodes) {
        node->mEnded = false;
        node->mAnimation->setAllowRunningAsynchronously(false);
    }

    initAnimation();
    if (inReverse && !canReverse()) {
        throw std::runtime_error("Cannot reverse infinite AnimatorSet");
    }

    mReversing = inReverse;

    // Now that all dependencies are set up, start the animations that should be started.
    const bool IsEmptySet = isEmptySet(this);
    if (!IsEmptySet) {
        startAnimation();
    }

    // Animator.notifyStartListeners once-gate: a mid-run reverse() re-enters
    // start(true, true) past the identical-restart early-return and must NOT
    // re-fire onAnimationStart; the flag pairs with endAnimation()'s gate
    // (fires onAnimationEnd only when start listeners were called).
    notifyStartListeners(inReverse);
    if (IsEmptySet) {
        // In the case of empty AnimatorSet, or 0 duration scale, we will trigger the
        // onAnimationEnd() right away.
        end();
    }
}

bool AnimatorSet::isEmptySet(AnimatorSet* set) {
    if (set->getStartDelay() > 0) {
        return false;
    }
    std::vector<Animator*>childAnimators = set->getChildAnimations();
    for (Animator*anim:childAnimators) {
        if (!(dynamic_cast<AnimatorSet*>(anim))) {
            // Contains non-AnimatorSet, not empty.
            return false;
        } else {
            if (!isEmptySet((AnimatorSet*) anim)) {
                return false;
            }
        }
    }
    return true;
}

void AnimatorSet::updateAnimatorsDuration() {
    if (mDuration >= 0) {
        // If the duration was set on this AnimatorSet, pass it along to all child animations
        for (Node*node:mNodes) {
            // TODO: don't set the duration of the timing-only nodes created by AnimatorSet to
            // insert "play-after" delays
            node->mAnimation->setDuration(mDuration);
        }
    }
    mDelayAnim->setDuration(mStartDelay);
}

void AnimatorSet::skipToEndValue(bool inReverse) {
    // android-35/36 replaced the android-12 "Children must be initialized"
    // throw with lazy init: initChildren() self-guards via isInitialized()
    // (mChildrenInitialized is set before the recursive skipToEndValue call,
    // so the mutual recursion terminates exactly as in AOSP). The throw used
    // to fire on running-set seeks because setCurrentPlayTime already has the
    // 35/36 eager-seek shape — a hybrid no AOSP version ever had.
    initAnimation();
    initChildren();

    // Calling skip to the end in the sequence that they would be called in a forward/reverse
    // run, such that the sequential animations modifying the same property would have
    // the right value in the end.
    if (inReverse) {
        for (int i = int(mEvents.size() - 1); i >= 0; i--) {
            if (mEvents.at(i).mEvent == AnimationEvent::ANIMATION_DELAY_ENDED) {
                mEvents.at(i).mNode->mAnimation->skipToEndValue(true);
            }
        }
    } else {
        for (int i = 0; i < mEvents.size(); i++) {
            if (mEvents.at(i).mEvent == AnimationEvent::ANIMATION_END) {
                mEvents.at(i).mNode->mAnimation->skipToEndValue(false);
            }
        }
    }
}

/* AOSP android-36 AnimatorSet.java:836-890 — the seek boundary walk.
 * (Wave 2 audit knife-4 B4: replaces the android-12 monolith whose
 * ~30-line once-gate emulation accumulated three patch layers; the gates
 * now live where AOSP puts them — animateSkipToEnds' trailing
 * notifyEndListeners :942/:975 and animateValuesInRange's leading
 * notifyStartListeners :984-992 — driven by the per-boundary stepping.) */
void AnimatorSet::animateBasedOnPlayTime(int64_t currentPlayTime, int64_t lastPlayTime, bool inReverse){
    if( (currentPlayTime<0) || (lastPlayTime<-1)){
        // android-35:830 — the inactive seek sentinel (-1) is legal here.
        throw std::logic_error("Error: Play time should never be negative.");
    }
    if (inReverse) {
        if (getTotalDuration() == DURATION_INFINITE) {
            throw std::logic_error("Cannot reverse AnimatorSet with infinite duration");
        }
        // java:847-853: convert the play times to the forward direction
        // (plain total; the "- mStartDelay" the old code carried was an
        // android-12 leftover).
        int64_t duration = getTotalDuration();
        currentPlayTime = std::min(currentPlayTime, duration);
        currentPlayTime = duration - currentPlayTime;
        lastPlayTime = duration - lastPlayTime;
    }

    const std::vector<int64_t>& startEndTimes = ensureChildStartAndEndTimes();
    int index = findNextIndex(lastPlayTime, startEndTimes);
    const int endIndex = findNextIndex(currentPlayTime, startEndTimes);

    // java:864-870: step through the boundaries in order so an animator
    // finishing earlier never has its value overridden by a later finisher.
    if (currentPlayTime >= lastPlayTime) {
        while (index < endIndex) {
            const int64_t playTime = startEndTimes[index];
            if (lastPlayTime != playTime) {
                animateSkipToEnds(playTime, lastPlayTime);
                animateValuesInRange(playTime, lastPlayTime);
                lastPlayTime = playTime;
            }
            index++;
        }
    } else {
        while (index > endIndex) {
            index--;
            const int64_t playTime = startEndTimes[index];
            if (lastPlayTime != playTime) {
                animateSkipToEnds(playTime, lastPlayTime);
                animateValuesInRange(playTime, lastPlayTime);
                lastPlayTime = playTime;
            }
        }
    }
    if (currentPlayTime != lastPlayTime) {
        animateSkipToEnds(currentPlayTime, lastPlayTime);
        animateValuesInRange(currentPlayTime, lastPlayTime);
    }
}

/* AOSP java:896-906 */
int AnimatorSet::findNextIndex(int64_t playTime, const std::vector<int64_t>& startEndTimes) const {
    // std::lower_bound == Arrays.binarySearch's insertion semantics; the
    // exact-hit case advances past it (java:903-904).
    const auto it = std::lower_bound(startEndTimes.begin(), startEndTimes.end(), playTime);
    const int index = (int)(it - startEndTimes.begin());
    if (it != startEndTimes.end() && *it == playTime) {
        return index + 1;
    }
    return index;
}

/* AOSP java:1020-1029 */
const std::vector<int64_t>& AnimatorSet::ensureChildStartAndEndTimes() {
    if (mChildStartAndStopTimes.empty()) {
        getStartAndEndTimes(mChildStartAndStopTimes, 0);
        std::sort(mChildStartAndStopTimes.begin(), mChildStartAndStopTimes.end());
    }
    return mChildStartAndStopTimes;
}

/* AOSP java:1031-1042 */
void AnimatorSet::getStartAndEndTimes(std::vector<int64_t>& times, int64_t offset) {
    const size_t eventsSize = mEvents.size();
    for (size_t i = 0; i < eventsSize; i++) {
        AnimationEvent& event = mEvents[i];
        if (event.mEvent == AnimationEvent::ANIMATION_DELAY_ENDED
                && event.mNode->mStartTime != DURATION_INFINITE) {
            event.mNode->mAnimation->getStartAndEndTimes(times, offset + event.mNode->mStartTime);
        }
    }
}

/* AOSP java:908-978 — reverse walk (END events back-to-front) or forward
 * walk (DELAY_ENDED front-to-back); the notify arms at :942/:975 are the
 * once-gates the old emulation approximated. */
void AnimatorSet::animateSkipToEnds(int64_t currentPlayTime, int64_t lastPlayTime) {
    initAnimation();

    if (lastPlayTime > currentPlayTime) {
        notifyStartListeners(true);
        for (int i = (int)mEvents.size() - 1; i >= 0; i--) {
            AnimationEvent& event = mEvents[i];
            Node* node = event.mNode;
            if (event.mEvent == AnimationEvent::ANIMATION_END
                    && node->mStartTime != DURATION_INFINITE) {
                Animator* animator = node->mAnimation.get();
                const int64_t start = node->mStartTime;
                const int64_t end = node->mTotalDuration == DURATION_INFINITE
                        ? INT64_MAX : node->mEndTime;
                if (currentPlayTime <= start && start < lastPlayTime) {
                    animator->animateSkipToEnds(0, lastPlayTime - node->mStartTime);
                    /* AOSP mPlayingSet.remove (java:957) — a true erase;
                     * the bare std::remove only shifted the entry to the
                     * tail, poisoning the doAnimationFrame finished check
                     * and re-pulsing skipped nodes. */
                    mPlayingSet.erase(std::remove(mPlayingSet.begin(), mPlayingSet.end(), node),
                            mPlayingSet.end());
                } else if (start <= currentPlayTime && currentPlayTime <= end) {
                    animator->animateSkipToEnds(currentPlayTime - node->mStartTime,
                            lastPlayTime - node->mStartTime);
                }
            }
        }
        if (currentPlayTime <= 0) {
            notifyEndListeners(true);
        }
    } else {
        notifyStartListeners(false);
        const size_t eventsSize = mEvents.size();
        for (size_t i = 0; i < eventsSize; i++) {
            AnimationEvent& event = mEvents[i];
            Node* node = event.mNode;
            if (event.mEvent == AnimationEvent::ANIMATION_DELAY_ENDED
                    && node->mStartTime != DURATION_INFINITE) {
                Animator* animator = node->mAnimation.get();
                const int64_t start = node->mStartTime;
                const int64_t end = node->mTotalDuration == DURATION_INFINITE
                        ? INT64_MAX : node->mEndTime;
                if (lastPlayTime < end && end <= currentPlayTime) {
                    animator->animateSkipToEnds(end - node->mStartTime,
                            lastPlayTime - node->mStartTime);
                    /* AOSP mPlayingSet.remove (java:961) — true erase. */
                    mPlayingSet.erase(std::remove(mPlayingSet.begin(), mPlayingSet.end(), node),
                            mPlayingSet.end());
                } else if (start <= currentPlayTime && currentPlayTime <= end) {
                    animator->animateSkipToEnds(currentPlayTime - node->mStartTime,
                            lastPlayTime - node->mStartTime);
                }
            }
        }
        /* INTENTIONAL DIVERGENCE from AOSP (Wave 2 audit): java:975 is a
         * bare currentPlayTime >= getTotalDuration() — the infinite set's
         * DURATION_INFINITE (-1) sentinel leaks into that compare, so
         * AOSP fires an ON_END on the FIRST boundary step of a forward
         * seek in a started infinite set. A sentinel leak, not a design;
         * the old port's INFINITE break carried the same intent. The
         * guard keeps the end gate for finite sets only. */
        if (getTotalDuration() != DURATION_INFINITE && currentPlayTime >= getTotalDuration()) {
            notifyEndListeners(false);
        }
    }
}

/* AOSP java:980-1018 — the leading start-gate + the per-child in-range
 * drive. */
void AnimatorSet::animateValuesInRange(int64_t currentPlayTime, int64_t lastPlayTime) {
    initAnimation();

    if (lastPlayTime < 0 || (lastPlayTime == 0 && currentPlayTime > 0)) {
        notifyStartListeners(false);
    } else {
        const int64_t duration = getTotalDuration();
        if (duration >= 0
                && (lastPlayTime > duration
                        || (lastPlayTime == duration && currentPlayTime < duration))) {
            notifyStartListeners(true);
        }
    }

    const size_t eventsSize = mEvents.size();
    for (size_t i = 0; i < eventsSize; i++) {
        AnimationEvent& event = mEvents[i];
        Node* node = event.mNode;
        if (event.mEvent == AnimationEvent::ANIMATION_DELAY_ENDED
                && node->mStartTime != DURATION_INFINITE) {
            Animator* animator = node->mAnimation.get();
            const int64_t start = node->mStartTime;
            const int64_t end = node->mTotalDuration == DURATION_INFINITE
                    ? INT64_MAX : node->mEndTime;
            if ((start < currentPlayTime && currentPlayTime < end)
                    || (start == currentPlayTime && lastPlayTime < start)
                    || (end == currentPlayTime && lastPlayTime > end)) {
                animator->animateValuesInRange(currentPlayTime - node->mStartTime,
                        std::max((int64_t)-1, lastPlayTime - node->mStartTime));
            }
        }
    }
}

bool AnimatorSet::isInitialized() {
    if (mChildrenInitialized) {
        return true;
    }

    bool allInitialized = true;
    for (Node*node:mNodes){//int i = 0; i < mNodes.size(); i++) {
        if (!node->mAnimation->isInitialized()) {
            allInitialized = false;
            break;
        }
    }
    mChildrenInitialized = allInitialized;
    return mChildrenInitialized;
}

void AnimatorSet::skipToStartValue(bool inReverse){
     skipToEndValue(!inReverse);
}

void AnimatorSet::setCurrentPlayTime(int64_t playTime){
    if (mReversing && (getTotalDuration() == DURATION_INFINITE)) {
        // Should never get here
        throw std::logic_error("Error: Cannot seek in reverse in an infinite AnimatorSet");
    }

    if (((getTotalDuration() != DURATION_INFINITE) && (playTime > getTotalDuration() - mStartDelay))
            || (playTime < 0)) {
        throw std::logic_error("Error: Play time should always be in between 0 and duration.");
    }

    initAnimation();

    // android-35/36:1084-1098 — the seek applies to not-started AND paused
    // sets; the mReversing throw is qualified with !isStarted() (android-12's
    // unqualified arm throws on every paused+reversing seek), and the seek
    // state + animateBasedOnPlayTime run unconditionally so a running set
    // seeks eagerly and the next frame reconciles.
    const int64_t lastPlayTime = mSeekState.getPlayTime();
    if (!isStarted() || isPaused()) {
        if (mReversing && !isStarted()) {
            throw std::logic_error("Error: Something went wrong. mReversing should not be set when AnimatorSet is not started.");
        }
        if (!mSeekState.isActive()) {
            findLatestEventIdForTime(0);
            // Set all the values to start values.
            initChildren();
            skipToStartValue(mReversing);
            mSeekState.setPlayTime(0, mReversing);
        }
    }
    mSeekState.setPlayTime(playTime, mReversing);
    animateBasedOnPlayTime(playTime, lastPlayTime, mReversing);
}

int64_t AnimatorSet::getCurrentPlayTime() {
    if (mSeekState.isActive()) {
        return mSeekState.getPlayTime();
    }
    if (mLastFrameTime == -1) {
        // Not yet started or during start delay
        return 0;
    }
    float durationScale = ValueAnimator::getDurationScale();
    durationScale = (durationScale == 0) ? 1 : durationScale;
    if (mReversing) {
        return int64_t((mLastFrameTime - mFirstFrame) / durationScale);
    } else {
        return int64_t((mLastFrameTime - mFirstFrame - mStartDelay) / durationScale);
    }
}

void AnimatorSet::initChildren(){
    if (!isInitialized()) {
        mChildrenInitialized = true;
        // Forcefully initialize all children based on their end time, so that if the start
        // value of a child is dependent on a previous animation, the animation will be
        // initialized after the the previous animations have been advanced to the end.
        skipToEndValue(false);
    }
}

bool AnimatorSet::doAnimationFrame(int64_t frameTime){
    const float durationScale = ValueAnimator::getDurationScale();
    if (durationScale == 0.f) {
        // Duration scale is 0, end the animation right away.
        forceToEnd();
        return true;
    }
    // After the first frame comes in, we need to wait for start delay to pass before updating
    // any animation values.
    if (mFirstFrame < 0) {
        mFirstFrame = frameTime;
    }

    // Handle pause/resume
    if (mPaused) {
        // Note: Child animations don't receive pause events. Since it's never a contract that
        // the child animators will be paused when set is paused, this is unlikely to be an
        // issue.
        mPauseTime = frameTime;
        removeAnimationCallback();
        return false;
    } else if (mPauseTime > 0) {
            // Offset by the duration that the animation was paused
        mFirstFrame += (frameTime - mPauseTime);
        mPauseTime = -1;
    }

    // Continue at seeked position
    if (mSeekState.isActive()) {
        mSeekState.updateSeekDirection(mReversing);
        if (mReversing) {
            mFirstFrame = int64_t(frameTime - mSeekState.getPlayTime() * durationScale);
        } else {
            mFirstFrame = int64_t(frameTime - (mSeekState.getPlayTime() + mStartDelay) * durationScale);
        }
        mSeekState.reset();
    }

    if (!mReversing && (frameTime < (mFirstFrame + mStartDelay * durationScale))) {
        // Still during start delay in a forward playing case.
        return false;
    }

    // From here on, we always use unscaled play time. Note this unscaled playtime includes
    // the start delay.
    const int64_t unscaledPlayTime = int64_t((frameTime - mFirstFrame) / durationScale);
    mLastFrameTime = frameTime;

    // 1. Pulse the animators that will start or end in this frame
    // 2. Pulse the animators that will finish in a later frame
    const int latestId = findLatestEventIdForTime(unscaledPlayTime);
    const int startId = mLastEventId;

    handleAnimationEvents(startId, latestId, unscaledPlayTime);

    mLastEventId = latestId;

    // Pump a frame to the on-going animators
    /* AOSP doAnimationFrame (java:1213): LIVE cached-size index loop —
     * mid-walk child additions (a listener starting another child) are
     * picked up same-frame there; the old full snapshot lost them. */
    for (size_t i = 0; i < mPlayingSet.size(); i++) {
        Node* node = mPlayingSet.at(i);
        if (!node->mEnded) {
            pulseFrame(node, getPlayTimeForNode(unscaledPlayTime, node));
        }
    }

    // Remove all the finished anims
    for (int i = int(mPlayingSet.size()-1);i>=0;i--) {
        if (mPlayingSet.at(i)->mEnded) {
            mPlayingSet.erase(mPlayingSet.begin()+i);
        }
    }

    bool finished = false;
    if (mReversing) {
        if ((mPlayingSet.size() == 1) && (mPlayingSet.at(0) == mRootNode)) {
            // The only animation that is running is the delay animation.
            finished = true;
        } else if ( mPlayingSet.empty() && (mLastEventId < 3)) {
            // The only remaining animation is the delay animation
            finished = true;
        }
    } else {
        finished = mPlayingSet.empty() && (mLastEventId == mEvents.size() - 1);
    }

    if (finished) {
        endAnimation();
        return true;
    }
    return false;
}

void AnimatorSet::commitAnimationFrame(int64_t frameTime) {
    // No op.
}

bool AnimatorSet::pulseAnimationFrame(int64_t frameTime) {
    return doAnimationFrame(frameTime);
}

void AnimatorSet::handleAnimationEvents(int startId, int latestId, int64_t playTime) {
    if (mReversing) {
        startId = startId == -1 ? int(mEvents.size()) : startId;
        for (int i = startId - 1; i >= latestId; i--) {
            AnimationEvent& event = mEvents.at(i);
            Node* node = event.mNode;
            if (event.mEvent == AnimationEvent::ANIMATION_END) {
                if (node->mAnimation->isStarted()) {
                    // If the animation has already been started before its due time (i.e.
                    // the child animator is being manipulated outside of the AnimatorSet), we
                    // need to cancel the animation to reset the internal state (e.g. frame
                    // time tracking) and remove the self pulsing callbacks
                    node->mAnimation->cancel();
                }
                node->mEnded = false;
                mPlayingSet.push_back(event.mNode);
                node->mAnimation->startWithoutPulsing(true);
                pulseFrame(node, 0);
            } else if (event.mEvent == AnimationEvent::ANIMATION_DELAY_ENDED && !node->mEnded) {
                // end event:
                pulseFrame(node, getPlayTimeForNode(playTime, node));
            }
        }
    } else {
        for (int i = startId + 1; i <= latestId; i++) {
            AnimationEvent& event = mEvents.at(i);
            Node* node = event.mNode;
            if (event.mEvent == AnimationEvent::ANIMATION_START) {
                mPlayingSet.push_back(event.mNode);
                if (node->mAnimation->isStarted()) {
                    // If the animation has already been started before its due time (i.e.
                    // the child animator is being manipulated outside of the AnimatorSet), we
                    // need to cancel the animation to reset the internal state (e.g. frame
                    // time tracking) and remove the self pulsing callbacks
                    node->mAnimation->cancel();
                }
                node->mEnded = false;
                node->mAnimation->startWithoutPulsing(false);
                pulseFrame(node, 0);
            } else if ((event.mEvent == AnimationEvent::ANIMATION_END) && !node->mEnded) {
                // start event:
                pulseFrame(node, getPlayTimeForNode(playTime, node));
            }
        }
    }
}

void AnimatorSet::pulseFrame(AnimatorSet::Node* node, int64_t animPlayTime) {
    if (!node->mEnded) {
        float durationScale = ValueAnimator::getDurationScale();
        durationScale = (durationScale == 0) ? 1 : durationScale;
        node->mEnded = node->mAnimation->pulseAnimationFrame((animPlayTime * durationScale));
    }
}

int64_t AnimatorSet::getPlayTimeForNode(int64_t overallPlayTime, AnimatorSet::Node* node) {
    return getPlayTimeForNode(overallPlayTime, node, mReversing);
}

int64_t AnimatorSet::getPlayTimeForNode(int64_t overallPlayTime, AnimatorSet::Node* node, bool inReverse) {
    if (inReverse) {
        overallPlayTime = getTotalDuration() - overallPlayTime;
        return node->mEndTime - overallPlayTime;
    } else {
        return overallPlayTime - node->mStartTime;
    }
}

/* RC Wave 2 knife-4 (audit "duplicated in ValueAnimator and AnimatorSet"):
 * the notifyStart/EndListeners copies removed — the B2 base family (the
 * AOSP java:653-667 gates) is the single implementation now; the calls
 * resolve through inheritance. */

void AnimatorSet::startAnimation() {
    addDummyListener();

    // Register animation callback
    addAnimationCallback(0);

    if ((mSeekState.getPlayTimeNormalized() == 0) && mReversing) {
        // Maintain old behavior, if seeked to 0 then call reverse, we'll treat the case
        // the same as no seeking at all.
        mSeekState.reset();
    }
    // Set the child animators to the right end:
    if (mShouldResetValuesAtStart) {
        if (isInitialized()) {
            skipToEndValue(!mReversing);
        } else if (mReversing) {
            // Reversing but haven't initialized all the children yet.
            initChildren();
            skipToEndValue(!mReversing);
        } else {
            // If not all children are initialized and play direction is forward
            for (int i = int(mEvents.size() - 1); i >= 0; i--) {
                if (mEvents.at(i).mEvent == AnimationEvent::ANIMATION_DELAY_ENDED) {
                    Animator* anim = mEvents.at(i).mNode->mAnimation.get();
                    // Only reset the animations that have been initialized to start value,
                    // so that if they are defined without a start value, they will get the
                    // values set at the right time (i.e. the next animation run)
                    if (anim->isInitialized()) {
                        anim->skipToEndValue(true);
                    }
                }
            }
        }
    }

    if (mReversing || (mStartDelay == 0) || mSeekState.isActive()) {
        int64_t playTime = 0;
        // If no delay, we need to call start on the first animations to be consistent with old
        // behavior.
        if (mSeekState.isActive()) {
            mSeekState.updateSeekDirection(mReversing);
            playTime = mSeekState.getPlayTime();
        }
        int toId = findLatestEventIdForTime(playTime);
        handleAnimationEvents(-1, toId, playTime);

        if (mSeekState.isActive()) {
            // Pump a frame to the on-going animators (android-36:1399-1406) —
            // without it a seeked start/reset snaps mid-flight children back to
            // their pulseFrame(node, 0) value for one frame. Must run before
            // the mEnded sweep: pulsing to the seek position can finish a child
            // whose seek position is at/past its end. Index loop (AOSP shape):
            // a child listener firing inside pulseFrame may mutate
            // mPlayingSet, which would invalidate range-for iterators.
            for (size_t i = 0; i < mPlayingSet.size(); i++) {
                Node* node = mPlayingSet.at(i);
                if (!node->mEnded) {
                    pulseFrame(node, getPlayTimeForNode(playTime, node));
                }
            }
        }

        for (int i = int(mPlayingSet.size()-1);i>=0;i--){
            if (mPlayingSet.at(i)->mEnded) {
                mPlayingSet.erase(mPlayingSet.begin()+i);
            }
        }
        mLastEventId = toId;
    }
}

void AnimatorSet::addDummyListener() {
    for (int i = 1; i < mNodes.size(); i++) {
        mNodes.at(i)->mAnimation->addListener(mDummyListener);
    }
}

void AnimatorSet::removeDummyListener() {
    for (int i = 1; i < mNodes.size(); i++) {
        mNodes.at(i)->mAnimation->removeListener(mDummyListener);
    }
}

int AnimatorSet::findLatestEventIdForTime(int64_t currentPlayTime) {
    const int size = (int)mEvents.size();
    int latestId = mLastEventId;
    // Call start on the first animations now to be consistent with the old behavior
    if (mReversing) {
        currentPlayTime = getTotalDuration() - currentPlayTime;
        mLastEventId = (mLastEventId == -1) ? size : mLastEventId;
        for (int j = (mLastEventId - 1); j >= 0; j--) {
            AnimationEvent& event = mEvents.at(j);
            if (event.getTime() >= currentPlayTime) {
                latestId = j;
            }
        }
    } else {
        for (int i = (mLastEventId + 1); i < size; i++) {
            AnimationEvent& event = mEvents.at(i);
            if ((event.getTime() != DURATION_INFINITE)&&(event.getTime() <= currentPlayTime)) {
                latestId = i;
            }
        }
    }
    return latestId;
}

void AnimatorSet::endAnimation() {
    mStarted = false;
    mLastFrameTime = -1;
    mFirstFrame = -1;
    mLastEventId = -1;
    mPaused = false;
    mPauseTime = -1;
    mSeekState.reset();
    mPlayingSet.clear();

    // No longer receive callbacks
    removeAnimationCallback();
    // Call end listener — Animator.notifyEndListeners once-gate: fires only
    // when start listeners were called (no spurious end on end()-without-
    // start, no double end on double end()); the flag is consumed here.
    // The sp self-pin is the GC reachability window for the end dispatch
    // (see Animator::notifyEndListenersFromEndAnimation's note) — an
    // end listener dropping the set's last external reference must not
    // free the set mid-unwind before the post-dispatch resets below.
    // CONDITIONAL for the same reason as the base's pin: a count-0 set is
    // raw-held with an explicit delete in its holder's future; adopting
    // it here would delete it at block exit (gdb probe: SeekedThenEnd's
    // `delete set` double-freed). Pin only the already-sp-held sets.
    {
        sp<AnimatorSet> selfPin(getStrongCount() > 0 ? this : nullptr);
        notifyEndListeners(mReversing);
        removeDummyListener();
        mSelfPulse = true;
        mReversing = false;
    }
}

void AnimatorSet::removeAnimationCallback() {
    if (!mSelfPulse) {
        return;
    }
    AnimationHandler::getInstance().removeCallback(this);
}

void AnimatorSet::addAnimationCallback(int64_t delay) {
    if (!mSelfPulse) {
        return;
    }
    AnimationHandler::getInstance().addAnimationFrameCallback(this, delay);
}

AnimatorSet*AnimatorSet::clone()const{
    return new AnimatorSet(*this);
}

bool AnimatorSet::canReverse() {
    return getTotalDuration() != DURATION_INFINITE;
}

void AnimatorSet::reverse() {
    start(true, true);
}

void AnimatorSet::createDependencyGraph(){
    if (!mDependencyDirty) {
        // Check whether any duration of the child animations has changed
        bool durationChanged = false;
        for (int i = 0; i < mNodes.size(); i++) {
            Animator* anim = mNodes.at(i)->mAnimation.get();
            if (mNodes.at(i)->mTotalDuration != anim->getTotalDuration()) {
                durationChanged = true;
                break;
            }
        }
        if (!durationChanged) {
            return;
        }
    }

    mDependencyDirty = false;
    // Traverse all the siblings and make sure they have all the parents
    const size_t size = mNodes.size();
    for (size_t i = 0; i < size; i++) {
        mNodes.at(i)->mParentsAdded = false;
    }
    for (size_t i = 0; i < size; i++) {
        Node* node = mNodes.at(i);
        if (node->mParentsAdded) {
            continue;
        }

        node->mParentsAdded = true;
        if (node->mSiblings.empty()){// == nullptr) {
            continue;
        }

        // Find all the siblings
        findSiblings(node, node->mSiblings);
        auto it =std::find(node->mSiblings.begin(),node->mSiblings.end(),node);
        if(it!=node->mSiblings.end())node->mSiblings.erase(it);

        // Get parents from all siblings
        size_t siblingSize = node->mSiblings.size();
        for (int j = 0; j < siblingSize; j++) {
            node->addParents(node->mSiblings.at(j)->mParents);
        }

        // Now make sure all siblings share the same set of parents
        for (size_t j = 0; j < siblingSize; j++) {
            Node* sibling = node->mSiblings.at(j);
            sibling->addParents(node->mParents);
            sibling->mParentsAdded = true;
        }
    }

    for (size_t i = 0; i < size; i++) {
        Node* node = mNodes.at(i);
        if ((node != mRootNode) && node->mParents.empty()){// == nullptr)) {
            node->addParent(mRootNode);
        }
    }

    // Do a DFS on the tree
    std::vector<Node*> visited;//(mNodes.size());
    // Assign start/end time
    mRootNode->mStartTime = 0;
    mRootNode->mEndTime = mDelayAnim->getDuration();
    updatePlayTime(mRootNode, visited);

    sortAnimationEvents();
    mTotalDuration = mEvents.at(mEvents.size() - 1).getTime();
}

bool AnimatorSet::AnimationEventCompare(const AnimationEvent& e1, const AnimationEvent& e2){
    const auto t1 = e1.getTime();
    const auto t2 = e2.getTime();
    //LOGD("t1=%lld t2=%lld events=%d/%d",t1,t2,e1.mEvent,e2.mEvent);
    if (t1 == t2) {
        // For events that happen at the same time, we need them to be in the sequence
        // (end, start, start delay ended)
        if ((e2.mEvent + e1.mEvent) == (AnimationEvent::ANIMATION_START
                + AnimationEvent::ANIMATION_DELAY_ENDED)) {
            // Ensure start delay happens after start
            return e1.mEvent < e2.mEvent;
        } else {
            return e2.mEvent < e1.mEvent;
        }
    }
    if (t2 == DURATION_INFINITE) {
        return true;
    }
    if (t1 == DURATION_INFINITE) {
        return false;
    }
    // When neither event happens at INFINITE time:
    return t1 < t2;
}

void AnimatorSet::sortAnimationEvents(){
    // Sort the list of events in ascending order of their time
    // Create the list including the delay animation.
    mEvents.clear();
    for (int i = 1; i < mNodes.size(); i++) {
        Node* node = mNodes.at(i);
        mEvents.push_back(AnimationEvent(node, AnimationEvent::ANIMATION_START));
        mEvents.push_back(AnimationEvent(node, AnimationEvent::ANIMATION_DELAY_ENDED));
        mEvents.push_back(AnimationEvent(node, AnimationEvent::ANIMATION_END));
    }
    /* AOSP List.sort is TimSort (stable) — java:1729; std::sort is
     * introsort (unstable), same-time same-type events could swap. */
    std::stable_sort(mEvents.begin(),mEvents.end(),AnimationEventCompare);

    const size_t eventSize = mEvents.size();
    // For the same animation, start event has to happen before end.
    for (size_t i = 0; i < eventSize;) {
        AnimationEvent& event = mEvents.at(i);
        if (event.mEvent == AnimationEvent::ANIMATION_END) {
            bool needToSwapStart = false;
            if (event.mNode->mStartTime == event.mNode->mEndTime) {
                needToSwapStart = true;
            } else if (event.mNode->mEndTime == event.mNode->mStartTime
                    + event.mNode->mAnimation->getStartDelay()) {
                // Swapping start delay
                needToSwapStart = false;
            } else {
                i++;
                continue;
            }

            int startEventId = eventSize;
            int startDelayEndId = eventSize;
            for (size_t j = i + 1; j < eventSize; j++) {
                if ((startEventId < eventSize) && (startDelayEndId < eventSize)) {
                    break;
                }
                if (mEvents.at(j).mNode == event.mNode) {
                    if (mEvents.at(j).mEvent == AnimationEvent::ANIMATION_START) {
                        // Found start event
                        startEventId = j;
                    } else if (mEvents.at(j).mEvent == AnimationEvent::ANIMATION_DELAY_ENDED) {
                        startDelayEndId = j;
                    }
                }

            }
            if (needToSwapStart && (startEventId == mEvents.size())) {
                throw std::logic_error("Something went wrong, no start is found after "
                        "stop for an animation that has the same start and end time.");

            }
            if (startDelayEndId == mEvents.size()) {
                throw std::logic_error("Something went wrong, no start"
                        "delay end is found after stop for an animation");

            }

            // We need to make sure start is inserted before start delay ended event,
            // because otherwise inserting start delay ended events first would change
            // the start event index.
            if (needToSwapStart) {
                auto it = mEvents.begin()+startEventId;
                AnimationEvent startEvent = *it;
                mEvents.erase(it);//remove(startEventId);
                mEvents.insert(mEvents.begin()+i, startEvent);
                i++;
            }
            auto it = mEvents.begin()+startDelayEndId;
            AnimationEvent startDelayEndEvent = *it;
            mEvents.erase(it);//remove(startDelayEndId);
            mEvents.insert(mEvents.begin()+i, startDelayEndEvent);
            i += 2;
        } else {
            i++;
        }
    }

    if (!mEvents.empty() && (mEvents.at(0).mEvent != AnimationEvent::ANIMATION_START)) {
        throw std::logic_error("Sorting went bad, the start event should always be at index 0");
    }

    // Add AnimatorSet's start delay node to the beginning
    mEvents.insert(mEvents.begin(), AnimationEvent(mRootNode, AnimationEvent::ANIMATION_END));
    mEvents.insert(mEvents.begin(), AnimationEvent(mRootNode, AnimationEvent::ANIMATION_DELAY_ENDED));
    mEvents.insert(mEvents.begin(), AnimationEvent(mRootNode, AnimationEvent::ANIMATION_START));

    if ((mEvents.at(mEvents.size() - 1).mEvent == AnimationEvent::ANIMATION_START)
            || (mEvents.at(mEvents.size() - 1).mEvent == AnimationEvent::ANIMATION_DELAY_ENDED)) {
        throw std::logic_error("Something went wrong, the last event is not an end event");
    }
}

void AnimatorSet::updatePlayTime(AnimatorSet::Node* parent,std::vector<AnimatorSet::Node*>& visited){
    if (parent->mChildNodes.empty()) {
        if (parent == mRootNode) {
            // All the animators are in a cycle
            for (Node*node: mNodes) {
                if (node != mRootNode) {
                    node->mStartTime = DURATION_INFINITE;
                    node->mEndTime = DURATION_INFINITE;
                }
            }
        }
        return;
    }

    visited.push_back(parent);
    const size_t childrenSize = parent->mChildNodes.size();
    for (size_t i = 0;i < childrenSize;i++){
        Node*child = parent->mChildNodes.at(i);
        child->mTotalDuration = child->mAnimation->getTotalDuration();// Update cached duration.
        auto it = std::find(visited.begin(),visited.end(),child);
        if (it!=visited.end()) {
            const int index = it-visited.begin();
            // Child has been visited, cycle found. Mark all the nodes in the cycle.
            for (int j=index; j<visited.size();j++) {
                visited.at(j)->mLatestParent = nullptr;
                visited.at(j)->mStartTime = DURATION_INFINITE;
                visited.at(j)->mEndTime = DURATION_INFINITE;
            }
            child->mStartTime = DURATION_INFINITE;
            child->mEndTime = DURATION_INFINITE;
            child->mLatestParent = nullptr;
            LOGW("Cycle found in AnimatorSet: %p", this);
            continue;
        }

        if (child->mStartTime != DURATION_INFINITE) {
            if (parent->mEndTime == DURATION_INFINITE) {
                child->mLatestParent = parent;
                child->mStartTime = DURATION_INFINITE;
                child->mEndTime = DURATION_INFINITE;
            } else {
                if (parent->mEndTime >= child->mStartTime) {
                    child->mLatestParent = parent;
                    child->mStartTime = parent->mEndTime;
                }

                child->mEndTime = (child->mTotalDuration == DURATION_INFINITE) ?
                        DURATION_INFINITE : (child->mStartTime + child->mTotalDuration);
            }
        }
        updatePlayTime(child, visited);
    }
    auto it = std::find(visited.begin(),visited.end(),parent);
    if(it!=visited.end()) visited.erase(it);
}

void AnimatorSet::findSiblings(AnimatorSet::Node* node,std::vector<AnimatorSet::Node*>& siblings){
    auto it = std::find(siblings.begin(),siblings.end(),node);
    if (it== siblings.end()){//!contains(node)) {
        siblings.push_back(node);
        if(node->mSiblings.empty()){
            return ;
        }
        for (Node*sibling:node->mSiblings) {
            findSiblings(sibling, siblings);
        }
    }
}

bool AnimatorSet::shouldPlayTogether() {
    updateAnimatorsDuration();
    createDependencyGraph();
    // All the child nodes are set out to play right after the delay animation
    return mRootNode->mChildNodes.empty() || (mRootNode->mChildNodes.size() == mNodes.size() - 1);
}

int64_t AnimatorSet::getTotalDuration() {
    updateAnimatorsDuration();
    createDependencyGraph();
    return mTotalDuration;
}

AnimatorSet::Node* AnimatorSet::getNodeForAnimation(Animator* anim){
    auto it = mNodeMap.find(anim);
    Node* node = nullptr;
    if (it==mNodeMap.end()) {
        node = new Node(anim);
        mNodeMap.insert({anim, node});
        mNodes.push_back(node);
    }else {
        node= it->second;
    }
    return node;
}

std::string AnimatorSet::toString()const{
    std::string str ="AnimatorSet@";
    str+=std::to_string((long)this);
    return str;
}

//////////////////////////////////////////////////////////////////////////////////////////////

AnimatorSet::Node::Node(Animator* animation){
    mAnimation = animation;
    mEnded = mParentsAdded = false;
    mStartTime = mEndTime = 0;
    mTotalDuration = 0;
}

AnimatorSet::Node* AnimatorSet::Node::clone(){
    Node* node = new Node(nullptr);
    node->mAnimation = mAnimation->clone();
    node->mChildNodes= mChildNodes;
    node->mSiblings  = mSiblings;
    node->mParents   = mParents;
    
    node->mEnded = false;
    return node;
}

void AnimatorSet::Node::addChild(AnimatorSet::Node* node){
    auto it = std::find(mChildNodes.begin(),mChildNodes.end(),node);
    if(it==mChildNodes.end()){
        mChildNodes.push_back(node);
        node->addParent(this);
    }
}

void AnimatorSet::Node::addSibling(AnimatorSet::Node* node){
    if(std::find(mSiblings.begin(),mSiblings.end(),node)==mSiblings.end()){
        mSiblings.push_back(node);
        node->addSibling(this);
    }
}

void AnimatorSet::Node::addParent(AnimatorSet::Node* node){
    if(std::find(mParents.begin(),mParents.end(),node)==mParents.end()){
        mParents.push_back(node);
        node->addChild(this);
    }
}

void AnimatorSet::Node::addParents(const std::vector<AnimatorSet::Node*>& parents){
    for (auto p:parents) {
        addParent(p);
    }
}

AnimatorSet::AnimationEvent::AnimationEvent(Node* node, int event)
    :mNode(node),mEvent(event){
}

int64_t AnimatorSet::AnimationEvent::getTime()const {
    if (mEvent == ANIMATION_START) {
        return mNode->mStartTime;
    } else if (mEvent == ANIMATION_DELAY_ENDED) {
        return (mNode->mStartTime == DURATION_INFINITE)
                ? DURATION_INFINITE : (mNode->mStartTime + mNode->mAnimation->getStartDelay());
    } else {
        return mNode->mEndTime;
    }
}

AnimatorSet::SeekState::SeekState(AnimatorSet*set){
    mAnimSet = set;
    reset();
}

void AnimatorSet::SeekState::reset() {
    mPlayTime = -1;
    mSeekingInReverse = false;
}

void AnimatorSet::SeekState::setPlayTime(int64_t playTime, bool inReverse) {
    // TODO: This can be simplified.

    // Clamp the play time
    if (mAnimSet->getTotalDuration() != DURATION_INFINITE) {
        mPlayTime = std::min(playTime, int64_t(mAnimSet->getTotalDuration() - mAnimSet->mStartDelay));
    } else {
        mPlayTime = playTime;
    }
    mPlayTime = std::max(int64_t(0), mPlayTime);
    mSeekingInReverse = inReverse;
}

void AnimatorSet::SeekState::updateSeekDirection(bool inReverse){
    // Change seek direction without changing the overall fraction
    if (inReverse && (mAnimSet->getTotalDuration() == DURATION_INFINITE)) {
         throw std::logic_error("Error: Cannot reverse infinite animator set");
    }
    if (mPlayTime >= 0) {
        if (inReverse != mSeekingInReverse) {
            mPlayTime = mAnimSet->getTotalDuration() - mAnimSet->mStartDelay - mPlayTime;
            mSeekingInReverse = inReverse;
        }
    }
}

int64_t AnimatorSet::SeekState::getPlayTime()const{
    return mPlayTime;
}

int64_t AnimatorSet::SeekState::getPlayTimeNormalized()const{
    if (mAnimSet->mReversing) {
        return mAnimSet->getTotalDuration() - mAnimSet->mStartDelay - mPlayTime;
    }
    return mPlayTime;
}

bool AnimatorSet::SeekState::isActive()const{
    return mPlayTime != -1;
}

///////////////////////////////////////////////////////////////////////////////////////////////
AnimatorSet::Builder::Builder(AnimatorSet*set,Animator* anim) {
    /* Null set = the detached placeholder (fastscroller's loop seed and
     * play(nullptr)'s return): nothing to chain, AOSP's null-tolerance
     * shape (java:405 guards anim != null; the port keeps the handle
     * inert rather than throwing). */
    mAnimSet = set;
    if (mAnimSet == nullptr) {
        mCurrentNode = nullptr;
        return;
    }
    mAnimSet->mDependencyDirty = true;
    mCurrentNode = mAnimSet->getNodeForAnimation(anim);
}

AnimatorSet::Builder& AnimatorSet::Builder::with(Animator* anim) {
    Node* node = mAnimSet->getNodeForAnimation(anim);
    mCurrentNode->addSibling(node);
    return *this;
}

AnimatorSet::Builder& AnimatorSet::Builder::before(Animator* anim) {
    Node* node = mAnimSet->getNodeForAnimation(anim);
    mCurrentNode->addChild(node);
    return *this;
}

AnimatorSet::Builder& AnimatorSet::Builder::after(Animator* anim) {
    Node* node = mAnimSet->getNodeForAnimation(anim);
    mCurrentNode->addParent(node);
    return *this;
}

AnimatorSet::Builder& AnimatorSet::Builder::after(int64_t delay) {
    // setup dummy ValueAnimator just to run the clock
    ValueAnimator* anim = ValueAnimator::ofFloat({0.f, 1.f});
    anim->setDuration(delay);
    after(anim);
    return *this;
}

}//endof namespace
