#ifndef __CLICKABLE_SPAN_H__
#define __CLICKABLE_SPAN_H__
#include <core/cdroidefs.h>
#include <text/textpaint.h>
#include <text/parcelablespan.h>
#include <core/parcel.h>
#include <text/textutils.h>
namespace cdroid{
class View;
class TextPaint;
class CDROID_PUBLIC_API ClickableSpan:public CharacterStyle{
private:
    int mID;
public:
    ClickableSpan(){
        static int sIdCounter;
        mID = sIdCounter++;
    }
    virtual void onClick(View& widget)const=0;
    void updateDrawState(TextPaint& paint)const override{
        paint.setUnderlineText(true);
        paint.setColor(paint.linkColor);
    }
    int getId()const{
        return mID;
    }
};

class CDROID_PUBLIC_API URLSpan:public ClickableSpan{
private:
    std::string mURL;
public:
    URLSpan(const std::string&url):mURL(url){
    }
    /*android-36:61 — the parcel ctor restores mURL only; ClickableSpan's
      id counter is not parcel state on AOSP either (the Java field
      initializer self-increments, as does the base ctor here).*/
    URLSpan(Parcel& src):mURL(src.readString()){
    }
    std::string getURL()const{return mURL;}
    void onClick(View& widget)const override{
    }
    /*android-36:66-90 — the parcel face (getSpanTypeId/describeContents/
      writeToParcel). Spans do not inherit the core Parcelable, so these are
      per-class methods (see parcelablespan.h).*/
    int getSpanTypeId()const{return TextUtils::URL_SPAN;}
    int describeContents()const{return 0;}
    void writeToParcel(Parcel& dest,int flags)const{
        dest.writeString(mURL);
    }
    URLSpan* clone() const override { return new URLSpan(*this); }
};
}/*endof namespace*/
#endif/*__CLICKABLE_SPAN_H__*/
