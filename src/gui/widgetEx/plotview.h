#ifndef __PLPLOT_VIEW_H__
#define __PLPLOT_VIEW_H__
#include <core/cdroidefs.h>
#include <view/view.h>
#include <core/context.h>

#if ENABLE(PLPLOT)
class  plstream;
namespace cdroid{

class CDROID_PUBLIC_API PLPlotView:public View{
private:
   Cairo::RefPtr<Cairo::ImageSurface>mImage;
   Cairo::RefPtr<Cairo::Context>mImageContext;
   plstream*pls;
private:
   void initView();
protected:
   void onSizeChanged(int w,int h,int ow,int oh)override;
public:
   PLPlotView(Context*,const AttributeSet*attrs);
    PLPlotView(Context*,const AttributeSet* attrs,int defStyleAttr);
   ~PLPlotView();
   void onDraw(Canvas&canvas)override;
   plstream*getStream()const;
};

}
#endif/*ENABLE(PLPLOT)*/
#endif
