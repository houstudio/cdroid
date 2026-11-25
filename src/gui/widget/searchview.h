#ifndef __SEARCHVIEW_H__
#define __SEARCHVIEW_H__
#include <core/cdroidefs.h>
#include <widget/linearlayout.h>
#include <widget/autocompletetextview.h>
#include <widget/imageview.h>
#include <view/collapsibleactionview.h>
#include <core/rect.h>
#include <functional>
#include <string>

namespace cdroid{

class SearchableInfo;
class Intent;
class Uri;
class Cursor;
class Bundle;
class Adapter;

/* AOSP android.widget.SearchView (android-36, line refs in comments): a
 * LinearLayout with a query text field (the nested SearchAutoComplete), a
 * search/go button, a voice button and a close button; iconified-by-default
 * for ActionBar collapsible action view usage.
 *
 * PORT SEAMS (everything else is line-faithful):
 *  - Java CharSequence query text crosses the public API as std::string
 *    (UTF-8), same as AutoCompleteTextView; internal query state
 *    (mUserQuery/mOldQueryText and the text-watcher path) is UTF-16, so the
 *    per-keystroke hot path never transcodes. A "null" hint is the empty
 *    string.
 *  - The suggestion infrastructure behind SearchableInfo/CursorAdapter/
 *    SuggestionsAdapter is not ported: setSearchableInfo accepts the
 *    app/searchableinfo.h stub (defaults keep every dependent branch inert),
 *    and the suggestions adapter is typed Adapter* (AOSP: CursorAdapter).
 *    The cursor-rewriting / suggestion-launch bodies keep their AOSP shape
 *    and bail out where they need the cursor (TODO(suggestions) marks them).
 *  - TextView has no public setOnEditorActionListener seam in the port: the
 *    IME-path hook is TextView::onEditorAction(int) and the ENTER-key path is
 *    overridden in SearchAutoComplete::onKeyUp — both call onSubmitQuery(),
 *    exactly what AOSP's mOnEditorActionListener does (36 SearchView.java:
 *    1280-1289). */
class CDROID_PUBLIC_API SearchView : public LinearLayout, public CollapsibleActionView {
public:
    /* AOSP SearchView.OnQueryTextListener (36:205-230): the callbacks return
     * true when THEY consumed the event (SearchView then skips its default). */
    struct CDROID_PUBLIC_API OnQueryTextListener{
        std::function<bool(const std::string&)> onQueryTextSubmit;
        std::function<bool(const std::string&)> onQueryTextChange;
    };

    /* AOSP SearchView.OnCloseListener (36:232-241). */
    struct CDROID_PUBLIC_API OnCloseListener{
        std::function<bool()> onClose;   /* true = consumed, stay expanded */
    };

    /* AOSP SearchView.OnSuggestionListener (36:247-267). */
    struct CDROID_PUBLIC_API OnSuggestionListener{
        std::function<bool(int)> onSuggestionSelect;
        std::function<bool(int)> onSuggestionClick;
    };

    /* AOSP SearchView.SavedState (36:1419-1454). */
    class CDROID_PUBLIC_API SavedState : public BaseSavedState{
    public:
        bool isIconified;
        SavedState(Parcelable* superState):BaseSavedState(superState), isIconified(false){}
        SavedState(Parcel& source);
        void writeToParcel(Parcel& out,int flags)override;
    };

    /* AOSP SearchView$SearchAutoComplete (36:1935-2125), public static class.
     * Registered for inflation under "SearchView$SearchAutoComplete" (the
     * search_view.xml <view class="android.widget.SearchView$SearchAutoComplete">
     * tag; the inflater folds the package prefix — same key scheme as
     * NumberPicker's CustomEditText). */
    class CDROID_PUBLIC_API SearchAutoComplete : public AutoCompleteTextView{
    private:
        int mThreshold;                      // 36:1937
        SearchView* mSearchView = nullptr;   // 36:1938
        bool mHasPendingShowSoftInputRequest = false;   // 36:1940
        Runnable mRunShowSoftInputIfNecessary;
    public:
        SearchAutoComplete(Context* context);
        SearchAutoComplete(Context* context,const AttributeSet* attrs);
        SearchAutoComplete(Context* context,const AttributeSet* attrs,int defStyleAttr);
        SearchAutoComplete(Context* context,const AttributeSet* attrs,int defStyleAttr,int defStyleRes);

        void onFinishInflate()override;                                  // 36:1966
        void setSearchView(SearchView* searchView);                      // 36:1973
        void setThreshold(int threshold)override;                       // 36:1978
        void replaceText(const std::string& text)override;              // 36:1995 (no-op)
        void performCompletion()override;                               // 36:2005 (no-op)
        void onWindowFocusChanged(bool hasWindowFocus)override;         // 36:2013
        void onFocusChanged(bool focused,int direction,Rect* previouslyFocusedRect)override; // 36:2031
        bool enoughToFilter()const override;                            // 36:2042
        bool onKeyPreIme(int keyCode,KeyEvent& event)override;          // 36:2046
        /* CDROID seam for the (un-ported) InputConnection plumbing: the IME
         * action key lands in TextView::onEditorAction, the hardware ENTER
         * path in TextView::onKeyUp — both hook onSubmitQuery like AOSP's
         * OnEditorActionListener (see the class comment). */
        void onEditorAction(int actionCode)override;
        bool onKeyUp(int keyCode,KeyEvent& event)override;
    private:
        friend class SearchView;   // setImeVisibility is package-private in AOSP
        int  getSearchViewTextMinWidthDp()const;                        // 36:2061
        void showSoftInputIfNecessary();                                // 36:2094
        void setImeVisibility(bool visible);                            // 36:2103
        bool isEmpty();                                                 // 36:1986 (getText() is non-const)
    };

private:
    /* AOSP SearchView.UpdatableTouchDelegate (36:1836-1929). */
    class UpdatableTouchDelegate;

private:
    friend class SearchAutoComplete;   // calls the package-private hooks below

    SearchAutoComplete* mSearchSrcTextView;   // 36:112 (child, not owned here)
    View* mSearchEditFrame;                   // 36:114
    View* mSearchPlate;                       // 36:116
    View* mSubmitArea;                        // 36:118
    ImageView* mSearchButton;                 // 36:120
    ImageView* mGoButton;                     // 36:121
    ImageView* mCloseButton;                  // 36:123
    ImageView* mVoiceButton;                  // 36:125
    View* mDropDownAnchor = nullptr;          // 36:126

    UpdatableTouchDelegate* mTouchDelegate = nullptr;   // owned by View::setTouchDelegate
    Rect mSearchSrcTextViewBounds;            // 36:129
    Rect mSearchSrtTextViewBoundsExpanded;    // 36:130
    int mTemp[2];                             // 36:131
    int mTemp2[2];                            // 36:132

    ImageView* mCollapsedIcon;                // 36:135
    Drawable* mSearchHintIcon = nullptr;      // 36:139 (owned)

    int mSuggestionRowLayout = 0;             // 36:142
    int mSuggestionCommitIconResId = 0;       // 36:143

    Intent* mVoiceWebSearchIntent = nullptr;  // 36:146 (owned)
    Intent* mVoiceAppSearchIntent = nullptr;  // 36:147 (owned)

    std::u16string mDefaultQueryHint;         // 36:149; empty == Java null (u16: inflated via TypedArray::getText)

    OnQueryTextListener mOnQueryChangeListener;               // 36:152
    OnCloseListener mOnCloseListener;                         // 36:153
    View::OnFocusChangeListener mOnQueryTextFocusChangeListener; // 36:154
    OnSuggestionListener mOnSuggestionListener;               // 36:155
    View::OnClickListener mOnSearchClickListener;             // 36:156

    bool mIconifiedByDefault = false;         // 36:159
    bool mIconified = false;                  // 36:161
    Adapter* mSuggestionsAdapter = nullptr;   // 36:163 (AOSP CursorAdapter; borrowed)
    bool mSubmitButtonEnabled = false;        // 36:164
    std::u16string mQueryHint;                // 36:165; empty == Java null
    bool mQueryRefinement = false;            // 36:166
    bool mClearingFocus = false;              // 36:168
    int mMaxWidth = 0;                        // 36:169
    bool mVoiceButtonEnabled = false;         // 36:171
    std::u16string mOldQueryText;             // 36:172; u16: pool-native, per-keystroke zero transcode
    std::u16string mUserQuery;                // 36:174; u16: pool-native, per-keystroke zero transcode
    bool mExpandedInActionView = false;       // 36:176
    int mCollapsedImeOptions = 0;             // 36:178

    SearchableInfo* mSearchable = nullptr;    // 36:180 (borrowed)
    Bundle* mAppSearchData = nullptr;         // 36:181 (borrowed, @hide setter)

    Runnable mUpdateDrawableStateRunnable;    // 36:183
    Runnable mReleaseCursorRunnable;          // 36:189

    View::OnClickListener mOnClickListener;           // 36:1014 anonymous
    AdapterView::OnItemClickListener mOnItemClickListener;      // 36:1522
    AdapterView::OnItemSelectedListener mOnItemSelectedListener; // 36:1533
    TextWatcher mTextWatcher;                         // 36:1823 anonymous
    View::OnKeyListener mTextKeyListener;             // 36:1063
public:
    SearchView(Context* context);                                                // 36:269
    SearchView(Context* context,const AttributeSet* attrs);                      // 36:273
    SearchView(Context* context,const AttributeSet* attrs,int defStyleAttr);     // 36:277
    SearchView(Context* context,const AttributeSet* attrs,int defStyleAttr,int defStyleRes); // 36:281
    ~SearchView()override;

    void setSearchableInfo(SearchableInfo* searchable);              // 36:415
    void setAppSearchData(Bundle* appSearchData);                    // 36:437 (@hide)
    void setImeOptions(int imeOptions);                              // 36:449
    int  getImeOptions()const;                                       // 36:460
    void setInputType(int inputType);                                // 36:472
    int  getInputType()const;                                        // 36:482
    bool requestFocus(int direction,Rect* previouslyFocusedRect)override; // 36:488 (@hide)
    /* The override above would hide View::requestFocus() (Java has no
     * name-hiding); pull the defaulted overload back into scope. */
    using View::requestFocus;
    void clearFocus()override;                                       // 36:514 (@hide)
    void setOnQueryTextListener(const OnQueryTextListener& listener);        // 36:528
    void setOnCloseListener(const OnCloseListener& listener);                // 36:537
    void setOnQueryTextFocusChangeListener(const View::OnFocusChangeListener& listener); // 36:546
    void setOnSuggestionListener(const OnSuggestionListener& listener);      // 36:555
    void setOnSearchClickListener(const View::OnClickListener& listener);    // 36:567
    std::string getQuery()const;                                     // 36:577
    void setQuery(const std::string& query,bool submit);             // 36:589
    void setQueryHint(const std::string& hint);                      // 36:612 (@Nullable: empty == null)
    std::string getQueryHint()const;                                 // 36:636
private:
    // Internal UTF-16 form (public std::string faces convert at the edge).
    std::u16string getQueryU16() const;
    std::u16string getQueryHintU16() const;
public:
    void setIconifiedByDefault(bool iconified);                      // 36:660
    bool isIconfiedByDefault()const;                                 // 36:675 (deprecated)
    bool isIconifiedByDefault()const;                                // 36:685
    void setIconified(bool iconify);                                 // 36:699
    bool isIconified()const;                                         // 36:714
    void setSubmitButtonEnabled(bool enabled);                       // 36:726
    bool isSubmitButtonEnabled()const;                               // 36:736
    void setQueryRefinementEnabled(bool enable);                     // 36:754
    bool isQueryRefinementEnabled()const;                            // 36:766
    void setSuggestionsAdapter(Adapter* adapter);                    // 36:776 (AOSP CursorAdapter param)
    Adapter* getSuggestionsAdapter()const;                           // 36:786
    void setMaxWidth(int maxpixels);                                 // 36:795
    int  getMaxWidth()const;                                         // 36:809
    void onActionViewCollapsed()override;                            // 36:1397
    void onActionViewExpanded()override;                             // 36:1409
    std::string getAccessibilityClassName()const override;           // 36:1473
protected:
    void onMeasure(int widthMeasureSpec,int heightMeasureSpec)override;  // 36:813
    void onLayout(bool changed,int left,int top,int right,int bottom)override; // 36:863
    void onDetachedFromWindow()override;                             // 36:998
    bool onKeyDown(int keyCode,KeyEvent& event)override;             // 36:1040
    void onWindowFocusChanged(bool hasWindowFocus)override;          // 36:1386
    Parcelable* onSaveInstanceState()override;                       // 36:1456
    void onRestoreInstanceState(Parcelable& state)override;          // 36:1464
private:
    void getChildBoundsWithinSearchView(View* view,Rect& rect);      // 36:883
    int  getPreferredWidth()const;                                   // 36:891
    int  getPreferredHeight()const;                                  // 36:896
    void updateViewsVisibility(bool collapsed);                      // 36:902
    bool hasVoiceSearch();                                           // 36:926
    bool isSubmitAreaEnabled();                                      // 36:943
    void updateSubmitButton(bool hasText);                           // 36:948
    void updateSubmitArea();                                         // 36:958
    void updateCloseButton();                                        // 36:968
    void postUpdateFocusedState();                                   // 36:980
    void updateFocusedState();                                       // 36:984
    void onQueryRefine(const std::string& queryText);                // 36:1009 (@hide)
    bool onSuggestionsKey(View& v,int keyCode,KeyEvent& event);      // 36:1114
    CharSequence* getDecoratedHint(const std::u16string& hintText);  // 36:1203 (owned; u16: built straight from pool text)
    void updateQueryHint();                                          // 36:1219
    void updateSearchAutoComplete();                                 // 36:1227
    void updateVoiceButton(bool empty);                              // 36:1271
    void onTextChanged(CharSequence& newText);                       // 36:1291 (u16: watcher's CharSequence rides straight in)
    void onSubmitQuery();                                            // 36:1305
    void dismissSuggestions();                                       // 36:1319
    void onCloseClicked();                                           // 36:1324
    void onSearchClicked();                                          // 36:1344
    void onVoiceClicked();                                           // 36:1353
    void onTextFocusChanged();                                       // 36:1376 (package-private)
    void adjustDropDownSizeAndPosition();                            // 36:1477
    bool onItemClicked(int position,int actionKey,const std::string& actionMsg); // 36:1501
    bool onItemSelected(int position);                               // 36:1512
    void rewriteQueryFromSuggestion(int position);                   // 36:1555
    bool launchSuggestion(int position,int actionKey,const std::string& actionMsg); // 36:1588
    void launchIntent(Intent* intent);                               // 36:1605
    void setQueryInternal(const std::string& query);                 // 36:1622 (AOSP private setQuery)
    void launchQuerySearch(int actionKey,const std::string& actionMsg,const std::string& query); // 36:1628
    Intent* createIntent(const std::string& action,Uri* data,const std::string& extraData,
            const std::string& query,int actionKey,const std::string& actionMsg);  // 36:1649 (owned)
    Intent* createVoiceWebSearchIntent(const Intent& baseIntent,SearchableInfo* searchable); // 36:1681
    Intent* createVoiceAppSearchIntent(const Intent& baseIntent,SearchableInfo* searchable); // 36:1696
    Intent* createIntentFromSuggestion(Cursor* c,int actionKey,const std::string& actionMsg); // 36:1767
    void forceSuggestionQuery();                                     // 36:1810
    static bool isLandscapeMode(Context* context);                   // 36:1815
};

}/*endof namespace*/
#endif/*__SEARCHVIEW_H__*/
