/* graph_rga.cc - RK3506 DRM backend with RGA2-Lite2 blit/fill acceleration.
 *
 * Display side is common/graph_drm.cc verbatim (dumb buffers + drmModeAddFB2
 * + drmModePageFlip on /dev/dri/card0): the RK3506 buildroot kernel ships no
 * /dev/fb0, so the first iteration's fbdev surface pool is gone. The Rockchip
 * RGA is layered in the same place ssd2351/graph_gfx.c layers its GE:
 * GFXBlit/GFXFillRect try the hardware first, the software loops stay as the
 * fallback.
 *
 * Buffer binding: every dumb buffer is exported ONCE as a dma-buf
 * (drmPrimeHandleToFD, DRM_RDWR|DRM_CLOEXEC) and wrapped for librga via
 * wrapbuffer_fd_t - all surfaces (primary AND windows) are RGA-addressable
 * through the fast fd path; the old build could only offer
 * wrapbuffer_virtualaddr for malloc'd window surfaces. librga submits
 * through its own device node (/dev/dri/renderD* or /dev/rga); card0 stays
 * display-only for this process.
 *
 * Pixel formats: dumb/AddFB2 uses DRM_FORMAT_XRGB8888 = u32 0xXXRRGGBB in
 * little-endian memory - byte-identical to cairo ARGB32 (GPF_ARGB), alpha
 * byte ignored by the VOP. RGA mapping: GPF_ARGB -> RK_FORMAT_RGBA_8888.
 * NOTE the naming inversion: librga's 8888 names are swapped relative to
 * common usage - this core's caps list has only "RGBA/ARGB_8888" (the
 * BGRA_8888 constant is rejected by imcheck - the 1113 "-3 on everything"
 * case), and Rockchip's production rkadk stack feeds its BGRA8888 frames
 * to RGA as RK_FORMAT_RGBA_8888 with correct colors (see graph_im2d.c).
 * Verify once on the board with a red/blue pattern; if channels swap, the
 * constant flips back - and THAT would mean the caps table lies instead.
 *
 * Hardware (RK3506 = RGA2-Lite2 per the librga design index):
 *   - src max 1280x8192, dst max 1280x4096, min 2x2
 *   - 1/16~16 scaling (bilinear up / average down)
 *   - Porter-Duff alpha blend with premultiplied source (cairo OVER)
 *   - RGBA/BGRA 8888 width stride needs no alignment
 * The VOP caps panels at 1280x1280, so the 1280-wide RGA limit never bites
 * for screen-sized surfaces; oversized offscreen buffers are gated to the
 * software path by rgaEligible().
 *
 * Library: only the extern-C surface of librga is used - querystring /
 * improcess (7-arg) / imfill_t / wrapbuffer_*_t. The convenience wrappers
 * (imcopy/imblend/imresize...) are C++-mangled in librga 1.10.x and would
 * couple this backend to the library's C++ ABI. Everything routes through
 * improcess(), which covers copy (Porter-Duff SRC), premultiplied
 * source-over, scaling (drect size drives the scaler) in one call.
 *
 * Cache coherency: CPU writes through the mmap and RGA reads through the
 * dma-buf alias of the same dumb buffer - the RGA driver's dma-buf attach
 * path performs the sync (vendor default for this combination). Revisit
 * only if smearing artifacts show up.
 *
 * Compile with HAVE_RGA=1 and link librga + libdrm; without librga this
 * file degrades to a graph_drm.cc-equivalent pure-software backend.
 * Deployment: cdroid's DT_NEEDED pins libtvhal.so - install this backend
 * under that name (copy/symlink libtvhal-rga.so) to activate it.
 */
#include <cdtypes.h>
#include <cdgraph.h>
#include <cdlog.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <xf86drm.h>
#include <xf86drmMode.h>
#include <libdrm/drm_fourcc.h>

#ifdef HAVE_RGA
#include "rga/im2d.h"
#endif

/* RGA2-Lite2 (RK3506) channel limits from the librga design index. */
#define RGA_MAX_WIDTH      1280
#define RGA_MAX_SRC_HEIGHT 8192
#define RGA_MAX_DST_HEIGHT 4096
/* Below this a CPU memcpy beats one ioctl roundtrip through the RGA driver. */
#define RGA_MIN_BLIT_PIXELS 4096

typedef struct {
    uint32_t width;    /* claimed surface geometry (mutable per pool claim) */
    uint32_t height;
    uint32_t pitch;    /* width*4 of the CLAIM - tighter than the slot stride; */
                       /* every access (cairo + RGA + software) goes through it */
    int32_t  format;   /* GPF_* (cdroid hands GPF_ARGB = cairo ARGB32) */
    uint32_t size;     /* dumb buffer byte size (slot capacity, not the claim) */
    uint32_t handle;   /* GEM handle of the dumb buffer */
    int      primeFd;  /* dma-buf export for RGA, -1 when unavailable */
    int      rgaHandle; /* cached importbuffer_fd registration (librga),
                         * 0 = none; rga_buffer_handle_t is a plain int */
    uint32_t fbId;     /* KMS framebuffer object (page-flippable) */
    char*    buffer;   /* mmap for cairo / the software fallback */
    int      ishw;     /* the CRTC-scanned primary surface */
    int      used;     /* pool slot claim flag */
    int      rgaRejected; /* imcheck declined a blit touching this surface once
                           * (an unmodeled geometry rule - e.g. the odd-wstride
                           * 109px canvas): stop retrying the hw path for it so a
                           * 30fps redraw does not spam -3 lines every frame.
                           * Reset on pool re-claim (new geometry, new chance). */
} SURFACE;

static int drmFD = -1;
static drmModeRes* drmRes;
static drmModeConnector* drmConn;
static uint32_t connId;
static uint32_t crtcId;
static SURFACE* primary;
static int liveSurfaces = 0;   /* leak canary: each live surface pins ~2.4MB CMA + a prime fd */
static uint32_t screenW, screenH;

/* Surface budget - fb parity. The fbdev backend drew its whole budget from a
 * fixed 16-slot aperture: leaks and churn were contained by construction.
 * Per-surface dumb buffers under DRM instead demand unbounded CMA - every
 * offscreen Canvas (canvas.cc), window canvas and animated-image frame
 * buffer is a GFX surface - so one leaked Canvas bleeds CMA until kernel
 * DMA stalls system-wide (the "runs a while, the board dies, adb drops"
 * family). Pool slots are screen-sized dumb buffers allocated lazily up to
 * MAX_POOL_SURFACES, claimed by any surface that fits and NEVER destroyed
 * until process exit: no GEM churn, no bleed, a hard ceiling. Oversized
 * requests (> screen) take the dedicated (create/destroy) path. */
#define MAX_POOL_SURFACES 16
static SURFACE poolSurfaces[MAX_POOL_SURFACES];
static int poolCount = 0;

static bool isPoolSlot(const SURFACE* s) {
    return s >= &poolSurfaces[0] && s < &poolSurfaces[MAX_POOL_SURFACES];
}

#ifdef HAVE_RGA
static bool rgaAvailable = false;

/* OVER-blend routing - the RGA2-Lite2 per-pixel blend semantics are
 * unverified on silicon (paper ruling says SRC_OVER|PRE_MUL == cairo
 * source-over; the on-board dialog renders semi-transparent, which says
 * otherwise). CDROID_RGA_OVER selects the route at runtime:
 *   premul (default) - SRC_OVER|PRE_MUL, the paper ruling
 *   raw              - SRC_OVER alone (RGA premultiplies the source itself)
 *   sw               - software OVER, the cairo-exact reference
 * One build flips between all three; the mode that renders the dialog
 * opaque wins, and querystring(RGA_ALL) in GFXInit dumps the chip's
 * actual feature bits next to it. */
enum RgaOverMode { RGA_OVER_PREMUL, RGA_OVER_RAW, RGA_OVER_SW };
static RgaOverMode rgaOverMode = RGA_OVER_PREMUL;

/* Buffer binding for the RGA channels - runtime A/B for the "-3 Invalid
 * parameters on every improcess" case where the library's own imcheck
 * rejects the geometry (fd dma-buf import needs the multi-core RGA driver
 * >= v1.2.0; the legacy RGA2 driver only takes physical/virtual addresses):
 *   fd (default) - wrapbuffer_fd_t on the prime export, the fast path
 *   va           - wrapbuffer_virtualaddr_t on the mmap - works with every
 *                  RGA2 driver generation (the driver pins the user pages
 *                  through its MMU per call), slightly slower per blit */
enum RgaBufMode { RGA_BUF_FD, RGA_BUF_VA };
static RgaBufMode rgaBufMode = RGA_BUF_FD;

/* Map a CDROID pixel format to its RGA counterpart, -1 when unsupported.
 * cairo ARGB32 (GPF_ARGB) is the u32 0xAARRGGBB, i.e. B,G,R,A bytes in
 * little-endian memory - that memory layout is what RK_FORMAT_BGRA_8888
 * names. GPF_ABGR (u32 0xAABBGGRR = R,G,B,A bytes) is RK_FORMAT_RGBA_8888. */
static int rgaFormatOf(int format) {
    switch (format) {
    case GPF_ARGB: return RK_FORMAT_RGBA_8888;  /* naming inversion - see
                                                  * the header note + the
                                                  * board red/blue check */
    case GPF_ABGR: return RK_FORMAT_BGRA_8888;
    default:       return -1;
    }
}

/* One importbuffer_fd registration per surface LIFETIME-of-claim (the rkadk
 * production recipe): the pool slot's dma-buf fd stays valid across
 * recycles, so the registration rides the claim - registered at
 * GFXCreateSurface with the claim geometry, released at recycle/destroy.
 * wrapbuffer_handle_t below is a plain struct filler (no ioctl), safe to
 * rebuild per blit. */
static void rgaRegisterSurface(SURFACE* s) {
    if (!rgaAvailable || s->primeFd < 0) return;
    if (s->rgaHandle > 0) releasebuffer_handle(s->rgaHandle);
    im_handle_param_t p;   /* this lib version names them width/height
                            * (pixels), NOT width_stride/height_stride */
    memset(&p, 0, sizeof(p));
    p.width  = s->pitch >> 2;
    p.height = s->height;
    p.format = rgaFormatOf(s->format);
    if (p.format < 0) return;
    s->rgaHandle = importbuffer_fd(s->primeFd, &p);
    if (s->rgaHandle <= 0)
        LOGW("importbuffer_fd failed - per-call fd wrap fallback");
}

static void rgaUnregisterSurface(SURFACE* s) {
    if (s->rgaHandle > 0) {
        releasebuffer_handle(s->rgaHandle);
        s->rgaHandle = 0;
    }
}

/* The RGA takes pixels for wstride/hstride; pitch is bytes. Registered
 * surfaces take the cached-handle route (the production pattern), anything
 * else falls back to the per-call fd/va wrapping. */
static rga_buffer_t rgaWrapSurface(const SURFACE* s, int rgaFmt) {
    if (s->rgaHandle > 0)
        return wrapbuffer_handle_t(s->rgaHandle, s->width, s->height,
                                   s->pitch >> 2, s->height, rgaFmt);
    if (rgaBufMode == RGA_BUF_VA)
        return wrapbuffer_virtualaddr_t(s->buffer, s->width, s->height,
                                        s->pitch >> 2, s->height, rgaFmt);
    return wrapbuffer_fd_t(s->primeFd, s->width, s->height,
                           s->pitch >> 2, s->height, rgaFmt);
}

/* Hardware eligibility: known format on both sides, uniform pixel pitch,
 * a usable buffer binding (dma-buf export on the fd route, mmap on the va
 * route) and channel geometry inside the RGA2-Lite2 limits. */
static bool rgaEligible(const SURFACE* src, const SURFACE* dst) {
    if (src->rgaRejected) return false;   /* latched imcheck refusal */
    const int fmt = rgaFormatOf(src->format);
    if (fmt < 0 || dst->format != src->format)
        return false;
    if (rgaBufMode == RGA_BUF_FD) {
        if (src->primeFd < 0 || dst->primeFd < 0)
            return false;
    } else if (!src->buffer || !dst->buffer) {
        return false;
    }
    if ((src->pitch | dst->pitch) & 3)
        return false;
    if ((src->pitch >> 2) > RGA_MAX_WIDTH || src->height > RGA_MAX_SRC_HEIGHT)
        return false;
    if ((dst->pitch >> 2) > RGA_MAX_WIDTH || dst->height > RGA_MAX_DST_HEIGHT)
        return false;
    return true;
}
#endif

static int modeset_create_fb(int fd, SURFACE* bo) {
    struct drm_mode_create_dumb create = {};
    create.width  = bo->width;
    create.height = bo->height;
    create.bpp    = 32;
    int ret = drmIoctl(fd, DRM_IOCTL_MODE_CREATE_DUMB, &create);
    if (ret) { LOGE("CREATE_DUMB=%d %ux%u", ret, bo->width, bo->height); return ret; }

    bo->pitch  = create.pitch;
    bo->size   = create.size;
    bo->handle = create.handle;
    uint32_t handlers[4] = { bo->handle };
    uint32_t strides[4]  = { bo->pitch };
    uint32_t offsets[4]  = { 0 };
    ret = drmModeAddFB2(fd, bo->width, bo->height, DRM_FORMAT_XRGB8888,
                        handlers, strides, offsets, &bo->fbId, 0);
    if (ret) LOGE("drmModeAddFB2=%d", ret);

    struct drm_mode_map_dumb map = {};
    map.handle = bo->handle;
    drmIoctl(fd, DRM_IOCTL_MODE_MAP_DUMB, &map);
    bo->buffer = (char*)mmap(0, bo->size, PROT_READ | PROT_WRITE,
                             MAP_SHARED, fd, map.offset);
    /* One dma-buf export per surface - the RGA's address for this buffer
     * until GFXDestroySurface closes it. */
    bo->primeFd = -1;
    ret = drmPrimeHandleToFD(fd, bo->handle, DRM_RDWR | DRM_CLOEXEC, &bo->primeFd);
    if (ret) LOGW("drmPrimeHandleToFD=%d - RGA off for this surface", ret);
    return 0;
}

static void modeset_destroy_fb(int fd, SURFACE* bo) {
#ifdef HAVE_RGA
    rgaUnregisterSurface(bo);
#endif
    if (bo->primeFd >= 0) { close(bo->primeFd); bo->primeFd = -1; }
    drmModeRmFB(fd, bo->fbId);
    munmap(bo->buffer, bo->size);
    struct drm_mode_destroy_dumb destroy = {};
    destroy.handle = bo->handle;
    drmIoctl(fd, DRM_IOCTL_MODE_DESTROY_DUMB, &destroy);
}

int32_t GFXInit() {
    if (drmFD >= 0) return E_OK;
    drmFD = open("/dev/dri/card0", O_RDWR | O_CLOEXEC);
    if (drmFD < 0) {
        LOGE("drm open failed");
        return E_ERROR;
    }
    drmRes  = drmModeGetResources(drmFD);
    crtcId  = drmRes->crtcs[0];
    connId  = drmRes->connectors[0];
    drmConn = drmModeGetConnector(drmFD, connId);
    screenW = drmConn->modes[0].hdisplay;
    screenH = drmConn->modes[0].vdisplay;
    LOGI("drm fd=%d crtc=%u conn=%u mode=%ux%u", drmFD, crtcId, connId, screenW, screenH);

#ifdef HAVE_RGA
    /* Probe the accelerator once; a missing driver (no /dev/rga, no
     * renderD node) simply leaves this backend software-only. */
    const char* rgaVer = querystring(RGA_VERSION);
    rgaAvailable = (rgaVer != nullptr);
    LOGI("RGA %s", rgaVer ? rgaVer : "unavailable - software blits only");
    if (rgaAvailable) {
        const char* feat = querystring(RGA_ALL);
        LOGI("RGA features:\n%s", feat ? feat : "(query failed)");
    }
    const char* over = getenv("CDROID_RGA_OVER");
    if (over) {
        if (!strcmp(over, "raw"))       rgaOverMode = RGA_OVER_RAW;
        else if (!strcmp(over, "sw"))   rgaOverMode = RGA_OVER_SW;
        else                            rgaOverMode = RGA_OVER_PREMUL;
        LOGI("RGA over-mode: %s (CDROID_RGA_OVER)", over);
    }
    const char* buf = getenv("CDROID_RGA_BUF");
    if (buf) {
        if (!strcmp(buf, "va"))         rgaBufMode = RGA_BUF_VA;
        else                            rgaBufMode = RGA_BUF_FD;
        LOGI("RGA buffer binding: %s (CDROID_RGA_BUF)",
             rgaBufMode == RGA_BUF_VA ? "virtualaddr" : "fd");
    }
#endif
    return E_OK;
}

int32_t GFXGetDisplayCount() {
    return 1;
}

int32_t GFXGetDisplaySize(int dispid, uint32_t* width, uint32_t* height) {
    if (width)  *width  = drmConn->modes[0].hdisplay;
    if (height) *height = drmConn->modes[0].vdisplay;
    return E_OK;
}

GFXHANDLE GFXCreateCursor(const GFXCursorImage*)            { return (GFXHANDLE)0; }
void GFXAttachCursor(GFXHANDLE)                             {}
void GFXMoveCursor(int32_t, int32_t)                        {}
void GFXDestroyCursor(GFXHANDLE)                            {}

int32_t GFXLockSurface(GFXHANDLE surface, void** buffer, uint32_t* pitch) {
    SURFACE* gfx = (SURFACE*)surface;
    *buffer = gfx->buffer;
    *pitch  = gfx->pitch;
    return 0;
}

int32_t GFXGetSurfaceInfo(GFXHANDLE surface, uint32_t* width, uint32_t* height, int32_t* format) {
    SURFACE* gfx = (SURFACE*)surface;
    *width  = gfx->width;
    *height = gfx->height;
    if (format) *format = gfx->format;
    return 0;
}

int32_t GFXUnlockSurface(GFXHANDLE surface) {
    return 0;
}

int32_t GFXCreateSurface(int dispid, GFXHANDLE* surface, uint32_t width, uint32_t height,
                         int32_t format, bool hwsurface) {
    SURFACE* gfx = NULL;

    if (!hwsurface && width <= screenW && height <= screenH) {
        /* Window canvases / offscreen snapshots / animated-image frames: serve
         * from the pool. A claimed slot keeps the requested geometry - the
         * tight pitch is consistent for every accessor (cairo, RGA, software),
         * the pixels live inside the screen-sized slot allocation. */
        for (int i = 0; i < poolCount; i++) {
            if (!poolSurfaces[i].used) { gfx = &poolSurfaces[i]; break; }
        }
        if (gfx == NULL && poolCount < MAX_POOL_SURFACES) {
            gfx = &poolSurfaces[poolCount++];
            gfx->width  = screenW;          /* slot capacity; the claim below */
            gfx->height = screenH;          /* overwrites width/height/pitch  */
            if (modeset_create_fb(drmFD, gfx) != 0) {
                LOGE("pool slot alloc failed %ux%u (CMA full?) - live=%d",
                     width, height, liveSurfaces);
                poolCount--;
                *surface = NULL;
                return E_ERROR;
            }
        }
        if (gfx) {
            gfx->used   = 1;
            gfx->rgaRejected = 0;   /* fresh claim = fresh geometry, retry hw */
            gfx->width  = width;
            gfx->height = height;
            gfx->pitch  = width * 4;
            gfx->format = format;
            gfx->ishw   = 0;
            /* Recycled slots keep the PREVIOUS window's pixels, and CMA does
             * not re-zero reused pages - a claim that leaves any region
             * unpainted (a dialog's transparent inset band) would composite
             * stale glyphs OVER the page below (board-verified: mangled text
             * fragments above the 'Interruptive channels' title). Zero the
             * claim region so un-drawn means transparent, always. */
            memset(gfx->buffer, 0, gfx->pitch * gfx->height);
#ifdef HAVE_RGA
            rgaRegisterSurface(gfx);   /* registration rides the claim */
#endif
            *surface = gfx;
            LOGI("surface %p (pool slot %d) size=%ux%u fd=%d live=%d",
                 gfx, (int)(gfx - &poolSurfaces[0]), width, height, gfx->primeFd, ++liveSurfaces);
            return E_OK;
        }
        /* Pool exhausted: fb parity - loud failure beats unbounded CMA. */
        LOGE("surface pool exhausted (%d slots) %ux%u - live=%d",
             poolCount, width, height, liveSurfaces);
        *surface = NULL;
        return E_ERROR;
    }

    /* Primary (hwsurface) or an oversized offscreen request: dedicated dumb
     * buffer, create/destroy lifecycle. */
    gfx = (SURFACE*)calloc(1, sizeof(SURFACE));
    gfx->width  = hwsurface ? screenW : width;
    gfx->height = hwsurface ? screenH : height;
    gfx->pitch  = gfx->width * 4;
    gfx->format = format;
    gfx->ishw   = hwsurface;
    if (modeset_create_fb(drmFD, gfx) != 0) {
        /* CMA exhausted / dumb alloc failed: fail loud and clean, never hand
         * out a half-initialized surface (its later mmap/MAP_FAILED writes
         * are a guaranteed SIGSEGV, and leaked GEM objects starve the whole
         * system - the "runs a while, then the board dies" family). */
        LOGE("surface create failed %ux%u (CMA full?) - live=%d", width, height, liveSurfaces);
        free(gfx);
        *surface = NULL;
        return E_ERROR;
    }
    /* Same zero guarantee as the pool claim above: CMA does not promise
     * zeroed pages (only first-use pages arrive zero). */
    memset(gfx->buffer, 0, gfx->pitch * gfx->height);
#ifdef HAVE_RGA
    rgaRegisterSurface(gfx);
#endif
    LOGI("surface %p size=%ux%u buffer=%p fb=%u fd=%d hw=%d live=%d",
         gfx, width, height, gfx->buffer, gfx->fbId, gfx->primeFd, hwsurface, ++liveSurfaces);
    if (hwsurface) {
        int ret  = drmModeSetCrtc(drmFD, crtcId, gfx->fbId, 0, 0, &connId, 1, &drmConn->modes[0]);
        int ret1 = drmModePageFlip(drmFD, crtcId, gfx->fbId, 0, NULL);
        primary = gfx;
        LOGD("drmModeSetCrtc=%d flip=%d crtc=%u", ret, ret1, crtcId);
    }
    *surface = gfx;
    return E_OK;
}

int32_t GFXFlip(GFXHANDLE surface) {
    SURFACE* gfx = (SURFACE*)surface;
    if (!gfx->ishw) return 0;   /* only the CRTC-scanned primary flips */
    /* No DRM_MODE_PAGE_FLIP_EVENT: nobody drains drmHandleEvent in this
     * process, so queued events would only pile up unread on the fd. */
    const int ret = drmModePageFlip(drmFD, crtcId, gfx->fbId, 0, NULL);
    LOGD_IF(ret < 0, "drmModePageFlip=%d crtc=%u", ret, crtcId);
    return 0;
}

int32_t GFXFillRect(GFXHANDLE surface, const GFXRect* rect, uint32_t color, GFXOp op) {
    /* TODO(ledger): imfill_t is raw-only. A dma-buf solid scratch surface +
     * 1:1 imblend/improcess with global alpha serves OVER without scaling. */
    if (op == GOP_SRC_OVER) return E_ERROR;
    SURFACE* ngs = (SURFACE*)surface;
    GFXRect rec = {0, 0, 0, 0};
    rec.w = ngs->width;
    rec.h = ngs->height;
    if (rect) rec = *rect;
    LOGV("FillRect %p %d,%d-%d,%d color=0x%x pitch=%u", ngs, rec.x, rec.y, rec.w, rec.h,
         color, ngs->pitch);
#ifdef HAVE_RGA
    /* RGA color fill interprets the u32 by channel position R:G:B:A from the
     * top byte (their "red = 0xff000000"); GFXFillRect's contract is
     * A8R8G8B8. rotate-left-8 moves A out of the top byte into the bottom:
     * 0xAARRGGBB -> 0xRRGGBBAA. imfill_t needs >=2x2 rects. */
    if (rgaAvailable && ngs->primeFd >= 0 && rgaFormatOf(ngs->format) >= 0
        && rec.x >= 0 && rec.y >= 0
        && (uint32_t)(rec.x + rec.w) <= (ngs->pitch >> 2)
        && (uint32_t)(rec.y + rec.h) <= ngs->height
        && rec.w >= 2 && rec.h >= 2) {
        rga_buffer_t dst = rgaWrapSurface(ngs, rgaFormatOf(ngs->format));
        im_rect r = { rec.x, rec.y, (int)rec.w, (int)rec.h };
        const uint32_t rgaColor = (color << 8) | (color >> 24);
        const IM_STATUS st = imfill_t(dst, r, (int)rgaColor, 1);
        if (st == IM_STATUS_NOERROR || st == IM_STATUS_SUCCESS)
            return E_OK;
        LOGE("RGA fill=%d (%d,%d-%dx%d) - software fallback", (int)st, rec.x, rec.y, rec.w, rec.h);
    }
#endif
    uint32_t* fb = (uint32_t*)(ngs->buffer + ngs->pitch * rec.y + rec.x * 4);
    uint32_t* fbtop = fb;
    for (uint32_t x = 0; x < rec.w; x++) fb[x] = color;
    const int cpw = rec.w * 4;
    for (uint32_t y = 1; y < rec.h; y++) {
        fb += (ngs->pitch >> 2);
        memcpy(fb, fbtop, cpw);
    }
    return E_OK;
}

/* Clip the blit against the destination bounds. For 1:1 blits this reduces
 * to plain clamps; when the destination is scaled the cropped dst edge maps
 * back onto the source proportionally (integer math - the sub-pixel
 * remainder lands on the window edge, invisible for the scale animations
 * this serves). Returns false when nothing remains. */
static bool clipBlit(SURFACE* ndst, int* dx, int* dy, GFXRect* rs, uint32_t* dw, uint32_t* dh) {
    if (*dx < 0) {
        if ((uint32_t)(-*dx) >= *dw) return false;
        const int64_t cut = -*dx * (int64_t)rs->w / *dw;
        rs->x += (int)cut; rs->w -= (int)cut; *dw += *dx; *dx = 0;
    }
    if (*dy < 0) {
        if ((uint32_t)(-*dy) >= *dh) return false;
        const int64_t cut = -*dy * (int64_t)rs->h / *dh;
        rs->y += (int)cut; rs->h -= (int)cut; *dh += *dy; *dy = 0;
    }
    if (*dx + (int32_t)*dw > (int32_t)ndst->width) {
        const int excess = *dx + (int)*dw - (int)ndst->width;
        rs->w -= (int)(excess * (int64_t)rs->w / *dw);
        *dw -= excess;
    }
    if (*dy + (int32_t)*dh > (int32_t)ndst->height) {
        const int excess = *dy + (int)*dh - (int)ndst->height;
        rs->h -= (int)(excess * (int64_t)rs->h / *dh);
        *dh -= excess;
    }
    return rs->w > 0 && rs->h > 0 && *dw > 0 && *dh > 0;
}

/* One pixel-wide column, CPU premultiplied source-over (COPY = raw stamp) -
 * the even-x / even-width REMAINDER rides the RGA: this core rejects odd dst
 * X and odd width, so both edge cases peel a 1px column off to software. */
static void swBlendColumn(const SURFACE* nsrc, SURFACE* ndst, int sx, int dxp,
                          uint32_t y0, uint32_t rows, GFXOp op) {
    uint8_t* pcs = (uint8_t*)(nsrc->buffer + y0 * nsrc->pitch + sx * 4);
    uint8_t* pcd = (uint8_t*)(ndst->buffer + y0 * ndst->pitch + dxp * 4);
    for (uint32_t y = 0; y < rows; y++) {
        uint32_t* ps = (uint32_t*)pcs;
        uint32_t* pd = (uint32_t*)pcd;
        if (op == GOP_SRC_COPY || (*ps >> 24) == 255) *pd = *ps;
        else if ((*ps >> 24) == 0) { /* keep destination */ }
        else {
            const uint32_t sa = *ps >> 24, ia = 255 - sa;
            const uint32_t ob  = (( *ps        & 0xFF) + (( *pd        & 0xFF) * ia + 127) / 255);
            const uint32_t og  = (((*ps >>  8) & 0xFF) + (((*pd >>  8) & 0xFF) * ia + 127) / 255);
            const uint32_t orr = (((*ps >> 16) & 0xFF) + (((*pd >> 16) & 0xFF) * ia + 127) / 255);
            *pd = 0xFF000000u | ob | (og << 8) | (orr << 16);
        }
        pcs += nsrc->pitch;
        pcd += ndst->pitch;
    }
}

/* One pixel-high row, CPU premultiplied source-over (COPY = raw stamp) -
 * the Y-axis sibling of swBlendColumn: this core rejects odd src/dst Y and
 * odd height as well, so those edge cases peel a 1px row off to software. */
static void swBlendRow(const SURFACE* nsrc, SURFACE* ndst, int sx, int sy,
                       int dxp, int dyp, uint32_t cols, GFXOp op) {
    const uint32_t* ps = (const uint32_t*)(nsrc->buffer + sy * nsrc->pitch + sx * 4);
    uint32_t* pd = (uint32_t*)(ndst->buffer + dyp * ndst->pitch + dxp * 4);
    for (uint32_t x = 0; x < cols; x++) {
        if (op == GOP_SRC_COPY || (ps[x] >> 24) == 255) pd[x] = ps[x];
        else if ((ps[x] >> 24) == 0) { /* keep destination */ }
        else {
            const uint32_t sa = ps[x] >> 24, ia = 255 - sa;
            const uint32_t ob  = (( ps[x]        & 0xFF) + (( pd[x]        & 0xFF) * ia + 127) / 255);
            const uint32_t og  = (((ps[x] >>  8) & 0xFF) + (((pd[x] >>  8) & 0xFF) * ia + 127) / 255);
            const uint32_t orr = (((ps[x] >> 16) & 0xFF) + (((pd[x] >> 16) & 0xFF) * ia + 127) / 255);
            pd[x] = 0xFF000000u | ob | (og << 8) | (orr << 16);
        }
    }
}

int32_t GFXBlit(GFXHANDLE dstsurface, const GFXRect* dstrect, GFXHANDLE srcsurface,
                const GFXRect* srcrect, const GFXBlitOpt* opt) {
    SURFACE* ndst = (SURFACE*)dstsurface;
    SURFACE* nsrc = (SURFACE*)srcsurface;
    GFXRect rs = {0, 0, 0, 0};
    rs.w = nsrc->width;
    rs.h = nsrc->height;
    if (srcrect) rs = *srcrect;
    int dx = dstrect ? dstrect->x : 0;   /* mutable: the clamp below adjusts */
    int dy = dstrect ? dstrect->y : 0;
    uint32_t dw = dstrect ? dstrect->w : rs.w;   /* dst size; != src size = scale */
    uint32_t dh = dstrect ? dstrect->h : rs.h;
    const bool scaled = (dw != rs.w || dh != rs.h);
    const GFXOp op = opt ? opt->op : GOP_SRC_OVER;
    const uint8_t fade = opt ? opt->alpha : 255;
    /* Constant fade (GFXBlitOpt.alpha < 255) rides the RGA source channel's
     * global_alpha - the whole-surface opacity - together with the
     * SRC_OVER|PRE_MUL blend (and the drect-driven scaler when scaled),
     * all in one improcess. The per-pixel software blend below stays as
     * the fallback for a declined/failing hardware call. */
    if (op == GOP_SRC_COPY && fade != 255)
        return E_ERROR;   /* COPY assumes an opaque source */

    if (((int)rs.w + dx <= 0) || ((int)rs.h + dy <= 0) || (dx >= (int)ndst->width)
        || (dy >= (int)ndst->height) || (rs.x < 0) || (rs.y < 0)) {
        LOGV("dx=%d,dy=%d rs=(%d,%d-%d,%d)", dx, dy, rs.x, rs.y, rs.w, rs.h);
        return E_INVALID_PARA;
    }
    LOGV("Blit %p[%ux%u] %d,%d-%d,%d -> %p[%ux%u] %d,%d", nsrc, nsrc->width, nsrc->height,
         rs.x, rs.y, rs.w, rs.h, ndst, ndst->width, ndst->height, dx, dy);
    if (!clipBlit(ndst, &dx, &dy, &rs, &dw, &dh))
        return E_INVALID_PARA;   /* fully clipped away */
    /* Source-bounds clamp (case 12-2 sibling): a mid-resize compose can carry
     * a rect measured against the NEW frame while the surface is still the
     * OLD one - clip the read to what the source actually holds. rs-only (dw/
     * dh untouched) turns the blit "scaling" for this frame; the RGA scaler
     * handles it and the software loop reads within bounds either way. */
    if (rs.x >= (int)nsrc->width || rs.y >= (int)nsrc->height)
        return E_INVALID_PARA;
    if (rs.x + (int)rs.w > (int)nsrc->width)
        rs.w = (uint32_t)((int)nsrc->width - rs.x);
    if (rs.y + (int)rs.h > (int)nsrc->height)
        rs.h = (uint32_t)((int)nsrc->height - rs.y);

#ifdef HAVE_RGA
    /* The software reference route wins over the hardware whenever the
     * runtime override says so; a scaled OVER then has no software
     * equivalent here either - hand it to the framework's cairo scaler. */
    const bool swForced = (op != GOP_SRC_COPY) && (rgaOverMode == RGA_OVER_SW);
    /* Parity gate, board-proven 1113 (rotate-270 popup logs): this core
     * rejects odd dst X AND odd src X ("(1,0,90x208)->(352,966...)" = -3
     * with every other field even - and the dx-peel below manufactures
     * exactly that shape out of an even-src blit). Peeling a column flips
     * BOTH parities at once, so only blits whose dx and rs.x parities
     * MATCH can be evened: both odd -> one leading column to software,
     * even remainder on hardware. A MISMATCH (one odd, one even) can
     * never be split even - skip the hardware attempt entirely: silent
     * software route, no imcheck roundtrip, no -3 log every frame. */
    const bool hw = rgaAvailable && rgaEligible(nsrc, ndst) && !swForced
                    && (((dx ^ rs.x) & 1) == 0)
                    && (((dy ^ rs.y) & 1) == 0);   /* Y axis: same rule family
                        * (board: "(0,1,480x1279)->(0,0)" rejects with every
                        * X-side field even) - mismatched dy/rs.y parity can
                        * not be split even, straight to software */
    if (swForced && scaled)
        return E_ERROR;
    if (hw) {
        /* Parity gate above guarantees dx and rs.x share parity here; with
         * both odd, peel the leading pixel column to software (same
         * discipline as the trailing odd-width column below) - the remainder
         * comes out even on BOTH channels and rides the RGA. Scaled blits
         * snap dx even instead (dx odd -> dx-1 leaves rs.x odd under the
         * gate only when the snap broke parity - mid-animation 1px, the
         * established tradeoff). */
        if ((dx & 1) && !scaled && dw >= 2 && rs.w >= 2) {
            swBlendColumn(nsrc, ndst, rs.x, dx, rs.y, rs.h, op);
            dx++; rs.x++; rs.w--; dw--;
        } else if (dx & 1) {   /* scaled odd-x: snap BOTH even (keeps the
                                * parity match, mid-animation 1px tradeoff) */
            dx--;
            if (rs.x > 0) rs.x--;
        }
        /* This core rejects ODD-WIDTH rects as well (board-proven: 384/480
         * succeed, 479 fails imcheck -3, despite the "no alignment" doc claim
         * for 8888). Split the trailing odd column off to software and let
         * the RGA take the even remainder. Scaled blits snap the dst width
         * even (+/-1px, invisible mid-animation) and remap the src width. */
        if ((dw & 1) && !scaled && dw >= 2 && rs.w >= 2) {
            swBlendColumn(nsrc, ndst, rs.x + rs.w - 1, dx + dw - 1, rs.y, rs.h, op);
            dw--; rs.w--;   /* the even remainder rides the RGA */
        } else if (dw & 1) {   /* scaled odd: snap even, remap src width */
            const uint32_t dw0 = dw;
            dw += (dx + dw < (int)ndst->width) ? 1 : -1;
            rs.w = (uint32_t)(((uint64_t)rs.w * dw) / dw0) & ~1u;
            if (rs.w < 2) rs.w = 2;
        }
        /* Y axis - the same rule family on rows (odd src/dst Y and odd
         * height reject; see the gate above). Row peels run AFTER the column
         * peels so the corners stay single-blended: the columns already
         * covered their x-strips for the full (pre-peel) height, and each
         * row below spans only the post-peel width. */
        if ((dy & 1) && !scaled && dh >= 2 && rs.h >= 2) {
            swBlendRow(nsrc, ndst, rs.x, rs.y, dx, dy, rs.w, op);
            dy++; rs.y++; rs.h--; dh--;
        } else if (dy & 1) {   /* scaled both-odd Y: snap both even */
            dy--;
            if (rs.y > 0) rs.y--;
        }
        if ((dh & 1) && !scaled && dh >= 2 && rs.h >= 2) {
            swBlendRow(nsrc, ndst, rs.x, rs.y + rs.h - 1, dx, dy + dh - 1, rs.w, op);
            dh--; rs.h--;   /* the even remainder rides the RGA */
        } else if (dh & 1) {   /* scaled odd height: snap even, remap src h */
            const uint32_t dh0 = dh;
            dh += (dy + dh < (int)ndst->height) ? 1 : -1;
            rs.h = (uint32_t)(((uint64_t)rs.h * dh) / dh0) & ~1u;
            if (rs.h < 2) rs.h = 2;
        }
        const int rgaFmt = rgaFormatOf(nsrc->format);
        rga_buffer_t src = rgaWrapSurface(nsrc, rgaFmt);
        rga_buffer_t dst = rgaWrapSurface(ndst, rgaFmt);
        rga_buffer_t pat;
        memset(&pat, 0, sizeof(pat));
        /* Whole-surface fade (GFXBlitOpt.alpha < 255): the source channel's
         * global opacity - out = src*g + dst*(1 - a*g) on the premultiplied
         * content, scaling (drect) included in the same pass. */
        if (fade != 255)
            src.global_alpha = fade;
        im_rect srect = { rs.x, rs.y, (int)rs.w, (int)rs.h };
        im_rect drect = { dx, dy, (int)dw, (int)dh };
        im_rect prect = {0, 0, 0, 0};
        /* COPY stamps the source raw - Porter-Duff SRC, no dst consult.
         * Everything else composites; the flag set is routed by
         * rgaOverMode (see its comment): premul = the cairo-faithful
         * paper ruling, raw = let the RGA premultiply the source itself. */
        /* GFXBlitOpt.filter: librga exposes IM_INTERP_* usage bits
         * (DEFAULT/LINEAR/CUBIC/AVERAGE), but the field's zero-value
         * contract pins filter==BILINEAR to the historic resting sampler
         * (no interp bits), so GFX_SCALE_NEAREST is honored by the same
         * no-bits path — point-sampled on RGA2-Lite. Setting
         * IM_INTERP_LINEAR for an explicit bilinear is a board-verified
         * change, not a drive-by. */
        int usage = IM_SYNC;
        if (op == GOP_SRC_COPY)
            usage |= IM_ALPHA_BLEND_SRC;
        else if (rgaOverMode == RGA_OVER_RAW)
            usage |= IM_ALPHA_BLEND_SRC_OVER;
        else
            usage |= IM_ALPHA_BLEND_SRC_OVER | IM_ALPHA_BLEND_PRE_MUL;
        /* A tiny 1:1 copy is cheaper on the CPU than one driver roundtrip. */
        const bool trivial = (op == GOP_SRC_COPY) && !scaled && (rs.w * rs.h) < RGA_MIN_BLIT_PIXELS;
        if (!trivial) {
            IM_STATUS st = improcess(src, dst, pat, srect, drect, prect, usage);
            /* librga 1.10 reports success as IM_STATUS_SUCCESS(1); the
             * NOERROR(2) alias some versions use is accepted too. Checking
             * only NOERROR misreads every real success as a failure and
             * re-runs the blit in software (correct output, zero gain). */
            if (st == IM_STATUS_NOERROR || st == IM_STATUS_SUCCESS) {
                /* successes are silent by design - log the FIRST one so a
                 * board run proves the hardware path went live (the log
                 * otherwise only ever shows failures). */
                static bool hwFirstSuccess = false;
                if (!hwFirstSuccess) {
                    hwFirstSuccess = true;
                    LOGI("RGA hw blit FIRST SUCCESS: %s %d,%d-%ux%u -> %d,%d %ux%u",
                         op == GOP_SRC_COPY ? "COPY" : "OVER",
                         rs.x, rs.y, rs.w, rs.h, dx, dy, dw, dh);
                }
                return E_OK;
            }
            /* Autopsy: imcheck_t gives the userspace validation verdict and
             * imStrError_t the human reason; the geometry dump next to it
             * pins which channel/rect the complaint is about. Latch the
             * refusal on the SOURCE surface: an unmodeled rule (odd src-x,
             * odd wstride...) would otherwise re-log every frame a small
             * canvas keeps redrawing - one autopsy per claim, then silent. */
            nsrc->rgaRejected = 1;
            IM_STATUS chk = imcheck_t(src, dst, pat, srect, drect, prect, usage);
            LOGE("RGA improcess=%d(%s) imcheck=%d(%s) %s %d,%d-%dx%d -> %d,%d %ux%u "
                 "src=%ux%u pitch=%u fd=%d dst=%ux%u pitch=%u fd=%d - software fallback",
                 (int)st, imStrError_t(st), (int)chk, imStrError_t(chk),
                 op == GOP_SRC_COPY ? "COPY" : "OVER",
                 rs.x, rs.y, rs.w, rs.h, dx, dy, dw, dh,
                 nsrc->width, nsrc->height, nsrc->pitch, nsrc->primeFd,
                 ndst->width, ndst->height, ndst->pitch, ndst->primeFd);
            /* A scaled blit has no software equivalent here (no SW scaler) -
             * hand it back to the caller. */
            if (scaled)
                return E_ERROR;
        }
    } else if (scaled) {
        /* No scaler without the RGA - same rejection graph_fb.c gives. */
        return E_ERROR;
    }
#else
    if (scaled) return E_ERROR;   /* software-only build has no scaler */
#endif

    /* Software path (RGA off / ineligible / failed - including 1:1 fades it
     * declined; the fade multiplier g is applied per-pixel here, the same
     * math the global_alpha hardware route asks for). */
    uint8_t* pbs = (uint8_t*)nsrc->buffer;
    uint8_t* pbd = (uint8_t*)ndst->buffer;
    LOGV("Blit %p %d,%d-%d,%d -> %p %d,%d buffer=%p->%p",
         nsrc, rs.x, rs.y, rs.w, rs.h, ndst, dx, dy, pbs, pbd);
    pbs += rs.y * nsrc->pitch + rs.x * 4;
    pbd += dy * ndst->pitch + dx * 4;
    const int cpw = rs.w * 4;
    if (op == GOP_SRC_COPY) {
        for (uint32_t y = 0; y < rs.h; y++) {
            memcpy(pbd, pbs, cpw);
            pbs += nsrc->pitch;
            pbd += ndst->pitch;
        }
        return E_OK;
    }
    /* Software premultiplied source-over with whole-source fade g
     * (effAlpha, 255 = no fade) - the same math ssd2351's fallback uses. */
    const uint32_t g = fade;
    for (uint32_t y = 0; y < rs.h; y++) {
        const uint32_t* ps = (const uint32_t*)pbs;
        uint32_t* pd = (uint32_t*)pbd;
        for (uint32_t x = 0; x < rs.w; x++) {
            const uint32_t sa = ((ps[x] >> 24) * g + 127) / 255;
            if (sa == 255 && g == 255) { pd[x] = ps[x]; continue; }
            if (sa == 0) continue;               /* keep destination */
            const uint32_t ia = 255 - sa, sb = ps[x], db = pd[x];
            /* out.rgb = (src.rgb*g + dst.rgb*ia + 127)/255 with sa = a*g/255
             * - premultiplied source-over under whole-source fade g */
            const uint32_t ob  = (((sb     & 0xFF) * g + (db     & 0xFF) * ia + 127) / 255);
            const uint32_t og  = (((sb >> 8) & 0xFF) * g + ((db >> 8) & 0xFF) * ia + 127) / 255;
            const uint32_t orr = (((sb >> 16) & 0xFF) * g + ((db >> 16) & 0xFF) * ia + 127) / 255;
            const uint32_t out = 0xFF000000u | ob | (og << 8) | (orr << 16);
            pd[x] = out;
        }
        pbs += nsrc->pitch;
        pbd += ndst->pitch;
    }
    return E_OK;
}

int32_t GFXBatchBlit(GFXHANDLE dstsurface, const GFXPoint* dest_point,
                     GFXHANDLE srcsurface, const GFXRect* srcrects) {
    return 0;
}

int32_t GFXDestroySurface(GFXHANDLE surface) {
    SURFACE* gfx = (SURFACE*)surface;
    if (primary == gfx) primary = nullptr;
    if (isPoolSlot(gfx)) {
        /* Recycle: the dumb buffer, its mmap and its prime fd stay alive -
         * no kernel GEM churn. The RGA registration is claim-scoped: the
         * next claim re-registers with its own geometry. */
#ifdef HAVE_RGA
        rgaUnregisterSurface(gfx);
#endif
        gfx->used = 0;
        LOGI("surface %p (pool slot %d) recycled live=%d",
             gfx, (int)(gfx - &poolSurfaces[0]), --liveSurfaces);
        return E_OK;
    }
    modeset_destroy_fb(drmFD, gfx);
    free(gfx);
    LOGI("surface %p destroyed live=%d", gfx, --liveSurfaces);
    return E_OK;
}
