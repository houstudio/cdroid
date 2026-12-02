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
#include <drawable/colordrawable.h>
#include <drawable/colormatrix.h>
#include <cairomm/pattern.h>
#include <core/context.h>
#include <content/typedarray.h>
#include <core/cdroidefs.h>   // CDROID_PUBLIC_API (framework_styleable.h is this TU's first cdroid header)
#include <widget/framework_styleable.h>
#include <porting/cdlog.h>


namespace cdroid{
using namespace cdroid::internal;

ColorDrawable::ColorState::ColorState(){
    mTint = nullptr;
    mBaseColor= 0xFF000000;
    mUseColor = 0xFF000000;
    mTintMode = DEFAULT_TINT_MODE;
    mChangingConfigurations = 0;
}

ColorDrawable::ColorState::ColorState(const ColorState& state){
    mBaseColor= state.mBaseColor;
    mUseColor = state.mUseColor;
    mTint = state.mTint;
    mTintMode=state.mTintMode;
    mChangingConfigurations = state.mChangingConfigurations;
}

ColorDrawable* ColorDrawable::ColorState::newDrawable(){
    return new ColorDrawable(shared_from_this(), nullptr);
}

Drawable* ColorDrawable::ColorState::newDrawable(Resources* res){
    return new ColorDrawable(shared_from_this(), res);
}

int ColorDrawable::ColorState::getChangingConfigurations()const{
    return mChangingConfigurations;
}

ColorDrawable::ColorDrawable() : ColorDrawable(0) {
}

ColorDrawable::ColorDrawable(int color){
    mColorState=std::make_shared<ColorState>();
    mMutated = false;
    mTintFilter = nullptr;
    setColor(color);
}

ColorDrawable::ColorDrawable(std::shared_ptr<ColorState> state, Resources* res){
    mColorState = state;
    mTintFilter = nullptr;
    mMutated = false;
}

ColorDrawable::~ColorDrawable(){
}

void ColorDrawable::inflate(Resources&r,XmlPullParser&parser,const AttributeSet&atts,const Resources::Theme* theme){
    Drawable::inflate(r,parser,atts, theme);
    auto ta = obtainAttributes(r, theme, atts, R::styleable::ColorDrawable);
    if (ta) {
        // AOSP: extract the theme attributes for later re-resolution (applyTheme).
        mColorState->mThemeAttrs = ta->extractThemeAttrs();
        mColorState->mBaseColor = ta->getColor(R::styleable::ColorDrawable_color, mColorState->mBaseColor);
    }
    mColorState->mUseColor = mColorState->mBaseColor;
}

// AOSP ColorDrawable.canApplyTheme/applyTheme.
bool ColorDrawable::canApplyTheme(){
    return (mColorState && !mColorState->mThemeAttrs.empty()) || Drawable::canApplyTheme();
}

void ColorDrawable::applyTheme(const Resources::Theme& t){
    Drawable::applyTheme(t);
    if (mColorState && !mColorState->mThemeAttrs.empty()) {
        auto a = t.resolveAttributes(mColorState->mThemeAttrs, R::styleable::ColorDrawable);
        if (a) {
            mColorState->mBaseColor = a->getColor(R::styleable::ColorDrawable_color, mColorState->mBaseColor);
            // AOSP (ColorDrawable.java:329-333 + :309) re-extracts from the
            // resolved array: an attr the theme could not resolve stays
            // pending instead of being dropped. (Sibling subclasses still
            // clear unconditionally — a per-class re-extract port is a
            // separate family-wide pass.)
            mColorState->mThemeAttrs = a->extractThemeAttrs();
        } else {
            mColorState->mThemeAttrs.clear();
        }
    }
    mColorState->mUseColor = mColorState->mBaseColor;
}

std::shared_ptr<Drawable::ConstantState>ColorDrawable::getConstantState(){
    // Sync the instance changingConfigurations into the state snapshot before returning so
    // callers re-fetching getConstantState see the current value (mirrors VectorDrawable).
    mColorState->mChangingConfigurations = getChangingConfigurations();
    return std::dynamic_pointer_cast<ConstantState>(mColorState);
}

ColorDrawable*ColorDrawable::mutate(){
    if (!mMutated && (Drawable::mutate() == this)) {
        mColorState=std::make_shared<ColorState>(*mColorState);
        mMutated = true;
    }
    return this;    
}

void ColorDrawable::clearMutated(){
    Drawable::clearMutated();
    mMutated=false;
}

void ColorDrawable::setColor(int color){
    if (mColorState->mBaseColor != color || mColorState->mUseColor != color) {
        mColorState->mBaseColor = mColorState->mUseColor = color;
        invalidateSelf();
    }
}

int ColorDrawable::getColor()const{
    return mColorState->mUseColor;
}

int ColorDrawable::getAlpha()const{
    return mColorState->mUseColor >>24;
}

void ColorDrawable::setAlpha(int alpha){
    alpha&=0xFF;
    alpha += alpha >> 7;  // androidx ColorDrawable.setAlpha: map 0..255 into 0..256
    const int baseAlpha = (unsigned int)mColorState->mBaseColor >> 24;
    const int useAlpha = (baseAlpha * alpha) >> 8;  // androidx: baseAlpha * alpha / 256
    const int useColor = ((unsigned int)mColorState->mBaseColor << 8 >> 8) | (useAlpha << 24);
    if (mColorState->mUseColor != useColor) {
        mColorState->mUseColor = useColor;
        invalidateSelf();
    }
}

bool ColorDrawable::onStateChange(const std::vector<int>&stateSet){
    if (mColorState->mTint && mColorState->mTintMode != PorterDuff::Mode::NOOP) {
        mTintFilter = updateTintFilter(mTintFilter, mColorState->mTint, mColorState->mTintMode);
        return true;
    }
    // AOSP: no tint mode => no change to report (a NOOP-mode tint kept
    // returning true, forcing needless re-selection on every setState).
    return false;
}

int ColorDrawable::getChangingConfigurations()const{
    return Drawable::getChangingConfigurations() | mColorState->getChangingConfigurations();
}

void ColorDrawable::setTintList(const RefPtr<ColorStateList>& tint){
    if( mColorState->mTint!=tint ){
        mColorState->mTint = tint;
        mTintFilter = updateTintFilter(mTintFilter, tint, mColorState->mTintMode);
        invalidateSelf();
    }
}

void ColorDrawable::setTintMode(int tintMode) {
    mColorState->mTintMode = tintMode;
    mTintFilter = updateTintFilter(mTintFilter, mColorState->mTint, tintMode);
    LOGV("tintmode=%d",tintMode);
    invalidateSelf();
}

bool ColorDrawable::isStateful()const{
    return mColorState->mTint && mColorState->mTint->isStateful();
}

bool ColorDrawable::hasFocusStateSpecified()const{
    return mColorState->mTint && mColorState->mTint->hasFocusStateSpecified();
}

int ColorDrawable::getOpacity() const{
    if (mTintFilter /*|| mPaint.getColorFilter() != null*/) {
       return PixelFormat::TRANSLUCENT;
    }
    switch (mColorState->mUseColor >> 24) {
    case 255:return PixelFormat::OPAQUE;
    case 0 : return PixelFormat::TRANSPARENT;
    }
    return PixelFormat::TRANSLUCENT;
}

void ColorDrawable::getOutline(Outline& outline) {
    outline.setRect(getBounds());
    outline.setAlpha(getAlpha() / 255.0f);
}

void ColorDrawable::draw(Canvas&canvas){
    LOGV("%p color=%x  bounds=%d,%d-%d,%d mTintFilter=%p",this,mColorState->mUseColor,
	mBounds.left,mBounds.top,mBounds.width,mBounds.height,mTintFilter);
    /* AOSP ColorDrawable.java:113: the filter rides mPaint through the single
     * drawRect — no offscreen layer. The content is always a pixel-aligned
     * uniform rect, so it takes the once-filtered constant directly; a
     * transformed canvas (the bypass declines) falls through to the group. */
    ColorFilter* const filter = mColorFilter ? mColorFilter.get() : mTintFilter.get();
    if (filter) {
        const uint32_t c = mColorState->mUseColor;
        if (drawTintedUniformRect(canvas, mBounds, Cairo::SolidPattern::create_rgba(
                ((c>>16)&0xFF)/255.f, ((c>>8)&0xFF)/255.f, (c&0xFF)/255.f, ((c>>24)&0xFF)/255.f),
                filter))
            return;
    }
    canvas.save();
    ColorFilter* tintFilter = beginTintGroup(canvas, mBounds, mTintFilter.get());
    if((mColorState->mUseColor>>24)||tintFilter){
        canvas.set_color(mColorState->mUseColor);
        /*HANDLE handler = canvas.getHandler();
        if(handler&&(mBounds.width==1024||mBounds.width==600)){
            GFXFillRect(handler,nullptr,mColorState->mUseColor,GOP_SRC_COPY);
        }else*/{
            canvas.rectangle(getBounds());
            canvas.fill();
        }
    }
    if(tintFilter) endTintGroup(canvas, mBounds, tintFilter);
    canvas.restore();
}


// DrawableInflater class-name registry (see drawable.h).
REGISTER_DRAWABLE(ColorDrawable, "color")

}

