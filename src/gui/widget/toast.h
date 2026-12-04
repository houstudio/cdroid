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
#ifndef __TOAST_H__
#define __TOAST_H__
#include <core/cdroidefs.h>
#include <core/callbackbase.h>    // EventSet (Callback's listener base)
#include <core/windowmanager.h>   // WindowManager::LayoutParams (TN.mParams)
#include <view/view.h>
#include <widget/cdwindow.h>
#include <functional>
#include <string>
#include <vector>

namespace cdroid{

class CDROID_PUBLIC_API Toast{
public:
    /* android-36 Toast.java:831-845 — the shown/hidden notification face.
     * Java declares the class abstract but gives BOTH methods empty default
     * bodies; the port keeps overridable no-ops so a subclass may override
     * just one arm. AOSP fires these through the TN's CallbackBinder, which
     * posts a snapshot fan-out on the toast's handler; the port collapses
     * that to an inline call (callbacks must not re-enter the toast). */
    class Callback : public EventSet {
    public:
        std::function<void()> onToastShown;   // empty slot = Java's {} default body
        std::function<void()> onToastHidden;
        Callback() = default;
    };
private:
private:
    /* android.widget.Toast (android-36) fields:
     *  mNextView  :147 — custom toasts only (setView; null for text toasts)
     *  mText      :154 — text toasts (makeText; the system renders them)
     *  gravity/x/y/margins live on the TN and ride the window LayoutParams
     *  at show (ToastPresenter.adjustLayoutParams, ToastPresenter.java:184)
     */
    int mGravity;
    int mX,mY;
    float mHorizontalMargin;
    float mVerticalMargin;
    Window*mWindow;
    std::u16string mText;   // :154 CharSequence mText (u16: pool-native, tv->setText exact at show)
    bool mTextSet = false;  // the AOSP null-vs-"" distinction (show(), :198-204)
    /* :140 List<Callback> mCallbacks — stored COPIES (EventSet identity:
     * a copy compares equal to the registration it came from, so
     * removeCallback(yourOriginal) unregisters). Snapshot-iterated at
     * notify time (the CallbackBinder copy semantics), so a callback may
     * add/remove during a notification. */
    std::vector<Callback> mCallbacks;
    void notifyCallbacks(bool shown);
    /* ToastPresenter.trySendAccessibilityEvent (android-36
     * ToastPresenter.java:307-337): announce the toast to accessibility
     * clients when enabled — TYPE_NOTIFICATION_STATE_CHANGED carrying
     * Toast's class name and the presenting package. */
    void trySendAccessibilityEvent(View& view);
    /* TN.mParams (de-nested): AOSP's Toast.TN owns its window LayoutParams
     * from construction — custom toasts hand them to getWindowParams() BEFORE
     * show; text toasts have no client-side params under
     * CHANGE_TEXT_TOASTS_IN_THE_SYSTEM (getWindowParams returns null). show()
     * copies these onto the ToastWindow it creates. */
    WindowManager::LayoutParams mParams;
    /* AOSP's TN is a nested class of Toast reaching into its private state
     * (the handler posts, the window closes); the port's ToastWindow is the
     * de-nested analog — it fires the hidden fan-out from its teardown. */
    friend class ToastWindow;
protected:
    Context*mContext;
    int mDuration;
    View*mNextView;
public:
    static constexpr int LENGTH_SHORT= 2000;
    static constexpr int LENGTH_LONG = 4000;
public:
    Toast(Context*context);
    void show();
    void cancel();
    ~Toast();
    // Rule of Three: no copy/assign (Window back-pointer; test relies on
    // identity of mNextView across show).
    Toast(const Toast&) = delete;
    Toast& operator=(const Toast&) = delete;
    Toast& setView(View*);
    View*getView()const;
    Toast& setDuration(int duration);
    int getDuration()const;
    Toast& setMargin(float horizontalMargin,float verticalMargin);
    float getHorizontalMargin()const;
    float getVerticalMargin()const;
    Toast& setGravity(int gravity,int xoffset,int yoffset);
    int getGravity()const;
    int getXOffset()const;
    int getYOffset()const;
    Toast& setText(const std::u16string&);
    Toast& setText(const std::string&);   // boundary conversion
    Toast& setText(int resId);
    /* android-36 Toast.java:461-466 — addCallback(@NonNull) throws on null;
     * the port's const-reference contract has no null to throw on (the CTS
     * null leg folds — see the test). :469-473 removeCallback removes the
     * one identity-matching registration (AOSP List.remove semantics). */
    void addCallback(const Callback& callback);
    void removeCallback(const Callback& callback);
    /* android-36 Toast.java:487-497 getWindowParams() @Nullable @hide:
     * under CHANGE_TEXT_TOASTS_IN_THE_SYSTEM — non-null only for CUSTOM
     * toasts (mNextView set), null for text toasts. The port keeps the
     * change-enabled face (text toasts are "system-rendered" in-process). */
    WindowManager::LayoutParams* getWindowParams();
    static Toast*makeText(Context*,const std::string&text,int duration= LENGTH_SHORT);
    static Toast*makeText(Context*,int resId,int duration= LENGTH_SHORT);
};
}//endof namespace

#endif
