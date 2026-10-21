/*
 * Ported from Android android.text.method.NumberKeyListener (Apache 2.0).
 */
#include <text/method/numberkeylistener.h>
#include <text/editable.h>
#include <text/spannablestringbuilder.h>
#include <text/selection.h>
#include <text/textutils.h>
#include <text/character.h>
#include <view/keyevent.h>
#include <content/Locale.h>
#include <content/dateformat.h>
#include <content/dateformatsymbols.h>
#include <content/decimalformatsymbols.h>
#include <algorithm>

namespace cdroid {

namespace {
constexpr char16_t SINGLE_QUOTE = u'\'';
// AOSP NumberKeyListener.DATE_TIME_FORMAT_SYMBOLS (NumberKeyListener.java:167).
const std::u16string DATE_TIME_FORMAT_SYMBOLS = u"GyYuUrQqMLlwWdDFgEecabBhHKkjJCmsSAzZOvVXx";
}

void NumberKeyListener::addIfAbsent(CharCollection& collection, char16_t c) {
    if (std::find(collection.begin(), collection.end(), c) == collection.end()) {
        collection.push_back(c);
    }
}

// AOSP NumberKeyListener.addDigits (NumberKeyListener.java:100).
bool NumberKeyListener::addDigits(CharCollection& collection, const Locale* locale) {
    if (locale == nullptr) {
        return false;
    }
    // Hold the symbols object by value: getInstance returns it by value, and
    // binding getDigitStrings()'s member reference straight to the temporary
    // would dangle at the semicolon.
    const DecimalFormatSymbols symbols = DecimalFormatSymbols::getInstance(*locale);
    const std::vector<std::string>& digits = symbols.getDigitStrings();
    for (int i = 0; i < 10; i++) {
        // AOSP tests digits[i].length() > 1 on the UTF-16 string; ours are
        // UTF-8, so "exactly one code unit" after conversion is the same test
        // (and also rejects empty data).
        const std::u16string digit = TextUtils::utf8_utf16(digits[i]);
        if (digit.size() != 1) { // multi-codeunit digits. Not supported.
            return false;
        }
        addIfAbsent(collection, digit[0]);
    }
    return true;
}

// AOSP NumberKeyListener.addAmPmChars (NumberKeyListener.java:213).
bool NumberKeyListener::addAmPmChars(CharCollection& collection, const Locale* locale) {
    if (locale == nullptr) {
        return false;
    }
    // Same value-hold as addDigits: getAmPmStrings() returns a member
    // reference, so the symbols object must outlive this function's use.
    const DateFormatSymbols symbols(*locale);
    const std::vector<std::string>& amPm = symbols.getAmPmStrings();
    for (size_t i = 0; i < amPm.size(); i++) {
        const std::u16string marker = TextUtils::utf8_utf16(amPm[i]);
        for (size_t j = 0; j < marker.size(); j++) {
            const char16_t ch = marker[j];
            // AOSP tests isBmpCodePoint on the UTF-16 code unit (always in
            // range); the surrogate test is the form that can actually fire.
            if (Character::isSurrogate(ch)) {  // We don't support non-BMP characters.
                return false;
            }
            addIfAbsent(collection, ch);
        }
    }
    return true;
}

// AOSP NumberKeyListener.addFormatCharsFromSkeleton (NumberKeyListener.java:170).
bool NumberKeyListener::addFormatCharsFromSkeleton(CharCollection& collection, const Locale* locale,
        const std::string& skeleton, const std::string& symbolsToIgnore) {
    if (locale == nullptr) {
        return false;
    }
    const std::u16string pattern =
            TextUtils::utf8_utf16(DateFormat::getBestDateTimePattern(*locale, skeleton));
    const std::u16string ignore = TextUtils::utf8_utf16(symbolsToIgnore);
    bool outsideQuotes = true;
    for (size_t i = 0; i < pattern.size(); i++) {
        const char16_t ch = pattern[i];
        if (Character::isSurrogate(ch)) { // characters outside BMP are not supported.
            return false;
        } else if (ch == SINGLE_QUOTE) {
            outsideQuotes = !outsideQuotes;
            // Single quote characters should be considered if and only if they follow
            // another single quote.
            if (i == 0 || pattern[i - 1] != SINGLE_QUOTE) {
                continue;
            }
        }

        if (outsideQuotes) {
            if (ignore.find(ch) != std::u16string::npos) {
                // Skip expected pattern characters.
                continue;
            } else if (DATE_TIME_FORMAT_SYMBOLS.find(ch) != std::u16string::npos) {
                // An unexpected symbols is seen. We've failed.
                return false;
            }
        }
        // If we are here, we are either inside quotes, or we have seen a non-pattern
        // character outside quotes. So ch is a valid character in a date.
        addIfAbsent(collection, ch);
    }
    return true;
}

// AOSP NumberKeyListener.addFormatCharsFromSkeletons (NumberKeyListener.java:205).
bool NumberKeyListener::addFormatCharsFromSkeletons(CharCollection& collection, const Locale* locale,
        const std::vector<std::string>& skeletons, const std::string& symbolsToIgnore) {
    for (size_t i = 0; i < skeletons.size(); i++) {
        const bool success = addFormatCharsFromSkeleton(
                collection, locale, skeletons[i], symbolsToIgnore);
        if (!success) {
            return false;
        }
    }
    return true;
}

std::u16string NumberKeyListener::collectionToArray(const CharCollection& collection) {
    return std::u16string(collection.begin(), collection.end());
}

int NumberKeyListener::lookup(const KeyEvent& event, Spannable& content) {
    const std::u16string accept = getAcceptedChars();
    return event.getMatch(accept.data(), (int)accept.size(), getMetaState(content, event));
}

bool NumberKeyListener::ok(const std::u16string& accept, char16_t c) {
    for (size_t i = accept.size(); i-- > 0;) {
        if (accept[i] == c) return true;
    }
    return false;
}

bool NumberKeyListener::onKeyDown(View& view, Editable& content, int keyCode, const KeyEvent& event) {
    int selStart, selEnd;

    {
        const int a = Selection::getSelectionStart(&content);
        const int b = Selection::getSelectionEnd(&content);
        selStart = std::min(a, b);
        selEnd = std::max(a, b);
    }

    if (selStart < 0 || selEnd < 0) {
        selStart = selEnd = 0;
        Selection::setSelection(&content, 0);
    }

    const int i = lookup(event, content);
    const int repeatCount = event.getRepeatCount();
    if (repeatCount == 0) {
        if (i != 0) {
            if (selStart != selEnd) {
                Selection::setSelection(&content, selEnd);
            }
            content.replace(selStart, selEnd, SpannableStringBuilder(std::u16string(1, (char16_t)i)));
            // CDROID's adjustSpansForReplace does not advance a cursor at the
            // insertion offset (unlike Android's SpannableStringBuilder), so move
            // the caret explicitly to after the inserted character. CLAMPED: an
            // InputFilter may have legitimately EATEN the insertion (buffer
            // length unchanged) - an unclamped selStart+1 is out_of_range on
            // setSpan (the DigitsKeyListener CTS crash).
            Selection::setSelection(&content,
                    std::min(selStart + 1, (int)content.length()));
            adjustMetaAfterKeypress(content);
            return true;
        }
    } else if (i == '0' && repeatCount == 1) {
        // Pretty hackish: replaces the 0 with '+'.
        if (selStart == selEnd && selEnd > 0 && content.charAt(selStart - 1) == '0') {
            content.replace(selStart - 1, selEnd, SpannableStringBuilder(std::u16string(1, u'+')));
            // Replaced [selStart-1, selEnd) with one char; caret lands at selStart.
            Selection::setSelection(&content, selStart);
            adjustMetaAfterKeypress(content);
            return true;
        }
    }

    adjustMetaAfterKeypress(content);
    return BaseKeyListener::onKeyDown(view, content, keyCode, event);
}

CharSequence* NumberKeyListener::filter(CharSequence* source, int start, int end,
                                         Spanned* /*dest*/, int /*dstart*/, int /*dend*/) {
    const std::u16string accept = getAcceptedChars();

    int i;
    for (i = start; i < end; i++) {
        if (!ok(accept, (char16_t)source->charAt(i))) {
            break;
        }
    }

    if (i == end) {
        // It was all OK.
        return nullptr;
    }

    if (end - start == 1) {
        // It was not OK, and there is only one char, so nothing remains.
        // (Android returns ""; CDROID has no empty-CharSequence singleton, so
        // return a freshly built empty SpannableStringBuilder.)
        return new SpannableStringBuilder();
    }

    // Build from the source slice so spans are carried over (AOSP constructs
    // SpannableStringBuilder(source, start, end), copying text + spans), then
    // delete rejected chars in place — span bounds follow the deletions.
    auto* filtered = new SpannableStringBuilder(source, start, end);
    i -= start;
    end -= start;

    // Only count down to i because the chars before that were all OK.
    // (AOSP reads source.charAt(j) with the copy-relative j — a latent wrong-
    // char read for start > 0; we keep the copy-relative filtered->charAt(j),
    // which is always the char under test and never out of range.)
    for (int j = end - 1; j >= i; j--) {
        if (!ok(accept, (char16_t)filtered->charAt(j))) {
            filtered->Delete(j, j + 1);
        }
    }

    return filtered;
}

} // namespace cdroid
