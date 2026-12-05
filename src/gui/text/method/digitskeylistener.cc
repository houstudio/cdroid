/*
 * Ported from Android android.text.method.DigitsKeyListener (Apache 2.0).
 * Compat (locale=null) + locale-aware paths; see header.
 */
#include <text/method/digitskeylistener.h>
#include <text/spannablestringbuilder.h>
#include <text/inputtype.h>
#include <text/textutils.h>
#include <content/Locale.h>
#include <content/decimalformatsymbols.h>
#include <array>
#include <map>

namespace cdroid {

namespace {
// COMPATIBILITY_CHARACTERS[kind], kind = (sign?1:0)|(decimal?2:0).
const std::u16string COMPAT[4] = {
    u"0123456789",
    u"0123456789-+",
    u"0123456789.",
    u"0123456789-+."
};

// AOSP sLocaleInstanceCache (DigitsKeyListener.java:269): one row of the
// (sign, decimal) variants per locale, keyed by language tag; locale=null is
// the "" row. Never deleted, like Android's.
std::map<std::string, std::array<DigitsKeyListener*, 4>>& localeInstanceCache() {
    // Intentionally never destroyed: the cached listeners are never deleted
    // (Android semantics), and a normally-destructed static map would erase
    // the pointers at exit, turning those singletons into valgrind
    // definite-lost records.
    static auto* c = new std::map<std::string, std::array<DigitsKeyListener*, 4>>();
    return *c;
}

// String-mode cache (Android's sStringInstanceCache).
std::map<std::u16string, DigitsKeyListener*>& stringCache() {
    static auto* c = new std::map<std::u16string, DigitsKeyListener*>();  // never destroyed, ditto
    return *c;
}
} // namespace

DigitsKeyListener::DigitsKeyListener()
    : DigitsKeyListener(false, false) {
}

// AOSP DigitsKeyListener(Locale) (DigitsKeyListener.java:117).
DigitsKeyListener::DigitsKeyListener(const Locale* locale)
    : DigitsKeyListener(locale, false, false) {
}

DigitsKeyListener::DigitsKeyListener(bool sign, bool decimal)
    : DigitsKeyListener(nullptr, sign, decimal) {
}

DigitsKeyListener::DigitsKeyListener(const std::u16string& accepted)
    : mAccepted(accepted), mSign(false), mDecimal(false), mStringMode(true),
      mDecimalPointChars(u"."), mSignChars(u"-+") {
    // AOSP (DigitsKeyListener.java:214): string mode never needs advanced input.
}

// AOSP DigitsKeyListener(Locale, boolean, boolean) (DigitsKeyListener.java:158).
DigitsKeyListener::DigitsKeyListener(const Locale* locale, bool sign, bool decimal)
    : mSign(sign), mDecimal(decimal), mStringMode(false),
      mDecimalPointChars(u"."), mSignChars(u"-+") {
    if (locale == nullptr) {
        setToCompat();
        return;
    }
    CharCollection chars;
    const bool digitsOk = NumberKeyListener::addDigits(chars, locale);
    if (!digitsOk) {
        setToCompat();
        return;
    }
    if (sign || decimal) {
        const DecimalFormatSymbols symbols = DecimalFormatSymbols::getInstance(*locale);
        if (sign) {
            const std::u16string minusString =
                    stripBidiControls(TextUtils::utf8_utf16(symbols.getMinusSignString()));
            const std::u16string plusString =
                    stripBidiControls(TextUtils::utf8_utf16(symbols.getPlusSignString()));
            if (minusString.size() != 1 || plusString.size() != 1) {
                // non-BMP and multi-character signs are not supported.
                setToCompat();
                return;
            }
            const char16_t minus = minusString[0];
            const char16_t plus = plusString[0];
            NumberKeyListener::addIfAbsent(chars, minus);
            NumberKeyListener::addIfAbsent(chars, plus);
            mSignChars.assign(1, minus);
            mSignChars.push_back(plus);

            constexpr char16_t MINUS_SIGN  = u'−';
            constexpr char16_t EN_DASH     = u'–';
            constexpr char16_t HYPHEN_MINUS = u'-';
            if (minus == MINUS_SIGN || minus == EN_DASH) {
                // If the minus sign is U+2212 MINUS SIGN or U+2013 EN DASH, we also need to
                // accept the ASCII hyphen-minus.
                NumberKeyListener::addIfAbsent(chars, HYPHEN_MINUS);
                mSignChars.push_back(HYPHEN_MINUS);
            }
        }
        if (decimal) {
            const std::u16string separatorString =
                    TextUtils::utf8_utf16(symbols.getDecimalSeparatorString());
            if (separatorString.size() != 1) {
                // non-BMP and multi-character decimal separators are not supported.
                setToCompat();
                return;
            }
            const char16_t separatorChar = separatorString[0];
            NumberKeyListener::addIfAbsent(chars, separatorChar);
            mDecimalPointChars.assign(1, separatorChar);
        }
    }
    mAccepted = NumberKeyListener::collectionToArray(chars);
    calculateNeedForAdvancedInput();
}

DigitsKeyListener* DigitsKeyListener::getInstance() {
    return getInstance(false, false);
}

DigitsKeyListener* DigitsKeyListener::getInstance(bool sign, bool decimal) {
    return getInstance(nullptr, sign, decimal);
}

DigitsKeyListener* DigitsKeyListener::getInstance(const std::u16string& accepted) {
    auto& cache = stringCache();
    auto it = cache.find(accepted);
    if (it != cache.end()) return it->second;
    DigitsKeyListener* result = new DigitsKeyListener(accepted);
    cache[accepted] = result;
    return result;
}

DigitsKeyListener* DigitsKeyListener::getInstance(const Locale* locale) {
    return getInstance(locale, false, false);
}

// AOSP getInstance(Locale, boolean, boolean) (DigitsKeyListener.java:265).
DigitsKeyListener* DigitsKeyListener::getInstance(const Locale* locale, bool sign, bool decimal) {
    const int kind = (sign ? 1 : 0) | (decimal ? 2 : 0);
    const std::string tag = locale != nullptr ? locale->toLanguageTag() : std::string();
    std::array<DigitsKeyListener*, 4>& row = localeInstanceCache()[tag];
    if (row[kind] == nullptr) {
        row[kind] = new DigitsKeyListener(locale, sign, decimal);
    }
    return row[kind];
}

// AOSP getInstance(Locale, DigitsKeyListener) (DigitsKeyListener.java:310).
DigitsKeyListener* DigitsKeyListener::getInstance(const Locale* locale, DigitsKeyListener* listener) {
    if (listener->mStringMode) {
        return listener; // string-mode DigitsKeyListeners have no locale.
    } else {
        return getInstance(locale, listener->mSign, listener->mDecimal);
    }
}

// AOSP setToCompat (DigitsKeyListener.java:121).
void DigitsKeyListener::setToCompat() {
    mDecimalPointChars = u".";   // AOSP DEFAULT_DECIMAL_POINT_CHARS
    mSignChars = u"-+";          // AOSP DEFAULT_SIGN_CHARS
    const int kind = (mSign ? 1 : 0) | (mDecimal ? 2 : 0);
    mAccepted = COMPAT[kind];
    mNeedsAdvancedInput = false;
}

// AOSP calculateNeedForAdvancedInput (DigitsKeyListener.java:129): advanced
// input is needed when the accepted set goes beyond the compat characters
// (ArrayUtils.containsAll(COMPATIBILITY_CHARACTERS[kind], mAccepted)).
void DigitsKeyListener::calculateNeedForAdvancedInput() {
    const int kind = (mSign ? 1 : 0) | (mDecimal ? 2 : 0);
    const std::u16string& compat = COMPAT[kind];
    for (char16_t c : mAccepted) {
        if (compat.find(c) == std::u16string::npos) {
            mNeedsAdvancedInput = true;
            return;
        }
    }
    mNeedsAdvancedInput = false;
}

// AOSP stripBidiControls (DigitsKeyListener.java:136): drops the bidi-control
// characters ICU's UCharacter.hasBinaryProperty(BIDI_CONTROL) reports — a
// closed set (ALM, LRM/RLM, LRO/RLO/PDF, and the isolated initiators).
std::u16string DigitsKeyListener::stripBidiControls(const std::u16string& sign) {
    static const std::u16string CONTROLS =
            u"\u061C"                // Arabic letter mark (ALM)
            u"\u200E\u200F"        // LRM / RLM
            u"\u202A\u202B\u202C\u202D\u202E"  // LRE/RLE/PDF/LRO/RLO
            u"\u2066\u2067\u2068\u2069";      // LRI/RLI/FSI/PDI
    std::u16string result;
    for (char16_t c : sign) {
        if (CONTROLS.find(c) == std::u16string::npos) {
            result.push_back(c);
        }
    }
    return result;
}

int DigitsKeyListener::getInputType() const {
    // AOSP getInputType (DigitsKeyListener.java:326): advanced input switches
    // the field to plain text (the digits are not on the keyboard).
    int contentType;
    if (mNeedsAdvancedInput) {
        contentType = InputType::TYPE_CLASS_TEXT | InputType::TYPE_TEXT_VARIATION_NORMAL;
    } else {
        contentType = InputType::TYPE_CLASS_NUMBER;
        if (mSign)    contentType |= InputType::TYPE_NUMBER_FLAG_SIGNED;
        if (mDecimal) contentType |= InputType::TYPE_NUMBER_FLAG_DECIMAL;
    }
    return contentType;
}

std::u16string DigitsKeyListener::getAcceptedChars() const {
    return mAccepted;
}

bool DigitsKeyListener::isSignChar(char16_t c) const {
    return mSignChars.find(c) != std::u16string::npos;
}

bool DigitsKeyListener::isDecimalPointChar(char16_t c) const {
    return mDecimalPointChars.find(c) != std::u16string::npos;
}

CharSequence* DigitsKeyListener::filter(CharSequence* source, int start, int end,
                                         Spanned* dest, int dstart, int dend) {
    CharSequence* out = NumberKeyListener::filter(source, start, end, dest, dstart, dend);

    if (!mSign && !mDecimal) {
        return out;
    }

    if (out != nullptr) {
        source = out;
        start = 0;
        end = (int)out->length();
    }

    int sign = -1;
    int decimal = -1;
    const int dlen = (int)dest->length();

    // Find out if the existing text has sign or decimal point characters.
    for (int i = 0; i < dstart; i++) {
        const char16_t c = (char16_t)dest->charAt(i);
        if (isSignChar(c)) {
            sign = i;
        } else if (isDecimalPointChar(c)) {
            decimal = i;
        }
    }
    for (int i = dend; i < dlen; i++) {
        const char16_t c = (char16_t)dest->charAt(i);
        if (isSignChar(c)) {
            return new SpannableStringBuilder();   // Android returns "" — nothing before a sign.
        } else if (isDecimalPointChar(c)) {
            decimal = i;
        }
    }

    // Strip sign/decimal from source as needed (sign must be first char; only one
    // decimal). Reverse order so offsets stay stable.
    SpannableStringBuilder* stripped = nullptr;

    for (int i = end - 1; i >= start; i--) {
        const char16_t c = (char16_t)source->charAt(i);
        bool strip = false;

        if (isSignChar(c)) {
            if (i != start || dstart != 0) {
                strip = true;
            } else if (sign >= 0) {
                strip = true;
            } else {
                sign = i;
            }
        } else if (isDecimalPointChar(c)) {
            if (decimal >= 0) {
                strip = true;
            } else {
                decimal = i;
            }
        }

        if (strip) {
            if (end == start + 1) {
                return new SpannableStringBuilder();   // only one char, and it was stripped
            }
            if (stripped == nullptr) {
                // Span-carrying slice copy (AOSP builds from source so spans
                // survive the strip; source may already be the NumberKeyListener
                // result, whose spans are relative to its own [0, len)).
                stripped = new SpannableStringBuilder(source, start, end);
            }
            stripped->Delete(i - start, i + 1 - start);
        }
    }

    if (stripped != nullptr) {
        return stripped;
    } else if (out != nullptr) {
        return out;
    } else {
        return nullptr;
    }
}

REGISTER_KEYLISTENER(DigitsKeyListener, "android.text.method.DigitsKeyListener")

} // namespace cdroid

