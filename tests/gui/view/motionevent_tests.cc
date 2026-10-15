// Ported from AOSP CTS MotionEventTest.java (android.view.MotionEvent) — core logic subset.
//
// CDROID adaptation:
//  - obtain(6-arg) maps directly. getAction() in CTS returns raw mAction; for single-pointer
//    events that equals getActionMasked(), used here.
//  - getPressure/getSize/getRawX/getRawY: CDROID exposes these via getAxisValue/raw offset, not as
//    direct getters — the obtain-basic case uses only the directly-available getters.
//  - parcel/transform/PointerCoords/PointerProperties/historical: heavy/matrix-coupled, skipped.
//
// Original: cts/tests/tests/view/src/android/view/cts/MotionEventTest.java (Apache 2.0)
#include <gtest/gtest.h>
#include <view/motionevent.h>
#include <view/keyevent.h>
#include <core/inputdevice.h>
#include <core/systemclock.h>
#include <text/textutils.h>
#include <sstream>
#include <set>
#include <vector>

using namespace cdroid;

namespace {
constexpr int64_t DOWN_TIME = 1000;
constexpr int64_t EVENT_TIME = 1000;
constexpr float X = 3.0f;
constexpr float Y = 4.0f;
constexpr int META_STATE = 1;  // KeyEvent.META_SHIFT_ON
}

TEST(CtsMotionEventTest, testObtainBasic) {
    MotionEvent* e = MotionEvent::obtain(DOWN_TIME, EVENT_TIME, MotionEvent::ACTION_DOWN, X, Y, META_STATE);
    EXPECT_NE(nullptr, e);
    EXPECT_EQ(DOWN_TIME, e->getDownTime());
    EXPECT_EQ(EVENT_TIME, e->getEventTime());
    EXPECT_EQ(MotionEvent::ACTION_DOWN, e->getActionMasked());
    EXPECT_FLOAT_EQ(X, e->getX());
    EXPECT_FLOAT_EQ(Y, e->getY());
    EXPECT_EQ(0, e->getEdgeFlags());
    EXPECT_FLOAT_EQ(1.0f, e->getXPrecision());
    EXPECT_FLOAT_EQ(1.0f, e->getYPrecision());
    e->recycle();
}

TEST(CtsMotionEventTest, testAccessAction) {
    MotionEvent* e = MotionEvent::obtain(DOWN_TIME, EVENT_TIME, MotionEvent::ACTION_MOVE, X, Y, META_STATE);
    EXPECT_EQ(MotionEvent::ACTION_MOVE, e->getActionMasked());
    e->setAction(MotionEvent::ACTION_UP);
    EXPECT_EQ(MotionEvent::ACTION_UP, e->getActionMasked());
    e->setAction(MotionEvent::ACTION_CANCEL);
    EXPECT_EQ(MotionEvent::ACTION_CANCEL, e->getActionMasked());
    e->setAction(MotionEvent::ACTION_DOWN);
    EXPECT_EQ(MotionEvent::ACTION_DOWN, e->getActionMasked());
    e->recycle();
}

// CDROID known bug (system-side, deferred): setLocation(x,y) does not affect getX()/getY()
// (getX reads pointer-coords AXIS_X; setLocation sets a separate location field). CTS
// setLocation is absolute and changes getX. Left ENABLED as a failing regression target.
TEST(CtsMotionEventTest, testSetLocation) {
    MotionEvent* e = MotionEvent::obtain(DOWN_TIME, EVENT_TIME, MotionEvent::ACTION_MOVE, X, Y, META_STATE);
    EXPECT_FLOAT_EQ(X, e->getX());
    EXPECT_FLOAT_EQ(Y, e->getY());
    // CTS sets source to SOURCE_TOUCHSCREEN (a POINTER-class source) before setLocation: only
    // pointer-source events apply the window offset, so shouldDisregardOffset() must be false
    // for setLocation (which goes through offsetLocation) to affect getX/getY. obtain(6-arg)
    // leaves source=0 (UNKNOWN, non-pointer) where offset is disregarded — matching Android.
    e->setSource(InputDevice::SOURCE_TOUCHSCREEN);
    e->setLocation(0.0f, 0.0f);
    EXPECT_FLOAT_EQ(0.0f, e->getX());
    EXPECT_FLOAT_EQ(0.0f, e->getY());
    e->setLocation(2.0f, 2.0f);
    EXPECT_FLOAT_EQ(2.0f, e->getX());
    EXPECT_FLOAT_EQ(2.0f, e->getY());
    e->recycle();
}

TEST(CtsMotionEventTest, testAccessEdgeFlags) {
    MotionEvent* e = MotionEvent::obtain(DOWN_TIME, EVENT_TIME, MotionEvent::ACTION_DOWN, X, Y, META_STATE);
    EXPECT_EQ(0, e->getEdgeFlags());
    e->setEdgeFlags(10);
    EXPECT_EQ(10, e->getEdgeFlags());
    e->recycle();
}

TEST(CtsMotionEventTest, testRecycle) {
    MotionEvent* e = MotionEvent::obtain(DOWN_TIME, EVENT_TIME, MotionEvent::ACTION_MOVE, X, Y, META_STATE);
    EXPECT_EQ(0u, e->getHistorySize());
    e->recycle();
    // CDROID does not throw on double-recycle (no Java RuntimeException); just don't crash.
    SUCCEED();
}

// =============================================================================
// AOSP CTS MotionEventTest.java port — the remaining CTS cases.
// Source: cts/tests/tests/view/src/android/view/cts/MotionEventTest.java (Apache 2.0)
//
// CDROID mappings:
//  - PointerCoords/PointerProperties are cdroid::-scope structs (not nested in
//    MotionEvent); field access goes through getAxisValue/setAxisValue.
//  - Java's per-field no-index getters (getPressure(), getHistoricalX(pos), ...)
//    map to the explicit (0)- / (0, pos)-indexed overloads.
//  - MotionEvent.obtain(12-field) has no CDROID form — the 14-field obtain is
//    used with source=0/displayId=0 (android-36 delegates with
//    SOURCE_CLASS_UNKNOWN == 0); no asserted field differs.
//  - MotionEventUtils (PointerCoordsBuilder / PointerPropertiesBuilder /
//    withCoords / withProperties) is ported as local classes below.
//  - Matrix (transform test) maps to the transform(const Cairo::Matrix&) face;
//    Cairo::Matrix().rotate(radians) == Matrix.setRotate(degrees).
//
// Framework gaps recorded as GTEST_SKIP cases with android-36 signatures:
// FLAG_CANCELED, the Parcel faces, the Java-null-check face, the deprecated
// int[]-pointerIds obtain, and the ctsview_jni native-converter faces.
// =============================================================================

namespace {

constexpr int64_t NS_PER_MS = 1000000;
constexpr float X_3F                = 3.0f;
constexpr float Y_4F                = 4.0f;
// CTS META_STATE == KeyEvent.META_SHIFT_ON — the legacy block at the top of
// this file already defines META_STATE with exactly that value (1); reuse it.
constexpr float PRESSURE_1F         = 1.0f;
constexpr float SIZE_1F             = 1.0f;
constexpr float X_PRECISION_3F      = 3.0f;
constexpr float Y_PRECISION_4F      = 4.0f;
constexpr int   DEVICE_ID_1         = 1;
constexpr int   EDGE_FLAGS          = MotionEvent::EDGE_TOP;
constexpr float DELTA               = 0.01f;
constexpr float RAW_COORD_TOLERANCE = 0.001f;

// --- MotionEventUtils.PointerPropertiesBuilder (helpers as local classes) ---
class PointerPropertiesBuilder {
public:
    int id = 0;
    int toolType = MotionEvent::TOOL_TYPE_FINGER;

    PointerProperties build() const {
        PointerProperties pointerProperties;
        pointerProperties.id = id;
        pointerProperties.toolType = toolType;
        return pointerProperties;
    }

    void verifyMatches(MotionEvent* that, int pointerIndex) const {
        EXPECT_EQ(id, that->getPointerId(pointerIndex));
        EXPECT_EQ(toolType, that->getToolType(pointerIndex));
    }

    void verifyMatchesPointerProperties(const PointerProperties& that) const {
        EXPECT_EQ(id, that.id);
        EXPECT_EQ(toolType, that.toolType);
    }

    void verifyMatchesPointerProperties(MotionEvent* motionEvent, int pointerIndex) const {
        PointerProperties that;
        motionEvent->getPointerProperties(pointerIndex, that);
        verifyMatchesPointerProperties(that);
    }
};

PointerPropertiesBuilder withProperties(int id, int toolType) {
    PointerPropertiesBuilder builder;
    builder.id = id;
    builder.toolType = toolType;
    return builder;
}

// --- MotionEventUtils.PointerCoordsBuilder ---
// CDROID PointerCoords packs fields into axis bits/values; the Java public
// fields map 1:1 onto the AXIS_* setters/getters.
class PointerCoordsBuilder {
public:
    float x = 0.0f;
    float y = 0.0f;
    float pressure = 1.0f;
    float size = 1.0f;
    float touchMajor = 0.0f;
    float touchMinor = 0.0f;
    float toolMajor = 0.0f;
    float toolMinor = 0.0f;
    float orientation = 0.0f;
    float generic1 = 0.0f;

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

    PointerCoords build() const {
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

    void verifyMatches(MotionEvent* that) const {
        EXPECT_NEAR(x, that->getX(), DELTA);
        EXPECT_NEAR(x, that->getAxisValue(MotionEvent::AXIS_X), DELTA);

        EXPECT_NEAR(y, that->getY(), DELTA);
        EXPECT_NEAR(y, that->getAxisValue(MotionEvent::AXIS_Y), DELTA);

        EXPECT_NEAR(pressure, that->getPressure(0), DELTA);
        EXPECT_NEAR(pressure, that->getAxisValue(MotionEvent::AXIS_PRESSURE), DELTA);

        EXPECT_NEAR(size, that->getSize(0), DELTA);
        EXPECT_NEAR(size, that->getAxisValue(MotionEvent::AXIS_SIZE), DELTA);

        EXPECT_NEAR(touchMajor, that->getTouchMajor(0), DELTA);
        EXPECT_NEAR(touchMajor, that->getAxisValue(MotionEvent::AXIS_TOUCH_MAJOR), DELTA);

        EXPECT_NEAR(touchMinor, that->getTouchMinor(0), DELTA);
        EXPECT_NEAR(touchMinor, that->getAxisValue(MotionEvent::AXIS_TOUCH_MINOR), DELTA);

        EXPECT_NEAR(toolMajor, that->getToolMajor(0), DELTA);
        EXPECT_NEAR(toolMajor, that->getAxisValue(MotionEvent::AXIS_TOOL_MAJOR), DELTA);

        EXPECT_NEAR(toolMinor, that->getToolMinor(0), DELTA);
        EXPECT_NEAR(toolMinor, that->getAxisValue(MotionEvent::AXIS_TOOL_MINOR), DELTA);

        EXPECT_NEAR(orientation, that->getOrientation(0), DELTA);
        EXPECT_NEAR(orientation, that->getAxisValue(MotionEvent::AXIS_ORIENTATION), DELTA);

        EXPECT_NEAR(generic1, that->getAxisValue(MotionEvent::AXIS_GENERIC_1), DELTA);
    }

    void verifyMatches(MotionEvent* that, int pointerIndex) const {
        EXPECT_NEAR(x, that->getX(pointerIndex), DELTA);
        EXPECT_NEAR(x, that->getAxisValue(MotionEvent::AXIS_X, pointerIndex), DELTA);

        EXPECT_NEAR(y, that->getY(pointerIndex), DELTA);
        EXPECT_NEAR(y, that->getAxisValue(MotionEvent::AXIS_Y, pointerIndex), DELTA);

        EXPECT_NEAR(pressure, that->getPressure(pointerIndex), DELTA);
        EXPECT_NEAR(pressure, that->getAxisValue(MotionEvent::AXIS_PRESSURE, pointerIndex), DELTA);

        EXPECT_NEAR(size, that->getSize(pointerIndex), DELTA);
        EXPECT_NEAR(size, that->getAxisValue(MotionEvent::AXIS_SIZE, pointerIndex), DELTA);

        EXPECT_NEAR(touchMajor, that->getTouchMajor(pointerIndex), DELTA);
        EXPECT_NEAR(touchMajor, that->getAxisValue(MotionEvent::AXIS_TOUCH_MAJOR, pointerIndex), DELTA);

        EXPECT_NEAR(touchMinor, that->getTouchMinor(pointerIndex), DELTA);
        EXPECT_NEAR(touchMinor, that->getAxisValue(MotionEvent::AXIS_TOUCH_MINOR, pointerIndex), DELTA);

        EXPECT_NEAR(toolMajor, that->getToolMajor(pointerIndex), DELTA);
        EXPECT_NEAR(toolMajor, that->getAxisValue(MotionEvent::AXIS_TOOL_MAJOR, pointerIndex), DELTA);

        EXPECT_NEAR(toolMinor, that->getToolMinor(pointerIndex), DELTA);
        EXPECT_NEAR(toolMinor, that->getAxisValue(MotionEvent::AXIS_TOOL_MINOR, pointerIndex), DELTA);

        EXPECT_NEAR(orientation, that->getOrientation(pointerIndex), DELTA);
        EXPECT_NEAR(orientation, that->getAxisValue(MotionEvent::AXIS_ORIENTATION, pointerIndex), DELTA);

        EXPECT_NEAR(generic1, that->getAxisValue(MotionEvent::AXIS_GENERIC_1, pointerIndex), DELTA);
    }

    void verifyMatchesHistorical(MotionEvent* that, int pos) const {
        EXPECT_NEAR(x, that->getHistoricalX(0, pos), DELTA);
        EXPECT_NEAR(x, that->getHistoricalAxisValue(MotionEvent::AXIS_X, 0, pos), DELTA);

        EXPECT_NEAR(y, that->getHistoricalY(0, pos), DELTA);
        EXPECT_NEAR(y, that->getHistoricalAxisValue(MotionEvent::AXIS_Y, 0, pos), DELTA);

        EXPECT_NEAR(pressure, that->getHistoricalPressure(0, pos), DELTA);
        EXPECT_NEAR(pressure, that->getHistoricalAxisValue(MotionEvent::AXIS_PRESSURE, 0, pos), DELTA);

        EXPECT_NEAR(size, that->getHistoricalSize(0, pos), DELTA);
        EXPECT_NEAR(size, that->getHistoricalAxisValue(MotionEvent::AXIS_SIZE, 0, pos), DELTA);

        EXPECT_NEAR(touchMajor, that->getHistoricalTouchMajor(0, pos), DELTA);
        EXPECT_NEAR(touchMajor, that->getHistoricalAxisValue(MotionEvent::AXIS_TOUCH_MAJOR, 0, pos), DELTA);

        EXPECT_NEAR(touchMinor, that->getHistoricalTouchMinor(0, pos), DELTA);
        EXPECT_NEAR(touchMinor, that->getHistoricalAxisValue(MotionEvent::AXIS_TOUCH_MINOR, 0, pos), DELTA);

        EXPECT_NEAR(toolMajor, that->getHistoricalToolMajor(0, pos), DELTA);
        EXPECT_NEAR(toolMajor, that->getHistoricalAxisValue(MotionEvent::AXIS_TOOL_MAJOR, 0, pos), DELTA);

        EXPECT_NEAR(toolMinor, that->getHistoricalToolMinor(0, pos), DELTA);
        EXPECT_NEAR(toolMinor, that->getHistoricalAxisValue(MotionEvent::AXIS_TOOL_MINOR, 0, pos), DELTA);

        EXPECT_NEAR(orientation, that->getHistoricalOrientation(0, pos), DELTA);
        EXPECT_NEAR(orientation, that->getHistoricalAxisValue(MotionEvent::AXIS_ORIENTATION, 0, pos), DELTA);

        EXPECT_NEAR(generic1, that->getHistoricalAxisValue(MotionEvent::AXIS_GENERIC_1, 0, pos), DELTA);
    }

    void verifyMatchesHistorical(MotionEvent* that, int pointerIndex, int pos) const {
        EXPECT_NEAR(x, that->getHistoricalX(pointerIndex, pos), DELTA);
        EXPECT_NEAR(x, that->getHistoricalAxisValue(MotionEvent::AXIS_X, pointerIndex, pos), DELTA);

        EXPECT_NEAR(y, that->getHistoricalY(pointerIndex, pos), DELTA);
        EXPECT_NEAR(y, that->getHistoricalAxisValue(MotionEvent::AXIS_Y, pointerIndex, pos), DELTA);

        EXPECT_NEAR(pressure, that->getHistoricalPressure(pointerIndex, pos), DELTA);
        EXPECT_NEAR(pressure, that->getHistoricalAxisValue(MotionEvent::AXIS_PRESSURE, pointerIndex, pos), DELTA);

        EXPECT_NEAR(size, that->getHistoricalSize(pointerIndex, pos), DELTA);
        EXPECT_NEAR(size, that->getHistoricalAxisValue(MotionEvent::AXIS_SIZE, pointerIndex, pos), DELTA);

        EXPECT_NEAR(touchMajor, that->getHistoricalTouchMajor(pointerIndex, pos), DELTA);
        EXPECT_NEAR(touchMajor, that->getHistoricalAxisValue(MotionEvent::AXIS_TOUCH_MAJOR, pointerIndex, pos), DELTA);

        EXPECT_NEAR(touchMinor, that->getHistoricalTouchMinor(pointerIndex, pos), DELTA);
        EXPECT_NEAR(touchMinor, that->getHistoricalAxisValue(MotionEvent::AXIS_TOUCH_MINOR, pointerIndex, pos), DELTA);

        EXPECT_NEAR(toolMajor, that->getHistoricalToolMajor(pointerIndex, pos), DELTA);
        EXPECT_NEAR(toolMajor, that->getHistoricalAxisValue(MotionEvent::AXIS_TOOL_MAJOR, pointerIndex, pos), DELTA);

        EXPECT_NEAR(toolMinor, that->getHistoricalToolMinor(pointerIndex, pos), DELTA);
        EXPECT_NEAR(toolMinor, that->getHistoricalAxisValue(MotionEvent::AXIS_TOOL_MINOR, pointerIndex, pos), DELTA);

        EXPECT_NEAR(orientation, that->getHistoricalOrientation(pointerIndex, pos), DELTA);
        EXPECT_NEAR(orientation, that->getHistoricalAxisValue(MotionEvent::AXIS_ORIENTATION, pointerIndex, pos), DELTA);

        EXPECT_NEAR(generic1, that->getHistoricalAxisValue(MotionEvent::AXIS_GENERIC_1, pointerIndex, pos), DELTA);
    }

    void verifyMatchesPointerCoords(const PointerCoords& that) const {
        EXPECT_NEAR(x, that.getX(), DELTA);
        EXPECT_NEAR(x, that.getAxisValue(MotionEvent::AXIS_X), DELTA);

        EXPECT_NEAR(y, that.getY(), DELTA);
        EXPECT_NEAR(y, that.getAxisValue(MotionEvent::AXIS_Y), DELTA);

        EXPECT_NEAR(pressure, that.getAxisValue(MotionEvent::AXIS_PRESSURE), DELTA);

        EXPECT_NEAR(size, that.getAxisValue(MotionEvent::AXIS_SIZE), DELTA);

        EXPECT_NEAR(touchMajor, that.getAxisValue(MotionEvent::AXIS_TOUCH_MAJOR), DELTA);

        EXPECT_NEAR(touchMinor, that.getAxisValue(MotionEvent::AXIS_TOUCH_MINOR), DELTA);

        EXPECT_NEAR(toolMajor, that.getAxisValue(MotionEvent::AXIS_TOOL_MAJOR), DELTA);

        EXPECT_NEAR(toolMinor, that.getAxisValue(MotionEvent::AXIS_TOOL_MINOR), DELTA);

        EXPECT_NEAR(orientation, that.getAxisValue(MotionEvent::AXIS_ORIENTATION), DELTA);

        EXPECT_NEAR(generic1, that.getAxisValue(MotionEvent::AXIS_GENERIC_1), DELTA);
    }

    void verifyMatchesPointerCoords(MotionEvent* motionEvent, int pointerIndex) const {
        PointerCoords that;
        motionEvent->getPointerCoords(pointerIndex, that);
        verifyMatchesPointerCoords(that);
    }

    void verifyMatchesHistoricalPointerCoords(MotionEvent* motionEvent, int pointerIndex, int pos) const {
        PointerCoords that;
        motionEvent->getHistoricalPointerCoords(pointerIndex, pos, that);
        verifyMatchesPointerCoords(that);
    }
};

PointerCoordsBuilder withCoords(float x, float y) {
    PointerCoordsBuilder builder;
    builder.x = x;
    builder.y = y;
    return builder;
}

void verifyCurrentPointerData(MotionEvent* motionEvent,
        const PointerPropertiesBuilder* pointerPropertiesBuilders,
        const PointerCoordsBuilder* pointerCoordsBuilders) {
    ASSERT_NE(nullptr, motionEvent);
    const size_t pointerCount = motionEvent->getPointerCount();
    ASSERT_EQ(pointerCount, (size_t) 2);

    // Test that we have the expected data fetched via MotionEvent.getPointerCoords API
    for (size_t i = 0; i < pointerCount; i++) {
        pointerCoordsBuilders[i].verifyMatchesPointerCoords(motionEvent, (int) i);
    }

    // Test that we have the expected data fetched via per-field MotionEvent getter APIs
    for (size_t i = 0; i < pointerCount; i++) {
        pointerCoordsBuilders[i].verifyMatches(motionEvent, (int) i);
    }

    // Test that we have the expected data fetched via MotionEvent.getPointerProperties API
    for (size_t i = 0; i < pointerCount; i++) {
        pointerPropertiesBuilders[i].verifyMatchesPointerProperties(motionEvent, (int) i);
    }

    // Test that we have the expected data fetched via per-field MotionEvent getter APIs
    for (size_t i = 0; i < pointerCount; i++) {
        pointerPropertiesBuilders[i].verifyMatches(motionEvent, (int) i);
    }
}

void verifyHistoricalPointerData(MotionEvent* motionEvent,
        const PointerCoordsBuilder* pointerCoordsBuilders, int pos) {
    ASSERT_NE(nullptr, motionEvent);
    const size_t pointerCount = motionEvent->getPointerCount();
    ASSERT_EQ(pointerCount, (size_t) 2);

    // Test that we have the expected data fetched via getHistoricalPointerCoords
    for (size_t i = 0; i < pointerCount; i++) {
        pointerCoordsBuilders[i].verifyMatchesHistoricalPointerCoords(motionEvent, (int) i, pos);
    }

    // Test that we have the expected data fetched via per-field getter APIs
    for (size_t i = 0; i < pointerCount; i++) {
        pointerCoordsBuilders[i].verifyMatchesHistorical(motionEvent, (int) i, pos);
    }
}

}  // namespace

class MotionEventCtsTest : public testing::Test {
protected:
    MotionEvent* mMotionEvent1 = nullptr;
    MotionEvent* mMotionEvent2 = nullptr;
    MotionEvent* mMotionEventDynamic = nullptr;
    int64_t mDownTime = 0;
    int64_t mEventTime = 0;
    int64_t mEventTimeNano = 0;

    void SetUp() override {
        mDownTime = SystemClock::uptimeMillis();
        mEventTime = SystemClock::uptimeMillis();
        mEventTimeNano = mEventTime * NS_PER_MS;
        mMotionEvent1 = MotionEvent::obtain(mDownTime, mEventTime,
                MotionEvent::ACTION_MOVE, X_3F, Y_4F, META_STATE);
        mMotionEvent2 = MotionEvent::obtain(mDownTime, mEventTime,
                MotionEvent::ACTION_MOVE, X_3F, Y_4F, PRESSURE_1F, SIZE_1F, META_STATE,
                X_PRECISION_3F, Y_PRECISION_4F, DEVICE_ID_1, EDGE_FLAGS, 0 /*source*/, 0 /*displayId*/);
    }

    void TearDown() override {
        if (nullptr != mMotionEvent1) {
            mMotionEvent1->recycle();
        }
        if (nullptr != mMotionEvent2) {
            mMotionEvent2->recycle();
        }
        if (nullptr != mMotionEventDynamic) {
            mMotionEventDynamic->recycle();
        }
    }
};

TEST_F(MotionEventCtsTest, testObtainFromMotionEvent) {
    mMotionEventDynamic = MotionEvent::obtain(*mMotionEvent2);
    ASSERT_NE(nullptr, mMotionEventDynamic);
    EXPECT_EQ(mMotionEvent2->getDownTime(), mMotionEventDynamic->getDownTime());
    EXPECT_EQ(mMotionEvent2->getEventTime(), mMotionEventDynamic->getEventTime());
    EXPECT_EQ(mMotionEvent2->getEventTimeNanos(), mMotionEventDynamic->getEventTimeNanos());
    EXPECT_EQ(mMotionEvent2->getAction(), mMotionEventDynamic->getAction());
    EXPECT_NEAR(mMotionEvent2->getX(), mMotionEventDynamic->getX(), DELTA);
    EXPECT_NEAR(mMotionEvent2->getY(), mMotionEventDynamic->getY(), DELTA);
    EXPECT_NEAR(mMotionEvent2->getX(), mMotionEventDynamic->getRawX(), DELTA);
    EXPECT_NEAR(mMotionEvent2->getY(), mMotionEventDynamic->getRawY(), DELTA);
    EXPECT_EQ(mMotionEvent2->getMetaState(), mMotionEventDynamic->getMetaState());
    EXPECT_EQ(mMotionEvent2->getDeviceId(), mMotionEventDynamic->getDeviceId());
    EXPECT_EQ(mMotionEvent2->getEdgeFlags(), mMotionEventDynamic->getEdgeFlags());
    EXPECT_NEAR(mMotionEvent2->getPressure(0), mMotionEventDynamic->getPressure(0), DELTA);
    EXPECT_NEAR(mMotionEvent2->getSize(0), mMotionEventDynamic->getSize(0), DELTA);
    EXPECT_NEAR(mMotionEvent2->getXPrecision(), mMotionEventDynamic->getXPrecision(), DELTA);
    EXPECT_NEAR(mMotionEvent2->getYPrecision(), mMotionEventDynamic->getYPrecision(), DELTA);
}

TEST_F(MotionEventCtsTest, testObtainAllFields) {
    mMotionEventDynamic = MotionEvent::obtain(mDownTime, mEventTime,
            MotionEvent::ACTION_DOWN, X_3F, Y_4F, PRESSURE_1F, SIZE_1F, META_STATE,
            X_PRECISION_3F, Y_PRECISION_4F, DEVICE_ID_1, EDGE_FLAGS, 0 /*source*/, 0 /*displayId*/);
    ASSERT_NE(nullptr, mMotionEventDynamic);
    EXPECT_EQ(mDownTime, mMotionEventDynamic->getDownTime());
    EXPECT_EQ(mEventTime, mMotionEventDynamic->getEventTime());
    EXPECT_EQ(mEventTimeNano, mMotionEventDynamic->getEventTimeNanos());
    EXPECT_EQ(MotionEvent::ACTION_DOWN, mMotionEventDynamic->getAction());
    EXPECT_NEAR(X_3F, mMotionEventDynamic->getX(), DELTA);
    EXPECT_NEAR(Y_4F, mMotionEventDynamic->getY(), DELTA);
    EXPECT_NEAR(X_3F, mMotionEventDynamic->getRawX(), DELTA);
    EXPECT_NEAR(Y_4F, mMotionEventDynamic->getRawY(), DELTA);
    EXPECT_EQ(META_STATE, mMotionEventDynamic->getMetaState());
    EXPECT_EQ(DEVICE_ID_1, mMotionEventDynamic->getDeviceId());
    EXPECT_EQ(EDGE_FLAGS, mMotionEventDynamic->getEdgeFlags());
    EXPECT_NEAR(PRESSURE_1F, mMotionEventDynamic->getPressure(0), DELTA);
    EXPECT_NEAR(SIZE_1F, mMotionEventDynamic->getSize(0), DELTA);
    EXPECT_NEAR(X_PRECISION_3F, mMotionEventDynamic->getXPrecision(), DELTA);
    EXPECT_NEAR(Y_PRECISION_4F, mMotionEventDynamic->getYPrecision(), DELTA);
}

TEST_F(MotionEventCtsTest, testObtainFromPropertyArrays) {
    PointerCoordsBuilder coordsBuilder0 =
            withCoords(X_3F, Y_4F).withPressure(PRESSURE_1F).withSize(SIZE_1F).
                    withTool(1.2f, 1.4f).withGenericAxis1(2.6f);
    PointerCoordsBuilder coordsBuilder1 =
            withCoords(X_3F + 1.0f, Y_4F - 2.0f).withPressure(PRESSURE_1F + 0.2f).
                    withSize(SIZE_1F + 0.5f).withTouch(2.2f, 0.6f).withGenericAxis1(2.6f);

    PointerPropertiesBuilder propertiesBuilder0 =
            withProperties(0, MotionEvent::TOOL_TYPE_FINGER);
    PointerPropertiesBuilder propertiesBuilder1 =
            withProperties(1, MotionEvent::TOOL_TYPE_FINGER);

    const PointerProperties properties[2] = {propertiesBuilder0.build(), propertiesBuilder1.build()};
    const PointerCoords coords[2] = {coordsBuilder0.build(), coordsBuilder1.build()};
    mMotionEventDynamic = MotionEvent::obtain(mDownTime, mEventTime,
            MotionEvent::ACTION_MOVE, 2, properties, coords,
            META_STATE, 0, X_PRECISION_3F, Y_PRECISION_4F, DEVICE_ID_1, EDGE_FLAGS,
            InputDevice::SOURCE_TOUCHSCREEN, 0);

    // We expect to have data for two pointers
    EXPECT_EQ(2u, mMotionEventDynamic->getPointerCount());
    EXPECT_EQ(0, mMotionEventDynamic->getPointerId(0));
    EXPECT_EQ(1, mMotionEventDynamic->getPointerId(1));
    EXPECT_EQ(0, mMotionEventDynamic->getFlags());
    const PointerPropertiesBuilder propertiesBuilders[2] = {propertiesBuilder0, propertiesBuilder1};
    const PointerCoordsBuilder coordsBuilders[2] = {coordsBuilder0, coordsBuilder1};
    verifyCurrentPointerData(mMotionEventDynamic, propertiesBuilders, coordsBuilders);
}

TEST_F(MotionEventCtsTest, testObtainWithClassification) {
    PointerCoordsBuilder coordsBuilder =
            withCoords(X_3F, Y_4F).withPressure(PRESSURE_1F).withSize(SIZE_1F)
                    .withTool(1.2f, 1.4f).withGenericAxis1(2.6f);
    PointerPropertiesBuilder propertiesBuilder =
            withProperties(0, MotionEvent::TOOL_TYPE_FINGER);

    const PointerProperties properties[1] = {propertiesBuilder.build()};
    const PointerCoords coords[1] = {coordsBuilder.build()};
    mMotionEventDynamic = MotionEvent::obtain(mDownTime, mEventTime,
            MotionEvent::ACTION_MOVE, 1, properties, coords,
            META_STATE, 0, X_PRECISION_3F, Y_PRECISION_4F, DEVICE_ID_1, EDGE_FLAGS,
            InputDevice::SOURCE_TOUCHSCREEN, 0 /*displayId*/, 0 /*flags*/,
            MotionEvent::CLASSIFICATION_DEEP_PRESS);
    EXPECT_EQ(MotionEvent::CLASSIFICATION_DEEP_PRESS,
            mMotionEventDynamic->getClassification());
}

// EXPECTED RED (framework): the scalar addBatch stores eventTime * NS_PER_MS
// into mSampleEventTimes while initialize()/the vector addBatch store ms
// (AOSP native keeps nanos everywhere; CDROID mixes units), so the event-time
// assertions after addBatch see a 1e6-scaled value. Left enabled per policy.
TEST_F(MotionEventCtsTest, testObtainNoHistory) {
    // Add two batch to one of our events
    mMotionEvent2->addBatch(mEventTime + 10, X_3F + 5.0f, Y_4F + 5.0f, 0.5f, 0.5f, 0);
    mMotionEvent2->addBatch(mEventTime + 20, X_3F + 10.0f, Y_4F + 15.0f, 2.0f, 3.0f, 0);
    // The newly added batch should be the "new" values of the event
    withCoords(X_3F + 10.0f, Y_4F + 15.0f).withPressure(2.0f).withSize(3.0f).
            verifyMatches(mMotionEvent2);
    EXPECT_EQ(mEventTime + 20, mMotionEvent2->getEventTime());
    EXPECT_EQ((mEventTime + 20) * NS_PER_MS, mMotionEvent2->getEventTimeNanos());
    // We should have history with 2 entries
    EXPECT_EQ(2u, mMotionEvent2->getHistorySize());
    // The previous data should be history at index 1
    withCoords(X_3F + 5.0f, Y_4F + 5.0f).withPressure(0.5f).withSize(0.5f).
            verifyMatchesHistorical(mMotionEvent2, 1);
    EXPECT_EQ(mEventTime + 10, mMotionEvent2->getHistoricalEventTime(1));
    EXPECT_EQ((mEventTime + 10) * NS_PER_MS, mMotionEvent2->getHistoricalEventTimeNanos(1));
    // And the original data should be history at index 0
    withCoords(X_3F, Y_4F).withPressure(1.0f).withSize(1.0f).
            verifyMatchesHistorical(mMotionEvent2, 0);
    EXPECT_EQ(mEventTime, mMotionEvent2->getHistoricalEventTime(0));
    EXPECT_EQ(mEventTimeNano, mMotionEvent2->getHistoricalEventTimeNanos(0));

    EXPECT_EQ(2u, mMotionEvent2->getHistorySize());

    mMotionEventDynamic = MotionEvent::obtainNoHistory(*mMotionEvent2);
    // The newly obtained event should have the matching current content
    withCoords(X_3F + 10.0f, Y_4F + 15.0f).withPressure(2.0f).withSize(3.0f).
            verifyMatches(mMotionEvent2);
    // And no history
    EXPECT_EQ(0u, mMotionEventDynamic->getHistorySize());
}

TEST_F(MotionEventCtsTest, testFlagCanceled) {
    GTEST_SKIP() << "framework gap: MotionEvent has no FLAG_CANCELED. android-36 MotionEvent.java:523: "
                    "public static final int FLAG_CANCELED = MotionEventFlag.CANCELED (0x20); "
                    "ACTION_CANCEL does not set it in setAction().";
}

// EXPECTED RED (framework): same scalar-addBatch time-units issue as
// testObtainNoHistory — the event-time assertions after addBatch are scaled.
TEST_F(MotionEventCtsTest, testGetHistoricalData) {
    EXPECT_EQ(0u, mMotionEvent2->getHistorySize());

    mMotionEvent2->addBatch(mEventTime + 10, X_3F + 5.0f, Y_4F + 5.0f, 0.5f, 0.5f, 0);
    // The newly added batch should be the "new" values of the event
    withCoords(X_3F + 5.0f, Y_4F + 5.0f).withPressure(0.5f).withSize(0.5f).
            verifyMatches(mMotionEvent2);
    EXPECT_EQ(mEventTime + 10, mMotionEvent2->getEventTime());
    EXPECT_EQ((mEventTime + 10) * NS_PER_MS, mMotionEvent2->getEventTimeNanos());
    // We should have history with 1 entry
    EXPECT_EQ(1u, mMotionEvent2->getHistorySize());
    // And the previous / original data should be history at index 0
    EXPECT_EQ(1u, mMotionEvent2->getHistorySize());
    withCoords(X_3F, Y_4F).withPressure(1.0f).withSize(1.0f).
            verifyMatchesHistorical(mMotionEvent2, 0);
    EXPECT_EQ(mEventTime, mMotionEvent2->getHistoricalEventTime(0));
    EXPECT_EQ(mEventTimeNano, mMotionEvent2->getHistoricalEventTimeNanos(0));

    // Add another update batch to our event
    mMotionEvent2->addBatch(mEventTime + 20, X_3F + 10.0f, Y_4F + 15.0f, 2.0f, 3.0f, 0);
    // The newly added batch should be the "new" values of the event
    withCoords(X_3F + 10.0f, Y_4F + 15.0f).withPressure(2.0f).withSize(3.0f).
            verifyMatches(mMotionEvent2);
    EXPECT_EQ(mEventTime + 20, mMotionEvent2->getEventTime());
    EXPECT_EQ((mEventTime + 20) * NS_PER_MS, mMotionEvent2->getEventTimeNanos());
    // We should have history with 2 entries
    EXPECT_EQ(2u, mMotionEvent2->getHistorySize());
    // The previous data should be history at index 1
    withCoords(X_3F + 5.0f, Y_4F + 5.0f).withPressure(0.5f).withSize(0.5f).
            verifyMatchesHistorical(mMotionEvent2, 1);
    EXPECT_EQ(mEventTime + 10, mMotionEvent2->getHistoricalEventTime(1));
    EXPECT_EQ((mEventTime + 10) * NS_PER_MS, mMotionEvent2->getHistoricalEventTimeNanos(1));
    // And the original data should be history at index 0
    withCoords(X_3F, Y_4F).withPressure(1.0f).withSize(1.0f).
            verifyMatchesHistorical(mMotionEvent2, 0);
    EXPECT_EQ(mEventTime, mMotionEvent2->getHistoricalEventTime(0));
    EXPECT_EQ(mEventTimeNano, mMotionEvent2->getHistoricalEventTimeNanos(0));
}

TEST_F(MotionEventCtsTest, testDescribeContents) {
    GTEST_SKIP() << "parcel face: not ported (write-marker channel). android-36 MotionEvent.java: "
                    "public int describeContents().";
}

TEST_F(MotionEventCtsTest, testWriteToParcel) {
    GTEST_SKIP() << "parcel face: not ported (write-marker channel). android-36 MotionEvent.java: "
                    "public void writeToParcel(Parcel parcel, int flags).";
}

TEST_F(MotionEventCtsTest, testReadFromParcelWithInvalidPointerCountSize) {
    GTEST_SKIP() << "parcel face: not ported (write-marker channel). android-36 MotionEvent.java: "
                    "MotionEvent.CREATOR.createFromParcel(Parcel) invalid-pointer-count rejection.";
}

TEST_F(MotionEventCtsTest, testReadFromParcelWithInvalidSampleSize) {
    GTEST_SKIP() << "parcel face: not ported (write-marker channel). android-36 MotionEvent.java: "
                    "MotionEvent.CREATOR.createFromParcel(Parcel) invalid-sample-count rejection.";
}

TEST_F(MotionEventCtsTest, testToString) {
    // make sure this method never throw exception (toString == operator<< port).
    std::ostringstream out;
    out << *mMotionEvent2;
}

TEST_F(MotionEventCtsTest, testOffsetLocationForPointerSource) {
    EXPECT_NEAR(X_3F, mMotionEvent2->getX(), DELTA);
    EXPECT_NEAR(Y_4F, mMotionEvent2->getY(), DELTA);
    mMotionEvent2->setSource(InputDevice::SOURCE_TOUCHSCREEN);

    float offsetX = 1.0f;
    float offsetY = 1.0f;
    mMotionEvent2->offsetLocation(offsetX, offsetY);
    withCoords(X_3F + offsetX, Y_4F + offsetY)
            .withPressure(PRESSURE_1F)
            .withSize(SIZE_1F)
            .verifyMatches(mMotionEvent2);
}

TEST_F(MotionEventCtsTest, testNoLocationOffsetForNonPointerSource) {
    EXPECT_NEAR(X_3F, mMotionEvent2->getX(), DELTA);
    EXPECT_NEAR(Y_4F, mMotionEvent2->getY(), DELTA);
    mMotionEvent2->setSource(InputDevice::SOURCE_TOUCHPAD);

    float offsetX = 1.0f;
    float offsetY = 1.0f;
    mMotionEvent2->offsetLocation(offsetX, offsetY);
    withCoords(X_3F, Y_4F)
            .withPressure(PRESSURE_1F)
            .withSize(SIZE_1F)
            .verifyMatches(mMotionEvent2);
}

TEST_F(MotionEventCtsTest, testGetCurrentDataWithTwoPointers) {
    PointerCoordsBuilder coordsBuilder0 =
            withCoords(10.0f, 20.0f).withPressure(1.2f).withSize(2.0f).withTool(1.2f,
                    1.4f).withGenericAxis1(4.4f);
    PointerCoordsBuilder coordsBuilder1 =
            withCoords(30.0f, 40.0f).withPressure(1.4f).withSize(3.0f).withTouch(2.2f,
                    0.6f).withGenericAxis1(6.6f);

    PointerPropertiesBuilder propertiesBuilder0 =
            withProperties(0, MotionEvent::TOOL_TYPE_FINGER);
    PointerPropertiesBuilder propertiesBuilder1 =
            withProperties(1, MotionEvent::TOOL_TYPE_FINGER);

    const PointerProperties properties[2] = {propertiesBuilder0.build(), propertiesBuilder1.build()};
    const PointerCoords coords[2] = {coordsBuilder0.build(), coordsBuilder1.build()};
    mMotionEventDynamic = MotionEvent::obtain(mDownTime, mEventTime,
            MotionEvent::ACTION_MOVE, 2, properties, coords,
            0, 0, 1.0f, 1.0f, 0, 0, InputDevice::SOURCE_TOUCHSCREEN, 0);

    // We expect to have data for two pointers
    EXPECT_EQ(2u, mMotionEventDynamic->getPointerCount());
    EXPECT_EQ(0, mMotionEventDynamic->getPointerId(0));
    EXPECT_EQ(1, mMotionEventDynamic->getPointerId(1));
    EXPECT_EQ(0, mMotionEventDynamic->getFlags());
    const PointerPropertiesBuilder propertiesBuilders[2] = {propertiesBuilder0, propertiesBuilder1};
    const PointerCoordsBuilder coordsBuilders[2] = {coordsBuilder0, coordsBuilder1};
    verifyCurrentPointerData(mMotionEventDynamic, propertiesBuilders, coordsBuilders);
}

// Verify we can get raw coordinates for specific pointers using getRawX(int) /
// getRawY(int), and that getRawX()/getRawY() return pointer index 0.
TEST_F(MotionEventCtsTest, testGetRawCoordsWithTwoPointers) {
    PointerCoordsBuilder coordsBuilder0 =
            withCoords(10.0f, 20.0f).withPressure(1.2f).withSize(2.0f).withTool(1.2f,
                    1.4f).withGenericAxis1(4.4f);
    PointerCoordsBuilder coordsBuilder1 =
            withCoords(30.0f, 40.0f).withPressure(1.4f).withSize(3.0f).withTouch(2.2f,
                    0.6f).withGenericAxis1(6.6f);

    PointerPropertiesBuilder propertiesBuilder0 =
            withProperties(0, MotionEvent::TOOL_TYPE_FINGER);
    PointerPropertiesBuilder propertiesBuilder1 =
            withProperties(1, MotionEvent::TOOL_TYPE_FINGER);

    const PointerProperties properties[2] = {propertiesBuilder0.build(), propertiesBuilder1.build()};
    const PointerCoords coords[2] = {coordsBuilder0.build(), coordsBuilder1.build()};
    mMotionEventDynamic = MotionEvent::obtain(mDownTime, mEventTime,
            MotionEvent::ACTION_MOVE, 2, properties, coords,
            0, 0, 1.0f, 1.0f, 0, 0, InputDevice::SOURCE_TOUCHSCREEN, 0);

    EXPECT_NEAR(10.0f, mMotionEventDynamic->getRawX(), RAW_COORD_TOLERANCE);
    EXPECT_NEAR(20.0f, mMotionEventDynamic->getRawY(), RAW_COORD_TOLERANCE);

    // Assert that getRawX returns the results for the first pointer index.
    EXPECT_NEAR(mMotionEventDynamic->getRawX(), mMotionEventDynamic->getRawX(0),
            RAW_COORD_TOLERANCE);
    EXPECT_NEAR(mMotionEventDynamic->getRawY(), mMotionEventDynamic->getRawY(0),
            RAW_COORD_TOLERANCE);

    EXPECT_NEAR(30.0f, mMotionEventDynamic->getRawX(1), RAW_COORD_TOLERANCE);
    EXPECT_NEAR(40.0f, mMotionEventDynamic->getRawY(1), RAW_COORD_TOLERANCE);
}

TEST_F(MotionEventCtsTest, testGetHistoricalDataWithTwoPointers) {
    // PHASE 1 - construct the initial data for the event
    PointerCoordsBuilder coordsBuilderInitial0 =
            withCoords(10.0f, 20.0f).withPressure(1.2f).withSize(2.0f).withTool(1.2f, 1.4f).
                    withTouch(0.7f, 0.6f).withOrientation(2.0f).withGenericAxis1(4.4f);
    PointerCoordsBuilder coordsBuilderInitial1 =
            withCoords(30.0f, 40.0f).withPressure(1.4f).withSize(3.0f).withTool(1.3f, 1.7f).
                    withTouch(2.7f, 3.6f).withOrientation(1.0f).withGenericAxis1(5.4f);

    PointerPropertiesBuilder propertiesBuilder0 =
            withProperties(0, MotionEvent::TOOL_TYPE_FINGER);
    PointerPropertiesBuilder propertiesBuilder1 =
            withProperties(1, MotionEvent::TOOL_TYPE_FINGER);

    const PointerProperties properties[2] = {propertiesBuilder0.build(), propertiesBuilder1.build()};
    const PointerCoords coordsInitial[2] = {coordsBuilderInitial0.build(), coordsBuilderInitial1.build()};
    mMotionEventDynamic = MotionEvent::obtain(mDownTime, mEventTime,
            MotionEvent::ACTION_MOVE, 2, properties, coordsInitial,
            0, 0, 1.0f, 1.0f, 0, 0, InputDevice::SOURCE_TOUCHSCREEN, 0);

    // We expect to have data for two pointers
    EXPECT_EQ(2u, mMotionEventDynamic->getPointerCount());
    EXPECT_EQ(0, mMotionEventDynamic->getPointerId(0));
    EXPECT_EQ(1, mMotionEventDynamic->getPointerId(1));
    EXPECT_EQ(0, mMotionEventDynamic->getFlags());
    const PointerPropertiesBuilder propertiesBuilders[2] = {propertiesBuilder0, propertiesBuilder1};
    const PointerCoordsBuilder coordsBuildersInitial[2] = {coordsBuilderInitial0, coordsBuilderInitial1};
    verifyCurrentPointerData(mMotionEventDynamic, propertiesBuilders, coordsBuildersInitial);

    // PHASE 2 - add a new batch of data to our event
    PointerCoordsBuilder coordsBuilderNext0 =
            withCoords(15.0f, 25.0f).withPressure(1.6f).withSize(2.2f).withTool(1.2f, 1.4f).
                    withTouch(1.0f, 0.9f).withOrientation(2.2f).withGenericAxis1(7.4f);
    PointerCoordsBuilder coordsBuilderNext1 =
            withCoords(35.0f, 45.0f).withPressure(1.8f).withSize(3.2f).withTool(1.2f, 1.4f).
                    withTouch(0.7f, 0.6f).withOrientation(2.9f).withGenericAxis1(8.4f);

    const PointerCoords coordsNext[2] = {coordsBuilderNext0.build(), coordsBuilderNext1.build()};
    const std::vector<PointerCoords> coordsNextVec(coordsNext, coordsNext + 2);
    mMotionEventDynamic->addBatch(mEventTime + 10, coordsNextVec, 0);
    // We still expect to have data for two pointers
    EXPECT_EQ(2u, mMotionEventDynamic->getPointerCount());
    EXPECT_EQ(0, mMotionEventDynamic->getPointerId(0));
    EXPECT_EQ(1, mMotionEventDynamic->getPointerId(1));
    EXPECT_EQ(0, mMotionEventDynamic->getFlags());

    // The newly added batch should be the "new" values of the event
    const PointerCoordsBuilder coordsBuildersNext[2] = {coordsBuilderNext0, coordsBuilderNext1};
    verifyCurrentPointerData(mMotionEventDynamic, propertiesBuilders, coordsBuildersNext);
    EXPECT_EQ(mEventTime + 10, mMotionEventDynamic->getEventTime());
    EXPECT_EQ((mEventTime + 10) * NS_PER_MS, mMotionEventDynamic->getEventTimeNanos());
    // We should have history with 1 entry
    EXPECT_EQ(1u, mMotionEventDynamic->getHistorySize());
    // And the previous / original data should be history at index 0
    EXPECT_EQ(1u, mMotionEventDynamic->getHistorySize());
    verifyHistoricalPointerData(mMotionEventDynamic, coordsBuildersInitial, 0);

    // PHASE 3 - add one more new batch of data to our event
    PointerCoordsBuilder coordsBuilderLast0 =
            withCoords(18.0f, 28.0f).withPressure(1.1f).withSize(2.9f).withTool(1.5f, 1.9f).
                    withTouch(1.2f, 5.0f).withOrientation(3.1f).withGenericAxis1(1.4f);
    PointerCoordsBuilder coordsBuilderLast1 =
            withCoords(38.0f, 48.0f).withPressure(1.2f).withSize(2.5f).withTool(0.2f, 0.4f).
                    withTouch(2.7f, 4.6f).withOrientation(0.2f).withGenericAxis1(5.4f);

    const PointerCoords coordsLast[2] = {coordsBuilderLast0.build(), coordsBuilderLast1.build()};
    const std::vector<PointerCoords> coordsLastVec(coordsLast, coordsLast + 2);
    mMotionEventDynamic->addBatch(mEventTime + 20, coordsLastVec, 0);
    // We still expect to have data for two pointers
    EXPECT_EQ(2u, mMotionEventDynamic->getPointerCount());
    EXPECT_EQ(0, mMotionEventDynamic->getPointerId(0));
    EXPECT_EQ(1, mMotionEventDynamic->getPointerId(1));
    EXPECT_EQ(0, mMotionEventDynamic->getFlags());

    // The newly added batch should be the "new" values of the event
    const PointerCoordsBuilder coordsBuildersLast[2] = {coordsBuilderLast0, coordsBuilderLast1};
    verifyCurrentPointerData(mMotionEventDynamic, propertiesBuilders, coordsBuildersLast);
    EXPECT_EQ(mEventTime + 20, mMotionEventDynamic->getEventTime());
    EXPECT_EQ((mEventTime + 20) * NS_PER_MS, mMotionEventDynamic->getEventTimeNanos());
    // We should have history with 2 entries
    EXPECT_EQ(2u, mMotionEventDynamic->getHistorySize());
    // The previous data should be history at index 1
    verifyHistoricalPointerData(mMotionEventDynamic, coordsBuildersNext, 1);
    EXPECT_EQ(mEventTime + 10, mMotionEventDynamic->getHistoricalEventTime(1));
    EXPECT_EQ((mEventTime + 10) * NS_PER_MS,
            mMotionEventDynamic->getHistoricalEventTimeNanos(1));
    // And the original data should be history at index 0
    verifyHistoricalPointerData(mMotionEventDynamic, coordsBuildersInitial, 0);
    EXPECT_EQ(mEventTime, mMotionEventDynamic->getHistoricalEventTime(0));
    EXPECT_EQ(mEventTimeNano, mMotionEventDynamic->getHistoricalEventTimeNanos(0));
}

TEST_F(MotionEventCtsTest, testGetHistorySize) {
    int64_t eventTime = SystemClock::uptimeMillis();
    float x = 10.0f;
    float y = 20.0f;
    float pressure = 1.0f;
    float size = 1.0f;

    mMotionEvent2->setAction(MotionEvent::ACTION_DOWN);
    EXPECT_EQ(0u, mMotionEvent2->getHistorySize());

    mMotionEvent2->setAction(MotionEvent::ACTION_MOVE);
    mMotionEvent2->addBatch(eventTime, x, y, pressure, size, 0);
    EXPECT_EQ(1u, mMotionEvent2->getHistorySize());
}

TEST_F(MotionEventCtsTest, testTransformShouldThrowWhenMatrixIsNull) {
    GTEST_SKIP() << "framework gap: the Java-side null check is not expressible. android-36 "
                    "MotionEvent.java:3690: public final void transform(Matrix matrix) throws "
                    "IllegalArgumentException when matrix == null; the CDROID face is "
                    "transform(const Cairo::Matrix&) (reference, no null state).";
}

TEST_F(MotionEventCtsTest, testTransformShouldApplyMatrixToPointsAndPreserveRawPosition) {
    GTEST_SKIP() << "framework gap: the deprecated int[]-pointerIds obtain is not ported. "
                    "android-36 MotionEvent.java:2135: public static MotionEvent obtain(long downTime, "
                    "long eventTime, int action, int pointerCount, int[] pointerIds, "
                    "PointerCoords[] pointerCoords, int metaState, float xPrecision, float yPrecision, "
                    "int deviceId, int edgeFlags, int source, int flags); "
                    "CDROID only has the PointerProperties[] form.";
}

TEST_F(MotionEventCtsTest, testPointerCoordsDefaultConstructor) {
    PointerCoords coords;

    EXPECT_NEAR(0.0f, coords.getX(), 0.0f);
    EXPECT_NEAR(0.0f, coords.getY(), 0.0f);
    EXPECT_NEAR(0.0f, coords.getAxisValue(MotionEvent::AXIS_PRESSURE), 0.0f);
    EXPECT_NEAR(0.0f, coords.getAxisValue(MotionEvent::AXIS_SIZE), 0.0f);
    EXPECT_NEAR(0.0f, coords.getAxisValue(MotionEvent::AXIS_TOUCH_MAJOR), 0.0f);
    EXPECT_NEAR(0.0f, coords.getAxisValue(MotionEvent::AXIS_TOUCH_MINOR), 0.0f);
    EXPECT_NEAR(0.0f, coords.getAxisValue(MotionEvent::AXIS_TOOL_MAJOR), 0.0f);
    EXPECT_NEAR(0.0f, coords.getAxisValue(MotionEvent::AXIS_TOOL_MINOR), 0.0f);
    EXPECT_NEAR(0.0f, coords.getAxisValue(MotionEvent::AXIS_ORIENTATION), 0.0f);
}

TEST_F(MotionEventCtsTest, testPointerCoordsCopyConstructor) {
    PointerCoords coords;
    coords.setAxisValue(MotionEvent::AXIS_X, 1);
    coords.setAxisValue(MotionEvent::AXIS_Y, 2);
    coords.setAxisValue(MotionEvent::AXIS_PRESSURE, 3);
    coords.setAxisValue(MotionEvent::AXIS_SIZE, 4);
    coords.setAxisValue(MotionEvent::AXIS_TOUCH_MAJOR, 5);
    coords.setAxisValue(MotionEvent::AXIS_TOUCH_MINOR, 6);
    coords.setAxisValue(MotionEvent::AXIS_TOOL_MAJOR, 7);
    coords.setAxisValue(MotionEvent::AXIS_TOOL_MINOR, 8);
    coords.setAxisValue(MotionEvent::AXIS_ORIENTATION, 9);
    coords.setAxisValue(MotionEvent::AXIS_GENERIC_1, 10);

    PointerCoords copy = coords;
    EXPECT_NEAR(1.0f, copy.getX(), 0.0f);
    EXPECT_NEAR(2.0f, copy.getY(), 0.0f);
    EXPECT_NEAR(3.0f, copy.getAxisValue(MotionEvent::AXIS_PRESSURE), 0.0f);
    EXPECT_NEAR(4.0f, copy.getAxisValue(MotionEvent::AXIS_SIZE), 0.0f);
    EXPECT_NEAR(5.0f, copy.getAxisValue(MotionEvent::AXIS_TOUCH_MAJOR), 0.0f);
    EXPECT_NEAR(6.0f, copy.getAxisValue(MotionEvent::AXIS_TOUCH_MINOR), 0.0f);
    EXPECT_NEAR(7.0f, copy.getAxisValue(MotionEvent::AXIS_TOOL_MAJOR), 0.0f);
    EXPECT_NEAR(8.0f, copy.getAxisValue(MotionEvent::AXIS_TOOL_MINOR), 0.0f);
    EXPECT_NEAR(9.0f, copy.getAxisValue(MotionEvent::AXIS_ORIENTATION), 0.0f);
    EXPECT_NEAR(10.0f, coords.getAxisValue(MotionEvent::AXIS_GENERIC_1), 0.0f);
}

TEST_F(MotionEventCtsTest, testPointerCoordsCopyFrom) {
    PointerCoords coords;
    coords.setAxisValue(MotionEvent::AXIS_X, 1);
    coords.setAxisValue(MotionEvent::AXIS_Y, 2);
    coords.setAxisValue(MotionEvent::AXIS_PRESSURE, 3);
    coords.setAxisValue(MotionEvent::AXIS_SIZE, 4);
    coords.setAxisValue(MotionEvent::AXIS_TOUCH_MAJOR, 5);
    coords.setAxisValue(MotionEvent::AXIS_TOUCH_MINOR, 6);
    coords.setAxisValue(MotionEvent::AXIS_TOOL_MAJOR, 7);
    coords.setAxisValue(MotionEvent::AXIS_TOOL_MINOR, 8);
    coords.setAxisValue(MotionEvent::AXIS_ORIENTATION, 9);
    coords.setAxisValue(MotionEvent::AXIS_GENERIC_1, 10);

    PointerCoords copy;
    copy.copyFrom(coords);
    EXPECT_NEAR(1.0f, copy.getX(), 0.0f);
    EXPECT_NEAR(2.0f, copy.getY(), 0.0f);
    EXPECT_NEAR(3.0f, copy.getAxisValue(MotionEvent::AXIS_PRESSURE), 0.0f);
    EXPECT_NEAR(4.0f, copy.getAxisValue(MotionEvent::AXIS_SIZE), 0.0f);
    EXPECT_NEAR(5.0f, copy.getAxisValue(MotionEvent::AXIS_TOUCH_MAJOR), 0.0f);
    EXPECT_NEAR(6.0f, copy.getAxisValue(MotionEvent::AXIS_TOUCH_MINOR), 0.0f);
    EXPECT_NEAR(7.0f, copy.getAxisValue(MotionEvent::AXIS_TOOL_MAJOR), 0.0f);
    EXPECT_NEAR(8.0f, copy.getAxisValue(MotionEvent::AXIS_TOOL_MINOR), 0.0f);
    EXPECT_NEAR(9.0f, copy.getAxisValue(MotionEvent::AXIS_ORIENTATION), 0.0f);
    EXPECT_NEAR(10.0f, coords.getAxisValue(MotionEvent::AXIS_GENERIC_1), 0.0f);
}

TEST_F(MotionEventCtsTest, testPointerPropertiesDefaultConstructor) {
    PointerProperties properties;

    EXPECT_EQ(MotionEvent::INVALID_POINTER_ID, properties.id);
    EXPECT_EQ(MotionEvent::TOOL_TYPE_UNKNOWN, properties.toolType);
}

TEST_F(MotionEventCtsTest, testPointerPropertiesCopyConstructor) {
    PointerProperties properties;
    properties.id = 1;
    properties.toolType = MotionEvent::TOOL_TYPE_MOUSE;

    PointerProperties copy = properties;
    EXPECT_EQ(1, copy.id);
    EXPECT_EQ(MotionEvent::TOOL_TYPE_MOUSE, copy.toolType);
}

TEST_F(MotionEventCtsTest, testPointerPropertiesCopyFrom) {
    PointerProperties properties;
    properties.id = 1;
    properties.toolType = MotionEvent::TOOL_TYPE_MOUSE;

    PointerProperties copy;
    copy.copyFrom(properties);
    EXPECT_EQ(1, copy.id);
    EXPECT_EQ(MotionEvent::TOOL_TYPE_MOUSE, copy.toolType);
}

TEST_F(MotionEventCtsTest, testActionToString) {
    const int actions[] = {
            MotionEvent::ACTION_DOWN,
            MotionEvent::ACTION_UP,
            MotionEvent::ACTION_MOVE,
            MotionEvent::ACTION_CANCEL,
            MotionEvent::ACTION_OUTSIDE,
            MotionEvent::ACTION_HOVER_MOVE,
            MotionEvent::ACTION_SCROLL,
            MotionEvent::ACTION_HOVER_ENTER,
            MotionEvent::ACTION_HOVER_EXIT,
            MotionEvent::ACTION_BUTTON_PRESS,
            MotionEvent::ACTION_BUTTON_RELEASE
    };
    const int actionsLen = (int) (sizeof(actions) / sizeof(actions[0]));

    // There is no hard guarantee on the actual return result on any specific action
    // from MotionEvent.actionToString. Verify that we are not crashing on those calls
    // and that the return result on each is not empty
    for (int i = 0; i < actionsLen; i++) {
        EXPECT_FALSE(TextUtils::isEmpty(MotionEvent::actionToString(actions[i])));
    }

    const int pointerActions[] = {
            MotionEvent::ACTION_POINTER_UP,
            MotionEvent::ACTION_POINTER_DOWN
    };

    for (int i = 0; i < 2; i++) {
        for (int pointer = 0; pointer < 5; pointer++) {
            int pointerAction =
                    pointerActions[i] | pointer << MotionEvent::ACTION_POINTER_INDEX_SHIFT;
            EXPECT_FALSE(TextUtils::isEmpty(MotionEvent::actionToString(pointerAction)));
        }
    }
}

TEST_F(MotionEventCtsTest, testAxisFromToString) {
    const int axes[] = {
            MotionEvent::AXIS_X,
            MotionEvent::AXIS_Y,
            MotionEvent::AXIS_PRESSURE,
            MotionEvent::AXIS_SIZE,
            MotionEvent::AXIS_TOUCH_MAJOR,
            MotionEvent::AXIS_TOUCH_MINOR,
            MotionEvent::AXIS_TOOL_MAJOR,
            MotionEvent::AXIS_TOOL_MINOR,
            MotionEvent::AXIS_ORIENTATION,
            MotionEvent::AXIS_VSCROLL,
            MotionEvent::AXIS_HSCROLL,
            MotionEvent::AXIS_Z,
            MotionEvent::AXIS_RX,
            MotionEvent::AXIS_RY,
            MotionEvent::AXIS_RZ,
            MotionEvent::AXIS_HAT_X,
            MotionEvent::AXIS_HAT_Y,
            MotionEvent::AXIS_LTRIGGER,
            MotionEvent::AXIS_RTRIGGER,
            MotionEvent::AXIS_THROTTLE,
            MotionEvent::AXIS_RUDDER,
            MotionEvent::AXIS_WHEEL,
            MotionEvent::AXIS_GAS,
            MotionEvent::AXIS_BRAKE,
            MotionEvent::AXIS_DISTANCE,
            MotionEvent::AXIS_TILT,
            MotionEvent::AXIS_SCROLL,
            MotionEvent::AXIS_RELATIVE_X,
            MotionEvent::AXIS_RELATIVE_Y,
            MotionEvent::AXIS_GENERIC_1,
            MotionEvent::AXIS_GENERIC_2,
            MotionEvent::AXIS_GENERIC_3,
            MotionEvent::AXIS_GENERIC_4,
            MotionEvent::AXIS_GENERIC_5,
            MotionEvent::AXIS_GENERIC_6,
            MotionEvent::AXIS_GENERIC_7,
            MotionEvent::AXIS_GENERIC_8,
            MotionEvent::AXIS_GENERIC_9,
            MotionEvent::AXIS_GENERIC_10,
            MotionEvent::AXIS_GENERIC_11,
            MotionEvent::AXIS_GENERIC_12,
            MotionEvent::AXIS_GENERIC_13,
            MotionEvent::AXIS_GENERIC_14,
            MotionEvent::AXIS_GENERIC_15,
            MotionEvent::AXIS_GENERIC_16,
            MotionEvent::AXIS_GESTURE_X_OFFSET,
            MotionEvent::AXIS_GESTURE_Y_OFFSET,
            MotionEvent::AXIS_GESTURE_SCROLL_X_DISTANCE,
            MotionEvent::AXIS_GESTURE_SCROLL_Y_DISTANCE,
            MotionEvent::AXIS_GESTURE_PINCH_SCALE_FACTOR,
    };
    const int axesLen = (int) (sizeof(axes) / sizeof(axes[0]));

    // There is no hard guarantee on the actual return result on any specific axis
    // from MotionEvent.axisToString. Verify that we are not crashing on those calls
    // and that the return result on each is not empty. However, we do expect the two-way
    // call chain of to/from to get us back to the original integer value.
    for (int i = 0; i < axesLen; i++) {
        std::string axisToString = MotionEvent::axisToString(axes[i]);
        EXPECT_FALSE(TextUtils::isEmpty(axisToString));
        EXPECT_EQ(axes[i], MotionEvent::axisFromString(axisToString));
    }
}

TEST_F(MotionEventCtsTest, testGetActionButton) {
    mMotionEventDynamic = MotionEvent::obtain(mDownTime, mEventTime,
            MotionEvent::ACTION_BUTTON_PRESS, X_3F, Y_4F, 0);
    mMotionEventDynamic->setActionButton(MotionEvent::BUTTON_STYLUS_PRIMARY);
    EXPECT_EQ(MotionEvent::BUTTON_STYLUS_PRIMARY, mMotionEventDynamic->getActionButton());
    mMotionEventDynamic->recycle();

    mMotionEventDynamic = MotionEvent::obtain(mDownTime, mEventTime,
            MotionEvent::ACTION_BUTTON_PRESS, X_3F, Y_4F, 0);
    mMotionEventDynamic->setActionButton(MotionEvent::BUTTON_SECONDARY);
    EXPECT_EQ(MotionEvent::BUTTON_SECONDARY, mMotionEventDynamic->getActionButton());
}

TEST_F(MotionEventCtsTest, testIsButtonPressed) {
    mMotionEventDynamic = MotionEvent::obtain(mDownTime, mEventTime,
            MotionEvent::ACTION_DOWN, X_3F, Y_4F, 0);
    mMotionEventDynamic->setSource(InputDevice::SOURCE_MOUSE);

    mMotionEventDynamic->setButtonState(
            MotionEvent::BUTTON_PRIMARY | MotionEvent::BUTTON_STYLUS_PRIMARY);
    EXPECT_TRUE(mMotionEventDynamic->isButtonPressed(MotionEvent::BUTTON_PRIMARY));
    EXPECT_FALSE(mMotionEventDynamic->isButtonPressed(MotionEvent::BUTTON_SECONDARY));
    EXPECT_FALSE(mMotionEventDynamic->isButtonPressed(MotionEvent::BUTTON_TERTIARY));
    EXPECT_TRUE(mMotionEventDynamic->isButtonPressed(MotionEvent::BUTTON_STYLUS_PRIMARY));
    EXPECT_FALSE(mMotionEventDynamic->isButtonPressed(MotionEvent::BUTTON_STYLUS_SECONDARY));
    EXPECT_FALSE(mMotionEventDynamic->isButtonPressed(MotionEvent::BUTTON_BACK));
    EXPECT_FALSE(mMotionEventDynamic->isButtonPressed(MotionEvent::BUTTON_FORWARD));

    mMotionEventDynamic->setButtonState(MotionEvent::BUTTON_PRIMARY);
    EXPECT_TRUE(mMotionEventDynamic->isButtonPressed(MotionEvent::BUTTON_PRIMARY));
    EXPECT_FALSE(mMotionEventDynamic->isButtonPressed(MotionEvent::BUTTON_SECONDARY));
    EXPECT_FALSE(mMotionEventDynamic->isButtonPressed(MotionEvent::BUTTON_TERTIARY));
    EXPECT_FALSE(mMotionEventDynamic->isButtonPressed(MotionEvent::BUTTON_STYLUS_PRIMARY));
    EXPECT_FALSE(mMotionEventDynamic->isButtonPressed(MotionEvent::BUTTON_STYLUS_SECONDARY));
    EXPECT_FALSE(mMotionEventDynamic->isButtonPressed(MotionEvent::BUTTON_BACK));
    EXPECT_FALSE(mMotionEventDynamic->isButtonPressed(MotionEvent::BUTTON_FORWARD));

    mMotionEventDynamic->setButtonState(
            MotionEvent::BUTTON_FORWARD | MotionEvent::BUTTON_TERTIARY);
    EXPECT_FALSE(mMotionEventDynamic->isButtonPressed(MotionEvent::BUTTON_PRIMARY));
    EXPECT_FALSE(mMotionEventDynamic->isButtonPressed(MotionEvent::BUTTON_SECONDARY));
    EXPECT_TRUE(mMotionEventDynamic->isButtonPressed(MotionEvent::BUTTON_TERTIARY));
    EXPECT_FALSE(mMotionEventDynamic->isButtonPressed(MotionEvent::BUTTON_STYLUS_PRIMARY));
    EXPECT_FALSE(mMotionEventDynamic->isButtonPressed(MotionEvent::BUTTON_STYLUS_SECONDARY));
    EXPECT_FALSE(mMotionEventDynamic->isButtonPressed(MotionEvent::BUTTON_BACK));
    EXPECT_TRUE(mMotionEventDynamic->isButtonPressed(MotionEvent::BUTTON_FORWARD));
}

TEST_F(MotionEventCtsTest, testClassificationConstantsAreUnique) {
    std::set<int> values;
    values.insert(MotionEvent::CLASSIFICATION_NONE);
    values.insert(MotionEvent::CLASSIFICATION_AMBIGUOUS_GESTURE);
    values.insert(MotionEvent::CLASSIFICATION_DEEP_PRESS);
    EXPECT_EQ(3u, values.size());
}

// The motion events 1 and 2 were created using one of the obtain methods.
// As a result, they should not have any classification.
TEST_F(MotionEventCtsTest, testGetClassification) {
    EXPECT_EQ(MotionEvent::CLASSIFICATION_NONE, mMotionEvent1->getClassification());
    EXPECT_EQ(MotionEvent::CLASSIFICATION_NONE, mMotionEvent2->getClassification());
}

TEST_F(MotionEventCtsTest, testNativeConverter) {
    GTEST_SKIP() << "ctsview_jni native-converter face: not ported. android-36 MotionEvent.java: "
                    "private static native void nativeMotionEventTest(MotionEvent event).";
}

TEST_F(MotionEventCtsTest, testNativeToJavaConverter) {
    GTEST_SKIP() << "ctsview_jni native-converter face: not ported. android-36 MotionEvent.java: "
                    "private static native MotionEvent obtainMotionEventCopyFromNative(MotionEvent event).";
}

TEST_F(MotionEventCtsTest, testNativeToJavaConverterMemoryLeak) {
    GTEST_SKIP() << "ctsview_jni native-converter + NativeHeapLeakDetector face: not ported.";
}

TEST_F(MotionEventCtsTest, testNativeToJavaConverterMemoryLeakRecylingObjects) {
    GTEST_SKIP() << "ctsview_jni native-converter + NativeHeapLeakDetector face: not ported.";
}

TEST_F(MotionEventCtsTest, testJavaToNativeConverterMemoryLeak) {
    GTEST_SKIP() << "ctsview_jni native-converter + NativeHeapLeakDetector face: not ported.";
}

// EXPECTED RED (framework semantics): CDROID transform() — like AOSP main's
// MotionEvent::transform — folds the matrix into mTransform, which is applied
// at READ time to every sample (getAxisValue), so a batch added after
// transform() still reads back rotated; the CTS asserts it reads back raw
// ("because the batch was added after the event was transformed"). The final
// inverse-transform historical verification is green. Left enabled per policy.
TEST_F(MotionEventCtsTest, testAddBatchWithTransform) {
    PointerCoordsBuilder coordsBuilder0 =
            withCoords(10.0f, 20.0f).withPressure(1.2f).withSize(2.0f).withTool(1.2f,
                    1.4f).withGenericAxis1(4.4f).withOrientation(1.0f);
    PointerCoordsBuilder coordsBuilder1 =
            withCoords(30.0f, 40.0f).withPressure(1.4f).withSize(3.0f).withTouch(2.2f,
                    0.6f).withGenericAxis1(6.6f).withOrientation(-1.0f);

    PointerPropertiesBuilder propertiesBuilder0 =
            withProperties(0, MotionEvent::TOOL_TYPE_FINGER);
    PointerPropertiesBuilder propertiesBuilder1 =
            withProperties(1, MotionEvent::TOOL_TYPE_FINGER);

    const PointerProperties properties[2] = {propertiesBuilder0.build(), propertiesBuilder1.build()};
    const PointerCoords coords[2] = {coordsBuilder0.build(), coordsBuilder1.build()};
    mMotionEventDynamic = MotionEvent::obtain(mDownTime, mEventTime,
            MotionEvent::ACTION_MOVE, 2, properties, coords,
            0, 0, 1.0f, 1.0f, 0, 0, InputDevice::SOURCE_TOUCHSCREEN, 0);

    // Apply an arbitrary transform to the event. Matrix.setRotate(90) maps to
    // Cairo::Matrix::rotate() (same clockwise convention, radians vs degrees).
    Cairo::Matrix matrix;
    matrix.rotate(90.0f * M_PI / 180.0f);
    mMotionEventDynamic->transform(matrix);

    // Add a new batch to our event.
    PointerCoordsBuilder coordsBuilderNext0 = withCoords(15.0f, 25.0f).withPressure(1.6f)
            .withSize(2.2f).withTool(1.2f, 1.4f).withTouch(1.0f, 0.9f)
            .withOrientation(2.2f).withGenericAxis1(7.4f);
    PointerCoordsBuilder coordsBuilderNext1 = withCoords(35.0f, 45.0f).withPressure(1.8f)
            .withSize(3.2f).withTool(1.2f, 1.4f).withTouch(0.7f, 0.6f)
            .withOrientation(2.9f).withGenericAxis1(8.4f);

    const PointerCoords coordsNext[2] = {coordsBuilderNext0.build(), coordsBuilderNext1.build()};
    const std::vector<PointerCoords> coordsNextVec(coordsNext, coordsNext + 2);
    mMotionEventDynamic->addBatch(mEventTime + 20, coordsNextVec, 0);

    EXPECT_EQ(1u, mMotionEventDynamic->getHistorySize());
    EXPECT_EQ(2u, mMotionEventDynamic->getPointerCount());

    // The added batch should be our "new" values for our event, because the batch was added
    // after the event was transformed.
    const PointerPropertiesBuilder propertiesBuilders[2] = {propertiesBuilder0, propertiesBuilder1};
    const PointerCoordsBuilder coordsBuildersNext[2] = {coordsBuilderNext0, coordsBuilderNext1};
    verifyCurrentPointerData(mMotionEventDynamic, propertiesBuilders, coordsBuildersNext);

    // Undo the transformation. Matrix.invert() on a pure rotation always
    // succeeds; Cairo::Matrix::invert() throws only when degenerate.
    Cairo::Matrix inverseMatrix = matrix;
    inverseMatrix.invert();
    mMotionEventDynamic->transform(inverseMatrix);

    // Now, the "old" values should match what they were initially set to.
    const PointerCoordsBuilder coordsBuilders[2] = {coordsBuilder0, coordsBuilder1};
    verifyHistoricalPointerData(mMotionEventDynamic, coordsBuilders, 0);
}
