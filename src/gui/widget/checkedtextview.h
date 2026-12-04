#ifndef __CHECKED_TEXTVIEW_H__
#define __CHECKED_TEXTVIEW_H__
#include <core/cdroidefs.h>
#include <widget/textview.h>
#include <widget/checkable.h>
namespace cdroid{

class CDROID_PUBLIC_API CheckedTextView:public TextView,public Checkable{
private:
    bool mChecked;

    int mCheckMarkResource = 0;
    Drawable* mCheckMarkDrawable;
    cdroid::RefPtr<ColorStateList> mCheckMarkTintList;
    int mCheckMarkBlendMode = -1; /* null == -1; otherwise a BlendMode value */
    bool mHasCheckMarkTint = false;
    bool mHasCheckMarkTintMode = false;

    int mBasePadding = 0;          // read by updatePadding before first measure
    int mCheckMarkWidth = 0;       // only set once the checkmark resolves size
    int mCheckMarkGravity = Gravity::END;

    bool mNeedRequestlayout = false;
private:
    void setCheckMarkDrawableInternal(Drawable* d,int resId);
    void applyCheckMarkTint();
    void updatePadding();
    void setBasePadding(bool checkmarkAtStart);
    bool isCheckMarkAtStart();
protected:
    void doSetChecked(bool checked);
    bool verifyDrawable(Drawable* who)const override;
    void internalSetPadding(int left, int top, int right, int bottom)override;
    void onDetachedFromWindowInternal()override;
    void onDraw(Canvas& canvas)override;
    std::vector<int>onCreateDrawableState(int)override;
    void drawableStateChanged()override;
    void drawableHotspotChanged(float x, float y)override;
public:
    class SavedState;   // defined after the class (AOSP's static inner class)
    Parcelable* onSaveInstanceState()override;      // AOSP public (CheckedTextView.java:549)
    void onRestoreInstanceState(Parcelable& state)override;   // :559
    CheckedTextView(Context*ctx);   // AOSP CheckedTextView(Context)
    CheckedTextView(Context* context,const AttributeSet* attrs);
    CheckedTextView(Context* context,const AttributeSet* attrs,int defStyleAttr);
    ~CheckedTextView()override;

    void toggle()override;
    bool isChecked()const override;
    void setChecked(bool checked)override;

    Drawable* getCheckMarkDrawable()const;
    void setCheckMarkDrawable(int resId);
    void setCheckMarkDrawable(Drawable* d);
    void setCheckMarkTintList(const cdroid::RefPtr<ColorStateList>&tint);
    const cdroid::RefPtr<ColorStateList> getCheckMarkTintList()const;
    // android-36 set/getCheckMarkTintMode (BlendMode; the port encodes the
    // mode as int, -1 == unset/null).
    void setCheckMarkTintMode(int blendMode);
    int getCheckMarkTintMode() const { return mHasCheckMarkTintMode ? mCheckMarkBlendMode : -1; }
    void setVisibility(int visibility)override;
    void jumpDrawablesToCurrentState()override;
    void onRtlPropertiesChanged(int layoutDirection)override;

    std::string getAccessibilityClassName()const override;
    void onInitializeAccessibilityEventInternal(AccessibilityEvent& event)override;
    void onInitializeAccessibilityNodeInfoInternal(AccessibilityNodeInfo& info)override;
};

/* AOSP CheckedTextView.SavedState (CheckedTextView.java:505): the checked
 * flag that survives save/restore. */
class CDROID_PUBLIC_API CheckedTextView::SavedState:public View::BaseSavedState {
public:
    bool checked = false;
    explicit SavedState(Parcelable* superState) : View::BaseSavedState(superState) {}
    /* AOSP reads the boxed Boolean through in.readValue(null) — the port's
     * parcel surface takes the bool directly (in-memory channel). */
    explicit SavedState(Parcel& in) : View::BaseSavedState(in), checked(in.readBoolean()) {}
    void writeToParcel(Parcel& out, int flags)override{
        View::BaseSavedState::writeToParcel(out, flags);
        out.writeBoolean(checked);
    }
};
}//endof namespace

#endif
