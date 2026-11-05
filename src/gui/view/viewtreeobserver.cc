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
#include <execinfo.h>
#include <algorithm>
#include <porting/cdlog.h>
#include <view/viewtreeobserver.h>
#include <cdlog.h>
namespace cdroid {

bool ViewTreeObserver::sIllegalOnDrawModificationIsFatal = false;

void ViewTreeObserver::InternalInsetsInfo::setTouchableInsets(int val) {
    mTouchableInsets = val;
}

void ViewTreeObserver::InternalInsetsInfo::reset() {
    contentInsets.set(0,0,0,0);//setEmpty();
    visibleInsets.set(0,0,0,0);//setEmpty();
    //touchableRegion.setEmpty();
    mTouchableInsets = TOUCHABLE_INSETS_FRAME;
}

bool ViewTreeObserver::InternalInsetsInfo::isEmpty()const{
    return contentInsets.empty()
           && visibleInsets.empty()
           && touchableRegion->empty()
           && mTouchableInsets == TOUCHABLE_INSETS_FRAME;
}

int ViewTreeObserver::InternalInsetsInfo::hashCode() const{
    int result = 0;//contentInsets.hashCode();
    /*result = 31 * result + visibleInsets.hashCode();
    result = 31 * result + touchableRegion.hashCode();
    result = 31 * result + mTouchableInsets;*/
    return result;
}

bool ViewTreeObserver::InternalInsetsInfo::equals(Object* o)const{
    if ((void*)this == (void*)o) return true;
    if (o == nullptr) return false;

    InternalInsetsInfo& other = *(InternalInsetsInfo*)o;
    return mTouchableInsets == other.mTouchableInsets &&
           contentInsets == other.contentInsets &&
           visibleInsets == other.visibleInsets ;//&&
           //touchableRegion.equals(other.touchableRegion);
}

void ViewTreeObserver::InternalInsetsInfo::set(const ViewTreeObserver::InternalInsetsInfo& other) {
    contentInsets = other.contentInsets;//.set(other.contentInsets);
    visibleInsets = other.visibleInsets;//set(other.visibleInsets);
    //touchableRegion.set(other.touchableRegion);
    mTouchableInsets = other.mTouchableInsets;
}


ViewTreeObserver::ViewTreeObserver(Context* context) {
    sIllegalOnDrawModificationIsFatal = true;
    mAlive = true;
    mWindowShown =false;
    mInDispatchOnDraw =false;
    //context.getApplicationInfo().targetSdkVersion >= Build.VERSION_CODES.O;
}

void ViewTreeObserver::merge(ViewTreeObserver& observer) {
    // Identity-deduping merge: the floating observer's entries may equal
    // copies already held here (registered through a sibling view or an
    // earlier attach), and a raw splice would create duplicates no
    // single-entry remove can fully erase — the historical stranded-copy
    // preDraw/touchMode crashes came through exactly this seam. AOSP
    // survives duplicates via GC; CDROID keeps every observer identity-unique.
    auto spliceUnique = [](auto& dst, const auto& src) {
        for (const auto& l : src) {
            if (std::find(dst.begin(), dst.end(), l) == dst.end()) dst.push_back(l);
        }
    };
    spliceUnique(mOnWindowAttachListeners, observer.mOnWindowAttachListeners);
    spliceUnique(mOnWindowFocusListeners, observer.mOnWindowFocusListeners);
    spliceUnique(mOnGlobalFocusListeners, observer.mOnGlobalFocusListeners);
    spliceUnique(mOnGlobalLayoutListeners, observer.mOnGlobalLayoutListeners);
    spliceUnique(mOnPreDrawListeners, observer.mOnPreDrawListeners);
    spliceUnique(mOnDrawListeners, observer.mOnDrawListeners);
    spliceUnique(mOnTouchModeChangeListeners, observer.mOnTouchModeChangeListeners);
    spliceUnique(mOnComputeInternalInsetsListeners, observer.mOnComputeInternalInsetsListeners);
    spliceUnique(mOnScrollChangedListeners, observer.mOnScrollChangedListeners);
    spliceUnique(mOnWindowShownListeners, observer.mOnWindowShownListeners);

    observer.kill();
}

void ViewTreeObserver::addOnWindowAttachListener(const OnWindowAttachListener& listener) {
    checkIsAlive();

    if (std::find(mOnWindowAttachListeners.begin(), mOnWindowAttachListeners.end(), listener) != mOnWindowAttachListeners.end()) return;
    mOnWindowAttachListeners.push_back(listener);
}

void ViewTreeObserver::removeOnWindowAttachListener(const OnWindowAttachListener& victim) {
    checkIsAlive();
    // Identity equality (EventSet mID), same pattern as every other removeXXX.
    auto it = std::find(mOnWindowAttachListeners.begin(), mOnWindowAttachListeners.end(), victim);
    if (it != mOnWindowAttachListeners.end()) {
        mOnWindowAttachListeners.erase(it);
    }
}

void ViewTreeObserver::addOnWindowFocusChangeListener(const OnWindowFocusChangeListener& listener) {
    checkIsAlive();

    if (std::find(mOnWindowFocusListeners.begin(), mOnWindowFocusListeners.end(), listener) != mOnWindowFocusListeners.end()) return;
    mOnWindowFocusListeners.push_back(listener);
}

void ViewTreeObserver::removeOnWindowFocusChangeListener(const OnWindowFocusChangeListener& victim) {
    checkIsAlive();
    auto it = std::find(mOnWindowFocusListeners.begin(),mOnWindowFocusListeners.end(),victim);
    if(it!=mOnWindowFocusListeners.end()){
       mOnWindowFocusListeners.erase(it);
    }
}

void ViewTreeObserver::addOnGlobalFocusChangeListener(const OnGlobalFocusChangeListener& listener) {
    checkIsAlive();

    if (std::find(mOnGlobalFocusListeners.begin(), mOnGlobalFocusListeners.end(), listener) != mOnGlobalFocusListeners.end()) return;
    mOnGlobalFocusListeners.push_back(listener);
}

void ViewTreeObserver::removeOnGlobalFocusChangeListener(const OnGlobalFocusChangeListener& victim) {
    checkIsAlive();
    auto it = std::find(mOnGlobalFocusListeners.begin(),mOnGlobalFocusListeners.end(),victim);
    if(it != mOnGlobalFocusListeners.end()){
        mOnGlobalFocusListeners.erase(it);
    }
}

void ViewTreeObserver::addOnGlobalLayoutListener(const OnGlobalLayoutListener& listener) {
    checkIsAlive();

    if (std::find(mOnGlobalLayoutListeners.begin(), mOnGlobalLayoutListeners.end(), listener) != mOnGlobalLayoutListeners.end()) return;
    mOnGlobalLayoutListeners.push_back(listener);
}

//@Deprecated
void ViewTreeObserver::removeGlobalOnLayoutListener(const OnGlobalLayoutListener& victim) {
    removeOnGlobalLayoutListener(victim);
}

void ViewTreeObserver::removeOnGlobalLayoutListener(const OnGlobalLayoutListener& victim) {
    checkIsAlive();
    auto it = std::find(mOnGlobalLayoutListeners.begin(),mOnGlobalLayoutListeners.end(),victim);
    if(it != mOnGlobalLayoutListeners.end()){
        mOnGlobalLayoutListeners.erase(it);
    }
}

void ViewTreeObserver::addOnPreDrawListener(const OnPreDrawListener& listener) {
    checkIsAlive();

    if (std::find(mOnPreDrawListeners.begin(), mOnPreDrawListeners.end(), listener) != mOnPreDrawListeners.end()) return;
    mOnPreDrawListeners.push_back(listener);
}

void ViewTreeObserver::removeOnPreDrawListener(const OnPreDrawListener& victim) {
    checkIsAlive();
    // Single-entry erase, same as every other removeXXX: the add side now
    // dedups by identity, so a second equal entry can no longer exist. (The
    // former erase-ALL loop was the symptom-level fix for double attaches
    // that fired on freed views after teardown — prevented at the source.)
    auto it = std::find(mOnPreDrawListeners.begin(), mOnPreDrawListeners.end(), victim);
    if (it != mOnPreDrawListeners.end()) {
        mOnPreDrawListeners.erase(it);
    }
}

void ViewTreeObserver::addOnWindowShownListener(const OnWindowShownListener& listener) {
    checkIsAlive();

    if (std::find(mOnWindowShownListeners.begin(), mOnWindowShownListeners.end(), listener) != mOnWindowShownListeners.end()) return;
    mOnWindowShownListeners.push_back(listener);
    if (mWindowShown) {
        mOnWindowShownListeners.back()();/*call listener.onWindowShown()*/
    }
}

void ViewTreeObserver::removeOnWindowShownListener(const OnWindowShownListener& victim) {
    checkIsAlive();
    auto it = std::find(mOnWindowShownListeners.begin(),mOnWindowShownListeners.end(),victim);
    if(it!=mOnWindowShownListeners.end())
        mOnWindowShownListeners.erase(it);
}

void ViewTreeObserver::addOnDrawListener(const OnDrawListener& listener) {
    checkIsAlive();

    if (mInDispatchOnDraw) {
        // AOSP throws IllegalStateException (or logs when non-fatal); the
        // dispatchOnDraw snapshot makes the mutation safe, so just warn.
        LOGE("ViewTreeObserver: Cannot call addOnDrawListener inside of onDraw");
    }
    if (std::find(mOnDrawListeners.begin(), mOnDrawListeners.end(), listener) != mOnDrawListeners.end()) return;
    mOnDrawListeners.push_back(listener);
}

void ViewTreeObserver::removeOnDrawListener(const OnDrawListener& victim) {
    checkIsAlive();
    if (mInDispatchOnDraw) {
        LOGE("ViewTreeObserver: Cannot call removeOnDrawListener inside of onDraw");
    }
    auto it = std::find(mOnDrawListeners.begin(),mOnDrawListeners.end(),victim);
    if(it!=mOnDrawListeners.end())mOnDrawListeners.erase(it);
}

void ViewTreeObserver::addOnScrollChangedListener(const OnScrollChangedListener& listener) {
    checkIsAlive();

    if (std::find(mOnScrollChangedListeners.begin(), mOnScrollChangedListeners.end(), listener) != mOnScrollChangedListeners.end()) return;
    mOnScrollChangedListeners.push_back(listener);
}

void ViewTreeObserver::removeOnScrollChangedListener(const OnScrollChangedListener& victim) {
    checkIsAlive();
    auto it = std::find(mOnScrollChangedListeners.begin(),mOnScrollChangedListeners.end(),victim);
    if(it!=mOnScrollChangedListeners.end())
        mOnScrollChangedListeners.erase(it);
}

void ViewTreeObserver::addOnTouchModeChangeListener(const OnTouchModeChangeListener& listener) {
    checkIsAlive();

    if (std::find(mOnTouchModeChangeListeners.begin(), mOnTouchModeChangeListeners.end(), listener) != mOnTouchModeChangeListeners.end()) return;
    mOnTouchModeChangeListeners.push_back(listener);
}

void ViewTreeObserver::removeOnTouchModeChangeListener(const OnTouchModeChangeListener& victim) {
    checkIsAlive();
    // Single-entry erase: the add side dedups by identity (11-05), so an
    // equal second entry can no longer exist.
    auto it = std::find(mOnTouchModeChangeListeners.begin(), mOnTouchModeChangeListeners.end(), victim);
    if (it != mOnTouchModeChangeListeners.end()) {
        mOnTouchModeChangeListeners.erase(it);
    }
}

void ViewTreeObserver::addOnComputeInternalInsetsListener(const OnComputeInternalInsetsListener& listener) {
    checkIsAlive();

    if (mOnComputeInternalInsetsListeners.size()) {
        //mOnComputeInternalInsetsListeners = new CopyOnWriteArray<OnComputeInternalInsetsListener>();
    }

    if (std::find(mOnComputeInternalInsetsListeners.begin(), mOnComputeInternalInsetsListeners.end(), listener) != mOnComputeInternalInsetsListeners.end()) return;
    mOnComputeInternalInsetsListeners.push_back(listener);
}

void ViewTreeObserver::removeOnComputeInternalInsetsListener(const OnComputeInternalInsetsListener& victim) {
    checkIsAlive();
    auto it = std::find(mOnComputeInternalInsetsListeners.begin(),mOnComputeInternalInsetsListeners.end(),victim);
    if(it!=mOnComputeInternalInsetsListeners.end())
        mOnComputeInternalInsetsListeners.erase(it);
}

void ViewTreeObserver::addOnEnterAnimationCompleteListener(const OnEnterAnimationCompleteListener& listener) {
    checkIsAlive();
    if (std::find(mOnEnterAnimationCompleteListeners.begin(), mOnEnterAnimationCompleteListeners.end(), listener) != mOnEnterAnimationCompleteListeners.end()) return;
    mOnEnterAnimationCompleteListeners.push_back(listener);
}

void ViewTreeObserver::removeOnEnterAnimationCompleteListener(const OnEnterAnimationCompleteListener& listener) {
    checkIsAlive();
    auto it =std::find(mOnEnterAnimationCompleteListeners.begin(),mOnEnterAnimationCompleteListeners.end(),listener);
    if(it != mOnEnterAnimationCompleteListeners.end())
        mOnEnterAnimationCompleteListeners.erase(it);
}

void ViewTreeObserver::checkIsAlive()const{
    if (!mAlive) {
        FATAL("This ViewTreeObserver is not alive, call getViewTreeObserver() again");
    }
}

bool ViewTreeObserver::isAlive()const{
    return mAlive;
}

void ViewTreeObserver::kill(){
    mAlive = false;
}

void ViewTreeObserver::dispatchOnWindowAttachedChange(bool attached) {
    auto listeners = mOnWindowAttachListeners;
    for (OnWindowAttachListener listener : listeners) {
        if (attached) listener.onWindowAttached();
        else listener.onWindowDetached();
    }
}

void ViewTreeObserver::dispatchOnWindowFocusChange(bool hasFocus) {
    auto listeners = mOnWindowFocusListeners;
    for (OnWindowFocusChangeListener listener : listeners) {
        listener(hasFocus);//.onWindowFocusChanged(hasFocus);
    }
}

void ViewTreeObserver::dispatchOnGlobalFocusChange(View* oldFocus, View* newFocus) {
    auto listeners = mOnGlobalFocusListeners;
    for (OnGlobalFocusChangeListener listener : listeners) {
        listener(oldFocus,newFocus);//.onGlobalFocusChanged(oldFocus, newFocus);
    }
}

void ViewTreeObserver::dispatchOnGlobalLayout() {
    auto &listeners = mOnGlobalLayoutListeners;
    if ( listeners.size() > 0) {
        // Snapshot (AOSP CopyOnWriteArrayList): one-shot listeners remove
        // themselves in onGlobalLayout — a live range-for then walks a shifted
        // vector, and an add reallocs it under the loop (same hazard class the
        // preDraw snapshot below fixed).
        std::vector<OnGlobalLayoutListener> snapshot = mOnGlobalLayoutListeners;
        for (auto listener: snapshot) {
            listener();//access.get(i).onGlobalLayout();
        }
    }
}

bool ViewTreeObserver::hasOnPreDrawListeners() {
    return  mOnPreDrawListeners.size() > 0;
}

bool ViewTreeObserver::dispatchOnPreDraw() {
    bool cancelDraw = false;
    auto& listeners = mOnPreDrawListeners;
    if ( listeners.size() > 0) {
        // Iterate a SNAPSHOT: a preDraw listener may remove itself (MultiListener
        // detaches on first fire) or add others mid-dispatch — a live range-for
        // then walks invalidated iterators (valgrind: invalid read of the shared
        // control block inside the per-element copy). AOSP copies the list for
        // the same reason. CallbackBase copies share the mID, so an identity
        // removal by a running listener still finds its entry.
        std::vector<CallbackBase<bool>> snapshot = mOnPreDrawListeners;
        for (auto listener : snapshot) {
            cancelDraw |= !listener();//(access.get(i).onPreDraw());
        }
    }
    return cancelDraw;
}

void ViewTreeObserver::dispatchOnWindowShown() {
    mWindowShown = true;
    auto&listeners = mOnWindowShownListeners;
    if (listeners.size() > 0) {
        std::vector<OnWindowShownListener> snapshot = mOnWindowShownListeners;
        for (auto listener:snapshot) {
            listener();//access.get(i).onWindowShown();
        }
    }
}

void ViewTreeObserver::dispatchOnDraw() {
    if (mOnDrawListeners.size()) {
        mInDispatchOnDraw = true;
        // Snapshot: add/removeOnDrawListener are illegal inside onDraw (AOSP
        // throws) but the port only logs — a live range-for would walk a
        // realloc'd buffer when the guard is ignored.
        std::vector<OnDrawListener> snapshot = mOnDrawListeners;
        for (auto listener:snapshot) {
            listener();//onDraw();
        }
        mInDispatchOnDraw = false;
    }
}

void ViewTreeObserver::dispatchOnTouchModeChanged(bool inTouchMode) {
    auto& listeners = mOnTouchModeChangeListeners;
    std::vector<OnTouchModeChangeListener> snapshot = listeners;
    for (OnTouchModeChangeListener listener : snapshot) {
        listener(inTouchMode);//.onTouchModeChanged(inTouchMode);
    }
}

void ViewTreeObserver::dispatchOnScrollChanged() {
    auto&listeners = mOnScrollChangedListeners;
    std::vector<OnScrollChangedListener> snapshot = listeners;
    for (auto listener:snapshot) {
         listener();//onScrollChanged();
    }
}

bool ViewTreeObserver::hasComputeInternalInsetsListeners() {
    auto listeners = mOnComputeInternalInsetsListeners;
    return listeners.size() > 0;
}

void ViewTreeObserver::dispatchOnComputeInternalInsets(InternalInsetsInfo& inoutInfo) {
    auto  listeners = mOnComputeInternalInsetsListeners;
    for (auto listener:listeners){
        listener(inoutInfo);//onComputeInternalInsets(inoutInfo);
    }
}

void ViewTreeObserver::dispatchOnEnterAnimationComplete() {
    auto listeners = mOnEnterAnimationCompleteListeners;
    for (OnEnterAnimationCompleteListener listener : listeners) {
        listener();//.onEnterAnimationComplete();
    }
}

void ViewTreeObserver::clearAllListeners() {
    mOnWindowFocusListeners.clear();
    mOnWindowAttachListeners.clear();
    mOnGlobalFocusListeners.clear();
    mOnTouchModeChangeListeners.clear();
    mOnEnterAnimationCompleteListeners.clear();
    mOnGlobalLayoutListeners.clear();
    mOnComputeInternalInsetsListeners.clear();
    mOnScrollChangedListeners.clear();
    mOnPreDrawListeners.clear();
    mOnWindowShownListeners.clear();
    mOnDrawListeners.clear();
}

void ViewTreeObserver::addOnSystemGestureExclusionRectsChangedListener(
        const OnSystemGestureExclusionRectsChangedListener& listener) {
    checkIsAlive();
    if (std::find(mOnSystemGestureExclusionRectsListeners.begin(), mOnSystemGestureExclusionRectsListeners.end(), listener) != mOnSystemGestureExclusionRectsListeners.end()) return;
    mOnSystemGestureExclusionRectsListeners.push_back(listener);
}

void ViewTreeObserver::removeOnSystemGestureExclusionRectsChangedListener(
        const OnSystemGestureExclusionRectsChangedListener& listener) {
    checkIsAlive();
    auto& v = mOnSystemGestureExclusionRectsListeners;
    auto it = std::find(v.begin(), v.end(), listener);
    if (it != v.end()) v.erase(it);
}

void ViewTreeObserver::dispatchOnSystemGestureExclusionRectsChanged(
        const std::vector<Rect>& rects) {
    /* AOSP dedups: no dispatch when the aggregated rects did not change
     * (the doesNotDispatchWhenRectsDidNotChange contract; WMS-side in
     * AOSP, observer-side here). */
    if (rects == mLastSystemGestureExclusionRects) {
        return;
    }
    mLastSystemGestureExclusionRects = rects;
    auto listeners = mOnSystemGestureExclusionRectsListeners;
    for (auto& listener : listeners) {   // CallbackBase::operator() is non-const
        listener(rects);
    }
}
}
