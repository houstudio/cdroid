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
#ifndef __AUTOCOMPLETETEXTVIEW_H__
#define __AUTOCOMPLETETEXTVIEW_H__
#include <core/cdroidefs.h>
#include <widget/edittext.h>
#include <widget/filterable.h>
#include <widget/listpopupwindow.h>
#include <memory>
#include <functional>

namespace cdroid{

class ContextThemeWrapper;

/* AOSP android.widget.AutoCompleteTextView (A12 base, android-36 reviewed:
 * only the predictive-back machinery differs and is skipped — CDROID has no
 * OnBackInvokedDispatcher; KEYCODE_ESCAPE joined the BACK path and is
 * absorbed). An editable text view that shows completion suggestions in a
 * drop-down while the user types; the list comes from a Filterable adapter.
 *
 * Java CharSequence text crosses this port's API as std::string (UTF-8) and
 * completionHint "null" maps to the EMPTY string (no optional here).
 *
 * OWNERSHIP: mAdapter/mFilter/mValidator are BORROWED (AOSP contract: the
 * caller manages the adapter). mPopup/mHintView are owned. The adapter must
 * outlive this view and any in-flight filter round; detach via
 * setAdapter(nullptr) — the dtor deliberately does NOT unregister its
 * observer copy (a dead view's copy is a no-op via the alive flag, matching
 * AOSP's "leak a small Observer").
 * NOTE for the app-facing setOnDismissListener: do NOT delete this view
 * inside the listener — the infra still runs code after it (see
 * docs/menu-popup-dismiss-ownership.md; listpopupwindow.cc dismiss tail). */
class CDROID_PUBLIC_API AutoCompleteTextView:public EditText{
public:
    /* AOSP AutoCompleteTextView.Validator: makes sure the text entered in
     * this TextView complies with a format; when the user leaves with an
     * invalid value performValidation() asks it to fix the text. */
    class Validator{
    public:
        virtual ~Validator() = default;
        virtual bool isValid(const std::string& text) const = 0;
        virtual std::string fixText(const std::string& invalidText) const = 0;
    };
    /* AOSP AutoCompleteTextView.OnDismissListener (single callback). */
    using OnDismissListener = std::function<void()>;
private:
    static constexpr int EXPAND_MAX = 3;               // AOSP:105

    /* Liveness for every callback installed on OTHER objects (the popup's
     * dismiss chain, the adapter's observer copy, the Filter's result
     * listener) rides the BASE View liveness handle (getAliveFlag): a dead
     * view no-ops instead of dangling — the port's stand-in for AOSP's GC
     * pinning (WeakReference PopupDataSetObserver). The dtor flips the base
     * token early, covering the ~ViewGroup child-removal window. */

    Context* mPopupContext;            // AOSP:108 (owned only when wrapped below)
    bool mOwnsPopupContext = false;
    ListPopupWindow* mPopup;           // AOSP:111 (owned)
    View::OnClickListener mWrapped;    // PassThroughClickListener.mWrapped (AOSP:1471)

    std::string mHintText;             // AOSP:115; empty == Java null (seam)
    TextView* mHintView = nullptr;     // AOSP:117 (OWNED: ListPopupWindow never frees prompt views)
    int mHintResource;                 // AOSP:118

    Adapter* mAdapter = nullptr;       // AOSP:120 (BORROWED)
    Filter* mFilter = nullptr;         // AOSP:121 (BORROWED, owned by the adapter)
    int mThreshold;                    // AOSP:122

    int mDropDownAnchorId;             // AOSP:124
    AdapterView::OnItemClickListener mItemClickListener;        // AOSP:126
    AdapterView::OnItemSelectedListener mItemSelectedListener;  // AOSP:127

    bool mDropDownDismissedOnCompletion = true;  // AOSP:129
    int mLastKeyCode = KeyEvent::KEYCODE_UNKNOWN; // AOSP:131

    TextWatcher mAutoCompleteTextWatcher;  // MyWatcher (AOSP:132); callbacks set in ctor
    bool mOpenBefore = false;              // MyWatcher.mOpenBefore (AOSP:889)

    Validator* mValidator = nullptr;   // AOSP:134 (BORROWED)
    bool mBlockCompletion = false;     // AOSP:137
    bool mPopupCanBeUpdated = true;    // AOSP:141

    DataSetObserver mObserver;         // PopupDataSetObserver (AOSP:144), value + alive flag
    bool mObserverInstalled = false;   // "mObserver != null" gate (AOSP:772)
    OnDismissListener mOnDismissListener;   // app-facing copy behind the guarded wrap
private:
    void onClickImpl();                                      // AOSP:327
    void performCompletion(View* selectedView, int position, long id); // AOSP:1046
    void updateDropDownForFilter(int count);                 // AOSP:1125
    /* TODO(IME): InputMethodManager.displayCompletions / CompletionInfo are
     * not ported — kept as a no-op to preserve the AOSP call structure. */
    void buildImeCompletions();                              // AOSP:1333
public:
    AutoCompleteTextView(Context* ctx);
    AutoCompleteTextView(Context* ctx, const AttributeSet* attrs);
    AutoCompleteTextView(Context* ctx, const AttributeSet* attrs, int defStyleAttr);
    AutoCompleteTextView(Context* ctx, const AttributeSet* attrs, int defStyleAttr, int defStyleRes);
    /** AOSP five-arg ctor: popupTheme is nullable — null keeps the view's
     *  own context for the popup (as does an unset popupTheme attribute). */
    AutoCompleteTextView(Context* ctx, const AttributeSet* attrs, int defStyleAttr,
                         int defStyleRes, const Resources::Theme* popupTheme); // AOSP:227
    ~AutoCompleteTextView() override;

    /* Pull the whole TextView setText overload family back into scope: the
     * two-arg overload below would otherwise hide it all (Java has no
     * name-hiding). The filter parameter deliberately has no default. */
    using EditText::setText;

    void setOnClickListener(const OnClickListener& listener) override;   // AOSP:320
    void setCompletionHint(const std::string& hint);                    // AOSP:346 (empty == null)
    std::string getCompletionHint() const;                              // AOSP:374

    int getDropDownWidth() const;                                       // AOSP:390
    void setDropDownWidth(int width);                                   // AOSP:405
    int getDropDownHeight() const;                                      // AOSP:421
    void setDropDownHeight(int height);                                 // AOSP:436
    int getDropDownAnchor() const;                                      // AOSP:447
    void setDropDownAnchor(int id);                                     // AOSP:460
    Drawable* getDropDownBackground();                                  // AOSP:473
    void setDropDownBackgroundDrawable(Drawable* d);                    // AOSP:484
    void setDropDownBackgroundResource(int id);                         // AOSP:495
    void setDropDownVerticalOffset(int offset);                         // AOSP:506
    int getDropDownVerticalOffset() const;                              // AOSP:518
    void setDropDownHorizontalOffset(int offset);                       // AOSP:529
    int getDropDownHorizontalOffset() const;                            // AOSP:541
    void setDropDownAnimationStyle(int animationStyle);                 // AOSP:558
    int getDropDownAnimationStyle() const;                              // AOSP:570
    bool isDropDownAlwaysVisible() const;                               // AOSP:579
    void setDropDownAlwaysVisible(bool dropDownAlwaysVisible);          // AOSP:597
    bool isDropDownDismissedOnCompletion() const;                       // AOSP:606
    void setDropDownDismissedOnCompletion(bool dropDownDismissedOnCompletion); // AOSP:619

    int getThreshold() const;                                           // AOSP:634
    virtual void setThreshold(int threshold);                           // AOSP:652 (Java public = virtual)

    void setOnItemClickListener(const AdapterView::OnItemClickListener& l);      // AOSP:666
    void setOnItemSelectedListener(const AdapterView::OnItemSelectedListener& l);// AOSP:676
    AdapterView::OnItemClickListener getItemClickListener() const;        // AOSP:689 @Deprecated
    AdapterView::OnItemSelectedListener getItemSelectedListener() const;  // AOSP:702 @Deprecated
    AdapterView::OnItemClickListener getOnItemClickListener() const;      // AOSP:712
    AdapterView::OnItemSelectedListener getOnItemSelectedListener() const;// AOSP:722
    void setOnDismissListener(const OnDismissListener& dismissListener);  // AOSP:731

    Adapter* getAdapter() const;                                         // AOSP:748
    /** AOSP `<T extends ListAdapter & Filterable> setAdapter(T)` is a
     *  compile-time bound; the port discovers it at runtime — a non
     *  Filterable adapter keeps the drop-down un-filtered (LOGW). */
    void setAdapter(Adapter* adapter);                                   // AOSP:771

    bool onKeyPreIme(int keyCode, KeyEvent& event) override;             // AOSP:790 (+A36 ESCAPE)
    bool onKeyUp(int keyCode, KeyEvent& event) override;                 // AOSP:816
    bool onKeyDown(int keyCode, KeyEvent& event) override;               // AOSP:843

    /* Length counts CHARACTERS (TextView::length()), never UTF-8 bytes —
     * a CJK char must still count as one against the threshold. */
    virtual bool enoughToFilter() const;                                 // AOSP:878 ("You can override")
    void refreshAutoCompleteResults();          // AOSP:943 (final: non-virtual)
    bool isPopupShowing() const;                                        // AOSP:968

    void clearListSelection();                                          // AOSP:988
    void setListSelection(int position);                                // AOSP:997
    int getListSelection() const;                                       // AOSP:1011

    virtual void performCompletion();                                   // AOSP:1035 (Java public = virtual)
    /* TODO(CompletionInfo): only forward-declared (textview.h) — AOSP
     * performs mPopup->performItemClick(completion->getPosition()). */
    void onCommitCompletion(CompletionInfo* completion) override;       // AOSP:1040

    bool isPerformingCompletion() const;                                // AOSP:1084
    void setText(const std::string& text, bool filter);                 // AOSP:1094

    /* Filter.FilterListener face (AOSP implements the interface; the port
     * routes the Filter's result listener through this virtual). */
    virtual void onFilterComplete(int count);                           // AOSP:1121

    void onWindowFocusChanged(bool hasWindowFocus) override;            // AOSP:1152
    void dismissDropDown();                                             // AOSP:1203 (imm part TODO(IME))
    void showDropDownAfterLayout();                                     // AOSP:1229
    void ensureImeVisible(bool visible);                                // AOSP:1247
    bool isInputMethodNotNeeded() const;                                // AOSP:1261
    int getInputMethodMode() const;                                     // AOSP:1279
    void setInputMethodMode(int mode);                                  // AOSP:1295
    void showDropDown();                                                // AOSP:1302
    void setForceIgnoreOutsideTouch(bool forceIgnoreOutsideTouch);      // AOSP:1329

    /* Package-private in AOSP; SearchView::forceSuggestionQuery drives
     * both (36 SearchView.java:1810-1813) - public here, same-package
     * access has no C++ equivalent. */
    void doBeforeTextChanged();   // AOSP:924 (package-private hidden API)
    void doAfterTextChanged();    // AOSP:933 (package-private hidden API)

    void setValidator(Validator* validator);                            // AOSP:1371
    Validator* getValidator() const;                                    // AOSP:1382
    virtual void performValidation();                                   // AOSP:1393

    std::string getAccessibilityClassName() const override;             // AOSP:1413
protected:
    /* Seam: AOSP returns a CharSequence that may carry style spans; the
     * std::string port flattens styled results to plain text. */
    virtual std::string convertSelectionToString(void* selectedItem);   // AOSP:980
    virtual void performFiltering(const std::string& text, int keyCode);// AOSP:1026
    virtual void replaceText(const std::string& text);                  // AOSP:1111
    Filter* getFilter() const;                                          // AOSP:1408

    void onDisplayHint(int hint) override;                              // AOSP:1160
    void onFocusChanged(bool focused, int direction, Rect* previouslyFocusedRect) override; // AOSP:1172
    void onAttachedToWindow() override;                                 // AOSP:1190
    void onDetachedFromWindow() override;                               // AOSP:1195
    bool setFrame(int left, int top, int width, int height) override;   // AOSP:1213 (CDROID w/h params)
};

}//endof namespace
#endif/*__AUTOCOMPLETETEXTVIEW_H__*/