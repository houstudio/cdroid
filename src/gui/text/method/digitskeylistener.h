/*
 * Ported from Android android.text.method.DigitsKeyListener (Apache 2.0).
 * The locale-aware path (DigitsKeyListener.java:158) builds the accepted set
 * from the locale's digits / sign / decimal separator; locale=null is the
 * compatibility path (ASCII digits, '+'/'-' and '.').
 */
#ifndef CDROID_DIGITSKEYLISTENER_H
#define CDROID_DIGITSKEYLISTENER_H
#include <core/cdroidefs.h>

#include <text/method/numberkeylistener.h>
#include <string>

namespace cdroid {

class Locale;

class CDROID_PUBLIC_API DigitsKeyListener : public NumberKeyListener {
public:
    DigitsKeyListener();
    DigitsKeyListener(bool sign, bool decimal);
    explicit DigitsKeyListener(const std::u16string& accepted);
    // AOSP public ctors (DigitsKeyListener.java:117/158); @Nullable locale.
    explicit DigitsKeyListener(const Locale* locale);
    DigitsKeyListener(const Locale* locale, bool sign, bool decimal);

    static DigitsKeyListener* getInstance();
    static DigitsKeyListener* getInstance(bool sign, bool decimal);
    static DigitsKeyListener* getInstance(const std::u16string& accepted);
    static DigitsKeyListener* getInstance(const Locale* locale);
    static DigitsKeyListener* getInstance(const Locale* locale, bool sign, bool decimal);
    // AOSP @hide (DigitsKeyListener.java:310): the listener's settings with
    // the locale replaced (used by TextView.changeListenerLocaleTo).
    static DigitsKeyListener* getInstance(const Locale* locale, DigitsKeyListener* listener);

    int getInputType() const override;
    std::u16string getAcceptedChars() const override;
    CharSequence* filter(CharSequence* source, int start, int end,
                         Spanned* dest, int dstart, int dend) override;

private:
    bool isSignChar(char16_t c) const;
    bool isDecimalPointChar(char16_t c) const;
    void setToCompat();
    void calculateNeedForAdvancedInput();
    static std::u16string stripBidiControls(const std::u16string& sign);

    std::u16string mAccepted;
    const bool mSign;
    const bool mDecimal;
    const bool mStringMode;
    std::u16string mDecimalPointChars;   // "."
    std::u16string mSignChars;           // "-+"
    bool mNeedsAdvancedInput = false;    // AOSP: TYPE_CLASS_TEXT fallback flag
};

} // namespace cdroid

#endif // CDROID_DIGITSKEYLISTENER_H
