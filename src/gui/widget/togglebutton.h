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
#ifndef __TOGGLE_BUTTON_H__
#define __TOGGLE_BUTTON_H__
#include <core/cdroidefs.h>
#include <widget/compoundbutton.h>
namespace cdroid{
class CDROID_PUBLIC_API ToggleButton:public CompoundButton{
private:
    float mDisabledAlpha;
    std::u16string mTextOn;   // u16: pool-native, per-flip zero transcode
    std::u16string mTextOff;
    Drawable*mIndicatorDrawable;
    void syncTextState();
    void updateReferenceToIndicatorDrawable(Drawable* backgroundDrawable);
protected:
    void drawableStateChanged()override;
public:
    ToggleButton(Context*ctx);
    ToggleButton(Context*ctx,const AttributeSet* attrs);
    ToggleButton(Context*ctx,const AttributeSet* attrs,int defStyleAttr);
    ToggleButton(Context*ctx,const AttributeSet* attrs,int defStyleAttr,int defStyleRes);
    const std::u16string& getTextOnU16()const;   // internal UTF-16 face
    const std::string getTextOn()const;   // boundary conversion
    void setTextOn(const std::u16string& textOn);
    void setTextOn(const std::string& textOn);
    const std::u16string& getTextOffU16()const;   // internal UTF-16 face
    const std::string getTextOff()const;   // boundary conversion
    void setTextOff(const std::u16string& textOff);
    void setTextOff(const std::string& textOff);
    float getDisabledAlpha() const;
    void setChecked(bool checked)override;
    void setBackground(Drawable* d)override;
    std::string getAccessibilityClassName()const override;
    std::string getButtonStateDescription()override;
};
}
#endif
