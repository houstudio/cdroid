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
#include <core/cdroidefs.h>   // CDROID_PUBLIC_API (internal_R.h is this TU's first cdroid header)
#include <widget/internal_R.h>
#include <core/context.h>
#include <widget/togglebutton.h>
#include <core/cdroidefs.h>   // CDROID_PUBLIC_API (framework_styleable.h is this TU's first cdroid header)
#include <widget/framework_styleable.h>
#include <cdlog.h>

namespace cdroid{
using namespace cdroid::internal;
#define NO_ALPHA 0xFF

DECLARE_WIDGET2(ToggleButton, "android.widget.ToggleButton");

ToggleButton::ToggleButton(Context*ctx)
    :ToggleButton(ctx,nullptr){}

ToggleButton::ToggleButton(Context*ctx,const AttributeSet* attrs):ToggleButton(ctx,attrs,cdroid::internal::R::attr::buttonStyleToggle){}

ToggleButton::ToggleButton(Context*ctx,const AttributeSet* pAttrs,int defStyleAttr)
  :ToggleButton(ctx,pAttrs,defStyleAttr,0){
}

ToggleButton::ToggleButton(Context*ctx,const AttributeSet* pAttrs,int defStyleAttr,int defStyleRes)
  :CompoundButton(ctx,pAttrs, defStyleAttr, defStyleRes){
    mIndicatorDrawable=nullptr;
    // Phase 2: TypedArray (binary AXML typed resolution). ta=null → text XML fallback.
    auto ta = ctx->obtainStyledAttributes(pAttrs, R::styleable::ToggleButton, defStyleAttr);
    

    setTextOn(ta->getText(R::styleable::ToggleButton_textOn));
    setTextOff(ta->getText(R::styleable::ToggleButton_textOff));
    mDisabledAlpha= ta->getFloat(R::styleable::ToggleButton_disabledAlpha,0.5f);

}

void ToggleButton::setChecked(bool checked){
    CompoundButton::setChecked(checked);
    syncTextState();
}

const std::u16string& ToggleButton::getTextOnU16()const{
    return mTextOn;
}

const std::string ToggleButton::getTextOn()const{
    return TextUtils::utf16_utf8(mTextOn);   // boundary conversion
}

void ToggleButton::setTextOn(const std::u16string& textOn){
    mTextOn = textOn;
    syncTextState();
}

void ToggleButton::setTextOn(const std::string& textOn){
    mTextOn = TextUtils::utf8_utf16(textOn);   // boundary conversion
    syncTextState();
}

const std::u16string& ToggleButton::getTextOffU16()const{
    return mTextOff;
}

const std::string ToggleButton::getTextOff()const{
    return TextUtils::utf16_utf8(mTextOff);   // boundary conversion
}

void ToggleButton::setTextOff(const std::u16string& textOff){
    mTextOff = textOff;
    syncTextState();
}

void ToggleButton::setTextOff(const std::string& textOff){
    mTextOff = TextUtils::utf8_utf16(textOff);   // boundary conversion
    syncTextState();
}

float ToggleButton::getDisabledAlpha() const{
    return mDisabledAlpha;
}

void ToggleButton::syncTextState(){
    const bool checked = isChecked();
    if (checked && !mTextOn.empty()) {
        setText(mTextOn);
    } else if (!checked && !mTextOff.empty()) {
        setText(mTextOff);
    }
}

void ToggleButton::drawableStateChanged() {
    CompoundButton::drawableStateChanged();
    if (mIndicatorDrawable != nullptr) {
        mIndicatorDrawable->setAlpha(isEnabled() ? NO_ALPHA : (int) (NO_ALPHA * mDisabledAlpha));
    }
}

void ToggleButton::updateReferenceToIndicatorDrawable(Drawable* backgroundDrawable) {
    if (dynamic_cast<LayerDrawable*>(backgroundDrawable)) {
        LayerDrawable* layerDrawable = (LayerDrawable*) backgroundDrawable;
        mIndicatorDrawable =layerDrawable->findDrawableByLayerId(R::id::toggle);//com.android.internal.R.id.toggle);
    } else {
        mIndicatorDrawable = nullptr;
    }
}

void ToggleButton::setBackground(Drawable* d){
    CompoundButton::setBackground(d);
    updateReferenceToIndicatorDrawable(d);
}

std::string ToggleButton::getAccessibilityClassName()const{
    return "ToggleButton";
}

std::string ToggleButton::getButtonStateDescription() {
    if (isChecked()) {
        return mTextOn.empty() ? mContext->getString(R::string::capital_on)
                : TextUtils::utf16_utf8(mTextOn);   // a11y utf8 face
    } else {
        return mTextOff.empty() ? mContext->getString(R::string::capital_off)
                : TextUtils::utf16_utf8(mTextOff);   // a11y utf8 face
    }
}
}

