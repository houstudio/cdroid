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
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA.
 *********************************************************************************/
#ifndef __CDROID_TRANSITION_VISIBILITY_H__
#define __CDROID_TRANSITION_VISIBILITY_H__
#include <core/cdroidefs.h>

#include <string>
#include <vector>
#include <memory>

#include <transition/transition.h>
#include <transition/transitionlisteneradapter.h>

namespace cdroid {

class Context;
class AttributeSet;
class View;
class ViewGroup;
class Animator;

/**
 * This transition tracks changes to the visibility of target views in the start and
 * end scenes. Ported from android-36 android.transition.Visibility. Intended as a base
 * for subclasses (Fade, Slide, Explode) which override onAppear/onDisappear.
 */
class CDROID_PUBLIC_API Visibility: public Transition {
  public:
    static constexpr int MODE_IN  = 0x1;
    static constexpr int MODE_OUT = 0x2;

    Visibility() = default;
    Visibility(Context* context, AttributeSet* attrs);   // parses transitionVisibilityMode

    void setSuppressLayout(bool suppress);
    void setMode(int mode);
    int getMode() const {
        return mMode;
    }
    std::vector<std::string> getTransitionProperties() override;
    void captureStartValues(TransitionValues& transitionValues) override;
    void captureEndValues(TransitionValues& transitionValues) override;
    bool isVisible(TransitionValues* values);

    Animator* createAnimator(ViewGroup* sceneRoot,
                             TransitionValues* startValues, TransitionValues* endValues) override;

    virtual Animator* onAppear(ViewGroup* sceneRoot,
                               TransitionValues* startValues, int startVisibility,
                               TransitionValues* endValues, int endVisibility);
    virtual Animator* onAppear(ViewGroup* sceneRoot, View* view,
                               TransitionValues* startValues, TransitionValues* endValues);
    virtual Animator* onDisappear(ViewGroup* sceneRoot,
                                  TransitionValues* startValues, int startVisibility,
                                  TransitionValues* endValues, int endVisibility);
    virtual Animator* onDisappear(ViewGroup* sceneRoot, View* view,
                                  TransitionValues* startValues, TransitionValues* endValues);

    bool isTransitionRequired(TransitionValues* startValues, TransitionValues* newValues) override;

    /**
     * Information about the visibility change between start and end values.
     * (android: private static nested class — kept nested.)
     */
    struct CDROID_PUBLIC_API VisibilityInfo {
        bool visibilityChange = false;
        bool fadeIn = false;
        int startVisibility = -1;
        int endVisibility = -1;
        ViewGroup* startParent = nullptr;
        ViewGroup* endParent = nullptr;
    };

    /**
     * State for the disappear listener that restores a view's final visibility after a
     * disappear animation and suppresses layout during it. In android one object implements
     * AnimatorListener + AnimatorPauseListener + TransitionListener; in CDROID the animator
     * side (Animator::AnimatorListener/AnimatorPauseListener) and the transition side (a
     * Transition::TransitionListener value) are EventSet lambdas wired in onDisappear that
     * share this state via shared_ptr (mCanceled/mLayoutSuppressed are read+written by both
     * sides). Logic lives in the disappearHideWhenNotCanceled/disappearSuppressLayout helpers
     * in visibility.cc. (android: private static nested.)
     */
    struct CDROID_PUBLIC_API DisappearState {
        View* mView = nullptr;
        int mFinalVisibility = View::VISIBLE;
        ViewGroup* mParent = nullptr;
        bool mSuppressLayout = false;
        bool mLayoutSuppressed = false;
        bool mCanceled = false;
        // No-GC seam: the end-listeners fire when the LAST animator ends,
        // which can be after the view's tree was torn down. The weak flag
        // (flipped at the top of ~View) makes every touch a no-op instead of
        // a use-after-free (valgrind --auto-test: SIGSEGV in
        // setTransitionVisibility from disappearHideWhenNotCanceled).
        std::weak_ptr<bool> mViewAlive;
    };

  private:
    void captureValues(TransitionValues& transitionValues);
    static VisibilityInfo getVisibilityChangeInfo(TransitionValues* startValues, TransitionValues* endValues);

    static constexpr const char* PROPNAME_VISIBILITY     = "android:visibility:visibility";
    static constexpr const char* PROPNAME_PARENT         = "android:visibility:parent";
    static constexpr const char* PROPNAME_SCREEN_LOCATION = "android:visibility:screenLocation";

    static const std::vector<std::string> sTransitionProperties;
    int mMode = MODE_IN | MODE_OUT;
    bool mSuppressLayout = true;

    friend struct VisibilityInfo; // unused placeholder; nested type is self-contained
};

} // namespace cdroid
#endif // __CDROID_TRANSITION_VISIBILITY_H__
