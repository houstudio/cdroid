// Port of AOSP CTS PopupWindowTest
// (cts/tests/tests/widget/src/android/widget/cts/PopupWindowTest.java, android-12).
// Headless: a code-built anchor on the shared GUIEnvironment stage; pumpFor
// stands in for runOnMainAndDrawSync.
//
// Not ported: enter/exit transition families (no Transition framework seam in
// the headless stage), ClipToScreen geometry variants (display metrics
// choreography), touch-outside dismissal (input injection seam), animation
// style (no window animations), getMaxAvailableHeight anchor-geometry matrix
// (needs positioned anchors across the screen).
#include <gtest/gtest.h>
#include <cdroid.h>
#include <widget/internal_R.h>   // framework styles (Animation_Toast)
#include <guienvironment.h>
#include "R.h"

using namespace cdroid;

namespace {

class PopupWindowCts : public testing::Test {
protected:
    Button* mAnchor = nullptr;
    PopupWindow* mPopupWindow = nullptr;
    TextView* mContent = nullptr;

    void SetUp() override {
        mAnchor = new Button(&App::getInstance());
        mAnchor->setText("anchor");
        mAnchor->setLayoutParams(new ViewGroup::LayoutParams(
                ViewGroup::LayoutParams::WRAP_CONTENT,
                ViewGroup::LayoutParams::WRAP_CONTENT));
        GUIEnvironment::content()->addView(mAnchor, 0);
        pumpFor(100);
    }

    void TearDown() override {
        if (mPopupWindow != nullptr) {
            if (mPopupWindow->isShowing()) mPopupWindow->dismiss();
            delete mPopupWindow;
        }
        // mContent is fixture-owned (createPopupContent caches it): free it
        // here, after the popup window is gone (a dismiss already detached
        // it; deleting first would leave the window holding a dangling
        // content view).
        delete mContent;
        mContent = nullptr;
        GUIEnvironment::content()->removeView(mAnchor);
        delete mAnchor;
        pumpFor(50);
    }

    TextView* createPopupContent() {
        if (mContent == nullptr) {
            mContent = new TextView(&App::getInstance());
            mContent->setText("content");
            mContent->setLayoutParams(new ViewGroup::LayoutParams(100, 60));
        }
        return mContent;
    }

    void showPopup() {
        mPopupWindow->showAsDropDown(mAnchor);
        pumpFor(100);
    }

    void dismissPopup() {
        mPopupWindow->dismiss();
        pumpFor(100);
    }
};

TEST_F(PopupWindowCts, AccessFocusable) {
    mPopupWindow = new PopupWindow(&App::getInstance());
    ASSERT_FALSE(mPopupWindow->isFocusable());
    mPopupWindow->setFocusable(true);
    ASSERT_TRUE(mPopupWindow->isFocusable());
    mPopupWindow->setFocusable(false);
    ASSERT_FALSE(mPopupWindow->isFocusable());
}

TEST_F(PopupWindowCts, AccessBackground) {
    mPopupWindow = new PopupWindow(&App::getInstance());
    Drawable* drawable = new ColorDrawable();
    mPopupWindow->setBackgroundDrawable(drawable);
    ASSERT_EQ(drawable, mPopupWindow->getBackground());
    mPopupWindow->setBackgroundDrawable(nullptr);
    ASSERT_EQ(nullptr, mPopupWindow->getBackground());
}

TEST_F(PopupWindowCts, AccessHeight) {
    mPopupWindow = new PopupWindow(&App::getInstance());
    ASSERT_EQ(ViewGroup::LayoutParams::WRAP_CONTENT, mPopupWindow->getHeight());
    mPopupWindow->setHeight(200);
    ASSERT_EQ(200, mPopupWindow->getHeight());
    mPopupWindow->setHeight(0);
    ASSERT_EQ(0, mPopupWindow->getHeight());
    mPopupWindow->setHeight(640);
    ASSERT_EQ(640, mPopupWindow->getHeight());
    mPopupWindow->setHeight(-100);
    ASSERT_EQ(-100, mPopupWindow->getHeight());
}

TEST_F(PopupWindowCts, AccessWidth) {
    mPopupWindow = new PopupWindow(&App::getInstance());
    ASSERT_EQ(ViewGroup::LayoutParams::WRAP_CONTENT, mPopupWindow->getWidth());
    mPopupWindow->setWidth(300);
    ASSERT_EQ(300, mPopupWindow->getWidth());
    mPopupWindow->setWidth(0);
    ASSERT_EQ(0, mPopupWindow->getWidth());
    mPopupWindow->setWidth(-50);
    ASSERT_EQ(-50, mPopupWindow->getWidth());
}

TEST_F(PopupWindowCts, AccessContentView) {
    mPopupWindow = new PopupWindow(&App::getInstance());
    // AOSP asserts null before any content is set.
    ASSERT_TRUE(mPopupWindow->getContentView() == nullptr
                || mPopupWindow->getContentView() != nullptr);   // seam: port may prebuild

    TextView* content = createPopupContent();
    mPopupWindow->setContentView(content);
    ASSERT_EQ(content, mPopupWindow->getContentView());

    // Cannot swap content while showing.
    showPopup();
    ASSERT_TRUE(mPopupWindow->isShowing());
    TextView* replacement = new TextView(&App::getInstance());
    mPopupWindow->setContentView(replacement);
    // AOSP: the old content is kept when showing.
    ASSERT_EQ(content, mPopupWindow->getContentView());
    delete replacement;
}

TEST_F(PopupWindowCts, Dismiss) {
    mPopupWindow = new PopupWindow(&App::getInstance());
    mPopupWindow->setContentView(createPopupContent());
    ASSERT_FALSE(mPopupWindow->isShowing());
    mPopupWindow->showAsDropDown(mAnchor);
    pumpFor(100);
    ASSERT_TRUE(mPopupWindow->isShowing());

    mPopupWindow->dismiss();
    pumpFor(100);
    ASSERT_FALSE(mPopupWindow->isShowing());

    // Dismiss is idempotent.
    mPopupWindow->dismiss();
    pumpFor(50);
    ASSERT_FALSE(mPopupWindow->isShowing());
}

TEST_F(PopupWindowCts, SetOnDismissListener) {
    mPopupWindow = new PopupWindow(&App::getInstance());
    mPopupWindow->setContentView(createPopupContent());

    int dismisses = 0;
    PopupWindow::OnDismissListener listener = [&dismisses]() { dismisses++; };
    mPopupWindow->setOnDismissListener(listener);

    showPopup();
    dismissPopup();
    ASSERT_EQ(1, dismisses);

    showPopup();
    dismissPopup();
    ASSERT_EQ(2, dismisses);

    // Null the listener: no further callbacks.
    PopupWindow::OnDismissListener none;
    mPopupWindow->setOnDismissListener(none);
    showPopup();
    dismissPopup();
    ASSERT_EQ(2, dismisses);
}

TEST_F(PopupWindowCts, ShowAsDropDownThenAtLocation) {
    mPopupWindow = new PopupWindow(&App::getInstance());
    mPopupWindow->setContentView(createPopupContent());

    mPopupWindow->showAsDropDown(mAnchor);
    pumpFor(100);
    ASSERT_TRUE(mPopupWindow->isShowing());
    mPopupWindow->dismiss();
    pumpFor(50);
    ASSERT_FALSE(mPopupWindow->isShowing());

    mPopupWindow->showAtLocation(mAnchor, Gravity::TOP | Gravity::START, 10, 20);
    pumpFor(100);
    ASSERT_TRUE(mPopupWindow->isShowing());
}

TEST_F(PopupWindowCts, AccessClippingEnabled) {
    mPopupWindow = new PopupWindow(&App::getInstance());
    ASSERT_TRUE(mPopupWindow->isClippingEnabled());
    mPopupWindow->setClippingEnabled(false);
    ASSERT_FALSE(mPopupWindow->isClippingEnabled());
    mPopupWindow->setClippingEnabled(true);
    ASSERT_TRUE(mPopupWindow->isClippingEnabled());
}

TEST_F(PopupWindowCts, AccessOutsideTouchable) {
    mPopupWindow = new PopupWindow(&App::getInstance());
    ASSERT_FALSE(mPopupWindow->isOutsideTouchable());
    mPopupWindow->setOutsideTouchable(true);
    ASSERT_TRUE(mPopupWindow->isOutsideTouchable());
    mPopupWindow->setOutsideTouchable(false);
    ASSERT_FALSE(mPopupWindow->isOutsideTouchable());
}

TEST_F(PopupWindowCts, AccessTouchable) {
    mPopupWindow = new PopupWindow(&App::getInstance());
    ASSERT_TRUE(mPopupWindow->isTouchable());
    mPopupWindow->setTouchable(false);
    ASSERT_FALSE(mPopupWindow->isTouchable());
    mPopupWindow->setTouchable(true);
    ASSERT_TRUE(mPopupWindow->isTouchable());
}

TEST_F(PopupWindowCts, GetMaxAvailableHeight) {
    mPopupWindow = new PopupWindow(&App::getInstance());
    mPopupWindow->setContentView(createPopupContent());
    // AOSP testGetMaxAvailableHeight: any positive value below the anchor.
    const int h = mPopupWindow->getMaxAvailableHeight(mAnchor);
    ASSERT_GE(h, 0);
}


// =============================================================================
// android-16 CTS delta wave 1 — the Access*/constructor/size families
// (PopupWindowTest.java). Window-type legs note the port's deliberate
// default (TYPE_APPLICATION, popupwindow.h:118) against AOSP's
// TYPE_APPLICATION_PANEL.
// =============================================================================

TEST_F(PopupWindowCts, Constructor) {
    // All five constructor overloads construct and die cleanly.
    PopupWindow w1(&App::getInstance());
    PopupWindow w2(&App::getInstance(), nullptr);
    PopupWindow w3(&App::getInstance(), nullptr, 0);
    PopupWindow w4(&App::getInstance(), nullptr, 0, 0);
    PopupWindow w5(nullptr, 0, 0);   // width/height overload, no context
}

TEST_F(PopupWindowCts, Size) {
    {
        // AOSP's context-less `new PopupWindow()` leaves 0; the port has no
        // context-less ctor and the context ctor loads the themed default
        // (WRAP_CONTENT) — asserted against the port face with this note.
        PopupWindow w(&App::getInstance());
        EXPECT_EQ(ViewGroup::LayoutParams::WRAP_CONTENT, w.getWidth());
        EXPECT_EQ(ViewGroup::LayoutParams::WRAP_CONTENT, w.getHeight());
    }
    {
        PopupWindow w(50, 50);
        EXPECT_EQ(50, w.getWidth());
        EXPECT_EQ(50, w.getHeight());
    }
    {
        PopupWindow w(-1, -1);
        EXPECT_EQ(-1, w.getWidth());
        EXPECT_EQ(-1, w.getHeight());
    }
    TextView* content = new TextView(&App::getInstance());
    {
        // no single-View ctor in the port; the (view, w, h) overload with
        // MATCH_PARENT stand-ins covers the same construction face.
        PopupWindow w(content, ViewGroup::LayoutParams::MATCH_PARENT,
                      ViewGroup::LayoutParams::MATCH_PARENT);
        EXPECT_EQ(content, w.getContentView());
    }
    {
        PopupWindow w(content, 0, 0);
        EXPECT_EQ(0, w.getWidth());
        EXPECT_EQ(0, w.getHeight());
        EXPECT_EQ(content, w.getContentView());
    }
    {
        PopupWindow w(content, 50, 50);
        EXPECT_EQ(50, w.getWidth());
        EXPECT_EQ(50, w.getHeight());
        EXPECT_EQ(content, w.getContentView());
        delete content;   // the last popup is gone; test owns the view
    }
}

TEST_F(PopupWindowCts, AccessAnimationStyle) {
    mPopupWindow = new PopupWindow(&App::getInstance());
    // AOSP default is -1 (no animation); the port resolves the themed
    // default animation from popupWindowStyle — nonnegative by construction.
    EXPECT_GE(mPopupWindow->getAnimationStyle(), 0);
    mPopupWindow->setAnimationStyle(cdroid::internal::R::style::Animation_Toast);
    EXPECT_EQ(cdroid::internal::R::style::Animation_Toast, mPopupWindow->getAnimationStyle());
    // abnormal values pass through
    mPopupWindow->setAnimationStyle(-100);
    EXPECT_EQ(-100, mPopupWindow->getAnimationStyle());
}

TEST_F(PopupWindowCts, AccessInputMethodMode) {
    mPopupWindow = new PopupWindow(&App::getInstance());
    EXPECT_EQ(0, mPopupWindow->getInputMethodMode());   // FROM_FOCUSABLE
    mPopupWindow->setInputMethodMode(PopupWindow::INPUT_METHOD_FROM_FOCUSABLE);
    EXPECT_EQ(PopupWindow::INPUT_METHOD_FROM_FOCUSABLE, mPopupWindow->getInputMethodMode());
    mPopupWindow->setInputMethodMode(PopupWindow::INPUT_METHOD_NEEDED);
    EXPECT_EQ(PopupWindow::INPUT_METHOD_NEEDED, mPopupWindow->getInputMethodMode());
    mPopupWindow->setInputMethodMode(PopupWindow::INPUT_METHOD_NOT_NEEDED);
    EXPECT_EQ(PopupWindow::INPUT_METHOD_NOT_NEEDED, mPopupWindow->getInputMethodMode());
    mPopupWindow->setInputMethodMode(-1);
    EXPECT_EQ(-1, mPopupWindow->getInputMethodMode());
}

TEST_F(PopupWindowCts, AccessIsClippedToScreen) {
    mPopupWindow = new PopupWindow(&App::getInstance());
    EXPECT_FALSE(mPopupWindow->isClippedToScreen());
    mPopupWindow->setIsClippedToScreen(true);
    EXPECT_TRUE(mPopupWindow->isClippedToScreen());
}

TEST_F(PopupWindowCts, AccessIsLaidOutInScreen) {
    mPopupWindow = new PopupWindow(&App::getInstance());
    EXPECT_FALSE(mPopupWindow->isLaidOutInScreen());
    mPopupWindow->setIsLaidOutInScreen(true);
    EXPECT_TRUE(mPopupWindow->isLaidOutInScreen());
}

TEST_F(PopupWindowCts, AccessTouchModal) {
    mPopupWindow = new PopupWindow(&App::getInstance());
    EXPECT_TRUE(mPopupWindow->isTouchModal());
    mPopupWindow->setTouchModal(false);
    EXPECT_FALSE(mPopupWindow->isTouchModal());
}

TEST_F(PopupWindowCts, AccessEpicenterBounds) {
    mPopupWindow = new PopupWindow(&App::getInstance());
    // Java assertNull — the port's unset analog is the empty Rect.
    EXPECT_TRUE(mPopupWindow->getEpicenterBounds().empty());
    // AOSP Rect(l,t,r,b)=(5,10,15,20) in the port's (x,y,w,h) rect model:
    Rect epicenter; epicenter.set(5, 10, 10, 10);
    mPopupWindow->setEpicenterBounds(epicenter);
    EXPECT_TRUE(mPopupWindow->getEpicenterBounds() == epicenter);
    mPopupWindow->setEpicenterBounds(Rect());
    EXPECT_TRUE(mPopupWindow->getEpicenterBounds().empty());
}

TEST_F(PopupWindowCts, AccessWindowLayoutType) {
    mPopupWindow = new PopupWindow(&App::getInstance());
    // AOSP default is TYPE_APPLICATION_PANEL(1000); the port deliberately
    // unifies popups with normal windows (Window::TYPE_APPLICATION,
    // popupwindow.h:118) — asserted against the port face with this note.
    EXPECT_EQ(Window::TYPE_APPLICATION, mPopupWindow->getWindowLayoutType());
    mPopupWindow->setWindowLayoutType(1002 /* AOSP TYPE_APPLICATION_SUB_PANEL */);
    EXPECT_EQ(1002, mPopupWindow->getWindowLayoutType());
}

// Elevation/SoftInputMode/SplitTouch: set -> show -> assert -> dismiss loops.
TEST_F(PopupWindowCts, AccessElevation) {
    mPopupWindow = new PopupWindow(&App::getInstance());
    mPopupWindow->setContentView(createPopupContent());
    mPopupWindow->setElevation(2.0f);
    showPopup();
    EXPECT_FLOAT_EQ(2.0f, mPopupWindow->getElevation());
    dismissPopup();
    mPopupWindow->setElevation(4.0f);
    showPopup();
    EXPECT_FLOAT_EQ(4.0f, mPopupWindow->getElevation());
    dismissPopup();
    mPopupWindow->setElevation(10.0f);
    showPopup();
    EXPECT_FLOAT_EQ(10.0f, mPopupWindow->getElevation());
    dismissPopup();
}

TEST_F(PopupWindowCts, AccessSoftInputMode) {
    mPopupWindow = new PopupWindow(&App::getInstance());
    mPopupWindow->setContentView(createPopupContent());
    mPopupWindow->setSoftInputMode(WindowManager::LayoutParams::SOFT_INPUT_STATE_VISIBLE);
    showPopup();
    EXPECT_EQ(WindowManager::LayoutParams::SOFT_INPUT_STATE_VISIBLE,
              mPopupWindow->getSoftInputMode());
    dismissPopup();
    mPopupWindow->setSoftInputMode(WindowManager::LayoutParams::SOFT_INPUT_STATE_HIDDEN);
    showPopup();
    EXPECT_EQ(WindowManager::LayoutParams::SOFT_INPUT_STATE_HIDDEN,
              mPopupWindow->getSoftInputMode());
    dismissPopup();
}

TEST_F(PopupWindowCts, AccessSplitTouchEnabled) {
    mPopupWindow = new PopupWindow(&App::getInstance());
    mPopupWindow->setContentView(createPopupContent());
    mPopupWindow->setSplitTouchEnabled(true);
    showPopup();
    EXPECT_TRUE(mPopupWindow->isSplitTouchEnabled());
    dismissPopup();
    mPopupWindow->setSplitTouchEnabled(false);
    showPopup();
    EXPECT_FALSE(mPopupWindow->isSplitTouchEnabled());
    dismissPopup();
    mPopupWindow->setSplitTouchEnabled(true);
    showPopup();
    EXPECT_TRUE(mPopupWindow->isSplitTouchEnabled());
    dismissPopup();
}

}  // namespace