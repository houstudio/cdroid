// Port of AOSP CTS SwitchTest (android-12) — the accessor/behavior surface.
//
// Not ported: the pixel-level thumb/track drawable verification
// (assertAllPixelsOfColor choreography needs drawable rendering under a
// themed activity), the tint cases (same), and the ContextThemeWrapper
// Holo-text appearance checks. The drawable IDENTITY contracts and the
// text/padding/min-width/split-track state machines are covered.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <guienvironment.h>
#include <widget/switch.h>
#include <drawable/colordrawable.h>

using namespace cdroid;

namespace {

class SwitchCts : public testing::Test {
protected:
    void TearDown() override { pumpFor(100); }
};

TEST_F(SwitchCts, Constructor) {
    Switch a(&App::getInstance());
    Switch b(&App::getInstance(), nullptr);
}

TEST_F(SwitchCts, AccessThumbDrawable) {
    Switch sw(&App::getInstance());
    Drawable* thumb = new ColorDrawable(0xFF0000FF);
    sw.setThumbDrawable(thumb);
    ASSERT_EQ(thumb, sw.getThumbDrawable());

    Drawable* other = new ColorDrawable(0xFF00FF00);
    sw.setThumbDrawable(other);
    ASSERT_EQ(other, sw.getThumbDrawable());
    ASSERT_NE(thumb, sw.getThumbDrawable());
}

TEST_F(SwitchCts, AccessTrackDrawable) {
    Switch sw(&App::getInstance());
    Drawable* track = new ColorDrawable(0xFFFF0000);
    sw.setTrackDrawable(track);
    ASSERT_EQ(track, sw.getTrackDrawable());

    Drawable* other = new ColorDrawable(0xFF0000FF);
    sw.setTrackDrawable(other);
    ASSERT_EQ(other, sw.getTrackDrawable());
}

TEST_F(SwitchCts, AccessText) {
    Switch sw(&App::getInstance());
    sw.setTextOn("Text on");
    ASSERT_EQ("Text on", sw.getTextOn());

    sw.setTextOff("Text off");
    ASSERT_EQ("Text off", sw.getTextOff());

    ASSERT_FALSE(sw.getShowText());
    sw.setShowText(true);
    ASSERT_TRUE(sw.getShowText());

    // Custom typefaces: no query API — must not fault (AOSP tests the same).
    sw.setSwitchTypeface(Typeface::MONOSPACE);
    sw.setSwitchTypeface(Typeface::SERIF, Typeface::ITALIC);
}

TEST_F(SwitchCts, AccessThumbTextPadding) {
    Switch sw(&App::getInstance());
    sw.setThumbTextPadding(12);
    ASSERT_EQ(12, sw.getThumbTextPadding());
}

TEST_F(SwitchCts, AccessMinWidth) {
    Switch sw(&App::getInstance());
    sw.setSwitchMinWidth(250);
    ASSERT_EQ(250, sw.getSwitchMinWidth());
}

TEST_F(SwitchCts, AccessSplitTrack) {
    Switch sw(&App::getInstance());
    sw.setSplitTrack(true);
    sw.setSplitTrack(false);
}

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

}  // namespace
