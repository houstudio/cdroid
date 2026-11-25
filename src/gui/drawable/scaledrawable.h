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
#ifndef __SCALE_DRAWABLE_H__
#define __SCALE_DRAWABLE_H__
#include <core/cdroidefs.h>
#include <drawable/drawablewrapper.h>
namespace cdroid{

class CDROID_PUBLIC_API ScaleDrawable:public DrawableWrapper{
private:
    static constexpr int MAX_LEVEL = 10000;
private:
    class CDROID_PUBLIC_API ScaleState:public DrawableWrapperState{
    private:
        static constexpr float DO_NOT_SCALE = -1.f;
    public:
        // AOSP mThemeAttrs: ?attr ids captured at inflate, re-resolved by applyTheme.
        std::vector<int> mThemeAttrs;
        float mScaleWidth;
        float mScaleHeight;
        int mGravity;
        int mInitialLevel;
        bool mUseIntrinsicSizeAsMin;
        ScaleState();
        ScaleState(const ScaleState& orig);
        ScaleDrawable* newDrawable()override;
        Drawable* newDrawable(Resources* res)override;
    };
    std::shared_ptr<ScaleState>mState;
    ScaleDrawable(std::shared_ptr<ScaleState> state, Resources* res);
    void updateStateFromTypedArray(const TypedArray& a);
protected:
    void onBoundsChange(const Rect& bounds)override;
    bool onLevelChange(int level)override;
    std::shared_ptr<DrawableWrapperState> mutateConstantState()override;
public:
    ScaleDrawable();
    ScaleDrawable(Drawable* drawable, int gravity,float scaleWidth,float scaleHeight);
    std::shared_ptr<ConstantState>getConstantState()override;
    void draw(Canvas& canvas)override;
    int getOpacity()const override;
    int getGravity()const;
    void inflate(Resources&,XmlPullParser&,const AttributeSet&atts,const Resources::Theme* theme)override;
    bool canApplyTheme()override;
    void applyTheme(const Resources::Theme& t)override;
};

}
#endif

