/* CDROID-specific drawable coverage — the surfaces the AOSP CTS ports in
 * drawable/cts_*_test.cc do NOT reach:
 *   - real aapt-compiled 9-patches off the framework resources (cdNp chunk),
 *   - the CDROID Shape family (RectShape/RoundRectShape/OvalShape/ArcShape with
 *     gradient/stroke extensions — not AOSP ShapeDrawable),
 *   - PictureDrawable recording playback and AnimatedRotateDrawable.
 * The construction+draw smoke cases that CTS covers with assertions
 * (ColorDrawable/BitmapDrawable/TransitionDrawable/InsetDrawable/ClipDrawable/
 * RotateDrawable/LayerDrawable/LevelListDrawable/GradientDrawable) and the
 * text-XML inflate cases (retired path — binary AXML is the resource mode)
 * were dropped. */
#include <gtest/gtest.h>
#include <widget/internal_R.h>
#include <cdroid.h>
#include <drawable/drawables.h>
#include <drawable/roundrectdrawable.h>
#include <drawable/roundrectdrawablewithshadow.h>
#include <drawable/ninepatchdrawable.h>
#include <drawable/animatedstatelistdrawable.h>
#include <functional>
#include <core/systemclock.h>
#include <core/graphdevice.h>
#include <view/view.h>
#include <view/viewgroup.h>
#include <widget/switch.h>
#include <core/path.h>
#include <codecs/imagedecoder.h>
#include <guienvironment.h>
#if defined(_WIN32)||defined(_WIN64)
extern void sleep(uint32_t);
extern void usleep(uint32_t);
#endif
#define SLEEP(x) usleep((x)*1000)
using namespace Cairo;
using namespace cdroid;

/* Blits the offscreen drawing surface into the shared content area through the
   unified View pipeline (the shared App's GraphDevice composes/flips) — replaces
   the old GFXInit()/GFXCreateSurface()/GFXBlit()/GFXFlip() direct-surface path.
   The view fills the content pane (fill-width keeps at least one axis filled);
   the 800x600 source scales to the view, so the canvas reads full-pane instead
   of squatting top-left wrap-sized. */
class SurfaceBlitView:public View{
public:
    cdroid::RefPtr<ImageSurface>mSrc;
    SurfaceBlitView(int w,int h):View(&App::getInstance()){}
    void onDraw(Canvas&c){
        View::onDraw(c);
        if(mSrc){
            const double sx = (double)getWidth()  / mSrc->get_width();
            const double sy = (double)getHeight() / mSrc->get_height();
            c.save();
            c.scale(sx, sy);
            c.set_source(mSrc,0,0);
            c.paint();
            c.restore();
        }
    }
};

class DRAWABLE_CDT:public testing::Test{
public:
    static Canvas*ctx;
    static App*rm;
    static int mScreenWidth,mScreenHeight;
    static cdroid::RefPtr<ImageSurface>sImage;
    SurfaceBlitView*mView=nullptr;
public:
    static void SetUpTestCase(){
        mScreenWidth=800; mScreenHeight=600;
        /* Offscreen Cairo target only — no GFXInit()/GFXCreateSurface(). Display
           happens via SurfaceBlitView in the shared content area. */
        auto surface=Cairo::ImageSurface::create(Cairo::Surface::Format::ARGB32,mScreenWidth,mScreenHeight);
        /* Reuse the global App (built by GUIEnvironment) as the resource Context —
           App is-a App, so getDrawable()/XmlPullParser resolve against the same
           .pak the rest of the harness uses. No private App, nothing to free. */
        rm=&App::getInstance();
        ctx=new Canvas(surface);
        sImage=ImageSurface::create(Surface::Format::ARGB32,400,400);
        cdroid::RefPtr<Gradient>pat=LinearGradient::create(0,0,400,400);
        cdroid::RefPtr<Gradient>rd=RadialGradient::create(20,20,30,200,200,100);
        pat->add_color_stop_rgba(0,1,0,0,0);
        pat->add_color_stop_rgba(.25,0,1,0,.5);
        pat->add_color_stop_rgba(.5,1,0,1,1.);
        pat->add_color_stop_rgba(.75,1,1,1,.5);
        pat->add_color_stop_rgba(1.,1,1,1,0);
        rd->add_color_stop_rgba(0,.2,.2,.2,.1);
        rd->add_color_stop_rgba(1,1.,.2,.5,.5);
        cdroid::RefPtr<Cairo::Context>cr=Cairo::Context::create(sImage);
        cr->set_source(pat);
        cr->rectangle(0,0,400,400);
        cr->fill();
        cr->set_source(rd);
        cr->rectangle(0,0,400,400);
        cr->fill();
        cr->set_source_rgba(.3,1.,2,.8);
        cr->set_font_size(80);
        cr->move_to(80,200);
        cr->set_line_width(4);
        cr->show_text("Image");
        cr->stroke();
    }
    static void TearDownTestCase(){
        delete ctx;
        /* rm aliases the global App — never deleted here. */
    }
    virtual void SetUp(){
        /* A fresh blit view per case — content() is cleared between cases by the
           test listener (which deletes it). */
        mView=new SurfaceBlitView(mScreenWidth,mScreenHeight);
        mView->mSrc=std::dynamic_pointer_cast<ImageSurface>(ctx->get_target());
        GUIEnvironment::content()->addView(mView, new FrameLayout::LayoutParams(
                ViewGroup::LayoutParams::MATCH_PARENT,
                ViewGroup::LayoutParams::MATCH_PARENT));
        ctx->save();
        ctx->set_source_rgba(0,0,0,1);
        ctx->rectangle(0,0,mScreenWidth,mScreenHeight);
        ctx->fill();
    }
    void postCompose(){
        if(mView&&mView->mSrc) mView->mSrc->flush();
        if(mView) mView->invalidate();
        pumpFor(16);
    }
    virtual void TearDown(){
        ctx->restore();
        postCompose();
        pumpFor(400); // dwell on the final frame
    }
};

Canvas* DRAWABLE_CDT::ctx=nullptr;
App* DRAWABLE_CDT::rm =nullptr;
int DRAWABLE_CDT::mScreenWidth=0;
int DRAWABLE_CDT::mScreenHeight=0;
cdroid::RefPtr<ImageSurface>DRAWABLE_CDT::sImage;


// Real aapt-compiled 9-patch off the framework pak (cdNp chunk + outline).
TEST_F(DRAWABLE_CDT,ninepatch1){
    NinePatchDrawable *d = (NinePatchDrawable*)rm->getDrawable(cdroid::internal::R::drawable::btn_default_transparent_normal);
    Outline outline,outline2;
    d->setBounds(0,0,d->getIntrinsicWidth(),d->getIntrinsicHeight());
    d->getOutline(outline);
    for(int i=0, w=d->getIntrinsicWidth(),h=d->getIntrinsicHeight();w<800;w+=20,i+=2){
        ctx->set_source_rgb(.4,.4,.0);
        ctx->rectangle(200,200,w,h+i);
        ctx->fill();
        d->setBounds(200,200,w,h+i);
        d->getOutline(outline2);
        d->draw(*ctx);
        postCompose();
        usleep(5000);
    }
    delete d;
}

TEST_F(DRAWABLE_CDT,ninepatch2){
    NinePatchDrawable*d = (NinePatchDrawable*)rm->getDrawable(cdroid::internal::R::drawable::btn_default_transparent_normal);
    for(int i=0, w=d->getIntrinsicWidth(),h=d->getIntrinsicHeight();w<800;w+=20,i+=2){
        ctx->set_source_rgb(.4,.4,.0);
        ctx->rectangle(200,200,w,h+i);
        ctx->fill();
        d->setBounds(200,200,w,h+i);
        d->draw(*ctx);
        postCompose();
        usleep(5000);
    }
    delete d;
}

// hdpi-only 9-patch on the (160dpi) test display: the decode-time density
// resample (AOSP BitmapFactory.decodeResourceStream semantics) must bring the
// intrinsic size into display pixels — 78x42 hdpi content scales 240→160 to
// 52x28 — instead of the legacy raw-pixel rendering.
TEST_F(DRAWABLE_CDT,ninepatch3_density_scale){
    NinePatchDrawable*d = (NinePatchDrawable*)rm->getDrawable(cdroid::internal::R::drawable::switch_thumb_holo_dark);
    ASSERT_NE(nullptr,d);
    const DisplayMetrics& dm = rm->getResources().getDisplayMetrics();
    if (dm.densityDpi == 160) {
        EXPECT_EQ(52, d->getIntrinsicWidth());
        EXPECT_EQ(28, d->getIntrinsicHeight());
    }
    delete d;
}

// ASLD steady state (never toggled): getCurrent() must be the selected ITEM
// drawable, not a transition container — AOSP shows the transition only while
// a state change animates. Exposed by the Material switch thumb
// (switch_thumb_material_anim): off item = <nine-patch>, transitions = <animation-list>.
TEST_F(DRAWABLE_CDT, asld_steady_state_current_item){
    Drawable* d = rm->getDrawable(cdroid::internal::R::drawable::switch_thumb_material_anim);
    ASSERT_NE(nullptr, d);
    auto* asld = dynamic_cast<AnimatedStateListDrawable*>(d);
    ASSERT_NE(nullptr, asld);
    asld->setState(std::vector<int>{});  // default (unchecked) keyframe
    Drawable* current = asld->getCurrent();
    ASSERT_NE(nullptr, current);
    EXPECT_TRUE(dynamic_cast<NinePatchDrawable*>(current) != nullptr)
            << "steady-state current is " << typeid(*current).name();
    delete d;
}

// Same drawable through the REAL Switch construction path (as the original
// probe saw it): the thumb's steady-state current must still be the item
// nine-patch, not the transition's AnimationDrawable.
TEST_F(DRAWABLE_CDT, asld_steady_state_via_switch){
    Switch* sw = new Switch(rm);
    sw->setText("probe");
    sw->setChecked(false);
    const int wspec = MeasureSpec::makeMeasureSpec(600, MeasureSpec::EXACTLY);
    const int hspec = MeasureSpec::makeMeasureSpec(200, MeasureSpec::AT_MOST);
    sw->measure(wspec, hspec);
    sw->layout(0, 0, sw->getMeasuredWidth(), sw->getMeasuredHeight());
    Drawable* current = sw->getThumbDrawable()->getCurrent();
    ASSERT_NE(nullptr, current);
    EXPECT_TRUE(dynamic_cast<NinePatchDrawable*>(current) != nullptr)
            << "switch thumb steady-state current is " << typeid(*current).name();
    delete sw;
}

// PictureDrawable: RecordingSurface capture -> replay through a drawable.
TEST_F(DRAWABLE_CDT,picture){
    cdroid::RefPtr<RecordingSurface>picture= RecordingSurface::create();
    cdroid::RefPtr<Cairo::Context>ctxpic=Cairo::Context::create(picture);
    ctxpic->set_source_rgba(1,1,1,1);
    ctxpic->rectangle(0,0,400,50);
    ctxpic->fill();
    ctxpic->set_source_rgba(1,0,0,1);
    ctxpic->move_to(50,20);
    ctxpic->set_font_size(32);
    ctxpic->show_text("PictureDrawable");
    ctxpic->fill();
    ctxpic->set_source_rgba(0,1,0,.5);
    ctxpic->arc(200,25,50,0,M_PI*2.f);
    ctxpic->fill();

    PictureDrawable*pd=new PictureDrawable(picture);
    pd->setBounds(100,100,400,50);

    pd->draw(*ctx);
    delete pd;
}

// ---- CDROID Shape family (not AOSP ShapeDrawable) ----

TEST_F(DRAWABLE_CDT,rectshape){
    RectShape*rs=new RectShape();
    rs->resize(600,500);
    rs->setSolidColor(0xFFFF0000);
    ctx->set_color(0xFFFF0000);
    for(int alpha=255;alpha>0;alpha-=5){
        ctx->set_source_rgb(0,0,0);
        ctx->rectangle(0,0,800,600);
        ctx->fill();
        rs->draw(*ctx);
        ctx->fill();
        postCompose();
        usleep(5000);
    }
}

TEST_F(DRAWABLE_CDT,roundrect){
    cdroid::Rect rect={2,2,2,2};
    /* AOSP contract (RoundRectShape.java:44): a non-null outer-radii array
       carries 8 floats = 4 corners x/y (tl tr br bl); the old 4-value fixture
       predates the port's android-36 range check and now throws. */
    std::vector<float>out={40,30,50,30,40,30,50,30};
    std::vector<float>in={};//{30,20,30,20};
    RoundRectShape*rs=new RoundRectShape(out,rect,in);
    rs->setStrokeColor(0xFFFF0000);
    rs->setGradientColors(std::vector<uint32_t>{0xFFFF0000,0xFF00FF00});//,0xFF0000FF});
    rs->setGradientType(Shape::Gradient::SWEEP);
    rs->setGradientAngle(270);
    rs->setStrokeSize(5);
    rs->setGradientCenterX(.5f);
    rs->setGradientCenterY(.5f);
    rs->setGradientRadius(250);
    rs->resize(500,500);
    ctx->set_color(0xFF00FF00);
    rs->draw(*ctx,50,50);
    postCompose();
    sleep(10);
}

TEST_F(DRAWABLE_CDT,roundrectshape){
    cdroid::Rect rect={2,2,2,2};
    std::vector<float>out={40,30,50,30,40,30,50,30};   // 8 floats, see roundrect
    std::vector<float>in={};//{30,20,30,20};
    RoundRectShape*rs=new RoundRectShape(out,rect,in);
    rs->setStrokeColor(0xFFFF0000);
    rs->setGradientColors(std::vector<uint32_t>{0xFFFF0000,0xFF00FF00});//,0xFF0000FF});
    rs->setGradientType(Shape::Gradient::RADIAL);
    rs->setGradientAngle(0);
    rs->setStrokeSize(5);
    rs->setGradientCenterX(.5f);
    rs->setGradientCenterY(.5f);
    rs->setGradientRadius(250);
    rs->resize(500,500);
    ctx->set_color(0xFF00FF00);
    ctx->translate(50,50);

    for(int i=0;i<8;i++){
       ctx->rectangle(0,0,500,500);
       ctx->set_source_rgb(0,0,0);
       ctx->fill();
       rs->setGradientAngle(45*i);
       rs->draw(*ctx,50,50);
       ctx->save();
       ctx->translate(250,250);
       ctx->set_line_width(5);
       ctx->rotate_degrees(45*i);
       ctx->move_to(0,0);
       ctx->line_to(200,0);
       ctx->set_source_rgb(1,1,1);
       ctx->stroke();
       ctx->restore();
       postCompose();
       usleep(20000);
    }
}

TEST_F(DRAWABLE_CDT,ringshape){
    OvalShape*rs=new OvalShape();
    rs->setStrokeColor(0xFFFF0000);
    rs->setSolidColor(0xFF00FF00);
    rs->setStrokeSize(5);
    rs->setThickness(80);
    rs->setGradientType(Shape::Gradient::LINEAR);
    rs->setGradientColors(std::vector<uint32_t>{0xFFFF0000,0xFF00FF00,0xFF0000FF});
    rs->setGradientRadius(100);
    rs->setGradientCenterX(.5f);
    rs->setGradientCenterY(.5f);
    rs->resize(500,500);
    ctx->set_color(0xFF00FF00);
    ctx->translate(50,50);
    for(int i=0;i<8;i++){
        ctx->rectangle(0,0,500,500);
        ctx->set_source_rgb(0,0,0);
        ctx->fill();
        rs->setGradientAngle(45*i);
        rs->draw(*ctx,50,50);
        ctx->save();
        ctx->translate(250,250);
        ctx->set_line_width(5);
        ctx->rotate_degrees(45*i);
        ctx->move_to(0,0);
        ctx->line_to(200,0);
        ctx->set_source_rgb(1,1,1);
        ctx->stroke();
        ctx->restore();
        postCompose();
        usleep(20000);
    }
}

TEST_F(DRAWABLE_CDT,ovalshape){
    OvalShape*ov=new OvalShape();
    ov->resize(600,500);
    ctx->set_color(0xFFFF0000);
    ov->draw(*ctx);
    ctx->fill();
}

TEST_F(DRAWABLE_CDT,arcshape){
    ArcShape*arc=new ArcShape(M_PI,1.4*M_PI);
    arc->resize(600,500);
    ctx->set_color(0xFFFF0000);
    arc->draw(*ctx);
    ctx->fill();
}

// AnimatedRotateDrawable has no local cts_* port.
TEST_F(DRAWABLE_CDT,animaterotate){
    AnimatedRotateDrawable*ad=new AnimatedRotateDrawable();
    ad->setDrawable(new BitmapDrawable(sImage));
    ad->setFramesDuration(10000);
    ad->setFramesCount(100);
    ad->setBounds(100,100,500,500);
    ad->start();
    ad->setPivotX(0.5);
    ad->setPivotY(0.5);
    ad->setPivotXRelative(true);
    ad->setPivotYRelative(true);
    for(int i=0;i<100;i++){
        ctx->set_source_rgb(0,0,0);
        ctx->rectangle(0,0,800,600);
        ctx->fill();
        ad->draw(*ctx);
        ad->nextFrame();
        postCompose();
        usleep(10000);
    }
}

// ---- Text-XML inflate path (in-memory stream -> DrawableInflater) ----







///////////////////////////////////////////////////////////////////////////////////////
/* Drawable::drawTintedUniformRect: the uniform-solid tint fast path — the port of
 * AOSP's paint-riding filter for ColorDrawable/GradientDrawable/RoundRectDrawable
 * (the begin/endTintGroup group is CDROID's emulation for when cairo has no paint
 * filter). The reference below draws the group emulation by hand — the exact
 * definition of the pre-bypass behavior — and the production draw() must match
 * it byte for byte across every filter mode and alpha combination, including
 * where the bypass declines (rounded corners, scaled canvas: production then
 * runs the very group emulated here, so a wrong gate shows up as a diff too). */

namespace {
// beginTintGroup/endTintGroup verbatim, with the caller's content drawn into the
// group. filter must carry the same values the tint path built.
void drawTintGroupReference(Canvas& canvas, const Rect& bounds,
        const std::function<void(Canvas&)>& drawContent, ColorFilter* filter) {
    canvas.save();
    canvas.rectangle(bounds.left, bounds.top, bounds.width, bounds.height);
    canvas.clip();
    canvas.push_group();
    drawContent(canvas);
    filter->apply(canvas, bounds);
    canvas.pop_group_to_source();
    canvas.set_operator(Cairo::Context::Operator::OVER);
    canvas.paint();
    canvas.restore();
}

// The solid pattern set_color(uint32_t) programs internally (r/255.f, g/255.f,
// b/255.f, a/255.f) — byte-identical content on both sides of every A/B.
Cairo::RefPtr<Cairo::SolidPattern> solidOf(uint32_t argb) {
    return Cairo::SolidPattern::create_rgba(((argb >> 16) & 0xFF) / 255.f,
            ((argb >> 8) & 0xFF) / 255.f, (argb & 0xFF) / 255.f, ((argb >> 24) & 0xFF) / 255.f);
}

void fillRect(Canvas& c, const Cairo::RefPtr<Cairo::Pattern>& src, const Rect& r) {
    c.set_source(src);
    c.rectangle(r.left, r.top, r.width, r.height);
    c.fill();
}

int bytesDiffer(const Cairo::RefPtr<Cairo::ImageSurface>& a,
                const Cairo::RefPtr<Cairo::ImageSurface>& b) {
    a->flush(); b->flush();
    if (a->get_width() != b->get_width() || a->get_height() != b->get_height()) return INT_MAX;
    int diff = 0;
    for (int y = 0; y < a->get_height(); y++) {
        const uint32_t* ra = (const uint32_t*)((const uint8_t*)a->get_data() + y * a->get_stride());
        const uint32_t* rb = (const uint32_t*)((const uint8_t*)b->get_data() + y * b->get_stride());
        for (int x = 0; x < a->get_width(); x++) if (ra[x] != rb[x]) diff++;
    }
    return diff;
}

// Off-origin bounds inside a 16x16 canvas — coordinate slips cannot hide.
const Rect TINT_TEST_BOUNDS{2, 3, 10, 8};

// One A/B for ColorDrawable: production draw() (tint path) vs the hand-drawn
// group reference. Returns the number of differing pixels.
int colorTintAB(uint32_t content, uint32_t tint, int mode) {
    auto sa = Cairo::ImageSurface::create(Cairo::Surface::Format::ARGB32, 16, 16);
    auto sb = Cairo::ImageSurface::create(Cairo::Surface::Format::ARGB32, 16, 16);
    Canvas ca(sa), cb(sb);
    ColorDrawable d(content);
    d.setBounds(TINT_TEST_BOUNDS.left, TINT_TEST_BOUNDS.top,
                TINT_TEST_BOUNDS.width, TINT_TEST_BOUNDS.height);
    d.setTintList(ColorStateList::valueOf(tint));
    d.setTintMode(mode);
    d.draw(ca);
    auto f = std::make_shared<PorterDuffColorFilter>(tint, mode);
    const Rect& B = TINT_TEST_BOUNDS;
    drawTintGroupReference(cb, B, [&](Canvas& c){ fillRect(c, solidOf(content), B); }, f.get());
    return bytesDiffer(sa, sb);
}
} // namespace

TEST(DrawableTintBypass, ColorDrawableAllModesAlphasMatchGroup) {
    const uint32_t tints[]    = {0xFFFF0000, 0x800000FF, 0x00000000};
    const uint32_t contents[] = {0xFFFFFFFF, 0x80808080, 0x00000000};
    for (int mode = PorterDuff::CLEAR; mode <= PorterDuff::LIGHTEN; mode++) {
        for (uint32_t tint : tints) {
            for (uint32_t content : contents) {
                EXPECT_EQ(0, colorTintAB(content, tint, mode)) << std::hex
                    << "mode=" << mode << " tint=0x" << tint << " content=0x" << content;
            }
        }
    }
}

TEST(DrawableTintBypass, ColorDrawableColorFilterBeatsTintAndMatchesGroup) {
    // the mColorFilter arm (ImageView-style setColorFilter beats the tint list)
    const Rect& B = TINT_TEST_BOUNDS;
    auto sa = Cairo::ImageSurface::create(Cairo::Surface::Format::ARGB32, 16, 16);
    auto sb = Cairo::ImageSurface::create(Cairo::Surface::Format::ARGB32, 16, 16);
    Canvas ca(sa), cb(sb);
    ColorDrawable d(0xFF204080);
    d.setBounds(B.left, B.top, B.width, B.height);
    d.setTintList(ColorStateList::valueOf(0xFF00FF00));   // must be overridden by the filter
    d.setColorFilter(std::make_shared<PorterDuffColorFilter>(0xCCFF3366, PorterDuff::MULTIPLY));
    d.draw(ca);
    auto f = std::make_shared<PorterDuffColorFilter>(0xCCFF3366, PorterDuff::MULTIPLY);
    drawTintGroupReference(cb, B, [&](Canvas& c){ fillRect(c, solidOf(0xFF204080), B); }, f.get());
    EXPECT_EQ(0, bytesDiffer(sa, sb));
}

TEST(DrawableTintBypass, ColorDrawableIntegerTranslationStaysExact) {
    // int translation (the scrolled-background case) keeps rect edges on the
    // grid — the bypass still applies and must stay byte-exact.
    const Rect& B = TINT_TEST_BOUNDS;
    auto sa = Cairo::ImageSurface::create(Cairo::Surface::Format::ARGB32, 16, 16);
    auto sb = Cairo::ImageSurface::create(Cairo::Surface::Format::ARGB32, 16, 16);
    Canvas ca(sa), cb(sb);
    ca.translate(3, 5);
    cb.translate(3, 5);
    ColorDrawable d(0xFF3366CC);
    d.setBounds(B.left, B.top, B.width, B.height);
    d.setTintList(ColorStateList::valueOf(0x80FF0000));
    d.setTintMode(PorterDuff::SRC_OVER);
    d.draw(ca);
    auto f = std::make_shared<PorterDuffColorFilter>(0x80FF0000, PorterDuff::SRC_OVER);
    drawTintGroupReference(cb, B, [&](Canvas& c){ fillRect(c, solidOf(0xFF3366CC), B); }, f.get());
    EXPECT_EQ(0, bytesDiffer(sa, sb));
}

TEST(DrawableTintBypass, ColorDrawableScaledCanvasFallsBackToGroup) {
    // Fractional scale must decline the bypass: at the antialiased boundary the
    // group's mode(S, a*D) and the paint form a*mode(S, D) differ (a semi tint
    // SRC_OVER makes the divergence visible); production then runs the group,
    // equal to the reference by construction. A gate mistake diffs here.
    const Rect& B = TINT_TEST_BOUNDS;
    auto sa = Cairo::ImageSurface::create(Cairo::Surface::Format::ARGB32, 32, 32);
    auto sb = Cairo::ImageSurface::create(Cairo::Surface::Format::ARGB32, 32, 32);
    Canvas ca(sa), cb(sb);
    ca.scale(1.5, 1.5);
    cb.scale(1.5, 1.5);
    ColorDrawable d(0xFF3366CC);
    d.setBounds(B.left, B.top, B.width, B.height);
    d.setTintList(ColorStateList::valueOf(0x80FF8800));
    d.setTintMode(PorterDuff::SRC_OVER);
    d.draw(ca);
    auto f = std::make_shared<PorterDuffColorFilter>(0x80FF8800, PorterDuff::SRC_OVER);
    drawTintGroupReference(cb, B, [&](Canvas& c){ fillRect(c, solidOf(0xFF3366CC), B); }, f.get());
    EXPECT_EQ(0, bytesDiffer(sa, sb));
}

TEST(DrawableTintBypass, GradientDrawableSolidRectMatchesGroup) {
    // solid <shape> rect: the content is the fill paint GradientDrawable itself
    // builds (setColor: SolidPattern::create_rgba(Color(c).red()/green()/blue()
    // /alpha()) — replicated exactly).
    const Rect& B = TINT_TEST_BOUNDS;
    auto sa = Cairo::ImageSurface::create(Cairo::Surface::Format::ARGB32, 16, 16);
    auto sb = Cairo::ImageSurface::create(Cairo::Surface::Format::ARGB32, 16, 16);
    Canvas ca(sa), cb(sb);
    GradientDrawable d;
    d.setColor(0xFF00AA55);
    d.setTintList(ColorStateList::valueOf(0xCCFF3366));
    d.setTintMode(PorterDuff::MULTIPLY);   // the per-pixel filter path, through the probe
    d.setBounds(B.left, B.top, B.width, B.height);
    d.draw(ca);
    Color c(0xFF00AA55);
    auto content = Cairo::SolidPattern::create_rgba(c.red(), c.green(), c.blue(), c.alpha());
    auto f = std::make_shared<PorterDuffColorFilter>(0xCCFF3366, PorterDuff::MULTIPLY);
    drawTintGroupReference(cb, B, [&](Canvas& cc){ fillRect(cc, content, B); }, f.get());
    EXPECT_EQ(0, bytesDiffer(sa, sb));
}

TEST(DrawableTintBypass, GradientDrawableRoundedCornersFallBack) {
    // a corner radius is not uniform-rect content — the bypass must decline and
    // the production group must match the reference.
    const Rect& B = TINT_TEST_BOUNDS;
    auto sa = Cairo::ImageSurface::create(Cairo::Surface::Format::ARGB32, 16, 16);
    auto sb = Cairo::ImageSurface::create(Cairo::Surface::Format::ARGB32, 16, 16);
    Canvas ca(sa), cb(sb);
    GradientDrawable d;
    d.setColor(0xFF00AA55);
    d.setCornerRadius(4.f);
    d.setTintList(ColorStateList::valueOf(0xCCFF3366));
    d.setTintMode(PorterDuff::MULTIPLY);
    d.setBounds(B.left, B.top, B.width, B.height);
    d.draw(ca);
    Color c(0xFF00AA55);
    auto content = Cairo::SolidPattern::create_rgba(c.red(), c.green(), c.blue(), c.alpha());
    auto f = std::make_shared<PorterDuffColorFilter>(0xCCFF3366, PorterDuff::MULTIPLY);
    const RectF rf{(float)B.left, (float)B.top, (float)B.width, (float)B.height};
    drawTintGroupReference(cb, B, [&](Canvas& cc){
        GradientDrawable::drawRoundedRect(cc, rf, 4, 4, 4, 4);
        cc.set_source(content);   /* path stays — fill() covers the rounded path only
                                     (an extra rectangle subpath would union the corners in) */
        cc.fill();
    }, f.get());
    EXPECT_EQ(0, bytesDiffer(sa, sb));
}

TEST(DrawableTintBypass, RoundRectDrawableZeroRadiusMatchesGroup) {
    const Rect& B = TINT_TEST_BOUNDS;
    auto sa = Cairo::ImageSurface::create(Cairo::Surface::Format::ARGB32, 16, 16);
    auto sb = Cairo::ImageSurface::create(Cairo::Surface::Format::ARGB32, 16, 16);
    Canvas ca(sa), cb(sb);
    RoundRectDrawable d(ColorStateList::valueOf(0xFF804020), 0.f);
    d.setBounds(B.left, B.top, B.width, B.height);
    d.setTintList(ColorStateList::valueOf(0xFF00CC66));
    d.setTintMode(PorterDuff::SRC_IN);
    d.draw(ca);
    auto f = std::make_shared<PorterDuffColorFilter>(0xFF00CC66, PorterDuff::SRC_IN);
    drawTintGroupReference(cb, B, [&](Canvas& cc){ fillRect(cc, solidOf(0xFF804020), B); }, f.get());
    EXPECT_EQ(0, bytesDiffer(sa, sb));
}

TEST(DrawableTintBypass, RoundRectDrawableRoundedFallsBack) {
    const Rect& B = TINT_TEST_BOUNDS;
    auto sa = Cairo::ImageSurface::create(Cairo::Surface::Format::ARGB32, 16, 16);
    auto sb = Cairo::ImageSurface::create(Cairo::Surface::Format::ARGB32, 16, 16);
    Canvas ca(sa), cb(sb);
    RoundRectDrawable d(ColorStateList::valueOf(0xFF804020), 6.f);
    d.setBounds(B.left, B.top, B.width, B.height);
    d.setTintList(ColorStateList::valueOf(0xFF00CC66));
    d.setTintMode(PorterDuff::SRC_IN);
    d.draw(ca);
    auto f = std::make_shared<PorterDuffColorFilter>(0xFF00CC66, PorterDuff::SRC_IN);
    const RectF rf{(float)B.left, (float)B.top, (float)B.width, (float)B.height};
    drawTintGroupReference(cb, B, [&](Canvas& cc){
        GradientDrawable::drawRoundedRect(cc, rf, 6, 6, 6, 6);
        cc.set_source(solidOf(0xFF804020));
        cc.fill();   /* rounded path only — no extra rectangle subpath (see GD test) */
    }, f.get());
    EXPECT_EQ(0, bytesDiffer(sa, sb));
}

TEST(DrawableTintBypass, ColorDrawableColorMatrixFilterMatchesGroup) {
    // The probe runs the very filter->apply() the group would (isomorphic, no
    // formula transcription), so it must also hold for the per-pixel
    // ColorMatrix/Lighting filters — not just the PorterDuff operator paints.
    // The matrix below is arbitrary non-trivial (off-diagonal + offsets +
    // alpha row) — any clamping or premul slip shows up as an A/B diff.
    const float cm[20] = {1.5f, 0.2f, 0.1f, 0.05f, 10.f,
                          0.1f, 0.5f, 0.2f, 0.05f, 20.f,
                          0.2f, 0.1f, 1.9f, 0.05f, 30.f,
                          0.0f, 0.0f, 0.0f, 1.0f,  0.f};
    const Rect& B = TINT_TEST_BOUNDS;
    auto sa = Cairo::ImageSurface::create(Cairo::Surface::Format::ARGB32, 16, 16);
    auto sb = Cairo::ImageSurface::create(Cairo::Surface::Format::ARGB32, 16, 16);
    Canvas ca(sa), cb(sb);
    ColorDrawable d(0xFF40A0C0);
    d.setBounds(B.left, B.top, B.width, B.height);
    d.setColorFilter(std::make_shared<ColorMatrixColorFilter>(cm));
    d.draw(ca);
    drawTintGroupReference(cb, B, [&](Canvas& c){ fillRect(c, solidOf(0xFF40A0C0), B); },
                           std::make_shared<ColorMatrixColorFilter>(cm).get());
    EXPECT_EQ(0, bytesDiffer(sa, sb));
}

TEST(DrawableTintBypass, ColorDrawableLightingFilterMatchesGroup) {
    const Rect& B = TINT_TEST_BOUNDS;
    auto sa = Cairo::ImageSurface::create(Cairo::Surface::Format::ARGB32, 16, 16);
    auto sb = Cairo::ImageSurface::create(Cairo::Surface::Format::ARGB32, 16, 16);
    Canvas ca(sa), cb(sb);
    ColorDrawable d(0xFF40A0C0);
    d.setBounds(B.left, B.top, B.width, B.height);
    d.setColorFilter(std::make_shared<LightingColorFilter>(0xFF8040C0, 0x10203040));
    d.draw(ca);
    drawTintGroupReference(cb, B, [&](Canvas& c){ fillRect(c, solidOf(0xFF40A0C0), B); },
                           std::make_shared<LightingColorFilter>(0xFF8040C0, 0x10203040).get());
    EXPECT_EQ(0, bytesDiffer(sa, sb));
}

namespace {
/* The A/B cases above prove equivalence, not activation: if the gate were
 * dead (every draw fell through to the group) both sides would run the group
 * and still match byte for byte. Expose the protected helper through a
 * subclass and pin the gate's admits/declines directly. */
class UniformRectGateProbe : public Drawable {
public:
    using Drawable::drawTintedUniformRect;
    void draw(Canvas&) override {}
};
} // namespace

TEST(DrawableTintBypass, GateAdmitsAndDeclinesAsDesigned) {
    auto s = Cairo::ImageSurface::create(Cairo::Surface::Format::ARGB32, 16, 16);
    Canvas c(s);
    auto f = std::make_shared<PorterDuffColorFilter>(0xFFFF0000, PorterDuff::SRC_IN);
    const Rect r{2, 3, 10, 8};

    // no filter / no fill: decline (caller falls to the untinted path)
    EXPECT_FALSE(UniformRectGateProbe::drawTintedUniformRect(c, r, solidOf(0xFF00FF00), nullptr));
    EXPECT_FALSE(UniformRectGateProbe::drawTintedUniformRect(c, r, nullptr, f.get()));
    // gradient content is not a uniform solid: decline
    auto grad = Cairo::LinearGradient::create(0, 0, 16, 16);
    EXPECT_FALSE(UniformRectGateProbe::drawTintedUniformRect(c, r, grad, f.get()));
    // the nominal admit: solid + identity
    EXPECT_TRUE(UniformRectGateProbe::drawTintedUniformRect(c, r, solidOf(0xFF00FF00), f.get()));
    // empty rect is handled in place (nothing to draw either way)
    EXPECT_TRUE(UniformRectGateProbe::drawTintedUniformRect(c, Rect{0, 0, 0, 0}, solidOf(0xFF00FF00), f.get()));
    // NEGATIVE extents flip-fill (cairo rectangle() mirrors — group parity,
    // pinned byte-exact by RoundRectDrawablePaddingInsetAdmitsAndMatchesGroup)
    EXPECT_TRUE(UniformRectGateProbe::drawTintedUniformRect(c, Rect{0, 0, 4, -4}, solidOf(0xFF00FF00), f.get()));
    // scale / rotation / fractional translation antialias the edges: decline
    c.scale(2, 2);
    EXPECT_FALSE(UniformRectGateProbe::drawTintedUniformRect(c, r, solidOf(0xFF00FF00), f.get()));
    c.set_identity_matrix();
    c.rotate_degrees(30);
    EXPECT_FALSE(UniformRectGateProbe::drawTintedUniformRect(c, r, solidOf(0xFF00FF00), f.get()));
    c.set_identity_matrix();
    c.translate(2.5, 0);
    EXPECT_FALSE(UniformRectGateProbe::drawTintedUniformRect(c, r, solidOf(0xFF00FF00), f.get()));
    // integer translation keeps the grid: admit
    c.set_identity_matrix();
    c.translate(3, 4);
    EXPECT_TRUE(UniformRectGateProbe::drawTintedUniformRect(c, r, solidOf(0xFF00FF00), f.get()));
}

///////////////////////////////////////////////////////////////////////////////////////
/* B-1 fringe pin (c4 adversarial review): an ambient AA arc clip is invisible to the
 * CTM gate (matrix stays identity), and there the two paths LEGITIMATELY diverge —
 * the group re-applies the clip mask three times (content paint + filter paint +
 * composite-back), an a^2-style falloff that is the group emulation's own artifact,
 * while the bypass applies it once = AOSP's paint-riding semantics
 * (ColorDrawable.java:113). Pinned three ways under the same clip:
 *   - production == single-mask reference EVERYWHERE (the bypass is the AOSP form),
 *   - production != group reference SOMEWHERE (the regime is actually exercised),
 *   - the divergent pixels are confined to the arc fringe (partial coverage).
 * Opaque tint chosen deliberately: the filtered constant K equals the tint exactly
 * (opaque src over any dst = src), so the single-mask reference is a plain solid
 * fill — no premul round trip, and OVER == SOURCE for an opaque constant. */
TEST(DrawableTintBypass, AmbientArcClipFringeMatchesSingleMask) {
    const Rect& B = TINT_TEST_BOUNDS;
    const uint32_t TINT = 0xFFFF8800;    // opaque: K == TINT, no premul subtleties
    auto checkerboard = [](const Cairo::RefPtr<Cairo::ImageSurface>& s) {
        Canvas c(s);
        for (int y = 0; y < 16; y++)
            for (int x = 0; x < 16; x++)
                if ((x + y) & 1) {
                    c.set_source_rgba(1.0, 1.0, 1.0, 1.0);
                    c.rectangle(x, y, 1, 1);
                    c.fill();
                }
    };
    auto sa  = Cairo::ImageSurface::create(Cairo::Surface::Format::ARGB32, 16, 16);  // production
    auto sg  = Cairo::ImageSurface::create(Cairo::Surface::Format::ARGB32, 16, 16);  // group reference
    auto sm  = Cairo::ImageSurface::create(Cairo::Surface::Format::ARGB32, 16, 16);  // single-mask reference
    Canvas ca(sa), cg(sg), cm(sm);
    for (auto* s : {&sa, &sg, &sm}) checkerboard(*s);

    // production: tinted ColorDrawable under the AA arc clip (bypass engages —
    // the matrix is identity, the gate cannot see the clip)
    {
        ca.save();
        ca.move_to(8, 0.5);
        ca.arc(8, 8, 7.5, -M_PI / 2, M_PI * 1.5);
        ca.close_path();
        ca.clip();                            // AA arc clip — partial coverage in the fringe
        ColorDrawable d(0xFF3070C0);
        d.setBounds(B.left, B.top, B.width, B.height);
        d.setTintList(ColorStateList::valueOf(TINT));
        d.setTintMode(PorterDuff::SRC_OVER);
        d.draw(ca);
        ca.restore();
    }
    // group reference: what begin/endTintGroup would have produced (a^2 form)
    {
        auto f = std::make_shared<PorterDuffColorFilter>(TINT, PorterDuff::SRC_OVER);
        cg.save();
        cg.move_to(8, 0.5);
        cg.arc(8, 8, 7.5, -M_PI / 2, M_PI * 1.5);
        cg.close_path();
        cg.clip();
        drawTintGroupReference(cg, B, [&](Canvas& c){ fillRect(c, solidOf(0xFF3070C0), B); }, f.get());
        cg.restore();
    }
    // single-mask reference: the AOSP paint-riding form — one fill of the
    // filtered constant through the same clip (K == the opaque tint here).
    {
        cm.save();
        cm.move_to(8, 0.5);
        cm.arc(8, 8, 7.5, -M_PI / 2, M_PI * 1.5);
        cm.close_path();
        cm.clip();
        cm.set_source(solidOf(TINT));         // OVER like the bypass; opaque K: OVER == SOURCE
        cm.rectangle(B.left, B.top, B.width, B.height);
        cm.fill();
        cm.restore();
    }

    int maskDiff = 0, groupFringeDiff = 0, groupDiffOutsideFinge = 0;
    for (int y = 0; y < 16; y++)
        for (int x = 0; x < 16; x++) {
            const auto px = [&](const Cairo::RefPtr<Cairo::ImageSurface>& s) {
                return *(const uint32_t*)((const uint8_t*)s->get_data() + y * s->get_stride() + x * 4);
            };
            if (px(sa) != px(sm)) maskDiff++;
            if (px(sa) != px(sg)) {
                // a divergent-vs-group pixel must sit on the arc fringe: inside the
                // circle by < 2px (antialias width) or outside by < 2px
                const double dist = std::hypot(x + 0.5 - 8.0, y + 0.5 - 8.0) - 7.5;
                if (std::fabs(dist) < 2.0) groupFringeDiff++;
                else groupDiffOutsideFinge++;
            }
        }
    EXPECT_EQ(0, maskDiff);            // bypass == AOSP single-mask form everywhere
    EXPECT_GT(groupFringeDiff, 0);     // the divergence vs the group is real and live
    EXPECT_EQ(0, groupDiffOutsideFinge); // and confined to the arc fringe
}

/* C-6 gate-decline regression pins (c4 adversarial review): gate-rejected
 * GradientDrawable configurations must take the group path and stay byte-exact
 * against it. */
TEST(DrawableTintBypass, GradientDrawableStrokeDeclinesToGroup) {
    const Rect& B = TINT_TEST_BOUNDS;
    auto sa = Cairo::ImageSurface::create(Cairo::Surface::Format::ARGB32, 16, 16);
    auto sb = Cairo::ImageSurface::create(Cairo::Surface::Format::ARGB32, 16, 16);
    Canvas ca(sa), cb(sb);
    GradientDrawable d;
    d.setColor(0xFF3366AA);
    d.setStroke(2, 0xFFCC3355);            // stroke paint present -> gate declines
    d.setTintList(ColorStateList::valueOf(0x80FF0000));
    d.setTintMode(PorterDuff::SRC_OVER);
    d.setBounds(B.left, B.top, B.width, B.height);
    d.draw(ca);
    Color c(0xFF3366AA);
    auto content = Cairo::SolidPattern::create_rgba(c.red(), c.green(), c.blue(), c.alpha());
    auto f = std::make_shared<PorterDuffColorFilter>(0x80FF0000, PorterDuff::SRC_OVER);
    // draw() insets mRect by half the 2px stroke -> content rect B inset by 1,
    // then fill_preserve + 2px stroke (prepareStrokeProps: width mStrokeWidth,
    // no dash). Group clips to mBounds.
    const Rect in{B.left + 1, B.top + 1, B.width - 2, B.height - 2};
    drawTintGroupReference(cb, B, [&](Canvas& cc){
        cc.rectangle(in.left, in.top, in.width, in.height);
        cc.set_source(content);
        cc.fill_preserve();
        cc.set_line_width(2);
        cc.set_source(solidOf(0xFFCC3355));
        cc.stroke();
    }, f.get());
    EXPECT_EQ(0, bytesDiffer(sa, sb));
}

TEST(DrawableTintBypass, GradientDrawableOvalDeclinesToGroup) {
    const Rect& B = TINT_TEST_BOUNDS;
    auto sa = Cairo::ImageSurface::create(Cairo::Surface::Format::ARGB32, 16, 16);
    auto sb = Cairo::ImageSurface::create(Cairo::Surface::Format::ARGB32, 16, 16);
    Canvas ca(sa), cb(sb);
    GradientDrawable d;
    d.setColor(0xFF3366AA);
    d.setShape(GradientDrawable::OVAL);    // non-RECTANGLE -> gate declines
    d.setTintList(ColorStateList::valueOf(0x80FF0000));
    d.setTintMode(PorterDuff::SRC_OVER);
    d.setBounds(B.left, B.top, B.width, B.height);
    d.draw(ca);
    Color c(0xFF3366AA);
    auto content = Cairo::SolidPattern::create_rgba(c.red(), c.green(), c.blue(), c.alpha());
    auto f = std::make_shared<PorterDuffColorFilter>(0x80FF0000, PorterDuff::SRC_OVER);
    drawTintGroupReference(cb, B, [&](Canvas& cc){
        const float cx = B.left + B.width / 2.f, cy = B.top + B.height / 2.f;
        cc.translate(cx, cy);
        cc.scale(double(B.width) / double(B.height), 1.f);
        cc.begin_new_sub_path();
        cc.arc(0, 0, B.height / 2.f, 0, M_PI * 2.f);
        cc.set_source(content);
        cc.fill();
    }, f.get());
    EXPECT_EQ(0, bytesDiffer(sa, sb));
}

/* setPadding insets mBoundsI by ceil(h/vInset) — still an integer rect, so the
 * zero-radius gate still ADMITS; this pins the inset-bounds admit against the
 * group reference built on the same inset rect. */
TEST(DrawableTintBypass, RoundRectDrawablePaddingInsetAdmitsAndMatchesGroup) {
    const Rect& B = TINT_TEST_BOUNDS;
    auto sa = Cairo::ImageSurface::create(Cairo::Surface::Format::ARGB32, 16, 16);
    auto sb = Cairo::ImageSurface::create(Cairo::Surface::Format::ARGB32, 16, 16);
    Canvas ca(sa), cb(sb);
    RoundRectDrawable d(ColorStateList::valueOf(0xFF804020), 0.f);
    d.setPadding(4.f, true, true);
    d.setBounds(B.left, B.top, B.width, B.height);
    d.setTintList(ColorStateList::valueOf(0xFF00CC66));
    d.setTintMode(PorterDuff::SRC_IN);
    d.draw(ca);
    // mBoundsI after updateBounds: B inset by ceil of calculate*Padding(4, radius 0)
    const float vIn = RoundRectDrawableWithShadow::calculateVerticalPadding(4.f, 0.f, true);
    const float hIn = RoundRectDrawableWithShadow::calculateHorizontalPadding(4.f, 0.f, true);
    const int dx = (int)std::ceil(hIn), dy = (int)std::ceil(vIn);
    const Rect bi{B.left + dx, B.top + dy, B.width - 2 * dx, B.height - 2 * dy};
    auto f = std::make_shared<PorterDuffColorFilter>(0xFF00CC66, PorterDuff::SRC_IN);
    drawTintGroupReference(cb, bi, [&](Canvas& cc){ fillRect(cc, solidOf(0xFF804020), bi); }, f.get());
    EXPECT_EQ(0, bytesDiffer(sa, sb));
}

/* Negative corner radius (user-pinned semantics): androidx RoundRectDrawable.setRadius
 * has NO negative guard (CDROID's setRadius matches — no guard), and every renderer
 * agrees a non-positive radius means SQUARE corners: Skia devolves xRad <= 0 to
 * setRect (SkRRect::setRectXY), CDROID's drawRoundedRect clamps each corner
 * radius <= FLT_EPSILON to 0, and the bypass gate admits mRadius <= 0 as a plain
 * rect. GradientDrawable cannot reach a stored negative radius at all — its
 * GradientState::setCornerRadius clamps radius < 0 to 0 (AOSP verbatim). This pins
 * the negative value end to end: production (gate admits, bypass fills the plain
 * rect) must byte-match the group reference (drawRoundedRect's degenerate-arc
 * square path). */
TEST(DrawableTintBypass, RoundRectDrawableNegativeRadiusRendersSquare) {
    const Rect& B = TINT_TEST_BOUNDS;
    auto sa = Cairo::ImageSurface::create(Cairo::Surface::Format::ARGB32, 16, 16);
    auto sb = Cairo::ImageSurface::create(Cairo::Surface::Format::ARGB32, 16, 16);
    Canvas ca(sa), cb(sb);
    RoundRectDrawable d(ColorStateList::valueOf(0xFF804020), -6.f);   // negative, no guard
    d.setBounds(B.left, B.top, B.width, B.height);
    d.setTintList(ColorStateList::valueOf(0xFF00CC66));
    d.setTintMode(PorterDuff::SRC_IN);
    d.draw(ca);
    auto f = std::make_shared<PorterDuffColorFilter>(0xFF00CC66, PorterDuff::SRC_IN);
    const RectF rf{(float)B.left, (float)B.top, (float)B.width, (float)B.height};
    drawTintGroupReference(cb, B, [&](Canvas& cc){
        GradientDrawable::drawRoundedRect(cc, rf, -6, -6, -6, -6);   // group path verbatim: negative radii
        cc.set_source(solidOf(0xFF804020));
        cc.fill();
    }, f.get());
    EXPECT_EQ(0, bytesDiffer(sa, sb));
}

///////////////////////////////////////////////////////////////////////////////////////
/* Ripple mask composition audit (c4 item 1). The port's masked branch composites ALL
 * ripple circles into one group at their own alpha, then applies the A8 mask ONCE to
 * the combined result (rippledrawable.cc drawBackgroundAndRipples: push_group,
 * circles, pop_group_to_source, cairo_mask_surface). AOSP android-12 draws each
 * circle through the SAME masked paint SEPARATELY — updateRipplePaint()
 * (android-36 RippleDrawable.java:1238-1250) sets shader = A8-mask
 * BitmapShader(CLAMP) +
 * PorterDuffColorFilter(full-alpha color, SRC_IN), so the mask multiplies EACH
 * circle's alpha before that circle's SRC_OVER onto the canvas
 * (android-36 RippleBackground.draw:56-62, RippleForeground.drawSoftware — same paint p).
 *
 * Single circle: the two forms are identical. OVERLAPPING content (the pressed
 * state: background halo + touch ripple, always concentric) at PARTIAL mask
 * coverage diverges — for opaque content over opaque dst, AOSP gives
 *   Cb*am + Cr*am*(1-am) + Cd*(1-am)^2   (under-circle red still contributes)
 * while the group form gives
 *   Cb*am + Cd*(1-am)                     (under-circle contribution lost)
 * — the mask fringe under-renders. Partial coverage is not just a 1px shape edge:
 * MASK_CONTENT (non-opaque content) produces it across every content AA pixel.
 *
 * Path A transcribes the production ops; Path B replicates AOSP's per-draw form
 * through the same cairo mask primitive (clip to the circle, masked source paint,
 * sequential composites). The primitive itself is validated first against plain
 * fills at the analytic alpha zones (0 and 255). The mask here is an alpha RAMP so
 * the double-covered region (both circles) meets partial coverage on a broad band. */

namespace {
Cairo::RefPtr<Cairo::ImageSurface> copySurface(const Cairo::RefPtr<Cairo::ImageSurface>& s) {
    auto out = Cairo::ImageSurface::create(Cairo::Surface::Format::ARGB32, s->get_width(), s->get_height());
    Canvas c(out);
    c.set_source(s, 0, 0);
    c.set_operator(Cairo::Context::Operator::SOURCE);
    c.paint();
    c.set_operator(Cairo::Context::Operator::OVER);
    return out;
}

// Opaque black/white checkerboard — every destination pixel known.
Cairo::RefPtr<Cairo::ImageSurface> opaqueChecker(int w, int h) {
    auto s = Cairo::ImageSurface::create(Cairo::Surface::Format::ARGB32, w, h);
    Canvas c(s);
    c.set_source_rgb(0, 0, 0);
    c.rectangle(0, 0, w, h);
    c.fill();
    c.set_source_rgb(1, 1, 1);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
            if ((x + y) & 1) { c.rectangle(x, y, 1, 1); c.fill(); }
    return s;
}

// A8 mask with a horizontal alpha ramp 0 -> 255 at rampEnd, then flat 255 (PAD).
Cairo::RefPtr<Cairo::ImageSurface> a8RampMask(int w, int h, int rampEnd) {
    auto s = Cairo::ImageSurface::create(Cairo::Surface::Format::A8, w, h);
    Canvas c(s);
    auto pat = Cairo::LinearGradient::create(0, 0, rampEnd, 0);
    pat->add_color_stop_rgba(0, 1, 1, 1, 0);
    pat->add_color_stop_rgba(1, 1, 1, 1, 1);
    pat->set_extend(Cairo::Pattern::Extend::PAD);
    c.set_source(pat);
    c.rectangle(0, 0, w, h);
    c.fill();
    return s;
}

uint8_t maskAlphaAt(const Cairo::RefPtr<Cairo::ImageSurface>& m, int x, int y) {
    return m->get_data()[y * m->get_stride() + x];
}
} // namespace

TEST(RippleMaskSemantics, MaskPrimitiveMatchesPlainFill) {
    // cairo_mask_surface must be "source modulated by mask alpha, composited OVER":
    // at alpha 255 it must byte-equal a plain fill of the same source, at alpha 0 the
    // destination must be untouched. Hard two-zone mask, seam column excluded.
    const int W = 16, H = 16;
    auto dst = opaqueChecker(W, H);
    auto mask = Cairo::ImageSurface::create(Cairo::Surface::Format::A8, W, H);
    {
        Canvas m(mask);
        m.set_source_rgba(1, 1, 1, 1);
        m.rectangle(0, 0, 8, H);   // left half full alpha, right half stays 0
        m.fill();
    }
    auto masked = copySurface(dst);
    {
        Canvas c(masked);
        c.save();
        c.set_operator(Cairo::Context::Operator::OVER);
        c.set_source(solidOf(0x80FF0000));
        c.mask(mask, 0, 0);
        c.restore();
    }
    auto plain = copySurface(dst);
    {
        Canvas c(plain);
        c.set_source(solidOf(0x80FF0000));
        c.rectangle(0, 0, 8, H);
        c.fill();
    }
    masked->flush(); plain->flush(); dst->flush();
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            const uint32_t pm = *(const uint32_t*)((const uint8_t*)masked->get_data() + y * masked->get_stride() + x * 4);
            const uint32_t pp = *(const uint32_t*)((const uint8_t*)plain->get_data() + y * plain->get_stride() + x * 4);
            const uint32_t pd = *(const uint32_t*)((const uint8_t*)dst->get_data() + y * dst->get_stride() + x * 4);
            if (x < 7)  EXPECT_EQ(pp, pm) << "alpha-255 zone at " << x << "," << y;
            if (x > 8)  EXPECT_EQ(pd, pm) << "alpha-0 zone at " << x << "," << y;
        }
}

namespace {
// The two compositions over the same dst/mask: A = production group form,
// B = AOSP per-draw form. Returns {groupResult, perDrawResult}.
std::pair<Cairo::RefPtr<Cairo::ImageSurface>, Cairo::RefPtr<Cairo::ImageSurface>>
rippleCompositions(uint32_t underColor, uint32_t overColor,
                   const Cairo::RefPtr<Cairo::ImageSurface>& dst,
                   const Cairo::RefPtr<Cairo::ImageSurface>& mask) {
    const int W = dst->get_width(), H = dst->get_height();
    // A: one group, both circles at own alpha, mask applied once (production ops)
    auto sa = copySurface(dst);
    {
        Canvas a(sa);
        a.push_group();
        a.set_source(solidOf(underColor));
        a.arc(W / 2., H / 2., 26, 0, 2 * M_PI);
        a.fill();
        a.set_source(solidOf(overColor));
        a.arc(W / 2., H / 2., 18, 0, 2 * M_PI);
        a.fill();
        a.pop_group_to_source();
        a.mask(mask, 0, 0);
    }
    // B: per-draw — each circle clipped, masked, composited onto the accumulation
    auto cur = copySurface(dst);
    for (const auto& circle : {std::make_pair(underColor, 26.), std::make_pair(overColor, 18.)}) {
        auto next = copySurface(cur);
        Canvas c(next);
        c.save();
        c.arc(W / 2., H / 2., circle.second, 0, 2 * M_PI);
        c.clip();
        c.set_operator(Cairo::Context::Operator::OVER);
        c.set_source(solidOf(circle.first));
        c.mask(mask, 0, 0);
        c.restore();
        cur = next;
    }
    return {sa, cur};
}
} // namespace

TEST(RippleMaskSemantics, GroupVsPerDrawSolidContent) {
    // Opaque circles (the strongest divergence: AOSP keeps the under-circle's
    // am*(1-am) red slice, the group form drops it).
    const int W = 64, H = 64;
    auto dst = opaqueChecker(W, H);
    auto mask = a8RampMask(W, H, 48);
    auto [group, perDraw] = rippleCompositions(0xFFFF0000, 0xFF0000FF, dst, mask);
    group->flush(); perDraw->flush();
    int agree255 = 0, agree0 = 0, divergent = 0, maxDelta = 0;
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            const uint32_t a = *(const uint32_t*)((const uint8_t*)group->get_data() + y * group->get_stride() + x * 4);
            const uint32_t b = *(const uint32_t*)((const uint8_t*)perDraw->get_data() + y * perDraw->get_stride() + x * 4);
            const uint8_t am = maskAlphaAt(mask, x, y);
            if (am == 255) { EXPECT_EQ(b, a) << "full-coverage at " << x << "," << y; agree255++; }
            else if (am == 0) { EXPECT_EQ(b, a) << "zero-coverage at " << x << "," << y; agree0++; }
            else if (a != b) {
                divergent++;
                const int d = std::abs((int)((a >> 16) & 0xFF) - (int)((b >> 16) & 0xFF));
                maxDelta = std::max(maxDelta, d);
            }
        }
    EXPECT_GT(divergent, 0) << "the two compositions must differ in partial coverage";
    // Direction at a black dst pixel inside both circles' band: AOSP's result
    // carries the red under-circle slice the group form loses.
    const int sampleX = 20, sampleY = 32;   // checker black, am~=106, double-covered
    const uint32_t a = *(const uint32_t*)((const uint8_t*)group->get_data() + sampleY * group->get_stride() + sampleX * 4);
    const uint32_t b = *(const uint32_t*)((const uint8_t*)perDraw->get_data() + sampleY * perDraw->get_stride() + sampleX * 4);
    EXPECT_GT((b >> 16) & 0xFF, (a >> 16) & 0xFF)
        << "AOSP per-draw must out-render the group form on the under-circle slice";
    fprintf(stderr, "solid content: agree255=%d agree0=%d divergent=%d maxDelta=%d sample group=%08x perDraw=%08x am=%d\n",
            agree255, agree0, divergent, maxDelta, a, b, maskAlphaAt(mask, sampleX, sampleY));
}

TEST(RippleMaskSemantics, GroupVsPerDrawSemiTransparentContent) {
    // 50% circles — the realistic pressed-state opacities; divergence persists.
    const int W = 64, H = 64;
    auto dst = opaqueChecker(W, H);
    auto mask = a8RampMask(W, H, 48);
    auto [group, perDraw] = rippleCompositions(0x80FF0000, 0x800000FF, dst, mask);
    group->flush(); perDraw->flush();
    int divergent = 0;
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            const uint32_t a = *(const uint32_t*)((const uint8_t*)group->get_data() + y * group->get_stride() + x * 4);
            const uint32_t b = *(const uint32_t*)((const uint8_t*)perDraw->get_data() + y * perDraw->get_stride() + x * 4);
            const uint8_t am = maskAlphaAt(mask, x, y);
            if (am > 0 && am < 255 && a != b) divergent++;
        }
    EXPECT_GT(divergent, 0);
    fprintf(stderr, "semi-transparent content: divergent=%d\n", divergent);
}

/* E2E: a real RippleDrawable through the production draw path. MASK_CONTENT (a
 * translucent content layer -> the content's own alpha rasterizes into the A8
 * mask, android-36 RippleDrawable.updateMaskShaderIfNeeded:1059-1108), state
 * driven deterministically (jumpToCurrentState() ends the enter animators
 * synchronously -> opacity/tween = final, no clock). At enter-final the ripple
 * sits at the hotspot-bounds CENTER with the half-diagonal target radius
 * (RippleComponent.getTargetRadius); the content layer is drawn first, so:
 *   outside the final circle: pure content pixels (alpha 0x80, content RGB)
 *   inside: content + (masked ripple over content) = alpha ~0xC0
 *   an UNmasked leak would saturate to 0xFF — asserted away. */
TEST(RippleMaskSemantics, E2EMaskedRippleConfinedToMaskShape) {
    const int W = 64, H = 64;
    // content = translucent color drawable -> non-opaque content => MASK_CONTENT
    auto content = new ColorDrawable(0x80406080);
    RippleDrawable d(ColorStateList::valueOf(0xFFFF4040), content, nullptr);
    d.setBounds(0, 0, W, H);
    d.setState({(int)cdroid::internal::R::attr::state_enabled});
    d.setHotspot(24.f, 32.f);
    d.setState({(int)cdroid::internal::R::attr::state_enabled,
                (int)cdroid::internal::R::attr::state_pressed});
    d.jumpToCurrentState();   // enter animations -> final values, synchronously

    auto s = Cairo::ImageSurface::create(Cairo::Surface::Format::ARGB32, W, H);
    Canvas c(s);
    d.draw(c);
    s->flush();

    const float cx = W / 2.f, cy = H / 2.f;                       // hotspot bounds center
    const float target = std::sqrt(cx * cx + cy * cy);            // half-diagonal, 64x64
    int touched = 0, rippleLit = 0, outsideTainted = 0, leak = 0;
    const uint32_t pureContent = 0x80203040u;  // premul of 0x80406080 over empty
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            const uint32_t p = *(const uint32_t*)((const uint8_t*)s->get_data() + y * s->get_stride() + x * 4);
            if (p == 0) continue;
            touched++;
            if (((p >> 24) & 0xFF) > 0xD0) leak++;
            if (std::hypot(x - cx, y - cy) > target + 2.f) {
                // fully outside the final circle: nothing but content may be here
                if (p != pureContent) outsideTainted++;
            } else if (((p >> 24) & 0xFF) > 0x90) rippleLit++;
        }
    EXPECT_GT(touched, 0);
    EXPECT_EQ(0, leak);            // an unmasked ripple would saturate alpha
    EXPECT_EQ(0, outsideTainted);  // shape confinement: mask edge holds
    EXPECT_GT(rippleLit, 0);      // the ripple is visibly drawn on top of content
}
