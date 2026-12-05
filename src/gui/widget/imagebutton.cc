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
#include<widget/imagebutton.h>
#include <core/cdroidefs.h>   // CDROID_PUBLIC_API (internal_R.h is this TU's first cdroid header)
#include <widget/internal_R.h>
#include<cdlog.h>
#include<app.h>
namespace cdroid{
using namespace cdroid::internal;

DECLARE_WIDGET2(ImageButton, "android.widget.ImageButton");

ImageButton::ImageButton(Context*ctx)
    :ImageButton(ctx,nullptr){}

ImageButton::ImageButton(Context*ctx,const AttributeSet* attrs):ImageButton(ctx,attrs,cdroid::internal::R::attr::imageButtonStyle){}

ImageButton::ImageButton(Context*ctx,const AttributeSet* pAttrs,int defStyleAttr)
  :ImageView(ctx,pAttrs, defStyleAttr){
}

PointerIcon* ImageButton::onResolvePointerIcon(MotionEvent& event, int pointerIndex){
    // android-36 ImageButton.java:106-114 — same gated arrow/hand as Spinner.
    if ((getPointerIcon() == nullptr) && isClickable() && isEnabled()
            && event.isFromSource(InputDevice::SOURCE_MOUSE)) {
        const int pointerIcon = View::sEnableArrowIconOnHoverWhenClickable
                ? PointerIcon::TYPE_ARROW : PointerIcon::TYPE_HAND;
        return PointerIcon::getSystemIcon(getContext(), pointerIcon);
    }
    return ImageView::onResolvePointerIcon(event, pointerIndex);
}

bool ImageButton::onSetAlpha(int alph){
    return false;
}

std::string ImageButton::getAccessibilityClassName()const{
    return "ImageButton";
}

}
