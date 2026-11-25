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
#ifndef __TAB_LAYOUT_H__
#define __TAB_LAYOUT_H__
#include <core/cdroidefs.h>
#include <widget/tablerow.h>
#include <unordered_map>

namespace cdroid{

class CDROID_PUBLIC_API TableLayout:public LinearLayout{
public:
    class CDROID_PUBLIC_API LayoutParams:public LinearLayout::LayoutParams{
    public:
        LayoutParams();
        LayoutParams(Context* c, const AttributeSet&attrs);
        LayoutParams(int w, int h);
        LayoutParams(int w, int h, float initWeight);
        LayoutParams(const ViewGroup::LayoutParams& p);
        LayoutParams(const ViewGroup::MarginLayoutParams& source);
    };
private:
    bool mInitialized = false;
    bool mShrinkAllColumns = false;
    bool mStretchAllColumns = false;
    std::vector<int>mMaxWidths;
    SparseBooleanArray mCollapsedColumns;
    SparseBooleanArray mStretchableColumns;
    SparseBooleanArray mShrinkableColumns;
    /* AOSP TableLayout.PassThroughHierarchyChangeListener flattened onto the
     * port's std::function OnHierarchyChangeListener seam (same idiom as
     * TableRow::mChildrenTracker): initTableLayout() installs it in the
     * group's hierarchy slot; onChildViewAdded applies the XML collapse state
     * to a row added after construction, then forwards to the user listener
     * kept in mExtHCL (TableLayout.java:756-779, 200-205). */
    OnHierarchyChangeListener mPassThroughListener;
    OnHierarchyChangeListener mExtHCL;
    static SparseBooleanArray parseColumns(const std::string& sequence);
    void initTableLayout();
    void requestRowsLayout();
    void trackCollapsedColumns(View* child);
    void findLargestCells(int widthMeasureSpec, int heightMeasureSpec);
    void shrinkAndStretchColumns(int widthMeasureSpec);
    void mutateColumnsWidth(SparseBooleanArray & columns,bool allColumns, int size, int totalWidth);
protected:
    void onLayout(bool changed, int l, int t, int w, int h)override;
    void onMeasure(int widthMeasureSpec, int heightMeasureSpec)override;
    void measureChildBeforeLayout(View* child, int childIndex,int widthMeasureSpec, 
            int totalWidth,int heightMeasureSpec, int totalHeight)override;
    void measureVertical(int widthMeasureSpec, int heightMeasureSpec)override;

    LayoutParams* generateDefaultLayoutParams() const override;
    bool checkLayoutParams(const ViewGroup::LayoutParams* p) const override;
    LayoutParams* generateLayoutParams(const ViewGroup::LayoutParams* p)const override;
public:
    TableLayout(Context*ctx);   // AOSP TableLayout(Context)
    TableLayout(Context*,const AttributeSet*atts);
    TableLayout(Context*,const AttributeSet* attrs,int defStyleAttr);
    void requestLayout()override;
    // The user listener is delegated to our pass-through listener
    // (TableLayout.java:200-205).
    void setOnHierarchyChangeListener(const OnHierarchyChangeListener& listener)override;

    bool isShrinkAllColumns()const;
    void setShrinkAllColumns(bool shrinkAllColumns);

    bool isStretchAllColumns()const;
    void setStretchAllColumns(bool stretchAllColumns);

    bool isColumnCollapsed(int columnIndex)const;
    void setColumnCollapsed(int columnIndex, bool isCollapsed);

    bool isColumnStretchable(int columnIndex)const;
    void setColumnStretchable(int columnIndex, bool isStretchable);

    bool isColumnShrinkable(int columnIndex)const;
    void setColumnShrinkable(int columnIndex, bool isShrinkable);

    void addView(View* child)override;
    void addView(View*child, int index)override;
    void addView(View* child, ViewGroup::LayoutParams* params)override;
    void addView(View* child, int index, ViewGroup::LayoutParams* params)override;

    std::string getAccessibilityClassName()const override;
    LayoutParams* generateLayoutParams(const AttributeSet& attrs)const override;
};
}
#endif
