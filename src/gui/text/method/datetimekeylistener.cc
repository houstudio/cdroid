/*
 * Ported from Android android.text.method.DateTimeKeyListener (Apache 2.0).
 * Compat + locale-aware paths; see header.
 */
#include <text/method/datetimekeylistener.h>
#include <text/inputtype.h>
#include <content/Locale.h>
#include <map>

namespace cdroid {

// Android CHARACTERS = { '0'..'9', 'a', 'm', 'p', ':', '/', '-', ' ' }
const std::u16string DateTimeKeyListener::CHARACTERS = u"0123456789amp:/- ";

namespace {
// AOSP SYMBOLS_TO_IGNORE / skeletons (DateTimeKeyListener.java:66-68).
const std::string SYMBOLS_TO_IGNORE = "yMLdahHKkms";
const std::string SKELETON_12HOUR = "yMdhms";
const std::string SKELETON_24HOUR = "yMdHms";

std::map<std::string, DateTimeKeyListener*>& instanceCache() {
    // Never destroyed, like the cached listeners themselves (Android
    // semantics; see digitskeylistener.cc for the valgrind rationale).
    static auto* c = new std::map<std::string, DateTimeKeyListener*>();
    return *c;
}
} // namespace

DateTimeKeyListener::DateTimeKeyListener()
    : DateTimeKeyListener(nullptr) {
}

// AOSP DateTimeKeyListener(Locale) (DateTimeKeyListener.java:73).
DateTimeKeyListener::DateTimeKeyListener(const Locale* locale) {
    CharCollection chars;
    // First add the digits. Then, add all the character in AM and PM markers. Finally, add all
    // the non-pattern characters seen in the patterns for "yMdhms" and "yMdHms".
    const bool success = NumberKeyListener::addDigits(chars, locale)
                         && NumberKeyListener::addAmPmChars(chars, locale)
                         && NumberKeyListener::addFormatCharsFromSkeleton(
                                 chars, locale, SKELETON_12HOUR, SYMBOLS_TO_IGNORE)
                         && NumberKeyListener::addFormatCharsFromSkeleton(
                                 chars, locale, SKELETON_24HOUR, SYMBOLS_TO_IGNORE);
    if (success) {
        mCharacters = NumberKeyListener::collectionToArray(chars);
        if (locale != nullptr && locale->getLanguage() == "en") {
            // For backward compatibility reasons, assume we don't need advanced input for
            // English locales, although English locales literally also need a comma and perhaps
            // uppercase letters for AM and PM.
            mNeedsAdvancedInput = false;
        } else {
            // AOSP: !ArrayUtils.containsAll(CHARACTERS, mCharacters).
            mNeedsAdvancedInput = false;
            for (char16_t c : mCharacters) {
                if (CHARACTERS.find(c) == std::u16string::npos) {
                    mNeedsAdvancedInput = true;
                    break;
                }
            }
        }
    } else {
        mCharacters = CHARACTERS;
        mNeedsAdvancedInput = false;
    }
}

DateTimeKeyListener* DateTimeKeyListener::getInstance() {
    return getInstance(nullptr);
}

DateTimeKeyListener* DateTimeKeyListener::getInstance(const Locale* locale) {
    const std::string tag = locale != nullptr ? locale->toLanguageTag() : std::string();
    DateTimeKeyListener*& instance = instanceCache()[tag];
    if (instance == nullptr) {
        instance = new DateTimeKeyListener(locale);
    }
    return instance;
}

int DateTimeKeyListener::getInputType() const {
    if (mNeedsAdvancedInput) {
        return InputType::TYPE_CLASS_TEXT | InputType::TYPE_TEXT_VARIATION_NORMAL;
    } else {
        return InputType::TYPE_CLASS_DATETIME | InputType::TYPE_DATETIME_VARIATION_NORMAL;
    }
}

std::u16string DateTimeKeyListener::getAcceptedChars() const {
    return mCharacters;
}

REGISTER_KEYLISTENER(DateTimeKeyListener, "android.text.method.DateTimeKeyListener")

} // namespace cdroid

