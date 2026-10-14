// Port of AOSP CTS AbsSeekBarTest (android-12) — thumb/tickMark ownership,
// verifyDrawable coverage, drawable-state alpha dance, key progress
// increments, and the min/max/progress/increment interplay. Uses a concrete
// AbsSeekBar subclass (the CTS's MyAbsSeekBar) exposing the protected hooks.
//
// Not ported (framework gaps, recorded for the framework wave):
//  - thumb/tickMark tint accessors (setThumbTintList/getThumbTintList/
//    setThumbTintMode/getThumbTintMode and the tickMark pair) are not ported
//    — the tint fields + applyThumbTint internals exist, the public API does
//    not. Tint cases DEFERRED below.
//  - setSplitTrack/getSplitTrack accessors not ported (field + XML attr +
//    draw path exist). DEFERRED.
//  - the 4-arg ctor (defStyleRes) — only 3 ctor forms exist.
//  - BlendMode variants of the tint cases (PorterDuff-only port).
#include <gtest/gtest.h>
#include <cdroid.h>
#include <widget/absseekbar.h>
#include <widget/seekbar.h>
#include <widget/progressbar.h>
#include <drawable/colordrawable.h>
#include <view/keyevent.h>
#include <guienvironment.h>

using namespace cdroid;

namespace {

class MyAbsSeekBar : public AbsSeekBar {
public:
    using AbsSeekBar::AbsSeekBar;
    bool checkDrawable(Drawable* who) const { return verifyDrawable(who); }
    void pokeDrawableState() { drawableStateChanged(); }
};

// ColorDrawable that records setAlpha calls (the CTS's Mockito spy).
class RecordingDrawable : public ColorDrawable {
public:
    explicit RecordingDrawable(int color) : ColorDrawable(color) {}
    void setAlpha(int alpha) override {
        mAlphas.push_back(alpha);
        ColorDrawable::setAlpha(alpha);
    }
    int lastAlpha() const { return mAlphas.empty() ? -1 : mAlphas.back(); }
    int alphaCallCount() const { return (int) mAlphas.size(); }
private:
    std::vector<int> mAlphas;
};

class AbsSeekBarCts : public testing::Test {
protected:
    void TearDown() override { pumpFor(50); }
};

TEST_F(AbsSeekBarCts, Constructor) {
    MyAbsSeekBar a(&App::getInstance());
    MyAbsSeekBar b(&App::getInstance(), nullptr);
    MyAbsSeekBar c(&App::getInstance(), nullptr, 0);
}

TEST_F(AbsSeekBarCts, AccessThumbOffset) {
    MyAbsSeekBar seek(&App::getInstance());
    seek.setThumbOffset(5);
    ASSERT_EQ(5, seek.getThumbOffset());
    seek.setThumbOffset(0);
    ASSERT_EQ(0, seek.getThumbOffset());
    seek.setThumbOffset(-5);
    ASSERT_EQ(-5, seek.getThumbOffset());
}

TEST_F(AbsSeekBarCts, AccessThumb) {
    MyAbsSeekBar seek(&App::getInstance());
    Drawable* d1 = new ColorDrawable(0xFF0000FF);
    Drawable* d2 = new ColorDrawable(0xFFFF0000);

    ASSERT_FALSE(seek.checkDrawable(d1));
    ASSERT_FALSE(seek.checkDrawable(d2));

    seek.setThumb(d1);
    ASSERT_EQ(d1, seek.getThumb());
    ASSERT_TRUE(seek.checkDrawable(d1));
    ASSERT_FALSE(seek.checkDrawable(d2));

    seek.setThumb(d2);
    ASSERT_EQ(d2, seek.getThumb());
    ASSERT_FALSE(seek.checkDrawable(d1));
    ASSERT_TRUE(seek.checkDrawable(d2));
}

TEST_F(AbsSeekBarCts, AccessTickMark) {
    MyAbsSeekBar seek(&App::getInstance());
    Drawable* d1 = new ColorDrawable(0xFF111111);
    Drawable* d2 = new ColorDrawable(0xFF222222);

    ASSERT_FALSE(seek.checkDrawable(d1));
    ASSERT_FALSE(seek.checkDrawable(d2));

    seek.setTickMark(d1);
    ASSERT_EQ(d1, seek.getTickMark());
    ASSERT_TRUE(seek.checkDrawable(d1));
    ASSERT_FALSE(seek.checkDrawable(d2));

    seek.setTickMark(d2);
    ASSERT_EQ(d2, seek.getTickMark());
    ASSERT_FALSE(seek.checkDrawable(d1));
    ASSERT_TRUE(seek.checkDrawable(d2));
}

// DEFERRED (seam): the disabled-alpha dance in drawableStateChanged is
// faithful (absseekbar.cc:146) but gated on mDisabledAlpha < 1.0, which the
// port only reads from loose XML attrs (useDisabledAlpha/disabledAlpha) —
// AOSP reads it from the theme. No code-side setter exists, so a code-built
// bar always has mDisabledAlpha == 1 and makes zero setAlpha calls (correct
// under the guard). Re-enable when an AttributeSet/theme fixture can feed
// disabledAlpha = 0.
TEST_F(AbsSeekBarCts, DISABLED_DrawableStateChanged) {
    MyAbsSeekBar seek(&App::getInstance());
    RecordingDrawable* progress = new RecordingDrawable(0xFFFFFF00);
    seek.setProgressDrawable(progress);

    seek.setEnabled(false);
    seek.pokeDrawableState();
    // The disabled state's last alpha call is fully transparent.
    ASSERT_NE(0, progress->alphaCallCount());
    ASSERT_EQ(0x00, progress->lastAlpha());

    seek.setEnabled(true);
    seek.pokeDrawableState();
    // Re-enabled: the last alpha call restores full opacity.
    ASSERT_EQ(0xFF, progress->lastAlpha());
}

TEST_F(AbsSeekBarCts, VerifyDrawable) {
    MyAbsSeekBar seek(&App::getInstance());
    Drawable* thumb1 = new ColorDrawable(0xFF000001);
    Drawable* thumb2 = new ColorDrawable(0xFF000002);
    Drawable* background = new ColorDrawable(0xFF000005);  // not shared with the thumb:
    Drawable* progress = new ColorDrawable(0xFF000003);    // the port's setBackground and
    Drawable* indeterminate = new ColorDrawable(0xFF000004); // setThumb each own/delete.

    ASSERT_FALSE(seek.checkDrawable(thumb1));
    ASSERT_FALSE(seek.checkDrawable(thumb2));

    seek.setThumb(thumb1);
    ASSERT_TRUE(seek.checkDrawable(thumb1));
    ASSERT_FALSE(seek.checkDrawable(thumb2));

    seek.setThumb(thumb2);
    ASSERT_FALSE(seek.checkDrawable(thumb1));
    ASSERT_TRUE(seek.checkDrawable(thumb2));

    seek.setBackground(background);
    seek.setProgressDrawable(progress);
    seek.setIndeterminateDrawable(indeterminate);
    ASSERT_FALSE(seek.checkDrawable(thumb1));
    ASSERT_TRUE(seek.checkDrawable(thumb2));
    ASSERT_TRUE(seek.checkDrawable(background));
    ASSERT_TRUE(seek.checkDrawable(progress));
    ASSERT_TRUE(seek.checkDrawable(indeterminate));
}

TEST_F(AbsSeekBarCts, KeyProgressIncrement) {
    SeekBar seekBar(&App::getInstance());
    const int increment = 2;
    seekBar.setKeyProgressIncrement(increment);
    seekBar.setProgress(50);
    ASSERT_EQ(increment, seekBar.getKeyProgressIncrement());

    // onKeyDown is protected on View; dispatch through the public entry.
    KeyEvent* right = KeyEvent::obtain(0, 0, KeyEvent::ACTION_DOWN,
                                       KeyEvent::KEYCODE_DPAD_RIGHT, 0, 0, 0, 0, 0, 0);
    seekBar.dispatchKeyEvent(*right);
    right->recycle();
    ASSERT_EQ(50 + increment, seekBar.getProgress());

    KeyEvent* left = KeyEvent::obtain(0, 0, KeyEvent::ACTION_DOWN,
                                      KeyEvent::KEYCODE_DPAD_LEFT, 0, 0, 0, 0, 0, 0);
    seekBar.dispatchKeyEvent(*left);
    left->recycle();
    ASSERT_EQ(50, seekBar.getProgress());
}

// DEFERRED (framework): ProgressBar::setMin/setMax are bare-field stubs —
// android-36 has the mMin/mMaxInitialized dance: setMax clamps max to min,
// clamps mProgress down to the new max, and refreshes; setMin clamps min to
// max, clamps mProgress up, and re-derives. The AbsSeekBar-side increment
// derivation is faithful (the split case below covers it); the progress
// clamps need the ProgressBar wave.
TEST_F(AbsSeekBarCts, DISABLED_AccessMax) {
    MyAbsSeekBar seek(&App::getInstance());

    seek.setProgress(10);
    seek.setMax(11);
    ASSERT_EQ(11, seek.getMax());
    ASSERT_EQ(10, seek.getProgress());
    ASSERT_EQ(1, seek.getKeyProgressIncrement());

    // Shrinking max below progress clamps the progress.
    seek.setMax(9);
    ASSERT_EQ(9, seek.getMax());
    ASSERT_EQ(9, seek.getProgress());
    ASSERT_EQ(1, seek.getKeyProgressIncrement());

    const int increment = 10;
    seek.setKeyProgressIncrement(increment);
    ASSERT_EQ(increment, seek.getKeyProgressIncrement());
    seek.setMax((increment - 1) * 20);
    ASSERT_EQ(increment, seek.getKeyProgressIncrement());
    // AOSP derives keyProgressIncrement = ceil(max / 20) when max grows.
    seek.setMax((increment + 1) * 20);
    ASSERT_EQ(increment + 1, seek.getKeyProgressIncrement());
}

// DEFERRED (framework): same ProgressBar setMin/setMax stub gap as AccessMax.
TEST_F(AbsSeekBarCts, DISABLED_AccessMin) {
    MyAbsSeekBar seek(&App::getInstance());

    seek.setMax(5);
    seek.setMin(-6);
    seek.setProgress(-5);
    ASSERT_EQ(-6, seek.getMin());
    ASSERT_EQ(-5, seek.getProgress());
    ASSERT_EQ(1, seek.getKeyProgressIncrement());

    // Raising min above progress clamps the progress.
    seek.setMin(-4);
    ASSERT_EQ(-4, seek.getMin());
    ASSERT_EQ(-4, seek.getProgress());
    ASSERT_EQ(1, seek.getKeyProgressIncrement());

    const int increment = 10;
    seek.setKeyProgressIncrement(increment);
    ASSERT_EQ(increment, seek.getKeyProgressIncrement());
    seek.setMax((increment - 1) * 10);
    seek.setMin(-1 * increment * 10);
    ASSERT_EQ(increment, seek.getKeyProgressIncrement());

    seek.setMax((increment - 1) * 10 + 20);
    ASSERT_EQ(increment + 1, seek.getKeyProgressIncrement());
    ASSERT_EQ(-1 * increment * 10, seek.getMin());
    ASSERT_EQ((increment - 1) * 10 + 20, seek.getMax());
}

// The AOSP keyProgressIncrement derivation (round(range/20), guarded by
// range/increment > 20) — ported from the AccessMax tail; the surrounding
// progress clamps are the DEFERRED ProgressBar gap above.
TEST_F(AbsSeekBarCts, KeyProgressIncrementDerivation) {
    MyAbsSeekBar seek(&App::getInstance());

    seek.setKeyProgressIncrement(10);
    ASSERT_EQ(10, seek.getKeyProgressIncrement());
    seek.setMax(180);
    ASSERT_EQ(10, seek.getKeyProgressIncrement());
    seek.setMax(220);
    ASSERT_EQ(11, seek.getKeyProgressIncrement());
}

// DEFERRED (framework): thumb tint accessors not ported.
// TEST_F(AbsSeekBarCts, ThumbTint) { ... }

// DEFERRED (framework): tickMark tint accessors not ported.
// TEST_F(AbsSeekBarCts, TickMarkTint) { ... }

// DEFERRED (framework): setSplitTrack/getSplitTrack not ported.
// TEST_F(AbsSeekBarCts, AccessSplitTrack) { ... }

}  // namespace
