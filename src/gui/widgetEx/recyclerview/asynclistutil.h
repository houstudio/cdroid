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
#ifndef __ASYNC_LIST_UTIL_H__
#define __ASYNC_LIST_UTIL_H__
#include <core/cdroidefs.h>

#include <stdexcept>
#include <core/sparsearray.h>
#include <widgetEx/recyclerview/tilelist.h>
#include <widgetEx/recyclerview/threadutil.h>
#include <widgetEx/recyclerview/messagethreadutil.h>

namespace cdroid {

/**
 * Port of androidx.recyclerview.widget.AsyncListUtil<T>: loads tiled list
 * data incrementally on a background thread and publishes it to the main
 * thread. T must be default-constructible (tile item arrays).
 */
template <class T>
class AsyncListUtil {
public:
    /** The data provider, called on the background thread. */
    class CDROID_PUBLIC_API DataCallback {
    public:
        virtual ~DataCallback() = default;
        /** Refresh the data set and return the new item count. */
        virtual int refreshData() = 0;
        /** Fill the given tile items from startPosition. */
        virtual void fillData(std::vector<T>& data, int startPosition, int itemCount) = 0;
        /** Recycle the tile data (optional). */
        virtual void recycleData(std::vector<T>& data, int itemCount) {
            (void) data; (void) itemCount;
        }
        /** Maximum number of cached tiles (default 10). */
        virtual int getMaxCachedTiles() {
            return 10;
        }
    };

    /** The view-side contract, called on the main thread. */
    class CDROID_PUBLIC_API ViewCallback {
    public:
        static constexpr int HINT_SCROLL_NONE = 0;
        static constexpr int HINT_SCROLL_DESC = 1;
        static constexpr int HINT_SCROLL_ASC = 2;
        virtual ~ViewCallback() = default;
        /** Write the visible item range into outRange[0..1]. */
        virtual void getItemRangeInto(int outRange[2]) = 0;
        /** Compute the extended prefetch range around the visible one. */
        virtual void extendRangeInto(const int range[2], int outRange[2], int scrollHint) {
            const int fullRange = range[1] - range[0] + 1;
            const int halfRange = fullRange / 2;
            outRange[0] = range[0] - (scrollHint == HINT_SCROLL_DESC ? fullRange : halfRange);
            outRange[1] = range[1] + (scrollHint == HINT_SCROLL_ASC ? fullRange : halfRange);
        }
        /** Called when the whole data set was refreshed. */
        virtual void onDataRefresh() = 0;
        /** Called when an item's data became available. */
        virtual void onItemLoaded(int position) = 0;
    };

private:
    using Tile = typename TileList<T>::Tile;
    using MainThreadProxy = typename ThreadUtil<T>::MainThreadCallback;
    using BackgroundProxy = typename ThreadUtil<T>::BackgroundCallback;

    const int mTileSize;
    DataCallback& mDataCallback;
    ViewCallback& mViewCallback;

    TileList<T> mTileList;

    MainThreadProxy* mMainThreadProxy; // owned
    BackgroundProxy* mBackgroundProxy; // owned

    int mTmpRange[2] = {0, 0};
    int mPrevRange[2] = {0, 0};
    int mTmpRangeExtended[2] = {0, 0};

    bool mAllowScrollHints = false;
    int mScrollHint = ViewCallback::HINT_SCROLL_NONE;

    int mItemCount = 0;

    int mDisplayedGeneration = 0;
    int mRequestedGeneration;

    SparseIntArray mMissingPositions;

    /** The main-thread callback implementation (upstream anonymous class). */
    class CDROID_PUBLIC_API MainThreadCallbackImpl : public ThreadUtil<T>::MainThreadCallback {
    private:
        AsyncListUtil<T>& mOwner;
    public:
        explicit MainThreadCallbackImpl(AsyncListUtil<T>& owner) : mOwner(owner) {
        }

        void updateItemCount(int generation, int itemCount) override {
            if (!mOwner.isRequestedGeneration(generation)) {
                return;
            }
            mOwner.mItemCount = itemCount;
            mOwner.mViewCallback.onDataRefresh();
            mOwner.mDisplayedGeneration = mOwner.mRequestedGeneration;
            mOwner.recycleAllTiles();

            mOwner.mAllowScrollHints = false;  // Will be set to true after a first real scroll.
            // There will be no scroll event if the size change does not affect the current range.
            mOwner.updateRange();
        }

        void addTile(int generation, Tile* tile) override {
            if (!mOwner.isRequestedGeneration(generation)) {
                mOwner.mBackgroundProxy->recycleTile(tile);
                return;
            }
            Tile* duplicate = mOwner.mTileList.addOrReplace(tile);
            if (duplicate != nullptr) {
                LOGE("AsyncListUtil: duplicate tile @%d", duplicate->mStartPosition);
                mOwner.mBackgroundProxy->recycleTile(duplicate);
            }
            const int endPosition = tile->mStartPosition + tile->mItemCount;
            int index = 0;
            while (index < mOwner.mMissingPositions.size()) {
                const int position = mOwner.mMissingPositions.keyAt(index);
                if (tile->mStartPosition <= position && position < endPosition) {
                    mOwner.mMissingPositions.removeAt(index);
                    mOwner.mViewCallback.onItemLoaded(position);
                } else {
                    index++;
                }
            }
        }

        void removeTile(int generation, int position) override {
            if (!mOwner.isRequestedGeneration(generation)) {
                return;
            }
            Tile* tile = mOwner.mTileList.removeAtPos(position);
            if (tile == nullptr) {
                LOGE("AsyncListUtil: tile not found @%d", position);
                return;
            }
            mOwner.mBackgroundProxy->recycleTile(tile);
        }
    };

    /** The background-thread callback implementation (upstream anonymous class). */
    class CDROID_PUBLIC_API BackgroundCallbackImpl : public ThreadUtil<T>::BackgroundCallback {
    private:
        AsyncListUtil<T>& mOwner;
        Tile* mRecycledRoot = nullptr; // recycled tile pool, background-owned
    public:
        explicit BackgroundCallbackImpl(AsyncListUtil<T>& owner) : mOwner(owner) {
        }

        ~BackgroundCallbackImpl() override {
            while (mRecycledRoot != nullptr) {
                Tile* next = mRecycledRoot->mNext;
                delete mRecycledRoot;
                mRecycledRoot = next;
            }
        }

        void refresh(int generation) override {
            mGeneration = generation;
            mLoadedTiles.clear();
            mItemCount = mOwner.mDataCallback.refreshData();
            mOwner.mMainThreadProxy->updateItemCount(mGeneration, mItemCount);
        }

        void updateRange(int rangeStart, int rangeEnd,
                int extRangeStart, int extRangeEnd, int scrollHint) override {
            if (rangeStart > rangeEnd) {
                return;
            }

            const int firstVisibleTileStart = getTileStart(rangeStart);
            const int lastVisibleTileStart = getTileStart(rangeEnd);

            mFirstRequiredTileStart = getTileStart(extRangeStart);
            mLastRequiredTileStart = getTileStart(extRangeEnd);

            // All pending tile requests are removed by ThreadUtil at this point.
            // Re-request all required tiles in the most optimal order.
            if (scrollHint == ViewCallback::HINT_SCROLL_DESC) {
                requestTiles(mFirstRequiredTileStart, lastVisibleTileStart, scrollHint, true);
                requestTiles(lastVisibleTileStart + mOwner.mTileSize, mLastRequiredTileStart,
                        scrollHint, false);
            } else {
                requestTiles(firstVisibleTileStart, mLastRequiredTileStart, scrollHint, false);
                requestTiles(mFirstRequiredTileStart, firstVisibleTileStart - mOwner.mTileSize,
                        scrollHint, true);
            }
        }

        void loadTile(int position, int scrollHint) override {
            if (isTileLoaded(position)) {
                return;
            }
            Tile* tile = acquireTile();
            tile->mStartPosition = position;
            tile->mItemCount = std::min(mOwner.mTileSize, mItemCount - tile->mStartPosition);
            mOwner.mDataCallback.fillData(tile->mItems, tile->mStartPosition, tile->mItemCount);
            flushTileCache(scrollHint);
            addTile(tile);
        }

        void recycleTile(Tile* tile) override {
            mOwner.mDataCallback.recycleData(tile->mItems, tile->mItemCount);
            tile->mNext = mRecycledRoot;
            mRecycledRoot = tile;
        }
    private:
        SparseBooleanArray mLoadedTiles;
        int mGeneration = 0;
        int mItemCount = 0;
        int mFirstRequiredTileStart = 0;
        int mLastRequiredTileStart = 0;

        int getTileStart(int position) const {
            return position - position % mOwner.mTileSize;
        }

        void requestTiles(int firstTileStart, int lastTileStart, int scrollHint, bool backwards) {
            for (int i = firstTileStart; i <= lastTileStart; i += mOwner.mTileSize) {
                const int tileStart = backwards ? (lastTileStart + firstTileStart - i) : i;
                mOwner.mBackgroundProxy->loadTile(tileStart, scrollHint);
            }
        }

        Tile* acquireTile() {
            if (mRecycledRoot != nullptr) {
                Tile* result = mRecycledRoot;
                mRecycledRoot = mRecycledRoot->mNext;
                return result;
            }
            return new Tile(mOwner.mTileSize);
        }

        bool isTileLoaded(int position) const {
            const int index = mLoadedTiles.indexOfKey(position);
            return index >= 0 && mLoadedTiles.valueAt(index);
        }

        void addTile(Tile* tile) {
            mLoadedTiles.put(tile->mStartPosition, true);
            mOwner.mMainThreadProxy->addTile(mGeneration, tile);
        }

        void removeTile(int position) {
            const int index = mLoadedTiles.indexOfKey(position);
            if (index >= 0) {
                mLoadedTiles.removeAt(index);
            }
            mOwner.mMainThreadProxy->removeTile(mGeneration, position);
        }

        void flushTileCache(int scrollHint) {
            const int cacheSizeLimit = mOwner.mDataCallback.getMaxCachedTiles();
            while (mLoadedTiles.size() >= cacheSizeLimit) {
                const int firstLoadedTileStart = mLoadedTiles.keyAt(0);
                const int lastLoadedTileStart = mLoadedTiles.keyAt(mLoadedTiles.size() - 1);
                const int startMargin = mFirstRequiredTileStart - firstLoadedTileStart;
                const int endMargin = lastLoadedTileStart - mLastRequiredTileStart;
                if (startMargin > 0 && (startMargin >= endMargin
                        || (scrollHint == ViewCallback::HINT_SCROLL_ASC))) {
                    removeTile(firstLoadedTileStart);
                } else if (endMargin > 0 && (startMargin < endMargin
                        || (scrollHint == ViewCallback::HINT_SCROLL_DESC))) {
                    removeTile(lastLoadedTileStart);
                } else {
                    // Could not flush on either side, bail out.
                    return;
                }
            }
        }
    };

    friend class MainThreadCallbackImpl;
    friend class BackgroundCallbackImpl;
    MainThreadCallbackImpl mMainThreadCallback;
    BackgroundCallbackImpl mBackgroundCallback;

    bool isRefreshPending() const {
        return mRequestedGeneration != mDisplayedGeneration;
    }

    void updateRange() {
        mViewCallback.getItemRangeInto(mTmpRange);
        if (mTmpRange[0] > mTmpRange[1] || mTmpRange[0] < 0) {
            return;
        }
        if (mTmpRange[1] >= mItemCount) {
            // Invalid range may arrive soon after the refresh.
            return;
        }

        if (!mAllowScrollHints) {
            mScrollHint = ViewCallback::HINT_SCROLL_NONE;
        } else if (mTmpRange[0] > mPrevRange[1] || mPrevRange[0] > mTmpRange[1]) {
            // Ranges do not intersect, long leap not a scroll.
            mScrollHint = ViewCallback::HINT_SCROLL_NONE;
        } else if (mTmpRange[0] < mPrevRange[0]) {
            mScrollHint = ViewCallback::HINT_SCROLL_DESC;
        } else if (mTmpRange[0] > mPrevRange[0]) {
            mScrollHint = ViewCallback::HINT_SCROLL_ASC;
        }

        mPrevRange[0] = mTmpRange[0];
        mPrevRange[1] = mTmpRange[1];

        mViewCallback.extendRangeInto(mTmpRange, mTmpRangeExtended, mScrollHint);
        mTmpRangeExtended[0] = std::min(mTmpRange[0], std::max(mTmpRangeExtended[0], 0));
        mTmpRangeExtended[1] =
                std::max(mTmpRange[1], std::min(mTmpRangeExtended[1], mItemCount - 1));

        mBackgroundProxy->updateRange(mTmpRange[0], mTmpRange[1],
                mTmpRangeExtended[0], mTmpRangeExtended[1], mScrollHint);
    }

    void recycleAllTiles() {
        for (int i = 0; i < mTileList.size(); i++) {
            mBackgroundProxy->recycleTile(mTileList.getAtIndex(i));
        }
        mTileList.clear();
    }

    bool isRequestedGeneration(int generation) const {
        return generation == mRequestedGeneration;
    }
public:
    AsyncListUtil(int tileSize, DataCallback& dataCallback, ViewCallback& viewCallback)
        : mTileSize(tileSize),
          mDataCallback(dataCallback),
          mViewCallback(viewCallback),
          mTileList(tileSize),
          mMainThreadProxy(nullptr),
          mBackgroundProxy(nullptr),
          mRequestedGeneration(mDisplayedGeneration),
          mMainThreadCallback(*this),
          mBackgroundCallback(*this) {
        MessageThreadUtil<T> threadUtil;
        mMainThreadProxy = threadUtil.getMainThreadProxy(mMainThreadCallback);
        mBackgroundProxy = threadUtil.getBackgroundProxy(mBackgroundCallback);
        refresh();
    }

    ~AsyncListUtil() {
        // Tiles may be parked in either side's pool or in flight; the queues
        // free their messages and each side frees what it holds.
        mTileList.clear();
        delete mMainThreadProxy;
        delete mBackgroundProxy;
    }

    /** Call when the visible range changed (from a scroll listener). */
    void onRangeChanged() {
        if (isRefreshPending()) {
            return;  // Will update range will the refresh result arrives.
        }
        updateRange();
        mAllowScrollHints = true;
    }

    /** Forces a full data refresh. */
    void refresh() {
        mMissingPositions.clear();
        mBackgroundProxy->refresh(++mRequestedGeneration);
    }

    /** Returns the item at the position, or null while it is still loading. */
    const T* getItem(int position) {
        if (position < 0 || position >= mItemCount) {
            throw std::out_of_range(std::to_string(position)
                    + " is not within 0 and " + std::to_string(mItemCount));
        }
        T* item = mTileList.getItemAt(position);
        if (item == nullptr && !isRefreshPending()) {
            mMissingPositions.put(position, 0);
        }
        return item;
    }

    int getItemCount() const {
        return mItemCount;
    }
};

} /*endof namespace*/
#endif /*__ASYNC_LIST_UTIL_H__*/
