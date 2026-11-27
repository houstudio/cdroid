/*********************************************************************************
+ * Copyright (C) [2019] [houzh@msn.com]
+ *
+ * This library is free software; you can redistribute it and/or
+ * modify it under the terms of the GNU Lesser General Public
+ * License as published by the Free Software Foundation; either
+ * version 2.1 of the License, or (at your option) any later version.
+ *
+ * This library is distributed in the hope that it will be useful,
+ * but WITHOUT ANY WARRANTY; without even the implied warranty of
+ * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
+ * Lesser General Public License for more details.
+ *
+ * You should have received a copy of the GNU Lesser General Public
+ * License along with this library; if not, write to the Free Software
+ * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
+ *********************************************************************************/
#ifndef __ADAPTERVIEW_ANIMATOR_H__
#define __ADAPTERVIEW_ANIMATOR_H__
#include <core/cdroidefs.h>
#include <widget/adapterview.h>
#include <widget/framelayout.h>

namespace cdroid{

class CDROID_PUBLIC_API AdapterViewAnimator:public AdapterView{
private:
    static constexpr int DEFAULT_ANIMATION_DURATION = 200;
    /* Private touch states.*/
    static constexpr int TOUCH_MODE_NONE = 0;
    static constexpr int TOUCH_MODE_DOWN_IN_CURRENT_VIEW = 1;
    static constexpr int TOUCH_MODE_HANDLED = 2;
    int mRestoreWhichChild = -1;
    /* Current touch state.*/
    Runnable mPendingCheckForTap;
    /* ACTION_UP posts performItemClick() after the pressed-state duration.
     * A member (not a temporary lambda) keeps the queued post pullable: the
     * dtor and every re-tap removeCallbacks() it first (no GC to rely on;
     * removeCallbacks matches by functor identity, so a fresh temporary
     * could never be pulled back out of the queue). */
    Runnable mPendingPerformItemClick;
    int mTouchMode = TOUCH_MODE_NONE;

    class ViewAndMetaData {
    public:
        View* view;
        int relativeIndex;
        int adapterPosition;
        long itemId;
    public:
        ViewAndMetaData(View* view, int relativeIndex, int adapterPosition, long itemId);
    };
protected:
    int mWhichChild = 0;
    int mActiveOffset = 0;
    int mMaxNumActiveViews = 1;
    int mCurrentWindowStart = 0;
    int mCurrentWindowEnd = -1;
    int mCurrentWindowStartUnbounded = 0;
    int mReferenceChildWidth = -1;
    int mReferenceChildHeight = -1;

    std::unordered_map<int, ViewAndMetaData*> mViewsMap;
    std::vector<int> mPreviousViews;
    /* mDataSetObserver lives on AdapterView (value member) */
    /* mAdapter is AdapterView's member now (a local shadow left the base
     * dtor's central unregister reading a null base slot). */

    bool mAnimateFirstTime = true;
    bool mDeferNotifyDataSetChanged = false;
    bool mFirstTime = true;
    bool mLoopViews = true;

    ObjectAnimator* mInAnimation = nullptr;   // attr resolution installs the default
    ObjectAnimator* mOutAnimation = nullptr;  // when no in/outAnimation attr is set
private:
    void initViewAnimator();
    void setDisplayedChild(int whichChild, bool animate);
    ViewAndMetaData* getMetaDataForChild(View* child);
    void addChild(View* child);
    void measureChildren();
protected:
    void configureViewAnimator(int numVisibleViews, int activeOffset);
    /* AOSP keeps these package-private but Java dispatches them virtually —
     * StackView overrides both. A non-virtual base would name-hide the
     * override and showOnly() would keep running this class's crossfade. */
    virtual void transformViewForTransition(int fromIndex, int toIndex, View* view, bool animate);
    ObjectAnimator* getDefaultInAnimation();
    ObjectAnimator* getDefaultOutAnimation();
    virtual void applyTransformForChildAtIndex(View* child, int relativeIndex);
    int modulo(int pos, int size);
    View* getViewAtRelativeIndex(int relativeIndex);
    int getNumActiveViews();
    int getWindowSize();
    /* AOSP keeps this package-private but Java still dispatches virtually —
     * StackView overrides it with its own LayoutParams subclass. A non-virtual
     * base would name-hide the override and every child would get a plain
     * root LayoutParams, which StackView's C-style LP casts then read past. */
    virtual LayoutParams* createOrReuseLayoutParams(View* v);
    void refreshChildren();
    virtual FrameLayout* getFrameForChild();
    virtual void showOnly(int childIndex, bool animate);
    virtual void showTapFeedback(View* v);
    virtual void hideTapFeedback(View* v);
    /* AOSP AdapterViewAnimator.java:1100 - RemotableViewMethod stub the host
     * calls before advancing this animator remotely; AdapterViewFlipper
     * overrides it to stop its own auto-advance (the old C++ base lacked it,
     * which made the flipper's override an orphan instead of an override). */
    virtual void fyiWillBeAdvancedByHostKThx();
    void cancelHandleClick();
    void onMeasure(int widthMeasureSpec, int heightMeasureSpec)override;
    void checkForAndHandleDataChanged();
    void onLayout(bool changed, int left, int top, int width, int height)override;
public:
    AdapterViewAnimator(Context*ctx);   // AOSP AdapterViewAnimator(Context)
    AdapterViewAnimator(Context* context,const AttributeSet* attrs);
    AdapterViewAnimator(Context* context,const AttributeSet* attrs,int defStyleAttr);
    ~AdapterViewAnimator()override;
    std::string getAccessibilityClassName()const override;
    void setDisplayedChild(int whichChild);
    int getDisplayedChild();
    virtual void showNext();
    virtual void showPrevious();
    bool onTouchEvent(MotionEvent& ev)override;
    View* getCurrentView();
    ObjectAnimator* getInAnimation();
    void setInAnimation(ObjectAnimator* inAnimation);
    ObjectAnimator* getOutAnimation();
    void setOutAnimation(ObjectAnimator* outAnimation);
    void setInAnimation(Context* context,int resourceID);
    void setOutAnimation(Context* context,int resourceID);
    void setAnimateFirstView(bool animate);
    int getBaseline()override;
    Adapter* getAdapter()override;
    void setAdapter(Adapter* adapter)override;
    void setSelection(int position)override;
    View* getSelectedView()override;
    void deferNotifyDataSetChanged();
    virtual void advance();

    class SavedState : public View::BaseSavedState {
    public:
        int whichChild;
        SavedState(Parcelable& superState, int whichChild);
        SavedState(Parcel& in);
        void writeToParcel(Parcel& dest, int flags) override;
    };
    Parcelable* onSaveInstanceState() override;
    void onRestoreInstanceState(Parcelable& state) override;
};

}//namepace
#endif
