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
#include <core/context.h>
#include <widget/analogclock.h>
#include <core/intent.h>
#include <widget/framework_styleable.h>
#include <systemclock.h>
#include <core/calendar.h>
#include <cdlog.h>
#include<iomanip>
#include <ctime>
#include <iomanip>

namespace cdroid{
using namespace cdroid::internal;

DECLARE_WIDGET2(AnalogClock, "android.widget.AnalogClock");

AnalogClock::AnalogClock(Context*ctx)
    :AnalogClock(ctx,nullptr){}

AnalogClock::AnalogClock(Context*ctx,const AttributeSet* attrs):AnalogClock(ctx,attrs,0){}

AnalogClock::AnalogClock(Context*ctx,const AttributeSet* pAttrs,int defStyleAttr)
  :View(ctx,pAttrs, defStyleAttr){
    initAnalog();
    // Phase 2: TypedArray (binary AXML typed resolution). ta=null → text XML fallback.
    auto ta = ctx->obtainStyledAttributes(pAttrs, R::styleable::AnalogClock, defStyleAttr);
    

setDial (ta->getDrawable(R::styleable::AnalogClock_dial));
setHourHand( ta->getDrawable(R::styleable::AnalogClock_hand_hour));
setMinuteHand( ta->getDrawable(R::styleable::AnalogClock_hand_minute));
setSecondHand( ta->getDrawable(R::styleable::AnalogClock_hand_second));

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
    /*if (ti->mHasTintBlendMode) {
        newDrawable->setTintBlendMode(ti->mTintBlendMode);
    }*/

    // All drawables should have the same state as the View itself.
    if (drawable->isStateful()) {
        newDrawable->setState(getDrawableState());
    }
    return newDrawable;
}

void AnalogClock::setDial(Icon icon) {
    delete mDial;
    mDial = icon;//.loadDrawable(getContext());
    if(mDial){
        mDialWidth  = mDial->getIntrinsicWidth();
        mDialHeight = mDial->getIntrinsicHeight();
        if (mDialTintInfo->mHasTintList /*|| mDialTintInfo->mHasTintBlendMode*/) {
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

void AnalogClock::setHourHand(Icon icon) {
    mHourHand = icon;//.loadDrawable(getContext());

    if (mHourHandTintInfo->mHasTintList/* || mHourHandTintInfo->mHasTintBlendMode*/) {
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

void AnalogClock::setMinuteHand(Icon icon) {
    delete mMinuteHand;
    mMinuteHand = icon;//.loadDrawable(getContext());

    if (mHourHandTintInfo->mHasTintList /*|| mHourHandTintInfo.mHasTintBlendMode*/) {
        mHourHand = apply(mHourHandTintInfo,mHourHand);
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

void AnalogClock::setSecondHand(Icon icon) {
    delete mSecondHand;
    mSecondHand = icon;//.loadDrawable(getContext());

    if (mHourHandTintInfo->mHasTintList /*|| mHourHandTintInfo.mHasTintBlendMode*/) {
        mHourHand = apply(mHourHandTintInfo,mHourHand);
    }

    if( (mDial==nullptr) && mMinuteHand){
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
    std::time_t t = std::time(NULL);
    struct std::tm when= *std::localtime(&t);
    std::get_time(&when,"%R");
    mHour    = (float)when.tm_hour;
    mMinutes = (float)when.tm_min;
    mSeconds = (float)when.tm_sec;
    mChanged = true;
    invalidate(true);
    postDelayed(mTick,500);
};

/* AOSP createClock (AnalogClock.java: rebuilds the calendar under the
 * clock's zone). CDROID reads the clock face straight from libc localtime
 * each render, so after the producer moved TZ/default there is nothing
 * persistent to rebuild — the redraw below picks the new zone up. */
void AnalogClock::createClock() {
    onTimeChanged();
}

void AnalogClock::onTimeChanged() {
    Calendar mCalendar;//;setToNow();

    const int hour = mCalendar.get(Calendar::HOUR);//hour;
    const int minute = mCalendar.get(Calendar::MINUTE);//minute;
    const int second = mCalendar.get(Calendar::SECOND);//second;

    mMinutes = minute + second / 60.0f;
    mHour = hour + mMinutes / 60.0f;
    mChanged = true;

    onTimeChanged(mCalendar.getTime());//toEpochMilli());
}

void AnalogClock::onTimeChanged(/*LocalTime localTime,*/int64_t nowMillis){
    float previousHour = mHour;
    float previousMinutes = mMinutes;
#if 0
    float rawSeconds = localTime.getSecond() + localTime.getNano() / 1_000_000_000f;
    // We round the fraction of the second so that the seconds hand always occupies the same
    // n positions between two given numbers, where n is the number of ticks per second. This
    // ensures the second hand advances by a consistent distance despite our handler callbacks
    // occurring at inconsistent frequencies.
    mSeconds = mSecondsHandFps <= 0 ? rawSeconds
                    : std::round(rawSeconds * mSecondsHandFps) / (float) mSecondsHandFps;
    mMinutes = /*localTime.getMinute() +*/ mSeconds / 60.0f;
    mHour = localTime.getHour() + mMinutes / 60.0f;
    mChanged = true;

    // Update the content description only if the announced hours and minutes have changed.
    if ((int) previousHour != (int) mHour || (int) previousMinutes != (int) mMinutes) {
        updateContentDescription(nowMillis);
    }
#endif
}
}
