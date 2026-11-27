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
#ifndef __EXTEND_ANIMATION_H__
#define __EXTEND_ANIMATION_H__
#include <core/cdroidefs.h>
#include <animation/animation.h>
#include <view/windowinsets.h>
namespace cdroid{
class CDROID_PUBLIC_API ExtendAnimation:public Animation {
private:
    int mFromLeftType = ABSOLUTE;
    int mFromTopType = ABSOLUTE;
    int mFromRightType = ABSOLUTE;
    int mFromBottomType = ABSOLUTE;

    int mToLeftType = ABSOLUTE;
    int mToTopType = ABSOLUTE;
    int mToRightType = ABSOLUTE;
    int mToBottomType = ABSOLUTE;

    float mFromLeftValue;
    float mFromTopValue;
    float mFromRightValue;
    float mFromBottomValue;

    float mToLeftValue;
    float mToTopValue;
    float mToRightValue;
    float mToBottomValue;
protected:
    Insets mFromInsets;
    Insets mToInsets;
protected:
    void applyTransformation(float it, Transformation& tr) override;
public:
    /**
     * Constructor used when an ExtendAnimation is loaded from a resource.
     *
     * @param context Application context to use
     * @param attrs Attribute set from which to read values
     */
    ExtendAnimation(Context* context,const AttributeSet& attrs);

    /**
     * Constructor to use when building an ExtendAnimation from code
     *
     * @param fromInsets the insets to animate from
     * @param toInsets the insets to animate to
     */
    ExtendAnimation(const Insets& fromInsets,const Insets& toInsets);

    ExtendAnimation(int fromL, int fromT, int fromR, int fromB, int toL, int toT, int toR, int toB);

    // AOSP's Animation.clone() is a Java shallow copy, so the Extend fields
    // ride along without any subclass override there. The port's base clone
    // copy-constructs Animation only — without this override the returned
    // object is sliced to the base and drops the insets/state, so any clone
    // path (layoutAnimation on an <extend> resource) silently loses the
    // extension. Covariant return; the default (compiler-generated) copy
    // constructor copies the full object.
    ExtendAnimation* clone() const override;

    bool willChangeTransformationMatrix() const override;

    int getExtensionEdges() const override;

    void initialize(int width, int height, int parentWidth, int parentHeight) override;
};
}/*endof namespace*/
#endif/*__EXTEND_ANIMATION_H__*/
