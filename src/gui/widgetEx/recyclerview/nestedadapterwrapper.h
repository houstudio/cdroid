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
#ifndef __NESTED_ADAPTER_WRAPPER_H__
#define __NESTED_ADAPTER_WRAPPER_H__
#include <core/cdroidefs.h>

#include <widgetEx/recyclerview/recyclerview.h>
#include <widgetEx/recyclerview/viewtypestorage.h>
#include <widgetEx/recyclerview/stableidstorage.h>

namespace cdroid {

/**
 * Port of androidx.recyclerview.widget.NestedAdapterWrapper: wraps an adapter
 * that is added to a ConcatAdapter, translating its local notifications to
 * the controller's callbacks and mapping view types / stable ids.
 */
class CDROID_PUBLIC_API NestedAdapterWrapper {
public:
    /** Implemented by the ConcatAdapterController. */
    class CDROID_PUBLIC_API Callback {
    public:
        virtual ~Callback() = default;
        virtual void onChanged(NestedAdapterWrapper& wrapper) = 0;
        virtual void onItemRangeChanged(NestedAdapterWrapper& nestedAdapterWrapper,
                int positionStart, int itemCount) = 0;
        virtual void onItemRangeChanged(NestedAdapterWrapper& nestedAdapterWrapper,
                int positionStart, int itemCount, void* payload) = 0;
        virtual void onItemRangeInserted(NestedAdapterWrapper& nestedAdapterWrapper,
                int positionStart, int itemCount) = 0;
        virtual void onItemRangeRemoved(NestedAdapterWrapper& nestedAdapterWrapper,
                int positionStart, int itemCount) = 0;
        virtual void onItemRangeMoved(NestedAdapterWrapper& nestedAdapterWrapper,
                int fromPosition, int toPosition) = 0;
        virtual void onStateRestorationPolicyChanged(NestedAdapterWrapper& nestedAdapterWrapper) = 0;
    };

    RecyclerView::Adapter& adapter;
private:
    ViewTypeStorage::ViewTypeLookup* mViewTypeLookup;
    StableIdStorage::StableIdLookup* mStableIdLookup;
    Callback& mCallback;
    // we cache this value so that we can know the previous size when change happens
    // this is also important as getting real size while an adapter is dispatching possibly a
    // a chain of events might create inconsistencies (as it happens in DiffUtil).
    // Instead, we always calculate this value based on notify events.
    int mCachedItemCount;
    bool mDisposed = false;

    /* Value-semantic observer on the wrapped adapter (the former
     * WrapperObserver nested class, collapsed — phase-2 observer migration):
     * every callback forwards into mCallback, keeping the cached-count and
     * PREVENT_WHEN_EMPTY bookkeeping. Registered in the ctor, unregistered in
     * dispose() while the wrapped adapter is provably alive. */
    RecyclerView::AdapterDataObserver mAdapterObserver;
public:
    NestedAdapterWrapper(RecyclerView::Adapter& adapter, Callback& callback,
            ViewTypeStorage& viewTypeStorage, StableIdStorage::StableIdLookup* stableIdLookup);
    ~NestedAdapterWrapper();

    void dispose();

    int getCachedItemCount() const {
        return mCachedItemCount;
    }

    int getItemViewType(int localPosition);

    RecyclerView::ViewHolder* onCreateViewHolder(ViewGroup* parent, int globalViewType);

    void onBindViewHolder(RecyclerView::ViewHolder& viewHolder, int localPosition);

    long getItemId(int localPosition);
};

} /*endof namespace*/
#endif /*__NESTED_ADAPTER_WRAPPER_H__*/
