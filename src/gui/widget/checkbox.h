#ifndef __CHECK_BOX_H__
#define __CHECK_BOX_H__
#include <core/cdroidefs.h>
#include <widget/compoundbutton.h>

namespace cdroid{

class CDROID_PUBLIC_API CheckBox:public CompoundButton{
public:
    CheckBox(Context*ctx);
    CheckBox(Context*ctx,const AttributeSet* attrs);
    CheckBox(Context*ctx,const AttributeSet* attrs,int defStyleAttr);
    CheckBox(Context*ctx,const AttributeSet* attrs,int defStyleAttr,int defStyleRes);
    std::string getAccessibilityClassName()const override;
};

}
#endif
