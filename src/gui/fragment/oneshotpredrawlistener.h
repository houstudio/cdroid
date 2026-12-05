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
#ifndef __ONESHOT_PREDRAW_LISTENER_H__
#define __ONESHOT_PREDRAW_LISTENER_H__
#include <core/cdroidefs.h>
#include <memory>
#include <functional>
#include <view/viewtreeobserver.h>
#include <view/view.h>

namespace cdroid{

// androidx.core.view.OneShotPreDrawListener: registers a preDraw callback on a
// view's ViewTreeObserver that fires ONCE on the next preDraw pass and removes
// itself; it also unpins when the view detaches first (androidx detaches via
// OnAttachStateChangeListener on the view). The shared-element transition uses
// it to land callbacks between the delayed transition's start- and end-state
// capture (androidx DefaultSpecialEffectsController :990-998, :1013-1026).
//
// Lifetime: shared_ptr self-management modeled on the transition MultiListener
// (weak self-capture in the lambdas; the listener list holds the last ref and
// detach unpins it).
class CDROID_PUBLIC_API OneShotPreDrawListener : public std::enable_shared_from_this<OneShotPreDrawListener> {
private:
    ViewTreeObserver::OnPreDrawListener mPreDraw;
    View::OnAttachStateChangeListener mAttach;
    View* mView;
    ViewTreeObserver* mObserver;
    std::function<void()> mCallback;
    bool mRegistered = false;

    OneShotPreDrawListener(View* view, const std::function<void()>& callback)
        : mView(view), mObserver(nullptr), mCallback(callback) {}
public:
    // androidx OneShotPreDrawListener.add(view, runnable). The returned
    // listener is self-owned (dies after firing / view detach); callers that
    // want early cancellation keep the shared_ptr and call remove().
    static std::shared_ptr<OneShotPreDrawListener> add(View* view, const std::function<void()>& callback) {
        auto listener = std::shared_ptr<OneShotPreDrawListener>(new OneShotPreDrawListener(view, callback));
        listener->registerSelf();
        return listener;
    }

    void remove();
private:
    void registerSelf();
};

}//namespace cdroid
#endif/*__ONESHOT_PREDRAW_LISTENER_H__*/
