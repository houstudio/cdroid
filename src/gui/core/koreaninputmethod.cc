/*********************************************************************************
 * Copyright (C) [2019] [houzh@msn.com]
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public License
 * as published by the Free Software Foundation; either version 2.1 of
 * the License, or (at your option) any later version. See the GNU
 * Lesser General Public License for more details. A copy is in the
 * file LICENSE in the top directory of the source distribution.
 *********************************************************************************/
#include <core/koreaninputmethod.h>
#include <text/textutils.h>
#include <porting/cdlog.h>

namespace cdroid {
namespace {

/* Compatibility-jamo (U+3131..U+3163) composition tables. Indices are
 * the syllable-arithmetic slots: cho 0..18 (U+1100..U+1112 order),
 * jung 0..20 (U+1161..U+1175 order, identical to the compat order),
 * jong 1..27 (U+11A8..U+11C2 order; 0 is the formula's "no jong" slot).
 * kNo = the jamo never takes that
 * slot (e.g. ㄸ is a cho but never a jong). wchar_t on this port is
 * 32-bit, so the whole pipeline is UCS-4. */
constexpr int32_t kNo = -1;

/* Consonants U+3131..U+314E (30 entries, compound letters included:
 * they are valid jongs only, typed whole from the layout's popups or
 * built by the compound-jong rule below). */
const int32_t CHO_OF[] = {
    /*ㄱ*/ 0, /*ㄲ*/ 1, /*ㄳ*/ kNo, /*ㄴ*/ 2, /*ㄵ*/ kNo, /*ㄶ*/ kNo,
    /*ㄷ*/ 3, /*ㄸ*/ 4, /*ㄹ*/ 5, /*ㄺ*/ kNo, /*ㄻ*/ kNo, /*ㄼ*/ kNo,
    /*ㄽ*/ kNo, /*ㄾ*/ kNo, /*ㄿ*/ kNo, /*ㅀ*/ kNo, /*ㅁ*/ 6, /*ㅂ*/ 7,
    /*ㅃ*/ 8, /*ㅄ*/ kNo, /*ㅅ*/ 9, /*ㅆ*/ 10, /*ㅇ*/ 11, /*ㅈ*/ 12,
    /*ㅉ*/ 13, /*ㅊ*/ 14, /*ㅋ*/ 15, /*ㅌ*/ 16, /*ㅍ*/ 17, /*ㅎ*/ 18,
};
const int32_t JONG_OF[] = {
    /*ㄱ*/ 1, /*ㄲ*/ 2, /*ㄳ*/ 3, /*ㄴ*/ 4, /*ㄵ*/ 5, /*ㄶ*/ 6,
    /*ㄷ*/ 7, /*ㄸ*/ kNo, /*ㄹ*/ 8, /*ㄺ*/ 9, /*ㄻ*/ 10, /*ㄼ*/ 11,
    /*ㄽ*/ 12, /*ㄾ*/ 13, /*ㄿ*/ 14, /*ㅀ*/ 15, /*ㅁ*/ 16, /*ㅂ*/ 17,
    /*ㅃ*/ kNo, /*ㅄ*/ 18, /*ㅅ*/ 19, /*ㅆ*/ 20, /*ㅇ*/ 21, /*ㅈ*/ 22,
    /*ㅉ*/ kNo, /*ㅊ*/ 23, /*ㅋ*/ 24, /*ㅌ*/ 25, /*ㅍ*/ 26, /*ㅎ*/ 27,
};
/* Vowels U+314F..U+3163: the compat order IS the jung order. */
const int32_t JUNG_OF[] = {
    0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20,
};
/* cho index -> compatibility jamo (standalone rendering of an open L). */
const wchar_t CHO_COMPAT[] = {
    0x3131, 0x3132, 0x3134, 0x3137, 0x3138, 0x3139, 0x3141, 0x3142, 0x3143,
    0x3145, 0x3146, 0x3147, 0x3148, 0x3149, 0x314A, 0x314B, 0x314C, 0x314D,
    0x314E,
};

/* Compound vowel (V + V -> V') pairs, as compatibility codepoints. */
struct PairRule { wchar_t first, second, result; };
const PairRule VOWEL_PAIRS[] = {
    {0x3157, 0x314F, 0x3158},  /* ㅗ + ㅏ -> ㅘ */
    {0x3157, 0x3150, 0x3159},  /* ㅗ + ㅐ -> ㅙ */
    {0x3157, 0x3163, 0x315A},  /* ㅗ + ㅣ -> ㅚ */
    {0x315C, 0x3153, 0x315D},  /* ㅜ + ㅓ -> ㅝ */
    {0x315C, 0x3154, 0x315E},  /* ㅜ + ㅔ -> ㅞ */
    {0x315C, 0x3163, 0x315F},  /* ㅜ + ㅣ -> ㅟ */
    {0x3161, 0x3163, 0x3162},  /* ㅡ + ㅣ -> ㅢ */
};
/* Compound jong (T + C -> T') pairs: first as a JONG index, second as a
 * compatibility consonant, result as a JONG index. A compound jong only
 * survives while the NEXT character is a consonant or the end (before a
 * vowel the second element becomes the next syllable's cho). */
const PairRule JONG_PAIRS[] = {
    {1,  0x3145, 3},   /* ㄱ + ㅅ -> ㄳ */
    {4,  0x3148, 5},   /* ㄴ + ㅈ -> ㄵ */
    {4,  0x314E, 6},   /* ㄴ + ㅎ -> ㄶ */
    {8,  0x3131, 9},   /* ㄹ + ㄱ -> ㄺ */
    {8,  0x3141, 10},  /* ㄹ + ㅁ -> ㄻ */
    {8,  0x3142, 11},  /* ㄹ + ㅂ -> ㄼ */
    {8,  0x3145, 12},  /* ㄹ + ㅅ -> ㄽ */
    {8,  0x314C, 13},  /* ㄹ + ㅌ -> ㄾ */
    {8,  0x314D, 14},  /* ㄹ + ㅍ -> ㄿ */
    {8,  0x314E, 15},  /* ㄹ + ㅎ -> ㅀ */
    {17, 0x3145, 18},  /* ㅂ + ㅅ -> ㅄ */
};

inline bool isCompatConsonant(wchar_t c) { return c >= 0x3131 && c <= 0x314E; }
inline bool isCompatVowel(wchar_t c)    { return c >= 0x314F && c <= 0x3163; }
inline int32_t choOf(wchar_t c)  { return isCompatConsonant(c) ? CHO_OF[c - 0x3131] : kNo; }
inline int32_t jungOf(wchar_t c) { return isCompatVowel(c) ? JUNG_OF[c - 0x314F] : kNo; }
inline int32_t jongOf(wchar_t c) { return isCompatConsonant(c) ? JONG_OF[c - 0x3131] : kNo; }

wchar_t vowelPair(wchar_t a, wchar_t b) {
    for (const auto& r : VOWEL_PAIRS)
        if (r.first == a && r.second == b) return r.result;
    return 0;
}
int32_t jongPair(int32_t t, wchar_t c) {
    for (const auto& r : JONG_PAIRS)
        if ((int32_t)r.first == t && r.second == c) return (int32_t)r.result;
    return kNo;
}

/* Syllable arithmetic (Unicode 3.12, Hangul Syllable Composition):
 * U+AC00 + ((cho * 21) + jung) * 28 + jong. */
inline wchar_t syllable(int32_t cho, int32_t jung, int32_t jong) {
    return 0xAC00 + ((cho * 21) + jung) * 28 + jong;
}

/* Compose a jamo stream into display text: precomposed syllables where
 * legal, raw jamo for whatever cannot close (a lone cho, a vowel with no
 * cho, ...). Single pass with one-character lookahead for the two
 * context rules: a consonant after LV only becomes the jong when the
 * next character is NOT a vowel (before a vowel it turns into the next
 * syllable's cho), and a compound jong only sticks likewise. */
std::wstring composeHangul(const std::wstring& in) {
    std::wstring out;
    int32_t L = kNo, V = kNo, T = kNo;   // open syllable state
    auto flush = [&]() {
        if (L != kNo && V != kNo) {
            /* T == kNo (no jong) maps to the formula's 0 slot; a raw -1
             * would shift every jong-less syllable down by one. */
            out.push_back(syllable(L, V, T == kNo ? 0 : T));
        } else if (L != kNo) {
            out.push_back(CHO_COMPAT[L]);
        } else if (V != kNo) {
            out.push_back(0x314F + V);   // compat vowel order == jung order
        }
        L = V = T = kNo;
    };
    for (size_t i = 0; i < in.size(); i++) {
        const wchar_t c = in[i];
        const wchar_t next1 = (i + 1 < in.size()) ? in[i + 1] : 0;
        if (isCompatConsonant(c)) {
            if (V == kNo) {
                /* No open vowel: c starts a new cho. Consecutive
                 * consonants never auto-merge (typed ㄲ exists whole). */
                if (L != kNo) flush();
                const int32_t cho = choOf(c);
                if (cho != kNo) {
                    L = cho;
                } else {
                    flush();
                    out.push_back(c);    // compound letter with no cho slot
                }
            } else if (T == kNo) {
                if (isCompatVowel(next1)) {
                    /* A vowel follows: c is the next syllable's cho. */
                    flush();
                    L = choOf(c);
                } else {
                    /* Consonant or end follows: c closes the syllable. */
                    const int32_t jong = jongOf(c);
                    if (jong != kNo) {
                        T = jong;
                    } else {
                        flush();
                        L = choOf(c);
                    }
                }
            } else {
                /* Already closed: a compound jong only sticks when the
                 * next character is not a vowel. */
                const int32_t compound = jongPair(T, c);
                if (compound != kNo && !isCompatVowel(next1)) {
                    T = compound;
                } else {
                    flush();
                    L = choOf(c);
                }
            }
        } else if (isCompatVowel(c)) {
            if (V == kNo) {
                V = jungOf(c);           // opens LV or a standalone vowel
            } else {
                const wchar_t merged = vowelPair(0x314F + (wchar_t)V, c);
                if (merged) {
                    V = jungOf(merged);  // ㅗ+ㅏ -> ㅘ etc.
                } else {
                    flush();
                    V = jungOf(c);
                }
            }
        } else {
            flush();                     // non-jamo: pass through raw
            out.push_back(c);
        }
    }
    flush();
    return out;
}

} // namespace

int KoreanInputMethod::getKeyboardLayout(int inputType) const {
    switch (inputType & InputType::TYPE_MASK_CLASS) {
    case InputType::TYPE_CLASS_NUMBER:
    case InputType::TYPE_CLASS_PHONE:
    case InputType::TYPE_CLASS_DATETIME:
        return InputMethod::getKeyboardLayout(inputType);
    default:
        return 0;   // the registered ImMethod layout is authoritative
    }
}

int KoreanInputMethod::search(const std::string& composing,
                              std::vector<std::string>& candidates) {
    const std::wstring composed = composeHangul(TextUtils::utf8tounicode(composing));
    const std::string u8 = TextUtils::unicode2utf8(composed);
    if (!u8.empty()) candidates.push_back(u8);
    LOGD("[ko] composing='%s' -> '%s'", composing.c_str(), u8.c_str());
    return 0;
}

} // namespace cdroid
