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
#ifndef __OBJECT_ANIMATOR_H__
#define __OBJECT_ANIMATOR_H__
#include <core/cdroidefs.h>

#include <animation/valueanimator.h>
#include <animation/animationhandler.h>
#include <core/path.h>   // cdroid::Path + Cairo::RefPtr for ofFloat(target, propX, propY, Path)
namespace cdroid{

class CDROID_PUBLIC_API ObjectAnimator:public ValueAnimator{
private:
    void* mTarget;
    /* mTargetClass removed (RC Wave 2 audit B10): 4d7b0965a threaded it
     * through setTarget/setup*, 7082e0aad reverted the PVH side and missed
     * this one — the declaration was the last reference in the tree. AOSP
     * ObjectAnimator.java:74-80 carries only mTarget/mPropertyName/
     * mProperty/mAutoCancel. */
    std::string mPropertyName;
    const Property* mProperty;
    bool mAutoCancel;
private:
    bool hasSameTargetAndProperties(const Animator*anim);
    ObjectAnimator(void* target,const std::string& propertyName);
protected:
    void initAnimation()override;
    bool isInitialized()override;
public:
    ObjectAnimator();
    ObjectAnimator(const ObjectAnimator&);
    ~ObjectAnimator()override;
    void setTarget(void*target)override;
    void*getTarget();
    ObjectAnimator&setDuration(int64_t dur)override;

    void setupStartValues()override;
    void setupEndValues()override;
    void animateValue(float fraction)override;

    void setPropertyName(const std::string&propertyName);
    void setProperty(const Property* property);
    const std::string getPropertyName()const;
    void setIntValues(const std::vector<int>&)override;
    void setFloatValues(const std::vector<float>&values)override;
    // AOSP ObjectAnimator.java:785 — piecemeal construction routes through the
    // property/propertyName ofObject; with holders present it defers to
    // ValueAnimator::setObjectValues. Non-virtual like the base's (see
    // ValueAnimator.h — the AnimateValue vtable-slot seam); statically typed
    // callers observe exactly what AOSP's override delivered.
    void setObjectValues(const std::vector<AnimateValue>&values);
    ObjectAnimator*clone()const override;
    void setAutoCancel(bool);
    bool shouldAutoCancel(const AnimationHandler::AnimationFrameCallback*anim);
    void start()override;

    static ObjectAnimator* ofInt(void* target,const std::string& propertyName, const std::vector<int>&);
    static ObjectAnimator* ofFloat(void* target,const std::string& propertyName,const std::vector<float>&);
    static ObjectAnimator* ofPropertyValuesHolder(void*target,const std::vector< PropertyValuesHolder*>&values);

    static ObjectAnimator* ofInt(void*target,const Property*prop,const std::vector<int>&);
    static ObjectAnimator* ofFloat(void*target,const Property*prop,const std::vector<float>&);
    static ObjectAnimator* ofArgb(void* target,const std::string& propertyName, const std::vector<int>&);
    static ObjectAnimator* ofArgb(void*target,const Property*prop,const std::vector<int>&);
    // Generic ofObject for AnimateValue-typed properties (Rect/PointF) with a caller-supplied evaluator.
    static ObjectAnimator* ofObject(void*target,const Property*prop,TypeEvaluator evaluator,const std::vector<AnimateValue>&values);
    // By-name variant: resolves the property via Property::fromName (used by ChangeClipBounds/
    // ChangeBounds: ObjectAnimator.ofObject(view,"clipBounds",RectEvaluator,start,end)).
    static ObjectAnimator* ofObject(void*target,const std::string&propertyName,TypeEvaluator evaluator,const std::vector<AnimateValue>&values);
    // Path-based ofObject: drives a PointF-typed property along a Path (evaluator ignored —
    // the Path supplies the interpolation points). Used by ChangeBounds POSITION/TOP_LEFT/...
    static ObjectAnimator* ofObject(void*target,const Property*prop,TypeEvaluator evaluator,const cdroid::Path& path);
    // Drives two float properties (e.g. translationX/translationY) along a Path simultaneously.
    static ObjectAnimator* ofFloat(void*target,const Property*propX,const Property*propY,const Cairo::RefPtr<cdroid::Path>& path);
    // Path-by-value variant (wraps to RefPtr); convenience for callers holding a Path value
    // (e.g. TranslationAnimationCreator builds a straight-line Path then animates translationX/Y).
    static ObjectAnimator* ofFloat(void*target,const Property*propX,const Property*propY,const cdroid::Path& path);
    std::string toString()const override;
};

}/*endof namespace*/
#endif/*__OBJECT_ANIMATOR_H__*/
