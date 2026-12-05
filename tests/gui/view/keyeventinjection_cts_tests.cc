// AOSP CTS KeyEventInjectionTest port (android-16 CTS r4:
// cts/tests/tests/view/src/android/view/cts/KeyEventInjectionTest.java,
// Apache 2.0) — all 4 @Test methods.
//
// Header ledger (actv_cts_tests discipline):
//   Executable (2):
//     LongPressKeyEventInjectedViaInstrumentation (KeyEventInjectionTest.java:86)
//     KeyEventInjectedViaInstrumentation (KeyEventInjectionTest.java:104)
//   DISABLED_ with evidence (2):
//     LongPressKeyEventInjectedViaAdb (KeyEventInjectionTest.java:95) and
//     KeyEventInjectedViaAdb (KeyEventInjectionTest.java:113) — sendKeyViaAdb
//     runs `input keyevent [--longpress] <code>` through
//     SystemUtil.runShellCommand (KeyEventInjectionTest.java:152-160): a
//     SHELL channel from the test process into the system's `input` command
//     (a second injection path, system-service side, distinct from
//     UiAutomation). No such host channel is reachable from a gui_test: the
//     nearest analog, ArtemisHelper's "keyevent" JSON command
//     (src/gui/app/artemishelper.cc:950), is agent-tooling over the helper
//     socket and itself delegates to UiAutomation::injectInputEvent
//     (artemishelper.cc:1001/1006) — the SAME queue the Instrumentation arms
//     below already exercise. Porting the Adb arms onto it would re-test one
//     channel twice, not add the second path AOSP is asserting.
//
// CDROID mappings:
//   - KeyEventInjectionActivity + the test class's KeyEvent.Callback collapse
//     onto RecordingKeyView: a focusable View whose onKeyDown/onKeyUp/
//     onKeyLongPress/onKeyMultiple record snapshots. View is itself a
//     KeyEvent::Callback and View::dispatchKeyEvent runs
//     KeyEvent::dispatch(this, AttachInfo::mKeyDispatchState, this), so a
//     focused view is the Activity-callback analog (startTracking included —
//     KeyEventInjectionActivity.java:31 arms long-press tracking in
//     onKeyDown; RecordingKeyView does the same).
//   - mAutomation = InstrumentationRegistry.getInstrumentation().getUiAutomation()
//     -> UiAutomation::getInstance(). The port's injectInputEvent(InputEvent&,
//     bool) parks a copy on the InputEventSource drain queue and returns
//     (both sync modes enqueue — it runs on the delivery thread; see
//     src/gui/app/uiautomation.h:73-87); delivery happens on the next main-
//     looper drain, so every AOSP queue poll becomes pumpUntil on the
//     recorder.
//   - popEvent's 5s BlockingQueue poll -> pumpUntil(..., 1000): delivery is
//     the very next looper iteration, 1000ms is generous.
//   - onKeyMultiple fail()s in AOSP the moment it fires; here it counts and
//     the check helpers assert the count stayed 0.
//   - The long-press repeat is injected with FLAG_LONG_PRESS carried by the
//     driver: AOSP's test injects a plain repeatCount=1 DOWN (flags=0,
//     KeyEventInjectionTest.java:170-171) and relies on the system input
//     pipeline to mark a repeat as a long press (the same system-side marking
//     is what makes `input keyevent --longpress` — itself a plain repeat
//     injection — deliver Callback.onKeyLongPress). The port's injection
//     queue copies the event verbatim
//     (src/gui/core/inputeventsource.cc:381-400) and nothing downstream sets
//     the flag (grep FLAG_LONG_PRESS in src/gui: only keyevent.{h,cc}), so
//     the driver supplies the system-side flag itself — the same explicitly
//     flagged construction as KeyEventTest.java:796 (ported as the IsLongPress
//     arm of keyevent_cts_tests.cc).
#include <gtest/gtest.h>
#include <cdroid.h>
#include <app/uiautomation.h>
#include <core/inputdevice.h>
#include <core/systemclock.h>
#include <view/keyevent.h>
#include <widget/framelayout.h>
#include <guienvironment.h>
#include <vector>

using namespace cdroid;

namespace {

// KeyEventInjectionTest.java:55 TEST_KEYCODE = KEYCODE_SPACE.
const int TEST_KEYCODE = KeyEvent::KEYCODE_SPACE;

// KeyCharacterMap.VIRTUAL_KEYBOARD is not a public constant in the port
// (same local stand-in as keyevent_cts_tests.cc:84).
constexpr int KCM_VIRTUAL_KEYBOARD = -1;

// A BlockingQueue<KeyEvent> entry: the delivered event is pooled and
// recycled right after dispatch (InputEventSource::flushInjectedEvents), so
// the recorders snapshot fields instead of holding the object.
struct KeySnapshot {
    int action;
    int keyCode;
    int repeatCount;
    int metaState;
    int flags;
    int deviceId;
    int source;
    int scanCode;
    nsecs_t downTime;
    nsecs_t eventTime;
};

KeySnapshot snap(const KeyEvent& e) {
    return KeySnapshot{e.getAction(), e.getKeyCode(), e.getRepeatCount(),
            e.getMetaState(), e.getFlags(), e.getDeviceId(), e.getSource(),
            e.getScanCode(), e.getDownTime(), e.getEventTime()};
}

// KeyEventInjectionActivity (records through to the test's KeyEvent.Callback;
// onKeyDown calls event.startTracking() — KeyEventInjectionActivity.java:31
// — which is what activates onKeyLongPress).
class RecordingKeyView : public View {
public:
    explicit RecordingKeyView(Context* ctx) : View(ctx) {}
    std::vector<KeySnapshot> mEvents;          // AOSP mEvents
    std::vector<KeySnapshot> mLongPressEvents; // AOSP mLongPressEvents
    int mMultipleCalls = 0;                    // AOSP onKeyMultiple fail()

    bool onKeyDown(int keyCode, KeyEvent& event) override {
        event.startTracking();   // KeyEventInjectionActivity.java:31
        mEvents.push_back(snap(event));
        return true;
    }
    bool onKeyUp(int keyCode, KeyEvent& event) override {
        mEvents.push_back(snap(event));
        return true;
    }
    bool onKeyLongPress(int keyCode, KeyEvent& event) override {
        mLongPressEvents.push_back(snap(event));
        return true;
    }
    bool onKeyMultiple(int keyCode, int count, KeyEvent& event) override {
        // ACTION_MULTIPLE is deprecated; AOSP fail()s here (test :138-141).
        mMultipleCalls++;
        return true;
    }
};

class KeyEventInjectionCts : public testing::Test {
protected:
    Context* mCtx = &App::getInstance();
    RecordingKeyView* mView = nullptr;

    void SetUp() override {
        mView = new RecordingKeyView(mCtx);
        mView->setFocusableInTouchMode(true);
        /* Explicit geometry + layout BEFORE focus (ACTV fixture order): a
         * requestFocus on a view without bounds swallows the pending
         * traversal, and the window's key dispatch requires
         * PFLAG_HAS_BOUNDS. */
        GUIEnvironment::content()->addView(mView, 0,
                new FrameLayout::LayoutParams(360, 64));
        pumpFor(80);
        /* Hardware-key instrumentation runs NON-TOUCH (ACTV idiom): SPACE is
         * a navigation key, and the window's leave-touch-mode gate
         * (Window::checkForLeavingTouchModeAndConsume) may otherwise eat the
         * first DOWN while it places focus. */
        GUIEnvironment::stage()->ensureTouchMode(false);
        mView->requestFocus();
        pumpFor(50);
    }

    void TearDown() override {
        /* Touch-mode discipline (actv_cts_tests.cc:202-210 convention): this
         * class runs NON-TOUCH for hardware-key fidelity, and TearDown
         * deliberately leaves TOUCH — a cross-suite courtesy state for the
         * touch-assuming majority, NOT the stage's fresh default (a newly
         * built AttachInfo starts mInTouchMode=false, view.cc:10932; suites
         * needing key mode re-enter it in their own SetUp, cf.
         * searchview_cts_tests.cc:112/:326). */
        GUIEnvironment::stage()->ensureTouchMode(true);
        GUIEnvironment::content()->removeView(mView);
        delete mView;
        pumpFor(50);
    }

    // KeyEventInjectionTest.java:143-150 popEvent: wait for one event.
    bool popEvent(std::vector<KeySnapshot>& events, KeySnapshot* out) {
        pumpUntil([&events] { return !events.empty(); }, 1000);
        if (events.empty()) return false;
        *out = events.front();
        events.erase(events.begin());
        return true;
    }

    // KeyEventInjectionTest.java:190-198 checkKeyEvent.
    void checkKeyEvent(int action, int keyCode, int repeatCount) {
        KeySnapshot event;
        ASSERT_TRUE(popEvent(mView->mEvents, &event))
                << "timed out waiting for a key event";
        EXPECT_EQ(action, event.action) << "action:";
        EXPECT_EQ(keyCode, event.keyCode) << "Expected "
                << KeyEvent::keyCodeToString(keyCode) << ", received "
                << KeyEvent::keyCodeToString(event.keyCode);
        EXPECT_EQ(repeatCount, event.repeatCount) << "repeatCount:";
    }

    // KeyEventInjectionTest.java:179-183 waitForLongPress.
    void waitForLongPress(int keyCode) {
        KeySnapshot event;
        ASSERT_TRUE(popEvent(mView->mLongPressEvents, &event))
                << "timed out waiting for the long-press event";
        EXPECT_EQ(keyCode, event.keyCode);
    }

    // KeyEventInjectionTest.java:185-188 assertLongPressNotReceived.
    void assertLongPressNotReceived() {
        EXPECT_TRUE(mView->mLongPressEvents.empty());
    }

    // KeyEventInjectionTest.java:200-205 checkKeyLongPress.
    void checkKeyLongPress(int keyCode) {
        checkKeyEvent(KeyEvent::ACTION_DOWN, keyCode, 0);
        checkKeyEvent(KeyEvent::ACTION_DOWN, keyCode, 1);
        checkKeyEvent(KeyEvent::ACTION_UP, keyCode, 0);
        waitForLongPress(keyCode);
        EXPECT_EQ(0, mView->mMultipleCalls);   // onKeyMultiple must not fire
    }

    // KeyEventInjectionTest.java:207-211 checkKeyPress.
    void checkKeyPress(int keyCode) {
        checkKeyEvent(KeyEvent::ACTION_DOWN, keyCode, 0);
        checkKeyEvent(KeyEvent::ACTION_UP, keyCode, 0);
        assertLongPressNotReceived();
        EXPECT_EQ(0, mView->mMultipleCalls);   // onKeyMultiple must not fire
    }

    // KeyEventInjectionTest.java:162-177 sendKeyViaInstrumentation: the
    // AOSP 5-arg KeyEvent ctor defaults deviceId to VIRTUAL_KEYBOARD,
    // source/flags/scanCode to 0 (KeyEvent.java:1994-1999).
    void sendKeyViaInstrumentation(int keyCode, bool longPress) {
        const nsecs_t downTime = SystemClock::uptimeMillis();
        UiAutomation& automation = UiAutomation::getInstance();
        int repeatCount = 0;
        KeyEvent* downEvent = KeyEvent::obtain(downTime, downTime,
                KeyEvent::ACTION_DOWN, keyCode, repeatCount, 0,
                KCM_VIRTUAL_KEYBOARD, 0, 0, 0);
        automation.injectInputEvent(*downEvent, true);
        delete downEvent;
        if (longPress) {
            repeatCount += 1;
            /* FLAG_LONG_PRESS rides the injection (see the file header): the
             * system-side repeat marking the AOSP test relies on. */
            KeyEvent* repeatEvent = KeyEvent::obtain(downTime,
                    SystemClock::uptimeMillis(), KeyEvent::ACTION_DOWN,
                    keyCode, repeatCount, 0, KCM_VIRTUAL_KEYBOARD, 0,
                    KeyEvent::FLAG_LONG_PRESS, 0);
            automation.injectInputEvent(*repeatEvent, true);
            delete repeatEvent;
        }
        KeyEvent* upEvent = KeyEvent::obtain(downTime,
                SystemClock::uptimeMillis(), KeyEvent::ACTION_UP, keyCode,
                0, 0, KCM_VIRTUAL_KEYBOARD, 0, 0, 0);
        automation.injectInputEvent(*upEvent, true);
        delete upEvent;
    }
};

// KeyEventInjectionTest.java:86 testLongPressKeyEventInjectedViaInstrumentation:
// "Long press event can be injected through UiAutomation".
TEST_F(KeyEventInjectionCts, LongPressKeyEventInjectedViaInstrumentation) {
    sendKeyViaInstrumentation(TEST_KEYCODE, true /*longPress*/);
    checkKeyLongPress(TEST_KEYCODE);
}

// KeyEventInjectionTest.java:95 testLongPressKeyEventInjectedViaAdb — not
// portable (see header): sendKeyViaAdb rides SystemUtil.runShellCommand
// ("input keyevent --longpress <code>"); CDROID has no adb/`input` channel.
TEST_F(KeyEventInjectionCts, DISABLED_LongPressKeyEventInjectedViaAdb) {
    GTEST_SKIP() << "no adb/shell 'input keyevent' injection channel in CDROID";
    // The AOSP arm's assertions, for the ledger:
    //   checkKeyLongPress(TEST_KEYCODE);
}

// KeyEventInjectionTest.java:104 testKeyEventInjectedViaInstrumentation:
// "Inject a regular key event through UiAutomation".
TEST_F(KeyEventInjectionCts, KeyEventInjectedViaInstrumentation) {
    sendKeyViaInstrumentation(TEST_KEYCODE, false /*longPress*/);
    checkKeyPress(TEST_KEYCODE);
}

// KeyEventInjectionTest.java:113 testKeyEventInjectedViaAdb — not portable
// (see header): same missing shell channel as the long-press Adb arm.
TEST_F(KeyEventInjectionCts, DISABLED_KeyEventInjectedViaAdb) {
    GTEST_SKIP() << "no adb/shell 'input keyevent' injection channel in CDROID";
    // The AOSP arm's assertions, for the ledger:
    //   checkKeyPress(TEST_KEYCODE);
}

}  // namespace
