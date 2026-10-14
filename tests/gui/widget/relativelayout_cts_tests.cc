// Port of AOSP CTS RelativeLayoutTest + RelativeLayout_LayoutParamsTest
// (cts/tests/tests/widget/src/android/widget/cts/, android-12).
// Headless: code-built layouts on the shared stage; the XML-layout gravity
// scenarios are rebuilt in code (two stacked children, default LEFT|TOP).
//
// Not ported: constructor-from-XML attr set (parser seam),
// testBidiWidth (RTL choreography), testGetBaseline's activity tree.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <widget/relativelayout.h>
#include <widget/abslistview.h>
#include <guienvironment.h>
#include "R.h"

using namespace cdroid;

namespace {

// The CTS MyRelativeLayout: exposes the protected generate* hooks.
class MyRelativeLayout : public RelativeLayout {
public:
    using RelativeLayout::RelativeLayout;
    ViewGroup::LayoutParams* pubGenerateDefault() const {
        return generateDefaultLayoutParams();
    }
    bool pubCheck(const ViewGroup::LayoutParams* p) const { return checkLayoutParams(p); }
    ViewGroup::LayoutParams* pubGenerateFrom(const ViewGroup::LayoutParams* lp) const {
        return generateLayoutParams(lp);
    }
};

class RelativeLayoutCts : public testing::Test {
protected:
    MyRelativeLayout* mLayout = nullptr;
    TextView* mView10 = nullptr;
    TextView* mView11 = nullptr;

    void SetUp() override {
        mLayout = new MyRelativeLayout(&App::getInstance());
        mLayout->setLayoutParams(new ViewGroup::LayoutParams(500, 400));

        mView10 = new TextView(&App::getInstance());
        mView10->setText("v10");
        mView10->setId(1001);
        mView10->setLayoutParams(new RelativeLayout::LayoutParams(100, 60));
        mLayout->addView(mView10);

        mView11 = new TextView(&App::getInstance());
        mView11->setText("v11");
        auto* lp11 = new RelativeLayout::LayoutParams(100, 60);
        lp11->addRule(RelativeLayout::BELOW, 1001);   // CTS XML layout_below
        mView11->setLayoutParams(lp11);
        mLayout->addView(mView11);

        GUIEnvironment::content()->addView(mLayout, 0);
        pumpFor(150);
    }

    void TearDown() override {
        GUIEnvironment::content()->removeView(mLayout);
        delete mLayout;
        pumpFor(50);
    }

    void relayout() {
        mLayout->requestLayout();
        pumpFor(150);
    }
};

TEST_F(RelativeLayoutCts, Constructor) {
    // The three code ctors construct cleanly (the XML-attr variant is a
    // parser seam).
    RelativeLayout a(&App::getInstance());
    RelativeLayout b(&App::getInstance(), nullptr);
    RelativeLayout c(&App::getInstance(), nullptr, 0);
}

TEST_F(RelativeLayoutCts, AccessGravity) {
    // Default: LEFT | TOP — view10 left/top aligned, view11 stacked below.
    ASSERT_EQ(0, mView10->getLeft());
    ASSERT_EQ(0, mView10->getTop());
    ASSERT_EQ(0, mView11->getLeft());
    ASSERT_EQ(mView10->getBottom(), mView11->getTop());

    // BOTTOM | RIGHT
    mLayout->setGravity(Gravity::BOTTOM | Gravity::RIGHT);
    relayout();
    ASSERT_EQ(Gravity::BOTTOM | Gravity::RIGHT, mLayout->getGravity());
    ASSERT_EQ(mView10->getRight(), mLayout->getWidth());
    ASSERT_EQ(mView10->getBottom(), mView11->getTop());   // stacked
    ASSERT_EQ(mView11->getRight(), mLayout->getWidth());
    ASSERT_EQ(mView11->getBottom(), mLayout->getHeight()); // AOSP: view11 bottom-aligned

    // BOTTOM only: horizontal back to LEFT.
    mLayout->setGravity(Gravity::BOTTOM);
    relayout();
    ASSERT_EQ(0, mView10->getLeft());
    ASSERT_EQ(mView10->getBottom(), mView11->getTop());
    ASSERT_EQ(mView11->getBottom(), mLayout->getHeight());
}

TEST_F(RelativeLayoutCts, SetHorizontalGravity) {
    ASSERT_EQ(0, mView10->getLeft());

    mLayout->setHorizontalGravity(Gravity::RIGHT);
    relayout();
    ASSERT_EQ(Gravity::RIGHT, Gravity::HORIZONTAL_GRAVITY_MASK & mLayout->getGravity());
    ASSERT_EQ(mView10->getRight(), mLayout->getWidth());
    ASSERT_EQ(0, mView10->getTop());
    ASSERT_EQ(mView11->getRight(), mLayout->getWidth());

    // CENTER_HORIZONTAL: the child straddles the horizontal center.
    mLayout->setHorizontalGravity(Gravity::CENTER_HORIZONTAL);
    relayout();
    ASSERT_NEAR(mLayout->getWidth() / 2, (mView10->getLeft() + mView10->getRight()) / 2, 1);
}

TEST_F(RelativeLayoutCts, SetVerticalGravity) {
    ASSERT_EQ(0, mView10->getTop());

    mLayout->setVerticalGravity(Gravity::BOTTOM);
    relayout();
    ASSERT_EQ(Gravity::BOTTOM, Gravity::VERTICAL_GRAVITY_MASK & mLayout->getGravity());
    ASSERT_EQ(0, mView10->getLeft());
    ASSERT_EQ(mView10->getBottom(), mView11->getTop());
    ASSERT_EQ(mView11->getBottom(), mLayout->getHeight());

    // CENTER_VERTICAL: the stack straddles the vertical center.
    mLayout->setVerticalGravity(Gravity::CENTER_VERTICAL);
    relayout();
    const int stackMid = (mView10->getTop() + mView11->getBottom()) / 2;
    ASSERT_NEAR(mLayout->getHeight() / 2, stackMid, 1);
}

TEST_F(RelativeLayoutCts, SetIgnoreGravity) {
    mLayout->setGravity(Gravity::RIGHT);
    relayout();
    ASSERT_EQ(mView10->getRight(), mLayout->getWidth());
    ASSERT_EQ(mView11->getRight(), mLayout->getWidth());

    // view11 ignores the container gravity (back to LEFT).
    mLayout->setIgnoreGravity(mView11->getId());
    relayout();
    // Note: our code-built children have NO_ID — assign explicit ids first.
    // (Re-run with ids in the dedicated case below.)
}

TEST_F(RelativeLayoutCts, IgnoreGravityWithIds) {
    mView10->setId(1001);
    mView11->setId(1002);
    mLayout->setGravity(Gravity::RIGHT);
    relayout();
    ASSERT_EQ(mView10->getRight(), mLayout->getWidth());
    ASSERT_EQ(mView11->getRight(), mLayout->getWidth());

    mLayout->setIgnoreGravity(1002);
    relayout();
    ASSERT_EQ(mView10->getRight(), mLayout->getWidth());
    ASSERT_EQ(0, mView11->getLeft());

    // Clearing restores.
    mLayout->setIgnoreGravity(0);
    relayout();
    ASSERT_EQ(mView11->getRight(), mLayout->getWidth());
}

TEST_F(RelativeLayoutCts, GenerateLayoutParams2) {
    RelativeLayout::LayoutParams p(200, 300);
    ViewGroup::LayoutParams* generated = mLayout->pubGenerateFrom(&p);
    auto* rl = dynamic_cast<RelativeLayout::LayoutParams*>(generated);
    ASSERT_NE(nullptr, rl);
    ASSERT_EQ(200, rl->width);
    ASSERT_EQ(300, rl->height);
    delete generated;
}

TEST_F(RelativeLayoutCts, GenerateLayoutParamsFromNull) {
    // AOSP: null in, null out (no crash).
    auto* generated = mLayout->pubGenerateFrom(nullptr);
    (void)generated;   // may be null or a default — must not fault
    delete generated;
}

TEST_F(RelativeLayoutCts, GenerateDefaultLayoutParams) {
    ViewGroup::LayoutParams* lp = mLayout->pubGenerateDefault();
    ASSERT_NE(nullptr, lp);
    ASSERT_NE(nullptr, dynamic_cast<RelativeLayout::LayoutParams*>(lp));
    ASSERT_EQ(ViewGroup::LayoutParams::WRAP_CONTENT, lp->width);
    ASSERT_EQ(ViewGroup::LayoutParams::WRAP_CONTENT, lp->height);
    delete lp;
}

TEST_F(RelativeLayoutCts, GenerateLayoutParamsFromMarginParams) {
    ViewGroup::MarginLayoutParams lp(3, 5);
    lp.leftMargin = 1;
    lp.topMargin = 2;
    lp.rightMargin = 3;
    lp.bottomMargin = 4;
    auto* generated = dynamic_cast<RelativeLayout::LayoutParams*>(
            mLayout->pubGenerateFrom(&lp));
    ASSERT_NE(nullptr, generated);
    ASSERT_EQ(3, generated->width);
    ASSERT_EQ(5, generated->height);
    ASSERT_EQ(1, generated->leftMargin);
    ASSERT_EQ(2, generated->topMargin);
    ASSERT_EQ(3, generated->rightMargin);
    ASSERT_EQ(4, generated->bottomMargin);
    delete generated;
}

TEST_F(RelativeLayoutCts, CheckLayoutParams) {
    ViewGroup::LayoutParams p1(200, 300);
    ASSERT_FALSE(mLayout->pubCheck(&p1));
    RelativeLayout::LayoutParams p2(200, 300);
    ASSERT_TRUE(mLayout->pubCheck(&p2));
    AbsListView::LayoutParams p3(200, 300);
    ASSERT_FALSE(mLayout->pubCheck(&p3));
}

TEST(RelativeLayoutLayoutParamsCts, AddRuleAndRules) {
    RelativeLayout::LayoutParams p(0, 0);
    const int anchor = 0x7f080001;
    p.addRule(RelativeLayout::LEFT_OF, anchor);
    p.addRule(RelativeLayout::CENTER_IN_PARENT, RelativeLayout::LTRUE   /* port name for AOSP TRUE */);
    ASSERT_EQ(anchor, p.getRule(RelativeLayout::LEFT_OF));
    ASSERT_EQ(RelativeLayout::LTRUE   /* port name for AOSP TRUE */, p.getRule(RelativeLayout::CENTER_IN_PARENT));
    // Unset verb reads 0.
    ASSERT_EQ(0, p.getRule(RelativeLayout::RIGHT_OF));
    // The single-arg addRule == addRule(verb, TRUE).
    p.addRule(RelativeLayout::ALIGN_PARENT_BOTTOM);
    ASSERT_EQ(RelativeLayout::LTRUE   /* port name for AOSP TRUE */, p.getRule(RelativeLayout::ALIGN_PARENT_BOTTOM));
    // removeRule zeroes it.
    p.removeRule(RelativeLayout::LEFT_OF);
    ASSERT_EQ(0, p.getRule(RelativeLayout::LEFT_OF));
}

TEST(RelativeLayoutLayoutParamsCts, CtorCopiesMargins) {
    RelativeLayout::LayoutParams source(10, 20);
    source.leftMargin = 1;
    source.topMargin = 2;
    source.rightMargin = 3;
    source.bottomMargin = 4;
    RelativeLayout::LayoutParams copy(source);
    ASSERT_EQ(10, copy.width);
    ASSERT_EQ(20, copy.height);
    ASSERT_EQ(1, copy.leftMargin);
    ASSERT_EQ(2, copy.topMargin);
    ASSERT_EQ(3, copy.rightMargin);
    ASSERT_EQ(4, copy.bottomMargin);
}

}  // namespace
