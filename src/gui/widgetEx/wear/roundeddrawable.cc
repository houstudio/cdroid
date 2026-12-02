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
*/
#include <widgetEx/wear/roundeddrawable.h>
#include <core/cdroidefs.h>   // CDROID_PUBLIC_API (widgetex_styleable.h is this TU's first cdroid header)
#include <widgetEx/widgetex_styleable.h>

#include <drawable/gradientdrawable.h>
namespace cdroid{
using namespace cdroid::internal;

RoundedDrawable::RoundedDrawable() {
    mTmpBounds.setEmpty();
    mTmpBoundsF.setEmpty();
    mAlpha = 0xFF;
    mDrawable = nullptr;
    mBackgroundColor = Color::TRANSPARENT;
}

RoundedDrawable::~RoundedDrawable(){
    delete mDrawable;
}

void RoundedDrawable::inflate(Resources& r, XmlPullParser& parser, const AttributeSet& attrs,const Resources::Theme* theme){
    Drawable::inflate(r, parser, attrs, theme);
    // androidx R.styleable.RoundedDrawable (TypedArray; binary AXML ids)
    auto ta = obtainAttributes(r, theme, attrs, internal::R::styleable::RoundedDrawable);
    if (ta) {
        // androidx RoundedDrawable.java:105-108 reads android:src first.
        if (ta->hasValue(internal::R::styleable::RoundedDrawable_src)) {
            setDrawable(ta->getDrawable(internal::R::styleable::RoundedDrawable_src));
        }
        setRadius(ta->getDimensionPixelSize(internal::R::styleable::RoundedDrawable_radius, 0));
        setClipEnabled(ta->getBoolean(internal::R::styleable::RoundedDrawable_clipEnabled, false));
        setBackgroundColor(ta->getColor(internal::R::styleable::RoundedDrawable_backgroundColor, Color::TRANSPARENT));
    }
}

void RoundedDrawable::setDrawable(Drawable* drawable) {
    if (mDrawable==drawable) {
        return;
    }
    delete mDrawable;
    mDrawable = drawable;
    invalidateSelf();
}

Drawable* RoundedDrawable::getDrawable() {
    return mDrawable;
}

void RoundedDrawable::setBackgroundColor(int color) {
    mBackgroundColor = color;
    invalidateSelf();
}

int RoundedDrawable::getBackgroundColor() const{
    return mBackgroundColor;
}

void RoundedDrawable::setClipEnabled(bool clipEnabled) {
    if(mIsClipEnabled!=clipEnabled){
        mIsClipEnabled = clipEnabled;
        invalidateSelf();
    }
}

bool RoundedDrawable::isClipEnabled() const{
    return mIsClipEnabled;
}

void RoundedDrawable::onBoundsChange(const Rect& bounds) {
    mTmpBounds.width = bounds.width;
    mTmpBounds.height = bounds.height;
    mTmpBoundsF.width = bounds.width;
    mTmpBoundsF.height = bounds.height;
}

void RoundedDrawable::draw(Canvas& canvas) {
    Rect bounds = getBounds();
    if (mDrawable == nullptr || bounds.empty()) {
        return;
    }
    canvas.save();
    canvas.translate(bounds.left, bounds.top);
    // mTmpBoundsF is bounds translated to (0,0) and converted to RectF as drawRoundRect
    // requires. androidx paints the rounded background unconditionally
    // (RoundedDrawable.java:206-207); setAlpha scales both paints upstream,
    // the background takes it here.
    GradientDrawable::drawRoundedRect(canvas,mTmpBoundsF,mRadius,mRadius,mRadius,mRadius);
    canvas.set_color((mBackgroundColor & 0xffffffu) | (((unsigned)mAlpha & 0xffu) << 24));
    canvas.fill();
    if (mIsClipEnabled) {
        // Clip to a rounded rectangle
        GradientDrawable::drawRoundedRect(canvas,mTmpBoundsF,mRadius,mRadius,mRadius,mRadius);
        canvas.clip();
        mDrawable->setBounds(mTmpBounds);
        mDrawable->draw(canvas);
    } else {
        // Scale to fit the rounded rectangle
        const int minEdge = std::min(bounds.width, bounds.height);
        const int padding = (int) std::ceil(std::min(mRadius, minEdge / 2) * (1.f - 1.f / (float) std::sqrt(2.0)));
        mTmpBounds.inset(padding, padding);
        mDrawable->setBounds(mTmpBounds);
        mDrawable->draw(canvas);
        mTmpBounds.inset(-padding, -padding);
    }
    canvas.restore();
}

int RoundedDrawable::getOpacity() const{
    return PixelFormat::TRANSLUCENT;
}

void RoundedDrawable::setAlpha(int alpha) {
    // androidx sets it on both paints (draw applies it to the rounded
    // background; the content drawable keeps its own alpha).
    if (mAlpha != alpha) {
        mAlpha = alpha;
        invalidateSelf();
    }
}

int RoundedDrawable::getAlpha() const{
    return mAlpha;//mPaint.getAlpha();
}

void RoundedDrawable::setColorFilter(const cdroid::RefPtr<ColorFilter>& cf) {
    // TODO: cairo has no per-source color filter (tint emulates through
    // push/pop group) — deferred until that seam gains a Drawable hook.
}

void RoundedDrawable::setRadius(int radius) {
    mRadius = radius;
}

int RoundedDrawable::getRadius() const{
    return mRadius;

// DrawableInflater class-name registry (see drawable.h).
REGISTER_DRAWABLE(RoundedDrawable, "RoundedDrawable")
REGISTER_DRAWABLE(RoundedDrawable, "androidx.wear.widget.RoundedDrawable")

}

}/*endof namespace*/
