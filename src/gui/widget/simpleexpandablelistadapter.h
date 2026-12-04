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
#ifndef __SIMPLE_EXPANDABLE_LIST_ADAPTER_H__
#define __SIMPLE_EXPANDABLE_LIST_ADAPTER_H__
#include <core/cdroidefs.h>

#include <widget/baseexpandablelistadapter.h>
#include <view/layoutinflater.h>

#include <map>
#include <string>
#include <vector>

namespace cdroid{

/* AOSP android.widget.SimpleExpandableListAdapter (android-36).
 * An easy adapter to map static data to group and child views defined in an
 * XML file. You can separately specify the data backing the group as a List of
 * Maps. Each entry in the ArrayList corresponds to one group in the expandable
 * list. The Maps contain the data for each row. You also specify an XML file
 * that defines the views used to display a group, and a mapping from keys in
 * the Map to specific views. This process is similar for a child, except it is
 * one-level deeper so the data backing is specified as a List<List<Map>>,
 * where the first List corresponds to the group of the child, the second List
 * corresponds to the position of the child within the group, and finally the
 * Map holds the data for that particular child.
 *
 * DATA: AOSP keeps the caller's List references; the port copies the data into
 * owned vectors (the established ArrayAdapter data-adapter convention — a
 * caller's local test list need not outlive the adapter). */
class CDROID_PUBLIC_API SimpleExpandableListAdapter:public BaseExpandableListAdapter{
public:
    using GroupMap = std::map<std::string, std::string>;   // AOSP Map<String, ?>

    SimpleExpandableListAdapter(Context* context,
            const std::vector<GroupMap>& groupData, int groupLayout,
            const std::vector<std::string>& groupFrom, const std::vector<int>& groupTo,
            const std::vector<std::vector<GroupMap>>& childData,
            int childLayout, const std::vector<std::string>& childFrom,
            const std::vector<int>& childTo);

    SimpleExpandableListAdapter(Context* context,
            const std::vector<GroupMap>& groupData, int expandedGroupLayout,
            int collapsedGroupLayout, const std::vector<std::string>& groupFrom,
            const std::vector<int>& groupTo,
            const std::vector<std::vector<GroupMap>>& childData,
            int childLayout, const std::vector<std::string>& childFrom,
            const std::vector<int>& childTo);

    SimpleExpandableListAdapter(Context* context,
            const std::vector<GroupMap>& groupData, int expandedGroupLayout,
            int collapsedGroupLayout, const std::vector<std::string>& groupFrom,
            const std::vector<int>& groupTo,
            const std::vector<std::vector<GroupMap>>& childData,
            int childLayout, int lastChildLayout,
            const std::vector<std::string>& childFrom, const std::vector<int>& childTo);

    void* getChild(int groupPosition, int childPosition) const override;   // :213

    long getChildId(int groupPosition, int childPosition) const override;  // :217

    View* getChildView(int groupPosition, int childPosition, bool isLastChild,
            View* convertView, ViewGroup* parent) override;                // :221

    /** Instantiates a new View for a child. (SimpleExpandableListAdapter.java:239) */
    View* newChildView(bool isLastChild, ViewGroup* parent);

    int getChildrenCount(int groupPosition) const override;                // :254

    void* getGroup(int groupPosition) const override;                      // :258

    int getGroupCount() const override;                                    // :262

    long getGroupId(int groupPosition) const override;                     // :266

    View* getGroupView(int groupPosition, bool isExpanded, View* convertView,
            ViewGroup* parent) override;                                   // :270

    /** Instantiates a new View for a group. (SimpleExpandableListAdapter.java:288) */
    View* newGroupView(bool isExpanded, ViewGroup* parent);

    bool isChildSelectable(int groupPosition, int childPosition) const override; // :293

    bool hasStableIds() const override;                                    // :297

private:
    void bindView(View* view, const GroupMap& data,
            const std::vector<std::string>& from, const std::vector<int>& to);

    std::vector<GroupMap> mGroupData;
    int mExpandedGroupLayout = 0;
    int mCollapsedGroupLayout = 0;
    std::vector<std::string> mGroupFrom;
    std::vector<int> mGroupTo;

    std::vector<std::vector<GroupMap>> mChildData;
    int mChildLayout = 0;
    int mLastChildLayout = 0;
    std::vector<std::string> mChildFrom;
    std::vector<int> mChildTo;

    LayoutInflater* mInflater = nullptr;   // LayoutInflater::from(context) — borrowed
};

}//namespace

#endif/*__SIMPLE_EXPANDABLE_LIST_ADAPTER_H__*/
