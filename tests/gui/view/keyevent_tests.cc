#include <gtest/gtest.h>
#include <view/keyevent.h>
#include <view/motionevent.h>
#include <private/keycharactermap.h>
#include <core/inputdevice.h>
#include <core/parcel.h>
#include <core/systemclock.h>
#include <text/method/metakeylistener.h>
#include <fstream>
#include <sstream>
#include <vector>

using namespace cdroid;
class KEYEVENT:public testing::Test{

   public :
   virtual void SetUp(){
   }
   virtual void TearDown(){
   }
};

TEST_F(KEYEVENT,keyCodeToString){
    EXPECT_STREQ(KeyEvent::keyCodeToString(KeyEvent::KEYCODE_UNKNOWN).c_str(),"KEYCODE_UNKNOWN");
    EXPECT_STREQ(KeyEvent::keyCodeToString(KeyEvent::KEYCODE_F1).c_str(),"KEYCODE_F1");
}

TEST_F(KEYEVENT,keyCodeFromString){
    EXPECT_EQ(KeyEvent::keyCodeFromString("KEYCODE_UNKNOWN"),KeyEvent::KEYCODE_UNKNOWN);
    EXPECT_EQ(KeyEvent::keyCodeFromString("KEYCODE_F24"),KeyEvent::KEYCODE_F24);
}

TEST_F(KEYEVENT,metaStateToString){
    EXPECT_STREQ(KeyEvent::metaStateToString(KeyEvent::META_ALT_ON|KeyEvent::META_CAP_LOCKED).c_str(),
            "META_ALT_ON|META_CAP_LOCKED");
    EXPECT_STREQ(KeyEvent::metaStateToString(KeyEvent::META_ALT_LEFT_ON|KeyEvent::META_CTRL_RIGHT_ON).c_str(),
            "META_ALT_LEFT_ON|META_CTRL_RIGHT_ON");
}

const char*const axisName[]={
    "AXIS_X",    "AXIS_Y",    "AXIS_PRESSURE",    "AXIS_SIZE",
    "AXIS_TOUCH_MAJOR",   "AXIS_TOUCH_MINOR",
    "AXIS_TOOL_MAJOR",    "AXIS_TOOL_MINOR",
    "AXIS_ORIENTATION",
    "AXIS_VSCROLL",    "AXIS_HSCROLL",    "AXIS_Z",
    "AXIS_RX",    "AXIS_RY",    "AXIS_RZ",
    "AXIS_HAT_X",    "AXIS_HAT_Y",
    "AXIS_LTRIGGER", "AXIS_RTRIGGER",
    "AXIS_THROTTLE", "AXIS_RUDDER",
    "AXIS_WHEEL",    "AXIS_GAS",
    "AXIS_BRAKE",    "AXIS_DISTANCE",
    "AXIS_TILT",     "AXIS_SCROLL",
    "AXIS_RELATIVE_X",   "AXIS_RELATIVE_Y",
    "AXIS_RESERVED_29",  "AXIS_RESERVED_30",   "AXIS_RESERVED_31",
    "AXIS_GENERIC_1",    "AXIS_GENERIC_2",    "AXIS_GENERIC_3",
    "AXIS_GENERIC_4",    "AXIS_GENERIC_5",    "AXIS_GENERIC_6",
    "AXIS_GENERIC_7",    "AXIS_GENERIC_8",    "AXIS_GENERIC_9",
    "AXIS_GENERIC_10",   "AXIS_GENERIC_11",   "AXIS_GENERIC_12",
    "AXIS_GENERIC_13",   "AXIS_GENERIC_14",   "AXIS_GENERIC_15",
    "AXIS_GENERIC_16",
    "AXIS_GESTURE_X_OFFSET",    "AXIS_GESTURE_Y_OFFSET",
    "AXIS_GESTURE_SCROLL_X_DISTANCE",    "AXIS_GESTURE_SCROLL_Y_DISTANCE",
    "AXIS_GESTURE_PINCH_SCALE_FACTOR",   "AXIS_GESTURE_SWIPE_FINGER_COUNT"
};

TEST_F(KEYEVENT,axisToString){
    for(int i=MotionEvent::AXIS_X;i<=MotionEvent::AXIS_GESTURE_SWIPE_FINGER_COUNT;i++){
       EXPECT_STREQ(MotionEvent::axisToString(i).c_str(),axisName[i]);
    }
}

TEST_F(KEYEVENT,axisFromString){
    for(int i=MotionEvent::AXIS_X;i<=MotionEvent::AXIS_GESTURE_SWIPE_FINGER_COUNT;i++){
        EXPECT_EQ(MotionEvent::axisFromString(axisName[i]),i);
    }
}

// =============================================================================
// AOSP CTS KeyEventTest.java port (android.view.cts.KeyEventTest).
// Source: cts/tests/tests/view/src/android/view/cts/KeyEventTest.java (Apache 2.0)
//
// CDROID mappings (framework has no KeyEvent constructors — obtain() only):
//   new KeyEvent(action, code)                                        -> obtain(down, event, action, code, 0, 0, 0, 0, 0, 0)
//   new KeyEvent(down, event, action, code, repeat[, meta[, dev, scan[, flags]]])  -> the same 10-arg obtain
//   new KeyEvent(orig)                                                -> obtain(orig)
//   new KeyEvent(orig, eventTime, newRepeat)                          -> changeTimeRepeat() helper (android-36 body)
//   KeyEvent.toString()                                               -> operator<<(ostream&, const KeyEvent&) (the toString port)
// Mockito mock(Callback)                                              -> RecordingKeyCallback (helpers as local classes)
//
// Framework gaps recorded below as GTEST_SKIP cases (android-36 signatures in
// the skip messages): getCharacters / getDeadChar / isSystem / isPrintingKey,
// the Parcel faces and the ctsview_jni native-converter faces.
// =============================================================================

namespace {

// android-36 KeyCharacterMap.java: VIRTUAL_KEYBOARD = -1 (device id of the
// virtual keyboard). The CDROID KeyCharacterMap does not export the constant.
constexpr int KCM_VIRTUAL_KEYBOARD = -1;

// Framework gap shims — verbatim android-36 bodies over ported primitives.
// Listed in the final report; replace with KeyEvent:: calls once ported.

// android-36 KeyEvent.java:3036
//   public final boolean isSymPressed() { return (mMetaState & META_SYM_ON) != 0; }
bool isSymPressed(const KeyEvent& event) {
    return (event.getMetaState() & KeyEvent::META_SYM_ON) != 0;
}

// android-36 KeyEvent.java:2774
//   public static int getModifierMetaStateMask() { return META_MODIFIER_MASK; }
int getModifierMetaStateMask() {
    return KeyEvent::META_MODIFIER_MASK;
}

// android-36 KeyEvent.java:1840
//   public static int getMaxKeyCode() { return LAST_KEYCODE; }
int getMaxKeyCode() {
    return KeyEvent::LAST_KEYCODE;
}

// android-36 KeyEvent.java:2503 — pure switch over KEYCODE_* constants.
bool isMediaSessionKey(int keyCode) {
    switch (keyCode) {
    case KeyEvent::KEYCODE_MEDIA_PLAY:
    case KeyEvent::KEYCODE_MEDIA_PAUSE:
    case KeyEvent::KEYCODE_MEDIA_PLAY_PAUSE:
    case KeyEvent::KEYCODE_HEADSETHOOK:
    case KeyEvent::KEYCODE_MEDIA_STOP:
    case KeyEvent::KEYCODE_MEDIA_NEXT:
    case KeyEvent::KEYCODE_MEDIA_PREVIOUS:
    case KeyEvent::KEYCODE_MEDIA_REWIND:
    case KeyEvent::KEYCODE_MEDIA_RECORD:
    case KeyEvent::KEYCODE_MEDIA_FAST_FORWARD:
        return true;
    default:
        return false;
    }
}

// android-36 KeyEvent.java:2370 — new KeyEvent(event, action): field copy with
// the action replaced (all state flows through the public 10-arg obtain).
KeyEvent* changeAction(KeyEvent* event, int action) {
    return KeyEvent::obtain(event->getDownTime(), event->getEventTime(), action,
            event->getKeyCode(), event->getRepeatCount(), event->getMetaState(),
            event->getDeviceId(), event->getScanCode(), event->getFlags(), event->getSource());
}

// android-36 KeyEvent.java:2381 — copy with flags replaced.
KeyEvent* changeFlags(KeyEvent* event, int flags) {
    return KeyEvent::obtain(event->getDownTime(), event->getEventTime(), event->getAction(),
            event->getKeyCode(), event->getRepeatCount(), event->getMetaState(),
            event->getDeviceId(), event->getScanCode(), flags, event->getSource());
}

// android-36 KeyEvent.java:2323 — copy with eventTime / repeat replaced.
KeyEvent* changeTimeRepeat(KeyEvent* event, int64_t eventTime, int newRepeat) {
    return KeyEvent::obtain(event->getDownTime(), eventTime, event->getAction(),
            event->getKeyCode(), newRepeat, event->getMetaState(),
            event->getDeviceId(), event->getScanCode(), event->getFlags(), event->getSource());
}

// Mockito mock(KeyEvent.Callback) replacement: records every invocation (call
// order + arguments + event identity), answering exactly what the CTS stubs do.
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
        return true;  // doReturn(true).when(callback).onKeyDown(anyInt(), any(KeyEvent.class))
    }

    bool onKeyLongPress(int keyCode, KeyEvent& event) override {
        calls.push_back({"onKeyLongPress", keyCode, 0, &event});
        return false;
    }

    bool onKeyUp(int keyCode, KeyEvent& event) override {
        calls.push_back({"onKeyUp", keyCode, 0, &event});
        return true;  // doReturn(true).when(callback).onKeyUp(anyInt(), any(KeyEvent.class))
    }

    bool onKeyMultiple(int keyCode, int count, KeyEvent& event) override {
        calls.push_back({"onKeyMultiple", keyCode, count, &event});
        return (count < 1) ? false : true;  // doAnswer in the CTS mock
    }
};

}  // namespace

// android-36 KeyEventTest.parcelUnparcel: a real Parcel round trip through the
// port's writeToParcel/CREATOR pair (position rewound before the read).
std::unique_ptr<KeyEvent> parcelUnparcel(KeyEvent& event) {
    Parcel parcel;
    event.writeToParcel(parcel, 0);
    parcel.setDataPosition(0);
    return std::unique_ptr<KeyEvent>(KeyEvent::createFromParcel(parcel));
}

class KeyEventCtsTest : public testing::Test {
protected:
    KeyEvent* mKeyEvent = nullptr;
    int64_t mDownTime = 0;
    int64_t mEventTime = 0;

    void SetUp() override {
        mKeyEvent = KeyEvent::obtain(SystemClock::uptimeMillis(), SystemClock::uptimeMillis(),
                KeyEvent::ACTION_DOWN, KeyEvent::KEYCODE_0, 0, 0, 0, 0, 0, 0);
        mDownTime = SystemClock::uptimeMillis();
        mEventTime = SystemClock::uptimeMillis();
    }
};

TEST_F(KeyEventCtsTest, Constructor) {
    KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN, KeyEvent::KEYCODE_0, 0, 0, 0, 0, 0, 0);

    KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN, KeyEvent::KEYCODE_0, 5, 0, 0, 0, 0, 0);

    KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN, KeyEvent::KEYCODE_0, 5,
            KeyEvent::META_SHIFT_ON, 0, 0, 0, 0);

    KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN, KeyEvent::KEYCODE_0, 5,
            KeyEvent::META_SHIFT_ON, 1, 1, 0, 0);

    KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN, KeyEvent::KEYCODE_0, 5,
            KeyEvent::META_SHIFT_ON, 1, 1, KeyEvent::FLAG_SOFT_KEYBOARD, 0);

    KeyEvent* keyEvent = KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN,
            KeyEvent::KEYCODE_0, 0, 0, 0, 0, 0, 0);
    KeyEvent::obtain(*keyEvent);
    // new KeyEvent(keyEvent, mEventTime, 1): android-36 body == changeTimeRepeat rewrite.
    changeTimeRepeat(keyEvent, mEventTime, 1);

    // new KeyEvent(mDownTime, "test", 0, KeyEvent.FLAG_SOFT_KEYBOARD): NOT PORTED —
    // framework gap, see GetCharacters below (no characters surface on CDROID KeyEvent).
}

TEST_F(KeyEventCtsTest, GetCharacters) {
    /* android-36 KeyEventTest.java:3958 testGetCharacters: the ACTION_MULTIPLE ctor
     * carries a character sequence, the payload survives the parcel round trip,
     * and a plain key event carries none. */
    const std::string characters = "android_test";
    KeyEvent* event = KeyEvent::obtain(mDownTime, characters, 0, KeyEvent::FLAG_SOFT_KEYBOARD);
    EXPECT_EQ(KeyEvent::ACTION_MULTIPLE, event->getAction());
    EXPECT_EQ(KeyEvent::KEYCODE_UNKNOWN, event->getKeyCode());
    EXPECT_EQ(characters, event->getCharacters());

    std::unique_ptr<KeyEvent> roundTrip = parcelUnparcel(*event);
    EXPECT_EQ(event->getCharacters(), roundTrip->getCharacters());

    KeyEvent* plain = KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN,
            KeyEvent::KEYCODE_0, 0, 0, 0, 0, 0, 0);
    EXPECT_TRUE(plain->getCharacters().empty());
}

TEST_F(KeyEventCtsTest, GetMaxKeyCode) {
    EXPECT_TRUE(getMaxKeyCode() > 0);
}

TEST_F(KeyEventCtsTest, MetaKeyStates) {
    mKeyEvent = KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN,
            KeyEvent::KEYCODE_0, 5, KeyEvent::META_ALT_ON, 0, 0, 0, 0);
    EXPECT_TRUE(mKeyEvent->isAltPressed());
    EXPECT_FALSE(mKeyEvent->isCtrlPressed());
    EXPECT_FALSE(mKeyEvent->isFunctionPressed());
    EXPECT_FALSE(mKeyEvent->isMetaPressed());
    EXPECT_FALSE(mKeyEvent->isShiftPressed());
    EXPECT_FALSE(isSymPressed(*mKeyEvent));

    mKeyEvent = KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN,
            KeyEvent::KEYCODE_1, 4, KeyEvent::META_CTRL_ON, 0, 0, 0, 0);
    EXPECT_FALSE(mKeyEvent->isAltPressed());
    EXPECT_TRUE(mKeyEvent->isCtrlPressed());
    EXPECT_FALSE(mKeyEvent->isFunctionPressed());
    EXPECT_FALSE(mKeyEvent->isMetaPressed());
    EXPECT_FALSE(mKeyEvent->isShiftPressed());
    EXPECT_FALSE(isSymPressed(*mKeyEvent));

    mKeyEvent = KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN,
            KeyEvent::KEYCODE_2, 3, KeyEvent::META_FUNCTION_ON, 0, 0, 0, 0);
    EXPECT_FALSE(mKeyEvent->isAltPressed());
    EXPECT_FALSE(mKeyEvent->isCtrlPressed());
    EXPECT_TRUE(mKeyEvent->isFunctionPressed());
    EXPECT_FALSE(mKeyEvent->isMetaPressed());
    EXPECT_FALSE(mKeyEvent->isShiftPressed());
    EXPECT_FALSE(isSymPressed(*mKeyEvent));

    mKeyEvent = KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN,
            KeyEvent::KEYCODE_3, 2, KeyEvent::META_META_ON, 0, 0, 0, 0);
    EXPECT_FALSE(mKeyEvent->isAltPressed());
    EXPECT_FALSE(mKeyEvent->isCtrlPressed());
    EXPECT_FALSE(mKeyEvent->isFunctionPressed());
    EXPECT_TRUE(mKeyEvent->isMetaPressed());
    EXPECT_FALSE(mKeyEvent->isShiftPressed());
    EXPECT_FALSE(isSymPressed(*mKeyEvent));

    mKeyEvent = KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN,
            KeyEvent::KEYCODE_4, 1, KeyEvent::META_SHIFT_ON, 0, 0, 0, 0);
    EXPECT_FALSE(mKeyEvent->isAltPressed());
    EXPECT_FALSE(mKeyEvent->isCtrlPressed());
    EXPECT_FALSE(mKeyEvent->isFunctionPressed());
    EXPECT_FALSE(mKeyEvent->isMetaPressed());
    EXPECT_TRUE(mKeyEvent->isShiftPressed());
    EXPECT_FALSE(isSymPressed(*mKeyEvent));

    mKeyEvent = KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN,
            KeyEvent::KEYCODE_5, 0, KeyEvent::META_SYM_ON, 0, 0, 0, 0);
    EXPECT_FALSE(mKeyEvent->isAltPressed());
    EXPECT_FALSE(mKeyEvent->isCtrlPressed());
    EXPECT_FALSE(mKeyEvent->isFunctionPressed());
    EXPECT_FALSE(mKeyEvent->isMetaPressed());
    EXPECT_FALSE(mKeyEvent->isShiftPressed());
    EXPECT_TRUE(isSymPressed(*mKeyEvent));
}

TEST_F(KeyEventCtsTest, GetDeadChar) {
    /* android-36 KeyEventTest.java:191-194: decimal 232 is &egrave;. */
    EXPECT_EQ(232, KeyEvent::getDeadChar('`', 'e'));
}

TEST_F(KeyEventCtsTest, GetKeyData) {
    mKeyEvent = KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN,
            KeyEvent::KEYCODE_Z, 0, 0, 0, 0, 0, 0);
    KeyEvent::KeyData keyData;
    EXPECT_TRUE(mKeyEvent->getKeyData(keyData));

    EXPECT_EQ(u'Z', keyData.displayLabel);
    EXPECT_EQ(0, (int) keyData.number);
    EXPECT_EQ(u'z', keyData.meta[0]);
    EXPECT_EQ(u'Z', keyData.meta[1]);
    EXPECT_EQ(0, (int) keyData.meta[3]);
}

TEST_F(KeyEventCtsTest, Dispatch) {
    RecordingKeyCallback callback;

    mKeyEvent = KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN,
            KeyEvent::KEYCODE_0, 0, 0, 0, 0, 0, 0);
    EXPECT_TRUE(callback.calls.empty());  // verify(callback, never()).onKeyDown(...)
    EXPECT_TRUE(mKeyEvent->dispatch(&callback, nullptr, nullptr));
    ASSERT_EQ(1u, callback.calls.size());
    EXPECT_STREQ("onKeyDown", callback.calls[0].method);
    EXPECT_EQ(KeyEvent::KEYCODE_0, callback.calls[0].keyCode);
    EXPECT_EQ(mKeyEvent, callback.calls[0].event);

    mKeyEvent = KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_UP,
            KeyEvent::KEYCODE_0, 0, 0, 0, 0, 0, 0);
    EXPECT_TRUE(mKeyEvent->dispatch(&callback, nullptr, nullptr));
    ASSERT_EQ(2u, callback.calls.size());
    EXPECT_STREQ("onKeyUp", callback.calls[1].method);
    EXPECT_EQ(KeyEvent::KEYCODE_0, callback.calls[1].keyCode);
    EXPECT_EQ(mKeyEvent, callback.calls[1].event);

    int count = 2;
    mKeyEvent = KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_MULTIPLE,
            KeyEvent::KEYCODE_0, count, 0, 0, 0, 0, 0);
    EXPECT_TRUE(mKeyEvent->dispatch(&callback, nullptr, nullptr));
    ASSERT_EQ(3u, callback.calls.size());
    EXPECT_STREQ("onKeyMultiple", callback.calls[2].method);
    EXPECT_EQ(KeyEvent::KEYCODE_0, callback.calls[2].keyCode);
    EXPECT_EQ(count, callback.calls[2].count);
    EXPECT_EQ(mKeyEvent, callback.calls[2].event);

    count = 0;
    mKeyEvent = KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_MULTIPLE,
            KeyEvent::KEYCODE_0, count, 0, 0, 0, 0, 0);
    EXPECT_TRUE(mKeyEvent->dispatch(&callback, nullptr, nullptr));
    // count == 0: onKeyMultiple returned false, so the dispatch fell through to
    // onKeyDown + onKeyUp on the same (brand new) event instance.
    ASSERT_EQ(6u, callback.calls.size());  // verifyNoMoreInteractions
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

TEST_F(KeyEventCtsTest, GetMetaState) {
    int metaState = KeyEvent::META_ALT_ON;
    mKeyEvent = KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_MULTIPLE,
            KeyEvent::KEYCODE_1, 1, metaState, 0, 0, 0, 0);
    EXPECT_EQ(metaState, mKeyEvent->getMetaState());
}

TEST_F(KeyEventCtsTest, GetEventTime) {
    mKeyEvent = KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN,
            KeyEvent::KEYCODE_0, 5, 0, 0, 0, 0, 0);
    EXPECT_EQ(mEventTime, mKeyEvent->getEventTime());
}

TEST_F(KeyEventCtsTest, GetDownTime) {
    mKeyEvent = KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN,
            KeyEvent::KEYCODE_0, 5, 0, 0, 0, 0, 0);
    EXPECT_EQ(mDownTime, mKeyEvent->getDownTime());
}

TEST_F(KeyEventCtsTest, GetUnicodeChar1) {
    // 48 is Unicode character of '0'
    EXPECT_EQ(48, mKeyEvent->getUnicodeChar());

    mKeyEvent = KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN,
            KeyEvent::KEYCODE_9, 5, 0, 0, 0, 0, 0);
    // 57 is Unicode character of '9'
    EXPECT_EQ(57, mKeyEvent->getUnicodeChar());

    mKeyEvent = KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN,
            KeyEvent::KEYCODE_ALT_LEFT, 5, KeyEvent::META_SHIFT_ON, 0, 0, 0, 0);
    // 'ALT' key is not a type Unicode character.
    EXPECT_EQ(0, mKeyEvent->getUnicodeChar());
}

TEST_F(KeyEventCtsTest, GetUnicodeChar2) {
    // 48 is Unicode character of '0'
    EXPECT_EQ(48, mKeyEvent->getUnicodeChar(MetaKeyKeyListener::META_CAP_LOCKED));
    mKeyEvent = KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN,
            KeyEvent::KEYCODE_9, 5, 0, 0, 0, 0, 0);

    // 57 is Unicode character of '9'
    EXPECT_EQ(57, mKeyEvent->getUnicodeChar(0));

    mKeyEvent = KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN,
            KeyEvent::KEYCODE_ALT_LEFT, 5, KeyEvent::META_SHIFT_ON, 0, 0, 0, 0);
    // 'ALT' key is not a type Unicode character.
    EXPECT_EQ(0, mKeyEvent->getUnicodeChar(0));
}

TEST_F(KeyEventCtsTest, GetNumber) {
    // 48 is associated with key '0'
    EXPECT_EQ(48, (int) mKeyEvent->getNumber());

    mKeyEvent = KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN,
            KeyEvent::KEYCODE_3, 0, 0, 0, 0, 0, 0);
    // 51 is associated with key '3'
    EXPECT_EQ(51, (int) mKeyEvent->getNumber());
}

TEST_F(KeyEventCtsTest, GetDeviceId) {
    int deviceId = 1;
    mKeyEvent = KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN,
            KeyEvent::KEYCODE_0, 5, KeyEvent::META_SHIFT_ON, deviceId, 1, 0, 0);
    EXPECT_EQ(deviceId, mKeyEvent->getDeviceId());
}

TEST_F(KeyEventCtsTest, ToString) {
    // make sure it does not throw any exception (toString == operator<< port).
    std::ostringstream out;
    out << *mKeyEvent;
}

TEST_F(KeyEventCtsTest, GetModifierMetaStateMask) {
    int mask = getModifierMetaStateMask();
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

TEST_F(KeyEventCtsTest, IsModifierKey) {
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

static const int UNDEFINED_META_STATE = 0x80000000;

TEST_F(KeyEventCtsTest, NormalizeMetaState) {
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

TEST_F(KeyEventCtsTest, MetaStateHasNoModifiers) {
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

TEST_F(KeyEventCtsTest, MetaStateHasModifiers) {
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

    // The CTS expects IllegalArgumentException for each invalid modifier; the
    // CDROID port logs the error instead of throwing, and returns false for
    // every entry (metaState 0 never equals a non-zero invalid mask).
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

TEST_F(KeyEventCtsTest, HasNoModifiers) {
    mKeyEvent = KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN,
            KeyEvent::KEYCODE_A, 0, KeyEvent::META_CAPS_LOCK_ON, 0, 0, 0, 0);
    EXPECT_TRUE(mKeyEvent->hasNoModifiers());

    mKeyEvent = KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN,
            KeyEvent::KEYCODE_A, 0, KeyEvent::META_CAPS_LOCK_ON | KeyEvent::META_SHIFT_ON, 0, 0, 0, 0);
    EXPECT_FALSE(mKeyEvent->hasNoModifiers());
}

TEST_F(KeyEventCtsTest, HasModifiers) {
    mKeyEvent = KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN,
            KeyEvent::KEYCODE_A, 0, KeyEvent::META_CAPS_LOCK_ON, 0, 0, 0, 0);
    EXPECT_TRUE(mKeyEvent->hasModifiers(0));

    mKeyEvent = KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN,
            KeyEvent::KEYCODE_A, 0, KeyEvent::META_CAPS_LOCK_ON | KeyEvent::META_SHIFT_ON, 0, 0, 0, 0);
    EXPECT_TRUE(mKeyEvent->hasModifiers(KeyEvent::META_SHIFT_ON));

    mKeyEvent = KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN,
            KeyEvent::KEYCODE_A, 0,
            KeyEvent::META_CAPS_LOCK_ON | KeyEvent::META_SHIFT_ON | KeyEvent::META_SHIFT_RIGHT_ON,
            0, 0, 0, 0);
    EXPECT_FALSE(mKeyEvent->hasModifiers(KeyEvent::META_SHIFT_LEFT_ON));
}

TEST_F(KeyEventCtsTest, GetDisplayLabel) {
    EXPECT_TRUE(mKeyEvent->getDisplayLabel() > 0);
}

TEST_F(KeyEventCtsTest, IsSystem) {
    // CTS KeyEventTest.java:543-555 — isSystem() landed with the native
    // isSystemKey switch (17f83ad46). new KeyEvent(action, code) -> obtain().
    for (int code : {KeyEvent::KEYCODE_MENU, KeyEvent::KEYCODE_SOFT_RIGHT,
                     KeyEvent::KEYCODE_HOME, KeyEvent::KEYCODE_BACK}) {
        KeyEvent* system = KeyEvent::obtain(mDownTime, mEventTime,
                KeyEvent::ACTION_DOWN, code, 0, 0, 0, 0, 0, 0);
        EXPECT_TRUE(system->isSystem());
    }
    KeyEvent* nonSystem = KeyEvent::obtain(mDownTime, mEventTime,
            KeyEvent::ACTION_DOWN, KeyEvent::KEYCODE_0, 0, 0, 0, 0, 0, 0);
    EXPECT_FALSE(nonSystem->isSystem());
}

TEST_F(KeyEventCtsTest, IsPrintingKey) {
    /* android-36 KeyEventTest.java:592-610: the Character category constants land
     * on key codes 12..16 (KEYCODE_5..9) plus KEYCODE_0, all printing keys; the
     * classifier is the device map's isPrintingKey. */
    const int codes[] = {12, 13, 14, 15, 16, KeyEvent::KEYCODE_0};
    for (int code : codes) {
        mKeyEvent = KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN,
                code, 0, 0, 0, 0, 0, 0);
        EXPECT_TRUE(mKeyEvent->isPrintingKey()) << "keyCode=" << code;
    }
}

TEST_F(KeyEventCtsTest, IsMediaSessionKey) {
    EXPECT_TRUE(isMediaSessionKey(KeyEvent::KEYCODE_MEDIA_PLAY));
    EXPECT_TRUE(isMediaSessionKey(KeyEvent::KEYCODE_MEDIA_PAUSE));
    EXPECT_TRUE(isMediaSessionKey(KeyEvent::KEYCODE_MEDIA_PLAY_PAUSE));
    EXPECT_TRUE(isMediaSessionKey(KeyEvent::KEYCODE_HEADSETHOOK));
    EXPECT_TRUE(isMediaSessionKey(KeyEvent::KEYCODE_MEDIA_STOP));
    EXPECT_TRUE(isMediaSessionKey(KeyEvent::KEYCODE_MEDIA_NEXT));
    EXPECT_TRUE(isMediaSessionKey(KeyEvent::KEYCODE_MEDIA_PREVIOUS));
    EXPECT_TRUE(isMediaSessionKey(KeyEvent::KEYCODE_MEDIA_REWIND));
    EXPECT_TRUE(isMediaSessionKey(KeyEvent::KEYCODE_MEDIA_RECORD));
    EXPECT_TRUE(isMediaSessionKey(KeyEvent::KEYCODE_MEDIA_FAST_FORWARD));

    EXPECT_FALSE(isMediaSessionKey(KeyEvent::KEYCODE_0));
}

TEST_F(KeyEventCtsTest, GetMatch) {
    // Our default key event is down + 0, so we expect getMatch to return our '0' character
    const char16_t chars012[3] = {u'0', u'1', u'2'};
    EXPECT_EQ(u'0', mKeyEvent->getMatch(chars012, 3, 0));

    // Our default key event is down + 0, so we expect getMatch to return the default 0
    const char16_t charsABC[3] = {u'A', u'B', u'C'};
    EXPECT_EQ(u'\0', mKeyEvent->getMatch(charsABC, 3, 0));

    mKeyEvent = KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN,
            KeyEvent::KEYCODE_S, 0, 0, 0, 0, 0, 0);
    const char16_t chars2S[2] = {u'2', u'S'};
    EXPECT_EQ(u'S', mKeyEvent->getMatch(chars2S, 2, 0));
}

TEST_F(KeyEventCtsTest, GetMatchWithMeta) {
    mKeyEvent = KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN,
            KeyEvent::KEYCODE_A, 0, 0, 0, 0, 0, 0);
    // With no meta state, we're expecting our key event to match the lowercase 'a' since
    // it's the first good match in the passed array
    const char16_t charsAa[2] = {u'a', u'A'};
    EXPECT_EQ(u'a', mKeyEvent->getMatch(charsAa, 2, 0));
    // With SHIFT_ON meta state, we're expecting the same key event to match the uppercase
    // 'a' since it is a better match now
    EXPECT_EQ(u'A', mKeyEvent->getMatch(charsAa, 2, KeyEvent::META_SHIFT_ON));
}

TEST_F(KeyEventCtsTest, GetAction) {
    EXPECT_EQ(KeyEvent::ACTION_DOWN, mKeyEvent->getAction());
}

TEST_F(KeyEventCtsTest, GetRepeatCount) {
    int repeatCount = 1;
    mKeyEvent = KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_MULTIPLE,
            KeyEvent::KEYCODE_0, repeatCount, 0, 0, 0, 0, 0);
    EXPECT_EQ(repeatCount, mKeyEvent->getRepeatCount());
}

TEST_F(KeyEventCtsTest, WriteToParcel) {
    /* android-36 KeyEventTest.java:29791 testWriteToParcel: every field survives
     * the round trip. */
    std::unique_ptr<KeyEvent> keyEvent = parcelUnparcel(*mKeyEvent);

    EXPECT_EQ(mKeyEvent->getAction(), keyEvent->getAction());
    EXPECT_EQ(mKeyEvent->getKeyCode(), keyEvent->getKeyCode());
    EXPECT_EQ(mKeyEvent->getRepeatCount(), keyEvent->getRepeatCount());
    EXPECT_EQ(mKeyEvent->getMetaState(), keyEvent->getMetaState());
    EXPECT_EQ(mKeyEvent->getDeviceId(), keyEvent->getDeviceId());
    EXPECT_EQ(mKeyEvent->getScanCode(), keyEvent->getScanCode());
    EXPECT_EQ(mKeyEvent->getFlags(), keyEvent->getFlags());
    EXPECT_EQ(mKeyEvent->getDownTime(), keyEvent->getDownTime());
    EXPECT_EQ(mKeyEvent->getEventTime(), keyEvent->getEventTime());
    EXPECT_EQ(mKeyEvent->getCharacters(), keyEvent->getCharacters());
}

TEST_F(KeyEventCtsTest, DescribeContents) {
    /* android-36 KeyEventTest.java:30614 testDescribeContents: the call must not
     * throw; the value is the no-special-objects zero. */
    EXPECT_EQ(0, mKeyEvent->describeContents());
}

TEST_F(KeyEventCtsTest, GetKeyCode) {
    EXPECT_EQ(KeyEvent::KEYCODE_0, mKeyEvent->getKeyCode());
}

TEST_F(KeyEventCtsTest, GetFlags) {
    mKeyEvent = KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN,
            KeyEvent::KEYCODE_0, 5, KeyEvent::META_SHIFT_ON, 1, 1, KeyEvent::FLAG_WOKE_HERE, 0);
    EXPECT_EQ(KeyEvent::FLAG_WOKE_HERE, mKeyEvent->getFlags());

    mKeyEvent = KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN,
            KeyEvent::KEYCODE_0, 5, KeyEvent::META_SHIFT_ON, 1, 1, KeyEvent::FLAG_SOFT_KEYBOARD, 0);
    EXPECT_EQ(KeyEvent::FLAG_SOFT_KEYBOARD, mKeyEvent->getFlags());
}

TEST_F(KeyEventCtsTest, GetScanCode) {
    int scanCode = 1;
    mKeyEvent = KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN,
            KeyEvent::KEYCODE_0, 5, KeyEvent::META_SHIFT_ON, 1, scanCode, 0, 0);
    EXPECT_EQ(scanCode, mKeyEvent->getScanCode());
}

TEST_F(KeyEventCtsTest, ChangeAction) {
    mKeyEvent = KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN,
            KeyEvent::KEYCODE_0, 5, KeyEvent::META_SHIFT_ON, 1, 1, KeyEvent::FLAG_WOKE_HERE, 0);

    KeyEvent* newEvent = changeAction(mKeyEvent, KeyEvent::ACTION_UP);
    EXPECT_EQ(KeyEvent::ACTION_UP, newEvent->getAction());
    EXPECT_EQ(mKeyEvent->getFlags(), newEvent->getFlags());
    EXPECT_EQ(mKeyEvent->getDeviceId(), newEvent->getDeviceId());
    EXPECT_EQ(mKeyEvent->getDownTime(), newEvent->getDownTime());
    EXPECT_EQ(mKeyEvent->getEventTime(), newEvent->getEventTime());
    EXPECT_EQ(mKeyEvent->getKeyCode(), newEvent->getKeyCode());
    EXPECT_EQ(mKeyEvent->getRepeatCount(), newEvent->getRepeatCount());
    // getCharacters() equality check omitted: no characters surface (see GetCharacters).
}

TEST_F(KeyEventCtsTest, ChangeFlags) {
    mKeyEvent = KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN,
            KeyEvent::KEYCODE_0, 5, KeyEvent::META_SHIFT_ON, 1, 1, KeyEvent::FLAG_WOKE_HERE, 0);

    KeyEvent* newEvent = changeFlags(mKeyEvent, KeyEvent::FLAG_FROM_SYSTEM);
    EXPECT_EQ(KeyEvent::FLAG_FROM_SYSTEM, newEvent->getFlags());
    EXPECT_EQ(mKeyEvent->getAction(), newEvent->getAction());
    EXPECT_EQ(mKeyEvent->getDeviceId(), newEvent->getDeviceId());
    EXPECT_EQ(mKeyEvent->getDownTime(), newEvent->getDownTime());
    EXPECT_EQ(mKeyEvent->getEventTime(), newEvent->getEventTime());
    EXPECT_EQ(mKeyEvent->getKeyCode(), newEvent->getKeyCode());
    EXPECT_EQ(mKeyEvent->getRepeatCount(), newEvent->getRepeatCount());
    // getCharacters() equality check omitted: no characters surface (see GetCharacters).
}

TEST_F(KeyEventCtsTest, ChangeTimeRepeat) {
    mKeyEvent = KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN,
            KeyEvent::KEYCODE_0, 5, KeyEvent::META_SHIFT_ON, 1, 1, KeyEvent::FLAG_WOKE_HERE, 0);

    int64_t newEventTime = SystemClock::uptimeMillis();
    int newRepeat = mKeyEvent->getRepeatCount() + 1;
    KeyEvent* newEvent = changeTimeRepeat(mKeyEvent, newEventTime, newRepeat);
    EXPECT_EQ(newEventTime, (int64_t) newEvent->getEventTime());
    EXPECT_EQ(newRepeat, newEvent->getRepeatCount());
    EXPECT_EQ(mKeyEvent->getFlags(), newEvent->getFlags());
    EXPECT_EQ(mKeyEvent->getAction(), newEvent->getAction());
    EXPECT_EQ(mKeyEvent->getDeviceId(), newEvent->getDeviceId());
    EXPECT_EQ(mKeyEvent->getDownTime(), newEvent->getDownTime());
    EXPECT_EQ(mKeyEvent->getKeyCode(), newEvent->getKeyCode());
    // getCharacters() equality check omitted: no characters surface (see GetCharacters).
}

TEST_F(KeyEventCtsTest, AccessSource) {
    mKeyEvent->setSource(InputDevice::SOURCE_KEYBOARD);
    EXPECT_EQ(InputDevice::SOURCE_KEYBOARD, mKeyEvent->getSource());

    mKeyEvent->setSource(InputDevice::SOURCE_HDMI);
    EXPECT_EQ(InputDevice::SOURCE_HDMI, mKeyEvent->getSource());
}

TEST_F(KeyEventCtsTest, MetaOn) {
    mKeyEvent = KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN,
            KeyEvent::KEYCODE_A, 0, KeyEvent::META_CAPS_LOCK_ON | KeyEvent::META_SHIFT_ON, 0, 0, 0, 0);
    EXPECT_TRUE(mKeyEvent->isCapsLockOn());
    EXPECT_FALSE(mKeyEvent->isNumLockOn());
    EXPECT_FALSE(mKeyEvent->isScrollLockOn());

    mKeyEvent = KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN,
            KeyEvent::KEYCODE_B, 1, KeyEvent::META_NUM_LOCK_ON | KeyEvent::META_SHIFT_ON, 0, 0, 0, 0);
    EXPECT_FALSE(mKeyEvent->isCapsLockOn());
    EXPECT_TRUE(mKeyEvent->isNumLockOn());
    EXPECT_FALSE(mKeyEvent->isScrollLockOn());

    mKeyEvent = KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN,
            KeyEvent::KEYCODE_C, 2, KeyEvent::META_SCROLL_LOCK_ON | KeyEvent::META_SHIFT_ON, 0, 0, 0, 0);
    EXPECT_FALSE(mKeyEvent->isCapsLockOn());
    EXPECT_FALSE(mKeyEvent->isNumLockOn());
    EXPECT_TRUE(mKeyEvent->isScrollLockOn());
}

TEST_F(KeyEventCtsTest, IsLongPress) {
    mKeyEvent = KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN, KeyEvent::KEYCODE_A,
            1, 0, KCM_VIRTUAL_KEYBOARD, 0, KeyEvent::FLAG_LONG_PRESS, InputDevice::SOURCE_TOUCHSCREEN);
    EXPECT_TRUE(mKeyEvent->isLongPress());

    mKeyEvent = KeyEvent::obtain(mDownTime, mEventTime, KeyEvent::ACTION_DOWN, KeyEvent::KEYCODE_A,
            1, 0, KCM_VIRTUAL_KEYBOARD, 0, 0, InputDevice::SOURCE_TOUCHSCREEN);
    EXPECT_FALSE(mKeyEvent->isLongPress());
}

TEST_F(KeyEventCtsTest, KeyCodeFromString) {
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

TEST_F(KeyEventCtsTest, NativeConverter) {
    GTEST_SKIP() << "ctsview_jni native-converter face: not ported. android-36 KeyEvent.java: "
                    "private static native void nativeKeyEventTest(KeyEvent event).";
}

TEST_F(KeyEventCtsTest, NativeToJavaConverter) {
    GTEST_SKIP() << "ctsview_jni native-converter face: not ported. android-36 KeyEvent.java: "
                    "private static native KeyEvent obtainKeyEventCopyFromNative(KeyEvent event).";
}

TEST_F(KeyEventCtsTest, NativeToJavaConverterMemoryLeak) {
    GTEST_SKIP() << "ctsview_jni native-converter + NativeHeapLeakDetector face: not ported.";
}

TEST_F(KeyEventCtsTest, JavaToNativeConverterMemoryLeak) {
    GTEST_SKIP() << "ctsview_jni native-converter + NativeHeapLeakDetector face: not ported.";
}


