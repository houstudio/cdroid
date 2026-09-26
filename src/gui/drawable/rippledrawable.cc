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
#include <widget/internal_R.h>
#include <drawable/rippledrawable.h>
#include <drawable/colorstatelist.h>
#include <stdexcept>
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
    if (mBackgroundAnimation) {
        mBackgroundAnimation->cancel();   // no-op when already ended
        delete mBackgroundAnimation;
        mBackgroundAnimation = nullptr;
    }
    // mRipple (the active, not-yet-exited ripple) is not in mExitingRipples — free it.
    delete mRipple;
    mRipple = nullptr;
    // Free every exiting ripple; pruneRipples() would skip unfinished ones and leak.
    for (auto r : mExitingRipples) delete r;
    mExitingRipples.clear();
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
    for (auto ripple:mExitingRipples) {
        ripple->end();
        delete ripple;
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
        const float x = mHasPending ? mPendingX:mHotspotBounds.centerX();
        const float y = mHasPending ? mPendingY:mHotspotBounds.centerY();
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

    const float x = (float)mHotspotBounds.centerX();
    const float y = (float)mHotspotBounds.centerY();
    canvas.translate(x, y);
    int color = Color::MAGENTA;
    if(mState->mColor)
        color = mState->mColor->getColorForState(getState(),0xFF000000);// AOSP falls back to Color.BLACK
    canvas.set_color(color);

    if (mBackground  && mBackground->isVisible()) {
        mBackground->draw(canvas, 1.f);
    }
    for (auto ripple:mExitingRipples) {
        // AOSP RippleForeground.drawSoftware: alpha = original paint alpha
        // (the ripple color's own alpha) * ripple opacity. The old code
        // stripped the color's alpha and scaled by 0x80, so fading-out
        // ripples never exceeded ~50% opacity.
        const int origAlpha = (color >> 24) & 0xFF;
        const int alpha = int(origAlpha * ripple->getOpacity() + 0.5f);
        canvas.set_color((color & 0x00FFFFFF) | (alpha << 24));
        ripple->draw(canvas,1.f);
    }

    if (active) active->draw(canvas,1.f);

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

void RippleDrawable::exitPatternedBackgroundAnimation() {
    mTargetBackgroundOpacity = 0;
    /* android-35 (RippleDrawable.java:832-838) cancels the old animator and
     * lets GC reclaim it; the port must free it explicitly. Safe here: the
     * animator carries only an update listener (no end listener of its own)
     * and cancel() synchronously unregisters it from the AnimationHandler,
     * so nothing references it once cancel() returns. */
    if (mBackgroundAnimation) {
        mBackgroundAnimation->cancel();
        delete mBackgroundAnimation;
        mBackgroundAnimation = nullptr;
    }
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
    if (mBackgroundAnimation) {
        mBackgroundAnimation->cancel();
        delete mBackgroundAnimation;
        mBackgroundAnimation = nullptr;
    }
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
    if (mState->mColor == nullptr
            && (mState->mTouchThemeAttrs.empty()
                || !a.hasValue(R::styleable::RippleDrawable_color))) {
        LOGE("<ripple> tag requires a valid color attribute");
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
}
