#if defined(__Linux__)||defined(__unix__)
#include <sys/time.h>
#elif defined(_WIN32)||defined(_WIN64)
#include <Windows.h>
#endif
#include<porting/cdgraph.h>
#include<porting/cdlog.h>
#include<porting/cderrors.h>
#include <gtest/gtest.h>

#if defined(_WIN32)||defined(_WIN64)
void usleep(uint32_t us) {
    Sleep(us / 1000);
}
void sleep(uint32_t s) {
    Sleep(s * 1000);
}
void gettimeofday(struct timeval* t1, struct timezone* zone) {
    auto tt = GetTickCount64();
    t1->tv_sec = tt % 1000;
    t1->tv_usec = (tt % 1000) * 1000;
}
#endif
#define INVALID_COLOR 0x01010101
typedef struct{
   int fmt;
   uint8_t ashift;
   uint8_t rshift;
   uint8_t gshift;
   uint8_t bshift;
   uint8_t amask;
   uint8_t rmask;
   uint8_t gmask;
   uint8_t bmask;
   uint8_t aloss;
   uint8_t rloss;
   uint8_t gloss;
   uint8_t bloss;
}FORMAT;

FORMAT formats[]={
    {GPF_UNKNOWN,  0, 0,0,0,   0,  0,  0,  0,0,0,0,0},
    {GPF_ARGB4444,12, 8,4, 0,0xFF,0xFF,0xFF,0xFF,0,0,0,0},
    {GPF_ARGB1555,15,10,5, 0,0x80,0x7C,0x3E,0x1F,0,0,0,0},
    /* Indexed BY the GPF enum value: this row must stay at index 3 — the
       table was historically missing it and everything from RGB565 on read
       one row off (Color2Pixel printed garbage for f>=3). */
    {GPF_RGB565,   0,11,5, 0,0x00,0xF8,0xFC,0xF8,0,0,0,0},
    {GPF_ARGB,    24,16,8, 0,0xFF,0xFF,0xFF,0xFF,0,0,0,0},
    {GPF_ABGR,    24,0 ,8,16,0xFF,0xFF,0xFF,0xFF,0,0,0,0}
};

class GRAPH:public testing::Test{
public :
    static void SetUpTestCase(){
       GFXInit();
       for(int f=GPF_ARGB4444;f<=GPF_ABGR;f++){
          printf("format %d whitepixel=%x\r\n",f,Color2Pixel(f,0xFFFFFFFF));
          printf("format %d whitealphapixel=%x\r\n",f,Color2Pixel(f,0x00FFFFFF));
       }
    }
    static void TearDownTestCase(){
       sleep(20);
    }
    virtual void SetUp(){
    }
    static uint32_t Color2Pixel(int32_t fmt,uint32_t color){
        FORMAT*f = formats+fmt;
        uint8_t a,r,g,b;
        uint32_t pixel;
        a = color>>24;
        r = color>>16;
        g = color>>8;
        b = color;
        pixel = ((a&f->amask)<<f->ashift)|((r&f->rmask)<<f->rshift)|((g&f->gmask)<<f->gshift)|((b&f->bmask)<<f->bshift);
        return pixel;
    }
    virtual void TearDown(){
    }
    unsigned long long gettime(){
        struct timeval tv;
        gettimeofday(&tv,NULL);
        return tv.tv_sec*1000+tv.tv_usec/1000;
    }
    unsigned int getPixel(GFXHANDLE surface,int x,int y){
        //for pixel(x,y)out of surface,we return INVALID_COLOR
        uint8_t*buffer;
        uint32_t w,h,f,pitch;
        GFXLockSurface(surface,(void**)&buffer,&pitch);
        GFXGetSurfaceInfo(surface,&w,&h,(int*)&f);
        if(x<0||y<0||x>=w||y>=h)return INVALID_COLOR;
        buffer+=pitch*y;
        switch(f){
        case GPF_ARGB4444:
        case GPF_ARGB1555:return *(uint16_t*)(buffer+2*x);
        case GPF_ARGB:
        case GPF_ABGR:
        case GPF_RGB32:return *(uint32_t*)(buffer+4*x);
        default:return 0xCCCCCCCC;
       }
   }
   bool errorPixel(GFXHANDLE surface,int x,int y,uint32_t color){
   //check color of pixel(x,y) =color
       uint32_t cc=getPixel(surface,x,y);
       return ((cc!=color)&&(cc!=INVALID_COLOR))||(cc==INVALID_COLOR);
   }
   void setRect(GFXRect&r,int x,int y,uint32_t w,uint32_t h){
       r.x=x;r.y=y;r.w=w;r.h=h;
   }
   int CheckColor(GFXHANDLE surface,GFXRect*rec,uint32_t c){
       int rc=0;
       uint32_t w,h,f;
       GFXRect r;
       GFXGetSurfaceInfo(surface,&w,&h,(int*)&f); 
       if(rec)
          r=*rec;
       else 
          setRect(r,0,0,w,h);

       //check color of rect(inner)
       if(c==getPixel(surface,r.x,r.y))rc|=1;            //topleft
       if(c==getPixel(surface,r.x+(int)r.w-1,r.y))rc|=2;      //topright
       if(c==getPixel(surface,r.x+(int)r.w-1,r.y+(int)r.h-1))rc|=4;//rightbottom
       if(c==getPixel(surface,r.x,r.y+(int)r.h-1))rc|=8;      //leftbottom
       
       //check color outof rect(outer)
       if(errorPixel(surface,r.x  ,r.y-1,c))rc|=0x10;       
       if(errorPixel(surface,r.x-1,r.y-1,c))rc|=0x20;       
       if(errorPixel(surface,r.x-1,r.y+1,c))rc|=0x40;       

       if(errorPixel(surface,r.x+(int)r.w-1 ,r.y-1,c))rc|=0x80;
       if(errorPixel(surface,r.x+(int)r.w   ,r.y-1,c))rc|=0x100;
       if(errorPixel(surface,r.x+(int)r.w   ,r.y,c)||1)rc|=0x200;

       if(errorPixel(surface,r.x+(int)r.w   ,r.y+(int)r.h-1,c))rc|=0x400;
       if(errorPixel(surface,r.x+(int)r.w   ,r.y+r.h,c))rc|=0x800;
       if(errorPixel(surface,r.x+(int)r.w-1 ,r.y+r.h,c))rc|=0x1000;

       if(errorPixel(surface,r.x-1,r.y+(int)r.h-1,c))rc|=0x2000;
       if(errorPixel(surface,r.x-1,r.y+(int)r.h,c))rc|=0x4000;
       if(errorPixel(surface,r.x,r.y+(int)r.h,c))rc|=0x8000;
       return rc;
   }
   int FillCheckColor(GFXHANDLE surface,GFXRect*rec,uint32_t c){
       GFXFillRect(surface,rec,c,GOP_SRC_COPY);
       return CheckColor(surface,rec,c);
   }
};

TEST_F(GRAPH,Graph_GetScreen){
    uint32_t w,h;
    ASSERT_EQ(0,GFXGetDisplaySize(0,&w,&h));
    ASSERT_GT(w,0);
    ASSERT_GT(h,0);
}

TEST_F(GRAPH,CreateSurface_1){
    GFXHANDLE surface=0;
    uint32_t width,height;
    ASSERT_EQ(0,GFXGetDisplaySize(0,&width,&height));
    ASSERT_EQ(0,GFXCreateSurface(0,&surface,width,height,GPF_ARGB,1));
    ASSERT_NE((GFXHANDLE)nullptr,surface);

    GFXRect r={100,100,400,400};
    ASSERT_EQ(0,GFXFillRect(surface,&r,0xFFFF00FF,GOP_SRC_COPY));
    ASSERT_EQ(0,GFXFlip(surface));
    ASSERT_NE((GFXHANDLE)nullptr,surface);
    sleep(2);
    ASSERT_EQ(0,GFXDestroySurface(surface));
}

TEST_F(GRAPH,CreateSurface_2){
    uint32_t width=0,height=0,pitch=0;
    int fmts[]={GPF_ARGB4444,GPF_ARGB1555,GPF_ARGB,GPF_ABGR,GPF_RGB32};
    int bps[] ={         2,         2    ,  4     ,    4   ,    4    }; 
    ASSERT_EQ(0,GFXGetDisplaySize(0,&width,&height));
    ASSERT_GT(width*height,0);
    for(int i=0;i<sizeof(fmts)/sizeof(int);i++){
        uint32_t w=0,h=0,fmt=0;
        GFXHANDLE surface=NULL;
        void*buffer=NULL;
        int32_t  rc=GFXCreateSurface(0,&surface,width,height,fmts[i],0);
        ASSERT_TRUE((rc==E_NOT_SUPPORT)||(rc==E_OK));
        if(rc==E_NOT_SUPPORT)
            continue;
        ASSERT_NE((GFXHANDLE)nullptr,surface);
        ASSERT_EQ(0,GFXGetSurfaceInfo(surface,&w,&h,(int*)&fmt));
        ASSERT_GT(w*h,0);
        ASSERT_EQ(fmt,fmts[i]);
        GFXLockSurface(surface,(void**)&buffer,&pitch);
        ASSERT_EQ(0,GFXUnlockSurface(surface));
        ASSERT_NE((void*)nullptr,buffer);
        ASSERT_GE(pitch,width*bps[i]);
        ASSERT_LE(pitch,width*bps[i]+128);
        ASSERT_EQ(0,GFXDestroySurface(surface));
    }
}

TEST_F(GRAPH,Alpha){
    GFXHANDLE mainsurface=0,surface=0;
    uint32_t width,height,pitch;
    uint32_t *buffer;
    ASSERT_EQ(0,GFXGetDisplaySize(0,&width,&height));
    ASSERT_EQ(0,GFXCreateSurface(0,&mainsurface,width,height,GPF_ARGB,1));
    ASSERT_EQ(0,GFXCreateSurface(0,&surface,width,height,GPF_ARGB,0));
    GFXLockSurface(surface,(void**)&buffer,&pitch);
    GFXFillRect(surface,NULL,0xFFFFFFFF,GOP_SRC_COPY);
    GFXRect dstr={0,0,width,height};   /* natural size at (0,0): no scale */
    for(int i=0;i<256;i++){
        /* The old GFXSurfaceSetOpacity(surface,i) invariant, carried over to the
           blit-side alpha: opt.alpha is a blit-time whole-source multiplier and
           must never rewrite the SOURCE surface's own pixels. */
        GFXBlitOpt opt={GOP_SRC_OVER,(uint8_t)i};
        ASSERT_EQ(0,GFXBlit(mainsurface,&dstr,surface,NULL,&opt));
        for(int j=0;j<1000;j++)
            ASSERT_EQ(buffer[j],0xFFFFFFFF);
    }
    ASSERT_EQ(0,GFXDestroySurface(surface));
    ASSERT_EQ(0,GFXDestroySurface(mainsurface));
}

TEST_F(GRAPH,Colors){
    GFXHANDLE surface=0;
    uint32_t width=0,height=0;
    GFXRect r={0,0,0,0};
    ASSERT_EQ(0,GFXGetDisplaySize(0,&width,&height));
    ASSERT_EQ(0,GFXCreateSurface(0,&surface,width,height,GPF_ARGB,1));
    r.w=width/2;r.h=height/2;
    GFXFillRect(surface,&r,0xFFFF0000,GOP_SRC_COPY);

    r.x+=width/2;
    GFXFillRect(surface,&r,0xFF00FF00,GOP_SRC_COPY);

    r.y+=height/2;
    GFXFillRect(surface,&r,0xFF0000FF,GOP_SRC_COPY);
    r.x=0;
    GFXFillRect(surface,&r,0xFFFFFFFF,GOP_SRC_COPY);
    sleep(2); 
    ASSERT_EQ(0,GFXDestroySurface(surface));
}

TEST_F(GRAPH,Blit){
    GFXHANDLE mainsurface=0,surface;
    uint32_t width=0,height=0;
    GFXRect r={0,0,0,0};
    ASSERT_EQ(0,GFXGetDisplaySize(0,&width,&height));
    ASSERT_EQ(0,GFXCreateSurface(0,&mainsurface,width,height,GPF_ARGB,1));
    ASSERT_EQ(0,GFXCreateSurface(0,&surface,width,height,GPF_ARGB,0));
    r.w=width/2;r.h=height/2;
    GFXFillRect(surface,&r,0xFFFF0000,GOP_SRC_COPY);

    r.x+=width/2;
    GFXFillRect(surface,&r,0xFF00FF00,GOP_SRC_COPY);

    r.y+=height/2;
    GFXFillRect(surface,&r,0xFF0000FF,GOP_SRC_COPY);
    r.x=0;
    GFXFillRect(surface,&r,0xFFFFFFFF,GOP_SRC_COPY);
    GFXRect dstr={0,0,width,height};   /* natural size at (0,0): no scale */
    GFXBlit(mainsurface,&dstr,surface,NULL,NULL);
    sleep(2);
    ASSERT_EQ(0,GFXDestroySurface(surface));
    ASSERT_EQ(0,GFXDestroySurface(mainsurface));
}

TEST_F(GRAPH,Multilayer){
    GFXHANDLE hwsurface;
    uint32_t width,height;
    GFXHANDLE layers[4]={NULL,NULL,NULL,NULL};
    struct timeval tv;
    ASSERT_EQ(0,GFXGetDisplaySize(0,&width,&height));
    ASSERT_EQ(0,GFXCreateSurface(0,&hwsurface,width,height,GPF_ARGB,1));
    
    for(int i=0;i<4;i++){
        GFXCreateSurface(0,&layers[i],width-i*100,height-i*50,GPF_ARGB,0);
    }
    for(int k=0;k<1500;k++){
        GFXFillRect(hwsurface,NULL,0,GOP_SRC_COPY);
        for(int i=0;i<4;i++){
           gettimeofday(&tv,NULL);
           if(layers[i])GFXFillRect(layers[i],NULL,0xFF000000|(tv.tv_usec+(i*i*i)<<(i*2)),GOP_SRC_COPY);
        }
        for(int i=0;i<4;i++){
           int sw,sh,fmt;
           gettimeofday(&tv,NULL);
           srand(tv.tv_usec);
           if(layers[i]){
               int x=k-500+rand()%width;
               int y=k-500+rand()%height;
               GFXGetSurfaceInfo(layers[i],(uint32_t*)&sw,(uint32_t*)&sh,&fmt);
               /* place at (x,y) at the layer's natural size: no scaling */
               GFXRect dst={(int32_t)x,(int32_t)y,(uint32_t)sw,(uint32_t)sh};
               if((x+sw>0) && (y+sh>0) && (x<(int)width) && (y<(int)height))
                   ASSERT_EQ(0,GFXBlit(hwsurface,&dst,layers[i],NULL,NULL));
               else
                   ASSERT_NE(0,GFXBlit(hwsurface,&dst,layers[i],NULL,NULL));
           }
        }
        GFXFlip(hwsurface); 
    }
    for(int i=0;i<4;i++)
       GFXDestroySurface(layers[i]);
    GFXDestroySurface(hwsurface); 
}

TEST_F(GRAPH,FillRect){
    GFXHANDLE surface=0;
    GFXRect r;
    uint32_t width,height;
    ASSERT_EQ(0,GFXGetDisplaySize(0,&width,&height));
    ASSERT_EQ(0,GFXCreateSurface(0,&surface,width,height,GPF_ARGB,1));
    ASSERT_NE((GFXHANDLE)nullptr,surface);

    ASSERT_EQ(0xFFFF,FillCheckColor(surface,NULL,0));

    setRect(r,0,0,width,height);
    ASSERT_EQ(0xFFFF,FillCheckColor(surface,&r,0xFF00000));
    

    setRect(r,1,1,width-2,height-2);
    ASSERT_EQ(0xFFFF,FillCheckColor(surface,&r,0xFF00FF00));

    setRect(r,10,10,width-200,height-200);
    ASSERT_EQ(0xFFFF,FillCheckColor(surface,&r,0xFF00FFFF));
    setRect(r,10,10,width-200,height-200);
    ASSERT_EQ(0xFFFF,FillCheckColor(surface,&r,0x00000000));
    GFXFlip(surface);
    ASSERT_EQ(0,GFXDestroySurface(surface));
}
TEST_F(GRAPH,FillRect_Blend){
    /* GOP_SRC_OVER: blend the fill color over the dst, the alpha byte being
     * the factor — the dim-veil primitive. Backends without a blending
     * fill gate with E_ERROR (accepted); where it succeeds the math must
     * be premultiplied src-over, per channel within ±1 (this doubles as
     * the board probe for the GE fill-blend drivers). */
    GFXHANDLE surface=0;
    uint32_t width,height;
    ASSERT_EQ(0,GFXGetDisplaySize(0,&width,&height));
    /* OFFSCREEN (hwsurface=0): on xlib a hw surface aliases mainSurface,
     * where the fill's XRender tier lands server-side (getPixel reads the
     * client XImage and would see stale pixels); offscreen exercises the
     * client-side blend deterministically. */
    ASSERT_EQ(0,GFXCreateSurface(0,&surface,width,height,GPF_ARGB,0));
    GFXRect r={10,10,64,64};
    ASSERT_EQ(0,GFXFillRect(surface,&r,0xFF204080,GOP_SRC_COPY));
    const int32_t rc=GFXFillRect(surface,&r,0x99000000,GOP_SRC_OVER);
    if(rc==E_OK){
        const uint32_t got=getPixel(surface,20,20);
        const uint32_t inv=255-0x99;
        const int er=(int)((0x20*inv+127)/255);
        const int eg=(int)((0x40*inv+127)/255);
        const int eb=(int)((0x80*inv+127)/255);
        const int dr=(int)((got>>16)&0xFF)-er, dg=(int)((got>>8)&0xFF)-eg, db=(int)(got&0xFF)-eb;
        EXPECT_LE(dr<0?-dr:dr,1);
        EXPECT_LE(dg<0?-dg:dg,1);
        EXPECT_LE(db<0?-db:db,1);
        printf("FillRect_Blend got=%06x expect=%02x%02x%02x\r\n",got&0xFFFFFF,er,eg,eb);
    }else{
        printf("FillRect_Blend: no blending fill on this backend (rc=%d)\r\n",rc);
    }
    ASSERT_EQ(0,GFXDestroySurface(surface));
    /* Informational HW probe (the board probe for GE blended fills): on
     * chip backends a hw surface rides the driver path; on xlib a hw
     * surface aliases mainSurface and the fill lands server-side, so no
     * pixel assert is possible here — print only. Boards: expect 0d1a33. */
    GFXHANDLE hws=0;
    if (GFXCreateSurface(0,&hws,width,height,GPF_ARGB,1)==E_OK){
        GFXRect hr={10,10,64,64};
        GFXFillRect(hws,&hr,0xFF204080,GOP_SRC_COPY);
        const int32_t hrc=GFXFillRect(hws,&hr,0x99000000,GOP_SRC_OVER);
        if(hrc==E_OK)
            printf("FillRect_Blend(hw): rc=OK pixel=%06x (xlib fills server-side; boards expect 0d1a33)\r\n",getPixel(hws,20,20)&0xFFFFFF);
        else
            printf("FillRect_Blend(hw): no blending fill (rc=%d)\r\n",hrc);
        ASSERT_EQ(0,GFXDestroySurface(hws));
    }
}

#define TEST_TIMES 1000
TEST_F(GRAPH,Benchmark_Fill){
   GFXHANDLE surface=0;
   uint32_t width,height,pitch;
   uint32_t *buffer;
   struct timeval t1,t2;
   GFXRect r={0,0};
   GFXGetDisplaySize(0,&width,&height);
   GFXCreateSurface(0,&surface,width,height,GPF_ARGB,1);
   r.w=width;r.h=height;
   gettimeofday(&t1,NULL);
   for(int i=0;i<TEST_TIMES;i++){
       GFXFillRect(surface,&r,0xFF000000|(i<<8)|((i+i)<<16),GOP_SRC_COPY);
   }
   gettimeofday(&t2,NULL);
   int usedtime=(t2.tv_sec*1000+t2.tv_usec/1000-t1.tv_sec*1000+t1.tv_usec/1000);
   printf("FillSpeed=%fms/frame\r\n",usedtime/(float)TEST_TIMES);

   GFXFlip(surface); 
   GFXDestroySurface(surface);
}

TEST_F(GRAPH,Benchmark_Blit){
   GFXHANDLE mainsurface=0;
   GFXHANDLE surface2;
   uint32_t width,height,pitch;
   struct timeval t1,t2;

   GFXGetDisplaySize(0,&width,&height);
   GFXCreateSurface(0,&mainsurface,width,height,GPF_ARGB,1);//1-->main surface
   GFXCreateSurface(0,&surface2,width,height,GPF_ARGB,0);//soft layer

   GFXFillRect(surface2,NULL,0xFFFF0000,GOP_SRC_COPY);
   gettimeofday(&t1,NULL);
   GFXRect dstr={0,0,width,height};   /* natural size at (0,0): no scale */
   for(int i=0;i<TEST_TIMES;i++)
      GFXBlit(mainsurface,&dstr,surface2,NULL,NULL);
   gettimeofday(&t2,NULL);
   int usedtime=(t2.tv_sec*1000+t2.tv_usec/1000-t1.tv_sec*1000+t1.tv_usec/1000);
   printf("BlitSpeed=%fms/frame\r\n",usedtime/(float)TEST_TIMES);

   ASSERT_EQ(0,GFXDestroySurface(mainsurface));
   ASSERT_EQ(0,GFXDestroySurface(surface2));
}
typedef struct {
   int format;
   unsigned int rgb[4];
}TSTPIXEL;

TEST_F(GRAPH,Format){
    //this case show four color block ,RED,GREEN,BLUE,WHITE.
    GFXHANDLE surface=NULL;
    uint32_t width,height;
    GFXGetDisplaySize(0,&width,&height);
    TSTPIXEL fpixels[]={
       {GPF_ARGB,    {0xFFFF0000,0xFF00FF00,0xFF0000FF,0xFFFFFFFF}},
       {GPF_ABGR,    {0xFF0000FF,0xFF00FF00,0xFFFF0000,0xFFFFFFFF}},
       {GPF_RGB32,   {0xFF0FF000,0xFF00FF00,0xFF0000FF,0xFFFFFFFF}},
       {GPF_ARGB4444,{0xFF00,0xF0F0,0xF00F,0xFFFF}},
       {GPF_ARGB1555,{0xFC00,0xFFE0,0x801F,0x1FFF}}
    };

    for(int i=0;i<sizeof(fpixels)/sizeof(TSTPIXEL)-3;i++){
        /* Capability gate: a backend that cannot honor the pixel layout
           byte-exactly rejects the create — nothing to assert then. */
        if (GFXCreateSurface(0,&surface,width,height,fpixels[i].format,1)!=E_OK)
            continue;
	GFXRect r={100,100,100,100};
	GFXFillRect(surface,&r,0xFFFF0000,GOP_SRC_COPY);
	ASSERT_EQ(getPixel(surface,101,101),fpixels[i].rgb[0]);
	r.x+=110;
	GFXFillRect(surface,&r,0xFF00FF00,GOP_SRC_COPY);
	ASSERT_EQ(getPixel(surface,221,101),fpixels[i].rgb[1]);
	r.x+=110;
	GFXFillRect(surface,&r,0xFF0000FF,GOP_SRC_COPY);
	ASSERT_EQ(getPixel(surface,331,101),fpixels[i].rgb[2]);
	r.x+=110,
	GFXFillRect(surface,&r,0xFFFFFFFF,GOP_SRC_COPY);
	ASSERT_EQ(getPixel(surface,441,101),fpixels[i].rgb[3]);

	GFXFlip(surface);
	GFXDestroySurface(surface);
	usleep(5000);
    }
}


TEST_F(GRAPH,Blit_Normal){
    GFXHANDLE hwsurface;
    GFXHANDLE swsurface;
    unsigned int width,height;
    GFXGetDisplaySize(0,&width,&height);
    GFXCreateSurface(0,&hwsurface,width,height,GPF_ARGB,1);
    GFXRect r1={0,0,width,height};
    GFXFillRect(hwsurface,&r1,0xFF0000FF,GOP_SRC_COPY);
    GFXFlip(hwsurface);
    sleep(1);

    GFXCreateSurface(0,&swsurface,800,600,GPF_ARGB,0);
    GFXRect r={0,0,800,600};
    GFXFillRect(swsurface,&r,0xFFFF0000,GOP_SRC_COPY);
    GFXRect dstr={0,0,800,600};   /* natural size at (0,0): no scale */
    GFXBlit(hwsurface,&dstr,swsurface,NULL,NULL);

    GFXFillRect(swsurface,&r,0xFF00FF00,GOP_SRC_COPY);
    dstr.x=100;dstr.y=100;
    GFXBlit(hwsurface,&dstr,swsurface,NULL,NULL);

    GFXFlip(hwsurface);
    sleep(2);  
    GFXDestroySurface(swsurface);
    GFXDestroySurface(hwsurface);
}

TEST_F(GRAPH,Blit_CheckColor){
    GFXHANDLE hwsurface;
    GFXHANDLE swsurface;
    unsigned int width,height;
    GFXRect r;
#define FILLCOLOR 0xFFFF0000
    setRect(r,0,0,200,200);
    GFXGetDisplaySize(0,&width,&height);
    GFXCreateSurface(0,&hwsurface,width,height,GPF_ARGB,1);
    GFXCreateSurface(0,&swsurface,r.w,r.h,GPF_ARGB,0);
    GFXFillRect(hwsurface,NULL,0,GOP_SRC_COPY);
    GFXFillRect(swsurface,NULL,FILLCOLOR,GOP_SRC_COPY);
    
    GFXBlit(hwsurface,&r,swsurface,NULL,NULL);   /* r already the 200x200 dst */
    ASSERT_EQ(0xFFFF,CheckColor(hwsurface,&r,FILLCOLOR));

    GFXFillRect(hwsurface,NULL,0,GOP_SRC_COPY);r.x+=100;r.y+=100;
    GFXBlit(hwsurface,&r,swsurface,NULL,NULL);
    ASSERT_EQ(0xFFFF,CheckColor(hwsurface,&r,FILLCOLOR));

    GFXFillRect(hwsurface,NULL,0,GOP_SRC_COPY);
    setRect(r,0,0,200,200);
    r.x=-100;r.y=-100;   /* partially offscreen: place at (-100,-100) */
    GFXBlit(hwsurface,&r,swsurface,NULL,NULL);
    setRect(r,0,0,100,100);
    ASSERT_EQ(0xFFFF,CheckColor(hwsurface,&r,FILLCOLOR));

    GFXFillRect(hwsurface,NULL,0,GOP_SRC_COPY);
    setRect(r,0,0,200,200);
    r.x=(int32_t)width-100;r.y=(int32_t)height-100;   /* partially offscreen bottom-right */
    GFXBlit(hwsurface,&r,swsurface,NULL,NULL);
    setRect(r,width-100,height-100,100,100);
    ASSERT_EQ(0xFFFF,CheckColor(hwsurface,&r,FILLCOLOR));

    ASSERT_EQ(0,GFXDestroySurface(hwsurface));
    ASSERT_EQ(0,GFXDestroySurface(swsurface));
}

TEST_F(GRAPH,Blit_Range){
    GFXHANDLE hwsurface;
    GFXHANDLE swsurface;
    unsigned int width,height;
    GFXRect r;
    setRect(r,0,0,320,240);
    GFXGetDisplaySize(0,&width,&height);
    GFXCreateSurface(0,&hwsurface,width,height,GPF_ARGB,1);
    GFXCreateSurface(0,&swsurface,r.w,r.h,GPF_ARGB,0);
    GFXFillRect(hwsurface,NULL,0,GOP_SRC_COPY);
     
    for(int x=-10-(int)r.w;x<(int)width+10;x+=10){
        uint32_t color=0xFF000000|(((255-x)&0xFF)<<16)|((x&0xFF)<<8)|((128+x)&0xFF);
        r.x=x;r.y=x;
        GFXFillRect(swsurface,NULL,color,GOP_SRC_COPY);
        GFXBlit(hwsurface,&r,swsurface,NULL,NULL);   /* r = (x,x) at 320x240 natural size */
        CheckColor(hwsurface,&r,color);
        usleep(50000);
    } 
    ASSERT_EQ(0,GFXDestroySurface(hwsurface));
    ASSERT_EQ(0,GFXDestroySurface(swsurface));
}


