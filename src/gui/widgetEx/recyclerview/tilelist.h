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
#ifndef __TILE_LIST_H__
#define __TILE_LIST_H__
#include <core/cdroidefs.h>

#include <vector>
#include <core/sparsearray.h>

namespace cdroid {

/**
 * Port of androidx.recyclerview.widget.TileList<T>: a sparse list of tiles
 * backing AsyncListUtil. Tiles are heap Tile<T> objects whose ownership
 * crosses between the main and background sides (upstream leans on GC).
 * T must be default-constructible (the tile item arrays pre-allocate).
 */
template <class T>
class TileList {
public:
    class CDROID_PUBLIC_API Tile {
    public:
        std::vector<T> mItems;
        int mStartPosition;
        int mItemCount;
        Tile* mNext = nullptr;  // Used only for pooling recycled tiles.

        explicit Tile(int size)
            : mItems(size), mStartPosition(0), mItemCount(0) {
        }

        bool containsPosition(int pos) const {
            return mStartPosition <= pos && pos < mStartPosition + mItemCount;
        }

        T& getByPosition(int pos) {
            return mItems[pos - mStartPosition];
        }
    };

private:
    const int mTileSize;
    // Keyed by start position.
    SparseArray<Tile*> mTiles;
    Tile* mLastAccessedTile = nullptr;
public:
    explicit TileList(int tileSize)
        : mTileSize(tileSize) {
    }

    T* getItemAt(int pos) {
        if (mLastAccessedTile == nullptr || !mLastAccessedTile->containsPosition(pos)) {
            const int startPosition = pos - (pos % mTileSize);
            const int index = mTiles.indexOfKey(startPosition);
            if (index < 0) {
                return nullptr;
            }
            mLastAccessedTile = mTiles.valueAt(index);
        }
        return &mLastAccessedTile->getByPosition(pos);
    }

    int size() const {
        return mTiles.size();
    }

    void clear() {
        for (int i = 0; i < mTiles.size(); i++) {
            delete mTiles.valueAt(i);
        }
        mTiles.clear();
        mLastAccessedTile = nullptr;
    }

    Tile* getAtIndex(int index) {
        if (index < 0 || index >= mTiles.size()) {
            return nullptr;
        }
        return mTiles.valueAt(index);
    }

    Tile* addOrReplace(Tile* newTile) {
        const int index = mTiles.indexOfKey(newTile->mStartPosition);
        if (index < 0) {
            mTiles.put(newTile->mStartPosition, newTile);
            return nullptr;
        }
        Tile* oldTile = mTiles.valueAt(index);
        mTiles.put(newTile->mStartPosition, newTile);
        if (mLastAccessedTile == oldTile) {
            mLastAccessedTile = newTile;
        }
        return oldTile;
    }

    Tile* removeAtPos(int startPosition) {
        const int index = mTiles.indexOfKey(startPosition);
        if (index < 0) {
            return nullptr;
        }
        Tile* tile = mTiles.valueAt(index);
        if (mLastAccessedTile == tile) {
            mLastAccessedTile = nullptr;
        }
        mTiles.removeAt(index);
        return tile;
    }
};

} /*endof namespace*/
#endif /*__TILE_LIST_H__*/
