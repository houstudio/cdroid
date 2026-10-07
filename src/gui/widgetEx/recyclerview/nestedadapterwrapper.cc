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
      mCachedItemCount(adapter.getItemCount()) {
    /* Phase-2 observer migration: the former WrapperObserver nested class
     * collapsed into a value observer wired here. The registration lives
     * exactly as long as the wrapper — dispose() unregisters while the
     * wrapped adapter is provably alive (the controller frees wrappers
     * before adapters). `adapter` inside the lambdas is the reference
     * member (ctor params are not captured), i.e. the same object. */
    mAdapterObserver.onChanged = [this]{
        mCachedItemCount = this->adapter.getItemCount();
        mCallback.onChanged(*this);
    };
    mAdapterObserver.onItemRangeChanged = [this](int positionStart, int itemCount){
        mCallback.onItemRangeChanged(*this, positionStart, itemCount, nullptr);
    };
    mAdapterObserver.onItemRangeChangedPayload =
            [this](int positionStart, int itemCount, void* payload){
        mCallback.onItemRangeChanged(*this, positionStart, itemCount, payload);
    };
    mAdapterObserver.onItemRangeInserted = [this](int positionStart, int itemCount){
        mCachedItemCount += itemCount;
        mCallback.onItemRangeInserted(*this, positionStart, itemCount);
        if (mCachedItemCount > 0
                && this->adapter.getStateRestorationPolicy()
                        == RecyclerView::Adapter::StateRestorationPolicy::PREVENT_WHEN_EMPTY) {
            mCallback.onStateRestorationPolicyChanged(*this);
        }
    };
    mAdapterObserver.onItemRangeRemoved = [this](int positionStart, int itemCount){
        mCachedItemCount -= itemCount;
        mCallback.onItemRangeRemoved(*this, positionStart, itemCount);
        if (mCachedItemCount < 1
                && this->adapter.getStateRestorationPolicy()
                        == RecyclerView::Adapter::StateRestorationPolicy::PREVENT_WHEN_EMPTY) {
            mCallback.onStateRestorationPolicyChanged(*this);
        }
    };
    mAdapterObserver.onItemRangeMoved =
            [this](int fromPosition, int toPosition, int itemCount){
        if (itemCount != 1) {
            throw std::logic_error("moving more than 1 item is not supported in RecyclerView");
        }
        mCallback.onItemRangeMoved(*this, fromPosition, toPosition);
    };
    mAdapterObserver.onStateRestorationPolicyChanged = [this]{
        mCallback.onStateRestorationPolicyChanged(*this);
    };
    adapter.registerAdapterDataObserver(mAdapterObserver);
}

NestedAdapterWrapper::~NestedAdapterWrapper() {
    dispose();
}

void NestedAdapterWrapper::dispose() {
    if (mDisposed) {
        return;
    }
    mDisposed = true;
    adapter.unregisterAdapterDataObserver(mAdapterObserver);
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

} /*endof namespace*/
