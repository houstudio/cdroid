// AOSP CTS drawable test port (ColorDrawableTest.java). The pixel cases (testDraw,
// testSetColorFilter, testSetTint — Bitmap.getPixel via DrawableTestUtils.getPixel) are ported on
// Cairo ImageSurface readback; the XML-inflate case (testInflate parses colordrawable_test.xml via
// Resources/XmlPullParser and CDROID's inflate takes (parser, attrs) with no Resources arg) is NOT
// ported. CDROID's ColorDrawable has NO default constructor — CTS's `new ColorDrawable()`
// (Android default = transparent color 0) maps to ColorDrawable(0). The alpha-modulation arithmetic
// (CTS testAccessAlpha) is reproduced verbatim by CDROID's setAlpha/applyAlpha and passes as-is.
//
// Original: cts/tests/tests/graphics/src/android/graphics/drawable/cts/ColorDrawableTest.java (Apache 2.0)
#include <gtest/gtest.h>
#include <limits.h>
#include <drawable/drawable.h>
#include <drawable/drawables.h>
#include <drawable/colorfilters.h>
#include <core/porterduff.h>
#include <guienvironment.h>

using namespace cdroid;

// Empty fixture — pure logic, no per-case setup. App/Context is provided process-wide by
// GUIEnvironment (see guienvironment.h).
class CtsColorDrawableTest : public testing::Test {};

TEST_F(CtsColorDrawableTest, testConstructors) {
    // CDROID's ColorDrawable has no default (no-arg) constructor — CTS's `new ColorDrawable()` is
    // represented here by ColorDrawable(0) (Android's no-arg default color is transparent == 0).
    ColorDrawable d0(0);
    ColorDrawable d1(1);
    (void)d0;
    (void)d1;
    SUCCEED();
}

TEST_F(CtsColorDrawableTest, testAccessAlpha) {
    // CTS uses `new ColorDrawable()` (transparent, color 0); CDROID uses ColorDrawable(0).
    // CTS reuses one variable via Java reference reassignment; CDROID's ColorDrawable is not
    // generally copy/Move-assignable (Callback + shared state), so each phase uses its own instance.
    {
        ColorDrawable colorDrawable(0);
        EXPECT_EQ(0, colorDrawable.getAlpha());
        colorDrawable.setAlpha(128);
        EXPECT_EQ(0, colorDrawable.getAlpha());
    }
    {
        ColorDrawable colorDrawable(1 << 24);  // 0x01000000
        EXPECT_EQ(1, colorDrawable.getAlpha());
        colorDrawable.setAlpha(128);
        EXPECT_EQ(0, colorDrawable.getAlpha());
        colorDrawable.setAlpha(255);
        EXPECT_EQ(1, colorDrawable.getAlpha());
    }
}

TEST_F(CtsColorDrawableTest, testGetChangingConfigurations) {
    ColorDrawable colorDrawable(0);
    EXPECT_EQ(0, colorDrawable.getChangingConfigurations());

    colorDrawable.setChangingConfigurations(1);
    EXPECT_EQ(1, colorDrawable.getChangingConfigurations());

    colorDrawable.setChangingConfigurations(INT_MIN);
    EXPECT_EQ(INT_MIN, colorDrawable.getChangingConfigurations());

    colorDrawable.setChangingConfigurations(INT_MAX);
    EXPECT_EQ(INT_MAX, colorDrawable.getChangingConfigurations());
}

TEST_F(CtsColorDrawableTest, testGetConstantState) {
    ColorDrawable colorDrawable(0);
    ASSERT_NE(nullptr, colorDrawable.getConstantState());
    EXPECT_EQ(colorDrawable.getChangingConfigurations(),
              colorDrawable.getConstantState()->getChangingConfigurations());
}

TEST_F(CtsColorDrawableTest, testMutate) {
    // Mirrors VectorDrawableTest#testMutate copy-on-write contract. AOSP loads resource-cached
    // instances that share constant state; CDROID has no cached ColorDrawable here, so a sibling
    // sharing state is built via getConstantState()->newDrawable() — the same shared-state
    // relationship AOSP relies on. NOTE: unlike VectorDrawable, ColorDrawable.setAlpha modulates
    // the base color's alpha (androidx 0..255 -> 0..256 mapping), so getAlpha() reads back the
    // modulated value, not the set input; with base color 0xFFFF0000 (baseAlpha 255), input 128
    // reads back as (255 * 128) >> 8 == 127.
    ColorDrawable d1(0xFFFF0000);
    ASSERT_EQ(255, d1.getAlpha());
    ColorDrawable* sibling = dynamic_cast<ColorDrawable*>(d1.getConstantState()->newDrawable());
    ASSERT_NE(nullptr, sibling);
    ASSERT_EQ(255, sibling->getAlpha());  // shares d1's constant state

    // mutate d1; its alpha change must not bleed into the still-shared sibling.
    d1.mutate();
    d1.setAlpha(0);
    EXPECT_EQ(0, d1.getAlpha());
    EXPECT_EQ(255, sibling->getAlpha());

    // mutate sibling; its alpha change must not bleed into d1 either.
    sibling->mutate();
    sibling->setAlpha(128);
    EXPECT_EQ(0, d1.getAlpha());            // d1 keeps its own alpha — sibling's mutate is isolated
    EXPECT_NE(255, sibling->getAlpha());    // sibling's alpha changed from the default (modulated)

    delete sibling;
}

TEST_F(CtsColorDrawableTest, testGetOpacity) {
    {
        ColorDrawable colorDrawable(0);  // transparent
        EXPECT_EQ((int)PixelFormat::TRANSPARENT, colorDrawable.getOpacity());
    }
    {
        ColorDrawable colorDrawable(255 << 24);  // 0xFF000000 opaque
        EXPECT_EQ((int)PixelFormat::OPAQUE, colorDrawable.getOpacity());
    }
    {
        ColorDrawable colorDrawable(1 << 24);  // 0x01000000 translucent (alpha 1)
        EXPECT_EQ((int)PixelFormat::TRANSLUCENT, colorDrawable.getOpacity());
    }
}

TEST_F(CtsColorDrawableTest, testGetColorFilter) {
    // Logic-only half of CTS testGetColorFilter: setting a ColorFilter then retrieving it returns
    // the same instance. (CTS's testSetColorFilter/setTint are pixel-based and ported below.)
    ColorDrawable d(0xFFFFFFFF);
    // ColorFilter is abstract; allocate a concrete PorterDuffColorFilter through a ColorFilter
    // base pointer (RefPtr<ColorFilter> == std::shared_ptr<ColorFilter>).
    RefPtr<ColorFilter> colorFilter(new PorterDuffColorFilter(0x000000, PorterDuff::SRC_OVER));
    d.setColorFilter(colorFilter);

    // RefPtr (shared_ptr) compares by stored pointer; .get() yields the raw ColorFilter*.
    EXPECT_EQ(colorFilter.get(), d.getColorFilter().get());
}

namespace {
/* CTS DrawableTestUtils.getPixel on Cairo: draw into a fresh ARGB32 ImageSurface
 * sized max(1, intrinsic)+offset, read the requested pixel. Bitmap.getPixel
 * returns an UN-premultiplied color, so un-premultiply the surface's
 * premultiplied pixel (identity for the opaque colors the CTS cases use).
 * CDROID's setBounds is (x, y, w, h) — AOSP's (l, t, r, b) at x==y==0 is the
 * same rect. */
int getPixel(Drawable& d, int x, int y) {
    int width = d.getIntrinsicWidth();
    int height = d.getIntrinsicHeight();
    if (width < 1) width = 1;    // Math.max(1, intrinsic) — ColorDrawable has none (-1)
    if (height < 1) height = 1;
    auto bitmap = Cairo::ImageSurface::create(Cairo::Surface::Format::ARGB32, width + x, height + y);
    Canvas canvas(bitmap);
    d.setBounds(x, y, width, height);
    d.draw(canvas);
    bitmap->flush();
    const uint32_t p = *(const uint32_t*)((const uint8_t*)bitmap->get_data()
            + y * bitmap->get_stride() + x * 4);
    const int a = (p >> 24) & 0xFF;
    if (a == 0 || a == 255) return (int)p;
    const int r = (((p >> 16) & 0xFF) * 255 / a) << 16;
    const int g = (((p >>  8) & 0xFF) * 255 / a) <<  8;
    const int b =   ((p        & 0xFF) * 255 / a);
    return (a << 24) | r | g | b;
}
} // namespace

TEST_F(CtsColorDrawableTest, testDraw) {
    // CTS testDraw: a 1x1 white fill lands as a white pixel.
    ColorDrawable d(Color::WHITE);
    EXPECT_EQ((uint32_t)Color::WHITE, (uint32_t)getPixel(d, 0, 0));
}

TEST_F(CtsColorDrawableTest, testSetColorFilter) {
    // CTS testSetColorFilter: the filter repaints the content — black SRC_OVER
    // replaces the white base on the single draw pass (both overloads build the
    // same mColorFilter the paint-riding AOSP path would use).
    ColorDrawable d(Color::WHITE);
    EXPECT_EQ((uint32_t)Color::WHITE, (uint32_t)getPixel(d, 0, 0));

    d.setColorFilter(Color::BLACK, PorterDuff::Mode::SRC_OVER);
    EXPECT_EQ((uint32_t)Color::BLACK, (uint32_t)getPixel(d, 0, 0));

    d.setColorFilter(std::make_shared<PorterDuffColorFilter>(Color::BLACK, PorterDuff::Mode::SRC_OVER));
    EXPECT_EQ((uint32_t)Color::BLACK, (uint32_t)getPixel(d, 0, 0));
}

TEST_F(CtsColorDrawableTest, testSetTint) {
    // CTS testSetTint: a black SRC_OVER tint repaints the white content.
    ColorDrawable d(Color::WHITE);
    EXPECT_EQ((uint32_t)Color::WHITE, (uint32_t)getPixel(d, 0, 0));

    d.setTint(Color::BLACK);
    d.setTintMode(PorterDuff::Mode::SRC_OVER);
    EXPECT_EQ((uint32_t)Color::BLACK, (uint32_t)getPixel(d, 0, 0));
}
