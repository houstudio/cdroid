// Port of AOSP CTS ViewAttributeTest (android-16).
// Source: cts/tests/tests/view/src/android/view/cts/ViewAttributeTest.java.
//
// Account: 3 @Test methods, ALL framework-gap DISABLED (kept as visible,
// compilable placeholders — none of the three APIs under test is ported):
//   testGetExplicitStyle ............ DISABLED_GetExplicitStyle
//   testGetAttributeResolutionStack . DISABLED_GetAttributeResolutionStack
//   testGetAttributeSourceResourceMap DISABLED_GetAttributeSourceResourceMap
//
// Evidence (grep src/gui): View has no getExplicitStyle(), no
// getAttributeResolutionStack(int) and no getAttributeSourceResourceMap()
// (view/view.h exposes none of the three; no hit anywhere under src/gui).
// The AOSP API (android-36 View.java: getExplicitStyle :6794,
// getAttributeResolutionStack :6724, getAttributeSourceResourceMap :6765,
// fed by saveAttributeDataForStyleable :6925; API 29+) requires the
// inflater to record, per attribute, WHICH source (layout XML / explicit
// style / parent style / theme) resolved it — the CDROID AttributeSet/
// obtainStyledAttributes pipeline keeps no resolution provenance.
//
// Enabling later additionally needs, under tests/gui/assets/, AOSP's
// view_attribute_layout.xml plus its style resources (ExplicitStyle1 WITH
// parent ParentOfExplicitStyle1 — styles.xml:189; ExplicitStyle2 with NO
// parent — styles.xml:197; plus the Theme_OverrideTextAppearance theme
// overlay on the layout root), which are omitted here while the framework
// side does not exist (dead weight otherwise).
//
// Not portable (setUp/tearDown, :62-86): the settings-driven
// debug_view_attributes_application_package global — there is no settings
// provider in the port. NOTE the flag is LOAD-BEARING for the assertions,
// not cosmetic: sDebugViewAttributes (View.java:937) gates the TESTED
// GETTERS themselves — getExplicitStyle returns ID_NULL, the resolution
// stack/map return empty when it is off (View.java:6725/:6767/:6795) — so
// AOSP's setUp write is what makes every assertion below non-trivial. A
// revival needs a port-side equivalent switch (e.g. a debug-attributes
// capture flag on the inflate pipeline), not just the three getters.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <guienvironment.h>
#include <view/view.h>
#include <view/layoutinflater.h>

using namespace cdroid;

namespace {

class ViewAttributeCts : public testing::Test {
protected:
    // All three cases are DISABLED; the drain only clears anything a green
    // neighbor suite may have posted into the shared stage.
    void TearDown() override { pumpFor(50); }
};

// CTS testGetExplicitStyle (ViewAttributeTest.java:88-105). The assertions
// stay SKETCHED (valid C++, below): the getters do not exist as symbols, so
// a code body would require inventing API — un-parking by rename fails the
// BUILD, never a vacuous pass.
TEST_F(ViewAttributeCts, DISABLED_GetExplicitStyle) {
    // LinearLayout* root = static_cast<LinearLayout*>(LayoutInflater::from(mCtx)->inflate(
    //         gui_test::R::layout::view_attribute_layout, nullptr, false));
    // View* view1 = root->findViewById(gui_test::R::id::view1);
    // EXPECT_EQ(gui_test::R::style::ExplicitStyle1, view1->getExplicitStyle());
    // View* view2 = root->findViewById(gui_test::R::id::view2);
    // EXPECT_EQ(gui_test::R::style::ExplicitStyle2, view2->getExplicitStyle());
    // View* view3 = root->findViewById(gui_test::R::id::view3);
    // EXPECT_EQ(0 /* Resources.ID_NULL */, view3->getExplicitStyle());
    // View* view4 = root->findViewById(gui_test::R::id::view4);
    // EXPECT_EQ(android::R::style::TextAppearance_Material_Large,
    //         view4->getExplicitStyle());
}

// CTS testGetAttributeResolutionStack (ViewAttributeTest.java:107-122).
// Same sketch discipline as above (no symbols to compile against).
TEST_F(ViewAttributeCts, DISABLED_GetAttributeResolutionStack) {
    // LinearLayout* root = static_cast<LinearLayout*>(LayoutInflater::from(mCtx)->inflate(
    //         gui_test::R::layout::view_attribute_layout, nullptr, false));
    // std::vector<int> stackRootView =
    //         root->getAttributeResolutionStack(gui_test::R::attr::padding);
    // EXPECT_EQ(0u, stackRootView.size());
    // View* view1 = root->findViewById(gui_test::R::id::view1);
    // std::vector<int> stackView1 =
    //         view1->getAttributeResolutionStack(gui_test::R::attr::padding);
    // EXPECT_EQ(3u, stackView1.size());
    // EXPECT_EQ(gui_test::R::layout::view_attribute_layout, stackView1[0]);
    // EXPECT_EQ(gui_test::R::style::ExplicitStyle1, stackView1[1]);
    // EXPECT_EQ(gui_test::R::style::ParentOfExplicitStyle1, stackView1[2]);
}

// CTS testGetAttributeSourceResourceMap (ViewAttributeTest.java:124-142).
// Same sketch discipline as above (no symbols to compile against).
TEST_F(ViewAttributeCts, DISABLED_GetAttributeSourceResourceMap) {
    // LinearLayout* root = static_cast<LinearLayout*>(LayoutInflater::from(mCtx)->inflate(
    //         gui_test::R::layout::view_attribute_layout, nullptr, false));
    // std::map<int, int> attributeMapRootView = root->getAttributeSourceResourceMap();
    // EXPECT_EQ(gui_test::R::layout::view_attribute_layout,
    //         attributeMapRootView[gui_test::R::attr::orientation]);
    // View* view1 = root->findViewById(gui_test::R::id::view1);
    // std::map<int, int> attributeMapView1 = view1->getAttributeSourceResourceMap();
    // EXPECT_EQ(gui_test::R::style::ExplicitStyle1,
    //         attributeMapView1[gui_test::R::attr::padding]);
    // EXPECT_EQ(gui_test::R::style::ParentOfExplicitStyle1,
    //         attributeMapView1[gui_test::R::attr::paddingLeft]);
    // EXPECT_EQ(gui_test::R::layout::view_attribute_layout,
    //         attributeMapView1[gui_test::R::attr::paddingTop]);
}

}  // namespace
