// Port of AOSP CTS ReplacementSpanTest (android-16) — the base-class hooks
// are no-ops (updateMeasureState/updateDrawState), plus the android-36
// accessibility content-description surface — and, in this sub-wave,
// ImageSpanTest + DynamicDrawableSpanTest (android-16).
//
//  - ImageSpan: ctor surface, getSource, getDrawable-returns-the-borrowed-
//    drawable. The CTS resources (R.drawable.pass) do not exist in the
//    port's paks, so the CTS-loaded drawable is adapted to a programmatic
//    ColorDrawable and the resId-ctor lines use the framework's android.R
//    analog id (R::drawable::bottom_bar; construction only stores id+context).
//  - DynamicDrawableSpan: ctor/getVerticalAlignment, getSize font-metrics
//    math (ascent=top=-bounds.height, descent=bottom=0, leading untouched),
//    draw smokes, and the ALIGN_CENTER band layout of testCenterAligned —
//    the surface is pre-filled red exactly like AOSP canvas.drawColor and a
//    ColorDrawable fills the centered band.
//
// Framework surface absent from the port (frameworkGaps): the ImageSpan
// Bitmap and Uri ctor families, and the null-context guard in getDrawable.
//
// AOSP passes a null TextPaint to the update hooks; the port takes
// TextPaint& (a reference) — a real paint is passed instead, which is
// behaviorally identical because the base hooks are no-ops. The same
// substitution (a real Canvas/Paint for AOSP's nulls) applies to
// DynamicDrawableSpan.getSize/draw, so the AOSP null-canvas NPE case
// (testDrawNullCanvas) is not representable and is skipped by omission.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <core/canvas.h>
#include <text/paint.h>
#include <drawable/colordrawable.h>
#include <text/spannablestring.h>
#include <text/style/replacementspan.h>
#include <widget/R.h>

using namespace cdroid;

namespace {

class MockReplacementSpan : public ReplacementSpan {
public:
    void draw(Canvas& canvas, const CharSequence* text, int start, int end,
            float x, int top, int y, int bottom, const Paint& paint) const override {}
    int getSize(const Paint& paint, const CharSequence* text, int start,
            int end, Paint::FontMetricsInt* fm) const override { return 0; }
};

// Port of testUpdateMeasureState.
TEST(ReplacementSpansCts, UpdateMeasureState) {
    MockReplacementSpan replacementSpan;
    TextPaint paint;
    replacementSpan.updateMeasureState(paint);
}

// Port of testUpdateDrawState.
TEST(ReplacementSpansCts, UpdateDrawState) {
    MockReplacementSpan replacementSpan;
    TextPaint paint;
    replacementSpan.updateDrawState(paint);
}

// Port of testContentDescription.
TEST(ReplacementSpansCts, ContentDescription) {
    const std::string testContentDescription = "testContentDescription";
    MockReplacementSpan replacementSpan;

    replacementSpan.setContentDescription(testContentDescription);

    ASSERT_EQ(testContentDescription, replacementSpan.getContentDescription());
}

// ---- ImageSpan (AOSP ImageSpanTest) ----

// Port of testConstructor.
TEST(ReplacementSpansCts, ImageSpanConstructor) {
    // AOSP builds a Bitmap from a raw int[] and loads R.drawable.pass; the
    // port has no Bitmap (that role is Cairo::ImageSurface, and ImageSpan
    // has no such ctors — frameworkGaps) and no CTS resources, so the
    // drawable-based lines run against a programmatic ColorDrawable.
    ColorDrawable drawable(Color::GREEN);
    App& context = App::getInstance();
    (void) context;

    ImageSpan a(&drawable);
    (void) a;
    ImageSpan b(&drawable, DynamicDrawableSpan::ALIGN_BOTTOM);
    (void) b;
    ImageSpan c(&drawable, DynamicDrawableSpan::ALIGN_BASELINE);
    (void) c;

    // AOSP ImageSpan(Bitmap)/ImageSpan(Context, Bitmap[, alignment]) lines:
    // no Bitmap ctors on the port — frameworkGaps.

    ImageSpan d(&drawable, "cts test.");
    (void) d;
    ImageSpan e(&drawable, "cts test.", DynamicDrawableSpan::ALIGN_BOTTOM);
    (void) e;
    ImageSpan f(&drawable, "cts test.", DynamicDrawableSpan::ALIGN_BASELINE);
    (void) f;

    // AOSP ImageSpan(Context, Uri.parse("content://user/a/b")[, alignment])
    // lines: no Uri ctor on the port — frameworkGaps.

    // The resId ctor: AOSP passes R.drawable.pass (a real resource in the
    // CTS app); construction only stores context+id, so the framework's
    // android.R analog id stands in for it.
    ImageSpan g(&context, R::drawable::bottom_bar);
    (void) g;
    ImageSpan h(&context, R::drawable::bottom_bar, DynamicDrawableSpan::ALIGN_BOTTOM);
    (void) h;
    ImageSpan i(&context, R::drawable::bottom_bar, DynamicDrawableSpan::ALIGN_BASELINE);
    (void) i;

    // AOSP null-stress tail. A Java-null String source is not representable
    // through const std::string& — the port's documented null-source analog
    // (the empty string, replacementspan.h mSource note) is passed instead.
    // The two ImageSpan(Bitmap) null lines are dropped with the Bitmap ctors.
    ImageSpan j((Drawable*) nullptr);
    (void) j;
    ImageSpan k((Drawable*) nullptr, std::string());
    (void) k;
    ImageSpan l((Context*) nullptr, -1);
    (void) l;
    ImageSpan m((Drawable*) nullptr, -1);
    (void) m;
    ImageSpan n((Drawable*) nullptr, std::string(), -1);
    (void) n;
    ImageSpan o((Context*) nullptr, -1, -1);
    (void) o;
}

// Port of testGetSource.
TEST(ReplacementSpansCts, ImageSpanGetSource) {
    ColorDrawable drawable(Color::GREEN);

    ImageSpan imageSpan(&drawable);
    // AOSP assertNull: the port models the Java-null source as the empty
    // string (replacementspan.h mSource note).
    ASSERT_TRUE(imageSpan.getSource().empty());

    const std::string source = "cts test.";
    ImageSpan withSource(&drawable, source);
    ASSERT_EQ(source, withSource.getSource());

    // AOSP's third arm — new ImageSpan(context, Uri.parse(source)) keeps
    // getSource() == source — has no port surface (no Uri ctor, frameworkGaps).
}

// Port of testGetDrawable.
TEST(ReplacementSpansCts, ImageSpanGetDrawable) {
    ColorDrawable drawable(Color::GREEN);

    ImageSpan imageSpan(&drawable);
    // The span borrows the drawable; getDrawable hands the same one back.
    ASSERT_EQ(&drawable, imageSpan.getDrawable());

    // AOSP's second arm — new ImageSpan(context, R.drawable.pass), then a
    // pixel-equality check of the span-loaded bitmap against a direct load —
    // needs the CTS resource, which does not exist in the port's paks; the
    // resId-load path of ImageSpan::getDrawable stays unexercised (omitted).
    // AOSP's Uri arm ("unknown uri." -> null): no Uri ctor (frameworkGaps).
    // AOSP's (Context null, -1) -> null arm: ported — getDrawable gained the
    // AOSP-style null-context guard in this wave.
    ImageSpan nullContextSpan((Context*) nullptr, -1);
    ASSERT_EQ(nullptr, nullContextSpan.getDrawable());
}

// ---- DynamicDrawableSpan (AOSP DynamicDrawableSpanTest) ----

static const int DRAWABLE_SIZE = 50;  // AOSP DynamicDrawableSpanTest.DRAWABLE_SIZE

// AOSP MyDynamicDrawableSpan: loads R.drawable.scenery and bounds it to
// DRAWABLE_SIZE; adapted to a programmatic ColorDrawable (blue, so it is
// distinguishable from testCenterAligned's red backdrop).
class MyDynamicDrawableSpan : public DynamicDrawableSpan {
public:
    MyDynamicDrawableSpan() : MyDynamicDrawableSpan(ALIGN_BOTTOM) {}
    explicit MyDynamicDrawableSpan(int verticalAlignment)
        : DynamicDrawableSpan(verticalAlignment), mDrawable(Color::BLUE) {
        mDrawable.setBounds(0, 0, DRAWABLE_SIZE, DRAWABLE_SIZE);
    }
    Drawable* getDrawable() const override { return &mDrawable; }
private:
    // mutable: the base models getDrawable() const handing out a usable
    // drawable via its own `mutable Drawable* mDrawable` (replacementspan.h).
    mutable ColorDrawable mDrawable;
};

// Port of testConstructor.
TEST(ReplacementSpansCts, DynamicDrawableSpanConstructor) {
    const MyDynamicDrawableSpan d;
    ASSERT_EQ(DynamicDrawableSpan::ALIGN_BOTTOM, d.getVerticalAlignment());

    const MyDynamicDrawableSpan baseline(DynamicDrawableSpan::ALIGN_BASELINE);
    ASSERT_EQ(DynamicDrawableSpan::ALIGN_BASELINE, baseline.getVerticalAlignment());

    const MyDynamicDrawableSpan bottom(DynamicDrawableSpan::ALIGN_BOTTOM);
    ASSERT_EQ(DynamicDrawableSpan::ALIGN_BOTTOM, bottom.getVerticalAlignment());

    const MyDynamicDrawableSpan center(DynamicDrawableSpan::ALIGN_CENTER);
    ASSERT_EQ(DynamicDrawableSpan::ALIGN_CENTER, center.getVerticalAlignment());
}

// Port of testGetSize. AOSP passes a null paint; the port takes const Paint&
// (it is unused by the inherited impl) — a real paint is passed.
TEST(ReplacementSpansCts, DynamicDrawableSpanGetSize) {
    const MyDynamicDrawableSpan dynamicDrawableSpan;
    Paint paint;
    Paint::FontMetricsInt fm{0, 0, 0, 0, 0};

    ASSERT_EQ(0, fm.ascent);
    ASSERT_EQ(0, fm.bottom);
    ASSERT_EQ(0, fm.descent);
    ASSERT_EQ(0, fm.leading);
    ASSERT_EQ(0, fm.top);

    const Rect rect = dynamicDrawableSpan.getDrawable()->getBounds();
    ASSERT_EQ(rect.right(), dynamicDrawableSpan.getSize(paint, nullptr, 0, 0, &fm));

    ASSERT_EQ(-rect.bottom(), fm.ascent);
    ASSERT_EQ(0, fm.bottom);
    ASSERT_EQ(0, fm.descent);
    ASSERT_EQ(0, fm.leading);
    ASSERT_EQ(-rect.bottom(), fm.top);

    ASSERT_EQ(rect.right(), dynamicDrawableSpan.getSize(paint, nullptr, 0, 0, nullptr));
}

// Port of testDraw (smoke; AOSP draws on a bare new Canvas() with null
// text/paint — the port needs a surface for the canvas and a real paint).
TEST(ReplacementSpansCts, DynamicDrawableSpanDraw) {
    const MyDynamicDrawableSpan dynamicDrawableSpan;
    Canvas canvas(64, 64);
    Paint paint;
    dynamicDrawableSpan.draw(canvas, nullptr, 0, 0, 1.0f, 0, 0, 1, paint);
}

// AOSP testDrawNullCanvas expects a NullPointerException for the null
// canvas; the port's draw takes Canvas& (a reference), so the null call is
// not representable — skipped by omission.

// Port of testCenterAligned (AOSP Bitmap.getColor pixel checks -> direct
// ARGB32 surface reads; a ColorDrawable fills the center band instead of
// the scenery photo, blue against the red backdrop).
TEST(ReplacementSpansCts, DynamicDrawableSpanCenterAligned) {
    const MyDynamicDrawableSpan dynamicDrawableSpan(DynamicDrawableSpan::ALIGN_CENTER);
    const int padding = 10;
    const int top = 10;
    const int bottom = top + DRAWABLE_SIZE + padding;

    auto surface = Cairo::ImageSurface::create(Cairo::Surface::Format::ARGB32,
                                               DRAWABLE_SIZE, bottom);
    Canvas canvas(surface);
    // AOSP: canvas.drawColor(Color.RED).
    canvas.set_color(Color::RED);
    canvas.paint();

    Paint paint;
    dynamicDrawableSpan.draw(canvas, nullptr /* text */, 0 /* start */, 0 /* end */,
                             0.f /* x */, top, 0 /* y */, bottom, paint);
    surface->flush();

    auto pixelAt = [&surface](int x, int y) -> uint32_t {
        const auto* row = surface->get_data() + (size_t) y * surface->get_stride();
        return *(const uint32_t*) (row + (size_t) x * 4);
    };
    // Top should be completely red.
    for (int i = 0; i < top + padding / 2; i++) {
        ASSERT_EQ((uint32_t) Color::RED, pixelAt(0, i)) << "row " << i;
    }
    // Center should have been filled with drawable.
    for (int i = 0; i < DRAWABLE_SIZE; i++) {
        ASSERT_NE((uint32_t) Color::RED, pixelAt(0, top + i + padding / 2)) << "row " << i;
    }
    // Bottom should be also red.
    for (int i = 0; i < padding / 2; i++) {
        ASSERT_EQ((uint32_t) Color::RED,
                  pixelAt(0, top + i + DRAWABLE_SIZE + padding / 2)) << "row " << i;
    }
}

// Not covered by the android-16 CTS: the load-bearing wall of the
// SpannableString deep-copy path is ImageSpan::clone() (shallow copy of the
// borrowed drawable, mSource and the alignment carried through) — exercised
// per the exemplar follow-up convention (paragraphmarginspans_cts_tests.cc).
TEST(ReplacementSpansCts, CloneThroughCopyImageSpan) {
    SpannableString src(std::u16string(u"hello"));
    ColorDrawable drawable(Color::GREEN);
    ImageSpan* span = new ImageSpan(&drawable, "img.png", DynamicDrawableSpan::ALIGN_BASELINE);
    src.setSpan(span, 0, 5, Spanned::SPAN_EXCLUSIVE_EXCLUSIVE);
    SpannableString copy(&src, false);
    const auto spans = copy.getSpans(0, 5, make_span_filter<ImageSpan>());
    ASSERT_EQ(1u, spans.size());
    const auto* cloned = dynamic_cast<const ImageSpan*>(spans[0]);
    ASSERT_NE(nullptr, cloned);
    ASSERT_EQ("img.png", cloned->getSource());
    ASSERT_EQ(DynamicDrawableSpan::ALIGN_BASELINE, cloned->getVerticalAlignment());
    // The clone shares the borrowed drawable (replacementspan.h: shallow copy
    // matches Android's drawable-shared-across-copies behavior).
    ASSERT_EQ(&drawable, cloned->getDrawable());
}

}  // namespace
