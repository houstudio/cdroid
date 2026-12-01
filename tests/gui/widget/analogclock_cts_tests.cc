// AOSP CTS AnalogClockTest port (android-16.0.0_r4).
// Source: /home/houzh/Android/Cts/tests/tests/widget/src/android/widget/cts/
// AnalogClockTest.java (Apache 2.0) — all 21 @Test methods mapped.
//
// FULL @Test LEDGER (21 AOSP methods -> 22 port entities):
//   EXECUTABLE (22):
//     testConstructor ................ Constructor (3 ctor arms + the XML
//                                     attrs arm via the inflated layout)
//     testSetDial .................... SetDial
//     testSetDialWithNull ............ SetDialWithNull (divergence: AOSP NPEs,
//                                     the port null-guards — no-crash port)
//     testSetHourHand ................ SetHourHand
//     testSetHourHandWithNull ........ SetHourHandWithNull (divergence as above)
//     testSetMinuteHand .............. SetMinuteHand
//     testSetMinuteHandWithNull ...... SetMinuteHandWithNull (divergence)
//     testSetSecondHand .............. SetSecondHand
//     testSetSecondHandWithNull ...... SetSecondHandWithNull (AOSP expects NO
//                                     NPE — the second hand is optional)
//     testTimeZone ................... TimeZone (incl. the XML arm: the port
//                                     ctor DOES read android:timeZone)
//     testSetDialTintList ............ SetDialTintList (round-trip half) +
//                                     SetDialTintList_FromXml (un-DISABLED:
//                                     the ctor resolves dialTint per
//                                     android-36 AnalogClock.java:134-149)
//     testSetDialTintBlendMode ....... SetDialTintBlendMode (promoted from a
//                                     not-portable note: the eight BlendMode
//                                     accessors now exist, int face,
//                                     android-36 :281-297)
//     testSetHourHandTintList ........ SetHourHandTintList (+ FromXml split)
//     testSetHourHandTintBlendMode ... SetHourHandTintBlendMode (:357-374)
//     testSetMinuteHandTintList ...... SetMinuteHandTintList (+ FromXml split)
//     testSetMinuteHandTintBlendMode . SetMinuteHandTintBlendMode (:434-451)
//     testSetSecondHandTintList ...... SetSecondHandTintList (+ FromXml split)
//     testSetSecondHandTintBlendMode . SetSecondHandTintBlendMode (:517-534)
//   Not portable, noted (3):
//     testConstructorWithNullContext1/2/3 — AOSP expects an NPE; the port ctor
//       chain (View(ctx, ...) -> obtainStyledAttributes) derefs the Context*
//       unconditionally — pointer UB, not a throwable (same ledger entry as
//       the ImageView/ACTV null-Context ctors).
//
// CDROID mappings:
//   - mClock / mClockWithAttrs = the code-built clock and the inflated
//     clock_with_attrs entry of assets/layout/analogclock_cts.xml (the mirror
//     of AOSP res/layout/analogclock_layout.xml; tint colors inlined as
//     literals because the CTS testcolor1..3 selectors do not ship in the r4
//     tree, drawable refs point at the mirrored *_fill shapes).
//   - Icon.createWithResource(res) -> Context::getDrawable(resId): the port's
//     Icon seam is a loaded Drawable* (typedef in analogclock.h). Drawables
//     are HOST-OWNED from the setter on (setters free the swapped-out one,
//     the dtor frees the installed one) — one fresh instance per view, never
//     the same pointer into two clocks, never deleted by the test.
//   - assertEquals(tintList, getTintList()) -> RefPtr identity + default-color
//     probe: the port getter hands back the stored RefPtr (no value-equals on
//     ColorStateList), so identity is the exact contract plus a one-attribute
//     value probe through getDefaultColor().
//   - BlendMode -> int (BlendMode::Mode values from core/porterduff.h,
//     -1 == null): the port has no BlendMode class; the *TintBlendMode faces
//     are int pairs (the CheckedTextView/ImageView/CompoundButton/Switch
//     convention). The XML tintMode enums compile to their AOSP attr ints
//     (src_in=5, src_over=3, screen=15, add=16) and the ctor maps them
//     through Drawable::parseBlendMode into BlendMode values.
//   - getTimeZone() null -> the empty string (the port's null spelling,
//     analogclock.h).
//   - The android-16 suite defines no MockAnalogClock subclass (the old
//     protected-hook pattern does not appear in this revision) — nothing to
//     expose.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <widget/analogclock.h>
#include <widget/internal_R.h>
#include <drawable/colorstatelist.h>
#include <core/porterduff.h>
#include <view/layoutinflater.h>
#include <guienvironment.h>
#include "R.h"
#include <memory>
#include <string>
#include <vector>

using namespace cdroid;

namespace {

const std::string TIME_ZONE_NEW_YORK = "America/New_York";
const std::string TIME_ZONE_LOS_ANGELES = "America/Los_Angeles";

class AnalogClockCts : public testing::Test {
protected:
    void TearDown() override { pumpFor(50); }

    /* AOSP setup(): inflate analogclock_layout and fish out mClock /
     * mClockWithAttrs. The root owns both children (unique_ptr teardown). */
    struct Inflated {
        std::unique_ptr<View> root;
        AnalogClock* plain = nullptr;      // R.id.clock
        AnalogClock* withAttrs = nullptr;  // R.id.clock_with_attrs
    };
    Inflated inflateClocks() {
        Inflated in;
        in.root.reset(LayoutInflater::from(&App::getInstance())->inflate(
                gui_test::R::layout::analogclock_cts, nullptr, false));
        if (in.root.get() == nullptr) {
            ADD_FAILURE() << "analogclock_cts layout failed to inflate";
            return in;   // EXPECT cannot stop this non-void helper
        }
        in.plain = dynamic_cast<AnalogClock*>(
                in.root->findViewById(gui_test::R::id::clock));
        in.withAttrs = dynamic_cast<AnalogClock*>(
                in.root->findViewById(gui_test::R::id::clock_with_attrs));
        EXPECT_NE(nullptr, in.plain);
        EXPECT_NE(nullptr, in.withAttrs);
        return in;
    }

    /* AOSP new ColorStateList({{state},{}}, {c1, c2}): a checked/active state
     * entry plus the empty default entry. */
    static cdroid::RefPtr<ColorStateList> twoStateTint(int state, int onColor,
            int defaultColor) {
        return std::make_shared<ColorStateList>(
                std::vector<std::vector<int>>{{state}, {}},
                std::vector<int>{onColor, defaultColor});
    }
};

// CTS testConstructor: every ctor arm. The (context, mAttrSet[, defStyle])
// arms ride the inflated layout — inflation IS the AttributeSet path here
// (the plain null-attrs forms below cover the direct ctor surface).
TEST_F(AnalogClockCts, Constructor) {
    AnalogClock a(&App::getInstance());
    AnalogClock b(&App::getInstance(), nullptr);
    AnalogClock c(&App::getInstance(), nullptr, 0);

    Inflated in = inflateClocks();
    ASSERT_NE(nullptr, in.plain);
    ASSERT_NE(nullptr, in.withAttrs);
}

// CTS testSetDial: Icon.createWithResource(R.drawable.magenta_fill) on both
// clocks. The port hands ownership of a freshly loaded drawable to each view.
TEST_F(AnalogClockCts, SetDial) {
    AnalogClock clock(&App::getInstance());
    Icon* icon = Icon::createWithResource(&App::getInstance(),
            gui_test::R::drawable::magenta_fill);
    clock.setDial(icon);
    delete icon;   // borrowed payload: the view loaded its own drawable

    Inflated in = inflateClocks();
    ASSERT_NE(nullptr, in.withAttrs);
    // The XML dial (blue_fill) is freed by the setter; magenta takes over.
    Icon* icon2 = Icon::createWithResource(&App::getInstance(),
            gui_test::R::drawable::magenta_fill);
    in.withAttrs->setDial(icon2);
    delete icon2;
}

// CTS expects a NullPointerException; the port's setDial is null-guarded
// (delete-and-clear, analogclock.cc:156-169). adapted: the null dial is
// accepted without throwing — divergence noted, the no-crash shape kept.
TEST_F(AnalogClockCts, SetDialWithNull) {
    AnalogClock clock(&App::getInstance());
    clock.setDial(nullptr);
}

// CTS testSetHourHand (mClock + mClockWithAttrs arms). The withAttrs arm
// replaces the XML hour hand — setHourHand is host-owned like its siblings
// (delete at swap, found by the AnalogClock CTS batch), so the green_fill
// instance is freed by the setter.
TEST_F(AnalogClockCts, SetHourHand) {
    AnalogClock clock(&App::getInstance());
    Icon* icon = Icon::createWithResource(&App::getInstance(),
            gui_test::R::drawable::magenta_fill);
    clock.setHourHand(icon);
    delete icon;

    Inflated in = inflateClocks();
    ASSERT_NE(nullptr, in.withAttrs);
    Icon* icon2 = Icon::createWithResource(&App::getInstance(),
            gui_test::R::drawable::magenta_fill);
    in.withAttrs->setHourHand(icon2);
    delete icon2;
}

// CTS expects an NPE; the port's setHourHand stores the null without
// dereferencing it (analogclock.cc:183-202). adapted: accepted — divergence
// noted.
TEST_F(AnalogClockCts, SetHourHandWithNull) {
    AnalogClock clock(&App::getInstance());
    clock.setHourHand(nullptr);
}

// CTS testSetMinuteHand.
TEST_F(AnalogClockCts, SetMinuteHand) {
    AnalogClock clock(&App::getInstance());
    Icon* icon = Icon::createWithResource(&App::getInstance(),
            gui_test::R::drawable::magenta_fill);
    clock.setMinuteHand(icon);
    delete icon;

    Inflated in = inflateClocks();
    ASSERT_NE(nullptr, in.withAttrs);
    Icon* icon2 = Icon::createWithResource(&App::getInstance(),
            gui_test::R::drawable::magenta_fill);
    in.withAttrs->setMinuteHand(icon2);
    delete icon2;
}

// CTS expects an NPE; the port's setMinuteHand deletes the old hand and
// stores null (analogclock.cc:216-236). adapted: accepted — divergence noted.
TEST_F(AnalogClockCts, SetMinuteHandWithNull) {
    AnalogClock clock(&App::getInstance());
    clock.setMinuteHand(nullptr);
}

// CTS testSetSecondHand.
TEST_F(AnalogClockCts, SetSecondHand) {
    AnalogClock clock(&App::getInstance());
    Icon* icon = Icon::createWithResource(&App::getInstance(),
            gui_test::R::drawable::magenta_fill);
    clock.setSecondHand(icon);
    delete icon;

    Inflated in = inflateClocks();
    ASSERT_NE(nullptr, in.withAttrs);
    Icon* icon2 = Icon::createWithResource(&App::getInstance(),
            gui_test::R::drawable::magenta_fill);
    in.withAttrs->setSecondHand(icon2);
    delete icon2;
}

// The CTS does NOT expect an NPE here (the second hand may be null), and the
// port accepts null the same way — both clocks exercised, as upstream.
TEST_F(AnalogClockCts, SetSecondHandWithNull) {
    AnalogClock clock(&App::getInstance());
    clock.setSecondHand(nullptr);

    Inflated in = inflateClocks();
    ASSERT_NE(nullptr, in.withAttrs);
    in.withAttrs->setSecondHand(nullptr);  // clears the XML yellow_fill hand
}

// CTS testTimeZone: null default, XML-pinned America/New_York, the
// pin/re-pin/invalid/null cycle. The port spells AOSP's null zone as the
// empty string (analogclock.h:46-49); an unparseable id clears the pin
// (isValidZoneId -> follow the system zone, analogclock.cc:42-51,79-85).
TEST_F(AnalogClockCts, TimeZone) {
    Inflated in = inflateClocks();
    ASSERT_NE(nullptr, in.plain);
    ASSERT_NE(nullptr, in.withAttrs);

    ASSERT_TRUE(in.plain->getTimeZone().empty());
    // XML arm: android:timeZone pins the inflated clock (ctor attr read).
    ASSERT_EQ(TIME_ZONE_NEW_YORK, in.withAttrs->getTimeZone());

    in.plain->setTimeZone(TIME_ZONE_NEW_YORK);
    ASSERT_EQ(TIME_ZONE_NEW_YORK, in.plain->getTimeZone());

    in.plain->setTimeZone(TIME_ZONE_LOS_ANGELES);
    ASSERT_EQ(TIME_ZONE_LOS_ANGELES, in.plain->getTimeZone());

    in.plain->setTimeZone("Some/Invalid_time_zone");
    ASSERT_TRUE(in.plain->getTimeZone().empty());

    in.plain->setTimeZone(TIME_ZONE_NEW_YORK);
    ASSERT_EQ(TIME_ZONE_NEW_YORK, in.plain->getTimeZone());

    in.plain->setTimeZone(std::string());  // AOSP setTimeZone(null)
    ASSERT_TRUE(in.plain->getTimeZone().empty());
}

// CTS testSetDialTintList — the setter/getter round-trip half on the plain
// clock (which carries no dial: AOSP's mClock has no android:dial either).
TEST_F(AnalogClockCts, SetDialTintList) {
    AnalogClock clock(&App::getInstance());
    ASSERT_EQ(nullptr, clock.getDialTintList().get());

    cdroid::RefPtr<ColorStateList> tintList =
            twoStateTint(internal::R::attr::state_checked, (int)Color::RED, (int)Color::BLUE);
    clock.setDialTintList(tintList);
    ASSERT_EQ(tintList, clock.getDialTintList());
    // value probe: the empty state's color is the default (AOSP ctor order).
    ASSERT_EQ((int)Color::BLUE, clock.getDialTintList()->getDefaultColor());

    clock.setDialTintList(nullptr);
    ASSERT_EQ(nullptr, clock.getDialTintList().get());
}

// CTS testSetDialTintList — the mClockWithAttrs half
// (assertEquals(getColorStateList(R.color.testcolorstatelist1),
// mClockWithAttrs.getDialTintList())). The ctor resolves AnalogClock_dialTint
// into mDialTintInfo (android-36 AnalogClock.java:134-139); the layout's
// literal is #FF000000 (testcolorstatelist1's default), probed via
// getDefaultColor() per the RefPtr-no-value-equals convention.
TEST_F(AnalogClockCts, SetDialTintList_FromXml) {
    Inflated in = inflateClocks();
    ASSERT_NE(nullptr, in.withAttrs);
    ASSERT_NE(nullptr, in.withAttrs->getDialTintList().get());
    ASSERT_EQ(0xFF000000, in.withAttrs->getDialTintList()->getDefaultColor());
}

// CTS testSetDialTintBlendMode: null default, the XML arm
// (android:dialTintMode="src_in" -> BlendMode.SRC_IN), the COLOR round trip,
// and the null clear. Port: BlendMode is the int face, null == -1.
TEST_F(AnalogClockCts, SetDialTintBlendMode) {
    AnalogClock clock(&App::getInstance());
    ASSERT_EQ(-1, clock.getDialTintBlendMode());  // AOSP assertNull

    Inflated in = inflateClocks();
    ASSERT_NE(nullptr, in.withAttrs);
    ASSERT_EQ((int)BlendMode::Mode::SRC_IN, in.withAttrs->getDialTintBlendMode());

    clock.setDialTintBlendMode(BlendMode::Mode::COLOR);
    in.withAttrs->setDialTintBlendMode(BlendMode::Mode::COLOR);
    ASSERT_EQ((int)BlendMode::Mode::COLOR, clock.getDialTintBlendMode());
    ASSERT_EQ((int)BlendMode::Mode::COLOR, in.withAttrs->getDialTintBlendMode());

    clock.setDialTintBlendMode(-1);  // AOSP setDialTintBlendMode(null)
    in.withAttrs->setDialTintBlendMode(-1);
    ASSERT_EQ(-1, clock.getDialTintBlendMode());
    ASSERT_EQ(-1, in.withAttrs->getDialTintBlendMode());
}

// CTS testSetHourHandTintList — round-trip half.
TEST_F(AnalogClockCts, SetHourHandTintList) {
    AnalogClock clock(&App::getInstance());
    ASSERT_EQ(nullptr, clock.getHourHandTintList().get());

    cdroid::RefPtr<ColorStateList> tintList =
            twoStateTint(internal::R::attr::state_checked, (int)Color::BLACK, (int)Color::WHITE);
    clock.setHourHandTintList(tintList);
    ASSERT_EQ(tintList, clock.getHourHandTintList());
    ASSERT_EQ((int)Color::WHITE, clock.getHourHandTintList()->getDefaultColor());

    clock.setHourHandTintList(nullptr);
    ASSERT_EQ(nullptr, clock.getHourHandTintList().get());
}

// CTS testSetHourHandTintList — the mClockWithAttrs half (R.color.testcolor1
// inflated as hand_hourTint; the layout's literal is #FFFF0000). The ctor
// resolves AnalogClock_hand_hourTint (android-36 :156-161).
TEST_F(AnalogClockCts, SetHourHandTintList_FromXml) {
    Inflated in = inflateClocks();
    ASSERT_NE(nullptr, in.withAttrs);
    ASSERT_NE(nullptr, in.withAttrs->getHourHandTintList().get());
    ASSERT_EQ(0xFFFF0000, in.withAttrs->getHourHandTintList()->getDefaultColor());
}

// CTS testSetHourHandTintBlendMode: null default, the XML arm
// (android:hand_hourTintMode="src_over" -> BlendMode.SRC_OVER), the COLOR_BURN
// round trip, and the null clear (int face, -1 == null).
TEST_F(AnalogClockCts, SetHourHandTintBlendMode) {
    AnalogClock clock(&App::getInstance());
    ASSERT_EQ(-1, clock.getHourHandTintBlendMode());  // AOSP assertNull

    Inflated in = inflateClocks();
    ASSERT_NE(nullptr, in.withAttrs);
    ASSERT_EQ((int)BlendMode::Mode::SRC_OVER, in.withAttrs->getHourHandTintBlendMode());

    clock.setHourHandTintBlendMode(BlendMode::Mode::COLOR_BURN);
    in.withAttrs->setHourHandTintBlendMode(BlendMode::Mode::COLOR_BURN);
    ASSERT_EQ((int)BlendMode::Mode::COLOR_BURN, clock.getHourHandTintBlendMode());
    ASSERT_EQ((int)BlendMode::Mode::COLOR_BURN, in.withAttrs->getHourHandTintBlendMode());

    clock.setHourHandTintBlendMode(-1);  // AOSP null
    in.withAttrs->setHourHandTintBlendMode(-1);
    ASSERT_EQ(-1, clock.getHourHandTintBlendMode());
    ASSERT_EQ(-1, in.withAttrs->getHourHandTintBlendMode());
}

// CTS testSetMinuteHandTintList — round-trip half (state_active entry).
TEST_F(AnalogClockCts, SetMinuteHandTintList) {
    AnalogClock clock(&App::getInstance());
    ASSERT_EQ(nullptr, clock.getMinuteHandTintList().get());

    cdroid::RefPtr<ColorStateList> tintList =
            twoStateTint(internal::R::attr::state_active, (int)Color::CYAN, (int)Color::BLUE);
    clock.setMinuteHandTintList(tintList);
    ASSERT_EQ(tintList, clock.getMinuteHandTintList());
    ASSERT_EQ((int)Color::BLUE, clock.getMinuteHandTintList()->getDefaultColor());

    clock.setMinuteHandTintList(nullptr);
    ASSERT_EQ(nullptr, clock.getMinuteHandTintList().get());
}

// CTS testSetMinuteHandTintList — the mClockWithAttrs half (R.color.testcolor2
// inflated as hand_minuteTint); layout literal #FF00FF00. The ctor resolves
// AnalogClock_hand_minuteTint (android-36 :178-183).
TEST_F(AnalogClockCts, SetMinuteHandTintList_FromXml) {
    Inflated in = inflateClocks();
    ASSERT_NE(nullptr, in.withAttrs);
    ASSERT_NE(nullptr, in.withAttrs->getMinuteHandTintList().get());
    ASSERT_EQ(0xFF00FF00, in.withAttrs->getMinuteHandTintList()->getDefaultColor());
}

// CTS testSetMinuteHandTintBlendMode: null default, the XML arm
// (android:hand_minuteTintMode="screen" -> BlendMode.SCREEN), the COLOR_DODGE
// round trip, and the null clear (int face, -1 == null).
TEST_F(AnalogClockCts, SetMinuteHandTintBlendMode) {
    AnalogClock clock(&App::getInstance());
    ASSERT_EQ(-1, clock.getMinuteHandTintBlendMode());  // AOSP assertNull

    Inflated in = inflateClocks();
    ASSERT_NE(nullptr, in.withAttrs);
    ASSERT_EQ((int)BlendMode::Mode::SCREEN, in.withAttrs->getMinuteHandTintBlendMode());

    clock.setMinuteHandTintBlendMode(BlendMode::Mode::COLOR_DODGE);
    in.withAttrs->setMinuteHandTintBlendMode(BlendMode::Mode::COLOR_DODGE);
    ASSERT_EQ((int)BlendMode::Mode::COLOR_DODGE, clock.getMinuteHandTintBlendMode());
    ASSERT_EQ((int)BlendMode::Mode::COLOR_DODGE, in.withAttrs->getMinuteHandTintBlendMode());

    clock.setMinuteHandTintBlendMode(-1);  // AOSP null
    in.withAttrs->setMinuteHandTintBlendMode(-1);
    ASSERT_EQ(-1, clock.getMinuteHandTintBlendMode());
    ASSERT_EQ(-1, in.withAttrs->getMinuteHandTintBlendMode());
}

// CTS testSetSecondHandTintList — round-trip half.
TEST_F(AnalogClockCts, SetSecondHandTintList) {
    AnalogClock clock(&App::getInstance());
    ASSERT_EQ(nullptr, clock.getSecondHandTintList().get());

    cdroid::RefPtr<ColorStateList> tintList =
            twoStateTint(internal::R::attr::state_checked, (int)Color::GREEN, (int)Color::BLUE);
    clock.setSecondHandTintList(tintList);
    ASSERT_EQ(tintList, clock.getSecondHandTintList());
    ASSERT_EQ((int)Color::BLUE, clock.getSecondHandTintList()->getDefaultColor());

    clock.setSecondHandTintList(nullptr);
    ASSERT_EQ(nullptr, clock.getSecondHandTintList().get());
}

// CTS testSetSecondHandTintList — the mClockWithAttrs half (R.color.testcolor3
// inflated as hand_secondTint); layout literal #FF0000FF. The ctor resolves
// AnalogClock_hand_secondTint (android-36 :197-202).
TEST_F(AnalogClockCts, SetSecondHandTintList_FromXml) {
    Inflated in = inflateClocks();
    ASSERT_NE(nullptr, in.withAttrs);
    ASSERT_NE(nullptr, in.withAttrs->getSecondHandTintList().get());
    ASSERT_EQ(0xFF0000FF, in.withAttrs->getSecondHandTintList()->getDefaultColor());
}

// CTS testSetSecondHandTintBlendMode: null default, the XML arm
// (android:hand_secondTintMode="add" -> BlendMode.PLUS), the DARKEN round
// trip, and the null clear (int face, -1 == null).
TEST_F(AnalogClockCts, SetSecondHandTintBlendMode) {
    AnalogClock clock(&App::getInstance());
    ASSERT_EQ(-1, clock.getSecondHandTintBlendMode());  // AOSP assertNull

    Inflated in = inflateClocks();
    ASSERT_NE(nullptr, in.withAttrs);
    ASSERT_EQ((int)BlendMode::Mode::PLUS, in.withAttrs->getSecondHandTintBlendMode());

    clock.setSecondHandTintBlendMode(BlendMode::Mode::DARKEN);
    in.withAttrs->setSecondHandTintBlendMode(BlendMode::Mode::DARKEN);
    ASSERT_EQ((int)BlendMode::Mode::DARKEN, clock.getSecondHandTintBlendMode());
    ASSERT_EQ((int)BlendMode::Mode::DARKEN, in.withAttrs->getSecondHandTintBlendMode());

    clock.setSecondHandTintBlendMode(-1);  // AOSP null
    in.withAttrs->setSecondHandTintBlendMode(-1);
    ASSERT_EQ(-1, clock.getSecondHandTintBlendMode());
    ASSERT_EQ(-1, in.withAttrs->getSecondHandTintBlendMode());
}

// Not portable (noted in the header ledger, no compiling body exists):
//   - testConstructorWithNullContext1/2/3: null Context* is UB, not an NPE.

}  // namespace
