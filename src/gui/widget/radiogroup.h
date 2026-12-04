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
#ifndef __RADIOGROUP_H__
#define __RADIOGROUP_H__
#include <core/cdroidefs.h>
#include <widget/linearlayout.h>
#include <widget/radiobutton.h>
namespace cdroid{


class CDROID_PUBLIC_API RadioGroup: public LinearLayout{
public:
    class LayoutParams;
    // android-36 RadioGroup.OnCheckedChangeListener — (group, checkedId);
    // fires for clearCheck() too (checkedId == NO_ID).
    DECLARE_UIEVENT(void,OnCheckedChangeListener,RadioGroup&,int/*checkedId*/);
private:
    int mCheckedId;
    bool mInitialCheckedId;
    bool mProtectFromCheckedChange = false;
    CompoundButton::OnCheckedChangeListener mChildOnCheckedChangeListener;
    OnCheckedChangeListener mOnCheckedChangeListener;
    ViewGroup::OnHierarchyChangeListener mOnHierarchyChangeListener;
private:
    void init();
    void onChildViewAdded(View& parent, View* child);
    void onChildViewRemoved(View& parent, View* child);
    void setCheckedId(int id);
    void setCheckedStateForView(int viewId, bool checked);
    void onRadioChecked(CompoundButton&c,bool checked);
    int getVisibleChildWithTextCount()const;
    bool isVisibleWithText(RadioButton* button)const;
protected:
    bool checkLayoutParams(const ViewGroup::LayoutParams* p)const override;
    LinearLayout::LayoutParams* generateDefaultLayoutParams()const override;
    void onFinishInflate()override;
public:
    RadioGroup(Context*ctx);   // AOSP RadioGroup(Context)
    RadioGroup(Context* context,const AttributeSet* attrs);
    RadioGroup(Context* context,const AttributeSet* attrs,int defStyleAttr);
    LinearLayout::LayoutParams* generateLayoutParams(const AttributeSet& attrs)const override;
    void addView(View* child, int index,ViewGroup::LayoutParams* params)override;
    int getCheckedRadioButtonId()const;
    std::string getAccessibilityClassName()const override;
    void setOnHierarchyChangeListener(const ViewGroup::OnHierarchyChangeListener& listener)override;
    void setOnCheckedChangeListener(const OnCheckedChangeListener& listener);
    void check(int id);
    void clearCheck();
    void onInitializeAccessibilityNodeInfo(AccessibilityNodeInfo& info)override;
    int getIndexWithinVisibleButtons(View* child)const;
};
class CDROID_PUBLIC_API RadioGroup::LayoutParams:public LinearLayout::LayoutParams{
public:
    LayoutParams(Context*c,const AttributeSet&);
    LayoutParams(int w,int h);
    LayoutParams(int w, int h, float initWeight);
    LayoutParams(const ViewGroup::LayoutParams& p);
    LayoutParams(const MarginLayoutParams& source);
};
}/*endof namepace*/

#endif
