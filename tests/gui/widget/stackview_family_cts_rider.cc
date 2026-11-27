// StackView / AdapterViewAnimator family CTS rider (CDROID port, 1128).
//
// AOSP NEVER shipped a direct StackViewTest / AdapterViewAnimatorTest /
// AdapterViewFlipperTest — verified exhaustively (find -iname + content grep,
// uiautomator included) on the android-16.0.0_r4 CTS tree
// (/home/houzh/Android/Cts, HEAD 0d01543c, 25Q4-release): the family's only
// CTS touchpoints are the ViewTest.testConstructor2 smoke slice and the two
// RemoteViewsFixedCollectionAdapterTest setAdapter cases. This file ports
// that entire real surface and adds the port-only regression anchors for the
// name-hiding fixes from the family wave (ed0aef6b9) plus the RC Wave-1
// shared-template seam (5b31ee7a2/653f5e2d6).
//
// FULL SOURCE LEDGER (AOSP @Test -> status/mapping):
//   ViewTest.testConstructor2 (ASYNC_INFLATE_VIEWS slice)
//        tests/tests/view/src/android/view/cts/ViewTest.java:235-262 + :6136-6205
//        (StackView :6187, AdapterViewFlipper :6151, ViewAnimator :6200).
//        EXECUTABLE Constructor — reflection arm maps to direct stack
//        construction; the "no-Looper thread" harness arm is guitest's
//        single-main-thread model (ledger note, not ported).
//   RemoteViewsFixedCollectionAdapterTest.testSetRemoteAdapter_stackView (:816-846)
//        EXECUTABLE SetAdapterStackView — RemoteViews/RemoteCollectionItems/
//        AppWidgetHostView/reapply plumbing stripped (CDROID has no
//        RemoteViews layer); the surviving assertion core is the family
//        adapter contract: non-null adapter back, count 2, viewTypeCount 1,
//        same view type across items, stable item ids.
//   RemoteViewsFixedCollectionAdapterTest.testSetRemoteAdapter_viewFlipper (:849-887)
//        EXECUTABLE SetAdapterTwiceIdempotent — the CTS case installs the
//        SAME fixed collection twice through set+reapply; stripped of
//        RemoteViews that is a direct same-pointer double setAdapter, the
//        idempotence check on AdapterViewAnimator::setAdapter.
//   RemoteViewsBridge reuse contract (:630/:666)
//        NOT PORTED — that contract belongs to the RemoteViews layer, not to
//        a direct setAdapter rider (mining verdict: must not be imported).
//   A12-era AdapterViewAnimatorTest.testShowNextPrevious / testSetDisplayedChild
//        NOT IN android-16 (no successor file) — the choreography semantics
//        ride the port-only flipper tests below, provenance noted per-case.
//
// Port-only anchors (no AOSP counterpart — these pin the tree's own fixes):
//   StackViewVirtualDispatchRegression — the name-hiding wave (ed0aef6b9)
//        restored virtual dispatch on transformViewForTransition /
//        createOrReuseLayoutParams / applyTransformForChildAtIndex; this case
//        drives showOnly through StackView and asserts the children received
//        StackView::LayoutParams (the pre-fix state handed out ROOT-class
//        LayoutParams and the C-style casts read heap garbage — a crash, not
//        a wrong result, so a green run here IS the regression gate).
//   FlipperChoreography — AOSP ViewFlipperTest.testViewFlipper's three-leg
//        choreography (isFlipping false -> startFlipping true -> advance ->
//        stopFlipping false) transposed onto AdapterViewFlipper; the
//        AOSP-visible child assertions do NOT carry over (under the adapter
//        window getCurrentView() returns the internal StackFrame wrapper, so
//        child pointer identity is meaningless) — the displayed-child index
//        and the flip-state flags carry the assertion load instead.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <guienvironment.h>
#include <widget/stackview.h>
#include <widget/adapterviewflipper.h>
#include <widget/adapterviewanimator.h>
#include <widget/viewanimator.h>
#include <widget/textview.h>
#include <widget/framelayout.h>
#include <core/systemclock.h>
#include "R.h"   // gui_test::R::anim::test_animator (the <set> fixture)

using namespace cdroid;

namespace {

class StackViewFamilyRider : public testing::Test {
protected:
    void TearDown() override { pumpFor(100); }

    // CTS remoteviews_adapters.xml shape: the collection view sits in a
    // FrameLayout host. Fixed 2-item collection per
    // RemoteViewsFixedCollectionAdapterTest (listitemfixed_layout items
    // "Hello"/"World", ids 10/11) minus the RemoteViews payload layer.
    class FixedItems : public Adapter {
        int mCount;
        const int mFirstId;
    public:
        explicit FixedItems(int count = 2, int firstId = 10)
            : mCount(count), mFirstId(firstId) {}
        int getCount() const override { return mCount; }
        void* getItem(int position) const override { return (void*)(long)position; }
        long getItemId(int position) const override { return mFirstId + position; }
        int getItemViewType(int) const override { return 0; }
        int getViewTypeCount() const override { return 1; }
        View* getView(int position, View* convertView, ViewGroup* parent) override {
            TextView* tv = dynamic_cast<TextView*>(convertView);
            if (tv == nullptr) {
                tv = new TextView(parent->getContext());
                tv->setLayoutParams(new ViewGroup::LayoutParams(
                        ViewGroup::LayoutParams::MATCH_PARENT,
                        ViewGroup::LayoutParams::WRAP_CONTENT));
            }
            tv->setText(position == 0 ? "Hello" : "World");
            return tv;
        }
    };

    // AdapterView never frees the adapter (caller-owned) — gridview idiom.
    std::vector<std::unique_ptr<Adapter>> mAdapters;

    template <typename T>
    T* attach(T* view) {
        GUIEnvironment::content()->addView(view, 0);
        pumpFor(80);   // attach traversal: mVisible is set here (flipper legs)
        return view;
    }

    void detach(View* view) {
        GUIEnvironment::content()->removeView(view);
        pumpFor(50);
        delete view;
    }

    // runOnMainAndDrawSync equivalent: explicit relayout before child-face
    // assertions (AdapterViewAnimator binds the current view during the
    // layout/data pass).
    void relayout(View* view) {
        view->measure(View::MeasureSpec::makeMeasureSpec(480, View::MeasureSpec::EXACTLY),
                      View::MeasureSpec::makeMeasureSpec(400, View::MeasureSpec::EXACTLY));
        view->layout(0, 0, 480, 400);
        pumpUntilIdle();
    }
};

// ViewTest.testConstructor2 slice: the family's zero-arg and null-attrs
// constructors must not throw (AOSP reflects over ASYNC_INFLATE_VIEWS; the
// port constructs directly — no reflection face).
TEST_F(StackViewFamilyRider, Constructor) {
    StackView sv(&App::getInstance());
    StackView sv2(&App::getInstance(), nullptr);
    AdapterViewFlipper avf(&App::getInstance());
    AdapterViewFlipper avf2(&App::getInstance(), nullptr);
    ViewAnimator va(&App::getInstance());
    ViewAnimator va2(&App::getInstance(), nullptr);
}

// testSetRemoteAdapter_stackView: the fixed-collection contract surface,
// stripped of the RemoteViews layer.
TEST_F(StackViewFamilyRider, SetAdapterStackView) {
    auto* stack = attach(new StackView(&App::getInstance()));
    stack->setLayoutParams(new FrameLayout::LayoutParams(480, 400));

    auto adapter = std::make_unique<FixedItems>(2, 10);
    stack->setAdapter(adapter.get());
    relayout(stack);

    // The surviving CTS assertion core.
    ASSERT_TRUE(stack->getAdapter() != nullptr);
    ASSERT_EQ(2, stack->getAdapter()->getCount());
    ASSERT_EQ(1, stack->getAdapter()->getViewTypeCount());
    ASSERT_EQ(10, stack->getAdapter()->getItemId(0));
    ASSERT_EQ(11, stack->getAdapter()->getItemId(1));

    // Family behavior: the first item becomes the displayed child.
    ASSERT_EQ(0, stack->getDisplayedChild());
    View* shown = stack->getCurrentView();
    ASSERT_TRUE(shown != nullptr);

    stack->setAdapter(nullptr);   // release before teardown
    detach(stack);
}

// testSetRemoteAdapter_viewFlipper: the SAME collection installed twice —
// the RemoteViews set+reapply collapses to a same-pointer double setAdapter
// idempotence check.
TEST_F(StackViewFamilyRider, SetAdapterTwiceIdempotent) {
    auto* flipper = attach(new AdapterViewFlipper(&App::getInstance()));
    flipper->setLayoutParams(new FrameLayout::LayoutParams(480, 400));

    auto adapter = std::make_unique<FixedItems>(2, 10);
    flipper->setAdapter(adapter.get());
    relayout(flipper);
    ASSERT_EQ(0, flipper->getDisplayedChild());

    // Second install of the SAME pointer must not corrupt the window or
    // leak the previous frames (the pre-family-wave flush path dropped
    // them; ed0aef6b9 made the flush own and free them).
    flipper->setAdapter(adapter.get());
    relayout(flipper);
    ASSERT_TRUE(flipper->getAdapter() != nullptr);
    ASSERT_EQ(2, flipper->getAdapter()->getCount());
    ASSERT_EQ(0, flipper->getDisplayedChild());

    flipper->setAdapter(nullptr);
    detach(flipper);
}

// Port-only regression anchor for the name-hiding wave: showOnly through
// StackView must hand children StackView::LayoutParams (the pre-fix base
// dispatch produced root-class LayoutParams; StackView's C-style LP casts
// then read heap garbage — a crash on the second card). A green run IS the
// gate: the crash cannot assert, it can only not happen.
TEST_F(StackViewFamilyRider, StackViewVirtualDispatchRegression) {
    auto* stack = attach(new StackView(&App::getInstance()));
    stack->setLayoutParams(new FrameLayout::LayoutParams(480, 400));

    auto adapter = std::make_unique<FixedItems>(6, 10);
    stack->setAdapter(adapter.get());
    relayout(stack);

    // Drive several transitions (showNext -> transformViewForTransition ->
    // createOrReuseLayoutParams on the frame path). Pre-fix, the second
    // card SEGVs here (root LP misread as StackView LP); post-fix, green.
    for (int i = 0; i < 5; i++) stack->showNext();
    relayout(stack);
    ASSERT_EQ(5, stack->getDisplayedChild());

    // The active child's LayoutParams must be StackView's subclass (the
    // virtual createOrReuseLayoutParams), not the root LayoutParams the
    // pre-fix name-hiding produced.
    View* current = stack->getCurrentView();
    ASSERT_TRUE(current != nullptr);
    ASSERT_TRUE(dynamic_cast<StackView::LayoutParams*>(current->getLayoutParams()) != nullptr);

    stack->setAdapter(nullptr);
    detach(stack);
}

// ViewFlipperTest.testViewFlipper choreography transposed onto
// AdapterViewFlipper (A12-era AdapterViewAnimatorTest.testShowNextPrevious
// semantics; android-16 has no successor file — provenance noted). Child
// pointer identity does NOT carry over (getCurrentView returns the internal
// frame), so the displayed-child index carries the advance assertions.
TEST_F(StackViewFamilyRider, FlipperChoreography) {
    auto* flipper = attach(new AdapterViewFlipper(&App::getInstance()));
    flipper->setLayoutParams(new FrameLayout::LayoutParams(480, 400));
    flipper->setFlipInterval(400);

    auto adapter = std::make_unique<FixedItems>(2, 10);
    flipper->setAdapter(adapter.get());
    relayout(flipper);

    // Leg 1: not flipping yet; the first item is up.
    ASSERT_FALSE(flipper->isFlipping());
    ASSERT_EQ(0, flipper->getDisplayedChild());

    // Leg 2: start flipping and wait past one interval — the window advances.
    flipper->startFlipping();
    ASSERT_TRUE(flipper->isFlipping());
    // SystemClock.sleep(flipInterval + 200) maps to pumpUntil(predicate,
    // interval + 200) — event-driven with the CTS sleep as the bound.
    pumpUntil([&] { return flipper->getDisplayedChild() != 0; }, 400 + 200);
    ASSERT_NE(0, flipper->getDisplayedChild());   // flip interval fired

    // Leg 3: stop flipping — the flag clears and the index freezes.
    flipper->stopFlipping();
    ASSERT_FALSE(flipper->isFlipping());
    const int frozen = flipper->getDisplayedChild();
    pumpFor(400 + 100);
    ASSERT_EQ(frozen, flipper->getDisplayedChild());

    flipper->setAdapter(nullptr);
    detach(flipper);
}

// Port-only: the remote-advance stub. AOSP AdapterViewFlipper overrides
// fyiWillBeAdvancedByHostKThx (:257) to stop its own auto-advance runner
// (updateRunning(false)); the family wave restored the base-class stub the
// override was hiding behind. AOSP isFlipping() reads mStarted (:221-222),
// which fyi does NOT clear — the observable is that the window stops
// advancing on its own even though isFlipping() stays true.
TEST_F(StackViewFamilyRider, FyiStopsAutoAdvance) {
    auto* flipper = attach(new AdapterViewFlipper(&App::getInstance()));
    flipper->setLayoutParams(new FrameLayout::LayoutParams(480, 400));
    flipper->setFlipInterval(300);

    auto adapter = std::make_unique<FixedItems>(2, 10);
    flipper->setAdapter(adapter.get());
    relayout(flipper);

    flipper->startFlipping();
    ASSERT_TRUE(flipper->isFlipping());
    // Baseline: the timer advances on its own.
    pumpUntil([&] { return flipper->getDisplayedChild() != 0; }, 300 + 200);
    ASSERT_NE(0, flipper->getDisplayedChild());

    // Host advance notification: the runner stops, so the displayed child
    // freezes even though mStarted (isFlipping) stays true — AOSP parity.
    flipper->fyiWillBeAdvancedByHostKThx();
    const int frozen = flipper->getDisplayedChild();
    pumpFor(300 + 200);
    ASSERT_EQ(frozen, flipper->getDisplayedChild());
    ASSERT_TRUE(flipper->isFlipping());   // mStarted survives fyi (AOSP :221)

    flipper->setAdapter(nullptr);
    detach(flipper);
}

// AdapterViewAnimator.java:922/:932 perform CHECKED casts on the resId
// setters — feeding a <set> animator crashes the app with
// ClassCastException there. The port's C-style cast reinterpreted the
// AnimatorSet through the wrong vtable (silent UB); the dynamic_cast
// translation throws std::runtime_error instead. This probe pins the
// throw (and, under it, that the loaded-but-rejected animator is not
// leaked on the throw path — the suite's vg leg would catch a leak).
TEST_F(StackViewFamilyRider, SetAnimationRejectsSetResource) {
    AdapterViewAnimator animator(&App::getInstance());
    // The ctor installs default in/out animations (the no-attr path), so
    // the observable AOSP contract is "the throw path never reaches the
    // single-arg setter": the slots keep their pre-throw state.
    ObjectAnimator* const inBefore = animator.getInAnimation();
    ObjectAnimator* const outBefore = animator.getOutAnimation();
    // test_animator.xml is a <set> of 3 objectAnimators (the
    // AnimatorInflaterCts.loadAnimator fixture).
    EXPECT_THROW(animator.setInAnimation(&App::getInstance(),
                    gui_test::R::anim::test_animator), std::runtime_error);
    EXPECT_THROW(animator.setOutAnimation(&App::getInstance(),
                    gui_test::R::anim::test_animator), std::runtime_error);
    EXPECT_EQ(inBefore, animator.getInAnimation());
    EXPECT_EQ(outBefore, animator.getOutAnimation());
}

}  // namespace
