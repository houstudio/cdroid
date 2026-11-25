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
#ifndef __LIFECYCLEEVENTOBSERVER_H__
#define __LIFECYCLEEVENTOBSERVER_H__
#include <core/cdroidefs.h>
#include <functional>
#include <lifecycle/lifecycle.h>
#include <core/callbackbase.h>
namespace cdroid{
namespace lifecycle{
/* Value-semantic lifecycle observer — the port's EventSet idiom (the same migration as the
 * DataSetObserver / AdapterDataObserver families): EventSet gives copies a shared, comparable
 * identity, so a stored copy removes its source while the callback stays a plain
 * std::function; no observer OBJECT is ever new'd or deleted. The former androidx virtual
 * interface survives as this function member. DefaultLifecycleObserver is a per-event sugar
 * that builds one. */
class CDROID_PUBLIC_API LifecycleEventObserver : public EventSet{
public:
    // androidx onStateChanged(source: LifecycleOwner, event): source is @NonNull (the
    // registry's owner) — the repo's @NonNull -> T& rule makes it a reference.
    std::function<void(LifecycleOwner& source, Lifecycle::Event event)> onStateChanged;
    /* "Has a callback" — the registered sentinel. */
    explicit operator bool() const { return static_cast<bool>(onStateChanged); }
};
}//namespace lifecycle
}//namespace cdroid
#endif
