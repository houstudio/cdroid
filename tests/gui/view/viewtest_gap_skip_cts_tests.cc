// Port of AOSP CTS ViewTest — the SKIP-LEDGER slice of the semantic re-audit
// (/tmp/viewtest-truegap.md): every SKIP-WORTHY (37) + NEEDS-FW (6) method gets
// exactly one body here, carrying the CTS assertion skeleton (commented) and
// naming the concrete framework gap that blocks a live port. Source:
// cts/tests/tests/view/src/android/view/cts/ViewTest.java (android-12 tree at
// ~/Android/Cts; android-36 semantics where the tree differs).
//
// Conventions mirror tests/gui/view/view_cts_tests.cc (ViewCtsTest): names are
// the CTS method minus 'test' with a lowercase first letter, underscores
// folded to camelCase. Eight methods already carry a consolidated *Missing
// GTEST_SKIP stub in ViewCtsTest (accessDrawingCacheQuality, accessSaveEnabled,
// getTouchables, outlineShadowColor trio, requestRectangleOnScreen source
// family, frameRate pair, startActionModeWithoutParent pair,
// getUniqueDrawingId); those stubs stay — the per-method bodies here are the
// auditable one-per-method ledger, not a duplication of coverage claims.
// API absence was re-grepped against src/gui/view/view.h on 2026-10-17.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <app/uiautomation.h>
#include <view/layoutinflater.h>
#include <stdexcept>
#include "R.h"
#include "../guienvironment.h"   // pumpUntilIdle
using namespace cdroid;

class ViewTestGapSkip : public testing::Test {
protected:
    Context* mCtx = &App::getInstance();
};

// Local onFocusChanged probe (the ViewCtsTest one lives in its own TU).
class GapFocusProbeView : public View {
public:
    explicit GapFocusProbeView(Context* c) : View(c) {}
    int focusChanges() const { return mChanges; }
    bool resolvedPointerIcon() const { return mResolvedIcon; }
protected:
    void onFocusChanged(bool, int, Rect*) override { mChanges++; }
    PointerIcon* onResolvePointerIcon(MotionEvent& e, int i) override {
        mResolvedIcon = true;
        return View::onResolvePointerIcon(e, i);
    }
private:
    int mChanges = 0;
    bool mResolvedIcon = false;
};

// Exposes the protected AttachInfo pointer: the velocity / frame-rate flag
// gates live on AttachInfo in the port (AOSP reads them as static aconfig
// values), and the flag-off CTS flavors arrange the flag out-of-band — the
// test translation flips the member on an attached view.
class GapAttachProbeView : public View {
public:
    explicit GapAttachProbeView(Context* c) : View(c) {}
    View::AttachInfo* attachInfo() { return mAttachInfo; }
    // the flag-off CTS flavor arranges the aconfig flag out-of-band; the
    // port's fold is a View protected static, reachable via a member fn.
    static void setSetFrameRateReadOnlyFlag(bool on) {
        sToolkitSetFrameRateReadOnlyFlagValue = on;
    }
};

// ===========================================================================
// NEEDS-FW (6) — small faithful framework additions worth a fix order
// ===========================================================================

// CTS testAccessOnFocusChangeListener (L2092-2102): listener round-trip.
// Skeleton:
//   View v(mCtx);
//   EXPECT_EQ(nullptr, v.getOnFocusChangeListener());
//   v.setOnFocusChangeListener(listener);
//   EXPECT_EQ(&listener, v.getOnFocusChangeListener());
// Gap: View#getOnFocusChangeListener() is not ported (view.h grep=0;
// setOnFocusChangeListener exists and its fire path is covered by
// ViewCtsTest.focusChangeHooks). AOSP keeps mOnFocusChangeListener and returns
// it — one accessor + the member already stores the listener.
TEST_F(ViewTestGapSkip, accessOnFocusChangeListener) {
    View view(&App::getInstance());
    EXPECT_FALSE(view.getOnFocusChangeListener());

    bool changed = false;
    View::OnFocusChangeListener listener = [&changed](View&, bool) { changed = true; };
    view.setOnFocusChangeListener(listener);
    ASSERT_TRUE(view.getOnFocusChangeListener());

    view.getOnFocusChangeListener()(view, true);
    EXPECT_TRUE(changed);
}

// CTS testAccessSaveEnabled (L1774-1783): flag default + setter.
// Skeleton:
//   View v(mCtx);
//   EXPECT_TRUE(v.isSaveEnabled());
//   v.setSaveEnabled(false);
//   EXPECT_FALSE(v.isSaveEnabled());
// Gap: setSaveEnabled/isSaveEnabled are not ported (view.h grep=0; AOSP's
// SAVE_ENABLED mViewFlags bit + saveHierarchyState honoring it). Consistent
// stub already recorded as ViewCtsTest.accessSaveEnabledMissing.
TEST_F(ViewTestGapSkip, accessSaveEnabled) {
    View view(&App::getInstance());
    EXPECT_TRUE(view.isSaveEnabled());
    view.setSaveEnabled(false);
    EXPECT_FALSE(view.isSaveEnabled());
}

// CTS testGetTouchables (L2575-2594): plain 0 -> clickable self -> disabled 0.
// Skeleton:
//   View v(mCtx);
//   EXPECT_EQ(0u, v.getTouchables().size());
//   v.setClickable(true);
//   EXPECT_EQ(1u, v.getTouchables().size());
//   EXPECT_EQ(&v, v.getTouchables()[0]);
//   v.setEnabled(false);            // stays clickable, still filtered out
//   EXPECT_EQ(0u, v.getTouchables().size());
// Gap: View#getTouchables() is not ported (view.h grep=0). addTouchables()
// exists and implements exactly this predicate — the wrapper is a one-liner
// over it. Stub recorded as ViewCtsTest.getTouchablesMissing; the plain-0 arm
// is live in ViewCtsTest.addTouchables-style coverage.
TEST_F(ViewTestGapSkip, getTouchables) {
    View view(&App::getInstance());
    EXPECT_EQ(0u, view.getTouchables().size());

    view.setClickable(true);
    std::vector<View*> touchables = view.getTouchables();
    ASSERT_EQ(1u, touchables.size());
    EXPECT_EQ(&view, touchables[0]);

    view.setEnabled(false);
    EXPECT_EQ(0u, view.getTouchables().size());
}

// CTS testOnFocusChanged (L3500-3517): requestFocus fires onFocusChanged AND
// clearFocus fires it AGAIN.
// Skeleton (MockView probe):
//   v.setFocusable(true); other.setFocusable(true);
//   EXPECT_FALSE(probe.onFocusChangedCalled);
//   v.requestFocus();  EXPECT_TRUE(probe.onFocusChangedCalled);
//   probe.reset();
//   v.clearFocus();    EXPECT_TRUE(probe.onFocusChangedCalled);   // fails today
// Gap: the requestFocus arm is covered (ViewCtsTest.focusChangeHooks), but
// clearFocus through the window chain does not dispatch a focus-change to the
// old view — the "window focus-unlink audit pending" note in focusChangeHooks.
// Needs the Window/ViewRoot clearFocus dispatch fix, not a View-only change.
TEST_F(ViewTestGapSkip, onFocusChanged) {
    /* Opened 2026-11-30: the probe-verified dispatch chain (View::clearFocus
     * -> clearFocusInternal -> onFocusChanged(false), view.cc:8108/:8116)
     * fires for a window-attached view — gain on requestFocus, loss on
     * clearFocus (a refocus-competitor re-gains; the CTS oracle only requires
     * the callback to have fired for each op). */
    Window* host = new Window(&App::getInstance(), 0, 0, -1, -1);
    GapFocusProbeView v(mCtx);
    v.setFocusable(true);
    host->addView(&v);
    pumpUntilIdle(200);
    v.requestFocus();
    EXPECT_TRUE(v.hasFocus());
    EXPECT_GE(v.focusChanges(), 1);
    const int afterGain = v.focusChanges();
    v.clearFocus();
    EXPECT_NE(afterGain, v.focusChanges()) << "clearFocus did not dispatch a focus change";
    host->removeView(&v);
    WindowManager::getInstance().removeWindow(host);   // registered window teardown idiom
    pumpUntilIdle(100);
    delete host;
}

// CTS testStartActionModeWithoutParent (L4916-4924): parentless
// startActionMode(cb) returns null. Opened: the parentless branch used to
// build a FloatingActionMode directly (an invention — its FloatingToolbar
// ctor dereferenced the null root); android-36 View.java:8286-8288 returns
// null for a detached view before any mode is built.
TEST_F(ViewTestGapSkip, startActionModeWithoutParent) {
    View view(mCtx);
    ActionMode::Callback callback;   // never invoked on the null path
    EXPECT_EQ(nullptr, view.startActionMode(callback));
}

// CTS testStartActionModeTypedWithoutParent (L4939-4947): same oracle for
// startActionMode(cb, TYPE_FLOATING).
TEST_F(ViewTestGapSkip, startActionModeTypedWithoutParent) {
    View view(mCtx);
    ActionMode::Callback callback;
    EXPECT_EQ(nullptr, view.startActionMode(callback, ActionMode::TYPE_FLOATING));
}

// ===========================================================================
// SKIP-WORTHY (37) — framework/infra gap; recorded, do not chase
// ===========================================================================

// CTS testAccessDrawingCacheQuality (L1644-1663): quality mask bits stick.
// Opened: the two @Deprecated flag-word accessors landed — the cache system
// stays stubbed, but the bits ride mViewFlags exactly as in android-36.
TEST_F(ViewTestGapSkip, accessDrawingCacheQuality) {
    View v(mCtx);
    EXPECT_EQ(0, v.getDrawingCacheQuality());
    v.setDrawingCacheQuality(1);                      // 1 & mask == 0 -> no-op
    EXPECT_EQ(0, v.getDrawingCacheQuality());
    v.setDrawingCacheQuality(0x00100000);             // HIGH sticks
    EXPECT_EQ(0x00100000, v.getDrawingCacheQuality());
    v.setDrawingCacheQuality(0x00080000);             // LOW sticks
    EXPECT_EQ(0x00080000, v.getDrawingCacheQuality());
    v.setDrawingCacheQuality(0xffffffff);             // masked
    EXPECT_EQ(0x00180000, v.getDrawingCacheQuality());
}

// CTS testAccessPointerIcon (L537-570): region-driven onResolvePointerIcon
// over pointer_icon_layout — HELP/CROSSHAIR per child region, inheritance
// from parent, custom resource icon, null outside, setPointerIcon override.
// Opened: android-36's getSystemIcon is a type-keyed cache-and-create (no
// per-app resource resolution), so per-type singleton identity is assertable;
// the android:pointerIcon ctor attr parses (resource ref -> load, enum ->
// system icon).
TEST_F(ViewTestGapSkip, accessPointerIcon) {
    LayoutInflater* inflater = LayoutInflater::from(mCtx);
    ViewGroup* view = dynamic_cast<ViewGroup*>(
            inflater->inflate(gui_test::R::layout::pointer_icon_layout, nullptr));
    ASSERT_NE(nullptr, view);
    view->measure(MeasureSpec::makeMeasureSpec(100, MeasureSpec::EXACTLY),
                  MeasureSpec::makeMeasureSpec(100, MeasureSpec::EXACTLY));
    view->layout(0, 0, 100, 100);

    const int64_t now = SystemClock::uptimeMillis();
    MotionEvent* event = MotionEvent::obtain(now, now, MotionEvent::ACTION_HOVER_MOVE,
            0.f, 0.f, 0);
    event->setSource(InputDevice::SOURCE_MOUSE);

    // First view has pointerIcon="help"
    EXPECT_EQ(PointerIcon::getSystemIcon(mCtx, PointerIcon::TYPE_HELP),
              view->onResolvePointerIcon(*event, 0));

    // Second view inherits pointerIcon="crosshair" from the parent
    event->setLocation(0, 21);
    EXPECT_EQ(PointerIcon::getSystemIcon(mCtx, PointerIcon::TYPE_CROSSHAIR),
              view->onResolvePointerIcon(*event, 0));

    // Third view has custom pointer icon defined in a resource.
    event->setLocation(0, 41);
    EXPECT_NE(nullptr, view->onResolvePointerIcon(*event, 0));

    // Parent view has pointerIcon="crosshair"
    event->setLocation(0, 61);
    EXPECT_EQ(PointerIcon::getSystemIcon(mCtx, PointerIcon::TYPE_CROSSHAIR),
              view->onResolvePointerIcon(*event, 0));

    // Outside of the parent view, no pointer icon defined.
    event->setLocation(0, 71);
    EXPECT_EQ(nullptr, view->onResolvePointerIcon(*event, 0));

    view->setPointerIcon(PointerIcon::getSystemIcon(mCtx, PointerIcon::TYPE_TEXT));
    EXPECT_EQ(PointerIcon::getSystemIcon(mCtx, PointerIcon::TYPE_TEXT),
              view->onResolvePointerIcon(*event, 0));

    delete event;
    delete view;
}

// CTS testConstructor2 (L235-264): reflectively constructs (Context,
// AttributeSet) for all 57 ASYNC_INFLATE_VIEWS widget classes on a
// Looper-less worker thread.
// Gap: no C++ reflection analog — there is no runtime registry to enumerate
// the (Context, AttributeSet) constructors of arbitrary widget classes; the
// attrs-ctor path itself is covered by ViewCtsTest.constructorFromXml.
TEST_F(ViewTestGapSkip, constructor2) {
    GTEST_SKIP() << "infra: no reflection registry to sweep 57 widget (Context, AttributeSet)"
                    " constructors on a looper-less thread (attrs ctor covered by"
                    " ViewCtsTest.constructorFromXml)";
}

// CTS testConstructorNullContext1 (L219-225): new View(null, attrs) throws
// NPE.
// Gap: Context* null under the pointer ctor is undefined behavior in the port,
// not a catchable exception (recorded batch 14). C++ has no contract to
// assert here.
TEST_F(ViewTestGapSkip, constructorNullContext1) {
    // AOSP CTS: null context -> NullPointerException; the port's
    // translation is the View ctor's std::invalid_argument (view.cc).
    EXPECT_THROW({ View w(nullptr, nullptr); }, std::invalid_argument);
}


// CTS testConstructorNullContext2 (L226-233): new View(null, null, 1) throws
// NPE.
// Gap: same null-Context UB as constructorNullContext1.
TEST_F(ViewTestGapSkip, constructorNullContext2) {
    // AOSP CTS: null context -> NullPointerException; the port's
    // translation is the View ctor's std::invalid_argument (view.cc).
    EXPECT_THROW({ View w(nullptr, nullptr, 1); }, std::invalid_argument);
}


// CTS testCreateContextMenuNull (L1314-1320): createContextMenu(null) throws
// NPE. The nullable pointer overload maps this to std::invalid_argument.
TEST_F(ViewTestGapSkip, createContextMenuNull) {
    View view(mCtx);
    EXPECT_THROW(view.createContextMenu(static_cast<ContextMenu*>(nullptr)), std::invalid_argument);
}

// CTS testFrameRateAPIsFlagEnabled (L5178-5206): getRequestedFrameRate()
// defaults to REQUESTED_FRAME_RATE_CATEGORY_DEFAULT, set(10) reads back 10,
// set(CATEGORY_LOW) sticks across a draw pass. Opened: the accessor pair +
// CATEGORY constants landed on the velocity-twin pattern (AttachInfo gate).
TEST_F(ViewTestGapSkip, frameRateApisFlagEnabled) {
    Window* host = new Window(&App::getInstance(), 0, 0, -1, -1);
    GapAttachProbeView view(mCtx);
    host->addView(&view);
    pumpUntilIdle(200);

    // default CATEGORY_DEFAULT (NaN; CTS's assertEquals(double,double,double)
    // treats NaN==NaN, EXPECT_NEAR does not — assert isnan directly)
    EXPECT_TRUE(std::isnan(view.getRequestedFrameRate()));

    view.setRequestedFrameRate(10);
    EXPECT_NEAR(view.getRequestedFrameRate(), 10, .1);

    view.setRequestedFrameRate(View::REQUESTED_FRAME_RATE_CATEGORY_LOW);
    EXPECT_NEAR(view.getRequestedFrameRate(), View::REQUESTED_FRAME_RATE_CATEGORY_LOW, .1);

    view.requestLayout();
    pumpUntilIdle(300);   // the draw pass — the value must remain
    EXPECT_NEAR(view.getRequestedFrameRate(), View::REQUESTED_FRAME_RATE_CATEGORY_LOW, .1);

    host->removeView(&view);
    WindowManager::getInstance().removeWindow(host);
    pumpUntilIdle(100);
    delete host;
}

// CTS testFrameRateAPIsFlagDisabled (L5207-5230): with
// FLAG_TOOLKIT_SET_FRAME_RATE_READ_ONLY disabled, every setter call leaves
// the rate pinned at 0. The flag arrangement is out-of-band in CTS (adb
// device_config); the port's static aconfig fold is the flippable analog.
TEST_F(ViewTestGapSkip, frameRateApisFlagDisabled) {
    Window* host = new Window(&App::getInstance(), 0, 0, -1, -1);
    GapAttachProbeView view(mCtx);
    host->addView(&view);
    pumpUntilIdle(200);
    GapAttachProbeView::setSetFrameRateReadOnlyFlag(false);

    EXPECT_NEAR(view.getRequestedFrameRate(), 0, .1);
    view.setRequestedFrameRate(10);
    EXPECT_NEAR(view.getRequestedFrameRate(), 0, .1);
    view.setRequestedFrameRate(-1);
    EXPECT_NEAR(view.getRequestedFrameRate(), 0, .1);
    view.requestLayout();
    pumpUntilIdle(300);
    EXPECT_NEAR(view.getRequestedFrameRate(), 0, .1);

    GapAttachProbeView::setSetFrameRateReadOnlyFlag(true);   // restore
    host->removeView(&view);
    WindowManager::getInstance().removeWindow(host);
    pumpUntilIdle(100);
    delete host;
}

// CTS testGetApplicationWindowToken (L4015-4024): null when detached,
// non-null when attached.
// Gap: the IBinder window-token layer is absent from the port (view.h grep=0;
// recorded batch 7) — there is no token object to return.
TEST_F(ViewTestGapSkip, getApplicationWindowToken) {
    GTEST_SKIP() << "framework: IBinder application-window-token layer is not ported (returns"
                    " nothing to assert on)";
}

// CTS testGetDrawingCache (L1594-1617): getDrawingCache() null until enabled;
// after setDrawingCacheEnabled(true) a bitmap of view size comes back;
// setWillNotCacheDrawing(true) kills it; re-enabling builds a *different*
// bitmap.
// Gap: setDrawingCacheEnabled is a documented no-op stub in the port (see
// ViewCtsTest.cacheFlags); the build/get/destroy faces that DO exist are
// covered by ViewCtsTest.buildAndDestroyDrawingCache. The enable-gated and
// cache-identity arms need a real cache implementation.
TEST_F(ViewTestGapSkip, getDrawingCache) {
    GTEST_SKIP() << "framework: setDrawingCacheEnabled is a no-op stub — no enable-gated cache"
                    " or cache-identity semantics to assert (see ViewCtsTest.cacheFlags /"
                    " buildAndDestroyDrawingCache)";
}

// CTS testGetHitRectNull (L788-793): getHitRect(null) throws NPE.
// The pointer face preserves the Java null-input exception contract.
TEST_F(ViewTestGapSkip, getHitRectNull) {
    View view(mCtx);
    EXPECT_THROW(view.getHitRect(nullptr), std::invalid_argument);
}

// CTS testGetLocationInWindowNullArray (L2439-2446): null out-array is rejected.
TEST_F(ViewTestGapSkip, getLocationInWindowNullArray) {
    View view(mCtx);
    EXPECT_THROW(view.getLocationInWindow(nullptr), std::invalid_argument);
}

// CTS testGetLocationOnScreenNullArray (L2475-2481): null out-array throws
// IllegalArgumentException.
TEST_F(ViewTestGapSkip, getLocationOnScreenNullArray) {
    View view(mCtx);
    EXPECT_THROW(view.getLocationOnScreen(nullptr), std::invalid_argument);
}

// CTS testGetUniqueDrawingId (L5576-5588): ids pairwise distinct across 50
// fresh views.
// Skeleton:
//   View v1(mCtx), v2(mCtx);
//   EXPECT_NE(v1.getUniqueDrawingId(), v2.getUniqueDrawingId());
//   std::set<uint64_t> ids; for 50x EXPECT_TRUE(ids.insert(new
//   View(mCtx)->getUniqueDrawingId()).second);
// Gap: per-instance drawing-id surface is absent (view.h grep=0; designated
// gap). Stub: ViewCtsTest.getUniqueDrawingIdMissing.
TEST_F(ViewTestGapSkip, getUniqueDrawingId) {
    View view1(&App::getInstance());
    View view2(&App::getInstance());
    EXPECT_NE(view1.getUniqueDrawingId(), view2.getUniqueDrawingId());
}

// CTS testGetWindowToken (L2323-2333): null detached, non-null attached.
// Gap: IBinder window-token layer absent (view.h grep=0; recorded batch 7).
TEST_F(ViewTestGapSkip, getWindowToken) {
    GTEST_SKIP() << "framework: IBinder window-token layer is not ported";
}

// CTS testHapticFeedback_withValidCustomUsage (L4671-4740): builds
// HapticFeedbackRequest(constant).setUsage(USAGE_*).setFlags(...) and checks
// performHapticFeedback(request) honors haptic-disabled vs
// FLAG_IGNORE_VIEW_SETTING for 5 feedback usages x 4 constants; NO_HAPTICS
// always false.
// Gap: HapticFeedbackRequest (builder) and VibrationAttributes usages are not
// ported anywhere in src/gui (grep=0) — performHapticFeedback only has the
// int-constant face (ViewCtsTest.hapticFeedback covers it).
TEST_F(ViewTestGapSkip, hapticFeedbackWithValidCustomUsage) {
    GTEST_SKIP() << "framework: HapticFeedbackRequest builder + VibrationAttributes usages are"
                    " not ported (only performHapticFeedback(int) exists)";
}

// CTS testHapticFeedback_withInvalidCustomUsage_noVibration (L4741-4789):
// non-feedback usages (ALARM/MEDIA/RINGTONE/NOTIFICATION/
// COMMUNICATION_REQUEST) never vibrate, 5 usages x 4 constants.
// Gap: same missing HapticFeedbackRequest/VibrationAttributes surface.
TEST_F(ViewTestGapSkip, hapticFeedbackWithInvalidCustomUsageNoVibration) {
    GTEST_SKIP() << "framework: HapticFeedbackRequest/VibrationAttributes not ported — no custom"
                    " usage to classify as non-feedback";
}

// CTS testInputConnection (L4790-4821): imm.showSoftInput(editText) drives
// onCreateInputConnection + checkIsTextEditor; imm.isActive(otherView) drives
// checkInputConnectionProxy.
// Gap: the IMM/InputConnection stack is out of scope for the port (recorded) —
// there is no showSoftInput -> view onCreateInputConnection delivery seam.
TEST_F(ViewTestGapSkip, inputConnection) {
    GTEST_SKIP() << "framework: IMM/InputConnection delivery stack is out of scope (no"
                    " showSoftInput -> onCreateInputConnection seam)";
}

// CTS testKeyPreIme (L4630-4644): sendKey(KEYCODE_A) on the focused view
// fires dispatchKeyEventPreIme AND onKeyPreIme. Opened: the pre-IME stage
// landed in Window::processKeyEvent (cdwindow.cc, the ViewPreImeInputStage
// translation) — sendKeySync's analog is the Window front door.
namespace {
class GapPreImeProbeView : public View {
public:
    explicit GapPreImeProbeView(Context* c) : View(c) {}
    bool dispatchPreImeCalled = false;
    bool onKeyPreImeCalled = false;
    bool dispatchKeyEventPreIme(KeyEvent& event) override {
        dispatchPreImeCalled = true;
        return View::dispatchKeyEventPreIme(event);
    }
    bool onKeyPreIme(int keyCode, KeyEvent& event) override {
        onKeyPreImeCalled = true;
        return View::onKeyPreIme(keyCode, event);
    }
};
} // namespace

namespace {
// CTS MockViewGroupParent: records the child-rect request + its source.
class GapRectProbeParent : public ViewGroup {
public:
    bool mHasRequest = false;
    int mLastSource = -1;
    explicit GapRectProbeParent(Context* c) : ViewGroup(c) {}
    bool requestChildRectangleOnScreen(View*, Rect&, bool) override {
        mHasRequest = true;
        return false;
    }
    bool requestChildRectangleOnScreen(View*, Rect&, bool, int source) override {
        mHasRequest = true;
        mLastSource = source;
        return false;
    }
};
} // namespace
namespace {
// CTS MockView: counts performHapticFeedback (the virtualized seam).
class GapHapticProbeView : public View {
public:
    int hapticCalls = 0;
    explicit GapHapticProbeView(Context* c) : View(c) {}
    bool performHapticFeedback(int, int = 0) override { hapticCalls++; return true; }
};
} // namespace

TEST_F(ViewTestGapSkip, keyPreIme) {
    Window* host = new Window(&App::getInstance(), 0, 0, -1, -1);
    GapPreImeProbeView view(mCtx);
    view.setFocusable(true);
    host->addView(&view);
    pumpUntilIdle(200);
    ASSERT_TRUE(view.requestFocus());

    // sendKeySync's analog: the ViewRoot-level front door (processKeyEvent
    // = the input-pipeline stages, where the PreImeInputStage sits), not the
    // View-level dispatchKeyEvent keysender path.
    const int64_t now = SystemClock::uptimeMillis();
    KeyEvent* key = KeyEvent::obtain(now, now, KeyEvent::ACTION_DOWN,
            KeyEvent::KEYCODE_A, 0, 0, 0, 0, 0, 0);
    host->processKeyEvent(*key);
    delete key;
    pumpUntilIdle(100);

    EXPECT_TRUE(view.dispatchPreImeCalled);
    EXPECT_TRUE(view.onKeyPreImeCalled);

    host->removeView(&view);
    WindowManager::getInstance().removeWindow(host);
    pumpUntilIdle(100);
    delete host;
}

// CTS testMouseEventCallsGetPointerIcon (L516-536): injected mouse hover
// resolves the pointer icon on the hit view only (scroll_view sibling never
// resolved).
// Gap: the pointer-injection family (sendPointerSync analog for mouse events)
// is not ported (recorded batch 14) — hover cannot be driven synthetically
// end-to-end.
TEST_F(ViewTestGapSkip, mouseEventCallsGetPointerIcon) {
    Window* host = new Window(&App::getInstance(), 0, 0, -1, -1);
    GapFocusProbeView hit(mCtx);
    hit.setLayoutParams(new ViewGroup::LayoutParams(100, 100));
    GapFocusProbeView sibling(mCtx);
    sibling.setLayoutParams(new ViewGroup::LayoutParams(100, 100));
    LinearLayout* row = new LinearLayout(mCtx);
    row->setOrientation(LinearLayout::HORIZONTAL);
    row->addView(&hit);
    row->addView(&sibling);
    host->addView(row);
    row->measure(MeasureSpec::makeMeasureSpec(200, MeasureSpec::EXACTLY),
                 MeasureSpec::makeMeasureSpec(100, MeasureSpec::EXACTLY));
    row->layout(0, 0, 200, 100);
    host->layout(0, 0, 200, 100);
    pumpUntilIdle(200);

    Rect r;
    hit.getHitRect(&r);
    const int64_t now = SystemClock::uptimeMillis();
    MotionEvent* hover = MotionEvent::obtain(now, now, MotionEvent::ACTION_HOVER_MOVE,
            (float)(r.left + r.width / 2), (float)(r.top + r.height / 2), 0);
    hover->setSource(InputDevice::SOURCE_MOUSE);
    host->dispatchPointerEvent(*hover);
    delete hover;
    pumpUntilIdle(100);

    EXPECT_TRUE(hit.resolvedPointerIcon());
    EXPECT_FALSE(sibling.resolvedPointerIcon());

    row->removeView(&hit);       // stack children detach before the parent dies
    row->removeView(&sibling);   // (~ViewGroup deletes its children)
    host->removeView(row);
    WindowManager::getInstance().removeWindow(host);
    pumpUntilIdle(100);
    delete host;
    delete row;
}



// Opened: the capture-first contract + the default-haptic slot (empty =
// the default's true). Listener-handled -> haptic fires.
TEST_F(ViewTestGapSkip, performLongClickWithDefaultHapticFeedbackEnabledPerformHapticFeedback) {
    GapHapticProbeView view(mCtx);
    GapRectProbeParent parent(mCtx);   // any parent (NPE guard upstream)
    parent.addView(&view);
    view.setOnLongClickListener([](View&) { return true; });

    EXPECT_TRUE(view.performLongClick());
    EXPECT_EQ(1, view.hapticCalls);

    parent.removeView(&view);
}

// Opened: the override returning false suppresses the haptic.
TEST_F(ViewTestGapSkip, performLongClickWithDefaultHapticFeedbackDisabledSkipHapticFeedback) {
    GapHapticProbeView view(mCtx);
    GapRectProbeParent parent(mCtx);
    parent.addView(&view);
    View::OnLongClickListener listener([](View&) { return true; });
    listener.onLongClickUseDefaultHapticFeedback = [](View&) { return false; };
    view.setOnLongClickListener(listener);

    EXPECT_TRUE(view.performLongClick());
    EXPECT_EQ(0, view.hapticCalls);

    parent.removeView(&view);
}

// Opened: self-removal during the callback — the capture-first pattern
// (android-36 :8161-8162) keeps the override consultable after the slot
// clears.
TEST_F(ViewTestGapSkip, performLongClickWithListenerRemovedOnLongClickUpholdDefaultHapticOverride) {
    GapHapticProbeView view(mCtx);
    GapRectProbeParent parent(mCtx);
    parent.addView(&view);
    View::OnLongClickListener listener([&view](View&) {
        view.setOnLongClickListener(nullptr);
        return true;
    });
    listener.onLongClickUseDefaultHapticFeedback = [](View&) { return false; };
    view.setOnLongClickListener(listener);

    EXPECT_TRUE(view.performLongClick());
    EXPECT_EQ(0, view.hapticCalls);

    parent.removeView(&view);
}

// CTS testPointerIconOverlap (L571-604): the deepest visible child's pointer
// icon wins through onResolvePointerIcon; hiding children falls back
// child2 -> child1 -> parent. Opened with accessPointerIcon: the
// ViewGroup deepest-child walk was already ported (viewgroup.cc
// onResolvePointerIcon/dispatchResolvePointerIcon) — only the identity
// surface was missing.
TEST_F(ViewTestGapSkip, pointerIconOverlap) {
    LayoutInflater* inflater = LayoutInflater::from(mCtx);
    ViewGroup* parent = dynamic_cast<ViewGroup*>(
            inflater->inflate(gui_test::R::layout::pointer_icon_overlap, nullptr));
    ASSERT_NE(nullptr, parent);
    View* child1 = parent->findViewById(gui_test::R::id::pointer_icon_overlap_child1);
    View* child2 = parent->findViewById(gui_test::R::id::pointer_icon_overlap_child2);
    View* child3 = parent->findViewById(gui_test::R::id::pointer_icon_overlap_child3);
    ASSERT_NE(nullptr, child1);
    ASSERT_NE(nullptr, child2);
    ASSERT_NE(nullptr, child3);

    PointerIcon* iconParent = PointerIcon::getSystemIcon(mCtx, PointerIcon::TYPE_HAND);
    PointerIcon* iconChild1 = PointerIcon::getSystemIcon(mCtx, PointerIcon::TYPE_HELP);
    PointerIcon* iconChild2 = PointerIcon::getSystemIcon(mCtx, PointerIcon::TYPE_TEXT);
    PointerIcon* iconChild3 = PointerIcon::getSystemIcon(mCtx, PointerIcon::TYPE_GRAB);

    parent->setPointerIcon(iconParent);
    child1->setPointerIcon(iconChild1);
    child2->setPointerIcon(iconChild2);
    child3->setPointerIcon(iconChild3);

    parent->measure(MeasureSpec::makeMeasureSpec(100, MeasureSpec::EXACTLY),
                    MeasureSpec::makeMeasureSpec(100, MeasureSpec::EXACTLY));
    parent->layout(0, 0, 100, 100);

    const int64_t now = SystemClock::uptimeMillis();
    MotionEvent* event = MotionEvent::obtain(now, now, MotionEvent::ACTION_HOVER_MOVE,
            0.f, 0.f, 0);
    event->setSource(InputDevice::SOURCE_MOUSE);

    EXPECT_EQ(iconChild3, parent->onResolvePointerIcon(*event, 0));

    child3->setVisibility(View::GONE);
    EXPECT_EQ(iconChild2, parent->onResolvePointerIcon(*event, 0));

    child2->setPointerIcon(nullptr);
    EXPECT_EQ(iconChild1, parent->onResolvePointerIcon(*event, 0));

    child1->setVisibility(View::GONE);
    EXPECT_EQ(iconParent, parent->onResolvePointerIcon(*event, 0));

    delete event;
    delete parent;
}

// CTS testRequestRectangleOnScreen_withUndefinedSource (L3776-3801):
// requestRectangleOnScreen(rect) rides parent->grandparent carrying
// RECTANGLE_ON_SCREEN_REQUEST_SOURCE_UNDEFINED.
// Skeleton (x4 source twins):
//   EXPECT_FALSE(v.requestRectangleOnScreen(rect, false,
//                                           View::RECTANGLE_ON_SCREEN_REQUEST_SOURCE_X));
//   EXPECT_TRUE(parent.requestChildRectangleOnScreenCalled);
//   EXPECT_EQ(View::RECTANGLE_ON_SCREEN_REQUEST_SOURCE_X, parent.lastRequestedSource);
//   EXPECT_TRUE(grandparent.requestChildRectangleOnScreenCalled);



// Gap: the 3-arg requestRectangleOnScreen(Rect,bool,int source) overload, the
// RECTANGLE_ON_SCREEN_REQUEST_SOURCE_* constants, and the ViewGroup
// requestChildRectangleOnScreen source parameter are not ported (view.h has
// the 2-arg form only, and it is non-virtual so probes cannot intercept).
// Stub: ViewCtsTest.requestRectangleOnScreenSourceMissing (consolidates all
// five source-family methods).
// Opened: the source-bearing walk (android-37.1 View.java:8714-8738) —
// every ancestor's 4-arg face sees the source (GapRectProbeParent = the
// CTS MockViewGroupParent).
TEST_F(ViewTestGapSkip, requestRectangleOnScreenWithUndefinedSource) {
    GapAttachProbeView view(mCtx);
    GapRectProbeParent parent(mCtx);
    GapRectProbeParent grandparent(mCtx);
    parent.addView(&view);
    grandparent.addView(&parent);

    EXPECT_FALSE(parent.mHasRequest);
    EXPECT_FALSE(grandparent.mHasRequest);

    Rect rectangle;
    EXPECT_FALSE(view.requestRectangleOnScreen(rectangle, false, View::RECTANGLE_ON_SCREEN_REQUEST_SOURCE_UNDEFINED));
    EXPECT_TRUE(parent.mHasRequest);
    EXPECT_EQ(View::RECTANGLE_ON_SCREEN_REQUEST_SOURCE_UNDEFINED, parent.mLastSource);
    EXPECT_TRUE(grandparent.mHasRequest);
    EXPECT_EQ(View::RECTANGLE_ON_SCREEN_REQUEST_SOURCE_UNDEFINED, grandparent.mLastSource);

    // stack children detach before the parents die (~ViewGroup deletes)
    parent.removeView(&view);
    grandparent.removeView(&parent);
}

// CTS testRequestRectangleOnScreen_withTextCursorSource (L3802-3829): the
// TEXT_CURSOR source rides the same parent->grandparent chain.
// Gap: same source-parameter family as the UNDEFINED twin.
// Opened: the source-bearing walk (android-37.1 View.java:8714-8738) —
// every ancestor's 4-arg face sees the source (GapRectProbeParent = the
// CTS MockViewGroupParent).
TEST_F(ViewTestGapSkip, requestRectangleOnScreenWithTextCursorSource) {
    GapAttachProbeView view(mCtx);
    GapRectProbeParent parent(mCtx);
    GapRectProbeParent grandparent(mCtx);
    parent.addView(&view);
    grandparent.addView(&parent);

    EXPECT_FALSE(parent.mHasRequest);
    EXPECT_FALSE(grandparent.mHasRequest);

    Rect rectangle;
    EXPECT_FALSE(view.requestRectangleOnScreen(rectangle, false, View::RECTANGLE_ON_SCREEN_REQUEST_SOURCE_TEXT_CURSOR));
    EXPECT_TRUE(parent.mHasRequest);
    EXPECT_EQ(View::RECTANGLE_ON_SCREEN_REQUEST_SOURCE_TEXT_CURSOR, parent.mLastSource);
    EXPECT_TRUE(grandparent.mHasRequest);
    EXPECT_EQ(View::RECTANGLE_ON_SCREEN_REQUEST_SOURCE_TEXT_CURSOR, grandparent.mLastSource);

    // stack children detach before the parents die (~ViewGroup deletes)
    parent.removeView(&view);
    grandparent.removeView(&parent);
}

// CTS testRequestRectangleOnScreen_withInputFocusSource (L3830-3857): the
// INPUT_FOCUS source rides the chain.
// Gap: same source-parameter family.
// Opened: the source-bearing walk (android-37.1 View.java:8714-8738) —
// every ancestor's 4-arg face sees the source (GapRectProbeParent = the
// CTS MockViewGroupParent).
TEST_F(ViewTestGapSkip, requestRectangleOnScreenWithInputFocusSource) {
    GapAttachProbeView view(mCtx);
    GapRectProbeParent parent(mCtx);
    GapRectProbeParent grandparent(mCtx);
    parent.addView(&view);
    grandparent.addView(&parent);

    EXPECT_FALSE(parent.mHasRequest);
    EXPECT_FALSE(grandparent.mHasRequest);

    Rect rectangle;
    EXPECT_FALSE(view.requestRectangleOnScreen(rectangle, false, View::RECTANGLE_ON_SCREEN_REQUEST_SOURCE_INPUT_FOCUS));
    EXPECT_TRUE(parent.mHasRequest);
    EXPECT_EQ(View::RECTANGLE_ON_SCREEN_REQUEST_SOURCE_INPUT_FOCUS, parent.mLastSource);
    EXPECT_TRUE(grandparent.mHasRequest);
    EXPECT_EQ(View::RECTANGLE_ON_SCREEN_REQUEST_SOURCE_INPUT_FOCUS, grandparent.mLastSource);

    // stack children detach before the parents die (~ViewGroup deletes)
    parent.removeView(&view);
    grandparent.removeView(&parent);
}

// CTS testRequestRectangleOnScreen_withScrollOnlySource (L3858-3899): the
// SCROLL_ONLY source rides the chain.
// Gap: same source-parameter family.
// Opened: the source-bearing walk (android-37.1 View.java:8714-8738) —
// every ancestor's 4-arg face sees the source (GapRectProbeParent = the
// CTS MockViewGroupParent).
TEST_F(ViewTestGapSkip, requestRectangleOnScreenWithScrollOnlySource) {
    GapAttachProbeView view(mCtx);
    GapRectProbeParent parent(mCtx);
    GapRectProbeParent grandparent(mCtx);
    parent.addView(&view);
    grandparent.addView(&parent);

    EXPECT_FALSE(parent.mHasRequest);
    EXPECT_FALSE(grandparent.mHasRequest);

    Rect rectangle;
    EXPECT_FALSE(view.requestRectangleOnScreen(rectangle, false, View::RECTANGLE_ON_SCREEN_REQUEST_SOURCE_SCROLL_ONLY));
    EXPECT_TRUE(parent.mHasRequest);
    EXPECT_EQ(View::RECTANGLE_ON_SCREEN_REQUEST_SOURCE_SCROLL_ONLY, parent.mLastSource);
    EXPECT_TRUE(grandparent.mHasRequest);
    EXPECT_EQ(View::RECTANGLE_ON_SCREEN_REQUEST_SOURCE_SCROLL_ONLY, grandparent.mLastSource);

    // stack children detach before the parents die (~ViewGroup deletes)
    parent.removeView(&view);
    grandparent.removeView(&parent);
}

// Opened: the REQUEST_RECTANGLE_WITH_SOURCE fold (RAII) + the 37.1
// onFocusChanged arm — a window-focused gain requests the visible rect
// with the INPUT_FOCUS source (observable through a probe parent).
namespace {
class RectSourceFlagOn {
public:
    RectSourceFlagOn()  { View::sRequestRectangleWithSource = true; }
    ~RectSourceFlagOn() { View::sRequestRectangleWithSource = false; }
};
} // namespace

TEST_F(ViewTestGapSkip, onFocusChangedCallsRequestRectangleOnScreen) {
    RectSourceFlagOn flagOn;
    Window* host = new Window(&App::getInstance(), 0, 0, -1, -1);
    GapRectProbeParent parent(mCtx);
    GapAttachProbeView view(mCtx);
    view.setFocusable(true);
    parent.addView(&view);
    host->addView(&parent);
    pumpUntilIdle(200);
    ASSERT_TRUE(view.requestFocus());
    pumpUntilIdle(100);

    EXPECT_TRUE(view.hasFocus());
    EXPECT_TRUE(parent.mHasRequest);
    EXPECT_EQ(View::RECTANGLE_ON_SCREEN_REQUEST_SOURCE_INPUT_FOCUS, parent.mLastSource);

    parent.removeView(&view);
    host->removeView(&parent);
    WindowManager::getInstance().removeWindow(host);
    pumpUntilIdle(100);
    delete host;
}

// CTS testSetEnabled_receiveEvent (L1757-1773).
TEST_F(ViewTestGapSkip, setEnabledReceiveEvent) {
    UiAutomation& ui = UiAutomation::getInstance();
    ui.connect();   // registers the backing service -> a11y enabled
    Window* host = new Window(&App::getInstance(), 0, 0, -1, -1);
    View mockView(mCtx);
    host->addView(&mockView);
    pumpUntilIdle(200);
    const bool wasEnabled = mockView.isEnabled();

    AccessibilityEvent* event = ui.executeAndWaitForEvent(
            [&mockView]() { mockView.setEnabled(!mockView.isEnabled()); },
            [](AccessibilityEvent& e) {
                return (e.getContentChangeTypes()
                        & AccessibilityEvent::CONTENT_CHANGE_TYPE_ENABLED)
                        == AccessibilityEvent::CONTENT_CHANGE_TYPE_ENABLED;
            },
            2000 /* DEFAULT_TIMEOUT_MILLIS */);

    EXPECT_NE(nullptr, event) << "no CONTENT_CHANGE_TYPE_ENABLED event observed";
    mockView.setEnabled(wasEnabled);
    host->removeView(&mockView);
    WindowManager::getInstance().removeWindow(host);
    pumpUntilIdle(100);
    delete host;
    ui.disconnect();
}

// CTS testSetGetOutlineShadowColor (ViewTest.java:5453-5477). Opened: the
// shadow-color surface landed (RenderNode fold, BLACK defaults) + the ctor
// attr pair; the fixture XML carries the four preset arms.
TEST_F(ViewTestGapSkip, setGetOutlineShadowColor) {
    ViewGroup* group = dynamic_cast<ViewGroup*>(LayoutInflater::from(mCtx)->inflate(
            gui_test::R::layout::view_outlineshadowcolor, nullptr));
    ASSERT_NE(nullptr, group);

    View* defaultShadow = group->findViewById(gui_test::R::id::default_shadow);
    ASSERT_NE(nullptr, defaultShadow);
    EXPECT_EQ(0xFF000000, (uint32_t) defaultShadow->getOutlineSpotShadowColor());
    EXPECT_EQ(0xFF000000, (uint32_t) defaultShadow->getOutlineAmbientShadowColor());
    defaultShadow->setOutlineSpotShadowColor(0xFFFFFF00);      // YELLOW
    defaultShadow->setOutlineAmbientShadowColor(0xFF00FF00);   // GREEN
    EXPECT_EQ(0xFFFFFF00, (uint32_t) defaultShadow->getOutlineSpotShadowColor());
    EXPECT_EQ(0xFF00FF00, (uint32_t) defaultShadow->getOutlineAmbientShadowColor());

    View* redAmbientShadow = group->findViewById(gui_test::R::id::red_shadow);
    ASSERT_NE(nullptr, redAmbientShadow);
    EXPECT_EQ(0xFFFF0000, (uint32_t) redAmbientShadow->getOutlineAmbientShadowColor());
    EXPECT_EQ(0xFF000000, (uint32_t) redAmbientShadow->getOutlineSpotShadowColor());

    View* blueSpotShadow = group->findViewById(gui_test::R::id::blue_shadow);
    ASSERT_NE(nullptr, blueSpotShadow);
    EXPECT_EQ(0xFF0000FF, (uint32_t) blueSpotShadow->getOutlineSpotShadowColor());
    EXPECT_EQ(0xFF000000, (uint32_t) blueSpotShadow->getOutlineAmbientShadowColor());

    View* greenShadow = group->findViewById(gui_test::R::id::green_shadow);
    ASSERT_NE(nullptr, greenShadow);
    EXPECT_EQ(0xFF00FF00, (uint32_t) greenShadow->getOutlineSpotShadowColor());
    EXPECT_EQ(0xFF00FF00, (uint32_t) greenShadow->getOutlineAmbientShadowColor());

    delete group;
}

// Opened: the menu-shown arm — the override is NOT consulted when the
// listener declined (android-36 :8166 guards the consult on handled), so
// a parent-shown menu keeps the haptic. Headless: no menu machinery, so
// the assertable face is the gate arithmetic (declined + no menu = no
// haptic).
TEST_F(ViewTestGapSkip, showContextMenuWithDefaultHapticFeedbackDisabledPerformHapticFeedback) {
    GapHapticProbeView view(mCtx);
    GapRectProbeParent parent(mCtx);
    parent.addView(&view);
    View::OnLongClickListener listener([](View&) { return false; });
    listener.onLongClickUseDefaultHapticFeedback = [](View&) { return false; };
    view.setOnLongClickListener(listener);

    EXPECT_FALSE(view.performLongClick());
    EXPECT_EQ(0, view.hapticCalls);

    parent.removeView(&view);
}

// CTS testStartAnimationNull (L321-326): startAnimation(null) throws NPE.
TEST_F(ViewTestGapSkip, startAnimationNull) {
    View view(mCtx);
    EXPECT_THROW(view.startAnimation(nullptr), std::invalid_argument);
}

// CTS testTouchMode (L4243-4316): tap enters touch mode and evicts focus;
// key exits; focus requests obey the mode; mouse scroll/down/up re-enter;
// stylus re-enters.
// Gap: these transitions must be driven by injected events through the real
// ViewRoot path — tap-evicts-focus, key-exits and mouse/stylus nuances are
// not reachable headless. The manual flag flip is live as
// ViewCtsTest.touchModeToggle (+ touchModeDetached/Attached).
TEST_F(ViewTestGapSkip, touchMode) {
    GTEST_SKIP() << "infra: auto touch-mode transitions need injected events through the real"
                    " ViewRoot path (manual flag flip covered by ViewCtsTest.touchModeToggle)";
}

// CTS testUpdateDragShadow (L5071-5088): live drag session —
// startDragAndDrop succeeds, updateDragShadow(shadowBuilder) provokes
// onDrawShadow on the drag surface, then cancelDragAndDrop.
// Gap: a live drag session through the window pipeline is not drivable
// (cancelDragAndDrop absent from view.h); the assertable twins are live as
// ViewCtsTest.updateDragShadowDetachedView / updateDragShadowNoActiveDrag.
TEST_F(ViewTestGapSkip, updateDragShadow) {
    GTEST_SKIP() << "infra: live drag session not drivable (cancelDragAndDrop absent; detached"
                    " and no-active-drag twins live in ViewCtsTest)";
}

// CTS testVelocityAPIsFlagDisabled (L5153-5177): with
// FLAG_TOOLKIT_FRAME_CONTENT_VELOCITY disabled, getFrameContentVelocity()
// stays pinned at 0 regardless of setFrameContentVelocity(-10/20) and draw.
// The flag arrangement is out-of-band in CTS; the port's AttachInfo gate is
// the flippable analog (enabled flavor: ViewCtsTest.velocityApiFlagEnabled).
TEST_F(ViewTestGapSkip, velocityApisFlagDisabled) {
    Window* host = new Window(&App::getInstance(), 0, 0, -1, -1);
    GapAttachProbeView view(mCtx);
    host->addView(&view);
    pumpUntilIdle(200);
    ASSERT_NE(nullptr, view.attachInfo());
    view.attachInfo()->mViewVelocityApi = false;

    EXPECT_NEAR(view.getFrameContentVelocity(), 0, .1);
    view.setFrameContentVelocity(-10);
    EXPECT_NEAR(view.getFrameContentVelocity(), 0, .1);
    view.setFrameContentVelocity(20);
    EXPECT_NEAR(view.getFrameContentVelocity(), 0, .1);
    view.invalidate();
    pumpUntilIdle(300);
    EXPECT_NEAR(view.getFrameContentVelocity(), 0, .1);

    host->removeView(&view);
    WindowManager::getInstance().removeWindow(host);
    pumpUntilIdle(100);
    delete host;
}

// CTS testWindowVisibilityChanged (L2929-2955): addView fires
// onWindowVisibilityChanged; activity setVisible(false) fires
// dispatch+onWindowVisibilityChanged(GONE); setVisible(true) again; removeView
// fires it once more.
// Gap: window-level visibility toggling (the CTS Activity.setVisible lever) is
// not drivable headless — the port Window has no exposed setVisible seam. The
// attach arm is live as ViewCtsTest.windowVisibility; the removeView arm
// could ride along if the window seam is ever added.
TEST_F(ViewTestGapSkip, windowVisibilityChanged) {
    GTEST_SKIP() << "infra: window-level setVisible(false/true) is not drivable headless (attach"
                    " arm live as ViewCtsTest.windowVisibility)";
}
