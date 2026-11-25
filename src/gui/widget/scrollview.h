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
#ifndef __SCROLL_VIEW__
#define __SCROLL_VIEW__
#include <core/cdroidefs.h>
#include <widget/framelayout.h>
#include <widget/overscroller.h>
#include <widget/edgeeffect.h>
namespace cdroid{
class HapticScrollFeedbackProvider;
class CDROID_PUBLIC_API ScrollView:public FrameLayout{
private:
    class SavedState;
    static constexpr int INVALID_POINTER=-1;
    View* mChildToScrollTo = nullptr;
    bool mIsLayoutDirty=true;
    bool mIsBeingDragged = false;
    bool mFillViewport;
    bool mSmoothScrollingEnabled = true;

    int64_t mLastScroll;
    int mLastMotionY;
    int mTouchSlop;
    int mScrollDuration;
    int mMinimumVelocity;
    int mMaximumVelocity;

    int mOverscrollDistance;
    int mOverflingDistance;

    OverScroller* mScroller;
    VelocityTracker*mVelocityTracker;
    EdgeEffect* mEdgeGlowTop;
    EdgeEffect* mEdgeGlowBottom;
    float mVerticalScrollFactor;
    int mActivePointerId = INVALID_POINTER;
    int mScrollOffset[2] ;
    int mScrollConsumed[2];
    int mNestedYOffset;
    SavedState*mSavedState;
    HapticScrollFeedbackProvider* mHapticScrollFeedbackProvider;

    void initScrollView();
    bool canScroll();
    bool inChild(int x, int y);
    void onSecondaryPointerUp(MotionEvent& ev);
    int getScrollRange();
    View* findFocusableViewInBounds(bool topFocus, int top, int bottom);
    bool scrollAndFocus(int direction, int top, int bottom);
    bool isOffScreen(const View* descendant);
    bool isWithinDeltaOfScreen(const View* descendant, int delta, int height);
    void doScrollY(int delta);
    int consumeFlingInStretch(int unconsumed);
    bool scrollToChildRect(const Rect& rect, bool immediate);
    bool shouldDisplayEdgeEffects()const;
    static bool isViewDescendantOf(View* child, View* parent);
    static int clamp(int n, int my, int child);
    void flingWithNestedDispatch(int velocityY);
    bool shouldAbsorb(EdgeEffect* edgeEffect, int velocity);
    void endDrag();
protected:
    static constexpr float MAX_SCROLL_FACTOR = 0.5f;
    static constexpr int ANIMATED_SCROLL_GAP = 250;
    static constexpr float FLING_DESTRETCH_FACTOR = 4.f;
    float getTopFadingEdgeStrength()override;
    float getBottomFadingEdgeStrength()override;

    void onMeasure(int widthMeasureSpec, int heightMeasureSpec)override;
    void onOverScrolled(int scrollX, int scrollY, bool clampedX, bool clampedY)override;
    void onSizeChanged(int w, int h, int oldw, int oldh)override;
    int computeVerticalScrollRange()override;
    int computeVerticalScrollOffset()override;
    void initOrResetVelocityTracker();
    void initVelocityTrackerIfNotExists();
    void initDifferentialFlingHelperIfNotExists();
    void initHapticScrollFeedbackProviderIfNotExists();
    void recycleVelocityTracker();
    void measureChild(View* child, int parentWidthMeasureSpec,int parentHeightMeasureSpec)override;
    void measureChildWithMargins(View* child, int parentWidthMeasureSpec, int widthUsed,
            int parentHeightMeasureSpec, int heightUsed)override;
    int computeScrollDeltaToGetChildRectOnScreen(const Rect& rect);
    bool onRequestFocusInDescendants(int direction,Rect* previouslyFocusedRect)override;
    bool requestChildRectangleOnScreen(View* child,Rect& rectangle, bool immediate)override;
    void onLayout(bool changed, int l, int t, int w, int h)override;
    void draw(Canvas& canvas)override;
    /* AOSP 31+ TYPE_STRETCH: content offset during overscroll (see .cc). */
    float getOverscrollStretchOffset();
    void dispatchDraw(Canvas& canvas)override;
    void onRestoreInstanceState(Parcelable& state)override;
    Parcelable*onSaveInstanceState()override;
public:
    ScrollView(Context*ctx);   // AOSP ScrollView(Context)
    ScrollView(Context*ctx,const AttributeSet*atts);
    ScrollView(Context*ctx,const AttributeSet* attrs,int defStyleAttr);
    ~ScrollView()override;
    int getMaxScrollAmount();
    std::string getAccessibilityClassName() const override;
    bool shouldDelayChildPressedState()override;
    void addView(View* child)override;
    void addView(View* child, int index)override;
    void addView(View* child, ViewGroup::LayoutParams* params)override;
    void addView(View* child, int index, ViewGroup::LayoutParams* params)override;
    bool isFillViewport()const;
    void setFillViewport(bool fillViewport);
    bool isSmoothScrollingEnabled()const;
    void setSmoothScrollingEnabled(bool smoothScrollingEnabled);
    bool dispatchKeyEvent(KeyEvent& event)override;
    bool executeKeyEvent(KeyEvent& event);
    void requestDisallowInterceptTouchEvent(bool disallowIntercept)override;
    bool onInterceptTouchEvent(MotionEvent& ev)override;
    bool onTouchEvent(MotionEvent& ev)override;
    bool onGenericMotionEvent(MotionEvent& event)override;
    bool performAccessibilityActionInternal(int action, Bundle* arguments)override;
    void onInitializeAccessibilityNodeInfoInternal(AccessibilityNodeInfo& info)override;
    void onInitializeAccessibilityEventInternal(AccessibilityEvent& event)override;
    bool pageScroll(int direction);
    bool fullScroll(int direction);
    bool arrowScroll(int direction);
    void computeScroll()override;
    void requestChildFocus(View* child, View* focused)override;
    void requestLayout()override;
    void scrollTo(int x, int y)override;
    void scrollToDescendant(View* child);
    void setOverScrollMode(int mode)override;
    bool onStartNestedScroll(View* child, View* target, int nestedScrollAxes)override;
    void onNestedScrollAccepted(View* child, View* target, int axes)override;
    void onStopNestedScroll(View* target)override;
    void onNestedScroll(View* target, int dxConsumed, int dyConsumed,
            int dxUnconsumed, int dyUnconsumed)override;
    bool onNestedFling(View* target, float velocityX, float velocityY, bool consumed)override;
    void fling(int velocityY);
    // AOSP public smooth-scroll API.
    void smoothScrollBy(int dx, int dy);
    void smoothScrollTo(int x, int y);
    // AOSP public edge-effect color API (API 29).
    void setEdgeEffectColor(int color);
    void setBottomEdgeEffectColor(int color);
    void setTopEdgeEffectColor(int color);
    int  getTopEdgeEffectColor()const;
    int getBottomEdgeEffectColor()const;
};
class CDROID_PUBLIC_API ScrollView::SavedState:public BaseSavedState{
public:
    int scrollPosition;
public:
    SavedState(Parcelable* superState):BaseSavedState(superState),scrollPosition(0){
    }

    SavedState(Parcel& source):BaseSavedState(source){
        scrollPosition = source.readInt();
    }

    void writeToParcel(Parcel& dest, int flags) {
        BaseSavedState::writeToParcel(dest, flags);
        dest.writeInt(scrollPosition);
    }
};
}
#endif//__SCROLL_VIEW__
