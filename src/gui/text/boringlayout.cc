#include <text/boringlayout.h>
namespace cdroid{

/////////////////////////////////////////////////////////////////////////////////////////////////////////////
// make
/////////////////////////////////////////////////////////////////////////////////////////////////////////////

BoringLayout* BoringLayout::make(CharSequence* source, TextPaint* paint, int outerWidth, Alignment align,
        float spacingMult, float spacingAdd, const BoringLayout::Metrics& metrics, bool includePad) {
    return new BoringLayout(source, paint, outerWidth, align, spacingMult, spacingAdd, metrics,
            includePad);
}

BoringLayout* BoringLayout::make(CharSequence* source, TextPaint* paint, int outerWidth, Alignment align,
        float spacingMult, float spacingAdd, const BoringLayout::Metrics& metrics,
        bool includePad, TextUtils::TruncateAt ellipsize, int ellipsizedWidth) {
    return new BoringLayout(source, paint, outerWidth, align, spacingMult, spacingAdd, metrics,
            includePad, ellipsize, ellipsizedWidth);
}

BoringLayout* BoringLayout::make(CharSequence* source, TextPaint* paint, int outerWidth, Alignment align,
        const BoringLayout::Metrics& metrics, bool includePad, TextUtils::TruncateAt ellipsize,
        int ellipsizedWidth, bool useFallbackLineSpacing) {
    return new BoringLayout(source, paint, outerWidth, align, 1.f, 0.f, metrics, includePad,
            ellipsize, ellipsizedWidth, useFallbackLineSpacing);
}

/////////////////////////////////////////////////////////////////////////////////////////////////////////////
// replaceOrMake
/////////////////////////////////////////////////////////////////////////////////////////////////////////////

BoringLayout* BoringLayout::replaceOrMake(CharSequence* source, TextPaint* paint, int outerwidth,
        Alignment align, float spacingMult, float spacingAdd, const BoringLayout::Metrics& metrics,
        bool includePad) {
    if (mOwnsText) { delete getText(); mOwnsText = false; }  // stale ellipsized copy was ours
    replaceWith(source, paint, outerwidth, align, spacingMult, spacingAdd);

    mEllipsizedWidth = outerwidth;
    mEllipsizedStart = 0;
    mEllipsizedCount = 0;
    mUseFallbackLineSpacing = false;

    init(source, paint, align, metrics, includePad, true, false /* useFallbackLineSpacing */);
    return this;
}

BoringLayout* BoringLayout::replaceOrMake(CharSequence* source, TextPaint* paint, int outerWidth,
        Alignment align, float spacingMult, float spacingAdd, const BoringLayout::Metrics& metrics,
        bool includePad, TextUtils::TruncateAt ellipsize, int ellipsizedWidth) {
    bool trust;

    if (mOwnsText) { delete getText(); mOwnsText = false; }
    if (ellipsize == TextUtils::TruncateAt::NONE || ellipsize == TextUtils::TruncateAt::MARQUEE) {
        replaceWith(source, paint, outerWidth, align, 1.f, 0.f);

        mEllipsizedWidth = outerWidth;
        mEllipsizedStart = 0;
        mEllipsizedCount = 0;
        trust = true;
    } else {
        CharSequence* ellipsizedText = TextUtils::ellipsize(source, *paint,
                ellipsizedWidth, ellipsize, true,
                [this](int start, int end){ ellipsized(start, end); });
        replaceWith(ellipsizedText, paint, outerWidth, align, spacingMult, spacingAdd);
        /* ellipsize returns the SOURCE pointer itself when the text already
           fits (width <= avail) — claim ownership only of a copy it actually
           allocated; claiming the caller's text double-frees it at teardown
           (AOSP is GC-safe returning the same reference). */
        mOwnsText = (ellipsizedText != source);

        mEllipsizedWidth = ellipsizedWidth;
        trust = false;
    }

    mUseFallbackLineSpacing = false;

    init(getText(), paint, align, metrics, includePad, trust, false /* useFallbackLineSpacing */);
    return this;
}

BoringLayout* BoringLayout::replaceOrMake(CharSequence* source, TextPaint* paint, int outerWidth,
        Alignment align, const BoringLayout::Metrics& metrics, bool includePad,
        TextUtils::TruncateAt ellipsize, int ellipsizedWidth, bool useFallbackLineSpacing) {
    bool trust;

    if (mOwnsText) { delete getText(); mOwnsText = false; }
    if (ellipsize == TextUtils::TruncateAt::NONE || ellipsize == TextUtils::TruncateAt::MARQUEE) {
        replaceWith(source, paint, outerWidth, align, 1.f, 0.f);

        mEllipsizedWidth = outerWidth;
        mEllipsizedStart = 0;
        mEllipsizedCount = 0;
        trust = true;
    } else {
        // (local name must not shadow the member fn used by the callback)
        CharSequence* ellipsizedText = TextUtils::ellipsize(source, *paint, ellipsizedWidth, ellipsize, true,
                    [this](int start, int end){ ellipsized(start, end); });
        replaceWith(ellipsizedText, paint, outerWidth, align, 1.f, 0.f);
        // TextUtils::ellipsize returns the ORIGINAL object when nothing needed
        // truncating — own the text only when a fresh ellipsized copy came
        // back. The old unconditional mOwnsText=true later freed the caller's
        // own text here AND at ~BoringLayout.
        mOwnsText = (ellipsizedText != source);

        mEllipsizedWidth = ellipsizedWidth;
        trust = false;
    }

    mUseFallbackLineSpacing = useFallbackLineSpacing;

    init(getText(), paint, align, metrics, includePad, trust, useFallbackLineSpacing);
    return this;
}

/////////////////////////////////////////////////////////////////////////////////////////////////////////////
// constructors
/////////////////////////////////////////////////////////////////////////////////////////////////////////////

BoringLayout::BoringLayout(CharSequence* source, TextPaint* paint, int outerwidth, Alignment align,
        float spacingMult, float spacingAdd, const Metrics& metrics, bool includePad)
    : Layout(source, paint, outerwidth, align, TextDirectionHeuristics::LTR, spacingMult, spacingAdd,
            includePad, false /* fallbackLineSpacing */,
            outerwidth /* ellipsizedWidth */, TextUtils::TruncateAt::NONE /* ellipsize */,
            1 /* maxLines */, BREAK_STRATEGY_SIMPLE, HYPHENATION_FREQUENCY_NONE,
            {} /* leftIndents */, {} /* rightIndents */, JUSTIFICATION_MODE_NONE,
            LineBreakConfig(), false /* useBoundsForWidth */,
            false /* shiftDrawingOffsetForStartOverhang */, nullptr) {

    mEllipsizedWidth = outerwidth;
    mEllipsizedStart = 0;
    mEllipsizedCount = 0;
    mUseFallbackLineSpacing = false;

    init(source, paint, align, metrics, includePad, true, false /* useFallbackLineSpacing */);
}

BoringLayout::BoringLayout(CharSequence* source, TextPaint* paint, int outerWidth, Alignment align,
        float spacingMult, float spacingAdd, const Metrics& metrics, bool includePad,
        TextUtils::TruncateAt ellipsize, int ellipsizedWidth)
    : BoringLayout(source, paint, outerWidth, align, spacingMult, spacingAdd, metrics, includePad,
            ellipsize, ellipsizedWidth, false /* useFallbackLineSpacing */) {
}

BoringLayout::BoringLayout(CharSequence* source, TextPaint* paint, int outerWidth, Alignment align,
        float spacingMult, float spacingAdd, const Metrics& metrics, bool includePad,
        TextUtils::TruncateAt ellipsize, int ellipsizedWidth, bool useFallbackLineSpacing)
    : BoringLayout(source, paint, outerWidth, align, TextDirectionHeuristics::LTR, spacingMult,
            spacingAdd, includePad, useFallbackLineSpacing,
            ellipsizedWidth, ellipsize, 1 /* maxLines */,
            BREAK_STRATEGY_SIMPLE, HYPHENATION_FREQUENCY_NONE, {} /* leftIndents */,
            {} /* rightIndents */, JUSTIFICATION_MODE_NONE,
            LineBreakConfig(), metrics, false /* useBoundsForWidth */,
            false /* shiftDrawingOffsetForStartOverhang */, nullptr) {
}

BoringLayout::BoringLayout(CharSequence* text, TextPaint* paint, int width, Alignment align,
        float spacingMult, float spacingAdd, bool includePad, bool fallbackLineSpacing,
        int ellipsizedWidth, TextUtils::TruncateAt ellipsize, const Metrics& metrics,
        bool useBoundsForWidth, bool shiftDrawingOffsetForStartOverhang,
        const Paint::FontMetrics* minimumFontMetrics)
    : BoringLayout(text, paint, width, align, TextDirectionHeuristics::LTR,
            spacingMult, spacingAdd, includePad, fallbackLineSpacing, ellipsizedWidth,
            ellipsize, 1 /* maxLines */, BREAK_STRATEGY_SIMPLE,
            HYPHENATION_FREQUENCY_NONE, {} /* leftIndents */, {} /* rightIndents */,
            JUSTIFICATION_MODE_NONE, LineBreakConfig(), metrics, useBoundsForWidth,
            shiftDrawingOffsetForStartOverhang, minimumFontMetrics) {
}

BoringLayout::BoringLayout(CharSequence* text, TextPaint* paint, int width, Alignment align,
        const TextDirectionHeuristic* textDir, float spacingMult, float spacingAdd,
        bool includePad, bool fallbackLineSpacing, int ellipsizedWidth,
        TextUtils::TruncateAt ellipsize, int maxLines, int breakStrategy,
        int hyphenationFrequency, const std::vector<int>& leftIndents,
        const std::vector<int>& rightIndents, int justificationMode,
        const LineBreakConfig& lineBreakConfig, const Metrics& metrics,
        bool useBoundsForWidth, bool shiftDrawingOffsetForStartOverhang,
        const Paint::FontMetrics* minimumFontMetrics)
    : Layout(text, paint, width, align, textDir, spacingMult, spacingAdd, includePad,
            fallbackLineSpacing, ellipsizedWidth, ellipsize, maxLines, breakStrategy,
            hyphenationFrequency, leftIndents, rightIndents, justificationMode,
            lineBreakConfig, useBoundsForWidth, shiftDrawingOffsetForStartOverhang,
            minimumFontMetrics) {

    bool trust;

    if (ellipsize == TextUtils::TruncateAt::NONE || ellipsize == TextUtils::TruncateAt::MARQUEE) {
        mEllipsizedWidth = width;
        mEllipsizedStart = 0;
        mEllipsizedCount = 0;
        trust = true;
    } else {
        CharSequence* ellipsizedText = TextUtils::ellipsize(text, *paint,
                ellipsizedWidth, ellipsize, true,
                [this](int start, int end){ ellipsized(start, end); });
        replaceWith(ellipsizedText, paint, width, align, spacingMult, spacingAdd);
        /* Same fit-early-out as above: only a genuinely allocated ellipsized
           copy is ours to free (~BoringLayout); the input pointer is not. */
        mOwnsText = (ellipsizedText != text);

        mEllipsizedWidth = ellipsizedWidth;
        trust = false;
    }

    mUseFallbackLineSpacing = fallbackLineSpacing;
    init(getText(), paint, align, metrics, includePad, trust, fallbackLineSpacing);
}

BoringLayout::~BoringLayout(){
    if (mOwnsText) delete getText();
}

void BoringLayout::init(CharSequence* source, TextPaint* paint, Alignment align,
        const BoringLayout::Metrics& metrics, bool includePad, bool trustWidth, bool useFallbackLineSpacing) {
    int spacing;

    if (dynamic_cast<String*>(source) && align == Layout::Alignment::ALIGN_NORMAL) {
        mDirect = (String*)source;
    } else {
        mDirect = nullptr;
    }

    // (AOSP keeps `private Paint mPaint` as a live REFERENCE (BoringLayout.java:752)
    // used only by the direct-draw fast path; the port's Layout::mPaint pointer
    // plays that role. The old by-value snapshot here shadowed it and went
    // stale when the caller's paint changed — member removed.)

    if (includePad) {
        spacing = metrics.bottom - metrics.top;
        mDesc = metrics.bottom;
    } else {
        spacing = metrics.descent - metrics.ascent;
        mDesc = metrics.descent;
    }

    mBottom = spacing;

    if (trustWidth) {
        mMax = metrics.width;
    } else {
        /*
         * If we have ellipsized, we have to actually calculate the
         * width because the width that was passed in was for the
         * full text, not the ellipsized form.
         */
        TextLine* line = TextLine::obtain();
        line->set(paint, source, 0, source->length(), Layout::DIR_LEFT_TO_RIGHT,
                &DIRS_ALL_LEFT_TO_RIGHT, false/*hasTabs*/, nullptr/*TabStops*/,
                mEllipsizedStart, mEllipsizedStart + mEllipsizedCount ,useFallbackLineSpacing);
        mMax = (int) std::ceil(line->metrics(nullptr));
        TextLine::recycle(line);
    }

    if (includePad) {
        mTopPadding = metrics.top - metrics.ascent;
        mBottomPadding = metrics.bottom - metrics.descent;
    }

    mDrawingBounds=metrics.mDrawingBounds;
    mDrawingBounds.offset(0, mBottom - mDesc);
}

BoringLayout::Metrics* BoringLayout::isBoring(CharSequence* text, TextPaint* paint) {
    return isBoring(text, paint, TextDirectionHeuristics::FIRSTSTRONG_LTR, nullptr);
}

BoringLayout::Metrics* BoringLayout::isBoring(CharSequence* text, TextPaint* paint, Metrics* metrics) {
    return isBoring(text, paint, TextDirectionHeuristics::FIRSTSTRONG_LTR, metrics);
}

bool BoringLayout::hasAnyInterestingChars(CharSequence* text, int textLength) {
    constexpr int MAX_BUF_LEN = 500;
    // Fixed scan window: 1000B on the stack beats a heap vector per call
    // (this runs on every isBoring probe, even for 8-char labels).
    char16_t buffer[MAX_BUF_LEN];
    for (int start = 0; start < textLength; start += MAX_BUF_LEN) {
        const int end = std::min(start + MAX_BUF_LEN, textLength);

        // No need to worry about getting half codepoints, since we consider surrogate code
        // units "interesting" as soon we see one.
        TextUtils::getChars(text, start, end, buffer, 0);

        const int len = end - start;
        for (int i = 0; i < len; i++) {
            const char16_t c = buffer[i];
            if (c == '\n' || c == '\t' || TextUtils::couldAffectRtl(c)) {
                return true;
            }
        }
    }
    return false;
}

BoringLayout::Metrics* BoringLayout::isBoring(CharSequence* text, TextPaint* paint,
        const TextDirectionHeuristic* textDir, Metrics* metrics) {
    return isBoring(text, paint, textDir, false /* useFallbackLineSpacing */, metrics);
}

BoringLayout::Metrics* BoringLayout::isBoring(CharSequence* text, TextPaint* paint,
        const TextDirectionHeuristic* textDir, bool useFallbackLineSpacing, Metrics* metrics) {
    return isBoring(text, paint, textDir, useFallbackLineSpacing, nullptr, metrics);
}

BoringLayout::Metrics* BoringLayout::isBoring(CharSequence* text, TextPaint* paint,
        const TextDirectionHeuristic* textDir, bool useFallbackLineSpacing,
        Paint::FontMetrics* minimumFontMetrics, Metrics* metrics) {
    const int textLength = text->length();
    if (hasAnyInterestingChars(text, textLength)) {
       return nullptr;  // There are some interesting characters. Not boring.
    }
    if (textDir != nullptr && textDir->isRtl(text, 0, textLength)) {
       return nullptr;  // The heuristic considers the whole text RTL. Not boring.
    }
    Spanned* sp = dynamic_cast<Spanned*>(text);
    if (sp != nullptr) {
        auto styles = sp->getSpans(0, textLength, make_span_filter<ParagraphStyle>());
        if (styles.size() > 0) {
            return nullptr;  // There are some ParagraphStyle spans. Not boring.
        }
    }

    Metrics* fm = metrics;
    if (fm == nullptr) {
        fm = new Metrics();
    } else {
        fm->reset();
    }

    if (minimumFontMetrics != nullptr) {
        // AOSP: fm.set(minimumFontMetrics) — Paint.FontMetricsInt.set(FontMetrics)
        // truncates via floor/round/round/ceil (incl. leading), then the
        // fixLineHeightForLocale clamp keeps top above ascent and bottom
        // below descent.
        fm->top = (int)std::floor(minimumFontMetrics->top);
        fm->ascent = (int)std::floor(minimumFontMetrics->ascent + 0.5f);
        fm->descent = (int)std::floor(minimumFontMetrics->descent + 0.5f);
        fm->bottom = (int)std::ceil(minimumFontMetrics->bottom);
        fm->leading = (int)std::floor(minimumFontMetrics->leading + 0.5f);
        fm->top = std::min(fm->top, fm->ascent);
        fm->bottom = std::max(fm->bottom, fm->descent);
    }

    TextLine* line = TextLine::obtain();
    line->set(paint, text, 0, textLength, Layout::DIR_LEFT_TO_RIGHT,
            &DIRS_ALL_LEFT_TO_RIGHT, false, nullptr,
            0 /* ellipsisStart, 0 since text has not been ellipsized at this point */,
            0 /* ellipsisEnd, 0 since text has not been ellipsized at this point */,
            useFallbackLineSpacing);
    fm->width = (int) std::ceil(line->metrics(fm, &fm->mDrawingBounds, false, nullptr));
    TextLine::recycle(line);

    return fm;
}

int BoringLayout::getHeight() const{
    return mBottom;
}

int BoringLayout::getLineCount() const{
    return 1;
}

int BoringLayout::getLineTop(int line) const{
    if (line == 0)
        return 0;
    else
        return mBottom;
}

int BoringLayout::getLineDescent(int line) const{
    return mDesc;
}

int BoringLayout::getLineStart(int line) const{
    if (line == 0)
        return 0;
    else
        return getText()->length();
}

int BoringLayout::getParagraphDirection(int line) const{
    return DIR_LEFT_TO_RIGHT;
}

bool BoringLayout::getLineContainsTab(int line) const{
    return false;
}

float BoringLayout::getLineMax(int line) const{
    if (getUseBoundsForWidth()) {
        return Layout::getLineMax(line);
    }
    return mMax;
}

float BoringLayout::getLineWidth(int line) const{
    if (getUseBoundsForWidth()) {
        return Layout::getLineWidth(line);
    }
    return (line == 0 ? mMax : 0);
}

const Directions* BoringLayout::getLineDirections(int line) const{
    return &Layout::DIRS_ALL_LEFT_TO_RIGHT;
}

int BoringLayout::getTopPadding() const{
    return mTopPadding;
}

int BoringLayout::getBottomPadding() const{
    return mBottomPadding;
}

int BoringLayout::getEllipsisCount(int line) const{
    return mEllipsizedCount;
}

int BoringLayout::getEllipsisStart(int line) const{
    return mEllipsizedStart;
}

int BoringLayout::getEllipsizedWidth() const{
    return mEllipsizedWidth;
}

bool BoringLayout::isFallbackLineSpacingEnabled() const{
    return mUseFallbackLineSpacing;
}

RectF BoringLayout::computeDrawingBoundingBox() const{
    return mDrawingBounds;
}

void BoringLayout::draw(Canvas& c, Path* highlight,const Paint* highlightpaint, int cursorOffset) {
    /* Direct single-line fast path (AOSP BoringLayout.java:713-718) — NOT
     * enabled: Canvas has no draw_text(text, x, y, paint) overload (only a
     * Rect-anchored UTF-8 form), so every draw routes through Layout::draw.
    if (mDirect != nullptr && highlight == nullptr) {
        c.draw_text(mDirect, 0, mBottom - mDesc, *mPaint);
    } else */{
        Layout::draw(c, highlight, highlightpaint, cursorOffset);
    }
}

void BoringLayout::ellipsized(int start, int end) {
    mEllipsizedStart = start;
    mEllipsizedCount = end - start;
}

///////////////////////////////////////////////////////////////////////////////////////////////

RectF BoringLayout::Metrics::getDrawingBoundingBox() const{
    return mDrawingBounds;
}

void BoringLayout::Metrics::reset() {
    top = 0;
    bottom = 0;
    ascent = 0;
    descent = 0;
    width = 0;
    leading = 0;
    mDrawingBounds.setEmpty();
}
}/*endof namespace*/
