#ifndef __CDROID_WINDOW_H__
#define __CDROID_WINDOW_H__
#include <core/cdroidefs.h>
#include <widget/framelayout.h>
#include <core/handler.h>
#include <core/windowmanager.h>
#include <core/graphdevice.h>
#include <view/choreographer.h>
#include <view/actionmode.h>
#include <view/pointericon.h>   // mResolvedPointerIcon (ViewRootImpl)
#include <widget/windowcallback.h>
#include <content/intent.h>
#include <widget/activitytransition.h>
#include <functional>

namespace cdroid {
class Bundle; // forward declaration, for Activity-style onCreate(Bundle*)
class WearGestureInterceptionDetector; // AOSP DecorView wear swipe-to-dismiss detector
class ContextMenuBuilder;             // owned context-menu builder (mContextMenu)
class MenuDialogHelper;               // fire-and-forget context-menu presenter
class ActionBar;
class Toolbar;
class Menu;
class MenuItem;
class MenuInflater;
class ContextMenu;
class ContextMenuInfo;
class Animator;  // forward — drives Window-level Activity transitions (ObjectAnimator/ValueAnimator)
class ValueAnimator;
class ActivityOptions; // forward — scene-transition (shared element) options for startActivityForResult
class ActivityTransitionCoordinator; // forward — the shared-element flight engine (B route)
class CDROID_PUBLIC_API Window : public FrameLayout, public WindowCallback {
protected:
    friend class WindowManager;
    friend class View;  // View::invalidateInternal/requestLayout → Window::scheduleTraversals
    friend class GraphDevice;
    class InvalidateOnAnimationRunnable:public Runnable{
    private:
        bool mPosted;
        Window*mOwner;
        std::vector<AttachInfo::InvalidateInfo*>mInvalidateViews;
        void postIfNeededLocked();
        std::vector<AttachInfo::InvalidateInfo*>::iterator find(View*v);
    public:
        InvalidateOnAnimationRunnable();
        ~InvalidateOnAnimationRunnable();
        void setOwner(Window*w);
        void addView(View* view);
        void addViewRect(View*view,const Rect&,bool full=false);
        void removeView(View* view);
        void run();
        void drain();   // flush loop (run() only; the dtor purges, never dispatches)
    };
private:
    class SendWindowContentChangedAccessibilityEvent;
    // Liveness guard for the accessibility-state listener registered on the
    // (static, longer-lived) AccessibilityManager: the manager fires listeners
    // at exit-time service unregistration, after windows may be gone.
    std::shared_ptr<bool> mA11yListenerAlive;
    // The exact functor handed to addAccessibilityStateChangeListener (CallbackBase
    // copies alias the shared functor, so this member compares equal to the vector
    // entry) — ~Window unregisters by identity instead of leaving one dead
    // closure per window in the manager's list.
    AccessibilityManager::AccessibilityStateChangeListener mA11yStateListener;
    friend SendWindowContentChangedAccessibilityEvent;
    bool mInLayout;
    Rect mRectOfFocusedView;
    AccessibilityManager*mAccessibilityManager;
    ActionMode* mActionMode = nullptr;
    ActionBar*  mActionBar  = nullptr; // owned; created by setActionBar(Toolbar*)
    MenuInflater* mMenuInflater = nullptr; // owned; lazy, from getMenuInflater()
    Intent mIntent; // the Intent this Window was started with (Activity.getIntent); set by startActivity
    bool mNoHistory = false; // FLAG_ACTIVITY_NO_HISTORY: auto-close when another Window is shown
    int mResultCode = 0;     // Activity result (set by setResult, delivered on close)
    Intent* mResultData = nullptr; // borrowed (set by setResult, not deleted by ~Window)
    SendWindowContentChangedAccessibilityEvent* mSendWindowContentChangedAccessibilityEvent;
    // Window-level Activity transitions (owned). Mirror android.app.Activity transition API names,
    // but implemented Window-level (setAlpha/setPos), not android.transition content transition —
    // CDROID's Window is the composition root, so only moving the Window / setting surface opacity
    // is visible. What plays today: the ENTER transition runs on the live window after its first
    // drawn frame; the close transition runs as a compositor ghost exit on Window::close (the
    // return transition when set, else the exit one). The reenter transition is stored and
    // returned but not played yet (TODO: wire it — exit-on-cover and reenter-on-return for the
    // live window; runActivityTransition's enter=false arm is the ready-made exit driver).
    ActivityTransition* mEnterTransition   = nullptr; // played on open, after the first drawn frame
    ActivityTransition* mExitTransition    = nullptr; // close fallback: played as the ghost exit when this window closes
    ActivityTransition* mReturnTransition  = nullptr; // played as the ghost exit on close (null => use mExitTransition)
    ActivityTransition* mReenterTransition = nullptr; // reenter on return to this Window (null => use mEnterTransition) — not played yet
    Animator* mCurrentTransitionAnimator   = nullptr; // owned (cancel+delete on replace/~Window)
    // Context menu (PhoneWindow's mContextMenu/mContextMenuHelper): the
    // builder is REUSED across shows (clearAll + repopulate, android-36
    // PhoneWindow semantics) and owned here; the helper is fire-and-forget
    // (it posts its own teardown after the dismiss and no-ops dismiss()
    // afterwards), tracked only so closeContextMenu/~Window can dismiss it.
    ContextMenuBuilder* mContextMenu = nullptr;      // owned
    MenuDialogHelper* mContextMenuHelper = nullptr;  // self-owned; dismiss() is idempotent
    /* Compose-time visual translation lives in the decor RenderNode
     * (translationX/Y — the single transform state): the SLIDE activity
     * transition animates it via setSurfaceTranslation; the real frame
     * (mWindowFrame) stays at rest, so a11y bounds, input hit-testing and
     * WMS placement are stable mid-animation (AOSP SurfaceControl
     * semantics). FLOAT end to end: compose blits sub-pixel; damage/region
     * consumers round. */
    bool mPendingEnterAnim  = false; // run mEnterTransition after the first doTraversal (content drawn)
    bool mInTransition      = false; // enter-transition re-entrancy flag (runActivityTransition)
    bool mDestroyed         = false; // set in ~Window so the animator end-callback skips finishClose
    /* The close-teardown tail is posted (not run inline) and the post owns
     * (delete info + delete self). ~WindowManager's sweep must skip this
     * shell while the post is queued. A post made on a QUITTING looper is
     * refused at enqueue (Handler::post returns false) — finishClose then
     * runs the same tail inline, and the sweep's copy skips the deleted
     * shell via its alive flag. Cleared at the teardown closure's entry. */
    bool mPendingTeardownPost = false;
    bool mClosePending      = false; // close() idempotence: a second close must not post a second delete
    /* B-route (shared-element) stash: retireFromCompositor removes the window
     * BEFORE the flight-end finishClose runs, so dispatchDetachedFromWindow
     * nulls mAttachInfo ahead of finishClose's own stash — without this
     * handoff the AttachInfo (mHandler/mTreeObserver/mCanvas surface) leaked
     * on every shared-element roundtrip. Freed by finishClose's post; a
     * mid-flight app exit leaks it (same accepted quit-path class as the
     * sweep's dropped posts — deleting in ~Window would run BEFORE the base
     * tree belts resolve their pinned observer). */
    AttachInfo* mDetachedInfo = nullptr;
    // AOSP Window.java:316-317.
    bool mCloseOnTouchOutside = false;
    bool mSetCloseOnTouchOutside = false;
    bool mIsFloating = false;   /* themed windowIsFloating: dialogs never occlude */
    // AOSP Window.mCallback (Window.java:529-531): the owner installed via
    // setCallback() — AOSP's Activity/Dialog implement Window.Callback and
    // graft themselves onto their window this way. NOT owned. Window itself
    // is the fallback WindowCallback (this class derives from it), so an
    // unset callback means "Window plays its own Activity" — exactly the
    // pre-graft behavior.
    WindowCallback* mCallback = nullptr;
    // AOSP DecorView's wear swipe-to-dismiss (WearGestureInterceptionDetector
    // installed at the decor; SystemUI's visual half is driven by the Window).
    // Armed by the theme's windowSwipeToDismiss — see loadThemeSwipeToDismiss.
    static constexpr float DEFAULT_SWIPE_DISMISS_DRAG_WIDTH_RATIO = 0.33f;
    WearGestureInterceptionDetector* mSwipeDismissDetector = nullptr; // owned
    bool mSwipeDismissDragging = false;  // decor consumed the stream (surface-drag driver)
    float mSwipeDismissDownX = 0.f;      // raw X where the drag took over
    float mSwipeDismissLastX = 0.f;      // velocity sampling for the release decision
    int64_t mSwipeDismissLastT = 0;
    float mSwipeDismissVelocity = 0.f;   // px/s at release
    ValueAnimator* mSwipeBackAnimator = nullptr; // owned; surface spring-back
    /* Cancel + free the in-flight spring (the springBack/intercept/dtor trio's
     * shared null-first cancel-then-delete). Null-first matters: cancel() fires
     * onAnimationEnd — the swipe path's update listener reads the window, but
     * the member must already read null so a re-entrant springBack doesn't see
     * the dying animator as current. Centralized so a future fourth overwrite
     * site cannot grow the plain-assign leak the :2020 comment records. */
    void cancelSwipeBackAnimator();
    void loadThemeSwipeToDismiss();
    void handleSwipeDismissTouch(MotionEvent& event);
    void springBackSurface();
    bool onInterceptTouchEvent(MotionEvent&event)override;
    // AOSP LayoutParams.windowAnimations source: an explicit animation STYLE overriding the
    // theme's windowAnimationStyle (setWindowAnimations). 0 -> resolve from the theme.
    int mWindowAnimationStyle = 0;
    bool mWindowExitAnimationsEnabled = true; // setWindowAnimations(enableExit=false) skips the exit pair
    // B route (shared-element scene transitions): the whole flight engine lives in
    // ActivityTransitionCoordinator (the android.app class owns it in AOSP too); the Window
    // only hosts it — stamp at startActivity, hook the first traversal, consult at close().
    // mSceneLiveness is the token OTHER windows' return flights watch (weak_ptr) to see this
    // window die without dereferencing it; it is destroyed with the Window.
    ActivityTransitionCoordinator* mSceneTransition = nullptr; // owned
    std::shared_ptr<bool> mSceneLiveness;
    // True when the Context ctor auto-wrapped the caller's plain context in a
    // ContextThemeWrapper (AOSP: an Activity IS a themed context); freed in ~Window.
    bool mOwnsContext       = false;
    // Activity name stamped by REGISTER_ACTIVITY's factory; empty for anonymous
    // windows. Window::recreate() relaunches through the ActivityFactory by it.
    std::string mActivityName;
    // AOSP ActivityInfo.configChanges bits (android:configChanges).
    int mConfigChanges = 0;
private:
    /* WM lifecycle bookkeeping: TRUE once WindowManager has DELIVERED onStop
     * to this window (addWindow's covering-deactivation, bringToFront,
     * removeWindow's dying block), FALSE again when WM delivers
     * onStart. Single source of truth for the restart side — removeWindow
     * reads THIS instead of re-deriving "was the host stopped" from bounds at
     * remove time (the add-side verdict ran at post time; geometry and
     * visibility in between made the two derivations disagree, producing
     * out-of-order onStart-without-onStop and resume-without-start pairs). */
    bool mStoppedByWm = false;
    /* AOSP Activity.mResumed analog (Activity.java:830): the resume-side
     * lifecycle state the WMS-side dispatch tracks. AOSP's server never
     * issues a resume when the activity is already resumed (RootWindow-
     * Container "had already resumed ... We don't want to resume it again");
     * without this flag the port's window-flow dispatch paired pauses and
     * resumes purely by main-looper FIFO order, and satellite-popup churn
     * (menu open/close swallows the pause via the drain-time focusability
     * recheck) delivered unpaired onResume to the host. */
    bool mResumed = false;
    void doLayout();
    /* AOSP ViewRootImpl.checkForLeavingTouchModeAndConsume (ViewRootImpl.java:9178,
     * called from EarlyPostImeInputStage.processKeyEvent BEFORE any view
     * dispatch): in touch mode, a navigation key with no modifiers exits
     * touch mode first; the key is consumed when that placed a new focus. */
    bool checkForLeavingTouchModeAndConsume(KeyEvent& event);
    // Schedule a traversal (layout + draw + flip + compose) via Choreographer CALLBACK_TRAVERSAL.
    // Moves draw from the doEventHandlers phase (UIEventSource poll) into drainMessageQueue (the
    // Choreographer posts MSG_DO_FRAME as a Handler message), so draw and effect-end posts share the
    // same FIFO queue — clone playTransition runs before any posted view delete. Re-entrancy guard
    // via mTraversalScheduled (multiple invalidate/requestLayout coalesce into one traversal).
    void scheduleTraversals();
    void doTraversal();
    bool performFocusNavigation(KeyEvent& event);
    static ViewGroup*findAncestorToTakeFocusInTouchMode(View* focused);
    void initWindow();
    bool ensureTouchModeLocally(bool);
    bool enterTouchMode();
    bool leaveTouchMode();
    void playSoundImpl(int);
    View* getCommonPredecessor(View* first, View* second);
    void postSendWindowContentChangedCallback(View*source,int changeType);
    void removeSendWindowContentChangedCallback();
    /* CDROID: called from View::dispatchDetachedFromWindow while the view is
     * still alive — a removed view is DELETED here (AOSP GC keeps it
     * readable), so a pending content-changed post must forget it as its
     * merge source at detach time. (Defined in the .cc: the nested event
     * class is incomplete at this point in the header.) */
    void dropPendingA11ySource(View* view);
    friend class AlertController;  // flushes pending posts before freeing swapped panels
    void drawAccessibilityFocusedDrawableIfNeeded(Canvas& canvas);
    bool getAccessibilityFocusedRect(Rect& bounds);
    // CDROID-specific: detach-then-delete teardown (AlertController's panel
    // swap) flushes the pending content-changed post BEFORE freeing the tree —
    // the runnable holds a raw source pointer into it (AOSP: GC keeps it).
    Drawable* getAccessibilityFocusedDrawable();
    void handleWindowContentChangedEvent(AccessibilityEvent& event);
    ActionMode* startActionModeInternal(View* originatingView, const ActionMode::Callback& callback, int type);
    // Activity-transition driver. enter=true plays the open animation; enter=false plays the close
    // one. onEnd (may be empty) runs when the animation completes (or immediately if NONE).
    void runActivityTransition(ActivityTransition* t, bool enter, const std::function<void()>& onEnd);
    // Cancel + free the in-flight transition animator: null the member FIRST so
    // the onAnimationEnd cancel() fires sees null (plus mDestroyed in ~Window)
    // and skips finishClose, then cancel-then-delete off the dispatch stack.
    void cancelTransitionAnimator();
    void startEnterAnimation();
    // Ghost-exit support (AOSP: WMS animates the removed window's surface):
    // snapshot this window's surface into a compositor ghost, then animate IT.
    GraphDevice::GhostLayer* captureGhost();
    void startGhostExit(ActivityTransition* t);
    void snapEnterStart(ActivityTransition* t); // pre-snap to the start state so the first frame isn't a fully-shown flash
    static void computeSlidePos(int edge, int ox, int oy, int w, int h, bool offscreen, int& x, int& y);
    /* The slide's start/end visual offsets as TRANSLATIONS: authored resource
     * deltas when the style carried them (AOSP plays the resource's own
     * motion — popup_enter_material's 20dp rise), else the edge-based
     * full-offscreen formula (computeSlidePos at origin 0,0). from=true reads
     * the enter start (From); from=false the exit end (To). */
    void slideOffset(const ActivityTransition* t, bool from, int w, int h, int& dx, int& dy);
    void finishClose(); // close()'s tail: post (onDestroy + delete) + removeWindow; runs the tail inline when the app is quitting (nothing drains the looper then)
protected:
    // The teardown callback handed to close(cb): invoked at finishClose time
    // (after the exit transition, view tree still intact). Stored as a member
    // so the owner can CANCEL it (see PopupDecorView::detachOwner) when it
    // dies before the animation ends - a pending notification must never fire
    // into a freed owner chain.
    std::function<void()> mTeardownCb;
private:
    // Build the default enter/exit ActivityTransitions from mWindowAnimationStyle or (when 0)
    // the theme's windowAnimationStyle (AOSP PhoneWindow.generateLayout records the style;
    // AppTransition resolves the actual animations from it — simplified to an enter/exit pair).
    // Called from the Context-taking ctors, so a later programmatic setEnter/ExitTransition
    // simply replaces these, like AOSP's overridePendingTransition over the theme.
    void loadThemeWindowAnimations();
    // Shared body of loadThemeWindowAnimations/setWindowAnimations: resolve enter/exit anims
    // out of `styleRes` and install them (capturing the resting pos / snapping pre-first-frame).
    void applyWindowAnimationStyle(int styleRes);
    // AOSP PhoneWindow.generateLayout (getContainer()==null branch): resolve the theme's
    // windowBackground and install it as the decor background — CDROID's Window IS the
    // decor, so that is plain setBackground (DecorView.setWindowBackground). Loaded from
    // the final themed context like the animations; popup decor windows opt out with the
    // same flag (AOSP popup decors never take a theme window background).
    void loadThemeWindowBackground();
    // AOSP PhoneWindow.generateLayout's windowCloseOnTouchOutside read.
    void loadThemeCloseOnTouchOutside();
    void loadThemeFloating();
    void loadThemeDim();
    // AOSP DecorView.setBackgroundFallback (its BackgroundFallback member folded into the
    // fused Window). Owns the drawable — Java's GC becomes a delete.
    void setBackgroundFallback(Drawable* fallbackDrawable);
    // AOSP com.android.internal.widget.BackgroundFallback.draw, with boundsView/root being
    // this Window and null content/covering views (no separate mContentRoot or status/nav
    // bar views): fill the strips no opaque child covers with the fallback drawable.
    void drawBackgroundFallback(Canvas& canvas);
protected:
    Cairo::RefPtr<Cairo::Region>mVisibleRgn;
    /*mPendingRgn init by mInvalidRgn,and also can be modified by windowmanager,if the window above the window
     *is resized or moved*/
    Cairo::RefPtr<Cairo::Region>mPendingRgn;
    /* getCanvas' gatherTransparentRegion scratch — one per window, reset in
     * place each draw (AOSP ViewRootImpl.mTransparentRegion:455 is the same
     * reused per-root Region, never per-draw allocated). */
    Cairo::RefPtr<Cairo::Region>mTransRgn;
    int window_type = TYPE_APPLICATION;/*window type*/
    // AOSP Window.mWindowAttributes: the WindowManager::LayoutParams this window
    // is placed by (WindowManager::relayoutWindow — the WMS applyGravityAndUpdateFrame
    // equivalent). Kept in sync with window_type in initWindow().
    WindowManager::LayoutParams mWindowAttributes;
    int mLayer;/*surface layer*/
    std::u16string mText;   // u16: pool-native (Dialog::setTitle door)
    InvalidateOnAnimationRunnable mInvalidateOnAnimationRunnable;
    bool mTraversalScheduled = false;  // scheduleTraversals re-entrancy guard
    // AOSP PhoneWindow.mBackgroundFallbackDrawable — owned here (it is never attached
    // to a View) and drawn by drawBackgroundFallback. The window background itself is
    // View::mBackground (setBackground transfers ownership).
    Drawable* mBackgroundFallbackDrawable = nullptr;
    // True while the current View background came from the theme's
    // windowBackground (loadThemeWindowBackground) — a later setTheme may swap
    // it, but an app-installed background (setBackgroundDrawable) always wins.
    bool mBackgroundFromTheme = false;
    void onFinishInflate()override;
    void onSizeChanged(int w,int h,int oldw,int oldh)override;
    void onVisibilityChanged(View& changedView,int visibility)override;
    // AOSP DecorView.onDraw: super, then the background fallback.
    void onDraw(Canvas&)override;
    ViewGroup*invalidateChildInParent(int* location,Rect& dirty)override;
    Cairo::RefPtr<Canvas>getCanvas();
    void setAccessibilityFocus(View* view, AccessibilityNodeInfo* node);
public:
    /* AOSP WindowState.mWindowFrames.mFrame analog: the window's ON-SCREEN frame.
     * Single producer: WindowManager::moveWindow (relayoutWindow is the gravity
     * math; onSoftInputShown/Hidden resize through it; the ctor seeds it). The
     * View rect inherited from FrameLayout is the ROOT VIEW's rect — always
     * (0,0,width,height) in window space (ViewRootImpl.performLayout lays the
     * host out at the origin; Window::doLayout does the same on every pass) and
     * must NEVER carry the screen origin. Compositor blit origin, WM
     * hit-test/occlusion/damage, and the AttachInfo screen sync all read THIS
     * record instead. */
    Rect mWindowFrame;

    /* The ViewRootImpl key entry (pre-IME stage -> leave-touch-mode gate ->
     * dispatch). Public for the test harness: instrumentation's
     * sendKeyDownUpSync feeds the REAL window pipeline, not a bare
     * View::dispatchKeyEvent (behavior is unchanged for production callers).
     */
    int processKeyEvent(KeyEvent&event);

    // The host of the accessibility-focused (virtual) view — the in-process
    // AccessibilityService's FOCUS_ACCESSIBILITY query (AOSP goes through the
    // interaction connection; here the window is the connection).
    View* getAccessibilityFocusedHost() const { return mAccessibilityFocusedHost; }

    // Terminal focus-search resolver (public like AOSP's ViewRootImpl.focusSearch —
    // a ViewParent interface method). The Window IS the root view in CDROID
    // (mParent == nullptr), so the ViewGroup parent-chain ends here — this
    // override stands in for AOSP's ViewRootImpl.focusSearch, which is where
    // the chain terminates on Android.
    View* focusSearch(View* focused, int direction)override;

    using Callback = WindowCallback;
    typedef enum{
        TYPE_WALLPAPER    = 1,
        TYPE_APPLICATION  = 2,
        TYPE_SYSTEM_WINDOW= 2000,
        TYPE_STATUS_BAR   = 2001,
        TYPE_SEARCH_BAR   = 2002,
        TYPE_SYSTEM_ALERT = 2003,
        TYPE_KEYGUARD     = 2004,
        TYPE_TOAST        = 2005,
        /* AOSP TYPE_INPUT_METHOD = FIRST_SYSTEM_WINDOW+11 = 2011
         * (android-36 WindowManager.java:2449) — the IME layer, ABOVE the
         * status bar (2000) and toasts (2005) as in AOSP. The in-process
         * IMEWindow used the generic TYPE_SYSTEM_WINDOW bucket, which sorted
         * it BELOW the status bar — the opposite of AOSP, where the keyboard
         * covers the status-bar area's lower strip (every key stays
         * visible/touchable). AOSP literal value: the relative order of every
         * existing constant is untouched. */
        TYPE_INPUT_METHOD = 2011,
    }WindowType;
    Window(int x,int y,int w,int h,int type=TYPE_APPLICATION);
    // AOSP PhoneWindow(context): themed (ContextThemeWrapper) dialog contexts
    // drive inflation through this overload instead of the global App.
    // themeWindowAnimations=false opts out of the theme window dressing loads (the
    // windowAnimationStyle pair AND windowBackground/windowBackgroundFallback) —
    // AOSP's windowAnimationStyle/windowBackground belong to app/activity windows only;
    // popup decor windows (PopupDecorView) animate via their own popup window animation
    // style, never the theme (and CDROID popups align to their anchor after creation, so
    // a ctor-time snap would use a stale resting position — see loadThemeWindowAnimations).
    Window(Context*ctx,int x,int y,int w,int h,int type=TYPE_APPLICATION,
           bool themeWindowAnimations = true);
    Window(Context*,const AttributeSet*);
    ~Window()override;
    void draw();
    virtual void setText(const std::u16string&);
    virtual void setText(const std::string&txt);   // boundary conversion
    const std::u16string getTextU16()const;
    const std::string getText()const;   // boundary conversion
    void setPos(int x,int y);
    /* Resize keeping the current position (AOSP ViewRootImpl's relayout with a
     * changed frame: WMS applies the new size, the old surface is replaced, the
     * vacated band repaints from the windows below). The size-driven counterpart
     * of setPos — the IME window resizes itself to its keyboard content. */
    void resize(int width,int height);
    /* Visual-only surface translation (decor RenderNode translationX/Y). Real moves go through setPos. */
    void setSurfaceTranslation(float dx, float dy);
    /* Compose-only discipline interception: View::setTranslationX/Y would
     * write the SAME RenderNode but drag the whole invalidation pipeline
     * (root repaint every frame mid-animation). The virtual override
     * catches View*-typed calls too — a private using-shadow cannot. */
    void setTranslationX(float x) override;
    void setTranslationY(float y) override;
    /* Compose-only surface scale about the window center (RenderNode
     * scaleX/Y); swept damage = previous scaled rect (see setSurfaceTranslation).
     * Backends without a scaler fall back to a cairo scaled blit. */
    void setSurfaceScale(float sx, float sy);
    void setScaleX(float sx) override;
    void setScaleY(float sy) override;
    /* The screen-space rect this window currently covers: the frame scaled
     * by the RenderNode scale about its center, then translated. */
    Rect scaledFrameRect() const;
    // AOSP Window.getAttributes/setAttributes. getAttributes returns the LIVE
    // object — mutate fields on it and call WindowManager::relayoutWindow,
    // exactly how AOSP dialogs tune their window before showing.
    WindowManager::LayoutParams& getAttributes();
    const WindowManager::LayoutParams& getAttributes()const;
    void setAttributes(const WindowManager::LayoutParams& a);
    /* AOSP Window.setSoftInputMode: how this window reacts to the IME being
     * shown (SOFT_INPUT_ADJUST_RESIZE / _PAN / _NOTHING, from android
     * windowSoftInputMode). */
    void setSoftInputMode(int mode);
    int getSoftInputMode()const;
    // AOSP Window.setFlags/addFlags/clearFlags (Window.java:1089-1113).
    void setFlags(int flags, int mask);
    void addFlags(int flags);
    void clearFlags(int flags);
    // AOSP Window close-on-touch-outside face (Window.java:316-317, :1618-1669):
    // Dialog.setCanceledOnTouchOutside drives these; shouldCloseOnTouch is the
    // consumption point (the ACTION_OUTSIDE clause — the UP-out-of-bounds
    // clause serves touch-modal windows, kept for parity).
    void setCloseOnTouchOutside(bool close);
    void setCloseOnTouchOutsideIfNotSet(bool close);
    bool shouldCloseOnTouchOutside() const;
    bool isFloating() const { return mIsFloating; } /* themed windowIsFloating */
    /* Compositing mode selector (AOSP SurfaceFlinger semantics: opaque
     * windows take the non-blended fast path). Opaque = full-bleed window
     * (not floating — floating geometry leaves uncovered margins) with an
     * OPAQUE background drawable. For such windows the compose blit runs
     * GOP_SRC_COPY: no destination read (faster on bandwidth-starved GE
     * buses) AND zero pixels punch through to the fb — the legacy
     * video-hole pattern (a View clearing its region) keeps working.
     * Translucent/floating windows keep premultiplied OVER so their
     * transparent margins show the windows below. Computed on demand —
     * app background swaps are always reflected. */
    /* Override contract: the overrider must guarantee the window's pixels
     * are opaque edge to edge (including rounded corners / shadow drawables)
     * — COPY stamps alpha raw, any translucent edge hard-cuts through. */
    virtual bool isOpaqueWindow() const;
    bool shouldCloseOnTouch(Context* context, MotionEvent& event);
    bool isOutOfBounds(Context* context, const MotionEvent& event);
    // AOSP Window.setCallback / getCallback (Window.java:781-789): installs the
    // owner that receives the window's input dispatch + lifecycle callbacks
    // (AOSP Dialog: mWindow.setCallback(this) in the ctor). The dispatch entry
    // points below consult it BEFORE the window's own fallback — DecorView's
    // `cb != null ? cb.dispatchXxx(event) : super.dispatchXxx(event)` shape.
    // Not owned; clear it (setCallback(nullptr)) before the consumer dies —
    // dispatch may run from posted code.
    void setCallback(WindowCallback* callback);
    WindowCallback* getCallback();
    // AOSP Window.superDispatchKeyEvent / ...Touch / ...GenericMotion / ...
    // KeyShortcut / ...Trackball (Window.java:1364-1408): the callback's
    // re-entry into the DECOR TREE dispatch, bypassing the callback seam the
    // public dispatchXxx consults (AOSP Dialog.dispatchKeyEvent =
    // onKeyListener -> superDispatchKeyEvent -> event.dispatch(this)).
    // CDROID's Window is its own decor, so these jump straight to the
    // FrameLayout/View dispatch.
    bool superDispatchKeyEvent(KeyEvent& event);
    bool superDispatchKeyShortcutEvent(KeyEvent& event);
    bool superDispatchTouchEvent(MotionEvent& event);
    bool superDispatchTrackballEvent(MotionEvent& event);
    bool superDispatchGenericMotionEvent(MotionEvent& event);
    bool ensureTouchMode(bool inTouchMode)override;
    bool dispatchPointerEvent(MotionEvent& event)override;
    /* AOSP ViewRootImpl.maybeUpdatePointerIcon (ViewRootImpl.java:8270):
     * a single-pointer MOUSE hover resolves the hovered view's pointer icon
     * (except on HOVER_EXIT, which only resets). */
    void maybeUpdatePointerIcon(MotionEvent& event);
    bool updatePointerIcon(MotionEvent& event);   // ViewRootImpl.java:8366
    PointerIcon* mResolvedPointerIcon = nullptr;   // ViewRootImpl.mResolvedPointerIcon
    void focusableViewAvailable(View* v)override;
    /* AOSP View.setAlpha is overridable and returns void — virtual dispatch
     * here is what routes ObjectAnimator("alpha") (the FADE transition) off
     * the static View::ALPHA property table INTO this compose-only override;
     * the old non-virtual hiding made the whole Window alpha path dead code. */
    void setAlpha(float a) override;
    void bringToFront();
    void notifySubtreeAccessibilityStateChanged(View* child, View* source, int changeType)override;
    bool requestSendAccessibilityEvent(View* child, AccessibilityEvent& event)override;
    void dispatchDetachedFromWindow()override;
    // The remaining dispatch entries with a callback seam (see dispatchKeyEvent).
    bool dispatchKeyShortcutEvent(KeyEvent& event)override;
    bool dispatchGenericMotionEvent(MotionEvent& event)override;
    void dispatchAttachedToWindow(AttachInfo* info, int visibility)override;
    /* AOSP ViewRootImpl.dispatchFocusEvent: the window-focus state lives on
     * AttachInfo.mHasWindowFocus and the tree dispatch runs only on CHANGE —
     * posted and synchronous focus paths overlap in the FIFO, and repeated
     * true/false must not re-run every view's onWindowFocusChanged (IMM
     * focus in/out, Editor blink). Also fires the tree-observer listeners as
     * part of the same delivery. */
    void dispatchWindowFocusChanged(bool hasFocus)override;
    virtual bool onKeyUp(int keyCode,KeyEvent& evt) override;
    virtual bool onKeyDown(int keyCode,KeyEvent& evt) override;
    virtual void onBackPressed();
    // Activity-aligned lifecycle callbacks. Window plays the role of an Activity
    // (typedef Window Activity), so it exposes the standard Activity lifecycle.
    virtual void onCreate(Bundle* savedInstanceState);
    // android.app.Activity.onNewIntent: called when a singleTop/singleTask Window is reused (the
    // system delivers a new Intent to an existing instance instead of creating a new one).
    // Default: no-op (setIntent has already been called by startActivity; override to react).
    virtual void onNewIntent(const Intent& /*intent*/) {}
    // android.app.Activity result API: startActivityForResult → target setResult → close →
    // caller.onActivityResult. App mediates the result delivery (see App::dispatchPendingResult).
    // The options overload mirrors AOSP Activity.startActivityForResult(Intent, int, Bundle).
    void startActivityForResult(const Intent& intent, int requestCode, ActivityOptions* options = nullptr);
    void setResult(int resultCode, Intent* data = nullptr) { mResultCode = resultCode; mResultData = data; }
    int getResultCode() const { return mResultCode; }
    Intent* getResultData() const { return mResultData; }
    virtual void onActivityResult(int /*requestCode*/, int /*resultCode*/, Intent* /*data*/) {}
    virtual void onStart();
    virtual void onResume();
    virtual void onPause();
    virtual void onStop();
    virtual void onDestroy();
    // Legacy hooks, kept for backward compatibility. The default onCreate(Bundle*)/
    // onResume()/onPause() forward to these so existing Window subclasses that
    // override them keep firing unchanged. New code should override the Activity-
    // named callbacks above instead.
    [[deprecated("Use onCreate(Bundle*) instead")]]
    virtual void onCreate();
    [[deprecated("Use onResume() instead")]]
    virtual void onActive();
    [[deprecated("Use onPause() instead")]]
    virtual void onDeactive();

    // Panel feature id used as an options-menu dispatch sentinel. CDROID does not
    // model the full requestWindowFeature()/FEATURE_ACTION_BAR theme machinery
    // (no DecorView); only this id is referenced internally.
    static constexpr int FEATURE_OPTIONS_PANEL = 0;
    // androidx AppCompatDelegate panel id used by ToolbarActionBar's menu callbacks
    // (onMenuOpened/onPanelClosed). CDROID has only the one options panel, so this aliases it.
    static constexpr int FEATURE_SUPPORT_ACTION_BAR = 0;

    // Adopts toolbar as this Activity's ActionBar (mirrors framework
    // Activity.setActionBar / androidx AppCompatActivity.setSupportActionBar — CDROID's
    // Activity plays the AppCompatActivity role). The created ToolbarActionBar is owned
    // by this Window and freed in ~Window(). Pass nullptr to clear.
    void setActionBar(Toolbar* toolbar);
    ActionBar* getActionBar();

    // AOSP Activity.setTheme(@StyleRes int): ContextThemeWrapper.setTheme applies
    // the style to the LIVE theme object, so views inflated afterwards — and lazy
    // ?attr resolution — pick it up. Already-inflated views are NOT re-themed in
    // place (AOSP behavior too); call recreate() to rebuild under the new theme.
    void setTheme(int resid);
    // AOSP Activity.recreate(): cause this Activity to be relaunched with a new
    // instance (which inflates under the theme selected before recreation).
    // CDROID: closes this window and instantiates a fresh one through the
    // ActivityFactory (REGISTER_ACTIVITY name). Needs the name — only registered
    // activities can relaunch themselves.
    void recreate();
    // Stamp used by REGISTER_ACTIVITY's factory so recreate() can relaunch by name.
    void setActivityName(const std::string& name) { mActivityName = name; }

    // AOSP ComponentCallbacks.onConfigurationChanged: override to receive
    // configuration changes the activity declared it handles (setConfigChanges).
    virtual void onConfigurationChanged(Configuration& newConfig);
    // AOSP Activity.dispatchConfigurationChanged: delivered by the system
    // (App::handleConfigurationChanged) — runs the callback and dispatches
    // through the content view tree (AOSP ViewRootImpl does the tree walk).
    void dispatchConfigurationChanged(Configuration& newConfig);
    // AOSP ActivityInfo.configChanges (manifest android:configChanges): the
    // CONFIG_* bits this activity handles itself — an activity keeps alive only
    // when EVERY changed bit is declared; otherwise the system recreates it.
    int  getConfigChanges() const { return mConfigChanges; }
    void setConfigChanges(int configChanges) { mConfigChanges = configChanges; }

    // Options-menu dispatch chain. Override in subclasses to populate / handle items.
    virtual bool onCreateOptionsMenu(Menu& menu);
    virtual bool onPrepareOptionsMenu(Menu& menu);
    // Non-home options items. (Home/up is folded to onNavigateUp() upstream, in
    // onMenuItemSelected — mirrors AOSP Activity.onMenuItemSelected for FEATURE_OPTIONS_PANEL.)
    virtual bool onOptionsItemSelected(MenuItem& item);
    virtual bool onContextItemSelected(MenuItem& item);
    virtual bool onNavigateUp();
    virtual void invalidateOptionsMenu();
    virtual MenuInflater* getMenuInflater();
    // The Intent that started this Window (android.app.Activity.getIntent/getIntent). ActivityNavigator
    // stamps EXTRA_NAV_SOURCE/CURRENT on it; a real Context.startActivity would setIntent on the new Window.
    Intent getIntent() const { return mIntent; }
    void setIntent(const Intent& intent) { mIntent = intent; }
    // android FLAG_ACTIVITY_NO_HISTORY: if set, this Window auto-closes when another Window is shown.
    bool isNoHistory() const { return mNoHistory; }
    void setNoHistory(bool b) { mNoHistory = b; }
    // Programmatic options-menu open/close — delegate to the ActionBar (ToolbarActionBar).
    virtual void openOptionsMenu();
    virtual void closeOptionsMenu();

    // --- WindowCallback (android.view.Window.Callback, panel/options subset) ---
    // These wrap the options-menu methods above with the featureId dimension that androidx
    // ToolbarActionBar dispatches through. CDROID has a single options panel, so only
    // FEATURE_OPTIONS_PANEL is honored; other feature ids are no-ops.
    View* onCreatePanelView(int featureId) override;
    bool onCreatePanelMenu(int featureId, Menu& menu) override;
    bool onPreparePanel(int featureId, View* view, Menu& menu) override;
    bool onMenuOpened(int featureId, Menu& menu) override;
    bool onMenuItemSelected(int featureId, MenuItem& item) override;
    void onPanelClosed(int featureId, Menu& menu) override;

    // Context menu (android.app.Activity context menu dispatch). The long-press ->
    // showContextMenu -> showContextMenuForChild chain terminates here; Window builds and
    // shows the menu (MenuDialogHelper) and routes item selection to onContextItemSelected.
    bool showContextMenuForChild(View* originalView) override;
    bool showContextMenuForChild(View* originalView, float x, float y) override;
    void registerForContextMenu(View* view);
    void unregisterForContextMenu(View* view);
    void openContextMenu(View* view);
    void closeContextMenu();
    virtual void onCreateContextMenu(ContextMenu& menu, View& v, ContextMenuInfo* menuInfo);

    bool dispatchKeyEvent(KeyEvent&event)override;
    bool isInLayout()const override;
    void dispatchInvalidateOnAnimation(View* view)override;
    void dispatchInvalidateRectOnAnimation(View*,const Rect&)override;
    void dispatchInvalidateDelayed(View*, long delayMilliseconds)override;
    void dispatchInvalidateRectDelayed(AttachInfo::InvalidateInfo*,long delayMilliseconds)override;
    bool dispatchTouchEvent(MotionEvent& event)override;
    bool onTouchEvent(MotionEvent& event)override;
    ActionMode* startActionModeForChild(View* originalView, const ActionMode::Callback& callback, int type)override;
    void cancelInvalidate(View* view)override;
    void requestTransitionStart(LayoutTransition* transition)override;
    // AOSP Window.setWindowAnimations: an explicit animation STYLE res id overriding the theme's
    // windowAnimationStyle for this window's enter/exit (0 restores the theme resolution).
    // enableExit=false installs the ENTER animation only. AOSP always installs the full pair
    // (it survives animated popup exits on GC); popups also pass true now - the no-GC
    // discipline for the deferred teardown (borrowed-content owners must detach their
    // adapter before freeing it) is documented on PopupWindow::dismiss. The parameter stays
    // for substrate callers that need the legacy synchronous-teardown behavior.
    void setWindowAnimations(int resId, bool enableExit = true);
    // Shared-element scene transition (ActivityOptions.makeSceneTransitionAnimation): App::
    // startActivity stamps the captured caller sources here after creating the window. Creates
    // mSceneTransition; an empty capture set is dropped by the doTraversal hook (prepareEnter
    // returns false) and the window-level enter stays untouched (AOSP's app-transition fallback).
    void setSharedElementEnter(Window* caller, const std::vector<std::pair<View*, std::string>>& sharedElements);
    // Liveness token for OTHER windows' return flights (see mSceneLiveness): hold a weak_ptr to
    // it to watch this window die without dereferencing it.
    const std::shared_ptr<bool>& getSceneLiveness() const { return mSceneLiveness; }
    // Shared-element return flight's "hide at once" (AOSP stopSharedElementAnimation hides the
    // exiting decor — GONE). CDROID's compositor is damage-incremental: a hidden-but-listed
    // window would keep its stale pixels on screen AND occlude the caller's visible region, so
    // the hide is removeWindow — drop from the compose list, mark the caller's pending region
    // with the vacated rect (the caller repaints over the stale pixels) and restart it (focus
    // + onStart/onResume, the reenter semantics). Idempotent (membership-checked), so
    // finishClose()'s own removeWindow stays a no-op.
    void retireFromCompositor();
    // Window-level Activity transitions (android.app.Activity transition API names). Each setter
    // takes ownership of the passed ActivityTransition* (replacing/deleting any previous one).
    void setEnterTransition(ActivityTransition* t);
    // Undo an installed enter transition before anything composes — the scene-transition
    // suppression (AOSP never starts the themed app transition when a scene transition won):
    // deletes the transition, clears the pending flag and undoes the themed pre-snap
    // (alpha 0 / offscreen translation).
    void clearEnterTransition();
    void setExitTransition(ActivityTransition* t);
    void setReturnTransition(ActivityTransition* t);
    void setReenterTransition(ActivityTransition* t);
    ActivityTransition* getEnterTransition()   const { return mEnterTransition; }
    ActivityTransition* getExitTransition()    const { return mExitTransition; }
    ActivityTransition* getReturnTransition()  const { return mReturnTransition; }
    ActivityTransition* getReenterTransition() const { return mReenterTransition; }
    void close();
    // Substrate extension (not an AOSP mirror): close() with a teardown
    // callback, invoked at finishClose time - after the exit transition (when
    // one plays) but while the view tree is still intact, i.e. the caller's
    // last safe point before the window teardown cascade. PopupWindow's exit
    // branch uses it to return borrowed content at the AOSP-specified moment.
    void close(const std::function<void()>& onTeardown);
};
using Activity=Window;

class CDROID_PUBLIC_API Window::SendWindowContentChangedAccessibilityEvent{
private:
    int mChangeTypes = 0;
    View* mSource;
    Runnable mRunnable;
    Window*mWin;
public:
    int64_t mLastEventTimeMillis;
    SendWindowContentChangedAccessibilityEvent(Window*w);
    void run();
    void runOrPost(View* source, int changeType);
    void removeCallbacks();
    void removeCallbacksAndRun();
    /* CDROID addition beyond AOSP: AOSP relies on GC — a removed mSource
     * stays readable and its nulled parent ends the common-predecessor walk
     * (landing on "no common predecessor -> prefer the new source").
     * CDROID DELETES removed views, so the pending run must forget its
     * source the moment that view detaches, while the object is still
     * valid. Called from View::dispatchDetachedFromWindow. */
    void dropDetachedSource(View* view) {
        /* removeCallbacks() clears mSource/mChangeTypes AND unposts the
         * queued run (a posted-but-stale entry would let a later runOrPost
         * queue a second copy, and the stale run would see no source). */
        if (mSource == view) removeCallbacks();
    }
};
}  // namespace cdroid

#endif  // __CDROID_WINDOW_H__
