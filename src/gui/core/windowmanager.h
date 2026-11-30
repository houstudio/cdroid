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
#ifndef __CDROID_WINDOWMANAGER_H__
#define __CDROID_WINDOWMANAGER_H__
#include <core/cdroidefs.h>

// cdwindow.h includes this header (Window owns a WindowManager::LayoutParams),
// so Window can only be forward-declared here.
#include <view/viewgroup.h>
#include <core/display.h>
#include <vector>
#include <stdint.h>
#include <queue>
#include <functional>
#include <unordered_set>
#include <unordered_map>

namespace cdroid {

class Window;

/* Pre-dispatch observer over every key/motion event the WindowManager routes
 * (device AND injected — AOSP tags injected ones POLICY_FLAG_INJECTED at the
 * InputDispatcher; here the producer marks its own events instead). The
 * manual-operation script recorder (UiAutoTest) hooks this seam. Main thread. */
using InputEventObserver = std::function<void(const InputEvent&)>;

class CDROID_PUBLIC_API WindowManager {
private:
    int mDisplayRotation;
    Window*mActiveWindow;
    std::vector< Window* > mWindows;
    Window* mHoveredWindow;
    // True while ~WindowManager sweeps the remaining windows. removeWindow stays
    // functional (nested removals from the sweep's detach cascades must unlist +
    // detach their windows), but the restart-next-window block and the active-
    // window invalidate are suppressed: resurrecting focus onto a half-destroyed
    // activity whose FragmentManager is already gone crashes
    // FragmentStateManager::computeExpectedState on a dead Fragment.
    bool mTearingDown = false;
    // Process-lifetime latch mirroring mTearingDown for Window::finishClose:
    // an app-quitting close must take the POSTED tail during the dtor — the
    // sweep holds raw copies of every window and an inline (delete self)
    // there strands freed pointers in its list (UB at the next iteration);
    // the drain brackets around the sweep run those posts safely instead.
    static bool sTearingDown;
    std::vector< Display > mDisplays;
    /* AOSP WindowState.computeFrame's CONTAINING FRAME (the policy container:
     * display minus system decor). Stored as a LIVE PROVIDER, never a frozen
     * Rect (user directive, rotation correctness): WMS re-asks the policy for
     * the frame on every recompute — rotation swaps Display::getSize at read
     * time, so a Rect frozen at registration goes stale the moment the
     * display config changes. Empty provider = "full display" = the
     * historical behavior every non-harness caller (apps, samples, -ci
     * gui_test) keeps, bit-identical, resolved live at each call. */
    std::function<Rect()> mContentFrameSource;
    /* adjustResize backups: window -> its pre-IME frame (restored on hide). */
    std::unordered_map<Window*, Rect> mSoftInputBackup;
private:
    friend class GraphDevice;
    WindowManager();
public:
    DECLARE_UIEVENT(bool,WNDENUMPROC,Window*);
    // AOSP WindowManager.LayoutParams: width/height are INHERITED from
    // ViewGroup.LayoutParams (the previous duplicate declaration here shadowed
    // the base members — reads and writes hit different ints). Java field
    // defaults are zero; gravity 0 == NO_GRAVITY.
    class LayoutParams:public ViewGroup::LayoutParams{
    public:
        /* AOSP WindowManager.LayoutParams softInputMode constants (values and
         * semantics match android.view.WindowManager.LayoutParams). */
        static constexpr int SOFT_INPUT_STATE_UNSPECIFIED = 0;
        static constexpr int SOFT_INPUT_STATE_UNCHANGED   = 1;
        static constexpr int SOFT_INPUT_STATE_HIDDEN      = 2;
        static constexpr int SOFT_INPUT_STATE_ALWAYS_HIDDEN = 3;
        /* Values aligned with android-36 WindowManager.LayoutParams
         * (STATE_VISIBLE=4/ALWAYS_VISIBLE=5; ADJUST_RESIZE=0x10,
         * ADJUST_PAN=0x20, ADJUST_NOTHING=0x30). The XML
         * windowSoftInputMode attribute arrives with the AOSP numbering —
         * the old numbers had RESIZE/NOTHING swapped and STATE_VISIBLE
         * off-by-one, misrouting every adjust decision. */
        static constexpr int SOFT_INPUT_STATE_VISIBLE     = 4;
        static constexpr int SOFT_INPUT_STATE_ALWAYS_VISIBLE = 5;
        static constexpr int SOFT_INPUT_MASK_STATE        = 0x0f;
        static constexpr int SOFT_INPUT_ADJUST_UNSPECIFIED = 0x00;
        static constexpr int SOFT_INPUT_ADJUST_NOTHING     = 0x30;
        static constexpr int SOFT_INPUT_ADJUST_PAN         = 0x20;
        static constexpr int SOFT_INPUT_ADJUST_RESIZE      = 0x10;
        static constexpr int SOFT_INPUT_MASK_ADJUST        = 0xf0;
        /* AOSP WindowManager.LayoutParams flag bits (values match
         * android.view.WindowManager.LayoutParams, android-36:2798-3089).
         * Only FLAG_WATCH_OUTSIDE_TOUCH is read by the dispatcher today —
         * the rest are the canonical values for API parity. */
        static constexpr int FLAG_NOT_FOCUSABLE       = 0x00000008;   // :2798
        static constexpr int FLAG_NOT_TOUCHABLE       = 0x00000010;   // :2819
        static constexpr int FLAG_NOT_TOUCH_MODAL     = 0x00000020;   // :2864
        static constexpr int FLAG_ALT_FOCUSABLE_IM    = 0x00020000;   // :2935
        static constexpr int FLAG_WATCH_OUTSIDE_TOUCH = 0x00040000;   // :3003 — receive ACTION_OUTSIDE for downs outside the window
        static constexpr int FLAG_DIM_BEHIND          = 0x00000002;   // :1690
        static constexpr int FLAG_SPLIT_TOUCH         = 0x00800000;   // :3089
        /* AOSP window types (WindowManager.LayoutParams, android-36:998-1006):
           TYPE_APPLICATION is the base activity type (2, matches Window's
           own constant); TYPE_APPLICATION_PANEL (1000) is the first
           application sub-window — floating panels layered above their
           activity (MediaController's decor). */
        static constexpr int TYPE_APPLICATION_PANEL   = 1000;         // :1000
        int type = 0;
        int format = 0;
        int x = 0, y = 0;
        int gravity = 0;          // NO_GRAVITY: WMS centers each axis
        int flags = 0;
        int privateFlags = 0;
        int windowAnimations = 0; // AOSP LayoutParams.windowAnimations (animation STYLE res id)
        int softInputMode = SOFT_INPUT_ADJUST_UNSPECIFIED; // how the window reacts to the IME
        /* AOSP WindowManager.LayoutParams.horizontalMargin/verticalMargin
         * (android-36 WindowManager.java:4009/4018): the window margin as a
         * fraction of the container, "added with x/y to supply the xAdj/yAdj
         * parameter" of Gravity.apply — consumed by the window placement
         * (relayoutWindow, the WindowLayout applyGravityAndUpdateFrame analog).
         * Zero for every pre-existing window. */
        float horizontalMargin = 0.0f;   // WindowManager.java:4009
        float verticalMargin = 0.0f;     // WindowManager.java:4018
        /* AOSP LayoutParams.dimAmount: the dim opacity when FLAG_DIM_BEHIND
         * is set (1.0 = full black). PhoneWindow seeds it from
         * ?android:backgroundDimAmount (code default 0.5f; the themed base
         * carries 0.6). */
        float dimAmount = 1.0f;
        /* AOSP LayoutParams.accessibilityTitle (android-36): the title the
         * window announces to accessibility. PopupWindow seeds it with the
         * localized popup_window_default_title (PopupWindow.java:1482). */
        std::string accessibilityTitle;
    };
public:
    static bool isTearingDown() { return sTearingDown; }

    virtual ~WindowManager();
    static WindowManager& getInstance();
private:
    /* Removal core shared by the removal paths: focus drop, lifecycle,
     * membership erase, damage. Restart/flip stay with the caller. */
    bool removeWindowCore(Window*w);
    /* Topmost visible focusable window (mWindows is bottom-up). */
    Window* topFocusableWindow();
    /* Window-focus authority (AOSP WMS): attribute FLAG_NOT_FOCUSABLE clear,
     * application layer, View-focusable. Free of the View-flag/window-flag
     * split (Window::setFlags writes attributes only; initWindow sets the
     * View bit unconditionally). */
    static bool focusableAppWindow(const Window* w);
    /* Restart target for removeWindow: focusable+visible AND an application
     * window — system-layer windows (IME, toast) must never receive the
     * activity lifecycle (AOSP focuses them, but ActivityStack only
     * resumes activities). */
    Window* topFocusableApplicationWindow();
    /* Re-derive the per-window layer bits after an order change: sort by
     * (type<<16)|z, then restamp the index bits. */
    void resortLayers();
    /* GLOBAL rect -> the window's LOCAL pending region (clipped, translated):
     * see the public declaration near damageRegion. */
    /* onPause + first-stop: the idempotent AOSP pair; stop=false leaves
     * the stop half gated off (addWindow's deferred occlusion verdict). */
    static void pauseAndStop(Window*w,bool stop=true);
public:
    void setDisplayRotation(int display,int rotation);
    int  getDisplayRotation(int display=0)const;
    Display&getDefaultDisplay();
    /* AOSP WindowState.computeFrame's containing frame — the policy container
     * every application window is placed/sized against. AOSP derives it from
     * the display minus system decor (status bar, IME insets policy lives
     * elsewhere); CDROID's relayoutWindow collapsed it to the raw display,
     * which this seam restores. Registration is the embedder's policy act
     * (the gui_test harness subtracts its status-bar-layer results pane);
     * a null/empty source = the full display = the historical behavior every
     * app/sample keeps, bit-identical. The source is re-derived at EVERY
     * getContentFrame call (AOSP re-asks the policy per recompute): rotation
     * (Display::getSize swaps at read time), display resizing, decor moves
     * and future layout variants (hide the pane) are all correct by
     * construction — nothing frozen ever goes stale. */
    void setContentFrame(std::function<Rect()> source);
    Rect getContentFrame();
    void addWindow(Window*w);
    void removeWindow(Window*w);
    void moveWindow(Window*w,int x,int y);
    void moveWindow(Window*w,int x,int y,int width,int height);
    /* GLOBAL rect -> the window's LOCAL pending region (clipped, translated
     * to the window's EFFECTIVE surface extent). Public: GraphDevice's
     * compose-side translucent propagation delivers through it. */
    void damageWindow(Window*w,const Rect&grc);
    /* Dirty a global rect on the windows below w — surface-animation vacate damage. */
    void exposeRegionBelow(Window*w,const Rect&grc,bool onlyVisible=false);
    void damageRegion(const Rect&grc);
    /* AOSP WindowState.applyGravityAndUpdateFrame (the placement half of WMS
     * window layout), driven by the window's WindowManager::LayoutParams:
     * resolve the size (MATCH_PARENT -> display, else the value the host
     * pushed — ViewRootImpl hands WMS the measured wrap-content size), place
     * the frame with Gravity::apply, then fit it to the display with
     * Gravity::applyDisplay. Gravity 0 (NO_GRAVITY, the LayoutParams default)
     * centers each axis — this is what centers dialogs on Android. Hosts call
     * this when the size is known (Dialog::show); addWindow never places a
     * window (AOSP places on relayout, not on add — popups compute their
     * anchor position only after being added). */
    void relayoutWindow(Window*w);
    /* Hide a window: set it INVISIBLE and dirty the screen area it covered on
     * every other window, so composeSurfaces repaints the uncovered region from
     * the windows below. This is the WindowManager-owned equivalent of the old
     * GraphDevice::invalidate(getBound()) called from Window::onVisibilityChanged
     * — hiding + damage propagation is a window-stack concern, not a graph one.
     * Required by dirty-rect backends (xlib); harmless on full-flush ones. */
    void hideWindow(Window*w);
    /* AOSP windowSoftInputMode driving (adjustResize half): the IME window
     * reports its visibility here; every visible application window below it
     * whose softInputMode is not ADJUST_NOTHING gets its bottom edge laid out
     * up to the IME's top (ADJUST_RESIZE; UNSPECIFIED defaults to resize — the
     * in-process IME rides the window stack, so the view tree relayouts and a
     * ScrollView keeps the focused field reachable). Hidden restores the
     * backed-up frames. ADJUST_PAN arrives with the insets pass. */
    void onSoftInputShown(Window* ime);
    void onSoftInputHidden(Window* ime);
    void bringToFront(Window*w);
    void processEvent(InputEvent&e);
    /* Install/clear the pre-dispatch input observer (recording seam, see
     * InputEventObserver above). Pass nullptr to remove. */
    static void setInputEventObserver(InputEventObserver observer);
private:
    static InputEventObserver sInputEventObserver;
    /** PhoneWindowManager.interceptKeyBeforeQueueing: system keys consumed
     *  by policy before any window sees them. True = consumed (drop). */
    bool interceptKeyBeforeQueueing(KeyEvent& event);
public:
    int enumWindows(WNDENUMPROC cbk);
    int getWindows(std::vector<Window*>&);
    int getVisibleWindows(std::vector<Window*>&);
    Window*getActiveWindow()const;
    /* The top-most APPLICATION window (the stack may carry system-layer
     * windows above it — IME, toasts, system alerts — which can hold input
     * focus without being the top application window). Null when none. */
    Window*getActiveApplicationWindow();
    /* AOSP WindowManagerService's focused window: the window key input goes
     * to. mActiveWindow is "last added/touched"; a system-layer window being
     * active (an open IME) does not take the application's input focus —
     * fall through to the active application window, as AOSP keeps the app
     * window focused while the IME is up. */
    Window*getFocusedWindow();

    /* AccessibilityInteractionController.setAccessibilityFetchFlags
     * (android-36 :973): the ViewRootImpl side writes the client's fetch
     * flags into the fetched root's AttachInfo before nodes materialize —
     * FLAG_REPORT_VIEW_IDS / FLAG_INCLUDE_NOT_IMPORTANT_VIEWS gate per-node
     * reporting in View.onInitializeAccessibilityNodeInfo. In-process note:
     * nodes are created lazily while the client walks the tree, so there is
     * no reset-on-reply point like AOSP's resetAccessibilityFetchFlags();
     * the flags stay set for this single trusted in-process client. */
    void setAccessibilityFetchFlags(Window* window, int flags);
protected:
    virtual void onKeyEvent(KeyEvent&key);
    virtual void onMotion(MotionEvent&event);
    DISALLOW_COPY_AND_ASSIGN(WindowManager);
};

}  // namespace cdroid

#endif  // __CDROID_WINDOWMANAGER_H__
