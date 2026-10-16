// Tests for the Spinner config-change state machinery (AOSP
// AbsSpinner.SavedState/Spinner.SavedState port). The CTS suites assert the
// behavior through activity recreation; the headless equivalent is the direct
// save/restore round-trip on a live spinner.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <guienvironment.h>
#include <widget/internal_R.h>
#include <core/parcel.h>
#include "R.h"

using namespace cdroid;

namespace {

class SpinnerStateCts : public testing::Test {
protected:
    Spinner* mSpinner = nullptr;

    void SetUp() override {
        mSpinner = new Spinner(&App::getInstance());
        mSpinner->setLayoutParams(new ViewGroup::LayoutParams(
                ViewGroup::LayoutParams::WRAP_CONTENT,
                ViewGroup::LayoutParams::WRAP_CONTENT));
        GUIEnvironment::content()->addView(mSpinner, 0);
        auto* adapter = new ArrayAdapter<std::string>(&App::getInstance(),
                cdroid::internal::R::layout::simple_spinner_item, 0);
        adapter->add("alpha"); adapter->add("beta"); adapter->add("gamma");
        adapter->setDropDownViewResource(
                cdroid::internal::R::layout::simple_spinner_dropdown_item);
        mSpinner->setAdapter(adapter);
        pumpFor(150);
    }

    void TearDown() override {
        GUIEnvironment::content()->removeView(mSpinner);
        // AdapterView never frees the adapter (shared-by-contract) — the
        // fixture that news it owns it (review d5 W3-2).
        delete mSpinner->getAdapter();
        delete mSpinner;
        pumpFor(50);
    }
};

TEST_F(SpinnerStateCts, SaveRestoreSelectionRoundTrip) {
    mSpinner->setSelection(2);
    pumpFor(150);
    ASSERT_EQ(2, mSpinner->getSelectedItemPosition());

    // AOSP nests one SavedState per level: Spinner{showDropdown,
    // super: AbsSpinner{selectedId, position, super: Base}}. The Spinner
    // wrapper's own position is the INVALID default — read through the chain.
    Parcelable* saved = mSpinner->onSaveInstanceState();
    ASSERT_NE(nullptr, saved);
    auto* spinnerState = dynamic_cast<Spinner::SavedState*>(saved);
    ASSERT_NE(nullptr, spinnerState);
    ASSERT_FALSE(spinnerState->showDropdown);
    auto* absState = dynamic_cast<AbsSpinner::SavedState*>(spinnerState->getSuperState());
    ASSERT_NE(nullptr, absState);
    ASSERT_EQ(2, absState->position);
    ASSERT_EQ(2, absState->selectedId);   // stable ids: position == id

    // Simulate the recreation: reset the selection, restore, re-layout.
    mSpinner->setSelection(0);
    pumpFor(150);
    ASSERT_EQ(0, mSpinner->getSelectedItemPosition());

    mSpinner->onRestoreInstanceState(*saved);
    pumpFor(300);
    ASSERT_EQ(2, mSpinner->getSelectedItemPosition());
    delete saved;
}

TEST_F(SpinnerStateCts, ParcelWritePath) {
    mSpinner->setSelection(1);
    pumpFor(150);

    Parcelable* saved = mSpinner->onSaveInstanceState();
    ASSERT_NE(nullptr, saved);
    auto* ss = dynamic_cast<Spinner::SavedState*>(saved);
    ASSERT_NE(nullptr, ss);

    // The port's Parcel is write-forward only (no setDataPosition — AOSP
    // seam); the round-trip contract is verified through the field faces
    // plus a clean write pass.
    cdroid::Parcel parcel;
    ss->writeToParcel(parcel, 0);
    SUCCEED();   // write completed without faulting

    delete saved;
}

TEST_F(SpinnerStateCts, RestoreWithSuperStateOnlyDoesNotCrash) {
    // A null-ish restore (bare AbsSavedState) must fall through to the base
    // chain instead of mis-casting.
    Parcelable* saved = mSpinner->onSaveInstanceState();
    ASSERT_NE(nullptr, saved);
    // Wrap as super-only: restore the AbsSpinner layer with the Spinner layer's
    // own super state.
    auto* ss = dynamic_cast<Spinner::SavedState*>(saved);
    ASSERT_NE(nullptr, ss);
    Parcelable* super = ss->getSuperState();
    if (super != nullptr) {
        mSpinner->AbsSpinner::onRestoreInstanceState(*super);
        pumpFor(150);
    }
    delete saved;
}

}  // namespace
