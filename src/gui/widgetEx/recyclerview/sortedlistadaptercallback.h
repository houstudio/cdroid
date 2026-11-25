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
#ifndef __SORTED_LIST_ADAPTER_CALLBACK_H__
#define __SORTED_LIST_ADAPTER_CALLBACK_H__
#include <core/cdroidefs.h>

#include <widgetEx/recyclerview/recyclerview.h>
#include <widgetEx/recyclerview/sortedlist.h>

namespace cdroid {

/**
 * Port of androidx.recyclerview.widget.SortedListAdapterCallback: a
 * SortedList.Callback implementation that forwards the change notifications
 * to an Adapter.
 */
template <class T>
class CDROID_PUBLIC_API SortedListAdapterCallback : public SortedList<T>::Callback {
private:
    RecyclerView::Adapter& mAdapter;
public:
    explicit SortedListAdapterCallback(RecyclerView::Adapter& adapter)
        : mAdapter(adapter) {
    }

    void onInserted(int position, int count) override {
        mAdapter.notifyItemRangeInserted(position, count);
    }

    void onRemoved(int position, int count) override {
        mAdapter.notifyItemRangeRemoved(position, count);
    }

    void onMoved(int fromPosition, int toPosition) override {
        mAdapter.notifyItemMoved(fromPosition, toPosition);
    }

    void onChanged(int position, int count) override {
        mAdapter.notifyItemRangeChanged(position, count);
    }
    // no 3-arg override: upstream inherits Callback's default, which drops
    // the payload (only the 2-arg form reaches the adapter)
};

} /*endof namespace*/
#endif /*__SORTED_LIST_ADAPTER_CALLBACK_H__*/
