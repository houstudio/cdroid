#include <app/datepickerdialog.h>

#include <core/calendar.h>
#include <core/cdroidefs.h>   // CDROID_PUBLIC_API (internal_R.h is this TU's first cdroid header)
#include <widget/internal_R.h>
#include <view/layoutinflater.h>

#include <stdexcept>

namespace cdroid {

DatePickerDialog::DatePickerDialog(Context* context)
    : DatePickerDialog(context, 0, OnDateSetListener(), -1, -1, -1, true) {
}

DatePickerDialog::DatePickerDialog(Context* context, int themeResId)
    : DatePickerDialog(context, themeResId, OnDateSetListener(), -1, -1, -1, true) {
}

DatePickerDialog::DatePickerDialog(Context* context, const OnDateSetListener& listener,
                                   int year, int month, int dayOfMonth)
    : DatePickerDialog(context, 0, listener, year, month, dayOfMonth, false) {
}

DatePickerDialog::DatePickerDialog(Context* context, int themeResId,
                                   const OnDateSetListener& listener, int year,
                                   int monthOfYear, int dayOfMonth)
    : DatePickerDialog(context, themeResId, listener, year, monthOfYear,
                       dayOfMonth, false) {
}

DatePickerDialog::DatePickerDialog(Context* context, int themeResId,
                                   const OnDateSetListener& listener, int year,
                                   int month, int dayOfMonth, bool useCurrentDate)
    : AlertDialog(context, resolveDialogTheme(context, themeResId)),
      mDatePicker(nullptr), mDateSetListener(listener) {
    View* view = LayoutInflater::from(getContext())->inflate(
            internal::R::layout::date_picker_dialog, nullptr, false);
    if (view == nullptr) {
        throw std::runtime_error("DatePickerDialog layout could not be inflated");
    }
    setView(view);
    setButton(DialogInterface::BUTTON_POSITIVE, getContext()->getString(internal::R::string::ok),
              [this](DialogInterface& dialog, int which) { onClick(dialog, which); });
    setButton(DialogInterface::BUTTON_NEGATIVE, getContext()->getString(internal::R::string::cancel),
              [this](DialogInterface& dialog, int which) { onClick(dialog, which); });
    setButtonPanelLayoutHint(LAYOUT_HINT_SIDE);

    mDatePicker = dynamic_cast<DatePicker*>(view->findViewById(internal::R::id::datePicker));
    if (mDatePicker == nullptr) {
        throw std::runtime_error("DatePickerDialog layout is missing its DatePicker");
    }
    initialize(year, month, dayOfMonth, useCurrentDate);
    mDatePicker->setValidationCallback([this](bool valid) {
        Button* positive = getButton(DialogInterface::BUTTON_POSITIVE);
        if (positive != nullptr) {
            positive->setEnabled(valid);
        }
    });
}

int DatePickerDialog::resolveDialogTheme(Context* context, int themeResId) {
    if (context == nullptr) {
        throw std::invalid_argument("DatePickerDialog context must not be null");
    }
    if (themeResId != 0) {
        return themeResId;
    }
    TypedValue value;
    context->getTheme().resolveAttribute(internal::R::attr::datePickerDialogTheme,
                                         &value, true);
    return value.resourceId;
}

void DatePickerDialog::initialize(int year, int month, int dayOfMonth,
                                  bool useCurrentDate) {
    if (useCurrentDate) {
        const std::unique_ptr<Calendar> calendar = Calendar::getInstance();
        year = calendar->get(Calendar::YEAR);
        month = calendar->get(Calendar::MONTH);
        dayOfMonth = calendar->get(Calendar::DAY_OF_MONTH);
    }
    mDatePicker->init(year, month, dayOfMonth,
                      [this](DatePicker& view, int changedYear, int changedMonth,
                             int changedDay) {
                          onDateChanged(view, changedYear, changedMonth, changedDay);
                      });
}

void DatePickerDialog::onDateChanged(DatePicker& view, int year, int month,
                                    int dayOfMonth) {
    mDatePicker->init(year, month, dayOfMonth,
                      [this](DatePicker& changedView, int changedYear,
                             int changedMonth, int changedDay) {
                          onDateChanged(changedView, changedYear, changedMonth, changedDay);
                      });
}

void DatePickerDialog::setOnDateSetListener(const OnDateSetListener& listener) {
    mDateSetListener = listener;
}

void DatePickerDialog::onClick(DialogInterface&, int which) {
    switch (which) {
    case DialogInterface::BUTTON_POSITIVE:
        if (mDateSetListener) {
            mDatePicker->clearFocus();
            mDateSetListener(*mDatePicker, mDatePicker->getYear(),
                             mDatePicker->getMonth(), mDatePicker->getDayOfMonth());
        }
        break;
    case DialogInterface::BUTTON_NEGATIVE:
        cancel();
        break;
    default:
        break;
    }
}

DatePicker* DatePickerDialog::getDatePicker() const {
    return mDatePicker;
}

void DatePickerDialog::updateDate(int year, int month, int dayOfMonth) {
    mDatePicker->updateDate(year, month, dayOfMonth);
}

} // namespace cdroid
