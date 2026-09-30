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
#include <widgetEx/recyclerview/concatadapter.h>
#include <widgetEx/recyclerview/concatadaptercontroller.h>

namespace cdroid {

const ConcatAdapter::Config ConcatAdapter::Config::DEFAULT =
        ConcatAdapter::Config(true, ConcatAdapter::Config::NO_STABLE_IDS);
constexpr const char* ConcatAdapter::TAG;

ConcatAdapter::ConcatAdapter(std::vector<RecyclerView::Adapter*> adapters)
    : ConcatAdapter(Config::DEFAULT, adapters) {
}

ConcatAdapter::ConcatAdapter(const Config& config, std::vector<RecyclerView::Adapter*> adapters) {
    mController = new ConcatAdapterController(*this, config);
    for (RecyclerView::Adapter* adapter : adapters) {
        addAdapter(adapter);
    }
    // go through super as we override it to be no-op
    RecyclerView::Adapter::setHasStableIds(mController->hasStableIds());
}

ConcatAdapter::~ConcatAdapter() {
    delete mController;
}

bool ConcatAdapter::addAdapter(RecyclerView::Adapter* adapter) {
    return mController->addAdapter(*adapter);
}

bool ConcatAdapter::addAdapter(int index, RecyclerView::Adapter* adapter) {
    return mController->addAdapter(index, *adapter);
}

bool ConcatAdapter::removeAdapter(RecyclerView::Adapter* adapter) {
    return mController->removeAdapter(*adapter);
}

int ConcatAdapter::getItemViewType(int position) {
    return mController->getItemViewType(position);
}

RecyclerView::ViewHolder* ConcatAdapter::onCreateViewHolder(ViewGroup* parent, int viewType) {
    return mController->onCreateViewHolder(parent, viewType);
}

void ConcatAdapter::onBindViewHolder(RecyclerView::ViewHolder& holder, int position) {
    mController->onBindViewHolder(holder, position);
}

long ConcatAdapter::getItemId(int position) {
    return mController->getItemId(position);
}

int ConcatAdapter::getItemCount() {
    return mController->getTotalCount();
}

bool ConcatAdapter::onFailedToRecycleView(RecyclerView::ViewHolder& holder) {
    return mController->onFailedToRecycleView(holder);
}

void ConcatAdapter::onViewAttachedToWindow(RecyclerView::ViewHolder& holder) {
    mController->onViewAttachedToWindow(holder);
}

void ConcatAdapter::onViewDetachedFromWindow(RecyclerView::ViewHolder& holder) {
    mController->onViewDetachedFromWindow(holder);
}

void ConcatAdapter::onViewRecycled(RecyclerView::ViewHolder& holder) {
    mController->onViewRecycled(holder);
}

void ConcatAdapter::onAttachedToRecyclerView(RecyclerView& recyclerView) {
    mController->onAttachedToRecyclerView(recyclerView);
}

void ConcatAdapter::onDetachedFromRecyclerView(RecyclerView& recyclerView) {
    mController->onDetachedFromRecyclerView(recyclerView);
}

std::vector<RecyclerView::Adapter*> ConcatAdapter::getAdapters() const {
    return mController->getCopyOfAdapters();
}

int ConcatAdapter::findRelativeAdapterPositionIn(RecyclerView::Adapter& adapter,
        RecyclerView::ViewHolder& viewHolder, int localPosition) const {
    return mController->getLocalAdapterPosition(adapter, viewHolder, localPosition);
}

std::pair<RecyclerView::Adapter*, int> ConcatAdapter::getWrappedAdapterAndPosition(
        int globalPosition) {
    return mController->getWrappedAdapterAndPosition(globalPosition);
}

} /*endof namespace*/
