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
#ifndef __LIST_UPDATE_CALLBACK_H__
#define __LIST_UPDATE_CALLBACK_H__
#include <core/cdroidefs.h>

#include <widgetEx/recyclerview/recyclerview.h>

namespace cdroid {

/**
 * Port of androidx.recyclerview.widget.ListUpdateCallback (plus the two
 * shipped implementations, AdapterListUpdateCallback and
 * BatchingListUpdateCallback, which live in their own java files upstream).
 *
 * An interface that can receive Update operations that are applied to a list.
 * <p>
 * This class can be used together with DiffUtil to detect changes between two
 * lists.
 */
class CDROID_PUBLIC_API ListUpdateCallback {
public:
    virtual ~ListUpdateCallback() = default;
    /**
     * Called when {@code count} items are inserted at the given position.
     */
    virtual void onInserted(int position, int count) = 0;
    /**
     * Called when {@code count} items are removed from the given position.
     */
    virtual void onRemoved(int position, int count) = 0;
    /**
     * Called when an item changes its position in the list.
     */
    virtual void onMoved(int fromPosition, int toPosition) = 0;
    /**
     * Called when {@code count} items are changed at the given position.
     * The payload carries an optional object with the change data (upstream
     * Object, void* here).
     */
    virtual void onChanged(int position, int count, void* payload) = 0;
};

/**
 * ListUpdateCallback implementation that dispatches the updates straight to
 * an Adapter (androidx.recyclerview.widget.AdapterListUpdateCallback).
 */
class CDROID_PUBLIC_API AdapterListUpdateCallback : public ListUpdateCallback {
private:
    RecyclerView::Adapter& mAdapter;
public:
    explicit AdapterListUpdateCallback(RecyclerView::Adapter& adapter)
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

    void onChanged(int position, int count, void* payload) override {
        mAdapter.notifyItemRangeChanged(position, count, payload);
    }
};

/**
 * Wraps a ListUpdateCallback callback and batches operations that can be
 * merged (androidx.recyclerview.widget.BatchingListUpdateCallback).
 */
class CDROID_PUBLIC_API BatchingListUpdateCallback : public ListUpdateCallback {
private:
    static constexpr int TYPE_NONE = 0;
    static constexpr int TYPE_ADD = 1;
    static constexpr int TYPE_REMOVE = 2;
    static constexpr int TYPE_CHANGE = 3;

    ListUpdateCallback& mWrapped;
    int mLastEventType = TYPE_NONE;
    int mLastEventPosition = -1;
    int mLastEventCount = -1;
    void* mLastEventPayload = nullptr;
public:
    explicit BatchingListUpdateCallback(ListUpdateCallback& callback)
        : mWrapped(callback) {
    }

    /**
     * Batch up all further data changes and flush them directly into the
     * wrapped callback. Must be called after the last change.
     */
    void dispatchLastEvent();

    void onInserted(int position, int count) override;

    void onRemoved(int position, int count) override;

    void onMoved(int fromPosition, int toPosition) override;

    void onChanged(int position, int count, void* payload) override;
};

} /*endof namespace*/
#endif /*__LIST_UPDATE_CALLBACK_H__*/
