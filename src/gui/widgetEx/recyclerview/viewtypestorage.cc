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
#include <widgetEx/recyclerview/viewtypestorage.h>
#include <widgetEx/recyclerview/nestedadapterwrapper.h>

#include <algorithm>

namespace cdroid {

//////////////////////////////////// SharedIdRangeViewTypeStorage ////////////////////////////////////

NestedAdapterWrapper& SharedIdRangeViewTypeStorage::getWrapperForGlobalType(int globalViewType) {
    const int index = mGlobalTypeToWrapper.indexOfKey(globalViewType);
    if (index < 0) {
        FATAL("Cannot find the wrapper for global view type %d", globalViewType);
    }
    // SparseArray::valueAt returns by value - copy out for the read
    const std::vector<NestedAdapterWrapper*> nestedAdapterWrappers =
            mGlobalTypeToWrapper.valueAt(index);
    if (nestedAdapterWrappers.empty()) {
        FATAL("Cannot find the wrapper for global view type %d", globalViewType);
    }
    // just return the first one since they are shared
    return *nestedAdapterWrappers.front();
}

ViewTypeStorage::ViewTypeLookup* SharedIdRangeViewTypeStorage::createViewTypeWrapper(
        NestedAdapterWrapper& wrapper) {
    return new WrapperViewTypeLookup(*this, wrapper);
}

void SharedIdRangeViewTypeStorage::removeWrapper(NestedAdapterWrapper& wrapper) {
    for (int i = mGlobalTypeToWrapper.size() - 1; i >= 0; i--) {
        // SparseArray::valueAt returns by value - copy, mutate, put back
        std::vector<NestedAdapterWrapper*> wrappers = mGlobalTypeToWrapper.valueAt(i);
        auto it = std::find(wrappers.begin(), wrappers.end(), &wrapper);
        if (it != wrappers.end()) {
            wrappers.erase(it);
            if (wrappers.empty()) {
                mGlobalTypeToWrapper.removeAt(i);
            } else {
                mGlobalTypeToWrapper.put(mGlobalTypeToWrapper.keyAt(i), wrappers);
            }
        }
    }
}

int SharedIdRangeViewTypeStorage::WrapperViewTypeLookup::localToGlobal(int localType) {
    // register it first
    int index = mStorage.mGlobalTypeToWrapper.indexOfKey(localType);
    if (index < 0) {
        mStorage.mGlobalTypeToWrapper.put(localType, std::vector<NestedAdapterWrapper*>());
        index = mStorage.mGlobalTypeToWrapper.indexOfKey(localType);
    }
    std::vector<NestedAdapterWrapper*> wrappers = mStorage.mGlobalTypeToWrapper.valueAt(index);
    if (std::find(wrappers.begin(), wrappers.end(), &mWrapper) == wrappers.end()) {
        wrappers.push_back(&mWrapper);
        mStorage.mGlobalTypeToWrapper.put(localType, wrappers);
    }
    return localType;
}

void SharedIdRangeViewTypeStorage::WrapperViewTypeLookup::dispose() {
    mStorage.removeWrapper(mWrapper);
}

//////////////////////////////////// IsolatedViewTypeStorage ////////////////////////////////////

NestedAdapterWrapper& IsolatedViewTypeStorage::getWrapperForGlobalType(int globalViewType) {
    const int index = mGlobalTypeToWrapper.indexOfKey(globalViewType);
    if (index < 0) {
        FATAL("Cannot find the wrapper for global view type %d", globalViewType);
    }
    return *mGlobalTypeToWrapper.valueAt(index);
}

ViewTypeStorage::ViewTypeLookup* IsolatedViewTypeStorage::createViewTypeWrapper(
        NestedAdapterWrapper& wrapper) {
    return new WrapperViewTypeLookup(*this, wrapper);
}

void IsolatedViewTypeStorage::removeWrapper(NestedAdapterWrapper& wrapper) {
    for (int i = mGlobalTypeToWrapper.size() - 1; i >= 0; i--) {
        NestedAdapterWrapper* existingWrapper = mGlobalTypeToWrapper.valueAt(i);
        if (existingWrapper == &wrapper) {
            mGlobalTypeToWrapper.removeAt(i);
        }
    }
}

int IsolatedViewTypeStorage::WrapperViewTypeLookup::localToGlobal(int localType) {
    const int index = mLocalToGlobalMapping.indexOfKey(localType);
    if (index > -1) {
        return mLocalToGlobalMapping.valueAt(index);
    }
    // get a new key.
    const int globalType = mStorage.obtainViewType(mWrapper);
    mLocalToGlobalMapping.put(localType, globalType);
    mGlobalToLocalMapping.put(globalType, localType);
    return globalType;
}

int IsolatedViewTypeStorage::WrapperViewTypeLookup::globalToLocal(int globalType) {
    const int index = mGlobalToLocalMapping.indexOfKey(globalType);
    if (index < 0) {
        FATAL("requested global type %d does not belong to the adapter", globalType);
    }
    return mGlobalToLocalMapping.valueAt(index);
}

void IsolatedViewTypeStorage::WrapperViewTypeLookup::dispose() {
    mStorage.removeWrapper(mWrapper);
}

} /*endof namespace*/
