// Port of AOSP CTS MotionEvent_PointerCoordsTest
// (cts/tests/tests/view/src/android/view/cts/MotionEvent_PointerCoordsTest.java)
// plus the PointerCoords subset of the CTS MotionEventUtils helper.
//
// Translation note: AOSP's MotionEvent.PointerCoords exposes named fields
// (x, y, pressure, ...) alongside getAxisValue(axis). The port's
// PointerCoords is the native-layout struct (bitfield + packed values), so
// the field face IS the axis-value face: builder writes and verifier reads
// both go through getAxisValue/setAxisValue for the same axis slots.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <view/motionevent.h>

using namespace cdroid;

namespace {

constexpr float DELTA = 0.01f;

// MotionEventUtils.PointerCoordsBuilder (CTS helper), pointer-coords subset.
class PointerCoordsBuilder {
public:
    float x = 0.f;
    float y = 0.f;
    float pressure = 1.0f;
    float size = 1.0f;
    float touchMajor = 0.f;
    float touchMinor = 0.f;
    float toolMajor = 0.f;
    float toolMinor = 0.f;
    float orientation = 0.f;
    float generic1 = 0.f;

    static PointerCoordsBuilder withCoords(float x, float y) {
        PointerCoordsBuilder builder;
        builder.x = x;
        builder.y = y;
        return builder;
    }

    PointerCoordsBuilder& withPressure(float pressure) {
        this->pressure = pressure;
        return *this;
    }

    PointerCoordsBuilder& withSize(float size) {
        this->size = size;
        return *this;
    }

    PointerCoordsBuilder& withTouch(float touchMajor, float touchMinor) {
        this->touchMajor = touchMajor;
        this->touchMinor = touchMinor;
        return *this;
    }

    PointerCoordsBuilder& withTool(float toolMajor, float toolMinor) {
        this->toolMajor = toolMajor;
        this->toolMinor = toolMinor;
        return *this;
    }

    PointerCoordsBuilder& withOrientation(float orientation) {
        this->orientation = orientation;
        return *this;
    }

    PointerCoordsBuilder& withGenericAxis1(float generic1) {
        this->generic1 = generic1;
        return *this;
    }

    PointerCoords build() {
        PointerCoords pointerCoords;
        pointerCoords.setAxisValue(MotionEvent::AXIS_X, x);
        pointerCoords.setAxisValue(MotionEvent::AXIS_Y, y);
        pointerCoords.setAxisValue(MotionEvent::AXIS_PRESSURE, pressure);
        pointerCoords.setAxisValue(MotionEvent::AXIS_SIZE, size);
        pointerCoords.setAxisValue(MotionEvent::AXIS_TOUCH_MAJOR, touchMajor);
        pointerCoords.setAxisValue(MotionEvent::AXIS_TOUCH_MINOR, touchMinor);
        pointerCoords.setAxisValue(MotionEvent::AXIS_TOOL_MAJOR, toolMajor);
        pointerCoords.setAxisValue(MotionEvent::AXIS_TOOL_MINOR, toolMinor);
        pointerCoords.setAxisValue(MotionEvent::AXIS_ORIENTATION, orientation);
        pointerCoords.setAxisValue(MotionEvent::AXIS_GENERIC_1, generic1);
        return pointerCoords;
    }

    void verifyMatchesPointerCoords(const PointerCoords& that) {
        EXPECT_NEAR(x, that.getAxisValue(MotionEvent::AXIS_X), DELTA)
                << "X coordinates should be the same";
        EXPECT_NEAR(y, that.getAxisValue(MotionEvent::AXIS_Y), DELTA)
                << "Y coordinates should be the same";
        EXPECT_NEAR(pressure, that.getAxisValue(MotionEvent::AXIS_PRESSURE), DELTA)
                << "Pressure should be the same";
        EXPECT_NEAR(size, that.getAxisValue(MotionEvent::AXIS_SIZE), DELTA)
                << "Size should be the same";
        EXPECT_NEAR(touchMajor, that.getAxisValue(MotionEvent::AXIS_TOUCH_MAJOR), DELTA)
                << "Touch major should be the same";
        EXPECT_NEAR(touchMinor, that.getAxisValue(MotionEvent::AXIS_TOUCH_MINOR), DELTA)
                << "Touch minor should be the same";
        EXPECT_NEAR(toolMajor, that.getAxisValue(MotionEvent::AXIS_TOOL_MAJOR), DELTA)
                << "Tool major should be the same";
        EXPECT_NEAR(toolMinor, that.getAxisValue(MotionEvent::AXIS_TOOL_MINOR), DELTA)
                << "Tool minor should be the same";
        EXPECT_NEAR(orientation, that.getAxisValue(MotionEvent::AXIS_ORIENTATION), DELTA)
                << "Orientation should be the same";
        EXPECT_NEAR(generic1, that.getAxisValue(MotionEvent::AXIS_GENERIC_1), DELTA)
                << "Generic axis 1 should be the same";
    }
};

PointerCoordsBuilder withCoords(float x, float y) {
    return PointerCoordsBuilder::withCoords(x, y);
}

class MotionEventPointerCoordsCts : public testing::Test {
protected:
    PointerCoordsBuilder mBuilder;
    PointerCoords mPointerCoords;

    void SetUp() override {
        mBuilder = withCoords(10.0f, 20.0f).withPressure(1.2f).withSize(2.0f)
                .withTool(1.2f, 1.4f).withTouch(3.0f, 2.4f).withGenericAxis1(4.4f);
        mPointerCoords = mBuilder.build();
    }
};

TEST_F(MotionEventPointerCoordsCts, testCreation) {
    mBuilder.verifyMatchesPointerCoords(mPointerCoords);
}

TEST_F(MotionEventPointerCoordsCts, testAxesModifications) {
    // Change value of X
    mPointerCoords.setAxisValue(MotionEvent::AXIS_X, 15.0f);
    withCoords(15.0f, 20.0f).withPressure(1.2f).withSize(2.0f).withTool(1.2f, 1.4f).
            withTouch(3.0f, 2.4f).withGenericAxis1(4.4f).verifyMatchesPointerCoords(
            mPointerCoords);

    // Change value of Y
    mPointerCoords.setAxisValue(MotionEvent::AXIS_Y, 25.0f);
    withCoords(15.0f, 25.0f).withPressure(1.2f).withSize(2.0f).withTool(1.2f, 1.4f).
            withTouch(3.0f, 2.4f).withGenericAxis1(4.4f).verifyMatchesPointerCoords(
            mPointerCoords);

    // Change value of pressure
    mPointerCoords.setAxisValue(MotionEvent::AXIS_PRESSURE, 2.2f);
    withCoords(15.0f, 25.0f).withPressure(2.2f).withSize(2.0f).withTool(1.2f, 1.4f).
            withTouch(3.0f, 2.4f).withGenericAxis1(4.4f).verifyMatchesPointerCoords(
            mPointerCoords);

    // Change value of size
    mPointerCoords.setAxisValue(MotionEvent::AXIS_SIZE, 10.0f);
    withCoords(15.0f, 25.0f).withPressure(2.2f).withSize(10.0f).withTool(1.2f, 1.4f).
            withTouch(3.0f, 2.4f).withGenericAxis1(4.4f).verifyMatchesPointerCoords(
            mPointerCoords);

    // Change value of tool major
    mPointerCoords.setAxisValue(MotionEvent::AXIS_TOOL_MAJOR, 7.0f);
    withCoords(15.0f, 25.0f).withPressure(2.2f).withSize(10.0f).withTool(7.0f, 1.4f).
            withTouch(3.0f, 2.4f).withGenericAxis1(4.4f).verifyMatchesPointerCoords(
            mPointerCoords);

    // Change value of tool minor
    mPointerCoords.setAxisValue(MotionEvent::AXIS_TOOL_MINOR, 2.0f);
    withCoords(15.0f, 25.0f).withPressure(2.2f).withSize(10.0f).withTool(7.0f, 2.0f).
            withTouch(3.0f, 2.4f).withGenericAxis1(4.4f).verifyMatchesPointerCoords(
            mPointerCoords);

    // Change value of touch major
    mPointerCoords.setAxisValue(MotionEvent::AXIS_TOUCH_MAJOR, 5.0f);
    withCoords(15.0f, 25.0f).withPressure(2.2f).withSize(10.0f).withTool(7.0f, 2.0f).
            withTouch(5.0f, 2.4f).withGenericAxis1(4.4f).verifyMatchesPointerCoords(
            mPointerCoords);

    // Change value of touch minor
    mPointerCoords.setAxisValue(MotionEvent::AXIS_TOUCH_MINOR, 2.1f);
    withCoords(15.0f, 25.0f).withPressure(2.2f).withSize(10.0f).withTool(7.0f, 2.0f).
            withTouch(5.0f, 2.1f).withGenericAxis1(4.4f).verifyMatchesPointerCoords(
            mPointerCoords);

    // Change value of generic axis 1
    mPointerCoords.setAxisValue(MotionEvent::AXIS_GENERIC_1, 4.6f);
    withCoords(15.0f, 25.0f).withPressure(2.2f).withSize(10.0f).withTool(7.0f, 2.0f)
            .withTouch(5.0f, 2.1f).withGenericAxis1(4.6f).verifyMatchesPointerCoords(
            mPointerCoords);
}

TEST_F(MotionEventPointerCoordsCts, testCopyFrom) {
    PointerCoords pointerCoords;
    pointerCoords.copyFrom(mPointerCoords);
    mBuilder.verifyMatchesPointerCoords(pointerCoords);
}

TEST_F(MotionEventPointerCoordsCts, testClear) {
    mPointerCoords.clear();
    withCoords(0.0f, 0.0f).withPressure(0.0f).withSize(0.0f).withTool(0.0f, 0.0f).
            withTouch(0.0f, 0.0f).withGenericAxis1(0.0f).verifyMatchesPointerCoords(
            mPointerCoords);
}

}  // namespace
