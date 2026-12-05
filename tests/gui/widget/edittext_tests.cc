#include <gtest/gtest.h>
#include <widget/edittext.h>
#include <widget/cdwindow.h>
#include <drawable/colordrawable.h>
#include <view/gravity.h>
#include <core/textutils.h>
#include <guienvironment.h>
using namespace cdroid;

class EDITTEXT:public testing::Test{

   public :
   virtual void SetUp(){
   }
   virtual void TearDown(){
   }
};

TEST_F(EDITTEXT,edit){
    App&app=App::getInstance();
    int format[]={Gravity::LEFT,Gravity::CENTER_HORIZONTAL,Gravity::RIGHT};
    ViewGroup*w=GUIEnvironment::content();
    for(int i=0;i<sizeof(format)/sizeof(format[0]);i++){
        EditText*g=new EditText(&app); g->setText("Hello world!");
        g->setGravity(format[i]|Gravity::CENTER_VERTICAL);
        w->addView(g);
        g->layout(10,35*i+10,600,32);
    }
    pumpFor(500);
}

TEST_F(EDITTEXT,multiline){
    App&app=App::getInstance();
    ViewGroup*w=GUIEnvironment::content();
    EditText*edt=new EditText(&app); edt->setText("Hello world!\nThis is the second line\n The last line");
    edt->setSingleLine(false);
    edt->setTextColor(0xFFFFFFFF);
    edt->setBackground(new ColorDrawable(0xFF111111));
    w->addView(edt);
    pumpFor(500);
}

TEST_F(EDITTEXT,hebrew){
    App&app=App::getInstance();
    const wchar_t text[]={0xfb49,0x05d0,0x05ad,0x0020,0x05d0,0x059d,0x0020,0x05d0,0x0599,0x0020,
             0x0020,0x05d0,0x05b6,0x0020,0xfb30,0x0020,0x05d0,0x0592,0x0020,0x05dc,
             0x05ad,0x0020,0x05dc,0x059d,0x0020,0x05dc,0x0599,0x0020,0x05dc,0x05b6,
             0x0020,0xfb3c,0x0020,0x05dc,0x0592,0x00};
    std::string u8text=TextUtils::unicode2utf8(text);
    ViewGroup*w=GUIEnvironment::content();
    EditText*edt=new EditText(&app); edt->setText(u8text);
    edt->setTextSize(40);
    edt->setSingleLine(false);
    edt->setTextColor(0xFFFFFFFF);
    edt->setBackground(new ColorDrawable(0xFF111111));
    w->addView(edt);
    pumpFor(500);

}
TEST_F(EDITTEXT,hindi){//印地语
    const char*text="आज सुबह एक ट्रैफिक जैम था";
    App&app=App::getInstance();
    ViewGroup*w=GUIEnvironment::content();
    EditText*edt=new EditText(&app); edt->setText(text);
    edt->setTextSize(40);
    edt->setSingleLine(false);
    edt->setTextColor(0xFFFFFFFF);
    edt->setBackground(new ColorDrawable(0xFF111111));
    w->addView(edt);
    pumpFor(500);
}
// EditText's setText doors must all land in an Editable buffer (AOSP EditText
// contract). Observed via the non-virtual qualified TextView::getText() call —
// EditText::getText() would silently repair a NORMAL buffer and mask a missing
// override (the u16 door had exactly that gap).
TEST_F(EDITTEXT,setTextDoorsAreEditable){
    App&app=App::getInstance();
    EditText*edt=new EditText(&app);

    edt->setText(std::string("door one"));
    CharSequence& raw8=edt->TextView::getText();
    EXPECT_TRUE(dynamic_cast<Editable*>(&raw8)!=nullptr);

    const char16_t raw[]=u"door two 世界";
    std::u16string u16text(raw);
    edt->setText(u16text);
    CharSequence& raw16=edt->TextView::getText();
    EXPECT_TRUE(dynamic_cast<Editable*>(&raw16)!=nullptr);
    EXPECT_EQ(raw16.length(),u16text.length());
    for(size_t i=0;i<u16text.length();i++)
        EXPECT_EQ(raw16.charAt(i),u16text[i]);
}
