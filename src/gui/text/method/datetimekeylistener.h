/*
 * Ported from Android android.text.method.DateTimeKeyListener (Apache 2.0).
 *
 * For entering dates and times in the same text field.
 *
 * The locale-aware path (DateTimeKeyListener(Locale), DateTimeKeyListener.java:73)
 * builds the accepted characters from the locale's digits, its AM/PM markers,
 * and the non-pattern characters of its "yMdhms"/"yMdHms" skeletons;
 * locale=null is the deprecated compat path using the static CHARACTERS set.
 *
 * As with all KeyListener implementations, only hardware keyboards are concerned.
 */
#ifndef CDROID_DATETIMEKEYLISTENER_H
#define CDROID_DATETIMEKEYLISTENER_H
#include <core/cdroidefs.h>

#include <text/method/numberkeylistener.h>
#include <string>

namespace cdroid {

class Locale;

class CDROID_PUBLIC_API DateTimeKeyListener : public NumberKeyListener {
public:
    // The characters accepted by a date+time field (Android: the deprecated
    // locale-independent CHARACTERS).
    static const std::u16string CHARACTERS;

    // AOSP deprecated getInstance() == getInstance(null).
    DateTimeKeyListener();
    explicit DateTimeKeyListener(const Locale* locale);  // AOSP DateTimeKeyListener(Locale)

    static DateTimeKeyListener* getInstance();
    static DateTimeKeyListener* getInstance(const Locale* locale);

    int getInputType() const override;
    std::u16string getAcceptedChars() const override;

private:
    std::u16string mCharacters;
    bool mNeedsAdvancedInput = false;
};

} // namespace cdroid

#endif // CDROID_DATETIMEKEYLISTENER_H
