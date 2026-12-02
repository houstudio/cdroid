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
#include <drawable/drawables.h>
#include <animation/valueanimator.h>
#include <drawable/animationscalelistdrawable.h>
#include <core/cdroidefs.h>   // CDROID_PUBLIC_API (framework_styleable.h is this TU's first cdroid header)
#include <widget/framework_styleable.h>
namespace cdroid{
using namespace cdroid::internal;
AnimationScaleListDrawable::AnimationScaleListDrawable():AnimationScaleListDrawable(nullptr){
}

AnimationScaleListDrawable::AnimationScaleListDrawable(std::shared_ptr<AnimationScaleListState> state) {
    // Every scale list drawable has its own constant state.
    auto newState = std::make_shared<AnimationScaleListState>(state.get(), this, nullptr);
    setConstantState(newState);
    onStateChange(getState());
}

// AOSP AnimationScaleListDrawable.applyTheme: only the super dispatch and a
// state re-selection (scale-dependent child may have changed via theming).
void AnimationScaleListDrawable::applyTheme(const Resources::Theme& t) {
    DrawableContainer::applyTheme(t);
    onStateChange(getState());
}

bool AnimationScaleListDrawable::canApplyTheme() {
    return (mAnimationScaleListState && mAnimationScaleListState->canApplyTheme())
            || DrawableContainer::canApplyTheme();
}

/**
 * Set the current drawable according to the animation scale. If scale is 0, then pick the
 * static drawable, otherwise, pick the animatable drawable.
 */
bool AnimationScaleListDrawable::onStateChange(const std::vector<int>& stateSet){
    const bool changed = DrawableContainer::onStateChange(stateSet);
    const int idx = mAnimationScaleListState->getCurrentDrawableIndexBasedOnScale();
    return selectDrawable(idx) || changed;
}


void AnimationScaleListDrawable::inflate(Resources& r, XmlPullParser& parser,const AttributeSet& attrs, const Resources::Theme* theme){
    (void)r;
    //updateDensity();
    inflateChildElements(r,parser, attrs, theme);
    onStateChange(getState());
}

/**
 * Inflates child elements from XML.
 */
void AnimationScaleListDrawable::inflateChildElements(Resources& r,XmlPullParser& parser,const AttributeSet& attrs,const Resources::Theme* theme){
    auto state = mAnimationScaleListState;
    int type, depth;
    const int innerDepth = parser.getDepth()+1;
    while ((type = parser.next()) != XmlPullParser::END_DOCUMENT
            && ((depth=parser.getDepth()) >= innerDepth || type != XmlPullParser::END_TAG)) {
        if (type != XmlPullParser::START_TAG) {
            continue;
        }

        if ((depth > innerDepth) || parser.getName().compare("item")) {
            continue;
        }

        // Either pick up the android:drawable attribute.
        auto ta = r.obtainStyledAttributes(&attrs, R::styleable::AnimationScaleListDrawableItem);
        Drawable* dr = ta->getDrawable(R::styleable::AnimationScaleListDrawableItem_drawable);

        // Or parse the child element under <item>.
        if (dr == nullptr) {
            while ((type = parser.next()) == XmlPullParser::TEXT) {
            }
            if (type != XmlPullParser::START_TAG) {
                throw std::logic_error(parser.getPositionDescription()+
                                ": <item> tag requires a 'drawable' attribute or "
                                "child tag defining a drawable");
            }
            dr = Drawable::createFromXmlInner(r,parser,attrs,theme);
        }
        state->addDrawable(dr);
    }
}

AnimationScaleListDrawable* AnimationScaleListDrawable::mutate(){
    if (!mMutated && DrawableContainer::mutate() == this) {
        mAnimationScaleListState->mutate();
        mMutated = true;
    }
    return this;
}

void AnimationScaleListDrawable::clearMutated(){
    DrawableContainer::clearMutated();
    mMutated = false;
}

void AnimationScaleListDrawable::start(){
    Drawable* dr = getCurrent();
    auto animatable = dynamic_cast<Animatable*>(dr);
    if(animatable!=nullptr){
        animatable->start();
    }
}

void AnimationScaleListDrawable::stop(){
    Drawable* dr = getCurrent();
    auto animatable = dynamic_cast<Animatable*>(dr);
    if(animatable!=nullptr){
        animatable->stop();
    }
}

bool AnimationScaleListDrawable::isRunning(){
    bool result = false;
    Drawable* dr = getCurrent();
    auto animatable = dynamic_cast<Animatable*>(dr);
    if(animatable!=nullptr){
        result = animatable->isRunning();
    }
    return result;
}

/*void AnimationScaleListDrawable::applyTheme(Theme theme) {
    DrawableContainer::applyTheme(theme);
    onStateChange(getState());
}*/

void AnimationScaleListDrawable::setConstantState(std::shared_ptr<DrawableContainerState> state){
    DrawableContainer::setConstantState(state);

    if (dynamic_cast<AnimationScaleListState*>(state.get())) {
        mAnimationScaleListState = std::dynamic_pointer_cast<AnimationScaleListState>(state);
    }
}

//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////

AnimationScaleListDrawable::AnimationScaleListState::AnimationScaleListState(const AnimationScaleListState* orig, AnimationScaleListDrawable* owner, Resources* res)
    :DrawableContainerState(orig, owner, res){

    if (orig != nullptr) {
        // Perform a shallow copy and rely on mutate() to deep-copy.
        mThemeAttrs = orig->mThemeAttrs;

        mStaticDrawableIndex = orig->mStaticDrawableIndex;
        mAnimatableDrawableIndex = orig->mAnimatableDrawableIndex;
    }

}

void AnimationScaleListDrawable::AnimationScaleListState::mutate() {
    // AOSP runs super.mutate() (mutates every child) before cloning mThemeAttrs.
    DrawableContainerState::mutate();
    // std::vector copies by value, matching AOSP's mThemeAttrs.clone().
}

/**
 * Add the drawable into the container.
 * This class only keep track one animatable drawable, and one static. If there are multiple
 * defined in the XML, then pick the last one.
 */
int AnimationScaleListDrawable::AnimationScaleListState::addDrawable(Drawable* drawable) {
    const int pos = addChild(drawable);
    if (dynamic_cast<Animatable*>(drawable)) {
        mAnimatableDrawableIndex = pos;
    } else {
        mStaticDrawableIndex = pos;
    }
    return pos;
}

AnimationScaleListDrawable* AnimationScaleListDrawable::AnimationScaleListState::newDrawable(){
    return new AnimationScaleListDrawable(std::dynamic_pointer_cast<AnimationScaleListState>(shared_from_this()));
}

// AOSP AnimationScaleListState.canApplyTheme.
bool AnimationScaleListDrawable::AnimationScaleListState::canApplyTheme() {
    return !mThemeAttrs.empty() || DrawableContainerState::canApplyTheme();
}

/*bool AnimationScaleListDrawable::AnimationScaleListState::canApplyTheme() {
    return mThemeAttrs != nullptr || DrawableContainerState::canApplyTheme();
}*/

int AnimationScaleListDrawable::AnimationScaleListState::getCurrentDrawableIndexBasedOnScale() {
    if (ValueAnimator::getDurationScale() == 0) {
        return mStaticDrawableIndex;
    }
    return mAnimatableDrawableIndex;
}


// DrawableInflater class-name registry (see drawable.h).
REGISTER_DRAWABLE(AnimationScaleListDrawable, "AnimationScaleListDrawable")
REGISTER_DRAWABLE(AnimationScaleListDrawable, "com.android.internal.graphics.drawable.AnimationScaleListDrawable")

}/*endof namespace*/


