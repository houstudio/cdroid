// Port of AOSP CTS AbsSpinnerTest
// (cts/tests/tests/widget/src/android/widget/cts/AbsSpinnerTest.java,
//  android-16.0.0_r4 tree).
//
// Not ported (missing surface, with the android-36 signatures):
//  - the Gallery arms of testConstructor — android.widget.Gallery is not
//    ported (Gallery.java:183-198 ctor set in android-36; only its drawables
//    remain in the framework res). The R.layout.gallery_test XML-AttributeSet
//    legs ride on the same gap.
//  - testPointToPosition / testGetSelectedView — both drive a Gallery (the
//    only multi-child AbsSpinner: N children in adapter order, so
//    getChildAt(1)/getChildAt(2) exist). Spinner::layout keeps exactly ONE
//    child (the selection; the rest live in the dropdown popup,
//    spinner.cc:231), so the multi-child geometry those cases assert is
//    unrepresentable on every ported subclass.
//
// The CTS reads its spinner from RelativeLayoutCtsActivity's R.id.spinner1;
// the headless fixture code-builds a Spinner on the shared stage (the
// selection/save-restore semantics under test never touch the layout XML).
#include <gtest/gtest.h>
#include <core/app.h>   // fine-grained (no umbrella cdroid.h)
#include <widget/absspinner.h>
#include <widget/spinner.h>
#include <widget/adapter.h>
#include <widget/internal_R.h>
#include <guienvironment.h>
#include "R.h"

using namespace cdroid;

namespace {

class AbsSpinnerCts : public testing::Test {
protected:
    Spinner* mAbsSpinner = nullptr;

    void SetUp() override {
        mAbsSpinner = new Spinner(&App::getInstance());
        mAbsSpinner->setLayoutParams(new ViewGroup::LayoutParams(
                ViewGroup::LayoutParams::WRAP_CONTENT,
                ViewGroup::LayoutParams::WRAP_CONTENT));
        GUIEnvironment::content()->addView(mAbsSpinner, 0);
        pumpFor(150);
    }

    void TearDown() override {
        GUIEnvironment::content()->removeView(mAbsSpinner);
        pumpFor(50);
        delete mAbsSpinner;
        pumpFor(50);
    }

    // CTS: ArrayAdapter.createFromResource(mActivity, R.array.string,
    // android.R.layout.simple_spinner_item) + drop-down resource.
    ArrayAdapter<std::string>* newCountryAdapter() {
        auto* adapter = ArrayAdapter<std::string>::createFromResource(
                &App::getInstance(), (int) gui_test::R::array::string,
                (int) cdroid::internal::R::layout::simple_spinner_item);
        adapter->setDropDownViewResource(
                (int) cdroid::internal::R::layout::simple_spinner_dropdown_item);
        return adapter;
    }
};

TEST_F(AbsSpinnerCts, Constructor) {
    // Construct-only arms: the port has no GC — free the three shells.
    delete new Spinner(&App::getInstance());
    delete new Spinner(&App::getInstance(), nullptr);
    delete new Spinner(&App::getInstance(), nullptr,
                cdroid::internal::R::attr::spinnerStyle);

    // The CTS's Gallery arms: new Gallery(mActivity) / (mActivity, null) /
    // (mActivity, null, 0), plus the two gallery_test XML-AttributeSet forms.
    GTEST_SKIP() << "android.widget.Gallery not ported (android-36 "
                    "Gallery.java:183-198; Spinner arms above ran live)";
}

/**
 * Check points:
 * 1. Jump to the specific item.
 */
TEST_F(AbsSpinnerCts, SetSelectionIntBoolean) {
    auto* adapter = newCountryAdapter();
    mAbsSpinner->setAdapter(adapter);
    ASSERT_EQ(0, mAbsSpinner->getSelectedItemPosition());

    mAbsSpinner->setSelection(1, true);
    ASSERT_EQ(1, mAbsSpinner->getSelectedItemPosition());

    mAbsSpinner->setSelection(mAbsSpinner->getCount() - 1, false);
    ASSERT_EQ(mAbsSpinner->getCount() - 1, mAbsSpinner->getSelectedItemPosition());

    // The animation effect depends on implementation in AbsSpinner's subClass.
    // It is not meaningful to check it.
    delete adapter;
}

/**
 * Check points:
 * 1. the currently selected item should be the one which set using this method.
 */
TEST_F(AbsSpinnerCts, SetSelectionInt) {
    auto* adapter = newCountryAdapter();
    mAbsSpinner->setAdapter(adapter);
    ASSERT_EQ(0, mAbsSpinner->getSelectedItemPosition());

    mAbsSpinner->setSelection(1);
    ASSERT_EQ(1, mAbsSpinner->getSelectedItemPosition());

    mAbsSpinner->setSelection(mAbsSpinner->getCount() - 1);
    ASSERT_EQ(mAbsSpinner->getCount() - 1, mAbsSpinner->getSelectedItemPosition());
    delete adapter;
}

/**
 * Check points:
 * 1. the adapter returned from getAdapter() should be the one specified using setAdapter().
 * 2. the adapter provides methods to transform spinner items based on their position
 *    relative to the selected item.
 */
TEST_F(AbsSpinnerCts, AccessAdapter) {
    auto* adapter = newCountryAdapter();

    mAbsSpinner->setAdapter(adapter);
    ASSERT_EQ(adapter, mAbsSpinner->getAdapter());
    ASSERT_EQ(adapter->getCount(), mAbsSpinner->getCount());
    ASSERT_EQ(0, mAbsSpinner->getSelectedItemPosition());
    ASSERT_EQ(adapter->getItemId(0), mAbsSpinner->getSelectedItemId());
    mAbsSpinner->setSelection(1);
    ASSERT_EQ(1, mAbsSpinner->getSelectedItemPosition());
    ASSERT_EQ(adapter->getItemId(1), mAbsSpinner->getSelectedItemId());
    delete adapter;
}

TEST_F(AbsSpinnerCts, RequestLayout) {
    Spinner absSpinner(&App::getInstance());
    // View::layout(l, t, r, b) — qualified: Spinner's own layout(int, bool)
    // override (the AbsSpinner child-positioning pass) hides the 4-arg form.
    absSpinner.View::layout(0, 0, 200, 300);
    ASSERT_FALSE(absSpinner.isLayoutRequested());

    absSpinner.requestLayout();
    ASSERT_TRUE(absSpinner.isLayoutRequested());
}

/**
 * Check points:
 * 1. The value returned from getCount() equals the count of Adapter associated with
 *    this AdapterView.
 */
TEST_F(AbsSpinnerCts, GetCount) {
    auto* adapter1 = ArrayAdapter<std::string>::createFromResource(
            &App::getInstance(), (int) gui_test::R::array::string,
            (int) cdroid::internal::R::layout::simple_spinner_item);

    mAbsSpinner->setAdapter(adapter1);
    ASSERT_EQ(adapter1->getCount(), mAbsSpinner->getCount());

    // CTS: new ArrayAdapter<>(mActivity, resource, anotherStringArray) — the
    // port stores values in the adapter, so construct + addAll.
    const std::vector<std::string> anotherStringArray = {
            "another array string 1", "another array string 2"};
    auto* adapter2 = new ArrayAdapter<std::string>(
            &App::getInstance(), (int) cdroid::internal::R::layout::simple_spinner_item, 0);
    for (const std::string& item : anotherStringArray) adapter2->add(item);

    mAbsSpinner->setAdapter(adapter2);
    ASSERT_EQ((int) anotherStringArray.size(), mAbsSpinner->getCount());
    delete adapter1;
    delete adapter2;
}

/**
 * Check points:
 * 1. Should return the position of the item which contains the specified point.
 * 2. Should return INVALID_POSITION if the point does not intersect an item
 */
TEST_F(AbsSpinnerCts, PointToPosition) {
    GTEST_SKIP() << "needs a multi-child AbsSpinner: android.widget.Gallery "
                    "not ported (android-36 Gallery.java:183); Spinner keeps "
                    "a single child (spinner.cc:231)";
}

/**
 * Check points:
 * 1. Should return the view corresponding to the currently selected item.
 * 2. Should return null if nothing is selected.
 */
TEST_F(AbsSpinnerCts, GetSelectedView) {
    GTEST_SKIP() << "needs a multi-child AbsSpinner: android.widget.Gallery "
                    "not ported (android-36 Gallery.java:183); Spinner keeps "
                    "a single child (spinner.cc:231)";
}

/**
 * Check points:
 * 1. the view's current state saved by onSaveInstanceState() should be correctly restored
 *    after onRestoreInstanceState().
 */
TEST_F(AbsSpinnerCts, OnSaveAndRestoreInstanceState) {
    auto* adapter = newCountryAdapter();
    mAbsSpinner->setAdapter(adapter);
    ASSERT_EQ(0, mAbsSpinner->getSelectedItemPosition());
    ASSERT_EQ(adapter->getItemId(0), mAbsSpinner->getSelectedItemId());

    // Caller-owned (Spinner always news its SavedState wrapper; the
    // AbsSavedState::EMPTY_STATE static is never returned here — and must
    // never be delete'd, see spinner_state_cts_tests.cc).
    Parcelable* parcelable = mAbsSpinner->onSaveInstanceState();
    ASSERT_NE(nullptr, parcelable);

    mAbsSpinner->setSelection(1);
    ASSERT_EQ(1, mAbsSpinner->getSelectedItemPosition());
    ASSERT_EQ(adapter->getItemId(1), mAbsSpinner->getSelectedItemId());

    mAbsSpinner->onRestoreInstanceState(*parcelable);
    // CTS re-drives a traversal before reading the selection back.
    mAbsSpinner->measure(View::MeasureSpec::EXACTLY, View::MeasureSpec::EXACTLY);
    mAbsSpinner->View::layout(mAbsSpinner->getLeft(), mAbsSpinner->getTop(),
            mAbsSpinner->getRight(), mAbsSpinner->getBottom());
    pumpFor(150);
    ASSERT_EQ(0, mAbsSpinner->getSelectedItemPosition());
    ASSERT_EQ(adapter->getItemId(0), mAbsSpinner->getSelectedItemId());
    delete parcelable;
    delete adapter;
}

}  // namespace
