/*
 * Ported from Android android.text.LoginFilter (Apache 2.0).
 */
#include <text/method/loginfilter.h>
#include <text/spannablestringbuilder.h>

namespace cdroid {

LoginFilter::LoginFilter(bool appendInvalid)
    : mAppendInvalid(appendInvalid) {
}

LoginFilter::LoginFilter()
    : mAppendInvalid(false) {
}

CharSequence* LoginFilter::filter(CharSequence* source, int start, int end,
        Spanned* dest, int dstart, int dend) {
    onStart();

    // Scan through beginning characters in dest, calling onInvalidCharacter()
    // for each invalid character.
    for (int i = 0; i < dstart; i++) {
        char16_t c = (char16_t)dest->charAt(i);
        if (!isAllowed(c)) onInvalidCharacter(c);
    }

    // Scan through changed characters rejecting disallowed chars
    SpannableStringBuilder* modification = nullptr;
    int modoff = 0;

    for (int i = start; i < end; i++) {
        char16_t c = (char16_t)source->charAt(i);
        if (isAllowed(c)) {
            // Character allowed.
            modoff++;
        } else {
            if (mAppendInvalid) {
                modoff++;
            } else {
                if (modification == nullptr) {
                    modification = new SpannableStringBuilder(source, start, end);
                    modoff = i - start;
                }

                modification->deleteText(modoff, modoff + 1);
            }

            onInvalidCharacter(c);
        }
    }

    // Scan through remaining characters in dest, calling onInvalidCharacter()
    // for each invalid character.
    for (int i = dend; i < (int)dest->length(); i++) {
        char16_t c = (char16_t)dest->charAt(i);
        if (!isAllowed(c)) onInvalidCharacter(c);
    }

    onStop();

    // Either returns null if we made no changes,
    // or what we wanted to change it to if there were changes.
    return modification;
}

void LoginFilter::onStart() {
}

void LoginFilter::onInvalidCharacter(char16_t /*c*/) {
}

void LoginFilter::onStop() {
}

// ---- LoginFilter.UsernameFilterGMail ----

LoginFilter::UsernameFilterGMail::UsernameFilterGMail()
    : LoginFilter(false) {
}

LoginFilter::UsernameFilterGMail::UsernameFilterGMail(bool appendInvalid)
    : LoginFilter(appendInvalid) {
}

bool LoginFilter::UsernameFilterGMail::isAllowed(char16_t c) {
    // Allow [a-zA-Z0-9.]
    if (u'0' <= c && c <= u'9')
        return true;
    if (u'a' <= c && c <= u'z')
        return true;
    if (u'A' <= c && c <= u'Z')
        return true;
    if (u'.' == c)
        return true;
    return false;
}

// ---- LoginFilter.UsernameFilterGeneric ----

const std::u16string LoginFilter::UsernameFilterGeneric::mAllowed = u"@_-+.";

LoginFilter::UsernameFilterGeneric::UsernameFilterGeneric()
    : LoginFilter(false) {
}

LoginFilter::UsernameFilterGeneric::UsernameFilterGeneric(bool appendInvalid)
    : LoginFilter(appendInvalid) {
}

bool LoginFilter::UsernameFilterGeneric::isAllowed(char16_t c) {
    // Allow [a-zA-Z0-9@.]
    if (u'0' <= c && c <= u'9')
        return true;
    if (u'a' <= c && c <= u'z')
        return true;
    if (u'A' <= c && c <= u'Z')
        return true;
    if (mAllowed.find(c) != std::u16string::npos)
        return true;
    return false;
}

// ---- LoginFilter.PasswordFilterGMail ----

LoginFilter::PasswordFilterGMail::PasswordFilterGMail()
    : LoginFilter(false) {
}

LoginFilter::PasswordFilterGMail::PasswordFilterGMail(bool appendInvalid)
    : LoginFilter(appendInvalid) {
}

// We should reject anything not in the Latin-1 (ISO8859-1) charset
bool LoginFilter::PasswordFilterGMail::isAllowed(char16_t c) {
    if (32 <= c && c <= 127)
        return true; // standard charset
    // if (128 <= c && c <= 159) return true;  // nonstandard (Windows(TM)(R)) charset
    if (160 <= c && c <= 255)
        return true; // extended charset
    return false;
}

} // namespace cdroid
