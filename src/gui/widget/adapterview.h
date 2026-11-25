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
#ifndef __ADAPTER_VIEW_H__
#define __ADAPTER_VIEW_H__
#include <core/cdroidefs.h>
#include <view/viewgroup.h>
#include <widget/adapter.h>
namespace cdroid{
class CDROID_PUBLIC_API AdapterView:public ViewGroup{
private:
    // Liveness belt for the posted mSelectionNotifier (PopupWindow idiom):
    // detach-purge can be skipped on teardown paths that delete the tree
    // directly, and the posted lambda must never fire into a freed AdapterView.
    std::shared_ptr<bool> mSelectionNotifierAlive = nullptr;
public:
    enum{
        ITEM_VIEW_TYPE_IGNORE=-1,
	    ITEM_VIEW_TYPE_HEADER_OR_FOOTER=-2	
    };
    enum{
        SYNC_SELECTED_POSITION =0,
        SYNC_FIRST_POSITION =1,
        INVALID_ROW_ID   =-1,
        INVALID_POSITION =-1,
        SYNC_MAX_DURATION_MILLIS=100
    };
    struct CDROID_PUBLIC_API OnItemSelectedListener{
        std::function<void(AdapterView&parent, View& view, int position, long id)>onItemSelected;
        std::function<void(AdapterView&parent)>onNothingSelected;
    };
    typedef std::function<void (AdapterView& parent,View& view, int position, long id)>OnItemClickListener;
    typedef std::function<bool (AdapterView& parent,View& view, int position, long id)>OnItemLongClickListener;
    
    class CDROID_PUBLIC_API AdapterContextMenuInfo:public ContextMenuInfo {
    public: 
        AdapterContextMenuInfo(View* targetView, int position, long id);
        /**
         * The child view for which the context menu is being displayed. This
         * will be one of the children of this AdapterView.
         */
        View* targetView;

        /**
         * The position in the adapter for which the context menu is being
         * displayed.
         */
        int position;

        /**
         * The row id of the item for which the context menu is being displayed.
         */
        long id;
    };
private:
    int mDesiredFocusableState;
    /* AOSP `Parcelable mInstanceState` (null semantics): the state captured at
     * onInvalidated, restored when a stable-id adapter is repopulated. */
    Parcelable* mInstanceState = nullptr;
    Runnable mSelectionNotifier;
    Runnable mPendingSelectionNotifier;
    void initAdapterView();
    void updateEmptyStatus(bool empty);
    void dispatchOnItemSelected();
    void fireOnSelected();
    void performAccessibilityActionsOnSelected();
    bool isScrollableForAccessibility();
    void doSectionNotify();
protected:
    bool mDataChanged;
    bool mInLayout;
    bool mIsVertical;
    bool mNeedSync;
    bool mBlockLayoutRequests;
    bool mDesiredFocusableInTouchModeState;
    int mLayoutHeight;
    int mFirstPosition;
    int mSpecificTop;
    int mOldItemCount;
    int mItemCount;
    int mSelectedPosition;
    int mNextSelectedPosition;
    int mOldSelectedPosition;
    int mSyncMode;
    int mSyncPosition;
    long mSelectedRowId;
    long mNextSelectedRowId;
    long mOldSelectedRowId;
    long mSyncRowId;
    long mSyncHeight;
    Adapter* mAdapter;
    View* mEmptyView;
    OnItemSelectedListener mOnItemSelectedListener;
    OnItemClickListener mOnItemClickListener;
    OnItemLongClickListener mOnItemLongClickListener;
    void onDetachedFromWindow()override;
    /* Value-semantic data observer (AOSP AdapterView.mDataSetObserver field
     * + its AdapterDataSetObserver, collapsed): registered per live adapter
     * via registerAdapterObserver(), unregistered at teardown by contract.
     * The callbacks simply forward to the two hooks below. */
    DataSetObserver mDataSetObserver;
    void registerAdapterObserver(Adapter* adapter);
    void unregisterAdapterObserver();
    void onAdapterDataChanged();
    void onAdapterDataInvalidated();
    void onDatasetChange(int );
    void onLayout(bool changed, int left, int top, int width, int height)override; 
    virtual void handleDataChanged();
    void checkSelectionChanged();
    virtual void selectionChanged();
    void checkFocus();
    void rememberSyncState();
    int  findSyncPosition();
public:
    AdapterView(Context*ctx);   // AOSP AdapterView(Context)
    AdapterView(Context*ctx,const AttributeSet*atts);
    AdapterView(Context*ctx,const AttributeSet* attrs,int defStyleAttr);
    ~AdapterView()override;
    virtual Adapter*getAdapter();
    virtual void setAdapter(Adapter*)=0;
    int getFirstVisiblePosition()const;
    int getLastVisiblePosition()const;
    int getPositionForView(View* view);
    //Sets the view to show if the adapter is empty
    void setEmptyView(View* emptyView);
    View* getEmptyView();
    void* getItemAtPosition(int position);
    long getItemIdAtPosition(int position);
    void addView(View*,int,ViewGroup::LayoutParams*)override;
    /* AOSP AdapterView throws UnsupportedOperationException on every addView
     * form; the port's documented divergence is a silent no-op. Overriding
     * the convenience forms too - the ViewGroup base generates a default
     * LayoutParams BEFORE dispatching to the 3-arg virtual, so without
     * these the no-op swallowed an orphaned 56B LP per call (review d5 W4). */
    void addView(View* child) override {}
    void addView(View* child, int index) override {}
    void addView(View* child, ViewGroup::LayoutParams* params) override {}
    // (the w/h convenience form is NOT virtual on the base - it funnels
    //  through addView(child, MATCH_PARENT, MATCH_PARENT)->3-arg, already
    //  covered above; the 56B orphan only rode the virtual 1/2-arg forms)
    void removeView(View* child)override;
    void removeViewAt(int index)override;
    void removeAllViews()override;
    int getSelectedItemPosition()const;
    long getSelectedItemId()const;
    void*getSelectedItem();
    void setNextSelectedPositionInt(int position);
    virtual void setSelectedPositionInt(int position);
    virtual int lookForSelectablePosition(int position, bool lookDown);
    virtual int getCount();
    bool isInFilterMode();
    void setFocusable(int focusable)override;
    void setFocusableInTouchMode(bool focusable)override;
    virtual View* getSelectedView()=0;
    virtual void setSelection(int position)=0;
    virtual bool performItemClick(View& view, int position, long id);
    
    virtual void setOnItemClickListener(const OnItemClickListener& listener);
    OnItemClickListener getOnItemClickListener() const;
    void setOnItemSelectedListener(const OnItemSelectedListener& listener);
    OnItemSelectedListener getOnItemSelectedListener()const;
    void setOnItemLongClickListener(const OnItemLongClickListener& listener);
    OnItemLongClickListener getOnItemLongClickListener() const;

    std::string getAccessibilityClassName()const override;
    bool dispatchPopulateAccessibilityEventInternal(AccessibilityEvent& event)override;
    bool onRequestSendAccessibilityEventInternal(View* child, AccessibilityEvent& event)override;
    void onInitializeAccessibilityNodeInfoInternal(AccessibilityNodeInfo& info)override;
    void onInitializeAccessibilityEventInternal(AccessibilityEvent& event)override;
};

}//namespace

#endif
