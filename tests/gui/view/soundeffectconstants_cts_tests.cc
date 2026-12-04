// Port of AOSP CTS SoundEffectConstantsTest
// (cts/tests/tests/view/src/android/view/cts/SoundEffectConstantsTest.java).
//
// Translation note: AOSP throws IllegalArgumentException for an invalid
// direction; the port throws a raw const char* literal
// (src/gui/view/soundeffectconstants.cc), so the invalid-direction cases use
// EXPECT_ANY_THROW (any exception satisfies the "must throw" contract).
#include <gtest/gtest.h>
#include <cdroid.h>
#include <view/soundeffectconstants.h>
#include <view/view.h>

using namespace cdroid;

namespace {

class SoundEffectConstantsCts : public testing::Test {};

TEST_F(SoundEffectConstantsCts, testGetContantForFocusDirection) {
    EXPECT_EQ(SoundEffectConstants::NAVIGATION_RIGHT,
            SoundEffectConstants::getContantForFocusDirection(View::FOCUS_RIGHT));
    EXPECT_EQ(SoundEffectConstants::NAVIGATION_DOWN,
            SoundEffectConstants::getContantForFocusDirection(View::FOCUS_DOWN));
    EXPECT_EQ(SoundEffectConstants::NAVIGATION_LEFT,
            SoundEffectConstants::getContantForFocusDirection(View::FOCUS_LEFT));
    EXPECT_EQ(SoundEffectConstants::NAVIGATION_UP,
            SoundEffectConstants::getContantForFocusDirection(View::FOCUS_UP));

    EXPECT_EQ(SoundEffectConstants::NAVIGATION_DOWN,
            SoundEffectConstants::getContantForFocusDirection(View::FOCUS_FORWARD));

    EXPECT_EQ(SoundEffectConstants::NAVIGATION_UP,
            SoundEffectConstants::getContantForFocusDirection(View::FOCUS_BACKWARD));
}

TEST_F(SoundEffectConstantsCts, testGetContantForFocusDirectionInvalid) {
    EXPECT_ANY_THROW(SoundEffectConstants::getContantForFocusDirection(-1));
}

TEST_F(SoundEffectConstantsCts, testGetConstantForFocusDirection) {
    EXPECT_EQ(SoundEffectConstants::NAVIGATION_REPEAT_RIGHT,
            SoundEffectConstants::getConstantForFocusDirection(View::FOCUS_RIGHT,
                    true /* repeating */));
    EXPECT_EQ(SoundEffectConstants::NAVIGATION_REPEAT_DOWN,
            SoundEffectConstants::getConstantForFocusDirection(View::FOCUS_DOWN,
                    true /* repeating */));
    EXPECT_EQ(SoundEffectConstants::NAVIGATION_REPEAT_LEFT,
            SoundEffectConstants::getConstantForFocusDirection(View::FOCUS_LEFT,
                    true /* repeating */));
    EXPECT_EQ(SoundEffectConstants::NAVIGATION_REPEAT_UP,
            SoundEffectConstants::getConstantForFocusDirection(View::FOCUS_UP,
                    true /* repeating */));
    EXPECT_EQ(SoundEffectConstants::NAVIGATION_REPEAT_DOWN,
            SoundEffectConstants::getConstantForFocusDirection(View::FOCUS_FORWARD,
                    true /* repeating */));
    EXPECT_EQ(SoundEffectConstants::NAVIGATION_REPEAT_UP,
            SoundEffectConstants::getConstantForFocusDirection(View::FOCUS_BACKWARD,
                    true /* repeating */));
    EXPECT_EQ(SoundEffectConstants::NAVIGATION_RIGHT,
            SoundEffectConstants::getConstantForFocusDirection(View::FOCUS_RIGHT,
                    false /* repeating */));
    EXPECT_EQ(SoundEffectConstants::NAVIGATION_DOWN,
            SoundEffectConstants::getConstantForFocusDirection(View::FOCUS_DOWN,
                    false /* repeating */));
    EXPECT_EQ(SoundEffectConstants::NAVIGATION_LEFT,
            SoundEffectConstants::getConstantForFocusDirection(View::FOCUS_LEFT,
                    false /* repeating */));
    EXPECT_EQ(SoundEffectConstants::NAVIGATION_UP,
            SoundEffectConstants::getConstantForFocusDirection(View::FOCUS_UP,
                    false /* repeating */));
    EXPECT_EQ(SoundEffectConstants::NAVIGATION_DOWN,
            SoundEffectConstants::getConstantForFocusDirection(View::FOCUS_FORWARD,
                    false /* repeating */));
    EXPECT_EQ(SoundEffectConstants::NAVIGATION_UP,
            SoundEffectConstants::getConstantForFocusDirection(View::FOCUS_BACKWARD,
                    false /* repeating */));
}

TEST_F(SoundEffectConstantsCts, testGetConstantForFocusDirectionInvalid) {
    EXPECT_ANY_THROW(SoundEffectConstants::getConstantForFocusDirection(-1, true));
}

}  // namespace
