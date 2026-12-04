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
#include <drawable/rippledrawable.h>
#include <drawable/colorstatelist.h>
#include <stdexcept>
#include <core/cdroidefs.h>   // CDROID_PUBLIC_API (framework_styleable.h is this TU's first cdroid header)
#include <widget/framework_styleable.h>
namespace cdroid{
using namespace cdroid::internal;

RippleDrawable::RippleState::RippleState(LayerState* orig, RippleDrawable* owner, Resources* res)
    :LayerDrawable::LayerState(orig,owner,res){
    mColor = nullptr;
    mEffectColor = ColorStateList::valueOf(RippleDrawable::DEFAULT_EFFECT_COLOR);
    mMaxRadius = RADIUS_AUTO;
    if(dynamic_cast<RippleState*>(orig)){
        RippleState* origs = (RippleState*) orig;
        mTouchThemeAttrs = origs->mTouchThemeAttrs;
        mColor = origs->mColor;
        mEffectColor = origs->mEffectColor;
        mMaxRadius = origs->mMaxRadius;
        if (orig->mDensity != mDensity) {
            applyDensityScaling(orig->mDensity, mDensity);
        }
    }
}

RippleDrawable::RippleState::~RippleState(){
}

void RippleDrawable::RippleState::onDensityChanged(int sourceDensity, int targetDensity){
    LayerDrawable::LayerState::onDensityChanged(sourceDensity, targetDensity);
    applyDensityScaling(sourceDensity, targetDensity);
}

void RippleDrawable::RippleState::applyDensityScaling(int sourceDensity, int targetDensity) {
    if (mMaxRadius != RADIUS_AUTO) {
        mMaxRadius = Drawable::scaleFromDensity(
                mMaxRadius, sourceDensity, targetDensity, true);
    }
}

RippleDrawable* RippleDrawable::RippleState::newDrawable(){
    return new RippleDrawable(std::dynamic_pointer_cast<RippleState>(shared_from_this()), nullptr);
}

Drawable* RippleDrawable::RippleState::newDrawable(Resources* res) {
    return new RippleDrawable(std::dynamic_pointer_cast<RippleState>(shared_from_this()), res);
}

int RippleDrawable::RippleState::getChangingConfigurations()const{
    return LayerDrawable::LayerState::getChangingConfigurations()
        |(mColor != nullptr ? mColor->getChangingConfigurations() : 0);
}

/////////////////////////////////////////////////////////////////////////////////////////////////

RippleDrawable::RippleDrawable(std::shared_ptr<RippleState> state, Resources* res) {
    mState.reset(new RippleState(state.get(), this, res));
    mLayerState = mState;
    mDensity = Drawable::resolveDensity(res, mState->mDensity);
    mRipple  = nullptr;
    mBackground = nullptr;
    mHasPending = false;
    mRippleActive   = false;
    mOverrideBounds = false;
    if (mState->mChildren.size()) {
        ensurePadding();
        refreshPadding();
    }
    updateLocalState();
}

RippleDrawable::RippleDrawable():RippleDrawable(std::make_shared<RippleState>(nullptr,this,nullptr), nullptr){
}

RippleDrawable::RippleDrawable(const RefPtr<ColorStateList>& color,Drawable* content,Drawable* mask)
  :RippleDrawable(std::make_shared<RippleState>(nullptr,nullptr,nullptr), nullptr){
    if(content)addLayer(content,{0},-1,0,0,0,0);
    if(mask)addLayer(mask,{0},R::id::mask,0,0,0,0);
    setColor(color);
    ensurePadding();
    refreshPadding();
    updateLocalState();
}

RippleDrawable::~RippleDrawable(){
    /* The patterned background animator (a fresh ValueAnimator per
     * enter/exit show — android-35 :870-884 news one every time and lets GC
     * collect; the field is never nulled there) is owned here: freed at the
     * arm sites when replaced, and whatever instance is parked on the field
     * at death (naturally ended, awaiting its replacement) dies with the
     * drawable. */
    freeBackgroundAnimation();
    // mRipple (the active, not-yet-exited ripple) is not in mExitingRipples — free it.
    delete mRipple;
    mRipple = nullptr;
    // Free every exiting ripple; pruneRipples() would skip unfinished ones and leak.
    for (auto r : mExitingRipples) delete r;
    mExitingRipples.clear();
    // mBackground: news once (setBackgroundActive's hover/focus entry) and
    // was never freed - one RippleBackground + its animation/paint subtree
    // (~1008B/18 blocks) leaked per ripple-bearing drawable at death (AOSP
    // GC; review d5 W5-1, the pressed/focused hot path - every Button/
    // CheckBox state change rides it).
    delete mBackground;
    mBackground = nullptr;
}

std::shared_ptr<LayerDrawable::LayerState> RippleDrawable::createConstantState(
        LayerDrawable::LayerState* state, Resources* res) {
    // LayerDrawable::mutate() / getConstantState() route through this factory; producing a
    // RippleState keeps the ripple-specific fields (mColor/mEffectColor/mMaxRadius) live in the
    // copied state and makes newDrawable() yield a RippleDrawable.
    return std::make_shared<RippleState>(state, this, res);
}

RippleDrawable* RippleDrawable::mutate(){
    // LayerDrawable::mutate() is copy-on-write: it creates a fresh constant state (a RippleState,
    // via createConstantState above), recurses into the child drawables, and flips its own private
    // mMutated guard — all guarded so it runs once. It reassigns only its mLayerState handle, so
    // re-sync this subclass's mState to the new RippleState; ripple reads/writes then target the
    // private copy instead of the state shared with a sibling. Re-syncing every call is harmless
    // because super.mutate() is itself idempotent (its mMutated is private to LayerDrawable, which
    // is why this override does not guard on it directly).
    LayerDrawable::mutate();
    mState = std::dynamic_pointer_cast<RippleState>(mLayerState);
    // AOSP: the locally cached mask drawable may have changed after the state rebuild.
    mMask = findDrawableByLayerId(R::id::mask);
    return this;
}

void RippleDrawable::jumpToCurrentState(){
    LayerDrawable::jumpToCurrentState();

    if (mRipple) mRipple->end();

    if (mBackground) mBackground->jumpToFinal();
    cancelExitingRipples();
}

void RippleDrawable::cancelExitingRipples(){
    // AOSP ends EVERY exiting ripple first, then clears — the ripples stay
    // alive (GC) and IN the list while any end() re-enters getDirtyBounds,
    // which walks mExitingRipples. Deleting inside the loop dangled the
    // earlier entries for the later end() calls to read (vg f300 stack:
    // getBounds on a freed RippleForeground mid-loop).
    const size_t count = mExitingRipples.size();
    for (size_t i = 0; i < count; i++) {
        mExitingRipples[i]->end();
    }
    for (size_t i = 0; i < count; i++) {
        delete mExitingRipples[i];   // no GC here: reap only after all end()s returned
    }
    mExitingRipples.clear();
    // Always draw an additional "clean" frame after canceling animations.
    invalidateSelf(false);
}

int RippleDrawable::getOpacity()const{
    return TRANSLUCENT;
}

int RippleDrawable::getChangingConfigurations()const{
    // Mirror DrawableContainer/VectorDrawable: the drawable reports its instance configuration
    // OR'd with the constant state's so callers see the full set (instance | state | children |
    // ripple color). LayerDrawable::getConstantState() snapshots this value into the state.
    return Drawable::getChangingConfigurations() | mState->getChangingConfigurations();
}

bool RippleDrawable::onStateChange(const std::vector<int>&stateSet){
    const bool changed = LayerDrawable::onStateChange(stateSet);

    bool enabled = false;
    bool pressed = false;
    bool focused = false;
    bool hovered = false;

    for (int state : stateSet) {
        if (state == (int)cdroid::internal::R::attr::state_enabled) {
            enabled = true;
        } else if (state == (int)cdroid::internal::R::attr::state_focused) {
            focused = true;
        } else if (state == (int)cdroid::internal::R::attr::state_pressed) {
            pressed = true;
        } else if (state == (int)cdroid::internal::R::attr::state_hovered) {
            hovered = true;
        }
    }

    setRippleActive(enabled && pressed);
    setBackgroundActive(hovered, focused, pressed);
    return changed;
}

void RippleDrawable::setRippleActive(bool active){
    if (mRippleActive != active) {
        mRippleActive = active;
        if (active) {
            tryRippleEnter();
        } else {
            tryRippleExit();
        }
    }
}

void RippleDrawable::setBackgroundActive(bool hovered, bool focused, bool pressed){
    if ((mBackground == nullptr) && (hovered || focused)) {
        mBackground = new RippleBackground(this, mHotspotBounds, isBounded());
        mBackground->setup(mState->mMaxRadius, mDensity);
    }
    if (mBackground) {
        mBackground->setState(focused, hovered, pressed);
    }
}

void RippleDrawable::onBoundsChange(const Rect& bounds){
    LayerDrawable::onBoundsChange(bounds);

    if (!mOverrideBounds) {
        mHotspotBounds=bounds;
        onHotspotBoundsChanged();
    }

    for (auto ripple:mExitingRipples) {
        ripple->onBoundsChange();
    }

    if (mBackground) mBackground->onBoundsChange();

    if (mRipple) mRipple->onBoundsChange();

    invalidateSelf();
}

bool RippleDrawable::setVisible(bool visible, bool restart){
    bool changed = LayerDrawable::setVisible(visible, restart);

    if (!visible) {
        clearHotspots();
    } else if (changed) {
        // If we just became visible, ensure the background and ripple
        // visibilities are consistent with their internal states.
        if (mRippleActive) {
            tryRippleEnter();
        }

        // Skip animations, just show the correct final states.
        jumpToCurrentState();
    }
    return changed;
}

bool RippleDrawable::isProjected()const{
    if (isBounded())return false;

    // Otherwise, if the maximum radius is contained entirely within the
    // bounds then we don't need to project. This is sort of a hack to
    // prevent check box ripples from being projected across the edges of
    // scroll views. It does not impact rendering performance, and it can
    // be removed once we have better handling of projection in scrollable
    // views.
    const int radius = mState->mMaxRadius;
    const Rect drawableBounds = getBounds();
    const Rect hotspotBounds = mHotspotBounds;
    if (radius != RADIUS_AUTO
            && radius <= hotspotBounds.width / 2
            && radius <= hotspotBounds.height / 2
            && (drawableBounds==hotspotBounds
                    || drawableBounds.contains(hotspotBounds))) {
        return false;
    }
    return true;
}

bool RippleDrawable::isBounded()const{
    return getNumberOfLayers() > 0;
}


bool RippleDrawable::isStateful()const{
    return true;
}

bool RippleDrawable::hasFocusStateSpecified()const{
    return true;
}

void RippleDrawable::setColor(const RefPtr<ColorStateList>& color){
    if(mState->mColor!=color){
        mState->mColor = color;
        invalidateSelf(false);
    }
}

void RippleDrawable::setRadius(int radius) {
    mState->mMaxRadius = radius;
    invalidateSelf(false);
}

int RippleDrawable::getRadius()const{
    return mState->mMaxRadius;
}

void RippleDrawable::setEffectColor(const RefPtr<ColorStateList>& color){
    if(!color){
        throw std::invalid_argument("effect color cannot be null");
    }
    if(mState->mEffectColor != color){
        mState->mEffectColor = color;
        invalidateSelf(false);
    }
    // TODO: feed mEffectColor into the patterned-ripple shader color (AOSP line ~998
    // shader.setColor(color, effectColor)); the API surface + inflate + get/set are faithful, but
    // the Dual-tone rendering integration is deferred.
}

RefPtr<ColorStateList> RippleDrawable::getEffectColor()const{
    return mState->mEffectColor;
}

bool RippleDrawable::setDrawableByLayerId(int id, Drawable* drawable){
    if (LayerDrawable::setDrawableByLayerId(id, drawable)) {
        if (id == R::id::mask) {
            mMask = drawable;
            mHasValidMask = false;
        }
        return true;
    }
    return false;
}

void RippleDrawable::setPaddingMode(int mode) {
    LayerDrawable::setPaddingMode(mode);
}

bool RippleDrawable::RippleState::canApplyTheme(){
    return !mTouchThemeAttrs.empty()
            || (mColor != nullptr && mColor->canApplyTheme())
            || LayerDrawable::LayerState::canApplyTheme();
}

bool RippleDrawable::canApplyTheme() {
    return (mState != nullptr && mState->canApplyTheme()) || LayerDrawable::canApplyTheme();
}

// AOSP RippleDrawable.applyTheme(Theme): super (layers + own attrs) first,
// then re-resolve the ripple's recorded ?attr ids and refresh the local
// state. The color-list obtainForTheme hop is not ported (theme-preloaded
// ColorStateLists do not exist, canApplyTheme() is always false).
void RippleDrawable::applyTheme(const Resources::Theme& t) {
    LayerDrawable::applyTheme(t);

    auto state = mState;
    if (state == nullptr) {
        return;
    }

    if (!state->mTouchThemeAttrs.empty()) {
        auto a = t.resolveAttributes(state->mTouchThemeAttrs, R::styleable::RippleDrawable);
        if (a) {
            updateStateFromTypedArray(*a);
            // android-35 :641-646: update then verify the required color.
            verifyRequiredAttributes(*a);
        }
        state->mTouchThemeAttrs.clear();
    }

    updateLocalState();
}

void RippleDrawable::tryRippleEnter(){
    if (mExitingRipples.size() >= MAX_RIPPLES) {
        // This should never happen unless the user is tapping like a maniac
        // or there is a bug that's preventing ripples from being removed.
        return;
    }

    if (mRipple == nullptr) {
        const float x = mHasPending ? mPendingX : mHotspotBounds.left + mHotspotBounds.width / 2.f;
        const float y = mHasPending ? mPendingY : mHotspotBounds.top + mHotspotBounds.height / 2.f;
        mHasPending = false;
        mRipple = new RippleForeground(this, mHotspotBounds, x, y, mForceSoftware);
    }

    mRipple->setup(mState->mMaxRadius, mDensity);
    mRipple->enter();
}

void RippleDrawable::tryRippleExit(){
    if (mRipple != nullptr) {
        mExitingRipples.push_back(mRipple);
        mRipple->exit();
        mRipple = nullptr;
    }
}

void RippleDrawable::clearHotspots(){
    if(mRipple){
        mRipple->end();
        delete mRipple;
        mRipple =nullptr;
        mRippleActive =false;
    }
    if(mBackground)
        mBackground->setState(false,false,false);
    cancelExitingRipples();
}

void RippleDrawable::setHotspot(float x,float y){
    mHasPending=(mRipple==nullptr)||(mBackground ==nullptr);
    if (mHasPending){
         mPendingX =x;
         mPendingY = y;
    }
    if(mRipple)mRipple->move(x,y);
}

void RippleDrawable::setHotspotBounds(int left,int top,int w,int h){
    mOverrideBounds = true;
    mHotspotBounds.set(left,top,w,h);
    onHotspotBoundsChanged();
}

void RippleDrawable::getHotspotBounds(Rect&out)const{
    out = mHotspotBounds;
}

void RippleDrawable::onHotspotBoundsChanged(){
    for(auto ripple:mExitingRipples)
        ripple->onHotspotBoundsChanged();
    if(mRipple)mRipple->onHotspotBoundsChanged();
    if(mBackground)mBackground->onHotspotBoundsChanged();
}

void RippleDrawable::draw(Canvas& canvas){
    pruneRipples();

    // Clip to the dirty bounds, which will be the drawable bounds if we
    // have a mask or content and the ripple bounds if we're projecting.
    Rect bounds = getDirtyBounds();
    canvas.save();
    if (isBounded()) {
        canvas.rectangle(bounds.left,bounds.top,bounds.width,bounds.height);
        canvas.clip();
    }

    drawContent(canvas);
    drawBackgroundAndRipples(canvas);
    canvas.restore();
}

void RippleDrawable::invalidateSelf() {
    invalidateSelf(true);
}

void RippleDrawable::invalidateSelf(bool invalidateMask) {
    LayerDrawable::invalidateSelf();
    if (invalidateMask) {
        // Force the mask to update on the next draw().
        mHasValidMask = false;
    }
}

void RippleDrawable::pruneRipples() {
    for(auto it = mExitingRipples.begin();it!=mExitingRipples.end();){
        RippleForeground*fg = *it;
        if(fg->hasFinishedExit()){
            it = mExitingRipples.erase(it);
            delete fg;
        }else {
            it++;
        }
    }
}

int  RippleDrawable::getMaskType(){
    if ((mRipple == nullptr) && mExitingRipples.empty()
            && (mBackground == nullptr || !mBackground->isVisible())) {
        // We might need a mask later.
        return MASK_UNKNOWN;
    }

    if (mMask) {
        if (mMask->getOpacity() == OPAQUE) {
            // Clipping handles opaque explicit masks.
            return MASK_NONE;
        } else {
            return MASK_EXPLICIT;
        }
    }

    // Check for non-opaque, non-mask content.
    std::vector<ChildDrawable*>& array = mLayerState->mChildren;
    int count = array.size();
    for (int i = 0; i < count; i++) {
        if (array[i]->mDrawable->getOpacity() != OPAQUE) {
            return MASK_CONTENT;
        }
    }

    // Clipping handles opaque content.
    return MASK_NONE;
}

void RippleDrawable::drawContent(Canvas& canvas) {
    // Draw everything except the mask.
    std::vector<ChildDrawable*> &array = mLayerState->mChildren;
    const int count = (int)mLayerState->mChildren.size();
    for (int i = 0; i < count; i++) {
        if (array[i]->mId != R::id::mask) {
            array[i]->mDrawable->draw(canvas);
        }
    }
}

void RippleDrawable::updateMaskShaderIfNeeded() {
    /*AOSP RippleDrawable.updateMaskShaderIfNeeded (android-11 solid-path
      lineage; android-36 keeps the method feeding the patterned shader):
      lazily rasterize the mask — or the non-opaque content — into an
      ALPHA_8 buffer anchored at the bounds origin, rebuilt whenever
      invalidateSelf(true) cleared mHasValidMask. The cairo stand-in for
      the BitmapShader is this A8 ImageSurface applied as a group mask at
      composite time (drawBackgroundAndRipples).*/
    if (mHasValidMask) {
        return;
    }

    const int maskType = getMaskType();
    if (maskType == MASK_UNKNOWN) {
        return;
    }

    mHasValidMask = true;

    const Rect bounds = getBounds();
    if (maskType == MASK_NONE || bounds.empty()) {
        mMaskBuffer.reset();
        return;
    }

    // Ensure we have a correctly-sized buffer. A fresh A8 surface starts
    // zeroed (transparent), like Bitmap.createBitmap(ALPHA_8); a reused
    // one is erased to transparent below.
    if (!mMaskBuffer || mMaskBuffer->get_width() != bounds.width
            || mMaskBuffer->get_height() != bounds.height) {
        mMaskBuffer = Cairo::ImageSurface::create(Cairo::Surface::Format::A8,
                bounds.width, bounds.height);
    } else {
        Cairo::RefPtr<Cairo::Context> erase = Cairo::Context::create(mMaskBuffer);
        erase->set_operator(Cairo::Context::Operator::CLEAR);
        erase->paint();
    }

    // Draw the appropriate mask anchored to (0,0). Drawing colored
    // drawables onto A8 accumulates their alpha coverage — the exact
    // ALPHA_8 semantics AOSP relies on.
    Canvas maskCanvas(mMaskBuffer);
    maskCanvas.translate(-bounds.left, -bounds.top);
    if (maskType == MASK_EXPLICIT) {
        drawMask(maskCanvas);
    } else if (maskType == MASK_CONTENT) {
        drawContent(maskCanvas);
    }
}

void RippleDrawable::drawBackgroundAndRipples(Canvas& canvas) {
    // android-35 RippleDrawable.java:956-958 (drawPatternedBackground head):
    // the enter/exit paths only ARM mRunBackgroundAnimation; the draw pass
    // consumes it here and starts the opacity animator. BEFORE the
    // nothing-to-draw early return below — armed-by-focus with no active
    // ripple must still consume the flag (and run the animator), or it stays
    // armed forever.
    if (mRunBackgroundAnimation) {
        startBackgroundAnimation();
    }

    RippleForeground* active = mRipple;
    if ((active == nullptr) && mExitingRipples.empty() && (mBackground == nullptr || !mBackground->isVisible())) {
        // Move along, nothing to draw here.
        return;
    }

    // AOSP runs updateRipplePaint() (which calls this) before every draw;
    // a mask present means the circles below only show through its shape.
    updateMaskShaderIfNeeded();
    const bool masked = (mMaskBuffer != nullptr);

    /*AOSP uses exactCenterX/Y (left + width/2f) — integer centerX can sit
      half a pixel off the visual center on odd-sized bounds.*/
    const float x = mHotspotBounds.left + mHotspotBounds.width / 2.f;
    const float y = mHotspotBounds.top + mHotspotBounds.height / 2.f;
    canvas.translate(x, y);
    /* AOSP android-36 RippleDrawable.java:996: the fallback color is
     * Color.BLACK (MAGENTA is the EFFECT color's own fallback, :998) —
     * this default is only visible when mColor is null, which inflate's
     * verifyRequiredAttributes already rejects. */
    int color = Color::BLACK;
    if(mState->mColor)
        color = mState->mColor->getColorForState(getState(), Color::BLACK);
    canvas.set_color(color);

    /*AOSP's paint alpha = colorAlpha * opacity, set inside each component's
      draw. The canvas is the paint here, so pre-bake the product into the
      color before each draw — background and the ACTIVE ripple too (both
      used to paint at full color alpha, so the enter fade and the
      focus/hover halo never showed).*/
    const int origAlpha = (color >> 24) & 0xFF;
    const auto modulate = [&](float opacity) {
        const int alpha = int(origAlpha * opacity + 0.5f);
        canvas.set_color((color & 0x00FFFFFF) | (alpha << 24));
    };

    /*android-36 RippleDrawable.java:1166-1197: EVERY component takes the
     * ONE masked paint (shader=A8 mask + SRC_IN full-alpha color,
     * updateRipplePaint :1238-1250) through its own draw — the mask
     * multiplies each circle's alpha BEFORE its own SRC_OVER. The old
     * port pushed a group, composited all circles, and masked once: in
     * partial mask coverage (every content AA pixel under MASK_CONTENT,
     * rounded MASK_EXPLICIT fringes) that drops the under-circle's
     * am*(1-am) contribution — the pressed halo+ripple overlap rendered
     * darker than AOSP (pinned by RippleMaskSemantics.* tests). The
     * per-draw clip+mask form below is AOSP verbatim AND drops the
     * per-frame bounds-sized offscreen group from the animation hot path.
     * The mask anchor in this translated (hotspot-center) user space is
     * (bounds.left - x, bounds.top - y) — updateRipplePaint's
     * mMaskMatrix.setTranslate(bounds.left - x, bounds.top - y) exactly
     * (the port's former group composite anchored (left, top) in the
     * un-translated space; same device point).*/
    const Rect b = getBounds();
    const double mx = masked ? (double)b.left - x : 0.0;
    const double my = masked ? (double)b.top - y : 0.0;

    if (mBackground  && mBackground->isVisible()) {
        modulate(mBackground->getOpacity());
        if (masked) mBackground->drawMasked(canvas, mMaskBuffer, mx, my);
        else mBackground->draw(canvas, 1.f);
    }
    for (auto ripple:mExitingRipples) {
        modulate(ripple->getOpacity());
        if (masked) ripple->drawMasked(canvas, mMaskBuffer, mx, my);
        else ripple->draw(canvas,1.f);
    }

    if (active) {
        modulate(active->getOpacity());
        if (masked) active->drawMasked(canvas, mMaskBuffer, mx, my);
        else active->draw(canvas,1.f);
    }

    canvas.translate(-x, -y);
}

void RippleDrawable::drawMask(Canvas& canvas) {
    mMask->draw(canvas);

}

void RippleDrawable::drawSolid(Canvas& canvas){
    pruneRipples();

    // Clip to the dirty bounds, which will be the drawable bounds if we
    // have a mask or content and the ripple bounds if we're projecting.
    Rect bounds = getDirtyBounds();
    canvas.save();
    if (isBounded()) {
        canvas.rectangle(bounds);
        canvas.clip();
    }

    drawContent(canvas);
    drawBackgroundAndRipples(canvas);
    canvas.restore();
}

/* android-35 (RippleDrawable.java:832-838 / :856-868) cancels the old
 * background animator and lets GC reclaim it; the port must free it
 * explicitly. Safe at every site: the animator carries only an update
 * listener (no end listener of its own) and cancel() synchronously
 * unregisters it from the AnimationHandler, so nothing references it once
 * cancel() returns. */
void RippleDrawable::freeBackgroundAnimation() {
    if (mBackgroundAnimation) {
        mBackgroundAnimation->cancel();   // no-op when already ended
        delete mBackgroundAnimation;
        mBackgroundAnimation = nullptr;
    }
}

void RippleDrawable::exitPatternedBackgroundAnimation() {
    mTargetBackgroundOpacity = 0;
    freeBackgroundAnimation();
    // after cancel
    mRunBackgroundAnimation = true;
    invalidateSelf(false);
}

void RippleDrawable::startPatternedAnimation() {
    mAddRipple = true;
    invalidateSelf(false);
}

void RippleDrawable::exitPatternedAnimation() {
    mExitingAnimation = true;
    invalidateSelf(false);
}

void RippleDrawable::enterPatternedBackgroundAnimation(bool focused, bool hovered) {
    mBackgroundOpacity = 0;
    mTargetBackgroundOpacity = focused ? .6f : hovered ? .2f : 0.f;
    /* Same as exitPatternedBackgroundAnimation: android-35 :856-868 cancels
     * and leans on GC; free the predecessor here. */
    freeBackgroundAnimation();
    // after cancel
    mRunBackgroundAnimation = true;
    invalidateSelf(false);
}

void RippleDrawable::startBackgroundAnimation() {
    mRunBackgroundAnimation = false;
    /*if (Looper::myLooper() == nullptr) {
        LOGW("Thread doesn't have a looper. Skipping animation.");
        return;
    }*/
    mBackgroundAnimation = ValueAnimator::ofFloat({mBackgroundOpacity, mTargetBackgroundOpacity});
    mBackgroundAnimation->setInterpolator(LinearInterpolator::Instance);
    mBackgroundAnimation->setDuration(BACKGROUND_OPACITY_DURATION);
    mBackgroundAnimation->addUpdateListener([this](ValueAnimator&anim){
        mBackgroundOpacity = GET_VARIANT(anim.getAnimatedValue(),float);
        invalidateSelf(false);
    });
    mBackgroundAnimation->start();
}

Rect RippleDrawable::getDirtyBounds() const{
    if (!isBounded()) {
        Rect drawingBounds = mDrawingBounds;
        Rect dirtyBounds = mDirtyBounds;
        dirtyBounds = drawingBounds;
        drawingBounds.set(0,0,0,0);

        const int cX = (int) mHotspotBounds.centerX();
        const int cY = (int) mHotspotBounds.centerY();
        Rect rippleBounds;

        const std::vector<RippleForeground*>& activeRipples = mExitingRipples;
        const int N = (int)mExitingRipples.size();
        for (int i = 0; i < N; i++) {
            activeRipples[i]->getBounds(rippleBounds);
            rippleBounds.offset(cX, cY);
            drawingBounds.Union(rippleBounds);
        }

        if (mBackground) {
            mBackground->getBounds(rippleBounds);
            rippleBounds.offset(cX, cY);
            drawingBounds.Union(rippleBounds);
        }

        dirtyBounds.Union(drawingBounds);
        dirtyBounds.Union(LayerDrawable::getDirtyBounds());
        return dirtyBounds;
    } else {
        return getBounds();
    }
}

void RippleDrawable::inflate(Resources&r,XmlPullParser&parser,const AttributeSet&atts,const Resources::Theme* theme){
    auto ta = obtainAttributes(r, theme, atts, R::styleable::RippleDrawable);

    // Force padding default to STACK before inflating.
    setPaddingMode(PADDING_MODE_STACK);

    LayerDrawable::inflate(r,parser,atts, theme);

    if (ta) {
        updateStateFromTypedArray(*ta);
        // android-35 :553: updateStateFromTypedArray(a); verifyRequiredAttributes(a)
        verifyRequiredAttributes(*ta);
    }

    updateLocalState();
}

// android-35 RippleDrawable.verifyRequiredAttributes (:619-626): <ripple>
// requires a color — either resolved now or pending in the theme attrs.
// AOSP throws XmlPullParserException; the port's drawable convention (see
// InsetDrawable::verifyRequiredAttributes) logs instead, keeping a bad
// resource from taking the process down at inflate time.
void RippleDrawable::verifyRequiredAttributes(const TypedArray& a) {
    /*AOSP throws XmlPullParserException here — aborting the inflate of a
      <ripple> with no color; CDROID's sanctioned channel is the same
      throw (DrawableInflater catches, frees the half-inflated drawable,
      rethrows — see drawableinflater.cc). The old LOGE-and-continue left
      a colorless ripple quietly falling back to MAGENTA at draw time.*/
    if (mState->mColor == nullptr
            && (mState->mTouchThemeAttrs.empty()
                || !a.hasValue(R::styleable::RippleDrawable_color))) {
        throw std::logic_error("<ripple> tag requires a valid color attribute");
    }
}

void RippleDrawable::updateStateFromTypedArray(const TypedArray& a) {
    // Extract the theme attributes, if any.
    mState->mTouchThemeAttrs = a.extractThemeAttrs();

    const RefPtr<ColorStateList> color = a.getColorStateList(R::styleable::RippleDrawable_color);
    if (color) mState->mColor = color;

    const RefPtr<ColorStateList> effectColor = a.getColorStateList(R::styleable::RippleDrawable_effectColor);
    if (effectColor) mState->mEffectColor = effectColor;

    mState->mMaxRadius = a.getDimensionPixelSize(R::styleable::RippleDrawable_radius, mState->mMaxRadius);
}

void RippleDrawable::updateLocalState() {
    // Initialize from constant state.
    mMask = findDrawableByLayerId(R::id::mask);
}

// DrawableInflater class-name registry (see drawable.h).
REGISTER_DRAWABLE(RippleDrawable, "ripple")

}

