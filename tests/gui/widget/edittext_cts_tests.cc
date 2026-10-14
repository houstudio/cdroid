// Port of AOSP CTS EditTextTest (headless core)
// (cts/tests/tests/widget/src/android/widget/cts/EditTextTest.java, android-12).
//
// Not ported: null-context trio (pointer UB), autoSize family (not ported in
// the widget), freeze-text state pair (no View state machinery seam),
// ellipsize-marquee visual cases.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <guienvironment.h>
#include "R.h"

using namespace cdroid;

namespace {

class EditTextCts : public testing::Test {
protected:
    EditText* mEditText = nullptr;

    void SetUp() override {
        mEditText = new EditText(&App::getInstance());
        mEditText->setLayoutParams(new ViewGroup::LayoutParams(
                ViewGroup::LayoutParams::WRAP_CONTENT,
                ViewGroup::LayoutParams::WRAP_CONTENT));
        GUIEnvironment::content()->addView(mEditText, 0);
        pumpFor(100);
    }

    void TearDown() override {
        GUIEnvironment::content()->removeView(mEditText);
        delete mEditText;
        pumpFor(50);
    }
};

TEST_F(EditTextCts, DefaultEditable) {
    // AOSP testGetDefaultEditable: EditText is editable by default.
    ASSERT_TRUE(mEditText->isTextEditable());
    ASSERT_EQ(0, (int)mEditText->getText().length());   // AOSP: empty by default
}

TEST_F(EditTextCts, AccessText) {
    mEditText->setText("hello");
    ASSERT_EQ("hello", std::string(mEditText->getText()));
    mEditText->setText("");
    ASSERT_EQ(0, (int)mEditText->getText().length());
}

TEST_F(EditTextCts, SetSelectionIndex) {
    mEditText->setText("0123456789");
    mEditText->setSelection(2);
    ASSERT_EQ(2, mEditText->getSelectionStart());
    ASSERT_EQ(2, mEditText->getSelectionEnd());

    // AOSP: before-first clamps to zero, after-last to the length.
    mEditText->setSelection(0);
    ASSERT_EQ(0, mEditText->getSelectionStart());
    mEditText->setSelection((int)strlen("0123456789"));
    ASSERT_EQ(10, mEditText->getSelectionEnd());
}

TEST_F(EditTextCts, SetSelectionStartEnd) {
    mEditText->setText("0123456789");
    mEditText->setSelection(2, 5);
    ASSERT_EQ(2, mEditText->getSelectionStart());
    ASSERT_EQ(5, mEditText->getSelectionEnd());
}

TEST_F(EditTextCts, SelectAll) {
    mEditText->setText("0123456789");
    mEditText->selectAll();
    ASSERT_EQ(0, mEditText->getSelectionStart());
    ASSERT_EQ(10, mEditText->getSelectionEnd());
}

}  // namespace
