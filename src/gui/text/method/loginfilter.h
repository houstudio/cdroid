/*
 * Ported from Android android.text.LoginFilter (Apache 2.0).
 *
 * Abstract class for filtering login-related text (user names and passwords).
 * Deprecated upstream (password requirements should not be hardcoded in
 * clients; the class also does not handle non-BMP characters) — kept for API
 * parity with android.text.
 *
 * A pass of filter() is bracketed by onStart()/onStop(); onInvalidCharacter()
 * fires for every rejected character, both in the untouched prefix/suffix of
 * dest and in the replacement source itself. With appendInvalid the rejected
 * characters are kept in the result; without it they are stripped and filter()
 * returns the pruned replacement, or nullptr when nothing needed changing.
 */
#ifndef CDROID_LOGINFILTER_H
#define CDROID_LOGINFILTER_H
#include <core/cdroidefs.h>

#include <text/inputfilter.h>
#include <string>

namespace cdroid {

class CDROID_PUBLIC_API LoginFilter : public InputFilter {
public:
    class UsernameFilterGMail;
    class UsernameFilterGeneric;
    class PasswordFilterGMail;

    // Base constructor for LoginFilter.
    // @param appendInvalid whether or not to append invalid characters.
    explicit LoginFilter(bool appendInvalid);

    // Default constructor for LoginFilter doesn't append invalid characters.
    LoginFilter();

    /* This method is called when the buffer is going to replace the
     * range dstart..dend of dest with the new text from the range
     * start..end of source.  Returns the CharSequence that we want
     * placed there instead, including an empty string
     * if appropriate, or nullptr to accept the original
     * replacement.  Be careful to not to reject 0-length replacements,
     * as this is what happens when you delete text.
     * The returned pointer (when non-null) is owned by the caller.
     */
    CharSequence* filter(CharSequence* source, int start, int end,
            Spanned* dest, int dstart, int dend) override;

    // Called when we start processing filter.
    virtual void onStart();

    // Called whenever we encounter an invalid character.
    // @param c the invalid character
    virtual void onInvalidCharacter(char16_t c);

    // Called when we're done processing filter.
    virtual void onStop();

    // Returns whether or not we allow character c.
    // Subclasses must override this method.
    virtual bool isAllowed(char16_t c) = 0;

private:
    bool mAppendInvalid;  // whether to append or ignore invalid characters
};

/*
 * This filter rejects characters in the user name that are not compatible
 * with GMail account creation. It prevents the user from entering user names
 * with characters other than [a-zA-Z0-9.].
 *
 * Deprecated upstream — do not encode assumptions about Google account names
 * into client applications.
 */
class CDROID_PUBLIC_API LoginFilter::UsernameFilterGMail : public LoginFilter {
public:
    UsernameFilterGMail();
    explicit UsernameFilterGMail(bool appendInvalid);

    bool isAllowed(char16_t c) override;
};

/*
 * This filter rejects characters in the user name that are not compatible
 * with Google login. It is slightly less restrictive than the above filter
 * in that it allows [a-zA-Z0-9._-+].
 */
class CDROID_PUBLIC_API LoginFilter::UsernameFilterGeneric : public LoginFilter {
public:
    UsernameFilterGeneric();
    explicit UsernameFilterGeneric(bool appendInvalid);

    bool isAllowed(char16_t c) override;

private:
    static const std::u16string mAllowed; // Additional characters
};

/*
 * This filter is compatible with GMail passwords which restricts characters
 * to the Latin-1 (ISO8859-1) char set.
 *
 * Deprecated upstream — do not handle a user's Google password in clients.
 */
class CDROID_PUBLIC_API LoginFilter::PasswordFilterGMail : public LoginFilter {
public:
    PasswordFilterGMail();
    explicit PasswordFilterGMail(bool appendInvalid);

    bool isAllowed(char16_t c) override;
};

} // namespace cdroid

#endif // CDROID_LOGINFILTER_H
