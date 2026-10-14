#ifndef __SUGGESTION_RANGE_SPAN_H__
#define __SUGGESTION_RANGE_SPAN_H__
#include <text/parcelablespan.h>
#include <text/textpaint.h>
namespace cdroid {

/*android-36 android.text.style.SuggestionRangeSpan — a CharacterStyle that
  paints a suggestion background (bgColor) over its range (parcel surface
  deferred; see parcelablespan.h).*/
class SuggestionRangeSpan : public CharacterStyle {
public:
    SuggestionRangeSpan() : mBackgroundColor(0) {}

    void setBackgroundColor(int backgroundColor) { mBackgroundColor = backgroundColor; }
    int getBackgroundColor() const { return mBackgroundColor; }

    void updateDrawState(TextPaint& tp) const override {
        tp.bgColor = mBackgroundColor;
    }
    SuggestionRangeSpan* clone() const override { return new SuggestionRangeSpan(*this); }
private:
    int mBackgroundColor;
};

} /* end namespace */
#endif /* __SUGGESTION_RANGE_SPAN_H__ */
