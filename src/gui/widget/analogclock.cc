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
#include <core/context.h>
#include <widget/analogclock.h>
#include <content/intent.h>
#include <core/cdroidefs.h>   // CDROID_PUBLIC_API (framework_styleable.h is this TU's first cdroid header)
#include <widget/framework_styleable.h>
#include <systemclock.h>
#include <core/calendar.h>
#include <core/timezone.h>
#include <text/format/dateutils.h>
#include <cdlog.h>
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <ctime>
#include <iomanip>

namespace cdroid{
using namespace cdroid::internal;

DECLARE_WIDGET2(AnalogClock, "android.widget.AnalogClock");

// AOSP toZoneId (:886-897): ZoneId.of(id) — an id that doesn't resolve gives
// null and the clock follows the system zone. "GMT"/"GMT+8" custom ids
// resolve like ZoneId.of does; the empty string is our null (follow system).
static bool isValidZoneId(const std::string& id) {
    if (id.empty() || id == "GMT") {
        return true;
    }
    if (id.size() > 4 && (id.compare(0, 4, "GMT+") == 0 || id.compare(0, 4, "GMT-") == 0)) {
        return true;
    }
    const std::vector<std::string> ids = TimeZone::getAvailableIDs();
    return std::find(ids.begin(), ids.end(), id) != ids.end();
}

AnalogClock::AnalogClock(Context*ctx)
    :AnalogClock(ctx,nullptr){}

AnalogClock::AnalogClock(Context*ctx,const AttributeSet* attrs):AnalogClock(ctx,attrs,0){}

AnalogClock::AnalogClock(Context*ctx,const AttributeSet* pAttrs,int defStyleAttr)
  :View(ctx,pAttrs, defStyleAttr){
    initAnalog();
    // Phase 2: TypedArray (binary AXML typed resolution). ta=null → text XML fallback.
    auto ta = ctx->obtainStyledAttributes(pAttrs, R::styleable::AnalogClock, defStyleAttr);


    // AOSP :129-149 — dial drawable, then dialTint/dialTintMode resolved into
    // mDialTintInfo and applied when either half is set.
    setDialDrawable(ta->getDrawable(R::styleable::AnalogClock_dial));
    // AOSP :134-139
    cdroid::RefPtr<ColorStateList> dialTintList =
            ta->getColorStateList(R::styleable::AnalogClock_dialTint);
    if (dialTintList != nullptr) {
        mDialTintInfo->mTintList = dialTintList;
        mDialTintInfo->mHasTintList = true;
    }
    // AOSP :140-146 — Drawable.parseBlendMode(getInt(attr, -1), null): an
    // absent attr (or an unmapped enum) leaves the blend half untouched.
    const int dialTintMode = Drawable::parseBlendMode(
            ta->getInt(R::styleable::AnalogClock_dialTintMode, -1), -1);
    if (dialTintMode != -1) {
        mDialTintInfo->mTintBlendMode = dialTintMode;
        mDialTintInfo->mHasTintBlendMode = true;
    }
    // AOSP :147-149
    if (mDialTintInfo->mHasTintList || mDialTintInfo->mHasTintBlendMode) {
        mDial = apply(mDialTintInfo, mDial);
    }

    // AOSP :151-171 — hour hand + hand_hourTint/hand_hourTintMode.
    setHourHandDrawable(ta->getDrawable(R::styleable::AnalogClock_hand_hour));
    // AOSP :156-161
    cdroid::RefPtr<ColorStateList> hourHandTintList =
            ta->getColorStateList(R::styleable::AnalogClock_hand_hourTint);
    if (hourHandTintList != nullptr) {
        mHourHandTintInfo->mTintList = hourHandTintList;
        mHourHandTintInfo->mHasTintList = true;
    }
    // AOSP :162-168
    const int hourHandTintMode = Drawable::parseBlendMode(
            ta->getInt(R::styleable::AnalogClock_hand_hourTintMode, -1), -1);
    if (hourHandTintMode != -1) {
        mHourHandTintInfo->mTintBlendMode = hourHandTintMode;
        mHourHandTintInfo->mHasTintBlendMode = true;
    }
    // AOSP :169-171
    if (mHourHandTintInfo->mHasTintList || mHourHandTintInfo->mHasTintBlendMode) {
        mHourHand = apply(mHourHandTintInfo, mHourHand);
    }

    // AOSP :173-193 — minute hand + hand_minuteTint/hand_minuteTintMode.
    setMinuteHandDrawable(ta->getDrawable(R::styleable::AnalogClock_hand_minute));
    // AOSP :178-183
    cdroid::RefPtr<ColorStateList> minuteHandTintList =
            ta->getColorStateList(R::styleable::AnalogClock_hand_minuteTint);
    if (minuteHandTintList != nullptr) {
        mMinuteHandTintInfo->mTintList = minuteHandTintList;
        mMinuteHandTintInfo->mHasTintList = true;
    }
    // AOSP :184-190
    const int minuteHandTintMode = Drawable::parseBlendMode(
            ta->getInt(R::styleable::AnalogClock_hand_minuteTintMode, -1), -1);
    if (minuteHandTintMode != -1) {
        mMinuteHandTintInfo->mTintBlendMode = minuteHandTintMode;
        mMinuteHandTintInfo->mHasTintBlendMode = true;
    }
    // AOSP :191-193
    if (mMinuteHandTintInfo->mHasTintList || mMinuteHandTintInfo->mHasTintBlendMode) {
        mMinuteHand = apply(mMinuteHandTintInfo, mMinuteHand);
    }

    // AOSP :195-212 — second hand (optional) + hand_secondTint/hand_secondTintMode.
    setSecondHandDrawable(ta->getDrawable(R::styleable::AnalogClock_hand_second));
    // AOSP :197-202
    cdroid::RefPtr<ColorStateList> secondHandTintList =
            ta->getColorStateList(R::styleable::AnalogClock_hand_secondTint);
    if (secondHandTintList != nullptr) {
        mSecondHandTintInfo->mTintList = secondHandTintList;
        mSecondHandTintInfo->mHasTintList = true;
    }
    // AOSP :203-209
    const int secondHandTintMode = Drawable::parseBlendMode(
            ta->getInt(R::styleable::AnalogClock_hand_secondTintMode, -1), -1);
    if (secondHandTintMode != -1) {
        mSecondHandTintInfo->mTintBlendMode = secondHandTintMode;
        mSecondHandTintInfo->mHasTintBlendMode = true;
    }
    // AOSP :210-212
    if (mSecondHandTintInfo->mHasTintList || mSecondHandTintInfo->mHasTintBlendMode) {
        mSecondHand = apply(mSecondHandTintInfo, mSecondHand);
    }

    // AOSP :214-215: android:timeZone pins the clock before the first clock()
    // (an unparseable id resolves null — follow the system zone instead).
    mTimeZone = ta->getString(R::styleable::AnalogClock_timeZone);
    if (!isValidZoneId(mTimeZone)) {
        mTimeZone.clear();
    }
    createClock();

}

void AnalogClock::setTimeZone(const std::string& timeZone) {
    // AOSP :569-573 — mTimeZone = toZoneId(id); createClock(); onTimeChanged().
    // toZoneId yields null on a bad id (follow system), the empty string here.
    mTimeZone = isValidZoneId(timeZone) ? timeZone : std::string();
    createClock();
    onTimeChanged();
}

std::string AnalogClock::getTimeZone() const {
    // AOSP :547 — null zone reports as null; the empty string is our null.
    return mTimeZone;
}

// AOSP mIntentReceiver.onReceive (AnalogClock.java:790-800): zone change
// rebuilds the clock, then a tick redraws. CDROID's tick chain self-reposts,
// so the redraw is a direct onTimeChanged() (calling mTick() here would
// stack a second self-perpetuating chain).
void AnalogClock::IntentReceiver::onReceive(Context* /*context*/, Intent& intent) {
    if (intent.getAction() == Intent::ACTION_TIMEZONE_CHANGED) {
        mOwner->createClock();
    }
    // AOSP mTick.run() ends with onTimeChanged + invalidate (the immediate
    // redraw); our tick chain self-reposts, so only the redraw half runs.
    mOwner->onTimeChanged();
    mOwner->invalidate();
}

AnalogClock::~AnalogClock(){
    if (mReceiverAttached) {
        mClockEventDelegate->unregisterTimeChangeReceiver(&mIntentReceiver);
        mReceiverAttached = false;
    }
    delete mClockEventDelegate;
    delete mDial;
    delete mHourHand;
    delete mMinuteHand;
    delete mSecondHand;
    delete mDialTintInfo;
    delete mHourHandTintInfo;
    delete mMinuteHandTintInfo;
    delete mSecondHandTintInfo;
}

void AnalogClock::initAnalog(){
    mDial = mSecondHand = nullptr;
    mMinuteHand = mHourHand = nullptr;
    mHour = mMinutes = mSeconds = 0;
    mDialWidth = mDialHeight =0;
    mSecondsHandFps = 1;
    mVisible = false;
    mDialTintInfo = new TintInfo;
    mHourHandTintInfo = new TintInfo;
    mMinuteHandTintInfo = new TintInfo;
    mSecondHandTintInfo = new TintInfo;
    mTick = [this](){onTickProc();};
    mClockEventDelegate = new TextClock::ClockEventDelegate(getContext());
}

Drawable* AnalogClock::apply(TintInfo*ti,Drawable*drawable){
    if (drawable == nullptr) return nullptr;

    Drawable* newDrawable = drawable->mutate();

    if (ti->mHasTintList) {
        newDrawable->setTintList(ti->mTintList);
    }
    // AOSP :918-920 — the blend half. The port has no BlendMode class: the
    // stored int goes through Drawable::setTintBlendMode, which bridges via
    // BlendMode::toPorterDuffMode to the PorterDuff tint seam.
    if (ti->mHasTintBlendMode) {
        newDrawable->setTintBlendMode(ti->mTintBlendMode);
    }

    // All drawables should have the same state as the View itself.
    if (drawable->isStateful()) {
        newDrawable->setState(getDrawableState());
    }
    return newDrawable;
}

void AnalogClock::setDial(Icon* icon) {
    // AOSP setDial(Icon) (AnalogClock.java:225-235): load the payload, then
    // the shared install (sizing + tint re-apply).
    setDialDrawable(icon != nullptr ? icon->loadDrawable(getContext()) : nullptr);
}

void AnalogClock::setDialDrawable(Drawable* drawable) {
    delete mDial;
    mDial = drawable;
    if(mDial){
        mDialWidth  = mDial->getIntrinsicWidth();
        mDialHeight = mDial->getIntrinsicHeight();
        // AOSP :229-231 — re-apply the tint record when either half is set.
        if (mDialTintInfo->mHasTintList || mDialTintInfo->mHasTintBlendMode) {
           mDial = apply(mDialTintInfo,mDial);
        }
        mDial->setFilterBitmap(true);
    }
    mChanged = true;
    requestLayout();
}

void AnalogClock::setDialTintList(const cdroid::RefPtr<ColorStateList>& tint) {
    if(mDialTintInfo->mTintList!=tint){
        mDialTintInfo->mTintList = tint;
        mDialTintInfo->mHasTintList = (tint!=nullptr);
        mDial = apply(mDialTintInfo,mDial);
    }
}

const cdroid::RefPtr<ColorStateList> AnalogClock::getDialTintList()const {
    return mDialTintInfo->mTintList;
}

// AOSP setDialTintBlendMode (AnalogClock.java:281-286) — int face, -1 == null.
void AnalogClock::setDialTintBlendMode(int blendMode) {
    mDialTintInfo->mTintBlendMode = blendMode;
    mDialTintInfo->mHasTintBlendMode = true;

    mDial = apply(mDialTintInfo, mDial);
}

// AOSP getDialTintBlendMode (AnalogClock.java:295-297): the stored mode
// (starts null; the plain getter needs no has-flag guard).
int AnalogClock::getDialTintBlendMode()const {
    return mDialTintInfo->mTintBlendMode;
}

void AnalogClock::setHourHand(Icon* icon) {
    // AOSP setHourHand(Icon) (AnalogClock.java:301-310).
    setHourHandDrawable(icon != nullptr ? icon->loadDrawable(getContext()) : nullptr);
}

void AnalogClock::setHourHandDrawable(Drawable* drawable) {
    // HOST-OWNED, like every sibling setter here (setDial/setMinuteHand/
    // setSecondHand): AOSP leans on GC for the swapped-out drawable; the
    // port's convention frees it at swap (found by the AnalogClock CTS
    // batch, review-grade: a replaced hour hand definite-leaked).
    delete mHourHand;
    mHourHand = drawable;

    // AOSP :303-305 — re-apply the tint record when either half is set.
    if (mHourHandTintInfo->mHasTintList || mHourHandTintInfo->mHasTintBlendMode) {
        mHourHand = apply(mHourHandTintInfo,mHourHand);
    }

    if( (mDial==nullptr) && mHourHand){
        const int32_t dw = mHourHand->getIntrinsicWidth()*2;
        const int32_t dh = mHourHand->getIntrinsicHeight()*2;
        if( (dw>mDialWidth) || (dh>mDialHeight) ){
            mDialWidth = std::max(dw,dh);
            mDialHeight= mDialWidth;
        }
    }
    if(mHourHand)
        mHourHand->setFilterBitmap(true);
    mChanged = true;
    requestLayout();
}

void AnalogClock::setHourHandTintList(const cdroid::RefPtr<ColorStateList>& tint) {
    if(mHourHandTintInfo->mTintList!=tint){
        mHourHandTintInfo->mTintList = tint;
        mHourHandTintInfo->mHasTintList = (tint!=nullptr);
        mHourHand = apply(mHourHandTintInfo,mHourHand);
    }
}

const cdroid::RefPtr<ColorStateList> AnalogClock::getHourHandTintList()const{
    return mHourHandTintInfo->mTintList;
}

// AOSP setHourHandTintBlendMode (AnalogClock.java:357-362) — int face, -1 == null.
void AnalogClock::setHourHandTintBlendMode(int blendMode) {
    mHourHandTintInfo->mTintBlendMode = blendMode;
    mHourHandTintInfo->mHasTintBlendMode = true;

    mHourHand = apply(mHourHandTintInfo, mHourHand);
}

// AOSP getHourHandTintBlendMode (AnalogClock.java:372-374).
int AnalogClock::getHourHandTintBlendMode()const{
    return mHourHandTintInfo->mTintBlendMode;
}

void AnalogClock::setMinuteHand(Icon* icon) {
    // AOSP setMinuteHand(Icon) (AnalogClock.java:375-384).
    setMinuteHandDrawable(icon != nullptr ? icon->loadDrawable(getContext()) : nullptr);
}

void AnalogClock::setMinuteHandDrawable(Drawable* drawable) {
    delete mMinuteHand;
    mMinuteHand = drawable;

    // AOSP :380-382 — apply mMinuteHandTintInfo to mMinuteHand. AOSP-diff fix:
    // the old body applied mHourHandTintInfo/mHourHand (copy-paste from
    // setHourHand), so a minute-hand tint never reached the minute hand.
    if (mMinuteHandTintInfo->mHasTintList || mMinuteHandTintInfo->mHasTintBlendMode) {
        mMinuteHand = apply(mMinuteHandTintInfo,mMinuteHand);
    }

    if( (mDial==nullptr) && mMinuteHand){
        const int32_t dw = mMinuteHand->getIntrinsicWidth()*2;
        const int32_t dh = mMinuteHand->getIntrinsicHeight()*2;
        if( (dw>mDialWidth) || (dh>mDialHeight) ){
            mDialWidth = std::max(dw,dh);
            mDialHeight= mDialWidth;
        }
    }
    if(mMinuteHand)
        mMinuteHand->setFilterBitmap(true);
    mChanged = true;
    requestLayout();
}

void AnalogClock::setSecondHand(Icon* icon) {
    // AOSP setSecondHand(Icon) (AnalogClock.java:455-464).
    setSecondHandDrawable(icon != nullptr ? icon->loadDrawable(getContext()) : nullptr);
}

void AnalogClock::setSecondHandDrawable(Drawable* drawable) {
    delete mSecondHand;
    mSecondHand = drawable;

    // AOSP :460-462 — apply mSecondHandTintInfo to mSecondHand. AOSP-diff fix:
    // the old body applied mHourHandTintInfo/mHourHand (copy-paste from
    // setHourHand), so a second-hand tint never reached the second hand.
    if (mSecondHandTintInfo->mHasTintList || mSecondHandTintInfo->mHasTintBlendMode) {
        mSecondHand = apply(mSecondHandTintInfo,mSecondHand);
    }

    // Dial-less sizing fallback (CDROID addition, mirrors setHourHand/
    // setMinuteHand): guard on the drawable this block actually reads. The
    // old `&& mMinuteHand` guard null-derefed mSecondHand when a null second
    // hand replaced a real minute hand on a dial-less clock.
    if( (mDial==nullptr) && mSecondHand){
        const int32_t dw = mSecondHand->getIntrinsicWidth()*2;
        const int32_t dh = mSecondHand->getIntrinsicHeight()*2;
        if( (dw>mDialWidth) || (dh>mDialHeight) ){
            mDialWidth = std::max(dw,dh);
            mDialHeight= mDialWidth;
        }
    }
    if(mSecondHand)
        mSecondHand->setFilterBitmap(true);
    mChanged = true;
    invalidate();
}

void AnalogClock::setMinuteHandTintList(const cdroid::RefPtr<ColorStateList>& tint) {
    if(mMinuteHandTintInfo->mTintList!=tint){
        mMinuteHandTintInfo->mTintList = tint;
        mMinuteHandTintInfo->mHasTintList = (tint!=nullptr);
        mMinuteHand = apply(mMinuteHandTintInfo,mMinuteHand);
    }
}

const cdroid::RefPtr<ColorStateList> AnalogClock::getMinuteHandTintList()const{
    return mMinuteHandTintInfo->mTintList;
}

// AOSP setMinuteHandTintBlendMode (AnalogClock.java:434-439) — int face, -1 == null.
void AnalogClock::setMinuteHandTintBlendMode(int blendMode) {
    mMinuteHandTintInfo->mTintBlendMode = blendMode;
    mMinuteHandTintInfo->mHasTintBlendMode = true;

    mMinuteHand = apply(mMinuteHandTintInfo, mMinuteHand);
}

// AOSP getMinuteHandTintBlendMode (AnalogClock.java:449-451).
int AnalogClock::getMinuteHandTintBlendMode()const{
    return mMinuteHandTintInfo->mTintBlendMode;
}

void AnalogClock::setSecondHandTintList(const cdroid::RefPtr<ColorStateList>& tint) {
    if(mSecondHandTintInfo->mTintList!=tint){
        mSecondHandTintInfo->mTintList = tint;
        mSecondHandTintInfo->mHasTintList = (tint!=nullptr);
        mSecondHand = apply(mSecondHandTintInfo,mSecondHand);
    }
}

const cdroid::RefPtr<ColorStateList> AnalogClock::getSecondHandTintList()const{
    return mSecondHandTintInfo->mTintList;
}

// AOSP setSecondHandTintBlendMode (AnalogClock.java:517-522) — int face, -1 == null.
void AnalogClock::setSecondHandTintBlendMode(int blendMode) {
    mSecondHandTintInfo->mTintBlendMode = blendMode;
    mSecondHandTintInfo->mHasTintBlendMode = true;

    mSecondHand = apply(mSecondHandTintInfo, mSecondHand);
}

// AOSP getSecondHandTintBlendMode (AnalogClock.java:532-534).
int AnalogClock::getSecondHandTintBlendMode()const{
    return mSecondHandTintInfo->mTintBlendMode;
}

void AnalogClock::onVisibilityAggregated(bool isVisible) {
    View::onVisibilityAggregated(isVisible);

    if (isVisible) {
        onVisible();
    } else {
        onInvisible();
    }
}

void AnalogClock::onAttachedToWindow(){
    // AOSP onAttachedToWindow (AnalogClock.java:591-601): register the
    // time-change receiver, then (re)build the clock.
    if (!mReceiverAttached && mClockEventDelegate != nullptr) {
        mIntentReceiver.mOwner = this;
        mClockEventDelegate->registerTimeChangeReceiver(&mIntentReceiver, getHandler());
        mReceiverAttached = true;
    }
    onTickProc();
    onTimeChanged();
}


void AnalogClock::onDetachedFromWindow() {
    if (mReceiverAttached) {
        mClockEventDelegate->unregisterTimeChangeReceiver(&mIntentReceiver);
        mReceiverAttached = false;
    }
    View::onDetachedFromWindow();
    removeCallbacks(mTick);
    if(mHourHand)unscheduleDrawable(*mHourHand);
    if(mMinuteHand)unscheduleDrawable(*mMinuteHand);
    if(mSecondHand)unscheduleDrawable(*mSecondHand);
    if(mDial)unscheduleDrawable(*mDial);
}

void AnalogClock::onVisible() {
    if (!mVisible) {
        mVisible = true;
        onTickProc();
    }

}

void AnalogClock::onInvisible() {
    if (mVisible) {
        removeCallbacks(mTick);
        mVisible = false;
    }
}

void AnalogClock::onMeasure(int widthMeasureSpec, int heightMeasureSpec){
    const int widthMode  = MeasureSpec::getMode(widthMeasureSpec);
    const int widthSize  = MeasureSpec::getSize(widthMeasureSpec);
    const int heightMode = MeasureSpec::getMode(heightMeasureSpec);
    const int heightSize = MeasureSpec::getSize(heightMeasureSpec);

    float hScale = 1.0f;
    float vScale = 1.0f;

    if (widthMode != MeasureSpec::UNSPECIFIED && widthSize < mDialWidth) {
        hScale = (float) widthSize / (float) mDialWidth;
    }

    if (heightMode != MeasureSpec::UNSPECIFIED && heightSize < mDialHeight) {
        vScale = (float )heightSize / (float) mDialHeight;
    }

    const float scale = std::min(hScale, vScale);

    setMeasuredDimension(resolveSizeAndState((int) (mDialWidth * scale), widthMeasureSpec, 0),
            resolveSizeAndState((int) (mDialHeight * scale), heightMeasureSpec, 0));
}

void AnalogClock::onSizeChanged(int w, int h, int oldw, int oldh){
    View::onSizeChanged(w,h,oldw,oldh);
    mChanged = true;
}

void AnalogClock::onDraw(Canvas&canvas){
    View::onDraw(canvas);

    bool changed = mChanged;
    if (changed) {
        mChanged = false;
    }

    const int availableWidth = mRight - mLeft;
    const int availableHeight = mBottom - mTop;

    int x,y,w,h;
    bool scaled = false;
    x = availableWidth / 2;
    y = availableHeight / 2;
    if(mDial){
        w = mDial->getIntrinsicWidth();
        h = mDial->getIntrinsicHeight();

        LOGV("Dial.size=%dx%d  %p",w,h,mDial);
        if (availableWidth < w || availableHeight < h) {
            scaled = true;
            float scale = std::min((float) availableWidth / (float) w,
                              (float) availableHeight / (float) h);
            canvas.save();
            canvas.scale(scale, scale);
        }

        if (changed) {
            mDial->setBounds(x - (w / 2), y - (h / 2), w,h);
        }
        mDial->draw(canvas);
    }

    canvas.save();
    canvas.translate(x,y);
    canvas.rotate_degrees((mHour+mMinutes/60.f) / 12.0f * 360.0f);
    if (changed&&mHourHand) {
        w = mHourHand->getIntrinsicWidth();
        h = mHourHand->getIntrinsicHeight();
        mHourHand->setBounds( - (w / 2), - (h / 2), w,h);
        LOGV("HourHand.size=%dx%d  %p",w,h,mHourHand);
    }
    if(mHourHand) mHourHand->draw(canvas);
    canvas.restore();

    canvas.save();
    canvas.translate(x,y);
    canvas.rotate_degrees((mMinutes+mSeconds/60.f) / 60.0f * 360.0f);

    if (changed && mMinuteHand) {
        w = mMinuteHand->getIntrinsicWidth();
        h = mMinuteHand->getIntrinsicHeight();
        mMinuteHand->setBounds( - (w / 2), - (h / 2),w,h);
        LOGV("MinuteHand.size=%dx%d  %p",w,h,mMinuteHand);
    }
    if(mMinuteHand) mMinuteHand->draw(canvas);
    canvas.restore();

    if (mSecondHand  && mSecondsHandFps > 0) {
        canvas.save();
        canvas.translate(x,y);
        canvas.rotate_degrees(mSeconds / 60.0f * 360.0f);
        if (changed) {
            w = mSecondHand->getIntrinsicWidth();
            h = mSecondHand->getIntrinsicHeight();
            mSecondHand->setBounds( - (w / 2), - (h / 2),w,h);
        }
        mSecondHand->draw(canvas);
        canvas.restore();
    }

    if (scaled) {
        canvas.restore();
    }
}

void AnalogClock::onTickProc(){
    /* AOSP mTick (:805-865) reads LocalTime.now(mClock) — the clock's zone,
     * not the process zone. The old body read libc localtime, which painted
     * the wrong time for any clock pinned to a non-system zone; the shared
     * zone-aware onTimeChanged is the single time source now. */
    onTimeChanged();
    invalidate(true);
    postDelayed(mTick,500);
};

/* AOSP createClock (AnalogClock.java:543-551): mClock = system(zone ?: default).
 * The face is read through Calendar in onTimeChanged, so the zone resolves
 * per read — createClock collapses to the re-read below (and re-resolving a
 * pinned zone after a TIMEZONE_CHANGED broadcast is a no-op, as upstream). */
void AnalogClock::createClock() {
    onTimeChanged();
}

void AnalogClock::onTimeChanged() {
    Calendar mCalendar;//;setToNow();
    // The single time source: the pinned zone when set, the system default
    // otherwise (AOSP reads LocalTime.now(mClock) off createClock's zone).
    if (!mTimeZone.empty()) {
        mCalendar.setTimeZone(*TimeZone::getTimeZone(mTimeZone));
    }

    const float previousHour = mHour;
    const float previousMinutes = mMinutes;

    const int hour = mCalendar.get(Calendar::HOUR);//hour;
    const int minute = mCalendar.get(Calendar::MINUTE);//minute;
    const int second = mCalendar.get(Calendar::SECOND);//second;
    const int millis = mCalendar.get(Calendar::MILLISECOND);

    // AOSP :447-455 — round the fraction of the second so the seconds hand
    // always occupies the same n positions between two numbers (n = ticks
    // per second), advancing a consistent distance despite irregular
    // handler callbacks.
    const float rawSeconds = second + millis / 1000.0f;
    mSeconds = mSecondsHandFps <= 0 ? rawSeconds
            : std::round(rawSeconds * mSecondsHandFps) / (float) mSecondsHandFps;
    mMinutes = minute + mSeconds / 60.0f;
    mHour = hour + mMinutes / 60.0f;
    mChanged = true;

    // AOSP :458-461 — refresh the announced time only when the hour/minute
    // it names changed.
    if ((int) previousHour != (int) mHour || (int) previousMinutes != (int) mMinutes) {
        updateContentDescription(mCalendar.getTimeInMillis());
    }
}

void AnalogClock::updateContentDescription(int64_t timeMillis) {
    // AOSP :867-879 — the announced clock time, formatted through the
    // clock's own zone (formatDateRange's olsonId overload; empty = system).
    const int flags = DateUtils::FORMAT_SHOW_TIME | DateUtils::FORMAT_24HOUR;
    const std::string description = DateUtils::formatDateRange(
            getContext(), timeMillis, timeMillis, flags, mTimeZone);
    setContentDescription(description);
}
}
