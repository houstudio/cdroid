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
#include <core/japaneseromaji.h>
#include <text/textutils.h>
#include <porting/cdlog.h>
#include <cwchar>
#include <cctype>

namespace cdroid {
namespace {

/* Romaji syllable table. Ordering matters: the converter tries the
 * LONGEST key first, so the table is grouped 3-char, 2-char, 1-char.
 * Both the kunrei (si/ti/tu/zi/zya...) and the common Hepburn
 * (shi/chi/tsu/ji/ja/sha/cha...) spellings are listed. Every kana is a
 * codepoint escape so the table stays auditable, matching the fleet's
 * numeric-entity convention in the keyboard XMLs. There is deliberately
 * NO "nn" rule - see the header. Yoon digraphs are two codepoints
 * (big kana + small ya/yu/yo) exactly as Unicode encodes them. */
struct RomajiRule { const wchar_t* key; const wchar_t* kana; };

const RomajiRule RULES[] = {
    /* --- 3-char: the yoon digraphs + tch --- */
    {L"kya", L"\x304D\x3083"}, {L"kyu", L"\x304D\x3085"}, {L"kyo", L"\x304D\x3087"},
    {L"gya", L"\x304E\x3083"}, {L"gyu", L"\x304E\x3085"}, {L"gyo", L"\x304E\x3087"},
    {L"sya", L"\x3057\x3083"}, {L"syu", L"\x3057\x3085"}, {L"syo", L"\x3057\x3087"},
    {L"sha", L"\x3057\x3083"}, {L"shu", L"\x3057\x3085"}, {L"sho", L"\x3057\x3087"},
    {L"zya", L"\x3058\x3083"}, {L"zyu", L"\x3058\x3085"}, {L"zyo", L"\x3058\x3087"},
    {L"tya", L"\x3061\x3083"}, {L"tyu", L"\x3061\x3085"}, {L"tyo", L"\x3061\x3087"},
    {L"cha", L"\x3061\x3083"}, {L"chu", L"\x3061\x3085"}, {L"cho", L"\x3061\x3087"},
    {L"nya", L"\x306B\x3083"}, {L"nyu", L"\x306B\x3085"}, {L"nyo", L"\x306B\x3087"},
    {L"hya", L"\x3072\x3083"}, {L"hyu", L"\x3072\x3085"}, {L"hyo", L"\x3072\x3087"},
    {L"bya", L"\x3073\x3083"}, {L"byu", L"\x3073\x3085"}, {L"byo", L"\x3073\x3087"},
    {L"pya", L"\x3074\x3083"}, {L"pyu", L"\x3074\x3085"}, {L"pyo", L"\x3074\x3087"},
    {L"mya", L"\x307E\x3083"}, {L"myu", L"\x307E\x3085"}, {L"myo", L"\x307E\x3087"},
    {L"rya", L"\x308A\x3083"}, {L"ryu", L"\x308A\x3085"}, {L"ryo", L"\x308A\x3087"},
    {L"tch", L"\x3063\x3061"},
    /* --- 2-char: the plain syllables --- */
    {L"ka", L"\x304B"}, {L"ki", L"\x304D"}, {L"ku", L"\x304F"}, {L"ke", L"\x3051"}, {L"ko", L"\x3053"},
    {L"ga", L"\x304C"}, {L"gi", L"\x304E"}, {L"gu", L"\x3050"}, {L"ge", L"\x3052"}, {L"go", L"\x3054"},
    {L"sa", L"\x3055"}, {L"si", L"\x3057"}, {L"su", L"\x3059"}, {L"se", L"\x305B"}, {L"so", L"\x305D"},
    {L"za", L"\x3056"}, {L"zi", L"\x3058"}, {L"zu", L"\x305A"}, {L"ze", L"\x305C"}, {L"zo", L"\x305E"},
    {L"ta", L"\x305F"}, {L"ti", L"\x3061"}, {L"tu", L"\x3064"}, {L"te", L"\x3066"}, {L"to", L"\x3068"},
    {L"da", L"\x3060"}, {L"di", L"\x3062"}, {L"du", L"\x3065"}, {L"de", L"\x3067"}, {L"do", L"\x3069"},
    {L"na", L"\x306A"}, {L"ni", L"\x306B"}, {L"nu", L"\x306C"}, {L"ne", L"\x306D"}, {L"no", L"\x306E"},
    {L"ha", L"\x306F"}, {L"hi", L"\x3072"}, {L"hu", L"\x3075"}, {L"he", L"\x3078"}, {L"ho", L"\x307B"},
    {L"ba", L"\x3070"}, {L"bi", L"\x3073"}, {L"bu", L"\x3076"}, {L"be", L"\x3079"}, {L"bo", L"\x307C"},
    {L"pa", L"\x3071"}, {L"pi", L"\x3074"}, {L"pu", L"\x3077"}, {L"pe", L"\x307A"}, {L"po", L"\x307D"},
    {L"ma", L"\x307E"}, {L"mi", L"\x307F"}, {L"mu", L"\x3080"}, {L"me", L"\x3081"}, {L"mo", L"\x3082"},
    {L"ya", L"\x3084"},                        {L"yu", L"\x3086"},                        {L"yo", L"\x3088"},
    {L"ra", L"\x3089"}, {L"ri", L"\x308A"}, {L"ru", L"\x308B"}, {L"re", L"\x308C"}, {L"ro", L"\x308D"},
    {L"wa", L"\x308F"}, {L"wo", L"\x3092"},
    /* Special readings and the Hepburn-only forms. */
    {L"shi", L"\x3057"}, {L"chi", L"\x3061"}, {L"tsu", L"\x3064"}, {L"ji", L"\x3058"}, {L"fu", L"\x3075"},
    {L"ja", L"\x3058\x3083"}, {L"ju", L"\x3058\x3085"}, {L"jo", L"\x3058\x3087"},
    {L"vu", L"\x3094"},   /* ゔ */
    {L"wi", L"\x3046\x3043"}, {L"we", L"\x3046\x3047"},   /* うぃ うぇ */
    /* --- 1-char: vowels + the standalone ん --- */
    {L"a", L"\x3042"}, {L"i", L"\x3044"}, {L"u", L"\x3046"}, {L"e", L"\x3048"}, {L"o", L"\x304A"},
    {L"n", L"\x3093"},
};

/* The consonants whose doubling marks a geminate (the small っ). 'n' is
 * excluded: a doubled n is ん+な行, not a geminate ("konnn" vs
 * "konnichiwa"). */
inline bool geminableConsonant(wchar_t c) {
    switch (c) {
    case L'k': case L's': case L't': case L'c': case L'p':
    case L'g': case L'z': case L'd': case L'b':
        return true;
    default:
        return false;
    }
}

std::wstring transliterateRomaji(const std::wstring& in) {
    /* A one-shot-caps shift uppercases the delivered code; romaji is
     * case-insensitive by convention, fold everything. */
    std::wstring s = in;
    for (auto& c : s) c = (wchar_t)towlower(c);
    std::wstring out;
    size_t i = 0;
    const size_t n = s.size();
    while (i < n) {
        /* Geminate: the first of a doubled consonant emits っ, the
         * second feeds the next syllable ("yotte" -> よって). */
        if (i + 1 < n && s[i] == s[i + 1] && geminableConsonant(s[i])) {
            out.push_back(0x3063);
            i++;
            continue;
        }
        /* Longest match: the table is grouped 3 -> 2 -> 1 chars, so the
         * first hit IS the longest ("ni" wins over "n", "kya" over
         * "ka"-anything). compare() clamps at end-of-buffer, so a
         * shorter tail simply misses the longer keys. */
        bool matched = false;
        for (const auto& r : RULES) {
            const size_t kl = wcslen(r.key);
            if (s.compare(i, kl, r.key) == 0) {
                out.append(r.kana);
                i += kl;
                matched = true;
                break;
            }
        }
        if (!matched) {
            /* A half-typed prefix ("k", "ky") or a stray letter passes
             * through until more keys arrive. */
            out.push_back(s[i]);
            i++;
        }
    }
    return out;
}

} // namespace

int JapaneseRomajiInputMethod::getKeyboardLayout(int inputType) const {
    switch (inputType & InputType::TYPE_MASK_CLASS) {
    case InputType::TYPE_CLASS_NUMBER:
    case InputType::TYPE_CLASS_PHONE:
    case InputType::TYPE_CLASS_DATETIME:
        return InputMethod::getKeyboardLayout(inputType);
    default:
        return 0;   // the registered ImMethod layout is authoritative
    }
}

int JapaneseRomajiInputMethod::search(const std::string& composing,
                                      std::vector<std::string>& candidates) {
    const std::wstring composed = transliterateRomaji(TextUtils::utf8tounicode(composing));
    const std::string u8 = TextUtils::unicode2utf8(composed);
    if (!u8.empty()) candidates.push_back(u8);
    LOGD("[jaR] composing='%s' -> '%s'", composing.c_str(), u8.c_str());
    return 0;
}

} // namespace cdroid
