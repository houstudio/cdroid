#include <core/typeface.h>
#include <core/systemclock.h>
#include <content/Locale.h>
#include <text/textpaint.h>
#include <text/textutils.h>
#include <text/parcelablespan.h>
#include <text/style/metricaffectingspan.h>
#include <text/style/textappearancespan.h>
namespace cdroid{

// android-36 CharacterStyle.wrap: two arms. A MetricAffectingSpan gets a
// MetricAffectingSpan passthrough (so the wrapper still reports as a metric
// span); anything else — including null — a plain Passthrough (wrap(null)
// returns a non-null wrapper, matching AOSP's `null instanceof ... == false`).
CharacterStyle* CharacterStyle::wrap(CharacterStyle* cs) {
    if (auto* mas = dynamic_cast<MetricAffectingSpan*>(cs)) {
        return new MetricAffectingSpanPassthrough(mas);
    }
    return new CharacterStylePassthrough(cs);
}

void AbsoluteSizeSpan::updateDrawState(TextPaint& paint) const {
    updateMeasureState(paint);
}

void AbsoluteSizeSpan::updateMeasureState(TextPaint& paint) const {
    float size = static_cast<float>(mSize);
    if (mDip) {
        size *= paint.density;
    }
    paint.setTextSize(size);
}

void RelativeSizeSpan::updateDrawState(TextPaint& paint) const {
    updateMeasureState(paint);
}

void RelativeSizeSpan::updateMeasureState(TextPaint& paint) const {
    paint.setTextSize(paint.getTextSize() * mProportion);
}


/*class ReplacementSpan : public MetricAffectingSpan {
public:
    virtual int  getSize(const Paint& paint,const CharSequence* text,int start, int end, Paint::FontMetricsInt* fm)const{return 0;}
    virtual void draw(Canvas& canvas,const CharSequence* text, int start, int end, float x, int top, int y, int bottom,const Paint& paint)const=0;
};*/

//class SubscriptSpan :public MetricAffectingSpan {
//SubscriptSpan() { }
/*int getSpanTypeId() {
    return getSpanTypeIdInternal();
}
int getSpanTypeIdInternal() {
    return TextUtils::SUBSCRIPT_SPAN;
}*/
void SubscriptSpan::updateDrawState(TextPaint& textPaint)const {
    textPaint.baselineShift -= (int) (textPaint.ascent() / 2);
}
void SubscriptSpan::updateMeasureState(TextPaint& textPaint)const {
    textPaint.baselineShift -= (int) (textPaint.ascent() / 2);
}


//class SuperscriptSpan :public MetricAffectingSpan {
/*int getSpanTypeId() {
    return getSpanTypeIdInternal();
}
int getSpanTypeIdInternal() {
    return TextUtils.SUPERSCRIPT_SPAN;
}*/
void SuperscriptSpan::updateDrawState(TextPaint& textPaint)const {
    textPaint.baselineShift += (int) (textPaint.ascent() / 2);
}
void SuperscriptSpan::updateMeasureState(TextPaint& textPaint)const {
    textPaint.baselineShift += (int) (textPaint.ascent() / 2);
}

//class StyleSpan:public MetricAffectingSpan{
void StyleSpan::apply(Paint& paint, int style, int fontWeightAdjustment){
    int oldStyle =0;
    Typeface* old = paint.getTypeface();
    if (old != nullptr) {
        oldStyle = old->getStyle();
    }
    const int want = oldStyle | style;
    Typeface* tf;
    if (old == nullptr) {
        tf = Typeface::defaultFromStyle(want);
    } else {
        tf = Typeface::create(old, want);
    }
    const int fake = want & ~tf->getStyle();
    if ((fake & Typeface::BOLD) != 0) {
        paint.setFakeBoldText(true);
    }
    if ((fake & Typeface::ITALIC) != 0) {
        paint.setTextSkewX(-0.25f);
    }
    paint.setTypeface(tf);
}

void StyleSpan::updateDrawState(TextPaint& paint)const{
    apply(paint, mStyle, mFontWeightAdjustment);
}

void StyleSpan::updateMeasureState(TextPaint& paint) const {
    apply(paint, mStyle, mFontWeightAdjustment);
}

//class TypefaceSpan : public MetricAffectingSpan {
void TypefaceSpan::updateDrawState(TextPaint& paint) const {
    updateMeasureState(paint);
}

void TypefaceSpan::updateMeasureState(TextPaint& paint) const {
    // android-36 updateTypeface: an explicit typeface wins over the family.
    if (mTypeface != nullptr) {
        paint.setTypeface(mTypeface);
        return;
    }
    if (!mFamily.empty()) {
        Typeface* old = paint.getTypeface();
        int style = old ? old->getStyle() : Typeface::NORMAL;
        Typeface* tf = Typeface::create(mFamily, style);
        if (tf != nullptr) {
            paint.setTypeface(tf);
        }
    }
}

void ScaleXSpan::updateDrawState(TextPaint& ds) const {
    updateMeasureState(ds);
}

void ScaleXSpan::updateMeasureState(TextPaint& ds) const {
    // android-36: ds.setTextScaleX(ds.getTextScaleX() * mProportion)
    ds.setTextScaleX(ds.getTextScaleX() * mProportion);
}

// AOSP LocaleSpan (LocaleSpan.java:116-128): both state applications apply
// the span's locale list to the paint.
void LocaleSpan::updateDrawState(TextPaint& paint) const {
    apply(paint, mLocales);
}

void LocaleSpan::updateMeasureState(TextPaint& paint) const {
    apply(paint, mLocales);
}

void LocaleSpan::apply(Paint& paint, const LocaleList& locales) {
    paint.setTextLocales(locales);
}

}/*endof namespace*/

namespace cdroid{

// ---- SuggestionSpan (android-36) ----

static int javaStringHash(const std::string& s) {
    // java.lang.String.hashCode hashes UTF-16 code units (int overflow
    // wraps); decode the UTF-8 storage to units and accumulate in uint32.
    const std::u16string units = TextUtils::utf8_utf16(s);
    uint32_t h = 0;
    for (char16_t c : units) h = 31 * h + (uint32_t) c;
    return (int) h;
}

// java Arrays.hashCode(Object[]) over {uptimeMillis, suggestions,
// languageTag, localeStringForCompatibility} — AOSP hashCodeInternal.
SuggestionSpan::SuggestionSpan(const Locale& locale,
        const std::vector<std::string>& suggestions, int flags)
    : mFlags(flags) {
    // android-36:181 truncates to SUGGESTIONS_MAX_SIZE.
    mSuggestions.assign(suggestions.begin(),
            suggestions.begin() + std::min((size_t) SUGGESTIONS_MAX_SIZE, suggestions.size()));
    mLocaleStringForCompatibility = locale.toString();
    mLanguageTag = locale.toLanguageTag();
    // android-36:201-211 initStyle(null): context-less spans paint all four
    // underline arms in Color.BLACK (thickness 0).
    mMisspelledUnderlineColor = 0xFF000000;
    mGrammarErrorUnderlineColor = 0xFF000000;
    mEasyCorrectUnderlineColor = 0xFF000000;
    mAutoCorrectionUnderlineColor = 0xFF000000;
    int suggestionsHash = 1;
    for (const std::string& s : mSuggestions) suggestionsHash = 31 * suggestionsHash + javaStringHash(s);
    const int64_t uptime = SystemClock::uptimeMillis();
    const int uptimeHash = (int) ((uint64_t) uptime ^ ((uint64_t) uptime >> 32));
    mHashCode = 1;
    mHashCode = 31 * mHashCode + uptimeHash;
    mHashCode = 31 * mHashCode + suggestionsHash;
    mHashCode = 31 * mHashCode + javaStringHash(mLanguageTag);
    mHashCode = 31 * mHashCode + javaStringHash(mLocaleStringForCompatibility);
}

Locale SuggestionSpan::getLocaleObject() const {
    // android-36:317 returns null for an empty language tag; the port's
    // return-by-value Locale has no null — the empty Locale (toString()
    // == "") is the closest representable analog.
    if (mLanguageTag.empty()) return Locale();
    return Locale::forLanguageTag(mLanguageTag);
}

void SuggestionSpan::updateDrawState(TextPaint& tp) const {
    const bool misspelled = (mFlags & FLAG_MISSPELLED) != 0;
    const bool easy = (mFlags & FLAG_EASY_CORRECT) != 0;
    const bool autoCorrection = (mFlags & FLAG_AUTO_CORRECTION) != 0;
    const bool grammarError = (mFlags & FLAG_GRAMMAR_ERROR) != 0;
    if (easy) {
        if (!misspelled && !grammarError) {
            tp.setUnderlineText(mEasyCorrectUnderlineColor, mEasyCorrectUnderlineThickness);
        } else if (tp.underlineColor == 0) {
            // Spans are rendered in an arbitrary order. Since misspelled is
            // less prioritary than just easy, do not apply misspelled if an
            // easy (or a misspelled) has been set.
            if (grammarError) {
                tp.setUnderlineText(mGrammarErrorUnderlineColor, mGrammarErrorUnderlineThickness);
            } else {
                tp.setUnderlineText(mMisspelledUnderlineColor, mMisspelledUnderlineThickness);
            }
        }
    } else if (autoCorrection) {
        tp.setUnderlineText(mAutoCorrectionUnderlineColor, mAutoCorrectionUnderlineThickness);
    } else if (misspelled) {
        tp.setUnderlineText(mMisspelledUnderlineColor, mMisspelledUnderlineThickness);
    } else if (grammarError) {
        tp.setUnderlineText(mGrammarErrorUnderlineColor, mGrammarErrorUnderlineThickness);
    }
}

// ---- TextAppearanceSpan (android-36 value-ctor surface) ----

void TextAppearanceSpan::updateDrawState(TextPaint& ds) const {
    updateMeasureState(ds);

    if (mTextColor != nullptr) {
        ds.setColor(mTextColor->getColorForState(ds.drawableState, 0));
    }

    if (mTextColorLink != nullptr) {
        ds.linkColor = mTextColorLink->getColorForState(ds.drawableState, 0);
    }
}

void TextAppearanceSpan::updateMeasureState(TextPaint& ds) const {
    Typeface* styledTypeface = nullptr;
    int style = 0;

    if (!mFamilyName.empty() || mStyle != 0) {
        Typeface* tf = ds.getTypeface();
        if (tf != nullptr) {
            style = tf->getStyle();
        }
        style |= mStyle;

        if (!mFamilyName.empty()) {
            styledTypeface = Typeface::create(mFamilyName, style);
        } else if (tf == nullptr) {
            styledTypeface = Typeface::defaultFromStyle(style);
        } else {
            styledTypeface = Typeface::create(tf, style);
        }
    }

    if (styledTypeface != nullptr) {
        const int fake = style & ~styledTypeface->getStyle();
        if ((fake & Typeface::BOLD) != 0) {
            ds.setFakeBoldText(true);
        }
        if ((fake & Typeface::ITALIC) != 0) {
            ds.setTextSkewX(-0.25f);
        }
        ds.setTypeface(styledTypeface);
    }

    if (mTextSize > 0) {
        ds.setTextSize(mTextSize);
    }
}
}/*endof namespace*/
