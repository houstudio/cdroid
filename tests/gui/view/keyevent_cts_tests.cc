// AOSP CTS KeyEventTest port (android-16 CTS r4:
// cts/tests/tests/view/src/android/view/cts/KeyEventTest.java, Apache 2.0) —
// all 46 @Test methods: 37 executable + 9 DISABLED_ (framework gaps and the
// NativeHeapLeakDetector arms). The sibling tests/gui/view/keyevent_tests.cc
// holds the non-CTS unit tests (keyCodeToString/metaStateToString/axis*) and
// an earlier GTEST_SKIP-based rendering of this same suite; this file is the
// separate full-ledger port and does not touch it.
//
// Header ledger (actv_cts_tests discipline):
//   Executable, framework face exercised directly (31):
//     Constructor, GetKeyData, Dispatch, GetMetaState, GetEventTime,
//     GetDownTime, GetUnicodeChar1, GetUnicodeChar2, GetNumber, GetDeviceId,
//     ToString, IsModifierKey, NormalizeMetaState, MetaStateHasNoModifiers,
//     MetaStateHasModifiers, HasNoModifiers, HasModifiers, GetDisplayLabel,
//     GetMatch, GetMatchWithMeta, GetAction, GetRepeatCount, GetKeyCode,
//     GetFlags, GetScanCode, AccessSource, MetaOn, IsLongPress,
//     KeyCodeFromString, NativeConverter, NativeToJavaConverter.
//   Executable through verbatim android-36 shims over ported primitives
//     (6) — the static/inline is not declared in src/gui/view/keyevent.h;
//     replace the shim with the KeyEvent:: call once it lands:
//     MetaKeyStates: isSymPressed() (the other five predicates are ported).
//     GetMaxKeyCode: getMaxKeyCode() { return LAST_KEYCODE; }.
//     GetModifierMetaStateMask: getModifierMetaStateMask() { return
//       META_MODIFIER_MASK; }.
//     ChangeAction / ChangeFlags / ChangeTimeRepeat: the change* statics are
//       not ported (espresso keeps its own local changeTimeRepeat for the
//       same reason, src/gui/app/espresso/uicontrollerimpl.h:88); the shims
//       are field-copy rewrites through the public 10-arg obtain(), so they
//       still exercise the real factory + getters.
//   DISABLED_ with evidence (7 framework gaps):
//     GetCharacters — no characters surface on CDROID KeyEvent.
//     GetDeadChar — dead-key combination table not ported.
//     IsSystem — isSystem() not ported.
//     IsPrintingKey — isPrintingKey() not ported.
//     IsMediaSessionKey — isMediaSessionKey() not ported (pure keycode
//       switch; a shim would only test itself).
//     WriteToParcel / DescribeContents — KeyEvent has no parcel face (no
//       Parcelable base, no writeToParcel/describeContents anywhere).
//   DISABLED_ instrumentation arms (2):
//     NativeToJavaConverterMemoryLeak / JavaToNativeConverterMemoryLeak —
//     NativeHeapLeakDetector + ctsview_jni faces.
//   Not-portable notes riding inside executable cases:
//     Constructor: the characters ctor arm (KeyEventTest.java:109) is skipped
//       (see DISABLED_GetCharacters).
//     ChangeAction/ChangeFlags/ChangeTimeRepeat: the getCharacters() equality
//       arm of each assert chain is dropped (no characters surface).
//     MetaStateHasModifiers: AOSP expects IllegalArgumentException for 18
//       invalid modifier masks; the port LOGE's and returns false instead
//       (keyevent.cc:350) — asserted as EXPECT_FALSE with the divergence
//       recorded, a behavioral gap reported by this port.
//     The class-level @AppModeSdkSandbox annotation (KeyEventTest.java:61)
//       has no CDROID counterpart (no SDK sandbox); noted once here.
//     NativeConverter/NativeToJavaConverter: the ctsview_jni Java<->native
//       conversion has no managed/native split to cross here; the equivalent
//       copy face is KeyEvent::obtain(const KeyEvent&) / the field-by-field
//       10-arg obtain.
//
// CDROID mappings:
//   - Java's 9 constructor overloads -> KeyEvent::obtain() factories (the
//     port has no public ctors; stack construction leaves garbage members).
//     obtain() events are pool-allocated and deleted after use; the Java GC
//     arm of `mKeyEvent = new KeyEvent(...)` becomes fixture retarget().
//   - new KeyEvent(action, code) uses deviceId KeyCharacterMap.VIRTUAL_KEYBOARD
//     = -1 (android-36 KeyCharacterMap.java); the port does not export the
//     constant -> KCM_VIRTUAL_KEYBOARD below.
//   - Mockito mock(KeyEvent.Callback) -> RecordingKeyCallback call ledger.
//   - KeyEvent.toString() -> operator<<(std::ostream&, const KeyEvent&).
#include <gtest/gtest.h>
#include <view/keyevent.h>
#include <core/inputdevice.h>
#include <core/systemclock.h>
#include <text/method/metakeylistener.h>
#include <sstream>
#include <string>
#include <vector>

using namespace cdroid;

namespace {

// android-36 KeyCharacterMap.java: VIRTUAL_KEYBOARD = -1. The CDROID
// KeyCharacterMap does not export the constant; KeyEvent::getKeyCharacterMap()
// routes deviceId < 0 to the shared default map (Generic.kcm / qwerty.kcm).
constexpr int KCM_VIRTUAL_KEYBOARD = -1;

// --- Framework-gap shims: verbatim android-36 bodies over ported primitives.
// --- Listed in the header ledger; replace with KeyEvent:: calls once ported.

// android-36 KeyEvent.java: isSymPressed() is a one-line inline the port
// omitted (isAltPressed/isShiftPressed/isCtrlPressed/isMetaPressed/
// isFunctionPressed all exist in src/gui/view/keyevent.h:196-200).
bool isSymPressed(const KeyEvent& event) {
    return (event.getMetaState() & KeyEvent::META_SYM_ON) != 0;
}

// android-36 KeyEvent.java: public static int getMaxKeyCode() { return LAST_KEYCODE; }
int getMaxKeyCode() {
    return KeyEvent::LAST_KEYCODE;
}

// android-36 KeyEvent.java: public static int getModifierMetaStateMask() {
//     return META_MODIFIER_MASK; }
int getModifierMetaStateMask() {
    return KeyEvent::META_MODIFIER_MASK;
}

// android-36 KeyEvent.java:2370 changeAction(event, action) — field copy with
// the action replaced; all state flows through the public 10-arg obtain().
KeyEvent* changeAction(KeyEvent* event, int action) {
    return KeyEvent::obtain(event->getDownTime(), event->getEventTime(), action,
            event->getKeyCode(), event->getRepeatCount(), event->getMetaState(),
            event->getDeviceId(), event->getScanCode(), event->getFlags(), event->getSource());
}

// android-36 KeyEvent.java:2381 changeFlags(event, flags) — copy, flags replaced.
KeyEvent* changeFlags(KeyEvent* event, int flags) {
    return KeyEvent::obtain(event->getDownTime(), event->getEventTime(), event->getAction(),
            event->getKeyCode(), event->getRepeatCount(), event->getMetaState(),
            event->getDeviceId(), event->getScanCode(), flags, event->getSource());
}

// android-36 KeyEvent.java:2323 changeTimeRepeat(event, eventTime, newRepeat).
KeyEvent* changeTimeRepeat(KeyEvent* event, int64_t eventTime, int newRepeat) {
    return KeyEvent::obtain(event->getDownTime(), eventTime, event->getAction(),
            event->getKeyCode(), newRepeat, event->getMetaState(),
            event->getDeviceId(), event->getScanCode(), event->getFlags(), event->getSource());
}

// Mockito mock(KeyEvent.Callback) replacement: records every invocation
// (method, keyCode, count, event identity) and answers exactly what the
// KeyEventTest stubs answer (KeyEventTest.java:211-217).
class RecordingKeyCallback : public KeyEvent::Callback {
public:
    struct Call {
        const char* method;
        int keyCode;
        int count;
        const KeyEvent* event;
    };
    std::vector<Call> calls;

    bool onKeyDown(int keyCode, KeyEvent& event) override {
        calls.push_back({"onKeyDown", keyCode, 0, &event});
        return true;   // doReturn(true).when(callback).onKeyDown(anyInt(), any(KeyEvent.class))
    }
    bool onKeyLongPress(int keyCode, KeyEvent& event) override {
        calls.push_back({"onKeyLongPress", keyCode, 0, &event});
        return false;
    }
    bool onKeyUp(int keyCode, KeyEvent& event) override {
        calls.push_back({"onKeyUp", keyCode, 0, &event});
        return true;   // doReturn(true).when(callback).onKeyUp(anyInt(), any(KeyEvent.class))
    }
    bool onKeyMultiple(int keyCode, int count, KeyEvent& event) override {
        calls.push_back({"onKeyMultiple", keyCode, count, &event});
        return (count < 1) ? false : true;   // doAnswer (KeyEventTest.java:214-217)
    }
};

}  // namespace

class KeyEventCts : public testing::Test {
protected:
    KeyEvent* mKeyEvent = nullptr;
    int64_t mDownTime = 0;
    int64_t mEventTime = 0;

    void SetUp() override {
        /* AOSP 2-arg ctor delegates downTime=0/eventTime=0 (36 KeyEvent.java:1975-1978). */
        mKeyEvent = KeyEvent::obtain(0, 0,
                KeyEvent::ACTION_DOWN, KeyEvent::KEYCODE_0, 0, 0, KCM_VIRTUAL_KEYBOARD, 0, 0, 0);
        mDownTime = SystemClock::uptimeMillis();
        mEventTime = SystemClock::uptimeMillis();
    }

    void TearDown() override {
        delete mKeyEvent;
        mKeyEvent = nullptr;
    }

    // The Java tests reassign mKeyEvent = new KeyEvent(...); the old object is
    // GC'd there. Here every obtain() is a pool object we own — retarget()
    // carries that ownership hand-off (delete the previous, store the new).
    void retarget(KeyEvent* event) {
        delete mKeyEvent;
        mKeyEvent = event;
    }
};

// KeyEventTest.java:91 testConstructor — every Java ctor overload is an
// obtain() factory here (the port has no public ctors; stack construction
// leaves garbage members).
TEST_F(KeyEventCts, Constructor) {
    // new KeyEvent(ACTION_DOWN, KEYCODE_0) — deviceId = VIRTUAL_KEYBOARD.
    KeyEvent* e = KeyEvent::obtain(0, 0,
            KeyEvent::ACTION_DOWN, KeyEvent::KEYCODE_0, 0, 0, KCM_VIRTUAL_KEYBOARD, 0, 0, 0);
    delete e;

    // new KeyEvent(mDownTime, mEventTime, ACTION_DOWN, KEYCODE_0, 5)
    e = KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN, KeyEvent::KEYCODE_0, 5, 0, KCM_VIRTUAL_KEYBOARD, 0, 0, 0);
    delete e;

    // ... + META_SHIFT_ON
    e = KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN, KeyEvent::KEYCODE_0, 5, KeyEvent::META_SHIFT_ON, KCM_VIRTUAL_KEYBOARD, 0, 0, 0);
    delete e;

    // ... + deviceId 1, scanCode 1
    e = KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN, KeyEvent::KEYCODE_0, 5,
            KeyEvent::META_SHIFT_ON, 1, 1, 0, 0);
    delete e;

    // ... + FLAG_SOFT_KEYBOARD
    e = KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN, KeyEvent::KEYCODE_0, 5,
            KeyEvent::META_SHIFT_ON, 1, 1, KeyEvent::FLAG_SOFT_KEYBOARD, 0);
    delete e;

    // KeyEvent keyEvent = new KeyEvent(ACTION_DOWN, KEYCODE_0);
    //     new KeyEvent(keyEvent);            -> obtain(const KeyEvent&)
    //     new KeyEvent(keyEvent, mEventTime, 1) — android-36 body copies all
    //         fields then overrides eventTime/repeat (== changeTimeRepeat).
    KeyEvent* keyEvent = KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN,
            KeyEvent::KEYCODE_0, 0, 0, KCM_VIRTUAL_KEYBOARD, 0, 0, 0);
    KeyEvent* copy = KeyEvent::obtain(*keyEvent);
    delete copy;
    KeyEvent* timeShifted = KeyEvent::obtain(keyEvent->getDownTime(), mEventTime,
            keyEvent->getAction(), keyEvent->getKeyCode(), 1, keyEvent->getMetaState(),
            keyEvent->getDeviceId(), keyEvent->getScanCode(), keyEvent->getFlags(),
            keyEvent->getSource());
    delete timeShifted;
    delete keyEvent;

    // new KeyEvent(mDownTime, "test", 0, FLAG_SOFT_KEYBOARD) — NOT PORTED: the
    // characters ctor does not exist (see DISABLED_GetCharacters).
}

// KeyEventTest.java:113 testGetCharacters — DISABLED: framework gap.
TEST_F(KeyEventCts, DISABLED_GetCharacters) {
    // Evidence: CDROID KeyEvent has no characters surface — no getCharacters()
    // in src/gui/view/keyevent.h and the obtain() characters parameter is a
    // commented-out remnant (src/gui/view/keyevent.cc:85,99). The AOSP case
    // also covers ACTION_MULTIPLE/KEYCODE_UNKNOWN ctor semantics and the
    // parcel survival of mCharacters; all blocked on the same gap.
}

// KeyEventTest.java:129 testGetMaxKeyCode — executable via the LAST_KEYCODE
// constant (AOSP body: return LAST_KEYCODE; the static itself is not ported).
TEST_F(KeyEventCts, GetMaxKeyCode) {
    EXPECT_TRUE(getMaxKeyCode() > 0);
}

// KeyEventTest.java:134 testMetaKeyStates — the five ported predicates plus
// the isSymPressed() shim (inline not ported; header ledger).
TEST_F(KeyEventCts, MetaKeyStates) {
    retarget(KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN, KeyEvent::KEYCODE_0, 5, KeyEvent::META_ALT_ON, KCM_VIRTUAL_KEYBOARD, 0, 0, 0));
    EXPECT_TRUE(mKeyEvent->isAltPressed());
    EXPECT_FALSE(mKeyEvent->isCtrlPressed());
    EXPECT_FALSE(mKeyEvent->isFunctionPressed());
    EXPECT_FALSE(mKeyEvent->isMetaPressed());
    EXPECT_FALSE(mKeyEvent->isShiftPressed());
    EXPECT_FALSE(isSymPressed(*mKeyEvent));

    retarget(KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN, KeyEvent::KEYCODE_1, 4, KeyEvent::META_CTRL_ON, KCM_VIRTUAL_KEYBOARD, 0, 0, 0));
    EXPECT_FALSE(mKeyEvent->isAltPressed());
    EXPECT_TRUE(mKeyEvent->isCtrlPressed());
    EXPECT_FALSE(mKeyEvent->isFunctionPressed());
    EXPECT_FALSE(mKeyEvent->isMetaPressed());
    EXPECT_FALSE(mKeyEvent->isShiftPressed());
    EXPECT_FALSE(isSymPressed(*mKeyEvent));

    retarget(KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN, KeyEvent::KEYCODE_2, 3, KeyEvent::META_FUNCTION_ON, KCM_VIRTUAL_KEYBOARD, 0, 0, 0));
    EXPECT_FALSE(mKeyEvent->isAltPressed());
    EXPECT_FALSE(mKeyEvent->isCtrlPressed());
    EXPECT_TRUE(mKeyEvent->isFunctionPressed());
    EXPECT_FALSE(mKeyEvent->isMetaPressed());
    EXPECT_FALSE(mKeyEvent->isShiftPressed());
    EXPECT_FALSE(isSymPressed(*mKeyEvent));

    retarget(KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN, KeyEvent::KEYCODE_3, 2, KeyEvent::META_META_ON, KCM_VIRTUAL_KEYBOARD, 0, 0, 0));
    EXPECT_FALSE(mKeyEvent->isAltPressed());
    EXPECT_FALSE(mKeyEvent->isCtrlPressed());
    EXPECT_FALSE(mKeyEvent->isFunctionPressed());
    EXPECT_TRUE(mKeyEvent->isMetaPressed());
    EXPECT_FALSE(mKeyEvent->isShiftPressed());
    EXPECT_FALSE(isSymPressed(*mKeyEvent));

    retarget(KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN, KeyEvent::KEYCODE_4, 1, KeyEvent::META_SHIFT_ON, KCM_VIRTUAL_KEYBOARD, 0, 0, 0));
    EXPECT_FALSE(mKeyEvent->isAltPressed());
    EXPECT_FALSE(mKeyEvent->isCtrlPressed());
    EXPECT_FALSE(mKeyEvent->isFunctionPressed());
    EXPECT_FALSE(mKeyEvent->isMetaPressed());
    EXPECT_TRUE(mKeyEvent->isShiftPressed());
    EXPECT_FALSE(isSymPressed(*mKeyEvent));

    retarget(KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN, KeyEvent::KEYCODE_5, 0, KeyEvent::META_SYM_ON, KCM_VIRTUAL_KEYBOARD, 0, 0, 0));
    EXPECT_FALSE(mKeyEvent->isAltPressed());
    EXPECT_FALSE(mKeyEvent->isCtrlPressed());
    EXPECT_FALSE(mKeyEvent->isFunctionPressed());
    EXPECT_FALSE(mKeyEvent->isMetaPressed());
    EXPECT_FALSE(mKeyEvent->isShiftPressed());
    EXPECT_TRUE(isSymPressed(*mKeyEvent));
}

// KeyEventTest.java:191 testGetDeadChar — DISABLED: framework gap.
TEST_F(KeyEventCts, DISABLED_GetDeadChar) {
    // Evidence: KeyEvent.getDeadChar(accent, c) and the KeyCharacterMap
    // dead-key combination table behind it are not ported —
    // src/gui/text/method/qwertykeylistener.cc:76 records the same gap
    // ("Dead-key compose would go here (event.getDeadChar) — skipped").
    // AOSP expects getDeadChar('`', 'e') == 232 (e-grave).
}

// KeyEventTest.java:197 testGetKeyData.
TEST_F(KeyEventCts, GetKeyData) {
    retarget(KeyEvent::obtain(SystemClock::uptimeMillis(), SystemClock::uptimeMillis(),
            KeyEvent::ACTION_DOWN, KeyEvent::KEYCODE_Z, 0, 0, KCM_VIRTUAL_KEYBOARD, 0, 0, 0));
    KeyEvent::KeyData keyData;
    EXPECT_TRUE(mKeyEvent->getKeyData(keyData));

    EXPECT_EQ(u'Z', keyData.displayLabel);
    EXPECT_EQ(0, (int) keyData.number);
    EXPECT_EQ(u'z', keyData.meta[0]);
    EXPECT_EQ(u'Z', keyData.meta[1]);
    EXPECT_EQ(0, (int) keyData.meta[3]);
}

// KeyEventTest.java:210 testDispatch — Mockito mock becomes the recorder.
TEST_F(KeyEventCts, Dispatch) {
    RecordingKeyCallback callback;

    retarget(KeyEvent::obtain(SystemClock::uptimeMillis(), SystemClock::uptimeMillis(),
            KeyEvent::ACTION_DOWN, KeyEvent::KEYCODE_0, 0, 0, KCM_VIRTUAL_KEYBOARD, 0, 0, 0));
    EXPECT_TRUE(callback.calls.empty());   // verify(callback, never()).onKeyDown(...)
    EXPECT_TRUE(mKeyEvent->dispatch(&callback, nullptr, nullptr));
    ASSERT_EQ(1u, callback.calls.size());   // + verifyNoMoreInteractions
    EXPECT_STREQ("onKeyDown", callback.calls[0].method);
    EXPECT_EQ(KeyEvent::KEYCODE_0, callback.calls[0].keyCode);
    EXPECT_EQ(mKeyEvent, callback.calls[0].event);

    retarget(KeyEvent::obtain(SystemClock::uptimeMillis(), SystemClock::uptimeMillis(),
            KeyEvent::ACTION_UP, KeyEvent::KEYCODE_0, 0, 0, KCM_VIRTUAL_KEYBOARD, 0, 0, 0));
    EXPECT_TRUE(mKeyEvent->dispatch(&callback, nullptr, nullptr));
    ASSERT_EQ(2u, callback.calls.size());
    EXPECT_STREQ("onKeyUp", callback.calls[1].method);
    EXPECT_EQ(KeyEvent::KEYCODE_0, callback.calls[1].keyCode);
    EXPECT_EQ(mKeyEvent, callback.calls[1].event);

    int count = 2;
    retarget(KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_MULTIPLE, KeyEvent::KEYCODE_0, count, 0, KCM_VIRTUAL_KEYBOARD, 0, 0, 0));
    EXPECT_TRUE(mKeyEvent->dispatch(&callback, nullptr, nullptr));
    ASSERT_EQ(3u, callback.calls.size());
    EXPECT_STREQ("onKeyMultiple", callback.calls[2].method);
    EXPECT_EQ(KeyEvent::KEYCODE_0, callback.calls[2].keyCode);
    EXPECT_EQ(count, callback.calls[2].count);
    EXPECT_EQ(mKeyEvent, callback.calls[2].event);

    count = 0;
    retarget(KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_MULTIPLE, KeyEvent::KEYCODE_0, count, 0, KCM_VIRTUAL_KEYBOARD, 0, 0, 0));
    EXPECT_TRUE(mKeyEvent->dispatch(&callback, nullptr, nullptr));
    // onKeyMultiple(0) answered false, so the dispatch synthesized a
    // down+up pair on the SAME (brand new) event instance; the Java verify
    // order (down/multiple/up) is Mockito's, the wire order is below.
    ASSERT_EQ(6u, callback.calls.size());   // verifyNoMoreInteractions
    EXPECT_STREQ("onKeyMultiple", callback.calls[3].method);
    EXPECT_EQ(KeyEvent::KEYCODE_0, callback.calls[3].keyCode);
    EXPECT_EQ(count, callback.calls[3].count);
    EXPECT_EQ(mKeyEvent, callback.calls[3].event);
    EXPECT_STREQ("onKeyDown", callback.calls[4].method);
    EXPECT_EQ(KeyEvent::KEYCODE_0, callback.calls[4].keyCode);
    EXPECT_EQ(mKeyEvent, callback.calls[4].event);
    EXPECT_STREQ("onKeyUp", callback.calls[5].method);
    EXPECT_EQ(KeyEvent::KEYCODE_0, callback.calls[5].keyCode);
    EXPECT_EQ(mKeyEvent, callback.calls[5].event);
}

// KeyEventTest.java:254 testGetMetaState.
TEST_F(KeyEventCts, GetMetaState) {
    const int metaState = KeyEvent::META_ALT_ON;
    retarget(KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_MULTIPLE, KeyEvent::KEYCODE_1, 1, metaState, KCM_VIRTUAL_KEYBOARD, 0, 0, 0));
    EXPECT_EQ(metaState, mKeyEvent->getMetaState());
}

// KeyEventTest.java:262 testGetEventTime.
TEST_F(KeyEventCts, GetEventTime) {
    retarget(KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN, KeyEvent::KEYCODE_0, 5, 0, KCM_VIRTUAL_KEYBOARD, 0, 0, 0));
    EXPECT_EQ(mEventTime, (int64_t) mKeyEvent->getEventTime());
}

// KeyEventTest.java:269 testGetDownTime.
TEST_F(KeyEventCts, GetDownTime) {
    retarget(KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN, KeyEvent::KEYCODE_0, 5, 0, KCM_VIRTUAL_KEYBOARD, 0, 0, 0));
    EXPECT_EQ(mDownTime, (int64_t) mKeyEvent->getDownTime());
}

// KeyEventTest.java:276 testGetUnicodeChar1.
TEST_F(KeyEventCts, GetUnicodeChar1) {
    // 48 is Unicode character of '0'
    EXPECT_EQ(48, mKeyEvent->getUnicodeChar());

    retarget(KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN, KeyEvent::KEYCODE_9, 5, 0, KCM_VIRTUAL_KEYBOARD, 0, 0, 0));
    // 57 is Unicode character of '9'
    EXPECT_EQ(57, mKeyEvent->getUnicodeChar());

    retarget(KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN, KeyEvent::KEYCODE_ALT_LEFT, 5, KeyEvent::META_SHIFT_ON, KCM_VIRTUAL_KEYBOARD, 0, 0, 0));
    // 'ALT' key is not a type Unicode character.
    EXPECT_EQ(0, mKeyEvent->getUnicodeChar());
}

// KeyEventTest.java:292 testGetUnicodeChar2 — the metaState argument variant;
// MetaKeyKeyListener.META_CAP_LOCKED (0x100) must not disturb the digit.
TEST_F(KeyEventCts, GetUnicodeChar2) {
    // 48 is Unicode character of '0'
    EXPECT_EQ(48, mKeyEvent->getUnicodeChar(MetaKeyKeyListener::META_CAP_LOCKED));
    retarget(KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN, KeyEvent::KEYCODE_9, 5, 0, KCM_VIRTUAL_KEYBOARD, 0, 0, 0));

    // 57 is Unicode character of '9'
    EXPECT_EQ(57, mKeyEvent->getUnicodeChar(0));

    retarget(KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN, KeyEvent::KEYCODE_ALT_LEFT, 5, KeyEvent::META_SHIFT_ON, KCM_VIRTUAL_KEYBOARD, 0, 0, 0));
    // 'ALT' key is not a type Unicode character.
    EXPECT_EQ(0, mKeyEvent->getUnicodeChar(0));
}

// KeyEventTest.java:308 testGetNumber.
TEST_F(KeyEventCts, GetNumber) {
    // 48 is associated with key '0'
    EXPECT_EQ(48, (int) mKeyEvent->getNumber());

    retarget(KeyEvent::obtain(SystemClock::uptimeMillis(), SystemClock::uptimeMillis(),
            KeyEvent::ACTION_DOWN, KeyEvent::KEYCODE_3, 0, 0, KCM_VIRTUAL_KEYBOARD, 0, 0, 0));
    // 51 is associated with key '3'
    EXPECT_EQ(51, (int) mKeyEvent->getNumber());
}

// KeyEventTest.java:318 testGetDeviceId.
TEST_F(KeyEventCts, GetDeviceId) {
    const int deviceId = 1;
    retarget(KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN, KeyEvent::KEYCODE_0, 5,
            KeyEvent::META_SHIFT_ON, deviceId, 1, 0, 0));
    EXPECT_EQ(deviceId, mKeyEvent->getDeviceId());
}

// KeyEventTest.java:325 testToString — make sure it does not throw; the
// toString port is operator<<(ostream&, const KeyEvent&).
TEST_F(KeyEventCts, ToString) {
    std::ostringstream out;
    out << *mKeyEvent;
}

// KeyEventTest.java:333 testGetModifierMetaStateMask — via the META_MODIFIER_MASK
// constant (AOSP body: return META_MODIFIER_MASK; the static is not ported).
TEST_F(KeyEventCts, GetModifierMetaStateMask) {
    const int mask = getModifierMetaStateMask();
    EXPECT_TRUE((mask & KeyEvent::META_SHIFT_ON) != 0);
    EXPECT_TRUE((mask & KeyEvent::META_SHIFT_LEFT_ON) != 0);
    EXPECT_TRUE((mask & KeyEvent::META_SHIFT_RIGHT_ON) != 0);
    EXPECT_TRUE((mask & KeyEvent::META_ALT_ON) != 0);
    EXPECT_TRUE((mask & KeyEvent::META_ALT_LEFT_ON) != 0);
    EXPECT_TRUE((mask & KeyEvent::META_ALT_RIGHT_ON) != 0);
    EXPECT_TRUE((mask & KeyEvent::META_CTRL_ON) != 0);
    EXPECT_TRUE((mask & KeyEvent::META_CTRL_LEFT_ON) != 0);
    EXPECT_TRUE((mask & KeyEvent::META_CTRL_RIGHT_ON) != 0);
    EXPECT_TRUE((mask & KeyEvent::META_META_ON) != 0);
    EXPECT_TRUE((mask & KeyEvent::META_META_LEFT_ON) != 0);
    EXPECT_TRUE((mask & KeyEvent::META_META_RIGHT_ON) != 0);
    EXPECT_TRUE((mask & KeyEvent::META_SYM_ON) != 0);
    EXPECT_TRUE((mask & KeyEvent::META_FUNCTION_ON) != 0);

    EXPECT_FALSE((mask & KeyEvent::META_CAPS_LOCK_ON) != 0);
    EXPECT_FALSE((mask & KeyEvent::META_NUM_LOCK_ON) != 0);
    EXPECT_FALSE((mask & KeyEvent::META_SCROLL_LOCK_ON) != 0);
}

// KeyEventTest.java:356 testIsModifierKey.
TEST_F(KeyEventCts, IsModifierKey) {
    EXPECT_TRUE(KeyEvent::isModifierKey(KeyEvent::KEYCODE_SHIFT_LEFT));
    EXPECT_TRUE(KeyEvent::isModifierKey(KeyEvent::KEYCODE_SHIFT_RIGHT));
    EXPECT_TRUE(KeyEvent::isModifierKey(KeyEvent::KEYCODE_ALT_LEFT));
    EXPECT_TRUE(KeyEvent::isModifierKey(KeyEvent::KEYCODE_ALT_RIGHT));
    EXPECT_TRUE(KeyEvent::isModifierKey(KeyEvent::KEYCODE_CTRL_LEFT));
    EXPECT_TRUE(KeyEvent::isModifierKey(KeyEvent::KEYCODE_CTRL_RIGHT));
    EXPECT_TRUE(KeyEvent::isModifierKey(KeyEvent::KEYCODE_META_LEFT));
    EXPECT_TRUE(KeyEvent::isModifierKey(KeyEvent::KEYCODE_META_RIGHT));
    EXPECT_TRUE(KeyEvent::isModifierKey(KeyEvent::KEYCODE_SYM));
    EXPECT_TRUE(KeyEvent::isModifierKey(KeyEvent::KEYCODE_NUM));
    EXPECT_TRUE(KeyEvent::isModifierKey(KeyEvent::KEYCODE_FUNCTION));

    EXPECT_FALSE(KeyEvent::isModifierKey(KeyEvent::KEYCODE_0));
}

// KeyEventTest.java:372 — UNDEFINED_META_STATE = 0x80000000 (Java int).
static const int UNDEFINED_META_STATE = 0x80000000;

// KeyEventTest.java:375 testNormalizeMetaState.
TEST_F(KeyEventCts, NormalizeMetaState) {
    // Already normalized values.
    EXPECT_EQ(0, KeyEvent::normalizeMetaState(0));
    EXPECT_EQ(getModifierMetaStateMask(),
            KeyEvent::normalizeMetaState(getModifierMetaStateMask()));

    // Values that require normalization.
    EXPECT_EQ(KeyEvent::META_SHIFT_LEFT_ON | KeyEvent::META_SHIFT_ON,
            KeyEvent::normalizeMetaState(KeyEvent::META_SHIFT_LEFT_ON));
    EXPECT_EQ(KeyEvent::META_SHIFT_RIGHT_ON | KeyEvent::META_SHIFT_ON,
            KeyEvent::normalizeMetaState(KeyEvent::META_SHIFT_RIGHT_ON));
    EXPECT_EQ(KeyEvent::META_ALT_LEFT_ON | KeyEvent::META_ALT_ON,
            KeyEvent::normalizeMetaState(KeyEvent::META_ALT_LEFT_ON));
    EXPECT_EQ(KeyEvent::META_ALT_RIGHT_ON | KeyEvent::META_ALT_ON,
            KeyEvent::normalizeMetaState(KeyEvent::META_ALT_RIGHT_ON));
    EXPECT_EQ(KeyEvent::META_CTRL_LEFT_ON | KeyEvent::META_CTRL_ON,
            KeyEvent::normalizeMetaState(KeyEvent::META_CTRL_LEFT_ON));
    EXPECT_EQ(KeyEvent::META_CTRL_RIGHT_ON | KeyEvent::META_CTRL_ON,
            KeyEvent::normalizeMetaState(KeyEvent::META_CTRL_RIGHT_ON));
    EXPECT_EQ(KeyEvent::META_META_LEFT_ON | KeyEvent::META_META_ON,
            KeyEvent::normalizeMetaState(KeyEvent::META_META_LEFT_ON));
    EXPECT_EQ(KeyEvent::META_META_RIGHT_ON | KeyEvent::META_META_ON,
            KeyEvent::normalizeMetaState(KeyEvent::META_META_RIGHT_ON));
    EXPECT_EQ(KeyEvent::META_CAPS_LOCK_ON,
            KeyEvent::normalizeMetaState(MetaKeyKeyListener::META_CAP_LOCKED));
    EXPECT_EQ(KeyEvent::META_ALT_ON,
            KeyEvent::normalizeMetaState(MetaKeyKeyListener::META_ALT_LOCKED));
    EXPECT_EQ(KeyEvent::META_SYM_ON,
            KeyEvent::normalizeMetaState(MetaKeyKeyListener::META_SYM_LOCKED));
    EXPECT_EQ(KeyEvent::META_SHIFT_ON,
            KeyEvent::normalizeMetaState(KeyEvent::META_SHIFT_ON | UNDEFINED_META_STATE));
}

// KeyEventTest.java:409 testMetaStateHasNoModifiers.
TEST_F(KeyEventCts, MetaStateHasNoModifiers) {
    EXPECT_TRUE(KeyEvent::metaStateHasNoModifiers(0));
    EXPECT_TRUE(KeyEvent::metaStateHasNoModifiers(KeyEvent::META_CAPS_LOCK_ON));
    EXPECT_TRUE(KeyEvent::metaStateHasNoModifiers(KeyEvent::META_NUM_LOCK_ON));
    EXPECT_TRUE(KeyEvent::metaStateHasNoModifiers(KeyEvent::META_SCROLL_LOCK_ON));

    EXPECT_FALSE(KeyEvent::metaStateHasNoModifiers(KeyEvent::META_SHIFT_ON));
    EXPECT_FALSE(KeyEvent::metaStateHasNoModifiers(KeyEvent::META_SHIFT_LEFT_ON));
    EXPECT_FALSE(KeyEvent::metaStateHasNoModifiers(KeyEvent::META_SHIFT_RIGHT_ON));
    EXPECT_FALSE(KeyEvent::metaStateHasNoModifiers(KeyEvent::META_ALT_ON));
    EXPECT_FALSE(KeyEvent::metaStateHasNoModifiers(KeyEvent::META_ALT_LEFT_ON));
    EXPECT_FALSE(KeyEvent::metaStateHasNoModifiers(KeyEvent::META_ALT_RIGHT_ON));
    EXPECT_FALSE(KeyEvent::metaStateHasNoModifiers(KeyEvent::META_CTRL_ON));
    EXPECT_FALSE(KeyEvent::metaStateHasNoModifiers(KeyEvent::META_CTRL_LEFT_ON));
    EXPECT_FALSE(KeyEvent::metaStateHasNoModifiers(KeyEvent::META_CTRL_RIGHT_ON));
    EXPECT_FALSE(KeyEvent::metaStateHasNoModifiers(KeyEvent::META_META_ON));
    EXPECT_FALSE(KeyEvent::metaStateHasNoModifiers(KeyEvent::META_META_LEFT_ON));
    EXPECT_FALSE(KeyEvent::metaStateHasNoModifiers(KeyEvent::META_META_RIGHT_ON));
    EXPECT_FALSE(KeyEvent::metaStateHasNoModifiers(KeyEvent::META_SYM_ON));
    EXPECT_FALSE(KeyEvent::metaStateHasNoModifiers(KeyEvent::META_FUNCTION_ON));
}

// KeyEventTest.java:432 testMetaStateHasModifiers.
TEST_F(KeyEventCts, MetaStateHasModifiers) {
    EXPECT_TRUE(KeyEvent::metaStateHasModifiers(0, 0));
    EXPECT_TRUE(KeyEvent::metaStateHasModifiers(
            KeyEvent::META_NUM_LOCK_ON | KeyEvent::META_CAPS_LOCK_ON
                    | KeyEvent::META_SCROLL_LOCK_ON, 0));
    EXPECT_TRUE(KeyEvent::metaStateHasModifiers(
            KeyEvent::META_SHIFT_ON | KeyEvent::META_SHIFT_LEFT_ON,
            KeyEvent::META_SHIFT_LEFT_ON));
    EXPECT_TRUE(KeyEvent::metaStateHasModifiers(
            KeyEvent::META_SHIFT_LEFT_ON | KeyEvent::META_SHIFT_RIGHT_ON,
            KeyEvent::META_SHIFT_LEFT_ON | KeyEvent::META_SHIFT_RIGHT_ON));
    EXPECT_TRUE(KeyEvent::metaStateHasModifiers(
            KeyEvent::META_SHIFT_LEFT_ON,
            KeyEvent::META_SHIFT_LEFT_ON));
    EXPECT_TRUE(KeyEvent::metaStateHasModifiers(
            KeyEvent::META_NUM_LOCK_ON | KeyEvent::META_CAPS_LOCK_ON
                    | KeyEvent::META_SCROLL_LOCK_ON | KeyEvent::META_SHIFT_LEFT_ON,
            KeyEvent::META_SHIFT_LEFT_ON));
    EXPECT_TRUE(KeyEvent::metaStateHasModifiers(
            KeyEvent::META_SHIFT_ON | KeyEvent::META_SHIFT_LEFT_ON,
            KeyEvent::META_SHIFT_ON));
    EXPECT_TRUE(KeyEvent::metaStateHasModifiers(
            KeyEvent::META_ALT_ON | KeyEvent::META_ALT_RIGHT_ON,
            KeyEvent::META_ALT_ON));
    EXPECT_TRUE(KeyEvent::metaStateHasModifiers(
            KeyEvent::META_ALT_LEFT_ON | KeyEvent::META_SHIFT_LEFT_ON,
            KeyEvent::META_ALT_ON | KeyEvent::META_SHIFT_ON));
    EXPECT_TRUE(KeyEvent::metaStateHasModifiers(
            KeyEvent::META_CTRL_RIGHT_ON | KeyEvent::META_META_LEFT_ON,
            KeyEvent::META_CTRL_RIGHT_ON | KeyEvent::META_META_ON));
    EXPECT_TRUE(KeyEvent::metaStateHasModifiers(
            KeyEvent::META_SYM_ON | KeyEvent::META_FUNCTION_ON | KeyEvent::META_CAPS_LOCK_ON,
            KeyEvent::META_SYM_ON | KeyEvent::META_FUNCTION_ON));

    EXPECT_FALSE(KeyEvent::metaStateHasModifiers(0, KeyEvent::META_SHIFT_ON));
    EXPECT_FALSE(KeyEvent::metaStateHasModifiers(
            KeyEvent::META_ALT_ON | KeyEvent::META_SHIFT_LEFT_ON,
            KeyEvent::META_SHIFT_ON));
    EXPECT_FALSE(KeyEvent::metaStateHasModifiers(
            KeyEvent::META_ALT_LEFT_ON | KeyEvent::META_SHIFT_LEFT_ON,
            KeyEvent::META_SHIFT_ON));
    EXPECT_FALSE(KeyEvent::metaStateHasModifiers(
            KeyEvent::META_ALT_LEFT_ON,
            KeyEvent::META_ALT_RIGHT_ON));
    EXPECT_FALSE(KeyEvent::metaStateHasModifiers(
            KeyEvent::META_ALT_LEFT_ON,
            KeyEvent::META_CTRL_LEFT_ON));

    // Divergence recorded (header ledger): AOSP throws IllegalArgumentException
    // for each of these 18 invalid modifier masks; the CDROID port LOGE's and
    // continues (src/gui/view/keyevent.cc:350-354), and metaState 0 never
    // equals a non-zero invalid mask, so each returns false.
    const int invalidModifiers[] = {
            KeyEvent::META_CAPS_LOCK_ON,
            KeyEvent::META_NUM_LOCK_ON,
            KeyEvent::META_SCROLL_LOCK_ON,
            MetaKeyKeyListener::META_CAP_LOCKED,
            MetaKeyKeyListener::META_ALT_LOCKED,
            MetaKeyKeyListener::META_SYM_LOCKED,
            KeyEvent::META_SHIFT_ON | KeyEvent::META_SHIFT_LEFT_ON,
            KeyEvent::META_SHIFT_ON | KeyEvent::META_SHIFT_RIGHT_ON,
            KeyEvent::META_SHIFT_ON | KeyEvent::META_SHIFT_LEFT_ON | KeyEvent::META_SHIFT_RIGHT_ON,
            KeyEvent::META_ALT_ON | KeyEvent::META_ALT_LEFT_ON,
            KeyEvent::META_ALT_ON | KeyEvent::META_ALT_RIGHT_ON,
            KeyEvent::META_ALT_ON | KeyEvent::META_ALT_LEFT_ON | KeyEvent::META_ALT_RIGHT_ON,
            KeyEvent::META_CTRL_ON | KeyEvent::META_CTRL_LEFT_ON,
            KeyEvent::META_CTRL_ON | KeyEvent::META_CTRL_RIGHT_ON,
            KeyEvent::META_CTRL_ON | KeyEvent::META_CTRL_LEFT_ON | KeyEvent::META_CTRL_RIGHT_ON,
            KeyEvent::META_META_ON | KeyEvent::META_META_LEFT_ON,
            KeyEvent::META_META_ON | KeyEvent::META_META_RIGHT_ON,
            KeyEvent::META_META_ON | KeyEvent::META_META_LEFT_ON | KeyEvent::META_META_RIGHT_ON,
    };
    for (int modifiers : invalidModifiers) {
        EXPECT_FALSE(KeyEvent::metaStateHasModifiers(0, modifiers));
    }

    EXPECT_FALSE(KeyEvent::metaStateHasModifiers(0, UNDEFINED_META_STATE));
}

// KeyEventTest.java:512 testHasNoModifiers.
TEST_F(KeyEventCts, HasNoModifiers) {
    retarget(KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN, KeyEvent::KEYCODE_A, 0, KeyEvent::META_CAPS_LOCK_ON, KCM_VIRTUAL_KEYBOARD, 0, 0, 0));
    EXPECT_TRUE(mKeyEvent->hasNoModifiers());

    retarget(KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN, KeyEvent::KEYCODE_A, 0, KeyEvent::META_CAPS_LOCK_ON | KeyEvent::META_SHIFT_ON, KCM_VIRTUAL_KEYBOARD, 0, 0, 0));
    EXPECT_FALSE(mKeyEvent->hasNoModifiers());
}

// KeyEventTest.java:523 testHasModifiers.
TEST_F(KeyEventCts, HasModifiers) {
    retarget(KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN, KeyEvent::KEYCODE_A, 0, KeyEvent::META_CAPS_LOCK_ON, KCM_VIRTUAL_KEYBOARD, 0, 0, 0));
    EXPECT_TRUE(mKeyEvent->hasModifiers(0));

    retarget(KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN, KeyEvent::KEYCODE_A, 0, KeyEvent::META_CAPS_LOCK_ON | KeyEvent::META_SHIFT_ON, KCM_VIRTUAL_KEYBOARD, 0, 0, 0));
    EXPECT_TRUE(mKeyEvent->hasModifiers(KeyEvent::META_SHIFT_ON));

    retarget(KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN, KeyEvent::KEYCODE_A, 0, KeyEvent::META_CAPS_LOCK_ON | KeyEvent::META_SHIFT_ON | KeyEvent::META_SHIFT_RIGHT_ON, KCM_VIRTUAL_KEYBOARD, 0, 0, 0));
    EXPECT_FALSE(mKeyEvent->hasModifiers(KeyEvent::META_SHIFT_LEFT_ON));
}

// KeyEventTest.java:539 testGetDisplayLabel.
TEST_F(KeyEventCts, GetDisplayLabel) {
    EXPECT_TRUE(mKeyEvent->getDisplayLabel() > 0);
}

// KeyEventTest.java:544 testIsSystem — DISABLED: framework gap.
TEST_F(KeyEventCts, DISABLED_IsSystem) {
    // Evidence: KeyEvent.isSystem() (android-36 KeyEvent.java:2416, the
    // native isSystemKey switch over MENU/SOFT_RIGHT/HOME/BACK/CALL/ENDCALL/
    // VOLUME_*/POWER/SEARCH/HEADSETHOOK/CAMERA/FOCUS/STEM_PRIMARY) is not
    // ported — no isSystem in src/gui/view/keyevent.{h,cc}.
}

// KeyEventTest.java:592 testIsPrintingKey — DISABLED: framework gap.
TEST_F(KeyEventCts, DISABLED_IsPrintingKey) {
    // Evidence: KeyEvent.isPrintingKey() (delegates to
    // KeyCharacterMap.isPrintingKey — Character.getType classification of the
    // display label) is not ported; tests/gui/view/keycharactermap_cts_tests.cc
    // records the same gap for the KCM face (its ~150-assertion table).
}

// KeyEventTest.java:613 testIsMediaSessionKey — DISABLED: framework gap.
TEST_F(KeyEventCts, DISABLED_IsMediaSessionKey) {
    // Evidence: KeyEvent.isMediaSessionKey(keyCode) (android-36
    // KeyEvent.java:2503, pure switch over the ten MEDIA_*/HEADSETHOOK codes)
    // is not ported — a test-side shim would only test itself, so the case
    // stays disabled until the static lands.
}

// KeyEventTest.java:629 testGetMatch — the 1-arg Java form passes the event's
// own meta state (0 here).
TEST_F(KeyEventCts, GetMatch) {
    // Our default key event is down + 0, so we expect getMatch to return our '0' character
    const char16_t chars012[3] = {u'0', u'1', u'2'};
    EXPECT_EQ(u'0', mKeyEvent->getMatch(chars012, 3, mKeyEvent->getMetaState()));

    // Our default key event is down + 0, so we expect getMatch to return the default 0
    const char16_t charsABC[3] = {u'A', u'B', u'C'};
    EXPECT_EQ(u'\0', mKeyEvent->getMatch(charsABC, 3, mKeyEvent->getMetaState()));

    retarget(KeyEvent::obtain(SystemClock::uptimeMillis(), SystemClock::uptimeMillis(),
            KeyEvent::ACTION_DOWN, KeyEvent::KEYCODE_S, 0, 0, KCM_VIRTUAL_KEYBOARD, 0, 0, 0));
    const char16_t chars2S[2] = {u'2', u'S'};
    EXPECT_EQ(u'S', mKeyEvent->getMatch(chars2S, 2, mKeyEvent->getMetaState()));
}

// KeyEventTest.java:641 testGetMatchWithMeta.
TEST_F(KeyEventCts, GetMatchWithMeta) {
    retarget(KeyEvent::obtain(SystemClock::uptimeMillis(), SystemClock::uptimeMillis(),
            KeyEvent::ACTION_DOWN, KeyEvent::KEYCODE_A, 0, 0, KCM_VIRTUAL_KEYBOARD, 0, 0, 0));
    const char16_t charsAa[2] = {u'a', u'A'};
    // With no meta state, we're expecting our key event to match the lowercase 'a' since
    // it's the first good match in the passed array
    EXPECT_EQ(u'a', mKeyEvent->getMatch(charsAa, 2, 0));
    // With SHIFT_ON meta state, we're expecting the same key event to match the uppercase
    // 'a' since it is a better match now
    EXPECT_EQ(u'A', mKeyEvent->getMatch(charsAa, 2, KeyEvent::META_SHIFT_ON));
}

// KeyEventTest.java:652 testGetAction.
TEST_F(KeyEventCts, GetAction) {
    EXPECT_EQ(KeyEvent::ACTION_DOWN, mKeyEvent->getAction());
}

// KeyEventTest.java:657 testGetRepeatCount.
TEST_F(KeyEventCts, GetRepeatCount) {
    const int repeatCount = 1;
    retarget(KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_MULTIPLE, KeyEvent::KEYCODE_0, repeatCount, 0, KCM_VIRTUAL_KEYBOARD, 0, 0, 0));
    EXPECT_EQ(repeatCount, mKeyEvent->getRepeatCount());
}

// KeyEventTest.java:665 testWriteToParcel — DISABLED: framework gap.
TEST_F(KeyEventCts, DISABLED_WriteToParcel) {
    // Evidence: KeyEvent has no parcel face — InputEvent is not a Parcelable
    // and KeyEvent implements neither writeToParcel nor a CREATOR
    // (src/gui/view/keyevent.h declares none; core/parcel.h's
    // writeParcelable has no KeyEvent channel). The AOSP case round-trips
    // all 11 fields through Parcel.obtain()/setDataPosition(0)/CREATOR.
}

// KeyEventTest.java:681 testDescribeContents — DISABLED: framework gap.
TEST_F(KeyEventCts, DISABLED_DescribeContents) {
    // Evidence: describeContents() belongs to the same un-ported Parcelable
    // face as writeToParcel (see DISABLED_WriteToParcel). The AOSP case only
    // asserts the call does not throw.
}

// KeyEventTest.java:687 testGetKeyCode.
TEST_F(KeyEventCts, GetKeyCode) {
    EXPECT_EQ(KeyEvent::KEYCODE_0, mKeyEvent->getKeyCode());
}

// KeyEventTest.java:692 testGetFlags.
TEST_F(KeyEventCts, GetFlags) {
    retarget(KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN,
            KeyEvent::KEYCODE_0, 5, KeyEvent::META_SHIFT_ON, 1, 1,
            KeyEvent::FLAG_WOKE_HERE, 0));
    EXPECT_EQ(KeyEvent::FLAG_WOKE_HERE, mKeyEvent->getFlags());

    retarget(KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN,
            KeyEvent::KEYCODE_0, 5, KeyEvent::META_SHIFT_ON, 1, 1,
            KeyEvent::FLAG_SOFT_KEYBOARD, 0));
    EXPECT_EQ(KeyEvent::FLAG_SOFT_KEYBOARD, mKeyEvent->getFlags());
}

// KeyEventTest.java:703 testGetScanCode.
TEST_F(KeyEventCts, GetScanCode) {
    const int scanCode = 1;
    retarget(KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN,
            KeyEvent::KEYCODE_0, 5, KeyEvent::META_SHIFT_ON, 1, scanCode, 0, 0));
    EXPECT_EQ(scanCode, mKeyEvent->getScanCode());
}

// KeyEventTest.java:711 testChangeAction — via the changeAction shim (static
// not ported; the shim drives the real obtain() + getters).
TEST_F(KeyEventCts, ChangeAction) {
    retarget(KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN,
            KeyEvent::KEYCODE_0, 5, KeyEvent::META_SHIFT_ON, 1, 1,
            KeyEvent::FLAG_WOKE_HERE, 0));

    KeyEvent* newEvent = changeAction(mKeyEvent, KeyEvent::ACTION_UP);
    EXPECT_EQ(KeyEvent::ACTION_UP, newEvent->getAction());
    EXPECT_EQ(mKeyEvent->getFlags(), newEvent->getFlags());
    EXPECT_EQ(mKeyEvent->getDisplayLabel(), newEvent->getDisplayLabel());
    EXPECT_EQ(mKeyEvent->getDeviceId(), newEvent->getDeviceId());
    EXPECT_EQ((int64_t) mKeyEvent->getDownTime(), (int64_t) newEvent->getDownTime());
    EXPECT_EQ((int64_t) mKeyEvent->getEventTime(), (int64_t) newEvent->getEventTime());
    EXPECT_EQ(mKeyEvent->getKeyCode(), newEvent->getKeyCode());
    EXPECT_EQ(mKeyEvent->getRepeatCount(), newEvent->getRepeatCount());
    // getCharacters() equality arm dropped: no characters surface (header ledger).
    delete newEvent;
}

// KeyEventTest.java:728 testChangeFlags — via the changeFlags shim.
TEST_F(KeyEventCts, ChangeFlags) {
    retarget(KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN,
            KeyEvent::KEYCODE_0, 5, KeyEvent::META_SHIFT_ON, 1, 1,
            KeyEvent::FLAG_WOKE_HERE, 0));

    KeyEvent* newEvent = changeFlags(mKeyEvent, KeyEvent::FLAG_FROM_SYSTEM);
    EXPECT_EQ(KeyEvent::FLAG_FROM_SYSTEM, newEvent->getFlags());
    EXPECT_EQ(mKeyEvent->getAction(), newEvent->getAction());
    EXPECT_EQ(mKeyEvent->getDisplayLabel(), newEvent->getDisplayLabel());
    EXPECT_EQ(mKeyEvent->getDeviceId(), newEvent->getDeviceId());
    EXPECT_EQ((int64_t) mKeyEvent->getDownTime(), (int64_t) newEvent->getDownTime());
    EXPECT_EQ((int64_t) mKeyEvent->getEventTime(), (int64_t) newEvent->getEventTime());
    EXPECT_EQ(mKeyEvent->getKeyCode(), newEvent->getKeyCode());
    EXPECT_EQ(mKeyEvent->getRepeatCount(), newEvent->getRepeatCount());
    // getCharacters() equality arm dropped: no characters surface (header ledger).
    delete newEvent;
}

// KeyEventTest.java:745 testChangeTimeRepeat — via the changeTimeRepeat shim.
TEST_F(KeyEventCts, ChangeTimeRepeat) {
    retarget(KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN,
            KeyEvent::KEYCODE_0, 5, KeyEvent::META_SHIFT_ON, 1, 1,
            KeyEvent::FLAG_WOKE_HERE, 0));

    const int64_t newEventTime = SystemClock::uptimeMillis();
    const int newRepeat = mKeyEvent->getRepeatCount() + 1;
    KeyEvent* newEvent = changeTimeRepeat(mKeyEvent, newEventTime, newRepeat);
    EXPECT_EQ(newEventTime, (int64_t) newEvent->getEventTime());
    EXPECT_EQ(newRepeat, newEvent->getRepeatCount());
    EXPECT_EQ(mKeyEvent->getFlags(), newEvent->getFlags());
    EXPECT_EQ(mKeyEvent->getAction(), newEvent->getAction());
    EXPECT_EQ(mKeyEvent->getDisplayLabel(), newEvent->getDisplayLabel());
    EXPECT_EQ(mKeyEvent->getDeviceId(), newEvent->getDeviceId());
    EXPECT_EQ((int64_t) mKeyEvent->getDownTime(), (int64_t) newEvent->getDownTime());
    EXPECT_EQ(mKeyEvent->getKeyCode(), newEvent->getKeyCode());
    // getCharacters() equality arm dropped: no characters surface (header ledger).
    delete newEvent;
}

// KeyEventTest.java:764 testAccessSource.
TEST_F(KeyEventCts, AccessSource) {
    mKeyEvent->setSource(InputDevice::SOURCE_KEYBOARD);
    EXPECT_EQ(InputDevice::SOURCE_KEYBOARD, mKeyEvent->getSource());

    mKeyEvent->setSource(InputDevice::SOURCE_HDMI);
    EXPECT_EQ(InputDevice::SOURCE_HDMI, mKeyEvent->getSource());
}

// KeyEventTest.java:773 testMetaOn.
TEST_F(KeyEventCts, MetaOn) {
    retarget(KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN, KeyEvent::KEYCODE_A, 0, KeyEvent::META_CAPS_LOCK_ON | KeyEvent::META_SHIFT_ON, KCM_VIRTUAL_KEYBOARD, 0, 0, 0));
    EXPECT_TRUE(mKeyEvent->isCapsLockOn());
    EXPECT_FALSE(mKeyEvent->isNumLockOn());
    EXPECT_FALSE(mKeyEvent->isScrollLockOn());

    retarget(KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN, KeyEvent::KEYCODE_B, 1, KeyEvent::META_NUM_LOCK_ON | KeyEvent::META_SHIFT_ON, KCM_VIRTUAL_KEYBOARD, 0, 0, 0));
    EXPECT_FALSE(mKeyEvent->isCapsLockOn());
    EXPECT_TRUE(mKeyEvent->isNumLockOn());
    EXPECT_FALSE(mKeyEvent->isScrollLockOn());

    retarget(KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN, KeyEvent::KEYCODE_C, 2, KeyEvent::META_SCROLL_LOCK_ON | KeyEvent::META_SHIFT_ON, KCM_VIRTUAL_KEYBOARD, 0, 0, 0));
    EXPECT_FALSE(mKeyEvent->isCapsLockOn());
    EXPECT_FALSE(mKeyEvent->isNumLockOn());
    EXPECT_TRUE(mKeyEvent->isScrollLockOn());
}

// KeyEventTest.java:794 testIsLongPress.
TEST_F(KeyEventCts, IsLongPress) {
    retarget(KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN, KeyEvent::KEYCODE_A,
            1, 0, KCM_VIRTUAL_KEYBOARD, 0, KeyEvent::FLAG_LONG_PRESS,
            InputDevice::SOURCE_TOUCHSCREEN));
    EXPECT_TRUE(mKeyEvent->isLongPress());

    retarget(KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN, KeyEvent::KEYCODE_A,
            1, 0, KCM_VIRTUAL_KEYBOARD, 0, 0, InputDevice::SOURCE_TOUCHSCREEN));
    EXPECT_FALSE(mKeyEvent->isLongPress());
}

// KeyEventTest.java:806 testKeyCodeFromString.
TEST_F(KeyEventCts, KeyCodeFromString) {
    EXPECT_EQ(KeyEvent::KEYCODE_A, KeyEvent::keyCodeFromString("KEYCODE_A"));
    EXPECT_EQ(KeyEvent::KEYCODE_A, KeyEvent::keyCodeFromString("A"));
    EXPECT_EQ(KeyEvent::KEYCODE_A,
            KeyEvent::keyCodeFromString(std::to_string(KeyEvent::KEYCODE_A)));
    EXPECT_EQ(KeyEvent::KEYCODE_UNKNOWN, KeyEvent::keyCodeFromString("keycode_a"));
    EXPECT_EQ(KeyEvent::KEYCODE_UNKNOWN, KeyEvent::keyCodeFromString("a"));
    EXPECT_EQ(0, KeyEvent::keyCodeFromString("0"));
    EXPECT_EQ(1, KeyEvent::keyCodeFromString("1"));
    EXPECT_EQ(KeyEvent::KEYCODE_HOME, KeyEvent::keyCodeFromString("3"));
    EXPECT_EQ(KeyEvent::KEYCODE_POWER,
            KeyEvent::keyCodeFromString(std::to_string(KeyEvent::KEYCODE_POWER)));
    EXPECT_EQ(KeyEvent::KEYCODE_MENU,
            KeyEvent::keyCodeFromString(std::to_string(KeyEvent::KEYCODE_MENU)));
    EXPECT_EQ(KeyEvent::KEYCODE_BACK, KeyEvent::keyCodeFromString("BACK"));
    EXPECT_EQ(KeyEvent::KEYCODE_UNKNOWN, KeyEvent::keyCodeFromString("back"));

    EXPECT_EQ(KeyEvent::KEYCODE_UNKNOWN,
            KeyEvent::keyCodeFromString("KEYCODE_NOT_A_REAL_KEYCODE"));
    EXPECT_EQ(KeyEvent::KEYCODE_UNKNOWN, KeyEvent::keyCodeFromString("NOT_A_REAL_KEYCODE"));
    EXPECT_EQ(KeyEvent::KEYCODE_UNKNOWN, KeyEvent::keyCodeFromString("-1"));
    EXPECT_EQ(KeyEvent::KEYCODE_UNKNOWN, KeyEvent::keyCodeFromString("1001"));
    EXPECT_EQ(KeyEvent::KEYCODE_UNKNOWN, KeyEvent::keyCodeFromString("KEYCODE_123"));
    EXPECT_EQ(KeyEvent::KEYCODE_UNKNOWN, KeyEvent::keyCodeFromString("KEYCODE"));
    EXPECT_EQ(KeyEvent::KEYCODE_UNKNOWN, KeyEvent::keyCodeFromString("KEYCODE_"));
    EXPECT_EQ(KeyEvent::KEYCODE_UNKNOWN, KeyEvent::keyCodeFromString(""));
    EXPECT_EQ(getMaxKeyCode(),
            KeyEvent::keyCodeFromString(std::to_string(getMaxKeyCode())));
    EXPECT_EQ(KeyEvent::KEYCODE_UNKNOWN,
            KeyEvent::keyCodeFromString(std::to_string(getMaxKeyCode() + 1)));
}

// KeyEventTest.java:839 testNativeConverter — the ctsview_jni
// nativeKeyEventTest face builds a native copy field-by-field from the Java
// event and asserts every field survives. With no managed/native split, the
// equivalent conversion is the field-by-field 10-arg obtain() + the getters.
TEST_F(KeyEventCts, NativeConverter) {
    retarget(KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN, KeyEvent::KEYCODE_A,
            1, 0, KCM_VIRTUAL_KEYBOARD, 0, 0, InputDevice::SOURCE_TOUCHSCREEN));

    KeyEvent* nativeEvent = KeyEvent::obtain(mKeyEvent->getDownTime(),
            mKeyEvent->getEventTime(), mKeyEvent->getAction(), mKeyEvent->getKeyCode(),
            mKeyEvent->getRepeatCount(), mKeyEvent->getMetaState(), mKeyEvent->getDeviceId(),
            mKeyEvent->getScanCode(), mKeyEvent->getFlags(), mKeyEvent->getSource());
    ASSERT_NE(mKeyEvent, nativeEvent);
    EXPECT_EQ(mKeyEvent->getDownTime(), nativeEvent->getDownTime());
    EXPECT_EQ(mKeyEvent->getEventTime(), nativeEvent->getEventTime());
    EXPECT_EQ(mKeyEvent->getAction(), nativeEvent->getAction());
    EXPECT_EQ(mKeyEvent->getKeyCode(), nativeEvent->getKeyCode());
    EXPECT_EQ(mKeyEvent->getRepeatCount(), nativeEvent->getRepeatCount());
    EXPECT_EQ(mKeyEvent->getMetaState(), nativeEvent->getMetaState());
    EXPECT_EQ(mKeyEvent->getDeviceId(), nativeEvent->getDeviceId());
    EXPECT_EQ(mKeyEvent->getScanCode(), nativeEvent->getScanCode());
    EXPECT_EQ(mKeyEvent->getFlags(), nativeEvent->getFlags());
    EXPECT_EQ(mKeyEvent->getSource(), nativeEvent->getSource());
    delete nativeEvent;
}

// KeyEventTest.java:846 testNativeToJavaConverter — obtainKeyEventCopyFromNative
// maps to the port's copy face KeyEvent::obtain(const KeyEvent&).
TEST_F(KeyEventCts, NativeToJavaConverter) {
    KeyEvent* javaKeyEvent = KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN,
            KeyEvent::KEYCODE_A, 1, 0, KCM_VIRTUAL_KEYBOARD, 0, 0,
            InputDevice::SOURCE_KEYBOARD);
    KeyEvent* keyEventFromNative = KeyEvent::obtain(*javaKeyEvent);
    ASSERT_NE(nullptr, keyEventFromNative);
    ASSERT_NE(javaKeyEvent, keyEventFromNative);   // assertNotSame
    EXPECT_EQ(javaKeyEvent->getDownTime(), keyEventFromNative->getDownTime());
    EXPECT_EQ(javaKeyEvent->getEventTime(), keyEventFromNative->getEventTime());
    EXPECT_EQ(javaKeyEvent->getAction(), keyEventFromNative->getAction());
    EXPECT_EQ(javaKeyEvent->getKeyCode(), keyEventFromNative->getKeyCode());
    EXPECT_EQ(javaKeyEvent->getRepeatCount(), keyEventFromNative->getRepeatCount());
    EXPECT_EQ(javaKeyEvent->getMetaState(), keyEventFromNative->getMetaState());
    EXPECT_EQ(javaKeyEvent->getDeviceId(), keyEventFromNative->getDeviceId());
    EXPECT_EQ(javaKeyEvent->getScanCode(), keyEventFromNative->getScanCode());
    EXPECT_EQ(javaKeyEvent->getFlags(), keyEventFromNative->getFlags());
    EXPECT_EQ(javaKeyEvent->getSource(), keyEventFromNative->getSource());
    delete keyEventFromNative;
    delete javaKeyEvent;
}

// KeyEventTest.java:867 testNativeToJavaConverterMemoryLeak — DISABLED:
// instrumentation arm.
TEST_F(KeyEventCts, DISABLED_NativeToJavaConverterMemoryLeak) {
    // Evidence: NativeHeapLeakDetector (cts view util) + the ctsview_jni
    // obtainKeyEventCopyFromNative face; the leak loop relies on GC reclaiming
    // ~10k native copies, which has no counterpart here (each obtain() is an
    // owned pool object). The balanced-loop equivalent is exercised by
    // NativeToJavaConverter above.
}

// KeyEventTest.java:878 testJavaToNativeConverterMemoryLeak — DISABLED:
// instrumentation arm.
TEST_F(KeyEventCts, DISABLED_JavaToNativeConverterMemoryLeak) {
    // Evidence: NativeHeapLeakDetector + obtainNativeKeyEventCopyFromJava —
    // same face family as DISABLED_NativeToJavaConverterMemoryLeak.
}
