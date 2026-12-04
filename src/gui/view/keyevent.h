/*********************************************************************************
 * Copyright (C) [2019] [houzh@msn.com]
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
 *********************************************************************************/
#ifndef __KEY_EVENT_H__
#define __KEY_EVENT_H__
#include <core/cdroidefs.h>
#include <view/keycodes.h>
#include <view/inputevent.h>
#include <core/sparsearray.h>
#include <string>
namespace cdroid{

class KeyCharacterMap;
class Parcel;

class CDROID_PUBLIC_API KeyEvent:public InputEvent{
private:
    int32_t mFlags;
    int32_t mKeyCode;
    int32_t mScanCode;
    int32_t mMetaState;
    int32_t mRepeatCount;
    nsecs_t mDownTime;//SystemClock#uptimeMillis
    /* android-36 KeyEvent.mCharacters: the ACTION_MULTIPLE payload (empty
     * where Java carries null). */
    std::string mCharacters;
    static int metaStateFilterDirectionalModifiers(int metaState,int modifiers, int basic, int left, int right);
    static KeyEvent*obtain();
public:
    enum{
        ACTION_DOWN = 0,
        ACTION_UP = 1,
        ACTION_MULTIPLE = 2
    };
    enum{
        STATE_UNKNOWN = -1,
        STATE_UP = 0,
        STATE_DOWN = 1,
        STATE_VIRTUAL = 2
    };
    enum{
        META_SHIFT_ON      =0x01,
        META_SHIFT_LEFT_ON =0x40,
        META_SHIFT_RIGHT_ON=0x80,
        META_SHIFT_MASK    = META_SHIFT_ON | META_SHIFT_LEFT_ON | META_SHIFT_RIGHT_ON,

        META_ALT_ON      =0x02,
        META_ALT_LEFT_ON =0x10,
        META_ALT_RIGHT_ON=0x20,
        META_ALT_MASK    = META_ALT_ON | META_ALT_LEFT_ON | META_ALT_RIGHT_ON,

        META_SYM_ON      = 0x4,
        META_FUNCTION_ON =0x08,
        META_CAP_LOCKED = 0x100,
        META_ALT_LOCKED = 0x200,
        META_SYM_LOCKED = 0x400,
        META_SELECTING  = 0x800,

        META_CTRL_ON      =0x1000,
        META_CTRL_LEFT_ON =0x2000,
        META_CTRL_RIGHT_ON=0x4000,
        META_CTRL_MASK   =META_CTRL_ON | META_CTRL_LEFT_ON | META_CTRL_RIGHT_ON,

        META_META_ON      = 0x10000,
        META_META_LEFT_ON =0x20000,
        META_META_RIGHT_ON=0x40000,
        META_META_MASK    = META_META_ON | META_META_LEFT_ON | META_META_RIGHT_ON,

        META_CAPS_LOCK_ON = 0x100000,
        META_NUM_LOCK_ON  = 0x200000,
        META_SCROLL_LOCK_ON = 0x400000,
        META_LOCK_MASK =   META_CAPS_LOCK_ON | META_NUM_LOCK_ON | META_SCROLL_LOCK_ON,

        META_SYNTHETIC_MASK = META_CAP_LOCKED | META_ALT_LOCKED | META_SYM_LOCKED | META_SELECTING,
        META_INVALID_MODIFIER_MASK = META_LOCK_MASK | META_SYNTHETIC_MASK,

        META_MODIFIER_MASK =  META_SHIFT_ON | META_SHIFT_LEFT_ON | META_SHIFT_RIGHT_ON
             | META_ALT_ON | META_ALT_LEFT_ON | META_ALT_RIGHT_ON | META_CTRL_ON
             | META_CTRL_LEFT_ON | META_CTRL_RIGHT_ON | META_META_ON | META_META_LEFT_ON
             | META_META_RIGHT_ON | META_SYM_ON | META_FUNCTION_ON,
        META_ALL_MASK = META_MODIFIER_MASK | META_LOCK_MASK,
    };
    enum{
        FLAG_WOKE_HERE       = 0x1,
        FLAG_SOFT_KEYBOARD   = 0x2,
        FLAG_KEEP_TOUCH_MODE = 0x4,
        FLAG_FROM_SYSTEM     = 0x8,
        FLAG_EDITOR_ACTION   = 0x10,
        FLAG_CANCELED        = 0x20,
        FLAG_VIRTUAL_HARD_KEY= 0x40,
        FLAG_LONG_PRESS      = 0x80,
        FLAG_CANCELED_LONG_PRESS = 0x100,
        FLAG_TRACKING       = 0x200,
        FLAG_FALLBACK       = 0x400,
        FLAG_PREDISPATCH    = 0x20000000,
        FLAG_START_TRACKING = 0x40000000,
        FLAG_TAINTED        = 0x80000000,
    };
    class Callback{
    public:
        virtual bool onKeyDown(int keyCode, KeyEvent& event)=0;
        virtual bool onKeyLongPress(int keyCode, KeyEvent& event)=0;
        virtual bool onKeyUp(int keyCode, KeyEvent& event)=0;
        virtual bool onKeyMultiple(int keyCode, int count, KeyEvent& event)=0;
    };
    class DispatcherState{
    protected:
        int mDownKeyCode;
        void* mDownTarget;
        SparseIntArray  mActiveLongPresses;
    public:
        DispatcherState();
        void reset();
        void reset(void* target);
        void startTracking(KeyEvent& event,void* target);
        bool isTracking(KeyEvent& event);
        void performedLongPress(KeyEvent& event);
        void handleUpEvent(KeyEvent& event);
    };
public:
    void initialize(
            int32_t deviceId,
            int32_t source,
            int32_t displayId,
            int32_t action,
            int32_t flags,
            int32_t keyCode,
            int32_t scanCode,
            int32_t metaState,
            int32_t repeatCount,
            nsecs_t downTime,
            nsecs_t eventTime);
    void initialize(const KeyEvent& from);
    static KeyEvent* obtain(nsecs_t downTime, nsecs_t eventTime, int action,int code, int repeat, int metaState,
               int deviceId, int scancode, int flags, int32_t source,int displayId=0/*,std::string characters*/);
    /* android-36 KeyEvent.java:1628 ctor (downTime, characters, deviceId, flags):
     * an ACTION_MULTIPLE event carrying a character sequence. */
    static KeyEvent* obtain(nsecs_t downTime, const std::string& characters, int deviceId, int flags);
    static KeyEvent* obtain(const KeyEvent& other);
    virtual int getType()const override{return INPUT_EVENT_TYPE_KEY;}
    KeyEvent*copy()const override{return obtain(*this);}
    int getKeyCode()const {return mKeyCode;}
    void setKeyCode(int k){ mKeyCode = k; }
    int getFlags()const {return mFlags;}
    inline bool isTainted()const override{return (mFlags&FLAG_TAINTED)!=0;}
    inline void setTainted(bool tainted)override{
        if(tainted)mFlags|=FLAG_TAINTED;
        else mFlags&=~FLAG_TAINTED;
    }
    inline int32_t getScanCode() const { return mScanCode; }
    inline int32_t getMetaState() const { return mMetaState; }
    int getModifiers()const{
        return normalizeMetaState(mMetaState) & META_MODIFIER_MASK;
    }
    int getRepeatCount()const {return mRepeatCount;}
    /* android-36 KeyEvent.java getCharacters(): the ACTION_MULTIPLE payload;
     * empty when the event carries none (the Java null face). */
    const std::string& getCharacters()const { return mCharacters; }
    bool hasCharacters()const { return !mCharacters.empty(); }
    // Ported from Android KeyEvent.getUnicodeChar. Maps this key + modifier state
    // to a Unicode char via the device KeyCharacterMap. CDROID routes through the
    // InputMethodManager's loaded key map (equivalent to Android's per-device
    // KeyCharacterMap.load). Returns 0 if the key produces no character.
    int getUnicodeChar(int metaState) const;
    int getUnicodeChar() const;
    // Ported from Android KeyEvent.getMatch: the first char in `chars` producible
    // by this key under `metaState`, else 0. Used by NumberKeyListener.lookup.
    char16_t getMatch(const char16_t* chars, int len, int metaState) const;
    // Ported from Android KeyEvent.getKeyCharacterMap: this key's device map, or
    // the shared default (VIRTUAL_KEYBOARD) if deviceId is unknown / < 0. All
    // char-producing methods below route through it.
    KeyCharacterMap* getKeyCharacterMap() const;
    // Ported from Android KeyEvent.getNumber/getDisplayLabel: the number/symbol
    // and the printed glyph label of this key (independent of pressed modifiers),
    // via the loaded device KeyCharacterMap. 0 if the key has none. DialerKeyListener
    // prefers getNumber() so a phone/dialer key yields its digit even on an alpha key.
    char16_t getNumber() const;
    char16_t getDisplayLabel() const;
    // Ported from Android KeyCharacterMap.KeyData (a deprecated introp struct still
    // used by DialerKeyListener.lookup): the display label, number, and the char
    // produced under [none, shift, alt, shift+alt]. Filled by getKeyData().
    struct KeyData {
        static constexpr int META_LENGTH = 4;
        char16_t displayLabel = 0;
        char16_t number = 0;
        char16_t meta[META_LENGTH] = {0, 0, 0, 0};
    };
    // Ported from Android KeyEvent.getKeyData: fills `results` from the loaded key
    // map. Returns false if the key has no display label (unmapped key).
    bool getKeyData(KeyData& results) const;
    /* android-36 KeyEvent.java:3433: the device map's printing classifier. */
    bool isPrintingKey() const;
    /* android-36 KeyEvent.java:1849: combines a dead key with a base char
     * (delegates to KeyCharacterMap.getDeadChar). */
    static int getDeadChar(int accent, int c);
    /* android-36 KeyEvent.java Parcelable face. The port writes AOSP's field
     * order (id, deviceId, source, displayId, action, keyCode, repeatCount,
     * metaState, scanCode, flags, downTime, eventTime, characters); the AOSP
     * PARCEL_TOKEN_KEY_EVENT header and the mHmac byte array are not carried
     * (the port has no event-queue token or verified-event surface). */
    int describeContents() override { return 0; }
    void writeToParcel(Parcel& dest, int flags) override;
    static KeyEvent* createFromParcel(Parcel& source);
    inline nsecs_t getDownTime() const { return mDownTime; }
    bool hasNoModifiers()const;
    bool hasModifiers(int modifiers)const;
    bool dispatch(Callback* caller,DispatcherState*state,void*target);
    bool isAltPressed () const{ return (mMetaState & META_ALT_ON) != 0;  }
    bool isShiftPressed()const{ return (mMetaState & META_SHIFT_ON) != 0;}
    bool isCtrlPressed() const{ return (mMetaState & META_CTRL_ON) != 0; }
    bool isMetaPressed() const{ return (mMetaState & META_META_ON) != 0; }
    bool isFunctionPressed()const{return (mMetaState & META_FUNCTION_ON) != 0; }
    bool isCapsLockOn() const{  return (mMetaState & META_CAPS_LOCK_ON) != 0;  }
    bool isNumLockOn() const{   return (mMetaState & META_NUM_LOCK_ON) != 0;   }
    bool isScrollLockOn() const{return (mMetaState & META_SCROLL_LOCK_ON) != 0;}
    bool isCanceled()const{ return (mFlags&FLAG_CANCELED) != 0; }
    void cancel() { mFlags |= FLAG_CANCELED;}
    void startTracking() { mFlags |= FLAG_START_TRACKING; }
    bool isTracking()const{ return (mFlags&FLAG_TRACKING) != 0;}
    bool isLongPress()const{ return (mFlags&FLAG_LONG_PRESS) != 0; }
    static bool isModifierKey(int keyCode);
    /* AOSP KeyEvent.isSystem() (:2416): delegates to isSystemKey(). */
    bool isSystem()const;
    /* AOSP KeyEvent.isSystemKey() (:2523): the system-key switch. */
    static bool isSystemKey(int keyCode);
    /* AOSP KeyEvent change* statics (:2370/:2385/:2400): copy the event with
     * one field replaced; the caller owns the returned event. */
    static KeyEvent* changeAction(const KeyEvent& event, int action);
    static KeyEvent* changeFlags(const KeyEvent& event, int flags);
    static KeyEvent* changeTimeRepeat(const KeyEvent& event, long eventTime, int newRepeat);
    /* AOSP KeyEvent.getMaxKeyCode() (:1840) / getModifierMetaStateMask(). */
    static int getMaxKeyCode();
    static int getModifierMetaStateMask();
    static bool isConfirmKey(int keyCode);
    static int normalizeMetaState(int metaState);
    static bool metaStateHasNoModifiers(int metaState);
    static bool metaStateHasModifiers(int metaState, int modifiers);
    static bool keyCodeIsValid(int keyCode);
    static const std::string metaStateToString(int metaState);
    static const std::string keyCodeToString(int keyCode);
    static int keyCodeFromString(const std::string& symbolicName);
    static const std::string actionToString(int action);
enum{
    KEYCODE_UNKNOWN         = 0,
    KEYCODE_SOFT_LEFT       = 1,
    KEYCODE_SOFT_RIGHT      = 2,
    KEYCODE_HOME            = 3,
    KEYCODE_BACK            = 4,
    KEYCODE_CALL            = 5,
    KEYCODE_ENDCALL         = 6,
    KEYCODE_0               = 7,
    KEYCODE_1               = 8,
    KEYCODE_2               = 9,
    KEYCODE_3               = 10,
    KEYCODE_4               = 11,
    KEYCODE_5               = 12,
    KEYCODE_6               = 13,
    KEYCODE_7               = 14,
    KEYCODE_8               = 15,
    KEYCODE_9               = 16,
    KEYCODE_STAR            = 17,
    KEYCODE_POUND           = 18,
    KEYCODE_DPAD_UP         = 19,
    KEYCODE_DPAD_DOWN       = 20,
    KEYCODE_DPAD_LEFT       = 21,
    KEYCODE_DPAD_RIGHT      = 22,
    KEYCODE_DPAD_CENTER     = 23,
    KEYCODE_VOLUME_UP       = 24,
    KEYCODE_VOLUME_DOWN     = 25,
    KEYCODE_POWER           = 26,
    KEYCODE_CAMERA          = 27,
    KEYCODE_CLEAR           = 28,
    KEYCODE_A               = 29,
    KEYCODE_B               = 30,
    KEYCODE_C               = 31,
    KEYCODE_D               = 32,
    KEYCODE_E               = 33,
    KEYCODE_F               = 34,
    KEYCODE_G               = 35,
    KEYCODE_H               = 36,
    KEYCODE_I               = 37,
    KEYCODE_J               = 38,
    KEYCODE_K               = 39,
    KEYCODE_L               = 40,
    KEYCODE_M               = 41,
    KEYCODE_N               = 42,
    KEYCODE_O               = 43,
    KEYCODE_P               = 44,
    KEYCODE_Q               = 45,
    KEYCODE_R               = 46,
    KEYCODE_S               = 47,
    KEYCODE_T               = 48,
    KEYCODE_U               = 49,
    KEYCODE_V               = 50,
    KEYCODE_W               = 51,
    KEYCODE_X               = 52,
    KEYCODE_Y               = 53,
    KEYCODE_Z               = 54,
    KEYCODE_COMMA           = 55,
    KEYCODE_PERIOD          = 56,
    KEYCODE_ALT_LEFT        = 57,
    KEYCODE_ALT_RIGHT       = 58,
    KEYCODE_SHIFT_LEFT      = 59,
    KEYCODE_SHIFT_RIGHT     = 60,
    KEYCODE_TAB             = 61,
    KEYCODE_SPACE           = 62,
    KEYCODE_SYM             = 63,
    KEYCODE_EXPLORER        = 64,
    KEYCODE_ENVELOPE        = 65,
    KEYCODE_ENTER           = 66,
    KEYCODE_DEL             = 67,
    KEYCODE_GRAVE           = 68,
    KEYCODE_MINUS           = 69,
    KEYCODE_EQUALS          = 70,
    KEYCODE_LEFT_BRACKET    = 71,
    KEYCODE_RIGHT_BRACKET   = 72,
    KEYCODE_BACKSLASH       = 73,
    KEYCODE_SEMICOLON       = 74,
    KEYCODE_APOSTROPHE      = 75,
    KEYCODE_SLASH           = 76,
    KEYCODE_AT              = 77,
    KEYCODE_NUM             = 78,
    KEYCODE_HEADSETHOOK     = 79,
    KEYCODE_FOCUS           = 80,/*Camera focus*/
    KEYCODE_PLUS            = 81,
    KEYCODE_MENU            = 82,
    KEYCODE_NOTIFICATION    = 83,
    KEYCODE_SEARCH          = 84,
    KEYCODE_MEDIA_PLAY_PAUSE= 85,
    KEYCODE_MEDIA_STOP      = 86,
    KEYCODE_MEDIA_NEXT      = 87,
    KEYCODE_MEDIA_PREVIOUS  = 88,
    KEYCODE_MEDIA_REWIND    = 89,
    KEYCODE_MEDIA_FAST_FORWARD = 90,
    KEYCODE_MUTE            = 91,
    KEYCODE_PAGE_UP         = 92,
    KEYCODE_PAGE_DOWN       = 93,
    KEYCODE_PICTSYMBOLS     = 94,
    KEYCODE_SWITCH_CHARSET  = 95,
    KEYCODE_BUTTON_A        = 96,
    KEYCODE_BUTTON_B        = 97,
    KEYCODE_BUTTON_C        = 98,
    KEYCODE_BUTTON_X        = 99,
    KEYCODE_BUTTON_Y        = 100,
    KEYCODE_BUTTON_Z        = 101,
    KEYCODE_BUTTON_L1       = 102,
    KEYCODE_BUTTON_R1       = 103,
    KEYCODE_BUTTON_L2       = 104,
    KEYCODE_BUTTON_R2       = 105,
    KEYCODE_BUTTON_THUMBL   = 106,
    KEYCODE_BUTTON_THUMBR   = 107,
    KEYCODE_BUTTON_START    = 108,
    KEYCODE_BUTTON_SELECT   = 109,
    KEYCODE_BUTTON_MODE     = 110,
    KEYCODE_ESCAPE          = 111,
    KEYCODE_FORWARD_DEL     = 112,
    KEYCODE_CTRL_LEFT       = 113,
    KEYCODE_CTRL_RIGHT      = 114,
    KEYCODE_CAPS_LOCK       = 115,
    KEYCODE_SCROLL_LOCK     = 116,
    KEYCODE_META_LEFT       = 117,
    KEYCODE_META_RIGHT      = 118,
    KEYCODE_FUNCTION        = 119,
    KEYCODE_SYSRQ           = 120,
    KEYCODE_BREAK           = 121,
    KEYCODE_MOVE_HOME       = 122,
    KEYCODE_MOVE_END        = 123,
    KEYCODE_INSERT          = 124,
    KEYCODE_FORWARD         = 125,
    KEYCODE_MEDIA_PLAY      = 126,
    KEYCODE_MEDIA_PAUSE     = 127,
    KEYCODE_MEDIA_CLOSE     = 128,
    KEYCODE_MEDIA_EJECT     = 129,
    KEYCODE_MEDIA_RECORD    = 130,
    KEYCODE_F1              = 131,
    KEYCODE_F2              = 132,
    KEYCODE_F3              = 133,
    KEYCODE_F4              = 134,
    KEYCODE_F5              = 135,
    KEYCODE_F6              = 136,
    KEYCODE_F7              = 137,
    KEYCODE_F8              = 138,
    KEYCODE_F9              = 139,
    KEYCODE_F10             = 140,
    KEYCODE_F11             = 141,
    KEYCODE_F12             = 142,
    KEYCODE_NUM_LOCK        = 143,
    KEYCODE_NUMPAD_0        = 144,
    KEYCODE_NUMPAD_1        = 145,
    KEYCODE_NUMPAD_2        = 146,
    KEYCODE_NUMPAD_3        = 147,
    KEYCODE_NUMPAD_4        = 148,
    KEYCODE_NUMPAD_5        = 149,
    KEYCODE_NUMPAD_6        = 150,
    KEYCODE_NUMPAD_7        = 151,
    KEYCODE_NUMPAD_8        = 152,
    KEYCODE_NUMPAD_9        = 153,
    KEYCODE_NUMPAD_DIVIDE   = 154,
    KEYCODE_NUMPAD_MULTIPLY = 155,
    KEYCODE_NUMPAD_SUBTRACT = 156,
    KEYCODE_NUMPAD_ADD      = 157,
    KEYCODE_NUMPAD_DOT      = 158,
    KEYCODE_NUMPAD_COMMA    = 159,
    KEYCODE_NUMPAD_ENTER    = 160,
    KEYCODE_NUMPAD_EQUALS   = 161,
    KEYCODE_NUMPAD_LEFT_PAREN = 162,
    KEYCODE_NUMPAD_RIGHT_PAREN= 163,
    KEYCODE_VOLUME_MUTE     = 164,
    KEYCODE_INFO            = 165,
    KEYCODE_CHANNEL_UP      = 166,
    KEYCODE_CHANNEL_DOWN    = 167,
    KEYCODE_ZOOM_IN         = 168,
    KEYCODE_ZOOM_OUT        = 169,
    KEYCODE_TV              = 170,
    KEYCODE_WINDOW          = 171,
    KEYCODE_GUIDE           = 172,
    KEYCODE_DVR             = 173,
    KEYCODE_BOOKMARK        = 174,
    KEYCODE_CAPTIONS        = 175,
    KEYCODE_SETTINGS        = 176,
    KEYCODE_TV_POWER        = 177,
    KEYCODE_TV_INPUT        = 178,
    KEYCODE_STB_POWER       = 179,
    KEYCODE_STB_INPUT       = 180,
    KEYCODE_AVR_POWER       = 181,
    KEYCODE_AVR_INPUT       = 182,
    KEYCODE_PROG_RED        = 183,
    KEYCODE_PROG_GREEN      = 184,
    KEYCODE_PROG_YELLOW     = 185,
    KEYCODE_PROG_BLUE       = 186,
    KEYCODE_APP_SWITCH      = 187,
    KEYCODE_BUTTON_1        = 188,
    KEYCODE_BUTTON_2        = 189,
    KEYCODE_BUTTON_3        = 190,
    KEYCODE_BUTTON_4        = 191,
    KEYCODE_BUTTON_5        = 192,
    KEYCODE_BUTTON_6        = 193,
    KEYCODE_BUTTON_7        = 194,
    KEYCODE_BUTTON_8        = 195,
    KEYCODE_BUTTON_9        = 196,
    KEYCODE_BUTTON_10       = 197,
    KEYCODE_BUTTON_11       = 198,
    KEYCODE_BUTTON_12       = 199,
    KEYCODE_BUTTON_13       = 200,
    KEYCODE_BUTTON_14       = 201,
    KEYCODE_BUTTON_15       = 202,
    KEYCODE_BUTTON_16       = 203,
    KEYCODE_LANGUAGE_SWITCH = 204,
    KEYCODE_MANNER_MODE     = 205,
    KEYCODE_3D_MODE         = 206,
    KEYCODE_CONTACTS        = 207,
    KEYCODE_CALENDAR        = 208,
    KEYCODE_MUSIC           = 209,
    KEYCODE_CALCULATOR      = 210,
    KEYCODE_ZENKAKU_HANKAKU = 211,
    KEYCODE_EISU            = 212,
    KEYCODE_MUHENKAN        = 213,
    KEYCODE_HENKAN          = 214,
    KEYCODE_KATAKANA_HIRAGANA = 215,
    KEYCODE_YEN             = 216,
    KEYCODE_RO              = 217,
    KEYCODE_KANA            = 218,
    KEYCODE_ASSIST          = 219,
    KEYCODE_BRIGHTNESS_DOWN = 220,
    KEYCODE_BRIGHTNESS_UP   = 221,
    KEYCODE_MEDIA_AUDIO_TRACK= 222,
    KEYCODE_SLEEP           =223,
    KEYCODE_WAKEUP          =224,
    KEYCODE_PAIRING         =225,
    KEYCODE_MEDIA_TOP_MENU  =226,
    KEYCODE_11              =227,
    KEYCODE_12              =228,
    KEYCODE_LAST_CHANNEL    =229,
    KEYCODE_TV_DATA_SERVICE =230,
    KEYCODE_VOICE_ASSIST    =231,
    KEYCODE_TV_RADIO_SERVICE= 232,
    KEYCODE_TV_TELETEXT     = 233,
    KEYCODE_TV_NUMBER_ENTRY = 234,
    KEYCODE_TV_TERRESTRIAL_ANALOG = 235,
    KEYCODE_TV_TERRESTRIAL_DIGITAL= 236,
    KEYCODE_TV_SATELLITE = 237,
    KEYCODE_TV_SATELLITE_BS = 238,
    KEYCODE_TV_SATELLITE_CS = 239,
    KEYCODE_TV_SATELLITE_SERVICE = 240,
    KEYCODE_TV_NETWORK = 241,
    KEYCODE_TV_ANTENNA_CABLE = 242,
    KEYCODE_TV_INPUT_HDMI_1 = 243,
    KEYCODE_TV_INPUT_HDMI_2 = 244,
    KEYCODE_TV_INPUT_HDMI_3 = 245,
    KEYCODE_TV_INPUT_HDMI_4 = 246,
    KEYCODE_TV_INPUT_COMPOSITE_1 = 247,
    KEYCODE_TV_INPUT_COMPOSITE_2 = 248,
    KEYCODE_TV_INPUT_COMPONENT_1 = 249,
    KEYCODE_TV_INPUT_COMPONENT_2 = 250,
    KEYCODE_TV_INPUT_VGA_1 = 251,
    KEYCODE_TV_AUDIO_DESCRIPTION = 252,
    KEYCODE_TV_AUDIO_DESCRIPTION_MIX_UP = 253,
    KEYCODE_TV_AUDIO_DESCRIPTION_MIX_DOWN = 254,
    KEYCODE_TV_ZOOM_MODE = 255,
    KEYCODE_TV_CONTENTS_MENU = 256,
    KEYCODE_TV_MEDIA_CONTEXT_MENU= 257,
    KEYCODE_TV_TIMER_PROGRAMMING = 258,
    KEYCODE_HELP = 259,
    KEYCODE_NAVIGATE_PREVIOUS = 260,
    KEYCODE_NAVIGATE_NEXT   = 261,
    KEYCODE_NAVIGATE_IN     = 262,
    KEYCODE_NAVIGATE_OUT    = 263,
    KEYCODE_STEM_PRIMARY = 264,
    KEYCODE_STEM_1 = 265,
    KEYCODE_STEM_2 = 266,
    KEYCODE_STEM_3 = 267,
    KEYCODE_DPAD_UP_LEFT    = 268,
    KEYCODE_DPAD_DOWN_LEFT  = 269,
    KEYCODE_DPAD_UP_RIGHT   = 270,
    KEYCODE_DPAD_DOWN_RIGHT = 271,
    KEYCODE_MEDIA_SKIP_FORWARD = 272,
    KEYCODE_MEDIA_SKIP_BACKWARD= 273,
    KEYCODE_MEDIA_STEP_FORWARD = 274,
    KEYCODE_MEDIA_STEP_BACKWARD= 275,
    KEYCODE_SOFT_SLEEP = 276,
    KEYCODE_CUT = 277,
    KEYCODE_COPY = 278,
    KEYCODE_PASTE = 279,
    KEYCODE_SYSTEM_NAVIGATION_UP = 280,
    KEYCODE_SYSTEM_NAVIGATION_DOWN = 281,
    KEYCODE_SYSTEM_NAVIGATION_LEFT = 282,
    KEYCODE_SYSTEM_NAVIGATION_RIGHT = 283,
    KEYCODE_ALL_APPS = 284,
    KEYCODE_REFRESH = 285,
    KEYCODE_THUMBS_UP = 286,
    KEYCODE_THUMBS_DOWN = 287,
    KEYCODE_PROFILE_SWITCH = 288,
    KEYCODE_VIDEO_APP_1 = 289,
    KEYCODE_VIDEO_APP_2 = 290,
    KEYCODE_VIDEO_APP_3 = 291,
    KEYCODE_VIDEO_APP_4 = 292,
    KEYCODE_VIDEO_APP_5 = 293,
    KEYCODE_VIDEO_APP_6 = 294,
    KEYCODE_VIDEO_APP_7 = 295,
    KEYCODE_VIDEO_APP_8 = 296,
    KEYCODE_FEATURED_APP_1 = 297,
    KEYCODE_FEATURED_APP_2 = 298,
    KEYCODE_FEATURED_APP_3 = 299,
    KEYCODE_FEATURED_APP_4 = 300,
    KEYCODE_DEMO_APP_1 = 301,
    KEYCODE_DEMO_APP_2 = 302,
    KEYCODE_DEMO_APP_3 = 303,
    KEYCODE_DEMO_APP_4 = 304,
    KEYCODE_KEYBOARD_BACKLIGHT_DOWN = 305,
    KEYCODE_KEYBOARD_BACKLIGHT_UP = 306,
    KEYCODE_KEYBOARD_BACKLIGHT_TOGGLE = 307,
    KEYCODE_STYLUS_BUTTON_PRIMARY = 308,
    KEYCODE_STYLUS_BUTTON_SECONDARY = 309,
    KEYCODE_STYLUS_BUTTON_TERTIARY = 310,
    KEYCODE_STYLUS_BUTTON_TAIL = 311,
    KEYCODE_RECENT_APPS = 312,
    KEYCODE_MACRO_1 = 313,
    KEYCODE_MACRO_2 = 314,
    KEYCODE_MACRO_3 = 315,
    KEYCODE_MACRO_4 = 316,
    KEYCODE_EMOJI_PICKER = 317,
    KEYCODE_SCREENSHOT = 318,
    KEYCODE_DICTATE = 319,
    KEYCODE_NEW = 320,
    KEYCODE_CLOSE = 321,
    KEYCODE_DO_NOT_DISTURB = 322,
    KEYCODE_PRINT = 323,
    KEYCODE_LOCK = 324,
    KEYCODE_FULLSCREEN = 325,
    KEYCODE_F13 = 326,
    KEYCODE_F14 = 327,
    KEYCODE_F15 = 328,
    KEYCODE_F16 = 329,
    KEYCODE_F17 = 330,
    KEYCODE_F18 = 331,
    KEYCODE_F19 = 332,
    KEYCODE_F20 = 333,
    KEYCODE_F21 = 334,
    KEYCODE_F22 = 335,
    KEYCODE_F23 = 336,
    KEYCODE_F24 = 337,
    LAST_KEYCODE= KEYCODE_F24
};/*endof KEYCODES*/

enum{
    LED_NUM_LOCK = 0x00,
    LED_CAPS_LOCK = 0x01,
    LED_SCROLL_LOCK = 0x02,
    LED_COMPOSE = 0x03,
    LED_KANA = 0x04,
    LED_SLEEP = 0x05,
    LED_SUSPEND = 0x06,
    LED_MUTE = 0x07,
    LED_MISC = 0x08,
    LED_MAIL = 0x09,
    LED_CHARGING = 0x0a,
    LED_CONTROLLER_1 = 0x10,
    LED_CONTROLLER_2 = 0x11,
    LED_CONTROLLER_3 = 0x12,
    LED_CONTROLLER_4 = 0x13
};
};/*endof class KeyEvent*/

CDROID_PUBLIC_API std::ostream& operator<<(std::ostream& out, const KeyEvent& event);

}/*endof namespace*/
#endif/*__KEY_EVENT_H__*/
