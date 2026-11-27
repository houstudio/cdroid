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
#ifndef __TEXTSWITCHER_H__
#define __TEXTSWITCHER_H__
#include <core/cdroidefs.h>
#include <widget/viewswitcher.h>

namespace cdroid{

class CDROID_PUBLIC_API TextSwitcher:public ViewSwitcher{
public:
    TextSwitcher(Context*ctx);   // AOSP TextSwitcher(Context)
    TextSwitcher(Context*ctx,const AttributeSet*atts);
    TextSwitcher(Context*ctx,const AttributeSet* attrs,int defStyleAttr);
    void addView(View* child, int index, ViewGroup::LayoutParams* params)override;
    /* Same C++ name-hiding guard as ViewSwitcher: AOSP's override never
       hides the base addView overloads - pull them in. */
    using ViewSwitcher::addView;
    void setText(const std::string&);
    void setCurrentText(const std::string& text);
    std::string getAccessibilityClassName()const override;
};

}
#endif
