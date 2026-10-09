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
#include <porting/cdlog.h>
#include <fragment/defaultspecialeffectscontroller.h>
#include <fragment/fragment.h>
#include <fragment/fragmentanim.h>
#include <fragment/fragmentstatemanager.h>   // getSharedElements (SEC default effect)
#include <fragment/sharedelementcallback.h>
#include <fragment/fragmenttransitionimpl.h>
#include <animation/animation.h>
#include <transition/transition.h>
#include <transition/transitionmanager.h>
#include <transition/transitioninflater.h>
#include <view/view.h>
#include <view/viewgroup.h>
#include <core/context.h>
#include <core/handler.h>
#include <memory>

namespace cdroid{

void DefaultSpecialEffectsController::collectEffects(std::vector<Operation*>& operations, bool isPop){
    roundClones().clear();   // per-round: effects of one burst share one clone per container
    // syncAnimations: the last operation's anims propagate to every fragment in the batch (androidx),
    // so sibling fragments in one transaction share the same enter/exit set.
    if(!operations.empty()){
        Operation* last = operations.back();
        Fragment* lastFrag = last ? last->mFragment : nullptr;
        if(lastFrag){
            for(Operation* op : operations){
                Fragment* f = op->mFragment;
                if(f && f != lastFrag){
                    f->setAnimations(lastFrag->mEnterAnim, lastFrag->mExitAnim,
                                     lastFrag->mPopEnterAnim, lastFrag->mPopExitAnim);
                }
            }
        }
    }
    // Per op: Fragment Transition API (highest) > custom anim (R.anim) > default Fade/shared.
    mHasTransitionEffect = false; // recompute per round; set true when any op takes a Transition clone
    for(Operation* op : operations){
        Fragment* f = op->mFragment;
        if(!f || !f->mView) continue;
        bool enter = (op->mFinalState == Operation::State::VISIBLE);
        // Priority 1: Fragment Transition (enterTransition/exitTransition/reenter/return).
        Transition* fragTrans = nullptr;
        if(enter){
            fragTrans = isPop ? (f->mReenterTransition ? f->mReenterTransition : f->mEnterTransition)
                              : f->mEnterTransition;
        } else {
            fragTrans = isPop ? (f->mReturnTransition ? f->mReturnTransition : f->mExitTransition)
                              : f->mExitTransition;
        }
        if(fragTrans){
            op->addEffect(new TransitionEffect(op, fragTrans->clone()));
            mHasTransitionEffect = true;
        } else {
            // Priority 2: custom anim (R.anim) — legacy Animation.
            Context* ctx = f->getContext();
            Animation* anim = ctx ? FragmentAnim::loadAnimation(ctx, f, enter, isPop) : nullptr;
            if(anim){
                op->addEffect(new AnimationEffect(op, anim));
            } else {
                // Priority 3: default Fade / shared element Transition. The shared mapping
                // resolved by the entering fragment's FragmentStateManager (from the
                // transaction's addSharedElement names, matched by transitionName) rides on
                // the FSM; a non-empty mapping upgrades the default Fade to the shared-element
                // merge (ChangeBounds on the shared targets + Fade). A fragment-provided
                // setSharedElementEnterTransition wins outright (androidx Fragment.java:2662).
                const std::map<std::string, View*>* shared = nullptr;
                if (auto* fsmOp = dynamic_cast<FragmentStateManagerOperation*>(op)) {
                    if (FragmentStateManager* fsm = fsmOp->getFSM()) {
                        if (!fsm->getSharedElements().empty()) shared = &fsm->getSharedElements();
                    }
                }
                if (op->mFinalState == Operation::State::REMOVED) {
                    op->addEffect(new TransitionEffect(op,
                        FragmentTransitionImpl::makeExitTransition()));
                } else if (shared) {
                    // androidx DSEC :483-489: forward takes the enter pair, pop the
                    // return pair (falling back to enter when unset — androidx
                    // sharedElementReturnTransition defaults to sharedElementEnterTransition).
                    Transition* custom = isPop
                            ? (f->getSharedElementReturnTransition()
                               ? f->getSharedElementReturnTransition()
                               : f->getSharedElementEnterTransition())
                            : f->getSharedElementEnterTransition();
                    if (custom) {
                        op->addEffect(new TransitionEffect(op, custom->clone()));
                    } else {
                        op->addEffect(new TransitionEffect(op,
                            FragmentTransitionImpl::makeEnterTransition(*shared)));
                    }
                } else {
                    op->addEffect(new TransitionEffect(op,
                        FragmentTransitionImpl::makeEnterTransition(SharedElementMapping{})));
                }
                mHasTransitionEffect = true;
            }
        }
        // Ensure the container change (addView/removeView) applies via applyState on completion.
        op->addCompletionListener([this, op](){ applyContainerChangesToOperation(op); });
    }
}

namespace { // file-local: retry-until-idle view reclaim

// The reclaim chain's home: a process-lifetime Handler on the main looper.
// Posting on the CONTAINER (cont->post) dropped the whole chain whenever the
// container detached before a hop ran — a detached View's posts land in its
// HandlerActionQueue, which is only flushed by a dispatchAttachedToWindow that
// a dying tree never gets — so an off-tree fragment view (sole-owned by this
// closure; applyState already removed it, ~Fragment never deletes mView) was
// never freed (valgrind: a whole DemoPageFragment inflation, 2.2KB root +
// 1.28MB subtree, definitely lost on every window recreate that landed while a
// page-switch exit transition was still settling). First call is post-App
// (fragment machinery), so the main looper exists. Never deleted: one fixed
// block, and ~WindowManager's quit-time drainMessageQueue runs any hop still
// pending at exit instead of leaking it with the dropped message.
Handler* viewReclaimHandler(){
    static Handler* h = new Handler();
    return h;
}

} // anonymous namespace

// Self-repost WITHOUT a self-referencing closure. A closure cannot reference
// itself safely:
//  - capturing its own shared_ptr<function> is an unbreakable cycle (leak);
//  - capturing its own Runnable BY VALUE copies the PRE-assignment (empty)
//    functor — CallbackBase copies share mFunctor and the capture happens
//    before operator= installs the real one, so the in-body repost no-ops
//    (repro'd: the reclaim body never runs at all);
//  - capturing by reference dangles once the enclosing lambda returns.
// Recursion sidesteps all three: each hop builds a FRESH Runnable from the
// by-value state and posts it, so no closure ever references itself.
void scheduleViewReclaim(ViewGroup* cont, View* view, Fragment* fragment,
                         std::weak_ptr<bool> fragAlive, std::weak_ptr<bool> ctrlAlive,
                         std::function<void()> hook, bool soleOwner) {
    Runnable retry;
    retry = [cont, view, fragment, fragAlive, ctrlAlive, hook, soleOwner](){
        // Superseded generation (shared-owner path only): the fragment moved on
        // to a NEW view (stepUp's stale-view hand-off already gave this tree to
        // a sole-owner hop) or died (~Fragment already freed it). Nothing left
        // to wait for — exit instead of polling a doomed container's
        // transitions forever (the unbounded repost storm), and never touch
        // `view`: its sole owner already ran. A soleOwner hop IS the owner
        // regardless of what the fragment points at now — never exit early.
        if(!soleOwner && (fragAlive.expired() || (fragment && fragment->mView != view))){
            if(hook) hook();
            return;
        }
        // Retry until NO transition is pending/running on the container:
        // a still-active clone (e.g. a dialog round's Fade that captured the
        // whole tree) dereferences this view from its startValues at preDraw.
        // The SEC is tag-owned by the container: once it is gone the container
        // itself is dead (or dying), so don't touch cont — and there is nobody
        // left to wait for: the doomed-subtree teardown already ended every
        // transition over this view, so fall through and free it.
        const bool ctrlLive = !ctrlAlive.expired();
        if(ctrlLive && TransitionManager::hasActiveTransitions(cont)){
            scheduleViewReclaim(cont, view, fragment, fragAlive, ctrlAlive, hook, soleOwner); // next hop: fresh Runnable
            return;
        }
        {
        // Free path. Shared-owner: fragAlive holds and mView == view (or the
        // view is ownerless) — this hop is the sole surviving deleter; it also
        // runs the view lifecycle. Sole-owner: the caller (stepUp's stale-view
        // hand-off) already ran performDestroyView and cleared mView — the hop
        // owns the tree unconditionally and must free it even then.
        endAnimatorsOver(view);
        endTransitionsOver(view);
        if(!soleOwner && fragment && fragment->mView == view){
            fragment->performDestroyView();
            fragment->mView = nullptr;
        }
        // Detach from the parent BEFORE delete: ~View only does mParent->removeViewInternal
        // (mChildren) for a still-parented view. Since B1 a parked view is also unparked
        // by ~View through the mDisappearingHost back-link (no stale lot entry, no
        // drawing-a-freed-view), but the explicit removeView below is still required for
        // the detach dispatch side effects (listener/cancel paths), so keep it.
        if(view->getParent()) view->getParent()->removeView(view);
        // A view parked in mDisappearingChildren has mParent==null (the removeView above
        // was skipped) but was never dispatch-detached — its mAttachInfo still points at
        // the window. Posted runnables holding raw view pointers (accessibility scrolled/
        // content-changed) would fire after this delete and read freed memory; dispatch
        // the detach now so View::onDetachedFromWindowInternal cancels them.
        if(view->isAttachedToWindow()) view->dispatchDetachedFromWindow();
        delete view;
        if(hook) hook();
        }
    };
    viewReclaimHandler()->post(retry);
}

void AnimationEffect::onCommit(ViewGroup* container){
    Fragment* f = mOperation->mFragment;
    if(!f || !f->mView || !mAnimation){ mOperation->completeEffect(this); return; }
    cdroid::View* view = f->mView;
    // Clone for the View: View::setAnimation deletes the previous animation, so we must hand it
    // its own copy; the original mAnimation is owned by this Effect (deleted in dtor).
    Animation* animClone = mAnimation->clone();
    if(mOperation->mFinalState != SpecialEffectsController::Operation::State::REMOVED){
        // add/show: complete immediately (cannot attach an end listener without clobbering the
        // fragment's own; per androidx AnimationEffect.onCommit).
        view->startAnimation(animClone);
        mOperation->completeEffect(this);
    } else {
        // remove: let the animation play while the view is still attached (don't removeView in
        // commitEffects — set isAwaitingContainerChanges=false). onAnimationEnd removes the view
        // + completes. This mirrors androidx EndViewTransitionAnimation (view stays until anim ends).
        mOperation->mIsAwaitingContainerChanges = false;
        Animation::AnimationListener lst;
        ViewGroup* cont = container;
        auto* op = mOperation;
        auto* self = this;
        cdroid::View* v = view;
        // Copy the reclaim hook BY VALUE (see TransitionEffect): completeEffect runs INSIDE this post
        // (async), so the hook fires after it — that ordering is what makes mState==INITIALIZING
        // observable for reclaimFragment's guard.
        auto hook = mOperation->mReclaimHook;
        lst.onAnimationEnd = [cont, v, op, self, hook](Animation&){
            // Defer to a post: inside this listener the animClone is still on the call stack (it
            // invoked us), so we cannot setAnimation(nullptr) (which deletes it) yet. In the post the
            // listener has returned; clearing mCurrentAnimation first makes removeView take the
            // dispatchDetachedFromWindow branch instead of addDisappearingView — otherwise the view
            // stays in mDisappearingChildren and keeps being drawn, and the delete below would free a
            // view still referenced there (UAF on the next draw: RenderNode/applyLegacyAnimation on a
            // freed view whose mParent is null — the navdemo crash).
            cont->post([cont, v, op, self, hook](){
                v->setAnimation(nullptr);              // delete the ended animClone; clear mCurrentAnimation
                // Mirror TransitionEffect's scheduleDelete: destroy the fragment's
                // view lifecycle BEFORE freeing the tree, so a later pop re-add
                // cannot observe a dangling fragment->mView.
                Fragment* frag = op->mFragment;
                // Capture the liveness flag while the fragment is alive: hook() below may
                // reclaimFragment (delete) it before the parking call reads the flag.
                std::weak_ptr<bool> fragAlive = frag ? std::weak_ptr<bool>(frag->mAliveFlag)
                                                     : std::weak_ptr<bool>();
                if(frag && frag->mView == v){
                    frag->performDestroyView();
                    frag->mView = nullptr;
                }
                op->completeEffect(self);
                if(hook) hook();                       // reclaim fragment now (independent of the view)
                if(op->mController && op->mController->hasTransitionEffect()){
                    // A sibling TransitionEffect's clone (beginDelayedTransition on this container)
                    // captured v in its startValues, and its ObjectAnimator keeps advancing in
                    // Choreographer CALLBACK_ANIMATION for frames after this legacy anim ends. Freeing
                    // v now (drainMessageQueue) would leave the clone dereferencing freed memory next
                    // CALLBACK_ANIMATION -> UAF. Keep v alive (GONE, still parented) and hand it to the
                    // controller; the clone's true end (TransitionEffect listener) reclaims it once
                    // nothing references it anymore.
                    // The clone's ObjectAnimator only needs v ALIVE (setTransitionAlpha), not
                    // parented. Detach v now and hand sole ownership to the controller: while it
                    // stays in mChildren, a window/host teardown that deletes the tree races the
                    // clone-end reclaim post (whoever runs second touches a freed view). Off-tree,
                    // the tree delete can never reach it and the reclaim (removeView-belt +
                    // delete) stays single-owner.
                    v->setVisibility(cdroid::View::GONE);
                    if(v->getParent()) v->getParent()->removeView(v);
                    op->mController->deferExitViewDelete(v, op->mFragment, fragAlive);
                } else {
                    // No Transition clone on this container -> nothing references v post-anim. Safe to
                    // detach + free now (mCurrentAnimation already cleared above so removeView takes
                    // the plain detach branch instead of addDisappearingView).
                    // hasTransitionEffect() only sees THIS controller's effects; a clone started by
                    // another operation/controller (round-sharing, sibling container) can still hold a
                    // running animator over v — end anything still ticking over the subtree (no-op
                    // when nothing runs), same guard as scheduleViewReclaim.
                    endAnimatorsOver(v);
                    endTransitionsOver(v);
                    if(v->getParent()) cont->removeView(v);
                    // Same disappearing-children shape as scheduleViewReclaim: without a
                    // parent the removeView above was skipped, so dispatch the detach
                    // (cancels posted callbacks holding raw view pointers) before delete.
                    if(v->isAttachedToWindow()) v->dispatchDetachedFromWindow();
                    delete v;
                }
            });
        };
        animClone->setAnimationListener(lst);
        view->startAnimation(animClone);
    }
}

void TransitionEffect::onCommit(ViewGroup* container){
    if(!mTransition || !container){ mOperation->completeEffect(this); return; }
    // beginDelayedTransition clones mTransition and returns the RUNNING clone (the one that actually
    // animates). clone() no longer inherits the original's listeners (copyCloneFields clears them),
    // so to reclaim the fragment view when the clone truly ends we addListener() on the returned
    // clone directly — not on mTransition, not on op-completion.
    //
    // Round-sharing: a replace produces enter+exit effects on the SAME container; the second
    // beginDelayedTransition would return null (container pending) and its else-branch would
    // delete the view immediately while the first clone's captured startValues still reference
    // it (UAF in Visibility::onDisappear). Every effect of the round reuses the first clone.
    auto* controller = static_cast<DefaultSpecialEffectsController*>(mOperation->mController);
    Transition* clone = nullptr;
    auto& roundClones = controller->roundClones();
    auto cached = roundClones.find(container);
    if (cached != roundClones.end()) {
        clone = cached->second;                      // this round's shared clone
    } else {
        clone = TransitionManager::beginDelayedTransition(container, mTransition);
        if (clone != nullptr) roundClones[container] = clone;
    }
    // Reclaim legacy-Animation exit views (deferred by a sibling AnimationEffect) when this clone
    // truly ends — by then its ObjectAnimator no longer dereferences them, so freeing is safe.
    // The alive-guard makes the callback a no-op if the controller is already destroyed.
    SpecialEffectsController* ctrl = mOperation->mController;
    if(clone && ctrl){
        std::weak_ptr<bool> alive = ctrl->getAlive();
        Transition::TransitionListener reclaimLst;
        reclaimLst.onTransitionEnd    = [ctrl, alive](Transition&){ if(alive.lock()) ctrl->reclaimDeferredExitViews(); };
        reclaimLst.onTransitionCancel = [ctrl, alive](Transition&){ if(alive.lock()) ctrl->reclaimDeferredExitViews(); };
        clone->addListener(reclaimLst);
    }
    if(mOperation->mFinalState == SpecialEffectsController::Operation::State::REMOVED){
        Fragment* f = mOperation->mFragment;
        cdroid::View* view = f ? f->mView : nullptr;
        if(view){
            // Reclaim on the clone's true end, NOT on op-completion: complete() is synchronous below,
            // before the async clone plays, so a delete-on-complete would UAF the clone's
            // startValues->view. completeEffect stays synchronous so the op retires during
            // commitEffects and the FSM's awaiting-effect clamp (floors expected at the un-landable
            // AWAITING_EXIT_EFFECTS=3) is never observed — no busy-loop. The delete is POSTED past
            // onTransitionEnd so end()'s overlay teardown finishes first. Reclaim never calls
            // completeEffect/moveToExpectedState. Sole-deleter: ~Fragment doesn't delete mView.
            auto fired = std::make_shared<bool>(false);
            ViewGroup* cont = container;
            // Copy the reclaim hook BY VALUE into the posted lambda (don't read op->mReclaimHook
            // inside it): trim may delete this op before the post fires. Invoked after `delete view`
            // — by then completeEffect has run synchronously and the FSM has walked the fragment to
            // its final state (INITIALIZING for a hard remove), so reclaimFragment's mState guard is
            // observable.
            Fragment* fragment = mOperation->mFragment;
            auto hook = mOperation->mReclaimHook;
            std::weak_ptr<bool> fragAlive = fragment ? std::weak_ptr<bool>(fragment->mAliveFlag)
                                                     : std::weak_ptr<bool>();
            std::weak_ptr<bool> ctrlAlive2 = ctrl ? ctrl->getAlive() : std::weak_ptr<bool>();
            auto scheduleDelete = [cont, view, fragment, fragAlive, ctrlAlive2, fired, hook](){
                if(*fired) return; *fired = true;
                // Retry-until-no-transitions lives in scheduleViewReclaim():
                // recursion gives the self-repost without any closure referencing
                // itself (see the rationale there).
                scheduleViewReclaim(cont, view, fragment, fragAlive, ctrlAlive2, hook);
            };
            if(clone){
                Transition::TransitionListener lst;
                lst.onTransitionEnd = [scheduleDelete](Transition&){ scheduleDelete(); };
                lst.onTransitionCancel = [scheduleDelete](Transition&){ scheduleDelete(); };
                clone->addListener(lst);
            } else if (roundClones.find(container) == roundClones.end()) {
                // No clone at all (not laid out): nothing animates the view.
                scheduleDelete();
            } else {
                // Shared round clone exists: defer this view's delete to that clone's end,
                // exactly like the clone-owner path above.
                Transition::TransitionListener lst;
                lst.onTransitionEnd = [scheduleDelete](Transition&){ scheduleDelete(); };
                lst.onTransitionCancel = [scheduleDelete](Transition&){ scheduleDelete(); };
                roundClones[container]->addListener(lst);
            }
        }
    }
    mOperation->completeEffect(this);  // synchronous: retire op now (running->completed), dodge the clamp
}

}//namespace cdroid
