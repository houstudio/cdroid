#ifndef __CDROID_BIDI_FORMATTER_H__
#define __CDROID_BIDI_FORMATTER_H__
#include <core/cdroidefs.h>

#include <string>
#include <cstdint>
#include <content/Locale.h>
#include <text/textdirectionheuristics.h>

namespace cdroid {

class CharSequence;

/**
 * Port of android.text.BidiFormatter (android-36).
 *
 * Utility class for formatting text for display in a potentially
 * opposite-directionality context without garbling. The directionality of the
 * context is set at formatter creation and the directionality of the text can
 * be either estimated or passed in when known.
 *
 * Provides:
 *  1. Bidi wrapping (unicodeWrap) — declares the string's directionality with
 *     Unicode bidi formatting codes (LRE/RLE/PDF) and optionally "resets" the
 *     directionality to the context's with invisible marks (LRM/RLM).
 *  2. Directionality estimation (isRtl) via a TextDirectionHeuristic
 *     (default: first-strong, LTR fallback).
 *
 * Java-mapping notes:
 *  - The java unicodeWrap(String,...) family is the std::u16string family here
 *    (CDROID's primary string form); the CharSequence family takes/returns
 *    CharSequence pointers. The CharSequence results are caller-owned
 *    (SpannableStringBuilder instances); nullptr in yields nullptr out, like
 *    the @Nullable Java contract.
 *  - getInstance()/Builder.build() return the shared cached instances for the
 *    default configuration, as in Java (identity is observable — see
 *    getDefaultInstanceFromContext).
 */
class CDROID_PUBLIC_API BidiFormatter {
public:
    /**
     * A class for building a BidiFormatter with non-default options.
     */
    class CDROID_PUBLIC_API Builder {
    public:
        /**
         * Constructor. Uses the default locale's directionality.
         */
        Builder();

        /**
         * Constructor.
         *
         * @param rtlContext Whether the context directionality is RTL.
         */
        explicit Builder(bool rtlContext);

        /**
         * Constructor.
         *
         * @param locale The context locale.
         */
        explicit Builder(const Locale& locale);

        /**
         * Specifies whether the BidiFormatter to be built should also "reset"
         * directionality before a string being bidi-wrapped, not just after it.
         * The default is true.
         */
        Builder& stereoReset(bool stereoReset);

        /**
         * Specifies the default directionality estimation algorithm to be used
         * by the BidiFormatter. By default, uses the first-strong heuristic.
         */
        Builder& setTextDirectionHeuristic(const TextDirectionHeuristic* heuristic);

        /**
         * @return A BidiFormatter with the specified options. The default
         *         configuration yields (a copy of) the shared cached instance,
         *         mirroring Java's build().
         */
        BidiFormatter build() const;

    private:
        /**
         * Initializes the builder with the given context directionality and
         * default options.
         */
        void initialize(bool isRtlContext);

        bool mIsRtlContext;
        int mFlags;
        const TextDirectionHeuristic* mTextDirectionHeuristic;
    };

    /**
     * An object that estimates the directionality of a given string by various
     * methods. Port of BidiFormatter.DirectionalityEstimator (@hide,
     * @VisibleForTesting).
     */
    class CDROID_PUBLIC_API DirectionalityEstimator {
    public:
        /**
         * Return Character directionality. Same as Character::getDirectionality
         * except it can override values for newest emoji that are not covered
         * by ICU (no overrides needed in CDROID).
         */
        static uint8_t getDirectionality(int codePoint);

        /**
         * Constructor.
         *
         * @param text The string to scan (borrowed; not retained).
         * @param isHtml Whether the text to be scanned is to be treated as
         *     HTML, i.e. skipping over tags and entities.
         */
        DirectionalityEstimator(const CharSequence* text, bool isHtml);

        /**
         * Returns the directionality of the first character with strong
         * directionality in the string, or DIR_UNKNOWN if none was
         * encountered. Treats a non-BN character between an LRE/RLE/LRO/RLO
         * and its matching PDF as a strong character, LTR after LRE/LRO, and
         * RTL after RLE/RLO. The results are undefined for a string containing
         * unbalanced LRE/RLE/LRO/RLO/PDF characters.
         */
        int getEntryDir();

        /**
         * Returns the directionality of the last character with strong
         * directionality in the string, or DIR_UNKNOWN if none was
         * encountered. For efficiency, actually scans backwards from the end
         * of the string.
         */
        int getExitDir();

    private:
        /**
         * Size of the bidi character class cache. The results of the
         * Character::getDirectionality() calls on the lowest
         * DIR_TYPE_CACHE_SIZE codepoints are kept in an array for speed.
         * The 0x700 value is designed to leave all the European and Near
         * Eastern languages in the cache.
         */
        static constexpr int DIR_TYPE_CACHE_SIZE = 0x700;

        /**
         * The bidi character class cache.
         */
        static uint8_t DIR_TYPE_CACHE[DIR_TYPE_CACHE_SIZE];

        /**
         * Gets the bidi character class, i.e. Character::getDirectionality(),
         * of a given char, using a cache for speed. Not designed for
         * supplementary codepoints, whose results we do not cache.
         */
        static uint8_t getCachedDirectionality(char16_t c);

        /**
         * Returns the Character::DIRECTIONALITY_* value of the next codepoint
         * and advances charIndex. If isHtml, and the codepoint is '<' or '&',
         * advances through the tag/entity, and returns
         * Character::DIRECTIONALITY_WHITESPACE.
         */
        uint8_t dirTypeForward();

        /**
         * Returns the Character::DIRECTIONALITY_* value of the preceding
         * codepoint and advances charIndex backwards. If isHtml, and the
         * codepoint is the end of a complete HTML tag or entity, advances over
         * the whole tag/entity and returns
         * Character::DIRECTIONALITY_WHITESPACE.
         */
        uint8_t dirTypeBackward();

        /**
         * Advances charIndex forward through an HTML tag (after the opening
         * '<' has already been read) and returns
         * Character::DIRECTIONALITY_WHITESPACE.
         */
        uint8_t skipTagForward();

        /**
         * Advances charIndex backward through an HTML tag (after the closing
         * '>' has already been read) and returns
         * Character::DIRECTIONALITY_WHITESPACE.
         */
        uint8_t skipTagBackward();

        /**
         * Advances charIndex forward through an HTML character entity tag
         * (after the opening '&' has already been read) and returns
         * Character::DIRECTIONALITY_WHITESPACE.
         */
        uint8_t skipEntityForward();

        /**
         * Advances charIndex backward through an HTML character entity tag
         * (after the closing ';' has already been read) and returns
         * Character::DIRECTIONALITY_WHITESPACE.
         */
        uint8_t skipEntityBackward();

        /**
         * The text to be scanned.
         */
        const CharSequence* text;

        /**
         * Whether the text to be scanned is to be treated as HTML, i.e.
         * skipping over tags and entities when looking for the next /
         * preceding dir type.
         */
        bool isHtml;

        /**
         * The length of the text in chars.
         */
        int length;

        /**
         * The current position in the text.
         */
        int charIndex;

        /**
         * The char encountered by the last dirTypeForward or dirTypeBackward
         * call. If it encountered a supplementary codepoint, this contains a
         * char that is not a valid codepoint. This is ok, because this member
         * is only used to detect some well-known ASCII syntax, e.g. "http://"
         * and the beginning of an HTML tag or entity.
         */
        char16_t lastChar;
    };

    /**
     * Factory for creating an instance of BidiFormatter for the default locale
     * directionality.
     *
     * This does not create any new objects, and returns already existing
     * static instances.
     */
    static const BidiFormatter& getInstance();

    /**
     * Factory for creating an instance of BidiFormatter given the context
     * directionality.
     *
     * This does not create any new objects, and returns already existing
     * static instances.
     *
     * @param rtlContext Whether the context directionality is RTL.
     */
    static const BidiFormatter& getInstance(bool rtlContext);

    /**
     * Factory for creating an instance of BidiFormatter given the context
     * locale.
     *
     * This does not create any new objects, and returns already existing
     * static instances.
     *
     * @param locale The context locale.
     */
    static const BidiFormatter& getInstance(const Locale& locale);

    /**
     * @return Whether the context directionality is RTL.
     */
    bool isRtlContext() const;

    /**
     * @return Whether directionality "reset" should also be done before a
     *         string being bidi-wrapped, not just after it.
     */
    bool getStereoReset() const;

    /**
     * Returns a Unicode bidi mark matching the context directionality (LRM or
     * RLM) if either the overall or the exit directionality of a given string
     * is opposite to the context directionality (@hide).
     *
     * @param str CharSequence after which the mark may need to appear.
     * @param heuristic The text direction heuristic used to estimate the
     *                 str's directionality.
     * @return LRM for RTL text in LTR context; RLM for LTR text in RTL
     *         context; else, the empty string.
     */
    std::u16string markAfter(const CharSequence* str, const TextDirectionHeuristic* heuristic) const;

    /**
     * Returns a Unicode bidi mark matching the context directionality (LRM or
     * RLM) if either the overall or the entry directionality of a given string
     * is opposite to the context directionality (@hide).
     *
     * @param str CharSequence before which the mark may need to appear.
     * @param heuristic The text direction heuristic used to estimate the
     *                 str's directionality.
     * @return LRM for RTL text in LTR context; RLM for LTR text in RTL
     *         context; else, the empty string.
     */
    std::u16string markBefore(const CharSequence* str, const TextDirectionHeuristic* heuristic) const;

    /**
     * Estimates the directionality of a string using the default text
     * direction heuristic.
     *
     * @param str String whose directionality is to be estimated.
     * @return true if str's estimated overall directionality is RTL.
     */
    bool isRtl(const std::u16string& str) const;

    /**
     * Operates like isRtl(const std::u16string&), but takes a CharSequence
     * instead of a string.
     *
     * @param str CharSequence whose directionality is to be estimated.
     * @return true if str's estimated overall directionality is RTL.
     */
    bool isRtl(const CharSequence* str) const;

    /**
     * Operates like unicodeWrap(const CharSequence*, const
     * TextDirectionHeuristic*, bool), but for a plain string: the result is
     * the wrapped text only, with no span preservation.
     */
    std::u16string unicodeWrap(const std::u16string& str,
            const TextDirectionHeuristic* heuristic, bool isolate) const;

    /** unicodeWrap(str, heuristic, true). */
    std::u16string unicodeWrap(const std::u16string& str,
            const TextDirectionHeuristic* heuristic) const;

    /** unicodeWrap(str, default heuristic, isolate). */
    std::u16string unicodeWrap(const std::u16string& str, bool isolate) const;

    /** unicodeWrap(str, default heuristic, true). */
    std::u16string unicodeWrap(const std::u16string& str) const;

    /**
     * Formats a string of given directionality for use in plain-text output of
     * the context directionality, so an opposite-directionality string is
     * neither garbled nor garbles its surroundings. Does *not* do
     * HTML-escaping.
     *
     * @param str The input CharSequence (may be nullptr).
     * @param heuristic The algorithm used to estimate the CharSequence's
     *        overall direction.
     * @param isolate Whether to directionally isolate the string to prevent it
     *        from garbling the content around it.
     * @return A caller-owned SpannableStringBuilder with the wrapped text
     *         (source spans preserved when str is a Spanned), or nullptr if
     *         str is nullptr.
     */
    CharSequence* unicodeWrap(const CharSequence* str,
            const TextDirectionHeuristic* heuristic, bool isolate) const;

    /** unicodeWrap(str, heuristic, true). */
    CharSequence* unicodeWrap(const CharSequence* str,
            const TextDirectionHeuristic* heuristic) const;

    /** unicodeWrap(str, default heuristic, isolate). */
    CharSequence* unicodeWrap(const CharSequence* str, bool isolate) const;

    /** unicodeWrap(str, default heuristic, true). */
    CharSequence* unicodeWrap(const CharSequence* str) const;

private:
    /** Option flag: also "reset" directionality before the wrapped string. */
    static constexpr int FLAG_STEREO_RESET = 2;
    static constexpr int DEFAULT_FLAGS = FLAG_STEREO_RESET;

    /**
     * The default text direction heuristic (Java: DEFAULT_TEXT_DIRECTION_
     * HEURISTIC = FIRSTSTRONG_LTR). A function rather than a file-static
     * pointer because TextDirectionHeuristics::FIRSTSTRONG_LTR is itself
     * initialized dynamically in another translation unit; reading it at call
     * time avoids static-init-order dependence.
     */
    static const TextDirectionHeuristic* defaultTextDirectionHeuristic();

    /**
     * @param isRtlContext Whether the context directionality is RTL or not.
     * @param flags The option flags.
     * @param heuristic The default text direction heuristic.
     */
    BidiFormatter(bool isRtlContext, int flags, const TextDirectionHeuristic* heuristic);

    /**
     * Returns the shared cached instance for the given context directionality
     * (Java's DEFAULT_LTR_INSTANCE / DEFAULT_RTL_INSTANCE).
     */
    static const BidiFormatter& getDefaultInstanceFromContext(bool isRtlContext);

    /**
     * Helper method to return true if the Locale directionality is RTL.
     */
    static bool isRtlLocale(const Locale& locale);

    /**
     * Unicode "Left-To-Right Embedding" (LRE) character.
     */
    static constexpr char16_t LRE = 0x202A;

    /**
     * Unicode "Right-To-Left Embedding" (RLE) character.
     */
    static constexpr char16_t RLE = 0x202B;

    /**
     * Unicode "Pop Directional Formatting" (PDF) character.
     */
    static constexpr char16_t PDF = 0x202C;

    /**
     * Unicode "Left-To-Right Mark" (LRM) character.
     */
    static constexpr char16_t LRM = 0x200E;

    /**
     * Unicode "Right-To-Left Mark" (RLM) character.
     */
    static constexpr char16_t RLM = 0x200F;

    /**
     * Enum for directionality type.
     */
    static constexpr int DIR_LTR = -1;
    static constexpr int DIR_UNKNOWN = 0;
    static constexpr int DIR_RTL = +1;

    /**
     * Returns the directionality of the last character with strong
     * directionality in the string, or DIR_UNKNOWN if none was encountered.
     */
    static int getExitDir(const CharSequence* str);

    /**
     * Returns the directionality of the first character with strong
     * directionality in the string, or DIR_UNKNOWN if none was encountered.
     */
    static int getEntryDir(const CharSequence* str);

    const bool mIsRtlContext;
    const int mFlags;
    const TextDirectionHeuristic* mDefaultTextDirectionHeuristic;
};

} // namespace cdroid

#endif // __CDROID_BIDI_FORMATTER_H__
