#ifndef __LINE_BACKGROUND_SPAN_H__
#define __LINE_BACKGROUND_SPAN_H__
#include <core/cdroidefs.h>
#include <core/parcel.h>
#include <text/textutils.h>
#include <text/parcelablespan.h>
namespace cdroid {

class Canvas;
class Paint;

class CDROID_PUBLIC_API LineBackgroundSpan : public ParagraphStyle {
public:
    class Standard;
    virtual int getLineBackground() const { return 0; }
    virtual void drawBackground(Canvas& canvas,const Paint& paint, int left, int right, int top, int baseline,
            int bottom, CharSequence* text, int start, int end, int lineNumber) const {
        const int color = getLineBackground();
        if (color == 0) return;
        canvas.save();
        canvas.set_color(color);
        canvas.rectangle(left, top, right - left, bottom - top);
        canvas.fill();
        canvas.restore();
    }
};

// android-36 LineBackgroundSpan.Standard: fills [left, right] x [top, bottom]
// with the span color over the whole line.
class CDROID_PUBLIC_API LineBackgroundSpan::Standard : public LineBackgroundSpan {
public:
    explicit Standard(int color) : mColor(color) {}
    // android-36 LineBackgroundSpan.Standard.java:41-71 — parcel face.
    explicit Standard(Parcel& src) : mColor(src.readInt()) {}
    int getSpanTypeId() const { return TextUtils::LINE_BACKGROUND_SPAN; }
    int describeContents() const { return 0; }
    void writeToParcel(Parcel& dest, int flags) const { dest.writeInt(mColor); }
    int getColor() const { return mColor; }
    int getLineBackground() const override { return mColor; }
    Standard* clone() const override { return new Standard(*this); }
private:
    int mColor;
};

} /* end namespace */
#endif /* __LINE_BACKGROUND_SPAN_H__ */
