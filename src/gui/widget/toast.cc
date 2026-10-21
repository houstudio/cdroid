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
#include <widget/internal_R.h>
#include <core/app.h>
#include <core/windowmanager.h>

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
    mX = mY  = 0;
    mGravity = Gravity::NO_GRAVITY;
    mWindow  = nullptr;
    mVerticalMargin = 0;
    mHorizontalMargin = 0;
    // Uninitialized members were process-fatal: a bare-new Toast ran
    // show()'s dynamic_cast on a garbage mNextView pointer (ASAN-pinned by
    // cdroidmaster-2c; suite-order SEGV, lucky when run alone).
    mNextView = nullptr;
    mDuration = 0;
}
Toast::~Toast(){
    // An owned (makeText-inflated) view dies with the toast — the shown
    // window detached it without deleting (the 6026B per-shown-toast leak).
    if (mOwnsNextView) delete mNextView;
}


void Toast::show(){
    // AOSP throws on a toast with no view and re-schedules on a re-show; the
    // no-GC analog: no-op a re-show (a second ToastWindow would double-own
    // mToast — both ~ToastWindow delete it) and refuse a viewless show instead
    // of dereferencing null.
    if (mWindow != nullptr) {
        LOGW("Toast::show: already showing; ignoring re-show");
        return;
    }
    /* AOSP show(): RuntimeException when neither text nor view was set. */
    if (mNextView == nullptr) {
        throw std::runtime_error("Toast: you must either set a text or a view before showing");
    }
    /* AOSP TN wraps ANY view; the port's window path needs a ViewGroup root
     * - a bare View is the AccessViewWhenCustomToast divergence (deferred,
     * see the red-stock ledger). */
    ViewGroup* frame = dynamic_cast<ViewGroup*>(mNextView);
    if (frame == nullptr) {
        throw std::runtime_error("Toast::show: custom view must be a ViewGroup root (port seam)");
    }
    MarginLayoutParams*lp=(MarginLayoutParams*)frame->getLayoutParams();
    const int horzMargin = lp->leftMargin+ lp->rightMargin;
    const int vertMargin = lp->topMargin + lp->bottomMargin;
    Point pt;
    WindowManager::getInstance().getDefaultDisplay().getSize(pt);
    LOGD("size=%dx%d margin=%d,%d",pt.x,pt.y,horzMargin,vertMargin);
    int widthSpec  = MeasureSpec::makeMeasureSpec(pt.x-horzMargin,MeasureSpec::EXACTLY);
    int heightSpec = MeasureSpec::makeMeasureSpec(pt.y-vertMargin,MeasureSpec::AT_MOST);
    LOGD("spec=%x/%x lpsize=%d/%d",widthSpec,heightSpec,lp->width,lp->height);
    widthSpec  = frame->getChildMeasureSpec(widthSpec ,0,lp->width);
    heightSpec = frame->getChildMeasureSpec(heightSpec,0,lp->height);
    frame->measure(widthSpec,heightSpec);
    LOGD("size=%dx%d window=%p duration=%d",frame->getMeasuredWidth(),frame->getMeasuredHeight(),mDuration);
    Rect outRect;
    Rect displayRect = Rect::MakeWH(pt.x,pt.y);
    Gravity::apply(mGravity,frame->getMeasuredWidth(),frame->getMeasuredHeight(),displayRect,outRect);
    ToastWindow*w = new ToastWindow(this,outRect.left+mX,outRect.top+mY,
            frame->getMeasuredWidth(),frame->getMeasuredHeight(),mDuration);
    mWindow = w;
    mWindow->addView(mNextView);
    mWindow->requestLayout();
}

void Toast::cancel(){
    if(mWindow)
        mWindow->close();
    mWindow = nullptr;
}

Toast& Toast::setView(View*view){
    /* Ownership splits by state:
     *  - NOT SHOWING: an owned (makeText) view is ours to free; a caller
     *    view is BORROWED — same-pointer re-set keeps the owned flag.
     *  - SHOWING: the window OWNS the current view (its teardown deletes
     *    the tree) — freeing here would double-free at close; the flag
     *    drops and the shown view's lifetime is the window's (review d5
     *    M2: the old "caller owns" comment was wrong for the shown path).
     *  The leak this model fixes is the NEVER-SHOWN path — a shown toast's
     *  view always died with its window. */
    if (mWindow == nullptr) {
        if (mOwnsNextView && mNextView != nullptr && mNextView != view) {
            delete mNextView;
        }
        mOwnsNextView = (mOwnsNextView && mNextView == view) || false;
    } else {
        mOwnsNextView = false;   // the shown view is the window's now
    }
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

Toast& Toast::setMargin(int horizontalMargin,int verticalMargin){
    mHorizontalMargin = horizontalMargin;
    mVerticalMargin = verticalMargin;
    return *this;
}

int  Toast::getHorizontalMargin()const{
    return mHorizontalMargin;
}

int  Toast::getVerticalMargin()const{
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
    Toast* result = new Toast(context);
    LayoutInflater*inflater=LayoutInflater::from(result->mContext);
    View*v = inflater->inflate(cdroid::internal::R::layout::transient_notification,nullptr);
    TextView*tv = (TextView*)v->findViewById(R::id::message);
    tv->setText(text);
    result->mNextView = v;
    result->mOwnsNextView = true;   // we inflated it — ~Toast frees it
    result->mDuration = duration;
    return result;
}

/* Toast.java:529-531 -- setText(@StringRes int) */
Toast& Toast::setText(int resId){
    return setText(mContext->getString(resId));
}

/* Toast.java:520-522 -- makeText(context, resId, duration) */
Toast*Toast::makeText(Context*context,int resId,int duration){
    if (context == nullptr) {
        throw std::invalid_argument("Toast::makeText: null context (AOSP NPE)");
    }
    return makeText(context, context->getString(resId), duration);
}

Toast& Toast::setText(const std::string&text){
    /* AOSP Toast.setText: RuntimeException "This Toast was not created via
     * Toast.makeText()" when the view has no R.id.message child. */
    if (mNextView == nullptr
            || mNextView->findViewById(R::id::message) == nullptr) {
        throw std::runtime_error("This Toast was not created via Toast.makeText()");
    }
    TextView* tv = (TextView*)mNextView->findViewById(R::id::message);
    tv->setText(text);
    return *this;
}

}

