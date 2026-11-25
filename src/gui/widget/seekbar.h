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
#ifndef __SEEK_BAR_H__
#define __SEEK_BAR_H__
#include <core/cdroidefs.h>
#include <widget/absseekbar.h>

namespace cdroid{
class CDROID_PUBLIC_API SeekBar:public AbsSeekBar{
public:
    struct CDROID_PUBLIC_API OnSeekBarChangeListener{
        std::function<void(SeekBar& seekBar,int progress,bool fromUser)> onProgressChanged;
        std::function<void(SeekBar& seekBar)>onStartTrackingTouch;
        std::function<void(SeekBar& seekBar)>onStopTrackingTouch;
    };
protected:
    OnSeekBarChangeListener  mOnSeekBarChangeListener;
    void onProgressRefresh(float scale, bool fromUser, int progress)override;
    void onStartTrackingTouch()override;
    void onStopTrackingTouch()override;
public:
    SeekBar(Context*ctx);
    SeekBar(Context*ctx,const AttributeSet* attrs);
    SeekBar(Context*ctx,const AttributeSet* attrs,int defStyleAttr);
    void setOnSeekBarChangeListener(const OnSeekBarChangeListener& l);
    std::string getAccessibilityClassName()const override;
    void onInitializeAccessibilityNodeInfoInternal(AccessibilityNodeInfo& info)override;
};

}//namespace
#endif 
