#ifndef CDROID_CORE_JAPANESEROMAJI_H
#define CDROID_CORE_JAPANESEROMAJI_H
#include <core/cdroidefs.h>
#include <core/inputmethod.h>
#include <text/inputtype.h>

namespace cdroid {

/* Romaji->kana composing engine (the standard Wnn-style roman-letter
 * input, Gboard's Japanese default). The layout is the registered
 * qwerty; search() transliterates the letter buffer into hiragana by
 * longest-match over a syllable table: plain rows (ka か .. wa わ, with
 * the shi/chi/tsu/fu/ji readings), the yoon digraphs (kya きゃ, sha/
 * sya しゃ, ...), the geminate consonant (a doubled k/s/t/c/p/g/z/d/b
 * emits the small っ, "yotte" -> よって) and tch -> っち. The single
 * 'n' maps to ん WITHOUT an "nn" merge: longest match lets "ni" win
 * first, which is exactly how "konnichiwa" comes out こんにちは (an
 * "nn" rule would swallow the に). An unmatched trailing prefix (a
 * half-typed "k" or "ky") passes through as letters until more keys
 * arrive. No dictionary, no henkan - kanji conversion stays a separate
 * dictionary-engine campaign.
 *
 * V1 seam note: same shape as KoreanInputMethod/JapaneseKanaInputMethod
 * -- the inline composing region shows the raw romaji, the candidate
 * strip carries the transliteration and space finalizes it.
 */
class CDROID_PUBLIC_API JapaneseRomajiInputMethod : public InputMethod {
public:
    /* Transliterate the buffer: candidates[0] = the kana text. Returns
     * 0 (a live candidate always exists while composing). */
    int search(const std::string& composing, std::vector<std::string>& candidates) override;
    /* Pure function of the input: nothing to reset. */
    void closeSearch() override {}
    /* Space-while-composing finalizes the transliteration (the
     * conversion-method contract). */
    bool isConversionMethod() const override { return true; }
    /* Text fields: the registered ImMethod layout (qwerty) is
     * authoritative, same shape as the Korean/Kana engines. */
    int getKeyboardLayout(int inputType) const override;
};

} // namespace cdroid
#endif /* CDROID_CORE_JAPANESEROMAJI_H */
