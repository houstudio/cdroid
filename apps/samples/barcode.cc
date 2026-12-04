#include <cdroid.h>
#include <widgetEx/barcodeview.h>
#include <widgetEx/qrcodeview.h>
using namespace cdroid;

int main(int argc,const char*argv[]){
     App app(argc,argv);
     Window*w =new Window(0,0,-1,-1); 
     LinearLayout*ll=new LinearLayout(&app);
#if ENABLE(BARCODE)
     ll->setOrientation(LinearLayout::VERTICAL);
     BarcodeView*bv=new BarcodeView(&app);
     ll->addView(bv,new LinearLayout::LayoutParams(-2,256));
     bv->setBackgroundColor(0xFFDDEEFF);
     bv->setPadding(10,10,10,10);
     bv->setZoom(2.f);
     bv->setSymbology(BarcodeView::QRCode);
     bv->setText("https://www.sina.com.cn");
     BarcodeView*bv2=new BarcodeView(&app);
     bv2->setSymbology(BarcodeView::Code128);
     ll->addView(bv2,new LinearLayout::LayoutParams(-2,-2));
     bv2->setText("138-0123456789");
#endif
#if ENABLE(QRCODE)
     QRCodeView *qr=new QRCodeView(&app);
     qr->setPadding(10,10,10,10);
     qr->setText("138-0123456789");
     ll->addView(qr,new LinearLayout::LayoutParams(-2,256));
#endif
     w->addView(ll);
     ll->requestLayout();
     w->setBackgroundColor(0xff112233);
     app.exec();
}
