// Port of AOSP CTS DatePickerDialogTest (android-16): constructor/theme
// coverage, null-context rejection, and idempotent show/dismiss behavior.
#include <gtest/gtest.h>
#include <stdexcept>
#include <core/app.h>
#include <app/alertdialog.h>
#include <app/datepickerdialog.h>
#include <widget/internal_R.h>
#include <guienvironment.h>

using namespace cdroid;

namespace {

class DatePickerDialogCts : public testing::Test {
protected:
    Context* context() { return &App::getInstance(); }
};

TEST_F(DatePickerDialogCts, Constructor) {
    DatePickerDialog dialog(context(), DatePickerDialog::OnDateSetListener(), 1970, 1, 1);
    DatePickerDialog traditional(context(), AlertDialog::THEME_TRADITIONAL,
                                 DatePickerDialog::OnDateSetListener(), 1970, 1, 1);
    DatePickerDialog holo(context(), AlertDialog::THEME_HOLO_DARK,
                          DatePickerDialog::OnDateSetListener(), 1970, 1, 1);
    DatePickerDialog material(context(), cdroid::internal::R::style::Theme_Material_Dialog_Alert,
                              DatePickerDialog::OnDateSetListener(), 1970, 1, 1);
}

TEST_F(DatePickerDialogCts, ConstructorWithNullContext) {
    EXPECT_THROW(DatePickerDialog(nullptr, DatePickerDialog::OnDateSetListener(),
                                  1970, 1, 1), std::invalid_argument);
}

TEST_F(DatePickerDialogCts, ShowDismiss) {
    auto* dialog = new DatePickerDialog(context(), DatePickerDialog::OnDateSetListener(),
                                        1970, 1, 1);
    dialog->show();
    ASSERT_TRUE(dialog->isShowing());
    dialog->show();
    EXPECT_TRUE(dialog->isShowing());
    dialog->dismiss();
    EXPECT_FALSE(dialog->isShowing());
    dialog->dismiss();
    EXPECT_FALSE(dialog->isShowing());
    pumpFor(300);
    delete dialog;
}

} // namespace
