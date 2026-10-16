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
#include <view/abssavedstate.h>
#include <porting/cdlog.h>
#include <stdexcept>

namespace cdroid{
    AbsSavedState AbsSavedState::EMPTY_STATE;

    AbsSavedState::AbsSavedState() {
        mSuperState = nullptr;
    }

    AbsSavedState::AbsSavedState(Parcelable* superState) {
        // AOSP AbsSavedState.java:46-48 throws IllegalArgumentException.
        // Port idiom for IllegalArgumentException is std::invalid_argument.
        if (superState == nullptr) {
            LOGE("superState must not be null");
            throw std::invalid_argument("superState must not be null");
        }
        mSuperState = superState != &EMPTY_STATE ? superState : nullptr;
    }

    AbsSavedState::~AbsSavedState() {
        // The Parcel ctor may hold the static EMPTY_STATE sentinel — never
        // free that (or a null).
        if (mSuperState != nullptr && mSuperState != &EMPTY_STATE) {
            delete mSuperState;
        }
    }

    AbsSavedState::AbsSavedState(Parcel& source) {
        // AOSP: mSuperState = superState != null ? superState : EMPTY_STATE.
        Parcelable* superState = source.readParcelable();
        mSuperState = superState != nullptr ? superState : &EMPTY_STATE;
    }

    /*AbsSavedState(Parcel& source, ClassLoader loader) {
        Parcelable superState = source.readParcelable(loader);
        mSuperState = superState != null ? superState : EMPTY_STATE;
    }*/

    Parcelable* AbsSavedState::getSuperState() {
        return mSuperState;
    }
    void AbsSavedState::writeToParcel(Parcel& dest, int flags) {
        // AOSP AbsSavedState.java:75. Parcel::writeParcelable is write-marker
        // only here (null -> empty-string marker, no creator registry), so
        // both branches are observably no-ops on the current parcel surface.
        dest.writeParcelable(mSuperState, flags);
    }
}
