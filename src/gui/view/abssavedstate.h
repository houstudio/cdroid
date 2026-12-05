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
    /* AOSP onSaveInstanceState's fall-through (`return superState`) hands a
     * possibly-EMPTY_STATE super back to the caller, and AOSP's caller
     * owns the result (GC). The port's callers own the result too — so the
     * static sentinel must never escape as one. wrap() boxes a sentinel (or
     * null, AOSP's EMPTY_STATE default) into a fresh deletable shell whose
     * super is the sentinel (the dtor's guard skips freeing it); a live
     * superState passes through unchanged. View-domain fall-throughs use
     * this (TextView/AppBarLayout); the preference domain's fall-throughs
     * ride Bundle's borrowed semantics and stay as they are. */
    static AbsSavedState* wrap(Parcelable* superState) {
        return (superState == nullptr || superState == &EMPTY_STATE)
                ? new AbsSavedState(&EMPTY_STATE) : (AbsSavedState*)superState;
    }
    virtual ~AbsSavedState();
    Parcelable* getSuperState();
    virtual void writeToParcel(Parcel& dest, int flags);
};
}/*endof namespace*/
#endif
