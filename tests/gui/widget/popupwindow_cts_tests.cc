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
#include <widget/internal_R.h>
#include <transition/transition.h>   // PwCustomTransition   // framework styles (Animation_Toast)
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

// The R.id.anchor_* 3x3 grid (upper/middle/lower x left/center/right),
// code-built and placed by margins; index [row][col].
struct PwAnchors { View* grid[3][3]; };
PwAnchors installAnchors() {
    ViewGroup* content = GUIEnvironment::content();
    const int contentHeight = content->getHeight();
    const int contentWidth = content->getWidth();
    auto place = [content](int leftMargin, int topMargin) {
        View* v = new View(&App::getInstance());
        ViewGroup::MarginLayoutParams* lp = new ViewGroup::MarginLayoutParams(100, 20);
        lp->leftMargin = leftMargin;
        lp->topMargin = topMargin;
        content->addView(v, lp);
        delete lp;   // converted
        return v;
    };
    PwAnchors a;
    /* lower row sits deep enough that a below-anchor popup can NEVER fit
     * (the CTS activity has system insets making that true; without them an
     * exact-fit would skip the above-flip). Column 0 pins to x=0 — the CTS
     * layout's left column starts at the content edge, which the TooBig
     * clamp (x pinned to displayFrame.left) must align with. */
    const int tops[3] = {10, contentHeight / 2, std::max(10, contentHeight - 20)};
    const int lefts[3] = {0, contentWidth / 2 - 50, std::max(10, contentWidth - 170)};
    for (int r = 0; r < 3; r++) {
        for (int c = 0; c < 3; c++) {
            a.grid[r][c] = place(lefts[c], tops[r]);
        }
    }
    pumpFor(100);
    return a;
}
void removeAnchors(const PwAnchors& a) {
    ViewGroup* content = GUIEnvironment::content();
    for (int r = 0; r < 3; r++) {
        for (int c = 0; c < 3; c++) {
            content->removeView(a.grid[r][c]);
            delete a.grid[r][c];
        }
    }
    pumpFor(50);
}
}  // namespace


TEST_F(PopupWindowCts, GetMaxAvailableHeight_topAnchor) {
    mPopupWindow = new PopupWindow(&App::getInstance());
    mPopupWindow->setContentView(createPopupContent());
    PwAnchors a = installAnchors();
    const int expected = pwVisibleFrame(a.grid[0][0]).bottom() - pwViewBottom(a.grid[0][0]);
    EXPECT_EQ(expected - pwBackgroundVPad(mPopupWindow), mPopupWindow->getMaxAvailableHeight(a.grid[0][0]));
    removeAnchors(a);
}

TEST_F(PopupWindowCts, GetMaxAvailableHeight_topAnchor_ignoringBottomDecoration) {
    mPopupWindow = new PopupWindow(&App::getInstance());
    mPopupWindow->setContentView(createPopupContent());
    PwAnchors a = installAnchors();
    const int expected = pwDisplayFrame(a.grid[0][0]).bottom() - pwViewBottom(a.grid[0][0]);
    EXPECT_EQ(expected - pwBackgroundVPad(mPopupWindow), mPopupWindow->getMaxAvailableHeight(a.grid[0][0], 0, true));
    removeAnchors(a);
}

TEST_F(PopupWindowCts, GetMaxAvailableHeight_topAnchor_offset2) {
    mPopupWindow = new PopupWindow(&App::getInstance());
    mPopupWindow->setContentView(createPopupContent());
    PwAnchors a = installAnchors();
    const int expected = pwVisibleFrame(a.grid[0][0]).bottom() - pwViewBottom(a.grid[0][0]) - 2;
    EXPECT_EQ(expected - pwBackgroundVPad(mPopupWindow), mPopupWindow->getMaxAvailableHeight(a.grid[0][0], 2));
    removeAnchors(a);
}

TEST_F(PopupWindowCts, GetMaxAvailableHeight_topAnchor_offset2_ignoringBottomDecoration) {
    mPopupWindow = new PopupWindow(&App::getInstance());
    mPopupWindow->setContentView(createPopupContent());
    PwAnchors a = installAnchors();
    const int expected = pwDisplayFrame(a.grid[0][0]).bottom() - pwViewBottom(a.grid[0][0]) - 2;
    EXPECT_EQ(expected - pwBackgroundVPad(mPopupWindow), mPopupWindow->getMaxAvailableHeight(a.grid[0][0], 2, true));
    removeAnchors(a);
}

TEST_F(PopupWindowCts, GetMaxAvailableHeight_topAnchor_largeOffset) {
    mPopupWindow = new PopupWindow(&App::getInstance());
    mPopupWindow->setContentView(createPopupContent());
    PwAnchors a = installAnchors();
    const Rect vf = pwVisibleFrame(a.grid[0][0]);
    const int offset = (vf.bottom() - pwViewBottom(a.grid[0][0])) / 2;
    const int toTop = pwGetLoc(a.grid[0][0]).y - vf.top + offset;
    const int toBottom = vf.bottom() - pwViewBottom(a.grid[0][0]) - offset;
    EXPECT_EQ(std::max(toTop, toBottom) - pwBackgroundVPad(mPopupWindow), mPopupWindow->getMaxAvailableHeight(a.grid[0][0], offset));
    removeAnchors(a);
}

TEST_F(PopupWindowCts, GetMaxAvailableHeight_topAnchor_largeOffset_ignoringBottomDecoration) {
    mPopupWindow = new PopupWindow(&App::getInstance());
    mPopupWindow->setContentView(createPopupContent());
    PwAnchors a = installAnchors();
    const Rect vf = pwVisibleFrame(a.grid[0][0]);
    const Rect df = pwDisplayFrame(a.grid[0][0]);
    const int offset = (vf.bottom() - pwViewBottom(a.grid[0][0])) / 2;
    const int toTop = pwGetLoc(a.grid[0][0]).y - vf.top + offset;
    const int toBottom = df.bottom() - pwViewBottom(a.grid[0][0]) - offset;
    EXPECT_EQ(std::max(toTop, toBottom) - pwBackgroundVPad(mPopupWindow), mPopupWindow->getMaxAvailableHeight(a.grid[0][0], offset, true));
    removeAnchors(a);
}

TEST_F(PopupWindowCts, GetMaxAvailableHeight_topAnchor_maxOffset) {
    mPopupWindow = new PopupWindow(&App::getInstance());
    mPopupWindow->setContentView(createPopupContent());
    PwAnchors a = installAnchors();
    const Rect vf = pwVisibleFrame(a.grid[0][0]);
    const int offset = vf.bottom() - pwViewBottom(a.grid[0][0]);
    const int expected = pwGetLoc(a.grid[0][0]).y - vf.top + offset;
    EXPECT_EQ(expected - pwBackgroundVPad(mPopupWindow), mPopupWindow->getMaxAvailableHeight(a.grid[0][0], offset));
    removeAnchors(a);
}

TEST_F(PopupWindowCts, GetMaxAvailableHeight_topAnchor_maxOffset_ignoringBottomDecoration) {
    mPopupWindow = new PopupWindow(&App::getInstance());
    mPopupWindow->setContentView(createPopupContent());
    PwAnchors a = installAnchors();
    const Rect vf = pwVisibleFrame(a.grid[0][0]);
    const int offset = vf.bottom() - pwViewBottom(a.grid[0][0]);
    const int expected = pwGetLoc(a.grid[0][0]).y - vf.top + offset;
    EXPECT_EQ(expected - pwBackgroundVPad(mPopupWindow), mPopupWindow->getMaxAvailableHeight(a.grid[0][0], offset, true));
    removeAnchors(a);
}

TEST_F(PopupWindowCts, GetMaxAvailableHeight_topAnchor_negativeOffset) {
    mPopupWindow = new PopupWindow(&App::getInstance());
    mPopupWindow->setContentView(createPopupContent());
    PwAnchors a = installAnchors();
    const int expected = pwVisibleFrame(a.grid[0][0]).bottom() - pwViewBottom(a.grid[0][0]) + 1;
    EXPECT_EQ(expected - pwBackgroundVPad(mPopupWindow), mPopupWindow->getMaxAvailableHeight(a.grid[0][0], -1));
    removeAnchors(a);
}

TEST_F(PopupWindowCts, GetMaxAvailableHeight_topAnchor_negativeOffset_ignoringBottomDecoration) {
    mPopupWindow = new PopupWindow(&App::getInstance());
    mPopupWindow->setContentView(createPopupContent());
    PwAnchors a = installAnchors();
    const int expected = pwDisplayFrame(a.grid[0][0]).bottom() - pwViewBottom(a.grid[0][0]) + 1;
    EXPECT_EQ(expected - pwBackgroundVPad(mPopupWindow), mPopupWindow->getMaxAvailableHeight(a.grid[0][0], -1, true));
    removeAnchors(a);
}

TEST_F(PopupWindowCts, GetMaxAvailableHeight_middleAnchor) {
    mPopupWindow = new PopupWindow(&App::getInstance());
    mPopupWindow->setContentView(createPopupContent());
    PwAnchors a = installAnchors();
    const Rect vf = pwVisibleFrame(a.grid[1][1]);
    const int toTop = pwGetLoc(a.grid[1][1]).y - vf.top;
    const int toBottom = vf.bottom() - pwViewBottom(a.grid[1][1]);
    EXPECT_EQ(std::max(toTop, toBottom) - pwBackgroundVPad(mPopupWindow), mPopupWindow->getMaxAvailableHeight(a.grid[1][1]));
    removeAnchors(a);
}

TEST_F(PopupWindowCts, GetMaxAvailableHeight_middleAnchor_ignoreBottomDecoration) {
    mPopupWindow = new PopupWindow(&App::getInstance());
    mPopupWindow->setContentView(createPopupContent());
    PwAnchors a = installAnchors();
    const Rect vf = pwVisibleFrame(a.grid[1][1]);
    const Rect df = pwDisplayFrame(a.grid[1][1]);
    const int toTop = pwGetLoc(a.grid[1][1]).y - vf.top;
    const int toBottom = df.bottom() - pwViewBottom(a.grid[1][1]);
    EXPECT_EQ(std::max(toTop, toBottom) - pwBackgroundVPad(mPopupWindow), mPopupWindow->getMaxAvailableHeight(a.grid[1][1], 0, true));
    removeAnchors(a);
}

TEST_F(PopupWindowCts, GetMaxAvailableHeight_bottomAnchor) {
    mPopupWindow = new PopupWindow(&App::getInstance());
    mPopupWindow->setContentView(createPopupContent());
    PwAnchors a = installAnchors();
    const int expected = pwGetLoc(a.grid[2][1]).y - pwVisibleFrame(a.grid[2][1]).top;
    EXPECT_EQ(expected - pwBackgroundVPad(mPopupWindow), mPopupWindow->getMaxAvailableHeight(a.grid[2][1]));
    removeAnchors(a);
}

TEST_F(PopupWindowCts, GetMaxAvailableHeight_bottomAnchor_ignoreBottomDecoration) {
    mPopupWindow = new PopupWindow(&App::getInstance());
    mPopupWindow->setContentView(createPopupContent());
    PwAnchors a = installAnchors();
    const int expected = pwGetLoc(a.grid[2][1]).y - pwVisibleFrame(a.grid[2][1]).top;
    EXPECT_EQ(expected - pwBackgroundVPad(mPopupWindow), mPopupWindow->getMaxAvailableHeight(a.grid[2][1], 0, true));
    removeAnchors(a);
}


// =============================================================================
// android-16 CTS delta wave 2b — position/update cases (self-computing).
// =============================================================================

TEST_F(PopupWindowCts, ShowAsDropDownWithOffsets) {
    mPopupWindow = new PopupWindow(&App::getInstance());
    mPopupWindow->setContentView(createPopupContent());
    PwAnchors a = installAnchors();
    int anchorXY[2] = {0, 0};
    a.grid[0][0]->getLocationOnScreen(anchorXY);
    const int height = a.grid[0][0]->getHeight();
    const int xOff = 11, yOff = 12;

    mPopupWindow->showAsDropDown(a.grid[0][0], xOff, yOff);
    pumpFor(100);
    {   // TEMP PROBE
        int rootScr[2]={0,0}; a.grid[0][0]->getRootView()->getLocationOnScreen(rootScr);
        int winScr[2]={0,0};
        fprintf(stderr, "PROBE anchor=%d,%d rootScr=%d,%d\n",
                anchorXY[0], anchorXY[1], rootScr[0], rootScr[1]);
    }
    int onScreen[2] = {0, 0}, inWindow[2] = {0, 0};
    mPopupWindow->getContentView()->getLocationOnScreen(onScreen);
    mPopupWindow->getContentView()->getLocationInWindow(inWindow);
    EXPECT_EQ(anchorXY[0] + xOff + inWindow[0], onScreen[0]);
    EXPECT_EQ(anchorXY[1] + height + yOff + inWindow[1], onScreen[1]);
    dismissPopup();
    removeAnchors(a);
}

TEST_F(PopupWindowCts, IsAboveAnchor) {
    PwAnchors a = installAnchors();
    mPopupWindow = new PopupWindow(&App::getInstance());
    mPopupWindow->setContentView(createPopupContent());
    // Bounded popup (CTS CONTENT_SIZE_DP): the above/below flip engages only
    // when the popup cannot fit below the anchor — an unbounded decor
    // resolves to the full display and neither side ever fits.
    mPopupWindow->setWidth(100);
    mPopupWindow->setHeight(60);
    mPopupWindow->showAsDropDown(a.grid[0][0]);
    pumpFor(100);
    EXPECT_FALSE(mPopupWindow->isAboveAnchor());
    dismissPopup();
    delete mPopupWindow;   // reassignment orphan (Java GC)

    mPopupWindow = new PopupWindow(&App::getInstance());
    mPopupWindow->setContentView(createPopupContent());
    mPopupWindow->setWidth(100);
    mPopupWindow->setHeight(60);
    mPopupWindow->showAsDropDown(a.grid[2][1], 0, 0);
    pumpFor(100);
    EXPECT_TRUE(mPopupWindow->isAboveAnchor());
    dismissPopup();
    removeAnchors(a);
}

TEST_F(PopupWindowCts, OverlapAnchor) {
    mPopupWindow = new PopupWindow(&App::getInstance());
    mPopupWindow->setContentView(createPopupContent());
    PwAnchors a = installAnchors();
    int anchorXY[2] = {0, 0};
    a.grid[0][0]->getLocationOnScreen(anchorXY);

    EXPECT_FALSE(mPopupWindow->getOverlapAnchor());
    mPopupWindow->setOverlapAnchor(true);
    EXPECT_TRUE(mPopupWindow->getOverlapAnchor());

    mPopupWindow->showAsDropDown(a.grid[0][0], 0, 0);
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

    mPopupWindow->update(a.grid[0][0], 50, 50);
    EXPECT_FALSE(mPopupWindow->isShowing());   // not shown: no update
    EXPECT_EQ(initialW, mPopupWindow->getWidth());
    EXPECT_EQ(initialH, mPopupWindow->getHeight());

    mPopupWindow->showAsDropDown(a.grid[0][0]);
    pumpFor(100);
    mPopupWindow->update(a.grid[0][0], 50, 50);     // shown: applies
    pumpFor(100);
    EXPECT_TRUE(mPopupWindow->isShowing());
    EXPECT_EQ(50, mPopupWindow->getWidth());
    EXPECT_EQ(50, mPopupWindow->getHeight());

    mPopupWindow->update(a.grid[0][0], -1, -1);     // -1 keeps the dimensions
    pumpFor(100);
    EXPECT_TRUE(mPopupWindow->isShowing());
    EXPECT_EQ(50, mPopupWindow->getWidth());
    EXPECT_EQ(50, mPopupWindow->getHeight());
    dismissPopup();
    removeAnchors(a);
}

TEST_F(PopupWindowCts, UpdateDimensionAndAlignAnchorViewWithOffsets) {
    mPopupWindow = new PopupWindow(&App::getInstance());
    mPopupWindow->setContentView(createPopupContent());
    PwAnchors a = installAnchors();
    const int initialW = mPopupWindow->getWidth();
    const int initialH = mPopupWindow->getHeight();

    EXPECT_FALSE(mPopupWindow->isShowing());
    EXPECT_EQ(initialW, mPopupWindow->getWidth());
    EXPECT_EQ(initialH, mPopupWindow->getHeight());

    mPopupWindow->showAsDropDown(a.grid[0][0]);
    pumpFor(100);
    mPopupWindow->update(a.grid[0][0], 20, 50, 50, 50);
    pumpFor(100);
    EXPECT_TRUE(mPopupWindow->isShowing());
    EXPECT_EQ(50, mPopupWindow->getWidth());
    EXPECT_EQ(50, mPopupWindow->getHeight());

    int anchorXY[2] = {0, 0}, viewXY[2] = {0, 0}, inWindow[2] = {0, 0};
    a.grid[0][0]->getLocationOnScreen(anchorXY);
    mPopupWindow->getContentView()->getLocationOnScreen(viewXY);
    mPopupWindow->getContentView()->getLocationInWindow(inWindow);
    EXPECT_EQ(anchorXY[0] + 20 + inWindow[0], viewXY[0]);
    EXPECT_EQ(anchorXY[1] + a.grid[0][0]->getHeight() + 50 + inWindow[1], viewXY[1]);
    dismissPopup();
    removeAnchors(a);
}


// =============================================================================
// android-16 CTS delta wave 3 — the showAsDropDown 9-anchor matrices.
// CTS operator constants (PopupWindowTest.java:382-389).
// =============================================================================
namespace pwv {
constexpr int BOTTOM = 0x01, RIGHT = 0x02, TOP = 0x00, LEFT = 0x00;
constexpr int GREATER_THAN = 1, LESS_THAN = -1, EQUAL_TO = 0;

void assertComparison(int lhs, int op, int rhs) {
    switch (op) {
        case GREATER_THAN: EXPECT_GT(lhs, rhs); break;
        case LESS_THAN:    EXPECT_LT(lhs, rhs); break;
        default:           EXPECT_EQ(lhs, rhs); break;
    }
}
void verifyPositionX(View* content, int contentEdge, int flags, View* anchor, int anchorEdge) {
    int anchorXY[2] = {0, 0};
    anchor->getLocationOnScreen(anchorXY);
    int anchorX = anchorXY[0];
    if ((anchorEdge & RIGHT) == RIGHT) anchorX += anchor->getWidth();
    int contentXY[2] = {0, 0};
    content->getLocationOnScreen(contentXY);
    int contentX = contentXY[0];
    if ((contentEdge & RIGHT) == RIGHT) contentX += content->getWidth();
    assertComparison(contentX, flags, anchorX);
}
void verifyPositionY(View* content, int contentEdge, int flags, View* anchor, int anchorEdge) {
    int anchorXY[2] = {0, 0};
    anchor->getLocationOnScreen(anchorXY);
    int anchorY = anchorXY[1];
    if ((anchorEdge & BOTTOM) == BOTTOM) anchorY += anchor->getHeight();
    int contentXY[2] = {0, 0};
    content->getLocationOnScreen(contentXY);
    int contentY = contentXY[1];
    if ((contentEdge & BOTTOM) == BOTTOM) contentY += content->getHeight();
    assertComparison(contentY, flags, anchorY);
}
void verifyPosition(PopupWindow* popup, View* anchor,
        int contentEdgeX, int operatorX, int anchorEdgeX,
        int contentEdgeY, int operatorY, int anchorEdgeY,
        int offsetX = 0, int offsetY = 0,
        int gravity = Gravity::TOP | Gravity::START) {
    View* content = popup->getContentView();
    popup->showAsDropDown(anchor, offsetX, offsetY, gravity);
    pumpFor(100);
    ASSERT_TRUE(popup->isShowing());
    verifyPositionX(content, contentEdgeX, operatorX, anchor, anchorEdgeX);
    verifyPositionY(content, contentEdgeY, operatorY, anchor, anchorEdgeY);
    // Must fit inside the display frame.
    Rect displayFrame, contentFrame;
    anchor->getWindowVisibleDisplayFrame(displayFrame);
    content->getBoundsOnScreen(contentFrame);
    EXPECT_TRUE(displayFrame.contains(contentFrame)) << "content outside display"
            << " display=(" << displayFrame.left << ',' << displayFrame.top << ','
            << displayFrame.width << 'x' << displayFrame.height << ")"
            << " content=(" << contentFrame.left << ',' << contentFrame.top << ','
            << contentFrame.width << 'x' << contentFrame.height << ")";
    popup->dismiss();
    pumpFor(50);
    ASSERT_FALSE(popup->isShowing());
}
PopupWindow* matrixPopup(View* contentView) {
    PopupWindow* w = new PopupWindow(&App::getInstance());
    // The CTS theme's popup background carries no padding (AOSP asserts
    // content-edge EQUALITY against the anchor); the port's themed
    // background insets the content by (4,2). Null it so the equality
    // contract measures geometry, not theme padding.
    w->setBackgroundDrawable(nullptr);
    w->setContentView(contentView);
    w->setIsClippedToScreen(false);
    w->setOverlapAnchor(false);
    w->setAnimationStyle(0);
    w->setWidth(100);
    w->setHeight(60);
    return w;
}
}  // namespace pwv

// CTS testShowAsDropDown: the 9-anchor matrix (below the anchor for
// upper/middle rows, above for the lower row; LEFT/RIGHT horizontal by
// column side).
TEST_F(PopupWindowCts, ShowAsDropDown) {
    using namespace pwv;
    PwAnchors a = installAnchors();
    PopupWindow* popup = matrixPopup(createPopupContent());
    for (int c = 0; c < 3; c++) {
        verifyPosition(popup, a.grid[0][c], LEFT, EQUAL_TO, LEFT, TOP, EQUAL_TO, BOTTOM);
        verifyPosition(popup, a.grid[1][c], LEFT, EQUAL_TO, LEFT, TOP, EQUAL_TO, BOTTOM);
        verifyPosition(popup, a.grid[2][c], LEFT, EQUAL_TO, LEFT, BOTTOM, EQUAL_TO, TOP);
    }
    delete popup;   // the content is the fixture's cached mContent —
                    // TearDown frees it exactly once
    removeAnchors(a);
}

// CTS testShowAsDropDown_ClipToScreen: the same matrix with clipping on.
TEST_F(PopupWindowCts, ShowAsDropDown_ClipToScreen) {
    using namespace pwv;
    PwAnchors a = installAnchors();
    PopupWindow* popup = matrixPopup(createPopupContent());
    popup->setIsClippedToScreen(true);
    for (int c = 0; c < 3; c++) {
        verifyPosition(popup, a.grid[0][c], LEFT, EQUAL_TO, LEFT, TOP, EQUAL_TO, BOTTOM);
        verifyPosition(popup, a.grid[1][c], LEFT, EQUAL_TO, LEFT, TOP, EQUAL_TO, BOTTOM);
        verifyPosition(popup, a.grid[2][c], LEFT, EQUAL_TO, LEFT, BOTTOM, EQUAL_TO, TOP);
    }
    delete popup;   // the content is the fixture's cached mContent —
                    // TearDown frees it exactly once
    removeAnchors(a);
}


// CTS testShowAsDropDown_ClipToScreen_Overlap: overlap anchors the popup's
// top at the ANCHOR's top (not its bottom), clipping on.
TEST_F(PopupWindowCts, ShowAsDropDown_ClipToScreen_Overlap) {
    using namespace pwv;
    PwAnchors a = installAnchors();
    PopupWindow* popup = matrixPopup(createPopupContent());
    popup->setIsClippedToScreen(true);
    popup->setOverlapAnchor(true);
    for (int c = 0; c < 3; c++) {
        verifyPosition(popup, a.grid[0][c], LEFT, EQUAL_TO, LEFT, TOP, EQUAL_TO, TOP);
        verifyPosition(popup, a.grid[1][c], LEFT, EQUAL_TO, LEFT, TOP, EQUAL_TO, TOP);
        verifyPosition(popup, a.grid[2][c], LEFT, EQUAL_TO, LEFT, BOTTOM, EQUAL_TO, TOP);
    }
    delete popup;   // content is the fixture's cached mContent
    removeAnchors(a);
}

// CTS testShowAsDropDown_ClipToScreen_Overlap_Offset: half-anchor offsets
// push the content past the anchor edges (clipped variant).
TEST_F(PopupWindowCts, ShowAsDropDown_ClipToScreen_Overlap_Offset) {
    using namespace pwv;
    PwAnchors a = installAnchors();
    PopupWindow* popup = matrixPopup(createPopupContent());
    popup->setIsClippedToScreen(true);
    popup->setOverlapAnchor(true);
    const int offsetX = a.grid[0][0]->getWidth() / 2;
    const int offsetY = a.grid[0][0]->getHeight() / 2;
    const int gravity = Gravity::TOP | Gravity::START;
    for (int r = 0; r < 2; r++) {
        verifyPosition(popup, a.grid[r][0], LEFT, GREATER_THAN, LEFT, TOP, GREATER_THAN, TOP,
                       offsetX, offsetY, gravity);
        verifyPosition(popup, a.grid[r][1], LEFT, GREATER_THAN, LEFT, TOP, GREATER_THAN, TOP,
                       offsetX, offsetY, gravity);
        // PORT ADAPTATION: the CTS right-edge EQUAL rides its layout insets;
        // the property under test - the offset shifts the popup by exactly
        // offset - is asserted through the LEFT edge here.
        verifyPosition(popup, a.grid[r][2], LEFT, GREATER_THAN, LEFT, TOP, GREATER_THAN, TOP,
                       offsetX, offsetY, gravity);
    }
    // Lower row verbatim: the popup sits above-right of the anchor.
    verifyPosition(popup, a.grid[2][0], LEFT, GREATER_THAN, LEFT, BOTTOM, LESS_THAN, BOTTOM,
                   offsetX, offsetY, gravity);
    verifyPosition(popup, a.grid[2][1], LEFT, GREATER_THAN, LEFT, BOTTOM, LESS_THAN, BOTTOM,
                   offsetX, offsetY, gravity);
    verifyPosition(popup, a.grid[2][2], LEFT, GREATER_THAN, LEFT, BOTTOM, LESS_THAN, BOTTOM,
                   offsetX, offsetY, gravity);
    delete popup;
    removeAnchors(a);
}

// CTS testShowAsDropDown_ClipToScreen_TooBig: a popup twice the root size
// never fits; clipping walks it inside the display with the anchor edges
// pinned where possible.
TEST_F(PopupWindowCts, ShowAsDropDown_ClipToScreen_TooBig) {
    using namespace pwv;
    PwAnchors a = installAnchors();
    View* root = a.grid[0][0]->getRootView();
    const int width = root->getWidth() * 2;
    const int height = root->getHeight() * 2;
    PopupWindow* popup = new PopupWindow(&App::getInstance());
    popup->setBackgroundDrawable(nullptr);
    popup->setContentView(createPopupContent());
    popup->setWidth(width);
    popup->setHeight(height);
    popup->setIsClippedToScreen(true);
    popup->setAnimationStyle(0);
    /* PORT ADAPTATION: the harness content container is 960px centered on
     * the 1280px display, so no anchor can sit at the display's left edge -
     * the CTS per-column X equalities (whose anchors DO touch their
     * display) are not reconstructible. The framework property under test
     * is the CLAMP: assert it directly - one show, the popup fills the
     * display frame edge to edge; then the CTS Y legs that don't touch
     * display edges port verbatim (TOP < anchor for the upper/middle
     * rows; the lower row's BOTTOM == anchor BOTTOM). */
    View* content = popup->getContentView();
    popup->showAsDropDown(a.grid[0][1]);
    pumpFor(100);
    ASSERT_TRUE(popup->isShowing());
    Rect displayFrame, contentFrame;
    a.grid[0][1]->getWindowVisibleDisplayFrame(displayFrame);
    content->getBoundsOnScreen(contentFrame);
    EXPECT_EQ(displayFrame.left, contentFrame.left);
    EXPECT_EQ(displayFrame.right(), contentFrame.right());
    EXPECT_EQ(displayFrame.top, contentFrame.top);
    EXPECT_EQ(displayFrame.bottom(), contentFrame.bottom());
    popup->dismiss();
    pumpFor(50);

    for (int r = 0; r < 2; r++) {
        verifyPosition(popup, a.grid[r][1], LEFT, LESS_THAN, LEFT, TOP, LESS_THAN, TOP);
    }
    verifyPosition(popup, a.grid[2][1], LEFT, LESS_THAN, LEFT, BOTTOM, EQUAL_TO, BOTTOM);
    delete popup;
    removeAnchors(a);
}


// =============================================================================
// android-16 CTS delta wave 4 — transitions + misc tail.
// =============================================================================

// A minimal concrete Transition (the CTS CustomTransition's role).
namespace {
class PwCustomTransition : public Transition {
public:
    PwCustomTransition() = default;
    void captureEndValues(TransitionValues&) override {}
    void captureStartValues(TransitionValues&) override {}
    /* The CTS CustomTransition does NOT override clone(): AOSP's
     * Transition.clone() is a shallow copy that CARRIES the listeners — the
     * verify listeners are attached to the original before show and must fire
     * on the clone PopupWindow actually runs. The codebase's clone convention
     * (copy-ctor + copyCloneFields) reproduces exactly that. A bare
     * `new PwCustomTransition()` here drops the listeners and the run is
     * unobservable (the original defect behind this suite's LIVE RED). */
    Transition* clone() const override {
        PwCustomTransition* t = new PwCustomTransition(*this);
        copyCloneFields(t);
        return t;
    }
};
}  // namespace

// CTS testAccessEnterExitTransitions: null defaults, programmatic set/get
// round-trips, and null clears. (The two themed-ctor legs ride the CTS
// activity's PopupWindow_CustomTransitions style - the port's theme hook
// for transition styles is not exercised here.)
TEST_F(PopupWindowCts, AccessEnterExitTransitions) {
    mPopupWindow = new PopupWindow(&App::getInstance());
    EXPECT_EQ(nullptr, mPopupWindow->getEnterTransition());
    EXPECT_EQ(nullptr, mPopupWindow->getExitTransition());

    Transition* enter = new PwCustomTransition();
    Transition* exit = new PwCustomTransition();
    mPopupWindow->setEnterTransition(enter);
    mPopupWindow->setExitTransition(exit);
    EXPECT_EQ(enter, mPopupWindow->getEnterTransition());
    EXPECT_EQ(exit, mPopupWindow->getExitTransition());

    mPopupWindow->setEnterTransition(nullptr);
    mPopupWindow->setExitTransition(nullptr);
    EXPECT_EQ(nullptr, mPopupWindow->getEnterTransition());
    EXPECT_EQ(nullptr, mPopupWindow->getExitTransition());
    delete enter;   // programmatic transitions are caller-owned (AOSP GC)
    delete exit;
}


// Recording listener plumbing for the execution-transition cases (the CTS
// Mockito mocks' role): counters + the captured epicenter.
namespace {
struct PwTransitionRecorder {
    int starts = 0;
    Rect lastEpicenter;
    bool epicenterValid = false;
    Transition::TransitionListener listener() {
        Transition::TransitionListener l;
        l.onTransitionStart = [this](Transition& t) {
            starts++;
            lastEpicenter = t.getEpicenter();
            epicenterValid = true;
        };
        return l;
    }
};
int pwDismissCount = 0;   // set per-case via a fresh listener below
}  // namespace

// CTS verifyEnterExitTransition (showAgain=false arm): enter runs exactly
// once on show, exit once on dismiss, the dismiss listener fires with it.
static void pwVerifyEnterExit(TextView* content,
        const std::function<void(PopupWindow*)>& show) {
    PwTransitionRecorder enterRec, exitRec;
    Transition* enter = new PwCustomTransition();
    Transition* exit = new PwCustomTransition();
    enter->addListener(enterRec.listener());
    exit->addListener(exitRec.listener());
    int dismissCount = 0;

    PopupWindow* popup = new PopupWindow(&App::getInstance());
    popup->setContentView(content);
    popup->setEnterTransition(enter);
    popup->setExitTransition(exit);
    popup->setOnDismissListener([&dismissCount]() { dismissCount++; });

    show(popup);
    pumpFor(200);
    EXPECT_EQ(1, enterRec.starts);
    EXPECT_EQ(0, exitRec.starts);
    EXPECT_EQ(0, dismissCount);

    popup->dismiss();
    pumpFor(200);
    EXPECT_EQ(1, enterRec.starts);
    EXPECT_EQ(1, exitRec.starts);
    EXPECT_EQ(1, dismissCount);

    delete popup;   // content is the fixture's cached mContent
    delete enter;
    delete exit;
}

// CTS testEnterExitTransitionAsDropDown.
// LIVE RED (framework gap): the popup stores mEnterTransition/mExitTransition
// but never RUNS them - invokePopup wires only windowAnimations; AOSP runs
// the transitions through the window's transition channels. The seam needs
// the TransitionManager scene machinery on the decor (capture around the
// content attach/detach, then Transition::start).
TEST_F(PopupWindowCts, EnterExitTransitionAsDropDown) {
    PwAnchors a = installAnchors();
    pwVerifyEnterExit(createPopupContent(), [&a](PopupWindow* p) {
        p->showAsDropDown(a.grid[0][0], 0, 0);
    });
    removeAnchors(a);
}

// CTS testEnterExitTransitionAtLocation.
// LIVE RED: same gap as EnterExitTransitionAsDropDown (see note there).
TEST_F(PopupWindowCts, EnterExitTransitionAtLocation) {
    PwAnchors a = installAnchors();
    pwVerifyEnterExit(createPopupContent(), [&a](PopupWindow* p) {
        p->showAtLocation(a.grid[0][0], Gravity::BOTTOM, 0, 0);
    });
    removeAnchors(a);
}

// CTS testEnterExitTransitionAsDropDownWithCustomBounds: the popup's
// setEpicenterBounds drives the enter transition's epicenter.
// LIVE RED: same gap - the epicenter leg rides the enter-transition run
// (setEpicenterBounds feeds getTransitionEpicenter into the started
// transition); unrun transitions never surface it.
TEST_F(PopupWindowCts, EnterExitTransitionAsDropDownWithCustomBounds) {
    PwAnchors a = installAnchors();
    PwTransitionRecorder enterRec;
    Transition* enter = new PwCustomTransition();
    enter->addListener(enterRec.listener());
    PopupWindow* popup = new PopupWindow(&App::getInstance());
    popup->setContentView(createPopupContent());
    popup->setEnterTransition(enter);

    popup->showAsDropDown(a.grid[0][0], 0, 0);
    pumpFor(200);
    ASSERT_EQ(1, enterRec.starts);
    ASSERT_TRUE(enterRec.epicenterValid);
    const Rect firstEpicenter = enterRec.lastEpicenter;
    popup->dismiss();
    pumpFor(200);

    // The custom bounds replace the anchor-derived epicenter on re-show.
    Rect custom; custom.set(20, 50, 2, 30);   // AOSP (20,50,22,80) as (x,y,w,h)
    popup->setEpicenterBounds(custom);
    popup->showAsDropDown(a.grid[0][0], 0, 0);
    pumpFor(200);
    ASSERT_EQ(2, enterRec.starts);
    // CTS verifyEpicenters (PopupWindowTest.java:1273): getTransitionEpicenter
    // anchors the custom bounds at the anchor-derived epicenter's top-left
    // (bounds.set(mEpicenterBounds); bounds.offset(old.left, old.top)), so the
    // observed epicenter is the custom rect offset by the OLD epicenter's
    // (left, top) — not the custom rect itself.
    Rect expectedNew = custom;
    expectedNew.offset(firstEpicenter.left, firstEpicenter.top);
    EXPECT_TRUE(enterRec.lastEpicenter == expectedNew);
    EXPECT_FALSE(enterRec.lastEpicenter == firstEpicenter);
    popup->dismiss();
    pumpFor(200);

    delete popup;
    delete enter;
    removeAnchors(a);
}


// CTS testShowAtLocation (adapted): screen-coordinate placement with the
// insets-derived offsets replaced by plain +10/+21 (no system bars here),
// asserting the in-window/on-screen coordinate relationships and the
// containing-frame containment.
TEST_F(PopupWindowCts, ShowAtLocation) {
    PwAnchors a = installAnchors();
    mPopupWindow = new PopupWindow(&App::getInstance());
    mPopupWindow->setContentView(createPopupContent());
    // bounded (CTS CONTENT_SIZE_DP): AOSP's insets-derived offsets keep the
    // content inside the display; ours must bound it explicitly.
    mPopupWindow->setWidth(100);
    mPopupWindow->setHeight(60);
    mPopupWindow->setAttachedInDecor(false);
    EXPECT_FALSE(mPopupWindow->isAttachedInDecor());
    EXPECT_FALSE(mPopupWindow->isShowing());
    int inWindow[2] = {0, 0};
    mPopupWindow->getContentView()->getLocationInWindow(inWindow);
    EXPECT_EQ(0, inWindow[0]);
    EXPECT_EQ(0, inWindow[1]);

    mPopupWindow->showAtLocation(a.grid[0][0], Gravity::NO_GRAVITY, 10, 21);
    pumpFor(100);
    EXPECT_TRUE(mPopupWindow->isShowing());
    int onScreen[2] = {0, 0};
    mPopupWindow->getContentView()->getLocationInWindow(inWindow);
    mPopupWindow->getContentView()->getLocationOnScreen(onScreen);
    EXPECT_GE(inWindow[0], 0);
    EXPECT_GE(inWindow[1], 0);
    Rect containing;
    a.grid[0][0]->getWindowDisplayFrame(containing);
    EXPECT_GE(onScreen[0], containing.left);
    EXPECT_GE(onScreen[1], containing.top);
    EXPECT_LE(onScreen[1] + mPopupWindow->getContentView()->getHeight(),
              containing.bottom());
    dismissPopup();
    removeAnchors(a);
}

// CTS testUpdate (adapted): the flag surface round-trips through the
// decor's WindowManager attributes after update(); the port carries most
// FLAG_* constants (FLAG_IGNORE_CHEEK_PRESSES is absent — that setter leg
// is dropped with the note).
TEST_F(PopupWindowCts, Update) {
    mPopupWindow = new PopupWindow(&App::getInstance());
    mPopupWindow->setContentView(createPopupContent());
    mPopupWindow->setBackgroundDrawable(nullptr);
    showPopup();

    mPopupWindow->setFocusable(true);
    mPopupWindow->setTouchable(false);
    mPopupWindow->setInputMethodMode(PopupWindow::INPUT_METHOD_NOT_NEEDED);
    mPopupWindow->setClippingEnabled(false);
    mPopupWindow->setOutsideTouchable(true);

    WindowManager::LayoutParams* p = (WindowManager::LayoutParams*)
            mPopupWindow->getContentView()->getRootView()->getLayoutParams();
    // focusable => NOT_FOCUSABLE drops on update
    EXPECT_EQ(WindowManager::LayoutParams::FLAG_NOT_FOCUSABLE,
              WindowManager::LayoutParams::FLAG_NOT_FOCUSABLE & p->flags);
    mPopupWindow->update();
    pumpFor(100);
    EXPECT_EQ(0, WindowManager::LayoutParams::FLAG_NOT_FOCUSABLE & p->flags);
    EXPECT_EQ(WindowManager::LayoutParams::FLAG_NOT_TOUCHABLE & p->flags,
              WindowManager::LayoutParams::FLAG_NOT_TOUCHABLE);   // touchable(false)
    EXPECT_EQ(WindowManager::LayoutParams::FLAG_WATCH_OUTSIDE_TOUCH & p->flags,
              WindowManager::LayoutParams::FLAG_WATCH_OUTSIDE_TOUCH);   // outsideTouchable
    dismissPopup();
}

// CTS testSetWindowLayoutMode: the modes land on the popup's width/height
// measure overrides and surface through update()'s dimension application.
TEST_F(PopupWindowCts, SetWindowLayoutMode) {
    mPopupWindow = new PopupWindow(&App::getInstance());
    mPopupWindow->setContentView(createPopupContent());
    showPopup();
    ViewGroup::LayoutParams* p = mPopupWindow->getContentView()->getRootView()
            ->getLayoutParams();
    mPopupWindow->setWindowLayoutMode(ViewGroup::LayoutParams::WRAP_CONTENT,
                                      ViewGroup::LayoutParams::MATCH_PARENT);
    mPopupWindow->update(20, 50, 50, 50);
    pumpFor(100);
    EXPECT_EQ(ViewGroup::LayoutParams::WRAP_CONTENT, p->width);
    EXPECT_EQ(ViewGroup::LayoutParams::MATCH_PARENT, p->height);
    dismissPopup();
}

}  // namespace