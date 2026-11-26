#include <widget/twolinelistitem.h>
#include <core/cdroidefs.h>   // CDROID_PUBLIC_API (internal_R.h is this TU's first cdroid header)
#include <widget/internal_R.h>
#include <view/layoutinflater.h>

namespace cdroid{
using namespace cdroid::internal;

DECLARE_WIDGET(TwoLineListItem);

TwoLineListItem::TwoLineListItem(Context*ctx)
    :TwoLineListItem(ctx,nullptr){
}

TwoLineListItem::TwoLineListItem(Context*ctx,const AttributeSet* attrs)
    :TwoLineListItem(ctx,attrs,0){
}

TwoLineListItem::TwoLineListItem(Context*ctx,const AttributeSet* attrs,int defStyleAttr)
    :TwoLineListItem(ctx,attrs,defStyleAttr,0){
}

TwoLineListItem::TwoLineListItem(Context*ctx,const AttributeSet* attrs,
        int defStyleAttr,int defStyleRes)
    :RelativeLayout(ctx,attrs,defStyleAttr,defStyleRes){
    /* AOSP (:64-68) reads R.styleable.TwoLineListItem and consumes ZERO
     * items (the obtainStyledAttributes call exists only to feed the @hide
     * saveAttributeDataForStyleable attribution logger, then recycles) —
     * nothing to resolve here. */
}

void TwoLineListItem::onFinishInflate(){  // 36:69-75
    RelativeLayout::onFinishInflate();
    mText1 = (TextView*)findViewById(R::id::text1);
    mText2 = (TextView*)findViewById(R::id::text2);
}

TextView* TwoLineListItem::getText1()const{  // 36:79
    return mText1;
}

TextView* TwoLineListItem::getText2()const{  // 36:86
    return mText2;
}

std::string TwoLineListItem::getAccessibilityClassName()const{  // 36:91
    return "TwoLineListItem";
}

}/*endof namespace*/
