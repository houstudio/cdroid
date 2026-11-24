#include <stdio.h>
#include <pthread.h>
#include <cdgraph.h>
#include <cdlog.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <cdinput.h>
#include <core/eventcodes.h>
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <GLES3/gl3ext.h>
#include <android/hardware_buffer.h>
#include "android_native_app_glue.h"

typedef struct {
    EGLDisplay display;
    int width;
    int height;
    int pitch;
    char* buffer;
} FBDEVICE;

typedef struct {
    int dispid;
    GLuint texture;
    uint32_t width;
    uint32_t height;
    uint32_t pitch;
    int format;
    int ishw;
    char*buffer;
} FBSURFACE;

GLuint primarySurfaceTexture;
static FBDEVICE devs[2]= {0};
static GFXRect screenMargin= {0};

/* Composition buffer is written by the CDROID thread (GFXBlit memcpy) and
 * uploaded by the host's vsync thread (GFXPresent) — the ONLY thread with a
 * current EGL context. One bounding dirty rect per frame guards the handoff;
 * the GL texture itself is created lazily on the vsync thread for the same
 * reason (GFXCreateSurface runs with no context). */
static pthread_mutex_t presentLock = PTHREAD_MUTEX_INITIALIZER;
static GFXRect dirtyRect = {0,0,0,0};
static FBSURFACE* hwSurface = NULL;

int32_t GFXInit() {
    if(devs[0].display)return E_OK;
    memset(devs,0,sizeof(devs));
    FBDEVICE*dev=&devs[0];
    const char*strMargins=getenv("SCREEN_MARGINS");
    const char* DELIM=",;";
    if(strMargins){
        char *sm  = strdup(strMargins);
        char*token= strtok(sm,DELIM);
        screenMargin.x = atoi(token);
        token = strtok(NULL,DELIM);
        screenMargin.y = atoi(token);
        token = strtok(NULL,DELIM);
        screenMargin.w = atoi(token);
        token = strtok(NULL,DELIM);
        screenMargin.h = atoi(token);
        free(sm);
    }
    devs[0].display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    return E_OK;
}

int32_t GFXGetDisplayCount() {
    return 1;
}

int32_t GFXGetDisplaySize(int dispid,uint32_t*width,uint32_t*height) {
    if(dispid<0||dispid>=GFXGetDisplayCount())return E_ERROR;
    const char*env = getenv("SCREEN_SIZE");
    if(env==NULL) {
        *width = 1280;//dispCfg.width;
        *height= 720;//dispCfg.height;
    } else {
        *width=atoi(env)- screenMargin.x - screenMargin.w;
        env =strpbrk(env,"x*,");
        if((*width<=0)||(env==NULL)) exit(-1);
        *height = atoi(env+1)- screenMargin.y - screenMargin.h;
        if(*height<=0) exit(-1);
    }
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
    *buffer= ngs->buffer;
    *pitch = ngs->pitch;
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
    /* No blending fill here; also note this backend presents only
     * GFXBlit-tracked dirty rects, so an OVER path would need dirty-marking. */
    if (op == GOP_SRC_OVER) return E_ERROR;
    FBSURFACE*ngs=(FBSURFACE*)surface;
    uint32_t x,y;
    GFXRect rec= {0,0,0,0};
    rec.w = ngs->width;
    rec.h = ngs->height;
    if(rect) rec=*rect;
    LOGV("FillRect %p %d,%d-%d,%d color=0x%x pitch=%d",ngs,rec.x,rec.y,rec.w,rec.h,color,ngs->pitch);
    uint32_t* fb = (uint32_t*)(ngs->buffer + ngs->pitch * rec.y + rec.x * 4);
    uint32_t* fbtop = fb;
    for (x = 0; x < rec.w; x++)fb[x] = color;
    const int cpw = rec.w * 4;
    for (y = 1; y < rec.h; y++) {
        fb += (ngs->pitch >> 2);
        memcpy(fb, fbtop, cpw);
    }
    return E_OK;
}

int32_t GFXFlip(GFXHANDLE surface) {
    FBSURFACE*surf= (FBSURFACE*)surface;
    FBDEVICE *dev = devs+surf->dispid;
    if(surf->ishw) {
        //XFlush(devs[0].display);
    }
    return 0;
}

int32_t GFXCreateSurface(int dispid,GFXHANDLE*surface,uint32_t width,uint32_t height,int32_t format,bool hwsurface) {
    FBSURFACE*surf = (FBSURFACE*)malloc(sizeof(FBSURFACE));
    FBDEVICE*dev= &devs[dispid];
    surf->dispid= dispid;
    surf->width = width;
    surf->height= height;
    if(hwsurface) {/* remember the screen size; hwSurface feeds GFXPresent */
        dev->width = width;
        dev->height= height;
        hwSurface = surf;
    }
    surf->format= format;
    surf->ishw  = hwsurface;
    surf->pitch = width*4;
    surf->texture = 0; /* created lazily on the vsync thread (GL lives there) */
    surf->buffer = calloc(1,surf->pitch*surf->height);
    LOGI("surface=%x buf=%p size=%dx%dx%d hw=%d",surf,surf->buffer,width,height,surf->pitch,hwsurface);
    *surface = surf;
    return E_OK;
}


int32_t GFXBlit(GFXHANDLE dstsurface, const GFXRect* dstrect, GFXHANDLE srcsurface,const GFXRect*srcrect, const GFXBlitOpt* opt) {
    int dx = dstrect ? dstrect->x : 0;   /* mutable: the clamp below adjusts */
    int dy = dstrect ? dstrect->y : 0;
    if (dstrect != NULL) {
        const uint32_t sw = srcrect ? srcrect->w : ((FBSURFACE*)srcsurface)->width;
        const uint32_t sh = srcrect ? srcrect->h : ((FBSURFACE*)srcsurface)->height;
        if (dstrect->w != sw || dstrect->h != sh)
            return E_ERROR;   /* scaling needs a scaler - not on this backend */
    }

    /* Capability gate: this backend ignores compositing ops - reject
     * non-default requests so the caller falls back to its software route
     * instead of silently hard-cutting. NULL/historic requests pass. */
    if (opt != NULL && (opt->op != GOP_SRC_OVER || opt->alpha != 255
           ))
        return E_ERROR;   /* no scaler on this backend */
    (void)opt;
    unsigned int x,y,sw,sh;
    FBSURFACE*ndst = (FBSURFACE*)dstsurface;
    FBSURFACE*nsrc = (FBSURFACE*)srcsurface;
    GFXRect rs = {0,0};
    uint8_t*pbs= (uint8_t*)nsrc->buffer;
    uint8_t*pbd= (uint8_t*)ndst->buffer;
    rs.w = nsrc->width;
    rs.h = nsrc->height;
    if(srcrect)rs = *srcrect;
    if(((int)rs.w+dx<=0)||((int)rs.h+dy<=0)||(dx>=(int)ndst->width)||(dy>=(int)ndst->height)||(rs.x<0)||(rs.y<0)) {
        LOGV("dx=%d,dy=%d rs=(%d,%d-%d,%d)",dx,dy,rs.x,rs.y,rs.w,rs.h);
        return E_INVALID_PARA;
    }

    LOGV("Blit %p[%dx%d] %d,%d-%d,%d -> %p[%dx%d] %d,%d",nsrc,nsrc->width,nsrc->height,
         rs.x,rs.y,rs.w,rs.h,ndst,ndst->width,ndst->height,dx,dy);
    if(dx<0) {
        rs.x-=dx;
        rs.w=(int)rs.w+dx;
        dx=0;
    }
    if(dy<0) {
        rs.y-=dy;
        rs.h=(int)rs.h+dy;
        dy=0;
    }
    if(dx+rs.w>ndst->width - screenMargin.x - screenMargin.w)
        rs.w = ndst->width - screenMargin.x - screenMargin.w-dx;
    if(dy+rs.h>ndst->height- screenMargin.y- screenMargin.h)
        rs.h = ndst->height- screenMargin.y- screenMargin.h -dy;

    LOGV("Blit %p %d,%d-%d,%d -> %p %d,%d buffer=%p->%p",nsrc,rs.x,rs.y,rs.w,rs.h,ndst,dx,dy,pbs,pbd);
    pbs += rs.y * nsrc->pitch + rs.x * 4;
    if (ndst->ishw == 0)pbd += dy * ndst->pitch + dx * 4;
    else pbd += (dy + screenMargin.y) * ndst->pitch + (dx + screenMargin.x) * 4;
    const int cpw = rs.w * 4;
    for (y = 0; y < rs.h; y++) {
        memcpy(pbd, pbs, cpw);
        pbs += nsrc->pitch;
        pbd += ndst->pitch;
    }
    if(ndst->ishw) {
        /* CDROID thread: widen the dirty rect only; the vsync thread uploads */
        pthread_mutex_lock(&presentLock);
        if((dirtyRect.w==0)||(dirtyRect.h==0)) {
            dirtyRect.x=dx; dirtyRect.y=dy; dirtyRect.w=rs.w; dirtyRect.h=rs.h;
        } else {
            const int x1 = dirtyRect.x < dx ? dirtyRect.x : dx;
            const int y1 = dirtyRect.y < dy ? dirtyRect.y : dy;
            const int x2 = (int)dirtyRect.x+(int)dirtyRect.w > dx+(int)rs.w ? (int)dirtyRect.x+(int)dirtyRect.w : dx+(int)rs.w;
            const int y2 = (int)dirtyRect.y+(int)dirtyRect.h > dy+(int)rs.h ? (int)dirtyRect.y+(int)dirtyRect.h : dy+(int)rs.h;
            dirtyRect.x=x1; dirtyRect.y=y1; dirtyRect.w=x2-x1; dirtyRect.h=y2-y1;
        }
        pthread_mutex_unlock(&presentLock);
    }
    return 0;
}

int32_t GFXDestroySurface(GFXHANDLE surface) {
    FBSURFACE* surf = (FBSURFACE*)surface;
    pthread_mutex_lock(&presentLock);
    if(hwSurface==surf) hwSurface = NULL;
    pthread_mutex_unlock(&presentLock);
    /* the GL texture outlives the surface (no context on this thread); the
       process tears the whole EGL state down anyway */
    free(surf->buffer);
    surf->buffer = NULL;
    free(surf);
    return 0;
}


/* Vsync-thread entry: upload the dirty region of the composition buffer to
 * the GL texture (creating it on first use — the only thread with a current
 * EGL context) and report whether a new frame went up. Caller draws + swaps
 * on 1 and skips the frame on 0. */
int32_t GFXPresent() {
    FBSURFACE*surf;
    int posted = 0;
    if(hwSurface==NULL)return 0;
    pthread_mutex_lock(&presentLock);
    surf = hwSurface;
    if(surf&&(dirtyRect.w>0)&&(dirtyRect.h>0)) {
        if(surf->texture==0) {
            glGenTextures(1,&surf->texture);
            glBindTexture(GL_TEXTURE_2D,surf->texture);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
            primarySurfaceTexture = surf->texture;
            /* full-size storage from the composition buffer; cairo ARGB32 on
               little-endian is B,G,R,A bytes — uploaded verbatim as RGBA and
               swizzled (.bgra) in the host shader */
            glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,surf->width,surf->height,0,
                         GL_RGBA,GL_UNSIGNED_BYTE,surf->buffer);
        } else {
            glBindTexture(GL_TEXTURE_2D,surf->texture);
            /* GL_UNPACK_ROW_LENGTH counts pixels, not bytes (pitch is bytes) */
            glPixelStorei(GL_UNPACK_ROW_LENGTH,surf->pitch/4);
            glTexSubImage2D(GL_TEXTURE_2D,0,dirtyRect.x,dirtyRect.y,dirtyRect.w,dirtyRect.h,
                            GL_RGBA,GL_UNSIGNED_BYTE,
                            surf->buffer+(size_t)dirtyRect.y*surf->pitch+(size_t)dirtyRect.x*4);
            glPixelStorei(GL_UNPACK_ROW_LENGTH,0);
        }
        glBindTexture(GL_TEXTURE_2D,0);
        dirtyRect.x=dirtyRect.y=dirtyRect.w=dirtyRect.h=0;
        posted = 1;
    }
    pthread_mutex_unlock(&presentLock);
    return posted;
}


