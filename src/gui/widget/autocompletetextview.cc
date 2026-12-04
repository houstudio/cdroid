#include <widget/autocompletetextview.h>
#include <core/cdroidefs.h>   // CDROID_PUBLIC_API (internal_R.h is this TU's first cdroid header)
#include <widget/internal_R.h>
#include <core/cdroidefs.h>   // CDROID_PUBLIC_API (framework_styleable.h is this TU's first cdroid header)
#include <widget/framework_styleable.h>
#include <content/contextthemewrapper.h>
#include <core/windowmanager.h>
#include <text/selection.h>
#include <text/inputtype.h>
#include <porting/cdlog.h>

namespace cdroid{
using namespace cdroid::internal;

DECLARE_WIDGET2(AutoCompleteTextView, "android.widget.AutoCompleteTextView")

AutoCompleteTextView::AutoCompleteTextView(Context* ctx)
    :AutoCompleteTextView(ctx, nullptr){
}

AutoCompleteTextView::AutoCompleteTextView(Context* ctx, const AttributeSet* attrs)
    :AutoCompleteTextView(ctx, attrs, R::attr::autoCompleteTextViewStyle){
}

AutoCompleteTextView::AutoCompleteTextView(Context* ctx, const AttributeSet* attrs, int defStyleAttr)
    :AutoCompleteTextView(ctx, attrs, defStyleAttr, 0){
}

AutoCompleteTextView::AutoCompleteTextView(Context* ctx, const AttributeSet* attrs, int defStyleAttr, int defStyleRes)
    :AutoCompleteTextView(ctx, attrs, defStyleAttr, defStyleRes, nullptr){
}

AutoCompleteTextView::AutoCompleteTextView(Context* ctx, const AttributeSet* attrs,
        int defStyleAttr, int defStyleRes, const Resources::Theme* popupTheme)
    :EditText(ctx, attrs, defStyleAttr){   // CDROID EditText has no defStyleRes leg (seam)
    mPopupContext = ctx;
    mOwnsPopupContext = false;
    mThreshold = 2;
    mDropDownAnchorId = View::NO_ID;
    mObserverInstalled = false;

    auto a = ctx->obtainStyledAttributes(attrs, R::styleable::AutoCompleteTextView, defStyleAttr, defStyleRes);
    if (popupTheme != nullptr) {
        mPopupContext = new ContextThemeWrapper(ctx, *popupTheme);
        mOwnsPopupContext = true;
    } else if (a) {
        const int popupThemeResId = a->getResourceId(R::styleable::AutoCompleteTextView_popupTheme, 0);
        if (popupThemeResId != 0) {
            mPopupContext = new ContextThemeWrapper(ctx, popupThemeResId);
            mOwnsPopupContext = true;
        }
    }

    /* Load attributes used within the popup against the popup context (AOSP
     * re-reads into `pa`; when the contexts are identical the read is the
     * same, so always taking it from mPopupContext mirrors pa==a). */
    Drawable* popupListSelector = nullptr;
    int popupWidth  = ViewGroup::LayoutParams::WRAP_CONTENT;
    int popupHeight = ViewGroup::LayoutParams::WRAP_CONTENT;
    int popupHintLayoutResId = R::layout::simple_dropdown_hint;
    std::string popupHintText;
    auto pa = mPopupContext->obtainStyledAttributes(attrs, R::styleable::AutoCompleteTextView, defStyleAttr, defStyleRes);
    if (pa) {
        popupListSelector  = pa->getDrawable(R::styleable::AutoCompleteTextView_dropDownSelector);
        popupWidth         = pa->getLayoutDimension(R::styleable::AutoCompleteTextView_dropDownWidth, ViewGroup::LayoutParams::WRAP_CONTENT);
        popupHeight        = pa->getLayoutDimension(R::styleable::AutoCompleteTextView_dropDownHeight, ViewGroup::LayoutParams::WRAP_CONTENT);
        popupHintLayoutResId = pa->getResourceId(R::styleable::AutoCompleteTextView_completionHintView, R::layout::simple_dropdown_hint);
        popupHintText      = pa->getString(R::styleable::AutoCompleteTextView_completionHint);   // cold utf8-stored chain
    }

    mPopup = new ListPopupWindow(mPopupContext, attrs, defStyleAttr, defStyleRes);
    mPopup->setSoftInputMode(WindowManager::LayoutParams::SOFT_INPUT_ADJUST_RESIZE);
    mPopup->setPromptPosition(ListPopupWindow::POSITION_PROMPT_BELOW);
    mPopup->setListSelector(popupListSelector);
    mPopup->setOnItemClickListener([this](AdapterView& /*parent*/, View& v, int position, long id){
        performCompletion(&v, position, id);   // DropDownItemClickListener (AOSP:1417)
    });

    // For dropdown width, the developer can specify a specific width, or
    // MATCH_PARENT (for full screen width), or WRAP_CONTENT (to match the
    // width of the anchored view).
    mPopup->setWidth(popupWidth);
    mPopup->setHeight(popupHeight);

    // Completion hint must be set after specifying hint layout.
    mHintResource = popupHintLayoutResId;
    setCompletionHint(popupHintText);

    /* Get the anchor's id now, but the view won't be ready, so wait to
     * actually get the view and anchor to it lazily in showDropDown.
     * Defaults to NO_ID, in which case the drop down anchors to this view. */
    if (a) {
        mDropDownAnchorId = a->getResourceId(R::styleable::AutoCompleteTextView_dropDownAnchor, View::NO_ID);
        mThreshold = a->getInt(R::styleable::AutoCompleteTextView_completionThreshold, 2);
    }

    /* Always turn on the auto complete input type flag, since it makes no
     * sense to use this widget without it. Seam: CDROID has no
     * setRawInputType; setInputType is AOSP's public variant (a superset —
     * KeyListener rebuild + password/singleLine branches). The TEXT-class
     * guard makes it converge: singleton keylisteners are idempotent, the
     * singleLine gate blocks a second apply, the password branch is a no-op
     * for the TEXT class. */
    const int inputType = getInputType();
    if ((inputType & InputType::TYPE_MASK_CLASS) == InputType::TYPE_CLASS_TEXT) {
        setInputType(inputType | InputType::TYPE_TEXT_FLAG_AUTO_COMPLETE);
    }

    setFocusable(true);

    /* MyWatcher (AOSP:887): value-semantics callbacks; mOpenBefore rides on
     * the view itself. */
    mAutoCompleteTextWatcher.beforeTextChanged = [this](CharSequence&, int, int, int){
        if (mBlockCompletion) return;
        // when text is changed, inserted or deleted, we attempt to show the drop down
        mOpenBefore = isPopupShowing();
    };
    mAutoCompleteTextWatcher.onTextChanged = [](CharSequence&, int, int, int){
    };
    mAutoCompleteTextWatcher.afterTextChanged = [this](Editable&){
        if (mBlockCompletion) return;
        /* if the list was open before the keystroke, but closed afterwards,
         * then something in the keystroke processing (an input filter
         * perhaps) called performCompletion() and we shouldn't do any more
         * processing. */
        if (mOpenBefore && !isPopupShowing()) return;
        refreshAutoCompleteResults();
    };
    addTextChangedListener(mAutoCompleteTextWatcher);

    /* PassThroughClickListener (AOSP:1469): a private hook into the click
     * event without preventing users from setting their own click listener. */
    View::setOnClickListener([this](View& v){
        onClickImpl();
        if (mWrapped) mWrapped(v);
    });
}

AutoCompleteTextView::~AutoCompleteTextView(){
    /* Audited order: kill the alive flag first (the dismiss chain below and
     * any stale observer/filter copies must not run app code on a dying
     * view), synchronously dismiss (completeDismiss detaches the hint view
     * from the popup's decor), then free the owned objects. Nothing that
     * touches the popup may follow. The app-facing dismiss listener must NOT
     * delete this view from inside the callback (infra still runs after it —
     * see docs/menu-popup-dismiss-ownership.md). */
    /* Liveness now rides the base View token (getAliveFlag): flip it early —
     * the same dying-view gate the member wheel provided, plus coverage of
     * the ~ViewGroup child-removal window before ~View drops the base flag. */
    if (auto alive = getAliveFlag().lock()) *alive = false;
    /* NOTE: do NOT touch mAdapter here (no quiesce): the adapter is BORROWED
     * and suites legitimately delete it before this view leaves scope, so a
     * dereference dangles (the MactvCts.PerformFiltering crash). The stale-
     * round hazard this would address is already covered two ways: the
     * listener passed to Filter::filter is alive-flag-guarded
     * (performFiltering), and Filter's retired-list protocol owns every
     * round's payload. */
    if (mPopup->isShowing()) {
        mPopup->dismiss();
    }
    delete mPopup;
    delete mHintView;   // ListPopupWindow never frees prompt views
    if (mOwnsPopupContext) delete mPopupContext;
}

void AutoCompleteTextView::setOnClickListener(const OnClickListener& listener){
    mWrapped = listener;   // PassThroughClickListener.mWrapped (AOSP:321)
}

void AutoCompleteTextView::onClickImpl(){
    // If the dropdown is showing, bring the keyboard to the front
    // when the user touches the text field.
    if (isPopupShowing()) {
        ensureImeVisible(true);
    }
}

void AutoCompleteTextView::setCompletionHint(const std::string& hint){
    mHintText = hint;   // empty == Java null (seam)
    if (!hint.empty()) {
        if (mHintView == nullptr) {
            View* root = LayoutInflater::from(mPopupContext)->inflate(mHintResource, nullptr);
            TextView* hintView = dynamic_cast<TextView*>(root->findViewById(R::id::text1));
            hintView->setText(mHintText);
            mHintView = hintView;    // OWNED here (popup never frees prompt views)
            mPopup->setPromptView(hintView);
        } else {
            mHintView->setText(hint);
        }
    } else {
        mPopup->setPromptView(nullptr);   // detaches while showing
        delete mHintView;
        mHintView = nullptr;              // the dtor deletes unconditionally — reset
    }
}

std::string AutoCompleteTextView::getCompletionHint() const {
    return mHintText;
}

int AutoCompleteTextView::getDropDownWidth() const { return mPopup->getWidth(); }
void AutoCompleteTextView::setDropDownWidth(int width) { mPopup->setWidth(width); }
int AutoCompleteTextView::getDropDownHeight() const { return mPopup->getHeight(); }
void AutoCompleteTextView::setDropDownHeight(int height) { mPopup->setHeight(height); }
int AutoCompleteTextView::getDropDownAnchor() const { return mDropDownAnchorId; }
void AutoCompleteTextView::setDropDownAnchor(int id) {
    mDropDownAnchorId = id;
    mPopup->setAnchorView(nullptr);
}
Drawable* AutoCompleteTextView::getDropDownBackground() { return mPopup->getBackground(); }
void AutoCompleteTextView::setDropDownBackgroundDrawable(Drawable* d) { mPopup->setBackgroundDrawable(d); }
void AutoCompleteTextView::setDropDownBackgroundResource(int id) {
    mPopup->setBackgroundDrawable(getContext()->getDrawable(id));
}
void AutoCompleteTextView::setDropDownVerticalOffset(int offset) { mPopup->setVerticalOffset(offset); }
int AutoCompleteTextView::getDropDownVerticalOffset() const { return mPopup->getVerticalOffset(); }
void AutoCompleteTextView::setDropDownHorizontalOffset(int offset) { mPopup->setHorizontalOffset(offset); }
int AutoCompleteTextView::getDropDownHorizontalOffset() const { return mPopup->getHorizontalOffset(); }
void AutoCompleteTextView::setDropDownAnimationStyle(int animationStyle) { mPopup->setAnimationStyle(animationStyle); }
int AutoCompleteTextView::getDropDownAnimationStyle() const { return mPopup->getAnimationStyle(); }
bool AutoCompleteTextView::isDropDownAlwaysVisible() const { return mPopup->isDropDownAlwaysVisible(); }
void AutoCompleteTextView::setDropDownAlwaysVisible(bool dropDownAlwaysVisible) { mPopup->setDropDownAlwaysVisible(dropDownAlwaysVisible); }
bool AutoCompleteTextView::isDropDownDismissedOnCompletion() const { return mDropDownDismissedOnCompletion; }
void AutoCompleteTextView::setDropDownDismissedOnCompletion(bool dropDownDismissedOnCompletion) {
    mDropDownDismissedOnCompletion = dropDownDismissedOnCompletion;
}

int AutoCompleteTextView::getThreshold() const {
    return mThreshold;
}

void AutoCompleteTextView::setThreshold(int threshold){
    if (threshold <= 0) {
        threshold = 1;
    }
    mThreshold = threshold;
}

void AutoCompleteTextView::setOnItemClickListener(const AdapterView::OnItemClickListener& l){
    mItemClickListener = l;
}

void AutoCompleteTextView::setOnItemSelectedListener(const AdapterView::OnItemSelectedListener& l){
    mItemSelectedListener = l;
}

AdapterView::OnItemClickListener AutoCompleteTextView::getItemClickListener() const { return mItemClickListener; }
AdapterView::OnItemSelectedListener AutoCompleteTextView::getItemSelectedListener() const { return mItemSelectedListener; }
AdapterView::OnItemClickListener AutoCompleteTextView::getOnItemClickListener() const { return mItemClickListener; }
AdapterView::OnItemSelectedListener AutoCompleteTextView::getOnItemSelectedListener() const { return mItemSelectedListener; }

void AutoCompleteTextView::setOnDismissListener(const OnDismissListener& dismissListener){
    /* Guarded wrap (mirrors ListPopupWindow's own wrapper): the dtor-path
     * dismiss fires with the alive flag down, so app code never runs on a
     * dying view. */
    mOnDismissListener = dismissListener;
    mPopup->setOnDismissListener([this, alive = getAliveFlag()]() {
        auto flag = alive.lock();
        if (!flag || !*flag) return;
        if (mOnDismissListener) mOnDismissListener();
    });
}

Adapter* AutoCompleteTextView::getAdapter() const {
    return mAdapter;
}

void AutoCompleteTextView::setAdapter(Adapter* adapter){
    if (!mObserverInstalled) {
        /* PopupDataSetObserver (AOSP:1487) — a WeakReference'd static in
         * AOSP; the port's value copy guards itself with the alive flag, so
         * the copy that outlives this view inside the adapter's EventSet is
         * a no-op instead of a dangling call. */
        mObserver.onChanged = [this, alive = getAliveFlag()]() {
            auto flag = alive.lock();
            if (!flag || !*flag || mAdapter == nullptr) return;
            /* AOSP posts updateRunnable: showing the popup from inside the
             * observer iteration would mutate the observer list under it. */
            Runnable r;
            r = [this, alive]() {
                auto f2 = alive.lock();
                if (!f2 || !*f2 || mAdapter == nullptr) return;
                updateDropDownForFilter(mAdapter->getCount());
            };
            post(r);
        };
        mObserverInstalled = true;
    } else if (mAdapter != nullptr) {
        mAdapter->unregisterDataSetObserver(mObserver);
    }
    mAdapter = adapter;
    if (mAdapter != nullptr) {
        /* AOSP `<T extends ListAdapter & Filterable>` rejects a non-Filterable
         * adapter at compile time; the port discovers it at runtime and keeps
         * the drop-down un-filtered instead (guarded at every mFilter use). */
        Filterable* filterable = dynamic_cast<Filterable*>(mAdapter);
        mFilter = (filterable != nullptr) ? filterable->getFilter() : nullptr;
        if (mFilter == nullptr) {
            LOGW("AutoCompleteTextView: adapter is not Filterable; filtering disabled");
        }
        mAdapter->registerDataSetObserver(mObserver);
    } else {
        mFilter = nullptr;
    }
    mPopup->setAdapter(mAdapter);
}

bool AutoCompleteTextView::onKeyPreIme(int keyCode, KeyEvent& event){
    /* android-36 folds KEYCODE_ESCAPE into the BACK path (absorbed diff);
     * predictive-back is not ported (no OnBackInvokedDispatcher). */
    if ((keyCode == KeyEvent::KEYCODE_BACK || keyCode == KeyEvent::KEYCODE_ESCAPE)
            && isPopupShowing() && !mPopup->isDropDownAlwaysVisible()) {
        // special case for the back key, we do not even try to send it
        // to the drop down list but instead, consume it immediately
        if (event.getAction() == KeyEvent::ACTION_DOWN && event.getRepeatCount() == 0) {
            KeyEvent::DispatcherState* state = getKeyDispatcherState();
            if (state != nullptr) {
                state->startTracking(event, this);
            }
            return true;
        } else if (event.getAction() == KeyEvent::ACTION_UP) {
            KeyEvent::DispatcherState* state = getKeyDispatcherState();
            if (state != nullptr) {
                state->handleUpEvent(event);
            }
            if (event.isTracking() && !event.isCanceled()) {
                dismissDropDown();
                return true;
            }
        }
    }
    return EditText::onKeyPreIme(keyCode, event);
}

bool AutoCompleteTextView::onKeyUp(int keyCode, KeyEvent& event){
    const bool consumed = mPopup->onKeyUp(keyCode, event);
    if (consumed) {
        switch (keyCode) {
        // if the list accepts the key events and the key event was a click,
        // the text view gets the selected item from the drop down as its content
        case KeyEvent::KEYCODE_ENTER:
        case KeyEvent::KEYCODE_NUMPAD_ENTER:
        case KeyEvent::KEYCODE_DPAD_CENTER:
        case KeyEvent::KEYCODE_TAB:
            if (event.hasNoModifiers()) {
                performCompletion();
            }
            return true;
        }
    }

    if (isPopupShowing() && keyCode == KeyEvent::KEYCODE_TAB && event.hasNoModifiers()) {
        performCompletion();
        return true;
    }

    return EditText::onKeyUp(keyCode, event);
}

bool AutoCompleteTextView::onKeyDown(int keyCode, KeyEvent& event){
    if (mPopup->onKeyDown(keyCode, event)) {
        return true;
    }

    if (!isPopupShowing()) {
        switch (keyCode) {
        case KeyEvent::KEYCODE_DPAD_DOWN:
            if (event.hasNoModifiers()) {
                performValidation();
            }
            break;
        }
    }

    if (isPopupShowing() && keyCode == KeyEvent::KEYCODE_TAB && event.hasNoModifiers()) {
        return true;
    }

    mLastKeyCode = keyCode;
    const bool handled = EditText::onKeyDown(keyCode, event);
    mLastKeyCode = KeyEvent::KEYCODE_UNKNOWN;

    if (handled && isPopupShowing()) {
        clearListSelection();
    }

    return handled;
}

bool AutoCompleteTextView::enoughToFilter() const {
    /* Character count (TextView::length, UTF-16 units), never UTF-8 bytes —
     * one CJK char must count as one against the threshold. */
    return length() >= mThreshold;
}

void AutoCompleteTextView::doBeforeTextChanged(){
    // AOSP replays the watcher with a null CharSequence; the port's watcher
    // ignores the text argument, so replay the body directly.
    if (mBlockCompletion) return;
    mOpenBefore = isPopupShowing();
}

void AutoCompleteTextView::doAfterTextChanged(){
    if (mBlockCompletion) return;
    if (mOpenBefore && !isPopupShowing()) return;
    refreshAutoCompleteResults();
}

void AutoCompleteTextView::refreshAutoCompleteResults(){
    // the drop down is shown only when a minimum number of characters
    // was typed in the text view
    if (enoughToFilter()) {
        if (mFilter != nullptr) {
            mPopupCanBeUpdated = true;
            performFiltering(getText().toUTF8(), mLastKeyCode);
        }
    } else {
        // drop down is automatically dismissed when enough characters
        // are deleted from the text view
        if (!mPopup->isDropDownAlwaysVisible()) {
            dismissDropDown();
        }
        if (mFilter != nullptr) {
            mFilter->filter(std::string());   // AOSP filter(null): restore the original data
        }
    }
}

bool AutoCompleteTextView::isPopupShowing() const {
    return mPopup->isShowing();
}

std::string AutoCompleteTextView::convertSelectionToString(void* selectedItem){
    /* Seam: AOSP returns mFilter.convertResultToString(...) as a CharSequence
     * (a custom Filter may return styled text); flattened to plain UTF-8. */
    if (mFilter == nullptr) return std::string();   // guarded: AOSP would NPE
    return mFilter->convertResultToString(selectedItem);
}

void AutoCompleteTextView::clearListSelection(){
    mPopup->clearListSelection();
}

void AutoCompleteTextView::setListSelection(int position){
    mPopup->setSelection(position);
}

int AutoCompleteTextView::getListSelection() const {
    return mPopup->getSelectedItemPosition();
}

void AutoCompleteTextView::performFiltering(const std::string& text, int /*keyCode*/){
    if (mFilter == nullptr) return;
    /* AOSP passes `this` (the FilterListener); the port passes a guarded
     * lambda so a result arriving after this view died is a no-op. */
    mFilter->filter(text, [this, alive = getAliveFlag()](int count) {
        auto flag = alive.lock();
        if (!flag || !*flag) return;
        onFilterComplete(count);
    });
}

void AutoCompleteTextView::performCompletion(){
    performCompletion(nullptr, -1, -1);
}

void AutoCompleteTextView::onCommitCompletion(CompletionInfo* /*completion*/){
    // TODO(CompletionInfo): only forward-declared (textview.h); AOSP performs
    // mPopup->performItemClick(completion->getPosition()).
}

void AutoCompleteTextView::performCompletion(View* selectedView, int position, long id){
    if (isPopupShowing()) {
        void* selectedItem;
        if (position < 0) {
            selectedItem = mPopup->getSelectedItem();
        } else {
            selectedItem = mAdapter->getItem(position);
        }
        if (selectedItem == nullptr) {
            LOGW("performCompletion: no selected item");
            return;
        }

        mBlockCompletion = true;
        replaceText(convertSelectionToString(selectedItem));
        mBlockCompletion = false;

        if (mItemClickListener) {
            ListPopupWindow* list = mPopup;

            if (selectedView == nullptr || position < 0) {
                selectedView = list->getSelectedView();
                position = list->getSelectedItemPosition();
                id = list->getSelectedItemId();
            }
            mItemClickListener(*list->getListView(), *selectedView, position, id);
        }
    }

    if (mDropDownDismissedOnCompletion && !mPopup->isDropDownAlwaysVisible()) {
        dismissDropDown();
    }
}

bool AutoCompleteTextView::isPerformingCompletion() const {
    return mBlockCompletion;
}

void AutoCompleteTextView::setText(const std::string& text, bool filter){
    if (filter) {
        EditText::setText(text);
    } else {
        mBlockCompletion = true;
        EditText::setText(text);
        mBlockCompletion = false;
    }
}

void AutoCompleteTextView::replaceText(const std::string& text){
    // TODO(text): clearComposingText() is not ported.
    setText(text);
    // make sure we keep the caret at the end of the text view
    Editable& spannable = getText();
    Selection::setSelection(&spannable, (int)spannable.length());
}

void AutoCompleteTextView::onFilterComplete(int count){
    updateDropDownForFilter(count);
}

void AutoCompleteTextView::updateDropDownForFilter(int count){
    // Not attached to window, don't update drop-down
    if (getWindowVisibility() == View::GONE) return;

    /* This checks enoughToFilter() again because filtering requests are
     * asynchronous, so the result may come back after enough text has since
     * been deleted to make it no longer appropriate to filter. */
    const bool dropDownAlwaysVisible = mPopup->isDropDownAlwaysVisible();
    const bool enough = enoughToFilter();
    if ((count > 0 || dropDownAlwaysVisible) && enough) {
        if (hasFocus() && hasWindowFocus() && mPopupCanBeUpdated) {
            showDropDown();
        }
    } else if (!dropDownAlwaysVisible && isPopupShowing()) {
        dismissDropDown();
        /* When the filter text is changed, the first update from the adapter
         * may show an empty count (when the query is being performed on the
         * network). Future updates when some content has been retrieved
         * should still be able to update the list. */
        mPopupCanBeUpdated = true;
    }
}

void AutoCompleteTextView::onWindowFocusChanged(bool hasWindowFocus){
    EditText::onWindowFocusChanged(hasWindowFocus);
    if (!hasWindowFocus && !mPopup->isDropDownAlwaysVisible()) {
        dismissDropDown();
    }
}

void AutoCompleteTextView::onDisplayHint(int hint){
    EditText::onDisplayHint(hint);
    switch (hint) {
    case INVISIBLE:
        if (!mPopup->isDropDownAlwaysVisible()) {
            dismissDropDown();
        }
        break;
    }
}

void AutoCompleteTextView::onFocusChanged(bool focused, int direction, Rect* previouslyFocusedRect){
    EditText::onFocusChanged(focused, direction, previouslyFocusedRect);

    if (isTemporarilyDetached()) {
        // If we are temporarily in the detach state, then do nothing.
        return;
    }

    // Perform validation if the view is losing focus.
    if (!focused) {
        performValidation();
    }
    if (!focused && !mPopup->isDropDownAlwaysVisible()) {
        dismissDropDown();
    }
}

void AutoCompleteTextView::onAttachedToWindow(){
    EditText::onAttachedToWindow();
}

void AutoCompleteTextView::onDetachedFromWindow(){
    dismissDropDown();
    EditText::onDetachedFromWindow();
}

void AutoCompleteTextView::dismissDropDown(){
    // TODO(IME): imm.displayCompletions(this, null) is not ported.
    mPopup->dismiss();
    mPopupCanBeUpdated = false;
}

bool AutoCompleteTextView::setFrame(int left, int top, int width, int height){
    const bool result = EditText::setFrame(left, top, width, height);

    if (isPopupShowing()) {
        showDropDown();
    }

    return result;
}

void AutoCompleteTextView::showDropDownAfterLayout(){
    mPopup->postShow();
}

void AutoCompleteTextView::ensureImeVisible(bool visible){
    mPopup->setInputMethodMode(visible ? PopupWindow::INPUT_METHOD_NEEDED
                                        : PopupWindow::INPUT_METHOD_NOT_NEEDED);
    if (mPopup->isDropDownAlwaysVisible() || (mFilter != nullptr && enoughToFilter())) {
        showDropDown();
    }
}

bool AutoCompleteTextView::isInputMethodNotNeeded() const {
    return mPopup->getInputMethodMode() == PopupWindow::INPUT_METHOD_NOT_NEEDED;
}

int AutoCompleteTextView::getInputMethodMode() const {
    return mPopup->getInputMethodMode();
}

void AutoCompleteTextView::setInputMethodMode(int mode){
    mPopup->setInputMethodMode(mode);
}

void AutoCompleteTextView::showDropDown(){
    buildImeCompletions();

    if (mPopup->getAnchorView() == nullptr) {
        if (mDropDownAnchorId != View::NO_ID) {
            mPopup->setAnchorView(getRootView()->findViewById(mDropDownAnchorId));
        } else {
            mPopup->setAnchorView(this);
        }
    }
    if (!isPopupShowing()) {
        // Make sure the list does not obscure the IME when shown for the first time.
        mPopup->setInputMethodMode(PopupWindow::INPUT_METHOD_NEEDED);
        mPopup->setListItemExpandMax(EXPAND_MAX);
    }
    mPopup->show();
    mPopup->getListView()->setOverScrollMode(View::OVER_SCROLL_ALWAYS);
}

void AutoCompleteTextView::setForceIgnoreOutsideTouch(bool forceIgnoreOutsideTouch){
    mPopup->setForceIgnoreOutsideTouch(forceIgnoreOutsideTouch);
}

void AutoCompleteTextView::buildImeCompletions(){
    // TODO(IME): InputMethodManager.displayCompletions(CompletionInfo[]) is
    // not ported (no IMM completions channel); kept as a no-op to preserve
    // the AOSP call structure (AOSP:1333-1361).
}

void AutoCompleteTextView::setValidator(Validator* validator){
    mValidator = validator;
}

AutoCompleteTextView::Validator* AutoCompleteTextView::getValidator() const {
    return mValidator;
}

void AutoCompleteTextView::performValidation(){
    if (mValidator == nullptr) return;

    // AOSP skips an empty text (TextUtils.isEmpty); count characters.
    if (length() == 0) return;

    const std::string text = getText().toUTF8();
    if (!mValidator->isValid(text)) {
        setText(mValidator->fixText(text));
    }
}

Filter* AutoCompleteTextView::getFilter() const {
    return mFilter;
}

std::string AutoCompleteTextView::getAccessibilityClassName() const {
    return "android.widget.AutoCompleteTextView";
}

}//endof namespace
