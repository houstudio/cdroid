/*
 * Port of android.text.Emoji (android-36).
 * Copyright (C) 2026 The CDROID Authors
 */
#include <text/emoji.h>
#include <minikin/Emoji.h>

namespace cdroid {

constexpr int Emoji::COMBINING_ENCLOSING_KEYCAP;
constexpr int Emoji::ZERO_WIDTH_JOINER;
constexpr int Emoji::VARIATION_SELECTOR_16;
constexpr int Emoji::CANCEL_TAG;

bool Emoji::isRegionalIndicatorSymbol(int codePoint) {
    return minikin::isRegionalIndicator(codePoint);
}

bool Emoji::isEmojiModifier(int codePoint) {
    return minikin::isEmojiModifier(codePoint);
}

bool Emoji::isEmojiModifierBase(int codePoint) {
    return minikin::isEmojiBase(codePoint);
}

bool Emoji::isEmoji(int codePoint) {
    return minikin::isEmoji(codePoint);
}

bool Emoji::isKeycapBase(int codePoint) {
    return ('0' <= codePoint && codePoint <= '9') || codePoint == '#' || codePoint == '*';
}

bool Emoji::isTagSpecChar(int codePoint) {
    return 0xE0020 <= codePoint && codePoint <= 0xE007E;
}

} // namespace cdroid
