#ifndef CDROID_CORE_JAPANESEKANA_H
#define CDROID_CORE_JAPANESEKANA_H
#include <core/cdroidefs.h>
#include <core/inputmethod.h>
#include <text/inputtype.h>

namespace cdroid {

/* Kana composing engine for the JIS kana keyboard (japan_kana.xml).
 *
 * The layout emits hiragana directly, exactly like a physical JIS
 * kana-assign keyboard -- including the VOICED (U+309B) and SEMI-VOICED
 * (U+309C) sound-mark keys of the @/[ slots. search() merges a sound
 * mark into the preceding kana by plain codepoint arithmetic (ka+゛->ga,
 * ha+゜->pa; u+゛->vu is the one irregular jump), a pure function of the
 * input stream with no dictionary, so the candidate strip shows the
 * live-merged text and space (the conversion-method finalize) commits
 * it. Yoon digraphs (ki+small-ya) stay as two characters exactly like
 * the physical keyboard's output; kanji conversion is a separate
 * dictionary-engine campaign.
 *
 * V1 seam note: same shape as KoreanInputMethod -- the editor's inline
 * composing region shows the raw keystroke buffer, the merged text is
 * the candidate strip's first entry and the space-commit target.
 */
class CDROID_PUBLIC_API JapaneseKanaInputMethod : public InputMethod {
public:
    /* Merge the sound marks: candidates[0] = the fully merged kana
     * stream. Returns 0 (a live candidate always exists while
     * composing). */
    int search(const std::string& composing, std::vector<std::string>& candidates) override;
    /* Pure function of the input: nothing to reset. */
    void closeSearch() override {}
    /* Space-while-composing finalizes the merged candidate (the
     * conversion-method contract). */
    bool isConversionMethod() const override { return true; }
    /* Text fields: the registered ImMethod layout (japan_kana.xml) is
     * authoritative -- the base class's TEXT answer is qwerty, which
     * would revert the keyboard on every setInputType. Number/phone/
     * datetime keep the base behavior, same shape as KoreanInputMethod
     * and RegisteredLayoutMethod. */
    int getKeyboardLayout(int inputType) const override;
};

} // namespace cdroid
#endif /* CDROID_CORE_JAPANESEKANA_H */
