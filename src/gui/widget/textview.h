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
#ifndef __TEXTVIEW_H__
#define __TEXTVIEW_H__
#include <core/cdroidefs.h>

#include <memory>
#include <vector>

#include <view/view.h>
#include <core/typeface.h>
#include <widget/scroller.h>
#include <text/spanwatcher.h>
#include <text/parcelablespan.h>   // NoCopySpan (ChangeWatcher ownership)
#include <text/textwatcher.h>
#include <text/textutils.h>
#include <text/spannablestring.h>
#include <text/precomputedtext.h>
#include <text/boringlayout.h>
#include <text/dynamiclayout.h>
#include <text/editable.h>
#include <text/inputfilter.h>
#include <text/method/transformationmethod.h>
#include <text/method/keylistener.h>
#include <content/LocaleList.h>

namespace cdroid {
class Layout;
class CompletionInfo;
class PrecomputesText;
class AccessibilityNodeInfo;
class Editor;
class MovementMethod;
class URLSpan;
class InputFilter;
class Editable;
class InputConnection;
class InputMethodManager;
class CDROID_PUBLIC_API TextView : public View{
    friend class Editor;   // Editor drives TextView's editing UX and reaches its internals
private:
    static constexpr int NO_POINTER_ID = -1;
    static constexpr int DEFAULT_TYPEFACE = -1;
    static constexpr int SANS = 1;
    static constexpr int SERIF= 2;
    static constexpr int MONOSPACE = 3;
    static constexpr int VERY_WIDE = 1024 * 1024;
    static constexpr int CHANGE_WATCHER_PRIORITY = 100;
    static constexpr int OFFSET_MAPPING_SPAN_PRIORITY = 200;
    static constexpr int ANIMATED_SCROLL_GAP = 250;
    static constexpr int KEY_EVENT_NOT_HANDLED = 0;
    static constexpr int KEY_EVENT_HANDLED = -1;
    static constexpr int KEY_DOWN_HANDLED_BY_KEY_LISTENER = 1;
    static constexpr int KEY_DOWN_HANDLED_BY_MOVEMENT_METHOD = 2;
    class Marquee;
    class CharWrapper;
    class ChangeWatcher;
public:
    static constexpr int AUTO_SIZE_TEXT_TYPE_NONE = 0;
    static constexpr int AUTO_SIZE_TEXT_TYPE_UNIFORM = 1;
    class Drawables;
    enum BufferType {
        NORMAL, SPANNABLE, EDITABLE
    };
    DECLARE_UIEVENT(bool, OnEditorActionListener, TextView&, int, KeyEvent&);
private:
    static constexpr int LINES = 1;
    static constexpr int EMS = LINES;
    static constexpr int PIXELS = 2;
    static constexpr int SIGNED = 2;
    static constexpr int DECIMAL = 4;
    static constexpr int MAX_LENGTH_FOR_SINGLE_LINE_EDIT_TEXT = 5000;
    static constexpr int MARQUEE_FADE_NORMAL=0;
    static constexpr int MARQUEE_FADE_SWITCH_SHOW_ELLIPSIS =1;
    static constexpr int MARQUEE_FADE_SWITCH_SHOW_FADE =2;
    static constexpr int DEFAULT_AUTO_SIZE_MIN_TEXT_SIZE_IN_SP=12;
    static constexpr int DEFAULT_AUTO_SIZE_MAX_TEXT_SIZE_IN_SP = 112;
    static constexpr int DEFAULT_AUTO_SIZE_GRANULARITY_IN_PX = 1;
    static constexpr float UNSET_AUTO_SIZE_UNIFORM_CONFIGURATION_VALUE = -1.f;
    int mGravity;
    int mMaximum;
    int mMinimum;
    int mMaxMode;
    int mMinMode;
    int mMaxWidth;
    int mMinWidth;
    int mOldMaximum;
    int mOldMaxMode;
    int mMaxWidthMode;
    int mMinWidthMode;
    int mDesiredHeightAtMeasure;
    int mShadowColor;
    int mDeferScroll;
    int mAutoSizeTextType;
    float mShadowRadius, mShadowDx, mShadowDy;
    float mSpacingMult;
    float mSpacingAdd;
    int mBreakStrategy = Layout::BREAK_STRATEGY_SIMPLE;
    int mHyphenationFrequency = Layout::HYPHENATION_FREQUENCY_NONE;
    int mJustificationMode = Layout::JUSTIFICATION_MODE_NONE;
    int mTextSizeUnit = -1;   // AOSP TextView.java:864 (-1 = unset)
    // Packed bools (uint32_t bitfield group — 27 bits of one 4-byte unit);
    // all private, declared together. Deterministic ones are zeroed/set in the
    // ctor (C++14 bitfields carry no NSDMI).
    uint32_t mUseBoundsForWidth : 1;
    uint32_t mShiftDrawingOffsetForStartOverhang : 1;
    uint32_t mHideHint : 1;
    uint32_t mSingleLine : 1;
    uint32_t mIncludePad : 1;
    uint32_t mHorizontallyScrolling : 1;
    uint32_t mNeedsAutoSizeText : 1;
    uint32_t mRestartMarquee : 1;
    uint32_t mUserSetTextScaleX : 1;
    uint32_t mHighlightPathBogus : 1;
    uint32_t mHighlightPathsBogus : 1;
    uint32_t mUseFallbackLineSpacing : 1; // Android: targetSdk >= P default
    uint32_t mHasPresetAutoSizeValues : 1;
    uint32_t mPreDrawRegistered : 1;
    uint32_t mPreDrawListenerDetached : 1;
    uint32_t mTextSetFromXmlOrResourceId : 1;
    uint32_t mAllowTransformationLengthChange : 1;
    uint32_t mLinksClickable : 1;
    uint32_t mCursorVisible : 1;
    uint32_t mListenerChanged : 1;   // AOSP TextView.java:874 (explicit setKeyListener latches)
    uint32_t mIsPrimePointerFromHandleView : 1;
    uint32_t mPreventDefaultMovement : 1;
    uint32_t mImeIsConsumingInput : 1;
    uint32_t mCursorVisibleFromAttr : 1;
    uint32_t mLocalesChanged : 1;
    uint32_t mUseLocalePreferredLineHeightForMinimum : 1;
    // AOSP TextView.java:986: the spell-checker locale cache's null-sentinel
    // flag (false = the Locale above is not yet meaningful).
    uint32_t mHasSpellCheckerLocale : 1;
    // This is used to reflect the current user preference for changing font weight and making text
    // more bold.
    int mLastInputSource=InputDevice::SOURCE_TOUCHSCREEN;
    int mPrimePointerId=NO_POINTER_ID;
    // AOSP TextView.java:863: an explicit setTextLocale(s) (or the textLocale
    // attr) stops onConfigurationChanged from re-applying the process default.
    // AOSP TextView.java:889-891 (FLAG_FIX_LINE_HEIGHT_FOR_LOCALE): the
    // minimum-line-height family. Owned copies (Java aliases the caller's
    // FontMetrics object).
    std::unique_ptr<Paint::FontMetrics> mMinimumFontMetrics;
    std::unique_ptr<Paint::FontMetrics> mLocalePreferredFontMetrics;
    // AOSP TextView.java:986: @Nullable volatile cache of the spell checker's
    // locale (null until the text-services update runs; the flag is the null).
    Locale mSpellCheckerLocaleCache;
    int mAutoLinkMask;
    int mGesturePreviewHighlightStart=-1;
    int mGesturePreviewHighlightEnd=-1;
    int mLineBreakStyle;
    int mLineBreakWordStyle;
    TextPaint mTextPaint;
    Paint *mGesturePreviewHighlightPaint = nullptr;
    Spannable::Factory mSpannableFactory;
    Editable::Factory mEditableFactory;
    /* The factories' GC-compensation (see the ctor comment in textview.cc):
     * strips the framework's own lifetime-fragile watcher records from a
     * freshly wrapped buffer, while their owners are still alive. */
    static void stripFragileWatcherRecords(Spannable* wrapped);
    ViewTreeObserver::OnPreDrawListener mOnPreDrawListener;

    cdroid::RefPtr<ColorStateList> mTextColor;
    cdroid::RefPtr<ColorStateList> mHintTextColor;
    cdroid::RefPtr<ColorStateList> mLinkTextColor;
    int mCurTextColor;
    int mCurHintTextColor;
    int mHighlightColor;
    // android-36: the InPx trio starts UNSET (-1) — getters report -1 until
    // auto-size is configured (CTS AutoSizeUniform_getSetAutoSizeTextDefaults;
    // the old un-initialized members returned heap garbage).
    int mAutoSizeMinTextSizeInPx = -1;
    int mAutoSizeMaxTextSizeInPx = -1;
    int mAutoSizeStepGranularityInPx = -1;
    std::vector<int>mAutoSizeTextSizesInPx;
    std::vector<TextWatcher>mListeners;
    std::vector<InputFilter*> mFilters;
    InputFilter::LengthFilter* mSingleLineLengthFilter = nullptr;
    // XML android:maxLength — same owned-member ownership as above: setFilters
    // borrows every filter, so the XML heap filter needs an owner (reviewer
    // 56 Fix12: the borrowed-filter fix left this allocation unfreed).
    InputFilter::LengthFilter* mMaxLengthFilter = nullptr;
    Drawables* mDrawables;
    Marquee* mMarquee;
    CharWrapper* mCharWrapper;
    mutable Drawable* mCursorDrawable;
    // AOSP TextView.mCursorDrawableRes (TextView.java:1017): the
    // textCursorDrawable resource id read from XML/theme in the ctor
    // (TextView.java:1543); inflated lazily by getTextCursorDrawable() so the
    // theme tint (?attr/colorControlActivated) resolves against the live theme.
    int mCursorDrawableRes = 0;
    Editor* mEditor = nullptr;
    MovementMethod* mMovement = nullptr;
    TextUtils::TruncateAt mEllipsize;
    int  mMarqueeFadeMode;
    int  mMarqueeRepeatLimit;
    int  mLastLayoutDirection;
    int64_t mLastScroll;
    Cairo::RefPtr<Path> mHighlightPath;
    Paint mHighlightPaint;
    BoringLayout* mSavedLayout;
    BoringLayout* mSavedHintLayout;
    Layout* mSavedMarqueeModeLayout;
    const TextDirectionHeuristic* mTextDir;
    Scroller*mScroller;
    BoringLayout::Metrics* mBoring;
    BoringLayout::Metrics* mHintBoring;
private:
    /* Owner arena for every Layout built for this view (upstream leans on GC).
     * The layout slots — mLayout/mHintLayout (protected above) and the
     * mSaved* caches — are raw observers that freely alias one another
     * (nullLayouts adopts, makeSingleLayout's useSaved path parks, the
     * marquee branch builds a second one), so per-slot ownership is not
     * expressible. Instead: ownLayout() registers each freshly built object
     * (dedupe-guarded — replaceOrMake hands back the same object), the slots
     * just move raw pointers, sweepUnreferencedLayouts() drops heap entries no
     * slot references, and the heap's destruction frees the rest. Public API
     * is unchanged (getLayout() keeps returning a raw pointer). */
    std::vector<std::unique_ptr<Layout>> mLayoutHeap;
    /* AOSP builds this per a11y node-init and lets GC reclaim it (GC = porting
     * debt in C++); AccessibilityNodeInfo::addAction only borrows the pointer,
     * so the TextView owns it — rebuilt per call to follow the live locale. */
    std::unique_ptr<AccessibilityNodeInfo::AccessibilityAction> mImeEnterA11yAction;
    void ownLayout(Layout* layout);
    void sweepUnreferencedLayouts();

    int getActionIdForEnterEvent()const;
    bool shouldAdvanceFocusOnEnter()const;
    bool isDirectionalNavigationKey(int keyCode)const;
    // Android: doKeyDown — shared key-down logic for onKeyDown/onKeyMultiple.
    int doKeyDown(int keyCode, KeyEvent& event, KeyEvent* otherEvent);

    // Android TextView statics (TextView.java:7747/7867) — InputType classification.
    static bool isPasswordInputType(int inputType);
    static bool isVisiblePasswordInputType(int inputType);
    static bool isMultilineInputType(int type);

    void initView();
    InputMethodManager* getInputMethodManager();
    void setTextInternal(CharSequence* text);
    void setHintInternal(CharSequence* hint);
    bool setupAutoSizeUniformPresetSizesConfiguration();
    void validateAndSetAutoSizeTextTypeUniformConfiguration(float autoSizeMinTextSizeInPx,
            float autoSizeMaxTextSizeInPx, float autoSizeStepGranularityInPx);
    void clearAutoSizeConfiguration();
    std::vector<int> cleanupAutoSizePresetSizes(std::vector<int>&presetValues);
    bool setupAutoSizeText();
    void setTypefaceFromAttrs(Typeface* typeface,const std::string& familyName,
           int typefaceIndex,int style,int weight);
    void resolveStyleAndSetTypeface(Typeface* typeface,int style,int weight);
    void setRelativeDrawablesIfNeeded(Drawable* start, Drawable* end);///
    Layout::Alignment getLayoutAlignment()const;
    void applyCompoundDrawableTint();
    void registerForPreDraw();
    void unregisterForPreDraw();
    int  getVerticalOffset(bool forceNormal);
    int  getBottomVerticalOffset(bool forceNormal);
    void updateTextColors();
    int findLargestTextSizeWhichFits(const RectF& availableSpace);
    bool suggestedSizeFitsInSpace(int suggestedSizeInPx,const RectF& availableSpace);
    int  getDesiredHeight();
    int  getDesiredHeight(Layout* layout, bool cap);
    void getInterestingRect(Rect& r, int line);
    void convertFromViewportToContentCoordinates(Rect&);

    void checkForResize();
    void checkForRelayout();
    bool isShowingHint()const;
    bool bringTextIntoView();
    void autoSizeText();
    bool compressText(float width);
    static int desired(Layout*,bool);
    int  getBoxHeight(Layout* l);
    void prepareDrawableForDisplay(Drawable*d);

    void setSelectGesturePreviewHighlight(int start, int end);
    void setDeleteGesturePreviewHighlight(int start, int end);
    void setGesturePreviewHighlight(int start, int end, int color);
    void clearGesturePreviewHighlight();
    bool hasGesturePreviewHighlight()const;

    void setInputTypeFromEditor();
    void setKeyListenerOnly(KeyListener* input);
    // AOSP TextView.changeListenerLocaleTo (TextView.java:4577): re-resolve
    // the field's KeyListener for a new locale unless the app set one
    // explicitly (mListenerChanged).
    void changeListenerLocaleTo(const Locale* locale);
    // AOSP TextView.getCustomLocaleForKeyListenerOrNull (TextView.java:7933):
    // @null = keep the locale-independent listener; otherwise the first IME
    // hint locale. Returned by value — the empty Locale is the null (the
    // LocaleList convention for Java null).
    Locale getCustomLocaleForKeyListenerOrNull();
    // AOSP TextView.getTextServicesLocale(boolean)/updateTextServicesLocale*
    // (TextView.java:13690-13889): the text-services locale chain. The async
    // update collapses to a no-op — the TextServicesManager dependency is not
    // ported, so the cache stays null and getTextServicesLocale(false) falls
    // back to Locale.getDefault() exactly as AOSP does without a TSM.
    Locale getTextServicesLocale(bool allowNullLocale);
    void updateTextServicesLocaleAsync();
    void updateTextServicesLocaleLocked();
    // AOSP TextView.getResolvedMinimumFontMetrics (TextView.java:10916): the
    // explicit minimum, else the locale-preferred metrics when the flag is
    // set, else null. (Owned by the TextView; AOSP hands the mutable object
    // straight to BoringLayout.isBoring, so the return is non-const.)
    Paint::FontMetrics* getResolvedMinimumFontMetrics();
    // Android TextView.setFilters(Editable, InputFilter[]) — installs the filters on the
    // Editable, prepending the key listener when it is itself an InputFilter. mEditor
    // mUndoInputFilter is not ported yet → DEFERRED.
    void setFilters(Editable* e, const std::vector<InputFilter*>& filters);
    void fixFocusableAndClickableSettings();
    void createEditorIfNeeded();
    void assumeLayout();
    bool isAutoSizeEnabled()const;
    bool isMarqueeFadeEnabled()const;
    void startStopMarquee(bool start);
    void updateCursorVisibleInternal();
    float getHorizontalFadingEdgeStrength(float position1, float position2);
    void setInputTypeSingleLine(bool singleLine);
    void applySingleLine(bool singleLine, bool applyTransformation, bool changeMaxLines,bool changeMaxLength);
    void restartMarqueeIfNeeded();
    void invalidateCursor(int a, int b, int c);
    void setRawTextSize(float size, bool shouldRequestLayout);
    void setTextSizeInternal(int unit, float size, bool shouldRequestLayout);
    // AOSP TextView.java:4741 — null context falls to the system resources.
    const DisplayMetrics& getDisplayMetricsOrSystem() const;
    void applyTextAppearance(class TextAppearanceAttributes *atts);
    void setText(CharSequence* text, BufferType type, bool notifyBefore, int oldlen);
    void sendBeforeTextChanged(CharSequence& text, int start, int before, int after);
    void removeIntersectingNonAdjacentSpans(int,int,const SpanFilter&type);
    void removeAdjacentSuggestionSpans(int pos);
    void sendAfterTextChanged(Editable& text);
    void spanChange(Spanned& buf,const ParcelableSpan* what, int oldStart, int newStart, int oldEnd, int newEnd);
    void sendOnTextChanged(CharSequence& text, int start, int before, int after);
protected:
    // (the old Cairo::RefPtr<Cairo::FontFace> mTypeFace dead member is gone —
    // zero references tree-wide; setTypeface keeps only what it uses)
    Layout* mLayout;
    Layout* mHintLayout;
    TransformationMethod* mTransformation;
    CharSequence*mText;
    CharSequence*mHint;
    Spannable*mSpannable;
    bool mFreezesText = false;   // AOSP TextView.mFreezesText (Java default false)
    // android-36 mTextSelectHandle{,Left,Right} + their res ids — owned.
    Drawable* mTextSelectHandle = nullptr;
    Drawable* mTextSelectHandleLeft = nullptr;
    Drawable* mTextSelectHandleRight = nullptr;
    int mTextSelectHandleRes = 0;
    int mTextSelectHandleLeftRes = 0;
    int mTextSelectHandleRightRes = 0;
    // android-36 TextView.java:870-871 — the caller's typeface (pre-adjust
    // view) and the configuration bold-text adjustment applied on top of it.
    // AOSP's field is a STRONG Java reference; the sp slot is the port
    // translation (set into the view = kept alive past cache eviction).
    sp<Typeface> mOriginalTypeface;
    int mFontWeightAdjustment = Configuration::FONT_WEIGHT_ADJUSTMENT_UNDEFINED;
    PrecomputedText* mPrecomputed;
    CharSequence*mTransformed;
    ChangeWatcher* mChangeWatcher;
    BufferType mBufferType = BufferType::NORMAL;
    virtual bool getDefaultEditable()const;
    // android-36 TextView.java:9140-9142 — the class default movement method;
    // TextView returns null (bufferType machinery), EditText overrides with
    // ArrowKeyMovementMethod.
    virtual MovementMethod* getDefaultMovementMethod()const;
    bool textCanBeSelected()const;
    void invalidateCursorPath();
    void invalidateCursor();
    void invalidateRegion(int start, int end, bool invalidateCursor);
    Cairo::RefPtr<cdroid::Path>getUpdatedHighlightPath();
    void drawableStateChanged()override;
    bool verifyDrawable(Drawable* who)const override;
    void onMeasure(int widthMeasureSpec, int heightMeasureSpec)override;
    bool supportsAutoSizeText()const;
    bool isPaddingOffsetRequired()const override;
    bool setFrame(int l, int t, int w, int h)override;
    int getLeftPaddingOffset()override;
    int getTopPaddingOffset()override;
    int getBottomPaddingOffset()override;
    int getRightPaddingOffset()override;
    bool canMarquee()const;
    void startMarquee();
    void stopMarquee();
    virtual void onTextChanged(CharSequence& text, int start, int lengthBefore, int lengthAfter);
    virtual void onSelectionChanged(int selStart, int selEnd);
    void updateAfterEdit();
    CharSequence* removeSuggestionSpans(CharSequence* text);
    void handleTextChanged(CharSequence& buffer, int start, int before, int after);
    void onAttachedToWindow()override;
    void onDetachedFromWindowInternal()override;
    std::vector<int> onCreateDrawableState(int)override;
    void onConfigurationChanged(Configuration& newConfig)override;
    bool onPreDraw();
    virtual void onDraw(Canvas& canvas) override;
    void stopTextActionMode();
    float convertToLocalHorizontalCoordinate(float x);
    static void removeParcelableSpans(Spannable* spannable, int start, int end);
    // Hook invoked by Editor::drawCursor to paint the caret. Override to customize
    // the caret appearance (the blink cadence and geometry are owned by Editor).
    virtual int getHorizontalOffsetForDrawables()const;
    void onLayout(bool changed, int left, int top, int w, int h)override;
    void onFocusChanged(bool focused, int direction, Rect* previouslyFocusedRect)override;
    void onWindowFocusChanged(bool hasWindowFocus)override;
    void onVisibilityChanged(View& changedView, int visibility)override;
    void viewClicked(class InputMethodManager*);
    void resetResolvedDrawables()override;
    int viewportToContentHorizontalOffset();
    int viewportToContentVerticalOffset();
    float getLeftFadingEdgeStrength()override;
    float getRightFadingEdgeStrength()override;
    void setTransformationMethodInternal(TransformationMethod*method,bool updateText);
    Layout* makeSingleLayout(int wantWidth, BoringLayout::Metrics* boring, int ellipsisWidth,
        Layout::Alignment alignment, bool shouldEllipsize, TextUtils::TruncateAt effectiveEllipsize, bool useSaved);
public:
    TextView(Context*ctx);   // AOSP TextView(Context)
    TextView(Context*ctx,const AttributeSet*attrs);
    TextView(Context*ctx,const AttributeSet* attrs,int defStyleAttr);
    ~TextView()override;
    void setAutoSizeTextTypeWithDefaults(int autoSizeTextType);
    void setAutoSizeTextTypeUniformWithConfiguration(int autoSizeMinTextSize,
        int autoSizeMaxTextSize, int autoSizeStepGranularity, int unit);
    void setAutoSizeTextTypeUniformWithPresetSizes(const std::vector<int>& presetSizes, int unit);
    int getAutoSizeTextType()const;
    int getAutoSizeStepGranularity()const;
    int getAutoSizeMinTextSize()const;
    int getAutoSizeMaxTextSize()const;
    std::vector<int> getAutoSizeTextAvailableSizes()const;
    void setEnabled(bool);
    // The sp pair is AOSP's Java-reference semantics verbatim: a face
    // handed in or out is a STRONG reference (raw args/locals keep
    // compiling through sp's implicit ctor; add .get() where a raw
    // pointer is genuinely wanted).
    void setTypeface(sp<Typeface> tf);
    void setTypeface(sp<Typeface> tf,int style);///
    sp<Typeface> getTypeface()const;
    int getTypefaceStyle() const;
    /* AOSP TextView.setFontVariationSettings (TextView.java:5538) /
     * getFontVariationSettings (:5213) — delegates to the TextPaint; an
     * effective change rebuilds the layouts. The @Nullable string maps to
     * the port's empty-string convention. */
    bool setFontVariationSettings(const std::string& fontVariationSettings);
    std::string getFontVariationSettings()const;
    /* AOSP static TextView.getTextColors(Context, TypedArray)
     * (TextView.java:13563): null attrs preserves the pre-removal NPE (the
     * CTS null leg rides it); the passed array is otherwise ignored — AOSP
     * re-obtains the TextView filter array itself — resolving textColor
     * with the textAppearance fallback. The CTS's older 3-arg
     * getTextColor(Context, TypedArray, int) maps here (API removed
     * upstream, null contract preserved). */
    static std::shared_ptr<ColorStateList> getTextColors(Context* context, class TypedArray* attrs);
    void setText(int resid);
    void setText(int resid, BufferType type);
    virtual void setText(const std::string&txt);
    virtual void setText(const std::u16string&txt);   // u16 door (inflation path, no transcode)
    /* AOSP setText(CharSequence): a borrowed, copied form — the exact match
       that keeps unary setText(<CharSequence lvalue>) calls unambiguous now
       that both the utf8 and u16 overloads exist (CharSequence converts to
       either). */
    void setText(const CharSequence& txt);
    virtual void setText(CharSequence* txt);
    virtual void setText(CharSequence* text, BufferType type);
    void setText(const std::vector<char16_t>&text, int start, int len);
    void setTextKeepState(CharSequence* text, BufferType type);
    void append(const CharSequence& text);
    void append(const CharSequence& text, int start, int end);
    virtual CharSequence& getText();
    int length()const;
    CharSequence* getTransformed()const;
    Editable* getEditableText()const;
    Editor* getEditor();
    // Android: movement method — arrow/nav/scroll handling delegated here.
    void setMovementMethod(MovementMethod* movement);
    MovementMethod* getMovementMethod() const { return mMovement; }
    void setTextCursorDrawable(Drawable*);
    void setTextCursorDrawable(int drawableResId);
    Drawable* getTextCursorDrawable()const;
    void setTextAppearance(int resId);
    void setTextAppearance(Context*,int resId);
    void setHint(int resid);
    virtual void setHint(const std::string&txt);
    virtual void setHint(const std::u16string&txt);   // u16 door (inflation path, no transcode)
    /* AOSP setHint(CharSequence): a borrowed, copied form. Also the exact
       match that keeps setHint(getText()) unambiguous now that both the
       utf8 and u16 overloads exist (CharSequence converts to either). */
    void setHint(const CharSequence& hint);
    virtual void setHint(CharSequence*);
    CharSequence* getHint()const;
    bool bringPointIntoView(int offset);
    bool moveCursorToVisibleOffset();
    void computeScroll()override;
    bool isSuggestionsEnabled()const;
    bool canSelectText()const;
    bool canSelectAllText()const;
    bool canCut()const;
    bool canCopy()const;
    bool canReplace()const;
    bool canPaste()const;
    bool canPasteAsPlainText()const;
    bool selectAllText();
    int getSelectionStart()const;
    int getSelectionEnd()const;
    int getSelectionStartTransformed() const;
    int getSelectionEndTransformed() const;
    bool hasSelection()const;
    // AOSP setFreezesText/getFreezesText (TextView.java:7197/:7210) — the
    // freezesText gate decides whether onSaveInstanceState carries the text.
    // EditText overrides the getter to hard-true (EditText.java:154).
    void setFreezesText(bool freezesText);
    virtual bool getFreezesText()const;
    /* AOSP TextView.java:8490-8524 — the inline error API. setError
     * displays the message in a popup while the view has focus (and takes
     * the error compound drawable slot); the CharSequence door TRANSFERS
     * (Editor copies through TextUtils::stringOrSpannedString and deletes
     * the input — the no-GC translation of Java's borrow). resetError-
     * ChangedFlag/hideErrorIfUnchanged are the AOSP @hide pair (:9932/
     * :9945) that take the error down when the user types. */
    CharSequence* getError();
    void setError(const std::string& error);
    void setError(const std::string& error, Drawable* icon);
    void setError(CharSequence* error);
    void setError(CharSequence* error, Drawable* icon);
    void resetErrorChangedFlag();
    void hideErrorIfUnchanged();
    class SavedState;   // defined after the class (AOSP's static inner class)
    /* android-36 TextView.java:5405-5434 — the PrecomputedText parameter
     * pair: snapshot the paint + line-break/direction/hyphenation state,
     * and re-apply it. */
    PrecomputedText::Params getTextMetricsParams();
    void setTextMetricsParams(const PrecomputedText::Params& params);
    Parcelable* onSaveInstanceState()override;      // AOSP public (TextView.java:7055)
    void onRestoreInstanceState(Parcelable& state)override;   // :7125
    // Accessibility text-traversal hooks (android-36 TextView.java:16099+):
    // iterable text = mText, selection mirrors the real Selection spans, and
    // LINE/PAGE granularities resolve against the current Layout.
    std::string getIterableTextForAccessibility()override;
    TextSegmentIterator* getIteratorForGranularity(int granularity)override;
    int getAccessibilitySelectionStart()const override;
    int getAccessibilitySelectionEnd()const override;
    bool isAccessibilitySelectionExtendable()const override;
    void setAccessibilitySelection(int start, int end)override;
    void prepareForExtendedAccessibilitySelection()override;
private:
    void requestFocusOnNonEditableSelectableText();
    void ensureIterableTextForAccessibilitySelectable();
public:
    bool hasOverlappingRendering()const override;
    std::string getSelectedText()const;
    // Text context menu (align android.R.id.*; Editor.java/TextView.java:15179).
    // Clipboard stays out of scope here: copy/cut/paste are stubs, selectAll is live.
    bool onKeyShortcut(int keyCode, KeyEvent& event) override;
    bool onTextContextMenuItem(int id);
    bool performLongClick()override;
    // Android public API — touch→offset, cursor visibility, IME-on-focus,
    // select-all-on-focus, batch editing (all delegate to Editor when editable).
    int  getOffsetForPosition(float x, float y);
    int getLineAtCoordinate(float y);
    int getLineAtCoordinateUnclamped(float y);
    int getOffsetAtCoordinate(int line, float x);
    void setCursorVisible(bool visible);
    bool isCursorVisible()const;
    bool isCursorVisibleFromAttr()const;
    void setShowSoftInputOnFocus(bool show);
    bool getShowSoftInputOnFocus()const;
    void setSelectAllOnFocus(bool selectAll);
    bool isTextSelectable()const;
    void setTextIsSelectable(bool selectable);
    bool isTextEditable()const;
    bool isTextAutofillable() const;
    bool didTouchFocusSelect() const;
    void cancelLongPress()override;
    bool onTrackballEvent(MotionEvent& event)override;
    void setScroller(Scroller* s);
    void beginBatchEdit();
    void endBatchEdit();
    void onBeginBatchEdit();
    void onEndBatchEdit();
    bool onPrivateIMECommand(const std::string,const Bundle*);
    void setAllCaps(bool allCaps);
    bool isAllCaps() const;
    virtual void setSingleLine(bool single);
    bool isSingleLine()const;
    bool hasPasswordTransformationMethod()const;
    void setBreakStrategy(int breakStrategy);
    int getBreakStrategy()const;
    void setHyphenationFrequency(int hyphenationFrequency);
    int getHyphenationFrequency()const;
    void setAutoLinkMask(int mask);
    int getAutoLinkMask()const;
    void setLinksClickable(bool whether);
    bool getLinksClickable()const;
    void setKeyListener(KeyListener* input);
    KeyListener* getKeyListener()const;
    void setInputType(int inputType);
    void setRawInputType(int inputType);
    int  getInputType()const;
    int getImeOptions()const;
    bool isInputMethodTarget()const;
    void setImeOptions(int imeOptions);
    /* android-36 TextView.java:8153-8173 / :8306-8318 — the IME action
     * label/id and private IME options ride the Editor's InputContentType
     * (created lazily). The label is borrowed (AOSP aliases the caller's). */
    void setImeActionLabel(CharSequence* label, int actionId);
    CharSequence* getImeActionLabel() const;
    int getImeActionId() const;
    void setPrivateImeOptions(const std::string& type);
    std::string getPrivateImeOptions() const;   // empty = Java null
    /* android-36 TextView.java:8414-8445 — the EditorInfo extras bundle:
     * lazy on getInputExtras(true), populated from an <input-extras> XML by
     * setInputExtras (a missing resource throws where AOSP NPEs). */
    void setInputExtras(int xmlResId);
    Bundle* getInputExtras(bool create);
    /* android-36 TextView.onResolvePointerIcon (TextView.java:9576-9593):
     * hand over a ClickableSpan under a mouse hover, I-beam over selectable
     * or editable text, else the base arm. */
    PointerIcon* onResolvePointerIcon(MotionEvent& event, int pointerIndex) override;
    // android-36 TextView.java:5837-5840 — every URLSpan over the text.
    std::vector<URLSpan*> getUrls() const;
    /* AOSP TextView.onEditorAction(actionCode): the IME's action key lands here
     * (in-process stand-in for InputConnection.performEditorAction). Virtual:
     * widgets override instead of installing a listener (e.g. NumberPicker
     * clears focus on IME_ACTION_DONE). */
    virtual void onEditorAction(int actionCode);
    // AOSP TextView.setOnEditorActionListener (TextView.java:8288): lazily
    // create the Editor + InputContentType and store the listener — the
    // fire path lives in onEditorAction(int).
    void setOnEditorActionListener(const OnEditorActionListener& l);
    // Sets the languages the user is supposed to switch to (an empty list
    // clears the hint — Java null maps to LocaleList::getEmptyLocaleList()).
    void setImeHintLocales(const LocaleList& hintLocales);
    LocaleList getImeHintLocales() const;
    // AOSP TextView minimum-font-metrics family (TextView.java:5057/5069,
    // FLAG_FIX_LINE_HEIGHT_FOR_LOCALE). The setter takes a borrowed snapshot
    // and keeps an owned copy (Java aliases the caller's object).
    void setMinimumFontMetrics(const Paint::FontMetrics* minimumFontMetrics);
    const Paint::FontMetrics* getMinimumFontMetrics() const;
    // AOSP TextView.java:5090/5110: use the locale-preferred line height as
    // the minimum line height (ignored when a custom minimum was set).
    bool isLocalePreferredLineHeightForMinimumUsed() const;
    void setLocalePreferredLineHeightForMinimumUsed(bool flag);
    // AOSP TextView.java:13819/13858: the locale text services (word iterator
    // / spell checker) should use — the spell checker settings, the IME's
    // locale, or the system default. @hide in AOSP.
    Locale getTextServicesLocale();
    Locale getSpellCheckerLocale();
    bool isAnyPasswordInputType()const;   // Android TextView (TextView.java:7862)
    void setFilters(const std::vector<InputFilter*>& filters);
    std::vector<InputFilter*> getFilters();
    // Android TextView.setSpannableFactory / setEditableFactory: replace the factory
    // used to wrap a buffer into a Spannable / Editable inside setText (BufferType
    // SPANNABLE / EDITABLE). The factory MUST return a freshly-owned object (default:
    // new SpannableString / new SpannableStringBuilder, which copy the source); setText
    // adopts the result and frees the source — see the copy-and-orphan handling there.
    void setSpannableFactory(const Spannable::Factory& factory);
    void setEditableFactory(const Editable::Factory& factory);
    int getLineHeight()const;
    void setLineHeight(int height);
    void setLineHeight(int unit, float height);
    void setLineBreakStyle(int lineBreakStyle);
    int getLineBreakStyle()const;
    void setLineBreakWordStyle(int lineBreakWordStyle);
    int getLineBreakWordStyle()const;
    void setTextSize(float size);
    void setTextSize(int unit, float size);
    float getTextSize()const;
    // AOSP TextView.java:4783 — the unit the developer's textSize was defined
    // in (resource or setTextSize(int,float) argument). -1 = never set.
    int getTextSizeUnit()const;
    /* TextView's registry adds "textSize" (the string form reflects onto
     * setTextSize in AOSP). Base resolution via the View chain. */
    const Property* ofProperty(const std::string& propertyName) const override;
    float getScaledTextSize() const;
    float getTextScaleX()const;
    void setTextScaleX(float);
    void setElegantTextHeight(bool elegant);
    bool isElegantTextHeight()const;
    void setFallbackLineSpacing(bool);
    bool isFallbackLineSpacing()const;
    float getLetterSpacing() const;
    void setLetterSpacing(float letterSpacing);
    void setFontFeatureSettings(const std::string& fontFeatureSettings);
    std::string getFontFeatureSettings() const;
    Locale getTextLocale() const;                     // AOSP TextView.java:4564
    const LocaleList& getTextLocales() const;         // AOSP TextView.java:4573
    void setTextLocale(const Locale& locale);         // AOSP TextView.java:4620
    void setTextLocales(const LocaleList& locales);   // AOSP TextView.java:4641
    void setJustificationMode(int justificationMode);
    int getJustificationMode() const;
    void setUseBoundsForWidth(bool useBoundsForWidth);
    bool getUseBoundsForWidth() const { return mUseBoundsForWidth; }
    void setShiftDrawingOffsetForStartOverhang(bool shift);
    bool getShiftDrawingOffsetForStartOverhang() const { return mShiftDrawingOffsetForStartOverhang; }
    void setTextColor(int color);
    void setTextColor(const cdroid::RefPtr<ColorStateList>& colors);
    Layout* getLayout()const;
    Layout* getHintLayout()const;
    void setShadowLayer(float radius, float dx, float dy, int color);
    float getShadowRadius()const;
    float getShadowDx()const;
    float getShadowDy()const;
    int getShadowColor()const;
    const TextPaint& getPaint()const;
    int getPaintFlags() const;
    /* android-36 TextView.java:3944-4110 — select-handle drawables. The
     * @NonNull faces throw on null (Preconditions NPE contract), the resId
     * faces on 0 (checkArgument IAE); stored drawables are owned and the
     * res slot clears when an object is set. Rendering rides Editor's
     * loadHandleDrawables, not ported. */
    void setTextSelectHandle(Drawable* textSelectHandle);
    void setTextSelectHandle(int textSelectHandleRes);
    void setTextSelectHandleLeft(Drawable* textSelectHandleLeft);
    void setTextSelectHandleLeft(int textSelectHandleLeftRes);
    void setTextSelectHandleRight(Drawable* textSelectHandleRight);
    void setTextSelectHandleRight(int textSelectHandleRightRes);
    Drawable* getTextSelectHandle() const { return mTextSelectHandle; }
    Drawable* getTextSelectHandleLeft() const { return mTextSelectHandleLeft; }
    Drawable* getTextSelectHandleRight() const { return mTextSelectHandleRight; }
    void setPaintFlags(int);
    void setLineSpacing(float add, float mult);
    float getLineSpacingMultiplier()const;
    float getLineSpacingExtra()const;

    void setPadding(int left, int top, int right, int bottom)override;
    void setPaddingRelative(int start, int top, int end, int bottom)override;
    void setFirstBaselineToTopHeight(int firstBaselineToTopHeight);
    void setLastBaselineToBottomHeight(int lastBaselineToBottomHeight);
    int getFirstBaselineToTopHeight();
    int getLastBaselineToBottomHeight();

    void setIncludeFontPadding(bool includepad);
    bool getIncludeFontPadding()const;
    void setMarqueeRepeatLimit(int marqueeLimit);
    int  getMarqueeRepeatLimit() const;
    TextUtils::TruncateAt getEllipsize() const;
    virtual void setEllipsize(TextUtils::TruncateAt ellipsize);

    const cdroid::RefPtr<ColorStateList> getTextColors()const;
    int getCurrentTextColor()const;
    void setHighlightColor(int color);
    int getHighlightColor()const;
    void setHintTextColor(int color);
    void setHintTextColor(const cdroid::RefPtr<ColorStateList>& colors);
    const cdroid::RefPtr<ColorStateList> getHintTextColors()const;
    int getCurrentHintTextColor()const;
    void setLinkTextColor(int color);
    void setLinkTextColor(const cdroid::RefPtr<ColorStateList>& colors);
    const cdroid::RefPtr<ColorStateList> getLinkTextColors()const;
    void setMinWidth(int minPixels);
    int getMinWidth()const;
    void setMaxWidth(int maxPixels);
    int getMaxWidth()const;
    void setWidth(int pixels);

    int getMinHeight()const;
    void setMinHeight(int minPixels);
    void setMaxLines(int maxLines);
    int getMaxLines()const;
    void setMinLines(int minLines);
    int getMinLines()const;
    int getMaxHeight()const;
    void setMaxHeight(int maxPixels);
    void setHeight(int pixels);
    void setLines(int lines);
    void setMinEms(int minEms);
    int getMinEms()const;
    void setMaxEms(int maxEms);
    int getMaxEms()const;
    void setEms(int ems);
    int getLineCount()const;
    void getFocusedRect(Rect& r)override;
    int getLineBounds(int line, Rect&bounds);
    int getBaseline()override;
    int getBaselineOffset();
    int getGravity()const;
    void setGravity(int gravity);
    void setHorizontallyScrolling(bool whether);
    bool isHorizontallyScrollable()const;
    bool getHorizontallyScrolling()const;
    void setSelected(bool selected)override;
    TransformationMethod* getTransformationMethod()const;
    void setTransformationMethod(TransformationMethod*);
    // Android TextView offset-mapping helpers (TextView.java:10386/15827/15842).
    // True when the transformed text implements OffsetMapping (length-altering
    // TransformationMethod such as password). Used by movement/Editor.
    bool isOffsetMappingAvailable()const;
    int transformedToOriginal(int offset, int strategy)const;
    int originalToTransformed(int offset, int strategy)const;
    virtual int getCompoundPaddingLeft()const;
    virtual int getCompoundPaddingRight()const;
    virtual int getCompoundPaddingTop()const;
    virtual int getCompoundPaddingBottom()const;
    int getExtendedPaddingTop();
    int getExtendedPaddingBottom();
    virtual int getCompoundPaddingStart();
    virtual int getCompoundPaddingEnd();
    int getTotalPaddingLeft();
    int getTotalPaddingRight();
    int getTotalPaddingStart();
    int getTotalPaddingEnd();
    int getTotalPaddingTop();
    int getTotalPaddingBottom();

    void setCompoundDrawablePadding(int pad);
    int getCompoundDrawablePadding()const;
    std::vector<Drawable*>getCompoundDrawables()const;
    std::vector<Drawable*> getCompoundDrawablesRelative() const;
    void setCompoundDrawableTintList(const cdroid::RefPtr<ColorStateList>& tint);
    const cdroid::RefPtr<ColorStateList> getCompoundDrawableTintList()const;
    void drawableHotspotChanged(float x,float y)override;
    void setCompoundDrawableTintMode(int tintMode);
    int getCompoundDrawableTintMode()const;
    void jumpDrawablesToCurrentState()override;
    void invalidateDrawable(Drawable& drawable)override;
    void setCompoundDrawables(Drawable* left,Drawable* top,Drawable* right,Drawable*bottom);
    void setCompoundDrawablesWithIntrinsicBounds(Drawable* left,Drawable* top,Drawable* right,Drawable*bottom);
    void setCompoundDrawablesWithIntrinsicBounds(int left,int top,int right,int bottom);
    void setCompoundDrawablesRelative(Drawable* start, Drawable* top, Drawable* end, Drawable* bottom);
    void setCompoundDrawablesRelativeWithIntrinsicBounds(Drawable* start, Drawable* top, Drawable* end, Drawable* bottom);
    void setCompoundDrawablesRelativeWithIntrinsicBounds(int start, int top, int end, int bottom);
    int computeHorizontalScrollRange()override;
    int computeVerticalScrollRange()override;

    void addTextChangedListener(const TextWatcher& watcher);
    void removeTextChangedListener(const TextWatcher& watcher);
    const TextDirectionHeuristic*getTextDirectionHeuristic()const;
    void onResolveDrawables(int layoutDirection)override;
    bool isFromPrimePointer(MotionEvent& event, bool fromHandleView);
    bool onTouchEvent(MotionEvent& event)override;
    bool onKeyDown(int keyCode, KeyEvent& event)override;
    bool onKeyUp(int keyCode, KeyEvent& event)override;
    /* override (const matches View's virtual): the pre-fix declaration hid
     * the base's non-const virtual instead of overriding it, so View*
     * dispatch never reached this body. */
    bool onCheckIsTextEditor() const override;
    virtual void onCommitCompletion(CompletionInfo* completion);
    bool useDynamicLayout() const;
    void nullLayouts();
    void updateLineBreakConfigFromTextAppearance(bool isLineBreakStyleSpecified,
            bool isLineBreakWordStyleSpecified, int lineBreakStyle, int lineBreakWordStyle);
    void makeNewLayout(int wantWidth, int hintWidth, BoringLayout::Metrics* boring,
                    BoringLayout::Metrics* hintBoring,int ellipsisWidth, bool bringIntoView);

    std::string getAccessibilityClassName()const override;
    void onPopulateAccessibilityEventInternal(AccessibilityEvent& event)override;
    void onInitializeAccessibilityEventInternal(AccessibilityEvent& event)override;
    void onInitializeAccessibilityNodeInfoInternal(AccessibilityNodeInfo& info)override;
    bool performAccessibilityActionInternal(int action, Bundle* arguments)override;
    void sendAccessibilityEventInternal(int eventType)override;
    void sendAccessibilityEventUnchecked(AccessibilityEvent& event)override;
};

//////////////////////////////////////////////////////////////////////////////////////////////////////////////

class CDROID_PUBLIC_API TextView::Drawables {
public:
    enum{
        LEFT  = 0,
        TOP   = 1,
        RIGHT = 2,
        BOTTOM= 3
    };
    enum{
        DRAWABLE_NONE = -1,
        DRAWABLE_RIGHT= 0,
        DRAWABLE_LEFT = 1
    };
private:
    friend class TextView;
    friend class Editor;   // Java package-private field access (getErrorX/Y read the sizes)
    Drawable* mShowing[4];
    Drawable* mDrawableStart, *mDrawableEnd, *mDrawableError, *mDrawableTemp;
    Drawable* mDrawableLeftInitial, *mDrawableRightInitial;
    bool mIsRtlCompatibilityMode;
    bool mOverride;
    bool mHasTint;
    cdroid::RefPtr<ColorStateList> mTintList;
    int mTintMode;
    int mDrawableSizeTop, mDrawableSizeBottom, mDrawableSizeLeft, mDrawableSizeRight;
    int mDrawableSizeStart, mDrawableSizeEnd, mDrawableSizeError, mDrawableSizeTemp;

    int mDrawableWidthTop, mDrawableWidthBottom, mDrawableHeightLeft, mDrawableHeightRight;
    int mDrawableHeightStart, mDrawableHeightEnd, mDrawableHeightError, mDrawableHeightTemp;
    int mDrawablePadding;
    int mDrawableSaved = DRAWABLE_NONE;
    Rect mCompoundRect;
private:
    void applyErrorDrawableIfNeeded(int layoutDirection);
public:
    Drawables(Context*ctx);
    ~Drawables();
    bool hasMetadata()const;
    bool resolveWithLayoutDirection(int layoutDirection);
    void setErrorDrawable(Drawable* dr, TextView* tv);
};
class CDROID_PUBLIC_API TextView::Marquee {
private:
    static constexpr  float MARQUEE_DELTA_MAX = 0.07f;
    static constexpr  int MARQUEE_DELAY = 1200;
    static constexpr  int MARQUEE_DP_PER_SECOND = 30;

    static constexpr  int MARQUEE_STOPPED = 0x0;
    static constexpr  int MARQUEE_STARTING= 0x1;
    static constexpr  int MARQUEE_RUNNING = 0x2;
    friend TextView;
    TextView* mView;
    Choreographer*mChoreographer;
    int mStatus ;//= MARQUEE_STOPPED;
    float mPixelsPerMs;
    float mMaxScroll;
    float mMaxFadeScroll;
    float mGhostStart;
    float mGhostOffset;
    float mFadeStop;
    int mRepeatLimit;

    float mScroll;
    int64_t mLastAnimationMs;
    Choreographer::FrameCallback mTickCallback;
    Choreographer::FrameCallback mStartCallback;
    Choreographer::FrameCallback mRestartCallback;

private:
    void resetScroll();
public:
    Marquee(TextView* v);
    ~Marquee();
    void tick();
    void stop();
    void start(int repeatLimit);
    float getGhostOffset()const { return mGhostOffset; }
    float getScroll()const { return mScroll; }
    float getMaxFadeScroll()const { return mMaxFadeScroll; }
    bool shouldDrawLeftFade()const { return mScroll <= mFadeStop; }
    bool shouldDrawGhost()const { return (mStatus == MARQUEE_RUNNING) && (mScroll > mGhostStart); }
    bool isRunning()const{ return mStatus == MARQUEE_RUNNING; }
    bool isStopped()const{ return mStatus == MARQUEE_STOPPED; }
};

class CDROID_PUBLIC_API TextView::CharWrapper:public CharSequence{//, GetChars, GraphicsOperations {
private:
    std::vector<char16_t> mChars;
    int mStart, mLength;
    friend TextView;
public:
    CharWrapper(const std::vector<char16_t>&chars, int start, int len);
    ~CharWrapper()override;
    void set(const std::vector<char16_t>& chars, int start, int len);
    size_t length() const override{
        return mLength;
    }
    int charAt(int off) const override;
    String* toString() const override;
    std::string toUTF8() const override;
    std::u16string toUTF16() const override;
    CharSequence* subSequence(int start, int end) const override;
    void getChars(int start, int end, char16_t* buf, int off) const override;
    // Contiguous window view (charAt(i) == mChars[mStart + i]).
    const char16_t* u16data() const override { return mChars.data() + mStart; }
    void drawText(Canvas& c, int start, int end, float x, float y, Paint& p);
    void drawTextRun(Canvas& c, int start, int end,
            int contextStart, int contextEnd, float x, float y, bool isRtl, Paint& p);
    float measureText(int start, int end, Paint& p);
    int getTextWidths(int start, int end, float* widths, Paint& p);
    float getTextRunAdvances(int start, int end, int contextStart, int contextEnd,
            bool isRtl, float* advances, int advancesIndex,Paint& p);
    int getTextRunCursor(int contextStart, int contextEnd, bool isRtl,
            int offset, int cursorOpt, Paint& p);
};

// NoCopySpan base is required by the span ownership model: ChangeWatcher is
// allocated once per TextView and re-installed on every spannable setText, so
// the Spannable container must treat it as BORROWED. Without it the owned-span
// sweep in ~SpannableStringInternal deletes the live member whenever a
// buffer-replacing setText frees the previous Editable, and the next setText
// re-installs the dangling pointer (crash later in replace()'s watcher
// snapshot). Same recipe as the watcher-family fix 37a8edce3.
class CDROID_PUBLIC_API TextView::ChangeWatcher:virtual public TextWatcher,virtual public SpanWatcher,virtual public NoCopySpan {
private:
    CharSequence* mBeforeText;
    TextView*mTV;
public:
    ChangeWatcher(TextView*tv);
    // TextWatcher callbacks are wired by assigning the inherited std::function
    // members (beforeTextChanged/onTextChanged/afterTextChanged) in the ctor —
    // see textview.cc. (Defining same-named methods here would hide them.)
    void onSpanChanged(Spannable& buf,const ParcelableSpan* what, int s, int e, int st, int en)override;
    void onSpanAdded(Spannable& buf, const ParcelableSpan* what, int s, int e)override;
    void onSpanRemoved(Spannable& buf, const ParcelableSpan* what, int s, int e)override;
};

/* AOSP TextView.SavedState (TextView.java:16215): selStart/selEnd, the text
 * (only while freezesText), frozenWithFocus, error, editorState. error rides
 * live now (setError ported); editorState stays a null sentinel — it is the
 * Editor's UndoManager/UndoInputFilter state (Editor.java:623) and the undo
 * subsystem is deferred by ruling. */
class CDROID_PUBLIC_API TextView::SavedState:public View::BaseSavedState {
public:
    int selStart = -1;
    int selEnd = -1;
    bool frozenWithFocus = false;
    CharSequence* text = nullptr;      // owned (the freezesText copy)
    CharSequence* error = nullptr;     // owned (the stringOrSpannedString copy)
    Parcelable* editorState = nullptr; // owned; always null (undo deferred)
    explicit SavedState(Parcelable* superState) : View::BaseSavedState(superState) {}
    explicit SavedState(Parcel& in);
    ~SavedState() override;
    void writeToParcel(Parcel& out, int flags) override;
};

}  // namespace cdroid

#endif  //__TEXTVIEW_H__
