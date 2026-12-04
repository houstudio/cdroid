// Port of AOSP CTS ToolbarWithMarginsTest
// (cts/tests/tests/widget/src/android/widget/cts/ToolbarWithMarginsTest.java, 2 cases).
//
// Adaptations (the toolbar_cts_tests.cc conventions):
//  - ToolbarWithMarginsCtsActivity inflates R.layout.toolbar_with_margins_layout
//    (a vertical LinearLayout: toolbar_main at ?attr/actionBarSize with
//    android:titleMargin 5px/10px/15px/20px, then a plain toolbar2). The gui
//    test pak has no such layout, so the activity tree is rebuilt in code on
//    the shared GUIEnvironment stage; the XML px margin values are applied
//    through setTitleMargin(5, 10, 15, 20) — the same write the aapt-inflated
//    attributes land on (Toolbar.java reads them into the same four fields).
//  - The activity's setActionBar(mMainToolbar) step is dropped (CDROID has no
//    Activity/ActionBar wiring on the test stage; it does not affect either
//    case, which only read and write the title margins).
#include <gtest/gtest.h>

#include <core/app.h>   // fine-grained (no umbrella cdroid.h)
#include <widget/toolbar.h>
#include <widget/linearlayout.h>
#include <guienvironment.h>

using namespace cdroid;

namespace {

class ToolbarWithMarginsCts : public testing::Test {
protected:
    Toolbar* mMainToolbar = nullptr;
    Toolbar* mSecondToolbar = nullptr;
    LinearLayout* mActivityRoot = nullptr;

    void SetUp() override {
        // ToolbarWithMarginsCtsActivity.onCreate -> setContentView(
        // R.layout.toolbar_with_margins_layout).
        mActivityRoot = new LinearLayout(&App::getInstance());
        mActivityRoot->setOrientation(LinearLayout::VERTICAL);

        // <Toolbar android:id="@+id/toolbar_main" titleMargin="5px"
        // titleMarginTop="10px" titleMarginEnd="15px"
        // titleMarginBottom="20px" height="?attr/actionBarSize">
        mMainToolbar = new Toolbar(&App::getInstance());
        mMainToolbar->setTitleMargin(5, 10, 15, 20);
        mMainToolbar->setLayoutParams(new LinearLayout::LayoutParams(
                ViewGroup::LayoutParams::MATCH_PARENT, 96));

        // <Toolbar android:id="@+id/toolbar2" height="wrap_content">
        mSecondToolbar = new Toolbar(&App::getInstance());
        mSecondToolbar->setLayoutParams(new LinearLayout::LayoutParams(
                ViewGroup::LayoutParams::MATCH_PARENT,
                ViewGroup::LayoutParams::WRAP_CONTENT));

        mActivityRoot->addView(mMainToolbar);
        mActivityRoot->addView(mSecondToolbar);
        GUIEnvironment::content()->addView(mActivityRoot, 0);
        pumpFor(150);
    }

    void TearDown() override {
        GUIEnvironment::content()->removeView(mActivityRoot);
        delete mActivityRoot;   // owns both toolbars
        pumpFor(50);
    }
};

TEST_F(ToolbarWithMarginsCts, GetTitleMargins) {
    EXPECT_EQ(5, mMainToolbar->getTitleMarginStart());
    EXPECT_EQ(10, mMainToolbar->getTitleMarginTop());
    EXPECT_EQ(15, mMainToolbar->getTitleMarginEnd());
    EXPECT_EQ(20, mMainToolbar->getTitleMarginBottom());
}

TEST_F(ToolbarWithMarginsCts, SetTitleMargins) {
    // AOSP: Toolbar toolbar = (Toolbar) mActivity.findViewById(R.id.toolbar2);
    Toolbar* toolbar = mSecondToolbar;

    toolbar->setTitleMargin(5, 10, 15, 20);
    EXPECT_EQ(5, toolbar->getTitleMarginStart());
    EXPECT_EQ(10, toolbar->getTitleMarginTop());
    EXPECT_EQ(15, toolbar->getTitleMarginEnd());
    EXPECT_EQ(20, toolbar->getTitleMarginBottom());

    toolbar->setTitleMarginStart(25);
    toolbar->setTitleMarginTop(30);
    toolbar->setTitleMarginEnd(35);
    toolbar->setTitleMarginBottom(40);
    EXPECT_EQ(25, toolbar->getTitleMarginStart());
    EXPECT_EQ(30, toolbar->getTitleMarginTop());
    EXPECT_EQ(35, toolbar->getTitleMarginEnd());
    EXPECT_EQ(40, toolbar->getTitleMarginBottom());
}

}  // namespace
