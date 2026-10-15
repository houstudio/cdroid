// Port of AOSP CTS MotionEvent_PointerPropertiesTest
// (cts/tests/tests/view/src/android/view/cts/MotionEvent_PointerPropertiesTest.java)
// plus the PointerProperties subset of the CTS MotionEventUtils helper.
// The port's PointerProperties is the namespace-level native struct with the
// same public id / toolType fields as the AOSP class.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <view/motionevent.h>

using namespace cdroid;

namespace {

// MotionEventUtils.PointerPropertiesBuilder (CTS helper).
class PointerPropertiesBuilder {
public:
    int id = 0;
    int toolType = 0;

    static PointerPropertiesBuilder withProperties(int id, int toolType) {
        PointerPropertiesBuilder builder;
        builder.id = id;
        builder.toolType = toolType;
        return builder;
    }

    PointerProperties build() {
        PointerProperties pointerProperties;
        pointerProperties.id = id;
        pointerProperties.toolType = toolType;
        return pointerProperties;
    }

    void verifyMatchesPointerProperties(const PointerProperties& that) {
        EXPECT_EQ(id, that.id) << "Pointer ID should be the same";
        EXPECT_EQ(toolType, that.toolType) << "Tool type should be the same";
    }
};

class MotionEventPointerPropertiesCts : public testing::Test {
protected:
    PointerPropertiesBuilder mBuilder;
    PointerProperties mPointerProperties;

    void SetUp() override {
        mBuilder = PointerPropertiesBuilder::withProperties(3, MotionEvent::TOOL_TYPE_MOUSE);
        mPointerProperties = mBuilder.build();
    }
};

TEST_F(MotionEventPointerPropertiesCts, testCreation) {
    mBuilder.verifyMatchesPointerProperties(mPointerProperties);
}

TEST_F(MotionEventPointerPropertiesCts, testCopyFrom) {
    PointerProperties pointerProperties;
    pointerProperties.copyFrom(mPointerProperties);
    mBuilder.verifyMatchesPointerProperties(pointerProperties);
}

TEST_F(MotionEventPointerPropertiesCts, testClear) {
    mPointerProperties.clear();
    PointerPropertiesBuilder::withProperties(MotionEvent::INVALID_POINTER_ID,
            MotionEvent::TOOL_TYPE_UNKNOWN).
            verifyMatchesPointerProperties(mPointerProperties);
}

}  // namespace
