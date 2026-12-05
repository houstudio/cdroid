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
#include <widget/expandablelistconnector.h>
#include <cdlog.h>

#include <algorithm>
#include <stdexcept>

namespace cdroid{

/* ============================ GroupMetadata ============================ */

/* AOSP has no GroupMetadata pool (obtain always allocates, ExpandableListConnector.java:902). */
ExpandableListConnector::GroupMetadata* ExpandableListConnector::GroupMetadata::obtain(
        int flPos, int lastChildFlPos, int gPos, long gId) {
    GroupMetadata* gm = new GroupMetadata();
    gm->flPos = flPos;
    gm->lastChildFlPos = lastChildFlPos;
    gm->gPos = gPos;
    gm->gId = gId;
    return gm;
}

/* ExpandableListConnector.java:911 */
int ExpandableListConnector::GroupMetadata::compareTo(const GroupMetadata* another) const {
    if (another == nullptr) {
        throw std::invalid_argument("GroupMetadata::compareTo(null)");
    }
    return gPos - another->gPos;
}

/* ExpandableListConnector.java:923 */
void ExpandableListConnector::GroupMetadata::writeToParcel(Parcel& dest, int flags) {
    dest.writeInt(flPos);
    dest.writeInt(lastChildFlPos);
    dest.writeInt(gPos);
    dest.writeLong(gId);
}

/* ExpandableListConnector.java:933 (CREATOR.createFromParcel) */
ExpandableListConnector::GroupMetadata* ExpandableListConnector::GroupMetadata::createFromParcel(
        Parcel& in) {
    return GroupMetadata::obtain(
            in.readInt(),
            in.readInt(),
            in.readInt(),
            in.readLong());
}

/* ============================ PositionMetadata ============================ */

std::mutex ExpandableListConnector::PositionMetadata::sPoolLock;

/* AOSP's sPool is a class static the GC reclaims at process death; the port's
 * pool storage is deliberately never destroyed (see
 * expandablelistposition.cc for the full rationale — pooled objects must
 * never be orphaned by static destruction). */
static std::vector<ExpandableListConnector::PositionMetadata*>& pmPool() {
    static std::vector<ExpandableListConnector::PositionMetadata*>* pool =
            new std::vector<ExpandableListConnector::PositionMetadata*>();
    return *pool;
}

/* ExpandableListConnector.java:991 */
ExpandableListConnector::PositionMetadata::PositionMetadata() {
}

/* ExpandableListConnector.java:979 */
void ExpandableListConnector::PositionMetadata::resetState() {
    if (position != nullptr) {
        position->recycle();
        position = nullptr;
    }
    groupMetadata = nullptr;
    groupInsertIndex = 0;
}

/* ExpandableListConnector.java:994 */
ExpandableListConnector::PositionMetadata* ExpandableListConnector::PositionMetadata::obtain(
        int flatListPos, int type, int groupPos, int childPos,
        GroupMetadata* groupMetadata, int groupInsertIndex) {
    PositionMetadata* pm = getRecycledOrCreate();
    pm->position = ExpandableListPosition::obtain(type, groupPos, childPos, flatListPos);
    pm->groupMetadata = groupMetadata;
    pm->groupInsertIndex = groupInsertIndex;
    return pm;
}

/* ExpandableListConnector.java:1003 */
ExpandableListConnector::PositionMetadata* ExpandableListConnector::PositionMetadata::getRecycledOrCreate() {
    PositionMetadata* pm;
    {
        std::lock_guard<std::mutex> lock(sPoolLock);
        if (pmPool().size() > 0) {
            pm = *(pmPool().begin());
            pmPool().erase(pmPool().begin());
        } else {
            return new PositionMetadata();
        }
    }
    pm->resetState();
    return pm;
}

/* ExpandableListConnector.java:1016. GC seam: a pool-full recycle deletes the
 * relinquished object; in-pool objects are never deleted. */
void ExpandableListConnector::PositionMetadata::recycle() {
    resetState();
    std::lock_guard<std::mutex> lock(sPoolLock);
    if ((int)pmPool().size() < MAX_POOL_SIZE) {
        pmPool().push_back(this);
    } else {
        delete this;
    }
}

/* ============================ ExpandableListConnector ============================ */

/* TU-local helper: AOSP List.indexOf(object) over the metadata list — pointer
 * identity is the object identity GC gives AOSP. */
static std::vector<ExpandableListConnector::GroupMetadata*>::iterator
        findGroupMetadata(std::vector<ExpandableListConnector::GroupMetadata*>& egml,
        const ExpandableListConnector::GroupMetadata* gm) {
    for (auto it = egml.begin(); it != egml.end(); ++it) {
        if (*it == gm) return it;   // pointer identity == AOSP List.indexOf(object)
    }
    return egml.end();
}

/* ExpandableListConnector.java:75 */
ExpandableListConnector::ExpandableListConnector(ExpandableListAdapter* expandableListAdapter) {
    /* AOSP MyDataSetObserver (ExpandableListConnector.java:854-868): the
     * protected inner DataSetObserver, collapsed into value-semantic
     * callbacks (the port's EventSet idiom). */
    mAlive = std::make_shared<bool>(true);
    auto alive = mAlive;
    mDataSetObserver.onChanged = [alive, this] {
        if (!*alive) return;
        refreshExpGroupMetadataList(true, true);
        notifyDataSetChanged();
    };
    mDataSetObserver.onInvalidated = [alive, this] {
        if (!*alive) return;
        refreshExpGroupMetadataList(true, true);
        notifyDataSetInvalidated();
    };

    setExpandableListAdapter(expandableListAdapter);
}

ExpandableListConnector::~ExpandableListConnector() {
    /* Port-only teardown (AOSP GC): detach the observer copies registered on
     * the borrowed adapter, then quiesce the liveness belt, then free the
     * owned GroupMetadata list. */
    if (mExpandableListAdapter != nullptr) {
        mExpandableListAdapter->unregisterDataSetObserver(mDataSetObserver);
    }
    *mAlive = false;
    deleteAllGroupMetadata();
}

/* ExpandableListConnector.java:86 */
void ExpandableListConnector::setExpandableListAdapter(ExpandableListAdapter* expandableListAdapter) {
    if (mExpandableListAdapter != nullptr) {
        mExpandableListAdapter->unregisterDataSetObserver(mDataSetObserver);
    }

    mExpandableListAdapter = expandableListAdapter;
    expandableListAdapter->registerDataSetObserver(mDataSetObserver);
}

/* ExpandableListConnector.java:107 */
ExpandableListConnector::PositionMetadata* ExpandableListConnector::getUnflattenedPos(int flPos) const {
    /* Keep locally since frequent use */
    const std::vector<GroupMetadata*>& egml = mExpGroupMetadataList;
    const int numExpGroups = (int)egml.size();

    /* Binary search variables */
    int leftExpGroupIndex = 0;
    int rightExpGroupIndex = numExpGroups - 1;
    int midExpGroupIndex = 0;
    GroupMetadata* midExpGm = nullptr;

    if (numExpGroups == 0) {
        /* There aren't any expanded groups (hence no visible children either),
         * so flPos must be a group and its group pos will be the same as its
         * flPos */
        return PositionMetadata::obtain(flPos, ExpandableListPosition::GROUP, flPos,
                -1, nullptr, 0);
    }

    /* Binary search over the expanded groups to find either the exact expanded
     * group (if we're looking for a group) or the group that contains the
     * child we're looking for. If we are looking for a collapsed group, we
     * will not have a direct match here, but we will find the expanded group
     * just before the group we're searching for (so then we can calculate the
     * group position of the group we're searching for). If there isn't an
     * expanded group prior to the group being searched for, then the group
     * being searched for's group position is the same as the flat list
     * position (since there are no children before it, and all groups before
     * it are collapsed). */
    while (leftExpGroupIndex <= rightExpGroupIndex) {
        midExpGroupIndex = (rightExpGroupIndex - leftExpGroupIndex) / 2 + leftExpGroupIndex;
        midExpGm = egml[midExpGroupIndex];

        if (flPos > midExpGm->lastChildFlPos) {
            /* The flat list position is after the current middle group's last
             * child's flat list position, so search right */
            leftExpGroupIndex = midExpGroupIndex + 1;
        } else if (flPos < midExpGm->flPos) {
            /* The flat list position is before the current middle group's flat
             * list position, so search left */
            rightExpGroupIndex = midExpGroupIndex - 1;
        } else if (flPos == midExpGm->flPos) {
            /* The flat list position is this middle group's flat list
             * position, so we've found an exact hit */
            return PositionMetadata::obtain(flPos, ExpandableListPosition::GROUP,
                    midExpGm->gPos, -1, midExpGm, midExpGroupIndex);
        } else if (flPos <= midExpGm->lastChildFlPos
                /* && flPos > midGm.flPos as deduced from previous conditions */) {
            /* The flat list position is a child of the middle group */

            /* Subtract the first child's flat list position from the specified
             * flat list pos to get the child's position within the group */
            const int childPos = flPos - (midExpGm->flPos + 1);
            return PositionMetadata::obtain(flPos, ExpandableListPosition::CHILD,
                    midExpGm->gPos, childPos, midExpGm, midExpGroupIndex);
        }
    }

    /* If we've reached here, it means the flat list position must be a group
     * that is not expanded, since otherwise we would have hit it in the above
     * search. */

    /* If we are to expand this group later, where would it go in the
     * mExpGroupMetadataList? */
    int insertPosition = 0;

    /* What is its group position in the list of all groups? */
    int groupPos = 0;

    /* To figure out exact insertion and prior group positions, we need to
     * determine how we broke out of the binary search. We backtrack to see
     * this. */
    if (leftExpGroupIndex > midExpGroupIndex) {
        /* This would occur in the first conditional, so the flat list
         * insertion position is after the left group. Also, the leftGroupPos
         * is one more than it should be (since that broke out of our binary
         * search), so we decrement it. */
        const GroupMetadata* leftExpGm = egml[leftExpGroupIndex - 1];

        insertPosition = leftExpGroupIndex;

        /* Sums the number of groups between the prior exp group and this one,
         * and then adds it to the prior group's group pos */
        groupPos = (flPos - leftExpGm->lastChildFlPos) + leftExpGm->gPos;
    } else if (rightExpGroupIndex < midExpGroupIndex) {
        /* This would occur in the second conditional, so the flat list
         * insertion position is before the right group. Also, the
         * rightGroupPos is one less than it should be, so increment it. */
        const GroupMetadata* rightExpGm = egml[++rightExpGroupIndex];

        insertPosition = rightExpGroupIndex;

        /* Subtracts this group's flat list pos from the group after's flat
         * list position to find out how many groups are in between the two
         * groups. Then, subtracts that number from the group after's group pos
         * to get this group's pos. */
        groupPos = rightExpGm->gPos - (rightExpGm->flPos - flPos);
    } else {
        // TODO: clean exit
        throw std::runtime_error("Unknown state");
    }

    return PositionMetadata::obtain(flPos, ExpandableListPosition::GROUP, groupPos, -1,
            nullptr, insertPosition);
}

/* ExpandableListConnector.java:258 */
ExpandableListConnector::PositionMetadata* ExpandableListConnector::getFlattenedPos(
        const ExpandableListPosition& pos) const {
    const std::vector<GroupMetadata*>& egml = mExpGroupMetadataList;
    const int numExpGroups = (int)egml.size();

    /* Binary search variables */
    int leftExpGroupIndex = 0;
    int rightExpGroupIndex = numExpGroups - 1;
    int midExpGroupIndex = 0;
    GroupMetadata* midExpGm = nullptr;

    if (numExpGroups == 0) {
        /* There aren't any expanded groups, so flPos must be a group and its
         * flPos will be the same as its group pos. The insert position is 0
         * (since the list is empty). */
        return PositionMetadata::obtain(pos.groupPos, pos.type,
                pos.groupPos, pos.childPos, nullptr, 0);
    }

    /* Binary search over the expanded groups to find either the exact expanded
     * group (if we're looking for a group) or the group that contains the
     * child we're looking for. */
    while (leftExpGroupIndex <= rightExpGroupIndex) {
        midExpGroupIndex = (rightExpGroupIndex - leftExpGroupIndex) / 2 + leftExpGroupIndex;
        midExpGm = egml[midExpGroupIndex];

        if (pos.groupPos > midExpGm->gPos) {
            /* It's after the current middle group, so search right */
            leftExpGroupIndex = midExpGroupIndex + 1;
        } else if (pos.groupPos < midExpGm->gPos) {
            /* It's before the current middle group, so search left */
            rightExpGroupIndex = midExpGroupIndex - 1;
        } else if (pos.groupPos == midExpGm->gPos) {
            /* It's this middle group, exact hit */
            if (pos.type == ExpandableListPosition::GROUP) {
                /* If it's a group, give them this matched group's flPos */
                return PositionMetadata::obtain(midExpGm->flPos, pos.type,
                        pos.groupPos, pos.childPos, midExpGm, midExpGroupIndex);
            } else if (pos.type == ExpandableListPosition::CHILD) {
                /* If it's a child, calculate the flat list pos */
                return PositionMetadata::obtain(midExpGm->flPos + pos.childPos + 1, pos.type,
                        pos.groupPos, pos.childPos, midExpGm, midExpGroupIndex);
            } else {
                return nullptr;
            }
        }
    }

    /* If we've reached here, it means there was no match in the expanded
     * groups, so it must be a collapsed group that they're searching for */
    if (pos.type != ExpandableListPosition::GROUP) {
        /* If it isn't a group, return null */
        return nullptr;
    }

    /* To figure out exact insertion and prior group positions, we need to
     * determine how we broke out of the binary search. We backtrack to see
     * this. */
    if (leftExpGroupIndex > midExpGroupIndex) {
        /* This would occur in the first conditional, so the flat list
         * insertion position is after the left group. The leftGroupPos is one
         * more than it should be (from the binary search loop) so we subtract
         * 1 to get the actual left group. Since the insertion point is AFTER
         * the left group, we keep this +1 value as the insertion point */
        const GroupMetadata* leftExpGm = egml[leftExpGroupIndex - 1];
        const int flPos = leftExpGm->lastChildFlPos + (pos.groupPos - leftExpGm->gPos);

        return PositionMetadata::obtain(flPos, pos.type, pos.groupPos,
                pos.childPos, nullptr, leftExpGroupIndex);
    } else if (rightExpGroupIndex < midExpGroupIndex) {
        /* This would occur in the second conditional, so the flat list
         * insertion position is before the right group. Also, the rightGroupPos
         * is one less than it should be (from binary search loop), so we
         * increment to it. */
        const GroupMetadata* rightExpGm = egml[++rightExpGroupIndex];
        const int flPos = rightExpGm->flPos - (rightExpGm->gPos - pos.groupPos);
        return PositionMetadata::obtain(flPos, pos.type, pos.groupPos,
                pos.childPos, nullptr, rightExpGroupIndex);
    } else {
        return nullptr;
    }
}

/* ExpandableListConnector.java:369 */
bool ExpandableListConnector::areAllItemsEnabled() const {
    return mExpandableListAdapter->areAllItemsEnabled();
}

/* ExpandableListConnector.java:374 */
bool ExpandableListConnector::isEnabled(int flatListPos) const {
    PositionMetadata* metadata = getUnflattenedPos(flatListPos);
    const ExpandableListPosition* pos = metadata->position;

    bool retValue;
    if (pos->type == ExpandableListPosition::CHILD) {
        retValue = mExpandableListAdapter->isChildSelectable(pos->groupPos, pos->childPos);
    } else {
        // Groups are always selectable
        retValue = true;
    }

    metadata->recycle();

    return retValue;
}

/* ExpandableListConnector.java:391 */
int ExpandableListConnector::getCount() const {
    /* Total count for the list view is the number groups plus the number of
     * children from currently expanded groups (a value we keep cached in this
     * class) */
    return mExpandableListAdapter->getGroupCount() + mTotalExpChildrenCount;
}

/* ExpandableListConnector.java:400 */
void* ExpandableListConnector::getItem(int flatListPos) const {
    PositionMetadata* posMetadata = getUnflattenedPos(flatListPos);

    void* retValue;
    if (posMetadata->position->type == ExpandableListPosition::GROUP) {
        retValue = mExpandableListAdapter->getGroup(posMetadata->position->groupPos);
    } else if (posMetadata->position->type == ExpandableListPosition::CHILD) {
        retValue = mExpandableListAdapter->getChild(posMetadata->position->groupPos,
                posMetadata->position->childPos);
    } else {
        // TODO: clean exit
        throw std::runtime_error("Flat list position is of unknown type");
    }

    posMetadata->recycle();

    return retValue;
}

/* ExpandableListConnector.java:420 */
long ExpandableListConnector::getItemId(int flatListPos) const {
    PositionMetadata* posMetadata = getUnflattenedPos(flatListPos);
    const long groupId = mExpandableListAdapter->getGroupId(posMetadata->position->groupPos);

    long retValue;
    if (posMetadata->position->type == ExpandableListPosition::GROUP) {
        retValue = mExpandableListAdapter->getCombinedGroupId(groupId);
    } else if (posMetadata->position->type == ExpandableListPosition::CHILD) {
        const long childId = mExpandableListAdapter->getChildId(posMetadata->position->groupPos,
                posMetadata->position->childPos);
        retValue = mExpandableListAdapter->getCombinedChildId(groupId, childId);
    } else {
        // TODO: clean exit
        throw std::runtime_error("Flat list position is of unknown type");
    }

    posMetadata->recycle();

    return retValue;
}

/* ExpandableListConnector.java:441 */
View* ExpandableListConnector::getView(int flatListPos, View* convertView, ViewGroup* parent) {
    PositionMetadata* posMetadata = getUnflattenedPos(flatListPos);

    View* retValue;
    if (posMetadata->position->type == ExpandableListPosition::GROUP) {
        retValue = mExpandableListAdapter->getGroupView(posMetadata->position->groupPos,
                posMetadata->isExpanded(), convertView, parent);
    } else if (posMetadata->position->type == ExpandableListPosition::CHILD) {
        const bool isLastChild = posMetadata->groupMetadata->lastChildFlPos == flatListPos;

        retValue = mExpandableListAdapter->getChildView(posMetadata->position->groupPos,
                posMetadata->position->childPos, isLastChild, convertView, parent);
    } else {
        // TODO: clean exit
        throw std::runtime_error("Flat list position is of unknown type");
    }

    posMetadata->recycle();

    return retValue;
}

/* ExpandableListConnector.java:464 */
int ExpandableListConnector::getItemViewType(int flatListPos) const {
    PositionMetadata* metadata = getUnflattenedPos(flatListPos);
    const ExpandableListPosition* pos = metadata->position;

    int retValue;
    HeterogeneousExpandableList* adapter =
            dynamic_cast<HeterogeneousExpandableList*>(mExpandableListAdapter);
    if (adapter != nullptr) {
        if (pos->type == ExpandableListPosition::GROUP) {
            retValue = adapter->getGroupType(pos->groupPos);
        } else {
            const int childType = adapter->getChildType(pos->groupPos, pos->childPos);
            retValue = adapter->getGroupTypeCount() + childType;
        }
    } else {
        if (pos->type == ExpandableListPosition::GROUP) {
            retValue = 0;
        } else {
            retValue = 1;
        }
    }

    metadata->recycle();

    return retValue;
}

/* ExpandableListConnector.java:492 */
int ExpandableListConnector::getViewTypeCount() const {
    const HeterogeneousExpandableList* adapter =
            dynamic_cast<const HeterogeneousExpandableList*>(mExpandableListAdapter);
    if (adapter != nullptr) {
        return adapter->getGroupTypeCount() + adapter->getChildTypeCount();
    } else {
        return 2;
    }
}

/* ExpandableListConnector.java:503 */
bool ExpandableListConnector::hasStableIds() const {
    return mExpandableListAdapter->hasStableIds();
}

/* ExpandableListConnector.java:518 */
void ExpandableListConnector::refreshExpGroupMetadataList(bool forceChildrenCountRefresh,
        bool syncGroupPositions) {
    std::vector<GroupMetadata*>& egml = mExpGroupMetadataList;
    int egmlSize = (int)egml.size();
    int curFlPos = 0;

    /* Update child count as we go through */
    mTotalExpChildrenCount = 0;

    if (syncGroupPositions) {
        // We need to check whether any groups have moved positions
        bool positionsChanged = false;

        for (int i = egmlSize - 1; i >= 0; i--) {
            GroupMetadata* curGm = egml[i];
            const int newGPos = findGroupPosition(curGm->gId, curGm->gPos);
            if (newGPos != curGm->gPos) {
                if (newGPos == AdapterView::INVALID_POSITION) {
                    // Doh, just remove it from the list of expanded groups
                    delete egml[i];   // GC stand-in: the connector owns the metadata
                    egml.erase(egml.begin() + i);
                    egmlSize--;
                } else {
                    /* AOSP keeps writing curGm.gPos even for the removed
                     * object (dead store under GC); here only the surviving
                     * metadata is updated. */
                    curGm->gPos = newGPos;
                }
                if (!positionsChanged) positionsChanged = true;
            }
        }

        if (positionsChanged) {
            // At least one group changed positions, so re-sort
            std::sort(egml.begin(), egml.end(),
                    [](const GroupMetadata* a, const GroupMetadata* b) {
                        return a->compareTo(b) < 0;
                    });
        }
    }

    int gChildrenCount;
    int lastGPos = 0;
    for (int i = 0; i < egmlSize; i++) {
        /* Store in local variable since we'll access freq */
        GroupMetadata* curGm = egml[i];

        /* Get the number of children, try to refrain from calling another
         * class's method unless we have to (so do a subtraction) */
        if ((curGm->lastChildFlPos == GroupMetadata::REFRESH) || forceChildrenCountRefresh) {
            gChildrenCount = mExpandableListAdapter->getChildrenCount(curGm->gPos);
        } else {
            /* Num children for this group is its last child's fl pos minus the
             * group's fl pos */
            gChildrenCount = curGm->lastChildFlPos - curGm->flPos;
        }

        /* Update */
        mTotalExpChildrenCount += gChildrenCount;

        /* This skips the collapsed groups and increments the flat list
         * position (for subsequent exp groups) by accounting for the collapsed
         * groups */
        curFlPos += (curGm->gPos - lastGPos);
        lastGPos = curGm->gPos;

        /* Update the flat list positions, and the current flat list pos */
        curGm->flPos = curFlPos;
        curFlPos += gChildrenCount;
        curGm->lastChildFlPos = curFlPos;
    }
}

void ExpandableListConnector::removeGroupMetadata(const GroupMetadata* groupMetadata) {
    /* AOSP ArrayList.remove(Object) — identity match. */
    for (auto it = mExpGroupMetadataList.begin(); it != mExpGroupMetadataList.end(); ++it) {
        if (*it == groupMetadata) {
            mExpGroupMetadataList.erase(it);
            return;
        }
    }
}

void ExpandableListConnector::deleteAllGroupMetadata() {
    for (GroupMetadata* gm : mExpGroupMetadataList) {
        delete gm;
    }
    mExpGroupMetadataList.clear();
}

/* ExpandableListConnector.java:594 */
bool ExpandableListConnector::collapseGroup(int groupPos) {
    ExpandableListPosition* elGroupPos = ExpandableListPosition::obtain(
            ExpandableListPosition::GROUP, groupPos, -1, -1);
    PositionMetadata* pm = getFlattenedPos(*elGroupPos);
    elGroupPos->recycle();
    if (pm == nullptr) return false;

    const bool retValue = collapseGroup(*pm);
    pm->recycle();
    return retValue;
}

/* ExpandableListConnector.java:606 */
bool ExpandableListConnector::collapseGroup(PositionMetadata& posMetadata) {
    /* Collapsing requires removal from mExpGroupMetadataList */

    /* If it is null, it must be already collapsed. This group metadata object
     * should have been set from the search that returned the position metadata
     * object. */
    if (posMetadata.groupMetadata == nullptr) return false;

    GroupMetadata* gm = posMetadata.groupMetadata;

    // Remove the group from the list of expanded groups
    removeGroupMetadata(gm);

    // Refresh the metadata
    refreshExpGroupMetadataList(false, false);

    // Notify of change
    notifyDataSetChanged();

    // Give the callback
    mExpandableListAdapter->onGroupCollapsed(gm->gPos);

    /* GC stand-in: the connector owned this metadata; it is unreachable in
     * AOSP from here on. posMetadata.groupMetadata is not read after this
     * (same as AOSP, which only recycles the PositionMetadata). */
    delete gm;

    return true;
}

/* ExpandableListConnector.java:637 */
bool ExpandableListConnector::expandGroup(int groupPos) {
    ExpandableListPosition* elGroupPos = ExpandableListPosition::obtain(
            ExpandableListPosition::GROUP, groupPos, -1, -1);
    PositionMetadata* pm = getFlattenedPos(*elGroupPos);
    elGroupPos->recycle();
    const bool retValue = expandGroup(*pm);
    pm->recycle();
    return retValue;
}

/* ExpandableListConnector.java:647 */
bool ExpandableListConnector::expandGroup(PositionMetadata& posMetadata) {
    /* Expanding requires insertion into the mExpGroupMetadataList */

    if (posMetadata.position->groupPos < 0) {
        // TODO clean exit
        throw std::runtime_error("Need group");
    }

    if (mMaxExpGroupCount == 0) return false;

    // Check to see if it's already expanded
    if (posMetadata.groupMetadata != nullptr) return false;

    /* Restrict number of expanded groups to mMaxExpGroupCount */
    if ((int)mExpGroupMetadataList.size() >= mMaxExpGroupCount) {
        /* Collapse a group */
        // TODO: Collapse something not on the screen instead of the first one?
        // TODO: Could write overloaded function to take GroupMetadata to collapse
        GroupMetadata* collapsedGm = mExpGroupMetadataList[0];

        /* AOSP: int collapsedIndex = mExpGroupMetadataList.indexOf(collapsedGm)
         * — identity (pointer) index of the object just fetched at 0. */
        int collapsedIndex = (int)(findGroupMetadata(mExpGroupMetadataList, collapsedGm)
                - mExpGroupMetadataList.begin());

        const int collapsedGPos = collapsedGm->gPos;   // read before the collapse frees it
        collapseGroup(collapsedGPos);

        /* Decrement index if it is after the group we removed */
        if (posMetadata.groupInsertIndex > collapsedIndex) {
            posMetadata.groupInsertIndex--;
        }
    }

    GroupMetadata* expandedGm = GroupMetadata::obtain(
            GroupMetadata::REFRESH,
            GroupMetadata::REFRESH,
            posMetadata.position->groupPos,
            mExpandableListAdapter->getGroupId(posMetadata.position->groupPos));

    mExpGroupMetadataList.insert(mExpGroupMetadataList.begin() + posMetadata.groupInsertIndex,
            expandedGm);

    // Refresh the metadata
    refreshExpGroupMetadataList(false, false);

    // Notify of change
    notifyDataSetChanged();

    // Give the callback
    mExpandableListAdapter->onGroupExpanded(expandedGm->gPos);

    return true;
}

/* ExpandableListConnector.java:704 */
bool ExpandableListConnector::isGroupExpanded(int groupPosition) const {
    for (int i = (int)mExpGroupMetadataList.size() - 1; i >= 0; i--) {
        if (mExpGroupMetadataList[i]->gPos == groupPosition) {
            return true;
        }
    }
    return false;
}

/* ExpandableListConnector.java:720 */
void ExpandableListConnector::setMaxExpGroupCount(int maxExpGroupCount) {
    mMaxExpGroupCount = maxExpGroupCount;
}

/* ExpandableListConnector.java:724 */
ExpandableListAdapter* ExpandableListConnector::getAdapter() {
    return mExpandableListAdapter;
}

/* ExpandableListConnector.java:728 */
Filter* ExpandableListConnector::getFilter() {
    ExpandableListAdapter* adapter = getAdapter();
    Filterable* filterable = dynamic_cast<Filterable*>(adapter);
    if (filterable != nullptr) {
        return filterable->getFilter();
    } else {
        return nullptr;
    }
}

/* ExpandableListConnector.java:737 — AOSP returns the LIVE list; the port
 * returns owned deep copies so the SavedState can outlive the connector
 * without aliasing the connector's mutable metadata. */
std::vector<ExpandableListConnector::GroupMetadata*>
        ExpandableListConnector::getExpandedGroupMetadataList() const {
    std::vector<GroupMetadata*> copies;
    copies.reserve(mExpGroupMetadataList.size());
    for (const GroupMetadata* gm : mExpGroupMetadataList) {
        copies.push_back(GroupMetadata::obtain(gm->flPos, gm->lastChildFlPos, gm->gPos, gm->gId));
    }
    return copies;
}

/* ExpandableListConnector.java:741 — AOSP assigns the caller's list object;
 * the port deep-copies (the caller keeps ownership of its list). */
void ExpandableListConnector::setExpandedGroupMetadataList(
        const std::vector<GroupMetadata*>& expandedGroupMetadataList) {
    if (expandedGroupMetadataList.empty()) {
        /* AOSP null guard: (expandedGroupMetadataList == null) returns early;
         * the empty vector is the port's null analog (nothing to restore). */
        return;
    }
    if (mExpandableListAdapter == nullptr) {
        return;
    }

    /* Make sure our current data set is big enough for the previously expanded
     * groups, if not, ignore this request */
    const int numGroups = mExpandableListAdapter->getGroupCount();
    for (int i = (int)expandedGroupMetadataList.size() - 1; i >= 0; i--) {
        if (expandedGroupMetadataList[i]->gPos >= numGroups) {
            // Doh, for some reason the client doesn't have some of the groups
            return;
        }
    }

    deleteAllGroupMetadata();
    for (const GroupMetadata* gm : expandedGroupMetadataList) {
        mExpGroupMetadataList.push_back(
                GroupMetadata::obtain(gm->flPos, gm->lastChildFlPos, gm->gPos, gm->gId));
    }
    refreshExpGroupMetadataList(true, false);
}

/* ExpandableListConnector.java:762 */
bool ExpandableListConnector::isEmpty() const {
    const ExpandableListAdapter* adapter = mExpandableListAdapter;
    return adapter != nullptr ? adapter->isEmpty() : true;
}

/* ExpandableListConnector.java:778 */
int ExpandableListConnector::findGroupPosition(long groupIdToMatch, int seedGroupPosition) {
    const int count = mExpandableListAdapter->getGroupCount();

    if (count == 0) {
        return AdapterView::INVALID_POSITION;
    }

    // If there isn't a selection don't hunt for it
    if (groupIdToMatch == AdapterView::INVALID_ROW_ID) {
        return AdapterView::INVALID_POSITION;
    }

    // Pin seed to reasonable values
    seedGroupPosition = std::max(0, seedGroupPosition);
    seedGroupPosition = std::min(count - 1, seedGroupPosition);

    const int64_t endTime = SystemClock::uptimeMillis() + AdapterView::SYNC_MAX_DURATION_MILLIS;

    long rowId;

    // first position scanned so far
    int first = seedGroupPosition;

    // last position scanned so far
    int last = seedGroupPosition;

    // True if we should move down on the next iteration
    bool next = false;

    // True when we have looked at the first item in the data
    bool hitLast;

    // True when we have looked at the last item in the data
    bool hitFirst;

    // Get the item ID locally (instead of getItemIdAtPosition), so we need the adapter
    ExpandableListAdapter* adapter = getAdapter();
    if (adapter == nullptr) {
        return AdapterView::INVALID_POSITION;
    }

    while (SystemClock::uptimeMillis() <= endTime) {
        rowId = adapter->getGroupId(seedGroupPosition);
        if (rowId == groupIdToMatch) {
            // Found it!
            return seedGroupPosition;
        }

        hitLast = last == count - 1;
        hitFirst = first == 0;

        if (hitLast && hitFirst) {
            // Looked at everything
            break;
        }

        if (hitFirst || (next && !hitLast)) {
            // Either we hit the top, or we are trying to move down
            last++;
            seedGroupPosition = last;
            // Try going up next time
            next = false;
        } else if (hitLast || (!next && !hitFirst)) {
            // Either we hit the bottom, or we are trying to move up
            first--;
            seedGroupPosition = first;
            // Try going down next time
            next = true;
        }
    }

    return AdapterView::INVALID_POSITION;
}

}//namespace
