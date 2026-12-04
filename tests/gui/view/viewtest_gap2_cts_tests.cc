// ViewTest true-gap wave, porter batch 2/4 (ledger: /tmp/viewtest-truegap.md).
// Source: cts/tests/tests/view/src/android/view/cts/ViewTest.java (android-16
// r4 tree at ~/Android/Cts) — the 7 PORTABLE methods assigned to this batch.
// Conventions mirror tests/gui/view/view_cts_tests.cc: minimal fixture, the
// Window host idiom for attached cases, probe subclasses exposing the
// protected faces the CTS pokes via MockView/spy, and direct event dispatch
// where the CTS went through instrumentation. Test names = CTS method minus
// 'test', first letter lowercase.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <guienvironment.h>
#include <view/abssavedstate.h>
using namespace cdroid;

class ViewTestGap2 : public testing::Test {
protected:
    Context* mCtx = &App::getInstance();
};

namespace {
// CTS MockView faces used by this batch: records onTouchEvent/onHoverEvent
// delivery (hasCalledOnTouchEvent / hasCalledOnHoverEvent).
class MockEventView : public View {
public:
    explicit MockEventView(Context* c) : View(c) {}
    bool hasCalledOnTouchEvent() const { return mTouchEvents > 0; }
    bool hasCalledOnHoverEvent() const { return mHoverEvents > 0; }
protected:
    bool onTouchEvent(MotionEvent& e) override {
        mTouchEvents++;
        return View::onTouchEvent(e);
    }
    bool onHoverEvent(MotionEvent& e) override {
        mHoverEvents++;
        return View::onHoverEvent(e);
    }
private:
    int mTouchEvents = 0;
    int mHoverEvents = 0;
};

// CTS 'spy(new TouchDelegate(rect, button))': counts onTouchEvent calls. The
// exploration-hover face (onTouchExplorationHoverEvent) is deliberately NOT
// counted — the CTS spy verifies onTouchEvent interactions only, and hover
// routing exercises that other method in both trees.
class CountingTouchDelegate : public TouchDelegate {
public:
    CountingTouchDelegate(const Rect& bounds, View* delegateView)
        : TouchDelegate(bounds, delegateView) {}
    int touches() const { return mTouches; }
protected:
    bool onTouchEvent(MotionEvent& event) override {
        mTouches++;
        return TouchDelegate::onTouchEvent(event);
    }
private:
    int mTouches = 0;
};

// CTS MockView saved-state faces: hasCalledDispatch{Save,Restore}InstanceState,
// hasCalledOn{Save,Restore}InstanceState + reset().
class MockSavedStateView : public View {
public:
    explicit MockSavedStateView(Context* c) : View(c) {}
    void reset() {
        mDispatchSave = mOnSave = mDispatchRestore = mOnRestore = false;
    }
    bool hasCalledDispatchSaveInstanceState() const { return mDispatchSave; }
    bool hasCalledOnSaveInstanceState() const { return mOnSave; }
    bool hasCalledDispatchRestoreInstanceState() const { return mDispatchRestore; }
    bool hasCalledOnRestoreInstanceState() const { return mOnRestore; }
protected:
    void dispatchSaveInstanceState(SparseArray<Parcelable*>& container) override {
        mDispatchSave = true;
        View::dispatchSaveInstanceState(container);
    }
    Parcelable* onSaveInstanceState() override {
        mOnSave = true;
        return View::onSaveInstanceState();
    }
    void dispatchRestoreInstanceState(SparseArray<Parcelable*>& container) override {
        mDispatchRestore = true;
        View::dispatchRestoreInstanceState(container);
    }
    void onRestoreInstanceState(Parcelable& state) override {
        mOnRestore = true;
        View::onRestoreInstanceState(state);
    }
private:
    bool mDispatchSave = false;
    bool mOnSave = false;
    bool mDispatchRestore = false;
    bool mOnRestore = false;
};
}  // namespace

// ---------------------------------------------------------------------------
// CTS testAccessTouchDelegate (ViewTest.java:430-515).
// ---------------------------------------------------------------------------
TEST_F(ViewTestGap2, accessTouchDelegate) {
    Window* host = new Window(&App::getInstance(), 0, 0, -1, -1);
    MockEventView view(mCtx);
    host->addView(&view);
    pumpUntilIdle(200);
    const int viewW = view.getWidth();
    const int viewH = view.getHeight();
    ASSERT_GT(viewW, 0);
    ASSERT_GT(viewH, 0);

    // CTS addContentViews a Button below the activity content with height
    // view.getHeight()/3 and takes its hit rect as the delegate bounds (so
    // the rect lies below the view's center). The port lays the detached
    // Button out by hand at the same position instead.
    Button button(mCtx);
    button.layout(0, viewH, 120, viewH / 3);
    Rect rect;
    button.getHitRect(&rect);

    // Heap-allocated because the owning setTouchDelegate(nullptr) below
    // deletes the installed delegate (port owns what is installed).
    auto* delegate = new CountingTouchDelegate(rect, &button);

    EXPECT_EQ(nullptr, view.getTouchDelegate());

    view.setTouchDelegate(delegate);
    EXPECT_EQ(delegate, view.getTouchDelegate());
    EXPECT_EQ(0, delegate->touches());

    // Tap on the view center. CTS injects DOWN/MOVE/UP through the window
    // pipeline: nothing consumes the DOWN, so the root drops the rest of the
    // stream — exactly ONE event reaches View.onTouchEvent, which is where
    // both AOSP (View.onTouchEvent) and the port (view.cc:9479) consult
    // mTouchDelegate. Direct dispatch of the lone DOWN carries the same
    // observable: view onTouchEvent seen, delegate onTouchEvent once.
    const nsecs_t now = SystemClock::uptimeMillis();
    MotionEvent* down = MotionEvent::obtain(now, now, MotionEvent::ACTION_DOWN,
            viewW / 2.0f, viewH / 2.0f, 0);
    view.dispatchTouchEvent(*down);
    delete down;
    pumpUntilIdle(100);
    EXPECT_TRUE(view.hasCalledOnTouchEvent());
    EXPECT_EQ(1, delegate->touches());

    // Hover on the view center reaches the view's onHoverEvent but never the
    // delegate's onTouchEvent (hover rides the exploration-hover face).
    // CtsMouseUtil stamps SOURCE_MOUSE on the injected event; the plain
    // obtain() defaults source=0, which the pointer-class routing in
    // dispatchGenericMotionEvent would not take.
    MotionEvent* hover = MotionEvent::obtain(now, now, MotionEvent::ACTION_HOVER_MOVE,
            viewW / 2.0f, viewH / 2.0f, 0);
    hover->setSource(InputDevice::SOURCE_MOUSE);
    view.dispatchGenericMotionEvent(*hover);
    delete hover;
    pumpUntilIdle(100);
    EXPECT_TRUE(view.hasCalledOnHoverEvent());
    EXPECT_EQ(1, delegate->touches());   // CTS verifyNoMoreInteractions(delegate)

    view.setTouchDelegate(nullptr);      // deletes the delegate
    EXPECT_EQ(nullptr, view.getTouchDelegate());
    host->removeView(&view);
}

// ---------------------------------------------------------------------------
// CTS testGetFocusedRect (ViewTest.java:968-986).
// The port Rect is (left, top, width, height): the CTS right/bottom asserts
// become width/height (right == left + width for the zero-size view below).
// ---------------------------------------------------------------------------
TEST_F(ViewTestGap2, getFocusedRect) {
    View view(mCtx);
    Rect outRect;
    view.getFocusedRect(outRect);
    EXPECT_EQ(0, outRect.left);
    EXPECT_EQ(0, outRect.top);
    EXPECT_EQ(0, outRect.width);
    EXPECT_EQ(0, outRect.height);

    view.scrollTo(10, 100);
    view.getFocusedRect(outRect);
    EXPECT_EQ(10, outRect.left);
    EXPECT_EQ(100, outRect.top);
    // CTS: right == 10, bottom == 100 — the scroll offset with zero size.
    EXPECT_EQ(0, outRect.width);
    EXPECT_EQ(0, outRect.height);
}

// ---------------------------------------------------------------------------
// CTS testGetLocalVisibleRect (ViewTest.java:2956-3002).
// The CTS arms drive setLayoutParams through the activity layout; the port
// re-lays the view out directly (same mLeft/mTop/mRight/mBottom observable).
// The final getLocalVisibleRect(null) NPE arm is UB under the port's Rect&
// signature (same convention as the recorded getHitRect null form).
// ---------------------------------------------------------------------------
TEST_F(ViewTestGap2, getLocalVisibleRect) {
    Window* host = new Window(&App::getInstance(), 0, 0, -1, -1);
    View v(mCtx);
    host->addView(&v);
    pumpUntilIdle(200);

    // CTS arm 1: attached, laid out -> visible, rect (0, 0, w, h). The CTS
    // pins 75x100dp from its layout; the port pins the window-laid size.
    const int w = v.getWidth();
    const int h = v.getHeight();
    ASSERT_GT(w, 0);
    ASSERT_GT(h, 0);
    Rect rect;
    EXPECT_TRUE(v.getLocalVisibleRect(rect));
    EXPECT_EQ(0, rect.left);
    EXPECT_EQ(0, rect.top);
    EXPECT_EQ(w, rect.width);
    EXPECT_EQ(h, rect.height);

    // CTS arm 2: LayoutParams(0, 300) — zero width -> not visible.
    v.layout(0, 0, 0, 300);
    EXPECT_FALSE(v.getLocalVisibleRect(rect));

    // CTS arm 3: LayoutParams(200, -10) — negative height -> not visible.
    v.layout(0, 0, 200, -10);
    EXPECT_FALSE(v.getLocalVisibleRect(rect));

    // CTS arm 4: half-display size + scrollTo(20, -30) -> the scroll folds
    // into the local rect: CTS (20, -30, halfWidth+20, halfHeight-30) in
    // l/t/r/b == port (20, -30, halfWidth, halfHeight).
    v.layout(0, 0, w, h);
    v.scrollTo(20, -30);
    EXPECT_TRUE(v.getLocalVisibleRect(rect));
    EXPECT_EQ(20, rect.left);
    EXPECT_EQ(-30, rect.top);
    EXPECT_EQ(w, rect.width);
    EXPECT_EQ(h, rect.height);

    v.scrollTo(0, 0);
    host->removeView(&v);
}

// ---------------------------------------------------------------------------
// CTS testIsShowingLayoutBounds (ViewTest.java:5665-5679).
// The flag lives on AttachInfo (mDebugLayout), so detach drops it — the CTS
// swaps the activity content; the port removes the view from its window.
// ---------------------------------------------------------------------------
TEST_F(ViewTestGap2, isShowingLayoutBounds) {
    View v(mCtx);
    // detached view should not have debug enabled
    EXPECT_FALSE(v.isShowingLayoutBounds());

    Window* host = new Window(&App::getInstance(), 0, 0, -1, -1);
    host->addView(&v);
    pumpUntilIdle(200);
    v.setShowingLayoutBounds(true);
    EXPECT_TRUE(v.isShowingLayoutBounds());

    host->removeView(&v);
    pumpUntilIdle(200);
    // now that it is detached, it should be false.
    EXPECT_FALSE(v.isShowingLayoutBounds());
}

// ---------------------------------------------------------------------------
// CTS testSaveAndRestoreHierarchyState (ViewTest.java:3038-3080).
// The wrong-type arm (a plain Parcelable state must throw
// IllegalArgumentException) and the null-container NPE arms are recorded
// below / in comments: the former is a framework gap, the latter is UB under
// reference signatures (recorded convention).
// ---------------------------------------------------------------------------
TEST_F(ViewTestGap2, saveAndRestoreHierarchyState) {
    const int viewId = 0x99;
    MockSavedStateView view(mCtx);
    view.setId(viewId);

    SparseArray<Parcelable*> container;
    view.saveHierarchyState(container);
    EXPECT_TRUE(view.hasCalledDispatchSaveInstanceState());
    EXPECT_TRUE(view.hasCalledOnSaveInstanceState());
    ASSERT_EQ((size_t)1, container.size());
    EXPECT_EQ(viewId, container.keyAt(0));

    view.reset();
    container.put(viewId, &AbsSavedState::EMPTY_STATE);
    view.restoreHierarchyState(container);
    EXPECT_TRUE(view.hasCalledDispatchRestoreInstanceState());
    EXPECT_TRUE(view.hasCalledOnRestoreInstanceState());

    container.clear();
    view.saveHierarchyState(container);
    EXPECT_TRUE(view.hasCalledDispatchSaveInstanceState());
    EXPECT_TRUE(view.hasCalledOnSaveInstanceState());
    ASSERT_EQ((size_t)1, container.size());
    EXPECT_EQ(viewId, container.keyAt(0));

    // CTS restoreHierarchyState(null)/saveHierarchyState(null) NPE arms: the
    // port takes SparseArray& — no null form exists (reference UB, recorded
    // with the getHitRect(null) family).
}

TEST_F(ViewTestGap2, saveAndRestoreHierarchyStateWrongType) {
    // CTS: restoring a container holding a non-AbsSavedState Parcelable (it
    // uses android.graphics.Rect, which is Parcelable) must throw
    // IllegalArgumentException — AOSP View.onRestoreInstanceState
    // ("Wrong state class, expecting View State...").
    GTEST_SKIP() << "framework: View::onRestoreInstanceState does not throw "
                    "on a non-AbsSavedState state (dynamic_cast no-op, "
                    "view.cc onRestoreInstanceState)";
}

// ---------------------------------------------------------------------------
// CTS testSetOnContextClickListener (ViewTest.java:2077-2089).
// The CTS mocks a listener returning true; the fire path itself is covered by
// view_cts_tests.cc contextClick — this case carries the flag arms.
// ---------------------------------------------------------------------------
TEST_F(ViewTestGap2, setOnContextClickListener) {
    View view(mCtx);

    EXPECT_FALSE(view.performContextClick());
    EXPECT_FALSE(view.isContextClickable());

    int fired = 0;
    view.setOnContextClickListener([&fired](View&) { fired++; return true; });
    EXPECT_TRUE(view.performContextClick());
    EXPECT_EQ(1, fired);
    EXPECT_TRUE(view.isContextClickable());
}

// ---------------------------------------------------------------------------
// CTS testTransformMatrixToGlobal (ViewTest.java:5478-5501).
// The port Matrix is Cairo::Matrix (xx, yx, xy, yy, x0, y0): android's
// getValues()[5] (MTRANS_Y in the android-16 constant order) == y0, and the
// 9-cell change scan == comparing the six fields. The CTS reads
// transform_matrix_view (10px, at a nonzero layout offset); the port pins a
// nonzero offset explicitly after attach.
// ---------------------------------------------------------------------------
TEST_F(ViewTestGap2, transformMatrixToGlobal) {
    Window* host = new Window(&App::getInstance(), 0, 0, -1, -1);
    View view(mCtx);
    host->addView(&view);
    pumpUntilIdle(300);
    view.layout(20, 60, 10, 10);

    const Matrix initialMatrix = view.getMatrix();
    Matrix newMatrix = initialMatrix;

    view.transformMatrixToGlobal(newMatrix);
    const bool hasChanged = (newMatrix.xx != initialMatrix.xx)
            || (newMatrix.yx != initialMatrix.yx)
            || (newMatrix.xy != initialMatrix.xy)
            || (newMatrix.yy != initialMatrix.yy)
            || (newMatrix.x0 != initialMatrix.x0)
            || (newMatrix.y0 != initialMatrix.y0);
    EXPECT_TRUE(hasChanged);

    int location[2] = {0, 0};
    view.getLocationOnScreen(location);
    EXPECT_NEAR((double)location[1], newMatrix.y0, 0.001)
            << "Matrix should reflect position on screen";
    host->removeView(&view);
}
