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
#ifndef __VIEW_TREE_OBSERVER_H__
#define __VIEW_TREE_OBSERVER_H__
#include <cairomm/region.h>
#include <core/callbackbase.h>
#include <core/rect.h>
#include <algorithm>
#include <vector>
namespace cdroid{
class View;
class Context;
class ViewTreeObserver{
public:
    class OnWindowAttachListener:public EventSet{
    public:
       CallbackBase <void> onWindowAttached;
       CallbackBase <void> onWindowDetached;
    };
    typedef CallbackBase <void,bool> OnWindowFocusChangeListener;
    typedef CallbackBase <void,View*, View*> OnGlobalFocusChangeListener;
    typedef CallbackBase <void> OnGlobalLayoutListener;
    typedef CallbackBase <bool> OnPreDrawListener;
    typedef CallbackBase <void> OnDrawListener;
    typedef CallbackBase <void,bool> OnTouchModeChangeListener;
    typedef CallbackBase <void> OnScrollChangedListener;
    typedef CallbackBase <void> OnWindowShownListener;

    class InternalInsetsInfo{
    public:
        static constexpr int TOUCHABLE_INSETS_FRAME = 0;
        static constexpr int TOUCHABLE_INSETS_CONTENT = 1;
        static constexpr int TOUCHABLE_INSETS_VISIBLE = 2;
        static constexpr int TOUCHABLE_INSETS_REGION = 3;
    public:
        Rect contentInsets;
        Rect visibleInsets;
        Cairo::RefPtr<Cairo::Region> touchableRegion;
        int mTouchableInsets;
    public:
        void setTouchableInsets(int val);
        void reset();
        bool isEmpty()const;
        int hashCode()const;
        bool equals(Object*)const;
        void set(const InternalInsetsInfo& other);
    };
    typedef CallbackBase <void,InternalInsetsInfo&> OnComputeInternalInsetsListener;
    typedef CallbackBase <void> OnEnterAnimationCompleteListener;
private:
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

    CopyOnWriteArray <OnWindowFocusChangeListener> mOnWindowFocusListeners;
    CopyOnWriteArray<CallbackBase<void, const std::vector<Rect>&>>
            mOnSystemGestureExclusionRectsListeners;
    std::vector<Rect> mLastSystemGestureExclusionRects;   // dispatch dedup
    CopyOnWriteArray <OnWindowAttachListener> mOnWindowAttachListeners;
    CopyOnWriteArray <OnGlobalFocusChangeListener> mOnGlobalFocusListeners;
    CopyOnWriteArray <OnTouchModeChangeListener> mOnTouchModeChangeListeners;
    CopyOnWriteArray <OnEnterAnimationCompleteListener> mOnEnterAnimationCompleteListeners;

    CopyOnWriteArray <OnGlobalLayoutListener> mOnGlobalLayoutListeners;
    CopyOnWriteArray <OnComputeInternalInsetsListener> mOnComputeInternalInsetsListeners;
    CopyOnWriteArray <OnScrollChangedListener> mOnScrollChangedListeners;
    CopyOnWriteArray <OnPreDrawListener> mOnPreDrawListeners;
    CopyOnWriteArray <OnWindowShownListener> mOnWindowShownListeners;
    CopyOnWriteArray <OnDrawListener> mOnDrawListeners;

    bool mInDispatchOnDraw;
    static bool sIllegalOnDrawModificationIsFatal;
    bool mWindowShown;
    bool mAlive;
public:
    ViewTreeObserver(cdroid::Context* context);
    void merge(ViewTreeObserver& observer);
    void addOnWindowAttachListener(const OnWindowAttachListener& victim);
    void removeOnWindowAttachListener(const OnWindowAttachListener& victim);
    void addOnWindowFocusChangeListener(const OnWindowFocusChangeListener& listener);
    void removeOnWindowFocusChangeListener(const OnWindowFocusChangeListener& victim);
    void addOnGlobalFocusChangeListener(const OnGlobalFocusChangeListener& listener);
    void removeOnGlobalFocusChangeListener(const OnGlobalFocusChangeListener& victim);
    void addOnGlobalLayoutListener(const OnGlobalLayoutListener& listener);
    void removeGlobalOnLayoutListener(const OnGlobalLayoutListener& victim);
    void removeOnGlobalLayoutListener(const OnGlobalLayoutListener& victim);
    void addOnPreDrawListener(const OnPreDrawListener& listener);
    void removeOnPreDrawListener(const OnPreDrawListener& victim);
    void addOnWindowShownListener(const OnWindowShownListener& listener);
    void removeOnWindowShownListener(const OnWindowShownListener& victim);
    void addOnDrawListener(const OnDrawListener& listener);
    void removeOnDrawListener(const OnDrawListener& victim);
    void addOnScrollChangedListener(const OnScrollChangedListener& listener);
    void removeOnScrollChangedListener(const OnScrollChangedListener& victim);
    void addOnTouchModeChangeListener(const OnTouchModeChangeListener& listener);
    /* Drop EVERY registered listener (no AOSP counterpart - GC world's
     * owner never needs it). Ownership discipline: registered listeners may
     * capture state that dies before the observer (AOSP leans on GC); a
     * long-lived observer that must outlive its registrants clears between
     * generations. The gui_test harness calls this between cases (AOSP's
     * fresh-Activity-per-test parity). */
    void clearAllListeners();
    void removeOnTouchModeChangeListener(const OnTouchModeChangeListener& victim);
    void addOnComputeInternalInsetsListener(const OnComputeInternalInsetsListener& listener);
    void removeOnComputeInternalInsetsListener(const OnComputeInternalInsetsListener& victim);
    void addOnEnterAnimationCompleteListener(const OnEnterAnimationCompleteListener& listener);
    void removeOnEnterAnimationCompleteListener(const OnEnterAnimationCompleteListener& listener);
    void checkIsAlive()const;
    bool isAlive()const;
    void kill();
    void dispatchOnWindowAttachedChange(bool attached);
    void dispatchOnWindowFocusChange(bool hasFocus);
    /* AOSP ViewTreeObserver.addOnSystemGestureExclusionRectsChangedListener(
     * Consumer<List<Rect>>) (:1007/:1021): notified with the window-coord
     * aggregated rects whenever any view's exclusions change. */
    using OnSystemGestureExclusionRectsChangedListener =
            CallbackBase<void, const std::vector<Rect>&>;   // identity-comparable
    void addOnSystemGestureExclusionRectsChangedListener(
            const OnSystemGestureExclusionRectsChangedListener& listener);
    void removeOnSystemGestureExclusionRectsChangedListener(
            const OnSystemGestureExclusionRectsChangedListener& listener);
    void dispatchOnSystemGestureExclusionRectsChanged(const std::vector<Rect>& rects);
    void dispatchOnGlobalFocusChange(View* oldFocus, View* newFocus);
    void dispatchOnGlobalLayout();
    bool hasOnPreDrawListeners();
    bool dispatchOnPreDraw();
    void dispatchOnWindowShown();
    void dispatchOnDraw();
    void dispatchOnTouchModeChanged(bool inTouchMode);
    void dispatchOnScrollChanged();
    bool hasComputeInternalInsetsListeners();
    void dispatchOnComputeInternalInsets(InternalInsetsInfo& inoutInfo);
    void dispatchOnEnterAnimationComplete();
};
}//endof namespace
#endif //__VIEW_TREE_OBSERVER_H__
