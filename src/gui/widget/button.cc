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
#include <widget/button.h>
#include <core/cdroidefs.h>   // CDROID_PUBLIC_API (internal_R.h is this TU's first cdroid header)
#include <widget/internal_R.h>

namespace cdroid{
using namespace cdroid::internal;

DECLARE_WIDGET2(Button, "android.widget.Button");

Button::Button(Context*ctx)
    :Button(ctx,nullptr){}

Button::Button(Context*ctx,const AttributeSet* attrs):Button(ctx,attrs,cdroid::internal::R::attr::buttonStyle){}

Button::Button(Context*ctx,const AttributeSet* pAttrs,int defStyleAttr):TextView(ctx,pAttrs, defStyleAttr){
}

Button::~Button() {
}

PointerIcon* Button::onResolvePointerIcon(MotionEvent& event, int pointerIndex) {
    // android-36 Button.java:200-214 — the pointer default IS the arrow under
    // the flag, so only the flag-off flavor installs the hand explicitly.
    if (!View::sEnableArrowIconOnHoverWhenClickable && (getPointerIcon() == nullptr)
            && isClickable() && isEnabled()
            && event.isFromSource(InputDevice::SOURCE_MOUSE)) {
        return PointerIcon::getSystemIcon(getContext(), PointerIcon::TYPE_HAND);
    }
    return TextView::onResolvePointerIcon(event, pointerIndex);
}

std::string Button::getAccessibilityClassName()const{
    return "Button";
}
}//endof namespace

