/*
 * Ported from Android android.text.method.NumberKeyListener (Apache 2.0).
 * Abstract base for numeric key listeners: resolves a key to one of the
 * subclass-supplied accepted characters (lookup → KeyEvent.getMatch) and
 * inserts it; also an InputFilter that strips non-accepted chars.
 *
 * The locale-aware static helpers (addDigits/addFormatChars…, which pull in
 * DecimalFormatSymbols/DateFormat) feed the locale-aware Date/Time/DateTime/
 * Digits key listeners.
 */
#ifndef CDROID_NUMBERKEYLISTENER_H
#define CDROID_NUMBERKEYLISTENER_H
#include <core/cdroidefs.h>

#include <text/method/basekeylistener.h>
#include <text/inputfilter.h>
#include <vector>

namespace cdroid {

class Spannable;
class Locale;

class CDROID_PUBLIC_API NumberKeyListener : public BaseKeyListener, public InputFilter {
public:
    // KeyListener: resolve the key to an accepted char and insert it.
    bool onKeyDown(View& view, Editable& content, int keyCode, const KeyEvent& event) override;

    // InputFilter: strip characters not in the accepted set.
    CharSequence* filter(CharSequence* source, int start, int end,
                         Spanned* dest, int dstart, int dend) override;

    // The characters this listener accepts (subclass-supplied).
    virtual std::u16string getAcceptedChars() const = 0;

    // AOSP's Collection<Character>: an insertion-ordered char set
    // (LinkedHashSet) that the locale-aware helpers below fill.
    using CharCollection = std::vector<char16_t>;

    // Locale-aware helpers (NumberKeyListener.java:100-227). Each appends to
    // the collection and returns false when the locale needs something the
    // key-listener machinery cannot express (multi-unit digits, non-BMP
    // chars) — callers then fall back to the compat character set.
    static bool addDigits(CharCollection& collection, const Locale* locale);
    static bool addAmPmChars(CharCollection& collection, const Locale* locale);
    static bool addFormatCharsFromSkeleton(CharCollection& collection, const Locale* locale,
            const std::string& skeleton, const std::string& symbolsToIgnore);
    static bool addFormatCharsFromSkeletons(CharCollection& collection, const Locale* locale,
            const std::vector<std::string>& skeletons, const std::string& symbolsToIgnore);
    // AOSP collectionToArray: the collection as the accepted-chars string.
    static std::u16string collectionToArray(const CharCollection& collection);

protected:
    // Virtual so dialer/date/time subclasses can override the key→char resolution
    // (Android's NumberKeyListener.lookup is an overridable protected method).
    virtual int lookup(const KeyEvent& event, Spannable& content);
    static bool ok(const std::u16string& accept, char16_t c);
    static void addIfAbsent(CharCollection& collection, char16_t c);
};

} // namespace cdroid

#endif // CDROID_NUMBERKEYLISTENER_H
