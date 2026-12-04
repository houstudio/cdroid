/*********************************************************************************
 * Copyright (C) 2026 The CDROID Authors
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *********************************************************************************/
#ifndef __CDROID_TEXT_EMOJI_H__
#define __CDROID_TEXT_EMOJI_H__
#include <core/cdroidefs.h>

namespace cdroid {

// Port of android.text.Emoji (android-36). Unicode properties are provided by
// the shared Minikin Unicode data; the two legacy modifier bases are retained.
class CDROID_PUBLIC_API Emoji {
public:
    static constexpr int COMBINING_ENCLOSING_KEYCAP = 0x20E3;
    static constexpr int ZERO_WIDTH_JOINER = 0x200D;
    static constexpr int VARIATION_SELECTOR_16 = 0xFE0F;
    static constexpr int CANCEL_TAG = 0xE007F;

    static bool isRegionalIndicatorSymbol(int codePoint);
    static bool isEmojiModifier(int codePoint);
    static bool isEmojiModifierBase(int codePoint);
    static bool isEmoji(int codePoint);
    static bool isKeycapBase(int codePoint);
    static bool isTagSpecChar(int codePoint);
};

} // namespace cdroid
#endif // __CDROID_TEXT_EMOJI_H__
