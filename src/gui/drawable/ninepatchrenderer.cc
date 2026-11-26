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
#include <drawable/ninepatch.h>
#include <drawable/ninepatchrenderer.h>
#include <core/context.h>
#include <codecs/imagedecoder.h>
#include <porting/cdlog.h>
/*
 * REFS:
 * frameworks/base/libs/hwui/jni/NinePatchPeeker.cpp
 * frameworks/base/libs/androidfw/Png.cpp
 */
using namespace Cairo;

namespace cdroid{
constexpr uint32_t kColorWhite = 0xffffffffu;
constexpr uint32_t kColorTick = 0xff000000u;
constexpr uint32_t kColorLayoutBoundsTick = 0xff0000ffu;
enum class TickType { kNone, kTick, kLayoutBounds, kBoth };

static TickType tickType(uint8_t* p, bool transparent, const char** outError) {
    uint32_t color = p[0] | (p[1] << 8) | (p[2] << 16) | (p[3] << 24);

    if (transparent) {
        if (p[3] == 0) {
            return TickType::kNone;
        }
        if (color == kColorLayoutBoundsTick) {
            return TickType::kLayoutBounds;
        }
        if (color == kColorTick) {
            return TickType::kTick;
        }

        // Error cases
        if (p[3] != 0xff) {
            *outError ="Frame pixels must be either solid or transparent (not intermediate alphas)";
            return TickType::kNone;
        }

        if (p[0] != 0 || p[1] != 0 || p[2] != 0) {
            *outError = "Ticks in transparent frame must be black or red";
        }
        return TickType::kTick;
    }

    if (p[3] != 0xFF) {
        *outError = "White frame must be a solid color (no alpha)";
    }
    if (color == kColorWhite) {
        return TickType::kNone;
    }
    if (color == kColorTick) {
        return TickType::kTick;
    }
    if (color == kColorLayoutBoundsTick) {
        return TickType::kLayoutBounds;
    }

    if (p[0] != 0 || p[1] != 0 || p[2] != 0) {
        *outError = "Ticks in white frame must be black or red";
        return TickType::kNone;
    }
    return TickType::kTick;
}

enum class TickState { kStart, kInside1, kOutside1 };

static bool getHorizontalTicks(uint8_t* row, int width, bool transparent, bool required,
                               int32_t* outLeft, int32_t* outRight, const char** outError,
                               uint8_t* outDivs, bool multipleAllowed) {
    *outLeft = *outRight = -1;
    TickState state = TickState::kStart;
    bool found = false;

    for (int i = 1; i < width - 1; i++) {
        if (tickType(row + i * 4, transparent, outError) == TickType::kTick) {
            if (state == TickState::kStart || (state == TickState::kOutside1 && multipleAllowed)) {
                *outLeft = i - 1;
                *outRight = width - 2;
                found = true;
                if (outDivs != NULL) {
                    *outDivs += 2;
                }
                state = TickState::kInside1;
            } else if (state == TickState::kOutside1) {
                *outError = "Can't have more than one marked region along edge";
                *outLeft = i;
                return false;
            }
        } else if (!*outError) {
            if (state == TickState::kInside1) {
                // We're done with this div.  Move on to the next.
                *outRight = i - 1;
                outRight += 2;
                outLeft += 2;
                state = TickState::kOutside1;
            }
        } else {
            *outLeft = i;
            return false;
        }
    }

    if (required && !found) {
        *outError = "No marked region found along edge";
        *outLeft = -1;
        return false;
    }
    return true;
}

static bool getVerticalTicks(uint8_t** rows, int offset, int height, bool transparent, bool required,
        int32_t* outTop, int32_t* outBottom, const char** outError, uint8_t* outDivs, bool multipleAllowed) {
    *outTop = *outBottom = -1;
    TickState state = TickState::kStart;
    bool found = false;

    for (int i = 1; i < height - 1; i++) {
        if (tickType(rows[i] + offset, transparent, outError) == TickType::kTick) {
            if (state == TickState::kStart || (state == TickState::kOutside1 && multipleAllowed)) {
                *outTop = i - 1;
                *outBottom = height - 2;
                found = true;
                if (outDivs != NULL) {
                    *outDivs += 2;
                }
                state = TickState::kInside1;
            } else if (state == TickState::kOutside1) {
                *outError = "Can't have more than one marked region along edge";
                *outTop = i;
                return false;
            }
        } else if (!*outError) {
            if (state == TickState::kInside1) {
                // We're done with this div.  Move on to the next.
                *outBottom = i - 1;
                outTop += 2;
                outBottom += 2;
                state = TickState::kOutside1;
            }
        } else {
            *outTop = i;
            return false;
        }
    }

    if (required && !found) {
        *outError = "No marked region found along edge";
        *outTop = -1;
        return false;
    }
    return true;
}

static bool getHorizontalLayoutBoundsTicks(uint8_t* row, int width, bool transparent,
                bool /* required */, int32_t* outLeft, int32_t* outRight,const char** outError) {
    *outLeft = *outRight = 0;

    // Look for left tick
    if (tickType(row + 4, transparent, outError) == TickType::kLayoutBounds) {
        // Starting with a layout padding tick
        int i = 1;
        while (i < width - 1) {
            (*outLeft)++;
            i++;
            if (tickType(row + i * 4, transparent, outError) != TickType::kLayoutBounds) {
                break;
            }
        }
    }

    // Look for right tick
    if (tickType(row + (width - 2) * 4, transparent, outError) == TickType::kLayoutBounds) {
        // Ending with a layout padding tick
        int i = width - 2;
        while (i > 1) {
            (*outRight)++;
            i--;
            if (tickType(row + i * 4, transparent, outError) != TickType::kLayoutBounds) {
                break;
            }
        }
    }
    return true;
}

static bool getVerticalLayoutBoundsTicks(uint8_t** rows, int offset, int height, bool transparent,
                                         bool /* required */, int32_t* outTop, int32_t* outBottom,
                                         const char** outError) {
    *outTop = *outBottom = 0;

    // Look for top tick
    if (tickType(rows[1] + offset, transparent, outError) == TickType::kLayoutBounds) {
        // Starting with a layout padding tick
        int i = 1;
        while (i < height - 1) {
            (*outTop)++;
            i++;
            if (tickType(rows[i] + offset, transparent, outError) != TickType::kLayoutBounds) {
                break;
            }
        }
    }

    // Look for bottom tick
    if (tickType(rows[height - 2] + offset, transparent, outError) == TickType::kLayoutBounds) {
        // Ending with a layout padding tick
        int i = height - 2;
        while (i > 1) {
            (*outBottom)++;
            i--;
            if (tickType(rows[i] + offset, transparent, outError) != TickType::kLayoutBounds) {
                break;
            }
        }
    }
    return true;
}

static void findMaxOpacity(uint8_t** rows, int startX, int startY, int endX, int endY, int dX,
        int dY, int* outInset) {
    uint8_t maxOpacity = 0;
    int inset = 0;
    *outInset = 0;
    for (int x = startX, y = startY; x != endX && y != endY; x += dX, y += dY, inset++) {
        uint8_t* color = rows[y] + x * 4;
        uint8_t opacity = color[3];
        if (opacity > maxOpacity) {
            maxOpacity = opacity;
            *outInset = inset;
        }
        if (opacity == 0xff) return;
    }
}


static uint8_t maxAlphaOverRow(uint8_t* row, int startX, int endX) {
    uint8_t maxAlpha = 0;
    for (int x = startX; x < endX; x++) {
        uint8_t alpha = (row + x * 4)[3];
        if (alpha > maxAlpha) maxAlpha = alpha;
    }
    return maxAlpha;
}

static uint8_t maxAlphaOverCol(uint8_t** rows, int offsetX, int startY, int endY) {
    uint8_t maxAlpha = 0;
    for (int y = startY; y < endY; y++) {
        uint8_t alpha = (rows[y] + offsetX * 4)[3];
        if (alpha > maxAlpha) maxAlpha = alpha;
    }
    return maxAlpha;
}

NinePatchRenderer::NinePatchRenderer(Cairo::RefPtr<ImageSurface> image,
        const std::vector<uint8_t>*npTc, const std::vector<uint8_t>*npLb,
        const std::vector<uint8_t>*npOl)
    : mImage(image){
    const uint32_t numRows = image->get_height();
    auto rows = std::unique_ptr<uint8_t*[]>(new uint8_t*[numRows]);
    uint8_t*pd = image->get_data();
    for(int i = 0;i < numRows; i++){
        rows[i] = pd;
        pd += image->get_stride();
    }
    // Prefer the npTc chunk when present (Android-aapt-processed 9-patch);
    // NinePatch::Create falls back to scanning the 1px guide border when the
    // chunk is null or malformed. An npTc chunk means the image is
    // border-stripped; npLb (optical) / npOl (outline) ride along.
    auto anp = NinePatch::Create(rows.get(),image->get_width(),numRows,
            npTc ? npTc->data() : nullptr, npTc ? npTc->size() : 0,
            npLb ? npLb->data() : nullptr, npLb ? npLb->size() : 0,
            npOl ? npOl->data() : nullptr, npOl ? npOl->size() : 0, nullptr);
    mBorderless = anp->borderless;
    for(auto&r:anp->horizontal_stretch_regions){
        mResizeDistancesX.push_back({r.start,r.end-r.start});
    }
    for(auto&r:anp->vertical_stretch_regions){
        mResizeDistancesY.push_back({r.start,r.end-r.start});
    }

    if (anp->outlineFromChunk) {
        // cd9p chunk provided optical (npLb) + outline (npOl) computed at build time;
        // trust it and skip the border pixel scan. The 1px guide border is still present
        // in the image, but the chunk already encodes what the scan would compute.
        mOpticalInsets.left   = anp->layout_bounds.left;
        mOpticalInsets.top    = anp->layout_bounds.top;
        mOpticalInsets.right  = anp->layout_bounds.right;
        mOpticalInsets.bottom = anp->layout_bounds.bottom;
    } else {
        // Scan path: the chunk carried no npOl outline, so derive outline insets,
        // radius and alpha from pixels. Generalized over the border model via
        // B = source border thickness to skip: B=1 for a bordered image (1px guide
        // border surrounds the content), B=0 for a borderless cdNp image whose npOl
        // was missing/truncated (the decoded image IS the content). B=1 reproduces
        // the original bordered behavior exactly.
        const int B = mBorderless ? 0 : 1;
        const int midX = image->get_width() / 2;
        const int midY = image->get_height() / 2;
        const int endX = image->get_width() - 1 - B;
        const int endY = image->get_height() - 1 - B;

        // find left and right extent of nine patch content on center row
        if (image->get_width() > 4) {
            findMaxOpacity(rows.get(), B, midY, midX, -1, 1, 0, &mOutlineInsets.left);
            findMaxOpacity(rows.get(), endX, midY, midX, -1, -1, 0, &mOutlineInsets.right);
        } else {
            mOutlineInsets.left = 0;
            mOutlineInsets.right = 0;
        }

        // find top and bottom extent of nine patch content on center column
        if (image->get_height() > 4) {
            findMaxOpacity(rows.get(), midX, B, -1, midY, 0, 1, &mOutlineInsets.top);
            findMaxOpacity(rows.get(), midX, endY, -1, midY, 0, -1, &mOutlineInsets.bottom);
        } else {
            mOutlineInsets.top = 0;
            mOutlineInsets.bottom = 0;
        }

        // Optical / layout-bounds insets. A bordered image encodes them as ticks on
        // the 1px guide border (bottom row / right column); scan those. A borderless
        // image has no guide border to scan — use the npLb insets the chunk already
        // parsed into anp->layout_bounds (which are 0 if the bundle lacked npLb).
        if (mBorderless) {
            mOpticalInsets.left   = anp->layout_bounds.left;
            mOpticalInsets.top    = anp->layout_bounds.top;
            mOpticalInsets.right  = anp->layout_bounds.right;
            mOpticalInsets.bottom = anp->layout_bounds.bottom;
        } else {
            const bool transparent = rows[0][3]==0;
            const char* errorMsg=nullptr;
            getHorizontalLayoutBoundsTicks(rows[image->get_height() - 1], image->get_width(), transparent, false,
                                           &mOpticalInsets.left, &mOpticalInsets.right, &errorMsg);

            getVerticalLayoutBoundsTicks(rows.get(), (image->get_width() - 1) * 4, image->get_height(), transparent, false,
                                         &mOpticalInsets.top, &mOpticalInsets.bottom, &errorMsg);
        }

        const int innerStartX = B + mOutlineInsets.left;
        const int innerStartY = B + mOutlineInsets.top;
        const int innerEndX = endX - mOutlineInsets.right;
        const int innerEndY = endY - mOutlineInsets.bottom;
        const int innerMidX = (innerEndX + innerStartX) / 2;
        const int innerMidY = (innerEndY + innerStartY) / 2;

        // assuming the image is a round rect, compute the radius by marching
        // diagonally from the top left corner towards the center
        mAlpha = std::max(maxAlphaOverRow(rows[innerMidY], innerStartX, innerEndX),
                     maxAlphaOverCol(rows.get(), innerMidX, innerStartY, innerStartY));

        int diagonalInset = 0;
        findMaxOpacity(rows.get(), innerStartX, innerStartY, innerMidX, innerMidY, 1, 1, &diagonalInset);

        /* Determine source radius based upon inset:
         *     sqrt(r^2 + r^2) = sqrt(i^2 + i^2) + r
         *     sqrt(2) * r = sqrt(2) * i + r
         *     (sqrt(2) - 1) * r = sqrt(2) * i
         *     r = sqrt(2) / (sqrt(2) - 1) * i
         */
        mRadius = int32_t(3.4142f * diagonalInset);
        // The scanner's NinePatch (built from the same border scan) recomputes
        // outline_radius the same way; let it override when it actually provided one.
        if (anp->outline_radius > 0.f) mRadius = static_cast<int>(anp->outline_radius);
    }

    mPadding.left = anp->padding.left;
    mPadding.top  = anp->padding.top;
    mPadding.width = anp->padding.right;
    mPadding.height= anp->padding.bottom;
    // anp->outline is edge insets {left,top,right,bottom} (right/bottom map to Rect's
    // .width/.height per the Rect-as-insets convention); outline_alpha is the content's
    // max alpha (0..255). On the cd9p path these come from npOl; on the scan path from
    // NinePatch::Create's pixel scan. Stored for getOutlineRect()/getOutlineAlpha().
    mOutlineRect.set(anp->outline.left, anp->outline.top, anp->outline.right, anp->outline.bottom);
    mOutlineAlpha = anp->outline_alpha;
    if (anp->outlineFromChunk) {
        // npOl radius is authoritative even when 0 (sharp corner) — the pixel diagonal
        // march above was skipped on this path.
        mRadius = static_cast<int>(anp->outline_radius);
    }
    mOpacity = ImageDecoder::getTransparency(mImage);
    // B = source border thickness to skip (1 for a bordered image, 0 for borderless).
    const int B = mBorderless ? 0 : 1;
    mContentArea.set(mPadding.left,mPadding.top,
        image->get_width()-mPadding.left-2*B,
        image->get_height()-mPadding.top-2*B);
    mAlpha =1.f;
    if (!mResizeDistancesX.size() || !mResizeDistancesY.size()) {
        //throw new ExceptionNot9Patch;
        throw std::runtime_error("Not ninepatch image!");
    }
}

NinePatchRenderer::NinePatchRenderer(Context*ctx,const std::string&resid)
    :NinePatchRenderer(ImageDecoder::loadImage(ctx,resid)){
}

NinePatchRenderer::~NinePatchRenderer() {
}

void NinePatchRenderer::draw(Canvas& painter, int  x, int  y,float alpha) {
    // No cached image (never rendered, or the last size was degenerate and
    // updateCachedImage bailed): nothing to blit.
    if (!mCachedImage) return;
    Cairo::Matrix ctx = painter.get_matrix();
    const double radians = atan2(ctx.yy, ctx.xy);
    const int rotDegrees = int(radians*180.f/M_PI)%90;
    const bool isScaling = (ctx.xx!=1.f)||(ctx.yy!=1.f);
    painter.save();
    painter.translate(x,y);
    mAlpha = alpha;
    const SurfacePattern::Filter filterMode = (rotDegrees||isScaling)?SurfacePattern::Filter::BILINEAR:SurfacePattern::Filter::NEAREST;
    painter.set_source(mCachedImage,0,0);
    painter.rectangle(0,0,mCachedImage->get_width(),mCachedImage->get_height());
    painter.clip();
    Cairo::RefPtr<SurfacePattern>spat = painter.get_source_for_surface();
    if(spat)spat->set_filter(filterMode);
    painter.paint();
    painter.restore();
}

void NinePatchRenderer::draw(Canvas& painter, const Rect&rect,float alpha){
    mAlpha = alpha;
    mWidth = rect.width;
    mHeight= rect.height;
	painter.save();
	painter.translate(rect.left,rect.top);
    updateCachedImage(mWidth,mHeight,&painter);
	painter.restore();
}

void NinePatchRenderer::setImageSize(int width, int height) {
    if((mWidth == width) && (mHeight==height))return;
    // Non-positive sizes never render (see updateCachedImage) — record them so
    // the equality early-out above doesn't thrash, but skip the re-render.
    mWidth = width;
    mHeight = height;
    if (width > 0 && height > 0) {
        updateCachedImage(width, height,nullptr);
    } else {
        mCachedImage.reset();
    }
}

void NinePatchRenderer::applyDensityScale(float scale) {
    if (scale <= 0.f || scale == 1.f) return;
    const int oldW = mImage->get_width();
    const int oldH = mImage->get_height();
    const int newW = std::max(1, (int)(oldW * scale + 0.5f));
    const int newH = std::max(1, (int)(oldH * scale + 0.5f));
    if (newW != oldW || newH != oldH) {
        Cairo::RefPtr<ImageSurface> scaled = ImageSurface::create(Surface::Format::ARGB32, newW, newH);
        auto cr = Cairo::Context::create(scaled);
        cr->scale((double)newW / oldW, (double)newH / oldH);
        cr->set_source(mImage, 0.0, 0.0);
        if (auto spat = std::dynamic_pointer_cast<Cairo::SurfacePattern>(cr->get_source()))
            spat->set_filter(SurfacePattern::Filter::GOOD);
        cr->paint();
        mImage = scaled;
    }

    const auto scaledInt = [scale](int v) { return (int)(v * scale + 0.5f); };
    // mResizeDistances* hold {start, length} pairs in source pixels.
    for (auto& r : mResizeDistancesX) { r.first = scaledInt(r.first); r.second = scaledInt(r.second); }
    for (auto& r : mResizeDistancesY) { r.first = scaledInt(r.first); r.second = scaledInt(r.second); }
    mPadding.set(scaledInt(mPadding.left), scaledInt(mPadding.top),
                 scaledInt(mPadding.width), scaledInt(mPadding.height));
    mOpticalInsets = Insets::of(scaledInt(mOpticalInsets.left), scaledInt(mOpticalInsets.top),
            scaledInt(mOpticalInsets.right), scaledInt(mOpticalInsets.bottom));
    mOutlineRect.set(scaledInt(mOutlineRect.left), scaledInt(mOutlineRect.top),
                     scaledInt(mOutlineRect.width), scaledInt(mOutlineRect.height));
    mOutlineInsets = Insets::of(scaledInt(mOutlineInsets.left), scaledInt(mOutlineInsets.top),
            scaledInt(mOutlineInsets.right), scaledInt(mOutlineInsets.bottom));
    mRadius = scaledInt(mRadius);

    // Cached output and derived rects were built in the old pixel space.
    mCachedImage.reset();
    mContentArea.set(0, 0, 0, 0);
    mWidth = mHeight = -1;
}

Rect NinePatchRenderer::getPadding()const{
    return mPadding;
}

Insets NinePatchRenderer::getOpticalInsets()const{
    return mOpticalInsets;
}

int NinePatchRenderer::getRadius()const{
    return mRadius;
}

void NinePatchRenderer::drawScaledPart(const Rect& oldRect, const Rect& newRect,Cairo::Context&painter) {
    if (newRect.width && newRect.height) {
        const double scaleX=(double)newRect.width/oldRect.width;
        const double scaleY=(double)newRect.height/oldRect.height;
        double dx = newRect.left;
        double dy = newRect.top;
        painter.save();
        painter.rectangle(dx,dy,newRect.width,newRect.height);
        if( (newRect.width!=oldRect.width) || (newRect.height!=oldRect.height) ){
            painter.scale(scaleX,scaleY);
	        dx/=scaleX;
            dy/=scaleY;
        }
        painter.clip();
        painter.set_source(mImage,dx-oldRect.left,dy-oldRect.top);
        /*default filtertype:Good cannot be use here*/
        Cairo::RefPtr<SurfacePattern>spat = painter.get_source_for_surface();
        if(spat)spat->set_filter(SurfacePattern::Filter::NEAREST);
        painter.paint_with_alpha(mAlpha);
        painter.restore();
    }
}

void NinePatchRenderer::drawConstPart(const Rect& oldRect, const Rect& newRect,Cairo::Context&painter) {
    painter.save();
    painter.rectangle(newRect.left,newRect.top,newRect.width,newRect.height);
    painter.clip();
    painter.set_source(mImage,newRect.left-oldRect.left,newRect.top-oldRect.top);
    Cairo::RefPtr<SurfacePattern>spat = painter.get_source_for_surface();
    if(spat)spat->set_filter(SurfacePattern::Filter::FAST);
    painter.paint_with_alpha(mAlpha);
    painter.restore();
}

static inline bool IsColorBlack(Cairo::RefPtr<ImageSurface>img,int i,int j) {
    const unsigned char*data=img->get_data()+img->get_stride()*j+i*4;
    const uint8_t r = data[0];
    const uint8_t g = data[1];
    const uint8_t b = data[2];
    const uint8_t a = data[3];
    if (a < 128) return false;
    return (r < 128 && g < 128 && b < 128);
}

int NinePatchRenderer::getCornerRadius(Cairo::RefPtr<ImageSurface> bitmap,int start,int step) {
    const int width = bitmap->get_width();
    const int height = bitmap->get_height();
    int cornerRadius = 0;
    const int end=std::min(width, height);
    for (int i = start; i < end; i+=step) {
        uint32_t* pixel = (uint32_t*)(bitmap->get_data()+bitmap->get_stride()*i+ i*4);
        if (*pixel != 0) {
            break;
        }
        cornerRadius++;
    }
    return cornerRadius;
}

Insets NinePatchRenderer::getOpticalInsets(Cairo::RefPtr<ImageSurface>bitmap) const{
    Insets insets;
    const int width = bitmap->get_width();
    const int height= bitmap->get_height();
    const int stride= bitmap->get_stride();
    uint8_t* data = bitmap->get_data();
    for (int x = 1; x < width-1; ++x) {/*LEFT*/
        bool opaqueFound = false;
        for (int y = 1; y < height-1; ++y) {
            uint32_t* pixel = reinterpret_cast<uint32_t*>(data + y * stride + x * 4);
            uint8_t alpha = (*pixel >> 24) & 0xFF;
            if (alpha != 0) {
                opaqueFound = true;
                break;
            }
        }
        if (opaqueFound) {
            insets.left = x-1;
            break;
        }
    }

    for (int x = width - 2; x >= 1; --x) {/*RIGHT*/
        bool opaqueFound = false;
        for (int y = 0; y < height; ++y) {
            uint32_t* pixel = reinterpret_cast<uint32_t*>(data + y * stride + x * 4);
            uint8_t alpha = (*pixel >> 24) & 0xFF;
            if (alpha != 0) {
                opaqueFound = true;
                break;
            }
        }
        if (opaqueFound) {
            insets.right = width - 2 - x;
            break;
        }
    }

    for (int y = 1; y < height-1; ++y) {/*TOP*/
        bool opaqueFound = false;
        for (int x = 1; x < width-1; ++x) {
            uint32_t* pixel = reinterpret_cast<uint32_t*>(data + y * stride + x * 4);
            uint8_t alpha = (*pixel >> 24) & 0xFF;
            if (alpha != 0) {
                opaqueFound = true;
                break;
            }
        }
        if (opaqueFound) {
            insets.top = y-1;
            break;
        }
    }

    for (int y = height - 2; y >= 1; --y) {/*BOTTOM*/
        bool opaqueFound = false;
        for (int x = 0; x < width; ++x) {
            uint32_t* pixel = reinterpret_cast<uint32_t*>(data + y * stride + x * 4);
            uint8_t alpha = (*pixel >> 24) & 0xFF;
            if (alpha != 0) {
                opaqueFound = true;
                break;
            }
        }
        if (opaqueFound) {
            insets.bottom = height - 2 - y;
            break;
        }
    }
    return insets;
}

void NinePatchRenderer::getFactor(int width, int height, double& factorX, double& factorY) {
    const int B = mBorderless ? 0 : 1;
    int topResize = width - (mImage->get_width() - 2*B);
    int leftResize = height - (mImage->get_height() - 2*B);
    for (int i = 0; i < mResizeDistancesX.size(); i++) {
        topResize += mResizeDistancesX[i].second;
        factorX += mResizeDistancesX[i].second;
    }
    for (int i = 0; i < mResizeDistancesY.size(); i++) {
        leftResize += mResizeDistancesY[i].second;
        factorY += mResizeDistancesY[i].second;
    }
    factorX = (double)topResize / factorX;
    factorY = (double)leftResize / factorY;
}

namespace {
// One fixed or stretch band along a single axis: its source extent plus the
// destination extent assigned by np_build_axis.
struct np_band { int srcStart; int srcLen; int dstStart; int dstLen; bool stretch; };

// Verbatim port of Skia's SkLatticeIter set_points for ONE axis. Given the stretch
// regions {start,length} in content coordinates, the full content extent and the
// destination length, build the alternating fixed/stretch band list and assign each
// band a destination position/length.
//
//   srcFixed    = sum of fixed-band source lengths
//   srcScalable = sum of stretch-band source lengths
//
// Two cases (exactly as in set_points):
//   srcFixed <= dstLen  (normal): scale the stretch bands by (dstLen-srcFixed)/srcScalable,
//                            keep the fixed bands at their natural size.
//   srcFixed  > dstLen  (deficit): collapse the stretch bands to 0 and scale the FIXED
//                            bands uniformly by dstLen/srcFixed. Skia does NOT overlap or
//                            clip here — the whole axis shrinks proportionally.
//
// Float accumulation + round keeps the bands contiguous and summing to exactly dstLen
// (the last band is clamped to dstLen), matching Skia's dst[] boundary layout.
std::vector<np_band> np_build_axis(const std::vector<std::pair<int,int>>& stretch,
                                   int srcContent, int dstLen) {
    std::vector<np_band> bands;
    int cursor = 0;
    for (const auto& r : stretch) {
        if (r.first > cursor) bands.push_back({cursor, r.first - cursor, 0, 0, false});
        bands.push_back({r.first, r.second, 0, 0, true});
        cursor = r.first + r.second;
    }
    if (cursor < srcContent) bands.push_back({cursor, srcContent - cursor, 0, 0, false});
    if (bands.empty()) bands.push_back({0, srcContent, 0, 0, false});

    int srcFixed = 0, srcScalable = 0;
    for (const auto& b : bands) (b.stretch ? srcScalable : srcFixed) += b.srcLen;

    const bool   deficit      = srcFixed > dstLen;
    const double fixedScale   = (deficit && srcFixed)     ? (double)dstLen / srcFixed                          : 1.0;
    const double stretchScale = (!deficit && srcScalable) ? ((double)dstLen - srcFixed) / (double)srcScalable  : 0.0;

    double fpos = 0.0;
    int prev = 0;
    for (size_t i = 0; i < bands.size(); i++) {
        bands[i].dstStart = prev;
        const double flen = bands[i].stretch
            ? (deficit ? 0.0 : bands[i].srcLen * stretchScale)
            : (deficit ? bands[i].srcLen * fixedScale : (double)bands[i].srcLen);
        fpos += flen;
        const int next = (i + 1 == bands.size()) ? dstLen : (int)(fpos + 0.5);
        bands[i].dstLen = next - prev;
        prev = next;
    }
    return bands;
}
} // namespace

void NinePatchRenderer::drawLattice(int width, int height, Cairo::Context& painter) {
    const int B = mBorderless ? 0 : 1;
    const int srcW = mImage->get_width()  - 2 * B;
    const int srcH = mImage->get_height() - 2 * B;
    const auto xBands = np_build_axis(mResizeDistancesX, srcW, width);
    const auto yBands = np_build_axis(mResizeDistancesY, srcH, height);
    for (const auto& yb : yBands) {
        for (const auto& xb : xBands) {
            if (xb.dstLen <= 0 || yb.dstLen <= 0) continue;   // collapsed stretch band
            const Rect srcRect{xb.srcStart + B, yb.srcStart + B, xb.srcLen, yb.srcLen};
            const Rect dstRect{xb.dstStart,    yb.dstStart,    xb.dstLen, yb.dstLen};
            if (dstRect.width == srcRect.width && dstRect.height == srcRect.height)
                drawConstPart(srcRect, dstRect, painter);     // natural size -> 1:1 blit
            else
                drawScaledPart(srcRect, dstRect, painter);    // stretched/shrunk patch
        }
    }
}

void NinePatchRenderer::updateCachedImage(int width, int height,Cairo::Context*painterIn) {
    // Degenerate size (empty or negative bounds — e.g. a view the measure pass
    // squeezed through negative margins): nothing to render. Skia/AOSP simply
    // produces no pixels here; cairo would abort the process on
    // ImageSurface::create(width <= 0), so bail out first (and drop any stale
    // cache so a later valid size re-renders).
    if (width <= 0 || height <= 0) {
        mCachedImage.reset();
        return;
    }
    double lostX  = 0.f, lostY  = 0.f;
    double factorX= 0.f, factorY= 0.f;
    int x1 = 0 , y1 = 0; //for image parts X/Y
    int widthResize,heightResize; //width/height for image parts
    int resizeX = 0 , resizeY ;
    int offsetX = 0 , offsetY = 0;
    // Source border thickness: skip Bpx into the source for each content coordinate
    // (1 for a bordered image, 0 for borderless) and subtract 2*B from content extent.
    const int B = mBorderless ? 0 : 1;

    RefPtr<Cairo::Context> imgPainter;
    Cairo::Context*ppainter = painterIn;
    if(painterIn==nullptr){
        mCachedImage = ImageSurface::create(Surface::Format::ARGB32,width,height);
        imgPainter=Cairo::Context::create(mCachedImage);
		imgPainter->save();
        imgPainter->set_operator(Cairo::Context::Operator::CLEAR);
        imgPainter->rectangle(0,0,width,height);
        imgPainter->fill();
		imgPainter->restore();
        ppainter=imgPainter.get();
    }
    Cairo::Context&painter=*ppainter;
    // Deficit case: destination smaller than the sum of the fixed (non-stretch) patches
    // on either axis. The factor-based loop below only scales the stretch patches, so its
    // factor goes NEGATIVE here and the const patches overlap/garble (the old
    // "IncorrectWidth(70 must>=76)" symptom). Hand the whole render to the Skia-faithful
    // lattice path, which handles each axis independently (normal or deficit). The fully
    // normal case (dst >= fixed-sum on both axes) still falls through to the loop below,
    // byte-for-byte unchanged.
    {
        const int srcW = mImage->get_width()  - 2 * B;
        const int srcH = mImage->get_height() - 2 * B;
        int stretchTotalX = 0, stretchTotalY = 0;
        for (const auto& r : mResizeDistancesX) stretchTotalX += r.second;
        for (const auto& r : mResizeDistancesY) stretchTotalY += r.second;
        if ((srcW - stretchTotalX) > width || (srcH - stretchTotalY) > height) {
            drawLattice(width, height, painter);
            return;
        }
    }
    getFactor(width, height, factorX, factorY);
    for (int  i = 0; i < mResizeDistancesX.size(); i++) {
        y1 = 0;
        offsetY = 0;
        lostY = 0.0;
        for (int  j = 0; j < mResizeDistancesY.size(); j++) {
            widthResize = mResizeDistancesX[i].first - x1;
            heightResize = mResizeDistancesY[j].first - y1;

            drawConstPart(Rect{x1 + B, y1 + B, widthResize, heightResize},
                 Rect{x1 + offsetX, y1 + offsetY, widthResize, heightResize}, painter);

            int  y2 = mResizeDistancesY[j].first;
            heightResize = mResizeDistancesY[j].second;
            resizeY = round((double)heightResize * factorY);
            lostY += resizeY - ((double)heightResize * factorY);
            if (fabs(lostY) >= 1.f) {
                if (lostY < 0) {  resizeY += 1;   lostY += 1.0; }
                else { resizeY -= 1;  lostY -= 1.0; }
            }
            drawScaledPart(Rect{x1 + B, y2 + B, widthResize, heightResize},
                Rect{x1 + offsetX, y2 + offsetY, widthResize, resizeY}, painter);

            int  x2 = mResizeDistancesX[i].first;
            widthResize = mResizeDistancesX[i].second;
            heightResize = mResizeDistancesY[j].first - y1;
            resizeX = round((double)widthResize * factorX);
            lostX += resizeX - ((double)widthResize * factorX);
            if (fabs(lostX) >= 1.f) {
                if (lostX < 0) { resizeX += 1; lostX += 1.0;}
                else { resizeX -= 1; lostX -= 1.0; }
            }
            drawScaledPart(Rect{x2 + B, y1 + B, widthResize, heightResize},
                Rect{x2 + offsetX, y1 + offsetY, resizeX, heightResize}, painter);

            heightResize = mResizeDistancesY[j].second;
            drawScaledPart(Rect{x2 + B, y2 + B, widthResize, heightResize},
                Rect{x2 + offsetX, y2 + offsetY, resizeX, resizeY}, painter);

            y1 = mResizeDistancesY[j].first + mResizeDistancesY[j].second;
            offsetY += resizeY - mResizeDistancesY[j].second;
        }
        x1 = mResizeDistancesX[i].first + mResizeDistancesX[i].second;
        offsetX += resizeX - mResizeDistancesX[i].second;
    }
    x1 = mResizeDistancesX[mResizeDistancesX.size() - 1].first + mResizeDistancesX[mResizeDistancesX.size() - 1].second;
    widthResize = mImage->get_width() - x1 - 2*B;
    y1 = 0;
    lostX = 0.0;
    lostY = 0.0;
    offsetY = 0;
    for (int i = 0; i < mResizeDistancesY.size(); i++) {
        drawConstPart(Rect{x1 + B, y1 + B, widthResize, mResizeDistancesY[i].first - y1},
            Rect{x1 + offsetX, y1 + offsetY, widthResize, mResizeDistancesY[i].first - y1}, painter);
        y1 = mResizeDistancesY[i].first;
        resizeY = round((double)mResizeDistancesY[i].second * factorY);
        lostY += resizeY - ((double)mResizeDistancesY[i].second * factorY);
        if (fabs(lostY) >= 1.f) {
            if (lostY < 0) { resizeY += 1;  lostY += 1.0; }
            else { resizeY -= 1;  lostY -= 1.0; }
        }
        drawScaledPart(Rect{x1 + B, y1 + B, widthResize, mResizeDistancesY[i].second},
            Rect{x1 + offsetX, y1 + offsetY, widthResize, resizeY}, painter);
        y1 = mResizeDistancesY[i].first + mResizeDistancesY[i].second;
        offsetY += resizeY - mResizeDistancesY[i].second;
    }
    y1 = mResizeDistancesY[mResizeDistancesY.size() - 1].first + mResizeDistancesY[mResizeDistancesY.size() - 1].second;
    heightResize = mImage->get_height() - y1 - 2*B;
    x1 = 0;
    offsetX = 0;
    for (int i = 0; i < mResizeDistancesX.size(); i++) {
        drawConstPart(Rect{x1 + B, y1 + B, mResizeDistancesX[i].first - x1, heightResize},
            Rect{x1 + offsetX, y1 + offsetY, mResizeDistancesX[i].first - x1, heightResize}, painter);
        x1 = mResizeDistancesX[i].first;
        resizeX = round((double)mResizeDistancesX[i].second * factorX);
        lostX += resizeX - ((double)mResizeDistancesX[i].second * factorX);
        if (fabs(lostX) >= 1.f) {
            if (lostX < 0) {  resizeX += 1;  lostX += 1.0; }
            else { resizeX -= 1;  lostX += 1.0; }
        }
        drawScaledPart(Rect{x1 + B, y1 + B, mResizeDistancesX[i].second, heightResize},
            Rect{x1 + offsetX, y1 + offsetY, resizeX, heightResize}, painter);
        x1 = mResizeDistancesX[i].first + mResizeDistancesX[i].second;
        offsetX += resizeX - mResizeDistancesX[i].second;
    }
    x1 = mResizeDistancesX[mResizeDistancesX.size() - 1].first + mResizeDistancesX[mResizeDistancesX.size() - 1].second;
    widthResize = mImage->get_width() - x1 - 2*B;
    y1 = mResizeDistancesY[mResizeDistancesY.size() - 1].first + mResizeDistancesY[mResizeDistancesY.size() - 1].second;
    heightResize = mImage->get_height() - y1 - 2*B;
    drawConstPart(Rect{x1 + B, y1 + B, widthResize, heightResize},
         Rect{x1 + offsetX, y1 + offsetY, widthResize, heightResize}, painter);
}

Rect NinePatchRenderer::getOutlineRect() const {
    // Prefer the scanner's faithful outline (anp->outline) when it has real insets.
    // When it's all-zero (chunk-built NinePatch has no outline in npTc, or no opaque
    // content), fall back to the content area.
    if (mOutlineRect.left | mOutlineRect.top | mOutlineRect.width | mOutlineRect.height)
        return mOutlineRect;
    if (!mContentArea.empty())
        return mContentArea;
    return getPadding();
}

int NinePatchRenderer::getOutlineRadius() const {
    return mRadius;
}
}/*endof namespace*/
