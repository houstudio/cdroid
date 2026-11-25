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
#ifndef __EXPANDABLE_LIST_VIEW_H__
#define __EXPANDABLE_LIST_VIEW_H__
#include <core/cdroidefs.h>

#include <widget/listview.h>
#include <widget/expandablelistadapter.h>
#include <widget/expandablelistconnector.h>

#include <cstdint>
#include <functional>
#include <vector>

namespace cdroid{

class Drawable;

/* AOSP android.widget.ExpandableListView (android-36) — a view that shows
 * items in a vertically scrolling two-level list. This differs from the
 * ListView by allowing two levels: groups which can individually be expanded
 * to show its children. The items come from the ExpandableListAdapter
 * associated with this view.
 *
 * OWNERSHIP: the ExpandableListAdapter is BORROWED (caller-owned;
 * setAdapter(nullptr) detaches); the internal ExpandableListConnector is OWNED
 * by this view (AOSP GC). */
class CDROID_PUBLIC_API ExpandableListView:public ListView{
public:
    /** The packed position represents a group. (ExpandableListView.java:92) */
    static constexpr int PACKED_POSITION_TYPE_GROUP = 0;

    /** The packed position represents a child. (ExpandableListView.java:97) */
    static constexpr int PACKED_POSITION_TYPE_CHILD = 1;

    /** The packed position represents a neither/null/no preference. (ExpandableListView.java:102) */
    static constexpr int PACKED_POSITION_TYPE_NULL = 2;

    /** The value for a packed position that represents neither/null/no
     * preference. This value is not otherwise possible since a group type
     * (first bit 0) should not have a child position filled.
     * (ExpandableListView.java:109) */
    /* Packed positions use bits up to 63 (group/type), and AOSP's long is
     * ALWAYS 64-bit — the C++ surface must ride int64_t, never long (LP32
     * targets like AD102 have a 32-bit long; same debt family as
     * view/inputevent.h NS_PER_MS). */
    static constexpr int64_t PACKED_POSITION_VALUE_NULL = 0x00000000FFFFFFFF;

    /**
     * Denotes when a child indicator should inherit this bound from the
     * generic indicator bounds (ExpandableListView.java:181)
     */
    static constexpr int CHILD_INDICATOR_INHERIT = -1;

    /* --- Single-callback listeners (the port's DECLARE_UIEVENT idiom; the
     * AOSP inner interfaces collapse to std::function typedefs). --- */

    /** Used for being notified when a group is collapsed
     * (ExpandableListView.java:801) — onGroupCollapse(groupPosition). */
    using OnGroupCollapseListener = std::function<void(int groupPosition)>;

    /** Used for being notified when a group is expanded
     * (ExpandableListView.java:820) — onGroupExpand(groupPosition). */
    using OnGroupExpandListener = std::function<void(int groupPosition)>;

    /** Callback to be invoked when a group in this expandable list has been
     * clicked (ExpandableListView.java:842) — onGroupClick(parent, v,
     * groupPosition, id); return true if the click was handled. */
    using OnGroupClickListener = std::function<bool(ExpandableListView& parent, View* v,
            int groupPosition, long id)>;

    /** Callback to be invoked when a child in this expandable list has been
     * clicked (ExpandableListView.java:868) — onChildClick(parent, v,
     * groupPosition, childPosition, id); return true if the click was handled. */
    using OnChildClickListener = std::function<bool(ExpandableListView& parent, View* v,
            int groupPosition, int childPosition, long id)>;

    /** Extra menu information specific to an ExpandableListView provided to
     * the OnCreateContextMenuListener callback when a context menu is brought
     * up for this AdapterView. (ExpandableListView.java:1290) */
    class CDROID_PUBLIC_API ExpandableListContextMenuInfo:public ContextMenuInfo{
    public:
        ExpandableListContextMenuInfo(View* targetView, int64_t packedPosition, long id);

        /** The view for which the context menu is being displayed. This will
         * be one of the children Views of this ExpandableListView. */
        View* targetView;

        /** The packed position in the list represented by the adapter for
         * which the context menu is being displayed. Use getPackedPositionType,
         * getPackedPositionChild, and getPackedPositionGroup to unpack this. */
        int64_t packedPosition;

        /** The ID of the item (group or child) for which the context menu is
         * being displayed. */
        long id;
    };

    /* AOSP SavedState (ExpandableListView.java:1320) — extends BaseSavedState
     * (View::BaseSavedState here: the port's ListView has no SavedState layer,
     * same base AbsSpinner::SavedState uses). Owns its GroupMetadata copies:
     * AOSP aliases the connector's live list (GC); the port deep-copies (see
     * ExpandableListConnector::getExpandedGroupMetadataList). */
    class CDROID_PUBLIC_API SavedState:public View::BaseSavedState{
    public:
        std::vector<ExpandableListConnector::GroupMetadata*> expandedGroupMetadataList;

        /** Constructor called from onSaveInstanceState (ExpandableListView.java:1326) */
        SavedState(Parcelable* superState,
                std::vector<ExpandableListConnector::GroupMetadata*> expandedGroupMetadataList);

        /** Constructor called from a restored Parcel (ExpandableListView.java:1336) */
        SavedState(Parcel& in);

        ~SavedState() override;

        void writeToParcel(Parcel& out, int flags) override;
    };

    ExpandableListView(Context* context);                                                // :229
    ExpandableListView(Context* context, const AttributeSet* attrs);                     // :233
    ExpandableListView(Context* context, const AttributeSet* attrs, int defStyleAttr);   // :237
    ~ExpandableListView() override;

    /** Sets the drawable that will be drawn adjacent to every child in the
     * list. (ExpandableListView.java:527) */
    void setChildDivider(Drawable* childDivider);

    /** This overloaded method should not be used, instead use
     * setAdapter(ExpandableListAdapter*). (ExpandableListView.java:564) */
    void setAdapter(Adapter* adapter) override;

    /** This method should not be used, use getExpandableListAdapter().
     * (ExpandableListView.java:574) */
    Adapter* getAdapter() override;

    /** (ExpandableListView.java:592) */
    void setOnItemClickListener(const AdapterView::OnItemClickListener& l) override;

    /** Sets the adapter that provides data to this view. (ExpandableListView.java:600) */
    void setAdapter(ExpandableListAdapter* adapter);

    /** Gets the adapter that provides data to this view. (ExpandableListView.java:619) */
    ExpandableListAdapter* getExpandableListAdapter();

    /** (ExpandableListView.java:655) */
    bool performItemClick(View& v, int position, long id) override;

    /** This will either expand/collapse groups (if a group was clicked) or
     * pass on the click to the proper child (if a child was clicked).
     * (ExpandableListView.java:679) */
    bool handleItemClick(View* v, int position, long id);

    /** Expand a group in the grouped list view (ExpandableListView.java:748) */
    bool expandGroup(int groupPos);

    /** Expand a group in the grouped list view (ExpandableListView.java:760) */
    bool expandGroup(int groupPos, bool animate);

    /** Collapse a group in the grouped list view (ExpandableListView.java:790) */
    bool collapseGroup(int groupPos);

    void setOnGroupCollapseListener(const OnGroupCollapseListener& onGroupCollapseListener); // :814
    void setOnGroupExpandListener(const OnGroupExpandListener& onGroupExpandListener);       // :833
    void setOnGroupClickListener(const OnGroupClickListener& onGroupClickListener);           // :860
    void setOnChildClickListener(const OnChildClickListener& onChildClickListener);           // :888

    /** Converts a flat list position to a group and/or child position
     * (represented in a packed position). (ExpandableListView.java:906) */
    int64_t getExpandableListPosition(int flatListPosition);

    /** Converts a group and/or child position to a flat list position.
     * (ExpandableListView.java:929) */
    int getFlatListPosition(int64_t packedPosition);

    /** Gets the position of the currently selected group or child (along with
     * its type). (ExpandableListView.java:947) */
    int64_t getSelectedPosition();

    /** Gets the ID of the currently selected group or child. (ExpandableListView.java:961) */
    long getSelectedId();

    /** Sets the selection to the specified group. (ExpandableListView.java:980) */
    void setSelectedGroup(int groupPosition);

    /** Sets the selection to the specified child. (ExpandableListView.java:1001) */
    bool setSelectedChild(int groupPosition, int childPosition, bool shouldExpandGroup);

    /** Whether the given group is currently expanded. (ExpandableListView.java:1037) */
    bool isGroupExpanded(int groupPosition);

    /** Gets the type of a packed position. (ExpandableListView.java:1050) */
    static int getPackedPositionType(int64_t packedPosition);

    /** Gets the group position from a packed position. (ExpandableListView.java:1069) */
    static int getPackedPositionGroup(int64_t packedPosition);

    /** Gets the child position from a packed position. (ExpandableListView.java:1088) */
    static int getPackedPositionChild(int64_t packedPosition);

    /** Returns the packed position representation of a child's position.
     * (ExpandableListView.java:1114) */
    static int64_t getPackedPositionForChild(int groupPosition, int childPosition);

    /** Returns the packed position representation of a group's position.
     * (ExpandableListView.java:1128) */
    static int64_t getPackedPositionForGroup(int groupPosition);

    /** Sets the indicator to be drawn next to a child. (ExpandableListView.java:1197) */
    void setChildIndicator(Drawable* childIndicator);

    /** Sets the drawing bounds for the child indicator. (ExpandableListView.java:1212) */
    void setChildIndicatorBounds(int left, int right);

    /** Sets the relative drawing bounds for the child indicator. (ExpandableListView.java:1229) */
    void setChildIndicatorBoundsRelative(int start, int end);

    /** Sets the indicator to be drawn next to a group. (ExpandableListView.java:1243) */
    void setGroupIndicator(Drawable* groupIndicator);

    /** Sets the drawing bounds for the indicators. (ExpandableListView.java:1261) */
    void setIndicatorBounds(int left, int right);

    /** Sets the relative drawing bounds for the indicators. (ExpandableListView.java:1278) */
    void setIndicatorBoundsRelative(int start, int end);

    Parcelable* onSaveInstanceState() override;              // :1361
    void onRestoreInstanceState(Parcelable& state) override; // :1368

    std::string getAccessibilityClassName() const override;  // :1383

    void onInitializeAccessibilityNodeInfoForItem(View* view, int position,
            AccessibilityNodeInfo& info) override;           // :1155

protected:
    void onRtlPropertiesChanged(int layoutDirection) override;  // :305
    void dispatchDraw(Canvas& canvas) override;                  // :360

    /* AOSP override of ListView#drawDivider (ExpandableListView.java:532).
     * TODO(fidelity): ListView::drawDivider (widget/listview.h) is NOT
     * virtual in the port, so this shadow never runs from
     * ListView::dispatchDraw — child dividers currently draw as the plain
     * group divider. Making ListView::drawDivider virtual + adding
     * `override` here lights this up unchanged. */
    void drawDivider(Canvas& canvas, const Rect& bounds, int childIndex) override;

    /* AOSP override of AdapterView/AbsListView#createContextMenuInfo
     * (ExpandableListView.java:1135). AbsListView::createContextMenuInfo is
     * virtual now (signature-fidelity fix landed with this port) — long
     * press yields the expandable info through the real dispatch path. */
    ContextMenuInfo* createContextMenuInfo(View* view, int flatListPosition, long id) override;

private:
    /** The mask (in packed position representation) for the child (ExpandableListView.java:112) */
    static constexpr int64_t PACKED_POSITION_MASK_CHILD = 0x00000000FFFFFFFF;

    /** The mask (in packed position representation) for the group (ExpandableListView.java:115) */
    static constexpr int64_t PACKED_POSITION_MASK_GROUP = (int64_t)0x7FFFFFFF00000000ULL;

    /** The mask (in packed position representation) for the type (ExpandableListView.java:118) */
    static constexpr int64_t PACKED_POSITION_MASK_TYPE = (int64_t)0x8000000000000000ULL;

    /** The shift amount (in packed position representation) for the group (ExpandableListView.java:121) */
    static constexpr int64_t PACKED_POSITION_SHIFT_GROUP = 32;

    /** The shift amount (in packed position representation) for the type (ExpandableListView.java:124) */
    static constexpr int64_t PACKED_POSITION_SHIFT_TYPE = 63;

    /** The mask (in integer child position representation) for the child (ExpandableListView.java:127) */
    static constexpr int64_t PACKED_POSITION_INT_MASK_CHILD = 0xFFFFFFFF;

    /** The mask (in integer group position representation) for the group (ExpandableListView.java:130) */
    static constexpr int64_t PACKED_POSITION_INT_MASK_GROUP = 0x7FFFFFFF;

    /** Denotes an undefined value for an indicator (ExpandableListView.java:186) */
    static constexpr int INDICATOR_UNDEFINED = -2;

    /** Serves as the glue/translator between a ListView and an
     * ExpandableListView (ExpandableListView.java:134) — OWNED. */
    ExpandableListConnector* mConnector = nullptr;

    /** Gives us Views through group+child positions (ExpandableListView.java:137) — BORROWED. */
    ExpandableListAdapter* mAdapter = nullptr;

    /** Left bound for drawing the indicator. (ExpandableListView.java:141) */
    int mIndicatorLeft = 0;

    /** Right bound for drawing the indicator. (ExpandableListView.java:145) */
    int mIndicatorRight = 0;

    /** Start bound for drawing the indicator. (ExpandableListView.java:148) */
    int mIndicatorStart = 0;

    /** End bound for drawing the indicator. (ExpandableListView.java:151) */
    int mIndicatorEnd = 0;

    /** Left bound for drawing the indicator of a child. Value of
     * CHILD_INDICATOR_INHERIT means use mIndicatorLeft. (ExpandableListView.java:157) */
    int mChildIndicatorLeft = 0;

    /** Right bound for drawing the indicator of a child. Value of
     * CHILD_INDICATOR_INHERIT means use mIndicatorRight. (ExpandableListView.java:162) */
    int mChildIndicatorRight = 0;

    /** Start bound for drawing the indicator of a child. Value of
     * CHILD_INDICATOR_INHERIT means use mIndicatorStart. (ExpandableListView.java:167) */
    int mChildIndicatorStart = 0;

    /** End bound for drawing the indicator of a child. Value of
     * CHILD_INDICATOR_INHERIT means use mIndicatorEnd. (ExpandableListView.java:172) */
    int mChildIndicatorEnd = 0;

    /** The indicator drawn next to a group. (ExpandableListView.java:190) — OWNED. */
    Drawable* mGroupIndicator = nullptr;

    /** The indicator drawn next to a child. (ExpandableListView.java:193) — OWNED. */
    Drawable* mChildIndicator = nullptr;

    /** Drawable to be used as a divider when it is adjacent to any children
     * (ExpandableListView.java:224) — OWNED. */
    Drawable* mChildDivider = nullptr;

    /** Bounds of the indicator to be drawn (ExpandableListView.java:227) */
    Rect mIndicatorRect;

    OnGroupCollapseListener mOnGroupCollapseListener;   // :812
    OnGroupExpandListener mOnGroupExpandListener;       // :831
    OnGroupClickListener mOnGroupClickListener;         // :858
    OnChildClickListener mOnChildClickListener;         // :886

    /** Return true if we are in RTL compatibility mode (either before Jelly
     * Bean MR1 or RTL not supported) (ExpandableListView.java:293) */
    bool isRtlCompatibilityMode() const;

    /** Return true if the application tag in the AndroidManifest has set
     * "supportRtl" to true (ExpandableListView.java:301) */
    bool hasRtlSupport() const;

    /** Resolve start/end indicator. start/end indicator always takes
     * precedence over left/right indicator when defined. (ExpandableListView.java:314) */
    void resolveIndicator();

    /** Resolve start/end child indicator. (ExpandableListView.java:340) */
    void resolveChildIndicator();

    /** Gets the indicator for the item at the given position. If the indicator
     * is stateful, the state will be given to the indicator.
     * (ExpandableListView.java:487) */
    Drawable* getIndicator(ExpandableListConnector::PositionMetadata& pos);

    /** (ExpandableListView.java:627) */
    bool isHeaderOrFooterPosition(int position) const;

    /** (ExpandableListView.java:639) */
    int getFlatPositionForConnector(int flatListPosition) const;

    /** (ExpandableListView.java:650) */
    int getAbsoluteFlatPosition(int flatListPosition) const;

    /** Gets the ID of the group or child at the given position.
     * (ExpandableListView.java:1182) */
    long getChildOrGroupId(const ExpandableListPosition& position) const;
};

}//namespace

#endif/*__EXPANDABLE_LIST_VIEW_H__*/
