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
#ifndef __EXPANDABLE_LIST_CONNECTOR_H__
#define __EXPANDABLE_LIST_CONNECTOR_H__
#include <core/cdroidefs.h>

#include <widget/adapter.h>               // Adapter (= AOSP BaseAdapter typedef)
#include <widget/filterable.h>            // Filterable
#include <widget/expandablelistadapter.h> // ExpandableListAdapter, HeterogeneousExpandableList
#include <widget/expandablelistposition.h>
#include <core/parcel.h>
#include <core/parcelable.h>
#include <core/systemclock.h>
#include <widget/adapterview.h>

#include <climits>
#include <functional>
#include <memory>
#include <mutex>
#include <vector>

namespace cdroid{

/*
 * Implementation notes (AOSP ExpandableListConnector.java:29-38):
 *   flPos - Flat list position, the position used by ListView
 *   gPos  - Group position, the position of a group among all the groups
 *   cPos  - Child position, the position of a child among all the children in a group
 *
 * A BaseAdapter that provides data/Views in an expandable list (offers
 * features such as collapsing/expanding groups containing children). By
 * itself, this adapter has no data and is a connector to a ExpandableListAdapter
 * which provides the data. Internally, this connector translates the flat
 * list position that the ListAdapter expects to/from group and child
 * positions that the ExpandableListAdapter expects.
 *
 * OWNERSHIP (port contract): the connector is OWNED by its ExpandableListView
 * (AOSP GC); the wrapped ExpandableListAdapter is BORROWED (caller-owned) and
 * must outlive the connector. GroupMetadata objects in the metadata list are
 * owned by the connector; PositionMetadata/ExpandableListPosition objects are
 * POOLED, never individually owned.
 */
class CDROID_PUBLIC_API ExpandableListConnector:public Adapter, public Filterable{
public:
    /* AOSP GroupMetadata (ExpandableListConnector.java:875): metadata about an
     * expanded group to help convert from a flat list position to either
     * a) group position for groups, or b) child position for children. */
    class CDROID_PUBLIC_API GroupMetadata:public Parcelable{
    public:
        static constexpr int REFRESH = -1;

        /** This group's flat list position (ExpandableListConnector.java:878) */
        int flPos = 0;

        /* firstChildFlPos isn't needed since it's (flPos + 1) */

        /** This group's last child's flat list position, so basically the
         * range of this group in the flat list (ExpandableListConnector.java:886) */
        int lastChildFlPos = 0;

        /** This group's group position (ExpandableListConnector.java:893) */
        int gPos = 0;

        /** This group's id (ExpandableListConnector.java:898) */
        long gId = 0;

        static GroupMetadata* obtain(int flPos, int lastChildFlPos, int gPos, long gId);

        int compareTo(const GroupMetadata* another) const;

        int describeContents() const { return 0; }

        void writeToParcel(Parcel& dest, int flags) override;

        /* AOSP Parcelable.Creator CREATOR.createFromParcel
         * (ExpandableListConnector.java:933). Returns an owned object. */
        static GroupMetadata* createFromParcel(Parcel& in);
    };

    /* AOSP PositionMetadata (ExpandableListConnector.java:954): data type that
     * contains an expandable list position (can refer to either a group or
     * child) and some extra information regarding the referred item (such as
     * where to insert into the flat list, etc.) */
    class CDROID_PUBLIC_API PositionMetadata{
    public:
        static constexpr int MAX_POOL_SIZE = 5;

        /** Data type to hold the position and its type (child/group) */
        ExpandableListPosition* position = nullptr;

        /** Link back to the expanded GroupMetadata for this group. Useful for
         * removing the group from the list of expanded groups inside the
         * connector when we collapse the group, and also as a check to see if
         * the group was expanded or collapsed (this will be null if the group
         * is collapsed since we don't keep that group's metadata). */
        GroupMetadata* groupMetadata = nullptr;

        /** For groups that are collapsed, we use this as the index (in
         * mExpGroupMetadataList) to insert this group when we are expanding
         * this group. */
        int groupInsertIndex = 0;

        static PositionMetadata* obtain(int flatListPos, int type, int groupPos,
                int childPos, GroupMetadata* groupMetadata, int groupInsertIndex);

        /** Pooled relinquish (same contract as ExpandableListPosition::recycle):
         * in-pool objects are never deleted; a pool-full recycle deletes the
         * object (GC stand-in). Only call on obtain()ed objects. */
        void recycle();

        /** Checks whether the group referred to in this object is expanded, or
         * not (at the time this object was created) (ExpandableListConnector.java:1031) */
        bool isExpanded() const { return groupMetadata != nullptr; }

    private:
        /* Pool storage lives in the .cc as an intentionally never-destroyed
         * function-static (same rationale as ExpandableListPosition's pool). */
        static std::mutex sPoolLock;

        PositionMetadata();
        void resetState();
        static PositionMetadata* getRecycledOrCreate();
    };

    /** Constructs the connector (ExpandableListConnector.java:75) */
    explicit ExpandableListConnector(ExpandableListAdapter* expandableListAdapter);

    ~ExpandableListConnector() override;

    /** Point to the ExpandableListAdapter that will give us data/Views
     * (ExpandableListConnector.java:86) */
    void setExpandableListAdapter(ExpandableListAdapter* expandableListAdapter);

    /** Translates a flat list position to either a) group pos if the specified
     * flat list position corresponds to a group, or b) child pos if it
     * corresponds to a child. Performs a binary search on the expanded groups
     * list to find the flat list pos if it is an exp group, otherwise finds
     * where the flat list pos fits in between the exp groups.
     * (ExpandableListConnector.java:107) Returns a pooled PositionMetadata. */
    PositionMetadata* getUnflattenedPos(int flPos) const;

    /** Translates either a group pos or a child pos (+ group it belongs to) to
     * a flat list position. If searching for a child and its group is not
     * expanded, this will return null since the child isn't being shown in the
     * ListView, and hence it has no position. (ExpandableListConnector.java:258)
     * Returns a pooled PositionMetadata, or nullptr. */
    PositionMetadata* getFlattenedPos(const ExpandableListPosition& pos) const;

    bool areAllItemsEnabled() const override;      // ExpandableListConnector.java:369
    bool isEnabled(int flatListPos) const override;// ExpandableListConnector.java:374

    int getCount() const override;                 // ExpandableListConnector.java:391

    void* getItem(int flatListPos) const override; // ExpandableListConnector.java:400

    long getItemId(int flatListPos) const override;// ExpandableListConnector.java:420

    View* getView(int flatListPos, View* convertView, ViewGroup* parent) override; // :441

    int getItemViewType(int flatListPos) const override; // ExpandableListConnector.java:464

    int getViewTypeCount() const override;         // ExpandableListConnector.java:492

    bool hasStableIds() const override;            // ExpandableListConnector.java:503

    /** Traverses the expanded group metadata list and fills in the flat list
     * positions. (ExpandableListConnector.java:518) */
    void refreshExpGroupMetadataList(bool forceChildrenCountRefresh, bool syncGroupPositions);

    /** Collapse a group in the grouped list view (ExpandableListConnector.java:594) */
    bool collapseGroup(int groupPos);

    bool collapseGroup(PositionMetadata& posMetadata);   // ExpandableListConnector.java:606

    /** Expand a group in the grouped list view (ExpandableListConnector.java:637) */
    bool expandGroup(int groupPos);

    bool expandGroup(PositionMetadata& posMetadata);     // ExpandableListConnector.java:647

    /** Whether the given group is currently expanded. (ExpandableListConnector.java:704) */
    bool isGroupExpanded(int groupPosition) const;

    /** Set the maximum number of groups that can be expanded at any given time
     * (ExpandableListConnector.java:720) */
    void setMaxExpGroupCount(int maxExpGroupCount);

    ExpandableListAdapter* getAdapter();           // ExpandableListConnector.java:724

    Filter* getFilter() override;                  // ExpandableListConnector.java:728 (Filterable)

    /** Returns OWNED COPIES of the expanded-group metadata (AOSP returns the
     * live list reference and leans on GC; the port deep-copies so a
     * SavedState can outlive the connector — see ExpandableListView::SavedState).
     * (ExpandableListConnector.java:737) */
    std::vector<GroupMetadata*> getExpandedGroupMetadataList() const;

    /** Takes COPIES of the given metadata list into the owned list (AOSP
     * assigns the caller's list object; the port copies for ownership safety).
     * (ExpandableListConnector.java:741) */
    void setExpandedGroupMetadataList(const std::vector<GroupMetadata*>& expandedGroupMetadataList);

    bool isEmpty() const override;                 // ExpandableListConnector.java:762

    /** Searches the expandable list adapter for a group position matching the
     * given group ID. (ExpandableListConnector.java:778) */
    int findGroupPosition(long groupIdToMatch, int seedGroupPosition);

private:
    /** The ExpandableListAdapter to fetch the data/Views for this expandable
     * list (ExpandableListConnector.java:54) — BORROWED. */
    ExpandableListAdapter* mExpandableListAdapter = nullptr;

    /** List of metadata for the currently expanded groups. The metadata
     * consists of data essential for efficiently translating between flat list
     * positions and group/child positions. See GroupMetadata.
     * (ExpandableListConnector.java:61) — owned pointers. */
    std::vector<GroupMetadata*> mExpGroupMetadataList;

    /** The number of children from all currently expanded groups (ExpandableListConnector.java:64) */
    int mTotalExpChildrenCount = 0;

    /** The maximum number of allowable expanded groups. Defaults to 'no limit'
     * (ExpandableListConnector.java:67) */
    int mMaxExpGroupCount = INT_MAX;

    /** Change observer used to have ExpandableListAdapter changes pushed to us
     * (ExpandableListConnector.java:70). AOSP's inner class MyDataSetObserver
     * (ExpandableListConnector.java:854), collapsed into value-semantic
     * callbacks (the port's EventSet idiom, same as AdapterView's observer):
     * onChanged -> refresh(true,true)+notifyChanged; onInvalidated ->
     * refresh(true,true)+notifyInvalidated. */
    DataSetObserver mDataSetObserver;

    /** Liveness belt for the observer copies registered on the (borrowed)
     * adapter: a teardown that skips the unregister fires as a no-op instead
     * of dangling (same pattern as AdapterView::registerAdapterObserver). */
    std::shared_ptr<bool> mAlive;

    /* AOSP mExpGroupMetadataList.remove(object) — identity (pointer) removal. */
    void removeGroupMetadata(const GroupMetadata* groupMetadata);

    void deleteAllGroupMetadata();
};

}//namespace

#endif/*__EXPANDABLE_LIST_CONNECTOR_H__*/
