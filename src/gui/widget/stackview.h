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
#ifndef __STACK_VIEW_H__
#define __STACK_VIEW_H__
#include <core/cdroidefs.h>
#include <widget/framelayout.h>
#include <widget/adapterviewanimator.h>
namespace cdroid{
class ImageView;
class PropertyValuesHolder;
class CDROID_PUBLIC_API StackView:public AdapterViewAnimator {
private:
    class StackFrame;
    class StackSlider;
    class HolographicHelper;
    /* String-form animator binding for the private StackSlider target
     * ("YProgress"/"XProgress"; AOSP reflects onto the slider's public
     * setters). A StackSlider is not a View-family target — the holders this
     * builds carry a private resolver, never the View-family default. */
    static PropertyValuesHolder* sliderHolder(const std::string& name, float value);
    static constexpr int DEFAULT_ANIMATION_DURATION = 400;
    static constexpr int MINIMUM_ANIMATION_DURATION = 50;
    static constexpr int STACK_RELAYOUT_DURATION = 100;

    static constexpr float PERSPECTIVE_SHIFT_FACTOR_Y = 0.1f;
    static constexpr float PERSPECTIVE_SHIFT_FACTOR_X = 0.1f;

    /* AOSP relies on Java zero-defaults; transformViewAtIndex() runs before
     * the first onLayout() (setAdapter path), so C++ must materialize them. */
    float mPerspectiveShiftX = 0.f;
    float mPerspectiveShiftY = 0.f;
    float mNewPerspectiveShiftX = 0.f;
    float mNewPerspectiveShiftY = 0.f;

    static constexpr float PERSPECTIVE_SCALE_FACTOR = 0.f;
    static constexpr int ITEMS_SLIDE_UP = 0;
    static constexpr int ITEMS_SLIDE_DOWN = 1;
    static constexpr int GESTURE_NONE = 0;
    static constexpr int GESTURE_SLIDE_UP = 1;
    static constexpr int GESTURE_SLIDE_DOWN = 2;
    static constexpr float SWIPE_THRESHOLD_RATIO = 0.2f;
    static constexpr float SLIDE_UP_RATIO = 0.7f;
    static constexpr int INVALID_POINTER = -1;
    static constexpr int NUM_ACTIVE_VIEWS = 5;
    static constexpr int FRAME_PADDING = 4;
    static constexpr int MIN_TIME_BETWEEN_INTERACTION_AND_AUTOADVANCE = 5000;
    static constexpr long MIN_TIME_BETWEEN_SCROLLS = 100;

    Rect mTouchRect;
    float mInitialY = 0.f;
    float mInitialX = 0.f;
    int mActivePointerId = INVALID_POINTER;
    int mYVelocity = 0;
    int mSwipeGestureType = GESTURE_NONE;
    int mSlideAmount = 0;
    int mSwipeThreshold = 0;
    int mTouchSlop = 0;
    int mMaximumVelocity = 0;
    VelocityTracker* mVelocityTracker = nullptr;
    bool mTransitionIsSetup = false;
    int mResOutColor = 0;
    int mClickColor = 0;

    static std::shared_ptr<HolographicHelper> sHolographicHelper;
    ImageView* mHighlight = nullptr;
    ImageView* mClickFeedback = nullptr;
    bool mClickFeedbackIsValid = false;
    StackSlider* mStackSlider = nullptr;
    /* AOSP lets GC reclaim the untracked snap-back animator + its slider
     * temporary (StackView.java's handlePointerUp "didn't swipe far
     * enough" arms); the C++ owner is the StackView - at most one pair is
     * ever outstanding, releaseSnapBack() swaps/kills it. */
    ObjectAnimator* mSnapBackAnimator = nullptr;
    StackSlider* mSnapBackSlider = nullptr;
    /* AOSP transformViewForTransition's slide-out posts an anonymous
     * `view.setAlpha(0)` on STACK_RELAYOUT_DURATION (StackView.java:310)
     * and lets GC pin the demoted view until it fires. C++ has no GC - the
     * animator's flush can delete that frame inside the 100ms window, so
     * the StackView owns the runnable in this member slot (a fresh
     * temporary lambda could never be pulled back by removeCallbacks -
     * functor-identity matching) and re-arms it on every slide-out; the
     * dtor and every re-arm pull the previous post first.
     * The pulls only work while ATTACHED: View::removeCallbacks routes
     * through mAttachInfo->mHandler and is a silent no-op once the view
     * is detached, so a slide-out post that outlives its target fired on
     * the freed frame. The closure self-defends through the FRAME's base
     * View liveness handle (view->getAliveFlag(), flipped at the top of
     * ~View): the guard rides the dereferenced object — the no-GC
     * counterpart of AOSP's anonymous Runnable capturing the view for GC
     * to pin. The queued entry locks the weak flag and no-ops after death
     * in every order (parent dtor chain, flush delete, same-address
     * reuse). */
    Runnable mPendingSlideOutClear;
    bool mFirstLayoutHappened = false;
    long mLastInteractionTime = 0;
    long mLastScrollTime = 0;
    int mStackMode = ITEMS_SLIDE_DOWN;
    int mFramePadding = 0;
    Rect stackInvalidateRect;
private:
    void initStackView();
    void releaseSnapBack();
    void transformViewAtIndex(int index, View* view, bool animate);
    void setupStackSlider(View* v, int mode);
    void updateChildTransforms();
    void onLayout();
    void pacedScroll(bool up);
    void beginGestureIfNeeded(float deltaY);
    void onSecondaryPointerUp(MotionEvent& ev);
    void handlePointerUp(MotionEvent& ev);
    void measureChildren(); 
    bool goForward();
    bool goBackward();
protected:
    void dispatchDraw(Canvas& canvas)override;
    void onLayout(bool changed, int left, int top, int right, int bottom) override;
    void onMeasure(int widthMeasureSpec, int heightMeasureSpec) override;
public:
    /* AOSP declares this nested class inside StackView. Defined in-class so
     * the covariant createOrReuseLayoutParams() override below sees a
     * complete return type at its declaration point (C++ [class.virtual]/8). */
    class CDROID_PUBLIC_API LayoutParams:public ViewGroup::LayoutParams {
        int horizontalOffset;
        int verticalOffset;
        View* mView;
        StackView*mStackView;
    private:
        friend StackView;
        Rect parentRect;
        Rect invalidateRect;
        RectF invalidateRectf;
        Rect globalInvalidateRect;
    public:
        /* AOSP LayoutParams is a Java inner class - both ctors implicitly
         * capture StackView.this, which invalidateGlobalRegion() derefs as
         * getWidth()/getHeight(). The C++ translation materializes that
         * outer reference as an explicit ctor parameter (same pattern as
         * StackSlider below). */
        LayoutParams(View* view, StackView* stackView);
        LayoutParams(Context* c,const AttributeSet& attrs, StackView* stackView);

        void invalidateGlobalRegion(View* v, Rect r);

        Rect getInvalidateRect() const;

        void resetInvalidateRect();
        void setVerticalOffset(int newVerticalOffset);
        void setHorizontalOffset(int newHorizontalOffset);
        void setOffsets(int newHorizontalOffset, int newVerticalOffset);
    };
    StackView(Context*ctx);   // AOSP StackView(Context)
    StackView(Context* context,const  AttributeSet* attrs);
    ~StackView()override;
    void transformViewForTransition(int fromIndex, int toIndex, View* view, bool animate) override;

    /* AOSP StackView.java:531 - empty override. Here it is the pre-delete
     * notification for a frame the base flush is about to free
     * (relativeIndex == -1, called before `delete viewToRemove`): pull the
     * slide-out alpha post this class armed for that view, else the 100ms
     * callback lands on the freed frame (GC pins it in AOSP). */
    void applyTransformForChildAtIndex(View* child, int relativeIndex) override;

    void showNext() override;
    void showPrevious() override;

    void showOnly(int childIndex, bool animate) override;

    void updateClickFeedback();

    void showTapFeedback(View* v)override;
    void hideTapFeedback(View* v)override;

    FrameLayout* getFrameForChild() override;

    bool onGenericMotionEvent(MotionEvent& event)override;
    bool onInterceptTouchEvent(MotionEvent& ev) override;
    bool onTouchEvent(MotionEvent& ev) override;

    LayoutParams* createOrReuseLayoutParams(View* v) override;

    void advance() override;

    std::string getAccessibilityClassName()const override;

    void onInitializeAccessibilityNodeInfoInternal(AccessibilityNodeInfo& info)override;

    /* AOSP overrides View.performAccessibilityActionInternal (the scroll
     * forward/backward + page up/down actions); the old Bundle& parameter
     * mismatched the base's Bundle* and name-hid it instead. */
    bool performAccessibilityActionInternal(int action, Bundle* arguments) override;
};

class CDROID_PUBLIC_API StackView::StackFrame:public FrameLayout {
    /* AOSP holds WeakReference<ObjectAnimator> and lets GC reclaim the
     * animator when the slot is overwritten or the frame dies. C++ has no
     * GC - the frame owns its two animators (the slot overwrite and the
     * frame dtor delete them; cancel() makes an animator inert first). */
    ObjectAnimator* transformAnimator = nullptr;   // AOSP WeakReference<ObjectAnimator>
    ObjectAnimator* sliderAnimator = nullptr;     // starts null there too
public:
    StackFrame(Context* context);
    ~StackFrame() override;
    void setTransformAnimator(ObjectAnimator* oa);
    void setSliderAnimator(ObjectAnimator* oa);
    bool cancelTransformAnimator();
    bool cancelSliderAnimator();
};

class CDROID_PUBLIC_API StackView::StackSlider {
    StackView*mStackView;
    View* mView = nullptr;
    float mYProgress = 0.f;
    float mXProgress = 0.f;

    static constexpr int NORMAL_MODE = 0;
    static constexpr int BEGINNING_OF_STACK_MODE = 1;
    static constexpr int END_OF_STACK_MODE = 2;
    int mMode = NORMAL_MODE;
private:
    friend StackView;
    float cubic(float r)const;
    float highlightAlphaInterpolator(float r)const;
    float viewAlphaInterpolator(float r)const;
    float rotationInterpolator(float r)const;
    float getDuration(bool invert, float velocity)const;
public:
    StackSlider(StackView*);
    StackSlider(const StackSlider* copy);

    void setView(View* v);
    void setMode(int mode);

    void setYProgress(float r);
    void setXProgress(float r);
    float getYProgress()const;
    float getXProgress()const;

    float getDurationForNeutralPosition()const;
    float getDurationForOffscreenPosition()const;
    float getDurationForNeutralPosition(float velocity)const;
    float getDurationForOffscreenPosition(float velocity)const;
};

class CDROID_PUBLIC_API StackView::HolographicHelper {
private:
    static constexpr int RES_OUT = 0;
    static constexpr int CLICK_FEEDBACK = 1;
    float mDensity;
    //BlurMaskFilter mSmallBlurMaskFilter;
    //BlurMaskFilter mLargeBlurMaskFilter;
    /* AOSP keeps one reusable Canvas and rebinds it via setBitmap(); cairo
     * contexts bind their surface for life, so createOutline() constructs a
     * surface+canvas pair per call instead. No member canvas to keep. */
    Cairo::Matrix mIdentityMatrix;
public:
    HolographicHelper(Context* context);
    Bitmap createClickOutline(View* v, int color);
    Bitmap createResOutline(View* v, int color);
    Bitmap createOutline(View* v, int type, int color);
    void drawOutline(Canvas& dest, Bitmap src);
};

}/*endof namespace*/
#endif/*__STACK_VIEW_H__*/
