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
#include <widget/simpleexpandablelistadapter.h>
#include <widget/textview.h>

#include <stdexcept>

namespace cdroid{

/* SimpleExpandableListAdapter.java:90 — delegates to the full ctor with
 * groupLayout/childLayout for both states. */
SimpleExpandableListAdapter::SimpleExpandableListAdapter(Context* context,
        const std::vector<GroupMap>& groupData, int groupLayout,
        const std::vector<std::string>& groupFrom, const std::vector<int>& groupTo,
        const std::vector<std::vector<GroupMap>>& childData,
        int childLayout, const std::vector<std::string>& childFrom,
        const std::vector<int>& childTo)
    :SimpleExpandableListAdapter(context, groupData, groupLayout, groupLayout,
            groupFrom, groupTo, childData, childLayout, childLayout, childFrom, childTo) {
}

/* SimpleExpandableListAdapter.java:138 — delegates to the full ctor with
 * childLayout for both child states. */
SimpleExpandableListAdapter::SimpleExpandableListAdapter(Context* context,
        const std::vector<GroupMap>& groupData, int expandedGroupLayout,
        int collapsedGroupLayout, const std::vector<std::string>& groupFrom,
        const std::vector<int>& groupTo,
        const std::vector<std::vector<GroupMap>>& childData,
        int childLayout, const std::vector<std::string>& childFrom,
        const std::vector<int>& childTo)
    :SimpleExpandableListAdapter(context, groupData, expandedGroupLayout,
            collapsedGroupLayout, groupFrom, groupTo, childData, childLayout,
            childLayout, childFrom, childTo) {
}

/* SimpleExpandableListAdapter.java:192 */
SimpleExpandableListAdapter::SimpleExpandableListAdapter(Context* context,
        const std::vector<GroupMap>& groupData, int expandedGroupLayout,
        int collapsedGroupLayout, const std::vector<std::string>& groupFrom,
        const std::vector<int>& groupTo,
        const std::vector<std::vector<GroupMap>>& childData,
        int childLayout, int lastChildLayout,
        const std::vector<std::string>& childFrom, const std::vector<int>& childTo) {
    mGroupData = groupData;
    mExpandedGroupLayout = expandedGroupLayout;
    mCollapsedGroupLayout = collapsedGroupLayout;
    mGroupFrom = groupFrom;
    mGroupTo = groupTo;

    mChildData = childData;
    mChildLayout = childLayout;
    mLastChildLayout = lastChildLayout;
    mChildFrom = childFrom;
    mChildTo = childTo;

    mInflater = LayoutInflater::from(context);
}

/* SimpleExpandableListAdapter.java:213 */
void* SimpleExpandableListAdapter::getChild(int groupPosition, int childPosition) const {
    return const_cast<void*>(static_cast<const void*>(&mChildData.at(groupPosition).at(childPosition)));
}

/* SimpleExpandableListAdapter.java:217 */
long SimpleExpandableListAdapter::getChildId(int groupPosition, int childPosition) const {
    (void)groupPosition;
    return childPosition;
}

/* SimpleExpandableListAdapter.java:221 */
View* SimpleExpandableListAdapter::getChildView(int groupPosition, int childPosition,
        bool isLastChild, View* convertView, ViewGroup* parent) {
    View* v;
    const bool inflated = (convertView == nullptr);
    if (inflated) {
        v = newChildView(isLastChild, parent);
    } else {
        v = convertView;
    }
    try {
        bindView(v, mChildData.at(groupPosition).at(childPosition), mChildFrom, mChildTo);
    } catch (...) {
        /* AOSP inflates BEFORE the data access throws too, but Java's GC
         * reclaims the orphaned row. C++ GC substitute: adopt-and-delete the
         * row WE inflated (a caller's convertView stays caller-owned) before
         * rethrowing — same observable exception, no definite leak. */
        if (inflated) delete v;
        throw;
    }
    return v;
}

/* SimpleExpandableListAdapter.java:239 */
View* SimpleExpandableListAdapter::newChildView(bool isLastChild, ViewGroup* parent) {
    return mInflater->inflate((isLastChild) ? mLastChildLayout : mChildLayout, parent, false);
}

/* SimpleExpandableListAdapter.java:243. AOSP's `(TextView) view.findViewById`
 * throws ClassCastException for a non-TextView view — translated explicitly
 * (the port's runtime_error stands in, same as ArrayAdapter). A missing key in
 * the data map maps to the empty string (the port's null-CharSequence analog). */
void SimpleExpandableListAdapter::bindView(View* view, const GroupMap& data,
        const std::vector<std::string>& from, const std::vector<int>& to) {
    const size_t len = to.size();

    for (size_t i = 0; i < len; i++) {
        View* found = view->findViewById(to[i]);
        TextView* v = nullptr;
        if (found != nullptr) {
            v = dynamic_cast<TextView*>(found);
            if (v == nullptr) {
                throw std::runtime_error(
                        "SimpleExpandableListAdapter: view to bind is not a TextView");
            }
        }
        if (v != nullptr) {
            auto it = data.find(from[i]);
            v->setText((it != data.end()) ? it->second : std::string());
        }
    }
}

/* SimpleExpandableListAdapter.java:254 */
int SimpleExpandableListAdapter::getChildrenCount(int groupPosition) const {
    return (int)mChildData.at(groupPosition).size();
}

/* SimpleExpandableListAdapter.java:258 */
void* SimpleExpandableListAdapter::getGroup(int groupPosition) const {
    return const_cast<void*>(static_cast<const void*>(&mGroupData.at(groupPosition)));
}

/* SimpleExpandableListAdapter.java:262 */
int SimpleExpandableListAdapter::getGroupCount() const {
    return (int)mGroupData.size();
}

/* SimpleExpandableListAdapter.java:266 */
long SimpleExpandableListAdapter::getGroupId(int groupPosition) const {
    return groupPosition;
}

/* SimpleExpandableListAdapter.java:270 */
View* SimpleExpandableListAdapter::getGroupView(int groupPosition, bool isExpanded,
        View* convertView, ViewGroup* parent) {
    View* v;
    const bool inflated = (convertView == nullptr);
    if (inflated) {
        v = newGroupView(isExpanded, parent);
    } else {
        v = convertView;
    }
    try {
        bindView(v, mGroupData.at(groupPosition), mGroupFrom, mGroupTo);
    } catch (...) {
        /* See getChildView: adopt-and-delete the row we inflated, rethrow. */
        if (inflated) delete v;
        throw;
    }
    return v;
}

/* SimpleExpandableListAdapter.java:288 */
View* SimpleExpandableListAdapter::newGroupView(bool isExpanded, ViewGroup* parent) {
    return mInflater->inflate((isExpanded) ? mExpandedGroupLayout : mCollapsedGroupLayout,
            parent, false);
}

/* SimpleExpandableListAdapter.java:293 */
bool SimpleExpandableListAdapter::isChildSelectable(int groupPosition, int childPosition) const {
    (void)groupPosition; (void)childPosition;
    return true;
}

/* SimpleExpandableListAdapter.java:297 */
bool SimpleExpandableListAdapter::hasStableIds() const {
    return true;
}

}//namespace
