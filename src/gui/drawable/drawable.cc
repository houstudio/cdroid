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
#include <drawable/drawable.h>
#include <cairomm/pattern.h>
#include <porting/cdlog.h>
#include <core/windowmanager.h>
#include <content/typedarray.h>
#include <widget/framework_styleable.h>
#include <drawable/drawableinflater.h>
#include <animation/property.h>   // drawableAlpha registry entry (bottom of this TU)

using namespace Cairo;
namespace cdroid {
using namespace cdroid::internal;

Drawable::ConstantState::~ConstantState() {
}

Drawable* Drawable::ConstantState::newDrawable(Resources* res) {
    (void)res;
    return newDrawable();
}

Drawable::Drawable() {
    mLevel = 0;
    mChangingConfigurations = 0;
    mVisible = true;
    mLayoutDirection = LayoutDirection::LTR;
    mCallback = nullptr;
    mBounds.set(0,0,0,0);
}

Drawable::~Drawable() {
}

void Drawable::setBounds(const Rect&r) {
    setBounds(r.left,r.top,r.width,r.height);
}

void Drawable::setBounds(int x,int y,int w,int h) {
    if((mBounds.left!=x)||(mBounds.top!=y)||(mBounds.width!=w)||(mBounds.height!=h)) {
        if(!mBounds.empty())
            invalidateSelf();
        mBounds.set(x,y,w,h);
        onBoundsChange(mBounds);
    }
}

bool Drawable::getPadding(Rect&padding) {
    padding.set(0,0,0,0);
    return false;
}

Insets Drawable::getOpticalInsets() {
    return Insets();
}

void Drawable::getOutline(Outline&outline){
    outline.setRect(getBounds());
    outline.setAlpha(0);
}

const Rect&Drawable::getBounds()const {
    return mBounds;
}

void Drawable::copyBounds(Rect&bounds)const{
    bounds = mBounds;
}

Rect Drawable::getDirtyBounds() const{
    return mBounds;
}

Drawable*Drawable::mutate() {
    return this;
}

void Drawable::clearMutated() {
}

void Drawable::inflate(Resources& r,XmlPullParser&parser,const AttributeSet&atts){
    // AOSP: inflate(r, parser, attrs, null)
    inflate(r, parser, atts, nullptr);
}

// AOSP Drawable.inflate(r, parser, attrs, @Nullable Theme): the default
// resolves the base Drawable attrs only (AOSP 4-arg default body; no
// re-dispatch).
void Drawable::inflate(Resources& r,XmlPullParser&parser,const AttributeSet&atts,const Resources::Theme* theme){
    auto ta = obtainAttributes(r, theme, atts, R::styleable::Drawable);
    mVisible = ta->getBoolean(R::styleable::Drawable_visible, mVisible);
}

// AOSP Drawable.applyTheme(@NonNull Theme): no-op at this layer — the base
// Drawable carries no pending attrs; subclasses owning mThemeAttrs
// (ColorDrawable) re-resolve them here.
void Drawable::applyTheme(const Resources::Theme& t){
    (void)t;
}

// AOSP Drawable.obtainAttributes(res, @Nullable Theme, set, attrs)
// (Drawable.java:1609-1615): a null theme means the THEME-LESS read —
// Resources.obtainAttributes keeps ?attr values raw (TYPE_ATTRIBUTE) so
// TypedArray.extractThemeAttrs() can record them as pending for a later
// applyTheme(); only a non-null theme resolves through the theme.
TypedArrayPtr Drawable::obtainAttributes(Resources& r,const Resources::Theme* theme,
        const AttributeSet& set,const uint32_t* attrs){
    if (theme) return theme->obtainStyledAttributes(&set, attrs);
    return r.obtainAttributes(&set, attrs);
}

void Drawable::inflateWithAttributes(XmlPullParser&parser,const AttributeSet&atts){
    // visible already read from TA in inflate()
}

Drawable* Drawable::createFromXmlInner(Resources& r,XmlPullParser&parser,const AttributeSet&atts){
    return DrawableInflater::inflateFromXml(r,parser.getName(),parser,atts);
}

Drawable* Drawable::createFromXmlInner(Resources& r,XmlPullParser&parser,const AttributeSet&atts,const Resources::Theme* theme){
    return DrawableInflater::inflateFromXml(r,parser.getName(),parser,atts,theme);
}

Drawable* Drawable::createFromXmlInnerForDensity(Resources& r,XmlPullParser&parser,const AttributeSet&atts,int density){
    return DrawableInflater::inflateFromXmlForDensity(r,parser.getName(),parser,atts,density);
}

Drawable* Drawable::createFromXmlInnerForDensity(Resources& r,XmlPullParser&parser,const AttributeSet&atts,int density,const Resources::Theme* theme){
    return DrawableInflater::inflateFromXmlForDensity(r,parser.getName(),parser,atts,density,theme);
}

/*int Drawable::getDimensionOrFraction(const std::string&value,int base,int def){
    if(value.find("%")!=std::string::npos){
    LOGD("%d %s[%.f]=%.2f",base,value.c_str(),std::stof(value),base*std::stof(value)/100);
        return base*std::stof(value)/100;
    }else if(value.find("px")!=std::string::npos){
        return std::stoi(value);
    }
    return def;
}*/

int Drawable::getOpacity() const{
    return UNKNOWN;
}

void Drawable::setHotspot(float x,float y) {
}

void Drawable::setHotspotBounds(int left,int top,int width,int height) {
}

void Drawable::getHotspotBounds(Rect&outRect)const{
    outRect = getBounds();
}

bool Drawable::isProjected()const{
    return false;
}

std::shared_ptr<Drawable::ConstantState>Drawable::getConstantState() {
    return nullptr;
}

void Drawable::setAutoMirrored(bool mirrored) {
}

bool Drawable::isAutoMirrored() const{
    return false;
}

void Drawable::setDither(bool){
}

void Drawable::setFilterBitmap(bool filter){
}

bool Drawable::isFilterBitmap()const{
    return false;
}
void Drawable::setColorFilter(const cdroid::RefPtr<ColorFilter>&cf) {
    mColorFilter = cf;
    invalidateSelf();
    LOGV("setColorFilter %p:%p",this,cf);
}

const cdroid::RefPtr<ColorFilter>Drawable::getColorFilter()const{
    return mColorFilter;
}

void Drawable::clearColorFilter(){
    setColorFilter(nullptr);
}

void Drawable::setColorFilter(int color,PorterDuffMode mode) {
    setColorFilter(std::make_shared<PorterDuffColorFilter>(color,mode));
}

void Drawable::setTint(int color) {
    setTintList(ColorStateList::valueOf(color));
}

cdroid::RefPtr<PorterDuffColorFilter>Drawable::updateTintFilter(const cdroid::RefPtr<PorterDuffColorFilter>& tintFilter,const RefPtr<ColorStateList>& tint,int tintMode) {
    if ( (tint == nullptr) || (tintMode == PorterDuff::Mode::NOOP) ) {
        return nullptr;
    }
    const int color = tint->getColorForState(getState(), Color::TRANSPARENT);
    if ((tintFilter == nullptr)||(tintFilter->getColor() != color)
            ||(tintFilter->getMode() != tintMode)) {
        return std::make_shared<PorterDuffColorFilter>(color, tintMode);
    }
    return tintFilter;
}

ColorFilter* Drawable::beginTintGroup(Canvas& canvas, const Rect& clipRect, ColorFilter* filter) {
    /* mColorFilter overrides the passed-in tint filter (Android: setColorFilter beats
     * tint). This single line is what makes ImageView/Drawable::setColorFilter work. */
    if (mColorFilter) filter = mColorFilter.get();
    if (!filter) return nullptr;
    canvas.save();
    canvas.rectangle(clipRect.left, clipRect.top, clipRect.width, clipRect.height);
    canvas.clip();
    canvas.push_group();
    return filter;
}

void Drawable::endTintGroup(Canvas& canvas, const Rect& filterRect, ColorFilter* filter) {
    /* Precondition: a group pushed by beginTintGroup is the active target holding the
     * drawable's content. The filter transforms that content in place (PorterDuff just
     * paints the tint color with a cairo operator — zero extra surfaces), then we pop
     * the group and composite the result back onto the real surface. */
    filter->apply(canvas, filterRect);
    canvas.pop_group_to_source();
    canvas.set_operator(Cairo::Context::Operator::OVER);
    canvas.paint();
    canvas.restore();
}

bool Drawable::drawTintedUniformRect(Canvas& canvas, const Rect& r,
        const Cairo::RefPtr<Cairo::Pattern>& fill, ColorFilter* filter) {
    if (!filter) return false;
    /* Zero extents: the group path clips to this rect too — nothing either way.
     * NEGATIVE extents fall through on purpose: cairo rectangle() flip-fills a
     * negative-size rect, exactly what the group path paints (beginTintGroup's
     * clip and the callers' paths traverse the swapped rect too) — skipping
     * them here would be a visible divergence from the group. */
    if (r.width == 0 || r.height == 0) return true;
    if (!fill || fill->get_type() != Cairo::Pattern::Type::SOLID) return false;
    /* Edges on the pixel grid: under a fractional transform (scale/rotate/
     * fractional translation) the rect boundary antialiases, and there the
     * group's mode(S, a*D) and the paint form a*mode(S, D) differ. Identity and
     * integer translations keep r's OWN edges at full coverage. What this gate
     * does NOT guard: an ambient clip in partial-coverage pixels (an AA arc
     * clip — ImageView::setCornerRadii) — there the two paths LEGITIMATELY
     * diverge (single mask here = AOSP's paint-riding semantics,
     * ColorDrawable.java:113; the group re-applies the clip mask three times,
     * giving an a^2 falloff that is a port artifact, not Android). Binary
     * clips (a = 0 or 1) are unaffected. */
    const Cairo::Matrix m = canvas.get_matrix();
    if (!(m.xx == 1.0 && m.yx == 0.0 && m.xy == 0.0 && m.yy == 1.0
          && m.x0 == std::floor(m.x0) && m.y0 == std::floor(m.y0)))
        return false;
    /* One 1x1 probe per THREAD: the framework renders on the UI thread only
     * (the input thread never draws), but an app may draw a tinted drawable on
     * a private canvas from a worker thread — a shared probe would serialize
     * two cairo_t's into one. thread_local restores the group path's
     * any-thread-its-own-canvas safety. Running the filter->apply() that the
     * group path would run makes this isomorphic rather than a formula
     * transcription: every ColorFilter subtype works with no per-type special
     * case. The per-pixel filters reach their pixels through
     * cairo_get_group_target, which returns the probe surface itself with no
     * group pushed. */
    thread_local const Cairo::RefPtr<Cairo::ImageSurface> probe =
        Cairo::ImageSurface::create(Cairo::Surface::Format::ARGB32, 1, 1);
    thread_local Canvas probeCanvas(probe);
    thread_local const Cairo::RefPtr<Cairo::SurfacePattern> probePattern = []{
        auto p = Cairo::SurfacePattern::create(probe);
        p->set_extend(Cairo::Pattern::Extend::REPEAT);
        p->set_filter(Cairo::SurfacePattern::Filter::NEAREST);
        return p;
    }();
    probeCanvas.set_operator(Cairo::Context::Operator::SOURCE);
    probeCanvas.set_source_rgba(0, 0, 0, 0);
    probeCanvas.paint();                  /* a previous draw's result must not leak into D */
    probeCanvas.set_operator(Cairo::Context::Operator::OVER);
    probeCanvas.set_source(fill);
    probeCanvas.rectangle(0, 0, 1, 1);
    probeCanvas.fill();
    filter->apply(probeCanvas, Rect{0, 0, 1, 1});
    /* Composite with OVER to match endTintGroup's composite-back exactly;
     * save/restore leaves the ambient operator as the group path's restore(). */
    canvas.save();
    canvas.set_operator(Cairo::Context::Operator::OVER);
    canvas.set_source(probePattern);
    canvas.rectangle(r.left, r.top, r.width, r.height);
    canvas.fill();
    canvas.restore();
    return true;
}

void Drawable::setTintList(const RefPtr<ColorStateList>& tint) {
}

void Drawable::setTintMode(int mode) {
}

void Drawable::setTintBlendMode(int blendMode) {
    setTintMode(BlendMode::toPorterDuffMode(blendMode));
}

int Drawable::parseBlendMode(int value,int defaultMode){
    switch(value){
    case  3: return BlendMode::SRC_OVER; /* XML: src_over  */
    case  5: return BlendMode::SRC_IN;   /* XML: src_in    */
    case  9: return BlendMode::SRC_ATOP; /* XML: src_atop  */
    case 14: return BlendMode::MODULATE; /* XML: multiply  (b/73224934 -> MODULATE) */
    case 15: return BlendMode::SCREEN;   /* XML: screen    */
    case 16: return BlendMode::PLUS;     /* XML: add       */
    default: return defaultMode;
    }
}

void Drawable::setSrcDensityOverride(int density){
    mSrcDensityOverride = density;
}

bool Drawable::isStateful()const {
    return false;
}

bool Drawable::hasFocusStateSpecified()const {
    return false;
}

bool Drawable::setState(const std::vector<int>&states) {
    // Android short-circuits when the state set is unchanged: no onStateChange call, returns false.
    if (mStateSet == states) return false;
    mStateSet = states;
    return onStateChange(states);
}

const std::vector<int>& Drawable::getState()const {
    return mStateSet;
}

bool Drawable::setLevel(int level) {
    if(mLevel != level) {
        mLevel = level;
        return onLevelChange(level);
    }
    return false;
}

int Drawable::getMinimumWidth() {
    const int intrinsicWidth = getIntrinsicWidth();
    return intrinsicWidth > 0 ? intrinsicWidth : 0;
}

int Drawable::getMinimumHeight() {
    const int intrinsicHeight = getIntrinsicHeight();
    return intrinsicHeight > 0 ? intrinsicHeight : 0;
}

bool Drawable::setLayoutDirection (int dir) {
    if (mLayoutDirection != dir) {
        mLayoutDirection = dir;
        return onLayoutDirectionChanged(dir);
    }
    return false;
}

int Drawable::getLayoutDirection()const {
    return mLayoutDirection;
}

int Drawable::getIntrinsicWidth() {
    return -1;
}

int Drawable::getIntrinsicHeight() {
    return -1;
}

bool Drawable::isVisible()const {
    return mVisible;
}

bool Drawable::setVisible(bool visible, bool restart) {
    const bool changed = mVisible != visible;
    if (changed) {
        mVisible = visible;
        invalidateSelf();
    }
    return changed;
}

int Drawable::getChangingConfigurations()const {
    return mChangingConfigurations;
}

void Drawable::setChangingConfigurations(int configs) {
    mChangingConfigurations =configs;
}

void Drawable::setCallback(Drawable::Callback*cbk) {
    mCallback = cbk;
}

Drawable::Callback* Drawable::getCallback()const {
    return mCallback;
}

void Drawable::scheduleSelf(const Runnable& what, int64_t when) {
    if(mCallback)mCallback->scheduleDrawable(*this, what, when);
}

void Drawable::unscheduleSelf(const Runnable& what) {
    if(mCallback)mCallback->unscheduleDrawable(*this, what);
}

void Drawable::invalidateSelf() {
    if(mCallback)mCallback->invalidateDrawable(*this);
}

void Drawable::jumpToCurrentState() {
}

Drawable*Drawable::getCurrent() {
    return this;
}

Cairo::RefPtr<Cairo::Region>Drawable::getTransparentRegion(){
    return nullptr;
}

int Drawable::resolveOpacity(int op1,int op2){
    if (op1 == op2) {
        return op1;
    }
    if (op1 == PixelFormat::UNKNOWN || op2 == PixelFormat::UNKNOWN) {
        return PixelFormat::UNKNOWN;
    }
    if (op1 == PixelFormat::TRANSLUCENT || op2 == PixelFormat::TRANSLUCENT) {
        return PixelFormat::TRANSLUCENT;
    }
    if (op1 == PixelFormat::TRANSPARENT || op2 == PixelFormat::TRANSPARENT) {
        return PixelFormat::TRANSPARENT;
    }
    return PixelFormat::OPAQUE;
}

int Drawable::resolveDensity(Resources* r, int parentDensity){
    // AOSP java:1669: a null Resources falls back to the parent density (keep
    // the drawable's own density instead of drifting to the display's).
    const int densityDpi = (r == nullptr) ? parentDensity : r->getDisplayMetrics().densityDpi;
    return densityDpi == 0 ? DisplayMetrics::DENSITY_DEFAULT : densityDpi;
}

PorterDuff::Mode Drawable::parseTintMode(int value, PorterDuff::Mode defaultMode) {
    switch (value) {
    case 3: return PorterDuff::Mode::SRC_OVER;
    case 5: return PorterDuff::Mode::SRC_IN;
    case 9: return PorterDuff::Mode::SRC_ATOP;
    case 14: return PorterDuff::Mode::MULTIPLY;
    case 15: return PorterDuff::Mode::SCREEN;
    case 16: return PorterDuff::Mode::ADD;
    default: return defaultMode;
    }
}

float Drawable::scaleFromDensity(float pixels, int sourceDensity, int targetDensity) {
    return pixels * targetDensity / sourceDensity;
}

int Drawable::scaleFromDensity(int pixels, int sourceDensity, int targetDensity, bool isSize) {
    if (pixels == 0 || sourceDensity == targetDensity)
        return pixels;

    const float result = pixels * targetDensity / (float) sourceDensity;
    if (!isSize)  return (int) result;

    const int rounded = round(result);
    if (rounded != 0)     return rounded;
    else if (pixels > 0) return 1;
    else return -1;
}

/* Drawable's registry entry (Material DrawableAlphaProperty lineage: the
 * string form "drawableAlpha" animates a Drawable's alpha). */
static ClassLoader<Property>& drawableProperties() {
    static ClassLoader<Property> table;   // Drawable's own registry (per-owner-class tables)
    return table;
}

namespace {
class DrawableAlphaProperty:public Property{
public:
    DrawableAlphaProperty() :Property("drawableAlpha",INT_TYPE){}

    AnimateValue get(void* object) const override{
        return ((Drawable*)object)->getAlpha();
    }
    void set(void*object, const AnimateValue&v) const override{
        ((Drawable*)object)->setAlpha(GET_VARIANT(v,int));
    }
};
static const DrawableAlphaProperty DRAWABLE_ALPHA;
}
REGISTER_PROPERTY_IN(drawableProperties, "drawableAlpha", (Property*)&DRAWABLE_ALPHA);

const Property* Drawable::ofProperty(const std::string& propertyName) const {
    if (propertyName.empty()) return nullptr;
    const auto* f = drawableProperties().find(propertyName);
    return f ? (*f)() : nullptr;
}

}
