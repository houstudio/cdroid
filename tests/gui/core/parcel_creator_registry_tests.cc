// A1 acceptance: Parcel's creator-registry round-trip (writeParcelable writes
// the class name, readParcelable resolves the CREATOR and reconstructs).
//
// The registry is ClassLoader<Parcelable, Parcel&> (the shared name->factory
// machinery — the same template the LayoutInflater widget table rides).
// Registered classes: KeyboardShortcutInfo ("android.view.KeyboardShortcutInfo")
// and View::BaseSavedState ("android.view.View$BaseSavedState").
//
// AOSP anchors: Parcel.java:2842 writeParcelable, :2857 writeParcelableCreator,
// readParcelable's name->CREATOR resolution.
#include <gtest/gtest.h>
// No cdroid.h here (the sibling suite's discipline): its umbrella pulls
// widget/analogclock.h, whose invented `typedef Drawable* Icon` collides
// with keyboardshortcutinfo.h's faithful `class Icon;` fwd decl — the same
// TU cannot carry both (analogclock's typedef is the CDROID invention).
#include <core/app.h>
#include <core/parcel.h>
#include <view/view.h>
#include <view/keyboardshortcutinfo.h>
#include <view/keyevent.h>

using namespace cdroid;

namespace {

TEST(ParcelCreatorRegistry, KeyboardShortcutInfoRoundTrip) {
    Parcel* parcel = Parcel::obtain();
    const std::string label = "reg-label";
    KeyboardShortcutInfo info(label, KeyEvent::KEYCODE_T, KeyEvent::META_CTRL_ON);
    parcel->writeParcelable(&info, 0);
    EXPECT_NE(0u, parcel->dataSize());   // the name + payload landed

    parcel->setDataPosition(0);
    Parcelable* raw = parcel->readParcelable();
    ASSERT_NE(nullptr, raw) << "creator not resolved for android.view.KeyboardShortcutInfo";
    KeyboardShortcutInfo* back = dynamic_cast<KeyboardShortcutInfo*>(raw);
    ASSERT_NE(nullptr, back);
    EXPECT_EQ(label, back->getLabel());
    EXPECT_EQ(KeyEvent::KEYCODE_T, back->getKeycode());
    EXPECT_EQ(KeyEvent::META_CTRL_ON, back->getModifiers());
    delete back;
    parcel->recycle();
}

TEST(ParcelCreatorRegistry, NullParcelableReadsNull) {
    Parcel* parcel = Parcel::obtain();
    parcel->writeParcelable(nullptr, 0);   // AOSP: empty name = VAL_NULL
    parcel->setDataPosition(0);
    EXPECT_EQ(nullptr, parcel->readParcelable());
    parcel->recycle();
}

TEST(ParcelCreatorRegistry, UnknownNameReadsNull) {
    // AOSP's un-findable class: null, no throw.
    Parcel* parcel = Parcel::obtain();
    parcel->writeString("no.such.Class");
    parcel->setDataPosition(0);
    EXPECT_EQ(nullptr, parcel->readParcelable());
    parcel->recycle();
}

// View::BaseSavedState — the A2 face: onSaveInstanceState's state wraps a
// name-seeded BaseSavedState; writeParcelable/readParcelable must reconstruct
// it with the saved-data fields intact.
TEST(ParcelCreatorRegistry, BaseSavedStateRoundTrip) {
    // Build a state the way View::onSaveInstanceState does (the name seed is
    // the framework's job; the test drives the same field set).
    View view(&App::getInstance());
    view.setAutofilled(true);   // arms the IS_AUTOFILLED bit
    std::unique_ptr<Parcelable> saved(view.onSaveInstanceState());
    auto* state = dynamic_cast<View::BaseSavedState*>(saved.get());
    if (state != nullptr) {   // the no-flags path returns EMPTY_STATE
        Parcel* parcel = Parcel::obtain();
        parcel->writeParcelable(state, 0);
        parcel->setDataPosition(0);
        Parcelable* raw = parcel->readParcelable();
        ASSERT_NE(nullptr, raw) << "creator not resolved for android.view.View$BaseSavedState";
        auto* back = dynamic_cast<View::BaseSavedState*>(raw);
        ASSERT_NE(nullptr, back);
        EXPECT_EQ(state->mSavedData, back->mSavedData);
        EXPECT_EQ(state->mIsAutofilled, back->mIsAutofilled);
        EXPECT_EQ(state->mAutofillViewId, back->mAutofillViewId);
        delete back;
        parcel->recycle();
    }
}

}  // namespace
