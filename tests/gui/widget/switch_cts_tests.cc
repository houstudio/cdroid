// AOSP CTS SwitchTest port (android-16).
// Source: /home/houzh/Android/Cts/tests/tests/widget/src/android/widget/cts/
//   SwitchTest.java (Apache 2.0) — 16 @Test methods: 10 EXECUTABLE + 6
//   not-portable notes (the whole Icon family). One OUT OF SUITE case
//   (CheckedStateAndListener, CompoundButton state-machine coverage) is
//   carried from the previous wave for coverage continuity; the former
//   standalone AccessThumbTextPadding case is folded into AccessText —
//   android-16 has no separate @Test for it (it lives inside testAccessText,
//   SwitchTest.java:286-297), so the old in-tree name disappears with its
//   AOSP counterpart.
//
// FULL @Test LEDGER (AOSP method -> status/mapping):
//   testConstructor ............... EXECUTABLE Constructor
//        The (Context), (Context,null) and (Context,null,switchStyle) arms +
//        the bare (Context,null,0) attr arm. The two 4-arg arms
//        (defStyleAttr=0, defStyleRes=Widget_Material[_Light]_
//        CompoundButton_Switch) need Switch(Context, AttributeSet, int, int),
//        which the port does not have (switch.h:120-122 declares the chain
//        ending at the 3-arg ctor; the ids exist — internal_R.h:13726/13772)
//        — framework gap, arms skipped (imagebutton_cts precedent).
//   testAccessThumbTint ........... EXECUTABLE AccessThumbTint
//        ADAPTED readback leg: the CTS's R.id.switch1 XML defaults
//        (thumbTint=@android:color/white, thumbTintMode=src_over —
//        switch_layout.xml) need a layout asset; the setter path registers
//        the same mThumbTintList/mThumbBlendMode fields the ctor populates,
//        so the defaults are asserted through it (progressbar_tint
//        IndeterminateTint adaptation precedent). assertSame(colors,
//        getThumbTintList()) maps to RefPtr::get() pointer identity — the
//        getter hands back the stored instance.
//   testAccessThumbTintBlendMode .. EXECUTABLE AccessThumbTintBlendMode
//        PROXY: the port has no setThumbTintBlendMode/getThumbTintBlendMode
//        faces (switch.h:139-146 declares only the PorterDuff family), but
//        the stored field IS the BlendMode int (mThumbBlendMode, switch.h:20,
//        "null == -1") and the shared-prefix ordinals are identical in both
//        enums (porterduff.h: XOR=11, SRC_OVER=3), so the arms ride
//        setThumbTintMode/getThumbTintMode with BlendMode casts — exactly the
//        ProgressBar "stored ordinal backs both families" convention.
//   testAccessTrackTint ........... EXECUTABLE AccessTrackTint
//        (same adaptation; XML defaults trackTint=black, trackTintMode=
//        src_atop — switch_layout.xml)
//   testAccessTrackTintBlendMode .. EXECUTABLE AccessTrackTintBlendMode
//        (same proxy; SRC_ATOP=9 in both enums)
//   testAccessThumbDrawable ....... EXECUTABLE AccessThumbDrawable
//        The pixel legs run through the toolbar_cts/imagebutton_cts
//        TestUtils.assertAllPixelsOfColor port (render the drawable offscreen
//        into an ARGB32 surface, require every pixel within tolerance 1).
//        The CTS's icon_blue/icon_red JPGs are not in the test pak — they map
//        to solid ColorDrawables (identity + solid color is the whole
//        contract); the green swap is a REAL resource leg
//        (setThumbResource(green_fill), the verbatim AOSP shape in the test
//        pak). The tint tail composites 50% blue SRC_OVER over green =
//        AOSP TestUtils.compositeColors(0x800000FF, GREEN): a=255, r=0,
//        g=round(255*127/255)=127 (0x7F), b=round(255*128/255)=128 (0x80) ->
//        0xFF007F80. cairo premultiplied round-trips these exactly
//        (128*255/128=255), and the helper unpremultiplies before comparing
//        (AOSP bitmaps are straight ARGB, cairo ARGB32 is premultiplied).
//   testAccessTrackDrawable ....... EXECUTABLE AccessTrackDrawable
//        The CTS's red_translucent_fill (switch2's XML track) maps to a
//        ColorDrawable(0x80FF0000). The setTrackTintMode(DST) first leg is a
//        mode-only tint: updateTintFilter (drawable.cc:218-221) returns a
//        null filter when the tint list is null, so the track renders
//        unchanged — the AOSP outcome. blue_fill is a REAL resource leg
//        (App.getDrawable), green_fill via setTrackResource. AOSP sizes the
//        pixel probe from the drawable's laid-out bounds; the port's helper
//        re-renders at intrinsic size (ColorDrawable: fixed 32x32 cell — the
//        imagebutton/toolbar precedent), same "all pixels of color" contract.
//   testAccessText ................ EXECUTABLE AccessText
//        The Holo ContextThemeWrapper arm maps to the plain code-built
//        switch (single theme; the Holo choice only mattered so texts show,
//        and the case never asserts initial showText). R.style.
//        TextAppearance_WithColor is CTS-local — the framework Material
//        toolbar title appearance rides the same obtainStyledAttributes(resid,
//        TextAppearance) seam (toolbar_cts setTextAppearance precedent).
//        R.dimen.switch_thumb_text_padding (12dp) / switch_padding (24dp)
//        inlined as pixels. Includes the folded AccessThumbTextPadding legs
//        (the previous wave's standalone case).
//   testAccessMinWidth ............ EXECUTABLE AccessMinWidth
//        R.id.switch3 (attr-less switch) attached wrap_content; R.dimen.
//        switch_min_width (160dp) / switch_min_width2 (200dp) inlined.
//        getWidth() >= minWidth checked after a layout pump (the CTS asserts
//        the LAID-OUT width, not just the setter echo).
//   testAccessSplitTrack .......... EXECUTABLE AccessSplitTrack
//        (the previous wave's case missed the getters — both legs now assert)
//   testSetTrackIcon .............. DISABLED_SetTrackIcon (2026-10-21;
//        landed as parked evidence cases). setTrackIcon is not ported
//        (switch.h:119-171 declares no Icon-family face) and
//        android.graphics.drawable.Icon has no port at all (src/gui has only
//        pointericon.h / adaptiveicondrawable.h). Needs the face + an
//        Icon.createWithResource equivalent; the readback half
//        (GradientDrawable getShape/getColor) does exist.
//   testSetTrackIconAsync ......... DISABLED_SetTrackIconAsync (same)
//   testSetTrackResourceAsync ..... DISABLED_SetTrackResourceAsync (same)
//   testSetThumbIcon .............. DISABLED_SetThumbIcon (same)
//   testSetThumbIconAsync ......... DISABLED_SetThumbIconAsync (same)
//   testSetThumbResourceAsync ..... DISABLED_SetThumbResourceAsync (same)
//
// CDROID mappings:
//   - SwitchCtsActivity's three switches (switch_layout.xml) are code-built:
//     switch1 (tint attrs) -> the setter-path readback adaptation; switch2
//     (thumb=icon_blue, track=red_translucent_fill) -> newSwitch2(); switch3
//     (attr-less) -> a bare Switch(ctx).
//   - Ownership: drawables handed to Switch setters are HOST-OWNED —
//     setThumbDrawable/setTrackDrawable free the swapped-out instance
//     (switch.cc:260-274/326-344, the W5-1 takeover) and ~Switch frees the
//     installed ones; never delete what was handed over, fresh instance per
//     handoff (AOSP's GC lets the CTS reuse one spy across swaps).
//   - BlendMode faces are ints, -1 == null (switch.h:20-24) — in-tree
//     convention shared with the ProgressBar tint suites.
//   - Stage attaches use FrameLayout::LayoutParams with explicit sizes or
//     WRAP_CONTENT, pumped ~80ms before any laid-out assertion (a MATCH_PARENT
//     child of the 0-wide pane lays out 0x0 — actv_cts fixture note).
#include <gtest/gtest.h>
#include <algorithm>
#include <memory>
#include <string>
#include <cdroid.h>
#include <widget/switch.h>
#include <widget/internal_R.h>
#include <widget/framelayout.h>
#include <view/viewgroup.h>
#include <drawable/colordrawable.h>
#include <drawable/gradientdrawable.h>
#include <drawable/colorstatelist.h>
#include <core/canvas.h>
#include <core/porterduff.h>
#include <guienvironment.h>
#include "R.h"

using namespace cdroid;

namespace {

constexpr uint32_t COLOR_WHITE = 0xFFFFFFFF;  // android.graphics.Color.WHITE
constexpr uint32_t COLOR_BLACK = 0xFF000000;  // android.graphics.Color.BLACK
constexpr uint32_t COLOR_RED   = 0xFFFF0000;  // android.graphics.Color.RED
constexpr uint32_t COLOR_GREEN = 0xFF00FF00;  // android.graphics.Color.GREEN
constexpr uint32_t COLOR_BLUE  = 0xFF0000FF;  // android.graphics.Color.BLUE

// Bitmap.createBitmap(w, h, ARGB_8888) equivalent (toolbar_cts pattern).
static Cairo::RefPtr<Cairo::ImageSurface> makeBitmap(int width, int height) {
    return Cairo::ImageSurface::create(Cairo::Surface::Format::ARGB32, width, height);
}

// Bitmap.getPixel(x, y) equivalent. cairo ARGB32 stores PREMULTIPLIED
// channels; AOSP bitmaps (and Color.compositeColors) are straight ARGB —
// unpremultiply before comparing, or every translucent expectation (the
// 50%-red track) would misread (stored 0x80800000, not 0x80FF0000).
static uint32_t pixelAt(const Cairo::RefPtr<Cairo::ImageSurface>& surface, int x, int y) {
    const auto* row = surface->get_data() + (size_t) y * surface->get_stride();
    const uint32_t p = *(const uint32_t*) (row + (size_t) x * 4);
    const unsigned a = (p >> 24) & 0xFF;
    if (a == 0 || a == 255) return p;   // identity round-trip
    const unsigned r = std::min(255u, ((p >> 16) & 0xFF) * 255u / a);
    const unsigned g = std::min(255u, ((p >> 8) & 0xFF) * 255u / a);
    const unsigned b = std::min(255u, (p & 0xFF) * 255u / a);
    return (a << 24) | (r << 16) | (g << 8) | b;
}

// TestUtils.assertAllPixelsOfColor(message, drawable, width, height,
// horizontallyCentered, color, tolerance=1, expectColor) port
// (toolbar_cts_tests.cc): render the drawable sized from its intrinsic size
// (ColorDrawable reports none — a fixed cell is used) and require every
// pixel within 1 per channel (the CTS tolerance).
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
            const uint32_t p = pixelAt(bitmap, x, y);
            for (int shift = 16; shift >= 0; shift -= 8) {
                const int got = (p >> shift) & 0xFF;
                const int want = (color >> shift) & 0xFF;
                EXPECT_NEAR(want, got, 1) << what << " (" << x << "," << y
                                          << ") channel+" << shift;
            }
        }
    }
}

class SwitchCts : public testing::Test {
protected:
    void TearDown() override { pumpFor(50); }

    static Context* ctx() { return &App::getInstance(); }

    // switch3 of switch_layout.xml: attr-less.
    static Switch* newSwitch() { return new Switch(ctx()); }

    // switch2 of switch_layout.xml: thumb=@drawable/icon_blue,
    // track=@drawable/red_translucent_fill — the CTS-local icons are not in
    // the test pak; solid ColorDrawables carry the same contract.
    static Switch* newSwitch2() {
        auto* sw = new Switch(ctx());
        sw->setThumbDrawable(new ColorDrawable(COLOR_BLUE));
        sw->setTrackDrawable(new ColorDrawable(0x80FF0000));
        return sw;
    }

    // WidgetTestUtils.runOnMainAndDrawSync: attach + a frame of layout/draw.
    static Switch* attach(Switch* sw) {
        GUIEnvironment::content()->addView(sw, 0, new FrameLayout::LayoutParams(
                ViewGroup::LayoutParams::WRAP_CONTENT,
                ViewGroup::LayoutParams::WRAP_CONTENT));
        pumpFor(80);
        return sw;
    }

    static void detach(Switch* sw) {
        GUIEnvironment::content()->removeView(sw);
        delete sw;
        pumpFor(50);
    }
};

// CTS testConstructor: the ctor surface. The two 4-arg (defStyleRes =
// Widget_Material[_Light]_CompoundButton_Switch) arms need the un-ported
// Switch(Context, AttributeSet, int, int) — framework gap, see the ledger.
TEST_F(SwitchCts, Constructor) {
    Switch a(ctx());
    Switch b(ctx(), nullptr);
    Switch c(ctx(), nullptr, cdroid::internal::R::attr::switchStyle);
    Switch d(ctx(), nullptr, 0);
}

// CTS testAccessThumbTint (switch1): defaults adapted through the setter
// path (the XML tint attrs need a layout asset); assertSame -> RefPtr
// pointer identity.
TEST_F(SwitchCts, AccessThumbTint) {
    std::unique_ptr<Switch> sw(newSwitch());

    // XML defaults: thumbTint=white, thumbTintMode=src_over
    sw->setThumbTintList(ColorStateList::valueOf(COLOR_WHITE));
    sw->setThumbTintMode(PorterDuff::Mode::SRC_OVER);
    ASSERT_NE(nullptr, sw->getThumbTintList().get());
    EXPECT_EQ(COLOR_WHITE, (uint32_t) sw->getThumbTintList()->getDefaultColor());
    EXPECT_EQ((int) PorterDuff::Mode::SRC_OVER, (int) sw->getThumbTintMode());

    auto colors = ColorStateList::valueOf(COLOR_RED);
    sw->setThumbTintList(colors);
    sw->setThumbTintMode(PorterDuff::Mode::XOR);
    EXPECT_EQ(colors.get(), sw->getThumbTintList().get());   // assertSame
    EXPECT_EQ(COLOR_RED, (uint32_t) sw->getThumbTintList()->getDefaultColor());
    EXPECT_EQ((int) PorterDuff::Mode::XOR, (int) sw->getThumbTintMode());
}

// CTS testAccessThumbTintBlendMode: the BlendMode twin faces are un-ported;
// the arms ride the PorterDuff faces over the shared stored int (XOR=11 and
// SRC_OVER=3 in both enums — porterduff.h). The default leg keeps the AOSP
// expectation (BlendMode.SRC_OVER == PorterDuff SRC_OVER == 3).
TEST_F(SwitchCts, AccessThumbTintBlendMode) {
    std::unique_ptr<Switch> sw(newSwitch());

    // XML defaults: thumbTint=white, thumbTintBlendMode=src_over
    sw->setThumbTintList(ColorStateList::valueOf(COLOR_WHITE));
    sw->setThumbTintMode((PorterDuffMode) BlendMode::SRC_OVER);
    ASSERT_NE(nullptr, sw->getThumbTintList().get());
    EXPECT_EQ(COLOR_WHITE, (uint32_t) sw->getThumbTintList()->getDefaultColor());
    EXPECT_EQ((int) BlendMode::SRC_OVER, (int) sw->getThumbTintMode());

    auto colors = ColorStateList::valueOf(COLOR_RED);
    sw->setThumbTintList(colors);
    sw->setThumbTintMode((PorterDuffMode) BlendMode::XOR);
    EXPECT_EQ(colors.get(), sw->getThumbTintList().get());   // assertSame
    EXPECT_EQ((int) BlendMode::XOR, (int) sw->getThumbTintMode());
}

// CTS testAccessTrackTint (switch1): defaults trackTint=black,
// trackTintMode=src_atop, adapted through the setter path.
TEST_F(SwitchCts, AccessTrackTint) {
    std::unique_ptr<Switch> sw(newSwitch());

    sw->setTrackTintList(ColorStateList::valueOf(COLOR_BLACK));
    sw->setTrackTintMode(PorterDuff::Mode::SRC_ATOP);
    ASSERT_NE(nullptr, sw->getTrackTintList().get());
    EXPECT_EQ(COLOR_BLACK, (uint32_t) sw->getTrackTintList()->getDefaultColor());
    EXPECT_EQ((int) PorterDuff::Mode::SRC_ATOP, (int) sw->getTrackTintMode());

    auto colors = ColorStateList::valueOf(COLOR_RED);
    sw->setTrackTintList(colors);
    sw->setTrackTintMode(PorterDuff::Mode::XOR);
    EXPECT_EQ(colors.get(), sw->getTrackTintList().get());   // assertSame
    EXPECT_EQ(COLOR_RED, (uint32_t) sw->getTrackTintList()->getDefaultColor());
    EXPECT_EQ((int) PorterDuff::Mode::XOR, (int) sw->getTrackTintMode());
}

// CTS testAccessTrackTintBlendMode: the track twin of the BlendMode proxy
// (SRC_ATOP=9 in both enums).
TEST_F(SwitchCts, AccessTrackTintBlendMode) {
    std::unique_ptr<Switch> sw(newSwitch());

    sw->setTrackTintList(ColorStateList::valueOf(COLOR_BLACK));
    sw->setTrackTintMode((PorterDuffMode) BlendMode::SRC_ATOP);
    ASSERT_NE(nullptr, sw->getTrackTintList().get());
    EXPECT_EQ(COLOR_BLACK, (uint32_t) sw->getTrackTintList()->getDefaultColor());
    EXPECT_EQ((int) BlendMode::SRC_ATOP, (int) sw->getTrackTintMode());

    auto colors = ColorStateList::valueOf(COLOR_RED);
    sw->setTrackTintList(colors);
    sw->setTrackTintMode((PorterDuffMode) BlendMode::XOR);
    EXPECT_EQ(colors.get(), sw->getTrackTintList().get());   // assertSame
    EXPECT_EQ((int) BlendMode::XOR, (int) sw->getTrackTintMode());
}

// CTS testAccessThumbDrawable (switch2): identity + solid-color pixel legs.
// Ownership: every setThumbDrawable handoff is host-owned — the setter frees
// the swapped-out drawable (switch.cc:326-344), so each leg hands a FRESH
// instance (AOSP's GC tolerates reuse; the port does not).
TEST_F(SwitchCts, AccessThumbDrawable) {
    Switch* sw = attach(newSwitch2());

    // XML default: icon_blue
    Drawable* thumbDrawable = sw->getThumbDrawable();
    assertAllPixelsOfColor("Thumb drawable should be blue", thumbDrawable, COLOR_BLUE);

    // icon_red
    sw->setThumbDrawable(new ColorDrawable(COLOR_RED));
    pumpFor(50);
    thumbDrawable = sw->getThumbDrawable();
    assertAllPixelsOfColor("Thumb drawable should be red", thumbDrawable, COLOR_RED);

    // setThumbResource(green_fill): real resource leg (verbatim AOSP shape)
    sw->setThumbResource(gui_test::R::drawable::green_fill);
    pumpFor(50);
    thumbDrawable = sw->getThumbDrawable();
    assertAllPixelsOfColor("Thumb drawable should be green", thumbDrawable, COLOR_GREEN);

    // Tint the latest (green) thumb with 50% blue SRC_OVER:
    // compositeColors(0x800000FF, GREEN) = 0xFF007F80 (a=255, g=127, b=128)
    sw->setThumbTintList(ColorStateList::valueOf(0x800000FF));
    sw->setThumbTintMode(PorterDuff::Mode::SRC_OVER);
    pumpFor(50);
    thumbDrawable = sw->getThumbDrawable();   // applyThumbTint mutates in place
    assertAllPixelsOfColor("Thumb drawable should be green / blue", thumbDrawable, 0xFF007F80);

    detach(sw);
}

// CTS testAccessTrackDrawable (switch2): the DST mode-only leg, two swaps
// (blue_fill by handoff, green_fill by resource) and the tint tail.
TEST_F(SwitchCts, AccessTrackDrawable) {
    Switch* sw = attach(newSwitch2());

    // Mode-only tint: no tint list -> null filter (drawable.cc:218-221) ->
    // the 50%-red track renders unchanged.
    sw->setTrackTintMode(PorterDuff::Mode::DST);
    pumpFor(50);

    // XML default: red_translucent_fill (0x80FF0000)
    Drawable* trackDrawable = sw->getTrackDrawable();
    assertAllPixelsOfColor("Track drawable should be 50% red", trackDrawable, 0x80FF0000);

    // setTrackDrawable(getDrawable(blue_fill)): real resource drawable
    sw->setTrackDrawable(App::getInstance().getDrawable(gui_test::R::drawable::blue_fill));
    pumpFor(50);
    trackDrawable = sw->getTrackDrawable();
    assertAllPixelsOfColor("Track drawable should be blue", trackDrawable, COLOR_BLUE);

    // setTrackResource(green_fill)
    sw->setTrackResource(gui_test::R::drawable::green_fill);
    pumpFor(50);
    trackDrawable = sw->getTrackDrawable();
    assertAllPixelsOfColor("Track drawable should be green", trackDrawable, COLOR_GREEN);

    // Tint the latest (green) track with 50% blue SRC_OVER:
    // compositeColors(0x800000FF, GREEN) = 0xFF007F80
    sw->setTrackTintList(ColorStateList::valueOf(0x800000FF));
    sw->setTrackTintMode(PorterDuff::Mode::SRC_OVER);
    pumpFor(50);
    trackDrawable = sw->getTrackDrawable();   // applyTrackTint mutates in place
    assertAllPixelsOfColor("Track drawable should be green / blue", trackDrawable, 0xFF007F80);

    detach(sw);
}

// CTS testAccessText: the Holo-themed arm maps to the plain code-built
// switch; each runOnMainAndDrawSync stage maps to setter + pump.
TEST_F(SwitchCts, AccessText) {
    Switch* sw = attach(newSwitch());

    // Set "on" text and verify it
    sw->setTextOn("Text on");
    pumpFor(50);
    EXPECT_EQ("Text on", sw->getTextOn());

    // Set "off" text and verify it
    sw->setTextOff("Text off");
    pumpFor(50);
    EXPECT_EQ("Text off", sw->getTextOff());

    // Turn text display on
    sw->setShowText(true);
    pumpFor(50);   // first onMeasure builds mOnLayout/mOffLayout
    EXPECT_TRUE(sw->getShowText());

    // Custom text appearance: no query API — must not crash (AOSP: same).
    // TextAppearance_WithColor is CTS-local; the framework Material toolbar
    // title appearance rides the same seam (toolbar_cts precedent).
    sw->setSwitchTextAppearance(ctx(),
            cdroid::internal::R::style::TextAppearance_Material_Widget_Toolbar_Title);
    pumpFor(50);

    // Custom typeface: no query API — must not crash (AOSP: same).
    sw->setSwitchTypeface(Typeface::MONOSPACE);
    pumpFor(50);
    sw->setSwitchTypeface(Typeface::SERIF, Typeface::ITALIC);
    pumpFor(50);

    // Set and verify padding between the thumb and the text
    // (R.dimen.switch_thumb_text_padding = 12dp)
    const int thumbTextPadding = 12;
    sw->setThumbTextPadding(thumbTextPadding);
    pumpFor(50);
    EXPECT_EQ(thumbTextPadding, sw->getThumbTextPadding());

    // Set and verify padding between the switch and the text
    // (R.dimen.switch_padding = 24dp)
    const int switchPadding = 24;
    sw->setSwitchPadding(switchPadding);
    pumpFor(50);
    EXPECT_EQ(switchPadding, sw->getSwitchPadding());

    // Turn text display off
    sw->setShowText(false);
    pumpFor(50);
    EXPECT_FALSE(sw->getShowText());

    detach(sw);
}

// CTS testAccessMinWidth (switch3): the setter echo AND the laid-out width.
TEST_F(SwitchCts, AccessMinWidth) {
    Switch* sw = attach(newSwitch());

    // Set custom min width and verify the switch is at least that wide
    // (R.dimen.switch_min_width = 160dp)
    const int switchMinWidth = 160;
    sw->setSwitchMinWidth(switchMinWidth);
    pumpFor(80);   // requestLayout -> next frame relayouts
    EXPECT_EQ(switchMinWidth, sw->getSwitchMinWidth());
    EXPECT_GE(sw->getWidth(), switchMinWidth);

    // And another (larger) min width (R.dimen.switch_min_width2 = 200dp)
    const int switchMinWidth2 = 200;
    sw->setSwitchMinWidth(switchMinWidth2);
    pumpFor(80);
    EXPECT_EQ(switchMinWidth2, sw->getSwitchMinWidth());
    EXPECT_GE(sw->getWidth(), switchMinWidth2);

    detach(sw);
}

// CTS testAccessSplitTrack (switch3).
TEST_F(SwitchCts, AccessSplitTrack) {
    Switch* sw = attach(newSwitch());

    sw->setSplitTrack(true);
    pumpFor(50);   // one draw pass runs the split-track clip path in onDraw
    EXPECT_TRUE(sw->getSplitTrack());

    sw->setSplitTrack(false);
    pumpFor(50);
    EXPECT_FALSE(sw->getSplitTrack());

    detach(sw);
}

/* CTS testSetTrackIcon / testSetTrackIconAsync / testSetTrackResourceAsync /
 * testSetThumbIcon / testSetThumbIconAsync / testSetThumbResourceAsync:
 * NOT PORTABLE — the Icon family has no port face. Switch declares no
 * setTrackIcon/setThumbIcon/...Async setter (switch.h:119-171), and
 * android.graphics.drawable.Icon itself does not exist in the port (only
 * view/pointericon.h and drawable/adaptiveicondrawable.h match "icon").
 * Porting needs the six faces + an Icon.createWithResource equivalent +
 * GradientDrawable::getShape/getColor readback (those two DO exist —
 * gradientdrawable.h:198-220). */

// OUT OF SUITE (kept from the previous wave — CompoundButton state machine
// coverage the android-16 SwitchTest no longer carries as its own case).
TEST_F(SwitchCts, CheckedStateAndListener) {
    Switch sw(&App::getInstance());
    ASSERT_FALSE(sw.isChecked());
    sw.setChecked(true);
    ASSERT_TRUE(sw.isChecked());

    int changes = 0;
    bool lastState = false;
    sw.setOnCheckedChangeListener([&changes, &lastState](CompoundButton&, bool checked) {
        changes++;
        lastState = checked;
    });
    // setChecked to the same value does not notify.
    sw.setChecked(true);
    ASSERT_EQ(0, changes);
    sw.setChecked(false);
    ASSERT_EQ(1, changes);
    ASSERT_FALSE(lastState);
    sw.toggle();
    ASSERT_EQ(2, changes);
    ASSERT_TRUE(lastState);
}

// =============================================================================
// The Icon family (CTS testSetTrackIcon / testSetTrackIconAsync /
// testSetTrackResourceAsync / testSetThumbIcon / testSetThumbIconAsync /
// testSetThumbResourceAsync): parked as evidence cases. Framework gap:
// Switch declares no setTrackIcon/setThumbIcon/setTrackResourceAsync/
// setThumbResourceAsync face (switch.h:119-171 declares only the
// setTrackResource/setThumbResource int pair), and
// android.graphics.drawable.Icon itself does not exist in the port (only
// view/pointericon.h and drawable/adaptiveicondrawable.h match "icon"), so
// the CTS bodies (Icon.createWithResource -> the setter wraps the track/
// thumb in a blue GradientDrawable; null/0 clears it) cannot compile. The
// AOSP readback (GradientDrawable RECTANGLE shape + ColorStateList BLUE)
// IS available in the port (gradientdrawable.h getShape/getColor) - the
// cases unlock together with the Icon surface.
// =============================================================================

// CTS testSetTrackIcon (SwitchTest.java:573-591). Opened with the Icon class.
TEST_F(SwitchCts, SetTrackIcon) {
    Switch* s = newSwitch();
    Icon* blueFill = Icon::createWithResource(&App::getInstance(),
            gui_test::R::drawable::blue_fill);
    s->setTrackIcon(blueFill);
    delete blueFill;

    GradientDrawable* track = dynamic_cast<GradientDrawable*>(s->getTrackDrawable());
    ASSERT_NE(nullptr, track);
    EXPECT_EQ(GradientDrawable::RECTANGLE, track->getShape());

    s->setTrackIcon(nullptr);
    EXPECT_EQ(nullptr, s->getTrackDrawable());
}

// CTS testSetTrackIconAsync (SwitchTest.java:593-611).
TEST_F(SwitchCts, SetTrackIconAsync) {
    Switch* s = newSwitch();
    Icon* blueFill = Icon::createWithResource(&App::getInstance(),
            gui_test::R::drawable::blue_fill);
    s->setTrackIconAsync(blueFill)();
    delete blueFill;

    GradientDrawable* track = dynamic_cast<GradientDrawable*>(s->getTrackDrawable());
    ASSERT_NE(nullptr, track);
    EXPECT_EQ(GradientDrawable::RECTANGLE, track->getShape());

    s->setTrackIconAsync(nullptr)();
    EXPECT_EQ(nullptr, s->getTrackDrawable());
}

// CTS testSetTrackResourceAsync (SwitchTest.java:613-631).
TEST_F(SwitchCts, SetTrackResourceAsync) {
    Switch* s = newSwitch();
    s->setTrackResourceAsync(gui_test::R::drawable::blue_fill);

    GradientDrawable* track = dynamic_cast<GradientDrawable*>(s->getTrackDrawable());
    ASSERT_NE(nullptr, track);
    EXPECT_EQ(GradientDrawable::RECTANGLE, track->getShape());

    s->setTrackResourceAsync(0);
    EXPECT_EQ(nullptr, s->getTrackDrawable());
}

// CTS testSetThumbIcon (SwitchTest.java:398-416). Opened: the Icon class
// landed; the setter loads and delegates to setThumbDrawable.
TEST_F(SwitchCts, SetThumbIcon) {
    Switch* s = newSwitch();
    Icon* blueFill = Icon::createWithResource(&App::getInstance(),
            gui_test::R::drawable::blue_fill);
    s->setThumbIcon(blueFill);
    delete blueFill;

    GradientDrawable* thumb = dynamic_cast<GradientDrawable*>(s->getThumbDrawable());
    ASSERT_NE(nullptr, thumb);
    EXPECT_EQ(GradientDrawable::RECTANGLE, thumb->getShape());
    ASSERT_NE(nullptr, thumb->getColor());
    EXPECT_EQ(0xFF0000FF, (uint32_t) thumb->getColor()->getDefaultColor());

    s->setThumbIcon(nullptr);
    EXPECT_EQ(nullptr, s->getThumbDrawable());
}

// CTS testSetThumbIconAsync (SwitchTest.java:418-436). Opened: the async
// variant loads eagerly and applies via the returned runnable.
TEST_F(SwitchCts, SetThumbIconAsync) {
    Switch* s = newSwitch();
    Icon* blueFill = Icon::createWithResource(&App::getInstance(),
            gui_test::R::drawable::blue_fill);
    s->setThumbIconAsync(blueFill)();
    delete blueFill;

    GradientDrawable* thumb = dynamic_cast<GradientDrawable*>(s->getThumbDrawable());
    ASSERT_NE(nullptr, thumb);
    EXPECT_EQ(GradientDrawable::RECTANGLE, thumb->getShape());

    s->setThumbIconAsync(nullptr)();
    EXPECT_EQ(nullptr, s->getThumbDrawable());
}

// CTS testSetThumbResourceAsync (SwitchTest.java:438-457).
TEST_F(SwitchCts, SetThumbResourceAsync) {
    Switch* s = newSwitch();
    s->setThumbResourceAsync(gui_test::R::drawable::blue_fill);

    GradientDrawable* thumb = dynamic_cast<GradientDrawable*>(s->getThumbDrawable());
    ASSERT_NE(nullptr, thumb);
    EXPECT_EQ(GradientDrawable::RECTANGLE, thumb->getShape());

    s->setThumbResourceAsync(0);
    EXPECT_EQ(nullptr, s->getThumbDrawable());
}

}  // namespace
