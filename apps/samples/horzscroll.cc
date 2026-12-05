#include <core/app.h>
#include <widget/cdwindow.h>
#include <widget/horizontalscrollview.h>
#include <widget/linearlayout.h>
#include <widget/imageview.h>
#include <drawable/colordrawable.h>
#include <porting/cdlog.h>
#include <dirent.h>
#include <fstream>
using namespace Cairo;
using namespace cdroid;
int main(int argc,const char*argv[]){
    App app(argc,argv);
    Window*w=new Window(0,0,-1,-1);
    HorizontalScrollView* hs=new HorizontalScrollView(&app);

    LinearLayout*layout=new LinearLayout(&app);
    layout->setOrientation(LinearLayout::HORIZONTAL);

    std::string path="/home/houzh/images";
    if(argc>1)path=argv[1];
    DIR*dir=opendir(path.c_str());
    struct dirent*ent;
    int count=0;
    hs->setBackgroundColor(0xFFFF0000);
    layout->setBackgroundColor(0xFF00FF00);
    printf("%s open=%p\n",path.c_str(),dir);
    while(dir&&(ent=readdir(dir))){
        std::string fullpath=path+"/"+ent->d_name;
	//LOGI("img:%s ",fullpath.c_str());
        if(ent->d_type==DT_DIR)continue;
        if(strstr(fullpath.c_str(),".png")==nullptr&&strstr(fullpath.c_str(),".jpg")==nullptr)continue;

        cdroid::RefPtr<Cairo::ImageSurface>img=app.loadImage(fullpath,-1,-1);
        LOGI("img:%s =%p",fullpath.c_str(),img.get());
        if(img==nullptr)continue;
        ImageView*iv=new ImageView(&app);
        iv->setImageBitmap(img);
        iv->setId(++count);
        layout->addView(iv,new LinearLayout::LayoutParams(LayoutParams::WRAP_CONTENT,LayoutParams::MATCH_PARENT));
    }
    hs->setOverScrollMode(View::OVER_SCROLL_ALWAYS);
    hs->setHorizontalScrollBarEnabled(true);
    hs->setVerticalScrollBarEnabled(true);
    hs->setHorizontalFadingEdgeEnabled(true);
    hs->setFadingEdgeLength(200);
    hs->addView(layout,new LinearLayout::LayoutParams(LayoutParams::WRAP_CONTENT,LayoutParams::MATCH_PARENT));
    //w->addView(layout);
    w->addView(hs);
    layout->requestLayout();
    if(dir)closedir(dir);
    w->requestLayout();
    app.exec();
}
