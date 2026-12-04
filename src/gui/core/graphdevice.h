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
#ifndef __GRAPH_DEVICE_H__
#define __GRAPH_DEVICE_H__
#include <core/cdroidefs.h>
#include <core/rect.h>
#include <cairomm/region.h>   // Cairo::Region (computeVisibleRegion)
#include <cairomm/context.h>
#include <utils/StrongPointer.h>
#include <mutex>
#include <condition_variable>
#include <map>

#ifndef COMPOSE_ASYNC
#define COMPOSE_ASYNC 0
#endif

namespace cdroid{
class Animator;  // drives a ghost's exit animation; sp-held, the last drop frees
                 // (the base's conditional self-pin covers the end dispatch)

class CDROID_PUBLIC_API GraphDevice{
public:
    // A compositor-owned "ghost": the snapshot surface of a window that has
    // already been REMOVED, still playing its exit animation. The analog of
    // AOSP WindowStateAnimator's surface outliving the view tree during window
    // exit animations — the view teardown is synchronous (ViewRootImpl.die ->
    // dispatchDetachedFromWindow); only the visual lingers, owned by the
    // compositor alone. No view tree, no input, no focus behind it.
    class GhostLayer {
    public:
        Cairo::RefPtr<Cairo::ImageSurface> snapshot; // window content at removal
        Rect bounds;         // resting bounds at removal (screen space)
        float alpha = 1.f;   // whole-surface fade (FADE exit)
        float dx = 0, dy = 0;  // compose-time translation (SLIDE exit, sub-pixel)
        float sx = 1.f, sy = 1.f;  // inherited compose-only scale (SCALE exit)
        Rect lastRect;       // bounds at the previous compose (swept damage)
        // Bare declaration (no = nullptr NSDMI): sp(T*)'s ctor would need a
        // complete Animator here, and this header ships without animation
        // includes. Drives alpha/dx/dy; the last sp drop frees it — the
        // Wave-2 conditional self-pin (Animator::notifyEndListenersFromEndAnimation)
        // holds it through the end dispatch, so removeGhost can run from the
        // dispatch itself. NOTE: the pin covers the ON_END family only; any
        // future onCancel hook that resets this slot frees mid-cancel-dispatch
        // (the ghost listener registers onAnimationEnd alone today).
        sp<Animator> animator;
        // The REMOVED window's own GFX surface, ADOPTED zero-copy at exit
        // (Window::captureGhost detaches it from the dying Canvas): its
        // pixels are already final, it already has the pool kbuffer the GE
        // blit needs, and releasing it at animation end returns the slot to
        // the pool exactly when the historical snapshot copy would have been
        // freed. The cairo `snapshot` below is a for_data WRAPPER over this
        // same buffer (no second copy) for the software-fallback route.
        void* adopted = nullptr;
        void* adoptedBuffer = nullptr;   // GFXLockSurface result, valid until destroy
        uint32_t adoptedPitch = 0;
        ~GhostLayer();
    };
private:
    int mScreenWidth;
    int mScreenHeight;
    int mFormat;
    int mComposing;
    int mPendingCompose;
    bool mComposePosted = false;   // sync-mode coalescing flag (requestCompose)
    int mRotation;
    bool mQuitFlag;
    bool mShowFPS;
    uint64_t mLastComposeTime;
    uint64_t mFpsStartTime;
    uint64_t mFpsPrevTime;
    uint64_t mFpsStartSeq;
    Rect mRectBanner;
    std::mutex mMutex;
    std::condition_variable mCV;
    std::string mFPSText;
    std::string mLogo;
    void* mPrimarySurface;
    class Canvas*mPrimaryContext;
    std::vector<GhostLayer*> mGhosts;
    GraphDevice();
    bool trackFPS(Canvas&);   /* true = FPS text updated this call (compose it) */
    void doCompose();
    void computeVisibleRegion(std::vector<class Window*>& windows);
    // Reusable per-compose workset (single UI thread; cleared each pass):
    // compositing through members keeps the damage-driven path allocation
    // free after warm-up — SurfaceFlinger's persistent layer workspace is
    // the architectural counterpart.
    std::vector<Rect> mComposeBounds;
    std::vector<class Window*> mComposeWins;
    std::vector<Cairo::RefPtr<Canvas>> mComposeSurfaces;
    /* True while a FLAG_DIM_BEHIND window is being composited (the DimLayer
     * seat is up): show/dismiss edges trigger the full-recompose expansion
     * in composeSurfaces. */
    bool mDimComposing = false;
    /* Current veil opacity: animates 0 -> dimAmount on the show edge and
     * back to 0 on dismiss (AOSP's DimLayer rides the window animation);
     * equals the seat's dimAmount at rest. One shared timeline — every
     * fill consumer (GE tile blit, cairo fallback) reads this value, so
     * all backends fade identically. The animator repaints the windows
     * fresh every tick and re-veils at the tick's alpha (the
     * damage-driven counterpart of SurfaceFlinger's full-frame
     * composite). */
    float mDimVeil = 0.f;
    /* The veil's coverage in PRIMARY space while the seat is up (the
     * below-seat windows' footprints). Kept as a member so the departing
     * veil fades out exactly the area that WAS dimmed — geometry only,
     * independent of how the window list changes after the seat is gone —
     * and never the layers that sat above the seat. */
    Cairo::RefPtr<Cairo::Region> mDimCoverage;
    /* ONE animator, owned for the device's lifetime and re-targeted per
     * fade (see animateDimVeil); freed in ~GraphDevice. */
    class ValueAnimator* mDimAnimator = nullptr;
    float mDimVeilFrom = 0.f, mDimVeilTo = 0.f;   /* current fade endpoints */
    bool mDimFadeLive = false;   /* an un-cancelled fade owns mDimVeil's end value */
    void animateDimVeil(float from, float to);
    /* One veil rect through both fill routes (GE tile blit, cairo
     * fallback) at the given opacity. */
    void dimVeilRect(int x, int y, int w, int h, float veil);
    /* VIEW-space rect -> PRIMARY-space rect (see viewToPrimary). */
    Rect viewToPrimary(const Rect& view, int rotation);
    /* Window frame -> primary-space footprint (rotation + translation). */
    Rect windowFootprint(const Rect& frame, Window* w, int rotation);
    /* Union the visible windows' [begin,end) primary-space footprints
     * into the EMPTY region `out`. */
    void unionFootprints(const std::vector<Window*>& wins,
            const std::vector<Rect>& bounds, int begin, int end, int rotation,
            const Cairo::RefPtr<Cairo::Region>& out);
    /* Clear a primary-space region to the empty backdrop (rects clamped
     * to the screen); true when anything was painted. */
    bool fillBackdrop(const Cairo::RefPtr<Cairo::Region>& rgn);
    /* Already-dimmed region on the primary (idempotence guard): the dim
     * fill OVERs black at dimAmount, so re-dimming pixels that are not
     * first re-composited from the windows below compounds exponentially
     * (0.6 x 0.6 x ... — the inset band of a translucent seat window
     * measured 0.4^3 on prefdemo). Each pass dims only NEW area plus the
     * below-seat rects freshly re-blitted this pass (dimAccum); reset on
     * the show/dismiss edges, where the full-recompose expansion repaints
     * everything undimmed. */
    Cairo::RefPtr<Cairo::Region> mDimApplied;
    /* composeSurfaces dim scratches — member reuse replaces the per-pass
     * Region::create()/copy() locals; lazily materialized, reset in place
     * (subtract(self) = pixman O(1) empty). mDimAccum: below-seat damage
     * accumulator; mDimFillRgn/mDimFreshRgn: the veil fill's fillRgn/fresh
     * intermediates — separate from mDimAccum because all three are live
     * together in the fill branch. */
    Cairo::RefPtr<Cairo::Region> mDimAccum;
    Cairo::RefPtr<Cairo::Region> mDimFillRgn;
    Cairo::RefPtr<Cairo::Region> mDimFreshRgn;
    /* Backdrop damage: screen rects vacated by a moving/removing surface
     * that NO window claims. Consumed at the top of composeSurfaces —
     * minus the current window frames, the remainder is cleared to the
     * opaque empty backdrop (a device screen is black behind everything).
     * Without it a single-window app keeps the vacated pixels' last frame
     * forever: the enter-slide leaves a faded trail under the dialog, the
     * removed surface leaves its ghost. */
    Cairo::RefPtr<Cairo::Region> mBackdropDamage;
    /* The backdrop-damage branch's covered/vacated scratches — same lazy
     * member-reuse discipline; branch-local lifetimes, reset each pass. */
    Cairo::RefPtr<Cairo::Region> mBackdropCovered;
    /* Alpha-fade compose scratches (per fading window per pass; same
     * clear-not-free discipline as the dim/ghost members above). */
    Cairo::RefPtr<Cairo::Region> mFadeLowerRgn;
    Cairo::RefPtr<Cairo::Region> mFadeScaledRgn;
    Cairo::RefPtr<Cairo::Region> mFadePart;
    Cairo::RefPtr<Cairo::Region> mBackdropVacated;
    /* Ghost-clear scratches (per-ghost uncovered/covered pair, rebuilt in
     * place each ghost — same discipline as the mBackdrop* pair above) and
     * the rotation-clip full-screen region (dim block, same rectangle every
     * pass). */
    Cairo::RefPtr<Cairo::Region> mGhostUncovered;
    Cairo::RefPtr<Cairo::Region> mGhostCovered;
    Cairo::RefPtr<Cairo::Region> mFullRgn;
    /* The birth fill has not run yet (see composeSurfaces): the empty
     * backdrop is established INSIDE the first content compose pass, so
     * the black never presents alone — an init-time fill marked the full
     * screen dirty and a WM-triggered refresh shipped a standalone black
     * phase (~4 frames) before any content existed. */
    bool mBackdropBirthPending = true;
public:
    /* Mark a global-screen rect as vacated (see mBackdropDamage). */
    void damageBackdrop(const Rect& grc);
private:
    /* Compose-time upward re-composite propagation for translucent windows
     * (see graphdevice.cc) — member for the Window friend access. */
    void propagateToTranslucentAbove(std::vector<class Window*>&wins, size_t i,
            const Cairo::RefPtr<Cairo::Region>& rgn, const Rect& rcw);
    void rotateRectInWindow(const Rect&rcw,const Rect&rs,Rect&rd,int&dx,int&dy,int rotation);
    void showLogo(Cairo::Context*,Cairo::RefPtr<Cairo::ImageSurface>);
public:
    static GraphDevice&getInstance();
    ~GraphDevice();
    GraphDevice& setFormat(int format);
    GraphDevice& setLogo(const std::string&);
    GraphDevice& setRotation(int rotation);
    GraphDevice& showFPS(bool);
    int init();
    void getScreenSize(int &w,int&h)const;
    int getScreenWidth()const;
    int getScreenHeight()const;
    void flip();
    void requestCompose();
    void lock();
    void unlock();
    void composeSurfaces();
    bool needCompose()const;
    GhostLayer* adoptGhost(void* surface, const Rect& bounds);
    void removeGhost(GhostLayer* ghost);
    /* Read-only view of the in-flight exit ghosts (test/telemetry probe
     * surface; empty outside an exit animation window). */
    const std::vector<GhostLayer*>& ghosts() const { return mGhosts; }
    void clearGhosts();
    void composeGhosts();
    Canvas*getPrimaryContext();
    void* getPrimarySurface()const;
};
}
#endif

