/* Port of android.text.BidiFormatter (android-36) — see bidiformatter.h for
 * the class contract. Line-by-line translation of BidiFormatter.java
 * (including the DirectionalityEstimator inner class and its HTML-skip
 * walkers, which BidiFormatter itself only uses with isHtml=false). */

#include <text/bidiformatter.h>

#include <text/character.h>
#include <text/String.h>
#include <text/spannablestringbuilder.h>
#include <text/textutils.h>
#include <view/view.h>   // View::LAYOUT_DIRECTION_RTL

namespace cdroid {

// Odr-usable definitions of the in-class constants (C++14).
constexpr char16_t BidiFormatter::LRE;
constexpr char16_t BidiFormatter::RLE;
constexpr char16_t BidiFormatter::PDF;
constexpr char16_t BidiFormatter::LRM;
constexpr char16_t BidiFormatter::RLM;

namespace {
// String representation of LRM / RLM (Java: LRM_STRING / RLM_STRING).
const std::u16string LRM_STRING(1, char16_t(0x200E));
const std::u16string RLM_STRING(1, char16_t(0x200F));
// Empty string constant (Java: EMPTY_STRING).
const std::u16string EMPTY_STRING;
} // namespace

// ---------------------------------------------------------------------------
// Builder
// ---------------------------------------------------------------------------

BidiFormatter::Builder::Builder() {
    initialize(isRtlLocale(Locale::getDefault()));
}

BidiFormatter::Builder::Builder(bool rtlContext) {
    initialize(rtlContext);
}

BidiFormatter::Builder::Builder(const Locale& locale) {
    initialize(isRtlLocale(locale));
}

void BidiFormatter::Builder::initialize(bool isRtlContext) {
    mIsRtlContext = isRtlContext;
    mTextDirectionHeuristic = defaultTextDirectionHeuristic();
    mFlags = DEFAULT_FLAGS;
}

BidiFormatter::Builder& BidiFormatter::Builder::stereoReset(bool stereoReset) {
    if (stereoReset) {
        mFlags |= FLAG_STEREO_RESET;
    } else {
        mFlags &= ~FLAG_STEREO_RESET;
    }
    return *this;
}

BidiFormatter::Builder& BidiFormatter::Builder::setTextDirectionHeuristic(
        const TextDirectionHeuristic* heuristic) {
    mTextDirectionHeuristic = heuristic;
    return *this;
}

BidiFormatter BidiFormatter::Builder::build() const {
    if (mFlags == DEFAULT_FLAGS
            && mTextDirectionHeuristic == defaultTextDirectionHeuristic()) {
        // Java returns the shared cached instance; by-value return yields a
        // copy of it (value-equal, options identical).
        return getDefaultInstanceFromContext(mIsRtlContext);
    }
    return BidiFormatter(mIsRtlContext, mFlags, mTextDirectionHeuristic);
}

// ---------------------------------------------------------------------------
// Construction / factories
// ---------------------------------------------------------------------------

BidiFormatter::BidiFormatter(bool isRtlContext, int flags,
        const TextDirectionHeuristic* heuristic)
    : mIsRtlContext(isRtlContext),
      mFlags(flags),
      mDefaultTextDirectionHeuristic(heuristic) {
}

const TextDirectionHeuristic* BidiFormatter::defaultTextDirectionHeuristic() {
    // Java: DEFAULT_TEXT_DIRECTION_HEURISTIC = FIRSTSTRONG_LTR. Function-local
    // read (no file-static pointer) to stay safe against cross-TU static-init
    // order — see header.
    return TextDirectionHeuristics::FIRSTSTRONG_LTR;
}

const BidiFormatter& BidiFormatter::getDefaultInstanceFromContext(bool isRtlContext) {
    // Java's static final DEFAULT_LTR_INSTANCE / DEFAULT_RTL_INSTANCE, kept as
    // magic statics so the FIRSTSTRONG_LTR pointer is always read after every
    // dynamic initializer has run.
    static const BidiFormatter DEFAULT_LTR_INSTANCE(
            false /* LTR context */, DEFAULT_FLAGS, defaultTextDirectionHeuristic());
    static const BidiFormatter DEFAULT_RTL_INSTANCE(
            true /* RTL context */, DEFAULT_FLAGS, defaultTextDirectionHeuristic());
    return isRtlContext ? DEFAULT_RTL_INSTANCE : DEFAULT_LTR_INSTANCE;
}

const BidiFormatter& BidiFormatter::getInstance() {
    return getDefaultInstanceFromContext(isRtlLocale(Locale::getDefault()));
}

const BidiFormatter& BidiFormatter::getInstance(bool rtlContext) {
    return getDefaultInstanceFromContext(rtlContext);
}

const BidiFormatter& BidiFormatter::getInstance(const Locale& locale) {
    return getDefaultInstanceFromContext(isRtlLocale(locale));
}

bool BidiFormatter::isRtlContext() const {
    return mIsRtlContext;
}

bool BidiFormatter::getStereoReset() const {
    return (mFlags & FLAG_STEREO_RESET) != 0;
}

bool BidiFormatter::isRtlLocale(const Locale& locale) {
    return (TextUtils::getLayoutDirectionFromLocale(locale) == View::LAYOUT_DIRECTION_RTL);
}

// ---------------------------------------------------------------------------
// Marks
// ---------------------------------------------------------------------------

std::u16string BidiFormatter::markAfter(const CharSequence* str,
        const TextDirectionHeuristic* heuristic) const {
    const bool isRtl = heuristic->isRtl(str, 0, (int)str->length());
    // getExitDir() is called only if needed (short-circuit).
    if (!mIsRtlContext && (isRtl || getExitDir(str) == DIR_RTL)) {
        return LRM_STRING;
    }
    if (mIsRtlContext && (!isRtl || getExitDir(str) == DIR_LTR)) {
        return RLM_STRING;
    }
    return EMPTY_STRING;
}

std::u16string BidiFormatter::markBefore(const CharSequence* str,
        const TextDirectionHeuristic* heuristic) const {
    const bool isRtl = heuristic->isRtl(str, 0, (int)str->length());
    // getEntryDir() is called only if needed (short-circuit).
    if (!mIsRtlContext && (isRtl || getEntryDir(str) == DIR_RTL)) {
        return LRM_STRING;
    }
    if (mIsRtlContext && (!isRtl || getEntryDir(str) == DIR_LTR)) {
        return RLM_STRING;
    }
    return EMPTY_STRING;
}

// ---------------------------------------------------------------------------
// Directionality estimation
// ---------------------------------------------------------------------------

bool BidiFormatter::isRtl(const CharSequence* str) const {
    return mDefaultTextDirectionHeuristic->isRtl(str, 0, (int)str->length());
}

bool BidiFormatter::isRtl(const std::u16string& str) const {
    const String s(str);
    return isRtl(static_cast<const CharSequence*>(&s));
}

// ---------------------------------------------------------------------------
// unicodeWrap — CharSequence core
// ---------------------------------------------------------------------------

CharSequence* BidiFormatter::unicodeWrap(const CharSequence* str,
        const TextDirectionHeuristic* heuristic, bool isolate) const {
    if (str == nullptr) return nullptr;
    const bool isRtl = heuristic->isRtl(str, 0, (int)str->length());
    SpannableStringBuilder* result = new SpannableStringBuilder();
    if (getStereoReset() && isolate) {
        result->append(String(markBefore(str,
                isRtl ? TextDirectionHeuristics::RTL : TextDirectionHeuristics::LTR)));
    }
    if (isRtl != mIsRtlContext) {
        result->append(isRtl ? RLE : LRE);
        result->append(*str);
        result->append(PDF);
    } else {
        result->append(*str);
    }
    if (isolate) {
        result->append(String(markAfter(str,
                isRtl ? TextDirectionHeuristics::RTL : TextDirectionHeuristics::LTR)));
    }
    return result;
}

CharSequence* BidiFormatter::unicodeWrap(const CharSequence* str,
        const TextDirectionHeuristic* heuristic) const {
    return unicodeWrap(str, heuristic, true /* isolate */);
}

CharSequence* BidiFormatter::unicodeWrap(const CharSequence* str, bool isolate) const {
    return unicodeWrap(str, mDefaultTextDirectionHeuristic, isolate);
}

CharSequence* BidiFormatter::unicodeWrap(const CharSequence* str) const {
    return unicodeWrap(str, mDefaultTextDirectionHeuristic, true /* isolate */);
}

// ---------------------------------------------------------------------------
// unicodeWrap — plain-string family
// ---------------------------------------------------------------------------

std::u16string BidiFormatter::unicodeWrap(const std::u16string& str,
        const TextDirectionHeuristic* heuristic, bool isolate) const {
    const String s(str);
    CharSequence* result = unicodeWrap(static_cast<const CharSequence*>(&s), heuristic, isolate);
    if (result == nullptr) return std::u16string();
    // Java keeps the String via toString(); here the builder is transient.
    std::u16string text = result->toUTF16();
    delete result;
    return text;
}

std::u16string BidiFormatter::unicodeWrap(const std::u16string& str,
        const TextDirectionHeuristic* heuristic) const {
    return unicodeWrap(str, heuristic, true /* isolate */);
}

std::u16string BidiFormatter::unicodeWrap(const std::u16string& str, bool isolate) const {
    return unicodeWrap(str, mDefaultTextDirectionHeuristic, isolate);
}

std::u16string BidiFormatter::unicodeWrap(const std::u16string& str) const {
    return unicodeWrap(str, mDefaultTextDirectionHeuristic, true /* isolate */);
}

// ---------------------------------------------------------------------------
// Entry/exit direction helpers (DirectionalityEstimator)
// ---------------------------------------------------------------------------

int BidiFormatter::getExitDir(const CharSequence* str) {
    return DirectionalityEstimator(str, false /* isHtml */).getExitDir();
}

int BidiFormatter::getEntryDir(const CharSequence* str) {
    return DirectionalityEstimator(str, false /* isHtml */).getEntryDir();
}

// ---------------------------------------------------------------------------
// DirectionalityEstimator
// ---------------------------------------------------------------------------

uint8_t BidiFormatter::DirectionalityEstimator::DIR_TYPE_CACHE[DIR_TYPE_CACHE_SIZE];

uint8_t BidiFormatter::DirectionalityEstimator::getDirectionality(int codePoint) {
    return Character::getDirectionality(codePoint);
}

BidiFormatter::DirectionalityEstimator::DirectionalityEstimator(
        const CharSequence* text_, bool isHtml_)
    : text(text_),
      isHtml(isHtml_),
      length((int)text_->length()),
      charIndex(0),
      lastChar(0) {
}

uint8_t BidiFormatter::DirectionalityEstimator::getCachedDirectionality(char16_t c) {
    // Java fills DIR_TYPE_CACHE in a static initializer block; a magic static
    // does the same lazily, with no cross-TU static-init ordering hazard.
    static const bool cacheInitialized = [] {
        for (int i = 0; i < DIR_TYPE_CACHE_SIZE; i++) {
            // Calling Character::getDirectionality() is OK here, since new
            // emojis start after the end of our cache.
            DIR_TYPE_CACHE[i] = Character::getDirectionality(i);
        }
        return true;
    }();
    (void)cacheInitialized;
    return c < DIR_TYPE_CACHE_SIZE ? DIR_TYPE_CACHE[c] : getDirectionality(c);
}

int BidiFormatter::DirectionalityEstimator::getEntryDir() {
    // The reason for this method name, as opposed to getFirstStrongDir(), is
    // that "first strong" is a commonly used description of Unicode's
    // estimation algorithm, but the two must treat formatting characters quite
    // differently. Thus, we are staying away from both "first" and "last" in
    // these method names to avoid confusion.
    charIndex = 0;
    int embeddingLevel = 0;
    int embeddingLevelDir = DIR_UNKNOWN;
    int firstNonEmptyEmbeddingLevel = 0;
    while (charIndex < length && firstNonEmptyEmbeddingLevel == 0) {
        switch (dirTypeForward()) {
            case Character::DIRECTIONALITY_LEFT_TO_RIGHT_EMBEDDING:
            case Character::DIRECTIONALITY_LEFT_TO_RIGHT_OVERRIDE:
                ++embeddingLevel;
                embeddingLevelDir = DIR_LTR;
                break;
            case Character::DIRECTIONALITY_RIGHT_TO_LEFT_EMBEDDING:
            case Character::DIRECTIONALITY_RIGHT_TO_LEFT_OVERRIDE:
                ++embeddingLevel;
                embeddingLevelDir = DIR_RTL;
                break;
            case Character::DIRECTIONALITY_POP_DIRECTIONAL_FORMAT:
                --embeddingLevel;
                // To restore embeddingLevelDir to its previous value, we
                // would need a stack, which we want to avoid. Thus, at this
                // point we do not know the current embedding's directionality.
                embeddingLevelDir = DIR_UNKNOWN;
                break;
            case Character::DIRECTIONALITY_BOUNDARY_NEUTRAL:
                break;
            case Character::DIRECTIONALITY_LEFT_TO_RIGHT:
                if (embeddingLevel == 0) {
                    return DIR_LTR;
                }
                firstNonEmptyEmbeddingLevel = embeddingLevel;
                break;
            case Character::DIRECTIONALITY_RIGHT_TO_LEFT:
            case Character::DIRECTIONALITY_RIGHT_TO_LEFT_ARABIC:
                if (embeddingLevel == 0) {
                    return DIR_RTL;
                }
                firstNonEmptyEmbeddingLevel = embeddingLevel;
                break;
            default:
                firstNonEmptyEmbeddingLevel = embeddingLevel;
                break;
        }
    }

    // We have either found a non-empty embedding or scanned the entire string
    // finding neither a non-empty embedding nor a strong character outside of
    // an embedding.
    if (firstNonEmptyEmbeddingLevel == 0) {
        // We have not found a non-empty embedding. Thus, the string contains
        // neither a non-empty embedding nor a strong character outside of an
        // embedding.
        return DIR_UNKNOWN;
    }

    // We have found a non-empty embedding.
    if (embeddingLevelDir != DIR_UNKNOWN) {
        // We know the directionality of the non-empty embedding.
        return embeddingLevelDir;
    }

    // We do not remember the directionality of the non-empty embedding we
    // found. So, we go backwards to find the start of the non-empty embedding
    // and get its directionality.
    while (charIndex > 0) {
        switch (dirTypeBackward()) {
            case Character::DIRECTIONALITY_LEFT_TO_RIGHT_EMBEDDING:
            case Character::DIRECTIONALITY_LEFT_TO_RIGHT_OVERRIDE:
                if (firstNonEmptyEmbeddingLevel == embeddingLevel) {
                    return DIR_LTR;
                }
                --embeddingLevel;
                break;
            case Character::DIRECTIONALITY_RIGHT_TO_LEFT_EMBEDDING:
            case Character::DIRECTIONALITY_RIGHT_TO_LEFT_OVERRIDE:
                if (firstNonEmptyEmbeddingLevel == embeddingLevel) {
                    return DIR_RTL;
                }
                --embeddingLevel;
                break;
            case Character::DIRECTIONALITY_POP_DIRECTIONAL_FORMAT:
                ++embeddingLevel;
                break;
            default:
                break;
        }
    }
    // We should never get here.
    return DIR_UNKNOWN;
}

int BidiFormatter::DirectionalityEstimator::getExitDir() {
    // The reason for this method name, as opposed to getLastStrongDir(), is
    // that "last strong" sounds like the exact opposite of "first strong",
    // which is a commonly used description of Unicode's estimation algorithm
    // (getEntryDir() above), but the two must treat formatting characters
    // quite differently.
    charIndex = length;
    int embeddingLevel = 0;
    int lastNonEmptyEmbeddingLevel = 0;
    while (charIndex > 0) {
        switch (dirTypeBackward()) {
            case Character::DIRECTIONALITY_LEFT_TO_RIGHT:
                if (embeddingLevel == 0) {
                    return DIR_LTR;
                }
                if (lastNonEmptyEmbeddingLevel == 0) {
                    lastNonEmptyEmbeddingLevel = embeddingLevel;
                }
                break;
            case Character::DIRECTIONALITY_LEFT_TO_RIGHT_EMBEDDING:
            case Character::DIRECTIONALITY_LEFT_TO_RIGHT_OVERRIDE:
                if (lastNonEmptyEmbeddingLevel == embeddingLevel) {
                    return DIR_LTR;
                }
                --embeddingLevel;
                break;
            case Character::DIRECTIONALITY_RIGHT_TO_LEFT:
            case Character::DIRECTIONALITY_RIGHT_TO_LEFT_ARABIC:
                if (embeddingLevel == 0) {
                    return DIR_RTL;
                }
                if (lastNonEmptyEmbeddingLevel == 0) {
                    lastNonEmptyEmbeddingLevel = embeddingLevel;
                }
                break;
            case Character::DIRECTIONALITY_RIGHT_TO_LEFT_EMBEDDING:
            case Character::DIRECTIONALITY_RIGHT_TO_LEFT_OVERRIDE:
                if (lastNonEmptyEmbeddingLevel == embeddingLevel) {
                    return DIR_RTL;
                }
                --embeddingLevel;
                break;
            case Character::DIRECTIONALITY_POP_DIRECTIONAL_FORMAT:
                ++embeddingLevel;
                break;
            case Character::DIRECTIONALITY_BOUNDARY_NEUTRAL:
                break;
            default:
                if (lastNonEmptyEmbeddingLevel == 0) {
                    lastNonEmptyEmbeddingLevel = embeddingLevel;
                }
                break;
        }
    }
    return DIR_UNKNOWN;
}

uint8_t BidiFormatter::DirectionalityEstimator::dirTypeForward() {
    lastChar = (char16_t)text->charAt(charIndex);
    if (Character::isHighSurrogate(lastChar)) {
        int codePoint = Character::codePointAt(text, charIndex);
        charIndex += Character::charCount(codePoint);
        return getDirectionality(codePoint);
    }
    charIndex++;
    uint8_t dirType = getCachedDirectionality(lastChar);
    if (isHtml) {
        // Process tags and entities.
        if (lastChar == u'<') {
            dirType = skipTagForward();
        } else if (lastChar == u'&') {
            dirType = skipEntityForward();
        }
    }
    return dirType;
}

uint8_t BidiFormatter::DirectionalityEstimator::dirTypeBackward() {
    lastChar = (char16_t)text->charAt(charIndex - 1);
    if (Character::isLowSurrogate(lastChar)) {
        int codePoint = Character::codePointBefore(text, charIndex);
        charIndex -= Character::charCount(codePoint);
        return getDirectionality(codePoint);
    }
    charIndex--;
    uint8_t dirType = getCachedDirectionality(lastChar);
    if (isHtml) {
        // Process tags and entities.
        if (lastChar == u'>') {
            dirType = skipTagBackward();
        } else if (lastChar == u';') {
            dirType = skipEntityBackward();
        }
    }
    return dirType;
}

uint8_t BidiFormatter::DirectionalityEstimator::skipTagForward() {
    int initialCharIndex = charIndex;
    while (charIndex < length) {
        lastChar = (char16_t)text->charAt(charIndex++);
        if (lastChar == u'>') {
            // The end of the tag.
            return Character::DIRECTIONALITY_WHITESPACE;
        }
        if (lastChar == u'"' || lastChar == u'\'') {
            // Skip over a quoted attribute value inside the tag.
            char16_t quote = lastChar;
            while (charIndex < length
                    && (lastChar = (char16_t)text->charAt(charIndex++)) != quote) {}
        }
    }
    // The original '<' wasn't the start of a tag after all.
    charIndex = initialCharIndex;
    lastChar = u'<';
    return Character::DIRECTIONALITY_OTHER_NEUTRALS;
}

uint8_t BidiFormatter::DirectionalityEstimator::skipTagBackward() {
    int initialCharIndex = charIndex;
    while (charIndex > 0) {
        lastChar = (char16_t)text->charAt(--charIndex);
        if (lastChar == u'<') {
            // The start of the tag.
            return Character::DIRECTIONALITY_WHITESPACE;
        }
        if (lastChar == u'>') {
            break;
        }
        if (lastChar == u'"' || lastChar == u'\'') {
            // Skip over a quoted attribute value inside the tag.
            char16_t quote = lastChar;
            while (charIndex > 0
                    && (lastChar = (char16_t)text->charAt(--charIndex)) != quote) {}
        }
    }
    // The original '>' wasn't the end of a tag after all.
    charIndex = initialCharIndex;
    lastChar = u'>';
    return Character::DIRECTIONALITY_OTHER_NEUTRALS;
}

uint8_t BidiFormatter::DirectionalityEstimator::skipEntityForward() {
    while (charIndex < length
            && (lastChar = (char16_t)text->charAt(charIndex++)) != u';') {}
    return Character::DIRECTIONALITY_WHITESPACE;
}

uint8_t BidiFormatter::DirectionalityEstimator::skipEntityBackward() {
    int initialCharIndex = charIndex;
    while (charIndex > 0) {
        lastChar = (char16_t)text->charAt(--charIndex);
        if (lastChar == u'&') {
            return Character::DIRECTIONALITY_WHITESPACE;
        }
        if (lastChar == u';') {
            break;
        }
    }
    charIndex = initialCharIndex;
    lastChar = u';';
    return Character::DIRECTIONALITY_OTHER_NEUTRALS;
}

} // namespace cdroid
