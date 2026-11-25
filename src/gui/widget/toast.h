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
#ifndef __TOAST_H__
#define __TOAST_H__
#include <core/cdroidefs.h>
#include <view/view.h>
#include <widget/cdwindow.h>
#include <string>

namespace cdroid{

class CDROID_PUBLIC_API Toast{
private:
    /* android.widget.Toast (android-36) fields:
     *  mNextView  :147 — custom toasts only (setView; null for text toasts)
     *  mText      :154 — text toasts (makeText; the system renders them)
     *  gravity/x/y/margins live on the TN and ride the window LayoutParams
     *  at show (ToastPresenter.adjustLayoutParams, ToastPresenter.java:184)
     */
    int mGravity;
    int mX,mY;
    float mHorizontalMargin;
    float mVerticalMargin;
    Window*mWindow;
    std::u16string mText;   // :154 CharSequence mText (u16: pool-native, tv->setText exact at show)
    bool mTextSet = false;  // the AOSP null-vs-"" distinction (show(), :198-204)
protected:
    Context*mContext;
    int mDuration;
    View*mNextView;
public:
    static constexpr int LENGTH_SHORT= 2000;
    static constexpr int LENGTH_LONG = 4000;
public:
    Toast(Context*context);
    void show();
    void cancel();
    ~Toast();
    // Rule of Three: no copy/assign (Window back-pointer; test relies on
    // identity of mNextView across show).
    Toast(const Toast&) = delete;
    Toast& operator=(const Toast&) = delete;
    Toast& setView(View*);
    View*getView()const;
    Toast& setDuration(int duration);
    int getDuration()const;
    Toast& setMargin(float horizontalMargin,float verticalMargin);
    float getHorizontalMargin()const;
    float getVerticalMargin()const;
    Toast& setGravity(int gravity,int xoffset,int yoffset);
    int getGravity()const;
    int getXOffset()const;
    int getYOffset()const;
    Toast& setText(const std::u16string&);
    Toast& setText(const std::string&);   // boundary conversion
    Toast& setText(int resId);
    static Toast*makeText(Context*,const std::string&text,int duration= LENGTH_SHORT);
    static Toast*makeText(Context*,int resId,int duration= LENGTH_SHORT);
};
}//endof namespace

#endif
