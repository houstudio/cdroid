#include <core/cdroidefs.h>   // CDROID_PUBLIC_API (internal_R.h is this TU's first cdroid header)
#include <widget/internal_R.h>
#include <core/context.h>
#include <widget/checkedtextview.h>
#include <core/cdroidefs.h>   // CDROID_PUBLIC_API (framework_styleable.h is this TU's first cdroid header)
#include <widget/framework_styleable.h>
namespace cdroid{
using namespace cdroid::internal;

DECLARE_WIDGET2(CheckedTextView, "android.widget.CheckedTextView");

// AOSP CheckedTextView.CHECKED_STATE_SET = { android.R.attr.state_checked }.
static const std::vector<int> CHECKED_STATE_SET = { R::attr::state_checked };

CheckedTextView::CheckedTextView(Context*ctx)
    :CheckedTextView(ctx,nullptr){}

CheckedTextView::CheckedTextView(Context* context,const AttributeSet* a):CheckedTextView(context,a,0){}

CheckedTextView::CheckedTextView(Context* context,const AttributeSet* pAttrs,int defStyleAttr):TextView(context,pAttrs, defStyleAttr){
    auto ta = context->obtainStyledAttributes(pAttrs, R::styleable::CheckedTextView, defStyleAttr);

    mCheckMarkDrawable = nullptr;
    mCheckMarkTintList = nullptr;
    mHasCheckMarkTintMode = false;
    mHasCheckMarkTint = false;

    Drawable* d = ta->getDrawable(R::styleable::CheckedTextView_checkMark);
    if (d) setCheckMarkDrawable(d);

    if (ta->hasValue(R::styleable::CheckedTextView_checkMarkTintMode)) {
        mCheckMarkBlendMode = ta->getInt(R::styleable::CheckedTextView_checkMarkTintMode, -1);
        mHasCheckMarkTintMode = true;
    }
    if (ta->hasValue(R::styleable::CheckedTextView_checkMarkTint)) {
        mCheckMarkTintList = ta->getColorStateList(R::styleable::CheckedTextView_checkMarkTint);
        mHasCheckMarkTint = (mCheckMarkTintList != nullptr);
    }
    mChecked = false;
    mCheckMarkGravity = ta->getInt(R::styleable::CheckedTextView_checkMarkGravity, Gravity::END);

    const bool checked = ta->getBoolean(R::styleable::CheckedTextView_checked, false);
    setChecked(checked);
    applyCheckMarkTint();

}

CheckedTextView::~CheckedTextView(){
    delete mCheckMarkDrawable;
}

void CheckedTextView::toggle() {
    setChecked(!mChecked);
}

bool CheckedTextView::isChecked()const{
   return mChecked;
}

void CheckedTextView::setChecked(bool checked) {
    doSetChecked(checked);
}

void CheckedTextView::doSetChecked(bool checked) {
    if (mChecked != checked) {
        mChecked = checked;
        refreshDrawableState();
        notifyViewAccessibilityStateChangedIfNeeded(AccessibilityEvent::CONTENT_CHANGE_TYPE_UNDEFINED);
    }
}

void CheckedTextView::setCheckMarkDrawable(int resId) {
    if (resId != 0 && resId == mCheckMarkResource) {
        return;
    }

    Drawable* d = resId != 0 ? getContext()->getDrawable(resId) : nullptr;
    setCheckMarkDrawableInternal(d, resId);
}

void CheckedTextView::setCheckMarkDrawable(Drawable* d) {
    setCheckMarkDrawableInternal(d, 0);
}

void CheckedTextView::setCheckMarkDrawableInternal(Drawable* d,int resId){
    if (mCheckMarkDrawable) {
        mCheckMarkDrawable->setCallback(nullptr);
        unscheduleDrawable(*mCheckMarkDrawable);
    }

    mNeedRequestlayout = (d != mCheckMarkDrawable);

    // AOSP's GC reclaims the replaced check mark; ours is an owned pointer
    // (see ~CheckedTextView) — delete it unless the same instance was re-set.
    if (mCheckMarkDrawable && d != mCheckMarkDrawable) {
        delete mCheckMarkDrawable;
        mCheckMarkDrawable = nullptr;
    }

    if (d != nullptr) {
        d->setCallback(this);
        d->setVisible(getVisibility() == VISIBLE, false);
        d->setState(CHECKED_STATE_SET);

        // Record the intrinsic dimensions when in "checked" state.
        setMinHeight(d->getIntrinsicHeight());
        mCheckMarkWidth = d->getIntrinsicWidth();

        d->setState(getDrawableState());
    } else {
        mCheckMarkWidth = 0;
    }

    mCheckMarkDrawable = d;
    mCheckMarkResource = resId;

    applyCheckMarkTint();

    // Do padding resolution. This will call internalSetPadding() and do a
    // requestLayout() if needed.
    resolvePadding();
}

void CheckedTextView::setCheckMarkTintList(const cdroid::RefPtr<ColorStateList>&tint){
    if(mCheckMarkTintList!=tint){
        mCheckMarkTintList = tint;
        mHasCheckMarkTint = (tint!=nullptr);
        applyCheckMarkTint();
    }
}

const cdroid::RefPtr<ColorStateList> CheckedTextView::getCheckMarkTintList()const{
    return mCheckMarkTintList;
}

void CheckedTextView::setCheckMarkTintMode(int blendMode) {
    mCheckMarkBlendMode = blendMode;
    mHasCheckMarkTintMode = true;
    applyCheckMarkTint();
}

void CheckedTextView::applyCheckMarkTint() {
    if (mCheckMarkDrawable && (mHasCheckMarkTint || mHasCheckMarkTintMode)) {
        mCheckMarkDrawable = mCheckMarkDrawable->mutate();

        if (mHasCheckMarkTint) {
            mCheckMarkDrawable->setTintList(mCheckMarkTintList);
        }

        if (mHasCheckMarkTintMode) mCheckMarkDrawable->setTintBlendMode(mCheckMarkBlendMode);

        // The drawable (or one of its children) may not have been
        // stateful before applying the tint, so let's try again.
        if (mCheckMarkDrawable->isStateful()) {
            mCheckMarkDrawable->setState(getDrawableState());
        }
    }
}

void CheckedTextView::setVisibility(int visibility) {
    TextView::setVisibility(visibility);

    if (mCheckMarkDrawable) {
        mCheckMarkDrawable->setVisible(visibility == VISIBLE, false);
    }
}

void CheckedTextView::jumpDrawablesToCurrentState() {
    TextView::jumpDrawablesToCurrentState();

    if (mCheckMarkDrawable) {
        mCheckMarkDrawable->jumpToCurrentState();
    }
}

bool CheckedTextView::verifyDrawable(Drawable* who)const{
    return who == mCheckMarkDrawable || TextView::verifyDrawable(who);
}

Drawable* CheckedTextView::getCheckMarkDrawable()const{
    return mCheckMarkDrawable;
}

void CheckedTextView::internalSetPadding(int left, int top, int right, int bottom) {
    TextView::internalSetPadding(left, top, right, bottom);
    setBasePadding(isCheckMarkAtStart());
}

void CheckedTextView::onRtlPropertiesChanged(int layoutDirection) {
    TextView::onRtlPropertiesChanged(layoutDirection);
    updatePadding();
}

void CheckedTextView::updatePadding() {
    resetPaddingToInitialValues();
    const int newPadding = (mCheckMarkDrawable) ?
         mCheckMarkWidth + mBasePadding : mBasePadding;
    if (isCheckMarkAtStart()) {
        mNeedRequestlayout |= (mPaddingLeft != newPadding);
        mPaddingLeft = newPadding;
    } else {
        mNeedRequestlayout |= (mPaddingRight != newPadding);
        mPaddingRight = newPadding;
    }
    if (mNeedRequestlayout) {
        requestLayout();
        mNeedRequestlayout = false;
    }
}

void CheckedTextView::setBasePadding(bool checkmarkAtStart) {
    if (checkmarkAtStart) {
        mBasePadding = mPaddingLeft;
    } else {
        mBasePadding = mPaddingRight;
    }
}

bool CheckedTextView::isCheckMarkAtStart() {
    const int gravity = Gravity::getAbsoluteGravity(mCheckMarkGravity, getLayoutDirection());
    const int hgrav = gravity & Gravity::HORIZONTAL_GRAVITY_MASK;
    return hgrav == Gravity::LEFT;
}

void CheckedTextView::onDetachedFromWindowInternal(){
    TextView::onDetachedFromWindowInternal();
    if(mCheckMarkDrawable)
        unscheduleDrawable(*mCheckMarkDrawable);
}

void CheckedTextView::onDraw(Canvas& canvas) {
    TextView::onDraw(canvas);

    Drawable* checkMarkDrawable = mCheckMarkDrawable;
    if (checkMarkDrawable != nullptr) {
       const int verticalGravity = getGravity() & Gravity::VERTICAL_GRAVITY_MASK;
       const int height = checkMarkDrawable->getIntrinsicHeight();

       int y = 0;

       switch (verticalGravity) {
       case Gravity::BOTTOM:
            y = getHeight() - height;
            break;
       case Gravity::CENTER_VERTICAL:
            y = (getHeight() - height) / 2;
            break;
       }

       const bool checkMarkAtStart = isCheckMarkAtStart();
       const int width = getWidth();
       const int top = y;
       int left,right;
       if (checkMarkAtStart) {
           left = mBasePadding;
           //right = left + mCheckMarkWidth;
       } else {
           //right = width - mBasePadding;
           left = width - mBasePadding - mCheckMarkWidth;
       }
       checkMarkDrawable->setBounds(mScrollX + left, top, mCheckMarkWidth, height);
       checkMarkDrawable->draw(canvas);

       Drawable* background = getBackground();
       if (background != nullptr) {
           background->setHotspotBounds(mScrollX + left, top, mCheckMarkWidth, height);
       }
    }
}

std::vector<int> CheckedTextView::onCreateDrawableState(int extraSpace){
    std::vector<int> drawableState = TextView::onCreateDrawableState(extraSpace);
    if (isChecked()) {
        mergeDrawableStates(drawableState, CHECKED_STATE_SET);
    }
    return drawableState;
}

void CheckedTextView::drawableStateChanged() {
    TextView::drawableStateChanged();

    Drawable* checkMarkDrawable = mCheckMarkDrawable;
    if (checkMarkDrawable && checkMarkDrawable->isStateful()
            && checkMarkDrawable->setState(getDrawableState())) {
        invalidateDrawable(*checkMarkDrawable);
    }
}

void CheckedTextView::drawableHotspotChanged(float x, float y) {
    TextView::drawableHotspotChanged(x, y);

    if (mCheckMarkDrawable) {
        mCheckMarkDrawable->setHotspot(x, y);
    }
}

std::string CheckedTextView::getAccessibilityClassName()const{
    return "CheckedTextView";
}

void CheckedTextView::onInitializeAccessibilityEventInternal(AccessibilityEvent& event) {
    TextView::onInitializeAccessibilityEventInternal(event);
    event.setChecked(mChecked);
}

void CheckedTextView::onInitializeAccessibilityNodeInfoInternal(AccessibilityNodeInfo& info) {
    TextView::onInitializeAccessibilityNodeInfoInternal(info);
    info.setCheckable(true);
    info.setChecked(mChecked);
}

// AOSP CheckedTextView.java:549 — the checked flag rides its own SavedState.
Parcelable* CheckedTextView::onSaveInstanceState() {
    Parcelable* superState = TextView::onSaveInstanceState();

    SavedState* ss = new SavedState(superState);
    ss->setParcelName("android.widget.CheckedTextView$SavedState");

    ss->checked = isChecked();
    return ss;
}

// AOSP CheckedTextView.java:559.
void CheckedTextView::onRestoreInstanceState(Parcelable& state) {
    auto* ss = dynamic_cast<SavedState*>(&state);
    if (ss == nullptr) {   // not ours: hand up the chain (AOSP throws; be lenient)
        TextView::onRestoreInstanceState(state);
        return;
    }
    TextView::onRestoreInstanceState(*ss->getSuperState());
    setChecked(ss->checked);
    requestLayout();
}

// AOSP CheckedTextView.SavedState.CREATOR.
REGISTER_PARCEL_CREATOR_NESTED(CheckedTextView::SavedState, CheckedTextViewSavedState,
        "android.widget.CheckedTextView$SavedState")

}
