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
#ifndef __PROPERTY_VALUES_HOLDER_H__
#define __PROPERTY_VALUES_HOLDER_H__
#include <core/cdroidefs.h>

#include <string>
#include <functional>
#include <vector>
#include <cmath>
#include <iostream>
#include <core/color.h>
#include <unordered_map>
#include <animation/property.h>
#include <animation/keyframeset.h>   // Keyframes storage (AOSP mKeyframes)
#include <core/path.h>
#include <drawable/pathparser.h>
//reference:
//http://androidxref.com/9.0.0_r3/xref/frameworks/base/libs/hwui/PropertyValuesHolder.h
namespace cdroid{

// AOSP TypeEvaluator — canonical definition lives in keyframes.h (TypeEvaluatorFn).
using TypeEvaluator = TypeEvaluatorFn;

class CDROID_PUBLIC_API PropertyValuesHolder{
public:
    friend class ValueAnimator;
    using PropertySetter = std::function<void(void*target,const std::string&prop,AnimateValue&v)>;
    /* By-name resolution (AOSP resolves through the per-Class reflection cache,
     * PVH.java:102 — keyed on the TARGET's runtime class). The resolver receives
     * the animation target; the default slot virtual-dispatches the target's
     * getProperty(). Non-View target families inject their own before setup. */
    using PropertyResolver = std::function<const Property*(void* target, const std::string&)>;
    using PropertyGetter = std::function<AnimateValue(void*target,const std::string&prop)>;
    using OnPropertyChangedListener = std::function<void(const std::string&,void*target,float)>;
    class PropertyValues {
    public:
        int type;
        std::string propertyName;
        AnimateValue startValue;//It seems only used for PathParser::PathData
        AnimateValue endValue;//
        using DataSource = std::function<AnimateValue(float fraction)>;
        DataSource dataSource;
    };
    static AnimateValue& ArgbEvaluator(float fraction,AnimateValue& out,const AnimateValue&from,const AnimateValue&to);
    static AnimateValue& PathDataEvaluator(float fraction,AnimateValue& out,const AnimateValue&from,const AnimateValue&to);
    // AOSP LayoutTransition reads pvh.mKeyframes (package-private); the C++
    // equivalent needs an accessor.
    Keyframes*getKeyframes()const{return mKeyframes;}
protected:
    int mValueType;
    std::string mPropertyName;
    const Property*mProperty;
    PropertyResolver mResolver;   // string-form property lookup (owner-class fromName)
    /* Name-form marker (AOSP keeps the name-form mProperty null forever and
     * re-resolves per target Class at every setup — PVH.java:809; the port's
     * resolved Property* rides in mProperty, so this flag keeps the holders
     * that must re-resolve distinguishable from typed-form holders, whose
     * Property* must never be overwritten). */
    bool mPropertyFromName = false;

public:
    /* Owner-class property resolver for the string form (AOSP PVH.java:102's
     * per-Class reflection cache analog — resolution keyed on the target).
     * View-family callers ride the default slot; other target owners pass
     * their own before setup. */
    void setPropertyResolver(const PropertyResolver& resolver) { mResolver = resolver; }
    OnPropertyChangedListener mOnPropertyChangedListener;
    PropertyGetter mGetter;
    PropertySetter mSetter;
    TypeEvaluator mEvaluator;
    // AOSP mKeyframes: the value storage. Owns the set; cloned on copy.
    Keyframes*mKeyframes;
    AnimateValue mAnimateValue;
    void setupValue(void*target,int);
    void init();
    static AnimateValue& evaluator(float fraction,AnimateValue&out,const AnimateValue& from,const AnimateValue& to);
    void calculateValue(float fraction);
public:
    PropertyValuesHolder();
    PropertyValuesHolder(const PropertyValuesHolder&);
    virtual ~PropertyValuesHolder();
    PropertyValuesHolder(const Property*prop);
    PropertyValuesHolder(const std::string&name);
    void setPropertyName(const std::string& propertyName);
    const std::string getPropertyName()const;
    void setProperty(const Property*p);
    const Property*getProperty()const;
    int getValueType()const;
    void setPropertyChangedListener(const OnPropertyChangedListener&);

    void setValues(const std::vector<int>&values);
    void setValues(const std::vector<float>&values);
    void setValues(const std::vector<PathParser::PathData>&values);
    // AOSP setObjectValues (PVH.java:662): generic object values; the
    // evaluator (if any) is handed to the keyframes right away.
    void setObjectValues(const std::vector<AnimateValue>&values);
    void getPropertyValues(PropertyValues&values);
    const AnimateValue& getAnimatedValue()const;

    void setEvaluator(TypeEvaluator evaluator);
    void setAnimatedValue(void*target);
    void setupStartValue(void*target);
    void setupEndValue(void*target);
    void setupSetterAndGetter(void*target);

    static PropertyValuesHolder*ofInt(const std::string&name,const std::vector<int>&);
    static PropertyValuesHolder*ofInt(const Property*,const std::vector<int>&);
    static PropertyValuesHolder*ofFloat(const std::string&name,const std::vector<float>&);
    static PropertyValuesHolder*ofFloat(const Property*prop,const std::vector<float>&);
    // AOSP ofKeyframes: build straight from parsed Keyframes (XML <keyframe>).
    static PropertyValuesHolder*ofKeyframes(const std::string&name,const std::vector<Keyframe*>&);
    static PropertyValuesHolder*ofKeyframes(const Property*prop,const std::vector<Keyframe*>&);
    // AOSP ofKeyframes(propertyName/property, Keyframes): adopts a ready-made
    // Keyframes object (e.g. a PathKeyframes coordinate projection) as the
    // storage — the caller must not delete it afterwards.
    static PropertyValuesHolder*ofKeyframes(const std::string&name,Keyframes*keyframes);
    static PropertyValuesHolder*ofKeyframes(const Property*prop,Keyframes*keyframes);
    static PropertyValuesHolder*ofObject(const std::string&propertyName,const std::vector<void*>&);
    static PropertyValuesHolder*ofObject(const Property*prop,const std::vector<PathParser::PathData>&);
    static PropertyValuesHolder*ofObject(const std::string&propertyName,const std::vector<PathParser::PathData>&);
    // Generic ofObject for AnimateValue-typed properties (Rect/PointF/...) with a caller-supplied evaluator.
    static PropertyValuesHolder*ofObject(const Property*prop,TypeEvaluator evaluator,const std::vector<AnimateValue>&values);
    // AOSP ofObject(propertyName, evaluator, values) (PVH.java:403): the null
    // evaluator arrives later through setEvaluator (ValueAnimator.setEvaluator).
    static PropertyValuesHolder*ofObject(const std::string&propertyName,TypeEvaluator evaluator,const std::vector<AnimateValue>&values);
    // Drives a PointF-typed property along a Path (sampled to N points; PointFEvaluator in between).
    static PropertyValuesHolder*ofPointF(const Property*prop,const Cairo::RefPtr<cdroid::Path>& path);
};

typedef PropertyValuesHolder  IntPropertyValuesHolder;
typedef PropertyValuesHolder  FloatPropertyValuesHolder;

}//endof namespace
#endif/*__PROPERTY_VALUES_HOLDER_H__*/
