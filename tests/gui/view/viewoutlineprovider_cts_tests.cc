// Port of AOSP CTS ViewOutlineProviderTest (android-12) — BACKGROUND / BOUNDS
// / PADDED_BOUNDS outline computation. Fully headless: the providers read view
// geometry directly, no attachment needed.
//
// Rect convention note: cdroid::Rect is {left, top, width, height} — the
// port-wide (l,t,r,b)->(l,t,w,h) seam. Outline::setRect/getRect round-trip
// that same convention, so the CTS assertions hold verbatim (AOSP expects
// Rect(l,t,r,b); the ported expectations below carry width/height in the
// trailing pair). Known hair (not asserted): AOSP empties a negative-extent
// rect (left>=right), the port only empties zero width/height.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <view/view.h>
#include <view/viewoutlineprovider.h>
#include <core/outline.h>
#include <core/path.h>
#include <drawable/colordrawable.h>
#include <drawable/gradientdrawable.h>
#include <widget/internal_R.h>
#include <guienvironment.h>

using namespace cdroid;

namespace {

Rect rectOf(int l, int t, int w, int h) {
    Rect r;
    r.set(l, t, w, h);
    return r;
}

class ViewOutlineProviderCts : public testing::Test {
protected:
    void TearDown() override { pumpFor(50); }
};

// AOSP testBackground: anonymous ColorDrawable overriding getOutline.
class OutlineDrawable : public ColorDrawable {
public:
    OutlineDrawable() : ColorDrawable(0xFF000000) {}
    void getOutline(Outline& outline) override {
        outline.setRect(1, 2, 3, 4);
        outline.setAlpha(0.123f);
    }
};

TEST_F(ViewOutlineProviderCts, Background) {
    View view(&App::getInstance());
    view.setLeft(100); view.setTop(200); view.setRight(300); view.setBottom(400);

    Outline outline;
    outline.setAlpha(1.0f);
    Rect queryRect;

    // The provider statics are const CallbackBases; invoke through a copy.
    ViewOutlineProvider background = OutlineProvider::BACKGROUND;

    // No background: outline is the size rect with 0 alpha.
    background(view, outline);
    outline.getRect(queryRect);
    ASSERT_EQ(rectOf(0, 0, 200, 200), queryRect);
    ASSERT_FLOAT_EQ(0.f, outline.getAlpha());

    // With background: outline passes through from the drawable.
    view.setBackground(new OutlineDrawable());
    background(view, outline);
    outline.getRect(queryRect);
    ASSERT_EQ(rectOf(1, 2, 3, 4), queryRect);
    ASSERT_NEAR(0.123f, outline.getAlpha(), 1e-3f);
}

TEST_F(ViewOutlineProviderCts, Bounds) {
    View view(&App::getInstance());

    Outline outline;
    Rect queryRect;
    outline.setAlpha(0.123f);
    ViewOutlineProvider bounds = OutlineProvider::BOUNDS;

    view.setLeft(1); view.setTop(2); view.setRight(3); view.setBottom(4);
    bounds(view, outline);
    outline.getRect(queryRect);
    // Local width/height; alpha untouched.
    ASSERT_EQ(rectOf(0, 0, 2, 2), queryRect);
    ASSERT_NEAR(0.123f, outline.getAlpha(), 1e-3f);

    view.setLeft(100); view.setTop(200); view.setRight(300); view.setBottom(400);
    bounds(view, outline);
    outline.getRect(queryRect);
    ASSERT_EQ(rectOf(0, 0, 200, 200), queryRect);
    ASSERT_NEAR(0.123f, outline.getAlpha(), 1e-3f);
}

TEST_F(ViewOutlineProviderCts, PaddedBounds) {
    View view(&App::getInstance());

    Outline outline;
    Rect queryRect;
    outline.setAlpha(0.123f);
    ViewOutlineProvider paddedBounds = OutlineProvider::PADDED_BOUNDS;

    view.setLeft(10); view.setTop(20); view.setRight(30); view.setBottom(40);
    view.setPadding(0, 0, 0, 0);
    paddedBounds(view, outline);
    outline.getRect(queryRect);
    ASSERT_EQ(rectOf(0, 0, 20, 20), queryRect);
    ASSERT_NEAR(0.123f, outline.getAlpha(), 1e-3f);

    view.setPadding(5, 5, 5, 5);
    paddedBounds(view, outline);
    outline.getRect(queryRect);
    // Inset by the 5px padding on every side: (5,5) origin, 10x10.
    ASSERT_EQ(rectOf(5, 5, 10, 10), queryRect);
    ASSERT_NEAR(0.123f, outline.getAlpha(), 1e-3f);
}

// setConvexPath AOSP-36 alignment (the long-standing "path must be convex"
// error): setConvexPath now forwards to setPath — the convexity check is
// gone from AOSP (Path.isConvex is curve-blind and misjudged legitimate
// rounded shapes). The fastscroll preview label drawable
// (inset + asymmetric-corner rounded rectangle, three corners 44dp and one
// square) logged on EVERY outline rebuild before the alignment.
TEST_F(ViewOutlineProviderCts, ConvexPathRoundedBackgroundNoConvexityCheck) {
    // The exact geometry class that used to trip it: per-corner radii array
    // (asymmetric) on a rectangle.
    GradientDrawable gd(GradientDrawable::Orientation::TOP_BOTTOM, {});
    gd.setCornerRadii({44, 44, 44, 44, 44, 0, 0, 0});
    gd.setBounds(0, 0, 200, 100);

    Outline outline;
    gd.getOutline(outline);
    // Path mode: no rect, radius undefined, outline live.
    Rect queryRect;
    ASSERT_FALSE(outline.getRect(queryRect));
    ASSERT_TRUE(outline.getRadius() < 0.f);
    ASSERT_FALSE(outline.isEmpty());
}

// AOSP setPath early-out: an empty path empties the outline (the old
// setConvexPath appended the empty path and still set path mode).
TEST_F(ViewOutlineProviderCts, ConvexPathEmptyPathEmptiesOutline) {
    Outline outline;
    outline.setRoundRect(0, 0, 10, 10, 2.f);
    ASSERT_FALSE(outline.isEmpty());

    Path empty;
    outline.setConvexPath(empty);
    ASSERT_TRUE(outline.isEmpty());
}

// End-to-end with the production drawable that carried the report: the
// framework fastscroll preview label (inset drawable wrapping the rounded
// shape). Asserts the whole inflation -> outline chain stays sane.
TEST_F(ViewOutlineProviderCts, FastScrollLabelDrawableOutline) {
    Drawable* label = App::getInstance().getDrawable(
            (int) internal::R::drawable::fastscroll_label_right_material);
    ASSERT_NE(nullptr, label);
    label->setBounds(0, 0, 320, 160);

    Outline outline;
    label->getOutline(outline);
    Rect queryRect;
    ASSERT_FALSE(outline.getRect(queryRect));
    ASSERT_TRUE(outline.getRadius() < 0.f);
    ASSERT_FALSE(outline.isEmpty());
}

}  // namespace
