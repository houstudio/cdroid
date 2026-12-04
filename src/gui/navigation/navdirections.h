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
#ifndef __NAV_DIRECTIONS_H__
#define __NAV_DIRECTIONS_H__
#include <core/cdroidefs.h>
#include <core/bundle.h>
namespace cdroid{
class CDROID_PUBLIC_API NavDirections {
public:
    /**
     * Returns a action id to navigate with.
     *
     * @return id of an action
     */
    virtual int getActionId()=0;

    /**
     * Returns arguments to pass to the destination
     */
    virtual Bundle* getArguments()=0;
};

// androidx ActionOnlyNavDirections.android.kt:28-29 — the directions object carrying just an
// action id (the safe-args entry point's simplest form; arguments stay null/empty).
class CDROID_PUBLIC_API ActionOnlyNavDirections : public NavDirections {
public:
    explicit ActionOnlyNavDirections(int actionId) : mActionId(actionId) {}
    int getActionId() override { return mActionId; }
    Bundle* getArguments() override { return nullptr; }
private:
    int mActionId;
};
}
#endif/*__NAV_DIRECTIONS_H__*/
