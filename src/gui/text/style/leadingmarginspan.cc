#include <core/canvas.h>
#include <core/parcel.h>
#include <drawable/drawable.h>
#include <text/style/leadingmarginspan.h>
#include <text/spannablestring.h>
#include <text/layout.h>
#include <text/textutils.h>
namespace cdroid {

// ---- parcel face: LeadingMarginSpan::Standard (android-36
// LeadingMarginSpan.java:123/133/137/146-148) ----
// Bodies live here (not inline in the header) so the header only needs the
// `class Parcel;` forward declaration — core/parcel.h stays out of every
// leadingmarginspan.h includer's closure.

LeadingMarginSpan::Standard::Standard(Parcel& src) {
    mFirst = src.readInt();
    mRest = src.readInt();
}

int LeadingMarginSpan::Standard::getSpanTypeId() const {
    return TextUtils::LEADING_MARGIN_SPAN;
}

int LeadingMarginSpan::Standard::describeContents() const {
    return 0;
}

void LeadingMarginSpan::Standard::writeToParcel(Parcel& dest, int flags) const {
    dest.writeInt(mFirst);
    dest.writeInt(mRest);
}

// ---- parcel face: BulletSpan (android-36 BulletSpan.java:137-141/151/156/
// 167-171) ----
// AOSP reads/writes in the order gapWidth, wantColor, color, bulletRadius —
// deliberately NOT the port's member declaration order, so a mem-initializer
// list would read in the wrong order (members initialize in declaration
// order); the ctor body keeps the AOSP byte order.

BulletSpan::BulletSpan(Parcel& src) {
    mGapWidth = src.readInt();
    mWantColor = src.readInt() != 0;
    mColor = src.readInt();
    mBulletRadius = src.readInt();
}

int BulletSpan::getSpanTypeId() const {
    return TextUtils::BULLET_SPAN;
}

int BulletSpan::describeContents() const {
    return 0;
}

void BulletSpan::writeToParcel(Parcel& dest, int flags) const {
    dest.writeInt(mGapWidth);
    dest.writeInt(mWantColor ? 1 : 0);
    dest.writeInt(mColor);
    dest.writeInt(mBulletRadius);
}

// ---- parcel face: QuoteSpan (android-36 QuoteSpan.java:119-122/134/139/
// 152-155) ----

QuoteSpan::QuoteSpan(Parcel& src) {
    mColor = src.readInt();
    mStripeWidth = src.readInt();
    mGapWidth = src.readInt();
}

int QuoteSpan::getSpanTypeId() const {
    return TextUtils::QUOTE_SPAN;
}

int QuoteSpan::describeContents() const {
    return 0;
}

void QuoteSpan::writeToParcel(Parcel& dest, int flags) const {
    dest.writeInt(mColor);
    dest.writeInt(mStripeWidth);
    dest.writeInt(mGapWidth);
}

DrawableMarginSpan::DrawableMarginSpan(Drawable* drawable)
    : DrawableMarginSpan(drawable, 0) {}

DrawableMarginSpan::DrawableMarginSpan(Drawable* drawable, int pad)
    : mDrawable(drawable), mPad(pad) {}

int DrawableMarginSpan::getLeadingMargin(bool first) const {
    return mDrawable->getIntrinsicWidth() + mPad;
}

void DrawableMarginSpan::drawLeadingMargin(Canvas& c, Paint& p, int x, int dir, int top,
        int baseline, int bottom, CharSequence* text, int start, int end,
        bool first, Layout* layout) const {
    const Spanned* spanned = dynamic_cast<const Spanned*>(text);
    const int st = spanned ? spanned->getSpanStart(this) : start;
    const int ix = (int) x;
    const int itop = layout ? layout->getLineTop(layout->getLineForOffset(st)) : top;
    const int dw = mDrawable->getIntrinsicWidth();
    const int dh = mDrawable->getIntrinsicHeight();
    // Port Drawable::setBounds takes (x, y, width, height) — AOSP's
    // setBounds(ix, itop, ix + dw, itop + dh) is the (l, t, r, b) shape.
    mDrawable->setBounds(ix, itop, dw, dh);
    mDrawable->draw(c);
}

void DrawableMarginSpan::chooseHeight(CharSequence* text, int start, int end,
        int istartv, int v, Paint::FontMetricsInt& fm) const {
    const Spanned* spanned = dynamic_cast<const Spanned*>(text);
    if (spanned && end == spanned->getSpanEnd(this)) {
        const int ht = mDrawable->getIntrinsicHeight();
        int need = ht - (v + fm.descent - fm.ascent - istartv);
        if (need > 0) fm.descent += need;
        need = ht - (v + fm.bottom - fm.top - istartv);
        if (need > 0) fm.bottom += need;
    }
}

IconMarginSpan::IconMarginSpan(const Cairo::RefPtr<Cairo::ImageSurface>& bitmap)
    : IconMarginSpan(bitmap, 0) {}

IconMarginSpan::IconMarginSpan(const Cairo::RefPtr<Cairo::ImageSurface>& bitmap, int pad)
    : mBitmap(bitmap), mPad(pad) {}

int IconMarginSpan::getLeadingMargin(bool first) const {
    return mBitmap->get_width() + mPad;
}

void IconMarginSpan::drawLeadingMargin(Canvas& c, Paint& p, int x, int dir, int top,
        int baseline, int bottom, CharSequence* text, int start, int end,
        bool first, Layout* layout) const {
    const Spanned* spanned = dynamic_cast<const Spanned*>(text);
    const int st = spanned ? spanned->getSpanStart(this) : start;
    const int itop = layout ? layout->getLineTop(layout->getLineForOffset(st)) : top;
    if (dir < 0) {
        x -= mBitmap->get_width();
    }
    const Rect dst = Rect::Make(x, itop, mBitmap->get_width(), mBitmap->get_height());
    c.draw_image(mBitmap, dst, nullptr);
}

void IconMarginSpan::chooseHeight(CharSequence* text, int start, int end,
        int istartv, int v, Paint::FontMetricsInt& fm) const {
    const Spanned* spanned = dynamic_cast<const Spanned*>(text);
    if (spanned && end == spanned->getSpanEnd(this)) {
        const int ht = mBitmap->get_height();
        int need = ht - (v + fm.descent - fm.ascent - istartv);
        if (need > 0) fm.descent += need;
        need = ht - (v + fm.bottom - fm.top - istartv);
        if (need > 0) fm.bottom += need;
    }
}

} /* end namespace */
