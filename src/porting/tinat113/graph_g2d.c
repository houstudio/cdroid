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
#include <g2d_driver_enh.h>
#include <sunximem.h>

//#define USE_PIXMAN 1
#ifdef USE_PIXMAN
#include <pixman.h>
#endif

typedef struct {
    int fb;
    int g2d;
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
    char*buffer;
    char*kbuffer;/*kernel buffer address*/
} FBSURFACE;

static FBDEVICE devs[2] = {-1};
static GFXRect screenMargin = {0};
static FBSURFACE devSurfaces[16];

int32_t GFXInit() {
    if(devs[0].fb>=0)return E_OK;
    bzero(devs,sizeof(devs));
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
    dev->g2d = open("/dev/g2d",O_RDWR);
    const char*strMargin = getenv("SCREEN_MARGINS");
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
    size_t numSurfaces= (dev->fix.smem_len - displayScreenSize)/screenSize+1;
    char*buffStart = (char*)mmap(0,dev->fix.smem_len, PROT_READ | PROT_WRITE, MAP_SHARED, dev->fb, 0);
    char*kbuffStart= (char*)devs[0].fix.smem_start;
    devSurfaces[0].kbuffer= kbuffStart;
    devSurfaces[0].buffer = buffStart;
    devSurfaces[0].width  = dev->var.xres;
    devSurfaces[0].height = dev->var.yres;
    devSurfaces[0].pitch  = dev->fix.line_length;
    kbuffStart += displayScreenSize;
    buffStart  += displayScreenSize;
    sunxifb_mem_init();
    LOGI("g2dfd=%d numSurfaces=%d dissze=%d,screenSize=%d",dev->g2d,numSurfaces,displayScreenSize,screenSize);
    for(int i = 1; (i < numSurfaces)&&(i<sizeof(devSurfaces)/sizeof(devSurfaces[0])) ; i++){
        devSurfaces[i].kbuffer= kbuffStart;
        devSurfaces[i].buffer = buffStart;
        devSurfaces[i].width  = dev->var.xres;
        devSurfaces[i].height = dev->var.yres;
        devSurfaces[i].used = 0;
        kbuffStart += screenSize;
        buffStart += screenSize;
        LOGI("suf[%d]buffer=%p/%p",i,kbuffStart,buffStart);
    }
    for(int i=numSurfaces;i<4;i++){
        devSurfaces[i].buffer = sunxifb_mem_alloc(screenSize,"ion.surface");
        devSurfaces[i].kbuffer= sunxifb_mem_get_phyaddr(devSurfaces[i].buffer);
        devSurfaces[i].width  = dev->var.xres;
        devSurfaces[i].height = dev->var.yres;
        devSurfaces[i].used = 0;
        if(devSurfaces[i].buffer) numSurfaces++;
        else break;
        LOGI("suf[%d]buffer=%p/%p",i,devSurfaces[i].kbuffer,devSurfaces[i].buffer);
    }
    dev->var.yoffset = 0;//set first screen memory for display
    int rc = ioctl(dev->fb,FBIOPUT_VSCREENINFO,&dev->var);
    LOGI("FBIOPUT_VSCREENINFO=%d g2dfd=%d numSurfaces=%d",rc,dev->g2d,numSurfaces);
    LOGI("fb solution=%dx%d accel_flags=0x%x\r\n",dev->var.xres,dev->var.yres,dev->var.accel_flags);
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


int32_t GFXFillRect(GFXHANDLE surface,const GFXRect*rect,uint32_t color,GFXOp op) {
    FBSURFACE*ngs=(FBSURFACE*)surface;
    FBDEVICE*dev =&devs[ngs->dispid];
    uint32_t x,y;
    GFXRect rec= {0,0,0,0};
    rec.w=ngs->width;
    rec.h=ngs->height;
    if(rect)rec=*rect;
    LOGV("FillRect %p %d,%d-%d,%d color=0x%x pitch=%d",ngs,rec.x,rec.y,rec.w,rec.h,color,ngs->pitch);
    if((ngs->kbuffer==0)&&(ngs->ishw==0)){
        if (op == GOP_SRC_OVER) return E_ERROR;   /* sw fill is raw-only */
        uint32_t*fb=(uint32_t*)(ngs->buffer+ngs->pitch*rec.y+rec.x*4);
        uint32_t*fbtop=fb;
        for(x=0; x<rec.w; x++)fb[x]=color;
        const int cpw=rec.w*4;
        long copied=0;
        for(y=1; y<rec.h; y++) {
            fb+=(ngs->pitch>>2);
            memcpy(fb,fbtop,cpw);
            copied+=ngs->pitch;
        }
    }else{
        /* G2D fillrect is a native blended fill: G2D_FIL_PIXEL_ALPHA takes
         * the blend factor from the fill color's own alpha byte. The engine
         * reads the color straight (non-premultiplied), so un-premultiply
         * our contract color; identity for the dim veil's black. Driver
         * behavior is a board-probe item — a failed probe demotes this
         * backend to E_ERROR and the caller's software route. */
        if (op == GOP_SRC_OVER) {
            const uint32_t a = (color >> 24) & 0xFF;
            uint32_t rgb = color & 0x00FFFFFF;
            if (a) {
                const uint32_t r = ((((rgb >> 16) & 0xFF) * 255 + a / 2) / a) & 0xFF;
                const uint32_t g = ((((rgb >>  8) & 0xFF) * 255 + a / 2) / a) & 0xFF;
                const uint32_t b = ((( rgb        & 0xFF) * 255 + a / 2) / a) & 0xFF;
                rgb = (r << 16) | (g << 8) | b;
            }
            color = (a << 24) | rgb;
        }
        g2d_fillrect_h fill;
        bzero(&fill,sizeof(fill));
        fill.dst_image_h.mode = G2D_PIXEL_ALPHA;
        fill.dst_image_h.color = color;
        fill.dst_image_h.format = G2D_FORMAT_ARGB8888;
        fill.dst_image_h.clip_rect.x = rec.x;
        fill.dst_image_h.clip_rect.y = rec.y;
        fill.dst_image_h.clip_rect.w = rec.w;
        fill.dst_image_h.clip_rect.h = rec.h;
        fill.dst_image_h.width = ngs->pitch;
        fill.dst_image_h.height = ngs->height;
        fill.dst_image_h.align[0] = 0;
        fill.dst_image_h.align[1] = fill.dst_image_h.align[0];
        fill.dst_image_h.align[2] = fill.dst_image_h.align[0];
        fill.dst_image_h.laddr[0] = (uintptr_t) ngs->kbuffer;//sunxifb_mem_get_phyaddr(dest_buf);
        fill.dst_image_h.laddr[1] = (uintptr_t) 0;
        fill.dst_image_h.laddr[2] = (uintptr_t) 0;
        fill.dst_image_h.use_phy_addr = 1;
        if (dev->g2d < 0) return E_ERROR;   /* no G2D device */
        if (ioctl(dev->g2d, G2D_CMD_FILLRECT_H, (uintptr_t)(&fill)) != 0) {
            LOGD("G2D blend fill ioctl failed - fallback");
            return E_ERROR;   /* caller falls back to its software route */
        }
    }
    return E_OK;
}

int32_t GFXFlip(GFXHANDLE surface) {
    FBSURFACE*surf=(FBSURFACE*)surface;
    FBDEVICE*dev=devs+surf->dispid;
    if(surf->ishw) {
        GFXRect rect= {0,0,surf->width,surf->height};
        //if(rc)rect=*rc;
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
    FBSURFACE*surf = getFreeSurface();
    FBDEVICE*dev = &devs[dispid];
    surf->dispid= dispid;
    surf->width = hwsurface?dev->var.xres:width;
    surf->height= hwsurface?dev->var.yres:height;
    surf->format= format;
    surf->ishw = hwsurface;
    surf->pitch = width*4;
    size_t buffer_size=surf->height*surf->pitch;
    if(hwsurface) {
        setfbinfo(surf);
        dev->var.yoffset = 0;
        ioctl(dev->fb,FBIOPAN_DISPLAY,&dev->var);
    } else {
        if(surf->kbuffer==0){
            surf->buffer = (char*)malloc(buffer_size);
        }
    }
    surf->ishw=hwsurface;
    LOGD("surface=%x buf=%p/%p size=%dx%d hw=%d",surf,surf->kbuffer,surf->buffer,width,height,hwsurface);
    *surface = surf;
    return E_OK;
}


int32_t GFXBlit(GFXHANDLE dstsurface, const GFXRect* dstrect, GFXHANDLE srcsurface,const GFXRect*srcrect, const GFXBlitOpt* opt) {
    int dx = dstrect ? dstrect->x : 0;   /* mutable: the clamp below adjusts */
    int dy = dstrect ? dstrect->y : 0;

    /* Capability gate: this backend ignores compositing ops — reject
     * non-default requests so the caller falls back to its software route
     * instead of silently hard-cutting. NULL/historic requests pass. */
    if (opt != NULL && (opt->op != GOP_SRC_OVER || opt->alpha != 255
           ))
        return E_ERROR;   /* no scaler on this backend */
    (void)opt;
    unsigned int x,y;
    FBSURFACE*ndst = (FBSURFACE*)dstsurface;
    FBSURFACE*nsrc = (FBSURFACE*)srcsurface;
    FBDEVICE*dev = devs+ndst->dispid;
    GFXRect rs= {0,0};
    uint8_t*pbs = (uint8_t*)nsrc->buffer;
    uint8_t*pbd = (uint8_t*)ndst->buffer;
    rs.w = nsrc->width;
    rs.h = nsrc->height;
    if(srcrect)rs =*srcrect;
    /* Dst dims from the caller mean SCALE to fit when they differ from the
     * src rect (cdgraph.h contract). Scaled blits take the G2D mixer route
     * (flag_h == G2D_BLT_NONE_H), where the VSU hardware scaler engages on
     * src/dst clip-size mismatch; 1:1 blits keep the legacy rot route. */
    int dw = dstrect ? (int)dstrect->w : (int)rs.w;
    int dh = dstrect ? (int)dstrect->h : (int)rs.h;
    const int scaling = (dw != (int)rs.w) || (dh != (int)rs.h);
    if((dw+dx<=0)||(dh+dy<=0)||(dx>=(int)ndst->width)||(dy>=(int)ndst->height)||(rs.x<0)||(rs.y<0)) {
        LOGV("dx=%d,dy=%d rs=(%d,%d-%d,%d) dst=%dx%d",dx,dy,rs.x,rs.y,rs.w,rs.h,dw,dh);
        return E_INVALID_PARA;
    }

    LOGV("Blit %p[%dx%d] %d,%d-%d,%d -> %p[%dx%d] %d,%d",nsrc,nsrc->width,nsrc->height,
         rs.x,rs.y,rs.w,rs.h,ndst,ndst->width,ndst->height,dx,dy);
    if(dx<0) {   /* clip the off-screen edge, proportionally when scaling */
        const int cut = (int)(rs.w * (int64_t)(-dx) / dw);
        rs.x += cut; rs.w -= cut; dw += dx; dx = 0;
    }
    if(dy<0) {
        const int cut = (int)(rs.h * (int64_t)(-dy) / dh);
        rs.y += cut; rs.h -= cut; dh += dy; dy = 0;
    }
    if(dx+dw>(int)ndst->width - screenMargin.x - screenMargin.w) {
        const int ndw = (int)ndst->width - screenMargin.x - screenMargin.w-dx;
        if (ndw <= 0) return E_INVALID_PARA;   /* was UB: negative rs.w */
        rs.w = (int)(rs.w * (int64_t)ndw / dw); dw = ndw;
    }
    if(dy+dh>(int)ndst->height- screenMargin.y- screenMargin.h) {
        const int ndh = (int)ndst->height- screenMargin.y- screenMargin.h -dy;
        if (ndh <= 0) return E_INVALID_PARA;
        rs.h = (int)(rs.h * (int64_t)ndh / dh); dh = ndh;
    }

    /* Source-bounds clamp (case 12-2 sibling): a mid-resize compose can carry
     * a rect measured against the NEW frame while the surface is still the
     * OLD one - clip the read to what the source actually holds. Clamping
     * only rs (not dw/dh) turns the blit "scaling" for this frame - the G2D
     * scaler handles it and the memcpy route rejects scaling by design. */
    if (rs.x >= (int)nsrc->width || rs.y >= (int)nsrc->height) return E_INVALID_PARA;
    if ((int)rs.x + (int)rs.w > (int)nsrc->width)  rs.w = (uint32_t)((int)nsrc->width  - rs.x);
    if ((int)rs.y + (int)rs.h > (int)nsrc->height) rs.h = (uint32_t)((int)nsrc->height - rs.y);
    LOGV("Blit %p %d,%d-%d,%d -> %p %d,%d buffer=%p->%p",nsrc,rs.x,rs.y,rs.w,rs.h,ndst,dx,dy,pbs,pbd);
    pbs+=rs.y*nsrc->pitch+rs.x*4;
    if(ndst->ishw==0)pbd+=dy*ndst->pitch+dx*4;
    else pbd+=(dy+screenMargin.y)*ndst->pitch+(dx+screenMargin.x)*4;
    const int cpw=rs.w*4;
    if((dev->g2d<0)||((nsrc->ishw==0)&&(nsrc->kbuffer==NULL))){
        if (scaling)
            return E_ERROR;   /* memcpy route has no scaler - caller falls back */
#ifndef USE_PIXMAN
        for(y=0; y<rs.h; y++) {
            memcpy(pbd,pbs,cpw);
            pbs+=nsrc->pitch;
            pbd+=ndst->pitch;
        }
#else
        pixman_image_t *src_image = pixman_image_create_bits(PIXMAN_a8r8g8b8, nsrc->width, nsrc->height, (uint32_t*)nsrc->buffer, nsrc->pitch);
        pixman_image_t *dst_image = pixman_image_create_bits(PIXMAN_a8r8g8b8, ndst->width, ndst->height, (uint32_t*)ndst->buffer, ndst->pitch);
        pixman_image_composite(PIXMAN_OP_SRC, src_image,NULL/*mask*/, dst_image,rs.x, rs.y, 0, 0, dx, dy, rs.w, rs.h);
        pixman_image_unref(src_image);
        pixman_image_unref(dst_image);	
#endif
    }else{
        g2d_blt_h blt;
        bzero(&blt,sizeof(blt));
        /* flag_h is a route switch, not just rotation bits: any 0xff00 bit
         * (G2D_ROT_0 included) selects the legacy rot path, which has no
         * scaler. Scaled blits must stay at G2D_BLT_NONE_H (0) so the kernel
         * dispatches to the mixer, whose VSU scales src clip -> dst clip.
         * The framework never asks for rotation here (it pre-rotates window
         * canvases), so only the scale/1:1 distinction matters. */
        blt.flag_h = scaling ? G2D_BLT_NONE_H : (G2D_BLT_NONE|G2D_ROT_0);
        /* GFXBlitOpt.filter approximates: the classic g2d_blt_h API exposes
         * no interpolation field, so the VSU's resting sampler serves both
         * NEAREST (its point-sampled default — the dim tile's flat fill is
         * safe) and BILINEAR. */
        blt.src_image_h.width = nsrc->width;
        blt.src_image_h.height = nsrc->height;
        blt.src_image_h.laddr[0]=(uintptr_t)((nsrc->kbuffer||nsrc->ishw)?nsrc->kbuffer:nsrc->buffer);
        blt.src_image_h.clip_rect.x = rs.x;
        blt.src_image_h.clip_rect.y = rs.y;
        blt.src_image_h.clip_rect.w= rs.w;
        blt.src_image_h.clip_rect.h = rs.h;
        blt.src_image_h.format =G2D_FORMAT_ARGB8888;
        blt.src_image_h.align[0] = 0;
        blt.src_image_h.align[1] = blt.src_image_h.align[0];
        blt.src_image_h.align[2] = blt.src_image_h.align[0];
        blt.src_image_h.alpha = 255;
        blt.src_image_h.use_phy_addr = (nsrc->kbuffer!=NULL);
        //blit dest info
        blt.dst_image_h.clip_rect.x = dx;
        blt.dst_image_h.clip_rect.y = dy;
        blt.dst_image_h.clip_rect.w= dw;
        blt.dst_image_h.clip_rect.h = dh;
        blt.dst_image_h.width = ndst->width;
        blt.dst_image_h.height = ndst->height;
        blt.dst_image_h.mode = G2D_GLOBAL_ALPHA;
        blt.dst_image_h.laddr[0]=(uintptr_t)((ndst->kbuffer||ndst->ishw)?ndst->kbuffer:ndst->buffer);
        blt.dst_image_h.format =G2D_FORMAT_ARGB8888;
        blt.dst_image_h.align[0] = 0;
        blt.dst_image_h.align[1] = blt.dst_image_h.align[0];
        blt.dst_image_h.align[2] = blt.dst_image_h.align[0];        
        blt.dst_image_h.alpha = 255;
        blt.dst_image_h.use_phy_addr = (ndst->kbuffer!=NULL)||ndst->ishw;
        blt.dst_image_h.color = 0xee8899;

        if (ioctl(dev->g2d, G2D_CMD_BITBLT_H, &blt)< 0){
            LOGE("Error: G2D CMD BITBLT H failed");
            if (scaling) return E_ERROR;   /* e.g. VSU rejected the ratio - caller falls back */
        }
    }
    return 0;
}

int32_t GFXDestroySurface(GFXHANDLE surface) {
    FBSURFACE*surf=(FBSURFACE*)surface;
    FBDEVICE*dev=devs+surf->dispid;
    if(surf->used && (surf->kbuffer==NULL) && (surf->ishw==0)){
        free(surf->buffer);
        surf->buffer = NULL;
    }
    surf->used = 0;
    return 0;
}
