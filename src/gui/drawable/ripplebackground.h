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
#ifndef __RIPPLE_COMPONENT_H__
#define __RIPPLE_COMPONENT_H__
#include <core/cdroidefs.h>
#include <animation/objectanimator.h>

namespace cdroid{
class CDROID_PUBLIC_API RippleComponent{
private:
    bool mHasMaxRadius;
    static float getTargetRadius(const Rect& bounds);
protected:
    class RippleDrawable* mOwner;
    /*AOSP RippleComponent.mBounds is a live reference to the owner's
      mHotspotBounds ("may be modified by the owner") — a by-value copy
      went stale the moment the owner's hotspot bounds changed, so
      RADIUS_AUTO never recomputed. Bind the reference to the passed
      member (components die with their owner, never reassigned).*/
    const Rect& mBounds;
    /** How big this ripple should be when fully entered. */
    float mTargetRadius;
    /** Screen density used to adjust pixel-based constants. */
    float mDensityScale;

    void invalidateSelf();
    virtual void onTargetRadiusChanged(float targetRadius);
public:
    RippleComponent(RippleDrawable* owner,const Rect& bounds);
    virtual ~RippleComponent()=default;
    virtual void onHotspotBoundsChanged();
    virtual void onBoundsChange();
    void setup(float maxRadius, int densityDpi);
    void getBounds(Rect& bounds);

    /* android-36 draws EVERY ripple component with the ONE masked paint
     * (RippleDrawable.updateRipplePaint :1238-1250: shader = A8 mask,
     * BitmapShader + colorFilter = SRC_IN full-alpha color) — the mask
     * multiplies each component's alpha on ITS OWN draw before that draw's
     * SRC_OVER (RippleDrawable.java:1166-1197). That per-draw protocol is
     * the component contract, so it lives here as the C++ form: clip this
     * component's own geometry (the mask supplies alpha — a plain fill
     * would paint the whole mask shape), then mask() with the caller's
     * already-modulated color. (mx, my) is the mask's top-left in the
     * CURRENT user space — the translation drawBackgroundAndRipples passes
     * = AOSP's shader localMatrix setTranslate(bounds.left - x,
     * bounds.top - y). The AOSP base declares no draw of its own, hence
     * pure. */
    virtual void drawMasked(Canvas& c,const Cairo::RefPtr<Cairo::ImageSurface>& mask,
            double mx,double my)=0;
};

class CDROID_PUBLIC_API RippleBackground:public RippleComponent{
private:
    class COPACITY;
    static const COPACITY OPACITY;
    static constexpr  int OPACITY_DURATION = 80;
    ValueAnimator* mAnimator;
    float mOpacity = 0;
    bool mIsBounded;
    bool mFocused = false;
    bool mHovered = false;

    void onStateChanged();
public:
    RippleBackground(RippleDrawable* owner,const Rect& bounds, bool isBounded);
    ~RippleBackground()override;
    bool isVisible()const;
    float getOpacity()const{return mOpacity;}
    void draw(Canvas& c,float alpha);
    /* RippleComponent::drawMasked — the centered halo circle (AOSP
     * RippleBackground.draw:56-62 through the masked paint). */
    void drawMasked(Canvas& c,const Cairo::RefPtr<Cairo::ImageSurface>& mask,double mx,double my)override;
    void setState(bool focused, bool hovered, bool pressed);
    void jumpToFinal();
};

}/*endof namespace*/
#endif/*__RIPPLE_COMPONENT_H__*/
