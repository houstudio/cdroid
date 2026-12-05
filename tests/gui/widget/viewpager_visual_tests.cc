#include <gtest/gtest.h>
#include <cdroid.h>
#include <view/motionevent.h>
#include <view/gravity.h>
#include <core/systemclock.h>
#include <widget/adapter.h>
#include <widget/viewpager.h>
#include <widget/textview.h>
#include <widget/framelayout.h>
#include <guienvironment.h>
#include <stdio.h>
using namespace cdroid;

/* ViewPager has no CTS home of its own (androidx widget); this suite is the
 * 31+ TYPE_STRETCH overscroll seam's on-screen regression: the AOSP visual is
 * RenderNode.stretch distorting the whole pager display list; CDROID's
 * documented stand-in is the container-side content translate (the same
 * recipe as ScrollView/HorizontallScrollView/AbsListView/RecyclerView — the
 * pager had been the one consumer left on glow-era wiring, painting nothing
 * under the permanent STRETCH default). Pages are colored so the drag and
 * the spring-back read on screen. */
class VIEWPAGER:public testing::Test{
public:
    virtual void SetUp(){
    }
    virtual void TearDown(){
    }
};

/* Three full-width colored pages; pages outlive the pager (the adapter owns
 * them, the pager borrows — setAdapter(nullptr) severs before delete). */
class ThreePageAdapter:public PagerAdapter{
    TextView*mPages[3];
public:
    ThreePageAdapter(){
        static const int colors[3]={(int)0xFF3E5C76u,(int)0xFF5C8374u,(int)0xFF83705Cu};
        for(int i=0;i<3;i++){
            mPages[i]=new TextView(&App::getInstance());
            char text[16];
            snprintf(text,sizeof(text),"Page %d",i);
            mPages[i]->setText(text);
            mPages[i]->setTextSize(28);
            mPages[i]->setGravity(Gravity::CENTER);
            mPages[i]->setBackgroundColor(colors[i]);
        }
    }
    ~ThreePageAdapter(){
        for(int i=0;i<3;i++) delete mPages[i];
    }
    int getCount()override{ return 3; }
    bool isViewFromObject(View*view,void*object)override{ return view==object; }
    void*instantiateItem(ViewGroup*container,int position)override{
        container->addView(mPages[position]);
        return mPages[position];
    }
    void destroyItem(ViewGroup*container,int position,void*object)override{
        container->removeView(mPages[position]);
    }
};

/* Exposes the protected stretch offset for physics assertions. */
class ProbePager:public ViewPager{
public:
    using ViewPager::ViewPager;
    float stretchOffset(){ return getOverscrollStretchOffset(); }
};

static void dispatchTouch(ViewPager*pager,int action,float x,float y,
        nsecs_t downTime,nsecs_t eventTime){
    MotionEvent*event=MotionEvent::obtain(downTime,eventTime,action,x,y,0);
    pager->dispatchTouchEvent(*event);
    event->recycle();
}

TEST_F(VIEWPAGER,left){
    ProbePager*pager=new ProbePager(&App::getInstance());
    ThreePageAdapter adapter;
    pager->setAdapter(&adapter);
    GUIEnvironment::content()->addView(pager,
            new FrameLayout::LayoutParams(ViewGroup::LayoutParams::MATCH_PARENT,300));
    pumpFor(150);
    ASSERT_EQ(0,pager->getCurrentItem());

    /* Touch-drag past the LEFT edge: DOWN mid-page, MOVEs rightward — the
     * same drag the touch path routes through performDrag's edge pulls. */
    const nsecs_t now=SystemClock::uptimeMillis();
    const float cx=pager->getWidth()/2.f, cy=pager->getHeight()/2.f;
    dispatchTouch(pager,MotionEvent::ACTION_DOWN,cx,cy,now,now);
    float x=cx;
    for(int i=0;i<10;i++){
        x+=40.f;
        dispatchTouch(pager,MotionEvent::ACTION_MOVE,x,cy,now,now+(i+1)*16);
    }
    pumpFor(150);   // hold: the translated pages are the stretch visual
    EXPECT_GT(pager->stretchOffset(),0.f);       // left edge: +damp*width
    EXPECT_FLOAT_EQ(0,pager->getScrollX());     // overscroll never moves scroll

    dispatchTouch(pager,MotionEvent::ACTION_UP,x,cy,now,now+200);
    pumpUntil([pager]{ return pager->stretchOffset()==0.f; },2000);
    EXPECT_FLOAT_EQ(0.f,pager->stretchOffset());   // spring settled home
    EXPECT_EQ(0,pager->getCurrentItem());          // stayed on page 0

    pager->setAdapter(nullptr);
    GUIEnvironment::content()->removeView(pager);
    delete pager;  // hygiene
}

TEST_F(VIEWPAGER,right){
    ProbePager*pager=new ProbePager(&App::getInstance());
    ThreePageAdapter adapter;
    pager->setAdapter(&adapter);
    GUIEnvironment::content()->addView(pager,
            new FrameLayout::LayoutParams(ViewGroup::LayoutParams::MATCH_PARENT,300));
    pumpFor(150);
    pager->setCurrentItem(2);
    pumpFor(150);
    ASSERT_EQ(2,pager->getCurrentItem());

    const nsecs_t now=SystemClock::uptimeMillis();
    const float cx=pager->getWidth()/2.f, cy=pager->getHeight()/2.f;
    dispatchTouch(pager,MotionEvent::ACTION_DOWN,cx,cy,now,now);
    float x=cx;
    for(int i=0;i<10;i++){
        x-=40.f;
        dispatchTouch(pager,MotionEvent::ACTION_MOVE,x,cy,now,now+(i+1)*16);
    }
    pumpFor(150);
    EXPECT_LT(pager->stretchOffset(),0.f);       // right edge: -damp*width

    dispatchTouch(pager,MotionEvent::ACTION_UP,x,cy,now,now+200);
    pumpUntil([pager]{ return pager->stretchOffset()==0.f; },2000);
    EXPECT_FLOAT_EQ(0.f,pager->stretchOffset());
    EXPECT_EQ(2,pager->getCurrentItem());

    pager->setAdapter(nullptr);
    GUIEnvironment::content()->removeView(pager);
    delete pager;  // hygiene
}
