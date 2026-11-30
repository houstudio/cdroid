/*********************************************************************************
 * Copyright (C) [2019] [houzh@msn.com]
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
 *********************************************************************************/
#include <canvas.h>
#include <graphdevice.h>
#include <cairo.h>
#include <porting/cdtypes.h>
#include <porting/cdgraph.h>
#include <porting/cdlog.h>
#include <cmath>   // lroundf (sub-pixel surface translation)
#include <vector>
#include <cairomm/context.h>
#include <cairomm/region.h>
#include <cairomm/fontface.h>
#include <codecs/imagedecoder.h>
#include <windowmanager.h>
#include <widget/cdwindow.h>
#include <animation/valueanimator.h>
#include <handler.h>
#include <view/choreographer.h>
#include <sys/mman.h>
#include <systemclock.h>
#include <thread>
#if defined(__linux__)||defined(__unix__)
#include <sys/resource.h>
#endif
#include <malloc.h>
#include <fstream>
#include <mutex>
#include <algorithm>
#include <animation/animator.h>
#include <core/handler.h>
using namespace Cairo;

namespace cdroid{

namespace {
// Bounding box of two screen-space rects (cdroid Rect stores left/top/width/height).
Rect unionRect(const Rect& a, const Rect& b) {
    const int l = std::min(a.left, b.left);
    const int t = std::min(a.top, b.top);
    const int r = std::max(a.left + a.width, b.left + b.width);
    const int bo = std::max(a.top + a.height, b.top + b.height);
    return Rect::MakeLTRB(l, t, r, bo);
}

/* The ghost's current screen rect: bounds scaled (center-anchored) by the
 * inherited compose-only scale, then translated. */
static Rect ghostRect(const GraphDevice::GhostLayer* g) {
    Rect r = g->bounds;
    if (g->sx != 1.f || g->sy != 1.f) {
        const float cx = r.left + r.width * 0.5f;
        const float cy = r.top + r.height * 0.5f;
        const int nw = (int)lroundf(r.width * g->sx);
        const int nh = (int)lroundf(r.height * g->sy);
        r.left = (int)lroundf(cx - nw * 0.5f);
        r.top  = (int)lroundf(cy - nh * 0.5f);
        r.width = nw; r.height = nh;
    }
    r.offset((int)lroundf(g->dx), (int)lroundf(g->dy));
    return r;
}
} // namespace

GraphDevice&GraphDevice::getInstance(){
    static GraphDevice* mInstance = nullptr;
    static std::once_flag flag;
    std::call_once(flag, []() {
        mInstance = new GraphDevice();
    });
    return *mInstance;
}

GraphDevice::GraphDevice(){
    mFormat  = GPF_ARGB;
    mRotation= 0;
    mShowFPS = false;
    LOGD("GraphDevice %p",this);
}

GraphDevice& GraphDevice::setFormat(int format){
    mFormat = format<0?GPF_ARGB:format;
    return *this;
}

GraphDevice& GraphDevice::setLogo(const std::string&logo){
    mLogo = logo;
    return *this;
}

GraphDevice & GraphDevice::setRotation(int rotation){
    mRotation = rotation;
    return *this;
}

int GraphDevice::init(){
    GFXHANDLE logoSurface;
    uint8_t*buffer,*logoBuffer;
    uint32_t pitch;
    mPendingCompose = 0;
    mFpsStartSeq = 0;
    mFpsStartTime = mFpsPrevTime = 0;
    Cairo::RefPtr<Cairo::ImageSurface> img= nullptr;
    if(!mLogo.empty()){
        img = ImageDecoder::loadImage(nullptr,mLogo);
    }
    GFXInit();

    GFXGetDisplaySize(0,(uint32_t*)&mScreenWidth,(uint32_t*)&mScreenHeight);
    GFXCreateSurface(0,&mPrimarySurface,mScreenWidth,mScreenHeight,mFormat,1);
    GFXLockSurface(mPrimarySurface,(void**)&buffer,&pitch);
    LOGI("PrimarySurface=%p size=%dx%d buffer=%p rotation=%d",mPrimarySurface,mScreenWidth,mScreenHeight,buffer,mRotation*90);
    RefPtr<Surface>surf = ImageSurface::create(buffer,Surface::Format::ARGB32,mScreenWidth,mScreenHeight,pitch);
    mPrimaryContext = new Canvas(surf);
    mRectBanner.set(0,0,400,40);

    if(img){
        GFXCreateSurface(0,&logoSurface,mScreenWidth,mScreenHeight,mFormat,0);
        GFXLockSurface(logoSurface,(void**)&logoBuffer,&pitch);
        RefPtr<Surface>logoSurf = ImageSurface::create(logoBuffer,Surface::Format::ARGB32,mScreenWidth,mScreenHeight,pitch);
        RefPtr<Cairo::Context>logoContext=Cairo::Context::create(logoSurf);
        showLogo(logoContext.get(),img);
        GFXBlit(mPrimarySurface,nullptr,logoSurface,nullptr,nullptr);
        GFXFlip(mPrimarySurface); /*batched-present backends ship at the flip*/
        GFXDestroySurface(logoSurface);
    }else{
        showLogo(mPrimaryContext,img);
    }

    mLastComposeTime = SystemClock::uptimeMillis();
    mComposing = 0;
    mQuitFlag  = false;

#if COMPOSE_ASYNC
    std::thread t([this](){doCompose();});
    t.detach();
#endif
    return 0;
}

GraphDevice::~GraphDevice(){
    mQuitFlag = true;
#if COMPOSE_ASYNC
    mCV.notify_all();
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
#endif
    /* The resident veil animator (see animateDimVeil): ~ValueAnimator
     * detaches it from the AnimationHandler itself, so a fade still
     * running at exit (dismiss-then-quit inside the 200ms) tears down
     * safely — nothing else owns it. */
    delete mDimAnimator;
    mDimAnimator = nullptr;
    delete mPrimaryContext;
    GFXDestroySurface(mPrimarySurface);
    LOGD("%p Destroied",this);
}

void GraphDevice::showLogo(Cairo::Context*context,Cairo::RefPtr<Cairo::ImageSurface> img){
    TextExtents te;
    const std::string copyRight("Powered by cdroid.");
    Cairo::Matrix matrix = Cairo::identity_matrix();
    Rect rc={0,0,mScreenWidth,mScreenHeight};
    switch(mRotation){
    case Display::ROTATION_0:break;
    case Display::ROTATION_90:
       matrix.rotate(-M_PI/2);
       matrix.translate(-mScreenHeight,0);
       context->transform(matrix);
       rc.set(0,0,mScreenHeight,mScreenWidth);
       break;
    case Display::ROTATION_180:
       matrix.translate(mScreenWidth,mScreenHeight);
       matrix.scale(-1,-1);
       context->transform(matrix);
       break;
    case Display::ROTATION_270:
       matrix.translate(mScreenWidth,0);
       matrix.rotate(M_PI/2);
       context->transform(matrix);
       rc.set(0,0,mScreenHeight,mScreenWidth);
       break;
    }
    context->save();
    if(img){
        context->set_source(img,0,0);
        context->paint();
    }
    context->set_font_size(20);
    context->get_text_extents(copyRight,te);
    auto pat= Cairo::LinearGradient::create(rc.width-te.x_advance*1.2,0,rc.width,0);
    pat->add_color_stop_rgb(0, .2, .2, 0); //yellow
    pat->add_color_stop_rgb(0.618, 1.0, 1.0, 1.);//orange
    pat->add_color_stop_rgb(1, .1, .1, .1); 
    context->set_source(pat);
    context->move_to(rc.width-te.x_advance-32,rc.height+te.y_bearing-8);
    context->show_text(copyRight);
    context->fill();
    context->restore();
}

GFXHANDLE GraphDevice::getPrimarySurface()const{
    return mPrimarySurface;
}

bool GraphDevice::trackFPS(Canvas& canvas) {
    /* Frame-rate banner, AOSP-referenced: SurfaceFlinger's RK_FPS counter
     * (android_12 SurfaceFlinger.cpp debugShowFPS) reports
     * fps = dCount * 1s / dt over a monotonic (systemTime) window, counting
     * compositions — one per vsync there, regardless of which layer updated.
     * CDROID has no vsync: the composition-opportunity quantum is the
     * Choreographer doFrame, so count doFrames. The old per-compose count was
     * gated on the TOP window having damage (transition/ghost/non-top-window
     * animations never counted a frame) and diluted by idle time inside the
     * window; uptimeMillis replaces the wall clock so NTP jumps cannot skew it. */
    const int64_t nowTime = SystemClock::uptimeMillis();
    const uint64_t seq = Choreographer::getInstance().getFrameSequence();
    bool textUpdated = false;
#define FPS_CHECKTIME 500    /* report window; SF's RK_FPS uses ms2ns(500) */
#define FPS_IDLE_GAP  250
    if (mFpsStartTime == 0 || (nowTime - mFpsPrevTime) > FPS_IDLE_GAP) {
        /* first sample, or an idle break (no composes for >250ms — the
         * pipeline went quiet): restart the window so idle time cannot
         * dilute the reported rate */
        mFpsStartTime = mFpsPrevTime = nowTime;
        mFpsStartSeq = seq;
    } else if ((nowTime - mFpsStartTime) >= FPS_CHECKTIME) {
        char buffer[64];
        const float fps = (float)(seq - mFpsStartSeq) * 1000.f   /* per-SECOND scale:
                        the window is 500ms, the rate must stay per 1s */
                        / (nowTime - mFpsStartTime);
#if HAVE_MALLINFO2
        struct mallinfo2 mi = mallinfo2();
        sprintf(buffer,"%.2ffps,%ldK",fps,long(mi.uordblks>>10));
#elif HAVE_MALLINFO
        struct mallinfo mi = mallinfo();
        sprintf(buffer,"%.2ffps,%ldK",fps,long(mi.uordblks>>10));
#else
        sprintf(buffer,"%.2ffps",fps);
#endif
        mFpsStartTime = nowTime;
        mFpsStartSeq = seq;
       	mFPSText = buffer;
        textUpdated = true;
    }
    mFpsPrevTime = nowTime;
    /* Draw + present only when the text changed (once per FPS_CHECKTIME):
     * between updates the banner pixels persist — in the top window's canvas
     * (the persistence store) and on backends that carry the front buffer
     * over (x11 pixmap, memcpy-on-flip FB) — so a per-frame re-blit ships
     * unchanged pixels for nothing. */
    if (!textUpdated) return false;
    canvas.save();
    canvas.set_source_rgb(.02,.02,.02);
    canvas.rectangle(0,0,mRectBanner.width,mRectBanner.height);
    canvas.fill();
    canvas.set_source_rgb(1,1,1);
    canvas.set_font_size(22);
    canvas.move_to(10,8);
    canvas.draw_text(mRectBanner,mFPSText,Gravity::CENTER);
    canvas.restore();
    return true;
}

void GraphDevice::getScreenSize(int &w,int&h)const{
    w = mScreenWidth;
    h = mScreenHeight;
}

int GraphDevice::getScreenWidth()const{
    return mScreenWidth;
}

int GraphDevice::getScreenHeight()const{
    return mScreenHeight;
}

void GraphDevice::flip(){
    mPendingCompose++;
}

bool GraphDevice::needCompose()const{
    return mPendingCompose && mComposing;
}

Canvas*GraphDevice::getPrimaryContext(){
    return mPrimaryContext;
}

GraphDevice& GraphDevice::showFPS(bool value){
    mShowFPS = value;
    return *this;
}

void GraphDevice::doCompose(){
    LOGD("%d concurrent threads are supported",std::thread::hardware_concurrency());
    while(!mQuitFlag){
        std::unique_lock<std::mutex>lock(mMutex);
        mCV.wait(lock);
        composeSurfaces();
        mComposing = 0;
    }
    LOGD("ComposeThread exit");
}

void GraphDevice::requestCompose(){
#if COMPOSE_ASYNC
    std::unique_lock<std::mutex> lock(mMutex);
    mCV.notify_all();
#else
    /* Sync builds: coalesce to ONE compose per looper drain. The heavy
     * per-tick callers (Window::setAlpha / setSurfaceTranslation, each a
     * full-screen pixman composite) composed inline per animator tick
     * since 08c07ca86 — the looper then ran due messages for 0.4s+
     * without re-entering epoll, starving every Looper::addFd delivery
     * (bisection 2026-09-28: first-pump alarm latency stepped 163ms ->
     * 412ms at exactly that commit). Posting the compose instead yields
     * one composite per drain, and the posted runnable always runs (any
     * poll drains it), so the sync-mode "flip() pumps nothing" freeze
     * that commit worked around cannot return. Main-thread callers. */
    if (mComposePosted) return;
    mComposePosted = true;
    static Handler sComposeHop(Looper::getMainLooper());
    /* postDelayed(1), not post: a due-now compose runs inside the SAME
     * drain as the animator ticks that requested it, and a due-now tick
     * chain keeps that drain (and its interleaved composites) alive for
     * the animation's whole duration. One tick of delay pushes every
     * composite into the NEXT drain, so the current drain always ends and
     * the looper re-enters epoll between composites. */
    sComposeHop.postDelayed([this](){
        mComposePosted = false;
        composeSurfaces();
    }, 1);
#endif
}

void GraphDevice::lock(){
    mMutex.lock();
}

void GraphDevice::unlock(){
    mMutex.unlock();
}

/* Map an occluder's scaled frame rect into this window's VIEW space by
 * inverting the scale. scaledFrameRect() applies scale/translation only —
 * NEVER rotation: rotation is a uniform bijection every window gets at the
 * final blit, so view-space overlap IS screen overlap and no inverse
 * rotation belongs here. Round IN on every edge: an occluder that errs
 * large over-subtracts visible pixels.
 * NB the sx/sy here only see COMPOSE-pinned window scale (wsx/wsy forced
 * to 1 under rotation); the node-level scale is not pinned, but its error
 * direction under-subtracts (a smaller occluder), which is harmless. */
static RectangleInt screenRectToView(const Rect& occ, const Rect& screenRect, const Rect& frame) {
    const float sx = screenRect.width  > 0 ? (float)frame.width  / screenRect.width  : 1.f;
    const float sy = screenRect.height > 0 ? (float)frame.height / screenRect.height : 1.f;
    const int x0 = (int)std::ceil (( occ.left               - screenRect.left) * sx);
    const int y0 = (int)std::ceil (( occ.top                - screenRect.top ) * sy);
    const int x1 = (int)std::floor(((occ.left + occ.width ) - screenRect.left) * sx);
    const int y1 = (int)std::floor(((occ.top  + occ.height) - screenRect.top ) * sy);
    return RectangleInt{x0, y0, std::max(0, x1 - x0), std::max(0, y1 - y0)};
}

void GraphDevice::damageBackdrop(const Rect& grc) {
    if (grc.width <= 0 || grc.height <= 0) return;
    if (!mBackdropDamage) mBackdropDamage = Cairo::Region::create();
    mBackdropDamage->do_union((Cairo::RectangleInt&)grc);
    requestCompose();
}

/* Coordinate spaces of the compositor (the source of every rotation bug
 * in this file — keep them straight):
 *   VIEW space    the logical screen (VW x VH; VW/VH are the physical
 *                 screen's swapped under 90/270). Window frames, WM
 *                 damage rects, ghost bounds/lastRect live here.
 *   PRIMARY space the physical screen (mScreenWidth x mScreenHeight) —
 *                 the primary buffer, every GFXFillRect / veil rect.
 * rotateRectInWindow maps a window-LOCAL rect of the window `rcw` (view
 * space) into PRIMARY space but returns it split: rd window-local (in
 * the rotated frame) + the rotated origin through dx/dy. This helper
 * folds the two back together for ANY view rect: the rect is taken
 * relative to the whole view screen, which acts as the "window". */
Rect GraphDevice::viewToPrimary(const Rect& v, int rotation) {
    switch (rotation) {
    case Display::ROTATION_90:
        /* View (VW x VH) -> primary (VH x VW): X = y, Y = VW - x - w */
        return Rect::Make(v.top, mScreenHeight - v.left - v.width, v.height, v.width);
    case Display::ROTATION_180:
        return Rect::Make(mScreenWidth - v.left - v.width,
                          mScreenHeight - v.top - v.height, v.width, v.height);
    case Display::ROTATION_270:
        /* X = VH - y - h, Y = x */
        return Rect::Make(mScreenWidth - v.top - v.height, v.left, v.height, v.width);
    default:
        return v;
    }
}

/* A window's frame -> its footprint in PRIMARY (rotated screen) space,
 * including the compose-time translation. */
Rect GraphDevice::windowFootprint(const Rect& frame, Window* w, int rotation) {
    Rect wb = frame;
    wb.offset((int)lroundf(w->getTranslationX()), (int)lroundf(w->getTranslationY()));
    return viewToPrimary(wb, rotation);
}

/* Clamp a fill rect to the primary's bounds — pixman/GFXFillRect do no
 * bounds checking, and an off-screen-placed window (legal in AOSP) feeds
 * the compositor rects past the edge (a dialog at x=1280+ on a 1280-wide
 * screen crashed sse2_fill writing past the buffer). Returns false when
 * the rect is entirely outside. */
static bool clampRectToScreen(RectangleInt& r, int sw, int sh) {
    const int x1 = r.x < 0 ? 0 : r.x;
    const int y1 = r.y < 0 ? 0 : r.y;
    const int x2 = ((int)r.x + (int)r.width > sw) ? sw : ((int)r.x + (int)r.width);
    const int y2 = ((int)r.y + (int)r.height > sh) ? sh : ((int)r.y + (int)r.height);
    if (x2 <= x1 || y2 <= y1) return false;
    r.x = x1; r.y = y1;
    r.width = x2 - x1; r.height = y2 - y1;
    return true;
}

/* Union of the PRIMARY-space footprints of the visible windows in
 * [begin, end) into `out` (an EMPTY region the caller owns). The ONE
 * definition of "what do these windows cover on screen": the veil
 * coverage, the backdrop-damage mask, the ghost sweep mask and the two
 * fade-path backdrop masks all used to hand-roll it, and three of the
 * five copies had dropped the rotated origin (a bare `lb = rd`). */
void GraphDevice::unionFootprints(const std::vector<Window*>& wins,
        const std::vector<Rect>& bounds, int begin, int end, int rotation,
        const Cairo::RefPtr<Cairo::Region>& out) {
    for (int j = begin; j < end && j < (int)wins.size(); j++) {
        if (wins[j]->getVisibility() != View::VISIBLE) continue;
        const Rect fp = windowFootprint(bounds[j], wins[j], rotation);
        if (fp.width > 0 && fp.height > 0)
            out->do_union((const Cairo::RectangleInt&)fp);
    }
}

/* Clear a PRIMARY-space region to the opaque empty backdrop, each rect
 * clamped to the screen (GFXFillRect does no bounds checking). Returns
 * whether anything was painted. */
bool GraphDevice::fillBackdrop(const Cairo::RefPtr<Cairo::Region>& rgn) {
    bool any = false;
    for (int j = 0; j < rgn->get_num_rectangles(); j++) {
        RectangleInt cr = rgn->get_rectangle(j);
        if (!clampRectToScreen(cr, mScreenWidth, mScreenHeight)) continue;
        const GFXRect cz = { cr.x, cr.y, (uint32_t)cr.width, (uint32_t)cr.height };
        GFXFillRect(mPrimarySurface, &cz, 0xFF000000u, GOP_SRC_COPY);
        any = true;
    }
    return any;
}

void GraphDevice::dimVeilRect(int x, int y, int w, int h, float veil) {
    if (veil <= 0.001f || w <= 0 || h <= 0) return;
    {
        RectangleInt r = { x, y, w, h };
        if (!clampRectToScreen(r, mScreenWidth, mScreenHeight)) return;
        x = r.x; y = r.y; w = r.width; h = r.height;
    }
    /* Two-tier veil (the 1x1 NEAREST-stretch tier retired: NEAREST is not
     * reliable on vendor GEs, and 1x1 sources hit minimum-rect hardware
     * constraints). Tier 1 — the blended constant fill; the alpha byte IS
     * the veil. */
    if (mPrimarySurface != nullptr) {
        const GFXRect d = { x, y, (uint32_t)w, (uint32_t)h };
        const uint32_t dimColor = ((uint32_t)(veil * 255.f + 0.5f) << 24);
        if (GFXFillRect(mPrimarySurface, &d, dimColor, GOP_SRC_OVER) == E_OK)
            return;
    }
    /* Tier 2 — fill-rejecting backends (plain fb and friends): the cairo
     * veil straight on the primary buffer — correct wherever the buffer IS
     * the presentation target. */
    mPrimaryContext->save();
    mPrimaryContext->reset_clip();
    mPrimaryContext->rectangle(x, y, w, h);
    mPrimaryContext->clip();
    mPrimaryContext->set_source_rgba(0, 0, 0, veil);
    mPrimaryContext->set_operator(Cairo::Context::Operator::OVER);
    mPrimaryContext->fill();
    mPrimaryContext->restore();
}

void GraphDevice::animateDimVeil(float from, float to) {
    /* Cancel-and-continue: the veil is ONE compositor-wide layer (AOSP's
     * per-task DimLayer), so a new edge during a running fade restarts
     * from the CURRENT alpha (dialog B popping mid-fade-out continues
     * 0.3 -> 0.6, no flash to 0). ONE animator lives for the device's
     * lifetime and is re-targeted here (no per-fade allocation, and no
     * "posted self-delete dropped by a quitting looper" leak when the app
     * exits mid-fade); ~GraphDevice deletes it — ~ValueAnimator detaches
     * itself from the AnimationHandler, so a running fade tears down
     * safely. */
    if (mDimAnimator == nullptr) {
        mDimAnimator = ValueAnimator::ofFloat(std::vector<float>{0.f, 0.f});
        mDimAnimator->setDuration(200);   /* the DimLayer ride-along length */
        /* The listeners read the endpoints from MEMBERS, never from
         * captures: the animator outlives every fade. mDimFadeLive gates
         * the end callback — cancel() fires it synchronously, and during
         * a retarget it must not stamp the OLD target over the new
         * starting alpha. */
        Animator::AnimatorListener end;
        end.onAnimationEnd = [this](Animator&, bool) {
            if (mDimFadeLive) {
                mDimVeil = mDimVeilTo;
                mDimFadeLive = false;
            }
        };
        mDimAnimator->addListener(end);
        mDimAnimator->addUpdateListener([this](ValueAnimator& a) {
            const float f = a.getAnimatedFraction();
            mDimVeil = mDimVeilFrom + (mDimVeilTo - mDimVeilFrom) * f;
            /* Fade machinery on a damage-driven compositor: repaint the
             * windows fresh every tick, then re-veil at this tick's alpha.
             * NO mDimApplied reset here: while the seat is translucent
             * (its own enter fade) the host re-blits under it, dimAccum
             * covers the seat footprint and veils it fresh; once opaque,
             * dimAccum excludes it and the applied guard keeps the ring at
             * its last veil. A wholesale reset re-veiled that stale ring
             * every tick — the double-dim band around dialogs (0.4^2). */
            WindowManager::getInstance().enumWindows([this](Window* w) {
                if (w->mVisibleRgn) w->mPendingRgn->do_union(w->mVisibleRgn);
                return true;
            });
            requestCompose();
        });
    }
    mDimFadeLive = false;             /* silence the cancelled fade's end */
    if (mDimAnimator->isStarted()) mDimAnimator->cancel();
    mDimVeil = from;
    if (from == to) return;
    mDimVeilFrom = from;
    mDimVeilTo = to;
    mDimAnimator->setFloatValues(std::vector<float>{from, to});
    mDimFadeLive = true;
    mDimAnimator->start();
}

void GraphDevice::computeVisibleRegion(std::vector<Window*>&windows){
    /* The visible region lives in the window's VIEW space — mPendingRgn
     * producers (getCanvas invalidations, setAlpha, WM damage) and compose's
     * rotateRectInWindow inputs are all view-space; only the canvas surface
     * is axis-swapped under 90/270, and that is a different space. */
    for (auto w=windows.begin() ;w!=windows.end();w++){
        if((*w)->getVisibility()!=View::VISIBLE||(*w)->isAttachedToWindow()==false)continue;
        /* Seed the view extent (0,0,w,h), NOT the screen-absolute frame: an
         * off-origin window (centered dialog) would intersect view-space
         * pending damage to EMPTY and compose zero rects. */
        RectangleInt fullView = {0, 0, (int)(*w)->getWidth(), (int)(*w)->getHeight()};
        /* Recompute IN PLACE in the window's own region: one allocation
         * per window for the process lifetime instead of one per window
         * per pass (the idle pass paid N of these). Safe because
         * mVisibleRgn is only ever READ as "the last compose's snapshot"
         * — no caller keeps a RefPtr copy of an earlier frame. */
        RefPtr<Cairo::Region>newrgn = (*w)->mVisibleRgn;
        if (!newrgn) {
            newrgn = Cairo::Region::create();
            (*w)->mVisibleRgn = newrgn;
        } else if (!newrgn->empty()) {
            newrgn->subtract(newrgn);
        }
        newrgn->do_union(fullView);

        for(auto w1=w+1;w1!=windows.end();w1++){
            if((*w1)->getVisibility()!=View::VISIBLE)continue;
            if((*w1)->getAlpha() < 1.0f)continue;   /* translucent surfaces do not occlude */
            newrgn->subtract(screenRectToView((*w1)->scaledFrameRect(),
                    (*w)->scaledFrameRect(), (*w)->mWindowFrame));
        }
    }
}

void GraphDevice::rotateRectInWindow(const Rect&rcw,const Rect&rs,Rect&rd,int&dx,int&dy,int rotation){
    const int ox = dx;
    const int oy = dy;
    // Initialize rd from source rect to ensure fields are defined.
    rd = rs;
    switch(rotation){
    case Display::ROTATION_0 :
        // No change
        break;
    case Display::ROTATION_90:
        dx = oy;
        /* Origin formulas use the WINDOW dims (rcw), never the sub-rect's:
         * rs == rcw-sized for whole-window callers, but the ghost exit
         * animation feeds scaled SUB-rects — with rs here the origin slid
         * by (rcw-rs) and later frames painted OUTSIDE the window's
         * rotated footprint (removeGhost's damageRegion then never
         * repainted that spill: the rotated-text residue on popup
         * dismissals). */
        dy = mScreenHeight - ox - rcw.width;
        rd.width  = rs.height;
        rd.height = rs.width;
        rd.left = rs.top;
        rd.top = rcw.width - rs.left - rs.width;
        break;
    case Display::ROTATION_180:
        dx = mScreenWidth - ox - rcw.width;
        dy = mScreenHeight - oy - rcw.height;
        rd.left = rcw.width - rs.left - rs.width;
        rd.top = rcw.height - rs.top - rs.height;
        break;
    case Display::ROTATION_270:
        dy = ox;
        dx = mScreenWidth - oy - rcw.height;
        rd.width = rs.height;
        rd.height= rs.width;
        rd.left = rcw.height - rs.top - rs.height;
        rd.top = rs.left;
        break;
    }
}

/* Translucent windows above a freshly-composited window must re-composite
 * over its new pixels (they do not occlude — computeVisibleRegion). Doing
 * this at the CONSUMPTION point catches every producer at once: content
 * invalidations (getCanvas fills pending directly), fades, and WM damage —
 * producer-side propagation kept missing paths. Gated on a non-empty
 * (last-compose) visible region; strictly upward, so it terminates.
 * A GraphDevice member (not a free function) for the Window friend access. */
void GraphDevice::propagateToTranslucentAbove(std::vector<Window*>& wins, size_t i,
        const Cairo::RefPtr<Cairo::Region>& rgn, const Rect& rcw) {
    for (size_t j = i + 1; j < wins.size(); j++) {
        Window* t = wins[j];
        if (t->getVisibility() != View::VISIBLE) continue;
        if (t->getAlpha() >= 1.0f) continue;
        if (t->mVisibleRgn && t->mVisibleRgn->empty()) continue;
        for (int k = 0; k < rgn->get_num_rectangles(); k++) {
            const RectangleInt rc = rgn->get_rectangle(k);
            WindowManager::getInstance().damageWindow(t,
                    Rect::Make(rcw.left + rc.x, rcw.top + rc.y, rc.width, rc.height));
        }
    }
}

/* Clip a blit to the destination surface: when a window slides in from
 * off-screen, the dstrect extends past the screen bounds. Reduce BOTH
 * rects proportionally (src and dst by the same fraction), preserving the
 * scale ratio, so backends always receive valid in-bounds rects — one
 * place instead of per-chip clamping. Returns false if fully off-screen. */
static bool clipBlitToSurface(GFXRect& dst, GFXRect& src, int surfW, int surfH) {
    /* All arithmetic in signed ints — dst.w/h are uint32_t and the naive
     * subtraction wraps to a huge positive on fully-offscreen (crash). */
    int dW = (int)dst.w, dH = (int)dst.h;
    int sW = (int)src.w, sH = (int)src.h;
    const int clipL = std::max(0, -dst.x);
    const int clipT = std::max(0, -dst.y);
    const int clipR = std::max(0, dst.x + dW - surfW);
    const int clipB = std::max(0, dst.y + dH - surfH);
    if (clipL + clipR >= dW || clipT + clipB >= dH) return false;   /* fully off */
    if (dW <= 0 || dH <= 0) return false;
    const double fx = (double)sW / dW;
    const double fy = (double)sH / dH;
    if (clipL > 0) { dst.x = 0; dW -= clipL; src.x += (int)(clipL * fx); sW -= (int)(clipL * fx); }
    if (clipT > 0) { dst.y = 0; dH -= clipT; src.y += (int)(clipT * fy); sH -= (int)(clipT * fy); }
    if (clipR > 0) { dW -= clipR; sW -= (int)(clipR * fx); }
    if (clipB > 0) { dH -= clipB; sH -= (int)(clipB * fy); }
    dst.w = (uint32_t)std::max(0, dW);
    dst.h = (uint32_t)std::max(0, dH);
    src.w = (uint32_t)std::max(0, sW);
    src.h = (uint32_t)std::max(0, sH);
    return dW > 0 && dH > 0;
}

void GraphDevice::composeSurfaces(){
    const int rotation = WindowManager::getInstance().getDefaultDisplay().getRotation();
    mComposeBounds.clear();
    mComposeWins.clear();
    mComposeSurfaces.clear();
    // [this] (8B) rides std::function's small-buffer; the old [&v1,&v2,&v3]
    // capture (24B) boxed a heap closure every compose pass.
    WindowManager::getInstance().enumWindows([this](Window*w){
        if( (w->getVisibility()==View::VISIBLE) && w->mAttachInfo && w->mAttachInfo->mCanvas){
            mComposeSurfaces.push_back(w->mAttachInfo->mCanvas);
            mComposeBounds.push_back(w->mWindowFrame);
            mComposeWins.push_back(w);
            return true;
        }
        return false;
    });
    auto& wSurfaces = mComposeSurfaces;
    auto& wBounds   = mComposeBounds;
    auto& wins      = mComposeWins;
    /* FLAG_DIM_BEHIND (AOSP WindowManager.LayoutParams:1690): the first
     * dimming window in layer order is the DimLayer seat — everything below
     * it dims before it blits (PhoneWindow seeds the flag when
     * ?android:backgroundDimEnabled resolves true; the attr's default IS
     * windowIsFloating, so dialogs dim unless the theme opts out).
     * Show/dismiss edges change every pixel behind the seat: expand every
     * pending region to its full visible region so one pass recomposes —
     * the compositor-side counterpart of AOSP's DimLayer show/hide
     * invalidating the task area. */
    int dimIdx = -1;
    float dimAmount = 0.f;
    for (size_t d = 0; d < wins.size(); d++) {
        if ((wins[d]->getAttributes().flags
                    & WindowManager::LayoutParams::FLAG_DIM_BEHIND) != 0) {
            dimIdx = (int)d;
            dimAmount = wins[d]->getAttributes().dimAmount;
            break;
        }
    }
    computeVisibleRegion(wins);
    if ((dimIdx >= 0) != mDimComposing) {
        LOGD("compose: dim seat %s (idx=%d amount=%.2f) -> full recompose",
             dimIdx >= 0 ? "UP" : "DOWN", dimIdx, dimAmount);
        for (auto* w : wins) w->mPendingRgn->do_union(w->mVisibleRgn);
        mDimComposing = (dimIdx >= 0);
        /* Edge reset (see mDimApplied): the expansion above repaints every
         * below-seat pixel undimmed, so nothing stays "already dimmed". */
        if (!mDimApplied) mDimApplied = Cairo::Region::create();
        mDimApplied->subtract(mDimApplied);
        /* AOSP DimLayer rides the window animation: fade the veil in/out
         * (cancel-and-continue, see animateDimVeil). */
        /* Unconditional: a fade still running from the opposite edge is
         * taken over here (cancel-and-continue inside). */
        animateDimVeil(mDimVeil, dimIdx >= 0 ? dimAmount : 0.f);
    } else if (dimIdx >= 0 && mDimFadeLive && mDimVeilTo != dimAmount) {
        /* Seat RETARGET with no boolean edge: the lower of two dim dialogs
         * dismissed leaving the upper one (a different dimAmount) up, or a
         * live setAttributes(dimAmount). AOSP re-reads the amount every
         * frame (WindowState.applyDims); the veil glides to the new target
         * from its current alpha instead of keeping the stale one. */
        animateDimVeil(mDimVeil, dimAmount);
    }
    /* Below-seat damage accumulator — member scratch, lazily materialized
     * and cleared where the veil coverage refreshes (dim-less passes never
     * touch it). */
    Cairo::RefPtr<Cairo::Region>& dimAccum = mDimAccum;
    /* The veil only ever covers BELOW-seat window content (AOSP's DimLayer
     * dims the task's layers beneath the window). Where no window sits
     * beneath — a single-window dialog app — the veil must NOT paint: 0.6
     * black OVER an empty (transparent) backdrop leaves premultiplied
     * black, and the 24-bit present drops the alpha — an opaque black
     * band framing the dialog (the screen's untouched backdrop shows the
     * X background instead, so the band reads as a foreign slab).
     * footprints are PRIMARY-space (rotation + translation applied —
     * windowFootprint): this one set feeds every veil consumer, so there
     * is no view-space/primary-space mixing and no separate rotated
     * target. It lives in the member mDimCoverage and is refreshed ONLY
     * while the seat is up: once the seat is gone the last coverage
     * stays, and the departing veil fades out exactly that area — the
     * windows that were below the seat, never the layers above it. */
    Cairo::RefPtr<Cairo::Region>& veilCoverage = mDimCoverage;
    if (dimIdx >= 0) {
        if (!dimAccum) dimAccum = Cairo::Region::create();
        else if (!dimAccum->empty()) dimAccum->subtract(dimAccum);
        if (!veilCoverage) veilCoverage = Cairo::Region::create();
        else veilCoverage->subtract(veilCoverage);
        unionFootprints(wins, wBounds, 0, dimIdx, rotation, veilCoverage);
        if (rotation != Display::ROTATION_0 && dimIdx > 0) {
            /* Rotated frames can leave the screen (a translated host);
             * clip to the primary. */
            /* Same rectangle every pass — member scratch, built once. */
            if (!mFullRgn) {
                RectangleInt full = { 0, 0, mScreenWidth, mScreenHeight };
                mFullRgn = Cairo::Region::create(full);
            }
            veilCoverage->intersect(mFullRgn);
        }
    }
    int commitedRects = 0;
    mPrimaryContext->set_operator(Cairo::Context::Operator::SOURCE);
    /* Birth fill (see mBackdropBirthPending): establish the opaque-black
     * empty backdrop at the TOP of the FIRST content pass — windows
     * composite over it within this same pass and the flip ships both,
     * so a black-only frame never reaches the screen (an init-time fill
     * rode a WM refresh ahead of the first content: 4 standalone black
     * frames at startup). Also defines the pixmap beneath windows with
     * transparent insets (the sparse-layout patchwork fix). */
    if (mBackdropBirthPending && !wins.empty() && mPrimarySurface != nullptr) {
        mBackdropBirthPending = false;
        GFXRect birth = { 0, 0, (uint32_t)mScreenWidth, (uint32_t)mScreenHeight };
        GFXFillRect(mPrimarySurface, &birth, 0xFF000000u, GOP_SRC_COPY);
        commitedRects++;
    }
    /* Backdrop damage (see damageBackdrop): clear the vacated rects no
     * window claims, BENEATH everything — the window blits below run
     * after and repaint their own freshly-damaged parts over it. The
     * damage arrives in VIEW space (same rects WindowManager hands to
     * damageWindow); map it to PRIMARY here, at the one consumption
     * point, so every producer is covered. */
    if (mBackdropDamage && !mBackdropDamage->empty() && mPrimarySurface != nullptr) {
        /* Member scratches reset in place (see header) — the branch runs at
         * most once per pass; unionFootprints wants an EMPTY region. */
        if (!mBackdropCovered) mBackdropCovered = Cairo::Region::create();
        else if (!mBackdropCovered->empty()) mBackdropCovered->subtract(mBackdropCovered);
        Cairo::RefPtr<Cairo::Region>& covered = mBackdropCovered;
        unionFootprints(wins, wBounds, 0, (int)wins.size(), rotation, covered);
        if (!mBackdropVacated) mBackdropVacated = Cairo::Region::create();
        else if (!mBackdropVacated->empty()) mBackdropVacated->subtract(mBackdropVacated);
        Cairo::RefPtr<Cairo::Region>& vacated = mBackdropVacated;
        for (int j = 0; j < mBackdropDamage->get_num_rectangles(); j++) {
            const RectangleInt vr = mBackdropDamage->get_rectangle(j);
            const Rect fp = viewToPrimary(
                    Rect::Make(vr.x, vr.y, (int)vr.width, (int)vr.height), rotation);
            if (fp.width > 0 && fp.height > 0)
                vacated->do_union((Cairo::RectangleInt&)fp);
        }
        mBackdropDamage->subtract(mBackdropDamage);
        vacated->subtract(covered);
        if (fillBackdrop(vacated)) commitedRects++;
    }
    /* AOSP z-policy for the compose tail: exit-animation ghosts and the
     * departing dim veil are task-layer animation surfaces — on Android they
     * stay BELOW system decor (status bar, IME) for their whole life (the
     * code's own DimLayer/exit-surface notes). This pass used to paint both
     * AFTER every window, which is correct only while no system-layer window
     * sits above an exiting one — the harness's status-bar pane broke that
     * assumption (a fading ghost blitted straight over it). Split the window
     * loop at the first system-layer window (ascending layer order —
     * everything from there up is system decor): app-layer windows, then the
     * tail animations, then system decor on top. No registered frame / no
     * pane: the split is still exact AOSP (IME, toasts, alerts), and with
     * zero system windows it degenerates to the historical order. */
    int sysIdx = (int)wins.size();
    for (int i = 0; i < (int)wins.size(); i++) {
        if (wins[i]->window_type >= Window::TYPE_SYSTEM_WINDOW) { sysIdx = i; break; }
    }
    for(int i = 0;i < wSurfaces.size();i++){
        Rect rcw = wBounds[i];
        // Compose-time visual translation (the SLIDE activity transition's only output —
        // CDROID's SurfaceControl::setPosition): blit the surface at the translated position
        // while the window's real frame stays at rest, so a11y/input/WMS see the resting
        // geometry mid-animation (AOSP semantics). rcw stays INTEGRAL (region/damage
        // consumers, the GFXBlit fast path); the cairo fade path below blits at the
        // exact double blitX/blitY — sub-pixel motion is what the int rounding used
        // to quantize into the dialog "jitter".
        rcw.left += (int)lroundf(wins[i]->getTranslationX());
        rcw.top  += (int)lroundf(wins[i]->getTranslationY());
        const double blitX = wBounds[i].left   + wins[i]->getTranslationX();
        const double blitY = wBounds[i].top    + wins[i]->getTranslationY();
        /* Compose-only window SCALE (RenderNode scaleX/Y about the frame
         * center): the blit target is the center-anchored scaled rect.
         * Rotation is explicitly out of scope (per the chip survey - the
         * targets cannot rotate well anyway), so frame space == buffer
         * space and the scale basis needs no dual-space math. */
        float wsx = wins[i]->getScaleX(), wsy = wins[i]->getScaleY();
        /* rotation != 0: screen-space vs buffer-space scale basis
         * (896f5185b family, third hit) — degrade to 1:1 until the
         * dual-space math lands; 1:1 is safe. */
        if (rotation != 0) { wsx = 1.f; wsy = 1.f; }
        const bool scaled = (wsx != 1.f || wsy != 1.f);
        int dstW = rcw.width, dstH = rcw.height;
        double sBlitX = blitX, sBlitY = blitY;
        if (scaled) {
            dstW = (int)lroundf(rcw.width * wsx);
            dstH = (int)lroundf(rcw.height * wsy);
            if (dstW < 1) dstW = 1;   /* a scale-down frame may round to 0 */
            if (dstH < 1) dstH = 1;
            sBlitX = blitX + (rcw.width  - dstW) * 0.5;
            sBlitY = blitY + (rcw.height - dstH) * 0.5;
        }
        /* COPY for opaque windows DISABLED: the transparent birth fill
         * (0x00000000) in un-drawn surface areas (FPS banner zone, margins)
         * gets stamped as black by COPY (no blend). Re-enable when the birth
         * fill is type-aware (opaque windows get an opaque fill). */
        const GFXBlitOpt* winOpt = nullptr;   /* always OVER for now */
        GFXHANDLE hdlSurface = wSurfaces[i]->mHandle;
        /* Case 12-2 (gdb 11-14): mid-resize race — Window::resize updates the
         * frame to the NEW size before it swaps the canvas, so one compose can
         * see a frame taller/wider than the surface buffer. An unclamped read
         * walked past the buffer in the backend (xrRectHash OOB, deskclock
         * @4h). Every rect below is clamped to what the surface actually
         * holds; the frame after the canvas swap restores the full size. */
        uint32_t surfW = 0, surfH = 0;
        const bool surfKnown = (hdlSurface != nullptr)
                && GFXGetSurfaceInfo(hdlSurface, &surfW, &surfH, nullptr) == 0
                && surfW > 0 && surfH > 0;
        Cairo::RefPtr<Cairo::Region> rgn = wins[i]->mPendingRgn;
        if(rgn->empty() && i != dimIdx)continue;
        rgn->intersect(wins[i]->mVisibleRgn);/*it is already empty*/
        if (i == dimIdx) {
            /* The DimLayer fill: uniform black at mDimVeil over everything
             * composited so far, before this window blits on top. Windows
             * ABOVE the seat never dim (they blit later).
             * fillRgn = dimAccum ∪ (veilCoverage − dimAccum − mDimApplied):
             *   - dimAccum: pixels the below-seat windows re-blitted THIS
             *     pass — fresh, undimmed, always veiled (whatever the
             *     applied guard says);
             *   - the rest of the veil coverage that carries no veil yet
             *     (first show before the fade's ticks land, a seat whose
             *     coverage grew) is veiled once;
             *   - already-veiled static pixels are skipped — re-dimming
             *     them compounds 0.6^n. One formula for every rotation:
             *     veilCoverage is primary-space, so no view-space seat
             *     rect and no separate rotated target.
             * Rides GFXFillRect(GOP_SRC_OVER) — the blended constant fill
             * (server-side on xlib/XRender, GE-native on G2D/TDE2/DirectFB)
             * — NOT a bare mPrimaryContext cairo fill: on xlib, cairo draws
             * land in the client-side XImage while presentation ships the
             * server-side pixmap — only GFXFillRect/GFXBlit writes ever
             * reach the screen. Backends without a blending fill reject it
             * (E_ERROR) and dimVeilRect falls to its cairo fallback on the
             * primary buffer (correct wherever the buffer IS the
             * presentation target). */
            if (mPrimarySurface != nullptr) {
                if (!mDimApplied) mDimApplied = Cairo::Region::create();
                /* Member scratches rebuilt in place (the copy() pair cost a
                 * Region alloc per dim pass; dimAccum/veilCoverage stay live
                 * alongside, so no scratch can be shared). Same content as
                 * before: fillRgn = dimAccum, fresh = veilCoverage, then the
                 * original subtract/union steps. */
                if (!mDimFillRgn) mDimFillRgn = Cairo::Region::create();
                else if (!mDimFillRgn->empty()) mDimFillRgn->subtract(mDimFillRgn);
                mDimFillRgn->do_union(dimAccum);
                if (!mDimFreshRgn) mDimFreshRgn = Cairo::Region::create();
                else if (!mDimFreshRgn->empty()) mDimFreshRgn->subtract(mDimFreshRgn);
                mDimFreshRgn->do_union(veilCoverage);
                mDimFreshRgn->subtract(dimAccum);
                mDimFreshRgn->subtract(mDimApplied);
                mDimFillRgn->do_union(mDimFreshRgn);
                mDimApplied->do_union(mDimFillRgn);
                for (int j = 0; j < mDimFillRgn->get_num_rectangles(); j++) {
                    const RectangleInt dr = mDimFillRgn->get_rectangle(j);
                    dimVeilRect(dr.x, dr.y, (int)dr.width, (int)dr.height, mDimVeil);
                }
                commitedRects++;
            }
        } else if (i < dimIdx) {
            /* Fresh below-seat damage feeds the veil (those pixels just
             * re-blitted undimmed). View-space pending rects ride the
             * window's placement into primary space — offset by the frame
             * origin at 0, the window's rotated origin otherwise (the
             * same rotateRectInWindow mapping the per-rect blit dst uses). */
            int bx = rcw.left, by = rcw.top;
            if (rotation != Display::ROTATION_0) {
                Rect rsF = Rect::Make(0, 0, rcw.width, rcw.height);
                Rect rdF = rsF;
                rotateRectInWindow(rcw, rsF, rdF, bx, by, rotation);
            }
            for (int j = 0; j < rgn->get_num_rectangles(); j++) {
                const RectangleInt dr = rgn->get_rectangle(j);
                if (rotation == Display::ROTATION_0) {
                    RectangleInt ds = dr;
                    ds.x += rcw.left; ds.y += rcw.top;
                    dimAccum->do_union(ds);
                } else {
                    Rect rs4 = Rect::Make((int)dr.x, (int)dr.y,
                                          (int)dr.width, (int)dr.height);
                    Rect rd4 = rs4;
                    int ox = 0, oy = 0;   /* rd does not depend on the base */
                    rotateRectInWindow(rcw, rs4, rd4, ox, oy, rotation);
                    RectangleInt ds = { bx + rd4.left, by + rd4.top,
                                        rd4.width, rd4.height };
                    dimAccum->do_union(ds);
                }
            }
        }
        if(rgn->empty())continue;
        LOGV_IF(!rgn->empty(),"surface[%d] has %d rects to compose",i,rgn->get_num_rectangles());
        if (!rgn->empty() && wins[i]->getAlpha() < 1.0f) {
            // Whole-surface fade (window ActivityTransition FADE). Two routes:
            //  1. GE backends: a PURE whole-window blit — set the surface
            //     opacity (GFXSurfaceSetOpacity) and let GFXBlit constant-
            //     alpha-blend the ENTIRE surface in one GE pass (~5ms). No
            //     rgn iteration, no lower-window subtraction, no EMA clear:
            //     the fade re-blends over the live primary, which already
            //     holds the lower windows' pixels wherever they exist.
            //     (No-backdrop fades — nothing below this window — do not
            //     self-clear on this route; on the GE path the fade is
            //     short enough that the EMA tail is the accepted tradeoff.)
            //  2. Software backends: the original cairo path — clip to the
            //     pending rgn, clear the no-backdrop part, paint_with_alpha.
            //     Unchanged behavior for X11-style backends.
            const float walpha = wins[i]->getAlpha();
            const uint8_t salpha = (uint8_t)(walpha * 255.f + 0.5f);
            /* Stateless route: the whole fade rides one GFXBlitOpt
             * {OVER, salpha} — no surface state to set or restore. Backends
             * that cannot composite (capability gate) return an error and
             * we take the cairo route below. */
            const GFXBlitOpt fadeOpt = { GOP_SRC_OVER, salpha };
            /* Rotated displays: fade the window's ROTATED screen footprint
             * with the canvas as a 1:1 source (the canvas holds the fully
             * rotated image; window scale is pinned to 1 under rotation).
             * The view-space sBlitX/dstW placement painted the popup
             * UNROTATED — at 180 the menu showed double (correct bottom-left
             * plus stale top-right); at 90/270 the unrotated coords fell
             * past the screen edge and clipped. */
            int fdx = (int)lroundf(sBlitX), fdy = (int)lroundf(sBlitY);
            int fdw = dstW, fdh = dstH;
            if (rotation != Display::ROTATION_0) {
                Rect rsF = { 0, 0, rcw.width, rcw.height };
                Rect rdF = rsF;
                fdx = rcw.left; fdy = rcw.top;
                rotateRectInWindow(rcw, rsF, rdF, fdx, fdy, rotation);
                fdw = rdF.width; fdh = rdF.height;
            }
            GFXRect fadeDst = { fdx, fdy, (uint32_t)fdw, (uint32_t)fdh };
            /* fadeSrc in BUFFER space (the surface's own dims), not the
             * scaled screen space — rotated displays have axis-swapped
             * buffers (238x720 surface vs 720x238 frame). */
            GFXRect fadeSrc = (rotation == Display::ROTATION_0)
                    ? GFXRect{ 0, 0, (uint32_t)wins[i]->getWidth(),
                                      (uint32_t)wins[i]->getHeight() }
                    : GFXRect{ 0, 0, (uint32_t)fdw, (uint32_t)fdh };
            const bool fadeOnScreen = clipBlitToSurface(fadeDst, fadeSrc,
                    mScreenWidth, mScreenHeight);
            if (fadeOnScreen && hdlSurface != nullptr && mPrimarySurface != nullptr
                    && GFXBlit(mPrimarySurface, &fadeDst,
                               hdlSurface, &fadeSrc, &fadeOpt) == E_OK) {
                /* GE fade committed (scaled when the window is mid-scale) */
            } else if (scaled) {
                /* M4: no-backdrop EMA clear (same as the unscaled branch
                 * below) — where nothing sits below this window, the primary
                 * holds the PREVIOUS fade frame; OVER onto that compounds
                 * exponentially instead of fading linearly. Clear first. */
                {
                    Cairo::RefPtr<Cairo::Region>& lowerRgn = mFadeLowerRgn;
                    if (!lowerRgn) lowerRgn = Cairo::Region::create();
                    else if (!lowerRgn->empty()) lowerRgn->subtract(lowerRgn);
                    for (int j = 0; j < i; j++) {
                        if (wins[j]->getVisibility() != View::VISIBLE) continue;
                        Rect lb = wBounds[j];
                        lb.offset((int)lroundf(wins[j]->getTranslationX()),
                                  (int)lroundf(wins[j]->getTranslationY()));
                        if (rotation != Display::ROTATION_0) {
                            Rect lbr = lb; int lx = lb.left, ly = lb.top;
                            rotateRectInWindow(wBounds[j], lb, lbr, lx, ly, rotation);
                            lb = lbr;
                        }
                        lowerRgn->do_union((Cairo::RectangleInt&)lb);
                    }
                    mPrimaryContext->save();
                    mPrimaryContext->reset_clip();
                    bool anyClear = false;
                    /* clear the fade footprint minus the lower-window backdrop */
                    RectangleInt sr2 = {};
                    sr2.x = fdx; sr2.y = fdy;
                    sr2.width = (uint32_t)fdw; sr2.height = (uint32_t)fdh;
                    Cairo::RefPtr<Cairo::Region>& scaledRgn = mFadeScaledRgn;
                    if (!scaledRgn) scaledRgn = Cairo::Region::create();
                    else if (!scaledRgn->empty()) scaledRgn->subtract(scaledRgn);
                    scaledRgn->do_union(sr2);
                    scaledRgn->subtract(lowerRgn);
                    for (int j = 0; j < scaledRgn->get_num_rectangles(); j++) {
                        const RectangleInt cr = scaledRgn->get_rectangle(j);
                        mPrimaryContext->rectangle(cr.x, cr.y, cr.width, cr.height);
                        anyClear = true;
                    }
                    if (anyClear) {
                        mPrimaryContext->clip();
                        mPrimaryContext->set_operator(Cairo::Context::Operator::CLEAR);
                        mPrimaryContext->paint();
                    }
                    mPrimaryContext->restore();
                }
                /* Scaled cairo fade: pattern matrix + PAD, clipped to the
                 * scaled rect (PAD without a clip paints the edge pixels
                 * across the whole screen). */
                mPrimaryContext->save();
                mPrimaryContext->reset_clip();
                mPrimaryContext->rectangle(fdx, fdy, fdw, fdh);
                mPrimaryContext->clip();
                mPrimaryContext->set_operator(Cairo::Context::Operator::OVER);
                mPrimaryContext->set_source(wSurfaces[i]->get_target(), 0, 0);
                Cairo::RefPtr<Cairo::Pattern> pat = mPrimaryContext->get_source();
                Cairo::Matrix m;
                if (rotation == Display::ROTATION_0) {
                    m.xx = (double)dstW / rcw.width;  m.yx = 0;
                    m.xy = 0;                         m.yy = (double)dstH / rcw.height;
                    m.x0 = sBlitX;                    m.y0 = sBlitY;
                } else {   /* canvas already rotated: place it 1:1 at the footprint */
                    m.xx = 1;  m.yx = 0;
                    m.xy = 0;  m.yy = 1;
                    m.x0 = fdx; m.y0 = fdy;
                }
                pat->set_matrix(m);
                pat->set_extend(Cairo::Pattern::Extend::PAD);
                mPrimaryContext->paint_with_alpha(walpha);
                mPrimaryContext->restore();
            } else {
                /* No-backdrop part of the fade: where nothing sits below this
                 * window, the primary still holds the PREVIOUS frame's composite
                 * (including this window's own last fade pixels) — OVER onto
                 * that is an EMA, not a linear fade (SurfaceFlinger composites
                 * onto a cleared target every frame). Erase that part first;
                 * rects already covered by lower windows were just re-blitted
                 * fresh by their own SOURCE-operator pass. */
                /* NB deliberately NOT unionFootprints(): this mask and the
                 * cleared rects below (rc offset by rcw.left/top, view
                 * space) are kept in the SAME space so the subtraction is
                 * consistent; the primary-space helper would mix them. */
                Cairo::RefPtr<Cairo::Region>& lowerRgn = mFadeLowerRgn;
                if (!lowerRgn) lowerRgn = Cairo::Region::create();
                else if (!lowerRgn->empty()) lowerRgn->subtract(lowerRgn);
                for (int j = 0; j < i; j++) {
                    if (wins[j]->getVisibility() != View::VISIBLE) continue;
                    Rect lb = wBounds[j];
                    lb.offset((int)lroundf(wins[j]->getTranslationX()), (int)lroundf(wins[j]->getTranslationY())); /* lower-window compose translation */
                    if (rotation != Display::ROTATION_0) {
                        Rect lbr = lb; int lx = lb.left, ly = lb.top;
                        rotateRectInWindow(wBounds[j], lb, lbr, lx, ly, rotation);
                        lb = lbr;
                    }
                    lowerRgn->do_union((Cairo::RectangleInt&)lb);
                }
                bool anyClear = false;
                mPrimaryContext->save();
                mPrimaryContext->reset_clip();
                for (int j = 0; j < rgn->get_num_rectangles(); j++) {
                    RectangleInt rc = rgn->get_rectangle(j);
                    rc.x += rcw.left; rc.y += rcw.top;
                    Cairo::RefPtr<Cairo::Region>& part = mFadePart;
                    if (!part) part = Cairo::Region::create();
                    else if (!part->empty()) part->subtract(part);
                    part->do_union(rc);
                    part->subtract(lowerRgn);
                    for (int k = 0; k < part->get_num_rectangles(); k++) {
                        const RectangleInt cr = part->get_rectangle(k);
                        mPrimaryContext->rectangle(cr.x, cr.y, cr.width, cr.height);
                        anyClear = true;
                    }
                }
                if (anyClear) {
                    mPrimaryContext->clip();
                    mPrimaryContext->set_operator(Cairo::Context::Operator::CLEAR);
                    mPrimaryContext->paint();
                }
                mPrimaryContext->restore();
                mPrimaryContext->save();
                mPrimaryContext->reset_clip();
                if (rotation == Display::ROTATION_0) {
                    for(int j = 0; j < rgn->get_num_rectangles(); j++){
                        const RectangleInt rc = rgn->get_rectangle(j);
                        mPrimaryContext->rectangle(blitX + rc.x, blitY + rc.y, rc.width, rc.height);
                    }
                } else {   /* canvas already rotated: fade the whole footprint */
                    mPrimaryContext->rectangle(fdx, fdy, fdw, fdh);
                }
                mPrimaryContext->clip();
                mPrimaryContext->set_operator(Cairo::Context::Operator::OVER);
                if (rotation == Display::ROTATION_0)
                    mPrimaryContext->set_source(wSurfaces[i]->get_target(), blitX, blitY);
                else
                    mPrimaryContext->set_source(wSurfaces[i]->get_target(), fdx, fdy);
                mPrimaryContext->paint_with_alpha(walpha);
                mPrimaryContext->restore();
            }
            commitedRects++;
            propagateToTranslucentAbove(wins, i, rgn, rcw);
            rgn->subtract(rgn);
            continue;
        }
        /* Whole-window blit (the per-rect x86 twin retired with XRender: upload
         * granularity is the backend's business - sampled-hash dedup ships
         * only changed pixels). */
        int dx = rcw.left;
        int dy = rcw.top;
        RectangleInt rs={0,0,rcw.width,rcw.height};
        RectangleInt rd={0,0,rcw.width,rcw.height};
        rotateRectInWindow(rcw,(const Rect&)rs,(Rect&)rd,dx,dy,rotation);
        if (scaled) { dx = (int)lroundf(sBlitX); dy = (int)lroundf(sBlitY); }
        GFXRect blitDst = { dx, dy, (uint32_t)rd.width, (uint32_t)rd.height };
        /* Under rotation the surface holds the fully-rotated (axis-swapped
         * canvas) image — blit it 1:1; the view-dims src read a too-wide
         * rect off the narrower canvas and got clamped to its top rows. */
        GFXRect blitSrc = (rotation == Display::ROTATION_0)
                ? GFXRect{ 0, 0, (uint32_t)rcw.width, (uint32_t)rcw.height }
                : GFXRect{ 0, 0, (uint32_t)rd.width, (uint32_t)rd.height };
        if (surfKnown) {
            if (blitSrc.w > surfW) blitSrc.w = surfW;
            if (blitSrc.h > surfH) blitSrc.h = surfH;
            if (!scaled) { blitDst.w = blitSrc.w; blitDst.h = blitSrc.h; }
        }
        const bool onScreen = clipBlitToSurface(blitDst, blitSrc, mScreenWidth, mScreenHeight);
        if (!onScreen) { rgn->subtract(rgn); continue; }   /* fully off-screen: skip */
        if (scaled && hdlSurface != nullptr) {
            if (GFXBlit(mPrimarySurface, &blitDst, hdlSurface, &blitSrc, winOpt) != E_OK) {
            /* scaler rejected (capability gate): cairo scaled paint,
             * clipped to the scaled rect (PAD without clip = screen flood) */
            mPrimaryContext->save();
            mPrimaryContext->reset_clip();
            mPrimaryContext->rectangle(sBlitX, sBlitY, dstW, dstH);
            mPrimaryContext->clip();
            mPrimaryContext->set_operator(Cairo::Context::Operator::OVER);
            mPrimaryContext->set_source(wSurfaces[i]->get_target(), 0, 0);
            Cairo::RefPtr<Cairo::Pattern> pat = mPrimaryContext->get_source();
            Cairo::Matrix m;
            m.xx = (double)dstW / rcw.width;  m.yx = 0;
            m.xy = 0;                         m.yy = (double)dstH / rcw.height;
            m.x0 = sBlitX;                    m.y0 = sBlitY;
            pat->set_matrix(m);
            pat->set_extend(Cairo::Pattern::Extend::PAD);
            mPrimaryContext->paint();
            mPrimaryContext->restore();
            }
            /* single blit: the scaled GE attempt succeeded above, or this is
             * a 1:1 window — the old else-branch blit was a duplicate */
        }
        if (!scaled && hdlSurface != nullptr) {
            /* Per-rect blit: the PRESENT damage must follow the changed
             * rects, not the whole window. A whole-window blit marks the
             * full frame dirty and backends that forward damage per copy
             * (Xwayland -> mutter/vmwgfx texture updates) re-ship the full
             * screen every animation frame — a small popup sliding over the
             * main window measured 45ms/frame of pure over-damage (visible
             * enter-animation stutter). One rect covering the window keeps
             * the single whole-window blit (the XRender route's sampled-hash
             * upload dedup rides on it); a partial damage region blits per
             * rect so each present ships only what moved. */
            const int nrect = rgn->get_num_rectangles();
            bool whole = (nrect == 1);
            if (whole) {
                const RectangleInt r1 = rgn->get_rectangle(0);
                whole = (r1.width >= (uint32_t)rcw.width && r1.height >= (uint32_t)rcw.height);
            }
            if (whole) {
                GFXBlit(mPrimarySurface, &blitDst, hdlSurface, &blitSrc, winOpt);
            } else {
                for (int rr = 0; rr < nrect; rr++) {
                    const RectangleInt rc = rgn->get_rectangle(rr);
                    /* Under rotation the rect's content lives in the canvas
                     * at the ROTATED coords (rotateRectInWindow); a plain
                     * (dx+x, dy+y) offset put view-space rects past the
                     * narrower rotated screen and they were silently
                     * clipped away. dst is src offset by the window's
                     * transformed screen origin in both cases. */
                    GFXRect s2;
                    if (rotation == Display::ROTATION_0) {
                        s2 = { (int)rc.x, (int)rc.y,
                                (uint32_t)rc.width, (uint32_t)rc.height };
                    } else {
                        Rect rs4 = { (int)rc.x, (int)rc.y,
                                     (int)rc.width, (int)rc.height };
                        Rect rd4 = rs4;
                        int bx = 0, by = 0;   /* rd does not depend on the base */
                        rotateRectInWindow(rcw, rs4, rd4, bx, by, rotation);
                        s2 = { rd4.left, rd4.top,
                                (uint32_t)rd4.width, (uint32_t)rd4.height };
                    }
                    /* mid-resize race (see surfKnown above): the damage rect
                     * is measured in the NEW frame's space too. Clamp to the
                     * surface's right/bottom EDGE (x + w, not just w): a rect
                     * starting at x > 0 with w <= surfW still reads past the
                     * buffer when x + w > surfW. Rects fully beyond the
                     * surface flow on; the backend rejects them. */
                    if (surfKnown) {
                        if (s2.x < (int)surfW && s2.x + (int)s2.w > (int)surfW)
                            s2.w = (uint32_t)((int)surfW - s2.x);
                        if (s2.y < (int)surfH && s2.y + (int)s2.h > (int)surfH)
                            s2.h = (uint32_t)((int)surfH - s2.y);
                    }
                    GFXRect d2 = { dx + s2.x, dy + s2.y, s2.w, s2.h };
                    GFXBlit(mPrimarySurface, &d2, hdlSurface, &s2, winOpt);
                }
            }
        }
        commitedRects +=rgn->get_num_rectangles();
        propagateToTranslucentAbove(wins, i, rgn, rcw);
        if(hdlSurface==nullptr){
            mPrimaryContext->set_source(wSurfaces[i]->get_target(),rcw.left,rcw.top);
            mPrimaryContext->fill();
        }
        rgn->subtract(rgn);
        if (i + 1 == sysIdx) {
            /* Compose tail (AOSP: below system decor, above every app window —
             * see the sysIdx note above). Runs when the last app-layer window
             * has blitted; skipped when sysIdx == size (no system window — the
             * loop ends and the tail runs after it, the historical order). */
    /* Departing veil (fade-out): the seat is gone but the fade still owns a
     * residual alpha. Veil exactly the area the seat USED to dim — the
     * below-seat footprints kept in mDimCoverage (primary space, so it is
     * right under every rotation) — until the alpha reaches 0. Layers
     * that sat ABOVE the seat were never veiled and are not touched
     * (AOSP: the dim layer stays below the dimming window's z for its
     * whole life, exit fade included). */
    if (dimIdx < 0 && mDimAnimator != nullptr && mDimVeil > 0.001f
            && mDimCoverage && !mDimCoverage->empty()) {
        /* No applied-subtract: with the seat gone the host's visible is
         * unoccluded and every tick re-blits this coverage FRESH, so the
         * decreasing veil composites over fresh pixels (a subtract would
         * freeze the darkened state and kill the fade-out). */
        for (int j = 0; j < mDimCoverage->get_num_rectangles(); j++) {
            const RectangleInt dr = mDimCoverage->get_rectangle(j);
            dimVeilRect(dr.x, dr.y, (int)dr.width, (int)dr.height, mDimVeil);
        }
        commitedRects++;
        mDimApplied->do_union(mDimCoverage);
    }
    // Compositor ghosts: snapshots of REMOVED windows playing their exit
    // animation (AOSP: WMS keeps animating the surface after the view detach).
    // Painted after every app-layer window — popups/activity windows sit at
    // the top of their stacks when they exit, so no z-interleaving is needed
    // — but BELOW system decor (the status-bar-layer pane must never be
    // covered by a fading ghost; AOSP exit surfaces stay under system
    // windows for their whole life). NB: like the window fade path above,
    // this blit is un-rotated (rotated-display exit fades/slides fall back
    // to the resting orientation).
    if (mPrimaryContext != nullptr) {
        for (GhostLayer* g : mGhosts) {
            if (!g->snapshot) continue;
            /* A ghost whose rect collapsed to 0x0 (window teardown mid-flight,
             * surface shrunk before removeGhost) paints nothing — skip it
             * before the scaled path divides by its dimensions (singular
             * matrix → cairo throws → abort; three cores: printerdemo,
             * deskclock, preferencedemo, frame 10 gdb: ghostDst={w=0,h=0}). */
            const Rect gr0 = ghostRect(g);
            if (gr0.width <= 0 || gr0.height <= 0) continue;
            /* Empty-backdrop clear: the ghost's swept region (previous ∪
             * current placement — the same footprint composeGhosts damages
             * on the windows below) must be cleared wherever NO window and
             * no sibling ghost covers it. With nothing beneath (a
             * single-window app dismissing its only dialog) no blit ever
             * reclaims the sweep: the exit fade OVER-compounded onto its
             * own frozen pixels and the dismissed dialog stayed painted on
             * screen at full opacity forever. AOSP parity: SurfaceFlinger
             * composites the whole display every frame — the backdrop
             * beneath every layer is transparent. */
            {
                /* The sweep must be mapped into PRIMARY space like the ghost
                 * itself: gr0/lastRect are VIEW-space rects of the removed
                 * window, and clearing them raw on a rotated screen blacked
                 * out an unrelated patch of the display (a hole inside the
                 * exiting dialog) while the real sweep kept its stale
                 * pixels. One mapper for the sweep, the windows and the
                 * sibling ghosts — all view rects. */
                const Rect swept = unionRect(viewToPrimary(g->lastRect, rotation),
                                             viewToPrimary(gr0, rotation));
                RectangleInt sweptRI = { swept.left, swept.top,
                                         swept.width, swept.height };
                Cairo::RefPtr<Cairo::Region>& uncovered = mGhostUncovered;
                Cairo::RefPtr<Cairo::Region>& covered = mGhostCovered;
                if (!uncovered) uncovered = Cairo::Region::create();
                else uncovered->subtract(uncovered);
                if (!covered) covered = Cairo::Region::create();
                else if (!covered->empty()) covered->subtract(covered);
                uncovered->do_union((Cairo::RectangleInt&)sweptRI);
                unionFootprints(wins, wBounds, 0, (int)wins.size(), rotation, covered);
                for (GhostLayer* sib : mGhosts) {
                    if (sib == g) continue;
                    /* A sibling ghost's area is re-covered when it paints
                     * after this one — keep it out of the clear. */
                    const Rect sb = viewToPrimary(ghostRect(sib), rotation);
                    covered->do_union((Cairo::RectangleInt&)sb);
                }
                uncovered->subtract(covered);
                /* GFXFillRect, not a cairo CLEAR: the clear must reach
                 * the PRESENTED pixels — on xlib GFXFillRect ships the
                 * rect (X11Present inside the backend) while bare
                 * mPrimaryContext draws never leave the client XImage. */
                if (fillBackdrop(uncovered)) commitedRects++;
            }
            /* Exit fade via the backend route on the ADOPTED surface (see
             * adoptGhost): constant-alpha GE blit, ~5ms vs the ~25ms cairo
             * paint_with_alpha over the uncached fb — same treatment as the
             * window fade path above. Stateless GFXBlitOpt form;
             * capability-gated backends fall through to the wrapper. */
            const Rect gr = ghostRect(g);
            const bool gscaled = (g->sx != 1.f || g->sy != 1.f);
            /* Rotated displays: the ghost rides the SAME window rotation —
             * its snapshot holds the (already rotated, axis-swapped) canvas.
             * The un-rotated view-space placement painted exit ghosts
             * SIDEWAYS: dismissing a menu re-showed its exit animation
             * rotated 90 degrees. Rotation takes priority over ghost scale
             * (same policy as windows: rotation pins scale to 1). */
            int gbx = gr.left, gby = gr.top;   /* base: animated view pos, or rotated frame origin */
            Rect grRot = gr;
            const bool grot = (rotation != Display::ROTATION_0);
            if (grot) {
                gbx = g->bounds.left; gby = g->bounds.top;
                /* rs must be WINDOW-LOCAL - rotateRectInWindow's contract
                 * (the window blit route feeds local damage rects, cf. the
                 * bx=by=0 call below). gr is bounds-based ABSOLUTE; feeding
                 * it raw double-counted the window origin and landed the
                 * ghost off by (-bounds.top, +bounds.left): menus anchored
                 * near the view origin hid the error, a centered Spinner
                 * list jumped right-to-left (bounds 600,200 -> dst.x -16). */
                Rect grLocal = gr;
                grLocal.offset(-g->bounds.left, -g->bounds.top);
                rotateRectInWindow(g->bounds, grLocal, grRot, gbx, gby, rotation);
            }
            const GFXBlitOpt ghostFade = { GOP_SRC_OVER,
                    (uint8_t)(g->alpha * 255.f + 0.5f) };
            GFXRect ghostDst = grot
                ? GFXRect{ gbx + grRot.left, gby + grRot.top,
                           (uint32_t)grRot.width, (uint32_t)grRot.height }
                : GFXRect{ gr.left, gr.top,
                           (uint32_t)gr.width, (uint32_t)gr.height };
            /* SRC reads the rotated canvas CROP (grRot — the same
             * window-local rotated rect the per-rect damage path feeds the
             * window blit), not a (0,0)-anchored read: during the shrink
             * animation that cropped the canvas' wrong corner into the
             * ghost. */
            GFXRect ghostSrc = grot
                ? GFXRect{ (int)grRot.left, (int)grRot.top,
                           (uint32_t)grRot.width, (uint32_t)grRot.height }
                : GFXRect{ 0, 0, (uint32_t)g->bounds.width, (uint32_t)g->bounds.height };
            const bool ghostOnScreen = clipBlitToSurface(ghostDst, ghostSrc,
                    mScreenWidth, mScreenHeight);
            if (ghostOnScreen && g->adopted != nullptr && mPrimarySurface != nullptr
                    && GFXBlit(mPrimarySurface, &ghostDst,
                            (GFXHANDLE)g->adopted, &ghostSrc, &ghostFade) == E_OK) {
                commitedRects++;
                continue;
            }
            mPrimaryContext->save();
            mPrimaryContext->reset_clip();
            mPrimaryContext->set_operator(Cairo::Context::Operator::OVER);
            if (!grot && gscaled && gr.width > 0 && gr.height > 0
                    && g->bounds.width > 0 && g->bounds.height > 0) {
                /* cairo scaled ghost: pattern matrix + PAD, clipped;
                 * guarded against singular (0-size) rects */
                mPrimaryContext->rectangle(gr.left, gr.top, gr.width, gr.height);
                mPrimaryContext->clip();
                mPrimaryContext->set_source(g->snapshot, 0, 0);
                Cairo::RefPtr<Cairo::Pattern> pat = mPrimaryContext->get_source();
                Cairo::Matrix m;
                m.xx = (double)gr.width / g->bounds.width;   m.yx = 0;
                m.xy = 0;  m.yy = (double)gr.height / g->bounds.height;
                m.x0 = gr.left;  m.y0 = gr.top;
                pat->set_matrix(m);
                pat->set_extend(Cairo::Pattern::Extend::PAD);
            } else if (grot) {
                /* Rotated cairo fallback: clip to the SAME rotated footprint
                 * the backend route blits (ghostDst, from rotateRectInWindow)
                 * and pattern-map the snapshot's ghostSrc region into it -
                 * same discipline as the !grot scaled branch above. The old
                 * 1:1 paint at (gbx, gby) used the UNROTATED bounds origin
                 * with no clip: any backend that declines the ghost blit
                 * (rk3506 RGA rejects scaled shrinks with odd ramp geometry,
                 * returns E_ERROR, lands here) flashed its exit ghosts at
                 * the pre-rotation position. Under rotation scale is pinned
                 * to 1, so the matrix is a pure placement in practice; the
                 * scale-capable form keeps it correct if that pin ever
                 * lifts. */
                mPrimaryContext->rectangle(ghostDst.x, ghostDst.y,
                                           ghostDst.w, ghostDst.h);
                mPrimaryContext->clip();
                mPrimaryContext->set_source(g->snapshot, 0, 0);
                Cairo::RefPtr<Cairo::Pattern> pat = mPrimaryContext->get_source();
                Cairo::Matrix m;
                m.xx = ghostSrc.w ? (double)ghostDst.w / ghostSrc.w : 1.0;
                m.yx = 0; m.xy = 0;
                m.yy = ghostSrc.h ? (double)ghostDst.h / ghostSrc.h : 1.0;
                m.x0 = ghostDst.x;  m.y0 = ghostDst.y;
                pat->set_matrix(m);
                pat->set_extend(Cairo::Pattern::Extend::PAD);
            } else {
                /* 1:1 unrotated: full-surface paint at the ghost rect */
                mPrimaryContext->rectangle(gr.left, gr.top, gr.width, gr.height);
                mPrimaryContext->clip();
                mPrimaryContext->set_source(g->snapshot, 0, 0);
            }
            mPrimaryContext->paint();
            mPrimaryContext->restore();
            commitedRects++;
        }
    }
        }
    }/*endif for wSurfaces.size*/
    /* FPS banner: the LAST composited layer (above every window and the exit
     * ghosts — a debug overlay presents on top), composited once per
     * FPS_CHECKTIME: trackFPS draws + reports only when the text changed, and
     * that update alone is enough to flip. The old placement inside the top
     * window's damage branch skipped the banner whenever the top window had
     * no pending damage (lower-window/ghost/transition-only passes) and
     * diluted idle time into the window. Between updates the banner pixels
     * persist — in the top window's canvas (the persistence store, survives
     * primary buffer swaps) and on backends that carry the front buffer over
     * (x11 pixmap, memcpy-on-flip FB); app content that redraws the banner
     * region between stamps shows through until the next stamp. */
    if (mShowFPS && !wSurfaces.empty() && mPrimaryContext) {
        const size_t top = wSurfaces.size() - 1;
        Rect rcw = wBounds[top];
        rcw.left += (int)lroundf(wins[top]->getTranslationX());
        rcw.top  += (int)lroundf(wins[top]->getTranslationY());
        Rect recFPS = mRectBanner;
        recFPS.offset(-rcw.left,-rcw.top);
        int dx =0,dy =0;
        bool composed = false;
        if (wSurfaces[top]->mHandle) {
            wSurfaces[top]->reset_clip();
            mPrimaryContext->reset_clip();
            composed = trackFPS(*wSurfaces[top]);
            if (composed) {
                LOGV("FPS=%s fpsrect=(%d,%d,%d,%d)->(%d,%d)",mFPSText.c_str(),recFPS.left,recFPS.top,recFPS.width,recFPS.height,dx,dy);
                rotateRectInWindow(rcw,mRectBanner,recFPS,dx,dy,rotation);
                const GFXRect fpsDst = { dx, dy, (uint32_t)recFPS.width, (uint32_t)recFPS.height };
                GFXBlit(mPrimarySurface, &fpsDst, wSurfaces[top]->mHandle,
                        (const GFXRect*)&recFPS, nullptr);
            }
        } else {
            /* null-handle (software) window: present the banner the same way
             * the window itself is presented — canvas as the source pattern,
             * banner rect only, unrotated like the window fallback above. */
            mPrimaryContext->reset_clip();
            composed = trackFPS(*wSurfaces[top]);
            if (composed) {
                mPrimaryContext->save();
                mPrimaryContext->rectangle(mRectBanner.left, mRectBanner.top,
                        mRectBanner.width, mRectBanner.height);
                mPrimaryContext->clip();
                mPrimaryContext->set_source(wSurfaces[top]->get_target(),
                        rcw.left, rcw.top);
                mPrimaryContext->fill();
                mPrimaryContext->restore();
            }
        }
        if (composed) commitedRects++;
    }
    if(commitedRects)GFXFlip(mPrimarySurface);
    mLastComposeTime = SystemClock::uptimeMillis();
    mPendingCompose = 0;
}

GraphDevice::GhostLayer::~GhostLayer() {
    // Drop the cairo wrapper BEFORE its pixels: the RefPtr release destroys
    // the (for_data) image surface, which never touches the buffer, and any
    // later user of a dangling snapshot is already a bug. Then release the
    // ADOPTED surface — the dying window's own slot returns to the pool here,
    // exactly when the historical snapshot copy would have been freed.
    snapshot.reset();
    if (adopted != nullptr) GFXDestroySurface((GFXHANDLE)adopted);
}

GraphDevice::GhostLayer* GraphDevice::adoptGhost(void* surfaceHandle, const Rect& bounds) {
    GFXHANDLE surface = (GFXHANDLE)surfaceHandle;
    /* Zero-copy ghost: ADOPT the removed window's own GFX surface (its
     * pixels are final, its pool kbuffer is what the GE fade blit needs)
     * instead of snapshotting. The cairo `snapshot` becomes a for_data
     * wrapper over the SAME buffer (software-fallback route, still no copy).
     * Embedded memory math: the old path copied up to 2x2.4MB per exit. */
    LOGD("ghost adopt %p %dx%d at (%d,%d)", surface, bounds.width, bounds.height,
         bounds.left, bounds.top);
    if (surface == nullptr) return nullptr;
    void* buffer = nullptr; uint32_t pitch = 0;
    if (GFXLockSurface(surface, &buffer, &pitch) != E_OK || buffer == nullptr) {
        GFXDestroySurface(surface);   /* the window is gone: release its surface */
        return nullptr;
    }
    /* Wrapper dims from the SURFACE (buffer space), never from `bounds`
     * (rotated screen space): under --rotate=90 a 238x720 surface has a
     * 720x238 frame, and a 720-wide for_data wrapper over a 238-wide pitch
     * throws Cairo::logic_error "invalid value for stride" — any window
     * exit crashed the process. Compose still positions by `bounds`. */
    uint32_t sw = 0, sh = 0; int32_t sfmt = 0;
    if (GFXGetSurfaceInfo(surface, &sw, &sh, &sfmt) != E_OK || sw == 0 || sh == 0) {
        GFXDestroySurface(surface);   /* ditto: don't strand the adopted surface */
        return nullptr;
    }
    GhostLayer* g = new GhostLayer();
    g->adopted = surface;
    g->adoptedBuffer = buffer;
    g->adoptedPitch = pitch;
    g->snapshot = Cairo::ImageSurface::create(static_cast<unsigned char*>(buffer),
            Cairo::Surface::Format::ARGB32, sw, sh, pitch);
    g->bounds = bounds;
    g->lastRect = bounds;   // the first compose damages from the resting bounds
    mGhosts.push_back(g);
    return g;
}

void GraphDevice::removeGhost(GhostLayer* g) {
    LOGD("ghost remove alpha=%.2f dx=%.1f dy=%.1f", g->alpha, g->dx, g->dy);
    const auto it = std::find(mGhosts.begin(), mGhosts.end(), g);
    if (it == mGhosts.end()) return;  // idempotent: animator cancel() re-fires end
    mGhosts.erase(it);
    // Clear the ghost's last frame: repaint its swept region from the windows
    // below (the frame still sits on the primary), then compose once without it.
    Rect cur = g->bounds;
    cur.offset((int)lroundf(g->dx), (int)lroundf(g->dy));
    WindowManager::getInstance().damageRegion(unionRect(g->lastRect, cur));
    /* Final-pass race: whether a compose ever ran at the animator's
     * terminal alpha is frame-timing luck — with slow composes (a WM in
     * the loop) the last PAINTED ghost frame (alpha up to one animator
     * step, measured ~15%) stays on screen forever; damageRegion only
     * reaches windows below, and a single-window app has none. Pin the
     * alpha to 0 and run one more pass while the ghost is still listed:
     * the ghost loop's empty-backdrop clear reclaims the swept region,
     * the alpha-0 paint contributes nothing. */
    const float savedAlpha = g->alpha;
    g->alpha = 0.f;
    composeSurfaces();
    g->alpha = savedAlpha;
    if (g->animator) {
        // Move FIRST (Wave-1 iron rule): a bare slot-null would decStrong the
        // last ref right here — UAF under cancel() — and the moved-from member
        // is already null for ~GhostLayer below.
        sp<Animator> a = std::move(g->animator);
        a->cancel();   // may re-enter removeGhost — the erase above made it a no-op
        // No posted delete anymore: when this runs FROM the animator's own end
        // callback, the base's conditional self-pin (notifyEndListenersFromEndAnimation)
        // holds a second ref for the whole dispatch unwind — the local's release
        // frees only after that unwind, off the dispatch stack as before.
    }
    delete g;
    composeSurfaces();
}

void GraphDevice::clearGhosts() {
    // Process teardown: no compose, no posts — cancel and free (the looper may
    // already be quitting). cancel() re-fires the end listener -> removeGhost,
    // which no-ops on the already-emptied list. The local sp frees the animator
    // at scope exit — after cancel()'s dispatch has fully unwound, the old
    // cancel-then-delete discipline with the delete spelled by the dtor.
    std::vector<GhostLayer*> ghosts;
    ghosts.swap(mGhosts);
    for (GhostLayer* g : ghosts) {
        if (g->animator) {
            sp<Animator> a = std::move(g->animator);
            a->cancel();   // after cancel() returns, the dispatch stack is unwound
        }
        delete g;
    }
}


void GraphDevice::composeGhosts() {
    if (mGhosts.empty()) return;
    // A ghost frame: repaint the swept region (previous ∪ current placement)
    // from the windows below — the last painted frame still sits on the
    // primary — then compose with the ghosts on top. The exit animator drives
    // this from the Choreographer, independent of any window traversal.
    // The damage accounting stays IN the tick (every tick must widen the
    // swept region — deferring it would under-report motion trails), but the
    // compose itself goes through requestCompose()'s idempotent skip: the
    // animator runs on the Choreographer's animation callback inside the
    // looper's drain, and a synchronous full-screen compose per tick (tens
    // of ms, > the 33ms frame budget) keeps the drain re-arming due-now
    // frame messages without ever re-entering epoll — starving every
    // Looper::addFd (alarm timerfds, helper fds) for the whole exit
    // animation. Same discipline as setAlpha/setSurfaceTranslation
    // (851947fe3); the posted compose paints ghosts the same way
    // (composeSurfaces loops mGhosts).
    for (GhostLayer* g : mGhosts) {
        Rect cur = ghostRect(g);
        WindowManager::getInstance().damageRegion(unionRect(g->lastRect, cur));
        g->lastRect = cur;
    }
    requestCompose();
}

}//end namespace
