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
#include <core/timezone.h>
#include <content/intent.h>
#include <content/intentfilter.h>
#include <widget/textclock.h>
#include <core/cdroidefs.h>   // CDROID_PUBLIC_API (framework_styleable.h is this TU's first cdroid header)
#include <widget/framework_styleable.h>
#include <core/systemclock.h>
#include <content/dateformat.h>
#include <text/textutils.h>
#include <climits>
#include <cstdio>
#include <ctime>

namespace cdroid{
using namespace cdroid::internal;

DECLARE_WIDGET2(TextClock, "android.widget.TextClock");

namespace {
// (The custom-GMT-id parser and the localtime tm_gmtoff probe are gone:
// cdroid::TimeZone now resolves both custom ids and Olson ids from the
// tzdata registry.)
} // namespace

TextClock::TextClock(Context*ctx)
    :TextClock(ctx,nullptr){}

TextClock::TextClock(Context* context,const AttributeSet* attrs):TextClock(context,attrs,0){}

TextClock::TextClock(Context* context,const AttributeSet* pAttrs,int defStyleAttr)
    :TextView(context, pAttrs, defStyleAttr){
    // AOSP reads the attributes first, then init() runs chooseFormat() on
    // them (init-then-read would clobber the locale defaults with empty
    // strings when the attributes are absent).
    // Phase 2: TypedArray (binary AXML typed resolution). ta=null → text XML fallback.
    auto ta = context->obtainStyledAttributes(pAttrs, R::styleable::TextClock, defStyleAttr);

    mFormat12 = ta->getString(R::styleable::TextClock_format12Hour);
    mFormat24 = ta->getString(R::styleable::TextClock_format24Hour);
    mTimeZone = ta->getString(R::styleable::TextClock_timeZone);

    init();
}

void TextClock::init() {
    mHasSeconds = false;
    mRegistered = false;
    mStopTicking= false;
    // AOSP TextClock.java:144: false until onVisibilityAggregated starts
    // the ticker for an attached-visible clock.
    mShouldRunTicker = false;
    mShowCurrentUserTime = false;
    if (mFormat12.empty()) {
        mFormat12 = getBestDateTimePattern("hm");
    }
    if (mFormat24.empty()) {
        mFormat24 = getBestDateTimePattern("Hm");
    }
    mClockEventDelegate = new ClockEventDelegate(getContext());
    mTicker = [this](){doTick();};
    createTime(mTimeZone);
    chooseFormat();
}

void TextClock::doTick() {
    removeCallbacks(mTicker);
    if (mStopTicking || !mShouldRunTicker) {
        return; // Test disabled the clock ticks
    }
    onTimeChanged();
    // AOSP aligns the next tick to the wall-clock second/minute boundary in
    // the clock's zone (ZonedDateTime.plusSeconds/plusMinutes); DST jumps
    // inside a boundary self-correct on the following tick.
    const int64_t now = mTime.getTimeInMillis();
    const TimeZone& zone = mTime.getTimeZone();
    const int64_t offset = zone.getOffset(now);
    int64_t nextTickMillis;
    if (mHasSeconds) {
        nextTickMillis = (now / 1000 + 1) * 1000;
    } else {
        const int64_t nextWallMinute = ((now + offset) / 60000 + 1) * 60000;
        nextTickMillis = nextWallMinute - offset;
    }
    int64_t millisUntilNextTick = nextTickMillis - now;
    if (millisUntilNextTick <= 0) {
        // This should never happen, but if it does, then tick again in a second.
        millisUntilNextTick = 1000;
    }
    postDelayed(mTicker, millisUntilNextTick);
}

void TextClock::createTime(const std::string& timeZone) {
    // AOSP: TimeZone.getDefault() when unset, else TimeZone.getTimeZone(id)
    // (unknown ids silently resolve to GMT, matching libcore).
    if (!timeZone.empty()) {
        mTime.setTimeZone(*TimeZone::getTimeZone(timeZone));
        return;
    }
    mTime.setTimeZone(*TimeZone::getDefault());
}

std::string TextClock::getFormat12Hour() const{
    return mFormat12;
}

void TextClock::setFormat12Hour(const std::string& format) {
    mFormat12 = format;
    chooseFormat();
    onTimeChanged();
}

void TextClock::setContentDescriptionFormat12Hour(const std::string& format) {
    mDescFormat12 = format;
    chooseFormat();
    onTimeChanged();
}

std::string TextClock::getFormat24Hour() const{
    return mFormat24;
}

void TextClock::setFormat24Hour(const std::string& format) {
    mFormat24 = format;
    chooseFormat();
    onTimeChanged();
}

void TextClock::setContentDescriptionFormat24Hour(const std::string& format) {
    mDescFormat24 = format;
    chooseFormat();
    onTimeChanged();
}

void TextClock::setShowCurrentUserTime(bool showCurrentUserTime) {
    mShowCurrentUserTime = showCurrentUserTime;
    chooseFormat();
    onTimeChanged();
    unregisterObserver();
    registerObserver();
}

void TextClock::setClockEventDelegate(ClockEventDelegate* delegate) {
    LOGI_IF(mRegistered, "replacing an already-registered clock event delegate");   // AOSP checkState(!mRegistered)
    // Owning setter: the clock deletes its delegate, so a replaced one is
    // freed here (the caller transfers ownership of the new delegate).
    delete mClockEventDelegate;
    mClockEventDelegate = delegate;
}

void TextClock::refreshTime() {
    onTimeChanged();
    invalidate();
}

bool TextClock::is24HourModeEnabled()const {
    if (mShowCurrentUserTime) {
        return DateFormat::is24HourFormat(getContext());//, ActivityManager.getCurrentUser()
    } else {
        return DateFormat::is24HourFormat(getContext());
    }
}

std::string TextClock::getTimeZone() const{
    return mTimeZone;
}

void TextClock::setTimeZone(const std::string& timeZone) {
    mTimeZone = timeZone;
    createTime(timeZone);
    onTimeChanged();
}

std::string TextClock::getFormat() const{
    return mFormat;
}

static std::string abc(const std::string& a, const std::string& b, const std::string& c) {
    return a.empty() ? (b.empty() ? c : b) : a;
}

void TextClock::chooseFormat() {
    const bool format24Requested = is24HourModeEnabled();

    if (format24Requested) {
        mFormat = abc(mFormat24, mFormat12, getBestDateTimePattern("Hm"));
        mDescFormat = abc(mDescFormat24, mDescFormat12, mFormat);
    } else {
        mFormat = abc(mFormat12, mFormat24, getBestDateTimePattern("hm"));
        mDescFormat = abc(mDescFormat12, mDescFormat24, mFormat);
    }

    const bool hadSeconds = mHasSeconds;
    mHasSeconds = DateFormat::hasSeconds(mFormat);

    if (mShouldRunTicker && (hadSeconds != mHasSeconds)) {
        mTicker();
    }
}

const std::string TextClock::getBestDateTimePattern(const std::string& skeleton) {
    // AOSP: DateTimePatternGenerator.getInstance(
    //       getContext().getResources().getConfiguration().getLocales().get(0))
    //       .getBestPattern(skeleton). CDROID approximates the DTPG over the
    //       i18n engine pools (DateFormat::getBestDateTimePattern); the
    //       locale is getDefault() until Resources carries a per-Context one.
    return DateFormat::getBestDateTimePattern(Locale::getDefault(), skeleton);
}

void TextClock::onAttachedToWindow() {
    TextView::onAttachedToWindow();

    if (!mRegistered) {
        mRegistered = true;
        //mClockEventDelegate->registerTimeChangeReceiver(mIntentReceiver, getHandler());
        registerObserver();
        createTime(mTimeZone);
    }
}

void TextClock::onVisibilityAggregated(bool isVisible) {
    TextView::onVisibilityAggregated(isVisible);

    if (!mShouldRunTicker && isVisible) {
        mShouldRunTicker = true;
        mTicker();
    } else if (mShouldRunTicker && !isVisible) {
        mShouldRunTicker = false;
        removeCallbacks(mTicker);
    }
}

void TextClock::onDetachedFromWindow() {
    TextView::onDetachedFromWindow();
    if (mRegistered) {
        //mClockEventDelegate->unregisterTimeChangeReceiver(mIntentReceiver);
        unregisterObserver();
        mRegistered = false;
    }
}

void TextClock::disableClockTick() {
    mStopTicking = true;
}

void TextClock::registerObserver() {
    // AOSP onAttachedToWindow (TextClock.java:592): the time-change
    // receiver registered on the view's handler (the UI thread). The
    // TIME_12_24 format observer half is not carried (no settings store).
    if (mRegistered && mClockEventDelegate != nullptr) {
        mIntentReceiver.mOwner = this;
        mClockEventDelegate->registerTimeChangeReceiver(&mIntentReceiver, getHandler());
    }
}

void TextClock::unregisterObserver() {
    if (mClockEventDelegate != nullptr) {
        mClockEventDelegate->unregisterTimeChangeReceiver(&mIntentReceiver);
    }
}

// AOSP mIntentReceiver.onReceive (TextClock.java:176-190), ported from the
// old #if 0 reference block (a nested class stands in for the anonymous one).
void TextClock::IntentReceiver::onReceive(Context* /*context*/, Intent& intent) {
    TextClock* clock = mOwner;   // set at attach-registration time
    if (clock->mStopTicking) {
        return; // Test disabled the clock ticks
    }
    const std::string action = intent.getAction();
    if (clock->mTimeZone.empty() && action == Intent::ACTION_TIMEZONE_CHANGED) {
        // A null-zone clock tracks the system default; the producer has
        // already moved TimeZone::setDefault (platform parity).
        clock->createTime(intent.getStringExtra(Intent::EXTRA_TIMEZONE));
    } else if (!clock->mShouldRunTicker && action == Intent::ACTION_TIME_CHANGED) {
        return;
    }
    clock->onTimeChanged();
}

TextClock::~TextClock() {
    // onDetachedFromWindow normally unregisters; this covers clocks that
    // never detached cleanly (the belt to its suspenders). Even without a
    // delegate the receiver must leave the process registry.
    if (mRegistered) {
        if (mClockEventDelegate != nullptr) {
            mClockEventDelegate->unregisterTimeChangeReceiver(&mIntentReceiver);
        } else {
            getContext()->unregisterReceiver(&mIntentReceiver);
        }
    }
    delete mClockEventDelegate;
}

// ClockEventDelegate (AOSP TextClock.java:684-732): registerReceiver with
// the two time actions on the registering clock's handler.
TextClock::ClockEventDelegate::ClockEventDelegate(Context* context)
    : mContext(context) {
}

void TextClock::ClockEventDelegate::registerTimeChangeReceiver(
        BroadcastReceiver* receiver, Handler* handler) {
    IntentFilter filter;
    filter.addAction(Intent::ACTION_TIME_CHANGED);
    filter.addAction(Intent::ACTION_TIMEZONE_CHANGED);
    mContext->registerReceiver(receiver, filter, handler);
}

void TextClock::ClockEventDelegate::unregisterTimeChangeReceiver(
        BroadcastReceiver* receiver) {
    mContext->unregisterReceiver(receiver);
}

void TextClock::onTimeChanged() {
    // AOSP: DateFormat.format(mFormat, mTime) — the formatter adopts the
    // calendar's zone (set by createTime for the attr/local zone). The static
    // helper builds a fresh SimpleDateFormat per call; this runs twice per
    // tick, so the formatters are cached on (pattern, default locale) and
    // only their time zone is (cheaply) re-adopted per tick.
    mTime.setTimeInMillis(SystemClock::currentTimeMillis());
    const Locale& locale = Locale::getDefault();
    // Compute the locale-change bit BEFORE either branch: the first rebuild
    // assigns mFormatterLocale, which would silently disarm the desc branch's
    // own locale comparison (caught in review — desc never rebuilt on a
    // locale change with an unchanged pattern).
    const bool localeChanged = !(mFormatterLocale == locale);
    if (!mFormatter || mFormatterKey != mFormat || localeChanged) {
        mFormatter.reset(new SimpleDateFormat(mFormat, locale));
        mFormatterKey = mFormat;
        mFormatterLocale = locale;
    }
    if (!mDescFormatter || mDescFormatterKey != mDescFormat || localeChanged) {
        mDescFormatter.reset(new SimpleDateFormat(mDescFormat, locale));
        mDescFormatterKey = mDescFormat;
    }
    mFormatter->setTimeZone(mTime.getTimeZone());
    mDescFormatter->setTimeZone(mTime.getTimeZone());
    // u16: pool-native — the single conversion lives inside i18n now, so
    // setText adopts the tick text without re-transcoding the utf8 return.
    setText(mFormatter->formatU16(mTime.getTimeInMillis()));
    setContentDescription(mDescFormatter->format(mTime.getTimeInMillis()));
}

/*void TextClock::encodeProperties(ViewHierarchyEncoder stream) {
    TextView::encodeProperties(stream);

    std::string s = getFormat12Hour();
    stream.addProperty("format12Hour", s == null ? null : s.toString());

    s = getFormat24Hour();
    stream.addProperty("format24Hour", s == null ? null : s.toString());
    stream.addProperty("format", mFormat == null ? null : mFormat.toString());
    stream.addProperty("hasSeconds", mHasSeconds);
}

public static class ClockEventDelegate {
    private final Context mContext;
    public ClockEventDelegate(Context context) {
        mContext = context;
    }

    public void registerTimeChangeReceiver(BroadcastReceiver receiver, Handler handler) {
        final IntentFilter filter = new IntentFilter();

        filter.addAction(Intent.ACTION_TIME_CHANGED);
        filter.addAction(Intent.ACTION_TIMEZONE_CHANGED);

        mContext.registerReceiverAsUser(receiver, myUserHandle(), filter, null, handler);
    }

    public void unregisterTimeChangeReceiver(BroadcastReceiver receiver) {
        mContext.unregisterReceiver(receiver);
    }

    public void registerFormatChangeObserver(ContentObserver observer, int userHandle) {
        Uri uri = Settings.System.getUriFor(Settings.System.TIME_12_24);
        mContext.getContentResolver().registerContentObserver(uri, true, observer, userHandle);
    }

    public void unregisterFormatChangeObserver(ContentObserver observer) {
        mContext.getContentResolver().unregisterContentObserver(observer);
    }
};*/
}/*endof namespace*/
