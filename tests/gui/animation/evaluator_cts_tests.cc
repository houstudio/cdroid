// Port of AOSP CTS EvaluatorTest (android-12) — the evaluator surface.
//
// The port has no Float/Int/FloatArray/IntArray evaluator classes: scalar
// interpolation lives in the typed keyframe paths (IntKeyframes::getIntValue
// / FloatKeyframes::getFloatValue), and array evaluators are absent by
// design (typeevaluators.h header note).
//
// ABI note: the direct evaluator entry points (ArgbEvaluator,
// RectEvaluator, PointFEvaluator) all take AnimateValue& — a nonstd variant
// that is its own implementation at the library's gnu++14 and aliases
// std::variant at this target's gnu++17, so their symbols mangle differently
// across the seam and cannot be CALLED from here (link failure). Those cases
// are DEFERRED until the library and tests share a dialect; the scalar
// lerp contract is covered through the typed KeyframeSet surface below.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <guienvironment.h>
#include <animation/keyframeset.h>

using namespace cdroid;

namespace {

constexpr float EPSILON = 0.001f;

class EvaluatorCts : public testing::Test {
protected:
    void TearDown() override { pumpFor(50); }
};

// AOSP testFloatEvaluator — at the port's seam: FloatKeyframes lerp.
TEST_F(EvaluatorCts, FloatInterpolationThroughKeyframeSet) {
    FloatKeyframeSet* floats = dynamic_cast<FloatKeyframeSet*>(
            KeyframeSet::ofFloat({0.f, 1.f}));
    ASSERT_NE(nullptr, floats);
    ASSERT_NEAR(0.f, floats->getFloatValue(0.f), EPSILON);
    ASSERT_NEAR(.5f, floats->getFloatValue(.5f), EPSILON);
    ASSERT_NEAR(1.f, floats->getFloatValue(1.f), EPSILON);
    delete floats;
}

// AOSP testIntEvaluator — at the port's seam: IntKeyframes lerp.
TEST_F(EvaluatorCts, IntInterpolationThroughKeyframeSet) {
    IntKeyframeSet* ints = dynamic_cast<IntKeyframeSet*>(
            KeyframeSet::ofInt({0, 100}));
    ASSERT_NE(nullptr, ints);
    ASSERT_EQ(0, ints->getIntValue(0.f));
    ASSERT_EQ(50, ints->getIntValue(.5f));
    ASSERT_EQ(100, ints->getIntValue(1.f));
    delete ints;
}

// Three-keyframe variant: AOSP spaces keyframes evenly (fractions 0/.5/1),
// so the middle VALUE pins the midpoint and quarters hit the half-lerps.
TEST_F(EvaluatorCts, FloatInterpolationThreeKeyframes) {
    FloatKeyframeSet* floats = dynamic_cast<FloatKeyframeSet*>(
            KeyframeSet::ofFloat({0.f, .25f, 1.f}));
    ASSERT_NE(nullptr, floats);
    ASSERT_NEAR(.125f, floats->getFloatValue(.25f), EPSILON);  // half of 0->.25
    ASSERT_NEAR(.25f, floats->getFloatValue(.5f), EPSILON);    // keyframe 1
    ASSERT_NEAR(.625f, floats->getFloatValue(.75f), EPSILON);  // half of .25->1
    ASSERT_NEAR(1.f, floats->getFloatValue(1.f), EPSILON);
    delete floats;
}

// DEFERRED (ABI): ArgbEvaluator channel math — the entry point takes
// AnimateValue& (variant-mangled differently at gnu++14 vs gnu++17).
// DEFERRED (ABI): RectEvaluator / PointFEvaluator lerp + out-object reuse.
// DEFERRED (design): FloatArrayEvaluator / IntArrayEvaluator / MatrixEvaluator
// are deliberately absent (typeevaluators.h note).

}  // namespace
