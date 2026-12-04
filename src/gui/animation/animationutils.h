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
#ifndef __ANIMATION_UTILS_H__
#define __ANIMATION_UTILS_H__
#include <core/cdroidefs.h>
#include <memory>
#include <map>
#include <utility>
#include <core/xmlpullparser.h>
#include <animation/animationset.h>
#include <animation/layoutanimationcontroller.h>
#include <content/resources.h>   // Resources::Theme (the @hide loadInterpolator face)
namespace cdroid{

class CDROID_PUBLIC_API AnimationUtils{
private:
    // Interpolator cache, keyed by resource id alone — the table is bounded by
    // the number of distinct interpolator resources (dozens), so it never
    // grows with theme/dialog churn. (The previous (id, theme-engine-address)
    // key re-cached the same resource under every dialog theme's new engine
    // address and never retired dead ones: PathInterpolator +612/h in soak.)
    // PREMISE, audited against android-12 and android-35 (neither caches
    // interpolators at all): interpolator XML reads only literal attributes
    // (factor/tension/cycles/pathData) — no ?attr theme references anywhere
    // in-tree, so an id-keyed entry is theme-independent. If a resource ever
    // introduces ?attr here, this keying serves cross-theme bleed and must be
    // reverted or folded into the interpolator-ownership rework.
    static std::map<int,std::shared_ptr<Interpolator>>mInterpolators;
    static Animation* createAnimationFromXml(Context* c, XmlPullParser& parser,AnimationSet* parent,const AttributeSet& attrs);
    static LayoutAnimationController* createLayoutAnimationFromXml(Context* c,XmlPullParser& parser,const AttributeSet& attrs);
    // AOSP createInterpolatorFromXml(Resources, Theme, parser) (java:452): the
    // interpolators' attribute reads are theme-driven.
    static std::shared_ptr<Interpolator> createInterpolatorFromXml(Resources* res,const Resources::Theme* theme,XmlPullParser& parser);
public:
    static int64_t currentAnimationTimeMillis();
    // AOSP @hide lockAnimationClock(long)/unlockAnimationClock()
    // (AnimationUtils.java:130/:153): pins currentAnimationTimeMillis() to the
    // frame's vsync time for the calling thread. Choreographer wraps its four
    // callback phases in this lock so everything observing animation time
    // during one frame agrees on it; tests use it for a deterministic
    // headless clock. Per-thread, NOT reference counted — any unlock frees
    // it for the thread; must pair or animations/scrolls/flings freeze.
    static void lockAnimationClock(int64_t vsyncMillis);
    // AOSP @FlaggedApi lockAnimationClock(long, long) (AnimationUtils.java:102):
    // the expected-presentation-time half rides the FrameTimeline, which
    // CDROID has not ported; with the flag unported (false) the stored value
    // is never read. Kept for parity with the two-arg call site shape.
    static void lockAnimationClock(int64_t vsyncMillis, int64_t expectedPresentationTimeNanos);
    static void unlockAnimationClock();
    // AOSP @FlaggedApi getExpectedPresentationTimeNanos/Millis
    // (AnimationUtils.java:185+). CDROID's flag plumbing (DeviceConfig) is
    // absent, so the flag resolves false and these fall back to the uptime
    // clock — exactly an unflagged AOSP build's behavior.
    static int64_t getExpectedPresentationTimeNanos();
    static int64_t getExpectedPresentationTimeMillis();
    static Animation* loadAnimation(Context* context,int id);
    static LayoutAnimationController* loadLayoutAnimation(Context* context,int id);
    static Animation* makeInAnimation(Context* c, bool fromLeft);
    static Animation* makeOutAnimation(Context* c, bool toRight);
    static Animation* makeInChildBottomAnimation(Context* c);
    // AOSP AnimationUtils.loadInterpolator(Context, @InterpolatorRes int): the
    // resource is opened by id (binary AXML via Resources.getXml); id 0 → null.
    // OWNERSHIP: like the XxxInterpolator::Instance constants, cached loads are
    // process-resident and must NOT be deleted by callers — animators store the
    // pointer as a borrow (ValueAnimator::setInterpolator does not own it).
    // Direct construction (new XxxInterpolator(...)) stays caller-owned.
    static Interpolator* loadInterpolator(Context*,int id);
    // AOSP @hide AnimationUtils.loadInterpolator(Resources, Theme, int): the
    // face AnimatorInflater's private chain calls. CDROID's interpolator loads
    // open the XML through the Context (reached from res via getContext()) —
    // the theme is not threaded into interpolator styling yet.
    static Interpolator* loadInterpolator(Resources* res,const Resources::Theme* theme,int id);

    static float lerp(float startValue, float endValue, float fraction) {
        return startValue + fraction * (endValue - startValue);
    }

    static int lerp(int startValue, int endValue, float fraction) {
        return startValue + std::round(fraction * (float)(endValue - startValue));
    }

    static float lerp(float outputMin, float outputMax, float inputMin, float inputMax, float value) {
        if (value <= inputMin) {
            return outputMin;
        } else {
            return value >= inputMax ? outputMax : lerp(outputMin, outputMax, (value - inputMin) / (inputMax - inputMin));
        }
    }
};

}//endof namespace

#endif/*__ANIMATION_UTILS_H__*/
