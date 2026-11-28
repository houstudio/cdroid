#ifndef __LEADING_MARGIN_SPAN_H__
#define __LEADING_MARGIN_SPAN_H__
#include <core/cdroidefs.h>
#include <text/parcelablespan.h>
#include <text/paint.h>
#include <cairomm/surface.h>
namespace cdroid {

class Canvas;
class Layout;
class CharSequence;
class Drawable;
class Parcel;
class CDROID_PUBLIC_API LeadingMarginSpan : public ParagraphStyle {
public:
    class Standard;
    virtual int getLeadingMargin(bool first) const { return 0; };
    virtual void drawLeadingMargin(Canvas& c, Paint& p, int x, int dir, int top, int baseline, int bottom,
            CharSequence* text, int start, int end, bool first, Layout* layout) const {}
};

class CDROID_PUBLIC_API LeadingMarginSpan2 : public LeadingMarginSpan {
public:
    virtual int getLeadingMarginLineCount() const { return 0; }
};

// android-36 LeadingMarginSpan.Standard: fixed first-line / rest margins.
class CDROID_PUBLIC_API LeadingMarginSpan::Standard : public LeadingMarginSpan {
public:
    Standard(int first, int rest) : mFirst(first), mRest(rest) {}
    explicit Standard(int every) : mFirst(every), mRest(every) {}
    int getLeadingMargin(bool first) const override { return first ? mFirst : mRest; }
    Standard* clone() const override { return new Standard(*this); }

    /*Parcel face (android-36 LeadingMarginSpan.java:123/133/137/146-148). The
      port's ParcelableSpan root carries no parcel metadata (spans do NOT
      inherit core Parcelable), so the AOSP surface is per-class. Field order
      matches AOSP field-for-field: first, rest.*/
    explicit Standard(Parcel& src);
    int getSpanTypeId() const;             // android-36:133 TextUtils::LEADING_MARGIN_SPAN
    int describeContents() const;          // android-36:137
    void writeToParcel(Parcel& dest, int flags) const;   // android-36:146 (first, rest)
private:
    int mFirst;
    int mRest;
};

class CDROID_PUBLIC_API BulletSpan : public LeadingMarginSpan {
public:
    BulletSpan() : mGapWidth(6), mBulletRadius(3), mColor(0xff000000), mWantColor(false) {}
    explicit BulletSpan(int gapWidth) : mGapWidth(gapWidth), mBulletRadius(3), mColor(0xff000000), mWantColor(false) {}
    BulletSpan(int gapWidth, int color) : mGapWidth(gapWidth), mBulletRadius(3), mColor(color), mWantColor(true) {}
    // android-36: explicit bullet radius (defaults differ from 36's
    // STANDARD_GAP_WIDTH=2 / STANDARD_BULLET_RADIUS=4 — aligning them would
    // change existing <ul> rendering; tracked as a fidelity deviation).
    BulletSpan(int gapWidth, int color, int bulletRadius)
        : mGapWidth(gapWidth), mBulletRadius(bulletRadius), mColor(color), mWantColor(true) {}

    // android-36:184/193/202/210 pure accessors.
    int getGapWidth() const { return mGapWidth; }
    int getBulletRadius() const { return mBulletRadius; }
    int getColor() const { return mColor; }
    bool getWantColor() const { return mWantColor; }

    int getLeadingMargin(bool first) const override {
        return mGapWidth + mBulletRadius * 2;
    }

    void drawLeadingMargin(Canvas& c, Paint& p, int x, int dir, int top, int baseline, int bottom,
            CharSequence* text, int start, int end, bool first, Layout* layout) const override {
        if (!first) return;
        const int color = mWantColor ? mColor : p.getColor();
        const float cy = (top + bottom) * 0.5f;
        const float cx = x + dir * (mBulletRadius + mGapWidth / 2);
        c.save();
        c.set_color(color);
        c.begin_new_sub_path();
        c.arc(cx, cy, static_cast<double>(mBulletRadius), 0.0, 2.0 * M_PI);
        c.fill();
        c.restore();
    }

    BulletSpan* clone() const override { return new BulletSpan(*this); }

    /*Parcel face (android-36 BulletSpan.java:137-141/151/156/167-171), field
      order matches AOSP field-for-field: gapWidth, wantColor, color,
      bulletRadius (AOSP writes the bool as an int — writeInt(wantColor ? 1
      : 0), readInt() != 0).*/
    explicit BulletSpan(Parcel& src);
    int getSpanTypeId() const;             // android-36:151 TextUtils::BULLET_SPAN
    int describeContents() const;          // android-36:156
    void writeToParcel(Parcel& dest, int flags) const;   // android-36:167

private:
    int mGapWidth;
    int mBulletRadius;
    int mColor;
    bool mWantColor;
};

class CDROID_PUBLIC_API QuoteSpan : public LeadingMarginSpan {
public:
    QuoteSpan() : mColor(0xff000000), mStripeWidth(6), mGapWidth(2) {}
    explicit QuoteSpan(int color) : mColor(color), mStripeWidth(6), mGapWidth(2) {}
    // android-36:109 explicit stripe width and gap.
    QuoteSpan(int color, int stripeWidth, int gapWidth)
        : mColor(color), mStripeWidth(stripeWidth), mGapWidth(gapWidth) {}
    int getColor() const { return mColor; }
    // android-36:173/182 pure accessors.
    int getStripeWidth() const { return mStripeWidth; }
    int getGapWidth() const { return mGapWidth; }

    int getLeadingMargin(bool first) const override {
        return mStripeWidth + mGapWidth;
    }

    void drawLeadingMargin(Canvas& c, Paint& p, int x, int dir, int top, int baseline, int bottom,
            CharSequence* text, int start, int end, bool first, Layout* layout) const override {
        const int color = mColor != 0 ? mColor : p.getColor();
        c.save();
        c.set_color(color);
        if (dir == 1) {
            c.rectangle(x, top, mStripeWidth, bottom - top);
        } else {
            c.rectangle(x - mStripeWidth, top, mStripeWidth, bottom - top);
        }
        c.fill();
        c.restore();
    }

    QuoteSpan* clone() const override { return new QuoteSpan(*this); }

    /*Parcel face (android-36 QuoteSpan.java:119-122/134/139/152-155), field
      order matches AOSP field-for-field: color, stripeWidth, gapWidth.*/
    explicit QuoteSpan(Parcel& src);
    int getSpanTypeId() const;             // android-36:134 TextUtils::QUOTE_SPAN
    int describeContents() const;          // android-36:139
    void writeToParcel(Parcel& dest, int flags) const;   // android-36:152

private:
    int mColor;
    int mStripeWidth;
    int mGapWidth;
};

/*android-36 DrawableMarginSpan / IconMarginSpan implement LeadingMarginSpan
  AND LineHeightSpan in Java. The port's ParagraphStyle base is NOT virtually
  inherited, so a span deriving two span interfaces would carry two
  ParcelableSpan subobjects and make the setSpan(ParcelableSpan*) conversion
  ambiguous. They therefore derive LeadingMarginSpan only and expose
  chooseHeight() directly (same signature as LineHeightSpan's); direct calls
  (the CTS contract) are unaffected — only Layout's LineHeightSpan dispatch
  does not see them, which is documented as a known seam.
  Long-term fix (queued as a fidelity case, NOT done here): make
  ParagraphStyle inherit ParcelableSpan virtually (as CharacterStyle already
  does) so two-interface spans collapse to one subobject; that is a layout
  change for every span subclass and must not ride a test batch.*/

// android-36 DrawableMarginSpan: margin = drawable intrinsic width + pad.
class CDROID_PUBLIC_API DrawableMarginSpan : public LeadingMarginSpan {
public:
    explicit DrawableMarginSpan(Drawable* drawable);
    DrawableMarginSpan(Drawable* drawable, int pad);
    int getLeadingMargin(bool first) const override;
    Drawable* getDrawable() const { return mDrawable; }
    int getPadding() const { return mPad; }   // android-36:133
    void drawLeadingMargin(Canvas& c, Paint& p, int x, int dir, int top, int baseline, int bottom,
            CharSequence* text, int start, int end, bool first, Layout* layout) const override;
    void chooseHeight(CharSequence* text, int start, int end,
            int istartv, int v, Paint::FontMetricsInt& fm) const;
    DrawableMarginSpan* clone() const override { return new DrawableMarginSpan(*this); }
private:
    Drawable* mDrawable;   // borrowed
    int mPad;
};

// android-36 IconMarginSpan: the port's bitmap role is Cairo::ImageSurface.
class CDROID_PUBLIC_API IconMarginSpan : public LeadingMarginSpan {
public:
    explicit IconMarginSpan(const Cairo::RefPtr<Cairo::ImageSurface>& bitmap);
    IconMarginSpan(const Cairo::RefPtr<Cairo::ImageSurface>& bitmap, int pad);
    int getLeadingMargin(bool first) const override;
    const Cairo::RefPtr<Cairo::ImageSurface>& getBitmap() const { return mBitmap; }
    int getPadding() const { return mPad; }
    void drawLeadingMargin(Canvas& c, Paint& p, int x, int dir, int top, int baseline, int bottom,
            CharSequence* text, int start, int end, bool first, Layout* layout) const override;
    void chooseHeight(CharSequence* text, int start, int end,
            int istartv, int v, Paint::FontMetricsInt& fm) const;
    IconMarginSpan* clone() const override { return new IconMarginSpan(*this); }
private:
    Cairo::RefPtr<Cairo::ImageSurface> mBitmap;
    int mPad;
};

} /* end namespace */
#endif /* __LEADING_MARGIN_SPAN_H__ */
