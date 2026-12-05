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
#include <transition/fade.h>

#include <cstdlib>
#include <memory>

#include <animation/animator.h>
#include <animation/objectanimator.h>
#include <core/attributeset.h>
#include <core/context.h>
#include <core/any.h>
#include <porting/cdlog.h>
#include <view/view.h>
#include <view/viewgroup.h>
#include <widget/framework_styleable.h>
#include <content/typedarray.h>

#include <transition/transitionlisteneradapter.h>

namespace cdroid {
REGISTER_TRANSITION(Fade, "android.transition.Fade");


namespace {

constexpr const char* LOG_TAG = "Fade";
constexpr bool DBG = false;

// android: anonymous TransitionListener in createAnimation that resets transitionAlpha
// to 1 when the transition ends. Now wired inline as an EventSet TransitionListener value
// (see createAnimation) — no subclass / no new.

} // anonymous namespace

Fade::Fade(Context* context, AttributeSet* attrs)
    : Visibility(context, attrs) {
    auto a = context->obtainStyledAttributes(attrs, internal::R::styleable::Fade);
    // android-36 Fade.java:104 — the XML default IS getMode() (Visibility's
    // MODE_IN|MODE_OUT), not MODE_IN.
    const int fadingMode = a->getInt(internal::R::styleable::Fade_fadingMode, getMode());
    setMode(fadingMode);
}

void Fade::captureStartValues(TransitionValues& transitionValues) {
    Visibility::captureStartValues(transitionValues);
    transitionValues.values[PROPNAME_TRANSITION_ALPHA] = transitionValues.view->getTransitionAlpha();
}

Animator* Fade::createAnimation(View* view, float startAlpha, float endAlpha) {
    if (startAlpha == endAlpha) {
        return nullptr;
    }
    view->setTransitionAlpha(startAlpha);
    ObjectAnimator* anim = ObjectAnimator::ofFloat(view, "transitionAlpha", {endAlpha});
    if (DBG) {
        LOGD("%s: Created animator %p", LOG_TAG, (void*)anim);
    }

    // AOSP news the FadeAnimatorListener and lets GC reclaim it. Own it in the
    // listener closure instead of deleting in onAnimationEnd: destructors never
    // dispatch end (they only unregister from AnimationHandler), so an animator
    // destroyed before its natural end never fires onAnimationEnd and the state
    // would leak (valgrind deskclock hammer: 32B definite per never-ended fade).
    auto listenerState = std::make_shared<FadeAnimatorListener>(view);
    Animator::AnimatorListener listener;
    listener.onAnimationStart = [listenerState](Animator& a, bool) {
        listenerState->onAnimationStart(a);
    };
    listener.onAnimationEnd   = [listenerState](Animator& a, bool) {
        listenerState->onAnimationEnd(a);
    };
    anim->addListener(listener);
    // No transition-level onTransitionEnd here (AOSP Fade has none): the
    // per-animator FadeAnimatorListener already resets transitionAlpha. A
    // transition-level listener captures the raw view and fires when the
    // whole transition ends — which can outlive deferred-freed sibling views.
    return anim;
}

Animator* Fade::onAppear(ViewGroup* /*sceneRoot*/, View* view,
                         TransitionValues* startValues, TransitionValues* /*endValues*/) {
    if (DBG) {
        LOGD("%s: Fade.onAppear: view=%p", LOG_TAG, (void*)view);
    }
    float startAlpha = getStartAlpha(startValues, 0);
    if (startAlpha == 1) {
        startAlpha = 0;
    }
    return createAnimation(view, startAlpha, 1);
}

Animator* Fade::onDisappear(ViewGroup* /*sceneRoot*/, View* view,
                            TransitionValues* startValues, TransitionValues* /*endValues*/) {
    float startAlpha = getStartAlpha(startValues, 1);
    return createAnimation(view, startAlpha, 0);
}

float Fade::getStartAlpha(TransitionValues* startValues, float fallbackValue) {
    float startAlpha = fallbackValue;
    if (startValues != nullptr) {
        auto it = startValues->values.find(PROPNAME_TRANSITION_ALPHA);
        if (it != startValues->values.end() && it->second.has_value()) {
            startAlpha = nonstd::any_cast<float>(it->second);
        }
    }
    return startAlpha;
}

void Fade::FadeAnimatorListener::onAnimationStart(Animator& /*animation*/) {
    if (auto alive = mViewAlive.lock()) {
        if (!*alive) return;   // view mid-destruction (flag flips first in ~View)
    } else {
        return;                // view destroyed — the fade's reset is moot
    }
    if (mView->hasOverlappingRendering() && mView->getLayerType() == View::LAYER_TYPE_NONE) {
        mLayerTypeChanged = true;
        // AOSP-faithful HARDWARE (Fade.java:186): View::draw equates HW with SW
        // when there is no render node (always, in this port) — the layer is
        // cached to an ImageSurface and blitted per frame while only alpha
        // changes, so the HW spelling already gets the software-cache benefit.
        // Do NOT "fix" this to LAYER_TYPE_SOFTWARE: same behavior, less faithful.
        mView->setLayerType(View::LAYER_TYPE_HARDWARE); // CDROID setLayerType(int) — no Paint arg
    }
}

void Fade::FadeAnimatorListener::onAnimationEnd(Animator& /*animation*/) {
    if (auto alive = mViewAlive.lock()) {
        if (!*alive) return;
    } else {
        return;
    }
    mView->setTransitionAlpha(1);
    if (mLayerTypeChanged) {
        mView->setLayerType(View::LAYER_TYPE_NONE);
    }
}

} // namespace cdroid
