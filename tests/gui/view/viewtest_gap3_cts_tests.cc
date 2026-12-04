// Port of AOSP CTS ViewTest true-gap batch 3/4 — the PORTABLE slice of the
// semantic re-audit ledger (/tmp/viewtest-truegap.md; 7 of the 29 PORTABLE
// gaps assigned to this batch). Source:
// cts/tests/tests/view/src/android/view/cts/ViewTest.java.
//
// Conventions mirror tests/gui/view/view_cts_tests.cc (ViewCtsTest) and the
// sibling gap batches: the fixture holds the App context, test names are the
// CTS method minus 'test' with a lowercase first letter, and every deviation
// from the Java original is cited inline. Layout asset:
// tests/gui/assets/layout/viewtest_gap3_scrollview.xml (view_layout.xml
// scroll_view excerpt).
#include <gtest/gtest.h>
#include <cdroid.h>
#include <guienvironment.h>
#include <animation/alphaanimation.h>
#include <drawable/colordrawable.h>
#include <widget/framelayout.h>
#include <widget/linearlayout.h>
#include "R.h"
using namespace cdroid;

namespace {

// Fixed-size content cell (view_cts_tests.cc's FixedSizeView role, local):
// the CTS MockView child answers measure with its exact preset size.
class GapFixedSizeView : public View {
    int mW, mH;
public:
    GapFixedSizeView(Context* c, int w, int h) : View(c), mW(w), mH(h) {}
protected:
    void onMeasure(int ws, int hs) override {
        setMeasuredDimension(View::getDefaultSize(mW, ws),
                             View::getDefaultSize(mH, hs));
    }
};

// CTS MockView for testOnAnimation tracks hasCalledOnSetAlpha. The port's
// onAnimationStart/onAnimationEnd are non-virtual in both trees (see
// view_cts_tests.cc onAnimationHooks), so the end hook rides the Animation
// listener while onSetAlpha (virtual) is observed directly.
class ProbeAlphaView : public View {
public:
    explicit ProbeAlphaView(Context* c) : View(c) {}
    int setAlphaCalls() const { return mSetAlpha; }
protected:
    bool onSetAlpha(int alpha) override {
        mSetAlpha++;
        return View::onSetAlpha(alpha);
    }
private:
    int mSetAlpha = 0;
};

}  // namespace

class ViewTestGap3 : public testing::Test {
protected:
    Context* mCtx = &App::getInstance();
};

// CTS testSetOnLongClickListener (ViewTest.java L2045-2062): the
// LONG_CLICKABLE flag sticks once a listener is set — even a null one — and
// performLongClick only returns true while a live listener handles it.
// Adaptation: MockView.setParent(mMockParent) is a Mockito rig; the port's
// performLongClick is already parentless-safe (view_cts_tests.cc
// performLongClickNoParent).
TEST_F(ViewTestGap3, setOnLongClickListener) {
    View v(mCtx);
    EXPECT_FALSE(v.performLongClick());
    EXPECT_FALSE(v.isLongClickable());

    // AOSP setOnLongClickListener arms the flag BEFORE storing the listener,
    // so even a null listener leaves the view long-clickable.
    v.setOnLongClickListener(nullptr);
    EXPECT_FALSE(v.performLongClick());
    EXPECT_TRUE(v.isLongClickable());

    int longClicks = 0;
    v.setOnLongClickListener([&longClicks](View&) { longClicks++; return true; });
    EXPECT_TRUE(v.performLongClick());
    EXPECT_TRUE(v.isLongClickable());
    EXPECT_EQ(1, longClicks);
}

// CTS testGetWindowVisibility (L2312-2322): detached -> GONE (the mAttachInfo
// null branch); attached -> VISIBLE. The attached arm also lives in
// view_cts_tests.cc windowVisibility; this case carries the detached oracle.
TEST_F(ViewTestGap3, getWindowVisibility) {
    View detached(mCtx);
    EXPECT_EQ(View::GONE, detached.getWindowVisibility());

    Window* host = new Window(&App::getInstance(), 0, 0, -1, -1);
    View v(mCtx);
    host->addView(&v);
    pumpUntilIdle(100);
    EXPECT_EQ(View::VISIBLE, v.getWindowVisibility());
    host->removeView(&v);
}

// CTS testOnAnimation (L338-355): after startAnimation the start hook fires,
// and once the duration elapses onSetAlpha and the end hook have fired.
// Adaptations: the 2000ms CTS duration is shortened to 400ms (identical
// semantics — PollingCheck waits duration + delta — at a suite-friendly
// budget); the hook flags ride the Animation listener + a virtual onSetAlpha
// probe. UAF note from view_cts_tests.cc onAnimationHooks applies: the View
// owns mCurrentAnimation and frees it at end, so only the counters are
// touched afterwards.
TEST_F(ViewTestGap3, onAnimation) {
    Window* host = new Window(&App::getInstance(), 0, 0, -1, -1);
    ProbeAlphaView v(mCtx);
    host->addView(&v);
    pumpUntilIdle(200);

    int starts = 0, ends = 0;
    auto* anim = new AlphaAnimation(0.0f, 1.0f);
    anim->setDuration(400);
    Animation::AnimationListener listener;
    listener.onAnimationStart = [&starts](Animation&) { starts++; };
    listener.onAnimationEnd = [&ends](Animation&) { ends++; };
    anim->setAnimationListener(listener);
    v.startAnimation(anim);
    pumpUntilIdle(200);
    EXPECT_GE(starts, 1);
    // "check whether it has ended after duration, and alpha changed during
    // this time" — onSetAlpha fires from draw()'s legacy-animation alpha leg.
    pumpUntil([&]() { return ends >= 1 && v.setAlphaCalls() >= 1; }, 3000);
    EXPECT_GE(ends, 1);
    EXPECT_GE(v.setAlphaCalls(), 1);
    host->removeView(&v);
    pumpUntilIdle(100);
}

// CTS testScrollbarStyle (L4317-4353): INSET scrollbar styles fold the
// scrollbar size into right/bottom padding; OVERLAY styles leave it alone.
// Adaptations: the view is the scroll_view XML excerpt (android:scrollbars
// arms initializeScrollbars in the ctor, exactly the CTS rig); the CTS
// BitmapDrawable backdrop is a ColorDrawable (no Bitmap class in the port);
// @UiThreadTest means no window attach is required for the padding math.
TEST_F(ViewTestGap3, scrollbarStyle) {
    // the CTS mActivity.findViewById(R.id.scroll_view): the XML excerpt arms
    // android:scrollbars, so the ctor's initializeScrollbars produces the
    // scrollbar drawable the widths read through.
    View* root = LayoutInflater::from(mCtx)->inflate(
            gui_test::R::layout::viewtest_gap3_scrollview, nullptr, false);
    ASSERT_NE(nullptr, root);
    View* v = root->findViewById(gui_test::R::id::vtgap3_scroll_view);
    ASSERT_NE(nullptr, v);
    v->setBackground(new ColorDrawable(0xFF00FF00));
    v->setHorizontalFadingEdgeEnabled(true);
    v->setVerticalFadingEdgeEnabled(true);

    EXPECT_TRUE(v->isHorizontalScrollBarEnabled());
    EXPECT_TRUE(v->isVerticalScrollBarEnabled());
    const int verticalScrollBarWidth = v->getVerticalScrollbarWidth();
    const int horizontalScrollBarHeight = v->getHorizontalScrollbarHeight();
    EXPECT_GT(verticalScrollBarWidth, 0);
    EXPECT_GT(horizontalScrollBarHeight, 0);
    EXPECT_EQ(0, v->getPaddingRight());
    EXPECT_EQ(0, v->getPaddingBottom());

    v->setScrollBarStyle(View::SCROLLBARS_INSIDE_INSET);
    EXPECT_EQ(View::SCROLLBARS_INSIDE_INSET, v->getScrollBarStyle());
    EXPECT_EQ(verticalScrollBarWidth, v->getPaddingRight());
    EXPECT_EQ(horizontalScrollBarHeight, v->getPaddingBottom());

    v->setScrollBarStyle(View::SCROLLBARS_OUTSIDE_OVERLAY);
    EXPECT_EQ(View::SCROLLBARS_OUTSIDE_OVERLAY, v->getScrollBarStyle());
    EXPECT_EQ(0, v->getPaddingRight());
    EXPECT_EQ(0, v->getPaddingBottom());

    v->setScrollBarStyle(View::SCROLLBARS_OUTSIDE_INSET);
    EXPECT_EQ(View::SCROLLBARS_OUTSIDE_INSET, v->getScrollBarStyle());
    EXPECT_EQ(verticalScrollBarWidth, v->getPaddingRight());
    EXPECT_EQ(horizontalScrollBarHeight, v->getPaddingBottom());

    delete root;   // inflated tree self-owned; never attached
}

// CTS testAddRemoveAffectsWrapContentLayout (L3163-3206): a wrap-content
// parent's width follows its child across add/remove, one layout pass later.
// Adaptations: the activity's viewlayout_root becomes the shared host Window;
// CTS's plain ViewGroup.LayoutParams are expressed with each container's own
// params type (the port's measure paths downcast unconditionally, where
// Java's erasure accepted the base type); the CountDownLatch-per-pass rig is
// pumpUntilIdle + direct bounds asserts (checkBounds).
TEST_F(ViewTestGap3, addRemoveAffectsWrapContentLayout) {
    const int childWidth = 100;
    const int childHeight = 200;
    const int parentHeight = 400;
    Window* host = new Window(&App::getInstance(), 0, 0, -1, -1);
    LinearLayout* parent = new LinearLayout(mCtx);
    parent->setLayoutParams(new FrameLayout::LayoutParams(
            LayoutParams::WRAP_CONTENT, parentHeight));
    GapFixedSizeView* child = new GapFixedSizeView(mCtx, childWidth, childHeight);
    child->setBackgroundColor(0xFF00FF00);
    child->setLayoutParams(new LinearLayout::LayoutParams(childWidth, childHeight));

    host->addView(parent);
    pumpUntilIdle(300);
    EXPECT_EQ(0, parent->getLeft());
    EXPECT_EQ(0, parent->getTop());
    EXPECT_EQ(0, parent->getWidth());
    EXPECT_EQ(parentHeight, parent->getHeight());

    parent->addView(child);
    pumpUntilIdle(300);
    EXPECT_EQ(0, parent->getLeft());
    EXPECT_EQ(0, parent->getTop());
    EXPECT_EQ(childWidth, parent->getWidth());
    EXPECT_EQ(parentHeight, parent->getHeight());

    parent->removeView(child);
    pumpUntilIdle(300);
    EXPECT_EQ(0, parent->getLeft());
    EXPECT_EQ(0, parent->getTop());
    EXPECT_EQ(0, parent->getWidth());
    EXPECT_EQ(parentHeight, parent->getHeight());

    delete child;               // borrowed by the tree, never owned
    host->removeView(parent);
    delete parent;
}

// CTS testGetGlobalVisibleRect (L1034-1074): attached rect matches the
// parent's origin and the view's size; zero width / negative height collapse
// the rect to invisible (getChildMeasureSpec leaves an unknown negative
// dimension at EXACTLY 0); a display-half size reads back exactly.
// Adaptation: viewlayout_root becomes a FrameLayout under the host Window;
// Display.getWidth/Height() become the host window's laid-out size.
TEST_F(ViewTestGap3, getGlobalVisibleRect) {
    Window* host = new Window(&App::getInstance(), 0, 0, -1, -1);
    FrameLayout viewGroup(mCtx);
    View view(mCtx);
    viewGroup.addView(&view);
    host->addView(&viewGroup);
    pumpUntilIdle(200);

    Rect rect;
    Rect rcParent;
    EXPECT_TRUE(viewGroup.getGlobalVisibleRect(rcParent, nullptr));
    EXPECT_TRUE(view.getGlobalVisibleRect(rect, nullptr));
    EXPECT_EQ(rcParent.left, rect.left);
    EXPECT_EQ(rcParent.top, rect.top);
    EXPECT_EQ(rect.left + view.getWidth(), rect.right());
    EXPECT_EQ(rect.top + view.getHeight(), rect.bottom());

    // width is 0
    view.setLayoutParams(new FrameLayout::LayoutParams(0, 300));
    pumpUntilIdle(200);
    EXPECT_FALSE(view.getGlobalVisibleRect(rect, nullptr));

    // height is -10
    view.setLayoutParams(new FrameLayout::LayoutParams(200, -10));
    pumpUntilIdle(200);
    EXPECT_FALSE(view.getGlobalVisibleRect(rect, nullptr));

    const int halfWidth = host->getWidth() / 2;
    const int halfHeight = host->getHeight() / 2;
    view.setLayoutParams(new FrameLayout::LayoutParams(halfWidth, halfHeight));
    pumpUntilIdle(300);
    EXPECT_TRUE(view.getGlobalVisibleRect(rect, nullptr));
    EXPECT_EQ(rcParent.left, rect.left);
    EXPECT_EQ(rcParent.top, rect.top);
    EXPECT_EQ(rect.left + halfWidth, rect.right());
    EXPECT_EQ(rect.top + halfHeight, rect.bottom());

    viewGroup.removeView(&view);
    host->removeView(&viewGroup);
}

// CTS testTransformMatrixToLocal (L5504-5531): composing view1's global
// transform with view2's local transform yields the delta between the two —
// view1 sits 10px above view2, so the composed translateY is -10.
// Adaptations: the transform_matrix_view XML pair becomes a manual two-child
// tree laid out 10px apart (the port's layout() takes l, t, W, H); Matrix
// .getValues()[5] (translate Y) reads Cairo::Matrix::y0; the not-null
// initialMatrix oracle is the identity check (getMatrix returns a reference,
// never null).
TEST_F(ViewTestGap3, transformMatrixToLocal) {
    Window* host = new Window(&App::getInstance(), 0, 0, -1, -1);
    ViewGroup container(mCtx);
    View view1(mCtx);
    View view2(mCtx);
    container.addView(&view1);
    container.addView(&view2);
    host->addView(&container);
    pumpUntilIdle(200);
    EXPECT_TRUE(view1.hasIdentityMatrix());

    // view1 at (0,0); view2 10px below it.
    view1.layout(0, 0, 100, 40);
    view2.layout(0, 10, 100, 50);

    Matrix globalMatrix = view1.getMatrix();   // copy of the initial matrix
    view1.transformMatrixToGlobal(globalMatrix);
    const float globalY = globalMatrix.y0;
    view2.transformMatrixToLocal(globalMatrix);
    const float localY = globalMatrix.y0;
    EXPECT_NE(globalY, localY);                // "Matrix should be changed"
    // "The first view should be 10px above the second view"
    EXPECT_NEAR(-10.f, localY, 0.001f);

    container.removeView(&view1);
    container.removeView(&view2);
    host->removeView(&container);
}
