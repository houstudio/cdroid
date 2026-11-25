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
#ifndef __POPUP_WINDOW_H__
#define __POPUP_WINDOW_H__
#include <core/cdroidefs.h>
#include <widget/framelayout.h>
#include <widget/cdwindow.h>
#include <core/windowmanager.h>
#include <transition/transition.h>
namespace cdroid{
class CDROID_PUBLIC_API PopupWindow{
public:
    static constexpr int INPUT_METHOD_FROM_FOCUSABLE = 0;
    static constexpr int INPUT_METHOD_NEEDED = 1;
    static constexpr int INPUT_METHOD_NOT_NEEDED = 2;
    DECLARE_UIEVENT(void,OnDismissListener);
private:
    class CDROID_PUBLIC_API PopupDecorView:public Window{
    public:
        PopupDecorView(Context*ctx,int w,int h,int type);
    private:
        PopupWindow*mPop;
        /* AOSP requestEnterTransition's postponed transition + its one-shot
         * OnGlobalLayoutListener (armed by requestEnterTransition, consumed by
         * startEnterTransition at the decor's first layout pass). */
        Transition* mPendingEnterTransition = nullptr;
        ViewTreeObserver::OnGlobalLayoutListener mEnterTransitionLayout;
    public:
        // Wire the owner at decor creation (AOSP's PopupDecorView is an inner
        // class calling the outer PopupWindow's dismiss() directly; the port's
        // back-pointer equivalent). Without this every dispatch handler below
        // sees mPop == null and outside-touch/BACK dismissal is dead code.
        void attachOwner(PopupWindow* pop){ mPop = pop; }
        // Neutralize the back-pointer once the owner PopupWindow is gone: the
        // decor's own delete is posted (Window::close) and may run later than
        // the owner's destruction, so its dispatch handlers must not touch mPop.
        // (The pending teardown callback is NOT cancelled here: the decor may
        // already be freed when the owner dies - the callback self-guards on
        // the owner's alive-flag instead. Only call this on a live decor.)
        void detachOwner(){ mPop = nullptr; }
        /* AOSP: back on a popup dismisses THE POPUP (OnBackInvokedDispatcher
         * callback -> PopupWindow.dismiss). Window::onBackPressed would close
         * the decor window directly - bypassing PopupWindow::dismiss entirely
         * (no detachFromAnchor, mDecorView left dangling at the freed decor,
         * no onDismiss into the menu chain); the next anchor-root layout then
         * walks the stale decor from alignToAnchor and segfaults. CDROID maps
         * ESC to this path too (Window::onKeyDown's ESC case calls
         * onBackPressed directly), so the override is load-bearing for both
         * keys. */
        void onBackPressed()override;
        ~PopupDecorView() override;
        bool dispatchKeyEvent(KeyEvent& event)override;
        bool dispatchTouchEvent(MotionEvent& ev)override;
        bool onTouchEvent(MotionEvent& event)override;
        // AOSP PopupDecorView: TransitionManager.endTransitions(this).
        void cancelTransitions();
        // AOSP requestEnterTransition/startEnterTransition/startExitTransition:
        // run the popup's android.transition enter/exit transitions on the
        // decor (enter after the first layout pass; exit as a delayed
        // transition whose scene change is the children going INVISIBLE).
        void requestEnterTransition(Transition* transition);
        void startEnterTransition();
        void startExitTransition(Transition* transition, View* anchorRoot,
                const Rect& epicenter, Transition::TransitionListener endListener);
    };
    class CDROID_PUBLIC_API PopupBackgroundView:public FrameLayout{
    public:
        PopupBackgroundView(Context* context);
    };
private:
    static constexpr int DEFAULT_ANCHORED_GRAVITY = Gravity::TOP | Gravity::START;
    static constexpr int ANIMATION_STYLE_DEFAULT = -1;
    // Java field default (null). The (int,int) -> (nullptr,...) ctor chain
    // reaches setContentView without ever assigning mContext, and its
    // null-check there read an indeterminate value (valgrind: KeyboardView's
    // popup, 155 conditional-jump errors on the pref sweep).
    Context* mContext = nullptr;
    View* mParentRootView;
    bool mIsShowing;
    bool mIsDropdown;
    /* Show-time stamp (uptimeMillis) for the echo grace in PopupDecorView::
     * onTouchEvent — see POPUP_SHOW_ECHO_GRACE_MS there. */
    uint64_t mShownUptimeMs = 0;
    /* The decor died out-of-band (closed directly, not via dismiss()): drop
     * the stale pointer and the anchor listeners so alignToAnchor stops
     * passing its guards on freed memory. Idempotent after a normal
     * dismissImmediate (mDecorView already null). */
    void onDecorDestroyed(PopupDecorView* decor) {
        if (mDecorView == decor) {
            mDecorView = nullptr;
            mBackgroundView = nullptr;
            mIsShowing = false;
            mIsTransitioningToDismiss = false;
            detachFromAnchor();
        }
    }

    /** View that handles event dispatch and content transitions. maby we can use it as Window??*/
    PopupDecorView* mDecorView;

    /** View that holds the background and may animate during a transition. */
    View* mBackgroundView;

    /** The contents of the popup. May be identical to the background view. */
    View* mContentView;

    /** When true, this PopupWindow owns its content view: on dismiss the content
     *  view is left in the decor tree and freed by the window teardown cascade
     *  (~ViewGroup) instead of being detached for caller reuse. */
    bool mOwnsContentView = false;

    int mInputMethodMode = INPUT_METHOD_FROM_FOCUSABLE;
    int mSoftInputMode;//= WindowManager.LayoutParams.SOFT_INPUT_STATE_UNCHANGED;
    int mSplitTouchEnabled = -1;   // -1 = unset sentinel (computeFlags: only explicit true counts)
    bool mFocusable;
    bool mTouchable;
    bool mOutsideTouchable;
    bool mClippingEnabled;
    bool mLayoutInScreen;
    bool mClipToScreen;
    bool mAllowScrollingAnchorParent;
    bool mLayoutInsetDecor;
    bool mNotTouchModal = false;   // AOSP default; also fixes an uninitialized read in computeFlags
    bool mAttachedInDecor;
    bool mAttachedInDecorSet;

    View::OnTouchListener mTouchInterceptor;

    int mWidthMode;
    int mWidth;
    int mLastWidth;
    int mHeightMode;
    int mHeight;
    int mLastHeight;

    float mElevation;

    Drawable* mBackground;
    Drawable* mAboveAnchorBackgroundDrawable;
    Drawable* mBelowAnchorBackgroundDrawable;

    Transition* mEnterTransition = nullptr;   // AOSP null default (CTS AccessEnterExitTransitions)
    Transition* mExitTransition = nullptr;
    Rect mEpicenterBounds;

    int mWindowLayoutType = 0;   // 0 => createDecorView uses TYPE_APPLICATION (matches normal windows)
    /* Window type of the host this popup was last shown from (the window the
     * showAtLocation parent / showAsDropDown anchor lives in); 0 = unknown.
     * AOSP attaches a popup (TYPE_APPLICATION_PANEL, a sub-window) to the
     * anchor's WINDOW TOKEN so it layers inside its host; CDROID's
     * type-sorted compositor has no token attach, so createDecorView
     * reproduces the observable half: never sort the popup BELOW its host. */
    int mHostWindowType = 0;

    OnDismissListener mOnDismissListener;

    int mAnimationStyle = ANIMATION_STYLE_DEFAULT;
    int mGravity;
    View* mAnchor;
    // AOSP mAnchor is a WeakReference (PopupWindow.java:1525) — the port's
    // raw pointer dangles when the anchor view dies first (R4: decor dtor
    // -> detachFromAnchor -> remove*Listener on a freed view). The View's
    // liveness flag is the no-GC WeakReference equivalent. mAnchorRoot gets
    // the same treatment: it is a DIFFERENT view (getRootView) with its own
    // lifetime.
    std::weak_ptr<bool> mAnchorAlive;
    std::weak_ptr<bool> mAnchorRootAlive;
    View* mAnchorRoot;
    View::OnAttachStateChangeListener mOnAnchorDetachedListener;
    View::OnAttachStateChangeListener mOnAnchorRootDetachedListener;
    ViewTreeObserver::OnScrollChangedListener mOnScrollChangedListener;
    View::OnLayoutChangeListener mOnLayoutChangeListener;
    int mAnchorXoff;
    int mAnchorYoff;
    int mAnchoredGravity;

    bool mAboveAnchor;
    bool mIgnoreCheekPress = false;
    bool mOverlapAnchor;
    bool mIsAnchorRootAttached;
    bool mPopupViewInitialLayoutDirectionInherited;
    /* AOSP mIsTransitioningToDismiss: a deferred exit-dismiss is in flight
     * (the decor removal waits for the exit transition's end); guards a
     * second dismiss() and flags ~PopupWindow's early-exit sweep. */
    bool mIsTransitioningToDismiss = false;
private:
    void init();
    int computeGravity();
    int computeFlags(int curFlags);
    PopupDecorView* createDecorView(View* contentView);
    void invokePopup(WindowManager::LayoutParams* p);
    void setLayoutDirectionFromAnchor();
    int computeAnimationResource();
    void update(View* anchor, bool updateLocation, int xoff, int yoff, int width, int height);
    bool tryFitVertical(WindowManager::LayoutParams* outParams, int yOffset, int height, int anchorHeight,
           int drawingLocationY, int screenLocationY, int displayFrameTop,int displayFrameBottom, bool allowResize);
    bool positionInDisplayVertical(WindowManager::LayoutParams* outParams, int height, int drawingLocationY,
           int screenLocationY, int displayFrameTop, int displayFrameBottom,  bool canResize);
    bool tryFitHorizontal(WindowManager::LayoutParams* outParams, int xOffset, int width,int anchorWidth,
           int drawingLocationX, int screenLocationX, int displayFrameLeft,int displayFrameRight, bool allowResize);
    bool positionInDisplayHorizontal(WindowManager::LayoutParams* outParams, int width,int drawingLocationX,
           int screenLocationX, int displayFrameLeft, int displayFrameRight, bool canResize);
    void dismissImmediate(View* decorView, ViewGroup* contentHolder, View* contentView);
    void alignToAnchor();
protected:
    void setShowing(bool);
    void setDropDown(bool isDropDown);
    void updateAboveAnchor(bool aboveAnchor);
    OnDismissListener getOnDismissListener();
    bool hasContentView()const;
    bool hasDecorView()const;
    void detachFromAnchor();
    WindowManager::LayoutParams* getDecorViewLayoutParams();
    WindowManager::LayoutParams* createPopupLayoutParams(long token);
    void attachToAnchor(View* anchor, int xoff, int yoff, int gravity);
    
    bool isLayoutInScreenEnabled()const;
    void preparePopup(WindowManager::LayoutParams*p);
    PopupBackgroundView*createBackgroundView(View* contentView);
    void update(View* anchor,WindowManager::LayoutParams* params);
    bool findDropDownPosition(View* anchor,WindowManager::LayoutParams* outParams,
            int xOffset, int yOffset, int width, int height, int gravity, bool allowScroll);
     Rect getTransitionEpicenter();
public:
    PopupWindow(Context* context);   // AOSP PopupWindow(Context)
    PopupWindow(Context* context,const AttributeSet* attrs);
    PopupWindow(Context* context,const AttributeSet* attrs, int defStyleAttr);
    PopupWindow(Context* context,const AttributeSet* attrs, int defStyleAttr, int defStyleRes);
    PopupWindow(View* contentView, int width, int height,bool focusable=false);
    PopupWindow(int width, int height);
    virtual ~PopupWindow();
    void setEnterTransition(Transition*enterTransition);
    Transition* getEnterTransition()const;
    void setExitTransition(Transition* exitTransition);
    Transition* getExitTransition()const;
    // AOSP setAnimationStyle/getAnimationStyle (public API): an explicit
    // animation STYLE res id (0 = explicitly none) overriding the dropdown
    // default; resolved onto the decor window at invokePopup time
    // (computeAnimationResource).
    void setAnimationStyle(int animationStyle);
    int getAnimationStyle() const;
    void setEpicenterBounds(const Rect& bounds);
    // android-36 PopupWindow.getEpicenterBounds: a COPY, or null when unset
    // — the port's null analog is the default-empty Rect (setEpicenterBounds
    // clears to empty).
    Rect getEpicenterBounds() const { return mEpicenterBounds; }
    Drawable* getBackground();
    void  setBackgroundDrawable(Drawable* background);
    float getElevation()const;
    void setElevation(float elevation);
    View*getContentView();
    void setContentView(View* contentView);
    /** Claim ownership of the content view so it is freed when the popup is torn down. */
    void setOwnsContentView(bool owns) { mOwnsContentView = owns; }
    void setTouchInterceptor(const View::OnTouchListener& l);
    bool isFocusable()const;
    void setFocusable(bool focusable);
    int  getInputMethodMode()const;
    void setInputMethodMode(int mode);
    void setSoftInputMode(int mode);
    int getSoftInputMode()const;
    bool isTouchable()const;
    void setTouchable(bool);
    bool isOutsideTouchable()const;
    void setOutsideTouchable(bool);
    bool isClippingEnabled()const;
    void setClippingEnabled(bool enabled);
    bool isClippedToScreen()const;
    void setIsClippedToScreen(bool enabled);
    bool isSplitTouchEnabled()const;
    void setSplitTouchEnabled(bool enabled);
    bool isLaidOutInScreen()const;
    void setIsLaidOutInScreen(bool enabled);
    void setLayoutInScreenEnabled(bool);
    bool isAttachedInDecor()const;
    void setAttachedInDecor(bool);
    void setLayoutInsetDecor(bool enabled);
    bool isLayoutInsetDecor()const;
    void setWindowLayoutType(int layoutType);
    int  getWindowLayoutType()const;
    // android-36 setWindowLayoutMode(widthSpec, heightSpec) :1170 — the
    // measure modes override for the popup's own measure pass (AOSP parity
    // accessor; the modes feed mWidthMode/mHeightMode).
    void setWindowLayoutMode(int widthSpec, int heightSpec) {
        mWidthMode = widthSpec;
        mHeightMode = heightSpec;
    }
    bool isTouchModal()const;
    void setTouchModal(bool touchModal);
    bool getOverlapAnchor()const;
    void setOverlapAnchor(bool overlapAnchor);
    int  getWidth()const;
    void setWidth(int );
    int  getHeight()const;
    void setHeight(int);
    bool isShowing()const;

    void showAtLocation(View* parent, int gravity, int x, int y);
    void showAsDropDown(View* anchor);
    void showAsDropDown(View* anchor, int xoff, int yoff);
    void showAsDropDown(View* anchor, int xoff, int yoff,int gravity);
    bool isAboveAnchor()const;

    int getMaxAvailableHeight(View* anchor);
    // android-36 PopupWindow.getMaxAvailableHeight(View, int) — the two-arg
    // convenience over the three-arg form (CTS uses it directly).
    int getMaxAvailableHeight(View* anchor, int yOffset) {
        return getMaxAvailableHeight(anchor, yOffset, false);
    }
    int getMaxAvailableHeight(View* anchor, int yOffset,bool ignoreBottomDecorations);
    void dismiss();
    void setOnDismissListener(const OnDismissListener& onDismissListener);
    void update();
    void update(int width, int height);
    void update(int x, int y, int width, int height,bool force=false);
    void update(View* anchor, int xoff, int yoff, int width, int height);
    // android-36 update(View, int, int) — the (anchor, w, h) convenience
    // (zero offsets); CTS UpdateDimensionAndAlign uses it.
    void update(View* anchor, int width, int height) {
        update(anchor, 0, 0, width, height);
    }
};
}
#endif//__POPUP_WINDOW_H__
