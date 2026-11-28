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
//
// Port-only rider rows closing the family's remaining API surface (the
// "family residual" backlog from the 1128 recon; AOSP has NO CTS case for
// any of these — the contracts below are cited to the android-36 source):
//   AdvanceIsShowNext — AdapterViewAnimator.advance (AdapterViewAnimator.java
//        :1090-1092) is exactly `showNext()`; AdapterViewFlipper adds no
//        override in android-36 (the flip TIMER is the auto-advance runner,
//        not advance()). The port mirrors both (adapterviewanimator.cc:692-694,
//        adapterviewflipper has no advance).
//   InOutAnimationSlotsFireThroughBaseTransition — the BASE
//        transformViewForTransition (AdapterViewAnimator.java:270-278) fires
//        mInAnimation on the entering view (fromIndex == -1) and mOutAnimation
//        on the leaving view (toIndex == -1) via setTarget+start, and IGNORES
//        its `animate` parameter (even setAdapter's animate=false pass fires
//        the default fade). StackView overrides the method, so the slot path
//        is exercised on a BARE AdapterViewAnimator here. A reinforcement
//        leg drives the animate=false arm directly: re-setAdapter ->
//        showOnly(0,false) (:976) must still re-target the in-slot onto the
//        new entering frame (target identity carries the assertion).
//   SavedStateRestoresDisplayedChild — SavedState carries whichChild
//        (AdapterViewAnimator.java:782-822); onRestoreInstanceState
//        (:833-852) assigns mWhichChild directly (setDisplayedChild alone
//        would no-op on a null adapter) and re-displays with animate=false.
//        The port's Parcel is write-forward only (no setDataPosition — see
//        SpinnerStateCts.ParcelWritePath), so the round-trip rides the
//        SavedState object itself plus a clean writeToParcel pass.
//   StackViewWheelScrollPacesThrough — StackView.onGenericMotionEvent
//        (StackView.java:586-603) reads AXIS_VSCROLL only: vscroll < 0 ->
//        pacedScroll(false) -> showNext (forward), vscroll > 0 -> showPrevious;
//        pacedScroll (:605-616) rate-caps at MIN_TIME_BETWEEN_SCROLLS = 100ms
//        and silently DROPS wheel events inside the window (nothing queues).
//        The port mirrors this 1:1 (stackview.cc:527-546).
//   setAnimateFirstView — deliberately NOT a behavioral case: mAnimateFirstTime
//        is a write-only dead flag in EVERY AOSP source on this machine
//        (android-12/35/36/37.2: declared AdapterViewAnimator.java:65, written
//        only by the setter :946-948, read NOWHERE, no getter, and showOnly has
//        no mFirstTime/mAnimateFirstTime branch; mFirstTime itself is
//        declared-never-read dead code). The port's dead flag IS the parity —
//        there is no observable to assert beyond slot storage, which
//        SetAnimationRejectsSetResource already covers structurally.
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
#include <animation/objectanimator.h>
#include <core/parcel.h>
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
    ASSERT_TRUE(flipper->isFlipping());   // synchronous: keep fatal
    /* SystemClock.sleep(flipInterval + 200) maps to pumpUntil(predicate,
     * interval + 1000) — event-driven; the patience bound is generous for
     * vg-slow dispatch (the CTS sleep value +200 proved too tight and a
     * fatal miss here skipped the teardown below, stranding a running
     * flipper on a freed adapter — a real vg abort). */
    pumpUntil([&] { return flipper->getDisplayedChild() != 0; }, 400 + 1000);
    /* Wall-clock-sensitive mid-body assertions go EXPECT: a fatal return
     * here skips the trailing setAdapter(nullptr)+detach, and the TearDown
     * pump then fires the flip runnable into the freed adapter
     * ("pure virtual method called" — observed under vg). */
    EXPECT_NE(0, flipper->getDisplayedChild());   // flip interval fired

    // Leg 3: stop flipping — the flag clears and the index freezes.
    flipper->stopFlipping();
    ASSERT_FALSE(flipper->isFlipping());   // synchronous: keep fatal
    const int frozen = flipper->getDisplayedChild();
    pumpFor(400 + 100);
    EXPECT_EQ(frozen, flipper->getDisplayedChild());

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
    ASSERT_TRUE(flipper->isFlipping());   // synchronous: keep fatal
    // Baseline: the timer advances on its own. Patience +1000 (vg-slow
    // dispatch missed the old +200 bound; see the comment in
    // FlipperChoreography for the fatal-skip-teardown hazard this guards).
    pumpUntil([&] { return flipper->getDisplayedChild() != 0; }, 300 + 1000);
    /* Mid-body wall-clock assertions go EXPECT: a fatal return would skip
     * the trailing setAdapter(nullptr)+detach, and the still-running flip
     * runnable then fires showNext into the freed adapter from TearDown's
     * pump ("pure virtual method called" — the vg abort this case produced
     * before these went soft). */
    EXPECT_NE(0, flipper->getDisplayedChild());

    // Host advance notification: the runner stops, so the displayed child
    // freezes even though mStarted (isFlipping) stays true — AOSP parity.
    flipper->fyiWillBeAdvancedByHostKThx();
    const int frozen = flipper->getDisplayedChild();
    pumpFor(300 + 200);
    EXPECT_EQ(frozen, flipper->getDisplayedChild());
    EXPECT_TRUE(flipper->isFlipping());   // mStarted survives fyi (AOSP :221)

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

// advance() == showNext() (AdapterViewAnimator.java:1090-1092 — the AppWidget
// host entry; AdapterViewFlipper adds no override in android-36, the flip
// timer is the auto-advance runner, not this method).
TEST_F(StackViewFamilyRider, AdvanceIsShowNext) {
    auto* flipper = attach(new AdapterViewFlipper(&App::getInstance()));
    flipper->setLayoutParams(new FrameLayout::LayoutParams(480, 400));

    auto adapter = std::make_unique<FixedItems>(3, 10);
    flipper->setAdapter(adapter.get());
    relayout(flipper);
    ASSERT_EQ(0, flipper->getDisplayedChild());

    // The host advance entry moves the displayed child forward exactly once —
    // same observable as one showNext() tick.
    flipper->advance();
    relayout(flipper);
    EXPECT_EQ(1, flipper->getDisplayedChild());

    flipper->advance();
    relayout(flipper);
    EXPECT_EQ(2, flipper->getDisplayedChild());

    flipper->setAdapter(nullptr);
    detach(flipper);
}

// The in/out slot contract: the BASE transformViewForTransition fires the
// slot ObjectAnimator on the entering/leaving view via setTarget+start and
// ignores `animate` (AdapterViewAnimator.java:270-278). StackView overrides
// the method (its transform honors `animate`), so this case drives a BARE
// AdapterViewAnimator — the slot-firing path the override never reaches.
// Slot ownership note: setInAnimation/setOutAnimation adopt the animator
// (the member is deleted on replace/teardown), matching AOSP's plain field
// store under GC.
TEST_F(StackViewFamilyRider, InOutAnimationSlotsFireThroughBaseTransition) {
    auto* animator = attach(new AdapterViewAnimator(&App::getInstance()));
    animator->setLayoutParams(new FrameLayout::LayoutParams(480, 400));

    auto adapter = std::make_unique<FixedItems>(4, 10);
    animator->setAdapter(adapter.get());
    relayout(animator);
    ASSERT_EQ(0, animator->getDisplayedChild());

    // Custom slots with a long duration so the mid-flight state is sampleable
    // (the ctor defaults finish in 200ms — faster than the pump window).
    ObjectAnimator* inAnim =
            ObjectAnimator::ofFloat(nullptr, "alpha", {0.f, 1.f});
    inAnim->setDuration(10000);
    animator->setInAnimation(inAnim);
    ObjectAnimator* outAnim =
            ObjectAnimator::ofFloat(nullptr, "alpha", {1.f, 0.f});
    outAnim->setDuration(10000);
    animator->setOutAnimation(outAnim);
    // Slot storage is verbatim (AOSP :885-887/:909-911 plain field stores).
    EXPECT_EQ(inAnim, animator->getInAnimation());
    EXPECT_EQ(outAnim, animator->getOutAnimation());

    // Forward flip: the entering view takes the IN slot (fromIndex == -1).
    animator->showNext();
    ASSERT_TRUE(inAnim->isRunning());
    View* entering = static_cast<View*>(inAnim->getTarget());
    ASSERT_NE(nullptr, entering);
    pumpFor(80);   // mid-flight, 10s animator: alpha stays below 1
    EXPECT_LT(entering->getAlpha(), 1.0f);

    // Second flip: the previous view leaves (toIndex == -1) on the OUT slot.
    animator->showNext();
    ASSERT_TRUE(outAnim->isRunning());
    View* leaving = static_cast<View*>(outAnim->getTarget());
    ASSERT_NE(nullptr, leaving);
    pumpFor(80);
    EXPECT_LT(leaving->getAlpha(), 1.0f);   // fading OUT from 1.0

    /* Reinforcement leg (neighbor review): the "ignores animate" contract
     * has exactly one undriven arm — setAdapter's showOnly(0, false)
     * (AdapterViewAnimator.java:976). Re-installing an adapter must STILL
     * fire the in-slot onto the new window's entering frame: the base
     * transition never reads its animate parameter (:270-278). isRunning()
     * alone is vacuous here (the 10s animator from leg 1 is still going), so
     * the load-bearing assertion is the TARGET identity: setTarget ran and
     * now points at the new adapter's displayed frame. The flush deleted
     * the previous window's frames, so `entering`/`leaving` are NOT touched
     * from here on — only the slot animators and the live current view. */
    auto adapterB = std::make_unique<FixedItems>(4, 10);
    animator->setAdapter(adapterB.get());
    relayout(animator);
    ASSERT_TRUE(inAnim->isRunning());                    // fired through animate=false
    EXPECT_NE(nullptr, inAnim->getTarget());
    EXPECT_EQ(animator->getCurrentView(), inAnim->getTarget());   // setTarget ran

    animator->setAdapter(nullptr);
    detach(animator);   // frees the adopted slot animators with the view
}

// SavedState round-trip: whichChild survives save/restore and the restored
// display comes up WITHOUT animation (AdapterViewAnimator.java:833-852 —
// onRestoreInstanceState assigns mWhichChild directly and re-displays with
// animate=false). The port's Parcel is write-forward only (no
// setDataPosition), so the round-trip rides the SavedState object itself
// plus a clean writeToParcel pass (the SpinnerStateCts.ParcelWritePath
// idiom).
TEST_F(StackViewFamilyRider, SavedStateRestoresDisplayedChild) {
    auto* saver = attach(new AdapterViewAnimator(&App::getInstance()));
    saver->setLayoutParams(new FrameLayout::LayoutParams(480, 400));

    auto adapterA = std::make_unique<FixedItems>(4, 10);
    saver->setAdapter(adapterA.get());
    relayout(saver);
    saver->setDisplayedChild(2);
    relayout(saver);
    ASSERT_EQ(2, saver->getDisplayedChild());   // real window state to save

    Parcelable* saved = saver->onSaveInstanceState();
    ASSERT_NE(nullptr, saved);
    auto* ss = dynamic_cast<AdapterViewAnimator::SavedState*>(saved);
    ASSERT_NE(nullptr, ss);
    EXPECT_EQ(2, ss->whichChild);               // the carried field
    // Clean write pass over the port's write-forward Parcel.
    cdroid::Parcel parcel;
    ss->writeToParcel(parcel, 0);

    saver->setAdapter(nullptr);
    detach(saver);

    // Restore leg: a fresh animator starts at child 0; the saved state must
    // move it to the saved index with no animation (the restore leg's
    // animate=false — observable as "it just appears", asserted by index).
    auto* restorer = attach(new AdapterViewAnimator(&App::getInstance()));
    restorer->setLayoutParams(new FrameLayout::LayoutParams(480, 400));
    auto adapterB = std::make_unique<FixedItems>(4, 10);
    restorer->setAdapter(adapterB.get());
    relayout(restorer);
    ASSERT_EQ(0, restorer->getDisplayedChild());

    restorer->onRestoreInstanceState(*saved);
    pumpUntilIdle();
    EXPECT_EQ(2, restorer->getDisplayedChild());
    View* shown = restorer->getCurrentView();
    ASSERT_TRUE(shown != nullptr);

    delete saved;
    restorer->setAdapter(nullptr);
    detach(restorer);
}

// The wheel leg: StackView.onGenericMotionEvent reads AXIS_VSCROLL only and
// routes through pacedScroll's 100ms throttle (StackView.java:586-616 —
// vscroll < 0 forward/showNext, vscroll > 0 backward/showPrevious, events
// inside the throttle window are silently DROPPED). The port mirrors the
// gate chain: SOURCE_CLASS_POINTER + ACTION_SCROLL + AXIS_VSCROLL.
TEST_F(StackViewFamilyRider, StackViewWheelScrollPacesThrough) {
    auto* stack = attach(new StackView(&App::getInstance()));
    stack->setLayoutParams(new FrameLayout::LayoutParams(480, 400));

    auto adapter = std::make_unique<FixedItems>(6, 10);
    stack->setAdapter(adapter.get());
    relayout(stack);
    ASSERT_EQ(0, stack->getDisplayedChild());

    // A wheel scroll event with AXIS_VSCROLL = -1.0 (one notch forward).
    // PointerProperties/PointerCoords are namespace-level structs (the
    // MotionEvent::obtain pointer-array overload takes them by address).
    auto scrollEvent = [](float vscroll) {
        PointerProperties props;
        PointerCoords coords;
        coords.setAxisValue(MotionEvent::AXIS_VSCROLL, vscroll);
        const nsecs_t now = SystemClock::uptimeMillis();
        MotionEvent* ev = MotionEvent::obtain(now, now,
                MotionEvent::ACTION_SCROLL, 1, &props, &coords,
                0, 0, 1.f, 1.f, 0, 0, InputDevice::SOURCE_CLASS_POINTER, 0);
        return ev;
    };

    // Forward: vscroll < 0 -> showNext. pacedScroll updates mWhichChild
    // synchronously (showNext -> setDisplayedChild -> showOnly), so the
    // index asserts without waiting for the slide animation to finish.
    MotionEvent* forward = scrollEvent(-1.f);
    stack->dispatchGenericMotionEvent(*forward);
    forward->recycle();
    EXPECT_EQ(1, stack->getDisplayedChild());

    // Inside the 100ms throttle window the event is silently dropped — the
    // index must NOT move (pacedScroll's rate cap, StackView.java:605-616).
    // The second event must land in the SAME loop turn as the first: any
    // pump between them waits out the slide animation (several hundred ms),
    // which is past the throttle window — the event would legitimately
    // fire there, and the case would assert the wrong premise.
    MotionEvent* throttled = scrollEvent(-1.f);
    stack->dispatchGenericMotionEvent(*throttled);
    throttled->recycle();
    EXPECT_EQ(1, stack->getDisplayedChild());

    // Past the window, reverse: vscroll > 0 -> showPrevious.
    pumpFor(150);
    MotionEvent* backward = scrollEvent(1.f);
    stack->dispatchGenericMotionEvent(*backward);
    backward->recycle();
    EXPECT_EQ(0, stack->getDisplayedChild());

    stack->setAdapter(nullptr);
    detach(stack);
}

// Port-only death proofs for the raw-this posted-runnable family knife
// (the 8895f9676 frame-flag precedent generalized): every closure that a
// View posts onto a handler now captures the dereferenced object's base
// View liveness handle and no-ops after death. Each case drives one site
// through the window the belt-pulls cannot reach — detach first (the
// removeCallbacks route is mAttachInfo-gated and goes silent), then destroy
// inside the delay window, then pump the still-queued entry.

/* AdapterViewFlipper mFlipRunnable: NOT a death proof — a vacuous-pass
 * audit, kept as the documentation of why. Every reachable destroy path
 * cancels the timer BEFORE the view dies: the detach sequence itself runs
 * onWindowVisibilityChanged(GONE) -> updateRunning(false) -> the
 * removeCallbacks pull (AOSP AdapterViewFlipper.java:98-103/:201-216, the
 * port wires both legs), and a delete-while-attached still has the dtor
 * belt with mAttachInfo live. AOSP leans on GC for the one remaining
 * window (post queued on a handler the view no longer reaches); the port
 * adds the liveness guard for it, but no choreography in this harness can
 * produce that window deterministically (the first attempt faulted on
 * both binaries and the neighbor's probe traced it to the case's own
 * double-delete; with the choreography split properly both binaries pass —
 * vacuous, because the pull already won). The guard is verified instead by
 * the family regression suites and the full gate. */
TEST_F(StackViewFamilyRider, FlipperTimerCancelOnEveryDestroyPath) {
    auto* flipper = attach(new AdapterViewFlipper(&App::getInstance()));
    flipper->setLayoutParams(new FrameLayout::LayoutParams(480, 400));
    flipper->setFlipInterval(300);

    auto adapter = std::make_unique<FixedItems>(2, 10);
    flipper->setAdapter(adapter.get());
    relayout(flipper);
    ASSERT_EQ(0, flipper->getDisplayedChild());

    flipper->startFlipping();
    ASSERT_TRUE(flipper->isFlipping());
    GUIEnvironment::content()->removeView(flipper);   // detach runs the pull
    pumpFor(50);
    delete flipper;
    pumpFor(500);   // nothing fires: the timer was cancelled at detach
    SUCCEED();
}

/* ProgressBar's mAccessibilityEventSender carries the same guard but has NO
 * deterministic death proof here: the sender only arms through
 * onProgressRefresh when AccessibilityManager is enabled (headless default:
 * disabled — the arm site is unreachable through public API). Its coverage
 * rides the ProgressBarCts regression family instead; the guard is the
 * identical shape carried by the flipper/animator stations. */

}  // namespace
