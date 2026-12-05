// Port of AOSP CTS View_FocusHandlingTest (android-16 r4 tree):
//   tests/tests/view/src/android/view/cts/View_FocusHandlingTest.java
//   + FocusHandlingCtsActivity (focus_handling_layout.xml /
//   focus_handling_auto_layout.xml), rebuilt in code.
//
// Fixture translation: the activity's RelativeLayout (main_view, with the
// four 50dp x 30dp views in a 2x2 grid and the auto_test_area LinearLayout
// below) becomes a vertical LinearLayout root in a private Window (the
// RequestFocusTest pattern) — same geometry:
//   view1(0,0)  view2(50,0)
//   view3(0,30) view4(50,30)
//   auto_test_area(0,60+, MATCH x 200)
// The inflated focus_handling_auto_layout views are rebuilt with the XML
// attribute equivalents (focusable=auto -> setFocusable(FOCUSABLE_AUTO),
// clickable=true -> setClickable(true), focusableInTouchMode=true ->
// setFocusableInTouchMode(true)). The CTS's @UiThreadTest bodies run on the
// gtest main thread (already the UI thread); runOnUiThread+waitForIdleSync
// pairs become direct calls + pumpUntilIdle.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <guienvironment.h>
#include <view/view.h>
#include <view/viewgroup.h>
#include <widget/button.h>
#include <widget/framelayout.h>
#include <widget/linearlayout.h>
#include <widget/relativelayout.h>

using namespace cdroid;

namespace {

// R.id.* stand-ins for focus_handling_layout.xml.
constexpr int MAIN_VIEW_ID   = 0x00080010;
constexpr int VIEW1_ID       = 0x00080011;
constexpr int VIEW2_ID       = 0x00080012;
constexpr int VIEW3_ID       = 0x00080013;
constexpr int VIEW4_ID       = 0x00080014;
constexpr int AUTO_TEST_AREA_ID = 0x00080015;

class ViewFocusHandlingCts : public testing::Test {
protected:
    Context* mCtx = &App::getInstance();
    Window* mActivity = nullptr;      // FocusHandlingCtsActivity
    LinearLayout* mMain = nullptr;    // R.id.main_view
    View* mV1 = nullptr;              // R.id.view1
    View* mV2 = nullptr;              // R.id.view2
    View* mV3 = nullptr;              // R.id.view3
    View* mV4 = nullptr;              // R.id.view4
    LinearLayout* mAutoTestArea = nullptr; // R.id.auto_test_area

    void SetUp() override {
        mActivity = new Window(mCtx, 0, 0, -1, -1);

        mMain = new LinearLayout(mCtx);
        mMain->setId(MAIN_VIEW_ID);
        mMain->setOrientation(LinearLayout::VERTICAL);
        mMain->setLayoutParams(new ViewGroup::LayoutParams(
                ViewGroup::LayoutParams::MATCH_PARENT,
                ViewGroup::LayoutParams::MATCH_PARENT));

        // The 2x2 grid of 50x30 views: RelativeLayout with four DIRECT
        // children (the CTS layout shape) - the assertions read
        // parent-relative geometry (v2.getLeft()==50, v3.getTop()==30),
        // which only holds when the cells are the container's own children.
        RelativeLayout* grid = new RelativeLayout(mCtx);
        grid->setLayoutParams(new RelativeLayout::LayoutParams(
                ViewGroup::LayoutParams::WRAP_CONTENT,
                ViewGroup::LayoutParams::WRAP_CONTENT));
        auto addGridCell = [this, grid](int id, const std::vector<std::pair<int,int>>& rules) {
            View* v = new View(mCtx);
            v->setId(id);
            RelativeLayout::LayoutParams* lp = new RelativeLayout::LayoutParams(50, 30);
            for (auto& [verb, subject] : rules) lp->addRule(verb, subject);
            v->setLayoutParams(lp);
            grid->addView(v);
            return v;
        };
        mV1 = addGridCell(VIEW1_ID, {{RelativeLayout::ALIGN_PARENT_TOP, RelativeLayout::LTRUE},
                                     {RelativeLayout::ALIGN_PARENT_LEFT, RelativeLayout::LTRUE}});
        mV2 = addGridCell(VIEW2_ID, {{RelativeLayout::RIGHT_OF, VIEW1_ID},
                                     {RelativeLayout::ALIGN_PARENT_TOP, RelativeLayout::LTRUE}});
        mV3 = addGridCell(VIEW3_ID, {{RelativeLayout::BELOW, VIEW1_ID},
                                     {RelativeLayout::ALIGN_PARENT_LEFT, RelativeLayout::LTRUE}});
        mV4 = addGridCell(VIEW4_ID, {{RelativeLayout::RIGHT_OF, VIEW3_ID},
                                     {RelativeLayout::BELOW, VIEW2_ID}});
        mMain->addView(grid);

        mAutoTestArea = new LinearLayout(mCtx);
        mAutoTestArea->setId(AUTO_TEST_AREA_ID);
        mAutoTestArea->setOrientation(LinearLayout::VERTICAL);
        mAutoTestArea->setLayoutParams(new LinearLayout::LayoutParams(
                ViewGroup::LayoutParams::MATCH_PARENT, 200));
        mMain->addView(mAutoTestArea);

        mActivity->addView(mMain);
        const int w = mActivity->getWidth() > 0 ? mActivity->getWidth() : 480;
        const int h = mActivity->getHeight() > 0 ? mActivity->getHeight() : 800;
        mMain->measure(MeasureSpec::makeMeasureSpec(w, MeasureSpec::EXACTLY),
                MeasureSpec::makeMeasureSpec(h, MeasureSpec::AT_MOST));
        mMain->layout(0, 0, w, mMain->getMeasuredHeight());
        pumpUntilIdle(300);
        ASSERT_EQ(0, mV1->getLeft());
        ASSERT_EQ(0, mV1->getTop());
        ASSERT_EQ(50, mV2->getLeft());
        ASSERT_EQ(30, mV3->getTop());
        ASSERT_EQ(50, mV4->getLeft());
    }

    void TearDown() override { pumpFor(50); }

    View* addGridCell(ViewGroup* column, int id) {
        View* v = new View(mCtx);
        v->setId(id);
        v->setLayoutParams(new LinearLayout::LayoutParams(50, 30));
        column->addView(v);
        return v;
    }

    // CTS isZeroSize.
    static bool isZeroSize(View* view) {
        return view->getWidth() <= 0 || view->getHeight() <= 0;
    }

    Button* newTestButton(ViewGroup* parent, int w, int h) {
        // AOSP Button is focusable by default; the port's Button resolves
        // FOCUSABLE_AUTO + not-clickable -> NOT focusable, so the AOSP
        // default is restored explicitly.
        Button* b = new Button(mCtx);
        b->setFocusable(true);
        b->setLayoutParams(new ViewGroup::LayoutParams(w, h));
        parent->addView(b);
        return b;
    }
};

// CTS testFocusHandling.
TEST_F(ViewFocusHandlingCts, FocusHandling) {
    mActivity->ensureTouchMode(false); // instrumentation.setInTouchMode(false)

    ASSERT_NE(nullptr, mV1);
    ASSERT_NE(nullptr, mV2);
    ASSERT_NE(nullptr, mV3);
    ASSERT_NE(nullptr, mV4);

    // test isFocusable and setFocusable
    ASSERT_FALSE(mV1->isFocusable());
    ASSERT_FALSE(mV2->isFocusable());
    ASSERT_FALSE(mV3->isFocusable());
    ASSERT_FALSE(mV4->isFocusable());

    mV1->setFocusable(true);
    mV2->setFocusable(true);
    mV3->setFocusable(true);
    mV4->setFocusable(true);

    ASSERT_TRUE(mV1->isFocusable());
    ASSERT_TRUE(mV2->isFocusable());
    ASSERT_TRUE(mV3->isFocusable());
    ASSERT_TRUE(mV4->isFocusable());

    mV1->setNextFocusRightId(VIEW2_ID);
    mV1->setNextFocusDownId(VIEW3_ID);

    mV2->setNextFocusLeftId(VIEW1_ID);
    mV2->setNextFocusDownId(VIEW4_ID);

    mV3->setNextFocusRightId(VIEW4_ID);
    mV3->setNextFocusUpId(VIEW1_ID);

    mV4->setNextFocusLeftId(VIEW3_ID);
    mV4->setNextFocusUpId(VIEW2_ID);

    // test getNextFocus***Id
    ASSERT_EQ(VIEW2_ID, mV1->getNextFocusRightId());
    ASSERT_EQ(VIEW3_ID, mV1->getNextFocusDownId());

    ASSERT_EQ(VIEW1_ID, mV2->getNextFocusLeftId());
    ASSERT_EQ(VIEW4_ID, mV2->getNextFocusDownId());

    ASSERT_EQ(VIEW1_ID, mV3->getNextFocusUpId());
    ASSERT_EQ(VIEW4_ID, mV3->getNextFocusRightId());

    ASSERT_EQ(VIEW2_ID, mV4->getNextFocusUpId());
    ASSERT_EQ(VIEW3_ID, mV4->getNextFocusLeftId());

    // test focusSearch
    ASSERT_EQ(mV2, mV1->focusSearch(View::FOCUS_RIGHT));
    ASSERT_EQ(mV3, mV1->focusSearch(View::FOCUS_DOWN));

    ASSERT_EQ(mV1, mV2->focusSearch(View::FOCUS_LEFT));
    ASSERT_EQ(mV4, mV2->focusSearch(View::FOCUS_DOWN));

    ASSERT_EQ(mV1, mV3->focusSearch(View::FOCUS_UP));
    ASSERT_EQ(mV4, mV3->focusSearch(View::FOCUS_RIGHT));

    ASSERT_EQ(mV2, mV4->focusSearch(View::FOCUS_UP));
    ASSERT_EQ(mV3, mV4->focusSearch(View::FOCUS_LEFT));

    ASSERT_TRUE(mV1->requestFocus());
    ASSERT_TRUE(mV1->hasFocus());
    ASSERT_FALSE(mV2->hasFocus());
    ASSERT_FALSE(mV3->hasFocus());
    ASSERT_FALSE(mV4->hasFocus());

    mV1->setVisibility(View::INVISIBLE);
    ASSERT_FALSE(mV1->hasFocus());
    ASSERT_TRUE(mV2->hasFocus());
    ASSERT_FALSE(mV3->hasFocus());
    ASSERT_FALSE(mV4->hasFocus());

    mV2->setVisibility(View::INVISIBLE);
    ASSERT_FALSE(mV1->hasFocus());
    ASSERT_FALSE(mV2->hasFocus());
    ASSERT_TRUE(mV3->hasFocus());
    ASSERT_FALSE(mV4->hasFocus());

    mV3->setVisibility(View::INVISIBLE);
    ASSERT_FALSE(mV1->isFocused());
    ASSERT_FALSE(mV2->isFocused());
    ASSERT_FALSE(mV3->isFocused());
    ASSERT_TRUE(mV4->isFocused());

    mV4->setVisibility(View::INVISIBLE);
    ASSERT_FALSE(mV1->isFocused());
    ASSERT_FALSE(mV2->isFocused());
    ASSERT_FALSE(mV3->isFocused());
    ASSERT_FALSE(mV4->isFocused());

    mV1->setVisibility(View::VISIBLE);
    mV2->setVisibility(View::VISIBLE);
    mV3->setVisibility(View::VISIBLE);
    mV4->setVisibility(View::VISIBLE);
    ASSERT_TRUE(mV1->isFocused());
    ASSERT_FALSE(mV2->isFocused());
    ASSERT_FALSE(mV3->isFocused());
    ASSERT_FALSE(mV4->isFocused());

    mV1->requestFocus();
    ASSERT_TRUE(mV1->isFocused());

    // test scenario: a view will not actually take focus if it is not focusable
    mV2->setFocusable(false);
    mV3->setFocusable(false);

    ASSERT_TRUE(mV1->isFocusable());
    ASSERT_FALSE(mV2->isFocusable());
    ASSERT_FALSE(mV3->isFocusable());
    ASSERT_TRUE(mV4->isFocusable());

    mV1->setVisibility(View::INVISIBLE);
    ASSERT_FALSE(mV1->hasFocus());
    ASSERT_FALSE(mV2->hasFocus());
    ASSERT_FALSE(mV3->hasFocus());
    ASSERT_TRUE(mV4->hasFocus());

    // compare isFocusable and hasFocusable
    ASSERT_TRUE(mV1->isFocusable());
    ASSERT_FALSE(mV1->hasFocusable());

    // test requestFocus
    mV1->setVisibility(View::VISIBLE);
    mV2->setFocusable(true);
    mV3->setFocusable(true);

    ASSERT_TRUE(mV1->hasFocusable());
    ASSERT_TRUE(mV2->hasFocusable());
    ASSERT_TRUE(mV3->hasFocusable());
    ASSERT_TRUE(mV4->hasFocusable());

    ASSERT_TRUE(mV2->requestFocus(View::FOCUS_UP));
    ASSERT_FALSE(mV1->hasFocus());
    ASSERT_TRUE(mV2->hasFocus());
    ASSERT_FALSE(mV3->hasFocus());
    ASSERT_FALSE(mV4->hasFocus());

    ASSERT_TRUE(mV1->requestFocus(View::FOCUS_LEFT, nullptr));
    ASSERT_TRUE(mV1->hasFocus());
    ASSERT_FALSE(mV2->hasFocus());
    ASSERT_FALSE(mV3->hasFocus());
    ASSERT_FALSE(mV4->hasFocus());

    ASSERT_TRUE(mV3->requestFocus());
    ASSERT_FALSE(mV1->hasFocus());
    ASSERT_FALSE(mV2->hasFocus());
    ASSERT_TRUE(mV3->hasFocus());
    ASSERT_FALSE(mV4->hasFocus());

    ASSERT_TRUE(mV4->requestFocusFromTouch());
    ASSERT_FALSE(mV1->hasFocus());
    ASSERT_FALSE(mV2->hasFocus());
    ASSERT_FALSE(mV3->hasFocus());
    ASSERT_TRUE(mV4->hasFocus());

    // test clearFocus
    mV4->clearFocus();
    ASSERT_TRUE(mV1->hasFocus());
    ASSERT_FALSE(mV2->hasFocus());
    ASSERT_FALSE(mV3->hasFocus());
    ASSERT_FALSE(mV4->hasFocus());

    ASSERT_EQ(mV1, mV1->findFocus());
    ASSERT_EQ(nullptr, mV2->findFocus());
    ASSERT_EQ(nullptr, mV3->findFocus());
    ASSERT_EQ(nullptr, mV4->findFocus());

    // test visibility with a nested focusable
    ViewGroup* vg = mAutoTestArea;
    vg->setVisibility(View::INVISIBLE);
    View* sub = new View(mCtx);
    vg->addView(sub, 10, 10);
    sub->setFocusable(View::FOCUSABLE);
    for (View* v : {mV1, mV2, mV3, mV4}) {
        v->setFocusable(false);
    }
    ASSERT_EQ(nullptr, vg->getRootView()->findFocus());
    vg->setVisibility(View::VISIBLE);
    ASSERT_EQ(sub, vg->getRootView()->findFocus());
}

// CTS testEnabledHandling.
TEST_F(ViewFocusHandlingCts, EnabledHandling) {
    mActivity->ensureTouchMode(false);

    for (View* v : {mV1, mV2, mV3, mV4}) v->setFocusable(true);

    ASSERT_TRUE(mV1->requestFocus());

    // disabled view should not be focusable
    ASSERT_TRUE(mV1->hasFocus());
    mV1->setEnabled(false);
    ASSERT_FALSE(mV1->hasFocus());
    mV1->requestFocus();
    ASSERT_FALSE(mV1->hasFocus());
    mV1->setEnabled(true);
    mV1->requestFocus();
    ASSERT_TRUE(mV1->hasFocus());

    // an enabled view should not take focus if not visible OR not enabled
    mV1->setEnabled(false);
    mV1->setVisibility(View::INVISIBLE);
    ASSERT_FALSE(mV1->hasFocus());
    mV1->setEnabled(true);
    mV1->requestFocus();
    ASSERT_FALSE(mV1->hasFocus());
    mV1->setEnabled(false);
    mV1->setVisibility(View::VISIBLE);
    mV1->requestFocus();
    ASSERT_FALSE(mV1->hasFocus());
    mV1->setEnabled(true);
    mV1->requestFocus();
    ASSERT_TRUE(mV1->hasFocus());

    // test hasFocusable. The CTS parent is the activity's main_view (the
    // direct parent of all four views); in this fixture v1's parent is the
    // left grid column — same role (a plain group whose only focusables are
    // the grid views).
    ViewGroup* parent = (ViewGroup*) mV1->getParent();
    ASSERT_TRUE(parent->hasFocusable());
    for (View* v : {mV1, mV2, mV3, mV4}) v->setEnabled(false);
    ASSERT_FALSE(mV1->isFocused());
    ASSERT_FALSE(mV2->isFocused());
    ASSERT_FALSE(mV3->isFocused());
    ASSERT_FALSE(mV4->isFocused());
    ASSERT_FALSE(parent->hasFocusable());

    // a view enabled while nothing has focus should get focus if not in touch mode.
    mActivity->ensureTouchMode(false);
    for (View* v : {mV1, mV2, mV3, mV4}) v->setEnabled(true);
    ASSERT_EQ(true, mV1->isFocused());

    // enabled state is restricted to the view only (not children)
    mV2->requestFocus();
    ((ViewGroup*) mV2->getParent())->setEnabled(false);
    ASSERT_TRUE(mV2->isFocused());
}

// CTS testSizeHandling: requestFocus before first layout + zero-size focus
// rules through the real frame driver.
TEST_F(ViewFocusHandlingCts, SizeHandling) {
    mActivity->ensureTouchMode(false);

    View* v5 = new Button(mCtx);
    ViewGroup* layout = mAutoTestArea;
    v5->setFocusable(true); // AOSP button default (see fixture note)

    // Test requestFocus before first layout focuses if non-0 size
    layout->addView(v5, 30, 30);
    ASSERT_TRUE(isZeroSize(v5));
    ASSERT_TRUE(v5->requestFocus());
    pumpUntilIdle(300);
    ASSERT_FALSE(isZeroSize(v5));
    ASSERT_TRUE(v5->isFocused());

    // Test resize to 0 defocuses
    v5->setRight(v5->getLeft());
    ASSERT_EQ(0, v5->getWidth());
    pumpUntilIdle(300);
    ASSERT_TRUE(isZeroSize(v5));
    ASSERT_FALSE(v5->isFocused());

    // Test requestFocus on laid-out 0-size fails
    ASSERT_FALSE(v5->requestFocus());

    layout->removeAllViews();

    // Test requestFocus before first layout focuses a child if non-0 size
    LinearLayout* ll0 = new LinearLayout(mCtx);
    ll0->setFocusable(true);
    ll0->setDescendantFocusability(ViewGroup::FOCUS_AFTER_DESCENDANTS);
    View* butInScroll = newTestButton(ll0, 40, 40);
    layout->addView(ll0, 100, 100);
    ASSERT_TRUE(isZeroSize(butInScroll));
    ASSERT_TRUE(ll0->requestFocus());
    pumpUntilIdle(300);
    ASSERT_FALSE(isZeroSize(butInScroll));
    ASSERT_TRUE(butInScroll->isFocused());

    // Test focusableViewAvailable on resize to non-0 size
    butInScroll->setRight(v5->getLeft());
    pumpUntilIdle(300);
    ASSERT_TRUE(isZeroSize(butInScroll));
    ASSERT_TRUE(ll0->isFocused());

    layout->removeAllViews();
    delete v5;   // detached earlier; last read was setRight(v5->getLeft()) above
    delete ll0;  // detached by removeAllViews; its buttons die with it (~ViewGroup)
    pumpUntilIdle(300);

    // Test requestFocus before first layout defocuses if still 0 size
    LinearLayout* ll = new LinearLayout(mCtx);
    View* zeroSizeBut = newTestButton(ll, 30, 0);
    layout->addView(ll, 100, 100);
    ASSERT_TRUE(zeroSizeBut->requestFocus());
    pumpUntilIdle(300);
    ASSERT_TRUE(isZeroSize(zeroSizeBut));
    ASSERT_FALSE(zeroSizeBut->isFocused());

    layout->removeAllViews();
    delete ll;   // detached by removeAllViews; zeroSizeBut dies with it
    pumpUntilIdle(300);

    // Test requestFocus before first layout focuses parent if child is still 0 size
    LinearLayout* ll2 = new LinearLayout(mCtx);
    ll2->setFocusable(true);
    ll2->setDescendantFocusability(ViewGroup::FOCUS_AFTER_DESCENDANTS);
    View* zeroButInAfter = newTestButton(ll2, 40, 0);
    // (newTestButton already added it - the second addView was a duplicate
    // that threw 'already has a parent'; 2c review.)
    layout->addView(ll2, 100, 100);
    ASSERT_TRUE(ll2->requestFocus());
    ASSERT_TRUE(zeroButInAfter->isFocused());
    pumpUntilIdle(300);
    ASSERT_TRUE(isZeroSize(zeroButInAfter));
    ASSERT_FALSE(zeroButInAfter->isFocused());
    ASSERT_TRUE(ll2->isFocused());

    layout->removeAllViews();
    delete ll2;  // detached by removeAllViews; zeroButInAfter dies with it
    pumpUntilIdle(300);

    // Test that we don't focus anything above/outside of where we requested focus
    LinearLayout* ll3 = new LinearLayout(mCtx);
    View* outside = newTestButton(ll3, 40, 40);  // newTestButton already attaches
    LinearLayout* sub = new LinearLayout(mCtx);
    View* inside = newTestButton(sub, 30, 0);    // newTestButton already attaches
    // (the CTS creates the buttons unattached and addViews them here with
    //  sizes; the port's newTestButton(parent,w,h) does both, so the second
    //  addView pair was a duplicate that threw 'already has a parent'.)
    ll3->addView(sub, 40, 40);
    layout->addView(ll3, 100, 100);
    ASSERT_TRUE(sub->requestFocus());
    ASSERT_TRUE(inside->isFocused());
    pumpUntilIdle(300);
    ASSERT_TRUE(isZeroSize(inside));
    ASSERT_TRUE(outside->isFocusable() && !isZeroSize(outside));
    ASSERT_EQ(nullptr, layout->getRootView()->findFocus());
}

// CTS testFocusAuto (focus_handling_auto_layout rebuilt with attribute
// equivalents).
TEST_F(ViewFocusHandlingCts, FocusAuto) {
    View* def = new View(mCtx);                          // focusabledefault
    View* auto_ = new View(mCtx);                        // focusableauto
    auto_->setFocusable(View::FOCUSABLE_AUTO);
    View* click = new View(mCtx);                        // onlyclickable
    click->setClickable(true);
    View* clickNotFocus = new View(mCtx);                // clickablenotfocusable
    clickNotFocus->setClickable(true);
    clickNotFocus->setFocusable(false);
    for (View* v : {def, auto_, click, clickNotFocus}) {
        v->setLayoutParams(new ViewGroup::LayoutParams(20, 20));
        mAutoTestArea->addView(v);
    }

    ASSERT_EQ(View::FOCUSABLE_AUTO, auto_->getFocusable());
    ASSERT_FALSE(auto_->isFocusable());
    ASSERT_FALSE(def->isFocusable());
    ASSERT_TRUE(click->isFocusable());
    ASSERT_FALSE(clickNotFocus->isFocusable());

    View* test = new View(mCtx);
    ASSERT_FALSE(test->isFocusable());
    test->setClickable(true);
    ASSERT_TRUE(test->isFocusable());
    test->setFocusable(View::NOT_FOCUSABLE);
    ASSERT_FALSE(test->isFocusable());
    test->setFocusable(View::FOCUSABLE_AUTO);
    ASSERT_TRUE(test->isFocusable());
    test->setClickable(false);
    ASSERT_FALSE(test->isFocusable());

    // Make sure setFocusable(boolean) unsets FOCUSABLE_AUTO.
    auto_->setFocusable(true);
    ASSERT_EQ(View::FOCUSABLE, auto_->getFocusable());
    auto_->setFocusable(View::FOCUSABLE_AUTO);
    ASSERT_EQ(View::FOCUSABLE_AUTO, auto_->getFocusable());
    auto_->setFocusable(false);
    ASSERT_EQ(View::NOT_FOCUSABLE, auto_->getFocusable());

    delete test;
}

// CTS testFocusableInTouchMode.
TEST_F(ViewFocusHandlingCts, FocusableInTouchMode) {
    View* singleView = new View(mCtx);
    ASSERT_FALSE(singleView->isFocusable()) << "Must not be focusable by default";
    singleView->setFocusableInTouchMode(true);
    ASSERT_EQ(View::FOCUSABLE, singleView->getFocusable())
            << "setFocusableInTouchMode(true) must imply explicit focusable";
    delete singleView;

    // focusabletouchmode from focus_handling_auto_layout: the XML attribute
    // focusableInTouchMode="true".
    View* focusTouchModeView = new View(mCtx);
    focusTouchModeView->setFocusableInTouchMode(true);
    ASSERT_EQ(View::FOCUSABLE, focusTouchModeView->getFocusable())
            << "focusableInTouchMode=\"true\" must imply explicit focusable";
    delete focusTouchModeView;
}

namespace {
// CTS testHasFocusable(View) helper body.
static void testHasFocusable(View* view) {
    ASSERT_EQ(View::FOCUSABLE_AUTO, view->getFocusable())
            << "single view was not auto-focusable";
    ASSERT_FALSE(view->hasFocusable()) << "single view unexpectedly hasFocusable";
    ASSERT_FALSE(view->hasExplicitFocusable())
            << "single view unexpectedly hasExplicitFocusable";

    view->setClickable(true);
    ASSERT_TRUE(view->hasFocusable()) << "single view doesn't hasFocusable";
    ASSERT_FALSE(view->hasExplicitFocusable())
            << "single view unexpectedly hasExplicitFocusable";

    view->setClickable(false);
    ASSERT_FALSE(view->hasFocusable()) << "single view unexpectedly hasFocusable";
    ASSERT_FALSE(view->hasExplicitFocusable())
            << "single view unexpectedly hasExplicitFocusable";

    view->setFocusable(View::NOT_FOCUSABLE);
    ASSERT_FALSE(view->hasFocusable()) << "single view unexpectedly hasFocusable";
    ASSERT_FALSE(view->hasExplicitFocusable())
            << "single view unexpectedly hasExplicitFocusable";

    view->setFocusable(View::FOCUSABLE);
    ASSERT_TRUE(view->hasFocusable()) << "single view doesn't hasFocusable";
    ASSERT_TRUE(view->hasExplicitFocusable())
            << "single view doesn't hasExplicitFocusable";

    view->setFocusable(View::FOCUSABLE_AUTO);
    view->setFocusableInTouchMode(true);
    ASSERT_TRUE(view->hasFocusable()) << "single view doesn't hasFocusable";
    ASSERT_TRUE(view->hasExplicitFocusable())
            << "single view doesn't hasExplicitFocusable";
}
} // namespace

// CTS testHasFocusable.
TEST_F(ViewFocusHandlingCts, HasFocusable) {
    ViewGroup* group = mAutoTestArea;

    View* singleView = new View(mCtx);
    group->addView(singleView);

    testHasFocusable(singleView);

    group->removeView(singleView);
    delete singleView;

    View* groupView = new FrameLayout(mCtx);
    group->addView(groupView);

    testHasFocusable(groupView);
}

// CTS testFocusAfterDescendantsTransfer.
TEST_F(ViewFocusHandlingCts, FocusAfterDescendantsTransfer) {
    mActivity->ensureTouchMode(false);
    ViewGroup* group = mAutoTestArea;
    ViewGroup* root = (ViewGroup*) mMain;
    group->setDescendantFocusability(ViewGroup::FOCUS_AFTER_DESCENDANTS);
    group->setFocusableInTouchMode(true);
    group->setKeyboardNavigationCluster(true);
    group->requestFocus();
    ASSERT_TRUE(group->isFocused());

    LinearLayout* mid = new LinearLayout(mCtx);
    Button* but = new Button(mCtx);
    but->setRight(but->getLeft() + 10);
    but->setBottom(but->getTop() + 10);
    but->setFocusable(true); // AOSP button default (see fixture note)
    but->setFocusableInTouchMode(true);
    but->setVisibility(View::INVISIBLE);
    mid->addView(but, new LinearLayout::LayoutParams(
            ViewGroup::LayoutParams::WRAP_CONTENT,
            ViewGroup::LayoutParams::WRAP_CONTENT));

    group->addView(mid, new LinearLayout::LayoutParams(
            ViewGroup::LayoutParams::WRAP_CONTENT,
            ViewGroup::LayoutParams::WRAP_CONTENT));
    but->setVisibility(View::VISIBLE);
    ASSERT_EQ(but, root->findFocus());
    ASSERT_FALSE(group->isFocused());

    ASSERT_FALSE(root->restoreFocusNotInCluster());
    ASSERT_EQ(but, root->findFocus());
}

} // namespace
