#include <core/canvas.h>
#include <drawable/drawable.h>
#include <text/style/leadingmarginspan.h>
#include <text/spannablestring.h>
#include <text/layout.h>
namespace cdroid {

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
