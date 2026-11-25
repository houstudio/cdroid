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
#ifndef __RIPPLE_DRAWABLE_H__
#define __RIPPLE_DRAWABLE_H__
#include <core/cdroidefs.h>
#include <drawable/layerdrawable.h>
#include <drawable/rippleforeground.h>
#include <content/typedarray.h>

namespace cdroid{

class CDROID_PUBLIC_API RippleDrawable:public LayerDrawable{
private:
    static constexpr int BACKGROUND_OPACITY_DURATION= 80;
    static constexpr int DEFAULT_EFFECT_COLOR = 0x8dffffff;
    static constexpr int RADIUS_AUTO = -1;
    static constexpr int MASK_UNKNOWN = -1;
    static constexpr int MASK_NONE = 0;
    static constexpr int MASK_CONTENT = 1;
    static constexpr int MASK_EXPLICIT = 2;
    static constexpr int MAX_RIPPLES = 10;
    static constexpr int STYLE_SOLID = 0;
    static constexpr int STYLE_PATTERNED = 1;
    static constexpr bool FORCE_PATTERNED_STYLE = true;
private:
    class CDROID_PUBLIC_API RippleState:public LayerDrawable::LayerState{
    public:
        std::vector<int>mTouchThemeAttrs;
        int mMaxRadius;
        int mRippleStyle=FORCE_PATTERNED_STYLE?STYLE_PATTERNED:STYLE_SOLID;
        RefPtr<ColorStateList>mColor;
        RefPtr<ColorStateList>mEffectColor;
        RippleState(LayerState* orig, RippleDrawable* owner, Resources* res);
        ~RippleState()override;
        void onDensityChanged(int sourceDensity, int targetDensity)override;
        void applyDensityScaling(int sourceDensity, int targetDensity);
        RippleDrawable*newDrawable()override;
        Drawable*newDrawable(Resources* res)override;
        int getChangingConfigurations()const override;
        bool canApplyTheme()override;
    };

    Rect mHotspotBounds;
    Rect mDrawingBounds;
    Rect mDirtyBounds;
    std::shared_ptr<RippleState>mState;
    Drawable* mMask;/*The masking layer, e.g. the layer with id R.id.mask. */
    RippleBackground* mBackground;
 
    // android-35 declares these bare (RippleDrawable.java:190-232) relying on Java's
    // implicit zero-defaults; the C++ port must spell them out or the first read is
    // uninitialised — 3c9a21a12's unconditional draw-pass consumption of
    // mRunBackgroundAnimation exposed exactly that (vg: uninit at :524).
    bool mHasValidMask = false;
    /*AOSP mMaskBuffer: the ALPHA_8 bitmap the mask (or the non-opaque
      content) is rasterized into by updateMaskShaderIfNeeded(); the solid
      path's paint carries it as a BitmapShader so ripple/background
      circles only show through the mask's alpha. Cairo equivalent of the
      ALPHA_8+BitmapShader composite: an A8 ImageSurface used as the mask
      of a drawing group (drawBackgroundAndRipples).*/
    Cairo::RefPtr<Cairo::ImageSurface> mMaskBuffer;
    bool mRippleActive = false;
    bool mHasPending = false;
    bool mOverrideBounds = false;
    bool mForceSoftware = false;
    bool mAddRipple = false;
    bool mRunBackgroundAnimation = false;
    bool mExitingAnimation = false;
    float mPendingX = 0.f;
    float mPendingY = 0.f;
    std::vector<RippleForeground*>mExitingRipples;
    int  mDensity = 0;
    float mBackgroundOpacity = 0.f;
    float mTargetBackgroundOpacity = 0.f;
    RippleForeground* mRipple = nullptr;
    ValueAnimator*mBackgroundAnimation = nullptr;
private:
    RippleDrawable(std::shared_ptr<RippleState> state, Resources* res);
    void cancelExitingRipples();
    void setRippleActive(bool active);
    void setBackgroundActive(bool hovered, bool focused, bool pressed);
    bool isBounded()const;
    void tryRippleEnter();
    void tryRippleExit();
    void clearHotspots();
    void onHotspotBoundsChanged();
    void updateLocalState();
    int  getMaskType();
    void updateMaskShaderIfNeeded();
    void drawContent(Canvas& canvas);
    void drawBackgroundAndRipples(Canvas& canvas);
    void drawMask(Canvas& canvas);
    void drawSolid(Canvas& canvas);
    void exitPatternedBackgroundAnimation();
    void startPatternedAnimation();
    void exitPatternedAnimation();
    void enterPatternedBackgroundAnimation(bool focused, bool hovered);
    void startBackgroundAnimation();
    void updateStateFromTypedArray(const TypedArray& a);
    // Cancel + free the patterned background animator (android-35 leans on
    // GC for this at :832-838/:856-868; the port owns it — see the .cc).
    void freeBackgroundAnimation();
    // android-35 RippleDrawable.verifyRequiredAttributes: logs when <ripple>
    // carries no color (resolved now or pending in mTouchThemeAttrs).
    void verifyRequiredAttributes(const TypedArray& a);
protected:
    bool onStateChange(const std::vector<int>&stateSet)override;
    void onBoundsChange(const Rect& bounds)override;
    // LayerDrawable::mutate() builds the post-mutate constant state via createConstantState.
    // Ripple overrides it so the new state is a RippleState (preserving mColor/mEffectColor/
    // mMaxRadius) instead of a plain LayerState that would drop the ripple-specific fields.
    std::shared_ptr<LayerDrawable::LayerState> createConstantState(LayerDrawable::LayerState* state,
            Resources* res) override;
public:
    RippleDrawable();
    RippleDrawable(const RefPtr<ColorStateList>& color,Drawable* content,Drawable* mask);
    ~RippleDrawable()override;
    void jumpToCurrentState()override;
    RippleDrawable* mutate()override;
    int  getOpacity()const override;
    int  getChangingConfigurations()const override;
    bool setVisible(bool visible, bool restart)override;
    bool isProjected()const;
    bool isStateful()const override;
    bool hasFocusStateSpecified()const override;
    void setColor(const RefPtr<ColorStateList>& color);
    // Sets/returns the ripple effect color (androidx/API31+ Dual-tone concept, distinct from the
    // base ripple color). Default is DEFAULT_EFFECT_COLOR (0x8dffffff), per AOSP.
    void setEffectColor(const RefPtr<ColorStateList>& color);
    RefPtr<ColorStateList> getEffectColor() const;
    void setRadius(int radius);
    int  getRadius()const;
    bool setDrawableByLayerId(int id, Drawable* drawable)override;
    void setPaddingMode(int mode)override;
    bool canApplyTheme()override;
    void applyTheme(const Resources::Theme& t)override;
    void getHotspotBounds(Rect&out)const override;
    void setHotspot(float x,float y)override;
    void setHotspotBounds(int left,int top,int w,int h)override;
    void draw(Canvas& canvas)override;
    void invalidateSelf()override;
    void invalidateSelf(bool invalidateMask);
    void pruneRipples();
    Rect getDirtyBounds() const override;
    void inflate(Resources& r,XmlPullParser&,const AttributeSet&atts,const Resources::Theme* theme)override;
};

}
#endif
