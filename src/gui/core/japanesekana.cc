/*********************************************************************************
 * Copyright (C) [2019] [houzh@msn.com]
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version. See
 * a copy of the GNU Lesser General Public License in the file LICENSE in
 * the top directory of the source distribution.
 *********************************************************************************/
#include <core/japanesekana.h>
#include <text/textutils.h>
#include <porting/cdlog.h>

namespace cdroid {
namespace {

/* Voicing tables: the kana that take a voiced sound mark (U+309B) merge
 * by codepoint+1 (ka-ga, sa-za, ta-da, ha-ba -- the voiced block sits
 * immediately after each five-letter row); the ha rows additionally take
 * the semi-voiced mark (U+309C) by +2 (ha-pa). u/vu is the one irregular
 * pair (U+3046 -> U+3094, U+30A6 -> U+30F4) and is special-cased below.
 * Anything else keeps the sound mark as a standalone character. */
inline bool voicableHira(wchar_t c) {
    switch (c) {
    case 0x304B: case 0x304D: case 0x304F: case 0x3051: case 0x3053:  /* か行 */
    case 0x3055: case 0x3057: case 0x3059: case 0x305B: case 0x305D:  /* さ行 */
    case 0x305F: case 0x3061: case 0x3064: case 0x3066: case 0x3068:  /* た行 */
    case 0x306F: case 0x3072: case 0x3075: case 0x3078: case 0x307B:  /* は行 */
        return true;
    default:
        return false;
    }
}
inline bool voicableKata(wchar_t c) {
    switch (c) {
    case 0x30AB: case 0x30AD: case 0x30AF: case 0x30B1: case 0x30B3:  /* カ行 */
    case 0x30B5: case 0x30B7: case 0x30B9: case 0x30BB: case 0x30BD:  /* サ行 */
    case 0x30BF: case 0x30C1: case 0x30C4: case 0x30C6: case 0x30C8:  /* タ行 */
    case 0x30CF: case 0x30D2: case 0x30D5: case 0x30D8: case 0x30DB:  /* ハ行 */
        return true;
    default:
        return false;
    }
}
/* Only the ha rows take the semi-voiced mark (pa). */
inline bool semivoicable(wchar_t c) {
    switch (c) {
    case 0x306F: case 0x3072: case 0x3075: case 0x3078: case 0x307B:  /* は行 */
    case 0x30CF: case 0x30D2: case 0x30D5: case 0x30D8: case 0x30DB:  /* ハ行 */
        return true;
    default:
        return false;
    }
}

wchar_t voiced(wchar_t c) {
    switch (c) {
    case 0x3046: return 0x3094;   /* う -> ゔ */
    case 0x30A6: return 0x30F4;   /* ウ -> ヴ */
    default:     return c + 1;    /* the five-letter row block shift */
    }
}

/* Merge the sound marks into the preceding kana; everything else passes
 * through untouched. */
std::wstring composeKana(const std::wstring& in) {
    std::wstring out;
    for (wchar_t c : in) {
        if ((c == 0x309B || c == 0x309C) && !out.empty()) {
            wchar_t& prev = out.back();
            if (c == 0x309B && (voicableHira(prev) || voicableKata(prev)
                                || prev == 0x3046 || prev == 0x30A6)) {
                prev = voiced(prev);
                continue;
            }
            if (c == 0x309C && semivoicable(prev)) {
                prev = prev + 2;  /* は行/ハ行 -> ぱ行/パ行 */
                continue;
            }
        }
        out.push_back(c);
    }
    return out;
}

} // namespace

int JapaneseKanaInputMethod::getKeyboardLayout(int inputType) const {
    switch (inputType & InputType::TYPE_MASK_CLASS) {
    case InputType::TYPE_CLASS_NUMBER:
    case InputType::TYPE_CLASS_PHONE:
    case InputType::TYPE_CLASS_DATETIME:
        return InputMethod::getKeyboardLayout(inputType);
    default:
        return 0;   // the registered ImMethod layout is authoritative
    }
}

int JapaneseKanaInputMethod::search(const std::string& composing,
                                    std::vector<std::string>& candidates) {
    const std::wstring composed = composeKana(TextUtils::utf8tounicode(composing));
    const std::string u8 = TextUtils::unicode2utf8(composed);
    if (!u8.empty()) candidates.push_back(u8);
    LOGD("[ja] composing='%s' -> '%s'", composing.c_str(), u8.c_str());
    return 0;
}

} // namespace cdroid
