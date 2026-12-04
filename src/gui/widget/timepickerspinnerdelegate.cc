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
#include <content/dateformat.h>
#include <widget/timepickerspinnerdelegate.h>
#include <text/format/dateutils.h>
#include <core/cdroidefs.h>   // CDROID_PUBLIC_API (framework_styleable.h is this TU's first cdroid header)
#include <widget/framework_styleable.h>
#include <content/typedarray.h>
#include <widget/numberpicker.h>
#include <widget/button.h>
#include <widget/edittext.h>
#include <widget/textview.h>
#include <view/viewgroup.h>
#include <view/layoutinflater.h>
#include <widget/timepicker.h>

namespace cdroid{
using namespace cdroid::internal;

TimePickerSpinnerDelegate::TimePickerSpinnerDelegate(TimePicker* delegator, Context* context,
        const AttributeSet* attrs, int defStyleAttr, int defStyleRes)
    :AbstractTimePickerDelegate(delegator, context) {

    auto a = mContext->obtainStyledAttributes(attrs, R::styleable::TimePicker, defStyleAttr, defStyleRes);
    const int layoutResourceId = a->getResourceId(R::styleable::TimePicker_legacyLayout, 0);
    const int layoutRes = layoutResourceId ? layoutResourceId
            : R::layout::time_picker_legacy;

    LayoutInflater* inflater = LayoutInflater::from(mContext);
    View* view = inflater->inflate(layoutRes, mDelegator, true);
    view->setSaveFromParentEnabled(false);

    // hour
    mHourSpinner = (NumberPicker*) delegator->findViewById(R::id::hour);
    mHourSpinner->setOnValueChangedListener([this](NumberPicker& spinner, int oldVal, int newVal) {
        updateInputState();
        if (!is24Hour()) {
            if ((oldVal == HOURS_IN_HALF_DAY - 1 && newVal == HOURS_IN_HALF_DAY) ||
                    (oldVal == HOURS_IN_HALF_DAY && newVal == HOURS_IN_HALF_DAY - 1)) {
                mIsAm = !mIsAm;
                updateAmPmControl();
            }
        }
        onTimeChanged();
    });
    mHourSpinnerInput = (EditText*)mHourSpinner->findViewById(R::id::numberpicker_input);
    // DEFERRED: mHourSpinnerInput->setImeOptions(EditorInfo::IME_ACTION_NEXT);

    // divider (only for the new widget style)
    mDivider = (TextView*)mDelegator->findViewById(R::id::divider);
    if (mDivider != nullptr) {
        setDividerText();
    }

    // minute
    mMinuteSpinner = (NumberPicker*) mDelegator->findViewById(R::id::minute);
    mMinuteSpinner->setMinValue(0);
    mMinuteSpinner->setMaxValue(59);
    mMinuteSpinner->setOnLongPressUpdateInterval(100);
    mMinuteSpinner->setFormatter(NumberPicker::getTwoDigitFormatter());
    mMinuteSpinner->setOnValueChangedListener([this](NumberPicker& spinner, int oldVal, int newVal) {
        updateInputState();
        int minValue = mMinuteSpinner->getMinValue();
        int maxValue = mMinuteSpinner->getMaxValue();
        if (oldVal == maxValue && newVal == minValue) {
            int newHour = mHourSpinner->getValue() + 1;
            if (!is24Hour() && newHour == HOURS_IN_HALF_DAY) {
                mIsAm = !mIsAm;
                updateAmPmControl();
            }
            mHourSpinner->setValue(newHour);
        } else if (oldVal == minValue && newVal == maxValue) {
            int newHour = mHourSpinner->getValue() - 1;
            if (!is24Hour() && newHour == HOURS_IN_HALF_DAY - 1) {
                mIsAm = !mIsAm;
                updateAmPmControl();
            }
            mHourSpinner->setValue(newHour);
        }
        onTimeChanged();
    });
    mMinuteSpinnerInput = (EditText*)mMinuteSpinner->findViewById(R::id::numberpicker_input);
    // DEFERRED: mMinuteSpinnerInput->setImeOptions(EditorInfo::IME_ACTION_NEXT);

    // Get the am/pm strings and use them in the spinner.
    mAmPmStrings = TimePicker::getAmPmStrings(context);

    // am/pm
    View* amPmView = mDelegator->findViewById(R::id::amPm);
    if (dynamic_cast<Button*>(amPmView)) {
        mAmPmSpinner = nullptr;
        mAmPmSpinnerInput = nullptr;
        mAmPmButton = (Button*) amPmView;
        mAmPmButton->setOnClickListener([this](View& button) {
            button.requestFocus();
            mIsAm = !mIsAm;
            updateAmPmControl();
            onTimeChanged();
        });
    } else {
        mAmPmButton = nullptr;
        mAmPmSpinner = (NumberPicker*) amPmView;
        mAmPmSpinner->setMinValue(0);
        mAmPmSpinner->setMaxValue(1);
        mAmPmSpinner->setDisplayedValues(mAmPmStrings);
        mAmPmSpinner->setOnValueChangedListener([this](NumberPicker& picker, int /*oldVal*/, int /*newVal*/) {
            updateInputState();
            picker.requestFocus();
            mIsAm = !mIsAm;
            updateAmPmControl();
            onTimeChanged();
        });
        mAmPmSpinnerInput = (EditText*)mAmPmSpinner->findViewById(R::id::numberpicker_input);
        // DEFERRED: mAmPmSpinnerInput->setImeOptions(EditorInfo::IME_ACTION_DONE);
    }

    // AOSP :179-194 — locales whose 12-hour pattern leads with "a" (zh
    // "ah:mm") move the am/pm control to the beginning of the row, swapping
    // asymmetric start/end margins (Old Standard Theme vs Holo).
    if (isAmPmAtStart()) {
        ViewGroup* amPmParent = (ViewGroup*) mDelegator->findViewById(R::id::timePickerLayout);
        if (amPmParent != nullptr) {
            amPmParent->removeView(amPmView);
            amPmParent->addView(amPmView, 0);
            MarginLayoutParams* lp = (MarginLayoutParams*) amPmView->getLayoutParams();
            const int startMargin = lp->getMarginStart();
            const int endMargin = lp->getMarginEnd();
            if (startMargin != endMargin) {
                lp->setMarginStart(endMargin);
                lp->setMarginEnd(startMargin);
            }
        }
    }

    getHourFormatData();

    // update controls to initial state
    updateHourControl();
    updateMinuteControl();
    updateAmPmControl();

    // set to current time (mTempCalendar is default-constructed to now)
    // Calendar.getInstance(mLocale) carries the local time zone (CDROID's
    // calendar libc is single-Gregorian, so the locale itself is a no-op
    // selector — see Calendar::getInstance(const Locale&)).
    mTempCalendar = *Calendar::getInstance(mLocale);
    setHour(mTempCalendar.get(Calendar::HOUR_OF_DAY));
    setMinute(mTempCalendar.get(Calendar::MINUTE));

    if (!isEnabled()) {
        setEnabled(false);
    }

    // DEFERRED: accessibility content descriptions.
    setContentDescriptions();
}

bool TimePickerSpinnerDelegate::validateInput() {
    return true;
}

void TimePickerSpinnerDelegate::getHourFormatData() {
    const std::string bestDateTimePattern = DateFormat::getBestDateTimePattern(
            mLocale, mIs24HourView ? "Hm" : "hm");
    const size_t lengthPattern = bestDateTimePattern.length();
    mHourWithTwoDigit = false;
    // Check if the returned pattern is single or double 'H', 'h', 'K', 'k' —
    // we also save the hour format that we found (AOSP).
    for (size_t i = 0; i < lengthPattern; i++) {
        const char c = bestDateTimePattern[i];
        if (c == 'H' || c == 'h' || c == 'K' || c == 'k') {
            mHourFormat = c;
            if (i + 1 < lengthPattern && c == bestDateTimePattern[i + 1]) {
                mHourWithTwoDigit = true;
            }
            break;
        }
    }
}

bool TimePickerSpinnerDelegate::isAmPmAtStart() {
    const std::string bestDateTimePattern = DateFormat::getBestDateTimePattern(
            mLocale, "hm" /* skeleton */);
    return !bestDateTimePattern.empty() && bestDateTimePattern[0] == 'a';
}

void TimePickerSpinnerDelegate::setDividerText() {
    const std::string bestDateTimePattern = DateFormat::getBestDateTimePattern(
            mLocale, mIs24HourView ? "Hm" : "hm");
    std::string separatorText = ":";
    size_t hourIndex = bestDateTimePattern.rfind('H');
    if (hourIndex == std::string::npos) {
        hourIndex = bestDateTimePattern.rfind('h');
    }
    if (hourIndex != std::string::npos) {
        const size_t minuteIndex = bestDateTimePattern.find('m', hourIndex + 1);
        if (minuteIndex == std::string::npos) {
            separatorText = std::string(1, bestDateTimePattern[hourIndex + 1]);
        } else {
            separatorText = bestDateTimePattern.substr(hourIndex + 1, minuteIndex - hourIndex - 1);
        }
    }
    if (mDivider != nullptr) {
        mDivider->setText(separatorText);
    }
}

void TimePickerSpinnerDelegate::setDate(int hour, int minute) {
    setCurrentHour(hour, false);
    setCurrentMinute(minute, false);
    onTimeChanged();
}

void TimePickerSpinnerDelegate::setHour(int hour) {
    setCurrentHour(hour, true);
}

void TimePickerSpinnerDelegate::setCurrentHour(int currentHour, bool notifyTimeChanged) {
    if (currentHour == getHour()) {
        return;
    }
    if (!is24Hour()) {
        // convert [0,23] ordinal to wall clock display
        if (currentHour >= HOURS_IN_HALF_DAY) {
            mIsAm = false;
            if (currentHour > HOURS_IN_HALF_DAY) {
                currentHour = currentHour - HOURS_IN_HALF_DAY;
            }
        } else {
            mIsAm = true;
            if (currentHour == 0) {
                currentHour = HOURS_IN_HALF_DAY;
            }
        }
        updateAmPmControl();
    }
    mHourSpinner->setValue(currentHour);
    if (notifyTimeChanged) {
        onTimeChanged();
    }
}

int TimePickerSpinnerDelegate::getHour() {
    int currentHour = mHourSpinner->getValue();
    if (is24Hour()) {
        return currentHour;
    } else if (mIsAm) {
        return currentHour % HOURS_IN_HALF_DAY;
    } else {
        return (currentHour % HOURS_IN_HALF_DAY) + HOURS_IN_HALF_DAY;
    }
}

void TimePickerSpinnerDelegate::setMinute(int minute) {
    setCurrentMinute(minute, true);
}

void TimePickerSpinnerDelegate::setCurrentMinute(int minute, bool notifyTimeChanged) {
    if (minute == getMinute()) {
        return;
    }
    mMinuteSpinner->setValue(minute);
    if (notifyTimeChanged) {
        onTimeChanged();
    }
}

int TimePickerSpinnerDelegate::getMinute() {
    return mMinuteSpinner->getValue();
}

void TimePickerSpinnerDelegate::setIs24Hour(bool is24Hour) {
    if (mIs24HourView == is24Hour) {
        return;
    }
    // cache the current hour since spinner range changes and BEFORE changing mIs24HourView!!
    int currentHour = getHour();
    mIs24HourView = is24Hour;
    getHourFormatData();
    updateHourControl();
    setCurrentHour(currentHour, false);
    updateMinuteControl();
    updateAmPmControl();
}

bool TimePickerSpinnerDelegate::is24Hour() {
    return mIs24HourView;
}

void TimePickerSpinnerDelegate::setEnabled(bool enabled) {
    mMinuteSpinner->setEnabled(enabled);
    if (mDivider != nullptr) {
        mDivider->setEnabled(enabled);
    }
    mHourSpinner->setEnabled(enabled);
    if (mAmPmSpinner != nullptr) {
        mAmPmSpinner->setEnabled(enabled);
    } else {
        mAmPmButton->setEnabled(enabled);
    }
    mIsEnabled = enabled;
}

bool TimePickerSpinnerDelegate::isEnabled() const{
    return mIsEnabled;
}

int TimePickerSpinnerDelegate::getBaseline() {
    return mHourSpinner->getBaseline();
}

Parcelable* TimePickerSpinnerDelegate::onSaveInstanceState(Parcelable& superState) {
    return new AbstractTimePickerDelegate::SavedState(&superState, getHour(), getMinute(), is24Hour());
}

void TimePickerSpinnerDelegate::onRestoreInstanceState(Parcelable& state) {
    auto* ss = dynamic_cast<AbstractTimePickerDelegate::SavedState*>(&state);
    if (ss) {
        setHour(ss->getHour());
        setMinute(ss->getMinute());
    }
}

bool TimePickerSpinnerDelegate::dispatchPopulateAccessibilityEvent(AccessibilityEvent& event) {
    onPopulateAccessibilityEvent(event);  // AOSP formats the selected time here
    return true;
}

void TimePickerSpinnerDelegate::onPopulateAccessibilityEvent(AccessibilityEvent& event) {
    int flags = DateUtils::FORMAT_SHOW_TIME;
    if (mIs24HourView) {
        flags |= DateUtils::FORMAT_24HOUR;
    } else {
        flags |= DateUtils::FORMAT_12HOUR;
    }
    mTempCalendar.set(Calendar::HOUR_OF_DAY, getHour());
    mTempCalendar.set(Calendar::MINUTE, getMinute());
    const std::string selectedDateUtterance = DateUtils::formatDateTime(mDelegator->getContext(),
            mTempCalendar.getTimeInMillis(), flags);
    event.getText().push_back(selectedDateUtterance);
}

View* TimePickerSpinnerDelegate::getHourView() { return mHourSpinnerInput; }
View* TimePickerSpinnerDelegate::getMinuteView() { return mMinuteSpinnerInput; }
View* TimePickerSpinnerDelegate::getAmView() { return mAmPmSpinnerInput; }
View* TimePickerSpinnerDelegate::getPmView() { return mAmPmSpinnerInput; }

void TimePickerSpinnerDelegate::updateInputState() {
    // DEFERRED: hide the IME when the user changes a value via the spinners.
}

void TimePickerSpinnerDelegate::updateAmPmControl() {
    if (is24Hour()) {
        if (mAmPmSpinner != nullptr) {
            mAmPmSpinner->setVisibility(View::GONE);
        } else {
            mAmPmButton->setVisibility(View::GONE);
        }
    } else {
        int index = mIsAm ? Calendar::AM : Calendar::PM;
        if (mAmPmSpinner != nullptr) {
            mAmPmSpinner->setValue(index);
            mAmPmSpinner->setVisibility(View::VISIBLE);
        } else {
            mAmPmButton->setText(mAmPmStrings[index]);
            mAmPmButton->setVisibility(View::VISIBLE);
        }
    }
    mDelegator->sendAccessibilityEvent(AccessibilityEvent::TYPE_VIEW_SELECTED);
}

void TimePickerSpinnerDelegate::onConfigurationChanged(Configuration& newConfig) {
    (void)newConfig;
    // CDROID runtime-locale extension (AOSP rebuilds the activity instead):
    // re-localize the AM/PM strings and the control showing them.
    mAmPmStrings = TimePicker::getAmPmStrings(mContext);
    if (mAmPmSpinner != nullptr) {
        mAmPmSpinner->setDisplayedValues(mAmPmStrings);
    }
    updateAmPmControl();
}

void TimePickerSpinnerDelegate::onTimeChanged() {
    mDelegator->sendAccessibilityEvent(AccessibilityEvent::TYPE_VIEW_SELECTED);
    if (mOnTimeChangedListener) {
        mOnTimeChangedListener(*mDelegator, getHour(), getMinute());
    }
    if (mAutoFillChangeListener) {
        mAutoFillChangeListener(*mDelegator, getHour(), getMinute());
    }
}

void TimePickerSpinnerDelegate::updateHourControl() {
    if (is24Hour()) {
        if (mHourFormat == 'k') {
            mHourSpinner->setMinValue(1);
            mHourSpinner->setMaxValue(24);
        } else {
            mHourSpinner->setMinValue(0);
            mHourSpinner->setMaxValue(23);
        }
    } else {
        if (mHourFormat == 'K') {
            mHourSpinner->setMinValue(0);
            mHourSpinner->setMaxValue(11);
        } else {
            mHourSpinner->setMinValue(1);
            mHourSpinner->setMaxValue(12);
        }
    }
    mHourSpinner->setFormatter(mHourWithTwoDigit ? NumberPicker::getTwoDigitFormatter()
                                                 : NumberPicker::Formatter());
}

void TimePickerSpinnerDelegate::updateMinuteControl() {
    // DEFERRED: IME options (IME_ACTION_DONE/NEXT) on the minute input.
}

// AOSP TimePickerSpinnerDelegate.setContentDescriptions (TimePickerSpinnerDelegate.java:550):
// localized content descriptions on the NumberPicker increment/decrement
// arrows. The old DEFERRED rationale ("R.string.* not generated") is stale —
// every name below carries a real framework id in the pool.
void TimePickerSpinnerDelegate::setContentDescriptions() {
    // Minute
    trySetContentDescription(mMinuteSpinner, cdroid::R::id::increment,
            internal::R::string::time_picker_increment_minute_button);
    trySetContentDescription(mMinuteSpinner, cdroid::R::id::decrement,
            internal::R::string::time_picker_decrement_minute_button);
    // Hour
    trySetContentDescription(mHourSpinner, cdroid::R::id::increment,
            internal::R::string::time_picker_increment_hour_button);
    trySetContentDescription(mHourSpinner, cdroid::R::id::decrement,
            internal::R::string::time_picker_decrement_hour_button);
    // AM/PM
    if (mAmPmSpinner != nullptr) {
        trySetContentDescription(mAmPmSpinner, cdroid::R::id::increment,
                internal::R::string::time_picker_increment_set_pm_button);
        trySetContentDescription(mAmPmSpinner, cdroid::R::id::decrement,
                internal::R::string::time_picker_decrement_set_am_button);
    }
}

void TimePickerSpinnerDelegate::trySetContentDescription(View* root, int viewId, int contDescResId) {
    View* target = root->findViewById(viewId);
    if (target != nullptr) {
        target->setContentDescription(mContext->getString(contDescResId));
    }
}

}/*endof namespace*/
