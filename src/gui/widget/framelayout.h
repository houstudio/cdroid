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
#ifndef __FRAMELAYOUT_H__
#define __FRAMELAYOUT_H__
#include <core/cdroidefs.h>
#include <view/viewgroup.h>
namespace cdroid{

class CDROID_PUBLIC_API FrameLayout:public ViewGroup{
private:
    static constexpr int DEFAULT_CHILD_GRAVITY = (Gravity::TOP | Gravity::START);
public:
    class CDROID_PUBLIC_API LayoutParams:public MarginLayoutParams{
    public:
        enum{
            UNSPECIFIED_GRAVITY=-1
        };
        int gravity;
        LayoutParams(Context* c,const AttributeSet& attrs);
        LayoutParams(int width, int height);
        LayoutParams(int width, int height, int gravity);
        LayoutParams(const ViewGroup::LayoutParams&);
        LayoutParams(const MarginLayoutParams& source) ;
        LayoutParams(const LayoutParams& source);
    };
private:
    bool mMeasureAllChildren;
    int mForegroundPaddingLeft;
    int mForegroundPaddingTop;
    int mForegroundPaddingRight;
    int mForegroundPaddingBottom;
    std::vector<View*>mMatchParentChildren;
protected:
    int getPaddingLeftWithForeground()const;
    int getPaddingRightWithForeground()const;
    int getPaddingTopWithForeground()const;
    int getPaddingBottomWithForeground()const;

    LayoutParams* generateDefaultLayoutParams()const override;
    bool checkLayoutParams(const ViewGroup::LayoutParams* p)const override;
    LayoutParams* generateLayoutParams(const ViewGroup::LayoutParams* lp)const override;
    void onMeasure(int widthMeasureSpec, int heightMeasureSpec)override;
    void onLayout(bool changed, int left, int top, int width, int height)override;
    void layoutChildren(int left, int top, int width, int height, bool forceLeftGravity);
    // AOSP FrameLayout.shouldDelayChildPressedState (FrameLayout.java:384):
    // false — a plain frame is not a scrolling container. Inheriting the
    // ViewGroup default (true) made EVERY frame-hosted view behave as
    // scrolling-container content (deferred drag start in AbsSeekBar,
    // deferred pressed state), diverging from Android for the most common
    // host there is.
    bool shouldDelayChildPressedState()override;

public:
    FrameLayout(Context*ctx);   // AOSP FrameLayout(Context)
    FrameLayout(Context* context,const AttributeSet* attrs);
    FrameLayout(Context* context,const AttributeSet* attrs,int defStyleAttr);
    FrameLayout(Context* context,const AttributeSet* attrs,int defStyleAttr,int defStyleRes);
    void setForegroundGravity(int foregroundGravity);
    void setMeasureAllChildren(bool measureAll);
    bool getMeasureAllChildren()const;
    LayoutParams* generateLayoutParams(const AttributeSet& attrs)const override;
    std::string getAccessibilityClassName()const override;
};
}//namespace
#endif
