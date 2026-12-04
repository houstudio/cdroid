#ifndef __SUGGESTION_RANGE_SPAN_H__
#define __SUGGESTION_RANGE_SPAN_H__
#include <core/cdroidefs.h>
#include <text/parcelablespan.h>
#include <text/textpaint.h>
#include <core/parcel.h>
#include <text/textutils.h>
namespace cdroid {

/*android-36 android.text.style.SuggestionRangeSpan — a CharacterStyle that
  paints a suggestion background (bgColor) over its range. The parcel face
  is the per-class set (spans do not inherit the core Parcelable, see
  parcelablespan.h); AOSP's CREATOR stays unported — round-trips go through
  the plain Parcel ctor, matching the no-creator-registry Parcel port.*/
class CDROID_PUBLIC_API SuggestionRangeSpan : public CharacterStyle {
public:
    SuggestionRangeSpan() : mBackgroundColor(0) {}

    /*android-36:40-42 — plain Parcel ctor, no CREATOR in the port.*/
    SuggestionRangeSpan(Parcel& src) : mBackgroundColor(src.readInt()) {}

    void setBackgroundColor(int backgroundColor) { mBackgroundColor = backgroundColor; }
    int getBackgroundColor() const { return mBackgroundColor; }

    /*android-36:57-80 — getSpanTypeId/describeContents/writeToParcel.*/
    int getSpanTypeId() const { return TextUtils::SUGGESTION_RANGE_SPAN; }
    int describeContents() const { return 0; }
    void writeToParcel(Parcel& dest, int flags) const {
        dest.writeInt(mBackgroundColor);
    }

    void updateDrawState(TextPaint& tp) const override {
        tp.bgColor = mBackgroundColor;
    }
    SuggestionRangeSpan* clone() const override { return new SuggestionRangeSpan(*this); }
private:
    int mBackgroundColor;
};

} /* end namespace */
#endif /* __SUGGESTION_RANGE_SPAN_H__ */
