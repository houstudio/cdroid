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
    /* CTS testConstructorNullParcel: new BaseSavedState((Parcel) null) throws
     * NullPointerException. C++ spells the null face with the Parcel* overload,
     * which throws the house invalid_argument. */
    EXPECT_THROW({
        View::BaseSavedState state((cdroid::Parcel*) nullptr);
        (void) state;
    }, std::invalid_argument);
}

TEST_F(ViewBaseSavedStateCts, testConstructorNullParcelAndLoader) {
    /* CTS testConstructorNullParcelAndLoader: new BaseSavedState(null, null)
     * throws NullPointerException on the null Parcel (the loader is never
     * reached). The port has no java.lang.ClassLoader type, so the loader slot
     * takes any pointer (the template overload in view.h). */
    EXPECT_THROW({
        View::BaseSavedState state((cdroid::Parcel*) nullptr, (void*) nullptr);
        (void) state;
    }, std::invalid_argument);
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

    // CTS tail (View_BaseSavedStateTest.java:66-70): writeParcelable
    // round-trip through the creator registry — the super comes back as a
    // real BaseSavedState (the name dispatches to the registered CREATOR).
    superState->setParcelName("android.view.View$BaseSavedState");
    cdroid::Parcel* source = cdroid::Parcel::obtain();
    source->writeParcelable(superState, 0);
    source->setDataPosition(0);
    Parcelable* back = source->readParcelable();
    ASSERT_NE(nullptr, back);
    EXPECT_NE(nullptr, dynamic_cast<View::BaseSavedState*>(back));
    source->recycle();
    // back chains into the super it read (null-name super); freeing `back`
    // is the wrapper's own contract — plain delete (no super to free twice).
    delete back;
}

TEST_F(ViewBaseSavedStateCts, testCreator) {
    // The port's CREATOR surface reduces to the registered creator
    // (createFromParcel) — the registry resolved the name and reconstructed
    // (covered live by ParcelCreatorRegistry.BaseSavedStateRoundTrip); the
    // AOSP newArray leg has no C++ expression (typed arrays are std::vectors
    // constructed in place). Drive the createFromParcel arm directly.
    View::BaseSavedState original(&AbsSavedState::EMPTY_STATE);
    original.setParcelName("android.view.View$BaseSavedState");
    cdroid::Parcel* parcel = cdroid::Parcel::obtain();
    parcel->writeParcelable(&original, 0);
    parcel->setDataPosition(0);
    Parcelable* raw = parcel->readParcelable();
    ASSERT_NE(nullptr, raw);
    EXPECT_EQ(0, raw->describeContents());
    delete raw;
    parcel->recycle();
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
