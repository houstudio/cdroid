// Port of AOSP CTS AbsSavedStateTest (android-12) — the super-state chain
// contract. The Parcel round-trip cases (writeParcelable/readParcelable/
// CREATOR) are not ported: the port's Parcel ships the write side only.
// Appended arms for the remaining AOSP methods (the original three cases are
// untouched): WriteToParcel and NullSuperState EXECUTABLE;
// ConstructorNullParcel / ConstructorNullParcelAndClassLoader / Creator
// DISABLED with evidence.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <guienvironment.h>
#include <view/abssavedstate.h>
#include <core/parcel.h>

using namespace cdroid;

namespace {

// The CTS's AbsSavedStateImpl: minimal concrete subclass. The default ctor
// is private in the port — the public Parcel ctor stands in (AOSP's
// Parcel.obtain() form).

class SavedStateImpl : public AbsSavedState {
public:
    explicit SavedStateImpl(cdroid::Parcel& source) : AbsSavedState(source) {}
    explicit SavedStateImpl(Parcelable* superState) : AbsSavedState(superState) {}
};

class AbsSavedStateCts : public testing::Test {
protected:
    void TearDown() override { pumpFor(50); }
};

TEST_F(AbsSavedStateCts, EmptyStateSingleton) {
    // The EMPTY_STATE sentinel is a process-wide singleton: two independent
    // Parcel-constructed states (each defaulting its super to EMPTY_STATE,
    // abssavedstate.cc:50) must observe the SAME object — the AOSP
    // assertSame(EMPTY_STATE, getSuperState()) shape (AbsSavedStateTest.java
    // :67/:80/:85), not an identity self-comparison.
    cdroid::Parcel p1, p2;
    SavedStateImpl s1(p1), s2(p2);
    ASSERT_EQ(s1.getSuperState(), s2.getSuperState());
    ASSERT_EQ(&AbsSavedState::EMPTY_STATE, s1.getSuperState());
    ASSERT_EQ(nullptr, AbsSavedState::EMPTY_STATE.getSuperState());
}

TEST_F(AbsSavedStateCts, SuperStateChain) {
    // AOSP: an explicitly-passed EMPTY_STATE normalizes to a null super
    // (both android-12 and -36 keep this asymmetry).
    SavedStateImpl superState(&AbsSavedState::EMPTY_STATE);
    ASSERT_EQ(nullptr, superState.getSuperState());

    // W3-3: the dtor takes over the whole super chain — the inner state
    // must be heap (a stack super fed to the wrapper was a double-free at
    // scope exit). The wrapper's dtor owns and frees it.
    SavedStateImpl* inner = new SavedStateImpl(&AbsSavedState::EMPTY_STATE);
    SavedStateImpl withSuper(inner);
    ASSERT_EQ(inner, withSuper.getSuperState());

    // AOSP: the Parcel ctor stores EMPTY_STATE when no super was written
    // (readParcelable returns null — the port's read is marker-only).
    cdroid::Parcel parcel;
    SavedStateImpl fromParcel(parcel);
    ASSERT_EQ(&AbsSavedState::EMPTY_STATE, fromParcel.getSuperState());
}

// ---------------------------------------------------------------------------
// Appended arms (AOSP AbsSavedStateTest.java's remaining methods; the three
// original cases above stay untouched):
//   testConstructorNullParcel .............. DISABLED_ConstructorNullParcel
//   testConstructorNullParcelAndClassLoader  DISABLED_ConstructorNullParcelAndClassLoader
//   testCreator ............................ DISABLED_Creator
//   testWriteToParcel ...................... EXECUTABLE WriteToParcel
// ---------------------------------------------------------------------------

// AOSP testConstructorNullParcel (AbsSavedStateTest.java:49-52): the port's
// ctor takes Parcel& — a null REFERENCE is not expressible in C++ (binding
// *(Parcel*)nullptr is pointer UB, not a catchable NullPointerException; the
// same contract as EditText's null-Context arms).
TEST_F(AbsSavedStateCts, DISABLED_ConstructorNullParcel) {
    // SavedStateImpl bad(*(cdroid::Parcel*)nullptr);   // UB: null deref
}

// AOSP testConstructorNullParcelAndClassLoader (AbsSavedStateTest.java:54-57):
// the port has no (Parcel, ClassLoader) overload at all — the AOSP overload
// is commented out in abssavedstate.cc (no ClassLoader / creator registry).
TEST_F(AbsSavedStateCts, DISABLED_ConstructorNullParcelAndClassLoader) {
    // SavedStateImpl bad(nullptr, nullptr);   // no (Parcel, ClassLoader) ctor
}

// AOSP testConstructorNullParcel's sibling testCreator (AbsSavedStateTest.java
// :89-119), all three assertion blocks sketched: AbsSavedState.CREATOR is not
// ported (abssavedstate.h declares no CREATOR static; Parcelable has no
// creator registry — Parcel::readParcelable is marker-only per parcel.cc:102
// ), and Parcel has no setDataPosition to rewind for a round trip, so the
// sketches cannot compile against real symbols — un-parking by rename fails
// the BUILD, never a vacuous pass. Enable when the creator surface lands.
TEST_F(AbsSavedStateCts, DISABLED_Creator) {
    // Block 1 (AbsSavedStateTest.java:91-97): newArray hands back the size,
    // every slot null.
    // AbsSavedState* array[10] = {};   // AbsSavedState::CREATOR.newArray(10)
    // ASSERT_EQ(10u, sizeof(array) / sizeof(array[0]));
    // for (AbsSavedState* state : array) EXPECT_EQ(nullptr, state);
    // Block 2 (AbsSavedStateTest.java:100-104): EMPTY_STATE round trip — a
    // wrapped EMPTY_STATE parcels to a state whose own super is null.
    // AbsSavedState state(&AbsSavedState::EMPTY_STATE);
    // cdroid::Parcel parcel;
    // state.writeToParcel(parcel, 0);
    // parcel.setDataPosition(0);   // not ported (no rewind)
    // AbsSavedState* unparceled = AbsSavedState::CREATOR.createFromParcel(parcel);
    // EXPECT_NE(nullptr, unparceled);
    // EXPECT_EQ(nullptr, unparceled->getSuperState());
    // Block 3 (AbsSavedStateTest.java:106-118): the ClassLoaderCreator face
    // of CREATOR must throw IllegalStateException on a wrapped state (the
    // base CREATOR cannot rebuild a subclass without its loader).
    // AbsSavedState stateWithSuper(&state);
    // cdroid::Parcel parcel2;
    // stateWithSuper.writeToParcel(parcel2, 0);
    // parcel2.setDataPosition(0);
    // EXPECT_THROW(AbsSavedState::CREATOR.createFromParcel(parcel2, loader),
    //         std::logic_error);   // IllegalStateException stand-in
}

// AOSP testWriteToParcel (AbsSavedStateTest.java:121-129): the wrapper
// delegates writeToParcel(dest, flags) to its super state — verified with a
// recording Parcelable (the Mockito mock). Heap-allocated: AbsSavedState's
// dtor owns and frees the whole super chain (the W3-3 contract).
class RecordingParcelable : public Parcelable {
public:
    int calls = 0;
    cdroid::Parcel* lastDest = nullptr;
    int lastFlags = -1;
    void writeToParcel(cdroid::Parcel& dest, int flags) override {
        calls++;
        lastDest = &dest;
        lastFlags = flags;
    }
};

TEST_F(AbsSavedStateCts, WriteToParcel) {
    RecordingParcelable* superState = new RecordingParcelable();
    SavedStateImpl savedState(superState);

    cdroid::Parcel dest;
    const int flags = 2;
    savedState.writeToParcel(dest, flags);

    // verify(superState).writeToParcel(eq(dest), eq(flags))
    EXPECT_EQ(1, superState->calls);
    EXPECT_EQ(&dest, superState->lastDest);
    EXPECT_EQ(flags, superState->lastFlags);
    // the wrapper's dtor frees the recording super (the ownership contract)
}

// AOSP testConstructorNullParcelable (AbsSavedStateTest.java:45-48):
// new AbsSavedStateImpl((Parcelable) null) throws IllegalArgumentException.
// The port's ctor implements exactly that contract — abssavedstate.cc:29-37
// throws std::invalid_argument (the port idiom for IllegalArgumentException)
// on a null superState — so the case asserts the throw for real.
TEST_F(AbsSavedStateCts, NullSuperState) {
    EXPECT_THROW(SavedStateImpl bad(nullptr), std::invalid_argument);
}

}  // namespace
