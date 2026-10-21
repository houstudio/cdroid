/*********************************************************************************
 * Copyright (C) [2019] [houzh@msn.com]
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  0211-1301  USA
 *********************************************************************************/
#include <widget/expandablelistposition.h>
#include <widget/expandablelistview.h>

namespace cdroid{

std::mutex ExpandableListPosition::sPoolLock;

/* AOSP's sPool is a class static the GC reclaims at process death. The port's
 * pool storage is a function-static vector that is DELIBERATELY NEVER
 * DESTROYED: a normally-constructed static std::vector would free its buffer
 * during static destruction at .so unload, orphaning the pooled objects
 * (valgrind definite-leak) — and pooled objects must never be deleted (the
 * pooling contract). The one leaked vector header is the intentional price. */
static std::vector<ExpandableListPosition*>& sPool() {
    static std::vector<ExpandableListPosition*>* pool = new std::vector<ExpandableListPosition*>();
    return *pool;
}

/* ExpandableListPosition.java:66 */
void ExpandableListPosition::resetState() {
    groupPos = 0;
    childPos = 0;
    flatListPos = 0;
    type = 0;
}

/* ExpandableListPosition.java:71 */
ExpandableListPosition::ExpandableListPosition() {
}

/* ExpandableListPosition.java:73 */
int64_t ExpandableListPosition::getPackedPosition() const {
    if (type == CHILD) return ExpandableListView::getPackedPositionForChild(groupPos, childPos);
    else return ExpandableListView::getPackedPositionForGroup(groupPos);
}

/* ExpandableListPosition.java:79 */
ExpandableListPosition* ExpandableListPosition::obtainGroupPosition(int groupPosition) {
    return obtain(GROUP, groupPosition, 0, 0);
}

/* ExpandableListPosition.java:83 */
ExpandableListPosition* ExpandableListPosition::obtainChildPosition(int groupPosition, int childPosition) {
    return obtain(CHILD, groupPosition, childPosition, 0);
}

/* ExpandableListPosition.java:87 */
ExpandableListPosition* ExpandableListPosition::obtainPosition(int64_t packedPosition) {
    if (packedPosition == ExpandableListView::PACKED_POSITION_VALUE_NULL) {
        return nullptr;
    }

    ExpandableListPosition* elp = getRecycledOrCreate();
    elp->groupPos = ExpandableListView::getPackedPositionGroup(packedPosition);
    if (ExpandableListView::getPackedPositionType(packedPosition) ==
            ExpandableListView::PACKED_POSITION_TYPE_CHILD) {
        elp->type = CHILD;
        elp->childPos = ExpandableListView::getPackedPositionChild(packedPosition);
    } else {
        elp->type = GROUP;
    }
    return elp;
}

/* ExpandableListPosition.java:103 */
ExpandableListPosition* ExpandableListPosition::obtain(int type, int groupPos, int childPos, int flatListPos) {
    ExpandableListPosition* elp = getRecycledOrCreate();
    elp->type = type;
    elp->groupPos = groupPos;
    elp->childPos = childPos;
    elp->flatListPos = flatListPos;
    return elp;
}

/* ExpandableListPosition.java:112 — AOSP static helper, kept a private static here. */
ExpandableListPosition* ExpandableListPosition::getRecycledOrCreate() {
    ExpandableListPosition* elp;
    {
        std::lock_guard<std::mutex> lock(sPoolLock);
        if (sPool().size() > 0) {
            elp = *(sPool().begin());
            sPool().erase(sPool().begin());
        } else {
            return new ExpandableListPosition();
        }
    }
    elp->resetState();
    return elp;
}

/* ExpandableListPosition.java:125. GC seam: AOSP simply drops a rejected
 * object; here the relinquished object is deleted so recycling never leaks.
 * Pooled objects are never deleted. */
void ExpandableListPosition::recycle() {
    std::lock_guard<std::mutex> lock(sPoolLock);
    if ((int)sPool().size() < MAX_POOL_SIZE) {
        sPool().push_back(this);
    } else {
        delete this;
    }
}

}//namespace
