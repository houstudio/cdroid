// Port of AOSP CTS View_InitialFocusTest (android-16) — the initial-focus
// contract of an inflated hierarchy.
// Source: cts/tests/tests/view/src/android/view/cts/View_InitialFocusTest.java.
//
// All 4 @Test methods EXECUTABLE:
//   testNoInitialFocus ... NoInitialFocus      (touch mode grants no initial
//                                              focus; first TAB -> focusable1)
//   testDefaultFocus .... DefaultFocus         (focusedByDefault focusable2
//                                              wins the TAB restore)
//   testInitialFocus ... InitialFocus          (<requestFocus/> + focusedByDefault
//                                              -> focusable3 focused at inflate)
//   testClearFocus ...... ClearFocus           (focus/clearFocus round trip)
//
// CDROID mappings:
//   - FocusHandlingCtsActivity's content (focus_handling_layout.xml) is
//     code-built: the RelativeLayout main_view with the four plain views and
//     the auto_test_area LinearLayout (dp sizes inlined as px).
//   - The three INFLATED layouts are real XML assets under
//     tests/gui/assets/layout/ — the cases are exactly about XML attributes
//     (focusable / focusedByDefault / <requestFocus/>), and the CDROID
//     inflater ports all three (layoutinflater.cc:432-452 keeps AOSP's
//     pendingRequestFocus -> parent->restoreDefaultFocus() tail).
//   - instrumentation.sendKeyDownUpSync(TAB) -> a DOWN+UP KeyEvent pair
//     through Window::processKeyEvent (the actv sendKey pattern): the DOWN
//     rides checkForLeavingTouchModeAndConsume (cdwindow.cc:1298), TAB is a
//     navigation key, so it leaves touch mode and CONSUMES the key when that
//     placed a new focus — exactly the AOSP EarlyPostImeInputStage path.
//   - instrumentation.setInTouchMode(true) (the @Before) ->
//     stage()->ensureTouchMode(true) in SetUp; TearDown restores it (the
//     shared stage convention).
//   - activity.getWindow().getDecorView() -> GUIEnvironment::stage() (the
//     Window IS the root view of the tree).
#include <gtest/gtest.h>
#include <cdroid.h>
#include <guienvironment.h>
#include "R.h"
#include <view/layoutinflater.h>
#include <view/viewgroup.h>
#include <widget/relativelayout.h>
#include <widget/linearlayout.h>
#include <widget/framelayout.h>
#include <utility>

using namespace cdroid;

namespace {

/* Code-built focus_handling_layout.xml: plain (non-focusable) views + the
 * auto_test_area the per-case layouts inflate into. AOSP sizes are dp; the
 * port inlines px (density-independent intent, exact geometry unasserted). */
constexpr int ID_MAIN_VIEW = 0x1000;
constexpr int ID_VIEW1 = 0x1001;
constexpr int ID_VIEW2 = 0x1002;
constexpr int ID_VIEW3 = 0x1003;
constexpr int ID_VIEW4 = 0x1004;
constexpr int ID_AUTO_TEST_AREA = 0x1005;

/* AOSP sendKeyDownUpSync (View_InitialFocusTest.java:78): one TAB down+up
 * pair through the window's key entry. */
void sendTabKey() {
    KeyEvent* down = KeyEvent::obtain(0, 0, KeyEvent::ACTION_DOWN,
            KeyEvent::KEYCODE_TAB, 0, 0, 0, 0, 0, InputDevice::SOURCE_KEYBOARD);
    GUIEnvironment::stage()->processKeyEvent(*down);
    delete down;
    KeyEvent* up = KeyEvent::obtain(0, 10, KeyEvent::ACTION_UP,
            KeyEvent::KEYCODE_TAB, 0, 0, 0, 0, 0, InputDevice::SOURCE_KEYBOARD);
    GUIEnvironment::stage()->processKeyEvent(*up);
    delete up;
}

class InitialFocusCts : public testing::Test {
protected:
    Context* mCtx = &App::getInstance();
    RelativeLayout* mMainView = nullptr;
    LinearLayout* mTestArea = nullptr;
    ViewGroup* mPanel = nullptr;
    int mPanelDescendantFocusability = ViewGroup::FOCUS_BEFORE_DESCENDANTS;

    void SetUp() override {
        /* @Before (View_InitialFocusTest.java:61-68), two pieces:
         *  - Assume.assumeTrue(hasSystemFeature(FEATURE_TOUCHSCREEN)) (:64-65)
         *    is DROPPED by mapping: AOSP skips the whole class on touchscreen-
         *    less devices because the cases enter touch mode and tap TAB out
         *    of it; the port's single stage is always touchscreen-capable
         *    (InputEventSource owns the touch device registry the stage
         *    boots with), so the guard is vacuous here — no skip condition
         *    exists to evaluate.
         *  - instrumentation.setInTouchMode(true) (:67) — every case starts
         *    in touch mode (the shared stage may have been left non-touch by
         *    an earlier suite). */
        GUIEnvironment::stage()->ensureTouchMode(true);
        /* Stage parity: AOSP's DecorView contains ONLY the activity tree.
         * The shared stage also carries the results pane (index 0, BEFORE the
         * content pane) — its focusable list would otherwise WIN the
         * leave-touch-mode restore walk (observed: the first TAB handed
         * focus to the results pane's list instead of focusable1). Block it
         * for the case; restore the default in TearDown. */
        mPanel = GUIEnvironment::panel();
        if (mPanel != nullptr) {
            mPanelDescendantFocusability = mPanel->getDescendantFocusability();
            mPanel->setDescendantFocusability(ViewGroup::FOCUS_BLOCK_DESCENDANTS);
        }

        mMainView = new RelativeLayout(mCtx);
        mMainView->setId(ID_MAIN_VIEW);
        mMainView->setFitsSystemWindows(true);   // fitsSystemWindows="true"

        auto addPlainView = [this](int id, int w, int h) {
            auto* v = new View(mCtx);
            v->setId(id);
            auto* lp = new RelativeLayout::LayoutParams(w, h);
            mMainView->addView(v, lp);
            return v;
        };
        View* view1 = addPlainView(ID_VIEW1, 50, 30);
        View* view2 = addPlainView(ID_VIEW2, 50, 30);
        View* view3 = addPlainView(ID_VIEW3, 50, 30);
        View* view4 = addPlainView(ID_VIEW4, 50, 30);
        view2->setNextFocusLeftId(ID_VIEW1);   // nextFocusLeft="@id/view1"
        view3->setNextFocusUpId(ID_VIEW1);     // nextFocusUp="@id/view1"
        view4->setNextFocusUpId(ID_VIEW2);     // nextFocusUp="@id/view2"
        view4->setNextFocusLeftId(ID_VIEW3);   // nextFocusLeft="@id/view3"
        ((RelativeLayout::LayoutParams*)view2->getLayoutParams())
                ->addRule(RelativeLayout::RIGHT_OF, ID_VIEW1);
        ((RelativeLayout::LayoutParams*)view2->getLayoutParams())
                ->addRule(RelativeLayout::ALIGN_TOP, ID_VIEW1);
        ((RelativeLayout::LayoutParams*)view3->getLayoutParams())
                ->addRule(RelativeLayout::BELOW, ID_VIEW1);
        ((RelativeLayout::LayoutParams*)view3->getLayoutParams())
                ->addRule(RelativeLayout::ALIGN_LEFT, ID_VIEW1);
        ((RelativeLayout::LayoutParams*)view4->getLayoutParams())
                ->addRule(RelativeLayout::RIGHT_OF, ID_VIEW3);
        ((RelativeLayout::LayoutParams*)view4->getLayoutParams())
                ->addRule(RelativeLayout::ALIGN_TOP, ID_VIEW3);
        ((RelativeLayout::LayoutParams*)view4->getLayoutParams())
                ->addRule(RelativeLayout::ALIGN_RIGHT, ID_VIEW2);

        mTestArea = new LinearLayout(mCtx);
        mTestArea->setId(ID_AUTO_TEST_AREA);
        mTestArea->setOrientation(LinearLayout::VERTICAL);
        auto* areaLp = new RelativeLayout::LayoutParams(
                ViewGroup::LayoutParams::MATCH_PARENT, 200);
        areaLp->addRule(RelativeLayout::BELOW, ID_VIEW4);
        areaLp->addRule(RelativeLayout::ALIGN_PARENT_LEFT);
        mMainView->addView(mTestArea, areaLp);

        /* Explicit geometry + a traversal BEFORE any focus machinery: a
         * requestFocus ahead of the first layout swallows the traversal (the
         * actv-fixture lesson). */
        GUIEnvironment::content()->addView(mMainView,
                new FrameLayout::LayoutParams(600, 400));
        pumpFor(80);
    }

    void TearDown() override {
        if (mPanel != nullptr) {
            mPanel->setDescendantFocusability(mPanelDescendantFocusability);
            mPanel = nullptr;
        }
        GUIEnvironment::stage()->ensureTouchMode(true);
        GUIEnvironment::content()->removeView(mMainView);
        delete mMainView;
        mMainView = nullptr;
        mTestArea = nullptr;
        pumpFor(50);
    }

    /* AOSP getInitialAndFirstFocus (View_InitialFocusTest.java:70-81): inflate
     * into auto_test_area, read the focus before and after one TAB. */
    std::pair<View*, View*> getInitialAndFirstFocus(int layoutRes) {
        LayoutInflater::from(mCtx)->inflate(layoutRes, mTestArea);
        pumpFor(80);   // instrumentation.waitForIdleSync: the layout pass
        View* initial = mMainView->findFocus();
        sendTabKey();  // leaves touch-mode
        View* first = mMainView->findFocus();
        return {initial, first};
    }
};

// CTS testNoInitialFocus (View_InitialFocusTest.java:83-89): no initial
// focus in touch mode; the first TAB lands on focusable1.
TEST_F(InitialFocusCts, NoInitialFocus) {
    auto result = getInitialAndFirstFocus(gui_test::R::layout::focus_handling_focusables);
    EXPECT_EQ(nullptr, result.first);
    EXPECT_EQ(mMainView->findViewById(gui_test::R::id::focusable1), result.second);
}

// CTS testDefaultFocus (View_InitialFocusTest.java:91-97).
TEST_F(InitialFocusCts, DefaultFocus) {
    auto result = getInitialAndFirstFocus(gui_test::R::layout::focus_handling_default_focus);
    EXPECT_EQ(nullptr, result.first);
    EXPECT_EQ(mMainView->findViewById(gui_test::R::id::focusable2), result.second);
}

// CTS testInitialFocus (View_InitialFocusTest.java:99-104).
TEST_F(InitialFocusCts, InitialFocus) {
    auto result = getInitialAndFirstFocus(gui_test::R::layout::focus_handling_initial_focus);
    EXPECT_EQ(mMainView->findViewById(gui_test::R::id::focusable3), result.first);
}

// CTS testClearFocus (View_InitialFocusTest.java:106-117).
TEST_F(InitialFocusCts, ClearFocus) {
    View* v1 = mMainView->findViewById(ID_VIEW1);
    ASSERT_NE(nullptr, v1);
    v1->setFocusableInTouchMode(true);
    EXPECT_FALSE(v1->isFocused());
    EXPECT_TRUE(v1->requestFocus());
    EXPECT_TRUE(v1->isFocused());
    v1->clearFocus();
    EXPECT_EQ(nullptr, GUIEnvironment::stage()->findFocus());
}

}  // namespace
