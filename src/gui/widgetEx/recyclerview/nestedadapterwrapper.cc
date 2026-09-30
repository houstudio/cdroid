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
#include <widgetEx/recyclerview/nestedadapterwrapper.h>

namespace cdroid {

NestedAdapterWrapper::NestedAdapterWrapper(RecyclerView::Adapter& adapter, Callback& callback,
        ViewTypeStorage& viewTypeStorage, StableIdStorage::StableIdLookup* stableIdLookup)
    : adapter(adapter),
      mViewTypeLookup(viewTypeStorage.createViewTypeWrapper(*this)),
      mStableIdLookup(stableIdLookup),
      mCallback(callback),
      mCachedItemCount(adapter.getItemCount()),
      mAdapterObserver(*this) {
    adapter.registerAdapterDataObserver(&mAdapterObserver);
}

NestedAdapterWrapper::~NestedAdapterWrapper() {
    dispose();
}

void NestedAdapterWrapper::dispose() {
    if (mDisposed) {
        return;
    }
    mDisposed = true;
    adapter.unregisterAdapterDataObserver(&mAdapterObserver);
    mViewTypeLookup->dispose();
    delete mViewTypeLookup;
    delete mStableIdLookup;
}

int NestedAdapterWrapper::getItemViewType(int localPosition) {
    return mViewTypeLookup->localToGlobal(adapter.getItemViewType(localPosition));
}

RecyclerView::ViewHolder* NestedAdapterWrapper::onCreateViewHolder(
        ViewGroup* parent, int globalViewType) {
    const int localType = mViewTypeLookup->globalToLocal(globalViewType);
    return adapter.onCreateViewHolder(parent, localType);
}

void NestedAdapterWrapper::onBindViewHolder(
        RecyclerView::ViewHolder& viewHolder, int localPosition) {
    adapter.bindViewHolder(viewHolder, localPosition);
}

long NestedAdapterWrapper::getItemId(int localPosition) {
    const long localItemId = adapter.getItemId(localPosition);
    return mStableIdLookup->localToGlobal(localItemId);
}

//////////////////////////////////// WrapperObserver ////////////////////////////////////

void NestedAdapterWrapper::WrapperObserver::onChanged() {
    mOwner.mCachedItemCount = mOwner.adapter.getItemCount();
    mOwner.mCallback.onChanged(mOwner);
}

void NestedAdapterWrapper::WrapperObserver::onItemRangeChanged(
        int positionStart, int itemCount) {
    mOwner.mCallback.onItemRangeChanged(
            mOwner,
            positionStart,
            itemCount,
            nullptr
    );
}

void NestedAdapterWrapper::WrapperObserver::onItemRangeChanged(
        int positionStart, int itemCount, void* payload) {
    mOwner.mCallback.onItemRangeChanged(
            mOwner,
            positionStart,
            itemCount,
            payload
    );
}

void NestedAdapterWrapper::WrapperObserver::onItemRangeInserted(
        int positionStart, int itemCount) {
    mOwner.mCachedItemCount += itemCount;
    mOwner.mCallback.onItemRangeInserted(
            mOwner,
            positionStart,
            itemCount);
    if (mOwner.mCachedItemCount > 0
            && mOwner.adapter.getStateRestorationPolicy()
                    == RecyclerView::Adapter::StateRestorationPolicy::PREVENT_WHEN_EMPTY) {
        mOwner.mCallback.onStateRestorationPolicyChanged(mOwner);
    }
}

void NestedAdapterWrapper::WrapperObserver::onItemRangeRemoved(
        int positionStart, int itemCount) {
    mOwner.mCachedItemCount -= itemCount;
    mOwner.mCallback.onItemRangeRemoved(
            mOwner,
            positionStart,
            itemCount
    );
    if (mOwner.mCachedItemCount < 1
            && mOwner.adapter.getStateRestorationPolicy()
                    == RecyclerView::Adapter::StateRestorationPolicy::PREVENT_WHEN_EMPTY) {
        mOwner.mCallback.onStateRestorationPolicyChanged(mOwner);
    }
}

void NestedAdapterWrapper::WrapperObserver::onItemRangeMoved(
        int fromPosition, int toPosition, int itemCount) {
    if (itemCount != 1) {
        throw std::logic_error("moving more than 1 item is not supported in RecyclerView");
    }
    mOwner.mCallback.onItemRangeMoved(
            mOwner,
            fromPosition,
            toPosition
    );
}

void NestedAdapterWrapper::WrapperObserver::onStateRestorationPolicyChanged() {
    mOwner.mCallback.onStateRestorationPolicyChanged(
            mOwner
    );
}

} /*endof namespace*/
