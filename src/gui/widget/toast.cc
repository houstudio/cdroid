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
#include <widget/toast.h>
#include <widget/textview.h>
#include <core/cdroidefs.h>   // CDROID_PUBLIC_API (internal_R.h is this TU's first cdroid header)
#include <widget/internal_R.h>
#include <core/app.h>
#include <core/windowmanager.h>
#include <view/accessibility/accessibilitymanager.h>
#include <view/accessibility/accessibilityevent.h>
#include <algorithm>   // std::find (removeCallback's List.remove)

namespace cdroid{
using namespace cdroid::internal;

class ToastWindow:public Window{
private:
    Runnable mTimer;
    Toast* mToast;
public:
    ToastWindow(Toast*t,int x,int y,int w,int h,int duration);
    ~ToastWindow();
};

ToastWindow::ToastWindow(Toast*toast,int x,int y,int w,int h,int duration)
    // Bare-window flavor: AOSP toasts are transparent overlay windows that
    // draw their own backdrop (transient_notification's plate) — no themed
    // windowBackground (the app/theme background would give the toast a solid
    // opaque rectangle). The toast's motion comes from Animation_Toast below.
    :Window(&App::getInstance(), x, y, w, h, Window::TYPE_TOAST,
            /*themeWindowAnimations=*/false){
    mToast = toast;
    // AOSP Toast.TN window params carry TYPE_TOAST + FLAG_NOT_FOCUSABLE: a toast must
    // never take window focus — a focusable toast over an editor collapses
    // the IME and freezes the caret the moment it appears (the WM's focus
    // transfer skips non-focusable windows, AOSP WMS rule). TYPE_TOAST (system
    // layer) makes the WM rule hold at addWindow time — the base ctor already
    // registered the window before this body could set any flag (review 1004).
    setFlags(WindowManager::LayoutParams::FLAG_NOT_FOCUSABLE,
             WindowManager::LayoutParams::FLAG_NOT_FOCUSABLE);
    // AOSP Toast.TN: params.windowAnimations = R.style.Animation_Toast — the
    // toast_enter/toast_exit fades ship in the framework pak. The geometric
    // ctor deliberately loads no theme dressing, so wire the style explicitly:
    // the enter fade rides the compose-time alpha path, the timeout close()
    // plays the themed ghost-exit fade.
    setWindowAnimations((int)internal::R::style::Animation_Toast);
    // AOSP Toast.TN.handleShow: schedule ONE delayed hide for the full
    // duration (postDelayed(mHide, mDuration)). The 100ms-first-hop +
    // 500ms self-reposting poll this replaces woke the looper ~5x/s per
    // toast and delivered close() up to half a second late.
    mTimer = [this](){ close(); };
    postDelayed(mTimer, duration > 0 ? duration : Toast::LENGTH_SHORT);
}

ToastWindow::~ToastWindow(){
    LOGD("Window=%p mToast=%p",this,mToast);
    /* TN.handleHide notifies while the Toast is still whole (AOSP then leaks
     * it to GC); the hidden fan-out must run before the delete below or it
     * would walk a freed callback list. Every close path (duration expiry,
     * cancel, teardown) lands here exactly once. */
    mToast->notifyCallbacks(/*shown=*/false);
    delete mToast;
}

Toast::Toast(Context*context){
    /* AOSP Toast(Context) derefs the context throughout - a null one throws
     * NPE; makeText already threw (the old silent App-fallback made the two
     * paths inconsistent, and hid the CTS null-contract case). */
    if (context == nullptr) {
        throw std::invalid_argument("Toast: null context (AOSP NPE)");
    }
    mContext = context;
    mX = 0;
    /* AOSP Toast(Context, Looper), android-36 Toast.java:178-181:
     *   mTN.mY = R.dimen.toast_y_offset;
     *   mTN.mGravity = R.integer.config_toastDefaultGravity;
     * The phone default (0x51 = CENTER_HORIZONTAL|BOTTOM, framework res
     * config.xml) anchors toasts above the bottom edge; watch overrides to
     * CENTER through the same resource. */
    mY = context->getDimensionPixelSize(R::dimen::toast_y_offset);
    mGravity = context->getInteger(R::integer::config_toastDefaultGravity);
    mWindow  = nullptr;
    mVerticalMargin = 0.0f;
    mHorizontalMargin = 0.0f;
    // Uninitialized members were process-fatal: a bare-new Toast ran
    // show() on a garbage mNextView pointer (ASAN-pinned by cdroidmaster-2c;
    // suite-order SEGV, lucky when run alone).
    mNextView = nullptr;
    mDuration = 0;
    mTextSet = false;
    /* TN's constructor seeds its window params: TYPE_TOAST + the toast
     * window flags (Toast.java:1069-1081 in android-36's TN). The port's
     * ToastWindow re-applies type/flags/animations on itself (they are
     * window ctor concerns there); mParams carries the placement geometry
     * show() computes (gravity/x/y/margins, ToastPresenter.adjustLayoutParams
     * :184-207) and pre-show getWindowParams() for custom toasts. */
    mParams.type = Window::TYPE_TOAST;
    /* The TN window params also carry the non-focusable flag and the themed
     * toast animations (android-36 TN ctor; the ToastWindow ctor applies the
     * same pair to itself — the show()-time copy below must not wipe them). */
    mParams.flags = WindowManager::LayoutParams::FLAG_NOT_FOCUSABLE;
    mParams.windowAnimations = (int)internal::R::style::Animation_Toast;
}
Toast::~Toast(){
    /* AOSP needs no view cleanup here: makeText creates NO view (the text is
     * handed to the system at show, Toast.java:516-526) and a shown custom
     * view belongs to the presenting window for its lifetime (CDROID's
     * ToastWindow deletes the tree on expiry/cancel). A never-shown toast
     * owns nothing. */
}


void Toast::show(){
    // AOSP re-schedules the TN on a re-show; the no-GC analog: no-op a
    // re-show (a second ToastWindow would double-own this Toast — both
    // ~ToastWindow delete it).
    if (mWindow != nullptr) {
        LOGW("Toast::show: already showing; ignoring re-show");
        return;
    }
    /* AOSP show(), android-36 Toast.java:198-204:
     *   checkState(mNextView != null || mText != null,
     *              "You must either set a text or a view"); */
    if (mNextView == nullptr && !mTextSet) {
        throw std::runtime_error("Toast: you must either set a text or a view");
    }
    /* AOSP :227-236: a toast with a view is CUSTOM — the TN window wraps ANY
     * view (mWM.addView(mView, mParams); no ViewGroup requirement). A text
     * toast (:229-231) is rendered by SystemUI (enqueueTextToast) and the
     * Toast object never owns a view — getView() stays null (:285-304).
     * CDROID has no SystemUI: the in-process "system" leg inflates the
     * presenter view here (ToastPresenter.getTextToastView,
     * ToastPresenter.java:55 → R.layout.transient_notification) —
     * presenter-side, never stored in mNextView. */
    View* view = mNextView;
    if (view == nullptr) {
        LayoutInflater*inflater=LayoutInflater::from(mContext);
        view = inflater->inflate(R::layout::transient_notification,nullptr);
        TextView*tv = (TextView*)view->findViewById(R::id::message);
        tv->setText(mText);
    }
    /* ViewRootImpl's wrap-content window sizing: the root measures AT_MOST
     * against the display, the measured size becomes the window size WMS
     * places (the Dialog::show pre-measure pattern). */
    Point pt;
    WindowManager::getInstance().getDefaultDisplay().getSize(pt);
    view->measure(MeasureSpec::makeMeasureSpec(pt.x,MeasureSpec::AT_MOST),
                  MeasureSpec::makeMeasureSpec(pt.y,MeasureSpec::AT_MOST));
    LOGD("size=%dx%d window=%p duration=%d",view->getMeasuredWidth(),
         view->getMeasuredHeight(),mDuration);
    ToastWindow*w = new ToastWindow(this, 0, 0,
            view->getMeasuredWidth(), view->getMeasuredHeight(), mDuration);
    mWindow = w;
    /* ToastPresenter.adjustLayoutParams (ToastPresenter.java:184-207):
     * gravity, x/y offsets and the margins all ride the window's
     * WindowManager.LayoutParams; placement is the window manager's
     * (applyGravityAndUpdateFrame = WindowManager::relayoutWindow). The
     * values are computed into TN's mParams and copied onto the window —
     * AOSP's TN hands ITS params to mWM.addView. */
    mParams.width  = view->getMeasuredWidth();
    mParams.height = view->getMeasuredHeight();
    mParams.gravity = mGravity;
    mParams.x = mX;
    mParams.y = mY;
    mParams.horizontalMargin = mHorizontalMargin;
    mParams.verticalMargin   = mVerticalMargin;
    w->getAttributes() = mParams;
    WindowManager::getInstance().relayoutWindow(w);
    mWindow->addView(view);
    mWindow->requestLayout();
    /* TN.handleShow drives the presenter's announcement once the window is
     * up (ToastPresenter.show → trySendAccessibilityEvent); the port rides
     * the end of show(). */
    trySendAccessibilityEvent(*view);
    /* TN.handleShow → CallbackBinder.onToastShown: the shown fan-out rides
     * the end of show() — the window is up, matching AOSP's post-addView
     * notify point (android-36 fires on the TN handler after mWM.addView). */
    notifyCallbacks(/*shown=*/true);
}

void Toast::trySendAccessibilityEvent(View& view) {
    /* android-36 ToastPresenter.java:307-337. The obtain'd event is pooled:
     * the manager's send pipeline recycles it once handed off (View's
     * obtain-then-drop contract); the only local drop path (accessibility
     * disabled) returns before the obtain. */
    AccessibilityManager& accessibilityManager = AccessibilityManager::getInstance(mContext);
    if (!accessibilityManager.isEnabled()) {
        return;
    }
    AccessibilityEvent* event = AccessibilityEvent::obtain(
            AccessibilityEvent::TYPE_NOTIFICATION_STATE_CHANGED);
    event->setClassName("android.widget.Toast");   // Toast.class.getName()
    event->setPackageName(mContext->getPackageName());
    view.dispatchPopulateAccessibilityEvent(*event);
    accessibilityManager.sendAccessibilityEvent(*event);
}

void Toast::addCallback(const Callback& callback) {
    mCallbacks.push_back(callback);
}

WindowManager::LayoutParams* Toast::getWindowParams() {
    /* android-36 Toast.java:487-497 — with text toasts system-rendered,
     * params exist only for custom toasts (mNextView != null); text toasts
     * report null. */
    return mNextView != nullptr ? &mParams : nullptr;
}

void Toast::removeCallback(const Callback& callback) {
    /* android-36 Toast.java:469-473 — List.remove: the FIRST identity match
     * only. EventSet copies share mID, so the caller's original compares
     * equal to the stored registration it came from. */
    auto it = std::find_if(mCallbacks.begin(), mCallbacks.end(),
            [&callback](const Callback& c) { return c == callback; });
    if (it != mCallbacks.end()) {
        mCallbacks.erase(it);
    }
}

void Toast::notifyCallbacks(bool shown) {
    /* CallbackBinder.onToastShown/onToastHidden (android-36 Toast.java:864-
     * 879): the binder posts a SNAPSHOT fan-out — iterate a copy so a
     * callback that calls add/removeCallback mid-notification cannot
     * invalidate the walk. An unset slot is Java's empty default body. */
    const std::vector<Callback> snapshot = mCallbacks;
    for (const Callback& callback : snapshot) {
        if (shown) {
            if (callback.onToastShown) callback.onToastShown();
        } else {
            if (callback.onToastHidden) callback.onToastHidden();
        }
    }
}

void Toast::cancel(){
    if(mWindow)
        mWindow->close();
    mWindow = nullptr;
}

Toast& Toast::setView(View*view){
    /* AOSP Toast.java:269-279 — a plain field write, no ownership. CDROID
     * mirrors it: makeText inflates nothing (text toasts are system-side),
     * a never-shown custom toast owns nothing, and a SHOWN view belongs to
     * the ToastWindow (its teardown deletes the tree). */
    mNextView = view;
    return *this;
}

View*Toast::getView()const{
    return mNextView;
}

Toast& Toast::setDuration(int duration){
    mDuration = duration;
    return *this;
}

int  Toast::getDuration()const{
    return mDuration;
}

Toast& Toast::setMargin(float horizontalMargin,float verticalMargin){
    /* AOSP setMargin(float, float), android-36 Toast.java:315-346 — margins
     * as fractions of the container, consumed by the window placement
     * (relayoutWindow adds them to the Gravity.apply xAdj/yAdj). */
    mHorizontalMargin = horizontalMargin;
    mVerticalMargin = verticalMargin;
    return *this;
}

float  Toast::getHorizontalMargin()const{
    return mHorizontalMargin;
}

float  Toast::getVerticalMargin()const{
    return mVerticalMargin;
}

Toast& Toast::setGravity(int gravity,int xoffset,int yoffset){
    mGravity =gravity;
    mX = xoffset;
    mY = yoffset;
    return *this;
}

int  Toast::getGravity()const{
    return mGravity;
}

int  Toast::getXOffset()const{
    return mX;
}

int  Toast::getYOffset()const{
    return mY;
}

Toast*Toast::makeText(Context*context,const std::string&text,int duration){
    // AOSP @NonNull context NPE (the ctor falls back to App instead).
    if (context == nullptr) {
        throw std::invalid_argument("Toast::makeText: null context (AOSP NPE)");
    }
    /* AOSP makeText, android-36 Toast.java:516-526: with text toasts
     * rendered in the system (CHANGE_TEXT_TOASTS_IN_THE_SYSTEM), the body is
     * just   result.mText = text; result.mDuration = duration;
     * — NO view exists until the system renders it at show(), so getView()
     * is null post-makeText (:285-304; the CTS assertNull legs). CDROID's
     * system leg inflates the presenter view inside show(). */
    Toast* result = new Toast(context);
    result->mText = TextUtils::utf8_utf16(text);   // boundary conversion
    result->mTextSet = true;
    result->mDuration = duration;
    return result;
}

/* android-36 Toast.java:572-574 -- setText(@StringRes int) */
Toast& Toast::setText(int resId){
    return setText(mContext->getText(resId));   // u16 door
}

/* android-36 Toast.java:563-565 -- makeText(context, resId, duration) */
Toast*Toast::makeText(Context*context,int resId,int duration){
    if (context == nullptr) {
        throw std::invalid_argument("Toast::makeText: null context (AOSP NPE)");
    }
    // u16 door: build straight from the pool text (the std::string makeText
    // would decode it right back).
    Toast* result = new Toast(context);
    result->mText = context->getText(resId);
    result->mTextSet = true;
    result->mDuration = duration;
    return result;
}

Toast& Toast::setText(const std::string&text){
    /* AOSP setText(CharSequence), android-36 Toast.java:580-598: custom
     * toasts reject text (IllegalStateException); text toasts just replace
     * the pending text the system will render. */
    if (mNextView != nullptr) {
        throw std::logic_error("Text provided for custom toast, remove previous "
                "setView() calls if you want a text toast instead.");
    }
    mText = TextUtils::utf8_utf16(text);   // boundary conversion
    mTextSet = true;
    return *this;
}

Toast& Toast::setText(const std::u16string&text){
    if (mNextView != nullptr) {
        throw std::logic_error("Text provided for custom toast, remove previous "
                "setView() calls if you want a text toast instead.");
    }
    mText = text;
    mTextSet = true;
    return *this;
}

}

