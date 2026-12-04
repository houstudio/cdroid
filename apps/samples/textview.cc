#include<widget/cdwindow.h>
#include<widget/textview.h>
#include<widget/scrollview.h>
#include<widget/linearlayout.h>
#include<porting/cdlog.h>
#include<text/html.h>
#include<text/spannablestringbuilder.h>
#include<text/inputtype.h>
#include<content/Locale.h>
#include<content/LocaleList.h>
#include<widget/edittext.h>
#include<core/app.h>
using namespace cdroid;
struct TestString{
    const char*text;
    bool singleline;
    int ellipsis;
    int txtalignment;
    int gravity;
    int height;
};

TestString testStrings[]={
   { 
      "Single line textView (setted by setSingleLine(true) ",
      true, 
      TextUtils::TruncateAt::NONE/*0*/,
      View::TEXT_ALIGNMENT_INHERIT/*0*/,
      Gravity::NO_GRAVITY/*0*/,
      LayoutParams::WRAP_CONTENT
   },
   {
      "single line alignment start",
      true,
      TextUtils::TruncateAt::NONE,
      View::TEXT_ALIGNMENT_GRAVITY,
      Gravity::START,
      LayoutParams::WRAP_CONTENT,
   },
   {
      "single line alignment center",
      true,
      TextUtils::TruncateAt::NONE,
      View::TEXT_ALIGNMENT_CENTER,
      Gravity::CENTER,
      LayoutParams::WRAP_CONTENT
   },
   {
      "single line alignment end",
      true,
      TextUtils::TruncateAt::NONE,
      View::TEXT_ALIGNMENT_TEXT_END,
      Gravity::END,
      LayoutParams::WRAP_CONTENT,
   },
   {
      "single line alignment center_horizontal|top",
      true,
      TextUtils::TruncateAt::NONE,
      0,
      Gravity::CENTER_HORIZONTAL|Gravity::TOP,
      50
   },

   {//5
      "single line alignment center_horizontal|center_vertical",
      true,
      TextUtils::TruncateAt::NONE,
      0,
      Gravity::CENTER_HORIZONTAL|Gravity::CENTER_VERTICAL,
      50
   },
   {
      "single line alignment center_horizontal|bottom",
      true,
      TextUtils::TruncateAt::NONE,
      0,
      Gravity::CENTER_HORIZONTAL|Gravity::BOTTOM,
      50
   },

   { 
     "Multiple lines (setted by setSingleLine(false),word break is supported by default",
      false, 
      TextUtils::TruncateAt::NONE/*0*/,
      View::TEXT_ALIGNMENT_INHERIT/*0*/,
      Gravity::NO_GRAVITY/*0*/,
      LayoutParams::WRAP_CONTENT
   },
   {
     "Multiple lines (setted by setSingleLine(false),\nword soft break is supported by default(TOP)",
      false, 
      TextUtils::TruncateAt::NONE/*0*/,
      View::TEXT_ALIGNMENT_INHERIT/*0*/,
      Gravity::TOP/*0*/,
      88
   },
   { 
     "Multiple lines (setted by setSingleLine(false),\nword soft break is supported by default(VCENTER)",
      false, 
      TextUtils::TruncateAt::NONE/*0*/,
      View::TEXT_ALIGNMENT_INHERIT/*0*/,
      Gravity::CENTER_VERTICAL/*0*/,
      88
   },
   {//10 
     "Multiple lines (setted by setSingleLine(false),\nword soft break is supported by default(BOTTOM)",
      false, 
      TextUtils::TruncateAt::NONE/*0*/,
      View::TEXT_ALIGNMENT_INHERIT/*0*/,
      Gravity::BOTTOM/*0*/,
      88
   },

   { 
      "Ellipsis test ,Text with ellipsis at line start/middle/end,line must be very long,otherwise ellipsis cant be showed",
      true,
      TextUtils::TruncateAt::START,
      View::TEXT_ALIGNMENT_INHERIT/*0*/,
      Gravity::NO_GRAVITY/*0*/,
      LayoutParams::WRAP_CONTENT
   },

   {
      "Ellipsis test ,Text with ellipsis at line start/middle/end,line must be very long,otherwise ellipsis cant be showed",
      true,
      TextUtils::TruncateAt::MIDDLE,
      View::TEXT_ALIGNMENT_INHERIT/*0*/,
      Gravity::NO_GRAVITY/*0*/,
      LayoutParams::WRAP_CONTENT
   },

   {
      "Ellipsis test ,Text with ellipsis at line start/middle/end,line must be very long,otherwise ellipsis cant be showed",
      true,
      TextUtils::TruncateAt::END,
      View::TEXT_ALIGNMENT_INHERIT/*0*/,
      Gravity::NO_GRAVITY/*0*/,
      LayoutParams::WRAP_CONTENT
   },
   {
      "Ellipsis test ,Text with ellipsis at line start/middle/end,line must be very long,otherwise ellipsis cant be showed",
      true,
      TextUtils::TruncateAt::MARQUEE,
      View::TEXT_ALIGNMENT_INHERIT/*0*/,
      Gravity::NO_GRAVITY/*0*/,
      LayoutParams::WRAP_CONTENT
   },
   {//15
      "Ellipsis test ,Text with ellipsis at line start/middle/end,line must be very long,otherwise ellipsis cant be showed",
      true,
      TextUtils::TruncateAt::NONE,
      View::TEXT_ALIGNMENT_INHERIT/*0*/,
      Gravity::NO_GRAVITY/*0*/,
      LayoutParams::WRAP_CONTENT
   },
   {
       "Hello World! السلام عليكم (Peace be upon you) مرحبا ",
      true,
      TextUtils::TruncateAt::NONE/*0*/,
      View::TEXT_ALIGNMENT_INHERIT/*0*/,
      Gravity::NO_GRAVITY/*0*/,
      LayoutParams::WRAP_CONTENT
   },
   {
       "The quick brown fox jumps over the lazy dog. Justification "
       "should stretch word spacing on every wrapped line except the last.",
      false,
      TextUtils::TruncateAt::NONE/*0*/,
      View::TEXT_ALIGNMENT_INHERIT/*0*/,
      Gravity::NO_GRAVITY/*0*/,
      LayoutParams::WRAP_CONTENT
   }
};

int main(int argc,const char*argv[]){
    App app(argc,argv);
    Window*w=new Window(0,0,-1,-1);
    ScrollView*sv=new ScrollView(&app);
    LinearLayout*layout=new LinearLayout(&App::getInstance());
    sv->addView(layout);
    layout->setOrientation(LinearLayout::VERTICAL);
    layout->setBackgroundColor(0xFF111111);

    for(int i=0;i<sizeof(testStrings)/sizeof(testStrings[0]);i++){
        TestString*ts=testStrings+i;
        LinearLayout::LayoutParams*layoutParams=new LinearLayout::LayoutParams(LayoutParams::MATCH_PARENT,ts->height);
        layoutParams->setMargins(0,1,0,1); 
        TextView*tv=new TextView(&App::getInstance()); tv->setText(ts->text);
        tv->setId(i);
        tv->setTextColor(0xFFFFFFFF);
        tv->setSingleLine(ts->singleline);
        tv->setAllCaps(i==0);
        tv->setEllipsize(static_cast<TextUtils::TruncateAt>(ts->ellipsis));
        tv->setTextAlignment(ts->txtalignment);
        tv->setGravity(ts->gravity);
        if(ts->ellipsis== TextUtils::TruncateAt::MARQUEE)
            tv->setSelected(true);//onle focused or selected ot checked state can be marqueed
        int cc=i*10+8;
        tv->setBackgroundColor(0xFF000000|(cc<<16)|(cc<<8)|cc);
        tv->setTextSize(22+i);
        layout->addView(tv,layoutParams);
        if(i>=8&&i<=10)tv->setLineSpacing(4,1.00);
        if(i==sizeof(testStrings)/sizeof(testStrings[0])-1){
            //tv->setJustificationMode(Layout::JUSTIFICATION_MODE_INTER_WORD);
            tv->setJustificationMode(Layout::JUSTIFICATION_MODE_INTER_CHARACTER);
        }
    }
    SpannableStringBuilder* spanText=new SpannableStringBuilder();
    spanText->append(u"Span sample:",0,12);
    spanText->append(u"RED ", {
        new ForegroundColorSpan(0xFFFF6666),
        new AbsoluteSizeSpan(24) }, 0);
    spanText->append(u"GREEN ",{
        new ForegroundColorSpan(0xFF66FF66),
        new AbsoluteSizeSpan(18)
    }, 0);
    spanText->append(u"2",new SuperscriptSpan(),0);
    spanText->append(u"Hello,你好",new ForegroundColorSpan(0xFF66FF66),0);
    TextView* spanTv =new TextView(&app); spanTv->setText("" );
    spanTv->setSingleLine(false);
    spanTv->setText(spanText);
    spanTv->setTextSize(24);
    spanTv->setLineHeight(60);
    spanTv->setTextColor(0xFFFFFFFF);
    spanTv->setBackgroundColor(0xFF333333);
    layout->addView(spanTv,new LinearLayout::LayoutParams(LayoutParams::WRAP_CONTENT,LayoutParams::WRAP_CONTENT));

    TextView*tv=new TextView(&app); tv->setText("textview with background drawable" );
    //tv->setBackgroundResource(cdroid::R::drawable::btn_default);
    layout->addView(tv);

    tv=new TextView(&app); tv->setText("textview with leftdrawable" );
    //tv->setBackgroundResource(cdroid::R::drawable::progress_horizontal);
    //tv->setCompoundDrawablesWithIntrinsicBounds(cdroid::R::drawable::progress_large,0,cdroid::R::drawable::progress_small,0);
    layout->addView(tv);
    int level=0;
    Runnable run;
    run=[tv,&level,&w,&run](){
       Drawable*dr=tv->getBackground();
       if(dr) dr->setLevel(level);   // rows above leave the background unset
       level=(level+1000)%10000;
       w->postDelayed(run,200);
    };
    w->postDelayed(run,500);

    w->postDelayed([&layout](){
            TextView*tv=(TextView*)layout->getChildAt(12);
            tv->setEllipsize(TextUtils::TruncateAt::MARQUEE);
            tv->setSelected(true);
            },1000);

    // ---- Locale API leg (TextView locale wave): explicit textLocale
    // shaping, locale-preferred minimum line height, and IME-hint-locale
    // KeyListener resolution (setImeHintLocales drives changeListenerLocaleTo;
    // typing exercises each listener's accepted set).
    {
        TextView* tv = new TextView(&app);
        tv->setText("ar locale: مرحبا 0123456789");
        tv->setTextLocale(Locale::forLanguageTag("ar"));
        tv->setTextColor(0xFFFFFFFF);
        layout->addView(tv);

        tv = new TextView(&app);
        tv->setText("ja locale: こんにちは世界 0123456789");
        tv->setTextLocale(Locale::forLanguageTag("ja"));
        tv->setTextColor(0xFFFFFFFF);
        layout->addView(tv);

        // Same text, right row keeps the locale-preferred minimum line
        // height (FLAG_FIX_LINE_HEIGHT_FOR_LOCALE) — rows differ when the
        // locale's preferred metrics exceed the default minimum.
        TextView* plain = new TextView(&app);
        plain->setText("min-height A/B: 0123456789");
        plain->setTextLocale(Locale::forLanguageTag("ar"));
        plain->setTextColor(0xFFAAAAFF);
        layout->addView(plain);
        TextView* preferred = new TextView(&app);
        preferred->setText("min-height A/B: 0123456789");
        preferred->setTextLocale(Locale::forLanguageTag("ar"));
        preferred->setLocalePreferredLineHeightForMinimumUsed(true);
        preferred->setTextColor(0xFFAAFFAA);
        layout->addView(preferred);

        EditText* et = new EditText(&app);
        et->setHint("date listener, en-US hint locale");
        et->setInputType(InputType::TYPE_CLASS_DATETIME | InputType::TYPE_DATETIME_VARIATION_DATE);
        et->setImeHintLocales(LocaleList::forLanguageTags("en-US"));
        layout->addView(et);

        et = new EditText(&app);
        et->setHint("time listener, ar hint locale");
        et->setInputType(InputType::TYPE_CLASS_DATETIME | InputType::TYPE_DATETIME_VARIATION_TIME);
        et->setImeHintLocales(LocaleList::forLanguageTags("ar"));
        layout->addView(et);

        et = new EditText(&app);
        et->setHint("digits listener, ar hint locale (٠-٩)");
        // hint locale BEFORE inputType: exercises setInputType's NUMBER branch
        // resolving the locale-aware DigitsKeyListener directly (the
        // hint-after-type order rides changeListenerLocaleTo instead).
        et->setImeHintLocales(LocaleList::forLanguageTags("ar"));
        et->setInputType(InputType::TYPE_CLASS_NUMBER | InputType::TYPE_NUMBER_FLAG_SIGNED
                         | InputType::TYPE_NUMBER_FLAG_DECIMAL);
        layout->addView(et);
    }

    w->addView(sv);
    w->requestLayout();//addView by code must call requestLayout ,auto call only used by Window::inflate.
    auto spannedstr=Html::fromHtml("",0,nullptr,nullptr);
    return app.exec();
}
