/*
 * Ported from Android android.text.method.TimeKeyListener (Apache 2.0).
 *
 * For entering times in a text field.
 *
 * The locale-aware path (TimeKeyListener(Locale), TimeKeyListener.java:70)
 * builds the accepted characters from the locale's digits, its AM/PM markers,
 * and the non-pattern characters of its "hms"/"Hms" time skeletons;
 * locale=null is the deprecated compat path using the static CHARACTERS set.
 *
 * As with all KeyListener implementations, only hardware keyboards are concerned.
 */
#ifndef CDROID_TIMEKEYLISTENER_H
#define CDROID_TIMEKEYLISTENER_H
#include <core/cdroidefs.h>

#include <text/method/numberkeylistener.h>
#include <string>

namespace cdroid {

class Locale;

class CDROID_PUBLIC_API TimeKeyListener : public NumberKeyListener {
public:
    // The characters accepted by a time field (Android: the deprecated
    // locale-independent CHARACTERS).
    static const std::u16string CHARACTERS;

    // AOSP deprecated getInstance() == getInstance(null).
    TimeKeyListener();
    explicit TimeKeyListener(const Locale* locale);   // AOSP TimeKeyListener(Locale)

    static TimeKeyListener* getInstance();
    static TimeKeyListener* getInstance(const Locale* locale);

    int getInputType() const override;
    std::u16string getAcceptedChars() const override;

private:
    std::u16string mCharacters;
    bool mNeedsAdvancedInput = false;
};

} // namespace cdroid

#endif // CDROID_TIMEKEYLISTENER_H
