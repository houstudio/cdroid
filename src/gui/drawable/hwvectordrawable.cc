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
#include <drawable/hwvectordrawable.h>
#include <core/memorytag.h>   // Tree raster-cache accounting (memlimiter P0)
#include <drawable/hwvectordrawableutils.h>
#include <drawable/hwpathparser.h>
#include <core/pathmeasure.h>
#include <porting/cdlog.h>
#include <float.h>
#include <sys/mman.h>

// memlimiter P0: the VD raster-cache tag. Tree cache bitmaps are NEVER shared
// (mmap/malloc per Cache slot, freed in ~Cache) — plain add/sub is exact here,
// no surface-guard needed.
static cdroid::MemoryTag* vdRasterTag() {
    static cdroid::MemoryTag* tag = cdroid::MemoryTagRegistry::findOrCreate("drawable.vd-raster");
    return tag;
}
namespace cdroid{
namespace hwui{
const int Tree::MAX_CACHED_BITMAP_SIZE = 2048;
void Path::dump() {
    LOGD("Path: %s has %zu points", mName.c_str(), mProperties.getData().points.size());
}

// Called from UI thread during the initial setup/theme change.
Path::Path(const char* pathStr, size_t strLength) {
    PathParser::ParseResult result;
    PathData data;
    PathParser::getPathDataFromAsciiString(&data, &result, pathStr, strLength);
    mStagingProperties.setData(data);
}

Path::Path(const Path& path) : Node(path) {
    mStagingProperties.syncProperties(path.mStagingProperties);
}

const Cairo::RefPtr<cdroid::Path> Path::getUpdatedPath(bool useStagingData, Cairo::RefPtr<cdroid::Path> tempStagingPath) {
    if (useStagingData) {
        tempStagingPath->reset();
        VectorDrawableUtils::verbsToPath(tempStagingPath, mStagingProperties.getData());
        return tempStagingPath;
    } else {
        if (mSkPathDirty) {
            mSkPath.reset();
            VectorDrawableUtils::verbsToPath(mSkPath, mProperties.getData());
            mSkPathDirty = false;
        }
        return mSkPath;
    }
}

void Path::syncProperties() {
    if (mStagingPropertiesDirty) {
        mProperties.syncProperties(mStagingProperties);
    } else {
        mStagingProperties.syncProperties(mProperties);
    }
    mStagingPropertiesDirty = false;
}


FullPath::FullPath(const FullPath& path) : Path(path) {
    mStagingProperties.syncProperties(path.mStagingProperties);
}

static void applyTrim(Cairo::RefPtr<cdroid::Path>& outPath, const Cairo::RefPtr<cdroid::Path> inPath, float trimPathStart, float trimPathEnd,
                      float trimPathOffset) {
    if (trimPathStart == 0.0f && trimPathEnd == 1.0f) {
        outPath = inPath;
        return;
    }
    outPath->reset();
    if (trimPathStart == trimPathEnd) {
        // Trimmed path should be empty.
        return;
    }
    PathMeasure measure(inPath,false);
    const float len = measure.getLength();
    const float start = len * fmod((trimPathStart + trimPathOffset), 1.0f);
    const float end = len * fmod((trimPathEnd + trimPathOffset), 1.0f);

    if (start > end) {
        measure.getSegment(start, len, outPath, true);
        if (end > 0) {
            measure.getSegment(0, end, outPath, true);
        }
    } else {
        measure.getSegment(start, end, outPath, true);
    }
}

const Cairo::RefPtr<cdroid::Path> FullPath::getUpdatedPath(bool useStagingData,Cairo::RefPtr<cdroid::Path> tempStagingPath) {
    if (!useStagingData && !mSkPathDirty && !mProperties.mTrimDirty) {
        return mTrimmedSkPath;
    }
    Path::getUpdatedPath(useStagingData, tempStagingPath);
    Cairo::RefPtr<cdroid::Path> outPath;

    if (useStagingData) {
        // Mirror the non-staging branch's trim gate below: only non-identity
        // trim needs the pre-trim snapshot (PathMeasure walks `in` while
        // `out` is appended to). Skipping the identity case avoids a full
        // path deep copy per staging draw, which is every frame of an
        // animated vector.
        if (mStagingProperties.getTrimPathStart() != 0.0f
                || mStagingProperties.getTrimPathEnd() != 1.0f) {
            Cairo::RefPtr<cdroid::Path> inPath = std::make_shared<cdroid::Path>(*tempStagingPath);
            applyTrim(tempStagingPath, inPath, mStagingProperties.getTrimPathStart(),
                      mStagingProperties.getTrimPathEnd(), mStagingProperties.getTrimPathOffset());
        }
        outPath = tempStagingPath;
    } else {
        if (mProperties.getTrimPathStart() != 0.0f || mProperties.getTrimPathEnd() != 1.0f) {
            mProperties.mTrimDirty = false;
            applyTrim(mTrimmedSkPath, mSkPath, mProperties.getTrimPathStart(),
                      mProperties.getTrimPathEnd(), mProperties.getTrimPathOffset());
            outPath = mTrimmedSkPath;
        } else {
            outPath = mSkPath;
        }
    }
    const FullPathProperties& properties = useStagingData ? mStagingProperties : mProperties;
    const bool setFillPath = properties.getFillGradient() != nullptr || properties.getFillColor() != 0;//SK_ColorTRANSPARENT;
    if (setFillPath) {
        //outPath->setFillType(static_cast<SkPathFillType>(properties.getFillType()));
    }
    return outPath;
}

void FullPath::dump() {
    Path::dump();
    LOGD("stroke width, color, alpha: %f, %d, %f, fill color, alpha: %d, %f",
          mProperties.getStrokeWidth(), mProperties.getStrokeColor(), mProperties.getStrokeAlpha(),
          mProperties.getFillColor(), mProperties.getFillAlpha());
}

static inline uint32_t applyAlpha(uint32_t color, float alpha) {
    color&=0x00FFFFFF;
    color|=(int(255*alpha)&0xFF)<<24;
    return color;
}

void FullPath::draw(Canvas& outCanvas, bool useStagingData) {
    Cairo::RefPtr<cdroid::Path> tempStagingPath = obtainTempStagingPath();
    const FullPathProperties& properties = useStagingData ? mStagingProperties : mProperties;
    const Cairo::RefPtr<cdroid::Path> renderPath = getUpdatedPath(useStagingData, tempStagingPath);
    // AOSP gates fill/stroke on color != TRANSPARENT and applies alpha via
    // applyAlpha() (multiplies the alpha channel), not by OR-ing a pre-shifted
    // alpha byte. The old alpha-truthiness gate + `color | alphaByte` filled
    // stroke-only paths (btn_radio ring) as solid discs AND made fillAlpha=0
    // paths (checkbox box_inner/box_outer) opaque instead of transparent.
    const bool needsFill  = (properties.getFillGradient() != nullptr)
            || (properties.getFillColor() != (uint32_t)Color::TRANSPARENT);
    const bool needsStroke= (properties.getStrokeGradient()!= nullptr)
            || (properties.getStrokeColor() != (uint32_t)Color::TRANSPARENT);

    outCanvas.set_antialias(mAntiAlias?Cairo::ANTIALIAS_GRAY:Cairo::ANTIALIAS_NONE);
    renderPath->append_to_context(&outCanvas);
    if (needsFill) {
        if(properties.getFillGradient())
            outCanvas.set_source(properties.getFillGradient());
        else outCanvas.set_color(applyAlpha(properties.getFillColor(), properties.getFillAlpha()));
        outCanvas.set_fill_rule((Cairo::Context::FillRule)properties.getFillType());// EVEN_ODD WINDING
        if(needsStroke)
            outCanvas.fill_preserve();
        else outCanvas.fill();//drawPath(renderPath, paint);
    }

    if (needsStroke) {
        if(properties.getStrokeGradient())
            outCanvas.set_source(properties.getStrokeGradient());
        else outCanvas.set_color(applyAlpha(properties.getStrokeColor(), properties.getStrokeAlpha()));
        outCanvas.set_line_join((Cairo::Context::LineJoin)properties.getStrokeLineJoin());
        //paint.setStrokeJoin(SkPaint::Join(properties.getStrokeLineJoin()));
        outCanvas.set_line_cap((Cairo::Context::LineCap)properties.getStrokeLineCap());
        //paint.setStrokeCap(SkPaint::Cap(properties.getStrokeLineCap()));
        outCanvas.set_miter_limit(properties.getStrokeMiterLimit());//paint.setStrokeMiter(properties.getStrokeMiterLimit());
        outCanvas.set_line_width(properties.getStrokeWidth());//paint.setStrokeWidth(properties.getStrokeWidth());
        outCanvas.stroke();//drawPath(renderPath, paint);
    }
}

void FullPath::syncProperties() {
    Path::syncProperties();

    if (mStagingPropertiesDirty) {
        mProperties.syncProperties(mStagingProperties);
    } else {
        // Update staging property with property values from animation.
        mStagingProperties.syncProperties(mProperties);
    }
    mStagingPropertiesDirty = false;
}


//REQUIRE_COMPATIBLE_LAYOUT(FullPath::FullPathProperties::PrimitiveFields);

static_assert(sizeof(float) == sizeof(int32_t), "float is not the same size as int32_t");
static_assert(sizeof(uint32_t) == sizeof(int32_t), "SkColor is not the same size as int32_t");

bool FullPath::FullPathProperties::copyProperties(int8_t* outProperties, int length) const {
    int propertyDataSize = sizeof(FullPathProperties::PrimitiveFields);
    if (length != propertyDataSize) {
        FATAL("Properties needs exactly %d bytes, a byte array of size %d is provided",
                         propertyDataSize, length);
        return false;
    }

    PrimitiveFields* out = reinterpret_cast<PrimitiveFields*>(outProperties);
    *out = mPrimitiveFields;
    return true;
}

void FullPath::FullPathProperties::setColorPropertyValue(int propertyId, int32_t value) {
    Property currentProperty = static_cast<Property>(propertyId);
    if (currentProperty == Property::strokeColor) {
        setStrokeColor(value);
    } else if (currentProperty == Property::fillColor) {
        setFillColor(value);
    } else {
        FATAL("Error setting color property on FullPath: No valid property with id: %d", propertyId);
    }
}

void FullPath::FullPathProperties::setPropertyValue(int propertyId, float value) {
    Property property = static_cast<Property>(propertyId);
    switch (property) {
    case Property::strokeWidth: setStrokeWidth(value); break;
    case Property::strokeAlpha: setStrokeAlpha(value); break;
    case Property::fillAlpha  : setFillAlpha(value); break;
    case Property::trimPathStart: setTrimPathStart(value); break;
    case Property::trimPathEnd: setTrimPathEnd(value); break;
    case Property::trimPathOffset:setTrimPathOffset(value); break;
    default: FATAL("Invalid property id: %d for animation", propertyId);break;
    }
}

/////////////////////////////////////////////////////////////////////////////////////////////
void ClipPath::draw(Canvas& outCanvas, bool useStagingData) {
    Cairo::RefPtr<cdroid::Path> tempStagingPath = obtainTempStagingPath();
    getUpdatedPath(useStagingData, tempStagingPath);
    tempStagingPath->append_to_context(&outCanvas);
    outCanvas.clip();
}

Group::Group(const Group& group) : Node(group) {
    mStagingProperties.syncProperties(group.mStagingProperties);
}

void Group::draw(Canvas& outCanvas, bool useStagingData) {
    // Save the current clip and matrix information, which is local to this group.
    // apply the current group's matrix to the canvas
    Cairo::Matrix stackedMatrix = Cairo::identity_matrix();
    const GroupProperties& prop = useStagingData ? mStagingProperties : mProperties;
    double scalex = prop.getScaleX();
    getLocalMatrix(stackedMatrix, prop);
    outCanvas.save();
    outCanvas.transform(stackedMatrix);
    // Draw the group tree in the same order as the XML file.
    for (auto& child : mChildren) {
        child->draw(outCanvas, useStagingData);
    }
    outCanvas.restore();
    // Restore the previous clip and matrix information.
}

void Group::dump() {
    LOGD("Group %s has %zu children: ", mName.c_str(), mChildren.size());
    LOGD("Group translateX, Y : %f, %f, scaleX, Y: %f, %f", mProperties.getTranslateX(),
          mProperties.getTranslateY(), mProperties.getScaleX(), mProperties.getScaleY());
    for (size_t i = 0; i < mChildren.size(); i++) {
        mChildren[i]->dump();
    }
}

void Group::syncProperties() {
    // Copy over the dirty staging properties
    if (mStagingPropertiesDirty) {
        mProperties.syncProperties(mStagingProperties);
    } else {
        mStagingProperties.syncProperties(mProperties);
    }
    mStagingPropertiesDirty = false;
    for (auto& child : mChildren) {
        child->syncProperties();
    }
}

static float limitScale(float scale){
    const float sign = (scale >= 0) ? 1.0f : -1.0f;
    return (std::abs(scale)<FLT_EPSILON)?sign*FLT_EPSILON:scale;
}

void Group::getLocalMatrix(Cairo::Matrix& outMatrix, const GroupProperties& properties) {
    outMatrix.translate(properties.getPivotX(), properties.getPivotY());
    outMatrix.scale(limitScale(properties.getScaleX()), limitScale(properties.getScaleY()));
    outMatrix.rotate(properties.getRotation() * M_PI / 180.0);
    outMatrix.translate(-properties.getPivotX(), -properties.getPivotY());

    Cairo::Matrix translate = Cairo::translation_matrix(properties.getTranslateX(),properties.getTranslateY());
    outMatrix.multiply(outMatrix,translate);
}

void Group::addChild(Node* child) {
    mChildren.emplace_back(child);
    if (mPropertyChangedListener != nullptr) {
        child->setPropertyChangedListener(mPropertyChangedListener);
    }
}

bool Group::GroupProperties::copyProperties(float* outProperties, int length) const {
    int propertyCount = static_cast<int>(Property::count);
    if (length != propertyCount) {
        FATAL("Properties needs exactly %d bytes, a byte array of size %d is provided",propertyCount, length);
        return false;
    }

    PrimitiveFields* out = reinterpret_cast<PrimitiveFields*>(outProperties);
    *out = mPrimitiveFields;
    return true;
}

// TODO: Consider animating the properties as float pointers
// Called on render thread
float Group::GroupProperties::getPropertyValue(int propertyId) const {
    Property currentProperty = static_cast<Property>(propertyId);
    switch (currentProperty) {
        case Property::rotate:  return getRotation();
        case Property::pivotX:  return getPivotX();
        case Property::pivotY:  return getPivotY();
        case Property::scaleX:  return getScaleX();
        case Property::scaleY:  return getScaleY();
        case Property::translateX:return getTranslateX();
        case Property::translateY:return getTranslateY();
        default:
            FATAL("Invalid property index: %d", propertyId);
            return 0;
    }
}

// Called on render thread
void Group::GroupProperties::setPropertyValue(int propertyId, float value) {
    Property currentProperty = static_cast<Property>(propertyId);
    switch (currentProperty) {
    case Property::rotate:  setRotation(value); break;
    case Property::pivotX:  setPivotX(value);   break;
    case Property::pivotY:  setPivotY(value);   break;
    case Property::scaleX:  setScaleX(value);   break;
    case Property::scaleY:  setScaleY(value);   break;
    case Property::translateX:  setTranslateX(value);   break;
    case Property::translateY:  setTranslateY(value);   break;
    default: FATAL("Invalid property index: %d", propertyId);
    }
}

bool Group::isValidProperty(int propertyId) {
    return GroupProperties::isValidProperty(propertyId);
}

bool Group::GroupProperties::isValidProperty(int propertyId) {
    return propertyId >= 0 && propertyId < static_cast<int>(Property::count);
}

int Tree::draw(Canvas& outCanvas, ColorFilter* colorFilter, const Rect& bounds, bool needsMirroring, bool canReuseCache) {
    // The imageView can scale the canvas in different ways, in order to
    // avoid blurry scaling, we have to draw into a bitmap with exact pixel
    // size first. This bitmap size is determined by the bounds and the
    // canvas scale.
    Cairo::Matrix canvasMatrix;
    outCanvas.get_matrix(canvasMatrix);
    float canvasScaleX = 1.0f;
    float canvasScaleY = 1.0f;
    if (canvasMatrix.xy==0/*getSkewX() == 0*/ && canvasMatrix.yx==0/*getSkewY() == 0*/) {
        // Only use the scale value when there's no skew or rotation in the canvas matrix.
        // TODO: Add a cts test for drawing VD on a canvas with negative scaling factors.
        canvasScaleX = fabs(canvasMatrix.xx);//getScaleX());
        canvasScaleY = fabs(canvasMatrix.yy);//getScaleY());
    }
    int scaledWidth = (int)(bounds.width * canvasScaleX);
    int scaledHeight = (int)(bounds.height * canvasScaleY);
    scaledWidth = std::min(Tree::MAX_CACHED_BITMAP_SIZE, scaledWidth);
    scaledHeight = std::min(Tree::MAX_CACHED_BITMAP_SIZE, scaledHeight);

    if (scaledWidth <= 0 || scaledHeight <= 0) {
        return 0;
    }

    mStagingProperties.setScaledSize(scaledWidth, scaledHeight);
    outCanvas.save();//int saveCount =outCanvas->save(SaveFlags::MatrixClip);
    outCanvas.translate(bounds.left, bounds.top);

    // Handle RTL mirroring.
    if (needsMirroring) {
        outCanvas.translate(bounds.width, 0);
        outCanvas.scale(-1.0f, 1.0f);
    }
    mStagingProperties.setColorFilter(colorFilter);

    // At this point, canvas has been translated to the right position.
    // And we use this bound for the destination rect for the drawBitmap, so
    // we offset to (0, 0);
    Rect tmpBounds = bounds;
    tmpBounds.left=0;tmpBounds.top= 0;
    mStagingProperties.setBounds(tmpBounds);
    drawStaging(outCanvas);
    outCanvas.restore();
    return scaledWidth * scaledHeight;
}

void Tree::drawStaging(Canvas& outCanvas) {
    bool redrawNeeded = allocateBitmapIfNeeded(mStagingCache, mStagingProperties.getScaledWidth(),
                                               mStagingProperties.getScaledHeight());
    // draw bitmap cache. !mAllowCaching is AOSP's software-animation path: an
    // AVD sets it false at inflate, and the staging cache must then rebuild
    // every draw — animator frames mutate VPath/VGroup staging properties
    // through paths that carry no dirty notification, so the flag is the only
    // thing keeping the cached frame from freezing at trimPathEnd=0.
    if (redrawNeeded || mStagingCache.dirty || !mAllowCaching) {
        updateBitmapCache(mStagingCache.bitmap, true);
        mStagingCache.dirty = false;
    }
    // No destination clear here: on this rendering model draw() composites
    // straight onto the window surface, so erasing the bounds (CLEAR or
    // SOURCE) punches transparent holes into the already-painted host content
    // beneath — printerdemo's home icons showed as glyphs on black boxes, and
    // even a "transparent" clear renders black once the surface is flipped
    // without alpha compositing. Previous-frame leftovers within an animating
    // vector's bounds are handled by invalidation instead: AVD ticks call
    // invalidateSelf() (full bounds), the view repaints its background and
    // the OVER blit lands on fresh content.

    /*SkPaint tmpPaint;
    SkPaint* paint = updatePaint(&tmpPaint, &mStagingProperties);
    outCanvas.drawBitmap(*mStagingCache.bitmap, 0, 0, mStagingCache.bitmap->get_width(),
                          mStagingCache.bitmap->get_height(), mStagingProperties.getBounds().left,
                          mStagingProperties.getBounds().top,
                          mStagingProperties.getBounds().right(),
                          mStagingProperties.getBounds().bottom(), paint);*/
    // Composite the cache OVER the destination (Skia's drawBitmap uses SRC_OVER). SOURCE was a
    // porting bug: it replaced the destination with the cache, so the cache's transparent areas
    // (everywhere outside the vector paths) erased the host content beneath — e.g. a nav-button
    // vector on a blue toolbar punched a transparent square that showed the grey compositor surface
    // behind, instead of letting the toolbar show through.
    outCanvas.set_operator(Cairo::Context::Operator::OVER);
    outCanvas.scale(float(mStagingProperties.getBounds().width)/mStagingCache.bitmap->get_width(),
            float(mStagingProperties.getBounds().height)/mStagingCache.bitmap->get_height());
    // cairo anchors a surface pattern in the user space current AT set_source()
    // time — a scale() between set_source and paint samples the cache through
    // the PRE-scale space, so the blit degenerated to the cache's top-left
    // ~5x5 pixels (the AVD checkmark rendered as a few-pixel sliver). Scale
    // FIRST, flush (the cache was rasterized through a separate cairo context
    // in updateBitmapCache), then set the source and paint.
    mStagingCache.bitmap->flush();
    outCanvas.set_source(mStagingCache.bitmap,0,0);
    outCanvas.paint();
}

void Tree::updatePaint(Tree::TreeProperties*prop,Cairo::RefPtr<Cairo::Pattern>&stroke,Cairo::RefPtr<Cairo::Pattern>&fill){
    /*if (prop->getRootAlpha() == 1.0f && prop->getColorFilter() == nullptr) {
        return nullptr;
    } else {
        outPaint->setColorFilter(sk_ref_sp(prop->getColorFilter()));
        outPaint->setFilterQuality(kLow_SkFilterQuality);
        outPaint->setAlpha(prop->getRootAlpha() * 255);
        return outPaint;
    }*/
}

void Tree::updateBitmapCache(Bitmap& bitmap, bool useStagingData) {
    Bitmap outCache = bitmap;
    const int cacheWidth = outCache->get_width();
    const int cacheHeight = outCache->get_height();
    Canvas outCanvas(outCache);
    const auto op = outCanvas.get_operator();
    outCanvas.set_operator(Cairo::Context::Operator::CLEAR);
    outCanvas.set_source_rgba(0,0,0,0);
    outCanvas.paint();
    outCanvas.set_operator(op);
    const float viewportWidth = useStagingData ? mStagingProperties.getViewportWidth() : mProperties.getViewportWidth();
    const float viewportHeight= useStagingData ? mStagingProperties.getViewportHeight() : mProperties.getViewportHeight();
    const float scaleX = cacheWidth / viewportWidth;
    const float scaleY = cacheHeight / viewportHeight;
    outCanvas.scale(scaleX, scaleY);
    mRootNode->draw(outCanvas, useStagingData);

    // AOSP applies the color filter on the paint during the single cache
    // blit (Tree::draw's colorFilter argument); cairo has no per-pixel source
    // filter, so bake it into the cache instead: one full-surface pass
    // whenever the cache is (re)built, zero per-draw cost. apply() paints the
    // whole target (CTM-independent), and setColorFilter() already dirties
    // the cache when the filter object changes, so a tint/state change
    // re-bakes.
    const TreeProperties& props = useStagingData ? mStagingProperties : mProperties;
    if (ColorFilter* filter = props.getColorFilter()) {
        Rect filterRect;   // (l,t,w,h); apply() targets the whole surface
        filterRect.set(0, 0, cacheWidth, cacheHeight);
        filter->apply(outCanvas, filterRect);
    }
}

Tree::Cache::~Cache() {
    // memlimiter P0: unwind the raster accounting while the dimensions are
    // still readable (the reset below destroys the surface).
    if (bitmap && mmapBuffer == nullptr) {
        vdRasterTag()->sub((uint64_t)bitmap->get_width() * bitmap->get_height() * 4);
    } else if (mmapBuffer != nullptr) {
        vdRasterTag()->sub(mmapBytes);
    }
    // Drop the cairo surface BEFORE unmapping its pixels: the RefPtr release
    // destroys the (for_data) image surface, which never touches the buffer,
    // and the mapping stays valid for the surface's whole lifetime.
    bitmap.reset();
    if (mmapBuffer != nullptr) ::munmap(mmapBuffer, mmapBytes);
}

bool Tree::allocateBitmapIfNeeded(Cache& cache, int width, int height) {
    if (!canReuseBitmap(cache.bitmap, width, height)) {
        // Release the outgoing bitmap's backing first: a reused Cache slot
        // may hold an mmap'd buffer whose mapping must die with its surface.
        cache.bitmap.reset();
        if (cache.mmapBuffer != nullptr) {
            ::munmap(cache.mmapBuffer, cache.mmapBytes);
            cache.mmapBuffer = nullptr;
            cache.mmapBytes = 0;
        }
        // Arena bypass for the big caches (same policy as GFXCreateSurface's
        // surface_buffer_alloc and Window::captureGhost): full-screen cache
        // bitmaps are multi-MB and re-created whenever a larger scale is
        // requested; malloc-arena holes of interleaved sizes never return
        // to the OS, mmap frees at once. Smaller bitmaps ride cairo's own
        // allocation. Pre-zeroed pages match a fresh image surface.
        static constexpr size_t CACHE_BITMAP_MMAP_MIN = 512 * 1024;
        const size_t bytes = (size_t)width * (size_t)height * 4;
        if (bytes >= CACHE_BITMAP_MMAP_MIN) {
            void* buf = ::mmap(nullptr, bytes, PROT_READ | PROT_WRITE,
                               MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
            if (buf != MAP_FAILED) {
                cache.mmapBuffer = buf;
                cache.mmapBytes = bytes;
                cache.bitmap = Cairo::ImageSurface::create(
                        static_cast<unsigned char*>(buf),
                        Cairo::Surface::Format::ARGB32, width, height, width * 4);
                vdRasterTag()->add(bytes);
                return true;
            }
        }
        cache.bitmap = Cairo::ImageSurface::create(Cairo::Surface::Format::ARGB32,width, height);//Bitmap::allocateHeapBitmap(info);
        vdRasterTag()->add(bytes);
        return true;
    }
    vdRasterTag()->add((uint64_t)width * height * 4);   // the reused slot stays on the books
    return false;
}

bool Tree::canReuseBitmap(Bitmap& bitmap, int width, int height)const {
    return bitmap && (width <= bitmap->get_width()) && (height <= bitmap->get_height());
}

void Tree::onPropertyChanged(TreeProperties* prop) {
    if (prop == &mStagingProperties) {
        mStagingCache.dirty = true;
    } else {
        mCache.dirty = true;
    }
}

}/*endof namespace vectordrawable*/
}/*endof namespace cdroid*/
