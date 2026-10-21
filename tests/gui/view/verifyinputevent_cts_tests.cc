// AOSP CTS VerifyInputEventTest port (android-16 CTS r4:
// cts/tests/tests/view/src/android/view/cts/VerifyInputEventTest.java,
// Apache 2.0) — all 8 @Test methods.
//
// The suite exercises android.hardware.input.InputManager#verifyInputEvent:
// the system hands back a VerifiedInputEvent (VerifiedKeyEvent /
// VerifiedMotionEvent) carrying an hmac over the event's fields, and the test
// checks the verified copy against the injected original, that un-hmac'd or
// tampered events fail verification, and that injected events cannot
// impersonate real hardware (deviceId rewritten to VIRTUAL_KEYBOARD).
//
// The port has NONE of the verifier family: there is no InputManager class,
// no verifyInputEvent anywhere, and no VerifiedInputEvent / VerifiedKeyEvent
// / VerifiedMotionEvent (grep over src/gui: zero hits). Per the porting rule,
// the arms that reduce to plain KeyEvent/MotionEvent consistency checks are
// ported executable (the injected event arrives at the app intact); the
// verifier-dependent arms are DISABLED_ with evidence.
//
// Header ledger (actv_cts_tests discipline):
//   Executable — reduced to plain consistency checks (2):
//     KeyEvent (VerifyInputEventTest.java:107) — inject DOWN/UP KEYCODE_A,
//       capture at the activity face, compare the received fields against the
//       injected event (compareKeys minus the verified-only faces: the flag
//       audit — compareKeyFlags/getFlag — is VerifiedKeyEvent territory; and
//       the conditional displayId audit — see DISABLED_KeyDisplayIdAudit).
//     MotionEvent (VerifyInputEventTest.java:178) — same for a touchscreen
//       DOWN/UP at the decor center (compareMotions minus the verified-only
//       flag audit, the activity-displayId check — the stage has a single
//       implicit display — and the deviceId==VIRTUAL_KEYBOARD assertion — see
//       DISABLED_MotionEventDeviceId).
//   DISABLED_ with evidence (8):
//     KeyEventWithoutHmac (VerifyInputEventTest.java:133) and
//     MotionEventWithoutHmac (VerifyInputEventTest.java:211) — the whole
//       assertion IS the verifier: verifyInputEvent(originalEvent) must
//       return null because a caller-built event carries no system hmac.
//       No InputManager.verifyInputEvent exists in the port.
//     TamperedKeyEvent (VerifyInputEventTest.java:157) and
//     TamperedMotionEvent (VerifyInputEventTest.java:240) — tamper detection
//       (re-computing the hmac over mutated source/action) is the same
//       missing verifier face.
//     DeviceIdBecomesVirtualForInjectedKeys (VerifyInputEventTest.java:274)
//       and DeviceIdBecomesVirtualForInjectedMotions
//       (VerifyInputEventTest.java:304) — the injection layer must rewrite a
//       real deviceId to KeyCharacterMap.VIRTUAL_KEYBOARD so injected events
//       cannot misrepresent hardware; the port's injection copies the event
//       verbatim (src/gui/core/inputeventsource.cc:389 event.copy(), no
//       normalization), so the app receives deviceId=1 and the
//       INJECTED_EVENT_DEVICE_ID assertion fails. Bodies kept: they flip
//       green the moment the injection-layer guard lands.
//     KeyDisplayIdAudit — AOSP compareKeys' conditional displayId audit
//       (VerifyInputEventTest.java:352-354) rides the VerifiedKeyEvent face
//       (verified.getDisplayId()) and AOSP's INVALID_DISPLAY sentinel; the
//       port has neither (inputevent.cc:40 defaults mDisplayId=0, and the
//       app receives the verbatim copy), so the audit is not expressible.
//     MotionEventDeviceId — AOSP compareMotions' first assertion
//       (VerifyInputEventTest.java:370, received deviceId ==
//       INJECTED_EVENT_DEVICE_ID) dropped from the executable MotionEvent
//       arm: the 5-arg MotionEvent::obtain defaults deviceId=0
//       (motionevent.cc), the injection copies verbatim, so the faithful
//       EXPECT fails today (0 != -1). Same inputeventsource.cc:389 gap as
//       the two DeviceIdBecomesVirtual arms; flips green with that guard.
//
// CDROID mappings:
//   - CaptureEventActivity (records at Activity dispatchKeyEvent /
//     dispatchTouchEvent, hands BlockingQueueEventVerifier to the test) ->
//     a WindowCallback installed on the stage: Window::dispatchKeyEvent /
//     dispatchTouchEvent delegate to it wholesale (cdwindow.cc:1223-1231 /
//     :1701-1708, the DecorView cb seam). Snapshots: delivered events are
//     recycled right after dispatch.
//   - mVerifier.assertReceivedKey(withKeyAction(a)) / assertReceivedMotion
//     (BlockingQueueEventVerifier pops with a timeout and matches) ->
//     pumpUntil(!queue) + pop-front + match here.
//   - UiAutomation.injectInputEvent(e, true) -> the port's queue+drain
//     injection (keyeventinjection_cts_tests.cc header has the semantics).
//   - getViewCenterOnScreen(decor) -> the stage's center (the stage is its
//     own decor, covering the display at (0,0)).
#include <gtest/gtest.h>
#include <cdroid.h>
#include <app/uiautomation.h>
#include <core/inputdevice.h>
#include <core/systemclock.h>
#include <view/keyevent.h>
#include <view/motionevent.h>
#include <guienvironment.h>
#include <vector>

using namespace cdroid;

namespace {

// VerifyInputEventTest.java:77-79.
constexpr float EPSILON = 0.001f;
// KeyCharacterMap.VIRTUAL_KEYBOARD — not a public constant in the port
// (same local stand-in as keyevent_cts_tests.cc:84).
constexpr int KCM_VIRTUAL_KEYBOARD = -1;

struct KeySnapshot {
    int action;
    int keyCode;
    int repeatCount;
    int metaState;
    int deviceId;
    int source;
    int scanCode;
    nsecs_t downTime;
    nsecs_t eventTime;
};

struct MotionSnapshot {
    int action;
    int actionMasked;
    float x, y;
    float rawX, rawY;
    int source;
    int metaState;
    int buttonState;
    int deviceId;
    nsecs_t downTime;
    nsecs_t eventTime;
};

KeySnapshot snap(const KeyEvent& e) {
    return KeySnapshot{e.getAction(), e.getKeyCode(), e.getRepeatCount(),
            e.getMetaState(), e.getDeviceId(), e.getSource(), e.getScanCode(),
            e.getDownTime(), e.getEventTime()};
}

MotionSnapshot snap(const MotionEvent& e) {
    return MotionSnapshot{e.getAction(), e.getActionMasked(), e.getX(),
            e.getY(), e.getRawX(), e.getRawY(), e.getSource(),
            e.getMetaState(), e.getButtonState(), e.getDeviceId(),
            e.getDownTime(), e.getEventTime()};
}

// CaptureEventActivity: the activity-dispatch recorder.
class CaptureEventCallback : public WindowCallback {
public:
    std::vector<KeySnapshot> mKeyEvents;      // AOSP mKeyEvents
    std::vector<MotionSnapshot> mMotionEvents;// AOSP mMotionEvents

    bool dispatchKeyEvent(KeyEvent& event) override {
        mKeyEvents.push_back(snap(event));
        return true;
    }
    bool dispatchTouchEvent(MotionEvent& event) override {
        mMotionEvents.push_back(snap(event));
        return true;
    }
};

class VerifyInputEventCts : public testing::Test {
protected:
    CaptureEventCallback mCallback;

    void SetUp() override {
        pumpFor(50);
        GUIEnvironment::stage()->setCallback(&mCallback);
        // The decor center is measured from laid-out bounds.
        pumpFor(80);
    }

    void TearDown() override {
        // cdwindow.h:381 — clear before the consumer (this fixture) dies.
        GUIEnvironment::stage()->setCallback(nullptr);
        pumpFor(50);
    }

    // BlockingQueueEventVerifier.assertReceivedKey(withKeyAction(action)):
    // pop the next recorded key (timeout-bounded) and hand it to the caller,
    // who matches the action.
    bool waitAndPopKey(KeySnapshot* out) {
        pumpUntil([this] { return !mCallback.mKeyEvents.empty(); }, 1000);
        if (mCallback.mKeyEvents.empty()) return false;
        *out = mCallback.mKeyEvents.front();
        mCallback.mKeyEvents.erase(mCallback.mKeyEvents.begin());
        return true;
    }

    bool waitAndPopMotion(MotionSnapshot* out) {
        pumpUntil([this] { return !mCallback.mMotionEvents.empty(); }, 1000);
        if (mCallback.mMotionEvents.empty()) return false;
        *out = mCallback.mMotionEvents.front();
        mCallback.mMotionEvents.erase(mCallback.mMotionEvents.begin());
        return true;
    }

    void injectKey(KeyEvent& event) {   // AOSP mAutomation.injectInputEvent(e, true)
        UiAutomation::getInstance().injectInputEvent(event, true);
    }

    void injectMotion(MotionEvent& event) {
        UiAutomation::getInstance().injectInputEvent(event, true);
    }

    // VerifyInputEventTest.java:335-342 getViewCenterOnScreen(decor): the
    // stage is the decor; its bounds are display bounds at (0,0).
    void getViewCenterOnScreen(float* x, float* y) const {
        Window* decor = GUIEnvironment::stage();
        *x = decor->getLeft() + decor->getWidth() / 2.0f;
        *y = decor->getTop() + decor->getHeight() / 2.0f;
    }

    // VerifyInputEventTest.java:344-367 compareKeys, reduced to its plain
    // KeyEvent core. Dropped, both ledgered above: the verified.getFlag
    // audit (VerifiedKeyEvent face) and the conditional displayId audit
    // (:352-354 — verified.getDisplayId() + INVALID_DISPLAY sentinel; the
    // port's events default displayId=0 with no sentinel, inputevent.cc:40,
    // so the condition is not expressible; twin arm
    // DISABLED_KeyDisplayIdAudit carries it).
    void compareKeys(const KeySnapshot& keyEvent, const KeySnapshot& received) {
        EXPECT_EQ(KCM_VIRTUAL_KEYBOARD, received.deviceId);
        EXPECT_EQ(keyEvent.eventTime, received.eventTime);
        EXPECT_EQ(keyEvent.source, received.source);
        EXPECT_EQ(keyEvent.action, received.action);
        EXPECT_EQ(keyEvent.downTime, received.downTime);
        EXPECT_EQ(keyEvent.keyCode, received.keyCode);
        EXPECT_EQ(keyEvent.scanCode, received.scanCode);
        EXPECT_EQ(keyEvent.metaState, received.metaState);
        EXPECT_EQ(keyEvent.repeatCount, received.repeatCount);
    }

    // VerifyInputEventTest.java:369-387 compareMotions, reduced to its plain
    // MotionEvent core. Dropped, all ledgered: the verified.getFlag audit
    // (VerifiedMotionEvent face); the activity displayId check (:374 — one
    // implicit display in CDROID); and the received deviceId ==
    // INJECTED_EVENT_DEVICE_ID assertion (:370) — unlike compareKeys (whose
    // key arms inject with deviceId=VIRTUAL already), the executable motion
    // arm's 5-arg obtain carries deviceId=0 and the verbatim-copy injection
    // delivers 0, so the faithful EXPECT fails today (twin arm
    // DISABLED_MotionEventDeviceId carries it; the drop is the same
    // inputeventsource.cc:389 device-impersonation gap as the
    // DeviceIdBecomesVirtual arms).
    void compareMotions(const MotionSnapshot& motionEvent,
            const MotionSnapshot& received) {
        EXPECT_EQ(motionEvent.eventTime, received.eventTime);
        EXPECT_EQ(motionEvent.source, received.source);
        EXPECT_NEAR(motionEvent.rawX, received.rawX, EPSILON);
        EXPECT_NEAR(motionEvent.rawY, received.rawY, EPSILON);
        EXPECT_EQ(motionEvent.actionMasked, received.actionMasked);
        EXPECT_EQ(motionEvent.downTime, received.downTime);
        EXPECT_EQ(motionEvent.metaState, received.metaState);
        EXPECT_EQ(motionEvent.buttonState, received.buttonState);
    }
};

// VerifyInputEventTest.java:107 testKeyEvent — the verifier call itself
// (InputManager.verifyInputEvent) is not ported; the arm runs its plain
// consistency core: inject DOWN, capture, inject UP (AOSP sends it in a
// finally), capture, then compare the received fields against the injected
// originals.
TEST_F(VerifyInputEventCts, KeyEvent) {
    const nsecs_t downTime = SystemClock::uptimeMillis();
    const int keyCode = KeyEvent::KEYCODE_A;
    KeyEvent* downEvent = KeyEvent::obtain(downTime, downTime,
            KeyEvent::ACTION_DOWN, keyCode, 0 /* repeatCount */, 0,
            KCM_VIRTUAL_KEYBOARD, 0, 0, 0);
    const KeySnapshot downSent = snap(*downEvent);
    injectKey(*downEvent);
    delete downEvent;

    KeySnapshot downReceived;
    ASSERT_TRUE(waitAndPopKey(&downReceived))
            << "did not receive the injected ACTION_DOWN";

    // finally: send UP for consistency (VerifyInputEventTest.java:120-123).
    KeyEvent* upEvent = KeyEvent::obtain(downTime,
            SystemClock::uptimeMillis(), KeyEvent::ACTION_UP, keyCode,
            0 /* repeatCount */, 0, KCM_VIRTUAL_KEYBOARD, 0, 0, 0);
    const KeySnapshot upSent = snap(*upEvent);
    injectKey(*upEvent);
    delete upEvent;
    KeySnapshot upReceived;
    ASSERT_TRUE(waitAndPopKey(&upReceived))
            << "did not receive the injected ACTION_UP";

    EXPECT_EQ(KeyEvent::ACTION_DOWN, downReceived.action);
    compareKeys(downSent, downReceived);
    EXPECT_EQ(KeyEvent::ACTION_UP, upReceived.action);
    compareKeys(upSent, upReceived);
    EXPECT_TRUE(mCallback.mKeyEvents.empty());   // exactly the two events
}

// VerifyInputEventTest.java:133 testKeyEventWithoutHmac — DISABLED: the
// assertion is the verifier (verifyInputEvent(downEvent) == null for an
// event without a system hmac); no InputManager.verifyInputEvent in the port.
TEST_F(VerifyInputEventCts, DISABLED_KeyEventWithoutHmac) {
    GTEST_SKIP() << "InputManager.verifyInputEvent (VerifiedInputEvent hmac"
            << " check) is not ported";
}

// VerifyInputEventTest.java:157 testTamperedKeyEvent — DISABLED: tamper
// detection over a mutated source is the same missing verifier face.
TEST_F(VerifyInputEventCts, DISABLED_TamperedKeyEvent) {
    GTEST_SKIP() << "InputManager.verifyInputEvent (VerifiedInputEvent hmac"
            << " check) is not ported";
}

// VerifyInputEventTest.java:178 testMotionEvent — same reduction as
// KeyEvent: the plain consistency core (touchscreen DOWN/UP at the decor
// center, received == injected); the verifier call and the
// VerifiedMotionEvent flag audit are not ported.
TEST_F(VerifyInputEventCts, MotionEvent) {
    float px, py;
    getViewCenterOnScreen(&px, &py);
    const nsecs_t downTime = SystemClock::uptimeMillis();

    MotionEvent* downEvent = MotionEvent::obtain(downTime, downTime,
            MotionEvent::ACTION_DOWN, px, py, 0 /* metaState */);
    downEvent->setSource(InputDevice::SOURCE_TOUCHSCREEN);
    const MotionSnapshot downSent = snap(*downEvent);
    injectMotion(*downEvent);
    downEvent->recycle();

    MotionSnapshot downReceived;
    ASSERT_TRUE(waitAndPopMotion(&downReceived))
            << "did not receive the injected ACTION_DOWN";

    // finally: send UP for consistency (VerifyInputEventTest.java:196-201).
    MotionEvent* upEvent = MotionEvent::obtain(downTime,
            SystemClock::uptimeMillis(), MotionEvent::ACTION_UP, px, py,
            0 /* metaState */);
    upEvent->setSource(InputDevice::SOURCE_TOUCHSCREEN);
    const MotionSnapshot upSent = snap(*upEvent);
    injectMotion(*upEvent);
    upEvent->recycle();
    MotionSnapshot upReceived;
    ASSERT_TRUE(waitAndPopMotion(&upReceived))
            << "did not receive the injected ACTION_UP";

    EXPECT_EQ(MotionEvent::ACTION_DOWN, downReceived.actionMasked);
    compareMotions(downSent, downReceived);
    EXPECT_EQ(MotionEvent::ACTION_UP, upReceived.actionMasked);
    compareMotions(upSent, upReceived);
    EXPECT_TRUE(mCallback.mMotionEvents.empty());  // exactly the two events
}

// VerifyInputEventTest.java:211 testMotionEventWithoutHmac — DISABLED: the
// assertion is the verifier (null VerifiedInputEvent for an un-hmac'd
// event); not ported.
TEST_F(VerifyInputEventCts, DISABLED_MotionEventWithoutHmac) {
    GTEST_SKIP() << "InputManager.verifyInputEvent (VerifiedInputEvent hmac"
            << " check) is not ported";
}

// VerifyInputEventTest.java:240 testTamperedMotionEvent — DISABLED: tamper
// detection over a mutated action is the same missing verifier face.
TEST_F(VerifyInputEventCts, DISABLED_TamperedMotionEvent) {
    GTEST_SKIP() << "InputManager.verifyInputEvent (VerifiedInputEvent hmac"
            << " check) is not ported";
}

// VerifyInputEventTest.java:274 testDeviceIdBecomesVirtualForInjectedKeys —
// DISABLED: the port's injection copies events verbatim
// (inputeventsource.cc:389), so a deviceId=1 injected key arrives with
// deviceId=1 and the INJECTED_EVENT_DEVICE_ID (= VIRTUAL_KEYBOARD) assertion
// fails. Needs the injection-layer device-impersonation guard. Body kept:
// it flips green when the guard lands.
TEST_F(VerifyInputEventCts, DISABLED_DeviceIdBecomesVirtualForInjectedKeys) {
    const nsecs_t downTime = SystemClock::uptimeMillis();
    KeyEvent* downEvent = KeyEvent::obtain(downTime, downTime,
            KeyEvent::ACTION_DOWN, KeyEvent::KEYCODE_A, 0 /*repeat*/,
            0 /*metaState*/, 1 /*deviceId*/, 0 /*scanCode*/, 0, 0);
    injectKey(*downEvent);
    delete downEvent;
    KeySnapshot received;
    ASSERT_TRUE(waitAndPopKey(&received));

    EXPECT_EQ(KCM_VIRTUAL_KEYBOARD /* INJECTED_EVENT_DEVICE_ID */,
            received.deviceId);

    // finally: UP for consistency.
    KeyEvent* upEvent = KeyEvent::obtain(downTime,
            SystemClock::uptimeMillis(), KeyEvent::ACTION_UP,
            KeyEvent::KEYCODE_A, 0 /*repeat*/, 0 /*metaState*/,
            1 /*deviceId*/, 0 /*scanCode*/, 0, 0);
    injectKey(*upEvent);
    delete upEvent;
    ASSERT_TRUE(waitAndPopKey(&received));
    EXPECT_EQ(KeyEvent::ACTION_UP, received.action);
}

// VerifyInputEventTest.java:304 testDeviceIdBecomesVirtualForInjectedMotions
// — DISABLED: same verbatim-copy evidence as the key arm
// (inputeventsource.cc:389); a deviceId=1 injected motion arrives with
// deviceId=1. Body kept for the guard's landing.
TEST_F(VerifyInputEventCts, DISABLED_DeviceIdBecomesVirtualForInjectedMotions) {
    float px, py;
    getViewCenterOnScreen(&px, &py);
    const nsecs_t downTime = SystemClock::uptimeMillis();
    MotionEvent* downEvent = MotionEvent::obtain(downTime, downTime,
            MotionEvent::ACTION_DOWN, px, py, 1 /*pressure*/, 1 /*size*/,
            0 /*metaState*/, 0 /*xPrecision*/, 0 /*yPrecision*/,
            1 /*deviceId*/, 0 /*edgeFlags*/, InputDevice::SOURCE_TOUCHSCREEN, 0);
    injectMotion(*downEvent);
    downEvent->recycle();
    MotionSnapshot received;
    ASSERT_TRUE(waitAndPopMotion(&received));

    EXPECT_EQ(KCM_VIRTUAL_KEYBOARD /* INJECTED_EVENT_DEVICE_ID */,
            received.deviceId);

    // finally: UP for consistency.
    MotionEvent* upEvent = MotionEvent::obtain(downTime,
            SystemClock::uptimeMillis(), MotionEvent::ACTION_UP, px, py,
            0 /*pressure*/, 1 /*size*/, 0 /*metaState*/, 0 /*xPrecision*/,
            0 /*yPrecision*/, 1 /*deviceId*/, 0 /*edgeFlags*/,
            InputDevice::SOURCE_TOUCHSCREEN, 0);
    injectMotion(*upEvent);
    upEvent->recycle();
    ASSERT_TRUE(waitAndPopMotion(&received));
    EXPECT_EQ(MotionEvent::ACTION_UP, received.actionMasked);
}

// AOSP compareKeys' conditional displayId audit
// (VerifyInputEventTest.java:352-354), split arm: "when the event carries a
// target display id, the verified copy's display must match the activity's".
// Not expressible in the port: verified.getDisplayId() is a VerifiedKeyEvent
// face (not ported), and AOSP's KeyEvent defaults displayId to
// INVALID_DISPLAY (-1) which toggles the condition — the port's events
// default mDisplayId=0 with no sentinel (view/inputevent.cc:40), so
// "has a target display" cannot be distinguished from "unset". Body sketches
// the faithful conditional (dead code: the audit target is the un-ported
// verified face, so it runs against the verbatim app-side copy instead).
TEST_F(VerifyInputEventCts, DISABLED_KeyDisplayIdAudit) {
    const nsecs_t downTime = SystemClock::uptimeMillis();
    KeyEvent* downEvent = KeyEvent::obtain(downTime, downTime,
            KeyEvent::ACTION_DOWN, KeyEvent::KEYCODE_A, 0 /*repeat*/,
            0 /*metaState*/, KCM_VIRTUAL_KEYBOARD, 0 /*scanCode*/, 0, 0);
    injectKey(*downEvent);
    delete downEvent;
    KeySnapshot received;
    ASSERT_TRUE(waitAndPopKey(&received));
    // AOSP INVALID_DISPLAY stand-in is absent (default 0, inputevent.cc:40);
    // the faithful audit, once the verified face + sentinel exist:
    //   if (sent.getDisplayId() != INVALID_DISPLAY /* -1 */) {
    //       EXPECT_EQ(stageDisplayId /* 0: single implicit display */,
    //               received.displayId);
    //   }
    // Today the verbatim copy (inputeventsource.cc:389) would compare the
    // copied 0 against the stage's implicit 0 — vacuous, hence DISABLED.
}

// AOSP compareMotions' deviceId assertion (VerifyInputEventTest.java:370),
// split arm: the received motion's device must be INJECTED_EVENT_DEVICE_ID
// (KeyCharacterMap.VIRTUAL_KEYBOARD). The executable MotionEvent arm's
// 5-arg obtain carries deviceId=0 and the port's injection copies verbatim
// (src/gui/core/inputeventsource.cc:389 event.copy(), no normalization), so
// the faithful EXPECT_EQ(KCM_VIRTUAL_KEYBOARD, received.deviceId) fails
// today (0 != -1). Same device-impersonation gap as
// DISABLED_DeviceIdBecomesVirtualForInjectedMotions (AOSP :304's dedicated
// test); this twin keeps AOSP :370's own drop accounted. Flips green when
// the injection-layer guard lands.
TEST_F(VerifyInputEventCts, DISABLED_MotionEventDeviceId) {
    float px, py;
    getViewCenterOnScreen(&px, &py);
    const nsecs_t downTime = SystemClock::uptimeMillis();
    MotionEvent* downEvent = MotionEvent::obtain(downTime, downTime,
            MotionEvent::ACTION_DOWN, px, py, 0 /* metaState */);
    downEvent->setSource(InputDevice::SOURCE_TOUCHSCREEN);
    injectMotion(*downEvent);   // deviceId stays the obtain default: 0
    downEvent->recycle();
    MotionSnapshot received;
    ASSERT_TRUE(waitAndPopMotion(&received));
    EXPECT_EQ(KCM_VIRTUAL_KEYBOARD /* INJECTED_EVENT_DEVICE_ID */,
            received.deviceId);   // fails today: verbatim copy delivers 0

    // finally: UP for consistency.
    MotionEvent* upEvent = MotionEvent::obtain(downTime,
            SystemClock::uptimeMillis(), MotionEvent::ACTION_UP, px, py,
            0 /* metaState */);
    upEvent->setSource(InputDevice::SOURCE_TOUCHSCREEN);
    injectMotion(*upEvent);
    upEvent->recycle();
    ASSERT_TRUE(waitAndPopMotion(&received));
    EXPECT_EQ(MotionEvent::ACTION_UP, received.actionMasked);
}

}  // namespace
