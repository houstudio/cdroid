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
#ifndef __NUMBERPICKER_H__
#define __NUMBERPICKER_H__
#include <core/cdroidefs.h>
#include <widget/linearlayout.h>
#include <widget/imagebutton.h>
#include <widget/edittext.h>
#include <widget/scroller.h>
#include <core/sparsearray.h>
#include <text/method/numberkeylistener.h>
#include <memory>
#include <text/inputtype.h>
#include <utils/StrongPointer.h>   // sp<Typeface> mTypeface

namespace cdroid{

class CDROID_PUBLIC_API NumberPicker:public LinearLayout{
public:
    static constexpr int ASCENDING = 0;
    static constexpr int DESCENDING = 1;
    static constexpr int SIDE_LINES = 0;
    static constexpr int UNDERLINE = 1;
    DECLARE_UIEVENT(void,OnValueChangeListener,NumberPicker&,int,int);
    DECLARE_UIEVENT(const std::string,Formatter,int);
    struct OnScrollListener {
        static constexpr int SCROLL_STATE_IDLE =0;
        static constexpr int SCROLL_STATE_TOUCH_SCROLL =1;
        static constexpr int SCROLL_STATE_FLING =2;
        //virtual void onScrollStateChange(NumberPicker& view,int scrollState)=0;
        std::function<void(NumberPicker&,int)>onScrollStateChange;
    };
private:
    static constexpr int MODE_PRESS =1;
    static constexpr int MODE_TAPPED=2;
    static constexpr int DEFAULT_SELECTOR_WHEEL_ITEM_COUNT =3;
    static constexpr int DEFAULT_WHEEL_ITEM_COUNT = 3;
    static constexpr int DEFAULT_LONG_PRESS_UPDATE_INTERVAL =300;
    static constexpr int SELECTOR_MAX_FLING_VELOCITY_ADJUSTMENT =4;/*android is 8,use 4 to make picker faster*/
    static constexpr int SELECTOR_ADJUSTMENT_DURATION_MILLIS =800;
    static constexpr int SNAP_SCROLL_DURATION =300;
    static constexpr float TOP_AND_BOTTOM_FADING_EDGE_STRENGTH =0.9f;
    static constexpr int UNSCALED_DEFAULT_SELECTION_DIVIDER_HEIGHT =2;
    static constexpr int UNSCALED_DEFAULT_SELECTION_DIVIDERS_DISTANCE =48;
    static constexpr int SIZE_UNSPECIFIED =-1;
    static constexpr int DEFAULT_MAX_HEIGHT= 180;
    static constexpr int DEFAULT_MIN_WIDTH = 64;
    static constexpr float DEFAULT_FADING_EDGE_STRENGTH = .9f;
    class AccessibilityNodeProviderImpl;
    class PressedStateHelper;
    class ChangeCurrentByOneFromLongPressCommand;
    class BeginSoftInputOnLongPressCommand;
    ImageButton* mIncrementButton;
    ImageButton* mDecrementButton;
    EditText* mInputText;
    ChangeCurrentByOneFromLongPressCommand* mChangeCurrentByOneFromLongPressCommand;
    BeginSoftInputOnLongPressCommand* mBeginSoftInputOnLongPressCommand;
    float mInputTextCenter;
    int mMinHeight;
    int mMaxHeight;
    int mMinWidth;
    int mMaxWidth;
    int mTextSize,mTextSize2;
    int mTextColor,mTextColor2;
    int mInputTextColor;
    int mInputTextGapWidth;
    int mInputTextGapHeight;
    int mTextAlign;
    sp<Typeface> mTypeface;   // AOSP strong ref: setTypeface(f) keeps the face alive (Paint.h:76 seam note)
    std::vector<std::string> mDisplayedValues;
    std::vector<Drawable*> mDisplayedDrawables;
    int mDisplayedDrawableCount;
    int mDisplayedDrawableSize;
    int mMinValue;
    int mMaxValue;
    int mValue;
    Paint mSelectorWheelPaint;
    OnClickListener mOnClickListener;
    OnValueChangeListener mOnValueChangeListener;
    Formatter mFormatter;
    OnScrollListener mOnScrollListener;
    std::vector<int>mSelectorIndices;
    long mLongPressUpdateInterval;
    std::unordered_map<int,std::u16string> mSelectorIndexToStringCache; // u16: pool-native, per-flip zero transcode
    int mSelectorElementSize;
    int mInitialScrollOffset=INT_MIN;
    int mCurrentScrollOffset;
    Scroller* mFlingScroller;
    Scroller* mAdjustScroller;
    int mPreviousScrollerX;
    int mPreviousScrollerY;
    float mLastDownEventX;
    float mLastDownEventY;
    int64_t mLastDownEventTime;
    float mLastDownOrMoveEventX;
    float mLastDownOrMoveEventY;
    VelocityTracker* mVelocityTracker;
    int mTouchSlop;
    int mMinimumFlingVelocity;
    int mMaximumFlingVelocity;
    bool mComputeMaxWidth;
    bool mWrapSelectorWheel;
    bool mScrollerEnabled;
    bool mIncrementVirtualButtonPressed;
    bool mDecrementVirtualButtonPressed;
    // Press-wash color (theme colorControlHighlight), resolved once per press
    // start — onDraw used to re-run obtainStyledAttributes every frame while
    // a virtual +/- button was held.
    int mVirtualButtonPressedHighlight = 0;
    bool mHideWheelUntilFocused; 
    bool mWrapSelectorWheelPreferred;
    bool mUpdateInputTextInFling;
    bool mIgnoreMoveEvents;
    bool mPerformClickOnTap;
    bool mHasSelectorWheel;
    int mWheelItemCount;
    int mRealWheelItemCount;
    int mWheelMiddleItemIndex;
    Drawable* mDividerDrawable;
    Drawable* mItemBackground;
    Drawable* mVirtualButtonPressedDrawable;
    AccessibilityNodeProviderImpl* mAccessibilityNodeProvider;
    int mDividerType;
    int mDividerDistance;
    int mDividerThickness;
    int mStartDividerStart;
    int mEndDividerEnd;
    int mOrder;
    int mItemSpacing;
    int mScrollState=OnScrollListener::SCROLL_STATE_IDLE;
    int mLastHoveredChildVirtualViewId;
    int mLastHandledDownDpadKeyCode;
    Cairo::RefPtr<Cairo::LinearGradient>mPat;
    PressedStateHelper* mPressedStateHelper;
private:
    /* AOSP NumberPicker.InputTextFilter (NumberPicker.java:2222-2262): the
       input EditText's filter — numeric mode caps typing at mMaxValue (and
       at the max value's digit length), displayed-values mode prefix-matches
       entries (typing 'a'/'p' selects AM/PM). */
    class InputTextFilter : public NumberKeyListener {
    public:
        InputTextFilter() = default;
        explicit InputTextFilter(NumberPicker* owner) : mOwner(owner) {}
        int getInputType() const override { return InputType::TYPE_CLASS_TEXT; }
    protected:
        std::u16string getAcceptedChars() const override;
    public:
        CharSequence* filter(CharSequence* source, int start, int end,
                Spanned* dest, int dstart, int dend) override;
    public:
        /* Java's inner class carries an implicit outer reference; C++ needs
           the explicit back-pointer. Wired in the NumberPicker ctor (the
           enclosing class cannot touch a nested-class private member). */
        NumberPicker* mOwner = nullptr;
    };
    InputTextFilter mInputTextFilter;   // borrowed by the Editable (never freed by it)
    /* The input's focus listener is guarded through the BASE View liveness
     * handle (getAliveFlag): a focus loss fired while the child tree detaches
     * during ~NumberPicker must not run validateInputTextView on the dying
     * picker. The dtor flips the base token first (the member wheel this
     * used to be postdated getAliveFlag by six weeks). */
private:
    void initView();
    float getMaxTextSize()const;
    void setWidthAndHeight();
    bool isHorizontalMode()const;
    void drawHorizontalDividers(Canvas& canvas);
    void drawVerticalDividers(Canvas& canvas);
    void drawText(const std::u16string& text,const Rect&,int gravity,Canvas& canvas,int baselineY=-1);
    int makeMeasureSpec(int measureSpec, int maxSize);
    int resolveSizeAndStateRespectingMinSize(int minSize, int measuredSize, int measureSpec);
    void initializeSelectorWheelIndices();
    void setValueInternal(int current, bool notifyChange);
    void changeValueByOne(bool increment);
    void initializeSelectorWheel();
    void initializeFadingEdges();
    void onScrollerFinished(Scroller* scroller);
    bool moveToFinalScrollerPosition(Scroller* scroller);
    void onScrollStateChange(int scrollState);
    void fling(int velocityY);
    int getWrappedSelectorIndex(int selectorIndex);
    void incrementSelectorIndices(std::vector<int>&);
    void decrementSelectorIndices(std::vector<int>&);
    void ensureCachedScrollSelectorValue(int selectorIndex);
    void resolveVirtualButtonPressedHighlight();
    std::string formatNumber(int value);
    void validateInputTextView(View* v);
    bool updateInputTextView();
    void notifyChange(int previous, int current);
    void postChangeCurrentByOneFromLongPress(bool increment, long delayMillis);
    void removeChangeCurrentByOneFromLongPress();
    void removeBeginSoftInputCommand();
    void postBeginSoftInputOnLongPressCommand();
    void removeAllCallbacks();
    int getSelectedPos(const std::string& value);
    void showSoftInput();
    void hideSoftInput();
    void tryComputeMaxWidth();
    void updateWrapSelectorWheel();
    void ensureScrollWheelAdjusted();
protected:
    // AOSP NumberPicker.java:1612 — super + removeAllCallbacks(): the delayed
    // wheel commands must not outlive the picker's detach.
    void onDetachedFromWindow()override;
    void onLayout(bool changed, int left, int top, int right, int bottom)override;
    void onMeasure(int widthMeasureSpec, int heightMeasureSpec)override;
    int computeHorizontalScrollOffset()override;
    int computeHorizontalScrollRange()override;
    int computeHorizontalScrollExtent()override;
    int computeVerticalScrollOffset()override;
    int computeVerticalScrollRange()override;
    int computeVerticalScrollExtent()override;
    float getTopFadingEdgeStrength()override;
    float getBottomFadingEdgeStrength()override;
    void drawableStateChanged()override;
    void onDraw(Canvas&canvas)override;
public:
    NumberPicker(Context*ctx);   // AOSP NumberPicker(Context)
    NumberPicker(Context* context,const AttributeSet* attrs);
    NumberPicker(Context* context,const AttributeSet* attrs,int defStyleAttr);
    ~NumberPicker()override;
    void setOrientation(int orientation)override;
    void setWheelItemCount(int count);
    void setSelector(int count){setWheelItemCount(count);}
    bool isAscendingOrder()const;
    int  getSelectedTextColor()const;
    void setSelectedTextColor(int);
    int  getSelectedTextSize()const;
    void setSelectedTextSize(int);
    bool onInterceptTouchEvent(MotionEvent& event)override;
    bool onTouchEvent(MotionEvent& event)override;
    bool dispatchTouchEvent(MotionEvent& event)override;
    bool dispatchHoverEvent(MotionEvent& event)override;
    bool dispatchKeyEvent(KeyEvent& event)override;
    void computeScroll()override;
    void setEnabled(bool enabled)override;
    void scrollBy(int x, int y)override;
    void setOnClickListener(const OnClickListener& onClickListener)override;
    void setOnValueChangedListener(const OnValueChangeListener& onValueChangedListener);
    void setOnScrollListener(const OnScrollListener& onScrollListener);
    void setFormatter(const Formatter& formatter);
    static Formatter getTwoDigitFormatter();

    EditText*getSelectedText()const;
    /* AOSP NumberPicker.java:1567 (@hide @TestApi): the CTS selection-display
     * assertions read the selector-wheel cache, NOT the input text — the
     * digit-only InputTextFilter strips any formatter text down to digits, so
     * mInputText can never carry "entry N" (AOSP's own behavior; the cache is
     * synced by every set* call per the framework comment). */
    std::string getDisplayedValueForCurrentSelection()const;
    Drawable* getDivider()const;
    void setDivider(Drawable*d);
    void setSelectionDivider(Drawable*d);
    Drawable* getSelectionDivider()const;

    int  getDividerType()const;
    void setDividerType(int);
    int  getDividerThickness()const;
    void setDividerThickness(int thickness);
    int  getOrder()const;
    void setOrder(int);
    void setValue(int value);
    int  getValue()const;
    void setMinValue(int value);
    int  getMinValue()const;
    void setMaxValue(int maxValue);
    int  getMaxValue()const;
    void setMinHeight(int h);
    void setMaxHeight(int h);
    int  getMinHeight()const;
    int  getMaxHeight()const;
    std::vector<std::string> getDisplayedValues()const;
    void setDisplayedValues(const std::vector<std::string>&);
    bool performClick()override;
    bool performLongClick()override;
    bool getWrapSelectorWheel()const;
    void setWrapSelectorWheel(bool);
    void setOnLongPressUpdateInterval(long);

    void setSelectionDividerHeight(int height);
    int getSelectionDividerHeight()const;
    void jumpDrawablesToCurrentState()override;
    void onResolveDrawables(int layoutDirection)override;
    void setTextColor(int color);
    virtual void setTextColor(int color,int color2);
    int  getTextColor()const;
    void setTextSize(int);
    virtual void setTextSize(int size,int size2);
    int  getTextSize()const;
    void setSelectedTypeface(Typeface* typeface);
    void setSelectedTypeface(const std::string& string, int style);
    sp<Typeface> getSelectedTypeface()const;
    void setTypeface(Typeface* typeface);
    void setTypeface(const std::string& string, int style);
    sp<Typeface> getTypeface()const;
    void smoothScrollToPosition(int position);
    void smoothScroll(bool increment, int steps);

    std::string getAccessibilityClassName()const override;
    void onInitializeAccessibilityEventInternal(AccessibilityEvent& event)override;
    AccessibilityNodeProvider* getAccessibilityNodeProvider()override;

};

class CDROID_PUBLIC_API NumberPicker::PressedStateHelper:public ViewRunnable{
public:
    static constexpr int BUTTON_INCREMENT = 1;
    static constexpr int BUTTON_DECREMENT = 2;
private:
    static constexpr int MODE_PRESS = 1;
    static constexpr int MODE_TAPPED = 2;
    int mManagedButton;
    int mMode;
    NumberPicker*mNP;
public:
    PressedStateHelper(NumberPicker*np);
    void cancel();
    void buttonPressDelayed(int button);
    void buttonTapped(int button);
    void run()override;
};

class CDROID_PUBLIC_API NumberPicker::ChangeCurrentByOneFromLongPressCommand:public ViewRunnable{
private:
    bool mIncrement;
public:
    void setStep(bool increment) {
        mIncrement = increment;
    }
    ChangeCurrentByOneFromLongPressCommand(View*v):ViewRunnable(v){}
    void run()override;
};

class CDROID_PUBLIC_API NumberPicker::BeginSoftInputOnLongPressCommand:public ViewRunnable {
public:
    BeginSoftInputOnLongPressCommand(View*v):ViewRunnable(v){}
    void run() override{
        ((NumberPicker*)mView)->performLongClick();
    }
};

class CDROID_PUBLIC_API NumberPicker::AccessibilityNodeProviderImpl:public AccessibilityNodeProvider {
private:
	static constexpr int UNDEFINED = INT_MIN;
    static constexpr int VIRTUAL_VIEW_ID_INCREMENT = 1;
    static constexpr int VIRTUAL_VIEW_ID_INPUT = 2;
    static constexpr int VIRTUAL_VIEW_ID_DECREMENT = 3;
    int mAccessibilityFocusedView = UNDEFINED;
    NumberPicker*mNP;
    friend NumberPicker;
private:
    void sendAccessibilityEventForVirtualText(int eventType);
    void sendAccessibilityEventForVirtualButton(int virtualViewId, int eventType,const std::string& text);
    void findAccessibilityNodeInfosByTextInChild(const std::string& searchedLowerCase, int virtualViewId,std::vector<AccessibilityNodeInfo*>& outResult);
    AccessibilityNodeInfo* createAccessibiltyNodeInfoForInputText( int left, int top, int right, int bottom);
    AccessibilityNodeInfo* createAccessibilityNodeInfoForVirtualButton(int virtualViewId,const std::string& text, int left, int top, int right, int bottom);
    AccessibilityNodeInfo* createAccessibilityNodeInfoForNumberPicker(int left, int top, int right, int bottom);
    bool hasVirtualDecrementButton();
    bool hasVirtualIncrementButton();
    std::string getVirtualDecrementButtonText()const;
    std::string getVirtualIncrementButtonText()const;
public:
    AccessibilityNodeProviderImpl(NumberPicker*);
    AccessibilityNodeInfo* createAccessibilityNodeInfo(int virtualViewId)override;
    std::vector<AccessibilityNodeInfo*> findAccessibilityNodeInfosByText(const std::string& searched, int virtualViewId);
    bool performAction(int virtualViewId, int action, Bundle* arguments)override;
    void sendAccessibilityEventForVirtualView(int virtualViewId, int eventType);
};
}//namespace
#endif
