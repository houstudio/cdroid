#include <view/keyboardshortcutgroup.h>

#include <core/parcel.h>

namespace cdroid{

KeyboardShortcutGroup::KeyboardShortcutGroup(const std::string& label,
        const std::vector<KeyboardShortcutInfo>& items)
    : mLabel(label), mItems(items), mSystemGroup(false) {
    // AOSP: mItems = new ArrayList<>(checkNotNull(items)); the copy above is
    // the ArrayList copy — checkNotNull is unrepresentable with a reference.
}

KeyboardShortcutGroup::KeyboardShortcutGroup(const std::string& label)
    : KeyboardShortcutGroup(label, std::vector<KeyboardShortcutInfo>()) {
    // AOSP: this(label, Collections.emptyList()).
}

KeyboardShortcutGroup::KeyboardShortcutGroup(const std::string& label,
        const std::vector<KeyboardShortcutInfo>& items, bool isSystemGroup)
    : mLabel(label), mItems(items), mSystemGroup(isSystemGroup) {
}

KeyboardShortcutGroup::KeyboardShortcutGroup(const std::string& label, bool isSystemGroup)
    : KeyboardShortcutGroup(label, std::vector<KeyboardShortcutInfo>(), isSystemGroup) {
    // AOSP: this(label, Collections.emptyList(), isSystemGroup).
}

KeyboardShortcutGroup::KeyboardShortcutGroup(Parcel& source)
    : mLabel(source.readCharSequence()), mItems(), mSystemGroup(source.readInt() == 1),
      mPackageName(source.readCharSequence()) {
    // AOSP reads the typed item list between the label and mSystemGroup via
    // source.readTypedList(mItems, KeyboardShortcutInfo.CREATOR); deferred —
    // Parcel has no typed-list channel and its reads never reconstruct
    // (write-marker only), so mItems stays empty here.
}

std::string KeyboardShortcutGroup::getLabel() const {
    return mLabel;
}

const std::vector<KeyboardShortcutInfo>& KeyboardShortcutGroup::getItems() const {
    return mItems;
}

bool KeyboardShortcutGroup::isSystemGroup() const {
    return mSystemGroup;
}

void KeyboardShortcutGroup::setPackageName(const std::string& packageName) {
    mPackageName = packageName;
}

std::string KeyboardShortcutGroup::getPackageName() const {
    return mPackageName;
}

void KeyboardShortcutGroup::addItem(const KeyboardShortcutInfo& item) {
    mItems.push_back(item);
}

int KeyboardShortcutGroup::describeContents() {
    return 0;
}

void KeyboardShortcutGroup::writeToParcel(Parcel& dest, int flags) {
    dest.writeCharSequence(mLabel);
    // AOSP: dest.writeTypedList(mItems); deferred — Parcel has no typed-list
    // channel (its parcelable writes are creator-name markers only and
    // nothing reconstructs on read), so no item wire format is emitted yet;
    // keeping it out matches the reader above.
    dest.writeInt(mSystemGroup ? 1 : 0);
    dest.writeCharSequence(mPackageName);
}

KeyboardShortcutGroup* KeyboardShortcutGroup::createFromParcel(Parcel& source) {
    return new KeyboardShortcutGroup(source);
}

}/*endof namespace*/
