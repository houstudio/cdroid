#ifndef __TEXT_APPEARANCE_SPAN_H__
#define __TEXT_APPEARANCE_SPAN_H__
#include <core/cdroidefs.h>
#include <core/parcel.h>
#include <string>
#include <text/style/metricaffectingspan.h>
#include <text/textutils.h>
#include <drawable/colorstatelist.h>
namespace cdroid {

/*android-36 TextAppearanceSpan — value-ctor surface. The AttributeSet/
  resource-style ctors (TextAppearance theme resolution) are deferred: the
  port lacks the internal R.styleable.TextAppearance plumbing; the shadow /
  weight / locales / elegant-height / letter-spacing / font-feature arms are
  unreachable through this ctor (they stay at their AOSP defaults, and the
  corresponding update branches are therefore not emitted).*/
class CDROID_PUBLIC_API TextAppearanceSpan : public MetricAffectingSpan {
public:
    TextAppearanceSpan(const std::string& family, int style, int size,
                       ColorStateList* textColor, ColorStateList* textColorLink)
        : mFamilyName(family), mStyle(style), mTextSize(size),
          mTextColor(textColor), mTextColorLink(textColorLink) {}

    const std::string& getFamily() const { return mFamilyName; }
    int getTextStyle() const { return mStyle; }   // android-36:381
    int getTextSize() const { return mTextSize; }
    ColorStateList* getTextColor() const { return mTextColor; }
    ColorStateList* getTextColorLink() const { return mTextColorLink; }

    // android-36 TextAppearanceSpan.java:236-258/305-343 — parcel face over
    // the value-ctor fields only: family/style/size then AOSP's null/non-null
    // marker per ColorStateList (java:314-325). DEFERRED: the ColorStateList
    // payloads themselves (the port's lists are borrowed pointers with no
    // parcel surface, and the AOSP typeface/font-weight/shadow/letter-spacing
    // arms belong to the deferred AttributeSet ctors) — a non-null list
    // round-trips its marker as null.
    explicit TextAppearanceSpan(Parcel& src)
            : mFamilyName(src.readString()), mStyle(src.readInt()),
              mTextSize(src.readInt()), mTextColor(nullptr), mTextColorLink(nullptr) {
        (void) src.readInt();   // mTextColor marker — list payload deferred
        (void) src.readInt();   // mTextColorLink marker — list payload deferred
    }
    int getSpanTypeId() const { return TextUtils::TEXT_APPEARANCE_SPAN; }
    int describeContents() const { return 0; }
    void writeToParcel(Parcel& dest, int flags) const {
        // TextAppearanceSpan.java:310-313.
        dest.writeString(mFamilyName);
        dest.writeInt(mStyle);
        dest.writeInt(mTextSize);
        dest.writeInt(mTextColor ? 1 : 0);
        dest.writeInt(mTextColorLink ? 1 : 0);
    }

    void updateDrawState(TextPaint& ds) const override;
    void updateMeasureState(TextPaint& ds) const override;
    TextAppearanceSpan* clone() const override { return new TextAppearanceSpan(*this); }
private:
    std::string mFamilyName;
    int mStyle;
    int mTextSize;
    ColorStateList* mTextColor;       // borrowed
    ColorStateList* mTextColorLink;   // borrowed
};

} /* end namespace */
#endif /* __TEXT_APPEARANCE_SPAN_H__ */
