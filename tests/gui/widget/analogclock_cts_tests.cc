// AOSP CTS AnalogClockTest port (android-16.0.0_r4).
// Source: /home/houzh/Android/Cts/tests/tests/widget/src/android/widget/cts/
// AnalogClockTest.java (Apache 2.0) — all 21 @Test methods mapped.
//
// FULL @Test LEDGER (21 AOSP methods -> 25 port entities):
//   EXECUTABLE (14):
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
//                                     ctor DOES read android:timeZone,
//                                     analogclock.cc:69-74)
//     testSetDialTintList ............ SetDialTintList (round-trip half) +
//                                     DISABLED_SetDialTintList_FromXml
//     testSetHourHandTintList ........ SetHourHandTintList (+ FromXml split)
//     testSetMinuteHandTintList ...... SetMinuteHandTintList (+ FromXml split)
//     testSetSecondHandTintList ...... SetSecondHandTintList (+ FromXml split)
//   DISABLED_ with evidence (4):
//     DISABLED_SetDialTintList_FromXml / DISABLED_SetHourHandTintList_FromXml /
//     DISABLED_SetMinuteHandTintList_FromXml / DISABLED_SetSecondHandTintList_FromXml
//       — the mClockWithAttrs halves assert the tint lists inflate from XML;
//         the port ctor reads only dial/hand drawables + timeZone
//         (analogclock.cc:62-75) and never resolves AnalogClock_dialTint /
//         hand_*Tint, while android-36 AnalogClock.java:134-212 reads all
//         four tint lists (and modes) in the constructor.
//   Not portable, noted (7):
//     testConstructorWithNullContext1/2/3 — AOSP expects an NPE; the port ctor
//       chain (View(ctx, ...) -> obtainStyledAttributes) derefs the Context*
//       unconditionally — pointer UB, not a throwable (same ledger entry as
//       the ImageView/ACTV null-Context ctors).
//     testSetDialTintBlendMode / testSetHourHandTintBlendMode /
//     testSetMinuteHandTintBlendMode / testSetSecondHandTintBlendMode —
//       AnalogClock exposes no set/get<Part>TintBlendMode at all (analogclock.h
//       public face; android-36 AnalogClock.java:281+ declares all eight);
//       apply() drops the blend-mode half outright (analogclock.cc:145-147,
//       the mHasTintBlendMode branch commented out, TintInfo carries no blend
//       state), so not even a compiling DISABLED_ body exists — the imageview
//       Icon-API note precedent.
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
//   - getTimeZone() null -> the empty string (the port's null spelling,
//     analogclock.h:46-49).
//   - The android-16 suite defines no MockAnalogClock subclass (the old
//     protected-hook pattern does not appear in this revision) — nothing to
//     expose.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <widget/analogclock.h>
#include <widget/internal_R.h>
#include <drawable/colorstatelist.h>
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
    clock.setDial(App::getInstance().getDrawable(
            gui_test::R::drawable::magenta_fill));

    Inflated in = inflateClocks();
    ASSERT_NE(nullptr, in.withAttrs);
    // The XML dial (blue_fill) is freed by the setter; magenta takes over.
    in.withAttrs->setDial(App::getInstance().getDrawable(
            gui_test::R::drawable::magenta_fill));
}

// CTS expects a NullPointerException; the port's setDial is null-guarded
// (delete-and-clear, analogclock.cc:156-169). adapted: the null dial is
// accepted without throwing — divergence noted, the no-crash shape kept.
TEST_F(AnalogClockCts, SetDialWithNull) {
    AnalogClock clock(&App::getInstance());
    clock.setDial(nullptr);
}

// CTS testSetHourHand (mClock + mClockWithAttrs arms).
// NB: the withAttrs arm replaces the XML hour hand — the port's setHourHand
// does NOT free the swapped-out drawable (analogclock.cc:183, unlike its
// sibling setters setDial/setMinuteHand/setSecondHand), so the green_fill
// instance is definite-lost. Framework gap recorded; AOSP relies on GC here.
TEST_F(AnalogClockCts, SetHourHand) {
    AnalogClock clock(&App::getInstance());
    clock.setHourHand(App::getInstance().getDrawable(
            gui_test::R::drawable::magenta_fill));

    Inflated in = inflateClocks();
    ASSERT_NE(nullptr, in.withAttrs);
    in.withAttrs->setHourHand(App::getInstance().getDrawable(
            gui_test::R::drawable::magenta_fill));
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
    clock.setMinuteHand(App::getInstance().getDrawable(
            gui_test::R::drawable::magenta_fill));

    Inflated in = inflateClocks();
    ASSERT_NE(nullptr, in.withAttrs);
    in.withAttrs->setMinuteHand(App::getInstance().getDrawable(
            gui_test::R::drawable::magenta_fill));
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
    clock.setSecondHand(App::getInstance().getDrawable(
            gui_test::R::drawable::magenta_fill));

    Inflated in = inflateClocks();
    ASSERT_NE(nullptr, in.withAttrs);
    in.withAttrs->setSecondHand(App::getInstance().getDrawable(
            gui_test::R::drawable::magenta_fill));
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
// mClockWithAttrs.getDialTintList())). Framework gap: the port ctor never
// resolves AnalogClock_dialTint (analogclock.cc:62-75 reads only dial/hand
// drawables + timeZone), while android-36 AnalogClock.java:134-147 reads
// dialTint into mDialTintInfo. The inflated clock's list is therefore null;
// the layout carries dialTint="#FF000000" (testcolorstatelist1's default).
// Enable when the ctor reads the tint attrs.
TEST_F(AnalogClockCts, DISABLED_SetDialTintList_FromXml) {
    Inflated in = inflateClocks();
    ASSERT_NE(nullptr, in.withAttrs);
    ASSERT_NE(nullptr, in.withAttrs->getDialTintList().get());
    ASSERT_EQ(0xFF000000, in.withAttrs->getDialTintList()->getDefaultColor());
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
// inflated as hand_hourTint). Same ctor gap as the dial arm above; the
// layout's literal is #FFFF0000. Enable when the ctor reads the tint attrs.
TEST_F(AnalogClockCts, DISABLED_SetHourHandTintList_FromXml) {
    Inflated in = inflateClocks();
    ASSERT_NE(nullptr, in.withAttrs);
    ASSERT_NE(nullptr, in.withAttrs->getHourHandTintList().get());
    ASSERT_EQ(0xFFFF0000, in.withAttrs->getHourHandTintList()->getDefaultColor());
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
// inflated as hand_minuteTint); layout literal #FF00FF00. Same ctor gap.
TEST_F(AnalogClockCts, DISABLED_SetMinuteHandTintList_FromXml) {
    Inflated in = inflateClocks();
    ASSERT_NE(nullptr, in.withAttrs);
    ASSERT_NE(nullptr, in.withAttrs->getMinuteHandTintList().get());
    ASSERT_EQ(0xFF00FF00, in.withAttrs->getMinuteHandTintList()->getDefaultColor());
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
// inflated as hand_secondTint); layout literal #FF0000FF. Same ctor gap.
TEST_F(AnalogClockCts, DISABLED_SetSecondHandTintList_FromXml) {
    Inflated in = inflateClocks();
    ASSERT_NE(nullptr, in.withAttrs);
    ASSERT_NE(nullptr, in.withAttrs->getSecondHandTintList().get());
    ASSERT_EQ(0xFF0000FF, in.withAttrs->getSecondHandTintList()->getDefaultColor());
}

// Not portable (noted in the header ledger, no compiling body exists):
//   - testConstructorWithNullContext1/2/3: null Context* is UB, not an NPE.
//   - testSetDialTintBlendMode / testSetHourHandTintBlendMode /
//     testSetMinuteHandTintBlendMode / testSetSecondHandTintBlendMode:
//     AnalogClock has no *TintBlendMode API (analogclock.h public face);
//     android-36 AnalogClock.java:281+ declares the eight accessors and the
//     ctor (:140-147 etc.) reads the *TintMode attrs — apply() drops the
//     blend half (analogclock.cc:145-147). Recorded in framework_gaps.

}  // namespace
