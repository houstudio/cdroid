#ifndef __TEXT_APPEARANCE_SPAN_H__
#define __TEXT_APPEARANCE_SPAN_H__
#include <core/cdroidefs.h>
#include <string>
#include <text/style/metricaffectingspan.h>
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
