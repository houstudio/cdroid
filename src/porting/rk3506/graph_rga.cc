/* graph_rga.cc - RK3506 fbdev backend with RGA2-Lite2 blit/fill acceleration.
 *
 * Display side is common/graph_fb.c verbatim (fbdev, surface pool inside the
 * fb aperture, SCREEN_MARGINS, FBIOPAN flip). The Rockchip RGA is layered in
 * the same place ssd2351/graph_gfx.c layers its GE: GFXBlit/GFXFillRect try
 * the hardware first, the software loops stay as the fallback.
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
 * Compile with HAVE_RGA=1 and link librga; without it this file degrades to
 * a graph_fb.c-equivalent pure-software backend.
 */
#include <cdtypes.h>
#include <cdgraph.h>
#include <cdlog.h>
#include <linux/fb.h>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include <sys/mman.h>
#include <stdlib.h>
#include <string.h>
#include <linux/input.h>
#include <cdinput.h>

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
    int fb;
    struct fb_fix_screeninfo fix;
    struct fb_var_screeninfo var;
} FBDEVICE;

typedef struct {
    int dispid;
    uint32_t width;
    uint32_t height;
    uint32_t pitch;
    int format;
    int ishw;
    int used;
    char* buffer;
    char* kbuffer;  /* kernel/physical buffer address, NULL for malloc'd */
} FBSURFACE;

static FBDEVICE devs[2] = {-1};
static GFXRect screenMargin = {0};
static FBSURFACE devSurfaces[16];

#ifdef HAVE_RGA
static bool rgaAvailable = false;

/* Map a CDROID pixel format to its RGA counterpart, -1 when unsupported.
 * cairo ARGB32 (GPF_ARGB) is the u32 0xAARRGGBB, i.e. B,G,R,A bytes in
 * little-endian memory - that memory layout is what RK_FORMAT_BGRA_8888
 * names. GPF_ABGR (u32 0xAABBGGRR = R,G,B,A bytes) is RK_FORMAT_RGBA_8888. */
static int rgaFormatOf(int format) {
    switch (format) {
    case GPF_ARGB: return RK_FORMAT_BGRA_8888;
    case GPF_ABGR: return RK_FORMAT_RGBA_8888;
    default:       return -1;
    }
}

/* The RGA takes pixels for wstride/hstride; pitch is bytes. */
static rga_buffer_t rgaWrapSurface(const FBSURFACE* s, int rgaFmt) {
    if (s->kbuffer)
        return wrapbuffer_physicaladdr_t((void*)s->kbuffer, s->width, s->height,
                                         s->pitch >> 2, s->height, rgaFmt);
    /* malloc'd surface: the RGA2 driver pins the user pages through its own
     * MMU. Slower than the physical path but still off the CPU. */
    return wrapbuffer_virtualaddr_t(s->buffer, s->width, s->height,
                                    s->pitch >> 2, s->height, rgaFmt);
}

/* Hardware eligibility: known format on both sides, uniform pixel pitch and
 * channel geometry inside the RGA2-Lite2 limits. */
static bool rgaEligible(const FBSURFACE* src, const FBSURFACE* dst) {
    const int fmt = rgaFormatOf(src->format);
    if (fmt < 0 || dst->format != src->format)
        return false;
    if ((src->pitch | dst->pitch) & 3)
        return false;
    if ((src->pitch >> 2) > RGA_MAX_WIDTH || src->height > RGA_MAX_SRC_HEIGHT)
        return false;
    if ((dst->pitch >> 2) > RGA_MAX_WIDTH || dst->height > RGA_MAX_DST_HEIGHT)
        return false;
    return true;
}
#endif

int32_t GFXInit() {
    if(devs[0].fb>=0)return E_OK;
    memset(devs,0,sizeof(devs));
    FBDEVICE*dev = &devs[0];
    dev->fb = open("/dev/fb0", O_RDWR);
    // Get fixed screen information
    if(ioctl(dev->fb, FBIOGET_FSCREENINFO, &dev->fix) == -1) {
        LOGE("Error reading fixed information fd=%d",dev->fb);
        return E_ERROR;
    }
    LOGI("fb=%d smem.start=%p size=%d pitch=%d",dev->fb,(char*)dev->fix.smem_start,dev->fix.smem_len,dev->fix.line_length);

    // Get variable screen information
    if(ioctl(dev->fb, FBIOGET_VSCREENINFO, &dev->var) == -1) {
        LOGE("Error reading variable information");
        return E_ERROR;
    }

    const char*strMargin=getenv("SCREEN_MARGINS");
    const char* DELIM=",;";
    if(strMargin){
        char *sm=strdup(strMargin);
        char*token=strtok(sm,DELIM);
        screenMargin.x=atoi(token);
        token=strtok(NULL,DELIM);
        screenMargin.y=atoi(token);
        token=strtok(NULL,DELIM);
        screenMargin.w=atoi(token);
        token=strtok(NULL,DELIM);
        screenMargin.h=atoi(token);
        free(sm);
    }
    const size_t displayScreenSize=(dev->var.yres * dev->fix.line_length);
    const size_t screenSize = (dev->var.yres - screenMargin.y - screenMargin.h) * (dev->fix.line_length - (screenMargin.x + screenMargin.w)*4);
    const size_t numSurfaces= (dev->fix.smem_len-displayScreenSize)/screenSize+1;
    char*buffStart = (char*)mmap(0,dev->fix.smem_len, PROT_READ | PROT_WRITE, MAP_SHARED, dev->fb, 0);
    char*kbuffStart= (char*)devs[0].fix.smem_start;
    devSurfaces[0].kbuffer= kbuffStart;
    devSurfaces[0].buffer = buffStart;
    devSurfaces[0].width  = dev->var.xres;
    devSurfaces[0].height = dev->var.yres;
    devSurfaces[0].pitch  = dev->fix.line_length;
    devSurfaces[0].format = GPF_ARGB;
    kbuffStart += displayScreenSize;
    buffStart  += displayScreenSize;
    LOGI("surface %d buf=%p/%p",0,kbuffStart,buffStart);
    for(int i=1;i<(int)numSurfaces && i<(int)(sizeof(devSurfaces)/sizeof(devSurfaces[0]));i++){
        devSurfaces[i].kbuffer=kbuffStart;
        devSurfaces[i].buffer =buffStart;
        devSurfaces[i].width  = dev->var.xres;
        devSurfaces[i].height = dev->var.yres;
        devSurfaces[i].pitch  = dev->fix.line_length;
        devSurfaces[i].used=0;
        kbuffStart+=screenSize;
        buffStart+=screenSize;
        LOGI("surface %d buf=%p/%p",i,kbuffStart,buffStart);
    }
    dev->var.yoffset=0;//set first screen memory for display
    int rc = ioctl(dev->fb,FBIOPUT_VSCREENINFO,&dev->var);
    LOGI("FBIOPUT_VSCREENINFO=%d numSurfaces=%d",rc,(int)numSurfaces);
    LOGI("fb solution=%dx%d accel_flags=0x%x",dev->var.xres,dev->var.yres,dev->var.accel_flags);

#ifdef HAVE_RGA
    /* Probe the accelerator once; a missing /dev/rga or driver simply leaves
     * this backend in its software-only behavior. */
    const char* rgaVer = querystring(RGA_VERSION);
    rgaAvailable = (rgaVer != nullptr);
    LOGI("RGA %s", rgaVer ? rgaVer : "unavailable - software blits only");
#endif
    return E_OK;
}

int32_t GFXGetDisplayCount() {
    return 1;
}

int32_t GFXGetDisplaySize(int dispid,uint32_t*width,uint32_t*height) {
    if(dispid<0||dispid>=GFXGetDisplayCount())return E_ERROR;
    FBDEVICE*dev=devs+dispid;
    *width =dev->var.xres-(screenMargin.x + screenMargin.w);
    *height=dev->var.yres-(screenMargin.y + screenMargin.h);
    LOGV("screen[%d]size=%dx%d/%dx%d",dispid,*width,*height,dev->var.xres,dev->var.yres);
    return E_OK;
}

GFXHANDLE GFXCreateCursor(const GFXCursorImage*cursorImage){
    return (GFXHANDLE)0;
}
void GFXAttachCursor(GFXHANDLE cursorHandle){
}
void GFXMoveCursor(int32_t xPos,int32_t yPos){
}
void GFXDestroyCursor(GFXHANDLE cursorHandle){
}

int32_t GFXLockSurface(GFXHANDLE surface,void**buffer,uint32_t*pitch) {
    FBSURFACE*ngs=(FBSURFACE*)surface;
    *buffer=ngs->buffer;
    *pitch=ngs->pitch;
    return 0;
}

int32_t GFXGetSurfaceInfo(GFXHANDLE surface,uint32_t*width,uint32_t*height,int32_t *format) {
    FBSURFACE*ngs=(FBSURFACE*)surface;
    *width = ngs->width;
    *height= ngs->height;
    *format= ngs->format;
    return E_OK;
}

int32_t GFXUnlockSurface(GFXHANDLE surface) {
    return 0;
}

int32_t GFXFillRect(GFXHANDLE surface,const GFXRect*rect,uint32_t color) {
    FBSURFACE*ngs=(FBSURFACE*)surface;
    GFXRect rec= {0,0,0,0};
    rec.w=ngs->width;
    rec.h=ngs->height;
    if(rect)rec=*rect;
    LOGV("FillRect %p %d,%d-%d,%d color=0x%x pitch=%d",ngs,rec.x,rec.y,rec.w,rec.h,color,ngs->pitch);
#ifdef HAVE_RGA
    /* RGA color fill interprets the u32 by channel position R:G:B:A from the
     * top byte (their "red = 0xff000000"); GFXFillRect's contract is
     * A8R8G8B8. rotate-left-8 moves A out of the top byte into the bottom:
     * 0xAARRGGBB -> 0xRRGGBBAA. imfill_t needs >=2x2 rects. */
    if (rgaAvailable && rgaFormatOf(ngs->format) >= 0
        && rec.x >= 0 && rec.y >= 0
        && (uint32_t)(rec.x + rec.w) <= (ngs->pitch >> 2)
        && (uint32_t)(rec.y + rec.h) <= ngs->height
        && rec.w >= 2 && rec.h >= 2) {
        rga_buffer_t dst = rgaWrapSurface(ngs, rgaFormatOf(ngs->format));
        im_rect r = { rec.x, rec.y, (int)rec.w, (int)rec.h };
        const uint32_t rgaColor = (color << 8) | (color >> 24);
        const IM_STATUS st = imfill_t(dst, r, (int)rgaColor, 1);
        if (st == IM_STATUS_NOERROR)
            return E_OK;
        LOGE("RGA fill=%d (%d,%d-%dx%d) - software fallback", (int)st, rec.x, rec.y, rec.w, rec.h);
    }
#endif
    /* Software fill (no screen-margin adjustment here - faithful to
     * graph_fb.c: fills are positioned by the caller). */
    uint32_t*fb=(uint32_t*)(ngs->buffer+ngs->pitch*rec.y+rec.x*4);
    uint32_t*fbtop=fb;
    for(uint32_t x=0; x<rec.w; x++)fb[x]=color;
    const int cpw=rec.w*4;
    for(uint32_t y=1; y<rec.h; y++) {
        fb+=(ngs->pitch>>2);
        memcpy(fb,fbtop,cpw);
    }
    return E_OK;
}

int32_t GFXFlip(GFXHANDLE surface) {
    FBSURFACE*surf=(FBSURFACE*)surface;
    FBDEVICE*dev=devs+surf->dispid;
    if(surf->ishw) {
        dev->var.yoffset=0;
        int ret=ioctl(dev->fb, FBIOPAN_DISPLAY, &dev->var);
        LOGD_IF(ret<0,"FBIOPAN_DISPLAY=%d yoffset=%d",ret,dev->var.yoffset);
    }
    return 0;
}

static int setfbinfo(FBSURFACE*surf) {
    int rc=-1;
    FBDEVICE*dev=devs+surf->dispid;
    struct fb_var_screeninfo*v=&dev->var;
    v->xres=surf->width;
    v->yres=surf->height;
    v->xres_virtual=surf->width;
    v->yres_virtual=surf->height;
    v->bits_per_pixel=32;
    switch(surf->format) {
    case GPF_ARGB:
        v->transp.offset=24;
        v->transp.length=8;
        v->red.offset=16;
        v->red.length=8;
        v->green.offset=8;
        v->green.length=8;
        v->blue.offset=0;
        v->blue.length=8;
        break;
    case GPF_ABGR:
        v->transp.offset=24;
        v->transp.length=8;
        v->blue.offset=16;
        v->blue.length=8;
        v->green.offset=8;
        v->green.length=8;
        v->red.offset=0;
        v->red.length=8;
        break;
    default:
        break;
    }
    rc=ioctl(dev->fb,FBIOPUT_VSCREENINFO,v);
    LOGD("FBIOPUT_VSCREENINFO=%d",rc);
    return rc;
}

static FBSURFACE*getFreeSurface(){
    for(int i=0;i<sizeof(devSurfaces)/sizeof(FBSURFACE);i++){
        if(!devSurfaces[i].used){
            devSurfaces[i].used++;
            return devSurfaces+i;
        }
    }
    return NULL;
}

int32_t GFXCreateSurface(int dispid,GFXHANDLE*surface,uint32_t width,uint32_t height,int32_t format,bool hwsurface) {
    FBSURFACE*surf=getFreeSurface();
    if(surf==NULL) {
        LOGE("surface pool exhausted (%d slots)",(int)(sizeof(devSurfaces)/sizeof(devSurfaces[0])));
        return E_ERROR;
    }
    FBDEVICE*dev = &devs[dispid];
    surf->dispid=dispid;
    surf->width= hwsurface?dev->var.xres:width;
    surf->height=hwsurface?dev->var.yres:height;
    surf->format=format;
    surf->ishw=hwsurface;
    surf->pitch=width*4;
    size_t buffer_size=surf->height*surf->pitch;
    if(hwsurface) {
        setfbinfo(surf);
        dev->var.yoffset=0;
        ioctl(dev->fb,FBIOPAN_DISPLAY,&dev->var);
    } else {
        if(surf->kbuffer==0){
            surf->buffer=(char*)malloc(buffer_size);
        }
    }
    LOGV("surface=%x buf=%p/%p size=%dx%d hw=%d",surf,surf->kbuffer,surf->buffer,width,height,hwsurface);
    *surface=surf;
    return E_OK;
}

/* Clip the blit against the destination's visible (margin-adjusted) area.
 * For 1:1 blits this reduces to the original graph_fb.c arithmetic; when the
 * destination is scaled the cropped dst edge maps back onto the source
 * proportionally (integer math - the sub-pixel remainder lands on the window
 * edge, invisible for the scale animations this serves). Returns false when
 * nothing remains on screen. */
static bool clipBlit(FBSURFACE*ndst,int*dx,int*dy,GFXRect*rs,uint32_t*dw,uint32_t*dh) {
    if(*dx<0) {
        if((uint32_t)(-*dx) >= *dw) return false;
        const int64_t cut = -*dx * (int64_t)rs->w / *dw;
        rs->x += (int)cut; rs->w -= (int)cut; *dw += *dx; *dx = 0;
    }
    if(*dy<0) {
        if((uint32_t)(-*dy) >= *dh) return false;
        const int64_t cut = -*dy * (int64_t)rs->h / *dh;
        rs->y += (int)cut; rs->h -= (int)cut; *dh += *dy; *dy = 0;
    }
    const int32_t visW = (int32_t)ndst->width  - screenMargin.x - screenMargin.w;
    const int32_t visH = (int32_t)ndst->height - screenMargin.y - screenMargin.h;
    if(*dx+(int32_t)*dw>visW) {
        const int excess = *dx + (int)*dw - visW;
        rs->w -= (int)(excess * (int64_t)rs->w / *dw);
        *dw -= excess;
    }
    if(*dy+(int32_t)*dh>visH) {
        const int excess = *dy + (int)*dh - visH;
        rs->h -= (int)(excess * (int64_t)rs->h / *dh);
        *dh -= excess;
    }
    return rs->w>0 && rs->h>0 && *dw>0 && *dh>0;
}

int32_t GFXBlit(GFXHANDLE dstsurface, const GFXRect* dstrect, GFXHANDLE srcsurface,const GFXRect*srcrect, const GFXBlitOpt* opt) {
    FBSURFACE*ndst=(FBSURFACE*)dstsurface;
    FBSURFACE*nsrc=(FBSURFACE*)srcsurface;
    GFXRect rs= {0,0};
    rs.w=nsrc->width;
    rs.h=nsrc->height;
    if(srcrect)rs=*srcrect;
    int dx = dstrect ? dstrect->x : 0;   /* mutable: the clamp below adjusts */
    int dy = dstrect ? dstrect->y : 0;
    uint32_t dw = dstrect ? dstrect->w : rs.w;   /* dst size; != src size = scale */
    uint32_t dh = dstrect ? dstrect->h : rs.h;
    const bool scaled = (dw != rs.w || dh != rs.h);
    const GFXOp op = opt ? opt->op : GFX_OP_OVER;
    const uint8_t fade = opt ? opt->alpha : 255;
    /* Constant fade (GFXBlitOpt.alpha < 255) rides the RGA source channel's
     * global_alpha - the whole-surface opacity - together with the
     * SRC_OVER|PRE_MUL blend (and the drect-driven scaler when scaled),
     * all in one improcess. The per-pixel software blend below stays as
     * the fallback for a declined/failing hardware call. */
    if (op == GFX_OP_COPY && fade != 255)
        return E_ERROR;   /* COPY assumes an opaque source */

    if(((int)rs.w+dx<=0)||((int)rs.h+dy<=0)||(dx>=(int)ndst->width)||(dy>=(int)ndst->height)||(rs.x<0)||(rs.y<0)) {
        LOGV("dx=%d,dy=%d rs=(%d,%d-%d,%d)",dx,dy,rs.x,rs.y,rs.w,rs.h);
        return E_INVALID_PARA;
    }
    LOGV("Blit %p[%dx%d] %d,%d-%d,%d -> %p[%dx%d] %d,%d",nsrc,nsrc->width,nsrc->height,
         rs.x,rs.y,rs.w,rs.h,ndst,ndst->width,ndst->height,dx,dy);
    if(!clipBlit(ndst,&dx,&dy,&rs,&dw,&dh))
        return E_INVALID_PARA;   /* fully clipped away */

#ifdef HAVE_RGA
    const bool hw = rgaAvailable && rgaEligible(nsrc,ndst);
    if(hw){
        const int rgaFmt = rgaFormatOf(nsrc->format);
        rga_buffer_t src = rgaWrapSurface(nsrc, rgaFmt);
        rga_buffer_t dst = rgaWrapSurface(ndst, rgaFmt);
        rga_buffer_t pat;
        memset(&pat,0,sizeof(pat));
        /* Whole-surface fade (GFXBlitOpt.alpha < 255): the source channel's
         * global opacity - out = src*g + dst*(1 - a*g) on the premultiplied
         * content, scaling (drect) included in the same pass. */
        if(fade!=255)
            src.global_alpha = fade;
        im_rect srect = { rs.x, rs.y, (int)rs.w, (int)rs.h };
        /* the primary (hw) surface sits margin-offset inside the fb - the RGA
         * rect is fb-space, same adjustment the software pointers take */
        im_rect drect = { dx + (ndst->ishw ? screenMargin.x : 0),
                          dy + (ndst->ishw ? screenMargin.y : 0),
                          (int)dw, (int)dh };
        im_rect prect = {0,0,0,0};
        /* COPY stamps the source raw - Porter-Duff SRC, no dst consult.
         * Everything else composites: cairo OVER = SRC_OVER over a
         * premultiplied source (ARGB32 surfaces are born premultiplied). */
        int usage = IM_SYNC;
        usage |= (op == GFX_OP_COPY)
               ? IM_ALPHA_BLEND_SRC
               : (IM_ALPHA_BLEND_SRC_OVER | IM_ALPHA_BLEND_PRE_MUL);
        /* A tiny 1:1 copy is cheaper on the CPU than one driver roundtrip. */
        const bool trivial = (op==GFX_OP_COPY) && !scaled && (rs.w*rs.h)<RGA_MIN_BLIT_PIXELS;
        if(!trivial){
            IM_STATUS st = improcess(src,dst,pat,srect,drect,prect,usage);
            if(st==IM_STATUS_NOERROR)
                return E_OK;
            LOGE("RGA improcess=%d (%s %d,%d-%dx%d -> %d,%d %dx%d) - software fallback",
                 (int)st, op==GFX_OP_COPY?"COPY":"OVER", rs.x,rs.y,rs.w,rs.h, dx,dy,dw,dh);
            /* A scaled blit has no software equivalent here (no SW scaler) -
             * hand it back to the caller. */
            if(scaled)
                return E_ERROR;
        }
    } else if (scaled) {
        /* No scaler without the RGA - same rejection graph_fb.c gives. */
        return E_ERROR;
    }
#else
    if(scaled)return E_ERROR;   /* software-only build has no scaler */
#endif

    /* Software path (RGA off / ineligible / failed - including 1:1 fades it
     * declined; the fade multiplier g is applied per-pixel here, the same
     * math the global_alpha hardware route asks for). */
    uint8_t*pbs=(uint8_t*)nsrc->buffer;
    uint8_t*pbd=(uint8_t*)ndst->buffer;
    LOGV("Blit %p %d,%d-%d,%d -> %p %d,%d buffer=%p->%p",nsrc,rs.x,rs.y,rs.w,rs.h,ndst,dx,dy,pbs,pbd);
    pbs+=rs.y*nsrc->pitch+rs.x*4;
    if(ndst->ishw==0)pbd+=dy*ndst->pitch+dx*4;
    else pbd+=(dy+screenMargin.y)*ndst->pitch+(dx+screenMargin.x)*4;
    const int cpw=rs.w*4;
    if(op==GFX_OP_COPY){
        for(uint32_t y=0; y<rs.h; y++) {
            memcpy(pbd,pbs,cpw);
            pbs+=nsrc->pitch;
            pbd+=ndst->pitch;
        }
        return E_OK;
    }
    /* Software premultiplied source-over with whole-source fade g
     * (effAlpha, 255 = no fade) - the same math ssd2351's fallback uses. */
    const uint32_t g = fade;
    for(uint32_t y=0; y<rs.h; y++) {
        const uint32_t* ps=(const uint32_t*)pbs;
        uint32_t* pd=(uint32_t*)pbd;
        for(uint32_t x=0; x<rs.w; x++) {
            const uint32_t sa=((ps[x]>>24)*g+127)/255;
            if(sa==255 && g==255) { pd[x]=ps[x]; continue; }
            if(sa==0) continue;               /* keep destination */
            const uint32_t ia=255-sa, sb=ps[x], db=pd[x];
            /* out.rgb = (src.rgb*g + dst.rgb*ia + 127)/255 with sa = a*g/255
             * - premultiplied source-over under whole-source fade g */
            const uint32_t ob=(((sb    &0xFF)*g + (db    &0xFF)*ia + 127)/255);
            const uint32_t og=(((sb>> 8)&0xFF)*g + ((db>> 8)&0xFF)*ia + 127)/255;
            const uint32_t orr=(((sb>>16)&0xFF)*g + ((db>>16)&0xFF)*ia + 127)/255;
            const uint32_t out=0xFF000000u | ob | (og<<8) | (orr<<16);
            pd[x]=out;
        }
        pbs+=nsrc->pitch;
        pbd+=ndst->pitch;
    }
    return E_OK;
}

int32_t GFXBatchBlit(GFXHANDLE dstsurface,const GFXPoint*dest_point,GFXHANDLE srcsurface,const GFXRect*srcrects) {
    return 0;
}

int32_t GFXDestroySurface(GFXHANDLE surface) {
    FBSURFACE*surf=(FBSURFACE*)surface;
    if(surf->used && (surf->kbuffer==NULL)&&(surf->ishw==0)){
        free(surf->buffer);
        surf->buffer = NULL;
    }
    surf->used = 0;
    return 0;
}
