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
#include <widgetEx/recyclerview/diffutil.h>
#include <algorithm>
#include <cstdlib>
#include <stdexcept>
#include <string>

namespace cdroid {

// CenteredArray accessors: the vectors are allocated max*2+1 entries and
// addressed by k in [-mid, mid] (upstream CenteredArray).
static inline int caGet(const std::vector<int>& v, int k) {
    return v[k + (int)v.size() / 2];
}
static inline void caSet(std::vector<int>& v, int k, int value) {
    v[k + (int)v.size() / 2] = value;
}

DiffUtil::DiffResult DiffUtil::calculateDiff(Callback& cb, bool detectMoves) {
    const int oldSize = cb.getOldListSize();
    const int newSize = cb.getNewListSize();
    std::vector<Diagonal> diagonals;
    // instead of a recursive implementation, we keep our own stack to avoid potential stack
    // overflow exceptions
    std::vector<Range> stack;
    stack.push_back(Range(0, oldSize, 0, newSize));
    const int max = (oldSize + newSize + 1) / 2;
    // allocate forward and backward k-lines. K lines are diagonal lines in the matrix. (see the
    // paper for details)
    // These arrays lines keep the max reachable position for each k-line.
    std::vector<int> forward(max * 2 + 1);
    std::vector<int> backward(max * 2 + 1);
    // (upstream pools the Range objects to avoid allocations; value semantics
    // below keep the algorithm identical)
    while (!stack.empty()) {
        Range range = stack.back();
        stack.pop_back();
        Snake snake;
        Snake* found = midPoint(range, cb, forward, backward, snake);
        if (found != nullptr) {
            // if it has a diagonal, save it
            if (snake.diagonalSize() > 0) {
                diagonals.push_back(snake.toDiagonal());
            }
            // add new ranges for left and right
            Range left(range.oldListStart, snake.startX, range.newListStart, snake.startY);
            stack.push_back(left);
            // re-use range for right
            range.oldListStart = snake.endX;
            range.newListStart = snake.endY;
            stack.push_back(range);
        }
    }
    // sort snakes (upstream: Collections.sort by x)
    std::sort(diagonals.begin(), diagonals.end(),
            [](const Diagonal& o1, const Diagonal& o2) { return o1.x < o2.x; });
    return DiffResult(cb, std::move(diagonals), std::move(forward), std::move(backward),
            detectMoves);
}

DiffUtil::DiffResult DiffUtil::calculateDiff(Callback& cb) {
    return calculateDiff(cb, true);
}

DiffUtil::Snake* DiffUtil::midPoint(const Range& range, Callback& cb,
        std::vector<int>& forward, std::vector<int>& backward, Snake& outSnake) {
    if (range.oldSize() < 1 || range.newSize() < 1) {
        return nullptr;
    }
    const int max = (range.oldSize() + range.newSize() + 1) / 2;
    caSet(forward, 1, range.oldListStart);
    caSet(backward, 1, range.oldListEnd);
    for (int d = 0; d < max; d++) {
        Snake* snake = DiffUtil::forward(range, cb, forward, backward, d, outSnake);
        if (snake != nullptr) {
            return snake;
        }
        snake = DiffUtil::backward(range, cb, forward, backward, d, outSnake);
        if (snake != nullptr) {
            return snake;
        }
    }
    return nullptr;
}

DiffUtil::Snake* DiffUtil::forward(const Range& range, Callback& cb,
        std::vector<int>& forward, std::vector<int>& backward, int d, Snake& outSnake) {
    const bool checkForSnake = std::abs(range.oldSize() - range.newSize()) % 2 == 1;
    const int delta = range.oldSize() - range.newSize();
    for (int k = -d; k <= d; k += 2) {
        // we either come from d-1, k-1 OR d-1. k+1
        // as we move in steps of 2, array always holds both current and previous d values
        // k = x - y and each array value holds the max X, y = x - k
        int startX;
        int startY;
        int x, y;
        if (k == -d || (k != d && caGet(forward, k + 1) > caGet(forward, k - 1))) {
            // picking k + 1, incrementing Y (by simply not incrementing X)
            x = startX = caGet(forward, k + 1);
        } else {
            // picking k - 1, incrementing X
            startX = caGet(forward, k - 1);
            x = startX + 1;
        }
        y = range.newListStart + (x - range.oldListStart) - k;
        startY = (d == 0 || x != startX) ? y : y - 1;
        // now find snake size
        while (x < range.oldListEnd
                && y < range.newListEnd
                && cb.areItemsTheSame(x, y)) {
            x++;
            y++;
        }
        // now we have furthest reaching x, record it
        caSet(forward, k, x);
        if (checkForSnake) {
            // see if we did pass over a backwards array
            // mapping function: delta - k
            int backwardsK = delta - k;
            // if backwards K is calculated and it passed me, found match
            if (backwardsK >= -d + 1
                    && backwardsK <= d - 1
                    && caGet(backward, backwardsK) <= x) {
                // match
                outSnake.startX = startX;
                outSnake.startY = startY;
                outSnake.endX = x;
                outSnake.endY = y;
                outSnake.reverse = false;
                return &outSnake;
            }
        }
    }
    return nullptr;
}

DiffUtil::Snake* DiffUtil::backward(const Range& range, Callback& cb,
        std::vector<int>& forward, std::vector<int>& backward, int d, Snake& outSnake) {
    const bool checkForSnake = (range.oldSize() - range.newSize()) % 2 == 0;
    const int delta = range.oldSize() - range.newSize();
    // same as forward but we go backwards from end of the lists to be beginning
    // this also means we'll try to optimize for minimizing x instead of maximizing it
    for (int k = -d; k <= d; k += 2) {
        // we either come from d-1, k-1 OR d-1, k+1
        // as we move in steps of 2, array always holds both current and previous d values
        // k = x - y and each array value holds the MIN X, y = x - k
        // when x's are equal, we prioritize deletion over insertion
        int startX;
        int startY;
        int x, y;
        if (k == -d || (k != d && caGet(backward, k + 1) < caGet(backward, k - 1))) {
            // picking k + 1, decrementing Y (by simply not decrementing X)
            x = startX = caGet(backward, k + 1);
        } else {
            // picking k - 1, decrementing X
            startX = caGet(backward, k - 1);
            x = startX - 1;
        }
        y = range.newListEnd - ((range.oldListEnd - x) - k);
        startY = (d == 0 || x != startX) ? y : y + 1;
        // now find snake size
        while (x > range.oldListStart
                && y > range.newListStart
                && cb.areItemsTheSame(x - 1, y - 1)) {
            x--;
            y--;
        }
        // now we have furthest point, record it (min X)
        caSet(backward, k, x);
        if (checkForSnake) {
            // see if we did pass over a backwards array
            // mapping function: delta - k
            int forwardsK = delta - k;
            // if forwards K is calculated and it passed me, found match
            if (forwardsK >= -d
                    && forwardsK <= d
                    && caGet(forward, forwardsK) >= x) {
                // match
                // assignment are reverse since we are a reverse snake
                outSnake.startX = x;
                outSnake.startY = y;
                outSnake.endX = startX;
                outSnake.endY = startY;
                outSnake.reverse = true;
                return &outSnake;
            }
        }
    }
    return nullptr;
}

//////////////////////////////////// DiffResult ////////////////////////////////////

DiffUtil::DiffResult::DiffResult(Callback& callback, std::vector<Diagonal> diagonals,
        std::vector<int> oldItemStatuses, std::vector<int> newItemStatuses, bool detectMoves)
    : mDiagonals(std::move(diagonals)),
      mOldItemStatuses(std::move(oldItemStatuses)),
      mNewItemStatuses(std::move(newItemStatuses)),
      mCallback(callback),
      mOldListSize(callback.getOldListSize()),
      mNewListSize(callback.getNewListSize()),
      mDetectMoves(detectMoves) {
    std::fill(mOldItemStatuses.begin(), mOldItemStatuses.end(), 0);
    std::fill(mNewItemStatuses.begin(), mNewItemStatuses.end(), 0);
    addEdgeDiagonals();
    findMatchingItems();
}

void DiffUtil::DiffResult::addEdgeDiagonals() {
    const bool firstIsEdge = !mDiagonals.empty()
            && mDiagonals.front().x == 0 && mDiagonals.front().y == 0;
    // see if we should add 1 to the 0,0
    if (!firstIsEdge) {
        mDiagonals.insert(mDiagonals.begin(), Diagonal(0, 0, 0));
    }
    // always add one last
    mDiagonals.push_back(Diagonal(mOldListSize, mNewListSize, 0));
}

void DiffUtil::DiffResult::findMatchingItems() {
    for (const Diagonal& diagonal : mDiagonals) {
        for (int offset = 0; offset < diagonal.size; offset++) {
            const int posX = diagonal.x + offset;
            const int posY = diagonal.y + offset;
            const bool theSame = mCallback.areContentsTheSame(posX, posY);
            const int changeFlag = theSame ? FLAG_NOT_CHANGED : FLAG_CHANGED;
            mOldItemStatuses[posX] = (posY << FLAG_OFFSET) | changeFlag;
            mNewItemStatuses[posY] = (posX << FLAG_OFFSET) | changeFlag;
        }
    }
    // now all matches are marked, lets look for moves
    if (mDetectMoves) {
        // traverse each addition / removal from the end of the list, find matching
        // addition removal from before
        findMoveMatches();
    }
}

void DiffUtil::DiffResult::findMoveMatches() {
    // for each removal, find matching addition
    int posX = 0;
    for (const Diagonal& diagonal : mDiagonals) {
        while (posX < diagonal.x) {
            if (mOldItemStatuses[posX] == 0) {
                // there is a removal, find matching addition from the rest
                findMatchingAddition(posX);
            }
            posX++;
        }
        // snap back for the next diagonal
        posX = diagonal.endX();
    }
}

void DiffUtil::DiffResult::findMatchingAddition(int posX) {
    int posY = 0;
    const size_t diagonalsSize = mDiagonals.size();
    for (size_t i = 0; i < diagonalsSize; i++) {
        const Diagonal& diagonal = mDiagonals.at(i);
        while (posY < diagonal.y) {
            // found some additions, evaluate
            if (mNewItemStatuses[posY] == 0) { // not evaluated yet
                const bool matching = mCallback.areItemsTheSame(posX, posY);
                if (matching) {
                    // yay found it, set values
                    const bool contentsMatching = mCallback.areContentsTheSame(posX, posY);
                    const int changeFlag = contentsMatching ? FLAG_MOVED_NOT_CHANGED
                            : FLAG_MOVED_CHANGED;
                    // once we process one of these, it will mark the other one as ignored.
                    mOldItemStatuses[posX] = (posY << FLAG_OFFSET) | changeFlag;
                    mNewItemStatuses[posY] = (posX << FLAG_OFFSET) | changeFlag;
                    return;
                }
            }
            posY++;
        }
        posY = diagonal.endY();
    }
}

int DiffUtil::DiffResult::convertOldPositionToNew(int oldListPosition) {
    if (oldListPosition < 0 || oldListPosition >= mOldListSize) {
        throw std::out_of_range("Index out of bounds - passed position = "
                + std::to_string(oldListPosition) + ", old list size = "
                + std::to_string(mOldListSize));
    }
    const int status = mOldItemStatuses[oldListPosition];
    if ((status & FLAG_MASK) == 0) {
        return NO_POSITION;
    } else {
        return status >> FLAG_OFFSET;
    }
}

int DiffUtil::DiffResult::convertNewPositionToOld(int newListPosition) {
    if (newListPosition < 0 || newListPosition >= mNewListSize) {
        throw std::out_of_range("Index out of bounds - passed position = "
                + std::to_string(newListPosition) + ", new list size = "
                + std::to_string(mNewListSize));
    }
    const int status = mNewItemStatuses[newListPosition];
    if ((status & FLAG_MASK) == 0) {
        return NO_POSITION;
    } else {
        return status >> FLAG_OFFSET;
    }
}

void DiffUtil::DiffResult::dispatchUpdatesTo(RecyclerView::Adapter& adapter) {
    AdapterListUpdateCallback updateCallback(adapter);
    dispatchUpdatesTo(updateCallback);
}

void DiffUtil::DiffResult::dispatchUpdatesTo(ListUpdateCallback& updateCallback) {
    // Upstream reuses a caller-supplied BatchingListUpdateCallback so the
    // final dispatchLastEvent flushes the caller's own batch; wrapping it in
    // a fresh local one would leave that batch pending forever.
    BatchingListUpdateCallback localBatching(updateCallback);
    BatchingListUpdateCallback* batchingCallback = &localBatching;
    if (BatchingListUpdateCallback* passed =
            dynamic_cast<BatchingListUpdateCallback*>(&updateCallback)) {
        batchingCallback = passed;
    }
    // track up to date current list size for moves
    // when a move is found, we record its position from the end of the list (which is
    // less likely to change since we iterate in reverse).
    // Later when we find the match of that move, we dispatch the update
    int currentListSize = mOldListSize;
    // list of postponed moves (upstream ArrayDeque; FIFO order preserved)
    std::vector<PostponedUpdate> postponedUpdates;
    // posX and posY are exclusive
    int posX = mOldListSize;
    int posY = mNewListSize;
    // iterate from end of the list to the beginning.
    // this just makes offsets easier since changes in the earlier indices has an effect
    // on the later indices.
    for (int diagonalIndex = (int)mDiagonals.size() - 1; diagonalIndex >= 0; diagonalIndex--) {
        const Diagonal& diagonal = mDiagonals.at(diagonalIndex);
        const int endX = diagonal.endX();
        const int endY = diagonal.endY();
        // dispatch removals and additions until we reach to that diagonal
        // first remove then add so that it can go into its place and we don't need
        // to offset values
        while (posX > endX) {
            posX--;
            // REMOVAL
            const int status = mOldItemStatuses[posX];
            if ((status & FLAG_MOVED) != 0) {
                const int newPos = status >> FLAG_OFFSET;
                // get postponed addition
                PostponedUpdate postponedUpdate(0, 0, false);
                if (getPostponedUpdate(postponedUpdates, newPos, false, postponedUpdate)) {
                    // this is an addition that was postponed. Now dispatch it.
                    const int updatedNewPos = currentListSize - postponedUpdate.currentPos;
                    batchingCallback->onMoved(posX, updatedNewPos - 1);
                    if ((status & FLAG_MOVED_CHANGED) != 0) {
                        void* changePayload = mCallback.getChangePayload(posX, newPos);
                        batchingCallback->onChanged(updatedNewPos - 1, 1, changePayload);
                    }
                } else {
                    // first time we are seeing this, we'll see a matching addition
                    postponedUpdates.push_back(PostponedUpdate(
                            posX,
                            currentListSize - posX - 1,
                            true
                    ));
                }
            } else {
                // simple removal
                batchingCallback->onRemoved(posX, 1);
                currentListSize--;
            }
        }
        while (posY > endY) {
            posY--;
            // ADDITION
            const int status = mNewItemStatuses[posY];
            if ((status & FLAG_MOVED) != 0) {
                // this is a move not an addition.
                // see if this is postponed
                const int oldPos = status >> FLAG_OFFSET;
                // get postponed removal
                PostponedUpdate postponedUpdate(0, 0, false);
                // empty size returns 0 for indexOf
                if (!getPostponedUpdate(postponedUpdates, oldPos, true, postponedUpdate)) {
                    // postpone it until we see the removal
                    postponedUpdates.push_back(PostponedUpdate(
                            posY,
                            currentListSize - posX,
                            false
                    ));
                } else {
                    // oldPosFromEnd = foundListSize - posX
                    // we can find posX if we swap the list sizes
                    // posX = listSize - oldPosFromEnd
                    const int updatedOldPos = currentListSize - postponedUpdate.currentPos - 1;
                    batchingCallback->onMoved(updatedOldPos, posX);
                    if ((status & FLAG_MOVED_CHANGED) != 0) {
                        void* changePayload = mCallback.getChangePayload(oldPos, posY);
                        batchingCallback->onChanged(posX, 1, changePayload);
                    }
                }
            } else {
                // simple addition
                batchingCallback->onInserted(posX, 1);
                currentListSize++;
            }
        }
        // now dispatch updates for the diagonal
        posX = diagonal.x;
        posY = diagonal.y;
        for (int i = 0; i < diagonal.size; i++) {
            // dispatch changes
            if ((mOldItemStatuses[posX] & FLAG_MASK) == FLAG_CHANGED) {
                void* changePayload = mCallback.getChangePayload(posX, posY);
                batchingCallback->onChanged(posX, 1, changePayload);
            }
            posX++;
            posY++;
        }
        // snap back for the next diagonal
        posX = diagonal.x;
        posY = diagonal.y;
    }
    batchingCallback->dispatchLastEvent();
}

bool DiffUtil::DiffResult::getPostponedUpdate(
        std::vector<PostponedUpdate>& postponedUpdates, int posInList, bool removal,
        PostponedUpdate& outMatch) {
    // Upstream removes the match from the deque and re-offsets every entry
    // after it; the vector scan below keeps the FIFO order identical.
    for (size_t i = 0; i < postponedUpdates.size(); i++) {
        PostponedUpdate& update = postponedUpdates.at(i);
        if (update.posInOwnerList == posInList && update.removal == removal) {
            outMatch = update;
            // re-offset all others (upstream iterates what follows the removed
            // entry with the same iterator)
            for (size_t j = i + 1; j < postponedUpdates.size(); j++) {
                PostponedUpdate& rest = postponedUpdates.at(j);
                if (removal) {
                    rest.currentPos--;
                } else {
                    rest.currentPos++;
                }
            }
            postponedUpdates.erase(postponedUpdates.begin() + i);
            return true;
        }
    }
    return false;
}

} /*endof namespace*/
