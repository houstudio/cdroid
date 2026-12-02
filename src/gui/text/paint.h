#ifndef __CDROID_PAINT_H__
#define __CDROID_PAINT_H__
#include <core/cdroidefs.h>
#include <memory>
#include <string>
#include <vector>
#include <cairomm/pattern.h>
#include <core/rect.h>
#include <content/LocaleList.h>
#include <utils/StrongPointer.h>   // sp<Typeface> mTypeface — the field needs the complete template
#include <core/typeface.h>          // complete Typeface: the sp slot's incStrong/decStrong instantiate here
namespace minikin{
    class MinikinPaint;
}
namespace cdroid{
class CharSequence;
class Canvas;
class Path;
class CDROID_PUBLIC_API Paint{
public:
    enum StartHyphenEdit{
        START_HYPHEN_EDIT_NO_EDIT = 0x00,
        START_HYPHEN_EDIT_INSERT_HYPHEN = 0x01,
        START_HYPHEN_EDIT_INSERT_ZWJ = 0x02
    };
    enum EndHyphenEdit {
        END_HYPHEN_EDIT_NO_EDIT = 0x00,
        END_HYPHEN_EDIT_REPLACE_WITH_HYPHEN = 0x01,
        END_HYPHEN_EDIT_INSERT_HYPHEN = 0x02,
        END_HYPHEN_EDIT_INSERT_ARMENIAN_HYPHEN = 0x03,
        END_HYPHEN_EDIT_INSERT_MAQAF = 0x04,
        END_HYPHEN_EDIT_INSERT_UCAS_HYPHEN = 0x05,
        END_HYPHEN_EDIT_INSERT_ZWJ_AND_HYPHEN = 0x06
    };
    struct FontMetrics {
        float top;
        float ascent;
        float descent;
        float bottom;
        float leading;
    };
    struct FontMetricsInt {
        int top;
        int ascent;
        int descent;
        int bottom;
        int leading;
    };
    enum CursorOption{
        CURSOR_AFTER=0,
        CURSOR_AT_OR_AFTER=1,
        CURSOR_BEFORE=2,
        CURSOR_AT_OR_BEFORE=3,
        CURSOR_AT=4,
        CURSOR_OPT_MAX_VALUE=CURSOR_AT
    };
    enum Style{
        NONE = 0,
        STROKE = 1,
        FILL = 2,
        STROKE_AND_FILL = 3
    };
    enum Align {
        LEFT=0,
        CENTER=1,
        RIGHT=2
    };
private:
    // AOSP Paint.setTypeface(null) "clears" the face: the field stays null
    // (getTypeface() keeps the contract) while text ops resolve the default
    // typeface. Every mTypeface consumer goes through here.
    Typeface* effectiveTypeface() const;
    // AOSP Paint.syncTextLocalesWithMinikin (Paint.java:1849): register
    // mTextLocales with minikin and keep MinikinPaint.localeListId in sync.
    void syncTextLocalesWithMinikin();
    // AOSP Paint.mTypeface is a STRONG Java reference (GC keeps the face
    // alive while the Paint holds it). The sp slot is the port's translation:
    // a face set into a Paint survives cache eviction; the object dies with
    // its last holder. Raw in/out on the public API (128 app call sites
    // compile unchanged).
    sp<Typeface> mTypeface;
    // AOSP Paint.mFontVariationSettings — stored verbatim; empty = null.
    std::string mFontVariationSettings;
    std::shared_ptr<minikin::MinikinPaint>mMinikinPaint;
    // Lazy MinikinPaint: AOSP news it in the ctor, but here every Paint pays
    // the block up front while paints that never measure text (the common
    // color/stroke-only case) never read it. mp() materializes it on first
    // text use, seeded exactly like the old ctor (size 12 / scaleX 1 / skewX 0
    // / process-default localeListId).
    minikin::MinikinPaint& mp() const;
    void ensureMinikinPaint();
    int mColor;
    int mAlpha;
    Cairo::RefPtr<Cairo::Pattern> mShader;
    int mTextAlign;
    int mStartHyphenEdit;
    int mEndHyphenEdit;
    Style mStyle=FILL;
    bool mAntialias;
    // android-36 mFlags — the flag word getFlags/setFlags expose (kept
    // orthogonal to the typed accessors; renderers consult the typed ones).
    int mFlags;
    bool mFakeBoldText;
    bool mStrikeThruText;
    bool mUnderlineText;
    float mStrokeWidth;
    float mTextSize;
    float mTextSkewX;
    float mTextScaleX;
    float mWordSpace;
    float mLetterSpacing;
    std::string mFontFeatureSettings;
    LocaleList mTextLocales;   // AOSP Paint.mLocales (Paint.java:99); ctor seeds
                               // it from LocaleList::getAdjustedDefault()
    bool mElegantTextHeight = false;   // stored; minikin's MinikinPaint has no
                                       // `elegant` field in this version, so not yet
                                       // propagated to layout (CJK elegant height).
    /*Per-instance last-result cache for the glyph-box part of
      getFontMetricsInt (top/bottom/leading depend only on the typeface and
      the size). mutable — the paint is value-copied freely and a copied
      cache stays correct because the key travels with the values; a shared
      cache would need a lock (fillGlyphBoxMetrics locks the FT face).*/
    mutable const void* mGlyphBoxFace = nullptr;
    mutable float mGlyphBoxSize = -1.0f;
    mutable int mGlyphBoxTop = 0;
    mutable int mGlyphBoxBottom = 0;
    mutable int mGlyphBoxLeading = 0;
    float mUnderlinePosition;
    float mUnderlineThickness;
    float mStrikeThruPosition;
    float mStrikeThruThickness;
public:
    // android-36 Paint.java:170-277 — the public flag-constant set.
    static constexpr int ANTI_ALIAS_FLAG          = 0x01;
    static constexpr int FILTER_BITMAP_FLAG       = 0x02;
    static constexpr int DITHER_FLAG              = 0x04;
    static constexpr int UNDERLINE_TEXT_FLAG      = 0x08;
    static constexpr int STRIKE_THRU_TEXT_FLAG    = 0x10;
    static constexpr int FAKE_BOLD_TEXT_FLAG      = 0x20;
    static constexpr int LINEAR_TEXT_FLAG         = 0x40;
    static constexpr int SUBPIXEL_TEXT_FLAG       = 0x80;
    static constexpr int DEV_KERN_TEXT_FLAG       = 0x100;
    static constexpr int LCD_RENDER_TEXT_FLAG     = 0x200;
    static constexpr int EMBEDDED_BITMAP_TEXT_FLAG= 0x400;
    static constexpr int AUTO_HINTING_TEXT_FLAG   = 0x800;
    // android-36 Paint.java:359 — silently OR'd into every flags-based
    // construction (hence a fresh TextView paint reads as the CTS's
    // DEV_KERN|EMBEDDED_BITMAP|ANTI_ALIAS|FILTER_BITMAP).
    static constexpr int HIDDEN_DEFAULT_PAINT_FLAGS =
            DEV_KERN_TEXT_FLAG | EMBEDDED_BITMAP_TEXT_FLAG | FILTER_BITMAP_FLAG;

    Paint();
    Paint(int flags);
    Paint(const Paint&);
    virtual ~Paint();
    sp<Typeface> getTypeface()const{return mTypeface;}
    // AOSP Paint.setTypeface(Typeface): the param IS the strong reference —
    // a Java caller's field keeps the face alive. The sp param is the port
    // translation (raw args keep compiling through sp's implicit ctor).
    void setTypeface(sp<Typeface>face);
    /* AOSP Paint.setFontVariationSettings(String)/getFontVariationSettings
     * (Paint.java:2101/:2153): the settings string is stored verbatim; an
     * empty string IS the null default (AOSP's nullIfEmpty). Returns false
     * when NO axis of the string is declared by the current typeface — the
     * settings then stay untouched; malformed strings throw (the parser's
     * IllegalArgumentException). Derives the typeface with the SUPPORTED
     * axes via Typeface.createFromTypefaceWithVariation; a later
     * setTypeface() clears the settings (AOSP contract — the face is the
     * variation carrier). */
    bool setFontVariationSettings(const std::string& fontVariationSettings);
    const std::string& getFontVariationSettings()const{ return mFontVariationSettings; }
    minikin::MinikinPaint* getMinikinPaint()const{return &mp();}
    virtual void set(const Paint&);
    bool hasEqualAttributes(const Paint&other)const;
    void setFlags(int v){ mFlags = v; }
    int getFlags()const{ return mFlags; }
    Style getStyle()const{return mStyle;}
    void setStyle(Style v){mStyle=v;}
    void setFakeBoldText(bool v){mFakeBoldText=v;}
    int getColor()const{return mColor;}
    void setColor(int v){mColor=v;}
    void setShader(const Cairo::RefPtr<Cairo::Pattern>& shader){mShader = shader;}
    Cairo::RefPtr<Cairo::Pattern> getShader()const{return mShader;}
    int getAlpha()const{return mAlpha;}
    void setAlpha(int v){mAlpha=v;}
    float getStrokeWidth()const{return mStrokeWidth;}
    void setStrokeWidth(float v){mStrokeWidth=v;}
    void setTextSize(float v);
    float getTextSize()const{return mTextSize;}
    void setTextScaleX(float v);
    float getTextScaleX()const{return mTextScaleX;}
    void setTextSkewX(float v);
    float getTextSkewX()const{return mTextSkewX;}
    int getTextAlign()const{return mTextAlign;}
    void setTextAlign(int v){mTextAlign=v;}
    float ascent()const;
    float descent()const;
    bool isAntiAlias()const{return mAntialias;}
    void setAntiAlias(bool v){mAntialias=v;}
    int getStrokeCap()const{return 0;}
    void setStrokeCap(int);
    int getStrokeJoin()const{return 0;}
    void setStrokeJoin(int);
    void setStrokeMiter(float);
    float getStrokeMiter()const{return 0;}
    bool isStrikeThruText()const{return mStrikeThruText;}
    void setStrikeThruText(bool v){mStrikeThruText=v;}
    bool isUnderlineText()const{return mUnderlineText;}
    void setUnderlineText(bool v){mUnderlineText=v;}
    float getUnderlinePosition() const{ return mUnderlinePosition;}
    void setUnderlinePosition(float v){mUnderlinePosition=v;}
    float getUnderlineThickness() const{return mUnderlineThickness;}
    void setUnderlineThickness(float v){mUnderlineThickness=v;}
    float getStrikeThruPosition() const{return mStrikeThruPosition;}
    void setStrikeThruPosition(float v){mStrikeThruPosition=v;}
    float getStrikeThruThickness() const{return mStrikeThruThickness;}
    void setStrikeThruThickness(float v){mStrikeThruThickness=v;}
    void setStartHyphenEdit(int v){mStartHyphenEdit=v;}
    int getStartHyphenEdit()const{return mStartHyphenEdit;}
    void setEndHyphenEdit(int v){mEndHyphenEdit=v;}
    int getEndHyphenEdit()const{return mEndHyphenEdit;}
    void setLetterSpacing(float v);   // defined in paint.cc (propagates to minikin)
    float getLetterSpacing()const{return mLetterSpacing;}
    void setFontFeatureSettings(const std::string& settings);   // defined in paint.cc (propagates to minikin)
    std::string getFontFeatureSettings()const{return mFontFeatureSettings;}
    Locale getTextLocale()const;                     // AOSP Paint.java:1780
    const LocaleList& getTextLocales()const;         // AOSP Paint.java:1790
    void setTextLocale(const Locale& locale);        // AOSP Paint.java:1802
    void setTextLocales(const LocaleList& locales);  // AOSP Paint.java:1840
    // AOSP Paint.getFontMetricsForLocale (Paint.java:2453, FLAG_FIX_LINE_
    // HEIGHT_FOR_LOCALE). Native seam: the vendored minikin (A14) has no
    // locale-reserved variant of the metrics walk, so this fills from the
    // same path as getFontMetricsInt (the paint's own typeface) — the
    // reserved-vs-fallback distinction is deferred with that upgrade.
    void getFontMetricsForLocale(FontMetrics& metrics)const;
    float getWordSpacing()const{return mWordSpace;}
    void setWordSpacing(float v);   // defined in paint.cc (propagates to minikin)
    void setElegantTextHeight(bool v){ mElegantTextHeight=v; }   // see mElegantTextHeight note
    bool isElegantTextHeight()const{return mElegantTextHeight;}
    float measureText(const std::string& text)const;
    float measureText(const std::string& text, int start, int end)const;
    float measureText(const CharSequence* text, int start, int end)const;
    float measureText(const char16_t* text, int index, int count)const;
    void getFontMetricsInt(const char16_t*,int start,int end,int contextStart,
            int contextCount,bool isRtl,FontMetricsInt& outMetrics)const;
    void getFontMetricsInt(const CharSequence* text, int start, int count,
        int contextStart, int contextCount,bool isRtl,FontMetricsInt& outMetrics)const;
    int getFontMetricsInt(FontMetricsInt* fmi)const;
    FontMetricsInt getFontMetricsInt()const;
    float getTextRunAdvances(const char16_t* chars, int index, int count, int contextIndex,
            int contextCount, bool isRtl, float* advances, int advancesIndex)const;
    float getRunAdvance(const CharSequence* text, int start, int end, int contextStart, int contextEnd, bool isRtl, int offset)const;
    float getRunAdvance(const char16_t* text, int start, int end, int contextStart, int contextEnd, bool isRtl, int offset)const;
    void getTextBounds(const std::u16string& text, int start, int end, Rect& bounds) const;
    void getTextBounds(const CharSequence* text, int start, int end, Rect& bounds) const;
    void getTextBounds(const char16_t* text, int index, int count, Rect& bounds) const;
    float getTextRunCursor(const CharSequence* text, int start, int count, bool isRtl, int offset, int cursorOpt)const;
    float getTextRunCursor(const char16_t* text, int start, int count, bool isRt, int offset, int cursorOpt)const;
    void drawTextRun(Canvas&c,const char16_t*chars,int start,int count,
        int contextStart,int contextCount,float x,float y,bool runIsRtl)const;
    void drawTextOnPath(Canvas& canvas, const char16_t* text, int index, int count,
            const Path& path, float hOffset, float vOffset)const;
    void drawTextOnPath(Canvas& canvas, const std::string& text,
            const Path& path, float hOffset, float vOffset)const;
};}/*endof namespace*/
#endif/*__CDROID_PAINT_H__*/
