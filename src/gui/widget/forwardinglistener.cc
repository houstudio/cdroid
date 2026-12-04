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
#include <widget/forwardinglistener.h>
#include <widget/dropdownlistview.h>
#include <cdlog.h>
namespace cdroid{

ForwardingListener::ForwardingListener(View* src){
    mSrc = src;
    mForwarding = false;
    src->setLongClickable(true);
    /* AOSP's ForwardingListener implements OnAttachStateChangeListener
     * itself (this IS the listener, removed in onViewDetachedFromWindow).
     * The port wraps the callbacks — they must live in a MEMBER so the
     * registration keeps a matchable identity: the previous local
     * temporary carried a one-shot mID nobody could ever remove
     * (+93 stranded copies per sweep, 11-05 attach13 ledger). */
    mAttachStateListener.onViewAttachedToWindow  = [this](View&v){onViewAttachedToWindow(v);};
    mAttachStateListener.onViewDetachedFromWindow= [this](View&v){onViewDetachedFromWindow(v);};
    src->addOnAttachStateChangeListener(mAttachStateListener);

    mScaledTouchSlop = ViewConfiguration::get(src->getContext()).getScaledTouchSlop();
    mTapTimeout = ViewConfiguration::getTapTimeout();
    /* AOSP's two inner Runnables pin the SOURCE view for GC while they sit in
     * its queue (ForwardingListener.java:60-110); the no-GC counterpart is
     * the source's own base View liveness handle — it covers the src's death
     * (and every same-lifetime owner: Spinner/ActionMenuItemView/
     * OverflowMenuButton hold the listener themselves). The LISTENER's death
     * is a mixed-ownership window PopupMenu has: the listener belongs to the
     * menu while the src is the app's anchor view, so a deleted menu leaves
     * queued entries that would dispatch onLongPress() through a freed
     * listener while the src flag still reads true — that window is closed
     * by the dtor pulls below (the one place src-alive AND attached makes
     * removeCallbacks able to reach the real queue). The detach pull stays
     * as belt. */
    auto srcAlive = src->getAliveFlag();
    mDisallowIntercept =[this, srcAlive](){
        auto flag = srcAlive.lock();
        if (!flag || !*flag) return;
        ViewGroup* parent = mSrc->getParent();
        if (parent != nullptr) {
            parent->requestDisallowInterceptTouchEvent(true);
        }
    };
    mTriggerLongPress = [this, srcAlive](){
        auto flag = srcAlive.lock();
        if (!flag || !*flag) return;
        onLongPress();
    };
    // Use a medium-press timeout. Halfway between tap and long-press.
    mLongPressTimeout = (mTapTimeout + ViewConfiguration::getLongPressTimeout()) / 2;
}

ForwardingListener::~ForwardingListener() {
    /* The registration on mSrc outlives nobody: drop it so the view never
     * holds lambdas capturing a dead this. Pull the two queued posts too
     * (neighbor-review finding): the closures dereference THIS LISTENER
     * (mSrc read / virtual onLongPress), and PopupMenu's mixed ownership
     * (listener=menu's, src=app's anchor) makes listener-death-while-src-
     * alive reachable — src flag passes, freed listener faults. In that
     * window the src is alive and attached, so these pulls reach the real
     * queue; in every other order the srcAlive guard already covers it. */
    if (mSrc != nullptr) {
        mSrc->removeOnAttachStateChangeListener(mAttachStateListener);
        mSrc->removeCallbacks(mDisallowIntercept);
        mSrc->removeCallbacks(mTriggerLongPress);
    }
}

bool ForwardingListener::onTouch(View& v, MotionEvent& event){
    const bool wasForwarding = mForwarding;
    bool forwarding;
    if (wasForwarding) {
        forwarding = onTouchForwarded(event) || !onForwardingStopped();
    } else {
        forwarding = onTouchObserved(event) && onForwardingStarted();
        if (forwarding) {
            // Make sure we cancel any ongoing source event stream.
            const int64_t now = SystemClock::uptimeMillis();
            MotionEvent* e = MotionEvent::obtain(now, now, MotionEvent::ACTION_CANCEL,0.0f, 0.0f, 0);
            mSrc->onTouchEvent(*e);
            e->recycle();
        }
    }
    mForwarding = forwarding;
    return forwarding || wasForwarding;
}

void ForwardingListener::onViewAttachedToWindow(View& v){
}

void ForwardingListener::onViewDetachedFromWindow(View&v){
    mForwarding = false;
    mActivePointerId = MotionEvent::INVALID_POINTER_ID;
    // AOSP: the listener (this) is removed when the source detaches. The
    // detach dispatch iterates a snapshot — self-removal is safe.
    v.removeOnAttachStateChangeListener(mAttachStateListener);

    if (mDisallowIntercept != nullptr) {
        mSrc->removeCallbacks(mDisallowIntercept);
    }
}

bool ForwardingListener::onForwardingStarted() {
    ShowableListMenu popup = getPopup();
    if (popup.isShowing && !popup.isShowing()) {
        popup.show();
    }
    return true;
}

bool ForwardingListener::onForwardingStopped() {
    ShowableListMenu popup = getPopup();
    if (popup.isShowing && popup.isShowing()) {
        popup.dismiss();
    }
    return true;
}

bool ForwardingListener::onTouchObserved(MotionEvent& srcEvent){
    View* src = mSrc;
    if (!src->isEnabled()) {
        return false;
    }
    int activePointerIndex = -1;
    const int actionMasked = srcEvent.getActionMasked();
    switch (actionMasked) {
    case MotionEvent::ACTION_DOWN:
         mActivePointerId = srcEvent.getPointerId(0);
         src->postDelayed(mDisallowIntercept, mTapTimeout);
         src->postDelayed(mTriggerLongPress, mLongPressTimeout);
         break;
     case MotionEvent::ACTION_MOVE:
         activePointerIndex = srcEvent.findPointerIndex(mActivePointerId);
         if (activePointerIndex >= 0) {
             const float x = srcEvent.getX(activePointerIndex);
             const float y = srcEvent.getY(activePointerIndex);
             // Has the pointer moved outside of the view?
             if (!src->pointInView(x, y, mScaledTouchSlop)) {
                 clearCallbacks();
                 // Don't let the parent intercept our events.
                 src->getParent()->requestDisallowInterceptTouchEvent(true);
                 return true;
             }
         }
         break;
     case MotionEvent::ACTION_CANCEL:
     case MotionEvent::ACTION_UP:
         clearCallbacks();
         break;
     }
     return false;
}

void ForwardingListener::clearCallbacks() {
    if (mTriggerLongPress) {
        mSrc->removeCallbacks(mTriggerLongPress);
    }

    if (mDisallowIntercept) {
        mSrc->removeCallbacks(mDisallowIntercept);
    }
}

void ForwardingListener::onLongPress() {
    clearCallbacks();
    LOGD("%p",this);
    if (!mSrc->isEnabled() || mSrc->isLongClickable()) {
        // Ignore long-press if the view is disabled or has its own
        // handler.
        return;
    }

    if (!onForwardingStarted()) {
        return;
    }

     // Don't let the parent intercept our events.
    mSrc->getParent()->requestDisallowInterceptTouchEvent(true);

    // Make sure we cancel any ongoing source event stream.
    const int64_t now = SystemClock::uptimeMillis();
    MotionEvent* e = MotionEvent::obtain(now, now, MotionEvent::ACTION_CANCEL, 0, 0, 0);
    mSrc->onTouchEvent(*e);
    e->recycle();
    mForwarding = true;
}

bool ForwardingListener::onTouchForwarded(MotionEvent& srcEvent){
    ShowableListMenu popup = getPopup();
    if (popup.isShowing == nullptr || !popup.isShowing()) {
        return false;
    }

    DropDownListView* dst = (DropDownListView*) popup.getListView();
    if (dst == nullptr || !dst->isShown()) {
        return false;
    }

    // Convert event to destination-local coordinates.
    MotionEvent* dstEvent = MotionEvent::obtainNoHistory(srcEvent);
    mSrc->toGlobalMotionEvent(*dstEvent);
    dst->toLocalMotionEvent(*dstEvent);

    // Forward converted event to destination view, then recycle it.
    const bool handled = dst->onForwardedEvent(*dstEvent, mActivePointerId);
    dstEvent->recycle();

     // Always cancel forwarding when the touch stream ends.
    const int action = srcEvent.getActionMasked();
    bool keepForwarding = action != MotionEvent::ACTION_UP
             && action != MotionEvent::ACTION_CANCEL;
    return handled && keepForwarding;
}

}
