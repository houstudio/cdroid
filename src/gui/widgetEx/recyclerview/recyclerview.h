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
#ifndef __RECYCLER_VIEW_H__
#define __RECYCLER_VIEW_H__
#include <core/classloader.h>   // unified registry (REGISTER_LAYOUTMANAGER)
#include <core/cdroidefs.h>
#include <memory>
#include <vector>
#include <functional>

#include <view/viewgroup.h>
#include <core/callbackbase.h>
#include <widget/nestedscrollview.h>
#include <widget/nestedscrollinghelper.h>
#include <widgetEx/recyclerview/viewboundscheck.h>
#include <widget/linearlayout.h>

namespace cdroid{
class ChildHelper;
class AdapterHelper;
class ViewInfoStore;
class GapWorker;
class GridLayoutManager;
class RecyclerViewAccessibilityDelegate;

class CDROID_PUBLIC_API RecyclerView:public ViewGroup{
private:
    //static constexpr bool _Debug=false;
    static constexpr bool FORCE_INVALIDATE_DISPLAY_LIST = false;//Build.VERSION.SDK_INT == 18 || Build.VERSION.SDK_INT == 19 || Build.VERSION.SDK_INT == 20;
    static constexpr bool ALLOW_SIZE_IN_UNSPECIFIED_SPEC = false;//Build.VERSION.SDK_INT >= 23;
    static constexpr bool POST_UPDATES_ON_ANIMATION = true;//Build.VERSION.SDK_INT >= 16;
    static constexpr bool ALLOW_THREAD_GAP_WORK = true;//Build.VERSION.SDK_INT >= 21;
    static constexpr bool FORCE_ABS_FOCUS_SEARCH_DIRECTION = false;//Build.VERSION.SDK_INT <= 15;
    static constexpr bool IGNORE_DETACHED_FOCUSED_CHILD = false;//Build.VERSION.SDK_INT <= 15;
    static constexpr bool DISPATCH_TEMP_DETACH = false;
    static constexpr int INVALID_POINTER = -1;

    static constexpr float FLING_DESTRETCH_FACTOR = 4.f;
    static constexpr float SCROLL_FRICTION = 0.015f;
    static constexpr float INFLEXION = 0.35f; // Tension lines cross at (INFLEXION, 1)
    static constexpr float DECELERATION_RATE = 2.3582018154259448f;//(float) (std::log(0.78) / std::log(0.9));
    class ViewFlinger;
protected:
    static bool sDebugAssertionsEnabled;
    static bool sVerboseLoggingEnabled;
    class AdapterDataObservable;
    friend class GapWorker;
public:
    static constexpr int HORIZONTAL = LinearLayout::HORIZONTAL;
    static constexpr int VERTICAL = LinearLayout::VERTICAL;
    static constexpr int DEFAULT_ORIENTATION = VERTICAL;
    static constexpr int NO_POSITION = -1;
    static constexpr long NO_ID = -1;
    static constexpr int INVALID_TYPE = -1;
    static constexpr int TOUCH_SLOP_DEFAULT = 0;
    static constexpr int TOUCH_SLOP_PAGING = 1;
    static constexpr int UNDEFINED_DURATION = INT_MIN;
    static constexpr int SCROLL_STATE_IDLE = 0;
    static constexpr int SCROLL_STATE_DRAGGING = 1;
    static constexpr int SCROLL_STATE_SETTLING = 2; 
    static constexpr long FOREVER_NS = LONG_MAX;
public:
    class SmoothScroller;
    class FastScroller;
    class Adapter;
    class ViewHolder;
    // androidx.recyclerview.widget.ListAdapter lives at RV scope: the bare
    // name is taken by the android.widget ListAdapter typedef in
    // widget/adapter.h (package nesting disambiguates the two upstreams).
    template <class T> class ListAdapter;
    class Recycler;
    class State;
    class SavedState;
    class LayoutManager;
    class RecycledViewPool;
    class EdgeEffectFactory;
    /* Value-semantic adapter-data observer — phase-2 of the DataSetObserver
     * migration (the same idiom widget/adapter.h uses): EventSet gives copies
     * a shared, comparable identity, so a stored copy unregisters its source
     * while the callbacks stay plain std::function; no observer OBJECT is ever
     * new'd or deleted. Hosts capture a liveness token inside the lambdas: a
     * dead host no-ops instead of dangling (AOSP's GC-pinned reference, ported).
     * Defined inline here because RecyclerView keeps it BY VALUE (mObserver),
     * which needs the complete type at the member declaration.
     * The payload variant member keeps AOSP's "default method falls back to
     * the 2-arg hook" semantics — implemented by AdapterDataObservable, which
     * fires the payload callback when set and the 2-arg one otherwise. */
    class CDROID_PUBLIC_API AdapterDataObserver:public EventSet{
    public:
        std::function<void()> onChanged;
        std::function<void(int positionStart,int itemCount)> onItemRangeChanged;
        std::function<void(int positionStart,int itemCount,void* payload)> onItemRangeChangedPayload;
        std::function<void(int positionStart,int itemCount)> onItemRangeInserted;
        std::function<void(int positionStart,int itemCount)> onItemRangeRemoved;
        std::function<void(int fromPosition,int toPosition,int itemCount)> onItemRangeMoved;
        std::function<void()> onStateRestorationPolicyChanged;
        /* "Has at least one callback" — the registered sentinel for teardown
         * paths (an observer wired for only some events must not read absent). */
        explicit operator bool() const{
            return onChanged || onItemRangeChanged || onItemRangeChangedPayload
                || onItemRangeInserted || onItemRangeRemoved || onItemRangeMoved
                || onStateRestorationPolicyChanged;
        }
    };
    class ItemDecoration;
    class OnItemTouchListener;
    friend GridLayoutManager;
    friend class LinearLayoutManager;  // androidx package-private access (a11y scroll-to-position)
    friend RecyclerViewAccessibilityDelegate;
    DECLARE_UIEVENT(bool,OnFlingListener,int,int);
    class CDROID_PUBLIC_API ItemAnimator{
    public:
        class CDROID_PUBLIC_API ItemHolderInfo {
        public:
            int left;
            int top;
            int right;
            int bottom;
            int changeFlags;
            ItemHolderInfo();
            virtual ~ItemHolderInfo() = default;
            ItemHolderInfo* setFrom(RecyclerView::ViewHolder& holder);
            ItemHolderInfo* setFrom(RecyclerView::ViewHolder& holder,int flags);
        };
        /*struct ItemAnimatorListener {
            CallbackBase<void,ViewHolder&> onAnimationFinished;
        };*/
        //ItemAnimator::ItemAnimatorListener
        /*struct ItemAnimatorFinishedListener {
            CallbackBase<void> onAnimationsFinished;
        };*/
        DECLARE_UIEVENT(void,ItemAnimatorListener,ViewHolder&);
        DECLARE_UIEVENT(void,ItemAnimatorFinishedListener);
    private:
        friend RecyclerView;
        ItemAnimatorListener mListener;
        std::vector<ItemAnimatorFinishedListener> mFinishedListeners;
        long mAddDuration = 120;
        long mRemoveDuration = 120;
        long mMoveDuration = 250;
        long mChangeDuration = 250;
    protected:
        void setListener(const ItemAnimatorListener& listener);
        static int buildAdapterChangeFlagsForAnimations(ViewHolder* viewHolder);
    public:
        static constexpr int FLAG_CHANGED = 1<<1;
        static constexpr int FLAG_REMOVED = 1<<3;
        static constexpr int FLAG_INVALIDATED = 1<<2;
        static constexpr int FLAG_MOVED = 1<<11;
        static constexpr int FLAG_APPEARED_IN_PRE_LAYOUT = 1<<12;
    public:
        virtual ~ItemAnimator()=default;
        long getMoveDuration()const;
        void setMoveDuration(long moveDuration);
        long getAddDuration()const;
        void setAddDuration(long addDuration);
        long getRemoveDuration()const;
        void setRemoveDuration(long removeDuration);
        long getChangeDuration()const;
        void setChangeDuration(long changeDuration);
        virtual ItemHolderInfo* recordPreLayoutInformation(State& state,ViewHolder& viewHolder, int changeFlags,std::vector<void*>& payloads);
        ItemHolderInfo* recordPostLayoutInformation(State& state,ViewHolder& viewHolder);

        /* Lifetime contract (narrower than androidx, where GC keeps infos
         * alive indefinitely): the ItemHolderInfo arguments below are owned
         * by the RecyclerView's per-layout arena and die when the next
         * dispatchLayoutStep1 begins. Implementations must consume them
         * synchronously — copy out bounds/payloads, never stash the pointer
         * or an interior pointer for later. */
        virtual bool animateDisappearance(ViewHolder& viewHolder,ItemHolderInfo& preLayoutInfo, ItemHolderInfo* postLayoutInfo)=0;
        virtual bool animateAppearance(ViewHolder& viewHolder,ItemHolderInfo* preLayoutInfo, ItemHolderInfo& postLayoutInfo)=0;
        virtual bool animatePersistence(ViewHolder& viewHolder,ItemHolderInfo& preLayoutInfo, ItemHolderInfo& postLayoutInfo)=0;
        virtual bool animateChange(ViewHolder& oldHolder,ViewHolder* newHolder,ItemHolderInfo& preLayoutInfo,ItemHolderInfo& postLayoutInfo)=0;
        virtual void runPendingAnimations()=0;
        virtual void endAnimation(ViewHolder& item)=0;
        virtual void endAnimations()=0;
        virtual bool isRunning()=0;
        void dispatchAnimationFinished(ViewHolder& viewHolder);/*final*/
        virtual void onAnimationFinished(ViewHolder& viewHolder);
        void dispatchAnimationStarted(ViewHolder& viewHolder);/*final*/
        virtual void onAnimationStarted(ViewHolder& viewHolder);
        bool isRunning(const ItemAnimatorFinishedListener& listener);/*final*/
        virtual bool canReuseUpdatedViewHolder(ViewHolder& viewHolder);
        virtual bool canReuseUpdatedViewHolder(ViewHolder& viewHolder,std::vector<void*>& payloads);
        void dispatchAnimationsFinished();/*final*/
        virtual ItemHolderInfo* obtainHolderInfo();
    };
    class CDROID_PUBLIC_API LayoutParams:public ViewGroup::MarginLayoutParams{
    protected:
        friend RecyclerView;
        RecyclerView::ViewHolder* mViewHolder;
        /* "Parent-hung shell": while set, the LayoutParams owns the wrapper.
         * Set when the recycler refuses a holder whose view is still
         * attached (animation/transient state) and when a row is retired
         * raw - upstream parks nothing there and lets GC eat the wrapper;
         * the no-GC port hangs it on the view so both die together.
         * Cleared whenever the holder regains a recycler home. */
        bool mOwnsViewHolder = false;
        Rect mDecorInsets;
        bool mInsetsDirty = true;
        bool mPendingInvalidate = false;
    public:
        LayoutParams(Context* c,const AttributeSet& attrs);
        LayoutParams(int width, int height);
        LayoutParams(const ViewGroup::MarginLayoutParams& source);
        LayoutParams(const ViewGroup::LayoutParams& source);
        LayoutParams(const LayoutParams& source);
        ~LayoutParams() override;
        bool viewNeedsUpdate()const;
        bool isViewInvalid()const;
        bool isItemRemoved()const;
        bool isItemChanged()const;
        //[[deprecated("getViewPosition is deprecated use getViewAdapterPosition PLS.")]]
        int getViewLayoutPosition()const;
        //[[deprecated("getViewAdapterPosition is deprecated use getBindingAdapterPosition PLS.")]]
        int getAbsoluteAdapterPosition()const;
        int getBindingAdapterPosition()const;
    };
public:/*public classes*/
    class CDROID_PUBLIC_API OnScrollListener:public EventSet{
    public:
        std::function<void(RecyclerView&,int)>onScrollStateChanged;//(RecyclerView& recyclerView, int newState){};
        std::function<void(RecyclerView&,int,int)>onScrolled;//(RecyclerView& recyclerView, int dx, int dy){};
    };
    typedef CallbackBase<void,ViewHolder&>RecyclerListener;// onViewRecycled(ViewHolder& holder);
    /* androidx OnAdapterChangeListener (:533-537) — single callback, so the
     * CallbackBase face (the viewtreeobserver.h single-callback convention):
     * callable, bool-testable, identity-comparable for add/remove. Fired from
     * setAdapterInternal when the adapter swaps. */
    typedef CallbackBase<void,Adapter*,Adapter*> OnAdapterChangeListener;
    struct CDROID_PUBLIC_API OnChildAttachStateChangeListener:public EventSet {
        std::function<void(View&)>onChildViewAttachedToWindow;
        std::function<void(View&)>onChildViewDetachedFromWindow;
    };
    typedef CallbackBase<int,int,int>ChildDrawingOrderCallback;
    typedef std::function<View*(Recycler&,int,int)>ViewCacheExtension;
    class CDROID_PUBLIC_API OnItemTouchListener:public EventSet{
    public:
        /* Plain callables; identity comparison (==) is EventSet's job. */
        std::function<bool(RecyclerView&,MotionEvent&)>onInterceptTouchEvent;//(RecyclerView& rv,MotionEvent& e);
        std::function<void(RecyclerView&,MotionEvent&)>onTouchEvent;//(RecyclerView& rv,MotionEvent& e);
        std::function<void(bool)>onRequestDisallowInterceptTouchEvent;//(bool disallowIntercept);
    };
    /*class ViewCacheExtension {
    public:
        virtual View* getViewForPositionAndType(Recycler& recycler, int position,int type)=0;
    };*/

private:/*private variables*/
    int mInterceptRequestLayoutDepth;
    int mEatenAccessibilityChangeFlags;
    AccessibilityManager* mAccessibilityManager;
    std::vector<OnChildAttachStateChangeListener>* mOnChildAttachStateListeners = nullptr;   // AOSP null-until-add (house rule: lazily allocated)
    int mLayoutOrScrollCounter = 0;
    int mDispatchScrollCounter = 0;
    EdgeEffectFactory* mEdgeEffectFactory;
    EdgeEffect* mLeftGlow, *mTopGlow, *mRightGlow, *mBottomGlow;    

    int mScrollState = SCROLL_STATE_IDLE;
    int mScrollPointerId = INVALID_POINTER;
    VelocityTracker* mVelocityTracker;
    int mInitialTouchX;
    int mInitialTouchY;
    int mLastTouchX;
    int mLastTouchY;
    int mTouchSlop;
    int mMinFlingVelocity;
    int mMaxFlingVelocity;
    OnFlingListener mOnFlingListener;
    float mPhysicalCoef;
    // This value is used when handling rotary encoder generic motion events.
    bool mIgnoreMotionEventTillDown;
    bool mPreserveFocusAfterLayout = true;
    bool mLastAutoMeasureSkippedDueToExact;
    bool mLowResRotaryEncoderFeature;
    bool mClipToPadding;
    /* Set at the first line of ~RecyclerView: the LayoutParams re-home
     * path must stop pushing into mAbandonedHolders from then on (the
     * sweep loops have run / the members are being destroyed). */
    bool mInDestruction = false;

    OnScrollListener mScrollListener;
    std::vector<OnScrollListener>* mScrollListeners = nullptr;   // AOSP null-until-add
    std::vector<OnAdapterChangeListener>* mOnAdapterChangeListeners = nullptr;   // AOSP null-until-add
    ItemAnimator::ItemAnimatorListener mItemAnimatorListener;
    ChildDrawingOrderCallback mChildDrawingOrderCallback;
    mutable NestedScrollingChildHelper* mScrollingChildHelper;
    ScrollFeedbackProvider* mScrollFeedbackProvider;
    int mMinMaxLayoutPositions[2];
    int mScrollOffset[2];
    int mScrollConsumed[2];
    int mNestedOffsets[2];
    int mScrollStepConsumed[2];
    int mReusableIntPair[2];
    int mLastAutoMeasureNonExactMeasuredWidth = 0;
    int mLastAutoMeasureNonExactMeasuredHeight = 0;
    
    /* Value-semantic adapter observer (the former RecyclerViewDataObserver
     * nested class, collapsed — phase-2 observer migration): wired per live
     * adapter by registerAdapterObserver() from setAdapterInternal. Copies
     * handed out are death-guarded by mObserverAlive, lowered first at
     * ~RecyclerView (the amended teardown rule: no unregister-forward — a
     * copy left in an app-owned adapter that outlives this view no-ops). */
    AdapterDataObserver mObserver;
    std::shared_ptr<bool> mObserverAlive = std::make_shared<bool>(true);
    Recycler* mRecycler;
    SavedState* mPendingSavedState;
    AdapterHelper* mAdapterHelper;
    ChildHelper* mChildHelper;
    ViewInfoStore* mViewInfoStore;
    /* Holders the recycler could not re-home (transient state / not
     * recyclable): upstream drops them and lets the ItemAnimator finish
     * path re-cycle them later, with GC as the backstop — the port must keep
     * them owned in the meantime. Entries leave on the next successful
     * recycleViewHolderInternal; ~RecyclerView frees the rest after the
     * item animator is gone. */
    std::vector<ViewHolder*> mAbandonedHolders;
    /* Parent-hung-shell protocol: LayoutParams::mOwnsViewHolder and
     * ViewHolder::mViewOwnedByParent are one ownership bit kept on both
     * sides of the view<->wrapper pair; they must only ever move together
     * through these helpers (a half-updated pair double-frees or orphans). */
    void hangWrapperOnView(ViewHolder& holder);
    void unhangWrapperFromView(ViewHolder& holder);
    /* Holders the pool refused (full): freed next frame via
     * drainOverflowHolders - never synchronously under the recycling call
     * stack, which still touches the holder after putRecycledView returns. */
    std::vector<ViewHolder*> mOverflowHolders;
    bool mOverflowDrainPosted = false;
    void drainOverflowHolders();
    /* Rows stripped by removeAllViewsInLayout: RETIRED, not recycled. The
     * app typically arms a delayed transition around that call (DeskClock's
     * doAddLap); the transition's captured values, its per-frame property
     * writes and the a11y tree keep referencing the rows for longer than any
     * grace period. Upstream drops them for GC (never reused either); the
     * no-GC equivalent is a TIME-BOUNDED keep-alive zone: rows parked more
     * than RETIREMENT_GRACE_MS ago are reclaimed at the next
     * removeAllViewsInLayout / by the dtor, so a long-lived RecyclerView
     * cannot accumulate one subtree per clear. */
    struct CDROID_PUBLIC_API RetiredRow {
        View* view;
        int64_t parkedAtMs;   // SystemClock::elapsedRealtime() at park time
    };
    static constexpr int64_t RETIREMENT_GRACE_MS = 10000;
    std::vector<RetiredRow> mRetiredViews;
    /* Owns every ItemHolderInfo produced by record{Pre,Post}LayoutInformation
     * during one layout pass (upstream leans on GC and aliases one info between
     * the change animation and process()'s DISAPPEARED branch). ViewInfoStore
     * and the animators only borrow; cleared at the head of the next
     * dispatchLayoutStep1 and destroyed with the RecyclerView. */
    std::vector<std::unique_ptr<ItemAnimator::ItemHolderInfo>> mItemHolderInfoArena;
    Runnable mItemAnimatorRunner;
    Runnable mUpdateChildViewsRunnable;
    void* /*ViewInfoStore_ProcessCallback*/ mViewInfoProcessCallback;
private:
    void initRecyclerView();
    void doItemAnimator();
    void doUpdateChildViews();
    void doAnimatorFinished(ViewHolder&holder);/*binding for ItemAnimatorRestoreListerner::onAnimationFinished*/
    void dispatchUpdate(void* /*AdapterHelper::UpdateOp*/ op);
    void initAutofill();
    void createLayoutManager(Context* context,const std::string& className,
            const AttributeSet* attrs,int defStyleAttr,int defStyleRes);
    std::string getFullClassName(Context* context,const std::string& className);
    void initChildrenHelper();
    void setAdapterInternal(Adapter* adapter, bool compatibleWithPrevious,bool removeAndRecycleViews);
    void addAnimatingView(ViewHolder& viewHolder);
    bool hasUpdatedView();
    float getSplineFlingDistance(int velocity);
    bool flingNoThresholdCheck(int velocityX, int velocityY);
    bool fling(int velocityX, int velocityY, int minFlingVelocity, int maxFlingVelocity);
    void startNestedScrollForType(int type);
    void nestedScrollByInternal(int x,int y,int horizontalAxis,int verticalAxis,MotionEvent* motionEvent,int type);
    bool shouldAbsorb(EdgeEffect* edgeEffect, int velocity, int size);
    int consumeFlingInStretch(int unconsumed, EdgeEffect* startGlow, EdgeEffect* endGlow,int size);
    void stopScrollersInternal();
    void pullGlows(MotionEvent* ev,
            float x,int horizontalAxis,float overscrollX,
            float y,int verticalAxis,float overscrollY);
    int releaseHorizontalGlow(int deltaX, float y);
    int releaseVerticalGlow(int deltaY, float x);
    void releaseGlows();

    bool isPreferredNextFocus(View* focused, View* next, int direction);
    void requestChildOnScreen(View* child,View* focused);
    void resetScroll();
    void cancelScroll();
    void onPointerUp(MotionEvent& e);
    void dispatchContentChangedIfNecessary();
    bool predictiveItemAnimationsEnabled();
    void processAdapterUpdatesAndSetAnimationFlags();
    void saveFocusInfo();
    void resetFocusInfo();
    View* findNextViewToFocus();
    void recoverFocusFromState();
    int getDeepestFocusedViewWithId(View* view);

    void dispatchLayoutStep1();
    void dispatchLayoutStep2();
    void dispatchLayoutStep3();

    void handleMissingPreInfoForChangeError(long key,ViewHolder* holder, ViewHolder* oldChangeViewHolder);
    void findMinMaxChildLayoutPositions(int*into);
    bool dispatchToOnItemTouchListeners(MotionEvent& e);
    bool findInterceptingOnItemTouchListener(MotionEvent& e);
    bool stopGlowAnimations(MotionEvent& e);
    bool didChildRangeChange(int minPositionPreLayout, int maxPositionPreLayout);
    void animateChange(ViewHolder& oldHolder,ViewHolder* newHolder,ItemAnimator::ItemHolderInfo& preInfo,
	     ItemAnimator::ItemHolderInfo& postInfo,bool oldHolderDisappearing, bool newHolderDisappearing);
    NestedScrollingChildHelper* getScrollingChildHelper()const;
    ScrollFeedbackProvider* getScrollFeedbackProvider();
protected:
    static constexpr int MAX_SCROLL_DURATION = 2000;
    Rect mTempRect;
    Rect mTempRect2;
    RectF mTempRectF;
    Adapter* mAdapter;
    /* Owned raw pointer (uniform owned-setter mode — see setLayoutManager);
     * deleted in the dtor / on replacement. */
    LayoutManager* mLayout = nullptr;
    RecyclerListener mRecyclerListener;
    /* Value copy of the listener currently intercepting the gesture
     * (EventSet copies share the mID identity, so == and dispatch behave
     * like the original). A raw pointer into mOnItemTouchListeners would
     * dangle on vector growth/shuffle mid-gesture. "No interceptor" is the
     * empty state of the callables themselves. */
    OnItemTouchListener mInterceptingOnItemTouchListener;
    std::vector<RecyclerListener>* mRecyclerListeners = nullptr;   // AOSP null-until-add
    std::vector<ItemDecoration*> mItemDecorations;
    std::vector<OnItemTouchListener>* mOnItemTouchListeners = nullptr;   // AOSP null-until-add
    bool mIsAttached;
    bool mHasFixedSize;
    bool mEnableFastScroller;
    bool mFirstLayoutComplete;
    bool mLayoutWasDefered;
    bool mLayoutSuppressed;
    // Focus-looping fix (androidx 1.4+). Upstream gates the family on
    // SDK_INT >= 26; CDROID's view core is aligned to android-36, so the
    // gate is open here. RUNTIME CAVEAT (do not blindly revert): entering
    // the focus path before the first layout completes re-enters
    // onLayoutChildrenInt from inside the window-activation focus request
    // and corrupts the heap (weardemos startup, rc=139) - upstream has no
    // first-layout guard because ViewRootImpl runs focus search after the
    // first traversal, while CDROID's cdwindow activation calls
    // addFocusables earlier. requestFocus's canRunFocusEnter therefore adds
    // a documented mFirstLayoutComplete deviation.
    static constexpr bool FOCUS_LOOPING_FIX_SUPPORTED = true;
    bool mIsExpectingEnterFocusRequest = false;
    bool mIsFocusLeaving = false;
    bool mHasFocusEnterFailed = false;
    Runnable mClearIsExpectingEnterFocusRequest;
    bool mAdapterUpdateDuringMeasure;
    bool mDataSetHasChangedAfterLayout = false;
    bool mDispatchItemsChangedEvent = false;
 // For use in item animations
    bool mItemsAddedOrRemoved = false;
    bool mItemsChanged = false;
    bool mPostedAnimatorRunner = false;
    // This value is used when handling rotary encoder generic motion events.
    float mScaledHorizontalScrollFactor;
    float mScaledVerticalScrollFactor;

    ItemAnimator* mItemAnimator;
    ViewFlinger* mViewFlinger;
    GapWorker* mGapWorker;
    /*GapWorker::LayoutPrefetchRegistryImpl*/void* mPrefetchRegistry;
    State* mState;
    // Refcounted: the ctor-created delegate is owned (freed with the last
    // ref); the setter's raw-pointer variant stays borrowed (AOSP contract).
    std::shared_ptr<RecyclerViewAccessibilityDelegate> mAccessibilityDelegate;
    std::vector<ViewHolder*>* mPendingAccessibilityImportanceChange = nullptr;   // AOSP null-until-use

    void initAdapterManager();
    Parcelable* onSaveInstanceState()override;
    void onRestoreInstanceState(Parcelable& state)override;
    void dispatchSaveInstanceState(SparseArray<Parcelable*>& container)override;
    void dispatchRestoreInstanceState(SparseArray<Parcelable*>& container)override;
    bool removeAnimatingView(View* view);
    void consumePendingUpdateOperations();
    int consumeFlingInHorizontalStretch(int unconsumedX);
    int consumeFlingInVerticalStretch(int unconsumedY);
    bool scrollByInternal(int x, int y,int horizontlAxis,int verticalAxis, MotionEvent* ev,int type);
    void startInterceptRequestLayout();
    void stopInterceptRequestLayout(bool performLayoutChildren);
    void considerReleasingGlowsOnScroll(int dx, int dy);
    void absorbGlows(int velocityX, int velocityY);
    void ensureLeftGlow();
    void ensureRightGlow();
    void ensureTopGlow();
    void ensureBottomGlow();
    void invalidateGlows();

    bool onRequestFocusInDescendants(int direction, Rect* previouslyFocusedRect)override;
    void onAttachedToWindow()override;
    void onDetachedFromWindow()override;

    void assertInLayoutOrScroll(const std::string& message);
    void assertNotInLayoutOrScroll(const std::string& message);

    void onMeasure(int widthSpec, int heightSpec)override;
    void defaultOnMeasure(int widthSpec, int heightSpec);
    void onSizeChanged(int w, int h, int oldw, int oldh)override;
    void onEnterLayoutOrScroll();
    void onExitLayoutOrScroll();
    void onExitLayoutOrScroll(bool enableChangeEvents);
    bool isAccessibilityEnabled();
    bool shouldDeferAccessibilityEvent(AccessibilityEvent& event);
    void postAnimationRunner();
    void dispatchLayout();
    void fillRemainingScrollValues(State& state);

    void recordAnimationInfoIfBouncedHiddenView(ViewHolder* viewHolder,ItemAnimator::ItemHolderInfo* animationInfo);
    void removeDetachedView(View* child, bool animate)override;
    long getChangedHolderKey(ViewHolder& holder);
    void animateAppearance(ViewHolder& itemHolder,ItemAnimator::ItemHolderInfo* preLayoutInfo,ItemAnimator::ItemHolderInfo& postLayoutInfo);
    void animateDisappearance(ViewHolder& holder,ItemAnimator::ItemHolderInfo& preLayoutInfo,ItemAnimator::ItemHolderInfo* postLayoutInfo);
    void onLayout(bool changed, int l, int t, int w, int h)override;
    void markItemDecorInsetsDirty();

    bool checkLayoutParams(const ViewGroup::LayoutParams* p)const override;
    LayoutParams* generateDefaultLayoutParams()const override;
    LayoutParams* generateLayoutParams(const ViewGroup::LayoutParams* p)const override;

    void saveOldPositions();
    void clearOldPositions();
    void offsetPositionRecordsForMove(int from, int to);
    void offsetPositionRecordsForInsert(int positionStart, int itemCount);
    void offsetPositionRecordsForRemove(int positionStart, int itemCount,bool applyToPreLayout);
    void viewRangeUpdate(int positionStart, int itemCount, void* payload);
    bool canReuseUpdatedViewHolder(ViewHolder& viewHolder);
    void processDataSetCompletelyChanged(bool dispatchItemsChanged);
    /* Adapter-data hooks (the former RecyclerViewDataObserver overrides, now
     * plain methods reached through the value observer's lambdas — phase-2
     * observer migration, mirrors AdapterView::onAdapterDataChanged). */
    void onAdapterDataChanged();
    void onAdapterItemRangeChanged(int positionStart, int itemCount, void* payload);
    void onAdapterItemRangeInserted(int positionStart, int itemCount);
    void onAdapterItemRangeRemoved(int positionStart, int itemCount);
    void onAdapterItemRangeMoved(int fromPosition, int toPosition, int itemCount);
    void onAdapterStateRestorationPolicyChanged();
    void triggerUpdateProcessor();
    /* Wire the value observer onto a live adapter (reset identity, arm the
     * death-guarded lambdas, register); the unregister side lives in
     * setAdapterInternal where the old adapter is provably alive. */
    void registerAdapterObserver(Adapter* adapter);
    void markKnownViewsInvalid();

    ViewHolder* findViewHolderForPosition(int position, bool checkNewPosition)const;
    Rect getItemDecorInsetsForChild(View* child);
    void scrollStep(int dx, int dy,int* consumed);
    void dispatchOnScrolled(int hresult, int vresult);
    void dispatchOnScrollStateChanged(int state);

    void repositionShadowingViews();
    static RecyclerView*findNestedRecyclerView(View* view);
    static void clearNestedRecyclerViewIfNotNested(ViewHolder& holder);
    int64_t getNanoTime();
    void dispatchChildDetached(View* child);
    void dispatchChildAttached(View* child);
    bool setChildImportantForAccessibilityInternal(ViewHolder* viewHolder,int importantForAccessibility);
    void dispatchPendingImportantForAccessibilityChanges();
    int getAdapterPositionInRecyclerView(const ViewHolder* viewHolder)const;
    void initFastScroller(StateListDrawable* verticalThumbDrawable, Drawable* verticalTrackDrawable,
             StateListDrawable* horizontalThumbDrawable, Drawable* horizontalTrackDrawable);
    int getChildDrawingOrder(int childCount, int i)override;
public:
    RecyclerView(Context*ctx);   // AOSP RecyclerView(Context)
    RecyclerView(Context* context,const AttributeSet* attrs);
    RecyclerView(Context* context,const AttributeSet* attrs,int defStyleAttr);
    ~RecyclerView()override;
    RecyclerViewAccessibilityDelegate* getCompatAccessibilityDelegate();
    void setAccessibilityDelegate(RecyclerViewAccessibilityDelegate* accessibilityDelegate);
    void setHasFixedSize(bool hasFixedSize);
    bool hasFixedSize()const;
    void setClipToPadding(bool clipToPadding)override;
    bool getClipToPadding()const override;
    void setScrollingTouchSlop(int slopConstant);
    void swapAdapter(Adapter* adapter, bool removeAndRecycleExistingViews);
    void setAdapter(Adapter* adapter);
    Adapter* getAdapter();
    // AOSP deskclock's first-lap clear strips the rows this way; without the
    // override the raw ViewGroup path erased them unrecycled (lap-hammer P3:
    // 12 holders / 2 cycles, whole row trees definite-lost). Routes through
    // the recycler instead — the no-GC translation of androidx's behavior.
    void removeAllViewsInLayout()override;
    void removeAndRecycleViews();
    void setRecyclerListener(const RecyclerListener& listener);
    void addRecyclerListener(const RecyclerListener& listener);
    void removeRecyclerListener(const RecyclerListener& listener);

    int getBaseline()override;
    void addOnChildAttachStateChangeListener(const OnChildAttachStateChangeListener& listener);
    void removeOnChildAttachStateChangeListener(const OnChildAttachStateChangeListener& listener);
    void clearOnChildAttachStateChangeListeners();
    /* Takes ownership (the RecyclerView owns and deletes the manager in
     * its destructor / on replacement — the original owned mode; raw pointer
     * keeps the whole setLayoutManager family uniform with the rest of the
     * widget's owning setters). */
    void setLayoutManager(LayoutManager*layout);
    LayoutManager* getLayoutManager()const;
    void setOnFlingListener(const OnFlingListener& onFlingListener);
    OnFlingListener getOnFlingListener();
    RecycledViewPool& getRecycledViewPool();
    void setRecycledViewPool(RecycledViewPool* pool);
    void setViewCacheExtension(const ViewCacheExtension& extension);
    void setItemViewCacheSize(int size);
    int getScrollState()const;
    void setScrollState(int state);
    // Ownership seam: unregister WITHOUT deleting (self-detach path and
    // self-registering helpers whose `this` the RV must never free).
    void detachItemDecoration(ItemDecoration* decor);
    void addItemDecoration(ItemDecoration* decor, int index);
    void addItemDecoration(ItemDecoration* decor);
    ItemDecoration* getItemDecorationAt(int index);
    int getItemDecorationCount()const;
    void removeItemDecorationAt(int index);
    void removeItemDecoration(ItemDecoration* decor);
    void setChildDrawingOrderCallback(ChildDrawingOrderCallback childDrawingOrderCallback);
    void setOnScrollListener(const OnScrollListener& listener);
    void addOnScrollListener(const OnScrollListener& listener);
    void removeOnScrollListener(const OnScrollListener& listener);
    // androidx :1490-1512 — adapter-swap notifications; do NOT swap adapters from the
    // callback (infinite recursion, the upstream doc warning).
    void addOnAdapterChangeListener(const OnAdapterChangeListener& listener);
    void removeOnAdapterChangeListener(const OnAdapterChangeListener& listener);
    void clearOnAdapterChangeListeners();
    // androidx :2874-2881 — LayoutTransition is refused outright (item animations are
    // ItemAnimator's job); only null passes through to the superclass. A REAL override:
    // the port's ViewGroup::setLayoutTransition is virtual, like upstream (:5678).
    void setLayoutTransition(LayoutTransition* transition) override;
    void clearOnScrollListeners();
    void scrollToPosition(int position);
    void jumpToPositionForSmoothScroller(int position);
    void smoothScrollToPosition(int position);
    void scrollTo(int x, int y)override;
    void scrollBy(int x, int y)override;
    void nestedScrollBy(int x, int y);
    bool dispatchKeyEvent(KeyEvent&)override;
    int computeHorizontalScrollOffset()override;
    int computeHorizontalScrollExtent()override;
    int computeHorizontalScrollRange()override;
    int computeVerticalScrollOffset()override;
    int computeVerticalScrollExtent()override;
    int computeVerticalScrollRange()override;
    void suppressLayout(bool suppress);
    bool isLayoutSuppressed()const;
    void smoothScrollBy(int dx,int dy);
    void smoothScrollBy(int dx,int dy,const Interpolator* interpolator);
    void smoothScrollBy(int dx,int dy,const Interpolator* interpolator,int duration);
    void smoothScrollBy(int dx,int dy,const Interpolator* interpolator,int duration,bool withtNestedScrolling);
    bool fling(int velocityX, int velocityY);
    void stopScroll();
    int getMinFlingVelocity()const;
    int getMaxFlingVelocity()const;
    void setEdgeEffectFactory(EdgeEffectFactory* edgeEffectFactory);
    EdgeEffectFactory* getEdgeEffectFactory();
    View* focusSearch(View* focused, int direction)override;
    void requestChildFocus(View* child, View* focused)override;
    bool requestChildRectangleOnScreen(View* child, Rect& rect, bool immediate)override;
    void addFocusables(std::vector<View*>& views, int direction, int focusableMode)override;
    // Keep the one-argument/convenience requestFocus overloads visible: the
    // override below would otherwise hide them (viewpager2 calls the 1-arg form).
    using View::requestFocus;
    bool requestFocus(int direction, Rect* previouslyFocusedRect)override;
    bool isAttachedToWindow()const override;

    void addOnItemTouchListener(const OnItemTouchListener& listener);
    void removeOnItemTouchListener(const OnItemTouchListener& listener);

    bool onInterceptTouchEvent(MotionEvent& e)override;
    void requestDisallowInterceptTouchEvent(bool disallowIntercept)override;
    bool onTouchEvent(MotionEvent& e)override;
    bool onGenericMotionEvent(MotionEvent& event)override;
    /* Ownership transfer for a temporary detach: ends animations and detaches
     * the listener exactly like setItemAnimator(nullptr) would, but RETURNS
     * the previous animator instead of freeing it - ownership moves to the
     * caller (hand it back later via setItemAnimator, which takes ownership
     * again). ViewPager2's transformer dance needs this seam: saving the raw
     * pointer and then nulling let the takeover swap-free delete it. */
    ItemAnimator* detachItemAnimator();
    void setItemAnimator(ItemAnimator* animator);
    ItemAnimator* getItemAnimator();
    bool isComputingLayout()const;
    void sendAccessibilityEventUnchecked(AccessibilityEvent& event)override;
    bool dispatchPopulateAccessibilityEvent(AccessibilityEvent& event)override;
    void requestLayout()override;
    void draw(Canvas& c)override;
    void onDraw(Canvas& c)override;
    float getOverscrollStretchOffsetY();
    float getOverscrollStretchOffsetX();
    LayoutParams* generateLayoutParams(const AttributeSet& attrs)const override;
    bool isAnimating()const;
    void invalidateItemDecorations();
    bool getPreserveFocusAfterLayout()const;
    void setPreserveFocusAfterLayout(bool preserveFocusAfterLayout);
    ViewHolder* getChildViewHolder(View* child);
    View* findContainingItemView(View* view);
    ViewHolder* findContainingViewHolder(View* view);
    static ViewHolder* getChildViewHolderInt(View* child);
    int getChildPosition(View* child)const;
    int getChildAdapterPosition(View* child)const;
    int getChildLayoutPosition(View* child)const;
    long getChildItemId(View* child)const;
    ViewHolder* findViewHolderForPosition(int position)const;
    ViewHolder* findViewHolderForLayoutPosition(int position)const;
    ViewHolder* findViewHolderForAdapterPosition(int position)const;
    ViewHolder* findViewHolderForItemId(long id)const;
    View* findChildViewUnder(float x, float y)const;
    bool drawChild(Canvas& canvas, View* child, int64_t drawingTime)override;
    void offsetChildrenVertical(int dy);
    void onChildAttachedToWindow(View* child);
    void onChildDetachedFromWindow(View* child);
    void offsetChildrenHorizontal(int dx);
    void getDecoratedBoundsWithMargins(View*view,Rect& outBounds)const;
    static void getDecoratedBoundsWithMarginsInt(View* view, Rect& outBounds);
    void onScrolled(int dx,int dy);
    void onScrollStateChanged(int state);
    bool hasPendingAdapterUpdates()const;

    //override of NestedScrollingChild 
    void setNestedScrollingEnabled(bool enabled);
    bool isNestedScrollingEnabled()const;
    bool startNestedScroll(int axes);
    bool startNestedScroll(int axes, int type);
    void stopNestedScroll();
    void stopNestedScroll(int type);
    bool hasNestedScrollingParent()const;
    bool hasNestedScrollingParent(int type)const;
    bool dispatchNestedScroll(int dxConsumed, int dyConsumed, int dxUnconsumed,int dyUnconsumed, int offsetInWindow[2])override;
    bool dispatchNestedScroll(int dxConsumed, int dyConsumed, int dxUnconsumed,int dyUnconsumed, int offsetInWindow[2], int type);
    bool dispatchNestedScroll(int dxConsumed, int dyConsumed, int dxUnconsumed,int dyUnconsumed, int offsetInWindow[2], int type,int consumed[2]);
    bool dispatchNestedPreScroll(int dx, int dy, int consumed[2], int offsetInWindow[2])override;
    bool dispatchNestedPreScroll(int dx, int dy, int consumed[2], int offsetInWindow[2],int type);
    bool dispatchNestedFling(float velocityX, float velocityY, bool consumed)override;
    bool dispatchNestedPreFling(float velocityX, float velocityY)override;
};

class CDROID_PUBLIC_API RecyclerView::ViewFlinger{
private:
    friend RecyclerView;
    int mLastFlingX;
    int mLastFlingY;
    bool mEatRunOnAnimationRequest=false;
    bool mReSchedulePostAnimationCallback = false;
    OverScroller* mOverScroller;
    const Interpolator* mInterpolator;
    RecyclerView* mRV;
    Runnable mRunnable;
    int computeScrollDuration(int dx, int dy);
    void internalPostOnAnimation();
public:
    ViewFlinger(RecyclerView*v);
    ~ViewFlinger();
    void run();
    void disableRunOnAnimationRequests();
    //void enableRunOnAnimationRequests();
    void postOnAnimation();
    void fling(int velocityX, int velocityY);
    void smoothScrollBy(int dx, int dy, int duration,const Interpolator* interpolator);
    void stop();
};

class CDROID_PUBLIC_API RecyclerView::Adapter{
public:
    enum StateRestorationPolicy {
        /**
         * Adapter is ready to restore State immediately, RecyclerView will provide the state
         * to the LayoutManager in the next layout pass.
         */
        ALLOW,
        /**
         * Adapter is ready to restore State when it has more than 0 items. RecyclerView will
         * provide the state to the LayoutManager as soon as the Adapter has 1 or more items.
         */
        PREVENT_WHEN_EMPTY,
        /**
         * RecyclerView will not restore the state for the Adapter until a call to
         * {@link #setStateRestorationPolicy(StateRestorationPolicy)} is made with either
         * {@link #ALLOW} or {@link #PREVENT_WHEN_EMPTY}.
         */
        PREVENT
    };
private:
    AdapterDataObservable* mObservable;
    bool mHasStableIds;
    StateRestorationPolicy mStateRestorationPolicy = StateRestorationPolicy::ALLOW;
public:
    Adapter();
    virtual ~Adapter();
    virtual ViewHolder*onCreateViewHolder(ViewGroup* parent, int viewType)=0;
    virtual void onBindViewHolder(ViewHolder& holder, int position)=0;
    void onBindViewHolder(ViewHolder& holder, int position,std::vector<void*>& payloads);
    int findRelativeAdapterPositionIn(Adapter&,const ViewHolder&,int localPosition)const;
    ViewHolder*createViewHolder(ViewGroup* parent, int viewType);
    void bindViewHolder(ViewHolder& holder, int position);
    virtual int getItemViewType(int position);
    void setHasStableIds(bool hasStableIds);
    virtual long getItemId(int position);
    virtual int getItemCount()=0;
    virtual bool hasStableIds()const;
    virtual void onViewRecycled(ViewHolder& holder);
    virtual bool onFailedToRecycleView(ViewHolder& holder);
    virtual void onViewAttachedToWindow(ViewHolder& holder);
    virtual void onViewDetachedFromWindow(ViewHolder& holder);
    bool hasObservers()const;
    /* Value-semantic registration (phase-2 observer migration, mirrors
     * widget/adapter.h): the caller keeps its own copy; unregister matches by
     * EventSet identity. Legacy pointer call sites fail to compile — a pointer
     * never binds to the const& (the deliberate loud failure for the old
     * self-registering multiple-inheritance adapters). */
    void registerAdapterDataObserver(const AdapterDataObserver& observer);
    void unregisterAdapterDataObserver(const AdapterDataObserver& observer);
    virtual void onAttachedToRecyclerView(RecyclerView& recyclerView);
    virtual void onDetachedFromRecyclerView(RecyclerView& recyclerView);
    virtual void notifyDataSetChanged()final;
    virtual void notifyItemChanged(int position)final;
    virtual void notifyItemChanged(int position,void* payload)final;
    virtual void notifyItemRangeChanged(int positionStart, int itemCount)final;
    virtual void notifyItemRangeChanged(int positionStart, int itemCount,void* payload)final;
    virtual void notifyItemInserted(int position)final;
    virtual void notifyItemMoved(int fromPosition, int toPosition)final;
    virtual void notifyItemRangeInserted(int positionStart, int itemCount)final;
    virtual void notifyItemRemoved(int position)final;
    virtual void notifyItemRangeRemoved(int positionStart, int itemCount)final;
    void setStateRestorationPolicy(StateRestorationPolicy);
    StateRestorationPolicy getStateRestorationPolicy()const;
    bool canRestoreState();
};

class CDROID_PUBLIC_API RecyclerView::ItemDecoration{
public:
    // Ownership protocol: while registered, the decoration is owned by its
    // RecyclerView (the RV frees it in its own dtor). Destructing it early
    // (external delete) self-detaches from the owner, so both "delete it
    // yourself" and "let the RV reclaim it" are safe. A registered decoration
    // must NOT be deleted by the RV path AND the owner simultaneously: the RV
    // dtor moves the list out before deleting, which makes the self-detach a
    // no-op there.
    virtual ~ItemDecoration(){
        if(mOwnerRV){
            mOwnerRV->detachItemDecoration(this);
        }
    }
    virtual void onDraw(Canvas& c,RecyclerView& parent,State& state);
    virtual void onDrawOver(Canvas& c,RecyclerView& parent,State& state);
    virtual void getItemOffsets(Rect& outRect, View& view,RecyclerView& parent, State& state);
private:
    RecyclerView* mOwnerRV = nullptr;
    friend class RecyclerView;
};

class CDROID_PUBLIC_API RecyclerView::LayoutManager{
private:
    friend GapWorker;
    friend RecyclerView;
    friend ViewInfoStore;
    friend RecyclerViewAccessibilityDelegate;
    bool mMeasurementCacheEnabled = true;
    bool mItemPrefetchEnabled = true;
    int mWidthMode, mHeightMode;
    int mWidth, mHeight;
    ViewBoundsCheck::Callback mHorizontalBoundCheckCallback;
    ViewBoundsCheck::Callback mVerticalBoundCheckCallback;
private:
    void addViewInt(View* child, int index, bool disappearing);
    void detachViewInternal(int index,View* view);
    void scrapOrRecycleView(Recycler& recycler, int index, View* view);
    static bool isMeasurementUpToDate(int childSize, int spec, int dimension);
    void getChildRectangleOnScreenScrollAmount(View& child,const Rect& rect,int out[2]);
    bool isFocusedChildVisibleAfterScrolling(RecyclerView& parent, int dx, int dy);
    void onSmoothScrollerStopped(SmoothScroller* smoothScroller);
protected:
    ChildHelper* mChildHelper;
    RecyclerView* mRecyclerView;
    ViewBoundsCheck* mHorizontalBoundCheck;
    ViewBoundsCheck* mVerticalBoundCheck;
    SmoothScroller* mSmoothScroller;
    /* Scroller that finished (stop() ran) but is still owned by us: freed on
     * the next startSmoothScroll swap or in ~LayoutManager — never inside
     * SmoothScroller::stop(), which keeps touching members after the stop
     * callback returns. */
    SmoothScroller* mRetiredSmoothScroller = nullptr;
    bool mRequestedSimpleAnimations = false;
    bool mIsAttachedToWindow = false;
    bool mAutoMeasure = false;
    bool mPrefetchMaxObservedInInitialPrefetch;
    int mPrefetchMaxCountObserved;
protected:
    void setRecyclerView(RecyclerView* recyclerView);
    void setMeasureSpecs(int wSpec, int hSpec);
    void setMeasuredDimensionFromChildren(int widthSpec, int heightSpec);
    void dispatchAttachedToWindow(RecyclerView& view);
    void dispatchDetachedFromWindow(RecyclerView& view, Recycler& recycler);
    void removeAndRecycleScrapInt(Recycler& recycler);
    bool shouldReMeasureChild(View* child, int widthSpec, int heightSpec,const LayoutParams* lp);
    bool shouldMeasureChild(View* child, int widthSpec, int heightSpec,const LayoutParams* lp);
    void stopSmoothScroller();
    virtual void onInitializeAccessibilityNodeInfo(AccessibilityNodeInfo& info);
    virtual void onInitializeAccessibilityNodeInfoForItem(View* host, AccessibilityNodeInfo& info);
    virtual bool performAccessibilityAction(int action, Bundle* args);
    virtual bool performAccessibilityActionForItem(View& view, int action,Bundle* args);
    void setExactMeasureSpecsFrom(RecyclerView* recyclerView);
    virtual bool shouldMeasureTwice();
    bool hasFlexibleChildInBothOrientations();
public:
    class CDROID_PUBLIC_API LayoutPrefetchRegistry{
    public:
        virtual void addPosition(int layoutPosition, int pixelDistance)=0;
    };
    struct CDROID_PUBLIC_API Properties {
        /** @attr ref androidx.recyclerview.R.styleable#RecyclerView_android_orientation */
        int orientation;
        /** @attr ref androidx.recyclerview.R.styleable#RecyclerView_spanCount */
        int spanCount;
        /** @attr ref androidx.recyclerview.R.styleable#RecyclerView_reverseLayout */
        bool reverseLayout;
        /** @attr ref androidx.recyclerview.R.styleable#RecyclerView_stackFromEnd */
        bool stackFromEnd;
    };
public:
    LayoutManager();
    virtual ~LayoutManager();
    virtual void setMeasuredDimension(Rect& childrenBounds, int wSpec, int hSpec);
    void requestLayout();
    void assertInLayoutOrScroll(const std::string& message);
    static int chooseSize(int spec, int desired, int min);
    virtual void assertNotInLayoutOrScroll(const std::string& message);
    void setAutoMeasureEnabled(bool enabled);
    virtual bool isAutoMeasureEnabled()const;
    virtual bool supportsPredictiveItemAnimations();
    void setItemPrefetchEnabled(bool enabled);
    bool isItemPrefetchEnabled();
    virtual void collectAdjacentPrefetchPositions(int dx, int dy, State& state, LayoutPrefetchRegistry& layoutPrefetchRegistry);
    virtual void collectInitialPrefetchPositions(int adapterItemCount, LayoutPrefetchRegistry& layoutPrefetchRegistry);
    bool isAttachedToWindow();
    void postOnAnimation(Runnable& action);
    bool removeCallbacks(Runnable& action);
    virtual void onAttachedToWindow(RecyclerView& view);
    virtual void onDetachedFromWindow(RecyclerView& view);
    virtual void onDetachedFromWindow(RecyclerView& view, Recycler& recycler);
    bool getClipToPadding();
    virtual void onLayoutChildren(Recycler& recycler, State& state);
    virtual void onLayoutCompleted(State& state);
    virtual LayoutParams* generateDefaultLayoutParams()const=0;
    virtual bool checkLayoutParams(const LayoutParams* lp)const;
    virtual LayoutParams* generateLayoutParams(const ViewGroup::LayoutParams& lp)const;
    virtual LayoutParams* generateLayoutParams(Context* c,const AttributeSet* attrs)const;
    virtual int scrollHorizontallyBy(int dx, Recycler& recycler, State& state);
    virtual int scrollVerticallyBy(int dy, Recycler& recycler, State& state);
    virtual bool canScrollHorizontally()const;
    virtual bool canScrollVertically()const;
    virtual void scrollToPosition(int position);
    virtual void smoothScrollToPosition(RecyclerView& recyclerView, State& state,int position);
    virtual bool computeScrollVectorForPosition(int targetPosition,PointF&scrollVector);
    void startSmoothScroll(SmoothScroller* smoothScroller);
    bool isSmoothScrolling() const;
    int getLayoutDirection() const;
    virtual bool isLayoutReversed()const;
    void endAnimation(View* view);
    void addDisappearingView(View* child);
    void addDisappearingView(View* child, int index);
    void addView(View* child);
    void addView(View* child, int index);
    void removeView(View* child);
    void removeViewAt(int index);
    void removeAllViews();
    int getBaseline();
    int getPosition(View* view);
    int getItemViewType(View* view);
    virtual View* findContainingItemView(View* view);
    virtual View* findViewByPosition(int position);
    void detachView(View* child);
    void detachViewAt(int index);
    void attachView(View* child, int index, RecyclerView::LayoutParams* lp);
    void attachView(View* child, int index);
    void attachView(View* child);
    void removeDetachedView(View* child);
    void moveView(int fromIndex, int toIndex);
    void detachAndScrapView(View* child, Recycler& recycler);
    void detachAndScrapViewAt(int index,Recycler& recycler);
    void removeAndRecycleView(View* child, Recycler& recycler);
    void removeAndRecycleViewAt(int index,Recycler& recycler);
    int getChildCount()const;
    View* getChildAt(int index);
    int getWidthMode()const;
    int getHeightMode()const;
    int getWidth()const;
    int getHeight()const;
    int getPaddingLeft();
    int getPaddingTop();
    int getPaddingRight();
    int getPaddingBottom();
    int getPaddingStart();
    int getPaddingEnd();
    bool isFocused()const;
    bool hasFocus()const;
    View* getFocusedChild();
    int getItemCount();
    virtual void offsetChildrenHorizontal(int dx);
    virtual void offsetChildrenVertical(int dy);
    void ignoreView(View* view);
    void stopIgnoringView(View* view);
    void detachAndScrapAttachedViews(Recycler& recycler);
    virtual void measureChild(View* child, int widthUsed, int heightUsed);
    bool isMeasurementCacheEnabled()const;
    void setMeasurementCacheEnabled(bool measurementCacheEnabled);
    virtual void measureChildWithMargins(View* child, int widthUsed, int heightUsed);
    static int getChildMeasureSpec(int parentSize, int padding, int childDimension,bool canScroll);
    static int getChildMeasureSpec(int parentSize, int parentMode, int padding,int childDimension, bool canScroll);
    int getDecoratedMeasuredWidth(View* child);
    int getDecoratedMeasuredHeight(View* child);
    void layoutDecorated(View* child, int left, int top, int width, int height);
    void layoutDecoratedWithMargins(View* child, int left, int top, int width,int height);
    void getTransformedBoundingBox(View* child, bool includeDecorInsets,Rect& out);
    void getDecoratedBoundsWithMargins(View* view,Rect& outBounds) const;
    int getDecoratedLeft(View* child) const;
    int getDecoratedTop(View* child) const;
    int getDecoratedRight(View* child) const;
    int getDecoratedBottom(View* child) const;
    void calculateItemDecorationsForChild(View* child,Rect& outRect);
    int getTopDecorationHeight(View* child) const;
    int getBottomDecorationHeight(View* child) const;
    int getLeftDecorationWidth(View* child) const;
    int getRightDecorationWidth(View* child) const;
    virtual View* onFocusSearchFailed(View* focused, int direction,Recycler& recycler,State& state);
    /** Called when the RecyclerView gains focus from outside, giving the LayoutManager a
     chance to request focus on the correct child for the direction focus is entering. */
    virtual View* onFocusEnter(int direction, Recycler& recycler, State& state);
    virtual View* onInterceptFocusSearch(View* focused, int direction);
    virtual bool requestChildRectangleOnScreen(RecyclerView& parent,View& child,const Rect& rect, bool immediate);
    virtual bool requestChildRectangleOnScreen(RecyclerView& parent,View& child,const Rect& rect, bool immediate,bool focusedChildVisible);
    bool isViewPartiallyVisible(View* child, bool completelyVisible,bool acceptEndPointInclusion);
    virtual bool onRequestChildFocus(RecyclerView& parent, View& child,View* focused);
    virtual bool onRequestChildFocus(RecyclerView& parent, State& state,View& child, View* focused);
    virtual void onAdapterChanged(Adapter* oldAdapter, Adapter* newAdapter);
    virtual bool onAddFocusables(RecyclerView& recyclerView,std::vector<View*>& views, int direction, int focusableMode);
    virtual void onItemsChanged(RecyclerView& recyclerView);
    virtual void onItemsAdded(RecyclerView& recyclerView, int positionStart,int itemCount);
    virtual void onItemsRemoved(RecyclerView& recyclerView, int positionStart,int itemCount);
    virtual void onItemsUpdated(RecyclerView& recyclerView, int positionStart,int itemCount);
    virtual void onItemsUpdated(RecyclerView& recyclerView, int positionStart,int itemCount,void* payload);
    virtual void onItemsMoved(RecyclerView& recyclerView, int from, int to,int itemCount);
    virtual int computeHorizontalScrollExtent(State& state);
    virtual int computeHorizontalScrollOffset(State& state);
    virtual int computeHorizontalScrollRange(State& state);
    virtual int computeVerticalScrollExtent(State& state);
    virtual int computeVerticalScrollOffset(State& state);
    virtual int computeVerticalScrollRange(State& state);
    virtual void onMeasure(Recycler& recycler, State& state, int widthSpec,int heightSpec);
    virtual bool prepareForDrop(View* view,View* target, int x, int y);
    void setMeasuredDimension(int widthSize, int heightSize);
    int getMinimumWidth();
    int getMinimumHeight();
    virtual Parcelable* onSaveInstanceState();
    virtual void onRestoreInstanceState(Parcelable& state);
    virtual void onScrollStateChanged(int state);
    void removeAndRecycleAllViews(Recycler& recycler);
    virtual void onInitializeAccessibilityNodeInfo(Recycler& recycler,State& state, AccessibilityNodeInfo& info);
    virtual void onInitializeAccessibilityEvent(AccessibilityEvent& event);
    virtual void onInitializeAccessibilityEvent(Recycler& recycler, State& state,AccessibilityEvent& event);
    virtual void onInitializeAccessibilityNodeInfoForItem(Recycler& recycler,State& state, View* host, AccessibilityNodeInfo& info);
    void requestSimpleAnimationsInNextLayout();
    int getSelectionModeForAccessibility(Recycler& recycler,State& state);
    virtual int getRowCountForAccessibility(Recycler& recycler, State& state);
    virtual int getColumnCountForAccessibility(Recycler& recycler,State& state);
    bool isLayoutHierarchical(Recycler& recycler,State& state);
    virtual bool performAccessibilityAction(Recycler& recycler, State& state,int action, Bundle* args);
    virtual bool performAccessibilityActionForItem(Recycler& recycler,State& state, View& view, int action, Bundle* args);
    static Properties getProperties(Context* context,const AttributeSet* attrs,int defStyleAttr, int defStyleRes);
};

class CDROID_PUBLIC_API RecyclerView::EdgeEffectFactory {
public:
    friend RecyclerView;
    static constexpr int DIRECTION_LEFT = 0;
    static constexpr int DIRECTION_TOP = 1;
    static constexpr int DIRECTION_RIGHT = 2;
    static constexpr int DIRECTION_BOTTOM = 3;
protected:
    virtual EdgeEffect* createEdgeEffect(RecyclerView& view,int direction);
};

class CDROID_PUBLIC_API RecyclerView::RecycledViewPool{
private:
    friend RecyclerView::Recycler;
protected:
    class CDROID_PUBLIC_API ScrapData {
    public:
        std::vector<ViewHolder*> mScrapHeap;
        int mMaxScrap = DEFAULT_MAX_SCRAP;
        int64_t mCreateRunningAverageNs = 0;
        int64_t mBindRunningAverageNs = 0;
    };
    SparseArray<ScrapData*> mScrap;
    int mAttachCountForClearing = 0;
    std::set<Adapter*> mAttachedAdaptersForPoolingContainer;

    int size()const;
    int64_t runningAverage(int64_t oldAverage, int64_t newValue);
    void factorInCreateTime(int viewType, int64_t createTimeNs);
    void factorInBindTime(int viewType, int64_t bindTimeNs);
    bool willCreateInTime(int viewType, int64_t approxCurrentNs, int64_t deadlineNs);
    bool willBindInTime(int viewType, int64_t approxCurrentNs, int64_t deadlineNs);
    void attach();
    void detach();
    void onAdapterChanged(Adapter* oldAdapter, Adapter* newAdapter,bool compatibleWithPrevious);
    ScrapData* getScrapDataForType(int viewType);
    void attachForPoolingContainer(Adapter*adapter);
    void detachForPoolingContainer(Adapter*adapter, bool isBeingReplaced);
    /* Pool-overflow destination: set by the owning Recycler; receives holders
     * the pool cannot take so they are freed a frame later, never under the
     * recycling call stack that still uses them. */
    std::function<void(ViewHolder*)> mOverflowSink;
public:
    // AOSP default, restored 2026-09-29: the leak families that forced the
    // temporary =32 (changed-scrap harvest 383ce84f2, removeAllViewsInLayout
    // recycling 0fb96039c, abandoned-holder adoption) are closed and the
    // deskclock baseline is 256B. Pool overflow still DELETEs the holder
    // (the no-GC translation of "drop it"); if the transition-clone-holds-
    // views UAF ever resurfaces, the fix belongs at that delete site, not
    // here.
    static constexpr int DEFAULT_MAX_SCRAP = 5;
    RecycledViewPool();
    virtual ~RecycledViewPool();
    void clear();
    void setMaxRecycledViews(int viewType, int max);
    int getRecycledViewCount(int viewType);
    ViewHolder* getRecycledView(int viewType);
    void putRecycledView(ViewHolder* scrap);
};

class CDROID_PUBLIC_API RecyclerView::Recycler{
private:
    friend GapWorker;
    friend RecyclerView;
    RecyclerView*mRV;
    static constexpr int DEFAULT_CACHE_SIZE = 2;
    int mRequestedCacheMax = DEFAULT_CACHE_SIZE;
    RecyclerView::ViewCacheExtension mViewCacheExtension;

    bool tryBindViewHolderByDeadline(ViewHolder& holder, int offsetPosition,
            int position, int64_t deadlineNs);
    void attachAccessibilityDelegateOnBind(ViewHolder& holder);
    void invalidateDisplayListInt(ViewHolder& holder);
    void invalidateDisplayListInt(ViewGroup& viewGroup, bool invalidateThis);
protected:
    int mViewCacheMax = DEFAULT_CACHE_SIZE;
    std::vector<ViewHolder*> mAttachedScrap;
    /* Java: mUnmodifiableAttachedScrap = Collections.unmodifiableList(
     * mAttachedScrap) — a read-only view. The const-reference member is the
     * C++ counterpart: bound at construction, never rebindable, callers can
     * only read through it. (Reference member: Recycler is non-copyable by
     * design — one instance per RecyclerView.) */
    const std::vector<ViewHolder*>& mUnmodifiableAttachedScrap = mAttachedScrap;
    std::vector<ViewHolder*>* mChangedScrap;
    std::vector<ViewHolder*> mCachedViews;
    RecycledViewPool* mRecyclerPool;
    /* True for the lazily self-created pool (ours to free), false for one
     * injected via setRecycledViewPool - the caller keeps owning it, which
     * is what makes sharing a pool across RecyclerViews safe. */
    bool mRecyclerPoolOwned = false;
    void updateViewCacheSize();
    bool validateViewHolderForOffsetPosition(ViewHolder* holder);
    View* getViewForPosition(int position, bool dryRun);
    ViewHolder* tryGetViewHolderForPositionByDeadline(int position, bool dryRun, int64_t deadlineNs);
    void recycleViewInternal(View* view);
    void recycleAndClearCachedViews();
    void recycleCachedViewAt(int cachedViewIndex);
    void recycleViewHolderInternal(ViewHolder& holder);
    void addViewHolderToRecycledViewPool(ViewHolder& holder, bool dispatchRecycled);
    void quickRecycleScrapView(View* view);
    void scrapView(View* view);
    void unscrapView(ViewHolder& holder);
    int getScrapCount()const;
    View* getScrapViewAt(int index)const;
    void clearScrap();
    ViewHolder* getChangedScrapViewForPosition(int position)const;
    ViewHolder* getScrapOrHiddenOrCachedHolderForPosition(int position, bool dryRun);
    ViewHolder* getScrapOrCachedViewForId(long id, int type, bool dryRun);
    void dispatchViewRecycled(ViewHolder& holder);
    void onAdapterChanged(Adapter* oldAdapter, Adapter* newAdapter, bool compatibleWithPrevious);
    void offsetPositionRecordsForMove(int from, int to);
    void offsetPositionRecordsForInsert(int insertedAt, int count);
    void offsetPositionRecordsForRemove(int removedFrom, int count, bool applyToPreLayout);
    void setViewCacheExtension(const ViewCacheExtension& extension);
    void setRecycledViewPool(RecycledViewPool* pool);
    RecycledViewPool& getRecycledViewPool();
    void viewRangeUpdate(int positionStart, int itemCount);
    void markKnownViewsInvalid();
    void clearOldPositions();
    void markItemDecorInsetsDirty();

    void maybeSendPoolingContainerAttach();
    void poolingContainerDetach(Adapter*adapter);
    void poolingContainerDetach(Adapter*adapter, bool isBeingReplaced);
    void onAttachedToWindow();
    void onDetachedFromWindow();
public:
    Recycler(RecyclerView*rv);
    virtual ~Recycler();
    void clear();
    void setViewCacheSize(int viewCount);
    const std::vector<ViewHolder*>& getScrapList() const;
    void bindViewToPosition(View* view, int position);
    int convertPreLayoutPositionToPostLayout(int position);
    View* getViewForPosition(int position);
    void recycleView(View* view);
};

class CDROID_PUBLIC_API RecyclerView::ViewHolder{
private:
    friend ChildHelper;
    friend GapWorker;
    friend RecyclerView;
    friend RecyclerView::ItemAnimator;
    friend class RecyclerView::RecycledViewPool;  // pops clear mInRecycler
    friend class RecyclerView::LayoutParams;  // ~LayoutParams re-homes a hung shell
    int mFlags;
    int mIsRecyclableCount = 0;
    int mWasImportantForAccessibilityBeforeHidden=View::IMPORTANT_FOR_ACCESSIBILITY_AUTO;
    bool mInChangeScrap = false;
    Recycler* mScrapContainer = nullptr;
    static std::vector<void*> FULLUPDATE_PAYLOADS;

    void createPayloadsIfNeeded();
    void onEnteredHiddenState(RecyclerView& parent);
    void onLeftHiddenState(RecyclerView& parent);
    bool shouldBeKeptAsChild()const;
    bool doesTransientStatePreventRecycling();
protected:
    static constexpr int FLAG_BOUND = 1 << 0;
    static constexpr int FLAG_UPDATE = ItemAnimator::FLAG_CHANGED;/*1 << 1*/;
    static constexpr int FLAG_INVALID = ItemAnimator::FLAG_INVALIDATED;/*1 << 2;*/
    static constexpr int FLAG_REMOVED = ItemAnimator::FLAG_REMOVED;/*1 << 3;*/
    static constexpr int FLAG_NOT_RECYCLABLE = 1 << 4;
    static constexpr int FLAG_RETURNED_FROM_SCRAP = 1 << 5;
    static constexpr int FLAG_IGNORE = 1 << 7;
    static constexpr int FLAG_TMP_DETACHED = 1 << 8;
    static constexpr int FLAG_ADAPTER_POSITION_UNKNOWN = 1 << 9;
    static constexpr int FLAG_ADAPTER_FULLUPDATE = 1 << 10;
    static constexpr int FLAG_MOVED = ItemAnimator::FLAG_MOVED;/*1 << 11*/
    static constexpr int FLAG_APPEARED_IN_PRE_LAYOUT = ItemAnimator::FLAG_APPEARED_IN_PRE_LAYOUT;/*1 << 12;*/
    static constexpr int PENDING_ACCESSIBILITY_STATE_NOT_SET = -1;
    static constexpr int FLAG_BOUNCED_FROM_HIDDEN_LIST = 1 << 13;
    static constexpr int FLAG_SET_A11Y_ITEM_DELEGATE = 1 << 14;
protected:
    int mPosition = NO_POSITION;
    int mOldPosition = NO_POSITION;
    long mItemId = NO_ID;
    int mItemViewType = INVALID_TYPE;
    int mPreLayoutPosition = NO_POSITION;
    int mPendingAccessibilityState = PENDING_ACCESSIBILITY_STATE_NOT_SET;
    ViewHolder* mShadowedHolder;
    ViewHolder* mShadowingHolder;
    RecyclerView* mNestedRecyclerView;
    RecyclerView* mOwnerRecyclerView;
    std::vector<void*> mPayloads;
    std::vector<void*>* mUnmodifiedPayloads;
    RecyclerView::Adapter* mBindingAdapter;
    /* No-GC reentrancy guard: true while the holder sits in a recycler
     * container (mCachedViews / pool / mAbandonedHolders / overflow zone).
     * Upstream survives double-recycle on GC reference semantics; the port
     * would double-insert and (pool full) delete-then-use. */
    bool mInRecycler = false;
    /* Mirror of LayoutParams::mOwnsViewHolder: the wrapper is hung on its
     * view's LayoutParams and will be freed from ~LayoutParams, while the
     * itemView itself is owned (and destroyed) by whoever holds it attached
     * - ~ViewHolder must not delete it in that case. */
    bool mViewOwnedByParent = false;
public:
    View*itemView;
public:
    ViewHolder(View* itemView);
    virtual ~ViewHolder();
    void flagRemovedAndOffsetPosition(int newPosition, int offset, bool applyToPreLayout);
    void offsetPosition(int offset, bool applyToPreLayout);
    void clearOldPosition();
    void saveOldPosition();
    bool isScrap()const;
    void unScrap();
    bool wasReturnedFromScrap()const;
    void clearReturnedFromScrapFlag();
    void clearTmpDetachFlag();
    void stopIgnoring();
    void setScrapContainer(Recycler* recycler, bool isChangeScrap);
    bool needsUpdate()const;
    bool isBound()const;
    bool hasAnyOfTheFlags(int flags)const;
    bool isTmpDetached()const;
    bool isAttachedToTransitionOverlay()const;
    bool isAdapterPositionUnknown()const;
    void setFlags(int flags, int mask);
    void addFlags(int flags);
    void addChangePayload(void* payload);
    void clearPayload();
    std::vector<void*>* getUnmodifiedPayloads();
    void resetInternal();
    bool isUpdated()const;
    /**
     * @see #getLayoutPosition()
     * @see #getBindingAdapterPosition()
     * @see #getAbsoluteAdapterPosition()
     * @deprecated This method is deprecated because its meaning is ambiguous due to the async
     * handling of adapter updates. You should use {@link #getLayoutPosition()},
     * {@link #getBindingAdapterPosition()} or {@link #getAbsoluteAdapterPosition()}
     * depending on your use case.
     */
    //[[deprecated("use getLayoutPosition,getBindingAdapterPosition,getAbsoluteAdapterPosition")]]
    //int getPosition() const;
    int getLayoutPosition() const;
    /**
     * @return {@link #getBindingAdapterPosition()}
     * @deprecated This method is confusing when adapters nest other adapters.
     * If you are calling this in the context of an Adapter, you probably want to call
     * {@link #getBindingAdapterPosition()} or if you want the position as {@link RecyclerView}
     * sees it, you should call {@link #getAbsoluteAdapterPosition()}.
     */
    //[[deprecated("use getBindingAdapterPosition or getAbsoluteAdapterPosition")]]
    //int getAdapterPosition();
    int getBindingAdapterPosition()const;
    int getAbsoluteAdapterPosition()const;
    RecyclerView::Adapter*getBindingAdapter()const;
    int getOldPosition()const;
    long getItemId()const;
    int getItemViewType()const;
    std::string toString()const;
    void setIsRecyclable(bool recyclable);
    bool shouldIgnore()const;
    bool isInvalid()const;
    bool isRecyclable()const;
    bool isRemoved()const;
};

class CDROID_PUBLIC_API RecyclerView::SmoothScroller{
public:
    class Action;
    friend RecyclerView;
private:
    int mTargetPosition = RecyclerView::NO_POSITION;
    RecyclerView* mRecyclerView;
    RecyclerView::LayoutManager* mLayoutManager;
    bool mPendingInitialRun;
    bool mRunning;
    bool mStarted;
    View* mTargetView;
    Action* mRecyclingAction;
private:
    void onAnimation(int dx, int dy);
protected:
    void start(RecyclerView* recyclerView, RecyclerView::LayoutManager* layoutManager);
    void stop();
    void onChildAttachedToWindow(View* child);
    void normalize(PointF& scrollVector);
    virtual void onStart()=0;
    virtual void onStop()=0;
    virtual void onSeekTargetStep(int dx,int dy,State& state,Action& action)=0;
    virtual void onTargetFound(View* targetView,State& state,Action& action)=0;
public:
    SmoothScroller();
    virtual ~SmoothScroller();
    void setTargetPosition(int targetPosition);
    bool computeScrollVectorForPosition(int targetPosition,PointF&scrollVector);
    RecyclerView::LayoutManager* getLayoutManager();
    bool isPendingInitialRun() const;
    bool isRunning() const;
    int getTargetPosition() const;
    int getChildPosition(View* view)const;
    int getChildCount() const;
    View* findViewByPosition(int position)const;
    void instantScrollToPosition(int position);
};

class CDROID_PUBLIC_API RecyclerView::SmoothScroller::Action{
public:
    static constexpr int UNDEFINED_DURATION = RecyclerView::UNDEFINED_DURATION;
    friend RecyclerView::SmoothScroller;
private:
    int mDx;
    int mDy;
    int mDuration;
    int mJumpToPosition = NO_POSITION;//RecyclerView::NO_POSITION;
    const Interpolator* mInterpolator;
    bool mChanged = false;
    int mConsecutiveUpdates = 0;
    void validate();
protected:
    bool hasJumpTarget()const;
    void runIfNecessary(RecyclerView& recyclerView);
public:
    Action(int dx,int dy);
    Action(int dx, int dy, int duration);
    Action(int dx, int dy, int duration,Interpolator* interpolator);
    void jumpTo(int targetPosition);
    int getDx()const;
    void setDx(int dx);
    int getDy()const;
    void setDy(int dy);
    int getDuration()const;
    void setDuration(int duration);
    const Interpolator* getInterpolator()const;
    void setInterpolator(const Interpolator* interpolator);
    void update(int dx,int dy,int duration,const Interpolator* interpolator);
};

/* Phase-2 observer migration: the observable owns its observers BY VALUE
 * (EventSet identity) — the former Observable<T> template had exactly this
 * one user in the tree and is retired with it. Dispatch snapshots the list
 * and reverse-marches it (AOSP Observable.notifyCallbacks); the snapshot
 * also removes the old reverse-.at(i) re-entrancy hazard, where a
 * lower-index unregister during a callback could shrink the vector under
 * the cursor and throw. */
class CDROID_PUBLIC_API RecyclerView::AdapterDataObservable{
private:
    // Upstream holds Java references (stable addresses, GC-kept through
    // mid-notify unregister). The no-GC translation: heap slots via unique_ptr
    // (stable across erase) + a retirement graveyard so unregistering the
    // currently-dispatching observer cannot free it under its own functor.
    // Snapshots then cost N*8 raw pointers, not N*248B value copies.
    std::vector<std::unique_ptr<AdapterDataObserver>> mObservers;
    std::vector<std::unique_ptr<AdapterDataObserver>> mRetiredObservers;
    // Nested-notify guard: an observer callback may synchronously notify
    // again; sweeping graves at each notify ENTRY would free observers an
    // outer snapshot still holds (AOSP leans on GC there). Gate the sweep to
    // the OUTERMOST notify's exit instead.
    int mNotifyDepth = 0;
    struct CDROID_PUBLIC_API NotifyScope {
        AdapterDataObservable& host;
        explicit NotifyScope(AdapterDataObservable& h) : host(h) { ++host.mNotifyDepth; }
        ~NotifyScope() { if (--host.mNotifyDepth == 0) host.mRetiredObservers.clear(); }
    };
public:
    bool hasObservers()const;
    void registerObserver(const AdapterDataObserver& observer);
    void unregisterObserver(const AdapterDataObserver& observer);
    void notifyChanged();
    void notifyStateRestorationPolicyChanged();
    void notifyItemRangeChanged(int positionStart, int itemCount);
    void notifyItemRangeChanged(int positionStart, int itemCount,void* payload);
    void notifyItemRangeInserted(int positionStart, int itemCount);
    void notifyItemRangeRemoved(int positionStart, int itemCount);
    void notifyItemMoved(int fromPosition, int toPosition);
};

class CDROID_PUBLIC_API RecyclerView::SavedState:public AbsSavedState{
protected:
    Parcelable*mLayoutState;
    friend RecyclerView;
public:
    SavedState(Parcel&in);
    SavedState(Parcelable*superState);
    void writeToParcel(Parcel&dest,int flags)override;
    void copyFrom(SavedState&other);
};

class CDROID_PUBLIC_API RecyclerView::State{
protected:
    friend GapWorker;
    friend RecyclerView;
    static constexpr int STEP_START = 1;
    static constexpr int STEP_LAYOUT = 1 << 1;
    static constexpr int STEP_ANIMATIONS = 1 << 2;
    int mPreviousLayoutItemCount = 0;
    int mDeletedInvisibleItemCountSincePreviousLayout = 0;
    int mLayoutStep = STEP_START;
    int mItemCount = 0;
    bool mStructureChanged = false;
    bool mInPreLayout = false;
    bool mTrackOldChangeHolders = false;
    bool mIsMeasuring = false;
    bool mRunSimpleAnimations = false;
    bool mRunPredictiveAnimations = false;
    long mFocusedItemId;
    int mFocusedItemPosition;
    int mFocusedSubChildId;
    int mRemainingScrollHorizontal;
    int mRemainingScrollVertical;    
    int mTargetPosition = RecyclerView::NO_POSITION;
private:
    SparseArray<void*> mData;
protected:
    void assertLayoutStep(int accepted);
    //State& reset();
    void prepareForNestedPrefetch(Adapter* adapter);
public:
    bool isMeasuring()const;
    bool isPreLayout()const;
    bool willRunPredictiveAnimations()const;
    bool willRunSimpleAnimations()const;
    void remove(int resourceId);
    void* get(int resourceId)const;
    void put(int resourceId, void* data);
    int getTargetScrollPosition()const;
    bool hasTargetScrollPosition()const;
    bool didStructureChange()const;
    int getItemCount()const;
    int getRemainingScrollHorizontal()const;
    int getRemainingScrollVertical()const;
};

}/*endof namespace*/

/* One-line LayoutManager registration, colocated with the manager's own .cc —
 * app-defined managers register where they live, not inside RecyclerView.
 * Upstream reflects the 4-arg ctor (Context, AttributeSet, defStyleAttr,
 * defStyleRes); the key is the androidx full name getFullClassName() builds
 * ('.'-relative and bare names resolve there, as before). Rides the SAME
 * ClassLoader registry as the widget and Behavior families (core/classloader.h). */
#define REGISTER_LAYOUTMANAGER(Class, key)                                              \
    static const bool cdroid_lm_##__COUNTER__ = [](){                                  \
        cdroid::ClassLoader<cdroid::RecyclerView::LayoutManager,                       \
                cdroid::Context*, const cdroid::AttributeSet*, int, int>::instance()   \
            .registerFunction(key,                                                     \
                [](cdroid::Context* c, const cdroid::AttributeSet* a, int da, int dr)  \
                        -> cdroid::RecyclerView::LayoutManager* {                       \
                    return new Class(c, a, da, dr); });                                 \
        return true; }()

#endif/*__RECYCLER_VIEW_H__*/
