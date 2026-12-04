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
#include <drawable/rotatedrawable.h>
#include <utils/mathutils.h>
#include <content/typedvalue.h>
#include <core/cdroidefs.h>   // CDROID_PUBLIC_API (framework_styleable.h is this TU's first cdroid header)
#include <widget/framework_styleable.h>
#include <porting/cdlog.h>

using namespace Cairo;
namespace cdroid{
using namespace cdroid::internal;

RotateDrawable::RotateState::RotateState()
    :DrawableWrapperState(){
    mFromDegrees =.0;
    mToDegrees = 360.0;
    mPivotX = mPivotY = 0.5;
    mPivotXRel = mPivotYRel = true;
    mCurrentDegrees = 0;
}

RotateDrawable::RotateState::RotateState(const RotateState& orig)
    :DrawableWrapperState(orig){
    mFromDegrees= orig.mFromDegrees;
    mToDegrees  = orig.mToDegrees;
    mPivotX = orig.mPivotX;
    mPivotY = orig.mPivotY;
    mPivotXRel= orig.mPivotXRel;
    mPivotYRel= orig.mPivotYRel;
    mCurrentDegrees = orig.mCurrentDegrees;
}

RotateDrawable*RotateDrawable::RotateState::newDrawable(){
    return (RotateDrawable*)newDrawable(nullptr);
}

Drawable*RotateDrawable::RotateState::newDrawable(Resources* res){
    return new RotateDrawable(std::dynamic_pointer_cast<RotateState>(shared_from_this()), res);
}

//////////////////////////////////////////////////////////////////////////////////////////////
std::shared_ptr<DrawableWrapper::DrawableWrapperState> RotateDrawable::mutateConstantState(){
    mState = std::make_shared<RotateState>(*mState);
    return mState;
}

RotateDrawable::RotateDrawable(std::shared_ptr<RotateState>state,Resources*res):DrawableWrapper(state,res){
    mState = state;
}

RotateDrawable::RotateDrawable(Drawable*d)
    :RotateDrawable(std::make_shared<RotateState>(), nullptr){
    setDrawable(d);
}

bool RotateDrawable::onLevelChange(int level){
    DrawableWrapper::onLevelChange(level);
    const float value = level / (float) MAX_LEVEL;
    const float degrees = MathUtils::lerp(mState->mFromDegrees,mState->mToDegrees, value);
    mState->mCurrentDegrees = degrees;
    invalidateSelf();
    return true;
}

float RotateDrawable::getFromDegrees()const{
    return mState->mFromDegrees;
}

float RotateDrawable::getToDegrees()const{
    return mState->mToDegrees;
}

void RotateDrawable::setFromDegrees(float fromDegrees) {
    if (mState->mFromDegrees != fromDegrees) {
        mState->mFromDegrees = fromDegrees;
        invalidateSelf();
    }
}

void RotateDrawable::setToDegrees(float toDegrees) {
    if (mState->mToDegrees != toDegrees) {
        mState->mToDegrees = toDegrees;
        invalidateSelf();
    }
}

float RotateDrawable::getPivotX()const{
    return mState->mPivotX;
}

float RotateDrawable::getPivotY()const{
    return mState->mPivotY;
}

void RotateDrawable::setPivotX(float pivotX) {
    if (mState->mPivotX != pivotX) {
        mState->mPivotX = pivotX;
        invalidateSelf();
    }
}

void RotateDrawable::setPivotY(float pivotY) {
    if (mState->mPivotY != pivotY) {
        mState->mPivotY = pivotY;
        invalidateSelf();
    }
}

void RotateDrawable::setPivotXRelative(bool relative) {
    if (mState->mPivotXRel != relative) {
        mState->mPivotXRel = relative;
        invalidateSelf();
    }
}

bool RotateDrawable::isPivotYRelative()const{
    return mState->mPivotYRel;
}

void RotateDrawable::setPivotYRelative(bool relative){
    if(mState->mPivotYRel!=relative){
        mState->mPivotYRel=relative;
        invalidateSelf();
    }
}

std::shared_ptr<Drawable::ConstantState>RotateDrawable::getConstantState(){
    return mState;
}

void RotateDrawable::draw(Canvas& canvas) {
    Drawable*d = getDrawable();
    // AOSP pivots on the WRAPPED drawable's bounds (equal while bounds
    // propagate, wrong when the child's bounds are set independently).
    const Rect bounds = (d != nullptr) ? d->getBounds() : getBounds();
    const float px = bounds.left + (mState->mPivotXRel ? (bounds.width * mState->mPivotX) : mState->mPivotX);
    const float py = bounds.top  + (mState->mPivotYRel ? (bounds.height * mState->mPivotY) : mState->mPivotY);
    LOGV("%p bounds(%d,%d %d,%d) pivot=%f,%f pxy=%f,%f degrees=%f",this,bounds.left,bounds.top,bounds.width,bounds.height,
         mState->mPivotX, mState->mPivotY,px,py,mState->mCurrentDegrees);

    Matrix mtx=identity_matrix();
    mtx.translate(px,py);
    mtx.rotate(MathUtils::toRadians(mState->mCurrentDegrees));
    mtx.translate(-px,-py);

    if(d){
        canvas.save();
        canvas.transform(mtx);
        d->draw(canvas);
        canvas.restore();
    }
    LOGV("pos=%d,%d/%.f,%.f level=%d degress=%d",bounds.left,bounds.top,px,py,getLevel(),int(mState->mCurrentDegrees));
}

void RotateDrawable::inflate(Resources& r,XmlPullParser&parser,const AttributeSet&atts, const Resources::Theme* theme){
    auto ta = obtainAttributes(r, theme, atts, R::styleable::RotateDrawable);
    DrawableWrapper::inflate(r,parser,atts, theme);
    if (ta) updateStateFromTypedArray(*ta);
}

void RotateDrawable::applyTheme(const Resources::Theme& t){
    DrawableWrapper::applyTheme(t);
    auto state = mState;
    if (state == nullptr) {
        return;
    }
    if (!state->mThemeAttrs.empty()) {
        auto a = t.resolveAttributes(state->mThemeAttrs, R::styleable::RotateDrawable);
        if (a) updateStateFromTypedArray(*a);
        state->mThemeAttrs.clear();
    }
}

void RotateDrawable::updateStateFromTypedArray(const TypedArray& a){
    // Extract the theme attributes, if any.
    mState->mThemeAttrs = a.extractThemeAttrs();

    // AOSP fidelity: pivotX/pivotY are relative fractions when the raw value
    // is TYPE_FRACTION, absolute pixels when TYPE_FLOAT. Avoids the prior
    // "<=1.f" heuristic that misclassified small absolute pivots.
    if (a.hasValue(R::styleable::RotateDrawable_pivotX)) {
        const bool rel = (a.getType(R::styleable::RotateDrawable_pivotX) == TypedValue::TYPE_FRACTION);
        mState->mPivotXRel = rel;
        mState->mPivotX = rel ? a.getFraction(R::styleable::RotateDrawable_pivotX, 1, 1, mState->mPivotX)
                              : a.getFloat(R::styleable::RotateDrawable_pivotX, mState->mPivotX);
    }

    if (a.hasValue(R::styleable::RotateDrawable_pivotY)) {
        const bool rel = (a.getType(R::styleable::RotateDrawable_pivotY) == TypedValue::TYPE_FRACTION);
        mState->mPivotYRel = rel;
        mState->mPivotY = rel ? a.getFraction(R::styleable::RotateDrawable_pivotY, 1, 1, mState->mPivotY)
                              : a.getFloat(R::styleable::RotateDrawable_pivotY, mState->mPivotY);
    }

    mState->mFromDegrees = a.getFloat(R::styleable::RotateDrawable_fromDegrees, mState->mFromDegrees);
    mState->mToDegrees = a.getFloat(R::styleable::RotateDrawable_toDegrees, mState->mToDegrees);
    mState->mCurrentDegrees = mState->mFromDegrees;
}

// DrawableInflater class-name registry (see drawable.h).
REGISTER_DRAWABLE(RotateDrawable, "rotate")

}/*endof namespace*/

