// Port of AOSP CTS KeyframeTest (android-12) — the Keyframe factory/value/
// fraction/interpolator/clone surface.
//
// Adaptations:
//  - getType() returns the port's Property type code (int), not a Class;
//    the AOSP "float" name maps to Property::FLOAT_TYPE.
//  - ABI seam: getValue()/setValue()/ofObject() cross the AnimateValue
//    variant, which mangles differently at the library's gnu++14 and this
//    target's gnu++17 — value assertions go through the TYPED accessors
//    (IntKeyframe::getIntValue / FloatKeyframe::getFloatValue), and the
//    ofObject/setValue cases are reduced/deferred accordingly.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <guienvironment.h>
#include <animation/keyframe.h>
#include <animation/interpolators.h>

using namespace cdroid;

namespace {

class KeyframeCts : public testing::Test {
protected:
    void TearDown() override {
        for (Keyframe* k : mOwned) delete k;
        mOwned.clear();
    }
    std::vector<Keyframe*> mOwned;
};

TEST_F(KeyframeCts, GetFraction) {
    Keyframe* kf = Keyframe::ofInt(0.0f);
    ASSERT_FLOAT_EQ(0.0f, kf->getFraction());
    mOwned.push_back(kf);
}

TEST_F(KeyframeCts, SetFraction) {
    Keyframe* kf = Keyframe::ofInt(0.0f);
    kf->setFraction(0.5f);
    ASSERT_FLOAT_EQ(0.5f, kf->getFraction());
    mOwned.push_back(kf);
}

TEST_F(KeyframeCts, OfFloat) {
    Keyframe* kf = Keyframe::ofFloat(0.0f);
    ASSERT_FLOAT_EQ(0.0f, kf->getFraction());
    mOwned.push_back(kf);
}

TEST_F(KeyframeCts, OfIntValue) {
    Keyframe* kf = Keyframe::ofInt(0.0f, 10);
    ASSERT_TRUE(kf->hasValue());
    IntKeyframe* ik = dynamic_cast<IntKeyframe*>(kf);
    ASSERT_NE(nullptr, ik);
    ASSERT_EQ(10, ik->getIntValue());
    mOwned.push_back(kf);
}

TEST_F(KeyframeCts, OfFloatValue) {
    Keyframe* kf = Keyframe::ofFloat(0.0f, 9.0f);
    ASSERT_TRUE(kf->hasValue());
    FloatKeyframe* fk = dynamic_cast<FloatKeyframe*>(kf);
    ASSERT_NE(nullptr, fk);
    ASSERT_FLOAT_EQ(9.0f, fk->getFloatValue());
    mOwned.push_back(kf);
}

TEST_F(KeyframeCts, OfObject) {
    Keyframe* kf = Keyframe::ofObject(0.0f);
    ASSERT_FLOAT_EQ(0.0f, kf->getFraction());
    // Type/name only: reading the value crosses the variant ABI seam.
    ASSERT_EQ(Property::UNDEFINED, kf->getType());
    mOwned.push_back(kf);
}

TEST_F(KeyframeCts, GetType) {
    Keyframe* kf = Keyframe::ofFloat(0.0f);
    ASSERT_EQ(Property::FLOAT_TYPE, kf->getType());
    mOwned.push_back(kf);
}

TEST_F(KeyframeCts, Clone) {
    Keyframe* kf = Keyframe::ofFloat(0.25f, 5.f);
    Keyframe* clone = kf->clone();
    ASSERT_NE(kf, clone);
    ASSERT_FLOAT_EQ(kf->getFraction(), clone->getFraction());
    ASSERT_TRUE(clone->hasValue());
    delete clone;
    mOwned.push_back(kf);
}

TEST_F(KeyframeCts, SetInterpolator) {
    Keyframe* kf = Keyframe::ofFloat(0.0f);
    AccelerateInterpolator interpolator;
    kf->setInterpolator(&interpolator);
    ASSERT_EQ((const TimeInterpolator*) &interpolator, kf->getInterpolator());
    mOwned.push_back(kf);
}

// DEFERRED (ABI): setValue()/getValue() round-trip and the ofObject(value)
// content check — both cross the AnimateValue variant mangling seam
// (gnu++14 library vs gnu++17 tests).

}  // namespace
