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
    // Identity-deduping merge (addAll dedups per entry): a raw splice would
    // create duplicates no single-entry remove can erase — the historical
    // stranded-copy preDraw/touchMode crash seam. AOSP survives duplicates
    // via GC; CDROID keeps every observer identity-unique.
    mOnWindowAttachListeners.addAll(observer.mOnWindowAttachListeners);
    mOnWindowFocusListeners.addAll(observer.mOnWindowFocusListeners);
    mOnGlobalFocusListeners.addAll(observer.mOnGlobalFocusListeners);
    mOnGlobalLayoutListeners.addAll(observer.mOnGlobalLayoutListeners);
    mOnPreDrawListeners.addAll(observer.mOnPreDrawListeners);
    mOnDrawListeners.addAll(observer.mOnDrawListeners);
    mOnTouchModeChangeListeners.addAll(observer.mOnTouchModeChangeListeners);
    mOnComputeInternalInsetsListeners.addAll(observer.mOnComputeInternalInsetsListeners);
    mOnScrollChangedListeners.addAll(observer.mOnScrollChangedListeners);
    mOnWindowShownListeners.addAll(observer.mOnWindowShownListeners);

    observer.kill();
}

/* add/remove below delegate to the family's CopyOnWriteArray (identity
 * dedup + copy-on-write rerouting live there). */

void ViewTreeObserver::addOnWindowAttachListener(const OnWindowAttachListener& listener) {
    checkIsAlive();
    mOnWindowAttachListeners.add(listener);
}

void ViewTreeObserver::removeOnWindowAttachListener(const OnWindowAttachListener& victim) {
    checkIsAlive();
    mOnWindowAttachListeners.remove(victim);
}

void ViewTreeObserver::addOnWindowFocusChangeListener(const OnWindowFocusChangeListener& listener) {
    checkIsAlive();
    mOnWindowFocusListeners.add(listener);
}

void ViewTreeObserver::removeOnWindowFocusChangeListener(const OnWindowFocusChangeListener& victim) {
    checkIsAlive();
    mOnWindowFocusListeners.remove(victim);
}

void ViewTreeObserver::addOnGlobalFocusChangeListener(const OnGlobalFocusChangeListener& listener) {
    checkIsAlive();
    mOnGlobalFocusListeners.add(listener);
}

void ViewTreeObserver::removeOnGlobalFocusChangeListener(const OnGlobalFocusChangeListener& victim) {
    checkIsAlive();
    mOnGlobalFocusListeners.remove(victim);
}

void ViewTreeObserver::addOnGlobalLayoutListener(const OnGlobalLayoutListener& listener) {
    checkIsAlive();
    mOnGlobalLayoutListeners.add(listener);
}

//@Deprecated
void ViewTreeObserver::removeGlobalOnLayoutListener(const OnGlobalLayoutListener& victim) {
    removeOnGlobalLayoutListener(victim);
}

void ViewTreeObserver::removeOnGlobalLayoutListener(const OnGlobalLayoutListener& victim) {
    checkIsAlive();
    mOnGlobalLayoutListeners.remove(victim);
}

void ViewTreeObserver::addOnPreDrawListener(const OnPreDrawListener& listener) {
    checkIsAlive();
    mOnPreDrawListeners.add(listener);
}

void ViewTreeObserver::removeOnPreDrawListener(const OnPreDrawListener& victim) {
    checkIsAlive();
    mOnPreDrawListeners.remove(victim);   // single-entry: add-side dedup guarantees
}

void ViewTreeObserver::addOnWindowShownListener(const OnWindowShownListener& listener) {
    checkIsAlive();
    mOnWindowShownListeners.add(listener);
    if (mWindowShown) {
        // AOSP fires the argument itself; fire a mutable copy (the stored
        // entry may be parked in the copy-on-write duplicate).
        OnWindowShownListener fire = listener;/*call listener.onWindowShown()*/
        fire();
    }
}

void ViewTreeObserver::removeOnWindowShownListener(const OnWindowShownListener& victim) {
    checkIsAlive();
    mOnWindowShownListeners.remove(victim);
}

void ViewTreeObserver::addOnDrawListener(const OnDrawListener& listener) {
    checkIsAlive();

    if (mInDispatchOnDraw) {
        // AOSP throws IllegalStateException (or logs when non-fatal); the
        // dispatchOnDraw snapshot makes the mutation safe, so just warn.
        LOGE("ViewTreeObserver: Cannot call addOnDrawListener inside of onDraw");
    }
    mOnDrawListeners.add(listener);
}

void ViewTreeObserver::removeOnDrawListener(const OnDrawListener& victim) {
    checkIsAlive();
    if (mInDispatchOnDraw) {
        LOGE("ViewTreeObserver: Cannot call removeOnDrawListener inside of onDraw");
    }
    mOnDrawListeners.remove(victim);
}

void ViewTreeObserver::addOnScrollChangedListener(const OnScrollChangedListener& listener) {
    checkIsAlive();
    mOnScrollChangedListeners.add(listener);
}

void ViewTreeObserver::removeOnScrollChangedListener(const OnScrollChangedListener& victim) {
    checkIsAlive();
    mOnScrollChangedListeners.remove(victim);
}

void ViewTreeObserver::addOnTouchModeChangeListener(const OnTouchModeChangeListener& listener) {
    checkIsAlive();
    mOnTouchModeChangeListeners.add(listener);
}

void ViewTreeObserver::removeOnTouchModeChangeListener(const OnTouchModeChangeListener& victim) {
    checkIsAlive();
    mOnTouchModeChangeListeners.remove(victim);
}

void ViewTreeObserver::addOnComputeInternalInsetsListener(const OnComputeInternalInsetsListener& listener) {
    checkIsAlive();
    mOnComputeInternalInsetsListeners.add(listener);
}

void ViewTreeObserver::removeOnComputeInternalInsetsListener(const OnComputeInternalInsetsListener& victim) {
    checkIsAlive();
    mOnComputeInternalInsetsListeners.remove(victim);
}

void ViewTreeObserver::addOnEnterAnimationCompleteListener(const OnEnterAnimationCompleteListener& listener) {
    checkIsAlive();
    mOnEnterAnimationCompleteListeners.add(listener);
}

void ViewTreeObserver::removeOnEnterAnimationCompleteListener(const OnEnterAnimationCompleteListener& listener) {
    checkIsAlive();
    mOnEnterAnimationCompleteListeners.remove(listener);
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
    mOnWindowAttachListeners.dispatch([attached](OnWindowAttachListener& listener) {
        if (attached) listener.onWindowAttached();
        else listener.onWindowDetached();
    });
}

void ViewTreeObserver::dispatchOnWindowFocusChange(bool hasFocus) {
    mOnWindowFocusListeners.dispatch([hasFocus](OnWindowFocusChangeListener& listener) {
        listener(hasFocus);//.onWindowFocusChanged(hasFocus);
    });
}

void ViewTreeObserver::dispatchOnGlobalFocusChange(View* oldFocus, View* newFocus) {
    mOnGlobalFocusListeners.dispatch([oldFocus, newFocus](OnGlobalFocusChangeListener& listener) {
        listener(oldFocus,newFocus);//.onGlobalFocusChanged(oldFocus, newFocus);
    });
}

void ViewTreeObserver::dispatchOnGlobalLayout() {
    // One-shot self-removers land in the copy-on-write duplicate, never
    // under the cursor (AOSP CopyOnWriteArray snapshot semantics).
    mOnGlobalLayoutListeners.dispatch([](OnGlobalLayoutListener& listener) {
        listener();//access.get(i).onGlobalLayout();
    });
}

bool ViewTreeObserver::hasOnPreDrawListeners() {
    return  !mOnPreDrawListeners.empty();
}

bool ViewTreeObserver::dispatchOnPreDraw() {
    bool cancelDraw = false;
    // Self-removing/mid-dispatch-add writes go to the copy-on-write duplicate
    // (the hazard the former value snapshot defended against; now thin).
    mOnPreDrawListeners.dispatch([&cancelDraw](OnPreDrawListener& listener) {
        cancelDraw |= !listener();//(access.get(i).onPreDraw());
    });
    return cancelDraw;
}

void ViewTreeObserver::dispatchOnWindowShown() {
    mWindowShown = true;
    mOnWindowShownListeners.dispatch([](OnWindowShownListener& listener) {
        listener();//access.get(i).onWindowShown();
    });
}

void ViewTreeObserver::dispatchOnDraw() {
    if (!mOnDrawListeners.empty()) {
        mInDispatchOnDraw = true;
        // add/remove inside onDraw are illegal (AOSP throws) but the port
        // only logs; the COW duplicate keeps the array walkable anyway.
        mOnDrawListeners.dispatch([](OnDrawListener& listener) {
            listener();//onDraw();
        });
        mInDispatchOnDraw = false;
    }
}

void ViewTreeObserver::dispatchOnTouchModeChanged(bool inTouchMode) {
    mOnTouchModeChangeListeners.dispatch([inTouchMode](OnTouchModeChangeListener& listener) {
        listener(inTouchMode);//.onTouchModeChanged(inTouchMode);
    });
}

void ViewTreeObserver::dispatchOnScrollChanged() {
    mOnScrollChangedListeners.dispatch([](OnScrollChangedListener& listener) {
         listener();//onScrollChanged();
    });
}

bool ViewTreeObserver::hasComputeInternalInsetsListeners() {
    return !mOnComputeInternalInsetsListeners.empty();
}

void ViewTreeObserver::dispatchOnComputeInternalInsets(InternalInsetsInfo& inoutInfo) {
    mOnComputeInternalInsetsListeners.dispatch([&inoutInfo](OnComputeInternalInsetsListener& listener) {
        listener(inoutInfo);//onComputeInternalInsets(inoutInfo);
    });
}

void ViewTreeObserver::dispatchOnEnterAnimationComplete() {
    mOnEnterAnimationCompleteListeners.dispatch([](OnEnterAnimationCompleteListener& listener) {
        listener();//.onEnterAnimationComplete();
    });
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
    mOnSystemGestureExclusionRectsListeners.add(listener);
}

void ViewTreeObserver::removeOnSystemGestureExclusionRectsChangedListener(
        const OnSystemGestureExclusionRectsChangedListener& listener) {
    checkIsAlive();
    mOnSystemGestureExclusionRectsListeners.remove(listener);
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
    mOnSystemGestureExclusionRectsListeners.dispatch(
            [&rects](OnSystemGestureExclusionRectsChangedListener& listener) {
        listener(rects);   // CallbackBase::operator() is non-const
    });
}
}
