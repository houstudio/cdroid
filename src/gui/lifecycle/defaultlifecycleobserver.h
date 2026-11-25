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
#ifndef __DEFAULTLIFECYCLEOBSERVER_H__
#define __DEFAULTLIFECYCLEOBSERVER_H__
#include <core/cdroidefs.h>
#include <functional>
#include <lifecycle/lifecycle.h>
#include <lifecycle/lifecycleeventobserver.h>
namespace cdroid{
namespace lifecycle{
/* androidx DefaultLifecycleObserver as per-event sugar over the single registration face:
 * fill in the callbacks you care about, build() an event observer and register THAT. Keep
 * the returned copy — it is the removal handle (copies compare equal by EventSet identity).
 * This replaces the old Lifecycling adapter resolution: the event decomposition happens
 * right here. */
class CDROID_PUBLIC_API DefaultLifecycleObserver{
public:
    std::function<void(LifecycleOwner*)> onCreate;
    std::function<void(LifecycleOwner*)> onStart;
    std::function<void(LifecycleOwner*)> onResume;
    std::function<void(LifecycleOwner*)> onPause;
    std::function<void(LifecycleOwner*)> onStop;
    std::function<void(LifecycleOwner*)> onDestroy;

    LifecycleEventObserver build() const {
        DefaultLifecycleObserver self = *this;   // by value: the closure outlives this scope
        LifecycleEventObserver observer;
        observer.onStateChanged = [self](LifecycleOwner& source, Lifecycle::Event event){
            switch(event){
                case Lifecycle::Event::ON_CREATE:  if(self.onCreate)  self.onCreate(&source);  break;
                case Lifecycle::Event::ON_START:   if(self.onStart)   self.onStart(&source);   break;
                case Lifecycle::Event::ON_RESUME:  if(self.onResume)  self.onResume(&source);  break;
                case Lifecycle::Event::ON_PAUSE:   if(self.onPause)   self.onPause(&source);   break;
                case Lifecycle::Event::ON_STOP:    if(self.onStop)    self.onStop(&source);    break;
                case Lifecycle::Event::ON_DESTROY: if(self.onDestroy) self.onDestroy(&source); break;
                case Lifecycle::Event::ON_ANY: break;   // never a real transition
            }
        };
        return observer;
    }
};
}//namespace lifecycle
}//namespace cdroid
#endif
