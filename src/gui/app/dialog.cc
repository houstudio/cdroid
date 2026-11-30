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
#include <app/dialog.h>
#include <core/windowmanager.h>
#include <core/looper.h>
#include <core/messagequeue.h>
#include <view/gravity.h>
#include <content/contextthemewrapper.h>
#include <core/cdroidefs.h>   // CDROID_PUBLIC_API (internal_R.h is this TU's first cdroid header)
#include <widget/internal_R.h>
namespace cdroid{
using namespace cdroid::internal;

Dialog::Dialog(Context*context):Dialog(context,0,true){
}

// AOSP Dialog(Context, int themeResId, boolean createContextThemeWrapper):
// themeResId == 0 resolves ?attr/dialogTheme from the caller's theme, then the
// context is wrapped in a ContextThemeWrapper (owned by this Dialog). The
// window inflates with the themed context (AOSP new PhoneWindow(mContext)).
Dialog::Dialog(Context* context,int themeResId,bool createContextThemeWrapper){
    if (createContextThemeWrapper) {
        if (themeResId == 0) {
            TypedValue outValue;
            context->getTheme().resolveAttribute(R::attr::dialogTheme, &outValue, true);
            themeResId = outValue.resourceId;
        }
        mContext = new ContextThemeWrapper(context, themeResId);
        mOwnsContext = true;
    } else {
        mContext = context;
        mOwnsContext = false;
    }
    mCreated = false;
    mShowing = false;
    mCancelable = true;
    mWindow = new Window(mContext, 0, 0, 640, 320);
    // AOSP: the dialog's PhoneWindow is NOT attached to WMS until show()
    // (WindowManager.addView in Dialog.show). CDROID windows self-register in
    // the ctor, so park this one INVISIBLE until show(): compose, input
    // hit-testing and visible-region occlusion all skip non-VISIBLE windows.
    // Otherwise a created-but-unshown dialog (Builder.create() held for later)
    // sits in the stack as a live occluder swallowing input and compositing
    // its blank frame over the host.
    mWindow->setVisibility(View::INVISIBLE);
    // AOSP Dialog ctor: mWindow.setCallback(this) — the Dialog receives the
    // window's input dispatch + lifecycle through the Window.Callback seam
    // (cleared in dismissDialog: the window teardown is posted and may outlive
    // the Dialog).
    mWindow->setCallback(this);
}

Dialog::~Dialog(){
    if(mWindow){
        /* Full close (not bare removeWindow): the old path only unlisted the
         * window — the posted delete lambda never ran, leaking the whole
         * Window object with its view tree (weardemos case 9 residual: the
         * two AlertDialog windows per round that removeWindow'd but never
         * destructed). close() does removeWindow + lifecycle + posted delete. */
        mWindow->close();
    } else if (mDismissedWindow && Looper::getMainLooper()->getQueue()->isQuitting()) {
        // Dismissed earlier: the window's teardown was handed to close()'s exit
        // animation + posted deletes. At quit those posts are dropped by the
        // dying looper, so the shell stays alive but the tree may never be
        // detached — remove it here (idempotent, membership-checked). Runtime
        // never consults the stash: the post may have freed the window and the
        // address reused by an unrelated one.
        WindowManager::getInstance().removeWindow(mDismissedWindow);
    }
    if(mOwnsContext){
        delete mContext;
    }
}

Context*Dialog::getContext()const{
    return mContext;
}

bool Dialog::isShowing()const{
    return mShowing;
}

void Dialog::create(){
    if(!mCreated)dispatchOnCreate(nullptr);
}

void Dialog::show(){
    if(mShowing){
        // AOSP Dialog.show on a shown dialog: it may be hidden (hide()) — make
        // the window visible again and nothing else.
        if (mWindow != nullptr) mWindow->setVisibility(View::VISIBLE);
        return;
    }
    /* The window was torn down by an external path (Dialog::
       onDetachedFromWindow dropped mWindow — zombie sweep, WM sweep).
       CDROID deletes the Window object on close, so there is no decor to
       re-add: AOSP's Dialog.show-after-dismiss re-adds the decor through
       the WindowManager, but here the object is gone and the two
       mWindow->getChildAt(0) reads below would dereference nullptr.
       Cannot re-show; the caller must create a new Dialog. */
    if (mWindow == nullptr) {
        LOGE("Dialog::show: window already torn down; dialog cannot be re-shown");
        return;
    }
    mCanceled = false;
    if(!mCreated) dispatchOnCreate(nullptr);
    onStart();

    ViewGroup*frm=(ViewGroup*)mWindow->getChildAt(0);
    MarginLayoutParams*lp=(MarginLayoutParams*)frm->getLayoutParams();
    const int horzMargin = lp->leftMargin+ lp->rightMargin;
    const int vertMargin = lp->topMargin + lp->bottomMargin;
    Point pt;
    /* AOSP ViewRootImpl.measureHierarchy measures against the window's
     * containing frame (display minus system decor) — never the raw display.
     * Unregistered content frame = full display = the historical behavior. */
    const Rect cf = WindowManager::getInstance().getContentFrame();
    pt.set(cf.width, cf.height);
    LOGD("size=%dx%d margin=%d,%d",pt.x,pt.y,horzMargin,vertMargin);
    /* AOSP floating dialogs measure WRAP_CONTENT on BOTH axes
     * (PhoneWindow.generateLayout: windowIsFloating -> setLayout(
     * WRAP_CONTENT, WRAP_CONTENT)); the full-screen EXACTLY width here
     * stretched every dialog into an edge-to-edge slab - title, list and
     * buttons all rendered on one screen-filling panel with no card
     * boundary (the "everything is the same grey" look). Wrap the width
     * like the height; the min-width clamp below keeps AOSP's
     * windowMinWidthMajor/Minor policy. */
    int heightSpec = MeasureSpec::makeMeasureSpec(pt.y-vertMargin,MeasureSpec::AT_MOST);
    heightSpec = frm->getChildMeasureSpec(heightSpec,0,lp->height);
    /* AOSP ViewRootImpl.measureHierarchy: a WRAP_CONTENT window never gets
     * measured at the full screen width first. The decor is first tried at
     * a narrow base size (config_prefDialogWidth, 320dp) so large screens
     * do not stretch a one-line dialog edge to edge; while the decor reports
     * MEASURED_STATE_TOO_SMALL the size is bumped to the midpoint of base
     * and desired, and only a still-too-small result falls back to the full
     * desired width. This is what keeps AOSP dialogs as narrow cards even
     * for long lists (rows wrap inside the card instead of sizing it). */
    const int desiredWidth = pt.x - horzMargin;
    const int baseSize = (int) mContext->getResources()
        .getDimensionPixelSize(internal::R::dimen::config_prefDialogWidth);
    bool goodMeasure = false;
    int measuredWidth = 0;
    const auto tryWidth = [&](int available) {
        const int ws = frm->getChildMeasureSpec(
            MeasureSpec::makeMeasureSpec(available, MeasureSpec::AT_MOST), 0, lp->width);
        frm->measure(ws, heightSpec);
        measuredWidth = frm->getMeasuredWidth();
    };
    if (baseSize != 0 && desiredWidth > baseSize) {
        tryWidth(baseSize);
        if ((frm->getMeasuredWidthAndState() & View::MEASURED_STATE_TOO_SMALL) == 0) {
            goodMeasure = true;
        } else {
            tryWidth((baseSize + desiredWidth) / 2);
            if ((frm->getMeasuredWidthAndState() & View::MEASURED_STATE_TOO_SMALL) == 0) {
                goodMeasure = true;
            }
        }
    }
    if (!goodMeasure) tryWidth(desiredWidth);

    // AOSP: Dialog never places its own window. ViewRootImpl hands WMS the
    // measured wrap-content size via WindowManager.LayoutParams and WMS's
    // applyGravityAndUpdateFrame places the frame — Gravity::apply with the
    // default gravity (NO_GRAVITY, the LayoutParams default) centers each axis,
    // which is what centers dialogs on Android. gravity is NOT touched here:
    // hosts may stamp window attributes before show (AOSP Dialog.show never
    // writes gravity either).
    WindowManager::LayoutParams& attrs = mWindow->getAttributes();
    /* The themed windowBackground insets the decor content (the traversal
     * lays the panel at its padding — a 16px themed dialog background on a
     * 206px window leaves 174px for title+list+buttons, squeezing the list
     * to ~1.x rows). AOSP ViewRootImpl sizes a wrap-content window INCLUDING
     * the decor background padding; the manual measure here must do the
     * same or the window is short by 2x the padding. */
    /* AOSP WindowLayout: a wrap-content window's width is floored by the
     * themed minimum (windowMinWidthMajor when width runs along the screen's
     * major axis, windowMinWidthMinor otherwise; the fraction base is the
     * screen's short side). Without it a list dialog collapses to its widest
     * row; with it, phone-portrait dialogs stay ~95% and wide screens get
     * the centered 65%-of-short-side card. */
    {
        static const uint32_t attrs[] = { R::attr::windowMinWidthMajor,
                                          R::attr::windowMinWidthMinor, 0 };
        auto ta = mContext->getTheme().obtainStyledAttributes(attrs);
        const int shortSide = std::min(pt.x, pt.y);
        const float frac = ta ? ta->getFraction(pt.x >= pt.y ? 0u : 1u,
                                                shortSide, shortSide, 0.f) : 0.f;
        const int minWidth = (int)frac - horzMargin;
        if (frm->getMeasuredWidth() < minWidth) {
            const int ws = MeasureSpec::makeMeasureSpec(minWidth, MeasureSpec::EXACTLY);
            frm->measure(ws, heightSpec);
        }
    }
    int bgPadH = 0, bgPadV = 0;
    Rect bgPad;
    if (mWindow->getBackground() != nullptr && mWindow->getBackground()->getPadding(bgPad)) {
        /* Drawable::getPadding's Rect convention: the right/bottom insets are
         * stored in the .width/.height slots (View::resolvePadding reads
         * padding.width as the AOSP padding.right) — .right() would be
         * left+width and double-count the left inset. */
        bgPadH = bgPad.left + bgPad.width;
        bgPadV = bgPad.top + bgPad.height;
    }
    attrs.width  = frm->getMeasuredWidth()  + horzMargin + bgPadH;
    attrs.height = frm->getMeasuredHeight() + vertMargin + bgPadV;
    WindowManager::getInstance().relayoutWindow(mWindow);

    LOGD("size=%dx%d %d,%d",frm->getMeasuredWidth(),frm->getMeasuredHeight(),mWindow->getWidth(),mWindow->getHeight());
    frm->layout(lp->leftMargin,lp->topMargin,mWindow->getWidth()-horzMargin, mWindow->getHeight()-vertMargin);
    // AOSP Dialog.show's WindowManager.addView attaches the window VISIBLE.
    // The ctor parked it INVISIBLE (see there); the re-show branch above
    // restores visibility too — this is the first-show counterpart.
    mWindow->setVisibility(View::VISIBLE);
    mShowing = true;
}

void Dialog::hide(){
    // AOSP Dialog.hide: mDecor.setVisibility(View.INVISIBLE) — the window stays
    // alive, state retained, cheap re-show via show(). Window-level INVISIBLE
    // routes hideWindow (drops the frame from the compositor and repaints what
    // was under it); nothing is torn down.
    if (mWindow != nullptr && mWindow->getVisibility() == View::VISIBLE) {
        mWindow->setVisibility(View::INVISIBLE);
    }
}

void Dialog::dismiss(){
    // Guard against re-entrant dismiss (mirrors Android Dialog.dismiss: a dismissed dialog
    // no-ops). Without this, onDismiss -> (callback) -> dismiss -> onDismiss recurses
    // (e.g. MenuDialogHelper.onDismiss -> presenter.onCloseMenu -> MenuDialogHelper.onCloseMenu
    // -> dismiss). dismissDialog() sets mShowing=false before firing onDismiss.
    if (!mShowing) return;
    dismissDialog();
}

void Dialog::onDetachedFromWindow(){
    /* Called from Window::dispatchDetachedFromWindow (the DecorView ->
     * getCallback().onDetachedFromWindow() seam) while the window object is
     * still alive, right before its posted delete frees it. The teardown was
     * initiated elsewhere (App::performLaunch zombie cleanup, WindowManager
     * sweep); take the same detach dismissDialog() takes so no later Dialog
     * path dereferences the dying Window. The weardemos 7.8h SIGSEGV (RIP=0,
     * virtual call through a tcache-poisoned vptr) was exactly this: the
     * zombie cleanup freed the AlertDialog's Window, and the page teardown's
     * ~Dialog -> mWindow->close() ran finishClose on the corpse, posting one
     * more delete lambda that jumped through the freed vtable. */
    mDismissedWindow = mWindow; // keep the arbitration handle (see dialog.h)
    mWindow = nullptr;          // idempotent: same contract as dismissDialog()
}

void Dialog::dismissDialog(){
    onStop();
    mShowing = false;
    if(mOnDismissListener){
        mOnDismissListener(*this);
    }
    if(mWindow){
        mWindow->setCallback(nullptr);  // drop the `this` back-pointer before the posted teardown
        // NO setVisibility(INVISIBLE) here: Window::close gates the themed ghost
        // exit on getVisibility()==VISIBLE, and INVISIBLE would additionally route
        // onVisibilityChanged->hideWindow, erasing the frame at once — the dialog
        // would vanish with a hard cut every time despite the theme's
        // Animation.Dialog exit (AOSP dismiss goes WMS remove + exit animation).
        // close() tears the view tree down synchronously and hands the pixels to
        // the compositor ghost; nothing lingers that INVISIBLE used to hide.
        mWindow->close();          // proper window lifecycle cleanup (posts remove + onDestroy)
        mDismissedWindow = mWindow; // keep the arbitration handle (see dialog.h)
        mWindow = nullptr;         // idempotent: prevent double-close crash on re-entry
    }
}

void Dialog::dispatchOnCreate(void*buddle){
    if (!mCreated) {
        onCreate();
        mCreated = true;
    }
}

void Dialog::onCreate(){
}

void Dialog::onStart(){
}

void Dialog::onStop(){
}

void Dialog::setCancelable(bool flag){
    mCancelable = flag;
    //updateWindowForCancelable();
}

void Dialog::setCanceledOnTouchOutside(bool cancel) {
    // AOSP Dialog.setCanceledOnTouchOutside (Dialog.java:1338-1344).
    if (cancel && !mCancelable) {
        mCancelable = true;
    }
    if (mWindow == nullptr) return;
    mWindow->setCloseOnTouchOutside(cancel);
    /* AOSP Dialog.setCanceledOnTouchOutside touches no window FLAGS (Dialog.java:
       1273-1278 -> Window.setCloseOnTouchOutside only stores the field). The dialog
       window is touch-modal by default, so an out-of-frame tap is delivered to it as
       the REAL gesture (WindowManager's dispatcher honors modality like
       InputDispatcher.findTouchedWindowAtLocked) and consumed by shouldCloseOnTouch's
       UP-out-of-bounds clause. The stage-1 substitute that raised
       FLAG_WATCH_OUTSIDE_TOUCH on dialogs — for the old topmost-hit-only dispatch —
       is retired with it. */
}

bool Dialog::onTouchEvent(MotionEvent& event) {
    // AOSP Dialog.onTouchEvent (Dialog.java:802-807).
    if (mCancelable && mShowing && mWindow
            && mWindow->shouldCloseOnTouch(mContext, event)) {
        cancel();
        return true;
    }
    return false;
}

void Dialog::cancel(){
    if (!mCanceled && mOnCancelListener) {
        mCanceled = true;
        // Obtain a new message so this dialog can be re-used
        //Message.obtain(mCancelMessage).sendToTarget();
        mOnCancelListener(*this);
    }
    dismiss();
}

void Dialog::setOnCancelListener(OnCancelListener listener){
    mOnCancelListener = listener;
}

void Dialog::setOnDismissListener(OnDismissListener listener){
    mOnDismissListener = listener;
}

void Dialog::setOnShowListener(OnShowListener listener){
    mOnShowListener = listener;
}

void Dialog::setOnKeyListener(OnKeyListener listener){
    mOnKeyListener = listener;
}

Window* Dialog::getWindow()const{
    return mWindow;
}

View* Dialog::getCurrentFocus(){
    return nullptr;
}

View* Dialog::findViewById(int id){
    return mWindow->findViewById(id);
}

void Dialog::setContentView(int layoutResId){
    View*v=LayoutInflater::from(mContext)->inflate(layoutResId,nullptr,false);
    mWindow->addView(v);
}

void Dialog::setContentView(View*view){
    mWindow->addView(view);
}

void Dialog::addContentView(View* view,ViewGroup::LayoutParams* params){
    mWindow->addView(view);
}

void Dialog::setTitle(const std::u16string&title){
    mWindow->setText(title);
}

void Dialog::setTitle(const std::string&title){
    mWindow->setText(title);   // boundary conversion inside Window
}

/* Dialog.java:635-637 -- setTitle(@StringRes int) */
void Dialog::setTitle(int titleId){
    setTitle(mContext->getText(titleId));   // u16 door
}

bool Dialog::onKeyDown(int keyCode,KeyEvent& event){
    // AOSP Dialog.onKeyDown (Dialog.java:1163-1169): track BACK so the UP side
    // can cancel. Without startTracking, onKeyUp's isTracking() is always false
    // and BACK-to-cancel never fires. ESC additionally stands in for BACK on
    // desktop keylayouts (same x64 convenience Window::onKeyDown carries — no
    // key produces KEYCODE_BACK there).
    if (keyCode == KeyEvent::KEYCODE_BACK || keyCode == KeyEvent::KEYCODE_ESCAPE) {
        event.startTracking();
        return true;
    }
    return false;
}

bool Dialog::onKeyLongPress(int keyCode,KeyEvent& event){
    return false;
}

bool Dialog::onKeyUp(int keyCode,KeyEvent& event){
    // ESC pairs with the DOWN-side tracking above (desktop BACK stand-in).
    if ((keyCode == KeyEvent::KEYCODE_BACK || keyCode == KeyEvent::KEYCODE_ESCAPE)
            && event.isTracking() && !event.isCanceled()) {
        onBackPressed();
        return true;
    }
    return false;
}

bool Dialog::onKeyMultiple(int keyCode, int repeatCount,KeyEvent& event){
    return false;
}

void Dialog::onBackPressed(){
    if (mCancelable) {
        cancel();
    }
}

/*================ WindowCallback graft (AOSP Dialog.java:832-1005) ================*/

bool Dialog::dispatchKeyEvent(KeyEvent& event){
    // AOSP Dialog.dispatchKeyEvent (Dialog.java:832-841). The onKeyListener is
    // CDROID's void-flavored DialogInterface event (AOSP's returns boolean and
    // can consume) — notify-only here, no consumption branch (recorded
    // deviation; the listener still observes every key first).
    if (mOnKeyListener) {
        mOnKeyListener(*this, event.getKeyCode(), event);
    }
    if (mWindow->superDispatchKeyEvent(event)) {
        return true;
    }
    return event.dispatch(this, mWindow->getKeyDispatcherState(), this);
}

bool Dialog::dispatchKeyShortcutEvent(KeyEvent& event){
    // AOSP Dialog.dispatchKeyShortcutEvent (Dialog.java:851-857).
    if (mWindow->superDispatchKeyShortcutEvent(event)) {
        return true;
    }
    return onKeyShortcut(event.getKeyCode(), event);
}

bool Dialog::dispatchTouchEvent(MotionEvent& event){
    // AOSP Dialog.dispatchTouchEvent (Dialog.java:871-875): the decor tree
    // first, the Dialog's own onTouchEvent (outside-touch cancel) last.
    if (mWindow->superDispatchTouchEvent(event)) {
        return true;
    }
    return onTouchEvent(event);
}

bool Dialog::dispatchTrackballEvent(MotionEvent& event){
    // AOSP Dialog.dispatchTrackballEvent (Dialog.java:889-893); CDROID has no
    // trackball source, so the super pass is the whole story in practice.
    if (mWindow->superDispatchTrackballEvent(event)) {
        return true;
    }
    return onTrackballEvent(event);
}

bool Dialog::dispatchGenericMotionEvent(MotionEvent& event){
    // AOSP Dialog.dispatchGenericMotionEvent (Dialog.java:907-911).
    if (mWindow->superDispatchGenericMotionEvent(event)) {
        return true;
    }
    return onGenericMotionEvent(event);
}

bool Dialog::dispatchPopulateAccessibilityEvent(AccessibilityEvent& event){
    // AOSP Dialog.dispatchPopulateAccessibilityEvent (Dialog.java:918-921)
    // stamps the concrete class name; CDROID's AccessibilityEvent has no
    // className field yet — shape only.
    (void)event;
    return false;
}

View* Dialog::onCreatePanelView(int featureId){
    // AOSP Dialog.onCreatePanelView (Dialog.java:931-933).
    (void)featureId;
    return nullptr;
}

bool Dialog::onCreatePanelMenu(int featureId, Menu& menu){
    // AOSP Dialog.onCreatePanelMenu (Dialog.java:939-945).
    if (featureId == Window::FEATURE_OPTIONS_PANEL) {
        return onCreateOptionsMenu(menu);
    }
    return false;
}

bool Dialog::onPreparePanel(int featureId, View* view, Menu& menu){
    // AOSP Dialog.onPreparePanel (Dialog.java:951-957).
    if (featureId == Window::FEATURE_OPTIONS_PANEL) {
        return onPrepareOptionsMenu(menu) && menu.hasVisibleItems();
    }
    return true;
}

bool Dialog::onMenuOpened(int featureId, Menu& menu){
    // AOSP Dialog.onMenuOpened (Dialog.java:962-967) also notifies an
    // ActionBar; dialogs carry none.
    (void)featureId; (void)menu;
    return true;
}

bool Dialog::onMenuItemSelected(int featureId, MenuItem& item){
    // AOSP Dialog.onMenuItemSelected (Dialog.java:973-976).
    (void)featureId; (void)item;
    return false;
}

void Dialog::onPanelClosed(int featureId, Menu& menu){
    // AOSP Dialog.onPanelClosed (Dialog.java:981-986) — ActionBar visibility
    // only; nothing to do without one.
    (void)featureId; (void)menu;
}

void Dialog::onWindowDismissed(bool finishTask, bool suppressWindowTransition){
    // AOSP Dialog.onWindowDismissed (Dialog.java:818-820).
    (void)finishTask; (void)suppressWindowTransition;
    dismiss();
}

bool Dialog::onKeyShortcut(int keyCode, KeyEvent& event){
    // AOSP Dialog.onKeyShortcut (Dialog.java:1049-1051).
    (void)keyCode; (void)event;
    return false;
}

bool Dialog::onTrackballEvent(MotionEvent& event){
    // AOSP Dialog.onTrackballEvent (Dialog.java:1106-1108).
    (void)event;
    return false;
}

bool Dialog::onGenericMotionEvent(MotionEvent& event){
    // AOSP Dialog.onGenericMotionEvent (Dialog.java:1113-1115).
    (void)event;
    return false;
}

bool Dialog::onCreateOptionsMenu(Menu& menu){
    // AOSP Dialog.onCreateOptionsMenu (Dialog.java:991-996).
    (void)menu;
    return true;
}

bool Dialog::onPrepareOptionsMenu(Menu& menu){
    // AOSP Dialog.onPrepareOptionsMenu (Dialog.java:1001-1006).
    (void)menu;
    return true;
}

}//endof namespace
