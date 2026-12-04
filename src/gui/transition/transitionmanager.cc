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
#include <transition/transitionmanager.h>
#include <fragment/specialeffectscontroller.h> // endAnimatorsOver (displaced-tree release)

#include <algorithm>
#include <memory>

#include <porting/cdlog.h>
#include <view/view.h>
#include <view/viewgroup.h>
#include <view/viewtreeobserver.h>

#include <transition/fade.h>
#include <transition/autotransition.h>
#include <transition/transitionlisteneradapter.h>

namespace cdroid {

namespace {

// ---- file-local statics (android: static fields; single UI thread → process-local) ----
ArrayMap<ViewGroup*, std::vector<Transition*>>& sRunningTransitionsRef() {
    static ArrayMap<ViewGroup*, std::vector<Transition*>> sRunningTransitions;
    return sRunningTransitions;
}
std::vector<ViewGroup*>& sPendingTransitionsRef() {
    static std::vector<ViewGroup*> sPendingTransitions;
    return sPendingTransitions;
}
Transition*& sDefaultTransitionRef() {
    static Transition* sDefaultTransition = nullptr;
    return sDefaultTransition;
}

// android: private static nested MultiListener implementing OnPreDrawListener +
// OnAttachStateChangeListener. CDROID listener callbacks are callback-member (EventSet)
// values, not virtual overrides, so MultiListener stores an OnPreDrawListener and an
// OnAttachStateChangeListener and wires their callbacks to its methods.
//
// Lifetime: MultiListener is held alive by a strong shared_ptr in sActiveListeners while
// registered. The callbacks capture a weak_ptr, so they do not keep it alive (no cycle).
// removeListeners() drops the strong ref; the executing callback's local w.lock() keeps
// the object alive until the call returns, and the member callbacks (which own the
// executing Functor) are destroyed only when MultiListener is — after the call returns.
// android: anonymous TransitionListener inside onPreDraw that removes the transition
// from the running list when it ends. Now built inline in MultiListener::onPreDraw as
// an EventSet TransitionListener value (no subclass / no new). Note the onTransitionEnd
// lambda fires after onPreDraw returns (MultiListener is gone by then), so it must NOT
// capture this/mSceneRoot or the local runningTransitions ref — sceneRoot is captured by
// value and the running map is fetched via the stable TransitionManager::getRunningTransitions().

class MultiListener: public std::enable_shared_from_this<MultiListener> {
  public:
    Transition* mTransition;
    ViewGroup* mSceneRoot;
    ViewTreeObserver* mViewTreeObserver;
    ViewTreeObserver::OnPreDrawListener mPreDraw;
    View::OnAttachStateChangeListener mAttach;

    static std::vector<std::shared_ptr<MultiListener>>& activeListeners() {
        static std::vector<std::shared_ptr<MultiListener>> sActiveListeners;
        return sActiveListeners;
    }

    // Displaced scene trees awaiting reclamation: Scene::enter swapped them out; AOSP's GC
    // keeps them alive for the pending transition's captured start values and the overlay's
    // disappear animations, and reclaims them once unreachable. CDROID pins them here and
    // frees them when the root's transitions drain (or the root dies / never starts).
    static ArrayMap<ViewGroup*, std::vector<View*>>& displacedSceneViews() {
        static ArrayMap<ViewGroup*, std::vector<View*>> sDisplaced;
        return sDisplaced;
    }

    static void releaseDisplacedSceneViews(ViewGroup* root, bool rootAlive = true) {
        if (root == nullptr) return;
        std::vector<View*>* views = displacedSceneViews().get(root);
        if (views == nullptr) return;
        std::vector<View*> owned = std::move(*views);
        displacedSceneViews().remove(root);
        // Release AFTER the animations/overlay have let go (this runs at drain/detach).
        for (View* v : owned) {
            // The parked-lot entry dies with the delete (B1: ~View unparks through
            // mDisappearingHost); dispatch the detach before freeing like the scene
            // switch does. (endViewTransition used to serve here but its AOSP
            // semantics no-op without a paired startViewTransition.) The dead-root
            // sweep keeps the gate: v->mAttachInfo points into the dead root's
            // window and must not be walked.
            if (rootAlive && v->isAttachedToWindow()) v->dispatchDetachedFromWindow();
            endAnimatorsOver(v); // fragment-module helper: stop anything still ticking over the tree
            delete v;
        }
    }

    std::weak_ptr<bool> mSceneRootAlive; // external flag: sweep tests the root WITHOUT
                                          // touching the (possibly freed) root object

    MultiListener(Transition* transition, ViewGroup* sceneRoot)
        : mTransition(transition), mSceneRoot(sceneRoot),
          mSceneRootAlive(sceneRoot ? sceneRoot->getAliveFlag() : std::weak_ptr<bool>()),
          mViewTreeObserver(sceneRoot->getViewTreeObserver()) {
    }

    // Set once the clone actually enters the running list (onPreDraw). Until
    // then this MultiListener is its sole referent: a never-started clone's
    // setDeleteWhenEnded post can never fire, so ~no-GC CDROID must free it
    // at the abandonment points (valgrind: TransitionSet::clone lost via
    // beginDelayedTransition when the scene root is torn down first).
    bool mStarted = false;

    void start() {
        std::weak_ptr<MultiListener> w = shared_from_this();
        mPreDraw = [w]()->bool{
            if (auto s = w.lock()) {
                return s->onPreDraw();
            }
            return true;
        };
        mAttach.onViewAttachedToWindow = [](View&) {};
        mAttach.onViewDetachedFromWindow = [w](View& v) {
            if (auto s = w.lock()) {
                s->onViewDetachedFromWindow(v);
            }
        };
        mSceneRoot->addOnAttachStateChangeListener(mAttach);
        mViewTreeObserver->addOnPreDrawListener(mPreDraw);
    }

    void removeListeners() {
        if (mViewTreeObserver->isAlive()) {
            mViewTreeObserver->removeOnPreDrawListener(mPreDraw);
        } else {
            mSceneRoot->getViewTreeObserver()->removeOnPreDrawListener(mPreDraw);
        }
        mSceneRoot->removeOnAttachStateChangeListener(mAttach);
        auto& active = activeListeners();
        std::shared_ptr<MultiListener> self = shared_from_this();
        active.erase(std::remove(active.begin(), active.end(), self), active.end());
    }

    bool onPreDraw() {
        removeListeners();

        // Don't start the transition if it's no longer pending.
        auto& pending = TransitionManager::getPendingTransitions();
        auto pit = std::find(pending.begin(), pending.end(), mSceneRoot);
        if (pit == pending.end()) {
            // Never started, and never will (someone else cleared pending):
            // nothing ends this clone (AOSP reclaims it by GC).
            delete mTransition;
            releaseDisplacedSceneViews(mSceneRoot);
            return true;
        }
        pending.erase(pit);

        // Add to running list, handle end to remove it
        ArrayMap<ViewGroup*, std::vector<Transition*>>& runningTransitions =
                    TransitionManager::getRunningTransitions();
        std::vector<Transition*>* currentTransitions = runningTransitions.get(mSceneRoot);
        std::vector<Transition*> previousRunningTransitions;
        if (currentTransitions == nullptr) {
            runningTransitions.put(mSceneRoot, std::vector<Transition*>());
            currentTransitions = runningTransitions.get(mSceneRoot);
        } else if (!currentTransitions->empty()) {
            previousRunningTransitions = *currentTransitions;
        }
        currentTransitions->push_back(mTransition);
        mStarted = true;   // the running-list end listener now owns the lifecycle
        // android: new RunningEndListener() added to mTransition. EventSet value: capture
        // sceneRoot by value (MultiListener is destroyed before this fires) and fetch the
        // running map via the stable static getter.
        ViewGroup* sceneRoot = mSceneRoot;
        Transition::TransitionListener endListener;
        endListener.onTransitionEnd = [sceneRoot](Transition& transition) {
            std::vector<Transition*>* currentTransitions =
                TransitionManager::getRunningTransitions().get(sceneRoot);
            if (currentTransitions != nullptr) {
                currentTransitions->erase(
                    std::remove(currentTransitions->begin(), currentTransitions->end(), &transition),
                    currentTransitions->end());
                if (currentTransitions->empty()) {
                    // Root drained: the displaced scene tree pinned at Scene::enter is
                    // unreachable now (GC-equivalent moment).
                    releaseDisplacedSceneViews(sceneRoot);
                    // Upstream's map is WeakReference-held (dies with its last listener); drop the key.
                    TransitionManager::getRunningTransitions().remove(sceneRoot);
                }
            }
        };
        mTransition->addListener(endListener);
        mTransition->captureValues(mSceneRoot, false);
        if (!previousRunningTransitions.empty()) {
            for (Transition* runningTransition : previousRunningTransitions) {
                runningTransition->resume(mSceneRoot);
            }
        }
        mTransition->playTransition(mSceneRoot);
        return true;
    }

    void onViewDetachedFromWindow(View& /*v*/) {
        removeListeners();

        auto& pending = TransitionManager::getPendingTransitions();
        auto pit = std::find(pending.begin(), pending.end(), mSceneRoot);
        if (pit != pending.end()) {
            pending.erase(pit);
        }

        std::vector<Transition*>* runningTransitions =
            TransitionManager::getRunningTransitions().get(mSceneRoot);
        if (runningTransitions != nullptr && !runningTransitions->empty()) {
            std::vector<Transition*> copy = *runningTransitions;
            for (Transition* runningTransition : copy) {
                runningTransition->resume(mSceneRoot);
            }
        }
        mTransition->clearValues(true);
        // Detached before ever starting (onPreDraw never ran): the clone will
        // not run and cannot end, so its deleteWhenEnded post never fires —
        // free it here (Java: unreachable, GC'd).
        if (!mStarted) {
            delete mTransition;
        }
        releaseDisplacedSceneViews(mSceneRoot);
    }
};

} // anonymous namespace

// ---- default transition ----
void TransitionManager::setDefaultTransition(Transition* transition) {
    sDefaultTransitionRef() = transition;
}

Transition* TransitionManager::getDefaultTransition() {
    Transition*& t = sDefaultTransitionRef();
    if (t == nullptr) {
        // android default: AutoTransition (sequential Fade OUT → ChangeBounds → Fade IN).
        t = new AutoTransition();
    }
    return t;
}

// ---- transition registration ----
void TransitionManager::setTransition(Scene* scene, Transition* transition) {
    mSceneTransitions.put(scene, transition);
}

void TransitionManager::setTransition(Scene* fromScene, Scene* toScene, Transition* transition) {
    ArrayMap<Scene*, Transition*>* sceneTransitionMap = mScenePairTransitions.get(toScene);
    if (sceneTransitionMap == nullptr) {
        mScenePairTransitions.put(toScene, ArrayMap<Scene*, Transition*>());
        sceneTransitionMap = mScenePairTransitions.get(toScene);
    }
    sceneTransitionMap->put(fromScene, transition);
}

Transition* TransitionManager::getTransition(Scene* scene) {
    Transition* transition = nullptr;
    ViewGroup* sceneRoot = scene->getSceneRoot();
    if (sceneRoot != nullptr) {
        Scene* currScene = Scene::getCurrentScene(sceneRoot);
        if (currScene != nullptr) {
            ArrayMap<Scene*, Transition*>* sceneTransitionMap = mScenePairTransitions.get(scene);
            if (sceneTransitionMap != nullptr) {
                Transition** tp = sceneTransitionMap->get(currScene);
                if (tp != nullptr && *tp != nullptr) {
                    return *tp;
                }
            }
        }
    }
    Transition** tp = mSceneTransitions.get(scene);
    transition = (tp != nullptr) ? *tp : nullptr;
    return (transition != nullptr) ? transition : getDefaultTransition();
}

// ---- scene change machinery ----
void TransitionManager::changeScene(Scene* scene, Transition* transition) {
    ViewGroup* sceneRoot = scene->getSceneRoot();
    auto& pending = getPendingTransitions();
    if (std::find(pending.begin(), pending.end(), sceneRoot) != pending.end()) {
        return;
    }
    Scene* oldScene = Scene::getCurrentScene(sceneRoot);
    if (transition == nullptr) {
        if (oldScene != nullptr) {
            oldScene->exit();
        }
        scene->enter();
    } else {
        pending.push_back(sceneRoot);
        Transition* transitionClone = transition->clone();
        transitionClone->setDeleteWhenEnded(true); // throwaway clone; freed after end()
        transitionClone->setSceneRoot(sceneRoot);
        if (oldScene != nullptr && oldScene->isCreatedFromLayoutResource()) {
            transitionClone->setCanRemoveViews(true);
        }
        sceneChangeSetup(sceneRoot, transitionClone);
        scene->enter();
        sceneChangeRunTransition(sceneRoot, transitionClone);
    }
}

void TransitionManager::sceneChangeSetup(ViewGroup* sceneRoot, Transition* transition) {
    // Capture current values
    std::vector<Transition*>* runningTransitions = getRunningTransitions().get(sceneRoot);
    if (runningTransitions != nullptr && !runningTransitions->empty()) {
        for (Transition* runningTransition : *runningTransitions) {
            runningTransition->pause(sceneRoot);
        }
    }
    if (transition != nullptr) {
        transition->captureValues(sceneRoot, true);
    }
    // Notify previous scene that it is being exited
    Scene* previousScene = Scene::getCurrentScene(sceneRoot);
    if (previousScene != nullptr) {
        previousScene->exit();
    }
}


bool TransitionManager::hasActiveTransitions(ViewGroup* sceneRoot) {
    if (sceneRoot == nullptr) return false;
    // Opportunistic sweep: a root that died WITHOUT a detach dispatch (legacy-animation
    // disappearing-view removal + ~ViewGroup's delete loop) leaves its MultiListener in the
    // static active list forever, clone and all (review T#24). Drop the dead ones the same
    // way onViewDetachedFromWindow would have.
    auto& active = MultiListener::activeListeners();
    // Snapshot-then-dispatch (by-value shared_ptrs = the GC-equivalent strong refs):
    // the cancel() below runs user listeners that may grow/nest-mutate the static
    // registry, and a re-entrant sweep must not double-process this frame's entries.
    std::vector<std::shared_ptr<MultiListener>> snapshot = active;
    for (size_t i = snapshot.size(); i > 0; --i) {
        const std::shared_ptr<MultiListener>& listener = snapshot[i - 1];
        std::shared_ptr<bool> rootAlive = listener->mSceneRootAlive.lock();
        // mTransition == nullptr: already swept by a nested frame's tombstone.
        if (listener && listener->mSceneRoot && !rootAlive && listener->mTransition) {
            // Leave the registry BEFORE dispatching (erase-by-value: nested transitions
            // may have shifted the live vector since this frame snapshotted it).
            auto lit = std::find(active.begin(), active.end(), listener);
            if (lit != active.end()) active.erase(lit);
            // A started clone on a dead root never receives its animator-end end() (the
            // animators tick against freed views). cancel() ends it without touching the
            // root: end() scrubs dead views FIRST (transition.cc), so its tail is safe —
            // and the scrub is why this cannot deref the freed tree.
            if (listener->mStarted) {
                listener->mTransition->cancel();
                // A PAUSED clone (pause() pulled its animation callbacks) never gets the
                // animator-end end() and so never queues its deferred self-delete — end it
                // here or it leaks with the dead root (review 1004 minor).
                if (!listener->mTransition->isEnded()) {
                    delete listener->mTransition;
                }
            } else {
                delete listener->mTransition;
            }
            listener->mTransition = nullptr; // tombstone: a stale outer snapshot must skip it
            // Drop the stale pending key too, or the dead root stays "pending" forever
            // (review 1004 minor).
            auto& pending = TransitionManager::getPendingTransitions();
            auto pit = std::find(pending.begin(), pending.end(), listener->mSceneRoot);
            if (pit != pending.end()) pending.erase(pit);
            MultiListener::releaseDisplacedSceneViews(listener->mSceneRoot, /*rootAlive=*/false);
        }
    }
    // An ANCESTOR-keyed clone captures this whole subtree (captureHierarchy walks down), so a
    // per-container guard asking about its own root must see ancestor-keyed transitions too
    // (the exact match missed them — review T#20, the reachability hole behind the GT family).
    for (ViewGroup* v = sceneRoot; v != nullptr; v = dynamic_cast<ViewGroup*>(v->getParent())) {
        for (const auto& listener : MultiListener::activeListeners()) {
            if (listener && listener->mSceneRoot == v) return true;
        }
        auto* running = getRunningTransitions().get(v);
        if (running != nullptr && !running->empty()) return true;
    }
    return false;
}

void TransitionManager::retainDisplacedSceneViews(ViewGroup* root, std::vector<View*> views) {
    if (root == nullptr || views.empty()) return;
    std::vector<View*>* existing = MultiListener::displacedSceneViews().get(root);
    if (existing != nullptr) {
        for (View* v : views) existing->push_back(v);
    } else {
        MultiListener::displacedSceneViews().put(root, std::move(views));
    }
}

void TransitionManager::sceneChangeRunTransition(ViewGroup* sceneRoot, Transition* transition) {
    if (transition != nullptr && sceneRoot != nullptr) {
        std::shared_ptr<MultiListener> listener = std::make_shared<MultiListener>(transition, sceneRoot);
        MultiListener::activeListeners().push_back(listener);
        listener->start();
    }
}

void TransitionManager::transitionTo(Scene* scene) {
    changeScene(scene, getTransition(scene));
}

void TransitionManager::go(Scene* scene) {
    changeScene(scene, getDefaultTransition());
}

void TransitionManager::go(Scene* scene, Transition* transition) {
    changeScene(scene, transition);
}

Transition* TransitionManager::beginDelayedTransition(ViewGroup* sceneRoot) {
    return beginDelayedTransition(sceneRoot, nullptr);
}

Transition* TransitionManager::beginDelayedTransition(ViewGroup* sceneRoot, Transition* transition) {
    auto& pending = getPendingTransitions();
    if (std::find(pending.begin(), pending.end(), sceneRoot) == pending.end() && sceneRoot->isLaidOut()) {
        if (Transition::DBG) {
            LOGD("beginDelayedTransition: root=%p transition=%p", (void*)sceneRoot, (void*)transition);
        }
        pending.push_back(sceneRoot);
        if (transition == nullptr) {
            transition = getDefaultTransition();
        }
        Transition* transitionClone = transition->clone();
        transitionClone->setDeleteWhenEnded(true); // throwaway clone; freed after end()
        sceneChangeSetup(sceneRoot, transitionClone);
        Scene::setCurrentScene(sceneRoot, nullptr);
        sceneChangeRunTransition(sceneRoot, transitionClone);
        return transitionClone; // the running clone; a caller may addListener() on it
    }
    return nullptr; // no-op (not laid out / already pending): no clone created
}

void TransitionManager::endTransitions(ViewGroup* sceneRoot) {
    auto& pending = getPendingTransitions();
    pending.erase(std::remove(pending.begin(), pending.end(), sceneRoot), pending.end());

    std::vector<Transition*>* runningTransitions = getRunningTransitions().get(sceneRoot);
    if (runningTransitions != nullptr && !runningTransitions->empty()) {
        // Copy in case this is called by an onTransitionEnd listener
        std::vector<Transition*> copy = *runningTransitions;
        for (int i = (int)copy.size() - 1; i >= 0; i--) {
            copy[i]->forceToEnd(sceneRoot);
        }
    }
}

ArrayMap<ViewGroup*, std::vector<Transition*>>& TransitionManager::getRunningTransitions() {
    return sRunningTransitionsRef();
}

std::vector<ViewGroup*>& TransitionManager::getPendingTransitions() {
    return sPendingTransitionsRef();
}

} // namespace cdroid
