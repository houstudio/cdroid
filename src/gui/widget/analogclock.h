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
#include <core/cdroidefs.h>
#include <widget/imageview.h>
#include <widget/textclock.h>
#include <core/broadcastreceiver.h>
#include <drawable/icon.h>
namespace cdroid{
class CDROID_PUBLIC_API AnalogClock:public View{
private:
    int mSecondsHandFps;
    Drawable* mHourHand;
    Drawable* mMinuteHand;
    Drawable* mSecondHand;
    Drawable* mDial;

    /* AOSP private final class TintInfo (AnalogClock.java:899-929) — the
     * clock's own per-part tint record, NOT View's background TintInfo.
     * C++: nested class. No BlendMode class in the port, so mTintBlendMode is
     * the int face (BlendMode::Mode values from core/porterduff.h; -1 == null). */
    class TintInfo{
    public:
        bool mHasTintList = false;                  // AOSP :900
        cdroid::RefPtr<ColorStateList> mTintList;   // AOSP :901
        bool mHasTintBlendMode = false;             // AOSP :902
        int mTintBlendMode = -1;                    // AOSP :903 (null == -1)
    };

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
    void updateContentDescription(int64_t timeMillis);
protected:
    void onAttachedToWindow()override;
    void onDetachedFromWindow()override;
    void onMeasure(int widthMeasureSpec, int heightMeasureSpec)override;
    void onSizeChanged(int w, int h, int oldw, int oldh)override;
    void onDraw(Canvas&canvas)override;
    /* Direct-drawable installs: the AOSP ctor assigns the attr drawables
     * straight to the fields (AnalogClock.java:129/152/174/196) — only the
     * public setters go through the Icon payload. */
    void setDialDrawable(Drawable* drawable);
    void setHourHandDrawable(Drawable* drawable);
    void setMinuteHandDrawable(Drawable* drawable);
    void setSecondHandDrawable(Drawable* drawable);
public:
    AnalogClock(Context*ctx);   // AOSP AnalogClock(Context)
    AnalogClock(Context*ctx,const AttributeSet* attrs);
    AnalogClock(Context*ctx,const AttributeSet* attrs,int defStyleAttr);
    ~AnalogClock();
    void setDial(Icon* icon);
    void setDialTintList(const cdroid::RefPtr<ColorStateList>&);
    const cdroid::RefPtr<ColorStateList>getDialTintList()const;
    /* android-36 set/getDialTintBlendMode (AnalogClock.java:281-297): int face
     * (BlendMode::Mode value; -1 == null), bridged through
     * Drawable::setTintBlendMode (BlendMode::toPorterDuffMode). */
    void setDialTintBlendMode(int blendMode);
    int getDialTintBlendMode()const;

    void setHourHand(Icon* icon);
    void setHourHandTintList(const cdroid::RefPtr<ColorStateList>&);
    const cdroid::RefPtr<ColorStateList> getHourHandTintList()const;
    /* android-36 set/getHourHandTintBlendMode (AnalogClock.java:357-374). */
    void setHourHandTintBlendMode(int blendMode);
    int getHourHandTintBlendMode()const;

    void setMinuteHand(Icon* icon);
    void setMinuteHandTintList(const cdroid::RefPtr<ColorStateList>&);
    const cdroid::RefPtr<ColorStateList> getMinuteHandTintList()const;
    /* android-36 set/getMinuteHandTintBlendMode (AnalogClock.java:434-451). */
    void setMinuteHandTintBlendMode(int blendMode);
    int getMinuteHandTintBlendMode()const;

    void setSecondHand(Icon* icon);
    /** AOSP setTimeZone(String) (AnalogClock.java:569): pins this clock to
     *  the zone; an empty id follows the system zone. */
    void setTimeZone(const std::string& timeZone);
    /** AOSP getTimeZone() (AnalogClock.java:547): the pinned zone id, or
     *  empty when following the system zone. */
    std::string getTimeZone() const;
    void setSecondHandTintList(const cdroid::RefPtr<ColorStateList>&);
    const cdroid::RefPtr<ColorStateList> getSecondHandTintList()const;
    /* android-36 set/getSecondHandTintBlendMode (AnalogClock.java:517-534). */
    void setSecondHandTintBlendMode(int blendMode);
    int getSecondHandTintBlendMode()const;

    void onVisibilityAggregated(bool isVisible)override;
}; 

}/*endof namespace*/
#endif
