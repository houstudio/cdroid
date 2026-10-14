#ifndef __PARCELABLE_SPAN_H__
#define __PARCELABLE_SPAN_H__
#include <cstdint>
#include <cstddef>
#include <string>
#include <vector>
#include <core/predicate.h>
namespace cdroid{

class Paint;
class TextPaint;
class CharacterStylePassthrough;

class ParcelableSpan {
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

class ParagraphStyle : public ParcelableSpan {
public:
    virtual ~ParagraphStyle() = default;
};

/*Virtual ParcelableSpan inheritance throughout: MetricAffectingSpan joins
  CharacterStyle (already a virtual ParcelableSpan base) with UpdateLayout, and
  the shared virtual base keeps exactly one ParcelableSpan subobject — a
  non-virtual chain here would make dynamic_cast<ParcelableSpan*> ambiguous
  (every span is stored as ParcelableSpan*).*/
class UpdateAppearance : virtual public ParcelableSpan {
public:
    virtual ~UpdateAppearance() = default;
};

class UpdateLayout : virtual public UpdateAppearance {
public:
    virtual ~UpdateLayout() = default;
};

class CharacterStyle : virtual public ParcelableSpan {
public:
    virtual ~CharacterStyle() = default;
    virtual void updateDrawState(TextPaint& paint) const {}

    static CharacterStyle* wrap(CharacterStyle* cs);

    virtual CharacterStyle* getUnderlying() const {
        return const_cast<CharacterStyle*>(this);
    }
};

class SuggestionSpan : public CharacterStyle {
public:
    virtual ~SuggestionSpan() = default;
    void updateDrawState(TextPaint& paint) const override {}
    SuggestionSpan* clone() const override { return new SuggestionSpan(*this); }
};

class SpellCheckSpan : public ParcelableSpan {
public:
    virtual ~SpellCheckSpan() = default;
};

class CharacterStylePassthrough : public CharacterStyle {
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

class NoCopySpan:virtual public ParcelableSpan{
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
