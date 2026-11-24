#include <cdtypes.h>
#include <cdgraph.h>
#include <cdinput.h>
#include <cdlog.h>
#include <stdlib.h>
#include <X11/Xlib.h>
#include <X11/keysym.h>
#include <X11/Xatom.h>
#include <X11/Xutil.h>
#include <X11/cursorfont.h>
#ifdef HAVE_XCURCOR_H
#include <X11/Xcursor/Xcursor.h>
#endif
#include <sys/ipc.h>
#include <pthread.h>
#include <string.h>
#include <strings.h>
#include <linux/input.h>
#if HAVE_SYS_PRCTL_H
#include <sys/prctl.h>
#include <sys/mman.h>
#elif HAVE_LINUX_PRCTL_H
#include <linux/prctl.h>
#endif
#include <time.h>
#include <pixman.h>
#ifdef HAVE_XRENDER_H
#include <X11/extensions/Xrender.h>
#endif
static Display*x11Display= NULL;       /*drawing connection — main thread only*/
static Display*x11EventDisplay= NULL;  /*dedicated event connection — X11EventProc only*/
static pthread_t xEventThreadId = 0;      // X11EventProc thread; joined in onExit()
static volatile int xEventRunning = 0;    // its loop flag; cleared by onExit()
static Window x11Window = 0;
static Visual *x11Visual = NULL;
static Atom WM_DELETE_WINDOW;
static GC mainGC = 0;                    /*on x11Display (drawing)*/
static GC eventGC = 0;                   /*on x11EventDisplay (Expose restores)*/
static volatile int x11RefreshPending = 0; /*latched by ConfigureNotify (event thread), consumed by GFXFlip (main)*/
static XImage*mainSurface = NULL;
static Pixmap x11Pixmap;

/* ---- frame-batched present (flicker fix) ----
 * A multi-window compose (activity transition: lower window + fading window
 * / exit ghost) used to CopyArea pixmap->window after EACH window's blit.
 * The server applies requests as they arrive, so every animation frame had
 * an intermediate on-screen state with the entering window absent — invisible
 * on a local socket where the copies land in one write, but on a forwarded
 * (SSH -X) display the interleaved mask/composite requests stretch that
 * intermediate state to real milliseconds: the window visibly blinks off
 * and on every frame. Blits now write the pixmap and only ACCUMULATE the
 * dirty rect; GFXFlip (the frame boundary, after all windows are composited)
 * issues the single CopyArea. Main thread only, like the rest of the
 * drawing connection. The event connection's Expose restores keep their own
 * immediate copy — never route them here: cross-thread + unlocked statics
 * would be a data race, and a stale restore frame self-heals at the flip. */
static int frameDirtyAny = 0;
static int frameDirtyX, frameDirtyY, frameDirtyW, frameDirtyH; /* union bbox, window coords */

static void frameMarkDirty(int wx, int wy, int w, int h) {
    if (w <= 0 || h <= 0) return;
    if (!frameDirtyAny) {
        frameDirtyX = wx; frameDirtyY = wy; frameDirtyW = w; frameDirtyH = h;
        frameDirtyAny = 1;
        return;
    }
    const int x2 = wx + w, y2 = wy + h;
    const int ox2 = frameDirtyX + frameDirtyW, oy2 = frameDirtyY + frameDirtyH;
    if (wx < frameDirtyX) frameDirtyX = wx;
    if (wy < frameDirtyY) frameDirtyY = wy;
    if (x2 > ox2) frameDirtyW = x2 - frameDirtyX; else frameDirtyW = ox2 - frameDirtyX;
    if (y2 > oy2) frameDirtyH = y2 - frameDirtyY; else frameDirtyH = oy2 - frameDirtyY;
}

/* ---- XRender server-side compositing (remote-X friendly) ----
 * With Render present, GFXBlit into the main surface uploads only the
 * SOURCE's changed rect into that source's own server pixmap and blends
 * server-side (XRenderComposite): static lower windows never re-ship their
 * pixels during an animation above them, and a whole-window fade costs one
 * 4-byte mask refill + a Composite request instead of the full rect every
 * frame. Without Render the classic path (client composite + XPutImage)
 * runs unchanged. Premultiplied matches: CDROID ARGB32 is premultiplied,
 * Render expects the same; GOP_SRC_COPY -> PictOpSrc, GOP_SRC_OVER ->
 * PictOpOver. Coordinates are ints, same as the classic path. */
#ifdef HAVE_XRENDER_H
static int xrAvailable = 0;
static Picture xrMainPic = 0;            /* Picture over x11Pixmap (the frame) */
static XRenderPictFormat* xrSrcFmt = NULL; /* standard ARGB32 for sources   */
static Picture xrMaskPic = 0;            /* 1x1 A8 mask, process-lifetime    */
static Pixmap  xrMaskPixmap = 0;
static uint8_t xrMaskAlpha = 0;          /* what the mask currently holds    */
static GC xrGC = 0;                      /* for 32-deep slot pixmaps (a GC is
                                            depth-bound to its creation drawable;
                                            mainGC belongs to the 24-deep window
                                            and BadMatch'es on 32-deep targets) */

typedef struct { XImage*img; Pixmap pm; Picture pic; XImage*up;
                 /* Content-dirty model, per-RECT: each blit rect remembers
                  * the EXACT content hash of its own last upload; a blit
                  * ships pixels only when ITS rect's hash differs or the
                  * rect was never uploaded (cache miss). A whole-surface
                  * fingerprint starves the later rects of a multi-rect
                  * frame: the first blit consumes the epoch fingerprint
                  * (fp == stored, rect resident) and its siblings then
                  * compare equal and never upload — a ticking clock froze
                  * half-drawn. Rect-inequality-only (the older model)
                  * re-uploaded every blit of alternating damage rects
                  * (~1MB queued per navigation on a thin link), and 1/64
                  * sampling could miss sparse changes. Per-rect exact
                  * hashes give both: static content never re-ships (a fade
                  * frame costs only the mask fill), changed content always
                  * does. Over 16 distinct live rects the cache evicts
                  * round-robin — worst case degrades to always-upload,
                  * never to a stale skip. */
                 struct { int x, y, w, h; unsigned long hsh; } rh[16];
                 int rhNext; } XRSlot;
#define XR_SLOTS 24
static XRSlot xrSlots[XR_SLOTS];
/* Cold-start flag: 0 until the first composite is ever queued. Progressive
 * strips are legal ONLY while it is 0 — the window is still blank, there is
 * no content to protect and no interaction to starve. Once anything has
 * been composited, every upload must land ATOMICALLY (full rect, then
 * composite, then present at GFXFlip): mid-session strips showed the
 * top-down fill fighting page transitions (two pages overlapping) and each
 * strip's XFlush blocked the UI thread on a slow link ("completely
 * unusable"). */
static int xrEverComposited = 0;

/* Exact content hash of one blit rect (equal content => equal hash; the
 * caller skips the XPutImage when it matches). Runs on every blit, so the
 * fold is eight parallel accumulators instead of one dependent multiply
 * per byte; the byte loop remains for the < 8 byte row tail. */
static unsigned long xrRectHash(XImage*img, const GFXRect*rs) {
    uint64_t h = 1469598103934665603ULL;
    const uint64_t prime = 1099511628211ULL;
    const uint8_t* base = (const uint8_t*)img->data;
    for (int y = 0; y < rs->h; y++) {
        const uint8_t* p = base + (size_t)(rs->y + y) * img->bytes_per_line
                             + (size_t)rs->x * 4;
        size_t left = (size_t)rs->w * 4;
        uint64_t acc[8];
        for (int k = 0; k < 8; k++) acc[k] = h;
        int k = 0;
        while (left >= sizeof(uint64_t)) {
            uint64_t v;
            memcpy(&v, p, sizeof(v));
            acc[k] = (acc[k] ^ v) * prime;
            p += sizeof(uint64_t);
            left -= sizeof(uint64_t);
            if (++k == 8) k = 0;
        }
        for (k = 0; k < 8; k++) h = (h ^ acc[k]) * prime;
        while (left--) { h ^= *p++; h *= prime; }
    }
    return (unsigned long)h;
}

static XRSlot* xrSlot(XImage*img) {
    for (int i = 0; i < XR_SLOTS; i++) if (xrSlots[i].img == img) return &xrSlots[i];
    for (int i = 0; i < XR_SLOTS; i++) {
        if (xrSlots[i].img == NULL) {
            xrSlots[i].img = img;
            xrSlots[i].pm = XCreatePixmap(x11Display, x11Window, img->width, img->height, 32);
            xrSlots[i].pic = XRenderCreatePicture(x11Display, xrSlots[i].pm, xrSrcFmt, 0, NULL);
            /* 32-deep upload shell over the SAME client buffer: the surface
             * XImage carries DefaultDepth (24) but the slot pixmap is 32 —
             * XPutImage demands matching depths (BadMatch otherwise). A hand
             * rolled shell (the no-display GFXCreateSurface pattern) shares
             * the pixels, owns nothing, frees with free(). */
            XImage* up = (XImage*)calloc(1, sizeof(XImage));
            up->width = img->width;
            up->height = img->height;
            up->depth = 32;
            up->bits_per_pixel = 32;
            up->format = ZPixmap;
            up->byte_order = img->byte_order;
            up->bitmap_unit = img->bitmap_unit;
            up->bitmap_bit_order = img->bitmap_bit_order;
            up->bitmap_pad = 32;
            up->bytes_per_line = img->bytes_per_line;
            up->data = img->data;
            xrSlots[i].up = up;
            memset(xrSlots[i].rh, 0, sizeof(xrSlots[i].rh));
            xrSlots[i].rhNext = 0;       /* empty cache: first blit uploads */
            return &xrSlots[i];
        }
    }
    return NULL;   /* table full: caller falls back to the classic path */
}
static void xrSlotFree(XImage*img) {
    for (int i = 0; i < XR_SLOTS; i++) {
        if (xrSlots[i].img == img) {
            XRenderFreePicture(x11Display, xrSlots[i].pic);
            XFreePixmap(x11Display, xrSlots[i].pm);
            free(xrSlots[i].up);   /* shell only; pixels belong to the surface */
            xrSlots[i].img = NULL;
        }
    }
}
static void xrInit() {
    int ev, er;
    if (!XRenderQueryExtension(x11Display, &ev, &er)) return;
    xrSrcFmt = XRenderFindStandardFormat(x11Display, PictStandardARGB32);
    XRenderPictFormat* dstFmt = XRenderFindVisualFormat(x11Display, x11Visual);
    if (xrSrcFmt == NULL || dstFmt == NULL) return;
    xrMainPic = XRenderCreatePicture(x11Display, x11Pixmap, dstFmt, 0, NULL);
    XRenderPictFormat* a8 = XRenderFindStandardFormat(x11Display, PictStandardA8);
    xrMaskPixmap = XCreatePixmap(x11Display, x11Window, 1, 1, 8);
    XRenderPictureAttributes pa;
    pa.repeat = True;   /* a 1x1 mask without CPRepeat samples as 0 outside its single pixel */
    xrMaskPic = XRenderCreatePicture(x11Display, xrMaskPixmap, a8, CPRepeat, &pa);
    xrAvailable = (xrMainPic != 0 && xrMaskPic != 0);
    if (xrAvailable) {
        Pixmap tmp = XCreatePixmap(x11Display, x11Window, 1, 1, 32);
        xrGC = XCreateGC(x11Display, tmp, 0, NULL);
        XFreePixmap(x11Display, tmp);
    }
    LOGI("XRender server-side compositing %s", xrAvailable ? "ON" : "OFF (fallback)");
}
static void xrSetMask(uint8_t alpha) {
    if (alpha == xrMaskAlpha) return;
    XRenderColor c = {.alpha = (uint16_t)alpha << 8};
    XRenderFillRectangle(x11Display, PictOpSrc, xrMaskPic, &c, 0, 0, 1, 1);
    xrMaskAlpha = alpha;
}
#endif /* HAVE_XRENDER_H */
static void* X11EventProc(void*p);
static GFXRect screenMargin= {0}; //{60,0,60,0};

/* Surface pixel buffers of this size or larger bypass the malloc arena.
 * Window canvases are multi-MB and churn constantly (open/close/resize),
 * and freed arena holes of interleaved sizes never return to the OS — on
 * long UI sweeps that residency, not live data, dominates RSS growth
 * (deskclock 7h soak + massif + heaptrack, 2026-09-28). Page-aligned
 * anonymous mmap frees to the OS at once on destroy and arrives
 * pre-zeroed, preserving the calloc semantics the pixman/XPutImage paths
 * rely on. */
#define GFX_SURFACE_MMAP_MIN (512*1024)

static char* surface_buffer_alloc(uint32_t bytes) {
    if (bytes >= GFX_SURFACE_MMAP_MIN) {
        void* p = mmap(NULL, bytes, PROT_READ | PROT_WRITE,
                       MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        return p == MAP_FAILED ? NULL : (char*)p;
    }
    return (char*)calloc(1, bytes);
}

static void surface_buffer_free(void* p, uint32_t bytes) {
    if (p == NULL) return;
    if (bytes >= GFX_SURFACE_MMAP_MIN) munmap(p, bytes);
    else free(p);
}
#define USE_PIXMAN 1
#define SENDKEY(k,down) {InjectKey(EV_KEY,k,down);}
#if 1
   #define SENDMOUSE(time,x,y)  {\
      InjectABS(time,EV_ABS,ABS_MT_TRACKING_ID,12);\
      InjectABS(time,EV_ABS,ABS_MT_POSITION_X,x);\
      InjectABS(time,EV_ABS,ABS_MT_POSITION_Y,y);\
      InjectABS(time,EV_ABS,SYN_MT_REPORT,0);\
      InjectABS(time,EV_SYN,SYN_REPORT,0);}

/*   #define SENDMOUSE(time,x,y)  {\
      InjectABS(time,EV_ABS,ABS_X,x);\
      InjectABS(time,EV_ABS,ABS_Y,y);\
      InjectABS(time,EV_SYN,SYN_REPORT,0);}*/
#else
   #define SENDMOUSE(time,x,y)  {\
      InjectREL(time,EV_REL,REL_X,x);\
      InjectREL(time,EV_REL,REL_Y,y);\
      InjectREL(time,EV_SYN,SYN_REPORT,0);}
#endif
static void InjectKey(int type,int code,int value) {
    INPUTEVENT i = {0};
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC,&ts);
    i.tv_sec = ts.tv_sec;
    i.tv_usec= ts.tv_nsec/1000;
    i.type = type;
    i.code = code;
    i.value= value;
    i.device = INJECTDEV_KEY;
    InputInjectEvents(&i,1,1);
}
static void InjectABS(unsigned long time,int type,int axis,int value) {
    INPUTEVENT i= {0};
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC,&ts);
    i.tv_sec = ts.tv_sec;
    i.tv_usec= ts.tv_nsec/1000;
    i.type = type;
    i.code = axis;
    i.value= value;
    i.device = INJECTDEV_TOUCH;
    InputInjectEvents(&i,1,1);
}
static void InjectREL(unsigned long time,int type,int axis,int value) {
    INPUTEVENT i= {0};
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC,&ts);
    i.tv_sec = ts.tv_sec;
    i.tv_usec= ts.tv_nsec/1000;
    i.type = type;
    i.code = axis;
    i.value= value;
    i.device = INJECTDEV_MOUSE;
    InputInjectEvents(&i,1,1);
}

/* X11_POINTER_MODE selects how the X pointer is forwarded down the input
   pipe: "touch" (default) keeps the synthetic multi-touch device used since
   forever; "mouse" feeds INJECTDEV_MOUSE instead — BTN_LEFT/MIDDLE/RIGHT
   + absolute position + REL_WHEEL — so the framework classifies a real
   MouseDevice (INPUT_DEVICE_CLASS_CURSOR) and apps get mouse semantics
   (hover moves, secondary buttons, wheel scrolling).*/
/*Touch-sensor emulation bounds (window-local). Out-of-window during a
  button-held drag = finger slid off the physical sensor: lift (BTN_TOUCH=0,
  no position report — a controller goes silent off-sensor), and re-entry
  while still held = a fresh contact (BTN_TOUCH=1). This mirrors what real
  panels do, so apps behave identically on X11 and on hardware whose
  controller drops the contact at the sensor edge.*/
static int sensorWidth = 0, sensorHeight = 0;
static int outOfSensor = 0; /* contact lifted by slide-out; button may still be held */

static int pointerIsOutsideSensor(int x, int y) {
    return sensorWidth <= 0 || x < 0 || y < 0 || x >= sensorWidth || y >= sensorHeight;
}

static int pointerModeIsMouse() {
    static int mode = -1;
    if (mode < 0) {
        const char* s = getenv("X11_POINTER_MODE");
        mode = (s && (strcasecmp(s, "mouse") == 0 || atoi(s) != 0)) ? 1 : 0;
        LOGI("X11_POINTER_MODE=%s", mode ? "mouse" : "touch");
    }
    return mode;
}
/*Absolute pointer update on the inject-mouse device. Window-local coords
  are the virtual-screen coords (same reasoning as SENDMOUSE above).*/
#define SENDPOINTER(x,y) { \
    InjectREL(0,EV_ABS,ABS_X,(x));  \
    InjectREL(0,EV_ABS,ABS_Y,(y));  }
#define SENDBUTTON(code,down) InjectREL(0,EV_KEY,(code),(down))
#define SYNCHRONIZE()          InjectREL(0,EV_SYN,SYN_REPORT,0)
#define SENDWHEEL(delta)    { InjectREL(0,EV_REL,REL_WHEEL,(delta)); SYNCHRONIZE(); }
static void onExit() {
    LOGD("X11 Graph shutdown(x11Display=%p x11EventDisplay=%p)!",x11Display,x11EventDisplay);
    if(x11Display) {
        Display* evd = x11EventDisplay ? x11EventDisplay : x11Display;
        // Stop the X11 event thread BEFORE tearing the display down: it sits
        // blocked in XNextEvent, and XCloseDisplay below frees the xcb state
        // it dereferences (valgrind: invalid write in xcb_wait_for_event).
        // pthread_cancel alone hangs the join (XNextEvent blocks inside xcb
        // mutexes, away from cancellation points) — clear the loop flag and
        // WAKE the blocked read instead. The wake rides ExposureMask: with
        // the split connections only the event connection selected anything,
        // so a NoEventMask SendEvent (window-creator delivery) would land on
        // the drawing connection's dead queue.
        if (xEventThreadId) {
            xEventRunning = 0;
            XEvent wake;
            memset(&wake, 0, sizeof(wake));
            wake.type = ClientMessage;
            wake.xclient.window = x11Window;
            wake.xclient.format = 32;
            XSendEvent(evd, x11Window, False, ExposureMask, &wake);
            XFlush(evd);
            pthread_join(xEventThreadId, NULL);
            xEventThreadId = 0;
        }
        XFreePixmap(x11Display,x11Pixmap);
        XFreeGC(x11Display,mainGC);
        if (eventGC) {
            XFreeGC(x11EventDisplay,eventGC);
            eventGC = 0;
        }
        XSelectInput(evd,x11Window,0);
        /* Land the attr change NOW: this rides the EVENT connection, whose
         * output only flushes at its close below — by then the drawing
         * connection's destroy (issued next) has already killed the XID
         * server-side, and the stale SelectInput reports BadWindow (opcode 2)
         * during the event connection's teardown sync. Same cross-connection
         * ordering rule as the destroy's XSync below. */
        XFlush(evd);
        XDestroyWindow(x11Display,x11Window);
        /* Sync the destroy before the creator connection closes: the window
         * was created on the EVENT display (GFXInit), and closing that
         * connection auto-destroys it server-side. Without this sync the
         * queued destroy on the drawing connection lands on the dead XID and
         * the BadWindow error surfaces in the XCloseDisplay(XSync) below —
         * the X default error handler then exit(1)s the app instead of the
         * graceful exit(0) (every scripted/auto-test exit died this way). */
        XSync(x11Display, False);
        if (x11EventDisplay) {
            XCloseDisplay(x11EventDisplay);
            x11EventDisplay = NULL;
        }
        XCloseDisplay(x11Display);
        x11Display = NULL;
    }
}

int32_t GFXInit() {
    if(x11Display)return E_OK;
    XInitThreads();
    x11Display = XOpenDisplay(NULL);
    if(x11Display) {
        /* xEventThreadId is joinable: onExit() cancels+joins it before
           XCloseDisplay (the detached variant raced the exit handlers and
           died on freed xcb state). */
        XSetWindowAttributes winattrs;
        XGCValues values;
        XSizeHints sizehints;
        int width,height;
        int screen = DefaultScreen(x11Display);
        const char*strMargin = getenv("SCREEN_MARGINS");
        const char* DELIM = ",;";
        if(strMargin){
            char *sm = strdup(strMargin);
            char*token = strtok(sm,DELIM);
            screenMargin.x = atoi(token);
            token = strtok(NULL,DELIM);
            screenMargin.y = atoi(token);
            token = strtok(NULL,DELIM);
            screenMargin.w = atoi(token);
            token = strtok(NULL,DELIM);
            screenMargin.h = atoi(token);
            free(sm);
        }
        x11Visual = DefaultVisual(x11Display, screen);
        GFXGetDisplaySize(0,&width,&height);
        width += screenMargin.x + screenMargin.w;
        height+= screenMargin.y + screenMargin.h;
        Window rootWindow = RootWindow(x11Display, screen);
        /*Dedicated event connection: X11EventProc parks in XNextEvent, and
          sharing one Display between that thread and the main thread's
          drawing deadlocks the main thread inside libX11 (reply/event race
          on the shared connection's stream — XInitThreads does not make
          that pattern live). The WINDOW is created on the event connection:
          a WM's WM_DELETE rides a NoEventMask SendEvent, which the server
          delivers to the window's creator — it must land in the queue
          X11EventProc reads, not the drawing connection's (never drained).
          Both connections talk to the same server; the pixmap/GC/window
          XIDs are server-side objects usable from either. The drawing
          connection selects nothing, so nothing ever queues on it. Expose/
          ConfigureNotify draw through eventGC; FillRect/Blit/Present stay
          on mainGC. When the second open fails, fall back to the legacy
          shared-connection mode (XInitThreads-only).*/
        x11EventDisplay = XOpenDisplay(NULL);
        if (x11EventDisplay == NULL) {
            /*Handoff item 1: treat as init failure. The first open succeeded,
              so this ~never fires; silently falling back to the shared
              single-connection mode would resurrect the very deadlock this
              split exists to kill. Bail to offscreen mode (== missing
              DISPLAY), which GFXCreateSurface's no-display branch serves.*/
            LOGE("graph_xlib: event-connection XOpenDisplay failed — offscreen mode");
            XCloseDisplay(x11Display);
            x11Display = NULL;
            atexit(onExit);
            return E_OK;
        }
        Display* evd = x11EventDisplay;
        x11Window=XCreateSimpleWindow(evd, rootWindow, 0, 0,width,height,
                    1, BlackPixel(x11Display, screen), WhitePixel(x11Display, screen));
        /*The window IS the touch sensor for the injected bridge (touch mode):
         * slide-out detection needs its bounds. WM resizes are not tracked —
         * the app sizes its own window (GFXGetDisplaySize) and recreates it
         * on config changes, which re-runs this init.*/
        sensorWidth = width;
        sensorHeight = height;
        /*Cross-connection ordering: the two sockets' request streams have NO
          server-side ordering, so every request below that references the
          window's XID from the DRAWING connection (CreatePixmap/CreateGC)
          must wait until the server has actually processed CreateWindow —
          one init-time round trip buys that (a flush is not enough).*/
        XSync(evd, False);
        x11Pixmap = XCreatePixmap(x11Display, x11Window, width, height,DefaultDepth(x11Display, screen));
#ifdef HAVE_XRENDER_H
        xrInit();
#endif
        WM_DELETE_WINDOW = XInternAtom(x11Display, "WM_DELETE_WINDOW", False);
        XSetWMProtocols(evd,x11Window, &WM_DELETE_WINDOW, 1);
        /* graphics_exposures off: XCopyArea ship-once/XRender compositing runs
         * per frame, and the drawing connection's queue has no reader since
         * X11EventProc got its own Display (01e7123b3) — each default-on
         * NoExpose event XEnq'd on x11Display leaked ~200B forever (the
         * 11-05 5-app leak: +620KB/min measured). */
        values.graphics_exposures = False;
        mainGC = XCreateGC(x11Display,x11Window,GCGraphicsExposures, &values);
        eventGC = XCreateGC(x11EventDisplay,x11Window,GCGraphicsExposures, &values);
        /* Black window background — the empty-task-area backdrop at the X
         * level: the server paints it at map and on every Expose itself,
         * so never-presented sparse areas are uniformly black (the app
         * window's default background flickered WHITE against the
         * zero-black primary: startup flapped black -> white -> content). */
        XSetWindowBackground(x11Display, x11Window, BlackPixel(x11Display, screen));
        XSelectInput(evd, x11Window, ExposureMask | KeyPressMask|KeyReleaseMask |ResizeRedirectMask|
                     ButtonPressMask | ButtonReleaseMask | PointerMotionMask | Button1MotionMask | Button2MotionMask );
        XMapWindow(evd,x11Window);
#ifdef HAVE_XCURCOR_H
        GFXHANDLE hcur = GFXCreateCursor(NULL);
        GFXAttachCursor(hcur);
        GFXMoveCursor(100,200);
#endif
        /*Round trip (not just flush): the pixmap/GC above live on the drawing
          connection, while X11EventProc's Expose restore XCopyArea's from the
          pixmap on the EVENT connection — they must exist server-side before
          that thread can ever run.*/
        XSync(x11Display, False);
        LOGI("screenMargin=(%d,%d,%d,%d)[%s]",screenMargin.x,screenMargin.y,screenMargin.w,screenMargin.h,strMargin);
        pthread_create(&xEventThreadId,NULL,X11EventProc,NULL);
    }
    atexit(onExit);
    return E_OK;
}

static const uint32_t arrow_cursor_24x24_data[24 * 24] = {
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    // 第7–10行：箭头左侧斜边
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    // 第11–13行：箭头主体（主轮廓）
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    // 第14–17行：箭头右侧斜边 + 尖端
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    // 第18–24行：底部空白
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000
};
#ifndef MAX
#define MAX(x,y) ((x)>(y)?(x):(y))
#endif
GFXHANDLE GFXCreateCursor(const GFXCursorImage*cursorImage){
#ifdef HAVE_XCURCOR_H
    XcursorImage ximg;
    ximg.version = XCURSOR_IMAGE_VERSION;
    if(cursorImage){
        ximg.size = MAX(cursorImage->width,cursorImage->height);
        ximg.width= cursorImage->width;
        ximg.height= cursorImage->height;
        ximg.xhot = cursorImage->hotX;
        ximg.yhot = cursorImage->hotY;
        ximg.delay= cursorImage->delay;
        ximg.pixels=cursorImage->pixels;
    }else{
        ximg.size = 24;
        ximg.width= 24;
        ximg.height= 24;
        ximg.xhot = 0;
        ximg.yhot = 0;
        ximg.delay= 0;
        ximg.pixels=arrow_cursor_24x24_data;
    }
    Cursor cursor = XcursorImageLoadCursor(x11Display,&ximg);
    XDefineCursor(x11Display, x11Window, cursor);
    return (GFXHANDLE)cursor;
#else
    return (GFXHANDLE)0;
#endif
}
void GFXAttachCursor(GFXHANDLE cursorHandle){
    if(cursorHandle!=NULL)
        XDefineCursor(x11Display, x11Window, (Cursor)(cursorHandle));
    else
        XUndefineCursor(x11Display, x11Window);
}

void GFXMoveCursor(int32_t xPos,int32_t yPos){
#ifdef HAVE_XCURCOR_H
    XWarpPointer(x11Display,None,None,0,0,1,1,xPos,yPos);
#endif
}

void GFXDestroyCursor(GFXHANDLE cursorHandle){
#ifdef HAVE_XCURCOR_H
    XFreeCursor(x11Display,(Cursor)cursorHandle);
#endif
}

int32_t GFXGetDisplaySize(int dispid,uint32_t*width,uint32_t*height) {
    const char*env = getenv("SCREEN_SIZE");
    if(env==NULL) {
        /*min(real display, 1280x720): a forwarded multi-monitor span must not
          open a window covering the whole desktop (disrupts normal work),
          while a small Xvfb must not be clipped to the conventional size.
          The pointer-domain/app-screen mismatch on oversized desktops (rest
          positions reading as screen edges) is neutralized at the consumer:
          InputEventSource::needCancel skips injected pseudo-touch devices,
          so no phantom ACTION_CANCEL lands after UP. SCREEN_SIZE overrides
          both. */
        *width = 1280;
        *height= 720;
        if(x11Display != NULL) {
            const int screen = DefaultScreen(x11Display);
            const int dw = XDisplayWidth(x11Display, screen);
            const int dh = XDisplayHeight(x11Display, screen);
            if(dw > 0 && dh > 0) {
                if((uint32_t)dw < *width)  *width  = (uint32_t)dw;
                if((uint32_t)dh < *height) *height = (uint32_t)dh;
            }
        }
    } else {
        *width =atoi(env)- screenMargin.x - screenMargin.w;
        env = strpbrk(env,"x*,");
        if((*width <= 0)||(env == NULL))exit(-1);
        *height = atoi(env+1)- screenMargin.y - screenMargin.h;
        if(*height <= 0)exit(-1);
    }
    return E_OK;
}

int32_t GFXGetDisplayCount() {
    return 1;
}

int32_t GFXLockSurface(GFXHANDLE surface,void**buffer,uint32_t*pitch) {
    XImage*img = (XImage*)surface;
    *buffer = img->data;
    *pitch  = img->bytes_per_line;
    return 0;
}

int32_t GFXGetSurfaceInfo(GFXHANDLE surface,uint32_t*width,uint32_t*height,int32_t *format) {
    XImage*img = (XImage*)surface;
    *width = img->width;
    *height= img->height;
    if(format)*format = GPF_ARGB;
    return E_OK;
}

int32_t GFXUnlockSurface(GFXHANDLE surface) {
    return 0;
}


/*Present a LOGICAL-screen rect of the main surface. The main-surface buffer
  holds the logical screen at origin (0,0) — the core wraps it as a w*h
  ImageSurface with no margins — while the X window/pixmap embed it at the
  margin offset. Pixels cross the wire ONCE (PutImage into the pixmap); the
  window is brought current with XCopyArea — a server-side copy, free over
  remote/forwarded X. (The historical second XPutImage into the window
  shipped every rect's pixels twice: on a 2-6MB/s SSH link one 2.4MB frame
  stalled the UI thread for seconds — "slower than a slideshow".)*/
static void X11Present(int x,int y,int w,int h) {
    if(x11Display==NULL || mainSurface==NULL) return;
    XPutImage(x11Display,x11Pixmap,mainGC,mainSurface,x,y,
              x+screenMargin.x,y+screenMargin.y,w,h);
    frameMarkDirty(x+screenMargin.x,y+screenMargin.y,w,h); /*presented at GFXFlip*/
}

static pixman_color_t argb32_to_pixman_color(uint32_t argb) {
    pixman_color_t color;
    /* & binds LOOSER than * and /: the unparenthesized form parsed as
     * (channel) & (0xFF*0xFFFF/0xFF) — 0xFF000000 came out ~0-alpha full
     * RED (the birth fill painted the screen red). */
    color.alpha = ((argb >> 24) & 0xFF) * 0xFFFF / 0xFF; // Alpha: 0-255 -> 0-65535
    color.red   = ((argb >> 16) & 0xFF) * 0xFFFF / 0xFF; // Red: 0-255 -> 0-65535
    color.green = ((argb >> 8)  & 0xFF) * 0xFFFF / 0xFF; // Green: 0-255 -> 0-65535
    color.blue  = ((argb >> 0)  & 0xFF) * 0xFFFF / 0xFF; // Blue: 0-255 -> 0-65535
    return color;
}

int32_t GFXFillRect(GFXHANDLE surface,const GFXRect*rect,uint32_t color,GFXOp op) {
    XImage*img = (XImage*)surface;
    uint32_t x,y;
    GFXRect rec= {0,0,0,0};
    rec.w = img->width;
    rec.h = img->height;
    if(rect)rec = *rect;
    LOGV("FillRect %p %d,%d-%d,%d color=0x%x pitch=%d",img,rec.x,rec.y,rec.w,rec.h,color,img->bytes_per_line);
    if (op == GOP_SRC_OVER) {
        const uint32_t sa = (color >> 24) & 0xFF;
#ifdef HAVE_XRENDER_H
        /* Server-side constant blend on the main picture: one color
         * request, no source picture, no filter, no pixel upload — the
         * dim-veil primitive (huge on remote/forwarded X). This branch IS
         * a ship-layer write (it paints the server pixmap directly), so it
         * carries the screenMargin itself exactly like GFXBlit's XRender
         * composite; the client-side tiers below stay surface-local and
         * let X11Present translate. XRenderColor channels are PREMULTIPLIED
         * (Render spec; cairo copies its *_short fields verbatim): scale
         * x0x101 from the contract's premultiplied color, no division. */
        if (xrAvailable && surface == mainSurface) {
            XRenderColor xc;
            xc.alpha = (uint16_t)(sa * 0x101u);
            xc.red   = (uint16_t)(((color >> 16) & 0xFF) * 0x101u);
            xc.green = (uint16_t)(((color >>  8) & 0xFF) * 0x101u);
            xc.blue  = (uint16_t)((( color        & 0xFF) * 0x101u));
            XRenderFillRectangle(x11Display, PictOpOver, xrMainPic, &xc,
                                 rec.x + screenMargin.x, rec.y + screenMargin.y,
                                 rec.w, rec.h);
            frameMarkDirty(rec.x + screenMargin.x, rec.y + screenMargin.y,
                           rec.w, rec.h); /*presented at GFXFlip*/
            return E_OK;
        }
#endif
#ifdef USE_PIXMAN
        /* Client-side blend into the XImage; X11Present ships it (and owns
         * the margin). pixman_color_t is PREMULTIPLIED as well (cairo fills
         * it with its *_short; pixman packs the fields raw): scale x0x101,
         * no un-premultiply. */
        pixman_color_t pmcolor;
        pmcolor.alpha = (uint16_t)(sa * 0x101u);
        pmcolor.red   = (uint16_t)(((color >> 16) & 0xFF) * 0x101u);
        pmcolor.green = (uint16_t)(((color >>  8) & 0xFF) * 0x101u);
        pmcolor.blue  = (uint16_t)((( color        & 0xFF) * 0x101u));
        pixman_rectangle16_t rec16={rec.x,rec.y,rec.w,rec.h};
        pixman_image_t *src_image = pixman_image_create_bits(PIXMAN_a8r8g8b8, img->width, img->height, (uint32_t*)img->data, img->bytes_per_line);
        pixman_image_fill_rectangles(PIXMAN_OP_OVER, src_image, &pmcolor, 1, &rec16);
        pixman_image_unref(src_image);
#else
        /* Premultiplied src-over blend loop (alpha channel kept honest). */
        uint8_t* fb = (uint8_t*)img->data + (size_t)img->bytes_per_line*rec.y + (size_t)rec.x*4;
        const uint32_t inv = 255 - sa;
        const uint32_t sr = (color >> 16) & 0xFF, sg = (color >> 8) & 0xFF, sb = color & 0xFF;
        for(y=0; y<rec.h; y++) {
            uint32_t* row = (uint32_t*)fb;
            for(x=0; x<rec.w; x++) {
                const uint32_t d = row[x];
                row[x] = ((sa + ((((d >> 24) & 0xFF) * inv + 127) / 255)) << 24)
                       | ((((sr + (((d >> 16) & 0xFF) * inv + 127) / 255)) & 0xFF) << 16)
                       | ((((sg + (((d >> 8)  & 0xFF) * inv + 127) / 255)) & 0xFF) << 8)
                       | ( ((sb + (( d        & 0xFF) * inv + 127) / 255)) & 0xFF);
            }
            fb += img->bytes_per_line;
        }
#endif
        if(surface==mainSurface) {
            X11Present(rec.x,rec.y,rec.w,rec.h);
        }
        return E_OK;
    }
#ifndef USE_PIXMAN
    uint32_t*fb = (uint32_t*)(img->data+img->bytes_per_line*rec.y+rec.x*4);
    uint32_t*fbtop = fb;
    for(x=0; x<rec.w; x++)fb[x]=color;
    for(y=1; y<rec.h; y++) {
        fb += (img->bytes_per_line>>2);
        memcpy(fb,fbtop,rec.w*4);
    }
#else
    pixman_color_t pmcolor=argb32_to_pixman_color(color);
    pixman_rectangle16_t rec16={rec.x,rec.y,rec.w,rec.h};
    pixman_image_t *src_image = pixman_image_create_bits(PIXMAN_a8r8g8b8, img->width, img->height, (uint32_t*)img->data, img->bytes_per_line);
    pixman_image_fill_rectangles(PIXMAN_OP_SRC, src_image, &pmcolor, 1, &rec16);
    pixman_image_unref(src_image);
#endif
    if(surface==mainSurface) {
        X11Present(rec.x,rec.y,rec.w,rec.h);
    }
    return E_OK;
}

int32_t GFXFlip(GFXHANDLE surface) {
    XImage *img=(XImage*)surface;
    if(mainSurface==surface && x11Display) {
        /*Handoff item 4: ConfigureNotify (event thread) only latches the
          flag — the full refresh runs HERE, on the drawing connection, on
          the thread that owns the buffer (no cross-thread read of
          mainSurface while GFXBlit memcpys into it, and deterministic
          ordering for window-shape changes).*/
        if (x11RefreshPending) {
            x11RefreshPending = 0;
            X11Present(0,0,img->width -screenMargin.x - screenMargin.w,
                           img->height-screenMargin.y - screenMargin.h);
        }
        /* Frame boundary present: every blit of this frame already wrote the
         * server pixmap; this ONE copy ships the finished composite to the
         * window (no intermediate per-window states on the wire). All writes
         * and this present share one connection, so the server orders them. */
        if (frameDirtyAny) {
            frameDirtyAny = 0;
            XCopyArea(x11Display, x11Pixmap, x11Window, mainGC,
                      frameDirtyX, frameDirtyY, frameDirtyW, frameDirtyH,
                      frameDirtyX, frameDirtyY);
        }
        /* Frame boundary: force the queued PutImage/CopyArea out. Without
         * this, small frames sit in libX11's output buffer until it fills —
         * on a remote/forwarded display that reads as a half-beat stutter. */
        XFlush(x11Display);
    }
    return 0;
}

int32_t GFXCreateSurface(int dispid,GFXHANDLE*surface,uint32_t width,uint32_t height,int32_t format,bool hwsurface) {
    /* Capability gate: every surface here is a native-order 32bpp ARGB
     * XImage, and GFXGetSurfaceInfo reports GPF_ARGB — a request this
     * backend cannot honor byte-exactly (the 16bpp variants, ABGR order,
     * and RGB32, whose storage would fit but whose format echo would lie)
     * is rejected up front instead of being silently misreported. */
    if (format != GPF_ARGB && format != GPF_UNKNOWN) return E_NOT_SUPPORT;
    XImage*img = NULL;
    if(x11Display) {
        int imagedepth = DefaultDepth(x11Display,DefaultScreen(x11Display));
        if(hwsurface) {
            width += screenMargin.x + screenMargin.w;
            height+= screenMargin.y + screenMargin.h;
        }
        img = XCreateImage(x11Display,x11Visual, imagedepth,ZPixmap,0,NULL,width,height,32,width*4);
    } else {
        // Offscreen (no X connection): a bare XImage shell over a malloc'd
        // buffer. calloc so f.destroy_image stays NULL — GFXDestroySurface
        // recognizes that and frees directly instead of calling the X11
        // destroy function pointer (which was never initialized here).
        img = (XImage*)calloc(1, sizeof(XImage));
        img->width = width;
        img->height= height;
        img->bits_per_pixel = 32;
        img->bytes_per_line = width*4;
    }
    /* Zero-initialized like an AOSP Bitmap (nativeCreate calloc's the
       buffer): uninitialized bytes propagate through pixman composites and
       XPutImage (valgrind: uninit reads in sse2_composite_over_*, writev).
       mmap-backed buffers keep the pre-zeroed property and additionally
       return to the OS on destroy instead of stranding arena holes. */
    img->data = surface_buffer_alloc(height*img->bytes_per_line);
    if (img->data != NULL && (uint32_t)(height*img->bytes_per_line) >= GFX_SURFACE_MMAP_MIN) {
        /* An mmap'd buffer cannot ride XDestroyImage's XFree of data — mark
         * destroy_image NULL so GFXDestroySurface frees it with munmap
         * directly (the convention the no-display branch already uses). */
        img->f.destroy_image = NULL;
    }
    *surface = img;
    LOGD("%p  size=%dx%dx%d %db",img,width,height,img->bytes_per_line,img->bits_per_pixel);
    if(hwsurface) {
        mainSurface=img;
    }
    return E_OK;
}

int32_t GFXBlit(GFXHANDLE dstsurface, const GFXRect* dstrect, GFXHANDLE srcsurface,const GFXRect* srcrect, const GFXBlitOpt* opt) {
    int dx = dstrect ? dstrect->x : 0;   /* mutable: the clamp below adjusts */
    int dy = dstrect ? dstrect->y : 0;

    /* Effective op/alpha: a non-NULL opt overrides BOTH (stateless); NULL
     * keeps GOP_SRC_OVER at full opacity (the historic behavior). */
    const GFXOp effOp = opt ? opt->op : GOP_SRC_OVER;
    const uint8_t effAlpha = opt ? opt->alpha : 255;
    /* Scaling rides the XRender route only; the classic XPutImage path is
     * strictly 1:1 - reject a size-mismatched dstrect rather than silently
     * blit the wrong size. A 1:1 dstrect is fine (same size, just placed). */
    if (dstrect && !xrAvailable && srcsurface != NULL) {
        const uint32_t sw = srcrect ? srcrect->w : ((XImage*)srcsurface)->width;
        const uint32_t sh = srcrect ? srcrect->h : ((XImage*)srcsurface)->height;
        if (dstrect->w != sw || dstrect->h != sh) return E_ERROR;
    }
    XImage *ndst=(XImage*)dstsurface;
    XImage *nsrc=(XImage*)srcsurface;
    GFXRect rs = {0,0};
    uint8_t*pbs= (uint8_t*)nsrc->data;
    uint8_t*pbd= (uint8_t*)ndst->data;
    rs.w = nsrc->width;
    rs.h = nsrc->height;
    if(srcrect)rs = *srcrect;
    if(((int)rs.w+dx<=0)||((int)rs.h+dy<=0)||(dx>=(int)ndst->width)||(dy>=(int)ndst->height)||(rs.x<0)||(rs.y<0)) {
        LOGD("dx=%d,dy=%d rs=(%d,%d-%d,%d)",dx,dy,rs.x,rs.y,rs.w,rs.h);
        return E_INVALID_PARA;
    }

    if(dx<0) {
        rs.x -= dx;
        rs.w = (int)rs.w+dx;
        dx = 0;
    }
    if(dy<0) {
        rs.y -= dy;
        rs.h = (int)rs.h+dy;
        dy = 0;
    }
    if(dx + rs.w > ndst->width -screenMargin.x - screenMargin.w) rs.w = ndst->width -screenMargin.x - screenMargin.w -dx;
    if(dy + rs.h > ndst->height-screenMargin.y - screenMargin.h) rs.h = ndst->height-screenMargin.y - screenMargin.h -dy;
    /* Source-bounds clamp (case 12-2): a mid-resize compose can carry a rect
     * measured against the NEW frame while the source surface is still the
     * OLD one — the unclamped rect read past the buffer in xrRectHash
     * (deskclock @4h). Clip to what the source holds; the frame after the
     * canvas swap carries the full new size. */
    if (rs.x >= nsrc->width || rs.y >= nsrc->height) return E_INVALID_PARA;
    if ((int)rs.x + (int)rs.w > nsrc->width)  rs.w = (uint32_t)(nsrc->width  - rs.x);
    if ((int)rs.y + (int)rs.h > nsrc->height) rs.h = (uint32_t)(nsrc->height - rs.y);

    int presented = 0;
#ifdef HAVE_XRENDER_H
    /* Server-side composite: upload the source's rect once into ITS server
     * pixmap, then blend on the server. Static lower windows ride their
     * already-resident pixels; a fade frame costs a 4-byte mask fill. The
     * client buffer copy below still runs so refresh/fallback paths see
     * current pixels. */
    if (xrAvailable && ndst == mainSurface && x11Display) {
        XRSlot* s = xrSlot(nsrc);
        if (s != NULL) {
            /* Per-rect content-dirty gate (see XRSlot): skip only when THIS
             * rect's exact pixels already sit in the server pixmap — a fade
             * blits a STATIC window every frame and ships only the mask fill
             * + Composite request, never pixels. */
            const int dstW2 = dstrect ? (dstrect->w > 0 ? dstrect->w : 1) : rs.w;
            const int dstH2 = dstrect ? (dstrect->h > 0 ? dstrect->h : 1) : rs.h;
            const int scaled = (dstW2 != rs.w) || (dstH2 != rs.h);
            const unsigned long hsh = xrRectHash(nsrc, &rs);
            int rhIdx = -1;
            for (int i = 0; i < 16; i++) {
                if (s->rh[i].w == rs.w && s->rh[i].h == rs.h
                        && s->rh[i].x == rs.x && s->rh[i].y == rs.y) {
                    rhIdx = i;
                    break;
                }
            }
            if (rhIdx < 0 || s->rh[rhIdx].hsh != hsh) {
                /* Cold-start progressive fill: the very first screen-sized
                 * fill ships in strips, each composited and copied inline,
                 * so a slow link shows content growing instead of a blank
                 * window for the whole transfer. Cold start only (see
                 * xrEverComposited): mid-session first fills (a page
                 * transition opening a new full-screen window) must stay
                 * atomic or the strip fill visibly fights the outgoing page
                 * (overlap) and the per-strip XFlush freezes the UI thread
                 * for the whole transfer on a thin link. */
                const int stripBytes = 192 * 1024;   /* ~2s of a 100KB/s link */
                const int screenSized = mainSurface != NULL
                        && (nsrc->width * nsrc->height)
                           >= (int)((long long)mainSurface->width * mainSurface->height * 9 / 10);
                const int needBytes = rs.w * rs.h * 4;
                Picture mask = None;
                if (effAlpha != 255) { xrSetMask(effAlpha); mask = xrMaskPic; }
                const int xrop0 = (effOp == GOP_SRC_COPY) ? PictOpSrc : PictOpOver;
                if (needBytes > stripBytes && !scaled && screenSized
                        && !xrEverComposited) {
                    const int stripH = (rs.w > 0) ? (stripBytes / (rs.w * 4)) : 1;
                    for (int yy = rs.y; yy < rs.y + rs.h; yy += stripH) {
                        const int hh = (yy + stripH <= rs.y + rs.h) ? stripH : (rs.y + rs.h - yy);
                        if (hh <= 0) break;
                        XPutImage(x11Display, s->pm, xrGC, s->up,
                                  rs.x, yy, rs.x, yy, rs.w, hh);
                        XRenderComposite(x11Display, xrop0, s->pic, mask, xrMainPic,
                                rs.x, yy, 0, 0,
                                dx + screenMargin.x, dy + screenMargin.y + (yy - rs.y),
                                dstW2, hh);
                        XCopyArea(x11Display, x11Pixmap, x11Window, mainGC,
                                  dx + screenMargin.x,
                                  dy + screenMargin.y + (yy - rs.y),
                                  dstW2, hh,
                                  dx + screenMargin.x,
                                  dy + screenMargin.y + (yy - rs.y));
                        XFlush(x11Display);   /* push the strip out now */
                    }
                } else {
                    XPutImage(x11Display, s->pm, xrGC, s->up,
                              rs.x, rs.y, rs.x, rs.y, rs.w, rs.h);
                }
                const int slot = (rhIdx >= 0) ? rhIdx : s->rhNext;
                s->rh[slot].x = rs.x; s->rh[slot].y = rs.y;
                s->rh[slot].w = rs.w; s->rh[slot].h = rs.h;
                s->rh[slot].hsh = hsh;
                if (rhIdx < 0) s->rhNext = (s->rhNext + 1) & 15;   /* round-robin evict */
            }
            Picture mask = None;
            if (effAlpha != 255) { xrSetMask(effAlpha); mask = xrMaskPic; }
            const int xrop = (effOp == GOP_SRC_COPY) ? PictOpSrc : PictOpOver;
            /* Scaled blit (dstrect size != srcrect size): server-side scale via a
             * src-picture transform — the matrix carries the SAMPLING RATIO
             * src/dst (inverted vs the geometry ratio); bilinear filter or
             * a scale-up of a UI surface shows hard stair steps. The
             * transform is reset right after (per-picture server state). */
            if (scaled) {
                XTransform xf = {{
                    {XDoubleToFixed((double)rs.w / dstW2), 0, 0},
                    {0, XDoubleToFixed((double)rs.h / dstH2), 0},
                    {0, 0, XDoubleToFixed(1)}}};
                XRenderSetPictureTransform(x11Display, s->pic, &xf);
                /* Nearest for solid-fill tiles (a 1x1 scaled up bilinearly
                 * weights each sample by its distance to the texel center —
                 * a triangle gradient, not a flat fill); bilinear for real
                 * UI surfaces (hard stair steps on scale-up otherwise). */
                XRenderSetPictureFilter(x11Display, s->pic,
                        (opt && opt->filter == GFX_SCALE_NEAREST)
                            ? "nearest" : "bilinear", NULL, 0);
            }
            XRenderComposite(x11Display, xrop, s->pic, mask, xrMainPic,
                    rs.x, rs.y, 0, 0,
                    dx + screenMargin.x, dy + screenMargin.y, dstW2, dstH2);
            xrEverComposited = 1;   /* strips are over from here on */
            if (scaled) {
                XTransform id = {{
                    {XDoubleToFixed(1), 0, 0},
                    {0, XDoubleToFixed(1), 0},
                    {0, 0, XDoubleToFixed(1)}}};
                XRenderSetPictureTransform(x11Display, s->pic, &id);
            }
            frameMarkDirty(dx + screenMargin.x, dy + screenMargin.y, dstW2, dstH2); /*presented at GFXFlip*/
            presented = 1;
        }
    }
#endif
    /* Classic ship: XPutImage into the pixmap + server-side copy to the
     * window. Runs whenever the XRender path did not (no extension, slot
     * table full, or non-XRender builds). */
    if (!presented && (ndst == mainSurface) && x11Display) {
        X11Present(dx, dy, rs.w, rs.h);
    }
    //LOGV_IF(ndst==mainSurface,"Blit %p %d,%d-%d,%d -> %p %d,%d buffer=%p->%p",nsrc,rs.x,rs.y,rs.w,rs.h,ndst,dx,dy,pbs,pbd);
#ifndef USE_PIXMAN
    pbs += rs.y*nsrc->bytes_per_line+rs.x*4;
    pbd += dy*ndst->bytes_per_line+dx*4;
    for(unsigned int y=0; y<rs.h; y++) {
        memcpy(pbd,pbs,rs.w*4);
        pbs += nsrc->bytes_per_line;
        pbd += ndst->bytes_per_line;
    }
#else
    pixman_image_t *src_image = pixman_image_create_bits(PIXMAN_a8r8g8b8, nsrc->width, nsrc->height, (uint32_t*)nsrc->data, nsrc->bytes_per_line);
    pixman_image_t *dst_image = pixman_image_create_bits(PIXMAN_a8r8g8b8, ndst->width, ndst->height, (uint32_t*)ndst->data, ndst->bytes_per_line);
    pixman_image_composite(PIXMAN_OP_SRC, src_image,NULL/*mask*/, dst_image,
                       rs.x, rs.y, 0, 0, dx, dy, rs.w, rs.h);
    pixman_image_unref(src_image);
    pixman_image_unref(dst_image);
#endif
    LOGV("src (%d,%d,%d,%d) dst (%d,%d,%d,%d)",rs.x,rs.y,rs.w,rs.h,dx,dy,rs.w,rs.h);
    return 0;
}

int32_t GFXDestroySurface(GFXHANDLE surface) {
    XImage* img = (XImage*)surface;
    if (img == NULL) return 0;
    /* The alias is gone — clear it BEFORE the free: a dangling mainSurface
     * compares equal to whatever the allocator reuses that address for
     * (an offscreen XImage from the next GFXCreateSurface), silently
     * routing its fills/blits down the main-surface server-side path. */
    if (img == mainSurface) mainSurface = NULL;
#ifdef HAVE_XRENDER_H
    if (xrAvailable) xrSlotFree(img);   /* server pixmap+picture of this surface */
#endif
    if (img->f.destroy_image) {
        // Created via XCreateImage: XDestroyImage frees data + the image.
        XDestroyImage(img);
    } else {
        // Offscreen shell from GFXCreateSurface's no-display branch (or an
        // mmap'd big buffer whose destroy_image was nulled at create): the
        // free is ours. Size comes from the image fields — deterministic
        // re-derivation of the alloc rule, no marker needed.
        surface_buffer_free(img->data,
                (uint32_t)img->height * (uint32_t)img->bytes_per_line);
        free(img);
    }
    return 0;
}

static struct{int xkey;int key;}X11KEY2CD[]={
   {XK_0,7},{XK_1,8},{XK_2,9},{XK_3,10},{XK_4,11},{XK_5,12},{XK_6,13},{XK_7,14},{XK_8,15},{XK_9,16},
   {XK_F1,131},{XK_F2,132},{XK_F3,133},{XK_F4,134},{XK_F5,135},{XK_F6,136},{XK_F7,137},{XK_F8,138}, {XK_F9,139},{XK_F10,140},{XK_F11,141},{XK_F12,142},
   {XK_Left,21},{XK_Right,22},{XK_Up,19},{XK_Down,20},
   {XK_KP_Left,21},{XK_KP_Right,22},{XK_KP_Up,19},{XK_KP_Down,20},{XK_Home,122},{XK_End,123},{XK_Page_Up,92},{XK_Page_Down,93},
   {XK_Insert,124},{XK_Delete,112/*KEYCODE_FORWARD_DEL: PC Delete = forward del, right*/},{XK_KP_Enter,23/*DPAD_CENTER*/},{XK_Escape,111},
   {XK_Return,66},{XK_KP_Space,62},{XK_BackSpace,67/*KEYCODE_DEL: PC BackSpace = backspace, left*/},{XK_Menu,82},
   {XK_q,45},{XK_w,51},{XK_e,33},{XK_r,46},{XK_t,48},{XK_y,53/*Y*/},{XK_u,49},{XK_i,37},{XK_o,43},{XK_p,44},
   {XK_a,29},{XK_s,47},{XK_d,32},{XK_f,34},{XK_g,35},{XK_h,36},{XK_j,38},{XK_k,39},{XK_l,40},
   {XK_z,54},{XK_x,52},{XK_c,31},{XK_v,50},{XK_b,30},{XK_n,42},{XK_m,41},
   /*Modifiers MUST be forwarded so KeyDevice accumulates metaState (Shift/Ctrl/Alt/Meta/Caps)
     via modifierMetaMask/lockMetaMask — otherwise getUnicodeChar() never sees SHIFT and
     typing stays lowercase. Values are Android KeyEvent keycodes.*/
   {XK_Shift_L,59/*SHIFT_LEFT*/},{XK_Shift_R,60/*SHIFT_RIGHT*/},
   {XK_Alt_L,57/*ALT_LEFT*/},{XK_Alt_R,58/*ALT_RIGHT*/},
   {XK_Control_L,113/*CTRL_LEFT*/},{XK_Control_R,114/*CTRL_RIGHT*/},
   {XK_Meta_L,117/*META_LEFT*/},{XK_Meta_R,118/*META_RIGHT*/},
   {XK_Caps_Lock,115/*CAPS_LOCK*/},
   {XK_Tab,61/*TAB*/},{XK_space,62/*SPACE*/}
};

static int xKeyboardFocusTaken = 0;
static void* X11EventProc(void*p) {
    XEvent event;
    int i,keysym,key=0,down;
    /*This thread owns the dedicated event connection; the drawing connection
      (x11Display) is main-thread-only and NOTHING here may call through it
      (handoff item 3). window/pixmap XIDs are server-side objects, legal to
      use from this connection; restores draw through eventGC, created on it.*/
    Display* dpy = x11EventDisplay;
    GC gc = eventGC;
    xEventRunning = 1;
#if HAVE_PRCTL
    prctl(PR_SET_NAME,"X11Thread",0,0,0);
#elif HAVE_PTHREAD_SETNAME_NP
    pthread_setname_np(pthread_self(), "X11Thread");
#endif
    while(xEventRunning) {
        const int rc = XNextEvent(dpy, &event);
        switch(event.type) {
        case Expose:
            if(mainSurface) {
                XExposeEvent e = event.xexpose;
                XCopyArea(dpy, x11Pixmap, x11Window, gc,e.x,e.y,e.width,e.height,e.x,e.y);
            }
            // No WM runs on the target: nothing would ever grant keyboard focus,
            // so key events reached the window only by luck. The window is
            // viewable by first Expose — take focus once (at map time
            // XSetInputFocus fails with BadMatch on an unviewable window).
            if (!xKeyboardFocusTaken) {
                XSetInputFocus(dpy, x11Window, RevertToPointerRoot, CurrentTime);
                xKeyboardFocusTaken = 1;
            }
            break;
        case ConfigureNotify:
            /*Handoff item 4: latch only. The full refresh runs on the main
              thread at the next GFXFlip — drawing here would both touch the
              drawing-side buffer concurrently with GFXBlit's memcpys and
              interleave unordered with main-thread presents.*/
            x11RefreshPending = 1;
            break;
        case KeyPress:/* 当检测到键盘按键,退出消息循环 */
        case KeyRelease:
            down =(event.type==KeyPress);
            keysym=XLookupKeysym((XKeyEvent*)&event,0);
            for(i=0;i<sizeof(X11KEY2CD)/sizeof(X11KEY2CD[0]);i++){
                if(keysym==X11KEY2CD[i].xkey){
                    SENDKEY((key=X11KEY2CD[i].key),down);
                    break;
                }
            }
            LOGV("keycode:%d sym:%d %d",event.xkey.keycode,keysym,key);
            break;
        case ButtonPress:
        case ButtonRelease:
            if(pointerModeIsMouse()) {
                /*X button numbering: 1 left, 2 middle, 3 right, 4/5 wheel.
                  A wheel notch reports press AND release — tick once, on press,
                  or every notch would scroll twice. Position rides the left-button
                  batch so a click lands where the pointer visually is.*/
                const int down = (event.type==ButtonPress);
                switch(event.xbutton.button) {
                case 1:
                    SENDPOINTER(event.xbutton.x - screenMargin.x, event.xbutton.y - screenMargin.y);
                    SENDBUTTON(BTN_LEFT,down);
                    SYNCHRONIZE();
                    break;
                case 2: SENDBUTTON(BTN_MIDDLE,down); SYNCHRONIZE(); break;
                case 3: SENDBUTTON(BTN_RIGHT,down);  SYNCHRONIZE(); break;
                case 4: if(down) SENDWHEEL(1);  break;
                case 5: if(down) SENDWHEEL(-1); break;
                }
            } else if(1==event.xbutton.button) {
                // Window-local coords ARE the virtual-screen coords here: CDROID models
                // its single top-level window as the full (SCREEN_SIZE) display, whatever
                // position the WM gives the X window on the host screen.
                const int px = event.xbutton.x - screenMargin.x;
                const int py = event.xbutton.y - screenMargin.y;
                if(event.type==ButtonPress) {
                    /*a press landing outside the sensor is no contact at all*/
                    if(pointerIsOutsideSensor(px,py)) { outOfSensor = 1; break; }
                    outOfSensor = 0;
                    InjectABS(event.xbutton.time,EV_KEY,BTN_TOUCH,1);
                    SENDMOUSE(event.xbutton.time,px,py);
                } else { /* ButtonRelease */
                    if(outOfSensor) {
                        /*already lifted by slide-out: the controller went silent;
                         * the button coming up changes nothing on the sensor*/
                        outOfSensor = 0;
                        break;
                    }
                    InjectABS(event.xbutton.time,EV_KEY,BTN_TOUCH,0);
                    SENDMOUSE(event.xbutton.time,px,py);
                }
            }
            break;
        case MotionNotify:
            if(pointerModeIsMouse()) {
                /*Hover included — a MouseDevice reports plain movement, not
                  just button-held drags (that Button1 gate is the touch model).*/
                SENDPOINTER(event.xmotion.x - screenMargin.x, event.xmotion.y - screenMargin.y);
                SYNCHRONIZE();
            } else if(event.xmotion.state&Button1MotionMask) {
                const int px = event.xmotion.x - screenMargin.x;
                const int py = event.xmotion.y - screenMargin.y;
                if(pointerIsOutsideSensor(px,py)) {
                    /*finger left the sensor: report the lift ONCE, then silence
                     *(exactly what edge-dropping controllers do on hardware)*/
                    if(!outOfSensor) {
                        outOfSensor = 1;
                        InjectABS(event.xmotion.time,EV_KEY,BTN_TOUCH,0);
                        InjectABS(event.xmotion.time,EV_SYN,SYN_REPORT,0);
                    }
                } else {
                    if(outOfSensor) {
                        /*re-entry while still held: a FRESH contact, not a drag*/
                        outOfSensor = 0;
                        InjectABS(event.xmotion.time,EV_KEY,BTN_TOUCH,1);
                    }
                    SENDMOUSE(event.xmotion.time,px,py);
                }
            }
            break;
        case DestroyNotify:
            LOGD("====X11Window::Destroied");
            return 0;
        case ClientMessage:
            if ( (Atom) event.xclient.data.l[0] == WM_DELETE_WINDOW) {
                LOGD("GraphX11.Terminated(WM_DELETE_WINDOW)");
                // The hal never calls up into the app. Closing the host window
                // is the desktop's power-off gesture, so behave exactly like
                // the power button hardware: inject a POWER key pair down the
                // input pipe (which also wakes the app's event loop) and stop
                // reading X events. The framework decides what POWER means —
                // WindowManager::interceptKeyBeforeQueueing answers it with
                // the orderly Looper::quitSafely exit.
                xEventRunning = 0;
                SENDKEY(26/*AKEYCODE_POWER*/,1);
                SENDKEY(26/*AKEYCODE_POWER*/,0);
            }
            break;
        case UnmapNotify:
            LOGD("===UnmapNotify ");
            break;
        default:
            LOGD("event.type=%d",event.type);
            break;
        };
    }
    LOGD("X11EventProc exit");
    return NULL;   /* onExit() joins us — exit(0) here would preempt the process
                      exit code (e.g. --test-script's failure count) with 0. */
}

