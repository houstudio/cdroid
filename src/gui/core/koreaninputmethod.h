#ifndef CDROID_CORE_KOREANINPUTMETHOD_H
#define CDROID_CORE_KOREANINPUTMETHOD_H
#include <core/cdroidefs.h>
#include <core/inputmethod.h>
#include <text/inputtype.h>

namespace cdroid {

/* Hangul composing engine for the two-set (dubeolsik) keyboard.
 *
 * The layout emits Hangul Compatibility Jamo (U+3131..U+3163) exactly
 * like a physical Korean keyboard; search() assembles the jamo stream
 * into precomposed syllable blocks (U+AC00..U+D7A3) by the standard
 * Unicode arithmetic, so the candidate strip shows the live-composed
 * text and space (the conversion-method finalize) commits it. The
 * composition is a pure function of the input stream — no dictionary,
 * no ambiguity (unlike pinyin, jamo-to-syllable is deterministic
 * math), which also makes the controller's backspace (pop one jamo,
 * re-search) decompose syllables naturally.
 *
 * V1 seam note: the editor's inline composing region shows the raw
 * jamo buffer (the controller composes the buffer it accumulates);
 * the composed text is the candidate strip's first entry and the
 * space-commit target. A per-method "compose inline from the engine"
 * knife can refine that later.
 */
class CDROID_PUBLIC_API KoreanInputMethod : public InputMethod {
public:
    /* Compose the jamo stream: candidates[0] = committed-prefix +
     * open-syllable rendering, fully precomposed where legal. Returns
     * 0 (a live candidate always exists while composing). */
    int search(const std::string& composing, std::vector<std::string>& candidates) override;
    /* Pure function of the input: nothing to reset. */
    void closeSearch() override {}
    /* Space-while-composing finalizes the composed candidate (the
     * conversion-method contract), never a raw-jamo flush. */
    bool isConversionMethod() const override { return true; }
    /* Text fields: the registered ImMethod layout (korean.xml) is
     * authoritative — the base class's TEXT answer is qwerty, which would
     * override the registered layout on every setInputType (field switches
     * fell back to English mid-Korean). Number/phone/datetime keep the
     * base behavior (0 -> the stock symbol pages), same shape as
     * RegisteredLayoutMethod. */
    int getKeyboardLayout(int inputType) const override;
};

} // namespace cdroid
#endif /* CDROID_CORE_KOREANINPUTMETHOD_H */
