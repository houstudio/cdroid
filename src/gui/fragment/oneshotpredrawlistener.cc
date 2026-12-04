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
#include <fragment/oneshotpredrawlistener.h>
#include <cdlog.h>
#include <algorithm>
#include <vector>

namespace cdroid{

// Strong-ref pin list (the MultiListener pattern): the VTO and the attach
// listener hold the CALLBACK by value, whose lambdas capture only weak_ptr —
// nothing else keeps this object alive after add() returns. Pin here until
// remove() fires (preDraw once, or view detach).
static std::vector<std::shared_ptr<OneShotPreDrawListener>>& pinnedListeners() {
    static std::vector<std::shared_ptr<OneShotPreDrawListener>> sPinned;
    return sPinned;
}

void OneShotPreDrawListener::registerSelf() {
    if (mView == nullptr) return;
    mObserver = mView->getViewTreeObserver();
    if (mObserver == nullptr) return;
    auto self = shared_from_this();
    pinnedListeners().push_back(self);   // the strong ref that survives add()'s return
    std::weak_ptr<OneShotPreDrawListener> w = self;
    mPreDraw = [w]()->bool{
        if (auto s = w.lock()) {
            s->remove();          // one-shot: unregister before running
            if (s->mCallback) s->mCallback();
        }
        return true;              // proceed with the draw
    };
    mAttach.onViewAttachedToWindow = [](View&) {};
    mAttach.onViewDetachedFromWindow = [w](View&){
        if (auto s = w.lock()) s->remove();   // view died first: never fire
    };
    mView->addOnAttachStateChangeListener(mAttach);
    mObserver->addOnPreDrawListener(mPreDraw);
    mRegistered = true;
}

void OneShotPreDrawListener::remove() {
    if (!mRegistered) return;
    mRegistered = false;
    if (mObserver) mObserver->removeOnPreDrawListener(mPreDraw);
    if (mView) mView->removeOnAttachStateChangeListener(mAttach);
    // Drop the pin — this may be the last strong ref (self-destruction from
    // inside the preDraw callback: remove() runs, then mCallback runs on
    // `this` which is still alive because the caller's w.lock() holds a ref
    // through the callback's duration).
    auto& pinned = pinnedListeners();
    auto self = shared_from_this();
    pinned.erase(std::remove(pinned.begin(), pinned.end(), self), pinned.end());
}

}//namespace cdroid
