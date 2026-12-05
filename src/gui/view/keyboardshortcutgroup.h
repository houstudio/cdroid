#ifndef __CDROID_KEYBOARDSHORTCUTGROUP_H__
#define __CDROID_KEYBOARDSHORTCUTGROUP_H__
#include <core/cdroidefs.h>

#include <string>
#include <vector>

#include <core/parcelable.h>
#include <core/parcel.h>
#include <view/keyboardshortcutinfo.h>

namespace cdroid{

/**
 * A group of {@link KeyboardShortcutInfo}.
 *
 * Port notes:
 *  - @Nullable CharSequence label/packageName map to std::string, with null
 *    represented by the empty string.
 *  - List<KeyboardShortcutInfo> maps to std::vector<KeyboardShortcutInfo>
 *    (by value, like AOSP's ArrayList holding references); getItems returns
 *    a read-only view — addItem is the mutation path.
 *  - The @NonNull items parameter is a reference, so AOSP's checkNotNull NPE
 *    is structurally unrepresentable here.
 */
class CDROID_PUBLIC_API KeyboardShortcutGroup : public Parcelable{
private:
    std::string mLabel;
    std::vector<KeyboardShortcutInfo> mItems;
    // The system group looks different UI wise.
    bool mSystemGroup;
    // The package name for the shortcut
    std::string mPackageName;

public:
    /**
     * @param label The title to be used for this group, or null if there is none.
     * @param items The set of items to be included.
     */
    KeyboardShortcutGroup(const std::string& label,
            const std::vector<KeyboardShortcutInfo>& items);

    /**
     * @param label The title to be used for this group, or null if there is none.
     */
    explicit KeyboardShortcutGroup(const std::string& label);

    /**
     * @param label The title to be used for this group, or null if there is none.
     * @param items The set of items to be included.
     * @param isSystemGroup Set this to {@code true} if this is s system group.
     * @hide
     */
    KeyboardShortcutGroup(const std::string& label,
            const std::vector<KeyboardShortcutInfo>& items, bool isSystemGroup);

    /**
     * @param label The title to be used for this group, or null if there is none.
     * @param isSystemGroup Set this to {@code true} if this is s system group.
     * @hide
     */
    KeyboardShortcutGroup(const std::string& label, bool isSystemGroup);

private:
    /** AOSP: private KeyboardShortcutGroup(Parcel source) — used by CREATOR. */
    KeyboardShortcutGroup(Parcel& source);

public:
    /**
     * Returns the label to be used to describe this group.
     */
    std::string getLabel() const;

    /**
     * Returns the list of items included in this group.
     */
    const std::vector<KeyboardShortcutInfo>& getItems() const;

    /** @hide **/
    bool isSystemGroup() const;

    /**
     * @param packageName the name of the package associated with this shortcut.
     * @hide
     */
    void setPackageName(const std::string& packageName);

    /**
     * Return the package name of the app associated with this shortcut.
     * @hide
     */
    std::string getPackageName() const;

    /**
     * Adds an item to the existing list.
     *
     * @param item The item to be added.
     */
    void addItem(const KeyboardShortcutInfo& item);

    int describeContents() override;

    /* Not marked override: Parcelable::writeToParcel's parameter binds to the
       global-scope forward-declared Parcel in core/parcelable.h, so a
       cdroid::Parcel signature cannot match it (same as AbsSavedState). */
    virtual void writeToParcel(Parcel& dest, int flags);

    /** AOSP: Parcelable.Creator<KeyboardShortcutGroup> CREATOR — the factory
        surface reduces to createFromParcel(Parcel). */
    static KeyboardShortcutGroup* createFromParcel(Parcel& source);
};

}/*endof namespace*/
#endif/*__CDROID_KEYBOARDSHORTCUTGROUP_H__*/
