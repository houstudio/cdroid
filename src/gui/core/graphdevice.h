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
#include <core/rect.h>
#include <cairomm/region.h>   // Cairo::Region (computeVisibleRegion)
#include <cairomm/context.h>
#include <mutex>
#include <condition_variable>
#include <map>

#ifndef COMPOSE_ASYNC
#define COMPOSE_ASYNC 0
#endif

namespace cdroid{
class Animator;  // drives a ghost's exit animation (freed by removeGhost, off-dispatch)

class GraphDevice{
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
        Animator* animator = nullptr; // drives alpha/dx/dy; freed by removeGhost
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
    void clearGhosts();
    void composeGhosts();
    Canvas*getPrimaryContext();
    void* getPrimarySurface()const;
};
}
#endif

