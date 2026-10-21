// AOSP CTS PointerCaptureTest port (android-16 r4 tree).
// Source: tests/tests/view/src/android/view/cts/PointerCaptureTest.java
// (Apache 2.0) — all 6 @Test methods:
//   2 executable split arms
//   + 6 DISABLED arms (4 whole-method + 2 split twins), every one carrying
//     the framework-gap evidence inline.
//
// Framework facts (verified in this tree):
//   - View::requestPointerCapture/releasePointerCapture (view.cc:4169/4176)
//     forward to ViewGroup::requestPointerCapture(bool), which is a //TODO
//     no-op stub (viewgroup.cc:3145): it never sets mPointerCapture and never
//     invokes handlePointerCaptureChanged (viewgroup.cc:3149 — that setter is
//     not called from anywhere either). Consequence: hasPointerCapture()
//     (root ViewGroup::mPointerCapture, viewgroup.cc:3141, init false at
//     viewgroup.cc:176) is permanently false, so NO capture-state arm can
//     run through the public API.
//   - Window focus loss does not release capture: AOSP ViewRootImpl's
//     focus-lost branch calls handlePointerCaptureChanged(false)
//     (ViewRootImpl.java:4799-4801); the port's Window::dispatchWindowFocus
//     Changed (cdwindow.cc:962) has no capture-release arm, and
//     ViewGroup::handlePointerCaptureChanged has no caller (see above).
//   - What IS faithful: the dispatch plumbing. View::dispatchCapturedPointer
//     Event (view.cc:8803, same early !hasPointerCapture bail as
//     View.java:16716), ViewGroup::dispatchCapturedPointerEvent
//     (viewgroup.cc:4076, focused-self / mFocused-child routing of
//     ViewGroup.java), View::dispatchPointerCaptureChanged →
//     onPointerCaptureChange (view.cc:4187) and ViewGroup's children
//     recursion (viewgroup.cc:4091). Those drive the executable arms.
//
// CDROID mappings:
//   - PointerCaptureCtsActivity + pointer_capture_layout.xml are code-built:
//     the fixture below rebuilds the outer/inner/target/target2 tree on the
//     shared content pane. The Activity's own onPointerCaptureChanged /
//     hasPointerCapture arms (mActivity.*) have no CDROID counterpart — there
//     is no Activity class; those assertions are noted per case, not dropped.
//   - PointerCaptureGroup/PointerCaptureView (AOSP recorder subclasses)
//     become the two mock classes below; Mockito listener mocks become the
//     DispatchRecorder structs (spannable_core idiom) writing into one
//     shared DispatchLog — Mockito's inOrder(...) across several mocks needs
//     exactly that: one global timeline with per-listener tags.
//   - CtsMouseUtil (installHoverListener / clearHoverListener /
//     obtainMouseEvent / verifyEnterMove / verifyEnterMoveExit) is ported as
//     the same-named helpers below (see hover_cts_tests.cc for the single-
//     suite variant).
//   - PollingCheck.waitFor(view::hasFocus) -> pumpUntil (GUIEnvironment).
//   - MotionEvent.obtain + direct dispatch stands in for sendPointerSync/
//     sendTrackballEventSync (no instrumentation input path): mouse hover
//     events (SOURCE_CLASS_POINTER) are dispatched on the tree root's
//     generic-motion entry with root-relative coordinates; relative mouse
//     events (SOURCE_MOUSE_RELATIVE, captured-pointer territory) are
//     dispatched on the root's captured-pointer entry — with capture
//     engaged, AOSP ViewRootImpl routes them to
//     mView.dispatchCapturedPointerEvent (ViewRootImpl.java:8333).
#include <gtest/gtest.h>
#include <cdroid.h>
#include <climits>
#include <core/inputdevice.h>
#include <view/motionevent.h>
#include <view/view.h>
#include <widget/framelayout.h>
#include <widget/linearlayout.h>
#include <guienvironment.h>
#include <atomic>
#include <string>
#include <vector>

using namespace cdroid;

namespace {

// R.id.* stand-ins for pointer_capture_layout.xml.
constexpr int OUTER_ID   = 0x00081001;  // @+id/outer
constexpr int INNER_ID   = 0x00081002;  // @+id/inner
constexpr int TARGET_ID  = 0x00081003;  // @+id/target
constexpr int TARGET2_ID = 0x00081004;  // @+id/target2

// Listener tags for the shared in-order timeline (Mockito mock identity).
constexpr int TAG_LISTENER_OUTER        = 0;  // hover leg only
constexpr int TAG_LISTENER_INNER        = 1;
constexpr int TAG_LISTENER_TARGET       = 2;
constexpr int TAG_LISTENER_TARGET2      = 3;
constexpr int TAG_HOVER_LISTENER_TARGET2 = 4;

// One shared Mockito-inOrder timeline: every listener delivery appends
// (listener tag, view, action, x, y), captured by value at callback time
// (AOSP clones the MotionEvent in the wrapping listener for the same
// reason — framework event reuse, PointerCaptureTest.java:134-135).
struct DispatchLog {
    struct Entry { int tag; View* view; int action; int x; int y; };
    std::vector<Entry> entries;
};

// Failure-message stream summary: "Inner: MOVE@(1,2) ...".
std::string describeTagged(const std::vector<DispatchLog::Entry>& entries) {
    std::string s;
    char buf[80];
    for (const auto& e : entries) {
        snprintf(buf, sizeof(buf), "[L%d] %s@(%.0f,%.0f) ", e.tag,
                MotionEvent::actionToString(e.action),
                (double)e.x, (double)e.y);
        s += buf;
    }
    return s.empty() ? "<no interactions>" : s;
}

// AOSP PointerCaptureTest.installCapturedPointerListener (:130-139) and
// CtsMouseUtil.installHoverListener (CtsMouseUtil.java:44-56): a recorder
// whose wrapping listener records every (view, event) pair into the shared
// timeline and returns the fixed consume result.
struct DispatchRecorder {
    int tag;
    DispatchLog* log;
    bool consume = true;

    View::OnCapturedPointerListener capturedListener() {
        return [this](View& v, MotionEvent& e) {
            log->entries.push_back({tag, &v, e.getAction(),
                    (int)(e.getX() + 0.5f), (int)(e.getY() + 0.5f)});
            return consume;
        };
    }
    View::OnHoverListener hoverListener() {
        return [this](View& v, MotionEvent& e) {
            log->entries.push_back({tag, &v, e.getAction(),
                    (int)(e.getX() + 0.5f), (int)(e.getY() + 0.5f)});
            return consume;
        };
    }
};

// AOSP clearCapturedPointerListener (:141-143) / CtsMouseUtil.clearHover
// Listener (CtsMouseUtil.java:58-60).
void clearCapturedPointerListener(View* view) {
    view->setOnCapturedPointerListener(View::OnCapturedPointerListener());
}
void clearHoverListener(View* view) {
    view->setOnHoverListener(nullptr);
}

// CtsMouseUtil.verifyEnterMoveInternal + verifyNoMoreInteractions
// (CtsMouseUtil.java:159-165), on one listener's sub-stream: exactly one
// ENTER, then moveCount MOVEs, then (withExit) one EXIT — every record on
// `view`, nothing else.
::testing::AssertionResult verifyEnterMove(const DispatchLog& log, int tag,
                                           View* view, int moveCount,
                                           bool withExit) {
    std::vector<DispatchLog::Entry> stream;
    for (const auto& e : log.entries) {
        if (e.tag == tag) stream.push_back(e);
    }
    std::vector<std::pair<View*, int>> expected;
    expected.emplace_back(view, MotionEvent::ACTION_HOVER_ENTER);
    for (int i = 0; i < moveCount; i++) {
        expected.emplace_back(view, MotionEvent::ACTION_HOVER_MOVE);
    }
    if (withExit) expected.emplace_back(view, MotionEvent::ACTION_HOVER_EXIT);

    if (stream.size() != expected.size()) {
        return ::testing::AssertionFailure()
               << "listener " << tag << ": expected " << expected.size()
               << " events (ENTER + " << moveCount << " MOVE"
               << (withExit ? " + EXIT" : "") << "), got " << stream.size()
               << ": [" << describeTagged(stream) << "]";
    }
    for (size_t i = 0; i < expected.size(); i++) {
        if (stream[i].view != expected[i].first
                || stream[i].action != expected[i].second) {
            return ::testing::AssertionFailure()
                   << "listener " << tag << " event " << i << ": expected "
                   << expected[i].second << " on " << expected[i].first
                   << ", got " << stream[i].action << " on " << stream[i].view
                   << " (stream: [" << describeTagged(stream) << "])";
        }
    }
    return ::testing::AssertionSuccess();
}

// CtsMouseUtil.verifyEnterMove (CtsMouseUtil.java:144-147).
::testing::AssertionResult verifyEnterMove(const DispatchLog& log, int tag,
                                           View* view, int moveCount) {
    return verifyEnterMove(log, tag, view, moveCount, false);
}

// CtsMouseUtil.verifyEnterMoveExit (CtsMouseUtil.java:150-156).
::testing::AssertionResult verifyEnterMoveExit(const DispatchLog& log, int tag,
                                               View* view, int moveCount) {
    return verifyEnterMove(log, tag, view, moveCount, true);
}

// Mockito verifyNoMoreInteractions on one listener.
::testing::AssertionResult verifyNoInteraction(const DispatchLog& log, int tag) {
    std::vector<DispatchLog::Entry> stream;
    for (const auto& e : log.entries) {
        if (e.tag == tag) stream.push_back(e);
    }
    if (!stream.empty()) {
        return ::testing::AssertionFailure()
               << "listener " << tag << ": expected no interactions, got: ["
               << describeTagged(stream) << "]";
    }
    return ::testing::AssertionSuccess();
}

// Mockito InOrder verification (PointerCaptureTest.java:323-340): walk the
// shared timeline matching the expected (listener, view, action, x, y)
// sequence IN ORDER — each expected entry consumes the next matching timeline
// entry, any non-matching delivery in between fails — and require the
// timeline fully consumed afterwards (inOrder.verifyNoMoreInteractions).
// An expected entry with x == INT_MIN matches on (view, action) only —
// AOSP's ActionMatcher vs PositionMatcher distinction
// (CtsMouseUtil.java:103-142).
::testing::AssertionResult verifyInOrder(
        const DispatchLog& log, const std::vector<DispatchLog::Entry>& expected) {
    size_t cursor = 0;
    for (const auto& want : expected) {
        bool matched = false;
        for (size_t i = cursor; i < log.entries.size(); i++) {
            const auto& got = log.entries[i];
            const bool positionOk = want.x == INT_MIN
                    || (got.x == want.x && got.y == want.y);
            if (got.tag == want.tag && got.view == want.view
                    && got.action == want.action && positionOk) {
                cursor = i + 1;
                matched = true;
                break;
            }
            // An unmatched delivery sits between two expected ones: the
            // ordering is violated, not merely incomplete.
            return ::testing::AssertionFailure()
                   << "delivery " << i << " [" << describeTagged({log.entries[i]})
                   << "] is not the next expected interaction (listener "
                   << want.tag << ", action " << want.action << " on "
                   << want.view << ")";
        }
        if (!matched) {
            return ::testing::AssertionFailure()
                   << "missing expected interaction (listener " << want.tag
                   << ", action " << want.action << " on " << want.view
                   << "); timeline: [" << describeTagged(log.entries) << "]";
        }
    }
    if (cursor != log.entries.size()) {
        std::vector<DispatchLog::Entry> rest(log.entries.begin() + cursor,
                                             log.entries.end());
        return ::testing::AssertionFailure()
               << "unexpected extra interactions: ["
               << describeTagged(rest) << "]";
    }
    return ::testing::AssertionSuccess();
}

// AOSP PointerCaptureGroup (LinearLayout recorder): flags for the four
// captured-pointer hooks + reset(). The public overrides also re-expose the
// base's protected dispatchCapturedPointerEvent (public in View.java:16716,
// protected in this port's view.h:910) so the test can drive it directly.
class PointerCaptureGroup : public LinearLayout {
public:
    using LinearLayout::LinearLayout;
    // ViewGroup::requestPointerCapture(bool) (viewgroup.h:515, the internal
    // ViewRootImpl-side entry) name-hides the public no-arg
    // View::requestPointerCapture()/releasePointerCapture() for every group
    // in this port — AOSP groups call the View faces directly. Re-expose
    // them here (MockView pattern).
    using View::requestPointerCapture;
    using View::releasePointerCapture;

    void dispatchPointerCaptureChanged(bool hasCapture) override {
        mCalledDispatchPointerCaptureChanged = true;
        LinearLayout::dispatchPointerCaptureChanged(hasCapture);
    }
    void onPointerCaptureChange(bool hasCapture) override {
        mCalledOnPointerCaptureChange = true;
        LinearLayout::onPointerCaptureChange(hasCapture);
    }
    bool dispatchCapturedPointerEvent(MotionEvent& event) override {
        mCalledDispatchCapturedPointerEvent = true;
        return LinearLayout::dispatchCapturedPointerEvent(event);
    }
    bool onCapturedPointerEvent(MotionEvent& event) override {
        mCalledOnCapturedPointerEvent = true;
        return LinearLayout::onCapturedPointerEvent(event);
    }
    // View::hasWindowFocus is protected in the port (public in AOSP's View);
    // re-exposed for the window-focus-loss cases (MockView pattern,
    // view_cts_tests.cc:249).
    bool windowFocus() const { return hasWindowFocus(); }

    void reset() {
        mCalledDispatchPointerCaptureChanged = false;
        mCalledOnCapturedPointerEvent = false;
        mCalledDispatchCapturedPointerEvent = false;
        mCalledOnPointerCaptureChange = false;
    }
    bool hasCalledDispatchPointerCaptureChanged() const {
        return mCalledDispatchPointerCaptureChanged;
    }
    bool hasCalledOnCapturedPointerEvent() const {
        return mCalledOnCapturedPointerEvent;
    }
    bool hasCalledDispatchCapturedPointerEvent() const {
        return mCalledDispatchCapturedPointerEvent;
    }
    bool hasCalledOnPointerCaptureChange() const {
        return mCalledOnPointerCaptureChange;
    }

private:
    bool mCalledDispatchPointerCaptureChanged = false;
    bool mCalledOnCapturedPointerEvent = false;
    bool mCalledDispatchCapturedPointerEvent = false;
    bool mCalledOnPointerCaptureChange = false;
};

// AOSP PointerCaptureView (plain-View recorder), same four flags.
class PointerCaptureView : public View {
public:
    using View::View;
    using View::requestPointerCapture;
    using View::releasePointerCapture;

    void dispatchPointerCaptureChanged(bool hasCapture) override {
        mCalledDispatchPointerCaptureChanged = true;
        View::dispatchPointerCaptureChanged(hasCapture);
    }
    void onPointerCaptureChange(bool hasCapture) override {
        mCalledOnPointerCaptureChange = true;
        View::onPointerCaptureChange(hasCapture);
    }
    bool dispatchCapturedPointerEvent(MotionEvent& event) override {
        mCalledDispatchCapturedPointerEvent = true;
        return View::dispatchCapturedPointerEvent(event);
    }
    bool onCapturedPointerEvent(MotionEvent& event) override {
        mCalledOnCapturedPointerEvent = true;
        return View::onCapturedPointerEvent(event);
    }
    // Protected in the port, public in AOSP — see PointerCaptureGroup.
    bool windowFocus() const { return hasWindowFocus(); }

    void reset() {
        mCalledDispatchPointerCaptureChanged = false;
        mCalledOnCapturedPointerEvent = false;
        mCalledDispatchCapturedPointerEvent = false;
        mCalledOnPointerCaptureChange = false;
    }
    bool hasCalledDispatchPointerCaptureChanged() const {
        return mCalledDispatchPointerCaptureChanged;
    }
    bool hasCalledOnCapturedPointerEvent() const {
        return mCalledOnCapturedPointerEvent;
    }
    bool hasCalledDispatchCapturedPointerEvent() const {
        return mCalledDispatchCapturedPointerEvent;
    }
    bool hasCalledOnPointerCaptureChange() const {
        return mCalledOnPointerCaptureChange;
    }

private:
    bool mCalledDispatchPointerCaptureChanged = false;
    bool mCalledOnCapturedPointerEvent = false;
    bool mCalledDispatchCapturedPointerEvent = false;
    bool mCalledOnPointerCaptureChange = false;
};

class PointerCaptureCts : public testing::Test {
protected:
    Context* mCtx = &App::getInstance();
    PointerCaptureGroup* mOuter = nullptr;   // R.id.outer
    PointerCaptureGroup* mInner = nullptr;   // R.id.inner
    PointerCaptureView* mTarget = nullptr;   // R.id.target
    PointerCaptureGroup* mTarget2 = nullptr; // R.id.target2

    void SetUp() override {
        // pointer_capture_layout.xml rebuilt in code:
        //   outer (LinearLayout horizontal, wrap x wrap, margin 12)
        //     > inner (LinearLayout, wrap x wrap, margin 12)
        //         > target (View, 12 x 12, margin 12)
        //     > target2 (LinearLayout, 12 x 12, margin 24)
        mOuter = new PointerCaptureGroup(mCtx);
        mOuter->setId(OUTER_ID);
        mOuter->setOrientation(LinearLayout::HORIZONTAL);
        auto* outerLp = new FrameLayout::LayoutParams(
                ViewGroup::LayoutParams::WRAP_CONTENT,
                ViewGroup::LayoutParams::WRAP_CONTENT);
        outerLp->setMargins(12, 12, 12, 12);
        GUIEnvironment::content()->addView(mOuter, outerLp);

        mInner = new PointerCaptureGroup(mCtx);
        mInner->setId(INNER_ID);
        mInner->setOrientation(LinearLayout::HORIZONTAL);
        auto* innerLp = new LinearLayout::LayoutParams(
                ViewGroup::LayoutParams::WRAP_CONTENT,
                ViewGroup::LayoutParams::WRAP_CONTENT);
        innerLp->setMargins(12, 12, 12, 12);
        mOuter->addView(mInner, innerLp);

        mTarget = new PointerCaptureView(mCtx);
        mTarget->setId(TARGET_ID);
        auto* targetLp = new LinearLayout::LayoutParams(12, 12);
        targetLp->setMargins(12, 12, 12, 12);
        mInner->addView(mTarget, targetLp);

        mTarget2 = new PointerCaptureGroup(mCtx);
        mTarget2->setId(TARGET2_ID);
        mTarget2->setOrientation(LinearLayout::HORIZONTAL);
        auto* target2Lp = new LinearLayout::LayoutParams(12, 12);
        target2Lp->setMargins(24, 24, 24, 24);
        mOuter->addView(mTarget2, target2Lp);

        // Fixture rule: pump before focus, then hand-driven measure+layout so
        // PFLAG_HAS_BOUNDS is set (the shared content pane does not re-traverse
        // children mid-case — adapterview_cts idiom).
        pumpFor(80);
        layoutSync();
    }

    void TearDown() override {
        // removeAllViews between cases does not free (viewgroup.cc:2271
        // "can't delete mChildren[i]"); reclaim the tree explicitly
        // (edittext_cts idiom).
        GUIEnvironment::content()->removeView(mOuter);  // no-op if detached
        delete mOuter;   // ~ViewGroup deletes inner/target/target2
        pumpFor(50);
    }

    // WidgetTestUtils.runOnMainAndLayoutSync equivalent for the wrap-content
    // tree: a 512x512 AT_MOST spec stands in for the pane.
    void layoutSync() {
        mOuter->measure(MeasureSpec::makeMeasureSpec(512, MeasureSpec::AT_MOST),
                MeasureSpec::makeMeasureSpec(512, MeasureSpec::AT_MOST));
        mOuter->layout(0, 0, mOuter->getMeasuredWidth(),
                mOuter->getMeasuredHeight());
    }

    // AOSP requestFocusSync (PointerCaptureTest.java:97-104).
    void requestFocusSync(View* view) {
        view->setFocusable(true);
        view->setFocusableInTouchMode(true);
        ASSERT_TRUE(view->requestFocus());
        pumpUntil([view] { return view->hasFocus(); }, 2000);
    }

    // AOSP requestCaptureSync (:106-118). The port's request is a //TODO
    // no-op stub (viewgroup.cc:3145) — capture never engages, which is the
    // gap evidence each parked case asserts right after this call.
    void requestCaptureSync() {
        mOuter->requestPointerCapture();
        pumpFor(50);
    }

    // AOSP releaseCaptureSync (:120-128).
    void releaseCaptureSync() {
        mOuter->releasePointerCapture();
        pumpFor(50);
    }

    // AOSP resetViews (:211-221): flags + captured-pointer listeners.
    void resetViews() {
        mOuter->reset();
        mInner->reset();
        mTarget->reset();
        mTarget2->reset();
        View::OnCapturedPointerListener none;
        mOuter->setOnCapturedPointerListener(none);
        mInner->setOnCapturedPointerListener(none);
        mTarget->setOnCapturedPointerListener(none);
        mTarget2->setOnCapturedPointerListener(none);
    }

    // AOSP assertPointerCapture (:203-209), minus the mActivity arm (no
    // Activity class in CDROID — the Window never learns of capture).
    void assertPointerCapture(bool enabled) {
        EXPECT_EQ(enabled, mOuter->hasPointerCapture());
        EXPECT_EQ(enabled, mInner->hasPointerCapture());
        EXPECT_EQ(enabled, mTarget->hasPointerCapture());
        EXPECT_EQ(enabled, mTarget2->hasPointerCapture());
    }

    MotionEvent* obtainRelativeMouseEvent(int action, float x, float y) {
        const long now = SystemClock::uptimeMillis();
        MotionEvent* event = MotionEvent::obtain(now, now, action, x, y, 0);
        event->setSource(InputDevice::SOURCE_MOUSE_RELATIVE);
        return event;
    }

    // AOSP injectRelativeMouseEvent (:155-157 via injectMotionEvent :145-153):
    // SOURCE_MOUSE_RELATIVE belongs to SOURCE_CLASS_TRACKBALL, injected
    // through the instrumentation; engaged pointer capture routes it to
    // mView.dispatchCapturedPointerEvent (ViewRootImpl.java:8333) — the port
    // stand-in dispatches on the tree root's captured-pointer entry.
    void injectRelativeMouseEvent(int action, int x, int y) {
        MotionEvent* event = obtainRelativeMouseEvent(action, (float)x, (float)y);
        mOuter->dispatchCapturedPointerEvent(*event);
        delete event;
    }

    // CtsMouseUtil.obtainMouseEvent (CtsMouseUtil.java:62-73): SOURCE_MOUSE
    // event at the anchor's top-left + offset, in the tree root's
    // coordinate space (AOSP injects in screen space at the window; the
    // harness dispatches on mOuter, so root-relative is the same point).
    MotionEvent* obtainMouseEvent(int action, View* anchor, int offsetX,
                                  int offsetY) {
        int anchorPos[2] = {0, 0};
        int rootPos[2] = {0, 0};
        anchor->getLocationOnScreen(anchorPos);
        mOuter->getLocationOnScreen(rootPos);
        const long now = SystemClock::uptimeMillis();
        MotionEvent* event = MotionEvent::obtain(now, now, action,
                (float)(anchorPos[0] - rootPos[0] + offsetX),
                (float)(anchorPos[1] - rootPos[1] + offsetY), 0);
        event->setSource(InputDevice::SOURCE_MOUSE);
        return event;
    }

    // AOSP injectMotionEvent for the hover legs (sendPointerSync face):
    // dispatched on the tree root's generic-motion entry.
    void injectMouseEvent(int action, View* anchor, int offsetX, int offsetY) {
        MotionEvent* event = obtainMouseEvent(action, anchor, offsetX, offsetY);
        mOuter->dispatchGenericMotionEvent(*event);
        delete event;
    }

    // AOSP verifyHoverDispatch (:173-201): fresh hover listeners on all four
    // views, an optional ENTER on inner, MOVEs over inner/target/target2,
    // listeners cleared, then the per-listener stream verification.
    // Cross-check of the expected streams (the ViewGroup hover walk
    // synthesizes ENTER/EXIT and delivers the exiting MOVE first —
    // ViewGroup.java:2206-2264):
    //   sendEnter=true : inner  ENTER + 2 MOVE + EXIT
    //                    target ENTER + 2 MOVE + EXIT
    //                    target2 ENTER + 1 MOVE (left hovered!)
    //   sendEnter=false: same streams — the first MOVE synthesizes inner's
    //                    ENTER from the move (ViewGroup.java:2298-2310).
    void verifyHoverDispatch(bool sendEnter) {
        DispatchLog log;
        DispatchRecorder recOuter{TAG_LISTENER_OUTER, &log};
        DispatchRecorder recInner{TAG_LISTENER_INNER, &log};
        DispatchRecorder recTarget{TAG_LISTENER_TARGET, &log};
        DispatchRecorder recTarget2{TAG_LISTENER_TARGET2, &log};
        mOuter->setOnHoverListener(recOuter.hoverListener());
        mInner->setOnHoverListener(recInner.hoverListener());
        mTarget->setOnHoverListener(recTarget.hoverListener());
        mTarget2->setOnHoverListener(recTarget2.hoverListener());

        // Use a 1 pixel offset for input injection to work around rounding
        // issues when using non-integer scale factors (AOSP :179-186).
        if (sendEnter) {
            injectMouseEvent(MotionEvent::ACTION_HOVER_ENTER, mInner, 1, 1);
        }
        injectMouseEvent(MotionEvent::ACTION_HOVER_MOVE, mInner, 1, 1);
        injectMouseEvent(MotionEvent::ACTION_HOVER_MOVE, mTarget, 1, 1);
        injectMouseEvent(MotionEvent::ACTION_HOVER_MOVE, mTarget2, 1, 1);

        clearHoverListener(mOuter);
        clearHoverListener(mInner);
        clearHoverListener(mTarget);
        clearHoverListener(mTarget2);

        EXPECT_TRUE(verifyEnterMoveExit(log, TAG_LISTENER_INNER, mInner, 2));
        EXPECT_TRUE(verifyEnterMoveExit(log, TAG_LISTENER_TARGET, mTarget, 2));
        EXPECT_TRUE(verifyEnterMove(log, TAG_LISTENER_TARGET2, mTarget2, 1));

        EXPECT_TRUE(verifyNoInteraction(log, TAG_LISTENER_OUTER));
        EXPECT_TRUE(verifyNoInteraction(log, TAG_LISTENER_INNER));
        EXPECT_TRUE(verifyNoInteraction(log, TAG_LISTENER_TARGET));
        EXPECT_TRUE(verifyNoInteraction(log, TAG_LISTENER_TARGET2));
    }
};

// CTS testPointerCaptureChangeDispatch, manual-dispatch half (AOSP :373-385).
// This half holds in the port: ViewGroup::dispatchPointerCaptureChanged
// (viewgroup.cc:4091) notifies the recipient and recurses into its children
// only — no upward propagation, no sibling reach.
TEST_F(PointerCaptureCts, PointerCaptureChangeDispatch_ManualDispatch) {
    resetViews();

    // Manual dispatch should only reach the recipient and its descendants.
    mInner->dispatchPointerCaptureChanged(true);
    EXPECT_FALSE(mOuter->hasCalledDispatchPointerCaptureChanged());
    EXPECT_FALSE(mOuter->hasCalledOnPointerCaptureChange());
    EXPECT_TRUE(mInner->hasCalledDispatchPointerCaptureChanged());
    EXPECT_TRUE(mInner->hasCalledOnPointerCaptureChange());
    EXPECT_TRUE(mTarget->hasCalledDispatchPointerCaptureChanged());
    EXPECT_TRUE(mTarget->hasCalledOnPointerCaptureChange());
    EXPECT_FALSE(mTarget2->hasCalledDispatchPointerCaptureChanged());
    EXPECT_FALSE(mTarget2->hasCalledOnPointerCaptureChange());
}

// CTS testPointerCaptureChangeDispatch, request/release-driven half (AOSP
// :347-372). DISABLED: framework gap — the port's capture plumbing is a
// passive stub. View::requestPointerCapture (view.cc:4169) forwards to
// ViewGroup::requestPointerCapture(bool) which is a //TODO no-op
// (viewgroup.cc:3145): mPointerCapture never flips, handlePointerCapture
// Changed (viewgroup.cc:3149) is never invoked from anywhere, so the tree
// never receives a framework-dispatched dispatchPointerCaptureChanged.
// Assertions kept at AOSP polarity (they fail against the stub: capture
// never engages, no view is ever notified — the opposite of the contract).
TEST_F(PointerCaptureCts, DISABLED_PointerCaptureChangeDispatch_RequestReleaseDriven) {
    resetViews();

    // AOSP requestCaptureSync(): requestPointerCapture until
    // view.hasPointerCapture() && activity.hasPointerCapture().
    requestCaptureSync();
    // AOSP :351-358 — normal dispatch reaches every view in the hierarchy.
    EXPECT_TRUE(mOuter->hasPointerCapture());
    EXPECT_TRUE(mOuter->hasCalledDispatchPointerCaptureChanged());
    EXPECT_TRUE(mOuter->hasCalledOnPointerCaptureChange());
    EXPECT_TRUE(mInner->hasCalledDispatchPointerCaptureChanged());
    EXPECT_TRUE(mInner->hasCalledOnPointerCaptureChange());
    EXPECT_TRUE(mTarget->hasCalledDispatchPointerCaptureChanged());
    EXPECT_TRUE(mTarget->hasCalledOnPointerCaptureChange());
    EXPECT_TRUE(mTarget2->hasCalledDispatchPointerCaptureChanged());
    EXPECT_TRUE(mTarget2->hasCalledOnPointerCaptureChange());

    resetViews();

    releaseCaptureSync();
    // AOSP :364-371 — the release dispatch reaches every view too.
    EXPECT_FALSE(mOuter->hasPointerCapture());
    EXPECT_TRUE(mOuter->hasCalledDispatchPointerCaptureChanged());
    EXPECT_TRUE(mOuter->hasCalledOnPointerCaptureChange());
    EXPECT_TRUE(mInner->hasCalledDispatchPointerCaptureChanged());
    EXPECT_TRUE(mInner->hasCalledOnPointerCaptureChange());
    EXPECT_TRUE(mTarget->hasCalledDispatchPointerCaptureChanged());
    EXPECT_TRUE(mTarget->hasCalledOnPointerCaptureChange());
    EXPECT_TRUE(mTarget2->hasCalledDispatchPointerCaptureChanged());
    EXPECT_TRUE(mTarget2->hasCalledOnPointerCaptureChange());
}

// CTS testOnCapturedPointerEvent, no-capture legs (AOSP :388-399 + :412-423).
// Both hold in the port: View::dispatchCapturedPointerEvent (view.cc:8803)
// bails at !hasPointerCapture() exactly like View.java:16716, and
// ViewGroup::dispatchCapturedPointerEvent (viewgroup.cc:4076) only descends
// through mFocused when the group itself is not focused — so with capture
// impossible (stub), dispatch runs, the handler never fires, descendants are
// never reached.
TEST_F(PointerCaptureCts, OnCapturedPointerEvent_NoCaptureLegs) {
    MotionEvent* event = MotionEvent::obtain(0, 0, MotionEvent::ACTION_MOVE, 1, 1, 0);

    // No focus, no capture. Dispatch does reach descendants, no handlers
    // called (AOSP :391-399).
    mOuter->dispatchCapturedPointerEvent(*event);
    EXPECT_TRUE(mOuter->hasCalledDispatchCapturedPointerEvent());
    EXPECT_FALSE(mOuter->hasCalledOnCapturedPointerEvent());
    EXPECT_FALSE(mInner->hasCalledDispatchCapturedPointerEvent());
    EXPECT_FALSE(mInner->hasCalledOnCapturedPointerEvent());
    EXPECT_FALSE(mTarget->hasCalledDispatchCapturedPointerEvent());
    EXPECT_FALSE(mTarget->hasCalledOnCapturedPointerEvent());
    resetViews();

    // AOSP runs releaseCaptureSync() here; with the stub no capture exists to
    // release, so the leg is the same "focus but no capture" scenario.
    requestFocusSync(mOuter);
    resetViews();

    // Same with focus but no capture (AOSP :412-423).
    mOuter->dispatchCapturedPointerEvent(*event);
    EXPECT_TRUE(mOuter->hasCalledDispatchCapturedPointerEvent());
    EXPECT_FALSE(mOuter->hasCalledOnCapturedPointerEvent());
    EXPECT_FALSE(mInner->hasCalledDispatchCapturedPointerEvent());
    EXPECT_FALSE(mInner->hasCalledOnCapturedPointerEvent());
    EXPECT_FALSE(mTarget->hasCalledDispatchCapturedPointerEvent());
    EXPECT_FALSE(mTarget->hasCalledOnCapturedPointerEvent());
    resetViews();

    delete event;
}

// CTS testOnCapturedPointerEvent, capture legs (AOSP :401-478). DISABLED:
// framework gap — every remaining leg of the AOSP method needs the window to
// actually hold pointer capture (requestCaptureSync), which
// ViewGroup::requestPointerCapture's //TODO stub (viewgroup.cc:3145) can
// never establish: hasPointerCapture() stays false, so
// View::dispatchCapturedPointerEvent returns early and no handler/listener
// arm can fire. The first assertion is the gap evidence; the rest is the
// AOSP-faithful sequence (fails if ever enabled against the stub).
TEST_F(PointerCaptureCts, DISABLED_OnCapturedPointerEvent_WithCapture) {
    MotionEvent* event = MotionEvent::obtain(0, 0, MotionEvent::ACTION_MOVE, 1, 1, 0);

    // Gap evidence: request is a no-op, capture never engages.
    requestCaptureSync();
    EXPECT_TRUE(mOuter->hasPointerCapture());

    // Same with capture but no focus (AOSP :401-410): handler must not fire,
    // and neither the intermediate parent nor the leaf descendant is reached.
    mOuter->dispatchCapturedPointerEvent(*event);
    EXPECT_TRUE(mOuter->hasCalledDispatchCapturedPointerEvent());
    EXPECT_FALSE(mOuter->hasCalledOnCapturedPointerEvent());
    EXPECT_FALSE(mInner->hasCalledDispatchCapturedPointerEvent());
    EXPECT_FALSE(mInner->hasCalledOnCapturedPointerEvent());
    EXPECT_FALSE(mTarget->hasCalledDispatchCapturedPointerEvent());
    EXPECT_FALSE(mTarget->hasCalledOnCapturedPointerEvent());
    resetViews();

    requestFocusSync(mOuter);

    // Have both focus and capture: dispatch AND handler called on the focused
    // view, nothing for descendants (AOSP :425-436).
    mOuter->dispatchCapturedPointerEvent(*event);
    EXPECT_TRUE(mOuter->hasCalledDispatchCapturedPointerEvent());
    EXPECT_TRUE(mOuter->hasCalledOnCapturedPointerEvent());
    EXPECT_FALSE(mInner->hasCalledDispatchCapturedPointerEvent());
    EXPECT_FALSE(mInner->hasCalledOnCapturedPointerEvent());
    EXPECT_FALSE(mTarget->hasCalledDispatchCapturedPointerEvent());
    EXPECT_FALSE(mTarget->hasCalledOnCapturedPointerEvent());
    resetViews();

    // Listener returning false does not block the callback (AOSP :438-443).
    View::OnCapturedPointerListener passThrough = [](View&, MotionEvent&) {
        return false;
    };
    mOuter->setOnCapturedPointerListener(passThrough);
    mOuter->dispatchCapturedPointerEvent(*event);
    EXPECT_TRUE(mOuter->hasCalledDispatchCapturedPointerEvent());
    EXPECT_TRUE(mOuter->hasCalledOnCapturedPointerEvent());
    resetViews();

    // Listener returning true blocks the callback (AOSP :445-450).
    View::OnCapturedPointerListener consumer = [](View&, MotionEvent&) {
        return true;
    };
    mOuter->setOnCapturedPointerListener(consumer);
    mOuter->dispatchCapturedPointerEvent(*event);
    EXPECT_TRUE(mOuter->hasCalledDispatchCapturedPointerEvent());
    EXPECT_FALSE(mOuter->hasCalledOnCapturedPointerEvent());
    resetViews();

    requestFocusSync(mTarget);

    // Dispatch reaches the focused view and all intermediate parents but not
    // siblings; handler only on the focused view (AOSP :452-465).
    mOuter->dispatchCapturedPointerEvent(*event);
    EXPECT_TRUE(mOuter->hasCalledDispatchCapturedPointerEvent());
    EXPECT_FALSE(mOuter->hasCalledOnCapturedPointerEvent());
    EXPECT_TRUE(mInner->hasCalledDispatchCapturedPointerEvent());
    EXPECT_FALSE(mInner->hasCalledOnCapturedPointerEvent());
    EXPECT_TRUE(mTarget->hasCalledDispatchCapturedPointerEvent());
    EXPECT_TRUE(mTarget->hasCalledOnCapturedPointerEvent());
    EXPECT_FALSE(mTarget2->hasCalledDispatchCapturedPointerEvent());
    EXPECT_FALSE(mTarget2->hasCalledOnCapturedPointerEvent());
    resetViews();

    // Unfocused parent with a listener does not interfere with dispatch
    // (AOSP :467-478).
    mInner->setOnCapturedPointerListener(consumer);
    mOuter->dispatchCapturedPointerEvent(*event);
    EXPECT_TRUE(mOuter->hasCalledDispatchCapturedPointerEvent());
    EXPECT_FALSE(mOuter->hasCalledOnCapturedPointerEvent());
    EXPECT_TRUE(mInner->hasCalledDispatchCapturedPointerEvent());
    EXPECT_FALSE(mInner->hasCalledOnCapturedPointerEvent());
    EXPECT_TRUE(mTarget->hasCalledDispatchCapturedPointerEvent());
    EXPECT_TRUE(mTarget->hasCalledOnCapturedPointerEvent());
    EXPECT_FALSE(mTarget2->hasCalledDispatchCapturedPointerEvent());
    EXPECT_FALSE(mTarget2->hasCalledOnCapturedPointerEvent());
    resetViews();

    delete event;
}

// CTS testRequestAndReleaseWorkOnAnyView (AOSP :238-250). DISABLED: framework
// gap — ViewGroup::requestPointerCapture(bool) is a //TODO stub
// (viewgroup.cc:3145) and releasePointerCapture forwards to the same no-op
// (view.cc:4176): request/release can never move hasPointerCapture() off
// false, on ANY view. (The mActivity.hasPointerCapture() arm of AOSP's
// assertPointerCapture additionally has no CDROID counterpart — no Activity
// class receives an onPointerCaptureChanged callback.)
TEST_F(PointerCaptureCts, DISABLED_RequestAndReleaseWorkOnAnyView) {
    requestCaptureSync();
    assertPointerCapture(true);   // AOSP :239-240

    releaseCaptureSync();
    assertPointerCapture(false);  // AOSP :242-243

    // AOSP requestCaptureSync(mInner) — capture can be requested from any
    // view in the window.
    mInner->requestPointerCapture();
    pumpFor(50);
    assertPointerCapture(true);   // AOSP :245-246

    // AOSP releaseCaptureSync(mTarget) — and released from any other one.
    mTarget->releasePointerCapture();
    pumpFor(50);
    assertPointerCapture(false);  // AOSP :248-249
}

// CTS testWindowFocusChangeEndsCapture (AOSP :252-272). DISABLED: framework
// gap (re-derived — the context-menu APIs themselves DO exist on the port's
// Window: registerForContextMenu/openContextMenu, cdwindow.h:536/538,
// cdwindowmenus.cc:164/174, presented as a dialog via
// ContextMenuBuilder::showDialog):
//   1. The capture half can never engage (ViewGroup::requestPointerCapture
//      //TODO stub, viewgroup.cc:3145).
//   2. Window focus loss does not release capture: AOSP ViewRootImpl's
//      focus-lost branch calls handlePointerCaptureChanged(false)
//      (ViewRootImpl.java:4799-4801); the port's Window::dispatchWindowFocus
//      Changed (cdwindow.cc:962) has no capture-release arm, and nothing in
//      the tree ever calls ViewGroup::handlePointerCaptureChanged
//      (viewgroup.cc:3149).
TEST_F(PointerCaptureCts, DISABLED_WindowFocusChangeEndsCapture) {
    requestCaptureSync();
    assertPointerCapture(true);   // AOSP :255-256

    // AOSP :258-262: show a context menu on a widget — its window takes
    // focus, the test window loses it.
    GUIEnvironment::stage()->registerForContextMenu(mTarget);
    GUIEnvironment::stage()->openContextMenu(mTarget);
    pumpUntil([this] { return !mOuter->windowFocus(); }, 2000);
    ASSERT_FALSE(mOuter->windowFocus());

    // AOSP :264-266: window focus loss ends capture (view + activity; the
    // activity arm has no CDROID counterpart).
    pumpUntil([this] { return !mTarget->hasPointerCapture(); }, 2000);
    EXPECT_FALSE(mTarget->hasPointerCapture());

    // AOSP :268: sendCharacterSync(KEYCODE_BACK) — a DOWN+UP pair through
    // the window's key entry; the menu dismisses and window focus returns.
    KeyEvent* backDown = KeyEvent::obtain(0, 0, KeyEvent::ACTION_DOWN,
            KeyEvent::KEYCODE_BACK, 0, 0, 0, 0, 0, InputDevice::SOURCE_KEYBOARD);
    GUIEnvironment::stage()->dispatchKeyEvent(*backDown);
    delete backDown;
    KeyEvent* backUp = KeyEvent::obtain(0, 10, KeyEvent::ACTION_UP,
            KeyEvent::KEYCODE_BACK, 0, 0, 0, 0, 0, InputDevice::SOURCE_KEYBOARD);
    GUIEnvironment::stage()->dispatchKeyEvent(*backUp);
    delete backUp;
    pumpUntil([this] { return mOuter->windowFocus(); }, 2000);
    ASSERT_TRUE(mOuter->windowFocus());

    // AOSP :270-271: capture stays off after the focus round trip.
    EXPECT_FALSE(mTarget->hasPointerCapture());
}

// CTS testActivityFocusChangeEndsCapture (AOSP :274-285). DISABLED: framework
// gap — beyond the requestPointerCapture stub (viewgroup.cc:3145), the
// focus-loss -> capture-release link is not plumbed (AOSP ViewRootImpl does
// it at ViewRootImpl.java:4799-4801; the port's Window::dispatchWindowFocus
// Changed, cdwindow.cc:962, has no capture arm and
// ViewGroup::handlePointerCaptureChanged, viewgroup.cc:3149, has no caller).
// The harness CAN provide the second window: a fresh Window registers with
// the WindowManager (the stage's own construction path), and the focus
// arbitration itself exists (windowmanager.cc:282 dispatches
// dispatchWindowFocusChanged(false) to the deactivated window).
TEST_F(PointerCaptureCts, DISABLED_ActivityFocusChangeEndsCapture) {
    requestCaptureSync();
    assertPointerCapture(true);   // AOSP :275-277

    // AOSP :279-281: launch another activity; its window takes focus, the
    // test window loses it. Stand-in: a second Window on the WindowManager
    // (GUIEnvironment::buildStage's own construction).
    Window* second = new Window(0, 0, -1, -1);
    pumpUntil([this] { return !mOuter->windowFocus(); }, 2000);
    ASSERT_FALSE(mOuter->windowFocus());
    assertPointerCapture(false);  // AOSP :282

    // AOSP :284: activity.finish() — close() posts the window's teardown.
    second->close();
    pumpFor(50);
}

// CTS testEventDispatch (AOSP :287-344). DISABLED: framework gap (two
// layers):
//   1. Every captured-pointer assertion needs the window to hold pointer
//      capture (requestCaptureSync) — impossible with the
//      ViewGroup::requestPointerCapture //TODO stub (viewgroup.cc:3145).
//      The capture-engage step is also what synthesizes the leading
//      HOVER_EXIT to the still-hovered mTarget2 (AOSP orders it first in
//      the InOrder verification, :326-328); the port synthesizes nothing.
//   2. The injection legs use sendPointerSync/sendTrackballEventSync with
//      SOURCE_MOUSE_RELATIVE events (AOSP :145-165); the harness has no
//      instrumentation input path, so the events are dispatched on the
//      tree root's captured-pointer entry (the ViewRootImpl.java:8333
//      route). The hover legs additionally depend on the root-level
//      ViewGroup hover walk, which carries a live UAF defect (see
//      hover_cts_tests.cc's parked ledger) — un-parking this case needs
//      BOTH that defect closed and the capture stub made real.
TEST_F(PointerCaptureCts, DISABLED_EventDispatch) {
    // AOSP :289: hover leg 1 (sendEnter=true) — leaves mTarget2 hovered.
    verifyHoverDispatch(true);

    // AOSP :291-294: installCapturedPointerListener x3 + installHoverListener
    // (mTarget2), all writing into the one shared in-order timeline.
    DispatchLog log;
    DispatchRecorder recInner{TAG_LISTENER_INNER, &log};
    DispatchRecorder recTarget{TAG_LISTENER_TARGET, &log};
    DispatchRecorder recTarget2{TAG_LISTENER_TARGET2, &log};
    DispatchRecorder recHoverTarget2{TAG_HOVER_LISTENER_TARGET2, &log};
    mInner->setOnCapturedPointerListener(recInner.capturedListener());
    mTarget->setOnCapturedPointerListener(recTarget.capturedListener());
    mTarget2->setOnCapturedPointerListener(recTarget2.capturedListener());
    mTarget2->setOnHoverListener(recHoverTarget2.hoverListener());

    // AOSP :296: requestCaptureSync(). Gap evidence: capture never engages.
    requestCaptureSync();
    ASSERT_TRUE(mOuter->hasPointerCapture());

    // AOSP :298-303: focus inner; five relative-mouse events, all delivered
    // in order to inner's listener.
    requestFocusSync(mInner);
    injectRelativeMouseEvent(MotionEvent::ACTION_MOVE, 1, 2);
    injectRelativeMouseEvent(MotionEvent::ACTION_DOWN, 1, 2);
    injectRelativeMouseEvent(MotionEvent::ACTION_MOVE, 3, 4);
    injectRelativeMouseEvent(MotionEvent::ACTION_UP, 3, 4);
    injectRelativeMouseEvent(MotionEvent::ACTION_MOVE, 1, 2);

    // AOSP :305-306: focus target; one event.
    requestFocusSync(mTarget);
    injectRelativeMouseEvent(MotionEvent::ACTION_MOVE, 5, 6);

    // AOSP :308-309: focus target2; one event.
    requestFocusSync(mTarget2);
    injectRelativeMouseEvent(MotionEvent::ACTION_MOVE, 7, 8);

    // AOSP :311-312: back to inner; one event.
    requestFocusSync(mInner);
    injectRelativeMouseEvent(MotionEvent::ACTION_MOVE, 9, 10);

    // AOSP :314: releaseCaptureSync().
    releaseCaptureSync();

    // AOSP :316: an event after release is ignored (delivers to nobody).
    injectRelativeMouseEvent(MotionEvent::ACTION_MOVE, 11, 12);

    // AOSP :318-321: clearCapturedPointerListener x3 + clearHoverListener —
    // no listener may stay registered past the case.
    clearCapturedPointerListener(mInner);
    clearCapturedPointerListener(mTarget);
    clearCapturedPointerListener(mTarget2);
    clearHoverListener(mTarget2);

    // AOSP :323-340: the in-order verification across the four listeners.
    std::vector<DispatchLog::Entry> expected;
    // AOSP :326-328: mTarget2 is left hovered by verifyHoverDispatch(true);
    // engaging capture synthesizes its HOVER_EXIT (ActionMatcher: action
    // only — x == INT_MIN).
    expected.push_back({TAG_HOVER_LISTENER_TARGET2, mTarget2,
            MotionEvent::ACTION_HOVER_EXIT, INT_MIN, INT_MIN});
    // AOSP :330-334: the five inner deliveries (PositionMatcher each).
    expected.push_back({TAG_LISTENER_INNER, mInner, MotionEvent::ACTION_MOVE, 1, 2});
    expected.push_back({TAG_LISTENER_INNER, mInner, MotionEvent::ACTION_DOWN, 1, 2});
    expected.push_back({TAG_LISTENER_INNER, mInner, MotionEvent::ACTION_MOVE, 3, 4});
    expected.push_back({TAG_LISTENER_INNER, mInner, MotionEvent::ACTION_UP, 3, 4});
    expected.push_back({TAG_LISTENER_INNER, mInner, MotionEvent::ACTION_MOVE, 1, 2});
    // AOSP :336-338: target, target2, inner again.
    expected.push_back({TAG_LISTENER_TARGET, mTarget, MotionEvent::ACTION_MOVE, 5, 6});
    expected.push_back({TAG_LISTENER_TARGET2, mTarget2, MotionEvent::ACTION_MOVE, 7, 8});
    expected.push_back({TAG_LISTENER_INNER, mInner, MotionEvent::ACTION_MOVE, 9, 10});
    // AOSP :340: inOrder.verifyNoMoreInteractions() — nothing else (the
    // post-release MOVE(11,12) above all must have delivered to nobody).
    EXPECT_TRUE(verifyInOrder(log, expected));

    // AOSP :343: hover leg 2 (sendEnter=false) — regular dispatch again.
    verifyHoverDispatch(false);
}

} // namespace
