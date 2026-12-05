#include <cdtypes.h>
#include <cdgraph.h>
#include <cdlog.h>
#include <linux/fb.h>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <sys/mman.h>
#include <stdlib.h>
#include <string.h>
#include <cdinput.h>
#include <memory.h>
#include <stdio.h>
#include "mi_common.h"
#include "mi_sys.h"
#include "mi_gfx.h"
// #include "sstarFb.h"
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
    int current;
    int alpha;
    size_t msize;
    int used;
    int hasLogo;
    char*buffer;//drawbuffer
    char*orig_buffer;/*used only in double buffer*/
    MI_PHY kbuffer;/*kernel buffer address,MI_PHY unsigned long long,nullptr for usermemory surface()*/
} FBSURFACE;

#define DOUBLE_BUFFER 1 /* EXPERIMENT: single-buffer composites wrote the VISIBLE fb mid-scan (panel-tearing = the dialog 'wobble'); double-buffer flips land whole frames */
#define MAX_HWSURFACE 4
static FBDEVICE devs[2]= {-1};
static FBSURFACE *primarySurface;
static FBSURFACE devSurfaces[16];
/*if screensize it not macthed the driver size,margins is required*/
static GFXRect screenMargin={0,0,0,0};

static void gfxexit() {
    LOGI("gfxexit");
    MI_GFX_Close(0);
    MI_SYS_Exit(0);
}

void GFXSuspend(){
    int ret1,ret2;
    ret1=MI_GFX_Close(0);
    ret2=MI_SYS_Exit(0);
    printf("prepared to suspend gfxclose=%d sysexit=%d\r\n",ret1,ret2);
    system("/customer/suspend.sh");
    ret1=MI_SYS_Init(0);
    ret2=MI_GFX_Open(0);
    printf("suspend end,we are wake up now. sysinit=%d,gfxopen=%d\r\nd",ret1,ret2);
}

static void* loadLogo(const char*fileName){
    #define __tmin__(a,b) ((a)>(b)?(b):(a))
    struct stat st;
    if (lstat(fileName,&st) == 0) {            
        size_t rlen, tlen = 0;
        FILE *fo  = fopen(fileName, "rb");
        void*buffer=malloc(st.st_size);
        while (tlen < st.st_size && (rlen = fread(buffer + tlen, 1, __tmin__(st.st_size - tlen, 4096), fo)) > 0) {
            tlen += rlen;
        }
        fclose(fo);
        LOGI("Logo buf=%p blen=%u tlen=%u", buffer,st.st_size, tlen);
        return buffer;
    }
    return NULL;
}
static void showLogo(FBSURFACE*dst,void*buffer){
    memcpy(dst->buffer,buffer,dst->height*dst->pitch);
}
int GFXInit() {
    int ret;
    char*logoBuffer,*strMargin;
    FBDEVICE*dev=&devs[0];
    if(dev->fb>=0)return E_OK;
    memset(devs,0,sizeof(devs));
    ret = MI_SYS_Init(0);
    logoBuffer = loadLogo("logo.dat");
    LOGI("SYS_Init=%d",ret);
    ret = MI_GFX_Open(0);
    LOGI("MI_GFX_Open=%d",ret);
    devs[0].fb = open("/dev/fb0", O_RDWR);
    /* Every E_ERROR below must leave fb=-1: the memset above zeroes fb to 0
     * (== stdin, a "valid" fd) so the re-init guard at the top would false-
     * pass and serve a half-initialized pool. */
#define GFXINIT_FAIL(msg, ...) do{ LOGE(msg, ##__VA_ARGS__); devs[0].fb=-1; return E_ERROR; }while(0)
    // Get fixed screen information
    if(ioctl(dev->fb, FBIOGET_FSCREENINFO, &dev->fix) == -1) {
        GFXINIT_FAIL("Error reading fixed information fd=%d",dev->fb);
    }
    atexit(gfxexit);
    LOGI("fb %d mem.addr=%x fbmem.size=%d pitch=%d",dev->fb,devs[0].fix.smem_start,dev->fix.smem_len,dev->fix.line_length);
    // Get variable screen information
    if(ioctl(dev->fb, FBIOGET_VSCREENINFO, &dev->var) == -1) {
        GFXINIT_FAIL("Error reading variable information");
    }
    strMargin = getenv("SCREEN_MARGINS");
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
    devs[0].var.yoffset=0;//set first screen memory for display
    ret=ioctl(dev->fb,FBIOPUT_VSCREENINFO,&dev->var);
    LOGI("FBIOPUT_VSCREENINFO=%d",ret);
    LOGI("fb solution=%dx%d accel_flags=0x%x ScreenMargin=(%d,%d,%d,%d)[%s]",dev->var.xres,dev->var.yres,
        dev->var.accel_flags, screenMargin.x,screenMargin.y,screenMargin.w,screenMargin.h,strMargin);
    memset(devSurfaces,0,sizeof(devSurfaces));

    const size_t displayScreenSize=(dev->var.yres * dev->fix.line_length);
    const size_t screenSize = (dev->var.yres - screenMargin.y - screenMargin.h) * (dev->fix.line_length - (screenMargin.x + screenMargin.w)*4);
    const size_t allocedSize = displayScreenSize + screenSize * MAX_HWSURFACE;

    MI_PHY preallocedMem;
    void* preallocedVMem;
    ret = MI_SYS_MMA_Alloc(0,"mma_heap_name0",allocedSize,&preallocedMem);
    /* A failed alloc/mmap used to leave garbage in preallocedMem/VMem that
     * then seeded the whole surface pool. */
    if(ret!=0){
        GFXINIT_FAIL("MI_SYS_MMA_Alloc failed (%zu bytes) ret=%d",allocedSize,ret);
    }
    ret = MI_SYS_Mmap(preallocedMem,allocedSize, (void**)&preallocedVMem, FALSE);
    if(ret!=0||preallocedVMem==NULL){
        GFXINIT_FAIL("MI_SYS_Mmap failed ret=%d",ret);
    }
    devSurfaces[0].kbuffer= devs[0].fix.smem_start;
    devSurfaces[0].width = dev->var.xres;
    devSurfaces[0].height = dev->var.yres;
    devSurfaces[0].pitch = dev->fix.line_length;
#if defined(DOUBLE_BUFFER)&&DOUBLE_BUFFER
    devSurfaces[0].msize = dev->fix.smem_len;
#else
    devSurfaces[0].msize = displayScreenSize;
#endif
    const int isFBmemNotInAllocedMemRange =(devs[0].fix.smem_start+displayScreenSize<preallocedMem)
         ||(devs[0].fix.smem_start>preallocedMem+allocedSize);
    LOGI("fbmem %x is %s in prealocted memory's range(%llx,%llx)",devs[0].fix.smem_start,
	     (isFBmemNotInAllocedMemRange?"not":""),preallocedMem,preallocedMem+allocedSize);
    if(isFBmemNotInAllocedMemRange){
        for(int i=0;i<MAX_HWSURFACE+1;i++){
            devSurfaces[i+1].kbuffer= preallocedMem+screenSize*i;
            devSurfaces[i+1].buffer= preallocedVMem+screenSize*i;
            devSurfaces[i+1].msize = screenSize;
        }
    }else{
        LOGI("fbmem %x is in preallocted memory range(%llx,%llx)",devs[0].fix.smem_start,preallocedMem,preallocedMem+allocedSize);
        MI_PHY pmem= preallocedMem;
        void*vmem  = preallocedVMem;
        /* i bound: extreme screen margins shrink screenSize and would grow
         * the slot count past devSurfaces[16]. */
        for(int i=0; (pmem < preallocedMem +allocedSize) && (i<(int)(sizeof(devSurfaces)/sizeof(FBSURFACE)));i++){
            devSurfaces[i].kbuffer = pmem;
            devSurfaces[i].msize = screenSize;
            devSurfaces[i].buffer= vmem;
            const int isfbmem=(pmem!=devs[0].fix.smem_start);
            vmem+=isfbmem?displayScreenSize:screenSize;
            pmem+=isfbmem?displayScreenSize:screenSize;
            LOGI("[%d]mem=%llx,%p",i,pmem,vmem);
        }
    }
    //devSurfaces[0].buffer=(char*)mmap( dev->fix.smem_start,dev->fix.smem_len,PROT_READ | PROT_WRITE, MAP_SHARED,dev->fb, 0 );
    MI_SYS_Mmap(dev->fix.smem_start,dev->fix.smem_len, (void**)&devSurfaces[0].buffer, FALSE);
    if(logoBuffer){
        showLogo(&devSurfaces[0],logoBuffer);
        devSurfaces[0].hasLogo=1;
        free(logoBuffer);
    }

    for(int i =0;devSurfaces[i].kbuffer;i++){
        LOGI("Surface[%d]buffer=%llx/%p %d",i,devSurfaces[i].kbuffer,devSurfaces[i].buffer,devSurfaces[i].msize);
    }
#if defined(DOUBLE_BUFFER)&&DOUBLE_BUFFER
    MI_SYS_MemcpyPa(0,devSurfaces[0].kbuffer+screenSize,devSurfaces[0].kbuffer,screenSize);
#endif
    /* Snapshot the pool identities NOW, at init end — the getFreeFace guard
     * compares against these to detect post-init slot corruption (observed:
     * "%.2f"-like ASCII garbage written into a pool slot's kbuffer, then the
     * birth fill MemsetPa'd 2.4MB at that garbage physical address = instant
     * process death). A lazy first-create snapshot can itself capture the
     * already-corrupted value and let the bad slot through. */
    {
        extern MI_PHY gfxPoolKbSnapshot[MAX_HWSURFACE+2];
        extern void* gfxPoolBufSnapshot[MAX_HWSURFACE+2];
        for(int j=0;j<=MAX_HWSURFACE+1;j++){
            gfxPoolKbSnapshot[j]=devSurfaces[j].kbuffer;
            gfxPoolBufSnapshot[j]=devSurfaces[j].buffer;
        }
    }
    return E_OK;
}

int32_t GFXGetDisplayCount() {
    return 1;
}

int32_t GFXGetDisplaySize(int dispid,uint32_t*width,uint32_t*height) {
    if(dispid<0||dispid>=GFXGetDisplayCount())
        return E_ERROR;
    LOGI_IF(width==NULL||height==NULL,"Params Error");
    FBDEVICE*dev=&devs[dispid];
    *width =dev->var.xres - screenMargin.x - screenMargin.w;
    *height=dev->var.yres - screenMargin.y - screenMargin.h;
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
    return E_OK;
}


static void toMIGFX(const FBSURFACE*fb,MI_GFX_Surface_t*gfx) {
    gfx->eColorFmt= E_MI_GFX_FMT_ARGB8888;
    gfx->u32Width = fb->width;
    gfx->u32Height= fb->height;
    gfx->u32Stride= fb->pitch;
    gfx->phyAddr  = fb->kbuffer;
}

int32_t GFXFillRect(GFXHANDLE surface,const GFXRect*rect,uint32_t color,GFXOp op) {
    /* TODO(ledger): MI_GFX_QuickFill is raw-only. A kbuffer-backed solid
     * scratch surface + 1:1 MI_GFX_BitBlit (ONE/INVSRCALPHA, ALPHACHANNEL|
     * SRC_PREMULTIPLY|COLORALPHA, alpha from u32GlobalSrcConstColor) serves
     * OVER with the scaler never engaged — costs one screen-sized pool slot. */
    if (op == GOP_SRC_OVER) return E_ERROR;
    FBSURFACE*ngs=(FBSURFACE*)surface;
    uint32_t x,y;
    MI_S32 ret;
    MI_SYS_FrameData_t dt;
    GFXRect rec= {0,0,0,0};
    rec.w=ngs->width;
    rec.h=ngs->height;
    if(rect)rec=*rect;
    if(ngs->kbuffer) {
        MI_U16 fence = 0;   /* never feed a stale/uninit fence into WaitAllDone */
        MI_GFX_Surface_t gfxsurf;
        MI_GFX_Rect_t mirec;
        toMIGFX(ngs,&gfxsurf);
        mirec.s32Xpos = rec.x;
        mirec.s32Ypos = rec.y;
        mirec.u32Width= rec.w;
        mirec.u32Height=rec.h;
        ret=MI_GFX_QuickFill(0,&gfxsurf,&mirec,color,&fence);
        MI_GFX_WaitAllDone(0,FALSE,fence);
        LOGV("Fill(%d,%d,%d,%d) with %x",rec.x,rec.y,rec.w,rec.h,color);
    } else {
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
    }
    LOGV("FillRect %p %d,%d-%d,%d color=0x%x pitch=%d ret=%d",ngs,rec.x,rec.y,rec.w,rec.h,color,ngs->pitch,ret);
    return E_OK;
}

#define DMAFLIP 1//uncomment this line to use GFXFLIP

int32_t GFXFlip(GFXHANDLE surface) {
    FBSURFACE*surf=(FBSURFACE*)surface;
    const size_t screen_size=surf->height*surf->pitch;
    if(surf->ishw && (surf->msize>screen_size) ) {
        FBDEVICE*dev=&devs[surf->dispid];
        /* No explicit FBIO_WAITFORVSYNC: FBIOPAN_DISPLAY itself blocks until
         * the next vblank on this driver (measured ~14ms), so waiting first
         * made every flip skip an edge — 60Hz panel paced at 30fps. */
        /* PAN FIRST, then memcpy displayed→idle. Pointer trace (both orders
         * walked frame by frame — the rule: a buffer's identity is "who did
         * the LAST pan display", never "the other one"):
         *  - memcpy FIRST hits the buffer the panel is STILL scanning (the
         *    copy target only becomes idle AFTER the pan switches the display
         *    to the just-composed buffer) = the historical mid-scan tear.
         *  - PAN FIRST makes the copy target idle and the copy source
         *    display-only-read. The async MemcpyPa DMA (measured max 3ms) is
         *    covered not by this pan's wait (the copy is issued after the pan
         *    returned) but by the FRAME CADENCE: its next reader is the next
         *    frame s compose, 16-33ms away — margin 2-5x (measured on hardware). */
        int ret = ioctl(dev->fb, FBIOPAN_DISPLAY, &dev->var);
        if(surf->current==0) {
            LOGI_IF(dev->fix.smem_start!=surf->kbuffer,"kbuffer error1");
            /* composed [0]; the pan above (yoffset==0) is displaying [0] */
            MI_SYS_MemcpyPa(0,surf->kbuffer+screen_size,surf->kbuffer,screen_size);
            surf->buffer = surf->orig_buffer+screen_size;
            surf->kbuffer+=screen_size;
            dev->var.yoffset = dev->var.yres; /* next flip pans to [1] */
        } else {
            LOGI_IF(dev->fix.smem_start!=surf->kbuffer-screen_size,"kbuffer error2");
            /* composed [1]; the pan above (yoffset==yres) is displaying [1] */
            MI_SYS_MemcpyPa(0,surf->kbuffer-screen_size,surf->kbuffer,screen_size);
            surf->buffer = surf->orig_buffer;
            surf->kbuffer-=screen_size;
            dev->var.yoffset = 0; /* next flip pans to [0] */
        }
        surf->current=(surf->current+1)%2;
        LOGI_IF(ret<0,"FBIOPAN_DISPLAY=%d yoffset=%d res=%dx%d dev=%p fb=%d",ret,dev->var.yoffset,dev->var.xres,dev->var.yres,dev,dev->fb);
    }
    return 0;
}

static int setfbinfo(FBSURFACE*surf) {
    int rc=-1;
    FBDEVICE*dev=&devs[surf->dispid];
    struct fb_var_screeninfo*v = &dev->var;
    v->bits_per_pixel = 32;
    switch(surf->format) {
    case GPF_ARGB:
        v->transp.offset=24;  v->transp.length=8;
        v->red.offset=16;     v->red.length=8;
        v->green.offset=8;    v->green.length=8;
        v->blue.offset=0;     v->blue.length=8;
        break;
    case GPF_ABGR:
        v->transp.offset=24;  v->transp.length=8;
        v->blue.offset=16;    v->blue.length=8;
        v->green.offset=8;    v->green.length=8;
        v->red.offset=0;      v->red.length=8;
        break;
    default:
        break;
    }
    rc=ioctl(dev->fb,FBIOPUT_VSCREENINFO,v);
    LOGD("FBIOPUT_VSCREENINFO=%d",rc);
    return rc;
}

/* Pool identity snapshot, taken at GFXInit end (see there for why). */
MI_PHY gfxPoolKbSnapshot[MAX_HWSURFACE+2];
void* gfxPoolBufSnapshot[MAX_HWSURFACE+2];

static FBSURFACE*getFreeFace(){
    for(int i=0;i<sizeof(devSurfaces)/sizeof(FBSURFACE);i++){
        if(!devSurfaces[i].used){
            /* Slots beyond the init'd pool [0..MAX_HWSURFACE] are anonymous:
             * clear the identity fields so CreateSurface mallocs a real buffer.
             * In-pool slots whose kbuffer no longer matches the init snapshot
             * were CORRUPTED post-init (observed: "%.2f"-like ASCII garbage in
             * kbuffer — the birth fill then MemsetPa'd 2.4MB at that garbage
             * physical address = instant process death). Demote any mismatched
             * slot to software and leave a breadcrumb. */
            if(i <= MAX_HWSURFACE+1){
                if(devSurfaces[i].kbuffer != gfxPoolKbSnapshot[i]){
                    /* hex fingerprint of the corrupting bytes: "1b 5b 30 6d
                     * 0d 0a" = "\x1b[0m\r\n" (cdlog strcat overflow); pure
                     * ASCII digits+dots = a %.2f-format writer. */
                    const unsigned char* gb=(const unsigned char*)&devSurfaces[i].kbuffer;
                    LOGE("slot[%d] kbuffer %llx corrupted (was %llx) bytes %02x %02x %02x %02x %02x %02x %02x %02x - demoting to software",
                         i,devSurfaces[i].kbuffer,gfxPoolKbSnapshot[i],
                         gb[0],gb[1],gb[2],gb[3],gb[4],gb[5],gb[6],gb[7]);
                    devSurfaces[i].kbuffer=0;
                    devSurfaces[i].buffer=NULL;
                }
            }else if(devSurfaces[i].kbuffer){
                LOGE("anon slot[%d] kbuffer %llx not cleared - demoting to software",
                     i,devSurfaces[i].kbuffer);
                devSurfaces[i].kbuffer=0;
                devSurfaces[i].buffer=NULL;
            }
            devSurfaces[i].used++;
            return devSurfaces+i;
        }
    }
    return NULL;
}

int32_t GFXCreateSurface(int dispid,GFXHANDLE*surface,uint32_t width,uint32_t height,int32_t format,bool hwsurface) {
    FBSURFACE*surf=getFreeFace();
    /* 16 slots exhausted (popup+toast stacking) used to NULL-deref here. */
    if(surf==NULL){
        LOGE("no free surface slot (%dx%d hw=%d)",width,height,hwsurface);
        return E_ERROR;
    }
    FBDEVICE*dev = &devs[dispid];
    surf->dispid = dispid;
    surf->width  = hwsurface?dev->var.xres:width;
    surf->height = hwsurface?dev->var.yres:height;
    surf->format = format;
    surf->ishw = hwsurface;
    surf->pitch= surf->width*4;
    surf->current = 0;
    /* msize must be set EVERY create: in DOUBLE_BUFFER mode the old #if left
     * it at the reused slot's stale value (a 480x290 window inheriting the
     * full-screen 2457600) — over-allocating mallocs and, on a pool slot,
     * making the birth-fill MemsetPa run 4x past the surface. hw=1 keeps the
     * whole-fb size (the flip gate tests msize>screen_size). */
    if(hwsurface){
#if defined(DOUBLE_BUFFER)&&DOUBLE_BUFFER
        surf->msize = dev->fix.smem_len;
#else
        surf->msize= surf->pitch*surf->height;
#endif
    }else{
        surf->msize= surf->pitch*surf->height;
    }
    MI_S32 ret=0;
    if(hwsurface) {
#if !defined(DOUBLE_BUFFER)||(DOUBLE_BUFFER==0)
        dev->var.yoffset=0;
        LOGI("ioctl offset(0)=%d dev=%p ret=%d",ioctl(dev->fb,FBIOPAN_DISPLAY,&dev->var),dev,ret);
#else// DOUBLE_BUFFER
        /* Display [0] (== the seeded [1] at this point, no visual change):
         * GFXFlip pans BEFORE its bookkeeping, using the yoffset left by the
         * previous pan — leaving yres here made the first flip display the
         * stale clone and its branch memcpy hit the still-displayed buffer
         * (one-frame tear at every launch). With 0, flip 1 pans to [0] =
         * the first compose's target and the whole chain is invariant. */
        dev->var.yoffset=0;
        LOGI("ioctl offset(0)=%d dev=%p",ioctl(dev->fb,FBIOPAN_DISPLAY,&dev->var),dev);
#endif
        primarySurface = surf;
    } else {
        if(surf->kbuffer==0){
            surf->buffer = (char*)malloc(surf->msize);
            memset(surf->buffer,0,surf->msize);
        }
    }
    /* Birth fill must be TRANSPARENT (0x00000000), not opaque black: with
     * premultiplied-OVER compositing the unpainted surround of a window
     * (the 16dp inset ring around a dialog panel, the toast margin bands)
     * must be alpha=0 to let the windows below show through. The old
     * 0xFF000000 fill made the ring opaque black AND flashed it at full
     * opacity for the ~200ms before the dialog's first content frame
     * (the window is composed from birth; the fade is painted inside it). */
    /* Birth fill TRANSPARENT: dialog windows are composed from birth while
     * their content fade is still climbing (measured ~200ms of alpha<1), so
     * the unpainted ring must be alpha=0 — the windows below show through
     * (an FF000000 fill flashes an opaque black rectangle for those frames;
     * it served only as a diagnostic marker while tuning the fades). */
    if(surf->kbuffer&&(surf->hasLogo==0)) MI_SYS_MemsetPa(0,surf->kbuffer,0x00000000,surf->msize);
    surf->orig_buffer = surf->buffer;
    if(hwsurface) setfbinfo(surf);
    surf->ishw = hwsurface;
    surf->alpha= 255;
    LOGI("Surface=%p buf=%llx/%p size=%dx%d/%d hw=%d",surf,surf->kbuffer,surf->buffer,surf->width,surf->height,surf->msize,hwsurface);
    *surface=surf;
    return E_OK;
}

#define MIN(x,y) ((x)>(y)?(y):(x))
int32_t GFXBlit(GFXHANDLE dstsurface, const GFXRect* dstrect, GFXHANDLE srcsurface,const GFXRect*srcrect,const GFXBlitOpt* blitopt) {
    int dx = dstrect ? dstrect->x : 0;   /* mutable: the clamp below adjusts */
    int dy = dstrect ? dstrect->y : 0;

    unsigned int x,y,sw,sh;
    FBSURFACE*ndst=(FBSURFACE*)dstsurface;
    FBSURFACE*nsrc=(FBSURFACE*)srcsurface;
    GFXRect rs= {0,0};
    uint8_t*pbs=(uint8_t*)nsrc->buffer;
    uint8_t*pbd=(uint8_t*)ndst->buffer;
    int ret;
    MI_U16 fence;
    MI_GFX_Opt_t opt;
    MI_GFX_Surface_t gfxsrc,gfxdst;
    MI_GFX_Rect_t stSrcRect, stDstRect;

    rs.w = nsrc->width;
    rs.h = nsrc->height;
    if(srcrect)rs=*srcrect;

    LOGD_IF(ndst!=primarySurface&&ndst->ishw,"dst is not primarySurface");
    if(((int)rs.w+dx<=0)||((int)rs.h+dy<=0)||(dx>=(int)ndst->width)||(dy>=(int)ndst->height)||(rs.x<0)||(rs.y<0)){
        LOGD("dx=%d,dy=%d rs=(%d,%d-%d,%d)",dx,dy,rs.x,rs.y,rs.w,rs.h);
        return E_INVALID_PARA;
    }

    LOGV("Blit %p(%d,%d,%d,%d)->%p(%d,%d,%d,%d)",nsrc,rs.x,rs.y,rs.w,rs.h,ndst,dx,dy,rs.w,rs.h);
    if(dx<0){ rs.x -= dx; rs.w = (int)rs.w + dx; dx = 0;}
    if(dy<0){ rs.y -= dy; rs.h = (int)rs.h + dy; dy = 0;}

    //dx += screenMargin.x;
    //dy += screenMargin.y;
    if(dx + rs.w > ndst->width - screenMargin.x - screenMargin.w)
        rs.w = ndst->width - screenMargin.x - screenMargin.w - dx;
    if(dy + rs.h > ndst->height - screenMargin.y- screenMargin.h)
        rs.h = ndst->height- screenMargin.y - screenMargin.h - dy;
	
    /* Source-bounds clamp (case 12-2 sibling): a mid-resize compose can carry
     * a rect measured against the NEW frame while the surface is still the
     * OLD one - clip the read to what the source actually holds. */
    if (rs.x >= (int)nsrc->width || rs.y >= (int)nsrc->height) return E_INVALID_PARA;
    if ((int)rs.x + (int)rs.w > (int)nsrc->width)  rs.w = (uint32_t)((int)nsrc->width  - rs.x);
    if ((int)rs.y + (int)rs.h > (int)nsrc->height) rs.h = (uint32_t)((int)nsrc->height - rs.y);
    toMIGFX(nsrc,&gfxsrc);
    toMIGFX(ndst,&gfxdst);
    bzero(&opt,sizeof(opt));

    /* Effective compositing parameters: a non-NULL opt overrides BOTH the
     * operator and the alpha (stateless call-site form); NULL keeps the
     * default (OVER, opaque). */
    const uint8_t effAlpha = blitopt ? blitopt->alpha : 255;
    const GFXOp effOp = blitopt ? blitopt->op : GOP_SRC_OVER;
    opt.u32GlobalSrcConstColor = effAlpha<<24;
    opt.u32GlobalDstConstColor = 0xFF000000;
    if (effOp == GOP_SRC_COPY) {
        /* Pure copy (opaque sources): no blend, no destination read — the
         * fast path for known-opaque windows. Stamps alpha edges raw. */
        opt.eSrcDfbBldOp = E_MI_GFX_DFB_BLD_ONE;
        opt.eDstDfbBldOp = E_MI_GFX_DFB_BLD_ZERO;
        opt.eDFBBlendFlag = E_MI_GFX_DFB_BLEND_NOFX;
    } else {
        /* Premultiplied source-over (cairo CAIRO_OPERATOR_OVER): out = src +
         * dst*(1 - src.a), per-pixel alpha, source already premultiplied
         * (cairo ARGB32). Identity for fully opaque pixels, so every window
         * can ride it; alpha=0 areas (the 16dp inset ring around a dialog
         * panel, the toast margin bands) keep the destination instead of
         * stamping their premultiplied black (0x00000000) over it - the old
         * ONE/ZERO/NOFX pure copy painted those as black rims. */
        opt.eSrcDfbBldOp = E_MI_GFX_DFB_BLD_ONE;
        opt.eDstDfbBldOp = E_MI_GFX_DFB_BLD_INVSRCALPHA;
        opt.eDFBBlendFlag= E_MI_GFX_DFB_BLEND_ALPHACHANNEL
                         | E_MI_GFX_DFB_BLEND_SRC_PREMULTIPLY;
        if(effAlpha!=255){
            /* Whole-surface fade: COLORALPHA multiplies the per-pixel alpha
             * by the const color's A byte, i.e. out = src*g + dst*(1-src.a*g)
             * — the GE equivalent of cairo paint_with_alpha(g) on
             * premultiplied content. */
            opt.eDFBBlendFlag |= E_MI_GFX_DFB_BLEND_COLORALPHA;
        }
    }
    opt.stClipRect.s32Xpos = dx+screenMargin.x*(ndst->ishw?1:0);
    opt.stClipRect.s32Ypos = dy+screenMargin.y*(ndst->ishw?1:0);
    opt.stClipRect.u32Width= rs.w;
    opt.stClipRect.u32Height=rs.h;
    /*if(nsrc->alpha!=255){
        opt.u32GlobalSrcConstColor = 0x00FFFFFF|(0xa0<<24);//(nsrc->alpha<<24);
        opt.u32GlobalDstConstColor = 0xFFFFFFFF;
        opt.eSrcDfbBldOp  = E_MI_GFX_DFB_BLD_ONE;// 透叠
        opt.eDstDfbBldOp  = E_MI_GFX_DFB_BLD_INVSRCALPHA;
        opt.eDFBBlendFlag = E_MI_GFX_DFB_BLEND_COLORALPHA
	          | E_MI_GFX_DFB_BLEND_ALPHACHANNEL
              | E_MI_GFX_DFB_BLEND_SRC_PREMULTIPLY;
    }else{
        opt.u32GlobalSrcConstColor = 0xFFFFFFFF;
        opt.u32GlobalDstConstColor = 0xFFFFFFFF;
        opt.eSrcDfbBldOp  = E_MI_GFX_DFB_BLD_ONE;  // 透叠
        //opt.eDFBBlendFlag = E_MI_GFX_DFB_BLEND_COLORALPHA;E_MI_GFX_DFB_BLEND_COLORIZE
        opt.eDFBBlendFlag = E_MI_GFX_DFB_BLEND_SRC_PREMULTIPLY;
    }*/
    opt.eMirror = E_MI_GFX_MIRROR_NONE;
    opt.eRotate = E_MI_GFX_ROTATE_0;
    if (dstrect && (dstrect->w != rs.w || dstrect->h != rs.h)) {
        /* GFXBlitOpt.filter (cdgraph.h): NEAREST is texel-exact — the mode
         * the dim tile's 1x1 solid fill needs (bilinear weights a lone texel
         * by sample distance = a triangle gradient, not a flat fill);
         * BILINEAR stays the default for scaled UI surfaces. */
        opt.eMode = (blitopt && blitopt->filter == GFX_SCALE_NEAREST)
                  ? E_MI_GFX_BITBLT_MODE_NEAREST
                  : E_MI_GFX_BITBLT_MODE_BILINEAR;
    }

    stSrcRect.s32Xpos = rs.x;
    stSrcRect.s32Ypos = rs.y;
    stSrcRect.u32Width = rs.w;
    stSrcRect.u32Height= rs.h;

    stDstRect.s32Xpos = dx+screenMargin.x*(ndst->ishw?1:0);
    stDstRect.s32Ypos = dy+screenMargin.y*(ndst->ishw?1:0);
    stDstRect.u32Width = dstrect ? dstrect->w : rs.w;
    stDstRect.u32Height= dstrect ? dstrect->h : rs.h;
    LOGV("*Blit %p(%d,%d,%d,%d)->%p(%d,%d,%d,%d) gfx.src=%dx%dx%d/%d@%llx gfx.dst=%dx%dx%d/%d@%llx",
        nsrc,stSrcRect.s32Xpos,stSrcRect.s32Ypos, stSrcRect.u32Width, stSrcRect.u32Height,
        ndst,stDstRect.s32Xpos,stDstRect.s32Ypos, stDstRect.u32Width,stDstRect.u32Height,
        nsrc->width,nsrc->height,nsrc->pitch,gfxsrc.u32Stride,nsrc->kbuffer,
        ndst->width,ndst->height,ndst->pitch,gfxdst.u32Stride,ndst->kbuffer);
    ret = -1;
    if(nsrc->kbuffer && ndst->kbuffer){
        fence = 0;   /* never feed a stale stack fence into WaitAllDone */
        ret = MI_GFX_BitBlit(0,&gfxsrc,&stSrcRect,&gfxdst, &stDstRect,&opt,&fence);
        if (ret == 0)
            /* wait OWN fence, not the whole device queue: the GE is a
             * system-wide resource and wait-all would also wait any other
             * process's jobs (we're serial submitters, so own-fence is
             * sufficient for our ordering). */
            MI_GFX_WaitAllDone(0,FALSE,fence);
        else
            LOGE("MI_GFX_BitBlit ret=%d (%dx%d@%d,%d) - falling back to software blend",
                 ret, rs.w, rs.h, dx, dy);
    }
    if(ret != 0){
        /* Software premultiplied source-over (the same math as the GE
         * config above), for user-memory surfaces without kbuffer. */
        pbs+=rs.y*nsrc->pitch+rs.x*4;
        pbd+=dy*ndst->pitch+dx*4;
        const uint32_t g = effAlpha;   /* effective opacity (opt override or surface), 255 = no fade */
        for(y=0; y<rs.h; y++) {
            const uint32_t* ps=(const uint32_t*)pbs;
            uint32_t* pd=(uint32_t*)pbd;
            for(x=0; x<rs.w; x++) {
                /* effective alpha = pixel alpha x surface opacity (mirrors the
                 * GE COLORALPHA path so malloc-backed surfaces fade too).
                 * Premultiplied source: BOTH rgb and a scale by g:
                 * out.rgb = (src.rgb*g + dst.rgb*(255-effa)) / 255 */
                const uint32_t sa=((ps[x]>>24)*g+127)/255;
                if(sa==255 && g==255) { pd[x]=ps[x]; continue; }
                if(sa==0) continue;               /* keep destination */
                const uint32_t ia=255-sa, sb=ps[x], db=pd[x];
                const uint32_t out=0xFF000000u
                    | (((sb&0xFF)*g    + (db&0xFF)*ia     + 127)/255)
                    | (((((sb>>8)&0xFF)*g + ((db>>8)&0xFF)*ia  + 127)/255)<<8)
                    | (((((sb>>16)&0xFF)*g + ((db>>16)&0xFF)*ia + 127)/255)<<16);
                pd[x]=out;
            }
            pbs += nsrc->pitch;
            pbd += ndst->pitch;
        }
    }
    return 0;
}

int32_t GFXBatchBlit(GFXHANDLE dstsurface,const GFXPoint*dest_point,GFXHANDLE srcsurface,const GFXRect*srcrects) {
    return 0;
}

int32_t GFXDestroySurface(GFXHANDLE surface) {
    FBSURFACE*surf=(FBSURFACE*)surface;
    LOGI("GFXDestroySurface %p:%llx/%p",surf,surf->kbuffer,surf->buffer);
    if( surf->used && (surf->kbuffer==NULL) ) { //user space memory surface
        free(surf->buffer);
        surf->buffer = NULL;
    }
    /* Pool slot going back: restore the identity the pool was born with. A
     * primary destroyed mid-ping-pong would otherwise return with kbuffer
     * at base+screensize (the next guard then demotes the slot, and a demoted
     * slot served to a hw request would feed phyAddr=0 to MI_GFX). */
    {
        const int idx = (int)(surf - devSurfaces);
        if(idx>=0 && idx<=MAX_HWSURFACE+1 && gfxPoolKbSnapshot[idx]!=0){
            surf->kbuffer = gfxPoolKbSnapshot[idx];
            surf->buffer  = (char*)gfxPoolBufSnapshot[idx];
        }
    }
    surf->used=0;
    return 0;
}
