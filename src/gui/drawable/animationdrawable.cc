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
#include <core/cdroidefs.h>   // CDROID_PUBLIC_API (internal_R.h is this TU's first cdroid header)
#include <widget/internal_R.h>
#include <drawable/animationdrawable.h>
#include <core/systemclock.h>
#include <content/typedarray.h>
#include <core/cdroidefs.h>   // CDROID_PUBLIC_API (framework_styleable.h is this TU's first cdroid header)
#include <widget/framework_styleable.h>
#include <stdexcept>
#include <porting/cdlog.h>
namespace cdroid{
using namespace cdroid::internal;
#pragma GCC push_options
#pragma GCC optimize("O0")
AnimationDrawable::AnimationDrawable():AnimationDrawable(nullptr, nullptr){
}

AnimationDrawable::AnimationDrawable(std::shared_ptr<AnimationDrawable::AnimationState>state, Resources* res){
    std::shared_ptr<AnimationState>as =std::make_shared<AnimationState>(state.get(),this,res);
    setConstantState(as);
    mRunning  = false;
    mCurFrame = 0;
    mMutated  = false;
    mAnimating= false;
    if(state) setFrame(0,true,false);
    mRunnable = std::bind(&AnimationDrawable::run,this);
}

AnimationDrawable::~AnimationDrawable(){
    mRunnable = nullptr;
}

void AnimationDrawable::setConstantState(std::shared_ptr<DrawableContainerState>state){
    DrawableContainer::setConstantState(state);
    mAnimationState = std::dynamic_pointer_cast<AnimationState>(state);
}

bool AnimationDrawable::setVisible(bool visible,bool restart){
    const bool changed = DrawableContainer::setVisible(visible,restart);
    if(visible){
        if(restart||changed){
            const bool startFromZero = restart ||(!mRunning&&!mAnimationState->mOneShot)||
                (mCurFrame >= mAnimationState->getChildCount() );
            setFrame((startFromZero?0:mCurFrame),true,mAnimating);     
        }
    }else{
         unscheduleSelf(mRunnable);
    }
    return changed;
}

void AnimationDrawable::start(){
    mAnimating = true;
    if(!isRunning())
        setFrame(0,false,(mAnimationState->getChildCount()>1)||!mAnimationState->mOneShot);
}

void AnimationDrawable::stop(){
    mAnimating = false;
    if(isRunning()){
        mCurFrame = 0 ;
        unscheduleSelf(mRunnable);
    }
}

bool AnimationDrawable::isRunning(){
    return mRunning;
}

void AnimationDrawable::run(){
    nextFrame(false);
}

void AnimationDrawable::unscheduleSelf(const Runnable&what){
    mRunning = false;
    DrawableContainer::unscheduleSelf(what);
}

int AnimationDrawable::getNumberOfFrames()const{
    return mAnimationState->getChildCount();
}

Drawable* AnimationDrawable::getFrame(int index)const{
    /*AOSP backs the frames with an ArrayList — getFrame(-1)/getFrame(n) throws
      ArrayIndexOutOfBoundsException straight from ArrayList.get. The explicit
      check is the C++ equivalent (tests expect std::out_of_range).*/
    if (index < 0 || index >= mAnimationState->getChildCount()) {
        throw std::out_of_range("getFrame index out of bounds");
    }
    return mAnimationState->getChild(index);
}

int64_t AnimationDrawable::getDuration(int i)const{
    return mAnimationState->mDurations[i];
}

int64_t AnimationDrawable::getTotalDuration()const{
    return mAnimationState->getTotalDuration();
}

bool AnimationDrawable::isOneShot()const{
    return mAnimationState->mOneShot;
}

void AnimationDrawable::setOneShot(bool oneShot){
    mAnimationState->mOneShot = oneShot;
}

void AnimationDrawable::addFrame(Drawable*frame,int duration){
    mAnimationState->addFrame(frame,duration);
    if(!mRunning) setFrame(0,true,false);
}

void AnimationDrawable::nextFrame(bool unschedule){
    int nextFrame = mCurFrame + 1;
    const int numFrames = mAnimationState->getChildCount();
    const bool isLastFrame = mAnimationState->mOneShot && (nextFrame >= numFrames-1);
    if(!mAnimationState->mOneShot && (nextFrame >= numFrames) )
        nextFrame = 0;
    setFrame(nextFrame,unschedule,!isLastFrame);
}

void AnimationDrawable::setFrame(int frame,bool unschedule,bool animate){
    if(frame >= mAnimationState->getChildCount())
        return;
    mAnimating= animate;
    mCurFrame = frame;
    selectDrawable(frame);

    if(unschedule||animate)
        unscheduleSelf(mRunnable);
    if(animate){
        mCurFrame = frame;
        mRunning = true;
        scheduleSelf(mRunnable,SystemClock::uptimeMillis()+mAnimationState->mDurations[frame]);
    }
}

AnimationDrawable* AnimationDrawable::mutate(){
    if(!mMutated && DrawableContainer::mutate()==this){
        mAnimationState->mutate();
        mMutated = true; 
    }
    return this;
}

std::shared_ptr<DrawableContainer::DrawableContainerState> AnimationDrawable::cloneConstantState(){
    return std::make_shared<AnimationState>(mAnimationState.get(),this,nullptr);
}

void AnimationDrawable::clearMutated(){
    DrawableContainer::clearMutated();
    mMutated = false;
}

void AnimationDrawable::inflate(Resources& r,XmlPullParser& parser,const AttributeSet& atts, const Resources::Theme* theme){
    auto ta = obtainAttributes(r, theme, atts, R::styleable::AnimationDrawable);
    DrawableContainer::inflateWithAttributes(parser,atts);
    if (ta) updateStateFromTypedArray(*ta);

    //updateDensity();
    inflateChildElements(r,parser,atts,theme);
    setFrame(0,true,false);
}

void AnimationDrawable::updateStateFromTypedArray(const TypedArray& a){
    auto state = mAnimationState;
    state->mVariablePadding = a.getBoolean(R::styleable::AnimationDrawable_variablePadding, state->mVariablePadding);
    state->mOneShot = a.getBoolean(R::styleable::AnimationDrawable_oneshot, state->mOneShot);
}

void AnimationDrawable::inflateChildElements(Resources& r,XmlPullParser& parser,const AttributeSet& atts,const Resources::Theme* theme){
    int type,depth;
    const int innerDepth = parser.getDepth()+1;
    while ((type=parser.next()) != XmlPullParser::END_DOCUMENT
            && ((depth=parser.getDepth()) >= innerDepth || type != XmlPullParser::END_TAG)) {
        if (type != XmlPullParser::START_TAG) {
            continue;
        }

        if ((depth > innerDepth) || parser.getName().compare("item")) {
            continue;
        }
        // AOSP obtains R.styleable.AnimationDrawableItem per <item>.
        auto ta = obtainAttributes(r, theme, atts, R::styleable::AnimationDrawableItem);
        const int duration = ta->getInt(R::styleable::AnimationDrawableItem_duration, -1);
        if (duration < 0) {
            throw std::logic_error(parser.getPositionDescription()+": <item> tag requires a 'duration' attribute");
        }

        Drawable* dr = ta->getDrawable(R::styleable::AnimationDrawableItem_drawable);

        if (dr == nullptr) {
            while ((type=parser.next()) == XmlPullParser::TEXT) {
                // Empty
            }
            if (type != XmlPullParser::START_TAG) {
                throw std::logic_error(parser.getPositionDescription()+
                        ": <item> tag requires a 'drawable' attribute or child tag"
                        " defining a drawable");
            }
            dr = Drawable::createFromXmlInner(r,parser, atts, theme);
        }

        mAnimationState->addFrame(dr, duration);
        // DELIBERATE divergence from AOSP (which relies on addChild routing
        // the frame callback to the container): CDROID's
        // DrawableContainer::scheduleDrawable only forwards while
        // &who == mCurrDrawable and its own mCallback is wired, which is not
        // guaranteed mid frame-advance — routing frames straight to the
        // VIEW-side callback is what actually keeps the frame runnable
        // scheduled here. Doing it "faithfully" froze the barberpole (and the
        // host ProgressBar's postInvalidateOnAnimation loop) after a while.
        if (dr != nullptr) {
            dr->setCallback(mCallback);
        }
    }
}

////////////////////////////////////////////////////////////////////////////////////////////
AnimationDrawable::AnimationState::AnimationState(const AnimationState*orig,AnimationDrawable*owner,Resources*res)
    :DrawableContainer::DrawableContainerState(orig,owner,res){
    if(orig){
        mDurations= orig->mDurations;
        mOneShot  = orig->mOneShot;
    }else{
        mOneShot = false;
    }
}

void AnimationDrawable::AnimationState::mutate(){
    // AOSP super.mutate() mutates every child; see StateListState::mutate().
    DrawableContainerState::mutate();
}

AnimationDrawable*AnimationDrawable::AnimationState::newDrawable(){
    return new AnimationDrawable(std::dynamic_pointer_cast<AnimationState>(shared_from_this()), nullptr);
}

Drawable*AnimationDrawable::AnimationState::newDrawable(Resources* res){
    return new AnimationDrawable(std::dynamic_pointer_cast<AnimationState>(shared_from_this()), res);
}

void AnimationDrawable::AnimationState::addFrame(Drawable*dr,int dur){
    const int pos = DrawableContainer::DrawableContainerState::addChild(dr);
    if( mDurations.size() < getChildCount())
       mDurations.resize(getChildCount());
    mDurations[pos] = dur;
}

int64_t AnimationDrawable::AnimationState::getTotalDuration()const{
    int64_t total = 0;
    for (int dur : mDurations) {
        total += dur;
    }
    return total;
}

#pragma GCC pop_options

// DrawableInflater class-name registry (see drawable.h).
REGISTER_DRAWABLE(AnimationDrawable, "animation-list")

}

