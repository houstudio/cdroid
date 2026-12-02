#include <memory>
#include <iostream>
#include <stdexcept>
#include <text/paint.h>
#include <text/textutils.h>
#include <text/spannablestring.h>
#include <text/char16scratch.h>
#include <minikin/GraphemeBreak.h>
#include <minikin/LocaleList.h>
#include <minikin/Measurement.h>
#include <minikin/MeasuredText.h>
#include <minikin/MinikinFont.h>
#include <minikin/Layout.h>
#include <minikin/MinikinRect.h>
#include <cmath>
#include <core/typeface.h>
#include <core/canvas.h>
#include <core/path.h>
#include <core/pathmeasure.h>
#include <porting/cdlog.h>
#include <hb.h>
#include <hb-ft.h>
#include <cairo-ft.h>
#include <ft2build.h>
#include <freetype/freetype.h>

namespace cdroid{

//////////////////////////////////////////////////////////////////////////////////////////////////////////

Paint::Paint(){
    // AOSP Paint.DEFAULT: the initial color is BLACK — an uninitialized
    // mColor reads as fully transparent ARGB(0), which made every TextView
    // without an explicit textColor draw invisible text (dropdown/dialog
    // list items, spinner labels).
    mColor = 0xFF000000;
    mTypeface = Typeface::DEFAULT;
    mStartHyphenEdit=0;
    mEndHyphenEdit=0;
    mWordSpace=0;
    mAntialias=false;
    // android-36 Paint() -> this(ANTI_ALIAS_FLAG) -> setFlags(ANTI_ALIAS |
    // HIDDEN_DEFAULT_PAINT_FLAGS) (Paint.java:683-685, :703, :359-360).
    mFlags = ANTI_ALIAS_FLAG | HIDDEN_DEFAULT_PAINT_FLAGS;
    mLetterSpacing=0;
    mTextScaleX=1.f;
    mTextSize=12;
    mAlpha=0xff;
    mStrokeWidth=1.f;
    mTextAlign=Align::LEFT;
    mFakeBoldText=false;
    mStrikeThruText=false;
    mUnderlineText=false;
    mUnderlinePosition=0;
    mUnderlineThickness=0;
    mStrikeThruPosition=0;
    mStrikeThruThickness=0;
    // MinikinPaint is lazy now (mp()); the process-default locale seeding
    // moved into ensureMinikinPaint so the ctor contract is unchanged.
}

minikin::MinikinPaint& Paint::mp() const {
    const_cast<Paint*>(this)->ensureMinikinPaint();
    return *mMinikinPaint;   // reviewer-fix: 'return mp();' recursed forever (stack exhaustion, segfault on first layout)
}

void Paint::ensureMinikinPaint() {
    if (mMinikinPaint) return;
    mMinikinPaint = std::make_shared<minikin::MinikinPaint>(effectiveTypeface()->getFontCollection());
    mMinikinPaint->size = 12;
    mMinikinPaint->scaleX = 1.0;
    mMinikinPaint->skewX = 0;
    // AOSP Paint(int) ctor (Paint.java:709): every paint is born with the
    // process default locale — this is how an untagged TextView ends up with
    // config-locale font selection. (Inlined from syncTextLocalesWithMinikin —
    // that helper early-returns on the null lazy block.) Reviewer-fix: the
    // seeding only works if the list is non-empty — a fresh Paint's
    // LocaleList() is EMPTY, so seed the process default here (the old ctor
    // did this via setTextLocales; locale-driven font selection would
    // otherwise regress for untagged paints).
    if (mTextLocales.isEmpty()) {
        mTextLocales = LocaleList::getAdjustedDefault();
    }
    if (!mTextLocales.isEmpty()) {
        std::string tags;
        for (int i = 0; i < mTextLocales.size(); i++) {
            const std::string tag = LocaleList::minikinLanguageTag(mTextLocales.get(i));
            if (tag.empty()) continue;
            if (!tags.empty()) tags += ',';
            tags += tag;
        }
        mMinikinPaint->localeListId = minikin::registerLocaleList(tags);
    }
}

// android-36 Paint.java:698-704 — flags arrive as if via setFlags, with the
// hidden defaults OR'd in.
Paint::Paint(int flags):Paint(){
    setFlags(flags | HIDDEN_DEFAULT_PAINT_FLAGS);
}

Paint::Paint(const Paint&other){
    set(other);
}

Paint::~Paint(){
}

// AOSP Paint.setTypeface only swaps the field (minikin reads paint->typeface
// per call); cdroid's MinikinPaint caches the resolved FontCollection, so the
// collection must follow the typeface here or every later measurement keeps
// drawing with the previous face. null "clears" — the cached collection falls
// back to the default typeface's, never the stale previous face's.
void Paint::setTypeface(sp<Typeface>face){
    mTypeface=face;
    Typeface* effective = effectiveTypeface();
    if(effective!=nullptr && mMinikinPaint!=nullptr){
        mMinikinPaint->font = effective->getFontCollection();
    }
}

// AOSP Paint.setTypeface(null): "Pass null to clear any previous typeface" —
// the field stays null and metrics/draw use the default font (Paint.java:1586).
Typeface* Paint::effectiveTypeface() const {
    return mTypeface.get() != nullptr ? mTypeface.get() : Typeface::getDefault();
}

bool Paint::setFontVariationSettings(const std::string& fontVariationSettings) {
    /* AOSP Paint.java:2153-2187 (the String flavor, verbatim): early-true on
     * unchanged; empty/null clears the settings and re-derives the face with
     * NO axes; otherwise parse (throws on malformed), keep only the axes the
     * CURRENT typeface declares, return false without touching anything when
     * none survive, and store the string verbatim + re-derive with the
     * survivors. The null typeface is DEFAULT (AOSP's own comment). */
    const std::string& settings = fontVariationSettings;  // "" == null here
    if (settings == mFontVariationSettings) {
        return true;
    }
    if (settings.empty()) {
        mFontVariationSettings.clear();
        setTypeface(Typeface::createFromTypefaceWithVariation(
                mTypeface.get(), std::vector<FontVariationAxis>()));
        return true;
    }
    Typeface* targetTypeface = effectiveTypeface();
    std::vector<FontVariationAxis> axes = FontVariationAxis::fromFontVariationSettings(settings);
    std::vector<FontVariationAxis> filteredAxes;
    for (const FontVariationAxis& axis : axes) {
        if (targetTypeface->isSupportedAxes(axis.getOpenTypeTagValue())) {
            filteredAxes.push_back(axis);
        }
    }
    if (filteredAxes.empty()) {
        return false;
    }
    mFontVariationSettings = settings;
    setTypeface(Typeface::createFromTypefaceWithVariation(targetTypeface, filteredAxes));
    return true;
}

void Paint::set(const Paint&o){
    mTypeface=o.mTypeface;
    mColor = o.mColor;
    mShader = o.mShader;
    mFlags = o.mFlags;
    mAlpha = o.mAlpha;
    mTextSize=o.mTextSize;
    mTextAlign= o.mTextAlign;
    mTextSkewX=o.mTextSkewX;
    mTextScaleX=o.mTextScaleX;
    mAntialias = o.mAntialias;
    mStartHyphenEdit = o.mStartHyphenEdit;
    mEndHyphenEdit = o.mEndHyphenEdit;
    mWordSpace = o.mWordSpace;
    mLetterSpacing = o.mLetterSpacing;
    mFontFeatureSettings = o.mFontFeatureSettings;
    // AOSP setClassVariablesFrom (Paint.java:796) assigns unconditionally; we skip
    // the vector copy only when the lists are provably identical. LocaleList::
    // operator== is NOT sufficient — Locale::operator== follows the Java equals
    // contract and ignores script, so [zh-CN] would equal [zh-Hant-CN] and the
    // script/tag surface would go stale. The construction-time tag string is the
    // exact public surface (toLanguageTags returns it by const&, no alloc).
    if (mTextLocales.toLanguageTags() != o.mTextLocales.toLanguageTags())
        mTextLocales = o.mTextLocales;
    mElegantTextHeight = o.mElegantTextHeight;   // AOSP nSet copies every field
    // Clone (not share) the MinikinPaint, matching android Paint's nSet deep-copy. Without this,
    // per-line mutations on a work paint (e.g. justify's setWordSpacing/setLetterSpacing) would
    // leak into the source paint's shared MinikinPaint and contaminate later lines.
    // When we are the sole owner of the destination block, assigning in place IS the deep copy
    // (nobody else can observe the old contents) and saves the alloc/free pair — the shape of
    // AOSP's nSet, which memcpys into the existing native struct.
    if (o.mMinikinPaint == nullptr) {
        // Source never materialized a text block (color/stroke-only paint):
        // equality means we drop ours too — the scalar fields copied above
        // re-seed a fresh block identically if we later measure text.
        mMinikinPaint.reset();
    } else if (mMinikinPaint && mMinikinPaint.use_count() == 1) {
        *mMinikinPaint = *o.mMinikinPaint;
    } else {
        mMinikinPaint = std::make_shared<minikin::MinikinPaint>(*o.mMinikinPaint);
    }
    mFakeBoldText = o.mFakeBoldText;
    mStrikeThruText = o.mStrikeThruText;
    mUnderlineText = o.mUnderlineText;
    mStyle = o.mStyle;
    mStrokeWidth = o.mStrokeWidth;
    mUnderlinePosition = o.mUnderlinePosition;
    mUnderlineThickness = o.mUnderlineThickness;
    mStrikeThruPosition = o.mStrikeThruPosition;
    mStrikeThruThickness = o.mStrikeThruThickness;
}

void Paint::setTextSize(float v){
    mTextSize = v;
    ensureMinikinPaint();
    mMinikinPaint->size = v;
}

void Paint::setTextScaleX(float v){
    mTextScaleX =v;
    ensureMinikinPaint();
    mMinikinPaint->scaleX = v;
}

void Paint::setLetterSpacing(float v){
    mLetterSpacing = v;
    ensureMinikinPaint();
    mMinikinPaint->letterSpacing = v;   // Android: Paint.letterSpacing → MinikinPaint
}

void Paint::setWordSpacing(float v){
    mWordSpace = v;
    ensureMinikinPaint();
    mMinikinPaint->wordSpacing = v;   // Android: Paint.wordSpacing → MinikinPaint (Measurement adds it per word space)
}

void Paint::setFontFeatureSettings(const std::string& settings){
    // Android Paint.setFontFeatureSettings: no-op if unchanged (keeps minikin layout cache valid).
    if (settings == mFontFeatureSettings) return;
    mFontFeatureSettings = settings;
    ensureMinikinPaint();
    mMinikinPaint->fontFeatureSettings = settings;   // Android: Paint.fontFeatureSettings → MinikinPaint (FontFeatureUtils parses it)
}

// AOSP Paint.getTextLocale (Paint.java:1780): the primary locale.
Locale Paint::getTextLocale() const {
    return mTextLocales.get(0);
}

// AOSP Paint.getTextLocales (Paint.java:1790).
const LocaleList& Paint::getTextLocales() const {
    return mTextLocales;
}

// AOSP Paint.setTextLocale (Paint.java:1802): no-op when already the single
// locale, so the minikin layout cache (keyed on localeListId) stays valid.
void Paint::setTextLocale(const Locale& locale) {
    if (mTextLocales.size() == 1 && locale == mTextLocales.get(0)) return;
    mTextLocales = LocaleList(locale, nullptr);
    syncTextLocalesWithMinikin();
}

// AOSP Paint.setTextLocales (Paint.java:1840).
void Paint::setTextLocales(const LocaleList& locales) {
    if (locales.isEmpty()) throw std::invalid_argument("locales cannot be null or empty");
    if (locales == mTextLocales) return;
    mTextLocales = locales;
    syncTextLocalesWithMinikin();
}

// AOSP Paint.syncTextLocalesWithMinikin (Paint.java:1849) + the hwui JNI
// (registerLocaleList → setMinikinLocaleListId). The Java-side tags→id memo
// cache is unnecessary: minikin's LocaleListCache already memoizes by string.
// Tags are built through LocaleList::minikinLanguageTag (explicit script,
// canonical casing) because the vendored myicu uloc_* layer normalizes
// nothing — a raw "zh-cn" would silently register as region-less "zh".
void Paint::syncTextLocalesWithMinikin() {
    std::string tags;
    for (int i = 0; i < mTextLocales.size(); i++) {
        const std::string tag = LocaleList::minikinLanguageTag(mTextLocales.get(i));
        if (tag.empty()) continue;
        if (!tags.empty()) tags += ',';
        tags += tag;
    }
    if (mMinikinPaint == nullptr) return;   // lazy block: ensureMinikinPaint seeds the locale itself
    mMinikinPaint->localeListId = minikin::registerLocaleList(tags);
}

void Paint::setTextSkewX(float v){
    mTextSkewX = v;
    ensureMinikinPaint();
    mMinikinPaint->skewX = v;
}

float Paint::ascent()const{
    minikin::MinikinExtent extent;
    minikin::FontFakery  ffk;
    auto minikinFont = effectiveTypeface()->getMinikinFont();
    minikinFont->GetFontExtent(&extent,mp(),ffk);
    return extent.ascent;
}

float Paint::descent()const{
    minikin::MinikinExtent extent;
    minikin::FontFakery  ffk;
    auto minikinFont = effectiveTypeface()->getMinikinFont();
    minikinFont->GetFontExtent(&extent,mp(),ffk);
    return extent.descent;
}

bool Paint::hasEqualAttributes(const Paint&other)const{
    return true;
}

float Paint::measureText(const std::string& text)const{
    std::u16string u16=TextUtils::utf8_utf16(text);
    return measureText(u16.c_str(),0,u16.size());
}

float Paint::measureText(const std::string& text, int start, int end)const{
    std::u16string u16=TextUtils::utf8_utf16(text.substr(start,end-start));
    return measureText(u16.c_str(),0,u16.size());
}

float Paint::measureText(const CharSequence* text, int start, int end)const{
    // Zero-copy for storage-backed sequences (String/Spannable*/CharWrapper);
    // scratch fallback only for computed CharSequences.
    if (const char16_t* data = text->u16data())
        return measureText(data, start, end - start);
    ScopedChar16Buffer buf(end-start);
    TextUtils::getChars(text, start, end, buf.data(), 0);
    return measureText(buf.data(),0,end-start);
}

float Paint::measureText(const char16_t* text, int index, int count)const{
    const minikin::U16StringPiece textBuf((const uint16_t*)(text+index), count);
    const minikin::Range range(0, count);
    const minikin::StartHyphenEdit startHyphen = static_cast<minikin::StartHyphenEdit>(getStartHyphenEdit());
    const minikin::EndHyphenEdit endHyphen = static_cast<minikin::EndHyphenEdit>(getEndHyphenEdit());
    auto bidiFlags = false/*isRtl*/ ? minikin::Bidi::FORCE_RTL : minikin::Bidi::FORCE_LTR;
    return minikin::Layout::measureText(textBuf, range, bidiFlags, mp(), startHyphen,
                                        endHyphen, nullptr);
}
void Paint::getFontMetricsInt(const CharSequence* text, int start, int count,
    int contextStart, int contextCount,bool isRtl,FontMetricsInt& outMetrics)const{
    LOGD("TODO");
}

Paint::FontMetricsInt Paint::getFontMetricsInt()const{
    FontMetricsInt fm;
    getFontMetricsInt(&fm);
    return fm;
}

// AOSP Paint.getFontMetricsForLocale (Paint.java:2453); see paint.h for the
// native seam note — same measurement as the int metrics, widened to floats.
void Paint::getFontMetricsForLocale(FontMetrics& metrics) const {
    FontMetricsInt fmi;
    getFontMetricsInt(&fmi);
    metrics.top = fmi.top;
    metrics.ascent = fmi.ascent;
    metrics.descent = fmi.descent;
    metrics.bottom = fmi.bottom;
    metrics.leading = fmi.leading;
}
// Fills the vertical metrics AOSP derives from the font file itself
// (Skia's FreeType backend): top/bottom from the glyph bounding box scaled
// by textSize/unitsPerEm, leading from the hhea line gap (face height minus
// ascender/descender). The FT_Face is borrowed from cairo's scaled font via
// lock/unlock — locked, its size state already matches this paint.
static void fillGlyphBoxMetrics(Paint::FontMetricsInt* fmi, const Typeface* typeface,
        const minikin::MinikinPaint& paint, const minikin::MinikinFont* minikinFont) {
    std::shared_ptr<Cairo::ScaledFont> scaledFont = typeface->getScaledFont(paint, minikinFont);
    FT_Face ftFace = nullptr;
    cairo_scaled_font_t* cobj = (scaledFont ? scaledFont->cobj() : nullptr);
    if (cobj != nullptr && cairo_scaled_font_get_type(cobj) == CAIRO_FONT_TYPE_FT) {
        ftFace = cairo_ft_scaled_font_lock_face(cobj);
    }
    if (ftFace == nullptr) {
        fmi->leading = 0;
        fmi->top = fmi->ascent;
        fmi->bottom = fmi->descent;
        return;
    }
    if ((ftFace->face_flags & FT_FACE_FLAG_SCALABLE) && ftFace->units_per_EM > 0) {
        const double scale = paint.size / (double)ftFace->units_per_EM;
        // floor above the baseline (more negative), ceil below (more
        // positive) — the conservative rounding android_graphics_Paint applies
        fmi->top = (int)std::floor(-ftFace->bbox.yMax * scale);
        fmi->bottom = (int)std::ceil(-ftFace->bbox.yMin * scale);
        // line gap in DESIGN units (height - ascender + descender, descender
        // negative): FT_Size_Metrics must NOT be used here — with hinting on,
        // cairo's face rounds each field to whole pixels and the difference
        // can go negative (e.g. Noto 18px: 24 - 20 - 6 = -2)
        const double lineGap = (double)ftFace->height - ftFace->ascender + ftFace->descender;
        // Math.round semantics like ascent/descent above (set_metrics_int)
        fmi->leading = (int)std::floor(lineGap * scale + 0.5);
    } else {  // bitmap face: keep the collapsed fallback
        fmi->leading = 0;
        fmi->top = fmi->ascent;
        fmi->bottom = fmi->descent;
    }
    cairo_ft_scaled_font_unlock_face(cobj);
}

int Paint::getFontMetricsInt(FontMetricsInt* fmi)const{
    Typeface* tf = effectiveTypeface();
    std::shared_ptr<minikin::MinikinFont> minikinFont = tf->getMinikinFont();
    minikin::MinikinExtent extent;
    minikinFont->GetFontExtent(&extent, mp(), minikin::FontFakery());
    if(fmi){
        /* AOSP GraphicsJNI::set_metrics_int (and its Java mirror
         * Paint.FontMetricsInt.set(FontMetrics)): top = floor, ascent and
         * descent = Math.round (floor(x + 0.5)), bottom = ceil, leading =
         * round. Ascent/descent are NOT floored/ceiled — that inflated both by
         * a pixel whenever the fractional part sat in (0, 0.5) and put every
         * line one px taller than Android's (LayoutBidiCursorPathTest: cursor
         * bottom 15 vs AOSP's 14 for a 12px 1em font, hhea 1000/-200 -> 2.4px
         * descent; round(2.4) = 2). The older truncation bug (ascent -14.96
         * -> -14, the CTS AccessMaxLines identity break) stays fixed: round
         * also lands on -15 there. */
        fmi->ascent = (int)std::floor(extent.ascent + 0.5f);
        fmi->descent = (int)std::floor(extent.descent + 0.5f);
        /*fillGlyphBoxMetrics re-walks the scaled-font LRU and locks the FT
          face on every call though its triple only depends on (typeface,
          size) — cache the last key per Paint instance (see paint.h).*/
        if (mGlyphBoxFace != (const void*)tf || mGlyphBoxSize != mMinikinPaint->size) {
            FontMetricsInt box;
            box.ascent = extent.ascent;
            box.descent = extent.descent;
            fillGlyphBoxMetrics(&box, tf, mp(), minikinFont.get());
            mGlyphBoxFace = tf;
            mGlyphBoxSize = mMinikinPaint->size;
            mGlyphBoxTop = box.top;
            mGlyphBoxBottom = box.bottom;
            mGlyphBoxLeading = box.leading;
        }
        fmi->top = mGlyphBoxTop;
        fmi->bottom = mGlyphBoxBottom;
        fmi->leading = mGlyphBoxLeading;
    }
    return (int)(extent.descent - extent.ascent);
}

float Paint::getTextRunAdvances(const char16_t* chars, int index, int count, int contextIndex,
        int contextCount, bool isRtl, float* advances, int advancesIndex)const{
    const minikin::U16StringPiece textBuf((const uint16_t*)chars, index+count);
    const minikin::Range range(index, index + count);
    const minikin::StartHyphenEdit startHyphen = static_cast<minikin::StartHyphenEdit>(getStartHyphenEdit());
    const minikin::EndHyphenEdit endHyphen = static_cast<minikin::EndHyphenEdit>(getEndHyphenEdit());
    auto bidiFlags = isRtl ? minikin::Bidi::FORCE_RTL : minikin::Bidi::FORCE_LTR;
    return minikin::Layout::measureText(textBuf, range, bidiFlags, mp(), startHyphen,
                                        endHyphen, advances);
}

void Paint::getTextBounds(const std::u16string& text, int start, int end, Rect& bounds) const {
    getTextBounds(text.c_str(), start, end - start, bounds);
}

void Paint::getTextBounds(const CharSequence* text, int start, int end, Rect& bounds) const {
    if (const char16_t* data = text->u16data()) {
        getTextBounds(data, start, end - start, bounds);
        return;
    }
    ScopedChar16Buffer buf(end - start);
    TextUtils::getChars(text, start, end, buf.data(), 0);
    getTextBounds(buf.data(), 0, end - start, bounds);
}

void Paint::getTextBounds(const char16_t* text, int index, int count, Rect& bounds) const {
    const minikin::U16StringPiece textBuf((const uint16_t*)(text + index), count);
    const minikin::Range range(0, count);
    const minikin::StartHyphenEdit startHyphen = static_cast<minikin::StartHyphenEdit>(getStartHyphenEdit());
    const minikin::EndHyphenEdit endHyphen = static_cast<minikin::EndHyphenEdit>(getEndHyphenEdit());
    const minikin::Bidi bidiFlags = minikin::Bidi::FORCE_LTR;

    // Lay out the run, then union each glyph's ink bounds (offset by its pen position)
    // to form the smallest rectangle enclosing all characters, origin at (0,0).
    const minikin::Layout layout(textBuf, range, bidiFlags, mp(), startHyphen, endHyphen);

    minikin::MinikinRect r;
    for (size_t i = 0; i < layout.nGlyphs(); i++) {
        minikin::MinikinRect g;
        const std::shared_ptr<minikin::MinikinFont>& minikinFont = layout.getFontRef(i)->typeface();
        minikinFont->GetBounds(&g, layout.getGlyphId(i), mp(), layout.getFakery(i));
        g.offset(layout.getX(i), layout.getY(i));
        r.join(g);
    }

    if (r.isEmpty()) {
        bounds.setEmpty();
    } else {
        bounds = Rect::MakeLTRB((int) std::floor(r.mLeft), (int) std::floor(r.mTop),
                                (int) std::ceil(r.mRight), (int) std::ceil(r.mBottom));
    }
}

float Paint::getTextRunCursor(const CharSequence* text, int start, int count, bool isRtl, int offset, int cursorOpt)const{
    // Returns a TEXT-ABSOLUTE offset (same coord domain as `start`/`offset`), matching
    // the char16_t* overload below and Android's contract. The inner call runs on a
    // substring buffer with start=0, so it yields a buf-relative index in [0, count];
    // add `start` back to lift it into the caller's text-absolute coords. (Returning
    // the raw buf-relative index silently broke callers whose span doesn't start at
    // the line start — e.g. bidi cursor stepping at an LTR/RTL boundary.)
    if (const char16_t* data = text->u16data())
        return getTextRunCursor(data, start, count, isRtl, offset, cursorOpt);
    ScopedChar16Buffer buf(count);
    TextUtils::getChars(text, start, start + count, buf.data(), 0);
    return getTextRunCursor(buf.data(), 0, count, isRtl, offset - start, cursorOpt) + start;
}

float Paint::getRunAdvance(const CharSequence* text, int start, int end, int contextStart, int contextEnd, bool isRtl, int offset)const{
    // Copy the run [start, end) into a 0-based buffer and translate the absolute
    // offset/context into buffer-local coordinates before delegating. (Previously
    // the absolute offset was passed unchanged against a sliced buffer.)
    if (const char16_t* data = text->u16data())
        return getRunAdvance(data, start, end, contextStart, contextEnd, isRtl, offset);
    ScopedChar16Buffer buf(end-start);
    TextUtils::getChars(text, start, end, buf.data(), 0);
    return getRunAdvance(buf.data(), /*start=*/0, /*end=*/end-start,
                         /*contextStart=*/0, /*contextEnd=*/end-start, isRtl,
                         /*offset=*/offset - start);
}

float Paint::getTextRunCursor(const char16_t* text, int start, int count, bool isRtl, int offset, int cursorOpt)const{
    // Grapheme-cluster cursor offset nearest to `offset` per `cursorOpt`, via
    // minikin's GraphemeBreak. (Previously returned a constant 100.f, which broke
    // cursor left/right movement and tap snapping for any non-trivial run.)
    // Per-code-unit advances: stack buffer for the common short run, heap only
    // past 64 units (the old unconditional vector alloc'd on every cursor step).
    float stackAdvances[64];
    std::vector<float> heapAdvances;
    float* advBuf = stackAdvances;
    if (count > 64) {
        heapAdvances.assign(count, 0.f);
        advBuf = heapAdvances.data();
    } else {
        for (int i = 0; i < count; ++i) stackAdvances[i] = 0.f;
    }
    const minikin::Bidi bidiFlags = isRtl ? minikin::Bidi::FORCE_RTL : minikin::Bidi::FORCE_LTR;
    const minikin::U16StringPiece textBuf((const uint16_t*)text, start+count);
    const minikin::Range range(start, start + count);
    const minikin::StartHyphenEdit startHyphen = static_cast<minikin::StartHyphenEdit>(getStartHyphenEdit());
    const minikin::EndHyphenEdit endHyphen = static_cast<minikin::EndHyphenEdit>(getEndHyphenEdit());
    minikin::Layout::measureText(textBuf, range, bidiFlags, mp(), startHyphen, endHyphen, advBuf);
    const auto opt = static_cast<minikin::GraphemeBreak::MoveOpt>(cursorOpt);
    const size_t result = minikin::GraphemeBreak::getTextRunCursor(
            advBuf, (const uint16_t*)text, start, count, (size_t)offset, opt);
    return (float)result;
}

float Paint::getRunAdvance(const char16_t* text, int start, int end, int contextStart, int contextEnd, bool isRtl, int offset)const{
    // Advance from `start` up to `offset` within the run [start, end). Measure the
    // per-code-unit advances over the run and sum the leading [start, offset)
    // slice. (Previously this ignored `offset` and returned the whole-run width,
    // which left the caret pinned to the line edge for every offset.)
    if (offset < start) offset = start;
    if (offset > end) offset = end;
    const int count = end - start;
    if (count <= 0) return 0.f;
    // Stack buffer for the common short run, heap only past 64 units (the old
    // unconditional vector alloc'd on every caret/advance query).
    float stackAdvances[64];
    std::vector<float> heapAdvances;
    float* advBuf = stackAdvances;
    if (count > 64) {
        heapAdvances.assign(count, 0.f);
        advBuf = heapAdvances.data();
    } else {
        for (int i = 0; i < count; ++i) stackAdvances[i] = 0.f;
    }
    const minikin::U16StringPiece textBuf((const uint16_t*)text, end);
    const minikin::Range range(start, end);
    const minikin::StartHyphenEdit startHyphen = static_cast<minikin::StartHyphenEdit>(getStartHyphenEdit());
    const minikin::EndHyphenEdit endHyphen = static_cast<minikin::EndHyphenEdit>(getEndHyphenEdit());
    auto bidiFlags = isRtl ? minikin::Bidi::FORCE_RTL : minikin::Bidi::FORCE_LTR;
    minikin::Layout::measureText(textBuf, range, bidiFlags, mp(), startHyphen, endHyphen, advBuf);
    float adv = 0.f;
    const int limit = offset - start;   // advBuf[] is 0-based within [start, end)
    for (int i = 0; i < limit; i++) adv += advBuf[i];
    return adv;
}

void Paint::drawTextRun(Canvas&c,const char16_t*chars,int start,int count,
        int contextStart,int contextCount,float x,float y,bool runIsRtl)const{
    minikin::U16StringPiece lineTextPiece((const uint16_t*)chars + start, count);
    auto bidiFlags = runIsRtl ? minikin::Bidi::FORCE_RTL : minikin::Bidi::FORCE_LTR;
    minikin::Layout layout(lineTextPiece, minikin::Range(0, count),
                               bidiFlags, mp(),
                               minikin::StartHyphenEdit::NO_EDIT,
                               minikin::EndHyphenEdit::NO_EDIT);
    // Honor Paint.Align on the run origin, matching Android's Canvas.drawText
    // (where Paint::alignText shifts x by the run advance). cdroid has no
    // separate drawText() wrapper -- every text path (Layout, TextView, ...) is
    // routed through drawTextRun -- so the align is applied here. Align::LEFT is
    // the default and a no-op, leaving the Layout/TextView path unchanged.
    const float runAdvance = layout.getAdvance();
    switch (mTextAlign) {
    case Align::CENTER: x -= runAdvance / 2.f; break;
    case Align::RIGHT:  x -= runAdvance;        break;
    case Align::LEFT:
    default: break;
    }
    std::shared_ptr<const minikin::Font> currentFontRef = nullptr;
    const minikin::MinikinFont* currentMinikinFont = nullptr;
    Cairo::RefPtr<Cairo::FtScaledFont> currentCairoFontFace = nullptr;
    size_t glyphIdx=0;
    if (mShader) {
        c.set_source(mShader);
    } else {
        c.set_color(getColor());
    }
    while(glyphIdx < layout.nGlyphs()) {
        // minikin14: getFontRef 返回 shared_ptr<Font>，通过 typeface() 获取 MinikinFont
        const std::shared_ptr<const minikin::Font>& glyphFontRef = layout.getFontRef(glyphIdx);
        if (glyphFontRef != currentFontRef) {
            currentFontRef = glyphFontRef;
            // 从 Font 获取底层的 MinikinFont
            currentMinikinFont = glyphFontRef->typeface().get();
            /* setTypeface(nullptr) is the AOSP-legal "use the default" state:
               resolve through effectiveTypeface() like every metrics reader —
               the old raw mTypeface gate dropped the run's first glyph and
               drew the rest in whatever scaled font cairo had left set. */
            if (mMinikinPaint != nullptr) {
                // 使用 Typeface::getScaledFont，传入布局中实际使用的 MinikinFont
                auto scaledFont = effectiveTypeface()->getScaledFont(mp(), currentMinikinFont);
                currentCairoFontFace = std::dynamic_pointer_cast<Cairo::FtScaledFont>(scaledFont);
                if (currentCairoFontFace) {
                    c.set_scaled_font(currentCairoFontFace);
                } else {
                    glyphIdx++;
                    continue;
                }
            } else {
                glyphIdx++;
                continue;
            }
        }

        std::vector<cairo_glyph_t> cairoGlyphs;
        // Upper bound for this font run: the glyphs left to walk. Reserving
        // turns the geometric 1->2->4->... growth (a 24B first step on every
        // drawTextRun) into a single allocation.
        cairoGlyphs.reserve(layout.nGlyphs() - glyphIdx);
        while (glyphIdx < layout.nGlyphs() && layout.getFontRef(glyphIdx) == currentFontRef) {
            cairo_glyph_t glyph;
            glyph.index = layout.getGlyphId(glyphIdx);
            glyph.x = x + layout.getX(glyphIdx);
            glyph.y = y + layout.getY(glyphIdx);
            cairoGlyphs.push_back(glyph);
            glyphIdx++;
        }
        c.show_glyphs(cairoGlyphs);
    }
}

void Paint::drawTextOnPath(Canvas& canvas, const std::string& text,
        const Path& path, float hOffset, float vOffset)const {
    /* The old per-byte widening (std::u16string(text.begin(), text.end()))
       mojibake'd every non-ASCII string: UTF-8 bytes are NOT code units.
       Decode properly — this overload is a UTF-8 I/O-boundary face. */
    const std::u16string u16text = TextUtils::utf8_utf16(text);
    drawTextOnPath(canvas, u16text.c_str(), 0, u16text.length(), path, hOffset, vOffset);
}

void Paint::drawTextOnPath(Canvas& canvas, const char16_t* text, int index, int count,
        const Path& path, float hOffset, float vOffset)const {
    if (count <= 0) return;

    // android.graphics.Paint draws with its Shader when set, else its color
    // (the sibling drawText path at :409-413 does exactly this); show_glyphs
    // consumes the context's current source.
    if (mShader) {
        canvas.set_source(mShader);
    } else {
        canvas.set_color(getColor());
    }
    minikin::U16StringPiece lineTextPiece((const uint16_t*)text + index, count);
    minikin::Layout layout(lineTextPiece, minikin::Range(0, count),
                           minikin::Bidi::FORCE_LTR, mp(),
                           minikin::StartHyphenEdit::NO_EDIT,
                           minikin::EndHyphenEdit::NO_EDIT);

    const std::vector<float>& advances = layout.getAdvances();

    Cairo::RefPtr<cdroid::Path> pathRef = Cairo::RefPtr<cdroid::Path>(new cdroid::Path(path));
    PathMeasure measure(pathRef, false);
    double pathLen = measure.getLength();
    double currentPathPos = hOffset;

    for (size_t glyphIdx = 0; glyphIdx < layout.nGlyphs(); glyphIdx++) {
        const std::shared_ptr<const minikin::Font>& glyphFontRef = layout.getFontRef(glyphIdx);
        const minikin::MinikinFont* minikinFont = glyphFontRef->typeface().get();
        
        if (mMinikinPaint != nullptr) {
            auto scaledFont = effectiveTypeface()->getScaledFont(mp(), minikinFont);
            Cairo::RefPtr<Cairo::FtScaledFont> cairoFont = std::dynamic_pointer_cast<Cairo::FtScaledFont>(scaledFont);
            if (cairoFont) {
                canvas.set_scaled_font(cairoFont);
            } else {
                continue;
            }
        }

        if (currentPathPos > pathLen) {
            break;
        }
        double pos[2], tan[2];
        const float glyphAdvance = advances[glyphIdx];
        if (measure.getPosTan(currentPathPos+glyphAdvance/2.0, pos, tan)) {
            double angle = atan2(tan[1], tan[0]);

            canvas.save();
            canvas.translate(pos[0], pos[1]);
            canvas.rotate(angle);
            canvas.translate(0, vOffset);

            cairo_glyph_t glyph;
            glyph.index = layout.getGlyphId(glyphIdx);
            glyph.x = -glyphAdvance/2.0;
            glyph.y = 0;
            canvas.show_glyphs(std::vector<cairo_glyph_t>{glyph});
            canvas.restore();
        }
        currentPathPos += glyphAdvance;
    }
}
}/*endof namespace*/
