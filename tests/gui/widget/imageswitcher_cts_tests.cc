// AOSP CTS ImageSwitcherTest port (android-16).
// Source: /home/houzh/Android/Cts/tests/tests/widget/src/android/widget/cts/
//   ImageSwitcherTest.java (Apache 2.0) — all 4 @Test methods EXECUTABLE.
//
// FULL @Test LEDGER (AOSP method -> status/mapping):
//   testConstructor .......... EXECUTABLE Constructor
//        Context / null-attrs arms + the port's extra defStyleAttr arm; the
//        XML-parser AttributeSet arm (imageswitcher_layout.xml) is not
//        portable — the port never hands out parser-built AttributeSet
//        objects (the ACTV-suite note) — its coverage rides the null-attrs
//        arm.
//   testSetImageResource ..... EXECUTABLE SetImageResource
//        R.drawable.scenery/testimage -> "@drawable/menu_pass"/
//        "@drawable/testimage": the switcher's string face resolves the @ref
//        through Resources::getIdentifier onto the SAME getDrawable(int)
//        decode the AOSP int face uses (imageview.cc:147-159, any-package
//        ladder at assetmanager.cc:298); setImageResource(-1) maps to
//        setImageResource("") — the string face's clear sentinel
//        (updateDrawable(nullptr) runs first, then resolveUri's all-empty
//        early return leaves the cleared null drawable in place);
//        WidgetTestUtils.assertEquals -> sameBitmap (two decodes of the same
//        JPEG asset agree pixel-for-pixel — the imageview-suite idiom).
//   testSetImageURI .......... EXECUTABLE SetImageURI
//        Uri.parse(file.getPath()) -> "file://" + path: the port's supported
//        filesystem URI route (imageview.cc:193-204; content:// needs the
//        unported ContentProvider); AOSP's raw-resource temp JPEGs ->
//        deterministic OPAQUE PNGs written to /tmp (two distinct images stand
//        in for testimage/scenery; the second overwrites the SAME file, as
//        AOSP reuses imagefile); pixel equality against an independent
//        re-decode through the SAME ImageDecoder::decodeDrawableStream entry
//        the view used (probe finding: cairo's create_from_png answers RGB24
//        for a no-alpha PNG while the pipeline is uniformly ARGB32 — pixels
//        byte-identical, format enum differs; AOSP compares two
//        BitmapFactory decodes, one decoder, and so does this now);
//        setImageURI(null) -> setImageURI("").
//   testSetImageDrawable ..... EXECUTABLE SetImageDrawable
//        assertSame -> pointer identity; drawables are HOST-OWNED — the
//        null tail makes the next ImageView delete the drawable installed
//        in the first arm (updateDrawable frees the swapped-out drawable,
//        imageview.cc:975-983), so the handed-over pointers are never
//        deleted here.
//
// FRAMEWORK GAPS (reported, not patched — never edit src/gui from a suite):
//   - ImageSwitcher::setImageResource(const std::string&)
//     (src/gui/widget/imageswitcher.h:29, imageswitcher.cc:34): AOSP declares
//     setImageResource(int resid) (android-36 ImageSwitcher.java:62-67); the
//     int overload is absent even though ImageView::setImageResource(int) is
//     ported (imageview.cc:666). The CTS's int arms ride the string face per
//     the ledger above.
//   - ImageSwitcher::setImageURI(const std::string&)
//     (src/gui/widget/imageswitcher.h:30, imageswitcher.cc:40): AOSP takes
//     android.net.Uri (ImageSwitcher.java:78-83); the port's string carries
//     the URI in its file:// scheme form.
//   - Informational, not exercised by this suite: getAccessibilityClassName
//     returns "ImageSwitcher" (imageswitcher.cc:52-54) while AOSP returns the
//     fully-qualified "android.widget.ImageSwitcher" (ImageSwitcher.java:
//     101-104) — the port-wide unqualified-name pattern (ViewAnimator and
//     ViewSwitcher behave identically).
//   - ViewSwitcher::addView(View*, int, LayoutParams*) (viewswitcher.h:35)
//     HIDES every base-class addView overload (C++ name hiding; AOSP's
//     override at android-36 ViewSwitcher.java:88-92 leaves addView(View)
//     etc. callable). The CTS's 1-arg addView(iv) rides an explicit
//     ViewGroup*-face call, which still dispatches virtually into the
//     switcher's two-children gate with generated default params.
//
// FIXTURE:
//   - The CTS activity's R.id.switcher is code-built and staged with explicit
//     FrameLayout::LayoutParams geometry (a MATCH_PARENT child of the 0-wide
//     pane lays out 0x0); each test then adds two fresh ImageViews with the
//     CTS's 1-arg addView (FrameLayout default params) and pumps 80ms so the
//     children attach before the switching starts (the activity's traversal).
//   - The two ImageViews and every drawable installed on them are owned by
//     the switcher (ViewGroup dtor frees children; ImageView dtor frees the
//     installed drawable, imageview.cc:106-110); TearDown deletes only the
//     switcher itself — the tests never free a child or a handed drawable.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <widget/imageswitcher.h>
#include <widget/imageview.h>
#include <drawable/bitmapdrawable.h>
#include <codecs/imagedecoder.h>
#include <widget/framelayout.h>
#include <guienvironment.h>
#include "R.h"
#include <unistd.h>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <memory>
#include <string>

using namespace cdroid;

namespace {

/* AOSP WidgetTestUtils.assertEquals(bitmap, bitmap): two decodes of the same
   source must agree exactly (the imageview suite's sameBitmap idiom). */
static bool sameBitmap(const Cairo::RefPtr<Cairo::ImageSurface>& a,
                       const Cairo::RefPtr<Cairo::ImageSurface>& b) {
    if (a == b) return true;
    if (!a || !b) return false;
    if (a->get_width() != b->get_width() || a->get_height() != b->get_height()
            || a->get_format() != b->get_format() || a->get_stride() != b->get_stride())
        return false;
    return 0 == std::memcmp(a->get_data(), b->get_data(),
                            (size_t)a->get_height() * a->get_stride());
}

/* AOSP createSampleImage copies R.raw.testimage/scenery into app-private
   storage as JPEGs; the port writes a deterministic OPAQUE PNG instead —
   both comparison sides decode it through ImageDecoder, so the round trip
   is byte-stable end to end. */
static void writeSampleImage(const std::string& path, int w, int h, uint32_t argb) {
    Cairo::RefPtr<Cairo::ImageSurface> s = Cairo::ImageSurface::create(
            Cairo::Surface::Format::ARGB32, w, h);
    unsigned char* data = s->get_data();
    const int stride = s->get_stride();
    for (int y = 0; y < h; y++) {
        uint32_t* row = reinterpret_cast<uint32_t*>(data + y * stride);
        for (int x = 0; x < w; x++) row[x] = argb;   // native-endian ARGB32
    }
    s->mark_dirty();
    s->write_to_png(path);
}

class ImageSwitcherCts : public testing::Test {
protected:
    Context* mCtx = &App::getInstance();
    ImageSwitcher* mImageSwitcher = nullptr;   // AOSP mImageSwitcher (R.id.switcher)

    void SetUp() override {
        mImageSwitcher = new ImageSwitcher(mCtx);
        /* Explicit geometry: the shared content pane can measure 0-wide in
         * panel-less runs and a MATCH_PARENT child then lays out 0x0. */
        GUIEnvironment::content()->addView(mImageSwitcher, 0,
                new FrameLayout::LayoutParams(320, 240));
        pumpFor(80);
    }

    void TearDown() override {
        GUIEnvironment::content()->removeView(mImageSwitcher);
        /* Deletes the two handed-in ImageViews with everything installed on
         * them — the fixture never frees a child or a handed drawable. */
        delete mImageSwitcher;
        pumpFor(50);
    }

    /* AOSP per-test preamble: `ImageView iv = new ImageView(mActivity);
     * mImageSwitcher.addView(iv);`. The port's ViewSwitcher::addView override
     * HIDES the 1-arg convenience (see the header gap list), so route through
     * the ViewGroup face — the call still lands virtually in ViewSwitcher's
     * two-children gate with FrameLayout default params. */
    ImageView* addSwitcherChild() {
        ImageView* iv = new ImageView(mCtx);
        static_cast<ViewGroup*>(mImageSwitcher)->addView(iv);
        return iv;
    }

    /* AOSP `(ImageView) mImageSwitcher.getCurrentView()`. */
    ImageView* currentImageView() {
        return static_cast<ImageView*>(mImageSwitcher->getCurrentView());
    }
};

// CTS testConstructor: the context / null-attrs arms plus the port's
// defStyleAttr arm. The XML-parser AttributeSet arm is not portable — see
// the ledger.
TEST_F(ImageSwitcherCts, Constructor) {
    ImageSwitcher a(mCtx);
    ImageSwitcher b(mCtx, nullptr);
    ImageSwitcher c(mCtx, nullptr, 0);
}

// CTS testSetImageResource (@UiThreadTest; statement order preserved).
TEST_F(ImageSwitcherCts, SetImageResource) {
    ImageView* iv = addSwitcherChild();
    ImageView* iv1 = addSwitcherChild();
    pumpFor(80);   // attach the children (the activity's traversal)

    EXPECT_EQ(iv, mImageSwitcher->getCurrentView());
    mImageSwitcher->setImageResource("@drawable/menu_pass");   // AOSP R.drawable.scenery
    EXPECT_EQ(iv1, mImageSwitcher->getCurrentView());
    {
        std::unique_ptr<Drawable> res(mCtx->getDrawable(gui_test::R::drawable::menu_pass));
        auto* resBitmap = dynamic_cast<BitmapDrawable*>(res.get());
        auto* currBitmap = dynamic_cast<BitmapDrawable*>(currentImageView()->getDrawable());
        ASSERT_NE(nullptr, resBitmap);
        ASSERT_NE(nullptr, currBitmap);
        EXPECT_TRUE(sameBitmap(resBitmap->getBitmap(), currBitmap->getBitmap()))
                << "two decodes of the scenery asset must agree pixel-for-pixel";
    }

    mImageSwitcher->setImageResource("@drawable/testimage");
    EXPECT_EQ(iv, mImageSwitcher->getCurrentView());
    {
        std::unique_ptr<Drawable> res(mCtx->getDrawable(gui_test::R::drawable::testimage));
        auto* resBitmap = dynamic_cast<BitmapDrawable*>(res.get());
        auto* currBitmap = dynamic_cast<BitmapDrawable*>(currentImageView()->getDrawable());
        ASSERT_NE(nullptr, resBitmap);
        ASSERT_NE(nullptr, currBitmap);
        EXPECT_TRUE(sameBitmap(resBitmap->getBitmap(), currBitmap->getBitmap()))
                << "two decodes of the testimage asset must agree pixel-for-pixel";
    }

    // AOSP setImageResource(-1): the string face's empty clear sentinel —
    // getNextView()'s drawable goes null and showNext() flips to it.
    mImageSwitcher->setImageResource(std::string());
    EXPECT_EQ(nullptr, currentImageView()->getDrawable());
}

// CTS testSetImageURI (@UiThreadTest; statement order preserved).
TEST_F(ImageSwitcherCts, SetImageURI) {
    ImageView* iv = addSwitcherChild();
    ImageView* iv1 = addSwitcherChild();
    pumpFor(80);

    const std::string path =
            "/tmp/gui_imageswitcher_cts_uri_" + std::to_string(::getpid()) + ".png";
    ::unlink(path.c_str());   // AOSP: delete a leftover from a previous run
    writeSampleImage(path, 16, 16, 0xFF4466AAu);   // AOSP R.raw.testimage

    EXPECT_EQ(iv, mImageSwitcher->getCurrentView());
    mImageSwitcher->setImageURI("file://" + path);
    EXPECT_EQ(iv1, mImageSwitcher->getCurrentView());
    {
        auto* currBitmap = dynamic_cast<BitmapDrawable*>(currentImageView()->getDrawable());
        ASSERT_NE(nullptr, currBitmap);
        // WidgetTestUtils.assertEquals: an independent re-decode of the file
        // through the SAME ImageDecoder entry the view used (see the ledger:
        // cross-decoder format enums differ with byte-identical pixels).
        std::unique_ptr<Drawable> expected(ImageDecoder::decodeDrawableStream(mCtx,
                std::make_unique<std::ifstream>(path, std::ios::binary), path));
        auto* expectedBitmap = dynamic_cast<BitmapDrawable*>(expected.get());
        ASSERT_NE(nullptr, expectedBitmap);
        EXPECT_TRUE(sameBitmap(expectedBitmap->getBitmap(), currBitmap->getBitmap()));
    }

    writeSampleImage(path, 24, 20, 0xFFAA7733u);   // AOSP R.raw.scenery, same file
    mImageSwitcher->setImageURI("file://" + path);
    EXPECT_EQ(iv, mImageSwitcher->getCurrentView());
    {
        auto* currBitmap = dynamic_cast<BitmapDrawable*>(currentImageView()->getDrawable());
        ASSERT_NE(nullptr, currBitmap);
        std::unique_ptr<Drawable> expected(ImageDecoder::decodeDrawableStream(mCtx,
                std::make_unique<std::ifstream>(path, std::ios::binary), path));
        auto* expectedBitmap = dynamic_cast<BitmapDrawable*>(expected.get());
        ASSERT_NE(nullptr, expectedBitmap);
        EXPECT_TRUE(sameBitmap(expectedBitmap->getBitmap(), currBitmap->getBitmap()));
    }

    ::unlink(path.c_str());   // AOSP imagefile.delete()
    mImageSwitcher->setImageURI(std::string());   // AOSP setImageURI(null)
    EXPECT_EQ(nullptr, currentImageView()->getDrawable());
}

// CTS testSetImageDrawable (@UiThreadTest; statement order preserved).
TEST_F(ImageSwitcherCts, SetImageDrawable) {
    ImageView* iv = addSwitcherChild();
    ImageView* iv1 = addSwitcherChild();
    pumpFor(80);

    EXPECT_EQ(iv, mImageSwitcher->getCurrentView());
    /* HOST-OWNED drawables: the view frees the installed drawable on swap
     * and at teardown — raw pointers only, never delete them here. The null
     * tail frees the first one, leaving `drawable` dangling exactly as
     * AOSP's dead local reference does (and it is never read again). */
    Drawable* drawable = mCtx->getDrawable(gui_test::R::drawable::menu_pass);
    mImageSwitcher->setImageDrawable(drawable);
    EXPECT_EQ(iv1, mImageSwitcher->getCurrentView());
    EXPECT_EQ(drawable, currentImageView()->getDrawable());   // AOSP assertSame

    drawable = mCtx->getDrawable(gui_test::R::drawable::testimage);
    mImageSwitcher->setImageDrawable(drawable);
    EXPECT_EQ(iv, mImageSwitcher->getCurrentView());
    EXPECT_EQ(drawable, currentImageView()->getDrawable());

    mImageSwitcher->setImageDrawable(nullptr);
    EXPECT_EQ(nullptr, currentImageView()->getDrawable());   // iv1's drawable freed
}

}  // namespace
