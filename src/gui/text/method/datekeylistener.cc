/*
 * Ported from Android android.text.method.DateKeyListener (Apache 2.0).
 * Compat + locale-aware paths; see header.
 */
#include <text/method/datekeylistener.h>
#include <text/inputtype.h>
#include <content/Locale.h>
#include <map>

namespace cdroid {

// Android CHARACTERS = { '0'..'9', '/', '-', '.' }
const std::u16string DateKeyListener::CHARACTERS = u"0123456789/-.";

namespace {
// AOSP SYMBOLS_TO_IGNORE / SKELETONS (DateKeyListener.java:63-64).
const std::string SYMBOLS_TO_IGNORE = "yMLd";
const std::vector<std::string> SKELETONS = { "yMd", "yM", "Md" };

// AOSP sInstanceCache: one listener per locale (plus the null row), never
// deleted. Keyed by language tag.
std::map<std::string, DateKeyListener*>& instanceCache() {
    // Never destroyed, like the cached listeners themselves (Android
    // semantics; see digitskeylistener.cc for the valgrind rationale).
    static auto* c = new std::map<std::string, DateKeyListener*>();
    return *c;
}
} // namespace

DateKeyListener::DateKeyListener()
    : DateKeyListener(nullptr) {
}

// AOSP DateKeyListener(Locale) (DateKeyListener.java:70).
DateKeyListener::DateKeyListener(const Locale* locale) {
    CharCollection chars;
    // First add the digits, then add all the non-pattern characters seen in the pattern for
    // "yMd", which is supposed to only have numerical fields.
    const bool success = NumberKeyListener::addDigits(chars, locale)
                         && NumberKeyListener::addFormatCharsFromSkeletons(
                                 chars, locale, SKELETONS, SYMBOLS_TO_IGNORE);
    if (success) {
        mCharacters = NumberKeyListener::collectionToArray(chars);
        // AOSP: !ArrayUtils.containsAll(CHARACTERS, mCharacters) — advanced
        // input (TYPE_CLASS_TEXT) when the accepted set goes beyond CHARACTERS.
        mNeedsAdvancedInput = false;
        for (char16_t c : mCharacters) {
            if (CHARACTERS.find(c) == std::u16string::npos) {
                mNeedsAdvancedInput = true;
                break;
            }
        }
    } else {
        mCharacters = CHARACTERS;
        mNeedsAdvancedInput = false;
    }
}

DateKeyListener* DateKeyListener::getInstance() {
    return getInstance(nullptr);
}

DateKeyListener* DateKeyListener::getInstance(const Locale* locale) {
    const std::string tag = locale != nullptr ? locale->toLanguageTag() : std::string();
    DateKeyListener*& instance = instanceCache()[tag];
    if (instance == nullptr) {
        instance = new DateKeyListener(locale);
    }
    return instance;
}

int DateKeyListener::getInputType() const {
    if (mNeedsAdvancedInput) {
        return InputType::TYPE_CLASS_TEXT | InputType::TYPE_TEXT_VARIATION_NORMAL;
    } else {
        return InputType::TYPE_CLASS_DATETIME | InputType::TYPE_DATETIME_VARIATION_DATE;
    }
}

std::u16string DateKeyListener::getAcceptedChars() const {
    return mCharacters;
}

REGISTER_KEYLISTENER(DateKeyListener, "android.text.method.DateKeyListener")

} // namespace cdroid

