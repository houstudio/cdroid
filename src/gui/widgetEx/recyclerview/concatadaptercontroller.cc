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
#include <widgetEx/recyclerview/concatadaptercontroller.h>
#include <widgetEx/recyclerview/concatadapter.h>

#include <stdexcept>

namespace cdroid {

ConcatAdapterController::ConcatAdapterController(
        ConcatAdapter& concatAdapter, ConcatAdapter::Config config)
    : mConcatAdapter(concatAdapter), mStableIdMode(config.stableIdMode) {
    // setup view type handling
    if (config.isolateViewTypes) {
        mViewTypeStorage = new IsolatedViewTypeStorage();
    } else {
        mViewTypeStorage = new SharedIdRangeViewTypeStorage();
    }
    // setup stable id handling
    if (config.stableIdMode == ConcatAdapter::Config::NO_STABLE_IDS) {
        mStableIdStorage = new NoStableIdStorage();
    } else if (config.stableIdMode == ConcatAdapter::Config::ISOLATED_STABLE_IDS) {
        mStableIdStorage = new IsolatedStableIdStorage();
    } else if (config.stableIdMode == ConcatAdapter::Config::SHARED_STABLE_IDS) {
        mStableIdStorage = new SharedPoolStableIdStorage();
    } else {
        throw std::invalid_argument("unknown stable id mode");
    }
    mReusableHolder = new WrapperAndLocalPosition();
}

ConcatAdapterController::~ConcatAdapterController() {
    // Upstream leans on GC; the wrappers and their lookups are ours to free.
    for (NestedAdapterWrapper* wrapper : mWrappers) {
        delete wrapper;
    }
    mWrappers.clear();
    delete mViewTypeStorage;
    delete mStableIdStorage;
    delete mReusableHolder;
}

NestedAdapterWrapper* ConcatAdapterController::findWrapperFor(RecyclerView::Adapter& adapter) {
    const int index = indexOfWrapper(adapter);
    if (index == -1) {
        return nullptr;
    }
    return mWrappers.at(index);
}

int ConcatAdapterController::indexOfWrapper(RecyclerView::Adapter& adapter) {
    const int limit = (int)mWrappers.size();
    for (int i = 0; i < limit; i++) {
        if (&mWrappers.at(i)->adapter == &adapter) {
            return i;
        }
    }
    return -1;
}

bool ConcatAdapterController::addAdapter(RecyclerView::Adapter& adapter) {
    return addAdapter((int)mWrappers.size(), adapter);
}

bool ConcatAdapterController::addAdapter(int index, RecyclerView::Adapter& adapter) {
    if (index < 0 || index > (int)mWrappers.size()) {
        throw std::out_of_range("Index must be between 0 and "
                + std::to_string(mWrappers.size()) + ". Given:" + std::to_string(index));
    }
    if (hasStableIds()) {
        if (!adapter.hasStableIds()) {
            throw std::invalid_argument(
                    "All sub adapters must have stable ids when stable id mode "
                    "is ISOLATED_STABLE_IDS or SHARED_STABLE_IDS");
        }
    } else {
        if (adapter.hasStableIds()) {
            LOGW("%s: Stable ids in the adapter will be ignored as the"
                    " ConcatAdapter is configured not to have stable ids", ConcatAdapter::TAG);
        }
    }
    NestedAdapterWrapper* existing = findWrapperFor(adapter);
    if (existing != nullptr) {
        return false;
    }
    NestedAdapterWrapper* wrapper = new NestedAdapterWrapper(adapter, *this, *mViewTypeStorage,
            mStableIdStorage->createStableIdLookup());
    mWrappers.insert(mWrappers.begin() + index, wrapper);
    // notify attach for all recyclerview
    for (RecyclerView* recyclerView : mAttachedRecyclerViews) {
        if (recyclerView != nullptr) {
            adapter.onAttachedToRecyclerView(*recyclerView);
        }
    }
    // new items, notify add for them
    if (wrapper->getCachedItemCount() > 0) {
        mConcatAdapter.notifyItemRangeInserted(
                countItemsBefore(*wrapper),
                wrapper->getCachedItemCount()
        );
    }
    // reset state restoration strategy
    calculateAndUpdateStateRestorationPolicy();
    return true;
}

bool ConcatAdapterController::removeAdapter(RecyclerView::Adapter& adapter) {
    const int index = indexOfWrapper(adapter);
    if (index == -1) {
        return false;
    }
    NestedAdapterWrapper* wrapper = mWrappers.at(index);
    const int offset = countItemsBefore(*wrapper);
    mWrappers.erase(mWrappers.begin() + index);
    mConcatAdapter.notifyItemRangeRemoved(offset, wrapper->getCachedItemCount());
    // notify detach for all recyclerviews
    for (RecyclerView* recyclerView : mAttachedRecyclerViews) {
        if (recyclerView != nullptr) {
            adapter.onDetachedFromRecyclerView(*recyclerView);
        }
    }
    delete wrapper;
    calculateAndUpdateStateRestorationPolicy();
    return true;
}

int ConcatAdapterController::countItemsBefore(NestedAdapterWrapper& wrapper) {
    int count = 0;
    for (NestedAdapterWrapper* item : mWrappers) {
        if (item != &wrapper) {
            count += item->getCachedItemCount();
        } else {
            break;
        }
    }
    return count;
}

long ConcatAdapterController::getItemId(int globalPosition) {
    WrapperAndLocalPosition* wrapperAndPos = findWrapperAndLocalPosition(globalPosition);
    const long globalItemId = wrapperAndPos->mWrapper->getItemId(wrapperAndPos->mLocalPosition);
    releaseWrapperAndLocalPosition(wrapperAndPos);
    return globalItemId;
}

void ConcatAdapterController::onChanged(NestedAdapterWrapper& /*wrapper*/) {
    // TODO should we notify more cleverly, maybe in v2
    mConcatAdapter.notifyDataSetChanged();
    calculateAndUpdateStateRestorationPolicy();
}

void ConcatAdapterController::onItemRangeChanged(
        NestedAdapterWrapper& nestedAdapterWrapper, int positionStart, int itemCount) {
    const int offset = countItemsBefore(nestedAdapterWrapper);
    mConcatAdapter.notifyItemRangeChanged(
            positionStart + offset,
            itemCount
    );
}

void ConcatAdapterController::onItemRangeChanged(
        NestedAdapterWrapper& nestedAdapterWrapper, int positionStart, int itemCount,
        void* payload) {
    const int offset = countItemsBefore(nestedAdapterWrapper);
    mConcatAdapter.notifyItemRangeChanged(
            positionStart + offset,
            itemCount,
            payload
    );
}

void ConcatAdapterController::onItemRangeInserted(
        NestedAdapterWrapper& nestedAdapterWrapper, int positionStart, int itemCount) {
    const int offset = countItemsBefore(nestedAdapterWrapper);
    mConcatAdapter.notifyItemRangeInserted(
            positionStart + offset,
            itemCount
    );
}

void ConcatAdapterController::onItemRangeRemoved(
        NestedAdapterWrapper& nestedAdapterWrapper, int positionStart, int itemCount) {
    const int offset = countItemsBefore(nestedAdapterWrapper);
    mConcatAdapter.notifyItemRangeRemoved(
            positionStart + offset,
            itemCount
    );
}

void ConcatAdapterController::onItemRangeMoved(
        NestedAdapterWrapper& nestedAdapterWrapper, int fromPosition, int toPosition) {
    const int offset = countItemsBefore(nestedAdapterWrapper);
    mConcatAdapter.notifyItemMoved(
            fromPosition + offset,
            toPosition + offset
    );
}

void ConcatAdapterController::onStateRestorationPolicyChanged(
        NestedAdapterWrapper& /*nestedAdapterWrapper*/) {
    calculateAndUpdateStateRestorationPolicy();
}

void ConcatAdapterController::calculateAndUpdateStateRestorationPolicy() {
    const RecyclerView::Adapter::StateRestorationPolicy newPolicy = computeStateRestorationPolicy();
    if (newPolicy != mConcatAdapter.getStateRestorationPolicy()) {
        mConcatAdapter.internalSetStateRestorationPolicy(newPolicy);
    }
}

RecyclerView::Adapter::StateRestorationPolicy ConcatAdapterController::computeStateRestorationPolicy() {
    using StateRestorationPolicy = RecyclerView::Adapter::StateRestorationPolicy;
    for (NestedAdapterWrapper* wrapper : mWrappers) {
        const StateRestorationPolicy strategy = wrapper->adapter.getStateRestorationPolicy();
        if (strategy == StateRestorationPolicy::PREVENT) {
            // one adapter can block all
            return StateRestorationPolicy::PREVENT;
        } else if (strategy == StateRestorationPolicy::PREVENT_WHEN_EMPTY
                && wrapper->getCachedItemCount() == 0) {
            // an adapter wants to allow w/ size but we need to make sure there is no prevent
            return StateRestorationPolicy::PREVENT;
        }
    }
    return StateRestorationPolicy::ALLOW;
}

int ConcatAdapterController::getTotalCount() {
    // should we cache this as well ?
    int total = 0;
    for (NestedAdapterWrapper* wrapper : mWrappers) {
        total += wrapper->getCachedItemCount();
    }
    return total;
}

int ConcatAdapterController::getItemViewType(int globalPosition) {
    WrapperAndLocalPosition* wrapperAndPos = findWrapperAndLocalPosition(globalPosition);
    const int itemViewType =
            wrapperAndPos->mWrapper->getItemViewType(wrapperAndPos->mLocalPosition);
    releaseWrapperAndLocalPosition(wrapperAndPos);
    return itemViewType;
}

RecyclerView::ViewHolder* ConcatAdapterController::onCreateViewHolder(
        ViewGroup* parent, int globalViewType) {
    NestedAdapterWrapper& wrapper = mViewTypeStorage->getWrapperForGlobalType(globalViewType);
    return wrapper.onCreateViewHolder(parent, globalViewType);
}

std::pair<RecyclerView::Adapter*, int> ConcatAdapterController::getWrappedAdapterAndPosition(
        int globalPosition) {
    WrapperAndLocalPosition* wrapper = findWrapperAndLocalPosition(globalPosition);
    std::pair<RecyclerView::Adapter*, int> pair(&wrapper->mWrapper->adapter,
            wrapper->mLocalPosition);
    releaseWrapperAndLocalPosition(wrapper);
    return pair;
}

WrapperAndLocalPosition* ConcatAdapterController::findWrapperAndLocalPosition(
        int globalPosition) {
    WrapperAndLocalPosition* result;
    if (mReusableHolder->mInUse) {
        result = new WrapperAndLocalPosition();
    } else {
        mReusableHolder->mInUse = true;
        result = mReusableHolder;
    }
    int localPosition = globalPosition;
    for (NestedAdapterWrapper* wrapper : mWrappers) {
        if (wrapper->getCachedItemCount() > localPosition) {
            result->mWrapper = wrapper;
            result->mLocalPosition = localPosition;
            break;
        }
        localPosition -= wrapper->getCachedItemCount();
    }
    if (result->mWrapper == nullptr) {
        throw std::invalid_argument("Cannot find wrapper for " + std::to_string(globalPosition));
    }
    return result;
}

void ConcatAdapterController::releaseWrapperAndLocalPosition(
        WrapperAndLocalPosition* wrapperAndLocalPosition) {
    wrapperAndLocalPosition->mInUse = false;
    wrapperAndLocalPosition->mWrapper = nullptr;
    wrapperAndLocalPosition->mLocalPosition = -1;
    if (wrapperAndLocalPosition != mReusableHolder) {
        delete wrapperAndLocalPosition;
    }
}

void ConcatAdapterController::onBindViewHolder(
        RecyclerView::ViewHolder& holder, int globalPosition) {
    WrapperAndLocalPosition* wrapperAndPos = findWrapperAndLocalPosition(globalPosition);
    mBinderLookup[&holder] = wrapperAndPos->mWrapper;
    wrapperAndPos->mWrapper->onBindViewHolder(holder, wrapperAndPos->mLocalPosition);
    releaseWrapperAndLocalPosition(wrapperAndPos);
}

bool ConcatAdapterController::canRestoreState() {
    for (NestedAdapterWrapper* wrapper : mWrappers) {
        if (!wrapper->adapter.canRestoreState()) {
            return false;
        }
    }
    return true;
}

void ConcatAdapterController::onViewAttachedToWindow(RecyclerView::ViewHolder& holder) {
    NestedAdapterWrapper* wrapper = getWrapper(holder);
    wrapper->adapter.onViewAttachedToWindow(holder);
}

void ConcatAdapterController::onViewDetachedFromWindow(RecyclerView::ViewHolder& holder) {
    NestedAdapterWrapper* wrapper = getWrapper(holder);
    wrapper->adapter.onViewDetachedFromWindow(holder);
}

void ConcatAdapterController::onViewRecycled(RecyclerView::ViewHolder& holder) {
    auto it = mBinderLookup.find(&holder);
    if (it == mBinderLookup.end()) {
        throw std::logic_error("Cannot find wrapper for the view holder, "
                "seems like it is not bound by this adapter");
    }
    NestedAdapterWrapper* wrapper = it->second;
    wrapper->adapter.onViewRecycled(holder);
    mBinderLookup.erase(it);
}

bool ConcatAdapterController::onFailedToRecycleView(RecyclerView::ViewHolder& holder) {
    auto it = mBinderLookup.find(&holder);
    if (it == mBinderLookup.end()) {
        throw std::logic_error("Cannot find wrapper for the view holder, "
                "seems like it is not bound by this adapter");
    }
    NestedAdapterWrapper* wrapper = it->second;
    const bool result = wrapper->adapter.onFailedToRecycleView(holder);
    mBinderLookup.erase(it);
    return result;
}

NestedAdapterWrapper* ConcatAdapterController::getWrapper(RecyclerView::ViewHolder& holder) {
    auto it = mBinderLookup.find(&holder);
    if (it == mBinderLookup.end()) {
        throw std::logic_error("Cannot find wrapper for the view holder, "
                "seems like it is not bound by this adapter");
    }
    return it->second;
}

bool ConcatAdapterController::isAttachedTo(RecyclerView& recyclerView) {
    for (RecyclerView* attached : mAttachedRecyclerViews) {
        if (attached == &recyclerView) {
            return true;
        }
    }
    return false;
}

void ConcatAdapterController::onAttachedToRecyclerView(RecyclerView& recyclerView) {
    if (isAttachedTo(recyclerView)) {
        return;
    }
    mAttachedRecyclerViews.push_back(&recyclerView);
    for (NestedAdapterWrapper* wrapper : mWrappers) {
        wrapper->adapter.onAttachedToRecyclerView(recyclerView);
    }
}

void ConcatAdapterController::onDetachedFromRecyclerView(RecyclerView& recyclerView) {
    for (int i = (int)mAttachedRecyclerViews.size() - 1; i >= 0; i--) {
        RecyclerView* attached = mAttachedRecyclerViews.at(i);
        if (attached == &recyclerView) {
            mAttachedRecyclerViews.erase(mAttachedRecyclerViews.begin() + i);
            break; // here we can break as we don't keep duplicates
        }
    }
    for (NestedAdapterWrapper* wrapper : mWrappers) {
        wrapper->adapter.onDetachedFromRecyclerView(recyclerView);
    }
}

int ConcatAdapterController::getLocalAdapterPosition(
        RecyclerView::Adapter& adapter, RecyclerView::ViewHolder& viewHolder,
        int globalPosition) {
    auto it = mBinderLookup.find(&viewHolder);
    if (it == mBinderLookup.end()) {
        return RecyclerView::NO_POSITION;
    }
    NestedAdapterWrapper* wrapper = it->second;
    const int itemsBefore = countItemsBefore(*wrapper);
    // local position is globalPosition - itemsBefore
    const int localPosition = globalPosition - itemsBefore;
    // Early error detection:
    const int itemCount = wrapper->adapter.getItemCount();
    if (localPosition < 0 || localPosition >= itemCount) {
        throw std::logic_error("Detected inconsistent adapter updates. The"
                " local position of the view holder maps to "
                + std::to_string(localPosition) + " which is out of bounds for"
                " the adapter with size " + std::to_string(itemCount) + "."
                " Make sure to immediately call notify methods in your adapter"
                " when you change the backing data");
    }
    return wrapper->adapter.findRelativeAdapterPositionIn(adapter, viewHolder, localPosition);
}

RecyclerView::Adapter* ConcatAdapterController::getBoundAdapter(
        RecyclerView::ViewHolder& viewHolder) {
    auto it = mBinderLookup.find(&viewHolder);
    if (it == mBinderLookup.end()) {
        return nullptr;
    }
    return &it->second->adapter;
}

std::vector<RecyclerView::Adapter*> ConcatAdapterController::getCopyOfAdapters() {
    std::vector<RecyclerView::Adapter*> adapters;
    adapters.reserve(mWrappers.size());
    for (NestedAdapterWrapper* wrapper : mWrappers) {
        adapters.push_back(&wrapper->adapter);
    }
    return adapters;
}

bool ConcatAdapterController::hasStableIds() {
    return mStableIdMode != ConcatAdapter::Config::NO_STABLE_IDS;
}

} /*endof namespace*/
