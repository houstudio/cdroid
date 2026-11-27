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
#ifndef __LAYOUT_TRANSITION_H__
#define __LAYOUT_TRANSITION_H__
#include <core/cdroidefs.h>
#include <unordered_map>
#include <functional>
#include <view/view.h>
#include <view/viewtreeobserver.h>
#include <animation/animator.h>
#include <utils/StrongPointer.h>   // sp<Animator> slots/maps (RC Wave 2)

namespace cdroid{
class ViewGroup;
class CDROID_PUBLIC_API LayoutTransition{
public:
    struct TransitionListener:public EventSet{
        std::function<void(LayoutTransition&, ViewGroup* /*container*/,View* /*view*/, int/*transitionType*/)> startTransition;
        std::function<void(LayoutTransition&, ViewGroup* /*container*/,View* /*view*/, int/*transitionType*/)> endTransition;
    };
private:
    static constexpr int FLAG_APPEARING             = 0x01;
    static constexpr int FLAG_DISAPPEARING          = 0x02;
    static constexpr int FLAG_CHANGE_APPEARING      = 0x04;
    static constexpr int FLAG_CHANGE_DISAPPEARING   = 0x08;
    static constexpr int FLAG_CHANGING              = 0x10;
    static constexpr long DEFAULT_DURATION          = 300;

    long mChangingAppearingDuration   = DEFAULT_DURATION;
    long mChangingDisappearingDuration= DEFAULT_DURATION;
    long mChangingDuration            = DEFAULT_DURATION;
    long mAppearingDuration           = DEFAULT_DURATION;
    long mDisappearingDuration        = DEFAULT_DURATION;

    long mAppearingDelay              = DEFAULT_DURATION;
    long mDisappearingDelay           = 0;
    long mChangingAppearingDelay      = 0;
    long mChangingDisappearingDelay   = DEFAULT_DURATION;
    long mChangingDelay               = 0;
    long mChangingAppearingStagger    = 0;
    long mChangingDisappearingStagger = 0;
    long mChangingStagger             = 0;
    long staggerDelay;
    int  mTransitionTypes;
    bool mAnimateParentHierarchy      = true;
    std::vector<TransitionListener>mListeners;

    static const TimeInterpolator* ACCEL_DECEL_INTERPOLATOR;
    static const TimeInterpolator* DECEL_INTERPOLATOR      ;
    static const TimeInterpolator* sAppearingInterpolator  ;
    static const TimeInterpolator* sDisappearingInterpolator;
    static const TimeInterpolator* sChangingAppearingInterpolator;
    static const TimeInterpolator* sChangingDisappearingInterpolator;
    static const TimeInterpolator* sChangingInterpolator;

    const TimeInterpolator* mAppearingInterpolator            = sAppearingInterpolator;
    const TimeInterpolator* mDisappearingInterpolator         = sDisappearingInterpolator;
    const TimeInterpolator* mChangingAppearingInterpolator    = sChangingAppearingInterpolator;
    const TimeInterpolator* mChangingDisappearingInterpolator = sChangingDisappearingInterpolator;
    const TimeInterpolator* mChangingInterpolator             = sChangingInterpolator;

    /* RC Wave 2: the five static defaults go sp as well as the slots — the
     * static sp's own reference is the process-lifetime pin (count >= 1,
     * never reaches 0), which is exactly the GC role AOSP gives these
     * singletons (LayoutTransition.java:161-163). Instance slots hold the
     * same object through the sp regime: the dtor's old "!=default guard
     * deletes non-default slots" retired — a slot release just drops a
     * reference. Running clones ride the sp-typed maps below (count-0
     * adoptions), so the pending->current handoffs share instead of
     * double-freeing. */
    static sp<Animator> defaultChange;
    static sp<Animator> defaultChangeIn;
    static sp<Animator> defaultChangeOut;
    static sp<Animator> defaultFadeIn;
    static sp<Animator> defaultFadeOut;
    sp<Animator> mDisappearingAnim;
    sp<Animator> mAppearingAnim;
    sp<Animator> mChangingAppearingAnim;
    sp<Animator> mChangingDisappearingAnim;
    sp<Animator> mChangingAnim;

    std::unordered_map<View*, sp<Animator>> pendingAnimations;
    std::unordered_map<View*, sp<Animator>> currentChangingAnimations;
    std::unordered_map<View*, sp<Animator>> currentAppearingAnimations;
    std::unordered_map<View*, sp<Animator>> currentDisappearingAnimations;
    std::unordered_map<View*, View::OnLayoutChangeListener> layoutChangeListenerMap;
    // C++ teardown bookkeeping (AOSP leans on GC here): the one-shot cleanup
    // listener pair from runChangeTransition and the pendingAnimRemovers from
    // setupChangeAnimation; all detached in the destructor.
    ViewGroup* mCleanupParent = nullptr;
    ViewTreeObserver* mCleanupObserver = nullptr;
    std::shared_ptr<ViewTreeObserver::OnPreDrawListener> mPreDrawCleanup;
    std::shared_ptr<View::OnAttachStateChangeListener> mAttachStateCleanup;
    std::vector<sp<Animator>> mPendingAnimRemovers;
public :
    /**
     * A flag indicating the animation that runs on those items that are changing
     * due to a new item appearing in the container. */
    static constexpr int CHANGE_APPEARING = 0;

    /**
     * A flag indicating the animation that runs on those items that are changing
     * due to an item disappearing from the container.*/
    static constexpr int CHANGE_DISAPPEARING = 1;

    /**
     * A flag indicating the animation that runs on those items that are appearing
     * in the container.*/
    static constexpr int APPEARING = 2;

    /**
     * A flag indicating the animation that runs on those items that are disappearing
     * from the container. */
    static constexpr int DISAPPEARING = 3;

    /**
     * A flag indicating the animation that runs on those items that are changing
     * due to a layout change not caused by items being added to or removed
     * from the container. This transition type is not enabled by default; it can be
     * enabled via {@link #enableTransitionType(int)}. */
    static constexpr int CHANGING = 4;

    // android-36 getTransitionListeners(): the live listener list.
    std::vector<TransitionListener>& getTransitionListeners() { return mListeners; }
private:
    bool hasListeners()const;
    void runChangeTransition(ViewGroup* parent, View* newView, int changeReason);
    void setupChangeAnimation(ViewGroup* parent, int changeReason, Animator* baseAnimator,int64_t duration, View* child);
    void runAppearingTransition(ViewGroup* parent,View* child);
    void runDisappearingTransition(ViewGroup* parent,View* child);
    void addChild(ViewGroup* parent, View* child, bool changesLayout);
    void removeChild(ViewGroup* parent, View* child, bool changesLayout);
public:
    LayoutTransition();
    ~LayoutTransition();
    void setDuration(int64_t duration);
    void setDuration(int transitionType, int64_t duration);
    int64_t getDuration(int transitionType)const;
    Animator* getAnimator(int transitionType)const;   // AOSP public getter (java:308)
    void enableTransitionType(int transitionType);
    void disableTransitionType(int transitionType);
    bool isTransitionTypeEnabled(int transitionType)const;
    void setStartDelay(int transitionType, int64_t delay);
    int64_t getStartDelay(int transitionType)const;
    void setStagger(int transitionType, int64_t duration);
    int64_t getStagger(int transitionType)const;
    void setAnimateParentHierarchy(bool animateParentHierarchy);

    void setInterpolator(int transitionType,const TimeInterpolator* interpolator);
    const TimeInterpolator* getInterpolator(int transitionType)const;

    void setAnimator(int transitionType, Animator* anim);
    Animator* getAnimator(int transitionType);
    void startChangingAnimations();
    void endChangingAnimations();
    bool isChangingLayout()const;
    bool isRunning()const;
    void cancel();
    void cancel(int transitionType);
    /* Port seam (no AOSP counterpart): ViewGroup::setLayoutTransition calls
     * this on the transition being replaced, while its pending layout
     * listeners are still provably alive — they hang on that group's own
     * children. AOSP leaves the old transition's child listeners in place and
     * lets the GC keep the transition alive; C++ apps delete the replaced
     * transition, and the ~LayoutTransition sweep only touches window-attached
     * children, so an unattached (standalone) tree would keep firing the stale
     * closure on freed memory. */
    void detachLayoutChangeListeners();
    void addChild(ViewGroup* parent, View* child);
    void removeChild(ViewGroup* parent, View* child);
    void layoutChange(ViewGroup* parent);
    void hideChild(ViewGroup* parent, View* child);
    void hideChild(ViewGroup* parent, View* child, int newVisibility);
    void showChild(ViewGroup* parent, View* child, int oldVisibility);
    void addTransitionListener(const TransitionListener& listener);
    void removeTransitionListener(const TransitionListener& listener);
};

}
#endif
