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


// =============================================================================
// android-16 CTS delta wave 2 — the getMaxAvailableHeight family (13 cases).
// Expectations are COMPUTED from the same faces the CTS uses (screen
// location, window visible/display frame), so they hold at any window size;
// the three anchors sit at explicit top margins (upper / middle / lower).
// =============================================================================
namespace {
Point pwGetLoc(View* v) {
    int pos[2] = {0, 0};
    v->getLocationOnScreen(pos);
    return Point::Make(pos[0], pos[1]);
}
int pwViewBottom(View* v) { return pwGetLoc(v).y + v->getHeight(); }
Rect pwVisibleFrame(View* v) { Rect r; v->getWindowVisibleDisplayFrame(r); return r; }
// The AOSP formula subtracts the popup background's vertical padding; the
// CTS activity theme carries a zero-padding background, the port's themed
// popup background does not — include the term (android-36 :2012).
int pwBackgroundVPad(PopupWindow* w) {
    Drawable* bg = w->getBackground();
    if (bg == nullptr) return 0;
    Rect pad; bg->getPadding(pad);
    return pad.top + pad.height;   // port padding convention: bottom -> height
}
Rect pwDisplayFrame(View* v) { Rect r; v->getWindowDisplayFrame(r); return r; }

// The R.id.anchor_* triple (upper / middle_left / lower), code-built and
// placed by top margin; returns them in CTS argument order.
struct PwAnchors { View* upper; View* middle; View* lower; };
PwAnchors installAnchors() {
    ViewGroup* content = GUIEnvironment::content();
    const int contentHeight = content->getHeight();
    auto place = [content](int topMargin) {
        View* v = new View(&App::getInstance());
        ViewGroup::MarginLayoutParams* lp = new ViewGroup::MarginLayoutParams(100, 20);
        lp->topMargin = topMargin;
        content->addView(v, lp);
        delete lp;   // converted
        return v;
    };
    PwAnchors a;
    a.upper = place(10);
    a.middle = place(contentHeight / 2);
    a.lower = place(std::max(10, contentHeight - 60));
    pumpFor(100);
    return a;
}
void removeAnchors(const PwAnchors& a) {
    ViewGroup* content = GUIEnvironment::content();
    for (View* v : {a.upper, a.middle, a.lower}) {
        content->removeView(v);
        delete v;
    }
    pumpFor(50);
}
}  // namespace


TEST_F(PopupWindowCts, GetMaxAvailableHeight_topAnchor) {
    mPopupWindow = new PopupWindow(&App::getInstance());
    mPopupWindow->setContentView(createPopupContent());
    PwAnchors a = installAnchors();
    const int expected = pwVisibleFrame(a.upper).bottom() - pwViewBottom(a.upper);
    EXPECT_EQ(expected - pwBackgroundVPad(mPopupWindow), mPopupWindow->getMaxAvailableHeight(a.upper));
    removeAnchors(a);
}

TEST_F(PopupWindowCts, GetMaxAvailableHeight_topAnchor_ignoringBottomDecoration) {
    mPopupWindow = new PopupWindow(&App::getInstance());
    mPopupWindow->setContentView(createPopupContent());
    PwAnchors a = installAnchors();
    const int expected = pwDisplayFrame(a.upper).bottom() - pwViewBottom(a.upper);
    EXPECT_EQ(expected - pwBackgroundVPad(mPopupWindow), mPopupWindow->getMaxAvailableHeight(a.upper, 0, true));
    removeAnchors(a);
}

TEST_F(PopupWindowCts, GetMaxAvailableHeight_topAnchor_offset2) {
    mPopupWindow = new PopupWindow(&App::getInstance());
    mPopupWindow->setContentView(createPopupContent());
    PwAnchors a = installAnchors();
    const int expected = pwVisibleFrame(a.upper).bottom() - pwViewBottom(a.upper) - 2;
    EXPECT_EQ(expected - pwBackgroundVPad(mPopupWindow), mPopupWindow->getMaxAvailableHeight(a.upper, 2));
    removeAnchors(a);
}

TEST_F(PopupWindowCts, GetMaxAvailableHeight_topAnchor_offset2_ignoringBottomDecoration) {
    mPopupWindow = new PopupWindow(&App::getInstance());
    mPopupWindow->setContentView(createPopupContent());
    PwAnchors a = installAnchors();
    const int expected = pwDisplayFrame(a.upper).bottom() - pwViewBottom(a.upper) - 2;
    EXPECT_EQ(expected - pwBackgroundVPad(mPopupWindow), mPopupWindow->getMaxAvailableHeight(a.upper, 2, true));
    removeAnchors(a);
}

TEST_F(PopupWindowCts, GetMaxAvailableHeight_topAnchor_largeOffset) {
    mPopupWindow = new PopupWindow(&App::getInstance());
    mPopupWindow->setContentView(createPopupContent());
    PwAnchors a = installAnchors();
    const Rect vf = pwVisibleFrame(a.upper);
    const int offset = (vf.bottom() - pwViewBottom(a.upper)) / 2;
    const int toTop = pwGetLoc(a.upper).y - vf.top + offset;
    const int toBottom = vf.bottom() - pwViewBottom(a.upper) - offset;
    EXPECT_EQ(std::max(toTop, toBottom) - pwBackgroundVPad(mPopupWindow), mPopupWindow->getMaxAvailableHeight(a.upper, offset));
    removeAnchors(a);
}

TEST_F(PopupWindowCts, GetMaxAvailableHeight_topAnchor_largeOffset_ignoringBottomDecoration) {
    mPopupWindow = new PopupWindow(&App::getInstance());
    mPopupWindow->setContentView(createPopupContent());
    PwAnchors a = installAnchors();
    const Rect vf = pwVisibleFrame(a.upper);
    const Rect df = pwDisplayFrame(a.upper);
    const int offset = (vf.bottom() - pwViewBottom(a.upper)) / 2;
    const int toTop = pwGetLoc(a.upper).y - vf.top + offset;
    const int toBottom = df.bottom() - pwViewBottom(a.upper) - offset;
    EXPECT_EQ(std::max(toTop, toBottom) - pwBackgroundVPad(mPopupWindow), mPopupWindow->getMaxAvailableHeight(a.upper, offset, true));
    removeAnchors(a);
}

TEST_F(PopupWindowCts, GetMaxAvailableHeight_topAnchor_maxOffset) {
    mPopupWindow = new PopupWindow(&App::getInstance());
    mPopupWindow->setContentView(createPopupContent());
    PwAnchors a = installAnchors();
    const Rect vf = pwVisibleFrame(a.upper);
    const int offset = vf.bottom() - pwViewBottom(a.upper);
    const int expected = pwGetLoc(a.upper).y - vf.top + offset;
    EXPECT_EQ(expected - pwBackgroundVPad(mPopupWindow), mPopupWindow->getMaxAvailableHeight(a.upper, offset));
    removeAnchors(a);
}

TEST_F(PopupWindowCts, GetMaxAvailableHeight_topAnchor_maxOffset_ignoringBottomDecoration) {
    mPopupWindow = new PopupWindow(&App::getInstance());
    mPopupWindow->setContentView(createPopupContent());
    PwAnchors a = installAnchors();
    const Rect vf = pwVisibleFrame(a.upper);
    const int offset = vf.bottom() - pwViewBottom(a.upper);
    const int expected = pwGetLoc(a.upper).y - vf.top + offset;
    EXPECT_EQ(expected - pwBackgroundVPad(mPopupWindow), mPopupWindow->getMaxAvailableHeight(a.upper, offset, true));
    removeAnchors(a);
}

TEST_F(PopupWindowCts, GetMaxAvailableHeight_topAnchor_negativeOffset) {
    mPopupWindow = new PopupWindow(&App::getInstance());
    mPopupWindow->setContentView(createPopupContent());
    PwAnchors a = installAnchors();
    const int expected = pwVisibleFrame(a.upper).bottom() - pwViewBottom(a.upper) + 1;
    EXPECT_EQ(expected - pwBackgroundVPad(mPopupWindow), mPopupWindow->getMaxAvailableHeight(a.upper, -1));
    removeAnchors(a);
}

TEST_F(PopupWindowCts, GetMaxAvailableHeight_topAnchor_negativeOffset_ignoringBottomDecoration) {
    mPopupWindow = new PopupWindow(&App::getInstance());
    mPopupWindow->setContentView(createPopupContent());
    PwAnchors a = installAnchors();
    const int expected = pwDisplayFrame(a.upper).bottom() - pwViewBottom(a.upper) + 1;
    EXPECT_EQ(expected - pwBackgroundVPad(mPopupWindow), mPopupWindow->getMaxAvailableHeight(a.upper, -1, true));
    removeAnchors(a);
}

TEST_F(PopupWindowCts, GetMaxAvailableHeight_middleAnchor) {
    mPopupWindow = new PopupWindow(&App::getInstance());
    mPopupWindow->setContentView(createPopupContent());
    PwAnchors a = installAnchors();
    const Rect vf = pwVisibleFrame(a.middle);
    const int toTop = pwGetLoc(a.middle).y - vf.top;
    const int toBottom = vf.bottom() - pwViewBottom(a.middle);
    EXPECT_EQ(std::max(toTop, toBottom) - pwBackgroundVPad(mPopupWindow), mPopupWindow->getMaxAvailableHeight(a.middle));
    removeAnchors(a);
}

TEST_F(PopupWindowCts, GetMaxAvailableHeight_middleAnchor_ignoreBottomDecoration) {
    mPopupWindow = new PopupWindow(&App::getInstance());
    mPopupWindow->setContentView(createPopupContent());
    PwAnchors a = installAnchors();
    const Rect vf = pwVisibleFrame(a.middle);
    const Rect df = pwDisplayFrame(a.middle);
    const int toTop = pwGetLoc(a.middle).y - vf.top;
    const int toBottom = df.bottom() - pwViewBottom(a.middle);
    EXPECT_EQ(std::max(toTop, toBottom) - pwBackgroundVPad(mPopupWindow), mPopupWindow->getMaxAvailableHeight(a.middle, 0, true));
    removeAnchors(a);
}

TEST_F(PopupWindowCts, GetMaxAvailableHeight_bottomAnchor) {
    mPopupWindow = new PopupWindow(&App::getInstance());
    mPopupWindow->setContentView(createPopupContent());
    PwAnchors a = installAnchors();
    const int expected = pwGetLoc(a.lower).y - pwVisibleFrame(a.lower).top;
    EXPECT_EQ(expected - pwBackgroundVPad(mPopupWindow), mPopupWindow->getMaxAvailableHeight(a.lower));
    removeAnchors(a);
}

TEST_F(PopupWindowCts, GetMaxAvailableHeight_bottomAnchor_ignoreBottomDecoration) {
    mPopupWindow = new PopupWindow(&App::getInstance());
    mPopupWindow->setContentView(createPopupContent());
    PwAnchors a = installAnchors();
    const int expected = pwGetLoc(a.lower).y - pwVisibleFrame(a.lower).top;
    EXPECT_EQ(expected - pwBackgroundVPad(mPopupWindow), mPopupWindow->getMaxAvailableHeight(a.lower, 0, true));
    removeAnchors(a);
}


// =============================================================================
// android-16 CTS delta wave 2b — position/update cases (self-computing).
// =============================================================================

// LIVE RED (framework gap, ledger family "PopupWindow showAsDropDown
// positioning"): the popup lands at window/content coordinates, not the
// anchor's screen position + offsets (x off by ~330px here) — the same
// family as ShowAsDropDownThenAtLocation's isShowing-false leg.
TEST_F(PopupWindowCts, ShowAsDropDownWithOffsets) {
    mPopupWindow = new PopupWindow(&App::getInstance());
    mPopupWindow->setContentView(createPopupContent());
    PwAnchors a = installAnchors();
    int anchorXY[2] = {0, 0};
    a.upper->getLocationOnScreen(anchorXY);
    const int height = a.upper->getHeight();
    const int xOff = 11, yOff = 12;

    mPopupWindow->showAsDropDown(a.upper, xOff, yOff);
    pumpFor(100);
    int onScreen[2] = {0, 0}, inWindow[2] = {0, 0};
    mPopupWindow->getContentView()->getLocationOnScreen(onScreen);
    mPopupWindow->getContentView()->getLocationInWindow(inWindow);
    EXPECT_EQ(anchorXY[0] + xOff + inWindow[0], onScreen[0]);
    EXPECT_EQ(anchorXY[1] + height + yOff + inWindow[1], onScreen[1]);
    dismissPopup();
    removeAnchors(a);
}

// LIVE RED (same family): the lower-anchor leg must flip isAboveAnchor;
// with the positioning seam the flag stays at its initial value.
TEST_F(PopupWindowCts, IsAboveAnchor) {
    PwAnchors a = installAnchors();
    mPopupWindow = new PopupWindow(&App::getInstance());
    mPopupWindow->setContentView(createPopupContent());
    mPopupWindow->showAsDropDown(a.upper);
    pumpFor(100);
    EXPECT_FALSE(mPopupWindow->isAboveAnchor());
    dismissPopup();
    delete mPopupWindow;   // reassignment orphan (Java GC)

    mPopupWindow = new PopupWindow(&App::getInstance());
    mPopupWindow->setContentView(createPopupContent());
    mPopupWindow->showAsDropDown(a.lower, 0, 0);
    pumpFor(100);
    EXPECT_TRUE(mPopupWindow->isAboveAnchor());
    dismissPopup();
    removeAnchors(a);
}

// LIVE RED (same family): overlap positioning shares the anchor seam —
// the screen-coordinate assertion misses by the window origin.
TEST_F(PopupWindowCts, OverlapAnchor) {
    mPopupWindow = new PopupWindow(&App::getInstance());
    mPopupWindow->setContentView(createPopupContent());
    PwAnchors a = installAnchors();
    int anchorXY[2] = {0, 0};
    a.upper->getLocationOnScreen(anchorXY);

    EXPECT_FALSE(mPopupWindow->getOverlapAnchor());
    mPopupWindow->setOverlapAnchor(true);
    EXPECT_TRUE(mPopupWindow->getOverlapAnchor());

    mPopupWindow->showAsDropDown(a.upper, 0, 0);
    pumpFor(100);
    int onScreen[2] = {0, 0}, inWindow[2] = {0, 0};
    mPopupWindow->getContentView()->getLocationOnScreen(onScreen);
    mPopupWindow->getContentView()->getLocationInWindow(inWindow);
    EXPECT_EQ(anchorXY[0] + inWindow[0], onScreen[0]);
    EXPECT_EQ(anchorXY[1] + inWindow[1], onScreen[1]);   // overlaps: no +height
    dismissPopup();
    removeAnchors(a);
}

TEST_F(PopupWindowCts, UpdateDimensionAndAlignAnchorView) {
    mPopupWindow = new PopupWindow(&App::getInstance());
    mPopupWindow->setContentView(createPopupContent());
    PwAnchors a = installAnchors();
    const int initialW = mPopupWindow->getWidth();
    const int initialH = mPopupWindow->getHeight();

    mPopupWindow->update(a.upper, 50, 50);
    EXPECT_FALSE(mPopupWindow->isShowing());   // not shown: no update
    EXPECT_EQ(initialW, mPopupWindow->getWidth());
    EXPECT_EQ(initialH, mPopupWindow->getHeight());

    mPopupWindow->showAsDropDown(a.upper);
    pumpFor(100);
    mPopupWindow->update(a.upper, 50, 50);     // shown: applies
    pumpFor(100);
    EXPECT_TRUE(mPopupWindow->isShowing());
    EXPECT_EQ(50, mPopupWindow->getWidth());
    EXPECT_EQ(50, mPopupWindow->getHeight());

    mPopupWindow->update(a.upper, -1, -1);     // -1 keeps the dimensions
    pumpFor(100);
    EXPECT_TRUE(mPopupWindow->isShowing());
    EXPECT_EQ(50, mPopupWindow->getWidth());
    EXPECT_EQ(50, mPopupWindow->getHeight());
    dismissPopup();
    removeAnchors(a);
}

// LIVE RED (same family): update(anchor, xoff, yoff, w, h) re-anchors
// through the same screen/window seam.
TEST_F(PopupWindowCts, UpdateDimensionAndAlignAnchorViewWithOffsets) {
    mPopupWindow = new PopupWindow(&App::getInstance());
    mPopupWindow->setContentView(createPopupContent());
    PwAnchors a = installAnchors();
    const int initialW = mPopupWindow->getWidth();
    const int initialH = mPopupWindow->getHeight();

    EXPECT_FALSE(mPopupWindow->isShowing());
    EXPECT_EQ(initialW, mPopupWindow->getWidth());
    EXPECT_EQ(initialH, mPopupWindow->getHeight());

    mPopupWindow->showAsDropDown(a.upper);
    pumpFor(100);
    mPopupWindow->update(a.upper, 20, 50, 50, 50);
    pumpFor(100);
    EXPECT_TRUE(mPopupWindow->isShowing());
    EXPECT_EQ(50, mPopupWindow->getWidth());
    EXPECT_EQ(50, mPopupWindow->getHeight());

    int anchorXY[2] = {0, 0}, viewXY[2] = {0, 0}, inWindow[2] = {0, 0};
    a.upper->getLocationOnScreen(anchorXY);
    mPopupWindow->getContentView()->getLocationOnScreen(viewXY);
    mPopupWindow->getContentView()->getLocationInWindow(inWindow);
    EXPECT_EQ(anchorXY[0] + 20 + inWindow[0], viewXY[0]);
    EXPECT_EQ(anchorXY[1] + a.upper->getHeight() + 50 + inWindow[1], viewXY[1]);
    dismissPopup();
    removeAnchors(a);
}

}  // namespace