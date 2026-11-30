// Port of AOSP CTS ImageButtonTest
// (cts/tests/tests/widget/src/android/widget/cts/ImageButtonTest.java,
//  android-16.0.0_r4 tree).
//
// Not ported:
//  - the three null-context ctor NPE cases — the port's ImageButton ctors
//    dereference the Context* unguarded; a null call would segfault, not
//    throw (android-36 ImageButton.java:47-57 is @NonNull Context).
//  - the 4-arg (defStyleRes) ctor arms of testConstructor with the
//    Widget_DeviceDefault/Material_ImageButton styles — the port has only
//    the 3-arg ctor chain.
// Adapted:
//  - testImageSource: the CTS activity layout gives the button a red bitmap
//    (android:src) and swaps in R.drawable.icon_green / icon_yellow — none of
//    those colored-icon resources exist in the test pak. The same contract —
//    "getDrawable() reflects what setImageDrawable()/setImageResource()
//    installed, and the drawable really is that color" — is verified with
//    ColorDrawables rendered offscreen (the toolbar_cts port's
//    TestUtils.assertAllPixelsOfColor pattern), and the setImageResource leg
//    swaps in the pak's testimage bitmap (color unknowable; the swap itself
//    is the assertion, imageview_cts SetImageResource precedent).
#include <gtest/gtest.h>
#include <core/app.h>   // fine-grained (no umbrella cdroid.h)
#include <widget/imagebutton.h>
#include <widget/imageview.h>
#include <drawable/colordrawable.h>
#include <drawable/bitmapdrawable.h>
#include <widget/internal_R.h>
#include <guienvironment.h>
#include "R.h"

using namespace cdroid;

namespace {

constexpr uint32_t COLOR_RED    = 0xFFFF0000;  // android.graphics.Color.RED
constexpr uint32_t COLOR_YELLOW = 0xFFFFFF00;  // android.graphics.Color.YELLOW

// Bitmap.createBitmap(w, h, ARGB_8888) equivalent (toolbar_cts pattern).
static Cairo::RefPtr<Cairo::ImageSurface> makeBitmap(int width, int height) {
    return Cairo::ImageSurface::create(Cairo::Surface::Format::ARGB32, width, height);
}

// Bitmap.getPixel(x, y) equivalent (native-endian ARGB32 read).
static uint32_t pixelAt(const Cairo::RefPtr<Cairo::ImageSurface>& surface, int x, int y) {
    const auto* row = surface->get_data() + (size_t) y * surface->get_stride();
    return *(const uint32_t*) (row + (size_t) x * 4);
}

// TestUtils.assertAllPixelsOfColor port (toolbar_cts_tests.cc): render the
// drawable at its intrinsic size (ColorDrawable reports none — a fixed cell
// is used, as upstream) and require every pixel to be exactly `color`.
void assertAllPixelsOfColor(const std::string& what, Drawable* drawable, uint32_t color) {
    ASSERT_NE(nullptr, drawable) << what;
    int width = drawable->getIntrinsicWidth();
    int height = drawable->getIntrinsicHeight();
    if (width <= 0) width = 32;
    if (height <= 0) height = 32;
    auto bitmap = makeBitmap(width, height);
    Canvas canvas(bitmap);
    drawable->setBounds(0, 0, width, height);
    drawable->draw(canvas);
    bitmap->flush();
    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) {
            EXPECT_EQ(color, pixelAt(bitmap, x, y)) << what << " (" << x << "," << y << ")";
        }
    }
}

class ImageButtonCts : public testing::Test {
protected:
    ImageButton* mImageButton = nullptr;

    void SetUp() override {
        mImageButton = new ImageButton(&App::getInstance());
        mImageButton->setLayoutParams(new ViewGroup::LayoutParams(
                ViewGroup::LayoutParams::WRAP_CONTENT,
                ViewGroup::LayoutParams::WRAP_CONTENT));
        GUIEnvironment::content()->addView(mImageButton, 0);
        // ImageButtonCtsActivity's layout sets a red android:src — the
        // code-built stand-in starts from the equivalent red drawable.
        mImageButton->setImageDrawable(new ColorDrawable(COLOR_RED));
        pumpFor(150);
    }

    void TearDown() override {
        GUIEnvironment::content()->removeView(mImageButton);
        pumpFor(50);
        delete mImageButton;
        pumpFor(50);
    }
};

TEST_F(ImageButtonCts, Constructor) {
    ImageButton a(&App::getInstance());
    ImageButton b(&App::getInstance(), nullptr);
    ImageButton c(&App::getInstance(), nullptr,
                  cdroid::internal::R::attr::imageButtonStyle);
    // The CTS's remaining arms use the 4-arg (defStyleRes) ctor with
    // Widget_DeviceDefault/Material_ImageButton styles — see file header.
}

TEST_F(ImageButtonCts, ConstructorNullContext1) {
    // AOSP CTS: null context -> NullPointerException; the port's
    // translation is the View ctor's std::invalid_argument (view.cc).
    EXPECT_THROW({ ImageButton w(nullptr); }, std::invalid_argument);
}


TEST_F(ImageButtonCts, ConstructorNullContext2) {
    // AOSP CTS: null context -> NullPointerException; the port's
    // translation is the View ctor's std::invalid_argument (view.cc).
    EXPECT_THROW({ ImageButton w(nullptr, nullptr); }, std::invalid_argument);
}


TEST_F(ImageButtonCts, ConstructorNullContext3) {
    // AOSP CTS: null context -> NullPointerException; the port's
    // translation is the View ctor's std::invalid_argument (view.cc).
    EXPECT_THROW({ ImageButton w(nullptr, nullptr, -1); }, std::invalid_argument);
}


TEST_F(ImageButtonCts, ImageSource) {
    Drawable* imageButtonDrawable = mImageButton->getDrawable();
    assertAllPixelsOfColor("Default source is red", imageButtonDrawable, COLOR_RED);

    // CTS: setImageResource(R.drawable.icon_green) — swapped-in green icon.
    // No colored icon lives in the test pak; the pak bitmap plays the
    // "new source" role (the color legs below stay pixel-verified).
    mImageButton->setImageResource(gui_test::R::drawable::testimage);
    imageButtonDrawable = mImageButton->getDrawable();
    ASSERT_NE(nullptr, imageButtonDrawable) << "New source is a resource bitmap";
    ASSERT_NE(nullptr, dynamic_cast<BitmapDrawable*>(imageButtonDrawable))
            << "setImageResource must install a bitmap-backed drawable";
    ASSERT_GT(imageButtonDrawable->getIntrinsicWidth(), 0);
    ASSERT_GT(imageButtonDrawable->getIntrinsicHeight(), 0);
    pumpFor(50);

    // CTS: setImageDrawable(getDrawable(R.drawable.icon_yellow)) — yellow.
    // ImageView owns what setImageDrawable receives (delete-after-swap), so
    // hand it a fresh heap drawable.
    mImageButton->setImageDrawable(new ColorDrawable(COLOR_YELLOW));
    imageButtonDrawable = mImageButton->getDrawable();
    assertAllPixelsOfColor("New source is yellow", imageButtonDrawable, COLOR_YELLOW);
}

}  // namespace
