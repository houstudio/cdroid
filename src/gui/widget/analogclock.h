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
#ifndef __ANALOG_CLOCK_H__
#define __ANALOG_CLOCK_H__
#include <widget/imageview.h>
#include <widget/textclock.h>
#include <core/broadcastreceiver.h>
namespace cdroid{
typedef Drawable* Icon;
class AnalogClock:public View{
private:
    int mSecondsHandFps;
    Drawable* mHourHand;
    Drawable* mMinuteHand;
    Drawable* mSecondHand;
    Drawable* mDial;

    TintInfo* mHourHandTintInfo;
    TintInfo* mMinuteHandTintInfo;
    TintInfo* mSecondHandTintInfo;
    TintInfo* mDialTintInfo;

    int mDialWidth;
    int mDialHeight;
    bool mVisible;

    float mSeconds;
    float mMinutes;
    float mHour;
    bool mChanged;
    /* AOSP mTimeZone (AnalogClock.java:77, ZoneId; null = follow the system).
     * C++: empty string is the null spelling; a non-empty zone pins the
     * clock and system TIMEZONE_CHANGED broadcasts only re-resolve it. */
    std::string mTimeZone;
    Runnable mTick;
    // AOSP AnalogClock.java:790-800 receiver + delegate state over
    // Context.registerReceiver (see TextClock::ClockEventDelegate).
    class IntentReceiver : public BroadcastReceiver {
    public:
        void onReceive(Context* context, Intent& intent) override;
        AnalogClock* mOwner = nullptr;
    };
    bool mReceiverAttached = false;
    TextClock::ClockEventDelegate* mClockEventDelegate = nullptr;
    IntentReceiver mIntentReceiver;
private:
    void initAnalog();
    void onVisible();
    void onInvisible();
    Drawable* apply(TintInfo*,Drawable*);
    void onTickProc();
    void createClock();
    void onTimeChanged();
    void onTimeChanged(/*LocalTime localTime,*/int64_t nowMillis);
protected:
    void onAttachedToWindow()override;
    void onDetachedFromWindow()override;
    void onMeasure(int widthMeasureSpec, int heightMeasureSpec)override;
    void onSizeChanged(int w, int h, int oldw, int oldh)override;
    void onDraw(Canvas&canvas)override;
public:
    AnalogClock(Context*ctx);   // AOSP AnalogClock(Context)
    AnalogClock(Context*ctx,const AttributeSet* attrs);
    AnalogClock(Context*ctx,const AttributeSet* attrs,int defStyleAttr);
    ~AnalogClock();
    void setDial(Icon icon);
    void setDialTintList(const cdroid::RefPtr<ColorStateList>&);
    const cdroid::RefPtr<ColorStateList>getDialTintList()const;

    void setHourHand(Icon icon);
    void setHourHandTintList(const cdroid::RefPtr<ColorStateList>&);
    const cdroid::RefPtr<ColorStateList> getHourHandTintList()const;

    void setMinuteHand(Icon icon);
    void setMinuteHandTintList(const cdroid::RefPtr<ColorStateList>&);
    const cdroid::RefPtr<ColorStateList> getMinuteHandTintList()const;

    void setSecondHand(Icon icon);
    /** AOSP setTimeZone(String) (AnalogClock.java:569): pins this clock to
     *  the zone; an empty id follows the system zone. */
    void setTimeZone(const std::string& timeZone);
    /** AOSP getTimeZone() (AnalogClock.java:547): the pinned zone id, or
     *  empty when following the system zone. */
    std::string getTimeZone() const;
    void setSecondHandTintList(const cdroid::RefPtr<ColorStateList>&);
    const cdroid::RefPtr<ColorStateList> getSecondHandTintList()const;

    void onVisibilityAggregated(bool isVisible)override;
}; 

}/*endof namespace*/
#endif
