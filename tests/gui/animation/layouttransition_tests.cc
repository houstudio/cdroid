/* LayoutTransition runtime regressions. Both cases lock crashes found by the
 * never-before-built apps/samples/layouttransition.cc smoke run (2026-09-17):
 *
 * 1. TopOfParentHierarchySurvivesAdd — the parent-hierarchy walk fed the top
 *    container into setupChangeAnimation with a null parent (AOSP guards with
 *    `parentParent instanceof ViewGroup`, java:786-792); the layout listener
 *    captured that null and the next layout pass dereferenced it in
 *    requestTransitionStart.
 *
 * 2. PendingRemoverLeavesListenerAosp — AOSP's pending-anim remover
 *    (LayoutTransition.java:871-876) does exactly one thing on end:
 *    pendingAnimations.remove(child). No self-delete, no listener detach —
 *    the listener stays on the child and a LATE layout pass may still promote
 *    the clone (GC kept it alive there; RC Wave 2's sp-pinned closure is the
 *    port's equivalent). The old port detached the listener in the remover
 *    (a no-GC-era invention); that behavior is retired, and the promotion
 *    overwriting later layout sizes is the known AOSP
 *    animator-vs-layout quirk family — this case locks the faithful outcome.
 */
#include <gtest/gtest.h>
#include <core/app.h>
#include <view/view.h>
#include <view/viewgroup.h>
#include <widget/linearlayout.h>
#include <widget/button.h>
#include <animation/layouttransition.h>
#include "guienvironment.h"
using namespace cdroid;

class LAYOUTTRANSITION : public testing::Test {
public:
    virtual void SetUp() {}
    virtual void TearDown() {}
};

static void layoutAt(ViewGroup* vg, int w, int h) {
    vg->measure(View::MeasureSpec::makeMeasureSpec(w, View::MeasureSpec::EXACTLY),
                View::MeasureSpec::makeMeasureSpec(h, View::MeasureSpec::EXACTLY));
    vg->layout(0, 0, w, h);
}

// Three-level hierarchy with the transition on the middle level: adding a view
// walks up to the top container whose getParent() is null — the listener must
// not capture that null (crash before the instanceof-guard fix).
TEST_F(LAYOUTTRANSITION, TopOfParentHierarchySurvivesAdd) {
    App& app = App::getInstance();
    LinearLayout* top = new LinearLayout(&app);
    top->setOrientation(LinearLayout::VERTICAL);
    LinearLayout* middle = new LinearLayout(&app);
    middle->setOrientation(LinearLayout::VERTICAL);
    top->addView(middle);
    LinearLayout* existing = new LinearLayout(&app);
    middle->addView(existing);
    middle->setLayoutTransition(new LayoutTransition());

    layoutAt(top, 320, 240);
    // Add -> runChangeTransition -> parent-hierarchy walk past the top.
    Button* btn = new Button(&app); btn->setText("Add");
    // LinearLayout's own LayoutParams type: feeding a bare
    // ViewGroup::LayoutParams makes addViewInner copy-convert it (AOSP
    // java:5297-5299; the port keeps the source caller-owned) and strands
    // the source object.
    middle->addView(btn, new LinearLayout::LayoutParams(
            LinearLayout::LayoutParams::MATCH_PARENT, 40));
    // Size-changing relayout of the whole tree fires the change listeners.
    layoutAt(top, 320, 280);
    layoutAt(top, 320, 300);
    pumpUntilIdle(600);

    EXPECT_EQ(top->getHeight(), 300);
    EXPECT_EQ(btn->getHeight(), 40);
    // removeAllViews detaches without deleting (viewgroup.cc:2291); the
    // test owns the tree. Kill the ROOT first — ~ViewGroup deletes the
    // LayoutTransition BEFORE the children (viewgroup.cc:253 < :257-259),
    // so the LT's listener sweep (layouttransition.cc:118) still sees live
    // children — then free the detached ones (which no LT references).
    top->removeAllViews();
    delete top;
    delete middle;
}

// AOSP pendingRemover behavior (java:871-876): the end callback only drops
// the pending entry; the layout listener stays on the child. A late layout
// pass then promotes the still-alive clone (sp-pinned closure = the GC role)
// — the no-UAF guarantee rides the pinning, NOT a listener detach. The
// promoted animator then writes over the later layout sizes (the known AOSP
// animator-vs-layout quirk): height lands at 320, the size the animator
// captured, not the 360 the subsequent layout asked for.
TEST_F(LAYOUTTRANSITION, PendingRemoverLeavesListenerAosp) {
    App& app = App::getInstance();
    LinearLayout* vg = new LinearLayout(&app);
    vg->setOrientation(LinearLayout::VERTICAL);
    LinearLayout* existing = new LinearLayout(&app);
    vg->addView(existing);
    LayoutTransition* lt = new LayoutTransition();
    lt->setDuration(100);
    vg->setLayoutTransition(lt);

    layoutAt(vg, 320, 240);
    Button* btn = new Button(&app); btn->setText("Add");
    // Same as above: the LinearLayout's own type, no stranded source.
    vg->addView(btn, new LinearLayout::LayoutParams(
            LinearLayout::LayoutParams::MATCH_PARENT, 40));
    // Drain past duration+100ms with the animator still pending (no relayout
    // during the pending window, so the promotion never happened yet).
    pumpFor(500);
    // Now relayout: the listener is STILL registered (AOSP leaves it; the
    // promoted animator's sp-pinned closure sees a live clone, not the freed
    // memory the old raw-capture port had). The same choreography that used
    // to be the UAF reproducer now must simply not crash.
    layoutAt(vg, 320, 320);
    layoutAt(vg, 320, 360);
    pumpUntilIdle(600);

    /* AOSP-faithful outcome, post B11 (Wave 2 knife-4): the change
     * clone's start/end keyframes sample the SAME post-layout state
     * (setupStartValues ran at setup time; setupEndValues runs at the
     * late layout's state — the anim stayed pinned by the sp closure,
     * so the end values land on the post-layout 360 state), the
     * valuesDiffer short-circuit keeps the animator from fighting the
     * layout: the LAST layout's value stands. The old 320 capture
     * depended on the retired hasValue guard's re-baseline path; with
     * the AOSP fill loop (java:818-857) this is the honest walk. */
    EXPECT_EQ(vg->getHeight(), 360);
    EXPECT_EQ(btn->getHeight(), 40);
    vg->removeAllViews();
    // Same as above: root first (LT sweep sees live children), then the
    // detached children. btn too — removeAllViews only detaches it; left
    // undeleted it strands its whole island (theme SLA clone via the cache's
    // newInstance + the measured BoringLayout/TextLine chain — the 18,692B
    // vg definite this case contributed).
    delete vg;
    delete existing;
    delete btn;
}

/* The Wave-2-era handoff ledger item, as a death proof. AOSP
 * setLayoutTransition cancels the previous transition but leaves its PENDING
 * layout listeners on the group's children — harmless there, because the GC
 * keeps the replaced transition alive. The C++ app is expected to delete it,
 * and the ~LayoutTransition sweep only reaches window-attached children, so
 * on this standalone tree the stale closure (capturing the freed
 * transition's `this`) fires at the next layout pass — unless the handoff
 * point itself detaches them (setLayoutTransition -> detachLayoutChange
 * Listeners: at that moment every child in the old map is the group's own
 * and provably alive). */
TEST_F(LAYOUTTRANSITION, HandoffDuringPendingWindowDetachesOldListeners) {
    App& app = App::getInstance();
    LinearLayout* vg = new LinearLayout(&app);
    vg->setOrientation(LinearLayout::VERTICAL);
    LinearLayout* existing = new LinearLayout(&app);
    /* Weighted so every relayout of the tree CHANGES this child's bounds —
       an empty wrap-content child would sit at a stable 0 height and never
       fire its layout listener, leaving the death proof vacuous. */
    vg->addView(existing, new LinearLayout::LayoutParams(
            LinearLayout::LayoutParams::MATCH_PARENT, 0, 1.f));
    LayoutTransition* ltA = new LayoutTransition();
    ltA->setDuration(100);
    vg->setLayoutTransition(ltA);

    layoutAt(vg, 320, 240);
    // Arm the pending window: the add leaves a layout listener on `existing`
    // capturing ltA (setupChangeAnimation).
    Button* btn = new Button(&app); btn->setText("Add");
    vg->addView(btn, new LinearLayout::LayoutParams(
            LinearLayout::LayoutParams::MATCH_PARENT, 40));

    // Handoff BEFORE any promotion/pump — right inside the pending window —
    // then free the replaced transition the way an app avoiding the leak
    // would. dtor sweep cannot help here: the tree is not window-attached.
    LayoutTransition* ltB = new LayoutTransition();
    vg->setLayoutTransition(ltB);
    delete ltA;

    // The relayouts are the trigger: `existing`'s bounds change each pass, so
    // its stale listener (were it still registered) would run its captured
    // `this` on freed memory.
    layoutAt(vg, 320, 300);
    layoutAt(vg, 320, 360);
    pumpUntilIdle(600);

    // Layout stands on its own now — no old-transition animator fights it.
    EXPECT_EQ(vg->getHeight(), 360);
    EXPECT_EQ(btn->getHeight(), 40);

    vg->removeAllViews();
    delete vg;          // frees ltB through mTransition
    delete existing;
    delete btn;
}
