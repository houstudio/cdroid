#ifndef __LINE_HEIGHT_SPAN_H__
#define __LINE_HEIGHT_SPAN_H__
#include <core/cdroidefs.h>
#include <core/parcel.h>
#include <text/textutils.h>
#include <text/parcelablespan.h>
#include <text/paint.h>
#include <text/textpaint.h>
#include <cmath>
#include <stdexcept>
#include <string>
namespace cdroid {

class CDROID_PUBLIC_API LineHeightSpan : public ParagraphStyle {
public:
    class WithDensity;
    class Standard;
    virtual void chooseHeight(CharSequence* text, int start, int end,
            int spanstartv, int lineHeight, Paint::FontMetricsInt& fm) const {}
};

class CDROID_PUBLIC_API LineHeightSpan::WithDensity : public LineHeightSpan {
public:
    virtual void chooseHeight(CharSequence* text, int start, int end,
            int spanstartv, int lineHeight,
            Paint::FontMetricsInt& fm, TextPaint* paint) const {}
};

// android-36 LineHeightSpan.Standard: scales ascent/descent so that
// descent - ascent == height (ratio-anchored on descent; no-op when the
// original height is not positive).
class CDROID_PUBLIC_API LineHeightSpan::Standard : public LineHeightSpan {
public:
    // android-36 Preconditions.checkArgument(height > 0, "Height: %d must be positive", height)
    explicit Standard(int height) {
        if (height <= 0) {
            throw std::invalid_argument(
                "Height: " + std::to_string(height) + " must be positive");
        }
        mHeight = height;
    }
    // android-36 LineHeightSpan.Standard.java:52-90 — parcel face.
    explicit Standard(Parcel& src) { mHeight = src.readInt(); }
    int getSpanTypeId() const { return TextUtils::LINE_HEIGHT_SPAN; }
    int describeContents() const { return 0; }
    void writeToParcel(Parcel& dest, int flags) const { dest.writeInt(mHeight); }
    int getHeight() const { return mHeight; }
    void chooseHeight(CharSequence* text, int start, int end,
            int spanstartv, int lineHeight, Paint::FontMetricsInt& fm) const override {
        const int originHeight = fm.descent - fm.ascent;
        // If original height is not positive, do nothing.
        if (originHeight <= 0) {
            return;
        }
        const float ratio = mHeight * 1.0f / originHeight;
        // Java Math.round(float) is floor(x + 0.5) — the port idiom
        // (staticlayout.cc:587); std::round differs on negative halves.
        fm.descent = (int) std::floor(fm.descent * ratio + 0.5f);
        fm.ascent = fm.descent - mHeight;
    }
    Standard* clone() const override { return new Standard(*this); }
private:
    int mHeight;
};

} /* end namespace */
#endif /* __LINE_HEIGHT_SPAN_H__ */
