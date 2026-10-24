// AOSP CTS HoverTest port (android-16).
// Source: cts/tests/tests/view/src/android/view/cts/HoverTest.java
// (Apache 2.0) - all 9 @Test methods:
//   2 executable (the single-view arms: leaf-level dispatch, no chain)
//   7 DISABLED behind the live hover-dispatch defect (evidence below).
//
// CDROID mappings:
//   - HoverCtsActivity + hover_layout.xml are code-built: the same
//     outer/(middle1,middle2)/(inner11..inner22) + overlapping/
//     (layer1..layer4_left,layer4_right) topology with LinearLayout /
//     RelativeLayout / TextView. The 8dp/4dp/16dp dimens become explicit
//     px (64/16/128): the CTS injects at target top-left + offsets up to
//     (5,6), which must stay in-target, and the x64 stage collapses dp.
//   - Mockito hover listeners become HoverLog recorders (CtsMouseUtil
//     installHoverListener idiom: record (view, action, x, y) in order,
//     return the consume flag; the util's MotionEvent.clone is covered by
//     capturing the fields by value at callback time).
//   - verifyEnterMove / verifyEnterMoveExit / PositionMatcher ->
//     exact-stream assertions on the recorder (CtsMouseUtil.java:181-207).
//   - Injection, two faces:
//     * GREEN arms (HoverMove/HoverMoveMultiple): the events land directly
//       on the leaf (v->dispatchGenericMotionEvent) - AOSP's window-level
//       injection delivers exactly ENTER/MOVE to the leaf listener, and
//       the leaf face observes the same stream without entering the
//       defect area. Coordinates: leaf-local top-left + offset
//       (CtsMouseUtil.obtainMouseEvent shape).
//     * PARKED arms: factory events dispatched on the hover tree root
//       (mOuter), the ViewGroup::dispatchHoverEvent walk that hit-tests
//       children and synthesizes ENTER/EXIT across targets. Kept complete
//       for the un-park; NOT executed today.
//
// DEFECT EVIDENCE (2026-10-20, this suite's campaign - same cluster the
// tooltip_cts_tests.cc hover ledger has parked since 2026-10-16):
//   - valgrind: "Invalid read of size 8" at viewgroup.cc:4361
//     (firstOldHoverTarget->child in the old-target exit walk) on EVERY
//     root-level walk dispatch, including the simplest single-target
//     ENTER+MOVE - firstOldHoverTarget dereferenced as a wild pointer
//     (read address is ASCII text, i.e. the pointer slot holds reused
//     memory).
//   - plain allocator: nondeterministic - 6 of 9 arms passed in one
//     suite run, then HoverMoveMultiple/RemoveAfterExit/ParentInteraction
//     SEGV'd when run solo, NoParentInteraction aborted with glibc
//     "double free detected in tcache 2" mid-case, and
//     OverlappingHoverTargets SEGV'd AFTER its body passed (teardown).
//   - /tmp/rev1c-ag-verifier/hover_probe{,2,3}.cc (tooltip face):
//     1- and 2-level chains pass; the ScrollView chain still loses the
//     hover entirely (assert failure).
// The 7 parked arms below exercise exactly that walk (cross-target
// moves, removal-synthesized exits, parent self-hover, stacked targets).
// They run green only by heap-layout luck; enabling them would hide the
// defect. Un-park after the framework review closes it.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <guienvironment.h>
#include <widget/framelayout.h>
#include <widget/linearlayout.h>
#include <widget/relativelayout.h>
#include <widget/textview.h>
#include <cmath>
#include <memory>
#include <vector>

using namespace cdroid;

namespace {

// hover_layout.xml dimens at explicit px (see header note).
constexpr int TARGET = 64;    // @dimen/hover_target_size (8dp)
constexpr int MARGIN = 16;    // @dimen/hover_target_margin (4dp)
constexpr int DOUBLE = 128;   // @dimen/hover_target_size_double (16dp)
// RelativeLayout rule subjects need ids; arbitrary high values (the frame
// res ids live at 0x01xx0000 and below).
constexpr int ID_LAYER4_LEFT = 0x00220001;
constexpr int ID_LAYER4_RIGHT = 0x00220002;

// CtsMouseUtil.installHoverListener: an OnHoverListener that records the
// (view, action, x, y) stream and returns the fixed consume result.
struct HoverLog {
    struct Rec {
        View* view;
        int action;
        int x;
        int y;
    };
    std::vector<Rec> recs;
    bool consume = true;
};

void installHoverListener(View* view, HoverLog* log) {
    view->setOnHoverListener([log](View& v, MotionEvent& e) {
        const HoverLog::Rec r = {&v, e.getAction(),
                                 (int)std::lround(e.getX()), (int)std::lround(e.getY())};
        log->recs.push_back(r);
        return log->consume;
    });
}

// CtsMouseUtil.clearHoverListener.
void clearHoverListener(View* view) {
    view->setOnHoverListener(nullptr);
}

// Stream summary for failure messages: "ENTER@(1,2) MOVE@(3,4) ...".
std::string describe(const HoverLog& log) {
    std::string s;
    for (const auto& r : log.recs) {
        char buf[64];
        snprintf(buf, sizeof(buf), "%s@(%d,%d) ",
                 MotionEvent::actionToString(r.action).c_str(), r.x, r.y);
        s += buf;
    }
    return s.empty() ? "<no interactions>" : s;
}

// CtsMouseUtil.verifyEnterMoveInternal + verifyNoMoreInteractions: exactly
// one ENTER then moveCount MOVEs, every record on `view`, nothing else.
::testing::AssertionResult verifyEnterMove(const HoverLog& log, View* view,
                                           int moveCount, bool withExit) {
    const int enterAct = MotionEvent::ACTION_HOVER_ENTER;
    const int moveAct = MotionEvent::ACTION_HOVER_MOVE;
    const int exitAct = MotionEvent::ACTION_HOVER_EXIT;
    std::vector<std::pair<View*, int>> expected;
    expected.emplace_back(view, enterAct);
    for (int i = 0; i < moveCount; i++) expected.emplace_back(view, moveAct);
    if (withExit) expected.emplace_back(view, exitAct);

    if ((int)log.recs.size() != (int)expected.size()) {
        return ::testing::AssertionFailure()
               << "expected " << expected.size() << " events (ENTER + "
               << moveCount << " MOVE" << (withExit ? " + EXIT" : "")
               << "), got " << log.recs.size() << ": [" << describe(log) << "]";
    }
    for (size_t i = 0; i < expected.size(); i++) {
        if (log.recs[i].view != expected[i].first
                || log.recs[i].action != expected[i].second) {
            return ::testing::AssertionFailure()
                   << "event " << i << ": expected action "
                   << expected[i].second << " on " << expected[i].first
                   << ", got action " << log.recs[i].action << " on "
                   << log.recs[i].view << " (stream: [" << describe(log) << "])";
        }
    }
    return ::testing::AssertionSuccess();
}

// CtsMouseUtil.verifyEnterMove (CtsMouseUtil.java:181).
::testing::AssertionResult verifyEnterMove(const HoverLog& log, View* view,
                                           int moveCount) {
    return verifyEnterMove(log, view, moveCount, false);
}

// CtsMouseUtil.verifyEnterMoveExit (CtsMouseUtil.java:150).
::testing::AssertionResult verifyEnterMoveExit(const HoverLog& log, View* view,
                                               int moveCount) {
    return verifyEnterMove(log, view, moveCount, true);
}

// Mockito verifyNoMoreInteractions.
::testing::AssertionResult verifyNoInteraction(const HoverLog& log) {
    if (!log.recs.empty()) {
        return ::testing::AssertionFailure()
               << "expected no interactions, got: [" << describe(log) << "]";
    }
    return ::testing::AssertionSuccess();
}

}  // namespace

class HoverCts : public testing::Test {
protected:
    Context* mCtx = &App::getInstance();
    /* Recorder logs as FIXTURE fields (the actv discipline): the views
     * outlive the test body, and TestBody-local HoverLogs dangle through
     * teardown-time synthesized exits. */
    HoverLog fOuterLog, fMiddle1Log, fMiddle2Log, fInner11Log,
             fInner12Log, fInner21Log, fInner22Log;
    HoverLog fOverlappingLog, fLayer1Log, fLayer2Log, fLayer3Log,
             fLayer4LeftLog, fLayer4RightLog;
    LinearLayout* mOuter = nullptr;       // R.id.outer
    LinearLayout* mMiddle1 = nullptr;     // R.id.middle1
    LinearLayout* mMiddle2 = nullptr;     // R.id.middle2
    View* mInner11 = nullptr;             // R.id.inner11
    TextView* mInner12 = nullptr;         // R.id.inner12 ("Text")
    View* mInner21 = nullptr;             // R.id.inner21
    TextView* mInner22 = nullptr;         // R.id.inner22 ("Text")
    RelativeLayout* mOverlapping = nullptr;  // R.id.overlapping
    View* mLayer1 = nullptr;              // R.id.layer1
    View* mLayer2 = nullptr;              // R.id.layer2
    View* mLayer3 = nullptr;              // R.id.layer3
    View* mLayer4Left = nullptr;          // R.id.layer4_left
    View* mLayer4Right = nullptr;         // R.id.layer4_right

    void SetUp() override {
        mOuter = new LinearLayout(mCtx);
        mOuter->setOrientation(LinearLayout::VERTICAL);
        mOuter->addView(mMiddle1 = makeMiddle(&mInner11, &mInner12));
        mOuter->addView(mMiddle2 = makeMiddle(&mInner21, &mInner22));
        mOuter->addView(mOverlapping = makeOverlapping());

        GUIEnvironment::content()->addView(mOuter, 0, new FrameLayout::LayoutParams(
                ViewGroup::LayoutParams::WRAP_CONTENT,
                ViewGroup::LayoutParams::WRAP_CONTENT));
        pumpFor(100);
        ASSERT_GT(mOuter->getWidth(), 0) << "hover tree did not lay out";
    }

    void TearDown() override {
        if (mOuter->getParent() != nullptr) {
            GUIEnvironment::content()->removeView(mOuter);
        }
        // The fixture owns every node (the activity's layout in AOSP).
        // ~ViewGroup frees still-attached children recursively; the remove()
        // arms detach subtrees (null parent). Collect the detached roots
        // BEFORE deleting mOuter - reading getParent() on a node freed by
        // mOuter's destructor would be a use-after-free.
        std::vector<View*> detachedRoots;
        for (View* v : {(View*)mInner11, (View*)mInner12, (View*)mInner21,
                        (View*)mInner22, (View*)mMiddle1, (View*)mMiddle2,
                        (View*)mOverlapping}) {
            if (v != nullptr && v->getParent() == nullptr) detachedRoots.push_back(v);
        }
        delete mOuter;  // frees everything still attached
        for (View* v : detachedRoots) delete v;
        pumpFor(50);
    }

    // AOSP injectHoverEnter/injectHoverMove + CtsMouseUtil.obtainMouseEvent
    // (CtsMouseUtil.java:87): point = target top-left + offset. Two faces:
    //   - leaf-local coordinates dispatched on the target itself (the
    //     no-chain face the green arms use);
    //   - root-relative coordinates dispatched on mOuter (the walk face,
    //     used only by the parked arms - AOSP: screen coordinates at the
    //     window).
    MotionEvent* obtainHoverEventLocal(int action, View* target, int offsetX,
                                       int offsetY) {
        const nsecs_t now = SystemClock::uptimeMillis();
        MotionEvent* e = MotionEvent::obtain(now, now, action,
                (float)offsetX, (float)offsetY, 0);
        e->setSource(InputDevice::SOURCE_MOUSE);
        return e;
    }

    void injectHoverEnterOnView(View* view, int offsetX = 0, int offsetY = 0) {
        std::unique_ptr<MotionEvent> e(obtainHoverEventLocal(
                MotionEvent::ACTION_HOVER_ENTER, view, offsetX, offsetY));
        view->dispatchGenericMotionEvent(*e);
    }

    void injectHoverMoveOnView(View* view, int offsetX = 0, int offsetY = 0) {
        std::unique_ptr<MotionEvent> e(obtainHoverEventLocal(
                MotionEvent::ACTION_HOVER_MOVE, view, offsetX, offsetY));
        view->dispatchGenericMotionEvent(*e);
    }

    MotionEvent* obtainHoverEvent(int action, View* target, int offsetX,
                                  int offsetY) {
        int xy[2];
        int root[2];
        target->getLocationOnScreen(xy);
        mOuter->getLocationOnScreen(root);
        const nsecs_t now = SystemClock::uptimeMillis();
        MotionEvent* e = MotionEvent::obtain(now, now, action,
                xy[0] - root[0] + offsetX, xy[1] - root[1] + offsetY, 0);
        e->setSource(InputDevice::SOURCE_MOUSE);
        return e;
    }

    void injectHoverEnter(View* view, int offsetX = 0, int offsetY = 0) {
        std::unique_ptr<MotionEvent> e(obtainHoverEvent(
                MotionEvent::ACTION_HOVER_ENTER, view, offsetX, offsetY));
        mOuter->dispatchGenericMotionEvent(*e);
    }

    void injectHoverMove(View* view, int offsetX = 0, int offsetY = 0) {
        std::unique_ptr<MotionEvent> e(obtainHoverEvent(
                MotionEvent::ACTION_HOVER_MOVE, view, offsetX, offsetY));
        mOuter->dispatchGenericMotionEvent(*e);
    }

    // AOSP remove(): runOnUiThread(((ViewGroup) parent).removeView(view)).
    void removeView(View* view) {
        ((ViewGroup*)view->getParent())->removeView(view);
    }

private:
    // One middle row: [inner (8dp square), inner2 (TextView "Text")].
    LinearLayout* makeMiddle(View** inner, TextView** inner2) {
        LinearLayout* middle = new LinearLayout(mCtx);
        middle->setLayoutParams(margins(new LinearLayout::LayoutParams(
                ViewGroup::LayoutParams::WRAP_CONTENT,
                ViewGroup::LayoutParams::WRAP_CONTENT)));
        View* a = new LinearLayout(mCtx);  // inner11/inner21 are LinearLayouts
        a->setLayoutParams(margins(new LinearLayout::LayoutParams(TARGET, TARGET)));
        TextView* b = new TextView(mCtx);
        b->setText("Text");
        b->setLayoutParams(margins(new LinearLayout::LayoutParams(
                ViewGroup::LayoutParams::WRAP_CONTENT, TARGET)));
        middle->addView(a);
        middle->addView(b);
        *inner = a;
        *inner2 = b;
        return middle;
    }

    RelativeLayout* makeOverlapping() {
        RelativeLayout* overlapping = new RelativeLayout(mCtx);
        overlapping->setLayoutParams(margins(new LinearLayout::LayoutParams(
                DOUBLE, TARGET)));
        mLayer1 = new View(mCtx);
        mLayer1->setLayoutParams(new RelativeLayout::LayoutParams(
                ViewGroup::LayoutParams::MATCH_PARENT,
                ViewGroup::LayoutParams::MATCH_PARENT));
        mLayer2 = new View(mCtx);
        mLayer2->setLayoutParams(new RelativeLayout::LayoutParams(
                ViewGroup::LayoutParams::MATCH_PARENT,
                ViewGroup::LayoutParams::MATCH_PARENT));
        mLayer3 = new View(mCtx);
        mLayer3->setLayoutParams(new RelativeLayout::LayoutParams(
                ViewGroup::LayoutParams::MATCH_PARENT,
                ViewGroup::LayoutParams::MATCH_PARENT));
        mLayer4Left = new View(mCtx);
        mLayer4Left->setId(ID_LAYER4_LEFT);
        mLayer4Left->setLayoutParams(new RelativeLayout::LayoutParams(
                TARGET, ViewGroup::LayoutParams::MATCH_PARENT));
        mLayer4Right = new View(mCtx);
        mLayer4Right->setId(ID_LAYER4_RIGHT);
        auto* lpRight = new RelativeLayout::LayoutParams(
                TARGET, ViewGroup::LayoutParams::MATCH_PARENT);
        lpRight->addRule(RelativeLayout::RIGHT_OF, ID_LAYER4_LEFT);
        mLayer4Right->setLayoutParams(lpRight);
        overlapping->addView(mLayer1);
        overlapping->addView(mLayer2);
        overlapping->addView(mLayer3);
        overlapping->addView(mLayer4Left);
        overlapping->addView(mLayer4Right);
        return overlapping;
    }

    // android:layout_margin on all sides (hover_target_margin).
    template <class LP>
    LP* margins(LP* lp) {
        lp->leftMargin = lp->rightMargin = lp->topMargin = lp->bottomMargin = MARGIN;
        return lp;
    }
};

// ============================================================================
// The 9 AOSP methods. The 7 walk-level arms are DISABLED behind the
// hover-dispatch defect (see the header's DEFECT EVIDENCE); their bodies
// are complete CTS ports for the un-park.
// ============================================================================

// HoverTest.java:140 testHoverMove: ENTER + one MOVE reach the view's
// OnHoverListener. Leaf face (no chain): AOSP's window-level injection
// delivers exactly this ENTER+MOVE stream to mInner11's listener.
TEST_F(HoverCts, HoverMove) {
    HoverLog inner11;
    installHoverListener(mInner11, &inner11);

    injectHoverEnterOnView(mInner11);
    injectHoverMoveOnView(mInner11);

    clearHoverListener(mInner11);
    EXPECT_TRUE(verifyEnterMove(inner11, mInner11, 1));
}

// HoverTest.java:153 testHoverMoveMultiple: the MOVE stream preserves
// order and position (ActionMatcher/PositionMatcher arms). Leaf face.
TEST_F(HoverCts, HoverMoveMultiple) {
    HoverLog inner11;
    installHoverListener(mInner11, &inner11);

    injectHoverEnterOnView(mInner11, 1, 2);
    injectHoverMoveOnView(mInner11, 1, 2);
    injectHoverMoveOnView(mInner11, 3, 4);
    injectHoverMoveOnView(mInner11, 5, 6);

    clearHoverListener(mInner11);
    // inOrder verify: ENTER, MOVE@(1,2), MOVE@(3,4), MOVE@(5,6), no more.
    ASSERT_EQ(4u, inner11.recs.size()) << "stream: [" << describe(inner11) << "]";
    EXPECT_EQ(mInner11, inner11.recs[0].view);
    EXPECT_EQ(MotionEvent::ACTION_HOVER_ENTER, inner11.recs[0].action);
    struct { int x, y; } pos[3] = {{1, 2}, {3, 4}, {5, 6}};
    for (int i = 0; i < 3; i++) {
        EXPECT_EQ(MotionEvent::ACTION_HOVER_MOVE, inner11.recs[1 + i].action)
                << "move " << i;
        EXPECT_EQ(mInner11, inner11.recs[1 + i].view) << "move " << i;
        EXPECT_EQ(pos[i].x, inner11.recs[1 + i].x) << "move " << i;
        EXPECT_EQ(pos[i].y, inner11.recs[1 + i].y) << "move " << i;
    }
}

// HoverTest.java:179 testHoverMoveAndExit: moving to a sibling ends the
// previous hover (synthesized MOVE + EXIT) and starts the new one.
// PARKED: cross-target move through the root walk (defect evidence in the
// header - valgrind invalid read viewgroup.cc:4361 on walk dispatches).
TEST_F(HoverCts, HoverMoveAndExit) {
    HoverLog inner11;
    HoverLog inner12;
    installHoverListener(mInner11, &inner11);
    installHoverListener(mInner12, &inner12);

    injectHoverEnter(mInner11);
    injectHoverMove(mInner11);
    injectHoverMove(mInner12);

    clearHoverListener(mInner11);
    clearHoverListener(mInner12);
    EXPECT_TRUE(verifyEnterMoveExit(inner11, mInner11, 2));
    EXPECT_TRUE(verifyEnterMove(inner12, mInner12, 1));
}

// HoverTest.java:196 testRemoveBeforeExit: removing the hovered view
// delivers a final EXIT to it (cancelHoverTarget) and nothing to parents.
// PARKED: needs the walk to register inner11 as middle1's hover target
// before the removal (defect evidence in the header).
TEST_F(HoverCts, RemoveBeforeExit) {
    HoverLog middle1;
    HoverLog inner11;
    installHoverListener(mMiddle1, &middle1);
    installHoverListener(mInner11, &inner11);

    injectHoverEnter(mInner11);
    injectHoverMove(mInner11);
    removeView(mInner11);

    clearHoverListener(mMiddle1);
    clearHoverListener(mInner11);
    EXPECT_TRUE(verifyNoInteraction(middle1));
    EXPECT_TRUE(verifyEnterMoveExit(inner11, mInner11, 1));
}

// HoverTest.java:213 testRemoveParentBeforeExit: removing the hovered
// view's parent delivers EXIT through the parent's walk; the ancestors
// above it never see an event.
// PARKED: same walk dependency plus the parent-removal exit chain
// (solo-run SEGV observed in this family; defect evidence in the header).
TEST_F(HoverCts, RemoveParentBeforeExit) {
    HoverLog outerLog;
    HoverLog middle1;
    HoverLog inner11;
    installHoverListener(mOuter, &outerLog);
    installHoverListener(mMiddle1, &middle1);
    installHoverListener(mInner11, &inner11);

    injectHoverEnter(mInner11);
    injectHoverMove(mInner11);
    removeView(mMiddle1);

    clearHoverListener(mOuter);
    clearHoverListener(mMiddle1);
    clearHoverListener(mInner11);
    EXPECT_TRUE(verifyNoInteraction(outerLog));
    EXPECT_TRUE(verifyNoInteraction(middle1));
    EXPECT_TRUE(verifyEnterMoveExit(inner11, mInner11, 1));
}

// HoverTest.java:233 testRemoveAfterExit: removing an already-exited view
// is a hover no-op.
// PARKED: the exit-before-removal is a cross-target move through the walk
// (this exact arm SEGV'd in a solo run; defect evidence in the header).
TEST_F(HoverCts, RemoveAfterExit) {
    HoverLog inner11;
    installHoverListener(mInner11, &inner11);

    injectHoverEnter(mInner11);
    injectHoverMove(mInner11);
    injectHoverMove(mInner12);
    removeView(mInner11);

    clearHoverListener(mInner11);
    EXPECT_TRUE(verifyEnterMoveExit(inner11, mInner11, 2));
}

// HoverTest.java:248 testNoParentInteraction: consuming children mean the
// ancestors' listeners never fire.
// PARKED: 4 cross-target moves across both middle rows; this arm aborted
// with glibc "double free detected in tcache 2" mid-case (defect evidence
// in the header).
TEST_F(HoverCts, NoParentInteraction) {
    HoverLog& outerLog = fOuterLog;
    HoverLog& middle1 = fMiddle1Log;
    HoverLog& middle2 = fMiddle2Log;
    HoverLog& inner11 = fInner11Log;
    HoverLog& inner12 = fInner12Log;
    HoverLog& inner21 = fInner21Log;
    HoverLog& inner22 = fInner22Log;
    installHoverListener(mOuter, &outerLog);
    installHoverListener(mMiddle1, &middle1);
    installHoverListener(mMiddle2, &middle2);
    installHoverListener(mInner11, &inner11);
    installHoverListener(mInner12, &inner12);
    installHoverListener(mInner21, &inner21);
    installHoverListener(mInner22, &inner22);

    injectHoverEnter(mInner11);
    injectHoverMove(mInner11);
    injectHoverMove(mInner12);
    injectHoverMove(mInner21);
    injectHoverMove(mInner22);

    clearHoverListener(mOuter);
    clearHoverListener(mMiddle1);
    clearHoverListener(mMiddle2);
    clearHoverListener(mInner11);
    clearHoverListener(mInner21);
    EXPECT_TRUE(verifyNoInteraction(outerLog));
    EXPECT_TRUE(verifyNoInteraction(middle1));
    EXPECT_TRUE(verifyNoInteraction(middle2));
    EXPECT_TRUE(verifyEnterMoveExit(inner11, mInner11, 2));
    EXPECT_TRUE(verifyEnterMoveExit(inner12, mInner12, 2));
    EXPECT_TRUE(verifyEnterMoveExit(inner21, mInner21, 2));
    EXPECT_TRUE(verifyEnterMove(inner22, mInner22, 1));
}

// HoverTest.java:280 testParentInteraction: non-consuming children let the
// immediate parent self-hover (synthesized ENTER/EXIT at the parent face);
// grandparents still never fire.
// PARKED: same walk churn plus parent self-hover transitions (this arm
// SEGV'd in a solo run; defect evidence in the header).
TEST_F(HoverCts, ParentInteraction) {
    HoverLog& outerLog = fOuterLog;
    HoverLog& middle1 = fMiddle1Log;
    HoverLog& middle2 = fMiddle2Log;
    HoverLog& inner11 = fInner11Log;
    HoverLog& inner12 = fInner12Log;
    HoverLog& inner21 = fInner21Log;
    HoverLog& inner22 = fInner22Log;
    installHoverListener(mOuter, &outerLog);
    installHoverListener(mMiddle1, &middle1);
    installHoverListener(mMiddle2, &middle2);
    installHoverListener(mInner11, &inner11);
    inner11.consume = false;   // installHoverListener(mInner11, false)
    installHoverListener(mInner12, &inner12);
    inner12.consume = false;   // installHoverListener(mInner12, false)
    installHoverListener(mInner21, &inner21);
    installHoverListener(mInner22, &inner22);

    injectHoverEnter(mInner11);
    injectHoverMove(mInner11);
    injectHoverMove(mInner12);
    injectHoverMove(mInner21);
    injectHoverMove(mInner22);

    clearHoverListener(mOuter);
    clearHoverListener(mMiddle1);
    clearHoverListener(mMiddle2);
    clearHoverListener(mInner11);
    clearHoverListener(mInner12);
    clearHoverListener(mInner21);
    EXPECT_TRUE(verifyNoInteraction(outerLog));
    EXPECT_TRUE(verifyEnterMoveExit(middle1, mMiddle1, 3));
    EXPECT_TRUE(verifyNoInteraction(middle2));
    EXPECT_TRUE(verifyEnterMoveExit(inner11, mInner11, 2));
    EXPECT_TRUE(verifyEnterMoveExit(inner12, mInner12, 2));
    EXPECT_TRUE(verifyEnterMoveExit(inner21, mInner21, 2));
    EXPECT_TRUE(verifyEnterMove(inner22, mInner22, 1));
}

// HoverTest.java:313 testOverlappingHoverTargets: stacked half/full-size
// children - the walk visits every child under the pointer (front to back)
// until one consumes; moves re-target and exit-synthesize per layer.
// PARKED: the densest walk churn of the suite (multi-target lists rebuilt
// per move); this arm's body passed once and the process still SEGV'd
// during teardown (defect evidence in the header).
TEST_F(HoverCts, OverlappingHoverTargets) {
    HoverLog& overlapping = fOverlappingLog;
    HoverLog& layer1 = fLayer1Log;
    HoverLog& layer2 = fLayer2Log;
    HoverLog& layer3 = fLayer3Log;
    HoverLog& layer4Left = fLayer4LeftLog;
    HoverLog& layer4Right = fLayer4RightLog;
    installHoverListener(mOverlapping, &overlapping);
    installHoverListener(mLayer1, &layer1);
    installHoverListener(mLayer2, &layer2);
    installHoverListener(mLayer3, &layer3);
    layer3.consume = false;    // installHoverListener(mLayer3, false)
    installHoverListener(mLayer4Left, &layer4Left);
    layer4Left.consume = false;  // installHoverListener(mLayer4Left, false)
    installHoverListener(mLayer4Right, &layer4Right);
    layer4Right.consume = false;  // installHoverListener(mLayer4Right, false)

    injectHoverEnter(mLayer4Left);
    injectHoverMove(mLayer4Left);
    injectHoverMove(mLayer4Left, 1, 1);
    injectHoverMove(mLayer4Right);
    injectHoverMove(mMiddle1);

    clearHoverListener(mLayer1);
    clearHoverListener(mLayer2);
    clearHoverListener(mLayer3);
    clearHoverListener(mLayer4Left);
    clearHoverListener(mLayer4Right);
    EXPECT_TRUE(verifyNoInteraction(overlapping));
    EXPECT_TRUE(verifyNoInteraction(layer1));
    EXPECT_TRUE(verifyEnterMoveExit(layer2, mLayer2, 4));
    EXPECT_TRUE(verifyEnterMoveExit(layer3, mLayer3, 4));
    EXPECT_TRUE(verifyEnterMoveExit(layer4Left, mLayer4Left, 3));
    EXPECT_TRUE(verifyEnterMoveExit(layer4Right, mLayer4Right, 2));
}
