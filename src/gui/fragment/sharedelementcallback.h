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
#ifndef __SHARED_ELEMENT_CALLBACK_H__
#define __SHARED_ELEMENT_CALLBACK_H__
#include <core/cdroidefs.h>
#include <string>
#include <vector>
#include <map>
#include <functional>

namespace cdroid{

class View;

// android.app.SharedElementCallback (android-36 :47), ported to the tree's
// listener convention (CallbackBase/EventSet value semantics): each callback
// is a std::function slot an app fills with a lambda — no subclassing to
// override one hook. Fragment Transitions use exactly three slots:
//   onSharedElementStart — immediately BEFORE the merged transition captures
//       its start state (synchronous, no layout in between; android-36 :87).
//   onSharedElementEnd — via a OneShotPreDrawListener on the container: next
//       frame after start capture, immediately before end capture (:118).
//   onMapSharedElements — at effect collection, on BOTH fragments (exiting
//       side with the exiting names, entering side with the entering names);
//       mutate names/sharedElements to remap (drop a view or re-key a name).
// The Activity-flight-only slots (onRejectSharedElements/onSharedElements-
// Arrived) keep their AOSP contracts as callable stubs; the in-process
// coordinator never fires them through this class.
struct CDROID_PUBLIC_API SharedElementCallback {
    // sharedElementSnapshots is always empty for Fragment transitions.
    std::function<void(std::vector<std::string>& sharedElementNames,
                       std::vector<View*>& sharedElements,
                       std::vector<View*>& sharedElementSnapshots)> onSharedElementStart;
    std::function<void(std::vector<std::string>& sharedElementNames,
                       std::vector<View*>& sharedElements,
                       std::vector<View*>& sharedElementSnapshots)> onSharedElementEnd;
    std::function<void(std::vector<std::string>& names,
                       std::map<std::string, View*>& sharedElements)> onMapSharedElements;
    // Activity-transition-only:
    std::function<void(std::vector<View*>& rejectedSharedElements)> onRejectSharedElements;
    std::function<void(std::vector<std::string>& sharedElementNames,
                       std::vector<View*>& sharedElements,
                       std::vector<View*>& sharedElementSnapshots,
                       const std::function<void()>& onAllElementsArrived)> onSharedElementsArrived;

    bool operator==(const SharedElementCallback& o) const {
        // target_type comparison: two default-constructed slots are equal.
        return onSharedElementStart.target_type() == o.onSharedElementStart.target_type()
            && onSharedElementEnd.target_type()   == o.onSharedElementEnd.target_type()
            && onMapSharedElements.target_type()  == o.onMapSharedElements.target_type();
    }
};

}//namespace cdroid
#endif/*__SHARED_ELEMENT_CALLBACK_H__*/
