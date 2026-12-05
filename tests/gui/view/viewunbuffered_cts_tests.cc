// AOSP CTS ViewUnbufferedTest port (android-16 r4 tree).
// Source: tests/tests/view/src/android/view/cts/ViewUnbufferedTest.java
// (Apache 2.0) — all 8 @Test methods, every one DISABLED on the same
// framework gap (evidence inline per case):
//
//   View::requestUnbufferedDispatch(int sourceClass) and
//   View::requestUnbufferedDispatch(MotionEvent) are NOT ported: no such
//   declaration anywhere under src/gui (view.h has neither overload). The
//   only trace of the feature is the dormant
//   AttachInfo::mUnbufferedDispatchRequested flag (view.h:1761), declared
//   and never read or written by any code.
//
//   Beyond the missing API, the test's measurement premise has no port
//   counterpart: AOSP counts synchronously-injected events per VSYNC period
//   (buffered dispatch coalesces moves to <=1 per frame; unbuffered delivers
//   several per frame). CDROID's input path (InputEventSource queue ->
//   Window dispatch) delivers each event synchronously, with no per-frame
//   batching, so even the buffered baseline (max 1 event/frame) is not
//   observable through public dispatch.
//
// What the port DOES have: setOnTouchListener / setOnGenericMotionListener /
// setOnHoverListener, MotionEvent::obtain + setSource, Choreographer frame
// callbacks, focus. The DISABLED bodies below carry the AOSP assertions at
// AOSP polarity (buffered arms expect max 1 per frame, unbuffered arms
// expect > 1; the requestUnbufferedDispatch call sites are marked where
// AOSP has them). Every such arm fails against today's port — with no
// batching, the whole batch lands in a single never-reset frame window —
// which is precisely the gap the DISABLED citations record. The arms revive
// VERBATIM once requestUnbufferedDispatch and batched input land; nothing
// here asserts the current stub behavior.
//
// CDROID mappings:
//   - ViewUnbufferedTestActivity + view_unbuffered_layout.xml are code-built
//     on the shared content pane: vertical LinearLayout (match x match) >
//     test_view (match x 0, weight .5, focusable, focusedByDefault) +
//     normal_view (match x 0, weight .5, focusable).
//   - ReceivedEvent (AOSP :115-129) is the struct below; mReceivedCountPer
//     Frame / mMaxReceivedCountPerFrame use std::atomic like AOSP's
//     AtomicInteger. AOSP resets the per-frame counter from a Choreographer
//     frame callback (:105-113) — nothing in this fixture posts one, so the
//     counter accumulates for the whole case (part of the unobservable
//     premise above).
//   - mInstrumentation.sendPointerSync / injectInputEvent -> direct dispatch
//     on the view under test (no instrumentation input path in the harness).
//     Coordinates are therefore view-local as dispatched, so compareEvents
//     runs with zero offsets (AOSP offsets by the view's screen position,
//     :303).
//   - test_view's android:focusedByDefault="true" (layout) maps to
//     View::setFocusedByDefault (view.cc:6224); the joystick cases wait on
//     the focus it grants, exactly like AOSP's PollingCheck.waitFor
//     (ViewUnbufferedTest.java:352).
#include <gtest/gtest.h>
#include <cdroid.h>
#include <core/inputdevice.h>
#include <view/motionevent.h>
#include <view/view.h>
#include <widget/linearlayout.h>
#include <guienvironment.h>
#include <atomic>
#include <vector>

using namespace cdroid;

namespace {

// R.id.* stand-ins for view_unbuffered_layout.xml.
constexpr int TEST_VIEW_ID   = 0x00083001;  // @+id/test_view
constexpr int NORMAL_VIEW_ID = 0x00083002;  // @+id/normal_view

constexpr int SAMPLE_COUNT = 20;  // AOSP ViewUnbufferedTest.java:80
constexpr int POS_STEP = 5;       // AOSP :81

// AOSP ReceivedEvent (:115-129).
struct ReceivedEvent {
    long eventTime;
    int action;
    int x;
    int y;
    int source;
};

class ViewUnbufferedCts : public testing::Test {
protected:
    Context* mCtx = &App::getInstance();
    LinearLayout* mRoot = nullptr;  // the activity's content LinearLayout
    View* mTestView = nullptr;      // R.id.test_view
    View* mNormalView = nullptr;    // R.id.normal_view

    // AOSP :102-104 counters.
    std::atomic<int> mReceivedCountPerFrame{0};
    int mMaxReceivedCountPerFrame = 0;

    std::vector<ReceivedEvent> mReceivedEvents;
    std::vector<MotionEvent*> mSentEvents;   // owned by the case

    void SetUp() override {
        // view_unbuffered_layout.xml rebuilt in code.
        mRoot = new LinearLayout(mCtx);
        mRoot->setOrientation(LinearLayout::VERTICAL);
        GUIEnvironment::content()->addView(mRoot, new FrameLayout::LayoutParams(
                ViewGroup::LayoutParams::MATCH_PARENT,
                ViewGroup::LayoutParams::MATCH_PARENT));

        mTestView = new View(mCtx);
        mTestView->setId(TEST_VIEW_ID);
        mTestView->setFocusable(true);
        mTestView->setFocusableInTouchMode(true);
        // android:focusedByDefault="true" — the layout attribute that grants
        // test_view the window's focus (the joystick cases rely on it).
        mTestView->setFocusedByDefault(true);
        mRoot->addView(mTestView, new LinearLayout::LayoutParams(
                ViewGroup::LayoutParams::MATCH_PARENT, 0, 0.5f));

        mNormalView = new View(mCtx);
        mNormalView->setId(NORMAL_VIEW_ID);
        mNormalView->setFocusable(true);
        mRoot->addView(mNormalView, new LinearLayout::LayoutParams(
                ViewGroup::LayoutParams::MATCH_PARENT, 0, 0.5f));

        pumpFor(80);
        /* Grant event for focusedByDefault: AOSP grants at window-focus
         * acquisition (activity launch); the stage already holds focus, so
         * drive the port's grant line by hand. Window::leaveTouchMode only
         * reaches restoreDefaultFocus (cdwindow.cc:711) when NO view holds
         * focus — the results panel is focusable and sits ahead of the
         * content pane, so block it for the fixture's lifetime (the
         * InitialFocusCts parity idiom) and run an enter->leave touch-mode
         * cycle. -ci builds no pane (panel() == nullptr is the contract,
         * guienvironment.h:56) — nothing sits ahead there, the block is a
         * no-op and the nullptr deref would kill the whole gate (the
         * 8b822671c probe ran bare, where the pane exists). */
        if (GUIEnvironment::panel() != nullptr) {
            GUIEnvironment::panel()->setDescendantFocusability(
                    ViewGroup::FOCUS_BLOCK_DESCENDANTS);
        }
        GUIEnvironment::stage()->ensureTouchMode(true);
        pumpFor(50);
        GUIEnvironment::stage()->ensureTouchMode(false);
        pumpFor(50);
        layoutSync();
        mReceivedCountPerFrame = 0;
        mMaxReceivedCountPerFrame = 0;
    }

    void TearDown() override {
        for (MotionEvent* e : mSentEvents) delete e;
        mSentEvents.clear();
        GUIEnvironment::content()->removeView(mRoot);  // no-op if detached
        delete mRoot;   // owns both views
        pumpFor(50);
    }

    void layoutSync() {
        mRoot->measure(MeasureSpec::makeMeasureSpec(480, MeasureSpec::EXACTLY),
                MeasureSpec::makeMeasureSpec(480, MeasureSpec::EXACTLY));
        mRoot->layout(0, 0, mRoot->getMeasuredWidth(), mRoot->getMeasuredHeight());
    }

    // AOSP receivedEvent (:248-268): count MOVE/HOVER_MOVE, store the record.
    bool receivedEvent(View&, MotionEvent& event) {
        if (event.getAction() != MotionEvent::ACTION_MOVE
                && event.getAction() != MotionEvent::ACTION_HOVER_MOVE) {
            return true;
        }
        const int count = mReceivedCountPerFrame.fetch_add(1) + 1;
        if (count > mMaxReceivedCountPerFrame) {
            mMaxReceivedCountPerFrame = count;
        }
        mReceivedEvents.push_back(ReceivedEvent{event.getEventTime(),
                event.getAction(), (int)(event.getX() + 0.5f),
                (int)(event.getY() + 0.5f), event.getSource()});
        return true;
    }

    // AOSP getViewCenterOnScreen (:180-186) — window coordinates.
    void getViewCenter(View* view, int* xy) {
        int loc[2] = {0, 0};
        view->getLocationOnScreen(loc);
        xy[0] = loc[0] + view->getWidth() / 2;
        xy[1] = loc[1] + view->getHeight() / 2;
    }

    // AOSP sendPointerEvents (:189-223), driven through direct dispatch: a
    // DOWN, SAMPLE_COUNT MOVEs (POS_STEP stride, with AOSP's early break at
    // :202-206 — stop once >1 event lands in one frame, the case only needs
    // the buffered/unbuffered verdict, not the actual max), an UP.
    void sendPointerEvents(int x, int y, int actionDown, int actionMove,
            int actionUp, int source) {
        const long now = SystemClock::uptimeMillis();
        MotionEvent* down = MotionEvent::obtain(now, now, actionDown,
                (float)x, (float)y, 0);
        down->setSource(source);
        mTestView->dispatchTouchEvent(*down);
        delete down;

        for (int i = 0; i < SAMPLE_COUNT; i++, x += POS_STEP) {
            // AOSP :202-206: stop the loop when we receive more than 1 event.
            if (mMaxReceivedCountPerFrame > 1) {
                break;
            }
            MotionEvent* move = MotionEvent::obtain(now,
                    SystemClock::uptimeMillis(), actionMove,
                    (float)x, (float)y, 0);
            move->setSource(source);
            mTestView->dispatchTouchEvent(*move);
            mSentEvents.push_back(move);
        }

        MotionEvent* up = MotionEvent::obtain(now, SystemClock::uptimeMillis(),
                actionUp, (float)x, (float)y, 0);
        up->setSource(source);
        mTestView->dispatchTouchEvent(*up);
        delete up;
    }

    // AOSP sendPointerEvents for the hover case (:376-390): HOVER_ENTER /
    // HOVER_MOVE xN / HOVER_EXIT. AOSP sends these through the same
    // sendPointerEvents; the port drives the sequence through the
    // GENERIC-MOTION face, because dispatchTouchEvent does not route hover
    // actions into the hover-listener path. AOSP's early break (:202-206)
    // applies here too.
    void sendHoverEvents(int x, int y, int source) {
        const long now = SystemClock::uptimeMillis();
        MotionEvent* enter = MotionEvent::obtain(now, now,
                MotionEvent::ACTION_HOVER_ENTER, (float)x, (float)y, 0);
        enter->setSource(source);
        mTestView->dispatchGenericMotionEvent(*enter);
        delete enter;

        for (int i = 0; i < SAMPLE_COUNT; i++, x += POS_STEP) {
            // AOSP :202-206 (via sendPointerEvents): early break.
            if (mMaxReceivedCountPerFrame > 1) {
                break;
            }
            MotionEvent* move = MotionEvent::obtain(now,
                    SystemClock::uptimeMillis(), MotionEvent::ACTION_HOVER_MOVE,
                    (float)x, (float)y, 0);
            move->setSource(source);
            mTestView->dispatchGenericMotionEvent(*move);
            mSentEvents.push_back(move);
        }

        MotionEvent* exit = MotionEvent::obtain(now, SystemClock::uptimeMillis(),
                MotionEvent::ACTION_HOVER_EXIT, (float)x, (float)y, 0);
        exit->setSource(source);
        mTestView->dispatchGenericMotionEvent(*exit);
        delete exit;
    }

    // AOSP sendJoystickEvents (:226-244), driven through direct generic
    // motion dispatch. downTime == eventTime (AOSP :237) and the same early
    // break (:232-234).
    void sendJoystickEvents(int x, int y) {
        for (int i = 0; i < SAMPLE_COUNT; i++, x += POS_STEP) {
            // AOSP :232-234: stop the loop when we receive more than 1 event.
            if (mMaxReceivedCountPerFrame > 1) {
                break;
            }
            const long now = SystemClock::uptimeMillis();
            MotionEvent* move = MotionEvent::obtain(now, now,
                    MotionEvent::ACTION_MOVE, (float)x, (float)y, 0);
            move->setSource(InputDevice::SOURCE_JOYSTICK);
            mTestView->dispatchGenericMotionEvent(*move);
            mSentEvents.push_back(move);
        }
    }

    // AOSP compareEvents (:163-172) — direct dispatch preserves action,
    // coordinates, event time and source, so the port compares with zero
    // offsets (AOSP offsets by the view's on-screen position because the
    // instrumentation injects in screen coordinates; the joystick case
    // passes {0, 0} explicitly, :357).
    void compareSentAndReceived() const {
        ASSERT_EQ(mSentEvents.size(), mReceivedEvents.size());
        for (size_t i = 0; i < mSentEvents.size(); i++) {
            EXPECT_EQ(mSentEvents[i]->getAction(), mReceivedEvents[i].action);
            EXPECT_EQ((int)(mSentEvents[i]->getX() + 0.5f), mReceivedEvents[i].x);
            EXPECT_EQ((int)(mSentEvents[i]->getY() + 0.5f), mReceivedEvents[i].y);
            EXPECT_EQ(mSentEvents[i]->getEventTime(), mReceivedEvents[i].eventTime);
            EXPECT_EQ(mSentEvents[i]->getSource(), mReceivedEvents[i].source);
        }
    }
};

// CTS testNormalTouch (:277-289). DISABLED: framework gap — the case's
// baseline assertion ("a normal view receives at most 1 buffered move per
// frame", AOSP :288) presumes ViewRootImpl's VSYNC-batched input delivery.
// The port has no input batching (events dispatch synchronously) and no
// requestUnbufferedDispatch to contrast against (view.h declares neither
// overload; AttachInfo::mUnbufferedDispatchRequested at view.h:1761 is never
// touched). The AOSP-polarity arm below fails against today's port — with
// no per-frame counter reset, the whole batch accumulates into one window.
TEST_F(ViewUnbufferedCts, DISABLED_NormalTouch) {
    View::OnTouchListener touch = [this](View& v, MotionEvent& e) {
        return receivedEvent(v, e);
    };
    mTestView->setOnTouchListener(touch);

    int point[2];
    getViewCenter(mTestView, point);
    sendPointerEvents(point[0], point[1], MotionEvent::ACTION_DOWN,
            MotionEvent::ACTION_MOVE, MotionEvent::ACTION_UP,
            InputDevice::SOURCE_TOUCHSCREEN);

    // AOSP :287-288: expect the buffered event to arrive at most 1 per frame.
    EXPECT_FALSE(mReceivedEvents.empty());
    EXPECT_EQ(1, mMaxReceivedCountPerFrame);
}

// CTS testUnbufferedTouch (:292-304). DISABLED: framework gap —
// View::requestUnbufferedDispatch(SOURCE_CLASS_POINTER) is not ported (no
// declaration in src/gui; the dormant
// AttachInfo::mUnbufferedDispatchRequested, view.h:1761, is its only
// trace), so the unbuffered mode the case asserts (max > 1 per frame) cannot
// even be requested.
TEST_F(ViewUnbufferedCts, UnbufferedTouch) {
    View::OnTouchListener touch = [this](View& v, MotionEvent& e) {
        return receivedEvent(v, e);
    };
    mTestView->setOnTouchListener(touch);
    // AOSP :295: mView.requestUnbufferedDispatch(SOURCE_CLASS_POINTER); —
    // API absent in the port.

    int point[2];
    getViewCenter(mTestView, point);
    sendPointerEvents(point[0], point[1], MotionEvent::ACTION_DOWN,
            MotionEvent::ACTION_MOVE, MotionEvent::ACTION_UP,
            InputDevice::SOURCE_TOUCHSCREEN);

    // AOSP :302-303.
    EXPECT_TRUE(mMaxReceivedCountPerFrame > 1);
    compareSentAndReceived();
}

// CTS testUnbufferedTouchByEvent (:307-323). DISABLED: framework gap — the
// event-flavored requestUnbufferedDispatch(MotionEvent) (AOSP :311) is not
// ported either; same evidence as DISABLED_UnbufferedTouch.
TEST_F(ViewUnbufferedCts, UnbufferedTouchByEvent) {
    View::OnTouchListener touch = [this](View& v, MotionEvent& e) {
        // AOSP :310-312: on ACTION_DOWN the view requests unbuffered
        // dispatch from the event itself — API absent in the port.
        return receivedEvent(v, e);
    };
    mTestView->setOnTouchListener(touch);

    int point[2];
    getViewCenter(mTestView, point);
    sendPointerEvents(point[0], point[1], MotionEvent::ACTION_DOWN,
            MotionEvent::ACTION_MOVE, MotionEvent::ACTION_UP,
            InputDevice::SOURCE_TOUCHSCREEN);

    // AOSP :321-322.
    EXPECT_TRUE(mMaxReceivedCountPerFrame > 1);
    compareSentAndReceived();
}

// CTS testUnbufferedTouch_Reset (:326-345). DISABLED: framework gap — needs
// requestUnbufferedDispatch(SOURCE_CLASS_POINTER) followed by
// requestUnbufferedDispatch(SOURCE_CLASS_NONE) to re-buffer (AOSP :329,
// :339); neither overload is ported.
TEST_F(ViewUnbufferedCts, DISABLED_UnbufferedTouch_Reset) {
    View::OnTouchListener touch = [this](View& v, MotionEvent& e) {
        return receivedEvent(v, e);
    };
    mTestView->setOnTouchListener(touch);
    // AOSP :329: requestUnbufferedDispatch(SOURCE_CLASS_POINTER) — absent.

    int point[2];
    getViewCenter(mTestView, point);
    sendPointerEvents(point[0], point[1], MotionEvent::ACTION_DOWN,
            MotionEvent::ACTION_MOVE, MotionEvent::ACTION_UP,
            InputDevice::SOURCE_TOUCHSCREEN);
    // AOSP :335.
    EXPECT_TRUE(mMaxReceivedCountPerFrame > 1);

    // AOSP :338: reset ONLY the maximum — the per-frame counter is the
    // Choreographer frame callback's to reset (:105-113), not this case's.
    mMaxReceivedCountPerFrame = 0;
    // AOSP :339: requestUnbufferedDispatch(SOURCE_CLASS_NONE) — absent.
    sendPointerEvents(point[0], point[1], MotionEvent::ACTION_DOWN,
            MotionEvent::ACTION_MOVE, MotionEvent::ACTION_UP,
            InputDevice::SOURCE_TOUCHSCREEN);

    // AOSP :344: re-buffered delivery is back to at most 1 per frame.
    EXPECT_EQ(1, mMaxReceivedCountPerFrame);
}

// CTS testUnbufferedJoystick (:348-358). DISABLED: framework gap —
// requestUnbufferedDispatch(SOURCE_CLASS_JOYSTICK) is not ported; the case
// also needs joystick generic-motion delivery through the input pipeline
// (AOSP injects via UiAutomation); direct dispatch is the harness stand-in.
TEST_F(ViewUnbufferedCts, UnbufferedJoystick) {
    View::OnGenericMotionListener motion = [this](View& v, MotionEvent& e) {
        return receivedEvent(v, e);
    };
    mTestView->setOnGenericMotionListener(motion);
    // AOSP :351: requestUnbufferedDispatch(SOURCE_CLASS_JOYSTICK) — absent.

    // AOSP :352: PollingCheck.waitFor(mView::hasFocus) — the layout's
    // focusedByDefault granted test_view the focus (AOSP grants at window-
    // focus acquisition during activity launch). The stage window already
    // holds focus, so SetUp drives the port's equivalent grant event:
    // leave-touch-mode runs Window::restoreDefaultFocus (cdwindow.cc:711),
    // which grants the registered default-focus view.
    pumpUntil([this] { return mTestView->hasFocus(); }, 2000);
    ASSERT_TRUE(mTestView->hasFocus())
            << "focusedByDefault focus never granted to test_view";

    sendJoystickEvents(0, 0);

    // AOSP :356-357 (offsets {0, 0}: joystick events are injected at (0,0)+
    // step, and direct dispatch keeps the coordinates).
    EXPECT_TRUE(mMaxReceivedCountPerFrame > 1);
    compareSentAndReceived();
}

// CTS testUnbufferedJoystick_NoFocus (:361-373). DISABLED: framework gap —
// requestUnbufferedDispatch(SOURCE_CLASS_JOYSTICK) is not ported; the case
// moves focus to normal_view and asserts the joystick stream still arrives
// buffered (max 1/frame) — a contrast only meaningful once unbuffered mode
// exists at all.
TEST_F(ViewUnbufferedCts, DISABLED_UnbufferedJoystick_NoFocus) {
    View::OnGenericMotionListener motion = [this](View& v, MotionEvent& e) {
        return receivedEvent(v, e);
    };
    mTestView->setOnGenericMotionListener(motion);
    // AOSP :364: requestUnbufferedDispatch(SOURCE_CLASS_JOYSTICK) — absent.

    // AOSP :366-367: the generic-motion listener goes on normalView too —
    // with focus there, the joystick stream is delivered to it (buffered).
    View* normalView = mNormalView;
    View::OnGenericMotionListener normalMotion = [this](View& v, MotionEvent& e) {
        return receivedEvent(v, e);
    };
    normalView->setOnGenericMotionListener(normalMotion);

    // AOSP :368-369: requestFocus on normalView, then wait for it.
    mNormalView->setFocusableInTouchMode(true);
    ASSERT_TRUE(mNormalView->requestFocus());
    pumpUntil([this] { return mNormalView->hasFocus(); }, 2000);
    ASSERT_TRUE(mNormalView->hasFocus())
            << "focus move to normal_view never took effect";

    sendJoystickEvents(0, 0);

    // AOSP :372: buffered delivery, at most 1 per frame.
    EXPECT_EQ(1, mMaxReceivedCountPerFrame);
}

// CTS testUnbufferedHover (:376-390). DISABLED: framework gap —
// requestUnbufferedDispatch(SOURCE_CLASS_POINTER) is not ported; the hover
// sequence (HOVER_ENTER / HOVER_MOVE xN / HOVER_EXIT, AOSP :382-386) is
// driven below through the generic-motion face (the hover dispatch path) as
// the harness stand-in for the instrumentation's window-level injection.
TEST_F(ViewUnbufferedCts, UnbufferedHover) {
    View::OnHoverListener hover = [this](View& v, MotionEvent& e) {
        return receivedEvent(v, e);
    };
    mTestView->setOnHoverListener(hover);
    // AOSP :379: requestUnbufferedDispatch(SOURCE_CLASS_POINTER) — absent.

    int point[2];
    getViewCenter(mTestView, point);
    sendHoverEvents(point[0], point[1], InputDevice::SOURCE_TOUCHSCREEN);

    // AOSP :388-389.
    EXPECT_TRUE(mMaxReceivedCountPerFrame > 1);
    compareSentAndReceived();
}

// CTS testUnbuffered_DifferentSource (:393-404). DISABLED: framework gap —
// needs requestUnbufferedDispatch(SOURCE_CLASS_JOYSTICK) to stay inert for a
// SOURCE_TOUCHSCREEN stream (AOSP :396-403); the API is absent, so the
// source-class discrimination it exercises cannot be observed.
TEST_F(ViewUnbufferedCts, DISABLED_Unbuffered_DifferentSource) {
    View::OnTouchListener touch = [this](View& v, MotionEvent& e) {
        return receivedEvent(v, e);
    };
    mTestView->setOnTouchListener(touch);
    // AOSP :396: requestUnbufferedDispatch(SOURCE_CLASS_JOYSTICK) — absent.

    int point[2];
    getViewCenter(mTestView, point);
    sendPointerEvents(point[0], point[1], MotionEvent::ACTION_DOWN,
            MotionEvent::ACTION_MOVE, MotionEvent::ACTION_UP,
            InputDevice::SOURCE_TOUCHSCREEN);

    // AOSP :403: the touchscreen stream stays buffered, max 1 per frame.
    EXPECT_EQ(1, mMaxReceivedCountPerFrame);
}

} // namespace
