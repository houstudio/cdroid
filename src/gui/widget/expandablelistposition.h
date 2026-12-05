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
#ifndef __EXPANDABLE_LIST_POSITION_H__
#define __EXPANDABLE_LIST_POSITION_H__
#include <core/cdroidefs.h>

#include <cstdint>
#include <mutex>
#include <vector>

namespace cdroid{

/* AOSP android.widget.ExpandableListPosition (package-private, android-36).
 * Ported as a plain cdroid class (no package visibility in C++).
 *
 * POOLING: objects come from obtain() and go back with recycle(); the pool is
 * capped at MAX_POOL_SIZE. Objects sitting IN THE POOL are never deleted; an
 * object recycled while the pool is full is deleted (the GC stand-in for
 * AOSP's "dropped for garbage"). Only heap objects returned by obtain() may
 * be recycled (same contract as AOSP's "Do not call this unless you obtained
 * this via obtain()"). */
class CDROID_PUBLIC_API ExpandableListPosition {
private:
    static constexpr int MAX_POOL_SIZE = 5;
    /* Pool storage lives in the .cc as an intentionally NEVER-destroyed
     * function-static (see expandablelistposition.cc); sPoolLock guards it. */
    static std::mutex sPoolLock;

    void resetState();
    ExpandableListPosition();
public:
    /** This data type represents a child position (ExpandableListPosition.java:34) */
    static constexpr int CHILD = 1;

    /** This data type represents a group position (ExpandableListPosition.java:39) */
    static constexpr int GROUP = 2;

    /** The position of either the group being referred to, or the parent
     * group of the child being referred to (ExpandableListPosition.java:46) */
    int groupPos = 0;

    /** The position of the child within its parent group (ExpandableListPosition.java:52) */
    int childPos = 0;

    /** The position of the item in the flat list (optional, used internally
     * when the corresponding flat list position for the group or child is
     * known) (ExpandableListPosition.java:57) */
    int flatListPos = 0;

    /** What type of position this ExpandableListPosition represents (ExpandableListPosition.java:63) */
    int type = 0;

    /* Packed positions ride int64_t (AOSP long is always 64-bit; a C++ long
     * is 32-bit on LP32 targets) — see ExpandableListView::PACKED_POSITION_VALUE_NULL. */
    int64_t getPackedPosition() const;

    static ExpandableListPosition* obtainGroupPosition(int groupPosition);
    static ExpandableListPosition* obtainChildPosition(int groupPosition, int childPosition);
    /* Returns nullptr for PACKED_POSITION_VALUE_NULL (the Java null return). */
    static ExpandableListPosition* obtainPosition(int64_t packedPosition);
    static ExpandableListPosition* obtain(int type, int groupPos, int childPos, int flatListPos);

    /** Do not call this unless you obtained this via obtain().
     * PositionMetadata will handle recycling its own children. */
    void recycle();

private:
    static ExpandableListPosition* getRecycledOrCreate();
};

}//namespace

#endif/*__EXPANDABLE_LIST_POSITION_H__*/
