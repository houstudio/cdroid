// Port of AOSP CTS FrameLayoutTest (android-12) — LP conversion family,
// verifyDrawable, measureAllChildren semantics, and the foreground gravity
// bounds contract.
//
// Not ported: XML-inflated attrs LP (parser seam), gatherTransparentRegion
// (Region API), tint cases, and the drawable-pixel assertions.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <guienvironment.h>
#include <widget/framelayout.h>
#include <widget/textview.h>
#include <widget/button.h>
#include <drawable/colordrawable.h>
#include <view/gravity.h>

using namespace cdroid;

namespace {

class MyFrameLayout : public FrameLayout {
public:
    using FrameLayout::FrameLayout;
    bool checkDrawable(Drawable* d) const { return verifyDrawable(d); }
    bool checkLP(const ViewGroup::LayoutParams* p) const { return checkLayoutParams(p); }
    FrameLayout::LayoutParams* defaultLayoutParams() const {
        return generateDefaultLayoutParams();
    }
    FrameLayout::LayoutParams* convertLayoutParams(const ViewGroup::LayoutParams* p) const {
        return generateLayoutParams(p);
    }
};

class FrameLayoutCts : public testing::Test {
protected:
    void TearDown() override { pumpFor(100); }
};

TEST_F(FrameLayoutCts, Constructor) {
    FrameLayout a(&App::getInstance());
    FrameLayout b(&App::getInstance(), nullptr);
}

TEST_F(FrameLayoutCts, GenerateLayoutParams1) {
    MyFrameLayout fl(&App::getInstance());
    ViewGroup::LayoutParams p(ViewGroup::LayoutParams::MATCH_PARENT,
                              ViewGroup::LayoutParams::WRAP_CONTENT);
    auto* params = fl.convertLayoutParams(&p);
    ASSERT_NE(nullptr, params);
    ASSERT_EQ(ViewGroup::LayoutParams::MATCH_PARENT, params->width);
    ASSERT_EQ(ViewGroup::LayoutParams::WRAP_CONTENT, params->height);
    delete params;
}

TEST_F(FrameLayoutCts, CheckLayoutParams) {
    MyFrameLayout fl(&App::getInstance());
    ASSERT_FALSE(fl.checkLP(nullptr));

    auto* plain = new ViewGroup::LayoutParams(120, 80);
    ASSERT_FALSE(fl.checkLP(plain));

    auto* framed = new FrameLayout::LayoutParams(120, 80);
    ASSERT_TRUE(fl.checkLP(framed));
    delete plain;
    delete framed;
}

TEST_F(FrameLayoutCts, GenerateLayoutParamsFromMarginParams) {
    MyFrameLayout fl(&App::getInstance());
    ViewGroup::MarginLayoutParams lp(3, 5);
    lp.leftMargin = 1;
    lp.topMargin = 2;
    lp.rightMargin = 3;
    lp.bottomMargin = 4;
    auto* generated = fl.convertLayoutParams(&lp);
    ASSERT_NE(nullptr, generated);
    ASSERT_EQ(3, generated->width);
    ASSERT_EQ(5, generated->height);
    ASSERT_EQ(1, generated->leftMargin);
    ASSERT_EQ(2, generated->topMargin);
    ASSERT_EQ(3, generated->rightMargin);
    ASSERT_EQ(4, generated->bottomMargin);
    delete generated;
}

TEST_F(FrameLayoutCts, GenerateDefaultLayoutParams) {
    MyFrameLayout fl(&App::getInstance());
    auto* params = fl.defaultLayoutParams();
    ASSERT_NE(nullptr, params);
    ASSERT_EQ(FrameLayout::LayoutParams::MATCH_PARENT, params->width);
    ASSERT_EQ(FrameLayout::LayoutParams::MATCH_PARENT, params->height);
    delete params;
}

TEST_F(FrameLayoutCts, VerifyDrawable) {
    MyFrameLayout fl(&App::getInstance());

    Drawable* foreground = new ColorDrawable(0xFF0000FF);
    fl.setForeground(foreground);
    ASSERT_TRUE(fl.checkDrawable(foreground));

    Drawable* other = new ColorDrawable(0xFF000000);
    ASSERT_FALSE(fl.checkDrawable(other));

    ASSERT_TRUE(fl.checkDrawable(nullptr));
    delete other;
}

TEST_F(FrameLayoutCts, AccessMeasureAllChildren) {
    auto* frame = new FrameLayout(&App::getInstance());
    frame->setLayoutParams(new ViewGroup::LayoutParams(
            ViewGroup::LayoutParams::WRAP_CONTENT,
            ViewGroup::LayoutParams::WRAP_CONTENT));
    auto* textView = new TextView(&App::getInstance());
    textView->setText("measured");
    textView->setLayoutParams(new FrameLayout::LayoutParams(60, 30));
    auto* button = new Button(&App::getInstance());
    button->setText("b");
    button->setLayoutParams(new FrameLayout::LayoutParams(50, 15));
    frame->addView(textView);
    frame->addView(button);
    GUIEnvironment::content()->addView(frame, 0);
    pumpFor(150);

    ASSERT_FALSE(frame->getMeasureAllChildren());

    // Both visible: the taller/wider child wins.
    ASSERT_EQ(textView->getMeasuredHeight(), frame->getMeasuredHeight());
    ASSERT_EQ(textView->getMeasuredWidth(), frame->getMeasuredWidth());

    // text GONE, measureAll false: the button determines the size.
    textView->setVisibility(View::GONE);
    frame->requestLayout();
    pumpFor(150);
    ASSERT_FALSE(frame->getMeasureAllChildren());
    ASSERT_EQ(button->getMeasuredHeight(), frame->getMeasuredHeight());
    ASSERT_EQ(button->getMeasuredWidth(), frame->getMeasuredWidth());

    // measureAll true: the GONE text view is measured again.
    frame->setMeasureAllChildren(true);
    frame->requestLayout();
    pumpFor(150);
    ASSERT_TRUE(frame->getMeasureAllChildren());
    ASSERT_EQ(textView->getMeasuredHeight(), frame->getMeasuredHeight());
    ASSERT_EQ(textView->getMeasuredWidth(), frame->getMeasuredWidth());

    GUIEnvironment::content()->removeView(frame);
    pumpFor(50);
    delete frame;
}

TEST_F(FrameLayoutCts, SetForegroundGravity) {
    auto* frame = new FrameLayout(&App::getInstance());
    frame->setLayoutParams(new ViewGroup::LayoutParams(300, 200));
    GUIEnvironment::content()->addView(frame, 0);
    pumpFor(150);
    ASSERT_EQ(nullptr, frame->getForeground());

    // Default gravity stretches the foreground to the container.
    auto* foreground = new ColorDrawable(0x800000FF);
    frame->setForeground(foreground);
    pumpFor(150);
    ASSERT_EQ(foreground, frame->getForeground());
    Rect bounds = foreground->getBounds();
    ASSERT_EQ(frame->getWidth(), bounds.width);
    ASSERT_EQ(frame->getHeight(), bounds.height);

    // CENTER gravity keeps intrinsic size, centered.
    auto* centered = new ColorDrawable(0x8000FF00);
    frame->setForeground(centered);
    frame->setForegroundGravity(Gravity::CENTER);
    pumpFor(150);
    bounds = centered->getBounds();
    ASSERT_EQ(300 / 2 - bounds.width / 2, bounds.left);
    ASSERT_EQ(200 / 2 - bounds.height / 2, bounds.top);

    GUIEnvironment::content()->removeView(frame);
    pumpFor(50);
    delete frame;
}

}  // namespace
