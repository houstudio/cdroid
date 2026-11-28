
#ifndef __CHARACTER_STYLES_H__
#define __CHARACTER_STYLES_H__
#include <core/cdroidefs.h>
#include <core/parcel.h>
#include <string>
#include <text/textpaint.h>
#include <core/typeface.h>
#include <text/style/metricaffectingspan.h>
#include <text/textutils.h>
namespace cdroid{

class CDROID_PUBLIC_API UnderlineSpan : public CharacterStyle {
public:
    void updateDrawState(TextPaint& paint) const override {
        paint.setUnderlineText(true);
    }
    UnderlineSpan* clone() const override { return new UnderlineSpan(*this); }
};

class CDROID_PUBLIC_API StrikethroughSpan : public CharacterStyle {
public:
    StrikethroughSpan() {}
    // android-36 StrikethroughSpan.java:48-75 — parcel face (state-less: the
    // parcel ctor and writeToParcel read/write nothing).
    explicit StrikethroughSpan(Parcel& src) {}
    int getSpanTypeId() const { return TextUtils::STRIKETHROUGH_SPAN; }
    int describeContents() const { return 0; }
    void writeToParcel(Parcel& dest, int flags) const {}

    void updateDrawState(TextPaint& paint) const override {
        paint.setStrikeThruText(true);
    }
    StrikethroughSpan* clone() const override { return new StrikethroughSpan(*this); }
};

class CDROID_PUBLIC_API ForegroundColorSpan : public CharacterStyle {
public:
    explicit ForegroundColorSpan(int color) : mColor(color) {}
    // android-36 ForegroundColorSpan.java:58-86 — parcel face.
    explicit ForegroundColorSpan(Parcel& src) : mColor(src.readInt()) {}
    int getSpanTypeId() const { return TextUtils::FOREGROUND_COLOR_SPAN; }
    int describeContents() const { return 0; }
    void writeToParcel(Parcel& dest, int flags) const { dest.writeInt(mColor); }

    int getForegroundColor() const { return mColor; }

    void updateDrawState(TextPaint& paint) const override {
        paint.setColor(mColor);
    }

    ForegroundColorSpan* clone() const override { return new ForegroundColorSpan(*this); }

private:
    int mColor;
};

class CDROID_PUBLIC_API BackgroundColorSpan : public CharacterStyle {
public:
    explicit BackgroundColorSpan(int color) : mColor(color) {}
    // android-36 BackgroundColorSpan.java:57-85 — parcel face.
    explicit BackgroundColorSpan(Parcel& src) : mColor(src.readInt()) {}
    int getSpanTypeId() const { return TextUtils::BACKGROUND_COLOR_SPAN; }
    int describeContents() const { return 0; }
    void writeToParcel(Parcel& dest, int flags) const { dest.writeInt(mColor); }

    int getBackgroundColor() const { return mColor; }

    void updateDrawState(TextPaint& paint) const override {
        paint.bgColor = mColor;
    }

    BackgroundColorSpan* clone() const override { return new BackgroundColorSpan(*this); }

private:
    int mColor;
};

}/* namespace cdroid */
#endif/*__CHARACTER_STYLES_H__*/
