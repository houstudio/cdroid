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
#include <core/cdroidefs.h>   // CDROID_PUBLIC_API (internal_R.h is this TU's first cdroid header)
#include <widget/internal_R.h>
#include <widget/listpopupwindow.h>
#include <core/cdroidefs.h>   // CDROID_PUBLIC_API (framework_styleable.h is this TU's first cdroid header)
#include <widget/framework_styleable.h>
#include <widget/linearlayout.h>
#include <cdlog.h>
namespace cdroid{
using namespace cdroid::internal;

ListPopupWindow::ListPopupWindow(Context*ctx)
    :ListPopupWindow(ctx,nullptr){}

ListPopupWindow::ListPopupWindow(Context*context,const AttributeSet*atts)
    :ListPopupWindow(context,atts,R::attr::listPopupWindowStyle,0){
}

ListPopupWindow::ListPopupWindow(Context* context,const AttributeSet* atts, int defStyleAttr)
    :ListPopupWindow(context,atts,defStyleAttr,0){
}

ListPopupWindow::ListPopupWindow(Context* context,const AttributeSet* atts, int defStyleAttr, int defStyleRes){
    mContext = context;
    initPopupWindow();
    // AOSP: resolve dropDownHorizontalOffset/VerticalOffset through the defStyle
    // chain via R.styleable.ListPopupWindow (no more hand-cobbled attr-id array).
    auto ta = context->obtainStyledAttributes(atts, R::styleable::ListPopupWindow, defStyleAttr, defStyleRes);
    if (ta) {
        mDropDownHorizontalOffset = ta->getDimensionPixelOffset(R::styleable::ListPopupWindow_dropDownHorizontalOffset, 0);
        mDropDownVerticalOffset   = ta->getDimensionPixelOffset(R::styleable::ListPopupWindow_dropDownVerticalOffset, 0);
        if (mDropDownVerticalOffset != 0) mDropDownVerticalOffsetSet = true;   // 36:236
    }
    mPopup = new PopupWindow(mContext,atts,defStyleAttr,defStyleRes);
    // AOSP ListPopupWindow ctor (36:241): the dropdown always needs the IME
    // mode up front (PopupWindow's own default is INPUT_METHOD_FROM_FOCUSABLE).
    mPopup->setInputMethodMode(PopupWindow::INPUT_METHOD_NEEDED);
    /* Non-modal dropdowns are satellite windows: CDROID's PopupWindow
     * defaults focusable=true (init), but a focusable application-layer
     * popup STEALS window focus on addWindow — the host editor then gets
     * onWindowFocusChanged(false) and (AOSP-faithful) widgets dismiss
     * their drop-down on focus loss, killing it at birth. AOSP keeps the
     * editor's token focus via the sub-panel windowing; the port's
     * equivalent is unfocusable-until-modal (setModal drives it, next). */
    mPopup->setFocusable(false);
    // The inner dismiss wrapper (ALWAYS installed - with or without an app
    // listener): run this object's post-dismiss member cleanup, then hand
    // control to the app listener (if any). By the time the app listener runs,
    // deleting this ListPopupWindow inside it is safe end to end; see dismiss()
    // for why nothing may follow the inner dismiss when it fired.
    mPopup->setOnDismissListener([this, alive = mAliveFlag](){
        if (!*alive) return;  // this ListPopupWindow died before teardown-complete
        completeDismiss();
        if (mOnDismissListener != nullptr) {
            mOnDismissListener();
        }
    });
    mResizePopupRunnable =[this](){
        if ((mDropDownList != nullptr) && mDropDownList->isAttachedToWindow()
                && (mDropDownList->getCount() > mDropDownList->getChildCount())
                && (mDropDownList->getChildCount() <= mListItemExpandMaximum)) {
            mPopup->setInputMethodMode(PopupWindow::INPUT_METHOD_NOT_NEEDED);
            show();
        }
    };
    LOGD("%p mPopup=%p",this,mPopup);
}

ListPopupWindow::~ListPopupWindow(){
    *mAliveFlag = false;  // the dismiss wrapper must not run on a dead object
    LOGD("%p mPopup=%p",this,mPopup);
    /* Unregister the observer BEFORE deleting it: it was registered on the
     * adapter (setAdapter), and a plain delete leaves the freed observer
     * listed in a still-live adapter's observable — a later
     * notifyDataSetChanged would call into freed memory (AOSP is GC-covered
     * on both sides). OWNERSHIP CONTRACT: the adapter outlives this window
     * — the owner frees it only after the views are gone — or detaches
     * first via the public setAdapter(nullptr), which unregisters while
     * the adapter is provably alive. */
    if (mAdapter != nullptr && mObserver.onChanged) {
        mAdapter->unregisterDataSetObserver(mObserver);
    }
    delete mHandler;
    delete mPopup;
    delete mDropDownListHighlight;
}

void ListPopupWindow::initPopupWindow(){
    mAliveFlag = std::make_shared<bool>(true);
    mOverlapAnchor = 0xFF;
    mDropDownAlwaysVisible  = false;
    mForceIgnoreOutsideTouch= false;
    mListItemExpandMaximum = INT_MAX;
    mDropDownVerticalOffset = 0;
    mDropDownHorizontalOffset = 0;
    mPopup = nullptr;
    // The only member initPopupWindow used to miss — and the one the
    // observer-migration guards read first (setAdapter's unregister check,
    // and the dtor's): an uninitialised mAdapter made every fresh window's
    // first setAdapter branch on garbage (valgrind: conditional jump on
    // uninitialised value at listpopupwindow.cc setAdapter).
    mAdapter = nullptr;
    mObserver = DataSetObserver();
    mPromptView = nullptr;
    mDropDownList = nullptr;
    mDropDownAnchorView = nullptr;
    mDropDownListHighlight = nullptr;
    mDropDownWidth  = LayoutParams::WRAP_CONTENT;
    mDropDownHeight = LayoutParams::WRAP_CONTENT;
    mDropDownGravity= Gravity::NO_GRAVITY;
    mPromptPosition = POSITION_PROMPT_ABOVE;
    mHandler = new Handler();

    mHideSelector = [this](){
        clearListSelection();
    };
    mScrollListener.onScroll = [](AbsListView& view, int firstVisibleItem, int visibleItemCount,int totalItemCount){
    };

    mTouchInterceptor = [this] (View& v, MotionEvent& event){
        const int action = event.getAction();
        const int x = (int) event.getX();
        const int y = (int) event.getY();
        if ((action == MotionEvent::ACTION_DOWN) && mPopup && mPopup->isShowing() &&
            (x >= 0 && x < mPopup->getWidth() && y >= 0 && y < mPopup->getHeight())) {
                mHandler->postDelayed(mResizePopupRunnable, EXPAND_LIST_TIMEOUT);
        } else if (action == MotionEvent::ACTION_UP) {
                mHandler->removeCallbacks(mResizePopupRunnable);
        }
        return false;
    };
}

void ListPopupWindow::setAdapter(Adapter*adapter){
    /* Former PopupDataSetObserver, as value-semantic callbacks: data change
     * re-shows a showing popup (resize), invalidation dismisses it. The
     * unregister uses EventSet identity against the copy stored by the
     * previous adapter. */
    if( mAdapter!=nullptr && static_cast<bool>(mObserver)){
        mAdapter->unregisterDataSetObserver(mObserver);
    }
    mAdapter = adapter;
    if(adapter){
        mObserver = DataSetObserver();
        /* The registered copy outlives this window inside the adapter's
         * EventSet (value semantics — 28ad8dc8d): if the popup dies without
         * unregistering (teardown ordering, or the host freed the data
         * adapter first, where an unregister-forward would itself fault),
         * a later data change fires this stale copy. Guard it with the
         * shared alive flag — same pattern as the dismiss wrapper — so a
         * stale copy is a no-op instead of a use-after-free on `this`. */
        auto alive = mAliveFlag;
        mObserver.onChanged     = [alive, this]{ if(!*alive) return; if(isShowing()) show(); };
        mObserver.onInvalidated = [alive, this]{ if(!*alive) return; dismiss(); };
        adapter->registerDataSetObserver(mObserver);
    } else {
        mObserver = DataSetObserver();
    }
    if(mDropDownList)
        mDropDownList->setAdapter(mAdapter);
}

void ListPopupWindow::setPromptPosition(int position) {
    mPromptPosition = position;
}

int ListPopupWindow::getPromptPosition()const{
    return mPromptPosition;
}

void ListPopupWindow::setModal(bool modal) {
     mModal = modal;
     mPopup->setFocusable(modal);   // AOSP ListPopupWindow.setModal parity (android-36:298-301)
     mPopup->setFocusable(modal);
}

bool ListPopupWindow::isModal()const{
    return mModal;
}

void ListPopupWindow::setForceIgnoreOutsideTouch(bool forceIgnoreOutsideTouch) {
    mForceIgnoreOutsideTouch = forceIgnoreOutsideTouch;
}

void ListPopupWindow::setDropDownAlwaysVisible(bool dropDownAlwaysVisible) {
    mDropDownAlwaysVisible = dropDownAlwaysVisible;
}

bool ListPopupWindow::isDropDownAlwaysVisible()const{
    return mDropDownAlwaysVisible;
}

void ListPopupWindow::setSoftInputMode(int mode) {
    mPopup->setSoftInputMode(mode);
}

int ListPopupWindow::getSoftInputMode() const{
    return mPopup->getSoftInputMode();
}

void ListPopupWindow::setListSelector(Drawable* selector) {
    if(selector!=mDropDownListHighlight){
        delete mDropDownListHighlight;
        mDropDownListHighlight = selector;
    }
}

Drawable* ListPopupWindow::getBackground() {
    return mPopup->getBackground();
}

void ListPopupWindow::setBackgroundDrawable(Drawable* d) {
    mPopup->setBackgroundDrawable(d);
}

void ListPopupWindow::setAnimationStyle(int animationStyle){
    mPopup->setAnimationStyle(animationStyle);
}


int ListPopupWindow::getAnimationStyle() const{
    return mPopup->getAnimationStyle();
}

View* ListPopupWindow::getAnchorView() {
    return mDropDownAnchorView;
}

void ListPopupWindow::setAnchorView(View* anchor) {
    mDropDownAnchorView = anchor;
}


int ListPopupWindow::getHorizontalOffset() const{
    return mDropDownHorizontalOffset;
}


void ListPopupWindow::setHorizontalOffset(int offset) {
    mDropDownHorizontalOffset = offset;
}

int ListPopupWindow::getVerticalOffset() const{
    if (!mDropDownVerticalOffsetSet) return 0;   // 36:460
    return mDropDownVerticalOffset;
}

void ListPopupWindow::setVerticalOffset(int offset) {
    mDropDownVerticalOffset = offset;
    mDropDownVerticalOffsetSet = true;   // 36:474
}

void ListPopupWindow::setEpicenterBounds(Rect bounds) {
    mEpicenterBounds = bounds;
}


void ListPopupWindow::setDropDownGravity(int gravity) {
    mDropDownGravity = gravity;
}

int ListPopupWindow::getWidth() const{
    return mDropDownWidth;
}


void ListPopupWindow::setWidth(int width) {
    mDropDownWidth = width;
}


void ListPopupWindow::setContentWidth(int width) {
    Drawable* popupBackground = mPopup->getBackground();
    if (popupBackground != nullptr) {
        Rect mTempRect;
        popupBackground->getPadding(mTempRect);
        mDropDownWidth = mTempRect.left + mTempRect.right() + width;
    } else {
        setWidth(width);
    }
}

int ListPopupWindow::getHeight() const{
    return mDropDownHeight;
}


void ListPopupWindow::setHeight(int height) {
    if ((height < 0) && (LayoutParams::WRAP_CONTENT != height)
            && (LayoutParams::MATCH_PARENT != height)) {
        throw std::invalid_argument("Invalid height. Must be a positive value, MATCH_PARENT, or WRAP_CONTENT.");
    }
    mDropDownHeight = height;
}

void ListPopupWindow::setWindowLayoutType(int layoutType) {
    mDropDownWindowLayoutType = layoutType;
}


void ListPopupWindow::setOnItemClickListener(const AdapterView::OnItemClickListener& clickListener) {
    mItemClickListener = clickListener;
}


void ListPopupWindow::setOnItemSelectedListener(const AdapterView::OnItemSelectedListener& selectedListener) {
    mItemSelectedListener = selectedListener;
}


void ListPopupWindow::setPromptView( View* prompt) {
    const bool showing = isShowing();
    if (showing) {
        removePromptView();
    }
    mPromptView = prompt;
    if (showing) {
        show();
    }
}

void ListPopupWindow::postShow(){
    mHandler->post(mShowDropDownRunnable);
}

void ListPopupWindow::show() {
    /* Dismiss unregisters our observer (see there); a re-show must observe
     * again for the resize-on-change behavior. */
    if (mAdapter != nullptr && !static_cast<bool>(mObserver)) {
        mObserver.onChanged     = [this]{ if(isShowing()) show(); };
        mObserver.onInvalidated = [this]{ dismiss(); };
        mAdapter->registerDataSetObserver(mObserver);
    }
    const int height = buildDropDown();

     const bool noInputMethod = isInputMethodNotNeeded();
     mPopup->setWindowLayoutType(mDropDownWindowLayoutType);

     if (mPopup->isShowing()) {
         if (!getAnchorView()->isAttachedToWindow()) {
             //Don't update position if the anchor view is detached from window.
             return;
         }
         int widthSpec;
         if (mDropDownWidth == LayoutParams::MATCH_PARENT) {
             // The call to PopupWindow's update method below can accept -1 for any
             // value you do not want to update.
             widthSpec = -1;
         } else if (mDropDownWidth == LayoutParams::WRAP_CONTENT) {
             widthSpec = getAnchorView()->getWidth();
         } else {
             widthSpec = mDropDownWidth;
         }

         int heightSpec;
         if (mDropDownHeight == LayoutParams::MATCH_PARENT) {
             // The call to PopupWindow's update method below can accept -1 for any
             // value you do not want to update.
             heightSpec = noInputMethod ? height : LayoutParams::MATCH_PARENT;
             if (noInputMethod) {
                 mPopup->setWidth(mDropDownWidth == LayoutParams::MATCH_PARENT ? LayoutParams::MATCH_PARENT : 0);
                 mPopup->setHeight(0);
             } else {
                 mPopup->setWidth(mDropDownWidth == LayoutParams::MATCH_PARENT ? LayoutParams::MATCH_PARENT : 0);
                 mPopup->setHeight(LayoutParams::MATCH_PARENT);
             }
         } else if (mDropDownHeight == LayoutParams::WRAP_CONTENT) {
             heightSpec = height;
         } else {
             heightSpec = mDropDownHeight;
         }

         mPopup->setOutsideTouchable(!mForceIgnoreOutsideTouch && !mDropDownAlwaysVisible);

         mPopup->update(getAnchorView(), mDropDownHorizontalOffset, mDropDownVerticalOffset,
             (widthSpec < 0)? -1 : widthSpec, (heightSpec < 0)? -1 : heightSpec);
     } else {
         int widthSpec;
         if (mDropDownWidth == LayoutParams::MATCH_PARENT) {
             widthSpec = LayoutParams::MATCH_PARENT;
         } else {
             if (mDropDownWidth == LayoutParams::WRAP_CONTENT) {
                 widthSpec = getAnchorView()->getWidth();
             } else {
                 widthSpec = mDropDownWidth;
             }
         }

         int heightSpec;
         if (mDropDownHeight == LayoutParams::MATCH_PARENT) {
             heightSpec = LayoutParams::MATCH_PARENT;
         } else {
             if (mDropDownHeight == LayoutParams::WRAP_CONTENT) {
                 heightSpec = height;
             } else {
                 heightSpec = mDropDownHeight;
             }
         }

         mPopup->setWidth(widthSpec);
         mPopup->setHeight(heightSpec);
         //setPopupClipToScreenEnabled(true);

         // use outside touchable to dismiss drop down when touching outside of it, so
         // only set this if the dropdown is not always visible
         mPopup->setOutsideTouchable(!mForceIgnoreOutsideTouch && !mDropDownAlwaysVisible);
         mPopup->setTouchInterceptor(mTouchInterceptor);
         if (mOverlapAnchor!=0xFF){
             mPopup->setOverlapAnchor(mOverlapAnchor);
         }
         mPopup->setEpicenterBounds(mEpicenterBounds);
         mPopup->showAsDropDown(getAnchorView(), mDropDownHorizontalOffset,
                 mDropDownVerticalOffset, mDropDownGravity);
         mDropDownList->setSelection(ListView::INVALID_POSITION);

         if (!mModal || mDropDownList->isInTouchMode()) {
             clearListSelection();
         }
         if (!mModal) {
             mHandler->post(mHideSelector);
         }
     }
}

void ListPopupWindow::dismiss() {
    // AOSP dismiss() is synchronous: mPopup.dismiss() removes the window NOW
    // (any exit animation plays on a compositor ghost), and the inner dismiss
    // fires the wrapper — completeDismiss() (prompt view, content view,
    // drop-down release, resize runnable) then the app listener — before
    // returning. An app listener that DELETES this ListPopupWindow is safe:
    // nothing follows mPopup->dismiss() here. The early drop-down release the
    // deferred-exit world needed (a re-show racing the dying decor) is gone —
    // the decor is already removed by the time the wrapper runs.
    mPopup->dismiss();
    /* The dismissal contract (the borrowed-adapter test's): at
     * teardown-complete everything is still alive, and the host may free a
     * borrowed adapter right after onDismiss — so unregister our observer
     * HERE, not at destruction. show() re-registers on the next open. */
    unregisterPopupObserver();
}

// Drop the borrowed adapter and our pointer to the drop-down list. The list
// VIEW itself is owned by mPopup (setOwnsContentView) and dies with the
// decor's teardown; the adapter is BORROWED (the menu chain's
// ~CascadingMenuInfo owns and frees it after the dismiss cascade) - make the
// list drop it NOW while it is guaranteed alive, or the later decor detach
// (onDetachedFromWindow unregisters the observer) dereferences freed memory.
// Idempotent: dismiss() runs it eagerly, completeDismiss() re-runs it as a
// no-op guard for paths that reach the wrapper first.
void ListPopupWindow::releaseDropDownList() {
    if (mDropDownList != nullptr) {
        mDropDownList->setAdapter(nullptr);
        mDropDownList = nullptr;
    }
}

// Post-dismiss member cleanup, factored out of dismiss() so the wrapper
// listener can run it BEFORE the app-facing listener takes control: an app
// that deletes this ListPopupWindow inside its dismiss listener would
// otherwise leave dismiss() about to touch freed members.
void ListPopupWindow::completeDismiss() {
    removePromptView();
    mPopup->setContentView(nullptr);
    // mDropDownList is owned by mPopup (setOwnsContentView): it is freed when the
    // popup window is torn down, so just drop our pointer here.
    // No-GC discipline BEFORE dropping the pointer: the adapter is BORROWED
    // (the menu chain's ~CascadingMenuInfo owns and frees it after the dismiss
    // cascade) - make the list drop it NOW while it is guaranteed alive. The
    // later decor detach (onDetachedFromWindow unregisters the observer)
    // otherwise dereferences freed memory. This also closes the window where
    // ~CascadingMenuInfo's own discipline missed: it looks the list up via
    // getListView(), which this very function nulls. (In the animated-exit
    // flow the info dtor runs first and drops it there; setAdapter(nullptr)
    // on an already-cleared list is a no-op.)
    releaseDropDownList();
    mHandler->removeCallbacks(mResizePopupRunnable);
}

void ListPopupWindow::setOnDismissListener(const PopupWindow::OnDismissListener& listener) {
     // The app listener is stored here, NOT forwarded to the inner PopupWindow:
     // the wrapper installed by initPopupWindow() runs this object's member
     // cleanup first and hands control to the app only afterwards, so an owner
     // deleting this ListPopupWindow inside the listener is safe end to end
     // (the inner PopupWindow::dismiss fires its listener from a stack copy,
     // and ~ListPopupWindow deleting mPopup mid-notification is covered by the
     // PopupWindow delete-at-any-time teardown).
     mOnDismissListener = listener;
}

void ListPopupWindow::removePromptView() {
    if (mPromptView != nullptr) {
        ViewGroup* parent = mPromptView->getParent();
        parent->removeView(mPromptView);
    }
}

void ListPopupWindow::setInputMethodMode(int mode) {
    mPopup->setInputMethodMode(mode);
}


int ListPopupWindow::getInputMethodMode()const {
    return mPopup->getInputMethodMode();
}

void ListPopupWindow::setSelection(int position) {
    DropDownListView* list = mDropDownList;
    if (isShowing() && (list != nullptr)) {
        list->setListSelectionHidden(false);
        list->setSelection(position);

        if (list->getChoiceMode() != ListView::CHOICE_MODE_NONE) {
            list->setItemChecked(position, true);
        }
    }
}


void ListPopupWindow::clearListSelection() {
    DropDownListView* list = mDropDownList;
    if (list != nullptr) {
        // WARNING: Please read the comment where mListSelectionHidden is declared
        list->setListSelectionHidden(true);
        list->hideSelector();
        list->requestLayout();
    }
}


bool ListPopupWindow::isShowing() const{
    return mPopup->isShowing();
}


bool ListPopupWindow::isInputMethodNotNeeded() const{
    return mPopup->getInputMethodMode() == PopupWindow::INPUT_METHOD_NOT_NEEDED;
}

bool ListPopupWindow::performItemClick(int position) {
    if (isShowing()) {
        if (mItemClickListener != nullptr) {
            DropDownListView* list = mDropDownList;
            View* child = list->getChildAt(position - list->getFirstVisiblePosition());
            ListAdapter* adapter = list->getAdapter();
            mItemClickListener(*list,*child, position, adapter->getItemId(position));
        }
        return true;
    }
    return false;
}


void* ListPopupWindow::getSelectedItem() {
    if (!isShowing()) {
        return nullptr;
    }
    return mDropDownList->getSelectedItem();
}


int ListPopupWindow::getSelectedItemPosition() {
    if (!isShowing()) {
        return ListView::INVALID_POSITION;
    }
    return mDropDownList->getSelectedItemPosition();
}


long ListPopupWindow::getSelectedItemId() {
    if (!isShowing()) {
        return ListView::INVALID_ROW_ID;
    }
    return mDropDownList->getSelectedItemId();
}


View* ListPopupWindow::getSelectedView() {
    if (!isShowing()) {
        return nullptr;
    }
    return mDropDownList->getSelectedView();
}

ListView* ListPopupWindow::getListView() const{
    return mDropDownList;
}

DropDownListView* ListPopupWindow::createDropDownListView(Context* context, bool hijackFocus){
    return new DropDownListView(context, hijackFocus);
}

void ListPopupWindow::setListItemExpandMax(int max){
    mListItemExpandMaximum = max;
}

bool ListPopupWindow::onKeyDown(int keyCode,KeyEvent& event){
    // when the drop down is shown, we drive it directly
    if (isShowing()) {
        // the key events are forwarded to the list in the drop down view
        // note that ListView handles space but we don't want that to happen
        // also if selection is not currently in the drop down, then don't
        // let center or enter presses go there since that would cause it
        // to select one of its items
        if (keyCode != KeyEvent::KEYCODE_SPACE
                && (mDropDownList->getSelectedItemPosition() >= 0
                || !KeyEvent::isConfirmKey(keyCode))) {
            int curIndex = mDropDownList->getSelectedItemPosition();
            bool consumed;

            bool below = !mPopup->isAboveAnchor();

            ListAdapter* adapter = mAdapter;

            bool allEnabled;
            int firstItem = INT_MAX;//Integer.MAX_VALUE;
            int lastItem = INT_MIN;//Integer.MIN_VALUE;

            if (adapter != nullptr) {
                allEnabled = adapter->areAllItemsEnabled();
                firstItem = allEnabled ? 0 : mDropDownList->lookForSelectablePosition(0, true);
                lastItem = allEnabled ? adapter->getCount() - 1 :
                       mDropDownList->lookForSelectablePosition(adapter->getCount() - 1, false);
            }

            if ((below && keyCode == KeyEvent::KEYCODE_DPAD_UP && curIndex <= firstItem) ||
                   (!below && keyCode == KeyEvent::KEYCODE_DPAD_DOWN && curIndex >= lastItem)) {
                // When the selection is at the top, we block the key
                // event to prevent focus from moving.
                clearListSelection();
                mPopup->setInputMethodMode(PopupWindow::INPUT_METHOD_NEEDED);
                show();
                return true;
            } else {
                // WARNING: Please read the comment where mListSelectionHidden is declared
                mDropDownList->setListSelectionHidden(false);
            } 

            consumed = mDropDownList->onKeyDown(keyCode, event);
            LOGV("Key down: code=%d list consumed=%d",keyCode,consumed);

            if (consumed) {
                // If it handled the key event, then the user is
                // navigating in the list, so we should put it in front.
                mPopup->setInputMethodMode(PopupWindow::INPUT_METHOD_NOT_NEEDED);
                // Here's a little trick we need to do to make sure that the list
                // view is actually showing its focus indicator,by ensuring it has
                // focus and getting its window out of touch mode.
                mDropDownList->requestFocusFromTouch();
                show();

                switch (keyCode) {
                // avoid passing the focus from the text view to the
                // next component
                case KeyEvent::KEYCODE_ENTER:
                case KeyEvent::KEYCODE_DPAD_CENTER:
                case KeyEvent::KEYCODE_DPAD_DOWN:
                case KeyEvent::KEYCODE_DPAD_UP:
                     return true;
                }
            } else {
                if (below && keyCode == KeyEvent::KEYCODE_DPAD_DOWN) {
                    // when the selection is at the bottom, we block the
                    // event to avoid going to the next focusable widget
                    if (curIndex == lastItem) {
                        return true;
                    }
                } else if (!below && keyCode == KeyEvent::KEYCODE_DPAD_UP &&
                        curIndex == firstItem) {
                    return true;
                }
            }
        }
    }
    return false;
}

bool ListPopupWindow::onKeyUp(int keyCode,KeyEvent& event) {
    if (isShowing() && (mDropDownList->getSelectedItemPosition() >= 0)) {
        const bool consumed = mDropDownList->onKeyUp(keyCode, event);
        if (consumed && KeyEvent::isConfirmKey(keyCode)) {
            // if the list accepts the key events and the key event was a click, the text view
            // gets the selected item from the drop down as its content
            dismiss();
        }
        return consumed;
    }
    return false;
}

int ListPopupWindow::buildDropDown() {
    ViewGroup* dropDownView;
    int otherHeights = 0;

    if (mDropDownList == nullptr) {
        Context* context = mContext;

        /**
         * This Runnable exists for the sole purpose of checking if the view layout has got
         * completed and if so call showDropDown to display the drop down. This is used to show
         * the drop down as soon as possible after user opens up the search dialog, without
         * waiting for the normal UI pipeline to do its job which is slower than this method.
         */
        mShowDropDownRunnable =[this](){
            // View layout should be all done before displaying the drop down.
            View* view = getAnchorView();
            if (view != nullptr){// && view.getWindowToken() != null) {
                show();
            }
        };

        mDropDownList = createDropDownListView(context, !mModal);
        if (mDropDownListHighlight != nullptr) {
            // Clone per build: the drop-down list is rebuilt on every show and
            // dies with the decor, and AbsListView deletes whatever setSelector
            // received — so the MEMBER stays as ~ListPopupWindow's owned
            // template and is re-installed as a fresh clone on every re-built
            // list (AOSP: setSelector(mDropDownListHighlight) per build; the
            // old null-the-member fix kept ownership safe but lost the themed
            // selector on every second and later open).
            Drawable* selector = nullptr;
            auto cs = mDropDownListHighlight->getConstantState();
            if (cs) selector = cs->newDrawable();
            if (selector != nullptr) {
                mDropDownList->setSelector(selector);
            } else {
                // No ConstantState support (cannot clone): install the member
                // itself and surrender our reference — the list owns it now.
                mDropDownList->setSelector(mDropDownListHighlight);
                mDropDownListHighlight = nullptr;
            }
        }
        mDropDownList->setAdapter(mAdapter);
        mDropDownList->setOnItemClickListener(mItemClickListener);
        mDropDownList->setFocusable(true);
        mDropDownList->setFocusableInTouchMode(true);
        AdapterView::OnItemSelectedListener listener;
        listener.onItemSelected = [this](AdapterView&parent,View&view,int position,long id){
            if (position != -1) {
                if (mDropDownList != nullptr) {
                    mDropDownList->setListSelectionHidden(false);
                }
            }
        };
        listener.onNothingSelected=[](AdapterView&parent){};
        mDropDownList->setOnItemSelectedListener(listener);
        mDropDownList->setOnScrollListener(mScrollListener);

        if ((mItemSelectedListener.onItemSelected != nullptr)
                ||(mItemSelectedListener.onNothingSelected!=nullptr)) {
            mDropDownList->setOnItemSelectedListener(mItemSelectedListener);
        }

        dropDownView = mDropDownList;

        View* hintView = mPromptView;
        if (hintView != nullptr) {
            // if a hint has been specified, we accommodate more space for it and
            // add a text view in the drop down menu, at the bottom of the list
            LinearLayout* hintContainer = new LinearLayout(context);   // AOSP code construction
            hintContainer->setOrientation(LinearLayout::VERTICAL);

            LinearLayout::LayoutParams* hintParams = new LinearLayout::LayoutParams(
                    LayoutParams::MATCH_PARENT, 0, 1.0f
            );

            switch (mPromptPosition) {
            case POSITION_PROMPT_BELOW:
                hintContainer->addView(dropDownView, hintParams);
                hintContainer->addView(hintView);
                break;

            case POSITION_PROMPT_ABOVE:
                hintContainer->addView(hintView);
                hintContainer->addView(dropDownView, hintParams);
                break;
            default:
                LOGE("Invalid hint position %d" ,mPromptPosition);
                break;
            }

            // Measure the hint's height to find how much more vertical
            // space we need to add to the drop down's height.
            int widthSize;
            int widthMode;
            if (mDropDownWidth >= 0) {
                widthMode = MeasureSpec::AT_MOST;
                widthSize = mDropDownWidth;
            } else {
                widthMode = MeasureSpec::UNSPECIFIED;
                widthSize = 0;
            }
            const int widthSpec = MeasureSpec::makeMeasureSpec(widthSize, widthMode);
            const int heightSpec = MeasureSpec::UNSPECIFIED;
            hintView->measure(widthSpec, heightSpec);

            hintParams = (LinearLayout::LayoutParams*) hintView->getLayoutParams();
            otherHeights = hintView->getMeasuredHeight() + hintParams->topMargin
                    + hintParams->bottomMargin;

            dropDownView = hintContainer;
        }

        mPopup->setContentView(dropDownView);
        // The drop down list is created solely for this popup, so let the popup
        // own and free it via its teardown cascade (see PopupWindow::dismissImmediate).
        mPopup->setOwnsContentView(true);
    } else {
        dropDownView = (ViewGroup*) mPopup->getContentView();
        View* view = mPromptView;
        if (view != nullptr) {
            LinearLayout::LayoutParams* hintParams =
                    (LinearLayout::LayoutParams*) view->getLayoutParams();
            otherHeights = view->getMeasuredHeight() + hintParams->topMargin
                    + hintParams->bottomMargin;
        }
    }

    // getMaxAvailableHeight() subtracts the padding, so we put it back
    // to get the available height for the whole window.
    int padding;
    Drawable* background = mPopup->getBackground();
    Rect mTempRect;
    if (background != nullptr) {
        background->getPadding(mTempRect);
        padding = mTempRect.top + mTempRect.height;

        // If we don't have an explicit vertical offset, determine one from
        // the window background so that content will line up. (36:1260: the
        // SET flag, not a zero check — the old !=0 test stomped every
        // explicit offset on show.)
        if (!mDropDownVerticalOffsetSet){
            mDropDownVerticalOffset = -mTempRect.top;
        }
    } else {
        mTempRect.setEmpty();
        padding = 0;
    }

    // Max height available on the screen for a popup.
    const bool ignoreBottomDecorations =
            mPopup->getInputMethodMode() == PopupWindow::INPUT_METHOD_NOT_NEEDED;
    const int maxHeight = mPopup->getMaxAvailableHeight(getAnchorView(), mDropDownVerticalOffset,
            ignoreBottomDecorations);
    if (mDropDownAlwaysVisible || (mDropDownHeight == LayoutParams::MATCH_PARENT)) {
        return maxHeight + padding;
    }

    /* Logical screen width (the app's rotated view), not the physical
     * DisplayMetrics width — see View::getWindowVisibleDisplayFrame. */
    View* anchorView = getAnchorView();
    View* anchorRoot = (anchorView != nullptr) ? anchorView->getRootView() : nullptr;
    const int logicalW = (anchorRoot && anchorRoot->getWidth() > 0)
            ? anchorRoot->getWidth()
            : mContext->getDisplayMetrics().widthPixels;
    int childWidthSpec;
    switch (mDropDownWidth) {
    case LayoutParams::WRAP_CONTENT:
        childWidthSpec = MeasureSpec::makeMeasureSpec(
                logicalW - (mTempRect.left + mTempRect.width),
                MeasureSpec::AT_MOST);
        break;
    case LayoutParams::MATCH_PARENT:
        childWidthSpec = MeasureSpec::makeMeasureSpec(
                logicalW - (mTempRect.left + mTempRect.width),
                MeasureSpec::EXACTLY);
        break;
    default:
        childWidthSpec = MeasureSpec::makeMeasureSpec(mDropDownWidth, MeasureSpec::EXACTLY);
        break;
    }

    // Add padding only if the list has items in it, that way we don't show
    // the popup if it is not needed.
    const int listContent = mDropDownList->measureHeightOfChildren(childWidthSpec,
            0, DropDownListView::NO_POSITION, maxHeight - otherHeights, -1);
    if (listContent > 0) {
        const int listPadding = mDropDownList->getPaddingTop()
                + mDropDownList->getPaddingBottom();
        otherHeights += padding + listPadding;
    }

    return listContent + otherHeights;
}

void ListPopupWindow::setOverlapAnchor(bool overlap) {
    mOverlapAnchor = overlap;
}
}
