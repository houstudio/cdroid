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
#ifndef __DRAWABLE_H__
#define __DRAWABLE_H__
#include <core/cdroidefs.h>
#include <core/classloader.h>
#include <core/canvas.h>
#include <drawable/stateset.h>
#include <drawable/colorstatelist.h>
#include <drawable/colorfilters.h>
#include <core/xmlpullparser.h>
#include <core/attributeset.h>
#include <core/porterduff.h>
#include <core/context.h>
#include <content/resources.h>
#include <view/gravity.h>
#include <core/insets.h>
#include <core/outline.h>
#include <vector>

namespace cdroid{
class ColorStateList;
class Context;
class Property;
class Resources;

class CDROID_PUBLIC_API Animatable {
public:
    /** Starts the drawable's animation.  */
    virtual void start()=0;
    /** Stops the drawable's animation.  */
    virtual void stop()=0;
    /* Indicates whether the animation is running.
     * @return True if the animation is running, false otherwise.  */
    virtual bool isRunning()=0;
};

class CDROID_PUBLIC_API Animatable2:public Animatable{
public:
    class AnimationCallback:public EventSet{
    public:
        CallbackBase<void,Drawable&> onAnimationStart;
        CallbackBase<void,Drawable&> onAnimationEnd;
    };
    virtual void registerAnimationCallback(const AnimationCallback& callback)=0;
    virtual bool unregisterAnimationCallback(const AnimationCallback& callback)=0;
};

enum PixelFormat{
    UNKNOWN=0,
    TRANSLUCENT=1,
    TRANSPARENT=2,
    OPAQUE=3
};

class CDROID_PUBLIC_API Drawable{
public:
    class Callback{
    public:
        virtual ~Callback()=default;
        virtual void invalidateDrawable(Drawable& who)=0;
        virtual void scheduleDrawable(Drawable& who,const Runnable& what, int64_t when)=0;
        virtual void unscheduleDrawable(Drawable& who,const Runnable& what)=0;
    };
    class ConstantState{
    public:
        std::string mResource;
    public:
        virtual Drawable* newDrawable()=0;
        virtual Drawable* newDrawable(Resources* res);
        virtual int getChangingConfigurations()const=0;
        // AOSP ConstantState.canApplyTheme(): false unless a subclass holds
        // unresolved theme attrs.
        virtual bool canApplyTheme(){return false;}
        /* Memory face for the byte-budgeted DrawableCache LRU: the decoded
         * pixel payload of this state (base default = the struct itself;
         * bitmap states override with width*height*4). Coarse on purpose. */
        virtual uint64_t estimateMemoryBytes()const{ return 64; }
        virtual ~ConstantState();
    };
    enum{
        DEFAULT_TINT_MODE=PorterDuff::Mode::SRC_IN
    };
    static constexpr int DEFAULT_BLEND_MODE = BlendMode::SRC_OVER; /* androidx BlendMode DEFAULT_BLEND_MODE */
protected:
    bool mVisible;
    int mLevel;
    int mLayoutDirection;
    int mChangingConfigurations;
    int mSrcDensityOverride;
    Rect mBounds;
    cdroid::RefPtr<ColorFilter>mColorFilter;
    Callback*mCallback;
    std::vector<int>mStateSet;
    cdroid::RefPtr<PorterDuffColorFilter> updateTintFilter(const cdroid::RefPtr<PorterDuffColorFilter>& tintFilter,const cdroid::RefPtr<ColorStateList>& tint,int tintMode);
    /* Cairo has no per-pixel source filter, so color filtering is emulated by
     * isolating the drawable's content into an offscreen group, transforming the
     * group pixels, then compositing the group back. beginTintGroup/endTintGroup
     * own that lifecycle so every drawable shares one correct, allocation-light path
     * (PorterDuff needs no extra surface beyond the group itself).
     *
     * beginTintGroup pushes a group (clipped to clipRect in the current user space)
     * iff a filter is in effect, and returns that filter (or nullptr). mColorFilter
     * overrides the passed-in tint filter (Android: setColorFilter beats tint), so
     * ImageView/Drawable::setColorFilter takes effect here. endTintGroup applies the
     * filter onto the live group, pops it and paints the result back; it MUST be
     * called only when begin returned non-null, with the same filter. */
    ColorFilter* beginTintGroup(Canvas& canvas, const Rect& clipRect, ColorFilter* filter);
    void endTintGroup(Canvas& canvas, const Rect& filterRect, ColorFilter* filter);

    /* AOSP rides the tint/color filter on the paint's single fill — ColorDrawable
     * sets it on mPaint then drawRect()s once (ColorDrawable.java:113), and
     * GradientDrawable only builds an offscreen layer behind useLayer (the
     * stroke+alpha+filter case, GradientDrawable.java:756). cairo has no paint
     * filter, so begin/endTintGroup emulate it with a bounds-sized group.
     * When the content of r is one uniform solid (a rect filled through a SOLID
     * pattern) and the canvas matrix keeps r's edges on the pixel grid, that
     * group's output is the single color mode(S, D) repeated — compute it once on
     * a cached 1x1 probe running this very filter->apply(), then fill r with the
     * probe pixel as a REPEAT source (premultiplied bits flow untouched; a
     * set_color() round trip would straighten and re-premultiply them).
     * Returns false — the caller falls back to begin/endTintGroup — when the
     * content is not solid or the matrix would antialias the edges (there the
     * group's mode(S, a*D) and the paint form a*mode(S, D) legitimately differ).
     * Zero-extent rects draw nothing (handled in place); NEGATIVE-extent rects
     * flip-fill, byte-matching the group path on the swapped region.
     * The gate guards r's OWN edges only: under an ambient clip in partial-
     * coverage pixels (an AA arc clip, e.g. ImageView::setCornerRadii) the two
     * paths legitimately diverge — this one applies the clip mask once
     * (AOSP's paint-riding semantics), the group re-applies it three times
     * (an a^2 falloff the group emulation introduces, not Android).
     * Thread-safe by construction: the probe surface/context are thread_local. */
    static bool drawTintedUniformRect(Canvas& canvas, const Rect& r,
            const Cairo::RefPtr<Cairo::Pattern>& fill, ColorFilter* filter);
    virtual bool onStateChange(const std::vector<int>&/*state*/) { return false; }
    virtual bool onLevelChange(int /*level*/) { return false; }
    virtual bool onLayoutDirectionChanged(int /*layoutDirection*/){return false; }
    virtual void onBoundsChange(const Rect& /*bounds*/){}
public:
    Drawable();
    virtual ~Drawable();
    /* By-name property lookup over Drawable's own registry (the
     * "drawableAlpha" entry; AOSP animates Drawables with typed Property
     * objects, so no string-form consumer rides this in-tree). */
    virtual const Property* ofProperty(const std::string& propertyName) const;
    void setBounds(int x,int y,int w,int h);
    void setBounds(const Rect&r);
    const Rect&getBounds()const;
    void copyBounds(Rect&)const;
    virtual Rect getDirtyBounds()const;
    virtual Drawable*mutate();
    virtual void clearMutated();
    // AOSP inflate(Resources, XmlPullParser, AttributeSet): non-virtual,
    // delegates to the theme-aware form (subclasses override the 4-arg one).
    void inflate(Resources& r,XmlPullParser&parser,const AttributeSet&);
    // AOSP inflate(Resources, XmlPullParser, AttributeSet, @Nullable Theme):
    // theme-aware inflation — attribute resolution goes through `theme`
    // instead of the AttributeSet Context's default theme. The default
    // implementation resolves the base Drawable attrs only (no dispatch).
    virtual void inflate(Resources& r,XmlPullParser&parser,const AttributeSet&,const Resources::Theme* theme);
    // AOSP Drawable.applyTheme(@NonNull Theme): no-op at this layer — the
    // base carries no pending attrs; subclasses owning mThemeAttrs
    // (ColorDrawable) re-resolve them through the theme here.
    virtual void applyTheme(const Resources::Theme& t);
    void inflateWithAttributes(XmlPullParser&parser,const AttributeSet&);
    static Drawable*createFromXmlInner(Resources& r,XmlPullParser&parser,const AttributeSet&);
    // AOSP createFromXmlInner(r, parser, attrs, @Nullable Theme).
    static Drawable*createFromXmlInner(Resources& r,XmlPullParser&parser,const AttributeSet&,const Resources::Theme* theme);
    static Drawable*createFromXmlInnerForDensity(Resources& r,XmlPullParser&parser,const AttributeSet&,int);
    // AOSP createFromXmlForDensity(r, parser, density, @Nullable Theme).
    static Drawable*createFromXmlInnerForDensity(Resources& r,XmlPullParser&parser,const AttributeSet&,int,const Resources::Theme* theme);
    virtual void setColorFilter(const cdroid::RefPtr<ColorFilter>&);
    virtual const cdroid::RefPtr<ColorFilter>getColorFilter()const;
    void setColorFilter(int color,PorterDuff::Mode mode);
    void clearColorFilter();
    void setTint(int color);
    void setSrcDensityOverride(int density);
    /*
     * To make memory manager simple,
     * The Drawable must deep copy from the tint,and own the new instance 
     * */
    virtual void setTintList(const cdroid::RefPtr<ColorStateList>& tint);
    virtual void setTintMode(int);
    /* API 29+ BlendMode tint API. Stub: forwards to setTintMode via
     * BlendMode::toPorterDuffMode, so legacy-overlapping modes work today; modes
     * with no PorterDuff equivalent stub to NOOP until the per-pixel path lands. */
    virtual void setTintBlendMode(int blendMode);
    static int parseBlendMode(int value,int defaultMode); /* XML attr enum -> BlendMode */
    bool setState(const std::vector<int>&state);
    const std::vector<int>& getState()const;
    bool setLevel(int level);
    int getLevel()const{return mLevel;}
    virtual int getOpacity()const;
    virtual void setHotspot(float x,float y);
    virtual void setHotspotBounds(int left,int top,int width,int height);
    virtual void getHotspotBounds(Rect&outRect)const;
    virtual bool isProjected()const;
    virtual bool getPadding(Rect&padding);
    virtual Insets getOpticalInsets();
    virtual void getOutline(Outline&);
    virtual bool isStateful()const;
    virtual bool hasFocusStateSpecified()const;
    virtual Drawable*getCurrent();
    virtual void setAlpha(int /*alpha*/){};
    virtual int getAlpha()const{return 0xFF;}
    virtual std::shared_ptr<ConstantState>getConstantState();
    virtual void setAutoMirrored(bool mirrored);
    virtual bool isAutoMirrored()const;
    virtual bool canApplyTheme(){return false;}
protected:
    // AOSP Drawable.obtainAttributes(res, @Nullable Theme, set, attrs)
    // (Drawable.java:1609-1615): theme==null takes the theme-less
    // Resources.obtainAttributes — ?attr values stay raw (TYPE_ATTRIBUTE)
    // so extractThemeAttrs() records them as pending for applyTheme().
    static TypedArrayPtr obtainAttributes(Resources& r,const Resources::Theme* theme,
            const AttributeSet& set,const uint32_t* attrs);
public:
    virtual void jumpToCurrentState();

    int getLayoutDirection()const;
    bool setLayoutDirection(int);
    virtual void setDither(bool);
    virtual void setFilterBitmap(bool filter);
    virtual bool isFilterBitmap()const;

    virtual int getIntrinsicWidth();
    virtual int getIntrinsicHeight();
    virtual int getMinimumWidth();
    virtual int getMinimumHeight();

    virtual bool setVisible(bool visible, bool restart);
    virtual bool isVisible()const;
    virtual int getChangingConfigurations()const;
    virtual void setChangingConfigurations(int);
    void setCallback(Callback*cbk);
    Callback* getCallback()const;
    virtual Cairo::RefPtr<Cairo::Region>getTransparentRegion();

    void scheduleSelf(const Runnable& what, int64_t when);
    virtual void unscheduleSelf(const Runnable& what);
    virtual void invalidateSelf();

    virtual void draw(Canvas&ctx)=0;
    static int resolveOpacity(int op1,int op2);
    static int resolveDensity(Resources* r, int parentDensity);
    static PorterDuff::Mode parseTintMode(int value, PorterDuff::Mode defaultMode);
    static float scaleFromDensity(float pixels, int sourceDensity, int targetDensity);
    static int scaleFromDensity(int pixels, int sourceDensity, int targetDensity, bool isSize);
};

}

/* Self-registration of a drawable class for DrawableInflater's class-name path
 * (AOSP's Class.forName arm). Each drawable registers itself from its own TU so
 * no central list has to know every class; the tag table is the tag-name face
 * of the same ClassLoader<Drawable> registry. */
#define CDROID_DRAWABLE_REG_CAT_(a, b) a##b
#define CDROID_DRAWABLE_REG_CAT(a, b) CDROID_DRAWABLE_REG_CAT_(a, b)
#define REGISTER_DRAWABLE(Class, key)                                                  \
    static const bool CDROID_DRAWABLE_REG_CAT(cdroid_drawable_registered_, __LINE__) =  \
        ::cdroid::ClassLoader< ::cdroid::Drawable>::instance().registerFunction(        \
            key, []() -> ::cdroid::Drawable* { return new Class(); });

#endif
