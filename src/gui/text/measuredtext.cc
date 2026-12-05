#include <text/measuredtext.h>
#include <porting/cdlog.h>
#include <core/typeface.h>
#include <minikin/MeasuredText.h>
namespace cdroid{
// Use builder instead.
MeasuredText::MeasuredText(void* ptr, std::shared_ptr<const std::vector<char16_t>> chars,
        bool computeHyphenation, bool computeLayout, bool computeBounds, int top, int bottom)
    : mChars(std::move(chars)) {
    mNativePtr = ptr;
    mComputeHyphenation = computeHyphenation;
    mComputeLayout = computeLayout;
    mComputeBounds = computeBounds;
    mTop = top;
    mBottom = bottom;
}

MeasuredText::~MeasuredText(){
    delete (minikin::MeasuredText*)mNativePtr;
}

void MeasuredText::rangeCheck(int start, int end) const{
    if (start < 0 || start > end || end > mChars->size()) {
        throwRangeError(start, end);
    }
}

void MeasuredText::throwRangeError(int start, int end) const{
    //throw new IllegalArgumentException(String.format(Locale.US,
    //    "start(%d) end(%d) length(%d) out of bounds", start, end, mChars.length));
}

void MeasuredText::offsetCheck(int offset) const{
    if (offset < 0 || offset >= mChars->size()) {
        throwOffsetError(offset);
    }
}

void MeasuredText::throwOffsetError(int offset) const{
    //throw new IllegalArgumentException(String.format(Locale.US,
    //"offset (%d) length(%d) out of bounds", offset, mChars.length));
}

float MeasuredText::getWidth(int start, int end) const{
    rangeCheck(start, end);
    // nGetWidth sums the per-character advances over [start, end) — the
    // old loop summed the whole vector, ignoring the range.
    auto& ws=((minikin::MeasuredText*)mNativePtr)->widths;
    float width =0;
    for(int i=start;i<end;i++)width+=ws[i];
    return width;
}

int MeasuredText::getMemoryUsage() const{
    //nGetMemoryUsage(mNativePtr);
    return ((minikin::MeasuredText*)mNativePtr)->getMemoryUsage();
}

void MeasuredText::getBounds(int start, int end, Rect& rect) const{
    rangeCheck(start, end);
    //Preconditions.checkNotNull(rect);
    //nGetBounds(mNativePtr, mChars, start, end, rect);
    minikin::MinikinRect rc;
    const minikin::U16StringPiece usp((const uint16_t*)mChars->data(),mChars->size());
    const minikin::Range range((uint32_t)start,(uint32_t)end);
    ((minikin::MeasuredText*)mNativePtr)->getBounds(usp, range);
}

void MeasuredText::getFontMetricsInt(int start, int end, Paint::FontMetricsInt& outMetrics) const{
    rangeCheck(start, end);
    //Objects.requireNonNull(outMetrics);

    //long packed = nGetExtent(mNativePtr, mChars, start, end);
    const minikin::U16StringPiece usp((const uint16_t*)mChars->data(),mChars->size());
    const minikin::Range range((uint32_t)start,(uint32_t)end);
    const minikin::LayoutPieces lp;
    const auto ext=((minikin::MeasuredText*)mNativePtr)->getExtent(usp, range);
    // Floor ascent / ceil descent - the same conservative box
    // Paint::getFontMetricsInt applies (android_graphics_Paint). The two
    // conversion sites MUST round identically or the per-line layout
    // heights and lineHeight drift apart by 1px (CTS AccessMaxLines).
    outMetrics.ascent = (int)std::floor(ext.ascent);
    outMetrics.descent = (int)std::ceil(ext.descent);
    outMetrics.top = std::min(outMetrics.ascent, mTop);
    outMetrics.bottom = std::max(outMetrics.descent, mBottom);
}

float MeasuredText::getCharWidthAt(int offset) const{
    offsetCheck(offset);
    //nGetCharWidthAt(mNativePtr, offset);
    return ((minikin::MeasuredText*)mNativePtr)->widths[offset];
}

////////////////////////////////////////////////////////////////////////////////////////////
//public static final class Builder {
MeasuredText::Builder::Builder(const std::shared_ptr<const std::vector<char16_t>>& text) {
    //Preconditions.checkNotNull(text);
    mText = text;   // shares the paragraph buffer; no copy
    mNativePtr = new minikin::MeasuredTextBuilder();
}

MeasuredText::Builder::~Builder(){
    delete (minikin::MeasuredTextBuilder*)mNativePtr;
}

MeasuredText::Builder::Builder(const MeasuredText* text) {
    //Preconditions.checkNotNull(text);
    mText = text->mChars;
    mNativePtr = new minikin::MeasuredTextBuilder();
    if (!text->mComputeLayout) {
        //LOGE("The input MeasuredText must not be created with setComputeLayout(false).");
    }
    mComputeHyphenation = text->mComputeHyphenation;
    mComputeLayout = text->mComputeLayout;
    mHintMt = text;
}

MeasuredText::Builder& MeasuredText::Builder::appendStyleRun(Paint& paint, const LineBreakConfig* lineBreakConfig, int length, bool isRtl) {
    //Preconditions.checkNotNull(paint);
    //Preconditions.checkArgument(length > 0, "length can not be negative");
    const int end = mCurrentOffset + length;
    //Preconditions.checkArgument(end <= mText.length, "Style exceeds the text length");
    const int lbStyle = LineBreakConfig::getResolvedLineBreakStyle(lineBreakConfig);
    const int lbWordStyle = LineBreakConfig::getResolvedLineBreakWordStyle(lineBreakConfig);
    const bool hyphenation = LineBreakConfig::getResolvedHyphenation(lineBreakConfig)
            == LineBreakConfig::HYPHENATION_ENABLED;

    minikin::MinikinPaint minikinPaint = *paint.getMinikinPaint();
    minikin::MeasuredTextBuilder*builder=(minikin::MeasuredTextBuilder*)mNativePtr;
    //addStyleRun(int32_t start, int32_t end, MinikinPaint&& paint, int lineBreakStyle, int lineBreakWordStyle, bool isRtl)
    builder->addStyleRun(mCurrentOffset, mCurrentOffset+length, std::move(minikinPaint),lbStyle, lbWordStyle,isRtl);
    mCurrentOffset = end;
    paint.getFontMetricsInt(&mCachedMetrics);
    mTop = std::min(mTop, mCachedMetrics.top);
    mBottom = std::max(mBottom, mCachedMetrics.bottom);
    return *this;
}

MeasuredText::Builder& MeasuredText::Builder::appendReplacementRun(Paint& paint,int length, float width) {
    //Preconditions.checkArgument(length > 0, "length can not be negative");
    const int end = mCurrentOffset + length;
    //Preconditions.checkArgument(end <= mText.length, "Replacement exceeds the text length");
    //nAddReplacementRun(mNativePtr, paint, mCurrentOffset, end, width);
    //addReplacementRun(int32_t start, int32_t end, float width, uint32_t localeListId
    //AOSP MeasuredText JNI passes the paint's locale list id (not 0) so the
    //replacement run's hyphenation/shaping context matches the surrounding text.
    ((minikin::MeasuredTextBuilder*)mNativePtr)->addReplacementRun(mCurrentOffset,end,width,
            paint.getMinikinPaint()->localeListId);
    mCurrentOffset = end;
    LOGD("");
    return *this;
}

/*MeasuredText::Builder& MeasuredText::Builder::setComputeHyphenation(bool computeHyphenation) {
    setComputeHyphenation(computeHyphenation ? HYPHENATION_MODE_NORMAL : HYPHENATION_MODE_NONE);
    return *this;
}*/

MeasuredText::Builder& MeasuredText::Builder::setComputeHyphenation(int mode) {
    switch (mode) {
        case HYPHENATION_MODE_NONE:
            mComputeHyphenation = false;
            mFastHyphenation = false;
            break;
        case HYPHENATION_MODE_NORMAL:
            mComputeHyphenation = true;
            mFastHyphenation = false;
            break;
        case HYPHENATION_MODE_FAST:
            mComputeHyphenation = true;
            mFastHyphenation = true;
            break;
        default:
            //LOGE("Unknown hyphenation mode:%d" ,mode);
            mComputeHyphenation = false;
            mFastHyphenation = false;
            break;
    }
    return *this;
}

/*MeasuredText::Builder& MeasuredText::Builder::setComputeLayout(bool computeLayout) {
    mComputeLayout = computeLayout;
    return *this;
}

MeasuredText::Builder& MeasuredText::Builder::setComputeBounds(bool computeBounds) {
    mComputeBounds = computeBounds;
    return *this;
}*/

MeasuredText* MeasuredText::Builder::build() {
    //ensureNativePtrNoReuse();
    if (mCurrentOffset != (int)mText->size()) {
        //LOGE("Style info has not been provided for all text.");
    }
    if (mHintMt != nullptr && mHintMt->mComputeHyphenation != mComputeHyphenation) {
        //LOGE("The hyphenation configuration is different from given hint MeasuredText");
    }
    minikin::MeasuredText* hintPtr = (mHintMt == nullptr) ? nullptr : (minikin::MeasuredText*)mHintMt->getNativePtr();
    //long ptr = nBuildMeasuredText(mNativePtr, hintPtr, mText, mComputeHyphenation, mComputeLayout, mComputeBounds, mFastHyphenation);
    const minikin::U16StringPiece textBuffer((const uint16_t*)mText->data(), mText->size());
    // Pass the ownership to Java.
    auto ptr= ((minikin::MeasuredTextBuilder*)mNativePtr)
        ->build(textBuffer, mComputeHyphenation, mComputeLayout,false/*ignoreHyphenKerning*/, hintPtr).release();
    // AOSP: a paragraph-terminating newline carries no advance (consumed by
    // the line breaker); some fallback fonts report one - zero it here so
    // getWidth over a range containing a newline matches AOSP. (Reads the
    // shared buffer only — the write goes to minikin's widths.)
    auto* mt = (minikin::MeasuredText*)ptr;
    for (size_t i = 0; i < mText->size(); ++i) {
        if ((*mText)[i] == u'\n') mt->widths[i] = 0.f;
    }
    return new MeasuredText(ptr, std::move(mText), mComputeHyphenation, mComputeLayout, mComputeBounds, mTop, mBottom);
}

}
