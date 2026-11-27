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
#ifndef __VIEW_ANIMATOR_H__
#define __VIEW_ANIMATOR_H__
#include <core/cdroidefs.h>
#include <widget/framelayout.h>
// sp<Animation> mIn/mOutAnimation below — the refcounted holder seam.
#include <animation/animation.h>
#include <utils/StrongPointer.h>
namespace cdroid{

class CDROID_PUBLIC_API ViewAnimator:public FrameLayout{
protected:
    int mWhichChild = 0;
    bool mFirstTime = true;
    bool mAnimateFirstTime = true;
    sp<Animation> mInAnimation;
    sp<Animation> mOutAnimation;
private:
    void initViewAnimator(Context* context,const AttributeSet* attrs);
protected:
    void showOnly(int childIndex);
    virtual void showOnly(int childIndex, bool animate);
public:
    ViewAnimator(Context*ctx);   // AOSP ViewAnimator(Context) — public there
    ViewAnimator(Context* context,const AttributeSet* attrs);
    ViewAnimator(Context* context,const AttributeSet* attrs,int defStyleAttr);
    ~ViewAnimator();
    void setDisplayedChild(int whichChild);
    int getDisplayedChild()const;
    virtual void showNext();
    virtual void showPrevious();
    void addView(View* child, int index,ViewGroup::LayoutParams* params)override;
    void removeAllViews()override;
    void removeView(View* view)override;
    void removeViewAt(int index)override;
    void removeViewInLayout(View* view) override;
    void removeViews(int start, int count) override;
    void removeViewsInLayout(int start, int count) override;
    View* getCurrentView()const;
    Animation* getInAnimation()const;
    void setInAnimation(Animation* inAnimation);
    Animation* getOutAnimation()const;
    void setOutAnimation(Animation* outAnimation);
    void setInAnimation(Context* context, int resourceID);
    void setOutAnimation(Context* context, int resourceID);
    bool getAnimateFirstView()const;
    void setAnimateFirstView(bool animate);
    int getBaseline()override;
    std::string getAccessibilityClassName()const;
};
}//namespace
#endif
