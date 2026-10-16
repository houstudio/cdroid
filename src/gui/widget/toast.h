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
#include <view/view.h>
#include <widget/cdwindow.h>

namespace cdroid{

class Toast{
private:
    int mGravity;
    int mX,mY;
    int mHorizontalMargin;
    int mVerticalMargin;
    Window*mWindow;
protected:
    Context*mContext;
    int mDuration;
    View*mNextView;
    // true when WE inflated mNextView (makeText): the Toast owns and frees
    // it — the fix targets the NEVER-SHOWN path (a shown toast's view dies
    // with its window). While SHOWING the current view is the WINDOW's
    // regardless of who created it (setView transfers; review d5 M2).
    bool mOwnsNextView = false;
public:
    static constexpr int LENGTH_SHORT= 2000;
    static constexpr int LENGTH_LONG = 4000;
public:
    Toast(Context*context);
    void show();
    void cancel();
    ~Toast();   // frees an owned (makeText-inflated) mNextView
    // Rule of Three: mNextView may be owned — no copy/assign.
    Toast(const Toast&) = delete;
    Toast& operator=(const Toast&) = delete;
    Toast& setView(View*);
    View*getView()const;
    Toast& setDuration(int duration);
    int getDuration()const;
    Toast& setMargin(int horizontalMargin,int verticalMargin);
    int getHorizontalMargin()const;
    int getVerticalMargin()const;
    Toast& setGravity(int gravity,int xoffset,int yoffset);
    int getGravity()const;
    int getXOffset()const;
    int getYOffset()const;
    Toast& setText(const std::string&);
    Toast& setText(int resId);
    static Toast*makeText(Context*,const std::string&text,int duration= LENGTH_SHORT);
    static Toast*makeText(Context*,int resId,int duration= LENGTH_SHORT);
};
}//endof namespace

#endif
