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
#ifndef __VIEW_TYPE_STORAGE_H__
#define __VIEW_TYPE_STORAGE_H__
#include <core/cdroidefs.h>

#include <vector>
#include <core/sparsearray.h>

namespace cdroid {

class NestedAdapterWrapper;

/**
 * Port of androidx.recyclerview.widget.ViewTypeStorage: known how to provide
 * view type isolation / sharing between the adapters inside a ConcatAdapter
 * (see ConcatAdapter.Config.isolateViewTypes).
 */
class CDROID_PUBLIC_API ViewTypeStorage {
public:
    /** Provides the view type mapping for one NestedAdapterWrapper. */
    class CDROID_PUBLIC_API ViewTypeLookup {
    public:
        virtual ~ViewTypeLookup() = default;
        virtual int localToGlobal(int localType) = 0;
        virtual int globalToLocal(int globalType) = 0;
        virtual void dispose() = 0;
    };

    virtual ~ViewTypeStorage() = default;
    /**
     * Returns a NEW lookup whose ownership transfers to the caller (the
     * NestedAdapterWrapper keeps and frees it after calling dispose()).
     */
    virtual ViewTypeLookup* createViewTypeWrapper(NestedAdapterWrapper& wrapper) = 0;
    virtual NestedAdapterWrapper& getWrapperForGlobalType(int globalViewType) = 0;
};

/**
 * A ViewTypeStorage implementation that returns the same view type for all
 * nested adapters (ConcatAdapter.Config.isolateViewTypes = false).
 */
class CDROID_PUBLIC_API SharedIdRangeViewTypeStorage : public ViewTypeStorage {
private:
    // we keep a list of nested wrappers here even though we only need 1 to create because
    // they might be removed.
    SparseArray<std::vector<NestedAdapterWrapper*>> mGlobalTypeToWrapper;

    void removeWrapper(NestedAdapterWrapper& wrapper);

    class CDROID_PUBLIC_API WrapperViewTypeLookup : public ViewTypeLookup {
    private:
        SharedIdRangeViewTypeStorage& mStorage;
        NestedAdapterWrapper& mWrapper;
    public:
        WrapperViewTypeLookup(SharedIdRangeViewTypeStorage& storage, NestedAdapterWrapper& wrapper)
            : mStorage(storage), mWrapper(wrapper) {
        }
        int localToGlobal(int localType) override;
        int globalToLocal(int globalType) override {
            return globalType;
        }
        void dispose() override;
    };
public:
    NestedAdapterWrapper& getWrapperForGlobalType(int globalViewType) override;
    ViewTypeLookup* createViewTypeWrapper(NestedAdapterWrapper& wrapper) override;
};

/**
 * A ViewTypeStorage implementation that assigns a segregated view type range
 * per nested adapter (ConcatAdapter.Config.isolateViewTypes = true).
 */
class CDROID_PUBLIC_API IsolatedViewTypeStorage : public ViewTypeStorage {
private:
    SparseArray<NestedAdapterWrapper*> mGlobalTypeToWrapper;
    int mNextViewType = 0;

    int obtainViewType(NestedAdapterWrapper& wrapper) {
        const int nextId = mNextViewType++;
        mGlobalTypeToWrapper.put(nextId, &wrapper);
        return nextId;
    }

    void removeWrapper(NestedAdapterWrapper& wrapper);

    class CDROID_PUBLIC_API WrapperViewTypeLookup : public ViewTypeLookup {
    private:
        IsolatedViewTypeStorage& mStorage;
        NestedAdapterWrapper& mWrapper;
        SparseIntArray mLocalToGlobalMapping;
        SparseIntArray mGlobalToLocalMapping;
    public:
        WrapperViewTypeLookup(IsolatedViewTypeStorage& storage, NestedAdapterWrapper& wrapper)
            : mStorage(storage), mWrapper(wrapper) {
        }
        int localToGlobal(int localType) override;
        int globalToLocal(int globalType) override;
        void dispose() override;
    };
public:
    NestedAdapterWrapper& getWrapperForGlobalType(int globalViewType) override;
    ViewTypeLookup* createViewTypeWrapper(NestedAdapterWrapper& wrapper) override;
};

} /*endof namespace*/
#endif /*__VIEW_TYPE_STORAGE_H__*/
