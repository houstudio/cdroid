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
#ifndef __VIEWSWITCHER_H__
#define __VIEWSWITCHER_H__
#include <core/cdroidefs.h>
#include <widget/viewanimator.h>

namespace cdroid{

class CDROID_PUBLIC_API ViewSwitcher:public ViewAnimator{
public:
    typedef std::function<View*()>ViewFactory;
private:
    ViewFactory mFactory;
    View*obtainView();
public:
    ViewSwitcher(Context*ctx);   // AOSP ViewSwitcher(Context)
    ViewSwitcher(Context*ctx,const AttributeSet*atts);
    ViewSwitcher(Context*ctx,const AttributeSet* attrs,int defStyleAttr);
    std::string getAccessibilityClassName()const override{return "ViewSwitcher";}
    void addView(View* child, int index, ViewGroup::LayoutParams* params)override;
    /* C++ name-hiding guard: AOSP's override never hides the base addView
       overloads (Java has no hiding); pull them in so the CTS's 1-arg
       addView(view) calls compile and dispatch into the two-children gate. */
    using ViewGroup::addView;
    View* getNextView();
    void setFactory(ViewFactory factory);
    void reset();
};

}

#endif
