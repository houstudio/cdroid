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
#include <drawable/animatedrotatedrawable.h>
#include <drawable/bitmapdrawable.h>
#include <core/cdroidefs.h>   // CDROID_PUBLIC_API (framework_styleable.h is this TU's first cdroid header)
#include <widget/framework_styleable.h>
#include <core/systemclock.h>
#include <utils/mathutils.h>
#include <porting/cdlog.h>
#include <fstream>

using namespace Cairo;
namespace cdroid{
using namespace cdroid::internal;

AnimatedRotateDrawable::AnimatedRotateState::AnimatedRotateState(){
    // AOSP AnimatedRotateState defaults: absolute top-left pivot (0,0), NOT
    // a centered relative one.
    mPivotX = mPivotY = 0;
    mPivotXRel=mPivotYRel=false;
    mFrameDuration=150;
    mFramesCount=12;
}

AnimatedRotateDrawable::AnimatedRotateState::AnimatedRotateState(const AnimatedRotateState& orig)
    :DrawableWrapperState(orig){
    mPivotXRel = orig.mPivotXRel;
    mPivotX = orig.mPivotX;
    mPivotYRel = orig.mPivotYRel;
    mPivotY = orig.mPivotY;
    mFramesCount = orig.mFramesCount;
    mFrameDuration = orig.mFrameDuration;
}

AnimatedRotateDrawable* AnimatedRotateDrawable::AnimatedRotateState::newDrawable(){
    return (AnimatedRotateDrawable*)newDrawable(nullptr);
}

Drawable* AnimatedRotateDrawable::AnimatedRotateState::newDrawable(Resources* res){
    return new AnimatedRotateDrawable(std::dynamic_pointer_cast<AnimatedRotateState>(shared_from_this()), res);
}
// (AOSP's state has no getChangingConfigurations override — the
//  DrawableWrapperState base answers; same here.)
////////////////////////////////////////////////////////////////////////////////////////////////
AnimatedRotateDrawable::AnimatedRotateDrawable()
    :AnimatedRotateDrawable(std::make_shared<AnimatedRotateState>(), nullptr){
}

AnimatedRotateDrawable::AnimatedRotateDrawable(std::shared_ptr<AnimatedRotateState> state,Resources*res):DrawableWrapper(state,res){
    mState  = state;
    mRunning= false;
    mIncrement= 360./state->mFramesCount;
    mCurrentDegrees = .0f;

    updateLocalState();
    mNextFrame = [this](){
        mCurrentDegrees += mIncrement;
        if( (mIncrement < 0) && (mCurrentDegrees < -360.f - mIncrement) ){
            mCurrentDegrees = 0.f;
        }else if ((mIncrement > 0) && (mCurrentDegrees > 360.0f - mIncrement)) {
            mCurrentDegrees = 0.0f;
        }
        invalidateSelf();
        nextFrame();
    };
}

AnimatedRotateDrawable::~AnimatedRotateDrawable(){
    stop();
    mNextFrame = nullptr;
}

std::shared_ptr<DrawableWrapper::DrawableWrapperState> AnimatedRotateDrawable::mutateConstantState(){
    mState = std::make_shared<AnimatedRotateState>(*mState);
    return mState;
}

float AnimatedRotateDrawable::getPivotX()const{
    return mState->mPivotX;
}

float AnimatedRotateDrawable::getPivotY()const{
    return mState->mPivotY;
}

void AnimatedRotateDrawable::setPivotX(float pivotX){
    mState->mPivotX=pivotX;
}

void AnimatedRotateDrawable::setPivotY(float pivotY){
     mState->mPivotY=pivotY;
}

bool AnimatedRotateDrawable::isPivotXRelative()const{
    return mState->mPivotXRel;
}

void AnimatedRotateDrawable::setPivotXRelative(bool relative){
    mState->mPivotXRel=relative;
}

bool AnimatedRotateDrawable::isPivotYRelative()const{
    return mState->mPivotYRel;
}

void AnimatedRotateDrawable::setPivotYRelative(bool relative){
    mState->mPivotYRel=relative;
}

void AnimatedRotateDrawable::start() {
    LOGV("AnimatedRotateDrawable.start %p, mRunning=%d",this,mRunning);
    if (!mRunning) {
        mRunning = true;
        nextFrame();
    }
}

void AnimatedRotateDrawable::stop() {
    LOGV("AnimatedRotateDrawable.stoped %p,running=%d",this,mRunning);
    mRunning = false;
    unscheduleSelf(mNextFrame);
}

bool AnimatedRotateDrawable::isRunning() {
    return mRunning;
}

void AnimatedRotateDrawable::nextFrame() {
    // AOSP nextFrame(): just (un)schedule — the degree advance lives solely in
    // the mNextFrame runnable, and there is no mRunning gate here.
    unscheduleSelf(mNextFrame);
    scheduleSelf(mNextFrame, SystemClock::uptimeMillis() + mState->mFrameDuration);
}

bool AnimatedRotateDrawable::setVisible(bool visible, bool restart){
    const bool changed = DrawableWrapper::setVisible(visible, restart);
    if (visible) {
        if (changed || restart) {
            mCurrentDegrees = 0.0f;
            nextFrame();
        }
    } else {
        unscheduleSelf(mNextFrame);
    }
    return changed;
}

void AnimatedRotateDrawable::setFramesCount(int framesCount) {
    mState->mFramesCount = framesCount;
    mIncrement = 360.0f / mState->mFramesCount;
}

void AnimatedRotateDrawable::setFramesDuration(int framesDuration) {
    mState->mFrameDuration = framesDuration;
}

void AnimatedRotateDrawable::updateLocalState(){
    mIncrement = 360.0f / mState->mFramesCount;

    // Force the wrapped drawable to use filtering and AA, if applicable,
    // so that it looks smooth when rotated.
    Drawable* drawable = getDrawable();
    if (drawable != nullptr) {
        drawable->setFilterBitmap(true);
        if (dynamic_cast<BitmapDrawable*>(drawable)) {
            ((BitmapDrawable*)drawable)->setAntiAlias(true);
        }
    }
}

void AnimatedRotateDrawable::draw(Canvas& canvas) {
    Drawable* drawable = getDrawable();
    const Rect bounds = drawable->getBounds();
    const int w = bounds.width;
    const int h = bounds.height;

    // AOSP draw (android-12 & android-35 alike): relative pivots against the
    // bounds SIZE, then rotated about px + bounds.left / py + bounds.top.
    const float px = mState->mPivotXRel ? (w * mState->mPivotX) : mState->mPivotX;
    const float py = mState->mPivotYRel ? (h * mState->mPivotY) : mState->mPivotY;
    LOGV("%p bounds(%d,%d %d,%d) pivot=%f,%f pxy=%f,%f degrees=%f",this,bounds.left,bounds.top,bounds.width,bounds.height,
         mState->mPivotX, mState->mPivotY,px,py,mCurrentDegrees);

    Matrix mtx=identity_matrix();
    mtx.translate(px + bounds.left, py + bounds.top);
    mtx.rotate(MathUtils::toRadians(mCurrentDegrees));
    mtx.translate(-(px + bounds.left), -(py + bounds.top));

    if(drawable){
        canvas.save();
        canvas.transform(mtx);
        drawable->draw(canvas);
        canvas.restore();
    }
}

void AnimatedRotateDrawable::inflate(Resources& r,XmlPullParser&parser,const AttributeSet&atts, const Resources::Theme* theme){
    // AOSP inflate: obtainAttributes, THEN super.inflate (advances the parser
    // and sets the wrapped drawable), THEN state update + local refresh.
    auto ta = obtainAttributes(r, theme, atts, R::styleable::AnimatedRotateDrawable);
    DrawableWrapper::inflate(r,parser,atts, theme);
    if (ta) {
        updateStateFromTypedArray(*ta);
    }
    updateLocalState();
}

void AnimatedRotateDrawable::applyTheme(const Resources::Theme& t){
    // AOSP applyTheme: super first (re-themes the wrapped drawable), then
    // re-resolve this level's ?attr set into the state and refresh — the
    // RotateDrawable house pattern from the themed-inflation pass.
    DrawableWrapper::applyTheme(t);
    auto state = mState;
    if (state == nullptr) {
        return;
    }
    if (!state->mThemeAttrs.empty()) {
        auto a = t.resolveAttributes(state->mThemeAttrs, R::styleable::AnimatedRotateDrawable);
        if (a) updateStateFromTypedArray(*a);
        state->mThemeAttrs.clear();
    }
    updateLocalState();
}

void AnimatedRotateDrawable::updateStateFromTypedArray(const TypedArray& a){
    if (mState == nullptr) {
        return;
    }
    // AOSP updateStateFromTypedArray: account for any configuration changes,
    // stash the ?attr ids for applyTheme; a pivot is relative when the raw
    // value is TYPE_FRACTION ("50%" -> getFraction), an absolute float
    // otherwise (tv.getFloat — NOT a dimension-pixel read).
    mState->mChangingConfigurations |= a.getChangingConfigurations();
    mState->mThemeAttrs = a.extractThemeAttrs();

    TypedValue tv;
    if (a.hasValue(R::styleable::AnimatedRotateDrawable_pivotX)) {
        a.peekValue(R::styleable::AnimatedRotateDrawable_pivotX, &tv);
        mState->mPivotXRel = (tv.type == TypedValue::TYPE_FRACTION);
        mState->mPivotX = mState->mPivotXRel ? tv.getFraction(1.f, 1.f) : tv.getFloat();
    }
    if (a.hasValue(R::styleable::AnimatedRotateDrawable_pivotY)) {
        a.peekValue(R::styleable::AnimatedRotateDrawable_pivotY, &tv);
        mState->mPivotYRel = (tv.type == TypedValue::TYPE_FRACTION);
        mState->mPivotY = mState->mPivotYRel ? tv.getFraction(1.f, 1.f) : tv.getFloat();
    }
    // frameDuration/framesCount lack a framework arsc id (CDROID-private): read via
    // the string bridge (text-XML works; binary returns the default — harmless).
    setFramesCount(a.getInt(R::styleable::AnimatedRotateDrawable_framesCount, mState->mFramesCount));
    setFramesDuration(a.getInt(R::styleable::AnimatedRotateDrawable_frameDuration, mState->mFrameDuration));
}


// DrawableInflater class-name registry (see drawable.h).
REGISTER_DRAWABLE(AnimatedRotateDrawable, "animated-rotate")

}

