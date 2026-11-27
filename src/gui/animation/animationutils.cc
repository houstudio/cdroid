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
#include <animation/animationutils.h>
#include <animation/animations.h>
#include <core/cdroidefs.h>   // CDROID_PUBLIC_API (internal_R.h is this TU's first cdroid header)
#include <widget/internal_R.h>
#include <core/systemclock.h>
#include <porting/cdlog.h>

namespace cdroid{
using namespace cdroid::internal;

std::map<int,std::shared_ptr<Interpolator>>AnimationUtils::mInterpolators;

namespace {
// AOSP AnimationUtils.java:60-72: the ThreadLocal AnimationState. C++
// thread_local is the faithful equivalent — the lock is per-thread and not
// reference counted.
struct AnimationState {
    bool animationClockLocked = false;
    int64_t currentVsyncTimeMillis = 0;
    int64_t lastReportedTimeMillis = 0;
    int64_t expectedPresentationTimeNanos = 0;
};
thread_local AnimationState sAnimationState;
// AOSP Flags.expectedPresentationTimeReadOnly() (DeviceConfig, read once in
// the static initializer): the device-config plumbing is not ported, so the
// flag is a compile-time false.
constexpr bool sExpectedPresentationTimeFlagValue = false;
} // namespace

int64_t AnimationUtils::currentAnimationTimeMillis(){
    // AOSP AnimationUtils.java:170-179: while locked, time is frozen but must
    // never rewind (max with the last value reported on this thread).
    if (sAnimationState.animationClockLocked) {
        return std::max(sAnimationState.currentVsyncTimeMillis,
                sAnimationState.lastReportedTimeMillis);
    }
    sAnimationState.lastReportedTimeMillis = SystemClock::uptimeMillis();
    return sAnimationState.lastReportedTimeMillis;
}

void AnimationUtils::lockAnimationClock(int64_t vsyncMillis) {
    // AOSP AnimationUtils.java:130 (the b/307888459 compat overload).
    sAnimationState.animationClockLocked = true;
    sAnimationState.currentVsyncTimeMillis = vsyncMillis;
}

void AnimationUtils::lockAnimationClock(int64_t vsyncMillis,
        int64_t expectedPresentationTimeNanos) {
    // AOSP AnimationUtils.java:102. The flag is false, so the expected-time
    // slot is (faithfully) stored but never read back.
    sAnimationState.animationClockLocked = true;
    sAnimationState.currentVsyncTimeMillis = vsyncMillis;
    if (!sExpectedPresentationTimeFlagValue) {
        sAnimationState.expectedPresentationTimeNanos = expectedPresentationTimeNanos;
    }
}

void AnimationUtils::unlockAnimationClock() {
    sAnimationState.animationClockLocked = false;
}

int64_t AnimationUtils::getExpectedPresentationTimeNanos() {
    if (!sExpectedPresentationTimeFlagValue) {
        return SystemClock::uptimeMillis() * SystemClock::NANOS_PER_MS;
    }
    return sAnimationState.expectedPresentationTimeNanos;
}

int64_t AnimationUtils::getExpectedPresentationTimeMillis() {
    return getExpectedPresentationTimeNanos() / SystemClock::NANOS_PER_MS;
}


Animation* AnimationUtils::loadAnimation(Context* context,int id){
    auto parser = context->getResources().getXml(id);
    const AttributeSet& attrs = *parser;
    return createAnimationFromXml(context,*parser,nullptr,attrs);
}

Animation* AnimationUtils::createAnimationFromXml(Context* c, XmlPullParser& parser,AnimationSet* parent,const AttributeSet& attrs){
    // Make sure we are on a start tag.
    int type;
    Animation* anim = nullptr;
    const int depth = parser.getDepth();

    while (((type=parser.next()) != XmlPullParser::END_TAG || parser.getDepth() > depth)
           && (type != XmlPullParser::END_DOCUMENT) && (type!=XmlPullParser::BAD_DOCUMENT) ) {

        if (type != XmlPullParser::START_TAG) {
            continue;
        }
        std::string  name = parser.getName();
        if (name.compare("set")==0) {
            anim = new AnimationSet(c, attrs);
            createAnimationFromXml(c, parser, (AnimationSet*)anim, attrs);
        } else if (name.compare("alpha")==0) {
            anim = new AlphaAnimation(c, attrs);
        } else if (name.compare("scale")==0) {
            anim = new ScaleAnimation(c, attrs);
        }  else if (name.compare("rotate")==0) {
            anim = new RotateAnimation(c, attrs);
        }  else if (name.compare("translate")==0) {
            anim = new TranslateAnimation(c, attrs);
        } else if (name.compare("cliprect")==0) {
            anim = new ClipRectAnimation(c, attrs);
        } else if(name.compare("extend")==0){
            anim = new ExtendAnimation(c,attrs);
        } else {
            // AOSP throws InflateException here, so an unknown tag never
            // reaches addAnimation. The port logs instead of throwing; skip
            // the add too, else the stale `anim` from the previous round (or
            // a null on the first round) would be re-added to the set —
            // the previous pointer twice is a double-free in ~AnimationSet.
            LOGW("Unknown animation name:%s",name.c_str());
            continue;
        }
        if (parent != nullptr) {
            parent->addAnimation(anim);
        }
    }
    return anim;
}


LayoutAnimationController* AnimationUtils::loadLayoutAnimation(Context* context,int id){
    auto parser = context->getResources().getXml(id);
    const AttributeSet& attrs = *parser;
    return createLayoutAnimationFromXml(context,*parser,attrs);
}

LayoutAnimationController* AnimationUtils::createLayoutAnimationFromXml(Context* c,
        XmlPullParser& parser,const AttributeSet& attrs){
    int type;
    const int depth = parser.getDepth();
    LayoutAnimationController* controller = nullptr;
    while (((type = parser.next()) != XmlPullParser::END_TAG || parser.getDepth()>depth)
            && (type != XmlPullParser::END_DOCUMENT) && (type!=XmlPullParser::BAD_DOCUMENT) ) {

        if (type != XmlPullParser::START_TAG) {
            continue;
        }

        const std::string name = parser.getName();
        if (name.compare("layoutAnimation")==0) {
            controller = new LayoutAnimationController(c, attrs);
        } else if (name.compare("gridLayoutAnimation")==0) {
            controller = new GridLayoutAnimationController(c, attrs);
        } else {
            LOGE("Unknown layout animation name:%s ",name.c_str());
        }
    }

    return controller;
}

Animation* AnimationUtils::makeInAnimation(Context* c, bool fromLeft){
    Animation*a = loadAnimation(c, fromLeft ? (int)R::anim::slide_in_left : (int)R::anim::slide_in_right);
    a->setInterpolator(DecelerateInterpolator::Instance);
    a->setStartTime(currentAnimationTimeMillis());
    return a;
}

Animation* AnimationUtils::makeOutAnimation(Context* c, bool toRight){
    Animation*a = loadAnimation(c, toRight ? (int)R::anim::slide_out_right : (int)R::anim::slide_out_left);
    a->setInterpolator(AccelerateInterpolator::Instance);
    a->setStartTime(currentAnimationTimeMillis());
    return a;
}

Animation* AnimationUtils::makeInChildBottomAnimation(Context* c){
    Animation*a = loadAnimation(c, R::anim::slide_in_child_bottom);
    a->setInterpolator(AccelerateInterpolator::Instance);
    a->setStartTime(currentAnimationTimeMillis());
    return a;
}


Interpolator* AnimationUtils::loadInterpolator(Context*context,int id){
    if (id == 0) return nullptr;  // AOSP: 0 → null
    // AOSP java:413-416: open through the context's resources, style through
    // its theme. Cache key is the id alone (see the header for the audited
    // premise: interpolator XML reads only literal attributes, so an entry
    // is theme-independent and the table stays bounded).
    Resources& res = context->getResources();
    Resources::Theme theme = context->getTheme();
    auto it = mInterpolators.find(id);
    if (it != mInterpolators.end()) return it->second.get();
    auto parser = res.getXml(id);
    std::shared_ptr<Interpolator> interpolator = createInterpolatorFromXml(&res, &theme, *parser);
    if (interpolator) mInterpolators.emplace(id, interpolator);
    return interpolator.get();
}

// AOSP @hide loadInterpolator(Resources, Theme, int) (java:435-440).
Interpolator* AnimationUtils::loadInterpolator(Resources* res,const Resources::Theme* theme,int id){
    if (id == 0) return nullptr;  // AOSP: 0 → null
    auto it = mInterpolators.find(id);
    if (it != mInterpolators.end()) return it->second.get();
    auto parser = res->getXml(id);
    std::shared_ptr<Interpolator> interpolator = createInterpolatorFromXml(res, theme, *parser);
    if (interpolator) mInterpolators.emplace(id, interpolator);
    return interpolator.get();
}

std::shared_ptr<Interpolator> AnimationUtils::createInterpolatorFromXml(Resources* res,const Resources::Theme* theme,XmlPullParser&parser){
    int type;
    const int depth = parser.getDepth();
    std::shared_ptr<BaseInterpolator>interpolator;
    const AttributeSet& attrs = parser;
    while(((type = parser.next()) != XmlPullParser::END_TAG || parser.getDepth() > depth)
                && type != XmlPullParser::END_DOCUMENT){
        if (type != XmlPullParser::START_TAG) {
            continue;
        }

        const std::string name = parser.getName();
        if (0==name.compare("linearInterpolator")) {
            interpolator = std::make_shared<LinearInterpolator>();
        } else if (0==name.compare("accelerateInterpolator")) {
            interpolator = std::make_shared<AccelerateInterpolator>(res, theme, attrs);
        } else if (0==name.compare("decelerateInterpolator")) {
            interpolator = std::make_shared<DecelerateInterpolator>(res, theme, attrs);
        } else if (0==name.compare("accelerateDecelerateInterpolator")) {
            interpolator = std::make_shared<AccelerateDecelerateInterpolator>();
        } else if (0==name.compare("cycleInterpolator")) {
            interpolator = std::make_shared<CycleInterpolator>(res, theme, attrs);
        } else if (0==name.compare("anticipateInterpolator")) {
            interpolator = std::make_shared<AnticipateInterpolator>(res, theme, attrs);
        } else if (0==name.compare("overshootInterpolator")) {
            interpolator = std::make_shared<OvershootInterpolator>(res, theme, attrs);
        } else if (0==name.compare("anticipateOvershootInterpolator")) {
            interpolator = std::make_shared<AnticipateOvershootInterpolator>(res, theme, attrs);
        } else if (0==name.compare("bounceInterpolator")) {
            interpolator = std::make_shared<BounceInterpolator>();
        } else if (0==name.compare("pathInterpolator")) {
            interpolator = std::make_shared<PathInterpolator>(res, theme, attrs);
        } else {
            LOGE("Unknown interpolator name: %s",name.c_str());
        }
    }
    return interpolator;
}

}
