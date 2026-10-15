// Port of AOSP CTS GestureDetectorTest.java (android.view.GestureDetector),
// android-16 CTS tree (r4):
//   tests/tests/view/src/android/view/cts/GestureDetectorTest.java
//   tests/tests/view/src/android/view/cts/GestureDetectorCtsActivity.java
// (activity fixture replicated below; helpers are local classes).
//
// CDROID deltas / framework gaps (android-36 signatures cited):
//  - GestureDetector(OnGestureListener, Handler) and GestureDetector(OnGestureListener)
//    (the deprecated listener-first ctors) are not ported; only the context-based
//    pair exists. Cited in testConstructor.
//  - testConstructorNullListener drives new GestureDetector(null) -> NPE; a C++
//    const-reference listener parameter cannot carry "null listener". Cited in
//    the case body.
//  - The Mockito mock of GestureDetector.SimpleOnGestureListener becomes a local
//    recording listener: doReturn(true) stubs (onDown/onFling/onScroll/
//    onSingleTapUp) map to lambdas returning true; the unstubbed onContextClick
//    returns false (Mockito boolean default) and records the delivered event so
//    verify(times(n)).onContextClick(event) maps to counting deliveries of that
//    exact MotionEvent instance (MotionEvent has no equals -> Mockito identity).
//
// NOTE: sibling gesture_cts_tests.cc keeps an earlier android-12-era port of the
// same CTS family under the GestureCts suite (it also hosts android.gesture
// GestureTest). This file is the android-16 (r4) verbatim suite and shares
// neither fixture nor case names with it.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <view/gesturedetector.h>
#include <view/motionevent.h>
#include <view/viewconfiguration.h>
#include <core/handler.h>
#include <core/systemclock.h>
#include <memory>
#include <vector>

using namespace cdroid;

namespace {

constexpr float X_3F = 3.0f;
constexpr float Y_4F = 4.0f;

// GestureDetectorCtsActivity's Mockito mock of SimpleOnGestureListener: one
// Java object implementing OnGestureListener / OnDoubleTapListener /
// OnContextClickListener; exposed here as the three listener faces wired to
// the same recorder.
class MockSimpleOnGestureListener {
public:
    // verify(mListener, times(n)).onContextClick(ev): count deliveries of that
    // exact event instance.
    std::vector<MotionEvent*> onContextClickEvents;

    bool onContextClick(MotionEvent& e) {
        onContextClickEvents.push_back(&e);
        return false; // unstubbed Mockito boolean default
    }

    int onContextClickCount(const MotionEvent* e) const {
        int n = 0;
        for (MotionEvent* delivered : onContextClickEvents) {
            n += (delivered == e) ? 1 : 0;
        }
        return n;
    }

    // verify(mListener, never()).onContextClick(any(MotionEvent.class))
    int onContextClickTotal() const { return static_cast<int>(onContextClickEvents.size()); }

    // SimpleOnGestureListener stubs with doReturn(true) (activity onCreate).
    GestureDetector::OnGestureListener onGestureListener() const {
        GestureDetector::OnGestureListener l;
        l.onDown = [](MotionEvent&) { return true; };
        l.onFling = [](MotionEvent*, MotionEvent&, float, float) { return true; };
        l.onScroll = [](MotionEvent*, MotionEvent&, float, float) { return true; };
        l.onSingleTapUp = [](MotionEvent&) { return true; };
        return l;
    }

    // The same mock is also registered as OnDoubleTapListener; nothing is
    // stubbed there, so empty functions (guarded by the detector) are the
    // false-returning defaults.
    GestureDetector::OnDoubleTapListener onDoubleTapListener() const {
        return GestureDetector::OnDoubleTapListener();
    }

    GestureDetector::OnContextClickListener contextClickListener() {
        GestureDetector::OnContextClickListener l;
        l = [this](MotionEvent& e) { return onContextClick(e); };
        return l;
    }
};

} // namespace

class GestureDetectorCts : public testing::Test {
protected:
    void SetUp() override {
        mActivity = &App::getInstance(); // GestureDetectorCtsActivity context
        mListener = std::make_unique<MockSimpleOnGestureListener>();
        mHandler = std::make_unique<Handler>(); // new Handler(Looper.getMainLooper())

        // GestureDetectorCtsActivity.onCreate wiring.
        mGestureDetector = std::make_unique<GestureDetector>(mActivity,
                mListener->onGestureListener(), mHandler.get());
        mGestureDetector->setOnDoubleTapListener(mListener->onDoubleTapListener());
        mGestureDetector->setContextClickListener(mListener->contextClickListener());

        mDownTime = SystemClock::uptimeMillis();
        mEventTime = SystemClock::uptimeMillis();
        mButtonPressPrimaryMotionEvent = MotionEvent::obtain(mDownTime, mEventTime,
                MotionEvent::ACTION_BUTTON_PRESS, X_3F, Y_4F, 0);
        mButtonPressPrimaryMotionEvent->setActionButton(MotionEvent::BUTTON_STYLUS_PRIMARY);

        mButtonPressSecondaryMotionEvent = MotionEvent::obtain(mDownTime, mEventTime,
                MotionEvent::ACTION_BUTTON_PRESS, X_3F, Y_4F, 0);
        mButtonPressSecondaryMotionEvent->setActionButton(MotionEvent::BUTTON_SECONDARY);
    }

    void TearDown() override {
        // The detector's dtor releases its own borrowed events first (declaration
        // order below makes it die before the fixture-owned handler/listener).
        mGestureDetector.reset();
        if (mButtonPressPrimaryMotionEvent) {
            mButtonPressPrimaryMotionEvent->recycle();
            mButtonPressPrimaryMotionEvent = nullptr;
        }
        if (mButtonPressSecondaryMotionEvent) {
            mButtonPressSecondaryMotionEvent->recycle();
            mButtonPressSecondaryMotionEvent = nullptr;
        }
    }

    Context* mActivity = nullptr;
    std::unique_ptr<MockSimpleOnGestureListener> mListener;
    std::unique_ptr<Handler> mHandler;
    std::unique_ptr<GestureDetector> mGestureDetector;

    int64_t mDownTime = 0;
    int64_t mEventTime = 0;
    MotionEvent* mButtonPressPrimaryMotionEvent = nullptr;
    MotionEvent* mButtonPressSecondaryMotionEvent = nullptr;
};

TEST_F(GestureDetectorCts, testConstructor) {
    MockSimpleOnGestureListener listener;
    Handler handler;
    GestureDetector withHandler(mActivity, listener.onGestureListener(), &handler);
    GestureDetector withoutHandler(mActivity, listener.onGestureListener());
    // Remaining CTS forms are the deprecated listener-first ctors:
    //   GestureDetector.java:370  public GestureDetector(@NonNull OnGestureListener listener,
    //                                                       @Nullable Handler handler)
    //   GestureDetector.java:387  public GestureDetector(@NonNull OnGestureListener listener)
    GTEST_SKIP() << "framework gap: listener-first GestureDetector ctors not ported "
                    "(GestureDetector.java:370 / :387); the context-based pair above "
                    "was constructed";
}

TEST_F(GestureDetectorCts, testConstructorNullListener) {
    // CTS: new GestureDetector(null) must throw NullPointerException. The null
    // check lives in the listener-first ctor chain:
    //   GestureDetector.java:387  public GestureDetector(@NonNull OnGestureListener listener)
    //   GestureDetector.java:490  throw new NullPointerException(
    //                                  "OnGestureListener must not be null")
    // CDROID's ctors take const OnGestureListener& — "null listener" is not
    // expressible and no null check exists in the ported ctor.
    GTEST_SKIP() << "framework gap: GestureDetector(OnGestureListener) listener-first ctor "
                    "absent (GestureDetector.java:387) so its NPE check "
                    "(GestureDetector.java:490) cannot be driven";
}

TEST_F(GestureDetectorCts, testLongpressEnabled) {
    mGestureDetector->setIsLongpressEnabled(true);
    EXPECT_TRUE(mGestureDetector->isLongpressEnabled());
    mGestureDetector->setIsLongpressEnabled(false);
    EXPECT_FALSE(mGestureDetector->isLongpressEnabled());
}

TEST_F(GestureDetectorCts, testOnSetContextClickListener) {
    // setContextClickListener(null): a default-constructed OnContextClickListener
    // is the C++ "null" (CallbackBase::operator bool() is false for it).
    mGestureDetector->setContextClickListener(GestureDetector::OnContextClickListener());
    mGestureDetector->onGenericMotionEvent(*mButtonPressPrimaryMotionEvent);
    // verify(mListener, never()).onContextClick(any(MotionEvent.class))
    EXPECT_EQ(0, mListener->onContextClickTotal());

    mGestureDetector->setContextClickListener(mListener->contextClickListener());
    mGestureDetector->onGenericMotionEvent(*mButtonPressPrimaryMotionEvent);
    // verify(mListener, times(1)).onContextClick(mButtonPressPrimaryMotionEvent)
    EXPECT_EQ(1, mListener->onContextClickCount(mButtonPressPrimaryMotionEvent));
}

TEST_F(GestureDetectorCts, testOnContextClick) {
    // Direct invocation of the listener (the mock's own method), then a
    // secondary-button press routed through the detector's already-installed
    // context click listener (activity onCreate).
    mListener->onContextClick(*mButtonPressPrimaryMotionEvent);
    // verify(mListener, times(1)).onContextClick(mButtonPressPrimaryMotionEvent)
    EXPECT_EQ(1, mListener->onContextClickCount(mButtonPressPrimaryMotionEvent));

    mGestureDetector->onGenericMotionEvent(*mButtonPressSecondaryMotionEvent);
    // verify(mListener, times(1)).onContextClick(mButtonPressSecondaryMotionEvent)
    EXPECT_EQ(1, mListener->onContextClickCount(mButtonPressSecondaryMotionEvent));
}

TEST_F(GestureDetectorCts, testOnGenericMotionEvent) {
    mGestureDetector->onGenericMotionEvent(*mButtonPressPrimaryMotionEvent);
    // verify(mListener, times(1)).onContextClick(mButtonPressPrimaryMotionEvent)
    EXPECT_EQ(1, mListener->onContextClickCount(mButtonPressPrimaryMotionEvent));
}
