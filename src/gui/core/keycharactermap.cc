#include <stdlib.h>
#include <string.h>
#include <core/inputdevice.h>
#include <view/keyevent.h>
#include <private/inputeventlabels.h>
#include <private/keycharactermap.h>
#include <core/tokenizer.h>
#include <porting/cdtypes.h>
#include <porting/cdlog.h>
#include <fstream>
#include <chrono>
#include <mutex>
#include <core/iostreams.h>   // AssetInputStream
#include <core/app.h>
#include <text/character.h>
#include <unicode/unorm2.h>
// Enables debug output for the parser.
#define DEBUG_PARSER 0

// Enables debug output for mapping.
#define DEBUG_MAPPING 0

#define NO_ERROR 0
#define OK 0
#define BAD_VALUE -1
namespace cdroid {

static const char* WHITESPACE = " \t\r";
static const char* WHITESPACE_OR_PROPERTY_DELIMITER = " \t\r,:";

struct Modifier {
    const char* label;
    int32_t metaState;
};
static const Modifier modifiers[] = {
        { "shift", KeyEvent::META_SHIFT_ON },
        { "lshift", KeyEvent::META_SHIFT_LEFT_ON },
        { "rshift", KeyEvent::META_SHIFT_RIGHT_ON },
        { "alt", KeyEvent::META_ALT_ON },
        { "lalt", KeyEvent::META_ALT_LEFT_ON },
        { "ralt", KeyEvent::META_ALT_RIGHT_ON },
        { "ctrl", KeyEvent::META_CTRL_ON },
        { "lctrl", KeyEvent::META_CTRL_LEFT_ON },
        { "rctrl", KeyEvent::META_CTRL_RIGHT_ON },
        { "meta", KeyEvent::META_META_ON },
        { "lmeta", KeyEvent::META_META_LEFT_ON },
        { "rmeta", KeyEvent::META_META_RIGHT_ON },
        { "sym", KeyEvent::META_SYM_ON },
        { "fn", KeyEvent::META_FUNCTION_ON },
        { "capslock", KeyEvent::META_CAPS_LOCK_ON },
        { "numlock", KeyEvent::META_NUM_LOCK_ON },
        { "scrolllock", KeyEvent::META_SCROLL_LOCK_ON },
};

#if DEBUG_MAPPING
static std::string toString(const char16_t* chars, size_t numChars) {
    std::string result;
    for (size_t i = 0; i < numChars; i++) {
        result.append(i == 0 ? "%d" : ", %d", chars[i]);
    }
    return result;
}
#endif


// --- KeyCharacterMap ---

KeyCharacterMap* KeyCharacterMap::sEmpty = new KeyCharacterMap();

KeyCharacterMap::KeyCharacterMap() :
    mType(KEYBOARD_TYPE_UNKNOWN) {
}

KeyCharacterMap::KeyCharacterMap(const KeyCharacterMap& other)
    :mType(other.mType), mKeysByScanCode(other.mKeysByScanCode),
    mKeysByUsageCode(other.mKeysByUsageCode) {
    for (auto k:other.mKeys) {
        mKeys[k.first]=new Key(*k.second);
    }
}

KeyCharacterMap::~KeyCharacterMap() {
    for (auto k:mKeys) {
        Key* key = k.second;
        delete key;
    }
}

int KeyCharacterMap::load(const std::string& filename, std::istream&in,Format format,KeyCharacterMap*& outMap){
    Tokenizer* tokenizer;
    int status=Tokenizer::fromStream(filename,in, &tokenizer);
    outMap=nullptr;
    if (status) {
        LOGE("Error %d opening key character map file %s.", status, filename.c_str());
    } else {
        status = load(tokenizer, format, outMap);
        delete tokenizer;
    }
    return status;
}

int KeyCharacterMap::load(const std::string& filename,Format format, KeyCharacterMap*& outMap) {
    std::ifstream fs(filename);
    return load(filename,fs,format,outMap);
}

int KeyCharacterMap::loadContents(const std::string& filename, const char* contents,Format format,KeyCharacterMap*& outMap){
    outMap=nullptr;

    Tokenizer* tokenizer;
    int status = Tokenizer::fromContents(filename, contents, &tokenizer);
    if (status) {
        LOGE("Error %d opening key character map.", status);
    } else {
        status = load(tokenizer, format, outMap);
        delete tokenizer;
    }
    return status;
}

int KeyCharacterMap::load(Tokenizer* tokenizer,Format format,KeyCharacterMap*& outMap) {
    int status = OK;
    KeyCharacterMap* map = new KeyCharacterMap();
    if (map==nullptr) {
        LOGE("Error allocating key character map.");
        status = -1;//NO_MEMORY;
    } else {
        Parser parser(map, tokenizer, format);
        status = parser.parse();
        if (!status) 
            outMap = map;
        else delete map;
    }
    return status;
}

KeyCharacterMap* KeyCharacterMap::combine(const KeyCharacterMap* base,const KeyCharacterMap* overlay) {
    if (overlay == NULL) {
        return (KeyCharacterMap*)base;
    }
    if (base == NULL) {
        return (KeyCharacterMap*)overlay;
    }

    KeyCharacterMap* map = new KeyCharacterMap(*base);
    for (auto k:overlay->mKeys) {
        int32_t keyCode = k.first;//overlay->mKeys.keyAt(i);
        Key* key = k.second;//overlay->mKeys.valueAt(i);
        auto itr = map->mKeys.find(keyCode);
        if (itr!=map->mKeys.end()) {
            delete itr->second;
            itr->second = new Key(*key);
        } else {
            map->mKeys[keyCode]= new Key(*key);
        }
    }

    for (auto k:overlay->mKeysByScanCode){//size_t i = 0; i < overlay->mKeysByScanCode.size(); i++) {
        //map->mKeysByScanCode.replaceValueFor(overlay->mKeysByScanCode.keyAt(i),overlay->mKeysByScanCode.valueAt(i));
        map->mKeysByScanCode[k.first]=k.second;
    }

    for (auto k:overlay->mKeysByUsageCode){//size_t i = 0; i < overlay->mKeysByUsageCode.size(); i++) {
        //map->mKeysByUsageCode.replaceValueFor(overlay->mKeysByUsageCode.keyAt(i),overlay->mKeysByUsageCode.valueAt(i));
        map->mKeysByUsageCode[k.first]=k.second;
    }
    return map;
}

KeyCharacterMap* KeyCharacterMap::empty() {
    return sEmpty;
}

KeyCharacterMap* KeyCharacterMap::getDefault() {
    // Shared, lazily-loaded default map: the per-device fallback and the
    // VIRTUAL_KEYBOARD map for synthetic KeyEvents. Replicates the former
    // InputMethodManager::getInstance() load (bare "Generic.kcm", then
    // "qwerty.kcm"), with the same CWD-relative ifstream → App::getInputStream
    // resolution. Thread-safe one-shot init (called from InputDevice ctor on the
    // input thread and from KeyEvent resolution on the UI thread).
    static KeyCharacterMap* sDefault = nullptr;
    static std::once_flag once;
    std::call_once(once, [] {
        auto tryLoad = [](const std::string& filename) -> KeyCharacterMap* {
            KeyCharacterMap* map = nullptr;
            std::ifstream fs(filename);
            if (fs.good()) {
                KeyCharacterMap::load(filename, fs, FORMAT_ANY, map);
                // Fingerprint: the 1201 key-family gate reds (45 across
                // KeyEvent/KCM/KeyListener suites) all traced to the default
                // map coming up empty-ish in SOME runs — nondeterministic,
                // never reproduced solo. Log the load outcome so the next
                // occurrence leaves a trace instead of a silent empty map.
                LOGW_IF(map == nullptr, "getDefault: load returned null: %s",
                        filename.c_str());
            } else {
                if (Asset* asset = App::getInstance().openAsset(filename)) {
                    std::shared_ptr<std::istream> in = std::make_shared<AssetInputStream>(asset);
                    KeyCharacterMap::load(filename, *in, FORMAT_ANY, map);
                    LOGW_IF(map == nullptr, "getDefault: asset load returned null: %s",
                            filename.c_str());
                }
            }
            return map;
        };
        // Bare filenames resolve CWD-relative; an executable run from a
        // nested build directory (e.g. src/gui/app/espresso) missed BOTH and
        // the empty map silently killed char translation (typed keys stopped
        // at the focused view). Walk up from the executable first — same
        // discovery shape as the build-tree fonts.xml snapshot.
        char rp[PATH_MAX] = {0};
        if (realpath("/proc/self/exe", rp)) {
            std::string dir = rp;
            const size_t slash = dir.find_last_of('/');
            if (slash != std::string::npos) dir = dir.substr(0, slash);
            for (int up = 0; up < 6 && sDefault == nullptr && !dir.empty(); up++) {
                for (const char* name : {"Generic.kcm", "qwerty.kcm"}) {
                    sDefault = tryLoad(dir + "/" + name);
                    if (sDefault != nullptr) break;
                }
                const size_t s = dir.find_last_of('/');
                if (s == std::string::npos || s == 0) break;
                dir = dir.substr(0, s);
            }
        }
        if (sDefault == nullptr) sDefault = tryLoad("Generic.kcm");
        if (sDefault == nullptr) sDefault = tryLoad("qwerty.kcm");
        if (sDefault == nullptr) {
            // The flake's silent face: every key test sees the EMPTY map
            // (getEvents false / display labels 0 / keyboardType UNKNOWN).
            // Make the fallback LOUD — a red family with this line in the log
            // is a load failure, not a framework regression.
            LOGE("getDefault: no .kcm found (exe-walk, CWD, assets) — the "
                 "EMPTY map stands in; every key test will fail. Was the "
                 "build tree's Generic.kcm/qwerty.kcm moved mid-run?");
            sDefault = KeyCharacterMap::empty();   // last resort
        }
    });
    return sDefault;
}

int32_t KeyCharacterMap::getKeyboardType() const {
    return mType;
}

char16_t KeyCharacterMap::getDisplayLabel(int32_t keyCode) const {
    char16_t result = 0;
    const Key* key;
    if (getKey(keyCode, &key)) {
        result = key->label;
    }
#if DEBUG_MAPPING
    LOGD("getDisplayLabel: keyCode=%d ~ Result %d.", keyCode, result);
#endif
    return result;
}

char16_t KeyCharacterMap::getNumber(int32_t keyCode) const {
    char16_t result = 0;
    const Key* key;
    if (getKey(keyCode, &key)) {
        result = key->number;
    }
#if DEBUG_MAPPING
    LOGD("getNumber: keyCode=%d ~ Result %d.", keyCode, result);
#endif
    return result;
}

char16_t KeyCharacterMap::getCharacter(int32_t keyCode, int32_t metaState) const {
    char16_t result = 0;
    const Key* key;
    const Behavior* behavior;
    if (getKeyBehavior(keyCode, metaState, &key, &behavior)) {
        result = behavior->character;
    }
#if DEBUG_MAPPING
    LOGD("getCharacter: keyCode=%d, metaState=0x%08x ~ Result %d.", keyCode, metaState, result);
#endif
    return result;
}

bool KeyCharacterMap::getFallbackAction(int32_t keyCode, int32_t metaState,
        FallbackAction* outFallbackAction) const {
    outFallbackAction->keyCode = 0;
    outFallbackAction->metaState = 0;

    bool result = false;
    const Key* key;
    const Behavior* behavior;
    if (getKeyBehavior(keyCode, metaState, &key, &behavior)) {
        if (behavior->fallbackKeyCode) {
            outFallbackAction->keyCode = behavior->fallbackKeyCode;
            outFallbackAction->metaState = metaState & ~behavior->metaState;
            result = true;
        }
    }
#if DEBUG_MAPPING
    LOGD("getFallbackKeyCode: keyCode=%d, metaState=0x%08x ~ Result %s, "
            "fallback keyCode=%d, fallback metaState=0x%08x.",
            keyCode, metaState, result ? "true" : "false",
            outFallbackAction->keyCode, outFallbackAction->metaState);
#endif
    return result;
}

char16_t KeyCharacterMap::getMatch(int32_t keyCode, const char16_t* chars, size_t numChars,
        int32_t metaState) const {
    if (chars == nullptr) throw std::invalid_argument("chars must not be null.");
    char16_t result = 0;
    const Key* key;
    if (getKey(keyCode, &key)) {
        // Try to find the most general behavior that maps to this character.
        // For example, the base key behavior will usually be last in the list.
        // However, if we find a perfect meta state match for one behavior then use that one.
        for (const Behavior* behavior = key->firstBehavior; behavior; behavior = behavior->next) {
            if (behavior->character) {
                for (size_t i = 0; i < numChars; i++) {
                    if (behavior->character == chars[i]) {
                        result = behavior->character;
                        if ((behavior->metaState & metaState) == behavior->metaState) {
                            goto ExactMatch;
                        }
                        break;
                    }
                }
            }
        }
    ExactMatch: ;
    }
#if DEBUG_MAPPING
    LOGD("getMatch: keyCode=%d, chars=[%s], metaState=0x%08x ~ Result %d.",
            keyCode, toString(chars, numChars).c_str(), metaState, result);
#endif
    return result;
}

bool KeyCharacterMap::getEvents(int32_t deviceId, const char16_t* chars, size_t numChars,
        std::vector<KeyEvent>& outEvents) const {
    if (chars == nullptr) throw std::invalid_argument("chars must not be null.");
    nsecs_t now = std::chrono::steady_clock::now().time_since_epoch().count();// systemTime(SYSTEM_TIME_MONOTONIC);
     
    for (size_t i = 0; i < numChars; i++) {
        int32_t keyCode, metaState;
        char16_t ch = chars[i];
        if (!findKey(ch, &keyCode, &metaState)) {
#if DEBUG_MAPPING
            LOGD("getEvents: deviceId=%d, chars=[%s] ~ Failed to find mapping for character %d.",
                    deviceId, toString(chars, numChars).c_str(), ch);
#endif
            return false;
        }

        int32_t currentMetaState = 0;
        addMetaKeys(outEvents, deviceId, metaState, true, now, &currentMetaState);
        addKey(outEvents, deviceId, keyCode, currentMetaState, true, now);
        addKey(outEvents, deviceId, keyCode, currentMetaState, false, now);
        addMetaKeys(outEvents, deviceId, metaState, false, now, &currentMetaState);
    }
#if DEBUG_MAPPING
    LOGD("getEvents: deviceId=%d, chars=[%s] ~ Generated %d events.",
            deviceId, toString(chars, numChars).c_str(), int32_t(outEvents.size()));
    for (size_t i = 0; i < outEvents.size(); i++) {
        LOGD("  Key: keyCode=%d, metaState=0x%08x, %s.",
                outEvents[i].getKeyCode(), outEvents[i].getMetaState(),
                outEvents[i].getAction() == KeyEvent::ACTION_DOWN ? "down" : "up");
    }
#endif
    return true;
}

int KeyCharacterMap::mapKey(int32_t scanCode, int32_t usageCode, int32_t* outKeyCode) const {
    if (usageCode) {
        auto itr= mKeysByUsageCode.find(usageCode);
        if (itr!=mKeysByUsageCode.end()) {
            *outKeyCode = itr->second;//mKeysByUsageCode.valueAt(index);
#if DEBUG_MAPPING
            LOGD("mapKey: scanCode=%d, usageCode=0x%08x ~ Result keyCode=%d.",
                    scanCode, usageCode, *outKeyCode);
#endif
            return OK;
        }
    }
    if (scanCode) {
        auto itr = mKeysByScanCode.find(scanCode);
        if (itr!=mKeysByScanCode.end()) {
            *outKeyCode = itr->second;
#if DEBUG_MAPPING
            LOGD("mapKey: scanCode=%d, usageCode=0x%08x ~ Result keyCode=%d.",
                    scanCode, usageCode, *outKeyCode);
#endif
            return OK;
        }
    }

#if DEBUG_MAPPING
    LOGD("mapKey: scanCode=%d, usageCode=0x%08x ~ Failed.", scanCode, usageCode);
#endif
    *outKeyCode = KeyEvent::KEYCODE_UNKNOWN;//AKEYCODE_UNKNOWN;
    return -1;//NAME_NOT_FOUND;
}

void KeyCharacterMap::tryRemapKey(int32_t keyCode, int32_t metaState,
                                  int32_t *outKeyCode, int32_t *outMetaState) const {
    *outKeyCode = keyCode;
    *outMetaState = metaState;

    const Key* key;
    const Behavior* behavior;
    if (getKeyBehavior(keyCode, metaState, &key, &behavior)) {
        if (behavior->replacementKeyCode) {
            *outKeyCode = behavior->replacementKeyCode;
            int32_t newMetaState = metaState & ~behavior->metaState;
            // Reset dependent meta states.
            if (behavior->metaState & KeyEvent::META_ALT_ON) {
                newMetaState &= ~(KeyEvent::META_ALT_LEFT_ON | KeyEvent::META_ALT_RIGHT_ON);
            }
            if (behavior->metaState & (KeyEvent::META_ALT_LEFT_ON | KeyEvent::META_ALT_RIGHT_ON)) {
                newMetaState &= ~KeyEvent::META_ALT_ON;
            }
            if (behavior->metaState & KeyEvent::META_CTRL_ON) {
                newMetaState &= ~(KeyEvent::META_CTRL_LEFT_ON | KeyEvent::META_CTRL_RIGHT_ON);
            }
            if (behavior->metaState & (KeyEvent::META_CTRL_LEFT_ON | KeyEvent::META_CTRL_RIGHT_ON)) {
                newMetaState &= ~KeyEvent::META_CTRL_ON;
            }
            if (behavior->metaState & KeyEvent::META_SHIFT_ON) {
                newMetaState &= ~(KeyEvent::META_SHIFT_LEFT_ON | KeyEvent::META_SHIFT_RIGHT_ON);
            }
            if (behavior->metaState & (KeyEvent::META_SHIFT_LEFT_ON | KeyEvent::META_SHIFT_RIGHT_ON)) {
                newMetaState &= ~KeyEvent::META_SHIFT_ON;
            }
            // ... and put universal bits back if needed
            *outMetaState = KeyEvent::normalizeMetaState(newMetaState);
        }
    }

#if DEBUG_MAPPING
    LOGD("tryRemapKey: keyCode=%d, metaState=0x%08x ~ "
            "replacement keyCode=%d, replacement metaState=0x%08x.",
            keyCode, metaState, *outKeyCode, *outMetaState);
#endif
}

bool KeyCharacterMap::getKey(int32_t keyCode, const Key** outKey) const {
    auto itr = mKeys.find(keyCode);
    if (itr!=mKeys.end()) {
        *outKey = itr->second;//mKeys.valueAt(index);
        return true;
    }
    return false;
}

bool KeyCharacterMap::getKeyBehavior(int32_t keyCode, int32_t metaState,
        const Key** outKey, const Behavior** outBehavior) const {
    const Key* key;
    if (getKey(keyCode, &key)) {
        const Behavior* behavior = key->firstBehavior;
        while (behavior) {
            LOGV("metaState=%x behavior=%p behavior.metastate=%x macted=%d",metaState,behavior,behavior->metaState,matchesMetaState(metaState, behavior->metaState));
            if (matchesMetaState(metaState, behavior->metaState)) {///zhhou
                *outKey = key;
                *outBehavior = behavior;
                return true;
            }
            behavior = behavior->next;
        }
    }
    return false;
}

bool KeyCharacterMap::matchesMetaState(int32_t eventMetaState, int32_t behaviorMetaState) {
    // Behavior must have at least the set of meta states specified.
    // And if the key event has CTRL, ALT or META then the behavior must exactly
    // match those, taking into account that a behavior can specify that it handles
    // one, both or either of a left/right modifier pair.
    if ((eventMetaState & behaviorMetaState) == behaviorMetaState) {
        const int32_t EXACT_META_STATES =
                KeyEvent::META_CTRL_ON | KeyEvent::META_CTRL_LEFT_ON | KeyEvent::META_CTRL_RIGHT_ON
                | KeyEvent::META_ALT_ON | KeyEvent::META_ALT_LEFT_ON | KeyEvent::META_ALT_RIGHT_ON
                | KeyEvent::META_META_ON | KeyEvent::META_META_LEFT_ON | KeyEvent::META_META_RIGHT_ON;
        int32_t unmatchedMetaState = eventMetaState & ~behaviorMetaState & EXACT_META_STATES;
        if (behaviorMetaState & KeyEvent::META_CTRL_ON) {
            unmatchedMetaState &= ~(KeyEvent::META_CTRL_LEFT_ON | KeyEvent::META_CTRL_RIGHT_ON);
        } else if (behaviorMetaState & (KeyEvent::META_CTRL_LEFT_ON | KeyEvent::META_CTRL_RIGHT_ON)) {
            unmatchedMetaState &= ~KeyEvent::META_CTRL_ON;
        }
        if (behaviorMetaState & KeyEvent::META_ALT_ON) {
            unmatchedMetaState &= ~(KeyEvent::META_ALT_LEFT_ON | KeyEvent::META_ALT_RIGHT_ON);
        } else if (behaviorMetaState & (KeyEvent::META_ALT_LEFT_ON | KeyEvent::META_ALT_RIGHT_ON)) {
            unmatchedMetaState &= ~KeyEvent::META_ALT_ON;
        }
        if (behaviorMetaState & KeyEvent::META_META_ON) {
            unmatchedMetaState &= ~(KeyEvent::META_META_LEFT_ON | KeyEvent::META_META_RIGHT_ON);
        } else if (behaviorMetaState & (KeyEvent::META_META_LEFT_ON | KeyEvent::META_META_RIGHT_ON)) {
            unmatchedMetaState &= ~KeyEvent::META_META_ON;
        }
        return !unmatchedMetaState;
    }
    return false;
}

bool KeyCharacterMap::findKey(char16_t ch, int32_t* outKeyCode, int32_t* outMetaState) const {
    if (!ch) {
        return false;
    }

    for (auto k:mKeys){//size_t i = 0; i < mKeys.size(); i++) {
        const Key* key = k.second;//mKeys.valueAt(i);

        // Try to find the most general behavior that maps to this character.
        // For example, the base key behavior will usually be last in the list.
        const Behavior* found = NULL;
        for (const Behavior* behavior = key->firstBehavior; behavior; behavior = behavior->next) {
            if (behavior->character == ch) {
                found = behavior;
            }
        }
        if (found) {
            *outKeyCode = k.first;//mKeys.keyAt(i);
            *outMetaState = found->metaState;
            return true;
        }
    }
    return false;
}

void KeyCharacterMap::addKey(std::vector<KeyEvent>& outEvents,
        int32_t deviceId, int32_t keyCode, int32_t metaState, bool down, nsecs_t time) {
    KeyEvent event;
    event.initialize(deviceId,InputDevice::SOURCE_KEYBOARD,0,
            down ? KeyEvent::ACTION_DOWN : KeyEvent::ACTION_UP,
            0, keyCode, 0, metaState, 0, time, time);
    outEvents.push_back(event);
}

void KeyCharacterMap::addMetaKeys(std::vector<KeyEvent>& outEvents,
        int32_t deviceId, int32_t metaState, bool down, nsecs_t time,
        int32_t* currentMetaState) {
    // Add and remove meta keys symmetrically.
    if (down) {
        addLockedMetaKey(outEvents, deviceId, metaState, time,
                KeyEvent::KEYCODE_CAPS_LOCK, KeyEvent::META_CAPS_LOCK_ON, currentMetaState);
        addLockedMetaKey(outEvents, deviceId, metaState, time,
                KeyEvent::KEYCODE_NUM_LOCK, KeyEvent::META_NUM_LOCK_ON, currentMetaState);
        addLockedMetaKey(outEvents, deviceId, metaState, time,
                KeyEvent::KEYCODE_SCROLL_LOCK, KeyEvent::META_SCROLL_LOCK_ON, currentMetaState);

        addDoubleEphemeralMetaKey(outEvents, deviceId, metaState, true, time,
                KeyEvent::KEYCODE_SHIFT_LEFT, KeyEvent::META_SHIFT_LEFT_ON,
                KeyEvent::KEYCODE_SHIFT_RIGHT, KeyEvent::META_SHIFT_RIGHT_ON,
                KeyEvent::META_SHIFT_ON, currentMetaState);
        addDoubleEphemeralMetaKey(outEvents, deviceId, metaState, true, time,
                KeyEvent::KEYCODE_ALT_LEFT, KeyEvent::META_ALT_LEFT_ON,
                KeyEvent::KEYCODE_ALT_RIGHT, KeyEvent::META_ALT_RIGHT_ON,
                KeyEvent::META_ALT_ON, currentMetaState);
        addDoubleEphemeralMetaKey(outEvents, deviceId, metaState, true, time,
                KeyEvent::KEYCODE_CTRL_LEFT, KeyEvent::META_CTRL_LEFT_ON,
                KeyEvent::KEYCODE_CTRL_RIGHT, KeyEvent::META_CTRL_RIGHT_ON,
                KeyEvent::META_CTRL_ON, currentMetaState);
        addDoubleEphemeralMetaKey(outEvents, deviceId, metaState, true, time,
                KeyEvent::KEYCODE_META_LEFT, KeyEvent::META_META_LEFT_ON,
                KeyEvent::KEYCODE_META_RIGHT, KeyEvent::META_META_RIGHT_ON,
                KeyEvent::META_META_ON, currentMetaState);

        addSingleEphemeralMetaKey(outEvents, deviceId, metaState, true, time,
                KeyEvent::KEYCODE_SYM, KeyEvent::META_SYM_ON, currentMetaState);
        addSingleEphemeralMetaKey(outEvents, deviceId, metaState, true, time,
                KeyEvent::KEYCODE_FUNCTION, KeyEvent::META_FUNCTION_ON, currentMetaState);
    } else {
        addSingleEphemeralMetaKey(outEvents, deviceId, metaState, false, time,
                KeyEvent::KEYCODE_FUNCTION, KeyEvent::META_FUNCTION_ON, currentMetaState);
        addSingleEphemeralMetaKey(outEvents, deviceId, metaState, false, time,
                KeyEvent::KEYCODE_SYM, KeyEvent::META_SYM_ON, currentMetaState);

        addDoubleEphemeralMetaKey(outEvents, deviceId, metaState, false, time,
                KeyEvent::KEYCODE_META_LEFT, KeyEvent::META_META_LEFT_ON,
                KeyEvent::KEYCODE_META_RIGHT, KeyEvent::META_META_RIGHT_ON,
                KeyEvent::META_META_ON, currentMetaState);
        addDoubleEphemeralMetaKey(outEvents, deviceId, metaState, false, time,
                KeyEvent::KEYCODE_CTRL_LEFT, KeyEvent::META_CTRL_LEFT_ON,
                KeyEvent::KEYCODE_CTRL_RIGHT, KeyEvent::META_CTRL_RIGHT_ON,
                KeyEvent::META_CTRL_ON, currentMetaState);
        addDoubleEphemeralMetaKey(outEvents, deviceId, metaState, false, time,
                KeyEvent::KEYCODE_ALT_LEFT, KeyEvent::META_ALT_LEFT_ON,
                KeyEvent::KEYCODE_ALT_RIGHT, KeyEvent::META_ALT_RIGHT_ON,
                KeyEvent::META_ALT_ON, currentMetaState);
        addDoubleEphemeralMetaKey(outEvents, deviceId, metaState, false, time,
                KeyEvent::KEYCODE_SHIFT_LEFT, KeyEvent::META_SHIFT_LEFT_ON,
                KeyEvent::KEYCODE_SHIFT_RIGHT, KeyEvent::META_SHIFT_RIGHT_ON,
                KeyEvent::META_SHIFT_ON, currentMetaState);

        addLockedMetaKey(outEvents, deviceId, metaState, time,
                KeyEvent::KEYCODE_SCROLL_LOCK, KeyEvent::META_SCROLL_LOCK_ON, currentMetaState);
        addLockedMetaKey(outEvents, deviceId, metaState, time,
                KeyEvent::KEYCODE_NUM_LOCK, KeyEvent::META_NUM_LOCK_ON, currentMetaState);
        addLockedMetaKey(outEvents, deviceId, metaState, time,
                KeyEvent::KEYCODE_CAPS_LOCK, KeyEvent::META_CAPS_LOCK_ON, currentMetaState);
    }
}
static uint32_t updateMetaState(int32_t keycode,bool down,int state){
  return 0;//add by zhhou for dummy
}
bool KeyCharacterMap::addSingleEphemeralMetaKey(std::vector<KeyEvent>& outEvents,
        int32_t deviceId, int32_t metaState, bool down, nsecs_t time,
        int32_t keyCode, int32_t keyMetaState,
        int32_t* currentMetaState) {
    if ((metaState & keyMetaState) == keyMetaState) {
        *currentMetaState = updateMetaState(keyCode, down, *currentMetaState);
        addKey(outEvents, deviceId, keyCode, *currentMetaState, down, time);
        return true;
    }
    return false;
}

void KeyCharacterMap::addDoubleEphemeralMetaKey(std::vector<KeyEvent>& outEvents,
        int32_t deviceId, int32_t metaState, bool down, nsecs_t time,
        int32_t leftKeyCode, int32_t leftKeyMetaState,
        int32_t rightKeyCode, int32_t rightKeyMetaState,
        int32_t eitherKeyMetaState,
        int32_t* currentMetaState) {
    bool specific = false;
    specific |= addSingleEphemeralMetaKey(outEvents, deviceId, metaState, down, time,
            leftKeyCode, leftKeyMetaState, currentMetaState);
    specific |= addSingleEphemeralMetaKey(outEvents, deviceId, metaState, down, time,
            rightKeyCode, rightKeyMetaState, currentMetaState);

    if (!specific) {
        addSingleEphemeralMetaKey(outEvents, deviceId, metaState, down, time,
                leftKeyCode, eitherKeyMetaState, currentMetaState);
    }
}

void KeyCharacterMap::addLockedMetaKey(std::vector<KeyEvent>& outEvents,
        int32_t deviceId, int32_t metaState, nsecs_t time,
        int32_t keyCode, int32_t keyMetaState,
        int32_t* currentMetaState) {
    if ((metaState & keyMetaState) == keyMetaState) {
        *currentMetaState = updateMetaState(keyCode, true, *currentMetaState);
        addKey(outEvents, deviceId, keyCode, *currentMetaState, true, time);
        *currentMetaState = updateMetaState(keyCode, false, *currentMetaState);
        addKey(outEvents, deviceId, keyCode, *currentMetaState, false, time);
    }
}


// --- KeyCharacterMap::Key ---

KeyCharacterMap::Key::Key() :
        label(0), number(0), firstBehavior(NULL) {
}

KeyCharacterMap::Key::Key(const Key& other) :
        label(other.label), number(other.number),
        firstBehavior(other.firstBehavior ? new Behavior(*other.firstBehavior) : NULL) {
}

KeyCharacterMap::Key::~Key() {
    Behavior* behavior = firstBehavior;
    while (behavior) {
        Behavior* next = behavior->next;
        delete behavior;
        behavior = next;
    }
}


// --- KeyCharacterMap::Behavior ---

KeyCharacterMap::Behavior::Behavior() :
        next(NULL), metaState(0), character(0), fallbackKeyCode(0), replacementKeyCode(0) {
}

KeyCharacterMap::Behavior::Behavior(const Behavior& other) :
        next(other.next ? new Behavior(*other.next) : NULL),
        metaState(other.metaState), character(other.character),
        fallbackKeyCode(other.fallbackKeyCode),
        replacementKeyCode(other.replacementKeyCode) {
}


// --- KeyCharacterMap::Parser ---

KeyCharacterMap::Parser::Parser(KeyCharacterMap* map, Tokenizer* tokenizer, Format format) :
        mMap(map), mTokenizer(tokenizer), mFormat(format), mState(STATE_TOP) {
}

KeyCharacterMap::Parser::~Parser() {
}

int KeyCharacterMap::Parser::parse() {
    while (!mTokenizer->isEof()) {
#if DEBUG_PARSER
        LOGD("Parsing %s: '%s'.", mTokenizer->getLocation().c_str(),
                mTokenizer->peekRemainderOfLine().c_str());
#endif

        mTokenizer->skipDelimiters(WHITESPACE);

        if (!mTokenizer->isEol() && mTokenizer->peekChar() != '#') {
            switch (mState) {
            case STATE_TOP: {
                std::string keywordToken = mTokenizer->nextToken(WHITESPACE);
                if (keywordToken == "type") {
                    mTokenizer->skipDelimiters(WHITESPACE);
                    int status = parseType();
                    if (status) return status;
                } else if (keywordToken == "map") {
                    mTokenizer->skipDelimiters(WHITESPACE);
                    int status = parseMap();
                    if (status) return status;
                } else if (keywordToken == "key") {
                    mTokenizer->skipDelimiters(WHITESPACE);
                    int status = parseKey();
                    //if (status) return status;
                } else {
                    LOGE("%s: Expected keyword, got '%s'.", mTokenizer->getLocation().c_str(),
                            keywordToken.c_str());
                    return BAD_VALUE;
                }
                break;
            }

            case STATE_KEY: {
                int status = parseKeyProperty();
                //if (status) return status;
                break;
            }
            }

            mTokenizer->skipDelimiters(WHITESPACE);
            if (!mTokenizer->isEol() && mTokenizer->peekChar() != '#') {
                LOGE("%s: Expected end of line or trailing comment, got '%s'.",
                        mTokenizer->getLocation().c_str(),
                        mTokenizer->peekRemainderOfLine().c_str());
                return BAD_VALUE;
            }
        }

        mTokenizer->nextLine();
    }

    if (mState != STATE_TOP) {
        LOGE("%s: Unterminated key description at end of file.",
                mTokenizer->getLocation().c_str());
        return BAD_VALUE;
    }

    if (mMap->mType == KEYBOARD_TYPE_UNKNOWN) {
        LOGE("%s: Keyboard layout missing required keyboard 'type' declaration.",
                mTokenizer->getLocation().c_str());
        return BAD_VALUE;
    }

    if (mFormat == FORMAT_BASE) {
        if (mMap->mType == KEYBOARD_TYPE_OVERLAY) {
            LOGE("%s: Base keyboard layout must specify a keyboard 'type' other than 'OVERLAY'.",
                    mTokenizer->getLocation().c_str());
            return BAD_VALUE;
        }
    } else if (mFormat == FORMAT_OVERLAY) {
        if (mMap->mType != KEYBOARD_TYPE_OVERLAY) {
            LOGE("%s: Overlay keyboard layout missing required keyboard "
                    "'type OVERLAY' declaration.",
                    mTokenizer->getLocation().c_str());
            return BAD_VALUE;
        }
    }

    return NO_ERROR;
}

int KeyCharacterMap::Parser::parseType() {
    if (mMap->mType != KEYBOARD_TYPE_UNKNOWN) {
        LOGE("%s: Duplicate keyboard 'type' declaration.",
                mTokenizer->getLocation().c_str());
        return BAD_VALUE;
    }

    KeyboardType type;
    std::string typeToken = mTokenizer->nextToken(WHITESPACE);
    if (typeToken == "NUMERIC") {
        type = KEYBOARD_TYPE_NUMERIC;
    } else if (typeToken == "PREDICTIVE") {
        type = KEYBOARD_TYPE_PREDICTIVE;
    } else if (typeToken == "ALPHA") {
        type = KEYBOARD_TYPE_ALPHA;
    } else if (typeToken == "FULL") {
        type = KEYBOARD_TYPE_FULL;
    } else if (typeToken == "SPECIAL_FUNCTION") {
        LOGW("The SPECIAL_FUNCTION type is now declared in the device's IDC file, please set "
                "the property 'keyboard.specialFunction' to '1' there instead.");
        // TODO: return BAD_VALUE here in Q
        type = KEYBOARD_TYPE_SPECIAL_FUNCTION;
    } else if (typeToken == "OVERLAY") {
        type = KEYBOARD_TYPE_OVERLAY;
    } else {
        LOGE("%s: Expected keyboard type label, got '%s'.", mTokenizer->getLocation().c_str(),
                typeToken.c_str());
        return BAD_VALUE;
    }

#if DEBUG_PARSER
    LOGD("Parsed type: type=%d.", type);
#endif
    mMap->mType = type;
    return NO_ERROR;
}

int KeyCharacterMap::Parser::parseMap() {
    std::string keywordToken = mTokenizer->nextToken(WHITESPACE);
    if (keywordToken == "key") {
        mTokenizer->skipDelimiters(WHITESPACE);
        return parseMapKey();
    }
    LOGE("%s: Expected keyword after 'map', got '%s'.", mTokenizer->getLocation().c_str(),
            keywordToken.c_str());
    return BAD_VALUE;
}

int KeyCharacterMap::Parser::parseMapKey() {
    std::string codeToken = mTokenizer->nextToken(WHITESPACE);
    bool mapUsage = false;
    if (codeToken == "usage") {
        mapUsage = true;
        mTokenizer->skipDelimiters(WHITESPACE);
        codeToken = mTokenizer->nextToken(WHITESPACE);
    }

    char* end;
    int32_t code = int32_t(strtol(codeToken.c_str(), &end, 0));
    if (*end) {
        LOGE("%s: Expected key %s number, got '%s'.", mTokenizer->getLocation().c_str(),
                mapUsage ? "usage" : "scan code", codeToken.c_str());
        return BAD_VALUE;
    }
    std::map<int32_t, int32_t>& map =mapUsage ? mMap->mKeysByUsageCode : mMap->mKeysByScanCode;
    if (map.find(code) !=map.end()) {
        LOGE("%s: Duplicate entry for key %s '%s'.", mTokenizer->getLocation().c_str(),
                mapUsage ? "usage" : "scan code", codeToken.c_str());
        return BAD_VALUE;
    }

    mTokenizer->skipDelimiters(WHITESPACE);
    std::string keyCodeToken = mTokenizer->nextToken(WHITESPACE);
    int32_t keyCode = InputEventLookup::getKeyCodeByLabel(keyCodeToken.c_str());
    if (!keyCode) {
        LOGE("%s: Expected key code label, got '%s'.", mTokenizer->getLocation().c_str(),
                keyCodeToken.c_str());
        return BAD_VALUE;
    }

#if DEBUG_PARSER
    LOGD("Parsed map key %s: code=%d, keyCode=%d.",
            mapUsage ? "usage" : "scan code", code, keyCode);
#endif
    map[code]= keyCode;
    return NO_ERROR;
}

int KeyCharacterMap::Parser::parseKey() {
    std::string keyCodeToken = mTokenizer->nextToken(WHITESPACE);
    const int32_t keyCode = InputEventLookup::getKeyCodeByLabel(keyCodeToken.c_str());
    if (!keyCode) {
        LOGE("%s: Expected key code label, got '%s'.", mTokenizer->getLocation().c_str(),
                keyCodeToken.c_str());
        return BAD_VALUE;
    }
    if (mMap->mKeys.find(keyCode) !=mMap->mKeys.end()) {
        LOGE("%s: Duplicate entry for key code '%s'.", mTokenizer->getLocation().c_str(),
                keyCodeToken.c_str());
        return BAD_VALUE;
    }

    mTokenizer->skipDelimiters(WHITESPACE);
    std::string openBraceToken = mTokenizer->nextToken(WHITESPACE);
    if (openBraceToken != "{") {
        LOGE("%s: Expected '{' after key code label, got '%s'.",
                mTokenizer->getLocation().c_str(), openBraceToken.c_str());
        return BAD_VALUE;
    }

#if DEBUG_PARSER
    LOGD("Parsed beginning of key: keyCode=%d.", keyCode);
#endif
    mKeyCode = keyCode;
    mMap->mKeys[keyCode]= new Key();
    mState = STATE_KEY;
    return NO_ERROR;
}

int KeyCharacterMap::Parser::parseKeyProperty() {
    Key* key = mMap->mKeys[mKeyCode];
    std::string token = mTokenizer->nextToken(WHITESPACE_OR_PROPERTY_DELIMITER);
    if (token == "}") {
        mState = STATE_TOP;
        return finishKey(key);
    }

    std::vector<Property> properties;

    // Parse all comma-delimited property names up to the first colon.
    for (;;) {
        if (token == "label") {
            properties.push_back(Property(PROPERTY_LABEL));
        } else if (token == "number") {
            properties.push_back(Property(PROPERTY_NUMBER));
        } else {
            int32_t metaState;
            int status = parseModifier(token, &metaState);
            if (status) {
                LOGE("%s: Expected a property name or modifier, got '%s'.",
                        mTokenizer->getLocation().c_str(), token.c_str());
                return status;
            }
            properties.push_back(Property(PROPERTY_META, metaState));
        }

        mTokenizer->skipDelimiters(WHITESPACE);
        if (!mTokenizer->isEol()) {
            char ch = mTokenizer->nextChar();
            if (ch == ':') {
                break;
            } else if (ch == ',') {
                mTokenizer->skipDelimiters(WHITESPACE);
                token = mTokenizer->nextToken(WHITESPACE_OR_PROPERTY_DELIMITER);
                continue;
            }
        }

        LOGE("%s: Expected ',' or ':' after property name.",
                mTokenizer->getLocation().c_str());
        return BAD_VALUE;
    }

    // Parse behavior after the colon.
    mTokenizer->skipDelimiters(WHITESPACE);

    Behavior behavior;
    bool haveCharacter = false;
    bool haveFallback = false;
    bool haveReplacement = false;

    do {
        char ch = mTokenizer->peekChar();
        if (ch == '\'') {
            char16_t character=0;
            int status = parseCharacterLiteral(&character);
            if (status || !character) {
                LOGE("%s: Invalid character literal for key.",
                        mTokenizer->getLocation().c_str());
                return BAD_VALUE;
            }
            if (haveCharacter) {
                LOGE("%s: Cannot combine multiple character literals or 'none'.",
                        mTokenizer->getLocation().c_str());
                return BAD_VALUE;
            }
            if (haveReplacement) {
                LOGE("%s: Cannot combine character literal with replace action.",
                        mTokenizer->getLocation().c_str());
                return BAD_VALUE;
            }
            behavior.character = character;
            haveCharacter = true;
        } else {
            token = mTokenizer->nextToken(WHITESPACE);
            if (token == "none") {
                if (haveCharacter) {
                    LOGE("%s: Cannot combine multiple character literals or 'none'.",
                            mTokenizer->getLocation().c_str());
                    return BAD_VALUE;
                }
                if (haveReplacement) {
                    LOGE("%s: Cannot combine 'none' with replace action.",
                            mTokenizer->getLocation().c_str());
                    return BAD_VALUE;
                }
                haveCharacter = true;
            } else if (token == "fallback") {
                mTokenizer->skipDelimiters(WHITESPACE);
                token = mTokenizer->nextToken(WHITESPACE);
                int32_t keyCode = InputEventLookup::getKeyCodeByLabel(token.c_str());
                if (!keyCode) {
                    LOGE("%s: Invalid key code label for fallback behavior, got '%s'.",
                            mTokenizer->getLocation().c_str(), token.c_str());
                    return 0;//BAD_VALUE;
                }
                if (haveFallback || haveReplacement) {
                    LOGE("%s: Cannot combine multiple fallback/replacement key codes.",
                            mTokenizer->getLocation().c_str());
                    return BAD_VALUE;
                }
                behavior.fallbackKeyCode = keyCode;
                haveFallback = true;
            } else if (token == "replace") {
                mTokenizer->skipDelimiters(WHITESPACE);
                token = mTokenizer->nextToken(WHITESPACE);
                int32_t keyCode = InputEventLookup::getKeyCodeByLabel(token.c_str());
                if (!keyCode) {
                    LOGE("%s: Invalid key code label for replace, got '%s'.",
                            mTokenizer->getLocation().c_str(), token.c_str());
                    return BAD_VALUE;
                }
                if (haveCharacter) {
                    LOGE("%s: Cannot combine character literal with replace action.",
                            mTokenizer->getLocation().c_str());
                    return BAD_VALUE;
                }
                if (haveFallback || haveReplacement) {
                    LOGE("%s: Cannot combine multiple fallback/replacement key codes.",
                            mTokenizer->getLocation().c_str());
                    return BAD_VALUE;
                }
                behavior.replacementKeyCode = keyCode;
                haveReplacement = true;

            } else {
                LOGE("%s: Expected a key behavior after ':'.",
                        mTokenizer->getLocation().c_str());
                return BAD_VALUE;
            }
        }

        mTokenizer->skipDelimiters(WHITESPACE);
    } while (!mTokenizer->isEol() && mTokenizer->peekChar() != '#');

    // Add the behavior.
    for (size_t i = 0; i < properties.size(); i++) {
        const Property& property = properties.at(i);
        switch (property.property) {
        case PROPERTY_LABEL:
            if (key->label) {
                LOGE("%s: Duplicate label for key.",
                        mTokenizer->getLocation().c_str());
                return BAD_VALUE;
            }
            key->label = behavior.character;
#if DEBUG_PARSER
            LOGD("Parsed key label: keyCode=%d, label=%d.", mKeyCode, key->label);
#endif
            break;
        case PROPERTY_NUMBER:
            if (key->number) {
                LOGE("%s: Duplicate number for key.",
                        mTokenizer->getLocation().c_str());
                return BAD_VALUE;
            }
            key->number = behavior.character;
#if DEBUG_PARSER
            LOGD("Parsed key number: keyCode=%d, number=%d.", mKeyCode, key->number);
#endif
            break;
        case PROPERTY_META: {
            for (Behavior* b = key->firstBehavior; b; b = b->next) {
                if (b->metaState == property.metaState) {
                    LOGE("%s: Duplicate key behavior for modifier.",
                            mTokenizer->getLocation().c_str());
                    return BAD_VALUE;
                }
            }
            Behavior* newBehavior = new Behavior(behavior);
            newBehavior->metaState = property.metaState;
            newBehavior->next = key->firstBehavior;
            key->firstBehavior = newBehavior;
#if DEBUG_PARSER
            LOGD("Parsed key meta: keyCode=%d, meta=0x%x, char=%d, fallback=%d replace=%d.",
                    mKeyCode,
                    newBehavior->metaState, newBehavior->character,
                    newBehavior->fallbackKeyCode, newBehavior->replacementKeyCode);
#endif
            break;
        }
        }
    }
    return NO_ERROR;
}

int KeyCharacterMap::Parser::finishKey(Key* key) {
    // Fill in default number property.
    if (!key->number) {
        char16_t digit = 0;
        char16_t symbol = 0;
        for (Behavior* b = key->firstBehavior; b; b = b->next) {
            char16_t ch = b->character;
            if (ch) {
                if (ch >= '0' && ch <= '9') {
                    digit = ch;
                } else if (ch == '(' || ch == ')' || ch == '#' || ch == '*'
                        || ch == '-' || ch == '+' || ch == ',' || ch == '.'
                        || ch == '\'' || ch == ':' || ch == ';' || ch == '/') {
                    symbol = ch;
                }
            }
        }
        key->number = digit ? digit : symbol;
    }
    return NO_ERROR;
}

int KeyCharacterMap::Parser::parseModifier(const std::string& token, int32_t* outMetaState) {
    if (token == "base") {
        *outMetaState = 0;
        return NO_ERROR;
    }

    int32_t combinedMeta = 0;

    const char* str = token.c_str();
    const char* start = str;
    for (const char* cur = str; ; cur++) {
        char ch = *cur;
        if (ch == '+' || ch == '\0') {
            size_t len = cur - start;
            int32_t metaState = 0;
            for (size_t i = 0; i < sizeof(modifiers) / sizeof(Modifier); i++) {
                if (strlen(modifiers[i].label) == len
                        && strncmp(modifiers[i].label, start, len) == 0) {
                    metaState = modifiers[i].metaState;
                    break;
                }
            }
            if (!metaState) {
                return BAD_VALUE;
            }
            if (combinedMeta & metaState) {
                LOGE("%s: Duplicate modifier combination '%s'.",
                        mTokenizer->getLocation().c_str(), token.c_str());
                return BAD_VALUE;
            }

            combinedMeta |= metaState;
            start = cur + 1;

            if (ch == '\0') {
                break;
            }
        }
    }
    *outMetaState = combinedMeta;
    return NO_ERROR;
}

int KeyCharacterMap::Parser::parseCharacterLiteral(char16_t* outCharacter) {
    char ch = mTokenizer->nextChar();
    if (ch != '\'') {
        goto Error;
    }

    ch = mTokenizer->nextChar();
    if (ch == '\\') {
        // Escape sequence.
        ch = mTokenizer->nextChar();
        if (ch == 'n') {
            *outCharacter = '\n';
        } else if (ch == 't') {
            *outCharacter = '\t';
        } else if (ch == '\\') {
            *outCharacter = '\\';
        } else if (ch == '\'') {
            *outCharacter = '\'';
        } else if (ch == '"') {
            *outCharacter = '"';
        } else if (ch == 'u') {
            *outCharacter = 0;
            for (int i = 0; i < 4; i++) {
                ch = mTokenizer->nextChar();
                int digit;
                if (ch >= '0' && ch <= '9') {
                    digit = ch - '0';
                } else if (ch >= 'A' && ch <= 'F') {
                    digit = ch - 'A' + 10;
                } else if (ch >= 'a' && ch <= 'f') {
                    digit = ch - 'a' + 10;
                } else {
                    goto Error;
                }
                *outCharacter = (*outCharacter << 4) | digit;
            }
        } else {
            goto Error;
        }
    } else if (ch >= 32 && ch <= 126 && ch != '\'') {
        // ASCII literal character.
        *outCharacter = ch;
    } else {
        goto Error;
    }

    ch = mTokenizer->nextChar();
    if (ch != '\'') {
        goto Error;
    }

    // Ensure that we consumed the entire token.
    if (mTokenizer->nextToken(WHITESPACE).empty()) {
        return NO_ERROR;
    }

Error:
    if(outCharacter){
        *outCharacter = 0;
    }
    LOGE("%s: Malformed character literal.", mTokenizer->getLocation().c_str());
    return BAD_VALUE;
}



/* android-36 KeyCharacterMap.java:703: printing == the display label's
 * Character.getType is not a separator/control/format category. */
bool KeyCharacterMap::isPrintingKey(int32_t keyCode) const {
    const int type = Character::getType((int) getDisplayLabel(keyCode));
    switch (type) {
        case Character::SPACE_SEPARATOR:
        case Character::LINE_SEPARATOR:
        case Character::PARAGRAPH_SEPARATOR:
        case Character::CONTROL:
        case Character::FORMAT:
            return false;
        default:
            return true;
    }
}


/* android-36 KeyCharacterMap.java:647-666: fills display label, number and the
 * [none, shift, alt, shift+alt] characters. java:648-651's meta-length check has
 * no C++ expression (KeyData.meta is a fixed char[4]). */
bool KeyCharacterMap::getKeyData(int32_t keyCode, KeyData& results) const {
    const char16_t displayLabel = getDisplayLabel(keyCode);
    if (displayLabel == 0) return false;
    results.displayLabel = displayLabel;
    results.number = getNumber(keyCode);
    results.meta[0] = getCharacter(keyCode, 0);
    results.meta[1] = getCharacter(keyCode, KeyEvent::META_SHIFT_ON);
    results.meta[2] = getCharacter(keyCode, KeyEvent::META_ALT_ON);
    results.meta[3] = getCharacter(keyCode, KeyEvent::META_ALT_ON | KeyEvent::META_SHIFT_ON);
    return true;
}

/* android-36 KeyCharacterMap.java:783-798, answered from the default map: the
 * port has no InputManager device table to consult. */
bool KeyCharacterMap::deviceHasKey(int32_t keyCode) {
    KeyCharacterMap* map = getDefault();
    return (map != nullptr) && (map->getDisplayLabel(keyCode) != 0);
}

std::vector<bool> KeyCharacterMap::deviceHasKeys(const std::vector<int>& keyCodes) {
    std::vector<bool> result;
    result.reserve(keyCodes.size());
    for (int code : keyCodes) result.push_back(deviceHasKey(code));
    return result;
}


namespace {

/* android-36 KeyCharacterMap.java:160-191: the display-form accents and the
 * combining characters they stand for. sAccentToCombining/sCombiningToAccent
 * are kept as two tables, mirroring AOSP's addCombining() pair. */
struct AccentMapping { int accent; int combining; };
const AccentMapping kAccentMappings[] = {
    {0x00B4, 0x0301}, {0x02D8, 0x0306}, {0x02C7, 0x030C}, {0x00B8, 0x0327},
    {0x02C6, 0x0302}, {0x1FBD, 0x0313}, {0x02BC, 0x0315}, {0x02D9, 0x0307},
    {0x002E, 0x0323}, {0x02DD, 0x030B}, {0x02CB, 0x0300}, {0x02C0, 0x0309},
    {0x0027, 0x031B}, {0x00AF, 0x0304}, {0x02CD, 0x0331}, {0x02DB, 0x0328},
    {0x02BD, 0x0314}, {0x02DA, 0x030A}, {0x002D, 0x0335}, {0x02DC, 0x0303},
    {0x02BB, 0x0312}, {0x00A8, 0x0308}, {0x02CC, 0x0329},
    /* java:240-246: the legacy spellings and the two preferred accents. */
    {0x0060, 0x0300}, {0x005E, 0x0302}, {0x007E, 0x0303},
    {0x0027, 0x0301}, {0x0022, 0x0308},
};

/* java:233-237: one-way combining -> display-accent mappings. */
const AccentMapping kCombiningOnly[] = {
    {0x0340, 0x02CB}, {0x0341, 0x00B4}, {0x0343, 0x1FBD},
    {0x030D, 0x0027}, {0x030E, 0x0022},
};

/* java:261-278: the stroke modifier's Latin letters are not NFC compositions,
 * so AOSP seeds the dead-key cache by hand. */
struct NonStandardDeadKey { int accent; char16_t base; char16_t result; };
const NonStandardDeadKey kNonStandardDeadKeys[] = {
    {'-', u'D', 0x0110}, {'-', u'G', 0x01E4}, {'-', u'H', 0x0126},
    {'-', u'I', 0x0197}, {'-', u'L', 0x0141}, {'-', u'O', 0x00D8},
    {'-', u'T', 0x0166}, {'-', u'd', 0x0111}, {'-', u'g', 0x01E5},
    {'-', u'h', 0x0127}, {'-', u'i', 0x0268}, {'-', u'l', 0x0142},
    {'-', u'o', 0x00F8}, {'-', u't', 0x0167},
};

/* AOSP fills the tables with SparseIntArray.append(), so a later append for the
 * same key wins (java:240-246 re-spells ' as the acute accent). Scan backwards. */
int combiningOf(int accent) {
    for (int i = (int) (sizeof(kAccentMappings) / sizeof(kAccentMappings[0])) - 1; i >= 0; --i) {
        if (kAccentMappings[i].accent == accent) return kAccentMappings[i].combining;
    }
    return 0;
}

int accentOf(int combining) {
    for (const AccentMapping& m : kCombiningOnly) {
        if (m.combining == combining) return m.accent;
    }
    for (int i = (int) (sizeof(kAccentMappings) / sizeof(kAccentMappings[0])) - 1; i >= 0; --i) {
        if (kAccentMappings[i].combining == combining) return kAccentMappings[i].accent;
    }
    return 0;
}

/* java:575-586: compose (base, combining) through NFC and keep the result only
 * when it collapses to a single code point. */
int composeNfc(int base, int combining) {
    UErrorCode status = U_ZERO_ERROR;
    const UNormalizer2* nfc = unorm2_getNFCInstance(&status);
    if (U_FAILURE(status) || nfc == nullptr) return 0;
    const UChar src[2] = {(UChar) base, (UChar) combining};
    UChar dest[8] = {0};
    status = U_ZERO_ERROR;
    const int32_t length = unorm2_normalize(nfc, src, 2, dest, 8, &status);
    if (U_FAILURE(status) || length <= 0) return 0;
    if (U16_LENGTH(dest[0]) != length) return 0;   /* not one code point */
    return (int) dest[0];
}

} // namespace

/* android-36 KeyCharacterMap.java:431-441. */
int KeyCharacterMap::get(int32_t keyCode, int32_t metaState) const {
    metaState = KeyEvent::normalizeMetaState(metaState);
    const char16_t ch = getCharacter(keyCode, metaState);
    const int accent = accentOf(ch);
    return accent != 0 ? (accent | COMBINING_ACCENT) : (int) ch;
}

/* android-36 KeyCharacterMap.java:599-601. */
int KeyCharacterMap::getCombiningChar(int accent) {
    return combiningOf(accent);
}

/* android-36 KeyCharacterMap.java:562. */
int KeyCharacterMap::getDeadChar(int accent, int c) {
    if (c == accent || 0x20 == c) return accent;    /* java:563-568 */
    for (const NonStandardDeadKey& d : kNonStandardDeadKeys) {
        if (d.accent == accent && d.base == c) return d.result;   /* java:264-277 */
    }
    const int combining = combiningOf(accent);
    if (combining == 0) return 0;                   /* java:570-573 */
    return composeNfc(c, combining);
}

/* android-36 KeyCharacterMap.java:766-774. */
int KeyCharacterMap::getModifierBehavior() const {
    switch (getKeyboardType()) {
        case KEYBOARD_TYPE_FULL:
        case KEYBOARD_TYPE_SPECIAL_FUNCTION:
            return 0;   /* MODIFIER_BEHAVIOR_CHORDED */
        default:
            return 1;   /* MODIFIER_BEHAVIOR_CHORDED_OR_TOGGLED */
    }
}

} // namespace cdroid
