// Port of AOSP CTS IconTest (graphics/drawable, IconTest.java) — the
// port-slice: factory/type/loadDrawable/equals coverage. The CTS's parcel
// round-trip (writeToParcel + CREATOR) is TODO (the Icon parcel face is not
// ported); content-URI legs need a ContentResolver (absent) — the file-path
// leg stands in for URI loading.
#include <gtest/gtest.h>
#include <drawable/icon.h>
#include <drawable/bitmapdrawable.h>
#include <drawable/adaptiveicondrawable.h>
#include <drawable/colorstatelist.h>
#include <core/app.h>
#include <cairomm/surface.h>
#include "R.h"
#include <cstdio>

using namespace cdroid;

namespace {

Cairo::RefPtr<Cairo::ImageSurface> makeBitmap16() {
    return Cairo::ImageSurface::create(Cairo::Surface::Format::ARGB32, 16, 16);
}

TEST(IconCts, testBitmapIcon) {
    Icon* icon = Icon::createWithBitmap(makeBitmap16());
    ASSERT_NE(nullptr, icon);
    EXPECT_EQ(Icon::TYPE_BITMAP, icon->getType());
    ASSERT_NE(nullptr, icon->getBitmap());

    // tint properties round-trip
    icon->setTint(0xFF0000FF);
    ASSERT_NE(nullptr, icon->getTintList());
    icon->setTintBlendMode(5 /* PorterDuff::XOR slot value */);
    EXPECT_EQ(5, icon->getTintBlendMode());

    Drawable* d = icon->loadDrawable(&App::getInstance());
    ASSERT_NE(nullptr, d);
    EXPECT_NE(nullptr, dynamic_cast<BitmapDrawable*>(d));
    delete d;
    delete icon;
}

TEST(IconCts, testAdaptiveBitmapIcon) {
    Icon* icon = Icon::createWithAdaptiveBitmap(makeBitmap16());
    ASSERT_NE(nullptr, icon);
    EXPECT_EQ(Icon::TYPE_ADAPTIVE_BITMAP, icon->getType());

    Drawable* d = icon->loadDrawable(&App::getInstance());
    ASSERT_NE(nullptr, d);
    EXPECT_NE(nullptr, dynamic_cast<AdaptiveIconDrawable*>(d));
    delete d;
    delete icon;
}

TEST(IconCts, testDataIcon) {
    // CTS: 4 opaque placeholder bytes — payload semantics, not a decodable
    // image; the type/accessor surface is the assertable content.
    std::vector<uint8_t> data{0xFF, 0xFF, 0xFF, 0xFF};
    Icon* icon = Icon::createWithData(data, 0, 4);
    ASSERT_NE(nullptr, icon);
    EXPECT_EQ(Icon::TYPE_DATA, icon->getType());
    EXPECT_EQ(0, icon->getDataOffset());
    EXPECT_EQ(4, icon->getDataLength());
    EXPECT_NE(nullptr, icon->getDataBytes());
    delete icon;
}

TEST(IconCts, testResourceIcon) {
    Icon* a = Icon::createWithResource(&App::getInstance(), gui_test::R::drawable::pass);
    ASSERT_NE(nullptr, a);
    EXPECT_EQ(Icon::TYPE_RESOURCE, a->getType());
    EXPECT_EQ(gui_test::R::drawable::pass, a->getResId());

    Drawable* d = a->loadDrawable(&App::getInstance());
    ASSERT_NE(nullptr, d);
    delete d;

    // The (resPackage, resId) twin carries the package and stays equal.
    Icon* b = Icon::createWithResource(App::getInstance().getPackageName(),
            gui_test::R::drawable::pass);
    EXPECT_TRUE(a->equals(b));

    delete a;
    delete b;
}

TEST(IconCts, testFileIcon) {
    // A real decodable payload: render 16x16 PNG to a temp file, then load
    // through createWithFilePath.
    const std::string path = "/tmp/cdroid_icon_cts.png";
    makeBitmap16()->write_to_png(path);

    Icon* icon = Icon::createWithFilePath(path);
    ASSERT_NE(nullptr, icon);
    EXPECT_EQ(Icon::TYPE_URI, icon->getType());
    EXPECT_EQ("file://" + path, icon->getUriString());

    Drawable* d = icon->loadDrawable(&App::getInstance());
    ASSERT_NE(nullptr, d);
    EXPECT_NE(nullptr, dynamic_cast<BitmapDrawable*>(d));
    delete d;
    delete icon;
    std::remove(path.c_str());
}

TEST(IconCts, testEquals) {
    Icon* r1 = Icon::createWithResource(&App::getInstance(), gui_test::R::drawable::pass);
    Icon* r2 = Icon::createWithResource(&App::getInstance(), gui_test::R::drawable::pass);
    Icon* r3 = Icon::createWithResource(&App::getInstance(), gui_test::R::drawable::icon_red);
    EXPECT_TRUE(r1->equals(r2));
    EXPECT_FALSE(r1->equals(r3));

    Cairo::RefPtr<Cairo::ImageSurface> bmp = makeBitmap16();
    Icon* b1 = Icon::createWithBitmap(bmp);
    Icon* b2 = Icon::createWithBitmap(bmp);
    EXPECT_TRUE(b1->equals(b2));
    EXPECT_FALSE(b1->equals(Icon::createWithBitmap(makeBitmap16())));
    EXPECT_FALSE(b1->equals(r1));

    delete r1; delete r2; delete r3; delete b1; delete b2;
}

} // namespace
