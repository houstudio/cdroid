/*********************************************************************************
 * Copyright (C) [2019] [houzh@msn.com]
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
 *********************************************************************************/
#include <widgetEx/qrcodeview.h>
#if ENABLE(QRCODE)
#include <widgetEx/qrcodegen.h>
#include <core/cdroidefs.h>   // CDROID_PUBLIC_API (widgetex_styleable.h is this TU's first cdroid header)
#include <widgetEx/widgetex_styleable.h>
#include <content/typedarray.h>
#include <float.h>
#include <cdlog.h>

//REF:https://github.com/zint/zint-gpl-only/blob/master/backend_qt4/qzint.h/cpp

namespace cdroid{

DECLARE_WIDGET(QRCodeView)

QRCodeView::QRCodeView(Context*ctx):QRCodeView(ctx,nullptr){}

QRCodeView::QRCodeView(Context*ctx,const AttributeSet*attrs):QRCodeView(ctx,attrs,0){}

QRCodeView::QRCodeView(Context*ctx,const AttributeSet* pAttrs,int defStyleAttr):View(ctx,pAttrs, defStyleAttr){
    initView();

    // declare-styleable reads (widgetEx 0x02 attr ids); the eccLevel/encodeMode
    // enum names pre-resolve to ints by aapt2.
    auto ta = ctx->obtainStyledAttributes(pAttrs, cdroid::internal::R::styleable::QRCodeView, defStyleAttr);
    mEccLevel   = ta->getInt(cdroid::internal::R::styleable::QRCodeView_eccLevel, mEccLevel);
    mEncodeMode = ta->getInt(cdroid::internal::R::styleable::QRCodeView_encodeMode, mEncodeMode);
    mDotColor   = ta->getColor(cdroid::internal::R::styleable::QRCodeView_dotColor, mDotColor);
    mBarBgColor = ta->getColor(cdroid::internal::R::styleable::QRCodeView_barBgColor, (~mDotColor)|0xFF000000);
    mLogoDrawable = ta->getDrawable(cdroid::internal::R::styleable::QRCodeView_logo);
    encode();
}

QRCodeView::~QRCodeView(){
    delete mLogoDrawable;
}

void QRCodeView::initView(){
    mZoom = 1.0;
    mQrCodeWidth =0;
    mEccLevel = ECC_MEDIUM;
    mEncodeMode = MODE_UTF8;
    mDotColor = 0xFF000000;
    mBarBgColor= (~mDotColor)|0xFF000000;
    mShowLogo = true;
    mLogoDrawable = nullptr;
}

void QRCodeView::setEccLevel(int level){
    if(mEccLevel!=level){
        mEccLevel=level;
        mEncodeDirty = true;
        invalidate();
    }
}

int QRCodeView::getEccLevel()const{
    return mEccLevel;
}

void QRCodeView::setEncodeMode(int mode){
    if((mEncodeMode!=mode)&&(mode>=MODE_NUMERIC)&&(mode<=MODE_KANJI)){
        mEncodeMode = mode;
        mEncodeDirty = true;
        invalidate();
    }
}

int QRCodeView::getEncodeMode()const{
    return mEncodeMode;
}

void QRCodeView::setDotColor(int color){
    if(mDotColor!=color){
        mDotColor=color;
        mEncodeDirty = true;
        invalidate();
    }
}

int QRCodeView::getDotColor()const{
    return mDotColor;
}

void QRCodeView::setBarBgColor(int color){
    if(mBarBgColor!=color){
        mBarBgColor = color;
        mEncodeDirty = true;
        invalidate();
    }
}

int QRCodeView::getBarBgColor()const{
    return mBarBgColor;
}

void QRCodeView::setText(const std::string&text){
    if(mText!=text){
        mText = text;
        mEncodeDirty = true;
        requestLayout();
        invalidate(true);
    }
}

void QRCodeView::setLogoResource(int resid){
    setLogo(mContext->getDrawable(resid));
}

void QRCodeView::setLogo(Drawable*logo){
    if(mLogoDrawable!=logo){
        delete mLogoDrawable;
        mLogoDrawable = logo;
        invalidate();
    }
}

Drawable* QRCodeView::getLogo()const{
    return mLogoDrawable;
}

bool QRCodeView::verifyDrawable(Drawable* who)const{
    return (who==mLogoDrawable)||View::verifyDrawable(who);
}

void QRCodeView::jumpDrawablesToCurrentState(){
    View::jumpDrawablesToCurrentState();
    if (mLogoDrawable) mLogoDrawable->jumpToCurrentState();
}

void QRCodeView::onResolveDrawables(int layoutDirection){
    if(mLogoDrawable)
        mLogoDrawable->setLayoutDirection(layoutDirection);
}

void  QRCodeView::setZoom(float zoom){
    mZoom = zoom;
    requestLayout();
}

float  QRCodeView::getZoom()const{
    return mZoom;
}

void QRCodeView::onSizeChanged(int w,int h,int ow,int oh){
    View::onSizeChanged(w,h,ow,oh);
    if(mQRImage&&mQrCodeWidth>0){
        mZoom = float(std::min(w-getPaddingLeft()- getPaddingRight(),
                    h-getPaddingTop() - getPaddingBottom()))/mQrCodeWidth;
    }
}

void  QRCodeView::onMeasure(int widthMeasureSpec, int heightMeasureSpec){
    ensureEncoded();   // mQrCodeWidth feeds the desired-size math below
    const int widthMode = MeasureSpec::getMode(widthMeasureSpec);
    const int heightMode = MeasureSpec::getMode(heightMeasureSpec);
    const int widthSize = MeasureSpec::getSize(widthMeasureSpec);
    const int heightSize = MeasureSpec::getSize(heightMeasureSpec);

    int desiredContentWidth = mQrCodeWidth*2;
    int desiredContentHeight = mQrCodeWidth&2; // 假设 QR 码是正方形

    int measuredWidth;
    if (widthMode == MeasureSpec::EXACTLY) {
        measuredWidth = widthSize;
    } else {
       const int desiredWithPadding = desiredContentWidth + getPaddingLeft() + getPaddingRight();
        if (widthMode == MeasureSpec::AT_MOST) {
            measuredWidth = std::min(desiredWithPadding, widthSize);
        } else { // UNSPECIFIED
            measuredWidth = desiredWithPadding;
        }
    }

    int measuredHeight;
    if (heightMode == MeasureSpec::EXACTLY) {
        measuredHeight = heightSize;
    } else {
        int desiredWithPadding = desiredContentHeight + getPaddingTop() + getPaddingBottom();
        if (heightMode == MeasureSpec::AT_MOST) {
            measuredHeight = std::min(desiredWithPadding, heightSize);
        } else { // UNSPECIFIED
            measuredHeight = desiredWithPadding;
        }
    }

    const int availableWidth = measuredWidth - getPaddingLeft() - getPaddingRight();
    const int availableHeight = measuredHeight - getPaddingTop() - getPaddingBottom();

    mZoom = 2.0f;
    int actualContentWidth = desiredContentWidth;
    int actualContentHeight = desiredContentHeight;

    if (mQrCodeWidth > 0 && availableWidth > 0 && availableHeight > 0) {
        const float scaleToFitWidth = static_cast<float>(availableWidth) / desiredContentWidth;
        const float scaleToFitHeight = static_cast<float>(availableHeight) / desiredContentHeight;

        mZoom = std::min(scaleToFitWidth, scaleToFitHeight);

        actualContentWidth = static_cast<int>(desiredContentWidth * mZoom);
        actualContentHeight = static_cast<int>(desiredContentHeight * mZoom);
    } else if (mQrCodeWidth <= 0) {
        // 如果 mQrCodeWidth 无效，保持 initial desired sizes (actualContentWidth/Height)
        // 或者设置为 0 或其他默认值
        // 此处逻辑保持不变，actualContentWidth/Height 已初始化为 desired
    }

    measuredWidth = actualContentWidth + getPaddingLeft() + getPaddingRight();
    measuredHeight = actualContentHeight + getPaddingTop() + getPaddingBottom();

    if (widthMode == MeasureSpec::EXACTLY) {
        measuredWidth = widthSize;
    } else if (widthMode == MeasureSpec::AT_MOST) {
        measuredWidth = std::min(measuredWidth, widthSize);
    }

    if (heightMode == MeasureSpec::EXACTLY) {
        measuredHeight = heightSize;
    } else if (heightMode == MeasureSpec::AT_MOST) {
        measuredHeight = std::min(measuredHeight, heightSize);
    }
    setMeasuredDimension(measuredWidth, measuredHeight);
}

void QRCodeView::ensureEncoded(){
    if(!mEncodeDirty) return;
    mEncodeDirty = false;
    encode();
}

void QRCodeView::encode(){
    const float wx = getWidth() - getPaddingLeft()- getPaddingRight();
    const float wy = getHeight()- getPaddingTop() - getPaddingBottom();
    try {
        qrcodegen::QrCode qr0 = qrcodegen::QrCode::encodeText(mText.c_str(),
                static_cast<qrcodegen::QrCode::Ecc>(mEccLevel));
        mQrCodeWidth = qr0.getSize();
        mZoom = std::min(wx,wy)/mQrCodeWidth;
        mQRImage = Cairo::ImageSurface::create(Cairo::Surface::Format::ARGB32,mQrCodeWidth,mQrCodeWidth);

        const uint32_t image_stride = mQRImage->get_stride()/4;
        uint32_t*qimg = (uint32_t*)mQRImage->get_data();
        for(int32_t y = 0,idx = 0; y < mQrCodeWidth; y++){
            for(int32_t x = 0; x < mQrCodeWidth; x++){
                qimg[x] = qr0.getModule(x, y)?mDotColor:mBarBgColor;
            }
            idx += mQrCodeWidth;
            qimg += image_stride;
        }
        mQRImage->mark_dirty();
    } catch (const std::exception& e) {   // data_too_long: empty draw (onDraw's mZoom guard no-ops)
        LOGW("QRCodeView: encode failed: %s", e.what());
        mQRImage = nullptr;
        mQrCodeWidth = 0;
        mZoom = 0;
    }
}

bool QRCodeView::onTouchEvent(MotionEvent&evt){
    if(evt.getActionMasked()==MotionEvent::ACTION_UP){
        mShowLogo = !mShowLogo;
        invalidate();
    }
    return View::onTouchEvent(evt);
}

void  QRCodeView::onDraw(Canvas&canvas){
    ensureEncoded();
    View::onDraw(canvas);

    if((mZoom<=FLT_EPSILON)||!std::isfinite(mZoom)){
        LOGW("mZoom=%f",mZoom);
        return;
    }

    canvas.save();
    canvas.translate(getPaddingLeft(), getPaddingTop());
    canvas.scale(mZoom,mZoom);
    canvas.set_source(mQRImage,0,0);
    auto pat = canvas.get_source_for_surface();
    pat->set_filter(Cairo::SurfacePattern::Filter::NEAREST);
    canvas.rectangle(0,0,mQrCodeWidth,mQrCodeWidth);
    canvas.clip();
    canvas.paint();
    canvas.restore();

    if(mLogoDrawable&&mShowLogo){
        Rect rect;
        const static float ff[]={/*0.07,0.15,0.20,0.30*/
            0.05,0.12,0.16,0.256};
        const int dec = (std::sqrt(mQrCodeWidth*mQrCodeWidth*ff[mEccLevel]))*mZoom;
        const int imgw = mLogoDrawable->getIntrinsicWidth();
        const int imgh = mLogoDrawable->getIntrinsicHeight();
        rect.set(getPaddingLeft(),getPaddingTop(),
                getWidth()-getPaddingLeft()-getPaddingRight(),
                getHeight()-getPaddingTop()-getPaddingBottom());
        LOGV("level=%d mQrCodeWidth=%d dec=%d zoom=%f imgsize=%dx%d",mEccLevel,mQrCodeWidth,dec,mZoom,imgw,imgh);
        if(imgw*imgh>dec*dec)
            rect.set((getWidth()-dec)/2,(getHeight()-dec)/2,dec,dec);
        else
            rect.set((getWidth()-imgw)/2,(getHeight()-imgh)/2,imgw,imgh);
        mLogoDrawable->setBounds(rect);
        mLogoDrawable->draw(canvas);
    }
}

}/*endof namespace*/

#endif/*ENABLE(BARCODE)*/

