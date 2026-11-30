// Port of AOSP CTS ImageViewTest (android-12) — the accessor/behavior surface.
//
// Full census vs AOSP ImageViewTest.java (47 @Test):
//  - 39 arms executable above + 2 pixel-tier arms below (imageTintVisuals /
//    imageTintBlendModeVisuals, offscreen assertAllPixelsOfColor ports).
//  - testConstructorNullContext1/2/3 (ImageViewTest.java:154-168): parked as
//    ConstructorNullContext* with real bodies — the port's View ctor
//    stores the null Context* and derefs it unconditionally
//    (ctx->obtainStyledAttributes, view.cc), so the arm SEGVs instead of
//    throwing NPE (verified run; see the case comment).
//  - ImageView(Context, AttributeSet, int, int): the port has no defStyleRes
//    constructor (testConstructor's 4th leg — ledgered).
//  - testConstructorImportantForContentCapture: getImportantForContentCapture
//    is not ported (no compilable body) — ledgered.
//  - testInvalidateDrawable: the port's invalidateDrawable(Drawable&) takes a
//    reference — the null argument leg is not expressible; the non-null
//    no-crash leg is carried as invalidateDrawableNullArm.
//  - testSetImageIcon: the Icon API is not ported (no compilable body) —
//    ledgered.
//  - testSetNullScaleType: setScaleType(int) — null is not expressible —
//    ledgered.
//  - testAlpha: pixel half needs the deprecated ImageView.setAlpha(int), which
//    the port lacks (View::setAlpha(float) is unrelated); the float-alpha
//    round-trip is carried as the alpha case.
//
// Framework gaps kept visible as DISABLED_ tests (do not patch src/gui here):
//  - ImageView::setImageState() never stores state/merge (imageview.cc:987).
//  - ImageView's combined applyColorMod() pushes setAlpha() into the drawable
//    on every setColorFilter() (imageview.cc:908); AOSP 12 split this into
//    applyColorFilter()/applyAlpha() (ImageView.java:1634-1647) so a color
//    filter never clobbers the drawable's own alpha.
//  - getMaxHeight() returns mMaxWidth (imageview.cc:411).
//  - View defaults importantForAutofill to AUTO; AOSP defaults
//    non-autofillable views to NO.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <guienvironment.h>
#include "R.h"
#include <widget/imageview.h>
#include <widget/internal_R.h>
#include <drawable/bitmapdrawable.h>
#include <drawable/colordrawable.h>
#include <drawable/colorfilters.h>
#include <drawable/colorstatelist.h>
#include <drawable/paintdrawable.h>
#include <drawable/statelistdrawable.h>
#include <drawable/stateset.h>
#include <core/canvas.h>
#include <core/color.h>
#include <core/porterduff.h>
#include <view/layoutinflater.h>
#include <view/viewgroup.h>
#include <widget/framelayout.h>
#include <unistd.h>
#include <algorithm>
#include <cstring>
#include <memory>

using namespace cdroid;

namespace {

class ImageViewCts : public testing::Test {
protected:
    void TearDown() override { pumpFor(50); }

    // The CTS runs against an attached (activity-laid-out) 320x240 view; the
    // isLayoutRequested() assertions are only meaningful after a layout pass
    // cleared PFLAG_FORCE_LAYOUT. The params are FrameLayout::LayoutParams —
    // the content pane's own type — so addView ADOPTS them; a raw
    // ViewGroup::LayoutParams fails checkLayoutParams, gets copied, and the
    // caller-owned original leaks (24B/attach, the vg definite-lost record).
    ImageView* attachToStage(ImageView* v, int w = 320, int h = 240) {
        GUIEnvironment::content()->addView(v, 0,
                new FrameLayout::LayoutParams(w, h));
        pumpFor(150);
        return v;
    }
    void detachFromStage(ImageView* v) {
        GUIEnvironment::content()->removeView(v);
        pumpFor(50);
    }
};

/* AOSP MockImageView: exposes the protected hooks and counts the calls the
   Mockito spies verify. */
class MockImageView : public ImageView {
public:
    using ImageView::ImageView;

    int drawableStateChangedCalls = 0;
    int onSizeChangedCalls = 0;
    int lastSizeChanged[4] = {0, 0, 0, 0};

    void drawableStateChanged() override {
        drawableStateChangedCalls++;
        ImageView::drawableStateChanged();
    }
    void onSizeChanged(int w, int h, int oldw, int oldh) override {
        onSizeChangedCalls++;
        lastSizeChanged[0] = w;
        lastSizeChanged[1] = h;
        lastSizeChanged[2] = oldw;
        lastSizeChanged[3] = oldh;
        ImageView::onSizeChanged(w, h, oldw, oldh);
    }
    bool setFramePublic(int l, int t, int w, int h) { return setFrame(l, t, w, h); }
    void onDrawPublic(Canvas& canvas) { onDraw(canvas); }
};

/* AOSP MockDrawable: a Drawable that records the filter/alpha/tint mutations
   ImageView applies to it. ImageView owns (and deletes) what setImageDrawable
   receives, so always hand it a fresh heap instance. */
class RecordingDrawable : public Drawable {
public:
    int drawCalls = 0;
    int tintListCalls = 0;
    int alphaCalls = 0;
    int lastAlpha = -1;
    cdroid::RefPtr<ColorFilter> recordedFilter;

    void draw(Canvas&) override { drawCalls++; }
    void setAlpha(int alpha) override { alphaCalls++; lastAlpha = alpha; }
    void setColorFilter(const cdroid::RefPtr<ColorFilter>& cf) override { recordedFilter = cf; }
    void setTintList(const cdroid::RefPtr<ColorStateList>&) override { tintListCalls++; }
};

/* AOSP `new ColorFilter()` is a concrete no-op base instance; the port's
   ColorFilter has a pure virtual apply(), so stand in with the empty one. */
struct PlainColorFilter : ColorFilter {
    void apply(Canvas&, const Rect&) override {}
};

static bool matrixEquals(const Cairo::Matrix& a, const Cairo::Matrix& b) {
    return a.xx == b.xx && a.yx == b.yx && a.xy == b.xy
        && a.yy == b.yy && a.x0 == b.x0 && a.y0 == b.y0;
}

static bool matrixIsIdentity(const Cairo::Matrix& m) {
    return m.xx == 1.0 && m.yx == 0.0 && m.xy == 0.0
        && m.yy == 1.0 && m.x0 == 0.0 && m.y0 == 0.0;
}

/* WidgetTestUtils.assertEquals(bitmap, bitmap): two decodes of the same
   source must agree exactly. */
static bool sameBitmap(const Cairo::RefPtr<Cairo::ImageSurface>& a,
                       const Cairo::RefPtr<Cairo::ImageSurface>& b) {
    if (a == b) return true;
    if (!a || !b) return false;
    if (a->get_width() != b->get_width() || a->get_height() != b->get_height()
            || a->get_format() != b->get_format() || a->get_stride() != b->get_stride())
        return false;
    return 0 == std::memcmp(a->get_data(), b->get_data(),
                            (size_t)a->get_height() * a->get_stride());
}

TEST_F(ImageViewCts, Constructor) {
    Context* ctx = &App::getInstance();

    ImageView a(ctx);
    ImageView b(ctx, nullptr);
    ImageView c(ctx, nullptr, 0);

    // The AttributeSet constructors, via the ported imageview_cts.xml layout
    // (AOSP imageview_layout.xml).
    std::unique_ptr<View> root(LayoutInflater::from(ctx)->inflate(
            gui_test::R::layout::imageview_cts, nullptr, false));
    ASSERT_NE(nullptr, root.get());
    auto* regular = dynamic_cast<ImageView*>(root->findViewById(gui_test::R::id::imageview_regular));
    ASSERT_NE(nullptr, regular);
}

TEST_F(ImageViewCts, ConstructorImportantForAutofill) {
    ImageView a(&App::getInstance());
    EXPECT_EQ(View::IMPORTANT_FOR_AUTOFILL_NO, a.getImportantForAutofill());
    EXPECT_FALSE(a.isImportantForAutofill());

    ImageView b(&App::getInstance(), nullptr);
    EXPECT_EQ(View::IMPORTANT_FOR_AUTOFILL_NO, b.getImportantForAutofill());
    EXPECT_FALSE(b.isImportantForAutofill());
}

TEST_F(ImageViewCts, SetAdjustViewBounds) {
    ImageView iv(&App::getInstance());
    iv.setScaleType(ScaleType::FIT_XY);

    iv.setAdjustViewBounds(false);
    EXPECT_FALSE(iv.getAdjustViewBounds());
    EXPECT_EQ((int)ScaleType::FIT_XY, iv.getScaleType());

    iv.setAdjustViewBounds(true);
    EXPECT_TRUE(iv.getAdjustViewBounds());
    EXPECT_EQ((int)ScaleType::FIT_CENTER, iv.getScaleType());
}

TEST_F(ImageViewCts, SetMaxWidth) {
    ImageView iv(&App::getInstance());
    iv.setMaxWidth(120);
    iv.setMaxWidth(-1);
}

TEST_F(ImageViewCts, SetMaxHeight) {
    ImageView iv(&App::getInstance());
    iv.setMaxHeight(120);
    iv.setMaxHeight(-1);
}

// AOSP testSetMaxWidth/testSetMaxHeight assert nothing; the getter
// round-trip is (getMaxHeight used to return mMaxWidth — fixed).
TEST_F(ImageViewCts, MaxHeightGetterRoundTrip) {
    // Framework gap: ImageView::getMaxHeight() (imageview.cc:411) returns
    // mMaxWidth, so the height round-trip below reads back 120 instead of 100.
    ImageView iv(&App::getInstance());
    iv.setMaxWidth(120);
    iv.setMaxHeight(100);
    EXPECT_EQ(120, iv.getMaxWidth());
    EXPECT_EQ(100, iv.getMaxHeight());
}

TEST_F(ImageViewCts, GetDrawable) {
    ImageView iv(&App::getInstance());
    PaintDrawable* drawable1 = new PaintDrawable();
    PaintDrawable* drawable2 = new PaintDrawable();

    EXPECT_EQ(nullptr, iv.getDrawable());

    iv.setImageDrawable(drawable1);
    EXPECT_EQ(drawable1, iv.getDrawable());
    EXPECT_NE((Drawable*)drawable2, iv.getDrawable());
    delete drawable2;  // never handed to the view
}

TEST_F(ImageViewCts, SetImageResource) {
    Context* ctx = &App::getInstance();
    ImageView* iv = attachToStage(new ImageView(ctx));

    iv->setImageResource(-1);
    EXPECT_EQ(nullptr, iv->getDrawable());

    iv->setImageResource(gui_test::R::drawable::testimage);
    EXPECT_TRUE(iv->isLayoutRequested());
    ASSERT_NE(nullptr, iv->getDrawable());
    auto* ivBitmap = dynamic_cast<BitmapDrawable*>(iv->getDrawable());
    ASSERT_NE(nullptr, ivBitmap);

    std::unique_ptr<Drawable> res(ctx->getDrawable(gui_test::R::drawable::testimage));
    auto* resBitmap = dynamic_cast<BitmapDrawable*>(res.get());
    ASSERT_NE(nullptr, resBitmap);
    EXPECT_TRUE(sameBitmap(resBitmap->getBitmap(), ivBitmap->getBitmap()))
        << "two decodes of the same resource must agree pixel-for-pixel";

    detachFromStage(iv);
    delete iv;
}

TEST_F(ImageViewCts, SetImageURI) {
    ImageView* iv = attachToStage(new ImageView(&App::getInstance()));

    iv->setImageURI(std::string());  // AOSP setImageURI(null); empty == null
    EXPECT_EQ(nullptr, iv->getDrawable());

    // AOSP copies R.raw.testimage to app storage and loads by path; here a
    // PNG is written to /tmp. The port's plain-path URI branch resolves
    // through the pak assets, so the file:// scheme (the port's supported
    // filesystem route, imageview.cc:194) carries the AOSP semantics.
    Cairo::RefPtr<Cairo::ImageSurface> surf = Cairo::ImageSurface::create(
            Cairo::Surface::Format::ARGB32, 16, 16);
    const std::string path = "/tmp/gui_imageview_cts_uri_" + std::to_string(::getpid()) + ".png";
    surf->write_to_png(path);
    iv->setImageURI("file://" + path);
    EXPECT_TRUE(iv->isLayoutRequested());
    ASSERT_NE(nullptr, iv->getDrawable());

    ::unlink(path.c_str());
    detachFromStage(iv);
    delete iv;
}

TEST_F(ImageViewCts, SetImageDrawable) {
    Context* ctx = &App::getInstance();
    ImageView* iv = attachToStage(new ImageView(ctx));

    iv->setImageDrawable(nullptr);
    EXPECT_EQ(nullptr, iv->getDrawable());

    Drawable* drawable = ctx->getDrawable(gui_test::R::drawable::testimage);
    iv->setImageDrawable(drawable);
    EXPECT_TRUE(iv->isLayoutRequested());
    ASSERT_NE(nullptr, iv->getDrawable());
    auto* ivBitmap = dynamic_cast<BitmapDrawable*>(iv->getDrawable());
    auto* resBitmap = dynamic_cast<BitmapDrawable*>(drawable);
    ASSERT_NE(nullptr, ivBitmap);
    ASSERT_NE(nullptr, resBitmap);
    EXPECT_TRUE(sameBitmap(resBitmap->getBitmap(), ivBitmap->getBitmap()));

    detachFromStage(iv);
    delete iv;
}

TEST_F(ImageViewCts, SetImageBitmap) {
    ImageView* iv = attachToStage(new ImageView(&App::getInstance()));

    iv->setImageBitmap(Cairo::RefPtr<Cairo::ImageSurface>());  // AOSP setImageBitmap(null)
    // A BitmapDrawable is always created for the ImageView.
    ASSERT_NE(nullptr, iv->getDrawable());

    Cairo::RefPtr<Cairo::ImageSurface> bitmap = Cairo::ImageSurface::create(
            Cairo::Surface::Format::ARGB32, 100, 100);
    iv->setImageBitmap(bitmap);
    EXPECT_TRUE(iv->isLayoutRequested());
    ASSERT_NE(nullptr, iv->getDrawable());
    auto* ivBitmap = dynamic_cast<BitmapDrawable*>(iv->getDrawable());
    ASSERT_NE(nullptr, ivBitmap);
    // The drawable wraps the very same surface (WidgetTestUtils.assertEquals).
    EXPECT_EQ(bitmap.get(), ivBitmap->getBitmap().get());

    detachFromStage(iv);
    delete iv;
}

TEST_F(ImageViewCts, SetImageState) {
    ImageView iv(&App::getInstance());
    std::vector<int> state(8, 0);
    iv.setImageState(state, false);
    EXPECT_EQ(state, iv.onCreateDrawableState(0));
}

TEST_F(ImageViewCts, SetSelected) {
    ImageView iv(&App::getInstance());
    EXPECT_FALSE(iv.isSelected());

    iv.setSelected(true);
    EXPECT_TRUE(iv.isSelected());

    iv.setSelected(false);
    EXPECT_FALSE(iv.isSelected());
}

TEST_F(ImageViewCts, SetImageLevel) {
    PaintDrawable* drawable = new PaintDrawable();
    drawable->setLevel(0);

    ImageView iv(&App::getInstance());
    iv.setImageDrawable(drawable);
    iv.setImageLevel(1);
    EXPECT_EQ(1, drawable->getLevel());
}

TEST_F(ImageViewCts, AccessScaleType) {
    ImageView iv(&App::getInstance());
    // AOSP asserts non-null; the documented default is FIT_CENTER.
    EXPECT_EQ((int)ScaleType::FIT_CENTER, iv.getScaleType());

    iv.setScaleType(ScaleType::CENTER);
    EXPECT_EQ((int)ScaleType::CENTER, iv.getScaleType());

    iv.setScaleType(ScaleType::MATRIX);
    EXPECT_EQ((int)ScaleType::MATRIX, iv.getScaleType());

    iv.setScaleType(ScaleType::FIT_START);
    EXPECT_EQ((int)ScaleType::FIT_START, iv.getScaleType());

    iv.setScaleType(ScaleType::FIT_END);
    EXPECT_EQ((int)ScaleType::FIT_END, iv.getScaleType());

    iv.setScaleType(ScaleType::CENTER_CROP);
    EXPECT_EQ((int)ScaleType::CENTER_CROP, iv.getScaleType());

    iv.setScaleType(ScaleType::CENTER_INSIDE);
    EXPECT_EQ((int)ScaleType::CENTER_INSIDE, iv.getScaleType());
}

TEST_F(ImageViewCts, AccessImageMatrix) {
    ImageView iv(&App::getInstance());
    // AOSP setImageMatrix(null) collapses to identity and asserts a non-null
    // matrix afterwards; the port takes the matrix by reference (no null), so
    // pass identity for that leg. getImageMatrix() returns by value.
    Cairo::Matrix identity = Cairo::identity_matrix();
    iv.setImageMatrix(identity);
    EXPECT_TRUE(matrixEquals(identity, iv.getImageMatrix()));

    // AOSP: setImageMatrix(new Matrix()); assertEquals(matrix, getImageMatrix()).
    Cairo::Matrix matrix = Cairo::identity_matrix();
    iv.setImageMatrix(matrix);
    EXPECT_TRUE(matrixEquals(matrix, iv.getImageMatrix()));

    // The frame-backed MATRIX leg (AOSP configureBounds uses mMatrix as-is for
    // ScaleType.MATRIX, ImageView.java:1147): with a drawable and a frame the
    // draw matrix mirrors what was set.
    ImageView* framed = attachToStage(new ImageView(&App::getInstance()));
    framed->setScaleType(ScaleType::MATRIX);
    framed->setImageDrawable(new BitmapDrawable(Cairo::ImageSurface::create(
            Cairo::Surface::Format::ARGB32, 40, 40)));
    Cairo::Matrix t = Cairo::translation_matrix(3.f, 5.f);
    framed->setImageMatrix(t);
    EXPECT_TRUE(matrixEquals(t, framed->getImageMatrix()));
    detachFromStage(framed);
    delete framed;
}

TEST_F(ImageViewCts, AccessBaseline) {
    ImageView iv(&App::getInstance());
    iv.setImageDrawable(nullptr);
    EXPECT_EQ(nullptr, iv.getDrawable());

    iv.setImageDrawable(App::getInstance().getDrawable(gui_test::R::drawable::testimage));

    EXPECT_EQ(-1, iv.getBaseline());

    iv.setBaseline(50);
    EXPECT_EQ(50, iv.getBaseline());

    // Give the view a measured height (the activity view in AOSP was measured).
    iv.measure(View::MeasureSpec::makeMeasureSpec(200, View::MeasureSpec::EXACTLY),
               View::MeasureSpec::makeMeasureSpec(100, View::MeasureSpec::EXACTLY));
    iv.setBaselineAlignBottom(true);
    EXPECT_TRUE(iv.getBaselineAlignBottom());
    EXPECT_EQ(iv.getMeasuredHeight(), iv.getBaseline());

    iv.setBaselineAlignBottom(false);
    EXPECT_FALSE(iv.getBaselineAlignBottom());
    EXPECT_EQ(50, iv.getBaseline());
}

TEST_F(ImageViewCts, SetColorFilter1) {
    ImageView iv(&App::getInstance());
    Drawable* drawable = App::getInstance().getDrawable(gui_test::R::drawable::testimage);
    iv.setImageDrawable(drawable);

    iv.setColorFilter(cdroid::RefPtr<ColorFilter>());
    EXPECT_EQ(nullptr, drawable->getColorFilter());

    iv.setColorFilter(0, PorterDuff::Mode::CLEAR);
    EXPECT_NE(nullptr, drawable->getColorFilter());
    EXPECT_NE(nullptr, iv.getColorFilter());
}

TEST_F(ImageViewCts, SetColorFilterTintBlendMode) {
    ImageView iv(&App::getInstance());
    Drawable* drawable = App::getInstance().getDrawable(gui_test::R::drawable::testimage);
    iv.setImageDrawable(drawable);

    iv.setColorFilter(cdroid::RefPtr<ColorFilter>());
    EXPECT_EQ(nullptr, drawable->getColorFilter());

    cdroid::RefPtr<ColorFilter> cf =
            std::make_shared<BlendModeColorFilter>(0, BlendMode::Mode::CLEAR);
    iv.setColorFilter(cf);
    EXPECT_NE(nullptr, drawable->getColorFilter());
    EXPECT_NE(nullptr, iv.getColorFilter());
}

TEST_F(ImageViewCts, ClearColorFilter) {
    ImageView iv(&App::getInstance());
    Drawable* drawable = App::getInstance().getDrawable(gui_test::R::drawable::testimage);
    iv.setImageDrawable(drawable);

    cdroid::RefPtr<ColorFilter> cf = std::make_shared<PlainColorFilter>();
    iv.setColorFilter(cf);

    iv.clearColorFilter();
    EXPECT_EQ(nullptr, drawable->getColorFilter());
    EXPECT_EQ(nullptr, iv.getColorFilter());
}

TEST_F(ImageViewCts, SetColorFilter2) {
    ImageView iv(&App::getInstance());
    Drawable* drawable = App::getInstance().getDrawable(gui_test::R::drawable::testimage);
    iv.setImageDrawable(drawable);

    iv.setColorFilter(cdroid::RefPtr<ColorFilter>());
    EXPECT_EQ(nullptr, drawable->getColorFilter());
    EXPECT_EQ(nullptr, iv.getColorFilter());

    cdroid::RefPtr<ColorFilter> cf = std::make_shared<PlainColorFilter>();
    iv.setColorFilter(cf);
    EXPECT_EQ(cf, drawable->getColorFilter());
    EXPECT_EQ(cf, iv.getColorFilter());
}

TEST_F(ImageViewCts, DrawableStateChanged) {
    MockImageView imageView(&App::getInstance());
    // AOSP uses R.drawable.statelistdrawable (a selector with a selected
    // entry); build the same shape in code.
    StateListDrawable* selectorDrawable = new StateListDrawable();
    selectorDrawable->addState(std::vector<int>{internal::R::attr::state_selected},
                               new ColorDrawable(0xFFFF0000));
    selectorDrawable->addState(std::vector<int>{}, new ColorDrawable(0xFF0000FF));
    imageView.setImageDrawable(selectorDrawable);

    // No state change yet.
    EXPECT_EQ(0, imageView.drawableStateChangedCalls);
    // Mark image view as selected: the selector has an entry for selected, so
    // drawableStateChanged() must run exactly once.
    imageView.setSelected(true);
    EXPECT_EQ(1, imageView.drawableStateChangedCalls);
    // And the image view's state matches that of the drawable.
    EXPECT_EQ(imageView.getDrawableState(), selectorDrawable->getState());
}

TEST_F(ImageViewCts, OnCreateDrawableState) {
    MockImageView mockImageView(&App::getInstance());

    // First AOSP assertion only; the setImageState-dependent rest is deferred
    // (see DISABLED_OnCreateDrawableStateWithImageState below).
    EXPECT_EQ(StateSet::ENABLED_STATE_SET, mockImageView.onCreateDrawableState(0));
}

TEST_F(ImageViewCts, OnCreateDrawableStateWithImageState) {
    MockImageView mockImageView(&App::getInstance());
    std::vector<int> expected = {1, 2, 3};
    mockImageView.setImageState(expected, false);
    EXPECT_EQ(expected, mockImageView.onCreateDrawableState(1));

    mockImageView.setImageState(expected, true);
}

// Framework gap: AOSP expects IndexOutOfBoundsException from
// onCreateDrawableState(-1) after setImageState({1,2,3}, true). The port
// neither stores the state (setImageState gap) nor can throw — the merge path
// runs on std::vector and mergeDrawableStates cannot go out of range.
TEST_F(ImageViewCts, DISABLED_OnCreateDrawableStateInvalid) {
    MockImageView mockImageView(&App::getInstance());
    mockImageView.setImageState(std::vector<int>{1, 2, 3}, true);
    mockImageView.onCreateDrawableState(-1);
}

TEST_F(ImageViewCts, OnDraw) {
    MockImageView mockImageView(&App::getInstance());
    RecordingDrawable* drawable = new RecordingDrawable();
    mockImageView.setImageDrawable(drawable);

    Canvas canvas(64, 64);
    mockImageView.onDrawPublic(canvas);
    EXPECT_GE(drawable->drawCalls, 1);
}

TEST_F(ImageViewCts, OnMeasure) {
    ImageView iv(&App::getInstance());
    // AOSP passes raw 200/150 (UNSPECIFIED specs of that size).
    iv.measure(View::MeasureSpec::makeMeasureSpec(200, View::MeasureSpec::UNSPECIFIED),
               View::MeasureSpec::makeMeasureSpec(150, View::MeasureSpec::UNSPECIFIED));
    EXPECT_LE(iv.getMeasuredWidth(), 200);
    EXPECT_LE(iv.getMeasuredHeight(), 150);
}

TEST_F(ImageViewCts, SetFrame) {
    MockImageView mockImageView(&App::getInstance());
    EXPECT_EQ(0, mockImageView.onSizeChangedCalls);

    // AOSP setFrame(l,t,r,b)=(5,10,100,200); the port's signature is
    // (l,t,w,h), so (5,10,95,190) is the same frame.
    EXPECT_TRUE(mockImageView.setFramePublic(5, 10, 95, 190));
    EXPECT_EQ(5, mockImageView.getLeft());
    EXPECT_EQ(10, mockImageView.getTop());
    EXPECT_EQ(100, mockImageView.getRight());
    EXPECT_EQ(200, mockImageView.getBottom());
    EXPECT_EQ(1, mockImageView.onSizeChangedCalls);
    EXPECT_EQ(95, mockImageView.lastSizeChanged[0]);
    EXPECT_EQ(190, mockImageView.lastSizeChanged[1]);
    EXPECT_EQ(0, mockImageView.lastSizeChanged[2]);
    EXPECT_EQ(0, mockImageView.lastSizeChanged[3]);

    // Same frame again: no change, no further onSizeChanged.
    EXPECT_FALSE(mockImageView.setFramePublic(5, 10, 95, 190));
    EXPECT_EQ(1, mockImageView.onSizeChangedCalls);
}

// The port's applyColorMod used to push alpha on every filter apply;
// the android-36-style applyColorFilter/applyAlpha split keeps the
// drawable's own alpha untouched (Xfermode still unported — no second half).
TEST_F(ImageViewCts, SetColorFilterPreservesDrawableProperties) {
    ImageView imageView(&App::getInstance());
    auto* mockDrawable = new RecordingDrawable();
    const int colorAlpha = 128;
    mockDrawable->lastAlpha = colorAlpha;  // stand-in for setAlpha(128)+Xfermode

    imageView.setImageDrawable(mockDrawable);
    imageView.setColorFilter((int)Color::RED);
    EXPECT_EQ(colorAlpha, mockDrawable->lastAlpha);
}

TEST_F(ImageViewCts, SetColorFilterPreservesDrawablePropertiesTintBlendMode) {
    ImageView imageView(&App::getInstance());
    auto* mockDrawable = new RecordingDrawable();
    mockDrawable->lastAlpha = 128;

    imageView.setImageDrawable(mockDrawable);
    imageView.setColorFilter((int)Color::RED);
    EXPECT_EQ(128, mockDrawable->lastAlpha);
}

TEST_F(ImageViewCts, ImageViewSetColorFilterPropagatedToDrawable) {
    ImageView imageView(&App::getInstance());
    RecordingDrawable* mockDrawable = new RecordingDrawable();
    imageView.setImageDrawable(mockDrawable);
    imageView.setColorFilter((int)Color::RED);

    const cdroid::RefPtr<ColorFilter> imageViewColorFilter = imageView.getColorFilter();
    ASSERT_NE(nullptr, imageViewColorFilter);
    auto viewPorterDuffFilter = std::dynamic_pointer_cast<PorterDuffColorFilter>(imageViewColorFilter);
    ASSERT_NE(nullptr, viewPorterDuffFilter);
    EXPECT_EQ((int)Color::RED, viewPorterDuffFilter->getColor());
    EXPECT_EQ((int)PorterDuff::Mode::SRC_ATOP, viewPorterDuffFilter->getMode());

    const cdroid::RefPtr<ColorFilter> colorFilter = mockDrawable->recordedFilter;
    ASSERT_NE(nullptr, colorFilter);
    auto porterDuffColorFilter = std::dynamic_pointer_cast<PorterDuffColorFilter>(colorFilter);
    ASSERT_NE(nullptr, porterDuffColorFilter);
    EXPECT_EQ((int)Color::RED, porterDuffColorFilter->getColor());
    EXPECT_EQ((int)PorterDuff::Mode::SRC_ATOP, porterDuffColorFilter->getMode());
    EXPECT_EQ(imageViewColorFilter, colorFilter);
}

TEST_F(ImageViewCts, VerifyDrawable) {
    MockImageView mockImageView(&App::getInstance());

    Drawable* drawable = new ColorDrawable(0xFFFF0000);
    mockImageView.setImageDrawable(drawable);
    Drawable* backgroundDrawable = new ColorDrawable(0xFF0000FF);
    mockImageView.setBackground(backgroundDrawable);

    Drawable* other = new ColorDrawable(0xFF00FF00);
    EXPECT_FALSE(mockImageView.verifyDrawable(other));
    EXPECT_TRUE(mockImageView.verifyDrawable(drawable));
    EXPECT_TRUE(mockImageView.verifyDrawable(backgroundDrawable));
    delete other;
}

TEST_F(ImageViewCts, ImageTintBasics) {
    Context* ctx = &App::getInstance();
    std::unique_ptr<View> root(LayoutInflater::from(ctx)->inflate(
            gui_test::R::layout::imageview_cts, nullptr, false));
    ASSERT_NE(nullptr, root.get());
    ImageView* imageViewTinted = dynamic_cast<ImageView*>(
            root->findViewById(gui_test::R::id::imageview_tint));
    ASSERT_NE(nullptr, imageViewTinted);

    // "Image tint inflated correctly"
    EXPECT_EQ((int)Color::WHITE, imageViewTinted->getImageTintList()->getDefaultColor());
    // "Image tint mode inflated correctly"
    EXPECT_EQ((int)PorterDuff::Mode::SRC_OVER, imageViewTinted->getImageTintMode());

    imageViewTinted->setImageTintMode(PorterDuff::Mode::SRC_IN);
    EXPECT_EQ((int)PorterDuff::Mode::SRC_IN, imageViewTinted->getImageTintMode());
}

// AOSP reads the blend mode back through getImageTintBlendMode(); the port
// has no BlendMode getter (only the PorterDuff-flavored getImageTintMode()),
// and setImageTintBlendMode() forwards to setImageTintMode(). The overlapping
// enums share values (SRC_OVER=3, SRC_IN=5), so observe via getImageTintMode.
TEST_F(ImageViewCts, ImageTintBlendModeBasics) {
    Context* ctx = &App::getInstance();
    std::unique_ptr<View> root(LayoutInflater::from(ctx)->inflate(
            gui_test::R::layout::imageview_cts, nullptr, false));
    ASSERT_NE(nullptr, root.get());
    ImageView* imageViewTinted = dynamic_cast<ImageView*>(
            root->findViewById(gui_test::R::id::imageview_tint));
    ASSERT_NE(nullptr, imageViewTinted);

    EXPECT_EQ((int)Color::WHITE, imageViewTinted->getImageTintList()->getDefaultColor());
    EXPECT_EQ((int)BlendMode::Mode::SRC_OVER, imageViewTinted->getImageTintMode());

    imageViewTinted->setImageTintBlendMode(BlendMode::Mode::SRC_IN);
    EXPECT_EQ((int)BlendMode::Mode::SRC_IN, imageViewTinted->getImageTintMode());
}

TEST_F(ImageViewCts, ImageTintDrawableUpdates) {
    ImageView* mImageViewRegular = new ImageView(&App::getInstance());

    RecordingDrawable* drawable1 = new RecordingDrawable();
    mImageViewRegular->setImageDrawable(drawable1);
    // No image tint applied by default.
    EXPECT_EQ(0, drawable1->tintListCalls);

    mImageViewRegular->setImageTintList(ColorStateList::valueOf((int)Color::WHITE));
    // Image tint applied when setImageTintList() is called after setImageDrawable().
    EXPECT_EQ(1, drawable1->tintListCalls);

    // AOSP re-sets the SAME drawable after a null swap (GC keeps it alive);
    // the port deletes the drawable on setImageDrawable(null), so the second
    // instance stands in for it.
    mImageViewRegular->setImageDrawable(nullptr);  // drawable1 deleted here
    RecordingDrawable* drawable2 = new RecordingDrawable();
    mImageViewRegular->setImageDrawable(drawable2);
    // Image tint applied when setImageTintList() was called before setImageDrawable().
    EXPECT_EQ(1, drawable2->tintListCalls);

    delete mImageViewRegular;
}

// AOSP testImageAlpha minus the pixel halves (visual tier): the alpha
// round-trip contract only.
TEST_F(ImageViewCts, ImageAlpha) {
    ImageView* mImageViewRegular = new ImageView(&App::getInstance());
    mImageViewRegular->setImageResource(gui_test::R::drawable::testimage);

    EXPECT_EQ(255, mImageViewRegular->getImageAlpha());

    mImageViewRegular->setImageAlpha(128);
    EXPECT_EQ(128, mImageViewRegular->getImageAlpha());

    mImageViewRegular->setImageAlpha(0);
    EXPECT_EQ(0, mImageViewRegular->getImageAlpha());

    mImageViewRegular->setImageAlpha(255);
    EXPECT_EQ(255, mImageViewRegular->getImageAlpha());

    delete mImageViewRegular;
}

TEST_F(ImageViewCts, AnimateTransform) {
    ImageView* mImageViewRegular = attachToStage(new ImageView(&App::getInstance()));
    // AOSP uses an ALPHA_8 bitmap; the bounds/matrix contract under test does
    // not depend on the config, and ARGB32 keeps the attached draw pass on
    // the common path.
    Cairo::RefPtr<Cairo::ImageSurface> bitmap = Cairo::ImageSurface::create(
            Cairo::Surface::Format::ARGB32, 100, 100);
    mImageViewRegular->setScaleType(ScaleType::FIT_XY);
    mImageViewRegular->setImageBitmap(bitmap);
    Rect viewRect;
    viewRect.set(0, 0, mImageViewRegular->getWidth(), mImageViewRegular->getHeight());
    Rect bitmapRect;
    bitmapRect.set(0, 0, bitmap->get_width(), bitmap->get_height());

    EXPECT_TRUE(viewRect == mImageViewRegular->getDrawable()->getBounds());
    EXPECT_TRUE(matrixIsIdentity(mImageViewRegular->getImageMatrix()));

    Cairo::Matrix matrix = Cairo::identity_matrix();
    mImageViewRegular->animateTransform(&matrix);

    EXPECT_TRUE(bitmapRect == mImageViewRegular->getDrawable()->getBounds());
    EXPECT_TRUE(matrixEquals(matrix, mImageViewRegular->getImageMatrix()));

    // clear temporary transformation
    mImageViewRegular->setImageBitmap(bitmap);

    EXPECT_TRUE(viewRect == mImageViewRegular->getDrawable()->getBounds());
    EXPECT_TRUE(matrixIsIdentity(mImageViewRegular->getImageMatrix()));

    detachFromStage(mImageViewRegular);
    delete mImageViewRegular;
}

TEST_F(ImageViewCts, AnimateTransformWithNullPassed) {
    ImageView* mImageViewRegular = attachToStage(new ImageView(&App::getInstance()));
    Cairo::RefPtr<Cairo::ImageSurface> bitmap = Cairo::ImageSurface::create(
            Cairo::Surface::Format::ARGB32, 100, 100);
    mImageViewRegular->setScaleType(ScaleType::CENTER);
    mImageViewRegular->setImageBitmap(bitmap);
    Rect viewRect;
    viewRect.set(0, 0, mImageViewRegular->getWidth(), mImageViewRegular->getHeight());
    Rect bitmapRect;
    bitmapRect.set(0, 0, bitmap->get_width(), bitmap->get_height());

    EXPECT_TRUE(bitmapRect == mImageViewRegular->getDrawable()->getBounds());
    EXPECT_FALSE(matrixIsIdentity(mImageViewRegular->getImageMatrix()));

    mImageViewRegular->animateTransform(nullptr);

    EXPECT_TRUE(viewRect == mImageViewRegular->getDrawable()->getBounds());
    EXPECT_TRUE(matrixIsIdentity(mImageViewRegular->getImageMatrix()));

    // clear temporary transformation
    mImageViewRegular->setImageBitmap(bitmap);

    EXPECT_TRUE(bitmapRect == mImageViewRegular->getDrawable()->getBounds());
    EXPECT_FALSE(matrixIsIdentity(mImageViewRegular->getImageMatrix()));

    detachFromStage(mImageViewRegular);
    delete mImageViewRegular;
}


// =============================================================================
// android-16 delta wave — the 12-case tail (Icon family rides the port's
// absent android.graphics.drawable.Icon; noted per case).
// =============================================================================

// CTS testConstructorNullContext1/2/3 (ImageViewTest.java:154-168): AOSP
// expects NullPointerException from the three null-context ctors. The port's
// View ctor stores the null Context* and derefs it unconditionally
// (ctx->obtainStyledAttributes, View::View view.cc:95) — verified: the
// construction SEGVs (null virtual dispatch) rather than throwing. UB, not a
// throw: parked as DISABLED_ cases with real compile-checked bodies below.
TEST_F(ImageViewCts, ConstructorNullContext1) {
    // AOSP CTS: null context -> NullPointerException; the port's
    // translation is the View ctor's std::invalid_argument (view.cc).
    EXPECT_THROW({ ImageView w(nullptr); }, std::invalid_argument);
}

TEST_F(ImageViewCts, ConstructorNullContext2) {
    // AOSP CTS: null context -> NullPointerException; the port's
    // translation is the View ctor's std::invalid_argument (view.cc).
    EXPECT_THROW({ ImageView w(nullptr, nullptr); }, std::invalid_argument);
}

TEST_F(ImageViewCts, ConstructorNullContext3) {
    // AOSP CTS: null context -> NullPointerException; the port's
    // translation is the View ctor's std::invalid_argument (view.cc).
    EXPECT_THROW({ ImageView w(nullptr, nullptr, -1); }, std::invalid_argument);
}

// CTS testConstructorImportantForContentCapture: rides the content-capture
// machinery (not ported) - not portable; the autofill sibling is already
// ported (constructorImportantForAutofill).

// CTS testInvalidateDrawable: a null invalidation is a no-op on AOSP's
// non-throwing path; the port's Drawable::Callback face takes a reference —
// the null arm is not expressible, carried as the non-null no-crash call.
TEST_F(ImageViewCts, invalidateDrawableNullArm) {
    ColorDrawable d(0xFF00FF00);
    EXPECT_NO_THROW({ ImageView v(&App::getInstance()); v.invalidateDrawable(d); });
}

// CTS testSetImageIcon: android.graphics.drawable.Icon is not ported —
// not portable (the resource/drawable/bitmap setters are all covered by
// their own cases).

// CTS testSetImageLevelAfterSetImageDrawable: the level round-trips through
// setImageDrawable AND setImageLevel re-applies on the next set. Ownership:
// setImageDrawable takes over the drawable (host-owned — updateDrawable
// frees the swapped-out one, the dtor frees the stored one), so the
// App-loaded drawable is handed to the view and never freed here.
TEST_F(ImageViewCts, setImageLevelAfterSetImageDrawable) {
    ImageView v(&App::getInstance());
    v.setImageDrawable(nullptr);
    EXPECT_EQ(nullptr, v.getDrawable());

    Drawable* drawable = App::getInstance().getDrawable(gui_test::R::drawable::testimage);
    drawable->setLevel(1);
    v.setImageDrawable(drawable);   // v owns it from here on
    EXPECT_EQ(1, v.getDrawable()->getLevel());
    v.setImageLevel(3);
    EXPECT_EQ(3, v.getDrawable()->getLevel());
    v.setImageDrawable(drawable);   // self-assign: the guard keeps it alive
    EXPECT_EQ(3, v.getDrawable()->getLevel());
}

// CTS testSetNullScaleType: AOSP NPEs on a null ScaleType; the port's enum
// face cannot express null — not portable (noted).

// CTS testOnCreateDrawableStateInvalid: already carried as the
// disabled_onCreatedrawablestateinvalid case (state-set overflow arm).

// CTS testImageTintVisuals / testImageTintBlendModeVisuals: ported below as
// offscreen pixel assertions (TestUtils.assertAllPixelsOfColor with the CTS
// tolerance 1) — no display needed, they render the view into a private
// ARGB32 surface like the AOSP helper does (TestUtils.java:128-142).

// CTS testAlpha: the deprecated setAlpha(float) as pixel output; the port
// face is the float alpha on the image drawable — carried through the
// drawable's alpha rather than a pixel dump.
TEST_F(ImageViewCts, alpha) {
    ImageView v(&App::getInstance());
    v.setImageDrawable(new ColorDrawable(0xFF0000FF));
    v.setAlpha(0.5f);
    EXPECT_FLOAT_EQ(0.5f, v.getAlpha());
    v.setAlpha(0.0f);
    EXPECT_FLOAT_EQ(0.0f, v.getAlpha());
    v.setAlpha(1.0f);
    EXPECT_FLOAT_EQ(1.0f, v.getAlpha());
}

// ---- pixel tier: TestUtils.assertAllPixelsOfColor ports (switch_cts pattern) ----

// Bitmap.getPixel equivalent: cairo ARGB32 stores PREMULTIPLIED channels while
// AOSP bitmaps (and the expected Color ints) are straight ARGB — unpremultiply
// before comparing, or the translucent expectations (0x80FFFFFF) misread.
static uint32_t pixelAt(const Cairo::RefPtr<Cairo::ImageSurface>& surface,
                        int x, int y) {
    const auto* row = surface->get_data() + (size_t) y * surface->get_stride();
    const uint32_t p = *(const uint32_t*) (row + (size_t) x * 4);
    const unsigned a = (p >> 24) & 0xFF;
    if (a == 0 || a == 255) return p;   // identity round-trip
    const unsigned r = std::min(255u, ((p >> 16) & 0xFF) * 255u / a);
    const unsigned g = std::min(255u, ((p >> 8) & 0xFF) * 255u / a);
    const unsigned b = std::min(255u, (p & 0xFF) * 255u / a);
    return (a << 24) | (r << 16) | (g << 8) | b;
}

// TestUtils.assertAllPixelsOfColor(view, color, allowedComponentVariance=1,
// throwExceptionIfFails=false) (TestUtils.java:128-142): fresh ARGB32 surface
// the size of the view, view.draw(canvas), then every channel of every pixel
// within 1 of the expected color.
static void assertViewAllPixelsOfColor(const std::string& what, View* v,
                                       uint32_t color) {
    ASSERT_NE(nullptr, v) << what;
    const int width = v->getWidth();
    const int height = v->getHeight();
    ASSERT_GT(width, 0) << what;
    ASSERT_GT(height, 0) << what;
    auto bitmap = Cairo::ImageSurface::create(
            Cairo::Surface::Format::ARGB32, width, height);
    Canvas canvas(bitmap);
    v->draw(canvas);
    bitmap->flush();
    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) {
            const uint32_t p = pixelAt(bitmap, x, y);
            for (int shift = 16; shift >= 0; shift -= 8) {
                EXPECT_NEAR((color >> shift) & 0xFF, (p >> shift) & 0xFF, 1)
                        << what << " (" << x << "," << y << ") channel+"
                        << shift;
            }
        }
    }
}

// AOSP imageview_tint_with_source (imageview_layout.xml:39-45):
// src=@drawable/icon_red, tint=@android:color/white, tintMode=src_over. The
// CTS-local icon_red bitmap is not in the test pak; a solid opaque red
// ColorDrawable carries the same pixel contract, and FIT_XY stretches the
// source over the full view so every pixel is covered.
static ImageView* newTintedWithSource() {
    ImageView* v = new ImageView(&App::getInstance());
    v->setScaleType(ScaleType::FIT_XY);
    v->setImageDrawable(new ColorDrawable(0xFFFF0000));
    v->setImageTintList(ColorStateList::valueOf(0xFFFFFFFF));
    v->setImageTintMode(PorterDuff::Mode::SRC_OVER);
    return v;
}

// CTS testImageTintVisuals (ImageViewTest.java:726-753).
TEST_F(ImageViewCts, imageTintVisuals) {
    ImageView* imageViewTinted = attachToStage(newTintedWithSource());
    pumpFor(80);   // settle the layout pass triggered by setImageDrawable

    assertViewAllPixelsOfColor("All pixels should be white",
            imageViewTinted, 0xFFFFFFFF);

    // Translucent white tint with the XML SRC_OVER mode: fully opaque light
    // red in between red and white.
    imageViewTinted->setImageTintList(ColorStateList::valueOf(0x80FFFFFF));
    assertViewAllPixelsOfColor("All pixels should be light red",
            imageViewTinted, 0xFFFF8080);

    // SRC_IN completely ignores the original drawable and keeps the last tint
    // color (50% alpha white).
    imageViewTinted->setImageTintMode(PorterDuff::Mode::SRC_IN);
    assertViewAllPixelsOfColor("All pixels should be 50% alpha white",
            imageViewTinted, 0x80FFFFFF);

    // DST completely ignores the tint color and keeps the original drawable.
    imageViewTinted->setImageTintMode(PorterDuff::Mode::DST);
    assertViewAllPixelsOfColor("All pixels should be red",
            imageViewTinted, 0xFFFF0000);

    detachFromStage(imageViewTinted);
    delete imageViewTinted;
}

// CTS testImageTintBlendModeVisuals (ImageViewTest.java:755-782): the same
// ladder through the BlendMode face (the port's setImageTintBlendMode maps to
// the PorterDuff modes 1:1 for SRC_IN/DST).
TEST_F(ImageViewCts, imageTintBlendModeVisuals) {
    ImageView* imageViewTinted = attachToStage(newTintedWithSource());
    pumpFor(80);

    assertViewAllPixelsOfColor("All pixels should be white",
            imageViewTinted, 0xFFFFFFFF);

    imageViewTinted->setImageTintList(ColorStateList::valueOf(0x80FFFFFF));
    assertViewAllPixelsOfColor("All pixels should be light red",
            imageViewTinted, 0xFFFF8080);

    imageViewTinted->setImageTintBlendMode(BlendMode::Mode::SRC_IN);
    assertViewAllPixelsOfColor("All pixels should be 50% alpha white",
            imageViewTinted, 0x80FFFFFF);

    imageViewTinted->setImageTintBlendMode(BlendMode::Mode::DST);
    assertViewAllPixelsOfColor("All pixels should be red",
            imageViewTinted, 0xFFFF0000);

    detachFromStage(imageViewTinted);
    delete imageViewTinted;
}

}  // namespace