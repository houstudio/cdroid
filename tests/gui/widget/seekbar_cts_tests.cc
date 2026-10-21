// Port of AOSP CTS SeekBarTest
// (cts/tests/tests/widget/src/android/widget/cts/SeekBarTest.java,
//  android-16.0.0_r4 tree).
//
// Not ported:
//  - the 4-arg (defStyleRes) ctor arms of testConstructor with the
//    Widget_DeviceDefault/Material_SeekBar styles — the port has only the
//    3-arg ctor chain.
// Adapted:
//  - the CTS injects pointer events through Instrumentation.sendPointerSync
//    at the view's on-screen coordinates; the port dispatches the same
//    event sequence (DOWN at the bar's top-left, MOVE/UP at horizontal
//    center) directly through SeekBar.dispatchTouchEvent — view-local
//    coordinates, same pipeline the numberpicker_cts port uses.
//  - the setup's system-gesture exclusion rect dance has no CDROID
//    counterpart (WindowInsets/system gestures are not ported); the seekbar
//    is attached and laid out on the shared stage instead.
#include <gtest/gtest.h>
#include <core/app.h>   // fine-grained (no umbrella cdroid.h)
#include <widget/seekbar.h>
#include <widget/absseekbar.h>
#include <view/motionevent.h>
#include <core/systemclock.h>
#include <widget/internal_R.h>
#include <guienvironment.h>
#include "R.h"

using namespace cdroid;

namespace {

class SeekBarCts : public testing::Test {
protected:
    LinearLayout* mHost = nullptr;
    SeekBar* mSeekBar = nullptr;

    void SetUp() override {
        /* CTS SeekBarCtsActivity hosts the bar inside a LinearLayout. That is
         * behaviorally load-bearing: LinearLayout overrides
         * shouldDelayChildPressedState() to false (AOSP LinearLayout.java:328),
         * so the bar is NOT in a scrolling container and ACTION_DOWN drags
         * immediately (AbsSeekBar startDrag). The stage's content FrameLayout
         * inherits the ViewGroup default (true, AOSP ViewGroup.java:8071),
         * which defers the drag start behind the long-press arm — an
         * AOSP-faithful difference in the HOST, not the framework. */
        mHost = new LinearLayout(&App::getInstance());
        mHost->setOrientation(LinearLayout::VERTICAL);
        // SeekBarCtsActivity hosts a full-width bar; give it a fixed size so
        // the horizontal-center event coordinates are deterministic.
        mSeekBar = new SeekBar(&App::getInstance());
        // seekbar_layout.xml: android:max="100" android:progress="50" — the
        // DOWN-at-the-left-corner leg must actually CHANGE the progress for
        // onProgressChanged(fromUser=true) to fire (AOSP setProgressInternal
        // no-ops an unchanged value).
        mSeekBar->setMax(100);
        mSeekBar->setProgress(50);
        mSeekBar->setLayoutParams(new LinearLayout::LayoutParams(320, 64));
        mHost->addView(mSeekBar, 0);
        GUIEnvironment::content()->addView(mHost, 0);
        pumpFor(150);
    }

    void TearDown() override {
        GUIEnvironment::content()->removeView(mHost);
        pumpFor(50);
        delete mHost;   // frees the bar with the tree
        mSeekBar = nullptr;
        pumpFor(50);
    }
};

TEST_F(SeekBarCts, Constructor) {
    SeekBar a(&App::getInstance());
    SeekBar b(&App::getInstance(), nullptr);
    SeekBar c(&App::getInstance(), nullptr, cdroid::internal::R::attr::seekBarStyle);
    // The CTS's remaining arms use the 4-arg (defStyleRes) ctor with
    // Widget_DeviceDefault/Material_SeekBar styles — see file header.
}

TEST_F(SeekBarCts, SetOnSeekBarChangeListener) {
    int starts = 0;
    int progressChanges = 0;
    int progressChangesFromUser = 0;
    int stops = 0;
    SeekBar::OnSeekBarChangeListener listener;
    listener.onStartTrackingTouch = [&starts](SeekBar&) { starts++; };
    listener.onProgressChanged = [&progressChanges, &progressChangesFromUser](
            SeekBar&, int /*progress*/, bool fromUser) {
        progressChanges++;
        if (fromUser) progressChangesFromUser++;
    };
    listener.onStopTrackingTouch = [&stops](SeekBar&) { stops++; };

    mSeekBar->setOnSeekBarChangeListener(listener);
    ASSERT_EQ(0, starts);
    ASSERT_EQ(0, progressChanges);
    ASSERT_EQ(0, stops);

    // The CTS's seekBarXY[] (getLocationOnScreen) maps to view-local (0, 0)
    // under direct dispatch: ACTION_DOWN at the bar's top-left corner.
    const nsecs_t downTime = SystemClock::uptimeMillis();
    MotionEvent* event = MotionEvent::obtain(downTime, downTime,
            MotionEvent::ACTION_DOWN, 0.f, 0.f, 0);
    mSeekBar->dispatchTouchEvent(*event);
    event->recycle();
    pumpFor(50);
    ASSERT_EQ(1, starts) << "onStartTrackingTouch must fire exactly once on DOWN";
    // while starting to track, the progress is changed also
    ASSERT_GE(progressChanges, 1);
    ASSERT_GE(progressChangesFromUser, 1);

    // reset(mockChangeListener)
    starts = progressChanges = progressChangesFromUser = stops = 0;

    // ACTION_MOVE to the horizontal center of the bar.
    const nsecs_t moveTime = SystemClock::uptimeMillis();
    event = MotionEvent::obtain(downTime, moveTime, MotionEvent::ACTION_MOVE,
            (float) (mSeekBar->getWidth() >> 1), 0.f, 0);
    mSeekBar->dispatchTouchEvent(*event);
    event->recycle();
    pumpFor(50);
    ASSERT_GE(progressChanges, 1);
    ASSERT_GE(progressChangesFromUser, 1);

    starts = progressChanges = progressChangesFromUser = stops = 0;

    // ACTION_UP at the same position ends the tracking.
    const nsecs_t upTime = SystemClock::uptimeMillis();
    event = MotionEvent::obtain(downTime, upTime, MotionEvent::ACTION_UP,
            (float) (mSeekBar->getWidth() >> 1), 0.f, 0);
    mSeekBar->dispatchTouchEvent(*event);
    event->recycle();
    pumpFor(50);
    ASSERT_EQ(1, stops) << "onStopTrackingTouch must fire exactly once on UP";
}

}  // namespace
