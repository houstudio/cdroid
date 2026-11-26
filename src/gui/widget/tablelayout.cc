/*********************************************************************************
 * Copyright (C) [2019] [houzh@msn.com]
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
 *********************************************************************************/
#include <widget/tablelayout.h>
#include <core/cdroidefs.h>   // CDROID_PUBLIC_API (framework_styleable.h is this TU's first cdroid header)
#include <widget/framework_styleable.h>
#include <core/context.h>
#include <porting/cdlog.h>
#include <stdexcept>
#include <string>

namespace cdroid{
using namespace cdroid::internal;

DECLARE_WIDGET2(TableLayout, "android.widget.TableLayout");

TableLayout::LayoutParams::LayoutParams()
    :LinearLayout::LayoutParams(LayoutParams::WRAP_CONTENT,LayoutParams::WRAP_CONTENT){
}

TableLayout::LayoutParams::LayoutParams(Context* c, const AttributeSet&attrs)
    :LinearLayout::LayoutParams(c,attrs){
    /* android-36 forces the width to MATCH_PARENT in the XML path via the
     * setBaseAttributes override (TableLayout.java:740-749 sets width =
     * MATCH_PARENT and only honors layout_height). The port's
     * LayoutParams::setBaseAttributes is not virtual, so the forcing is
     * applied here after the base parse; the height keeps the XML value
     * (WRAP_CONTENT when unspecified, same default as the base). */
    width = MATCH_PARENT;
}
TableLayout::LayoutParams::LayoutParams(int w, int h)
    :LinearLayout::LayoutParams(w,h){
}

TableLayout::LayoutParams::LayoutParams(int w, int h, float initWeight)
    :LinearLayout::LayoutParams(w,h,initWeight){
}

TableLayout::LayoutParams::LayoutParams(const ViewGroup::LayoutParams& p)
    :LinearLayout::LayoutParams(p){
    // android-36 TableLayout.java:712-715: LayoutParams(ViewGroup.LayoutParams p)
    // forces the child width to MATCH_PARENT; the height keeps the source value.
    width = MATCH_PARENT;
}
TableLayout::LayoutParams::LayoutParams(const ViewGroup::MarginLayoutParams& source)
    :LinearLayout::LayoutParams(source){
    width = MATCH_PARENT;
    try{
        const LayoutParams&tl=dynamic_cast<const LayoutParams&>(source);
        weight = tl.weight;
    }catch(std::bad_cast exp){
    }
}

/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////

TableLayout::TableLayout(Context*ctx)
    :TableLayout(ctx,nullptr){}

TableLayout::TableLayout(Context*ctx,const AttributeSet* atts):TableLayout(ctx,atts,0){}

TableLayout::TableLayout(Context*ctx,const AttributeSet* pAttrs,int defStyleAttr)
  :LinearLayout(ctx,pAttrs, defStyleAttr){
    /* android-36 TableLayout.java:102-132: the column attributes are parsed
     * BEFORE initTableLayout() so the pass-through hierarchy listener can
     * track rows added later with the XML collapse state. ta=null → text XML
     * fallback (no typed attributes available). */
    auto ta = ctx->obtainStyledAttributes(pAttrs, R::styleable::TableLayout, defStyleAttr);
    if (ta) {
        const std::string stretchedColumns = ta->getString(R::styleable::TableLayout_stretchColumns);
        if (!stretchedColumns.empty()) {
            if (stretchedColumns[0] == '*') {
                mStretchAllColumns = true;
            } else {
                mStretchableColumns = parseColumns(stretchedColumns);
            }
        }

        const std::string shrinkedColumns = ta->getString(R::styleable::TableLayout_shrinkColumns);
        if (!shrinkedColumns.empty()) {
            if (shrinkedColumns[0] == '*') {
                mShrinkAllColumns = true;
            } else {
                mShrinkableColumns = parseColumns(shrinkedColumns);
            }
        }

        const std::string collapsedColumns = ta->getString(R::styleable::TableLayout_collapseColumns);
        if (!collapsedColumns.empty()) {
            mCollapsedColumns = parseColumns(collapsedColumns);
        }
    }
    initTableLayout();
}

static std::vector<std::string> split(const std::string& s,const std::string& delim){
    std::vector<std::string> elems;
    size_t pos = 0;
    size_t len = s.length();
    size_t delim_len = delim.length();
    if (delim_len == 0) return elems;
    while (pos < len){
        int find_pos = s.find(delim, pos);
        if (find_pos < 0){
            elems.push_back(s.substr(pos, len - pos));
            break;
        }
        elems.push_back(s.substr(pos, find_pos - pos));
        pos = find_pos + delim_len;
    }
    return elems;
}

SparseBooleanArray TableLayout::parseColumns(const std::string& sequence){
    SparseBooleanArray columns;
    std::vector<std::string>columnDefs=split(sequence,",");

    for (const std::string& columnIdentifier : columnDefs) {
        try {
            size_t parsed = 0;
            const int columnIndex = std::stoi(columnIdentifier, &parsed);
            /* Integer.parseInt consumes the WHOLE token; anything else throws
             * NumberFormatException and the column is ignored (android-36
             * TableLayout.java:148-168). std::atoi would silently map garbage
             * and empty tokens to 0, wrongly marking column 0. Leading spaces
             * are tolerated: the port's split(",") keeps them where AOSP's
             * \s*,\s* regex would have eaten them. */
            if (parsed == columnIdentifier.size() && columnIndex >= 0) {
                // putting true in this sparse array indicates that the
                // column index was defined in the XML file
                columns.put(columnIndex,true);
            }
        } catch (const std::logic_error&) {
            // we just ignore columns that don't exist
            // (std::invalid_argument / std::out_of_range == NumberFormatException)
        }
    }
    return columns;
}

void TableLayout::initTableLayout(){
    /* android-36 TableLayout.java:174-195. The three SparseBooleanArrays are
     * plain value members in the port (never null), so AOSP's lazy allocation
     * of mCollapsed/mStretchable/mShrinkableColumns is a no-op here. */

    // TableLayouts are always in vertical orientation; keep this tracked
    // for shared LinearLayout code.
    setOrientation(VERTICAL);

    /* android-36 PassThroughHierarchyChangeListener, flattened onto the port's
     * std::function listener seam (same idiom as TableRow::mChildrenTracker):
     * a row added after the constructor gets the XML collapse state applied
     * cell by cell (trackCollapsedColumns), then the user listener kept in
     * mExtHCL is forwarded to (TableLayout.java:756-779). */
    mPassThroughListener.onChildViewAdded = [this](View& parent, View* child){
        trackCollapsedColumns(child);
        if (mExtHCL.onChildViewAdded)
            mExtHCL.onChildViewAdded(parent, child);
    };
    mPassThroughListener.onChildViewRemoved = [this](View& parent, View* child){
        if (mExtHCL.onChildViewRemoved)
            mExtHCL.onChildViewRemoved(parent, child);
    };
    // make sure to call the parent class method to avoid potential
    // infinite loops
    ViewGroup::setOnHierarchyChangeListener(mPassThroughListener);

    mInitialized = true;
}

void TableLayout::setOnHierarchyChangeListener(const OnHierarchyChangeListener& listener){
    // the user listener is delegated to our pass-through listener
    // (AOSP stores it in mPassThroughListener.mOnHierarchyChangeListener,
    // TableLayout.java:200-205; the port keeps that field as mExtHCL)
    mExtHCL = listener;
}

void TableLayout::requestRowsLayout(){
    if (mInitialized) {
        int count = getChildCount();
        for (int i = 0; i < count; i++) {
            getChildAt(i)->requestLayout();
        }
    }
}

void TableLayout::requestLayout(){
    if (mInitialized) {
        int count = getChildCount();
        for (int i = 0; i < count; i++) {
            getChildAt(i)->forceLayout();
        }
    }
    LinearLayout::requestLayout();
}

bool TableLayout::isShrinkAllColumns()const{
    return mShrinkAllColumns;
}

void TableLayout::setShrinkAllColumns(bool shrinkAllColumns){
    mShrinkAllColumns = shrinkAllColumns;
}

bool TableLayout::isStretchAllColumns()const {
    return mStretchAllColumns;
}

void TableLayout::setStretchAllColumns(bool stretchAllColumns) {
    mStretchAllColumns = stretchAllColumns;
}

bool TableLayout::isColumnCollapsed(int columnIndex)const{
    return mCollapsedColumns.get(columnIndex);
}

void TableLayout::setColumnCollapsed(int columnIndex, bool isCollapsed){
    mCollapsedColumns.put(columnIndex,isCollapsed);

    int count = getChildCount();
    for (int i = 0; i < count; i++) {
        View* view = getChildAt(i);
        if (dynamic_cast<TableRow*>(view)) {
            ((TableRow*) view)->setColumnCollapsed(columnIndex, isCollapsed);
        }
    }
    requestRowsLayout();
}

bool TableLayout::isColumnStretchable(int columnIndex)const{
    return mStretchAllColumns || mStretchableColumns.get(columnIndex);
}

void TableLayout::setColumnStretchable(int columnIndex, bool isStretchable) {
    mStretchableColumns.put(columnIndex,isStretchable);
    requestRowsLayout();
}

bool TableLayout::isColumnShrinkable(int columnIndex)const{
    // 36 (TableLayout.java:363-365): the all-columns flag wins, same shape
    // as the stretch twin above (the short-circuit was a proven omission).
    return mShrinkAllColumns || mShrinkableColumns.get(columnIndex);
}

void TableLayout::setColumnShrinkable(int columnIndex, bool isShrinkable){
    mShrinkableColumns.put(columnIndex,isShrinkable);
    requestRowsLayout();
}

void TableLayout::trackCollapsedColumns(View* child){
    if (dynamic_cast<TableRow*>(child)) {
        TableRow* row = (TableRow*) child;
	int count=mCollapsedColumns.size();
        for (int i=0;i<count;i++){
            int columnIndex = mCollapsedColumns.keyAt(i);;
            bool isCollapsed= mCollapsedColumns.valueAt(i);
            // the collapse status is set only when the column should be
            // collapsed; otherwise, this might affect the default
            // visibility of the row's children
            if (isCollapsed) {
                row->setColumnCollapsed(columnIndex, isCollapsed);
            }
        }
    }
}

void TableLayout::addView(View* child){
    LinearLayout::addView(child);
    requestRowsLayout();
}

void TableLayout::addView(View*child, int index){
    LinearLayout::addView(child,index);
    requestRowsLayout();
}

void TableLayout::addView(View* child, ViewGroup::LayoutParams* params){
    LinearLayout::addView(child,params);
    requestRowsLayout();
}

void TableLayout::addView(View* child, int index, ViewGroup::LayoutParams* params){
    LinearLayout::addView(child,index,params);
    requestRowsLayout();
}

void TableLayout::onMeasure(int widthMeasureSpec, int heightMeasureSpec){
    measureVertical(widthMeasureSpec, heightMeasureSpec);
}

void TableLayout::onLayout(bool changed, int l, int t, int w, int h){
    layoutVertical(l, t, w, h);
}

void TableLayout::measureChildBeforeLayout(View* child, int childIndex,int widthMeasureSpec,
            int totalWidth,int heightMeasureSpec, int totalHeight){
    if (dynamic_cast<TableRow*>(child)) {
        ((TableRow*) child)->setColumnsWidthConstraints(mMaxWidths);
    }

    LinearLayout::measureChildBeforeLayout(child, childIndex,
        widthMeasureSpec, totalWidth, heightMeasureSpec, totalHeight);
}

void TableLayout::measureVertical(int widthMeasureSpec, int heightMeasureSpec){
    findLargestCells(widthMeasureSpec, heightMeasureSpec);
    shrinkAndStretchColumns(widthMeasureSpec);
    LinearLayout::measureVertical(widthMeasureSpec, heightMeasureSpec);
}

void TableLayout::findLargestCells(int widthMeasureSpec, int heightMeasureSpec) {
    bool firstRow = true;

    // find the maximum width for each column
    // the total number of columns is dynamically changed if we find
    // wider rows as we go through the children
    // the array is reused for each layout operation; the array can grow
    // but never shrinks. Unused extra cells in the array are just ignored
    // this behavior avoids to unnecessary grow the array after the first/ layout operation
    const int count = getChildCount();
    for (int i = 0; i < count; i++) {
        View* child = getChildAt(i);
        if (child->getVisibility() == GONE) continue;

        if (dynamic_cast<TableRow*>(child)==nullptr)continue;

        TableRow* row = (TableRow*) child;
        // forces the row's height
        LayoutParams* layoutParams = (LayoutParams*)row->getLayoutParams();
        layoutParams->height = LayoutParams::WRAP_CONTENT;

        std::vector<int>widths = row->getColumnsWidths(widthMeasureSpec, heightMeasureSpec);
        int newLength = (int)widths.size();
        // this is the first row, we just need to copy the values
        if (firstRow) {
            mMaxWidths=widths;//System.arraycopy(widths, 0, mMaxWidths, 0, newLength);
            firstRow = false;
        } else {
            int length = (int)mMaxWidths.size();
            // the current row is wider than the previous rows, so
            // we just grow the array and copy the values
            mMaxWidths.resize(newLength);
            for(i=length;i<newLength;i++)mMaxWidths[i] = widths[i];

            // the row is narrower or of the same width as the previous
            // rows, so we find the maximum width for each column
            // if the row is narrower than the previous ones,
            // difference will be negative
            length = std::min(length, newLength);
            for (int j = 0; j < length; j++) {
                mMaxWidths[j] = std::max(mMaxWidths[j], widths[j]);
            }
        }
    }
}

void TableLayout::shrinkAndStretchColumns(int widthMeasureSpec) {
    // when we have no row, mMaxWidths is not initialized and the loop
    // below could cause a NPE
    if (mMaxWidths.size()==0)  return;

    // should we honor AT_MOST, EXACTLY and UNSPECIFIED?
    int totalWidth = 0;
    for (int width : mMaxWidths) {
        totalWidth += width;
    }

    int size = MeasureSpec::getSize(widthMeasureSpec) - mPaddingLeft - mPaddingRight;

    if ((totalWidth > size) && (mShrinkAllColumns || mShrinkableColumns.size() > 0)) {
        // oops, the largest columns are wider than the row itself
        // fairly redistribute the row's width among the columns
        mutateColumnsWidth(mShrinkableColumns, mShrinkAllColumns, size, totalWidth);
    } else if ((totalWidth < size) && (mStretchAllColumns || mStretchableColumns.size() > 0)) {
        // if we have some space left, we distribute it among the
        // expandable columns
        mutateColumnsWidth(mStretchableColumns, mStretchAllColumns, size, totalWidth);
    }
}
 
void TableLayout::mutateColumnsWidth(SparseBooleanArray& columns,bool allColumns, int size, int totalWidth) {
    int skipped = 0;
    size_t length = mMaxWidths.size();
    const size_t count = allColumns ? length : columns.size();
    int totalExtraSpace = size - totalWidth;
    int extraSpace = int(totalExtraSpace / count);

    // Column's widths are changed: force child table rows to re-measure.
    // (done by super.measureVertical after shrinkAndStretchColumns.)
    const int nbChildren = (int)getChildCount();
    for (int i = 0; i < nbChildren; i++) {
        View* child = getChildAt(i);
        if (dynamic_cast<TableRow*>(child)) {
            child->forceLayout();
        }
    }

    if (!allColumns) {
        for (size_t i=0;i<count;i++){
            int column = columns.keyAt(i);
            if (columns.valueAt(i)) {
                if (column < length) {
                    mMaxWidths[column] += extraSpace;
                } else {
                    skipped++;
                }
            }
        }
    } else {
        for (size_t i = 0; i < count; i++) mMaxWidths[i] += extraSpace;

        // we don't skip any column so we can return right away
        return;
    }

    if (skipped > 0 && skipped < count) {
        // reclaim any extra space we left to columns that don't exist
        extraSpace = skipped * extraSpace / int(count - skipped);
        for (size_t i=0;i<count;i++){
            int column = columns.keyAt(i);
            if ( columns.valueAt((int)i) && column < length) {
                if (extraSpace > mMaxWidths[column]) {
                    mMaxWidths[column] = 0;
                } else {
                    mMaxWidths[column] += extraSpace;
                }
            }
        }
    }
}

std::string TableLayout::getAccessibilityClassName()const{
    return "TableLayout";
}

TableLayout::LayoutParams* TableLayout::generateLayoutParams(const AttributeSet& attrs)const {
    return new LayoutParams(getContext(), attrs);
}

TableLayout::LayoutParams* TableLayout::generateDefaultLayoutParams()const {
    return new LayoutParams();
}

bool TableLayout::checkLayoutParams(const ViewGroup::LayoutParams* p)const{
    return dynamic_cast<const LayoutParams*>(p);
}

TableLayout::LayoutParams* TableLayout::generateLayoutParams(const ViewGroup::LayoutParams* p)const {
    /* AOSP: a null p NPEs inside new LayoutParams(p) when the super chain
     * reads source.width (ViewGroup.java:5296-5299 addViewInner ->
     * generateLayoutParams(params); TableLayout.java:663-666) - translated
     * to an explicit throw instead of dereferencing null. */
    if (p == nullptr) {
        throw std::invalid_argument(
                "TableLayout::generateLayoutParams: params is null (AOSP NullPointerException)");
    }
    return new LayoutParams(*p);
}

}//namespace
