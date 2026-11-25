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
#ifndef __NINEPATCH_RENDERER_H__
#define __NINEPATCH_RENDERER_H__
#include <core/cdroidefs.h>
#include <core/canvas.h>
#include <core/insets.h>
namespace cdroid{
class Context;
class CDROID_PUBLIC_API NinePatchRenderer {
private:
    int mWidth = -1;/*CacheImage.Width*/
    int mHeight= -1;/*CacheImage.Height*/
    int mOpacity;
    int mRadius;
    Rect mContentArea;
    Rect mPadding;
    Rect mOutlineRect;       // scanner outline insets {left,top,right→width,bottom→height}
    int mOutlineAlpha = 0xff; // scanner outline alpha (0..255); default opaque
    Insets mOutlineInsets;
    Insets mOpticalInsets;
    float mAlpha;
    std::vector<std::pair< int, int >>mResizeDistancesY;
    std::vector<std::pair< int, int >>mResizeDistancesX;
    Cairo::RefPtr<Cairo::ImageSurface> mCachedImage;
    // True when the source image is border-stripped (aapt2-style): the renderer
    // then draws on a borderless basis — source origin offset B=0 (vs 1 for a
    // bordered image) and no 2px border subtracted from content extent.
    bool mBorderless = false;
public:
    Cairo::RefPtr<Cairo::ImageSurface> mImage;
private:
    void getFactor(int width, int height, double& factorX, double& factorY);
    void updateCachedImage(int width, int height,Cairo::Context*);
    // Skia-faithful lattice render (SkLatticeIter::set_points): used when the
    // destination is smaller than the sum of the fixed patches — the factor-based
    // path cannot represent that and would overlap/garble. See ninepatchrenderer.cc.
    void drawLattice(int width, int height, Cairo::Context& painter);
    int getCornerRadius(Cairo::RefPtr<Cairo::ImageSurface> bitmap,int start,int step);
    Insets getOpticalInsets(Cairo::RefPtr<Cairo::ImageSurface>bitmap)const;
public:
    NinePatchRenderer(Cairo::RefPtr<Cairo::ImageSurface> image,
                      const std::vector<uint8_t>*npTc=nullptr,
                      const std::vector<uint8_t>*npLb=nullptr,
                      const std::vector<uint8_t>*npOl=nullptr);
    NinePatchRenderer(cdroid::Context*ctx,const std::string&resid);
    ~NinePatchRenderer();
    void draw(Canvas& painter, int x, int y,float alpha=1.f);
    void draw(Canvas& painter, const Rect&,float alpha=1.f);
    void drawScaledPart(const Rect& oldRect,const Rect& newRect,Cairo::Context&painter);
    void drawConstPart (const Rect& oldRect,const Rect& newRect,Cairo::Context&painter);
    void setImageSize(int width, int height);
    // Decode-time density resample (AOSP BitmapFactory density scaling): resamples
    // the source bitmap and scales every chunk-derived number (stretch regions,
    // padding, optical insets, outline) by the same factor, so afterwards all
    // pixel values are in the target density's space.
    void applyDensityScale(float scale);
    Rect getContentArea(int  widht, int  height);
    Rect getPadding()const;
    Insets getOpticalInsets()const;
    int getRadius()const;
    Rect getOutlineRect() const;
    int getOutlineRadius() const;
    int getOutlineAlpha() const { return mOutlineAlpha; }
};
}/*endof namespace*/
#endif

