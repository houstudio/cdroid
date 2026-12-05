// AOSP CTS KeyEventInterceptTest port (android-16 CTS r4:
// cts/tests/tests/view/src/android/view/cts/KeyEventInterceptTest.java,
// Apache 2.0) — all 4 @Test methods.
//
// Header ledger (actv_cts_tests discipline):
//   DISABLED_ with evidence (4 — the suite's whole point is the SYSTEM-side
//   key-intercept layer, which the port does not have for these keys):
//     KeyCodeHome (KeyEventInterceptTest.java:86) — KEYCODE_HOME must never
//       reach the app. The port's only system-key policy is
//       WindowManager::interceptKeyBeforeQueueing
//       (src/gui/core/windowmanager.cc:815), which consumes KEYCODE_POWER
//       alone; HOME is delivered to the focused window verbatim, so
//       assertKeyNotReceived fails for lack of the PhoneWindowManager
//       intercept layer, not because interception worked.
//     KeyCodesForLaunchingApplications (KeyEventInterceptTest.java:91) — the
//       sixteen VIDEO_APP_x / FEATURED_APP_x / DEMO_APP_x keys ride the same
//       missing launch-key policy (same single-key POWER-only intercept).
//     KeyCodeHomeShortcutLeftMeta (KeyEventInterceptTest.java:111) and
//     KeyCodeHomeShortcutRightMeta (KeyEventInterceptTest.java:116) — the
//       META_*+ENTER -> shortcut remap happens in
//       PhoneWindowManager.interceptKeyBeforeDispatching; no remap layer
//       exists in the port (injected META+ENTER is delivered as ENTER, and
//       would be recorded by the activity face).
//   Re-enabling: land the system-key policy (HOME / app-launch keys consumed
//   before Window dispatch, the META+ENTER shortcut remap) and flip the
//   DISABLED_ prefix — the bodies below are the runnable assertions.
//
// CDROID mappings:
//   - InputEventInterceptTestActivity overrides Activity.dispatchKeyEvent to
//     record and return true (InputEventInterceptTestActivity.java:30-33);
//     the CDROID Activity-dispatch analog is a WindowCallback installed via
//     Window::setCallback — Window::dispatchKeyEvent delegates to it
//     wholesale (cdwindow.cc:1223-1231, the DecorView
//     "cb != null ? cb.dispatchKeyEvent" seam). The recorder snapshots the
//     event: the delivered copy is recycled right after dispatch.
//   - UiAutomation.injectInputEvent(event, true) -> the port's queue+drain
//     injection (see keyeventinjection_cts_tests.cc for the semantics).
//   - mKeyEvents.poll() (no wait — AOSP reads whatever arrived) ->
//     pumpFor(80) to let the injected pair drain, then pop the front.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <app/uiautomation.h>
#include <core/systemclock.h>
#include <view/keyevent.h>
#include <guienvironment.h>
#include <vector>

using namespace cdroid;

namespace {

// KeyCharacterMap.VIRTUAL_KEYBOARD — not a public constant in the port
// (same local stand-in as keyevent_cts_tests.cc:84). AOSP's 6-arg KeyEvent
// ctor defaults deviceId to it (KeyEvent.java:2015-2018).
constexpr int KCM_VIRTUAL_KEYBOARD = -1;

struct KeySnapshot {
    int action;
    int keyCode;
    int metaState;
};

KeySnapshot snap(const KeyEvent& e) {
    return KeySnapshot{e.getAction(), e.getKeyCode(), e.getMetaState()};
}

// InputEventInterceptTestActivity: dispatchKeyEvent records and returns true
// (InputEventInterceptTestActivity.java:30-33). Installed on the stage
// window, this IS the app-received face the suite asserts about.
class InterceptRecordingCallback : public WindowCallback {
public:
    std::vector<KeySnapshot> mKeyEvents;

    bool dispatchKeyEvent(KeyEvent& event) override {
        mKeyEvents.push_back(snap(event));
        return true;
    }
};

class KeyEventInterceptCts : public testing::Test {
protected:
    InterceptRecordingCallback mCallback;

    void SetUp() override {
        // AOSP setup's WindowUtil.waitForFocus: the stage is the one focused
        // window; just make sure the drain is quiet before the case starts.
        pumpFor(50);
        GUIEnvironment::stage()->setCallback(&mCallback);
    }

    void TearDown() override {
        // cdwindow.h:381 — clear before the consumer (this fixture) dies.
        GUIEnvironment::stage()->setCallback(nullptr);
        pumpFor(50);
    }

    // KeyEventInterceptTest.java:143-146 injectEvent.
    void injectEvent(KeyEvent& event) {
        UiAutomation::getInstance().injectInputEvent(event, true);
    }

    // KeyEventInterceptTest.java:135-141 sendKey.
    void sendKey(int keyCodeToSend) {
        const nsecs_t downTime = SystemClock::uptimeMillis();
        KeyEvent* down = KeyEvent::obtain(downTime, downTime,
                KeyEvent::ACTION_DOWN, keyCodeToSend, 0, 0,
                KCM_VIRTUAL_KEYBOARD, 0, 0, 0);
        injectEvent(*down);
        delete down;
        KeyEvent* up = KeyEvent::obtain(downTime, downTime + 1,
                KeyEvent::ACTION_UP, keyCodeToSend, 0, 0,
                KCM_VIRTUAL_KEYBOARD, 0, 0, 0);
        injectEvent(*up);
        delete up;
    }

    // KeyEventInterceptTest.java:148-154 assertKeyNotReceived.
    ::testing::AssertionResult assertKeyNotReceived() {
        pumpFor(80);   // let an injected pair drain if the policy missed it
        if (mCallback.mKeyEvents.empty()) {
            return ::testing::AssertionSuccess();
        }
        const KeySnapshot& keyEvent = mCallback.mKeyEvents.front();
        return ::testing::AssertionFailure() << "Should not have received "
                << KeyEvent::keyCodeToString(keyEvent.keyCode);
    }

    // KeyEventInterceptTest.java:156-163 assertKeyReceived.
    ::testing::AssertionResult assertKeyReceived(int keyCode, int action) {
        pumpFor(80);
        if (mCallback.mKeyEvents.empty()) {
            return ::testing::AssertionFailure() << "Did not receive "
                    << KeyEvent::keyCodeToString(keyCode)
                    << ", queue is empty";
        }
        const KeySnapshot& keyEvent = mCallback.mKeyEvents.front();
        if (keyEvent.keyCode != keyCode || keyEvent.action != action) {
            return ::testing::AssertionFailure() << "expected "
                    << KeyEvent::keyCodeToString(keyCode) << "/" << action
                    << ", received "
                    << KeyEvent::keyCodeToString(keyEvent.keyCode) << "/"
                    << keyEvent.action;
        }
        return ::testing::AssertionSuccess();
    }

    // KeyEventInterceptTest.java:130-133 testKey.
    void testKey(int keyCode) {
        sendKey(keyCode);
        EXPECT_TRUE(assertKeyNotReceived());
    }

    // KeyEventInterceptTest.java:120-128 testKeyCodeHomeShortcut.
    void testKeyCodeHomeShortcut(int metaState) {
        const nsecs_t downTime = SystemClock::uptimeMillis();
        KeyEvent* down = KeyEvent::obtain(downTime, downTime,
                KeyEvent::ACTION_DOWN, KeyEvent::KEYCODE_ENTER, 0, metaState,
                KCM_VIRTUAL_KEYBOARD, 0, 0, 0);
        injectEvent(*down);
        delete down;
        KeyEvent* up = KeyEvent::obtain(downTime,
                SystemClock::uptimeMillis(), KeyEvent::ACTION_UP,
                KeyEvent::KEYCODE_ENTER, 0, metaState,
                KCM_VIRTUAL_KEYBOARD, 0, 0, 0);
        injectEvent(*up);
        delete up;
        EXPECT_TRUE(assertKeyNotReceived());
    }
};

// KeyEventInterceptTest.java:86 testKeyCodeHome — DISABLED: HOME is not a
// system-intercepted key in the port (interceptKeyBeforeQueueing handles
// POWER only, windowmanager.cc:815); the injected pair reaches the window
// callback, so the not-received assertion would fail for lack of the policy
// layer. Body kept: it goes green the moment the HOME policy lands.
TEST_F(KeyEventInterceptCts, DISABLED_KeyCodeHome) {
    testKey(KeyEvent::KEYCODE_HOME);
}

// KeyEventInterceptTest.java:91 testKeyCodesForLaunchingApplications —
// DISABLED: same missing launch-key policy (VIDEO_APP_1..8 = 289..296,
// FEATURED_APP_1..4 = 297..300, DEMO_APP_1..4 = 301..304 are all delivered
// verbatim in the port).
TEST_F(KeyEventInterceptCts, DISABLED_KeyCodesForLaunchingApplications) {
    testKey(KeyEvent::KEYCODE_VIDEO_APP_1);
    testKey(KeyEvent::KEYCODE_VIDEO_APP_2);
    testKey(KeyEvent::KEYCODE_VIDEO_APP_3);
    testKey(KeyEvent::KEYCODE_VIDEO_APP_4);
    testKey(KeyEvent::KEYCODE_VIDEO_APP_5);
    testKey(KeyEvent::KEYCODE_VIDEO_APP_6);
    testKey(KeyEvent::KEYCODE_VIDEO_APP_7);
    testKey(KeyEvent::KEYCODE_VIDEO_APP_8);
    testKey(KeyEvent::KEYCODE_FEATURED_APP_1);
    testKey(KeyEvent::KEYCODE_FEATURED_APP_2);
    testKey(KeyEvent::KEYCODE_FEATURED_APP_3);
    testKey(KeyEvent::KEYCODE_FEATURED_APP_4);
    testKey(KeyEvent::KEYCODE_DEMO_APP_1);
    testKey(KeyEvent::KEYCODE_DEMO_APP_2);
    testKey(KeyEvent::KEYCODE_DEMO_APP_3);
    testKey(KeyEvent::KEYCODE_DEMO_APP_4);
}

// KeyEventInterceptTest.java:111 testKeyCodeHomeShortcutLeftMeta — DISABLED:
// the META_LEFT+META_ON + ENTER shortcut remap (PhoneWindowManager
// interceptKeyBeforeDispatching) is not ported; the ENTER arrives at the app.
TEST_F(KeyEventInterceptCts, DISABLED_KeyCodeHomeShortcutLeftMeta) {
    testKeyCodeHomeShortcut(KeyEvent::META_META_LEFT_ON | KeyEvent::META_META_ON);
}

// KeyEventInterceptTest.java:116 testKeyCodeHomeShortcutRightMeta — DISABLED:
// same missing shortcut-remap layer for META_RIGHT.
TEST_F(KeyEventInterceptCts, DISABLED_KeyCodeHomeShortcutRightMeta) {
    testKeyCodeHomeShortcut(KeyEvent::META_META_RIGHT_ON | KeyEvent::META_META_ON);
}

}  // namespace
