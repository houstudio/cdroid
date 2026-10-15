// Port of AOSP CTS GestureDetectorTest + ScaleGestureDetectorTest
// (android-12 tree) — constructor surface, longpress toggle, context-click
// routing, stylus-scale toggle, and the quick-scale slop-reentry contract.
//
// Deltas pinned to android-36 (verified against SDK 36 sources):
//  - ACTION_BUTTON_PRESS context click fires for BUTTON_STYLUS_PRIMARY *and*
//    BUTTON_SECONDARY (android-12 CTS asserted STYLUS_PRIMARY only).
//  - GestureDetector(listener) / GestureDetector(listener, handler) — the
//    deprecated listener-first ctors — are not ported (framework gap, only
//    the context-based pair exists).
//  - testConstructorNullListener (NPE) is not expressible with C++ references.
//
// Appended: android.gesture.GestureTest (CTS GestureTest.java, android-16
// tree) — the Gesture pojo suite: GetStrokes / GetStrokesCount /
// GetBoundingBox / ToPath / ToPathPath / ReadWriteToParcel. The cases join
// the existing GestureCts fixture above: gtest rejects a second fixture
// class (or bare TESTs) under an already-TEST_F'd suite name
// (Test::HasSameFixtureClass), so GestureTest's setUp state lives on the
// shared fixture as mGesture.
//  - ReadWriteToParcel: Parcel/writeToParcel/CREATOR are not ported
//    (gesture.h keeps the Parcelable plumbing #if 0); AOSP's writeToParcel
//    delegates to Gesture.serialize(DataOutputStream) and CREATOR reads it
//    back through Gesture.deserialize, so a std::stringstream round-trip of
//    serialize/deserialize is the stand-in byte-marshalling seam.
//  - Expected reds (honest CTS expectations, not weakened): ToPath /
//    ToPathPath — cdroid Path::computeBounds measures cairo stroke extents
//    (line width 2), so the diagonal path bounds come out inflated by
//    ~sqrt(2)/2 instead of Android's control-point bounds (0,0)-(10,10).
//    ReadWriteToParcel sat in this bucket too until GestureIOHelper's
//    readLong got its byte-7 term fixed (gesturestore.cc, alongside this
//    batch); the ID now round-trips exactly and the case runs green.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <gesture/gesture.h>
#include <gesture/gesturepoint.h>
#include <gesture/gesturestroke.h>
#include <view/gesturedetector.h>
#include <view/scalegesturedetector.h>
#include <view/viewconfiguration.h>
#include <cairomm/path.h>
#include <guienvironment.h>
#include <memory>
#include <sstream>

using namespace cdroid;

namespace {

constexpr float X_3F = 3.0f;
constexpr float Y_4F = 4.0f;

class GestureCts : public testing::Test {
protected:
    void TearDown() override { pumpFor(50); }

    // android.gesture.GestureTest setUp state (GestureTest.java): a fresh
    // Gesture per test — the fixture is rebuilt per test, like JUnit setUp.
    // Used only by the GestureTest cases appended at the bottom of this file.
    Gesture mGesture;
};

MotionEvent* buttonPressEvent(int button) {
    MotionEvent* e = MotionEvent::obtain(0, 0, MotionEvent::ACTION_BUTTON_PRESS,
                                         X_3F, Y_4F, 0);
    e->setActionButton(button);
    return e;
}

MotionEvent* buttonReleaseEvent(int button) {
    MotionEvent* e = MotionEvent::obtain(0, 0, MotionEvent::ACTION_BUTTON_RELEASE,
                                         X_3F, Y_4F, 0);
    e->setActionButton(button);
    return e;
}

// --- GestureDetector ---------------------------------------------------------

TEST_F(GestureCts, GestureDetector_Constructor) {
    // The ported pair (context-based); AOSP also has the deprecated
    // (listener) / (listener, handler) forms — see file header.
    GestureDetector::OnGestureListener listener;
    GestureDetector a(&App::getInstance(), listener);
    Handler h;
    GestureDetector b(&App::getInstance(), listener, &h);
}

TEST_F(GestureCts, GestureDetector_LongpressEnabled) {
    GestureDetector::OnGestureListener listener;
    listener.onDown = [](MotionEvent&) { return true; };
    GestureDetector gd(&App::getInstance(), listener);

    gd.setIsLongpressEnabled(true);
    ASSERT_TRUE(gd.isLongpressEnabled());
    gd.setIsLongpressEnabled(false);
    ASSERT_FALSE(gd.isLongpressEnabled());
}

TEST_F(GestureCts, GestureDetector_ContextClickRouting) {
    GestureDetector::OnGestureListener listener;
    GestureDetector gd(&App::getInstance(), listener);

    int clicks = 0;
    GestureDetector::OnContextClickListener clickListener;
    clickListener = [&clicks](MotionEvent&) { clicks++; return true; };

    // No listener set: a stylus-primary press must not reach anyone.
    MotionEvent* primary = buttonPressEvent(MotionEvent::BUTTON_STYLUS_PRIMARY);
    gd.onGenericMotionEvent(*primary);
    primary->recycle();
    ASSERT_EQ(0, clicks);

    // Listener set: the same press fires onContextClick once (consumed).
    gd.setContextClickListener(clickListener);
    primary = buttonPressEvent(MotionEvent::BUTTON_STYLUS_PRIMARY);
    ASSERT_TRUE(gd.onGenericMotionEvent(*primary));
    primary->recycle();
    ASSERT_EQ(1, clicks);

    // android-36: BUTTON_SECONDARY also routes to the context click
    // (android-12 CTS asserted it did not). Release the first press first —
    // a second press while mInContextClick is latched is swallowed (AOSP too).
    MotionEvent* release = buttonReleaseEvent(MotionEvent::BUTTON_STYLUS_PRIMARY);
    gd.onGenericMotionEvent(*release);
    release->recycle();
    MotionEvent* secondary = buttonPressEvent(MotionEvent::BUTTON_SECONDARY);
    gd.onGenericMotionEvent(*secondary);
    secondary->recycle();
    ASSERT_EQ(2, clicks);
}

// --- ScaleGestureDetector ----------------------------------------------------

TEST_F(GestureCts, ScaleGestureDetector_Constructor) {
    ScaleGestureDetector::OnScaleGestureListener listener;
    ScaleGestureDetector a(&App::getInstance(), listener);
}

TEST_F(GestureCts, ScaleGestureDetector_StylusScaleEnabled) {
    ScaleGestureDetector::OnScaleGestureListener listener;
    ScaleGestureDetector sgd(&App::getInstance(), listener);

    // Enabled by default (post-LOLLIPOP_MR1).
    ASSERT_TRUE(sgd.isStylusScaleEnabled());
    sgd.setStylusScaleEnabled(true);
    ASSERT_TRUE(sgd.isStylusScaleEnabled());
    sgd.setStylusScaleEnabled(false);
    ASSERT_FALSE(sgd.isStylusScaleEnabled());
}

// AOSP testGetScaleFactor_whenGestureCrossesBackInsideSlopRadius_returns1:
// double-tap + drag out of the slop radius, then back inside — once back
// inside, every subsequent onScale reports a factor of exactly 1.
TEST_F(GestureCts, ScaleGestureDetector_ScaleFactorCrossesBackInsideSlop) {
    bool crossedBack = false;
    ScaleGestureDetector::OnScaleGestureListener listener;
    listener.onScaleBegin = [](ScaleGestureDetector&) { return true; };
    listener.onScale = [&crossedBack](ScaleGestureDetector& detector) {
        if (crossedBack) {
            EXPECT_NEAR(1.f, detector.getScaleFactor(), 0.0001f);
        }
        return true;
    };
    ScaleGestureDetector sgd(&App::getInstance(), listener);

    const int spanSlop =
            ViewConfiguration::get(&App::getInstance()).getScaledTouchSlop() * 2;
    const float xValue = 500.f;
    const float startY = 500.f;
    const float slopRadius = spanSlop / 2.f;

    long t = 0;
    auto performTouch = [&](int action, float x, float y) {
        MotionEvent* e = MotionEvent::obtain(0, t, action, x, y, 0);
        sgd.onTouchEvent(*e);
        e->recycle();
        t += 50;
    };

    // Double tap and drag outside the slop zone...
    performTouch(MotionEvent::ACTION_DOWN, xValue, startY);
    performTouch(MotionEvent::ACTION_UP, xValue, startY);
    performTouch(MotionEvent::ACTION_DOWN, xValue, startY);
    performTouch(MotionEvent::ACTION_MOVE, xValue, startY + slopRadius + 1);
    // ...then two subsequent events crossing back inside.
    performTouch(MotionEvent::ACTION_MOVE, xValue, startY + slopRadius - 1);
    crossedBack = true;
    performTouch(MotionEvent::ACTION_MOVE, xValue, startY + slopRadius - 2);
}

// --- android.gesture.GestureTest (CTS GestureTest.java) -----------------------
// Helpers ported inline from the CTS gesture helpers (they live in the same
// android.gesture.cts package; duplicated here rather than shared because
// sibling gesturelibrary_cts_tests.cc keeps its copies in its own anonymous
// namespace — both TUs in the gui_test binary, internal linkage both sides).

// android.graphics.Path#isEmpty() — not ported (framework gap). A path is
// empty when cairo reports no path elements at all.
bool pathIsEmpty(const cdroid::Path& path) {
    Cairo::Path copy(path.copy_path(), /*take_ownership=*/true);
    return copy.cobj()->num_data == 0;
}

// LineGestureStrokeHelper: point constants for a 45-degree line gesture
// (identical x/y coordinates) plus the bounds checks derived from it.
constexpr float LINE_START_POINT = 0.f;
constexpr int START_TIMESTAMP = 0;
constexpr float LINE_END_POINT = 20.f;
constexpr float LINE_MIDWAY_POINT = LINE_END_POINT / 2;      // 10
constexpr int END_TIMESTAMP = 1;

struct LineGestureStrokeHelper {
    // A straight line stroke from LINE_START_POINT to LINE_END_POINT.
    static GestureStroke* createLineGesture() {
        return new GestureStroke({GesturePoint(LINE_START_POINT, LINE_START_POINT, START_TIMESTAMP),
                                  GesturePoint(LINE_END_POINT, LINE_END_POINT, END_TIMESTAMP)});
    }

    // Expected bounds of a path derived from createLineGesture(): a square
    // box starting at LINE_START_POINT bounded by LINE_MIDWAY_POINT.
    static void assertLineBoundingBox(cdroid::Path& linePath) {
        ASSERT_FALSE(pathIsEmpty(linePath));
        RectF bounds;
        linePath.computeBounds(bounds, true);
        EXPECT_FLOAT_EQ(LINE_MIDWAY_POINT, bounds.bottom());
        EXPECT_FLOAT_EQ(LINE_START_POINT, bounds.left);
        EXPECT_FLOAT_EQ(LINE_MIDWAY_POINT, bounds.right());
        EXPECT_FLOAT_EQ(LINE_START_POINT, bounds.top);
    }

    // Expected bounds of the gesture/stroke itself: a square box starting at
    // LINE_START_POINT bounded by LINE_END_POINT.
    static void assertLineBoundingBox(const RectF& bounds) {
        EXPECT_FLOAT_EQ(LINE_END_POINT, bounds.bottom());
        EXPECT_FLOAT_EQ(LINE_START_POINT, bounds.left);
        EXPECT_FLOAT_EQ(LINE_END_POINT, bounds.right());
        EXPECT_FLOAT_EQ(LINE_START_POINT, bounds.top);
    }
};

// GestureComparator: two gestures are approximately equal — same ID, same
// stroke count, and per stroke (in order) the same length and point array.
void assertGesturesEquals(const Gesture& expectedGesture, const Gesture& observedGesture) {
    ASSERT_EQ(expectedGesture.getID(), observedGesture.getID());
    ASSERT_EQ(expectedGesture.getStrokesCount(), observedGesture.getStrokesCount());
    for (int i = 0; i < expectedGesture.getStrokesCount(); i++) {
        const GestureStroke* expectedStroke = expectedGesture.getStrokes().at(i);
        const GestureStroke* observedStroke = observedGesture.getStrokes().at(i);
        ASSERT_FLOAT_EQ(expectedStroke->length, observedStroke->length);
        ASSERT_EQ(expectedStroke->points, observedStroke->points);
    }
}

// CTS testGetStrokes: initially empty; the added stroke is the first element
// (Java assertEquals(line, ...) is identity — pointer equality here).
TEST_F(GestureCts, GetStrokes) {
    ASSERT_EQ(0u, mGesture.getStrokes().size());
    GestureStroke* line = LineGestureStrokeHelper::createLineGesture();
    mGesture.addStroke(line);  // Gesture owns and deletes the stroke
    ASSERT_EQ(1u, mGesture.getStrokes().size());
    ASSERT_EQ(line, mGesture.getStrokes().at(0));
}

// CTS testGetStrokesCount.
TEST_F(GestureCts, GetStrokesCount) {
    ASSERT_EQ(0, mGesture.getStrokesCount());
    mGesture.addStroke(LineGestureStrokeHelper::createLineGesture());
    ASSERT_EQ(1, mGesture.getStrokesCount());
}

// CTS testGetBoundingBox: the gesture bounding box is the same as the
// bounding box of the individual gesture stroke.
TEST_F(GestureCts, GetBoundingBox) {
    mGesture.addStroke(LineGestureStrokeHelper::createLineGesture());
    LineGestureStrokeHelper::assertLineBoundingBox(mGesture.getBoundingBox());
}

// CTS testToPath: the path bounds are the square (0,0)-(MIDWAY,MIDWAY) box.
// EXPECTED RED (framework): cdroid Path::computeBounds(RectF&, bool) measures
// cairo stroke extents (line width 2) — the diagonal path comes back as
// (-0.707,-0.707)-(10.707,10.707) instead of Android's control-point bounds
// (0,0)-(10,10) (android-36 Path.java:306,318 computeBounds). Honest CTS
// expectation kept; first failing assert: EXPECT_FLOAT_EQ(10, bounds.bottom()).
TEST_F(GestureCts, ToPath) {
    mGesture.addStroke(LineGestureStrokeHelper::createLineGesture());
    std::unique_ptr<cdroid::Path> path(mGesture.toPath());  // caller-owned
    LineGestureStrokeHelper::assertLineBoundingBox(*path);
}

// CTS testToPathPath: a null argument allocates a fresh path, and a provided
// path is used in the construction (same pointer returned).
// EXPECTED RED (framework): same computeBounds stroke-extents divergence as
// ToPath — both assertLineBoundingBox legs fail on the inflated bounds.
TEST_F(GestureCts, ToPathPath) {
    mGesture.addStroke(LineGestureStrokeHelper::createLineGesture());
    // Path is valid when a null argument is passed in.
    std::unique_ptr<cdroid::Path> nullArgPath(mGesture.toPath(nullptr));
    LineGestureStrokeHelper::assertLineBoundingBox(*nullArgPath);
    cdroid::Path myPath;
    cdroid::Path* generatedPath = mGesture.toPath(&myPath);
    // The provided path argument was used in the construction.
    ASSERT_EQ(&myPath, generatedPath);
    // ...and it was valid.
    LineGestureStrokeHelper::assertLineBoundingBox(*generatedPath);
}

// CTS testReadWriteToParcel: Gesture can be written into and read from a
// Parcel with all attributes equal.
// MISSING SURFACE (framework, for the literal port): Parcel support is not
// ported — gesture.h keeps writeToParcel/CREATOR #if 0. Needed from
// android-36 ~/Android/Sdk/sources/android-36/android/gesture/Gesture.java:
//   :283 Parcelable.Creator<Gesture> CREATOR  (:284 createFromParcel(Parcel),
//      :306 newArray(int))
//   :311 public void writeToParcel(Parcel out, int flags)
//   :334 public int describeContents()
// AOSP's writeToParcel delegates to Gesture.serialize(DataOutputStream) and
// createFromParcel reads back through Gesture.deserialize(DataInputStream),
// so until Parcel lands the case runs that exact seam with a
// std::stringstream playing the Parcel byte buffer — live, not skipped.
// Round-trip history: GestureIOHelper::readLong used to OR byte 6 twice and
// never read byte 7 (src/gui/gesture/gesturestore.cc:316-321), loading the
// ID 0x20242024+n back as 0x20242020 and failing assertGesturesEquals'
// first assert (the CTS getID equality). The byte-7 OR term was fixed
// alongside this batch — AOSP round-trips the ID exactly via
// DataOutputStream.writeLong/DataInputStream.readLong — so all attributes
// now compare equal and the case runs green.
TEST_F(GestureCts, ReadWriteToParcel) {
    std::ostringstream outStream;  // CTS Parcel.obtain()
    mGesture.addStroke(LineGestureStrokeHelper::createLineGesture());
    mGesture.serialize(outStream);                 // CTS writeToParcel(parcel, 0)
    std::istringstream inStream(outStream.str());  // CTS parcel.setDataPosition(0)
    std::unique_ptr<Gesture> readGesture(Gesture::deserialize(inStream));
    // Check that all attributes are equal (CTS GestureComparator).
    assertGesturesEquals(mGesture, *readGesture);
}

}  // namespace
