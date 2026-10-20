// Port of AOSP CTS FrameLayoutTest (android-12 CTS tree; framework refs
// android-36) — LP conversion family, verifyDrawable, measureAllChildren
// semantics, the foreground gravity bounds contract, the transparent-region
// gather, the AttributeSet LP parse, and the foreground-tint apply chain.
//
// FULL @Test LEDGER (AOSP FrameLayoutTest.java -> this file):
//   testConstructor ...................... EXECUTABLE Constructor
//        (Context / null-attrs arms; the AttributeSet ctor arms ride the
//        parser seam noted under testGenerateLayoutParams2)
//   testSetForegroundGravity ............. EXECUTABLE SetForegroundGravity
//   testGatherTransparentRegion .......... EXECUTABLE GatherTransparentRegion
//        Phase 1 only. gatherTransparentRegion(Cairo::RefPtr<Cairo::Region>)
//        is ported (view.cc:1531 View, viewgroup.cc:3414 ViewGroup). The
//        AOSP phase-2 leg (container.requestTransparentRegion(frameLayout),
//        FrameLayoutTest.java:161-164) needs ViewGroup::requestTransparentRegion(
//        View) (AOSP ViewGroup.java:7340) — NOT ported: no writer of
//        PFLAG_REQUEST_TRANSPARENT_REGIONS exists in src/gui, so the
//        post-request re-assert is deferred to that port (see ledger note
//        in the case body).
//   testAccessMeasureAllChildren ......... EXECUTABLE AccessMeasureAllChildren
//   testGenerateLayoutParams1 ............ EXECUTABLE GenerateLayoutParams1
//   testGenerateLayoutParams2 ............ EXECUTABLE GenerateLayoutParams2
//        AOSP parses its own res/layout/framelayout_layout.xml root
//        (match_parent / match_parent / layout_gravity="bottom"). The shared
//        gui_test pak has no layout carrying layout_gravity and this wave
//        adds no assets, so the AttributeSet rides the framework's compiled
//        date_picker_legacy.xml root (fill_parent / fill_parent /
//        layout_gravity="center_horizontal"): the same binary-AXML
//        dimension-keyword + gravity-enum coercion machinery
//        (FrameLayout::LayoutParams(c,attrs), framelayout.cc:284-290), with
//        CENTER_HORIZONTAL in place of AOSP's BOTTOM. A text-XML
//        (istringstream) parser cannot serve this ctor — Theme::
//        obtainStyledAttributes drops non-binary sets (resources.cc:578-610).
//   testCheckLayoutParams ................ EXECUTABLE CheckLayoutParams
//   testGenerateLayoutParamsFromMarginParams
//                                     .... EXECUTABLE GenerateLayoutParamsFromMarginParams
//   testGenerateDefaultLayoutParams ...... EXECUTABLE GenerateDefaultLayoutParams
//   testVerifyDrawable ................... EXECUTABLE VerifyDrawable
//   testForegroundTint ................... EXECUTABLE ForegroundTint (code arm)
//        The Mockito spy maps to TintProbeDrawable (setTintList is virtual,
//        drawable.h:161; Drawable::mutate() returns this, drawable.cc:89-91,
//        so applyForegroundTint's mutate-reassign, view.cc:5859, keeps the
//        probe identity). The XML-inflated leg (foregroundTint /
//        foregroundTintMode attrs on R.id.foreground_tint,
//        FrameLayoutTest.java:287-292) is deferred: the framework parses
//        both attrs (view.cc:534-539) but no compiled layout in any pak
//        carries android:foregroundTint (one-file wave adds no assets), and
//        the leg's second assert needs getForegroundTintMode() (AOSP
//        View.java:26962) which the port lacks — view.h:1236 has only the
//        setter.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <guienvironment.h>
#include <widget/framelayout.h>
#include <widget/internal_R.h>
#include <widget/textview.h>
#include <widget/button.h>
#include <drawable/colordrawable.h>
#include <drawable/colorstatelist.h>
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

// Ported CTS util: android.view.cts.util.XmlUtils#beginDocument — walk the
// parser to its first START_TAG (viewgroup_cts_tests idiom).
int beginDocument(XmlPullParser& parser) {
    int type;
    do {
        type = parser.next();
    } while (type != XmlPullParser::START_TAG && type != XmlPullParser::END_DOCUMENT);
    return type;
}

// Mockito spy stand-in for testForegroundTint: ColorDrawable recording every
// setTintList delivery (count + captured list). Valid because setTintList is
// virtual (drawable.h:161) and Drawable::mutate() returns this
// (drawable.cc:89-91), so View::applyForegroundTint's mDrawable reassignment
// never swaps the probe out from under the recorder.
class TintProbeDrawable : public ColorDrawable {
public:
    explicit TintProbeDrawable(int color) : ColorDrawable(color) {}
    int tintListCalls = 0;
    RefPtr<ColorStateList> lastTint;
    void setTintList(const RefPtr<ColorStateList>& tint) override {
        tintListCalls++;
        lastTint = tint;
        ColorDrawable::setTintList(tint);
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
    frame->setLayoutParams(new FrameLayout::LayoutParams(300, 200));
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
    /* setForeground is BORROWED in the port (view.cc:5699-5705 detaches the
       old drawable but never deletes it - AOSP GC's it; badgeutils/
       navigationmenupresenter depend on the detach-only contract). The
       replaced drawable stays caller-owned: free it AFTER the swap (the
       detach block inside setForeground still touches it - vg invalid
       reads when deleted before). */
    delete foreground;
    frame->setForegroundGravity(Gravity::CENTER);
    pumpFor(150);
    bounds = centered->getBounds();
    ASSERT_EQ(300 / 2 - bounds.width / 2, bounds.left);
    ASSERT_EQ(200 / 2 - bounds.height / 2, bounds.top);

    GUIEnvironment::content()->removeView(frame);
    pumpFor(50);
    delete frame;
}

TEST_F(FrameLayoutCts, GenerateLayoutParams2) {
    // AOSP parses the framelayout_layout.xml root (match_parent/match_parent/
    // layout_gravity="bottom") into a binary AXML AttributeSet. No gui_test
    // layout carries layout_gravity (one-file wave adds no assets), so the
    // parser rides the framework's date_picker_legacy.xml root instead:
    // fill_parent/fill_parent/layout_gravity="center_horizontal" — the same
    // compiled dimension-keyword and gravity-enum resolution, with
    // CENTER_HORIZONTAL standing in for AOSP's BOTTOM (ledger note).
    auto parser = App::getInstance().getResources().getLayout(
            cdroid::internal::R::layout::date_picker_legacy);
    ASSERT_TRUE(parser != nullptr);
    ASSERT_EQ(XmlPullParser::START_TAG, beginDocument(*parser));

    FrameLayout fl(&App::getInstance());
    auto* params = fl.generateLayoutParams(*parser);
    ASSERT_NE(nullptr, params);
    ASSERT_EQ(ViewGroup::LayoutParams::MATCH_PARENT, params->width);
    ASSERT_EQ(ViewGroup::LayoutParams::MATCH_PARENT, params->height);
    ASSERT_EQ(Gravity::CENTER_HORIZONTAL, params->gravity);
    delete params;
}

TEST_F(FrameLayoutCts, GatherTransparentRegion) {
    // AOSP phase 1 (FrameLayoutTest.java:150-159): foreground + CENTER
    // gravity on the ATTACHED frame, Region(foreground bounds), then
    // assertTrue(gatherTransparentRegion(region)). The AOSP phase-2 leg
    // (container.requestTransparentRegion + re-gather, :161-164) is deferred:
    // ViewGroup::requestTransparentRegion(View) (AOSP ViewGroup.java:7340)
    // is not ported — no PFLAG_REQUEST_TRANSPARENT_REGIONS writer exists in
    // src/gui (framework gap).
    auto* frame = new FrameLayout(&App::getInstance());
    frame->setLayoutParams(new FrameLayout::LayoutParams(120, 120));
    GUIEnvironment::content()->addView(frame, 0);
    pumpFor(150);

    auto* foreground = new ColorDrawable(0x800000FF);
    frame->setForeground(foreground);
    frame->setForegroundGravity(Gravity::CENTER);
    pumpFor(150);

    const Rect bounds = foreground->getBounds();
    auto region = Cairo::Region::create(
            Cairo::RectangleInt{bounds.left, bounds.top, bounds.width, bounds.height});
    EXPECT_TRUE(frame->gatherTransparentRegion(region));
    // Null-region arm: the opaque fast path (viewgroup_cts_tests idiom).
    EXPECT_TRUE(frame->gatherTransparentRegion(nullptr));

    GUIEnvironment::content()->removeView(frame);
    pumpFor(50);
    delete frame;
}

TEST_F(FrameLayoutCts, ForegroundTint) {
    // AOSP code arm (FrameLayoutTest.java:294-316); the Mockito spy maps to
    // TintProbeDrawable. The XML-inflated leg (:287-292) is deferred (ledger
    // note): no compiled layout carries android:foregroundTint and
    // getForegroundTintMode() (AOSP View.java:26962) is not ported.
    FrameLayout view(&App::getInstance());

    auto* foreground = new TintProbeDrawable(Color::WHITE);
    view.setForeground(foreground);
    // verify(foreground, never()).setTintList(...): no tint is set yet, so
    // applyForegroundTint's mTintInfo==nullptr guard skips the delivery.
    EXPECT_EQ(0, foreground->tintListCalls);

    view.setForegroundTintList(ColorStateList::valueOf(Color::RED));
    // verify(foreground, times(1)).setTintList(captor.capture()).
    EXPECT_EQ(1, foreground->tintListCalls);
    ASSERT_NE(nullptr, foreground->lastTint.get());
    ASSERT_EQ(1u, foreground->lastTint->getStates().size());
    EXPECT_EQ(Color::RED, foreground->lastTint->getColorForState({}, Color::BLUE));
    EXPECT_EQ(Color::RED, view.getForegroundTintList()->getDefaultColor());

    // Mockito.reset(foreground); setForeground(null) + setForeground(foreground)
    // re-applies the stored tint exactly once more.
    foreground->tintListCalls = 0;
    view.setForeground(nullptr);
    view.setForeground(foreground);
    EXPECT_EQ(1, foreground->tintListCalls);
    ASSERT_NE(nullptr, foreground->lastTint.get());
    ASSERT_EQ(1u, foreground->lastTint->getStates().size());
    EXPECT_EQ(Color::RED, foreground->lastTint->getColorForState({}, Color::BLUE));
}

}  // namespace
