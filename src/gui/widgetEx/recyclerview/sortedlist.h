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
#ifndef __SORTED_LIST_H__
#define __SORTED_LIST_H__
#include <core/cdroidefs.h>

#include <memory>
#include <stdexcept>
#include <string>
#include <vector>
#include <widgetEx/recyclerview/listupdatecallback.h>

namespace cdroid {

/**
 * Port of androidx.recyclerview.widget.SortedList.
 *
 * A Sorted list implementation that can keep items in order and also notify
 * changes in the list. The list is modified through add()/addAll()/remove()
 * etc, and batched with beginBatchedUpdates()/endBatchedUpdates().
 *
 * Items are held by value (T); use a pointer T to keep Java's reference
 * semantics, including outside mutations being visible. T needs to be
 * default-constructible (the backing vector grows in batches like the
 * upstream array allocations).
 */
template <class T>
class SortedList {
public:
    class Callback;
    class BatchedCallback;

    static constexpr int INVALID_POSITION = -1;
private:
    static constexpr int MIN_CAPACITY = 10;
    static constexpr int CAPACITY_GROWTH = MIN_CAPACITY;
    static constexpr int INSERTION = 1;
    static constexpr int DELETION = 1 << 1;
    static constexpr int LOOKUP = 1 << 2;

    std::vector<T> mData;
    // The callback is owned by the caller; during a batched window it points
    // at our BatchedCallback wrapper (upstream swaps the same way).
    Callback* mCallback;
    std::unique_ptr<BatchedCallback> mBatchedCallback;
    // Upstream keeps mOldData != null as the in-mutation flag.
    bool mInMutation = false;
    std::vector<T> mOldData;
    int mOldDataStart = 0;
    int mOldDataSize = 0;
    int mNewDataStart = 0;
    int mSize = 0;

    void throwIfInMutationOperation() const {
        if (mInMutation) {
            throw std::logic_error("Data cannot be mutated in the middle of a batch "
                    "update operation such as addAll or replaceAll.");
        }
    }

public:
    /**
     * A callback implementation that can attach sorted list events to an
     * Adapter (androidx.recyclerview.widget.SortedList.Callback<T2>).
     */
    class CDROID_PUBLIC_API Callback : public ListUpdateCallback {
    public:
        /** Compared to Java's Comparator.compare. */
        virtual int compare(const T& o1, const T& o2) = 0;
        /** Called when one or more items in the list have changed. */
        virtual void onChanged(int position, int count) = 0;
        void onChanged(int position, int count, void* /*payload*/) override {
            onChanged(position, count);
        }
        virtual bool areContentsTheSame(const T& oldItem, const T& newItem) = 0;
        virtual bool areItemsTheSame(const T& item1, const T& item2) = 0;
        virtual void* getChangePayload(const T& item1, const T& item2) {
            (void) item1; (void) item2;
            return nullptr;
        }
    };

    /**
     * A callback wrapper that batches change notifications while the list is
     * being modified (androidx.recyclerview.widget.SortedList.BatchedCallback).
     */
    class CDROID_PUBLIC_API BatchedCallback : public Callback {
    private:
        // Java lets the outer class touch nested-private members; C++ needs
        // the explicit grant for endBatchedUpdates' restore.
        friend class SortedList;
        Callback& mWrappedCallback;
        BatchingListUpdateCallback mBatchingListUpdateCallback;
    public:
        explicit BatchedCallback(Callback& wrappedCallback)
            : mWrappedCallback(wrappedCallback),
              mBatchingListUpdateCallback(wrappedCallback) {
        }
        int compare(const T& o1, const T& o2) override {
            return mWrappedCallback.compare(o1, o2);
        }
        void onInserted(int position, int count) override {
            mBatchingListUpdateCallback.onInserted(position, count);
        }
        void onRemoved(int position, int count) override {
            mBatchingListUpdateCallback.onRemoved(position, count);
        }
        void onMoved(int fromPosition, int toPosition) override {
            mBatchingListUpdateCallback.onMoved(fromPosition, toPosition);
        }
        void onChanged(int position, int count) override {
            mBatchingListUpdateCallback.onChanged(position, count, nullptr);
        }
        void onChanged(int position, int count, void* payload) override {
            mBatchingListUpdateCallback.onChanged(position, count, payload);
        }
        bool areContentsTheSame(const T& oldItem, const T& newItem) override {
            return mWrappedCallback.areContentsTheSame(oldItem, newItem);
        }
        bool areItemsTheSame(const T& item1, const T& item2) override {
            return mWrappedCallback.areItemsTheSame(item1, item2);
        }
        void* getChangePayload(const T& item1, const T& item2) override {
            return mWrappedCallback.getChangePayload(item1, item2);
        }
        void dispatchLastEvent() {
            mBatchingListUpdateCallback.dispatchLastEvent();
        }
    };

    explicit SortedList(Callback& callback)
        : SortedList(callback, MIN_CAPACITY) {
    }

    SortedList(Callback& callback, int initialCapacity)
        : mCallback(&callback) {
        mData.reserve(initialCapacity > 0 ? initialCapacity : MIN_CAPACITY);
    }

    /** The number of items in the list. */
    int size() const {
        return mSize;
    }

    /** Adds an item, returning its position (replaces same items). */
    int add(const T& item) {
        throwIfInMutationOperation();
        return add(item, true);
    }

    /**
     * Adds the given items in one batch; when mayModifyInput the input is
     * taken by value (upstream may re-order the caller's array).
     */
    void addAll(std::vector<T> items, bool mayModifyInput) {
        throwIfInMutationOperation();
        if (items.empty()) {
            return;
        }
        if (mayModifyInput) {
            addAllInternal(std::move(items));
        } else {
            std::vector<T> copy = items;
            addAllInternal(std::move(copy));
        }
    }

    void addAll(const std::vector<T>& items) {
        addAll(items, false);
    }

    /** Replaces the current items with the new items in one batch. */
    void replaceAll(std::vector<T> items, bool mayModifyInput) {
        throwIfInMutationOperation();
        if (mayModifyInput) {
            replaceAllInternal(std::move(items));
        } else {
            std::vector<T> copy = items;
            replaceAllInternal(std::move(copy));
        }
    }

    void replaceAll(const std::vector<T>& items) {
        replaceAll(items, false);
    }

    /**
     * Batches the change notifications until the matching
     * {@link #endBatchedUpdates()} call.
     */
    void beginBatchedUpdates() {
        throwIfInMutationOperation();
        if (dynamic_cast<BatchedCallback*>(mCallback)) {
            return;
        }
        if (!mBatchedCallback) {
            mBatchedCallback.reset(new BatchedCallback(*mCallback));
        }
        mCallback = mBatchedCallback.get();
    }

    void endBatchedUpdates() {
        throwIfInMutationOperation();
        if (dynamic_cast<BatchedCallback*>(mCallback)) {
            mBatchedCallback->dispatchLastEvent();
        }
        if (mCallback == mBatchedCallback.get()) {
            mCallback = &mBatchedCallback->mWrappedCallback;
        }
    }

    /** Removes the provided item, returning whether it was in the list. */
    bool remove(const T& item) {
        throwIfInMutationOperation();
        return remove(item, true);
    }

    /** Removes the item at the given index and returns it. */
    T removeItemAt(int index) {
        throwIfInMutationOperation();
        T item = get(index);
        removeItemAtIndex(index, true);
        return item;
    }

    /**
     * Updates the item at the given index, moving it if the sort order
     * changed.
     */
    void updateItemAt(int index, const T& item) {
        throwIfInMutationOperation();
        const T& existing = get(index);
        // assume changed if the same item is handed back (upstream object
        // identity; the address check covers aliasing callers)
        const bool contentsChanged = (&existing == &item)
                || !mCallback->areContentsTheSame(existing, item);
        if (&existing != &item) {
            // different items, we can use comparison and may avoid lookup
            const int cmp = mCallback->compare(existing, item);
            if (cmp == 0) {
                mData[index] = item;
                if (contentsChanged) {
                    mCallback->onChanged(index, 1,
                            mCallback->getChangePayload(existing, item));
                }
                return;
            }
        }
        if (contentsChanged) {
            mCallback->onChanged(index, 1, mCallback->getChangePayload(existing, item));
        }
        // TODO this done in 1 pass to avoid shifting twice.
        removeItemAtIndex(index, false);
        const int newIndex = add(item, false);
        if (index != newIndex) {
            mCallback->onMoved(index, newIndex);
        }
    }

    /**
     * Recalculates the position of the item at the given index after a
     * content change.
     */
    void recalculatePositionOfItemAt(int index) {
        throwIfInMutationOperation();
        // TODO can be improved
        const T item = get(index);
        removeItemAtIndex(index, false);
        const int newIndex = add(item, false);
        if (index != newIndex) {
            mCallback->onMoved(index, newIndex);
        }
    }

    /** Returns the item at the given index. */
    const T& get(int index) const {
        if (index >= mSize || index < 0) {
            throw std::out_of_range("Asked to get item at " + std::to_string(index)
                    + " but size is " + std::to_string(mSize));
        }
        if (mInMutation) {
            // The call is made from a callback during addAll execution. The data is split
            // between mData and mOldData.
            if (index >= mNewDataStart) {
                return mOldData[index - mNewDataStart + mOldDataStart];
            }
        }
        return mData[index];
    }

    /** Returns the position of the provided item, or INVALID_POSITION. */
    int indexOf(const T& item) const {
        if (mInMutation) {
            int index = findIndexOf(item, mData, 0, mNewDataStart, LOOKUP);
            if (index != INVALID_POSITION) {
                return index;
            }
            index = findIndexOf(item, mOldData, mOldDataStart, mOldDataSize, LOOKUP);
            if (index != INVALID_POSITION) {
                return index - mOldDataStart + mNewDataStart;
            }
            return INVALID_POSITION;
        }
        return findIndexOf(item, mData, 0, mSize, LOOKUP);
    }

    /** Removes all items from the list. */
    void clear() {
        throwIfInMutationOperation();
        if (mSize == 0) {
            return;
        }
        const int prevSize = mSize;
        mData.clear();
        mSize = 0;
        mCallback->onRemoved(0, prevSize);
    }

private:
    void addAllInternal(std::vector<T> newItems) {
        if (newItems.empty()) {
            return;
        }
        const int newSize = sortAndDedup(newItems);
        if (mSize == 0) {
            mData = std::move(newItems);
            mData.resize(newSize);
            mSize = newSize;
            mCallback->onInserted(0, newSize);
        } else {
            merge(newItems, newSize);
        }
    }

    void replaceAllInternal(std::vector<T> newData) {
        const bool forceBatchedUpdates = dynamic_cast<BatchedCallback*>(mCallback) == nullptr;
        if (forceBatchedUpdates) {
            beginBatchedUpdates();
        }
        mOldDataStart = 0;
        mOldDataSize = mSize;
        mOldData = mData;
        mInMutation = true;
        mNewDataStart = 0;
        const int newSize = sortAndDedup(newData);
        mData.clear();
        mData.resize(newSize);
        while (mNewDataStart < newSize || mOldDataStart < mOldDataSize) {
            if (mOldDataStart >= mOldDataSize) {
                const int insertIndex = mNewDataStart;
                const int itemCount = newSize - mNewDataStart;
                for (int i = 0; i < itemCount; i++) {
                    mData[insertIndex + i] = newData[insertIndex + i];
                }
                mNewDataStart += itemCount;
                mSize += itemCount;
                mCallback->onInserted(insertIndex, itemCount);
                break;
            }
            if (mNewDataStart >= newSize) {
                const int itemCount = mOldDataSize - mOldDataStart;
                mSize -= itemCount;
                mCallback->onRemoved(mNewDataStart, itemCount);
                break;
            }
            const T& oldItem = mOldData[mOldDataStart];
            const T& newItem = newData[mNewDataStart];
            const int result = mCallback->compare(oldItem, newItem);
            if (result < 0) {
                replaceAllRemove();
            } else if (result > 0) {
                replaceAllInsert(newItem);
            } else {
                if (!mCallback->areItemsTheSame(oldItem, newItem)) {
                    // The items aren't the same even though they were supposed to occupy the same
                    // place, so both notify to remove and add an item in the current location.
                    replaceAllRemove();
                    replaceAllInsert(newItem);
                } else {
                    mData[mNewDataStart] = newItem;
                    mOldDataStart++;
                    mNewDataStart++;
                    if (!mCallback->areContentsTheSame(oldItem, newItem)) {
                        // The item is the same but the contents have changed, so notify that an
                        // onChanged event has occurred.
                        mCallback->onChanged(mNewDataStart - 1, 1,
                                mCallback->getChangePayload(oldItem, newItem));
                    }
                }
            }
        }
        mOldData.clear();
        mInMutation = false;
        if (forceBatchedUpdates) {
            endBatchedUpdates();
        }
    }

    void replaceAllInsert(const T& newItem) {
        mData[mNewDataStart] = newItem;
        mNewDataStart++;
        mSize++;
        mCallback->onInserted(mNewDataStart - 1, 1);
    }

    void replaceAllRemove() {
        mSize--;
        mOldDataStart++;
        mCallback->onRemoved(mNewDataStart, 1);
    }

    /**
     * Sorts and removes any duplicates. Returns the new size.
     */
    int sortAndDedup(std::vector<T>& items) {
        const int itemCount = (int)items.size();
        if (itemCount == 0) {
            return 0;
        }
        // Arrays.sort is stable.
        std::stable_sort(items.begin(), items.end(),
                [this](const T& a, const T& b) {
                    return mCallback->compare(a, b) < 0;
                });
        // Keep track of the range of equal items at the end of the output.
        // Start with the range containing just the first item.
        int rangeStart = 0;
        int rangeEnd = 1;
        for (int i = 1; i < itemCount; ++i) {
            T& currentItem = items[i];
            const int compare = mCallback->compare(items[rangeStart], currentItem);
            if (compare == 0) {
                // The range of equal items continues, update it.
                const int sameItemPos = findSameItem(currentItem, items, rangeStart, rangeEnd);
                if (sameItemPos != INVALID_POSITION) {
                    // Replace the duplicate item.
                    items[sameItemPos] = currentItem;
                } else {
                    // Expand the range.
                    if (rangeEnd != i) {  // Avoid redundant copy.
                        items[rangeEnd] = currentItem;
                    }
                    rangeEnd++;
                }
            } else {
                // The range has ended. Reset it to contain just the current item.
                if (rangeEnd != i) {  // Avoid redundant copy.
                    items[rangeEnd] = currentItem;
                }
                rangeStart = rangeEnd++;
            }
        }
        return rangeEnd;
    }

    int findSameItem(const T& item, const std::vector<T>& items, int from, int to) const {
        for (int pos = from; pos < to; pos++) {
            if (mCallback->areItemsTheSame(items[pos], item)) {
                return pos;
            }
        }
        return INVALID_POSITION;
    }

    void merge(std::vector<T>& newData, int newDataSize) {
        const bool forceBatchedUpdates = dynamic_cast<BatchedCallback*>(mCallback) == nullptr;
        if (forceBatchedUpdates) {
            beginBatchedUpdates();
        }
        mOldDataStart = 0;
        mOldDataSize = mSize;
        mOldData = mData;
        mInMutation = true;
        const int mergedCapacity = newDataSize + mOldDataSize + CAPACITY_GROWTH;
        mData.clear();
        mData.resize(mergedCapacity);
        mNewDataStart = 0;
        int localNewDataStart = 0;
        while (mOldDataStart < mOldDataSize || localNewDataStart < newDataSize) {
            if (mOldDataStart == mOldDataSize) {
                // No more old items, copy the remaining new items.
                const int itemCount = newDataSize - localNewDataStart;
                for (int i = 0; i < itemCount; i++) {
                    mData[mNewDataStart + i] = newData[localNewDataStart + i];
                }
                mNewDataStart += itemCount;
                mSize += itemCount;
                mCallback->onInserted(mNewDataStart - itemCount, itemCount);
                break;
            }
            if (localNewDataStart == newDataSize) {
                // No more new items, copy the remaining old items.
                const int itemCount = mOldDataSize - mOldDataStart;
                for (int i = 0; i < itemCount; i++) {
                    mData[mNewDataStart + i] = mOldData[mOldDataStart + i];
                }
                mNewDataStart += itemCount;
                break;
            }
            const T& oldItem = mOldData[mOldDataStart];
            const T& newItem = newData[localNewDataStart];
            const int compare = mCallback->compare(oldItem, newItem);
            if (compare > 0) {
                // New item is lower, output it.
                mData[mNewDataStart++] = newItem;
                mSize++;
                localNewDataStart++;
                mCallback->onInserted(mNewDataStart - 1, 1);
            } else if (compare == 0 && mCallback->areItemsTheSame(oldItem, newItem)) {
                // Items are the same. Output the new item, but consume both.
                mData[mNewDataStart++] = newItem;
                localNewDataStart++;
                mOldDataStart++;
                if (!mCallback->areContentsTheSame(oldItem, newItem)) {
                    mCallback->onChanged(mNewDataStart - 1, 1,
                            mCallback->getChangePayload(oldItem, newItem));
                }
            } else {
                // Old item is lower than or equal to (but not the same as the new). Output it.
                // New item with the same sort order will be inserted later.
                mData[mNewDataStart++] = oldItem;
                mOldDataStart++;
            }
        }
        mOldData.clear();
        mInMutation = false;
        if (forceBatchedUpdates) {
            endBatchedUpdates();
        }
    }

    int add(const T& item, bool notify) {
        int index = findIndexOf(item, mData, 0, mSize, INSERTION);
        if (index == INVALID_POSITION) {
            index = 0;
        } else if (index < mSize) {
            const T& existing = mData[index];
            if (mCallback->areItemsTheSame(existing, item)) {
                if (mCallback->areContentsTheSame(existing, item)) {
                    //no change but still replace the item
                    mData[index] = item;
                    return index;
                } else {
                    mData[index] = item;
                    mCallback->onChanged(index, 1,
                            mCallback->getChangePayload(existing, item));
                    return index;
                }
            }
        }
        addToData(index, item);
        if (notify) {
            mCallback->onInserted(index, 1);
        }
        return index;
    }

    bool remove(const T& item, bool notify) {
        const int index = findIndexOf(item, mData, 0, mSize, DELETION);
        if (index == INVALID_POSITION) {
            return false;
        }
        removeItemAtIndex(index, notify);
        return true;
    }

    void removeItemAtIndex(int index, bool notify) {
        mData.erase(mData.begin() + index);
        mSize--;
        if (notify) {
            mCallback->onRemoved(index, 1);
        }
    }

    void addToData(int index, const T& item) {
        if (index > mSize) {
            throw std::out_of_range("cannot add item to " + std::to_string(index)
                    + " because size is " + std::to_string(mSize));
        }
        mData.insert(mData.begin() + index, item);
        mSize++;
    }

    int findIndexOf(const T& item, const std::vector<T>& data,
            int left, int right, int reason) const {
        while (left < right) {
            const int middle = (left + right) / 2;
            const T& myItem = data[middle];
            const int cmp = mCallback->compare(myItem, item);
            if (cmp < 0) {
                left = middle + 1;
            } else if (cmp == 0) {
                if (mCallback->areItemsTheSame(myItem, item)) {
                    return middle;
                } else {
                    const int exact = linearEqualitySearch(data, item, middle, left, right);
                    if (reason == INSERTION) {
                        return exact == INVALID_POSITION ? middle : exact;
                    } else {
                        return exact;
                    }
                }
            } else {
                right = middle;
            }
        }
        return reason == INSERTION ? left : INVALID_POSITION;
    }

    int linearEqualitySearch(const std::vector<T>& data,
            const T& item, int middle, int left, int right) const {
        // go left
        for (int next = middle - 1; next >= left; next--) {
            const T& nextItem = data[next];
            const int cmp = mCallback->compare(nextItem, item);
            if (cmp != 0) {
                break;
            }
            if (mCallback->areItemsTheSame(nextItem, item)) {
                return next;
            }
        }
        for (int next = middle + 1; next < right; next++) {
            const T& nextItem = data[next];
            const int cmp = mCallback->compare(nextItem, item);
            if (cmp != 0) {
                break;
            }
            if (mCallback->areItemsTheSame(nextItem, item)) {
                return next;
            }
        }
        return INVALID_POSITION;
    }
};

} /*endof namespace*/
#endif /*__SORTED_LIST_H__*/
