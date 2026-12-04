// Port of AOSP CTS ViewTest true-gap batch 1/4 — the PORTABLE slice of the
// semantic re-audit ledger (/tmp/viewtest-truegap.md; 8 of the 29 PORTABLE
// gaps assigned to this batch). Source:
// cts/tests/tests/view/src/android/view/cts/ViewTest.java.
//
// Conventions mirror tests/gui/view/view_cts_tests.cc (ViewCtsTest): the
// fixture holds the App context, test names are the CTS method minus 'test'
// with a lowercase first letter, and every deviation from the Java original
// is cited inline. Layout assets: tests/gui/assets/layout/
// viewtest_gap1_viewlayout.xml (view_layout.xml root+mock_view excerpt) and
// viewtest_gap1_scrollbars.xml (scroll_view/scroll_view_2 excerpt).
#include <gtest/gtest.h>
#include <cdroid.h>
#include <guienvironment.h>
#include "keynav/keysender.h"
#include "R.h"
using namespace cdroid;

namespace {

// CTS MockView (key arms): records onKeyDown/onKeyUp then defers to super so
// the confirm-key press/click machinery in View::onKeyDown/onKeyUp still runs
// (MockView.onKeyDown { mOnKeyDownCalled = true; return super.onKeyDown(...) }).
class ProbeKeyHooksView : public View {
public:
    explicit ProbeKeyHooksView(Context* c) : View(c) {}
    int downs = 0, ups = 0;
    void reset() { downs = 0; ups = 0; }
    bool onKeyDown(int keyCode, KeyEvent& event) override {
        downs++;
        return View::onKeyDown(keyCode, event);
    }
    bool onKeyUp(int keyCode, KeyEvent& event) override {
        ups++;
        return View::onKeyUp(keyCode, event);
    }
};

// CTS MockViewParent (ViewTest.java L5783+, verbatim): record-only
// requestLayout() and isLayoutRequested() == false — the constant false is
// what keeps the !mParent->isLayoutRequested() guard in View::requestLayout
// open, so every child visibility flip reaches the spy.
class RequestLayoutSpyParent : public ViewGroup {
public:
    explicit RequestLayoutSpyParent(Context* c) : ViewGroup(c) {}
    int layouts = 0;
    void requestLayout() override { layouts++; }               // record only, no super
    bool isLayoutRequested() const override { return false; }
};

}  // namespace

class ViewTestGap1 : public testing::Test {
protected:
    Context* mCtx = &App::getInstance();

    View* loadLayout(int layoutId) {
        return LayoutInflater::from(mCtx)->inflate(layoutId, nullptr, false);
    }
};

// CTS testAccessScrollIndicators (ViewTest.java L363-370): the XML-preset
// indicators read back through getScrollIndicators(). The CTS activity
// layout (view_layout.xml) sets scrollIndicators="left|right" on
// viewlayout_root; the ported excerpt sets it on the inflated root.
TEST_F(ViewTestGap1, accessScrollIndicators) {
    View* root = loadLayout(gui_test::R::layout::viewtest_gap1_viewlayout);
    ASSERT_NE(nullptr, root);
    EXPECT_EQ(View::SCROLL_INDICATOR_LEFT | View::SCROLL_INDICATOR_RIGHT,
              root->getScrollIndicators());
    delete root;   // inflated tree self-owned; never attached
}

// CTS testGetDrawingRect (L942-967). Adaptation: the port's Rect carries
// (left, top, width, height), so CTS's right/bottom numbers become
// width/height with identical numerics (right == scrollX + width).
TEST_F(ViewTestGap1, getDrawingRect) {
    View v(mCtx);
    Rect outRect;
    v.getDrawingRect(outRect);
    EXPECT_EQ(0, outRect.left);
    EXPECT_EQ(0, outRect.top);
    EXPECT_EQ(0, outRect.width);
    EXPECT_EQ(0, outRect.height);

    v.scrollTo(10, 100);
    v.getDrawingRect(outRect);
    EXPECT_EQ(10, outRect.left);
    EXPECT_EQ(100, outRect.top);
    EXPECT_EQ(0, outRect.width);   // CTS right == 10 (scrollX + 0 size)
    EXPECT_EQ(0, outRect.height);  // CTS bottom == 100

    // Attached arm: CTS reads the activity's mock_view after layout; the
    // ported excerpt rides a private window (suite convention: one activity
    // = one window) through a real traversal.
    Window* host = new Window(&App::getInstance(), 0, 0, -1, -1);
    View* root = loadLayout(gui_test::R::layout::viewtest_gap1_viewlayout);
    host->addView(root);
    pumpUntilIdle(200);
    View* mock = root->findViewById(gui_test::R::id::vtgap1_mock_view);
    ASSERT_NE(nullptr, mock);
    mock->getDrawingRect(outRect);
    EXPECT_EQ(0, outRect.left);
    EXPECT_EQ(0, outRect.top);
    EXPECT_EQ(mock->getWidth(), outRect.width);
    EXPECT_EQ(mock->getHeight(), outRect.height);
    host->removeView(root);
    delete root;
}

// CTS testGetHandler (L2346-2352): a detached view has no AttachInfo, so
// getHandler() is null. (The attached non-null arm already lives in
// ViewCtsTest.observersAttached.)
TEST_F(ViewTestGap1, getHandler) {
    View v(mCtx);
    EXPECT_EQ(nullptr, v.getHandler());
}

// CTS testInitializeScrollbarsAndFadingEdge (L4418-4438): scrollbars on for
// both XML children; fading edge only for the requiresFadingEdge one (the
// legacy fadingEdge attr is ignored — same empty case in the port's View
// ctor), fadingEdgeLength=20px read back.
TEST_F(ViewTestGap1, initializeScrollbarsAndFadingEdge) {
    View* root = loadLayout(gui_test::R::layout::viewtest_gap1_scrollbars);
    ASSERT_NE(nullptr, root);

    View* sv = root->findViewById(gui_test::R::id::vtgap1_scroll_view);
    ASSERT_NE(nullptr, sv);
    EXPECT_TRUE(sv->isHorizontalScrollBarEnabled());
    EXPECT_TRUE(sv->isVerticalScrollBarEnabled());
    EXPECT_FALSE(sv->isHorizontalFadingEdgeEnabled());
    EXPECT_FALSE(sv->isVerticalFadingEdgeEnabled());

    View* sv2 = root->findViewById(gui_test::R::id::vtgap1_scroll_view_2);
    ASSERT_NE(nullptr, sv2);
    const int fadingEdgeLength = 20;
    EXPECT_TRUE(sv2->isHorizontalScrollBarEnabled());
    EXPECT_TRUE(sv2->isVerticalScrollBarEnabled());
    EXPECT_TRUE(sv2->isHorizontalFadingEdgeEnabled());
    EXPECT_TRUE(sv2->isVerticalFadingEdgeEnabled());
    EXPECT_EQ(fadingEdgeLength, sv2->getHorizontalFadingEdgeLength());
    EXPECT_EQ(fadingEdgeLength, sv2->getVerticalFadingEdgeLength());
    delete root;   // inflated tree self-owned; never attached
}

// CTS testSetOnClickListener (L1878-1892): the CLICKABLE flag is set even
// for a null listener (AOSP View.setOnClickListener flips the flag before
// storing; performClick without a listener still answers false). Adaptation:
// OnClickListener is a std::function typedef in the port, so nullptr is the
// null listener.
TEST_F(ViewTestGap1, setOnClickListener) {
    View v(mCtx);
    EXPECT_FALSE(v.performClick());
    EXPECT_FALSE(v.isClickable());

    v.setOnClickListener(nullptr);
    EXPECT_FALSE(v.performClick());
    EXPECT_TRUE(v.isClickable());

    int clicks = 0;
    v.setOnClickListener([&clicks](View&) { clicks++; return true; });
    EXPECT_TRUE(v.performClick());
    EXPECT_TRUE(v.isClickable());
    EXPECT_EQ(1, clicks);
}

// CTS testOnKeyDownOrUp (L3083-3162). Adaptations: instrumentation
// sendKeySync becomes keynav::sendKeyDown/Up through the private window
// (same pipeline as the ViewCtsTest.keyDownUp port), runOnUiThread becomes
// direct calls + pumpUntilIdle. Arms: (a) plain key hooks fire through
// focus; (b) ENTER on a non-clickable focused view presses nothing;
// (c) ENTER on clickable + listener presses on DOWN, clicks + unpresses on
// UP; (d) DPAD_CENTER repeats (c).
TEST_F(ViewTestGap1, onKeyDownOrUp) {
    Window* host = new Window(&App::getInstance(), 0, 0, -1, -1);
    ProbeKeyHooksView view(mCtx);
    host->addView(&view);
    pumpUntilIdle(200);
    view.setFocusable(true);
    view.requestFocus();
    pumpUntilIdle(100);
    EXPECT_TRUE(view.isFocused());

    // (a) KEYCODE_0: neither key is a confirm key; both hooks still fire.
    nsecs_t downTime = SystemClock::uptimeMillis();
    keynav::sendKeyDown(KeyEvent::KEYCODE_0, downTime, 0, host);
    EXPECT_EQ(1, view.downs);
    keynav::sendKeyUp(KeyEvent::KEYCODE_0, downTime, 0, host);
    EXPECT_EQ(1, view.ups);

    // (b) enabled, not clickable: ENTER reports the hook but never presses.
    view.reset();
    EXPECT_TRUE(view.isEnabled());
    EXPECT_FALSE(view.isClickable());
    EXPECT_FALSE(view.isPressed());
    keynav::sendKeyDown(KeyEvent::KEYCODE_ENTER, downTime, 0, host);
    EXPECT_FALSE(view.isPressed());
    EXPECT_EQ(1, view.downs);

    // (c) clickable + listener: press on DOWN, click + release on UP.
    view.setEnabled(true);
    view.setClickable(true);
    view.reset();
    int clicks = 0;
    view.setOnClickListener([&clicks](View&) { clicks++; return true; });

    EXPECT_FALSE(view.isPressed());
    keynav::sendKeyDown(KeyEvent::KEYCODE_ENTER, downTime, 0, host);
    EXPECT_TRUE(view.isPressed());
    EXPECT_EQ(1, view.downs);
    keynav::sendKeyUp(KeyEvent::KEYCODE_ENTER, downTime, 0, host);
    pumpUntilIdle(200);
    EXPECT_FALSE(view.isPressed());
    EXPECT_EQ(1, view.ups);
    EXPECT_EQ(1, clicks);

    // (d) DPAD_CENTER repeats the press/click shape.
    view.setPressed(false);
    view.reset();
    clicks = 0;

    EXPECT_FALSE(view.isPressed());
    keynav::sendKeyDown(KeyEvent::KEYCODE_DPAD_CENTER, downTime, 0, host);
    EXPECT_TRUE(view.isPressed());
    EXPECT_EQ(1, view.downs);
    keynav::sendKeyUp(KeyEvent::KEYCODE_DPAD_CENTER, downTime, 0, host);
    pumpUntilIdle(200);
    EXPECT_FALSE(view.isPressed());
    EXPECT_EQ(1, view.ups);
    EXPECT_EQ(1, clicks);

    host->removeView(&view);   // borrowed view; detach before teardown
}

// CTS testXYZ (L5340-5356): X/Y/Z compose translation with position:
// X = translationX + left, Y = translationY + top, Z = translationZ +
// elevation. CTS's separate translation round-trip prelude (L5325+) is
// covered by ViewCtsTest.xyzProperties' siblings; this case carries the
// composition oracle only.
TEST_F(ViewTestGap1, xYZ) {
    View v(mCtx);
    const float offset = 10.0f;
    const float start = 15.0f;
    v.setTranslationX(offset);
    v.setLeft((int)start);
    v.setTranslationY(offset);
    v.setTop((int)start);
    v.setTranslationZ(offset);
    v.setElevation(start);

    EXPECT_FLOAT_EQ(offset + start, v.getX());
    EXPECT_FLOAT_EQ(offset + start, v.getY());
    EXPECT_FLOAT_EQ(offset + start, v.getZ());
}

// CTS testSetTransitionVisibility (L5640-5664): setTransitionVisibility
// flips the flag WITHOUT requesting layout from the parent; setVisibility
// does request layout. Adaptation: CTS wires MockView into MockViewParent
// via the package-private setParent; the port's mParent is a plain
// ViewGroup* with no setParent seam, so the spy parent above (the verbatim
// MockViewParent overrides) receives the child through addView instead.
TEST_F(ViewTestGap1, setTransitionVisibility) {
    RequestLayoutSpyParent parent(mCtx);
    View v(mCtx);
    v.setVisibility(View::GONE);
    parent.addView(&v);
    parent.layouts = 0;   // addView itself requests layout; ignore that one

    // setTransitionVisibility shouldn't trigger requestLayout() on the parent
    v.setTransitionVisibility(View::VISIBLE);
    EXPECT_EQ(View::VISIBLE, (int)v.getVisibility());
    EXPECT_EQ(0, parent.layouts);

    // Reset state
    v.setVisibility(View::GONE);
    parent.layouts = 0;

    // setVisibility should trigger requestLayout() on the parent
    v.setVisibility(View::VISIBLE);
    EXPECT_EQ(View::VISIBLE, (int)v.getVisibility());
    EXPECT_GE(parent.layouts, 1);

    parent.removeView(&v);   // borrowed view; detach before teardown
}
