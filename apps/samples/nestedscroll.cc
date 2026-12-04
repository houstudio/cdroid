#include <cdroid.h>
#include <widget/internal_R.h>
#include <porting/cdlog.h>
#include <gui/text/inputtype.h>
#include <widget/nestedscrollview.h>
using namespace cdroid;

class MyAdapter:public ArrayAdapter<std::string>{
   private:
       int itemType;
   public:
       MyAdapter(int type=0):ArrayAdapter(){
           itemType=type;
      }
      View*getView(int position, View* convertView, ViewGroup* parent)override{
 
          TextView*tv=(TextView*)convertView;
          if(convertView==nullptr){
              if(itemType==0) tv=new TextView(&App::getInstance());
              else tv=new CheckBox(&App::getInstance());
              tv->setPadding(20,0,0,0);
              tv->setFocusable(false);
          }
          tv->setLayoutDirection(position<10?View::LAYOUT_DIRECTION_RTL:View::LAYOUT_DIRECTION_LTR);
          tv->setId(position);
          tv->setText("position :"+std::to_string(position));
          tv->setTextColor(0xFFFFFFFF);
          tv->setBackgroundColor(0x80002222);
          tv->setTextSize(40);
          return tv;
      }
 };

int main(int argc,const char*argv[]){
    App app(argc,argv);
    Window*w=new Window(0,0,-1,-1);
    //ScrollView*scroller=new ScrollView(&App::getInstance());
    NestedScrollView*scroller=new NestedScrollView(&App::getInstance());
    scroller->setSmoothScrollingEnabled(true);
    scroller->setVerticalScrollBarEnabled(true);
    scroller->setOverScrollMode(View::OVER_SCROLL_ALWAYS);
    w->addView(scroller);

    LinearLayout*layout=new LinearLayout(&App::getInstance());
    layout->setOrientation(LinearLayout::VERTICAL);
    layout->setId(200);

    for(int i=0;i<50;i++){
        LinearLayout::LayoutParams*lp=new LinearLayout::LayoutParams(LayoutParams::MATCH_PARENT,100);//(LayoutParams::WRAP_CONTENT));
        lp->setMargins(5,2,5,2);
        EditText*edit=new EditText(&App::getInstance());   // editTextStyle default style
        edit->setText("Hello world!");
        edit->setTextColor(0xFFFFFFFF);
        edit->setSingleLine(true);
        edit->setInputType(InputType::TYPE_CLASS_TEXT);
        edit->setGravity(Gravity::LEFT|Gravity::CENTER_VERTICAL);
        edit->setBackgroundColor(0xFF000000|((i*8)<<16)|((i*8)<<8)|(i*8));
        edit->setTextSize(40);
        edit->setFocusable(i==0);
        layout->addView(edit,lp);
    }
    scroller->addView(layout,new LinearLayout::LayoutParams(LayoutParams::MATCH_PARENT,(LayoutParams::WRAP_CONTENT)));
    
    /*ListView*lv=new ListView(&App::getInstance());
    MyAdapter*adapter=new MyAdapter();
    lv->setAdapter(adapter);
    lv->setSelector(new ColorDrawable(0x8000FF00));
    lv->setDivider(new ColorDrawable(0x40FFFFFF));
    lv->setDividerHeight(1);
    layout->addView(lv,new LinearLayout::LayoutParams(LayoutParams::MATCH_PARENT,300));
    scroller->setLayerType(View::LAYER_TYPE_SOFTWARE);
    for(int i=0;i<10;i++)  adapter->add("");
    adapter->notifyDataSetChanged();*/
    w->requestLayout();
    return app.exec();
}
