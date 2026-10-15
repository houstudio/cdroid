// Port of AOSP CTS ScaleGestureDetectorTest.java (android.view.ScaleGestureDetector),
// android-16 CTS tree (r4):
//   tests/tests/view/src/android/view/cts/ScaleGestureDetectorTest.java
//   tests/tests/view/src/android/view/cts/ScaleGestureDetectorCtsActivity.java
// (activity fixture replicated below).
//
// CDROID deltas / framework gaps (android-36 signatures cited):
//  - ScaleGestureDetector.SimpleOnScaleGestureListener (no-op defaults) maps to
//    a default-constructed OnScaleGestureListener (empty std::functions); the
//    detector guards every call site, so the no-op semantics carry over.
//  - ScaleGestureDetector(Context, OnScaleGestureListener, Handler) is not
//    ported; only the two-argument ctor exists (ScaleGestureDetector.java:201).
//    Cited in testConstructor.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <view/scalegesturedetector.h>
#include <view/motionevent.h>
#include <view/viewconfiguration.h>
#include <memory>

using namespace cdroid;

class ScaleGestureDetectorCts : public testing::Test {
protected:
    void SetUp() override {
        mActivity = &App::getInstance(); // ScaleGestureDetectorCtsActivity context
        // ScaleGestureDetectorCtsActivity.onCreate: detector + a
        // SimpleOnScaleGestureListener (+ Handler in AOSP; the Handler face is
        // not ported).
        ScaleGestureDetector::OnScaleGestureListener simpleListener;
        mScaleGestureDetector = std::make_unique<ScaleGestureDetector>(mActivity,
                simpleListener);

        mGestureHasCrossedBackIntoSlopRadius = false;
        mFakeUptimeMs = 0;
        // Value of mSpanSlop copied from ScaleGestureDetector.
        // Consider making it @VisibleForTesting.
        mSpanSlop = ViewConfiguration::get(mActivity).getScaledTouchSlop() * 2;
    }

    // MotionEvent.obtain(0L, mFakeUptimeMs, action, x, y, 0) fed to the
    // detector, then mFakeUptimeMs += 50L.
    void performTouch(int action, float x, float y) {
        MotionEvent* e = MotionEvent::obtain(0L, mFakeUptimeMs, action, x, y, 0);
        mScaleGestureDetector->onTouchEvent(*e);
        e->recycle();
        mFakeUptimeMs += 50L;
    }

    Context* mActivity = nullptr;
    std::unique_ptr<ScaleGestureDetector> mScaleGestureDetector;

    bool mGestureHasCrossedBackIntoSlopRadius = false;
    long mFakeUptimeMs = 0;
    int mSpanSlop = 0;
};

TEST_F(ScaleGestureDetectorCts, testConstructor) {
    ScaleGestureDetector::OnScaleGestureListener simpleListener;
    ScaleGestureDetector detector(mActivity, simpleListener);
    // CTS also constructs the Handler form — framework gap:
    //   ScaleGestureDetector.java:201  public ScaleGestureDetector(@NonNull Context context,
    //           @NonNull OnScaleGestureListener listener, @Nullable Handler handler)
    GTEST_SKIP() << "framework gap: ScaleGestureDetector(Context, listener, Handler) not "
                    "ported (ScaleGestureDetector.java:201); the two-argument form above "
                    "was constructed";
}

TEST_F(ScaleGestureDetectorCts, testAccessStylusScaleEnabled) {
    EXPECT_TRUE(mScaleGestureDetector->isStylusScaleEnabled());
    mScaleGestureDetector->setStylusScaleEnabled(true);

    mScaleGestureDetector->setStylusScaleEnabled(false);
    EXPECT_FALSE(mScaleGestureDetector->isStylusScaleEnabled());
}

TEST_F(ScaleGestureDetectorCts, testGetScaleFactor_whenGestureCrossesBackInsideSlopRadius_returns1) {
    ScaleGestureDetector::OnScaleGestureListener listener;
    listener.onScale = [this](ScaleGestureDetector& detector) {
        if (mGestureHasCrossedBackIntoSlopRadius) {
            // Assert.assertEquals(1.f, mScaleGestureDetector.getScaleFactor(), .0001F)
            EXPECT_NEAR(1.f, detector.getScaleFactor(), .0001F);
        }
        return true;
    };
    listener.onScaleBegin = [](ScaleGestureDetector&) { return true; };
    listener.onScaleEnd = [](ScaleGestureDetector&) {};
    mScaleGestureDetector = std::make_unique<ScaleGestureDetector>(mActivity, listener);

    const float xValue = 500.f;
    const float startY = 500.f;
    const float slopRadius = mSpanSlop / 2.f;
    // Simulate a Double tap and drag outside the slop zone
    performTouch(MotionEvent::ACTION_DOWN, xValue, startY);
    performTouch(MotionEvent::ACTION_UP, xValue, startY);
    performTouch(MotionEvent::ACTION_DOWN, xValue, startY);
    performTouch(MotionEvent::ACTION_MOVE, xValue, startY + slopRadius + 1);
    // Continue drag with 2 subsequent events that cross back into slop zone
    performTouch(MotionEvent::ACTION_MOVE, xValue, startY + slopRadius - 1);
    mGestureHasCrossedBackIntoSlopRadius = true;
    performTouch(MotionEvent::ACTION_MOVE, xValue, startY + slopRadius - 2);
}
