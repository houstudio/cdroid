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
#ifndef __CLIP_DRAWABLE_H__
#define __CLIP_DRAWABLE_H__
#include <core/cdroidefs.h>
#include <drawable/drawablewrapper.h>
namespace cdroid{

class CDROID_PUBLIC_API ClipDrawable:public DrawableWrapper{
private:
    static constexpr int MAX_LEVEL = 10000;
public:
    static constexpr int HORIZONTAL = 1;
    static constexpr int VERTICAL = 2;
private:
    class CDROID_PUBLIC_API ClipState:public DrawableWrapperState{
    public:
        // AOSP mThemeAttrs: ?attr ids captured at inflate, re-resolved by applyTheme.
        std::vector<int> mThemeAttrs;
        int mGravity;
        int mOrientation;
        ClipState();
        ClipState(const ClipState& state);
        ClipDrawable*newDrawable()override;
        Drawable*newDrawable(Resources* res)override;
    };
    std::shared_ptr<ClipState>mState;
    ClipDrawable(std::shared_ptr<ClipState>state,Resources*res);
    void updateStateFromTypedArray(const TypedArray& a);
protected:
    bool onLevelChange(int level)override;
    std::shared_ptr<DrawableWrapperState> mutateConstantState()override;
public:
    ClipDrawable();
    ClipDrawable(Drawable* drawable, int gravity,int orientation);
    int getOpacity()const override;
    int getGravity()const;
    int getOrientation()const;
    void draw(Canvas& canvas)override;
    void inflate(Resources& r, XmlPullParser&,const AttributeSet&,const Resources::Theme* theme)override;
    bool canApplyTheme()override;
    void applyTheme(const Resources::Theme& t)override;
};

}
#endif
