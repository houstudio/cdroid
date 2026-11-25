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
#ifndef __ANIMATED_ROTATE_DRAWABLE_H__
#define __ANIMATED_ROTATE_DRAWABLE_H__
#include <core/cdroidefs.h>
#include <drawable/drawablewrapper.h>

namespace cdroid{

class CDROID_PUBLIC_API AnimatedRotateDrawable:public DrawableWrapper,public Animatable{
private:
    class CDROID_PUBLIC_API AnimatedRotateState:public DrawableWrapperState{
    public:
        std::vector<int> mThemeAttrs;
        float mPivotX;
        float mPivotY;
        bool mPivotXRel;
        bool mPivotYRel;
        int mFrameDuration;
        int mFramesCount;
        AnimatedRotateState();
        AnimatedRotateState(const AnimatedRotateState& orig);
        AnimatedRotateDrawable* newDrawable()override;
        Drawable* newDrawable(Resources* res)override;
    };
    Runnable mNextFrame;
    float mCurrentDegrees;
    float mIncrement;
    bool mRunning;
    void updateLocalState();
    std::shared_ptr<AnimatedRotateState>mState;
    AnimatedRotateDrawable(std::shared_ptr<AnimatedRotateState> state, Resources* res);
    void updateStateFromTypedArray(const TypedArray& a);
protected:
    std::shared_ptr<DrawableWrapperState> mutateConstantState()override;
public:
    AnimatedRotateDrawable();
    ~AnimatedRotateDrawable()override;
    float getPivotX()const;
    float getPivotY()const;
    void setPivotX(float pivotX);
    void setPivotY(float pivotX);

    bool isPivotXRelative()const;
    void setPivotXRelative(bool relative);
    bool isPivotYRelative()const;
    void setPivotYRelative(bool relative);

    void setFramesCount(int framesCount);
    void setFramesDuration(int framesDuration);
    void applyTheme(const Resources::Theme& t)override;
    bool setVisible(bool visible, bool restart)override;
    void start()override;
    void stop()override;
    bool isRunning()override;
    void nextFrame();
    void draw(Canvas& canvas)override;
    void inflate(Resources& r,XmlPullParser&,const AttributeSet&atts,const Resources::Theme* theme)override;
};

}
#endif
