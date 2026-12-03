#include <widget/searchview.h>
#include <app/searchableinfo.h>
#include <content/componentname.h>
#include <content/intent.h>
#include <core/bundle.h>
#include <core/inputmethodmanager.h>
#include <core/uri.h>
#include <view/layoutinflater.h>
#include <view/viewconfiguration.h>
#include <view/touchdelegate.h>
#include <view/motionevent.h>
#include <text/spannablestringbuilder.h>
#include <text/style/replacementspan.h>
#include <text/textutils.h>
#include <text/selection.h>
#include <text/inputtype.h>
#include <text/String.h>
#include <drawable/stateset.h>
#include <core/cdroidefs.h>   // CDROID_PUBLIC_API (internal_R.h is this TU's first cdroid header)
#include <widget/internal_R.h>
#include <core/cdroidefs.h>   // CDROID_PUBLIC_API (framework_styleable.h is this TU's first cdroid header)
#include <widget/framework_styleable.h>
#include <widget/editorinfo.h>
#include <content/typedvalue.h>
#include <content/configuration.h>
#include <algorithm>
#include <porting/cdlog.h>

namespace cdroid{
using namespace cdroid::internal;

/* Registered under the tag the framework layout uses:
 * <view class="android.widget.SearchView$SearchAutoComplete"> — the inflater
 * folds the package prefix onto "SearchView$SearchAutoComplete" (same key
 * scheme as NumberPicker's CustomEditText). */
typedef SearchView::SearchAutoComplete SearchViewSearchAutoComplete;
DECLARE_WIDGET2(SearchViewSearchAutoComplete, "SearchView$SearchAutoComplete");
DECLARE_WIDGET(SearchView);

namespace {
/* android.speech.RecognizerIntent action/extras — the class itself is not
 * ported; SearchView only needs these string constants (36:109, 376-381). */
constexpr const char* ACTION_WEB_SEARCH      = "android.speech.action.WEB_SEARCH";
constexpr const char* ACTION_RECOGNIZE_SPEECH= "android.speech.action.RECOGNIZE_SPEECH";
constexpr const char* EXTRA_LANGUAGE_MODEL   = "android.speech.extra.LANGUAGE_MODEL";
constexpr const char* LANGUAGE_MODEL_WEB_SEARCH = "web_search";
constexpr const char* LANGUAGE_MODEL_FREE_FORM  = "free_form";
constexpr const char* EXTRA_PROMPT           = "android.speech.extra.PROMPT";
constexpr const char* EXTRA_LANGUAGE         = "android.speech.extra.LANGUAGE";
constexpr const char* EXTRA_MAX_RESULTS      = "android.speech.extra.MAX_RESULTS";
constexpr const char* EXTRA_CALLING_PACKAGE  = "calling_package";
constexpr const char* EXTRA_RESULTS_PENDINGINTENT = "android.speech.extra.RESULTS_PENDINGINTENT";
constexpr const char* EXTRA_RESULTS_PENDINGINTENT_BUNDLE = "android.speech.extra.RESULTS_PENDINGINTENT_BUNDLE";

/* android.app.SearchManager intent extras (the class is not ported). */
constexpr const char* SM_USER_QUERY   = "user_query";
constexpr const char* SM_QUERY        = "query";
constexpr const char* SM_APP_DATA     = "app_data";
constexpr const char* SM_ACTION_KEY   = "action_key";
constexpr const char* SM_ACTION_MSG   = "action_msg";
constexpr const char* SM_EXTRA_DATA   = "intent_extra_data";
constexpr const char* INTENT_ACTION_SEARCH = "android.intent.action.SEARCH";
} // anonymous namespace

// ---------------------------------------------------------------------------
// SearchView.UpdatableTouchDelegate (36:1836-1929)
// ---------------------------------------------------------------------------

class SearchView::UpdatableTouchDelegate : public TouchDelegate {
private:
    View* mDelegateView;         // 36:1844 receives the forwarded events
    Rect mTargetBounds;          // 36:1849 hit-testing bounds
    Rect mActualBounds;          // 36:1854 coordinate-mapping bounds
    Rect mSlopBounds;            // 36:1859 target bounds inflated with slop
    int mSlop;
    bool mDelegateTargeted = false;  // 36:1864
public:
    UpdatableTouchDelegate(const Rect& targetBounds, const Rect& actualBounds, View* delegateView)
        : TouchDelegate(targetBounds, delegateView) {
        mSlop = ViewConfiguration::get(delegateView->getContext()).getScaledTouchSlop();
        setBounds(targetBounds, actualBounds);
        mDelegateView = delegateView;
    }

    void setBounds(const Rect& desiredBounds, const Rect& actualBounds) {  // 36:1877
        mTargetBounds = desiredBounds;   // CDROID Rect has no set(Rect): copy-assign
        mSlopBounds = desiredBounds;
        mSlopBounds.inset(-mSlop, -mSlop);
        mActualBounds = actualBounds;
    }

    bool onTouchEvent(MotionEvent& event)override {  // 36:1885
        const int x = (int)event.getX();
        const int y = (int)event.getY();
        bool sendToDelegate = false;
        bool hit = true;
        bool handled = false;

        switch (event.getAction()) {
        case MotionEvent::ACTION_DOWN:
            if (mTargetBounds.contains(x, y)) {
                mDelegateTargeted = true;
                sendToDelegate = true;
            }
            break;
        case MotionEvent::ACTION_UP:
        case MotionEvent::ACTION_MOVE:
            sendToDelegate = mDelegateTargeted;
            if (sendToDelegate) {
                if (!mSlopBounds.contains(x, y)) {
                    hit = false;
                }
            }
            break;
        case MotionEvent::ACTION_CANCEL:
            sendToDelegate = mDelegateTargeted;
            mDelegateTargeted = false;
            break;
        default:
            break;
        }
        if (sendToDelegate) {
            if (hit && !mActualBounds.contains(x, y)) {
                // Offset event coordinates to be in the center of the target view since we
                // are within the targetBounds, but not inside the actual bounds of mDelegateView
                event.setLocation(mDelegateView->getWidth() / 2,
                        mDelegateView->getHeight() / 2);
            } else {
                // Offset event coordinates to the target view coordinates.
                event.setLocation(x - mActualBounds.left, y - mActualBounds.top);
            }

            handled = mDelegateView->dispatchTouchEvent(event);
        }
        return handled;
    }
};

// ---------------------------------------------------------------------------
// SearchView.SearchAutoComplete (36:1935-2125)
// ---------------------------------------------------------------------------

/* CDROID seam for the OnEditorActionListener wiring: AOSP installs
 * mOnEditorActionListener on the text view (36:1280-1289) and it fires from
 * InputConnection/hardware-ENTER paths. The port has no public
 * setOnEditorActionListener; TextView::onEditorAction(int) is the IME-path
 * hook and the hardware ENTER/NUMPAD_ENTER key-up path is intercepted in
 * onKeyUp below — both drive onSubmitQuery, exactly the listener body. */
void SearchView::SearchAutoComplete::onEditorAction(int actionCode) {
    TextView::onEditorAction(actionCode);
    if (mSearchView != nullptr) mSearchView->onSubmitQuery();
}

bool SearchView::SearchAutoComplete::onKeyUp(int keyCode, KeyEvent& event) {
    if ((keyCode == KeyEvent::KEYCODE_ENTER || keyCode == KeyEvent::KEYCODE_NUMPAD_ENTER)
            && event.hasNoModifiers() && mSearchView != nullptr) {
        mSearchView->onSubmitQuery();
        return true;   // the AOSP listener returns true = consumed
    }
    return AutoCompleteTextView::onKeyUp(keyCode, event);
}

SearchView::SearchAutoComplete::SearchAutoComplete(Context* context)
    : SearchAutoComplete(context, nullptr) {
}

SearchView::SearchAutoComplete::SearchAutoComplete(Context* context,const AttributeSet* attrs)
    : SearchAutoComplete(context, attrs, 0) {
}

SearchView::SearchAutoComplete::SearchAutoComplete(Context* context,const AttributeSet* attrs,int defStyleAttr)
    : SearchAutoComplete(context, attrs, defStyleAttr, 0) {
}

SearchView::SearchAutoComplete::SearchAutoComplete(Context* context,const AttributeSet* attrs,
        int defStyleAttr,int defStyleRes)
    : AutoCompleteTextView(context, attrs, defStyleAttr, defStyleRes) {
    mThreshold = getThreshold();
    mRunShowSoftInputIfNecessary = [this] { showSoftInputIfNecessary(); };
}

void SearchView::SearchAutoComplete::onFinishInflate() {  // 36:1966
    AutoCompleteTextView::onFinishInflate();
    const DisplayMetrics& metrics = getContext()->getResources().getDisplayMetrics();
    setMinWidth((int)applyDimension(TypedValue::COMPLEX_UNIT_DIP,
            getSearchViewTextMinWidthDp(), metrics));
}

void SearchView::SearchAutoComplete::setSearchView(SearchView* searchView) {  // 36:1973
    mSearchView = searchView;
}

void SearchView::SearchAutoComplete::setThreshold(int threshold) {  // 36:1978 (hides base)
    AutoCompleteTextView::setThreshold(threshold);
    mThreshold = threshold;
}

bool SearchView::SearchAutoComplete::isEmpty() {  // 36:1986
    return TextUtils::getTrimmedLength(&getText()) == 0;
}

void SearchView::SearchAutoComplete::replaceText(const std::string&) {  // 36:1995
    // Intentionally empty: never replace the query box text when a suggestion is clicked.
}

void SearchView::SearchAutoComplete::performCompletion() {  // 36:2005 (hides base)
    // Intentionally empty: avoid the extra onItemClick AutoCompleteTextView::onKeyUp
    // would fire for trackball clicks.
}

void SearchView::SearchAutoComplete::onWindowFocusChanged(bool hasWindowFocus) {  // 36:2013
    AutoCompleteTextView::onWindowFocusChanged(hasWindowFocus);

    if (hasWindowFocus && mSearchView != nullptr && mSearchView->hasFocus()
            && getVisibility() == VISIBLE) {
        /* AOSP defers showSoftInput to the onCreateInputConnection callback;
         * the port has no InputConnection plumbing — the pending request is
         * honored from setImeVisibility(true) once the view is IME-active. */
        mHasPendingShowSoftInputRequest = true;

        if (SearchView::isLandscapeMode(getContext())) {
            ensureImeVisible(true);
        }
    }
}

void SearchView::SearchAutoComplete::onFocusChanged(bool focused,int direction,
        Rect* previouslyFocusedRect) {  // 36:2031
    AutoCompleteTextView::onFocusChanged(focused, direction, previouslyFocusedRect);
    if (mSearchView != nullptr) mSearchView->onTextFocusChanged();
}

bool SearchView::SearchAutoComplete::enoughToFilter()const {  // 36:2042
    return mThreshold <= 0 || AutoCompleteTextView::enoughToFilter();
}

bool SearchView::SearchAutoComplete::onKeyPreIme(int keyCode,KeyEvent& event) {  // 36:2046
    const bool consume = AutoCompleteTextView::onKeyPreIme(keyCode, event);
    if (consume && keyCode == KeyEvent::KEYCODE_BACK
            && event.getAction() == KeyEvent::ACTION_UP) {
        setImeVisibility(false);
    }
    return consume;
}

int SearchView::SearchAutoComplete::getSearchViewTextMinWidthDp()const {  // 36:2061
    const Configuration& configuration = getContext()->getResources().getConfiguration();
    const int width = configuration.screenWidthDp;
    const int height = configuration.screenHeightDp;
    const int orientation = configuration.orientation;
    if (width >= 960 && height >= 720
            && orientation == Configuration::ORIENTATION_LANDSCAPE) {
        return 256;
    } else if (width >= 600 || (width >= 640 && height >= 480)) {
        return 192;
    }
    return 160;
}

void SearchView::SearchAutoComplete::showSoftInputIfNecessary() {  // 36:2094
    if (mHasPendingShowSoftInputRequest) {
        InputMethodManager::getInstance().showSoftInput(this, 0);
        mHasPendingShowSoftInputRequest = false;
    }
}

void SearchView::SearchAutoComplete::setImeVisibility(bool visible) {  // 36:2103
    InputMethodManager& imm = InputMethodManager::getInstance();
    if (!visible) {
        mHasPendingShowSoftInputRequest = false;
        removeCallbacks(mRunShowSoftInputIfNecessary);
        imm.hideSoftInputFromWindow(this, 0);
        return;
    }

    if (imm.isActive(this)) {
        // SearchAutoComplete is already connected to the IME: show immediately.
        mHasPendingShowSoftInputRequest = false;
        removeCallbacks(mRunShowSoftInputIfNecessary);
        imm.showSoftInput(this, 0);
        return;
    }

    // Otherwise showSoftInput should be deferred (AOSP: until onCreateInputConnection).
    mHasPendingShowSoftInputRequest = true;
}

// ---------------------------------------------------------------------------
// SearchView (36:269-1817)
// ---------------------------------------------------------------------------

SearchView::SearchView(Context* context)
    : SearchView(context, nullptr) {
}

SearchView::SearchView(Context* context,const AttributeSet* attrs)
    : SearchView(context, attrs, R::attr::searchViewStyle) {
}

SearchView::SearchView(Context* context,const AttributeSet* attrs,int defStyleAttr)
    : SearchView(context, attrs, defStyleAttr, 0) {
}

SearchView::SearchView(Context* context,const AttributeSet* attrs,int defStyleAttr,int defStyleRes)
    : LinearLayout(context, attrs, defStyleAttr, defStyleRes) {
    auto a = context->obtainStyledAttributes(attrs, R::styleable::SearchView, defStyleAttr, defStyleRes);

    LayoutInflater* inflater = LayoutInflater::from(context);
    const int layoutResId = a->getResourceId(R::styleable::SearchView_layout, R::layout::search_view);
    inflater->inflate(layoutResId, this, true);

    mSearchSrcTextView = (SearchAutoComplete*)findViewById(R::id::search_src_text);
    mSearchSrcTextView->setSearchView(this);

    mSearchEditFrame = findViewById(R::id::search_edit_frame);
    mSearchPlate     = findViewById(R::id::search_plate);
    mSubmitArea      = findViewById(R::id::submit_area);
    mSearchButton    = (ImageView*)findViewById(R::id::search_button);
    mGoButton        = (ImageView*)findViewById(R::id::search_go_btn);
    mCloseButton     = (ImageView*)findViewById(R::id::search_close_btn);
    mVoiceButton     = (ImageView*)findViewById(R::id::search_voice_btn);
    mCollapsedIcon   = (ImageView*)findViewById(R::id::search_mag_icon);

    // Set up icons and backgrounds (36:306-321).
    if (Drawable* d = a->getDrawable(R::styleable::SearchView_queryBackground)) mSearchPlate->setBackground(d);
    if (Drawable* d = a->getDrawable(R::styleable::SearchView_submitBackground)) mSubmitArea->setBackground(d);
    if (Drawable* d = a->getDrawable(R::styleable::SearchView_searchIcon)) mSearchButton->setImageDrawable(d);
    if (Drawable* d = a->getDrawable(R::styleable::SearchView_goIcon)) mGoButton->setImageDrawable(d);
    if (Drawable* d = a->getDrawable(R::styleable::SearchView_closeIcon)) mCloseButton->setImageDrawable(d);
    if (Drawable* d = a->getDrawable(R::styleable::SearchView_voiceIcon)) mVoiceButton->setImageDrawable(d);
    if (Drawable* d = a->getDrawable(R::styleable::SearchView_searchIcon)) mCollapsedIcon->setImageDrawable(d);

    // Prior to L MR1, the search hint icon defaulted to searchIcon (36:315-321).
    if (a->hasValueOrEmpty(R::styleable::SearchView_searchHintIcon)) {
        mSearchHintIcon = a->getDrawable(R::styleable::SearchView_searchHintIcon);
    } else {
        mSearchHintIcon = a->getDrawable(R::styleable::SearchView_searchIcon);
    }

    // Extract dropdown layout resource IDs for later use (36:323-326).
    mSuggestionRowLayout = a->getResourceId(R::styleable::SearchView_suggestionRowLayout,
            R::layout::search_dropdown_item_icons_2line);
    mSuggestionCommitIconResId = a->getResourceId(R::styleable::SearchView_commitIcon, 0);

    mUpdateDrawableStateRunnable = [this] { updateFocusedState(); };   // 36:183
    mReleaseCursorRunnable = [] {   // 36:189
        /* AOSP retires the SuggestionsAdapter's cursor here
         * (changeCursor(null)); TODO(suggestions): the cursor-backed adapter
         * family is not ported — nothing to release. */
    };

    mOnClickListener = [this](View& v) {   // 36:1014-1029
        if (&v == (View*)mSearchButton) {
            onSearchClicked();
        } else if (&v == (View*)mCloseButton) {
            onCloseClicked();
        } else if (&v == (View*)mGoButton) {
            onSubmitQuery();
        } else if (&v == (View*)mVoiceButton) {
            onVoiceClicked();
        } else if (&v == (View*)mSearchSrcTextView) {
            forceSuggestionQuery();
        }
    };
    mSearchButton->setOnClickListener(mOnClickListener);
    mCloseButton->setOnClickListener(mOnClickListener);
    mGoButton->setOnClickListener(mOnClickListener);
    mVoiceButton->setOnClickListener(mOnClickListener);
    mSearchSrcTextView->setOnClickListener(mOnClickListener);

    mTextWatcher.onTextChanged = [this](CharSequence& s, int, int, int) {  // 36:1823-1834
        onTextChanged(s);   // u16: the watcher's CharSequence rides straight in
    };
    mSearchSrcTextView->addTextChangedListener(mTextWatcher);
    // mOnEditorActionListener (36:280/1280): ported as SearchAutoComplete's
    // onEditorAction/onKeyUp overrides — see the seam note above.
    mOnItemClickListener = [this](AdapterView&, View&, int position, long) {  // 36:1522
        onItemClicked(position, KeyEvent::KEYCODE_UNKNOWN, std::string());
    };
    mSearchSrcTextView->setOnItemClickListener(mOnItemClickListener);
    mOnItemSelectedListener.onItemSelected =  // 36:1533-1550
            [this](AdapterView&, View&, int position, long) {
        SearchView::onItemSelected(position);
    };
    mOnItemSelectedListener.onNothingSelected = [](AdapterView&) {
        // AOSP only logs here in debug mode.
    };
    mSearchSrcTextView->setOnItemSelectedListener(mOnItemSelectedListener);
    mTextKeyListener = [this](View& v, int keyCode, KeyEvent& event) -> bool {  // 36:1063
        return onSuggestionsKey(v, keyCode, event);
    };
    mSearchSrcTextView->setOnKeyListener(mTextKeyListener);

    // Inform any listener of focus changes (36:340-348)
    mSearchSrcTextView->setOnFocusChangeListener([this](View&, bool hasFocus) {
        if (mOnQueryTextFocusChangeListener) {
            mOnQueryTextFocusChangeListener(*this, hasFocus);
        }
    });
    setIconifiedByDefault(a->getBoolean(R::styleable::SearchView_iconifiedByDefault, true));

    const int maxWidth = a->getDimensionPixelSize(R::styleable::SearchView_maxWidth, -1);
    if (maxWidth != -1) {
        setMaxWidth(maxWidth);
    }

    mDefaultQueryHint = a->getText(R::styleable::SearchView_defaultQueryHint);
    mQueryHint = a->getText(R::styleable::SearchView_queryHint);

    const int imeOptions = a->getInt(R::styleable::SearchView_imeOptions, -1);
    if (imeOptions != -1) {
        setImeOptions(imeOptions);
    }

    const int inputType = a->getInt(R::styleable::SearchView_inputType, -1);
    if (inputType != -1) {
        setInputType(inputType);
    }

    if (getFocusable() == FOCUSABLE_AUTO) {
        setFocusable(FOCUSABLE);
    }

    // Save voice intent for later queries/launching (36:375-382)
    mVoiceWebSearchIntent = new Intent(ACTION_WEB_SEARCH);
    mVoiceWebSearchIntent->addFlags(Intent::FLAG_ACTIVITY_NEW_TASK);
    mVoiceWebSearchIntent->putExtra(EXTRA_LANGUAGE_MODEL, LANGUAGE_MODEL_WEB_SEARCH);

    mVoiceAppSearchIntent = new Intent(ACTION_RECOGNIZE_SPEECH);
    mVoiceAppSearchIntent->addFlags(Intent::FLAG_ACTIVITY_NEW_TASK);

    mDropDownAnchor = findViewById(mSearchSrcTextView->getDropDownAnchor());
    if (mDropDownAnchor != nullptr) {
        mDropDownAnchor->addOnLayoutChangeListener(
                [this](View&, int, int, int, int, int, int, int, int) {
                    adjustDropDownSizeAndPosition();
                });
    }

    updateViewsVisibility(mIconifiedByDefault);
    updateQueryHint();
}

SearchView::~SearchView() {
    delete mSearchHintIcon;   // borrowed by the ImageSpan of the last hint only
    delete mVoiceWebSearchIntent;
    delete mVoiceAppSearchIntent;
    // mTouchDelegate is owned/deleted by View::setTouchDelegate's machinery.
}

void SearchView::setSearchableInfo(SearchableInfo* searchable) {  // 36:415
    mSearchable = searchable;
    if (mSearchable != nullptr) {
        updateSearchAutoComplete();
        updateQueryHint();
    }
    // Cache the voice search capability
    mVoiceButtonEnabled = hasVoiceSearch();

    if (mVoiceButtonEnabled) {
        // Disable the microphone on the keyboard, as a mic is displayed near the text box
        // TODO(IME): setPrivateImeOptions("nm") is not ported (voice path is
        // unreachable while SearchableInfo defaults disable it).
    }
    updateViewsVisibility(isIconified());
}

void SearchView::setAppSearchData(Bundle* appSearchData) {  // 36:437 (@hide)
    mAppSearchData = appSearchData;
}

void SearchView::setImeOptions(int imeOptions) {  // 36:449
    mSearchSrcTextView->setImeOptions(imeOptions);
}

int SearchView::getImeOptions()const {  // 36:460
    return mSearchSrcTextView->getImeOptions();
}

void SearchView::setInputType(int inputType) {  // 36:472
    mSearchSrcTextView->setInputType(inputType);
}

int SearchView::getInputType()const {  // 36:482
    return mSearchSrcTextView->getInputType();
}

bool SearchView::requestFocus(int direction, Rect* previouslyFocusedRect) {  // 36:488
    // Don't accept focus if in the middle of clearing focus
    if (mClearingFocus) return false;
    // Check if SearchView is focusable.
    if (!isFocusable()) return false;
    // If it is not iconified, then give the focus to the text field
    if (!isIconified()) {
        if (direction == FOCUS_BACKWARD) {
            /* View::focusSearch(int); ViewGroup's 2-arg override hides it in
             * the derived scope (Java has no hiding). */
            View* found = View::focusSearch((int)FOCUS_BACKWARD);
            if (found != nullptr) {
                return found->requestFocus(FOCUS_BACKWARD, previouslyFocusedRect);
            }
            return false;
        }
        const bool result = mSearchSrcTextView->requestFocus(direction, previouslyFocusedRect);
        if (result) {
            updateViewsVisibility(false);
        }
        return result;
    } else {
        return LinearLayout::requestFocus(direction, previouslyFocusedRect);
    }
}

void SearchView::clearFocus() {  // 36:514
    mClearingFocus = true;
    LinearLayout::clearFocus();
    mSearchSrcTextView->clearFocus();
    mSearchSrcTextView->setImeVisibility(false);
    mClearingFocus = false;
}

void SearchView::setOnQueryTextListener(const OnQueryTextListener& listener) {  // 36:528
    mOnQueryChangeListener = listener;
}

void SearchView::setOnCloseListener(const OnCloseListener& listener) {  // 36:537
    mOnCloseListener = listener;
}

void SearchView::setOnQueryTextFocusChangeListener(const View::OnFocusChangeListener& listener) {  // 36:546
    mOnQueryTextFocusChangeListener = listener;
}

void SearchView::setOnSuggestionListener(const OnSuggestionListener& listener) {  // 36:555
    mOnSuggestionListener = listener;
}

void SearchView::setOnSearchClickListener(const View::OnClickListener& listener) {  // 36:567
    mOnSearchClickListener = listener;
}

std::u16string SearchView::getQueryU16()const {  // 36:577 core, UTF-16 domain
    return mSearchSrcTextView->getText().toUTF16();
}

std::string SearchView::getQuery()const {  // 36:577
    return TextUtils::utf16_utf8(getQueryU16());   // boundary conversion
}

void SearchView::setQuery(const std::string& query, bool submit) {  // 36:589
    mSearchSrcTextView->setText(query);
    if (!query.empty()) {
        Editable& e = mSearchSrcTextView->getText();
        Selection::setSelection(&e, (int)e.length());
        mUserQuery = TextUtils::utf8_utf16(query);   // boundary conversion (public utf8 API)
    }

    // If the query is not empty and submit is requested, submit the query
    if (submit && !query.empty()) {
        onSubmitQuery();
    }
}

void SearchView::setQueryHint(const std::string& hint) {  // 36:612
    mQueryHint = TextUtils::utf8_utf16(hint);   // boundary conversion (public utf8 API)
    updateQueryHint();
}

std::u16string SearchView::getQueryHintU16() const {  // 36:636 core, UTF-16 domain
    if (!mQueryHint.empty()) {
        return mQueryHint;
    } else if (mSearchable != nullptr && mSearchable->getHintId() != 0) {
        return getContext()->getText(mSearchable->getHintId());   // u16 door
    }
    return mDefaultQueryHint;
}

std::string SearchView::getQueryHint()const {  // 36:636
    return TextUtils::utf16_utf8(getQueryHintU16());   // boundary conversion
}

void SearchView::setIconifiedByDefault(bool iconified) {  // 36:660
    if (mIconifiedByDefault == iconified) return;
    mIconifiedByDefault = iconified;
    updateViewsVisibility(iconified);
    updateQueryHint();
}

bool SearchView::isIconfiedByDefault()const {  // 36:675 (deprecated spelling)
    return mIconifiedByDefault;
}

bool SearchView::isIconifiedByDefault()const {  // 36:685
    return mIconifiedByDefault;
}

void SearchView::setIconified(bool iconify) {  // 36:699
    if (iconify) {
        onCloseClicked();
    } else {
        onSearchClicked();
    }
}

bool SearchView::isIconified()const {  // 36:714
    return mIconified;
}

void SearchView::setSubmitButtonEnabled(bool enabled) {  // 36:726
    mSubmitButtonEnabled = enabled;
    updateViewsVisibility(isIconified());
}

bool SearchView::isSubmitButtonEnabled()const {  // 36:736
    return mSubmitButtonEnabled;
}

void SearchView::setQueryRefinementEnabled(bool enable) {  // 36:754
    mQueryRefinement = enable;
    /* AOSP also pushes REFINE_ALL/REFINE_BY_ENTRY into the SuggestionsAdapter
     * when the adapter is that class — TODO(suggestions): the cursor-backed
     * SuggestionsAdapter is not ported. */
}

bool SearchView::isQueryRefinementEnabled()const {  // 36:766
    return mQueryRefinement;
}

void SearchView::setSuggestionsAdapter(Adapter* adapter) {  // 36:776
    mSuggestionsAdapter = adapter;

    mSearchSrcTextView->setAdapter(mSuggestionsAdapter);
}

Adapter* SearchView::getSuggestionsAdapter()const {  // 36:786
    return mSuggestionsAdapter;
}

void SearchView::setMaxWidth(int maxpixels) {  // 36:795
    mMaxWidth = maxpixels;

    requestLayout();
}

int SearchView::getMaxWidth()const {  // 36:809
    return mMaxWidth;
}

void SearchView::onMeasure(int widthMeasureSpec, int heightMeasureSpec) {  // 36:813
    // Let the standard measurements take effect in iconified state.
    if (isIconified()) {
        LinearLayout::onMeasure(widthMeasureSpec, heightMeasureSpec);
        return;
    }

    int widthMode = MeasureSpec::getMode(widthMeasureSpec);
    int width = MeasureSpec::getSize(widthMeasureSpec);

    switch (widthMode) {
    case MeasureSpec::AT_MOST:
        // If there is an upper limit, don't exceed maximum width (explicit or implicit)
        if (mMaxWidth > 0) {
            width = std::min(mMaxWidth, width);
        } else {
            width = std::min(getPreferredWidth(), width);
        }
        break;
    case MeasureSpec::EXACTLY:
        // If an exact width is specified, still don't exceed any specified maximum width
        if (mMaxWidth > 0) {
            width = std::min(mMaxWidth, width);
        }
        break;
    case MeasureSpec::UNSPECIFIED:
        // Use maximum width, if specified, else preferred width
        width = mMaxWidth > 0 ? mMaxWidth : getPreferredWidth();
        break;
    default:
        break;
    }
    widthMode = MeasureSpec::EXACTLY;

    int heightMode = MeasureSpec::getMode(heightMeasureSpec);
    int height = MeasureSpec::getSize(heightMeasureSpec);

    switch (heightMode) {
        case MeasureSpec::AT_MOST:
            height = std::min(getPreferredHeight(), height);
            break;
        case MeasureSpec::UNSPECIFIED:
            height = getPreferredHeight();
            break;
        default:
            break;
    }
    heightMode = MeasureSpec::EXACTLY;

    LinearLayout::onMeasure(MeasureSpec::makeMeasureSpec(width, widthMode),
            MeasureSpec::makeMeasureSpec(height, heightMode));
}

void SearchView::onLayout(bool changed, int left, int top, int right, int bottom) {  // 36:863
    LinearLayout::onLayout(changed, left, top, right, bottom);

    if (changed) {
        // Expand mSearchSrcTextView touch target to be the height of the parent in order to
        // allow it to be up to 48dp.
        getChildBoundsWithinSearchView(mSearchSrcTextView, mSearchSrcTextViewBounds);
        /* AOSP set(left, 0, right, bottom-top) in l,t,r,b; the port's Rect is
         * x,y,w,h. */
        mSearchSrtTextViewBoundsExpanded.set(
                mSearchSrcTextViewBounds.left, 0, mSearchSrcTextViewBounds.width, bottom - top);
        if (mTouchDelegate == nullptr) {
            mTouchDelegate = new UpdatableTouchDelegate(mSearchSrtTextViewBoundsExpanded,
                    mSearchSrcTextViewBounds, mSearchSrcTextView);
            setTouchDelegate(mTouchDelegate);   // View owns/deletes the delegate
        } else {
            mTouchDelegate->setBounds(mSearchSrtTextViewBoundsExpanded, mSearchSrcTextViewBounds);
        }
    }
}

void SearchView::getChildBoundsWithinSearchView(View* view, Rect& rect) {  // 36:883
    view->getLocationInWindow(mTemp);
    getLocationInWindow(mTemp2);
    const int top = mTemp[1] - mTemp2[1];
    const int left = mTemp[0] - mTemp2[0];
    rect.set(left, top, view->getWidth(), view->getHeight());   // port Rect: x,y,w,h
}

int SearchView::getPreferredWidth()const {  // 36:891
    return getContext()->getDimensionPixelSize(R::dimen::search_view_preferred_width);
}

int SearchView::getPreferredHeight()const {  // 36:896
    return getContext()->getDimensionPixelSize(R::dimen::search_view_preferred_height);
}

void SearchView::updateViewsVisibility(bool collapsed) {  // 36:902
    mIconified = collapsed;
    // Visibility of views that are visible when collapsed
    const int visCollapsed = collapsed ? VISIBLE : GONE;
    // Is there text in the query
    const bool hasText = !TextUtils::isEmpty(&mSearchSrcTextView->getText());   // u16: length check, zero transcode

    mSearchButton->setVisibility(visCollapsed);
    updateSubmitButton(hasText);
    mSearchEditFrame->setVisibility(collapsed ? GONE : VISIBLE);

    int iconVisibility;
    if (mCollapsedIcon->getDrawable() == nullptr || mIconifiedByDefault) {
        iconVisibility = GONE;
    } else {
        iconVisibility = VISIBLE;
    }
    mCollapsedIcon->setVisibility(iconVisibility);

    updateCloseButton();
    updateVoiceButton(!hasText);
    updateSubmitArea();
}

bool SearchView::hasVoiceSearch() {  // 36:926
    if (mSearchable != nullptr && mSearchable->getVoiceSearchEnabled()) {
        const Intent* testIntent = nullptr;
        if (mSearchable->getVoiceSearchLaunchWebSearch()) {
            testIntent = mVoiceWebSearchIntent;
        } else if (mSearchable->getVoiceSearchLaunchRecognizer()) {
            testIntent = mVoiceAppSearchIntent;
        }
        if (testIntent != nullptr) {
            /* AOSP resolves a voice-recognition activity through PackageManager;
             * CDROID has no package/activity resolution — no resolver, no voice. */
            return false;
        }
    }
    return false;
}

bool SearchView::isSubmitAreaEnabled() {  // 36:943
    return (mSubmitButtonEnabled || mVoiceButtonEnabled) && !isIconified();
}

void SearchView::updateSubmitButton(bool hasText) {  // 36:948
    int visibility = GONE;
    if (mSubmitButtonEnabled && isSubmitAreaEnabled() && hasFocus()
            && (hasText || !mVoiceButtonEnabled)) {
        visibility = VISIBLE;
    }
    mGoButton->setVisibility(visibility);
}

void SearchView::updateSubmitArea() {  // 36:958
    int visibility = GONE;
    if (isSubmitAreaEnabled()
            && (mGoButton->getVisibility() == VISIBLE
                    || mVoiceButton->getVisibility() == VISIBLE)) {
        visibility = VISIBLE;
    }
    mSubmitArea->setVisibility(visibility);
}

void SearchView::updateCloseButton() {  // 36:968
    const bool hasText = !TextUtils::isEmpty(&mSearchSrcTextView->getText());   // u16: length check, zero transcode
    // Should we show the close button? It is not shown if there's no focus,
    // field is not iconified by default and there is no text in it.
    const bool showClose = hasText || (mIconifiedByDefault && !mExpandedInActionView);
    mCloseButton->setVisibility(showClose ? VISIBLE : GONE);
    Drawable* closeButtonImg = mCloseButton->getDrawable();
    if (closeButtonImg != nullptr) {
        closeButtonImg->setState(hasText ? StateSet::ENABLED_STATE_SET : StateSet::NOTHING);
    }
}

void SearchView::postUpdateFocusedState() {  // 36:980
    post(mUpdateDrawableStateRunnable);
}

void SearchView::updateFocusedState() {  // 36:984
    const bool focused = mSearchSrcTextView->hasFocus();
    const std::vector<int>& stateSet = focused ? StateSet::FOCUSED_STATE_SET : StateSet::NOTHING;
    Drawable* searchPlateBg = mSearchPlate->getBackground();
    if (searchPlateBg != nullptr) {
        searchPlateBg->setState(stateSet);
    }
    Drawable* submitAreaBg = mSubmitArea->getBackground();
    if (submitAreaBg != nullptr) {
        submitAreaBg->setState(stateSet);
    }
    invalidate();
}

void SearchView::onDetachedFromWindow() {  // 36:998
    removeCallbacks(mUpdateDrawableStateRunnable);
    post(mReleaseCursorRunnable);
    LinearLayout::onDetachedFromWindow();
}

void SearchView::onQueryRefine(const std::string& queryText) {  // 36:1009 (@hide)
    setQueryInternal(queryText);
}

bool SearchView::onKeyDown(int keyCode, KeyEvent& event) {  // 36:1040
    if (mSearchable == nullptr) {
        return false;
    }

    // if it's an action specified by the searchable activity, launch the
    // entered query with the action key
    const SearchableInfo::ActionKeyInfo* actionKey = mSearchable->findActionKey(keyCode);
    if ((actionKey != nullptr) && !actionKey->getQueryActionMsg().empty()) {
        // The query rides the intent-extras chain, which is utf8: one
        // conversion at the consumer edge (per action-key press, cold path).
        launchQuerySearch(keyCode, actionKey->getQueryActionMsg(),
                mSearchSrcTextView->getText().toUTF8());
        return true;
    }

    return LinearLayout::onKeyDown(keyCode, event);
}

bool SearchView::onSuggestionsKey(View& v, int keyCode, KeyEvent& event) {  // 36:1114
    // guard against possible race conditions (late arrival after dismiss)
    if (mSearchable == nullptr) {
        return false;
    }
    if (mSuggestionsAdapter == nullptr) {
        return false;
    }
    if (event.getAction() == KeyEvent::ACTION_DOWN && event.hasNoModifiers()) {
        // First, check for enter or search (both of which we'll treat as a "click")
        if (keyCode == KeyEvent::KEYCODE_ENTER || keyCode == KeyEvent::KEYCODE_SEARCH
                || keyCode == KeyEvent::KEYCODE_TAB) {
            int position = mSearchSrcTextView->getListSelection();
            return onItemClicked(position, KeyEvent::KEYCODE_UNKNOWN, std::string());
        }

        // Next, check for left/right moves, which we use to "return" the user to the edit view
        if (keyCode == KeyEvent::KEYCODE_DPAD_LEFT || keyCode == KeyEvent::KEYCODE_DPAD_RIGHT) {
            // give "focus" to text editor, with cursor at the beginning if
            // left key, at end if right key
            const int selPoint = (keyCode == KeyEvent::KEYCODE_DPAD_LEFT)
                    ? 0 : (int)mSearchSrcTextView->length();
            Editable& e = mSearchSrcTextView->getText();
            Selection::setSelection(&e, selPoint);
            mSearchSrcTextView->setListSelection(0);
            mSearchSrcTextView->clearListSelection();
            mSearchSrcTextView->ensureImeVisible(true);

            return true;
        }

        // Next, check for an "up and out" move
        if (keyCode == KeyEvent::KEYCODE_DPAD_UP && 0 == mSearchSrcTextView->getListSelection()) {
            // let ACTV complete the move
            return false;
        }

        // Next, check for an "action key"
        const SearchableInfo::ActionKeyInfo* actionKey = mSearchable->findActionKey(keyCode);
        if (actionKey != nullptr
                && (!actionKey->getSuggestActionMsg().empty()
                        || !actionKey->getSuggestActionMsgColumn().empty())) {
            /* TODO(suggestions): AOSP reads the action message from the
             * suggestions cursor row (getActionKeyMessage, 36:1163-1170);
             * unreachable until the cursor-backed adapter family is ported. */
        }
    }
    return false;
}

CharSequence* SearchView::getDecoratedHint(const std::u16string& hintText) {  // 36:1203
    // If the field is always expanded or we don't have a search hint icon,
    // then don't add the search icon to the hint.
    if (!mIconifiedByDefault || mSearchHintIcon == nullptr) {
        return new String(hintText);
    }

    const int textSize = (int)(mSearchSrcTextView->getTextSize() * 1.25);
    mSearchHintIcon->setBounds(0, 0, textSize, textSize);

    SpannableStringBuilder* ssb =
            new SpannableStringBuilder(u"   " + hintText);
    ssb->setSpan(new ImageSpan(mSearchHintIcon), 1, 2, Spanned::SPAN_EXCLUSIVE_EXCLUSIVE);
    return ssb;
}

void SearchView::updateQueryHint() {  // 36:1219
    // UTF-16 end to end: pool -> member -> decorated CharSequence, no
    // u16->utf8->u16 round trip on the setup path.
    std::u16string hint = getQueryHintU16();
    mSearchSrcTextView->setHint(getDecoratedHint(hint.empty() ? std::u16string() : hint));
}

void SearchView::updateSearchAutoComplete() {  // 36:1227
    mSearchSrcTextView->setDropDownAnimationStyle(0); // no animation
    mSearchSrcTextView->setThreshold(mSearchable->getSuggestThreshold());
    mSearchSrcTextView->setImeOptions(mSearchable->getImeOptions());
    int inputType = mSearchable->getInputType();
    // We only touch this if the input type is set up for text (which it almost certainly
    // should be, in the case of search!)
    if ((inputType & InputType::TYPE_MASK_CLASS) == InputType::TYPE_CLASS_TEXT) {
        // The existence of a suggestions authority is the proxy for "suggestions
        // are available here"
        inputType &= ~InputType::TYPE_TEXT_FLAG_AUTO_COMPLETE;
        if (!mSearchable->getSuggestAuthority().empty()) {
            inputType |= InputType::TYPE_TEXT_FLAG_AUTO_COMPLETE;
            inputType |= InputType::TYPE_TEXT_FLAG_NO_SUGGESTIONS;
        }
    }
    mSearchSrcTextView->setInputType(inputType);
    /* AOSP swaps in a fresh cursor-backed SuggestionsAdapter when the
     * searchable declares a suggestions authority (36:1250-1262) —
     * TODO(suggestions): the cursor-backed adapter family is not ported. */
}

void SearchView::updateVoiceButton(bool empty) {  // 36:1271
    int visibility = GONE;
    if (mVoiceButtonEnabled && !isIconified() && empty) {
        visibility = VISIBLE;
        mGoButton->setVisibility(GONE);
    }
    mVoiceButton->setVisibility(visibility);
}

void SearchView::onTextChanged(CharSequence& newText) {  // 36:1291
    CharSequence& text = mSearchSrcTextView->getText();   // same object as newText (watcher host)
    mUserQuery = text.toUTF16();   // u16 copy only, zero transcode (AOSP: mUserQuery = text)
    const bool hasText = !TextUtils::isEmpty(&text);
    updateSubmitButton(hasText);
    updateVoiceButton(!hasText);
    updateCloseButton();
    updateSubmitArea();
    if (mOnQueryChangeListener.onQueryTextChange && mUserQuery != mOldQueryText) {
        // utf8 listener face: one boundary conversion, gated on real change
        mOnQueryChangeListener.onQueryTextChange(TextUtils::utf16_utf8(mUserQuery));
    }
    mOldQueryText = mUserQuery;
}

void SearchView::onSubmitQuery() {  // 36:1305
    if (TextUtils::getTrimmedLength(&mSearchSrcTextView->getText()) > 0) {
        // utf8 consumer edge (listener face + intent extras): converted once
        // behind the emptiness guard, shared by both consumers below.
        const std::string query = mSearchSrcTextView->getText().toUTF8();
        if (mOnQueryChangeListener.onQueryTextSubmit == nullptr
                || !mOnQueryChangeListener.onQueryTextSubmit(query)) {
            if (mSearchable != nullptr) {
                launchQuerySearch(KeyEvent::KEYCODE_UNKNOWN, std::string(), query);
            }
            mSearchSrcTextView->setImeVisibility(false);
            dismissSuggestions();
        }
    }
}

void SearchView::dismissSuggestions() {  // 36:1319
    mSearchSrcTextView->dismissDropDown();
}

void SearchView::onCloseClicked() {  // 36:1324
    if (TextUtils::isEmpty(&mSearchSrcTextView->getText())) {   // u16: length check, zero transcode
        if (mIconifiedByDefault) {
            // If the app doesn't override the close behavior
            if (mOnCloseListener.onClose == nullptr || !mOnCloseListener.onClose()) {
                // hide the keyboard and remove focus
                clearFocus();
                // collapse the search field
                updateViewsVisibility(true);
            }
        }
    } else {
        mSearchSrcTextView->setText(std::u16string());   // u16 door: clearing, no transcode
        mSearchSrcTextView->requestFocus();
        mSearchSrcTextView->setImeVisibility(true);
    }
}

void SearchView::onSearchClicked() {  // 36:1344
    updateViewsVisibility(false);
    mSearchSrcTextView->requestFocus();
    mSearchSrcTextView->setImeVisibility(true);
    if (mOnSearchClickListener) {
        mOnSearchClickListener(*this);
    }
}

void SearchView::onVoiceClicked() {  // 36:1353
    // guard against possible race conditions
    if (mSearchable == nullptr) {
        return;
    }
    SearchableInfo* searchable = mSearchable;
    /* AOSP launches the web-search / recognizer activity here (36:1358-1373).
     * Voice search is unreachable in the port: the SearchableInfo stub never
     * enables it and there is no activity/package resolution to hand the
     * intent to. */
    if (searchable->getVoiceSearchLaunchWebSearch()) {
        Intent* webSearchIntent = createVoiceWebSearchIntent(*mVoiceWebSearchIntent, searchable);
        getContext()->startActivity(*webSearchIntent);
        delete webSearchIntent;
    } else if (searchable->getVoiceSearchLaunchRecognizer()) {
        Intent* appSearchIntent = createVoiceAppSearchIntent(*mVoiceAppSearchIntent, searchable);
        getContext()->startActivity(*appSearchIntent);
        delete appSearchIntent;
    }
}

void SearchView::onTextFocusChanged() {  // 36:1376
    updateViewsVisibility(isIconified());
    // Delayed update to make sure that the focus has settled down and window focus changes
    // don't affect it. A synchronous update was not working.
    postUpdateFocusedState();
    if (mSearchSrcTextView->hasFocus()) {
        forceSuggestionQuery();
    }
}

void SearchView::onWindowFocusChanged(bool hasWindowFocus) {  // 36:1386
    LinearLayout::onWindowFocusChanged(hasWindowFocus);

    postUpdateFocusedState();
}

void SearchView::onActionViewCollapsed() {  // 36:1397
    setQuery(std::string(), false);
    clearFocus();
    updateViewsVisibility(true);
    mSearchSrcTextView->setImeOptions(mCollapsedImeOptions);
    mExpandedInActionView = false;
}

void SearchView::onActionViewExpanded() {  // 36:1409
    if (mExpandedInActionView) return;

    mExpandedInActionView = true;
    mCollapsedImeOptions = mSearchSrcTextView->getImeOptions();
    mSearchSrcTextView->setImeOptions(mCollapsedImeOptions | EditorInfo::IME_FLAG_NO_FULLSCREEN);
    mSearchSrcTextView->setText(std::string());
    setIconified(false);
}

// SavedState (36:1419-1470) -------------------------------------------------

SearchView::SavedState::SavedState(Parcel& source)
    : BaseSavedState(source) {
    isIconified = source.readBoolean();
}

void SearchView::SavedState::writeToParcel(Parcel& out,int flags) {
    BaseSavedState::writeToParcel(out, flags);
    out.writeBoolean(isIconified);
}

Parcelable* SearchView::onSaveInstanceState() {  // 36:1456
    Parcelable* superState = LinearLayout::onSaveInstanceState();
    SavedState* ss = new SavedState(superState);
    ss->isIconified = isIconified();
    return ss;
}

void SearchView::onRestoreInstanceState(Parcelable& state) {  // 36:1464
    SavedState* ss = dynamic_cast<SavedState*>(&state);
    if (ss == nullptr) {
        LinearLayout::onRestoreInstanceState(state);
        return;
    }
    Parcelable* superState = ss->getSuperState();
    if (superState != nullptr) LinearLayout::onRestoreInstanceState(*superState);
    updateViewsVisibility(ss->isIconified);
    requestLayout();
}

std::string SearchView::getAccessibilityClassName()const {  // 36:1473
    return "SearchView";
}

void SearchView::adjustDropDownSizeAndPosition() {  // 36:1477
    if (mDropDownAnchor->getWidth() > 1) {
        Context* context = getContext();
        const int anchorPadding = mSearchPlate->getPaddingLeft();
        Rect dropDownPadding;
        const bool isLayoutRtlFlag = isLayoutRtl();
        const int iconOffset = mIconifiedByDefault
                ? context->getDimensionPixelSize(R::dimen::dropdownitem_icon_width)
                  + context->getDimensionPixelSize(R::dimen::dropdownitem_text_padding_left)
                : 0;
        Drawable* dropDownBackground = mSearchSrcTextView->getDropDownBackground();
        if (dropDownBackground != nullptr) {   // port guard: AOSP NPEs here
            dropDownBackground->getPadding(dropDownPadding);
        }
        int offset;
        if (isLayoutRtlFlag) {
            offset = - dropDownPadding.left;
        } else {
            offset = anchorPadding - (dropDownPadding.left + iconOffset);
        }
        mSearchSrcTextView->setDropDownHorizontalOffset(offset);
        const int width = mDropDownAnchor->getWidth() + dropDownPadding.left
                /* .width slot = right padding (SearchView.java:1496 reads the field) */
                + dropDownPadding.width + iconOffset - anchorPadding;
        mSearchSrcTextView->setDropDownWidth(width);
    }
}

bool SearchView::onItemClicked(int position, int actionKey, const std::string& actionMsg) {  // 36:1501
    if (mOnSuggestionListener.onSuggestionClick == nullptr
            || !mOnSuggestionListener.onSuggestionClick(position)) {
        launchSuggestion(position, KeyEvent::KEYCODE_UNKNOWN, std::string());
        mSearchSrcTextView->setImeVisibility(false);
        dismissSuggestions();
        return true;
    }
    return false;
}

bool SearchView::onItemSelected(int position) {  // 36:1512
    if (mOnSuggestionListener.onSuggestionSelect == nullptr
            || !mOnSuggestionListener.onSuggestionSelect(position)) {
        rewriteQueryFromSuggestion(position);
        return true;
    }
    return false;
}

void SearchView::rewriteQueryFromSuggestion(int position) {  // 36:1555
    const std::string oldQuery = mSearchSrcTextView->getText().toUTF8();
    /* AOSP reads the selected row through the suggestions cursor
     * (mSuggestionsAdapter.getCursor() + convertToString, 36:1557-1575).
     * TODO(suggestions): without the cursor-backed adapter family the rewrite
     * is unreachable — restore the user's query, the AOSP bad-position
     * fallback. */
    if (mSuggestionsAdapter == nullptr) return;
    setQueryInternal(oldQuery);
}

bool SearchView::launchSuggestion(int position, int actionKey, const std::string& actionMsg) {  // 36:1588
    /* TODO(suggestions): AOSP moves the suggestions cursor to the clicked
     * row and builds the launch intent from its columns. The cursor-backed
     * adapter family is not ported — nothing to launch from. */
    if (mSuggestionsAdapter == nullptr) return false;
    return false;
}

void SearchView::launchIntent(Intent* intent) {  // 36:1605
    if (intent == nullptr) {
        return;
    }
    // AOSP catches ActivityNotFoundException/RuntimeException around the
    // launch; CDROID's startActivity implementations log their own failures.
    getContext()->startActivity(*intent);
}

void SearchView::setQueryInternal(const std::string& query) {  // 36:1622 (private setQuery)
    // Sets the text in the query box, without updating the suggestions
    mSearchSrcTextView->setText(query, true);
    // Move the cursor to the end
    Editable& e = mSearchSrcTextView->getText();
    Selection::setSelection(&e, query.empty() ? 0 : (int)e.length());
}

void SearchView::launchQuerySearch(int actionKey, const std::string& actionMsg,  // 36:1628
        const std::string& query) {
    const std::string action = INTENT_ACTION_SEARCH;
    Intent* intent = createIntent(action, nullptr, std::string(), query, actionKey, actionMsg);
    getContext()->startActivity(*intent);
    delete intent;
}

Intent* SearchView::createIntent(const std::string& action, Uri* data,  // 36:1649
        const std::string& extraData, const std::string& query,
        int actionKey, const std::string& actionMsg) {
    // Now build the Intent
    Intent* intent = new Intent(action);
    intent->addFlags(Intent::FLAG_ACTIVITY_NEW_TASK);
    // We need CLEAR_TOP to avoid reusing an old task that has other activities
    // on top of the one we want. We don't want to do this in in-app search though,
    // as it can be destructive to the activity stack.
    if (data != nullptr) {
        intent->setData(data);
    }
    intent->putExtra(SM_USER_QUERY, TextUtils::utf16_utf8(mUserQuery));   // intent extras are utf8: boundary conversion
    if (!query.empty()) {
        intent->putExtra(SM_QUERY, query);
    }
    if (!extraData.empty()) {
        intent->putExtra(SM_EXTRA_DATA, extraData);
    }
    if (mAppSearchData != nullptr) {
        /* AOSP rides the app search Bundle as a Parcelable extra
         * (SearchManager.APP_DATA); the port's Bundle is not a Parcelable —
         * TODO(bundle-parcel) if an app ever consumes it. */
    }
    if (actionKey != KeyEvent::KEYCODE_UNKNOWN) {
        intent->putExtra(SM_ACTION_KEY, actionKey);
        intent->putExtra(SM_ACTION_MSG, actionMsg);
    }
    if (mSearchable != nullptr && mSearchable->getSearchActivity() != nullptr) {
        intent->setComponent(*mSearchable->getSearchActivity());
    }
    return intent;
}

Intent* SearchView::createVoiceWebSearchIntent(const Intent& baseIntent,  // 36:1681
        SearchableInfo* searchable) {
    Intent* voiceIntent = new Intent(baseIntent);
    ComponentName* searchActivity = searchable->getSearchActivity();
    voiceIntent->putExtra(EXTRA_CALLING_PACKAGE,
            searchActivity == nullptr ? std::string()
                    : searchActivity->flattenToShortString());
    return voiceIntent;
}

Intent* SearchView::createVoiceAppSearchIntent(const Intent& baseIntent,  // 36:1696
        SearchableInfo* searchable) {
    ComponentName* searchActivity = searchable->getSearchActivity();

    // create the necessary intent to set up a search-and-forward operation
    // in the voice search system.
    Intent queryIntent(INTENT_ACTION_SEARCH);
    if (searchActivity != nullptr) {
        queryIntent.setComponent(*searchActivity);
    }
    /* AOSP wraps queryIntent in a PendingIntent (36:1704-1705); the pending
     * intent machinery is not ported — the voice intent keeps the plain
     * forwarding extras only. TODO(voice). */

    // Now build the intent to launch the voice search.
    Intent* voiceIntent = new Intent(baseIntent);

    // Add all of the configuration options supplied by the searchable's metadata
    std::string languageModel = LANGUAGE_MODEL_FREE_FORM;
    std::string prompt;
    std::string language;
    int maxResults = 1;

    Resources& resources = getResources();
    if (searchable->getVoiceLanguageModeId() != 0) {
        languageModel = resources.getString(searchable->getVoiceLanguageModeId());
    }
    if (searchable->getVoicePromptTextId() != 0) {
        prompt = resources.getString(searchable->getVoicePromptTextId());
    }
    if (searchable->getVoiceLanguageId() != 0) {
        language = resources.getString(searchable->getVoiceLanguageId());
    }
    if (searchable->getVoiceMaxResults() != 0) {
        maxResults = searchable->getVoiceMaxResults();
    }
    voiceIntent->putExtra(EXTRA_LANGUAGE_MODEL, languageModel);
    if (!prompt.empty()) voiceIntent->putExtra(EXTRA_PROMPT, prompt);
    if (!language.empty()) voiceIntent->putExtra(EXTRA_LANGUAGE, language);
    voiceIntent->putExtra(EXTRA_MAX_RESULTS, maxResults);
    voiceIntent->putExtra(EXTRA_CALLING_PACKAGE,
            searchActivity == nullptr ? std::string()
                    : searchActivity->flattenToShortString());

    return voiceIntent;
}

Intent* SearchView::createIntentFromSuggestion(Cursor* c, int actionKey,  // 36:1767
        const std::string& actionMsg) {
    /* TODO(suggestions): AOSP reads the SearchManager suggestion columns
     * (intent action/data/id/query/extras, 36:1770-1796) off the cursor row
     * and funnels them into createIntent. The cursor-backed suggestions
     * family is not ported — callers bail before reaching here. */
    (void)actionKey;
    (void)actionMsg;
    if (c == nullptr) return nullptr;
    return nullptr;
}

void SearchView::forceSuggestionQuery() {  // 36:1810
    /* AOSP drives ACTV's package-private doBefore/doAfterTextChanged pair
     * around a forced suggestion round; both are public in the port now. */
    mSearchSrcTextView->doBeforeTextChanged();
    mSearchSrcTextView->doAfterTextChanged();
}

bool SearchView::isLandscapeMode(Context* context) {  // 36:1815
    return context->getResources().getConfiguration().orientation
            == Configuration::ORIENTATION_LANDSCAPE;
}

}//endof namespace
