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
#ifndef __ABS_SAVED_STATE_H__
#define __ABS_SAVED_STATE_H__
#include <core/cdroidefs.h>
#include <core/parcelable.h>
#include <core/parcel.h>
namespace cdroid{
class CDROID_PUBLIC_API AbsSavedState:public Parcelable {
public:
    static AbsSavedState EMPTY_STATE;
private:
    Parcelable* mSuperState;
    AbsSavedState();
protected:
    /* CONTRACT: superState must be HEAP-ALLOCATED and exclusively owned by
     * this wrapper (the dtor frees the whole chain), the EMPTY_STATE
     * sentinel, or null (normalized from EMPTY). A stack or shared super is
     * UB — runtime detection is not cheap, the contract plus the test face
     * guard it (review d5 W3-3). */
    AbsSavedState(Parcelable* superState);
    AbsSavedState(Parcel& source);
public:
    /* AOSP GC reclaims the super chain with the wrapper. The port's dtor
     * frees mSuperState unless it is the static EMPTY_STATE — before this,
     * every onSaveInstanceState chain leaked its supers (80B per save,
     * widget-wide; no caller anywhere deletes a super manually, verified
     * by sweep). */
    ~AbsSavedState();
    Parcelable* getSuperState();
    virtual void writeToParcel(Parcel& dest, int flags);
};
}/*endof namespace*/
#endif
