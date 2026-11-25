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
#ifndef __STABLE_ID_STORAGE_H__
#define __STABLE_ID_STORAGE_H__
#include <core/cdroidefs.h>

#include <core/sparsearray.h>
#include <widgetEx/recyclerview/recyclerview.h>

namespace cdroid {

/**
 * Port of androidx.recyclerview.widget.StableIdStorage: known how to provide
 * stable ids for nested adapters when ConcatAdapter is configured to have
 * stable ids (see ConcatAdapter.Config.StableIdMode).
 */
class CDROID_PUBLIC_API StableIdStorage {
public:
    /** Provided by the storage to a NestedAdapterWrapper. */
    class CDROID_PUBLIC_API StableIdLookup {
    public:
        virtual ~StableIdLookup() = default;
        virtual long localToGlobal(long localId) = 0;
    };

    virtual ~StableIdStorage() = default;
    /**
     * Returns a NEW lookup whose ownership transfers to the caller (the
     * NestedAdapterWrapper keeps and frees it). Upstream reuses one instance
     * for the no-id/shared modes and lets GC absorb lifetimes; uniform heap
     * ownership is the no-GC translation.
     */
    virtual StableIdLookup* createStableIdLookup() = 0;
};

/** Stable id storage when ConcatAdapter is configured to have no stable ids. */
class CDROID_PUBLIC_API NoStableIdStorage : public StableIdStorage {
private:
    class CDROID_PUBLIC_API NoIdLookup : public StableIdLookup {
    public:
        long localToGlobal(long /*localId*/) override {
            return RecyclerView::NO_ID;
        }
    };
public:
    StableIdLookup* createStableIdLookup() override {
        return new NoIdLookup();
    }
};

/**
 * A StableIdStorage implementation where wrapped adapters share their stable
 * ids with each other.
 */
class CDROID_PUBLIC_API SharedPoolStableIdStorage : public StableIdStorage {
private:
    class CDROID_PUBLIC_API SameIdLookup : public StableIdLookup {
    public:
        long localToGlobal(long localId) override {
            return localId;
        }
    };
public:
    StableIdLookup* createStableIdLookup() override {
        return new SameIdLookup();
    }
};

/**
 * A StableIdStorage implementation where each wrapper adapter gets their own
 * id storage.
 */
class CDROID_PUBLIC_API IsolatedStableIdStorage : public StableIdStorage {
private:
    long mNextStableId = 0;

    long obtainId() {
        return mNextStableId++;
    }

    class CDROID_PUBLIC_API WrapperStableIdLookup : public StableIdLookup {
    private:
        IsolatedStableIdStorage& mStorage;
        LongSparseArray<int64_t> mLocalToGlobalLookup;
    public:
        explicit WrapperStableIdLookup(IsolatedStableIdStorage& storage)
            : mStorage(storage) {
        }
        long localToGlobal(long localId) override {
            int index = mLocalToGlobalLookup.indexOfKey(localId);
            if (index < 0) {
                const int64_t globalId = mStorage.obtainId();
                mLocalToGlobalLookup.put(localId, globalId);
                return globalId;
            }
            return mLocalToGlobalLookup.valueAt(index);
        }
    };
public:
    StableIdLookup* createStableIdLookup() override {
        return new WrapperStableIdLookup(*this);
    }
};

} /*endof namespace*/
#endif /*__STABLE_ID_STORAGE_H__*/
