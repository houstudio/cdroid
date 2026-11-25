#ifndef __DATE_PICKER_DIALOG_H__
#define __DATE_PICKER_DIALOG_H__
#include <core/cdroidefs.h>

#include <app/alertdialog.h>
#include <widget/datepicker.h>

namespace cdroid {

class CDROID_PUBLIC_API DatePickerDialog : public AlertDialog {
public:
    DECLARE_UIEVENT(void, OnDateSetListener, DatePicker&, int, int, int);

private:
    static constexpr const char* YEAR = "year";
    static constexpr const char* MONTH = "month";
    static constexpr const char* DAY = "day";

    DatePicker* mDatePicker;
    OnDateSetListener mDateSetListener;

    DatePickerDialog(Context* context, int themeResId, const OnDateSetListener& listener,
                     int year, int month, int dayOfMonth, bool useCurrentDate);
    static int resolveDialogTheme(Context* context, int themeResId);
    void initialize(int year, int month, int dayOfMonth, bool useCurrentDate);

public:
    explicit DatePickerDialog(Context* context);
    DatePickerDialog(Context* context, int themeResId);
    DatePickerDialog(Context* context, const OnDateSetListener& listener,
                     int year, int month, int dayOfMonth);
    DatePickerDialog(Context* context, int themeResId, const OnDateSetListener& listener,
                     int year, int monthOfYear, int dayOfMonth);

    void onDateChanged(DatePicker& view, int year, int month, int dayOfMonth);
    void onClick(DialogInterface& dialog, int which);
    void setOnDateSetListener(const OnDateSetListener& listener);
    DatePicker* getDatePicker() const;
    void updateDate(int year, int month, int dayOfMonth);
};

} // namespace cdroid

#endif // __DATE_PICKER_DIALOG_H__
