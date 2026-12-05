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
#include <drawable/ripplebackground.h>
#include <drawable/rippledrawable.h>

namespace cdroid{

RippleComponent::RippleComponent(RippleDrawable* owner,const Rect& bounds)
    :mOwner(owner),mBounds(bounds){
    mHasMaxRadius =false;
}

void RippleComponent::onBoundsChange() {
    if (!mHasMaxRadius) {
        mTargetRadius = getTargetRadius(mBounds);
        onTargetRadiusChanged(mTargetRadius);
    }
}

void RippleComponent::setup(float maxRadius, int densityDpi) {
    if (maxRadius >= 0) {
        mHasMaxRadius = true;
        mTargetRadius = maxRadius;
    } else {
        mTargetRadius = getTargetRadius(mBounds);
    }

    /*AOSP: mDensityScale = densityDpi * DisplayMetrics.DENSITY_DEFAULT_SCALE
      (DENSITY_DEFAULT_SCALE = 1/160). The hardcoded 1.0 left pixel-based
      constants unscaled on any non-mdpi density.*/
    mDensityScale = densityDpi * (1.0f / 160.f);

    onTargetRadiusChanged(mTargetRadius);
}

float RippleComponent::getTargetRadius(const Rect& bounds){
    const float halfWidth = bounds.width / 2.0f;
    const float halfHeight = bounds.height / 2.0f;
    return (float) std::sqrt(halfWidth * halfWidth + halfHeight * halfHeight);
}

void RippleComponent::getBounds(Rect& bounds){
    const int r = (int)std::ceil(mTargetRadius);
    bounds.set(-r, -r, r+r, r+r);
}

void RippleComponent::invalidateSelf(){
    mOwner->invalidateSelf(false);
}

void RippleComponent::onHotspotBoundsChanged(){
    /*AOSP RippleComponent.onHotspotBoundsChanged — NOT a no-op there: with
      mBounds now a live reference to the owner's hotspot bounds, a bounds
      or hotspot change must refresh the RADIUS_AUTO target (it recomputed
      over a stale by-value copy before, if at all).*/
    if (!mHasMaxRadius) {
        mTargetRadius = getTargetRadius(mBounds);
        onTargetRadiusChanged(mTargetRadius);
    }
}

void RippleComponent::onTargetRadiusChanged(float targetRadius){
}


/////////////////////////////////////////////////////////////////////////////////////////////////////
RippleBackground::RippleBackground(RippleDrawable* owner,const Rect& bounds, bool isBounded):RippleComponent(owner,bounds){
    mIsBounded = isBounded;
    mAnimator = nullptr;
}

RippleBackground::~RippleBackground(){
    delete mAnimator;
}

bool RippleBackground::isVisible()const{
    return mOpacity > 0;
}

void RippleBackground::draw(Canvas& c,float paintAlpha){
    /*AOSP RippleBackground.draw: paint alpha = paintAlpha (the ripple
      color's alpha) * mOpacity. The canvas is the paint here — the caller
      pre-bakes that product into the color before each draw, so nothing
      to modulate inside; the old commented math duplicated it (the color
      arrived at full alpha and focus/hover halos rendered over-bright).*/
    c.arc(0,0,mTargetRadius,0,M_PI*2.f);
    c.fill();
}

void RippleBackground::drawMasked(Canvas& c,const Cairo::RefPtr<Cairo::ImageSurface>& mask,double mx,double my){
    /*Per-draw masked-paint contract (see RippleComponent::drawMasked) —
      geometry = the centered halo circle, the opacity already baked into
      the caller's color; vs the old group form this keeps the under-circle's
      am*(1-am) slice in partial coverage (pinned by RippleMaskSemantics).*/
    c.save();
    c.arc(0,0,mTargetRadius,0,M_PI*2.f);
    c.clip();
    c.mask(mask,mx,my);
    c.restore();
}

void RippleBackground::setState(bool focused, bool hovered, bool pressed){
    if (!mFocused) {
        focused = focused && !pressed;
    }
    if (!mHovered) {
        hovered = hovered && !pressed;
    }
    if (mHovered != hovered || mFocused != focused) {
        mHovered = hovered;
        mFocused = focused;
        onStateChanged();
    }
}

class RippleBackground::COPACITY:public FloatProperty{
public:
    COPACITY():FloatProperty("opacity") {}
    void set(void*object, const AnimateValue& value)const {
        ((RippleBackground*)object)->mOpacity = GET_VARIANT(value,float);
        ((RippleBackground*)object)->invalidateSelf();;
    }
    AnimateValue get(void* object)const {
        return ((RippleBackground*)object)->mOpacity;
    }
};
const RippleBackground::COPACITY RippleBackground::OPACITY;

void RippleBackground::onStateChanged(){
    float newOpacity = mFocused ? .6f : mHovered ? .2f : .0f;
    if (mAnimator != nullptr) {
        mAnimator->cancel();
        delete mAnimator;
        mAnimator = nullptr;
    }
    mAnimator = ObjectAnimator::ofFloat(this, &OPACITY, {newOpacity});
    mAnimator->setDuration(OPACITY_DURATION);
    mAnimator->setInterpolator(LinearInterpolator::Instance);
    mAnimator->addUpdateListener(ValueAnimator::AnimatorUpdateListener([this](ValueAnimator&anim){
        PropertyValuesHolder*fp=anim.getValues(0);
        mOpacity = GET_VARIANT(fp->getAnimatedValue(),float);
        invalidateSelf();
    }));

    mAnimator->start();
}

void RippleBackground::jumpToFinal(){
    if (mAnimator) {
        mAnimator->end();
        delete mAnimator;
        mAnimator = nullptr;
    }
}

}
