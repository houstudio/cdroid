#include <cstdint>
#include <stdexcept>
#include <text/String.h>
#include <porting/cdlog.h>
#include <text/layout.h>
#include <text/boringlayout.h>
#include <text/char16scratch.h>
#include <text/staticlayout.h>
#include <text/spannablestring.h>
#include <text/spannablestringbuilder.h>
#include <text/measuredparagraph.h>
#include <text/method/textkeylistener.h>
namespace cdroid{

const Layout::TextInclusionStrategy Layout::INCLUSION_STRATEGY_ANY_OVERLAP =
        [](const RectF& s, const RectF& a) {
            // Two rects intersect iff they are NOT separated on either axis.
            return !(s.right() <= a.left || a.right() <= s.left
                     || s.bottom() <= a.top || a.bottom() <= s.top);
        };
const Layout::TextInclusionStrategy Layout::INCLUSION_STRATEGY_CONTAINS_CENTER =
        [](const RectF& s, const RectF& a) { return a.contains(s.centerX(), s.centerY()); };
const Layout::TextInclusionStrategy Layout::INCLUSION_STRATEGY_CONTAINS_ALL =
        [](const RectF& s, const RectF& a) { return a.contains(s); };
const Directions Layout::DIRS_ALL_LEFT_TO_RIGHT({ 0, RUN_LENGTH_MASK });
const Directions Layout::DIRS_ALL_RIGHT_TO_LEFT({ 0, RUN_LENGTH_MASK | RUN_RTL_FLAG });

namespace{
   const auto TabStopSpanFilter = make_span_filter<TabStopSpan>();
   const auto LeadingMarginSpanFilter = make_span_filter<LeadingMarginSpan>();
   const auto ReplacementSpanFilter = make_span_filter<ReplacementSpan>();
   const auto AlignmentSpanFilter = make_span_filter<AlignmentSpan>();
   const auto StyleSpanFilter = make_span_filter<StyleSpan>();
}

float Layout::getDesiredWidth(CharSequence* source, const TextPaint& paint) {
    return getDesiredWidth(source, 0, source->length(), paint);
}

float Layout::getDesiredWidth(CharSequence* source, int start, int end, const TextPaint& paint) {
    return getDesiredWidth(source, start, end, paint, TextDirectionHeuristics::FIRSTSTRONG_LTR);
}

float Layout::getDesiredWidth(CharSequence* source, int start, int end, const TextPaint& paint,const TextDirectionHeuristic* textDir) {
    return getDesiredWidthWithLimit(source, start, end, paint, textDir, FLT_MAX, false);
}

float Layout::getDesiredWidthWithLimit(CharSequence* source, int start, int end,const TextPaint& paint, const TextDirectionHeuristic* textDir, float upperLimit,
        bool useBoundsForWidth) {
    float need = 0;
    int next;
    for (int i = start; i <= end; i = next) {
        next = TextUtils::indexOf(source, '\n', i, end);

        if (next < 0)
            next = end;
        // note, omits trailing paragraph char
        float w = measurePara(&paint, source, i, next, textDir, useBoundsForWidth);
        if (w > upperLimit) {
            return upperLimit;
        }
        if (w > need)
            need = w;
        next++;
    }
    return need;
}

Layout::Layout(CharSequence* text, TextPaint* paint, int width, Alignment align, float spacingMult, float spacingAdd)
    :Layout(text, paint, width, align, TextDirectionHeuristics::FIRSTSTRONG_LTR, spacingMult, spacingAdd,false, false,
            0, TextUtils::TruncateAt::NONE, INT_MAX, BREAK_STRATEGY_SIMPLE, HYPHENATION_FREQUENCY_NONE,
            {}/*leftIndents*/, {}/*leftIndents*/,JUSTIFICATION_MODE_NONE, LineBreakConfig(), false, false, nullptr){
}

Layout::Layout(CharSequence* text, TextPaint* paint, int width, Alignment align,const TextDirectionHeuristic* textDir, float spacingMult, float spacingAdd,
        bool includePad,bool fallbackLineSpacing,int ellipsizedWidth,TextUtils::TruncateAt ellipsize,int maxLines,int breakStrategy,
        int hyphenationFrequency,const std::vector<int>&leftIndents,const std::vector<int>&rightIndents,int justificationMode,
        const LineBreakConfig&lineBreakConfig, bool useBoundsForWidth,bool shiftDrawingOffsetForStartOverhang,const Paint::FontMetrics* minimumFontMetrics) {
    if (width < 0)
        throw std::invalid_argument("Layout: " + std::to_string(width) + " < 0");

    // Ensure paint doesn't have baselineShift set.
    // While normally we don't modify the paint the user passed in,
    // we were already doing this in Styled.drawUniformRun with both
    // baselineShift and bgColor.  We probably should reevaluate bgColor.
    if (paint != nullptr) {
        paint->bgColor = 0;
        paint->baselineShift = 0;
    }

    mText = text;
    mPaint = paint;
    mWidth = width;
    mAlignment = align;
    mSpacingMult = spacingMult;
    mSpacingAdd = spacingAdd;
    mIncludePad = includePad;
    mFallbackLineSpacing = fallbackLineSpacing;
    mEllipsizedWidth = ellipsize == TextUtils::TruncateAt::NONE ? width : ellipsizedWidth;
    mEllipsize = ellipsize;
    mMaxLines = maxLines;
    mBreakStrategy = breakStrategy;
    mHyphenationFrequency = hyphenationFrequency;

    mLineBackgroundSpans = nullptr;
    mSpannedText = (dynamic_cast<Spanned*>(text)!=nullptr);//text instanceof Spanned;
    mLeftIndents = leftIndents;
    mRightIndents = rightIndents;
    mJustificationMode = justificationMode;
    mLineBreakConfig = lineBreakConfig;
    mUseBoundsForWidth = useBoundsForWidth;
    mShiftDrawingOffsetForStartOverhang = shiftDrawingOffsetForStartOverhang;
    mMinimumFontMetrics = minimumFontMetrics;
    mTextDir = textDir;
}

Layout::~Layout(){
    delete mLineBackgroundSpans;
}

void Layout::replaceWith(CharSequence* text, TextPaint* paint,int width, Alignment align, float spacingmult, float spacingadd) {
    if (width < 0) {
        throw std::invalid_argument("Layout: " + std::to_string(width) + " < 0");
    }

    mText = text;
    mPaint = paint;
    mWidth = width;
    mAlignment = align;
    mSpacingMult = spacingmult;
    mSpacingAdd = spacingadd;
    mSpannedText = (dynamic_cast<Spanned*>(text)!=nullptr);//text instanceof Spanned;
}

void Layout::draw(Canvas& c) {
    draw(c, nullptr, nullptr, 0);
}

void Layout::draw(Canvas& canvas, Path* highlight,const Paint* highlightPaint, int cursorOffsetVertical) {
    const int64_t lineRange = getLineRangeForDraw(canvas);
    const int firstLine = TextUtils::unpackRangeStartFromLong(lineRange);
    const int lastLine = TextUtils::unpackRangeEndFromLong(lineRange);
    if (lastLine < 0) return;

    canvas.save();
    if (mUseBoundsForWidth && mShiftDrawingOffsetForStartOverhang) {
        const RectF drawingRect = computeDrawingBoundingBox();
        if (drawingRect.left < 0) {
            canvas.translate(-drawingRect.left, 0);
        }
    }
    drawBackground(canvas, highlight, highlightPaint, cursorOffsetVertical, firstLine, lastLine);
    drawText(canvas, firstLine, lastLine);
    canvas.restore();
}

bool Layout::isJustificationRequired(int lineNum) const{
    if (mJustificationMode == JUSTIFICATION_MODE_NONE) return false;
    const int lineEnd = getLineEnd(lineNum);
    return lineEnd < mText->length() && mText->charAt(lineEnd - 1) != '\n';
}

float Layout::getJustifyWidth(int lineNum) const{
    Alignment paraAlign = mAlignment;

    int left = 0;
    int right = mWidth;
    const int dir = getParagraphDirection(lineNum);

    std::vector<const ParcelableSpan*> spans;
    if (mSpannedText) {
        Spanned* sp = dynamic_cast<Spanned*>(mText);
        const int start = getLineStart(lineNum);
        const bool isFirstParaLine = (start == 0 || mText->charAt(start - 1) == '\n');

        if (isFirstParaLine) {
            const auto paragraphFilter = make_span_filter<ParagraphStyle>();
            const int spanEnd = sp->nextSpanTransition(start, mText->length(), paragraphFilter);
            spans = getParagraphSpans(sp, start, spanEnd, paragraphFilter);

            for (int n = spans.size() - 1; n >= 0; n--) {
                if (dynamic_cast<const AlignmentSpan*>(spans[n])) {
                    paraAlign = (Alignment)((const AlignmentSpan*) spans[n])->getAlignment();
                    break;
                }
            }
        }

        const int length = spans.size();
        bool useFirstLineMargin = isFirstParaLine;
        for (int n = 0; n < length; n++) {
            if (dynamic_cast<const LeadingMarginSpan2*>(spans[n])) {
                int count = ((const LeadingMarginSpan2*) spans[n])->getLeadingMarginLineCount();
                int startLine = getLineForOffset(sp->getSpanStart(spans[n]));
                if (lineNum < startLine + count) {
                    useFirstLineMargin = true;
                    break;
                }
            }
        }
        for (int n = 0; n < length; n++) {
            if (dynamic_cast<const LeadingMarginSpan*>(spans[n])) {
                const LeadingMarginSpan* margin = (const LeadingMarginSpan*) spans[n];
                if (dir == DIR_RIGHT_TO_LEFT) {
                    right -= margin->getLeadingMargin(useFirstLineMargin);
                } else {
                    left += margin->getLeadingMargin(useFirstLineMargin);
                }
            }
        }
    }

    Alignment align;
    if (paraAlign == Alignment::ALIGN_LEFT) {
        align = (dir == DIR_LEFT_TO_RIGHT) ?  Alignment::ALIGN_NORMAL : Alignment::ALIGN_OPPOSITE;
    } else if (paraAlign == Alignment::ALIGN_RIGHT) {
        align = (dir == DIR_LEFT_TO_RIGHT) ?  Alignment::ALIGN_OPPOSITE : Alignment::ALIGN_NORMAL;
    } else {
        align = paraAlign;
    }

    int indentWidth;
    if (align == Alignment::ALIGN_NORMAL) {
        if (dir == DIR_LEFT_TO_RIGHT) {
            indentWidth = getIndentAdjust(lineNum, Alignment::ALIGN_LEFT);
        } else {
            indentWidth = -getIndentAdjust(lineNum, Alignment::ALIGN_RIGHT);
        }
    } else if (align == Alignment::ALIGN_OPPOSITE) {
        if (dir == DIR_LEFT_TO_RIGHT) {
            indentWidth = -getIndentAdjust(lineNum, Alignment::ALIGN_RIGHT);
        } else {
            indentWidth = getIndentAdjust(lineNum, Alignment::ALIGN_LEFT);
        }
    } else { // Alignment::ALIGN_CENTER
        indentWidth = getIndentAdjust(lineNum, Alignment::ALIGN_CENTER);
    }

    return right - left - indentWidth;
}

void Layout::drawText(Canvas& canvas, int firstLine, int lastLine) {
    int previousLineBottom = getLineTop(firstLine);
    int previousLineEnd = getLineStart(firstLine);
    std::vector<const ParcelableSpan*> spans;
    int spanEnd = 0;
    TextPaint& paint = mWorkPaint;
    paint.set(*mPaint);
    CharSequence* buf = mText;

    Alignment paraAlign = mAlignment;
    TabStops* tabStops = nullptr;
    bool tabStopsIsInitialized = false;
    TextLine* tl = TextLine::obtain();

    // Draw the lines, one at a time.
    // The baseline is the top of the following line minus the current line's descent.
    for (int lineNum = firstLine; lineNum <= lastLine; lineNum++) {
        int start = previousLineEnd;
        previousLineEnd = getLineStart(lineNum + 1);
        const bool justify = isJustificationRequired(lineNum);
        const int end = getLineVisibleEnd(lineNum, start, previousLineEnd);
        paint.setStartHyphenEdit(getStartHyphenEdit(lineNum));
        paint.setEndHyphenEdit(getEndHyphenEdit(lineNum));

        const int ltop = previousLineBottom;
        const int lbottom = getLineTop(lineNum + 1);
        previousLineBottom = lbottom;
        const int lbaseline = lbottom - getLineDescent(lineNum);

        const int dir = getParagraphDirection(lineNum);
        int left = 0;
        int right = mWidth;

        if (mSpannedText) {
            Spanned* sp = dynamic_cast<Spanned*>(buf);
            int textLength = buf->length();
            bool isFirstParaLine = (start == 0 || buf->charAt(start - 1) == '\n');

            // New batch of paragraph styles, collect into spans array.
            // Compute the alignment, last alignment style wins.
            // Reset tabStops, we'll rebuild if we encounter a line with
            // tabs.
            // We expect paragraph spans to be relatively infrequent, use
            // spanEnd so that we can check less frequently.  Since
            // paragraph styles ought to apply to entire paragraphs, we can
            // just collect the ones present at the start of the paragraph.
            // If spanEnd is before the end of the paragraph, that's not
            // our problem.
            if (start >= spanEnd && (lineNum == firstLine || isFirstParaLine)) {
                const auto paragraphFilter = make_span_filter<ParagraphStyle>();
                spanEnd = sp->nextSpanTransition(start, textLength,paragraphFilter);
                spans = getParagraphSpans(sp, start, spanEnd, paragraphFilter);

                paraAlign = mAlignment;
                for (int n = spans.size() - 1; n >= 0; n--) {
                    if (dynamic_cast<const AlignmentSpan*>(spans[n])) {
                        paraAlign = (Alignment)((const AlignmentSpan*)spans[n])->getAlignment();
                        break;
                    }
                }

                tabStopsIsInitialized = false;
            }

            // Draw all leading margin spans.  Adjust left or right according
            // to the paragraph direction of the line.
            const int length = spans.size();
            bool useFirstLineMargin = isFirstParaLine;
            for (int n = 0; n < length; n++) {
                if (dynamic_cast<const LeadingMarginSpan2*>(spans[n])) {
                    int count = ((const LeadingMarginSpan2*) spans[n])->getLeadingMarginLineCount();
                    int startLine = getLineForOffset(sp->getSpanStart(spans[n]));
                    // if there is more than one LeadingMarginSpan2, use
                    // the count that is greatest
                    if (lineNum < startLine + count) {
                        useFirstLineMargin = true;
                        break;
                    }
                }
            }
            for (int n = 0; n < length; n++) {
                if (dynamic_cast<const LeadingMarginSpan*>(spans[n])) {
                    const LeadingMarginSpan* margin = (const LeadingMarginSpan*) spans[n];
                    if (dir == DIR_RIGHT_TO_LEFT) {
                        margin->drawLeadingMargin(canvas, paint, right, dir, ltop,
                                lbaseline, lbottom, buf, start, end, isFirstParaLine, this);
                        right -= margin->getLeadingMargin(useFirstLineMargin);
                    } else {
                        margin->drawLeadingMargin(canvas, paint, left, dir, ltop,
                                lbaseline, lbottom, buf, start, end, isFirstParaLine, this);
                        left += margin->getLeadingMargin(useFirstLineMargin);
                    }
                }
            }
        }

        const bool hasTab = getLineContainsTab(lineNum);
        // Can't tell if we have tabs for sure, currently
        if (hasTab && !tabStopsIsInitialized) {
            if (tabStops == nullptr) {
                tabStops = new TabStops(TAB_INCREMENT, spans);
            } else {
                tabStops->reset(TAB_INCREMENT, spans);
            }
            tabStopsIsInitialized = true;
        }

        // Determine whether the line aligns to normal, opposite, or center.
        Alignment align = paraAlign;
        if (align == Alignment::ALIGN_LEFT) {
            align = (dir == DIR_LEFT_TO_RIGHT) ?
                Alignment::ALIGN_NORMAL : Alignment::ALIGN_OPPOSITE;
        } else if (align == Alignment::ALIGN_RIGHT) {
            align = (dir == DIR_LEFT_TO_RIGHT) ?
                Alignment::ALIGN_OPPOSITE : Alignment::ALIGN_NORMAL;
        }

        int x;
        int indentWidth;
        if (align == Alignment::ALIGN_NORMAL) {
            if (dir == DIR_LEFT_TO_RIGHT) {
                indentWidth = getIndentAdjust(lineNum, Alignment::ALIGN_LEFT);
                x = left + indentWidth;
            } else {
                indentWidth = -getIndentAdjust(lineNum, Alignment::ALIGN_RIGHT);
                x = right - indentWidth;
            }
        } else {
            int max = (int)getLineExtent(lineNum, tabStops, false);
            if (align == Alignment::ALIGN_OPPOSITE) {
                if (dir == DIR_LEFT_TO_RIGHT) {
                    indentWidth = -getIndentAdjust(lineNum, Alignment::ALIGN_RIGHT);
                    x = right - max - indentWidth;
                } else {
                    indentWidth = getIndentAdjust(lineNum, Alignment::ALIGN_LEFT);
                    x = left - max + indentWidth;
                }
            } else { // Alignment::ALIGN_CENTER
                indentWidth = getIndentAdjust(lineNum, Alignment::ALIGN_CENTER);
                max = max & ~1;
                x = ((right + left - max) >> 1) + indentWidth;
            }
        }

        const Directions* directions = getLineDirections(lineNum);
        if ((directions == &DIRS_ALL_LEFT_TO_RIGHT) && !mSpannedText && !hasTab && !justify) {
            // XXX: assumes there's nothing additional to be done
            //canvas.drawText(buf, start, end, x, lbaseline, paint);
            if (const char16_t* data = buf->u16data()) {
                // Zero-copy single-run fast path (storage-backed sequence).
                paint.drawTextRun(canvas, data, start, end - start, 0, 0, x, lbaseline, false);
            } else {
                ScopedChar16Buffer dest(end-start);
                buf->getChars(start,end,dest.data(),0);
                paint.drawTextRun(canvas,dest.data(),0,dest.size(),0,0,x,lbaseline,false);
            }
        } else {
            tl->set(&paint, buf, start, end, dir, directions, hasTab, tabStops,
                    getEllipsisStart(lineNum), getEllipsisStart(lineNum) + getEllipsisCount(lineNum),
                    isFallbackLineSpacingEnabled());
            if (justify) {
                tl->justify(mJustificationMode, right - left - indentWidth);
            }
            tl->draw(canvas, x, ltop, lbaseline, lbottom);
        }
    }

    TextLine::recycle(tl);
    /*AOSP leaks the per-draw TabStops to GC; free it here (TextLine borrows
      mTabs only across tl->draw, which has happened above).*/
    delete tabStops;
}

void Layout::drawBackground(Canvas& canvas, Path* highlight,const Paint* highlightPaint,
        int cursorOffsetVertical, int firstLine, int lastLine) {
    // First, draw LineBackgroundSpans.
    // LineBackgroundSpans know nothing about the alignment, margins, or
    // direction of the layout or line.  XXX: Should they?
    // They are evaluated at each line.
    if (mSpannedText) {

        Spanned* buffer = dynamic_cast<Spanned*>(mText);
        const int textLength = buffer->length();
        if(mLineBackgroundSpans==nullptr){
            mLineBackgroundSpans=new SpanSet(make_span_filter<LineBackgroundSpan>());
        }
        mLineBackgroundSpans->init(buffer, 0, textLength);
        if (mLineBackgroundSpans->numberOfSpans > 0) {
            int previousLineBottom = getLineTop(firstLine);
            int previousLineEnd = getLineStart(firstLine);
            std::vector<const ParcelableSpan*> spans ;
            int spansLength = 0;
            const TextPaint* paint = mPaint;
            int spanEnd = 0;
            const int width = mWidth;
            for (int i = firstLine; i <= lastLine; i++) {
                int start = previousLineEnd;
                int end = getLineStart(i + 1);
                previousLineEnd = end;

                int ltop = previousLineBottom;
                int lbottom = getLineTop(i + 1);
                previousLineBottom = lbottom;
                int lbaseline = lbottom - getLineDescent(i);

                if (end >= spanEnd) {
                    // These should be infrequent, so we'll use this so that
                    // we don't have to check as often.
                    spanEnd = mLineBackgroundSpans->getNextTransition(start, textLength);
                    // All LineBackgroundSpans on a line contribute to its background.
                    spansLength = 0;
                    spans.clear();  // AOSP reuses the array but writes AT spansLength;
                                    // push_back appends, so stale entries from the
                                    // previous paragraph would be drawn again.
                    // Duplication of the logic of getParagraphSpans
                    if (start != end || start == 0) {
                        // Equivalent to a getSpans(start, end), but filling the 'spans' local
                        // array instead to reduce memory allocation
                        for (int j = 0; j < mLineBackgroundSpans->numberOfSpans; j++) {
                            // equal test is valid since both intervals are not empty by
                            // construction
                            if (mLineBackgroundSpans->spanStarts[j] >= end ||
                                    mLineBackgroundSpans->spanEnds[j] <= start) continue;
                            spans.push_back(mLineBackgroundSpans->spans[j]);// = GrowingArrayUtils.append( spans, spansLength, mLineBackgroundSpans.spans[j]);
                            spansLength++;
                        }
                    }
                }

                for (int n = 0; n < spansLength; n++) {
                    LineBackgroundSpan* lineBackgroundSpan = (LineBackgroundSpan*) spans[n];
                    lineBackgroundSpan->drawBackground(canvas, *paint, 0, width,
                            ltop, lbaseline, lbottom, buffer, start, end, i);
                }
            }
        }
        mLineBackgroundSpans->recycle();
    }

    // There can be a highlight even without spans if we are drawing
    // a non-spanned transformation of a spanned editing buffer.
    if (highlight != nullptr) {
        if (cursorOffsetVertical != 0) canvas.translate(0, cursorOffsetVertical);
        //canvas.drawPath(highlight, highlightPaint);
        // Port's drawPath translation (see gesture/hwvectordrawable): set the
        // paint color, append the path, fill. The old dead Style fetch is gone.
        canvas.set_color(highlightPaint->getColor());
        highlight->append_to_context(&canvas);
        canvas.fill();
        if (cursorOffsetVertical != 0) canvas.translate(0, -cursorOffsetVertical);
    }
}

static bool getClipBounds(Canvas& cr, Rect&r){
    double x1,  y1, x2, y2;
    cr.get_clip_extents(x1, y1, x2, y2);

    if (x1 >= x2 || y1 >= y2) {
        return false;
    }
    r.left = static_cast<int>(std::floor(x1));
    r.top = static_cast<int>(std::floor(y1));
    r.width  = static_cast<int>(std::ceil(x2) - std::floor(x1));
    r.height = static_cast<int>(std::ceil(y2) - std::floor(y1));
    return true;
}
int64_t Layout::getLineRangeForDraw(Canvas& canvas) const{
    int dtop, dbottom;
    Rect tmpRect;
    if (!getClipBounds(canvas,tmpRect)) {
        // Negative range end used as a special flag
        return TextUtils::packRangeInLong(0, -1);
    }
    dtop = tmpRect.top;
    dbottom = tmpRect.bottom();

    const int top = std::max(dtop, 0);
    const int bottom = std::min(getLineTop(getLineCount()), dbottom);

    if (top >= bottom) return TextUtils::packRangeInLong(0, -1);
    return  TextUtils::packRangeInLong(getLineForVertical(top), getLineForVertical(bottom));
}

int Layout::getLineStartPos(int line, int left, int right) const{
    // Adjust the point at which to start rendering depending on the
    // alignment of the paragraph.
    Alignment align = getParagraphAlignment(line);
    const int dir = getParagraphDirection(line);

    if (align == Alignment::ALIGN_LEFT) {
        align = (dir == DIR_LEFT_TO_RIGHT) ? Alignment::ALIGN_NORMAL : Alignment::ALIGN_OPPOSITE;
    } else if (align == Alignment::ALIGN_RIGHT) {
        align = (dir == DIR_LEFT_TO_RIGHT) ? Alignment::ALIGN_OPPOSITE : Alignment::ALIGN_NORMAL;
    }

    int x;
    if (align == Alignment::ALIGN_NORMAL) {
        if (dir == DIR_LEFT_TO_RIGHT) {
            x = left + getIndentAdjust(line, Alignment::ALIGN_LEFT);
        } else {
            x = right + getIndentAdjust(line, Alignment::ALIGN_RIGHT);
        }
    } else {
        TabStops* tabStops = nullptr;
        if (mSpannedText && getLineContainsTab(line)) {
            Spanned* spanned = dynamic_cast<Spanned*>(mText);
            int start = getLineStart(line);
            int spanEnd = spanned->nextSpanTransition(start, spanned->length(), TabStopSpanFilter);
            auto tabSpans = getParagraphSpans(spanned, start, spanEnd, TabStopSpanFilter);
            if (tabSpans.size() > 0) {
                tabStops = new TabStops(TAB_INCREMENT, tabSpans);
            }
        }
        int max = (int)getLineExtent(line, tabStops, false);
        /*AOSP leaks this TabStops to GC; the pointer is no longer needed
          once the extent is measured. Null (no tab spans) deletes safely.*/
        delete tabStops;
        if (align == Alignment::ALIGN_OPPOSITE) {
            if (dir == DIR_LEFT_TO_RIGHT) {
                x = right - max + getIndentAdjust(line, Alignment::ALIGN_RIGHT);
            } else {
                // max is negative here
                x = left - max + getIndentAdjust(line, Alignment::ALIGN_LEFT);
            }
        } else { // Alignment::ALIGN_CENTER
            max = max & ~1;
            x = (left + right - max) >> 1 + getIndentAdjust(line, Alignment::ALIGN_CENTER);
        }
    }
    return x;
}

void Layout::increaseWidthTo(int wid) {
    if (wid < mWidth) {
        throw std::runtime_error("attempted to reduce Layout width");
    }
    mWidth = wid;
}

RectF Layout::computeDrawingBoundingBox() const{
    float left = 0;
    float right = 0;
    float top = 0;
    float bottom = 0;
    TextLine* tl = TextLine::obtain();
    RectF rectF;
    for (int line = 0; line < getLineCount(); ++line) {
        const int start = getLineStart(line);
        const int end = getLineVisibleEnd(line);

        const Directions* directions = getLineDirections(line);
        // Returned directions can actually be null. Checked BEFORE the
        // per-line TabStops allocation (the old order leaked it on continue).
        if (directions == nullptr) {
            continue;
        }
        const bool hasTabs = getLineContainsTab(line);
        TabStops* tabStops = nullptr;
        if (hasTabs && dynamic_cast<Spanned*>(mText)) {
            // Just checking this line should be good enough, tabs should be
            // consistent across all lines in a paragraph.
            auto tabs = getParagraphSpans(dynamic_cast<Spanned*>(mText), start, end, make_span_filter<TabStopSpan>());
            if (tabs.size() > 0) {
                tabStops = new TabStops(TAB_INCREMENT, tabs);
            }
        }
        const int dir = getParagraphDirection(line);

        TextPaint& paint = mWorkPaint;
        paint.set(*mPaint);
        paint.setStartHyphenEdit(getStartHyphenEdit(line));
        paint.setEndHyphenEdit(getEndHyphenEdit(line));
        tl->set(&paint, mText, start, end, dir, directions, hasTabs, tabStops,
                getEllipsisStart(line), getEllipsisStart(line) + getEllipsisCount(line),
                isFallbackLineSpacingEnabled());
        if (isJustificationRequired(line)) {
            tl->justify(mJustificationMode, getJustifyWidth(line));
        }
        tl->metrics(nullptr, &rectF, false, nullptr);

        float lineLeft = rectF.left;
        float lineRight = rectF.right();
        float lineTop = rectF.top + getLineBaseline(line);
        float lineBottom = rectF.bottom() + getLineBaseline(line);
        if (getParagraphDirection(line) == Layout::DIR_RIGHT_TO_LEFT) {
            lineLeft += getWidth();
            lineRight += getWidth();
        }

        if (line == 0) {
            left = lineLeft;
            right = lineRight;
            top = lineTop;
            bottom = lineBottom;
        } else {
            left = std::min(left, lineLeft);
            right = std::max(right, lineRight);
            top = std::min(top, lineTop);
            bottom = std::max(bottom, lineBottom);
        }
        delete tabStops;  // per-line TabStops: TextLine only borrows it
    }
    TextLine::recycle(tl);
    return {left, top, right-left, bottom-top};
}

int Layout::getLineBounds(int line, Rect* bounds) const{
    if (bounds != nullptr) {
        bounds->left = 0;     // ???
        bounds->top = getLineTop(line);
        bounds->width = mWidth;   // ???
        // AOSP sets the ABSOLUTE bottom = getLineTop(line+1); CDROID's Rect is
        // {left, top, width, height}, so store the height that implies. The
        // old absolute store made bottom() = top(line) + top(line+1).
        bounds->height = getLineTop(line + 1) - getLineTop(line);
    }
    return getLineBaseline(line);
}

bool Layout::isLevelBoundary(int offset) const{
    int line = getLineForOffset(offset);
    const Directions* dirs = getLineDirections(line);
    if (dirs == &DIRS_ALL_LEFT_TO_RIGHT || dirs == &DIRS_ALL_RIGHT_TO_LEFT) {
        return false;
    }

    auto& runs = dirs->mDirections;
    int lineStart = getLineStart(line);
    int lineEnd = getLineEnd(line);
    if (offset == lineStart || offset == lineEnd) {
        int paraLevel = getParagraphDirection(line) == 1 ? 0 : 1;
        int runIndex = offset == lineStart ? 0 : runs.size() - 2;
        return ((runs[runIndex + 1] >> RUN_LEVEL_SHIFT) & RUN_LEVEL_MASK) != paraLevel;
    }

    offset -= lineStart;
    for (int i = 0; i < runs.size(); i += 2) {
        if (offset == runs[i]) {
            return true;
        }
    }
    return false;
}

bool Layout::isRtlCharAt(int offset) const{
    int line = getLineForOffset(offset);
    const Directions* dirs = getLineDirections(line);
    if (dirs == &DIRS_ALL_LEFT_TO_RIGHT) {
        return false;
    }
    if (dirs == &DIRS_ALL_RIGHT_TO_LEFT) {
        return  true;
    }
    auto& runs = dirs->mDirections;
    int lineStart = getLineStart(line);
    for (int i = 0; i < runs.size(); i += 2) {
        int start = lineStart + runs[i];
        int limit = start + (runs[i+1] & RUN_LENGTH_MASK);
        if (offset >= start && offset < limit) {
            int level = (runs[i+1] >> RUN_LEVEL_SHIFT) & RUN_LEVEL_MASK;
            return ((level & 1) != 0);
        }
    }
    // Should happen only if the offset is "out of bounds"
    return false;
}

int64_t Layout::getRunRange(int offset) const{
    int line = getLineForOffset(offset);
    const Directions* dirs = getLineDirections(line);
    if (dirs == &DIRS_ALL_LEFT_TO_RIGHT || dirs == &DIRS_ALL_RIGHT_TO_LEFT) {
        return TextUtils::packRangeInLong(0, getLineEnd(line));
    }
    auto& runs = dirs->mDirections;
    int lineStart = getLineStart(line);
    for (int i = 0; i < runs.size(); i += 2) {
        int start = lineStart + runs[i];
        int limit = start + (runs[i+1] & RUN_LENGTH_MASK);
        if (offset >= start && offset < limit) {
            return TextUtils::packRangeInLong(start, limit);
        }
    }
    // Should happen only if the offset is "out of bounds"
    return TextUtils::packRangeInLong(0, getLineEnd(line));
}

bool Layout::primaryIsTrailingPrevious(int offset) const{
    int line = getLineForOffset(offset);
    int lineStart = getLineStart(line);
    int lineEnd = getLineEnd(line);
    auto runs = getLineDirections(line)->mDirections;

    int levelAt = -1;
    for (int i = 0; i < runs.size(); i += 2) {
        int start = lineStart + runs[i];
        int limit = start + (runs[i+1] & RUN_LENGTH_MASK);
        if (limit > lineEnd) {
            limit = lineEnd;
        }
        if (offset >= start && offset < limit) {
            if (offset > start) {
                // Previous character is at same level, so don't use trailing.
                return false;
            }
            levelAt = (runs[i+1] >> RUN_LEVEL_SHIFT) & RUN_LEVEL_MASK;
            break;
        }
    }
    if (levelAt == -1) {
        // Offset was limit of line.
        levelAt = getParagraphDirection(line) == 1 ? 0 : 1;
    }

    // At level boundary, check previous level.
    int levelBefore = -1;
    if (offset == lineStart) {
        levelBefore = getParagraphDirection(line) == 1 ? 0 : 1;
    } else {
        offset -= 1;
        for (int i = 0; i < runs.size(); i += 2) {
            int start = lineStart + runs[i];
            int limit = start + (runs[i+1] & RUN_LENGTH_MASK);
            if (limit > lineEnd) {
                limit = lineEnd;
            }
            if (offset >= start && offset < limit) {
                levelBefore = (runs[i+1] >> RUN_LEVEL_SHIFT) & RUN_LEVEL_MASK;
                break;
            }
        }
    }

    return levelBefore < levelAt;
}

std::vector<bool> Layout::primaryIsTrailingPreviousAllLineOffsets(int line) const{
    const int lineStart = getLineStart(line);
    const int lineEnd = getLineEnd(line);
    // Borrow, don't copy: the old `auto runs =` cloned the directions
    // vector every call (the TextLine::getOffsetToLeftRightOf precedent).
    const auto& runs = getLineDirections(line)->mDirections;

    std::vector<bool> trailing (lineEnd - lineStart + 1);

    std::vector<uint8_t>& level = mCursorLevelScratch;   // grow-only scratch
    level.assign(lineEnd - lineStart + 1, 0);
    for (int i = 0; i < runs.size(); i += 2) {
        int start = lineStart + runs[i];
        int limit = start + (runs[i + 1] & RUN_LENGTH_MASK);
        if (limit > lineEnd) {
            limit = lineEnd;
        }
        if (limit == start) {
            continue;
        }
        level[limit - lineStart - 1] =
                (uint8_t) ((runs[i + 1] >> RUN_LEVEL_SHIFT) & RUN_LEVEL_MASK);
    }

    for (int i = 0; i < runs.size(); i += 2) {
        const int start = lineStart + runs[i];
        uint8_t currentLevel = (uint8_t) ((runs[i + 1] >> RUN_LEVEL_SHIFT) & RUN_LEVEL_MASK);
        trailing[start - lineStart] = currentLevel > (start == lineStart
                ? (getParagraphDirection(line) == 1 ? 0 : 1)
                : level[start - lineStart - 1]);
    }

    return trailing;
}

float Layout::getHorizontal(int offset, bool primary) const{
    return primary ? getPrimaryHorizontal(offset) : getSecondaryHorizontal(offset);
}

float Layout::getHorizontal(int offset, bool trailing, bool clamped) const{
    int line = getLineForOffset(offset);
    return getHorizontal(offset, trailing, line, clamped);
}

float Layout::getHorizontal(int offset, bool trailing, int line, bool clamped) const{
    int start = getLineStart(line);
    int end = getLineEnd(line);
    int dir = getParagraphDirection(line);
    bool hasTab = getLineContainsTab(line);
    const Directions* directions = getLineDirections(line);

    TabStops* tabStops = nullptr;
    Spanned* spannedText = dynamic_cast<Spanned*>(mText);
    if (hasTab && spannedText != nullptr) {
        // Just checking this line should be good enough, tabs should be
        // consistent across all lines in a paragraph.
        auto tabs = getParagraphSpans(spannedText, start, end, TabStopSpanFilter);
        if (tabs.size() > 0) {
            // XXX should reuse (AOSP's own comment) — per-site scratch, reset()
            // keeps capacity. Single UI thread, like TextLine's pool.
            static TabStops* sTabStops = new TabStops(TAB_INCREMENT, tabs);
            sTabStops->reset(TAB_INCREMENT, tabs);
            tabStops = sTabStops;
        }
    }

    TextLine* tl = TextLine::obtain();
    tl->set(mPaint, mText, start, end, dir, directions, hasTab, tabStops,
            getEllipsisStart(line), getEllipsisStart(line) + getEllipsisCount(line),
            isFallbackLineSpacingEnabled());
    float wid = tl->measure(offset - start, trailing, nullptr);
    TextLine::recycle(tl);

    if (clamped && wid > mWidth) {
        wid = mWidth;
    }
    int left = getParagraphLeft(line);
    int right = getParagraphRight(line);

    return getLineStartPos(line, left, right) + wid;
}

std::vector<float> Layout::getLineHorizontals(int line, bool clamped, bool primary) {
    int start = getLineStart(line);
    int end = getLineEnd(line);
    int dir = getParagraphDirection(line);
    bool hasTab = getLineContainsTab(line);
    const Directions* directions = getLineDirections(line);

    TabStops* tabStops = nullptr;
    Spanned* spannedText = dynamic_cast<Spanned*>(mText);
    if (hasTab && spannedText != nullptr) {
        // Just checking this line should be good enough, tabs should be
        // consistent across all lines in a paragraph.
        auto tabs = getParagraphSpans(spannedText, start, end, TabStopSpanFilter);
        if (tabs.size() > 0) {
            // XXX should reuse (AOSP's own comment) — per-site scratch, reset()
            // keeps capacity. Single UI thread, like TextLine's pool.
            static TabStops* sTabStops = new TabStops(TAB_INCREMENT, tabs);
            sTabStops->reset(TAB_INCREMENT, tabs);
            tabStops = sTabStops;
        }
    }

    TextLine* tl = TextLine::obtain();
    tl->set(mPaint, mText, start, end, dir, directions, hasTab, tabStops,
            getEllipsisStart(line), getEllipsisStart(line) + getEllipsisCount(line),
            isFallbackLineSpacingEnabled());
    auto trailings = primaryIsTrailingPreviousAllLineOffsets(line);
    if (!primary) {
        for (int offset = 0; offset < trailings.size(); ++offset) {
            trailings[offset] = !trailings[offset];
        }
    }
    std::vector<float> wid = tl->measureAllOffsets(trailings, nullptr);
    TextLine::recycle(tl);

    if (clamped) {
        for (int offset = 0; offset < wid.size(); ++offset) {
            if (wid[offset] > mWidth) {
                wid[offset] = mWidth;
            }
        }
    }
    int left = getParagraphLeft(line);
    int right = getParagraphRight(line);

    int lineStartPos = getLineStartPos(line, left, right);
    std::vector<float> horizontal(end - start + 1);
    for (int offset = 0; offset < horizontal.size(); ++offset) {
        horizontal[offset] = lineStartPos + wid[offset];
    }
    return horizontal;
}

float Layout::getLineLeft(int line) const{
    const int dir = getParagraphDirection(line);
    Alignment align = getParagraphAlignment(line);
    // Before Q, StaticLayout.Builder.setAlignment didn't check whether the input alignment
    // is null. And when it is null, the old behavior is the same as ALIGN_CENTER.
    // To keep consistency, we convert a null alignment to ALIGN_CENTER.
    if (align == Alignment::NONE) {
        align = Alignment::ALIGN_CENTER;
    }

    // First convert combinations of alignment and direction settings to
    // three basic cases: ALIGN_LEFT, ALIGN_RIGHT and ALIGN_CENTER.
    // For unexpected cases, it will fallback to ALIGN_LEFT.
    Alignment resultAlign;
    switch(align) {
        case ALIGN_NORMAL:
            resultAlign =
                    dir == DIR_RIGHT_TO_LEFT ? Alignment::ALIGN_RIGHT : Alignment::ALIGN_LEFT;
            break;
        case ALIGN_OPPOSITE:
            resultAlign =
                    dir == DIR_RIGHT_TO_LEFT ? Alignment::ALIGN_LEFT : Alignment::ALIGN_RIGHT;
            break;
        case ALIGN_CENTER:
            resultAlign = Alignment::ALIGN_CENTER;
            break;
        case ALIGN_RIGHT:
            resultAlign = Alignment::ALIGN_RIGHT;
            break;
        default: /* align == Alignment::ALIGN_LEFT */
            resultAlign = Alignment::ALIGN_LEFT;
    }

    // Here we must use getLineMax() to do the computation, because it maybe overridden by
    // derived class. And also note that line max equals the width of the text in that line
    // plus the leading margin.
    switch (resultAlign) {
        case ALIGN_CENTER:
            // This computation only works when mWidth equals leadingMargin plus
            // the width of text in this line. If this condition doesn't meet anymore,
            // please change here too.
            return (float) std::floor(getParagraphLeft(line) + (mWidth - getLineMax(line)) / 2);
        case ALIGN_RIGHT:
            return mWidth - getLineMax(line);
        default: /* resultAlign == Alignment::ALIGN_LEFT */
            return 0;
    }
    return 0;
}

float Layout::getLineRight(int line) const {
    const int dir = getParagraphDirection(line);
    Alignment align = getParagraphAlignment(line);
    // Before Q, StaticLayout.Builder.setAlignment didn't check whether the input alignment
    // is null. And when it is null, the old behavior is the same as ALIGN_CENTER.
    // To keep consistency, we convert a null alignment to ALIGN_CENTER.
    if (align == Alignment::NONE) {
        align = Alignment::ALIGN_CENTER;
    }
    Alignment resultAlign;
    switch(align) {
        case ALIGN_NORMAL:
            resultAlign = dir == DIR_RIGHT_TO_LEFT ? Alignment::ALIGN_RIGHT : Alignment::ALIGN_LEFT;
            break;
        case ALIGN_OPPOSITE:
            resultAlign = dir == DIR_RIGHT_TO_LEFT ? Alignment::ALIGN_LEFT : Alignment::ALIGN_RIGHT;
            break;
        case ALIGN_CENTER:
            resultAlign = Alignment::ALIGN_CENTER;
            break;
        case ALIGN_RIGHT:
            resultAlign = Alignment::ALIGN_RIGHT;
            break;
        default: /* align == Alignment::ALIGN_LEFT */
            resultAlign = Alignment::ALIGN_LEFT;
    }
    switch (resultAlign) {
        case ALIGN_CENTER:
            // This computation only works when mWidth equals leadingMargin plus width of the
            // text in this line. If this condition doesn't meet anymore, please change here.
            return (float) std::ceil(getParagraphRight(line) - (mWidth - getLineMax(line)) / 2);
        case ALIGN_RIGHT:
            return mWidth;
        default: /* resultAlign == Alignment::ALIGN_LEFT */
            return getLineMax(line);
    }
    return 0;
}

float Layout::getLineMax(int line) const {
    float margin = getParagraphLeadingMargin(line);
    float signedExtent = getLineExtent(line, false);
    return margin + (signedExtent >= 0 ? signedExtent : -signedExtent);
}

float Layout::getLineWidth(int line) const {
    float margin = getParagraphLeadingMargin(line);
    float signedExtent = getLineExtent(line, true);
    return margin + (signedExtent >= 0 ? signedExtent : -signedExtent);
}

float Layout::getLineExtent(int line, bool full) const{
    /*AOSP's 2-arg overload builds the paragraph's TabStops and delegates to
      the 3-arg one (Layout.java:1720-1736); the body here used to duplicate
      the 3-arg measure (the twin-block review finding).*/
    const bool hasTabs = getLineContainsTab(line);
    TabStops* tabStops = nullptr;
    Spanned* spannedText = dynamic_cast<Spanned*>(mText);
    if (hasTabs && spannedText != nullptr) {
        // Just checking this line should be good enough, tabs should be
        // consistent across all lines in a paragraph.
        const int end = full ? getLineEnd(line) : getLineVisibleEnd(line);
        auto tabs = getParagraphSpans(spannedText, getLineStart(line), end, TabStopSpanFilter);
        if (tabs.size() > 0) {
            tabStops = new TabStops(TAB_INCREMENT, tabs);
        }
    }
    // Returned directions can actually be null (the 3-arg overload has no
    // such guard — AOSP never checks there either).
    if (getLineDirections(line) == nullptr) {
        delete tabStops;  // AOSP leaks this to GC; TextLine only borrows it
        return 0.f;
    }
    const float width = getLineExtent(line, tabStops, full);
    delete tabStops;  // AOSP leaks this to GC; TextLine only borrows it
    return width;
}

float Layout::getLineExtent(int line, TabStops* tabStops, bool full) const{
    const int start = getLineStart(line);
    const int end = full ? getLineEnd(line) : getLineVisibleEnd(line);
    const bool hasTabs = getLineContainsTab(line);
    const Directions* directions = getLineDirections(line);
    const int dir = getParagraphDirection(line);

    TextLine* tl = TextLine::obtain();
    TextPaint& paint = mWorkPaint;
    paint.set(*mPaint);
    paint.setStartHyphenEdit(getStartHyphenEdit(line));
    paint.setEndHyphenEdit(getEndHyphenEdit(line));
    tl->set(&paint, mText, start, end, dir, directions, hasTabs, tabStops,
            getEllipsisStart(line), getEllipsisStart(line) + getEllipsisCount(line),
            isFallbackLineSpacingEnabled());
    if (isJustificationRequired(line)) {
        tl->justify(mJustificationMode, getJustifyWidth(line));
    }
    const float width = tl->metrics(nullptr, nullptr, mUseBoundsForWidth, nullptr);
    TextLine::recycle(tl);
    return width;
}

int Layout::getLineForVertical(int vertical) const{
    int high = getLineCount(), low = -1, guess;

    while (high - low > 1) {
        guess = (high + low) / 2;

        if (getLineTop(guess) > vertical)
            high = guess;
        else
            low = guess;
    }

    if (low < 0)
        return 0;
    else
        return low;
}

int Layout::getLineForOffset(int offset) const{
    int high = getLineCount(), low = -1, guess;

    while (high - low > 1) {
        guess = (high + low) / 2;

        if (getLineStart(guess) > offset)
            high = guess;
        else
            low = guess;
    }

    if (low < 0) {
        return 0;
    } else {
        return low;
    }
}

int Layout::getOffsetForHorizontal(int line, float horiz, bool primary) const{
    // TODO: use Paint.getOffsetForAdvance to avoid binary search
    const int lineEndOffset = getLineEnd(line);
    const int lineStartOffset = getLineStart(line);

    const Directions* dirs = getLineDirections(line);

    TextLine* tl = TextLine::obtain();
    // XXX: we don't care about tabs as we just use TextLine#getOffsetToLeftRightOf here.
    tl->set(mPaint, mText, lineStartOffset, lineEndOffset, getParagraphDirection(line), dirs,
            false, nullptr, getEllipsisStart(line), getEllipsisStart(line) + getEllipsisCount(line),
            isFallbackLineSpacingEnabled());
    HorizontalMeasurementProvider horizontal((Layout*)this,line, primary);

    int max;
    if (line == getLineCount() - 1) {
        max = lineEndOffset;
    } else {
        max = tl->getOffsetToLeftRightOf(lineEndOffset - lineStartOffset,
                !isRtlCharAt(lineEndOffset - 1)) + lineStartOffset;
    }
    int best = lineStartOffset;
    float bestdist = std::abs(horizontal.get(lineStartOffset) - horiz);

    for (int i = 0; i < dirs->mDirections.size(); i += 2) {
        int here = lineStartOffset + dirs->mDirections[i];
        int there = here + (dirs->mDirections[i+1] & RUN_LENGTH_MASK);
        bool isRtl = (dirs->mDirections[i+1] & RUN_RTL_FLAG) != 0;
        int swap = isRtl ? -1 : 1;

        if (there > max)
            there = max;
        int high = there - 1 + 1, low = here + 1 - 1, guess;

        while (high - low > 1) {
            guess = (high + low) / 2;
            int adguess = getOffsetAtStartOf(guess);

            if (horizontal.get(adguess) * swap >= horiz * swap) {
                high = guess;
            } else {
                low = guess;
            }
        }

        if (low < here + 1)
            low = here + 1;

        if (low < there) {
            int aft = tl->getOffsetToLeftRightOf(low - lineStartOffset, isRtl) + lineStartOffset;
            low = tl->getOffsetToLeftRightOf(aft - lineStartOffset, !isRtl) + lineStartOffset;
            if (low >= here && low < there) {
                float dist = std::abs(horizontal.get(low) - horiz);
                if (aft < there) {
                    float other = std::abs(horizontal.get(aft) - horiz);

                    if (other < dist) {
                        dist = other;
                        low = aft;
                    }
                }

                if (dist < bestdist) {
                    bestdist = dist;
                    best = low;
                }
            }
        }

        float dist = std::abs(horizontal.get(here) - horiz);

        if (dist < bestdist) {
            bestdist = dist;
            best = here;
        }
    }

    float dist = std::abs(horizontal.get(max) - horiz);

    if (dist <= bestdist) {
        best = max;
    }

    TextLine::recycle(tl);
    return best;
}

///////////////////////////////////////////////////////////////////////////////////

Layout::HorizontalMeasurementProvider::HorizontalMeasurementProvider(Layout* layout, int line, bool primary) {
    mLayout = layout;
    mLine = line;
    mPrimary = primary;
    init();
}

void Layout::HorizontalMeasurementProvider::init() {
    const Directions* dirs = mLayout->getLineDirections(mLine);
    if (dirs == &DIRS_ALL_LEFT_TO_RIGHT) {
        return;
    }

    mHorizontals = mLayout->getLineHorizontals(mLine, false, mPrimary);
    mLineStartOffset = mLayout->getLineStart(mLine);
}

float Layout::HorizontalMeasurementProvider::get(int offset) const{
    const int index = offset - mLineStartOffset;
    if (mHorizontals.empty() || index < 0 || index >= mHorizontals.size()) {
        return mLayout->getHorizontal(offset, mPrimary);
    } else {
        return mHorizontals[index];
    }
}

///////////////////////////////////////////////////////////////////////////////////

int Layout::getLineVisibleEnd(int line, int start, int end) const{
    CharSequence* text = mText;
    char16_t ch;
    if (line == getLineCount() - 1) {
        return end;
    }

    for (; end > start; end--) {
        ch = text->charAt(end - 1);
        if (ch == '\n') {
            return end - 1;
        }
        if (!TextLine::isLineEndSpace(ch)) {
            break;
        }
    }
    return end;
}

/* Superseded: these accessors live as inline definitions in layout.h:355-385.
int Layout::getLineBottom(int line) const{
    return getLineTop(line + 1);
}

int Layout::getLineBottomWithoutSpacing(int line) const{
    return getLineTop(line + 1) - getLineExtra(line);
}

int Layout::getLineBaseline(int line) const{
    // getLineTop(line+1) == getLineBottom(line)
    return getLineTop(line+1) - getLineDescent(line);
}

int Layout::getLineAscent(int line) const{
    // getLineTop(line+1) - getLineDescent(line) == getLineBaseLine(line)
    return getLineTop(line) - (getLineTop(line+1) - getLineDescent(line));
}

int Layout::getLineExtra(int line) const{
    return 0;
}

int Layout::getOffsetToLeftOf(int offset) const{
    return getOffsetToLeftRightOf(offset, true);
}

int Layout::getOffsetToRightOf(int offset) const{
    return getOffsetToLeftRightOf(offset, false);
}*/

int Layout::getOffsetToLeftRightOf(int caret, bool toLeft) const{
    int line = getLineForOffset(caret);
    int lineStart = getLineStart(line);
    int lineEnd = getLineEnd(line);
    int lineDir = getParagraphDirection(line);

    bool lineChanged = false;
    const bool advance = toLeft == (lineDir == DIR_RIGHT_TO_LEFT);
    // if walking off line, look at the line we're headed to
    if (advance) {
        if (caret == lineEnd) {
            if (line < getLineCount() - 1) {
                lineChanged = true;
                ++line;
            } else {
                return caret; // at very end, don't move
            }
        }
    } else {
        if (caret == lineStart) {
            if (line > 0) {
                lineChanged = true;
                --line;
            } else {
                return caret; // at very start, don't move
            }
        }
    }

    if (lineChanged) {
        lineStart = getLineStart(line);
        lineEnd = getLineEnd(line);
        int newDir = getParagraphDirection(line);
        if (newDir != lineDir) {
            // unusual case.  we want to walk onto the line, but it runs
            // in a different direction than this one, so we fake movement
            // in the opposite direction.
            toLeft = !toLeft;
            lineDir = newDir;
        }
    }
    const Directions* directions = getLineDirections(line);
    TextLine* tl = TextLine::obtain();
    // XXX: we don't care about tabs
    tl->set(mPaint, mText, lineStart, lineEnd, lineDir, directions, false, nullptr,
            getEllipsisStart(line), getEllipsisStart(line) + getEllipsisCount(line),
            isFallbackLineSpacingEnabled());
    caret = lineStart + tl->getOffsetToLeftRightOf(caret - lineStart, toLeft);
    TextLine::recycle(tl);
    return caret;
}

int Layout::getOffsetAtStartOf(int offset) const{
    // XXX this probably should skip local reorderings and
    // zero-width characters, look at callers
    if (offset == 0)
        return 0;
    CharSequence* text = mText;
    char16_t c = text->charAt(offset);

    if (c >= 0xDC00 && c <= 0xDFFF) {
        char16_t c1 = text->charAt(offset - 1);
        if (c1 >= 0xD800 && c1 <= 0xDBFF)
            offset -= 1;
    }
    if (mSpannedText) {
        Spanned* spanned = dynamic_cast<Spanned*>(text);
        if (spanned != nullptr) {
            auto spans = spanned->getSpans(offset, offset, ReplacementSpanFilter);
            for (int i = 0; i < spans.size(); i++) {
                int start = spanned->getSpanStart(spans[i]);
                int end = spanned->getSpanEnd(spans[i]);
                if (start < offset && end > offset)
                    offset = start;
            }
        }
    }
    return offset;
}

bool Layout::shouldClampCursor(int line) {
    // Only clamp cursor position in left-aligned displays.
    switch (getParagraphAlignment(line)) {
        case ALIGN_LEFT:
            return true;
        case ALIGN_NORMAL:
            return getParagraphDirection(line) > 0;
        default:
            return false;
    }

}

void Layout::getCursorPath(int point, Path& dest, CharSequence* editingBuffer) {
    dest.reset();

    const int line = getLineForOffset(point);
    int top = getLineTop(line);
    int bottom = getLineBottomWithoutSpacing(line);

    const bool clamped = shouldClampCursor(line);
    float h1 = getPrimaryHorizontal(point, clamped) - 0.5f;

    const int caps = TextKeyListener::getMetaState(*editingBuffer, TextKeyListener::META_SHIFT_ON) |
               TextKeyListener::getMetaState(*editingBuffer, TextKeyListener::META_SELECTING);
    const int fn = TextKeyListener::getMetaState(*editingBuffer, TextKeyListener::META_ALT_ON);
    int dist = 0;

    if (caps != 0 || fn != 0) {
        dist = (bottom - top) >> 2;

        if (fn != 0)
            top += dist;
        if (caps != 0)
            bottom -= dist;
    }

    if (h1 < 0.5f)
        h1 = 0.5f;

    dest.moveTo(h1, top);
    dest.lineTo(h1, bottom);

    if (caps == 2) {
        dest.moveTo(h1, bottom);
        dest.lineTo(h1 - dist, bottom + dist);
        dest.lineTo(h1, bottom);
        dest.lineTo(h1 + dist, bottom + dist);
    } else if (caps == 1) {
        dest.moveTo(h1, bottom);
        dest.lineTo(h1 - dist, bottom + dist);

        dest.moveTo(h1 - dist, bottom + dist - 0.5f);
        dest.lineTo(h1 + dist, bottom + dist - 0.5f);

        dest.moveTo(h1 + dist, bottom + dist);
        dest.lineTo(h1, bottom);
    }

    if (fn == 2) {
        dest.moveTo(h1, top);
        dest.lineTo(h1 - dist, top - dist);
        dest.lineTo(h1, top);
        dest.lineTo(h1 + dist, top - dist);
    } else if (fn == 1) {
        dest.moveTo(h1, top);
        dest.lineTo(h1 - dist, top - dist);

        dest.moveTo(h1 - dist, top - dist + 0.5f);
        dest.lineTo(h1 + dist, top - dist + 0.5f);

        dest.moveTo(h1 + dist, top - dist);
        dest.lineTo(h1, top);
    }
}

void Layout::addSelection(int line, int start, int end,
        int top, int bottom,const SelectionRectangleConsumer& consumer) {
    int linestart = getLineStart(line);
    int lineend = getLineEnd(line);
    const Directions* dirs = getLineDirections(line);

    if (lineend > linestart && mText->charAt(lineend - 1) == '\n') {
        lineend--;
    }

    for (int i = 0; i < dirs->mDirections.size(); i += 2) {
        int here = linestart + dirs->mDirections[i];
        int there = here + (dirs->mDirections[i + 1] & RUN_LENGTH_MASK);

        if (there > lineend) {
            there = lineend;
        }

        if (start <= there && end >= here) {
            int st = std::max(start, here);
            int en = std::min(end, there);

            if (st != en) {
                float h1 = getHorizontal(st, false, line, false /* not clamped */);
                float h2 = getHorizontal(en, true, line, false /* not clamped */);

                float left = std::min(h1, h2);
                float right = std::max(h1, h2);

                const int layout = ((dirs->mDirections[i + 1] & RUN_RTL_FLAG) != 0)
                                ? TEXT_SELECTION_LAYOUT_RIGHT_TO_LEFT
                                : TEXT_SELECTION_LAYOUT_LEFT_TO_RIGHT;

                consumer/*.accept*/(left, top, right, bottom, layout);
            }
        }
    }
}

void Layout::getSelectionPath(int start, int end, Path& dest) {
    dest.reset();
    SelectionRectangleConsumer ff=[&dest](float left, float top, float right, float bottom, int textSelectionLayout) {
        //dest.addRect(left, top, right, bottom, Path.Direction.CW);
        dest.addRect(left,top,right-left,bottom-top);
    };
    getSelection(start, end, ff);
}

void Layout::getSelection(int start, int end,const SelectionRectangleConsumer& consumer) {
    if (start == end) {
        return;
    }
    if (end < start) {
        int temp = end;
        end = start;
        start = temp;
    }
    const int startline = getLineForOffset(start);
    const int endline = getLineForOffset(end);

    int top = getLineTop(startline);
    int bottom = getLineBottomWithoutSpacing(endline);

    if (startline == endline) {
        addSelection(startline, start, end, top, bottom, consumer);
    } else {
        const float width = mWidth;
        addSelection(startline, start, getLineEnd(startline),
                top, getLineBottom(startline), consumer);

        if (getParagraphDirection(startline) == DIR_RIGHT_TO_LEFT) {
            consumer/*.accept*/(getLineLeft(startline), top, 0, getLineBottom(startline),
                    TEXT_SELECTION_LAYOUT_RIGHT_TO_LEFT);
        } else {
            consumer/*.accept*/(getLineRight(startline), top, width, getLineBottom(startline),
                    TEXT_SELECTION_LAYOUT_LEFT_TO_RIGHT);
        }

        for (int i = startline + 1; i < endline; i++) {
            top = getLineTop(i);
            bottom = getLineBottom(i);
            if (getParagraphDirection(i) == DIR_RIGHT_TO_LEFT) {
                consumer/*.accept*/(0, top, width, bottom, TEXT_SELECTION_LAYOUT_RIGHT_TO_LEFT);
            } else {
                consumer/*.accept*/(0, top, width, bottom, TEXT_SELECTION_LAYOUT_LEFT_TO_RIGHT);
            }
        }
        top = getLineTop(endline);
        bottom = getLineBottomWithoutSpacing(endline);
        addSelection(endline, getLineStart(endline), end, top, bottom, consumer);
        if (getParagraphDirection(endline) == DIR_RIGHT_TO_LEFT) {
            consumer/*.accept*/(width, top, getLineRight(endline), bottom,
                    TEXT_SELECTION_LAYOUT_RIGHT_TO_LEFT);
        } else {
            consumer/*.accept*/(0, top, getLineLeft(endline), bottom,
                    TEXT_SELECTION_LAYOUT_LEFT_TO_RIGHT);
        }
    }
}

Layout::Alignment Layout::getParagraphAlignment(int line) const {
    Alignment align = mAlignment;
    if (mSpannedText) {
        Spanned* sp = dynamic_cast<Spanned*>(mText);
        auto spans = getParagraphSpans(sp, getLineStart(line), getLineEnd(line),AlignmentSpanFilter);

        int spanLength = spans.size();
        if (spanLength > 0) {
            align = (Alignment)((AlignmentSpan*)spans[spanLength-1])->getAlignment();
        }
    }
    return align;
}

int Layout::getParagraphLeft(int line) const{
    const int left = 0;
    const int dir = getParagraphDirection(line);
    if (dir == DIR_RIGHT_TO_LEFT || !mSpannedText) {
        return left; // leading margin has no impact, or no styles
    }
    return getParagraphLeadingMargin(line);
}

int Layout::getParagraphRight(int line) const{
    const int right = mWidth;
    const int dir = getParagraphDirection(line);
    if (dir == DIR_LEFT_TO_RIGHT || !mSpannedText) {
        return right; // leading margin has no impact, or no styles
    }
    return right - getParagraphLeadingMargin(line);
}
int Layout::getParagraphLeadingMargin(int line) const{
    if (!mSpannedText) {
        return 0;
    }
    Spanned* spanned = dynamic_cast<Spanned*>(mText);

    int lineStart = getLineStart(line);
    int lineEnd = getLineEnd(line);
    int spanEnd = spanned->nextSpanTransition(lineStart, lineEnd, LeadingMarginSpanFilter);
    auto spans = getParagraphSpans(spanned, lineStart, spanEnd, LeadingMarginSpanFilter);
    if (spans.size() == 0) {
        return 0; // no leading margin span;
    }

    int margin = 0;

    bool useFirstLineMargin = lineStart == 0 || spanned->charAt(lineStart - 1) == '\n';
    for (int i = 0; i < spans.size(); i++) {
        if (dynamic_cast<const LeadingMarginSpan2*>(spans[i])) {
            int spStart = spanned->getSpanStart(spans[i]);
            int spanLine = getLineForOffset(spStart);
            int count = ((const LeadingMarginSpan2*) spans[i])->getLeadingMarginLineCount();
            // if there is more than one LeadingMarginSpan2, use the count that is greatest
            useFirstLineMargin |= line < spanLine + count;
        }
    }
    for (int i = 0; i < spans.size(); i++) {
        LeadingMarginSpan* span = (LeadingMarginSpan*)spans[i];
        margin += span->getLeadingMargin(useFirstLineMargin);
    }

    return margin;
}

float Layout::measurePara(const TextPaint* paint, CharSequence* text, int start, int end, const TextDirectionHeuristic* textDir, bool useBoundsForWidth) {
    MeasuredParagraph* mt = nullptr;
    TextLine* tl = TextLine::obtain();
    mt = MeasuredParagraph::buildForBidi(text, start, end, textDir, mt);
    auto& chars = mt->getChars();
    const int len = chars.size();
    const Directions* directions = mt->getDirections(0, len);
    const int dir = mt->getParagraphDir();
    bool hasTabs = false;
    TabStops* tabStops = nullptr;
    // leading margins should be taken into account when measuring a paragraph
    int margin = 0;
    Spanned* spanned = dynamic_cast<Spanned*>(text);
    if (spanned != nullptr) {
        auto spans = getParagraphSpans(spanned, start, end, LeadingMarginSpanFilter);
        for (auto lms : spans) {
            margin += ((LeadingMarginSpan*)lms)->getLeadingMargin(true);
        }
    }
    for (int i = 0; i < len; ++i) {
        if (chars[i] == '\t') {
            hasTabs = true;
            if (spanned != nullptr) {
                int spanEnd = spanned->nextSpanTransition(start, end, TabStopSpanFilter);
                auto spans = getParagraphSpans(spanned, start, spanEnd,TabStopSpanFilter);
                if (spans.size() > 0) {
                    tabStops = new TabStops(TAB_INCREMENT, spans);
                }
            }
            break;
        }
    }
    tl->set(paint, text, start, end, dir, directions, hasTabs, tabStops,
            0 /*ellipsisStart*/, 0 /*ellipsisEnd*/,
            false/* use fallback line spacing. unused*/);
    auto ret =margin + std::abs(tl->metrics(nullptr, nullptr, useBoundsForWidth, nullptr));
    TextLine::recycle(tl);
    delete tabStops;  // AOSP leaks this to GC; TextLine only borrows it
    mt->recycle();
    if( (directions!=&DIRS_ALL_LEFT_TO_RIGHT) && (directions!=&DIRS_ALL_RIGHT_TO_LEFT) ){
        delete directions;
    }
    return ret;
}

////////////////public static class TabStops////////////////////

TabStops::TabStops(float increment, const std::vector<const ParcelableSpan*>& spans) {
    reset(increment, spans);
}

void TabStops::reset(float increment, const std::vector<const ParcelableSpan*>& spans) {
    this->mIncrement = increment;
    int ns = 0;
    if (!spans.empty()) {
        auto& stops = this->mStops;
        for (auto o : spans) {
            if (dynamic_cast<const TabStopSpan*>(o)) {
                if (stops.empty()) {
                    stops.resize(10);
                } else if (ns == stops.size()) {
                    stops.resize(ns * 2);
                }
                stops[ns++] = ((const TabStopSpan*) o)->getTabStop();
            }
        }
        if (ns > 1) {
            std::sort(stops.begin(),stops.begin()+ns);//Arrays.sort(stops, 0, ns);
        }
    }
    this->mNumStops = ns;
}

float TabStops::nextTab(float h) const{
    int ns = this->mNumStops;
    if (ns > 0) {
        for (int i = 0; i < ns; ++i) {
            float stop = mStops[i];
            if (stop > h) {
                return stop;
            }
        }
    }
    return nextDefaultStop(h, mIncrement);
}

//////////////////////////////////////////////////////////////////////

float Layout::nextTab(CharSequence* text, int start, int end,
                                   float h,std::vector<const ParcelableSpan*>& tabs) {
    float nh = FLT_MAX;
    bool alltabs = false;
    Spanned* spanned = dynamic_cast<Spanned*>(text);
    if (spanned != nullptr) {
        if (tabs.empty()) {
            tabs = getParagraphSpans(spanned, start, end, TabStopSpanFilter);
            alltabs = true;
        }
        for (int i = 0; i < tabs.size(); i++) {
            if (!alltabs) {
                if (!(dynamic_cast<const TabStopSpan*>(tabs[i])))
                    continue;
            }
            int where = ((const TabStopSpan*) tabs[i])->getTabStop();
            if (where < nh && where > h)
                nh = where;
        }
        if (nh != FLT_MAX)
            return nh;
    }
    return ((int) ((h + TAB_INCREMENT) / TAB_INCREMENT)) * TAB_INCREMENT;
}

 bool Layout::isSpanned() const{
    return mSpannedText;
}

std::vector<const ParcelableSpan*> Layout::getParagraphSpans(Spanned* text, int start, int end, const SpanFilter& type) {
    if (start == end && start > 0) {
        return {};//ArrayUtils.emptyArray(type);
    }

    /* AOSP Layout.getParagraphSpans: SpannableStringBuilder text goes through
     * the @hide 4-arg getSpans(..., false) — no heap sort, spans come back in
     * span-start order (stable, insertion order among equal starts) with the
     * priority hoist. Layout.java:3464. (dynamic_cast: Spanned is a virtual
     * base, a C-style downcast would not compile.) */
    if (auto* ssb = dynamic_cast<SpannableStringBuilder*>(text)) {
        return ssb->getSpans(start, end, type, false);
    }
    return text->getSpans(start, end, type);
}

void Layout::ellipsize(int start, int end, int line, char16_t* dest, int destoff, TextUtils::TruncateAt method) {
    const int ellipsisCount = getEllipsisCount(line);
    if (ellipsisCount == 0) {
        return;
    }
    const int ellipsisStart = getEllipsisStart(line);
    const int lineStart = getLineStart(line);

    // getEllipsisString is char16_t-native now; the old byte-wise handling
    // (when it returned UTF-8) made "…" count as 3 units (so ellipsisCount 1-2
    // never used the real glyph) and indexed individual UTF-8 bytes (mojibake)
    // when it did.
    const std::u16string& ellipsisString = TextUtils::getEllipsisString(method);
    const int ellipsisStringLen = (int)ellipsisString.length();
    // Use the ellipsis string only if there are that at least as many characters to replace.
    const bool useEllipsisString = ellipsisCount >= ellipsisStringLen;
    const int min = std::max(0, start - ellipsisStart - lineStart);
    const int max = std::min(ellipsisCount, end - ellipsisStart - lineStart);

    for (int i = min; i < max; i++) {
        char16_t c;
        if (useEllipsisString && i < ellipsisStringLen) {
            c = ellipsisString[i];//.charAt(i);
        } else {
            c = TextUtils::ELLIPSIS_FILLER;
        }
        const int a = i + ellipsisStart + lineStart;
        dest[destoff + a - start] = c;
    }
}

//static class Ellipsizer implements CharSequence, GetChars
int Layout::Ellipsizer::charAt(int off) const {
    char16_t buf[8] ;//= TextUtils.obtain(1);
    getChars(off, off + 1, buf, 0);
    char16_t ret = buf[0];
    //TextUtils.recycle(buf);
    return ret;
}

void Layout::Ellipsizer::getChars(int start, int end, char16_t* dest, int destoff) const {
    const int line1 = mLayout->getLineForOffset(start);
    const int line2 = mLayout->getLineForOffset(end);
    TextUtils::getChars(mText, start, end, dest, destoff);
    for (int i = line1; i <= line2; i++) {
        mLayout->ellipsize(start, end, i, dest, destoff, mMethod);
    }
}

CharSequence* Layout::Ellipsizer::subSequence(int start, int end) const{
    std::vector<char16_t> s (end - start);
    getChars(start, end, s.data(), 0);
    // AOSP: return new String(s); the explicit length avoids the NUL-terminated
    // (const char16_t*) ctor, which dereferenced nullptr for an empty range.
    return new String(std::u16string(s.data(), s.size()));
}

String* Layout::Ellipsizer::toString() const{
    return new String(toUTF16());
}

std::string Layout::Ellipsizer::toUTF8() const{
    return TextUtils::utf16_utf8(toUTF16());
}

std::u16string Layout::Ellipsizer::toUTF16() const{
    const int len = (int) length();
    std::u16string s(len, u'\0');
    getChars(0, len, &s[0], 0);
    return s;
}

CharSequence* Layout::SpannedEllipsizer::subSequence(int start, int end) const{
    std::vector<char16_t> s(end - start);
    getChars(start, end, s.data(), 0);
    SpannableString* ss = new SpannableString(std::u16string(s.data(), end - start));
    TextUtils::copySpansFrom(mSpanned, start, end, make_span_filter<ParcelableSpan>(), ss, 0);
    return ss;
}

void Layout::fillHorizontalBoundsForLine(int line, float* horizontalBounds) {
    const int lineStart = getLineStart(line);
    const int lineEnd = getLineEnd(line);
    const int dir = getParagraphDirection(line);
    const Directions* directions = getLineDirections(line);
    const bool hasTab = getLineContainsTab(line);

    TabStops* tabStops = nullptr;
    if (hasTab && mSpannedText) {
        Spanned* sp = dynamic_cast<Spanned*>(mText);
        if (sp != nullptr) {
            auto spans = getParagraphSpans(sp, lineStart, lineEnd, make_span_filter<TabStopSpan>());
            if (!spans.empty()) {
                tabStops = new TabStops(TAB_INCREMENT, spans);  // XXX should reuse across lines
            }
        }
    }

    TextLine* tl = TextLine::obtain();
    tl->set(mPaint, mText, lineStart, lineEnd, dir, directions, hasTab, tabStops,
            getEllipsisStart(line), getEllipsisStart(line) + getEllipsisCount(line),
            isFallbackLineSpacingEnabled());
    tl->measureAllBounds(horizontalBounds, nullptr);
    TextLine::recycle(tl);
    delete tabStops;  // android leaks this per-line TabStops (GC); CDROID frees it.
}

void Layout::forEachCharacterBounds(int start, int end, int startLine, int endLine,
        const CharacterBoundsListener& listener) {
    std::vector<float> horizontalBounds;
    for (int line = startLine; line <= endLine; ++line) {
        const int lineStart = getLineStart(line);
        const int lineEnd = getLineEnd(line);
        const int lineLength = lineEnd - lineStart;
        if (static_cast<int>(horizontalBounds.size()) < 2 * lineLength) {
            horizontalBounds.assign(2 * lineLength, 0.f);
        }
        fillHorizontalBoundsForLine(line, horizontalBounds.data());

        const int lineLeft = getParagraphLeft(line);
        const int lineRight = getParagraphRight(line);
        const int lineStartPos = getLineStartPos(line, lineLeft, lineRight);

        const int lineTop = getLineTop(line);
        const int lineBottom = getLineBottom(line);

        const int startIndex = std::max(start, lineStart);
        const int endIndex = std::min(end, lineEnd);
        for (int index = startIndex; index < endIndex; ++index) {
            const int offset = index - lineStart;
            const float left = horizontalBounds[offset * 2] + lineStartPos;
            const float right = horizontalBounds[offset * 2 + 1] + lineStartPos;
            if (listener.onCharacterBounds) {
                listener.onCharacterBounds(index, line, left, lineTop, right, lineBottom);
            }
        }
    }
    if (listener.onEnd) {
        listener.onEnd();
    }
}

void Layout::fillCharacterBounds(int start, int end, float* bounds, int boundsStart) {
    if (start < 0 || end < start || end > static_cast<int>(mText->length())) {
        throw std::out_of_range("given range: " + std::to_string(start) + ", " + std::to_string(end)
                + " is out of the text range: 0, " + std::to_string(mText->length()));
    }
    if (bounds == nullptr) {
        throw std::invalid_argument("bounds can't be null.");
    }
    // (AOSP additionally checks bounds.length - boundsStart >= 4 * (end - start)
    // and throws IndexOutOfBoundsException; the port's raw-pointer signature
    // carries no length to check.)
    if (start == end) {
        return;
    }
    const int startLine = getLineForOffset(start);
    const int endLine = getLineForOffset(end - 1);
    forEachCharacterBounds(start, end, startLine, endLine,
            CharacterBoundsListener{
                    [bounds, start, boundsStart](int index, int /*lineNum*/, float left,
                            float lineTop, float right, float lineBottom) {
                        const int boundsIndex = boundsStart + 4 * (index - start);
                        bounds[boundsIndex] = left;
                        bounds[boundsIndex + 1] = lineTop;
                        bounds[boundsIndex + 2] = right;
                        bounds[boundsIndex + 3] = lineBottom;
                    },
                    {}});
}

namespace {
// android Layout.getStartOffsetForAreaWithinRun (static helper for getRangeForRect).
int getStartOffsetForAreaWithinRun(const RectF& area, int lineTop, int lineBottom,
        int lineStartOffset, int lineStartPos, const float* horizontalBounds,
        int runStartOffset, int runEndOffset, float runLeft, float runRight, bool isRtl,
        SegmentFinder& segmentFinder, const Layout::TextInclusionStrategy& inclusionStrategy) {
    if (runRight < area.left || runLeft > area.right()) return -1;  // run doesn't overlap area

    int firstCharOffset;
    if ((!isRtl && area.left <= runLeft) || (isRtl && area.right() >= runRight)) {
        firstCharOffset = runStartOffset;
    } else {
        int low = runStartOffset, high = runEndOffset;
        while (high - low > 1) {
            int guess = (high + low) / 2;
            float pos = lineStartPos + horizontalBounds[2 * guess];
            if ((!isRtl && pos > area.left) || (isRtl && pos < area.right())) high = guess;
            else low = guess;
        }
        firstCharOffset = isRtl ? high : low;
    }

    int segmentEndOffset = segmentFinder.nextEndBoundary(lineStartOffset + firstCharOffset);
    if (segmentEndOffset == SegmentFinder::DONE) return -1;
    int segmentStartOffset = segmentFinder.previousStartBoundary(segmentEndOffset);
    if (segmentStartOffset >= lineStartOffset + runEndOffset) return -1;
    segmentStartOffset = std::max(segmentStartOffset, lineStartOffset + runStartOffset);
    segmentEndOffset = std::min(segmentEndOffset, lineStartOffset + runEndOffset);

    RectF segmentBounds;
    segmentBounds.top = lineTop;
    segmentBounds.height = lineBottom - lineTop;
    while (true) {
        float segmentStart = lineStartPos + horizontalBounds[2 * (segmentStartOffset - lineStartOffset) + (isRtl ? 1 : 0)];
        if ((!isRtl && segmentStart > area.right()) || (isRtl && segmentStart < area.left)) return -1;
        float segmentEnd = lineStartPos + horizontalBounds[2 * (segmentEndOffset - lineStartOffset - 1) + (isRtl ? 0 : 1)];
        segmentBounds.left = isRtl ? segmentEnd : segmentStart;
        segmentBounds.width = (isRtl ? segmentStart : segmentEnd) - segmentBounds.left;
        if (inclusionStrategy(segmentBounds, area)) return segmentStartOffset;
        segmentStartOffset = segmentFinder.nextStartBoundary(segmentStartOffset);
        if (segmentStartOffset == SegmentFinder::DONE || segmentStartOffset >= lineStartOffset + runEndOffset) return -1;
        segmentEndOffset = segmentFinder.nextEndBoundary(segmentStartOffset);
        segmentEndOffset = std::min(segmentEndOffset, lineStartOffset + runEndOffset);
    }
}

// android Layout.getEndOffsetForAreaWithinRun (static helper for getRangeForRect).
int getEndOffsetForAreaWithinRun(const RectF& area, int lineTop, int lineBottom,
        int lineStartOffset, int lineStartPos, const float* horizontalBounds,
        int runStartOffset, int runEndOffset, float runLeft, float runRight, bool isRtl,
        SegmentFinder& segmentFinder, const Layout::TextInclusionStrategy& inclusionStrategy) {
    if (runRight < area.left || runLeft > area.right()) return -1;

    int lastCharOffset;
    if ((!isRtl && area.right() >= runRight) || (isRtl && area.left <= runLeft)) {
        lastCharOffset = runEndOffset - 1;
    } else {
        int low = runStartOffset, high = runEndOffset;
        while (high - low > 1) {
            int guess = (high + low) / 2;
            float pos = lineStartPos + horizontalBounds[2 * guess];
            if ((!isRtl && pos > area.right()) || (isRtl && pos < area.left)) high = guess;
            else low = guess;
        }
        lastCharOffset = isRtl ? high : low;
    }

    int segmentStartOffset = segmentFinder.previousStartBoundary(lineStartOffset + lastCharOffset + 1);
    if (segmentStartOffset == SegmentFinder::DONE) return -1;
    int segmentEndOffset = segmentFinder.nextEndBoundary(segmentStartOffset);
    if (segmentEndOffset <= lineStartOffset + runStartOffset) return -1;
    segmentStartOffset = std::max(segmentStartOffset, lineStartOffset + runStartOffset);
    segmentEndOffset = std::min(segmentEndOffset, lineStartOffset + runEndOffset);

    RectF segmentBounds;
    segmentBounds.top = lineTop;
    segmentBounds.height = lineBottom - lineTop;
    while (true) {
        float segmentEnd = lineStartPos + horizontalBounds[2 * (segmentEndOffset - lineStartOffset - 1) + (isRtl ? 0 : 1)];
        if ((!isRtl && segmentEnd < area.left) || (isRtl && segmentEnd > area.right())) return -1;
        float segmentStart = lineStartPos + horizontalBounds[2 * (segmentStartOffset - lineStartOffset) + (isRtl ? 1 : 0)];
        segmentBounds.left = isRtl ? segmentEnd : segmentStart;
        segmentBounds.width = (isRtl ? segmentStart : segmentEnd) - segmentBounds.left;
        if (inclusionStrategy(segmentBounds, area)) return segmentEndOffset;
        segmentEndOffset = segmentFinder.previousEndBoundary(segmentEndOffset);
        if (segmentEndOffset == SegmentFinder::DONE || segmentEndOffset <= lineStartOffset + runStartOffset) return -1;
        segmentStartOffset = segmentFinder.previousStartBoundary(segmentEndOffset);
        segmentStartOffset = std::max(segmentStartOffset, lineStartOffset + runStartOffset);
    }
}
}  // namespace

int Layout::getStartOrEndOffsetForAreaWithinLine(int line, const RectF& area,
        SegmentFinder& segmentFinder, const TextInclusionStrategy& inclusionStrategy, bool getStart) {
    const int lineTop = getLineTop(line);
    const int lineBottom = getLineBottom(line, /*includeLineSpacing=*/false);
    const int lineStartOffset = getLineStart(line);
    const int lineEndOffset = getLineEnd(line);
    if (lineStartOffset == lineEndOffset) return -1;

    std::vector<float> horizontalBounds(2 * (lineEndOffset - lineStartOffset));
    fillHorizontalBoundsForLine(line, horizontalBounds.data());
    const int lineStartPos = getLineStartPos(line, getParagraphLeft(line), getParagraphRight(line));

    const Directions* directions = getLineDirections(line);
    int runIndex = getStart ? 0 : directions->getRunCount() - 1;
    while ((getStart && runIndex < directions->getRunCount()) || (!getStart && runIndex >= 0)) {
        const int runStartOffset = directions->getRunStart(runIndex);
        const int runEndOffset = std::min(runStartOffset + directions->getRunLength(runIndex),
                lineEndOffset - lineStartOffset);
        const bool isRtl = directions->isRunRtl(runIndex);
        const float runLeft = lineStartPos + (isRtl ? horizontalBounds[2 * (runEndOffset - 1)]
                                                    : horizontalBounds[2 * runStartOffset]);
        const float runRight = lineStartPos + (isRtl ? horizontalBounds[2 * runStartOffset + 1]
                                                     : horizontalBounds[2 * (runEndOffset - 1) + 1]);
        const int result = getStart
                ? getStartOffsetForAreaWithinRun(area, lineTop, lineBottom, lineStartOffset,
                        lineStartPos, horizontalBounds.data(), runStartOffset, runEndOffset,
                        runLeft, runRight, isRtl, segmentFinder, inclusionStrategy)
                : getEndOffsetForAreaWithinRun(area, lineTop, lineBottom, lineStartOffset,
                        lineStartPos, horizontalBounds.data(), runStartOffset, runEndOffset,
                        runLeft, runRight, isRtl, segmentFinder, inclusionStrategy);
        if (result >= 0) return result;
        runIndex += getStart ? 1 : -1;
    }
    return -1;
}

std::pair<int,int> Layout::getRangeForRect(const RectF& area, SegmentFinder& segmentFinder,
        const TextInclusionStrategy& inclusionStrategy) {
    int startLine = getLineForVertical((int)area.top);
    if (area.top > getLineBottom(startLine, /*includeLineSpacing=*/false)) {
        startLine++;
        if (startLine >= getLineCount()) return {-1, -1};  // area below last line
    }
    int endLine = getLineForVertical((int)area.bottom());
    if (endLine == 0 && area.bottom() < getLineTop(0)) return {-1, -1};  // area above first line
    if (endLine < startLine) return {-1, -1};  // area between lines

    int start = getStartOrEndOffsetForAreaWithinLine(startLine, area, segmentFinder, inclusionStrategy, /*getStart=*/true);
    while (start == -1 && startLine < endLine) {
        startLine++;
        start = getStartOrEndOffsetForAreaWithinLine(startLine, area, segmentFinder, inclusionStrategy, /*getStart=*/true);
    }
    if (start == -1) return {-1, -1};

    int end = getStartOrEndOffsetForAreaWithinLine(endLine, area, segmentFinder, inclusionStrategy, /*getStart=*/false);
    while (end == -1 && startLine < endLine) {
        endLine--;
        end = getStartOrEndOffsetForAreaWithinLine(endLine, area, segmentFinder, inclusionStrategy, /*getStart=*/false);
    }
    if (end == -1) return {-1, -1};

    // Extend to whole segments (handles segments spanning lines/runs).
    start = segmentFinder.previousStartBoundary(start + 1);
    end = segmentFinder.nextEndBoundary(end - 1);
    return {start, end};
}

Layout* Layout::Builder::build() {
    // AOSP isBoring(): BoringLayout only supports the ENTIRE text — a builder
    // over a sub-range must fall through to StaticLayout (and BoringLayout's
    // ctor has no start/end, so it would lay out the whole text instead).
    BoringLayout::Metrics* metrics = (mStart == 0 && mEnd == mText->length())
            ? BoringLayout::isBoring(mText, mPaint, mTextDir,
                    mFallbackLineSpacing, mMinimumFontMetrics, nullptr)
            : nullptr;
    const bool boring = metrics != nullptr
            && (metrics->width <= mWidth || mEllipsize != TextUtils::TruncateAt::NONE);
    if (boring) {
        BoringLayout* bl = new BoringLayout(mText, mPaint, mWidth, mAlignment, mTextDir,
                mSpacingMult, mSpacingAdd, mIncludePad, mFallbackLineSpacing, mEllipsizedWidth,
                mEllipsize, mMaxLines, mBreakStrategy, mHyphenationFrequency, mLeftIndents,
                mRightIndents, mJustificationMode, mLineBreakConfig, *metrics,
                mUseBoundsForWidth, mShiftDrawingOffsetForStartOverhang, mMinimumFontMetrics);
        delete metrics;  // BoringLayout ctor copies the metrics by value
        return bl;
    }
    delete metrics;  // not boring (null, or width overflow without ellipsize)
    return StaticLayout::Builder::obtain(mText, mStart, mEnd, mPaint, mWidth)
            ->setAlignment(mAlignment)
            .setLineSpacing(mSpacingAdd, mSpacingMult)
            .setTextDirection(mTextDir)
            .setIncludePad(mIncludePad)
            .setUseLineSpacingFromFallbacks(mFallbackLineSpacing)
            .setEllipsizedWidth(mEllipsizedWidth)
            .setEllipsize(mEllipsize)
            .setMaxLines(mMaxLines)
            .setBreakStrategy(mBreakStrategy)
            .setHyphenationFrequency(mHyphenationFrequency)
            .setIndents(mLeftIndents, mRightIndents)
            .setJustificationMode(mJustificationMode)
            .setLineBreakConfig(mLineBreakConfig)
            .setUseBoundsForWidth(mUseBoundsForWidth)
            .setShiftDrawingOffsetForStartOverhang(mShiftDrawingOffsetForStartOverhang)
            .build();
}

}/*endof namespace*/
