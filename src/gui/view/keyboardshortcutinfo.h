#ifndef __CDROID_KEYBOARDSHORTCUTINFO_H__
#define __CDROID_KEYBOARDSHORTCUTINFO_H__
#include <core/cdroidefs.h>

#include <string>

#include <core/parcelable.h>
#include <core/parcel.h>

namespace cdroid{

/* android.graphics.drawable.Icon — not ported yet; only a nullptr Icon can
   occur, the pointer is stored verbatim (borrowed, not owned). */
class Icon;

/**
 * Information about a Keyboard Shortcut.
 *
 * Port notes:
 *  - @Nullable CharSequence label maps to std::string, with null represented
 *    by the empty string.
 *  - Java's final fields are plain members here (const members would make the
 *    class non-assignable inside containers).
 *  - Parcelable: describeContents/writeToParcel are wired through the port's
 *    Parcel; the icon leg is deferred (see the writeToParcel comment).
 */
class CDROID_PUBLIC_API KeyboardShortcutInfo : public Parcelable{
private:
    std::string mLabel;
    Icon* mIcon;
    char mBaseCharacter;
    int mKeycode;
    int mModifiers;

public:
    /**
     * @param label The label that identifies the action performed by this shortcut.
     * @param icon An icon that identifies the action performed by this shortcut.
     * @param keycode The keycode that triggers the shortcut. This should be a valid constant
     *     defined in {@link KeyEvent}.
     * @param modifiers The set of modifiers that, combined with the key, trigger the shortcut.
     *     These should be a combination of {@link KeyEvent#META_CTRL_ON},
     *     {@link KeyEvent#META_SHIFT_ON}, {@link KeyEvent#META_META_ON},
     *     {@link KeyEvent#META_ALT_ON}, {@link KeyEvent#META_FUNCTION_ON} and
     *     {@link KeyEvent#META_SYM_ON}.
     *
     * @hide
     */
    KeyboardShortcutInfo(const std::string& label, Icon* icon, int keycode, int modifiers);

    /**
     * @param label The label that identifies the action performed by this shortcut.
     * @param keycode The keycode that triggers the shortcut. This should be a valid constant
     *     defined in {@link KeyEvent}.
     * @param modifiers The set of modifiers that, combined with the key, trigger the shortcut.
     */
    KeyboardShortcutInfo(const std::string& label, int keycode, int modifiers);

    /**
     * @param label The label that identifies the action performed by this shortcut.
     * @param baseCharacter The character that triggers the shortcut.
     * @param modifiers The set of modifiers that, combined with the key, trigger the shortcut.
     */
    KeyboardShortcutInfo(const std::string& label, char baseCharacter, int modifiers);

    /**
     * @param label The label that identifies the action performed by this shortcut.
     * @param icon An icon that identifies the action performed by this shortcut.
     * @param baseCharacter The character that triggers the shortcut.
     * @param modifiers The set of modifiers that, combined with the key, trigger the shortcut.
     *
     * @hide
     */
    KeyboardShortcutInfo(const std::string& label, Icon* icon, char baseCharacter, int modifiers);

private:
    /** AOSP: private KeyboardShortcutInfo(Parcel source) — used by CREATOR. */
    KeyboardShortcutInfo(Parcel& source);

public:
    /**
     * Returns the label to be used to describe this shortcut.
     */
    std::string getLabel() const;

    /**
     * Returns the icon to be used to describe this shortcut.
     *
     * @hide
     */
    Icon* getIcon() const;

    /**
     * Removes an icon that was previously set.
     *
     * @hide
     */
    void clearIcon();

    /**
     * Returns the base keycode that, combined with the modifiers, triggers this shortcut. If the
     * base character was set instead, returns {@link KeyEvent#KEYCODE_UNKNOWN}. Valid keycodes are
     * defined as constants in {@link KeyEvent}.
     */
    int getKeycode() const;

    /**
     * Returns the base character that, combined with the modifiers, triggers this shortcut. If the
     * keycode was set instead, returns {@link Character#MIN_VALUE}.
     */
    char getBaseCharacter() const;

    /**
     * Returns the set of modifiers that, combined with the key, trigger this shortcut. These can
     * be a combination of {@link KeyEvent#META_CTRL_ON}, {@link KeyEvent#META_SHIFT_ON},
     * {@link KeyEvent#META_META_ON}, {@link KeyEvent#META_ALT_ON},
     * {@link KeyEvent#META_FUNCTION_ON} and {@link KeyEvent#META_SYM_ON}.
     */
    int getModifiers() const;

    int describeContents() override;

    /* Not marked override: Parcelable::writeToParcel's parameter binds to the
       global-scope forward-declared Parcel in core/parcelable.h, so a
       cdroid::Parcel signature cannot match it (same as AbsSavedState). */
    virtual void writeToParcel(Parcel& dest, int flags);

    /** AOSP: Parcelable.Creator<KeyboardShortcutInfo> CREATOR — the factory
        surface reduces to createFromParcel(Parcel). */
    static KeyboardShortcutInfo* createFromParcel(Parcel& source);
};

}/*endof namespace*/
#endif/*__CDROID_KEYBOARDSHORTCUTINFO_H__*/
