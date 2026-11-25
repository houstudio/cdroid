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
#ifndef __DIFF_UTIL_H__
#define __DIFF_UTIL_H__
#include <core/cdroidefs.h>

#include <vector>
#include <widgetEx/recyclerview/recyclerview.h>
#include <widgetEx/recyclerview/listupdatecallback.h>

namespace cdroid {

/**
 * Port of androidx.recyclerview.widget.DiffUtil.
 *
 * DiffUtil is a utility class that calculates the difference between two lists
 * and outputs a list of update operations that converts the first list into
 * the second one (Eugene W. Myers' difference algorithm).
 * <p>
 * The x axis is used for the old list and the y axis for the new list.
 */
class CDROID_PUBLIC_API DiffUtil {
public:
    class Callback;
    class DiffResult;

private:
    DiffUtil() {
        // utility class, no instance.
    }


    // Myers' algorithm uses two lists as axis labels. In DiffUtil's implementation, `x` axis is
    // used for old list and `y` axis is used for new list.

    /** Represents a range in two lists that needs to be solved. */
    struct CDROID_PUBLIC_API Range {
        int oldListStart, oldListEnd;
        int newListStart, newListEnd;
        Range() :Range(0, 0, 0, 0) {
        }
        Range(int oldListStart, int oldListEnd, int newListStart, int newListEnd)
            : oldListStart(oldListStart), oldListEnd(oldListEnd),
              newListStart(newListStart), newListEnd(newListEnd) {
        }
        int oldSize() const { return oldListEnd - oldListStart; }
        int newSize() const { return newListEnd - newListStart; }
    };

    /**
     * Finds the middle snake in a range, dividing it into two smaller ranges
     * (null when the range cannot be split).
     */
    struct CDROID_PUBLIC_API Diagonal {
        int x;
        int y;
        int size;
        Diagonal(int x, int y, int size) : x(x), y(y), size(size) {
        }
        int endX() const { return x + size; }
        int endY() const { return y + size; }
    };
    struct CDROID_PUBLIC_API Snake {
        int startX;
        int startY;
        int endX;
        int endY;
        bool reverse;
        bool hasAdditionOrRemoval() const { return endY - startY != endX - startX; }
        bool isAddition() const { return endY - startY > endX - startX; }
        int diagonalSize() const { return std::min(endX - startX, endY - startY); }
        /** Upstream Snake.toDiagonal: shifts the diagonal off the add/remove edge. */
        Diagonal toDiagonal() const {
            if (hasAdditionOrRemoval()) {
                if (reverse) {
                    // snake edge it at the end
                    return Diagonal(startX, startY, diagonalSize());
                } else {
                    // snake edge it at the beginning
                    if (isAddition()) {
                        return Diagonal(startX, startY + 1, diagonalSize());
                    } else {
                        return Diagonal(startX + 1, startY, diagonalSize());
                    }
                }
            } else {
                // we are a pure diagonal
                return Diagonal(startX, startY, endX - startX);
            }
        }
    };

    /** A diagonal in the matrix: a run of identical items between the two lists.
     (fields are plain ints: upstream's final would delete the vector
     assignability the diagonals container needs) */

    /** Given a range and a callback, finds the middle snake. */
    static Snake* midPoint(const Range& range, Callback& cb,
            std::vector<int>& forward, std::vector<int>& backward, Snake& outSnake);
    static Snake* forward(const Range& range, Callback& cb,
            std::vector<int>& forward, std::vector<int>& backward, int d, Snake& outSnake);
    static Snake* backward(const Range& range, Callback& cb,
            std::vector<int>& forward, std::vector<int>& backward, int d, Snake& outSnake);

public:
    /**
     * Calculates the list of update operations that can covert one list into the other one.
     *
     * @param cb The callback that acts as a gateway to the backing list data
     * @param detectMoves True if DiffUtil should try to detect moved items (more CPU intensive)
     */
    static DiffResult calculateDiff(Callback& cb, bool detectMoves);
    static DiffResult calculateDiff(Callback& cb);

    /**
     * A Callback class used by DiffUtil while calculating the diff between two lists.
     */
    class CDROID_PUBLIC_API Callback {
    public:
        virtual ~Callback() = default;
        /** Returns the size of the old list. */
        virtual int getOldListSize() = 0;
        /** Returns the size of the new list. */
        virtual int getNewListSize() = 0;
        /** Called by the DiffUtil to decide whether two objects represent the same Item. */
        virtual bool areItemsTheSame(int oldItemPosition, int newItemPosition) = 0;
        /** Called by the DiffUtil when it wants to check whether two items have the same data. */
        virtual bool areContentsTheSame(int oldItemPosition, int newItemPosition) = 0;
        /**
         * When {@link #areItemsTheSame(int, int)} returns {@code true} for two items and
         * {@link #areContentsTheSame(int, int)} returns false for them, DiffUtil calls this
         * to get a payload (upstream Object, void* here).
         */
        virtual void* getChangePayload(int oldItemPosition, int newItemPosition) {
            (void) oldItemPosition; (void) newItemPosition;
            return nullptr;
        }
    };

    /**
     * Callback for computing the diff between two lists of the same item type
     * (upstream DiffUtil.ItemCallback<T> - items pass by const reference so
     * lists of any element type can back the callback).
     */
    template <class T>
    class ItemCallback {
    public:
        virtual ~ItemCallback() = default;
        /** Called to check whether two objects represent the same item. */
        virtual bool areItemsTheSame(const T& oldItem, const T& newItem) = 0;
        /** Called to check whether two items have the same data. */
        virtual bool areContentsTheSame(const T& oldItem, const T& newItem) = 0;
        /** Optional payload for a change (upstream Object, void* here). */
        virtual void* getChangePayload(const T& oldItem, const T& newItem) {
            (void) oldItem; (void) newItem;
            return nullptr;
        }
    };

    /**
     * Snakes represent a match between two lists. This represents a match of
     * a range instead of the whole list... holds the information about the
     * result of a diff (upstream DiffUtil.DiffResult).
     */
    class CDROID_PUBLIC_API DiffResult {
    public:
        static constexpr int NO_POSITION = -1;
    private:
        // item stayed the same.
        static constexpr int FLAG_NOT_CHANGED = 1;
        // item stayed in the same location but changed.
        static constexpr int FLAG_CHANGED = FLAG_NOT_CHANGED << 1;
        // Item has moved and also changed.
        static constexpr int FLAG_MOVED_CHANGED = FLAG_CHANGED << 1;
        // Item has moved but did not change.
        static constexpr int FLAG_MOVED_NOT_CHANGED = FLAG_MOVED_CHANGED << 1;
        // Item moved
        static constexpr int FLAG_MOVED = FLAG_MOVED_CHANGED | FLAG_MOVED_NOT_CHANGED;
        // since we are re-using the int arrays that were created in the Myers' step, we mask
        // change flags
        static constexpr int FLAG_OFFSET = 4;
        static constexpr int FLAG_MASK = (1 << FLAG_OFFSET) - 1;

        /** When an item is removed, it is tracked as postponed so a later move matches it. */
        struct CDROID_PUBLIC_API PostponedUpdate {
            int posInOwnerList;
            int currentPos;
            bool removal;
            PostponedUpdate(int posInOwnerList, int currentPos, bool removal)
                : posInOwnerList(posInOwnerList), currentPos(currentPos), removal(removal) {
            }
        };

        // The diagonals extracted from The Myers' snakes.
        std::vector<Diagonal> mDiagonals;
        // The list to keep oldItemStatuses. As we traverse old items, we assign flags to them
        // which also includes whether they were a real removal or a move (and its new index).
        std::vector<int> mOldItemStatuses;
        // The list to keep newItemStatuses. As we traverse new items, we assign flags to them
        // which also includes whether they were a real addition or a move(and its old index).
        std::vector<int> mNewItemStatuses;
        // The callback that was given to calculate diff method.
        Callback& mCallback;
        const int mOldListSize;
        const int mNewListSize;
        const bool mDetectMoves;

        DiffResult(Callback& callback, std::vector<Diagonal> diagonals,
                std::vector<int> oldItemStatuses, std::vector<int> newItemStatuses,
                bool detectMoves);

        void addEdgeDiagonals();
        void findMatchingItems();
        void findMoveMatches();
        void findMatchingAddition(int posX);
        /** Finds (and removes) the postponed update for the given position;
         copy of the match lands in outMatch; false when there is none. */
        static bool getPostponedUpdate(std::vector<PostponedUpdate>& postponedUpdates,
                int posInList, bool removal, PostponedUpdate& outMatch);
    public:
        /** Given a position in the old list, returns the position in the new list. */
        int convertOldPositionToNew(int oldListPosition);
        /** Given a position in the new list, returns the position in the old list. */
        int convertNewPositionToOld(int newListPosition);
        /** Dispatches the update operations to the given adapter. */
        void dispatchUpdatesTo(RecyclerView::Adapter& adapter);
        /** Dispatches the update operations to the given callback. */
        void dispatchUpdatesTo(ListUpdateCallback& updateCallback);

        friend class DiffUtil;
    };
};

} /*endof namespace*/
#endif /*__DIFF_UTIL_H__*/
