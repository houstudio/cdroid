#include <core/typeface.h>
#include <content/configuration.h>   // FONT_WEIGHT_ADJUSTMENT_UNDEFINED
#include <core/systemclock.h>
#include <core/parcel.h>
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

// android-36 AbsoluteSizeSpan.java:60-91 — parcel face. AOSP marshals the
// dip flag as the 1/0 int (readInt() != 0), not a boolean.
AbsoluteSizeSpan::AbsoluteSizeSpan(Parcel& src) {
    mSize = src.readInt();
    mDip = src.readInt() != 0;
}

int AbsoluteSizeSpan::getSpanTypeId() const {
    return TextUtils::ABSOLUTE_SIZE_SPAN;
}

int AbsoluteSizeSpan::describeContents() const {
    return 0;
}

void AbsoluteSizeSpan::writeToParcel(Parcel& dest, int flags) const {
    dest.writeInt(mSize);
    dest.writeInt(mDip ? 1 : 0);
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

// android-36 RelativeSizeSpan.java:54-83 — parcel face.
RelativeSizeSpan::RelativeSizeSpan(Parcel& src) {
    mProportion = src.readFloat();
}

int RelativeSizeSpan::getSpanTypeId() const {
    return TextUtils::RELATIVE_SIZE_SPAN;
}

int RelativeSizeSpan::describeContents() const {
    return 0;
}

void RelativeSizeSpan::writeToParcel(Parcel& dest, int flags) const {
    dest.writeFloat(mProportion);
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

// android-36 SubscriptSpan.java:52-79 — parcel face (state-less span: the
// parcel ctor and writeToParcel read/write nothing).
SubscriptSpan::SubscriptSpan(Parcel& src) {
}

int SubscriptSpan::getSpanTypeId() const {
    return TextUtils::SUBSCRIPT_SPAN;
}

int SubscriptSpan::describeContents() const {
    return 0;
}

void SubscriptSpan::writeToParcel(Parcel& dest, int flags) const {
}

void SubscriptSpan::updateDrawState(TextPaint& textPaint)const {
    textPaint.baselineShift -= (int) (textPaint.ascent() / 2);
}
void SubscriptSpan::updateMeasureState(TextPaint& textPaint)const {
    textPaint.baselineShift -= (int) (textPaint.ascent() / 2);
}


// android-36 SuperscriptSpan.java:49-76 — parcel face (state-less span: the
// parcel ctor and writeToParcel read/write nothing).
SuperscriptSpan::SuperscriptSpan(Parcel& src) {
}

int SuperscriptSpan::getSpanTypeId() const {
    return TextUtils::SUPERSCRIPT_SPAN;
}

int SuperscriptSpan::describeContents() const {
    return 0;
}

void SuperscriptSpan::writeToParcel(Parcel& dest, int flags) const {
}

void SuperscriptSpan::updateDrawState(TextPaint& textPaint)const {
    textPaint.baselineShift += (int) (textPaint.ascent() / 2);
}
void SuperscriptSpan::updateMeasureState(TextPaint& textPaint)const {
    textPaint.baselineShift += (int) (textPaint.ascent() / 2);
}

// android-36 StyleSpan.java:86-117 — parcel face.
StyleSpan::StyleSpan(Parcel& src) {
    mStyle = src.readInt();
    mFontWeightAdjustment = src.readInt();
}

int StyleSpan::getSpanTypeId() const {
    return TextUtils::STYLE_SPAN;
}

int StyleSpan::describeContents() const {
    return 0;
}

void StyleSpan::writeToParcel(Parcel& dest, int flags) const {
    dest.writeInt(mStyle);
    dest.writeInt(mFontWeightAdjustment);
}

void StyleSpan::apply(Paint& paint, int style, int fontWeightAdjustment){
    int oldStyle =0;
    sp<Typeface> old = paint.getTypeface();
    if (old != nullptr) {
        oldStyle = old->getStyle();
    }
    const int want = oldStyle | style;
    Typeface* tf;
    if (old == nullptr) {
        tf = Typeface::defaultFromStyle(want);
    } else {
        tf = Typeface::create(old.get(), want);
    }
    // android-36 StyleSpan.java:164-175 — base typeface may already be
    // bolded by the auto-bold configuration; bold further under the
    // adjustment (clamped to the weight range).
    if ((style & Typeface::BOLD) != 0) {
        if (fontWeightAdjustment != 0
                && fontWeightAdjustment != Configuration::FONT_WEIGHT_ADJUSTMENT_UNDEFINED) {
            const int newWeight = std::min(
                    std::max(tf->getWeight() + fontWeightAdjustment,
                             (int)FontStyle::FONT_WEIGHT_MIN),
                    (int)FontStyle::FONT_WEIGHT_MAX);   // casts: value reads,
                                                        // not odr-uses (C++14)
            const bool italic = (want & Typeface::ITALIC) != 0;
            tf = Typeface::create(tf, newWeight, italic);
        }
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
    if (mTypeface.get() != nullptr) {
        paint.setTypeface(mTypeface.get());
        return;
    }
    if (!mFamily.empty()) {
        sp<Typeface> old = paint.getTypeface();
        int style = old ? old->getStyle() : Typeface::NORMAL;
        Typeface* tf = Typeface::create(mFamily, style);
        if (tf != nullptr) {
            paint.setTypeface(tf);
        }
    }
}

// android-36 ScaleXSpan.java:57-86 — parcel face.
ScaleXSpan::ScaleXSpan(Parcel& src) {
    mProportion = src.readFloat();
}

int ScaleXSpan::getSpanTypeId() const {
    return TextUtils::SCALE_X_SPAN;
}

int ScaleXSpan::describeContents() const {
    return 0;
}

void ScaleXSpan::writeToParcel(Parcel& dest, int flags) const {
    dest.writeFloat(mProportion);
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

// ---- TypefaceSpan parcel face (android-36 TypefaceSpan.java:86-122) ----

// AOSP's second arm, LeakyTypefaceStorage.readTypefaceFromParcel, is
// DEFERRED: mTypeface is a borrowed pointer with no parcel identity, so
// only the null/non-null marker written by writeToParcel is consumed and
// the face stays unset.
TypefaceSpan::TypefaceSpan(Parcel& src) : mFamily(src.readString()) {
    (void) src.readInt();   // typeface marker — borrowed face not restorable
}

int TypefaceSpan::getSpanTypeId() const {
    return TextUtils::TYPEFACE_SPAN;
}

int TypefaceSpan::describeContents() const {
    return 0;
}

void TypefaceSpan::writeToParcel(Parcel& dest, int flags) const {
    // writeToParcelInternal (TypefaceSpan.java:119-122): family first.
    dest.writeString(mFamily);
    // DEFERRED: LeakyTypefaceStorage.writeTypefaceToParcel(mTypeface, dest)
    // — the borrowed face goes out as a null/non-null marker only.
    dest.writeInt(mTypeface != nullptr ? 1 : 0);
}

// ---- LocaleSpan parcel face (android-36 LocaleSpan.java:68-95) ----

// AOSP delegates to LocaleList.CREATOR.createFromParcel; the port's
// LocaleList has no parcel surface, so the comma-joined language tags are
// the wire form — forLanguageTags reconstructs the list losslessly
// ("" round-trips as the empty list).
LocaleSpan::LocaleSpan(Parcel& src)
        : mLocales(LocaleList::forLanguageTags(src.readString())) {
}

int LocaleSpan::getSpanTypeId() const {
    return TextUtils::LOCALE_SPAN;
}

int LocaleSpan::describeContents() const {
    return 0;
}

void LocaleSpan::writeToParcel(Parcel& dest, int flags) const {
    // writeToParcelInternal (LocaleSpan.java:93-95): mLocales.writeToParcel.
    dest.writeString(mLocales.toLanguageTags());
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
        sp<Typeface> tf = ds.getTypeface();
        if (tf != nullptr) {
            style = tf->getStyle();
        }
        style |= mStyle;

        if (!mFamilyName.empty()) {
            styledTypeface = Typeface::create(mFamilyName, style);
        } else if (tf == nullptr) {
            styledTypeface = Typeface::defaultFromStyle(style);
        } else {
            styledTypeface = Typeface::create(tf.get(), style);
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
