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
#include <widget/numberpicker.h>
#include <core/cdroidefs.h>   // CDROID_PUBLIC_API (framework_styleable.h is this TU's first cdroid header)
#include <widget/framework_styleable.h>
#include <text/inputtype.h>
#include <core/inputmethodmanager.h>
#include <widget/editorinfo.h>
#include <view/accessibility/accessibilitymanager.h>
#include <core/color.h>
#include <content/Locale.h>
#include <content/numberformat.h>
#include <text/textutils.h>
#include <text/spannablestring.h>
#include <utils/mathutils.h>
#include <algorithm>
#include <cctype>
#include <memory>
#include <stdexcept>
#include <porting/cdlog.h>

//https://gitee.com/awang/WheelView/blob/master/src/com/wangjie/wheelview/WheelView.java

namespace cdroid{
using namespace cdroid::internal;

DECLARE_WIDGET2(NumberPicker, "android.widget.NumberPicker");

// AOSP's NumberPicker$CustomEditText (a static inner EditText subclass; AOSP also
// overrides onEditorAction to clearFocus() on IME_ACTION_DONE, which CDROID's
// EditText has no dispatch path for, so this is a plain EditText). Kept file-local
// (not in the header): it exists only so the <view class="android.widget.NumberPicker
// $CustomEditText"> tag in number_picker_material.xml / number_picker_with_selector_wheel.xml
// resolves. Registered under "NumberPicker$CustomEditText" — getInflater() strips the
// package prefix (text after the last '.') from "android.widget.NumberPicker$CustomEditText".
namespace {
class NumberPickerCustomEditText : public EditText {
public:
    NumberPickerCustomEditText(Context* context, const AttributeSet* attrs)
        : NumberPickerCustomEditText(context, attrs, 0) {}
    NumberPickerCustomEditText(Context* context, const AttributeSet* pAttrs, int defStyleAttr)
        : EditText(context, pAttrs, defStyleAttr) {}
};
} // namespace
DECLARE_WIDGET2(NumberPickerCustomEditText, "android.widget.NumberPicker$CustomEditText");

namespace {
// AOSP formatNumberWithLocale: String.format(Locale.getDefault(), "%d", value).
// The engine-backed NumberFormat localizes the DIGITS (ar ٠١٢, hi ०१٢), which
// the old std::to_string weakening never did. Formatters are cached per
// default-locale tag and rebuilt when the locale changes (CONFIG_LOCALE) —
// the wheel calls formatNumber every scroll frame.
struct LocaleFormatterCache {
    std::string tag;
    std::unique_ptr<cdroid::NumberFormat> plain;      // "%d"
    std::unique_ptr<cdroid::NumberFormat> twoDigit;   // "%02d"
};
static LocaleFormatterCache& formatterCache() {
    static LocaleFormatterCache cache;
    const std::string tag = Locale::getDefault().toLanguageTag();
    if (cache.tag != tag || cache.plain == nullptr) {
        cache.tag = tag;
        cache.plain = NumberFormat::getIntegerInstance(Locale::getDefault());
        cache.twoDigit = NumberFormat::getIntegerInstance(Locale::getDefault());
        cache.twoDigit->setMinimumIntegerDigits(2);
    }
    return cache;
}
static std::string formatNumberWithLocale(int value) {
    return formatterCache().plain->format(value);
}
// AOSP TwoDigitFormatter: locale-aware "%02d" (minutes "01".."59", ar "٠١").
static NumberPicker::Formatter sTwoDigitFormatter=[](int value){
    return formatterCache().twoDigit->format(value);
};
}
NumberPicker::NumberPicker(Context*ctx)
    :NumberPicker(ctx,nullptr){}

NumberPicker::NumberPicker(Context* context,const AttributeSet* atts)
    :NumberPicker(context,atts,cdroid::internal::R::attr::numberPickerStyle){
}

NumberPicker::NumberPicker(Context* context,const AttributeSet* attrs,int defStyleAttr)
  :LinearLayout(context,attrs, defStyleAttr){
    initView();
    // Framework attrs resolve typed via the NumberPicker styleable; CDROID-specific
    // attrs (textColor2/selectedTextSize/wheelItemCount/...) via NumberPickerCdroid —
    // both public in the framework arsc (0x01011000+ block), so binary AXML works.
    auto ta = context->obtainStyledAttributes(attrs, R::styleable::NumberPicker, defStyleAttr);
    // One NumberPickerCdroid TypedArray for the whole ctor (values are resolved
    // at obtain time; the getters below just pick them out, so a single array
    // replaces the seven per-attr obtainStyledAttributes calls).
    auto taCd = context->obtainStyledAttributes(attrs, R::styleable::NumberPickerCdroid);
    mHideWheelUntilFocused = ta->getBoolean(R::styleable::NumberPicker_hideWheelUntilFocused, false);
    mWrapSelectorWheelPreferred = taCd->getBoolean(R::styleable::NumberPickerCdroid_wrapSelectorWheel, mWrapSelectorWheelPreferred);
    mDividerDrawable = ta->getDrawable(R::styleable::NumberPicker_selectionDivider);
    if (mDividerDrawable) {
        mDividerDrawable->setCallback(this);
        mDividerDrawable->setLayoutDirection(getLayoutDirection());
        if (mDividerDrawable->isStateful()) {
            mDividerDrawable->setState(getDrawableState());
        }
    }
    mItemBackground =  ta->getDrawable(R::styleable::NumberPicker_itemBackground);
    if(mItemBackground){
        mItemBackground->setCallback(this);
        mItemBackground->setLayoutDirection(getLayoutDirection());
    }
    mOrder = ASCENDING;
    if(!isHorizontalMode()){
        mDividerThickness= ta->getDimensionPixelSize(R::styleable::NumberPicker_selectionDividerHeight,UNSCALED_DEFAULT_SELECTION_DIVIDER_HEIGHT);
        mDividerDistance = ta->getDimensionPixelSize(R::styleable::NumberPicker_selectionDividersDistance, UNSCALED_DEFAULT_SELECTION_DIVIDERS_DISTANCE);
    }else{
        mDividerThickness= ta->getDimensionPixelSize(R::styleable::NumberPicker_selectionDividerHeight, UNSCALED_DEFAULT_SELECTION_DIVIDER_HEIGHT);
        mDividerDistance = ta->getDimensionPixelSize(R::styleable::NumberPicker_selectionDividersDistance, UNSCALED_DEFAULT_SELECTION_DIVIDERS_DISTANCE);
    }
    mMinHeight = ta->getDimensionPixelSize(R::styleable::NumberPicker_internalMinHeight, SIZE_UNSPECIFIED);
    mMaxHeight = ta->getDimensionPixelSize(R::styleable::NumberPicker_internalMaxHeight, SIZE_UNSPECIFIED);
    
    mMinWidth = ta->getDimensionPixelSize(R::styleable::NumberPicker_internalMinWidth, SIZE_UNSPECIFIED);
    mMaxWidth = ta->getDimensionPixelSize(R::styleable::NumberPicker_internalMaxWidth, SIZE_UNSPECIFIED);

    if ((mMinWidth != SIZE_UNSPECIFIED) && (mMaxWidth != SIZE_UNSPECIFIED) && (mMinWidth > mMaxWidth) ){
        LOGE("minWidth(%d)  > maxWidth(%d)",mMinWidth,mMaxWidth);
    }
    // AOSP reads internalLayout as a resource id and inflates the int. The old
    // getString path broke under binary AXML: the style item is a reference and
    // getString rendered it as the arsc file path ("res/layout/..."), which the
    // string inflate path cannot open.
    // internalLayout is the single layout switch (element attr > theme style >
    // the vertical-button fallback). number_picker (vertical up/down buttons)
    // is the only non-wheel framework layout; anything else — the
    // Material/selector-wheel twins or an app's custom layout (e.g. an app
    // horizontal -/+ stepper built on @android:id/increment/decrement) —
    // means the wheel renders on this view's canvas.
    int layoutRes = (int)ta->getResourceId(R::styleable::NumberPicker_internalLayout, 0);
    if (layoutRes == 0) layoutRes = R::layout::number_picker;
    setWheelItemCount(taCd->getInt(R::styleable::NumberPickerCdroid_wheelItemCount, mWheelItemCount));
    LayoutInflater::from(mContext)->inflate(layoutRes,this);
    // Wheel vs buttons, decided by what the layout actually supplies: a layout
    // with the increment/decrement button views is a button layout (the
    // framework number_picker, or an app's custom stepper via
    // android:internalLayout); a button-less layout (the Material/selector
    // wheel twins, an app wheel layout) renders the canvas wheel. A
    // wheelItemCount != default still forces the wheel (dreame-style layouts).
    mHasSelectorWheel = (findViewById(R::id::increment) == nullptr)
            || (findViewById(R::id::decrement) == nullptr)
            || (mWheelItemCount != DEFAULT_WHEEL_ITEM_COUNT);
    setWidthAndHeight();
    mComputeMaxWidth = (mMaxWidth == SIZE_UNSPECIFIED);
    mVirtualButtonPressedDrawable = ta->getDrawable(R::styleable::NumberPicker_virtualButtonPressedDrawable);
    // AOSP parity: the ripple animates its frames through the callback —
    // without it the manually-drawn press feedback stays on frame 0 (invisible).
    if (mVirtualButtonPressedDrawable) mVirtualButtonPressedDrawable->setCallback(this);
    setWillNotDraw(false);

    mInputText =(EditText*)findViewById(R::id::numberpicker_input);

    View::OnClickListener onClick= [this](View& v) {
        hideSoftInput();
        mInputText->clearFocus();
        if (v.getId() == R::id::increment) {
            changeValueByOne(true);
        } else {
            changeValueByOne(false);
        }
    };
    View::OnLongClickListener onLongClick{[this](View& v) {
        hideSoftInput();
        mInputText->clearFocus();
        if (v.getId() == R::id::increment) {
            postChangeCurrentByOneFromLongPress(true, 0);
        } else {
            postChangeCurrentByOneFromLongPress(false, 0);
        }
        return true;
    }};
    if(!mHasSelectorWheel){
        mIncrementButton =(ImageButton*)findViewById(R::id::increment);
        mDecrementButton =(ImageButton*)findViewById(R::id::decrement);
        if(mIncrementButton){
            mIncrementButton->setOnClickListener(onClick);
            mIncrementButton->setOnLongClickListener(onLongClick);
        }
        if(mDecrementButton){
            mDecrementButton->setOnClickListener(onClick);
            mDecrementButton->setOnLongClickListener(onLongClick);
        }
    }else{
        mIncrementButton = nullptr;
        mDecrementButton = nullptr;
    }

    // AOSP ctor (NumberPicker.java:777-778): the input accepts digits only and
    // the IME shows the number panel with a DONE action. Without this the input
    // keeps the EditText default (TEXT class + TextKeyListener): an ENTER from
    // the soft keyboard walks the text path and inserts '\n' — the single-line
    // edit box turns multi-line (Android never shows this because the number
    // pad + IME_ACTION_DONE produce no newline).
    mInputTextFilter.mOwner = this;   // Java inner-class outer reference
    mInputText->setInputType(EditorInfo::TYPE_CLASS_NUMBER);
    mInputText->setImeOptions(EditorInfo::IME_ACTION_DONE);
    /* AOSP ctor (NumberPicker.java:763-776): focus wiring + the InputTextFilter.
       The old port hard-disabled the input (setEnabled(false) +
       setFocusable(false) - nowhere in AOSP): the input never joined
       addFocusables, could not take focus, and typed digits never committed
       (focus-loss validation). AOSP instead:
         gain  -> selectAll
         loss  -> setSelection(0,0) + validateInputTextView
         edits -> InputTextFilter (max-value cap / displayed-value prefix). */
    mInputText->setOnFocusChangeListener(
            [this, alive = getAliveFlag()](View& v, bool hasFocus) {
        // Liveness rides the base View handle: lock() fails only after the
        // picker is fully destroyed (never during its own teardown, where
        // the early flip below already bails us out).
        auto flag = alive.lock();
        if (!flag || !*flag) return;   // dying picker: no teardown-time validation
        if (hasFocus) {
            mInputText->selectAll();
        } else {
            mInputText->setSelection(0, 0);
            validateInputTextView(&v);
        }
    });
    mInputText->setFilters({ &mInputTextFilter });
    mUpdateInputTextInFling = taCd->getBoolean(R::styleable::NumberPickerCdroid_updateInputTextInFling, mUpdateInputTextInFling);
    mTextAlign = mInputText->getGravity();
    mTextSize2 = mInputText->getTextSize();
    mTypeface = Typeface::create(ta->getString(R::styleable::NumberPicker_fontFamily),Typeface::NORMAL);
    {
        auto selectedTypeface = Typeface::create(taCd->getString(R::styleable::NumberPickerCdroid_selectedfontFamily),Typeface::NORMAL);
        if(selectedTypeface!=nullptr){
            setSelectedTypeface(selectedTypeface);
        }
    }
    //ViewConfiguration configuration = ViewConfiguration::get(context);
    setTextSize(ta->getDimensionPixelSize(R::styleable::NumberPicker_textSize,mTextSize));
    // selectedTextSize (NumberPickerCdroid): explicit value wins, else default to textSize
    // (the old "textSize2" name read was dead — that attr was never declared anywhere).
    mTextSize2 = taCd->getDimensionPixelSize(R::styleable::NumberPickerCdroid_selectedTextSize, mTextSize);
    setSelectedTextSize(mTextSize2);
    // AOSP derives the wheel paint's default color from the input's THEMED
    // text color (NumberPicker ctor: mInputText.getTextColors().getColorForState(
    // ENABLED_STATE_SET, Color.WHITE)); a hardcoded white painted invisible
    // neighbor values on light themes. An explicit android:textColor still wins.
    if (ta && ta->hasValue(R::styleable::NumberPicker_textColor)) {
        setTextColor(ta->getColor(R::styleable::NumberPicker_textColor, 0xFFFFFFFF));
    } else {
        auto colors = mInputText->getTextColors();
        setTextColor(colors
                ? colors->getColorForState(StateSet::get(StateSet::VIEW_STATE_ENABLED), 0xFFFFFFFF)
                : (int)0xFFFFFFFF);
    }
    setTextColor(mTextColor, taCd->getColor(R::styleable::NumberPickerCdroid_textColor2, mTextColor));
    // selectedTextColor: an explicit XML attr wins. Otherwise derive it from the
    // input text's THEMED colors — and read them BEFORE any setSelectedTextColor
    // call, because setSelectedTextColor() also does mInputText->setTextColor(),
    // which replaces the themed ColorStateList with a flat color. The old order
    // (set from attr with default 0 first, then re-read from mInputText) made
    // the absent-attr case fall back to that transparent 0 — the static center
    // value turned invisible.
    if (taCd && taCd->hasValue(R::styleable::NumberPickerCdroid_selectedTextColor)) {
        setSelectedTextColor(taCd->getColor(R::styleable::NumberPickerCdroid_selectedTextColor, 0));
    } else {
        auto colors = mInputText->getTextColors();
        if (colors && colors->isStateful())
            setSelectedTextColor(colors->getColorForState(StateSet::get(StateSet::VIEW_STATE_ENABLED), mInputTextColor));
        else
            setSelectedTextColor(mInputText->getCurrentTextColor());
    }
    
    mSelectorWheelPaint.setTypeface(mInputText->getTypeface());
    mSelectorWheelPaint.setTextSize(mTextSize);
    
    updateInputTextView();

    // min → max → value: setValueInternal clamps to [min,max], so setting the
    // value first would clamp it to the initial [0,0] range and the XML
    // android:value would be lost (value=7, min=1, max=12 ended up as 1).
    setMinValue(ta->getInt(R::styleable::NumberPicker_min, 0));
    setMaxValue(ta->getInt(R::styleable::NumberPicker_max, 0));
    setValue(ta->getInt(R::styleable::NumberPicker_value, 0));

    // displayedValues has no XML attr (not in AOSP, declared nowhere, no layout uses
    // it) — set programmatically via setDisplayedValues() only. The old name-based
    // getArray read is gone (dead under binary AXML).
    std::vector<std::string>displayedValues;
    const int valueCount = std::abs(getMinValue()-getMaxValue())+1;
    if(displayedValues.size()){
        if(displayedValues.size()==valueCount)
            setDisplayedValues(displayedValues);
        LOGW_IF(displayedValues.size()!=valueCount,"displayedValues %d,value(%d,%d)",displayedValues.size(),mMinValue,mMaxValue);
    }

    updateWrapSelectorWheel();
    LOGV("%p:%d textSize=%d,%d",this,mID,mTextSize,mTextSize2);
    if(getFocusable()==View::FOCUSABLE_AUTO){
        setFocusable(int(View::FOCUSABLE));
        setFocusableInTouchMode(true);
    }
}

void NumberPicker::onDetachedFromWindow() {
    // AOSP NumberPicker.java:1612: purge the delayed wheel commands when the
    // picker detaches — the command objects are ViewRunnables posted on the
    // window handler; without this they (and their captured picker state)
    // keep firing past the detach edge.
    LinearLayout::onDetachedFromWindow();
    removeAllCallbacks();
}

NumberPicker::~NumberPicker(){
    /* FIRST, as before: the input's focus listener bails on a dying picker.
     * The flip now goes through the base View token (getAliveFlag), so the
     * ~ViewGroup child-removal window is covered too — the base flag would
     * otherwise only drop at the top of ~View. */
    if (auto alive = getAliveFlag().lock()) *alive = false;
    delete mPressedStateHelper;
    delete mDividerDrawable;
    delete mItemBackground;
    delete mVirtualButtonPressedDrawable;
    delete mBeginSoftInputOnLongPressCommand;
    delete mChangeCurrentByOneFromLongPressCommand;
    delete mFlingScroller;
    delete mAdjustScroller;
    delete mAccessibilityNodeProvider;
    for(auto d:mDisplayedDrawables)delete d;
}

bool NumberPicker::isHorizontalMode()const{
    return getOrientation() == HORIZONTAL;
}

bool NumberPicker::isAscendingOrder()const{
    return mOrder == ASCENDING;
}

static float dpToPx(float dp){
    return dp;
}

void NumberPicker::setWidthAndHeight() {
    if (isHorizontalMode()) {
        mMinHeight = SIZE_UNSPECIFIED;
        mMaxHeight = (int) dpToPx(DEFAULT_MIN_WIDTH);
        mMinWidth = (int) dpToPx(DEFAULT_MAX_HEIGHT);
        mMaxWidth = SIZE_UNSPECIFIED;
    } else {
        mMinHeight = SIZE_UNSPECIFIED;
        mMaxHeight = (int) dpToPx(DEFAULT_MAX_HEIGHT);
        mMinWidth = (int) dpToPx(DEFAULT_MIN_WIDTH);
        mMaxWidth = SIZE_UNSPECIFIED;
    }
}

void NumberPicker::setOrientation(int orientation) {
    //if(orientation!=getOrientation())
    LinearLayout::setOrientation(orientation);
    setWidthAndHeight();
    requestLayout();
}

void NumberPicker::setWheelItemCount(int count) {
    LOGE_IF(count<1,"Wheel item count must be >= 1");
    mRealWheelItemCount = count;
    mWheelItemCount = std::max(count, (int)DEFAULT_WHEEL_ITEM_COUNT);
    mWheelMiddleItemIndex = mWheelItemCount / 2;
    mSelectorIndices.resize(mWheelItemCount);
}

const DecelerateInterpolator sDecelerateInterpolator(2.5);

void NumberPicker::initView(){
    ViewConfiguration&config= ViewConfiguration::get(mContext);
    mDisplayedDrawableCount = 0;
    mDisplayedDrawableSize = 0;
    mInputText = nullptr;
    mIncrementButton= nullptr;
    mDecrementButton= nullptr;
    mOnValueChangeListener = nullptr;
    mFormatter = nullptr;
    mOnScrollListener.onScrollStateChange = nullptr;
    mScrollState = OnScrollListener::SCROLL_STATE_IDLE;
    mTextSize   = 24;
    mItemSpacing= 0;
    mTextSize2 = 24;
    mEndDividerEnd = 0;
    mStartDividerStart= 0;
    mInputTextColor = 0xFFFFFFFF;
    mTypeface = nullptr;
    mComputeMaxWidth  = false;
    mHasSelectorWheel = false;
    mItemBackground = nullptr;
    mVirtualButtonPressedDrawable = nullptr;
    mBeginSoftInputOnLongPressCommand = nullptr;
    mChangeCurrentByOneFromLongPressCommand = nullptr;
    mWheelMiddleItemIndex = 0;
    mDividerDrawable  = nullptr;
    mDividerThickness =2;
    mDividerType = SIDE_LINES;
    mLastHandledDownDpadKeyCode = -1;
    mWrapSelectorWheel= false;
    mWrapSelectorWheelPreferred = true;
    mUpdateInputTextInFling = false;
    mIgnoreMoveEvents  = false;
    mPerformClickOnTap = false;
    mIncrementVirtualButtonPressed = false;
    mDecrementVirtualButtonPressed = false;
    mPreviousScrollerY   = 0;
    mCurrentScrollOffset = 0;
    mInitialScrollOffset = INT_MIN;
    mLongPressUpdateInterval = DEFAULT_LONG_PRESS_UPDATE_INTERVAL;
    mMinHeight = SIZE_UNSPECIFIED;
    mMaxHeight = SIZE_UNSPECIFIED;
    mMinWidth  = SIZE_UNSPECIFIED;
    mMaxWidth  = SIZE_UNSPECIFIED;
    mValue    = 0;
    mMinValue = 0;
    mMaxValue = 0;
    mPressedStateHelper = new PressedStateHelper(this);
    mInputTextGapHeight = 0;
    mSelectorElementSize = 1;//avoid divide by zero.
    mDividerDistance =UNSCALED_DEFAULT_SELECTION_DIVIDERS_DISTANCE;
    mVelocityTracker = nullptr;
    mAccessibilityNodeProvider = nullptr;

    mTouchSlop = config.getScaledTouchSlop();
    mMinimumFlingVelocity = config.getScaledMinimumFlingVelocity();
    mMaximumFlingVelocity = config.getScaledMaximumFlingVelocity()/ SELECTOR_MAX_FLING_VELOCITY_ADJUSTMENT;
    mFlingScroller  = new Scroller(getContext(), nullptr, true);
    mAdjustScroller = new Scroller(getContext(), &sDecelerateInterpolator);
    mComputeMaxWidth = (mMaxWidth == SIZE_UNSPECIFIED);
    mHideWheelUntilFocused = false;
    mWheelItemCount = DEFAULT_WHEEL_ITEM_COUNT;
    mRealWheelItemCount= DEFAULT_WHEEL_ITEM_COUNT;
    mSelectorIndices.resize(mWheelItemCount);
}

void NumberPicker::onLayout(bool changed, int left, int top, int width, int height){
    if (!mHasSelectorWheel&&mIncrementButton&&mDecrementButton) {
        if(!isHorizontalMode()){
            const int btnh = mIncrementButton->getMeasuredHeight();
            mIncrementButton->layout( 0, 0, width, btnh);
            mDecrementButton->layout( 0, height - btnh, width, btnh);
        }else{
            // Stepper order: - on the leading edge, + on the trailing one
            // (number_picker_horz declares its children in the same order).
            const int incw = mIncrementButton->getMeasuredWidth();
            const int decw = mDecrementButton->getMeasuredWidth();
            if(isLayoutRtl()){
                mIncrementButton->layout( 0, 0, incw, height);
                mDecrementButton->layout( width - decw, 0, decw, height);
            }else{
                mDecrementButton->layout( 0, 0, decw, height);
                mIncrementButton->layout( width - incw, 0, incw, height);
            }
        }
    }
    const int msrdWdth = getMeasuredWidth();
    const int msrdHght = getMeasuredHeight();

    // Input text centered horizontally.
    const int inptTxtMsrdWdth = mInputText->getMeasuredWidth();
    const int inptTxtMsrdHght = mInputText->getMeasuredHeight();
    const int inptTxtLeft= (msrdWdth - inptTxtMsrdWdth) /2;
    const int inptTxtTop = (msrdHght - inptTxtMsrdHght)/2;

    mInputText->layout(inptTxtLeft, inptTxtTop, inptTxtMsrdWdth, inptTxtMsrdHght);
    mInputTextCenter = (isHorizontalMode()?getWidth():getHeight())/2;
    if (changed) { // need to do all this when we know our size
        initializeSelectorWheel();
        initializeFadingEdges();
        if(isHorizontalMode()){
            // Divider slot = one selector element (ShawnLin), never the
            // fill_parent input width — that drove the dividers to the view
            // edges and left the selected slot spanning the whole picker.
            const int w = mSelectorElementSize;
            if(w > mDividerDistance) mDividerDistance = w;
            mStartDividerStart = (getWidth() - mDividerDistance)/2 - mDividerThickness;
            mEndDividerEnd= mStartDividerStart + mDividerDistance + 2*mDividerThickness;
            mInputText->layout((msrdWdth - w) /2, inptTxtTop,w, inptTxtMsrdHght);
        }else{
            const int h = std::max(inptTxtMsrdHght,mSelectorElementSize);
            if(h > mDividerDistance) mDividerDistance = h;
            mStartDividerStart = (getHeight() - mDividerDistance)/2 - mDividerThickness;
            mEndDividerEnd = mStartDividerStart + mDividerDistance+2*mDividerThickness;
        }
    }
}

void NumberPicker::onMeasure(int widthMeasureSpec, int heightMeasureSpec){
    if (!mHasSelectorWheel) {
        LinearLayout::onMeasure(widthMeasureSpec, heightMeasureSpec);
        return;
    }
    // Try greedily to fit the max width and height.
    const int newWidthMeasureSpec = makeMeasureSpec(widthMeasureSpec, mMaxWidth);
    const int newHeightMeasureSpec = makeMeasureSpec(heightMeasureSpec, mMaxHeight);
    LinearLayout::onMeasure(newWidthMeasureSpec, newHeightMeasureSpec);
    // Flag if we are measured with width or height less than the respective min.
    const int widthSize = resolveSizeAndStateRespectingMinSize(mMinWidth, getMeasuredWidth(),
                widthMeasureSpec);
    const int heightSize = resolveSizeAndStateRespectingMinSize(mMinHeight, getMeasuredHeight(),
                heightMeasureSpec);
    setMeasuredDimension(widthSize, heightSize);
}


bool NumberPicker::moveToFinalScrollerPosition(Scroller* scroller) {
    scroller->forceFinished(true);
    if(isHorizontalMode()){
        int amountToScroll = scroller->getFinalX() - scroller->getCurrX();
        int futureScrollOffset = (mCurrentScrollOffset + amountToScroll) % mSelectorElementSize;
        int overshootAdjustment = mInitialScrollOffset - futureScrollOffset;

        int reduced = amountToScroll%mSelectorElementSize;
        if(reduced < 0) reduced += mSelectorElementSize;
        if (overshootAdjustment != 0) {
            if (std::abs(overshootAdjustment) > mSelectorElementSize / 2) {
                if (overshootAdjustment > 0) {
                    overshootAdjustment -= mSelectorElementSize;
                } else {
                    overshootAdjustment += mSelectorElementSize;
                }
            }
            amountToScroll += overshootAdjustment;
            scrollBy(reduced + overshootAdjustment/*amountToScroll*/, 0);
            return true;
        }
    }else{
        int amountToScroll = scroller->getFinalY() - scroller->getCurrY();
        int futureScrollOffset = (mCurrentScrollOffset + amountToScroll) % mSelectorElementSize;
        int overshootAdjustment = mInitialScrollOffset - futureScrollOffset;

        int reduced = amountToScroll%mSelectorElementSize;
        if(reduced < 0) reduced += mSelectorElementSize;
        if (overshootAdjustment != 0) {
            if (std::abs(overshootAdjustment) > mSelectorElementSize / 2) {
                if (overshootAdjustment > 0) {
                    overshootAdjustment -= mSelectorElementSize;
                } else {
                    overshootAdjustment += mSelectorElementSize;
                }
            }
            amountToScroll += overshootAdjustment;
            scrollBy(0, reduced + overshootAdjustment/*amountToScroll*/);
            return true;
        }
    }
    return false;
}

bool NumberPicker::onInterceptTouchEvent(MotionEvent& event){
    const int action = event.getActionMasked();
    if (!mHasSelectorWheel || !isEnabled() ||(action!=MotionEvent::ACTION_DOWN)) {
        return false;
    }
    mIgnoreMoveEvents = false;
    mPerformClickOnTap = false;
    removeAllCallbacks();
    hideSoftInput();   // AOSP :908 — a fresh gesture parks the field before the tap decides
    if(isHorizontalMode()){
        mLastDownOrMoveEventX = mLastDownEventX = event.getX();
        mLastDownEventTime = event.getEventTime();

        // Handle pressed state before any state change.
        if (mLastDownEventX < mStartDividerStart) {
            if (mScrollState == OnScrollListener::SCROLL_STATE_IDLE) {
                mPressedStateHelper->buttonPressDelayed(PressedStateHelper::BUTTON_DECREMENT);
            }
        } else if (mLastDownEventX > mEndDividerEnd) {
            if (mScrollState == OnScrollListener::SCROLL_STATE_IDLE) {
                mPressedStateHelper->buttonPressDelayed(PressedStateHelper::BUTTON_INCREMENT);
            }
        }
        // Make sure we support flinging inside scrollables.
        getParent()->requestDisallowInterceptTouchEvent(true);
        if (!mFlingScroller->isFinished()) {
            mFlingScroller->forceFinished(true);
            mAdjustScroller->forceFinished(true);
            onScrollerFinished(mFlingScroller);
            onScrollStateChange(OnScrollListener::SCROLL_STATE_IDLE);
        } else if (!mAdjustScroller->isFinished()) {
            mFlingScroller->forceFinished(true);
            mAdjustScroller->forceFinished(true);
            onScrollerFinished(mAdjustScroller);
        } else if (mLastDownEventX< mStartDividerStart) {
            postChangeCurrentByOneFromLongPress(false, ViewConfiguration::getLongPressTimeout());
        } else if (mLastDownEventX > mEndDividerEnd) {
            postChangeCurrentByOneFromLongPress(true, ViewConfiguration::getLongPressTimeout());
        } else{
            mPerformClickOnTap = true;
            postBeginSoftInputOnLongPressCommand();
        }
    }else{
        mLastDownOrMoveEventY = mLastDownEventY = event.getY();
        // Handle pressed state before any state change.
        if (mLastDownEventY < mStartDividerStart) {
            if (mScrollState == OnScrollListener::SCROLL_STATE_IDLE) {
                mPressedStateHelper->buttonPressDelayed(PressedStateHelper::BUTTON_DECREMENT);
            }
        } else if (mLastDownEventY > mEndDividerEnd) {
            if (mScrollState == OnScrollListener::SCROLL_STATE_IDLE) {
                mPressedStateHelper->buttonPressDelayed(PressedStateHelper::BUTTON_INCREMENT);
            }
        }
        // Make sure we support flinging inside scrollables.
        getParent()->requestDisallowInterceptTouchEvent(true);
        if (!mFlingScroller->isFinished()) {
            mFlingScroller->forceFinished(true);
            mAdjustScroller->forceFinished(true);
            onScrollerFinished(mFlingScroller);
            onScrollStateChange(OnScrollListener::SCROLL_STATE_IDLE);
        } else if (!mAdjustScroller->isFinished()) {
            mFlingScroller->forceFinished(true);
            mAdjustScroller->forceFinished(true);
            onScrollerFinished(mAdjustScroller);
        } else if (mLastDownEventY < mStartDividerStart) {
            postChangeCurrentByOneFromLongPress(false, ViewConfiguration::getLongPressTimeout());
        } else if (mLastDownEventY > mEndDividerEnd) {
            postChangeCurrentByOneFromLongPress(true, ViewConfiguration::getLongPressTimeout());
        } else{
            mPerformClickOnTap = true;
            postBeginSoftInputOnLongPressCommand();
        }        
    }//endif isHorizontalMode
    return true;
}

bool NumberPicker::onTouchEvent(MotionEvent& event){
    if (!isEnabled() || !mHasSelectorWheel) {
        return false;
    }
    if (mVelocityTracker == nullptr) mVelocityTracker = VelocityTracker::obtain();

    mVelocityTracker->addMovement(event);
    const int action = event.getActionMasked();
    switch (action) {
    case MotionEvent::ACTION_MOVE:
        if (isHorizontalMode()) {
            const float currentMoveX = event.getX();
            if (mScrollState != OnScrollListener::SCROLL_STATE_TOUCH_SCROLL) {
                int deltaDownX = (int) std::abs(currentMoveX - mLastDownEventX);
                if (deltaDownX > mTouchSlop) {
                    removeAllCallbacks();
                    onScrollStateChange(OnScrollListener::SCROLL_STATE_TOUCH_SCROLL);
                }
            } else {
                int deltaMoveX = (int) ((currentMoveX - mLastDownOrMoveEventX));
                scrollBy(deltaMoveX, 0);
                invalidate();
            }
            mLastDownOrMoveEventX = currentMoveX;
        }else{
            const float currentMoveY = event.getY();
            if (mScrollState != OnScrollListener::SCROLL_STATE_TOUCH_SCROLL) {
                const int deltaDownY = (int) std::abs(currentMoveY - mLastDownEventY);
                if (deltaDownY > mTouchSlop) {
                    removeAllCallbacks();
                    onScrollStateChange(OnScrollListener::SCROLL_STATE_TOUCH_SCROLL);
                }
            } else {
                const int deltaMoveY = (int) ((currentMoveY - mLastDownOrMoveEventY));
                scrollBy(0, deltaMoveY);
                invalidate();
            }
            mLastDownOrMoveEventY = currentMoveY;
        }
        break;
    case MotionEvent::ACTION_CANCEL:
        ensureScrollWheelAdjusted();
        onScrollStateChange(OnScrollListener::SCROLL_STATE_IDLE);
        removeBeginSoftInputCommand();
        removeChangeCurrentByOneFromLongPress();
        mPressedStateHelper->cancel();
        // AOSP leaks this and leans on GC; CDROID has none — return the tracker.
        mVelocityTracker->recycle();
        mVelocityTracker = nullptr;
        break;
    case MotionEvent::ACTION_UP:
        removeBeginSoftInputCommand();
        removeChangeCurrentByOneFromLongPress();
        mPressedStateHelper->cancel();
        mVelocityTracker->computeCurrentVelocity(1000, mMaximumFlingVelocity);
        if(isHorizontalMode()){
            const int initialVelocity = (int) mVelocityTracker->getXVelocity();
            if (std::abs(initialVelocity) > mMinimumFlingVelocity) {
                fling(initialVelocity);
                onScrollStateChange(OnScrollListener::SCROLL_STATE_FLING);
            } else {
                const int eventX = (int) event.getX();
                const int deltaMoveX = (int) std::abs(eventX - mLastDownEventX);
                if (deltaMoveX <= mTouchSlop) {
                    if( mPerformClickOnTap ){
                        mPerformClickOnTap = false;
                        performClick();
                        if ( (mScrollState != OnScrollListener::SCROLL_STATE_TOUCH_SCROLL) && mOnClickListener &&
                             (mLastDownEventX >= mStartDividerStart && mLastDownEventX <= mEndDividerEnd)) {
                            mOnClickListener(*this);
                        }
                    }else{
                        int selectorIndexOffset = (eventX / mSelectorElementSize) - mWheelMiddleItemIndex;
                        if (selectorIndexOffset > 0) {
                            changeValueByOne(true);
                            mPressedStateHelper->buttonTapped(PressedStateHelper::BUTTON_INCREMENT);
                        } else if (selectorIndexOffset < 0) {
                            changeValueByOne(false);
                            mPressedStateHelper->buttonTapped(PressedStateHelper::BUTTON_DECREMENT);
                        } else {
                            ensureScrollWheelAdjusted();
                        }
                    }
               
                } else {
                    ensureScrollWheelAdjusted();
                }
                onScrollStateChange(OnScrollListener::SCROLL_STATE_IDLE);
            }
         }else{
            const int initialVelocity = (int) mVelocityTracker->getYVelocity();
            if (std::abs(initialVelocity) > mMinimumFlingVelocity) {
                fling(initialVelocity);
                onScrollStateChange(OnScrollListener::SCROLL_STATE_FLING);
            } else {
                const int eventY = (int) event.getY();
                const int deltaMoveY = (int) std::abs(eventY - mLastDownEventY);
                if (deltaMoveY <= mTouchSlop){
                    if( mPerformClickOnTap ){
                        mPerformClickOnTap = false;
                        performClick();
                        if ( (mScrollState != OnScrollListener::SCROLL_STATE_TOUCH_SCROLL) && mOnClickListener &&
                             (mLastDownEventY >= mStartDividerStart && mLastDownEventY <= mEndDividerEnd)) {
                            mOnClickListener(*this);
                        }
                    }else{
                        int selectorIndexOffset = (eventY / mSelectorElementSize) - mWheelMiddleItemIndex;
                        if (selectorIndexOffset > 0) {
                            changeValueByOne(true);
                            mPressedStateHelper->buttonTapped(PressedStateHelper::BUTTON_INCREMENT);
                        } else if (selectorIndexOffset < 0) {
                            changeValueByOne(false);
                            mPressedStateHelper->buttonTapped(PressedStateHelper::BUTTON_DECREMENT);
                        }else{
                            ensureScrollWheelAdjusted();
                        }
                    }
                }else{
                    ensureScrollWheelAdjusted();
                }
                onScrollStateChange(OnScrollListener::SCROLL_STATE_IDLE);
            }
        }
        mVelocityTracker->recycle();
        mVelocityTracker = nullptr;
        break;
    }//end switch
    return true;
}

bool NumberPicker::dispatchTouchEvent(MotionEvent& event){
    const int action = event.getActionMasked();
    switch (action) {
    case MotionEvent::ACTION_CANCEL:
    case MotionEvent::ACTION_UP:
        removeAllCallbacks();
        break;
    }
    return LinearLayout::dispatchTouchEvent(event);
}

bool NumberPicker::dispatchKeyEvent(KeyEvent& event){
    const int keyCode = event.getKeyCode();
    switch (keyCode) {
    case KeyEvent::KEYCODE_DPAD_CENTER:
    case KeyEvent::KEYCODE_ENTER:
        removeAllCallbacks();
        break;
    case KeyEvent::KEYCODE_DPAD_DOWN:
    case KeyEvent::KEYCODE_DPAD_UP:
        if(!mHasSelectorWheel){
            break;
        }
        switch (event.getAction()) {
        case KeyEvent::ACTION_DOWN:
            if (mWrapSelectorWheel || ((keyCode == KeyEvent::KEYCODE_DPAD_DOWN)
                    ? getValue() < getMaxValue() : getValue() > getMinValue())) {
            requestFocus();
            mLastHandledDownDpadKeyCode = keyCode;
            removeAllCallbacks();
            changeValueByOne(keyCode == KeyEvent::KEYCODE_DPAD_DOWN);
            return true;
        }break;
        case KeyEvent::ACTION_UP:
            if (mLastHandledDownDpadKeyCode == keyCode) {
                mLastHandledDownDpadKeyCode = -1;
                return true;
            }break;
        }
    }
    return LinearLayout::dispatchKeyEvent(event);
}

bool NumberPicker::dispatchHoverEvent(MotionEvent& event) {
    if (!mHasSelectorWheel) {
        return LinearLayout::dispatchHoverEvent(event);
    }

    if (AccessibilityManager::getInstance(mContext).isEnabled()) {
        const int eventY = (int) event.getY();
        int hoveredVirtualViewId;
        if (eventY < mStartDividerStart) {
            hoveredVirtualViewId = AccessibilityNodeProviderImpl::VIRTUAL_VIEW_ID_DECREMENT;
        } else if (eventY > mEndDividerEnd) {
            hoveredVirtualViewId = AccessibilityNodeProviderImpl::VIRTUAL_VIEW_ID_INCREMENT;
        } else {
            hoveredVirtualViewId = AccessibilityNodeProviderImpl::VIRTUAL_VIEW_ID_INPUT;
        }
        const int action = event.getActionMasked();
        AccessibilityNodeProviderImpl* provider =(AccessibilityNodeProviderImpl*) getAccessibilityNodeProvider();
        switch (action) {
            case MotionEvent::ACTION_HOVER_ENTER: {
                provider->sendAccessibilityEventForVirtualView(hoveredVirtualViewId, AccessibilityEvent::TYPE_VIEW_HOVER_ENTER);
                mLastHoveredChildVirtualViewId = hoveredVirtualViewId;
                provider->performAction(hoveredVirtualViewId, AccessibilityNodeInfo::ACTION_ACCESSIBILITY_FOCUS, nullptr);
            } break;
            case MotionEvent::ACTION_HOVER_MOVE: {
                if (mLastHoveredChildVirtualViewId != hoveredVirtualViewId
                        && mLastHoveredChildVirtualViewId != View::NO_ID) {
                    provider->sendAccessibilityEventForVirtualView( mLastHoveredChildVirtualViewId, AccessibilityEvent::TYPE_VIEW_HOVER_EXIT);
                    provider->sendAccessibilityEventForVirtualView(hoveredVirtualViewId, AccessibilityEvent::TYPE_VIEW_HOVER_ENTER);
                    mLastHoveredChildVirtualViewId = hoveredVirtualViewId;
                    provider->performAction(hoveredVirtualViewId, AccessibilityNodeInfo::ACTION_ACCESSIBILITY_FOCUS, nullptr);
                }
            } break;
            case MotionEvent::ACTION_HOVER_EXIT: {
                provider->sendAccessibilityEventForVirtualView(hoveredVirtualViewId, AccessibilityEvent::TYPE_VIEW_HOVER_EXIT);
                mLastHoveredChildVirtualViewId = View::NO_ID;
            } break;
        }
    }

    return false;
}

void NumberPicker::computeScroll() {
    Scroller* scroller = mFlingScroller;
    if (scroller->isFinished()) {
        scroller = mAdjustScroller;
        if (scroller->isFinished()) {
            return;
        }
    }
    scroller->computeScrollOffset();
    if(isHorizontalMode()){
        const int currentScrollerX = scroller->getCurrX();
        if (mPreviousScrollerX == 0) {
            mPreviousScrollerX = scroller->getStartX();
        }
        scrollBy(currentScrollerX - mPreviousScrollerX, 0);
        mPreviousScrollerX = currentScrollerX;
    }else{
        const int currentScrollerY = scroller->getCurrY();
        if (mPreviousScrollerY == 0) {
            mPreviousScrollerY = scroller->getStartY();
        }
        scrollBy(0, currentScrollerY - mPreviousScrollerY);
        mPreviousScrollerY = currentScrollerY;
    }
    if (scroller->isFinished()) {
        onScrollerFinished(scroller);
    } else {
        invalidate();
    }
}

void NumberPicker::setEnabled(bool enabled) {
    ViewGroup::setEnabled(enabled);
    if(!mHasSelectorWheel){
        if(mIncrementButton)mIncrementButton->setEnabled(enabled);
        if(mDecrementButton)mDecrementButton->setEnabled(enabled);
    }
    mInputText->setEnabled(enabled);
}

void NumberPicker::scrollBy(int x, int y){
    std::vector<int>&selectorIndices = mSelectorIndices;
    const int startScrollOffset = mCurrentScrollOffset;
    const int gap = mSelectorElementSize/2;
    const int xy = isHorizontalMode() ? x : y;
    if (isAscendingOrder()) {
        if (!mWrapSelectorWheel && xy > 0
                && selectorIndices[mWheelMiddleItemIndex] <= mMinValue) {//changed from <=--><,make items wrapable
            mCurrentScrollOffset = mInitialScrollOffset;
            return;
        }
        if (!mWrapSelectorWheel && xy < 0
                && selectorIndices[mWheelMiddleItemIndex] >= mMaxValue) {
            mCurrentScrollOffset = mInitialScrollOffset;
            return;
        }
    } else {
        if (!mWrapSelectorWheel && xy > 0
                && selectorIndices[mWheelMiddleItemIndex] >= mMaxValue) {//changed from >=-->>,make items wrapable
            mCurrentScrollOffset = mInitialScrollOffset;
            return;
        }
        if (!mWrapSelectorWheel && xy < 0
                && selectorIndices[mWheelMiddleItemIndex] <= mMinValue) {
            mCurrentScrollOffset = mInitialScrollOffset;
            return;
        }
    }
    mCurrentScrollOffset += xy;
    int loop1=0,loop2=0;
    int oldCurrentScrollOffset= mCurrentScrollOffset;
    while (mCurrentScrollOffset - mInitialScrollOffset >  gap) {
        mCurrentScrollOffset -= mSelectorElementSize;
        if(isAscendingOrder())
            decrementSelectorIndices(selectorIndices);
        else
            incrementSelectorIndices(selectorIndices);loop1++;
        setValueInternal(selectorIndices[mWheelMiddleItemIndex], true);
        if (!mWrapSelectorWheel && (selectorIndices[mWheelMiddleItemIndex] <= mMinValue)) {
            mCurrentScrollOffset = mInitialScrollOffset;
        }
    }

    while (mCurrentScrollOffset - mInitialScrollOffset < - gap) {
        mCurrentScrollOffset += mSelectorElementSize;
        if(isAscendingOrder())
            incrementSelectorIndices(selectorIndices);
        else
            decrementSelectorIndices(selectorIndices);loop2++;
        setValueInternal(selectorIndices[mWheelMiddleItemIndex], true);
        if (!mWrapSelectorWheel && (selectorIndices[mWheelMiddleItemIndex] >= mMaxValue)) {
            mCurrentScrollOffset = mInitialScrollOffset;
        }
    }
    if (startScrollOffset != mCurrentScrollOffset) {
        if(isHorizontalMode())
            onScrollChanged(mCurrentScrollOffset,0,startScrollOffset,0);
        else
            onScrollChanged(0, mCurrentScrollOffset, 0, startScrollOffset);
    }
}

int NumberPicker::computeHorizontalScrollOffset(){
    return isHorizontalMode()?mCurrentScrollOffset:0;
}
int NumberPicker::computeHorizontalScrollRange(){
    return isHorizontalMode()?(mMaxValue - mMinValue +1)*mSelectorElementSize:0;
}
int NumberPicker::computeHorizontalScrollExtent(){
    return isHorizontalMode()?getWidth():0;
}
int NumberPicker::computeVerticalScrollOffset() {
    return isHorizontalMode()?0:mCurrentScrollOffset;
}

int NumberPicker::computeVerticalScrollRange() {
    //return std::min(mMaxValue - mMinValue + 1,mMaxSelectorIndices) * mSelectorElementSize;
    return isHorizontalMode()?0:(mMaxValue - mMinValue + 1) * mSelectorElementSize;
}

int NumberPicker::computeVerticalScrollExtent() {
    return isHorizontalMode()?0:getHeight();
}

void NumberPicker::setOnClickListener(const OnClickListener& onClickListener){
    mOnClickListener = onClickListener;
}
void NumberPicker::setOnValueChangedListener(const OnValueChangeListener& onValueChangedListener){
    mOnValueChangeListener=onValueChangedListener;
}

void NumberPicker::setOnScrollListener(const OnScrollListener& onScrollListener){
    mOnScrollListener = onScrollListener;
}

void NumberPicker::setFormatter(const Formatter& formatter){
    mFormatter = formatter;
    initializeSelectorWheelIndices();
    updateInputTextView();
}

NumberPicker::Formatter NumberPicker::getTwoDigitFormatter(){
    return sTwoDigitFormatter;
}

void NumberPicker::setValue(int value) {
    setValueInternal(value, false);
}

float NumberPicker::getMaxTextSize()const {
    return std::max(std::max(mTextSize,mDisplayedDrawableSize), mTextSize2);
}

bool NumberPicker::performClick() {
    if (!mHasSelectorWheel) {
        return ViewGroup::performClick();
    } else if (!ViewGroup::performClick()) {
        showSoftInput();
    }
    return true;
}

bool NumberPicker::performLongClick() {
    if (!mHasSelectorWheel) {
        return ViewGroup::performLongClick();
    } else if (!ViewGroup::performLongClick()) {
        showSoftInput();
    }
    return true;
}

void NumberPicker::showSoftInput(){
    /* AOSP NumberPicker.java:1320 — visibility alone is only half the story:
     * the tap must also focus the input and SHOW the IME for it (both lines
     * the port was missing; a bare setVisibility left touch-taps with a
     * visible-but-unfocused field and no keyboard, while TAB — which focuses
     * through the navigation path — popped the IME via the TextView
     * onFocusChanged chain). peekInstance() keeps the getSystemService(null)
     * arm: no singleton yet -> the whole body is a no-op (getInstance()
     * would fabricate one). */
    if(InputMethodManager* imm = InputMethodManager::peekInstance()){
        if(mHasSelectorWheel){
            mInputText->setVisibility(View::VISIBLE);
        }
        mInputText->requestFocus();
        imm->showSoftInput(mInputText, 0);
    }
}

void NumberPicker::hideSoftInput(){
    /* AOSP NumberPicker.java:1333 — hide the IME for the input, then park
     * the field (the old inputType!=TYPE_NULL gate was an invention: the
     * field is TYPE_CLASS_NUMBER from the ctor, so the gate never tripped,
     * and AOSP has no such condition). Same null arm as showSoftInput. */
    if(InputMethodManager* imm = InputMethodManager::peekInstance()){
        imm->hideSoftInputFromView(mInputText, 0);
    }
    if(mHasSelectorWheel){
        mInputText->setVisibility(View::INVISIBLE);
    }
}

void NumberPicker::tryComputeMaxWidth(){
    if (!mComputeMaxWidth) {
        return;
    }
    int maxTextWidth = 0;
    if (mDisplayedValues.size() == 0) {
        float maxDigitWidth = 0;
        for (int i = 0; i <= 9; i++) {
            const auto num = TextUtils::utf8_utf16(formatNumberWithLocale(i));
            const float digitWidth = mSelectorWheelPaint.measureText(num.c_str(),0,num.size());
            if (digitWidth > maxDigitWidth) {
                maxDigitWidth = digitWidth;
            }
        }
        int numberOfDigits = 0;
        int current = mMaxValue;
        while (current > 0) {
            numberOfDigits++;
            current = current / 10;
        }
        maxTextWidth = (int) (numberOfDigits * maxDigitWidth);
    } else {
        const int valueCount = mDisplayedValues.size();
        for (int i = 0; i < valueCount; i++) {
            auto u16=TextUtils::utf8_utf16(mDisplayedValues[i]);
            const float textWidth = mSelectorWheelPaint.measureText(u16.c_str(),0,u16.size());
            if (textWidth > maxTextWidth) {
                maxTextWidth = (int) textWidth;
            }
        }
    }
    maxTextWidth += mInputText->getPaddingLeft() + mInputText->getPaddingRight();
    if (mMaxWidth != maxTextWidth) {
        mMaxWidth = std::max(mMinWidth,maxTextWidth);
        invalidate();
    }
}

bool NumberPicker::getWrapSelectorWheel()const{
    return mWrapSelectorWheel;
}

void NumberPicker::setWrapSelectorWheel(bool wrapSelectorWheel) {
    mWrapSelectorWheelPreferred = wrapSelectorWheel;
    updateWrapSelectorWheel();
}

void NumberPicker::updateWrapSelectorWheel() {
    // android-36:1430 — (max - min) >= selectorCount, no +1: a 3-wide
    // range [20,22] must NOT wrap on a 3-slot wheel.
    const bool wrappingAllowed = (mMaxValue - mMinValue) >= (int) mSelectorIndices.size();
    mWrapSelectorWheel = wrappingAllowed && mWrapSelectorWheelPreferred;
}

void NumberPicker::setOnLongPressUpdateInterval(long intervalMillis) {
    mLongPressUpdateInterval = intervalMillis;
}

EditText*NumberPicker::getSelectedText()const{
    return mInputText;
}

/* AOSP NumberPicker.java:1567 (@hide @TestApi). The cache is final and synced
 * by ensureCachedScrollSelectorValue on every state-changing call, so the read
 * needs no null arm — the framework comment carries over verbatim. */
std::string NumberPicker::getDisplayedValueForCurrentSelection()const{
    auto it = mSelectorIndexToStringCache.find(getValue());
    return it != mSelectorIndexToStringCache.end()
            ? TextUtils::utf16_utf8(it->second) : std::string();
}

Drawable*NumberPicker::getDivider()const{
    return mDividerDrawable;
}

void NumberPicker::setDivider(Drawable*d){
    /* Identity-guarded (survey latent-UAF): setDivider(getDivider()) safe. */
    if (mDividerDrawable != d) {
        delete mDividerDrawable;
    }
    mDividerDrawable = d;
    if (mDividerDrawable) {
        mDividerDrawable->setCallback(this);
        mDividerDrawable->setLayoutDirection(getLayoutDirection());
        if (mDividerDrawable->isStateful()) {
            mDividerDrawable->setState(getDrawableState());
        }
    }
    invalidate();
}

void NumberPicker::setSelectionDivider(Drawable*d){
    setDivider(d);
}

Drawable*NumberPicker::getSelectionDivider()const{
    return mDividerDrawable;
}

int NumberPicker::getDividerType()const{
    return mDividerType;
}

void NumberPicker::setDividerType(int type){
    mDividerType = type;
    invalidate();
}

int NumberPicker::getDividerThickness()const{
    return mDividerThickness;
}

void NumberPicker::setDividerThickness(int thickness) {
    mDividerThickness = thickness;
    invalidate();
}

int NumberPicker::getOrder()const{
    return mOrder;
}

void NumberPicker::setOrder(int order) {
    mOrder = order;
    invalidate();
}

int NumberPicker::getValue()const{
    return mValue;
}

int NumberPicker::getMinValue()const{
    return mMinValue;
}

void NumberPicker::setMinValue(int minValue){
    mMinValue = minValue;
    if (mMinValue > mValue) mValue = mMinValue;
    updateWrapSelectorWheel();
    initializeSelectorWheelIndices();
    updateInputTextView();
    tryComputeMaxWidth();
    invalidate();
}

int NumberPicker::getMaxValue()const{
    return mMaxValue;
}

void NumberPicker::setMaxValue(int maxValue) {
    mMaxValue = maxValue;
    if (mMaxValue < mValue) mValue = mMaxValue;
    updateWrapSelectorWheel();
    initializeSelectorWheelIndices();
    updateInputTextView();
    tryComputeMaxWidth();
    invalidate();
}

void NumberPicker::setMinHeight(int h){
    mMinHeight = h;
}

void NumberPicker::setMaxHeight(int h){
    mMaxHeight = h;
}

int NumberPicker::getMinHeight()const{
    return mMinHeight;
}

int NumberPicker::getMaxHeight()const{
    return mMaxHeight;
}

std::vector<std::string>  NumberPicker::getDisplayedValues()const{
    return mDisplayedValues;
}

void  NumberPicker::setDisplayedValues(const std::vector<std::string>&displayedValues){
    mDisplayedValues = displayedValues;
    mSelectorIndexToStringCache.clear();
    updateInputTextView();
    initializeSelectorWheelIndices();
    tryComputeMaxWidth();
    for(auto d:mDisplayedDrawables)delete d;
    mDisplayedDrawables.clear();
    mDisplayedDrawableCount = 0;
    mDisplayedDrawableSize = 0;
    int drsize=0;
    for(auto s:mDisplayedValues){
        // Display values may carry drawable refs as "type/name" — resolve through
        // arsc (getDrawable is id-keyed now).
        Drawable*dr = nullptr;
        const size_t slash = s.find('/');
        if (slash != std::string::npos) {
            std::string t = s.substr(0, slash), n = s.substr(slash + 1), pkg;
            const size_t colon = t.rfind(':');
            if (colon != std::string::npos) { pkg = t.substr(0, colon); t = t.substr(colon + 1); }
            const int resId = mContext->getResources().getIdentifier(n, t, pkg);
            if (resId) dr = mContext->getDrawable(resId);
        }
        mDisplayedDrawables.push_back(dr);
        if(dr){
            drsize += (isHorizontalMode()?dr->getIntrinsicWidth():dr->getIntrinsicHeight());
            mDisplayedDrawableCount++;
        }
    }
    // All-drawable values hide the input text (nothing textual to show) — but
    // a later setDisplayedValues with text values must restore it, or the
    // selected center value stays invisible forever.
    mInputText->setVisibility(mDisplayedDrawableCount == (int)mDisplayedValues.size()
                              ? View::INVISIBLE : View::VISIBLE);
    if(mDisplayedDrawableCount)
        mDisplayedDrawableSize = drsize/mDisplayedDrawableCount;
}
/**
 * Set the height for the divider that separates the currently selected value from the others.
 * @param height The height to be set
 */
void NumberPicker::setSelectionDividerHeight(int height) {
    mDividerThickness = height;
    invalidate();
}

/**
 * Retrieve the height for the divider that separates the currently selected value from the
 * others.
 * @return The height of the divider
 */
int NumberPicker::getSelectionDividerHeight()const{
    return mDividerThickness;
}

float NumberPicker::getTopFadingEdgeStrength(){
    return TOP_AND_BOTTOM_FADING_EDGE_STRENGTH;
}

float NumberPicker::getBottomFadingEdgeStrength(){
    return TOP_AND_BOTTOM_FADING_EDGE_STRENGTH;
}

void NumberPicker::drawableStateChanged() {
    ViewGroup::drawableStateChanged();

    if (mDividerDrawable && mDividerDrawable->isStateful()
        && mDividerDrawable->setState(getDrawableState())) {
        invalidateDrawable(*mDividerDrawable);
    }

    if (mItemBackground && mItemBackground->isStateful()
        && mItemBackground->setState(getDrawableState())) {
        invalidateDrawable(*mItemBackground);
    }
}

/* Resolves the virtual-button press-wash color (theme colorControlHighlight).
 * Called once per press START — the bools only ever flip to true inside
 * PressedStateHelper::run(), so any onDraw that sees a pressed button has
 * already gone through here. onDraw itself must stay free of themed-attribute
 * lookups (it runs every frame while +/- is held). */
void NumberPicker::resolveVirtualButtonPressedHighlight() {
    const uint32_t highlightAttrs[1] = {(uint32_t) internal::R::attr::colorControlHighlight};
    auto ta = getContext()->obtainStyledAttributes(highlightAttrs);
    mVirtualButtonPressedHighlight = ta->getColor(0, 0x1F000000);   // AOSP ripple_material_light
}

void NumberPicker::jumpDrawablesToCurrentState() {
    ViewGroup::jumpDrawablesToCurrentState();

    if (mDividerDrawable)
        mDividerDrawable->jumpToCurrentState();

    if (mItemBackground)
        mItemBackground->jumpToCurrentState();
}

void NumberPicker::onResolveDrawables(int layoutDirection){
    ViewGroup::onResolveDrawables(layoutDirection);

    if (mDividerDrawable)
        mDividerDrawable->setLayoutDirection(layoutDirection);

    if (mItemBackground)
        mItemBackground->setLayoutDirection(layoutDirection);
}

void NumberPicker::setTextColor(int color){
    setTextColor(color, color);
}

void NumberPicker::setTextColor(int color,int color2){
    mTextColor  = color;
    mTextColor2 = color2;
    // The onDraw gradient shader (mPat) bakes the colors in when first built;
    // a runtime color change must drop it or the wheel keeps the old gradient.
    mPat = nullptr;
    mSelectorWheelPaint.setColor(color);
    mInputText->setTextColor(color);
    invalidate();
}

int  NumberPicker::getTextColor()const{
    return mTextColor;
}

void NumberPicker::setTextSize(int size){
    setTextSize(size, size);
}
void NumberPicker::setTextSize(int size,int size2){
    mTextSize  = size;
    mTextSize2 = size2;
    mSelectorWheelPaint.setTextSize(size2);
    mInputText->setTextSize(TypedValue::COMPLEX_UNIT_PX, size);
    requestLayout();
    invalidate();
}

int  NumberPicker::getTextSize()const{
    return mTextSize;
}

int  NumberPicker::getSelectedTextColor()const{
    return mInputTextColor;
}

void NumberPicker::setSelectedTextColor(int textColor){
    mInputTextColor = textColor;
    mInputText->setTextColor(textColor);
}

int  NumberPicker::getSelectedTextSize()const{
    return mTextSize2;
}

void NumberPicker::setSelectedTextSize(int textSize) {
    mTextSize2 = textSize;
    // AOSP NumberPicker.java:1755 — the input text takes raw pixels; the
    // single-arg TextView overload is SP-scaled, which would double-convert.
    mInputText->setTextSize(TypedValue::COMPLEX_UNIT_PX, textSize);
    requestLayout();
    invalidate();
}

void NumberPicker::setSelectedTypeface(Typeface* typeface){
    if (typeface != nullptr) {
        mSelectorWheelPaint.setTypeface(typeface);
    } else if (mTypeface.get() != nullptr) {
        mSelectorWheelPaint.setTypeface(mTypeface.get());
    } else {
        mSelectorWheelPaint.setTypeface(Typeface::MONOSPACE);
    }
}

void NumberPicker::setSelectedTypeface(const std::string& string, int style){
    setSelectedTypeface(Typeface::create(string, style));
}

sp<Typeface> NumberPicker::getSelectedTypeface()const{
    return mSelectorWheelPaint.getTypeface();
}

void NumberPicker::setTypeface(Typeface* typeface){
    mTypeface = typeface;
    if (mTypeface.get() != nullptr) {
        mInputText->setTypeface(mTypeface.get());
    } else {
        mInputText->setTypeface(Typeface::MONOSPACE);
    }
}

void NumberPicker::setTypeface(const std::string& string, int style){
    setTypeface(Typeface::create(string, style));
}

sp<Typeface> NumberPicker::getTypeface()const{
    return mTypeface;
}

void NumberPicker::onDraw(Canvas&canvas){
    const bool showSelectorWheel = !mHideWheelUntilFocused || hasFocus();
    float x=0, y=0;
    Rect recText;
    const int textGravity = mInputText?mInputText->getGravity():Gravity::CENTER;
    canvas.save();
    if (isHorizontalMode()) {
        x = mCurrentScrollOffset - mSelectorElementSize/2;
        recText = Rect::Make(x,y,mSelectorElementSize,getHeight());
        if (mRealWheelItemCount < DEFAULT_WHEEL_ITEM_COUNT) {
            canvas.rectangle(mStartDividerStart, 0, mEndDividerEnd - mStartDividerStart + mDividerThickness, getHeight());
            canvas.clip();
        }
    } else {
        y = mCurrentScrollOffset - mSelectorElementSize/2;
        recText = Rect::Make(0,y,getWidth(),mSelectorElementSize);
        if (mRealWheelItemCount < DEFAULT_WHEEL_ITEM_COUNT) {
            canvas.rectangle(0, mStartDividerStart, getWidth(), mEndDividerEnd - mStartDividerStart + mDividerThickness);
            canvas.clip();
        }
    }
    // Virtual-button press feedback: a flat translucent wash over the pressed
    // zone (the theme's colorControlHighlight). AOSP hands this to the style's
    // ripple drawable, but its enabled&&pressed gate never opens for the bare
    // PRESSED_STATE_SET NumberPicker passes — a long-standing AOSP quirk that
    // leaves the stock virtual buttons with no visible feedback; and driving a
    // full ripple lifecycle from this manual draw leaves unpainted ghost frames
    // on damage-composited surfaces. A single fill is deterministic and
    // self-clearing (the parent background repaints the zone on release).
    if (showSelectorWheel && (mScrollState == OnScrollListener::SCROLL_STATE_IDLE)
            && (mDecrementVirtualButtonPressed || mIncrementVirtualButtonPressed)) {
        // mVirtualButtonPressedHighlight is resolved once per press start
        // (resolveVirtualButtonPressedHighlight) — this block runs every frame
        // while +/- is held, so no themed-attribute lookups may happen here.
        canvas.set_color(mVirtualButtonPressedHighlight);
        if (mDecrementVirtualButtonPressed) {
            if (isHorizontalMode())
                canvas.rectangle(0, 0, mStartDividerStart, getHeight());
            else
                canvas.rectangle(0, 0, getWidth(), mStartDividerStart);
            canvas.fill();
        }
        if (mIncrementVirtualButtonPressed) {
            if (isHorizontalMode())
                canvas.rectangle(mEndDividerEnd, 0, getWidth() - mEndDividerEnd, getHeight());
            else
                canvas.rectangle(0, mEndDividerEnd, getWidth(), getHeight() - mEndDividerEnd);
            canvas.fill();
        }
    }
    if( mTextColor != mTextColor2 ){
        if( mPat == nullptr ) {
            Color c1(mTextColor), c2(mTextColor2);
            CycleInterpolator ci(0.5f);
            if(isHorizontalMode())
                mPat = Cairo::LinearGradient::create( 0 , 0 , getWidth() , 0);
            else
                mPat = Cairo::LinearGradient::create( 0 , 0 , 0, getHeight());
            const int cStops = mSelectorIndices.size()*3;
            for(int i = 0; i < cStops ;i++){
                const float offset = float(i)/cStops;
                const float fraction = ci.getInterpolation(offset);
                mPat->add_color_stop_rgba(offset,MathUtils::lerp(c2.red(),c1.red(),fraction),MathUtils::lerp(c2.green(),c1.green(),fraction),
                                 MathUtils::lerp(c2.blue(),c1.blue(),fraction), std::abs(MathUtils::lerp(c2.alpha(),c1.alpha(),fraction)));
            }
        }
        mSelectorWheelPaint.setShader(mPat);
        mSelectorWheelPaint.setColor(mTextColor);
    }else{
        mSelectorWheelPaint.setShader(nullptr);
        mSelectorWheelPaint.setColor(mTextColor);
    }
    canvas.set_font_face(mInputText->getTypeface()->getFontFace());
    canvas.set_font_size(mTextSize);
    // draw the selector wheel
    // AOSP anchors the wheel text to the input text's baseline; the vertical
    // path keeps its per-cell metric-box centering (AOSP sizes the wheel
    // cells so the two coincide there).
    const int wheelBaselineY = isHorizontalMode()
            ? (mInputText->getTop() + mInputText->getBaseline()) : -1;
    // One drawable-state fetch per draw (it builds a fresh vector) — the loop
    // below used to refetch it for every wheel slot on every frame.
    const std::vector<int> drawableState = getDrawableState();
    for (int i = 0; i < mSelectorIndices.size(); i++) {
        float font_size  = mTextSize;
        int selectedSize = mSelectorElementSize;
        const float harfSize = (isHorizontalMode()?getWidth():getHeight())/2.f;
        const float fraction = std::abs( (isHorizontalMode()?x:y) - harfSize + mSelectorElementSize/2)/harfSize;
        if(mTextSize != mTextSize2){
            font_size = MathUtils::lerp(float(mTextSize),float(mTextSize2),fraction);
            canvas.set_font_size(font_size);
            mSelectorWheelPaint.setTextSize(font_size);
        }

        const int selectorIndex = mSelectorIndices[isAscendingOrder() ? i : mSelectorIndices.size() - i - 1];
        // u16 straight from the cache — measure/draw ride the char16_t overloads, no transcode.
        std::u16string scrollSelectorValue = mSelectorIndexToStringCache.at(selectorIndex);
        if (scrollSelectorValue.empty()) {
            if(isHorizontalMode()){
                x += selectedSize;
                recText.offset(selectedSize,0);
            }else{
                y += selectedSize;
                recText.offset(0,selectedSize);
            }
            continue;
        }
        if(mInputText->getVisibility()==View::VISIBLE){
            if(isHorizontalMode()==false){
                if(i==mWheelMiddleItemIndex)
                    selectedSize = std::max(mSelectorElementSize,mInputText->getHeight());
                recText.height = selectedSize;
            }else{
                // ShawnLin parity: uniform element cells. Widening the middle
                // cell by the input view's width (fill_parent = the whole
                // picker) pushed every trailing neighbor off the view; only
                // the middle VALUE's own ink may exceed the element.
                if(i==mWheelMiddleItemIndex)
                    selectedSize = std::max(mSelectorElementSize,
                        (int)mSelectorWheelPaint.measureText(scrollSelectorValue.c_str(),0,(int)scrollSelectorValue.length()));
                recText.width = selectedSize;
            }
        }
        // Do not draw the middle item if input is visible since the input
        // is shown only if the wheel is static and it covers the middle item.
        // Otherwise, if the user starts editing the text via the IME he may 
        // see a dimmed version of the old value intermixed with the new one.
        if ((showSelectorWheel && i != mWheelMiddleItemIndex) || (i == mWheelMiddleItemIndex && mInputText->getVisibility() != VISIBLE)) {
            Drawable*dr = nullptr;
            if(selectorIndex<mDisplayedDrawables.size() && (dr = mDisplayedDrawables.at(selectorIndex))){
                Rect outRect;
                auto cl = getForegroundTintList();
                Gravity::apply(textGravity,dr->getIntrinsicWidth(),dr->getIntrinsicHeight(),recText,outRect,getLayoutDirection());
                dr->setBounds(outRect);
                if(cl){
                    const int color =cl->getColorForState((i != mWheelMiddleItemIndex?StateSet::NOTHING:StateSet::SELECTED_STATE_SET),0xFFFFFFFF);
                    dr->setTint(color);
                }
                dr->draw(canvas);
            }else{
                if(mItemBackground){
                    mItemBackground->setBounds(recText);
                    if(mTextColor != mTextColor2)
                        mItemBackground->setAlpha(255*(1.0-fraction));
                    if(mItemBackground->isStateful()){
                        if(i==mWheelMiddleItemIndex){
                            std::vector<int>state = drawableState;
                            state.push_back((int)cdroid::internal::R::attr::state_selected);
                            mItemBackground->setState(state);
                        }else{
                            mItemBackground->setState(drawableState);
                        }
                    }
                    mItemBackground->draw(canvas);
                }
                mSelectorWheelPaint.setColor(mTextColor);
                drawText(scrollSelectorValue,recText,textGravity,canvas,wheelBaselineY);
            }
        }
        if (isHorizontalMode()) {
            x += selectedSize;
            recText.offset(selectedSize,0);
        } else {
            y += selectedSize;
            recText.offset(0,selectedSize);
        }
    }
    canvas.restore();

    // draw the dividers
    if (showSelectorWheel && mDividerDrawable && (mDividerThickness>0) ) {
        if (isHorizontalMode())
            drawHorizontalDividers(canvas);
        else
            drawVerticalDividers(canvas);
    }
}

void NumberPicker::drawHorizontalDividers(Canvas& canvas) {
    int top,bottom,left,right;

    switch (mDividerType) {
    case SIDE_LINES:
        // AOSP draws the dividers against the VIEW's height (the selected
        // slot centered in the picker); the old mMaxHeight math styled the
        // slot for the style's internalMaxHeight (180dp) and landed entirely
        // outside a short horizontal picker.
        if (mDividerThickness > 0 && mDividerDistance <= getHeight()) {
            top = (getHeight() - mDividerDistance) / 2;
            bottom = top + mDividerDistance;
        } else {
            top = 0;
            bottom = getHeight();
        }
        // draw the left divider
        mDividerDrawable->setBounds(mStartDividerStart, top, mDividerThickness, bottom-top);
        mDividerDrawable->draw(canvas);
        // draw the right divider
        mDividerDrawable->setBounds(mEndDividerEnd - mDividerThickness, top, mDividerThickness, bottom-top);
        mDividerDrawable->draw(canvas);
        break;
    case UNDERLINE:
        if (mDividerDistance > 0 && mDividerDistance <= mMaxWidth) {
            left = (mMaxWidth - mDividerDistance) / 2;
            right = left + mDividerDistance;
        } else {
            left = mStartDividerStart;
            right = mEndDividerEnd;
        }
        mDividerDrawable->setBounds(left,0,mDividerThickness,mBottom);
        mDividerDrawable->draw(canvas);
        break;
   }
}

void NumberPicker::drawVerticalDividers(Canvas& canvas) {
    const int left = getPaddingLeft();
    const int right= getWidth()-getPaddingRight();
    switch (mDividerType) {
    case SIDE_LINES:
        // draw the top divider
        mDividerDrawable->setBounds(left, mStartDividerStart, right-left, mDividerThickness);
        mDividerDrawable->draw(canvas);
        // draw the bottom divider
        mDividerDrawable->setBounds(left,mEndDividerEnd - mDividerThickness,right - left, mDividerThickness);
        mDividerDrawable->draw(canvas);
        break;
    case UNDERLINE:
        mDividerDrawable->setBounds(left,mEndDividerEnd - mDividerThickness,right-left, mDividerThickness);
        mDividerDrawable->draw(canvas);
        break;
    }
}

void NumberPicker::drawText(const std::u16string& text,const Rect&r,int gravity,Canvas& canvas,int baselineY) {
    auto fm = mSelectorWheelPaint.getFontMetricsInt();
    auto textHeight = (fm.bottom-fm.top);
    auto textWidth = mSelectorWheelPaint.measureText(text.c_str(),0,(int)text.length());
    int x,y;
    switch(gravity&Gravity::HORIZONTAL_GRAVITY_MASK){
    case Gravity::LEFT: x = r.left; break;
    case Gravity::CENTER_HORIZONTAL:
        x = r.left + (r.width - textWidth)/2;
        break;
    case Gravity::RIGHT:
        x = r.left + r.width-textWidth;
        break;
    default: x = r.left + (r.width - textWidth)/2; break; // FILL et al → center
    }
    if (baselineY >= 0) {
        // AOSP anchor (NumberPicker.initializeSelectorWheel:
        // mInputText.getBaseline() + getTop()): the wheel text shares the
        // input text's baseline, so the selected value and its neighbors sit
        // on one line — font-metric box centering floats them a few px high.
        y = baselineY;
    } else {
        switch(gravity&Gravity::VERTICAL_GRAVITY_MASK){
        case Gravity::TOP: y = r.top; break;
        case Gravity::CENTER_VERTICAL:
            y = r.top + (r.height - textHeight)/2;
            break;
        case Gravity::BOTTOM:
            y = r.top + r.height - textHeight;
            break;
        default: y = r.top + (r.height - textHeight)/2; break; // FILL et al → center
        }
        y-=fm.ascent;
    }
    //mSelectorWheelPaint.setTextAlign(Paint::Align::LEFT);
    mSelectorWheelPaint.drawTextRun(canvas,text.c_str(),0,(int)text.length(),0,0,x,y,false);
}

int NumberPicker::makeMeasureSpec(int measureSpec, int maxSize){
    if (maxSize == SIZE_UNSPECIFIED) {
        return measureSpec;
    }
    const int size = MeasureSpec::getSize(measureSpec);
    const int mode = MeasureSpec::getMode(measureSpec);
    switch (mode) {
    case MeasureSpec::EXACTLY:     return measureSpec;
    case MeasureSpec::AT_MOST:     return MeasureSpec::makeMeasureSpec(std::min(size, maxSize), MeasureSpec::EXACTLY);
    case MeasureSpec::UNSPECIFIED: return MeasureSpec::makeMeasureSpec(maxSize, MeasureSpec::EXACTLY);
    default:        throw std::runtime_error("Unknown measure mode: " + std::to_string(mode));
    }
}

int NumberPicker::resolveSizeAndStateRespectingMinSize(int minSize, int measuredSize, int measureSpec) {
    if (minSize != SIZE_UNSPECIFIED) {
        int desiredWidth = std::max(minSize, measuredSize);
        return resolveSizeAndState(desiredWidth, measureSpec, 0);
    } else {
        return measuredSize;
    }
}

void NumberPicker::initializeSelectorWheelIndices(){
    mSelectorIndexToStringCache.clear();
    const int current = getValue();
    //const int count = (std::abs(mMaxValue - mMinValue) + 1);
    for (int i = 0; i < mSelectorIndices.size(); i++) {
        int selectorIndex = current + (i - mWheelMiddleItemIndex);
        if (mWrapSelectorWheel) {
            selectorIndex = getWrappedSelectorIndex(selectorIndex);
        }
        mSelectorIndices[i] = selectorIndex;
        ensureCachedScrollSelectorValue(mSelectorIndices[i]);
    }
}

void NumberPicker::setValueInternal(int current, bool notifyChng){
    if (mValue == current) {
        return;
    }
    // Wrap around the values if we go past the start or end
    if (mWrapSelectorWheel) {
        current = getWrappedSelectorIndex(current);
    } else {
        current = std::max(current, mMinValue);
        current = std::min(current, mMaxValue);
    }
    int previous = mValue;
    mValue = current;
    // If we're flinging, we'll update the text view at the end when it becomes visible
    if ( (mScrollState != OnScrollListener::SCROLL_STATE_FLING) || mUpdateInputTextInFling){
        updateInputTextView();
    }
	if(notifyChng)notifyChange(previous, current);
    initializeSelectorWheelIndices();
    invalidate();
}

void NumberPicker::changeValueByOne(bool increment){
    if(mHasSelectorWheel){
        hideSoftInput();   // AOSP :1871 — wheel-driven changes close the input session
    }
    if (!moveToFinalScrollerPosition(mFlingScroller)) {
        moveToFinalScrollerPosition(mAdjustScroller);
    }
    if(mFlingScroller->isFinished()){
        smoothScroll(increment,1);
    }else{
        setValueInternal(mValue+(increment?1:-1),true);
    }
}

void NumberPicker::smoothScrollToPosition(int position) {
    const int currentPosition = mSelectorIndices[mWheelMiddleItemIndex];
    if (currentPosition == position) {
        return;
    }
    smoothScroll(position > currentPosition, std::abs(position - currentPosition));
}

void NumberPicker::smoothScroll(bool increment, int steps) {
    const int diffSteps = (increment ? -mSelectorElementSize : mSelectorElementSize) * steps;
    if (isHorizontalMode()) {
        mPreviousScrollerX = 0;
        mFlingScroller->startScroll(0, 0, diffSteps, 0, SNAP_SCROLL_DURATION);
    } else {
        mPreviousScrollerY = 0;
        mFlingScroller->startScroll(0, 0, 0, diffSteps, SNAP_SCROLL_DURATION);
    }
    invalidate();
}

void NumberPicker::initializeSelectorWheel(){
    initializeSelectorWheelIndices();
    std::vector<int>& selectorIndices = mSelectorIndices;
    const float textGapCount = selectorIndices.size();
    const int inputEdit_Size = isHorizontalMode()?mInputText->getWidth():mInputText->getHeight();
    if (isHorizontalMode()) {
        // ShawnLin parity: the horizontal element math runs on the TEXT sizes
        // (mTextSize / mTextSize2), never on the input view's measured width —
        // the Material internal layout is fill_parent, so mInputText->getWidth()
        // is the whole picker, the gap went negative and mSelectorElementSize
        // collapsed to 0 (every neighbor stacked half-clipped on the view
        // edges). Gap divides by the item count and the grid anchors to the
        // picker center, like the vertical AOSP math.
        const int totalTextSize = int ((selectorIndices.size() - 1) * mTextSize + mTextSize2);
        const float totalTextGapWidth = getWidth() - totalTextSize;
        mInputTextGapWidth = (int) (totalTextGapWidth / textGapCount);
        mSelectorElementSize = (int) getMaxTextSize() + mInputTextGapWidth;
        mInitialScrollOffset = (int) (mInputTextCenter - mSelectorElementSize * mWheelMiddleItemIndex);
    } else {
        int selectedHeight= std::max(mSelectorElementSize,inputEdit_Size);
        const int totalTextSize = int ((selectorIndices.size() - 1) * mTextSize + selectedHeight);
        const float totalTextGapHeight= getHeight() - totalTextSize;
        mInputTextGapHeight = (int) (totalTextGapHeight / (textGapCount-1));
        mSelectorElementSize = std::min(getMaxTextSize() + mInputTextGapHeight,getHeight()/textGapCount);
        if( (mInputText->getVisibility()==View::INVISIBLE) || (selectedHeight-mSelectorElementSize<0) )
            selectedHeight = mSelectorElementSize;
        mInitialScrollOffset = (int) (mInputTextCenter - mSelectorElementSize * mWheelMiddleItemIndex-(selectedHeight-mSelectorElementSize)/2);
    }
    LOGV("mInitialScrollOffset=%d %d/%d textsize=%d,%d",mInitialScrollOffset,mSelectorElementSize,mInputText->getHeight(),mTextSize2,mTextSize);
    mCurrentScrollOffset = mInitialScrollOffset;
    updateInputTextView();
}

void NumberPicker::initializeFadingEdges(){
    if(mTextColor!=mTextColor2)
	    return;
    const int size = isHorizontalMode()?getWidth():getHeight();
    setFadingEdgeLength((size - mTextSize)/2);
}

void NumberPicker::onScrollerFinished(Scroller* scroller) {
    if (scroller == mFlingScroller) {
        ensureScrollWheelAdjusted();
        updateInputTextView();
        onScrollStateChange(OnScrollListener::SCROLL_STATE_IDLE);
    } else {
        if (mScrollState != OnScrollListener::SCROLL_STATE_TOUCH_SCROLL) {
            updateInputTextView();
        }
    }
}

void NumberPicker::onScrollStateChange(int scrollState) {
    if (mScrollState == scrollState)  return;
    mScrollState = scrollState;
    if (mOnScrollListener.onScrollStateChange){
        mOnScrollListener.onScrollStateChange(*this, scrollState);
    }
}

void NumberPicker::fling(int velocity) {
    if (isHorizontalMode()){
        mPreviousScrollerX = 0;
        if (velocity > 0) {
            mFlingScroller->fling(0, 0, velocity, 0, 0, INT_MAX, 0, 0);
        } else {
            mFlingScroller->fling(INT_MAX, 0, velocity, 0, 0, INT_MAX, 0, 0);
        }
    }else{
        mPreviousScrollerY = 0;
        if (velocity > 0) {
            mFlingScroller->fling(0, 0, 0, velocity, 0, 0, 0,INT_MAX);
        } else {
            mFlingScroller->fling(0, INT_MAX, 0, velocity, 0, 0, 0,INT_MAX);
        }
    }
}

int NumberPicker::getWrappedSelectorIndex(int selectorIndex){
   if (selectorIndex > mMaxValue) {
        return mMinValue + (selectorIndex - mMaxValue) % (mMaxValue - mMinValue) - 1;
    } else if (selectorIndex < mMinValue) {
        return mMaxValue - (mMinValue - selectorIndex) % (mMaxValue - mMinValue) + 1;
    }
    return selectorIndex;
}

void NumberPicker::incrementSelectorIndices(std::vector<int>&selectorIndices){
    for (int i = 0; i < selectorIndices.size() - 1; i++) {
        selectorIndices[i] = selectorIndices[i + 1];
    }
    int nextScrollSelectorIndex = selectorIndices[selectorIndices.size() - 2] + 1;
    if (mWrapSelectorWheel && nextScrollSelectorIndex > mMaxValue) {
        nextScrollSelectorIndex = mMinValue;
    }
    selectorIndices[selectorIndices.size() - 1] = nextScrollSelectorIndex;
    ensureCachedScrollSelectorValue(nextScrollSelectorIndex);
}

void NumberPicker::decrementSelectorIndices(std::vector<int>&selectorIndices) {
    for (int i = selectorIndices.size() - 1; i > 0; i--) {
        selectorIndices[i] = selectorIndices[i - 1];
    }
    int nextScrollSelectorIndex = selectorIndices[1] - 1;
    if (mWrapSelectorWheel && nextScrollSelectorIndex < mMinValue) {
        nextScrollSelectorIndex = mMaxValue;
    }
    selectorIndices[0] = nextScrollSelectorIndex;
    ensureCachedScrollSelectorValue(nextScrollSelectorIndex);
}

void NumberPicker::ensureCachedScrollSelectorValue(int selectorIndex) {
    // Cache stores pool-native u16 — the single utf8→u16 transcode for a wheel
    // value happens HERE, once per cache fill, never on the draw path.
    std::u16string scrollSelectorValue;
    std::unordered_map<int,std::u16string>& cache = mSelectorIndexToStringCache;
    auto itr= cache.find(selectorIndex);

    if (cache.size()&&(itr != cache.end())) return;

    if ((selectorIndex < mMinValue)||(selectorIndex > mMaxValue)||(mMinValue==mMaxValue)) {
        scrollSelectorValue = u"";
    } else {
        if (mDisplayedValues.size()){
            const int displayedValueIndex = selectorIndex - mMinValue;
            /*if(cache.size()&&(displayedValueIndex >=mDisplayedValues.size())){
                cache.erase(itr);
                return;
            }*/
            if((displayedValueIndex>=0)&&(displayedValueIndex<mDisplayedValues.size()))
                scrollSelectorValue = TextUtils::utf8_utf16(mDisplayedValues[displayedValueIndex]);
        } else {
            scrollSelectorValue = TextUtils::utf8_utf16(formatNumber(selectorIndex));
        }
    }
    cache[selectorIndex] = scrollSelectorValue;
}

std::string NumberPicker::formatNumber(int value){
    return (mFormatter != nullptr) ? mFormatter(value):formatNumberWithLocale(value);
}

// AOSP NumberPicker.DIGIT_CHARACTERS (NumberPicker.java:2198-2216).
std::u16string NumberPicker::InputTextFilter::getAcceptedChars() const {
    static const char16_t kDigits[] =
        u"0123456789"
        u"٠١٢٣٤٥٦٧٨٩"
        u"۰۱۲۳۴۵۶۷۸۹"
        u"०१२३४५६७८९"
        u"০১২৩৪৫৬৭৮৯"
        u"೦೧೨೩೪೫೬೭೮೯";
    return kDigits;
}

// AOSP InputTextFilter#filter (NumberPicker.java:2234-2262), ported.
CharSequence* NumberPicker::InputTextFilter::filter(CharSequence* source, int start, int end,
        Spanned* dest, int dstart, int dend) {
    // We don't know what the output will be, so always cancel any pending
    // set selection command. (AOSP mSetSelectionCommand is not ported.)
    /* subSequence returns an OWNED slice that may be null (the base
       CharSequence default - e.g. the static EMPTY_SPANNED handed to the
       first setText during the picker ctor). Guarded + freed reader. */
    auto slice16 = [](CharSequence* c) -> std::u16string {
        std::u16string out;
        if (c != nullptr) {
            out = c->toUTF16();
            delete c;
        }
        return out;
    };
    if (mOwner->mDisplayedValues.empty()) {
        CharSequence* superResult = NumberKeyListener::filter(source, start, end, dest, dstart, dend);
        std::unique_ptr<CharSequence> owned(superResult);   // super's result is owned
        std::u16string filteredText;
        if (superResult != nullptr) {
            filteredText = superResult->toUTF16();
        } else if (CharSequence* sl = source->subSequence(start, end)) {
            filteredText = sl->toUTF16();
            delete sl;
        } else {
            /* The port's subSequence may return null (base default; Java's
               never does) - read the source's own text for the window. */
            filteredText = source->toUTF16().substr(start, (size_t)(end - start));
        }

        std::u16string result = slice16(dest->subSequence(0, dstart))
                + filteredText
                + slice16(dest->subSequence(dend, (int)dest->length()));
        if (result.empty()) {
            return new SpannableString(std::u16string());   // reject (empty)
        }
        const std::string resultStr = TextUtils::utf16_utf8(result);
        const int val = mOwner->getSelectedPos(resultStr);

        /* Ensure the user can't type in a value greater than the max
           allowed. We have to allow less than min as the user might
           want to delete some numbers and then type a new number.
           And prevent multiple-"0" that exceeds the length of upper
           bound number. */
        const std::string maxStr = std::to_string(mOwner->mMaxValue);
        if (val > mOwner->mMaxValue || (int)resultStr.length() > (int)maxStr.length()) {
            return new SpannableString(std::u16string());   // reject (empty)
        }
        return new SpannableString(filteredText);
    }
    // Displayed-values mode: prefix-match the entries ('a'/'p' selects AM/PM).
    const std::string filteredStr = TextUtils::utf16_utf8(slice16(source->subSequence(start, end)));
    if (filteredStr.empty()) {
        return new SpannableString(std::u16string());   // reject (empty)
    }
    const std::string result = TextUtils::utf16_utf8(slice16(dest->subSequence(0, dstart))) + filteredStr
            + TextUtils::utf16_utf8(slice16(dest->subSequence(dend, (int)dest->length())));
    std::string lower = result;
    std::transform(lower.begin(), lower.end(), lower.begin(), ::tolower);
    for (const std::string& value : mOwner->mDisplayedValues) {
        std::string valueLower = value;
        std::transform(valueLower.begin(), valueLower.end(), valueLower.begin(), ::tolower);
        if (valueLower.compare(0, lower.length(), lower) == 0
                && (int)valueLower.length() >= (int)lower.length()) {
            // AOSP also posts a selection command (result.length -> val.length);
            // the selection machinery is not ported - the commit path
            // (validateInputTextView on focus loss) carries the value.
            return new SpannableString(TextUtils::utf8_utf16(
                    value.substr(std::min((size_t)dstart, value.length()))));
        }
    }
    return new SpannableString(std::u16string());   // reject (empty)
}

void NumberPicker::validateInputTextView(View* v){
    std::string str =((TextView*)v)->getText();// String.valueOf(((TextView*) v)->getText());
    if (str.empty()){ // Restore to the old value as we don't allow empty values
        updateInputTextView();
    } else {  // Check the new value and ensure it's in range
        int current = getSelectedPos(str);//.toString());
        setValueInternal(current, true);
    }
}

bool NumberPicker::updateInputTextView(){
    // Bounds guard: setDisplayedValues() can be called before setMin/MaxValue()
    // narrows the range (order-sensitive API contract in AOSP too, but AOSP
    // throws IndexOutOfBounds under GC land — here it would be UB). Fall back
    // to the formatted number until the range matches the displayed array.
    const int displayedIndex = mValue - mMinValue;
    const bool inRange = !mDisplayedValues.empty()
            && displayedIndex >= 0 && displayedIndex < (int)mDisplayedValues.size();
    std::string text = inRange ? mDisplayedValues[displayedIndex] : formatNumber(mValue);
    if (!text.empty() ){
        std::string beforeText = mInputText->getText();
        if (text != beforeText){//!text.equals(beforeText.toString())) {
            mInputText->setText(text);
            if (AccessibilityManager::getInstance(mContext).isEnabled()) {
                AccessibilityEvent* event = AccessibilityEvent::obtain(AccessibilityEvent::TYPE_VIEW_TEXT_CHANGED);
                mInputText->onInitializeAccessibilityEvent(*event);
                mInputText->onPopulateAccessibilityEvent(*event);
                event->setFromIndex(0);
                event->setRemovedCount(beforeText.length());
                event->setAddedCount(text.length());
                event->setBeforeText(beforeText);
                event->setSource(this, AccessibilityNodeProviderImpl::VIRTUAL_VIEW_ID_INPUT);
                if (!requestSendAccessibilityEvent(this, *event)) event->recycle();  // AOSP: GC on drop
            }
            return true;
        }
    }

    return false;
}

void NumberPicker::notifyChange(int previous, int current){
    if (mOnValueChangeListener) {
        mOnValueChangeListener(*this, previous, mValue);
    }
}

void NumberPicker::postChangeCurrentByOneFromLongPress(bool increment, long delayMillis){
    if(mChangeCurrentByOneFromLongPressCommand==nullptr)
        mChangeCurrentByOneFromLongPressCommand = new ChangeCurrentByOneFromLongPressCommand(this);
    else
        mChangeCurrentByOneFromLongPressCommand->removeCallbacks();
    mChangeCurrentByOneFromLongPressCommand->setStep(increment);
    mChangeCurrentByOneFromLongPressCommand->postDelayed(delayMillis);
}

void NumberPicker::removeChangeCurrentByOneFromLongPress(){
    if (mChangeCurrentByOneFromLongPressCommand != nullptr) {
        mChangeCurrentByOneFromLongPressCommand->removeCallbacks();
    }
}

void NumberPicker::removeBeginSoftInputCommand(){
    if(mBeginSoftInputOnLongPressCommand!=nullptr){
        mBeginSoftInputOnLongPressCommand->removeCallbacks();
    }
}

void NumberPicker::postBeginSoftInputOnLongPressCommand(){
    if(mBeginSoftInputOnLongPressCommand==nullptr){
        mBeginSoftInputOnLongPressCommand = new BeginSoftInputOnLongPressCommand(this);
    }else{
        mBeginSoftInputOnLongPressCommand->removeCallbacks();
    }
    mBeginSoftInputOnLongPressCommand->postDelayed(ViewConfiguration::getLongPressTimeout());
}


void NumberPicker::removeAllCallbacks(){
    if (mChangeCurrentByOneFromLongPressCommand != nullptr) {
        mChangeCurrentByOneFromLongPressCommand->removeCallbacks();
    }
    /*if (mSetSelectionCommand != nullptr) {
        mSetSelectionCommand->cancel();
    }*/
    removeBeginSoftInputCommand();
    if (mBeginSoftInputOnLongPressCommand != nullptr) {
        mBeginSoftInputOnLongPressCommand->removeCallbacks();
    }
    mPressedStateHelper->cancel();
}

int NumberPicker::getSelectedPos(const std::string& value){
    if (mDisplayedValues.size()==0){
        try {
            return TextUtils::parseInt(value);
        } catch (std::invalid_argument& e) {
            // Ignore as if it's not a number we don't care
        }
    } else {
        for (int i = 0; i < mDisplayedValues.size(); i++) {
            // Don't force the user to type in jan when ja will do
            //value = value.toLowerCase();
            //if (mDisplayedValues[i].toLowerCase().startsWith(value)) return mMinValue + i;
            if( TextUtils::startWith(mDisplayedValues[i],value))return mMinValue+i;
        }
        /* The user might have typed in a number into the month field i.e.
        * 10 instead of OCT so support that too.*/
        try {
            return TextUtils::parseInt(value);
        } catch (std::invalid_argument& e) {
            // Ignore as if it's not a number we don't care
        }
    }
    return mMinValue;
}

void NumberPicker::ensureScrollWheelAdjusted() {
    // adjust to the closest value
    int delta = mInitialScrollOffset - mCurrentScrollOffset;
    if (delta == 0) return;

    if(std::abs(delta)>mSelectorElementSize/2){
        delta += (delta > 0) ? -mSelectorElementSize : mSelectorElementSize;
    }
    if(isHorizontalMode()){
        mPreviousScrollerX = 0;
        mAdjustScroller->startScroll(0, 0,delta,0, SELECTOR_ADJUSTMENT_DURATION_MILLIS);
    }else{
        mPreviousScrollerY = 0;
        mAdjustScroller->startScroll(0, 0, 0, delta, SELECTOR_ADJUSTMENT_DURATION_MILLIS);
        LOGV("delta=%d scrollOffset=%d/%d ",delta,mInitialScrollOffset,mCurrentScrollOffset);
    }
    invalidate();
}

NumberPicker::PressedStateHelper::PressedStateHelper(NumberPicker*np)
    :ViewRunnable(np),mNP(np){
}

void NumberPicker::PressedStateHelper::cancel(){
    mMode = 0; 
    mManagedButton = 0;
    removeCallbacks();
    if(mNP->mIncrementVirtualButtonPressed){
        mNP->mIncrementVirtualButtonPressed = false;
        if(!mNP->isHorizontalMode())
            mNP->invalidate(0, mNP->mEndDividerEnd, mNP->mRight, mNP->mBottom-mNP->mEndDividerEnd);
        else
            mNP->invalidate(mNP->mEndDividerEnd,0,mNP->mRight-mNP->mEndDividerEnd,mNP->mBottom);
    }
    if(mNP->mDecrementVirtualButtonPressed){
        mNP->mDecrementVirtualButtonPressed = false;
        if(!mNP->isHorizontalMode())
            mNP->invalidate(0,0,mNP->mRight,mNP->mStartDividerStart);
        else
            mNP->invalidate(0,0,mNP->mStartDividerStart,mNP->mBottom);
    }
}

void NumberPicker::PressedStateHelper::buttonPressDelayed(int button){
    cancel();
    mMode = MODE_PRESS;
    mManagedButton = button;
    
    postDelayed(ViewConfiguration::getTapTimeout());
}

void NumberPicker::PressedStateHelper::buttonTapped(int button){
    cancel();
    mMode = MODE_TAPPED;
    mManagedButton = button;
    post();
}

void NumberPicker::PressedStateHelper::run(){
    switch (mMode) {
    case MODE_PRESS:
        switch (mManagedButton) {
        case BUTTON_INCREMENT:
             mNP->mIncrementVirtualButtonPressed = true;
             mNP->resolveVirtualButtonPressedHighlight();
             if(!mNP->isHorizontalMode())
                 mNP->invalidate(0, mNP->mEndDividerEnd, mNP->mRight, mNP->mBottom-mNP->mEndDividerEnd);
             else
                 mNP->invalidate(mNP->mEndDividerEnd,0,mNP->mRight-mNP->mEndDividerEnd,mNP->mBottom);
             break;
        case BUTTON_DECREMENT:
             mNP->mDecrementVirtualButtonPressed = true;
             mNP->resolveVirtualButtonPressedHighlight();
             if(!mNP->isHorizontalMode())
                 mNP->invalidate(0,0, mNP->mRight, mNP->mStartDividerStart);
             else
                 mNP->invalidate(0,0,mNP->mStartDividerStart,mNP->mBottom);
             break;
        }
        break;
    case MODE_TAPPED:
        switch (mManagedButton) {
        case BUTTON_INCREMENT:
            if (!mNP->mIncrementVirtualButtonPressed) {
                postDelayed(ViewConfiguration::getPressedStateDuration());
                mNP->resolveVirtualButtonPressedHighlight();
            }
            mNP->mIncrementVirtualButtonPressed ^= true;
            if(!mNP->isHorizontalMode())
                mNP->invalidate(0, mNP->mEndDividerEnd, mNP->mRight, mNP->mBottom-mNP->mEndDividerEnd);
            else
                mNP->invalidate(mNP->mEndDividerEnd,0,mNP->mRight-mNP->mEndDividerEnd,mNP->mBottom);
            break;
        case BUTTON_DECREMENT:
            if (!mNP->mDecrementVirtualButtonPressed) {
                postDelayed(ViewConfiguration::getPressedStateDuration());
                mNP->resolveVirtualButtonPressedHighlight();
            }
            mNP->mDecrementVirtualButtonPressed ^= true;
            if(!mNP->isHorizontalMode())
                mNP->invalidate(0, 0, mNP->mRight, mNP->mStartDividerStart);
            else
                mNP->invalidate(0,0,mNP->mStartDividerStart,mNP->mBottom);
        }//endof switch (mManagedButton)
        break;/*endof case MODE_TAPPED*/
    }
}

void NumberPicker::ChangeCurrentByOneFromLongPressCommand::run(){
    ((NumberPicker*)mView)->changeValueByOne(mIncrement);
    postDelayed(((NumberPicker*)mView)->mLongPressUpdateInterval);
}

//////////////////////////////////////////////////////////////////////////////////////////////////
std::string NumberPicker::getAccessibilityClassName()const{
    return "NumberPicker";
}

void NumberPicker::onInitializeAccessibilityEventInternal(AccessibilityEvent& event){
    LinearLayout::onInitializeAccessibilityEventInternal(event);
    event.setClassName("NumberPicker");
    event.setScrollable(true);
    event.setScrollY((mMinValue + mValue) * mSelectorElementSize);
    event.setMaxScrollY((mMaxValue - mMinValue) * mSelectorElementSize);
}

AccessibilityNodeProvider* NumberPicker::getAccessibilityNodeProvider(){
    if (!mHasSelectorWheel) {
        return LinearLayout::getAccessibilityNodeProvider();
    }
    if (mAccessibilityNodeProvider == nullptr) {
        mAccessibilityNodeProvider = new AccessibilityNodeProviderImpl((NumberPicker*)this);
    }
    return mAccessibilityNodeProvider;
}

////////////////////////////////////////////////////////////////////////////////////
NumberPicker::AccessibilityNodeProviderImpl::AccessibilityNodeProviderImpl(NumberPicker*np):mNP(np){
}

AccessibilityNodeInfo* NumberPicker::AccessibilityNodeProviderImpl::createAccessibilityNodeInfo(int virtualViewId) {
    switch (virtualViewId) {
        case View::NO_ID:
            return createAccessibilityNodeInfoForNumberPicker( mNP->mScrollX, mNP->mScrollY,
                    mNP->mScrollX + mNP->getWidth(), mNP->mScrollY + mNP->getHeight());
        case VIRTUAL_VIEW_ID_DECREMENT:
            return createAccessibilityNodeInfoForVirtualButton(VIRTUAL_VIEW_ID_DECREMENT,
                    getVirtualDecrementButtonText(), mNP->mScrollX, mNP->mScrollY, mNP->mScrollX + mNP->getWidth(),
                    mNP->mStartDividerStart + mNP->mDividerThickness);
        case VIRTUAL_VIEW_ID_INPUT:
            return createAccessibiltyNodeInfoForInputText(mNP->mScrollX,
                    mNP->mStartDividerStart + mNP->mDividerThickness, mNP->mScrollX + mNP->getWidth(),
                    mNP->mEndDividerEnd - mNP->mDividerThickness);
        case VIRTUAL_VIEW_ID_INCREMENT:
            return createAccessibilityNodeInfoForVirtualButton(VIRTUAL_VIEW_ID_INCREMENT,
                    getVirtualIncrementButtonText(), mNP->mScrollX, mNP->mEndDividerEnd - mNP->mDividerThickness,
                    mNP->mScrollX + mNP->getWidth(), mNP->mScrollY + mNP->getHeight());
    }
    return AccessibilityNodeProvider::createAccessibilityNodeInfo(virtualViewId);
}

std::vector<AccessibilityNodeInfo*> NumberPicker::AccessibilityNodeProviderImpl::findAccessibilityNodeInfosByText(const std::string& searched,
        int virtualViewId) {
    if (TextUtils::isEmpty(searched)) {
        return std::vector<AccessibilityNodeInfo*>();
    }
    std::string searchedLowerCase = searched;//toLowerCase();
    std::vector<AccessibilityNodeInfo*> result;
    switch (virtualViewId) {
        case View::NO_ID: {
            findAccessibilityNodeInfosByTextInChild(searchedLowerCase, VIRTUAL_VIEW_ID_DECREMENT, result);
            findAccessibilityNodeInfosByTextInChild(searchedLowerCase, VIRTUAL_VIEW_ID_INPUT, result);
            findAccessibilityNodeInfosByTextInChild(searchedLowerCase, VIRTUAL_VIEW_ID_INCREMENT, result);
            return result;
        }
        case VIRTUAL_VIEW_ID_DECREMENT:
        case VIRTUAL_VIEW_ID_INCREMENT:
        case VIRTUAL_VIEW_ID_INPUT:
            findAccessibilityNodeInfosByTextInChild(searchedLowerCase, virtualViewId, result);
            return result;
    }
    return AccessibilityNodeProvider::findAccessibilityNodeInfosByText(searched, virtualViewId);
}

bool NumberPicker::AccessibilityNodeProviderImpl::performAction(int virtualViewId, int action, Bundle* arguments) {
    switch (virtualViewId) {
    case View::NO_ID: {
        switch (action) {
            case AccessibilityNodeInfo::ACTION_ACCESSIBILITY_FOCUS: {
                if (mAccessibilityFocusedView != virtualViewId) {
                    mAccessibilityFocusedView = virtualViewId;
                    mNP->requestAccessibilityFocus();
                    return true;
                }
            } return false;
            case AccessibilityNodeInfo::ACTION_CLEAR_ACCESSIBILITY_FOCUS: {
                if (mAccessibilityFocusedView == virtualViewId) {
                    mAccessibilityFocusedView = UNDEFINED;
                    mNP->clearAccessibilityFocus();
                    return true;
                }
                return false;
            }
            case AccessibilityNodeInfo::ACTION_SCROLL_FORWARD: {
                if (mNP->isEnabled() && (mNP->getWrapSelectorWheel() || mNP->getValue() < mNP->getMaxValue())) {
                    mNP->changeValueByOne(true);
                    return true;
                }
            } return false;
            case AccessibilityNodeInfo::ACTION_SCROLL_BACKWARD: {
                if (mNP->isEnabled() && (mNP->getWrapSelectorWheel() || mNP->getValue() > mNP->getMinValue())) {
                    mNP->changeValueByOne(false);
                    return true;
                }
            } return false;
        }
    } break;
    case VIRTUAL_VIEW_ID_INPUT: {
        switch (action) {
            case AccessibilityNodeInfo::ACTION_FOCUS: {
                if (mNP->isEnabled() && !mNP->mInputText->isFocused()) {
                    return mNP->mInputText->requestFocus();
                }
            } break;
            case AccessibilityNodeInfo::ACTION_CLEAR_FOCUS: {
                if (mNP->isEnabled() && mNP->mInputText->isFocused()) {
                    mNP->mInputText->clearFocus();
                    return true;
                }
                return false;
            }
            case AccessibilityNodeInfo::ACTION_CLICK: {
                if (mNP->isEnabled()) {
                    mNP->performClick();
                    return true;
                }
                return false;
            }
            case AccessibilityNodeInfo::ACTION_LONG_CLICK: {
                if (mNP->isEnabled()) {
                    mNP->performLongClick();
                    return true;
                }
                return false;
            }
            case AccessibilityNodeInfo::ACTION_ACCESSIBILITY_FOCUS: {
                if (mAccessibilityFocusedView != virtualViewId) {
                    mAccessibilityFocusedView = virtualViewId;
                    sendAccessibilityEventForVirtualView(virtualViewId, AccessibilityEvent::TYPE_VIEW_ACCESSIBILITY_FOCUSED);
                    mNP->mInputText->invalidate();
                    return true;
                }
            } return false;
            case  AccessibilityNodeInfo::ACTION_CLEAR_ACCESSIBILITY_FOCUS: {
                if (mAccessibilityFocusedView == virtualViewId) {
                    mAccessibilityFocusedView = UNDEFINED;
                    sendAccessibilityEventForVirtualView(virtualViewId, AccessibilityEvent::TYPE_VIEW_ACCESSIBILITY_FOCUS_CLEARED);
                    mNP->mInputText->invalidate();
                    return true;
                }
            } return false;
            default: {
                return mNP->mInputText->performAccessibilityAction(action, arguments);
            }
        }
    } return false;
    case VIRTUAL_VIEW_ID_INCREMENT: {
        switch (action) {
            case AccessibilityNodeInfo::ACTION_CLICK: {
                if (mNP->isEnabled()) {
                    mNP->changeValueByOne(true);
                    sendAccessibilityEventForVirtualView(virtualViewId,AccessibilityEvent::TYPE_VIEW_CLICKED);
                    return true;
                }
            } return false;
            case AccessibilityNodeInfo::ACTION_ACCESSIBILITY_FOCUS: {
                if (mAccessibilityFocusedView != virtualViewId) {
                    mAccessibilityFocusedView = virtualViewId;
                    sendAccessibilityEventForVirtualView(virtualViewId, AccessibilityEvent::TYPE_VIEW_ACCESSIBILITY_FOCUSED);
                    mNP->invalidate(0, mNP->mEndDividerEnd, mNP->mRight, mNP->mBottom-mNP->mEndDividerEnd);
                    return true;
                }
            } return false;
            case  AccessibilityNodeInfo::ACTION_CLEAR_ACCESSIBILITY_FOCUS: {
                if (mAccessibilityFocusedView == virtualViewId) {
                    mAccessibilityFocusedView = UNDEFINED;
                    sendAccessibilityEventForVirtualView(virtualViewId, AccessibilityEvent::TYPE_VIEW_ACCESSIBILITY_FOCUS_CLEARED);
                    mNP->invalidate(0, mNP->mEndDividerEnd, mNP->mRight, mNP->mBottom-mNP->mEndDividerEnd);
                    return true;
                }
            } return false;
        }
    } return false;
    case VIRTUAL_VIEW_ID_DECREMENT: {
        switch (action) {
            case AccessibilityNodeInfo::ACTION_CLICK: {
                if (mNP->isEnabled()) {
                    bool increment = (virtualViewId == VIRTUAL_VIEW_ID_INCREMENT);
                    mNP->changeValueByOne(increment);
                    sendAccessibilityEventForVirtualView(virtualViewId, AccessibilityEvent::TYPE_VIEW_CLICKED);
                    return true;
                }
            } return false;
            case AccessibilityNodeInfo::ACTION_ACCESSIBILITY_FOCUS: {
                if (mAccessibilityFocusedView != virtualViewId) {
                    mAccessibilityFocusedView = virtualViewId;
                    sendAccessibilityEventForVirtualView(virtualViewId, AccessibilityEvent::TYPE_VIEW_ACCESSIBILITY_FOCUSED);
                    mNP->invalidate(0, 0, mNP->mRight, mNP->mStartDividerStart);
                    return true;
                }
            } return false;
            case  AccessibilityNodeInfo::ACTION_CLEAR_ACCESSIBILITY_FOCUS: {
                if (mAccessibilityFocusedView == virtualViewId) {
                    mAccessibilityFocusedView = UNDEFINED;
                    sendAccessibilityEventForVirtualView(virtualViewId, AccessibilityEvent::TYPE_VIEW_ACCESSIBILITY_FOCUS_CLEARED);
                    mNP->invalidate(0, 0, mNP->mRight, mNP->mStartDividerStart);
                    return true;
                }
            } return false;
        }
    } return false;
    }
    return AccessibilityNodeProvider::performAction(virtualViewId, action, arguments);
}

void NumberPicker::AccessibilityNodeProviderImpl::sendAccessibilityEventForVirtualView(int virtualViewId, int eventType) {
    switch (virtualViewId) {
    case VIRTUAL_VIEW_ID_DECREMENT:
        if (hasVirtualDecrementButton()) {
            sendAccessibilityEventForVirtualButton(virtualViewId, eventType,
                    getVirtualDecrementButtonText());
        }
        break;
    case VIRTUAL_VIEW_ID_INPUT:
        sendAccessibilityEventForVirtualText(eventType);
        break;
    case VIRTUAL_VIEW_ID_INCREMENT:
        if (hasVirtualIncrementButton()) {
            sendAccessibilityEventForVirtualButton(virtualViewId, eventType,
                    getVirtualIncrementButtonText());
        }
        break;
    }
}

void NumberPicker::AccessibilityNodeProviderImpl::sendAccessibilityEventForVirtualText(int eventType) {
    if (AccessibilityManager::getInstance(mNP->mContext).isEnabled()) {
        AccessibilityEvent* event = AccessibilityEvent::obtain(eventType);
        mNP->mInputText->onInitializeAccessibilityEvent(*event);
        mNP->mInputText->onPopulateAccessibilityEvent(*event);
        event->setSource(mNP, VIRTUAL_VIEW_ID_INPUT);
        if (!mNP->requestSendAccessibilityEvent(mNP, *event)) event->recycle();  // AOSP: GC on drop
    }
}

void NumberPicker::AccessibilityNodeProviderImpl::sendAccessibilityEventForVirtualButton(int virtualViewId, int eventType,const std::string& text) {
    if (AccessibilityManager::getInstance(mNP->mContext).isEnabled()) {
        AccessibilityEvent* event = AccessibilityEvent::obtain(eventType);
        event->setClassName("Button");
        event->setPackageName("cdroid");
        event->getText().push_back(text);
        event->setEnabled(mNP->isEnabled());
        event->setSource(mNP, virtualViewId);
        if (!mNP->requestSendAccessibilityEvent(mNP, *event)) event->recycle();  // AOSP: GC on drop
    }
}

void NumberPicker::AccessibilityNodeProviderImpl::findAccessibilityNodeInfosByTextInChild(const std::string& searchedLowerCase,
        int virtualViewId, std::vector<AccessibilityNodeInfo*>& outResult) {
    switch (virtualViewId) {
        case VIRTUAL_VIEW_ID_DECREMENT: {
            std::string text = getVirtualDecrementButtonText();
            if (!TextUtils::isEmpty(text) && text.find(searchedLowerCase)!=std::string::npos){//.toLowerCase().contains(searchedLowerCase)) {
                outResult.push_back(createAccessibilityNodeInfo(VIRTUAL_VIEW_ID_DECREMENT));
            }
        } return;
        case VIRTUAL_VIEW_ID_INPUT: {
            std::string text = mNP->mInputText->getText();
            if (!TextUtils::isEmpty(text) && text.find(searchedLowerCase)!=std::string::npos){//toLowerCase().contains(searchedLowerCase)) {
                outResult.push_back(createAccessibilityNodeInfo(VIRTUAL_VIEW_ID_INPUT));
                return;
            }
            std::string contentDesc = mNP->mInputText->getText();
            if (!TextUtils::isEmpty(contentDesc) && contentDesc.find(searchedLowerCase)!=std::string::npos){//toLowerCase().contains(searchedLowerCase)) {
                outResult.push_back(createAccessibilityNodeInfo(VIRTUAL_VIEW_ID_INPUT));
                return;
            }
        } break;
        case VIRTUAL_VIEW_ID_INCREMENT: {
            std::string text = getVirtualIncrementButtonText();
            if (!TextUtils::isEmpty(text) && text.find(searchedLowerCase)!=std::string::npos){//toLowerCase().contains(searchedLowerCase)) {
                outResult.push_back(createAccessibilityNodeInfo(VIRTUAL_VIEW_ID_INCREMENT));
            }
        } return;
    }
}

AccessibilityNodeInfo* NumberPicker::AccessibilityNodeProviderImpl::createAccessibiltyNodeInfoForInputText(
        int left, int top, int right, int bottom) {
    AccessibilityNodeInfo* info = mNP->mInputText->createAccessibilityNodeInfo();
    info->setSource(mNP, VIRTUAL_VIEW_ID_INPUT);
    if (mAccessibilityFocusedView != VIRTUAL_VIEW_ID_INPUT) {
        info->addAction(AccessibilityNodeInfo::ACTION_ACCESSIBILITY_FOCUS);
    }
    if (mAccessibilityFocusedView == VIRTUAL_VIEW_ID_INPUT) {
        info->addAction(AccessibilityNodeInfo::ACTION_CLEAR_ACCESSIBILITY_FOCUS);
    }
    Rect boundsInParent;
    boundsInParent.set(left, top, right, bottom);
    info->setVisibleToUser(mNP->isVisibleToUser(&boundsInParent));
    info->setBoundsInParent(boundsInParent);
    Rect boundsInScreen = boundsInParent;
    int locationOnScreen[2];
    mNP->getLocationOnScreen(locationOnScreen);
    boundsInScreen.offset(locationOnScreen[0], locationOnScreen[1]);
    info->setBoundsInScreen(boundsInScreen);
    return info;
}

AccessibilityNodeInfo* NumberPicker::AccessibilityNodeProviderImpl::createAccessibilityNodeInfoForVirtualButton(int virtualViewId,
       const std::string& text, int left, int top, int right, int bottom) {
    AccessibilityNodeInfo* info = AccessibilityNodeInfo::obtain();
    info->setClassName("Button");
    info->setPackageName("cdroid");
    info->setSource(mNP, virtualViewId);
    info->setParent(mNP);
    info->setText(text);
    info->setClickable(true);
    info->setLongClickable(true);
    info->setEnabled(mNP->isEnabled());
    Rect boundsInParent;
    boundsInParent.set(left, top, right, bottom);
    info->setVisibleToUser(mNP->isVisibleToUser(&boundsInParent));
    info->setBoundsInParent(boundsInParent);
    Rect boundsInScreen = boundsInParent;
    int locationOnScreen[2];
    mNP->getLocationOnScreen(locationOnScreen);
    boundsInScreen.offset(locationOnScreen[0], locationOnScreen[1]);
    info->setBoundsInScreen(boundsInScreen);

    if (mAccessibilityFocusedView != virtualViewId) {
        info->addAction(AccessibilityNodeInfo::ACTION_ACCESSIBILITY_FOCUS);
    }
    if (mAccessibilityFocusedView == virtualViewId) {
        info->addAction(AccessibilityNodeInfo::ACTION_CLEAR_ACCESSIBILITY_FOCUS);
    }
    if (mNP->isEnabled()) {
        info->addAction(AccessibilityNodeInfo::ACTION_CLICK);
    }

    return info;
}

AccessibilityNodeInfo* NumberPicker::AccessibilityNodeProviderImpl::createAccessibilityNodeInfoForNumberPicker(int left, int top,int right, int bottom) {
    AccessibilityNodeInfo* info = AccessibilityNodeInfo::obtain();
    info->setClassName("NumberPicker");
    info->setPackageName("cdroid");
    info->setSource(mNP);

    if (hasVirtualDecrementButton()) {
        info->addChild(mNP, VIRTUAL_VIEW_ID_DECREMENT);
    }
    info->addChild(mNP, VIRTUAL_VIEW_ID_INPUT);
    if (hasVirtualIncrementButton()) {
        info->addChild(mNP, VIRTUAL_VIEW_ID_INCREMENT);
    }

    info->setParent((View*) mNP->getParentForAccessibility());
    info->setEnabled(mNP->isEnabled());
    info->setScrollable(true);

    const float applicationScale =1.f;//getContext().getResources().getCompatibilityInfo().applicationScale;

    Rect boundsInParent;
    boundsInParent.set(left, top, right, bottom);
    //boundsInParent.scale(applicationScale);
    info->setBoundsInParent(boundsInParent);

    info->setVisibleToUser(mNP->isVisibleToUser());

    Rect boundsInScreen = boundsInParent;
    int locationOnScreen[2];
    mNP->getLocationOnScreen(locationOnScreen);
    boundsInScreen.offset(locationOnScreen[0], locationOnScreen[1]);
    //boundsInScreen.scale(applicationScale);
    info->setBoundsInScreen(boundsInScreen);

    if (mAccessibilityFocusedView != View::NO_ID) {
        info->addAction(AccessibilityNodeInfo::ACTION_ACCESSIBILITY_FOCUS);
    }
    if (mAccessibilityFocusedView == View::NO_ID) {
        info->addAction(AccessibilityNodeInfo::ACTION_CLEAR_ACCESSIBILITY_FOCUS);
    }
    if (mNP->isEnabled()) {
        if (mNP->getWrapSelectorWheel() || mNP->getValue() < mNP->getMaxValue()) {
            info->addAction(AccessibilityNodeInfo::ACTION_SCROLL_FORWARD);
        }
        if (mNP->getWrapSelectorWheel() || mNP->getValue() > mNP->getMinValue()) {
            info->addAction(AccessibilityNodeInfo::ACTION_SCROLL_BACKWARD);
        }
    }

    return info;
}

bool NumberPicker::AccessibilityNodeProviderImpl::hasVirtualDecrementButton() {
    return mNP->getWrapSelectorWheel() || mNP->getValue() > mNP->getMinValue();
}

bool NumberPicker::AccessibilityNodeProviderImpl::hasVirtualIncrementButton() {
    return mNP->getWrapSelectorWheel() || mNP->getValue() < mNP->getMaxValue();
}

std::string NumberPicker::AccessibilityNodeProviderImpl::getVirtualDecrementButtonText()const{
    int value = mNP->mValue - 1;
    if (mNP->mWrapSelectorWheel) {
        value = mNP->getWrappedSelectorIndex(value);
    }
    if (value >= mNP->mMinValue) {
        return (mNP->mDisplayedValues.empty()) ? mNP->formatNumber(value)
                : mNP->mDisplayedValues[value - mNP->mMinValue];
    }
    return "";
}

std::string NumberPicker::AccessibilityNodeProviderImpl::getVirtualIncrementButtonText()const{
    int value = mNP->mValue + 1;
    if (mNP->mWrapSelectorWheel) {
        value = mNP->getWrappedSelectorIndex(value);
    }
    if (value <= mNP->mMaxValue) {
        return (mNP->mDisplayedValues.empty()) ? mNP->formatNumber(value)
                : mNP->mDisplayedValues[value - mNP->mMinValue];
    }
    return "";
}
}//namespace
