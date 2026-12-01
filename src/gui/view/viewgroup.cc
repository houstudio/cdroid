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
#include <view/viewgroup.h>
#include <core/cdroidefs.h>   // CDROID_PUBLIC_API (framework_styleable.h is this TU's first cdroid header)
#include <widget/framework_styleable.h>
#include <view/focusfinder.h>
#include <view/accessibility/accessibilitymanager.h>
#include <animation/layouttransition.h>
#include <animation/layoutanimationcontroller.h>
#include <animation/property.h>   // childrenAlpha registry entry (bottom of this TU)
#include <transition/transitionmanager.h>
#include <porting/cdlog.h>
#include <core/systemclock.h>
#include <stdexcept>

#define CHILD_LEFT_INDEX 0
#define CHILD_TOP_INDEX  1

using namespace Cairo;
namespace cdroid {
using namespace cdroid::internal;

DECLARE_WIDGET2(ViewGroup, "android.view.ViewGroup");

class TouchTarget{
private:
    static TouchTarget* sRecycleBin;
    static int sRecycledCount;
public:
    enum{
        ALL_POINTER_IDS= -1,
        MAX_RECYCLED   = 32
    };
    View*child;
    int pointerIdBits;
    TouchTarget*next;
public:
    TouchTarget(){
        child= nullptr;
        next = nullptr;
        pointerIdBits = 0;
    }
    static TouchTarget*obtain(View*child,int pointerIdBits){
        TouchTarget*target;
        if(sRecycleBin==nullptr)
             target=new TouchTarget();
        else{
            target=sRecycleBin;
            sRecycleBin=target->next;
            sRecycledCount--;
            target->next=nullptr;
        }
        target->child = child;
        target->pointerIdBits = pointerIdBits;
        return target;
    }
    bool isRecycled()const{return child==nullptr;}
    void recycle(){
        if (sRecycledCount < MAX_RECYCLED) {
            next = sRecycleBin;
            sRecycleBin = this;
            sRecycledCount += 1;
        } else {
            next = nullptr;
        }
        child = nullptr;
    }
};

class HoverTarget {
private:
    static constexpr int MAX_RECYCLED = 32;
    static HoverTarget* sRecycleBin;
    static int sRecycledCount;
    HoverTarget()
        : child(nullptr), next(nullptr) {
        /* Java field zero-default: AOSP's empty private ctor relies on the
         * language null-defaulting every field. Without this the FRESH
         * obtain() path (pool empty) hands out a node with a garbage `next`
         * and the walk chains into random memory — the hover SEGV cluster.
         * TouchTarget() below has always done this. */
    }
public:
    // The hovered child view.
    View* child;
    // The next target in the target list.
    HoverTarget* next;

    static HoverTarget* obtain(View* child) {
        if (child == nullptr) {
            throw std::runtime_error("child must be non-null");
        }

        HoverTarget* target;
        if (sRecycleBin == nullptr) {
            target = new HoverTarget();
        } else {
            target = sRecycleBin;
            sRecycleBin = target->next;
            sRecycledCount--;
            target->next = nullptr;
        }
        target->child = child;
        return target;
    }

    void recycle() {
        if (child == nullptr) {
            throw std::runtime_error("already recycled once");
        }
        if (sRecycledCount < MAX_RECYCLED) {
            next = sRecycleBin;
            sRecycleBin = this;
            sRecycledCount += 1;
        } else {
            next = nullptr;
        }
        child = nullptr;
    }
};
TouchTarget*TouchTarget::sRecycleBin = nullptr;
HoverTarget*HoverTarget::sRecycleBin = nullptr;
int TouchTarget::sRecycledCount = 0;
int HoverTarget::sRecycledCount = 0;

ViewGroup::ViewGroup(Context*ctx)
    :ViewGroup(ctx,nullptr){}

ViewGroup::ViewGroup(Context*ctx,const AttributeSet* attrs):ViewGroup(ctx,attrs,0){
}

ViewGroup::ViewGroup(Context*ctx,const AttributeSet* attrs,int defStyleAttr):ViewGroup(ctx,attrs,defStyleAttr,0){
}

ViewGroup::ViewGroup(Context*ctx,const AttributeSet* attrs,int defStyleAttr,int defStyleRes):View(ctx,attrs,defStyleAttr,defStyleRes){
    initGroup();
    initFromAttributes(ctx,attrs);
}

void ViewGroup::initGroup(){
    // ViewGroup doesn't draw by default
    if (!isShowingLayoutBounds()) {
        setFlags(WILL_NOT_DRAW, DRAW_MASK);
    }
    mGroupFlags = FLAG_CLIP_CHILDREN;
    mGroupFlags|= FLAG_CLIP_TO_PADDING;
    mGroupFlags|= FLAG_ANIMATION_DONE;
    mGroupFlags|= FLAG_ANIMATION_CACHE;
    mGroupFlags|= FLAG_ALWAYS_DRAWN_WITH_CACHE;   // 36 initViewGroup (:729)
    mGroupFlags|= FLAG_SPLIT_MOTION_EVENTS;      // 36 initViewGroup (:730)
    mGroupFlags|= FOCUS_BEFORE_DESCENDANTS;
    //mGroupFlags!= FLAG_ALWAYS_DRAWN_WITH_CACHE;
    mLayoutMode = LAYOUT_MODE_UNDEFINED;
    mFocused      = nullptr;
    mTransition   = nullptr;
    mDefaultFocus = nullptr;
    mFocusedInCluster = nullptr;
    mFirstTouchTarget = nullptr;
    mFirstHoverTarget = nullptr;
    mCurrentDragChild = nullptr;
    mTooltipHoverTarget = nullptr;
    mCurrentDragStartEvent = nullptr;
    mAccessibilityFocusedHost  = nullptr;
    mLayoutAnimationController = nullptr;
    mHoveredSelf = false;
    mSuppressLayout  = false;
    mPointerCapture  = false;
    mIsInterestedInDrag = false;
    mTooltipHoveredSelf = false;
    mLayoutCalledWhileSuppressed = false;
    mChildCountWithTransientState= 0;
    mChildUnhandledKeyListeners  = 0;
    /* mInvalidRgn stays null here — lazily materialized (see viewgroup.h). */
    mChildTransformation = nullptr;
    mInvalidationTransformation = nullptr;
    mAccessibilityFocusedVirtualView = nullptr;
    mPersistentDrawingCache = PERSISTENT_SCROLLING_CACHE;
    setDescendantFocusability(FOCUS_BEFORE_DESCENDANTS);
    mChildren.reserve((int)ARRAY_INITIAL_CAPACITY);

    mLayoutTransitionListener.startTransition=[this](LayoutTransition&transition,
            ViewGroup*container,View*view,int transitionType){
         // We only care about disappearing items, since we need special logic to keep
         // those items visible after they've been 'removed'
         if(transitionType==LayoutTransition::DISAPPEARING)
             startViewTransition(view);
    };
    mLayoutTransitionListener.endTransition=[this](LayoutTransition&transition,
            ViewGroup*container,View*view,int transitionType){
         if(mLayoutCalledWhileSuppressed && !transition.isChangingLayout()){
              requestLayout();
              mLayoutCalledWhileSuppressed=false;
         }
         if(transitionType==LayoutTransition::DISAPPEARING && mTransitioningViews)
              endViewTransition(view);
    };
}

/* AOSP ViewGroup.java:388: the descendantFocusability attr's enum-index to
 * flag-constant mapping (beforeDescendants=0/afterDescendants=1/
 * blocksDescendants=2). */
static constexpr int DESCENDANT_FOCUSABILITY_FLAGS[] = {
    ViewGroup::FOCUS_BEFORE_DESCENDANTS, ViewGroup::FOCUS_AFTER_DESCENDANTS,
    ViewGroup::FOCUS_BLOCK_DESCENDANTS};

void ViewGroup::initFromAttributes(Context*ctx,const AttributeSet*atts){
    auto ta = ctx->obtainStyledAttributes(atts, R::styleable::ViewGroup);

    setClipChildren(true);
    setClipToPadding(true);
    setDescendantFocusability(FOCUS_BEFORE_DESCENDANTS);
    setLayoutMode(LAYOUT_MODE_UNDEFINED);

    if (ta) {
        for (size_t n = ta->getIndexCount(); n > 0; ) {
            size_t i = ta->getIndex(--n);
            switch (i) {
            case R::styleable::ViewGroup_clipChildren:          setClipChildren(ta->getBoolean(i, true)); break;
            case R::styleable::ViewGroup_clipToPadding:         setClipToPadding(ta->getBoolean(i, true)); break;
            case R::styleable::ViewGroup_layoutAnimation:       { const int r=ta->getResourceId(i,0); if(r) setLayoutAnimation(AnimationUtils::loadLayoutAnimation(ctx,r)); } break;
            case R::styleable::ViewGroup_descendantFocusability:
                /* AOSP ViewGroup.java:777 verbatim: the attr is an ENUM INDEX
                 * (aapt2 compiles beforeDescendants/afterDescendants/
                 * blocksDescendants to 0/1/2) and goes through the flags table
                 * to reach the real constants. The old raw-int pass fed the
                 * index straight to the setter and tripped its guard. */
                setDescendantFocusability(DESCENDANT_FOCUSABILITY_FLAGS[ta->getInt(i, 0)]);
                break;
            case R::styleable::ViewGroup_animateLayoutChanges:  if(ta->getBoolean(i,false)) setLayoutTransition(new LayoutTransition()); break;
            case R::styleable::ViewGroup_layoutMode:            setLayoutMode(ta->getInt(i, (int)LAYOUT_MODE_UNDEFINED)); break;
            case R::styleable::ViewGroup_addStatesFromChildren: setAddStatesFromChildren(ta->getBoolean(i, false)); break;
            case R::styleable::ViewGroup_splitMotionEvents:     setMotionEventSplittingEnabled(ta->getBoolean(i, false)); break;
            case R::styleable::ViewGroup_alwaysDrawnWithCache:  setAlwaysDrawnWithCacheEnabled(ta->getBoolean(i, false)); break;
            case R::styleable::ViewGroup_transitionGroup:       setTransitionGroup(ta->getBoolean(i, false)); break;
            case R::styleable::ViewGroup_touchscreenBlocksFocus: setTouchscreenBlocksFocus(ta->getBoolean(i, false)); break;
            default: break;
            }
        }
    }
}

ViewGroup::~ViewGroup() {
    // Cancel layout transitions before destroying children: in-flight
    // disappearing/changing animations would otherwise outlive their targets.
    // Unregister this group's routing FIRST so the cancellation cascade
    // (animator ends -> endTransition -> endViewTransition) cannot re-enter
    // the dying group — the dtor must not fire callbacks into itself.
    if (mTransition) mTransition->removeTransitionListener(mLayoutTransitionListener);
    delete mTransition;
    mTransition = nullptr;
    sweepDisappearingChildren();
    while(mChildren.size()){
        View*v = mChildren[0];
        removeViewAt(0);
        delete v;
    }
    // The removal loop above fires app-visible callbacks
    // (dispatchViewRemoved / onDetachedFromWindow) that may re-park an
    // animating view into THIS dying lot after the first sweep — cut those
    // late back-links too (the parked views escape the loop's delete because
    // removeFromArray already pulled them out of mChildren).
    sweepDisappearingChildren();
    mChildren.clear();
    delete mChildTransformation;
    delete mInvalidationTransformation;
    delete mLayoutAnimationController;
    // AOSP-nullable lazily-allocated lists: free the containers (their View
    // entries were all children, deleted above — except parked ones, which
    // are caller-owned and already swept).
    delete mTransitioningViews;
    mTransitioningViews = nullptr;
    delete mVisibilityChangingChildren;
    mVisibilityChangingChildren = nullptr;
    delete mDisappearingChildren;
    mDisappearingChildren = nullptr;
    delete mChildrenInterestedInDrag;
    mChildrenInterestedInDrag = nullptr;
    // Transient views are NOT in mChildren (addTransientView parks them in
    // their own lists with mParent == this) — the children loop above never
    // freed or unlinked them. Cut their back-link like the disappearing sweep
    // does: a surviving transient view whose ~View runs mParent->
    // removeViewInternal would virtual-call this freed group.
    if (mTransientViews != nullptr) {
        for (View* v : *mTransientViews) {
            if (v->mParent == this) v->mParent = nullptr;
        }
    }
    delete mTransientViews;
    mTransientViews = nullptr;
    delete mTransientIndices;
    mTransientIndices = nullptr;
}

// B1 no-GC counterpart: parked disappearing views are NOT owned by this group
// (they left mChildren when parked) — never delete them and never dispatch
// here. Cut every inbound link that would dangle once this group is freed:
// the parking back-link AND a surviving mParent (a LayoutTransition park
// keeps mParent == this; a later ~View would virtual-call the freed host via
// mParent->removeViewInternal before B1's unpark ever runs).
void ViewGroup::sweepDisappearingChildren() {
    if (mDisappearingChildren == nullptr) return;
    for (View* v : *mDisappearingChildren) {
        if (v->mDisappearingHost == this) v->mDisappearingHost = nullptr;
        if (v->mParent == this) v->mParent = nullptr;
    }
    mDisappearingChildren->clear();
}

bool ViewGroup::ensureTouchMode(bool){
    return false;
}

void ViewGroup::cancelAndClearTouchTargets(MotionEvent* event){
    if (mFirstTouchTarget==nullptr)return;
 
    const auto now = SystemClock::uptimeMillis();
    const bool syntheticEvent = (event==nullptr);
    if(event==nullptr){
        event = MotionEvent::obtain(now, now,MotionEvent::ACTION_CANCEL, 0.0f, 0.0f, 0);
        event->setAction(MotionEvent::ACTION_CANCEL);
        event->setSource(InputDevice::SOURCE_TOUCHSCREEN);
    }
    for (TouchTarget* target = mFirstTouchTarget; target ; target = target->next) {
        resetCancelNextUpFlag(target->child);
        dispatchTransformedTouchEvent(*event, true, target->child, target->pointerIdBits);
    }
    if(syntheticEvent)
        event->recycle();
    clearTouchTargets();
}

bool ViewGroup::dispatchTransformedTouchEvent(MotionEvent& event, bool cancel,
       View* child, int desiredPointerIdBits){
    bool handled = false;
    const int oldAction = event.getAction();

    if(cancel){
        event.setAction(MotionEvent::ACTION_CANCEL);
    }

    // Calculate the number of pointers to deliver.
    const int oldPointerIdBits = event.getPointerIdBits();
    int newPointerIdBits = oldPointerIdBits & desiredPointerIdBits;

    // If for some reason we ended up in an inconsistent state where it looks like we
    // might produce a non-cancel motion event with no pointers in it, then drop the event.
    // Make sure that we don't drop any cancel events.
    if (newPointerIdBits == 0) {
        if (event.getAction() != MotionEvent::ACTION_CANCEL) {
            goto DONE;//return false;
        } else {
            newPointerIdBits = oldPointerIdBits;
        }
    }

    // If the number of pointers is the same and we don't need to perform any fancy
    // irreversible transformations, then we can reuse the motion event for this
    // dispatch as long as we are careful to revert any changes we make.
    // Otherwise we need to make a copy.
    MotionEvent* transformedEvent;
    if (newPointerIdBits == oldPointerIdBits) {
        if ((child == nullptr) || child->hasIdentityMatrix()) {
            if (child == nullptr) {
                handled = View::dispatchTouchEvent(event);
            } else {
                const float offsetX = mScrollX - child->mLeft;
                const float offsetY = mScrollY - child->mTop;
                event.offsetLocation(offsetX, offsetY);
                handled = child->dispatchTouchEvent(event);
                event.offsetLocation(-offsetX, -offsetY);
            }
            goto DONE;//return handled;
        }
        transformedEvent = MotionEvent::obtain(event);
    } else {
        transformedEvent = event.split(newPointerIdBits);
    }

    // Perform any necessary transformations and dispatch.
    if (child == nullptr) {
        handled = View::dispatchTouchEvent(*transformedEvent);
    } else {
        const float offsetX = mScrollX - child->mLeft;
        const float offsetY = mScrollY - child->mTop;
        transformedEvent->offsetLocation(offsetX, offsetY);
        if (! child->hasIdentityMatrix()) {
            LOGV_IF(event.getAction()==MotionEvent::ACTION_DOWN,"xy=(%f,%f) , (%f,%f)",event.getX(),event.getY(),transformedEvent->getX(),transformedEvent->getY());
            transformedEvent->transform(child->getInverseMatrix());
            LOGV_IF(event.getAction()==MotionEvent::ACTION_DOWN,"XY=(%f,%f)",transformedEvent->getX(),transformedEvent->getY());
        }
        handled = child->dispatchTouchEvent(*transformedEvent);
    }
    // Done. 
    transformedEvent->recycle();
DONE:
    event.setAction(oldAction);
    return handled;
}

TouchTarget* ViewGroup::getTouchTarget(View* child) const{
    for (TouchTarget* target = mFirstTouchTarget; target ; target = target->next) {
        if (target->child == child) {
            return target;
        }
    }
    return nullptr;
}

TouchTarget* ViewGroup::addTouchTarget(View* child, int pointerIdBits) {
    TouchTarget* target = TouchTarget::obtain(child, pointerIdBits);
    target->next = mFirstTouchTarget;
    mFirstTouchTarget = target;
    return target;
}

void ViewGroup::resetTouchState() {
    clearTouchTargets();
    resetCancelNextUpFlag(this);
    mGroupFlags &= ~FLAG_DISALLOW_INTERCEPT;
    mNestedScrollAxes = SCROLL_AXIS_NONE;
}

bool ViewGroup::resetCancelNextUpFlag(View* view){
    if ((view->mPrivateFlags & PFLAG_CANCEL_NEXT_UP_EVENT) != 0) {
        view->mPrivateFlags &= ~PFLAG_CANCEL_NEXT_UP_EVENT;
        return true;
    }
    return false;
}

void ViewGroup::clearTouchTargets(){
    TouchTarget* target = mFirstTouchTarget;
    if (target != nullptr) {
        do {
            TouchTarget* next = target->next;
            target->recycle();
            target = next;
        } while (target != nullptr);
        mFirstTouchTarget = nullptr;
    }
}

void ViewGroup::removePointersFromTouchTargets(int pointerIdBits) {
    TouchTarget* predecessor = nullptr;
    TouchTarget* target = mFirstTouchTarget;
    while (target != nullptr) {
        TouchTarget* next = target->next;
        if ((target->pointerIdBits & pointerIdBits) != 0) {
            target->pointerIdBits &= ~pointerIdBits;
            if (target->pointerIdBits == 0) {
                if (predecessor == nullptr) mFirstTouchTarget = next;
                else    predecessor->next = next;
                target->recycle();
                target = next;
                continue;
            }
        }
        predecessor = target;
        target = next;
    }
}

void ViewGroup::cancelTouchTarget(View* view){
    TouchTarget* predecessor = nullptr;
    TouchTarget* target = mFirstTouchTarget;
    while (target != nullptr) {
        TouchTarget* next = target->next;
        if (target->child == view) {
            if (predecessor == nullptr) {
                mFirstTouchTarget = next;
            } else {
                predecessor->next = next;
            }
            target->recycle();
            const auto now = SystemClock::uptimeMillis();
            MotionEvent* event=MotionEvent::obtain(now, now, MotionEvent::ACTION_CANCEL, 0.0f, 0.0f, 0);
            event->setSource(InputDevice::SOURCE_TOUCHSCREEN);
            view->dispatchTouchEvent(*event);
            event->recycle();
            return;
        }
        predecessor = target;
        target = next;
    }
}

void ViewGroup::exitTooltipHoverTargets() {
    if (mTooltipHoveredSelf || mTooltipHoverTarget) {
        const auto now = SystemClock::uptimeMillis();
        MotionEvent* event = MotionEvent::obtain(now, now,
                MotionEvent::ACTION_HOVER_EXIT, 0.0f, 0.0f, 0);
        event->setSource(InputDevice::SOURCE_TOUCHSCREEN);
        dispatchTooltipHoverEvent(*event);
        event->recycle();
    }
}

bool ViewGroup::dispatchTooltipHoverEvent(MotionEvent& event) {
    const int action = event.getAction();
    View* newTarget = nullptr;
    const int childrenCount = mChildren.size();
    switch (action) {
    case MotionEvent::ACTION_HOVER_ENTER:
        break;

    case MotionEvent::ACTION_HOVER_MOVE:

        // Check what the child under the pointer says about the tooltip.
        if (childrenCount != 0) {
            const float x = event.getXDispatchLocation(0);
            const float y = event.getYDispatchLocation(0);

            std::vector<View*> preorderedList = buildOrderedChildList();
            const bool customOrder = preorderedList.size()==0 && isChildrenDrawingOrderEnabled();
            auto children = mChildren;
            for (int i = childrenCount - 1; i >= 0; i--) {
                const int childIndex = getAndVerifyPreorderedIndex(childrenCount, i, customOrder);
                View* child = getAndVerifyPreorderedView(preorderedList, children, childIndex);
                if (!child->canReceivePointerEvents()
                        || !isTransformedTouchPointInView(x, y, *child, nullptr)) {
                    continue;
                }
                if (dispatchTooltipHoverEvent(event, child)) {
                    newTarget = child;
                    break;
                }
            }
            preorderedList.clear();
        }

        if (mTooltipHoverTarget != newTarget) {
            if (mTooltipHoverTarget != nullptr) {
                event.setAction(MotionEvent::ACTION_HOVER_EXIT);
                mTooltipHoverTarget->dispatchTooltipHoverEvent(event);
                event.setAction(action);
            }
            mTooltipHoverTarget = newTarget;
        }

        if (mTooltipHoverTarget != nullptr) {
            if (mTooltipHoveredSelf) {
                mTooltipHoveredSelf = false;
                event.setAction(MotionEvent::ACTION_HOVER_EXIT);
                View::dispatchTooltipHoverEvent(event);
                event.setAction(action);
             }
             return true;
         }

         mTooltipHoveredSelf = View::dispatchTooltipHoverEvent(event);
         return mTooltipHoveredSelf;

    case MotionEvent::ACTION_HOVER_EXIT:
         if (mTooltipHoverTarget != nullptr) {
             mTooltipHoverTarget->dispatchTooltipHoverEvent(event);
             mTooltipHoverTarget = nullptr;
         } else if (mTooltipHoveredSelf) {
             View::dispatchTooltipHoverEvent(event);
             mTooltipHoveredSelf = false;
         }
         break;
    }
    return false;
}

bool ViewGroup::dispatchTooltipHoverEvent(MotionEvent& event, View* child) {
    bool result;
    if (!child->hasIdentityMatrix()) {
        MotionEvent* transformedEvent = getTransformedMotionEvent(event, child);
        result = child->dispatchTooltipHoverEvent(*transformedEvent);
        transformedEvent->recycle();
    } else {
        const float offsetX = mScrollX - child->mLeft;
        const float offsetY = mScrollY - child->mTop;
        event.offsetLocation(offsetX, offsetY);
        result = child->dispatchTooltipHoverEvent(event);
        event.offsetLocation(-offsetX, -offsetY);
    }
    return result;
}

bool ViewGroup::hasHoveredChild() const{
    return mFirstHoverTarget != nullptr;
}

// AOSP ViewGroup.onInitializeAccessibilityNodeInfoInternal: a container node
// lists its (a11y-included) children as node ids, so the tree is walkable via
// getChild(). With a provider the virtual tree replaces the real children.
void ViewGroup::onInitializeAccessibilityNodeInfoInternal(AccessibilityNodeInfo& info) {
    View::onInitializeAccessibilityNodeInfoInternal(info);
    if (getAccessibilityNodeProvider() != nullptr) {
        return;
    }
    if (mAttachInfo != nullptr) {
        std::vector<View*> childrenForAccessibility;
        addChildrenForAccessibility(childrenForAccessibility);
        const size_t childrenForAccessibilityCount = childrenForAccessibility.size();
        for (size_t i = 0; i < childrenForAccessibilityCount; i++) {
            info.addChildUnchecked(childrenForAccessibility.at(i));
        }
    }
}

void ViewGroup::addChildrenForAccessibility(std::vector<View*>& outChildren){
    if (getAccessibilityNodeProvider() != nullptr) {
        return;
    }
    ChildListForAccessibility* children = ChildListForAccessibility::obtain(this, true);
    const int childrenCount = children->getChildCount();
    for (int i = 0; i < childrenCount; i++) {
        View* child = children->getChildAt(i);
        if ((child->mViewFlags & VISIBILITY_MASK) == VISIBLE) {
            if (child->includeForAccessibility()) {
                outChildren.push_back(child);
            } else {
                child->addChildrenForAccessibility(outChildren);
            }
        }
    }
    children->recycle();
}

bool ViewGroup::pointInHoveredChild(MotionEvent& event) {
    if (mFirstHoverTarget) {
        return isTransformedTouchPointInView(event.getXDispatchLocation(0),
                event.getYDispatchLocation(0),*mFirstHoverTarget->child, nullptr);
    }
    return false;
}

void ViewGroup::exitHoverTargets(){
    if (mHoveredSelf || mFirstHoverTarget) {
        const auto now = SystemClock::uptimeMillis();
        MotionEvent* event = MotionEvent::obtain(now, now,
                MotionEvent::ACTION_HOVER_EXIT, 0.f, 0.f, 0);
        event->setSource(InputDevice::SOURCE_TOUCHSCREEN);
        dispatchHoverEvent(*event);
        event->recycle();
    }
}

void ViewGroup::cancelHoverTarget(View*view){
    HoverTarget* predecessor = nullptr;
    HoverTarget* target = mFirstHoverTarget;
    while (target != nullptr) {
        HoverTarget* next = target->next;
        if (target->child == view) {
            if (predecessor == nullptr) {
                mFirstHoverTarget = next;
            } else {
                predecessor->next = next;
            }
            target->recycle();

            const auto now = SystemClock::uptimeMillis();
            MotionEvent* event = MotionEvent::obtain(now, now,
                    MotionEvent::ACTION_HOVER_EXIT, 0.f, 0.f, 0);
            event->setSource(InputDevice::SOURCE_TOUCHSCREEN);
            view->dispatchHoverEvent(*event);
            event->recycle();
            return;
        }
        predecessor = target;
        target = next;
    }
}

bool ViewGroup::canViewReceivePointerEvents(View& child) {
    return (child.mViewFlags & VISIBILITY_MASK) == VISIBLE || child.getAnimation();
}

void ViewGroup::setOnHierarchyChangeListener(const OnHierarchyChangeListener& listener){
    if (!mOnHierarchyChangeListener) mOnHierarchyChangeListener.reset(new OnHierarchyChangeListener(listener));
    else *mOnHierarchyChangeListener = listener;
}

void ViewGroup::onViewAdded(View*v){
}

void ViewGroup::onViewRemoved(View*v){
}

void ViewGroup::clearCachedLayoutMode() {
    if (!hasBooleanFlag(FLAG_LAYOUT_MODE_WAS_EXPLICITLY_SET)) {
       mLayoutMode = LAYOUT_MODE_UNDEFINED;
    }
}

void ViewGroup::onAttachedToWindow() {
    View::onAttachedToWindow();
    clearCachedLayoutMode();
}

void ViewGroup::onDetachedFromWindow() {
    /* Drop borrowed hover targets before the subtree goes away. */
    mTooltipHoverTarget = nullptr;
    mTooltipHoveredSelf = false;
    View::onDetachedFromWindow();
    clearCachedLayoutMode();
}

bool ViewGroup::hasTransientState()const{
    return (mChildCountWithTransientState > 0) || View::hasTransientState();
}

void ViewGroup::dispatchAttachedToWindow(AttachInfo* info, int visibility){
     mGroupFlags |= FLAG_PREVENT_DISPATCH_ATTACHED_TO_WINDOW;
     View::dispatchAttachedToWindow(info, visibility);
     mGroupFlags &= ~FLAG_PREVENT_DISPATCH_ATTACHED_TO_WINDOW;

     for (View*child:mChildren){
         child->dispatchAttachedToWindow(info, combineVisibility(visibility, child->getVisibility()));
     }
     if (mTransientViews != nullptr) {
         // Index walk with re-validation (not a range-for): the virtual
         // dispatch below is app code and a re-entrant addTransientView
         // push_back can REALLOCATE this vector mid-loop.
         for (size_t i = 0; i < mTransientViews->size(); ) {
             View* view = (*mTransientViews)[i];
             view->dispatchAttachedToWindow(info, combineVisibility(visibility, view->getVisibility()));
             if (i < mTransientViews->size() && (*mTransientViews)[i] == view) {
                 ++i;
             }
         }
     }
}

void ViewGroup::dispatchScreenStateChanged(int screenState) {
    View::dispatchScreenStateChanged(screenState);
    for (auto child:mChildren) {
        child->dispatchScreenStateChanged(screenState);
    }
}

void ViewGroup::dispatchMovedToDisplay(Display& display, Configuration& config) {
    View::dispatchMovedToDisplay(display, config);

    for (auto child:mChildren) {
        child->dispatchMovedToDisplay(display, config);
    }
}

bool ViewGroup::dispatchPopulateAccessibilityEventInternal(AccessibilityEvent& event){
    bool handled = false;
    if (includeForAccessibility()) {
        handled = View::dispatchPopulateAccessibilityEventInternal(event);
        if (handled) {
            return handled;
        }
    }

    // Let our children have a shot in populating the event.
    // AOSP wraps this walk in try/finally to recycle the ChildList; the
    // port's early returns leaked the pooled list (and its holders).
    ChildListForAccessibility* children = ChildListForAccessibility::obtain(this, true);
    const int childCount = children->getChildCount();
    for (int i = 0; i < childCount; i++) {
        View* child = children->getChildAt(i);
        if ((child->mViewFlags & VISIBILITY_MASK) == VISIBLE) {
            handled = child->dispatchPopulateAccessibilityEvent(event);
            if (handled) {
                break;
            }
        }
    }
    children->recycle();

    return handled;
}

bool ViewGroup::dispatchGenericPointerEvent(MotionEvent& event) {
    // Send the event to the child under the pointer.
    const int childrenCount = (int)mChildren.size();
    if (childrenCount != 0) {
        const float x = event.getXDispatchLocation(0);
        const float y = event.getYDispatchLocation(0);
        std::vector<View*> preorderedList = buildOrderedChildList();
        bool customOrder = preorderedList.empty()  && isChildrenDrawingOrderEnabled();
        for (int i = childrenCount - 1; i >= 0; i--) {
            int childIndex = getAndVerifyPreorderedIndex(childrenCount, i, customOrder);
            View* child = getAndVerifyPreorderedView(preorderedList, mChildren, childIndex);
            if (!canViewReceivePointerEvents(*child)
                    || !isTransformedTouchPointInView(x, y, *child, nullptr)) {
                continue;
            }
            if (dispatchTransformedGenericPointerEvent(event, child)) {
                preorderedList.clear();
                return true;
            }
        }
        preorderedList.clear();
    }
    // No child handled the event.  Send it to this view group.
    return View::dispatchGenericPointerEvent(event);
}

bool ViewGroup::dispatchGenericFocusedEvent(MotionEvent&event){
    if ((mPrivateFlags & (PFLAG_FOCUSED | PFLAG_HAS_BOUNDS))
            == (PFLAG_FOCUSED | PFLAG_HAS_BOUNDS)) {
        return View::dispatchGenericFocusedEvent(event);
    } else if (mFocused && ((mFocused->mPrivateFlags & PFLAG_HAS_BOUNDS)
            == PFLAG_HAS_BOUNDS)) {
        return mFocused->dispatchGenericMotionEvent(event);
    }
    return false;
}

bool ViewGroup::dispatchTransformedGenericPointerEvent(MotionEvent& event, View* child) {
    bool handled = false;;
    if (!child->hasIdentityMatrix()) {
        MotionEvent* transformedEvent = getTransformedMotionEvent(event, child);
        handled = child->dispatchGenericMotionEvent(*transformedEvent);
        transformedEvent->recycle();
    } else {
        const float offsetX = mScrollX - child->mLeft;
        const float offsetY = mScrollY - child->mTop;
        event.offsetLocation(offsetX, offsetY);
        handled = child->dispatchGenericMotionEvent(event);
        event.offsetLocation(-offsetX, -offsetY);
    }
    return handled;
}

bool ViewGroup::dispatchUnhandledMove(View* focused, int direction){
    return mFocused && mFocused->dispatchUnhandledMove(focused, direction);
}

void ViewGroup::childHasTransientStateChanged(View* child, bool childHasTransientState){
    const bool oldHasTransientState = hasTransientState();
    if (childHasTransientState) {
        mChildCountWithTransientState++;
    } else {
        mChildCountWithTransientState--;
    }

    const bool newHasTransientState = hasTransientState();
    if (mParent  && (oldHasTransientState != newHasTransientState))
        mParent->childHasTransientStateChanged(this, newHasTransientState);
}

void ViewGroup::dispatchViewAdded(View*v){
    onViewAdded(v);
    if(mOnHierarchyChangeListener && mOnHierarchyChangeListener->onChildViewAdded){
        mOnHierarchyChangeListener->onChildViewAdded(*this,v);
    }
}

void ViewGroup::dispatchViewRemoved(View*v){
    onViewRemoved(v);
    if(mOnHierarchyChangeListener && mOnHierarchyChangeListener->onChildViewRemoved){
        mOnHierarchyChangeListener->onChildViewRemoved(*this,v);
    }
}

void ViewGroup::removeDetachedView(View* child, bool animate){
    if (mTransition)mTransition->removeChild(this, child);

    if (child == mFocused) child->clearFocus();
    if (child == mDefaultFocus) clearDefaultFocus(child);
    if (child == mFocusedInCluster) clearFocusedInCluster(child);

    child->clearAccessibilityFocus();

    cancelTouchTarget(child);
    cancelHoverTarget(child);

    if ((animate && child->getAnimation()) ||isViewTransitioning(child)){
        addDisappearingView(child);
    } else if (child->mAttachInfo != nullptr) {
        child->dispatchDetachedFromWindow();
    }

    if (child->hasTransientState()) childHasTransientStateChanged(child, false);

    dispatchViewRemoved(child);
}

void ViewGroup::detachViewFromParent(View* child){
    removeFromArray(indexOfChild(child));
}

void ViewGroup::detachViewFromParent(int index){
    removeFromArray(index);
}

void ViewGroup::detachViewsFromParent(int start, int count){
    removeFromArray(start, count);
}

void ViewGroup::removeFromArray(int index){
    if (!isViewTransitioning(mChildren[index])){
        mChildren[index]->mParent = nullptr;
    }
    if ( (index >= 0) && (index < mChildren.size()) ) {
        /*auto it=*/mChildren.erase(mChildren.begin()+index);
        //delete *it;cant delete here 
    } else {
        LOGE("IndexOutOfBounds %d",index);
    }
    if (mLastTouchDownIndex == index) {
        mLastTouchDownTime = 0;
        mLastTouchDownIndex = -1;
    } else if (mLastTouchDownIndex > index) {
        mLastTouchDownIndex--;
    }
}

void ViewGroup::removeFromArray(int start, int count){
    const int childrenCount = mChildren.size();

    start = std::max(0, start);
    const int end = std::min(childrenCount, start + count);

    if (start == end)  return;
    for (int i = start; i < end; i++) {
        mChildren[i]->mParent = nullptr;
        //Do not  delete mChildren[i];
        mChildren[i] = nullptr;
    }
    // Erase with the CLAMPED end: an over-wide count would run the iterator
    // range past vector end (UB) while the nulling loop above stayed clamped.
    mChildren.erase(mChildren.begin()+start, mChildren.begin()+end);
}

void ViewGroup::detachAllViewsFromParent(){
    const int count = mChildren.size();
    if (count <= 0) {
        return;
    }
    for (int i = count - 1; i >= 0; i--) {
        mChildren[i]->mParent = nullptr;
        mChildren[i] = nullptr;
    }
    mChildren.clear();
}

bool ViewGroup::addViewInLayout(View* child, int index,LayoutParams* params){
    return addViewInLayout(child, index, params, false);
}

bool ViewGroup::addViewInLayout(View* child, int index,LayoutParams* params,bool preventRequestLayout){
    if (child == nullptr) {
        LOGE("Cannot add a null child view to a ViewGroup");
        return false;
    }
    child->mParent = nullptr;
    addViewInner(child, index, params, preventRequestLayout);
    child->mPrivateFlags = (child->mPrivateFlags & ~PFLAG_DIRTY_MASK) | PFLAG_DRAWN;
    return true;
}

void ViewGroup::updateViewLayout(View* view, ViewGroup::LayoutParams* params){
    if (!checkLayoutParams(params)) {
        LOGE("Invalid LayoutParams supplied to ViewGroup %p", this);
        return;
    }
    if (view->mParent != this) {
        LOGE("Given view not a child of ViewGroup %p", this);
        return;
    }
    view->setLayoutParams(params);
}

void ViewGroup::addTransientView(View*view,int index){
    if (index < 0) {
        return;
    }

    LOGE_IF(view->mParent != nullptr,"The specified view already has a parent ",view->mParent);
    if (mTransientIndices == nullptr) {
        mTransientIndices = new std::vector<int>();
        mTransientViews = new std::vector<View*>();
    }
    const int oldSize = mTransientIndices->size();
    if (oldSize > 0) {
        int insertionIndex;
        for (insertionIndex = 0; insertionIndex < oldSize; ++insertionIndex) {
            if (index < mTransientIndices->at(insertionIndex)) {
                break;
            }
        }
        mTransientIndices->insert(mTransientIndices->begin()+insertionIndex, index);
        mTransientViews->insert(mTransientViews->begin()+insertionIndex, view);
    } else {
        mTransientIndices->push_back(index);
        mTransientViews->push_back(view);
    }
    view->mParent = this;
    if(mAttachInfo!=nullptr){
        view->dispatchAttachedToWindow(mAttachInfo, (mViewFlags&VISIBILITY_MASK));
    }
    invalidate(true);
}

void ViewGroup::removeTransientView(View*view){
    if (mTransientViews == nullptr) {
        return;
    }
    const int size = mTransientViews->size();
    for (int i = 0; i < size; ++i) {
        if (view == mTransientViews->at(i)) {
            mTransientViews->erase(mTransientViews->begin()+i);
            mTransientIndices->erase(mTransientIndices->begin()+i);
            view->mParent = nullptr;
            if (view->mAttachInfo != nullptr) {   // AOSP 4956 gate
                view->dispatchDetachedFromWindow();
            }
            invalidate(true);
            return;
        }
    }
}

int ViewGroup::getTransientViewCount() const{
    return mTransientIndices ? mTransientIndices->size() : 0;
}

int ViewGroup::getTransientViewIndex(int position) const{
    if (mTransientIndices == nullptr || (position < 0) || (position >= mTransientIndices->size())) {
        return -1;
    }
    return mTransientIndices->at(position);
}

View* ViewGroup::getTransientView(int position) const{
    if (mTransientViews == nullptr || (position < 0) || (position >= mTransientViews->size())) {
        return nullptr;
    }
    return mTransientViews->at(position);
}

void ViewGroup::addDisappearingView(View* v) {
    // AOSP allocates the lot lazily here (nullable ArrayList).
    if (mDisappearingChildren == nullptr) {
        mDisappearingChildren = new std::vector<View*>();
    }
    // B1 no-GC counterpart: park with the back-link. Invariant: (host set)
    // <=> (listed in that host's lot) — every unpark site below clears both.
    // Re-park while parked elsewhere (removed from a second host mid
    // exit-animation) unparks the previous host first; a same-host re-park
    // (removed again before the first exit animation drew its last frame) is
    // already parked — one view, one slot, so the death-time unpark can never
    // leave a stale duplicate behind.
    if (v->mDisappearingHost == this) {
        return;
    }
    if (v->mDisappearingHost != nullptr) {
        v->mDisappearingHost->unparkDisappearingView(v);
    }
    v->mDisappearingHost = this;
    mDisappearingChildren->push_back(v);
}

void ViewGroup::unparkDisappearingView(View* view) {
    if (mDisappearingChildren == nullptr) return;
    auto it = std::find(mDisappearingChildren->begin(), mDisappearingChildren->end(), view);
    if (it != mDisappearingChildren->end()) {
        mDisappearingChildren->erase(it);
    }
    if (view->mDisappearingHost == this) view->mDisappearingHost = nullptr;
}

void ViewGroup::clearDisappearingChildren() {
    // AOSP gates the whole body on the (nullable) lot — including the
    // trailing invalidate(), which a never-parked group must not pay.
    if (mDisappearingChildren == nullptr) return;
    // AOSP walks a captured count forward and clears at the end; the port
    // drains item by item (oldest first, matching AOSP's order) —
    // onDetachedFromWindow below is app code and may add or remove lot
    // entries mid-loop, which the fixed-count .at(i) walk would turn into an
    // out_of_range throw; entries parked mid-drain land at the back and are
    // processed last.
    while (!mDisappearingChildren->empty()) {
        View* view = mDisappearingChildren->front();
        mDisappearingChildren->erase(mDisappearingChildren->begin());  // take the slot first
        view->mDisappearingHost = nullptr;
        // A parked view already left mChildren; a LayoutTransition park keeps
        // mParent == this (removeFromArray skips it for transitioning views).
        // The view is detached and unparked now — leaving mParent set on a
        // view this group no longer draws would dangle once this group dies
        // (endViewTransition nulls it for the same reason, AOSP parity).
        if (view->mParent == this) view->mParent = nullptr;
        if (view->mAttachInfo!=nullptr){
            view->dispatchDetachedFromWindow();
        }
        view->clearAnimation();
    }
    invalidate();
}

void ViewGroup::startViewTransition(View* view){
    if (view->mParent == this){
        if (mTransitioningViews == nullptr) mTransitioningViews = new std::vector<View*>();
        mTransitioningViews->push_back(view);
    }
}

void ViewGroup::endViewTransition(View* view){
    // AOSP gates the whole body on mTransitioningViews != null.
    if (mTransitioningViews == nullptr) return;
    auto it = std::find(mTransitioningViews->begin(),mTransitioningViews->end(),view);
    if(it != mTransitioningViews->end()){
        mTransitioningViews->erase(it);
    }

    if (mDisappearingChildren != nullptr) {
        it = std::find(mDisappearingChildren->begin(),mDisappearingChildren->end(),view);
        if (it != mDisappearingChildren->end()) {
            mDisappearingChildren->erase(it);
            if (view->mDisappearingHost == this) view->mDisappearingHost = nullptr;

            const bool inVisibilityChanging = mVisibilityChangingChildren != nullptr
                    && std::find(mVisibilityChangingChildren->begin(),
                                 mVisibilityChangingChildren->end(), view)
                               != mVisibilityChangingChildren->end();
            if (inVisibilityChanging) {
                mVisibilityChangingChildren->erase(std::find(mVisibilityChangingChildren->begin(),
                        mVisibilityChangingChildren->end(), view));
            } else {
                if (view->mAttachInfo!=nullptr){
                    view->dispatchDetachedFromWindow();
                }
                if (view->mParent){
                    view->mParent = nullptr;
                }
            }
            invalidate();
        }
    }
}

void ViewGroup::finishAnimatingView(View* view, Animation* animation) {
    // CDROID (unlike android, which relies on GC) frees mCurrentAnimation inside
    // dispatchDetachedFromWindow()->onDetachedFromWindowInternal() and inside clearAnimation().
    // The android-original getFillAfter() check below would therefore dereference an Animation
    // already freed by the detach above, so cache the result before the detach runs.
    const bool clearForFillAfter = (animation && !animation->getFillAfter());

    if (mDisappearingChildren != nullptr) {
    auto it = std::find(mDisappearingChildren->begin(),mDisappearingChildren->end(),view);
    if (it != mDisappearingChildren->end()) {
        mDisappearingChildren->erase(it);
        if (view->mDisappearingHost == this) view->mDisappearingHost = nullptr;
        if (view->mAttachInfo!=nullptr){
            view->dispatchDetachedFromWindow();
        }
        view->clearAnimation();
        mGroupFlags |= FLAG_INVALIDATE_REQUIRED;
    }
    }

    if (clearForFillAfter) {
        view->clearAnimation();
    }

    if ((view->mPrivateFlags & PFLAG_ANIMATION_STARTED) == PFLAG_ANIMATION_STARTED) {
        view->onAnimationEnd();
        // Should be performed by onAnimationEnd() but this avoid an infinite loop,
        // so we'd rather be safe than sorry
        view->mPrivateFlags &= ~PFLAG_ANIMATION_STARTED;
        // Draw one more frame after the animation is done
        mGroupFlags |= FLAG_INVALIDATE_REQUIRED;
    }
}

void ViewGroup::dispatchInvalidateOnAnimation(View* view){
}

void ViewGroup::dispatchInvalidateRectOnAnimation(View*view,const Rect&rect){
}

void ViewGroup::dispatchInvalidateDelayed(View* view,long){
}

void ViewGroup::dispatchInvalidateRectDelayed(AttachInfo::InvalidateInfo*info,long){
    // Base default: no scheduling machinery, but the caller obtained the info
    // from the pool — hand it back (AOSP's GC made dropping it harmless).
    if (info != nullptr) info->recycle();
}

void ViewGroup::cancelInvalidate(View* view){
}

bool ViewGroup::isViewTransitioning(View* view)const{
    return  mTransitioningViews && std::find(mTransitioningViews->begin(),
            mTransitioningViews->end(), view) != mTransitioningViews->end();
}

void ViewGroup::onChildVisibilityChanged(View* child, int oldVisibility, int newVisibility){
    LOGV("view %p visibility %d->%d",child,oldVisibility, newVisibility);
    if (mTransition != nullptr) {
        if (newVisibility == VISIBLE) {
            mTransition->showChild(this, child, oldVisibility);
        } else {
            mTransition->hideChild(this, child, newVisibility);
            if ( isViewTransitioning(child) ){
                // Only track this on disappearing views - appearing views are already visible
                // and don't need special handling during drawChild()
                if (mVisibilityChangingChildren == nullptr)
                    mVisibilityChangingChildren = new std::vector<View*>();
                mVisibilityChangingChildren->push_back(child);
                addDisappearingView(child);
            }
        }
    }
    // in all cases, for drags
    if ((newVisibility == VISIBLE) && (mCurrentDragStartEvent!=nullptr)) {
        if (!(mChildrenInterestedInDrag && mChildrenInterestedInDrag->count(child))) {
            notifyChildOfDragStart(child);
        }
    }
}

void ViewGroup::attachViewToParent(View* child, int index, LayoutParams* params){
    /* AOSP assigns child.mLayoutParams = params and lets GC reclaim the old
     * params (the CTS cluster cases re-attach with null). C++ counterpart:
     * delete the displaced params, same ownership rule as the
     * preventRequestLayout arm of addView below. */
    if (child->mLayoutParams != params) {
        delete child->mLayoutParams;
        child->mLayoutParams = params;
    }

    if (index < 0) {
        index = getChildCount();
    }

    addInArray(child, index);

    child->mParent = this;
    child->mPrivateFlags = (child->mPrivateFlags & ~PFLAG_DIRTY_MASK & ~PFLAG_DRAWING_CACHE_VALID)
         | PFLAG_DRAWN|PFLAG_INVALIDATED;
    this->mPrivateFlags |= PFLAG_INVALIDATED;
    if (child->hasFocus()) {
        requestChildFocus(child, child->findFocus());
    }
    dispatchVisibilityAggregated(isAttachedToWindow() && (getWindowVisibility() == VISIBLE) && isShown());
    notifySubtreeAccessibilityStateChangedIfNeeded();
}

bool ViewGroup::dispatchDragEnterExitInPreN(DragEvent& event) {
    if (event.mAction == DragEvent::ACTION_DRAG_EXITED && mCurrentDragChild != nullptr) {
        // The drag exited a sub-tree of views; notify of the exit all descendants that are in
        // entered state.
        // We don't need this recursive delivery for ENTERED events because they get generated
        // from the recursive delivery of LOCATION/DROP events, and hence, don't need their own
        // recursion.
        mCurrentDragChild->dispatchDragEnterExitInPreN(event);
        mCurrentDragChild = nullptr;
    }
    return mIsInterestedInDrag && View::dispatchDragEnterExitInPreN(event);
}

bool ViewGroup::dispatchDragEvent(DragEvent& event) {
    bool retval = false;
    const float tx = event.mX;
    const float ty = event.mY;
    ClipData* td = event.mClipData;
    // Dispatch down the view hierarchy
    Point localPoint;// = getLocalPoint();

    switch (event.mAction) {
    case DragEvent::ACTION_DRAG_STARTED: {
        // Clear the state to recalculate which views we drag over.
        mCurrentDragChild = nullptr;

        // Set up our tracking of drag-started notifications
        mCurrentDragStartEvent = DragEvent::obtain(event);
        if (mChildrenInterestedInDrag == nullptr) {
            mChildrenInterestedInDrag = new std::set<View*>();
        } else {
            mChildrenInterestedInDrag->clear();
        }

        // Now dispatch down to our children, caching the responses
        const int count = mChildren.size();
        for (int i = 0; i < count; i++) {
            View* child = mChildren[i];
            child->mPrivateFlags2 &= ~View::DRAG_MASK;
            if (child->getVisibility() == VISIBLE) {
                if (notifyChildOfDragStart(mChildren[i])) {
                    retval = true;
                }
            }
        }

        // Notify itself of the drag start.
        mIsInterestedInDrag = View::dispatchDragEvent(event);
        if (mIsInterestedInDrag) {
            retval = true;
        }

        if (!retval) {
            // Neither us nor any of our children are interested in this drag, so stop tracking
            // the current drag event.
            mCurrentDragStartEvent->recycle();
            mCurrentDragStartEvent = nullptr;
        }
    } break;

    case DragEvent::ACTION_DRAG_ENDED: {
        // Release the bookkeeping now that the drag lifecycle has ended.
        // Snapshot + live-membership check: dispatchDragEvent is app code
        // (a child removing itself in onDragEvent erases from the live set
        // via removeViewInternal — the contract is those views are simply
        // skipped, and a range-for over the mutating set is iterator UB).
        if (mChildrenInterestedInDrag != nullptr) {
            std::vector<View*> interested(mChildrenInterestedInDrag->begin(),
                                          mChildrenInterestedInDrag->end());
            for (View* child : interested) {
                if (mChildrenInterestedInDrag->count(child) == 0) continue;  // removed mid-loop
                // If a child was interested in the ongoing drag, it's told that it's over
                if (child->dispatchDragEvent(event)) {
                    retval = true;
                }
            }
            mChildrenInterestedInDrag->clear();
        }
        if (mCurrentDragStartEvent != nullptr) {
            mCurrentDragStartEvent->recycle();
            mCurrentDragStartEvent = nullptr;
        }

        if (mIsInterestedInDrag) {
            if (View::dispatchDragEvent(event)) {
                retval = true;
            }
            mIsInterestedInDrag = false;
        }
    } break;

    case DragEvent::ACTION_DRAG_LOCATION:
    case DragEvent::ACTION_DROP: {
        // Find the [possibly new] drag target
        View* target = findFrontmostDroppableChildAt(event.mX, event.mY, &localPoint);

        if (target != mCurrentDragChild) {
            if (false/*sCascadedDragDrop*/) {/*targetSdkVersion < Build.VERSION_CODES.N;*/
                // For pre-Nougat apps, make sure that the whole hierarchy of views that contain
                // the drag location is kept in the state between ENTERED and EXITED events.
                // (Starting with N, only the innermost view will be in that state).

                const int action = event.mAction;
                // Position should not be available for ACTION_DRAG_ENTERED and
                // ACTION_DRAG_EXITED.
                event.mX = 0;
                event.mY = 0;
                event.mClipData = nullptr;

                if (mCurrentDragChild != nullptr) {
                    event.mAction = DragEvent::ACTION_DRAG_EXITED;
                    mCurrentDragChild->dispatchDragEnterExitInPreN(event);
                }

                if (target != nullptr) {
                    event.mAction = DragEvent::ACTION_DRAG_ENTERED;
                    target->dispatchDragEnterExitInPreN(event);
                }

                event.mAction = action;
                event.mX = tx;
                event.mY = ty;
                event.mClipData = td;
            }
            mCurrentDragChild = target;
        }

        if (target == nullptr && mIsInterestedInDrag) {
            target = this;
        }

        // Dispatch the actual drag notice, localized into the target coordinates.
        if (target != nullptr) {
            if (target != this) {
                event.mX = localPoint.x;
                event.mY = localPoint.y;

                retval = target->dispatchDragEvent(event);

                event.mX = tx;
                event.mY = ty;

                if (mIsInterestedInDrag) {
                    bool eventWasConsumed;
                    if (false/*sCascadedDragDrop*/) {
                        eventWasConsumed = retval;
                    } else {
                        eventWasConsumed = event.mEventHandlerWasCalled;
                    }

                    if (!eventWasConsumed) {
                        retval = View::dispatchDragEvent(event);
                    }
                }
            } else {
                retval = View::dispatchDragEvent(event);
            }
        }
    } break;
    }
    return retval;
}

// Find the frontmost child view that lies under the given point, and calculate
// the position within its own local coordinate system.
View* ViewGroup::findFrontmostDroppableChildAt(float x, float y, Point* outLocalPoint) {
    const int count = mChildren.size();
    for (int i = count - 1; i >= 0; i--) {
        View* child = mChildren[i];
        if (!child->canAcceptDrag()) {
            continue;
        }

        if (isTransformedTouchPointInView(x, y, *child, outLocalPoint)) {
            return child;
        }
    }
    return nullptr;
}

bool ViewGroup::notifyChildOfDragStart(View* child) {
    // The caller guarantees that the child is not in mChildrenInterestedInDrag yet.

    LOGD_IF(VIEW_DEBUG,"Sending drag-started to view:%p",&child);

    const float tx = mCurrentDragStartEvent->mX;
    const float ty = mCurrentDragStartEvent->mY;

    float point[2];
    point[0] = tx;
    point[1] = ty;
    transformPointToViewLocal(point,*child);

    mCurrentDragStartEvent->mX = point[0];
    mCurrentDragStartEvent->mY = point[1];
    const bool canAccept = child->dispatchDragEvent(*mCurrentDragStartEvent);
    mCurrentDragStartEvent->mX = tx;
    mCurrentDragStartEvent->mY = ty;
    mCurrentDragStartEvent->mEventHandlerWasCalled = false;
    if (canAccept) {
        if (mChildrenInterestedInDrag == nullptr) mChildrenInterestedInDrag = new std::set<View*>();
        mChildrenInterestedInDrag->insert(child);
        if (!child->canAcceptDrag()) {
            child->mPrivateFlags2 |= View::PFLAG2_DRAG_CAN_ACCEPT;
            child->refreshDrawableState();
        }
    }
    return canAccept;
}

void ViewGroup::dispatchWindowSystemUiVisiblityChanged(int visible) {
    View::dispatchWindowSystemUiVisiblityChanged(visible);
    for (auto child:mChildren) {
        child->dispatchWindowSystemUiVisiblityChanged(visible);
    }
}

void ViewGroup::dispatchSystemUiVisibilityChanged(int visible) {
    View::dispatchSystemUiVisibilityChanged(visible);
    for (auto child:mChildren) {
        child->dispatchSystemUiVisibilityChanged(visible);
    }
}

bool ViewGroup::updateLocalSystemUiVisibility(int localValue, int localChanges) {
    bool changed = View::updateLocalSystemUiVisibility(localValue, localChanges);

    for (auto child:mChildren){
        changed |= child->updateLocalSystemUiVisibility(localValue, localChanges);
    }
    return changed;
}

void ViewGroup::dispatchWindowVisibilityChanged(int visibility) {
    View::dispatchWindowVisibilityChanged(visibility);
    for (auto child:mChildren) {
        child->dispatchWindowVisibilityChanged(visibility);
    }
}


void ViewGroup::dispatchVisibilityChanged(View& changedView, int visibility) {
    View::dispatchVisibilityChanged(changedView, visibility);
    for (View*child:mChildren) {
        child->dispatchVisibilityChanged(changedView, visibility);
    }
}

bool ViewGroup::isAlwaysDrawnWithCacheEnabled()const{
    return (mGroupFlags & FLAG_ALWAYS_DRAWN_WITH_CACHE) == FLAG_ALWAYS_DRAWN_WITH_CACHE;
}

void ViewGroup::setAlwaysDrawnWithCacheEnabled(bool always){
    setBooleanFlag(FLAG_ALWAYS_DRAWN_WITH_CACHE, always);
}

bool ViewGroup::isChildrenDrawnWithCacheEnabled()const{
    return (mGroupFlags & FLAG_CHILDREN_DRAWN_WITH_CACHE) == FLAG_CHILDREN_DRAWN_WITH_CACHE;
}

void ViewGroup::setChildrenDrawnWithCacheEnabled(bool _enabled){
    setBooleanFlag(FLAG_CHILDREN_DRAWN_WITH_CACHE, _enabled);
}

void ViewGroup::setChildrenDrawingCacheEnabled(bool _enabled){
    if (_enabled || ((mPersistentDrawingCache & PERSISTENT_ALL_CACHES) != PERSISTENT_ALL_CACHES)) {
        for (auto c:mChildren) {
            c->setDrawingCacheEnabled(_enabled);
        }
    }
}

bool ViewGroup::isLayoutModeOptical()const{
    return mLayoutMode == LAYOUT_MODE_OPTICAL_BOUNDS;
}

int ViewGroup::getDescendantFocusability()const{
    return mGroupFlags&FLAG_MASK_FOCUSABILITY;
}

void ViewGroup::setDescendantFocusability(int focusability){
    switch (focusability) {
    case FOCUS_BEFORE_DESCENDANTS:
    case FOCUS_AFTER_DESCENDANTS:
    case FOCUS_BLOCK_DESCENDANTS:
        break;
    default:
        FATAL("must be one of FOCUS_BEFORE_DESCENDANTS, "
              "FOCUS_AFTER_DESCENDANTS, FOCUS_BLOCK_DESCENDANTS");
    }
    mGroupFlags &= ~FLAG_MASK_FOCUSABILITY;
    mGroupFlags |= (focusability & FLAG_MASK_FOCUSABILITY);
}

bool ViewGroup::isChildrenDrawingOrderEnabled()const{
    return (mGroupFlags & FLAG_USE_CHILD_DRAWING_ORDER) == FLAG_USE_CHILD_DRAWING_ORDER;
}

void ViewGroup::setChildrenDrawingOrderEnabled(bool enabled) {
    setBooleanFlag(FLAG_USE_CHILD_DRAWING_ORDER, enabled);
}

void ViewGroup::setBooleanFlag(int flag, bool value) {
    if (value) {
        mGroupFlags |= flag;
    } else {
        mGroupFlags &= ~flag;
    }
}

bool ViewGroup::hasBooleanFlag(int flag)const{
    return (mGroupFlags & flag) == flag;
}

bool ViewGroup::getClipChildren() const{
    return ((mGroupFlags & FLAG_CLIP_CHILDREN) != 0);
}

void ViewGroup::setClipChildren(bool clipChildren){
    bool previousValue = (mGroupFlags & FLAG_CLIP_CHILDREN) == FLAG_CLIP_CHILDREN;
    if (clipChildren != previousValue){ 
        setBooleanFlag(FLAG_CLIP_CHILDREN, clipChildren);
        invalidate();
    }
}

void ViewGroup::setClipToPadding(bool clipToPadding) {
    if (hasBooleanFlag(FLAG_CLIP_TO_PADDING) != clipToPadding) {
        setBooleanFlag(FLAG_CLIP_TO_PADDING, clipToPadding);
        invalidate();
    }
}

bool ViewGroup::getClipToPadding()const{
   return hasBooleanFlag(FLAG_CLIP_TO_PADDING);
}

void ViewGroup::dispatchStartTemporaryDetach() {
    View::dispatchStartTemporaryDetach();
    for (View*child:mChildren){
        child->dispatchStartTemporaryDetach();
    }
}

void ViewGroup::dispatchFinishTemporaryDetach(){
    View::dispatchFinishTemporaryDetach();
    for (View*child:mChildren){
        child->dispatchFinishTemporaryDetach();
    }
}

void ViewGroup::dispatchSetSelected(bool selected) {
    for (auto child:mChildren){
        child->setSelected(selected);
    }
}

void ViewGroup::dispatchSetActivated(bool activated) {
    for (auto child:mChildren){
        child->setActivated(activated);
    }
}

void ViewGroup::dispatchSetPressed(bool pressed) {
    for (auto child:mChildren){
        // Children that are clickable on their own should not
        // show a pressed state when their parent view does.
        // Clearing a pressed state always propagates.
        if (!pressed || (!child->isClickable() && !child->isLongClickable())) {
            child->setPressed(pressed);
        }
    }
}

void ViewGroup::dispatchDrawableHotspotChanged(float x,float y){
    for(auto child:mChildren){
        const bool nonActivationable = !child->isClickable()&&!child->isLongClickable();
        const bool duplicateState    = (child->mViewFlags & DUPLICATE_PARENT_STATE)!=0;
        if( nonActivationable||duplicateState){
            float point[2] = {x,y};
            transformPointToViewLocal(point,*child);
            child->drawableHotspotChanged(point[0],point[1]);
        }
    }
}

int ViewGroup::getChildCount()const{
    return mChildren.size();
}

View*ViewGroup::getChildAt(int idx)const{
    if( (idx < 0) || (idx >= mChildren.size()) )return nullptr;
    return mChildren.at(idx);
}

int ViewGroup::indexOfChild(View* child)const{
    const int count = mChildren.size();
    for(int i = 0;i < count;i++)
        if(mChildren[i]==child)return i;
    return -1;
}

ViewGroupOverlay* ViewGroup::getOverlay() {
    if (mOverlay == nullptr) {
        mOverlay = new ViewGroupOverlay(mContext, this);
        mOverlay->getOverlayView()->setFrame(mLeft,mTop,mRight-mLeft,mBottom-mTop);
        // android OverlayViewGroup ctor: mAttachInfo = mHostView.mAttachInfo (see the
        // matching line in View::getOverlay -- the host is usually already attached
        // when its overlay is created lazily, so no dispatchAttachedToWindow will
        // deliver it later).
        mOverlay->getOverlayView()->mAttachInfo = mAttachInfo;
    }
    return (ViewGroupOverlay*)mOverlay;
}

int ViewGroup::getChildDrawingOrder(int count,int i){
    return i;
}

int ViewGroup::getChildDrawingOrder(int drawingPosition){
    return getChildDrawingOrder(getChildCount(), drawingPosition);
}

bool ViewGroup::hasChildWithZ()const{
    for (auto child:mChildren) {
        if (child->getZ() != 0) return true;
    }
    return false;
}

std::vector<View*> ViewGroup::buildOrderedChildList() {
    std::vector<View*>preSortedChildren;
    const int childrenCount =  mChildren.size();
    if ((childrenCount <= 1) || !hasChildWithZ()) return preSortedChildren;

    const bool customOrder = isChildrenDrawingOrderEnabled();
    for (int i = 0; i < childrenCount; i++) {
        // add next child (in child order) to end of list
        const int childIndex = getAndVerifyPreorderedIndex(childrenCount, i, customOrder);
        View* nextChild = mChildren[childIndex];
        const float currentZ = nextChild->getZ();

        // insert ahead of any Views with greater Z
        int insertIndex = i;
        while ((insertIndex > 0) && (preSortedChildren.at(insertIndex - 1)->getZ() > currentZ)) {
            insertIndex--;
        }
        preSortedChildren.insert(preSortedChildren.begin()+insertIndex, nextChild);
    }
    return preSortedChildren;
}

std::vector<View*> ViewGroup::buildTouchDispatchChildList(){
    return buildOrderedChildList();
}

View* ViewGroup::getAccessibilityFocusedHost()const{
    return mAccessibilityFocusedHost;
}

AccessibilityNodeInfo*ViewGroup::getAccessibilityFocusedVirtualView()const{
    return mAccessibilityFocusedVirtualView;
}

void ViewGroup::setAccessibilityFocus(View* view, AccessibilityNodeInfo* node){
    if (mAccessibilityFocusedVirtualView != nullptr) {

        AccessibilityNodeInfo* focusNode = mAccessibilityFocusedVirtualView;
        View* focusHost = mAccessibilityFocusedHost;

        // Wipe the state of the current accessibility focus since
        // the call into the provider to clear accessibility focus
        // will fire an accessibility event which will end up calling
        // this method and we want to have clean state when this
        // invocation happens.
        mAccessibilityFocusedHost = nullptr;
        mAccessibilityFocusedVirtualView = nullptr;

        // Clear accessibility focus on the host after clearing state since
        // this method may be reentrant.
        focusHost->clearAccessibilityFocusNoCallbacks( AccessibilityNodeInfo::ACTION_ACCESSIBILITY_FOCUS);

        AccessibilityNodeProvider* provider = focusHost->getAccessibilityNodeProvider();
        if (provider != nullptr) {
            // Invalidate the area of the cleared accessibility focus.
            Rect mTempRect;
            focusNode->getBoundsInParent(mTempRect);
            focusHost->invalidate(mTempRect);
            // Clear accessibility focus in the virtual node.
            const int virtualNodeId = AccessibilityNodeInfo::getVirtualDescendantId(focusNode->getSourceNodeId());
            provider->performAction(virtualNodeId, AccessibilityNodeInfo::ACTION_CLEAR_ACCESSIBILITY_FOCUS, nullptr);
        }
        focusNode->recycle();
    }
    if ((mAccessibilityFocusedHost != nullptr) && (mAccessibilityFocusedHost != view))  {
        // Clear accessibility focus in the view.
        mAccessibilityFocusedHost->clearAccessibilityFocusNoCallbacks(AccessibilityNodeInfo::ACTION_ACCESSIBILITY_FOCUS);
    }

    // Set the new focus host and node.
    mAccessibilityFocusedHost = view;
    mAccessibilityFocusedVirtualView = node;

    /*if (mAttachInfo.mThreadedRenderer != null) {
        mAttachInfo.mThreadedRenderer.invalidateRoot();
    }*/
}

View* ViewGroup::findChildWithAccessibilityFocus() {
    ViewGroup* viewRoot = getRootView();
    if (viewRoot == nullptr) {
        return nullptr;
    }

    View* current = viewRoot->getAccessibilityFocusedHost();
    if (current == nullptr) {
        return nullptr;
    }

    ViewGroup* parent = current->getParent();
    while (parent) {
        if (parent == this) {
            return current;
        }
        current = parent;
        parent = current->getParent();
    }

    return nullptr;
}

PointerIcon* ViewGroup::onResolvePointerIcon(MotionEvent& event, int pointerIndex) {
    const float x = event.getX(pointerIndex);
    const float y = event.getY(pointerIndex);
    if (isOnScrollbarThumb(x, y) || isDraggingScrollBar()) {
        return PointerIcon::getSystemIcon(mContext, PointerIcon::TYPE_ARROW);
    }
    // Check what the child under the pointer says about the pointer.
    const int childrenCount = mChildren.size();//Count;
    if (childrenCount != 0) {
        std::vector<View*> preorderedList = buildOrderedChildList();
        const bool customOrder = preorderedList.empty() && isChildrenDrawingOrderEnabled();
        auto& children = mChildren;
        for (int i = childrenCount - 1; i >= 0; i--) {
            const int childIndex = getAndVerifyPreorderedIndex(childrenCount, i, customOrder);
            View* child = getAndVerifyPreorderedView(preorderedList,children, childIndex);
            if (!canViewReceivePointerEvents(*child)
                    || !isTransformedTouchPointInView(x, y, *child, nullptr)) {
                continue;
            }
            PointerIcon* pointerIcon = dispatchResolvePointerIcon(event, pointerIndex, child);
            if (pointerIcon) {
                if (preorderedList.size()) preorderedList.clear();
                return pointerIcon;
            }
        }
        if (preorderedList.size()) preorderedList.clear();
    }

    // The pointer is not a child or the child has no preferences, returning the default
    // implementation.
    return View::onResolvePointerIcon(event, pointerIndex);
}

PointerIcon* ViewGroup::dispatchResolvePointerIcon(MotionEvent& event, int pointerIndex,View* child) {
    PointerIcon* pointerIcon;
    if (!child->hasIdentityMatrix()) {
        MotionEvent* transformedEvent = getTransformedMotionEvent(event, child);
        pointerIcon = child->onResolvePointerIcon(*transformedEvent, pointerIndex);
        transformedEvent->recycle();
    } else {
        const float offsetX = mScrollX - child->mLeft;
        const float offsetY = mScrollY - child->mTop;
        event.offsetLocation(offsetX, offsetY);
        pointerIcon = child->onResolvePointerIcon(event, pointerIndex);
        event.offsetLocation(-offsetX, -offsetY);
    }
    return pointerIcon;
}

int ViewGroup::getAndVerifyPreorderedIndex(int childrenCount, int i, bool customOrder){
    int childIndex;
    if (customOrder) {
        const int childIndex1 = getChildDrawingOrder(childrenCount, i);
        LOGE_IF(childIndex1 >= childrenCount,"getChildDrawingOrder() returned invalid index %d (child count is %d)",childIndex1,childrenCount);
        childIndex = childIndex1;
    } else {
        childIndex = i;
    }
    return childIndex;
}

View* ViewGroup::getAndVerifyPreorderedView(const std::vector<View*>& preorderedList,const std::vector<View*>& children,int childIndex) {
    View* child;
    if (preorderedList.size()) {
        child = preorderedList.at(childIndex);
        LOGE_IF(child == nullptr,"Invalid preorderedList contained null child at index %d",childIndex);
    } else {
        child = children[childIndex];
    }
    return child;
}

void ViewGroup::setStaticTransformationsEnabled(bool enabled){
    setBooleanFlag(FLAG_SUPPORT_STATIC_TRANSFORMATIONS, enabled);
}

bool ViewGroup::getChildStaticTransformation(View* child, Transformation* t){
    return false;
}

Transformation* ViewGroup::getChildTransformation(){
    if(mChildTransformation==nullptr)
        mChildTransformation=new Transformation();
    return mChildTransformation;
}

int ViewGroup::getChildMeasureSpec(int spec, int padding, int childDimension){
    const int specMode = MeasureSpec::getMode(spec);
    const int specSize = MeasureSpec::getSize(spec);

    const int size = std::max(0, specSize - padding);

    int resultSize = 0;
    int resultMode = 0;

    switch (specMode) {
    // Parent has imposed an exact size on us
    case MeasureSpec::EXACTLY:
        if (childDimension >= 0) {
            resultSize = childDimension;
            resultMode = MeasureSpec::EXACTLY;
        } else if (childDimension == LayoutParams::MATCH_PARENT) {
            // Child wants to be our size. So be it.
            resultSize = size;
            resultMode = MeasureSpec::EXACTLY;
        } else if (childDimension == LayoutParams::WRAP_CONTENT) {
            // Child wants to determine its own size. It can't be
            // bigger than us.
            resultSize = size;
            resultMode = MeasureSpec::AT_MOST;
        }
        break;

    // Parent has imposed a maximum size on us
    case MeasureSpec::AT_MOST:
        if (childDimension >= 0) {
            // Child wants a specific size... so be it
            resultSize = childDimension;
            resultMode = MeasureSpec::EXACTLY;
        } else if (childDimension == LayoutParams::MATCH_PARENT) {
            // Child wants to be our size, but our size is not fixed.
            // Constrain child to not be bigger than us.
            resultSize = size;
            resultMode = MeasureSpec::AT_MOST;
        } else if (childDimension == LayoutParams::WRAP_CONTENT) {
            // Child wants to determine its own size. It can't be
            // bigger than us.
            resultSize = size;
            resultMode = MeasureSpec::AT_MOST;
        }
        break;

    // Parent asked to see how big we want to be
    case MeasureSpec::UNSPECIFIED:
        if (childDimension >= 0) {
            // Child wants a specific size... let him have it
            resultSize = childDimension;
            resultMode = MeasureSpec::EXACTLY;
        } else if (childDimension == LayoutParams::MATCH_PARENT) {
            // Child wants to be our size... find out how big it should
            // be
            resultSize = size;// View::sUseZeroUnspecifiedMeasureSpec ? 0 : size;
            resultMode = MeasureSpec::UNSPECIFIED;
        } else if (childDimension == LayoutParams::WRAP_CONTENT) {
            // Child wants to determine its own size.... find out how
            // big it should be
            resultSize = size;//View::sUseZeroUnspecifiedMeasureSpec ? 0 : size;
            resultMode = MeasureSpec::UNSPECIFIED;
        }
        break;
    }
    //noinspection ResourceType
    return MeasureSpec::makeMeasureSpec(resultSize, resultMode);
}

bool ViewGroup::isViewDescendantOf(View* child, View* parent) {
    if (child == parent) {
        return true;
    }
    ViewGroup* theParent = child->getParent();
    // android-36 (ViewRootImpl.isViewDescendantOf): '(theParent instanceof
    // ViewGroup) && recurse' — the walk ends at the ViewRootImpl boundary.
    // CDROID's tree root has a null parent (no ViewRootImpl wrapper), which
    // is the same boundary.
    return theParent != nullptr && isViewDescendantOf((View*) theParent, parent);
}

void ViewGroup::addView(View* view){
    return addView(view,-1);
}

void ViewGroup::addView(View* child, int index){
    // android-36 ViewGroup.java:5046-5050: IllegalArgumentException in AOSP,
    // checked before child.getLayoutParams() below.
    if (child == nullptr) {
        throw std::invalid_argument("Cannot add a null child view to a ViewGroup");
    }
    LayoutParams* params = child->getLayoutParams();
    if (params == nullptr) {
        params = generateDefaultLayoutParams();
        LOGE_IF(params == nullptr,"generateDefaultLayoutParams() cannot return null");
    }
    return addView(child, index, params);
}

void ViewGroup::addView(View* child, int width, int height){
    LayoutParams* params = generateDefaultLayoutParams();
    params->width = width;
    params->height = height;
    return addView(child, -1, params);
}

void ViewGroup::addView(View* child, ViewGroup::LayoutParams* params){
    return addView(child, -1, params);
}

void ViewGroup::removeView(View* view){
    if(removeViewInternal(view)){
        requestLayout();
        invalidate();
    }
}

void ViewGroup::addView(View* child, int index,ViewGroup::LayoutParams* params){
    if(child==nullptr)
         // 36 IllegalArgumentException -> std::invalid_argument (unified with
         // the addView(View*, int) guard).
         throw std::invalid_argument("Cannot add a null child view to a ViewGroup");
    requestLayout();
    invalidate(true);
    addViewInner(child, index, params, false);
}

void ViewGroup::addInArray(View* child, int index){
    if (mChildren.size() == mChildren.capacity()) {
        //reserve more memory for opitimize
        mChildren.reserve(mChildren.size() + (int)ARRAY_CAPACITY_INCREMENT);
    }
    const int count = (int)mChildren.size();
    if (index == count || index < 0) {
        // addViewInner clamps negative indices to append (36:5306-5308).
        mChildren.push_back(child);
    } else if (index < count) {
        mChildren.insert(mChildren.begin() + index, child);
    } else {
        // 36 addInArray (ViewGroup.java:5424-5426): an index past the end
        // throws instead of silently clamping to append.
        throw std::out_of_range("addInArray: index=" + std::to_string(index)
                + " count=" + std::to_string(count));
    }
}

void ViewGroup::cleanupLayoutState(View* child)const{
    child->mPrivateFlags &= ~PFLAG_FORCE_LAYOUT;
}

void ViewGroup::addViewInner(View* child, int index,ViewGroup::LayoutParams* params,bool preventRequestLayout){
    if(mTransition){
        mTransition->cancel(LayoutTransition::DISAPPEARING);
    }

    if(child->mParent){
        throw std::runtime_error("The specified child already has a parent. you must call removeView() on the child's parent first.");
    }
    if(mTransition){
        mTransition->addChild(this,child);
    }
    if (!checkLayoutParams(params)) {
        // AOSP discards the incoming params after generating the converted
        // copy (GC reclaims); it NEVER frees them here - the CTS installs
        // the same LayoutParams object twice (addView + setLayoutParams),
        // and deleting the caller's object is a use-after-free on the
        // second use (reviewer 56; the consumptive-params trap). The
        // generated copy becomes the child's params - caller-owned input
        // stays caller-owned.
        params = generateLayoutParams(params);
    }

    if (preventRequestLayout) {
        if(child->mLayoutParams!=params)
            delete child->mLayoutParams;
        child->mLayoutParams = params;
    } else {
        child->setLayoutParams(params);
    }

    if (index < 0) index =mChildren.size();

    addInArray(child, index);

    // tell our children
    if (preventRequestLayout) {
        child->assignParent(this);
    } else {
        child->mParent = this;
    }
    if (child->hasUnhandledKeyListener()) incrementChildUnhandledKeyListeners();

    const bool childHasFocus = child->hasFocus();
    if (childHasFocus) requestChildFocus(child, child->findFocus());

    if (mAttachInfo  && ((mGroupFlags & FLAG_PREVENT_DISPATCH_ATTACHED_TO_WINDOW) == 0)) {
        bool lastKeepOn = mAttachInfo->mKeepScreenOn;
        mAttachInfo->mKeepScreenOn = false;
        child->dispatchAttachedToWindow(mAttachInfo, (mViewFlags&VISIBILITY_MASK));
        if (mAttachInfo->mKeepScreenOn) {
            needGlobalAttributesUpdate(true);
        }
        mAttachInfo->mKeepScreenOn = lastKeepOn;
    }

    if (child->isLayoutDirectionInherited()) child->resetRtlProperties();

    dispatchViewAdded(child);

    if ((child->mViewFlags & DUPLICATE_PARENT_STATE) == DUPLICATE_PARENT_STATE) {
        mGroupFlags |= FLAG_NOTIFY_CHILDREN_ON_DRAWABLE_STATE_CHANGE;
    }

    if (child->hasTransientState()) childHasTransientStateChanged(child, true);

    if (child->getVisibility() !=GONE) notifySubtreeAccessibilityStateChangedIfNeeded();

    const int transientCount = mTransientIndices ? mTransientIndices->size() : 0;
    for (int i = 0; i < transientCount; ++i) {
        int oldIndex = mTransientIndices->at(i);
        if (index <= oldIndex) {
            (*mTransientIndices)[i]= oldIndex + 1;
        }
    }

    if ((mCurrentDragStartEvent != nullptr) && (child->getVisibility() == VISIBLE)) {
        notifyChildOfDragStart(child);
    }

    if (child->hasDefaultFocus()) {
        // When adding a child that contains default focus, either during inflation or while
        // manually assembling the hierarchy, update the ancestor default-focus chain.
        setDefaultFocus(child);
    }
    touchAccessibilityNodeProviderIfNeeded(child);

    // android-36 ViewGroup.java:5379-5382 — if a propagated value exists,
    // pass it to the child.
    if (sToolkitViewGroupFrameRateApiFlagValue && !std::isnan(getRequestedFrameRate())
            && (mGroupFlags & FLAG_PROPAGATED_FRAME_RATE) != 0) {
        child->overrideFrameRate(getRequestedFrameRate(), getForcedOverrideFrameRateFlag());
    }
}

// android-36 ViewGroup.java:9535-9547 (@FlaggedApi
// FLAG_TOOLKIT_VIEWGROUP_SET_REQUESTED_FRAME_RATE_API).
void ViewGroup::setRequestedFrameRate(float frameRate) {
    if (sToolkitViewGroupFrameRateApiFlagValue) {
        if (getForcedOverrideFrameRateFlag()) {
            return;
        }
        View::setRequestedFrameRate(frameRate);
        // NaN means it was set to the default value — only mark
        // self-requested for real values.
        setSelfRequestedFrameRateFlag(!std::isnan(getRequestedFrameRate()));
        mGroupFlags &= ~FLAG_PROPAGATED_FRAME_RATE;
    }
}

// android-36 ViewGroup.java:9558-9573.
void ViewGroup::propagateRequestedFrameRate(float frameRate, bool forceOverride) {
    if (sToolkitViewGroupFrameRateApiFlagValue) {
        // Skip setting the frame rate if it's currently in forced override mode.
        if (getForcedOverrideFrameRateFlag()) {
            return;
        }
        // frame rate could be set previously with setRequestedFrameRate
        // or propagateRequestedFrameRate
        setSelfRequestedFrameRateFlag(false);
        overrideFrameRate(frameRate, forceOverride);
        setSelfRequestedFrameRateFlag(true);
    }
}

// android-36 ViewGroup.java:9576-9588 — in forceOverride mode or with no
// self-requested rate, the subtree takes the rate.
void ViewGroup::overrideFrameRate(float frameRate, bool forceOverride) {
    if (forceOverride || !getSelfRequestedFrameRateFlag()) {
        View::overrideFrameRate(frameRate, forceOverride);
        mGroupFlags |= FLAG_PROPAGATED_FRAME_RATE;
        const int count = (int)mChildren.size();
        for (int i = 0; i < count; i++) {
            mChildren[i]->overrideFrameRate(frameRate, forceOverride);
        }
    }
}

void ViewGroup::touchAccessibilityNodeProviderIfNeeded(View* child) {
   /*if (mContext->isAutofillCompatibilityEnabled()) {
       child->getAccessibilityNodeProvider();
   }*/
}

LayoutParams* ViewGroup::generateLayoutParams(const AttributeSet& attrs)const{
    return new LayoutParams(getContext(), attrs);
}

LayoutParams* ViewGroup::generateLayoutParams(const LayoutParams* p)const{
    // DELIBERATE C++-safety deviation: android-36 (ViewGroup.java:6863)
    // returns p itself (its javadoc only RECOMMENDS subclasses copy). The
    // old input-pointer return was a use-after-free under addViewInner's
    // old-params delete (viewgroup.cc:2001-2008); do NOT "restore
    // fidelity" to the aliasing return. 36 has no null face here (its
    // callers never pass null); guard the copy for the C++ deref anyway.
    if (p == nullptr) {
        throw std::invalid_argument("generateLayoutParams: params is null");
    }
    return new LayoutParams(*p);
}

LayoutParams* ViewGroup::generateDefaultLayoutParams()const{
    return new LayoutParams(LayoutParams::WRAP_CONTENT,LayoutParams::WRAP_CONTENT);
}

bool ViewGroup::checkLayoutParams(const LayoutParams* p)const{
    return p!=nullptr;
}

void ViewGroup::onSetLayoutParams(View* child,const LayoutParams* layoutParams){
    requestLayout();
}

bool ViewGroup::hasUnhandledKeyListener()const{
    return (mChildUnhandledKeyListeners > 0) || View::hasUnhandledKeyListener();
}

void ViewGroup::incrementChildUnhandledKeyListeners(){
    mChildUnhandledKeyListeners += 1;
    if (mChildUnhandledKeyListeners == 1) {
        if (mParent) {
            mParent->incrementChildUnhandledKeyListeners();
        }
    }
}

void ViewGroup::decrementChildUnhandledKeyListeners(){
    mChildUnhandledKeyListeners -= 1;
    if (mChildUnhandledKeyListeners == 0) {
        if (mParent) {
            mParent->decrementChildUnhandledKeyListeners();
        }
    }
}

View* ViewGroup::dispatchUnhandledKeyEvent(KeyEvent& evt){
    if (!hasUnhandledKeyListener()) {
        return nullptr;
    }
    std::vector<View*> orderedViews = buildOrderedChildList();
    if (orderedViews.size()) {
        for (int i = int(orderedViews.size() - 1); i >= 0; --i) {
            View* v = orderedViews.at(i);
            View* consumer = v->dispatchUnhandledKeyEvent(evt);
            if (consumer != nullptr) {
                return consumer;
            }
        }
    } else {
        for (int i = getChildCount() - 1; i >= 0; --i) {
            View* v = getChildAt(i);
            View* consumer = v->dispatchUnhandledKeyEvent(evt);
            if (consumer != nullptr) {
                return consumer;
            }
        }
    }
    if (onUnhandledKeyEvent(evt)) {
        return this;
    }
    return nullptr;
}

void ViewGroup::measureChildren(int widthMeasureSpec, int heightMeasureSpec){
    for (auto child:mChildren) {
        if ((child->mViewFlags & VISIBILITY_MASK) != GONE) {
            measureChild(child, widthMeasureSpec, heightMeasureSpec);
        }
    }
}

void ViewGroup::measureChild(View* child, int parentWidthMeasureSpec,int parentHeightMeasureSpec){
    LayoutParams* lp = child->getLayoutParams();
    const int childWidthMeasureSpec = getChildMeasureSpec(parentWidthMeasureSpec,
                  mPaddingLeft + mPaddingRight, lp->width);
    const int childHeightMeasureSpec = getChildMeasureSpec(parentHeightMeasureSpec,
                  mPaddingTop + mPaddingBottom, lp->height);
    child->measure(childWidthMeasureSpec, childHeightMeasureSpec);
}

void ViewGroup::measureChildWithMargins(View* child,int parentWidthMeasureSpec, int widthUsed,
            int parentHeightMeasureSpec, int heightUsed){
    // 36 (ViewGroup.java:7023) casts to MarginLayoutParams and throws
    // ClassCastException when it is not; the port's unchecked C-cast read
    // 16 bytes past a plain LayoutParams (valgrind-visible UB).
    const MarginLayoutParams* lp = dynamic_cast<const MarginLayoutParams*>(child->getLayoutParams());
    if (lp == nullptr) {
        throw std::runtime_error("measureChildWithMargins: child LayoutParams must be a "
                "MarginLayoutParams (36 ClassCastException)");
    }

    const int childWidthMeasureSpec = getChildMeasureSpec(parentWidthMeasureSpec,
            mPaddingLeft + mPaddingRight + lp->leftMargin + lp->rightMargin + widthUsed, lp->width);
    const int childHeightMeasureSpec = getChildMeasureSpec(parentHeightMeasureSpec,
            mPaddingTop + mPaddingBottom + lp->topMargin + lp->bottomMargin + heightUsed, lp->height);
    child->measure(childWidthMeasureSpec, childHeightMeasureSpec);
}

void ViewGroup::removeViewAt(int index){
    // 36 (ViewGroup.java:5574): removeViewInternal(index, getChildAt(index))
    // - a past-end index yields a null child and NPEs inside; the port's
    // removeViewInternal null-early-returns, so translate here.
    View* child = getChildAt(index);
    if (child == nullptr) {
        throw std::invalid_argument("removeViewAt: no child at index " + std::to_string(index));
    }
    removeViewInternal(index, child);
    requestLayout();
    invalidate();
}

void ViewGroup::removeViews(int start, int count){
    removeViewsInternal(start, count);
    requestLayout();
    invalidate();
}

void ViewGroup::removeViewInLayout(View* view){
    removeViewInternal(view);
}

void ViewGroup::removeViewsInLayout(int start,int count){
    removeViewsInternal(start, count);
}

void ViewGroup::removeAllViews(){
    removeAllViewsInLayout();
    requestLayout();
    invalidate();
}

void ViewGroup::removeAllViewsInLayout() {
    const int count = mChildren.size();
    if (count <= 0) {
        return;
    }

    View* focused = mFocused;
    const bool detach = mAttachInfo != nullptr;
    bool bclearChildFocus = false;

    needGlobalAttributesUpdate(false);
    for (int i = count - 1; i >= 0; i--) {
        View* view = mChildren[i];

        if (mTransition) mTransition->removeChild(this, view);

        if (view == focused) {
            view->unFocus(nullptr);
            bclearChildFocus = true;
        }

        view->clearAccessibilityFocus();

        cancelTouchTarget(view);
        cancelHoverTarget(view);

        if (view->getAnimation() || isViewTransitioning(view)) {
            addDisappearingView(view);
        } else if (detach) {
            view->dispatchDetachedFromWindow();
        }

        if (view->hasTransientState()) {
            childHasTransientStateChanged(view, false);
        }

        dispatchViewRemoved(view);

        view->mParent = nullptr;
        mChildren[i] = nullptr;/*can't delete mChilden[i]*/
    }

    mChildren.clear();
    if (mDefaultFocus)  clearDefaultFocus(mDefaultFocus);

    if (mFocusedInCluster) clearFocusedInCluster(mFocusedInCluster);

    if (bclearChildFocus) {
        clearChildFocus(focused);
        if (!rootViewRequestFocus()) {
            notifyGlobalFocusCleared(focused);
        }
    }
}

bool ViewGroup::removeViewInternal(View* view){
    const int index = indexOfChild(view);
    if (index >= 0) {
        removeViewInternal(index, view);
        return true;
    }
    return false;
}

void ViewGroup::removeViewInternal(int index, View* view){
    if (mTransition)mTransition->removeChild(this, view);

    bool _clearChildFocus = false;
    if(view==nullptr) return ;
    if (view == mFocused) {
        view->unFocus(nullptr);
        _clearChildFocus = true;
    }
    if (view == mFocusedInCluster)clearFocusedInCluster(view);

    view->clearAccessibilityFocus();

    cancelTouchTarget(view);
    cancelHoverTarget(view);
    /* AOSP (ViewGroup.java:247/:2398-2423) has the same mTooltipHoverTarget
     * walk and NEVER clears it on child removal - Java GC keeps the removed
     * child alive until the next hover move replaces the reference. C++ has
     * no GC: a removed child is freed, and the next ACTION_HOVER_MOVE would
     * dispatch ACTION_HOVER_EXIT into freed memory (the vg-proven invalid
     * read). This explicit clear is the port's GC-substitute seam. */
    if (mTooltipHoverTarget == view) {
        mTooltipHoverTarget = nullptr;
    }

    if (view->getAnimation() ||isViewTransitioning(view)){
        addDisappearingView(view);
    } else if (view->mAttachInfo) {
        view->dispatchDetachedFromWindow();
    }

    if (view->hasTransientState())childHasTransientStateChanged(view, false);

    needGlobalAttributesUpdate(false);
    removeFromArray(index);

    if (view->hasUnhandledKeyListener()) decrementChildUnhandledKeyListeners();

    if (view == mDefaultFocus) clearDefaultFocus(view);

    if (_clearChildFocus) {
        clearChildFocus(view);
        if (!rootViewRequestFocus()) notifyGlobalFocusCleared(this);
    }
    dispatchViewRemoved(view);

    if (view->getVisibility() != View::GONE)notifySubtreeAccessibilityStateChangedIfNeeded();

    const int transientCount = mTransientIndices ? mTransientIndices->size() : 0;
    for (int i = 0; i < transientCount; ++i) {
        const int oldIndex = mTransientIndices->at(i);
        if (index < oldIndex) {
            (*mTransientIndices)[i]=oldIndex-1;
        }
    }
    if (mCurrentDragStartEvent != nullptr && mChildrenInterestedInDrag != nullptr){
        auto it = mChildrenInterestedInDrag->find(view);
        if(it != mChildrenInterestedInDrag->end()){
            mChildrenInterestedInDrag->erase(it);
        }
    }
}

void ViewGroup::removeViewsInternal(int start, int count){
    const int end = start + count;

    if ((start < 0) || (count < 0) || (end > mChildren.size())) {
        throw std::runtime_error("IndexOutOfBoundsException");
    }

    View* focused = mFocused;
    const bool detach = mAttachInfo != nullptr;
    bool _clearChildFocus = false;
    View* _clearDefaultFocus = nullptr;

    for (int i = start; i < end; i++) {
        View* view = mChildren[i];

        if (mTransition) mTransition->removeChild(this, view);

        if (view == focused) {
            view->unFocus(nullptr);
            _clearChildFocus = true;
        }
        if (view == mDefaultFocus)_clearDefaultFocus = view;
        if (view == mFocusedInCluster) clearFocusedInCluster(view);

        view->clearAccessibilityFocus();

        cancelTouchTarget(view);
        cancelHoverTarget(view);

        if (view->getAnimation() || isViewTransitioning(view)) {
            addDisappearingView(view);
        } else if (detach) {
            view->dispatchDetachedFromWindow();
        }

        if (view->hasTransientState()) childHasTransientStateChanged(view, false);

        needGlobalAttributesUpdate(false);

        dispatchViewRemoved(view);
    }

    removeFromArray(start, count);

    if (_clearDefaultFocus != nullptr) {
        clearDefaultFocus(_clearDefaultFocus);
    }
    if (_clearChildFocus) {
        clearChildFocus(focused);
        if (!rootViewRequestFocus()) notifyGlobalFocusCleared(focused);
    }
}

View* ViewGroup::findViewByPredicateTraversal(const Predicate<View*>&predicate,View* childToSkip){
    if (predicate.test(this)) {
        return (View*)this;
    }

    for (auto v:mChildren) {

        if ((v != childToSkip) && ((v->mPrivateFlags & PFLAG_IS_ROOT_NAMESPACE) == 0)) {
            v = v->findViewByPredicate(predicate);

            if (v != nullptr) {
                return  v;
            }
        }
    }
    return nullptr;

}

std::string ViewGroup::getAccessibilityClassName()const{
    return "ViewGroup";
}

View* ViewGroup::findViewTraversal(int id){
    if (id == mID) return (View*)this;
    for (auto v : mChildren) {
        if ((v->mPrivateFlags & PFLAG_IS_ROOT_NAMESPACE) == 0) {
            View* c = v->findViewById(id);
            if (c != nullptr) return c;
        }
    }
    return nullptr;
}

View* ViewGroup::findViewWithTagTraversal(void* tag){
    if (tag && tag == mTag) return (View*)this;
    for (View* v : mChildren) {
        if ((v->mPrivateFlags & PFLAG_IS_ROOT_NAMESPACE) == 0) {
            v = v->findViewWithTag(tag);
            if (v != nullptr) return v;
        }
    }
    return nullptr;
}

void ViewGroup::findNamedViews(std::unordered_map<std::string, View*>& namedElements)const{
    if (getVisibility() != VISIBLE && (mGhostView == nullptr)) {
        return;
    }
    View::findNamedViews(namedElements);
    const int count = getChildCount();
    for (int i = 0; i < count; i++) {
        View* child = getChildAt(i);
        child->findNamedViews(namedElements);
    }
}

View* ViewGroup::findViewByAccessibilityIdTraversal(int accessibilityId) {
    View* foundView = View::findViewByAccessibilityIdTraversal(accessibilityId);
    if (foundView != nullptr) {
        return foundView;
    }

    if (getAccessibilityNodeProvider() != nullptr) {
        return nullptr;
    }

    for (auto child:mChildren) {
        foundView = child->findViewByAccessibilityIdTraversal(accessibilityId);
        if (foundView != nullptr) {
            return foundView;
        }
    }

    return nullptr;
}

void ViewGroup::dispatchWindowFocusChanged(bool hasFocus) {
    View::dispatchWindowFocusChanged(hasFocus);
    for (View*child:mChildren){
        child->dispatchWindowFocusChanged(hasFocus);
    }
}

void ViewGroup::addTouchables(std::vector<View*>&views) const{
    View::addTouchables(views);

    for (View*child:mChildren){
        if ((child->mViewFlags & VISIBILITY_MASK) == VISIBLE) {
            child->addTouchables(views);
        }
    }
}

void ViewGroup::dispatchDisplayHint(int hint){
    View::dispatchDisplayHint(hint);
    for (View*child:mChildren){
        child->dispatchDisplayHint(hint);
    }
}

bool ViewGroup::drawChild(Canvas& canvas, View* child, int64_t drawingTime){
    /* AOSP clips each child's display list to the group bounds when
     * FLAG_CLIP_CHILDREN is set (RenderNode.setClipToBounds — the software
     * era expressed it as drawChild's canvas.clipRect, which is what the
     * MockCanvas CTS case observes). The port draws straight through cairo,
     * so the equivalent is the canvas clip right here. A child fully inside
     * the bounds skips the clip: a contained clip is a visual no-op, and the
     * common case must not pay a per-frame save/rectangle/clip/restore on
     * the hot draw path. (The clip region follows the sibling
     * clipToPadding arm's convention: scroll-adjusted group-local space.) */
    if ((mGroupFlags & FLAG_CLIP_CHILDREN) == FLAG_CLIP_CHILDREN) {
        const int w = mRight - mLeft;
        const int h = mBottom - mTop;
        if (w > 0 && h > 0) {   // an un-laid-out group has no clip region to offer
            const int cl = child->mLeft - mScrollX;
            const int ct = child->mTop - mScrollY;
            const int cr = child->mRight - mScrollX;
            const int cb = child->mBottom - mScrollY;
            if (cl < 0 || ct < 0 || cr > w || cb > h) {
                canvas.save();
                canvas.rectangle(mScrollX, mScrollY, w, h);
                canvas.clip();
                const bool more = child->draw(canvas, this, drawingTime);
                canvas.restore();
                return more;
            }
        }
    }
    return child->draw(canvas,this,drawingTime);
}

void ViewGroup::onDebugDrawMargins(Canvas& canvas){
    for (View*c:mChildren){
        c->getLayoutParams()->onDebugDraw(*c, canvas);
    }
}

void ViewGroup::drawInvalidateRegion(Canvas&canvas){
    if(!mInvalidRgn)return;/*lazily null — nothing accumulated*/
    int num=mInvalidRgn->get_num_rectangles();
    canvas.set_source_rgb(0,1,0);
    for(int i=0;i<num;i++){
        RectangleInt r = mInvalidRgn->get_rectangle(i);
        canvas.rectangle(r.x,r.y,r.width,r.height);
    }
    canvas.stroke();
}

void ViewGroup::fillRect(Canvas& canvas,int x1, int y1, int x2, int y2) {
    if (x1 == x2 || y1 == y2) return;
    if (x1 > x2) {
        int tmp = x1; x1 = x2; x2 = tmp;
    }
    if (y1 > y2) {
        int tmp = y1; y1 = y2; y2 = tmp;
    }
    canvas.rectangle(x1, y1, x2-x1, y2-y1);
}

void ViewGroup::drawRect(Canvas& canvas,int x1, int y1, int x2, int y2){
    canvas.move_to(x1,y1);
    canvas.line_to(x2,y1);
    canvas.line_to(x2,y2);
    canvas.line_to(x1,y2);
    canvas.line_to(x1,y1);
}

void ViewGroup::drawCorner(Canvas& c,int x1, int y1, int dx, int dy, int lw) {
#define SIGN(x) ((x)>=0?1:-1)
    fillRect(c, x1, y1, x1 + dx, y1 + lw * SIGN(dy));
    fillRect(c, x1, y1, x1 + lw * SIGN(dx), y1 + dy);
}

void ViewGroup::drawRectCorners(Canvas& canvas, int x1, int y1, int x2, int y2,int lineLength, int lineWidth) {
    drawCorner(canvas, x1, y1, lineLength, lineLength, lineWidth);
    drawCorner(canvas, x1, y2, lineLength, -lineLength, lineWidth);
    drawCorner(canvas, x2, y1, -lineLength, lineLength, lineWidth);
    drawCorner(canvas, x2, y2, -lineLength, -lineLength, lineWidth);
}

void ViewGroup::onDebugDraw(Canvas& canvas){
    // Draw optical bounds
    canvas.set_color(Color::RED);
    canvas.set_line_width(.5f);
    for (View*c :mChildren){
        if (c->getVisibility() != View::GONE) {
            Insets insets = c->getOpticalInsets();
            drawRect(canvas,c->getLeft() + insets.left,c->getTop() + insets.top,
                c->getRight() - insets.right - 1,c->getBottom() - insets.bottom - 1);
        }
    }
    canvas.stroke();

    // Draw margins
    canvas.set_source_rgba(1.f ,.0f, 1.f,.25f);
    onDebugDrawMargins(canvas);
    canvas.fill();

    // Draw clip bounds
    canvas.set_color(DEBUG_CORNERS_COLOR); 
    const int lineLength = dipsToPixels(DEBUG_CORNERS_SIZE_DIP);
    const int lineWidth  = dipsToPixels(1);
    for (View* c:mChildren){
        if (c->getVisibility() != View::GONE) {
            drawRectCorners(canvas, c->getLeft(), c->getTop(), c->getRight(), c->getBottom(),lineLength, lineWidth);
        }
    }
    canvas.fill();
}

void ViewGroup::dispatchDraw(Canvas&canvas){
    const int childrenCount = mChildren.size();
    int flags = mGroupFlags;

    if ((flags & FLAG_RUN_ANIMATION) != 0 && canAnimate()) {
        //bool buildCache = !isHardwareAccelerated();
        for (int i=0;i<mChildren.size();i++){
            View* child = mChildren[i];
            if ((child->mViewFlags & VISIBILITY_MASK) == VISIBLE) {
                LayoutParams* params = child->getLayoutParams();
                attachLayoutAnimationParameters(child, params, i, childrenCount);
                bindLayoutAnimation(child);
            }
        }

        LayoutAnimationController* controller = mLayoutAnimationController;
        if (controller->willOverlap())  mGroupFlags |= FLAG_OPTIMIZE_INVALIDATE;

        controller->start();

        mGroupFlags &= ~FLAG_RUN_ANIMATION;
        mGroupFlags &= ~FLAG_ANIMATION_DONE;

        if (mAnimationListener && mAnimationListener->onAnimationStart) {
            mAnimationListener->onAnimationStart(*controller->getAnimation());
        }
    }

    int clipSaveCount = 0;
    const bool clipToPadding = (flags & CLIP_TO_PADDING_MASK) == CLIP_TO_PADDING_MASK;
    if (clipToPadding) {
        canvas.save();
        clipSaveCount++;
        canvas.rectangle(mScrollX + mPaddingLeft, mScrollY + mPaddingTop,
                mRight-mLeft-mPaddingLeft - mPaddingRight, mBottom-mTop -mPaddingTop- mPaddingBottom);
        canvas.clip();
    }

    // We will draw our child's animation, let's reset the flag
    mPrivateFlags &= ~PFLAG_DRAW_ANIMATION;
    mGroupFlags   &= ~FLAG_INVALIDATE_REQUIRED;

    bool more = false;
    const int64_t drawingTime = getDrawingTime();

    //if (usingRenderNodeProperties) canvas.insertReorderBarrier();
    // Live-size re-checks (not a captured count): drawChild below is app
    // code (a listener may removeTransientView a not-yet-drawn sibling) and
    // a captured count would .at() past the shrunk vector's end.
    const auto transientRemaining = [this]() -> int {
        return mTransientIndices ? (int)mTransientIndices->size() : 0;
    };
    int transientIndex = transientRemaining() != 0 ? 0 : -1;
    // Only use the preordered list if not HW accelerated, since the HW pipeline will do the
    // draw reordering internally
    std::vector<View*> preorderedList=buildOrderedChildList();
    const bool customOrder = preorderedList.empty() && isChildrenDrawingOrderEnabled();
    for (int i = 0; i < childrenCount; i++) {
        while (transientIndex >= 0 && transientIndex < transientRemaining()
                && mTransientIndices->at(transientIndex) == i) {
            View* transientChild = mTransientViews->at(transientIndex);
            if ((transientChild->mViewFlags & VISIBILITY_MASK) == VISIBLE ||
                    transientChild->getAnimation() != nullptr) {
                more |= drawChild(canvas, transientChild, drawingTime);
            }
            transientIndex++;
            if (transientIndex >= transientRemaining()) {
                transientIndex = -1;
            }
        }

        const int childIndex = getAndVerifyPreorderedIndex(childrenCount, i, customOrder);
        View* child = getAndVerifyPreorderedView(preorderedList, mChildren, childIndex);
        if ((child->mViewFlags & VISIBILITY_MASK) == VISIBLE || child->getAnimation() != nullptr) {
            more |= drawChild(canvas, child, drawingTime);
        }
    }
    while (transientIndex >= 0) {
        // there may be additional transient views after the normal views
        if (transientIndex >= transientRemaining()) break;
        View* transientChild = mTransientViews->at(transientIndex);
        if ((transientChild->mViewFlags & VISIBILITY_MASK) == VISIBLE ||
                transientChild->getAnimation() != nullptr) {
            more |= drawChild(canvas, transientChild, drawingTime);
        }
        transientIndex++;
        if (transientIndex >= transientRemaining()) {
            break;
        }
    }
    preorderedList.clear();

    // Draw any disappearing views that have animations
    if (mDisappearingChildren != nullptr && !mDisappearingChildren->empty())  {
        std::vector<View*>&disappearingChildren = *mDisappearingChildren;
        // Go backwards -- we may delete as animations finish. Re-clamp after
        // every child: one drawChild can shed several entries (its own
        // finishAnimatingView plus a listener un-parking a sibling), and a
        // stale index would walk off the end (.at -> out_of_range).
        const int startIndex = (int)disappearingChildren.size() - 1;
        int i = startIndex;
        while (i >= 0) {
            View* child = disappearingChildren.at(i);
            more |= drawChild(canvas, child, drawingTime);
            i = std::min(i - 1, std::min((int)disappearingChildren.size() - 1, startIndex));
        }
    }
    //if (usingRenderNodeProperties) canvas.insertInorderBarrier();
    
    if (isShowingLayoutBounds()) onDebugDraw(canvas);

    if (clipToPadding) {
        while(clipSaveCount--)canvas.restore();
    }

    // mGroupFlags might have been updated by drawChild()
    flags = mGroupFlags;

    if ((flags & FLAG_INVALIDATE_REQUIRED) == FLAG_INVALIDATE_REQUIRED) {
        invalidate(true);
    }

    if (((flags & FLAG_ANIMATION_DONE) == 0) && ((flags & FLAG_NOTIFY_ANIMATION_LISTENER) == 0) &&
            mLayoutAnimationController->isDone() && !more) {
        // We want to erase the drawing cache and notify the listener after the
        // next frame is drawn because one extra invalidate() is caused by
        // drawChild() after the animation is over
        mGroupFlags |= FLAG_NOTIFY_ANIMATION_LISTENER;
        post([this](){notifyAnimationListener();});
    }
}

void ViewGroup::invalidateChild(View*child,Rect&dirty){
    /* AOSP ViewGroup.java:6113: the deprecated invalidateChild fires
     * onDescendantInvalidated(child, child) - the CTS contract. */
    onDescendantInvalidated(child, child);
    if(mAttachInfo==nullptr) return;
    
    ViewGroup* parent=this;
    
    const bool drawAnimation = (child->mPrivateFlags & PFLAG_DRAW_ANIMATION) != 0;

    int location[2] = {child->mLeft,child->mTop};

    if (child->mLayerType != LAYER_TYPE_NONE){
        mPrivateFlags |= PFLAG_INVALIDATED;
        mPrivateFlags &= ~PFLAG_DRAWING_CACHE_VALID;
    }

    Rect boundingRect = dirty;
    if(!child->hasIdentityMatrix()||((mGroupFlags & FLAG_SUPPORT_STATIC_TRANSFORMATIONS) != 0)){
         Matrix transformMatrix;
         Matrix childMatrix = child->getMatrix();
         if((mGroupFlags & FLAG_SUPPORT_STATIC_TRANSFORMATIONS)!=0){
             Transformation t;
             const bool transformed = getChildStaticTransformation(child,&t);
             if(transformed){
                 transformMatrix = t.getMatrix();
                 if(!child->hasIdentityMatrix())
                      transformMatrix.multiply(transformMatrix,childMatrix);
             }else
                 transformMatrix = childMatrix;
         }else{
             transformMatrix = childMatrix;
         }
         transformMatrix.transform_rectangle((RectangleInt&)dirty);
         LOGV("(%d,%d,%d,%d)-->(%d,%d,%d,%d) rotation=%f",boundingRect.left,boundingRect.top,boundingRect.width,boundingRect.height,
                dirty.left,dirty.top,dirty.width,dirty.height,child->getRotation());
    }
	
    do {
        View*view = parent;
        if (drawAnimation) {
            if (view) {
                 view->mPrivateFlags |= PFLAG_DRAW_ANIMATION;
            }/* else if (parent) {
                 parent->mIsAnimating = true;
            }*/
        }

        // If the parent is dirty opaque or not dirty, mark it dirty with the opaque
        // flag coming from the child that initiated the invalidate
        if (view!=nullptr) {
            if ((view->mPrivateFlags & PFLAG_DIRTY_MASK) != PFLAG_DIRTY) {
                view->mPrivateFlags = (view->mPrivateFlags & ~PFLAG_DIRTY_MASK) | PFLAG_DIRTY;
            }
        }

        parent = parent->invalidateChildInParent(location, dirty);
        /* Root (window) matrix is compose-only (walker/draw family
         * invariant): child invalidations during a compose animation were
         * measured shifted by the translation (52 hits/5s, +20px), the
         * wrong surface band repainted while the real dirty area kept
         * stale content. */
        if ( view && view->getParent() != nullptr && !view->hasIdentityMatrix() ) {
            Matrix m = view->getMatrix();
            m.transform_rectangle((RectangleInt&)dirty);
        }
    } while (parent);

    //set invalidate region to rootview
    if(child->isTemporarilyDetached()==false){
        ViewGroup*root = getRootView();
        dirty.intersect(0,0,root->getWidth(),root->getHeight());
        if(!root->mInvalidRgn) root->mInvalidRgn = Cairo::Region::create();/*lazy*/
        root->mInvalidRgn->do_union((const RectangleInt&)dirty);
    }
}

void ViewGroup::requestTransparentRegion(View* child) {
    // AOSP ViewGroup.java:7340-7347: mark the child, then relay through the
    // parent chain. The port's mParent is a ViewGroup* directly (the AOSP
    // ViewParent hop collapses); the chain ends at the Window root, where
    // mParent is null — AOSP's ViewRootImpl would switch the window surface
    // to translucent there, which the Cairo compositor has no face for.
    if (child != nullptr) {
        child->mPrivateFlags |= View::PFLAG_REQUEST_TRANSPARENT_REGIONS;
        if (mParent != nullptr) {
            mParent->requestTransparentRegion(this);
        }
    }
}

// AOSP ViewGroup.java:6879-6908 debug(int depth): the group dump — the
// focused/default/cluster members recurse first, then the brace-wrapped
// children at depth+1. The CTS recursion contract (child.debugDepth ==
// parentDepth + 1) rides the child walk.
void ViewGroup::debug(int depth) {
    View::debug(depth);

    if (mFocused != nullptr) {
        LOGD("%s", (debugIndent(depth) + "mFocused").c_str());
        mFocused->debug(depth + 1);
    }
    if (mDefaultFocus != nullptr) {
        LOGD("%s", (debugIndent(depth) + "mDefaultFocus").c_str());
        mDefaultFocus->debug(depth + 1);
    }
    if (mFocusedInCluster != nullptr) {
        LOGD("%s", (debugIndent(depth) + "mFocusedInCluster").c_str());
        mFocusedInCluster->debug(depth + 1);
    }
    const int count = getChildCount();
    if (count != 0) {
        LOGD("%s", (debugIndent(depth) + "{").c_str());
    }
    for (int i = 0; i < count; i++) {
        getChildAt(i)->debug(depth + 1);
    }
    if (count != 0) {
        LOGD("%s", (debugIndent(depth) + "}").c_str());
    }
}

ViewGroup*ViewGroup::invalidateChildInParent(int* location, Rect& dirty){
    if (1||(mPrivateFlags & (PFLAG_DRAWN | PFLAG_DRAWING_CACHE_VALID)) != 0) {
        //TODO remove 1: either DRAWN, or DRAWING_CACHE_VALID
        if ((mGroupFlags & (FLAG_OPTIMIZE_INVALIDATE | FLAG_ANIMATION_DONE)) != FLAG_OPTIMIZE_INVALIDATE) {
            dirty.offset(location[CHILD_LEFT_INDEX] - mScrollX,location[CHILD_TOP_INDEX] - mScrollY);
            if ((mGroupFlags & FLAG_CLIP_CHILDREN) == 0) {
                dirty.Union(0, 0, mRight - mLeft,mBottom - mTop);
            }

            if ((mGroupFlags & FLAG_CLIP_CHILDREN) == FLAG_CLIP_CHILDREN) {
                if (!dirty.intersect(0, 0, mRight - mLeft,mBottom - mTop)) {
                    dirty.setEmpty();
                }
            }

            location[CHILD_LEFT_INDEX]= mLeft;
            location[CHILD_TOP_INDEX] = mTop;
        } else {
            if ((mGroupFlags & FLAG_CLIP_CHILDREN) == FLAG_CLIP_CHILDREN) {
                dirty.set(0, 0, mRight - mLeft,mBottom - mTop);
            } else {
                // in case the dirty rect extends outside the bounds of this container
                dirty.Union(0, 0, mRight - mLeft,mBottom - mTop);
            }
            location[CHILD_LEFT_INDEX]= mLeft;
            location[CHILD_TOP_INDEX] = mTop;

            mPrivateFlags &= ~PFLAG_DRAWN;
        }
        mPrivateFlags &= ~PFLAG_DRAWING_CACHE_VALID;
        if (mLayerType != LAYER_TYPE_NONE) 
            mPrivateFlags |= PFLAG_INVALIDATED;

        return mParent;
    }
    return nullptr;
}

void ViewGroup::resetResolvedPadding() {
    View::resetResolvedPadding();

    for (View*child:mChildren) {
        if (child->isLayoutDirectionInherited()) {
            child->resetResolvedPadding();
        }
    }
}

void ViewGroup::resetResolvedDrawables() {
    View::resetResolvedDrawables();

    for (View*child:mChildren) {
        if (child->isLayoutDirectionInherited()) {
            child->resetResolvedDrawables();
        }
    }
}

bool ViewGroup::shouldDelayChildPressedState(){
    return true;
}

void ViewGroup::unFocus(View* focused){
   if (mFocused == nullptr) {
         View::unFocus(focused);
   } else {
         mFocused->unFocus(focused);
         mFocused = nullptr;
   }
}

View*ViewGroup::getFocusedChild(){
    return mFocused;
}

View*ViewGroup::getDeepestFocusedChild(){
    View*v=this;
    while(v){
        if(v->isFocused())return v;
        if(dynamic_cast<ViewGroup*>(v))
            v=((ViewGroup*)v)->getFocusedChild();
        else v=nullptr;
    }
    return nullptr;
}

bool ViewGroup::hasFocus()const{
    return (mPrivateFlags&PFLAG_FOCUSED)||(mFocused!=nullptr);
}

View*ViewGroup::findFocus(){
    if (isFocused()) {
        return this;
    }

    if (mFocused != nullptr) {
        return mFocused->findFocus();
    }
    return nullptr;
}

bool ViewGroup::restoreDefaultFocus(){
    if ((mDefaultFocus != nullptr)
            && (getDescendantFocusability() != FOCUS_BLOCK_DESCENDANTS)
            && ((mDefaultFocus->mViewFlags & VISIBILITY_MASK) == VISIBLE)
            && mDefaultFocus->restoreDefaultFocus()) {
        return true;
    }
    return View::restoreDefaultFocus();
}

void ViewGroup::setDragFocus(View* newDragTarget, DragEvent& event){
    View*mCurrentDragView = mCurrentDragChild;
    if (mCurrentDragView != newDragTarget /*&& !View.sCascadedDragDrop*/) {
        // Send EXITED and ENTERED notifications to the old and new drag focus views.

        const float tx = event.mX;
        const float ty = event.mY;
        const int action = event.mAction;
        ClipData* td = event.mClipData;
        // Position should not be available for ACTION_DRAG_ENTERED and ACTION_DRAG_EXITED.
        event.mX = 0;
        event.mY = 0;
        event.mClipData = nullptr;

        if (mCurrentDragView != nullptr) {
            event.mAction = DragEvent::ACTION_DRAG_EXITED;
            mCurrentDragView->callDragEventHandler(event);
        }

        if (newDragTarget != nullptr) {
            event.mAction = DragEvent::ACTION_DRAG_ENTERED;
            newDragTarget->callDragEventHandler(event);
        }

        event.mAction = action;
        event.mX = tx;
        event.mY = ty;
        event.mClipData = td;
    }

    mCurrentDragView = newDragTarget;
    mCurrentDragChild= newDragTarget;
}

bool ViewGroup::hasFocusable(bool allowAutoFocus, bool dispatchExplicit)const{
    if ((mViewFlags & VISIBILITY_MASK) != VISIBLE) {
        return false;
    }

    // Only use effective focusable value when allowed.
    if ((allowAutoFocus || (getFocusable() != FOCUSABLE_AUTO)) && isFocusable()) {
        return true;
    }

    // Determine whether we have a focused descendant.
    const int descendantFocusability = getDescendantFocusability();
    if (descendantFocusability != FOCUS_BLOCK_DESCENDANTS) {
        return hasFocusableChild(dispatchExplicit);
    }
    return false;
}

bool ViewGroup::hasFocusableChild(bool dispatchExplicit)const{
    for (auto child:mChildren){
        // In case the subclass has overridden has[Explicit]Focusable, dispatch
        // to the expected one for each child even though we share logic here.
        if ((dispatchExplicit && child->hasExplicitFocusable())
                || (!dispatchExplicit && child->hasFocusable())) {
            return true;
        }
    }
    return false;
}

void ViewGroup::setDefaultFocus(View* child){
    if ((mDefaultFocus != nullptr) && mDefaultFocus->isFocusedByDefault()) {
        return;
    }
    mDefaultFocus = child;
    if (mParent) mParent->setDefaultFocus(this);
}

void ViewGroup::clearDefaultFocus(View* child){
    if ((mDefaultFocus != child) && (mDefaultFocus != nullptr)
                && mDefaultFocus->isFocusedByDefault()) {
        return;
    }

    mDefaultFocus = nullptr;
    // Search child siblings for default focusables.
    for (View*sibling:mChildren) {
        if (sibling->isFocusedByDefault()) {
            mDefaultFocus = sibling;
            return;
        } else if (mDefaultFocus == nullptr && sibling->hasDefaultFocus()) {
            mDefaultFocus = sibling;
        }
    }

    if (mParent)mParent->clearDefaultFocus(this);
}

bool ViewGroup::hasDefaultFocus()const{
    return mDefaultFocus || View::hasDefaultFocus();
}

bool ViewGroup::onRequestFocusInDescendants(int direction,Rect* previouslyFocusedRect){
    int index;
    int increment;
    int end;
    const int count = mChildren.size();
    if ((direction & FOCUS_FORWARD) != 0) {
        index = 0;
        increment = 1;
        end = count;
    } else {
        index = count - 1;
        increment = -1;
        end = -1;
    }
    for (int i = index; i != end; i += increment) {
        View* child = mChildren[i];
        if ((child->mViewFlags & VISIBILITY_MASK) == VISIBLE) {
            if (child->requestFocus(direction, previouslyFocusedRect)) {
                return true;
            }
        }
    }
    return false;
}

bool ViewGroup::requestChildRectangleOnScreen(View* child,Rect& rectangle, bool immediate) {
    return false;
}

// android-37.1 ViewParent.java:377 default method: source-bearing face
// delegates onto the legacy virtual.
bool ViewGroup::requestChildRectangleOnScreen(View* child,Rect& rectangle,
        bool immediate, int source) {
    return requestChildRectangleOnScreen(child, rectangle, immediate);
}

namespace {
class SentinelActionMode : public ActionMode {
public:
    void setTitle(const std::string&) override {}
    void setSubtitle(const std::string&) override {}
    void setCustomView(View*) override {}
    void invalidate() override {}
    void finish() override {}
    Menu* getMenu() override { return nullptr; }
    std::string getTitle() override { return {}; }
    std::string getSubtitle() override { return {}; }
    View* getCustomView() override { return nullptr; }
    MenuInflater* getMenuInflater() override { return nullptr; }
};
SentinelActionMode gSentinelActionMode;
}
static ActionMode* const SENTINEL_ACTION_MODE = &gSentinelActionMode;

ActionMode* ViewGroup::startActionModeForChild(View* originalView, const ActionMode::Callback& callback){
    if ((mGroupFlags & FLAG_START_ACTION_MODE_FOR_CHILD_IS_TYPED) == 0) {
        mGroupFlags |= FLAG_START_ACTION_MODE_FOR_CHILD_IS_NOT_TYPED;
        ActionMode* mode = startActionModeForChild(originalView, callback, ActionMode::TYPE_PRIMARY);
        mGroupFlags &= ~FLAG_START_ACTION_MODE_FOR_CHILD_IS_NOT_TYPED;
        return mode;
    }
    return SENTINEL_ACTION_MODE;
}

ActionMode* ViewGroup::startActionModeForChild(View* originalView, const ActionMode::Callback& callback, int type){
    if ((mGroupFlags & FLAG_START_ACTION_MODE_FOR_CHILD_IS_NOT_TYPED) == 0
            && type == ActionMode::TYPE_PRIMARY) {
        mGroupFlags |= FLAG_START_ACTION_MODE_FOR_CHILD_IS_TYPED;
        ActionMode* mode = startActionModeForChild(originalView, callback);
        mGroupFlags &= ~FLAG_START_ACTION_MODE_FOR_CHILD_IS_TYPED;
        if (mode != SENTINEL_ACTION_MODE) {
            return mode;
        }
    }
    if (mParent != nullptr) {
        try {
            return mParent->startActionModeForChild(originalView, callback, type);
        } catch (...) {
            return mParent->startActionModeForChild(originalView, callback);
        }
    }
    return nullptr;
}

bool ViewGroup::requestSendAccessibilityEvent(View* child, AccessibilityEvent& event){
    if (mParent == nullptr) {
        return false;
    }
    const bool propagate = onRequestSendAccessibilityEvent(child, event);
    if (!propagate) {
        return false;
    }
    // AOSP bubbles to the parent and returns ITS result — the terminal
    // ViewRootImpl (CDROID: Window) sends to the manager. The direct send
    // here was a port addition: with recycle-on-every-exit it double-sent
    // (and double-recycled) every event ("Already in the pool").
    return mParent->requestSendAccessibilityEvent(this, event);
}

bool ViewGroup::onRequestSendAccessibilityEvent(View* child, AccessibilityEvent& event){
    if (mAccessibilityDelegate != nullptr) {
        return mAccessibilityDelegate->onRequestSendAccessibilityEvent(*this, *child, event);
    } else {
        return onRequestSendAccessibilityEventInternal(child, event);
    }
}

bool ViewGroup::onRequestSendAccessibilityEventInternal(View* child, AccessibilityEvent& event){
    return true;
}

void ViewGroup::notifySubtreeAccessibilityStateChanged(View* child, View* source, int changeType) {
    // If this is a live region, we should send a subtree change event
    // from this view. Otherwise, we can let it propagate up.
    if (getAccessibilityLiveRegion() != ACCESSIBILITY_LIVE_REGION_NONE) {
        notifyViewAccessibilityStateChangedIfNeeded(AccessibilityEvent::CONTENT_CHANGE_TYPE_SUBTREE);
    } else if (mParent != nullptr) {
        mParent->notifySubtreeAccessibilityStateChanged(this, source, changeType);
    }
}

void ViewGroup::notifySubtreeAccessibilityStateChangedIfNeeded() {
    if (!AccessibilityManager::getInstance(mContext).isEnabled() || (mAttachInfo == nullptr)) {
        return;
    }
    // If something important for a11y is happening in this subtree, make sure it's dispatched
    // from a view that is important for a11y so it doesn't get lost.
    if ((getImportantForAccessibility() != IMPORTANT_FOR_ACCESSIBILITY_NO_HIDE_DESCENDANTS)
            && !isImportantForAccessibility() && (getChildCount() > 0)) {
        ViewGroup* a11yParent = getParentForAccessibility();
        if (a11yParent!=nullptr) {
            a11yParent->notifySubtreeAccessibilityStateChangedIfNeeded();
            return;
        }
    }
    View::notifySubtreeAccessibilityStateChangedIfNeeded();
}

void ViewGroup::requestChildFocus(View*child,View*focused){
    if (getDescendantFocusability() == FOCUS_BLOCK_DESCENDANTS) {
       return;
    }
    // Unfocus us, if necessary
    View::unFocus(focused);

    // We had a previous notion of who had focus. Clear it.
    if (mFocused != child) {
        if (mFocused != nullptr)
            mFocused->unFocus(focused);
        mFocused = child;
    }
    if (mParent != nullptr) 
        mParent->requestChildFocus(this, focused);
}

bool ViewGroup::hasPointerCapture()const{
    /* AOSP: pointer capture is WINDOW-level state (View.hasPointerCapture
     * reads mAttachInfo.mPointerCapture - every view in the window reports
     * it). The port keeps the flag on the root group; a non-root group must
     * ask the root, not its own (stale) copy. */
    if (mParent != nullptr) {
        return View::hasPointerCapture();   // routes through getRootView()
    }
    return mPointerCapture;
}

void ViewGroup::requestPointerCaptureInternal(bool enabled){
    /* AOSP ViewRootImpl.requestPointerCapture (:6472-6481) routes through
     * InputManagerGlobal and the capture change arrives asynchronously; the
     * port has no input-manager round trip, so the change applies
     * immediately (same observable: onPointerCaptureChange callbacks +
     * hasPointerCapture flip on the root). */
    handlePointerCaptureChanged(enabled);
}

void ViewGroup::handlePointerCaptureChanged(bool hasCapture) {
    if (mPointerCapture == hasCapture) {
        return;
    }
    mPointerCapture = hasCapture;
    /* AOSP ViewRootImpl.handlePointerCaptureChanged (:6483-6492): dispatch
     * from the root view - here, this root group itself. */
    dispatchPointerCaptureChanged(hasCapture);
}

void ViewGroup::clearChildFocus(View* child){
    mFocused = nullptr;
    if (mParent != nullptr) {
        mParent->clearChildFocus(this);
    }
}

void ViewGroup::clearFocus(){
    if (mFocused == nullptr) {
        View::clearFocus();
    } else {
        View* focused = mFocused;
        mFocused = nullptr;
        focused->clearFocus();
    }
}

void ViewGroup::handleFocusGainInternal(int direction, Rect* previouslyFocusedRect){
    if (mFocused != nullptr) {
        mFocused->unFocus(this);
        mFocused = nullptr;
        mFocusedInCluster = nullptr;
    }
    View::handleFocusGainInternal(direction, previouslyFocusedRect);
}

void ViewGroup::focusableViewAvailable(View*v){
    if (mParent 
             // shortcut: don't report a new focusable view if we block our descendants from
             // getting focus or if we're not visible
             && (getDescendantFocusability() != FOCUS_BLOCK_DESCENDANTS)
             && ((mViewFlags & VISIBILITY_MASK) == VISIBLE)
             && (isFocusableInTouchMode() || !shouldBlockFocusForTouchscreen())
             // shortcut: don't report a new focusable view if we already are focused
             // (and we don't prefer our descendants)
             //
             // note: knowing that mFocused is non-null is not a good enough reason
             // to break the traversal since in that case we'd actually have to find
             // the focused view and make sure it wasn't FOCUS_AFTER_DESCENDANTS and
             // an ancestor of v; this will get checked for at ViewAncestor
             && !(isFocused() && getDescendantFocusability() != FOCUS_AFTER_DESCENDANTS)) {
         mParent->focusableViewAvailable(v);
     }
}

bool ViewGroup::showContextMenuForChild(View* originalView){
    if (isShowingContextMenuWithCoords()) {
        // We're being called for compatibility. Return false and let the version
        // with coordinates recurse up.
        return false;
    }
    return mParent && mParent->showContextMenuForChild(originalView);
}

bool ViewGroup::showContextMenuForChild(View* originalView, float x, float y){
    mGroupFlags |= FLAG_SHOW_CONTEXT_MENU_WITH_COORDS;
    if (showContextMenuForChild(originalView)) {
        mGroupFlags &= ~FLAG_SHOW_CONTEXT_MENU_WITH_COORDS;
        return true;
    }
    mGroupFlags &= ~FLAG_SHOW_CONTEXT_MENU_WITH_COORDS;
    return mParent && mParent->showContextMenuForChild(originalView, x, y);
}

bool ViewGroup::isShowingContextMenuWithCoords()const{
    return (mGroupFlags & FLAG_SHOW_CONTEXT_MENU_WITH_COORDS) != 0;
}

bool ViewGroup::getTouchscreenBlocksFocus()const{ 
    return mGroupFlags & FLAG_TOUCHSCREEN_BLOCKS_FOCUS;
}

bool ViewGroup::shouldBlockFocusForTouchscreen()const{
    return getTouchscreenBlocksFocus()&&!( isKeyboardNavigationCluster()&& (hasFocus()||(findKeyboardNavigationCluster() != this)));
}

bool ViewGroup::dispatchActivityResult(const std::string& who, int requestCode, int resultCode, Intent data){
    if (View::dispatchActivityResult(who, requestCode, resultCode, data)) {
        return true;
    }
    for (auto child:mChildren){
        if (child->dispatchActivityResult(who, requestCode, resultCode, data)) {
            return true;
        }
    }
    return false;
}

View* ViewGroup::focusSearch(View* focused, int direction){
    if (isRootNamespace()) {
        // root namespace means we should consider ourselves the top of the
        // tree for focus searching; otherwise we could be focus searching
        // into other tabs.  see LocalActivityManager and TabHost for more info.
        return FocusFinder::getInstance().findNextFocus((ViewGroup*)this, focused, direction);
    } else if (mParent != nullptr) {
        return mParent->focusSearch(focused, direction);
    }
    return nullptr;
}

void ViewGroup::offsetDescendantRectToMyCoords(const View* descendant,Rect& rect)const{
    offsetRectBetweenParentAndChild(descendant, rect, true, false);
}

void ViewGroup::offsetRectIntoDescendantCoords(const View* descendant, Rect& rect)const{
    offsetRectBetweenParentAndChild(descendant, rect, false, false);
}

void ViewGroup::offsetRectBetweenParentAndChild(const View* descendant,Rect&rect,bool offsetFromChildToParent, bool clipToBounds)const{
    // already in the same coord system :)
    if (descendant == this) return;

    View* theParent = descendant->getParent();

        // search and offset up to the parent
    while ((theParent != nullptr) && (theParent != this)) {

        if (offsetFromChildToParent) {
            rect.offset(descendant->mLeft - descendant->mScrollX,
                    descendant->mTop - descendant->mScrollY);
            if (clipToBounds) {
               View* p =  theParent;
               bool intersected = rect.intersect(0, 0,p->getWidth(),p->getHeight());
               if (!intersected)  rect.setEmpty();
            }
        } else {
            if (clipToBounds) {
                View* p =theParent;
                bool intersected = rect.intersect(0, 0,p->getWidth(),p->getHeight());
                if (!intersected) rect.setEmpty();
            }
            rect.offset(descendant->mScrollX - descendant->mLeft,
                        descendant->mScrollY - descendant->mTop);
       }

       descendant = theParent;
       theParent = descendant->getParent();
   }

   // now that we are up to this view, need to offset one more time
   // to get into our coordinate space
   if (theParent == this) {
        if (offsetFromChildToParent) {
            rect.offset(descendant->mLeft - descendant->mScrollX,
                    descendant->mTop - descendant->mScrollY);
        } else {
            rect.offset(descendant->mScrollX - descendant->mLeft,
                    descendant->mScrollY - descendant->mTop);
        }
   } else {
         // 36 (ViewGroup.java:6343): a non-descendant is a hard
         // IllegalArgumentException, not a log-and-continue.
         throw std::invalid_argument("parameter must be a descendant of this view");
   }
}

void ViewGroup::offsetChildrenTopAndBottom(int offset){
    bool bInvalidate = false;
    for (auto v:mChildren) {
        v->mTop +=offset;
        v->mBottom+=offset;
        if(v->mRenderNode!=nullptr){
            bInvalidate = true;
            v->mRenderNode->offsetTopAndBottom(offset);
        }
    }
    if (bInvalidate) {
        invalidateViewProperty(false, false);
    }
    notifySubtreeAccessibilityStateChangedIfNeeded();
}

bool ViewGroup::getChildVisibleRect(View*child,Rect&r,Point*offset){
    return getChildVisibleRect(child,r,offset,false);
}

bool ViewGroup::getChildVisibleRect(View*child,Rect&r,Point*offset,bool forceParentCheck){
    // It doesn't make a whole lot of sense to call this on a view that isn't attached,
    // but for some simple tests it can be useful. If we don't have attach info this
    // will allocate memory.
    RectF rect;
    rect.set(r.left,r.top,r.width,r.height);

    if (!child->hasIdentityMatrix()) {
        Cairo::Rectangle tmp = { rect.left, rect.top, rect.width, rect.height };
        child->getMatrix().transform_rectangle(tmp);
        rect.left   = tmp.x;
        rect.top    = tmp.y;
        rect.width  = tmp.width;
        rect.height = tmp.height;
    }

    const int dx = child->mLeft - mScrollX;
    const int dy = child->mTop - mScrollY;

    rect.offset(dx, dy);

    if (offset != nullptr) {
        if (!child->hasIdentityMatrix()) {
            double position[2];
            position[0] = offset->x;
            position[1] = offset->y;
            child->getMatrix().transform_point(position[0],position[1]);
            offset->x = std::round(position[0]);
            offset->y = std::round(position[1]);
        }
        offset->x += dx;
        offset->y += dy;
    }

    const int width = mRight - mLeft;
    const int height = mBottom - mTop;

    bool rectIsVisible = true;
    if (mParent == nullptr || mParent->getClipChildren()) {
        // Clip to bounds.
        rectIsVisible = rect.intersect(0, 0, width, height);
    }

    if ((forceParentCheck || rectIsVisible)  && ((mGroupFlags & CLIP_TO_PADDING_MASK) == CLIP_TO_PADDING_MASK)) {
        // Clip to padding.
        rectIsVisible = rect.intersect(mPaddingLeft, mPaddingTop, 
			width - mPaddingRight-mPaddingLeft, height - mPaddingBottom-mPaddingTop);
    }

    if ((forceParentCheck || rectIsVisible) && (mClipBounds.empty()==false)) {
        // Clip to clipBounds.
        rectIsVisible = rect.intersect(mClipBounds.left, mClipBounds.top, mClipBounds.width, mClipBounds.height);
    }
    r.set((int) floor(rect.left), (int) floor(rect.top), (int) ceil(rect.width), (int) ceil(rect.height));

    if ((forceParentCheck || rectIsVisible) && mParent) {
        if (1/*mParent instanceof ViewGroup*/) {
            rectIsVisible = mParent->getChildVisibleRect(this, r, offset, forceParentCheck);
        } else {
            rectIsVisible = mParent->getChildVisibleRect(this, r, offset);
        }
    }
    return rectIsVisible;
}

void ViewGroup::suppressLayout(bool suppress) {
    mSuppressLayout = suppress;
    if (!suppress) {
        if (mLayoutCalledWhileSuppressed) {
            requestLayout();
            mLayoutCalledWhileSuppressed = false;
        }
    }
}

bool ViewGroup::isLayoutSuppressed() const{
    return mSuppressLayout;
}

bool ViewGroup::gatherTransparentRegion(const Cairo::RefPtr<Cairo::Region>&region){
     // If no transparent regions requested, we are always opaque.
     const bool meOpaque = (mPrivateFlags & View::PFLAG_REQUEST_TRANSPARENT_REGIONS) == 0;
     if (meOpaque && (region == nullptr)) {
         // The caller doesn't care about the region, so stop now.
         return true;
     }
     View::gatherTransparentRegion(region);
     // Instead of naively traversing the view tree, we have to traverse according to the Z
     // order here. We need to go with the same order as dispatchDraw().
     // One example is that after surfaceView punch a hole, we will still allow other views drawn
     // on top of that hole. In this case, those other views should be able to cut the
     // transparent region into smaller area.
     const size_t childrenCount = mChildren.size();
     bool noneOfTheChildrenAreTransparent = true;
     if (childrenCount > 0) {
         std::vector<View*> preorderedList = buildOrderedChildList();
         const bool customOrder = preorderedList.empty()  && isChildrenDrawingOrderEnabled();
         for (size_t i = 0; i < childrenCount; i++) {
             const int childIndex = getAndVerifyPreorderedIndex(childrenCount, i, customOrder);
             View* child = getAndVerifyPreorderedView(preorderedList, mChildren, childIndex);
             if (((child->mViewFlags & VISIBILITY_MASK) == VISIBLE) || (child->getAnimation() != nullptr)) {
                 if (!child->gatherTransparentRegion(region)) {
                     noneOfTheChildrenAreTransparent = false;
                 }
             }
         }
         preorderedList.clear();
     }
     return meOpaque || noneOfTheChildrenAreTransparent;
}

void ViewGroup::layout(int l, int t, int w, int h) {
    if (!mSuppressLayout && (mTransition == nullptr || !mTransition->isChangingLayout())) {
        if (mTransition != nullptr) {
            mTransition->layoutChange(this);
        }
        View::layout(l, t, w, h);
    } else {
        // record the fact that we noop'd it; request layout when transition finishes
        mLayoutCalledWhileSuppressed = true;
    }
}

bool ViewGroup::canAnimate()const{
    return mLayoutAnimationController!=nullptr;
}

void ViewGroup::startLayoutAnimation() {
    if (mLayoutAnimationController) {
        mGroupFlags |= FLAG_RUN_ANIMATION;
        requestLayout();
    }
}

void ViewGroup::scheduleLayoutAnimation() {
    mGroupFlags |= FLAG_RUN_ANIMATION;
}

void ViewGroup::setLayoutAnimation(LayoutAnimationController* controller) {
    if (mLayoutAnimationController != controller){
        delete mLayoutAnimationController;
    }
    mLayoutAnimationController = controller;
    if (mLayoutAnimationController) {
        mGroupFlags |= FLAG_RUN_ANIMATION;
    }
}

LayoutAnimationController*ViewGroup::getLayoutAnimation() {
    return mLayoutAnimationController;
}

void ViewGroup::setLayoutAnimationListener(const Animation::AnimationListener& animationListener){
    if (!mAnimationListener) mAnimationListener.reset(new Animation::AnimationListener(animationListener));
    else *mAnimationListener = animationListener;
}

void ViewGroup::requestTransitionStart(LayoutTransition* transition){
    // AOSP hands the request to the ViewRootImpl host above the tree. CDROID's
    // host is the Window itself (a ViewGroup subclass whose override records
    // the pending transition). The walk must stop at the tree root: when the
    // root is a plain ViewGroup with no Window host (gui_test trees, detached
    // subtrees) recursing into it re-enters this same method forever —
    // getRootView() keeps returning the same root — and overflows the stack.
    ViewGroup* root = getRootView();
    if (root != nullptr && root != this) {
        root->requestTransitionStart(transition);
    }
}

bool ViewGroup::resolveRtlPropertiesIfNeeded(){
    const bool result = View::resolveRtlPropertiesIfNeeded();
    // We dont need to resolve the children RTL properties if nothing has changed for the parent
    if (result) {
        for (View*child:mChildren) {
            if (child->isLayoutDirectionInherited()) {
                child->resolveRtlPropertiesIfNeeded();
            }
        }
    }
    return result;
}

bool ViewGroup::resolveLayoutDirection() {
    const bool result = View::resolveLayoutDirection();
    if (result) {
        int count = getChildCount();
        for (View*child:mChildren) {
            if (child->isLayoutDirectionInherited()) {
                child->resolveLayoutDirection();
            }
        }
    }
    return result;
}

bool ViewGroup::resolveTextDirection() {
    const bool result = View::resolveTextDirection();
    if (result) {
        for (View*child:mChildren) {
            if (child->isTextDirectionInherited()) {
                child->resolveTextDirection();
            }
        }
    }
    return result;
}

bool ViewGroup::resolveTextAlignment() {
    const bool result = View::resolveTextAlignment();
    if (result) {
        for (View*child:mChildren) {
            if (child->isTextAlignmentInherited()) {
                child->resolveTextAlignment();
            }
        }
    }
    return result;
}

void ViewGroup::resolvePadding() {
    View::resolvePadding();
    const int count = getChildCount();
    for (int i = 0; i < count; i++) {
        View* child = getChildAt(i);
        if (child->isLayoutDirectionInherited() && !child->isPaddingResolved()) {
            child->resolvePadding();
        }
    }
}

void ViewGroup::resolveDrawables() {
    View::resolveDrawables();
    for (View*child:mChildren) {
        if (child->isLayoutDirectionInherited() && !child->areDrawablesResolved()) {
            child->resolveDrawables();
        }
    }
}

void ViewGroup::resolveLayoutParams() {
    View::resolveLayoutParams();
    const int count = getChildCount();
    for (int i = 0; i < count; i++) {
        View* child = getChildAt(i);
        child->resolveLayoutParams();
    }
}

void ViewGroup::resetResolvedTextDirection(){
    View::resetResolvedTextDirection();

    const int count = getChildCount();
    for (int i = 0; i < count; i++) {
        View* child = getChildAt(i);
        if (child->isTextDirectionInherited()) {
            child->resetResolvedTextDirection();
        }
    }
}

void ViewGroup::resetResolvedTextAlignment(){
    View::resetResolvedTextAlignment();
    const int count = getChildCount();
    for (int i = 0; i < count; i++) {
        View* child = getChildAt(i);
        if (child->isTextAlignmentInherited()) {
            child->resetResolvedTextAlignment();
        }
    }
}

void ViewGroup::resetResolvedLayoutDirection() {
    View::resetResolvedLayoutDirection();

    const int count = getChildCount();
    for (int i = 0; i < count; i++) {
        View* child = getChildAt(i);
        if (child->isLayoutDirectionInherited()) {
            child->resetResolvedLayoutDirection();
        }
    }
}

Animation::AnimationListener ViewGroup::getLayoutAnimationListener(){
    return mAnimationListener ? *mAnimationListener : Animation::AnimationListener{};
}

void ViewGroup::setLayoutTransition(LayoutTransition* transition) {
    if (mTransition != nullptr) {
        LayoutTransition* previous = mTransition;
        previous->cancel();
        previous->removeTransitionListener(mLayoutTransitionListener);
        /* GC translation for the handoff: AOSP keeps the replaced transition
         * alive, so the pending layout listeners it left on OUR children are
         * harmless zombies the GC eventually reclaims. A C++ app deletes the
         * replaced transition (else it leaks), and the transition's own dtor
         * sweep only reaches window-attached children — a standalone tree
         * would fire the stale `this` capture on freed memory at the next
         * layout. At THIS point every child in its map is ours and alive:
         * detach them here. */
        previous->detachLayoutChangeListeners();
    }
    mTransition = transition;
    if (mTransition != nullptr) {
        mTransition->addTransitionListener(mLayoutTransitionListener);
    }
}

LayoutTransition* ViewGroup::getLayoutTransition()const{
    return mTransition;
}

void ViewGroup::bindLayoutAnimation(View* child){
    Animation* a = mLayoutAnimationController->getAnimationForView(child);
    child->setAnimation(a);
}

void ViewGroup::attachLayoutAnimationParameters(View* child,LayoutParams* params, int index, int count) {
    LayoutAnimationController::AnimationParameters* animationParams = params->layoutAnimationParameters;
    if (animationParams == nullptr) {
        animationParams = new LayoutAnimationController::AnimationParameters();
        params->layoutAnimationParameters = animationParams;
    }

    animationParams->count = count;
    animationParams->index = index;
}

void ViewGroup::notifyAnimationListener(){
    mGroupFlags &= ~FLAG_NOTIFY_ANIMATION_LISTENER;
    mGroupFlags |= FLAG_ANIMATION_DONE;

    if (mAnimationListener && mAnimationListener->onAnimationEnd){
        post([this](){
            mAnimationListener->onAnimationEnd(*mLayoutAnimationController->getAnimation());
        });
    }
    invalidate(true);
}

void ViewGroup::addFocusables(std::vector<View*>& views, int direction, int focusableMode){
    const int focusableCount = views.size();

    const int descendantFocusability = getDescendantFocusability();
    const bool blockFocusForTouchscreen = shouldBlockFocusForTouchscreen();
    const bool focusSelf = (isFocusableInTouchMode() || !blockFocusForTouchscreen);

    if (descendantFocusability == FOCUS_BLOCK_DESCENDANTS) {
        if (focusSelf) {
            View::addFocusables(views, direction, focusableMode);
        }
        return;
    }

    if (blockFocusForTouchscreen) {
        focusableMode |= FOCUSABLES_TOUCH_MODE;
    }

    if ((descendantFocusability == FOCUS_BEFORE_DESCENDANTS) && focusSelf) {
        View::addFocusables(views, direction, focusableMode);
    }

    std::vector<View*> children;
    for(auto c:mChildren){
        if(c->getVisibility()==View::VISIBLE)
           children.push_back(c);
    };
    FocusFinder::sort(children, 0, children.size(), this, isLayoutRtl());
    for (int i = 0; i < children.size(); ++i) {
        children[i]->addFocusables(views, direction, focusableMode);
    }

    // When set to FOCUS_AFTER_DESCENDANTS, we only add ourselves if
    // there aren't any focusable descendants.  this is
    // to avoid the focus search finding layouts when a more precise search
    // among the focusable children would be more interesting.
    if ((descendantFocusability == FOCUS_AFTER_DESCENDANTS) && focusSelf
            && (focusableCount == views.size())) {
        View::addFocusables(views, direction, focusableMode);
    }
}

void ViewGroup::clearFocusedInCluster(){
    View* top = findKeyboardNavigationCluster();
    ViewGroup* parent = this;
    do {
        parent->mFocusedInCluster = nullptr;
        if (parent == top)break;
        parent = parent->getParent();
    } while (parent);
}

void ViewGroup::clearFocusedInCluster(View* child) {
    if (mFocusedInCluster != child) {
        return;
    }
    clearFocusedInCluster();
}

bool ViewGroup::restoreFocusInCluster(int direction){
    // 36 (ViewGroup.java:3428-3439).
    if (isKeyboardNavigationCluster()) {
        const bool blockedFocus = getTouchscreenBlocksFocus();
        setTouchscreenBlocksFocusNoRefocus(false);
        const bool restored = restoreFocusInClusterInternal(direction);
        setTouchscreenBlocksFocusNoRefocus(blockedFocus);
        return restored;
    }
    return restoreFocusInClusterInternal(direction);
}

bool ViewGroup::restoreFocusInClusterInternal(int direction){
    // 36 (ViewGroup.java:3442-3450): the remembered focus-in-cluster view
    // wins first (if visible and descendants not blocked), else the base
    // restore (default focus / requestFocus).
    if (mFocusedInCluster != nullptr
            && getDescendantFocusability() != FOCUS_BLOCK_DESCENDANTS
            && (mFocusedInCluster->mViewFlags & VISIBILITY_MASK) == VISIBLE
            && mFocusedInCluster->restoreFocusInCluster(direction)) {
        return true;
    }
    return View::restoreFocusInCluster(direction);
}

void ViewGroup::addKeyboardNavigationClusters(std::vector<View*>&views,int direction){
    const int focusableCount = views.size();

    if (isKeyboardNavigationCluster()) {
        // Cluster-navigation can enter a touchscreenBlocksFocus cluster, so temporarily
        // disable touchscreenBlocksFocus to evaluate whether it contains focusables.
        bool blockedFocus = getTouchscreenBlocksFocus();
        setTouchscreenBlocksFocusNoRefocus(false);
        View::addKeyboardNavigationClusters(views, direction);
        setTouchscreenBlocksFocusNoRefocus(blockedFocus);
    } else {
        View::addKeyboardNavigationClusters(views, direction);
    }

    if (focusableCount != views.size()) {
        // No need to look for groups inside a group.
        return;
    }

    if (getDescendantFocusability() == FOCUS_BLOCK_DESCENDANTS) {
        return;
    }

    int count = 0;
    std::vector<View*>visibleChildren;
    for (View*child:mChildren){
        if ((child->mViewFlags & VISIBILITY_MASK) == VISIBLE) {
            visibleChildren.push_back(child);
            count++;
        }
    }
    FocusFinder::sort(visibleChildren, 0, count, this, isLayoutRtl());
    for (View*view:visibleChildren){
        view->addKeyboardNavigationClusters(views, direction);
    }
}

void ViewGroup::setTouchscreenBlocksFocus(bool touchscreenBlocksFocus){
    if (touchscreenBlocksFocus) {
        mGroupFlags |= FLAG_TOUCHSCREEN_BLOCKS_FOCUS;
        if (hasFocus() && !isKeyboardNavigationCluster()) {
            View* focusedChild = getDeepestFocusedChild();
            if (!focusedChild->isFocusableInTouchMode()) {
                View* newFocus = View::focusSearch((int)FOCUS_FORWARD);
                if (newFocus) newFocus->requestFocus();
            }
        }
    } else {
        mGroupFlags &= ~FLAG_TOUCHSCREEN_BLOCKS_FOCUS;
    }    
}

void ViewGroup::setTouchscreenBlocksFocusNoRefocus(bool touchscreenBlocksFocus) {
    if (touchscreenBlocksFocus) {
        mGroupFlags |= FLAG_TOUCHSCREEN_BLOCKS_FOCUS;
    } else {
        mGroupFlags &= ~FLAG_TOUCHSCREEN_BLOCKS_FOCUS;
    }
}

void ViewGroup::transformPointToViewLocal(float point[2],View&child) {
     point[0] += mScrollX - child.mLeft;
     point[1] += mScrollY - child.mTop;
     double x= point[0];
     double y= point[1];
     if (!child.hasIdentityMatrix()) {
         child.getInverseMatrix().transform_point(x,y);
         point[0]=x;
         point[1]=y;
     }
}

int ViewGroup::getLayoutMode(){
    if(mLayoutMode==LAYOUT_MODE_UNDEFINED){
        const int inheritedLayoutMode=mParent?mParent->getLayoutMode():LAYOUT_MODE_DEFAULT;
        setLayoutMode(inheritedLayoutMode,false);
    }
    return mLayoutMode;
}

void ViewGroup::setLayoutMode(int layoutMode) {
    if (mLayoutMode != layoutMode) {
        invalidateInheritedLayoutMode(layoutMode);
        setLayoutMode(layoutMode, layoutMode != LAYOUT_MODE_UNDEFINED);
        requestLayout();
    }
}

void ViewGroup::setLayoutMode(int layoutMode, bool explicitly) {
    mLayoutMode = layoutMode;
    setBooleanFlag(FLAG_LAYOUT_MODE_WAS_EXPLICITLY_SET, explicitly);
}

void ViewGroup::invalidateInheritedLayoutMode(int layoutModeOfRoot){
    if ((mLayoutMode == LAYOUT_MODE_UNDEFINED) || (mLayoutMode == layoutModeOfRoot)
            || hasBooleanFlag(FLAG_LAYOUT_MODE_WAS_EXPLICITLY_SET)) {
        return;
    }
    setLayoutMode(LAYOUT_MODE_UNDEFINED, false);
    // apply recursively
    for (auto child:mChildren) {
        child->invalidateInheritedLayoutMode(layoutModeOfRoot);
    }
}

bool ViewGroup::isTransformedTouchPointInView(float x,float y, View& child,Point*outLocalPoint) {
    float point[2] ={x,y};
    transformPointToViewLocal(point,child);
    const bool isInView=child.pointInView(point[0],point[1],0);
    if(isInView && outLocalPoint != nullptr) {
        outLocalPoint->set(point[0], point[1]);
    }
    return isInView;
}

bool ViewGroup::onStartNestedScroll(View* child, View* target, int nestedScrollAxes){
    return onStartNestedScroll(child,target,nestedScrollAxes,TYPE_TOUCH);
}

bool ViewGroup::onStartNestedScroll(View* child, View* target, int nestedScrollAxes,int type){
    return false;
}

void ViewGroup::onNestedScrollAccepted(View* child, View* target, int axes){
    onNestedScrollAccepted(child,target,axes,TYPE_TOUCH);
}

void ViewGroup::onNestedScrollAccepted(View* child, View* target, int axes,int type){
    mNestedScrollAxes = axes;
}

void ViewGroup::onStopNestedScroll(View* child){
    onStopNestedScroll(child,TYPE_TOUCH);
}

void ViewGroup::onStopNestedScroll(View* child,int type){
    // Stop any recursive nested scrolling.
    stopNestedScroll();
    mNestedScrollAxes = 0;
}

void ViewGroup::onNestedScroll(View* target, int dxConsumed, int dyConsumed,int dxUnconsumed, int dyUnconsumed){
    onNestedScroll(target,dxConsumed, dyConsumed, dxUnconsumed, dyUnconsumed, TYPE_TOUCH);
}

void ViewGroup::onNestedScroll(View* target, int dxConsumed, int dyConsumed,int dxUnconsumed, int dyUnconsumed, int type){
    int consumed[2];
    onNestedScroll(target,dxConsumed,dyConsumed,dxUnconsumed,dyUnconsumed,type,consumed);
}

void ViewGroup::onNestedScroll(View* target, int dxConsumed, int dyConsumed,int dxUnconsumed, int dyUnconsumed, int type,int*consumed){
    // Re-dispatch up the tree by default
    dispatchNestedScroll(dxConsumed, dyConsumed, dxUnconsumed, dyUnconsumed, nullptr);
}

void ViewGroup::onNestedPreScroll(View* target, int dx, int dy, int*consumed){
    onNestedPreScroll(target,dx, dy, consumed,TYPE_TOUCH);
}

void ViewGroup::onNestedPreScroll(View* target, int dx, int dy, int*consumed,int type){
    dispatchNestedPreScroll(dx, dy, consumed, nullptr/*offsetInWindow*/);
}

int  ViewGroup::getNestedScrollAxes(){
    return mNestedScrollAxes;
}

bool ViewGroup::onNestedFling(View* target, float velocityX, float velocityY, bool consumed){
    return true;
}

bool ViewGroup::onNestedPreFling(View* target, float velocityX, float velocityY){
    return true;
}

void ViewGroup::setMotionEventSplittingEnabled(bool split) {
    // TODO Applications really shouldn't change this setting mid-touch event,
    // but perhaps this should handle that case and send ACTION_CANCELs to any child views
    // with gestures in progress when this is changed.
    if (split) {
        mGroupFlags |= FLAG_SPLIT_MOTION_EVENTS;
    } else {
        mGroupFlags &= ~FLAG_SPLIT_MOTION_EVENTS;
    }
}

bool ViewGroup::isMotionEventSplittingEnabled()const{
   return (mGroupFlags & FLAG_SPLIT_MOTION_EVENTS) == FLAG_SPLIT_MOTION_EVENTS;
}

bool ViewGroup::isTransitionGroup() const{
    if ((mGroupFlags & FLAG_IS_TRANSITION_GROUP_SET) != 0) {
        return ((mGroupFlags & FLAG_IS_TRANSITION_GROUP) != 0);
    } else {
        ViewOutlineProvider outlineProvider = getOutlineProvider();
        return (getBackground() != nullptr) || !getTransitionName().empty() ||
                (outlineProvider != nullptr && outlineProvider != OutlineProvider::BACKGROUND);
    }
}

void ViewGroup::setTransitionGroup(bool isTransitionGroup) {
    mGroupFlags |= FLAG_IS_TRANSITION_GROUP_SET;
    if (isTransitionGroup) {
        mGroupFlags |= FLAG_IS_TRANSITION_GROUP;
    } else {
        mGroupFlags &= ~FLAG_IS_TRANSITION_GROUP;
    }
}

void ViewGroup::requestDisallowInterceptTouchEvent(bool disallowIntercept){
    if (disallowIntercept == ((mGroupFlags & FLAG_DISALLOW_INTERCEPT) != 0)) {
        // We're already in this state, assume our ancestors are too
        return;
    }

    if (disallowIntercept) {
        mGroupFlags |= FLAG_DISALLOW_INTERCEPT;
    } else {
        mGroupFlags &= ~FLAG_DISALLOW_INTERCEPT;
    }

    // Pass it up to our parent
    if (mParent) mParent->requestDisallowInterceptTouchEvent(disallowIntercept);
}

bool ViewGroup::onInterceptTouchEvent(MotionEvent& ev){
    if( ev.isFromSource(InputDevice::SOURCE_MOUSE)
        && (ev.getAction() == MotionEvent::ACTION_DOWN)
        && ev.isButtonPressed(MotionEvent::BUTTON_PRIMARY)
        && isOnScrollbarThumb(ev.getXDispatchLocation(0), ev.getYDispatchLocation(0)) )
        return true;
    return false; 
}

void ViewGroup::onDescendantInvalidated(View* child,View* target){
    mPrivateFlags |= (target->mPrivateFlags & PFLAG_DRAW_ANIMATION);

    if ((target->mPrivateFlags & ~PFLAG_DIRTY_MASK) != 0) {
        // We lazily use PFLAG_DIRTY, since computing opaque isn't worth the potential
        // optimization in provides in a DisplayList world.
        mPrivateFlags = (mPrivateFlags & ~PFLAG_DIRTY_MASK) | PFLAG_DIRTY;

        // simplified invalidateChildInParent behavior: clear cache validity to be safe...
        mPrivateFlags &= ~PFLAG_DRAWING_CACHE_VALID;
    }

    // ... and mark inval if in software layer that needs to repaint (hw handled in native)
    if (mLayerType == LAYER_TYPE_SOFTWARE) {
        // Layered parents should be invalidated. Escalate to a full invalidate (and note that
        // we do this after consuming any relevant flags from the originating descendant)
        mPrivateFlags |= PFLAG_INVALIDATED | PFLAG_DIRTY;
        target = this;
    }

    if (mParent != nullptr) {
        mParent->onDescendantInvalidated(this, target);
    }
}

bool ViewGroup::dispatchKeyEventPreIme(KeyEvent& event){
    // AOSP ViewGroup.java:1963: the FOCUSED child (with bounds) sees the
    // pre-IME key; this view only when it is itself the focus.
    LOGD("preIme vg=%p focused=%p flags=%x fflags=%x code=%d", this, mFocused,
            mPrivateFlags, mFocused ? mFocused->mPrivateFlags : 0, event.getKeyCode());
    if ((mPrivateFlags & (PFLAG_FOCUSED | PFLAG_HAS_BOUNDS))
            == (PFLAG_FOCUSED | PFLAG_HAS_BOUNDS)) {
        return View::dispatchKeyEventPreIme(event);
    } else if (mFocused != nullptr && (mFocused->mPrivateFlags & PFLAG_HAS_BOUNDS)
            == PFLAG_HAS_BOUNDS) {
        return mFocused->dispatchKeyEventPreIme(event);
    }
    return false;
}

bool ViewGroup::dispatchKeyEvent(KeyEvent&event){
    if (mInputEventConsistencyVerifier)
        mInputEventConsistencyVerifier->onKeyEvent(event, 1);
    if ((mPrivateFlags & (PFLAG_FOCUSED | PFLAG_HAS_BOUNDS))
          == (PFLAG_FOCUSED | PFLAG_HAS_BOUNDS)) {
        if (View::dispatchKeyEvent(event)) {
            return true;
        }
    } else if ( (mFocused != nullptr) && ((mFocused->mPrivateFlags & PFLAG_HAS_BOUNDS)
            == PFLAG_HAS_BOUNDS) ){
        if (mFocused->dispatchKeyEvent(event)) {
            return true;
        }
    }
    if (mInputEventConsistencyVerifier)
        mInputEventConsistencyVerifier->onUnhandledEvent(event, 1);
    return false;
}

bool ViewGroup::dispatchKeyShortcutEvent(KeyEvent&event){
    if ((mPrivateFlags & (PFLAG_FOCUSED | PFLAG_HAS_BOUNDS))
            == (PFLAG_FOCUSED | PFLAG_HAS_BOUNDS)) {
        return View::dispatchKeyShortcutEvent(event);
    } else if (mFocused && ((mFocused->mPrivateFlags & PFLAG_HAS_BOUNDS)
            == PFLAG_HAS_BOUNDS) ) {
        return mFocused->dispatchKeyShortcutEvent(event);
    }
    return false;
}

bool ViewGroup::dispatchTrackballEvent(MotionEvent& event) {
    if (mInputEventConsistencyVerifier) {
        mInputEventConsistencyVerifier->onTrackballEvent(event, 1);
    }

    if ((mPrivateFlags & (PFLAG_FOCUSED | PFLAG_HAS_BOUNDS))
            == (PFLAG_FOCUSED | PFLAG_HAS_BOUNDS)) {
        if (View::dispatchTrackballEvent(event)) {
            return true;
        }
    } else if (mFocused  && ((mFocused->mPrivateFlags & PFLAG_HAS_BOUNDS)
            == PFLAG_HAS_BOUNDS) ) {
        if (mFocused->dispatchTrackballEvent(event)) {
            return true;
        }
    }

    if (mInputEventConsistencyVerifier) {
        mInputEventConsistencyVerifier->onUnhandledEvent(event, 1);
    }
    return false;
}

bool ViewGroup::dispatchCapturedPointerEvent(MotionEvent& event){
   if ((mPrivateFlags & (PFLAG_FOCUSED | PFLAG_HAS_BOUNDS))
            == (PFLAG_FOCUSED | PFLAG_HAS_BOUNDS)) {
        if (View::dispatchCapturedPointerEvent(event)) {
            return true;
        }
    } else if (mFocused && (mFocused->mPrivateFlags & PFLAG_HAS_BOUNDS)
            == PFLAG_HAS_BOUNDS) {
        if (mFocused->dispatchCapturedPointerEvent(event)) {
            return true;
        }
    }
    return false;
}

void ViewGroup::dispatchPointerCaptureChanged(bool hasCapture){
    /* AOSP ViewGroup.java:2051-2059: exit hover targets, self, then EVERY
     * child - a broadcast (the CTS asserts every view in the hierarchy is
     * notified, :351-358). */
    exitHoverTargets();
    View::dispatchPointerCaptureChanged(hasCapture);
    for (View* child : mChildren) {
        child->dispatchPointerCaptureChanged(hasCapture);
    }
}

MotionEvent* ViewGroup::getTransformedMotionEvent(MotionEvent& event, View* child)const{
    const float offsetX = mScrollX - child->mLeft;
    const float offsetY = mScrollY - child->mTop;
    MotionEvent* transformedEvent = MotionEvent::obtain(event);
    transformedEvent->offsetLocation(offsetX, offsetY);
    if (!child->hasIdentityMatrix()) {
        transformedEvent->transform(child->getInverseMatrix());
    }
    return transformedEvent;
}

bool ViewGroup::dispatchTouchEvent(MotionEvent&ev){
    const int action = ev.getAction();
    const int actionMasked=ev.getActionMasked();
    const float xf = ev.getX();
    const float yf = ev.getY();
    const float scrolledXFloat = xf + mScrollX;
    const float scrolledYFloat = yf + mScrollY;

    if (mInputEventConsistencyVerifier)
        mInputEventConsistencyVerifier->onTouchEvent(ev, 1);

    if (ev.isTargetAccessibilityFocus() && isAccessibilityFocusedViewOrHost()) {
         ev.setTargetAccessibilityFocus(false);
    }

    bool handled = false;
    if(onFilterTouchEventForSecurity(ev)){
        if (actionMasked == MotionEvent::ACTION_DOWN) {
            cancelAndClearTouchTargets(&ev);
            resetTouchState();
        }
        // Check for interception.
        bool intercepted = false;
        if((actionMasked == MotionEvent::ACTION_DOWN)||mFirstTouchTarget){
            const bool disallowIntercept = (mGroupFlags & FLAG_DISALLOW_INTERCEPT) != 0;
            if (!disallowIntercept) {
                intercepted = onInterceptTouchEvent(ev);
                ev.setAction(action); // restore action in case it was changed
            }
        }else{
            intercepted=true;
        }
        
        if (intercepted || mFirstTouchTarget != nullptr) {
             ev.setTargetAccessibilityFocus(false);
        }
        // Check for cancelation.
        const bool canceled = resetCancelNextUpFlag(this)|| actionMasked == MotionEvent::ACTION_CANCEL;
        const bool isMouseEvent = ev.getSource() == InputDevice::SOURCE_MOUSE;
        const bool split = (mGroupFlags & FLAG_SPLIT_MOTION_EVENTS)&& (!isMouseEvent);
        TouchTarget* newTouchTarget = nullptr;
        bool alreadyDispatchedToNewTouchTarget = false;

        if(!canceled && !intercepted){
            View* childWithAccessibilityFocus = ev.isTargetAccessibilityFocus() ? findChildWithAccessibilityFocus() : nullptr;
            if( (actionMasked == MotionEvent::ACTION_DOWN) || (split && (actionMasked == MotionEvent::ACTION_POINTER_DOWN))
               || (actionMasked == MotionEvent::ACTION_HOVER_MOVE) ){
                const int actionIndex = ev.getActionIndex(); // always 0 for down
                const int idBitsToAssign = split ? (1 << ev.getPointerId(actionIndex)) : TouchTarget::ALL_POINTER_IDS;

                removePointersFromTouchTargets(idBitsToAssign);
                const int childrenCount = mChildren.size();
                if (/*(newTouchTarget == nullptr) &&*/ childrenCount){
                    const int x = ev.getXDispatchLocation(actionIndex);
                    const int y = ev.getYDispatchLocation(actionIndex);

                    std::vector<View*>preorderedList = buildTouchDispatchChildList();
                    const bool customOrder = preorderedList.empty() && isChildrenDrawingOrderEnabled();
                    std::vector<View*>&children = mChildren;
                    for(int i = childrenCount-1;i >= 0;i--){
                        const int childIndex = getAndVerifyPreorderedIndex(childrenCount, i, customOrder);
                        View* child = getAndVerifyPreorderedView(preorderedList, children, childIndex);

                        if (childWithAccessibilityFocus != nullptr) {
                            if (childWithAccessibilityFocus != child) {
                                continue;
                            }
                            childWithAccessibilityFocus = nullptr;
                            i = childrenCount;
                        }

                        if (!canViewReceivePointerEvents(*child) || !isTransformedTouchPointInView(x, y,*child, nullptr)) {
                            ev.setTargetAccessibilityFocus(false);
                            continue;
                        }

                        newTouchTarget = getTouchTarget(child);
                        if (newTouchTarget) {
                            // Child is already receiving touch within its bounds.
                            // Give it the new pointer in addition to the ones it is handling.
                            newTouchTarget->pointerIdBits |= idBitsToAssign;
                            break;
                        }

                        resetCancelNextUpFlag(child);
                        if(dispatchTransformedTouchEvent(ev, false, child, idBitsToAssign)){
                            mLastTouchDownTime = ev.getDownTime();
                            if(preorderedList.size()){
                                for(int j=0;j<childrenCount;j++){
                                    if(children[childIndex]==mChildren[j]){
                                        mLastTouchDownIndex=j; break;
                                    }
                                } 
                            }else{
                                mLastTouchDownIndex = childIndex;
                            }
                            mLastTouchDownX = ev.getX() ;
                            mLastTouchDownY = ev.getY() ;
                            newTouchTarget = addTouchTarget(child,idBitsToAssign);
                            alreadyDispatchedToNewTouchTarget = true;
                            break;
                        }
                        ev.setTargetAccessibilityFocus(false);
                    }
                    preorderedList.clear();
                }
                if ( (newTouchTarget == nullptr) && mFirstTouchTarget) {
                    // Did not find a child to receive the event.
                    // Assign the pointer to the least recently added target.
                    newTouchTarget = mFirstTouchTarget;
                    while (newTouchTarget->next) {
                        newTouchTarget = newTouchTarget->next;
                    }
                    newTouchTarget->pointerIdBits |= idBitsToAssign;
                }
            }
        }
        
        // Dispatch to touch targets.
        if (mFirstTouchTarget == nullptr){
            handled = dispatchTransformedTouchEvent(ev, canceled, nullptr,TouchTarget::ALL_POINTER_IDS);
        }else{
            TouchTarget* predecessor = nullptr;
            TouchTarget* target = mFirstTouchTarget;
            while (target ) {
                // Snapshot the successor BEFORE dispatching (AOSP TouchTarget
                // next is plain field read, but our recycle() parks the node
                // in the bin while AOSP leans on GC): if a dispatched child
                // synchronously removes views, cancelTouchTarget may recycle
                // this node (and rewire the list) mid-loop — the stale
                // `next`/`target` reads below then touched bin nodes
                // (pool x callback audit: stale-next UAR).
                TouchTarget* next = target->isRecycled() ? nullptr : target->next;
                if (target->isRecycled()) {
                    // this node was recycled inside the previous iteration's
                    // dispatch; its links are bin-owned now — restart the walk
                    // from the (possibly rewired) head.
                    target = mFirstTouchTarget;
                    predecessor = nullptr;
                    continue;
                }
                if (alreadyDispatchedToNewTouchTarget && (target == newTouchTarget) ) {
                    handled = true;
                } else {
                    const bool cancelChild = resetCancelNextUpFlag(target->child)|| intercepted;
                    if (dispatchTransformedTouchEvent(ev, cancelChild, target->child, target->pointerIdBits)) {
                        handled = true;
                    }
                    if (cancelChild) {
                       if (predecessor == nullptr) mFirstTouchTarget = next;
                       else  predecessor->next = next;
                       if(!target->isRecycled()){
                           target->recycle();
                       }
                       target = next;
                       continue;
                    }
               }
               predecessor = target;
               target = next;
           }
        } 

        // Update list of touch targets for pointer up or cancel, if needed.
        if (canceled || (actionMasked == MotionEvent::ACTION_UP)
            || (actionMasked == MotionEvent::ACTION_HOVER_MOVE) ) {
            resetTouchState();
        } else if (split && (actionMasked == MotionEvent::ACTION_POINTER_UP) ) {
            const int actionIndex = ev.getActionIndex();
            const int idBitsToRemove = 1 << ev.getPointerId(actionIndex);
            removePointersFromTouchTargets(idBitsToRemove);
        } 
    }
    if (!handled && mInputEventConsistencyVerifier)
        mInputEventConsistencyVerifier->onUnhandledEvent(ev, 1);
    return handled;
}

bool ViewGroup::dispatchHoverEvent(MotionEvent&event){
    bool handled = false;
    const int action = event.getAction();
    // First check whether the view group wants to intercept the hover event.
    bool interceptHover = onInterceptHoverEvent(event);
    event.setAction(action); // restore action in case it was changed

    MotionEvent* eventNoHistory = &event;
    // Send events to the hovered children and build a new list of hover targets until
    // one is found that handles the event.
    HoverTarget* firstOldHoverTarget = mFirstHoverTarget;
    mFirstHoverTarget = nullptr;
    if (!interceptHover && action != MotionEvent::ACTION_HOVER_EXIT) {
        const float x = event.getXDispatchLocation(0);
        const float y = event.getYDispatchLocation(0);
        const int childrenCount = mChildren.size();
        if (childrenCount != 0) {
            std::vector<View*> preorderedList = buildOrderedChildList();
            const bool customOrder = preorderedList.empty() && isChildrenDrawingOrderEnabled();
            HoverTarget* lastHoverTarget = nullptr;
            for (int i = childrenCount - 1; i >= 0; i--) {
                const int childIndex = getAndVerifyPreorderedIndex(childrenCount, i, customOrder);
                View* child = getAndVerifyPreorderedView(preorderedList, mChildren, childIndex);
                if (!child->canReceivePointerEvents() || !isTransformedTouchPointInView(x, y, *child, nullptr)) {
                    continue;
                }

                // Obtain a hover target for this child.  Dequeue it from the
                // old hover target list if the child was previously hovered.
                HoverTarget* hoverTarget = firstOldHoverTarget;
                bool wasHovered;
                for (HoverTarget* predecessor = nullptr; ;) {
                    if (hoverTarget == nullptr) {
                        hoverTarget = HoverTarget::obtain(child);
                        wasHovered = false;
                        break;
                    }

                    if (hoverTarget->child == child) {
                        if (predecessor != nullptr) {
                            predecessor->next = hoverTarget->next;
                        } else {
                            firstOldHoverTarget = hoverTarget->next;
                        }
                        hoverTarget->next = nullptr;
                        wasHovered = true;
                        break;
                    }

                    predecessor = hoverTarget;
                    hoverTarget = hoverTarget->next;
                }

                // Enqueue the hover target onto the new hover target list.
                if (lastHoverTarget != nullptr) {
                    lastHoverTarget->next = hoverTarget;
                } else {
                    mFirstHoverTarget = hoverTarget;
                }
                lastHoverTarget = hoverTarget;

                // Dispatch the event to the child.
                if (action == MotionEvent::ACTION_HOVER_ENTER) {
                    if (!wasHovered) { // Send the enter as is.
                        handled |= dispatchTransformedGenericPointerEvent(event, child); // enter
                    }
                } else if (action == MotionEvent::ACTION_HOVER_MOVE) {
                    if (!wasHovered) { // Synthesize an enter from a move.
                        eventNoHistory = obtainMotionEventNoHistoryOrSelf(eventNoHistory);
                        eventNoHistory->setAction(MotionEvent::ACTION_HOVER_ENTER);
                        handled |= dispatchTransformedGenericPointerEvent(*eventNoHistory, child); // enter
                        eventNoHistory->setAction(action);

                        handled |= dispatchTransformedGenericPointerEvent(*eventNoHistory, child); // move
                    } else { // Send the move as is.
                        handled |= dispatchTransformedGenericPointerEvent(event, child);
                    }
                }
                if (handled) {
                    break;
                }
            }
            preorderedList.clear();
        }
    }

    // Send exit events to all previously hovered children that are no longer hovered.
    while (firstOldHoverTarget != nullptr) {
        View* child = firstOldHoverTarget->child;

        // Exit the old hovered child.
        if (action == MotionEvent::ACTION_HOVER_EXIT) { // Send the exit as is.
            handled |= dispatchTransformedGenericPointerEvent(event, child); // exit
        } else {
            // Synthesize an exit from a move or enter.
            // Ignore the result because hover focus has moved to a different view.
            if (action == MotionEvent::ACTION_HOVER_MOVE) {
                const bool hoverExitPending = event.isHoverExitPending();
                event.setHoverExitPending(true);
                dispatchTransformedGenericPointerEvent(event, child); // move
                event.setHoverExitPending(hoverExitPending);
            }
            eventNoHistory = obtainMotionEventNoHistoryOrSelf(eventNoHistory);
            eventNoHistory->setAction(MotionEvent::ACTION_HOVER_EXIT);
            dispatchTransformedGenericPointerEvent(*eventNoHistory, child); // exit
            eventNoHistory->setAction(action);
        }

        HoverTarget* nextOldHoverTarget = firstOldHoverTarget->next;
        firstOldHoverTarget->recycle();
        firstOldHoverTarget = nextOldHoverTarget;
    }

    // Send events to the view group itself if no children have handled it and the view group
    // itself is not currently being hover-exited.
    const bool newHoveredSelf = !handled && (action != MotionEvent::ACTION_HOVER_EXIT) && !event.isHoverExitPending();
    if (newHoveredSelf == mHoveredSelf) {
        if (newHoveredSelf) {
            // Send event to the view group as before.
            handled |= View::dispatchHoverEvent(event);
        }
    } else {
        if (mHoveredSelf) {
            // Exit the view group.
            if (action == MotionEvent::ACTION_HOVER_EXIT) {
                // Send the exit as is.
                handled |= View::dispatchHoverEvent(event); // exit
            } else {
                // Synthesize an exit from a move or enter.
                // Ignore the result because hover focus is moving to a different view.
                if (action == MotionEvent::ACTION_HOVER_MOVE) {
                    View::dispatchHoverEvent(event); // move
                }
                eventNoHistory = obtainMotionEventNoHistoryOrSelf(eventNoHistory);
                eventNoHistory->setAction(MotionEvent::ACTION_HOVER_EXIT);
                View::dispatchHoverEvent(*eventNoHistory); // exit
                eventNoHistory->setAction(action);
            }
            mHoveredSelf = false;
        }

        if (newHoveredSelf) {
            // Enter the view group.
            if (action == MotionEvent::ACTION_HOVER_ENTER) {
                // Send the enter as is.
                handled |= View::dispatchHoverEvent(event); // enter
                mHoveredSelf = true;
            } else if (action == MotionEvent::ACTION_HOVER_MOVE) {
                // Synthesize an enter from a move.
                eventNoHistory = obtainMotionEventNoHistoryOrSelf(eventNoHistory);
                eventNoHistory->setAction(MotionEvent::ACTION_HOVER_ENTER);
                handled |= View::dispatchHoverEvent(*eventNoHistory); // enter
                eventNoHistory->setAction(action);

                handled |= View::dispatchHoverEvent(*eventNoHistory); // move
                mHoveredSelf = true;
            }
        }
    }
    // Recycle the copy of the event that we made.
    if (eventNoHistory != &event) {
        eventNoHistory->recycle();
    }
    return handled;
}

bool ViewGroup::onInterceptHoverEvent(MotionEvent& event) {
    if (event.isFromSource(InputDevice::SOURCE_MOUSE)) {
        const int action = event.getAction();
        const float x = event.getXDispatchLocation(0);
        const float y = event.getYDispatchLocation(0);
        if (((action == MotionEvent::ACTION_HOVER_MOVE)
                ||(action == MotionEvent::ACTION_HOVER_ENTER)) && isOnScrollbar(x, y)) {
            return true;
        }
    }
    return false;
}

MotionEvent* ViewGroup::obtainMotionEventNoHistoryOrSelf(MotionEvent* event) {
    if (event->getHistorySize() == 0) {
        return event;
    }
    return MotionEvent::obtainNoHistory(*event);
}

void ViewGroup::resetSubtreeAccessibilityStateChanged(){
    View::resetSubtreeAccessibilityStateChanged();
    for (View*child:mChildren) {
        child->resetSubtreeAccessibilityStateChanged();
    }
}

int ViewGroup::getNumChildrenForAccessibility() const{
    int numChildrenForAccessibility = 0;
    for (int i = 0; i < getChildCount(); i++) {
        View* child = getChildAt(i);
        if (child->includeForAccessibility()) {
            numChildrenForAccessibility++;
        } else if (dynamic_cast<ViewGroup*>(child)) {
            numChildrenForAccessibility += ((ViewGroup*)child)->getNumChildrenForAccessibility();
        }
    }
    return numChildrenForAccessibility;
}

bool ViewGroup::onNestedPrePerformAccessibilityAction(View* target, int action, Bundle* args) {
    return false;
}

void ViewGroup::dispatchDetachedFromWindow(){
    // If we still have a touch target, we are still in the process of
    // dispatching motion events to a child; we need to get rid of that
    // child to avoid dispatching events to it after the window is torn
    // down. To make sure we keep the child in a consistent state, we
    // first send it an ACTION_CANCEL motion event.
    cancelAndClearTouchTargets(nullptr);

    // Similarly, set ACTION_EXIT to all hover targets and clear them.
    exitHoverTargets();
    exitTooltipHoverTargets();

    // In case view is detached while transition is running
    mLayoutCalledWhileSuppressed = false;

    // Tear down our drag tracking
    if (mChildrenInterestedInDrag != nullptr) mChildrenInterestedInDrag->clear();
    mIsInterestedInDrag = false;
    if (mCurrentDragStartEvent != nullptr) {
        mCurrentDragStartEvent->recycle();
        mCurrentDragStartEvent = nullptr;
    }

    for (View*child:mChildren) {
        child->dispatchDetachedFromWindow();
    }
    clearDisappearingChildren();
    if (mTransientViews != nullptr) {
        // Index walk with re-validation: the virtual dispatch below is app
        // code and may re-enter removeTransientView (its own or a sibling's
        // entry), which erases from THIS vector — a range-for's captured
        // iterators would dangle. An entry removed by an earlier sibling's
        // callback shifts into this index and is still visited; a removed
        // earlier-visited entry may shift the current one out of reach (the
        // same rare skip AOSP's captured-count walk has — accepted).
        for (size_t i = 0; i < mTransientViews->size(); ) {
            View* view = (*mTransientViews)[i];
            view->dispatchDetachedFromWindow();
            if (i < mTransientViews->size() && (*mTransientViews)[i] == view) {
                ++i;
            }
        }
    }
    // A scene root dying with pending/running transition clones (a pager torn
    // down mid page-flip, a window recreate landing while an exit transition
    // settles) leaves them keyed in TransitionManager forever: the clone never
    // gets another frame to end itself, so it leaks with every start/end value
    // it captured, and hasActiveTransitions stays true making reclaim hops
    // poll a dead container. End everything keyed on THIS group while the
    // captured views are still alive (children detached above, tree sweep not
    // run yet). Android cancels scene-root transitions at detach likewise.
    TransitionManager::endTransitions(this);
    View::dispatchDetachedFromWindow();
}

void ViewGroup::dispatchCancelPendingInputEvents(){
    View::dispatchCancelPendingInputEvents();
    for (View*child:mChildren){
        child->dispatchCancelPendingInputEvents();
    }
}

void ViewGroup::internalSetPadding(int left, int top, int width, int height){
    View::internalSetPadding(left,top,width,height);
    if ((mPaddingLeft | mPaddingTop | mPaddingRight | mPaddingBottom) != 0) {
         mGroupFlags |= FLAG_PADDING_NOT_NULL;
    } else {
         mGroupFlags &= ~FLAG_PADDING_NOT_NULL;
    }
}

void ViewGroup::dispatchSaveInstanceState(SparseArray<Parcelable*>& container){
    View::dispatchSaveInstanceState(container);
    for (View*c:mChildren){
        if ((c->mViewFlags & PARENT_SAVE_DISABLED_MASK) != PARENT_SAVE_DISABLED) {
            c->dispatchSaveInstanceState(container);
        }
    }
}

void ViewGroup::dispatchFreezeSelfOnly(SparseArray<Parcelable*>& container){
    View::dispatchSaveInstanceState(container);
}

void ViewGroup::dispatchRestoreInstanceState(SparseArray<Parcelable*>& container){
    View::dispatchRestoreInstanceState(container);
    for (View*c:mChildren){
        if ((c->mViewFlags & PARENT_SAVE_DISABLED_MASK) != PARENT_SAVE_DISABLED) {
            c->dispatchRestoreInstanceState(container);
        }
    }
}

void ViewGroup::dispatchThawSelfOnly(SparseArray<Parcelable*>& container){
    View::dispatchRestoreInstanceState(container);
}

bool ViewGroup::dispatchVisibilityAggregated(bool isVisible) {
    isVisible = View::dispatchVisibilityAggregated(isVisible);
    for (View*child:mChildren){
        // Only dispatch to visible children. Not visible children and their subtrees already
        // know that they aren't visible and that's not going to change as a result of
        // whatever triggered this dispatch.
        if (child->getVisibility() == VISIBLE) {
            child->dispatchVisibilityAggregated(isVisible);
        }
    }
    return isVisible;
}

void ViewGroup::dispatchConfigurationChanged(Configuration& newConfig){
    View::dispatchConfigurationChanged(newConfig);
    for(auto child:mChildren)
        child->dispatchConfigurationChanged(newConfig);
}

void ViewGroup::recomputeViewAttributes(View* child) {
    if (mAttachInfo && !mAttachInfo->mRecomputeGlobalAttributes) {
        ViewGroup* parent = mParent;
        if (parent != nullptr) parent->recomputeViewAttributes(this);
    }
}

void ViewGroup::bringChildToFront(View* child) {
    const int index = indexOfChild(child);
    if (index >= 0) {
        removeFromArray(index);
        addInArray(child, mChildren.size());
        child->mParent = this;
        requestLayout();
        invalidate();
    }
}

bool ViewGroup::requestLayoutDuringLayout(View* view){
    return true;
}

bool ViewGroup::requestFocus(int direction,Rect*previouslyFocusedRect){
    const int descendantFocusability = getDescendantFocusability();

    // AOSP throws a RuntimeException in the switch default (invalid
    // descendantFocusability); the port logs and continues, which left
    // `result` uninitialised through that branch — every caller then read
    // garbage (vg: conditional jump at the result check). Deterministic
    // "focus not taken" instead.
    bool result = false, took;
    switch (descendantFocusability) {
    case FOCUS_BLOCK_DESCENDANTS:
        result = View::requestFocus(direction, previouslyFocusedRect);
        break;
    case FOCUS_BEFORE_DESCENDANTS:
        took = View::requestFocus(direction, previouslyFocusedRect);
        result = took ? took : onRequestFocusInDescendants(direction,
                       previouslyFocusedRect);
        break;
    case FOCUS_AFTER_DESCENDANTS:
        took = onRequestFocusInDescendants(direction, previouslyFocusedRect);
        result = took ? took : View::requestFocus(direction, previouslyFocusedRect);
        break;
    default:
        LOGW("descendant focusability must be one of FOCUS_BEFORE_DESCENDANTS,"
           " FOCUS_AFTER_DESCENDANTS, FOCUS_BLOCK_DESCENDANTS but is %x",descendantFocusability);
    }
    if (result && !isLayoutValid() && ((mPrivateFlags & PFLAG_WANTS_FOCUS) == 0)) {
        mPrivateFlags |= PFLAG_WANTS_FOCUS;
    }
    return result;
}

bool ViewGroup::restoreFocusNotInCluster(){
    if (mFocusedInCluster != nullptr) {
        // since clusters don't nest; we can assume that a non-null mFocusedInCluster
        // will refer to a view not-in a cluster.
        return restoreFocusInCluster(View::FOCUS_DOWN);
    }
    if (isKeyboardNavigationCluster() || ((mViewFlags & VISIBILITY_MASK) != VISIBLE)) {
        return false;
    }
    const int descendentFocusability = getDescendantFocusability();
    if (descendentFocusability == FOCUS_BLOCK_DESCENDANTS) {
        return View::requestFocus(FOCUS_DOWN, nullptr);
    }
    if ((descendentFocusability == FOCUS_BEFORE_DESCENDANTS)
        && View::requestFocus(FOCUS_DOWN, nullptr)) {
        return true;
    }
    for (auto child:mChildren){
        if (!child->isKeyboardNavigationCluster()
                && child->restoreFocusNotInCluster()) {
            return true;
        }
    }
    if ((descendentFocusability == FOCUS_AFTER_DESCENDANTS) && !hasFocusableChild(false)) {
        return View::requestFocus(FOCUS_DOWN, nullptr);
    }
    return false;
}

View* ViewGroup::keyboardNavigationClusterSearch(View* currentCluster,int direction) {
    //checkThread();
    return FocusFinder::getInstance().findNextKeyboardNavigationCluster(
                getRootView()/*this*/, currentCluster, direction);
}

bool ViewGroup::performKeyboardGroupNavigation(int direction){
    View* focused = findFocus();
    if (focused == nullptr && restoreDefaultFocus()) {
        return true;
    }
    View*old=focused;
    View* cluster = (focused == nullptr) ? keyboardNavigationClusterSearch(nullptr, direction)
                    : focused->keyboardNavigationClusterSearch(nullptr, direction);

    LOGD("Focus changed %p:%d-->%p:%d",old,old?old->mID:-2,focused,focused?focused->mID:-2);
    // Since requestFocus only takes "real" focus directions (and therefore also
    // restoreFocusInCluster), convert forward/backward focus into FOCUS_DOWN.
    int realDirection = direction;
    if (direction == View::FOCUS_FORWARD || direction == View::FOCUS_BACKWARD) {
        realDirection = View::FOCUS_DOWN;
    }

    if (cluster && cluster->isRootNamespace()) {
        // the default cluster. Try to find a non-clustered view to focus.
        if (cluster->restoreFocusNotInCluster()) {
            playSoundEffect(SoundEffectConstants::getContantForFocusDirection(direction));
            return true;
        }
        // otherwise skip to next actual cluster
        cluster = keyboardNavigationClusterSearch(nullptr, direction);
    }

    if (cluster && cluster->restoreFocusInCluster(realDirection)) {
        playSoundEffect(SoundEffectConstants::getContantForFocusDirection(direction));
        return true;
    }
    return false;
}

static int isExcludedKeys(int key){
   return key==KeyEvent::KEYCODE_MENU||key==KeyEvent::KEYCODE_ESCAPE;
}

void ViewGroup::drawableStateChanged(){
    View::drawableStateChanged();

    if ((mGroupFlags & FLAG_NOTIFY_CHILDREN_ON_DRAWABLE_STATE_CHANGE) != 0) {
        if ((mGroupFlags & FLAG_ADD_STATES_FROM_CHILDREN) != 0) {
            LOGE("addStateFromChildren cannot be enabled if a"
                 " child has duplicateParentState set to true");
        }
        for (auto child:mChildren){
            if ((child->mViewFlags & DUPLICATE_PARENT_STATE) != 0) {
                child->refreshDrawableState();
            }
        }
    }
}

void ViewGroup::jumpDrawablesToCurrentState(){
    View::jumpDrawablesToCurrentState();
    for (auto child:mChildren){
        child->jumpDrawablesToCurrentState();
    }
}

std::vector<int> ViewGroup::onCreateDrawableState(int extraSpace){
    if ((mGroupFlags & FLAG_ADD_STATES_FROM_CHILDREN) == 0) {
        return View::onCreateDrawableState(extraSpace);
    }
    std::vector<int>state = View::onCreateDrawableState(extraSpace);
    const int N = getChildCount();
    for (int i = 0; i < N; i++) {
        std::vector<int> childState = getChildAt(i)->getDrawableState();
        mergeDrawableStates(state, childState);
    }
    return state;
}

void ViewGroup::setAddStatesFromChildren(bool addsStates) {
    if (addsStates) {
        mGroupFlags |= FLAG_ADD_STATES_FROM_CHILDREN;
    } else {
        mGroupFlags &= ~FLAG_ADD_STATES_FROM_CHILDREN;
    }
    refreshDrawableState();
}

bool ViewGroup::addStatesFromChildren() {
    return (mGroupFlags & FLAG_ADD_STATES_FROM_CHILDREN) != 0;
}

void ViewGroup::childDrawableStateChanged(View* child) {
    if ((mGroupFlags & FLAG_ADD_STATES_FROM_CHILDREN) != 0) {
        refreshDrawableState();
    }
}

///////////////////////////////////////////////////////////////////////////////////////////////////////////////

int ViewGroup::ViewLocationHolder::sComparisonStrategy = ViewGroup::ViewLocationHolder::COMPARISON_STRATEGY_STRIPE;
Pools::SimplePool<ViewGroup::ViewLocationHolder> ViewGroup::ViewLocationHolder::sPool(ViewGroup::ViewLocationHolder::MAX_POOL_SIZE);
ViewGroup::ViewLocationHolder* ViewGroup::ViewLocationHolder::obtain(ViewGroup* root, View* view) {
    ViewLocationHolder* holder = sPool.acquire();
    if (holder == nullptr) {
        holder = new ViewLocationHolder();
    }
    holder->init(root, view);
    return holder;
}

void ViewGroup::ViewLocationHolder::setComparisonStrategy(int strategy) {
    sComparisonStrategy = strategy;
}

void ViewGroup::ViewLocationHolder::recycle() {
    clear();
    // Pool-full overflow is GC'd in AOSP; free here (AccessibilityEvent::recycle idiom).
    if (!sPool.release(this)) delete this;
}

int  ViewGroup::ViewLocationHolder::compareTo(ViewLocationHolder* another) {
    // This instance is greater than an invalid argument.
    if (another == nullptr) {
        return 1;
    }

    const int boundsResult = compareBoundsOfTree(this, another);
    if (boundsResult != 0) {
        return boundsResult;
    }

    // Just break the tie somehow. The accessibility ids are unique
    // and stable, hence this is deterministic tie breaking.
    return mView->getAccessibilityViewId() - another->mView->getAccessibilityViewId();
}

int ViewGroup::ViewLocationHolder::compareBoundsOfTree(ViewLocationHolder* holder1, ViewLocationHolder* holder2) {
    if (sComparisonStrategy == COMPARISON_STRATEGY_STRIPE) {
        // First is above second.
        if (holder1->mLocation.bottom() - holder2->mLocation.top <= 0) {
            return -1;
        }
        // First is below second.
        if (holder1->mLocation.top - holder2->mLocation.bottom() >= 0) {
            return 1;
        }
    }

    // We are ordering left-to-right, top-to-bottom.
    if (holder1->mLayoutDirection == LAYOUT_DIRECTION_LTR) {
        const int leftDifference = holder1->mLocation.left - holder2->mLocation.left;
        if (leftDifference != 0) {
            return leftDifference;
        }
    } else { // RTL
        const int rightDifference = holder1->mLocation.right() - holder2->mLocation.right();
        if (rightDifference != 0) {
            return -rightDifference;
        }
    }
    // We are ordering left-to-right, top-to-bottom.
    const int topDifference = holder1->mLocation.top - holder2->mLocation.top;
    if (topDifference != 0) {
        return topDifference;
    }
    // Break tie by height.
    const int heightDiference = holder1->mLocation.height - holder2->mLocation.height;
    if (heightDiference != 0) {
        return -heightDiference;
    }
    // Break tie by width.
    const int widthDifference = holder1->mLocation.width - holder2->mLocation.width;
    if (widthDifference != 0) {
        return -widthDifference;
    }

    // Find a child of each view with different screen bounds.
    Rect view1Bounds;
    Rect view2Bounds;
    Rect tempRect;
    holder1->mView->getBoundsOnScreen(view1Bounds, true);
    holder2->mView->getBoundsOnScreen(view2Bounds, true);
    View* child1 = holder1->mView->findViewByPredicateTraversal(Predicate<View*>([&](View*view)->bool{
        view->getBoundsOnScreen(tempRect, true);
        return tempRect!=view1Bounds;
    }),nullptr);
    View* child2 = holder2->mView->findViewByPredicateTraversal(Predicate<View*>([&](View*view)->bool{
        view->getBoundsOnScreen(tempRect, true);
        return tempRect!=view2Bounds;
    }),nullptr);


    // Compare the children recursively
    if ((child1 != nullptr) && (child2 != nullptr)) {
        ViewLocationHolder* childHolder1 = ViewLocationHolder::obtain(holder1->mRoot, child1);
        ViewLocationHolder* childHolder2 = ViewLocationHolder::obtain(holder1->mRoot, child2);
        const int result = compareBoundsOfTree(childHolder1, childHolder2);
        /* Both holders come from holder1's root (AOSP ViewGroup.java:9341 —
         * the two roots are equal by construction). AOSP lets GC reclaim
         * them; C++ must recycle explicitly (pool idiom, like
         * AccessibilityEvent::recycle) — without these two calls every
         * tie-break comparison leaks its holder pair (definite-lost 40B
         * blocks in vg autotest rounds). */
        childHolder1->recycle();
        childHolder2->recycle();
        return result;
    }

    // If only one has a child, use that one
    if (child1 != nullptr) {
        return 1;
    }

    if (child2 != nullptr) {
        return -1;
    }

    // Give up
    return 0;
}

void ViewGroup::ViewLocationHolder::init(ViewGroup* root, View* view) {
    /* Java's "Rect viewLocation = mLocation" is a REFERENCE assignment — the
     * two calls below write through to mLocation. A C++ value copy leaves
     * mLocation at (0,0,0,0) for every holder: all comparisons tie, the
     * comparator answers -1 for every pair, and the sort degenerates into a
     * full reversal. Take the reference. */
    Rect& viewLocation = mLocation;
    view->getDrawingRect(viewLocation);
    root->offsetDescendantRectToMyCoords(view, viewLocation);
    mView = view;
    mRoot = root;
    mLayoutDirection = root->getLayoutDirection();
}

void ViewGroup::ViewLocationHolder::clear() {
    mView = nullptr;
    mLocation.set(0, 0, 0, 0);
}

///////////////////////////////////////////////////////////////////////////////////////////////
Pools::SimplePool<ViewGroup::ChildListForAccessibility> ViewGroup::ChildListForAccessibility::sPool(ViewGroup::ChildListForAccessibility::MAX_POOL_SIZE);
ViewGroup::ChildListForAccessibility* ViewGroup::ChildListForAccessibility::obtain(ViewGroup* parent, bool sort) {
    ChildListForAccessibility* list = sPool.acquire();
    if (list == nullptr) {
        list = new ChildListForAccessibility();
    }
    list->init(parent, sort);
    return list;
}

void ViewGroup::ChildListForAccessibility::recycle() {
    clear();
    // Pool-full overflow is GC'd in AOSP; free here (AccessibilityEvent::recycle idiom).
    if (!sPool.release(this)) delete this;
}

int ViewGroup::ChildListForAccessibility::getChildCount() {
    return mChildren.size();
}

View* ViewGroup::ChildListForAccessibility::getChildAt(int index) {
    return mChildren.at(index);
}

void ViewGroup::ChildListForAccessibility::init(ViewGroup* parent, bool sort) {
    std::vector<View*>& children = mChildren;
    const int childCount = parent->getChildCount();
    for (int i = 0; i < childCount; i++) {
        View* child = parent->getChildAt(i);
        children.push_back(child);
    }
    if (sort) {
        std::vector<ViewGroup::ViewLocationHolder*>& holders = mHolders;
        for (int i = 0; i < childCount; i++) {
            View* child = children.at(i);
            ViewLocationHolder* holder = ViewLocationHolder::obtain(parent, child);
            holders.push_back(holder);
        }
        /* AOSP init() routes through sort(holders) — the strategy-toggling
         * wrapper below, NOT a bare sort. Sorting the raw pointer vector
         * compares ADDRESSES: every a11y child list came out in heap order
         * (pseudo-random per run), scrambling the hierarchy for anything
         * that counts nodes top-to-bottom (a11y dump, agents). */
        ChildListForAccessibility::sort(holders);
        for (int i = 0; i < childCount; i++) {
            ViewLocationHolder* holder = holders.at(i);
            children[i]=holder->mView;
            holder->recycle();
        }
        holders.clear();
    }
}

void ViewGroup::ChildListForAccessibility::sort(std::vector<ViewGroup::ViewLocationHolder*>& holders) {
    // This is gross but the least risky solution. The current comparison
    // strategy breaks transitivity but produces very good results. Coming
    // up with a new strategy requires time which we do not have, so ...
    /* Collections.sort(holders) orders by ViewLocationHolder.compareTo and is
     * backed by TimSort — a STABLE merge sort. The C++ translation therefore
     * must be std::stable_sort with the comparator spelled out (the holders
     * are raw pointers; a bare sort compares addresses). Stability is not
     * cosmetic here: the STRIPE strategy "breaks transitivity" (AOSP's own
     * comment above), TimSort detects the contract violation and throws into
     * the LOCATION fallback, while introsort's unguarded partition walks off
     * the array under such a comparator — observed as a SIGSEGV inside
     * __unguarded_partition with a garbage 0x111 holder. Merge sort never
     * scans outside the range, so the invalid comparator degrades to an
     * arbitrary-but-bounded order instead of UB. */
    const auto byCompareTo = [](ViewLocationHolder* a, ViewLocationHolder* b) {
        return a->compareTo(b) < 0;
    };
    try {
        ViewLocationHolder::setComparisonStrategy(ViewLocationHolder::COMPARISON_STRATEGY_STRIPE);
        std::stable_sort(holders.begin(),holders.end(), byCompareTo);
    } catch (std::exception& e) {
        // Note that in practice this occurs extremely rarely in a couple
        // of pathological cases.
        ViewLocationHolder::setComparisonStrategy(ViewLocationHolder::COMPARISON_STRATEGY_LOCATION);
        std::stable_sort(holders.begin(),holders.end(), byCompareTo);
    }
}

void ViewGroup::ChildListForAccessibility::clear() {
    mChildren.clear();
}

/* ViewGroup's registry entry (Material ChildrenAlphaProperty lineage: drives
 * every child's alpha, caching the value in the mtrl_children_alpha_tag). */
static ClassLoader<Property>& viewGroupProperties() {
    static ClassLoader<Property> table;   // ViewGroup's own registry (per-owner-class tables)
    return table;
}

namespace {
class ChildrenAlphaProperty :public Property{
public:
    ChildrenAlphaProperty():Property("childrenAlpha",FLOAT_TYPE){}
    AnimateValue get(void*object) const override{
        void* tag = ((ViewGroup*)object)->getTag(R::id::mtrl_internal_children_alpha_tag);
        if (tag!=0) {
            float fltAlpha;
            const int intTag = (int)long(tag);
            memcpy(&fltAlpha,&intTag,sizeof(int));
            return fltAlpha;
        } else {
            return 1.f;
        }
    }

    void set(void*object, const AnimateValue& value)const override {
        int intAlpha;
        const float fltAlpha = GET_VARIANT(value,float);
        memcpy(&intAlpha,&fltAlpha,sizeof(int));
        ((ViewGroup*)object)->setTag(R::id::mtrl_internal_children_alpha_tag, (void*)long(intAlpha));
        for (int i = 0, count = ((ViewGroup*)object)->getChildCount(); i < count; i++) {
            View* child = ((ViewGroup*)object)->getChildAt(i);
            child->setAlpha(fltAlpha);
        }
    }
};
static const ChildrenAlphaProperty CHILDREN_ALPHA;
}
REGISTER_PROPERTY_IN(viewGroupProperties, "childrenAlpha", (Property*)&CHILDREN_ALPHA);

/* Derived-first inheritance walk (Class.getMethod semantics): probe
 * ViewGroup's registry, then the View chain. */
const Property* ViewGroup::ofProperty(const std::string& propertyName) const {
    const auto* f = propertyName.empty() ? nullptr : viewGroupProperties().find(propertyName);
    return f ? (*f)() : View::ofProperty(propertyName);
}
}  // namespace ui
