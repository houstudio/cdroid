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
#include <transition/scene.h>
#include <transition/transitionmanager.h>
#include <algorithm>

#include <core/context.h>
#include <porting/cdlog.h>
#include <view/view.h>
#include <view/viewgroup.h>
#include <view/layoutinflater.h>
#include <core/cdroidefs.h>   // CDROID_PUBLIC_API (internal_R.h is this TU's first cdroid header)
#include <widget/internal_R.h>

namespace cdroid {
using namespace cdroid::internal;

Scene::Scene(ViewGroup* sceneRoot)
    : mSceneRoot(sceneRoot) {
}

Scene::Scene(ViewGroup* sceneRoot, View* layout)
    : mSceneRoot(sceneRoot), mLayout(layout) {
}

Scene::Scene(ViewGroup* sceneRoot, ViewGroup* layout) // deprecated
    : mSceneRoot(sceneRoot), mLayout(layout) {
}

Scene::Scene(ViewGroup* sceneRoot, int layoutId, Context* context)
    : mContext(context), mLayoutId(layoutId), mSceneRoot(sceneRoot) {
}

Scene::Scene(ViewGroup* sceneRoot, const std::string& layoutResource, Context* context)
    : mContext(context), mLayoutResource(layoutResource), mSceneRoot(sceneRoot) {
}

Scene* Scene::getSceneForLayout(ViewGroup* sceneRoot, int layoutId, Context* context) {
    SparseArray<Scene*>* scenes = static_cast<SparseArray<Scene*>*>(
                                      sceneRoot->getTag(R::id::scene_layoutid_cache));
    if (scenes == nullptr) {
        scenes = new SparseArray<Scene*>();
        // Own the cache: ~View reclaims it (java would GC). Delete every cached Scene then the
        // SparseArray itself.
        sceneRoot->setTag(R::id::scene_layoutid_cache, scenes, [](void* p){
            auto* sa = static_cast<SparseArray<Scene*>*>(p);
            for(int i = 0; i < sa->size(); i++) delete sa->valueAt(i);
            delete sa;
        });
    }
    Scene* scene = scenes->get(layoutId);
    if (scene != nullptr) {
        return scene;
    }
    scene = new Scene(sceneRoot, layoutId, context);
    scenes->put(layoutId, scene);
    return scene;
}

Scene* Scene::getSceneForLayout(ViewGroup* sceneRoot, const std::string& layoutResource, Context* context) {
    // CDROID resources are string-reference based, so this is the working overload.
    // Android caches getSceneForLayout results (keyed by int id on the sceneRoot); caching a
    // string-keyed map would need an extra tag id, so for now we return a fresh Scene per call
    // (enter() re-inflates). Ownership follows the same GC-equivalent convention as the rest of
    // the transition framework (borrowed, not freed by the caller).
    return new Scene(sceneRoot, layoutResource, context);
}

ViewGroup* Scene::getSceneRoot() {
    return mSceneRoot;
}

void Scene::exit() {
    if (getCurrentScene(mSceneRoot) == this) {
        if (mExitAction) {
            mExitAction();
        }
    }
}

void Scene::enter() {
    // Apply layout change, if any
    if (mLayoutId > 0 || mLayout != nullptr || !mLayoutResource.empty()) {
        // empty out parent container before adding to it. The displaced tree is THIS scene's
        // to retire: AOSP drops it for GC (the pending transition's captured values and the
        // overlay's disappear animations keep the views alive until they drain). With a
        // transition pending/running on the root, pin the tree on the transition registry
        // (freed at drain); with none, nothing references it — free immediately (the old
        // code freed never: whole-tree leak on every scene switch, review T#22).
        ViewGroup* sceneRootView = getSceneRoot();
        std::vector<View*> displaced;
        for (int i = sceneRootView->getChildCount() - 1; i >= 0; --i) {
            displaced.push_back(sceneRootView->getChildAt(i));
        }
        sceneRootView->removeAllViews();
        auto& pending = TransitionManager::getPendingTransitions();
        const bool pinned = TransitionManager::hasActiveTransitions(sceneRootView)
                || std::find(pending.begin(), pending.end(), sceneRootView) != pending.end();
        if (pinned) {
            TransitionManager::retainDisplacedSceneViews(sceneRootView, std::move(displaced));
        } else {
            for (View* v : displaced) {
                // removeAllViews may have parked an animating child in the scene
                // root's disappearing lot — the lot entry itself dies with the
                // delete (B1: ~View unparks through mDisappearingHost), but the
                // detach dispatch does not: fire it before freeing, like the
                // fragment special-effects reclamation does. (endViewTransition
                // used to serve here, but its AOSP semantics no-op without a
                // paired startViewTransition this path never does.)
                if (v->isAttachedToWindow()) v->dispatchDetachedFromWindow();
                delete v;
            }
        }
        if (!mLayoutResource.empty()) {
            // CDROID-idiomatic path: the scene XML may carry "cdroid:layout/...";
            // resolve it to an id (the inflater is id-keyed).
            std::string name = mLayoutResource;
            const size_t slash = name.rfind('/');
            if (slash != std::string::npos) name = name.substr(slash + 1);
            const int resId = mContext->getResources().getIdentifier(name, "layout", "cdroid");
            if (resId) LayoutInflater::from(mContext)->inflate(resId, mSceneRoot, true);
        } else if (mLayoutId > 0) {
            /* The arsc is the runtime int→resource table AOSP's AppWidget/Java
             * reflection had for free: resolve the id to its qualified name and
             * ride the id-keyed inflater like every other id-driven inflate.
             * (The old "no runtime table" DEFERRED predates the arsc port.) */
            std::string resName;
            if (mContext && mContext->getResources().getResourceName(mLayoutId, &resName)) {
                const size_t slash = resName.rfind('/');
                const std::string entry = resName.substr(slash + 1);
                const size_t colon = resName.find(':');
                const std::string pkg = (colon == std::string::npos)
                        ? std::string() : resName.substr(0, colon);
                const int resId = mContext->getResources().getIdentifier(entry, "layout", pkg);
                if (resId) {
                    LayoutInflater::from(mContext)->inflate(resId, mSceneRoot, true);
                } else {
                    LOGW("Scene::enter: layout id %d (\"%s\") not found in the arsc",
                         mLayoutId, resName.c_str());
                }
            } else {
                LOGW("Scene::enter: cannot resolve layout id %d to a name", mLayoutId);
            }
        } else {
            mSceneRoot->addView(mLayout);
        }
    }
    // Notify next scene that it is entering. Subclasses may override to configure scene.
    if (mEnterAction) {
        mEnterAction();
    }
    setCurrentScene(mSceneRoot, this);
}

void Scene::setCurrentScene(ViewGroup* sceneRoot, Scene* scene) {
    sceneRoot->setTag(R::id::current_scene, scene);
}

Scene* Scene::getCurrentScene(ViewGroup* sceneRoot) {
    return static_cast<Scene*>(sceneRoot->getTag(R::id::current_scene));
}

void Scene::setEnterAction(const Runnable& action) {
    mEnterAction = action;
}

void Scene::setExitAction(const Runnable& action) {
    mExitAction = action;
}

} // namespace cdroid
