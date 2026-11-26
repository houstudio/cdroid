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
#include <core/cdroidefs.h>   // CDROID_PUBLIC_API (internal_R.h is this TU's first cdroid header)
#include <widget/internal_R.h>
#include <core/context.h>
#include <widget/nestedscrollview.h>
#include <core/cdroidefs.h>   // CDROID_PUBLIC_API (framework_styleable.h is this TU's first cdroid header)
#include <widget/framework_styleable.h>
#include <widget/nestedscrollinghelper.h>
#include <view/focusfinder.h>
#include <view/hapticscrollfeedbackprovider.h>
#include <core/build.h>

namespace cdroid{
using namespace cdroid::internal;

// Port of androidx NestedScrollView.DifferentialMotionFlingTargetImpl (inner class).
// Holds a back-pointer to the outer NestedScrollView. Friend of NestedScrollView so it can reach
// private fling()/mScroller/getVerticalScrollFactorCompat().
class NestedScrollView::DifferentialMotionFlingTargetImpl : public DifferentialMotionFlingTarget {
public:
    void setOuter(NestedScrollView* outer) { mOuter = outer; }
    bool startDifferentialMotionFling(float velocity) override {
        if (velocity == 0.f) return false;
        stopDifferentialMotionFling();
        mOuter->fling((int) velocity);
        return true;
    }
    void stopDifferentialMotionFling() override {
        mOuter->mScroller->abortAnimation();
    }
    float getScaledScrollFactor() override {
        return -mOuter->getVerticalScrollFactorCompat();
    }
private:
    NestedScrollView* mOuter;
};

DECLARE_WIDGET2(NestedScrollView, "androidx.core.widget.NestedScrollView");

NestedScrollView::NestedScrollView(Context*ctx)
    :NestedScrollView(ctx,nullptr){}

NestedScrollView::NestedScrollView(Context* context,const AttributeSet* attrs):NestedScrollView(context,attrs,R::attr::scrollViewStyle){}

NestedScrollView::NestedScrollView(Context* context,const AttributeSet* pAttrs,int defStyleAttr):FrameLayout(context,pAttrs, defStyleAttr){
    initScrollView(pAttrs);
    // Phase 2: TypedArray (binary AXML typed resolution). ta=null → text XML fallback.
    auto ta = context->obtainStyledAttributes(pAttrs, R::styleable::ScrollView, defStyleAttr);
    
setFillViewport(ta->getBoolean(R::styleable::ScrollView_fillViewport,false));

}

NestedScrollView::~NestedScrollView(){
    delete mScroller;
    delete mParentHelper;
    delete mChildHelper;
    delete mEdgeGlowTop;
    delete mEdgeGlowBottom;
    delete mDifferentialMotionFlingController;
    delete mDifferentialMotionFlingTarget;
    delete mScrollFeedbackProvider;
    recycleVelocityTracker();
}

bool NestedScrollView::startNestedScroll(int axes, int type){
    return mChildHelper->startNestedScroll(axes, type);
}

void NestedScrollView::stopNestedScroll(int type){
    mChildHelper->stopNestedScroll(type);
}

bool NestedScrollView::hasNestedScrollingParent(int type) const{
    return mChildHelper->hasNestedScrollingParent(type);
}

bool NestedScrollView::dispatchNestedScroll(int dxConsumed, int dyConsumed, int dxUnconsumed,
        int dyUnconsumed, int offsetInWindow[], int type){
    return mChildHelper->dispatchNestedScroll(dxConsumed, dyConsumed, dxUnconsumed, dyUnconsumed,
            offsetInWindow, type);
}

bool NestedScrollView::dispatchNestedScroll(int dxConsumed, int dyConsumed, int dxUnconsumed,
        int dyUnconsumed, int offsetInWindow[], int type, int consumed[]){
    return mChildHelper->dispatchNestedScroll(dxConsumed, dyConsumed, dxUnconsumed, dyUnconsumed,
            offsetInWindow, type, consumed);
}

bool NestedScrollView::dispatchNestedPreScroll(int dx, int dy, int consumed[], int offsetInWindow[], int type) {
    return mChildHelper->dispatchNestedPreScroll(dx, dy, consumed, offsetInWindow, type);
}

void NestedScrollView::setNestedScrollingEnabled(bool enabled) {
    mChildHelper->setNestedScrollingEnabled(enabled);
}

bool NestedScrollView::isNestedScrollingEnabled() const{
    return mChildHelper->isNestedScrollingEnabled();
}

bool NestedScrollView::startNestedScroll(int axes) {
    return startNestedScroll(axes, View::TYPE_TOUCH);
}

void NestedScrollView::stopNestedScroll() {
    stopNestedScroll(View::TYPE_TOUCH);
}

bool NestedScrollView::hasNestedScrollingParent() const{
    return hasNestedScrollingParent(View::TYPE_TOUCH);
}

bool NestedScrollView::dispatchNestedScroll(int dxConsumed, int dyConsumed, int dxUnconsumed,
        int dyUnconsumed, int offsetInWindow[]) {
    return dispatchNestedScroll(dxConsumed, dyConsumed, dxUnconsumed, dyUnconsumed,
            offsetInWindow, View::TYPE_TOUCH);
}

bool NestedScrollView::dispatchNestedPreScroll(int dx, int dy, int consumed[], int offsetInWindow[]) {
    return dispatchNestedPreScroll(dx, dy, consumed, offsetInWindow, View::TYPE_TOUCH);
}

bool NestedScrollView::dispatchNestedFling(float velocityX, float velocityY, bool consumed) {
    return mChildHelper->dispatchNestedFling(velocityX, velocityY, consumed);
}

bool NestedScrollView::dispatchNestedPreFling(float velocityX, float velocityY) {
    return mChildHelper->dispatchNestedPreFling(velocityX, velocityY);
}

bool NestedScrollView::onStartNestedScroll(View* child,View* target, int axes, int type) {
    return (axes & View::SCROLL_AXIS_VERTICAL) != 0;
}

//NestedScrollingParent2

void NestedScrollView::onNestedScrollAccepted(View* child,View* target, int axes, int type) {
    mParentHelper->onNestedScrollAccepted(child, target, axes, type);
    startNestedScroll(View::SCROLL_AXIS_VERTICAL, type);
}


void NestedScrollView::onStopNestedScroll(View* target, int type) {
    mParentHelper->onStopNestedScroll(target, type);
    stopNestedScroll(type);
}


void NestedScrollView::onNestedScroll(View* target, int dxConsumed, int dyConsumed, int dxUnconsumed,
        int dyUnconsumed, int type) {
    onNestedScrollInternal(dyUnconsumed, type, nullptr);
}

void NestedScrollView::onNestedScroll(View* target, int dxConsumed, int dyConsumed, int dxUnconsumed,
        int dyUnconsumed, int type, int* consumed) {
    onNestedScrollInternal(dyUnconsumed, type, consumed);
}

void NestedScrollView::onNestedScrollInternal(int dyUnconsumed, int type, int* consumed) {
    const int oldScrollY = getScrollY();
    scrollBy(0, dyUnconsumed);
    const int myConsumed = getScrollY() - oldScrollY;
    if (consumed != nullptr) {
        consumed[1] += myConsumed;
    }
    const int myUnconsumed = dyUnconsumed - myConsumed;
    mChildHelper->dispatchNestedScroll(0, myConsumed, 0, myUnconsumed, nullptr, type, consumed);
}


void NestedScrollView::onNestedPreScroll(View* target, int dx, int dy,int consumed[], int type) {
    dispatchNestedPreScroll(dx, dy, consumed, nullptr, type);
}

// NestedScrollingParent


bool NestedScrollView::onStartNestedScroll(View* child, View* target, int nestedScrollAxes) {
    return onStartNestedScroll(child, target, nestedScrollAxes, View::TYPE_TOUCH);
}


void NestedScrollView::onNestedScrollAccepted(View* child, View* target, int nestedScrollAxes) {
    onNestedScrollAccepted(child, target, nestedScrollAxes, View::TYPE_TOUCH);
}


void NestedScrollView::onStopNestedScroll(View* target) {
    onStopNestedScroll(target, View::TYPE_TOUCH);
}


void NestedScrollView::onNestedScroll(View* target, int dxConsumed, int dyConsumed, int dxUnconsumed, int dyUnconsumed) {
    onNestedScroll(target, dxConsumed, dyConsumed, dxUnconsumed, dyUnconsumed,View::TYPE_TOUCH);
}


void NestedScrollView::onNestedPreScroll(View* target, int dx, int dy, int consumed[]) {
    onNestedPreScroll(target, dx, dy, consumed, View::TYPE_TOUCH);
}


bool NestedScrollView::onNestedFling(View* target, float velocityX, float velocityY, bool consumed) {
    if (!consumed) {
        flingWithNestedDispatch((int) velocityY);
        return true;
    }
    return false;
}


bool NestedScrollView::onNestedPreFling(View* target, float velocityX, float velocityY) {
    return dispatchNestedPreFling(velocityX, velocityY);
}


int NestedScrollView::getNestedScrollAxes() {
    return mParentHelper->getNestedScrollAxes();
}

// ScrollView import


bool NestedScrollView::shouldDelayChildPressedState() {
    return true;
}


float NestedScrollView::getTopFadingEdgeStrength() {
    if (getChildCount() == 0) {
        return 0.0f;
    }

    const int length = getVerticalFadingEdgeLength();
    const int scrollY = getScrollY();
    if (scrollY < length) {
        return scrollY / (float) length;
    }

    return 1.0f;
}


float NestedScrollView::getBottomFadingEdgeStrength() {
    if (getChildCount() == 0) {
        return 0.0f;
    }

    View* child = getChildAt(0);
    NestedScrollView::LayoutParams* lp = (LayoutParams*) child->getLayoutParams();
    const int length = getVerticalFadingEdgeLength();
    const int bottomEdge = getHeight() - getPaddingBottom();
    const int span = child->getBottom() + lp->bottomMargin - getScrollY() - bottomEdge;
    if (span < length) {
        return span / (float) length;
    }

    return 1.0f;
}

/**
 * @return The maximum amount this scroll view will scroll in response to
 *   an arrow event.
 */
int NestedScrollView::getMaxScrollAmount() {
    return (int) (MAX_SCROLL_FACTOR * getHeight());
}

void NestedScrollView::initScrollView(const AttributeSet*atts) {
    mScroller = new OverScroller(mContext);
    setFocusable(true);
    mFillViewport  = true;
    mSmoothScrollingEnabled = true;
    mIsBeingDragged= false;
    mIsLayoutDirty = true;
    mIsLaidOut = false;
    mLastMotionY   = 0;
    mLastScrollerY = 0;
    mNestedYOffset = 0;
    mLastScroll    = 0;
    mScrollOffset[0] = 0;
    mScrollOffset[1] = 0;
    mScrollConsumed[0] = 0;
    mScrollConsumed[1] = 0;
    const float ppi = mContext->getDisplayMetrics().density * 160.0f;
    mPhysicalCoeff = 9.80665f//SensorManager::GRAVITY_EARTH // g (m/s^2)
            * 39.37f // inch/meter
            * ppi
            * 0.84f; // look and feel tuning
    setDescendantFocusability(FOCUS_AFTER_DESCENDANTS);
    setWillNotDraw(false);
    ViewConfiguration& configuration = ViewConfiguration::get(getContext());
    mTouchSlop = configuration.getScaledTouchSlop();
    mVelocityTracker = nullptr;
    mChildToScrollTo = nullptr;
    mMinimumVelocity = configuration.getScaledMinimumFlingVelocity();
    mMaximumVelocity = configuration.getScaledMaximumFlingVelocity();

    mParentHelper= new NestedScrollingParentHelper(this);
    mChildHelper = new NestedScrollingChildHelper(this);
    mEdgeGlowTop = new EdgeEffect(mContext,atts);
    mEdgeGlowBottom = new EdgeEffect(mContext,atts);
    mDifferentialMotionFlingTarget = new DifferentialMotionFlingTargetImpl();
    mDifferentialMotionFlingTarget->setOuter(this);
    mDifferentialMotionFlingController = new DifferentialMotionFlingController(mContext,
            mDifferentialMotionFlingTarget);
    mScrollFeedbackProvider = nullptr;
    setNestedScrollingEnabled(true); 
}


void NestedScrollView::addView(View* child) {
    if (getChildCount() > 0) {
        throw std::runtime_error("ScrollView can host only one direct child");
    }
    FrameLayout::addView(child);
}


void NestedScrollView::addView(View* child, int index) {
    if (getChildCount() > 0) {
        throw std::runtime_error("ScrollView can host only one direct child");
    }
    FrameLayout::addView(child, index);
}


void NestedScrollView::addView(View* child, ViewGroup::LayoutParams* params) {
    if (getChildCount() > 0) {
        throw std::runtime_error("ScrollView can host only one direct child");
    }
    FrameLayout::addView(child, params);
}


void NestedScrollView::addView(View* child, int index, ViewGroup::LayoutParams* params) {
    if (getChildCount() > 0) {
        throw std::runtime_error("ScrollView can host only one direct child");
    }
    FrameLayout::addView(child, index, params);
}

/**
 * Register a callback to be invoked when the scroll X or Y positions of
 * this view change.
 * <p>This version of the method works on all versions of Android, back to API v4.</p>
 *
 * @param l The listener to notify when the scroll X or Y position changes.
 * @see android.view.View#getScrollX()
 * @see android.view.View#getScrollY()
 */
void NestedScrollView::setOnScrollChangeListener(const OnScrollChangeListener& l) {
    mOnScrollChangeListener = l;
}

/**
 * @return Returns true this ScrollView can be scrolled
 */
bool NestedScrollView::canScroll() {
    if (getChildCount() ==0)return false;

    View* child = getChildAt(0);
    LayoutParams* lp = (LayoutParams*) child->getLayoutParams();
    const int childSize = child->getHeight() + lp->topMargin + lp->bottomMargin;
    const int parentSpace = getHeight() - getPaddingTop() - getPaddingBottom();
    return childSize > parentSpace;
}

/**
 * Indicates whether this ScrollView's content is stretched to fill the viewport.
 *
 * @return True if the content fills the viewport, false otherwise.
 *
 * @attr name android:fillViewport
 */
bool NestedScrollView::isFillViewport() const{
    return mFillViewport;
}

/**
 * Set whether this ScrollView should stretch its content height to fill the viewport or not.
 *
 * @param fillViewport True to stretch the content's height to the viewport's
 *        boundaries, false otherwise.
 *
 * @attr name android:fillViewport
 */
void NestedScrollView::setFillViewport(bool fillViewport) {
    if (fillViewport != mFillViewport) {
        mFillViewport = fillViewport;
        requestLayout();
    }
}

/**
 * @return Whether arrow scrolling will animate its transition.
 */
bool NestedScrollView::isSmoothScrollingEnabled() const{
    return mSmoothScrollingEnabled;
}

/**
 * Set whether arrow scrolling will animate its transition.
 * @param smoothScrollingEnabled whether arrow scrolling will animate its transition
 */
void NestedScrollView::setSmoothScrollingEnabled(bool smoothScrollingEnabled) {
    mSmoothScrollingEnabled = smoothScrollingEnabled;
}


void NestedScrollView::onScrollChanged(int l, int t, int oldl, int oldt) {
    FrameLayout::onScrollChanged(l, t, oldl, oldt);

    if (mOnScrollChangeListener != nullptr) {
        mOnScrollChangeListener(*this, l, t, oldl, oldt);
    }
}


void NestedScrollView::onMeasure(int widthMeasureSpec, int heightMeasureSpec) {
    FrameLayout::onMeasure(widthMeasureSpec, heightMeasureSpec);

    if (!mFillViewport) {
        return;
    }

    const int heightMode = MeasureSpec::getMode(heightMeasureSpec);
    if (heightMode == MeasureSpec::UNSPECIFIED) {
        return;
    }

    if (getChildCount() > 0) {
        View* child = getChildAt(0);
	NestedScrollView::LayoutParams* lp = (LayoutParams*) child->getLayoutParams();

        const int childSize = child->getMeasuredHeight();
        const int parentSpace = getMeasuredHeight() - getPaddingTop()
                - getPaddingBottom() - lp->topMargin  - lp->bottomMargin;

        if (childSize < parentSpace) {
            const int childWidthMeasureSpec = getChildMeasureSpec(widthMeasureSpec,
                    getPaddingLeft() + getPaddingRight() + lp->leftMargin + lp->rightMargin,
                    lp->width);
            const int childHeightMeasureSpec =
                    MeasureSpec::makeMeasureSpec(parentSpace, MeasureSpec::EXACTLY);
            child->measure(childWidthMeasureSpec, childHeightMeasureSpec);
        }
    }
}


bool NestedScrollView::dispatchKeyEvent(KeyEvent& event) {
    // Let the focused view and/or our descendants get the key first
    return FrameLayout::dispatchKeyEvent(event) || executeKeyEvent(event);
}

/**
 * You can call this function yourself to have the scroll view perform
 * scrolling from a key event, just as if the event had been dispatched to
 * it by the view hierarchy.
 *
 * @param event The key event to execute.
 * @return Return true if the event was handled, else false.
 */
bool NestedScrollView::executeKeyEvent(KeyEvent& event) {
    mTempRect.setEmpty();

    if (!canScroll()) {
        if (isFocused() && event.getKeyCode() != KeyEvent::KEYCODE_BACK) {
            View* currentFocused = findFocus();
            if (currentFocused == this) currentFocused = nullptr;
            View* nextFocused = FocusFinder::getInstance().findNextFocus(this,
                    currentFocused, View::FOCUS_DOWN);
            return nextFocused != nullptr && nextFocused != this
                    && nextFocused->requestFocus(View::FOCUS_DOWN);
        }
        return false;
    }

    bool handled = false;
    if (event.getAction() == KeyEvent::ACTION_DOWN) {
        switch (event.getKeyCode()) {
        case KeyEvent::KEYCODE_DPAD_UP:
            if (!event.isAltPressed()) {
                handled = arrowScroll(View::FOCUS_UP);
            } else {
                handled = fullScroll(View::FOCUS_UP);
            }
            break;
        case KeyEvent::KEYCODE_DPAD_DOWN:
            if (!event.isAltPressed()) {
                handled = arrowScroll(View::FOCUS_DOWN);
            } else {
                handled = fullScroll(View::FOCUS_DOWN);
            }
            break;
        case KeyEvent::KEYCODE_PAGE_UP:
            handled = fullScroll(View::FOCUS_UP);
            break;
        case KeyEvent::KEYCODE_PAGE_DOWN:
            handled = fullScroll(View::FOCUS_DOWN);
            break;
        case KeyEvent::KEYCODE_SPACE:
            handled = pageScroll(event.isShiftPressed() ? FOCUS_UP : FOCUS_DOWN);
            break;
        case KeyEvent::KEYCODE_MOVE_HOME:
            handled = pageScroll(View::FOCUS_UP);
            break;
        case KeyEvent::KEYCODE_MOVE_END:
            handled = pageScroll(View::FOCUS_DOWN);
            break;
        }
    }

    return handled;
}

bool NestedScrollView::inChild(int x, int y) const{
    if (getChildCount() > 0) {
        const int scrollY = getScrollY();
        View* child = getChildAt(0);
        return !(y < child->getTop() - scrollY
                || y >= child->getBottom() - scrollY
                || x < child->getLeft()
                || x >= child->getRight());
    }
    return false;
}

void NestedScrollView::initOrResetVelocityTracker() {
    if (mVelocityTracker == nullptr) {
        mVelocityTracker = VelocityTracker::obtain();
    } else {
        mVelocityTracker->clear();
    }
}

void NestedScrollView::initVelocityTrackerIfNotExists() {
    if (mVelocityTracker == nullptr) {
        mVelocityTracker = VelocityTracker::obtain();
    }
}

void NestedScrollView::recycleVelocityTracker() {
    if (mVelocityTracker != nullptr) {
        mVelocityTracker->recycle();
        mVelocityTracker = nullptr;
    }
}

void NestedScrollView::requestDisallowInterceptTouchEvent(bool disallowIntercept) {
    if (disallowIntercept) {
        recycleVelocityTracker();
    }
    FrameLayout::requestDisallowInterceptTouchEvent(disallowIntercept);
}

bool NestedScrollView::onInterceptTouchEvent(MotionEvent& ev) {
    /*
     * This method JUST determines whether we want to intercept the motion.
     * If we return true, onMotionEvent will be called and we do the actual
     * scrolling there.
     */

    /*
    * Shortcut the most recurring case: the user is in the dragging
    * state and he is moving his finger.  We want to intercept this
    * motion.
    */
    const int action = ev.getAction();
    if ((action == MotionEvent::ACTION_MOVE) && (mIsBeingDragged)) {
        return true;
    }

    switch (action & MotionEvent::ACTION_MASK) {
        case MotionEvent::ACTION_MOVE: {
            /*
             * mIsBeingDragged == false, otherwise the shortcut would have caught it. Check
             * whether the user has moved far enough from his original down touch.
             */

            /*
            * Locally do absolute value. mLastMotionY is set to the y value
            * of the down event.
            */
            const int activePointerId = mActivePointerId;
            if (activePointerId == INVALID_POINTER) {
                // If we don't have a valid id, the touch down wasn't on content.
                break;
            }

            int pointerIndex = ev.findPointerIndex(activePointerId);
            if (pointerIndex == -1) {
                LOGE("Invalid pointerId=%d in onInterceptTouchEvent",activePointerId);
                break;
            }

            const int y = (int) ev.getY(pointerIndex);
            const int yDiff = std::abs(y - mLastMotionY);
            if (yDiff > mTouchSlop
                    && (getNestedScrollAxes() & View::SCROLL_AXIS_VERTICAL) == 0) {
                mIsBeingDragged = true;
                mLastMotionY = y;
                initVelocityTrackerIfNotExists();
                mVelocityTracker->addMovement(ev);
                mNestedYOffset = 0;
                ViewGroup* parent = getParent();
                if (parent != nullptr) {
                    parent->requestDisallowInterceptTouchEvent(true);
                }
            }
            break;
        }

        case MotionEvent::ACTION_DOWN: {
            int y = (int) ev.getY();
            if (!inChild((int) ev.getX(), y)) {
                mIsBeingDragged = stopGlowAnimations(ev)||(!mScroller->isFinished());
                recycleVelocityTracker();
                break;
            }

            /*
             * Remember location of down touch.
             * ACTION_DOWN always refers to pointer index 0.
             */
            mLastMotionY = y;
            mActivePointerId = ev.getPointerId(0);

            initOrResetVelocityTracker();
            mVelocityTracker->addMovement(ev);
            /*
             * If being flinged and user touches the screen, initiate drag;
             * otherwise don't. mScroller.isFinished should be false when
             * being flinged. We need to call computeScrollOffset() first so that
             * isFinished() is correct.
            */
            mScroller->computeScrollOffset();
            mIsBeingDragged = stopGlowAnimations(ev)||(!mScroller->isFinished());
            startNestedScroll(View::SCROLL_AXIS_VERTICAL, View::TYPE_TOUCH);
            break;
        }

        case MotionEvent::ACTION_CANCEL:
        case MotionEvent::ACTION_UP:
            /* Release the drag */
            mIsBeingDragged = false;
            mActivePointerId = INVALID_POINTER;
            recycleVelocityTracker();
            if (mScroller->springBack(getScrollX(), getScrollY(), 0, 0, 0, getScrollRange())) {
                postInvalidateOnAnimation();
            }
            stopNestedScroll(View::TYPE_TOUCH);
            break;
        case MotionEvent::ACTION_POINTER_UP:
            onSecondaryPointerUp(ev);
            break;
    }

    /*
    * The only time we want to intercept motion events is if we are in the
    * drag mode.
    */
    return mIsBeingDragged;
}

bool NestedScrollView::onTouchEvent(MotionEvent& ev) {
    initVelocityTrackerIfNotExists();

    MotionEvent* vtev = MotionEvent::obtain(ev);

    const int actionMasked = ev.getActionMasked();

    if (actionMasked == MotionEvent::ACTION_DOWN) {
        mNestedYOffset = 0;
    }
    vtev->offsetLocation(0, mNestedYOffset);

    switch (actionMasked) {
        case MotionEvent::ACTION_DOWN: {
            if (getChildCount() == 0) {
                return false;
            }
            // If additional fingers touch the screen while a drag is in progress, this block
            // of code will make sure the drag isn't interrupted.
            if (mIsBeingDragged) {
                ViewGroup* parent = getParent();
                if (parent != nullptr) {
                    parent->requestDisallowInterceptTouchEvent(true);
                }
            }

            /*
             * If being flinged and user touches, stop the fling. isFinished
             * will be false if being flinged.
             */
            if (!mScroller->isFinished()) {
                abortAnimatedScroll();
            }

            initializeTouchDrag((int) ev.getY(), ev.getPointerId(0));
            break;
        }
        case MotionEvent::ACTION_MOVE: {
            const int activePointerIndex = ev.findPointerIndex(mActivePointerId);
            if (activePointerIndex == -1) {
                LOGE("Invalid pointerId=%d in onTouchEvent", mActivePointerId);
                break;
            }

            const int y = (int) ev.getY(activePointerIndex);
            int deltaY = mLastMotionY - y;
            deltaY -= releaseVerticalGlow(deltaY, ev.getX(activePointerIndex));

            // Changes to dragged state if delta is greater than the slop (and not already dragged).
            if (!mIsBeingDragged && std::abs(deltaY) > mTouchSlop) {
                ViewGroup* parent = getParent();
                if (parent != nullptr) {
                    parent->requestDisallowInterceptTouchEvent(true);
                }
                mIsBeingDragged = true;
                if (deltaY > 0) {
                    deltaY -= mTouchSlop;
                } else {
                    deltaY += mTouchSlop;
                }
            }

            if (mIsBeingDragged) {
                // Scroll to follow the motion event
                const int x = (int) ev.getX(activePointerIndex);
                int scrollOffset = scrollBy(deltaY, MotionEvent::AXIS_Y, &ev, x,
                        View::TYPE_TOUCH, false);
                // Updates the global positions (used by later move events to properly scroll).
                mLastMotionY = y - scrollOffset;
                mNestedYOffset += scrollOffset;
            }
            break;
        }
        case MotionEvent::ACTION_UP:{
                VelocityTracker* velocityTracker = mVelocityTracker;
                velocityTracker->computeCurrentVelocity(1000, mMaximumVelocity);
                int initialVelocity = (int) velocityTracker->getYVelocity(mActivePointerId);
                if ((std::abs(initialVelocity) >= mMinimumVelocity)) {
                    if(!edgeEffectFling(initialVelocity) && !dispatchNestedPreFling(0,-initialVelocity)){
                        dispatchNestedFling(0, -initialVelocity, true);
                        fling(-initialVelocity);
                    }
                } else if (mScroller->springBack(getScrollX(), getScrollY(), 0, 0, 0,
                        getScrollRange())) {
                    postInvalidateOnAnimation();
                }
                mActivePointerId = INVALID_POINTER;
                endTouchDrag();
	    }break;
        case MotionEvent::ACTION_CANCEL: {
            if (mIsBeingDragged && getChildCount() > 0) {
                if (mScroller->springBack(getScrollX(), getScrollY(), 0, 0, 0,
                        getScrollRange())) {
                    postInvalidateOnAnimation();
                }
            }
            endTouchDrag();
            break;
        }
        case MotionEvent::ACTION_POINTER_DOWN: {
            int index = ev.getActionIndex();
            mLastMotionY = (int) ev.getY(index);
            mActivePointerId = ev.getPointerId(index);
            break;
        }
        case MotionEvent::ACTION_POINTER_UP:
            onSecondaryPointerUp(ev);
            mLastMotionY = (int) ev.getY(ev.findPointerIndex(mActivePointerId));
            break;
    }

    if (mVelocityTracker != nullptr) {
        mVelocityTracker->addMovement(*vtev);
    }
    vtev->recycle();
    return true;
}

bool NestedScrollView::shouldAbsorb(EdgeEffect* edgeEffect, int velocity) const{
    if (velocity > 0) {
        return true;
    }
    const float distance = edgeEffect->getDistance() * getHeight();

    // This is flinging without the spring, so let's see if it will fling past the overscroll
    const float flingDistance = getSplineFlingDistance(-velocity);

    return flingDistance < distance;
}

float NestedScrollView::getSplineFlingDistance(int velocity) const{
    const double l = std::log(INFLEXION * std::abs(velocity) / (SCROLL_FRICTION * mPhysicalCoeff));
    const double decelMinusOne = DECELERATION_RATE - 1.0;
    return (float) (SCROLL_FRICTION * mPhysicalCoeff
            * std::exp(DECELERATION_RATE / decelMinusOne * l));
}

bool NestedScrollView::edgeEffectFling(int velocityY) {
    bool consumed = true;
    if (mEdgeGlowTop->getDistance() != 0) {
        if(shouldAbsorb(mEdgeGlowTop,velocityY)){
            mEdgeGlowTop->onAbsorb(velocityY);
        }else{
            fling(-velocityY);
        }
    } else if (mEdgeGlowBottom->getDistance() != 0) {
        if(shouldAbsorb(mEdgeGlowBottom,-velocityY)){
            mEdgeGlowBottom->onAbsorb(-velocityY);
        }else{
            fling(-velocityY);
        }
    } else {
        consumed = false;
    }
    return consumed;
}

bool NestedScrollView::stopGlowAnimations(MotionEvent& e) {
    bool stopped = false;
    if (mEdgeGlowTop->getDistance() != 0) {
        mEdgeGlowTop->onPullDistance(0, e.getX() / getWidth());
        stopped = true;
    }
    if (mEdgeGlowBottom->getDistance() != 0) {
        mEdgeGlowBottom->onPullDistance(0, 1 - e.getX() / getWidth());
        stopped = true;
    }
    return stopped;
}

void NestedScrollView::onSecondaryPointerUp(MotionEvent& ev) {
    int pointerIndex = ev.getActionIndex();
    int pointerId = ev.getPointerId(pointerIndex);
    if (pointerId == mActivePointerId) {
        // This was our active pointer going up. Choose a new
        // active pointer and adjust accordingly.
        // TODO: Make this decision more intelligent.
        int newPointerIndex = pointerIndex == 0 ? 1 : 0;
        mLastMotionY = (int) ev.getY(newPointerIndex);
        mActivePointerId = ev.getPointerId(newPointerIndex);
        if (mVelocityTracker != nullptr) {
            mVelocityTracker->clear();
        }
    }
}

bool NestedScrollView::onGenericMotionEvent(MotionEvent& event) {
    if (event.getAction() == MotionEvent::ACTION_SCROLL && !mIsBeingDragged) {
        float verticalScroll;
        int x;
        int axis;

        if ((event.getSource() & InputDevice::SOURCE_CLASS_POINTER) != 0) {
            verticalScroll = event.getAxisValue(MotionEvent::AXIS_VSCROLL);
            x = (int) event.getX();
            axis = MotionEvent::AXIS_VSCROLL;
        } else if ((event.getSource() & InputDevice::SOURCE_ROTARY_ENCODER) != 0) {
            verticalScroll = event.getAxisValue(MotionEvent::AXIS_SCROLL);
            // Since a Wear rotary event doesn't have a true X and we want to support proper
            // overscroll animations, we put the x at the center of the screen.
            x = getWidth() / 2;
            axis = MotionEvent::AXIS_SCROLL;
        } else {
            verticalScroll = 0;
            x = 0;
            axis = 0;
        }

        if (verticalScroll != 0) {
            // Rotary and Mouse scrolls are inverted from a touch scroll.
            const int invertedDelta = (int) (verticalScroll * getVerticalScrollFactorCompat());

            const bool isSourceMouse = (event.getSource() & InputDevice::SOURCE_MOUSE) != 0;

            scrollBy(-invertedDelta, axis, &event, x, View::TYPE_NON_TOUCH, isSourceMouse);
            if (axis != 0) {
                mDifferentialMotionFlingController->onMotionEvent(event, axis);
            }

            return true;
        }
    }
    return false;
}

float NestedScrollView::getVerticalScrollFactorCompat() {
    if (mVerticalScrollFactor == 0) {
        // AOSP reads ?android:attr/listPreferredItemHeight from the theme; fall
        // back to 1.f when the attr/theme/metrics are unavailable.
        Context* context = getContext();
        // AOSP resolves ?android:attr/listPreferredItemHeight straight from its framework
        // attr id (com.android.internal.R.attr.listPreferredItemHeight == 0x0101004d).
        // CDROID's R::attr::listPreferredItemHeight is that same constant — use it directly
        // rather than a runtime name lookup (getId hardcodes type=id and misses; getIdentifier
        // works but needlessly re-resolves a compile-time constant).
        const int attr = R::attr::listPreferredItemHeight;
        TypedValue tv;
        if (context && context->getTheme().resolveAttribute(attr, &tv, true) &&
            tv.type == TypedValue::TYPE_DIMENSION) {
            mVerticalScrollFactor = tv.complexToDimension(context->getResources().getDisplayMetrics());
        }
        if (mVerticalScrollFactor == 0) mVerticalScrollFactor = 1.f;
    }
    return mVerticalScrollFactor;
}

void NestedScrollView::onOverScrolled(int scrollX, int scrollY, bool clampedX, bool clampedY) {
    FrameLayout::scrollTo(scrollX, scrollY);
}

bool NestedScrollView::overScrollBy(int deltaX, int deltaY,int scrollX, int scrollY,
        int scrollRangeX, int scrollRangeY, int maxOverScrollX, int maxOverScrollY,  bool isTouchEvent) {
    const int overScrollMode = getOverScrollMode();
    const bool canScrollHorizontal =
            computeHorizontalScrollRange() > computeHorizontalScrollExtent();
    const bool canScrollVertical =
            computeVerticalScrollRange() > computeVerticalScrollExtent();
    const bool overScrollHorizontal = overScrollMode == View::OVER_SCROLL_ALWAYS
            || (overScrollMode == View::OVER_SCROLL_IF_CONTENT_SCROLLS && canScrollHorizontal);
    const bool overScrollVertical = overScrollMode == View::OVER_SCROLL_ALWAYS
            || (overScrollMode == View::OVER_SCROLL_IF_CONTENT_SCROLLS && canScrollVertical);

    int newScrollX = scrollX + deltaX;
    if (!overScrollHorizontal) {
        maxOverScrollX = 0;
    }

    int newScrollY = scrollY + deltaY;
    if (!overScrollVertical) {
        maxOverScrollY = 0;
    }

    // Clamp values if at the limits and record
    const int left = -maxOverScrollX;
    const int right = maxOverScrollX + scrollRangeX;
    const int top = -maxOverScrollY;
    const int bottom = maxOverScrollY + scrollRangeY;

    bool clampedX = false;
    if (newScrollX > right) {
        newScrollX = right;
        clampedX = true;
    } else if (newScrollX < left) {
        newScrollX = left;
        clampedX = true;
    }

    bool clampedY = false;
    if (newScrollY > bottom) {
        newScrollY = bottom;
        clampedY = true;
    } else if (newScrollY < top) {
        newScrollY = top;
        clampedY = true;
    }

    if (clampedY && !hasNestedScrollingParent(View::TYPE_NON_TOUCH)) {
        mScroller->springBack(newScrollX, newScrollY, 0, 0, 0, getScrollRange());
    }

    onOverScrolled(newScrollX, newScrollY, clampedX, clampedY);

    return clampedX || clampedY;
}

int NestedScrollView::getScrollRange() {
    int scrollRange = 0;
    if (getChildCount() > 0) {
        View* child = getChildAt(0);
        NestedScrollView::LayoutParams* lp = (LayoutParams*) child->getLayoutParams();
        const int childSize = child->getHeight() + lp->topMargin + lp->bottomMargin;
        const int parentSpace = getHeight() - getPaddingTop() - getPaddingBottom();
        scrollRange = std::max(0, childSize - parentSpace);
    }
    return scrollRange;
}

View* NestedScrollView::findFocusableViewInBounds(bool topFocus, int top, int bottom) {

    std::vector<View*> focusables = getFocusables(View::FOCUS_FORWARD);
    View* focusCandidate = nullptr;

    /*
     * A fully contained focusable is one where its top is below the bound's
     * top, and its bottom is above the bound's bottom. A partially
     * contained focusable is one where some part of it is within the
     * bounds, but it also has some part that is not within bounds.  A fully contained
     * focusable is preferred to a partially contained focusable.
     */
    bool foundFullyContainedFocusable = false;

    int count = focusables.size();
    for (int i = 0; i < count; i++) {
        View* view = focusables.at(i);
        const int viewTop = view->getTop();
        const int viewBottom = view->getBottom();

        if (top < viewBottom && viewTop < bottom) {
            /*
             * the focusable is in the target area, it is a candidate for
             * focusing
             */

            bool viewIsFullyContained = (top < viewTop) && (viewBottom < bottom);

            if (focusCandidate == nullptr) {
                /* No candidate, take this one */
                focusCandidate = view;
                foundFullyContainedFocusable = viewIsFullyContained;
            } else {
                bool viewIsCloserToBoundary = (topFocus && viewTop < focusCandidate->getTop())
                                || (!topFocus && viewBottom > focusCandidate->getBottom());

                if (foundFullyContainedFocusable) {
                    if (viewIsFullyContained && viewIsCloserToBoundary) {
                        /*
                         * We're dealing with only fully contained views, so
                         * it has to be closer to the boundary to beat our
                         * candidate
                         */
                        focusCandidate = view;
                    }
                } else {
                    if (viewIsFullyContained) {
                        /* Any fully contained view beats a partially contained view */
                        focusCandidate = view;
                        foundFullyContainedFocusable = true;
                    } else if (viewIsCloserToBoundary) {
                        /*
                         * Partially contained view beats another partially
                         * contained view if it's closer
                         */
                        focusCandidate = view;
                    }
                }
            }
        }
    }

    return focusCandidate;
}

bool NestedScrollView::pageScroll(int direction) {
    const bool down = direction == View::FOCUS_DOWN;
    const int height = getHeight();

    if (down) {
        mTempRect.top = getScrollY() + height;
        const int count = getChildCount();
        if (count > 0) {
            View* view = getChildAt(count - 1);
            NestedScrollView::LayoutParams* lp = (LayoutParams*) view->getLayoutParams();
            int bottom = view->getBottom() + lp->bottomMargin + getPaddingBottom();
            if (mTempRect.top + height > bottom) {
                mTempRect.top = bottom - height;
            }
        }
    } else {
        mTempRect.top = getScrollY() - height;
        if (mTempRect.top < 0) {
            mTempRect.top = 0;
        }
    }
    mTempRect.height=height;

    return scrollAndFocus(direction, mTempRect.top, mTempRect.bottom());
}

bool NestedScrollView::fullScroll(int direction) {
    const bool down = direction == View::FOCUS_DOWN;
    const int height = getHeight();

    mTempRect.top = 0;
    mTempRect.height = height;

    if (down) {
        const int count = getChildCount();
        if (count > 0) {
            View* view = getChildAt(count - 1);
            NestedScrollView::LayoutParams* lp = (LayoutParams*) view->getLayoutParams();
	        mTempRect.top = view->getBottom() + lp->bottomMargin + getPaddingBottom() -height;
        }
    }

    return scrollAndFocus(direction, mTempRect.top, mTempRect.bottom());
}

bool NestedScrollView::scrollAndFocus(int direction, int top, int bottom) {
    bool handled = true;

    const int height = getHeight();
    const int containerTop = getScrollY();
    const int containerBottom = containerTop + height;
    const bool up = direction == View::FOCUS_UP;

    View* newFocused = findFocusableViewInBounds(up, top, bottom);
    if (newFocused == nullptr) {
        newFocused = this;
    }

    if (top >= containerTop && bottom <= containerBottom) {
        handled = false;
    } else {
        int delta = up ? (top - containerTop) : (bottom - containerBottom);
        doScrollY(delta);
    }

    if (newFocused != findFocus()) newFocused->requestFocus(direction);

    return handled;
}

bool NestedScrollView::arrowScroll(int direction) {
    View* currentFocused = findFocus();
    if (currentFocused == this) currentFocused = nullptr;

    View* nextFocused = FocusFinder::getInstance().findNextFocus(this, currentFocused, direction);

    const int maxJump = getMaxScrollAmount();

    if (nextFocused != nullptr && isWithinDeltaOfScreen(nextFocused, maxJump, getHeight())) {
        nextFocused->getDrawingRect(mTempRect);
        offsetDescendantRectToMyCoords(nextFocused, mTempRect);
        int scrollDelta = computeScrollDeltaToGetChildRectOnScreen(mTempRect);
        doScrollY(scrollDelta);
        nextFocused->requestFocus(direction);
    } else {
        // no new focus
        int scrollDelta = maxJump;

        if (direction == View::FOCUS_UP && getScrollY() < scrollDelta) {
            scrollDelta = getScrollY();
        } else if (direction == View::FOCUS_DOWN) {
            if (getChildCount() > 0) {
                View* child = getChildAt(0);
                NestedScrollView::LayoutParams* lp = (LayoutParams*) child->getLayoutParams();
                const int daBottom = child->getBottom() + lp->bottomMargin;
                const int screenBottom = getScrollY() + getHeight() - getPaddingBottom();
                scrollDelta = std::min(daBottom - screenBottom, maxJump);
            }
        }
        if (scrollDelta == 0) {
            return false;
        }
        doScrollY(direction == View::FOCUS_DOWN ? scrollDelta : -scrollDelta);
    }

    if (currentFocused != nullptr && currentFocused->isFocused()
            && isOffScreen(currentFocused)) {
        // previously focused item still has focus and is off screen, give
        // it up (take it back to ourselves)
        // (also, need to temporarily force FOCUS_BEFORE_DESCENDANTS so we are
        // sure to
        // get it)
        const int descendantFocusability = getDescendantFocusability();  // save
        setDescendantFocusability(ViewGroup::FOCUS_BEFORE_DESCENDANTS);
        requestFocus();
        setDescendantFocusability(descendantFocusability);  // restore
    }
    return true;
}

bool NestedScrollView::isOffScreen(View* descendant) {
    return !isWithinDeltaOfScreen(descendant, 0, getHeight());
}

bool NestedScrollView::isWithinDeltaOfScreen(View* descendant, int delta, int height) {
    descendant->getDrawingRect(mTempRect);
    offsetDescendantRectToMyCoords(descendant, mTempRect);

    return (mTempRect.bottom() + delta) >= getScrollY()
            && (mTempRect.top - delta) <= (getScrollY() + height);
}

void NestedScrollView::doScrollY(int delta) {
    if (delta != 0) {
        if (mSmoothScrollingEnabled) {
            smoothScrollBy(0, delta);
        } else {
            scrollBy(0, delta);
        }
    }
}

void NestedScrollView::smoothScrollBy(int dx, int dy) {
    smoothScrollBy(dx, dy, DEFAULT_SMOOTH_SCROLL_DURATION, false);
}

void NestedScrollView::smoothScrollBy(int dx, int dy, int scrollDurationMs) {
    smoothScrollBy(dx, dy, scrollDurationMs, false);
}

void NestedScrollView::smoothScrollBy(int dx, int dy, int scrollDurationMs, bool withNestedScrolling) {
    if (getChildCount() == 0) {
        // Nothing to do.
        return;
    }
    const int64_t duration = AnimationUtils::currentAnimationTimeMillis() - mLastScroll;
    if (duration > ANIMATED_SCROLL_GAP) {
        View* child = getChildAt(0);
        const NestedScrollView::LayoutParams* lp = (LayoutParams*) child->getLayoutParams();
        const int childSize = child->getHeight() + lp->topMargin + lp->bottomMargin;
        const int parentSpace = getHeight() - getPaddingTop() - getPaddingBottom();
        const int scrollY = getScrollY();
        const int maxY = std::max(0, childSize - parentSpace);
        dy = std::max(0, std::min(scrollY + dy, maxY)) - scrollY;
        mScroller->startScroll(getScrollX(), scrollY, 0, dy, scrollDurationMs);
        runAnimatedScroll(withNestedScrolling);
    } else {
        if (!mScroller->isFinished()) {
            abortAnimatedScroll();
        }
        scrollBy(dx, dy);
    }
    mLastScroll = AnimationUtils::currentAnimationTimeMillis();
}

void NestedScrollView::smoothScrollTo(int x, int y) {
    smoothScrollTo(x, y, DEFAULT_SMOOTH_SCROLL_DURATION, false);
}

void NestedScrollView::smoothScrollTo(int x, int y, int scrollDurationMs) {
    smoothScrollTo(x, y, scrollDurationMs, false);
}

void NestedScrollView::smoothScrollTo(int x, int y, int scrollDurationMs, bool withNestedScrolling) {
    smoothScrollBy(x - getScrollX(), y - getScrollY(), scrollDurationMs, withNestedScrolling);
}

int NestedScrollView::computeVerticalScrollRange() {
    const int parentSpace = getHeight() - getPaddingBottom() - getPaddingTop();
    if (getChildCount() == 0) {
        return parentSpace;
    }

    View* child = getChildAt(0);
    const NestedScrollView::LayoutParams* lp = (LayoutParams*) child->getLayoutParams();
    int scrollRange = child->getBottom() + lp->bottomMargin;
    const int scrollY = getScrollY();
    const int overscrollBottom = std::max(0, scrollRange - parentSpace);
    if (scrollY < 0) {
        scrollRange -= scrollY;
    } else if (scrollY > overscrollBottom) {
        scrollRange += scrollY - overscrollBottom;
    }

    return scrollRange;
}

int NestedScrollView::computeVerticalScrollOffset() {
    return std::max(0, FrameLayout::computeVerticalScrollOffset());
}

int NestedScrollView::computeVerticalScrollExtent() {
    return FrameLayout::computeVerticalScrollExtent();
}

int NestedScrollView::computeHorizontalScrollRange() {
    return FrameLayout::computeHorizontalScrollRange();
}

int NestedScrollView::computeHorizontalScrollOffset() {
    return FrameLayout::computeHorizontalScrollOffset();
}

int NestedScrollView::computeHorizontalScrollExtent() {
    return FrameLayout::computeHorizontalScrollExtent();
}

void NestedScrollView::measureChild(View* child, int parentWidthMeasureSpec,  int parentHeightMeasureSpec) {
    const ViewGroup::LayoutParams* lp = child->getLayoutParams();

    const int childWidthMeasureSpec = getChildMeasureSpec(parentWidthMeasureSpec, getPaddingLeft()
            + getPaddingRight(), lp->width);

    const int childHeightMeasureSpec = MeasureSpec::makeMeasureSpec(0, MeasureSpec::UNSPECIFIED);

    child->measure(childWidthMeasureSpec, childHeightMeasureSpec);
}

void NestedScrollView::measureChildWithMargins(View* child, int parentWidthMeasureSpec, int widthUsed,
        int parentHeightMeasureSpec, int heightUsed) {
    const MarginLayoutParams* lp = (const MarginLayoutParams*) child->getLayoutParams();

    const int childWidthMeasureSpec = getChildMeasureSpec(parentWidthMeasureSpec,
            getPaddingLeft() + getPaddingRight() + lp->leftMargin + lp->rightMargin + widthUsed,
            lp->width);
    const int childHeightMeasureSpec = MeasureSpec::makeMeasureSpec(
            lp->topMargin + lp->bottomMargin, MeasureSpec::UNSPECIFIED);

    child->measure(childWidthMeasureSpec, childHeightMeasureSpec);
}

void NestedScrollView::computeScroll() {
    if (mScroller->isFinished()) {
        return;
    }

    mScroller->computeScrollOffset();
    const int y = mScroller->getCurrY();
    int unconsumed = consumeFlingInVerticalStretch(y - mLastScrollerY);
    mLastScrollerY = y;

    // Nested Scrolling Pre Pass
    mScrollConsumed[1] = 0;
    dispatchNestedPreScroll(0, unconsumed, mScrollConsumed, nullptr, View::TYPE_NON_TOUCH);
    unconsumed -= mScrollConsumed[1];

    const int range = getScrollRange();

    if (unconsumed != 0) {
        // Internal Scroll
        const int oldScrollY = getScrollY();
        overScrollBy(0, unconsumed, getScrollX(), oldScrollY, 0, range, 0, 0, false);
        const int scrolledByMe = getScrollY() - oldScrollY;
        unconsumed -= scrolledByMe;

        // Nested Scrolling Post Pass
        mScrollConsumed[1] = 0;
        dispatchNestedScroll(0, scrolledByMe, 0, unconsumed, mScrollOffset,
                View::TYPE_NON_TOUCH, mScrollConsumed);
        unconsumed -= mScrollConsumed[1];
    }

    if (unconsumed != 0) {
        const int mode = getOverScrollMode();
        const bool canOverscroll = mode == View::OVER_SCROLL_ALWAYS
                || (mode == View::OVER_SCROLL_IF_CONTENT_SCROLLS && range > 0);
        if (canOverscroll) {
            if (unconsumed < 0) {
                if (mEdgeGlowTop->isFinished()) {
                    mEdgeGlowTop->onAbsorb((int) mScroller->getCurrVelocity());
                }
            } else {
                if (mEdgeGlowBottom->isFinished()) {
                    mEdgeGlowBottom->onAbsorb((int) mScroller->getCurrVelocity());
                }
            }
        }
        abortAnimatedScroll();
    }

    if (!mScroller->isFinished()) {
        this->postInvalidateOnAnimation();
    } else {
        stopNestedScroll(View::TYPE_NON_TOUCH);
    }
}

int NestedScrollView::consumeFlingInVerticalStretch(int unconsumedY) {
    const int height = getHeight();
    if (unconsumedY > 0 && mEdgeGlowTop->getDistance() != 0.f) {
        const float deltaDistance = -unconsumedY * FLING_DESTRENTCH_FACTOR / height;
        const int consumed = (int) std::lround(-height / FLING_DESTRENTCH_FACTOR
                * mEdgeGlowTop->onPullDistance(deltaDistance, 0.5f));
        if (consumed != unconsumedY) {
            mEdgeGlowTop->finish();
        }
        return unconsumedY - consumed;
    }
    if (unconsumedY < 0 && mEdgeGlowBottom->getDistance() != 0.f) {
        const float deltaDistance = unconsumedY * FLING_DESTRENTCH_FACTOR / height;
        const int consumed = (int) std::lround(height / FLING_DESTRENTCH_FACTOR
                * mEdgeGlowBottom->onPullDistance(deltaDistance, 0.5f));
        if (consumed != unconsumedY) {
            mEdgeGlowBottom->finish();
        }
        return unconsumedY - consumed;
    }
    return unconsumedY;
}

void NestedScrollView::abortAnimatedScroll() {
    mScroller->abortAnimation();
    stopNestedScroll(View::TYPE_NON_TOUCH);
}

void NestedScrollView::scrollToChild(View* child) {
    child->getDrawingRect(mTempRect);

    /* Offset from child's local coordinates to ScrollView coordinates */
    offsetDescendantRectToMyCoords(child, mTempRect);

    const int scrollDelta = computeScrollDeltaToGetChildRectOnScreen(mTempRect);

    if (scrollDelta != 0) {
        scrollBy(0, scrollDelta);
    }
}

bool NestedScrollView::scrollToChildRect(const Rect& rect, bool immediate) {
    const int delta = computeScrollDeltaToGetChildRectOnScreen(rect);
    const bool scroll = delta != 0;
    if (scroll) {
        if (immediate) {
            scrollBy(0, delta);
        } else {
            smoothScrollBy(0, delta);
        }
    }
    return scroll;
}

int NestedScrollView::computeScrollDeltaToGetChildRectOnScreen(Rect rect) {
    if (getChildCount() == 0) return 0;

    int height = getHeight();
    int screenTop = getScrollY();
    int screenBottom = screenTop + height;
    int actualScreenBottom = screenBottom;

    int fadingEdge = getVerticalFadingEdgeLength();

    // TODO: screenTop should be incremented by fadingEdge * getTopFadingEdgeStrength (but for
    // the target scroll distance).
    // leave room for top fading edge as long as rect isn't at very top
    if (rect.top > 0) {
        screenTop += fadingEdge;
    }

    // TODO: screenBottom should be decremented by fadingEdge * getBottomFadingEdgeStrength (but
    // for the target scroll distance).
    // leave room for bottom fading edge as long as rect isn't at very bottom
    View* child = getChildAt(0);
    NestedScrollView::LayoutParams* lp = (LayoutParams*) child->getLayoutParams();
    if (rect.bottom() < child->getHeight() + lp->topMargin + lp->bottomMargin) {
        screenBottom -= fadingEdge;
    }

    int scrollYDelta = 0;

    if (rect.bottom() > screenBottom && rect.top > screenTop) {
        // need to move down to get it in view: move down just enough so
        // that the entire rectangle is in view (or at least the first
        // screen size chunk).

        if (rect.height > height) {
            // just enough to get screen size chunk on
            scrollYDelta += (rect.top - screenTop);
        } else {
            // get entire rect at bottom of screen
            scrollYDelta += (rect.bottom() - screenBottom);
        }

        // make sure we aren't scrolling beyond the end of our content
        int bottom = child->getBottom() + lp->bottomMargin;
        int distanceToBottom = bottom - actualScreenBottom;
        scrollYDelta = std::min(scrollYDelta, distanceToBottom);

    } else if (rect.top < screenTop && rect.bottom() < screenBottom) {
        // need to move up to get it in view: move up just enough so that
        // entire rectangle is in view (or at least the first screen
        // size chunk of it).

        if (rect.height > height) {
            // screen size chunk
            scrollYDelta -= (screenBottom - rect.bottom());
        } else {
            // entire rect at top
            scrollYDelta -= (screenTop - rect.top);
        }

        // make sure we aren't scrolling any further than the top our content
        scrollYDelta = std::max(scrollYDelta, -getScrollY());
    }
    return scrollYDelta;
}

void NestedScrollView::requestChildFocus(View* child, View* focused) {
    if (!mIsLayoutDirty) {
        scrollToChild(focused);
    } else {
        // The child may not be laid out yet, we can't compute the scroll yet
        mChildToScrollTo = focused;
    }
    FrameLayout::requestChildFocus(child, focused);
}

bool NestedScrollView::onRequestFocusInDescendants(int direction,Rect* previouslyFocusedRect) {

    // convert from forward / backward notation to up / down / left / right
    // (ugh).
    if (direction == View::FOCUS_FORWARD) {
        direction = View::FOCUS_DOWN;
    } else if (direction == View::FOCUS_BACKWARD) {
        direction = View::FOCUS_UP;
    }

    View* nextFocus = previouslyFocusedRect == nullptr
            ? FocusFinder::getInstance().findNextFocus(this, nullptr, direction)
            : FocusFinder::getInstance().findNextFocusFromRect(
                    this, previouslyFocusedRect, direction);

    if (nextFocus == nullptr) {
        return false;
    }

    if (isOffScreen(nextFocus)) {
        return false;
    }

    return nextFocus->requestFocus(direction, previouslyFocusedRect);
}

bool NestedScrollView::requestChildRectangleOnScreen(View* child, Rect rectangle, bool immediate) {
    // offset into coordinate space of this scroll view
    rectangle.offset(child->getLeft() - child->getScrollX(),
            child->getTop() - child->getScrollY());

    return scrollToChildRect(rectangle, immediate);
}

void NestedScrollView::requestLayout() {
    mIsLayoutDirty = true;
    FrameLayout::requestLayout();
}

void NestedScrollView::onLayout(bool changed, int l, int t, int width, int height) {
    FrameLayout::onLayout(changed, l, t, width, height);
    mIsLayoutDirty = false;
    // Give a child focus if it needs it
    if (mChildToScrollTo != nullptr && isViewDescendantOf(mChildToScrollTo, this)) {
        scrollToChild(mChildToScrollTo);
    }
    mChildToScrollTo = nullptr;

    if (!mIsLaidOut) {
        // If there is a saved state, scroll to the position saved in that state.
        if (mSavedState != nullptr) {
            scrollTo(getScrollX(), mSavedState->scrollPosition);
            mSavedState = nullptr;
        } // mScrollY default value is "0"

        // Make sure current scrollY position falls into the scroll range.  If it doesn't,
        // scroll such that it does.
        int childSize = 0;
        if (getChildCount() > 0) {
            View* child = getChildAt(0);
            NestedScrollView::LayoutParams* lp = (LayoutParams*) child->getLayoutParams();
            childSize = child->getMeasuredHeight() + lp->topMargin + lp->bottomMargin;
        }
        int parentSpace = height - getPaddingTop() - getPaddingBottom();
        int currentScrollY = getScrollY();
        int newScrollY = clamp(currentScrollY, parentSpace, childSize);
        if (newScrollY != currentScrollY) {
            scrollTo(getScrollX(), newScrollY);
        }
    }

    // Calling this with the present values causes it to re-claim them
    scrollTo(getScrollX(), getScrollY());
    mIsLaidOut = true;
}

void NestedScrollView::onAttachedToWindow() {
    FrameLayout::onAttachedToWindow();

    mIsLaidOut = false;
}

void NestedScrollView::onSizeChanged(int w, int h, int oldw, int oldh) {
    FrameLayout::onSizeChanged(w, h, oldw, oldh);

    View* currentFocused = findFocus();
    if (nullptr == currentFocused || this == currentFocused) {
        return;
    }

    // If the currently-focused view was visible on the screen when the
    // screen was at the old height, then scroll the screen to make that
    // view visible with the new screen height.
    if (isWithinDeltaOfScreen(currentFocused, 0, oldh)) {
        currentFocused->getDrawingRect(mTempRect);
        offsetDescendantRectToMyCoords(currentFocused, mTempRect);
        int scrollDelta = computeScrollDeltaToGetChildRectOnScreen(mTempRect);
        doScrollY(scrollDelta);
    }
}

bool NestedScrollView::isViewDescendantOf(View* child, View* parent) {
    if (child == parent) {
        return true;
    }

    ViewGroup* theParent = child->getParent();
    return /*(theParent instanceof ViewGroup) &&*/ isViewDescendantOf((View*) theParent, parent);
}

void NestedScrollView::fling(int velocityY) {
    if (getChildCount() > 0) {
        startNestedScroll(View::SCROLL_AXIS_VERTICAL, View::TYPE_NON_TOUCH);
        mScroller->fling(getScrollX(), getScrollY(), // start
                0, velocityY, // velocities
                0, 0, // x
                INT_MIN, INT_MAX, // y
                0, 0); // overscroll
        mLastScrollerY = getScrollY();
        LOGV("mLastScrollerY=%d",mLastScrollerY);
        this->postInvalidateOnAnimation();
    }
}

void NestedScrollView::flingWithNestedDispatch(int velocityY) {
    const int scrollY = getScrollY();
    const bool canFling = (scrollY > 0 || velocityY > 0)
            && (scrollY < getScrollRange() || velocityY < 0);
    if (!dispatchNestedPreFling(0, velocityY)) {
         dispatchNestedFling(0, velocityY, canFling);
         fling(velocityY);
    }
}

void NestedScrollView::endDrag() {
    mIsBeingDragged = false;

    recycleVelocityTracker();
    stopNestedScroll(View::TYPE_TOUCH);

    if (mEdgeGlowTop != nullptr) {
        mEdgeGlowTop->onRelease();
        mEdgeGlowBottom->onRelease();
    }
}

void NestedScrollView::scrollTo(int x, int y) {
    // we rely on the fact the View.scrollBy calls scrollTo.
    if (getChildCount() > 0) {
        View* child = getChildAt(0);
        NestedScrollView::LayoutParams* lp = (LayoutParams*) child->getLayoutParams();
        int parentSpaceHorizontal = getWidth() - getPaddingLeft() - getPaddingRight();
        int childSizeHorizontal = child->getWidth() + lp->leftMargin + lp->rightMargin;
        int parentSpaceVertical = getHeight() - getPaddingTop() - getPaddingBottom();
        int childSizeVertical = child->getHeight() + lp->topMargin + lp->bottomMargin;
        x = clamp(x, parentSpaceHorizontal, childSizeHorizontal);
        y = clamp(y, parentSpaceVertical, childSizeVertical);
        if (x != getScrollX() || y != getScrollY()) {
            FrameLayout::scrollTo(x, y);
        }
    }
}

void NestedScrollView::ensureGlows() {
    if (getOverScrollMode() != View::OVER_SCROLL_NEVER) {
        if (mEdgeGlowTop == nullptr) {
            Context* context = getContext();
            mEdgeGlowTop = new EdgeEffect(context);
            mEdgeGlowBottom = new EdgeEffect(context);
        }
    } else {
        delete mEdgeGlowTop;
        delete mEdgeGlowBottom;
        mEdgeGlowTop = nullptr;
        mEdgeGlowBottom = nullptr;
    }
}

/* AOSP 31+ TYPE_STRETCH overscroll (see ScrollView for the mechanism note:
 * canvas translation, EdgeEffect-driven, damped like EdgeEffect.draw()).
 * No overScrollMode gate here: androidx NestedScrollView has no
 * shouldDisplayEdgeEffects; its visual path is ungated (NSV.java draw()
 * checks isFinished() only) and distance only accumulates when the
 * canOverScroll()-gated feeding allowed it. */
float NestedScrollView::getOverscrollStretchOffset() {
    if (mEdgeGlowTop == nullptr || mEdgeGlowBottom == nullptr) return 0;
    if (mEdgeGlowTop->getCurrentEdgeEffectBehavior() != EdgeEffect::TYPE_STRETCH) return 0;
    if (!mEdgeGlowTop->isFinished() && mEdgeGlowTop->getDistance() > 0)
        return mEdgeGlowTop->dampStretchVector(mEdgeGlowTop->getDistance()) * getHeight();
    if (!mEdgeGlowBottom->isFinished() && mEdgeGlowBottom->getDistance() > 0)
        return -mEdgeGlowBottom->dampStretchVector(mEdgeGlowBottom->getDistance()) * getHeight();
    return 0;
}

void NestedScrollView::dispatchDraw(Canvas& canvas) {
    const float stretch = getOverscrollStretchOffset();
    if (stretch != 0) {
        canvas.save();
        canvas.translate(0, stretch);
        FrameLayout::dispatchDraw(canvas);
        canvas.restore();
        /* postInvalidateOnAnimation (not invalidate): this runs inside the
         * draw pass; post- is the safe scheduling form. */
        postInvalidateOnAnimation();
    } else {
        FrameLayout::dispatchDraw(canvas);
    }
}

void NestedScrollView::draw(Canvas& canvas) {
    FrameLayout::draw(canvas);
    if (mEdgeGlowTop != nullptr) {
        int scrollY = getScrollY();
        if (!mEdgeGlowTop->isFinished()) {
            int width = getWidth();
            int height = getHeight();
            int xTranslation = 0;
            int yTranslation = std::min(0, scrollY);
            canvas.save();
            if (Build::VERSION::SDK_INT < Build::VERSION_CODES::LOLLIPOP || getClipToPadding()) {
                width -= getPaddingLeft() + getPaddingRight();
                xTranslation += getPaddingLeft();
            }
            if (Build::VERSION::SDK_INT >= Build::VERSION_CODES::LOLLIPOP && getClipToPadding()) {
                height -= getPaddingTop() + getPaddingBottom();
                yTranslation += getPaddingTop();
            }
            canvas.translate(xTranslation, yTranslation);
            mEdgeGlowTop->setSize(width, height);
            if (mEdgeGlowTop->draw(canvas)) {
                this->postInvalidateOnAnimation();
            }
            canvas.restore();
        }
        if (!mEdgeGlowBottom->isFinished()) {
            int width = getWidth();
            int height = getHeight();
            int xTranslation = 0;
            int yTranslation = std::max(getScrollRange(), scrollY) + height;
            canvas.save();
            if (Build::VERSION::SDK_INT < Build::VERSION_CODES::LOLLIPOP || getClipToPadding()) {
                width -= getPaddingLeft() + getPaddingRight();
                xTranslation += getPaddingLeft();
            }
            if (Build::VERSION::SDK_INT >= Build::VERSION_CODES::LOLLIPOP && getClipToPadding()) {
                height -= getPaddingTop() + getPaddingBottom();
                yTranslation -= getPaddingBottom();
            }
            canvas.translate(xTranslation - width, yTranslation);
            canvas.translate(width, 0);
            canvas.rotate_degrees(180);
            canvas.translate(-width, 0);
            mEdgeGlowBottom->setSize(width, height);
            if (mEdgeGlowBottom->draw(canvas)) {
                this->postInvalidateOnAnimation();
            }
            canvas.restore();
        }
    }
}

int NestedScrollView::clamp(int n, int my, int child) {
    if (my >= child || n < 0) {
        /* my >= child is this case:
         *                    |--------------- me ---------------|
         *     |------ child ------|
         * or
         *     |--------------- me ---------------|
         *            |------ child ------|
         * or
         *     |--------------- me ---------------|
         *                                  |------ child ------|
         *
         * n < 0 is this case:
         *     |------ me ------|
         *                    |-------- child --------|
         *     |-- mScrollX --|
         */
        return 0;
    }
    if ((my + n) > child) {
        /* this case:
         *                    |------ me ------|
         *     |------ child ------|
         *     |-- mScrollX --|
         */
        return child - my;
    }
    return n;
}

Parcelable* NestedScrollView::onSaveInstanceState() {
    Parcelable* superState = FrameLayout::onSaveInstanceState();
    SavedState* ss = new SavedState(superState);
    ss->scrollPosition = getScrollY();
    return ss;
}

void NestedScrollView::onRestoreInstanceState(Parcelable& state) {
    SavedState* ss = dynamic_cast<SavedState*>(&state);
    if (ss == nullptr) {
        FrameLayout::onRestoreInstanceState(state);
        return;
    }
    FrameLayout::onRestoreInstanceState(*ss->getSuperState());
    mSavedState = ss;
    requestLayout();
}

bool NestedScrollView::canOverScroll() {
    const int mode = getOverScrollMode();
    return mode == View::OVER_SCROLL_ALWAYS
            || (mode == View::OVER_SCROLL_IF_CONTENT_SCROLLS && getScrollRange() > 0);
}

HapticScrollFeedbackProvider* NestedScrollView::getScrollFeedbackProvider() {
    if (mScrollFeedbackProvider == nullptr) {
        mScrollFeedbackProvider = new HapticScrollFeedbackProvider(this);
    }
    return mScrollFeedbackProvider;
}

void NestedScrollView::initializeTouchDrag(int lastMotionY, int activePointerId) {
    mLastMotionY = lastMotionY;
    mActivePointerId = activePointerId;
    startNestedScroll(View::SCROLL_AXIS_VERTICAL, View::TYPE_TOUCH);
}

void NestedScrollView::endTouchDrag() {
    mActivePointerId = INVALID_POINTER;
    mIsBeingDragged = false;
    recycleVelocityTracker();
    stopNestedScroll(View::TYPE_TOUCH);
    if (mEdgeGlowTop != nullptr) {
        mEdgeGlowTop->onRelease();
    }
    if (mEdgeGlowBottom != nullptr) {
        mEdgeGlowBottom->onRelease();
    }
}

void NestedScrollView::runAnimatedScroll(bool participateInNestedScrolling) {
    if (participateInNestedScrolling) {
        startNestedScroll(View::SCROLL_AXIS_VERTICAL, View::TYPE_NON_TOUCH);
    } else {
        stopNestedScroll(View::TYPE_NON_TOUCH);
    }
    mLastScrollerY = getScrollY();
    postInvalidateOnAnimation();
}

int NestedScrollView::releaseVerticalGlow(int deltaY, float x) {
    float consumed = 0;
    float displacement = x / getWidth();
    float pullDistance = (float) deltaY / getHeight();
    if (mEdgeGlowTop->getDistance() != 0.f) {
        consumed = -mEdgeGlowTop->onPullDistance(-pullDistance, displacement);
        if (mEdgeGlowTop->getDistance() == 0.f) {
            mEdgeGlowTop->onRelease();
        }
    } else if (mEdgeGlowBottom->getDistance() != 0.f) {
        consumed = mEdgeGlowBottom->onPullDistance(pullDistance, 1 - displacement);
        if (mEdgeGlowBottom->getDistance() == 0.f) {
            mEdgeGlowBottom->onRelease();
        }
    }
    int pixelsConsumed = (int) std::lround(consumed * getHeight());
    if (pixelsConsumed != 0) {
        invalidate();
    }
    return pixelsConsumed;
}

int NestedScrollView::scrollBy(int verticalScrollDistance, int x, int touchType,
        bool isSourceMouseOrKeyboard) {
    return scrollBy(verticalScrollDistance, /*verticalScrollAxis=*/-1, nullptr, x, touchType,
            isSourceMouseOrKeyboard);
}

int NestedScrollView::scrollBy(int verticalScrollDistance, int verticalScrollAxis,
        MotionEvent* ev, int x, int touchType, bool isSourceMouseOrKeyboard) {
    int totalScrollOffset = 0;

    // Starts nested scrolling for non-touch events (mouse scroll wheel, rotary button, etc.).
    if (touchType == View::TYPE_NON_TOUCH) {
        startNestedScroll(View::SCROLL_AXIS_VERTICAL, touchType);
    }

    // Dispatches scrolling delta amount available to parent (to consume what it needs).
    if (dispatchNestedPreScroll(0, verticalScrollDistance, mScrollConsumed, mScrollOffset,
            touchType)) {
        // Deducts the scroll amount consumed by the parent. Nested scroll only works with Y.
        verticalScrollDistance -= mScrollConsumed[1];
        totalScrollOffset += mScrollOffset[1];
    }

    // Retrieves the scroll y position (top of this view) and the scroll Y range.
    const int initialScrollY = getScrollY();
    const int scrollRangeY = getScrollRange();

    // Overscroll adds animations at the top/bottom when scrolling beyond bounds. Not used with
    // a mouse.
    bool canOverscroll = canOverScroll() && !isSourceMouseOrKeyboard;

    // Scrolls content in the current View, but clamps it if it goes too far.
    bool hitScrollBarrier = overScrollBy(0, verticalScrollDistance, getScrollX(), initialScrollY,
            0, scrollRangeY, 0, 0, true) && !hasNestedScrollingParent(touchType);

    // The position may have been adjusted in the previous call, so we must revise our values.
    const int scrollYDelta = getScrollY() - initialScrollY;
    if (ev != nullptr && scrollYDelta != 0) {
        getScrollFeedbackProvider()->onScrollProgress(ev->getDeviceId(), ev->getSource(),
                verticalScrollAxis, scrollYDelta);
    }
    const int unconsumedY = verticalScrollDistance - scrollYDelta;

    // Reset the Y consumed scroll to zero
    mScrollConsumed[1] = 0;

    // Dispatch the unconsumed delta Y to the children to consume.
    dispatchNestedScroll(0, scrollYDelta, 0, unconsumedY, mScrollOffset, touchType,
            mScrollConsumed);

    totalScrollOffset += mScrollOffset[1];

    // Handle overscroll of the children.
    verticalScrollDistance -= mScrollConsumed[1];
    int newScrollY = initialScrollY + verticalScrollDistance;

    if (newScrollY < 0) {
        if (canOverscroll) {
            mEdgeGlowTop->onPullDistance((float) -verticalScrollDistance / getHeight(),
                    (float) x / getWidth());
            if (ev != nullptr) {
                getScrollFeedbackProvider()->onScrollLimit(ev->getDeviceId(), ev->getSource(),
                        verticalScrollAxis, /*isStart=*/true);
            }
            if (!mEdgeGlowBottom->isFinished()) {
                mEdgeGlowBottom->onRelease();
            }
        }
    } else if (newScrollY > scrollRangeY) {
        if (canOverscroll) {
            mEdgeGlowBottom->onPullDistance((float) verticalScrollDistance / getHeight(),
                    1.f - ((float) x / getWidth()));
            if (ev != nullptr) {
                getScrollFeedbackProvider()->onScrollLimit(ev->getDeviceId(), ev->getSource(),
                        verticalScrollAxis, /*isStart=*/false);
            }
            if (!mEdgeGlowTop->isFinished()) {
                mEdgeGlowTop->onRelease();
            }
        }
    }

    if (!mEdgeGlowTop->isFinished() || !mEdgeGlowBottom->isFinished()) {
        postInvalidateOnAnimation();
        hitScrollBarrier = false;
    }

    if (hitScrollBarrier && (touchType == View::TYPE_TOUCH)) {
        // Break our velocity if we hit a scroll barrier.
        if (mVelocityTracker != nullptr) {
            mVelocityTracker->clear();
        }
    }

    // Ends nested scrolling for non-touch events.
    if (touchType == View::TYPE_NON_TOUCH) {
        stopNestedScroll(touchType);
        // Required for scrolling with Rotary Device stretch top/bottom to work properly
        mEdgeGlowTop->onRelease();
        mEdgeGlowBottom->onRelease();
    }

    return totalScrollOffset;
}

// androidx NestedScrollView: the a11y surface is identical in shape to the
// framework ScrollView twin (already ported) — page-height scroll actions,
// scrollable flag with directional actions, event scroll bounds.
bool NestedScrollView::performAccessibilityActionInternal(int action, Bundle* arguments) {
    if (FrameLayout::performAccessibilityActionInternal(action, arguments)) {
        return true;
    }
    if (!isEnabled()) {
        return false;
    }
    switch (action) {
    case AccessibilityNodeInfo::ACTION_SCROLL_FORWARD:
    case internal::R::id::accessibilityActionScrollDown: {
        const int viewportHeight = getHeight() - mPaddingBottom - mPaddingTop;
        const int targetScrollY = std::min(mScrollY + viewportHeight, getScrollRange());
        if (targetScrollY != mScrollY) {
            smoothScrollTo(0, targetScrollY);
            return true;
        }
        return false;
    }
    case AccessibilityNodeInfo::ACTION_SCROLL_BACKWARD:
    case internal::R::id::accessibilityActionScrollUp: {
        const int viewportHeight = getHeight() - mPaddingBottom - mPaddingTop;
        const int targetScrollY = std::max(mScrollY - viewportHeight, 0);
        if (targetScrollY != mScrollY) {
            smoothScrollTo(0, targetScrollY);
            return true;
        }
        return false;
    }
    }
    return false;
}

void NestedScrollView::onInitializeAccessibilityNodeInfoInternal(AccessibilityNodeInfo& info) {
    FrameLayout::onInitializeAccessibilityNodeInfoInternal(info);
    if (isEnabled()) {
        const int scrollRange = getScrollRange();
        if (scrollRange > 0) {
            info.setScrollable(true);
            if (mScrollY > 0) {
                info.addAction(AccessibilityNodeInfo::ACTION_SCROLL_BACKWARD);
                info.addAction(&AccessibilityNodeInfo::AccessibilityAction::ACTION_SCROLL_UP);
            }
            if (mScrollY < scrollRange) {
                info.addAction(AccessibilityNodeInfo::ACTION_SCROLL_FORWARD);
                info.addAction(&AccessibilityNodeInfo::AccessibilityAction::ACTION_SCROLL_DOWN);
            }
        }
    }
}

void NestedScrollView::onInitializeAccessibilityEventInternal(AccessibilityEvent& event) {
    FrameLayout::onInitializeAccessibilityEventInternal(event);
    const bool scrollable = getScrollRange() > 0;
    event.setScrollable(scrollable);
    event.setScrollX(mScrollX);
    event.setScrollY(mScrollY);
    event.setMaxScrollX(mScrollX);
    event.setMaxScrollY(getScrollRange());
}

std::string NestedScrollView::getAccessibilityClassName() const {
    return "NestedScrollView";
}
}/*endof namespace*/
