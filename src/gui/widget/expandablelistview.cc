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
#include <widget/expandablelistview.h>
#include <core/cdroidefs.h>   // CDROID_PUBLIC_API (internal_R.h is this TU's first cdroid header)
#include <widget/internal_R.h>
#include <core/cdroidefs.h>   // CDROID_PUBLIC_API (framework_styleable.h is this TU's first cdroid header)
#include <widget/framework_styleable.h>
#include <view/soundeffectconstants.h>
#include <view/accessibility/accessibilityevent.h>
#include <view/accessibility/accessibilitynodeinfo.h>
#include <drawable/drawable.h>
#include <porting/cdlog.h>

#include <algorithm>
#include <cstdint>
#include <stdexcept>

namespace cdroid{
using namespace cdroid::internal;

DECLARE_WIDGET(ExpandableListView);

/* AOSP private static final state sets (ExpandableListView.java:195-220) —
 * file-scope in the port (private to this TU, the C++ analog of
 * private-to-the-class). */
static const std::vector<int> EMPTY_STATE_SET = {};

/** State indicating the group is expanded. */
static const std::vector<int> GROUP_EXPANDED_STATE_SET = { R::attr::state_expanded };

/** State indicating the group is empty (has no children). */
static const std::vector<int> GROUP_EMPTY_STATE_SET = { R::attr::state_empty };

/** State indicating the group is expanded and empty (has no children). */
static const std::vector<int> GROUP_EXPANDED_EMPTY_STATE_SET =
        { R::attr::state_expanded, R::attr::state_empty };

/** States for the group where the 0th bit is expanded and 1st bit is empty. */
static const std::vector<std::vector<int>> GROUP_STATE_SETS = {
     EMPTY_STATE_SET,               // 00
     GROUP_EXPANDED_STATE_SET,      // 01
     GROUP_EMPTY_STATE_SET,         // 10
     GROUP_EXPANDED_EMPTY_STATE_SET // 11
};

/** State indicating the child is the last within its group. */
static const std::vector<int> CHILD_LAST_STATE_SET = { R::attr::state_last };

/* ExpandableListView.java:229 */
ExpandableListView::ExpandableListView(Context* context)
    :ExpandableListView(context, nullptr){
}

/* ExpandableListView.java:233 — the 2-arg ctor injects the class style
 * constant (the port's defStyle-delegation contract). */
ExpandableListView::ExpandableListView(Context* context, const AttributeSet* attrs)
    :ExpandableListView(context, attrs, R::attr::expandableListViewStyle){
}

/* ExpandableListView.java:237 */
ExpandableListView::ExpandableListView(Context* context, const AttributeSet* attrs, int defStyleAttr)
    :ListView(context, attrs, defStyleAttr) {

    auto a = context->obtainStyledAttributes(attrs,
            R::styleable::ExpandableListView, defStyleAttr, 0);

    mGroupIndicator = a->getDrawable(R::styleable::ExpandableListView_groupIndicator);
    mChildIndicator = a->getDrawable(R::styleable::ExpandableListView_childIndicator);
    mIndicatorLeft = a->getDimensionPixelSize(
            R::styleable::ExpandableListView_indicatorLeft, 0);
    mIndicatorRight = a->getDimensionPixelSize(
            R::styleable::ExpandableListView_indicatorRight, 0);
    if (mIndicatorRight == 0 && mGroupIndicator != nullptr) {
        mIndicatorRight = mIndicatorLeft + mGroupIndicator->getIntrinsicWidth();
    }
    mChildIndicatorLeft = a->getDimensionPixelSize(
            R::styleable::ExpandableListView_childIndicatorLeft,
            CHILD_INDICATOR_INHERIT);
    mChildIndicatorRight = a->getDimensionPixelSize(
            R::styleable::ExpandableListView_childIndicatorRight,
            CHILD_INDICATOR_INHERIT);
    mChildDivider = a->getDrawable(
            R::styleable::ExpandableListView_childDivider);

    if (!isRtlCompatibilityMode()) {
        mIndicatorStart = a->getDimensionPixelSize(
                R::styleable::ExpandableListView_indicatorStart,
                INDICATOR_UNDEFINED);
        mIndicatorEnd = a->getDimensionPixelSize(
                R::styleable::ExpandableListView_indicatorEnd,
                INDICATOR_UNDEFINED);

        mChildIndicatorStart = a->getDimensionPixelSize(
                R::styleable::ExpandableListView_childIndicatorStart,
                CHILD_INDICATOR_INHERIT);
        mChildIndicatorEnd = a->getDimensionPixelSize(
                R::styleable::ExpandableListView_childIndicatorEnd,
                CHILD_INDICATOR_INHERIT);
    }

    /* AOSP a.recycle() — the port's TypedArray is a unique_ptr; it frees itself. */
}

ExpandableListView::~ExpandableListView() {
    /* Port-only teardown (AOSP GC): the connector is ours; the header wrap
     * (if any) is freed by ~ListView, which wraps but never owns the
     * connector. Bases never deref mAdapter after this point. */
    delete mConnector;
    mConnector = nullptr;
    mAdapter = nullptr;
    delete mGroupIndicator;
    delete mChildIndicator;
    delete mChildDivider;
}

/* ExpandableListView.java:293. AOSP checks targetSdkVersion < JB_MR1 or no RTL
 * support in the manifest; CDROID has no target-SDK/manifest surface, so the
 * port default is the MODERN behavior (>= JB MR1 with RTL support) — same
 * stance as the other target-SDK-gated branches in the port (e.g.
 * AnimatorSet's isPreO = false). */
bool ExpandableListView::isRtlCompatibilityMode() const {
    return false;
}

/* ExpandableListView.java:301. Same reasoning: no manifest supportRtl flag —
 * default true (modern behavior). */
bool ExpandableListView::hasRtlSupport() const {
    return true;
}

/* ExpandableListView.java:305 */
void ExpandableListView::onRtlPropertiesChanged(int layoutDirection) {
    resolveIndicator();
    resolveChildIndicator();
}

/* ExpandableListView.java:314 */
void ExpandableListView::resolveIndicator() {
    const bool layoutRtl = isLayoutRtl();
    if (layoutRtl) {
        if (mIndicatorStart >= 0) {
            mIndicatorRight = mIndicatorStart;
        }
        if (mIndicatorEnd >= 0) {
            mIndicatorLeft = mIndicatorEnd;
        }
    } else {
        if (mIndicatorStart >= 0) {
            mIndicatorLeft = mIndicatorStart;
        }
        if (mIndicatorEnd >= 0) {
            mIndicatorRight = mIndicatorEnd;
        }
    }
    if (mIndicatorRight == 0 && mGroupIndicator != nullptr) {
        mIndicatorRight = mIndicatorLeft + mGroupIndicator->getIntrinsicWidth();
    }
}

/* ExpandableListView.java:340 */
void ExpandableListView::resolveChildIndicator() {
    const bool layoutRtl = isLayoutRtl();
    if (layoutRtl) {
        if (mChildIndicatorStart >= CHILD_INDICATOR_INHERIT) {
            mChildIndicatorRight = mChildIndicatorStart;
        }
        if (mChildIndicatorEnd >= CHILD_INDICATOR_INHERIT) {
            mChildIndicatorLeft = mChildIndicatorEnd;
        }
    } else {
        if (mChildIndicatorStart >= CHILD_INDICATOR_INHERIT) {
            mChildIndicatorLeft = mChildIndicatorStart;
        }
        if (mChildIndicatorEnd >= CHILD_INDICATOR_INHERIT) {
            mChildIndicatorRight = mChildIndicatorEnd;
        }
    }
}

/* ExpandableListView.java:360 */
void ExpandableListView::dispatchDraw(Canvas& canvas) {
    // Draw children, etc.
    ListView::dispatchDraw(canvas);

    // If we have any indicators to draw, we do it here
    if ((mChildIndicator == nullptr) && (mGroupIndicator == nullptr)) {
        return;
    }

    const bool clipToPadding = (mGroupFlags & CLIP_TO_PADDING_MASK) == CLIP_TO_PADDING_MASK;
    if (clipToPadding) {
        canvas.save();
        const int scrollX = mScrollX;
        const int scrollY = mScrollY;
        /* CRect stores (left, top, width, height) — AOSP's clipRect(l, t, r, b)
         * (ExpandableListView.java:375-377) translates to rectangle(l, t, w, h). */
        const int clipLeft = scrollX + mPaddingLeft;
        const int clipTop = scrollY + mPaddingTop;
        const int clipRight = scrollX + getRight() - getLeft() - mPaddingRight;
        const int clipBottom = scrollY + getBottom() - getTop() - mPaddingBottom;
        canvas.rectangle(clipLeft, clipTop, clipRight - clipLeft, clipBottom - clipTop);
        canvas.clip();
    }

    const int headerViewsCount = getHeaderViewsCount();

    const int lastChildFlPos = mItemCount - getFooterViewsCount() - headerViewsCount - 1;

    const int myB = getBottom();

    ExpandableListConnector::PositionMetadata* pos;
    View* item;
    Drawable* indicator;
    int t, b;

    // Start at a value that is neither child nor group
    int lastItemType = ~(ExpandableListPosition::CHILD | ExpandableListPosition::GROUP);

    Rect& indicatorRect = mIndicatorRect;

    // The "child" mentioned in the following two lines is this View's child,
    // not referring to an expandable list's notion of a child (as opposed to
    // a group)
    const int childCount = getChildCount();
    for (int i = 0, childFlPos = mFirstPosition - headerViewsCount; i < childCount;
         i++, childFlPos++) {

        if (childFlPos < 0) {
            // This child is header
            continue;
        } else if (childFlPos > lastChildFlPos) {
            // This child is footer, so are all subsequent children
            break;
        }

        item = getChildAt(i);
        t = item->getTop();
        b = item->getBottom();

        // This item isn't on the screen
        if ((b < 0) || (t > myB)) continue;

        // Get more expandable list-related info for this item
        pos = mConnector->getUnflattenedPos(childFlPos);

        const bool isLayoutRtl = this->isLayoutRtl();
        const int width = getWidth();

        // If this item type and the previous item type are different, then we
        // need to change the left & right bounds
        if (pos->position->type != lastItemType) {
            int indicatorLeft;
            int indicatorRight;
            if (pos->position->type == ExpandableListPosition::CHILD) {
                indicatorLeft = (mChildIndicatorLeft == CHILD_INDICATOR_INHERIT) ?
                        mIndicatorLeft : mChildIndicatorLeft;
                indicatorRight = (mChildIndicatorRight == CHILD_INDICATOR_INHERIT) ?
                        mIndicatorRight : mChildIndicatorRight;
            } else {
                indicatorLeft = mIndicatorLeft;
                indicatorRight = mIndicatorRight;
            }

            if (isLayoutRtl) {
                const int temp = indicatorLeft;
                indicatorLeft = width - indicatorRight;
                indicatorRight = width - temp;

                indicatorLeft -= mPaddingRight;
                indicatorRight -= mPaddingRight;
            } else {
                indicatorLeft += mPaddingLeft;
                indicatorRight += mPaddingLeft;
            }
            /* CRect stores width, not right (ExpandableListView.java:428-447). */
            indicatorRect.left = indicatorLeft;
            indicatorRect.width = indicatorRight - indicatorLeft;

            lastItemType = pos->position->type;
        }

        if (indicatorRect.left != indicatorRect.right()) {
            // Use item's full height + the divider height
            if (mStackFromBottom) {
                // See ListView#dispatchDraw
                indicatorRect.top = t;// - mDividerHeight;
                indicatorRect.height = b - t;
            } else {
                indicatorRect.top = t;
                indicatorRect.height = b - t;// + mDividerHeight;
            }

            // Get the indicator (with its state set to the item's state)
            indicator = getIndicator(*pos);
            if (indicator != nullptr) {
                // Draw the indicator
                indicator->setBounds(indicatorRect);
                indicator->draw(canvas);
            }
        }
        pos->recycle();
    }

    if (clipToPadding) {
        canvas.restore();
    }
}

/* ExpandableListView.java:487 */
Drawable* ExpandableListView::getIndicator(ExpandableListConnector::PositionMetadata& pos) {
    Drawable* indicator;

    if (pos.position->type == ExpandableListPosition::GROUP) {
        indicator = mGroupIndicator;

        if (indicator != nullptr && indicator->isStateful()) {
            /* Empty check based on availability of data. If the groupMetadata
             * isn't null, we do a check on it. Otherwise, the group is
             * collapsed so we consider it empty for performance reasons. */
            const bool isEmpty = (pos.groupMetadata == nullptr) ||
                    (pos.groupMetadata->lastChildFlPos == pos.groupMetadata->flPos);

            const int stateSetIndex =
                (pos.isExpanded() ? 1 : 0) | // Expanded?
                (isEmpty ? 2 : 0); // Empty?
            indicator->setState(GROUP_STATE_SETS[stateSetIndex]);
        }
    } else {
        indicator = mChildIndicator;

        if (indicator != nullptr && indicator->isStateful()) {
            /* No need for a state sets array for the child since it only has
             * two states */
            const std::vector<int>& stateSet =
                    (pos.position->flatListPos == pos.groupMetadata->lastChildFlPos)
                    ? CHILD_LAST_STATE_SET
                    : EMPTY_STATE_SET;
            indicator->setState(stateSet);
        }
    }

    return indicator;
}

/* ExpandableListView.java:527 — ownership follows the sibling
 * ListView::setDivider idiom: the old drawable is ours and freed, the new one
 * is taken over (AOSP GC). */
void ExpandableListView::setChildDivider(Drawable* childDivider) {
    if (mChildDivider != childDivider)
        delete mChildDivider;
    mChildDivider = childDivider;
}

/* ExpandableListView.java:532 — see the TODO(fidelity) note in the header:
 * currently a shadow, not an override (ListView::drawDivider is not virtual). */
void ExpandableListView::drawDivider(Canvas& canvas, const Rect& bounds, int childIndex) {
    const int flatListPosition = childIndex + mFirstPosition;

    /* Only proceed as possible child if the divider isn't above all items (if
     * it is above all items, then the item below it has to be a group) */
    if (flatListPosition >= 0) {
        const int adjustedPosition = getFlatPositionForConnector(flatListPosition);
        ExpandableListConnector::PositionMetadata* pos = mConnector->getUnflattenedPos(adjustedPosition);
        /* If this item is a child, or it is a non-empty group that is expanded */
        if ((pos->position->type == ExpandableListPosition::CHILD) || (pos->isExpanded() &&
                pos->groupMetadata->lastChildFlPos != pos->groupMetadata->flPos)) {
            /* These are the cases where we draw the child divider */
            Drawable* divider = mChildDivider;
            divider->setBounds(bounds);
            divider->draw(canvas);
            pos->recycle();
            return;
        }
        pos->recycle();
    }

    /* Otherwise draw the default divider */
    ListView::drawDivider(canvas, bounds, flatListPosition);
}

/* ExpandableListView.java:564 */
void ExpandableListView::setAdapter(Adapter* adapter) {
    (void)adapter;
    throw std::runtime_error(
            "For ExpandableListView, use setAdapter(ExpandableListAdapter) instead of "
            "setAdapter(ListAdapter)");
}

/* ExpandableListView.java:574 — the developer should never really call this
 * method on an ExpandableListView, but AdapterView calls this. */
Adapter* ExpandableListView::getAdapter() {
    return ListView::getAdapter();
}

/* ExpandableListView.java:592 */
void ExpandableListView::setOnItemClickListener(const AdapterView::OnItemClickListener& l) {
    ListView::setOnItemClickListener(l);
}

/* ExpandableListView.java:600 */
void ExpandableListView::setAdapter(ExpandableListAdapter* adapter) {
    // Set member variable
    mAdapter = adapter;

    ExpandableListConnector* oldConnector = mConnector;
    if (adapter != nullptr) {
        // Create the connector
        mConnector = new ExpandableListConnector(adapter);
    } else {
        mConnector = nullptr;
    }

    /* Link the ListView (superclass) to the expandable list data through the
     * connector. With headers/footers present ListView wraps the connector in
     * its own HeaderViewListAdapter; the connector is never owned by it. */
    ListView::setAdapter(mConnector);

    /* Ours alone (AOSP GC) — freed only after ListView::setAdapter has
     * unregistered the old adapter observer chain. */
    delete oldConnector;
}

/* ExpandableListView.java:619 */
ExpandableListAdapter* ExpandableListView::getExpandableListAdapter() {
    return mAdapter;
}

/* ExpandableListView.java:627 */
bool ExpandableListView::isHeaderOrFooterPosition(int position) const {
    const int footerViewsStart = mItemCount - getFooterViewsCount();
    return (position < getHeaderViewsCount() || position >= footerViewsStart);
}

/* ExpandableListView.java:639 */
int ExpandableListView::getFlatPositionForConnector(int flatListPosition) const {
    return flatListPosition - getHeaderViewsCount();
}

/* ExpandableListView.java:650 */
int ExpandableListView::getAbsoluteFlatPosition(int flatListPosition) const {
    return flatListPosition + getHeaderViewsCount();
}

/* ExpandableListView.java:655 */
bool ExpandableListView::performItemClick(View& v, int position, long id) {
    /* Ignore clicks in header/footers */
    if (isHeaderOrFooterPosition(position)) {
        /* Clicked on a header/footer, so ignore pass it on to super */
        return ListView::performItemClick(v, position, id);
    }

    /* Internally handle the item click */
    const int adjustedPosition = getFlatPositionForConnector(position);
    const bool clicked = handleItemClick(&v, adjustedPosition, id);
    v.sendAccessibilityEvent(AccessibilityEvent::TYPE_VIEW_CLICKED);
    return clicked;
}

/* ExpandableListView.java:679 */
bool ExpandableListView::handleItemClick(View* v, int position, long id) {
    ExpandableListConnector::PositionMetadata* posMetadata = mConnector->getUnflattenedPos(position);

    id = getChildOrGroupId(*posMetadata->position);

    bool returnValue;
    if (posMetadata->position->type == ExpandableListPosition::GROUP) {
        /* It's a group, so handle collapsing/expanding */

        /* It's a group click, so pass on event */
        if (mOnGroupClickListener) {
            if (mOnGroupClickListener(*this, v,
                    posMetadata->position->groupPos, id)) {
                posMetadata->recycle();
                return true;
            }
        }

        if (posMetadata->isExpanded()) {
            /* Collapse it */
            mConnector->collapseGroup(*posMetadata);

            playSoundEffect(SoundEffectConstants::CLICK);

            if (mOnGroupCollapseListener) {
                mOnGroupCollapseListener(posMetadata->position->groupPos);
            }
        } else {
            /* Expand it */
            mConnector->expandGroup(*posMetadata);

            playSoundEffect(SoundEffectConstants::CLICK);

            if (mOnGroupExpandListener) {
                mOnGroupExpandListener(posMetadata->position->groupPos);
            }

            const int groupPos = posMetadata->position->groupPos;
            const int groupFlatPos = posMetadata->position->flatListPos;

            const int shiftedGroupPosition = groupFlatPos + getHeaderViewsCount();
            smoothScrollToPosition(shiftedGroupPosition + mAdapter->getChildrenCount(groupPos),
                    shiftedGroupPosition);
        }

        returnValue = true;
    } else {
        /* It's a child, so pass on event */
        if (mOnChildClickListener) {
            playSoundEffect(SoundEffectConstants::CLICK);
            /* AOSP returns straight from the listener without recycling the
             * metadata (GC reclaims it); the recycle below is the C++
             * relinquish translation of that unreachable object. */
            const bool handled = mOnChildClickListener(*this, v,
                    posMetadata->position->groupPos, posMetadata->position->childPos, id);
            posMetadata->recycle();
            return handled;
        }

        returnValue = false;
    }

    posMetadata->recycle();

    return returnValue;
}

/* ExpandableListView.java:748 */
bool ExpandableListView::expandGroup(int groupPos) {
   return expandGroup(groupPos, false);
}

/* ExpandableListView.java:760 */
bool ExpandableListView::expandGroup(int groupPos, bool animate) {
    /* AOSP throws NullPointerException on the null connector (adapter
     * detached); the port's NPE translation (same as getFlatListPosition). */
    if (mConnector == nullptr) {
        throw std::runtime_error("expandGroup called without an adapter");
    }
    ExpandableListPosition* elGroupPos = ExpandableListPosition::obtain(
            ExpandableListPosition::GROUP, groupPos, -1, -1);
    ExpandableListConnector::PositionMetadata* pm = mConnector->getFlattenedPos(*elGroupPos);
    elGroupPos->recycle();
    const bool retValue = mConnector->expandGroup(*pm);

    if (mOnGroupExpandListener) {
        mOnGroupExpandListener(groupPos);
    }

    if (animate) {
        const int groupFlatPos = pm->position->flatListPos;

        const int shiftedGroupPosition = groupFlatPos + getHeaderViewsCount();
        smoothScrollToPosition(shiftedGroupPosition + mAdapter->getChildrenCount(groupPos),
                shiftedGroupPosition);
    }
    pm->recycle();

    return retValue;
}

/* ExpandableListView.java:790 */
bool ExpandableListView::collapseGroup(int groupPos) {
    /* AOSP NPE translation — see expandGroup. */
    if (mConnector == nullptr) {
        throw std::runtime_error("collapseGroup called without an adapter");
    }
    const bool retValue = mConnector->collapseGroup(groupPos);

    if (mOnGroupCollapseListener) {
        mOnGroupCollapseListener(groupPos);
    }

    return retValue;
}

/* ExpandableListView.java:814 */
void ExpandableListView::setOnGroupCollapseListener(
        const OnGroupCollapseListener& onGroupCollapseListener) {
    mOnGroupCollapseListener = onGroupCollapseListener;
}

/* ExpandableListView.java:833 */
void ExpandableListView::setOnGroupExpandListener(
        const OnGroupExpandListener& onGroupExpandListener) {
    mOnGroupExpandListener = onGroupExpandListener;
}

/* ExpandableListView.java:860 */
void ExpandableListView::setOnGroupClickListener(
        const OnGroupClickListener& onGroupClickListener) {
    mOnGroupClickListener = onGroupClickListener;
}

/* ExpandableListView.java:888 */
void ExpandableListView::setOnChildClickListener(
        const OnChildClickListener& onChildClickListener) {
    mOnChildClickListener = onChildClickListener;
}

/* ExpandableListView.java:906 */
int64_t ExpandableListView::getExpandableListPosition(int flatListPosition) {
    if (isHeaderOrFooterPosition(flatListPosition)) {
        return PACKED_POSITION_VALUE_NULL;
    }

    const int adjustedPosition = getFlatPositionForConnector(flatListPosition);
    ExpandableListConnector::PositionMetadata* pm = mConnector->getUnflattenedPos(adjustedPosition);
    const int64_t packedPos = pm->position->getPackedPosition();
    pm->recycle();
    return packedPos;
}

/* ExpandableListView.java:929 */
int ExpandableListView::getFlatListPosition(int64_t packedPosition) {
    ExpandableListPosition* elPackedPos = ExpandableListPosition::obtainPosition(packedPosition);
    /* AOSP: obtainPosition returns null for PACKED_POSITION_VALUE_NULL and the
     * connector dereference throws the NPE the CTS case tolerates — the port
     * throws the explicit translation. */
    if (elPackedPos == nullptr) {
        throw std::runtime_error(
                "getFlatListPosition: PACKED_POSITION_VALUE_NULL has no flat position (NPE)");
    }
    ExpandableListConnector::PositionMetadata* pm = mConnector->getFlattenedPos(*elPackedPos);
    elPackedPos->recycle();
    /* AOSP: a child of a collapsed group (between expanded groups) has no flat
     * position and the pm dereference below is the NPE the connector's null
     * return produces — translated explicitly. */
    if (pm == nullptr) {
        throw std::runtime_error(
                "getFlatListPosition: child position has no flat position (NPE)");
    }
    const int flatListPosition = pm->position->flatListPos;
    pm->recycle();
    return getAbsoluteFlatPosition(flatListPosition);
}

/* ExpandableListView.java:947 */
int64_t ExpandableListView::getSelectedPosition() {
    const int selectedPos = getSelectedItemPosition();

    /* The case where there is no selection (selectedPos == -1) is also
     * handled here. */
    return getExpandableListPosition(selectedPos);
}

/* ExpandableListView.java:961 */
long ExpandableListView::getSelectedId() {
    const int64_t packedPos = getSelectedPosition();
    if (packedPos == PACKED_POSITION_VALUE_NULL) return -1;

    const int groupPos = getPackedPositionGroup(packedPos);

    if (getPackedPositionType(packedPos) == PACKED_POSITION_TYPE_GROUP) {
        // It's a group
        return mAdapter->getGroupId(groupPos);
    } else {
        // It's a child
        return mAdapter->getChildId(groupPos, getPackedPositionChild(packedPos));
    }
}

/* ExpandableListView.java:980 */
void ExpandableListView::setSelectedGroup(int groupPosition) {
    ExpandableListPosition* elGroupPos = ExpandableListPosition
            ::obtainGroupPosition(groupPosition);
    ExpandableListConnector::PositionMetadata* pm = mConnector->getFlattenedPos(*elGroupPos);
    elGroupPos->recycle();
    const int absoluteFlatPosition = getAbsoluteFlatPosition(pm->position->flatListPos);
    ListView::setSelection(absoluteFlatPosition);
    pm->recycle();
}

/* ExpandableListView.java:1001 */
bool ExpandableListView::setSelectedChild(int groupPosition, int childPosition, bool shouldExpandGroup) {
    ExpandableListPosition* elChildPos = ExpandableListPosition::obtainChildPosition(
            groupPosition, childPosition);
    ExpandableListConnector::PositionMetadata* flatChildPos = mConnector->getFlattenedPos(*elChildPos);

    if (flatChildPos == nullptr) {
        /* The child's group isn't expanded */

        /* Shouldn't expand the group, so return false for we didn't set the selection */
        if (!shouldExpandGroup) {
            elChildPos->recycle();
            return false;
        }

        expandGroup(groupPosition);

        flatChildPos = mConnector->getFlattenedPos(*elChildPos);

        /* Validity check */
        if (flatChildPos == nullptr) {
            elChildPos->recycle();
            throw std::runtime_error("Could not find child");
        }
    }

    const int absoluteFlatPosition = getAbsoluteFlatPosition(flatChildPos->position->flatListPos);
    ListView::setSelection(absoluteFlatPosition);

    elChildPos->recycle();
    flatChildPos->recycle();

    return true;
}

/* ExpandableListView.java:1037 */
bool ExpandableListView::isGroupExpanded(int groupPosition) {
    return mConnector->isGroupExpanded(groupPosition);
}

/* ExpandableListView.java:1050 */
int ExpandableListView::getPackedPositionType(int64_t packedPosition) {
    if (packedPosition == PACKED_POSITION_VALUE_NULL) {
        return PACKED_POSITION_TYPE_NULL;
    }

    return (packedPosition & PACKED_POSITION_MASK_TYPE) == PACKED_POSITION_MASK_TYPE
            ? PACKED_POSITION_TYPE_CHILD
            : PACKED_POSITION_TYPE_GROUP;
}

/* ExpandableListView.java:1069 */
int ExpandableListView::getPackedPositionGroup(int64_t packedPosition) {
    // Null
    if (packedPosition == PACKED_POSITION_VALUE_NULL) return -1;

    return (int) ((packedPosition & PACKED_POSITION_MASK_GROUP) >> PACKED_POSITION_SHIFT_GROUP);
}

/* ExpandableListView.java:1088 */
int ExpandableListView::getPackedPositionChild(int64_t packedPosition) {
    // Null
    if (packedPosition == PACKED_POSITION_VALUE_NULL) return -1;

    // Group since a group type clears this bit
    if ((packedPosition & PACKED_POSITION_MASK_TYPE) != PACKED_POSITION_MASK_TYPE) return -1;

    return (int) (packedPosition & PACKED_POSITION_MASK_CHILD);
}

/* ExpandableListView.java:1114 */
int64_t ExpandableListView::getPackedPositionForChild(int groupPosition, int childPosition) {
    return (((int64_t)PACKED_POSITION_TYPE_CHILD) << PACKED_POSITION_SHIFT_TYPE)
            | ((((int64_t)groupPosition) & PACKED_POSITION_INT_MASK_GROUP)
                    << PACKED_POSITION_SHIFT_GROUP)
            | (((int64_t)childPosition) & PACKED_POSITION_INT_MASK_CHILD);
}

/* ExpandableListView.java:1128 */
int64_t ExpandableListView::getPackedPositionForGroup(int groupPosition) {
    /* No need to OR a type in because PACKED_POSITION_GROUP == 0 */
    return ((((int64_t)groupPosition) & PACKED_POSITION_INT_MASK_GROUP)
                    << PACKED_POSITION_SHIFT_GROUP);
}

/* ExpandableListView.java:1135 — see the TODO(fidelity) note in the header. */
ContextMenuInfo* ExpandableListView::createContextMenuInfo(View* view, int flatListPosition, long id) {
    if (isHeaderOrFooterPosition(flatListPosition)) {
        /* Return normal info for header/footer view context menus */
        return new AdapterView::AdapterContextMenuInfo(view, flatListPosition, id);
    }

    const int adjustedPosition = getFlatPositionForConnector(flatListPosition);
    ExpandableListConnector::PositionMetadata* pm = mConnector->getUnflattenedPos(adjustedPosition);
    ExpandableListPosition* pos = pm->position;

    id = getChildOrGroupId(*pos);
    const int64_t packedPosition = pos->getPackedPosition();

    pm->recycle();

    return new ExpandableListContextMenuInfo(view, packedPosition, id);
}

/* ExpandableListView.java:1155 */
void ExpandableListView::onInitializeAccessibilityNodeInfoForItem(View* view, int position,
        AccessibilityNodeInfo& info) {
    ListView::onInitializeAccessibilityNodeInfoForItem(view, position, info);
    /* NOTE: AOSP feeds the ABSOLUTE position to the connector here (no header
     * adjustment) — ported verbatim. */
    ExpandableListConnector::PositionMetadata* metadata = mConnector->getUnflattenedPos(position);
    if (metadata->position->type == ExpandableListPosition::GROUP) {
        if (view != nullptr && view->isEnabled()) {
            info.setClickable(true);
            info.addAction(&AccessibilityNodeInfo::AccessibilityAction::ACTION_CLICK);
            if (isGroupExpanded(metadata->position->groupPos)) {
                info.addAction(&AccessibilityNodeInfo::AccessibilityAction::ACTION_COLLAPSE);
            } else {
                info.addAction(&AccessibilityNodeInfo::AccessibilityAction::ACTION_EXPAND);
            }
        }
    }

    metadata->recycle();
}

/* ExpandableListView.java:1182 */
long ExpandableListView::getChildOrGroupId(const ExpandableListPosition& position) const {
    if (position.type == ExpandableListPosition::CHILD) {
        return mAdapter->getChildId(position.groupPos, position.childPos);
    } else {
        return mAdapter->getGroupId(position.groupPos);
    }
}

/* ExpandableListView.java:1197 — ownership idiom per ListView::setDivider. */
void ExpandableListView::setChildIndicator(Drawable* childIndicator) {
    if (mChildIndicator != childIndicator)
        delete mChildIndicator;
    mChildIndicator = childIndicator;
}

/* ExpandableListView.java:1212 */
void ExpandableListView::setChildIndicatorBounds(int left, int right) {
    mChildIndicatorLeft = left;
    mChildIndicatorRight = right;
    resolveChildIndicator();
}

/* ExpandableListView.java:1229 */
void ExpandableListView::setChildIndicatorBoundsRelative(int start, int end) {
    mChildIndicatorStart = start;
    mChildIndicatorEnd = end;
    resolveChildIndicator();
}

/* ExpandableListView.java:1243 — ownership idiom per ListView::setDivider. */
void ExpandableListView::setGroupIndicator(Drawable* groupIndicator) {
    if (mGroupIndicator != groupIndicator)
        delete mGroupIndicator;
    mGroupIndicator = groupIndicator;
    if (mIndicatorRight == 0 && mGroupIndicator != nullptr) {
        mIndicatorRight = mIndicatorLeft + mGroupIndicator->getIntrinsicWidth();
    }
}

/* ExpandableListView.java:1261 */
void ExpandableListView::setIndicatorBounds(int left, int right) {
    mIndicatorLeft = left;
    mIndicatorRight = right;
    resolveIndicator();
}

/* ExpandableListView.java:1278 */
void ExpandableListView::setIndicatorBoundsRelative(int start, int end) {
    mIndicatorStart = start;
    mIndicatorEnd = end;
    resolveIndicator();
}

/* ExpandableListView.java:1290 */
ExpandableListView::ExpandableListContextMenuInfo::ExpandableListContextMenuInfo(
        View* targetView, int64_t packedPosition, long id) {
    this->targetView = targetView;
    this->packedPosition = packedPosition;
    this->id = id;
}

/* ExpandableListView.java:1326 */
ExpandableListView::SavedState::SavedState(Parcelable* superState,
        std::vector<ExpandableListConnector::GroupMetadata*> expandedGroupMetadataList)
    :View::BaseSavedState(superState),
     expandedGroupMetadataList(std::move(expandedGroupMetadataList)) {
}

/* ExpandableListView.java:1336 — AOSP in.readList into a fresh list; the port
 * reads the count then each record (GroupMetadata::createFromParcel). */
ExpandableListView::SavedState::SavedState(Parcel& in)
    :View::BaseSavedState(in) {
    const int count = in.readInt();
    expandedGroupMetadataList.reserve(std::max(0, count));
    for (int i = 0; i < count; i++) {
        expandedGroupMetadataList.push_back(
                ExpandableListConnector::GroupMetadata::createFromParcel(in));
    }
}

ExpandableListView::SavedState::~SavedState() {
    for (ExpandableListConnector::GroupMetadata* gm : expandedGroupMetadataList) {
        delete gm;
    }
}

/* ExpandableListView.java:1343 — AOSP out.writeList; the port writes the
 * count then each record. */
void ExpandableListView::SavedState::writeToParcel(Parcel& out, int flags) {
    View::BaseSavedState::writeToParcel(out, flags);
    out.writeInt((int)expandedGroupMetadataList.size());
    for (ExpandableListConnector::GroupMetadata* gm : expandedGroupMetadataList) {
        gm->writeToParcel(out, flags);
    }
}

/* ExpandableListView.java:1361 */
Parcelable* ExpandableListView::onSaveInstanceState() {
    Parcelable* superState = ListView::onSaveInstanceState();
    /* AOSP passes the connector's LIVE metadata list (or null without a
     * connector); the port passes owned copies (or an empty list — the null
     * analog, which restore treats as "nothing to restore"). */
    return new SavedState(superState, mConnector != nullptr
            ? mConnector->getExpandedGroupMetadataList()
            : std::vector<ExpandableListConnector::GroupMetadata*>{});
}

/* ExpandableListView.java:1368 */
void ExpandableListView::onRestoreInstanceState(Parcelable& state) {
    SavedState* ss = dynamic_cast<SavedState*>(&state);
    if (ss == nullptr) {
        ListView::onRestoreInstanceState(state);
        return;
    }

    Parcelable* superState = ss->getSuperState();
    if (superState != nullptr) ListView::onRestoreInstanceState(*superState);

    /* AOSP: mConnector != null && ss.expandedGroupMetadataList != null — the
     * port's vector has no null state; the empty vector is the null analog
     * (nothing to restore). */
    if (mConnector != nullptr) {
        mConnector->setExpandedGroupMetadataList(ss->expandedGroupMetadataList);
    }
}

/* ExpandableListView.java:1383 */
std::string ExpandableListView::getAccessibilityClassName() const {
    return "ExpandableListView";
}

}//namespace
