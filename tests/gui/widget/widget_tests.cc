#include <gtest/gtest.h>
#include <core/app.h>
#include <core/keyboard.h>
#include <view/view.h>
#include <widget/cdwindow.h>
#include <widget/textview.h>
#include <widget/button.h>
#include <widget/imageview.h>
#include <widget/progressbar.h>
#include <widget/seekbar.h>
#include <widget/linearlayout.h>
#include <widget/keyboardview.h>
#include <widget/toast.h>
#include <drawable/drawable.h>
#include <drawable/bitmapdrawable.h>
#include <porting/cdlog.h>
#include "R.h"
#include <guienvironment.h>
using namespace cdroid;

#define ID_OK 10
#define ID_CANCEL 15
#define ID_LISTVIEW 20
#define ID_TIPINFO 30

class WIDGET:public testing::Test{
public:
    int argc;
    const char**argv;
    virtual void SetUp(){
        argc = GUIEnvironment::getInstance()->getArgc();
        argv = GUIEnvironment::getInstance()->getArgv();
    }
    virtual void TearDown(){
    }
};
static void onClick(View&v){
    std::string txt="You clicked:";
    txt+=((TextView&)v).getText();
    txt+="   id:"+std::to_string(v.getId());
    Toast::makeText(v.getContext(),txt,2000);
}

TEST_F(WIDGET,View){
    View v(&App::getInstance());
    v.setTextAlignment((int)View::TEXT_ALIGNMENT_CENTER);//no (int) will caused link error
    ASSERT_EQ(v.getTextAlignment(),(int)View::TEXT_ALIGNMENT_CENTER);

    v.setTextAlignment((int)View::TEXT_ALIGNMENT_VIEW_START);
    ASSERT_EQ(v.getTextAlignment(),(int)View::TEXT_ALIGNMENT_VIEW_START);

    v.setTextAlignment((int)View::TEXT_ALIGNMENT_VIEW_END);
    ASSERT_EQ(v.getTextAlignment(),(int)View::TEXT_ALIGNMENT_VIEW_END);
}
TEST_F(WIDGET,TextView){
    ViewGroup*w=GUIEnvironment::content();
    const char*strings[]={"LEFT","CENTER","RIGHT","LEFT|TOP","CENTER|TOP","RIGHT|TOP"};
    TextView*t1=new TextView(&App::getInstance());
    TextView*t2=new TextView(&App::getInstance());
    w->addView(t1);
    w->addView(t2);
    pumpFor(500);
}

TEST_F(WIDGET,Button){
   ViewGroup*w=GUIEnvironment::content();
   LinearLayout*layout=new LinearLayout(&App::getInstance());
   Button*btn1=new Button(&App::getInstance()); btn1->setText("OK");
   Button*btn2=new Button(&App::getInstance()); btn2->setText("Cancel");
   btn1->setId(ID_OK);
   btn1->setOnClickListener(onClick); //it's same as following lambda segment
   btn1->setOnClickListener([](View&v){
       std::string txt="You clicked:";
       txt+=((TextView&)v).getText();
       txt+="   id:"+std::to_string(v.getId());
       Toast::makeText(v.getContext(),txt,2000);
   });
   //btn2->setOnClickListener(click);//it click listener is not set ,view's parent will recv WM_CLICK message
   /* Explicit half-width each. (The weight idiom needs (0, WRAP, 1.0f) — a
      bare int 1 resolves to the (w,h,gravity) overload and the button
      measures to zero; see the 1.0f precedent at layout_tests.cc:51.) */
   int bw=w->getWidth()/2; if(bw<=0) bw=400;
   layout->addView(btn1,new LinearLayout::LayoutParams(bw,LayoutParams::WRAP_CONTENT));
   layout->addView(btn2,new LinearLayout::LayoutParams(bw,LayoutParams::WRAP_CONTENT));
   w->addView(layout,new FrameLayout::LayoutParams(LayoutParams::MATCH_PARENT,LayoutParams::WRAP_CONTENT));
   btn2->setId(ID_CANCEL);
   pumpFor(500);
}

TEST_F(WIDGET,ImageView){
   ViewGroup*w=GUIEnvironment::content();
   ImageView*iv=new ImageView(&App::getInstance());
   /* The pak-id route every green ninepatch sibling uses
      (cts_ninepatchdrawable_test.cc). The old loose-path BitmapDrawable ctor
      never acquired a bitmap: openAsset's package gate short-circuits on the
      resname out-param before the filesystem fallback (contextimpl.cc:263 —
      the manifest package "cdroid.gui_test" misses the exe-basename map key),
      so the drawable rendered zero pixels — silently, this case asserts
      nothing about pixels. */
   Drawable*d=App::getInstance().getDrawable(gui_test::R::drawable::ninepatch_1);
   ASSERT_NE(nullptr,d);
   iv->setImageDrawable(d);
   w->addView(iv);   // FrameLayout defaults: fills the pane
   pumpFor(500);
}

TEST_F(WIDGET,ProgressBar){
    int pos=0,ticks=0;
    ViewGroup*w=GUIEnvironment::content();
    ProgressBar*pb;
    LinearLayout*ll=new LinearLayout(&App::getInstance());
    pb=new ProgressBar(&App::getInstance());
    ll->addView(pb,new LinearLayout::LayoutParams(LinearLayout::LayoutParams::MATCH_PARENT,20));pb->setId(100);
    pb->setProgress(30);

    pb = new ProgressBar(&App::getInstance());
    ll->addView(pb,new LinearLayout::LayoutParams(30,200));
    pb->setId(101);

    pb=new ProgressBar(&App::getInstance());
    ll->addView(pb,new LinearLayout::LayoutParams(LinearLayout::LayoutParams::MATCH_PARENT,20));
    pb->setIndeterminate(true);

    pb=new ProgressBar(&App::getInstance());
    w->addView(pb,new ViewGroup::LayoutParams(200,200));pb->setId(102);
    pb=new ProgressBar(&App::getInstance());
    ll->addView(pb,new LinearLayout::LayoutParams(200,200));
    pb->setIndeterminate(true);
    w->addView(ll,new FrameLayout::LayoutParams(FrameLayout::LayoutParams::MATCH_PARENT,LayoutParams::WRAP_CONTENT));

    /* Bounded self-repost: stops after `ticks` reach the cap so the Runnable
       never outlives this case (its &pos/&ticks captures would dangle). */
    Runnable run;
    run=[&](){
       ((ProgressBar*)w->findViewById(100))->setProgress(pos);
       ((ProgressBar*)w->findViewById(101))->setProgress(pos);
       ((ProgressBar*)w->findViewById(102))->setProgress(pos);
       pos=(pos+1)%100;
       if(++ticks<100) w->postDelayed(run,50);
    };
    w->postDelayed(run,500);
    pumpUntil([&]{ return ticks>=100; }, 6000);
}

TEST_F(WIDGET,SeekBar){
    ViewGroup*w=GUIEnvironment::content();
    SeekBar*sb=new SeekBar(&App::getInstance());
    /* Light track background + mid-position thumb: the native track is too
       dark to read against the pane (the pixel scan sees only the thumb). */
    sb->setBackground(new ColorDrawable(0xFF2E4257));
    sb->setProgress(40);
    w->addView(sb,new ViewGroup::LayoutParams(ViewGroup::LayoutParams::MATCH_PARENT,40));
    pumpFor(500);
}

static const char*texts[]={
  "ios_base::beg","beginning of the stream",
  "ios_base::cur","current position in the stream",
  "ios_base::end","end of the stream"
};


TEST_F(WIDGET,Keyboard){
    App&app=App::getInstance();
    ViewGroup*w=GUIEnvironment::content();
    KeyboardView*kbv=new KeyboardView(&App::getInstance());
    kbv->setBackgroundColor(0xFFEEEEEE);
    const int qwertyRes = app.getResources().getIdentifier("qwerty", "xml", "android");
    /* KeyboardView never measures wider than the Keyboard's display width,
       so build the keyboard at the pane's real width. */
    int kw=w->getWidth(); if(kw<=0) kw=800;
    Keyboard*kbd=new Keyboard(&app,qwertyRes,kw,200);
    kbv->setKeyboard(kbd);
    w->addView(kbv,new FrameLayout::LayoutParams(ViewGroup::LayoutParams::MATCH_PARENT,LayoutParams::WRAP_CONTENT));
    pumpFor(500);
}
