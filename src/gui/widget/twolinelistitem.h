#ifndef __TWOLINELISTITEM_H__
#define __TWOLINELISTITEM_H__
#include <core/cdroidefs.h>
#include <widget/relativelayout.h>
#include <widget/textview.h>

namespace cdroid{

/* AOSP android.widget.TwoLineListItem (android-36, :17-99, @Deprecated): a
 * RelativeLayout with two mandatory TextView children (ids text1/text2) and
 * an optional selectedIcon third view, intended for ListViews. Deprecated
 * upstream in favor of hand-built RelativeLayout/LinearLayout trees, but the
 * framework layouts (simple_list_item_2 family, two_line_list_item) still
 * reference it — inflation needs the registered class. */
class CDROID_PUBLIC_API TwoLineListItem:public RelativeLayout{
private:
    TextView* mText1 = nullptr;   // 36:44 (null until onFinishInflate)
    TextView* mText2 = nullptr;   // 36:45
public:
    TwoLineListItem(Context*ctx);                                          // 36:47
    TwoLineListItem(Context*ctx,const AttributeSet* attrs);               // 36:51
    TwoLineListItem(Context*ctx,const AttributeSet* attrs,int defStyleAttr); // 36:55
    TwoLineListItem(Context*ctx,const AttributeSet* attrs,int defStyleAttr,int defStyleRes); // 36:59
protected:
    void onFinishInflate()override;                                        // 36:69
public:
    TextView* getText1()const;                                             // 36:79
    TextView* getText2()const;                                             // 36:86
    std::string getAccessibilityClassName()const override;                 // 36:91
};

}/*endof namespace*/
#endif/*__TWOLINELISTITEM_H__*/
