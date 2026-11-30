#include <view/keyboardshortcutinfo.h>

#include <stdexcept>

#include <core/parcel.h>
#include <view/keyevent.h>

namespace cdroid{

KeyboardShortcutInfo::KeyboardShortcutInfo(const std::string& label, Icon* icon,
        int keycode, int modifiers)
    : mLabel(label), mIcon(icon), mBaseCharacter('\0'), mKeycode(keycode),
      mModifiers(modifiers) {
    // AOSP: checkArgument(keycode >= KeyEvent.KEYCODE_UNKNOWN
    //                     && keycode <= KeyEvent.getMaxKeyCode()).
    // getMaxKeyCode() is KeyEvent.LAST_KEYCODE (KEYCODE_F24); the port exposes
    // the same predicate as KeyEvent::keyCodeIsValid.
    if (!KeyEvent::keyCodeIsValid(keycode)) {
        throw std::invalid_argument("Invalid keycode " + std::to_string(keycode)
                + ": must be in [KEYCODE_UNKNOWN, KeyEvent.getMaxKeyCode()]");
    }
    setParcelName("android.view.KeyboardShortcutInfo");
}

KeyboardShortcutInfo::KeyboardShortcutInfo(const std::string& label, int keycode,
        int modifiers)
    : KeyboardShortcutInfo(label, nullptr, keycode, modifiers) {
}

KeyboardShortcutInfo::KeyboardShortcutInfo(const std::string& label, char baseCharacter,
        int modifiers)
    : KeyboardShortcutInfo(label, nullptr, baseCharacter, modifiers) {
}

KeyboardShortcutInfo::KeyboardShortcutInfo(const std::string& label, Icon* icon,
        char baseCharacter, int modifiers)
    : mLabel(label), mIcon(icon), mBaseCharacter(baseCharacter),
      mKeycode(KeyEvent::KEYCODE_UNKNOWN), mModifiers(modifiers) {
    // AOSP: checkArgument(baseCharacter != Character.MIN_VALUE).
    if (baseCharacter == '\0') {
        throw std::invalid_argument("baseCharacter must not be Character.MIN_VALUE");
    }
    setParcelName("android.view.KeyboardShortcutInfo");
}

KeyboardShortcutInfo::KeyboardShortcutInfo(Parcel& source)
    : mLabel(source.readCharSequence()), mIcon(nullptr),
      mBaseCharacter((char)source.readInt()), mKeycode(source.readInt()),
      mModifiers(source.readInt()) {
    setParcelName("android.view.KeyboardShortcutInfo");
    // AOSP reads the icon between the label and the base character via
    // source.readParcelable(null, Icon.class); deferred — the port has no
    // android.graphics.drawable.Icon class and Parcel::readParcelable never
    // reconstructs (write-marker only), so mIcon stays null here.
}

std::string KeyboardShortcutInfo::getLabel() const {
    return mLabel;
}

Icon* KeyboardShortcutInfo::getIcon() const {
    return mIcon;
}

void KeyboardShortcutInfo::clearIcon() {
    mIcon = nullptr;
}

int KeyboardShortcutInfo::getKeycode() const {
    return mKeycode;
}

char KeyboardShortcutInfo::getBaseCharacter() const {
    return mBaseCharacter;
}

int KeyboardShortcutInfo::getModifiers() const {
    return mModifiers;
}

int KeyboardShortcutInfo::describeContents() {
    return 0;
}

void KeyboardShortcutInfo::writeToParcel(Parcel& dest, int flags) {
    dest.writeCharSequence(mLabel);
    // AOSP: dest.writeParcelable(mIcon, 0); deferred — Icon is not ported and
    // therefore not a port-side Parcelable; keeping the icon out of the wire
    // format matches the reader above.
    dest.writeInt(mBaseCharacter);
    dest.writeInt(mKeycode);
    dest.writeInt(mModifiers);
}

KeyboardShortcutInfo* KeyboardShortcutInfo::createFromParcel(Parcel& source) {
    return new KeyboardShortcutInfo(source);
}

// AOSP KeyboardShortcutInfo.CREATOR ("android.view.KeyboardShortcutInfo").
REGISTER_PARCEL_CREATOR(KeyboardShortcutInfo, "android.view.KeyboardShortcutInfo")

}/*endof namespace*/
