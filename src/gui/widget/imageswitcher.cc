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
#include <widget/imageswitcher.h>
#include <widget/imageview.h>

namespace cdroid{

DECLARE_WIDGET2(ImageSwitcher, "android.widget.ImageSwitcher");

ImageSwitcher::ImageSwitcher(Context*ctx)
    :ImageSwitcher(ctx,nullptr){}

ImageSwitcher::ImageSwitcher(Context*ctx,const AttributeSet* atts):ImageSwitcher(ctx,atts,0){}

ImageSwitcher::ImageSwitcher(Context*ctx,const AttributeSet* pAttrs,int defStyleAttr)
  :ViewSwitcher(ctx,pAttrs, defStyleAttr){
}

void ImageSwitcher::setImageResource(const std::string&resid){
    ImageView* image = (ImageView*)getNextView();
    image->setImageResource(resid);
    showNext();
}

void ImageSwitcher::setImageResource(int resId){
    // AOSP face: straight to the next ImageView's int overload (ImageView
    // already ports setImageResource(int), imageview.cc:666).
    ImageView* image = (ImageView*)getNextView();
    image->setImageResource(resId);
    showNext();
}

void ImageSwitcher::setImageURI(const std::string&uri){
    ImageView* image = (ImageView*)getNextView();
    image->setImageURI(uri);
    showNext();
}

void ImageSwitcher::setImageDrawable(Drawable* drawable){
    ImageView* image = (ImageView*)getNextView();
    image->setImageDrawable(drawable);
    showNext();
}

std::string ImageSwitcher::getAccessibilityClassName()const{
    return "ImageSwitcher";
}

}
