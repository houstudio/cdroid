// Port of AOSP CTS View_BaseSavedStateTest
// (cts/tests/tests/view/src/android/view/cts/View_BaseSavedStateTest.java):
// BaseSavedState constructor contracts and writeToParcel delegation.
//
// Deferred family (parcel round-trips are write-marker-only in the port):
//  - testConstructorNullParcel / testConstructorNullParcelAndLoader: the
//    port's ctors take Parcel& (a reference cannot be null), and there is no
//    (Parcel, ClassLoader) overload — skipped.
//  - testCreator: no CREATOR surface in the port — skipped.
//  - the writeParcelable round-trip tail of testConstructors — skipped in
//    place (readParcelable never reconstructs).
//
// Expected reds (honest CTS expectations vs current port behavior):
//  - testConstructorNullParcelable: AOSP throws IllegalArgumentException;
//    the port's AbsSavedState(Parcelable*) only LOGE's and stores the null
//    (src/gui/view/abssavedstate.cc).
//  - testWriteToParcel: AOSP delegates writeToParcel(dest, flags) to the
//    super-state Parcelable; the port's AbsSavedState::writeToParcel body is
//    commented out, so the mock is never invoked.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <guienvironment.h>
#include <view/abssavedstate.h>
#include <view/view.h>
#include <core/parcel.h>
#include <core/parcelable.h>

using namespace cdroid;

namespace {

// CTS uses Mockito for the super-state Parcelable; a local counting class
// stands in (records writeToParcel invocations + arguments).
class MockParcelable : public Parcelable {
public:
    int writeCalls = 0;
    int lastFlags = -1;
    cdroid::Parcel* lastDest = nullptr;

    void writeToParcel(cdroid::Parcel& dest, int flags) override {
        writeCalls++;
        lastFlags = flags;
        lastDest = &dest;
    }
};

class ViewBaseSavedStateCts : public testing::Test {
protected:
    void TearDown() override { pumpFor(50); }
};

TEST_F(ViewBaseSavedStateCts, testConstructorNullParcelable) {
    // AOSP: new BaseSavedState((Parcelable) null) throws
    // IllegalArgumentException — the port now throws (framework fill,
    // 2026-10-15); the case is green.
    EXPECT_THROW({
        View::BaseSavedState state((Parcelable*) nullptr);
        (void) state;
    }, std::invalid_argument);
}

TEST_F(ViewBaseSavedStateCts, testConstructorNullParcel) {
    GTEST_SKIP() << "BaseSavedState(Parcel&) takes a reference — the AOSP "
                    "null-Parcel NPE form has no C++ expression; port's ctor "
                    "signature is BaseSavedState(Parcel& source) (view.h:1959)";
}

TEST_F(ViewBaseSavedStateCts, testConstructorNullParcelAndLoader) {
    GTEST_SKIP() << "No BaseSavedState(Parcel, ClassLoader) overload in the "
                    "port; the parcel surface is a write-marker stub family";
}

TEST_F(ViewBaseSavedStateCts, testConstructors) {
    // AOSP: new BaseSavedState(Parcel.obtain()) — an empty parcel yields
    // EMPTY_STATE as the super state.
    cdroid::Parcel obtain;
    // W3-3: the wrapper's dtor owns the super chain — heap the inner.
    View::BaseSavedState* superState = new View::BaseSavedState(obtain);
    EXPECT_EQ(&AbsSavedState::EMPTY_STATE, superState->getSuperState());

    View::BaseSavedState s(superState);
    EXPECT_EQ(superState, s.getSuperState());

    // AOSP continues with a writeParcelable round-trip: source positions are
    // written and read back so that getSuperState() instanceof BaseSavedState.
    // The port's readParcelable never reconstructs (write-marker only), so
    // the round-trip portion is deferred with the parcel family.
    GTEST_SKIP() << "writeParcelable round-trip needs the parcel creator "
                    "registry (read side), deferred family";
}

TEST_F(ViewBaseSavedStateCts, testCreator) {
    GTEST_SKIP() << "BaseSavedState.CREATOR (newArray/createFromParcel) is "
                    "not ported; parcel surface is write-marker only";
}

TEST_F(ViewBaseSavedStateCts, testWriteToParcel) {
    // AOSP: mock Parcelable super-state, writeToParcel(dest, 2), then verify
    // the super-state got the same dest/flags. (The parcel dispatch line is
    // enabled now — parcel.cc writeParcelable calls p->writeToParcel; green.)
    // Old note: the port's
    // AbsSavedState::writeToParcel is an empty body (the super-state
    // delegation is commented out).
    // W3-3: heap the super (the wrapper's dtor frees the chain).
    MockParcelable* superState = new MockParcelable();
    View::BaseSavedState savedState(superState);
    cdroid::Parcel dest;
    const int flags = 2;
    savedState.writeToParcel(dest, flags);
    EXPECT_EQ(1, superState->writeCalls);
    EXPECT_EQ(flags, superState->lastFlags);
    EXPECT_EQ(&dest, superState->lastDest);
}

}  // namespace
