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
#ifndef __CONCAT_ADAPTER_CONTROLLER_H__
#define __CONCAT_ADAPTER_CONTROLLER_H__
#include <core/cdroidefs.h>

#include <vector>
#include <unordered_map>
#include <widgetEx/recyclerview/recyclerview.h>
#include <widgetEx/recyclerview/concatadapter.h>
#include <widgetEx/recyclerview/nestedadapterwrapper.h>
#include <widgetEx/recyclerview/viewtypestorage.h>
#include <widgetEx/recyclerview/stableidstorage.h>

namespace cdroid {

class WrapperAndLocalPosition;

/**
 * Port of androidx.recyclerview.widget.ConcatAdapterController: the engine
 * behind ConcatAdapter - keeps the wrapper list, translates global positions
 * and forwards the nested notifications with the right offsets.
 */
class CDROID_PUBLIC_API ConcatAdapterController : public NestedAdapterWrapper::Callback {
private:
    ConcatAdapter& mConcatAdapter;

    /** Handles view type sharing / isolation between nested adapters. */
    ViewTypeStorage* mViewTypeStorage;

    /**
     * Attached RecyclerView list. Upstream keeps WeakReferences (the adapter
     * can outlive a RecyclerView in Java); CDROID's ConcatAdapter holds raw
     * pointers with the usual teardown contract - the host clears the
     * adapter before dropping the RecyclerView.
     */
    std::vector<RecyclerView*> mAttachedRecyclerViews;

    /** Maps a bound ViewHolder back to the wrapper that bound it. */
    std::unordered_map<RecyclerView::ViewHolder*, NestedAdapterWrapper*> mBinderLookup;

    std::vector<NestedAdapterWrapper*> mWrappers;

    // keep one of these around so that we can return wrapper & position w/o
    // allocation (upstream's reusable holder)
    WrapperAndLocalPosition* mReusableHolder;

    ConcatAdapter::Config::StableIdMode mStableIdMode;

    /** Handles stable id isolation / sharing between nested adapters. */
    StableIdStorage* mStableIdStorage;

    NestedAdapterWrapper* findWrapperFor(RecyclerView::Adapter& adapter);
    int indexOfWrapper(RecyclerView::Adapter& adapter);
    int countItemsBefore(NestedAdapterWrapper& wrapper);

    void calculateAndUpdateStateRestorationPolicy();
    RecyclerView::Adapter::StateRestorationPolicy computeStateRestorationPolicy();

    WrapperAndLocalPosition* findWrapperAndLocalPosition(int globalPosition);
    void releaseWrapperAndLocalPosition(WrapperAndLocalPosition* wrapperAndLocalPosition);

    NestedAdapterWrapper* getWrapper(RecyclerView::ViewHolder& holder);
    bool isAttachedTo(RecyclerView& recyclerView);
public:
    ConcatAdapterController(ConcatAdapter& concatAdapter, ConcatAdapter::Config config);
    ~ConcatAdapterController();

    // NestedAdapterWrapper::Callback
    void onChanged(NestedAdapterWrapper& wrapper) override;
    void onItemRangeChanged(NestedAdapterWrapper& nestedAdapterWrapper,
            int positionStart, int itemCount) override;
    void onItemRangeChanged(NestedAdapterWrapper& nestedAdapterWrapper,
            int positionStart, int itemCount, void* payload) override;
    void onItemRangeInserted(NestedAdapterWrapper& nestedAdapterWrapper,
            int positionStart, int itemCount) override;
    void onItemRangeRemoved(NestedAdapterWrapper& nestedAdapterWrapper,
            int positionStart, int itemCount) override;
    void onItemRangeMoved(NestedAdapterWrapper& nestedAdapterWrapper,
            int fromPosition, int toPosition) override;
    void onStateRestorationPolicyChanged(NestedAdapterWrapper& nestedAdapterWrapper) override;

    bool addAdapter(RecyclerView::Adapter& adapter);
    bool addAdapter(int index, RecyclerView::Adapter& adapter);
    bool removeAdapter(RecyclerView::Adapter& adapter);

    long getItemId(int globalPosition);
    int getItemViewType(int globalPosition);
    RecyclerView::ViewHolder* onCreateViewHolder(ViewGroup* parent, int globalViewType);
    std::pair<RecyclerView::Adapter*, int> getWrappedAdapterAndPosition(int globalPosition);
    void onBindViewHolder(RecyclerView::ViewHolder& holder, int globalPosition);
    bool canRestoreState();
    void onViewAttachedToWindow(RecyclerView::ViewHolder& holder);
    void onViewDetachedFromWindow(RecyclerView::ViewHolder& holder);
    void onViewRecycled(RecyclerView::ViewHolder& holder);
    bool onFailedToRecycleView(RecyclerView::ViewHolder& holder);
    void onAttachedToRecyclerView(RecyclerView& recyclerView);
    void onDetachedFromRecyclerView(RecyclerView& recyclerView);
    int getLocalAdapterPosition(RecyclerView::Adapter& adapter,
            RecyclerView::ViewHolder& viewHolder, int globalPosition);
    RecyclerView::Adapter* getBoundAdapter(RecyclerView::ViewHolder& viewHolder);
    std::vector<RecyclerView::Adapter*> getCopyOfAdapters();
    int getTotalCount();
    bool hasStableIds();
};

/**
 * Re-usable holder returned by findWrapperAndLocalPosition
 * (upstream ConcatAdapterController.WrapperAndLocalPosition).
 */
class CDROID_PUBLIC_API WrapperAndLocalPosition {
private:
    friend class ConcatAdapterController;
    NestedAdapterWrapper* mWrapper = nullptr;
    int mLocalPosition = -1;
    bool mInUse = false;
};

} /*endof namespace*/
#endif /*__CONCAT_ADAPTER_CONTROLLER_H__*/
