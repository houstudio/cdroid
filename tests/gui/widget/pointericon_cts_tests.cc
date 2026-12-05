// Port of AOSP CTS PointerIconTest
// (cts/tests/tests/widget/src/android/widget/cts/PointerIconTest.java, 9 cases).
//
// Adaptations:
//  - PointerIconCtsActivity inflates R.layout.pointer_icon_layout (a vertical
//    LinearLayout @id/top holding a Button, an ImageButton, a Spinner, an
//    empty View and a TabHost). The gui test pak has no such layout, so the
//    tree is rebuilt in code on the shared GUIEnvironment stage. TabHost is
//    not ported; the TabWidget is placed directly (TabHost only relays to it).
//  - The CTS gates each widget family on the ENABLE_ARROW_ICON_ON_HOVER_
//    WHEN_CLICKABLE server flag (@RequiresFlagsEnabled/Disabled). CDROID has
//    no flag system and implements the flag-DISABLED (pre-V) behavior:
//    Button/ImageButton/Spinner resolve a hand icon while clickable+enabled
//    and TabWidget::addView defaults null-icon children to hand. The
//    WithoutFlag cases exercise that live path; the flag-enabled variants are
//    kept verbatim and fail where the port's fixed behavior differs (the
//    flag-enabled semantics — arrow-by-default for Button/Spinner, null for
//    TabWidget children — are the honest reds, see each case).
//  - assertEquals(message, expectedIcon, resolved) uses PointerIcon.equals
//    (type + system resource id); a null expectation compares pointers.
//    Known port divergence carried by these cases: View::onResolvePointerIcon
//    returns mPointerIcon regardless of the event source, while android-36
//    View.java:30957 returns it only for isFromSource(SOURCE_MOUSE) and null
//    otherwise — the stylus legs that expect null are red until that gate is
//    ported.
//  - The ImageButton src @drawable/icon_green is a solid-green bitmap; a
//    ColorDrawable of the same color stands in (toolbar_cts_tests pattern).
#include <gtest/gtest.h>

#include <core/app.h>   // fine-grained (no umbrella cdroid.h)
#include <view/pointericon.h>
#include <view/motionevent.h>
#include <core/inputdevice.h>
#include <widget/tabwidget.h>
#include <widget/button.h>
#include <widget/imagebutton.h>
#include <widget/spinner.h>
#include <widget/linearlayout.h>
#include <drawable/colordrawable.h>
#include <guienvironment.h>

using namespace cdroid;

namespace {

class PointerIconCts : public testing::Test {
protected:
    LinearLayout* mTopView = nullptr;   // @id/top
    Button* mButton = nullptr;          // @id/button
    ImageButton* mImageButton = nullptr;// @id/image_button
    Spinner* mSpinner = nullptr;        // @id/spinner
    View* mEmptyView = nullptr;         // @id/empty_view
    TabWidget* mTabWidget = nullptr;    // android:id/tabs inside @id/tabhost
    PointerIcon* mArrowIcon = nullptr;
    PointerIcon* mHandIcon = nullptr;
    PointerIcon* mHelpIcon = nullptr;

    void SetUp() override {
        Context* ctx = &App::getInstance();
        mTopView = new LinearLayout(ctx);
        mTopView->setOrientation(LinearLayout::VERTICAL);
        mTopView->setLayoutParams(new ViewGroup::LayoutParams(
                ViewGroup::LayoutParams::MATCH_PARENT,
                ViewGroup::LayoutParams::MATCH_PARENT));

        mButton = new Button(ctx);
        mButton->setText("Button");
        mButton->setLayoutParams(new LinearLayout::LayoutParams(
                ViewGroup::LayoutParams::WRAP_CONTENT,
                ViewGroup::LayoutParams::WRAP_CONTENT));
        mTopView->addView(mButton);

        mImageButton = new ImageButton(ctx);
        mImageButton->setImageDrawable(new ColorDrawable(0xFF00FF00));
        mImageButton->setLayoutParams(new LinearLayout::LayoutParams(
                ViewGroup::LayoutParams::WRAP_CONTENT,
                ViewGroup::LayoutParams::WRAP_CONTENT));
        mTopView->addView(mImageButton);

        mSpinner = new Spinner(ctx);
        mSpinner->setLayoutParams(new LinearLayout::LayoutParams(
                ViewGroup::LayoutParams::MATCH_PARENT, 20));
        mTopView->addView(mSpinner);

        mEmptyView = new View(ctx);
        mEmptyView->setLayoutParams(new LinearLayout::LayoutParams(
                ViewGroup::LayoutParams::MATCH_PARENT, 20));
        mTopView->addView(mEmptyView);

        mTabWidget = new TabWidget(ctx);
        mTabWidget->setLayoutParams(new LinearLayout::LayoutParams(
                ViewGroup::LayoutParams::MATCH_PARENT,
                ViewGroup::LayoutParams::WRAP_CONTENT));
        mTopView->addView(mTabWidget);

        GUIEnvironment::content()->addView(mTopView, 0);
        pumpFor(150);   // layout pass so getLocationOnScreen positions the views

        mArrowIcon = PointerIcon::getSystemIcon(ctx, PointerIcon::TYPE_ARROW);
        mHandIcon = PointerIcon::getSystemIcon(ctx, PointerIcon::TYPE_HAND);
        mHelpIcon = PointerIcon::getSystemIcon(ctx, PointerIcon::TYPE_HELP);
    }

    void TearDown() override {
        GUIEnvironment::content()->removeView(mTopView);
        delete mTopView;   // owns every child
        pumpFor(50);
    }

    // assertEquals(message, expectedIcon, target.onResolvePointerIcon(...)).
    // PointerIcon has no operator== in the port; Java's assertEquals rides
    // PointerIcon.equals (type + system resource id).
    static void assertEqualsIcon(const char* message, PointerIcon* expected, PointerIcon* actual) {
        if (expected == nullptr || actual == nullptr) {
            EXPECT_EQ(expected, actual) << message;
        } else {
            EXPECT_TRUE(expected->equals(actual)) << message;
        }
    }

    void assertMousePointerIcon(const char* message, PointerIcon* expectedIcon, View* target) {
        assertPointerIcon(message, expectedIcon, target, InputDevice::SOURCE_MOUSE,
                MotionEvent::TOOL_TYPE_MOUSE);
    }

    void assertStylusPointerIcon(const char* message, PointerIcon* expectedIcon, View* target) {
        assertPointerIcon(message, expectedIcon, target, InputDevice::SOURCE_STYLUS,
                MotionEvent::TOOL_TYPE_STYLUS);
    }

    void assertPointerIcon(const char* message, PointerIcon* expectedIcon, View* target,
            int source, int toolType) {
        int topPos[2];
        mTopView->getLocationOnScreen(topPos);
        int targetPos[2];
        target->getLocationOnScreen(targetPos);
        const int x = targetPos[0] + target->getWidth() / 2 - topPos[0];
        const int y = targetPos[1] + target->getHeight() / 2 - topPos[1];

        // PointerCoords/PointerProperties are cdroid::-scope structs (not
        // nested in MotionEvent, unlike the Java classes).
        PointerCoords pcs;
        pcs.setAxisValue(MotionEvent::AXIS_X, x);
        pcs.setAxisValue(MotionEvent::AXIS_Y, y);

        PointerProperties pps;
        pps.toolType = toolType;

        MotionEvent* event = MotionEvent::obtain(0, 0, MotionEvent::ACTION_HOVER_MOVE,
                1, &pps, &pcs, 0, 0, (float) x, (float) y, 0, 0, source, 0, 0);
        assertEqualsIcon(message, expectedIcon, mTopView->onResolvePointerIcon(*event, 0));
        event->recycle();
    }

    // The flag-off CTS flavors arrange the aconfig flag out-of-band (their
    // runners flip device config); the port's fold is the View static —
    // RAII flips it off for the test's extent and restores the default-on.
    struct ArrowFlagOff {
        ArrowFlagOff()  { View::sEnableArrowIconOnHoverWhenClickable = false; }
        ~ArrowFlagOff() { View::sEnableArrowIconOnHoverWhenClickable = true; }
    };

    // Checks for previous icons prior to Android V (and some versions U).
    void assertDefaultWidgetMousePointerIconBehaviorWithoutFlag(View* view) {
        assertMousePointerIcon("Default pointer icon", mHandIcon, view);

        view->setEnabled(false);
        assertMousePointerIcon("Disabled view has no pointer icon", nullptr, view);

        view->setEnabled(true);
        assertMousePointerIcon("Enabled view has default pointer icon", mHandIcon, view);

        view->setPointerIcon(mHelpIcon);
        assertMousePointerIcon("Override pointer icon", mHelpIcon, view);

        view->setPointerIcon(nullptr);
        assertMousePointerIcon("Revert to default pointer icon", mHandIcon, view);
    }

    // The widgets (though based on Button) do not use null as the default to
    // represent the arrow. Instead, they use the arrow icon itself.
    void assertDefaultWidgetMousePointerIconBehavior(View* view) {
        assertMousePointerIcon("Default pointer icon", mArrowIcon, view);

        view->setEnabled(false);
        assertMousePointerIcon("Disabled view has no pointer icon", nullptr, view);

        view->setEnabled(true);
        assertMousePointerIcon("Enabled view has default pointer icon", mArrowIcon, view);

        view->setPointerIcon(mHelpIcon);
        assertMousePointerIcon("Override pointer icon", mHelpIcon, view);

        view->setPointerIcon(nullptr);
        assertMousePointerIcon("Revert to default pointer icon", mArrowIcon, view);
    }

    // By default, Button uses null to represent the arrow and when it changes
    // back to the default from another icon (for example, from "help"), it
    // will again use null (which represents the Arrow).
    void assertDefaultWidgetAsNullMousePointerIconBehavior(View* view) {
        assertMousePointerIcon("Default pointer icon", nullptr, view);

        view->setEnabled(false);
        assertMousePointerIcon("Disabled view has no pointer icon", nullptr, view);

        view->setEnabled(true);
        assertMousePointerIcon("Enabled view has default pointer icon", nullptr, view);

        view->setPointerIcon(mHelpIcon);
        assertMousePointerIcon("Override pointer icon", mHelpIcon, view);

        view->setPointerIcon(nullptr);
        assertMousePointerIcon("Revert to default pointer icon", nullptr, view);
    }

    // TabHost.TabSpec stand-in: a TextView indicator carrying the pointer
    // icon, added through TabWidget::addView (which applies the TabWidget
    // child-defaulting under test). TabHost is not ported.
    void addTabSpec(const std::string& label, PointerIcon* pointerIcon) {
        TextView* tabIndicator = new TextView(&App::getInstance());
        tabIndicator->setText(label);
        tabIndicator->setPointerIcon(pointerIcon);
        mTabWidget->addView(tabIndicator);
        pumpFor(50);
    }
};

// @RequiresFlagsDisabled(FLAG_ENABLE_ARROW_ICON_ON_HOVER_WHEN_CLICKABLE):
// the port's fixed behavior — expected green.
TEST_F(PointerIconCts, ButtonWithoutFlag) {
    ArrowFlagOff flagOff;
    assertDefaultWidgetMousePointerIconBehaviorWithoutFlag(mButton);
}

// @RequiresFlagsEnabled(FLAG_ENABLE_ARROW_ICON_ON_HOVER_WHEN_CLICKABLE):
// under the flag the pointer default is the arrow — null at view level, the
// system substitutes the arrow cursor (Button.java:200-214). Opened: the
// flag fold landed and getSystemIcon identity is assertable without theme
// resources (the android-36 cache-and-create).
TEST_F(PointerIconCts, Button) {
    assertDefaultWidgetAsNullMousePointerIconBehavior(mButton);
}

TEST_F(PointerIconCts, ImageButtonWithoutFlag) {
    ArrowFlagOff flagOff;
    assertDefaultWidgetMousePointerIconBehaviorWithoutFlag(mImageButton);
}

// Flag-enabled variant: the port resolves hand, not the arrow icon
// (imagebutton.cc:36).
TEST_F(PointerIconCts, ImageButton) {
    assertDefaultWidgetMousePointerIconBehavior(mImageButton);
}

TEST_F(PointerIconCts, SpinnerButtonWithoutFlag) {
    ArrowFlagOff flagOff;
    assertDefaultWidgetMousePointerIconBehaviorWithoutFlag(mSpinner);
}

// Flag-enabled variant: the port resolves hand (spinner.cc:518).
TEST_F(PointerIconCts, SpinnerButton) {
    assertDefaultWidgetMousePointerIconBehavior(mSpinner);
}

// The Java case is @FlakyTest(bugId = 124009655) gated on the flag-disabled
// behavior; the port runs the same legs deterministically.
TEST_F(PointerIconCts, TabWidgetWithoutFlag) {
    ArrowFlagOff flagOff;
    addTabSpec("Tab 0", nullptr);
    addTabSpec("Tab 1", mHandIcon);
    addTabSpec("Tab 2", mHelpIcon);
    pumpFor(100);

    mTabWidget->setEnabled(false);
    assertMousePointerIcon("Disabled Tab 0", nullptr, mTabWidget->getChildTabViewAt(0));
    assertMousePointerIcon("Disabled Tab 1", nullptr, mTabWidget->getChildTabViewAt(1));
    assertMousePointerIcon("Disabled Tab 2", nullptr, mTabWidget->getChildTabViewAt(2));

    mTabWidget->setEnabled(true);
    // TabWidget::addView defaults null-icon children to the hand icon
    // (tabwidget.cc:300, the !enableArrowIconOnHoverWhenClickable() branch of
    // android-36 TabWidget.java:542).
    assertMousePointerIcon("Tab 0", mHandIcon, mTabWidget->getChildTabViewAt(0));
    assertMousePointerIcon("Tab 1", mHandIcon, mTabWidget->getChildTabViewAt(1));
    assertMousePointerIcon("Tab 2", mHelpIcon, mTabWidget->getChildTabViewAt(2));
}

// Flag-enabled variant: the port's addView still defaults Tab 0 to hand, so
// the "Tab 0 -> null" leg is red until the flag gate is ported.
TEST_F(PointerIconCts, TabWidget) {
    // Opened: flag-on children default to null (the system arrow); the
    // explicit per-tab icons still win.
    addTabSpec("Tab 0", nullptr);
    addTabSpec("Tab 1", mHandIcon);
    addTabSpec("Tab 2", mHelpIcon);
    pumpFor(100);

    mTabWidget->setEnabled(false);
    assertMousePointerIcon("Disabled Tab 0", nullptr, mTabWidget->getChildTabViewAt(0));
    assertMousePointerIcon("Disabled Tab 1", nullptr, mTabWidget->getChildTabViewAt(1));
    assertMousePointerIcon("Disabled Tab 2", nullptr, mTabWidget->getChildTabViewAt(2));

    mTabWidget->setEnabled(true);
    assertMousePointerIcon("Tab 0", nullptr, mTabWidget->getChildTabViewAt(0));
    assertMousePointerIcon("Tab 1", mHandIcon, mTabWidget->getChildTabViewAt(1));
    assertMousePointerIcon("Tab 2", mHelpIcon, mTabWidget->getChildTabViewAt(2));
}

TEST_F(PointerIconCts, SetPointerIconIsNotUsedForStylusByDefault) {
    // Opened: the base View arm gained the android-36 source gate — the
    // property icon serves mouse-sourced events only, styluses see null.
    View* view = mEmptyView;

    assertMousePointerIcon("Default mouse pointer icon", nullptr, view);
    assertStylusPointerIcon("Default stylus pointer icon", nullptr, view);

    // setPointerIcon() should only affect the pointer icon for mouse devices
    // by default. (The stylus leg is red in the port: View::onResolvePointerIcon
    // has no isFromSource(SOURCE_MOUSE) gate — view.cc:4124 vs android-36
    // View.java:30963.)
    view->setPointerIcon(mHandIcon);
    assertMousePointerIcon("setPointerIcon applies to mouse pointers", mHandIcon, view);
    assertStylusPointerIcon("setPointerIcon does not apply to stylus pointers", nullptr, view);
}

}  // namespace
