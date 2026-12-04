#include <gtest/gtest.h>
#include <core/app.h>
#include <view/view.h>
#include <view/gravity.h>
#include <core/canvas.h>
#include <widget/edgeeffect.h>
#include <guienvironment.h>
using namespace cdroid;

class EDGEEFFECT:public testing::Test{

   public :
   virtual void SetUp(){
   }
   virtual void TearDown(){
   }
};

/* EdgeView is the smallest OVERSCROLL CONTAINER, not a bare canvas host.
   The 31+ contract (AOSP EdgeEffect.java:606-668): in TYPE_STRETCH the
   effect's draw() paints nothing — pixels come from RenderNode.stretch on a
   hardware RecordingCanvas, and AOSP force-finishes on any software canvas.
   CDROID's stand-in (scrollview.cc:1469, abslistview.cc:2180) is a
   container-side content translation by dampStretchVector(distance)*size
   with draw()'s return driving postInvalidateOnAnimation. This view mirrors
   that recipe so the visual suite actually shows the stretch: colored
   content dragged past the edge, then springing home after onRelease. */
class EdgeView:public View{
public:
   ~EdgeView(){ delete mEF; }   // hygiene: ctor-owned EdgeEffect
   EdgeEffect *mEF;
   const bool mBottom;
   explicit EdgeView(bool bottom):View(&App::getInstance()),mBottom(bottom){
       mEF=new EdgeEffect(&App::getInstance());
   }
   void onSizeChanged(int w,int h,int ow,int oh){
       View::onSizeChanged(w,h,ow,oh);
       mEF->setSize(w,h);
   }
   /* Container recipe (ScrollView::getOverscrollStretchOffset): both edges
      are driven with POSITIVE pulls — the sign flip happens here. */
   float overscrollStretchOffset(){
       if(mEF->getCurrentEdgeEffectBehavior()!=EdgeEffect::TYPE_STRETCH) return 0;
       if(!mEF->isFinished() && mEF->getDistance()>0){
           const float dy=mEF->dampStretchVector(mEF->getDistance())*getHeight();
           return mBottom?-dy:dy;
       }
       return 0;
   }
   void onDraw(Canvas&canvas){
       View::onDraw(canvas);
       const float stretch=overscrollStretchOffset();
       canvas.save();
       canvas.translate(0.f,stretch);
       /* Visible content so the drag reads on screen. */
       canvas.set_source_rgb(0.13,0.17,0.20);
       canvas.rectangle(0,0,getWidth(),getHeight());
       canvas.fill();
       canvas.set_source_rgb(0.36,0.52,0.65);
       canvas.rectangle(0,getHeight()*0.45f,getWidth(),getHeight()*0.10f);
       canvas.fill();
       canvas.restore();
       if(mEF->draw(canvas)) postInvalidateOnAnimation();
   }
};

TEST_F(EDGEEFFECT,top){
    EdgeView*w=new EdgeView(false);
    GUIEnvironment::content()->addView(w);
    pumpFor(50);   // attach + layout: onSizeChanged sizes the effect
    w->mEF->onPull(1.f);      // saturate: the drag latches (STATE_PULL)
    EXPECT_FALSE(w->mEF->isFinished());
    EXPECT_FLOAT_EQ(1.f,w->mEF->getDistance());
    w->invalidate();          // a real container's touch path redraws per move
    pumpFor(150);             // hold the dragged content on screen
    w->mEF->onRelease();      // RECEDE: the spring animates the offset home
    w->invalidate();
    pumpUntil([w]{ return w->mEF->isFinished(); },2000);
    EXPECT_TRUE(w->mEF->isFinished());
    EXPECT_NEAR(0.f,w->mEF->getDistance(),1e-3f);
    GUIEnvironment::content()->removeView(w);
    delete w;  // hygiene
}

TEST_F(EDGEEFFECT,bottom){
    EdgeView*w=new EdgeView(true);
    GUIEnvironment::content()->addView(w);
    pumpFor(50);
    w->mEF->onPull(1.f);      // positive pull: the container flips the sign
    EXPECT_FALSE(w->mEF->isFinished());
    EXPECT_FLOAT_EQ(1.f,w->mEF->getDistance());
    w->invalidate();
    pumpFor(150);
    w->mEF->onRelease();
    w->invalidate();
    pumpUntil([w]{ return w->mEF->isFinished(); },2000);
    EXPECT_TRUE(w->mEF->isFinished());
    EXPECT_NEAR(0.f,w->mEF->getDistance(),1e-3f);
    GUIEnvironment::content()->removeView(w);
    delete w;  // hygiene
}
