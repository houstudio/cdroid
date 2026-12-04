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
#ifndef __CDROID_GROUPVIEW_H__
#define __CDROID_GROUPVIEW_H__
#include <core/cdroidefs.h>

#include <view/view.h>
#include <view/viewgroupoverlay.h>
#include <animation/animations.h>
#include <widget/scroller.h>

namespace cdroid {

class CDROID_PUBLIC_API ViewGroup : public View {
private:
    static constexpr int FLAG_CLIP_CHILDREN   = 0x01;
    static constexpr int FLAG_CLIP_TO_PADDING = 0x02;
    static constexpr int FLAG_INVALIDATE_REQUIRED= 0x4;
    static constexpr int FLAG_RUN_ANIMATION   = 0x8;
    static constexpr int FLAG_ANIMATION_DONE  = 0x10;
    static constexpr int FLAG_PADDING_NOT_NULL= 0x20;
    // android-36 ViewGroup.java:457 — set by overrideFrameRate's fan-out,
    // cleared by setRequestedFrameRate; addView hands a propagated rate to
    // late-arriving children while it is set.
    static constexpr int FLAG_PROPAGATED_FRAME_RATE = 0x40000000;

    static constexpr int FLAG_ANIMATION_CACHE = 0x40;
    static constexpr int FLAG_OPTIMIZE_INVALIDATE  = 0x80;
    static constexpr int FLAG_CLEAR_TRANSFORMATION = 0x100;
    static constexpr int FLAG_NOTIFY_ANIMATION_LISTENER = 0x200;
    static constexpr int FLAG_USE_CHILD_DRAWING_ORDER   = 0x400;
    static constexpr int FLAG_SUPPORT_STATIC_TRANSFORMATIONS = 0x800;

    static constexpr int FLAG_ADD_STATES_FROM_CHILDREN  = 0x2000;
    static constexpr int FLAG_ALWAYS_DRAWN_WITH_CACHE   = 0x4000;
    static constexpr int FLAG_CHILDREN_DRAWN_WITH_CACHE = 0x8000;
    static constexpr int FLAG_NOTIFY_CHILDREN_ON_DRAWABLE_STATE_CHANGE = 0x10000;

    static constexpr int FLAG_MASK_FOCUSABILITY  = 0x60000;
    static constexpr int FLAG_SPLIT_MOTION_EVENTS= 0x200000;
    static constexpr int FLAG_PREVENT_DISPATCH_ATTACHED_TO_WINDOW =0x400000;
    static constexpr int FLAG_LAYOUT_MODE_WAS_EXPLICITLY_SET      =0x800000;
    static constexpr int FLAG_IS_TRANSITION_GROUP    = 0x1000000;
    static constexpr int FLAG_IS_TRANSITION_GROUP_SET= 0x2000000;
    static constexpr int FLAG_TOUCHSCREEN_BLOCKS_FOCUS= 0x4000000;
    static constexpr int FLAG_START_ACTION_MODE_FOR_CHILD_IS_TYPED = 0x8000000;
    static constexpr int FLAG_START_ACTION_MODE_FOR_CHILD_IS_NOT_TYPED = 0x10000000;
    static constexpr int FLAG_SHOW_CONTEXT_MENU_WITH_COORDS = 0x20000000;

    static constexpr int LAYOUT_MODE_UNDEFINED   = -1;
    static constexpr int ARRAY_INITIAL_CAPACITY = 12;
    static constexpr int ARRAY_CAPACITY_INCREMENT = 12;
protected:
    static constexpr int CLIP_TO_PADDING_MASK = FLAG_CLIP_TO_PADDING | FLAG_PADDING_NOT_NULL;
    static constexpr int FLAG_DISALLOW_INTERCEPT = 0x80000;
    class ViewLocationHolder;
    class ChildListForAccessibility;
public:
    static constexpr int FOCUS_BEFORE_DESCENDANTS= 0x20000;
    static constexpr int FOCUS_AFTER_DESCENDANTS = 0x40000;
    static constexpr int FOCUS_BLOCK_DESCENDANTS = 0x60000;
    
    static constexpr int PERSISTENT_NO_CACHE = 0x0;
    /*Used to indicate that the animation drawing cache should be kept in memory.*/
    static constexpr int PERSISTENT_ANIMATION_CACHE = 0x1;
    /*Used to indicate that the scrolling drawing cache should be kept in memory.*/
    static constexpr int PERSISTENT_SCROLLING_CACHE = 0x2;
    static constexpr int PERSISTENT_ALL_CACHES      = 0x03;
    static constexpr int LAYOUT_MODE_CLIP_BOUNDS = 0;
    static constexpr int LAYOUT_MODE_OPTICAL_BOUNDS = 1;
    static constexpr int LAYOUT_MODE_DEFAULT = LAYOUT_MODE_CLIP_BOUNDS;
public:
    using LayoutParams =cdroid::LayoutParams;
    using MarginLayoutParams=cdroid::MarginLayoutParams;
    // AOSP ViewGroup.requestSendAccessibilityEvent is public (ViewParent
    // surface) — ExploreByTouchHelper and other non-child callers rely on it.
    virtual bool requestSendAccessibilityEvent(View* child, AccessibilityEvent& event);
    typedef struct{
        std::function<void(View&/*parent*/,View* /*child*/)>onChildViewAdded;
        std::function<void(View&/*parent*/,View* /*child*/)>onChildViewRemoved;
    }OnHierarchyChangeListener;
    DECLARE_UIEVENT(void,OnAnimationFinished);
private:
    friend class View;
    friend class UIEventSource;
    int mLayoutMode;
    int mNestedScrollAxes;
    int mLastTouchDownX,mLastTouchDownY;
    int mLastTouchDownIndex=-1;
    int64_t mLastTouchDownTime;
    View* mFocused;
    View* mDefaultFocus;
    View* mFocusedInCluster;
    /** 36 ViewGroup.java:3442-3450 - mFocusedInCluster-first recursion. */
    bool restoreFocusInClusterInternal(int direction);
    class LayoutTransition*mTransition;
    void sweepDisappearingChildren();
    // AOSP nullable ArrayLists — lazily allocated, null gates are AOSP semantics.
    std::vector<View*>* mTransitioningViews = nullptr;
    std::vector<View*>* mVisibilityChangingChildren = nullptr;
    std::vector<View*>* mTransientViews = nullptr;
    std::vector<int>* mTransientIndices = nullptr;
    int mChildCountWithTransientState;
    int mChildUnhandledKeyListeners;
    bool mSuppressLayout;   // NOT packed: touched outside view/ (2 sites)
    // Packed bools (uint8_t bitfield group — 4 bits of one byte); initGroup()
    // zeroes all four, so no C++14 bitfield NSDMI is needed.
    uint8_t mLayoutCalledWhileSuppressed : 1;
    uint8_t mIsInterestedInDrag : 1;
    uint8_t mHoveredSelf : 1;
    uint8_t mTooltipHoveredSelf : 1;
    bool mPointerCapture = false;   // NOT packed: touched outside view/. Java zero-default (window-level state: root's copy is authoritative)
    // Current frontmost child that can accept drag and lies under the drag location.
    // Used only to generate ENTER/EXIT events for pre-Nougat aps.
    View* mCurrentDragChild;
    DragEvent*mCurrentDragStartEvent;
    // AOSP holds both as null-until-set references (ViewGroup.java:162/216);
    // plain function aggregates, lazily allocated. mLayoutTransitionListener
    // (below) stays eager — AOSP news it at its field initializer (:7253).
    std::unique_ptr<Animation::AnimationListener> mAnimationListener;
    LayoutTransition::TransitionListener mLayoutTransitionListener;
    class LayoutAnimationController* mLayoutAnimationController;
    class TouchTarget* mFirstTouchTarget;
    class HoverTarget* mFirstHoverTarget;
    View* mTooltipHoverTarget = nullptr;
    Transformation* mChildTransformation;
    void initGroup();
    void initFromAttributes(Context*,const AttributeSet*);
    void setBooleanFlag(int flag, bool value);
    bool hasBooleanFlag(int flag)const;
    bool hasChildWithZ()const;
    static void drawRect(Canvas& canvas,int x1, int y1, int x2, int y2);
    static void fillRect(Canvas& canvas,int x1, int y1, int x2, int y2);
    static void drawCorner(Canvas& c,int x1, int y1, int dx, int dy, int lw);
    static void drawRectCorners(Canvas& canvas, int x1, int y1, int x2, int y2,int lineLength, int lineWidth);

    int getAndVerifyPreorderedIndex(int childrenCount, int i, bool customOrder);
    static View*getAndVerifyPreorderedView(const std::vector<View*>&,const std::vector<View*>&, int childIndex);
    TouchTarget* getTouchTarget(View* child)const;
    TouchTarget* addTouchTarget(View* child, int pointerIdBits);
    View*findChildWithAccessibilityFocus();
    void resetTouchState();
    static bool resetCancelNextUpFlag(View* view);
    void clearTouchTargets();
    void clearCachedLayoutMode();

    static bool canViewReceivePointerEvents(View& child);
    static MotionEvent* obtainMotionEventNoHistoryOrSelf(MotionEvent* event);
    void cancelAndClearTouchTargets(MotionEvent*);
    void removePointersFromTouchTargets(int pointerIdBits);
    void cancelTouchTarget(View* view);
    void exitTooltipHoverTargets();
    void exitHoverTargets();
    void cancelHoverTarget(View*view);
    bool dispatchTransformedTouchEvent(MotionEvent& event, bool cancel,
            View* child, int desiredPointerIdBits);
    bool dispatchTransformedGenericPointerEvent(MotionEvent& event, View* child);
    bool dispatchTooltipHoverEvent(MotionEvent& event, View* child);
    void setTouchscreenBlocksFocusNoRefocus(bool touchscreenBlocksFocus);
public:
    /* AOSP ViewRootImpl.handlePointerCaptureChanged (:6483) - package-private
     * there; public here because the port's Window IS the root group (no
     * separate ViewRootImpl) and must drive it on window focus loss. */
    void handlePointerCaptureChanged(bool hasCapture);
protected:


    void touchAccessibilityNodeProviderIfNeeded(View* child);
    void addInArray(View* child, int index);
    bool removeViewInternal(View* view);
    void removeViewInternal(int index, View* view);
    void removeViewsInternal(int start, int count);
    void removeFromArray(int index);
    void removeFromArray(int start, int count);

    void bindLayoutAnimation(View* child);
    void notifyAnimationListener();
    void addViewInner(View* child, int index,ViewGroup::LayoutParams* params,bool preventRequestLayout);
    void addDisappearingView(View* v);
    bool updateLocalSystemUiVisibility(int localValue, int localChanges)override;
    PointerIcon* dispatchResolvePointerIcon(MotionEvent& event, int pointerIndex,View* child);

protected:
    int mGroupFlags;
    int mPersistentDrawingCache;
    std::vector<View*> mChildren;
    // Removed-but-animating-out lot; entries are back-linked from View::mDisappearingHost.
    std::vector<View*>* mDisappearingChildren = nullptr;
    // AOSP nullable HashSet — lazily allocated at drag start, freed in ~ViewGroup.
    std::set<View*>* mChildrenInterestedInDrag = nullptr;
    View* mAccessibilityFocusedHost;
    AccessibilityNodeInfo* mAccessibilityFocusedVirtualView;
    /* Root-view damage accumulator, null until first write (Window::initWindow
     * materializes it — a window IS its tree's root; the producers do too).
     * AOSP ViewGroup holds no per-group Region: damage rides to
     * ViewRootImpl.mDirty, and its own mInvalidateRegion (ViewGroup.java:177)
     * is a lazy null RectF. */
    Cairo::RefPtr<Cairo::Region>mInvalidRgn;
    Transformation*mInvalidationTransformation;
    int64_t time_lastframe;
    std::unique_ptr<OnHierarchyChangeListener> mOnHierarchyChangeListener;
    bool getChildVisibleRect(View*child,Rect&r,Point*offset,bool forceParentCheck);
    virtual bool canAnimate()const;
    void setDefaultFocus(View* child);
    View*getDeepestFocusedChild();
    void clearDefaultFocus(View* child);
    bool hasDefaultFocus()const override;
    void handleFocusGainInternal(int direction, Rect* previouslyFocusedRect)override;
    bool hasFocusable(bool allowAutoFocus, bool dispatchExplicit)const override;
    bool hasFocusableChild(bool dispatchExplicit)const;
    MotionEvent* getTransformedMotionEvent(MotionEvent& event, View* child)const;
    View*findFrontmostDroppableChildAt(float x, float y, Point* outLocalPoint);
    bool notifyChildOfDragStart(View* child);
    bool dispatchDragEnterExitInPreN(DragEvent& event)override;
    void dispatchAttachedToWindow(AttachInfo* info, int visibility)override;
    void dispatchScreenStateChanged(int screenState)override;
    void dispatchMovedToDisplay(Display& display, Configuration& config)override;
    bool dispatchPopulateAccessibilityEventInternal(AccessibilityEvent& event)override;
    void dispatchWindowVisibilityChanged(int visibility)override;
    bool dispatchVisibilityAggregated(bool isVisible)override;
    void dispatchConfigurationChanged(Configuration& newConfig)override;
    void dispatchWindowSystemUiVisiblityChanged(int visible)override;
    void dispatchSystemUiVisibilityChanged(int visibility)override;

    void resetSubtreeAccessibilityStateChanged()override;
    int getNumChildrenForAccessibility() const;
    void dispatchDetachedFromWindow()override;
    void dispatchCancelPendingInputEvents()override;
    void internalSetPadding(int left, int top, int width, int height)override;

    void dispatchSaveInstanceState(SparseArray<Parcelable*>& container)override;
    void dispatchFreezeSelfOnly(SparseArray<Parcelable*>& container);
    void dispatchRestoreInstanceState(SparseArray<Parcelable*>& container)override;
    void dispatchThawSelfOnly(SparseArray<Parcelable*>& container);

    bool dispatchGenericPointerEvent(MotionEvent&event)override;
    bool dispatchGenericFocusedEvent(MotionEvent&event)override;
    bool dispatchTooltipHoverEvent(MotionEvent& event)override;
    virtual bool onRequestFocusInDescendants(int direction,Rect* previouslyFocusedRect);
    virtual bool requestChildRectangleOnScreen(View* child,Rect& rectangle, bool immediate);
    /* android-37.1 ViewParent.java:377 default method: the source-bearing
     * face delegates onto the legacy virtual (the walk calls this one so
     * overriding parents observe the source). */
    virtual bool requestChildRectangleOnScreen(View* child,Rect& rectangle,
            bool immediate, int source);
    virtual ActionMode* startActionModeForChild(View* child, const ActionMode::Callback& callback);
    virtual ActionMode* startActionModeForChild(View* child, const ActionMode::Callback& callback, int type);
    virtual bool onRequestSendAccessibilityEvent(View* child, AccessibilityEvent& event);
    virtual bool onRequestSendAccessibilityEventInternal(View* child, AccessibilityEvent& event);
    virtual void notifySubtreeAccessibilityStateChanged(View* child, View* source, int changeType);
    void notifySubtreeAccessibilityStateChangedIfNeeded()override;
    bool performKeyboardGroupNavigation(int direction);

    bool isAlwaysDrawnWithCacheEnabled()const;
    void setAlwaysDrawnWithCacheEnabled(bool always);
    bool isChildrenDrawnWithCacheEnabled()const;
    void setChildrenDrawnWithCacheEnabled(bool enabled);
    bool isChildrenDrawingOrderEnabled()const;
    void setChildrenDrawingOrderEnabled(bool enabled);
public:
    /* android-36 ViewGroup.java:9528-9588 (@FlaggedApi
     * FLAG_TOOLKIT_VIEWGROUP_SET_REQUESTED_FRAME_RATE_API): the override
     * clears the propagation flag; propagateRequestedFrameRate drives
     * overrideFrameRate down the subtree (respecting children that set
     * their own rate unless forceOverride). */
    void setRequestedFrameRate(float frameRate) override;
    void propagateRequestedFrameRate(float frameRate, bool forceOverride);
protected:
    void overrideFrameRate(float frameRate, bool forceOverride) override;
    void setLayoutMode(int layoutMode,bool explicity);

    void attachViewToParent(View* child, int index, LayoutParams* params);
    void dispatchViewAdded(View* child);
    void dispatchViewRemoved(View* child);
    virtual void removeDetachedView(View* child, bool animate);
    void detachViewFromParent(int index);
    void detachViewsFromParent(int start, int count);
    void detachViewFromParent(View* child);
    void detachAllViewsFromParent();
    void clearFocusedInCluster(View* child);
    void clearFocusedInCluster();
    void invalidateInheritedLayoutMode(int layoutModeOfRoot)override;

    virtual LayoutParams* generateLayoutParams(const LayoutParams* p)const;
    virtual LayoutParams* generateDefaultLayoutParams()const;
    virtual bool checkLayoutParams(const LayoutParams* p)const;

    virtual void onSetLayoutParams(View* child,const LayoutParams* layoutParams);
    bool hasUnhandledKeyListener()const override;
    void incrementChildUnhandledKeyListeners();
    void decrementChildUnhandledKeyListeners();
    View* dispatchUnhandledKeyEvent(KeyEvent& evt)override;
    
    virtual void measureChildren(int widthMeasureSpec, int heightMeasureSpec);
    virtual void measureChild(View* child, int parentWidthMeasureSpec,int parentHeightMeasureSpec);

    virtual void measureChildWithMargins(View* child,int parentWidthMeasureSpec, int widthUsed,
            int parentHeightMeasureSpec, int heightUsed);
    virtual bool drawChild(Canvas& canvas, View* child, int64_t drawingTime);

    virtual void onDebugDrawMargins(Canvas& canvas);
    virtual void onDebugDraw(Canvas& canvas);
    void onAttachedToWindow()override;
    void onDetachedFromWindow()override;
    void drawInvalidateRegion(Canvas&canvas);
    void dispatchDraw(Canvas&)override;

    bool hasActiveAnimations();
    void transformPointToViewLocal(float pint[2],View&);
    bool isTransformedTouchPointInView(float x,float y,View& child,Point*outLocalPoint);
    void drawableStateChanged()override;
    std::vector<int> onCreateDrawableState(int)override;
    void dispatchSetPressed(bool pressed)override;
    void dispatchDrawableHotspotChanged(float x,float y)override;
    bool hasHoveredChild()const override;
    void addChildrenForAccessibility(std::vector<View*>& outChildren)override;
    void onInitializeAccessibilityNodeInfoInternal(AccessibilityNodeInfo& info)override;
    bool pointInHoveredChild(MotionEvent& event)override;
    virtual int getChildDrawingOrder(int childCount, int i);
    std::vector<View*> buildOrderedChildList();

    void setStaticTransformationsEnabled(bool enabled);
    virtual bool getChildStaticTransformation(View* child, Transformation* t);
    Transformation* getChildTransformation();
    void finishAnimatingView(View* view, Animation* animation);
    bool isViewTransitioning(View* view)const;
    void attachLayoutAnimationParameters(View* child,LayoutParams* params, int index, int count);
    virtual void onChildVisibilityChanged(View* child, int oldVisibility, int newVisibility);
    void dispatchVisibilityChanged(View& changedView, int visibility)override;
    void resetResolvedDrawables()override;
    void resolveDrawables()override;

    void setAccessibilityFocus(View* view, AccessibilityNodeInfo* node);
public:
    // Keep View's public 0-arg hasFocusable() wrapper visible (the 2-arg
    // protected override below would hide it otherwise).
    using View::hasFocusable;
    ViewGroup(Context*ctx);   // AOSP ViewGroup(Context)
    ViewGroup(Context*ctx,const AttributeSet* attrs);
    ViewGroup(Context*ctx,const AttributeSet* attrs,int defStyleAttr);
    ViewGroup(Context*ctx,const AttributeSet* attrs,int defStyleAttr,int defStyleRes);
    virtual ~ViewGroup();
    virtual bool ensureTouchMode(bool);
    bool getTouchscreenBlocksFocus()const;
    bool shouldBlockFocusForTouchscreen()const;
    int getDescendantFocusability()const;
    void setDescendantFocusability(int);
    int  getLayoutMode();
    void setLayoutMode(int layoutMode);
    ViewGroupOverlay*getOverlay()override;
    int getChildDrawingOrder(int drawingPosition);
    virtual void recomputeViewAttributes(View* child);
    virtual void bringChildToFront(View*);
    bool getClipChildren()const;
    void setClipChildren(bool clipChildren);
    virtual bool getClipToPadding()const;
    virtual void setClipToPadding(bool clipToPadding);
    void dispatchStartTemporaryDetach() override;
    void dispatchFinishTemporaryDetach()override;
    void dispatchSetSelected(bool selected)override;
    void dispatchSetActivated(bool activated)override;
    virtual std::vector<View*> buildTouchDispatchChildList();
    bool dispatchActivityResult(const std::string& who, int requestCode, int resultCode, Intent data)override;
    virtual View*focusSearch(View*focused,int direction);
    View*getFocusedChild();
    bool hasFocus()const override;
    View*findFocus()override;
    void setDragFocus(View*newDragTarget, DragEvent& event);
    bool restoreDefaultFocus()override;
    virtual void requestChildFocus(View*child,View*focused);
    void unFocus(View* focused)override;
    void clearChildFocus(View* child);
    void clearFocus()override;
    virtual void focusableViewAvailable(View*);
    bool isShowingContextMenuWithCoords()const;
    virtual bool showContextMenuForChild(View* originalView);
    virtual bool showContextMenuForChild(View* originalView, float x, float y);
    bool hasTransientState()const override;
    void childHasTransientStateChanged(View* child, bool childHasTransientState);

    void offsetDescendantRectToMyCoords(const View* descendant, Rect& rect)const;
    void offsetRectIntoDescendantCoords(const View* descendant, Rect& rect)const;
    void offsetRectBetweenParentAndChild(const View* descendant, Rect& rect,bool offsetFromChildToParent, bool clipToBounds)const;
    void offsetChildrenTopAndBottom(int offset);
    virtual bool getChildVisibleRect(View*child,Rect&r,Point*offset);
    void suppressLayout(bool suppress);
    bool isLayoutSuppressed()const;
    bool gatherTransparentRegion(const Cairo::RefPtr<Cairo::Region>&region)override;

    void addFocusables(std::vector<View*>& views, int direction, int focusableMode)override;
    void addKeyboardNavigationClusters(std::vector<View*>&views,int drection)override;
    void setTouchscreenBlocksFocus(bool touchscreenBlocksFocus);
    virtual void setOnHierarchyChangeListener(const OnHierarchyChangeListener& listener);
    bool restoreFocusNotInCluster()override;
    /** 36 ViewGroup.java:3428-3439 - cluster navigation may enter
     *  touchscreenBlocksFocus groups (block lifted for the probe). */
    bool restoreFocusInCluster(int direction)override;
    View*keyboardNavigationClusterSearch(View* currentCluster,int direction)override;
    bool requestFocus(int direction=FOCUS_DOWN,Rect*previouslyFocusedRect=nullptr)override;
    virtual bool requestLayoutDuringLayout(View* view);

    int getChildCount()const;
    View*getChildAt(int idx)const;
    int indexOfChild(View* child)const;
    /* ViewGroup's registry adds "childrenAlpha" (Material ChildrenAlphaProperty
     * lineage — drives every child's alpha). Base resolution via the View chain. */
    const Property* ofProperty(const std::string& propertyName) const override;
    void setChildrenDrawingCacheEnabled(bool);
    virtual bool onNestedPrePerformAccessibilityAction(View* target, int action, Bundle* args);
    bool isLayoutModeOptical()const;
    void cleanupLayoutState(View* child)const;

    virtual void addView(View* view);
    virtual void addView(View* child, int index);
    virtual void addView(View* child, ViewGroup::LayoutParams* params);
    virtual void addView(View* child, int index, ViewGroup::LayoutParams* params);
    void addView(View* child, int width, int height);
    bool addViewInLayout(View* child, int index,ViewGroup::LayoutParams* params);
    bool addViewInLayout(View* child, int index,ViewGroup::LayoutParams* params,bool preventRequestLayout);
    void updateViewLayout(View* view, ViewGroup::LayoutParams* params);
    void addTransientView(View*view,int index);
    void removeTransientView(View*);
    int getTransientViewCount() const;
    int getTransientViewIndex(int position)const;
    View*getTransientView(int position) const;

    PointerIcon* onResolvePointerIcon(MotionEvent&, int)override;

    void layout(int l, int t, int w, int h)override final;
    void startLayoutAnimation(); 
    void scheduleLayoutAnimation();
    void setLayoutAnimation(LayoutAnimationController*);
    LayoutAnimationController* getLayoutAnimation();
    void setLayoutAnimationListener(const Animation::AnimationListener& animationListener);
    virtual void requestTransitionStart(LayoutTransition* transition);
    bool resolveRtlPropertiesIfNeeded()override;
    bool resolveLayoutDirection()override;
    bool resolveTextDirection()override;
    bool resolveTextAlignment()override;
    void resolvePadding()override;
    void resolveLayoutParams()override;
    void resetResolvedLayoutDirection()override;
    void resetResolvedTextDirection()override;
    void resetResolvedTextAlignment()override;

    Animation::AnimationListener getLayoutAnimationListener();
    virtual void setLayoutTransition(LayoutTransition*);
    LayoutTransition*getLayoutTransition()const; 
    void clearDisappearingChildren();
public:
    // B1 no-GC counterpart (GC in AOSP keeps parked views reachable): erase a
    // destroyed view from mDisappearingChildren. Called from ~View through the
    // mDisappearingHost back-link so this list never holds a dead pointer —
    // dispatchDraw renders it every frame and dispatchDetachedFromWindow walks
    // it at teardown.
    void unparkDisappearingView(View* view);
    void startViewTransition(View* view);
    void endViewTransition(View* view);
  
    virtual void onViewAdded(View* child);
    virtual void onViewRemoved(View* child);
    virtual ViewGroup*invalidateChildInParent(int* location,Rect& dirty);
    void invalidateChild(View*child,Rect&dirty);
    /* AOSP ViewGroup.java:7340 — public void requestTransparentRegion(View
     * child): mark the child and walk the chain up. A ViewRootImpl at the
     * top would then make the window translucent; the port's chain ends at
     * the Window root (no hw-surface translucency to switch) — the
     * parent-chain propagation is the observable contract (and the
     * PFLAG_REQUEST_TRANSPARENT_REGIONS consumption at viewgroup.cc:3531). */
    virtual void requestTransparentRegion(View* child);
    /* AOSP ViewGroup.java:6879 debug(int depth): the group dump — focused/
     * default/cluster members first, then every child at depth+1 (the CTS
     * recursion contract). */
    void debug(int depth) override;

    virtual LayoutParams* generateLayoutParams(const AttributeSet& attrs)const;
    static int getChildMeasureSpec(int spec, int padding, int childDimension);
    static bool isViewDescendantOf(View* child, View* parent);
    virtual void removeView(View* view);/*only remove view from children,no deleteion*/
    virtual void removeViewAt(int idx);
    virtual void removeAllViews();
    // AOSP ViewGroup members are implicitly virtual; the port made this one
    // non-virtual, so a RecyclerView receiving removeAllViewsInLayout() ran
    // the raw ViewGroup strip (children erased without recycling) instead of
    // an override. Signature-fidelity fix.
    virtual void removeAllViewsInLayout();
    virtual void removeViews(int start, int count);
    virtual void removeViewInLayout(View* view);
    virtual void removeViewsInLayout(int start,int count);
    View* findViewTraversal(int)override;
    View* findViewByPredicateTraversal(const Predicate<View*>&predicate,View* childToSkip)override;
    View* findViewWithTagTraversal(void*tag)override;
    void findNamedViews(std::unordered_map<std::string, View*>& namedElements)const override;
    View* findViewByAccessibilityIdTraversal(int accessibilityId)override;
    std::string getAccessibilityClassName()const override;
    virtual void resetResolvedPadding()override;
    virtual bool shouldDelayChildPressedState();
    bool hasPointerCapture()const override;

    virtual bool onInterceptHoverEvent(MotionEvent& event);
    virtual bool onStartNestedScroll(View* child, View* target, int nestedScrollAxes);
    virtual bool onStartNestedScroll(View* child, View* target, int nestedScrollAxes,int type);
    virtual void onNestedScrollAccepted(View* child, View* target, int axes);
    virtual void onNestedScrollAccepted(View* child, View* target, int axes,int type);
    virtual void onStopNestedScroll(View* child);
    virtual void onStopNestedScroll(View* child,int type);
    virtual void onNestedScroll(View* target, int dxConsumed, int dyConsumed,int dxUnconsumed, int dyUnconsumed);
    virtual void onNestedScroll(View* target, int dxConsumed, int dyConsumed,int dxUnconsumed, int dyUnconsumed, int type);
    virtual void onNestedScroll(View* target, int dxConsumed, int dyConsumed,int dxUnconsumed, int dyUnconsumed, int type,int*consumed);
    virtual void onNestedPreScroll(View* target, int dx, int dy, int*consumed);
    virtual void onNestedPreScroll(View* target, int dx, int dy, int*consumed,int type);
    virtual bool onNestedFling(View* target, float velocityX, float velocityY, bool consumed);
    virtual int getNestedScrollAxes();
    virtual bool onNestedPreFling(View* target, float velocityX, float velocityY);

    void setMotionEventSplittingEnabled(bool split);
    bool isMotionEventSplittingEnabled()const; 
    bool dispatchKeyEvent(KeyEvent&)override;
    /* AOSP ViewGroup.dispatchKeyEventPreIme (ViewGroup.java:1963): walk the
     * focus path to the focused view before normal dispatch. */
    bool dispatchKeyEventPreIme(KeyEvent& event)override;
    bool dispatchKeyShortcutEvent(KeyEvent&)override;
    bool dispatchDragEvent(DragEvent& event)override;
    bool dispatchTrackballEvent(MotionEvent& event)override;
    bool dispatchCapturedPointerEvent(MotionEvent& event)override;
    void dispatchPointerCaptureChanged(bool hasCapture)override;
    bool dispatchUnhandledMove(View* focused, int direction)override;
    bool dispatchTouchEvent(MotionEvent& event)override;
    bool dispatchHoverEvent(MotionEvent&event)override;
    void dispatchWindowFocusChanged(bool hasFocus)override;
    void addTouchables(std::vector<View*>&) const override;
    void dispatchDisplayHint(int hint)override;
    bool isTransitionGroup()const;
    void setTransitionGroup(bool isTransitionGroup);
    virtual void requestDisallowInterceptTouchEvent(bool disallowIntercept);
    bool onInterceptTouchEvent(MotionEvent& evt)override;
    virtual void onDescendantInvalidated(View* child,View* target);

    void jumpDrawablesToCurrentState()override;
    void setAddStatesFromChildren(bool addsStates);
    bool addStatesFromChildren();
    virtual void childDrawableStateChanged(View* child);

    virtual void dispatchInvalidateOnAnimation(View* view);
    virtual void dispatchInvalidateRectOnAnimation(View*,const Rect&);
    virtual void dispatchInvalidateDelayed(View*,long delay);
    virtual void dispatchInvalidateRectDelayed(AttachInfo::InvalidateInfo*,long delay);
    virtual void cancelInvalidate(View* view);
    //ViewRootImpl
    /* AOSP ViewRootImpl.requestPointerCapture(boolean) (:6472) - the window
     * side capture machinery. Ported on ViewGroup because the Window IS the
     * root view (no separate ViewRootImpl). Renamed ...Internal so it stops
     * name-hiding View::requestPointerCapture()/releasePointerCapture() -
     * AOSP has NO ViewGroup-level public face for this. */
    void requestPointerCaptureInternal(bool enabled);
    View* getAccessibilityFocusedHost()const;
    AccessibilityNodeInfo*getAccessibilityFocusedVirtualView()const;
};


class CDROID_PUBLIC_API ViewGroup::ViewLocationHolder{
public:
    static constexpr int COMPARISON_STRATEGY_STRIPE = 1;
    static constexpr int COMPARISON_STRATEGY_LOCATION = 2;
private:
    static constexpr int MAX_POOL_SIZE = 32;
    static int sComparisonStrategy;
    static Pools::SimplePool<ViewLocationHolder> sPool;

    Rect mLocation;
    ViewGroup* mRoot;
    int mLayoutDirection;
public:
	View* mView;
    static ViewLocationHolder* obtain(ViewGroup* root, View* view);
    static void setComparisonStrategy(int strategy);
    void recycle();
    int compareTo(ViewLocationHolder* another);
private:
    static int compareBoundsOfTree(ViewLocationHolder* holder1, ViewLocationHolder* holder2);
    void init(ViewGroup* root, View* view);
    void clear();
};

class CDROID_PUBLIC_API ViewGroup::ChildListForAccessibility {
private:
    static constexpr int MAX_POOL_SIZE = 32;
    static Pools::SimplePool<ChildListForAccessibility> sPool;;

    std::vector<View*> mChildren;;
    std::vector<ViewLocationHolder*> mHolders;
public:
    static ChildListForAccessibility* obtain(ViewGroup* parent, bool sort);
    void recycle();
    int getChildCount() ;
    View* getChildAt(int index);
private:
    void init(ViewGroup* parent, bool sort);
    void sort(std::vector<ViewLocationHolder*>& holders);
    void clear();
};
}/*namespace cdroid*/

#endif  // __CDROID_GROUPVIEW_H__
