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
#include <core/context.h>
#include <widget/progressbar.h>
#include <content/numberformat.h>
#include <content/Locale.h>
#include <core/cdroidefs.h>   // CDROID_PUBLIC_API (framework_styleable.h is this TU's first cdroid header)
#include <widget/framework_styleable.h>
#include <view/accessibility/accessibilitymanager.h>
#include <animation/objectanimator.h>
#include <animation/animationutils.h>
#include <core/porterduff.h>
#include <utils/mathutils.h>
#include <porting/cdlog.h>

namespace cdroid {
using namespace cdroid::internal;

class ProgressTintInfo {
public:
    cdroid::RefPtr<ColorStateList> mIndeterminateTintList;
    cdroid::RefPtr<ColorStateList> mProgressTintList;
    cdroid::RefPtr<ColorStateList> mProgressBackgroundTintList;
    cdroid::RefPtr<ColorStateList> mSecondaryProgressTintList;

    /* AOSP android-36 BlendMode fields (ProgressBar.java:2416-2436): the port
     * has no BlendMode class, so each stores the blend ordinal as an int with
     * -1 == null (the widget-wide convention). This single stored mode is the
     * source for BOTH the PorterDuff and the BlendMode getter families — the
     * port's PorterDuff::Mode values are aligned with BlendMode::Mode over
     * their whole overlap (core/porterduff.h), so one ordinal serves both. */
    int mIndeterminateBlendMode;
    int mProgressBlendMode;
    int mProgressBackgroundBlendMode;
    int mSecondaryProgressBlendMode;

    int mHasIndeterminateTint:1;
    int mHasIndeterminateTintMode:1;

    int mHasProgressTint:1;
    int mHasProgressTintMode:1;

    int mHasProgressBackgroundTint:1;
    int mHasProgressBackgroundTintMode:1;

    int mHasSecondaryProgressTint:1;
    int mHasSecondaryProgressTintMode:1;
 public:
    ProgressTintInfo() {
        mIndeterminateBlendMode = mProgressBlendMode
            = mProgressBackgroundBlendMode = mSecondaryProgressBlendMode = -1;
        // AOSP TintInfo (ProgressBar.java:2416-2436): Java field defaults -
        // every has-flag defaults to false. A layout that sets only one tint
        // family leaves the rest at garbage, yet the ctor-tail
        // applyProgressTints()/applyIndeterminateTint() reads all of them.
        mHasIndeterminateTint = mHasIndeterminateTintMode
            = mHasProgressTint = mHasProgressTintMode
            = mHasProgressBackgroundTint = mHasProgressBackgroundTintMode
            = mHasSecondaryProgressTint = mHasSecondaryProgressTintMode = false;
    }
};

class RefreshData {
public:
    int progress;
    bool changed;
    bool fromUser;
    bool animate;
    RefreshData() {}
    RefreshData(int progress, bool fromUser, bool animate) {
        this->changed = true;
        this->progress= progress;
        this->fromUser= fromUser;
        this->animate = animate;
    }
};

DECLARE_WIDGET2(ProgressBar, "android.widget.ProgressBar");

ProgressBar::ProgressBar(Context*ctx)
    :ProgressBar(ctx,nullptr){
}

ProgressBar::ProgressBar(Context*ctx,const AttributeSet* attrs)
    :ProgressBar(ctx,attrs,cdroid::internal::R::attr::progressBarStyle) {
}

ProgressBar::ProgressBar(Context*ctx,const AttributeSet* pAttrs,int defStyleAttr)
    :View(ctx,pAttrs, defStyleAttr) {
    initProgressBar();
    // Phase 2: TypedArray (binary AXML typed resolution). ta=null → text XML fallback.
    auto ta = ctx->obtainStyledAttributes(pAttrs, R::styleable::ProgressBar, defStyleAttr);


    Drawable* progressDrawable = ta->getDrawable(R::styleable::ProgressBar_progressDrawable);
    if(progressDrawable) {
        if(needsTileify(progressDrawable))
            setProgressDrawableTiled(progressDrawable);
        else
            setProgressDrawable(progressDrawable);
    }

    Drawable* indeterminateDrawable = ta->getDrawable(R::styleable::ProgressBar_indeterminateDrawable);
    if(indeterminateDrawable) {
        if(needsTileify(indeterminateDrawable))
            setIndeterminateDrawableTiled(indeterminateDrawable);
        else
            setIndeterminateDrawable(indeterminateDrawable);
    }

    mDuration = ta->getInt(R::styleable::ProgressBar_indeterminateDuration,mDuration);
    mMinWidth = ta->getDimensionPixelSize(R::styleable::ProgressBar_minWidth, mMinWidth);
    mMaxWidth = ta->getDimensionPixelSize(R::styleable::ProgressBar_maxWidth, mMaxWidth);
    mMinHeight= ta->getDimensionPixelSize(R::styleable::ProgressBar_minHeight, mMinHeight);
    mMaxHeight= ta->getDimensionPixelSize(R::styleable::ProgressBar_maxHeight, mMaxHeight);
    mBehavior = ta->getInt(R::styleable::ProgressBar_indeterminateBehavior,mBehavior);

    mOnlyIndeterminate= (ta->getBoolean(R::styleable::ProgressBar_indeterminateOnly,mOnlyIndeterminate));
    mNoInvalidate = false;
    setIndeterminate(mOnlyIndeterminate|| (ta->getBoolean(R::styleable::ProgressBar_indeterminate,mIndeterminate)));

    mMirrorForRtl = ta->getBoolean(R::styleable::ProgressBar_mirrorForRtl,false);

    setMin(ta->getInt(R::styleable::ProgressBar_min,mMin));
    setMax(ta->getInt(R::styleable::ProgressBar_max,mMax));

    setProgress(ta->getInt(R::styleable::ProgressBar_progress,mProgress));
    setSecondaryProgress(ta->getInt(R::styleable::ProgressBar_secondaryProgress,mSecondaryProgress));

    if(ta->hasValue(R::styleable::ProgressBar_progressTintMode)) {
        if(mProgressTintInfo==nullptr)mProgressTintInfo=new ProgressTintInfo();
        mProgressTintInfo->mProgressBlendMode = ta->getInt(R::styleable::ProgressBar_progressTintMode, -1);
        mProgressTintInfo->mHasProgressTintMode=true;
    }

    if(ta->hasValue(R::styleable::ProgressBar_progressTint)) {
        if(mProgressTintInfo==nullptr)mProgressTintInfo=new ProgressTintInfo();
        mProgressTintInfo->mProgressTintList = ta->getColorStateList(R::styleable::ProgressBar_progressTint);
        mProgressTintInfo->mHasProgressTint=true;
    }

    if(ta->hasValue(R::styleable::ProgressBar_progressBackgroundTintMode)) {
        if(mProgressTintInfo==nullptr)mProgressTintInfo=new ProgressTintInfo();
        mProgressTintInfo->mProgressBackgroundBlendMode = ta->getInt(R::styleable::ProgressBar_progressBackgroundTintMode, -1);
        mProgressTintInfo->mHasProgressBackgroundTintMode=true;
    }

    if(ta->hasValue(R::styleable::ProgressBar_progressBackgroundTint)) {
        if(mProgressTintInfo==nullptr)mProgressTintInfo=new ProgressTintInfo();
        mProgressTintInfo->mProgressBackgroundTintList = ta->getColorStateList(R::styleable::ProgressBar_progressBackgroundTint);
        mProgressTintInfo->mHasProgressBackgroundTint=true;
    }

    if(ta->hasValue(R::styleable::ProgressBar_secondaryProgressTintMode)) {
        if(mProgressTintInfo==nullptr)mProgressTintInfo=new ProgressTintInfo();
        mProgressTintInfo->mSecondaryProgressBlendMode = ta->getInt(R::styleable::ProgressBar_secondaryProgressTintMode, -1);
        mProgressTintInfo->mHasSecondaryProgressTintMode=true;
    }

    if(ta->hasValue(R::styleable::ProgressBar_secondaryProgressTint)) {
        if(mProgressTintInfo==nullptr)mProgressTintInfo=new ProgressTintInfo();
        mProgressTintInfo->mSecondaryProgressTintList = ta->getColorStateList(R::styleable::ProgressBar_secondaryProgressTint);
        mProgressTintInfo->mHasSecondaryProgressTint=true;
    }

    if(ta->hasValue(R::styleable::ProgressBar_indeterminateTintMode)) {
        if(mProgressTintInfo==nullptr)mProgressTintInfo=new ProgressTintInfo();
        mProgressTintInfo->mIndeterminateBlendMode = ta->getInt(R::styleable::ProgressBar_indeterminateTintMode, -1);
        mProgressTintInfo->mHasIndeterminateTintMode=true;
    }

    if(ta->hasValue(R::styleable::ProgressBar_indeterminateTint)) {
        if(mProgressTintInfo==nullptr)mProgressTintInfo=new ProgressTintInfo();
        mProgressTintInfo->mIndeterminateTintList = ta->getColorStateList(R::styleable::ProgressBar_indeterminateTint);
        mProgressTintInfo->mHasIndeterminateTint=true;
    }
    applyProgressTints();
    applyIndeterminateTint();

// If not explicitly specified this view is important for accessibility.
    if (getImportantForAccessibility() == View::IMPORTANT_FOR_ACCESSIBILITY_AUTO) {
        setImportantForAccessibility(View::IMPORTANT_FOR_ACCESSIBILITY_YES);
    }

}

// AOSP 36:282-289: in AOSP this form owns the attr-resolution body
// (super(context, attrs, defStyleAttr, defStyleRes) + obtainStyledAttributes
// with both defaults); the port's 3-arg ctor above owns that body, so the
// 4-arg form delegates — defStyleRes rides the widget-wide seam (the 3-arg
// resolves through defStyleAttr only, like AutoCompleteTextView's).
ProgressBar::ProgressBar(Context*ctx,const AttributeSet* pAttrs,int defStyleAttr,int defStyleRes)
    :ProgressBar(ctx,pAttrs,defStyleAttr) {
    (void)defStyleRes;
}

ProgressBar::~ProgressBar() {
    delete mPercentFormat;
    if(mProgressDrawable)mProgressDrawable->setCallback(nullptr);
    if(mIndeterminateDrawable)mIndeterminateDrawable->setCallback(nullptr);
    //for(auto rd:mRefreshData)rd->recycle();
    for(int i=0; i<mRefreshData.size(); i++) {
        const int id = mRefreshData.keyAt(i);
        auto rd = mRefreshData.get(id);
        delete rd;
    }
    delete mProgressDrawable;
    delete mIndeterminateDrawable;
    // The lazily-newed tint bookkeeping (ctor XML arms and every
    // set*Tint*() first call) is ours — AOSP relies on GC; the port frees
    // it with the bar (vg definite 88B/bar, found by the tint-bar CTS
    // batch).
    delete mProgressTintInfo;
    delete mAnimation;
    delete mTransformation;
}

void ProgressBar::setMinWidth(int minWidth) {
    mMinWidth = minWidth;
    requestLayout();
}

int ProgressBar::getMinWidth() const {
    return mMinWidth;
}

void ProgressBar::setMaxWidth(int maxWidth) {
    mMaxWidth = maxWidth;
    requestLayout();
}

int ProgressBar::getMaxWidth() const {
    return mMaxWidth;
}

void ProgressBar::setMinHeight(int minHeight) {
    mMinHeight = minHeight;
    requestLayout();
}

int ProgressBar::getMinHeight() const {
    return mMinHeight;
}

void ProgressBar::setMaxHeight(int maxHeight) {
    mMaxHeight = maxHeight;
    requestLayout();
}

int ProgressBar::getMaxHeight() const {
    return mMaxHeight;
}

bool ProgressBar::needsTileify(Drawable* dr) {
    if (dynamic_cast<LayerDrawable*>(dr)) {
        LayerDrawable* orig = (LayerDrawable*) dr;
        const int N = orig->getNumberOfLayers();
        for (int i = 0; i < N; i++) {
            if (needsTileify(orig->getDrawable(i))) {
                return true;
            }
        }
        return false;
    }

    if (dynamic_cast<StateListDrawable*>(dr)) {
        StateListDrawable* in = (StateListDrawable*) dr;
        const int N = in->getStateCount();
        for (int i = 0; i < N; i++) {
            if (needsTileify(in->getStateDrawable(i))) {
                return true;
            }
        }
        return false;
    }

    // Animation-list frames are unwrapped bitmaps too (the classic barberpole
    // assets): descend into them so the style-declared indeterminate drawable
    // takes the tiled path straight from XML.
    if (dynamic_cast<AnimationDrawable*>(dr)) {
        AnimationDrawable* in = (AnimationDrawable*) dr;
        const int N = in->getNumberOfFrames();
        for (int i = 0; i < N; i++) {
            if (needsTileify(in->getFrame(i))) {
                return true;
            }
        }
        return false;
    }
    // If there's a bitmap that's not wrapped with a ClipDrawable or
    // ScaleDrawable, we'll need to wrap it and apply tiling.
    if (dynamic_cast<BitmapDrawable*>(dr)) {
        return true;
    }
    return false;
}

Drawable* ProgressBar::tileify(Drawable* drawable, bool clip) {
    // TODO: This is a terrible idea that potentially destroys any drawable
    // that extends any of these classes. We *really* need to remove this.

    // A layer/state entry may be null (e.g. an empty StateListDrawable slot); pass it through so
    // the rebuilt tree keeps a null layer — LayerDrawable tolerates null children, and the default
    // branch below would otherwise deref null.
    if (drawable == nullptr) return nullptr;

    drawable->setCallback(nullptr);
    unscheduleDrawable(*drawable);
    if (dynamic_cast<LayerDrawable*>(drawable)) {
        LayerDrawable* orig = (LayerDrawable*) drawable;
        const int N = orig->getNumberOfLayers();
        std::vector<Drawable*> outDrawables;

        for (int i = 0; i < N; i++) {
            const int id = orig->getId(i);
            Drawable*dr=tileify(orig->getDrawable(i),(id == R::id::progress || id == R::id::secondaryProgress));
            outDrawables.push_back(dr);
        }

        LayerDrawable* clone = new LayerDrawable(outDrawables);
        for (int i = 0; i < N; i++) {
            clone->setId(i, orig->getId(i));
            clone->setLayerGravity(i, orig->getLayerGravity(i));
            clone->setLayerWidth(i, orig->getLayerWidth(i));
            clone->setLayerHeight(i, orig->getLayerHeight(i));
            clone->setLayerInsetLeft(i, orig->getLayerInsetLeft(i));
            clone->setLayerInsetRight(i, orig->getLayerInsetRight(i));
            clone->setLayerInsetTop(i, orig->getLayerInsetTop(i));
            clone->setLayerInsetBottom(i, orig->getLayerInsetBottom(i));
            clone->setLayerInsetStart(i, orig->getLayerInsetStart(i));
            clone->setLayerInsetEnd(i, orig->getLayerInsetEnd(i));
        }
        return clone;
    }

    if (dynamic_cast<StateListDrawable*>(drawable)) {
        StateListDrawable* in = (StateListDrawable*) drawable;
        StateListDrawable* out = new StateListDrawable();
        const int N = in->getStateCount();
        for (int i = 0; i < N; i++) {
            out->addState(in->getStateSet(i), tileify(in->getStateDrawable(i), clip));
        }

        return out;
    }

    // Symmetric with the AnimationDrawable branch in needsTileify: rebuild the
    // animation over tiled frames (the classic barberpole assets).
    if (dynamic_cast<AnimationDrawable*>(drawable)) {
        AnimationDrawable* in = (AnimationDrawable*) drawable;
        AnimationDrawable* out = new AnimationDrawable();
        out->setOneShot(in->isOneShot());
        const int N = in->getNumberOfFrames();
        for (int i = 0; i < N; i++) {
            out->addFrame(tileify(in->getFrame(i), clip), in->getDuration(i));
        }
        return out;
    }

    if (dynamic_cast<BitmapDrawable*>(drawable)) {
        std::shared_ptr<Drawable::ConstantState> cs = drawable->getConstantState();
        BitmapDrawable* clone = (BitmapDrawable*) cs->newDrawable();
        clone->setTileModeXY(TileMode::REPEAT, TileMode::CLAMP);

        if (mSampleWidth <= 0) {
            mSampleWidth = clone->getIntrinsicWidth();
        }
        if (clip) {
            return new ClipDrawable(clone, Gravity::LEFT,ClipDrawable::HORIZONTAL);
        } else {
            return clone;
        }
    }
    // Untiled child (ShapeDrawable/GradientDrawable/...): clone it so the rebuilt tree owns its
    // own instances. The original drawable (handed in from Assets::getDrawable) is freed by the
    // caller (setProgressDrawableTiled); passing the same instance through would leave the
    // original and the rebuilt clone co-owning it, and freeing one would double-free.
    std::shared_ptr<Drawable::ConstantState> cs = drawable->getConstantState();
    if (cs) {
        Drawable* clone = cs->newDrawable();
        clone->setBounds(drawable->getBounds());
        clone->setLevel(drawable->getLevel());
        clone->setLayoutDirection(drawable->getLayoutDirection());
        return clone;
    }
    return drawable;
}

Drawable* ProgressBar::tileifyIndeterminate(Drawable* drawable) {
    if (dynamic_cast<AnimationDrawable*>(drawable)) {
        AnimationDrawable* background = (AnimationDrawable*) drawable;
        const int N = background->getNumberOfFrames();
        AnimationDrawable* newBg = new AnimationDrawable();
        newBg->setOneShot(background->isOneShot());
        for (int i = 0; i < N; i++) {
            Drawable* frame = tileify(background->getFrame(i), true);
            frame->setLevel(10000);
            newBg->addFrame(frame, background->getDuration(i));
        }
        newBg->setLevel(10000);
        drawable = newBg;
    }
    return drawable;
}

class VISUAL_PROGRESS:public FloatProperty {
  public:
    VISUAL_PROGRESS():FloatProperty("visual_progress") {}
    void set(void*object,const AnimateValue&value)const override {
        float fv = GET_VARIANT(value,float);
        ((ProgressBar*)object)->setVisualProgress(R::id::progress, fv);
        ((ProgressBar*)object)->mVisualProgress = fv;
    }
    AnimateValue get(void*object)const override {
        return ((ProgressBar*)object)->mVisualProgress;
    }
};
static class VISUAL_PROGRESS VISUAL_PROGRESS;

void ProgressBar::initProgressBar() {
    mMin = 0;
    mMax = 100;
    mAttached= false;
    mProgress = 0;
    mSecondaryProgress = 0;
    mSampleWidth   = 0;
    mIndeterminate = false;
    mOnlyIndeterminate = false;
    mDuration = 4000;
    mProgressTintInfo= nullptr;
    mBehavior = AlphaAnimation::RESTART;
    mMinWidth  = 24;
    mMaxWidth  = 96;
    mMinHeight = 24;
    mMaxHeight = 96;
    mNoInvalidate = true;
    mCurrentDrawable = nullptr;
    mProgressDrawable= nullptr;
    mIndeterminateDrawable = nullptr;
    mLastProgressAnimator = nullptr;
    mAnimation= nullptr;
    mInterpolator  = nullptr;
    mTransformation= nullptr;
    mHasAnimation = false;
    mInDrawing    = false;
    mAggregatedIsVisible = false;
    mShouldStartAnimationDrawable = false;
    mRefreshIsPosted = false;
}

// android-36:1879-1931 — the two-setter clamp dance: each setter clamps
// against the other's current value once it has been initialized, and a
// range change that clamps mProgress refreshes the progress chain.
void ProgressBar::setMin(int min) {
    if (mMaxInitialized) {
        if (min > mMax) {
            min = mMax;
        }
    }
    mMinInitialized = true;
    if (mMaxInitialized && min != mMin) {
        mMin = min;
        postInvalidate();

        if (mProgress < min) {
            mProgress = min;
        }
        refreshProgress(R::id::progress, mProgress, false, false);
    } else {
        mMin = min;
    }
}

void ProgressBar::setMax(int max) {
    if (mMinInitialized) {
        if (max < mMin) {
            max = mMin;
        }
    }
    mMaxInitialized = true;
    if (mMinInitialized && max != mMax) {
        mMax = max;
        postInvalidate();

        if (mProgress > max) {
            mProgress = max;
        }
        refreshProgress(R::id::progress, mProgress, false, false);
    } else {
        mMax = max;
    }
}

void ProgressBar::setRange(int vmin,int vmax) {
    if( (mMin!=vmin)||(mMax!=vmax)) {
        mMin = vmin;
        mMax = vmax;
        invalidate(true);
    }
}

Drawable*ProgressBar::getCurrentDrawable()const {
    return mCurrentDrawable;
}

void ProgressBar::drawableStateChanged() {
    View::drawableStateChanged();
    updateDrawableState();
}

void ProgressBar::drawableHotspotChanged(float x, float y) {
    View::drawableHotspotChanged(x,y);
    if(mProgressDrawable)mProgressDrawable->setHotspot(x,y);
    if(mIndeterminateDrawable)mIndeterminateDrawable->setHotspot(x,y);
}

bool ProgressBar::verifyDrawable(Drawable* who)const {
    return (who == mProgressDrawable) || (who == mIndeterminateDrawable)|| View::verifyDrawable(who);
}

void ProgressBar::jumpDrawablesToCurrentState() {
    View::jumpDrawablesToCurrentState();
    if (mProgressDrawable) mProgressDrawable->jumpToCurrentState();
    if (mIndeterminateDrawable) mIndeterminateDrawable->jumpToCurrentState();
}

void ProgressBar::onResolveDrawables(int layoutDirection) {
    Drawable* d = mCurrentDrawable;
    if (d != nullptr) {
        d->setLayoutDirection(layoutDirection);
    }
    if (mIndeterminateDrawable != nullptr) {
        mIndeterminateDrawable->setLayoutDirection(layoutDirection);
    }
    if (mProgressDrawable != nullptr) {
        mProgressDrawable->setLayoutDirection(layoutDirection);
    }
}

void ProgressBar::onVisualProgressChanged(int id, float progress) {
    //Stub method
}

void ProgressBar::onAttachedToWindow() {
    View::onAttachedToWindow();
    if (mIndeterminate) {
        startAnimation();
    }
    for(int i=0; i< mRefreshData.size(); i++) {
        const int id =  mRefreshData.keyAt(i);
        auto rd= mRefreshData.get(id);
        doRefreshProgress(id, rd->progress, rd->fromUser, true, rd->animate);
    }
    mAttached = true;
}

void ProgressBar::onDetachedFromWindow() {
    if(mIndeterminate) {
        stopAnimation();
    }
    if(mRefreshProgressRunnable) {
        removeCallbacks(mRefreshProgressRunnable);
        mRefreshIsPosted = false;
    }
    if(mAccessibilityEventSender) {
        removeCallbacks(mAccessibilityEventSender);
    }
    View::onDetachedFromWindow();
    if(mCurrentDrawable)unscheduleDrawable(*mCurrentDrawable);
    if(mProgressDrawable)unscheduleDrawable(*mProgressDrawable);
    mAttached =false;
}

void ProgressBar::setVisualProgress(int id, float progress) {
    mVisualProgress = progress;
    Drawable* d = mCurrentDrawable;
    if (dynamic_cast<LayerDrawable*>(d)) {
        d = ((LayerDrawable*) d)->findDrawableByLayerId(id);
        if (d == nullptr) {
            // If we can't find the requested layer, fall back to setting
            // the level of the entire drawable. This will break if
            // progress is set on multiple elements, but the theme-default
            // drawable will always have all layer IDs present.
            d = mCurrentDrawable;
        }
    }
    if (d) d->setLevel((progress * MAX_LEVEL));
    else invalidate(true);
    onVisualProgressChanged(id, progress);
}

void ProgressBar::doRefreshProgress(int id, int progress, bool fromUser,bool callBackToApp, bool animate) {
    const int range = mMax - mMin;
    const float scale = range > 0 ? (float)(progress - mMin) / (float) range : 0;
    const bool isPrimary = id == R::id::progress;
    LOGV_IF(isPrimary,"setProgress %d->%d animate=%d",id,progress,animate);
    if (isPrimary && animate) {
        ObjectAnimator* animator = ObjectAnimator::ofFloat(this,&VISUAL_PROGRESS/*"visual_progress"*/, {scale});
        animator->setAutoCancel(true);
        animator->setDuration(PROGRESS_ANIM_DURATION);
        animator->setInterpolator(DecelerateInterpolator::Instance);
        AnimatorListenerAdapter animtorListener;
        animtorListener.onAnimationEnd=[this](Animator&anim,bool) {
            mLastProgressAnimator = nullptr;   // AOSP ProgressBar.java:1575
        };
        animator->addListener(animtorListener);
        animator->start();
        mLastProgressAnimator = animator;
    } else {
        if (isPrimary && mLastProgressAnimator) {   // AOSP java:1577-1583
            mLastProgressAnimator->cancel();
            mLastProgressAnimator = nullptr;        // sp drop frees after the cancel unwind
        }
        setVisualProgress(id, scale);
    }
    if (isPrimary && callBackToApp) {
        onProgressRefresh(scale, fromUser, progress);
    }
}

float ProgressBar::getPercent(int progress) const {
    const float maxProgress = getMax();
    const float minProgress = getMin();
    const float currentProgress = progress;
    const float diffProgress = maxProgress - minProgress;
    if (diffProgress <= 0.0f) {
        return 0.0f;
    }
    const float percent = (currentProgress - minProgress) / diffProgress;
    return std::max(0.0f, std::min(1.0f, percent));
}

std::string ProgressBar::formatStateDescription(int progress) const {
    // Cache the locale-appropriate NumberFormat.  Configuration locale is
    // guaranteed non-null, so the first time this is called we will always
    // get the appropriate NumberFormat, then never regenerate it unless the
    // locale changes on the fly. (The engine's DECIMAL type carries no
    // percent SIGN — the symbol slot is a number_data backlog.)
    const Locale curLocale = Locale::getDefault();
    if (mCachedLocaleTag != curLocale.toLanguageTag() || mPercentFormat == nullptr) {
        mCachedLocaleTag = curLocale.toLanguageTag();
        delete mPercentFormat;
        mPercentFormat = NumberFormat::getPercentInstance(curLocale).release();
    }
    return mPercentFormat->format(getPercent(progress));
}

void ProgressBar::setStateDescription(const std::string& stateDescription) {
    // Assume the previous custom state description is different from default state description.
    // Otherwise when the argument is null to restore the default state description, we will
    // send out a state description changed event even though the state description presented to
    // the user doesn't change. Since mStateDescription in View is private, we can't prevent
    // this event from sending out.
    View::setStateDescription(stateDescription);
}

void ProgressBar::onProgressRefresh(float scale, bool fromUser, int progress) {
    if (AccessibilityManager::getInstance(mContext).isEnabled() && !isIndeterminate()) {
        // AOSP schedules the (deferred) sender only — no event is built here.
        // The old obtain() here leaked the event: it was never sent nor
        // recycled (AOSP drops nothing because it never obtains).
        scheduleAccessibilityEventSender();
    }
}

void ProgressBar::onMeasure(int widthMeasureSpec, int heightMeasureSpec) {
    int dw = 0;
    int dh = 0;

    Drawable* d = mCurrentDrawable;
    if (d != nullptr) {
        dw = std::max(mMinWidth, std::min(mMaxWidth, d->getIntrinsicWidth()));
        dh = std::max(mMinHeight, std::min(mMaxHeight, d->getIntrinsicHeight()));
        LOGV("%p:%d drawable.size=%dx%d",this,mID,d->getIntrinsicWidth(),d->getIntrinsicHeight());
    }
    updateDrawableState();

    dw += mPaddingLeft + mPaddingRight;
    dh += mPaddingTop + mPaddingBottom;

    const int measuredWidth  = resolveSizeAndState(dw, widthMeasureSpec, 0);
    const int measuredHeight = resolveSizeAndState(dh, heightMeasureSpec, 0);
    setMeasuredDimension(measuredWidth, measuredHeight);
}

void ProgressBar::refreshProgress(int id, int progress, bool fromUser,bool animate) {
    if(mRefreshProgressRunnable==nullptr) {
        mRefreshProgressRunnable = [this]() {
            for(size_t i=0; i<mRefreshData.size(); i++) {
                const int id =  mRefreshData.keyAt(i);
                auto rd= mRefreshData.get(id);
                doRefreshProgress(id, rd->progress, rd->fromUser, true, rd->animate);
                rd->changed = false;
            }
            mRefreshIsPosted = false;
        };
    }
    RefreshData* rd=mRefreshData.get(id,nullptr);
    if(rd==nullptr) {
        rd= new RefreshData;
        mRefreshData.put(id,rd);
    }
    rd->changed = (rd->progress!=progress);
    rd->progress= progress;
    rd->fromUser= fromUser;
    rd->animate = animate;
    if(mAttached && (!mRefreshIsPosted)) {
        post(mRefreshProgressRunnable);
        mRefreshIsPosted = true;
    }
}

bool ProgressBar::setProgressInternal(int progress, bool fromUser,bool animate) {
    if(mIndeterminate)return false;
    progress = MathUtils::constrain(progress,mMin,mMax);
    if(mProgress == progress)return false;
    mProgress = progress;
    refreshProgress(R::id::progress,mProgress,fromUser,animate);
    return true;
}

void ProgressBar::setProgress(int value) {
    setProgressInternal(value,false,false);
}

void ProgressBar::setProgress(int progress, bool animate) {
    setProgressInternal(progress, false, animate);
}

void ProgressBar::setSecondaryProgress(int secondaryProgress) {
    if (mIndeterminate) return;

    if (secondaryProgress < mMin) secondaryProgress = mMin;

    if (secondaryProgress > mMax) secondaryProgress = mMax;

    if (secondaryProgress != mSecondaryProgress) {
        mSecondaryProgress = secondaryProgress;
        refreshProgress(R::id::secondaryProgress, mSecondaryProgress, false, false);
    }
}

int ProgressBar::getSecondaryProgress()const {
    return mIndeterminate ? 0 : mSecondaryProgress;
}

void ProgressBar::incrementProgressBy(int diff) {
    setProgress(mProgress + diff);
}

void ProgressBar::incrementSecondaryProgressBy(int diff) {
    setSecondaryProgress(mSecondaryProgress + diff);
}

int ProgressBar::getProgress()const {
    return mProgress;
}

bool ProgressBar::isIndeterminate()const {
    return mIndeterminate;
}

// AOSP 36:2023-2025: loads the interpolator resource (AnimationUtils cache
// returns a borrowed pointer) and forwards to the pointer setter.
void ProgressBar::setInterpolator(Context* context, int resID) {
    setInterpolator(AnimationUtils::loadInterpolator(context, resID));
}

// AOSP 36:2412-2414: indeterminate + window-visible + shown (indeterminate
// bars are always animating, determinate ones never).
bool ProgressBar::isAnimating()const {
    return isIndeterminate() && getWindowVisibility() == VISIBLE && isShown();
}

void ProgressBar::setIndeterminate(bool indeterminate) {
    if ((!mOnlyIndeterminate || !mIndeterminate) && indeterminate != mIndeterminate) {
        mIndeterminate = indeterminate;

        if (indeterminate) {
            // swap between indeterminate and regular backgrounds
            swapCurrentDrawable(mIndeterminateDrawable);
            startAnimation();
        } else if(mProgressDrawable) {
            swapCurrentDrawable(mProgressDrawable);
            stopAnimation();
        } else {
            stopAnimation();
        }
    }
}

void ProgressBar::setProgressDrawable(Drawable*d) {
    if (mProgressDrawable != d) {
        if (mProgressDrawable != nullptr) {
            mProgressDrawable->setCallback(nullptr);
            unscheduleDrawable(*mProgressDrawable);
            if(mProgressDrawable == mCurrentDrawable)
                mCurrentDrawable = nullptr;
            delete mProgressDrawable;
        }

        mProgressDrawable = d;

        if (d != nullptr) {
            d->setCallback(this);
            d->setLayoutDirection(getLayoutDirection());
            if (d->isStateful())d->setState(getDrawableState());

            // Make sure the ProgressBar is always tall enough
            const int drawableHeight = d->getMinimumHeight();
            if (mMaxHeight < drawableHeight) {
                mMaxHeight = drawableHeight;
                requestLayout();
            }
            applyProgressTints();
        }

        if (!mIndeterminate) {
            swapCurrentDrawable(d);
            postInvalidate();
        }

        updateDrawableBounds(getWidth(), getHeight());
        updateDrawableState();

        doRefreshProgress(R::id::progress, mProgress, false, false, false);
        doRefreshProgress(R::id::secondaryProgress, mSecondaryProgress, false, false, false);
    }
}

Drawable*ProgressBar::getProgressDrawable()const {
    return mProgressDrawable;
}

int ProgressBar::getProgressGravity()const {
    int gravity = Gravity::NO_GRAVITY;
    if(dynamic_cast<LayerDrawable*>(mProgressDrawable)) {
        LayerDrawable*ld = (LayerDrawable*)mProgressDrawable;
        ClipDrawable*cd = dynamic_cast<ClipDrawable*>(ld->findDrawableByLayerId(R::id::progress));
        ScaleDrawable*sd= dynamic_cast<ScaleDrawable*>(ld->findDrawableByLayerId(R::id::progress));
        if(cd == nullptr && sd==nullptr) {
            cd = dynamic_cast<ClipDrawable*>(ld->findDrawableByLayerId(R::id::secondaryProgress));
            sd = dynamic_cast<ScaleDrawable*>(ld->findDrawableByLayerId(R::id::secondaryProgress));
        }
        if(cd)gravity = cd->getGravity();
        if(sd)gravity = sd->getGravity();
    } else {
        ClipDrawable*cd = dynamic_cast<ClipDrawable*>(mProgressDrawable);
        ScaleDrawable*sd= dynamic_cast<ScaleDrawable*>(mProgressDrawable);
        if(cd)gravity = cd->getGravity();
        if(sd)gravity = sd->getGravity();
    }
    return gravity;
}


int ProgressBar::getProgressOrientation()const {
    const int gravity = getProgressGravity();
    if(gravity==Gravity::NO_GRAVITY)
        return (getWidth()>getHeight())?HORIZONTAL:VERTICAL;
    return Gravity::isHorizontal(gravity)?HORIZONTAL:VERTICAL;
}

void ProgressBar::setIndeterminateDrawable(Drawable*d) {
    if (mIndeterminateDrawable != d) {
        if (mIndeterminateDrawable != nullptr) {
            mIndeterminateDrawable->setCallback(nullptr);
            unscheduleDrawable(*mIndeterminateDrawable);
            // mCurrentDrawable aliases whichever of mProgressDrawable /
            // mIndeterminateDrawable is shown; clear the alias before deleting so
            // the later swapCurrentDrawable() does not dereference a dangling
            // oldDrawable (mirrors setProgressDrawable's guard; GC in Android).
            if (mIndeterminateDrawable == mCurrentDrawable)
                mCurrentDrawable = nullptr;
            delete mIndeterminateDrawable;
        }

        mIndeterminateDrawable = d;
        updateDrawableBounds(getWidth(), getHeight());
        if (d != nullptr) {
            d->setCallback(this);
            d->setLayoutDirection(getLayoutDirection());
            if (d->isStateful()) {
                d->setState(getDrawableState());
            }
            applyIndeterminateTint();
        }

        if (mIndeterminate) {
            swapCurrentDrawable(d);
            postInvalidate();
        }
    }
}

Drawable*ProgressBar::getIndeterminateDrawable()const {
    return mIndeterminateDrawable;
}

void ProgressBar::setIndeterminateDrawableTiled(Drawable* d) {
    if(d) {
        Drawable* orig = d;
        d = tileifyIndeterminate(d);
        if(d != orig) delete orig;   // rebuilt (AnimationDrawable); the original is now unreferenced
    }
    setIndeterminateDrawable(d);
}

void ProgressBar::swapCurrentDrawable(Drawable*newDrawable) {
    Drawable* oldDrawable = mCurrentDrawable;
    mCurrentDrawable = newDrawable;
    if (oldDrawable != mCurrentDrawable) {
        if (oldDrawable ) oldDrawable->setVisible(false, false);
        if (mCurrentDrawable)
            mCurrentDrawable->setVisible(getVisibility() == VISIBLE, false);
    }
}

void ProgressBar::updateDrawableState() {
    const std::vector<int> state = getDrawableState();
    bool changed = false;

    if (mProgressDrawable  && mProgressDrawable->isStateful()) {
        changed |= mProgressDrawable->setState(state);
    }

    if (mIndeterminateDrawable && mIndeterminateDrawable->isStateful()) {
        changed |= mIndeterminateDrawable->setState(state);
    }

    if (changed) postInvalidate();
}

void ProgressBar::startAnimation() {
    if ((getVisibility() != VISIBLE) ||(getWindowVisibility() != VISIBLE)) {
        return;
    }
    if (dynamic_cast<Animatable*>(mIndeterminateDrawable)) {
        mShouldStartAnimationDrawable = true;
        mHasAnimation = false;
    } else {
        mHasAnimation = true;
        if (mInterpolator == nullptr) {
            mInterpolator = LinearInterpolator::Instance;
        }

        if (mTransformation == nullptr) {
            mTransformation = new Transformation();
        } else {
            mTransformation->clear();
        }

        if (mAnimation == nullptr) {
            mAnimation = new AlphaAnimation(0.0f, 1.0f);
        } else {
            mAnimation->reset();
        }

        mAnimation->setRepeatMode(mBehavior);
        mAnimation->setRepeatCount(Animation::INFINITE);
        mAnimation->setDuration(mDuration);
        mAnimation->setInterpolator(mInterpolator);
        mAnimation->setStartTime(Animation::START_ON_FIRST_FRAME);
    }
    LOGV("mIndeterminateDrawable=%p",mIndeterminateDrawable);
    postInvalidate();
}

void ProgressBar::stopAnimation() {
    mHasAnimation = false;
    auto animatable = dynamic_cast<Animatable*>(mIndeterminateDrawable);
    if(animatable!=nullptr) {
        animatable->stop();
        mShouldStartAnimationDrawable = false;
    }
    postInvalidate();
}

void ProgressBar::drawTrack(Canvas&canvas) {
    Drawable* d = mCurrentDrawable;
    if (d == nullptr)return;
    // Translate canvas so a indeterminate circular progress bar with padding
    // rotates properly in its animation
    canvas.save();

    if (isLayoutRtl() && mMirrorForRtl) {
        canvas.translate(getWidth() - mPaddingRight, mPaddingTop);
        canvas.scale(-1.0f, 1.0f);
    } else {
        canvas.translate(mPaddingLeft, mPaddingTop);
    }

    const int64_t time = getDrawingTime();
    if (mHasAnimation) {
        mAnimation->getTransformation(time, *mTransformation);
        const float scale = mTransformation->getAlpha();
        mInDrawing = true;
        d->setLevel((int) (scale * MAX_LEVEL));
        mInDrawing = false;
        postInvalidateOnAnimation();
    }
    d->draw(canvas);
    canvas.restore();
    auto animatable = dynamic_cast<Animatable*>(d);
    if(mShouldStartAnimationDrawable && (animatable!=nullptr)) {
        animatable->start();
        mShouldStartAnimationDrawable = false;
    }
    // Keep the frame loop alive while an Animatable indeterminate drawable is
    // running: its per-frame invalidateSelf arrives during draw, where the
    // mInDrawing guard in invalidateDrawable drops it (AOSP runs AVDs on the
    // RenderThread instead). Same re-schedule the transformation tween branch
    // above relies on.
    if ((animatable != nullptr) && animatable->isRunning()) {
        postInvalidateOnAnimation();
    }
}

void ProgressBar::onVisibilityAggregated(bool isVisible) {
    View::onVisibilityAggregated(isVisible);
    if (isVisible != mAggregatedIsVisible) {
        mAggregatedIsVisible = isVisible;
        if (mIndeterminate) {
            // let's be nice with the UI thread
            if (isVisible) {
                startAnimation();
            } else {
                stopAnimation();
            }
        }
        if (mCurrentDrawable)mCurrentDrawable->setVisible(isVisible, false);
    }
}

void ProgressBar::invalidateDrawable(Drawable& dr) {
    if (!mInDrawing) {
        if (verifyDrawable(&dr)) {
            Rect dirty = dr.getBounds();
            int scrollX = mScrollX + mPaddingLeft;
            int scrollY = mScrollY + mPaddingTop;
            dirty.offset(scrollX,scrollY);
            invalidate(dirty);
        } else {
            View::invalidateDrawable(dr);
        }
    }
}

void ProgressBar::updateDrawableBounds(int w,int h) {
    w -= mPaddingRight + mPaddingLeft;
    h -= mPaddingTop + mPaddingBottom;
    int right = w;
    int bottom = h;
    int top = 0;
    int left = 0;

    LOGD_IF((w*h==0)&&(w+h),"%p:%d size(%d,%d) Padding(%d,%d,%d,%d) error check yout drawable and theme",this,mID,w,h,mPaddingLeft,mPaddingRight,mPaddingTop,mPaddingBottom);
    if (mIndeterminateDrawable) {
        // Aspect ratio logic does not apply to AnimationDrawables
        if (mOnlyIndeterminate && !(dynamic_cast<AnimationDrawable*>(mIndeterminateDrawable))) {
            // Maintain aspect ratio. Certain kinds of animated drawables
            // get very confused otherwise.
            const int intrinsicWidth = mIndeterminateDrawable->getIntrinsicWidth();
            const int intrinsicHeight = mIndeterminateDrawable->getIntrinsicHeight();
            const float intrinsicAspect = (float) intrinsicWidth / intrinsicHeight;
            const float boundAspect = (float) w / h;
            if (intrinsicAspect != boundAspect) {
                if (boundAspect > intrinsicAspect) {
                    // New width is larger. Make it smaller to match height.
                    const int width = (int) (h * intrinsicAspect);
                    left = (w - width) / 2;
                    right = left + width;
                } else {
                    // New height is larger. Make it smaller to match width.
                    const int height = (int) (w * (1 / intrinsicAspect));
                    top = (h - height) / 2;
                    bottom = top + height;
                }
            }
        }
        if (isLayoutRtl() && mMirrorForRtl) {
            int tempLeft = left;
            left = w - right;
            right = w - tempLeft;
        }
        mIndeterminateDrawable->setBounds(left, top, w, h);//right-left, bottom-top);
    }

    if (mProgressDrawable != nullptr) {
        mProgressDrawable->setBounds(0, 0, w, h);//right, bottom);
    }
}

void ProgressBar::onSizeChanged(int w,int h,int ow,int oh) {
    updateDrawableBounds(w,h);
}

void ProgressBar::onDraw(Canvas&canvas) {
    View::onDraw(canvas);
    drawTrack(canvas);
}

void ProgressBar::setMirrorForRtl(bool mirrorRtl) {
    if(mMirrorForRtl!=mirrorRtl) {
        mMirrorForRtl = mirrorRtl;
        invalidate(true);
    }
}

bool ProgressBar::getMirrorForRtl()const {
    return mMirrorForRtl;
}

void ProgressBar::applyProgressTints() {
    if (mProgressDrawable && mProgressTintInfo) {
        applyPrimaryProgressTint();
        applyProgressBackgroundTint();
        applySecondaryProgressTint();
    }
}

void ProgressBar::applyPrimaryProgressTint() {
    if (mProgressTintInfo->mHasProgressTint
            || mProgressTintInfo->mHasProgressTintMode) {
        Drawable* target = getTintTarget(R::id::progress, true);
        if (target != nullptr) {
            if (mProgressTintInfo->mHasProgressTint) {
                target->setTintList(mProgressTintInfo->mProgressTintList);
            }
            if (mProgressTintInfo->mHasProgressTintMode) {
                target->setTintBlendMode(mProgressTintInfo->mProgressBlendMode);
            }

            // The drawable (or one of its children) may not have been
            // stateful before applying the tint, so let's try again.
            if (target->isStateful()) {
                target->setState(getDrawableState());
            }
        }
    }
}

void ProgressBar::applyProgressBackgroundTint() {
    if (mProgressTintInfo->mHasProgressBackgroundTint
            || mProgressTintInfo->mHasProgressBackgroundTintMode) {
        Drawable* target = getTintTarget(R::id::background, false);
        if (target != nullptr) {
            if (mProgressTintInfo->mHasProgressBackgroundTint) {
                target->setTintList(mProgressTintInfo->mProgressBackgroundTintList);
            }
            if (mProgressTintInfo->mHasProgressBackgroundTintMode) {
                target->setTintBlendMode(mProgressTintInfo->mProgressBackgroundBlendMode);
            }

            // The drawable (or one of its children) may not have been
            // stateful before applying the tint, so let's try again.
            if (target->isStateful()) {
                target->setState(getDrawableState());
            }
        }
    }
}

void ProgressBar::applySecondaryProgressTint() {
    if (mProgressTintInfo->mHasSecondaryProgressTint
            || mProgressTintInfo->mHasSecondaryProgressTintMode) {
        Drawable* target = getTintTarget(R::id::secondaryProgress, false);
        if (target != nullptr) {
            if (mProgressTintInfo->mHasSecondaryProgressTint) {
                target->setTintList(mProgressTintInfo->mSecondaryProgressTintList);
            }
            if (mProgressTintInfo->mHasSecondaryProgressTintMode) {
                target->setTintBlendMode(mProgressTintInfo->mSecondaryProgressBlendMode);
            }

            // The drawable (or one of its children) may not have been
            // stateful before applying the tint, so let's try again.
            if (target->isStateful()) {
                target->setState(getDrawableState());
            }
        }
    }
}

void ProgressBar::setProgressTintList(const cdroid::RefPtr<ColorStateList>&tint) {
    if (mProgressTintInfo == nullptr) {
        mProgressTintInfo = new ProgressTintInfo();
    }
    if(mProgressTintInfo->mProgressTintList!=tint) {
        mProgressTintInfo->mProgressTintList = tint;
        mProgressTintInfo->mHasProgressTint = (tint!=nullptr);
    }

    if (mProgressDrawable ) {
        applyPrimaryProgressTint();
    }
}

const cdroid::RefPtr<ColorStateList> ProgressBar::getProgressTintList()const {
    return mProgressTintInfo  ? mProgressTintInfo->mProgressTintList : nullptr;
}

// AOSP 36:1133-1135: the PorterDuff setter delegates to the blend twin
// (BlendMode.fromValue(nativeInt) is the identity over the port's aligned
// PorterDuff ordinals; null stays -1).
void ProgressBar::setProgressTintMode(int tintMode) {
    setProgressTintBlendMode(tintMode);
}

// AOSP 36:1149-1159.
void ProgressBar::setProgressTintBlendMode(int blendMode) {
    if (mProgressTintInfo == nullptr) {
        mProgressTintInfo = new ProgressTintInfo();
    }
    mProgressTintInfo->mProgressBlendMode = blendMode;
    mProgressTintInfo->mHasProgressTintMode = true;

    if (mProgressDrawable) {
        applyPrimaryProgressTint();
    }
}

// AOSP 36:1172-1175: bridge the stored blend ordinal back to PorterDuff.
int ProgressBar::getProgressTintMode()const {
    const int mode = getProgressTintBlendMode();
    return mode != -1 ? (int) BlendMode::toPorterDuffMode(mode) : -1;
}

// AOSP 36:1188-1190.
int ProgressBar::getProgressTintBlendMode()const {
    return mProgressTintInfo ? mProgressTintInfo->mProgressBlendMode : -1;
}

void ProgressBar::setProgressBackgroundTintList(const cdroid::RefPtr<ColorStateList>& tint) {
    if (mProgressTintInfo == nullptr) {
        mProgressTintInfo = new ProgressTintInfo();
    }
    if(mProgressTintInfo->mProgressBackgroundTintList!=tint ) {
        mProgressTintInfo->mProgressBackgroundTintList = tint;
        mProgressTintInfo->mHasProgressBackgroundTint = (tint!=nullptr);
    }

    if (mProgressDrawable != nullptr) {
        applyProgressBackgroundTint();
    }
}

const cdroid::RefPtr<ColorStateList> ProgressBar::getProgressBackgroundTintList()const {
    return mProgressTintInfo ? mProgressTintInfo->mProgressBackgroundTintList : nullptr;
}

// AOSP 36:1249-1252: delegates to the blend twin.
void ProgressBar::setProgressBackgroundTintMode(int tintMode) {
    setProgressBackgroundTintBlendMode(tintMode);
}

// AOSP 36:1266-1276.
void ProgressBar::setProgressBackgroundTintBlendMode(int blendMode) {
    if (mProgressTintInfo == nullptr) {
        mProgressTintInfo = new ProgressTintInfo();
    }
    mProgressTintInfo->mProgressBackgroundBlendMode = blendMode;
    mProgressTintInfo->mHasProgressBackgroundTintMode = true;

    if (mProgressDrawable !=nullptr) {
        applyProgressBackgroundTint();
    }
}

// AOSP 36:1286-1289: bridge the stored blend ordinal back to PorterDuff.
int ProgressBar::getProgressBackgroundTintMode()const {
    const int mode = getProgressBackgroundTintBlendMode();
    return mode != -1 ? (int) BlendMode::toPorterDuffMode(mode) : -1;
}

// AOSP 36:1299-1301.
int ProgressBar::getProgressBackgroundTintBlendMode()const {
    return mProgressTintInfo ? mProgressTintInfo->mProgressBackgroundBlendMode : -1;
}

void ProgressBar::setSecondaryProgressTintList(const cdroid::RefPtr<ColorStateList>& tint) {
    if (mProgressTintInfo == nullptr) {
        mProgressTintInfo = new ProgressTintInfo();
    }
    if( mProgressTintInfo->mSecondaryProgressTintList!=tint ) {
        mProgressTintInfo->mSecondaryProgressTintList = tint;
        mProgressTintInfo->mHasSecondaryProgressTint = (tint!=nullptr);
    }

    if (mProgressDrawable != nullptr) {
        applySecondaryProgressTint();
    }
}

const cdroid::RefPtr<ColorStateList>ProgressBar::getSecondaryProgressTintList()const {
    return mProgressTintInfo ? mProgressTintInfo->mSecondaryProgressTintList : nullptr;
}

// AOSP 36:1362-1365: delegates to the blend twin.
void ProgressBar::setSecondaryProgressTintMode(int tintMode) {
    setSecondaryProgressTintBlendMode(tintMode);
}

// AOSP 36:1380-1390.
void ProgressBar::setSecondaryProgressTintBlendMode(int tintMode) {
    if (mProgressTintInfo == nullptr) {
        mProgressTintInfo = new ProgressTintInfo();
    }
    mProgressTintInfo->mSecondaryProgressBlendMode = tintMode;
    mProgressTintInfo->mHasSecondaryProgressTintMode = true;

    if (mProgressDrawable != nullptr) {
        applySecondaryProgressTint();
    }
}

// AOSP 36:1403-1406: bridge the stored blend ordinal back to PorterDuff.
int ProgressBar::getSecondaryProgressTintMode()const {
    const int mode = getSecondaryProgressTintBlendMode();
    return mode != -1 ? (int) BlendMode::toPorterDuffMode(mode) : -1;
}

// AOSP 36:1419-1421.
int ProgressBar::getSecondaryProgressTintBlendMode()const {
    return mProgressTintInfo ? mProgressTintInfo->mSecondaryProgressBlendMode : -1;
}

Drawable* ProgressBar::getTintTarget(int layerId, bool shouldFallback) {
    Drawable* layer = nullptr;

    Drawable* d = mProgressDrawable;
    if (d != nullptr) {
        mProgressDrawable = d->mutate();
        if (dynamic_cast<LayerDrawable*>(d)) {
            layer = ((LayerDrawable*) d)->findDrawableByLayerId(layerId);
        }
        if (shouldFallback && layer == nullptr) {
            layer = d;
        }
    }
    return layer;
}

// AOSP 36:789-797.
void ProgressBar::setIndeterminateTintList(const cdroid::RefPtr<ColorStateList>& tint) {
    if (mProgressTintInfo == nullptr) {
        mProgressTintInfo = new ProgressTintInfo();
    }
    mProgressTintInfo->mIndeterminateTintList = tint;
    mProgressTintInfo->mHasIndeterminateTint = true;

    applyIndeterminateTint();
}

// AOSP 36:806-808.
const cdroid::RefPtr<ColorStateList> ProgressBar::getIndeterminateTintList()const {
    return mProgressTintInfo ? mProgressTintInfo->mIndeterminateTintList : nullptr;
}

// AOSP 36:822-825: delegates to the blend twin.
void ProgressBar::setIndeterminateTintMode(int tintMode) {
    setIndeterminateTintBlendMode(tintMode);
}

// AOSP 36:839-847.
void ProgressBar::setIndeterminateTintBlendMode(int blendMode) {
    if (mProgressTintInfo == nullptr) {
        mProgressTintInfo = new ProgressTintInfo();
    }
    mProgressTintInfo->mIndeterminateBlendMode = blendMode;
    mProgressTintInfo->mHasIndeterminateTintMode = true;

    applyIndeterminateTint();
}

// AOSP 36:860-863: bridge the stored blend ordinal back to PorterDuff.
int ProgressBar::getIndeterminateTintMode()const {
    const int mode = getIndeterminateTintBlendMode();
    return mode != -1 ? (int) BlendMode::toPorterDuffMode(mode) : -1;
}

// AOSP 36:876-878.
int ProgressBar::getIndeterminateTintBlendMode()const {
    return mProgressTintInfo ? mProgressTintInfo->mIndeterminateBlendMode : -1;
}

/* AOSP 36:880-901. mutate() de-shares the constant state in place (the
 * port's Drawable::mutate overrides return `this`), so the reassignment is
 * self-assignment and the host-ownership of mIndeterminateDrawable stands. */
void ProgressBar::applyIndeterminateTint() {
    if (mIndeterminateDrawable != nullptr && mProgressTintInfo != nullptr) {
        const ProgressTintInfo* tintInfo = mProgressTintInfo;
        if (tintInfo->mHasIndeterminateTint || tintInfo->mHasIndeterminateTintMode) {
            mIndeterminateDrawable = mIndeterminateDrawable->mutate();

            if (tintInfo->mHasIndeterminateTint) {
                mIndeterminateDrawable->setTintList(tintInfo->mIndeterminateTintList);
            }

            if (tintInfo->mHasIndeterminateTintMode) {
                mIndeterminateDrawable->setTintBlendMode(tintInfo->mIndeterminateBlendMode);
            }

            // The drawable (or one of its children) may not have been
            // stateful before applying the tint, so let's try again.
            if (mIndeterminateDrawable->isStateful()) {
                mIndeterminateDrawable->setState(getDrawableState());
            }
        }
    }
}

void ProgressBar::setProgressDrawableTiled(Drawable* d) {
    if (d != nullptr) {
        Drawable* orig = d;
        d = tileify(d, false);         // rebuilds a fresh tiled drawable tree
        if (d != orig) delete orig;    // the original (from Assets::getDrawable) is now unreferenced
    }
    setProgressDrawable(d);
}

ProgressBar::SavedState::SavedState(Parcel& source)
    : View::BaseSavedState(source) {
    progress = source.readInt();
    secondaryProgress = source.readInt();
}

void ProgressBar::SavedState::writeToParcel(Parcel& out,int flags) {
    View::BaseSavedState::writeToParcel(out, flags);
    out.writeInt(progress);
    out.writeInt(secondaryProgress);
}

Parcelable* ProgressBar::onSaveInstanceState() {
    // AOSP 36:2296-2305: force the ancestor save, wrap with progress +
    // secondaryProgress.
    Parcelable* superState = View::onSaveInstanceState();
    SavedState* ss = new SavedState(superState);
    ss->progress = mProgress;
    ss->secondaryProgress = mSecondaryProgress;
    return ss;
}

void ProgressBar::onRestoreInstanceState(Parcelable& state) {
    /* AOSP 36:2308-2314. C++ seam (the Spinner SavedState port 28ac4d7d2 is
     * the precedent): a non-SavedState parcel walks up to the super pair
     * instead of Java's ClassCastException; the super state is the static
     * EMPTY_STATE sentinel when the base View had nothing to save. */
    SavedState* ss = dynamic_cast<SavedState*>(&state);
    if (ss == nullptr) {
        View::onRestoreInstanceState(state);
        return;
    }
    Parcelable* superState = ss->getSuperState();
    if (superState != nullptr) View::onRestoreInstanceState(*superState);

    setProgress(ss->progress);
    setSecondaryProgress(ss->secondaryProgress);
}

std::string ProgressBar::getAccessibilityClassName()const {
    return "ProgressBar";
}

void ProgressBar::scheduleAccessibilityEventSender() {
    if (mAccessibilityEventSender == nullptr) {
        /* AOSP's mAccessibilityEventSender inner Runnable pins the bar for GC
         * while queued; the no-GC counterpart is the bar's own base View
         * liveness handle. Built exactly once here (re-arms reuse the same
         * functor, keeping removeCallbacks' identity match intact); the
         * onDetachedFromWindow pull stays as belt. */
        mAccessibilityEventSender = [selfAlive = getAliveFlag(), this]() {
            auto flag = selfAlive.lock();
            if (flag && *flag) {
                sendAccessibilityEvent(AccessibilityEvent::TYPE_VIEW_SELECTED);
            }
        };
    } else {
        removeCallbacks(mAccessibilityEventSender);
    }
    postDelayed(mAccessibilityEventSender, TIMEOUT_SEND_ACCESSIBILITY_EVENT);
}

void ProgressBar::onInitializeAccessibilityEventInternal(AccessibilityEvent& event) {
    View::onInitializeAccessibilityEventInternal(event);
    event.setItemCount(mMax - mMin);
    event.setCurrentItemIndex(mProgress);
}

void ProgressBar::onInitializeAccessibilityNodeInfoInternal(AccessibilityNodeInfo& info) {
    View::onInitializeAccessibilityNodeInfoInternal(info);

    if (!isIndeterminate()) {
        AccessibilityNodeInfo::RangeInfo* rangeInfo = AccessibilityNodeInfo::RangeInfo::obtain(
                    AccessibilityNodeInfo::RangeInfo::RANGE_TYPE_INT, getMin(), getMax(),
                    getProgress());
        info.setRangeInfo(rangeInfo);
    }
    /*AOSP android-36 also swaps in RangeInfo.INDETERMINATE for the
      indeterminate case behind the (default-off) indeterminateRangeInfo
      flag — flag-off semantics: no range info, as here.*/

    // Only set the default state description when the custom one is unset
    // (AOSP compares getStateDescription() == null; empty means unset here).
    if (getStateDescription().empty()) {
        if (isIndeterminate()) {
            info.setStateDescription(getResources().getString(R::string::in_progress));
        } else {
            info.setStateDescription(formatStateDescription(mProgress));
        }
    }
}

}//end namespace
