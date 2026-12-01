#ifndef __SWITCH_H__
#define __SWITCH_H__
#include <core/cdroidefs.h>
#include <widget/compoundbutton.h>
#include <animation/objectanimator.h>
#include <drawable/icon.h>
#include <functional>

namespace cdroid{
class AllCapsTransformationMethod;
class CDROID_PUBLIC_API Switch:public CompoundButton{
private:
    static constexpr int THUMB_ANIMATION_DURATION = 250;

    static constexpr int TOUCH_MODE_IDLE = 0;
    static constexpr int TOUCH_MODE_DOWN = 1;
    static constexpr int TOUCH_MODE_DRAGGING = 2;
    // Enum for the "typeface" XML parameter.
    static constexpr int SANS = 1;
    static constexpr int SERIF = 2;
    static constexpr int MONOSPACE = 3;
    Drawable* mThumbDrawable;
    cdroid::RefPtr<ColorStateList> mThumbTintList;
    int mThumbBlendMode = -1; /* null == -1; otherwise a BlendMode value */

    Drawable* mTrackDrawable;
    cdroid::RefPtr<ColorStateList> mTrackTintList;
    int mTrackBlendMode = -1; /* null == -1; otherwise a BlendMode value */
    bool mHasThumbTint = false;
    bool mHasThumbTintMode = false;
    bool mHasTrackTint = false;
    bool mHasTrackTintMode = false;
    bool mSplitTrack;
    bool mShowText;
    bool mUseFallbackLineSpacing;

    int mThumbTextPadding;
    int mSwitchMinWidth;
    int mSwitchPadding;
    std::u16string mTextOn;   // u16: pool-native, per-toggle zero transcode
    std::u16string mTextOff;
    TextPaint mTextPaint;

    int mTouchMode;
    int mTouchSlop;
    int mMinFlingVelocity;
    float mTouchX;
    float mTouchY;
    float mThumbPosition;
    VelocityTracker* mVelocityTracker;
    AllCapsTransformationMethod* mSwitchTransformationMethod;


    /**
     * Width required to draw the switch track and thumb. Includes padding and
     * optical bounds for both the track and thumb.
     */
    int mSwitchWidth;

    /**
     * Height required to draw the switch track and thumb. Includes padding and
     * optical bounds for both the track and thumb.
     */
    int mSwitchHeight;

    /**
     * Width of the thumb's content region. Does not include padding or
     * optical bounds.
     */
    int mThumbWidth;

    /** Left bound for drawing the switch track and thumb. */
    int mSwitchLeft;

    /** Top bound for drawing the switch track and thumb. */
    int mSwitchTop;

    /** Right bound for drawing the switch track and thumb. */
    int mSwitchRight;

    /** Bottom bound for drawing the switch track and thumb. */
    int mSwitchBottom;

    cdroid::RefPtr<ColorStateList> mTextColors;
    Layout* mOnLayout;
    Layout* mOffLayout;
    // C++ ownership: AOSP relies on GC for the CharSequence backing each
    // Layout; these own the text so it outlives mOnLayout/mOffLayout
    // (a Layout dtor may still dereference its text).
    CharSequence* mOnText;
    CharSequence* mOffText;
    // getTransformation returns an owned CharSequence* — or the source itself
    // when the method does not transform (AllCaps returns &source until
    // setLengthChangesAllowed). Compare pointers before deleting, same trick
    // as TextView's mText/mTransformed.
    CharSequence* mOnTransformed;
    CharSequence* mOffTransformed;
    //TransformationMethod2 mSwitchTransformationMethod;
    sp<ObjectAnimator> mPositionAnimator;
    friend class THUMB_POS;
private:
    void init();
    void setSwitchTypefaceByIndex(int typefaceIndex, int styleIndex);
    void applyTrackTint();
    void applyThumbTint();
    Layout* makeLayout(CharSequence* text);
    bool hitThumb(float x, float y);
    void cancelSuperTouch(MotionEvent& ev);
    void stopDrag(MotionEvent& ev);
    void animateThumbToCheckedState(bool newCheckedState);
    void cancelPositionAnimator();
    bool getTargetCheckedState()const;
    void setThumbPosition(float position);
    int getThumbOffset();
    int getThumbScrollRange();
protected:
    void onDetachedFromWindow()override;
    void onLayout(bool changed, int left, int top, int width, int height)override;
    void onDraw(Canvas&)override;
    std::vector<int>onCreateDrawableState(int)override;
    void drawableStateChanged()override;
    bool verifyDrawable(Drawable* who)const override;
public:
    Switch(Context*ctx);   // AOSP Switch(Context)
    Switch(Context* context,const AttributeSet* attrs);
    Switch(Context* context,const AttributeSet* attrs,int defStyleAttr);
    ~Switch()override;
    void setSwitchTextAppearance(Context* context,int resid);
    void setSwitchTypeface(Typeface* tf, int style);
    void setSwitchTypeface(Typeface* tf);
    void setSwitchPadding(int pixels);
    int  getSwitchPadding()const;
    void setSwitchMinWidth(int pixels);
    int  getSwitchMinWidth()const;
    void setThumbTextPadding(int pixels);
    int  getThumbTextPadding()const;
    void setTrackDrawable(Drawable* track);
    void setTrackResource(int resId);
    /* android-36 Switch.java:582-600 — the track Icon setters. */
    void setTrackIcon(Icon* icon);
    std::function<void()> setTrackIconAsync(Icon* icon);
    void setTrackResourceAsync(int resId);
    Drawable* getTrackDrawable();
    void setTrackTintList(const cdroid::RefPtr<ColorStateList>& tint);
    const cdroid::RefPtr<ColorStateList> getTrackTintList();
    void setTrackTintMode(PorterDuffMode tintMode);
    PorterDuffMode getTrackTintMode()const;
    void setThumbDrawable(Drawable* thumb);
    void setThumbResource(int resId);
    /* android-36 Switch.java:732-780 — the Icon setters (load + delegate)
     * and the async RemotableViewMethod variants: load eagerly, apply via
     * the returned runnable (the port's callers run it on the main loop). */
    void setThumbIcon(Icon* icon);
    std::function<void()> setThumbIconAsync(Icon* icon);
    void setThumbResourceAsync(int resId);
    Drawable* getThumbDrawable();
    void setThumbTintList(const cdroid::RefPtr<ColorStateList> tint);
    const cdroid::RefPtr<ColorStateList> getThumbTintList()const;
    void setThumbTintMode(PorterDuffMode tintMode);
    PorterDuffMode getThumbTintMode()const;
    void setSplitTrack(bool splitTrack);
    bool getSplitTrack()const;

    std::u16string getTextOnU16()const;   // internal UTF-16 face
    void setTextOn(const std::u16string&text);
    std::string getTextOn()const;
    void setTextOn(const std::string&);
    std::u16string getTextOffU16()const;
    void setTextOff(const std::u16string&text);
    std::string getTextOff()const;
    void setTextOff(const std::string&);

    bool getShowText()const;
    void setShowText(bool showText);
    std::string getAccessibilityClassName()const override;
    void onMeasure(int widthMeasureSpec, int heightMeasureSpec)override;
    void onPopulateAccessibilityEventInternal(AccessibilityEvent& event)override;
    void onInitializeAccessibilityNodeInfoInternal(AccessibilityNodeInfo& info)override;
    bool onTouchEvent(MotionEvent& ev)override;
    std::string getButtonStateDescription()override;
    void toggle()override;
    void setChecked(bool checked)override;
    void draw(Canvas&)override;

    int getCompoundPaddingLeft()const override;
    int getCompoundPaddingRight()const override;
    void drawableHotspotChanged(float x, float y)override;
    void jumpDrawablesToCurrentState()override;
};

}//endof namespace

#endif
