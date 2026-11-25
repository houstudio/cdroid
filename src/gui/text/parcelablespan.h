#ifndef __PARCELABLE_SPAN_H__
#define __PARCELABLE_SPAN_H__
#include <core/cdroidefs.h>
#include <cstdint>
#include <cstddef>
#include <string>
#include <vector>
#include <core/predicate.h>
namespace cdroid{

class Paint;
class TextPaint;
class CharacterStylePassthrough;

class CDROID_PUBLIC_API ParcelableSpan {
public:
    virtual ~ParcelableSpan() = default;
    // Deep copy used when a Spanned carrying OWNED spans is copied/sliced
    // (see SpannableStringInternal). NON-pure: the root is directly instantiated
    // (Selection markers do `new ParcelableSpan()`), so it returns nullptr by
    // default. Concrete owned value-spans override this covariantly, returning
    // their own type; the copy path asserts non-null to catch a forgotten
    // override. NoCopySpan/borrowed spans inherit the default and are never
    // cloned (they are skipped on copy, matching Android's ignoreNoCopySpan).
    virtual ParcelableSpan* clone() const { return nullptr; }
};

// NOTE: CharSequence (and the std::string/CharSequence operator+ overloads)
// used to live here but now has its own header: <text/charsequence.h>. That
// header includes this one (CharSequence derives ParcelableSpan); the reverse
// include would be circular.

class CDROID_PUBLIC_API ParagraphStyle : public ParcelableSpan {
public:
    virtual ~ParagraphStyle() = default;
};

/*Virtual ParcelableSpan inheritance throughout: MetricAffectingSpan joins
  CharacterStyle (already a virtual ParcelableSpan base) with UpdateLayout, and
  the shared virtual base keeps exactly one ParcelableSpan subobject — a
  non-virtual chain here would make dynamic_cast<ParcelableSpan*> ambiguous
  (every span is stored as ParcelableSpan*).*/
class CDROID_PUBLIC_API UpdateAppearance : virtual public ParcelableSpan {
public:
    virtual ~UpdateAppearance() = default;
};

class CDROID_PUBLIC_API UpdateLayout : virtual public UpdateAppearance {
public:
    virtual ~UpdateLayout() = default;
};

class CDROID_PUBLIC_API CharacterStyle : virtual public ParcelableSpan {
public:
    virtual ~CharacterStyle() = default;
    virtual void updateDrawState(TextPaint& paint) const {}

    static CharacterStyle* wrap(CharacterStyle* cs);

    virtual CharacterStyle* getUnderlying() const {
        return const_cast<CharacterStyle*>(this);
    }
};

/*android-36 SuggestionSpan (value surface; the Context/style init and the
  parcel ctor are deferred). hashCode is seeded by SystemClock.uptimeMillis
  exactly like AOSP's hashCodeInternal, so two identical-args spans hash
  differently and equals() is hashCode-based — ported verbatim.*/
class Locale;
class CDROID_PUBLIC_API SuggestionSpan : public CharacterStyle {
public:
    static constexpr int FLAG_EASY_CORRECT  = 0x0001;
    static constexpr int FLAG_MISSPELLED    = 0x0002;
    static constexpr int FLAG_AUTO_CORRECTION = 0x0004;
    static constexpr int FLAG_GRAMMAR_ERROR = 0x0008;
    static constexpr int SUGGESTIONS_MAX_SIZE = 5;

    SuggestionSpan(const Locale& locale, const std::vector<std::string>& suggestions, int flags);

    const std::vector<std::string>& getSuggestions() const { return mSuggestions; }
    int getFlags() const { return mFlags; }
    void setFlags(int flags) { mFlags = flags; }   // android-36:337
    const std::string& getLocale() const { return mLocaleStringForCompatibility; }
    Locale getLocaleObject() const;                // android-36:317
    int hashCode() const { return mHashCode; }
    bool equals(const SuggestionSpan& o) const { return o.hashCode() == mHashCode; }

    void updateDrawState(TextPaint& tp) const override;
    SuggestionSpan* clone() const override { return new SuggestionSpan(*this); }
private:
    std::vector<std::string> mSuggestions;
    std::string mLocaleStringForCompatibility;
    std::string mLanguageTag;
    int mFlags;
    int mHashCode;
    float mEasyCorrectUnderlineThickness = 0.f;
    int mEasyCorrectUnderlineColor = 0;
    float mMisspelledUnderlineThickness = 0.f;
    int mMisspelledUnderlineColor = 0;
    float mAutoCorrectionUnderlineThickness = 0.f;
    int mAutoCorrectionUnderlineColor = 0;
    float mGrammarErrorUnderlineThickness = 0.f;
    int mGrammarErrorUnderlineColor = 0;
};

class CDROID_PUBLIC_API SpellCheckSpan : public ParcelableSpan {
public:
    virtual ~SpellCheckSpan() = default;
};

class CDROID_PUBLIC_API CharacterStylePassthrough : public CharacterStyle {
public:
    explicit CharacterStylePassthrough(CharacterStyle* cs) : mStyle(cs) {}
    void updateDrawState(TextPaint& paint) const override {
        if (mStyle) mStyle->updateDrawState(paint);
    }
    CharacterStyle* getUnderlying() const override {
        return mStyle ? mStyle->getUnderlying() : nullptr;
    }
    // mStyle is BORROWED (owned elsewhere, e.g. by CharacterStyle::wrap caller);
    // the copy shallow-copies the pointer, preserving the borrow — it must NOT
    // transfer or clone mStyle's ownership.
    CharacterStylePassthrough* clone() const override { return new CharacterStylePassthrough(*this); }
private:
    CharacterStyle* mStyle;
};

class CDROID_PUBLIC_API NoCopySpan:virtual public ParcelableSpan{
};

// Defined in text/style/metricaffectingspan.cc: the AOSP wrap has two arms
// (android-36 CharacterStyle.wrap) — a MetricAffectingSpan is wrapped in a
// MetricAffectingSpan passthrough, anything else (including null) in a plain
// Passthrough — so the definition needs both passthrough types.
// AOSP note: wrap(null) returns a NON-null wrapper (Passthrough(null)).

using SpanFilter=Predicate<const ParcelableSpan*>;

template<typename T>
SpanFilter make_span_filter() {
    return SpanFilter([](const ParcelableSpan* o) -> bool {
        return dynamic_cast<const T*>(o) != nullptr;
    });
}

}/*endof namespace*/
#endif/*__PARCELABLE_SPAN_H__*/
