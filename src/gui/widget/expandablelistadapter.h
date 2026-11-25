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
#ifndef __EXPANDABLE_LIST_ADAPTER_H__
#define __EXPANDABLE_LIST_ADAPTER_H__
#include <core/cdroidefs.h>

#include <widget/adapter.h>   // DataSetObserver (value-semantic EventSet idiom)

namespace cdroid{

class View;
class ViewGroup;

/* AOSP android.widget.ExpandableListAdapter (android-36).
 * An adapter that links a ExpandableListView with the underlying data. The
 * implementation of this interface will provide access to the data of the
 * children (categorized by groups), and also instantiate Views for children
 * and groups. */
class CDROID_PUBLIC_API ExpandableListAdapter{
public:
    virtual ~ExpandableListAdapter() = default;

    /** @see Adapter#registerDataSetObserver (ExpandableListAdapter.java:36) */
    virtual void registerDataSetObserver(const DataSetObserver& observer) = 0;

    /** @see Adapter#unregisterDataSetObserver (ExpandableListAdapter.java:43) */
    virtual void unregisterDataSetObserver(const DataSetObserver& observer) = 0;

    /** Gets the number of groups. (ExpandableListAdapter.java:50) */
    virtual int getGroupCount() const = 0;

    /** Gets the number of children in a specified group. (ExpandableListAdapter.java:59) */
    virtual int getChildrenCount(int groupPosition) const = 0;

    /** Gets the data associated with the given group. (ExpandableListAdapter.java:69) */
    virtual void* getGroup(int groupPosition) const = 0;

    /** Gets the data associated with the given child within the given group.
     * (ExpandableListAdapter.java:82) */
    virtual void* getChild(int groupPosition, int childPosition) const = 0;

    /** Gets the ID for the group at the given position. (ExpandableListAdapter.java:97) */
    virtual long getGroupId(int groupPosition) const = 0;

    /** Gets the ID for the given child within the given group. (ExpandableListAdapter.java:113) */
    virtual long getChildId(int groupPosition, int childPosition) const = 0;

    /** Indicates whether the child and group IDs are stable across changes to
     * the underlying data. (ExpandableListAdapter.java:129) */
    virtual bool hasStableIds() const = 0;

    /** Gets a View that displays the given group. (ExpandableListAdapter.java:146) */
    virtual View* getGroupView(int groupPosition, bool isExpanded,
            View* convertView, ViewGroup* parent) = 0;

    /** Gets a View that displays the data for the given child within the
     * given group. (ExpandableListAdapter.java:170) */
    virtual View* getChildView(int groupPosition, int childPosition, bool isLastChild,
            View* convertView, ViewGroup* parent) = 0;

    /** Whether the child at the specified position is selectable. (ExpandableListAdapter.java:188) */
    virtual bool isChildSelectable(int groupPosition, int childPosition) const = 0;

    /** @see ListAdapter#areAllItemsEnabled (ExpandableListAdapter.java:196) */
    virtual bool areAllItemsEnabled() const = 0;

    /** @see ListAdapter#isEmpty (ExpandableListAdapter.java:202) */
    virtual bool isEmpty() const = 0;

    /** Called when a group is expanded. (ExpandableListAdapter.java:208) */
    virtual void onGroupExpanded(int groupPosition) = 0;

    /** Called when a group is collapsed. (ExpandableListAdapter.java:215) */
    virtual void onGroupCollapsed(int groupPosition) = 0;

    /** Gets an ID for a child that is unique across any item (either group or
     * child) that is in this list. (ExpandableListAdapter.java:225) */
    virtual long getCombinedChildId(long groupId, long childId) const = 0;

    /** Gets an ID for a group that is unique across any item (either group or
     * child) that is in this list. (ExpandableListAdapter.java:244) */
    virtual long getCombinedGroupId(long groupId) const = 0;
};

/* AOSP android.widget.HeterogeneousExpandableList (android-36).
 * Additional methods that when implemented make an ExpandableListAdapter take
 * advantage of the Adapter view type mechanism. */
class CDROID_PUBLIC_API HeterogeneousExpandableList{
public:
    virtual ~HeterogeneousExpandableList() = default;

    /** Get the type of group View that will be created by getGroupView.
     * (HeterogeneousExpandableList.java:47) */
    virtual int getGroupType(int groupPosition) const = 0;

    /** Get the type of child View that will be created by getChildView.
     * (HeterogeneousExpandableList.java:63) */
    virtual int getChildType(int groupPosition, int childPosition) const = 0;

    /** Returns the number of types of group Views that will be created by
     * getGroupView. (HeterogeneousExpandableList.java:81) */
    virtual int getGroupTypeCount() const = 0;

    /** Returns the number of types of child Views that will be created by
     * getChildView. (HeterogeneousExpandableList.java:98) */
    virtual int getChildTypeCount() const = 0;
};

}//namespace

#endif/*__EXPANDABLE_LIST_ADAPTER_H__*/
