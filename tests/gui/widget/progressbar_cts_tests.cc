// AOSP CTS ProgressBarTest port (android-16).
// Source: /home/houzh/Android/Cts/tests/tests/widget/src/android/widget/cts/
//   ProgressBarTest.java (Apache 2.0) — all 26 @Test methods EXECUTABLE
//   (the 2 formerly-DISABLED evidence chains and 3 not-portable notes were
//   un-gated once the framework gaps landed: the 4-arg ctor, isAnimating,
//   setInterpolator(Context, int), the indeterminate-tint family, the four
//   BlendMode tint pairs, and ProgressBar.SavedState). Plus the out-of-suite
//   ProgressBarDrawableContainerTest mutate case, carried DISABLED from the
//   previous wave for coverage continuity.
//
// FULL @Test LEDGER (AOSP method -> status/mapping):
//   testConstructor .................. EXECUTABLE Constructor
//        The three ctor forms + the nine defStyleAttr attr arms + the
//        seventeen 4-arg arms (defStyleRes = android.R.style.Widget_*) over
//        the now-ported ProgressBar(Context, AttributeSet, int, int) ctor
//        (it delegates to the 3-arg body — the port's single attr-resolution
//        seam; defStyleAttr carries the style resolution, defStyleRes is
//        absorbed).
//   testSetIndeterminate ............. EXECUTABLE SetIndeterminate
//   testQueryAnimationState .......... EXECUTABLE QueryAnimationState
//        isAnimating() is ported (AOSP android-36 ProgressBar.java:2412-2414,
//        the exact `isIndeterminate() && getWindowVisibility() == VISIBLE &&
//        isShown()` expression over the port's faces).
//   testAccessIndeterminateDrawable .. EXECUTABLE AccessIndeterminateDrawable
//        The Mockito draw spy (never() then atLeastOnce() after draw) maps
//        to the recording drawable's drawCalls counter; the CTS
//        mProgressBar.draw(new Canvas()) maps to bar.draw(Canvas(64,64)) —
//        View::draw is public virtual (view.h:984) and a fresh view carries
//        no PFLAG_DIRTY_OPAQUE, so onDraw -> drawTrack -> mCurrentDrawable
//        runs unattached.
//   testAccessProgressDrawable ....... EXECUTABLE AccessProgressDrawable
//        (same draw-spy mapping on the determinate horizontal bar)
//   testAccessCurrentDrawable ........ EXECUTABLE AccessCurrentDrawable
//        getCurrentDrawable() is protected in the port, public in AOSP —
//        exposed through the TestProgressBar subclass (visibility-only
//        divergence, test-side mapping).
//   testAccessProgress ............... EXECUTABLE AccessProgress
//   testAccessSecondaryProgress ...... EXECUTABLE AccessSecondaryProgress
//   testIncrementProgressBy .......... EXECUTABLE IncrementProgressBy
//   testIncrementSecondaryProgressBy . EXECUTABLE IncrementSecondaryProgressBy
//   testAccessInterpolator ........... EXECUTABLE AccessInterpolator
//        The default LinearInterpolator materializes in startAnimation()'s
//        tween branch (progressbar.cc:919-921), which never runs for
//        Animatable indeterminate drawables (every framework indeterminate
//        drawable is one, on AOSP Material and here) — driven with a plain
//        drawable on an attached bar. The third leg rides the now-ported
//        setInterpolator(Context, int) over the framework
//        R::anim::accelerate_interpolator resource (AOSP 36:2023-2025;
//        AnimationUtils cache, borrowed pointer).
//   testSetVisibility ................ EXECUTABLE SetVisibility
//   testInvalidateDrawable ........... EXECUTABLE InvalidateDrawable
//        The spy's invalidate(anyInt x4) verify maps to counting overrides
//        of BOTH virtual invalidate overloads (view.h:990-991): a verified
//        drawable routes to invalidate(const Rect&) with the dirty bounds,
//        an unverified one falls to View::invalidateDrawable, which
//        re-checks verifyDrawable and no-ops. The CTS tail re-registers
//        mockDrawable1/mockDrawable2 as indeterminate/progress drawables —
//        AOSP's GC tolerates one drawable under two owners (background +
//        indeterminate); the port frees on swap, so fresh instances carry
//        those arms.
//   testPostInvalidate ............... EXECUTABLE PostInvalidate
//        (protected in the port — subclass exposure)
//   testAccessMax .................... EXECUTABLE AccessMax
//   testProgressTint ................. EXECUTABLE ProgressTint
//        Inflated readback via the ported progressbar_tint layout (the CTS
//        R.id.progress_tint bar of progressbar_layout.xml); the Mockito
//        setTintList verifies map to RecordingTintDrawable counters; the
//        reset(null/reinstall) tail uses a fresh instance because the port
//        DELETES the swapped-out drawable (AOSP's GC lets the CTS reuse the
//        spy).
//   testProgressTintBlendMode ........ EXECUTABLE ProgressTintBlendMode
//        The API-29 BlendMode twins of testProgressTint's mode arms over the
//        now-ported set/get{Progress,ProgressBackground,SecondaryProgress}
//        TintBlendMode int faces (-1 == null; the stored ordinal backs both
//        the PorterDuff and the BlendMode getter families).
//   testIndeterminateTint ............ EXECUTABLE IndeterminateTint
//        The now-ported indeterminate-tint family (setIndeterminateTintList
//        :789, setIndeterminateTintMode :822 delegating to the blend twin
//        :839) + applyIndeterminateTint (:880). ADAPTED readback leg: the
//        CTS's R.id.indeterminate_tint inflated bar needs an
//        indeterminate-tint attr layout asset (out of this wave's file
//        scope); the setter path registers the same ProgressTintInfo fields
//        the ctor populates, so readback is asserted through it.
//   testIndeterminateTintBlendMode ... EXECUTABLE IndeterminateTintBlendMode
//        (same adaptation; blend faces, BlendMode.LIGHTEN = 17)
//   testVerifyDrawable ............... EXECUTABLE VerifyDrawable
//        The CTS's R.drawable.blue/red/yellow map to ColorDrawables —
//        identity is all the case observes.
//   testOnSaveAndRestoreInstanceState  EXECUTABLE OnSaveAndRestoreInstanceState
//        ProgressBar.SavedState + the state pair are ported (AOSP android-36
//        ProgressBar.java:2256/2296/2308; the Spinner SavedState port
//        28ac4d7d2 three-layer machine). The returned parcel is
//        caller-owned (deleted below; the EMPTY_STATE sentinel is not).
//   testGetAndSetMinWidth ............ EXECUTABLE GetAndSetMinWidth
//   testGetAndSetMaxWidth ............ EXECUTABLE GetAndSetMaxWidth
//   testGetAndSetMinHeight ........... EXECUTABLE GetAndSetMinHeight
//   testGetAndSetMaxHeight ........... EXECUTABLE GetAndSetMaxHeight
//   testAnimationNotOverwriteNewProgress EXECUTABLE AnimationNotOverwriteNewProgress
//        AOSP waitForIdleSync + SystemClock.sleep(80) maps to pumpFor(300)
//        (the port's tween window is PROGRESS_ANIM_DURATION = 80ms,
//        progressbar.h:33); the layer unwrap (LayerDrawable ->
//        android.R.id.progress) rides cdroid::internal::R::id::progress.
//
// CDROID mappings:
//   - ProgressBarCtsActivity's five bars (progressbar_layout.xml): the two
//     under test are code-built — progress (Widget.Material.Light.ProgressBar,
//     circular, indeterminateOnly=true) -> circular(); progress_horizontal
//     (Widget.Material.Light.ProgressBar.Horizontal, determinate, max=100
//     from initProgressBar, progressbar.cc:407) -> horizontal(); the tint
//     bars ride the ported progressbar_tint layout; the MockProgressBar
//     (progress_custom) is the TestProgressBar subclass. The layout sets no
//     progress/max/secondaryProgress values.
//   - Ownership: drawables handed to setters are HOST-OWNED (setters free
//     the old, the dtor frees installed — never delete what was handed to a
//     view). AOSP's GC-driven mock reuse maps to fresh instances, per case.
//   - Mockito spies -> recording counter subclasses.
//   - Stage attaches use FrameLayout::LayoutParams (the content pane's own
//     type; raw ViewGroup::LayoutParams gets copied and leaks — the
//     imageview suite's vg definite-lost record).
#include <gtest/gtest.h>
#include <memory>
#include <cdroid.h>
#include <widget/progressbar.h>
#include <widget/internal_R.h>
#include <widget/framelayout.h>
#include <drawable/colordrawable.h>
#include <drawable/colorstatelist.h>
#include <drawable/drawablecontainer.h>
#include <drawable/layerdrawable.h>
#include <core/canvas.h>
#include <core/porterduff.h>
#include <animation/interpolators.h>
#include <view/layoutinflater.h>
#include <guienvironment.h>
#include "R.h"

using namespace cdroid;

namespace {

// The CTS's MockProgressBar: exposes the protected-in-port hooks the Java
// test reached through a public-on-AOSP surface (getCurrentDrawable,
// postInvalidate) or a subclass (verifyDrawable).
class TestProgressBar : public ProgressBar {
public:
    using ProgressBar::ProgressBar;
    Drawable* currentDrawable() const { return getCurrentDrawable(); }
    bool checkDrawable(Drawable* who) const { return verifyDrawable(who); }
    void pokePostInvalidate() { postInvalidate(); }
};

// The CTS testInvalidateDrawable spy: `spy(new ProgressBar(mActivity))`
// verifies invalidate(anyInt x4) through the spy. The port's
// ProgressBar::invalidateDrawable routes a verified drawable to
// invalidate(const Rect&) and defers an unverified one to
// View::invalidateDrawable (which itself no-ops), so counting BOTH virtual
// invalidate overloads observes the identical contract.
class SpyProgressBar : public TestProgressBar {
public:
    using TestProgressBar::TestProgressBar;
    using ProgressBar::invalidateDrawable;   // protected -> public (AOSP face)

    int invalidateCalls = 0;
    void invalidate(const Rect& dirty) override {
        invalidateCalls++;
        ProgressBar::invalidate(dirty);
    }
    void invalidate(int l, int t, int w, int h) override {
        invalidateCalls++;
        ProgressBar::invalidate(l, t, w, h);
    }
};

// ColorDrawable that records tint application and draws (the CTS's Mockito
// spies on ColorDrawable).
class RecordingTintDrawable : public ColorDrawable {
public:
    cdroid::RefPtr<ColorStateList> lastTintList;
    int tintListCalls = 0;
    int drawCalls = 0;
    explicit RecordingTintDrawable(int color) : ColorDrawable(color) {}
    void setTintList(const cdroid::RefPtr<ColorStateList>& tint) override {
        tintListCalls++;
        lastTintList = tint;
        ColorDrawable::setTintList(tint);
    }
    void draw(Canvas& canvas) override {
        drawCalls++;
        ColorDrawable::draw(canvas);
    }
};

class ProgressBarCts : public testing::Test {
protected:
    void TearDown() override { pumpFor(50); }

    // The CTS activity's two bars: R.id.progress (default circular style,
    // indeterminateOnly=true) and R.id.progress_horizontal (horizontal
    // style, determinate, max=100).
    static ProgressBar* circular() { return new ProgressBar(&App::getInstance()); }
    static ProgressBar* horizontal() {
        return new ProgressBar(&App::getInstance(), nullptr,
                cdroid::internal::R::attr::progressBarStyleHorizontal);
    }
};

TEST_F(ProgressBarCts, Constructor) {
    // The CTS's first block: plain + defStyleAttr attr forms.
    ProgressBar a(&App::getInstance());
    ProgressBar b(&App::getInstance(), nullptr);
    ProgressBar c(&App::getInstance(), nullptr,
                  cdroid::internal::R::attr::progressBarStyle);
    ProgressBar d(&App::getInstance(), nullptr,
                  cdroid::internal::R::attr::progressBarStyleHorizontal);
    ProgressBar e(&App::getInstance(), nullptr,
                  cdroid::internal::R::attr::progressBarStyleInverse);
    ProgressBar f(&App::getInstance(), nullptr,
                  cdroid::internal::R::attr::progressBarStyleLarge);
    ProgressBar g(&App::getInstance(), nullptr,
                  cdroid::internal::R::attr::progressBarStyleLargeInverse);
    ProgressBar h(&App::getInstance(), nullptr,
                  cdroid::internal::R::attr::progressBarStyleSmall);
    ProgressBar i(&App::getInstance(), nullptr,
                  cdroid::internal::R::attr::progressBarStyleSmallInverse);
    ProgressBar j(&App::getInstance(), nullptr,
                  cdroid::internal::R::attr::progressBarStyleSmallTitle);
    ProgressBar k(&App::getInstance(), nullptr, 0);

    // The CTS's second block: the seventeen 4-arg (defStyleAttr=0,
    // defStyleRes=style id) forms, over the now-ported
    // ProgressBar(Context, AttributeSet, int, int) ctor.
    ProgressBar l(&App::getInstance(), nullptr, 0,
                  cdroid::internal::R::style::Widget_DeviceDefault_Light_ProgressBar);
    ProgressBar m(&App::getInstance(), nullptr, 0,
                  cdroid::internal::R::style::Widget_DeviceDefault_Light_ProgressBar_Horizontal);
    ProgressBar n(&App::getInstance(), nullptr, 0,
                  cdroid::internal::R::style::Widget_DeviceDefault_Light_ProgressBar_Inverse);
    ProgressBar o(&App::getInstance(), nullptr, 0,
                  cdroid::internal::R::style::Widget_DeviceDefault_Light_ProgressBar_Large);
    ProgressBar p(&App::getInstance(), nullptr, 0,
                  cdroid::internal::R::style::Widget_DeviceDefault_Light_ProgressBar_Large_Inverse);
    ProgressBar q(&App::getInstance(), nullptr, 0,
                  cdroid::internal::R::style::Widget_DeviceDefault_Light_ProgressBar_Small);
    ProgressBar r(&App::getInstance(), nullptr, 0,
                  cdroid::internal::R::style::Widget_DeviceDefault_Light_ProgressBar_Small_Inverse);
    ProgressBar s(&App::getInstance(), nullptr, 0,
                  cdroid::internal::R::style::Widget_DeviceDefault_Light_ProgressBar_Small_Title);
    ProgressBar t(&App::getInstance(), nullptr, 0,
                  cdroid::internal::R::style::Widget_Material_Light_ProgressBar);
    ProgressBar u(&App::getInstance(), nullptr, 0,
                  cdroid::internal::R::style::Widget_Material_Light_ProgressBar_Horizontal);
    ProgressBar v(&App::getInstance(), nullptr, 0,
                  cdroid::internal::R::style::Widget_Material_Light_ProgressBar_Inverse);
    ProgressBar w(&App::getInstance(), nullptr, 0,
                  cdroid::internal::R::style::Widget_Material_Light_ProgressBar_Large);
    ProgressBar x(&App::getInstance(), nullptr, 0,
                  cdroid::internal::R::style::Widget_Material_Light_ProgressBar_Large_Inverse);
    ProgressBar y(&App::getInstance(), nullptr, 0,
                  cdroid::internal::R::style::Widget_Material_Light_ProgressBar_Small);
    ProgressBar z(&App::getInstance(), nullptr, 0,
                  cdroid::internal::R::style::Widget_Material_Light_ProgressBar_Small_Inverse);
    ProgressBar aa(&App::getInstance(), nullptr, 0,
                  cdroid::internal::R::style::Widget_Material_Light_ProgressBar_Small_Title);
}

TEST_F(ProgressBarCts, SetIndeterminate) {
    std::unique_ptr<ProgressBar> progress(circular());
    ASSERT_TRUE(progress->isIndeterminate());

    progress->setIndeterminate(true);
    ASSERT_TRUE(progress->isIndeterminate());

    progress->setIndeterminate(false);
    // The default circular style is indeterminateOnly: it cannot leave the
    // indeterminate state (AOSP setIndeterminate guard).
    ASSERT_TRUE(progress->isIndeterminate());

    std::unique_ptr<ProgressBar> progressHorizontal(horizontal());
    ASSERT_FALSE(progressHorizontal->isIndeterminate());

    progressHorizontal->setIndeterminate(true);
    ASSERT_TRUE(progressHorizontal->isIndeterminate());

    progressHorizontal->setIndeterminate(false);
    ASSERT_FALSE(progressHorizontal->isIndeterminate());
}

TEST_F(ProgressBarCts, AccessIndeterminateDrawable) {
    std::unique_ptr<ProgressBar> progress(circular());
    auto* mockProgressDrawable = new RecordingTintDrawable(0xFFFFFF00);  // YELLOW
    progress->setIndeterminateDrawable(mockProgressDrawable);
    ASSERT_EQ(mockProgressDrawable, progress->getIndeterminateDrawable());
    // verify(..., never()).draw(any(Canvas.class))
    EXPECT_EQ(0, mockProgressDrawable->drawCalls);

    // mProgressBar.draw(new Canvas()): an offscreen canvas; the indeterminate
    // bar's current drawable IS the installed one (setIndeterminateDrawable
    // swapped it in), so View::draw -> onDraw -> drawTrack reaches it.
    Canvas canvas(64, 64);
    progress->draw(canvas);
    // verify(..., atLeastOnce()).draw(any(Canvas.class))
    EXPECT_GE(mockProgressDrawable->drawCalls, 1);

    // exceptional value — the port deletes a replaced drawable (AOSP relies
    // on GC): the recording instance is not touched after this point.
    progress->setIndeterminateDrawable(nullptr);
    ASSERT_EQ(nullptr, progress->getIndeterminateDrawable());
}

TEST_F(ProgressBarCts, AccessProgressDrawable) {
    std::unique_ptr<ProgressBar> bar(horizontal());
    auto* mockProgressDrawable = new RecordingTintDrawable(0xFF0000FF);  // BLUE
    bar->setProgressDrawable(mockProgressDrawable);
    ASSERT_EQ(mockProgressDrawable, bar->getProgressDrawable());
    // verify(..., never()).draw(any(Canvas.class))
    EXPECT_EQ(0, mockProgressDrawable->drawCalls);

    // mProgressBarHorizontal.draw(new Canvas()): the determinate bar's
    // current drawable IS the installed progress drawable.
    Canvas canvas(64, 64);
    bar->draw(canvas);
    // verify(..., atLeastOnce()).draw(any(Canvas.class))
    EXPECT_GE(mockProgressDrawable->drawCalls, 1);

    // exceptional value — port frees on swap (AOSP: GC).
    bar->setProgressDrawable(nullptr);
    ASSERT_EQ(nullptr, bar->getProgressDrawable());
}

TEST_F(ProgressBarCts, AccessCurrentDrawable) {
    // getCurrentDrawable() is protected in the port (public in AOSP) — the
    // TestProgressBar exposure above.
    TestProgressBar bar(&App::getInstance(), nullptr,
                        cdroid::internal::R::attr::progressBarStyleHorizontal);
    Drawable* progressDrawable = new ColorDrawable(0xFF0000FF);
    Drawable* indeterminateDrawable = new ColorDrawable(0xFFFF0000);
    bar.setProgressDrawable(progressDrawable);
    bar.setIndeterminateDrawable(indeterminateDrawable);

    bar.setIndeterminate(false);
    ASSERT_EQ(progressDrawable, bar.currentDrawable());
    bar.setIndeterminate(true);
    ASSERT_EQ(indeterminateDrawable, bar.currentDrawable());
}

TEST_F(ProgressBarCts, AccessProgress) {
    std::unique_ptr<ProgressBar> bar(horizontal());
    ASSERT_EQ(0, bar->getProgress());

    const int maxProgress = bar->getMax();
    // normal value
    bar->setProgress(maxProgress >> 1);
    ASSERT_EQ(maxProgress >> 1, bar->getProgress());

    // exceptional values: setProgress clamps into [min, max]
    bar->setProgress(-1);
    ASSERT_EQ(0, bar->getProgress());

    bar->setProgress(maxProgress + 1);
    ASSERT_EQ(maxProgress, bar->getProgress());

    bar->setProgress(INT_MAX);
    ASSERT_EQ(maxProgress, bar->getProgress());

    bar->setProgress(0, true);
    ASSERT_EQ(0, bar->getProgress());

    // when in indeterminate mode setProgress is ignored
    bar->setIndeterminate(true);
    bar->setProgress(maxProgress >> 1);
    ASSERT_EQ(0, bar->getProgress());
}

TEST_F(ProgressBarCts, AccessSecondaryProgress) {
    std::unique_ptr<ProgressBar> bar(horizontal());
    ASSERT_EQ(0, bar->getSecondaryProgress());

    const int maxProgress = bar->getMax();
    // normal value
    bar->setSecondaryProgress(maxProgress >> 1);
    ASSERT_EQ(maxProgress >> 1, bar->getSecondaryProgress());

    // exceptional values
    bar->setSecondaryProgress(-1);
    ASSERT_EQ(0, bar->getSecondaryProgress());

    bar->setSecondaryProgress(maxProgress + 1);
    ASSERT_EQ(maxProgress, bar->getSecondaryProgress());

    bar->setSecondaryProgress(INT_MAX);
    ASSERT_EQ(maxProgress, bar->getSecondaryProgress());

    // when in indeterminate mode setSecondaryProgress is ignored and
    // getSecondaryProgress reports 0 (AOSP)
    bar->setIndeterminate(true);
    bar->setSecondaryProgress(maxProgress >> 1);
    ASSERT_EQ(0, bar->getSecondaryProgress());
}

TEST_F(ProgressBarCts, IncrementProgressBy) {
    std::unique_ptr<ProgressBar> bar(horizontal());
    // normal value
    int increment = 1;
    int oldProgress = bar->getProgress();
    bar->incrementProgressBy(increment);
    ASSERT_EQ(oldProgress + increment, bar->getProgress());

    increment = bar->getMax() >> 1;
    oldProgress = bar->getProgress();
    bar->incrementProgressBy(increment);
    ASSERT_EQ(oldProgress + increment, bar->getProgress());

    // exceptional values
    bar->setProgress(0);
    bar->incrementProgressBy(INT_MAX);
    ASSERT_EQ(bar->getMax(), bar->getProgress());

    bar->setProgress(0);
    bar->incrementProgressBy(INT_MIN);
    ASSERT_EQ(0, bar->getProgress());
}

TEST_F(ProgressBarCts, IncrementSecondaryProgressBy) {
    std::unique_ptr<ProgressBar> bar(horizontal());
    // normal value
    int increment = 1;
    int oldSecondaryProgress = bar->getSecondaryProgress();
    bar->incrementSecondaryProgressBy(increment);
    ASSERT_EQ(oldSecondaryProgress + increment, bar->getSecondaryProgress());

    increment = bar->getMax() >> 1;
    oldSecondaryProgress = bar->getSecondaryProgress();
    bar->incrementSecondaryProgressBy(increment);
    ASSERT_EQ(oldSecondaryProgress + increment, bar->getSecondaryProgress());

    // exceptional values
    bar->setSecondaryProgress(0);
    bar->incrementSecondaryProgressBy(INT_MAX);
    ASSERT_EQ(bar->getMax(), bar->getSecondaryProgress());

    bar->setSecondaryProgress(0);
    bar->incrementSecondaryProgressBy(INT_MIN);
    ASSERT_EQ(0, bar->getSecondaryProgress());
}

// Adapted: AOSP assigns the default LinearInterpolator lazily in
// startAnimation()'s tween branch (ProgressBar.java:1967-68 / port
// progressbar.cc:919-921), which only runs when the indeterminate drawable
// is NOT an Animatable — every framework indeterminate drawable
// (animated-rotate, animation-list) is one, on both AOSP Material and here.
// Drive the branch with a plain drawable on an attached bar, as the CTS's
// animating activity bar effectively did.
TEST_F(ProgressBarCts, AccessInterpolator) {
    ProgressBar* bar = circular();
    bar->setIndeterminateDrawable(new ColorDrawable(0xFF00FF00));  // not an Animatable
    GUIEnvironment::content()->addView(bar, 0,
            new FrameLayout::LayoutParams(64, 64));
    pumpFor(100);

    // default should be LinearInterpolator
    ASSERT_NE(nullptr, dynamic_cast<const LinearInterpolator*>(bar->getInterpolator()));

    bar->setInterpolator(AccelerateDecelerateInterpolator::Instance);
    ASSERT_EQ(static_cast<const Interpolator*>(AccelerateDecelerateInterpolator::Instance),
              bar->getInterpolator());

    // The CTS's third leg loads android.R.anim.accelerate_interpolator via
    // setInterpolator(Context, int) — the resource overload is now ported
    // (AOSP 36:2023-2025; AnimationUtils::loadInterpolator cache).
    bar->setInterpolator(&App::getInstance(),
                         cdroid::internal::R::anim::accelerate_interpolator);
    ASSERT_NE(nullptr, dynamic_cast<const AccelerateInterpolator*>(bar->getInterpolator()));

    GUIEnvironment::content()->removeView(bar);
    delete bar;
    pumpFor(50);
}

TEST_F(ProgressBarCts, SetVisibility) {
    std::unique_ptr<ProgressBar> bar(horizontal());
    // normal value
    int visibility = View::VISIBLE;
    bar->setVisibility(visibility);
    ASSERT_EQ(visibility, bar->getVisibility());

    visibility = View::GONE;
    bar->setVisibility(visibility);
    ASSERT_EQ(visibility, bar->getVisibility());

    // exceptional value: only the View.VISIBILITY_MASK bits change
    visibility = 0xfffffff5;  // -11
    const int mask = 0x0000000C;
    int expected = (bar->getVisibility() & ~mask) | (visibility & mask);
    bar->setVisibility(visibility);
    ASSERT_EQ(expected, bar->getVisibility());

    visibility = 0x7fffffff;  // INT_MAX
    expected = (bar->getVisibility() & ~mask) | (visibility & mask);
    bar->setVisibility(INT_MAX);
    ASSERT_EQ(expected, bar->getVisibility());
}

// CTS testInvalidateDrawable: a verified drawable (here: the background)
// invalidates the bar with its dirty bounds; an unverified one does not.
// The Mockito spy maps to SpyProgressBar's invalidate counters (see the
// class comment for the overload routing).
TEST_F(ProgressBarCts, InvalidateDrawable) {
    SpyProgressBar mockProgressBar(&App::getInstance());

    // Ownership: drawable1 is handed to setBackground (host-owned from
    // here); drawable2 is a never-installed probe — the test owns it.
    auto* mockDrawable1 = new ColorDrawable(0xFFFF0000);  // RED
    auto* mockDrawable2 = new ColorDrawable(0xFF00FF00);  // GREEN
    mockProgressBar.setBackground(mockDrawable1);  // AOSP setBackgroundDrawable

    mockProgressBar.invalidateDrawable(*mockDrawable1);
    EXPECT_GE(mockProgressBar.invalidateCalls, 1);  // atLeastOnce

    mockProgressBar.invalidateCalls = 0;            // Mockito reset
    mockProgressBar.invalidateDrawable(*mockDrawable2);
    EXPECT_EQ(0, mockProgressBar.invalidateCalls);  // never

    // The CTS tail re-registers the same two mocks as the indeterminate/
    // progress drawables; AOSP's GC tolerates mockDrawable1 under two owners
    // (background + indeterminate) — the port frees on swap, so fresh
    // instances carry the arms.
    mockProgressBar.setIndeterminateDrawable(new ColorDrawable(0xFFFF0000));
    mockProgressBar.setProgressDrawable(new ColorDrawable(0xFF00FF00));
    delete mockDrawable2;   // never handed to the view — ours (vg gate)
}

// AOSP View.postInvalidate is public; the port protects it — exposed through
// TestProgressBar. Safe unattached (no AttachInfo -> no-op).
TEST_F(ProgressBarCts, PostInvalidate) {
    TestProgressBar bar(&App::getInstance(), nullptr,
                        cdroid::internal::R::attr::progressBarStyleHorizontal);
    bar.pokePostInvalidate();
    pumpFor(50);
}

TEST_F(ProgressBarCts, AccessMax) {
    std::unique_ptr<ProgressBar> bar(horizontal());
    const int progress = 10;
    bar->setProgress(progress);

    // normal value
    int max = progress + 1;
    bar->setMax(max);
    ASSERT_EQ(max, bar->getMax());
    ASSERT_EQ(progress, bar->getProgress());

    // shrinking max below the progress clamps the progress
    max = progress - 1;
    bar->setMax(max);
    ASSERT_EQ(max, bar->getMax());
    ASSERT_EQ(max, bar->getProgress());

    // exceptional values
    bar->setMax(-1);
    ASSERT_EQ(0, bar->getMax());
    ASSERT_EQ(0, bar->getProgress());

    bar->setMax(INT_MAX);
    ASSERT_EQ(INT_MAX, bar->getMax());
    ASSERT_EQ(0, bar->getProgress());
}

TEST_F(ProgressBarCts, ProgressTint) {
    // Inflated readback (the CTS's R.id.progress_tint bar of
    // progressbar_layout.xml — ported as the progressbar_tint layout): the
    // ctor must register the tint lists and modes.
    std::unique_ptr<View> root(LayoutInflater::from(&App::getInstance())->inflate(
            gui_test::R::layout::progressbar_tint, nullptr, false));
    ASSERT_NE(nullptr, root.get());
    auto* tinted = dynamic_cast<ProgressBar*>(root.get());
    ASSERT_NE(nullptr, tinted);

    ASSERT_NE(nullptr, tinted->getProgressTintList().get());
    EXPECT_EQ(0xFFFFFFFF, tinted->getProgressTintList()->getDefaultColor());
    EXPECT_EQ((int) PorterDuff::Mode::SRC_OVER, tinted->getProgressTintMode());

    ASSERT_NE(nullptr, tinted->getProgressBackgroundTintList().get());
    EXPECT_EQ(0xFFFFFFFF, tinted->getProgressBackgroundTintList()->getDefaultColor());
    EXPECT_EQ((int) PorterDuff::Mode::SRC_OVER, tinted->getProgressBackgroundTintMode());

    ASSERT_NE(nullptr, tinted->getSecondaryProgressTintList().get());
    EXPECT_EQ(0xFFFFFFFF, tinted->getSecondaryProgressTintList()->getDefaultColor());
    EXPECT_EQ((int) PorterDuff::Mode::SRC_OVER, tinted->getSecondaryProgressTintMode());

    // Application order (the CTS's Mockito-spy section; RecordingTintDrawable
    // replaces the spy). The CTS installs the spy on the CIRCULAR bar
    // (mProgressBar) — a plain ColorDrawable is not a LayerDrawable, so the
    // background/secondary tints find no layer and fall through, exactly as
    // on AOSP.
    std::unique_ptr<ProgressBar> bar(circular());
    auto* mock = new RecordingTintDrawable(0xFF000000);  // BLACK
    bar->setProgressDrawable(mock);
    // No progress tint applied by default
    EXPECT_EQ(0, mock->tintListCalls);

    bar->setProgressBackgroundTintList(ColorStateList::valueOf(0xFFFFFFFF));
    // Progress background tint not applied when layer missing
    EXPECT_EQ(0, mock->tintListCalls);

    bar->setSecondaryProgressTintList(ColorStateList::valueOf(0xFFFFFFFF));
    // Secondary progress tint not applied when layer missing
    EXPECT_EQ(0, mock->tintListCalls);

    bar->setProgressTintList(ColorStateList::valueOf(0xFFFFFFFF));
    // Progress tint applied when setProgressTintList() called after
    // setProgressDrawable() (the primary target falls back to the whole
    // drawable)
    EXPECT_EQ(1, mock->tintListCalls);
    ASSERT_NE(nullptr, mock->lastTintList.get());
    EXPECT_EQ(0xFFFFFFFF, mock->lastTintList->getDefaultColor());

    bar->setProgressBackgroundTintMode(PorterDuff::Mode::DST_OVER);
    EXPECT_EQ((int) PorterDuff::Mode::DST_OVER, bar->getProgressBackgroundTintMode());

    bar->setSecondaryProgressTintMode(PorterDuff::Mode::DST_IN);
    EXPECT_EQ((int) PorterDuff::Mode::DST_IN, bar->getSecondaryProgressTintMode());

    bar->setProgressTintMode(PorterDuff::Mode::DST_ATOP);
    EXPECT_EQ((int) PorterDuff::Mode::DST_ATOP, bar->getProgressTintMode());

    // setProgressDrawable(null) DELETES the old drawable in the port (AOSP's
    // GC lets the CTS reuse the spy) — install a fresh instance and check it
    // receives the registered tint when setProgressTintList() was called
    // before this setProgressDrawable().
    bar->setProgressDrawable(nullptr);
    auto* second = new RecordingTintDrawable(0xFF000000);
    bar->setProgressDrawable(second);
    EXPECT_EQ(1, second->tintListCalls);
    ASSERT_NE(nullptr, second->lastTintList.get());
    EXPECT_EQ(0xFFFFFFFF, second->lastTintList->getDefaultColor());
}

// CTS testProgressTintBlendMode: testProgressTint's mode arms over the API-29
// BlendMode twin faces (int faces carrying a BlendMode::Mode value, -1 ==
// null — no BlendMode class in the port; the stored ordinal backs both the
// PorterDuff and the BlendMode getter families).
TEST_F(ProgressBarCts, ProgressTintBlendMode) {
    // Inflated readback (the CTS's R.id.progress_tint bar — ported as the
    // progressbar_tint layout): the ctor must register the tint lists and
    // blend modes. src_over is 3 in both the attr enum and BlendMode.
    std::unique_ptr<View> root(LayoutInflater::from(&App::getInstance())->inflate(
            gui_test::R::layout::progressbar_tint, nullptr, false));
    ASSERT_NE(nullptr, root.get());
    auto* tinted = dynamic_cast<ProgressBar*>(root.get());
    ASSERT_NE(nullptr, tinted);

    ASSERT_NE(nullptr, tinted->getProgressTintList().get());
    EXPECT_EQ(0xFFFFFFFF, tinted->getProgressTintList()->getDefaultColor());
    EXPECT_EQ((int) BlendMode::SRC_OVER, tinted->getProgressTintBlendMode());

    ASSERT_NE(nullptr, tinted->getProgressBackgroundTintList().get());
    EXPECT_EQ(0xFFFFFFFF, tinted->getProgressBackgroundTintList()->getDefaultColor());
    EXPECT_EQ((int) BlendMode::SRC_OVER, tinted->getProgressBackgroundTintBlendMode());

    ASSERT_NE(nullptr, tinted->getSecondaryProgressTintList().get());
    EXPECT_EQ(0xFFFFFFFF, tinted->getSecondaryProgressTintList()->getDefaultColor());
    EXPECT_EQ((int) BlendMode::SRC_OVER, tinted->getSecondaryProgressTintBlendMode());

    // Application order (the Mockito-spy section; the CTS installs the spy on
    // the CIRCULAR bar — a plain ColorDrawable is not a LayerDrawable, so the
    // background/secondary tints find no layer and fall through, exactly as
    // on AOSP).
    std::unique_ptr<ProgressBar> bar(circular());
    auto* mock = new RecordingTintDrawable(0xFF000000);  // BLACK
    bar->setProgressDrawable(mock);
    // No progress tint applied by default
    EXPECT_EQ(0, mock->tintListCalls);

    bar->setProgressBackgroundTintList(ColorStateList::valueOf(0xFFFFFFFF));
    // Progress background tint not applied when layer missing
    EXPECT_EQ(0, mock->tintListCalls);

    bar->setSecondaryProgressTintList(ColorStateList::valueOf(0xFFFFFFFF));
    // Secondary progress tint not applied when layer missing
    EXPECT_EQ(0, mock->tintListCalls);

    bar->setProgressTintList(ColorStateList::valueOf(0xFFFFFFFF));
    // Progress tint applied when setProgressTintList() called after
    // setProgressDrawable() (the primary target falls back to the whole
    // drawable)
    EXPECT_EQ(1, mock->tintListCalls);
    ASSERT_NE(nullptr, mock->lastTintList.get());
    EXPECT_EQ(0xFFFFFFFF, mock->lastTintList->getDefaultColor());

    bar->setProgressBackgroundTintBlendMode(BlendMode::DST_OVER);
    EXPECT_EQ((int) BlendMode::DST_OVER, bar->getProgressBackgroundTintBlendMode());

    bar->setSecondaryProgressTintBlendMode(BlendMode::DST_IN);
    EXPECT_EQ((int) BlendMode::DST_IN, bar->getSecondaryProgressTintBlendMode());

    bar->setProgressTintBlendMode(BlendMode::DST_ATOP);
    EXPECT_EQ((int) BlendMode::DST_ATOP, bar->getProgressTintBlendMode());

    // setProgressDrawable(null) DELETES the old drawable in the port (AOSP's
    // GC lets the CTS reset + reuse the spy) — install a fresh instance and
    // check it receives the registered tint when setProgressTintList() was
    // called before this setProgressDrawable().
    bar->setProgressDrawable(nullptr);
    auto* second = new RecordingTintDrawable(0xFF000000);
    bar->setProgressDrawable(second);
    EXPECT_EQ(1, second->tintListCalls);
    ASSERT_NE(nullptr, second->lastTintList.get());
    EXPECT_EQ(0xFFFFFFFF, second->lastTintList->getDefaultColor());
}

// CTS testIndeterminateTint: the indeterminate-tint family over the
// indeterminate drawable (applyIndeterminateTint applies on install AND when
// the setters run after install). ADAPTED readback leg: the CTS's
// R.id.indeterminate_tint inflated bar needs an indeterminate-tint attr
// layout asset (outside this file's scope) — the setter path registers the
// same ProgressTintInfo fields the ctor populates, so readback is asserted
// through it.
TEST_F(ProgressBarCts, IndeterminateTint) {
    // Readback leg (adapted from the CTS's inflated bar): registered tint
    // list + mode report back through the getters.
    std::unique_ptr<ProgressBar> readback(circular());
    readback->setIndeterminateTintList(ColorStateList::valueOf(0xFFFFFFFF));
    readback->setIndeterminateTintMode(PorterDuff::Mode::SRC_OVER);
    ASSERT_NE(nullptr, readback->getIndeterminateTintList().get());
    EXPECT_EQ(0xFFFFFFFF, readback->getIndeterminateTintList()->getDefaultColor());
    EXPECT_EQ((int) PorterDuff::Mode::SRC_OVER, readback->getIndeterminateTintMode());

    // The CTS's Mockito-spy section on mProgressBar (the circular bar): the
    // spy maps to RecordingTintDrawable counters; the port deletes a replaced
    // drawable, so the reset(null/reinstall) tail uses a fresh instance.
    std::unique_ptr<ProgressBar> bar(circular());
    auto* mock = new RecordingTintDrawable(0xFFFF00FF);  // MAGENTA
    bar->setIndeterminateDrawable(mock);
    // No indeterminate tint applied by default
    EXPECT_EQ(0, mock->tintListCalls);

    bar->setIndeterminateTintList(ColorStateList::valueOf(0xFFFF0000));  // RED
    // Indeterminate tint applied when setIndeterminateTintList() called
    // after setIndeterminate()
    EXPECT_EQ(1, mock->tintListCalls);
    ASSERT_NE(nullptr, mock->lastTintList.get());
    EXPECT_EQ(0xFFFF0000, mock->lastTintList->getDefaultColor());

    bar->setIndeterminateTintMode(PorterDuff::Mode::LIGHTEN);
    EXPECT_EQ((int) PorterDuff::Mode::LIGHTEN, bar->getIndeterminateTintMode());

    bar->setIndeterminateDrawable(nullptr);
    auto* second = new RecordingTintDrawable(0xFFFF00FF);
    bar->setIndeterminateDrawable(second);
    // Indeterminate tint applied when setIndeterminateTintList() called
    // before setIndeterminateDrawable()
    EXPECT_EQ(1, second->tintListCalls);
    ASSERT_NE(nullptr, second->lastTintList.get());
    EXPECT_EQ(0xFFFF0000, second->lastTintList->getDefaultColor());
}

// CTS testIndeterminateTintBlendMode: the same case over the API-29 blend
// twin (BlendMode.LIGHTEN = 17; int face, -1 == null).
TEST_F(ProgressBarCts, IndeterminateTintBlendMode) {
    // Readback leg (adapted from the CTS's inflated bar, as above).
    std::unique_ptr<ProgressBar> readback(circular());
    readback->setIndeterminateTintList(ColorStateList::valueOf(0xFFFFFFFF));
    readback->setIndeterminateTintBlendMode(BlendMode::SRC_OVER);
    ASSERT_NE(nullptr, readback->getIndeterminateTintList().get());
    EXPECT_EQ(0xFFFFFFFF, readback->getIndeterminateTintList()->getDefaultColor());
    EXPECT_EQ((int) BlendMode::SRC_OVER, readback->getIndeterminateTintBlendMode());

    // The Mockito-spy section, blend-mode arms.
    std::unique_ptr<ProgressBar> bar(circular());
    auto* mock = new RecordingTintDrawable(0xFFFF00FF);  // MAGENTA
    bar->setIndeterminateDrawable(mock);
    // No indeterminate tint applied by default
    EXPECT_EQ(0, mock->tintListCalls);

    bar->setIndeterminateTintList(ColorStateList::valueOf(0xFFFF0000));  // RED
    // Indeterminate tint applied when setIndeterminateTintList() called
    // after setIndeterminate()
    EXPECT_EQ(1, mock->tintListCalls);
    ASSERT_NE(nullptr, mock->lastTintList.get());
    EXPECT_EQ(0xFFFF0000, mock->lastTintList->getDefaultColor());

    bar->setIndeterminateTintBlendMode(BlendMode::LIGHTEN);
    EXPECT_EQ((int) BlendMode::LIGHTEN, bar->getIndeterminateTintBlendMode());

    bar->setIndeterminateDrawable(nullptr);
    auto* second = new RecordingTintDrawable(0xFFFF00FF);
    bar->setIndeterminateDrawable(second);
    // Indeterminate tint applied when setIndeterminateTintList() called
    // before setIndeterminateDrawable()
    EXPECT_EQ(1, second->tintListCalls);
    ASSERT_NE(nullptr, second->lastTintList.get());
    EXPECT_EQ(0xFFFF0000, second->lastTintList->getDefaultColor());
}

// The CTS's MockProgressBar: verifyDrawable through a subclass. The port's
// setBackground is AOSP's deprecated setBackgroundDrawable alias.
TEST_F(ProgressBarCts, VerifyDrawable) {
    TestProgressBar bar(&App::getInstance());
    Drawable* d1 = new ColorDrawable(0xFF0000FF);  // blue (background)
    Drawable* d2 = new ColorDrawable(0xFFFF0000);  // red (indeterminate)
    Drawable* d3 = new ColorDrawable(0xFFFFFF00);  // yellow (progress)

    bar.setBackground(d1);
    ASSERT_TRUE(bar.checkDrawable(d1));
    ASSERT_FALSE(bar.checkDrawable(d2));
    ASSERT_FALSE(bar.checkDrawable(d3));

    bar.setIndeterminateDrawable(d2);
    ASSERT_TRUE(bar.checkDrawable(d1));
    ASSERT_TRUE(bar.checkDrawable(d2));
    ASSERT_FALSE(bar.checkDrawable(d3));

    bar.setProgressDrawable(d3);
    ASSERT_TRUE(bar.checkDrawable(d1));
    ASSERT_TRUE(bar.checkDrawable(d2));
    ASSERT_TRUE(bar.checkDrawable(d3));
}

/* CTS testQueryAnimationState: isAnimating() is now ported (AOSP android-36
 * ProgressBar.java:2412-2414 — indeterminate + window-visible + shown;
 * indeterminate bars are always animating, determinate ones never). */
TEST_F(ProgressBarCts, QueryAnimationState) {
    // The CTS bars live in the attached activity; mirror with stage attaches.
    ProgressBar* progress = circular();
    GUIEnvironment::content()->addView(progress, 0,
            new FrameLayout::LayoutParams(64, 64));
    pumpFor(150);
    EXPECT_TRUE(progress->isAnimating());

    ProgressBar* progressHorizontal = horizontal();
    GUIEnvironment::content()->addView(progressHorizontal, 1,
            new FrameLayout::LayoutParams(ViewGroup::LayoutParams::MATCH_PARENT, 40));
    pumpFor(150);
    EXPECT_FALSE(progressHorizontal->isAnimating());

    progressHorizontal->setIndeterminate(true);
    EXPECT_TRUE(progressHorizontal->isAnimating());

    progressHorizontal->setIndeterminate(false);
    EXPECT_FALSE(progressHorizontal->isAnimating());

    progress->setVisibility(View::GONE);
    EXPECT_FALSE(progress->isAnimating());
    progress->setVisibility(View::INVISIBLE);
    EXPECT_FALSE(progress->isAnimating());
    progress->setVisibility(View::VISIBLE);
    EXPECT_TRUE(progress->isAnimating());

    GUIEnvironment::content()->removeView(progressHorizontal);
    GUIEnvironment::content()->removeView(progress);
    delete progressHorizontal;
    delete progress;
    pumpFor(50);
}

// CTS testOnSaveAndRestoreInstanceState: ProgressBar.SavedState + the state
// pair are now ported (AOSP android-36 ProgressBar.java:2256/2296/2308; the
// Spinner SavedState port 28ac4d7d2 three-layer machine — parcel ctor,
// writeToParcel, EMPTY_STATE sentinel discipline).
TEST_F(ProgressBarCts, OnSaveAndRestoreInstanceState) {
    std::unique_ptr<ProgressBar> bar(horizontal());
    const int oldProgress = 1;
    const int oldSecondaryProgress = bar->getMax() - 1;
    bar->setProgress(oldProgress);
    bar->setSecondaryProgress(oldSecondaryProgress);
    ASSERT_EQ(oldProgress, bar->getProgress());
    ASSERT_EQ(oldSecondaryProgress, bar->getSecondaryProgress());

    Parcelable* state = bar->onSaveInstanceState();

    const int newProgress = 2;
    const int newSecondaryProgress = bar->getMax() - 2;
    bar->setProgress(newProgress);
    bar->setSecondaryProgress(newSecondaryProgress);
    ASSERT_EQ(newProgress, bar->getProgress());
    ASSERT_EQ(newSecondaryProgress, bar->getSecondaryProgress());

    bar->onRestoreInstanceState(*state);
    ASSERT_EQ(oldProgress, bar->getProgress());
    ASSERT_EQ(oldSecondaryProgress, bar->getSecondaryProgress());
    // Caller owns the returned Parcelable (spinner_state precedent) — except
    // the base pair's EMPTY_STATE singleton, which must not be deleted.
    if (state != &AbsSavedState::EMPTY_STATE) delete state;
}

TEST_F(ProgressBarCts, GetAndSetMinWidth) {
    std::unique_ptr<ProgressBar> bar(circular());
    const int minWidth = 20;
    bar->setMinWidth(minWidth);
    ASSERT_EQ(minWidth, bar->getMinWidth());
}

TEST_F(ProgressBarCts, GetAndSetMaxWidth) {
    std::unique_ptr<ProgressBar> bar(circular());
    const int maxWidth = 20;
    bar->setMaxWidth(maxWidth);
    ASSERT_EQ(maxWidth, bar->getMaxWidth());
}

TEST_F(ProgressBarCts, GetAndSetMinHeight) {
    std::unique_ptr<ProgressBar> bar(circular());
    const int minHeight = 20;
    bar->setMinHeight(minHeight);
    ASSERT_EQ(minHeight, bar->getMinHeight());
}

TEST_F(ProgressBarCts, GetAndSetMaxHeight) {
    std::unique_ptr<ProgressBar> bar(circular());
    const int maxHeight = 20;
    bar->setMaxHeight(maxHeight);
    ASSERT_EQ(maxHeight, bar->getMaxHeight());
}

// CTS testAnimationNotOverwriteNewProgress: an animate=true setProgress
// followed immediately by a plain setProgress(0) must leave BOTH the logical
// progress and the progress drawable's level at 0 — the scheduled visual
// tween may not overwrite the newer value. AOSP runs the four setters inside
// one runOnUiThread block (no frame between them), then waits for idle sync
// + 80ms (the port's PROGRESS_ANIM_DURATION, progressbar.h:33).
TEST_F(ProgressBarCts, AnimationNotOverwriteNewProgress) {
    TestProgressBar* bar = new TestProgressBar(&App::getInstance(), nullptr,
            cdroid::internal::R::attr::progressBarStyleHorizontal);
    GUIEnvironment::content()->addView(bar, 0,
            new FrameLayout::LayoutParams(ViewGroup::LayoutParams::MATCH_PARENT, 40));
    pumpFor(150);   // attach + first layout (the CTS activity bar)

    bar->setMin(0);
    bar->setMax(10);
    bar->setProgress(10, true);
    bar->setProgress(0, false);
    pumpFor(300);   // waitForIdleSync() + SystemClock.sleep(80)
    EXPECT_EQ(0, bar->getProgress());

    // test level of progress drawable: unwrap the progress layer the way the
    // CTS does (LayerDrawable -> android.R.id.progress)
    Drawable* progressDrawable = bar->currentDrawable();
    if (auto* layers = dynamic_cast<LayerDrawable*>(progressDrawable)) {
        Drawable* d = layers->findDrawableByLayerId(cdroid::internal::R::id::progress);
        if (d != nullptr) progressDrawable = d;
    }
    ASSERT_NE(nullptr, progressDrawable);
    EXPECT_EQ(0, progressDrawable->getLevel());

    GUIEnvironment::content()->removeView(bar);
    delete bar;
    pumpFor(50);
}

// ProgressBarDrawableContainerTest.testMutate (OUT OF SUITE — kept from the
// previous wave): mutate() must not leak the constant state into a fresh
// ProgressBar's drawable. Adapted: the CTS's default-style bar carried an
// animation-list (a DrawableContainer) in classic AOSP, while the port's
// default style carries an animated-rotate (a DrawableWrapper) — the
// horizontal style's indeterminate drawable is the AnimationDrawable
// (DrawableContainer) here.
// DEFERRED (framework/theme): the CTS premise is that a default-styled
// ProgressBar's indeterminate drawable is a DrawableContainer shared via
// constant state with a fresh bar's; the port's default style resolves no
// indeterminate DrawableContainer here, and supplying explicit drawables to
// both bars would not exercise constant-state sharing at all.
TEST_F(ProgressBarCts, DISABLED_Mutate) {
    std::unique_ptr<ProgressBar> bar(horizontal());
    auto* d = dynamic_cast<DrawableContainer*>(bar->getIndeterminateDrawable());
    ASSERT_NE(nullptr, d);
    d = d->mutate();

    const bool mirrored = d->isAutoMirrored();
    d->setAutoMirrored(!mirrored);

    std::unique_ptr<ProgressBar> newBar(horizontal());
    auto* d2 = dynamic_cast<DrawableContainer*>(newBar->getIndeterminateDrawable());
    ASSERT_NE(nullptr, d2);
    ASSERT_EQ(mirrored, d2->isAutoMirrored());
}

}  // namespace
