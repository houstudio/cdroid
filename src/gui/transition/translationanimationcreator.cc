/*********************************************************************************
 * Copyright (C) [2019] [houzh@msn.com]
 *
 * (LGPL 2.1+) — ported from android-36 android.transition.TranslationAnimationCreator.
 *********************************************************************************/
#include <transition/translationanimationcreator.h>

#include <cmath>

#include <animation/objectanimator.h>
#include <core/path.h>
#include <view/view.h>
#include <core/cdroidefs.h>   // CDROID_PUBLIC_API (internal_R.h is this TU's first cdroid header)
#include <widget/internal_R.h>

#include <transition/transitionlisteneradapter.h>

namespace cdroid {
using namespace cdroid::internal;

namespace {

// android: private static TransitionPositionListener extends AnimatorListenerAdapter implements
// TransitionListener. C++: state held via shared_ptr (mTransitionPosition/mPausedX/Y are
// mutable and shared by the animator-side and transition-side EventSet lambdas wired in
// createAnimation). mTransitionPosition is a STATE-OWNED copy: the view's keyed tag runs its
// payload deleter when the tag is cleared/replaced, so borrowing the tag's int[2] and then
// clearing the tag dangles it (the old code did exactly that — onAnimationCancel wrote through
// freed memory, re-tagged it, and ~View delete[]d it a second time; android's GC owns the
// array so its setTag(null) only drops a reference). Every callback guards its raw views on
// the liveness flag — views can die while the animator runs.
struct TransitionPositionState {
    View* mViewInHierarchy = nullptr;  // holds the transitionPosition tag
    std::weak_ptr<bool> mViewInHierarchyAlive;
    View* mMovingView = nullptr;       // the view being translated (may be an overlay copy)
    std::weak_ptr<bool> mMovingViewAlive;
    int mStartX = 0;
    int mStartY = 0;
    int mTransitionPosition[2] = {0, 0}; // state-owned copy of the interrupted position
    float mPausedX = 0;
    float mPausedY = 0;
    float mTerminalX = 0;
    float mTerminalY = 0;
    bool movingViewAlive() const { auto sp = mMovingViewAlive.lock(); return sp && *sp; }
    bool hierarchyViewAlive() const { auto sp = mViewInHierarchyAlive.lock(); return sp && *sp; }
};

} // anonymous namespace

Animator* TranslationAnimationCreator::createAnimation(View* view, TransitionValues* values,
        int viewPosX, int viewPosY, float startX, float startY, float endX, float endY,
        const TimeInterpolator* interpolator, Transition* transition) {
    float terminalX = view->getTranslationX();
    float terminalY = view->getTranslationY();
    int* startPosition = static_cast<int*>(values->view->getTag(R::id::transitionPosition));
    if (startPosition != nullptr) {
        startX = startPosition[0] - viewPosX + terminalX;
        startY = startPosition[1] - viewPosY + terminalY;
    }
    int startPosX = viewPosX + (int)lround(startX - terminalX);
    int startPosY = viewPosY + (int)lround(startY - terminalY);

    view->setTranslationX(startX);
    view->setTranslationY(startY);
    if (startX == endX && startY == endY) {
        return nullptr;
    }
    Path path;
    path.moveTo(startX, startY);
    path.lineTo(endX, endY);
    ObjectAnimator* anim = ObjectAnimator::ofFloat(view, View::TRANSLATION_X, View::TRANSLATION_Y, path);

    // android: new TransitionPositionListener(...). EventSet: one shared_ptr<State> captured by
    // the transition-side TransitionListener and the animator-side AnimatorListener/PauseListener.
    auto st = std::make_shared<TransitionPositionState>();
    st->mMovingView = view;
    st->mMovingViewAlive = view->getAliveFlag();
    st->mViewInHierarchy = values->view;
    st->mViewInHierarchyAlive = values->view->getAliveFlag();
    st->mStartX = startPosX - (int)lround(view->getTranslationX());
    st->mStartY = startPosY - (int)lround(view->getTranslationY());
    st->mTerminalX = terminalX;
    st->mTerminalY = terminalY;
    // Copy the interrupted position out of the tag, then clear it. Clearing runs the tag
    // payload's deleter, so the state must own its own copy (see the struct comment).
    if (int* tagged = static_cast<int*>(values->view->getTag(R::id::transitionPosition))) {
        st->mTransitionPosition[0] = tagged[0];
        st->mTransitionPosition[1] = tagged[1];
        values->view->setTag(R::id::transitionPosition, nullptr);
    }

    Transition::TransitionListener listener;
    listener.onTransitionEnd = [st](Transition&) {
        if (!st->movingViewAlive()) return;
        st->mMovingView->setTranslationX(st->mTerminalX);
        st->mMovingView->setTranslationY(st->mTerminalY);
    };
    transition->addListener(listener);

    Animator::AnimatorListener al;
    al.onAnimationCancel = [st](Animator&) {
        if (!st->movingViewAlive()) return;
        int* position = new int[2];
        position[0] = (int)lround(st->mStartX + st->mMovingView->getTranslationX());
        position[1] = (int)lround(st->mStartY + st->mMovingView->getTranslationY());
        st->mTransitionPosition[0] = position[0];
        st->mTransitionPosition[1] = position[1];
        if (st->hierarchyViewAlive()) {
            st->mViewInHierarchy->setTag(R::id::transitionPosition, position,
                [](void* p){ delete[] static_cast<int*>(p); });
        } else {
            delete[] position; // the tag host is gone — the interrupted position dies with it
        }
    };
    al.onAnimationEnd = [st](Animator&, bool) {};
    Animator::AnimatorPauseListener apl;
    apl.onAnimationPause = [st](Animator&) {
        if (!st->movingViewAlive()) return;
        st->mPausedX = st->mMovingView->getTranslationX();
        st->mPausedY = st->mMovingView->getTranslationY();
        st->mMovingView->setTranslationX(st->mTerminalX);
        st->mMovingView->setTranslationY(st->mTerminalY);
    };
    apl.onAnimationResume = [st](Animator&) {
        if (!st->movingViewAlive()) return;
        st->mMovingView->setTranslationX(st->mPausedX);
        st->mMovingView->setTranslationY(st->mPausedY);
    };
    anim->addListener(al);
    anim->addPauseListener(apl);
    anim->setInterpolator(interpolator);
    return anim;
}

} // namespace cdroid
