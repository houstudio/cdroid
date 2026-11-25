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
#ifndef __SPINNER_H__
#define __SPINNER_H__
#include <core/cdroidefs.h>
#include <widget/absspinner.h>
#include <widget/listview.h>
#include <widget/listpopupwindow.h>
#include <widget/forwardinglistener.h>
namespace cdroid{
class Dialog;
class DialogInterface;
class CDROID_PUBLIC_API Spinner:public AbsSpinner{
public:
    /* AOSP Spinner.SavedState (36:954): AbsSpinner.SavedState + showDropdown. */
    class CDROID_PUBLIC_API SavedState:public AbsSpinner::SavedState {
    public:
        bool showDropdown;
        SavedState(Parcelable* superState):AbsSpinner::SavedState(superState), showDropdown(false) {}
        SavedState(Parcel& source);
        void writeToParcel(Parcel& out,int flags)override;
    };
private:
    class CDROID_PUBLIC_API SpinnerPopup {
    public:
        virtual ~SpinnerPopup()=default;
        virtual void setAdapter(Adapter* adapter)=0;
        virtual Adapter* getAdapter() const = 0;   // the stored (wrapper) adapter
        // Derived popups that DELETE their wrapper on teardown/re-set retire
        // the stored reference first (ListPopupWindow::retireAdapterReference
        // contract) so unregister hygiene never forwards through freed memory.
        virtual void retireAdapterReference() = 0;
        /**Show the popup */
        virtual void show(int textDirection, int textAlignment)=0;
        /* Dismiss the popup */
        virtual void dismiss()=0;
        /* @return true if the popup is showing, false otherwise. */
        virtual bool isShowing()=0;
        /**Set hint text to be displayed to the user. This should providea description
         * of the choice being made. @param hintText Hint text to set.*/
        virtual void setPromptText(const std::u16string& hintText)=0;
        virtual void setPromptText(const std::string& hintText)=0;   // boundary conversion
        // Internal abstraction, u16-only (no in-tree utf8 consumer): the
        // U16 suffix follows the accessor convention.
        virtual const std::u16string getHintTextU16()=0;
        virtual int getVerticalOffset()const=0;
        virtual void setVerticalOffset(int px)=0;
        virtual int getHorizontalOffset()const=0;
        virtual void setHorizontalOffset(int px)=0;
        virtual void setBackgroundDrawable(Drawable* bg)=0;
        virtual Drawable* getBackground()=0;

        virtual void computeContentWidth()=0;
        virtual void setContentWidth(int width)=0;
        //virtual int measureContentWidth(Adapter*,Drawable*);
    };

    class CDROID_PUBLIC_API DialogPopup:public SpinnerPopup{
    private:
        Spinner *mSpinner;
        Adapter *mListAdapter = nullptr;
        class AlertDialog*mPopup = nullptr;
        // Wrap replaced while a popup was up: freed AFTER the dialog's tree
        // dies (the popup ListView keeps dereferencing mAdapter until then).
        Adapter* mPendingAdapterDelete = nullptr;
        // true once dismiss() POSTED this dialog's deletion and it may not
        // have run yet (mPopup is already null then, so the dtor cannot tell
        // "dying dialog tree still out there" from "never shown" by pointer).
        bool mDialogTeardownPosted = false;
        std::u16string mPrompt;   // u16: pool-native (dialog title renders via utf8 face)
        void onClick(DialogInterface& dialog, int which);
    public:
        DialogPopup(Spinner*spinner);
        ~DialogPopup()override;
        void setAdapter(Adapter* adapter)override;
        // Dialog variant: no wrapper of its own; the pending-wrap delete is
        // handled inside setAdapter/~DialogPopup (mPendingAdapterDelete).
        Adapter* getAdapter() const override { return mListAdapter; }
        void retireAdapterReference() override { mListAdapter = nullptr; }
        void show(int textDirection, int textAlignment)override;
        void dismiss()override;
        bool isShowing()override;
        void setPromptText(const std::u16string& hintText)override;
        void setPromptText(const std::string& hintText)override;   // boundary conversion
        const std::u16string getHintTextU16()override;
        int getVerticalOffset()const override;
        void setVerticalOffset(int px)override;
        int getHorizontalOffset()const override;
        void setHorizontalOffset(int px)override;
        void setBackgroundDrawable(Drawable* bg)override;
        Drawable* getBackground()override;
        void computeContentWidth()override;
        void setContentWidth(int width)override;
    };

    class CDROID_PUBLIC_API DropdownPopup:public ListPopupWindow,public SpinnerPopup{
        // LPW's retire hook is protected; pull it in for the SpinnerPopup face.
        using ListPopupWindow::retireAdapterReference;
    private:
        std::u16string mHintText;
        Spinner *mSpinner;
        // NO shadow mAdapter: a shadow of ListPopupWindow::mAdapter split the
        // protocols — Spinner::~Spinner read the wrap through the
        // SpinnerPopup face while clears hit one member or the other, and
        // the DropdownPopup dtor double-freed the wrap (review d5 W3-1; an
        // interim dual-clear bandaid existed here). The BASE member is the
        // single source of truth now.
        // Wrap replaced while the dropdown tree was up: freed after the tree
        // dies (the popup ListView dereferences the adapter until then) — the
        // same contract DialogPopup::mPendingAdapterDelete implements.
        Adapter* mPendingAdapterDelete = nullptr;
        ViewTreeObserver::OnGlobalLayoutListener mLayoutListener;
    public:
        DropdownPopup(Context*context,Spinner*spinner,int defStyleAttr);
        ~DropdownPopup()override;
        void setAdapter(Adapter* adapter)override;
        // The SpinnerPopup face reads the BASE member; retire delegates to
        // the base hook (a using-decl alone cannot override the pure
        // virtual — the two hierarchies are unrelated).
        Adapter* getAdapter() const override { return ListPopupWindow::getAdapter(); }
        void retireAdapterReference() override { ListPopupWindow::retireAdapterReference(); }
        void show(int textDirection, int textAlignment)override; 
        void dismiss()override;
        bool isShowing()override;
        void setPromptText(const std::u16string& hintText)override;
        void setPromptText(const std::string& hintText)override;   // boundary conversion
        const std::u16string getHintTextU16()override;
        int getVerticalOffset()const override;
        void setVerticalOffset(int px)override;
        int getHorizontalOffset()const override;
        void setHorizontalOffset(int px)override;
        void setBackgroundDrawable(Drawable* bg)override;
        Drawable* getBackground()override;
        void computeContentWidth()override;
        void setContentWidth(int width)override;
        ListView*getListView();
    };
    class CDROID_PUBLIC_API SpinnerForwardingListener:public ForwardingListener{
    private:
        DropdownPopup*mDropDown;
    public:
        SpinnerForwardingListener(View*view,DropdownPopup*d);
        ShowableListMenu getPopup()override;
        bool onForwardingStarted()override;
    };
public:
    static constexpr int  MODE_THEME    = -1;   // AOSP Spinner.MODE_THEME: resolve spinnerMode from the style
    static constexpr int  MODE_DIALOG   = 0;
    static constexpr int  MODE_DROPDOWN = 1;
private:
    void onInitializeAccessibilityNodeInfoInternal(AccessibilityNodeInfo& info)override;
    int  mGravity;
    std::u16string mPrompt;   // AOSP mPrompt: the setPrompt/getPrompt field (u16: pool-native)
    Context*mPopupContext;
    // true when mPopupContext is a ContextThemeWrapper we new'd (popupTheme);
    // AOSP relies on GC, CDROID tracks the ownership explicitly.
    bool mOwnsPopupContext = false;
    ForwardingListener* mForwardingListener;
    SpinnerAdapter* mTempAdapter;
    bool mDisableChildrenWhenDisabled;
    /* DropDownAdapter is Spinner's nested class exactly as in Spinner.java
     * (:988, private static inner class); defined in the .cc. */
    class DropDownAdapter;
    void setUpChild(View* child, bool addChild);
    View* makeView(int position, bool addChild);
protected:
    friend class DropdownPopup;
    int mDropDownWidth;
    SpinnerPopup *mPopup;
    void onMeasure(int widthMeasureSpec, int heightMeasureSpec)override;
    void onLayout(bool changed, int l, int t, int w, int h)override;
    void onDetachedFromWindow()override;   // AOSP Spinner.java:575-581
    using AbsSpinner::layout;
    void layout(int delta, bool animate)override;
    void computeContentWidth();
public:
    Spinner(Context*ctx);   // AOSP Spinner(Context)
    Spinner(Context*ctx,int mode);   // AOSP Spinner(Context, int mode)
    Spinner(Context*ctx,const AttributeSet*atts);
    Spinner(Context*ctx,const AttributeSet* attrs,int defStyleAttr);
    Spinner(Context*ctx,const AttributeSet* attrs,int defStyleAttr,int mode);
    /* AOSP master Spinner(Context, AttributeSet, int, int, int, Theme):
       defStyleRes + explicit mode (MODE_THEME resolves from the style) +
       popupTheme (a themed Context standing in for the Theme object). */
    Spinner(Context*ctx,const AttributeSet* attrs,int defStyleAttr,int defStyleRes,
            int mode,Context* popupTheme);
    ~Spinner()override;
    /* AOSP Spinner.setOnItemClickListener throws ("cannot be used with a
       spinner"); the hidden setOnItemClickListenerInt is the internal path
       (Spinner.java:596-606) — Spinner-only, no base virtual, hence no
       override. */
    void setOnItemClickListener(const OnItemClickListener& listener) override;
    void setOnItemClickListenerInt(const OnItemClickListener& listener);
    Context* getPopupContext()const;
    int measureContentWidth(Adapter* adapter, Drawable* background);
    void setPopupBackgroundDrawable(Drawable* background);
    void setPopupBackgroundResource(int resId);
    Drawable* getPopupBackground();
    void setDropDownVerticalOffset(int pixels);
    int getDropDownVerticalOffset();
    void setDropDownHorizontalOffset(int pixels);
    int getDropDownHorizontalOffset();
    void setDropDownWidth(int pixels);
    int getDropDownWidth()const;
    void setEnabled(bool enabled)override;
    void setGravity(int gravity);
    int getGravity()const;
    /* AOSP Spinner.setPrompt/getPrompt/setPromptId: the hint shown in the
     * dropdown header / dialog title. */
    void setPrompt(const std::u16string& prompt);
    void setPrompt(const std::string& prompt);   // boundary conversion
    std::u16string getPromptU16() const;
    std::string getPrompt() const;   // boundary conversion
    void setPromptId(int promptId);
    Parcelable* onSaveInstanceState()override;
    void onRestoreInstanceState(Parcelable& state)override;
    void setAdapter(Adapter*adapter)override;
    int getBaseline()override;
    void show(int textDirection, int textAlignment);
    bool onTouchEvent(MotionEvent& event)override;
    bool performClick()override;
    void onClick(DialogInterface& dialog, int which);
    void onClick(int which);
    PointerIcon* onResolvePointerIcon(MotionEvent& event, int pointerIndex)override;
};

}//namespace
#endif
