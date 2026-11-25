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
#include <widget/baseexpandablelistadapter.h>
#include <cdlog.h>

namespace cdroid{

/* AOSP BaseExpandableListAdapter.java:41/52/57 — the observable owns the
 * duplicate-reject, thin-snapshot and reverse-order semantics. */
void BaseExpandableListAdapter::registerDataSetObserver(const DataSetObserver& observer) {
    mObservers.registerObserver(observer);
}

void BaseExpandableListAdapter::unregisterDataSetObserver(const DataSetObserver& observer) {
    mObservers.unregisterObserver(observer);
}

/* AOSP DataSetObservable.notifyInvalidated — snapshot + reverse order (Adapter::notifyDataSetInvalidated). */
void BaseExpandableListAdapter::notifyDataSetInvalidated() {
    mObservers.notifyInvalidated();
}

/* AOSP DataSetObservable.notifyChanged — snapshot + reverse order (Adapter::notifyDataSetChanged). */
void BaseExpandableListAdapter::notifyDataSetChanged() {
    mObservers.notifyChanged();
}

/* BaseExpandableListAdapter.java:80:
 * return 0x8000000000000000L | ((groupId & 0x7FFFFFFF) << 32) | (childId & 0xFFFFFFFF); */
long BaseExpandableListAdapter::getCombinedChildId(long groupId, long childId) const {
    return (long)0x8000000000000000ULL
            | (((uint64_t)(groupId & 0x7FFFFFFF)) << 32)
            | ((uint64_t)childId & 0xFFFFFFFFULL);
}

/* BaseExpandableListAdapter.java:103:
 * return (groupId & 0x7FFFFFFF) << 32; */
long BaseExpandableListAdapter::getCombinedGroupId(long groupId) const {
    return (((uint64_t)(groupId & 0x7FFFFFFF)) << 32);
}

/* BaseExpandableListAdapter.java:106 */
bool BaseExpandableListAdapter::isEmpty() const {
    return getGroupCount() == 0;
}

}//namespace
