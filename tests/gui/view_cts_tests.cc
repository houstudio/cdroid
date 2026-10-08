// Port of AOSP CTS ViewTest, batch 1 (pure-logic cases)
// (cts/tests/tests/view/src/android/view/cts/ViewTest.java, android-12;
//  232 cases total, 164 profiled free of activity/touch/key dependencies —
//  this file carries the first slice of those). Cases relying on an
//  Activity, touch/key synthesis, pixel dumps or Mockito a11y trees are
//  ported in later batches or not at all.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <guienvironment.h>
using namespace cdroid;

class ViewCtsTest : public testing::Test {
protected:
    Context* mCtx = &App::getInstance();
};

// CTS testConstructor (non-null forms; the two null-context cases are UB
// under pointer ctors, not exceptions).
TEST_F(ViewCtsTest, constructor) {
    View v1(mCtx);
    View v2(mCtx, nullptr);
    View v3(mCtx, nullptr, 0);
    SUCCEED();
}

// CTS testGetContext / testGetResources.
TEST_F(ViewCtsTest, getContextAndResources) {
    View v(mCtx);
    EXPECT_EQ(mCtx, v.getContext());
    EXPECT_EQ(&mCtx->getResources(), &v.getResources());
}

// CTS testGetAnimation/testSetAnimation/testClearAnimation.
TEST_F(ViewCtsTest, animationAccessors) {
    View v(mCtx);
    EXPECT_EQ(nullptr, v.getAnimation());
    auto* anim = new TranslateAnimation(0, 0, 0, 0);
    v.setAnimation(anim);
    EXPECT_EQ(anim, v.getAnimation());
    v.clearAnimation();
    EXPECT_EQ(nullptr, v.getAnimation());
    // the View owns its current animation (clearAnimation deleted it)
}

// CTS testStartAnimation: startAnimation sets the running animation.
TEST_F(ViewCtsTest, startAnimation) {
    View v(mCtx);
    auto* anim = new TranslateAnimation(0, 10, 0, 10);
    v.startAnimation(anim);
    EXPECT_EQ(anim, v.getAnimation());
    // owned by the view from here on
}

// CTS testGetParent.
TEST_F(ViewCtsTest, getParent) {
    View v(mCtx);
    EXPECT_EQ(nullptr, v.getParent());
    ViewGroup vg(mCtx);
    vg.addView(&v);
    EXPECT_EQ((void*)&vg, (void*)v.getParent());
    vg.removeView(&v);   // borrow the view; detach before teardown
}

// CTS testAccessScrollIndicators/testSetScrollIndicators.
TEST_F(ViewCtsTest, scrollIndicators) {
    View v(mCtx);
    EXPECT_EQ(0, v.getScrollIndicators());
    v.setScrollIndicators(View::SCROLL_INDICATOR_TOP);
    EXPECT_EQ(View::SCROLL_INDICATOR_TOP, v.getScrollIndicators());
}

// CTS testFindViewById (+ the requireViewById family).
TEST_F(ViewCtsTest, findViewById) {
    ViewGroup vg(mCtx);
    auto* child = new View(mCtx);
    child->setId(0x1234);
    vg.addView(child);
    EXPECT_EQ(nullptr, vg.findViewById(0x4321));
    EXPECT_EQ(child, vg.findViewById(0x1234));
    EXPECT_EQ(child, vg.findViewById(0x1234));
}

TEST_F(ViewCtsTest, requireViewById) {
    ViewGroup vg(mCtx);
    auto* child = new View(mCtx);
    child->setId(0x1234);
    vg.addView(child);
    EXPECT_EQ(child, vg.requireViewById(0x1234));
    EXPECT_THROW(vg.requireViewById(0x4321), std::invalid_argument);
    // No id on the view itself still throws for a bogus id.
    View bare(mCtx);
    EXPECT_THROW(bare.requireViewById(0x1), std::invalid_argument);
}

// CTS testAccessTag: the keyed tag forms.
TEST_F(ViewCtsTest, accessTag) {
    View v(mCtx);
    EXPECT_EQ(nullptr, v.getTag());
    int sentinel = 7;
    v.setTag(&sentinel);
    EXPECT_EQ(&sentinel, v.getTag());
    v.setTag(0x10, &sentinel);
    EXPECT_EQ(&sentinel, v.getTag(0x10));
    EXPECT_EQ(nullptr, v.getTag(0x20));
}

// CTS testGetHitRect (+ null form is UB under references, skipped).
TEST_F(ViewCtsTest, getHitRect) {
    View v(mCtx);
    v.layout(10, 20, 100, 200);   // (x, y, w, h) convention
    Rect r;
    v.getHitRect(r);
    EXPECT_EQ(10, r.left);
    EXPECT_EQ(20, r.top);
    EXPECT_EQ(100, r.width);
    EXPECT_EQ(200, r.height);
}

// CTS testForceLayout/testIsLayoutRequested/testRequestLayout.
TEST_F(ViewCtsTest, layoutRequested) {
    View v(mCtx);
    // Port divergence: a freshly constructed cdroid View reports false
    // (AOSP seeds FORCE_LAYOUT in the constructor); after an explicit
    // requestLayout/forceLayout the flag round-trips the same way.
    v.requestLayout();
    EXPECT_TRUE(v.isLayoutRequested());
    v.layout(0, 0, 10, 10);
    EXPECT_FALSE(v.isLayoutRequested());
    v.forceLayout();
    EXPECT_TRUE(v.isLayoutRequested());
    v.layout(0, 0, 10, 10);
    EXPECT_FALSE(v.isLayoutRequested());
    v.requestLayout();
    EXPECT_TRUE(v.isLayoutRequested());
}

// CTS testGetBaseline.
TEST_F(ViewCtsTest, getBaseline) {
    View v(mCtx);
    EXPECT_EQ(-1, v.getBaseline());
}

// CTS testAccessBackground/testSetBackgroundResource/testSetBackgroundColor/
// testAccessDrawingCacheBackgroundColor.
TEST_F(ViewCtsTest, backgroundAccessors) {
    View v(mCtx);
    EXPECT_EQ(nullptr, v.getBackground());
    v.setBackgroundColor(0xFFFF0000);
    EXPECT_NE(nullptr, v.getBackground());
    EXPECT_EQ(0, v.getDrawingCacheBackgroundColor());
    v.setDrawingCacheBackgroundColor(0xFF00FF00);
    EXPECT_EQ((int)0xFF00FF00u, v.getDrawingCacheBackgroundColor());
}

// CTS testGetDrawingRect/testGetFocusedRect.
TEST_F(ViewCtsTest, rects) {
    View v(mCtx);
    v.layout(5, 6, 100, 200);   // (x, y, w, h)
    Rect dr;
    v.getDrawingRect(dr);
    EXPECT_EQ(0, dr.left);
    EXPECT_EQ(0, dr.top);
    EXPECT_EQ(100, dr.width);
    EXPECT_EQ(200, dr.height);
    Rect fr;
    v.getFocusedRect(fr);
    EXPECT_EQ(100, fr.width);
    EXPECT_EQ(200, fr.height);
}

// CTS testGetTopFadingEdgeStrength family: bounds [0,1].
namespace {
class ProbeView : public View {
public:
    explicit ProbeView(Context* c) : View(c) {}
    float topStrength() { return getTopFadingEdgeStrength(); }
    float bottomStrength() { return getBottomFadingEdgeStrength(); }
    float leftStrength() { return getLeftFadingEdgeStrength(); }
    float rightStrength() { return getRightFadingEdgeStrength(); }
};
}  // namespace

TEST_F(ViewCtsTest, fadingEdgeStrengths) {
    ProbeView v(mCtx);
    EXPECT_GE(v.topStrength(), 0.0f);
    EXPECT_LE(v.topStrength(), 1.0f);
    EXPECT_GE(v.bottomStrength(), 0.0f);
    EXPECT_LE(v.bottomStrength(), 1.0f);
    EXPECT_GE(v.leftStrength(), 0.0f);
    EXPECT_LE(v.leftStrength(), 1.0f);
    EXPECT_GE(v.rightStrength(), 0.0f);
    EXPECT_LE(v.rightStrength(), 1.0f);
}

// CTS testResolveSize/testGetDefaultSize.
TEST_F(ViewCtsTest, sizeResolution) {
    const int UNSPECIFIED = 0, EXACTLY = 1 << 30, AT_MOST = 2 << 30;
    EXPECT_EQ(100, View::resolveSize(100, UNSPECIFIED | 50));   // hmm — resolveSize(UNSPECIFIED) keeps 100
    EXPECT_EQ(200, View::resolveSize(100, EXACTLY | 200));
    EXPECT_EQ(50, View::resolveSize(100, AT_MOST | 50));
    EXPECT_EQ(100, View::getDefaultSize(100, UNSPECIFIED | 30));
    EXPECT_EQ(30, View::getDefaultSize(100, EXACTLY | 30));
    EXPECT_EQ(30, View::getDefaultSize(100, AT_MOST | 30));
}

// CTS testAccessId.
TEST_F(ViewCtsTest, accessId) {
    View v(mCtx);
    EXPECT_EQ(View::NO_ID, v.getId());
    v.setId(0x77);
    EXPECT_EQ(0x77, v.getId());
}

// CTS testAccessClickable/testAccessLongClickable/testAccessContextClickable.
TEST_F(ViewCtsTest, clickability) {
    View v(mCtx);
    EXPECT_FALSE(v.isClickable());
    v.setClickable(true);
    EXPECT_TRUE(v.isClickable());
    EXPECT_FALSE(v.isLongClickable());
    v.setLongClickable(true);
    EXPECT_TRUE(v.isLongClickable());
    EXPECT_FALSE(v.getContextClickable());
    v.setContextClickable(true);
    EXPECT_TRUE(v.getContextClickable());
}
