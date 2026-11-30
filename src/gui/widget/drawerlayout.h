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
#ifndef __DRAWER_LAYOUT_H__
#define __DRAWER_LAYOUT_H__
#include <core/cdroidefs.h>
#include <view/viewgroup.h>
#include <view/accessibility/accessibilityviewcommand.h>
#include <widget/viewdraghelper.h>
#include <widget/openable.h>
namespace cdroid{

class CDROID_PUBLIC_API DrawerLayout:public ViewGroup, public Openable{
public:
    static constexpr int STATE_IDLE = ViewDragHelper::STATE_IDLE;
    static constexpr int STATE_DRAGGING = ViewDragHelper::STATE_DRAGGING;
    static constexpr int STATE_SETTLING = ViewDragHelper::STATE_SETTLING;
    static constexpr int LOCK_MODE_UNLOCKED = 0;

    /**The drawer is locked closed. The user may not open it, though
     * the app may open it programmatically. */
    static constexpr int LOCK_MODE_LOCKED_CLOSED = 1;

    /**The drawer is locked open. The user may not close it, though the app
     * may close it programmatically.*/
    static constexpr int LOCK_MODE_LOCKED_OPEN = 2;

    /**The drawer's lock state is reset to default.*/
    static constexpr int LOCK_MODE_UNDEFINED = 3;

    class DrawerListener:public EventSet{
    public:
        std::function<void(View&/*drawerView*/, float/*offset(0.0f->1.0f*/)>onDrawerSlide;

        /* Called when a drawer has settled in a completely open state.
         * The drawer is interactive at this point.
         * @param drawerView Drawer view that is now open */
        std::function<void(View&)>onDrawerOpened;

        /* Called when a drawer has settled in a completely closed state.
         * @param drawerView Drawer view that is now closed */
        std::function<void(View&/*drawerView*/)> onDrawerClosed;

        /* Called when the drawer motion state changes. The new state will
         * be one of {@link #STATE_IDLE}, {@link #STATE_DRAGGING} or {@link #STATE_SETTLING}.
         * @param newState The new drawer motion state */
        std::function<void(int/*state*/)> onDrawerStateChanged;
    };
    class LayoutParams:public ViewGroup::MarginLayoutParams{
    public:
        static constexpr int FLAG_IS_OPENED = 0x1;
        static constexpr int FLAG_IS_OPENING = 0x2;
        static constexpr int FLAG_IS_CLOSING = 0x4;

        int gravity = Gravity::NO_GRAVITY;
        float onScreen = 0.0f;
        bool isPeeking = false;
        int openState  = 0;
        LayoutParams(Context* c,const AttributeSet& attrs);
        LayoutParams(int width, int height);
        LayoutParams(int width, int height, int gravity);
        LayoutParams(const LayoutParams& source);
        LayoutParams(const ViewGroup::LayoutParams& source);
        LayoutParams(const ViewGroup::MarginLayoutParams& source);
    };
private:
    static constexpr int MIN_DRAWER_MARGIN = 64; // dp
    static constexpr int DRAWER_ELEVATION = 10; //dp

    static constexpr int DEFAULT_SCRIM_COLOR = 0x99000000;

    /**Length of time to delay before peeking the drawer. */
    static constexpr int PEEK_DELAY = 160; // ms

    /**Minimum velocity that will be detected as a fling */
    static constexpr int MIN_FLING_VELOCITY = 400; // dips per second

    /* Experimental feature.*/
    static constexpr bool ALLOW_EDGE_LOCK = false;
    static constexpr bool CHILDREN_DISALLOW_INTERCEPT = true;
    static constexpr float TOUCH_SLOP_SENSITIVITY = 1.f;
    static constexpr bool CAN_HIDE_DESCENDANTS=true;
    static constexpr bool SET_DRAWER_SHADOW_FROM_ELEVATION=false;

    static constexpr const char* ACCESSIBILITY_CLASS_NAME = "androidx.drawerlayout.widget.DrawerLayout";

    /*androidx DrawerLayout.AccessibilityDelegate: this view reports itself
      focusable-in-touch-mode only to intercept the back button — hide that
      from accessibility services.*/
    class AccessibilityDelegate:public View::AccessibilityDelegate {
    public:
        void onInitializeAccessibilityNodeInfo(View& host, AccessibilityNodeInfo& info)override;
        void onInitializeAccessibilityEvent(View& host, AccessibilityEvent& event)override;
    };

    /*androidx mActionDismiss lambda: closes an open, unlocked drawer child.
      Bound to this layout at initView (the lambda captures the outer this).*/
    class DismissDrawerCommand:public AccessibilityViewCommand {
    public:
        DismissDrawerCommand():mLayout(nullptr){}
        void init(DrawerLayout* layout){ mLayout = layout; }
        bool perform(View& view, CommandArguments* arguments)override;
    private:
        DrawerLayout* mLayout;
    };
    DismissDrawerCommand mActionDismiss;

    class ViewDragCallback:public ViewDragHelper::Callback{
    private:
        int mAbsGravity;
        DrawerLayout*mDL;
        ViewDragHelper*mDragger;
        Runnable mPeekRunnable;
        void closeOtherDrawer();
    public:
        ViewDragCallback(DrawerLayout*dl,int gravity);
        void setDragger(ViewDragHelper* dragger);
        void removeCallbacks();
        bool tryCaptureView(View& child, int pointerId)override;
        void onViewDragStateChanged(int state)override;
        void onViewPositionChanged(View& changedView, int left, int top, int dx, int dy)override;
        void onViewCaptured(View& capturedChild, int activePointerId)override;
        void onViewReleased(View& releasedChild, float xvel, float yvel)override;
        void onEdgeTouched(int edgeFlags, int pointerId)override;
        void peekDrawer();
        bool onEdgeLock(int edgeFlags)override;
        void onEdgeDragStarted(int edgeFlags, int pointerId)override;
        int getViewHorizontalDragRange(View& child)override;
        int getViewVerticalDragRange(View& child)override;
        int clampViewPositionHorizontal(View& child, int left, int dx)override;
        int clampViewPositionVertical(View& child, int top, int dy)override;
    };
private:
    float mDrawerElevation;
    float mScrimOpacity;
    float mInitialMotionX;
    float mInitialMotionY;

    int mDrawerState;
    int mMinDrawerMargin;
    int mScrimColor = DEFAULT_SCRIM_COLOR;

    ViewDragHelper*   mLeftDragger;
    ViewDragHelper*   mRightDragger;
    ViewDragHelper*   mTopDragger;
    ViewDragHelper*   mBottomDragger;
    ViewDragCallback* mLeftCallback;
    ViewDragCallback* mRightCallback;
    ViewDragCallback* mTopCallback;
    ViewDragCallback* mBottomCallback;
    bool mInLayout;
    bool mFirstLayout = true;
    bool mChildrenCanceledTouch;
    bool mDrawStatusBarBackground;

    int mLockModeLeft  = LOCK_MODE_UNDEFINED;
    int mLockModeRight = LOCK_MODE_UNDEFINED;
    int mLockModeStart = LOCK_MODE_UNDEFINED;
    int mLockModeEnd   = LOCK_MODE_UNDEFINED;
    int mLockModeTop   = LOCK_MODE_UNDEFINED;
    int mLockModeBottom= LOCK_MODE_UNDEFINED;

    DrawerListener mListener; // deprecated single listener (setDrawerListener); default-constructed = empty
    std::vector<DrawerListener> mListeners;

    Drawable* mStatusBarBackground;
    Drawable* mShadowLeftResolved;
    Drawable* mShadowRightResolved;

    std::string mTitleLeft;
    std::string mTitleRight;
    std::string mTitleTop;
    std::string mTitleBottom;

    WindowInsets* mLastInsets;
    /** Shadow drawables for different gravity */
    Drawable* mShadowStart = nullptr;
    Drawable* mShadowEnd = nullptr;
    Drawable* mShadowLeft = nullptr;
    Drawable* mShadowRight = nullptr;
    Drawable* mShadowTop = nullptr;
    Drawable* mShadowBottom= nullptr;

    std::vector<View*> mNonDrawerViews;
    Matrix mChildInvertedMatrix;
private:
    void initView();
    static const std::string gravityToString(int gravity);
    bool isInBoundsOfChild(float x, float y, View* child)const;
    bool dispatchTransformedGenericPointerEvent(MotionEvent& event, View* child);
    MotionEvent* getTransformedMotionEvent(MotionEvent& event, View* child);
    void updateChildrenImportantForAccessibility(View* drawerView, bool isDrawerOpen);
    void updateChildAccessibilityAction(View* child);
    void resolveShadowDrawables();
    Drawable* resolveLeftShadow();
    Drawable* resolveRightShadow();
    bool mirror(Drawable* drawable, int layoutDirection);
    static bool hasOpaqueBackground(View* v);
    bool hasPeekingDrawer()const;
    bool hasVisibleDrawer()const;
protected:
    void updateDrawerState(int activeState, View* activeDrawer);
    void dispatchOnDrawerClosed(View* drawerView);
    void dispatchOnDrawerOpened(View* drawerView);
    void dispatchOnDrawerSlide(View* drawerView, float slideOffset);
    void setDrawerViewOffset(View* drawerView, float slideOffset);
    float getDrawerViewOffset(View* drawerView)const;
    int getDrawerViewAbsoluteGravity(View* drawerView)const;
    bool checkDrawerViewAbsoluteGravity(View* drawerView, int checkFor)const;
    View* findOpenDrawer()const;
    void moveDrawerToOffset(View* drawerView, float slideOffset);
    View* findDrawerWithGravity(int gravity)const;
    bool isContentView(View* child)const;
    bool isDrawerView (View* child)const;
    View* findVisibleDrawer()const;
    void cancelChildViewTouch();

    void onDetachedFromWindow()override;
    void onAttachedToWindow()override;
    void onMeasure(int widthMeasureSpec, int heightMeasureSpec)override;
    void onLayout(bool changed, int l, int t, int r, int b)override;
    bool drawChild(Canvas& canvas, View* child, int64_t drawingTime)override;
    LayoutParams* generateDefaultLayoutParams()const override;
    LayoutParams* generateLayoutParams(const ViewGroup::LayoutParams* p)const override;
    bool checkLayoutParams(const ViewGroup::LayoutParams* p)const override;
    LayoutParams* generateLayoutParams(const AttributeSet& attrs)const override;
public:
    DrawerLayout(Context*ctx);   // AOSP DrawerLayout(Context)
    DrawerLayout(Context*ctx,const AttributeSet*atts);
    DrawerLayout(Context*ctx,const AttributeSet* attrs,int defStyleAttr); 
    ~DrawerLayout()override;
    void setDrawerElevation(float elevation);
    float getDrawerElevation()const;
    void setChildInsets(const WindowInsets& insets, bool draw);
    void setDrawerShadow(Drawable* shadowDrawable,int gravity);
    void setDrawerShadow(int resId,int gravity);
    void setScrimColor(int color);
    void addDrawerListener(const DrawerListener& listener);
    void removeDrawerListener(const DrawerListener& listener);
    // Deprecated: prefer addDrawerListener/removeDrawerListener.
    void setDrawerListener(const DrawerListener& listener);
    void setDrawerLockMode(int lockMode);
    void setDrawerLockMode(int lockMode,int edgeGravity);
    void setDrawerLockMode(int lockMode,View* drawerView);
    int getDrawerLockMode(int edgeGravity)const;
    int getDrawerLockMode(View* drawerView)const;
    void setDrawerTitle(int edgeGravity,const std::string&title);
    const std::string getDrawerTitle(int edgeGravity)const;
    void requestLayout()override;
    void computeScroll()override;
    void setStatusBarBackground(Drawable* bg);
    Drawable* getStatusBarBackgroundDrawable() ;
    void setStatusBarBackground(int resId);
    void setStatusBarBackgroundColor(int color);
    void onRtlPropertiesChanged(int layoutDirection)override;
    void onDraw(Canvas& c)override;
    bool onInterceptTouchEvent(MotionEvent& ev)override;
    bool dispatchGenericMotionEvent(MotionEvent& event)override;
    bool onTouchEvent(MotionEvent& ev)override;
    void requestDisallowInterceptTouchEvent(bool disallowIntercept)override;
    void closeDrawers();
    void closeDrawers(bool peekingOnly);
    void openDrawer(View* drawerView);
    void openDrawer(View* drawerView, bool animate);
    void openDrawer(int gravity);
    void openDrawer(int gravity, bool animate);
    void closeDrawer(View* drawerView);
    void closeDrawer(View* drawerView, bool animate);
    void closeDrawer(int gravity);
    void closeDrawer(int gravity, bool animate);
    bool isDrawerOpen(View* drawer)const;
    bool isDrawerOpen(int drawerGravity)const;
    bool isDrawerVisible(View* drawer)const;
    bool isDrawerVisible(int drawerGravity)const;
    class SavedState;   // defined after the class (AOSP's static inner class)
    // androidx DrawerLayout.java:2032/:1999 — protected upstream, public here
    // with the View base's convention (CTS drives them directly).
    Parcelable* onSaveInstanceState()override;
    void onRestoreInstanceState(Parcelable& state)override;
    // androidx.customview.widget.Openable: open()/close() act on the drawer
    // matching the default (start) gravity.
    void open() override;
    void close() override;
    bool isOpen() override;
    void addFocusables(std::vector<View*>&views, int direction, int focusableMode)override;
    bool onKeyDown(int keyCode, KeyEvent& event)override;
    bool onKeyUp(int keyCode, KeyEvent& event)override;
    void addView(View* child, int index, ViewGroup::LayoutParams* params)override;
};

/* androidx DrawerLayout.SavedState (DrawerLayout.java:2093): the open
 * drawer's gravity and the four lock modes that survive save/restore. */
class CDROID_PUBLIC_API DrawerLayout::SavedState:public AbsSavedState {
public:
    int openDrawerGravity = Gravity::NO_GRAVITY;
    int lockModeLeft = 0;
    int lockModeRight = 0;
    int lockModeStart = 0;
    int lockModeEnd = 0;
    explicit SavedState(Parcelable* superState) : AbsSavedState(superState) {}
    explicit SavedState(Parcel& in) : AbsSavedState(in) {
        openDrawerGravity = in.readInt();
        lockModeLeft = in.readInt();
        lockModeRight = in.readInt();
        lockModeStart = in.readInt();
        lockModeEnd = in.readInt();
    }
    void writeToParcel(Parcel& dest, int flags)override{
        AbsSavedState::writeToParcel(dest, flags);
        dest.writeInt(openDrawerGravity);
        dest.writeInt(lockModeLeft);
        dest.writeInt(lockModeRight);
        dest.writeInt(lockModeStart);
        dest.writeInt(lockModeEnd);
    }
};

}/*endof namespace*/
#endif/*__DRAWER_LAYOUT_H__*/

