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
#ifndef __BASE_EXPANDABLE_LIST_ADAPTER_H__
#define __BASE_EXPANDABLE_LIST_ADAPTER_H__

#include <widget/expandablelistadapter.h>
#include <vector>

namespace cdroid{

/* AOSP android.widget.BaseExpandableListAdapter (android-36).
 * Base class for a ExpandableListAdapter used to provide data and Views from
 * some data to an expandable list view. Adapters inheriting this class should
 * verify that the base implementations of getCombinedChildId and
 * getCombinedGroupId are correct in generating unique IDs from the
 * group/children IDs.
 *
 * OWNERSHIP: same contract as every adapter in the port — instances are
 * borrowed by their views (setAdapter(nullptr) on the view detaches); the
 * observer registry below is value-semantic (AOSP's DataSetObservable). */
class BaseExpandableListAdapter:public ExpandableListAdapter, public HeterogeneousExpandableList{
private:
    /* AOSP `final DataSetObservable mDataSetObservable`
     * (BaseExpandableListAdapter.java:41). Ported with the same registry
     * semantics as Adapter's (duplicate-observing reject, snapshot iterate in
     * reverse registration order — see adapter.cc). */
    std::vector<DataSetObserver> mObservers;
public:
    void registerDataSetObserver(const DataSetObserver& observer) override;
    void unregisterDataSetObserver(const DataSetObserver& observer) override;

    /** @see DataSetObservable#notifyInvalidated (BaseExpandableListAdapter.java:52) */
    void notifyDataSetInvalidated();

    /** @see DataSetObservable#notifyChanged (BaseExpandableListAdapter.java:57) */
    void notifyDataSetChanged();

    /** (BaseExpandableListAdapter.java:62) */
    bool areAllItemsEnabled() const override { return true; }

    /** (BaseExpandableListAdapter.java:66) */
    void onGroupCollapsed(int groupPosition) override { (void)groupPosition; }

    /** (BaseExpandableListAdapter.java:70) */
    void onGroupExpanded(int groupPosition) override { (void)groupPosition; }

    /* Base implementation returns a long (BaseExpandableListAdapter.java:82):
     * bit 0: 1 (child), bits 1-31: lower 31 bits of groupId,
     * bits 32-63: lower 32 bits of the childId. */
    long getCombinedChildId(long groupId, long childId) const override;

    /* Base implementation returns a long (BaseExpandableListAdapter.java:99):
     * bit 0: 0 (group), bits 1-31: lower 31 bits of the groupId. */
    long getCombinedGroupId(long groupId) const override;

    /** (BaseExpandableListAdapter.java:106) */
    bool isEmpty() const override;

    /** (BaseExpandableListAdapter.java:111) — 0 for any position: one child type. */
    int getChildType(int groupPosition, int childPosition) const override {
        (void)groupPosition; (void)childPosition; return 0;
    }

    /** (BaseExpandableListAdapter.java:120) — 1 by default. */
    int getChildTypeCount() const override { return 1; }

    /** (BaseExpandableListAdapter.java:125) — 0 for any position: one group type. */
    int getGroupType(int groupPosition) const override { (void)groupPosition; return 0; }

    /** (BaseExpandableListAdapter.java:134) — 1 by default. */
    int getGroupTypeCount() const override { return 1; }
};

}//namespace

#endif/*__BASE_EXPANDABLE_LIST_ADAPTER_H__*/
