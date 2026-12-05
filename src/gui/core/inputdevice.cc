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
#include <porting/cdinput.h>
#include <porting/cdlog.h>
#include <porting/cdgraph.h>   /* GFXGetDisplaySize: physical axes for input */
#include <chrono>
#include <sys/stat.h>
#include <unistd.h>
#include <cstring>
#include <fstream>
#include <iostream>
#include <iomanip>
#include <sstream>
#include <core/app.h>
#include <core/tokenizer.h>
#include <core/transform.h>
#include <core/inputdevice.h>
#include <core/inputeventsource.h>
#include <core/systemclock.h>
#include <core/virtualkeymap.h>
#include <core/windowmanager.h>
#include <text/textutils.h>
#include <private/keylayoutmap.h>
#include <private/keycharactermap.h>

#if defined(__linux__)||defined(__unix__)
  #include <linux/input.h>
  #ifndef REL_WHEEL_HI_RES
  #define REL_WHEEL_HI_RES 0x0b
  #endif
  #ifndef REL_HWHEEL_HI_RES
  #define REL_HWHEEL_HI_RES 0x0c
  #endif
#else//if defined(_WIN32)||defined(_WIN64)
  #include <core/eventcodes.h>   
#endif

namespace cdroid{

InputDeviceSensorInfo::InputDeviceSensorInfo(const std::string& name,const std::string& vendor, int32_t version,
    InputDeviceSensorType type, InputDeviceSensorAccuracy accuracy, float maxRange, float resolution,
    float power, int32_t minDelay,int32_t fifoReservedEventCount, int32_t fifoMaxEventCount,
    const std::string& stringType, int32_t maxDelay, int32_t flags,int32_t id)
          : name(name),
            vendor(vendor),
            version(version),
            type(type),
            accuracy(accuracy),
            maxRange(maxRange),
            resolution(resolution),
            power(power),
            minDelay(minDelay),
            fifoReservedEventCount(fifoReservedEventCount),
            fifoMaxEventCount(fifoMaxEventCount),
            stringType(stringType),
            maxDelay(maxDelay),
            flags(flags),
            id(id) {
}

static bool containsNonZeroByte(const uint8_t* array, uint32_t startIndex, uint32_t endIndex) {
    const uint8_t* end = array + endIndex;
    array += startIndex;
    while (array != end) {
        if (*(array++) != 0) {
            return true;
        }
    }
    return false;
}

#define TEST_BIT(bit, array) ((array)[(bit)/8] & (1<<((bit)%8)))
#define SIZEOF_BITS(bits) (((bits) + 7) / 8)
#ifndef KEY_CNT
   #define KEY_CNT (KEY_MAX+1)
#endif

Preferences InputDevice::mPrefs;

InputDevice::InputDevice(int32_t fdev){
    INPUTDEVICEINFO devInfos={};
    InputDeviceIdentifier di;
    Point displaySize;
    std::ostringstream oss;

    mSeqID = 0;
    mDisplayId = 0;
    mDeviceClasses= 0;
    mScreenRotation =0;
    mLastAction=-1;
    mLastEventTime = 0;
    mLastEventPos={-1,-1};

    mKeyboardType = KEYBOARD_TYPE_NONE;
    InputGetDeviceInfo(fdev,&devInfos);
    di.name = devInfos.name;
    di.product= devInfos.product;
    di.vendor = devInfos.vendor;
    di.version= devInfos.version;
    di.uniqueId= (char*)devInfos.uniqueId;
    mDeviceInfo.initialize(fdev,0,0,di,devInfos.name,0,0);

    /* evdev ranges speak PHYSICAL axes: take the unrotated size straight
     * from the backend (AOSP keeps InputReader on physical axes too);
     * Display::getRealSize is rotation-aware and must not feed the touch
     * matrix. */
    Display display =  WindowManager::getInstance().getDefaultDisplay();
    GFXGetDisplaySize(0,(uint32_t*)&displaySize.x,(uint32_t*)&displaySize.y);
    mScreenWidth  = displaySize.x;
    mScreenHeight = displaySize.y;//ScreenSize is screen size in no roration
    if(mPrefs.getSectionCount()==0){
        mPrefs.load(App::getInstance().getDataPath() + std::string("input-devices.xml"));
        const std::string section = getName();
        if(mPrefs.hasSection(section)){
            mDisplayId = mPrefs.getInt(section,"displayId",0);
        }
    }
    LOGI("screenSize(%dx%d) rotation=%d",displaySize.x,displaySize.y,display.getRotation());

    // See if this is a keyboard.  Ignore everything in the button range except for
    // joystick and gamepad buttons which are handled like keyboards for the most part.
    const bool haveKeyboardKeys = containsNonZeroByte(devInfos.keyBitMask, 0, SIZEOF_BITS(BTN_MISC))
            || containsNonZeroByte(devInfos.keyBitMask, SIZEOF_BITS(KEY_OK), SIZEOF_BITS(KEY_CNT));
    const bool haveGamepadButtons = containsNonZeroByte(devInfos.keyBitMask, SIZEOF_BITS(BTN_MISC), SIZEOF_BITS(BTN_MOUSE))
            || containsNonZeroByte(devInfos.keyBitMask, SIZEOF_BITS(BTN_JOYSTICK), SIZEOF_BITS(BTN_DIGI));
    if (haveKeyboardKeys || haveGamepadButtons) {
        mDeviceClasses |= INPUT_DEVICE_CLASS_KEYBOARD;
        mDeviceInfo.addSource(SOURCE_KEYBOARD);
        oss << "Keyboard";
    }

    if(TEST_BIT(BTN_MOUSE,devInfos.keyBitMask) &&TEST_BIT(REL_X,devInfos.relBitMask) &&TEST_BIT(REL_Y,devInfos.relBitMask)){
        mDeviceClasses = INPUT_DEVICE_CLASS_CURSOR;
        mDeviceInfo.addSource(SOURCE_MOUSE);
        oss << "Cursor";
    }
    if(TEST_BIT(ABS_DISTANCE, devInfos.absBitMask)){
        oss << "Proximity";//Proximity sensor
       mDeviceInfo.addSource(SOURCE_SENSOR);
    }
    if(TEST_BIT(ABS_X, devInfos.absBitMask) && TEST_BIT(ABS_Y, devInfos.absBitMask) && TEST_BIT(ABS_Z, devInfos.absBitMask)){
        oss << "Accelerometer";//Accelerometer sensor
        mDeviceInfo.addSource(SOURCE_SENSOR);
    }
    if(TEST_BIT(ABS_RX, devInfos.absBitMask) && TEST_BIT(ABS_RY, devInfos.absBitMask) && TEST_BIT(ABS_RZ, devInfos.absBitMask)){
        oss << "Gyroscope";//Gyroscope sensor
        mDeviceInfo.addSource(SOURCE_SENSOR);
    }
    if(TEST_BIT(ABS_HAT0X, devInfos.absBitMask) && TEST_BIT(ABS_HAT0Y, devInfos.absBitMask) 
             && TEST_BIT(ABS_HAT1X, devInfos.absBitMask) && TEST_BIT(ABS_HAT1Y, devInfos.absBitMask)){
        oss << "Magnetometer";//Magnetometer sensor
        mDeviceInfo.addSource(SOURCE_SENSOR);
    }
    if(TEST_BIT(ABS_MT_POSITION_X, devInfos.absBitMask) && TEST_BIT(ABS_MT_POSITION_Y, devInfos.absBitMask)) {
        // Some joysticks such as the PS3 controller report axes that conflict
        // with the ABS_MT range.  Try to confirm that the device really is a touch screen.
        if (TEST_BIT(BTN_TOUCH, devInfos.keyBitMask) || !haveGamepadButtons) {
            mDeviceClasses |= INPUT_DEVICE_CLASS_TOUCH | INPUT_DEVICE_CLASS_TOUCH_MT;
            mDeviceInfo.addSource(SOURCE_TOUCHSCREEN);
            oss << "MultiTouch";
        }
        // Is this an old style single-touch driver?
    } else if ( TEST_BIT(ABS_X, devInfos.absBitMask) && TEST_BIT(ABS_Y, devInfos.absBitMask) ) {
        if(TEST_BIT(BTN_TOUCH, devInfos.keyBitMask)){
            mDeviceClasses |= INPUT_DEVICE_CLASS_TOUCH;
            mDeviceInfo.addSource(SOURCE_TOUCHSCREEN);
            oss << "SingleTouch";
        }if(TEST_BIT(BTN_MOUSE,devInfos.keyBitMask)){
            mDeviceClasses |= INPUT_DEVICE_CLASS_CURSOR;
            mDeviceInfo.addSource(SOURCE_MOUSE);
            oss << "Cursor(ABS)";
        } else{
            mDeviceClasses |=INPUT_DEVICE_CLASS_ROTARY_ENCODER;
            mDeviceInfo.addSource(SOURCE_ROTARY_ENCODER);
            oss << "Rotaty Encoder";
        }
        // Is this a BT stylus?
    } else if ((TEST_BIT(ABS_PRESSURE, devInfos.absBitMask) || TEST_BIT(BTN_TOUCH, devInfos.keyBitMask))
            && !TEST_BIT(ABS_X, devInfos.absBitMask) && !TEST_BIT(ABS_Y, devInfos.absBitMask)) {
        mDeviceClasses |= INPUT_DEVICE_CLASS_EXTERNAL_STYLUS;
        mDeviceInfo.addSource(SOURCE_STYLUS);
        // Keyboard will try to claim some of the buttons but we really want to reserve those so we
        // can fuse it with the touch screen data, so just take them back. Note this means an
        // external stylus cannot also be a keyboard device.
        mDeviceClasses &= ~INPUT_DEVICE_CLASS_KEYBOARD;
    }
 
    // See if this device is a joystick.
    // Assumes that joysticks always have gamepad buttons in order to distinguish them
    // from other devices such as accelerometers that also have absolute axes.
    if (haveGamepadButtons) {
        const uint32_t assumedClasses = mDeviceClasses | INPUT_DEVICE_CLASS_JOYSTICK;
        mDeviceInfo.addSource(SOURCE_GAMEPAD);
        for (int i = 0; i <= ABS_MAX; i++) {
            if (TEST_BIT(i, devInfos.absBitMask)
                    && (getAbsAxisUsage(i, assumedClasses) & INPUT_DEVICE_CLASS_JOYSTICK)) {
                mDeviceClasses = assumedClasses;
                break;
            }
        }
    }

    // Check whether this device has switches.
    for (int i = 0; i <= SW_MAX; i++) {
        if (TEST_BIT(i, devInfos.swBitMask)) {
            mDeviceClasses |= INPUT_DEVICE_CLASS_SWITCH;
            oss<<"Switch";
            break;
        }
    }

    // Check whether this device supports the vibrator.
    if (TEST_BIT(FF_RUMBLE, devInfos.ffBitMask)) {
        mDeviceClasses |= INPUT_DEVICE_CLASS_VIBRATOR;
        oss<<"Vibrator";
    }

    // Configure virtual keys.
    if ((mDeviceClasses & INPUT_DEVICE_CLASS_TOUCH)) {
        // Load the virtual keys for the touch screen, if any.
        // We do this now so that we can make sure to load the keymap if necessary.
        uint32_t status = 0;//loadVirtualKeyMapLocked(device);
        if (!status) {
            mDeviceClasses |= INPUT_DEVICE_CLASS_KEYBOARD;
        }
    }
    mKeyMap = nullptr;
    /* Pipe-inject devices (INJECTDEV_*) carry FINAL AOSP keycodes in the code
     * field — the hal-level analog of InputManager.injectInputEvent, whose
     * finished KeyEvents never cross a scan-code KeyLayoutMap. Binding any .kl
     * here (a stray Vendor_0010_Productor_0080.kl in the data path once did)
     * re-reads those codes as evdev scan codes and garbles every injection
     * (26=POWER became LEFTBRACE; WM_DELETE's power-off died with it). The
     * .kcm chain below is untouched: injected keys still resolve characters. */
    const bool finalKeycodeDevice = (fdev==INJECTDEV_KEY)||(fdev==INJECTDEV_TOUCH)
                                  ||(fdev==INJECTDEV_MOUSE);
    std::string fname=App::getInstance().getDataPath()+getName()+".kl";
    if(finalKeycodeDevice){
        LOGI("fd[%d] pipe-inject device: no .kl (codes are final AOSP keycodes)",fdev);
    }else if(0==access(fname.c_str(),F_OK)){
        KeyLayoutMap::load(fname,mKeyMap);
    }else{
        fname = TextUtils::stringPrintf("%s/Vendor_%04x_Productor_%04x.kl",
                App::getInstance().getDataPath().c_str(),
                mDeviceInfo.getIdentifier().vendor,mDeviceInfo.getIdentifier().product);
         KeyLayoutMap::load(fname,mKeyMap);
    }
    // Per-device .kcm, same 3-step lookup as .kl above (name → vendor/product →
    // shared default). Touch/mouse devices have no device-specific .kcm and fall
    // through to getDefault(); only keyboards typically resolve a real map.
    mKeyCharacterMap = nullptr;
    fname = App::getInstance().getDataPath()+getName()+".kcm";
    if(0==access(fname.c_str(),F_OK)){
        KeyCharacterMap::load(fname,KeyCharacterMap::FORMAT_ANY,mKeyCharacterMap);
    }else{
        fname = TextUtils::stringPrintf("%s/Vendor_%04x_Productor_%04x.kcm",
                App::getInstance().getDataPath().c_str(),
                mDeviceInfo.getIdentifier().vendor,mDeviceInfo.getIdentifier().product);
        if(0==access(fname.c_str(),F_OK)){
            KeyCharacterMap::load(fname,KeyCharacterMap::FORMAT_ANY,mKeyCharacterMap);
        }
    }
    if(mKeyCharacterMap==nullptr){
        mKeyCharacterMap = KeyCharacterMap::getDefault();   // shared, never freed
    }
    LOGI("%d:[%s] Props=%02x%02x%02x%02x[%s]",fdev,devInfos.name,devInfos.propBitMask[0],
          devInfos.propBitMask[1],devInfos.propBitMask[2],devInfos.propBitMask[3],oss.str().c_str());
    for(int j=0;(j<ABS_CNT) && (j<sizeof(devInfos.axis)/sizeof(INPUTAXISINFO));j++){
        const INPUTAXISINFO*axis = devInfos.axis+j;
        if(axis->maximum != axis->minimum)
            mDeviceInfo.addMotionRange(axis->axis,0/*source*/,axis->minimum,axis->maximum,axis->flat,axis->fuzz,axis->resolution);
        LOGV_IF(axis->maximum!=axis->minimum,"devfd=%d axis[%d] range=%d,%d",fdev,axis->axis,axis->minimum,axis->maximum);
    }
}

InputDevice::~InputDevice(){
    delete mKeyMap;
    // Only free a device-specific map we loaded; never the shared default
    // (pointer-equal to KeyCharacterMap::getDefault()), which is process-lifetime.
    if(mKeyCharacterMap!=nullptr && mKeyCharacterMap!=KeyCharacterMap::getDefault()){
        delete mKeyCharacterMap;
    }
    mKeyCharacterMap = nullptr;
    // Return any events still queued (e.g. device removed mid-stream) to the
    // event pool instead of leaking them when the device is destroyed.
    for (InputEvent* e : mEvents) {
        e->recycle();
    }
    mEvents.clear();
}

KeyCharacterMap* InputDevice::getKeyCharacterMap()const{
    return mKeyCharacterMap;
}

void InputDevice::bindDisplay(int32_t id){
    Point displaySize;
    /* physical axes only — see the ctor note above */
    GFXGetDisplaySize(0,(uint32_t*)&displaySize.x,(uint32_t*)&displaySize.y);
    mScreenWidth  = displaySize.x;
    mScreenHeight = displaySize.y;//ScreenSize is screen size in no roration
}

uint32_t getAbsAxisUsage(int32_t axis, uint32_t mDeviceClasses) {
    // Touch devices get dibs on touch-related axes.
    if (mDeviceClasses & INPUT_DEVICE_CLASS_TOUCH) {
        switch (axis) {
        case ABS_X:
        case ABS_Y:
        case ABS_PRESSURE:
        case ABS_TOOL_WIDTH:
        case ABS_DISTANCE:
        case ABS_TILT_X:
        case ABS_TILT_Y:
        case ABS_MT_SLOT:
        case ABS_MT_TOUCH_MAJOR:
        case ABS_MT_TOUCH_MINOR:
        case ABS_MT_WIDTH_MAJOR:
        case ABS_MT_WIDTH_MINOR:
        case ABS_MT_ORIENTATION:
        case ABS_MT_POSITION_X:
        case ABS_MT_POSITION_Y:
        case ABS_MT_TOOL_TYPE:
        case ABS_MT_BLOB_ID:
        case ABS_MT_TRACKING_ID:
        case ABS_MT_PRESSURE:
        case ABS_MT_DISTANCE:
            return INPUT_DEVICE_CLASS_TOUCH;
        }
    }

    // External stylus gets the pressure axis
    if (mDeviceClasses & INPUT_DEVICE_CLASS_EXTERNAL_STYLUS) {
        if (axis == ABS_PRESSURE) {
            return INPUT_DEVICE_CLASS_EXTERNAL_STYLUS;
        }
    }

    // Joystick devices get the rest.
    return mDeviceClasses & INPUT_DEVICE_CLASS_JOYSTICK;
}

int32_t InputDevice::isValidEvent(int32_t type,int32_t code,int32_t value){
    return true;
}

int32_t InputDevice::getId()const{
    return mDeviceInfo.getId();
}

int32_t InputDevice::getSources()const{
    return mDeviceInfo.getSources();
}

int32_t InputDevice::getVendorId()const{
    return mDeviceInfo.getIdentifier().vendor;
}

int32_t InputDevice::getProductId()const{
    return mDeviceInfo.getIdentifier().product;
}

bool InputDevice::isVirtual()const{
    return getId()<0;
}

bool InputDevice::isFullKeyboard()const{
    return ((getSources() & SOURCE_KEYBOARD) == SOURCE_KEYBOARD)
	    && (mKeyboardType == KEYBOARD_TYPE_ALPHABETIC);
}

bool InputDevice::supportsSource(int32_t source)const{
    return (getSources() & source) == source;
}

int32_t InputDevice::getClasses()const{
    return mDeviceClasses;
}

const std::string&InputDevice::getName()const{
    return mDeviceInfo.getIdentifier().name;
}

const InputDeviceIdentifier&InputDevice::getIdentifier()const{
    return mDeviceInfo.getIdentifier();
}

int32_t InputDevice::getEventCount()const{
    return mEvents.size();
}

void InputDevice::pushEvent(InputEvent*e){
    mEvents.push_back(e);
    mLastAction=e->getAction();
    mLastEventTime=e->getEventTime();
}

int32_t InputDevice::drainEvents(std::vector<InputEvent*>&out){
    out.clear();
    out.swap(mEvents);
    return out.size();
}

void InputDevice::getLastEvent(int&action,nsecs_t&etime,Point*pos)const{
    action = mLastAction;
    etime = mLastEventTime;
    *pos = mLastEventPos;
}

int32_t InputDevice::globalMetaState()const{
    return InputEventSource::getInstance().getGlobalMetaState();
}

// keyCode → modifier meta bits contributed while the key is held (0 if not a
// chord modifier). Mirrors Android InputReader: pressing Shift_Left sets both
// META_SHIFT_ON and META_SHIFT_LEFT_ON, etc.
static int32_t modifierMetaMask(int keyCode){
    switch(keyCode){
    case KeyEvent::KEYCODE_SHIFT_LEFT:  return KeyEvent::META_SHIFT_ON |KeyEvent::META_SHIFT_LEFT_ON;
    case KeyEvent::KEYCODE_SHIFT_RIGHT: return KeyEvent::META_SHIFT_ON |KeyEvent::META_SHIFT_RIGHT_ON;
    case KeyEvent::KEYCODE_ALT_LEFT:    return KeyEvent::META_ALT_ON   |KeyEvent::META_ALT_LEFT_ON;
    case KeyEvent::KEYCODE_ALT_RIGHT:   return KeyEvent::META_ALT_ON   |KeyEvent::META_ALT_RIGHT_ON;
    case KeyEvent::KEYCODE_CTRL_LEFT:   return KeyEvent::META_CTRL_ON  |KeyEvent::META_CTRL_LEFT_ON;
    case KeyEvent::KEYCODE_CTRL_RIGHT:  return KeyEvent::META_CTRL_ON  |KeyEvent::META_CTRL_RIGHT_ON;
    case KeyEvent::KEYCODE_META_LEFT:   return KeyEvent::META_META_ON  |KeyEvent::META_META_LEFT_ON;
    case KeyEvent::KEYCODE_META_RIGHT:  return KeyEvent::META_META_ON  |KeyEvent::META_META_RIGHT_ON;
    case KeyEvent::KEYCODE_SYM:         return KeyEvent::META_SYM_ON;
    case KeyEvent::KEYCODE_FUNCTION:    return KeyEvent::META_FUNCTION_ON;
    default: return 0;
    }
}

// Lock-key meta bit (0 if not a lock key). Caps/Num/Scroll toggle on the down edge.
static int32_t lockMetaMask(int keyCode){
    switch(keyCode){
    case KeyEvent::KEYCODE_CAPS_LOCK:   return KeyEvent::META_CAPS_LOCK_ON;
    case KeyEvent::KEYCODE_NUM_LOCK:    return KeyEvent::META_NUM_LOCK_ON;
    case KeyEvent::KEYCODE_SCROLL_LOCK: return KeyEvent::META_SCROLL_LOCK_ON;
    default: return 0;
    }
}

KeyDevice::KeyDevice(int32_t fd)
   :InputDevice(fd){
   msckey = 0;
   mLastDownKey = -1;
   mRepeatCount = 0;
   mMetaState = 0;
   mDeviceInfo.addSource(SOURCE_KEYBOARD);
}

int32_t KeyDevice::isValidEvent(int32_t type,int32_t code,int32_t value){
    return (type==EV_KEY)||(type==EV_MSC)||(type==EV_LED)||
        (type==EV_REP)||(type==EV_SYN);
}

int32_t KeyDevice::putEvent(long sec,long nsec,int32_t type,int32_t code,int32_t value){
    int flags  = 0;
    int keyCode= code;
    if(!isValidEvent(type,code,value)){
         LOGD("invalid event type %x source=%x",type,mDeviceInfo.getSources());
         return -1;
    }
    switch(type){
    case EV_KEY://value 0:release,1:down,2:long press/repeat(press and hold).
        if((mKeyMap==nullptr)||mKeyMap->mapKey(code/*scancode*/,0,&keyCode/*keycode*/,(uint32_t*)&flags)){
            keyCode =code;/*mapKeyfailed or no map specified*/
        }
        switch(value){
        case 0://key up
            mLastDownKey = -1;
            mRepeatCount = 0;
            break;
        case 1://key down
            if(mLastDownKey==keyCode)
                mRepeatCount ++;
            mLastDownKey = keyCode;
            break;
        default://2:key repeat
            break;
        }

        // Maintain this device's accumulated modifier state, then attach the
        // GLOBAL view (all keyboards OR'd together) to the KeyEvent — matching
        // Android, where KeyboardInputMapper updates its own state and the
        // InputReader re-aggregates before the event is emitted.
        // Chorded-keyboard model (MetaKeyKeyListener): a modifier's down and up
        // events both report the key as active — down sets then reads, up reads
        // then clears. Caps/Num/Scroll lock toggle on the down edge only.
        int32_t meta;
        {
            const int32_t modMask  = modifierMetaMask(keyCode);
            const int32_t lockMask = lockMetaMask(keyCode);
            if (modMask && value != 0) {
                mMetaState |= modMask;            // down/repeat: set local before reading
            } else if (lockMask && value == 1) {
                mMetaState ^= lockMask;           // down edge: toggle
            }
            meta = mMetaState | globalMetaState(); // global view; |self keeps chorded read-before-clear pre-aggregation
            if (modMask && value == 0) {
                mMetaState &= ~modMask;           // up: clear local after reading
            }
        }

        mEvent.initialize(getId(),getSources(),mDisplayId,(value?KeyEvent::ACTION_DOWN:KeyEvent::ACTION_UP)/*action*/,flags,
              keyCode,code/*scancode*/,meta,mRepeatCount, mDownTime,SystemClock::uptimeMillis()/*eventtime*/);
        LOGV("fd[%d] keycode:%08x->%04x[%s] action=%d flags=%d",getId(),code,keyCode, KeyEvent::keyCodeToString(keyCode).c_str(),value,flags);
        mEvents.push_back(KeyEvent::obtain(mEvent));
        break;
    case EV_SYN:
        LOGV("fd[%d].SYN value=%d code=%d",getId(),value,code);
        break;
    case EV_LED:
        LOGD("LED %d,%d",type,code);break;
    case EV_MSC:
    default:LOGD("event type %x source=%x",type,getSources());break;
    }
    return 0;
}

TouchDevice::TouchDevice(int32_t fd):InputDevice(fd){
    mTypeB = false;
    mSawSynMtReport = false;
    mIsMt = false;
    mBtnTouchDown = false;
    mFingerLifted = false;
    mTrackID = mSlotID = -1;
    mCurrentIndex = -1;
    mPendingToolType = MotionEvent::TOOL_TYPE_UNKNOWN;
    mVirtualKeyCode=0;
    mVirtualScanCode=0;
    #define ISRANGEVALID(range) (range&&(range->max-range->min))
    std::vector<InputDeviceInfo::MotionRange>&axesRange = mDeviceInfo.getMotionRanges();
    for(int i=0;i<axesRange.size();i++){
        InputDeviceInfo::MotionRange&range=axesRange.at(i);
        const int axis = ABS2AXIS(range.axis);
        if(axis>=0)range.axis = axis;
        range = axesRange.at(i);
    }
    InputDeviceInfo::MotionRange*rangeX = mDeviceInfo.getMotionRange(MotionEvent::AXIS_X,0);
    Display display =  WindowManager::getInstance().getDefaultDisplay();
    mTPWidth  = ISRANGEVALID(rangeX) ? (rangeX->max-rangeX->min) : mScreenWidth;
    mMinX = ISRANGEVALID(rangeX) ? rangeX->min : 0;
    mMaxX = ISRANGEVALID(rangeX) ? rangeX->max : mScreenWidth;

    InputDeviceInfo::MotionRange*rangeY = mDeviceInfo.getMotionRange(MotionEvent::AXIS_Y,0);
    mTPHeight = ISRANGEVALID(rangeY) ? (rangeY->max-rangeY->min) : mScreenHeight;
    mMinY = ISRANGEVALID(rangeY) ? rangeY->min : 0;
    mMaxY = ISRANGEVALID(rangeY) ? rangeY->max : mScreenHeight;

    const InputDeviceInfo::MotionRange*rangePressure =  mDeviceInfo.getMotionRange(MotionEvent::AXIS_PRESSURE,0);
    mPressureMin = ISRANGEVALID(rangePressure) ? rangePressure->min : 0;
    mPressureMax = ISRANGEVALID(rangePressure) ? rangePressure->max : 0;
    /* pthres release threshold (tslib plugins/pthres semantics): a pressure
     * sample below this value means the contact is GONE even when the
     * controller never reports BTN_TOUCH=0 / TRACKING_ID=-1 — the finger
     * slid off the sensor and many panels signal that only as pressure
     * decay. Default: one above the pressure axis minimum — the tslib
     * pmin=1 normalization (the axis floor is always "no contact").
     * Per-device override in the input prefs section, key "pthresMin"
     * (set it below the axis minimum to disable). Devices with no pressure
     * axis never send ABS(_MT)_PRESSURE, so they never enter this path. */
    mPthresMin = mPressureMin + 1;

    const std::string section = getName();
    mInvertX = mInvertY = mSwitchXY = false;
    if(mPrefs.hasSection(section)){
        mMinX = mPrefs.getInt(section,"minX",mMinX);
        mMaxX = mPrefs.getInt(section,"maxX",mMaxX);
        mMinY = mPrefs.getInt(section,"minY",mMinY);
        mMaxY = mPrefs.getInt(section,"maxY",mMaxY);
        if(rangeX){rangeX->min=mMinX;rangeX->max=mMaxX;}
        if(rangeY){rangeY->min=mMinY;rangeY->max=mMaxY;}
        mInvertX = mPrefs.getBool(section,"invertX",false);
        mInvertY = mPrefs.getBool(section,"invertY",false);
        mSwitchXY= mPrefs.getBool(section,"switchXY",false);
        mPthresMin = mPrefs.getInt(section,"pthresMin",mPthresMin);
    }
    mTPWidth = (mMaxX!=mMinX)?std::abs(mMaxX - mMinX):mScreenWidth;
    mTPHeight= (mMaxY!=mMinY)?std::abs(mMaxY - mMinY):mScreenHeight;
    mLastBits.clear();
    mCurrBits.clear();
    for(int i=0;i<MAX_POINTERS;i++){
        mSlot2Index[i]=-1;
        mRawCoords[i].clear();
        mRawProps[i].clear();
    }
    mTrackId2Index.clear();
    mEvent = nullptr;
    mActionButton = 0;
    mButtonState  = 0;
    mDeviceInfo.addSource(SOURCE_CLASS_POINTER);
    std::string name = std::string("virtualkeys.")+mDeviceInfo.getIdentifier().getCanonicalName();
    std::ifstream vkf(name);
    auto vkm = VirtualKeyMap::fromStream(vkf);
    LOGD("VirtualKeyMap %s",name.c_str());
    if(vkm){
        mVirtualKeyDefs = vkm->getVirtualKeys();
    }
    LOGI("screen(%d,%d) rotation=%d [%s] X(%d,%d) Y(%d,%d) invert=%d,%d switchXY=%d virtualKey:%d",mScreenWidth, mScreenHeight,
        display.getRotation(),section.c_str(),mMinX,mMaxX,mMinY,mMaxY,mInvertX,mInvertY,mSwitchXY,mVirtualKeyDefs.size());
}

static bool isAllDigits(const std::string& str) {
    return std::find_if(str.begin(), str.end(), [](char ch) {
        return !std::isdigit(ch);
    }) == str.end();
}

int32_t TouchDevice::ABS2AXIS(int32_t absaxis){
    switch(absaxis){
    case ABS_MT_POSITION_X:
    case ABS_X:/*REL_X*/ return MotionEvent::AXIS_X;

    case ABS_MT_POSITION_Y:
    case ABS_Y:/*REL_Y*/ return MotionEvent::AXIS_Y;

    case ABS_Z:/*REL_Z*/ return MotionEvent::AXIS_Z;

    case ABS_RX:/*REL_RX*/return MotionEvent::AXIS_RX;
    case ABS_RY:/*REL_RY*/return MotionEvent::AXIS_RY;
    case ABS_RZ:/*REL_RZ*/return MotionEvent::AXIS_RZ;

    case ABS_MT_PRESSURE:
    case ABS_PRESSURE: return MotionEvent::AXIS_PRESSURE;
    case ABS_DISTANCE: return MotionEvent::AXIS_DISTANCE;
    case ABS_TOOL_WIDTH:/*AXIS_TOUCH_MAJOR*/
    case ABS_MT_WIDTH_MAJOR:/*AXIS_TOUCH_MAJOR*/
    case ABS_MT_TOUCH_MAJOR:return MotionEvent::AXIS_TOUCH_MAJOR;
    case ABS_MT_WIDTH_MINOR:/*AXIS_TOUCH_MINOR*/
    case ABS_MT_TOUCH_MINOR:return MotionEvent::AXIS_TOUCH_MINOR;
    case ABS_MT_TOOL_X:return MotionEvent::AXIS_TOOL_MAJOR;
    case ABS_MT_TOOL_Y:return MotionEvent::AXIS_TOOL_MINOR;
    case ABS_MT_ORIENTATION:return MotionEvent::AXIS_ORIENTATION;
    //case ABS_TILT_X: return MotionEvent::AXIS_TILT_X;
    //case ABS_TILT_Y: return MotionEvent::AXIS_TILT_Y;
    case ABS_VOLUME: return MotionEvent::AXIS_VSCROLL;
    case ABS_HAT0X : return MotionEvent::AXIS_HSCROLL;
    case ABS_HAT0Y : return MotionEvent::AXIS_VSCROLL;
    case ABS_WHEEL:/*REL_WHEEL*/ return MotionEvent::AXIS_WHEEL;
    default:return  -1; 
    }
}

static int toMotionToolType(int value){
    switch(value){
    case BTN_TOOL_RUBBER: return MotionEvent::TOOL_TYPE_ERASER;
    case BTN_TOOL_PEN   :
    case BTN_TOOL_BRUSH :
    case BTN_TOOL_AIRBRUSH:
    case BTN_TOOL_PENCIL: return MotionEvent::TOOL_TYPE_STYLUS;
    case BTN_TOOL_FINGER: return MotionEvent::TOOL_TYPE_FINGER;
    case BTN_TOOL_MOUSE : return MotionEvent::TOOL_TYPE_MOUSE;
    case BTN_TOOL_LENS  : return MotionEvent::TOOL_TYPE_UNKNOWN;
    default  :return MotionEvent::TOOL_TYPE_UNKNOWN;
    }
}

/*Android use 0->PointerCount as PointerID
 *other PointerID will caused many crashes */

void TouchDevice::setAxisValue(int32_t raw_axis,int32_t value,bool isRelative){
    const int rotation = WindowManager::getInstance().getDefaultDisplay().getRotation();
    /* Runtime MT detection: absBitMask is unreliable on many real devices, so
     * tag the device as MT the moment it sends any ABS_MT_* axis. */
    if (raw_axis >= ABS_MT_SLOT && raw_axis <= ABS_MT_TOOL_Y) mIsMt = true;
    int axis = ABS2AXIS(raw_axis);
    int tmp;
    // Single-touch axes (ABS_X/Y/Z) force index 0 and disable MT, ahead of the
    // rotation/scale write below so it targets mRawCoords[0]. Don't markBit here
    // — single-touch bit0 is owned by BTN_TOUCH (set on down, cleared on up).
    if (raw_axis == ABS_X || raw_axis == ABS_Y || raw_axis == ABS_Z) {
        mSlotID = mTrackID = 0;
        mCurrentIndex = 0;
        if (mSlot2Index[0] == -1) mSlot2Index[0] = 0;
        mIsMt = false; // single-touch axes ⇒ not MT
        mDeviceClasses &= ~INPUT_DEVICE_CLASS_TOUCH_MT;
    }
    if (mCurrentIndex < 0) mCurrentIndex = 0; // defensive: axis event before any slot/tracking
    switch(axis){
    case MotionEvent::AXIS_X:
        switch(rotation){
        case Display::ROTATION_0  : value -= mMinX ; break;
        case Display::ROTATION_90 : axis = MotionEvent::AXIS_Y; value -= mMinX; break; /*value=value;*/
        case Display::ROTATION_180: value= mMaxX - value; break;
        case Display::ROTATION_270: axis = MotionEvent::AXIS_Y; value = mMaxX - value; break;//tested
        }

        if(mInvertX)value = mMaxX - mMinX - value;
        if(mSwitchXY){
            value = (value * mScreenWidth)/mTPHeight;
            axis= (rotation==Display::ROTATION_90 ||rotation==Display::ROTATION_270)?MotionEvent::AXIS_X:MotionEvent::AXIS_Y;
        }else if(mScreenWidth != mTPWidth){
            value = (value * mScreenWidth)/mTPWidth;
        }
        mRawCoords[mCurrentIndex].setAxisValue(axis,value);
        break;
    case MotionEvent::AXIS_Y:
        switch(rotation){
        case Display::ROTATION_0  : value -= mMinY; break;
        case Display::ROTATION_90 : axis = MotionEvent::AXIS_X; value = mMaxY - value; break;
        case Display::ROTATION_180: value= mMaxY - value; break;
        case Display::ROTATION_270: axis = MotionEvent::AXIS_X; value -= mMinY ; break;
        }

        if(mInvertY)value = mMaxY - mMinY - value;
        if(mSwitchXY){
            value = (value * mScreenHeight)/mTPWidth;
            axis= (rotation==Display::ROTATION_90 ||rotation==Display::ROTATION_270)?MotionEvent::AXIS_Y:MotionEvent::AXIS_X;
        }else{
            value = (value * mScreenHeight)/mTPHeight;
        }mRawCoords[mCurrentIndex].setAxisValue(axis,value);
        break;
    case MotionEvent::AXIS_PRESSURE:
        if (value < mPthresMin) {
            /* pthres lift: below-threshold pressure is contact-lost even
             * when no BTN_TOUCH=0 / TRACKING_ID=-1 ever follows (off-sensor
             * slide reported as pressure decay). Same state change the
             * BTN_TOUCH=0 path makes; the UP is emitted at the next
             * SYN_REPORT carrying this pointer's last x/y (mRawCoords is
             * slot-fixed and keeps them). Release pressure forced to 0 —
             * "a release is always pressure 0" (tslib pthres contract). */
            LOGD("pthres lift: index=%d pressure=%d < pmin=%d",
                 mCurrentIndex, value, mPthresMin);
            mRawCoords[mCurrentIndex].setAxisValue(axis, 0.f);
            mCurrBits.clearBit(mCurrentIndex);
            mFingerLifted = true;   // a fixed TRACKING_ID must not re-mark it
            mBtnTouchDown = false;  // cancel the deferred single-touch mark
            if (mCurrBits.count() == 0)
                mButtonState &= ~MotionEvent::BUTTON_PRIMARY;
            break;
        }
        tmp = std::max(mPressureMax - mPressureMin,1);
        mRawCoords[mCurrentIndex].setAxisValue(axis,float(value - mPressureMin)/tmp);
        break;
    default:
        mRawCoords[mCurrentIndex].setAxisValue(axis,value);break;
    }/*endof switch(axis)*/
#if 0
    ui::Transform t;
    uint32_t flags =0;
    if (mInvertX) flags |= ui::Transform::FLIP_H;  // 水平翻转
    if (mInvertY) flags |= ui::Transform::FLIP_V;  // 垂直翻转
    switch (rotation) {
    case Display::ROTATION_0:   break;
    case Display::ROTATION_90:  flags|= ui::Transform::ROT_90;  break;
    case Display::ROTATION_180: flags|= ui::Transform::ROT_180; break;
    case Display::ROTATION_270: flags|= ui::Transform::ROT_270; break;
    }
    t.set(flags, float(mScreenWidth) / mTPWidth,float(mScreenHeight) / mTPHeight);
    const std::array<float, 9> rowMajor{t[0][0], t[1][0], t[2][0],
                                  t[0][1], t[1][1], t[2][1],
                                  t[0][2], t[1][2], t[2][2]};
    MotionEvent*mv=MotionEvent::obtain(0,0,0,800,480,0,0,0,0,0,0,0,0,0);
    LOGD("xy=%.f,%.f",mv->getX(),mv->getY());
    mv->applyTransform(rowMajor);
    LOGD("xy=%.f,%.f",mv->getX(),mv->getY());
#endif
    switch(raw_axis){
    case ABS_MT_POSITION_X:
    case ABS_MT_POSITION_Y:
        break;
    case ABS_MT_SLOT:
        /* Type-B: select current slot. The active index is resolved when the
         * matching TRACKING_ID arrives, or reused if the slot is already active. */
        mTypeB = true;
        mSlotID = value;
        mCurrentIndex = (mSlotID >= 0 && mSlotID < MAX_POINTERS) ? mSlot2Index[mSlotID] : -1;
        break;
    case ABS_MT_TRACKING_ID:
        /* TRACKING_ID is only a mapping key — unique within one touch lifecycle,
         * no encoding rule (not 0-based, not small, not monotonic). TypeA maps it
         * directly to a stable compact index; TypeB maps slot→index (TRACKING_ID
         * just marks the slot active/inactive). */
        mTrackID = value;
        if (!mTypeB) {
            /* TypeA: TRACKING_ID → stable index, kept across frames (not reset).
             * Same finger always lands on the same index, so POINTER_UP carries
             * the right coords. */
            if (value != -1) {
                int index = mTrackId2Index.get(value, -1);
                if (index < 0) {
                    index = BitSet32::firstUnmarkedBit(mCurrBits.value | mLastBits.value);
                    if (index >= MAX_POINTERS) {
                        LOGE("TRACKING_ID %d: no free pointer slot (>= %d) — letting it crash",
                             value, MAX_POINTERS);
                        index = 0;
                    }
                    mTrackId2Index.put(value, index);
                    mRawProps[index].clear();
                    mRawCoords[index].clear();
                    mRawProps[index].id = index;
                    mRawProps[index].toolType = mPendingToolType;
                }
                if (mFingerLifted) {
                    /* Non-standard MT up (XLIB): BTN_TOUCH=0 already lifted the
                     * finger, but a fixed TRACKING_ID follows — don't let it
                     * revive the finger (would turn ACTION_UP into ACTION_MOVE). */
                    mFingerLifted = false;
                    mCurrentIndex = -1;
                } else {
                    mCurrentIndex = index;
                    mCurrBits.markBit(index);
                }
            } else {
                /* TypeA -1: some non-standard drivers (no ABS_MT_SLOT) still use
                 * TRACKING_ID=-1 to signal release. Lift the finger currently in
                 * mCurrentIndex. Standard TypeA lift (finger absent next frame)
                 * is detected by mLastBits vs mCurrBits at SYN_REPORT. */
                if (mCurrentIndex >= 0) mCurrBits.clearBit(mCurrentIndex);
                mCurrentIndex = -1;
            }
            break;
        }
        /* TypeB: TRACKING_ID follows ABS_MT_SLOT; index resolved via slot. */
        if (value != -1) {
            const int slot = mSlotID;
            if (slot >= 0 && slot < MAX_POINTERS && mSlot2Index[slot] == -1) {
                int index = BitSet32::firstUnmarkedBit(mCurrBits.value);
                if (index >= MAX_POINTERS) {
                    LOGE("TRACKING_ID %d: no free pointer slot (>= %d) — letting it crash",
                         value, MAX_POINTERS);
                    index = 0;
                }
                mSlot2Index[slot] = index;
                mCurrBits.markBit(index);
                mRawProps[index].clear();
                mRawCoords[index].clear();
                mRawProps[index].id = index;
                mRawProps[index].toolType = mPendingToolType;
                mCurrentIndex = index;
            } else if (slot >= 0 && slot < MAX_POINTERS) {
                mCurrentIndex = mSlot2Index[slot]; // already active
            }
        } else { /* pointer up */
            const int slot = mSlotID;
            if (slot >= 0 && slot < MAX_POINTERS) {
                int index = mSlot2Index[slot];
                if (index >= 0) {
                    mCurrBits.clearBit(index);
                    mSlot2Index[slot] = -1;
                }
            }
            mCurrentIndex = -1;
        }
        break;
    case ABS_MT_TOOL_TYPE:
        mPendingToolType = toMotionToolType(value);
        if (mCurrentIndex >= 0) mRawProps[mCurrentIndex].toolType = mPendingToolType;
        break;
    default:break;
    }
}

int32_t TouchDevice::isValidEvent(int32_t type,int32_t code,int32_t value){
    return (type==EV_ABS)||(type==EV_SYN)||(type==EV_KEY)||(type==EV_MSC);
}

int32_t TouchDevice::getActionByBits(int& changedIndex){
    const uint32_t diffBits = mLastBits.value^mCurrBits.value;
    changedIndex = diffBits?BitSet32::firstMarkedBit(diffBits):-1;
    /* No override: single-touch naturally yields changedIndex=0 because
     * firstMarkedBit({bit0})==0; the (!TOUCH_MT) override wrongly zeroed
     * multi-pointer's index when the device wasn't tagged TOUCH_MT. */
    if(mLastBits.count()==mCurrBits.count()){
        return MotionEvent::ACTION_MOVE;
    }else if(mLastBits.count()<mCurrBits.count()){
        return mCurrBits.count()>1?MotionEvent::ACTION_POINTER_DOWN:MotionEvent::ACTION_DOWN;
    }else if(mLastBits.count()>mCurrBits.count()){
        return mCurrBits.count()>0?MotionEvent::ACTION_POINTER_UP:MotionEvent::ACTION_UP;
    }else{
        if(mLastBits.count()&&(mCurrBits.count()==0))return MotionEvent::ACTION_UP;
    }
    return MotionEvent::ACTION_MOVE;
}

static std::string printEvent(MotionEvent*e){
    std::ostringstream oss;
    oss<<*e;
    return oss.str(); 
}

int32_t TouchDevice::putEvent(long sec,long usec,int32_t type,int32_t code,int32_t value){
    int pointerCount,pointerIndex,changedIndex,action;
    MotionEvent*lastEvent = nullptr;
    if(!isValidEvent(type,code,value))return -1;
    //LOGV("%lu:%04u %d,%d,%d",sec,usec,type,code,value);
    switch(type){
    case EV_KEY:
        switch(code){
        case BTN_TOUCH ://case BTN_STYLUS:
            mActionButton = MotionEvent::BUTTON_PRIMARY;
            mMoveTime = sec * 1000 + usec/1000;
            if(value){
                mButtonState = MotionEvent::BUTTON_PRIMARY;
                /* Defer markBit to SYN_REPORT: BTN_TOUCH often arrives BEFORE
                 * any ABS_MT_* axis, so mIsMt isn't known yet. Marking now
                 * would steal index0 on MT devices where the real finger is
                 * identified later by TRACKING_ID. */
                mBtnTouchDown = true;
                mFingerLifted = false;
                mDownTime = mMoveTime;
                mCurrentIndex = 0;
            }else {
                mButtonState &= ~MotionEvent::BUTTON_PRIMARY;
                /* Lift the finger. KEEP mSlot2Index[0]: non-standard MT sends a
                 * fixed TRACKING_ID again on up, which must NOT re-allocate. */
                mCurrBits.clearBit(0);
                mFingerLifted = true;  // suppress TRACKING_ID re-mark until next BTN_TOUCH down
                mCurrentIndex = 0;
            }
            break;
        case BTN_LEFT:/*MouseLeft*/
            mActionButton = MotionEvent::BUTTON_PRIMARY;
            if(value) mButtonState|=MotionEvent::BUTTON_PRIMARY;
            else mButtonState &= ~MotionEvent::BUTTON_PRIMARY;
            break;
        case BTN_RIGHT://Mouse Right*/
            mActionButton = MotionEvent::BUTTON_SECONDARY;
            if(value) mButtonState|=MotionEvent::BUTTON_SECONDARY;
            else mButtonState &= ~MotionEvent::BUTTON_SECONDARY;
            break;
        case BTN_MIDDLE:/*Mouse Middle*/
            mActionButton = MotionEvent::BUTTON_TERTIARY;
            if(value) mButtonState|=MotionEvent::BUTTON_TERTIARY;
            else mButtonState &= ~MotionEvent::BUTTON_TERTIARY;
            break;
        case BTN_SIDE:
        case BTN_BACK:
            mActionButton = MotionEvent::BUTTON_BACK;
            if(value) mButtonState|=MotionEvent::BUTTON_BACK;
            else mButtonState &= ~MotionEvent::BUTTON_BACK;
            break;
        case BTN_EXTRA:
        case BTN_FORWARD:
            mActionButton = MotionEvent::BUTTON_FORWARD;
            if(value) mButtonState|=MotionEvent::BUTTON_FORWARD;
            else mButtonState &= ~MotionEvent::BUTTON_FORWARD;
            break;
        case BTN_STYLUS:
            mActionButton = MotionEvent::BUTTON_SECONDARY;
            if(value) mButtonState|=MotionEvent::BUTTON_SECONDARY;
            else mButtonState &= ~MotionEvent::BUTTON_SECONDARY;
            break;
        case BTN_STYLUS2:
            mActionButton = MotionEvent::BUTTON_TERTIARY;
            if(value) mButtonState|=MotionEvent::BUTTON_TERTIARY;
            else mButtonState &= ~MotionEvent::BUTTON_TERTIARY;
            break;
#ifdef BTN_STYLUS3
        case BTN_STYLUS3:
            mActionButton = MotionEvent::BUTTON_STYLUS_PRIMARY;
            if(value) mButtonState|=MotionEvent::BUTTON_STYLUS_PRIMARY;
            else mButtonState &= ~MotionEvent::BUTTON_STYLUS_PRIMARY;
            break;
#endif
        case BTN_TOOL_FINGER:
        case BTN_TOOL_PEN:
        case BTN_TOOL_RUBBER:
        case BTN_TOOL_BRUSH:
        case BTN_TOOL_PENCIL:
            mPendingToolType = toMotionToolType(code);
            if(mCurrentIndex>=0) mRawProps[mCurrentIndex].toolType = mPendingToolType;
            break;
        default:
            if((code<BTN_MOUSE)||(code>BTN_GEAR_UP)){
                KeyEvent*keyEvent = KeyEvent::obtain(mDownTime,(1000LL*sec+usec/1000),
                    (value?KeyEvent::ACTION_DOWN:KeyEvent::ACTION_UP)/*action*/, code/*KeyCode*/,0/*repeat*/,
                    globalMetaState(),getId()/*deviceId*/,code/*scancode*/,0/*flags*/,getSources(),0/*displayid*/);
                LOGD("RECV KEY %d %s",code,(value?"down":"up"));
                mEvents.push_back(keyEvent);
            }
        }break;
    case EV_ABS:
        if (((code>=ABS_X) && (code<=ABS_Z)) || ((code >= ABS_MT_SLOT) && (code <= ABS_MT_TOOL_Y))) {
            setAxisValue(code, value, false);
        }break;
    case EV_REL:
        if( (code >= REL_X) && (code <= REL_Z) ){
            setAxisValue(code,value,true);
        }break;
    case EV_SYN:
        if((code != SYN_REPORT) && (code != SYN_MT_REPORT))break;

        /* TypeA: SYN_MT_REPORT ends one pointer segment; advance the virtual
         * slot so the next TRACKING_ID/axes allocate a fresh index. TypeB (slot
         * protocol) never sends SYN_MT_REPORT; single-touch (TOUCH_MT cleared)
         * never reaches an MT report either. */
        if(code == SYN_MT_REPORT) {
            /* Some legacy single-touch drivers emit empty SYN_MT_REPORT
             * records after BTN_TOUCH=0. They have no ABS_MT_* axes and must
             * not switch the single-touch state machine into Type-A mode. */
            if(!mIsMt)break;
            mSawSynMtReport = true; // any SYN_MT_REPORT ⇒ TypeA device
            if(!mTypeB) mSlotID++; // TypeA virtual slot for the next segment
            break; // don't emit until SYN_REPORT
        }

        /* SYN_REPORT: collect active pointers into a compact 0-based array and
         * emit. activeBits = last|curr so UP/POINTER_UP events still carry the
         * lifted pointer's last-known coords — mRawCoords[index] is slot-fixed
         * and never erased/repacked (S3/S4 root fix; replaces the old backup). */
        {
            /* Deferred BTN_TOUCH finger: only mark bit0 if NO finger was built
             * this frame (mCurrBits empty). On real MT devices TRACKING_ID
             * builds the finger; on non-standard "MT" drivers that emit
             * ABS_MT_POSITION/PRESSURE but no usable TRACKING_ID (XLIB,
             * MTASST, MTASST3), mCurrBits stays empty so BTN_TOUCH owns bit0. */
            if(mBtnTouchDown && mCurrBits.count()==0){
                mSlotID = 0;
                mSlot2Index[0] = 0;
                mCurrBits.markBit(0);
                mRawProps[0].clear();
                mRawProps[0].id = 0;
                mRawProps[0].toolType = mPendingToolType;
                /* Don't clear mRawCoords[0]: POSITION/PRESSURE axes for this finger
                 * may already be written (they arrive before BTN_TOUCH in non-standard
                 * sequences). mRawCoords is ctor-cleared and filled per-axis. */
            }
            mBtnTouchDown = false;
            const uint32_t activeBits = mLastBits.value | mCurrBits.value;
            PointerCoords outCoords[MAX_POINTERS];
            PointerProperties outProps[MAX_POINTERS];
            int index2pointer[MAX_POINTERS];
            for(int i=0;i<MAX_POINTERS;i++) index2pointer[i]=-1;
            pointerCount = 0;
            for(uint32_t bits = activeBits; bits; ) {
                const int idx = BitSet32::clearFirstMarkedBit(bits); // ascending index
                outCoords[pointerCount] = mRawCoords[idx];
                outProps[pointerCount]  = mRawProps[idx];
                outProps[pointerCount].id = pointerCount; // pointerId = compact position (CDROID convention), not internal index
                index2pointer[idx] = pointerCount;
                pointerCount++;
            }

            action = getActionByBits(changedIndex);
            /* For MOVE (changedIndex<0, no bit change) the action index follows
             * the last-active pointer (mCurrentIndex), matching the old
             * mTrack2Slot.indexOfValue(mSlotID) behaviour. */
            const int actIdx = (changedIndex>=0) ? changedIndex : mCurrentIndex;
            pointerIndex = (actIdx>=0 && actIdx<MAX_POINTERS && index2pointer[actIdx]>=0)
                           ? index2pointer[actIdx] : 0;

            mMoveTime = (sec * 1000LL + usec/1000);
            // mEvents holds both MotionEvent* and KeyEvent*; guard the downcast.
            InputEvent* back = (mEvents.size() > 1) ? mEvents.back() : nullptr;
            lastEvent = (back && back->getType() == InputEvent::INPUT_EVENT_TYPE_MOTION)
                        ? static_cast<MotionEvent*>(back) : nullptr;

            if(pointerCount==0) {
                /* No active pointers (key-only / post-release frame). Still
                 * advance bit state so stale mLastBits doesn't bleed forward. */
                mLastBits.value = mCurrBits.value;
                if(!mTypeB && mSawSynMtReport) {
                    mCurrBits.clear();
                    for(int i=0;i<MAX_POINTERS;i++) mSlot2Index[i]=-1;
                    mSlotID = 0;
                }
                mFingerLifted = false;  // mFingerLifted is per-frame (BTN_TOUCH=0 only)
                break;
            }

            if(lastEvent && (lastEvent->getActionMasked() == MotionEvent::ACTION_MOVE) && (action == MotionEvent::ACTION_MOVE) && (mMoveTime - lastEvent->getEventTime()<100)){
                auto lastTime = lastEvent->getDownTime();
                lastEvent->addSample(mMoveTime, outCoords);
                LOGV("eventdur=%d %s",int(mMoveTime-lastTime),printEvent(lastEvent).c_str());
            }else {
                if(action==MotionEvent::ACTION_DOWN){
                    int keyFlags;
                    if(mVirtualScanCode){
                        KeyEvent*k = KeyEvent::obtain(mMoveTime,mMoveTime,KeyEvent::ACTION_UP,mVirtualKeyCode,0/*repeat*/,globalMetaState(),
                            getId()/*deviceId*/,mVirtualScanCode,0/*flags*/,getSources(),mDisplayId);
                        // Ownership transfers to mEvents (drained by
                        // InputEventSource). The old recycle() here put the
                        // SAME pointer into the global pool while mEvents
                        // still owned it: re-obtain on the reader thread
                        // created two owners, and pool-cap deletes left
                        // mEvents dangling (pool x callback audit, UAF #1).
                        mEvents.push_back(k);
                        LOGD("mVirtualKey=%d/%d ACTION_UP",mVirtualScanCode,mVirtualKeyCode);
                    }
                    mVirtualScanCode = findVirtualKeyHit(outCoords[0].getX(),outCoords[0].getY());
                    if(mVirtualScanCode){
                        if((mKeyMap==nullptr)||mKeyMap->mapKey(mVirtualScanCode/*scancode*/,0,&mVirtualKeyCode/*keycode*/,(uint32_t*)&keyFlags)){
                            mVirtualKeyCode = mVirtualScanCode;/*mapKey failed or no map specified*/
                        }
                        KeyEvent*k = KeyEvent::obtain(mDownTime,mMoveTime,KeyEvent::ACTION_DOWN,mVirtualKeyCode,0/*repeat*/,globalMetaState(),
                            getId()/*deviceId*/,mVirtualScanCode,0/*flags*/,getSources(),mDisplayId);
                        // Same as above: mEvents owns it — no recycle.
                        mEvents.push_back(k);
                        LOGD("mVirtualKey=%d/%d ACTION_DOWN %p",mVirtualScanCode,mVirtualKeyCode,k);
                    }
                }
                if(mVirtualScanCode==0){
                    mEvent = MotionEvent::obtain(mDownTime , mMoveTime , action , pointerCount, outProps, outCoords, globalMetaState(),mButtonState,
                         0,0/*x/yPrecision*/,getId()/*deviceId*/, 0/*edgeFlags*/, getSources(),mDisplayId, 0/*flags*/,0/*classification*/);
                    LOGV_IF(action != MotionEvent::ACTION_MOVE,"mask = %08x,%08x (%.f,%.f)\n%s",mLastBits.value,mCurrBits.value,
                         outCoords[0].getX(),outCoords[0].getY(),printEvent(mEvent).c_str());
                    mEvent->setActionButton(mActionButton);
                    mEvent->setAction(action|(pointerIndex<<MotionEvent::ACTION_POINTER_INDEX_SHIFT));

                    MotionEvent*e = MotionEvent::obtain(*mEvent);
                    mEvents.push_back(e);
                    mEvent->recycle();
                }
                if((action==MotionEvent::ACTION_UP)&&mVirtualScanCode){
                    KeyEvent*k=KeyEvent::obtain(mDownTime,mMoveTime,KeyEvent::ACTION_UP,mVirtualKeyCode,0/*repeat*/,globalMetaState(),
                            getId()/*deviceId*/,mVirtualScanCode,0/*flags*/,getSources(),mDisplayId);
                    // mEvents owns it — no recycle (audit UAF #1).
                    mEvents.push_back(k);
                    LOGD("mVirtualKey=%d/%d ACTION_UP %p",mVirtualKeyCode,mVirtualKeyCode,k);
                    mVirtualKeyCode=mVirtualScanCode=0;
                }
            }
            mLastAction = action;
            mLastEventTime = SystemClock::uptimeMillis();
            mLastEventPos.set(outCoords[0].getX(),outCoords[0].getY());
            mLastBits.value = mCurrBits.value;
            /* TypeA only: every SYN_REPORT rebuilds pointers from scratch (no
             * slot persistence). TypeB keeps slot state across frames;
             * single-touch (TOUCH_MT cleared) keeps bit 0 across the MOVE seq. */
            if(!mTypeB && mSawSynMtReport) {
                mCurrBits.clear();
                for(int i=0;i<MAX_POINTERS;i++) mSlot2Index[i]=-1;
                mSlotID = 0;
            }
            mFingerLifted = false;  // mFingerLifted is per-frame (BTN_TOUCH=0 only)
        }
        break;/*caseof EV_SYN*/
    }
    return 0;
}

int32_t TouchDevice::checkPointEdges(Point&pt)const{
#define EDGESIZE 8
    int edges=0;//1 LEFT,2 TOP,4 RIGHT,8 BOTTOM
    const int rotation = WindowManager::getInstance().getDefaultDisplay().getRotation();
    if(rotation==Display::ROTATION_0||rotation==Display::ROTATION_180){
        const bool invert =rotation==Display::ROTATION_180;
        if(pt.x < EDGESIZE) edges|=invert?4:1;
        if(pt.y < EDGESIZE) edges|=invert?8:2;
        if(pt.x > mScreenWidth - EDGESIZE) edges|=invert?1:4;
        if(pt.y > mScreenHeight - EDGESIZE) edges|=invert?2:8;
    }else{/*Display::ROTATION_90 Display::ROTATION_270*/
        const bool invert =rotation==Display::ROTATION_90;
        if(pt.x < EDGESIZE) edges|=invert?1:4;
        if(pt.y < EDGESIZE) edges|=invert?2:8;
        if(pt.x > mScreenHeight - EDGESIZE) edges|=invert?4:1;
        if(pt.y > mScreenWidth - EDGESIZE) edges|=invert?8:2;
    }
    return edges;
}

int32_t TouchDevice::findVirtualKeyHit(int32_t x,int32_t y)const{
    for (const VirtualKeyDefinition& vk:mVirtualKeyDefs) {
        if ((x >= vk.centerX-vk.width/2)&&(x<vk.centerX+vk.width/2)
                &&(y>=vk.centerY-vk.height/2)&&(y<vk.centerY+vk.height/2)) {
             LOGD("VirtualKeys: Hit test (%d, %d): scanCode=%d,center(%d,%d) size(%d,%d)",
                x, y,vk.scanCode, vk.centerX, vk.centerY, vk.width,vk.height);
            return vk.scanCode;
        }
    }
    return 0;
}

/////////////////////////////////////////////////////////////////////////////////////////////////////////

MouseDevice::MouseDevice(int32_t fd):InputDevice(fd){
    mX = mY = mZ = 0;
    mDX= mDY= mDZ= 0;
    memset(mButtonStates,0,sizeof(mButtonStates));
#define ISRANGEVALID(range) (range&&(range->max-range->min))
    mPendingAction = MotionEvent::ACTION_MOVE;
    std::vector<InputDeviceInfo::MotionRange>&axesRange = mDeviceInfo.getMotionRanges();
    for(int i=0;i<axesRange.size();i++){
        InputDeviceInfo::MotionRange&range=axesRange.at(i);
        const int axis = ABS2AXIS(range.axis);
        if(axis>=0)range.axis = axis;
        range = axesRange.at(i);
    }
    InputDeviceInfo::MotionRange*rangeX = mDeviceInfo.getMotionRange(MotionEvent::AXIS_X,0);
    Display display =  WindowManager::getInstance().getDefaultDisplay();
    mTPWidth  = ISRANGEVALID(rangeX) ? (rangeX->max-rangeX->min) : mScreenWidth;
    mMinX = ISRANGEVALID(rangeX) ? rangeX->min : 0;
    mMaxX = ISRANGEVALID(rangeX) ? rangeX->max : mScreenWidth;

    InputDeviceInfo::MotionRange*rangeY = mDeviceInfo.getMotionRange(MotionEvent::AXIS_Y,0);
    mTPHeight = ISRANGEVALID(rangeY) ? (rangeY->max-rangeY->min) : mScreenHeight;
    mMinY = ISRANGEVALID(rangeY) ? rangeY->min : 0;
    mMaxY = ISRANGEVALID(rangeY) ? rangeY->max : mScreenHeight;
}

int32_t MouseDevice::isValidEvent(int32_t type,int32_t code,int32_t value){
    return (type==EV_REL)||(type==EV_ABS)||(type==EV_SYN)||(type==EV_KEY);
}

int32_t MouseDevice::ABS2AXIS(int32_t absaxis){
    switch(absaxis){
    case ABS_X:/*REL_X*/ return MotionEvent::AXIS_X;
    case ABS_Y:/*REL_Y*/ return MotionEvent::AXIS_Y;
    case ABS_Z:/*REL_Z*/ return MotionEvent::AXIS_Z;

    case ABS_RX:/*REL_RX*/return MotionEvent::AXIS_RX;
    case ABS_RY:/*REL_RY*/return MotionEvent::AXIS_RY;
    case ABS_RZ:/*REL_RZ*/return MotionEvent::AXIS_RZ;

    case ABS_TOOL_WIDTH:/*AXIS_TOUCH_MAJOR*/
    case ABS_MT_WIDTH_MAJOR:/*AXIS_TOUCH_MAJOR*/
    case ABS_MT_TOUCH_MAJOR:return MotionEvent::AXIS_TOUCH_MAJOR;
    case ABS_MT_WIDTH_MINOR:/*AXIS_TOUCH_MINOR*/
    case ABS_MT_TOUCH_MINOR:return MotionEvent::AXIS_TOUCH_MINOR;
    case ABS_MT_TOOL_X:return MotionEvent::AXIS_TOOL_MAJOR;
    case ABS_MT_TOOL_Y:return MotionEvent::AXIS_TOOL_MINOR;
    case ABS_MT_ORIENTATION:return MotionEvent::AXIS_ORIENTATION;
    //case ABS_TILT_X: return MotionEvent::AXIS_TILT_X;
    //case ABS_TILT_Y: return MotionEvent::AXIS_TILT_Y;
    case ABS_VOLUME: return MotionEvent::AXIS_VSCROLL;
    case ABS_HAT0X : return MotionEvent::AXIS_HSCROLL;
    case ABS_HAT0Y : return MotionEvent::AXIS_VSCROLL;
    case REL_WHEEL_HI_RES:
    case REL_WHEEL:/*REL_WHEEL*/ return MotionEvent::AXIS_VSCROLL;
    case REL_HWHEEL_HI_RES:
    case REL_HWHEEL:return MotionEvent::AXIS_HSCROLL;
    default:return  -1;
    }
}

void MouseDevice::setAxisValue(int32_t raw_axis,int32_t value,bool isRelative){
    const int rotation = WindowManager::getInstance().getDefaultDisplay().getRotation();
    int axis = ABS2AXIS(raw_axis);
    const bool isABS= mDeviceInfo.getMotionRanges().size()>=2;
    if(axis== MotionEvent::AXIS_X){
        switch(rotation){
        case Display::ROTATION_0  : value -= mMinX ; break;
        case Display::ROTATION_90 : axis = MotionEvent::AXIS_Y; value -= mMinX; break;
        case Display::ROTATION_180: value= mMaxX - value; break;
        case Display::ROTATION_270: axis = MotionEvent::AXIS_Y; value = mMaxX - value; break;//tested
        }

        //if(mInvertX)value = mMaxX - mMinX - value;
        if(0/*mSwitchXY*/){
            value = (value * mScreenWidth)/mTPHeight;
            axis= (rotation==Display::ROTATION_90 ||rotation==Display::ROTATION_270)?MotionEvent::AXIS_X:MotionEvent::AXIS_Y;
        }else if(mScreenWidth != mTPWidth){
            value = (value * mScreenWidth)/mTPWidth;
        }
        mX += (value - mDX);
        mDX = value;
        mPointerCoord.setAxisValue(axis,mX);
    }else if(axis == MotionEvent::AXIS_Y){
        switch(rotation){
        case Display::ROTATION_0  : value -= mMinY; break;
        case Display::ROTATION_90 : axis = MotionEvent::AXIS_X; value = mMaxY - value; break;
        case Display::ROTATION_180: value= mMaxY - value; break;
        case Display::ROTATION_270: axis = MotionEvent::AXIS_X; value -= mMinY ; break;
        }

        //if(mInvertY)value = mMaxY - mMinY - value;
        if(0/*mSwitchXY*/){
            value = (value * mScreenHeight)/mTPWidth;
            axis= (rotation==Display::ROTATION_90 ||rotation==Display::ROTATION_270)?MotionEvent::AXIS_Y:MotionEvent::AXIS_X;
        }else{
            value = (value * mScreenHeight)/mTPHeight;
        }
        mY += (value - mDY);
        mDY= value;
        mPointerCoord.setAxisValue(axis,mDY);
    }else if( axis == MotionEvent::AXIS_WHEEL || axis == MotionEvent::AXIS_VSCROLL ){
        mZ += (value - mDZ);
        mDZ= value;
        mPointerCoord.setAxisValue(axis,mZ);
    }
}

int32_t MouseDevice::putEvent(long sec,long usec,int32_t type,int32_t code,int32_t value){
    if(!isValidEvent(type,code,value))return -1;
    switch(type){
    case EV_KEY:
        switch (code) {
        case BTN_LEFT:
        case BTN_TOUCH: /* touchpads may present as BTN_TOUCH */
            mActionButton = MotionEvent::BUTTON_PRIMARY;
            if (value) {
                mMoveTime = mDownTime = sec * 1000 + usec/1000;
                mButtonState |= MotionEvent::BUTTON_PRIMARY;
                mPendingAction = MotionEvent::ACTION_DOWN;
            } else {
                mMoveTime = sec * 1000 + usec/1000;
                mButtonState &= ~MotionEvent::BUTTON_PRIMARY;
                mPendingAction = MotionEvent::ACTION_UP;
            }
            break;
        case BTN_RIGHT:
        case BTN_0: /* legacy */
        case BTN_STYLUS2:
            mActionButton = MotionEvent::BUTTON_SECONDARY;
            if (value) {
                mMoveTime = mDownTime = sec * 1000 + usec/1000;
                mButtonState |= MotionEvent::BUTTON_SECONDARY;
                mPendingAction = MotionEvent::ACTION_DOWN;
            } else {
                mMoveTime = sec * 1000 + usec/1000;
                mButtonState &= ~MotionEvent::BUTTON_SECONDARY;
                mPendingAction = MotionEvent::ACTION_UP;
            }
            break;
        case BTN_MIDDLE:
            mActionButton = MotionEvent::BUTTON_TERTIARY;
            if (value) {
                mMoveTime = mDownTime = sec * 1000 + usec/1000;
                mButtonState |= MotionEvent::BUTTON_TERTIARY;
                mPendingAction = MotionEvent::ACTION_DOWN;
            } else {
                mMoveTime = sec * 1000 + usec/1000;
                mButtonState &= ~MotionEvent::BUTTON_TERTIARY;
                mPendingAction = MotionEvent::ACTION_UP;
            }
            break;
        case BTN_SIDE:
        case BTN_BACK:
            mActionButton = MotionEvent::BUTTON_BACK;
            if (value) {
                mMoveTime = mDownTime = sec * 1000 + usec/1000;
                mButtonState |= MotionEvent::BUTTON_BACK;
                mPendingAction = MotionEvent::ACTION_DOWN;
            } else {
                mMoveTime = sec * 1000 + usec/1000;
                mButtonState &= ~MotionEvent::BUTTON_BACK;
                mPendingAction = MotionEvent::ACTION_UP;
            }
            break;
        case BTN_EXTRA:
        case BTN_FORWARD:
            mActionButton = MotionEvent::BUTTON_FORWARD;
            if (value) {
                mMoveTime = mDownTime = sec * 1000 + usec/1000;
                mButtonState |= MotionEvent::BUTTON_FORWARD;
                mPendingAction = MotionEvent::ACTION_DOWN;
            } else {
                mMoveTime = sec * 1000 + usec/1000;
                mButtonState &= ~MotionEvent::BUTTON_FORWARD;
                mPendingAction = MotionEvent::ACTION_UP;
            }
            break;
        default:
            break;
        }
        break;
    case EV_REL:
    case EV_ABS:
        setAxisValue(code,value,type==EV_ABS);
        mMoveTime = sec * 1000 + usec/1000;
        break;
    case EV_SYN:
        if(code == SYN_REPORT) {
            MotionEvent*lastEvent = (mEvents.size() > 1) ? (MotionEvent*)mEvents.back() : nullptr;
            if(mPendingAction==MotionEvent::ACTION_DOWN){
                mDownTime = mMoveTime;
            }
            if(mPointerCoord.getAxisValue(MotionEvent::AXIS_VSCROLL)!=0||mPointerCoord.getAxisValue(MotionEvent::AXIS_HSCROLL)!=0){
                mPendingAction = MotionEvent::ACTION_SCROLL;
            }
            if(lastEvent && (lastEvent->getActionMasked() == MotionEvent::ACTION_MOVE) && (mPendingAction == MotionEvent::ACTION_MOVE) && (mMoveTime - lastEvent->getEventTime()<100)){
                auto lastTime = lastEvent->getDownTime();
                lastEvent->addSample(mMoveTime,&mPointerCoord);
                LOGV("eventdur=%d %s",int(mMoveTime-lastTime),printEvent(lastEvent).c_str());
            }else {
                mEvent = MotionEvent::obtain(mDownTime , mMoveTime , mPendingAction , 1,&mPointerProp,&mPointerCoord, globalMetaState(),mButtonState,
                    0,0/*x/yPrecision*/,getId()/*deviceId*/, 0/*edgeFlags*/, getSources(),mDisplayId, 0/*flags*/,0/*classification*/);
                LOGV_IF(mPendingAction != MotionEvent::ACTION_MOVE,"(%.f,%.f)\n%s", mPointerCoord.getX(),mPointerCoord.getY(),printEvent(mEvent).c_str());
                mEvent->setActionButton(mActionButton);
                mEvent->setAction(mPendingAction);

                MotionEvent*e = MotionEvent::obtain(*mEvent);
                mEvents.push_back(e);
                mEvent->recycle();
            }
            //LOGD_IF(mPendingAction!=MotionEvent::ACTION_MOVE,"mX=%d,mY=%d Action=%d",mX,mY,mPendingAction);
            if(mPendingAction==MotionEvent::ACTION_SCROLL) {
                /*Wheel deltas are per-report (AOSP): zero the scroll axes and
                  the accumulators once reported — a stale non-zero VSCROLL
                  would re-brand every later SYN, hover moves included, as an
                  endless ACTION_SCROLL stream.*/
                mPointerCoord.setAxisValue(MotionEvent::AXIS_VSCROLL,0);
                mPointerCoord.setAxisValue(MotionEvent::AXIS_HSCROLL,0);
                mZ = mDZ = 0;
            }
            mPendingAction = MotionEvent::ACTION_MOVE;
        }
        break;
    default:break;
    }
    return 0;
}

//////////////////////////////////////////////////////////////////////////////////////////////////////////

InputDeviceInfo::InputDeviceInfo() {
    initialize(-1, 0, -1, InputDeviceIdentifier(), std::string(), false, false);
}

InputDeviceInfo::InputDeviceInfo(const InputDeviceInfo& other) :
        mId(other.mId), mGeneration(other.mGeneration), mControllerNumber(other.mControllerNumber),
        mIdentifier(other.mIdentifier), mAlias(other.mAlias), mIsExternal(other.mIsExternal),
        mHasMic(other.mHasMic), mSources(other.mSources),
        mKeyboardType(other.mKeyboardType), mHasVibrator(other.mHasVibrator),
        mHasButtonUnderPad(other.mHasButtonUnderPad),
        mMotionRanges(other.mMotionRanges) {
}

InputDeviceInfo::~InputDeviceInfo() {
}

void InputDeviceInfo::initialize(int32_t id, int32_t generation, int32_t controllerNumber,
       const InputDeviceIdentifier& identifier, const std::string& alias, bool isExternal,bool hasMic) {
    mId = id;
    mGeneration = generation;
    mControllerNumber = controllerNumber;
    mIdentifier = identifier;
    mAlias = alias;
    mIsExternal = isExternal;
    mHasMic = hasMic;
    mSources = 0;
    mKeyboardType = 0;//AINPUT_KEYBOARD_TYPE_NONE;
    mHasVibrator = false;
    mHasSensor = false;
    mHasButtonUnderPad = false;
    mMotionRanges.clear();
}

InputDeviceInfo::MotionRange* InputDeviceInfo::getMotionRange(int32_t axis, uint32_t source){
    const size_t numRanges = mMotionRanges.size();
    for (size_t i = 0; i < numRanges; i++) {
        MotionRange* range = mMotionRanges.data()+i;
        if (range->axis == axis && range->source == source) {
            return range;
        }
    }
    return nullptr;
}

void InputDeviceInfo::addSource(uint32_t source) {
    mSources |= source;
}

void InputDeviceInfo::addMotionRange(int32_t axis, uint32_t source, float vmin, float vmax,
       float flat, float fuzz, float resolution) {
    MotionRange range;
    range.axis = axis;
    range.source = source;
    range.min  = vmin;
    range.max  = vmax;
    range.flat = flat;
    range.fuzz = fuzz;
    range.resolution = resolution;
    mMotionRanges.push_back(range);
}

void InputDeviceInfo::addMotionRange(const MotionRange& range) {
    mMotionRanges.push_back(range);
}

static const char*sensorName[]={
    "Unknown",//0
    "Accelerometer",//ACCELEROMETER = 1, ASENSOR_TYPE_ACCELEROMETER
    "Magnetic",//MAGNETIC_FIELD = 2, ASENSOR_TYPE_MAGNETIC_FIELD
    "Orientation",//ORIENTATION = 3,
    "Gyroscope",//GYROSCOPE = 4, //ASENSOR_TYPE_GYROSCOPE
    "Light",//LIGHT = 5,//ASENSOR_TYPE_LIGHT
    "Pressure",//PRESSURE = 6,//ASENSOR_TYPE_PRESSURE
    "Tempperature",//TEMPERATURE = 7,
    "Proximity",//PROXIMITY = 8,//ASENSOR_TYPE_PROXIMITY,
    "Gravity",//GRAVITY = 9,//ASENSOR_TYPE_GRAVITY
    "LinearAcceration",//LINEAR_ACCELERATION = 10,
    "Rotation",//ROTATION_VECTOR = 11,//ASENSOR_TYPE_ROTATION_VECTOR,
    "RelativeHumidity",//RELATIVE_HUMIDITY = 12,//ASENSOR_TYPE_RELATIVE_HUMIDITY,
    "AmbientTemperature",//AMBIENT_TEMPERATURE = 13,//ASENSOR_TYPE_AMBIENT_TEMPERATURE,
    "MagneticFieldUncalibrated",//MAGNETIC_FIELD_UNCALIBRATED = 14,//ASENSOR_TYPE_MAGNETIC_FIELD_UNCALIBRATED,
    "GameRotationVector",//"GAME_ROTATION_VECTOR = 15,//ASENSOR_TYPE_GAME_ROTATION_VECTOR,
    "GyroscopeUncalibrated",//GYROSCOPE_UNCALIBRATED = 16,//ASENSOR_TYPE_GYROSCOPE_UNCALIBRATED,
    "SignificantMotion"//,SIGNIFICANT_MOTION = 17,//AS
};

void InputDeviceInfo::addSensorInfo(const InputDeviceSensorInfo& info) {
    auto it = mSensors.find(static_cast<int>(info.type));
    if (it != mSensors.end()) {
        LOGW("Sensor type %s already exists, will be replaced by new sensor added.",
                sensorName[static_cast<int>(info.type)]);
        it->second = info;
    }else{
        mSensors.insert({static_cast<int>(info.type), info});
    }
}

void InputDeviceInfo::addBatteryInfo(const InputDeviceBatteryInfo& info) {
    auto it = mBatteries.find(info.id);
    if (it != mBatteries.end()) {
        LOGW("Battery id %d already exists, will be replaced by new battery added.", info.id);
        it->second = info; 
    }else{
        mBatteries.insert({info.id, info});
    }
}

void InputDeviceInfo::addLightInfo(const InputDeviceLightInfo& info) {
    auto it = mLights.find(info.id);
    if (it != mLights.end()) {
        LOGW("Light id %d already exists, will be replaced by new light added.", info.id);
        it->second = info;
    }else{
        mLights.insert({info.id, info});
    }
}

std::vector<InputDeviceSensorInfo> InputDeviceInfo::getSensors()const{
    std::vector<InputDeviceSensorInfo> infos;
    infos.reserve(mSensors.size());
    for (const auto&info : mSensors) {
        infos.push_back(info.second);
    }
    return infos;
}

std::vector<InputDeviceLightInfo> InputDeviceInfo::getLights() const{
    std::vector<InputDeviceLightInfo> infos;
    infos.reserve(mLights.size());
    for (const auto& info: mLights) {
        infos.push_back(info.second);
    }
    return infos;
}

static bool isValidNameChar(char ch) {
    return isascii(ch) && (isdigit(ch) || isalpha(ch) || ch == '-' || ch == '_');
}

static void appendInputDeviceConfigurationFileRelativePath(std::string& path,
        const std::string& name, const std::string&type) {
    path.append(type);
    for (size_t i = 0; i < name.length(); i++) {
        char ch = name[i];
        if (!isValidNameChar(ch)) {
            ch = '_';
        }
        path.append(&ch, 1);
    }
    path.append(type);
}

std::string getInputDeviceConfigurationFilePathByName(const std::string& name,const std::string&type) {
    std::string path;// Search system repository.
    struct stat st;
    // Treblized input device config files will be located /odm/usr or /vendor/usr.
    const char *rootsForPartition[] {"/odm", "/vendor", getenv("ANDROID_ROOT")};
    for (size_t i = 0; i < sizeof(rootsForPartition)/sizeof(rootsForPartition[0]); i++) {
        path=rootsForPartition[i];
        path.append("/usr/");
        appendInputDeviceConfigurationFileRelativePath(path, name, type);
        if (!stat(path.c_str(),&st)) {
            return path;
        }
    }

    // Search user repository.
    // TODO Should only look here if not in safe mode.
    path = getenv("ANDROID_DATA");
    path.append("/system/devices/");
    appendInputDeviceConfigurationFileRelativePath(path, name, type);
    if (!stat(path.c_str(),&st)){
        return path;
    }
    // Not found.
    return std::string();
}

std::string getInputDeviceConfigurationFilePathByDeviceIdentifier(
      const InputDeviceIdentifier& deviceIdentifier,const std::string& type) {
    if (deviceIdentifier.vendor !=0 && deviceIdentifier.product != 0) {
        if (deviceIdentifier.version != 0) {// Try vendor product version.
            std::ostringstream name;
            name <<"Vendor_"<<std::hex<<std::setfill('0')<<std::setw(4)<<deviceIdentifier.vendor
                 <<"_Product_"<<deviceIdentifier.product<<"_Version_"<<deviceIdentifier.version;
            std::string versionPath(getInputDeviceConfigurationFilePathByName(name.str(),type));
            if (!versionPath.empty()) {
                return versionPath;
            }
        }
        // Try vendor product.
        std::ostringstream name;
        name<<"Vendor_"<<std::ios::hex<<std::setfill('0')<<std::setw(4)
            <<deviceIdentifier.vendor<<"_Product_"<<deviceIdentifier.product;
        std::string productPath(getInputDeviceConfigurationFilePathByName(name.str(),type));
        if (!productPath.empty()) {
            return productPath;
        }
    }
    // Try device name.
    return getInputDeviceConfigurationFilePathByName(deviceIdentifier.name, type);
}


std::string InputDeviceIdentifier::getCanonicalName() const {
    std::string replacedName = name;
    for (char& ch : replacedName) {
        if (!isValidNameChar(ch)) {
            ch = '_';
        }
    }
    return replacedName;
}

}
