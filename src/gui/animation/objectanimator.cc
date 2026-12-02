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
#include <stdarg.h>
#include <porting/cdlog.h>
#include <animation/objectanimator.h>
#include <animation/pathkeyframes.h>   // Path X/Y projections for ofFloat(x, y, path)

namespace cdroid{

ObjectAnimator::ObjectAnimator():ValueAnimator(){
    mTarget = nullptr;
    mProperty = nullptr;
    mAutoCancel = false;
}

ObjectAnimator::ObjectAnimator(const ObjectAnimator&anim):ValueAnimator(anim){
    mTarget = anim.mTarget;
    mProperty = anim.mProperty;
    mAutoCancel = anim.mAutoCancel;
    /* AOSP clone chain (ObjectAnimator.java:986-990) shallow-copies every
     * field; the port's copy-ctor dropped mPropertyName, so a cloned
     * by-name animator lost its property name (getPropertyName fell back
     * to piecing the mValues names together). */
    mPropertyName = anim.mPropertyName;
}

ObjectAnimator::~ObjectAnimator(){
    /* mProperty is a borrowed const Property* (AOSP never deletes it — GC
     * there, caller/registry ownership here); the old '//delete mProperty;'
     * residue misled toward a double-free. */
}

ObjectAnimator::ObjectAnimator(void* target,const std::string& propertyName)
  :ObjectAnimator(){
    setTarget(target);
    setPropertyName(propertyName);
}

void ObjectAnimator::initAnimation(){
    if(!mInitialized){
        void* target = getTarget();
        if (target != nullptr) {
            for(auto value:mValues){
                /* AOSP initAnimation (java:877-890): ONLY
                 * setupSetterAndGetter — the start-value filling lives in
                 * the PVH fill loop (java:818-857) it calls. The extra
                 * setupStartValue was the audit-B11 compensation half that
                 * guarded XML values via the (now-retired) hasValue
                 * check; with the loop back where AOSP has it, start
                 * values fill through setupStartValues exactly as java
                 * does. */
                value->setupSetterAndGetter(target);
            }
        }
        ValueAnimator::initAnimation();
    }
}

ObjectAnimator&ObjectAnimator::setDuration(int64_t duration){
    ValueAnimator::setDuration(duration);
    return *this;
}

bool ObjectAnimator::isInitialized(){
    return mInitialized;
}

void ObjectAnimator::setTarget(void*target){
    const void*oldTarget = getTarget();
    if(oldTarget!=target){
        if(isStarted()){
            cancel();
        }
        mTarget = target;
        mInitialized=false;
    }
}

void* ObjectAnimator::getTarget(){
    return mTarget;
}

void ObjectAnimator::setPropertyName(const std::string& propertyName){
    if(mValuesMap.size()){
        PropertyValuesHolder* valuesHolder = mValues.at(0);
        const std::string oldName = valuesHolder->getPropertyName();
        valuesHolder->setPropertyName(propertyName);
        auto it2= mValuesMap.find(oldName);
        if(it2!=mValuesMap.end())
            mValuesMap.erase(it2);
        mValuesMap.insert({propertyName,valuesHolder});
    }
    mPropertyName= propertyName;
    mInitialized = false;
}

void ObjectAnimator::setProperty(const Property* property){
    if (!mValues.empty()) {
        PropertyValuesHolder* valuesHolder = mValues[0];
        const std::string oldName = valuesHolder->getPropertyName();
        valuesHolder->setProperty(property);
        auto it = mValuesMap.find(oldName);
        if(it != mValuesMap.end()){
            mValuesMap.erase(it);
        }
        mValuesMap.insert(std::unordered_map<std::string,PropertyValuesHolder*>::value_type(mPropertyName,valuesHolder));
    }
    if (mProperty != nullptr) {
        mPropertyName = property->getName();
    }
    mProperty = property;
    // New property/values/target should cause re-initialization prior to starting
    mInitialized = false; 
}

const std::string ObjectAnimator::getPropertyName()const{
    std::string propertyName;
    if(!mPropertyName.empty())
        return mPropertyName;
    else if(mProperty){
        return mProperty->getName();
    }else if(mValues.size()){
        for(auto v:mValues){
            if(!propertyName.empty())
               propertyName+=",";
            propertyName+=v->getPropertyName();
        }
    }
    return propertyName;
}

void ObjectAnimator::setIntValues(const std::vector<int>&values){
    if (mValues.size() == 0) {
        // No values yet - this animator is being constructed piecemeal. Init the values with
        // whatever the current propertyName is
        if (mProperty) {
            setValues({PropertyValuesHolder::ofInt(mProperty, values)});
        } else {
            setValues({PropertyValuesHolder::ofInt(mPropertyName, values)});
        }
    } else {
        ValueAnimator::setIntValues(values);
    }
}

void ObjectAnimator::setFloatValues(const std::vector<float>&values){
    if (mValues.size() == 0) {
        // No values yet - this animator is being constructed piecemeal. Init the values with
        // whatever the current propertyName is
        if (mProperty) {
            setValues({PropertyValuesHolder::ofFloat(mProperty, values)});
        } else {
            setValues({PropertyValuesHolder::ofFloat(mPropertyName, values)});
        }
    } else {
        ValueAnimator::setFloatValues(values);
    }
}

/* AOSP ObjectAnimator.java:785-795: piecemeal construction seeds the holder
 * from the current property/propertyName (evaluator still null here); with
 * holders present it defers to ValueAnimator.setObjectValues (java:596),
 * which hands the values to mValues[0]. Non-virtual per the base's note. */
void ObjectAnimator::setObjectValues(const std::vector<AnimateValue>&values){
    if (mValues.size() == 0) {
        if (mProperty) {
            setValues({PropertyValuesHolder::ofObject(mProperty, (TypeEvaluator) nullptr, values)});
        } else {
            setValues({PropertyValuesHolder::ofObject(mPropertyName, (TypeEvaluator) nullptr, values)});
        }
    } else {
        ValueAnimator::setObjectValues(values);
    }
}

void ObjectAnimator::setAutoCancel(bool cancel){
    mAutoCancel = cancel;
}

bool ObjectAnimator::hasSameTargetAndProperties(const Animator*anim){
    if (dynamic_cast<const ObjectAnimator*>(anim)) {
        std::vector<PropertyValuesHolder*>&theirValues = ((ObjectAnimator*) anim)->getValues();
        if (((ObjectAnimator*) anim)->getTarget() == getTarget() && mValues.size() == theirValues.size()) {
            for (int i = 0; i < mValues.size(); ++i) {
                PropertyValuesHolder* pvhMine = mValues[i];
                PropertyValuesHolder* pvhTheirs = theirValues[i];
                if (pvhMine->getPropertyName().empty() ||
                    pvhMine->getPropertyName()!=pvhTheirs->getPropertyName()) {
                    return false;
                }
            }
            return true;
        }
    }
    return false;
}

void ObjectAnimator::start(){
    AnimationHandler::getInstance().autoCancelBasedOn(this);
    ValueAnimator::start();
}

bool ObjectAnimator::shouldAutoCancel(const AnimationHandler::AnimationFrameCallback*anim){
    if (anim == nullptr) {
        return false;
    }

    if (dynamic_cast<const ObjectAnimator*>(anim)) {
         ObjectAnimator* objAnim = (ObjectAnimator*) anim;
         if (objAnim->mAutoCancel && hasSameTargetAndProperties(objAnim)) {
             return true;
         }
    }
    return false;    
}

void ObjectAnimator::setupStartValues() {
    initAnimation();

    void* target = getTarget();
    if (target != nullptr) {
        size_t numValues = mValues.size();
        for (size_t i = 0; i < numValues; ++i) {
            mValues[i]->setupStartValue(target);
        }
    }
}

void ObjectAnimator::setupEndValues() {
    initAnimation();
    void* target = getTarget();
    if (target != nullptr) {
        size_t numValues = mValues.size();
        for (size_t i = 0; i < numValues; ++i) {
            mValues[i]->setupEndValue(target);
        }
    }
}

void ObjectAnimator::animateValue(float fraction){
    /* AOSP ObjectAnimator.java:972-979: take the target, super.animateValue,
     * then per-holder setAnimatedValue — no guard between. The old block here
     * (mTarget != nullptr && target == nullptr) was always-false: target IS
     * mTarget (getTarget()); audit residue from b68c22c902. Removed. */
    void* target = getTarget();

    ValueAnimator::animateValue(fraction);
    size_t numValues = mValues.size();
    for (size_t i = 0; i < numValues; ++i) {
        mValues[i]->setAnimatedValue(target);
    }
}

ObjectAnimator*ObjectAnimator::clone()const{
    ObjectAnimator*anim = new ObjectAnimator(*this);
    return anim;
}

ObjectAnimator* ObjectAnimator::ofInt(void* target,const std::string& propertyName,const std::vector<int>&values){
    ObjectAnimator*anim = new ObjectAnimator(target,propertyName);
    anim->setIntValues(values);
    return anim;
}

ObjectAnimator* ObjectAnimator::ofFloat(void* target,const std::string& propertyName, const std::vector<float>&values){
    ObjectAnimator*anim = new ObjectAnimator(target,propertyName);
    anim->setFloatValues(values);
    return anim;
}

ObjectAnimator* ObjectAnimator::ofPropertyValuesHolder(void*target,const std::vector<PropertyValuesHolder*>&values){
    ObjectAnimator*anim = new ObjectAnimator();
    anim->setTarget(target);
    anim->setValues(values);
    return anim;
}

ObjectAnimator* ObjectAnimator::ofInt(void*target,const Property*prop,const std::vector<int>&values){
    ObjectAnimator*anim = new ObjectAnimator();
    anim->setTarget(target);
    anim->setProperty(prop);
    anim->setIntValues(values);
    return anim;
}

ObjectAnimator* ObjectAnimator::ofFloat(void*target,const Property*prop,const std::vector<float>&values){
    ObjectAnimator*anim = new ObjectAnimator();
    anim->setTarget(target);
    anim->setProperty(prop);
    anim->setFloatValues(values);
    return anim;
}

// ARGB must interpolate channels independently (ArgbEvaluator), not as a plain int.
ObjectAnimator* ObjectAnimator::ofArgb(void* target,const std::string& propertyName,const std::vector<int>&values){
    ObjectAnimator*anim = new ObjectAnimator(target,propertyName);
    anim->setIntValues(values);
    anim->setEvaluator(PropertyValuesHolder::ArgbEvaluator);
    return anim;
}

ObjectAnimator* ObjectAnimator::ofArgb(void*target,const Property*prop,const std::vector<int>&values){
    ObjectAnimator*anim = new ObjectAnimator();
    anim->setTarget(target);
    anim->setProperty(prop);
    anim->setIntValues(values);
    anim->setEvaluator(PropertyValuesHolder::ArgbEvaluator);
    return anim;
}

// Generic ofObject for AnimateValue-typed properties (Rect/PointF) with a caller-supplied evaluator.
ObjectAnimator* ObjectAnimator::ofObject(void*target,const Property*prop,TypeEvaluator evaluator,const std::vector<AnimateValue>&values){
    PropertyValuesHolder*pvh = PropertyValuesHolder::ofObject(prop,evaluator,values);
    return ofPropertyValuesHolder(target,{pvh});
}

// By-name: resolve through the target's class-scoped registry (virtual getProperty),
// then delegate to the by-property overload.
ObjectAnimator* ObjectAnimator::ofObject(void*target,const std::string&propertyName,TypeEvaluator evaluator,const std::vector<AnimateValue>&values){
    const Property*prop = Property::resolveFor(target, propertyName);
    return ofObject(target,prop,evaluator,values);
}

// Path-based: sample the Path into a PointF holder (evaluator unused; the Path is the interpolation).
ObjectAnimator* ObjectAnimator::ofObject(void*target,const Property*prop,TypeEvaluator /*evaluator*/,const cdroid::Path& path){
    PropertyValuesHolder*pvh = PropertyValuesHolder::ofPointF(prop, Cairo::RefPtr<cdroid::Path>(new cdroid::Path(path)));
    return ofPropertyValuesHolder(target,{pvh});
}

// AOSP ofFloat(target, x, y, path): PathKeyframes X/Y projections over the
// error-bounded Path::approximate sampling (the uniform N=32 scheme retired).
// The projections share ownership of the sampled parent (shared_ptr), same as
// the AnimatorInflater path route.
ObjectAnimator* ObjectAnimator::ofFloat(void*target,const Property*propX,const Property*propY,const Cairo::RefPtr<cdroid::Path>& path){
    auto keyframeSet = std::make_shared<PathKeyframes>(path);
    PropertyValuesHolder*pvhX = PropertyValuesHolder::ofKeyframes(propX,
            keyframeSet->createXFloatKeyframes());
    PropertyValuesHolder*pvhY = PropertyValuesHolder::ofKeyframes(propY,
            keyframeSet->createYFloatKeyframes());
    return ofPropertyValuesHolder(target,{pvhX, pvhY});
}

// Path-by-value: wrap into a RefPtr and delegate to the RefPtr overload.
ObjectAnimator* ObjectAnimator::ofFloat(void*target,const Property*propX,const Property*propY,const cdroid::Path& path){
    return ofFloat(target, propX, propY, Cairo::RefPtr<cdroid::Path>(new cdroid::Path(path)));
}

std::string ObjectAnimator::toString()const{
    std::string str =std::string("ObjectAnimator@")+std::to_string((long)this);
    str+=":"+mPropertyName;
    return str;
}

}
