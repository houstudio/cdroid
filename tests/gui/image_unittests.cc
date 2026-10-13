#include <gtest/gtest.h>
#include <core/context.h>
#include <cdgraph.h>
#include <core/canvas.h>
#include <cdinput.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <dirent.h>
#include <codecs/imagedecoder.h>
#ifdef ENABLE_CAIROSVG
#include <curl/curl.h>
#endif
#if defined(__linux__)||defined(__unix__)
#include <sys/time.h>
#include <unistd.h>
#elif defined(_WIN32)||defined(_WIN64)
#include <WinSock2.h>
extern void sleep(uint32_t);
extern void usleep(uint32_t);
extern void gettimeofday(struct timeval* t1, struct timezone* zone);
#undef RECT
#undef SIZE
#undef POINT
#undef RGB
#undef IN
#endif
// Image tests sleep to display frames for visual inspection. Default 0 (no wait) so non-visual
// runs aren't slowed; set CDROID_IMG_SLEEP=1 (or N to scale) to restore the display delay.
#include <cstdlib>
static inline int cdroidImgSleepMult() {
    const char* e = std::getenv("CDROID_IMG_SLEEP");
    return e ? std::atoi(e) : 0;
}
#define SLEEP(x) usleep((unsigned)(x) * cdroidImgSleepMult() * 1000)

using namespace Cairo;
using namespace cdroid;
class IMAGE:public testing::Test{
protected:
   unsigned long long ts;
   std::vector<std::string>images;
public :
   static Canvas*ctx;
   static void SetUpTestCase(){
       GFXInit();
       InputInit();
       ctx=new Canvas(800,600);
   }
   static void TearDownCase(){
   }
   virtual void SetUp(){
       images.clear();
   }
   virtual void TearDown(){
       postCompose();
       SLEEP(10000);
   }
   void tmstart(){
      ts=gettime();
   }
   void postCompose(){
       cdroid::Rect rect={0,0,800,600};
       Canvas*primary=GraphDevice::getInstance().getPrimaryContext();
       primary->set_source(ctx->get_target(),0,0);
       primary->rectangle(0,0,800,600);
       primary->fill();
       GFXFlip(GraphDevice::getInstance().getPrimarySurface());
   }
   void tmend(const char*txt){
      printf("%s:used time %lldms\r\n",txt,gettime()-ts);
   }
   unsigned long long gettime(){
       struct timeval tv;
       gettimeofday(&tv,NULL);
       return tv.tv_sec*1000+tv.tv_usec/1000;
   }
   void loadImages(const std::string&path,const std::string&filter){
       struct stat st;
       if(stat(path.c_str(),&st)==-1)
           return ;
       if(S_ISREG(st.st_mode)){
           size_t pt=path.rfind('.');
           if(pt!= std::string::npos){
              std::string ext=path.substr(pt+1);
              // Match by EXTENSION, not substring: the old path.find(filter) pulled in
              // any file whose path merely contained the filter (e.g. the build tree's
              // codecs/bmpdecoder.cc.o), and loadImage on it returns an empty
              // surface that the draw loop below cannot handle.
              if(filter.empty()||ext==filter)images.push_back(path);
           }
           return ;
       }
       DIR *dir=opendir(path.c_str());
       struct dirent *entry;
       while(dir&&(entry=readdir(dir))){
           std::string s=path;
           if(entry->d_name[0]=='.')
              continue;
           s.append("/");
           s.append(entry->d_name);
           loadImages(s,filter);
       }
       if(dir)closedir(dir);
   }
};
Canvas*IMAGE::ctx=nullptr;

TEST_F(IMAGE,Bitmap){
    loadImages("./","bmp");
    for(int i=0;i<images.size();i++){
       auto img = ImageDecoder::loadImage(nullptr,images[i]);
       if(!img) continue; // decode failure: draw_image cannot take an empty surface
       cdroid::Rect rect={0,0,800,600};
       for(int i=0;i<10;i++){
          ctx->set_color(0xFF000000|(i*20<<16));
          ctx->rectangle(rect);
          ctx->fill();
          ctx->draw_image(img,rect,nullptr);//,&rect,NULL,ST_FITXY);//ST_CENTER_INSIDE);
          postCompose();
          SLEEP(500);
       }
    }
    SLEEP(2000);
}
TEST_F(IMAGE,Image_PNG){
    loadImages("./","png");
    printf("%lu image loaded\r\n",images.size());
    for(int i=0;i<images.size();i++){
        tmstart();
        auto img = ImageDecoder::loadImage(nullptr,images[i]);
        tmend("decodepng");
        cdroid::Rect rect={0,0,800,600};
        ctx->rectangle(rect);
        ctx->fill();
        tmstart();
        if(img){
	   ctx->draw_image(img,rect,nullptr);
	}
	printf("image %s =%p size=%dx%d\r\n",images[i].c_str(),img.get(),(img?img->get_width():0),(img?img->get_height():0));
        tmend("drawimage");
        postCompose();
    }
    //ctx->dump2png("test2.png");
    SLEEP(2500);
}

TEST_F(IMAGE,Image_JPG){
    loadImages("./","jpg");
    printf("%lu img loaded\r\n",images.size());
    for(int i=0;i<images.size();i++){
        tmstart();
        auto img = ImageDecoder::loadImage(nullptr,images[i]);
        tmend("decodejpg");
        cdroid::Rect rect={0,0,800,600};
        ctx->rectangle(rect);ctx->fill();
        tmstart();
	printf("image %s =%p\r\n",images[i].c_str(),img.get());
        if(img)ctx->draw_image(img,rect,nullptr);
        tmend("drawimage");
        postCompose();
        SLEEP(1000);
    }
    SLEEP(2500);
}

