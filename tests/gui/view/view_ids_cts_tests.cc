// Port of AOSP CTS View_IdsTest
// (cts/tests/tests/view/src/android/view/cts/View_IdsTest.java).
//
// The AOSP case drives UsingViewsCtsActivity — setContentView(
// R.layout.using_views_layout) then activity.findViewById(R.id.entry/ok/
// cancel/symbolball/warning) with R.string.id_ok/id_cancel as the button
// texts, asserting findById identity after setId. The port translates the
// activity as a direct inflate of the same layout asset (landed in the
// A-wave pak fixtures): activity.findViewById -> root.findViewById,
// activity.getString -> Context::getString.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <guienvironment.h>
#include <view/layoutinflater.h>
#include <widget/button.h>
#include <widget/edittext.h>
#include "R.h"

#include <memory>

using namespace cdroid;

namespace {

class ViewIdsCts : public testing::Test {
protected:
    void TearDown() override { pumpFor(50); }
};

TEST_F(ViewIdsCts, testIds) {
    std::unique_ptr<View> root(LayoutInflater::from(&App::getInstance())->inflate(
            gui_test::R::layout::using_views_layout, nullptr, false));
    ASSERT_NE(nullptr, root.get());

    EditText* editText = dynamic_cast<EditText*>(
            root->findViewById(gui_test::R::id::entry));
    Button* buttonOk = dynamic_cast<Button*>(
            root->findViewById(gui_test::R::id::ok));
    Button* buttonCancel = dynamic_cast<Button*>(
            root->findViewById(gui_test::R::id::cancel));
    TextView* symbol = dynamic_cast<TextView*>(
            root->findViewById(gui_test::R::id::symbolball));
    TextView* warning = dynamic_cast<TextView*>(
            root->findViewById(gui_test::R::id::warning));

    ASSERT_NE(nullptr, editText);
    ASSERT_NE(nullptr, buttonOk);
    ASSERT_NE(nullptr, buttonCancel);
    ASSERT_NE(nullptr, symbol);
    ASSERT_NE(nullptr, warning);

    ASSERT_EQ(App::getInstance().getString(gui_test::R::string::id_ok),
            buttonOk->getText().toUTF8());
    ASSERT_EQ(App::getInstance().getString(gui_test::R::string::id_cancel),
            buttonCancel->getText().toUTF8());

    editText->setId(0x1111);
    ASSERT_EQ(0x1111, editText->getId());
    // assertSame(editText, (EditText) activity.findViewById(0x1111))
    ASSERT_EQ(editText, root->findViewById(0x1111));

    buttonCancel->setId(0x9999);
    ASSERT_EQ(0x9999, buttonCancel->getId());
    // assertSame(buttonCancel, (Button) activity.findViewById(0x9999))
    ASSERT_EQ(buttonCancel, root->findViewById(0x9999));
}

}  // namespace
