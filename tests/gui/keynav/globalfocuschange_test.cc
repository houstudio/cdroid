/*********************************************************************************
 * Port of AOSP coretests android.view.GlobalFocusChangeTest, with the
 * GlobalFocusChange companion activity (and its focus_listener.xml, a plain
 * two-button row) rebuilt programmatically in a private Window (one AOSP
 * activity == one window). Source of truth:
 * frameworks/base/core/tests/coretests/src/android/view/GlobalFocusChange{,Test}.java
 * res/layout/focus_listener.xml
 *********************************************************************************/
#include <gtest/gtest.h>
#include <cdroid.h>
#include <guienvironment.h>
#include "keysender.h"

using namespace cdroid;

/* GlobalFocusChange: records ViewTreeObserver.OnGlobalFocusChangeListener
   callbacks. */
class GlobalFocusChangeTest : public testing::Test {
protected:
    Window* mActivity;
    LinearLayout* mLayout;
    Button* mLeft;
    Button* mRight;

    View* mOldFocus;
    View* mNewFocus;

    void SetUp() override {
        mOldFocus = mNewFocus = nullptr;
        App& app = App::getInstance();

        /* The activity: a private full-screen window. The harness listener
           removes stray windows after each case. */
        mActivity = new Window(&app, 0, 0, -1, -1);

        /* focus_listener.xml: horizontal row, "left"/"right" buttons. */
        mLayout = new LinearLayout(&app);
        mLayout->setOrientation(LinearLayout::HORIZONTAL);
        mLayout->setLayoutParams(new ViewGroup::LayoutParams(
                ViewGroup::LayoutParams::MATCH_PARENT,
                ViewGroup::LayoutParams::WRAP_CONTENT));

        mLeft = new Button(&app);
        mLeft->setText("left");
        LinearLayout::LayoutParams* leftLp = new LinearLayout::LayoutParams(
                ViewGroup::LayoutParams::WRAP_CONTENT,
                ViewGroup::LayoutParams::WRAP_CONTENT);
        leftLp->rightMargin = 3;
        mLeft->setLayoutParams(leftLp);

        mRight = new Button(&app);
        mRight->setText("right");
        mRight->setLayoutParams(new LinearLayout::LayoutParams(
                ViewGroup::LayoutParams::WRAP_CONTENT,
                ViewGroup::LayoutParams::WRAP_CONTENT));

        mLayout->addView(mLeft);
        mLayout->addView(mRight);

        /* setContentView + first traversal; View::layout takes (l, t, w, h). */
        mActivity->addView(mLayout);
        const int w = mActivity->getWidth() > 0 ? mActivity->getWidth() : 1080;
        const int h = mActivity->getHeight() > 0 ? mActivity->getHeight() : 1920;
        mLayout->measure(MeasureSpec::makeMeasureSpec(w, MeasureSpec::EXACTLY),
                         MeasureSpec::makeMeasureSpec(h, MeasureSpec::AT_MOST));
        mLayout->layout(0, 0, w, mLayout->getMeasuredHeight());
        pumpUntilIdle();

        /* onCreate: register the global focus listener on left's VTO. */
        mLeft->getViewTreeObserver()->addOnGlobalFocusChangeListener(
                ViewTreeObserver::OnGlobalFocusChangeListener(
                        [this](View* oldFocus, View* newFocus) {
                            mOldFocus = oldFocus;
                            mNewFocus = newFocus;
                        }));

        /* AOSP: the freshly launched activity window grants initial focus to
           the first focusable (left). */
        mLeft->requestFocus();
        pumpUntilIdle();
    }

    void TearDown() override {
        /* mActivity.reset() */
        mOldFocus = mNewFocus = nullptr;
    }
};

TEST_F(GlobalFocusChangeTest, testFocusChange) {
    keynav::sendKey(KeyEvent::KEYCODE_DPAD_RIGHT, 0, mActivity);

    EXPECT_FALSE(mLeft->isFocused());
    EXPECT_TRUE(mRight->isFocused());

    EXPECT_EQ(mLeft, mOldFocus);
    EXPECT_EQ(mRight, mNewFocus);
}

namespace {
// TouchUtils.tapView analog: DOWN+UP through the window's dispatchPointerEvent
// (CDROID's touch-mode entry, cdwindow.cc:736).
void tapView(Window* activity, View* view) {
    const int64_t now = SystemClock::uptimeMillis();
    Rect r;
    view->getHitRect(&r);
    const float x = r.centerX();
    const float y = r.centerY();
    MotionEvent* down = MotionEvent::obtain(now, now, MotionEvent::ACTION_DOWN, x, y, 0);
    activity->dispatchPointerEvent(*down);
    delete down;
    MotionEvent* up = MotionEvent::obtain(now, now + 16, MotionEvent::ACTION_UP, x, y, 0);
    activity->dispatchPointerEvent(*up);
    delete up;
    pumpUntilIdle();
}
}  // namespace

/* CTS testEnterTouchMode: tapping the focused view enters touch mode; the
   focus is dropped and no new focus is granted. */
TEST_F(GlobalFocusChangeTest, testEnterTouchMode) {
    ASSERT_TRUE(mLeft->isFocused());

    tapView(mActivity, mLeft);

    EXPECT_EQ(mLeft, mOldFocus);
    EXPECT_EQ(nullptr, mNewFocus);
}

/* CTS testLeaveTouchMode (@FlakyTest upstream): DPAD navigation after a tap
   re-grants focus — the focus-change listener sees old=null, new=left.
   The DPAD press must enter through Window::processKeyEvent (the ViewRoot
   input stage): the leave-touch-mode gate lives there (cdwindow.cc:1381),
   while keynav::sendKey's View-level dispatchKeyEvent path skips it —
   that path is correct for already-focused navigation cases, but this
   case needs the full stage chain, mirroring AOSP instrumentation. */
TEST_F(GlobalFocusChangeTest, testLeaveTouchMode) {
    ASSERT_TRUE(mLeft->isFocused());

    tapView(mActivity, mLeft);
    const int64_t now = SystemClock::uptimeMillis();
    KeyEvent* dpad = KeyEvent::obtain(now, now, KeyEvent::ACTION_DOWN,
            KeyEvent::KEYCODE_DPAD_RIGHT, 0, 0, 0, 0, 0, 0);
    mActivity->processKeyEvent(*dpad);
    delete dpad;
    pumpUntilIdle();

    EXPECT_TRUE(mLeft->isFocused());

    EXPECT_EQ(nullptr, mOldFocus);
    EXPECT_EQ(mLeft, mNewFocus);
}
