// Port of AOSP CTS LayoutDirectionTest
// (cts/tests/tests/widget/src/android/widget/cts/LayoutDirectionTest.java, 4 cases).
//
// Adaptations:
//  - @UiThreadTest runs inside the activity; here the layouts are attached to
//    the shared GUIEnvironment stage and pumped once so the measure pass runs
//    View::measure -> resolveRtlPropertiesIfNeeded (the same resolution point
//    AOSP hits inside ViewRootImpl traversals).
//  - testDirectionFromXml reads R.id.layout_linearlayout_* views inflated from
//    layoutdirection_layout.xml. The gui test pak has no such layout, so each
//    <LinearLayout android:layoutDirection="..."> element is rebuilt in code
//    with setLayoutDirection() of the same attribute value; the parent/child
//    nesting and order follow the XML exactly (4 parents x 4 children).
//  - The "running with English locale" comments hold here too: the harness
//    locale is en, so LAYOUT_DIRECTION_LOCALE resolves to LTR.
#include <gtest/gtest.h>

#include <core/app.h>   // fine-grained (no umbrella cdroid.h)
#include <widget/linearlayout.h>
#include <widget/framelayout.h>
#include <widget/tablelayout.h>
#include <widget/relativelayout.h>
#include <widget/gridlayout.h>
#include <guienvironment.h>

using namespace cdroid;

namespace {

class LayoutDirectionCts : public testing::Test {
protected:
    // The detached container used by the code-built cases (mirrors the Java
    // cases, which build plain new LinearLayout(mActivity) etc. and resolve
    // through setLayoutDirection without ever attaching them).
    Context* ctx() { return &App::getInstance(); }

    // One <LinearLayout> block of layoutdirection_layout.xml: a parent with
    // the given direction holding four children (ltr / rtl / inherit /
    // locale). Returns the parent; fills the child pointers.
    LinearLayout* buildXmlBlock(int parentDir, LinearLayout** children) {
        LinearLayout* parent = new LinearLayout(ctx());
        parent->setLayoutParams(new ViewGroup::LayoutParams(
                ViewGroup::LayoutParams::WRAP_CONTENT,
                ViewGroup::LayoutParams::WRAP_CONTENT));
        static const int childDirs[4] = {
                View::LAYOUT_DIRECTION_LTR, View::LAYOUT_DIRECTION_RTL,
                View::LAYOUT_DIRECTION_INHERIT, View::LAYOUT_DIRECTION_LOCALE};
        for (int i = 0; i < 4; i++) {
            children[i] = new LinearLayout(ctx());
            children[i]->setLayoutDirection(childDirs[i]);
            parent->addView(children[i]);
        }
        parent->setLayoutDirection(parentDir);
        return parent;
    }
};

TEST_F(LayoutDirectionCts, LayoutDirectionDefaults) {
    // checkDefaultDirectionForOneLayoutWithCode for all five layout types.
    LinearLayout linear(ctx());
    FrameLayout frame(ctx());
    TableLayout table(ctx());
    RelativeLayout relative(ctx());
    GridLayout grid(ctx());
    EXPECT_EQ(View::LAYOUT_DIRECTION_LTR, linear.getLayoutDirection());
    EXPECT_EQ(View::LAYOUT_DIRECTION_LTR, frame.getLayoutDirection());
    EXPECT_EQ(View::LAYOUT_DIRECTION_LTR, table.getLayoutDirection());
    EXPECT_EQ(View::LAYOUT_DIRECTION_LTR, relative.getLayoutDirection());
    EXPECT_EQ(View::LAYOUT_DIRECTION_LTR, grid.getLayoutDirection());
}

TEST_F(LayoutDirectionCts, DirectionForAllLayoutsWithCode) {
    // verifyDirectionForOneLayoutWithCode for all five layout types.
    LinearLayout linear(ctx());
    FrameLayout frame(ctx());
    TableLayout table(ctx());
    RelativeLayout relative(ctx());
    GridLayout grid(ctx());

    for (View* vg : std::vector<View*>{&linear, &frame, &table, &relative, &grid}) {
        vg->setLayoutDirection(View::LAYOUT_DIRECTION_LTR);
        EXPECT_EQ(View::LAYOUT_DIRECTION_LTR, vg->getLayoutDirection());

        vg->setLayoutDirection(View::LAYOUT_DIRECTION_RTL);
        EXPECT_EQ(View::LAYOUT_DIRECTION_RTL, vg->getLayoutDirection());

        vg->setLayoutDirection(View::LAYOUT_DIRECTION_LOCALE);
        // running with English locale
        EXPECT_EQ(View::LAYOUT_DIRECTION_LTR, vg->getLayoutDirection());

        vg->setLayoutDirection(View::LAYOUT_DIRECTION_INHERIT);
        // default is LTR
        EXPECT_EQ(View::LAYOUT_DIRECTION_LTR, vg->getLayoutDirection());
    }
}

TEST_F(LayoutDirectionCts, DirectionInheritanceForAllLayoutsWithCode) {
    // verifyDirectionInheritanceForOneLayoutWithCode for all five layout types.
    LinearLayout linear(ctx());
    FrameLayout frame(ctx());
    TableLayout table(ctx());
    RelativeLayout relative(ctx());
    GridLayout grid(ctx());

    for (ViewGroup* parent : std::vector<ViewGroup*>{&linear, &frame, &table, &relative, &grid}) {
        LinearLayout* child = new LinearLayout(ctx());
        child->setLayoutDirection(View::LAYOUT_DIRECTION_INHERIT);
        parent->addView(child);

        // Parent is LTR
        parent->setLayoutDirection(View::LAYOUT_DIRECTION_LTR);

        EXPECT_EQ(View::LAYOUT_DIRECTION_LTR, parent->getLayoutDirection());
        EXPECT_EQ(View::LAYOUT_DIRECTION_LTR, child->getLayoutDirection());

        // Parent is RTL
        parent->setLayoutDirection(View::LAYOUT_DIRECTION_RTL);

        EXPECT_EQ(View::LAYOUT_DIRECTION_RTL, parent->getLayoutDirection());
        EXPECT_EQ(View::LAYOUT_DIRECTION_RTL, child->getLayoutDirection());

        // Stack-allocated parents delete their children in ~ViewGroup —
        // detach (and free) the child before the parent goes out of scope.
        parent->removeView(child);
        delete child;
    }
}

TEST_F(LayoutDirectionCts, DirectionFromXml) {
    // We only test LinearLayout as the others would be the same (they extend
    // ViewGroup / View) — layoutdirection_layout.xml rebuilt in code.
    //
    // Block 1: layout_linearlayout_ltr (parent ltr; children ltr/rtl/
    // inherit/locale).
    {
        LinearLayout* children[4];
        LinearLayout* parent = buildXmlBlock(View::LAYOUT_DIRECTION_LTR, children);
        GUIEnvironment::content()->addView(parent, 0, new FrameLayout::LayoutParams(
                ViewGroup::LayoutParams::MATCH_PARENT,
                ViewGroup::LayoutParams::WRAP_CONTENT));
        pumpFor(100);
        EXPECT_EQ(View::LAYOUT_DIRECTION_LTR, parent->getLayoutDirection());
        EXPECT_EQ(View::LAYOUT_DIRECTION_LTR, children[0]->getLayoutDirection());
        EXPECT_EQ(View::LAYOUT_DIRECTION_RTL, children[1]->getLayoutDirection());
        // parent is LTR
        EXPECT_EQ(View::LAYOUT_DIRECTION_LTR, children[2]->getLayoutDirection());
        // running with English locale
        EXPECT_EQ(View::LAYOUT_DIRECTION_LTR, children[3]->getLayoutDirection());
        GUIEnvironment::content()->removeView(parent);
        delete parent;
    }
    // Block 2: layout_linearlayout_rtl (parent rtl).
    {
        LinearLayout* children[4];
        LinearLayout* parent = buildXmlBlock(View::LAYOUT_DIRECTION_RTL, children);
        GUIEnvironment::content()->addView(parent, 0, new FrameLayout::LayoutParams(
                ViewGroup::LayoutParams::MATCH_PARENT,
                ViewGroup::LayoutParams::WRAP_CONTENT));
        pumpFor(100);
        EXPECT_EQ(View::LAYOUT_DIRECTION_RTL, parent->getLayoutDirection());
        EXPECT_EQ(View::LAYOUT_DIRECTION_LTR, children[0]->getLayoutDirection());
        EXPECT_EQ(View::LAYOUT_DIRECTION_RTL, children[1]->getLayoutDirection());
        // parent is RTL
        EXPECT_EQ(View::LAYOUT_DIRECTION_RTL, children[2]->getLayoutDirection());
        // running with English locale
        EXPECT_EQ(View::LAYOUT_DIRECTION_LTR, children[3]->getLayoutDirection());
        GUIEnvironment::content()->removeView(parent);
        delete parent;
    }
    // Block 3: layout_linearlayout_locale (parent locale -> LTR in en).
    {
        LinearLayout* children[4];
        LinearLayout* parent = buildXmlBlock(View::LAYOUT_DIRECTION_LOCALE, children);
        GUIEnvironment::content()->addView(parent, 0, new FrameLayout::LayoutParams(
                ViewGroup::LayoutParams::MATCH_PARENT,
                ViewGroup::LayoutParams::WRAP_CONTENT));
        pumpFor(100);
        // running with English locale
        EXPECT_EQ(View::LAYOUT_DIRECTION_LTR, parent->getLayoutDirection());
        EXPECT_EQ(View::LAYOUT_DIRECTION_LTR, children[0]->getLayoutDirection());
        EXPECT_EQ(View::LAYOUT_DIRECTION_RTL, children[1]->getLayoutDirection());
        // parent is LTR
        EXPECT_EQ(View::LAYOUT_DIRECTION_LTR, children[2]->getLayoutDirection());
        // running with English locale
        EXPECT_EQ(View::LAYOUT_DIRECTION_LTR, children[3]->getLayoutDirection());
        GUIEnvironment::content()->removeView(parent);
        delete parent;
    }
    // Block 4: layout_linearlayout_inherit (parent inherit -> root default LTR).
    {
        LinearLayout* children[4];
        LinearLayout* parent = buildXmlBlock(View::LAYOUT_DIRECTION_INHERIT, children);
        GUIEnvironment::content()->addView(parent, 0, new FrameLayout::LayoutParams(
                ViewGroup::LayoutParams::MATCH_PARENT,
                ViewGroup::LayoutParams::WRAP_CONTENT));
        pumpFor(100);
        // default is LTR
        EXPECT_EQ(View::LAYOUT_DIRECTION_LTR, parent->getLayoutDirection());
        EXPECT_EQ(View::LAYOUT_DIRECTION_LTR, children[0]->getLayoutDirection());
        EXPECT_EQ(View::LAYOUT_DIRECTION_RTL, children[1]->getLayoutDirection());
        // parent is LTR
        EXPECT_EQ(View::LAYOUT_DIRECTION_LTR, children[2]->getLayoutDirection());
        // running with English locale
        EXPECT_EQ(View::LAYOUT_DIRECTION_LTR, children[3]->getLayoutDirection());
        GUIEnvironment::content()->removeView(parent);
        delete parent;
    }
    pumpFor(50);
}

}  // namespace
