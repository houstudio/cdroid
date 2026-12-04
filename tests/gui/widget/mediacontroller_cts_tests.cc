// AOSP CTS MediaControllerTest port (android-16).
// Source: /home/houzh/Android/Cts/tests/tests/widget/src/android/widget/cts/
//   MediaControllerTest.java (Apache 2.0) — 7 @Test methods.
//
// The framework face this suite drives is the full android-36 alignment
// (floating panel window, field-initialized listeners, MediaPlayerControl as
// an interface): show()/hide() really place the panel over the anchor.
//
// FULL @Test LEDGER (AOSP method -> status/mapping):
//   testConstructor .............. EXECUTABLE Constructor
//        null-attrs / useFastForward / single-arg arms + the null-attrs arm
//        for the XML AttributeSet arm (R.layout.mediacontroller_layout via
//        XmlPullParser — the port hands out no parser-built AttributeSet;
//        the ACTV-suite precedent).
//   testMediaController .......... EXECUTABLE MediaController
//        show() before setAnchorView is inert (never shows); after anchoring
//        it shows; the (context, false) controller shows too.
//   testShow ..................... EXECUTABLE Show
//        show -> hide -> show(2000) legs; the AOSP PollingCheck.waitFor(500,
//        isShowing) maps to pumpFor(500) then still-showing (the timeout
//        outlives the poll window; AOSP notes the still-showing oddity).
//   testOnBackInvokedCallback .... EXECUTABLE OnBackInvokedCallback
//        show(0) (no auto-fade), the panel's window takes focus, and
//        KEYCODE_BACK dismisses it. The AOSP predictive-back dispatcher is
//        not ported — BACK rides the dispatchKeyEvent path (consumed ->
//        hide()), which is the same observable contract. Keys go through
//        WindowManager::processEvent (the hardware front door; routed to the
//        top focusable window = the shown panel).
//   testOnTrackballEvent ......... EXECUTABLE OnTrackballEvent
//        AOSP drives VideoView.setMediaController + sendTrackballEventSync —
//        VideoView is not ported, and AOSP's own delivery is VideoView ->
//        the controller's onTrackballEvent directly (the controller has no
//        window before it shows), so the port calls onTrackballEvent with a
//        fresh MotionEvent::obtain at the anchor center and asserts the
//        show(sDefaultTimeout) contract.
//   testSetEnabled ............... EXECUTABLE SetEnabled
//        AOSP's isEnabled pair + the setEnabled body's documented button
//        contract (next/prev enabled only with listeners installed).
//   testSetPrevNextListeners ..... EXECUTABLE SetPrevNextListeners
//        AOSP smoke + the javadoc contract: prev/next are GONE until
//        setPrevNextListeners, VISIBLE after (asserted through the
//        controller's own view tree via findViewById).
//
// FIXTURE:
//   - MediaControllerCtsActivity's R.id.mediacontroller_videoview is a
//     VideoView; VideoView is unported, so the anchor is a plain View with
//     explicit FrameLayout::LayoutParams geometry (200x150) on the content
//     pane, pumped 80ms so getLocationOnScreen/getWidth are real for
//     updateFloatingWindowLayout.
//   - Every controller owns its floating Window; TearDown deletes the
//     controllers (the dtor detaches the panel from the window, removes it
//     from the WindowManager, and frees it) and removes the anchor.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <widget/mediacontroller.h>
#include <widget/framelayout.h>
#include <core/windowmanager.h>
#include <guienvironment.h>
#include <widget/internal_R.h>

using namespace cdroid;

namespace {

/* AOSP MockMediaPlayerControl (MediaControllerTest.java:292-340), verbatim. */
class MockMediaPlayerControl : public MediaController::MediaPlayerControl {
private:
    bool mIsPlaying = false;
    int mPosition = 0;
public:
    void start() override { mIsPlaying = true; }
    void pause() override { mIsPlaying = false; }
    int getDuration() override { return 0; }
    int getCurrentPosition() override { return mPosition; }
    void seekTo(int pos) override { mPosition = pos; }
    bool isPlaying() override { return mIsPlaying; }
    int getBufferPercentage() override { return 0; }
    bool canPause() override { return true; }
    bool canSeekBackward() override { return true; }
    bool canSeekForward() override { return true; }
    int getAudioSessionId() override { return 0; }
};

class MediaControllerCts : public testing::Test {
protected:
    Context* mCtx = &App::getInstance();
    View* mAnchor = nullptr;   // R.id.mediacontroller_videoview (VideoView stand-in)
    std::vector<MediaController*> mControllers;   // deleted in TearDown

    void SetUp() override {
        mAnchor = new View(mCtx);
        mAnchor->setLayoutParams(new FrameLayout::LayoutParams(200, 150));
        GUIEnvironment::content()->addView(mAnchor, 0);
        pumpFor(80);   // real location/size for updateFloatingWindowLayout
    }

    void TearDown() override {
        for (MediaController* c : mControllers) delete c;
        mControllers.clear();
        if (mAnchor->getParent() != nullptr)
            GUIEnvironment::content()->removeView(mAnchor);
        delete mAnchor;   // fixture-owned (vg: 7 blocks when left to the heap)
        mAnchor = nullptr;
        pumpFor(50);
    }

    MediaController* track(MediaController* c) {
        mControllers.push_back(c);
        return c;
    }

    /* The AOSP fixture's wired-up controller: player set, anchored, shown. */
    MediaController* makeShownController(bool useFastForward = true) {
        MediaController* c = track(new MediaController(mCtx, useFastForward));
        c->setMediaPlayer(&mMockPlayer);
        c->setAnchorView(mAnchor);
        return c;
    }

    MockMediaPlayerControl mMockPlayer;
};

// CTS testConstructor (@UiThreadTest): the context / useFastForward arms.
// The XML-parser AttributeSet arm is not portable (see the ledger).
TEST_F(MediaControllerCts, Constructor) {
    delete new MediaController(mCtx, nullptr);
    delete new MediaController(mCtx, true);
    delete new MediaController(mCtx);
    delete new MediaController(mCtx, nullptr, 0);
}

// CTS testMediaController (@UiThreadTest).
TEST_F(MediaControllerCts, MediaController) {
    MediaController* controller = track(new MediaController(mCtx));
    controller->setMediaPlayer(&mMockPlayer);

    ASSERT_FALSE(controller->isShowing());
    controller->show();
    // setAnchorView() must be called before show(),
    // otherwise MediaController never shows.
    ASSERT_FALSE(controller->isShowing());

    controller->setAnchorView(mAnchor);

    controller->show();
    pumpFor(80);
    ASSERT_TRUE(controller->isShowing());

    // ideally test would trigger pause/play/ff/rew here and test response, but no way
    // to trigger those actions from MediaController

    controller = track(new MediaController(mCtx, false));
    controller->setMediaPlayer(&mMockPlayer);
    controller->setAnchorView(mAnchor);

    controller->show();
    pumpFor(80);
    ASSERT_TRUE(controller->isShowing());
}

// CTS testShow: show/hide/show(2000) legs with draw-sync between each.
TEST_F(MediaControllerCts, Show) {
    MediaController* controller = makeShownController(true);
    ASSERT_FALSE(controller->isShowing());

    controller->show();
    pumpFor(80);
    ASSERT_TRUE(controller->isShowing());

    controller->hide();
    pumpFor(80);
    ASSERT_FALSE(controller->isShowing());

    const int timeout = 2000;
    controller->show(timeout);
    pumpFor(80);
    ASSERT_TRUE(controller->isShowing());

    // AOSP PollingCheck.waitFor(500, mMediaController::isShowing): the
    // controller is still showing for the whole poll window (the 2000ms
    // fade-out outlives it — AOSP notes this as a possible bug).
    pumpFor(500);
    ASSERT_TRUE(controller->isShowing());
}

// CTS testOnBackInvokedCallback: show(0), focus moves to the panel, and
// KEYCODE_BACK dismisses it.
TEST_F(MediaControllerCts, OnBackInvokedCallback) {
    MediaController* controller = makeShownController(true);

    // Setting 0 to "timeout" means that MediaController won't be
    // automatically closed.
    controller->show(0);
    pumpFor(120);
    ASSERT_TRUE(controller->isShowing());
    /* AOSP additionally waits for the activity to LOSE window focus and the
       panel to GAIN it; View::hasWindowFocus is protected in the port, so
       the focus leg rides the BACK delivery below (keys only reach the
       panel's dispatchKeyEvent through the top-focusable-window routing if
       the focus transfer happened). */

    // Make sure that KEYCODE_BACK can still dismiss the MediaController —
    // fresh DOWN+UP pair through the hardware front door (routes to the top
    // focusable window, the shown panel; its dispatchKeyEvent consumes BACK
    // and hides).
    const int64_t now = SystemClock::uptimeMillis();
    KeyEvent* down = KeyEvent::obtain(now, now, KeyEvent::ACTION_DOWN,
            KeyEvent::KEYCODE_BACK, 0, 0, 0, 0, 0, InputDevice::SOURCE_KEYBOARD);
    KeyEvent* up = KeyEvent::obtain(now, now + 10, KeyEvent::ACTION_UP,
            KeyEvent::KEYCODE_BACK, 0, 0, 0, 0, 0, InputDevice::SOURCE_KEYBOARD);
    WindowManager::getInstance().processEvent(*down);
    WindowManager::getInstance().processEvent(*up);
    down->recycle();
    up->recycle();
    pumpFor(200);

    ASSERT_FALSE(controller->isShowing());
}

// CTS testOnTrackballEvent: the trackball shows the controller (AOSP drives
// it through VideoView, which owns the controller hookup; the delivery lands
// in MediaController.onTrackballEvent directly — see the ledger).
TEST_F(MediaControllerCts, OnTrackballEvent) {
    MediaController* controller = track(new MediaController(mCtx));
    controller->setMediaPlayer(&mMockPlayer);
    controller->setAnchorView(mAnchor);
    ASSERT_FALSE(controller->isShowing());

    int xy[2] = {0, 0};
    mAnchor->getLocationOnScreen(xy);
    const float x = xy[0] + mAnchor->getWidth() / 2.0f;
    const float y = xy[1] + mAnchor->getHeight() / 2.0f;
    const int64_t now = SystemClock::uptimeMillis();
    MotionEvent* event = MotionEvent::obtain(now, now + 10,
            MotionEvent::ACTION_DOWN, x, y, 0);
    controller->onTrackballEvent(*event);
    event->recycle();
    pumpFor(80);

    ASSERT_TRUE(controller->isShowing());
}

// CTS testSetEnabled (@UiThreadTest): the isEnabled pair plus the setEnabled
// body's next/prev button contract.
TEST_F(MediaControllerCts, SetEnabled) {
    MediaController* controller = track(new MediaController(mCtx));
    controller->setAnchorView(mAnchor);
    controller->setMediaPlayer(&mMockPlayer);

    View::OnClickListener mockNextClickListener = [](View&) {};
    View::OnClickListener mockPrevClickListener = [](View&) {};
    controller->setPrevNextListeners(mockNextClickListener, mockPrevClickListener);

    controller->show();
    pumpFor(80);

    View* nextButton = controller->findViewById(internal::R::id::next);
    View* prevButton = controller->findViewById(internal::R::id::prev);
    ASSERT_NE(nullptr, nextButton);
    ASSERT_NE(nullptr, prevButton);

    controller->setEnabled(true);
    ASSERT_TRUE(controller->isEnabled());
    ASSERT_TRUE(nextButton->isEnabled());
    ASSERT_TRUE(prevButton->isEnabled());

    controller->setEnabled(false);
    ASSERT_FALSE(controller->isEnabled());
    ASSERT_FALSE(nextButton->isEnabled());
    ASSERT_FALSE(prevButton->isEnabled());
}

// CTS testSetPrevNextListeners (@UiThreadTest): AOSP is a smoke; the javadoc
// contract (prev/next GONE until set, VISIBLE after) is asserted through the
// controller's own view tree.
TEST_F(MediaControllerCts, SetPrevNextListeners) {
    MediaController* controller = track(new MediaController(mCtx));
    controller->setAnchorView(mAnchor);
    controller->setMediaPlayer(&mMockPlayer);
    pumpFor(50);

    View* nextButton = controller->findViewById(internal::R::id::next);
    View* prevButton = controller->findViewById(internal::R::id::prev);
    ASSERT_NE(nullptr, nextButton);
    ASSERT_NE(nullptr, prevButton);
    ASSERT_EQ(View::GONE, nextButton->getVisibility());
    ASSERT_EQ(View::GONE, prevButton->getVisibility());

    View::OnClickListener mockNextClickListener = [](View&) {};
    View::OnClickListener mockPrevClickListener = [](View&) {};
    controller->setPrevNextListeners(mockNextClickListener, mockPrevClickListener);

    ASSERT_EQ(View::VISIBLE, nextButton->getVisibility());
    ASSERT_EQ(View::VISIBLE, prevButton->getVisibility());
    ASSERT_TRUE(nextButton->isEnabled());
    ASSERT_TRUE(prevButton->isEnabled());
}

}  // namespace
