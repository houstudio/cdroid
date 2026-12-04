#include<cdroid.h>
#include<cdlog.h>
using namespace cdroid;

class MyAdapter:public ArrayAdapter<std::string>{
public:
    MyAdapter():ArrayAdapter(){
    }
    View*getView(int position, View* convertView, ViewGroup* parent)override{

        TextView*tv=(TextView*)convertView;
        if(convertView==nullptr){
            //tv=new TextView(&App::getInstance());
            tv=new CheckBox(&App::getInstance());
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
    Window*w=new Window(0,0,1280,720);
    w->setBackgroundColor(0xFF111111);

    // Window::doLayout now always lays out direct children, so absolute layout() on
    // multiple direct children piles them up at (0,0). Stack them in a LinearLayout.
    LinearLayout*content=new LinearLayout(&App::getInstance());
    content->setOrientation(LinearLayout::VERTICAL);
    w->addView(content);
    auto add=[&](View*v,int ww,int hh){
        LinearLayout::LayoutParams*lp=new LinearLayout::LayoutParams(ww,hh);
        lp->leftMargin=lp->topMargin=10;
        content->addView(v,lp);
    };

    MyAdapter*adapter=new MyAdapter();
    ListView*lv=new ListView(&App::getInstance());
    add(lv,320,480);
    lv->setId(1000);
    for(int i=0;i<56;i++){
        adapter->add("");
    }
    lv->setAdapter(adapter);
    adapter->notifyDataSetChanged();
    lv->setVerticalScrollBarEnabled(true);
    lv->setOverScrollMode(View::OVER_SCROLL_ALWAYS);
    lv->setSmoothScrollbarEnabled(true);
    lv->setSelector(new ColorDrawable(0x8800FF00));
    lv->setSelection(2);
    lv->setDivider(new ColorDrawable(0x80224422));
    lv->setDividerHeight(1);
    //lv->setRotation(30);

    TextView*tv=new TextView(&App::getInstance()); tv->setText("HelloWorld" );
    add(tv,200,40);
    tv->setBackgroundColor(0xFF00FF00);
    float rotation=.0f;
    Runnable r;
    r=([&]() {
        lv->setRotation(rotation);
        tv->setRotation(rotation);
        rotation+=5;
        w->postDelayed(r,80);
    });
    w->postDelayed(r,1000);
    content->requestLayout();
    return app.exec();
}
