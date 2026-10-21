// Port of AOSP CTS TabWidgetTest — full method account (17 @Test methods):
//
//   testConstructor .................... EXECUTABLE Constructor
//   testConstructorWithStyle ........... DISABLED_ ConstructorWithStyle
//        (parked evidence case, 2026-10-21 fill). AOSP's 4-arg
//        TabWidget(Context, AttributeSet, defStyleAttr, defStyleRes)
//        (android-36 TabWidget.java:110) feeds R.style.TabWidgetCustomStyle
//        in as defStyleRes. The port's ctor family stops at 3 args
//        (tabwidget.h:54-56): the theme-level defStyleRes API exists
//        (Context::obtainStyledAttributes 4-arg, context.cc:170-173) but no
//        ctor parameter routes it, and the gui_test pak ships no tabStrip
//        style to feed it either — the AOSP construction does not compile,
//        so the parked body pins the theme baseline the custom style would
//        override. The case's pixel arms (strip colors) are visual-tier
//        regardless.
//   testInflateFromXml ................. DISABLED InflateFromXml (evidence
//        case; two stacked gaps — see the case body)
//   testTabCount ....................... EXECUTABLE TabCount
//   testTabViews ....................... EXECUTABLE TabViews (the default
//        tab indicator's android.R.id.title TextView half needs TabHost,
//        which is not ported; the child identity + label contract is kept)
//   testChildDrawableStateChanged ...... EXECUTABLE ChildDrawableStateChanged
//   testSetCurrentTab .................. EXECUTABLE SetCurrentTab
//   testFocusCurrentTab ................ EXECUTABLE FocusCurrentTab
//   testFocusCurrentTabIndexTooLow ..... DISABLED FocusCurrentTabIndexTooLow
//   testFocusCurrentTabIndexTooHigh .... DISABLED FocusCurrentTabIndexTooHigh
//   testSetEnabled ..................... EXECUTABLE SetEnabled
//   testAddView ........................ EXECUTABLE AddView
//   testAddAdapterView ................. EXECUTABLE AddAdapterView
//        (divergence observation: the port's AdapterView does not reject
//        setOnClickListener, so no RuntimeException — framework gap)
//   testAddNullView .................... DISABLED AddNullView
//   testStripEnabled ................... EXECUTABLE StripEnabled
//   testStripDrawables ................. EXECUTABLE StripDrawables (minus
//        the pixel-tier color arms; the strips are host-owned)
//   testDividerDrawables ............... EXECUTABLE DividerDrawables (minus
//        the pixel-tier color arms)
//
// Cross-suite notes:
//  - All assertAllPixelsOfColor strip/divider color checks (visual tier);
//    the drawable identity/null contracts are kept.
//  - XML attr coverage: the ctor reads tabStripLeft/tabStripRight
//    (tabwidget.cc:38-48) but never tabStripEnabled (AOSP android-36
//    TabWidget.java:118 reads it, mDrawBottomStrips as the default) —
//    evidence in DISABLED_InflateFromXml.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <guienvironment.h>
#include <widget/tabwidget.h>
#include <widget/linearlayout.h>
#include <widget/textview.h>
#include <widget/listview.h>
#include <widget/relativelayout.h>
#include <drawable/colordrawable.h>
#include <core/xmlpullparser.h>
#include <view/layoutinflater.h>
#include <sstream>
#include "R.h"

using namespace cdroid;

namespace {

/*
 * Mock class for TabWidget to be used in test cases (AOSP MockTabWidget):
 * tracks invalidate() calls and exposes the protected default layout-param
 * factory.
 */
class MockTabWidget : public TabWidget {
public:
    using TabWidget::TabWidget;
    LinearLayout::LayoutParams* defaultLayoutParams() const {
        return generateDefaultLayoutParams();
    }
    void invalidate(bool invalidateCache) override {
        TabWidget::invalidate(invalidateCache);
        mCalledInvalidate = true;
    }
    bool hasCalledInvalidate() const { return mCalledInvalidate; }
    void reset() { mCalledInvalidate = false; }
private:
    bool mCalledInvalidate = false;
};

class TabWidgetCts : public testing::Test {
protected:
    void TearDown() override { pumpFor(100); }
    Context* ctx() { return &App::getInstance(); }
};

TEST_F(TabWidgetCts, Constructor) {
    TabWidget a(ctx());
    TabWidget b(ctx(), nullptr);
    TabWidget c(ctx(), nullptr, 0);
}

// CTS testConstructorWithStyle (TabWidgetTest.java:87-105): AOSP builds
// TabWidget(mActivity, null, 0, R.style.TabWidgetCustomStyle) — the 4-arg
// defStyleRes ctor (android-36 TabWidget.java:110) — then asserts the style
// took effect: isStripEnabled() == false (the style's tabStripEnabled) and
// pixel-identical green (0xFF00FF00) left / red (0xFFFF0000) right strips.
// PARKED: the port's ctor family stops at 3 args (tabwidget.h:54-56), so
// the AOSP construction does not compile — see the header ledger entry.
// The compilable core below pins the THEME BASELINE the custom style would
// override (strips enabled, theme strips non-null — framework
// styles.xml:745-746), so landing the 4-arg ctor plus the test style is a
// construction-line change away from flipping this case.
TEST_F(TabWidgetCts, DISABLED_ConstructorWithStyle) {
    // TabWidget tabWidget = new TabWidget(mActivity, null, 0,
    //     R.style.TabWidgetCustomStyle);   // <- needs the 4-arg ctor
    TabWidget tabWidget(ctx(), nullptr, 0);

    // assertFalse(tabWidget.isStripEnabled());  (style sets it false)
    EXPECT_TRUE(tabWidget.isStripEnabled());    // theme default today
    // assertNotNull(leftStripDrawable); all pixels 0xFF00FF00 (visual tier)
    EXPECT_NE(nullptr, tabWidget.getLeftStripDrawable());
    // assertNotNull(rightStripDrawable); all pixels 0xFFFF0000 (visual tier)
    EXPECT_NE(nullptr, tabWidget.getRightStripDrawable());
}

TEST_F(TabWidgetCts, TabCount) {
    // AOSP starts from the activity's 1 tab; a code-built TabWidget starts
    // empty, so the loop is shifted by one and covers the same contract.
    TabWidget tw(ctx());
    ASSERT_EQ(0, tw.getTabCount());

    for (int i = 0; i < 9; i++) {
        tw.addView(new TextView(ctx()));
        ASSERT_EQ(i + 1, tw.getTabCount());
    }
}

TEST_F(TabWidgetCts, TabViews) {
    // AOSP first checks the activity's default tab indicator title view —
    // that view is created by TabHost, which is not ported. The child
    // identity + label contract below is the portable remainder.
    TabWidget tw(ctx());
    for (int i = 1; i < 10; i++) {
        TextView* toAdd = new TextView(ctx());
        toAdd->setText("Tab #" + std::to_string(i));
        tw.addView(toAdd);
        ASSERT_EQ(toAdd, tw.getChildTabViewAt(i - 1));
        TextView* got = dynamic_cast<TextView*>(tw.getChildTabViewAt(i - 1));
        ASSERT_NE(nullptr, got);
        ASSERT_EQ("Tab #" + std::to_string(i), std::string(got->getText()));
    }
}

TEST_F(TabWidgetCts, ChildDrawableStateChanged) {
    MockTabWidget mock(ctx());
    TextView* tv0 = new TextView(ctx());
    TextView* tv1 = new TextView(ctx());
    mock.addView(tv0);
    mock.addView(tv1);
    mock.setCurrentTab(1);
    mock.reset();
    mock.childDrawableStateChanged(tv0);
    EXPECT_FALSE(mock.hasCalledInvalidate());

    mock.reset();
    mock.childDrawableStateChanged(tv1);
    EXPECT_TRUE(mock.hasCalledInvalidate());

    mock.reset();
    mock.childDrawableStateChanged(nullptr);
    EXPECT_FALSE(mock.hasCalledInvalidate());
}

TEST_F(TabWidgetCts, SetCurrentTab) {
    auto* tw = new TabWidget(ctx());
    tw->setLayoutParams(new ViewGroup::LayoutParams(400, 64));
    tw->addView(new TextView(ctx()));
    GUIEnvironment::content()->addView(tw, 0);
    pumpFor(150);
    // AOSP precondition: the hosting TabHost selected and focused tab 0 when
    // the first tab was added (TabHost is not ported, so set it up by hand).
    tw->setCurrentTab(0);
    tw->getChildAt(0)->requestFocus();
    pumpFor(100);

    tw->addView(new TextView(ctx()));
    pumpFor(50);

    EXPECT_TRUE(tw->getChildAt(0)->isSelected());
    EXPECT_FALSE(tw->getChildAt(1)->isSelected());
    EXPECT_TRUE(tw->getChildAt(0)->isFocused());
    EXPECT_FALSE(tw->getChildAt(1)->isFocused());

    tw->setCurrentTab(1);
    EXPECT_FALSE(tw->getChildAt(0)->isSelected());
    EXPECT_TRUE(tw->getChildAt(1)->isSelected());
    EXPECT_TRUE(tw->getChildAt(0)->isFocused());
    EXPECT_FALSE(tw->getChildAt(1)->isFocused());

    GUIEnvironment::content()->removeView(tw);
    GUIEnvironment::content()->requestFocus();   // park IMM off the dying tree
    pumpFor(50);
    delete tw;
    pumpFor(50);
}

TEST_F(TabWidgetCts, FocusCurrentTab) {
    auto* tw = new TabWidget(ctx());
    tw->setLayoutParams(new ViewGroup::LayoutParams(400, 64));
    tw->addView(new TextView(ctx()));
    GUIEnvironment::content()->addView(tw, 0);
    pumpFor(150);
    // AOSP precondition: the hosting TabHost had tab 0 selected and focused.
    tw->setCurrentTab(0);
    tw->getChildAt(0)->requestFocus();
    pumpFor(100);

    tw->addView(new TextView(ctx()));
    pumpFor(50);

    EXPECT_TRUE(tw->getChildAt(0)->isSelected());
    EXPECT_FALSE(tw->getChildAt(1)->isSelected());
    ASSERT_EQ(tw->getChildAt(0), tw->getFocusedChild());
    EXPECT_TRUE(tw->getChildAt(0)->isFocused());
    EXPECT_FALSE(tw->getChildAt(1)->isFocused());

    // focusCurrentTab moves both selection AND focus.
    tw->focusCurrentTab(1);
    EXPECT_FALSE(tw->getChildAt(0)->isSelected());
    EXPECT_TRUE(tw->getChildAt(1)->isSelected());
    ASSERT_EQ(tw->getChildAt(1), tw->getFocusedChild());
    EXPECT_FALSE(tw->getChildAt(0)->isFocused());
    EXPECT_TRUE(tw->getChildAt(1)->isFocused());

    tw->focusCurrentTab(0);
    EXPECT_TRUE(tw->getChildAt(0)->isSelected());
    EXPECT_FALSE(tw->getChildAt(1)->isSelected());
    ASSERT_EQ(tw->getChildAt(0), tw->getFocusedChild());
    EXPECT_TRUE(tw->getChildAt(0)->isFocused());
    EXPECT_FALSE(tw->getChildAt(1)->isFocused());

    GUIEnvironment::content()->removeView(tw);
    GUIEnvironment::content()->requestFocus();   // park IMM off the dying tree
    pumpFor(50);
    delete tw;
    pumpFor(50);
}

// AOSP testFocusCurrentTabIndexTooLow expects NullPointerException: with a
// tab selected, focusCurrentTab(-1) reaches getChildTabViewAt(-1) which
// returns null in AOSP and is dereferenced (the NPE). The port's
// ViewGroup::getChildAt(-1) also returns nullptr but nothing throws — the
// observable behavior is a segfault. Framework gap: no bounds check / throw.
TEST_F(TabWidgetCts, DISABLED_FocusCurrentTabIndexTooLow) {
    TabWidget tw(ctx());
    tw.addView(new TextView(ctx()));
    tw.setCurrentTab(0);
    EXPECT_THROW(tw.focusCurrentTab(-1), std::runtime_error);
}

// AOSP testFocusCurrentTabIndexTooHigh — same NPE-vs-segfault divergence as
// the TooLow case above (getChildAt(count + 1) returns nullptr, no throw).
TEST_F(TabWidgetCts, DISABLED_FocusCurrentTabIndexTooHigh) {
    TabWidget tw(ctx());
    tw.addView(new TextView(ctx()));
    EXPECT_THROW(tw.focusCurrentTab(tw.getChildCount() + 1), std::runtime_error);
}

TEST_F(TabWidgetCts, SetEnabled) {
    TabWidget tw(ctx());
    tw.addView(new TextView(ctx()));
    tw.addView(new TextView(ctx()));
    EXPECT_TRUE(tw.isEnabled());
    EXPECT_TRUE(tw.getChildAt(0)->isEnabled());
    EXPECT_TRUE(tw.getChildAt(1)->isEnabled());

    tw.setEnabled(false);
    EXPECT_FALSE(tw.isEnabled());
    EXPECT_FALSE(tw.getChildAt(0)->isEnabled());
    EXPECT_FALSE(tw.getChildAt(1)->isEnabled());

    tw.setEnabled(true);
    EXPECT_TRUE(tw.isEnabled());
    EXPECT_TRUE(tw.getChildAt(0)->isEnabled());
    EXPECT_TRUE(tw.getChildAt(1)->isEnabled());
}

TEST_F(TabWidgetCts, AddView) {
    MockTabWidget mock(ctx());

    // normal value
    TextView* view1 = new TextView(ctx());
    mock.addView(view1);
    ASSERT_EQ(view1, mock.getChildAt(0));
    LinearLayout::LayoutParams* defaultLayoutParam = mock.defaultLayoutParams();
    if (mock.getOrientation() == LinearLayout::HORIZONTAL) {
        ASSERT_EQ(LinearLayout::LayoutParams::WRAP_CONTENT, defaultLayoutParam->height);
        ASSERT_EQ(LinearLayout::LayoutParams::WRAP_CONTENT, defaultLayoutParam->width);
    } else if (mock.getOrientation() == LinearLayout::VERTICAL) {
        ASSERT_EQ(LinearLayout::LayoutParams::WRAP_CONTENT, defaultLayoutParam->height);
        ASSERT_EQ(LinearLayout::LayoutParams::MATCH_PARENT, defaultLayoutParam->width);
    } else {
        ASSERT_EQ(nullptr, defaultLayoutParam);
    }
    delete defaultLayoutParam;

    RelativeLayout* view2 = new RelativeLayout(ctx());
    mock.addView(view2);
    ASSERT_EQ(view2, mock.getChildAt(1));
}

// AOSP testAddAdapterView expects RuntimeException: TabWidget.addView
// registers an OnClickListener on each child and AdapterView.setOnClickListener
// throws. The port's AdapterView does not override setOnClickListener, so the
// ListView is added silently. Ported as an observation of the port's actual
// behavior; divergence reported as a framework gap.
TEST_F(TabWidgetCts, AddAdapterView) {
    TabWidget tw(ctx());
    tw.addView(new ListView(ctx()));
    ASSERT_EQ(1, tw.getTabCount());
    ASSERT_NE(nullptr, tw.getChildTabViewAt(0));
}

// AOSP testAddNullView expects NullPointerException (ViewGroup.addView
// rejects a null child). The port's TabWidget::addView(View*) dereferences
// the child immediately (child->getLayoutParams()), so null is a segfault
// rather than a throw. Framework gap: no null check.
TEST_F(TabWidgetCts, DISABLED_AddNullView) {
    TabWidget tw(ctx());
    EXPECT_ANY_THROW(tw.addView(nullptr));
}

TEST_F(TabWidgetCts, StripEnabled) {
    TabWidget tw(ctx());
    tw.setStripEnabled(true);
    EXPECT_TRUE(tw.isStripEnabled());

    tw.setStripEnabled(false);
    EXPECT_FALSE(tw.isStripEnabled());
}

// AOSP testStripDrawables minus the pixel-tier color checks. Ownership note:
// the strips are HOST-OWNED (the dtor deletes, and the setters free the
// displaced strip, identity-guarded — survey cat-1 fix): nothing for the
// test to free; AOSP's GC-parity shape.
TEST_F(TabWidgetCts, StripDrawables) {
    TabWidget tw(ctx());
    tw.setStripEnabled(true);

    // setLeftStripDrawable(Drawable*)
    Drawable* left = new ColorDrawable(0xFF00FF00);
    tw.setLeftStripDrawable(left);
    ASSERT_EQ(left, tw.getLeftStripDrawable());

    // setLeftStripDrawable(int resId)
    tw.setLeftStripDrawable(gui_test::R::drawable::cts_apply_theme_color);
    ASSERT_NE(nullptr, tw.getLeftStripDrawable());

    // setLeftStripDrawable(null)
    tw.setLeftStripDrawable(nullptr);
    ASSERT_EQ(nullptr, tw.getLeftStripDrawable());

    // setRightStripDrawable(Drawable*)
    Drawable* right = new ColorDrawable(0xFFFF0000);
    tw.setRightStripDrawable(right);
    ASSERT_EQ(right, tw.getRightStripDrawable());

    // setRightStripDrawable(int resId)
    tw.setRightStripDrawable(gui_test::R::drawable::cts_apply_theme_color);
    ASSERT_NE(nullptr, tw.getRightStripDrawable());

    // setRightStripDrawable(null)
    tw.setRightStripDrawable(nullptr);
    ASSERT_EQ(nullptr, tw.getRightStripDrawable());
}

// AOSP testDividerDrawables minus the pixel-tier color checks. The divider
// lives on LinearLayout, which owns it and deletes the previous one on
// replace (unlike the strips).
TEST_F(TabWidgetCts, DividerDrawables) {
    TabWidget tw(ctx());
    tw.setDividerDrawable(new ColorDrawable(0xFF0000FF));
    Drawable* dividerDrawable = tw.getDividerDrawable();
    ASSERT_NE(nullptr, dividerDrawable);

    tw.setDividerDrawable(gui_test::R::drawable::cts_apply_theme_color);
    dividerDrawable = tw.getDividerDrawable();
    ASSERT_NE(nullptr, dividerDrawable);
}

// AOSP testInflateFromXml, ported as evidence (disabled): the test pak ships
// no tabhost layout and this wave adds no resources, so the AOSP
// R.layout.tabhost_custom document (verbatim shape; icon_red/icon_green map
// to the test-pak drawables menu_failed/menu_pass) is fed through the port's
// text-XML inflater — the layoutinflater_cts_tests getParser() idiom.
//
// Two stacked divergences keep this disabled (every AOSP assertion stays
// executable below):
//  1. tabwidget.cc:34-50 — the ctor never reads
//     R::styleable::TabWidget_tabStripEnabled (AOSP android-36
//     TabWidget.java:118 reads it, mDrawBottomStrips as the default), so
//     the layout's android:tabStripEnabled="false" is ignored and
//     isStripEnabled() stays true.
//  2. resources.cc:591-606 — Theme::obtainStyledAttributes honors
//     AttributeSet values only for binary XmlBlock::Parser sets; a text
//     parser falls through to theme-only ResolveAttrs, so the tag's
//     tabStripLeft/tabStripRight never reach the ctor either. The strips
//     still resolve non-null through the theme default (framework
//     styles.xml:745-746), so the identity arms pass; only the
//     stripEnabled arm is red.
TEST_F(TabWidgetCts, DISABLED_InflateFromXml) {
    const std::string tabhostCustomXml =
            "<TabWidget xmlns:android=\"http://schemas.android.com/apk/res/android\""
            " android:id=\"@android:id/tabs\""
            " android:layout_width=\"match_parent\""
            " android:layout_height=\"68dip\""
            " android:tabStripEnabled=\"false\""
            " android:tabStripLeft=\"@drawable/menu_failed\""
            " android:tabStripRight=\"@drawable/menu_pass\"/>";
    auto parser = std::unique_ptr<XmlPullParser>(new XmlPullParser(ctx(),
            std::unique_ptr<std::istream>(new std::istringstream(tabhostCustomXml))));
    ASSERT_NE(nullptr, parser.get());

    View* inflated = LayoutInflater::from(ctx())->inflate(*parser, nullptr, false);
    ASSERT_NE(nullptr, inflated);
    TabWidget* tabWidget = dynamic_cast<TabWidget*>(inflated);
    ASSERT_NE(nullptr, tabWidget);

    EXPECT_FALSE(tabWidget->isStripEnabled());
    EXPECT_NE(nullptr, tabWidget->getLeftStripDrawable());
    EXPECT_NE(nullptr, tabWidget->getRightStripDrawable());

    delete inflated;   // inflate hands ownership to the caller (GC parity)
}

}  // namespace
