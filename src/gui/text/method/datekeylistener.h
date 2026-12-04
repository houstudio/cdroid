/*
 * Ported from Android android.text.method.DateKeyListener (Apache 2.0).
 *
 * For entering dates in a text field.
 *
 * The locale-aware path (DateKeyListener(Locale), DateKeyListener.java:70)
 * builds the accepted characters from the locale's digits plus the non-pattern
 * characters of its "yMd"/"yM"/"Md" date skeletons; locale=null is the
 * deprecated compat path using the static CHARACTERS set.
 *
 * As with all KeyListener implementations, only hardware keyboards are concerned.
 */
#ifndef CDROID_DATEKEYLISTENER_H
#define CDROID_DATEKEYLISTENER_H
#include <core/cdroidefs.h>

#include <text/method/numberkeylistener.h>
#include <string>

namespace cdroid {

class Locale;

class CDROID_PUBLIC_API DateKeyListener : public NumberKeyListener {
public:
    // The characters accepted by a date field (Android: the deprecated
    // locale-independent CHARACTERS).
    static const std::u16string CHARACTERS;

    // AOSP deprecated getInstance() == getInstance(null).
    DateKeyListener();
    explicit DateKeyListener(const Locale* locale);   // AOSP DateKeyListener(Locale)

    static DateKeyListener* getInstance();
    static DateKeyListener* getInstance(const Locale* locale);

    int getInputType() const override;
    std::u16string getAcceptedChars() const override;

private:
    std::u16string mCharacters;
    bool mNeedsAdvancedInput = false;
};

} // namespace cdroid

#endif // CDROID_DATEKEYLISTENER_H
