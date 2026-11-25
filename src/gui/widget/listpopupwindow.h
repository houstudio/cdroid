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
#ifndef __LISTPOPUP_WINDOW_H__
#define __LISTPOPUP_WINDOW_H__
#include <core/cdroidefs.h>
#include <widget/dropdownlistview.h>
#include <memory>
#include <widget/popupwindow.h>
namespace cdroid{

class CDROID_PUBLIC_API ListPopupWindow{
public:
    static constexpr int POSITION_PROMPT_ABOVE = 0;
    static constexpr int POSITION_PROMPT_BELOW = 1;
    static constexpr int EXPAND_LIST_TIMEOUT = 250;
private:
    Context*mContext;
    Handler*mHandler;
    std::shared_ptr<bool> mAliveFlag;  // gates the inner dismiss wrapper (dtor lowers it)
    ListAdapter* mAdapter;
    DropDownListView*mDropDownList;
    int mDropDownHeight = LayoutParams::WRAP_CONTENT;
    int mDropDownWidth = LayoutParams::WRAP_CONTENT;
    int mDropDownHorizontalOffset = 0;
    int mDropDownVerticalOffset = 0;
    // AOSP mDropDownVerticalOffsetSet (36:82): "explicitly set" is a separate
    // flag, NOT a zero check — 0 set explicitly must survive buildDropDown's
    // derive-from-background (36:1260), and unset must read back 0 (36:460).
    bool mDropDownVerticalOffsetSet = false;
    int mDropDownWindowLayoutType = 0;
    int mDropDownGravity = Gravity::NO_GRAVITY;
    int mPromptPosition = POSITION_PROMPT_BELOW;
    int mListItemExpandMaximum = 0;
    bool mModal = true;
    bool mDropDownAlwaysVisible = false;
    bool mForceIgnoreOutsideTouch = false;
    DataSetObserver mObserver;   // value; onChanged set = registered
    View*mPromptView;
    View*mDropDownAnchorView;
    Drawable*mDropDownListHighlight;
    AdapterView::OnItemClickListener mItemClickListener;
    AdapterView::OnItemSelectedListener mItemSelectedListener;
    ListView::OnScrollListener mScrollListener;
    Rect mEpicenterBounds;
    uint8_t mOverlapAnchor;/*0xFF unset 1:true,0:false*/
    Runnable mResizePopupRunnable;
    Runnable mShowDropDownRunnable;
    Runnable mHideSelector;
    View::OnTouchListener mTouchInterceptor;
    // The app-facing dismiss listener, kept HERE (not forwarded to the inner
    // PopupWindow): the wrapper installed on mPopup runs this ListPopupWindow's
    // post-dismiss member cleanup before handing control to the app, so an
    // owner deleting it inside the listener no longer leaves dismiss() about to
    // touch freed members (delete-at-any-time).
    PopupWindow::OnDismissListener mOnDismissListener;
protected:
    PopupWindow*mPopup;
    /* Derived teardown that DELETES the adapter it handed to setAdapter
     * (Spinner's popups retire their DropDownAdapter wrap in their own
     * destructor) must call this first: it clears our adapter reference so
     * our dtor's observer-unregister hygiene cannot forward through the
     * freed wrap (Spinner's sever ordering intentionally makes that
     * unregister a no-op for a dead host anyway). */
    void retireAdapterReference() { mAdapter = nullptr; }
    /* Contract-shaped teardown: unregister the popup observer through the
     * adapter while it is provably alive — the caller guarantees the
     * adapter outlives this window (the port's rule everywhere: the owner
     * frees adapters only after their views; AbsListView detaches the same
     * way). Derived classes that delete their adapter in their own
     * destructor call this first, then retireAdapterReference. */
    void unregisterPopupObserver() {
        if (mAdapter != nullptr && static_cast<bool>(mObserver))
            mAdapter->unregisterDataSetObserver(mObserver);
        mObserver = DataSetObserver();   // clear: the sentinel must read "absent"
    }
private:
    void initPopupWindow();
    void removePromptView();
    void completeDismiss();
    int  buildDropDown();
public:
    ListPopupWindow(Context*ctx);   // AOSP ListPopupWindow(Context)
    ListPopupWindow(Context*context,const AttributeSet*atts);
    ListPopupWindow(Context* context,const AttributeSet* attrs, int defStyleAttr);
    ListPopupWindow(Context* context,const AttributeSet* attrs, int defStyleAttr, int defStyleRes);
    virtual ~ListPopupWindow();
    void setAdapter(Adapter*adapter);
    Adapter* getAdapter() const { return mAdapter; }   // stored (possibly wrapper) adapter
    void setPromptPosition(int position);
    int getPromptPosition()const;
    void setModal(bool modal);
    bool isModal()const;
    void setForceIgnoreOutsideTouch(bool forceIgnoreOutsideTouch);
    void setDropDownAlwaysVisible(bool dropDownAlwaysVisible);
    bool isDropDownAlwaysVisible()const;
    void setSoftInputMode(int mode);
    int  getSoftInputMode()const;
    void setListSelector(Drawable* selector);
    Drawable* getBackground();
    void setBackgroundDrawable(Drawable* d);
    void setAnimationStyle(int animationStyle);
    int getAnimationStyle() const;
    View* getAnchorView();
    void setAnchorView(View* anchor);
    int getHorizontalOffset()const;
    void setHorizontalOffset(int offset);
    int getVerticalOffset()const;
    void setVerticalOffset(int offset);

    void setEpicenterBounds(Rect bounds);
    void setDropDownGravity(int gravity);
    int getWidth()const;
    void setWidth(int width);
    void setContentWidth(int width);
    int getHeight()const;
    void setHeight(int height);
    void setWindowLayoutType(int layoutType);
    void setOnItemClickListener(const AdapterView::OnItemClickListener& clickListener);
    void setOnItemSelectedListener(const AdapterView::OnItemSelectedListener& selectedListener);
    void setPromptView( View* prompt);
    void postShow();
    void show();
    void dismiss();
    void releaseDropDownList();
    void setOnDismissListener(const PopupWindow::OnDismissListener& listener);
    void setInputMethodMode(int mode);
    int getInputMethodMode()const;
    void setSelection(int position);
    void clearListSelection();
    bool isShowing()const;
    bool isInputMethodNotNeeded()const;
    bool performItemClick(int position);
    void* getSelectedItem();
    int getSelectedItemPosition();
    long getSelectedItemId();
    View* getSelectedView();
    ListView* getListView()const;
    DropDownListView* createDropDownListView(Context* context, bool hijackFocus);
    void setListItemExpandMax(int max);
    bool onKeyDown(int keyCode,KeyEvent& event);
    bool onKeyUp(int keyCode,KeyEvent& event);
    void setOverlapAnchor(bool overlap);
};

}
#endif
