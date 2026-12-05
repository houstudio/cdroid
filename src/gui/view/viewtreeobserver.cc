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
    result = 31 * result + touchableRegion.hashCode();*/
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



namespace {
/* CopyOnWriteArray<T> — AOSP ViewTreeObserver.java:1234+ (moved out of the
 * header: the header instantiation cost 147 TUs x ~200KB of pure type DIE). */
    /* ViewTreeObserver.java CopyOnWriteArray: dispatch walks the FROZEN live
     * array through a reusable pointer scratch (thin snapshot — Scroll/PreDraw
     * fire every frame and used to value-copy the list per dispatch);
     * mid-dispatch add/remove/clear go to a copy-on-write duplicate made at
     * the first write, canonical at end(). Removed-if-unvisited still fires,
     * added stays invisible (AOSP semantics). Nested start (upstream throws)
     * falls back to a value snapshot. */
    template<typename T>
    class CopyOnWriteArray{
    private:
        std::vector<T> mData;      // AOSP mData (frozen while started)
        std::vector<T> mDataCopy;  // AOSP mDataCopy (write target while started)
        std::vector<T*> mScratch;  // reusable dispatch snapshot (thin: N pointers)
        bool mCopyValid = false;   // AOSP mDataCopy != null
        bool mStart = false;       // AOSP mStart
        std::vector<T>& getArray(){
            if (mStart) {
                if (!mCopyValid) {
                    mDataCopy = mData;   // the on-demand copy-on-write duplicate
                    mCopyValid = true;
                }
                return mDataCopy;
            }
            return mData;
        }
    public:
        /* AOSP add/remove/clear route through getArray(); the identity dedup is
         * the port's (AOSP allows duplicates — the historical attach-merge
         * stranded-copy crash class). */
        void add(const T& item){
            std::vector<T>& array = getArray();
            if (std::find(array.begin(), array.end(), item) == array.end()) {
                array.push_back(item);
            }
        }
        void remove(const T& item){
            std::vector<T>& array = getArray();
            auto it = std::find(array.begin(), array.end(), item);
            if (it != array.end()) array.erase(it);
        }
        void clear(){
            getArray().clear();
        }
        /* merge() splice: identity-dedup union with the peer's mData (AOSP addAll). */
        void addAll(const CopyOnWriteArray<T>& other){
            for (const auto& item : other.mData) add(item);
        }
        /* AOSP size(): once started and written, the copy is the logical content. */
        size_t size() const {
            return (mStart && mCopyValid) ? mDataCopy.size() : mData.size();
        }
        bool empty() const { return size() == 0; }
        /* AOSP start(): iteration gets the live array + pre-read count; false => nested. */
        bool start(){
            if (mStart) return false;
            mStart = true;
            mScratch.clear();
            mScratch.reserve(mData.size());
            for (auto& item : mData) mScratch.push_back(&item);
            return true;
        }
        /* AOSP end(): the copy, if written, becomes canonical. */
        void end(){
            mStart = false;
            mScratch.clear();   // capacity kept for the next dispatch
            if (mCopyValid) {
                mData = std::move(mDataCopy);
                mDataCopy.clear();   // moved-from husk
                mCopyValid = false;
            }
        }
        /* AOSP Access: pre-read size + get(i) over the frozen array. */
        size_t count() const { return mScratch.size(); }
        T& get(size_t i) { return *mScratch[i]; }
        /* One dispatch, AOSP start()/try{...}/finally{end()} shape: the
         * guard runs end() even when a listener functor throws. */
        template<typename F> void dispatch(F&& fire){
            if (start()) {
                struct EndGuard {
                    CopyOnWriteArray& host;
                    ~EndGuard() { host.end(); }
                } endGuard{*this};
                const size_t count = mScratch.size();   // pre-read count (AOSP Access.mSize)
                for (size_t i = 0; i < count; i++) {
                    fire(*mScratch[i]);
                }
            } else {
                // Nested start (upstream throws): value snapshot of the
                // logical contents — the pre-COW behavior.
                std::vector<T> listeners = (mCopyValid ? mDataCopy : mData);
                for (auto& l : listeners) fire(l);
            }
        }
    };

    /* AOSP null-until-add listeners (ViewTreeObserver.java's per-list
     * `if (mXxx == null) mXxx = new CopyOnWriteArrayList<>()`): each slot
     * materializes on its first add; untouched slots stay null, so a
     * floating observer carrying one preDraw listener no longer pays for
     * all twelve arrays. */
    template<typename T>
    static CopyOnWriteArray<T>& ensureSlot(std::unique_ptr<CopyOnWriteArray<T>>& slot) {
        if (!slot) slot = std::make_unique<CopyOnWriteArray<T>>();
        return *slot;
    }
    /* AOSP merge() per-list shape: empty dst steals the reference (here:
     * move the slot), non-empty unions via addAll. */
    template<typename T>
    static void mergeSlot(std::unique_ptr<CopyOnWriteArray<T>>& dst,
            std::unique_ptr<CopyOnWriteArray<T>>& src) {
        if (!src) return;
        if (!dst) {
            dst = std::move(src);
            return;
        }
        dst->addAll(*src);
    }
    template<typename T, typename F>
    static void dispatchSlot(const std::unique_ptr<CopyOnWriteArray<T>>& slot, F&& fire) {
        if (slot) slot->dispatch(std::forward<F>(fire));
    }

} // anonymous namespace

struct ViewTreeObserver::ListenerRegistry {
    std::unique_ptr<CopyOnWriteArray<OnWindowFocusChangeListener>> mOnWindowFocusListeners;
    std::unique_ptr<CopyOnWriteArray<OnSystemGestureExclusionRectsChangedListener>> mOnSystemGestureExclusionRectsListeners;
    std::unique_ptr<CopyOnWriteArray<OnWindowAttachListener>> mOnWindowAttachListeners;
    std::unique_ptr<CopyOnWriteArray<OnGlobalFocusChangeListener>> mOnGlobalFocusListeners;
    std::unique_ptr<CopyOnWriteArray<OnTouchModeChangeListener>> mOnTouchModeChangeListeners;
    std::unique_ptr<CopyOnWriteArray<OnEnterAnimationCompleteListener>> mOnEnterAnimationCompleteListeners;
    std::unique_ptr<CopyOnWriteArray<OnGlobalLayoutListener>> mOnGlobalLayoutListeners;
    std::unique_ptr<CopyOnWriteArray<OnComputeInternalInsetsListener>> mOnComputeInternalInsetsListeners;
    std::unique_ptr<CopyOnWriteArray<OnScrollChangedListener>> mOnScrollChangedListeners;
    std::unique_ptr<CopyOnWriteArray<OnPreDrawListener>> mOnPreDrawListeners;
    std::unique_ptr<CopyOnWriteArray<OnWindowShownListener>> mOnWindowShownListeners;
    std::unique_ptr<CopyOnWriteArray<OnDrawListener>> mOnDrawListeners;
};

ViewTreeObserver::ViewTreeObserver(Context* context) {
    sIllegalOnDrawModificationIsFatal = true;
    mAlive = true;
    mWindowShown =false;
    mInDispatchOnDraw =false;
    //context.getApplicationInfo().targetSdkVersion >= Build.VERSION_CODES.O;
}

ViewTreeObserver::~ViewTreeObserver() = default;

void ViewTreeObserver::merge(ViewTreeObserver& observer) {
    // Identity-deduping merge (addAll dedups per entry): a raw splice would
    // create duplicates no single-entry remove can erase — the historical
    // stranded-copy preDraw/touchMode crash seam. AOSP survives duplicates
    // via GC; CDROID keeps every observer identity-unique.
    if (!observer.mListeners) {
        observer.kill();
        return;
    }
    if (!mListeners) mListeners = std::make_unique<ListenerRegistry>();
    mergeSlot(mListeners->mOnWindowAttachListeners, observer.mListeners->mOnWindowAttachListeners);
    mergeSlot(mListeners->mOnWindowFocusListeners, observer.mListeners->mOnWindowFocusListeners);
    mergeSlot(mListeners->mOnGlobalFocusListeners, observer.mListeners->mOnGlobalFocusListeners);
    mergeSlot(mListeners->mOnGlobalLayoutListeners, observer.mListeners->mOnGlobalLayoutListeners);
    mergeSlot(mListeners->mOnPreDrawListeners, observer.mListeners->mOnPreDrawListeners);
    mergeSlot(mListeners->mOnDrawListeners, observer.mListeners->mOnDrawListeners);
    mergeSlot(mListeners->mOnTouchModeChangeListeners, observer.mListeners->mOnTouchModeChangeListeners);
    mergeSlot(mListeners->mOnComputeInternalInsetsListeners, observer.mListeners->mOnComputeInternalInsetsListeners);
    mergeSlot(mListeners->mOnScrollChangedListeners, observer.mListeners->mOnScrollChangedListeners);
    mergeSlot(mListeners->mOnWindowShownListeners, observer.mListeners->mOnWindowShownListeners);
    mergeSlot(mListeners->mOnSystemGestureExclusionRectsListeners,
            observer.mListeners->mOnSystemGestureExclusionRectsListeners);   // AOSP merge includes the gesture-exclusion list

    observer.kill();
}

/* add/remove below delegate to the family's CopyOnWriteArray (identity
 * dedup + copy-on-write rerouting live there). Adds materialize the
 * registry and their slot (AOSP null-until-add); removes/dispatches just
 * null-check. */

void ViewTreeObserver::addOnWindowAttachListener(const OnWindowAttachListener& listener) {
    checkIsAlive();
    if (!mListeners) mListeners = std::make_unique<ListenerRegistry>();
    ensureSlot(mListeners->mOnWindowAttachListeners).add(listener);
}

void ViewTreeObserver::removeOnWindowAttachListener(const OnWindowAttachListener& victim) {
    checkIsAlive();
    if (mListeners && mListeners->mOnWindowAttachListeners) {
        mListeners->mOnWindowAttachListeners->remove(victim);
    }
}

void ViewTreeObserver::addOnWindowFocusChangeListener(const OnWindowFocusChangeListener& listener) {
    checkIsAlive();
    if (!mListeners) mListeners = std::make_unique<ListenerRegistry>();
    ensureSlot(mListeners->mOnWindowFocusListeners).add(listener);
}

void ViewTreeObserver::removeOnWindowFocusChangeListener(const OnWindowFocusChangeListener& victim) {
    checkIsAlive();
    if (mListeners && mListeners->mOnWindowFocusListeners) {
        mListeners->mOnWindowFocusListeners->remove(victim);
    }
}

void ViewTreeObserver::addOnGlobalFocusChangeListener(const OnGlobalFocusChangeListener& listener) {
    checkIsAlive();
    if (!mListeners) mListeners = std::make_unique<ListenerRegistry>();
    ensureSlot(mListeners->mOnGlobalFocusListeners).add(listener);
}

void ViewTreeObserver::removeOnGlobalFocusChangeListener(const OnGlobalFocusChangeListener& victim) {
    checkIsAlive();
    if (mListeners && mListeners->mOnGlobalFocusListeners) {
        mListeners->mOnGlobalFocusListeners->remove(victim);
    }
}

void ViewTreeObserver::addOnGlobalLayoutListener(const OnGlobalLayoutListener& listener) {
    checkIsAlive();
    if (!mListeners) mListeners = std::make_unique<ListenerRegistry>();
    ensureSlot(mListeners->mOnGlobalLayoutListeners).add(listener);
}

//@Deprecated
void ViewTreeObserver::removeGlobalOnLayoutListener(const OnGlobalLayoutListener& victim) {
    removeOnGlobalLayoutListener(victim);
}

void ViewTreeObserver::removeOnGlobalLayoutListener(const OnGlobalLayoutListener& victim) {
    checkIsAlive();
    if (mListeners && mListeners->mOnGlobalLayoutListeners) {
        mListeners->mOnGlobalLayoutListeners->remove(victim);
    }
}

void ViewTreeObserver::addOnPreDrawListener(const OnPreDrawListener& listener) {
    checkIsAlive();
    if (!mListeners) mListeners = std::make_unique<ListenerRegistry>();
    ensureSlot(mListeners->mOnPreDrawListeners).add(listener);
}

void ViewTreeObserver::removeOnPreDrawListener(const OnPreDrawListener& victim) {
    checkIsAlive();
    if (mListeners && mListeners->mOnPreDrawListeners) {
        mListeners->mOnPreDrawListeners->remove(victim);   // single-entry: add-side dedup guarantees
    }
}

void ViewTreeObserver::addOnWindowShownListener(const OnWindowShownListener& listener) {
    checkIsAlive();
    if (!mListeners) mListeners = std::make_unique<ListenerRegistry>();
    ensureSlot(mListeners->mOnWindowShownListeners).add(listener);
    if (mWindowShown) {
        // AOSP fires the argument itself; fire a mutable copy (the stored
        // entry may be parked in the copy-on-write duplicate).
        OnWindowShownListener fire = listener;/*call listener.onWindowShown()*/
        fire();
    }
}

void ViewTreeObserver::removeOnWindowShownListener(const OnWindowShownListener& victim) {
    checkIsAlive();
    if (mListeners && mListeners->mOnWindowShownListeners) {
        mListeners->mOnWindowShownListeners->remove(victim);
    }
}

void ViewTreeObserver::addOnDrawListener(const OnDrawListener& listener) {
    checkIsAlive();

    if (mInDispatchOnDraw) {
        // AOSP throws IllegalStateException (or logs when non-fatal); the
        // dispatchOnDraw snapshot makes the mutation safe, so just warn.
        LOGE("ViewTreeObserver: Cannot call addOnDrawListener inside of onDraw");
    }
    if (!mListeners) mListeners = std::make_unique<ListenerRegistry>();
    ensureSlot(mListeners->mOnDrawListeners).add(listener);
}

void ViewTreeObserver::removeOnDrawListener(const OnDrawListener& victim) {
    checkIsAlive();
    if (mInDispatchOnDraw) {
        LOGE("ViewTreeObserver: Cannot call removeOnDrawListener inside of onDraw");
    }
    if (mListeners && mListeners->mOnDrawListeners) {
        mListeners->mOnDrawListeners->remove(victim);
    }
}

void ViewTreeObserver::addOnScrollChangedListener(const OnScrollChangedListener& listener) {
    checkIsAlive();
    if (!mListeners) mListeners = std::make_unique<ListenerRegistry>();
    ensureSlot(mListeners->mOnScrollChangedListeners).add(listener);
}

void ViewTreeObserver::removeOnScrollChangedListener(const OnScrollChangedListener& victim) {
    checkIsAlive();
    if (mListeners && mListeners->mOnScrollChangedListeners) {
        mListeners->mOnScrollChangedListeners->remove(victim);
    }
}

void ViewTreeObserver::addOnTouchModeChangeListener(const OnTouchModeChangeListener& listener) {
    checkIsAlive();
    if (!mListeners) mListeners = std::make_unique<ListenerRegistry>();
    ensureSlot(mListeners->mOnTouchModeChangeListeners).add(listener);
}

void ViewTreeObserver::removeOnTouchModeChangeListener(const OnTouchModeChangeListener& victim) {
    checkIsAlive();
    if (mListeners && mListeners->mOnTouchModeChangeListeners) {
        mListeners->mOnTouchModeChangeListeners->remove(victim);
    }
}

void ViewTreeObserver::addOnComputeInternalInsetsListener(const OnComputeInternalInsetsListener& listener) {
    checkIsAlive();
    if (!mListeners) mListeners = std::make_unique<ListenerRegistry>();
    ensureSlot(mListeners->mOnComputeInternalInsetsListeners).add(listener);
}

void ViewTreeObserver::removeOnComputeInternalInsetsListener(const OnComputeInternalInsetsListener& victim) {
    checkIsAlive();
    if (mListeners && mListeners->mOnComputeInternalInsetsListeners) {
        mListeners->mOnComputeInternalInsetsListeners->remove(victim);
    }
}

void ViewTreeObserver::addOnEnterAnimationCompleteListener(const OnEnterAnimationCompleteListener& listener) {
    checkIsAlive();
    if (!mListeners) mListeners = std::make_unique<ListenerRegistry>();
    ensureSlot(mListeners->mOnEnterAnimationCompleteListeners).add(listener);
}

void ViewTreeObserver::removeOnEnterAnimationCompleteListener(const OnEnterAnimationCompleteListener& listener) {
    checkIsAlive();
    if (mListeners && mListeners->mOnEnterAnimationCompleteListeners) {
        mListeners->mOnEnterAnimationCompleteListeners->remove(listener);
    }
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
    if (mListeners) {
        dispatchSlot(mListeners->mOnWindowAttachListeners, [attached](OnWindowAttachListener& listener) {
            if (attached) listener.onWindowAttached();
            else listener.onWindowDetached();
        });
    }
}

void ViewTreeObserver::dispatchOnWindowFocusChange(bool hasFocus) {
    if (mListeners) {
        dispatchSlot(mListeners->mOnWindowFocusListeners, [hasFocus](OnWindowFocusChangeListener& listener) {
            listener(hasFocus);//.onWindowFocusChanged(hasFocus);
        });
    }
}

void ViewTreeObserver::dispatchOnGlobalFocusChange(View* oldFocus, View* newFocus) {
    if (mListeners) {
        dispatchSlot(mListeners->mOnGlobalFocusListeners, [oldFocus, newFocus](OnGlobalFocusChangeListener& listener) {
            listener(oldFocus,newFocus);//.onGlobalFocusChanged(oldFocus, newFocus);
        });
    }
}

void ViewTreeObserver::dispatchOnGlobalLayout() {
    // One-shot self-removers land in the copy-on-write duplicate, never
    // under the cursor (AOSP CopyOnWriteArray snapshot semantics).
    if (mListeners) {
        dispatchSlot(mListeners->mOnGlobalLayoutListeners, [](OnGlobalLayoutListener& listener) {
            listener();//access.get(i).onGlobalLayout();
        });
    }
}

bool ViewTreeObserver::hasOnPreDrawListeners() {
    return mListeners && mListeners->mOnPreDrawListeners
            && !mListeners->mOnPreDrawListeners->empty();
}

bool ViewTreeObserver::dispatchOnPreDraw() {
    bool cancelDraw = false;
    // Self-removing/mid-dispatch-add writes go to the copy-on-write duplicate
    // (the hazard the former value snapshot defended against; now thin).
    if (mListeners) {
        dispatchSlot(mListeners->mOnPreDrawListeners, [&cancelDraw](OnPreDrawListener& listener) {
            cancelDraw |= !listener();//(access.get(i).onPreDraw());
        });
    }
    return cancelDraw;
}

void ViewTreeObserver::dispatchOnWindowShown() {
    mWindowShown = true;
    if (mListeners) {
        dispatchSlot(mListeners->mOnWindowShownListeners, [](OnWindowShownListener& listener) {
            listener();//access.get(i).onWindowShown();
        });
    }
}

void ViewTreeObserver::dispatchOnDraw() {
    if (mListeners && mListeners->mOnDrawListeners) {
        mInDispatchOnDraw = true;
        // add/remove inside onDraw are illegal (AOSP throws) but the port
        // only logs; the COW duplicate keeps the array walkable anyway.
        mListeners->mOnDrawListeners->dispatch([](OnDrawListener& listener) {
            listener();//onDraw();
        });
        mInDispatchOnDraw = false;
    }
}

void ViewTreeObserver::dispatchOnTouchModeChanged(bool inTouchMode) {
    if (mListeners) {
        dispatchSlot(mListeners->mOnTouchModeChangeListeners, [inTouchMode](OnTouchModeChangeListener& listener) {
            listener(inTouchMode);//.onTouchModeChanged(inTouchMode);
        });
    }
}

void ViewTreeObserver::dispatchOnScrollChanged() {
    if (mListeners) {
        dispatchSlot(mListeners->mOnScrollChangedListeners, [](OnScrollChangedListener& listener) {
             listener();//.onScrollChanged();
        });
    }
}

bool ViewTreeObserver::hasComputeInternalInsetsListeners() {
    return mListeners && mListeners->mOnComputeInternalInsetsListeners
            && !mListeners->mOnComputeInternalInsetsListeners->empty();
}

void ViewTreeObserver::dispatchOnComputeInternalInsets(InternalInsetsInfo& inoutInfo) {
    if (mListeners) {
        dispatchSlot(mListeners->mOnComputeInternalInsetsListeners, [&inoutInfo](OnComputeInternalInsetsListener& listener) {
            listener(inoutInfo);//onComputeInternalInsets(inoutInfo);
        });
    }
}

void ViewTreeObserver::dispatchOnEnterAnimationComplete() {
    if (mListeners) {
        dispatchSlot(mListeners->mOnEnterAnimationCompleteListeners, [](OnEnterAnimationCompleteListener& listener) {
            listener();//.onEnterAnimationComplete();
        });
    }
}

void ViewTreeObserver::clearAllListeners() {
    /* Clear in place, never free the slots: a listener may reenter this from
     * inside a dispatch, and the in-flight walk points into the arrays —
     * clear() writes to the copy-on-write duplicate instead. */
    if (!mListeners) return;
    auto clearSlot = [](auto& slot) { if (slot) slot->clear(); };
    clearSlot(mListeners->mOnWindowFocusListeners);
    clearSlot(mListeners->mOnWindowAttachListeners);
    clearSlot(mListeners->mOnGlobalFocusListeners);
    clearSlot(mListeners->mOnTouchModeChangeListeners);
    clearSlot(mListeners->mOnEnterAnimationCompleteListeners);
    clearSlot(mListeners->mOnGlobalLayoutListeners);
    clearSlot(mListeners->mOnComputeInternalInsetsListeners);
    clearSlot(mListeners->mOnScrollChangedListeners);
    clearSlot(mListeners->mOnPreDrawListeners);
    clearSlot(mListeners->mOnWindowShownListeners);
    clearSlot(mListeners->mOnDrawListeners);
    clearSlot(mListeners->mOnSystemGestureExclusionRectsListeners);
}

void ViewTreeObserver::addOnSystemGestureExclusionRectsChangedListener(
        const OnSystemGestureExclusionRectsChangedListener& listener) {
    checkIsAlive();
    if (!mListeners) mListeners = std::make_unique<ListenerRegistry>();
    ensureSlot(mListeners->mOnSystemGestureExclusionRectsListeners).add(listener);
}

void ViewTreeObserver::removeOnSystemGestureExclusionRectsChangedListener(
        const OnSystemGestureExclusionRectsChangedListener& listener) {
    checkIsAlive();
    if (mListeners && mListeners->mOnSystemGestureExclusionRectsListeners) {
        mListeners->mOnSystemGestureExclusionRectsListeners->remove(listener);
    }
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
    if (mListeners) {
        dispatchSlot(mListeners->mOnSystemGestureExclusionRectsListeners,
                [&rects](OnSystemGestureExclusionRectsChangedListener& listener) {
            listener(rects);   // CallbackBase::operator() is non-const
        });
    }
}
}
