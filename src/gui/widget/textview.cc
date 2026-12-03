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
#include <set>
#include <text/String.h>
#include <widget/editor.h>
#include <widget/editorinfo.h>
#include <widget/accessibilityiterators.h>
#include <widget/textview.h>
#include <animation/property.h>   // textSize registry entry (bottom of this TU)
#include <core/app.h>
#include <content/clipboardmanager.h>
#include <text/method/movementmethod.h>
#include <text/method/arrowkeymovementmethod.h>
#include <text/method/linkmovementmethod.h>
#include <text/method/offsetmapping.h>
#include <cairomm/fontface.h>
#include <core/inputmethodmanager.h>
#include <core/cdroidefs.h>   // CDROID_PUBLIC_API (framework_styleable.h is this TU's first cdroid header)
#include <widget/framework_styleable.h>
#include <text/layout.h>
#include <text/selection.h>
#include <text/spannablestringbuilder.h>
#include <text/inputfilter.h>
#include <text/linkify.h>
#include <text/inputtype.h>
#include <text/editable.h>
#include <text/style/clickablespan.h>
#include <text/method/passwordtransformationmethod.h>
#include <text/character.h>
#include <content/decimalformatsymbols.h>
#include <text/method/allcapstransformationmethod.h>
#include <text/method/singlelinetransformationmethod.h>
#include <text/method/keylistener.h>
#include <text/method/textkeylistener.h>
#include <text/method/dialerkeylistener.h>
#include <text/method/digitskeylistener.h>
#include <text/method/datekeylistener.h>
#include <text/method/timekeylistener.h>
#include <text/method/datetimekeylistener.h>
#include <text/precomputedtext.h>
#include <core/textutils.h>
#include <text/spannablestring.h>
#include <view/extractedtext.h>
#include <porting/cdlog.h>
#include <float.h>

namespace cdroid {
using namespace cdroid::internal;
class SuggestionSpan;
class SpellCheckSpan;

static constexpr int ID_SELECT_ALL = R::id::selectAll; // android.R.id.selectAll
static constexpr int ID_CUT        = R::id::cut;
static constexpr int ID_COPY       = R::id::copy;
static constexpr int ID_PASTE      = R::id::paste;
static constexpr int ID_PASTE_AS_PLAIN_TEXT = R::id::pasteAsPlainText; // android.R.id.pasteAsPlainText
static constexpr int ID_SHARE      = R::id::shareText;
static constexpr int ID_REPLACE    = R::id::replaceText;

DECLARE_WIDGET2(TextView, "android.widget.TextView");

///////////////////////////////////////////////////////////////////////////////////////////////////////////////
class TextAppearanceAttributes {
  public:
    int mTextColorHighlight = 0;
    cdroid::RefPtr<ColorStateList> mTextColor;
    cdroid::RefPtr<ColorStateList> mTextColorHint;
    cdroid::RefPtr<ColorStateList> mTextColorLink;
    int mTextSize = -1;   // AOSP 4195: -1 = unset (ctor seeds 15)
    int mTextSizeUnit = -1;   // AOSP 4196: complex unit of the textSize attr
    std::string mFontFamily;
    Typeface* mFontTypeface = nullptr;   // AOSP: JVM null default (uninit garbage flowed into setTypeface)
    int mTypefaceIndex = -1;
    int mTextStyle = 0;
    int mFontWeight = -1;
    int mShadowColor = 0;
    float mLetterSpacing = 0;
    std::string mFontFeatureSettings;
    LocaleList mTextLocales;   // AOSP attributes.mTextLocales (TextView.java:4373); empty = unset (Java null)
    float mShadowDx = 0, mShadowDy = 0, mShadowRadius = 0;
    bool mFontFamilyExplicit = false;
    bool mAllCaps = false;
    bool mHasElegant = false;
    bool mElegant = false;
    int mHasLineBreakStyle:1;        // TextAppearance_lineBreakStyle (:4437)
    int mHasLineBreakWordStyle:1;    // TextAppearance_lineBreakWordStyle (:4442)
    int mLineBreakStyle:31;
    int mLineBreakWordStyle:31;
    bool mHasFallbackLineSpacing = false;
    bool mFallbackLineSpacing = false;
    bool mHasLetterSpacing = false;
  public:
    TextAppearanceAttributes();
    void readTextAppearance(Context*ctx,const TypedArray*a);
};

TextAppearanceAttributes::TextAppearanceAttributes() {
    mTextStyle = Typeface::NORMAL;
    // Bitfields cannot carry NSDMI in C++14 (int f:1 = 0; is C++20), so the
    // four lineBreak members ride the ctor instead — without these every
    // applyTextAppearance read an uninitialised has-flag (valgrind:
    // conditional jump, Toolbar/TextView inflation paths).
    mHasLineBreakStyle = 0;
    mHasLineBreakWordStyle = 0;
    mLineBreakStyle = 0;
    mLineBreakWordStyle = 0;
}

void TextAppearanceAttributes::readTextAppearance(Context*ctx,const TypedArray*a) {
    // AOSP TextView.readTextAppearance (TextView.java:4325): iterate only SET
    // indices (getIndexCount/getIndex) over R.styleable.TextAppearance and switch.
    // Because unset attrs are skipped, this is safe to call twice — first on the
    // textAppearance style, then on the element (override) — without clobbering.
    // aapt2 pre-resolves enums at compile time, so textStyle is read as a plain int
    // (no string->enum map). String values (fontFamily/fontFeatureSettings) come
    // through TypedArray::getString.
    (void)ctx;
    const size_t N = a->getIndexCount();
    for (size_t k = 0; k < N; k++) {
        const size_t i = a->getIndex(k);
        switch (i) {
        case R::styleable::TextAppearance_textColorHighlight:
            mTextColorHighlight = a->getColor(i, mTextColorHighlight);
            break;
        case R::styleable::TextAppearance_textColor:
            mTextColor = a->getColorStateList(i);
            break;
        case R::styleable::TextAppearance_textColorHint:
            mTextColorHint = a->getColorStateList(i);
            break;
        case R::styleable::TextAppearance_textColorLink:
            mTextColorLink = a->getColorStateList(i);
            break;
        case R::styleable::TextAppearance_textSize:
            mTextSize = a->getDimensionPixelSize(i, mTextSize);
            // AOSP 4365-4366: peekValue(...).getComplexUnit() — the unit the
            // resource declared the size in (getTextSizeUnit surface).
            {
                TypedValue tv;
                a->peekValue(i, &tv);
                mTextSizeUnit = tv.getComplexUnit();
            }
            break;
        case R::styleable::TextAppearance_textStyle:
            mTextStyle = a->getInt(i, Typeface::NORMAL);
            break;
        case R::styleable::TextAppearance_textFontWeight:
            mFontWeight = a->getInt(i, -1);
            break;
        case R::styleable::TextAppearance_typeface:
            mTypefaceIndex = a->getInt(i, -1);
            if (mTypefaceIndex != -1 && !mFontFamilyExplicit) mFontFamily.clear();
            break;
        case R::styleable::TextAppearance_fontFamily:
            // AOSP 4385: a font RESOURCE (@font/x) resolves through
            // TypedArray.getFont -> Resources.getFont; only when that yields
            // nothing is the value treated as a family-name string.
            mFontTypeface = a->getFont(i);
            if (mFontTypeface == nullptr) {
                mFontFamily = a->getString(i);
            }
            mFontFamilyExplicit = true;
            break;
        case R::styleable::TextAppearance_shadowColor:
            mShadowColor = a->getColor(i, mShadowColor);
            break;
        case R::styleable::TextAppearance_shadowDx:
            mShadowDx = a->getFloat(i, mShadowDx);
            break;
        case R::styleable::TextAppearance_shadowDy:
            mShadowDy = a->getFloat(i, mShadowDy);
            break;
        case R::styleable::TextAppearance_shadowRadius:
            mShadowRadius = a->getFloat(i, mShadowRadius);
            break;
        case R::styleable::TextAppearance_textAllCaps:
            mAllCaps = a->getBoolean(i, false);
            break;
        case R::styleable::TextAppearance_elegantTextHeight:
            mHasElegant = true;
            mElegant = a->getBoolean(i, false);
            break;
        case R::styleable::TextAppearance_fallbackLineSpacing:
            mHasFallbackLineSpacing = true;
            mFallbackLineSpacing = a->getBoolean(i, false);
            break;
        case R::styleable::TextAppearance_letterSpacing:
            mHasLetterSpacing = true;
            mLetterSpacing = a->getFloat(i, 0.f);
            break;
        case R::styleable::TextAppearance_fontFeatureSettings:
            mFontFeatureSettings = a->getString(i);
            break;
        case R::styleable::TextAppearance_textLocale: {
            // AOSP readTextAppearance (TextView.java:4368): parse the
            // comma-separated language tags; an unparseable/empty string keeps
            // the previous value. Because TextView_textLocale and
            // TextAppearance_textLocale are the same attr resource, the ctor's
            // element re-read delivers android:textLocale here too — no
            // TextView_* case needed (same as AOSP's sAppearanceValues map).
            const std::string localeString = a->getString(i);
            if (!localeString.empty()) {
                const LocaleList localeList = LocaleList::forLanguageTags(localeString);
                if (!localeList.isEmpty()) mTextLocales = localeList;
            }
            break;
        }
        case R::styleable::TextAppearance_lineBreakStyle:   // android-36 :4437
            mHasLineBreakStyle = 1;
            mLineBreakStyle = a->getInt(i, mLineBreakStyle);
            break;
        case R::styleable::TextAppearance_lineBreakWordStyle:   // :4442
            mHasLineBreakWordStyle = 1;
            mLineBreakWordStyle = a->getInt(i, mLineBreakWordStyle);
            break;
        default:
            break;
        }
    }
    /* android-36 readTextAppearance (TextView.java:4325-4450) ends here
     * with mFontTypeface still null unless a FONT RESOURCE resolved it —
     * the face decision happens exactly once, in the ctor's
     * setTypefaceFromAttrs call (both-null -> the typefaceIndex switch /
     * DEFAULT_TYPEFACE -> setTypeface(nullptr) -> getTypeface()==null, the
     * AOSP null contract). The old fabricator tail
     * (Typeface::create(mFontFamily, mTextStyle) for an unset family)
     * pre-filled the DEFAULT face and made that branch unreachable, failing
     * the TextAttr/SetTextAppearance CTS arms. */
}

///////////////////////////////////////////////////////////////////////////////////////////////////////////////

static BoringLayout::Metrics UNKNOWN_BORING;
static constexpr int ELLIPSIZE_NOT_SET = -1;
static constexpr int ELLIPSIZE_NONE = 0;
static constexpr int ELLIPSIZE_START = 1;
static constexpr int ELLIPSIZE_MIDDLE = 2;
static constexpr int ELLIPSIZE_END = 3;
static constexpr int ELLIPSIZE_MARQUEE = 4;
// AOSP TextView(Context, AttributeSet) → this(context, attrs, textViewStyle):
// code-built TextViews (hand-made AttributeSet) ride the same default-style
// chain as inflated ones, so the theme's textAppearance reaches them too.
TextView::TextView(Context*ctx)
    :TextView(ctx,nullptr){}

/* GC-compensation for the TextView factories (see the ctor comment): strip
 * the framework's own lifetime-fragile watcher records from a freshly
 * wrapped buffer. A static member (not a free function) because the three
 * fragile classes are private nested types — TextView's friendships open
 * them. Called while the watchers' owners (this TextView, its Editor, the
 * current layouts) are all still alive — the getSpans walk is safe — and
 * strictly before checkForRelayout() can tear any of them down. */
void TextView::stripFragileWatcherRecords(Spannable* wrapped) {
    if (wrapped == nullptr) return;
    const int len = (int) wrapped->length();
    for (const ParcelableSpan* w :
            wrapped->getSpans(0, len, make_span_filter<TextView::ChangeWatcher>())) {
        wrapped->removeSpan(w);
    }
    for (const ParcelableSpan* w :
            wrapped->getSpans(0, len, make_span_filter<DynamicLayout::ChangeWatcher>())) {
        wrapped->removeSpan(w);
    }
    /* Editor::SpanController rides the same ownership shape but its class
     * is editor.cc-private (incomplete here); no walk of a wrapped copy has
     * ever faulted on it, and setText re-attaches a fresh one immediately
     * (addSpanWatchers). Left unstripped. */
}

TextView::TextView(Context*ctx,const AttributeSet* attrs)
    :TextView(ctx,attrs,R::attr::textViewStyle) {
}

TextView::TextView(Context*ctx,const AttributeSet* pAttrs,int defStyleAttr)
    :View(ctx,pAttrs, defStyleAttr) {
    initView();
    // Bitfields carry no C++14 NSDMI — restore the old in-class determinism.
    mUseBoundsForWidth = false;
    mShiftDrawingOffsetForStartOverhang = false;
    mUseFallbackLineSpacing = true;   // Android: targetSdk >= P default
    mListenerChanged = false;
    mIsPrimePointerFromHandleView = false;   // the ninth ex-NSDMI bit (first read at the :4590 prime-pointer compare)
    mPreventDefaultMovement = false;
    mImeIsConsumingInput = false;
    mCursorVisibleFromAttr = true;
    mLocalesChanged = false;
    mUseLocalePreferredLineHeightForMinimum = false;
    mHasSpellCheckerLocale = false;

    // Phase 2: TypedArray switch-loop (AOSP TextView ctor pattern). Binary AXML
    // gathers typed values in a single pass over SET indices; text XML gathers
    // from AttributeSet. Both populate the same locals; the shared apply+resolve
    // sequence below preserves the original order so behaviour is unchanged.
    // aapt2 pre-resolves enums/flags at compile time → binary getInt returns the
    // int directly (no string→enum map on that path); text XML still needs maps.
    auto ta = ctx->obtainStyledAttributes(pAttrs, R::styleable::TextView, defStyleAttr);


// --- gather phase: locals filled by the switch (binary) or attrs (text) ---
    bool scrollHorizontally = mHorizontallyScrolling;
    Drawable *drawableLeft=nullptr,*drawableTop=nullptr,*drawableRight=nullptr,
              *drawableBottom=nullptr,*drawableStart=nullptr,*drawableEnd=nullptr;
    bool selectallonfocus = false;
    int drawablePadding = 0;
    int maxLines=-1, minLines=-1, lines=-1;
    int heightV=-1, minHeightV=-1, maxHeightV=mMaximum;
    float textScaleX = 1.f;
    int minWidthV=INT_MIN, maxWidthV=INT_MAX;
    bool singleLineAttr = mSingleLine;
    int gravity = Gravity::TOP|Gravity::START;
    int maxLength = -1;
    int lineSpacingExtra = 0;
    float lineSpacingMultiplier = 1.f;
    int inputType = EditorInfo::TYPE_NULL;
    int breakStrategy = Layout::BREAK_STRATEGY_SIMPLE;
    int marqueeRepeatLimit = mMarqueeRepeatLimit;
    int ellipsize = ELLIPSIZE_NOT_SET;
    bool hasMaxEms=false,hasEms=false,hasMinEms=false,hasWidth=false;
    int maxEmsV=-1,emsV=-1,minEmsV=-1,widthV=-1;
    bool includeFontPadding=true, cursorVisible=true, enabledAttr=isEnabled();
    bool useBoundsForWidth = mUseBoundsForWidth;
    bool shiftDrawingOffsetForStartOverhang = mShiftDrawingOffsetForStartOverhang;
    int autoLink = mAutoLinkMask;
    bool linksClickable = true;
    int hyphenationFrequency = mHyphenationFrequency;
    int justificationMode = mJustificationMode;
    bool textIsSelectable = false;
    bool hasImeOptions=false;
    int imeOptions=EditorInfo::IME_NULL;
    std::string inputMethod, digits;
    bool phone=false;
    int numeric=0;
    bool autotext=false;
    int autocap=-1;
    bool editable=getDefaultEditable();
    int buffertype=0;
    bool password=false;
    int lineHeight=-1, firstBaselineToTopHeight=-1, lastBaselineToBottomHeight=-1;


    for (size_t n = ta->getIndexCount(); n > 0; ) {
        size_t i = ta->getIndex(--n);
        switch (i) {
        case R::styleable::TextView_scrollHorizontally:
            scrollHorizontally = ta->getBoolean(i, false);
            break;
        case R::styleable::TextView_drawableLeft:
            drawableLeft = ta->getDrawable(i);
            break;
        case R::styleable::TextView_drawableTop:
            drawableTop = ta->getDrawable(i);
            break;
        case R::styleable::TextView_drawableRight:
            drawableRight = ta->getDrawable(i);
            break;
        case R::styleable::TextView_drawableBottom:
            drawableBottom = ta->getDrawable(i);
            break;
        // Relative drawables: resolved against layoutDirection later
        // (Drawables::resolveWithLayoutDirection). Kept separate from L/R.
        case R::styleable::TextView_drawableStart:
            drawableStart = ta->getDrawable(i);
            break;
        case R::styleable::TextView_drawableEnd:
            drawableEnd = ta->getDrawable(i);
            break;
        case R::styleable::TextView_selectAllOnFocus:
            selectallonfocus = ta->getBoolean(i, false);
            break;
        case R::styleable::TextView_drawablePadding:
            drawablePadding = ta->getDimensionPixelSize(i, 0);
            break;
        case R::styleable::TextView_maxLines:
            maxLines = ta->getInt(i, -1);
            break;
        case R::styleable::TextView_minLines:
            minLines = ta->getInt(i, -1);
            break;
        case R::styleable::TextView_lines:
            lines = ta->getInt(i, -1);
            break;
        case R::styleable::TextView_height:
            heightV = ta->getDimensionPixelSize(i, -1);
            break;
        case R::styleable::TextView_minHeight:
            minHeightV = ta->getDimensionPixelSize(i, -1);
            break;
        case R::styleable::TextView_maxHeight:
            maxHeightV = ta->getDimensionPixelSize(i, mMaximum);
            break;
        case R::styleable::TextView_textScaleX:
            textScaleX = ta->getFloat(i, 1.f);
            break;
        case R::styleable::TextView_minWidth:
            minWidthV = ta->getDimensionPixelSize(i, INT_MIN);
            break;
        case R::styleable::TextView_maxWidth:
            maxWidthV = ta->getDimensionPixelSize(i, INT_MAX);
            break;
        case R::styleable::TextView_singleLine:
            singleLineAttr = ta->getBoolean(i, mSingleLine);
            break;
        case R::styleable::TextView_gravity:
            gravity = ta->getInt(i, Gravity::TOP|Gravity::START);
            break;
        case R::styleable::TextView_maxLength:
            maxLength = ta->getInt(i, -1);
            break;
        case R::styleable::TextView_lineSpacingExtra:
            lineSpacingExtra = ta->getDimensionPixelSize(i, 0);
            break;
        case R::styleable::TextView_lineSpacingMultiplier:
            lineSpacingMultiplier = ta->getFloat(i, 1.f);
            break;
        case R::styleable::TextView_inputType:
            inputType = ta->getInt(i, EditorInfo::TYPE_NULL);
            break;
        case R::styleable::TextView_breakStrategy:
            breakStrategy = ta->getInt(i, Layout::BREAK_STRATEGY_SIMPLE);
            break;
        case R::styleable::TextView_marqueeRepeatLimit:
            marqueeRepeatLimit = ta->getInt(i, mMarqueeRepeatLimit);
            break;
        case R::styleable::TextView_ellipsize:
            ellipsize = ta->getInt(i, ELLIPSIZE_NOT_SET);
            break;
        case R::styleable::TextView_maxEms:
            hasMaxEms=true;
            maxEmsV=ta->getInt(i,-1);
            break;
        case R::styleable::TextView_ems:
            hasEms=true;
            emsV=ta->getInt(i,-1);
            break;
        case R::styleable::TextView_minEms:
            hasMinEms=true;
            minEmsV=ta->getInt(i,-1);
            break;
        case R::styleable::TextView_width:
            hasWidth=true;
            widthV=ta->getDimensionPixelSize(i,-1);
            break;
        case R::styleable::TextView_includeFontPadding:
            includeFontPadding = ta->getBoolean(i, true);
            break;
        // AOSP TextView ctor (TextView.java:1542): store the resource id only;
        // the drawable inflates lazily in getTextCursorDrawable().
        case R::styleable::TextView_textCursorDrawable:
            mCursorDrawableRes = ta->getResourceId(i, 0);
            break;
        // android-36 TextView.java:1546-1557 — same res-id-only shape for the
        // select handles; the getters materialize lazily. The theme carries
        // the defaults (themes.xml), which is what makes a fresh view's
        // handles non-null (CTS HandleDrawables_areNotNullByDefault).
        case R::styleable::TextView_textSelectHandleLeft:
            mTextSelectHandleLeftRes = ta->getResourceId(i, 0);
            break;
        case R::styleable::TextView_textSelectHandleRight:
            mTextSelectHandleRightRes = ta->getResourceId(i, 0);
            break;
        case R::styleable::TextView_textSelectHandle:
            mTextSelectHandleRes = ta->getResourceId(i, 0);
            break;
        case R::styleable::TextView_cursorVisible:
            cursorVisible = ta->getBoolean(i, true);
            break;
        case R::styleable::TextView_useBoundsForWidth:
            useBoundsForWidth = ta->getBoolean(i, false);
            break;
        case R::styleable::TextView_shiftDrawingOffsetForStartOverhang:
            shiftDrawingOffsetForStartOverhang = ta->getBoolean(i, false);
            break;
        case R::styleable::TextView_useLocalePreferredLineHeightForMinimum:
            // AOSP TextView ctor (TextView.java:1650).
            mUseLocalePreferredLineHeightForMinimum = ta->getBoolean(i, false);
            break;
        case R::styleable::TextView_enabled:
            enabledAttr = ta->getBoolean(i, isEnabled());
            break;
        case R::styleable::TextView_autoLink:
            autoLink = ta->getInt(i, mAutoLinkMask);
            break;
        case R::styleable::TextView_linksClickable:
            linksClickable = ta->getBoolean(i, true);
            break;
        case R::styleable::TextView_hyphenationFrequency:
            hyphenationFrequency = ta->getInt(i, mHyphenationFrequency);
            break;
        case R::styleable::TextView_lineBreakStyle:
            mLineBreakStyle = ta->getInt(i, LineBreakConfig::LINE_BREAK_STYLE_NONE);
            break;
        case R::styleable::TextView_lineBreakWordStyle:
            mLineBreakWordStyle = ta->getInt(i, LineBreakConfig::LINE_BREAK_WORD_STYLE_NONE);
            break;
        case R::styleable::TextView_justificationMode:
            justificationMode = ta->getInt(i, mJustificationMode);
            break;
        case R::styleable::TextView_textIsSelectable:
            textIsSelectable = ta->getBoolean(i, false);
            break;
        case R::styleable::TextView_imeOptions:
            hasImeOptions=true;
            imeOptions=ta->getInt(i, EditorInfo::IME_NULL);
            break;
        case R::styleable::TextView_inputMethod:
            inputMethod = ta->getString(i);
            break;
        case R::styleable::TextView_digits:
            digits = ta->getString(i);
            break;
        case R::styleable::TextView_phoneNumber:
            phone = ta->getBoolean(i, false);
            break;
        case R::styleable::TextView_numeric:
            numeric = ta->getInt(i, 0);
            break;
        case R::styleable::TextView_autoText:
            autotext = ta->getBoolean(i, false);
            break;
        case R::styleable::TextView_capitalize:
            autocap = ta->getInt(i, -1);
            break;
        case R::styleable::TextView_editable:
            editable = ta->getBoolean(i, getDefaultEditable());
            break;
        case R::styleable::TextView_freezesText:
            // android-36 TextView.java:7831 (attr parse in the ctor loop).
            mFreezesText = ta->getBoolean(i, false);
            break;
        case R::styleable::TextView_bufferType:
            buffertype = ta->getInt(i, 0);
            break;
        case R::styleable::TextView_password:
            password = ta->getBoolean(i, false);
            break;
        case R::styleable::TextView_lineHeight:
            lineHeight = ta->getDimensionPixelSize(i, -1);
            break;
        case R::styleable::TextView_firstBaselineToTopHeight:
            firstBaselineToTopHeight = ta->getDimensionPixelSize(i, -1);
            break;
        case R::styleable::TextView_lastBaselineToBottomHeight:
            lastBaselineToBottomHeight = ta->getDimensionPixelSize(i, -1);
            break;
        default:
            break;
        }
    }


    // --- shared apply + resolve (original order; uses gathered locals) ---
    // text/hint ride the TypedArray u16 door end to end: @string references
    // (TYPE_REFERENCE) resolve through Context.getText (UTF-16, same NotFound
    // throw), TYPE_STRING comes straight from the pool's char16_t storage —
    // no u16->utf8->u16 round trip on the inflation path.
    setText(ta->getText(R::styleable::TextView_text));
    setHint(ta->getText(R::styleable::TextView_hint));
    setHorizontallyScrolling(scrollHorizontally);

    setCompoundDrawablesWithIntrinsicBounds(drawableLeft, drawableTop, drawableRight, drawableBottom);
    if(mDrawables) {
        mDrawables->mTintList = ta->getColorStateList(R::styleable::TextView_drawableTint);
        mDrawables->mTintMode = (PorterDuff::Mode)ta->getInt(R::styleable::TextView_drawableTintMode, PorterDuff::NOOP);
    }
    applyCompoundDrawableTint();
    setRelativeDrawablesIfNeeded(drawableStart, drawableEnd);

    setCompoundDrawablePadding(drawablePadding);
    setMaxLines(maxLines);
    setMinLines(minLines);
    setLines(lines);
    setHeight(heightV);
    setMinHeight(minHeightV);
    setMaxHeight(maxHeightV);
    setTextScaleX(textScaleX);
    setMinWidth(minWidthV);
    setMaxWidth(maxWidthV);
    setSingleLine(singleLineAttr);
    setGravity(gravity);
    setLineSpacing(lineSpacingExtra, lineSpacingMultiplier);
    setBreakStrategy(breakStrategy);

    // AOSP TextView ctor (TextView.java:1217-1251 + 1287): seed the appearance
    // defaults, resolve textAppearance as a TextAppearance style TypedArray FIRST
    // (through the theme — the style's ?attr items resolve against it at read
    // time), then read the element's own text appearance attrs to OVERRIDE
    // (readTextAppearance(a, attributes, true)). No element/style AttributeSet
    // merge (the old tmp.inherit(attrs2) is gone) — each source is resolved
    // independently through obtainStyledAttributes, and the readTextAppearance
    // switch only iterates SET indices so unset element attrs don't clobber
    // values taken from the style.
    TextAppearanceAttributes attributes;
    attributes.mTextColor = ColorStateList::valueOf(0xFF000000);   // AOSP 1218
    attributes.mTextSize = 15;                                     // AOSP 1219
    // AOSP 1237-1239: textAppearance = a.getResourceId(
    // TextViewAppearance_textAppearance, -1) — read here from the main TextView
    // array (same resolution params), then obtainStyledAttributes(textAppearance,
    // R.styleable.TextAppearance): the style's typed resolution, no
    // string→AttributeSet round-trip.
    const int textAppearance = ta->getResourceId(R::styleable::TextView_textAppearance, -1);
    if(textAppearance != -1) {
        auto taStyle = ctx->obtainStyledAttributes(textAppearance, R::styleable::TextAppearance);
        attributes.readTextAppearance(ctx, taStyle.get());
        // AOSP 1249: after the style read, fontFamily stops counting as
        // explicit so a later typeface attr can clear it (applyTextAppearance's
        // mTypefaceIndex check).
        attributes.mFontFamilyExplicit = false;
    }
    {
        auto taElem = ctx->obtainStyledAttributes(pAttrs, R::styleable::TextAppearance, defStyleAttr);
        attributes.readTextAppearance(ctx, taElem.get());
    }
    /* AOSP TextView.java:1862-1877: a password (attr or input-type) forces the
     * monospace face BEFORE the appearance is applied (the appearance's own
     * typeface read happens later through setTypefaceFromAttrs, whose
     * mTypefaceIndex switch then lands on MONOSPACE), and the password
     * transformation is installed right AFTER applyTextAppearance. The
     * input-type-derived booleans live in the ctor tail further down; AOSP
     * derives them straight from the attr-read inputType, so compute them
     * here too (the tail reuses these copies). */
    const int variation0 = inputType & (EditorInfo::TYPE_MASK_CLASS | EditorInfo::TYPE_MASK_VARIATION);
    const bool passwordInputType = variation0 == (EditorInfo::TYPE_CLASS_TEXT | EditorInfo::TYPE_TEXT_VARIATION_PASSWORD);
    const bool webPasswordInputType = variation0 == (EditorInfo::TYPE_CLASS_TEXT | EditorInfo::TYPE_TEXT_VARIATION_WEB_PASSWORD);
    const bool numberPasswordInputType = variation0 == (EditorInfo::TYPE_CLASS_NUMBER | EditorInfo::TYPE_NUMBER_VARIATION_PASSWORD);
    const bool isMonospaceEnforced = password || passwordInputType || webPasswordInputType
                                   || numberPasswordInputType;
    if (isMonospaceEnforced) {
        attributes.mTypefaceIndex = MONOSPACE;
    }
    applyTextAppearance(&attributes);
    if (password) {
        setTransformationMethod(PasswordTransformationMethod::getInstance());
    }
    setMarqueeRepeatLimit(marqueeRepeatLimit);
    // If not explicitly specified this view is important for accessibility.
    if (getImportantForAccessibility() == IMPORTANT_FOR_ACCESSIBILITY_AUTO) {
        setImportantForAccessibility(IMPORTANT_FOR_ACCESSIBILITY_YES);
    }

    // ems/width setters don't guard -1, so only apply when the attr is present.
    if (hasMaxEms) setMaxEms(maxEmsV);
    if (hasEms)    setEms(emsV);
    if (hasMinEms) setMinEms(minEmsV);
    if (hasWidth)  setWidth(widthV);

    if (!includeFontPadding) setIncludeFontPadding(false);
    setUseBoundsForWidth(useBoundsForWidth);
    setShiftDrawingOffsetForStartOverhang(shiftDrawingOffsetForStartOverhang);
    if (!cursorVisible) setCursorVisible(false);
    setEnabled(enabledAttr);
    setAutoLinkMask(autoLink);
    setLinksClickable(linksClickable);
    setHyphenationFrequency(hyphenationFrequency);
    setJustificationMode(justificationMode);
    setTextIsSelectable(textIsSelectable);
    if (hasImeOptions) setImeOptions(imeOptions); // lazily creates the Editor
    /* targetSdk >= P default (BORINGLAYOUT_FALLBACK_LINESPACING) — AOSP
     * seeds the default BEFORE the attr reads (TextView.java:1666-1672), so
     * an explicit android:fallbackLineSpacing="false" survives; the old
     * assignment here (after the reads) clobbered it. */

    BufferType bufferType = BufferType::EDITABLE;
    const int variation = inputType & (EditorInfo::TYPE_MASK_CLASS | EditorInfo::TYPE_MASK_VARIATION);
    // passwordInputType/webPasswordInputType/numberPasswordInputType already
    // derived above the applyTextAppearance password arm — same inputType.
    bool singleLine = mSingleLine;
    // Editor / input-method configuration (Android TextView ctor ~1253-1269, 1685-1790).
    // Android gathers these into locals first, then resolves a KeyListener below.

    // Class.forName(inputMethod) (TextView.java:1689) — the listener registry.
    if (!inputMethod.empty()) {
        auto listener = ClassLoader<KeyListener>::instance().create(inputMethod);
        if (!listener)
            throw std::runtime_error("Unknown inputMethod: " + inputMethod);
        createEditorIfNeeded();
        mEditor->mKeyListener = listener.release();
        mEditor->mInputType = (inputType != EditorInfo::TYPE_NULL)
                              ? inputType : EditorInfo::TYPE_CLASS_TEXT;
    } else if (!digits.empty()) {
        createEditorIfNeeded();
        mEditor->mKeyListener = DigitsKeyListener::getInstance(
                                    std::u16string(digits.begin(), digits.end()));
        // If no input type was specified, we will default to generic
        // text, since we can't tell the IME about the set of digits that was selected.
        mEditor->mInputType = (inputType != EditorInfo::TYPE_NULL)
                              ? inputType : EditorInfo::TYPE_CLASS_TEXT;
    } else if (inputType != EditorInfo::TYPE_NULL) {
        setInputType(inputType); // builds the per-class KeyListener (TEXT/NUMBER/DATE/PHONE)
        // If set, the input type overrides what was set using the deprecated singleLine flag.
        singleLine = !isMultilineInputType(inputType);
    } else if (phone) {
        createEditorIfNeeded();
        mEditor->mKeyListener = DialerKeyListener::getInstance();
        mEditor->mInputType = inputType = EditorInfo::TYPE_CLASS_PHONE;
    } else if (numeric != 0) {
        createEditorIfNeeded();
        mEditor->mKeyListener = DigitsKeyListener::getInstance(
                                    (numeric & SIGNED) != 0, (numeric & DECIMAL) != 0);
        inputType = mEditor->mKeyListener->getInputType();
        mEditor->mInputType = inputType;
    } else if (autotext || autocap != -1) {
        TextKeyListener::Capitalize cap;
        inputType = EditorInfo::TYPE_CLASS_TEXT;
        switch (autocap) {
        case 1:
            cap = TextKeyListener::Capitalize::SENTENCES;
            inputType |= EditorInfo::TYPE_TEXT_FLAG_CAP_SENTENCES;
            break;
        case 2:
            cap = TextKeyListener::Capitalize::WORDS;
            inputType |= EditorInfo::TYPE_TEXT_FLAG_CAP_WORDS;
            break;
        case 3:
            cap = TextKeyListener::Capitalize::CHARACTERS;
            inputType |= EditorInfo::TYPE_TEXT_FLAG_CAP_CHARACTERS;
            break;
        default:
            cap = TextKeyListener::Capitalize::NONE;
            break;
        }
        createEditorIfNeeded();
        mEditor->mKeyListener = TextKeyListener::getInstance(autotext, cap);
        mEditor->mInputType = inputType;
    } else if (editable) {
        createEditorIfNeeded();
        mEditor->mKeyListener = TextKeyListener::getInstance();
        mEditor->mInputType = EditorInfo::TYPE_CLASS_TEXT;
    } else if (isTextSelectable()) {
        // Prevent text changes from keyboard.
        if (mEditor != nullptr) {
            mEditor->mKeyListener = nullptr;
            mEditor->mInputType = EditorInfo::TYPE_NULL;
        }
        bufferType = BufferType::SPANNABLE;
        // So that selection can be changed using arrow keys and touch is handled.
        setMovementMethod(ArrowKeyMovementMethod::getInstance());
    } else {
        if (mEditor != nullptr) mEditor->mKeyListener = nullptr;
        switch (buffertype) {
        case 0:
            bufferType = BufferType::NORMAL;
            break;
        case 1:
            bufferType = BufferType::SPANNABLE;
            break;
        case 2:
            bufferType = BufferType::EDITABLE;
            break;
        }
    }

    if(mEditor!=nullptr) {
        mEditor->adjustInputType(password, passwordInputType, webPasswordInputType,
                                 numberPasswordInputType);
    }

    //setInputTypeSingleLine(singleLine);
    //applySingleLine(singleLine, singleLine, singleLine,false);
    if (singleLine &&(getKeyListener()==nullptr) && (ellipsize==ELLIPSIZE_NOT_SET)) {
        //ellipsize = ELLIPSIZE_END;
    }
    switch(ellipsize) {
    case ELLIPSIZE_START:
        setEllipsize(TextUtils::TruncateAt::START);
        break;
    case ELLIPSIZE_MIDDLE:
        setEllipsize(TextUtils::TruncateAt::MIDDLE);
        break;
    case ELLIPSIZE_END:
        setEllipsize(TextUtils::TruncateAt::END);
        break;
    case ELLIPSIZE_MARQUEE:
        if(ellipsize==TextUtils::TruncateAt::MARQUEE) {
            if(ViewConfiguration::get(mContext).isFadingMarqueeEnabled()) {
                setHorizontalFadingEdgeEnabled(true);
                mMarqueeFadeMode = MARQUEE_FADE_NORMAL;
            } else {
                setHorizontalFadingEdgeEnabled(false);
                mMarqueeFadeMode = MARQUEE_FADE_SWITCH_SHOW_ELLIPSIS;
            }
        }
        setEllipsize(TextUtils::TruncateAt::MARQUEE);
        break;
    }
    if (selectallonfocus) {
        createEditorIfNeeded();
        mEditor->mSelectAllOnFocus = true;
        if (bufferType == BufferType::NORMAL) {
            bufferType = BufferType::SPANNABLE;
        }
    }

    // Android applies the resolved buffer type via setText(text, bufferType) at the end of
    // the ctor. mText was already set above; record the type so later setText() upgrades
    // the buffer correctly. (TODO: move the initial setText after this for full fidelity.)
    mBufferType = bufferType;

    // Apply android:maxLength as an InputFilter (Android ctor ~1883-1891). The single-line
    // auto LengthFilter (MAX_LENGTH_FOR_SINGLE_LINE_EDIT_TEXT) is DEFERRED (needs the
    // mSingleLineLengthFilter machinery; see applySingleLine). The initial text is filtered
    // on the next edit, not retroactively (Android filters it inside setText — TODO).
    if ((bufferType==BufferType::EDITABLE)&&singleLine&&maxLength ==-1) {
        mSingleLineLengthFilter = new InputFilter::LengthFilter(MAX_LENGTH_FOR_SINGLE_LINE_EDIT_TEXT);
    }
    if (mSingleLineLengthFilter != nullptr) {
        setFilters({ mSingleLineLengthFilter });
    } else if (maxLength >= 0) {
        mMaxLengthFilter = new InputFilter::LengthFilter(maxLength);
        setFilters({ mMaxLengthFilter });
    } else {
        setFilters({}); // NO_FILTERS
    }
    if (firstBaselineToTopHeight >= 0) {
        setFirstBaselineToTopHeight(firstBaselineToTopHeight);
    }
    if (lastBaselineToBottomHeight >= 0) {
        setLastBaselineToBottomHeight(lastBaselineToBottomHeight);
    }
    if(lineHeight>=0) {
        setLineHeight(lineHeight);
    }

}

void TextView::initView() {
    mDrawables= nullptr;
    mMarquee  = nullptr;
    mScroller = nullptr;
    mCharWrapper = nullptr;
    mChangeWatcher= nullptr;
    mCursorDrawable = nullptr;
    mMaxWidth = INT_MAX;
    mMinWidth = 0;
    mMaximum  = INT_MAX;
    mMinimum  = 0;
    mSpacingMult= 1.0;
    mSpacingAdd = 0.f;
    mRestartMarquee = true;
    mMaxWidthMode = PIXELS;
    mMinWidthMode = PIXELS;
    mMaxMode = LINES;
    mMinMode = LINES;
    // AOSP NSDMI (TextView.java:914 android-35): mOldMaxMode = mMaxMode.
    // The ownLayout() path can reach onMeasure's read (textview.cc:4115)
    // without makeNewLayout ever running (its sole write, :3704), so the
    // constructor must seed it like the Java field initializer does.
    mOldMaxMode = LINES;
    mDeferScroll = -1;
    mIncludePad = true;
    mSingleLine = false;
    mMarqueeRepeatLimit =3;
    mText = nullptr;
    mHint = nullptr;
    mTransformed = nullptr;
    mTextDir= nullptr;
    mLayout = nullptr;
    mSpannable = nullptr;
    mHintLayout= nullptr;
    mSavedLayout = nullptr;
    mTransformation = nullptr;
    mSavedHintLayout = nullptr;
    mSavedMarqueeModeLayout = nullptr;
    mBoring = nullptr;//new BoringLayout::Metrics;
    mHintBoring = nullptr;//new BoringLayout::Metrics;
    mLastLayoutDirection = -1;
    mFontWeightAdjustment = Configuration::FONT_WEIGHT_ADJUSTMENT_UNDEFINED;   // was "= 16" (typo for INT_MAX)
    mMarqueeFadeMode = MARQUEE_FADE_NORMAL;
    mHorizontallyScrolling =false;
    mNeedsAutoSizeText = false;
    mUserSetTextScaleX = false;
    mPreDrawRegistered = false;
    mHighlightPathBogus= true;
    mPreDrawListenerDetached = false;
    mUseFallbackLineSpacing = false;
    mAllowTransformationLengthChange = false;
    // AOSP mEllipsize defaults to null — the port's null sentinel is
    // (TruncateAt)-1 (getEllipsize's null face; CTS AutoSize_setEllipsize).
    mEllipsize = (TextUtils::TruncateAt)-1;
    mAutoSizeTextType = AUTO_SIZE_TEXT_TYPE_NONE;
    mGravity = Gravity::START|Gravity::TOP;
    mTextColor = mHintTextColor = mLinkTextColor =nullptr;
    mHighlightColor= 0x6633B5E5;
    mShadowRadius = .0;
    mShadowDx = 0.0f;
    mShadowDy = 0.0f;
    mShadowColor = 0;
    mCurTextColor= mCurHintTextColor=0;
    // Initialization of members added after the initial port.
    mAutoLinkMask = 0;
    mLinksClickable = true;
    mCursorVisible = true;
    mBreakStrategy = Layout::BREAK_STRATEGY_SIMPLE;
    mHyphenationFrequency = Layout::HYPHENATION_FREQUENCY_NONE;
    mJustificationMode = Layout::JUSTIFICATION_MODE_NONE;
    mLineBreakStyle = LineBreakConfig::LINE_BREAK_STYLE_NONE;
    mLineBreakWordStyle = LineBreakConfig::LINE_BREAK_WORD_STYLE_NONE;
    setTextColor(0xFFFFFFFF);
    setHintTextColor(0xFF888888);
    if(mOnPreDrawListener==nullptr) {
        mOnPreDrawListener=[this]() {
            return onPreDraw();
        };
    }
    /* Factory GC-compensation (the span-record UAF family): AOSP's wrap
     * carries NoCopySpan records BY REFERENCE (SpannableStringInternal's
     * copySpansFromSpanned never drops them — GC pins every object). The
     * port shares those raw pointers too, but the framework's own watcher
     * spans unlink from ONLY their primary buffer when their owner dies
     * (~DynamicLayout removes its ChangeWatcher from mBase then deletes it),
     * so a wrapped copy keeps a record into freed memory and the next
     * layout's getSpans walk faults in dynamic_cast (the GetFocusedRect
     * crash). The factories therefore keep AOSP's carry-everything wrap and
     * strip exactly those fragile framework watcher records right here —
     * safe because the wrap runs while the owning layouts are still alive
     * (checkForRelayout tears them down only later in this same setText).
     * App-owned NoCopySpans ride the wrap shared-by-reference exactly as
     * AOSP ships them. setText rebuilds every stripped record itself: the
     * ChangeWatcher strip-and-reattach below, Editor's SpanController, and
     * the next layout's own DynamicLayout watcher. */
    mSpannableFactory=[](CharSequence*txt) {
        Spannable* s = new SpannableString(txt, false);
        stripFragileWatcherRecords(s);
        return s;
    };
    mEditableFactory=[](CharSequence*txt) {
        auto* s = new SpannableStringBuilder(txt);
        stripFragileWatcherRecords(s);
        return s;
    };
}

// AOSP TextView.onConfigurationChanged: refresh the text paint and rebuild
// the layouts so locale-dependent metrics pick up the new configuration.
// AOSP also re-applies fontWeightAdjustment and restarts the IME on
// orientation changes — both out of CDROID scope (no fontWeightAdjustment
// field; the in-process IMM has no InputConnection to restart).
void TextView::onConfigurationChanged(Configuration& newConfig){
    View::onConfigurationChanged(newConfig);
    // AOSP TextView.onConfigurationChanged (TextView.java:4653): re-apply the
    // process default locale unless the app set one explicitly
    // (mLocalesChanged). App::handleConfigurationChanged has already moved
    // LocaleList::setDefault by the time this runs. The relayout below stays
    // unconditional (CDROID predates this change relayouting on every config
    // change; AOSP scopes it to the locale branch but handles the rest via
    // activity recreation).
    if (!mLocalesChanged) {
        mTextPaint.setTextLocales(LocaleList::getDefault());
    }
    // android-36 TextView.java:4662-4665 — re-apply the typeface when the
    // bold-text adjustment changed (setTypeface reads the new value).
    if (mFontWeightAdjustment != newConfig.fontWeightAdjustment) {
        mFontWeightAdjustment = newConfig.fontWeightAdjustment;
        setTypeface(getTypeface());
    }
    if (mLayout != nullptr) {
        nullLayouts();
        requestLayout();
        invalidate();
    }
}

TextView::~TextView() {
    // Owned select-handle drawables (android-36 relies on GC here).
    if (mTextSelectHandle != nullptr) delete mTextSelectHandle;
    if (mTextSelectHandleLeft != nullptr) delete mTextSelectHandleLeft;
    if (mTextSelectHandleRight != nullptr) delete mTextSelectHandleRight;
    // Belt: every "delete the tree without a detach dispatch" path
    // (AbsListView scrap clears, our resetList, ...) reaches here with the
    // preDraw listener still registered — the tree observer then fires it on
    // the freed view (SPY: preReg=1 at dtor, zero detach-rm calls; SIGSEGV
    // in onPreDraw). While attached we still resolve the REAL observer
    // (mAttachInfo), so unregister here; after a proper detach the flag is
    // already down and this is a no-op.
    if (mPreDrawRegistered) {
        getViewTreeObserver()->removeOnPreDrawListener(mOnPreDrawListener);
        mPreDrawRegistered = false;
    }
    // mHint is always a freshly-allocated stringOrSpannedString result (see
    // setHintInternal), so it never aliases mText/mCharWrapper — no alias-drop
    // is needed; delete mHint below frees exactly the one owned hint object.
    //delete mTextColor;
    //delete mHintTextColor;
    //delete mLinkTextColor;
    delete mBoring;
    delete mHintBoring;
    // The layout heap owns every layout this view ever built (see mLayoutHeap)
    // and its destruction frees them all, each exactly once — the slots'
    // aliasing (mSaved* caches, marquee swap) is irrelevant to ownership.
    // LOAD-BEARING: this explicit clear is the ONLY structure that gets the
    // order right. Layouts reference mText/mHint (DynamicLayout::mBase) and
    // dereference that base in their own dtor, so they MUST die before the
    // text objects freed below in this body. Do not rely on member order:
    // the heap is declared BEFORE the text members (so it would be destroyed
    // AFTER them), and member destruction runs after this body anyway, when
    // the text is already gone.
    mLayoutHeap.clear();
    mLayout = mHintLayout = nullptr;
    mSavedLayout = mSavedHintLayout = nullptr;
    mSavedMarqueeModeLayout = nullptr;
    if(mText == mTransformed) {
        mTransformed = nullptr;
    }
    if(mTransformed == mCharWrapper) {
        mTransformed = nullptr;
    }
    if(mText==mCharWrapper) {
        mText = nullptr;
    }
    delete mCharWrapper;
    // Detach the borrowed ChangeWatcher from the spannable FIRST: Editor's
    // teardown below (stopTextActionMode -> FloatingActionMode::finish ->
    // onDestroy -> Selection::setSelection) fires span notifications into
    // mChangeWatcher — a NoCopySpan the buffer never auto-detaches, so a
    // still-attached watcher would point into a half-destructed view
    // (review 3c M4, reproducer on HEAD).
    if (mChangeWatcher != nullptr && mText != nullptr) {
        if (auto* spannable = dynamic_cast<Spannable*>(mText)) {
            spannable->removeSpan(mChangeWatcher);
        }
    }
    delete mChangeWatcher;
    // Editor's teardown must run while the text objects are still alive:
    // ~Editor -> stopTextActionMode -> FloatingActionMode::finish ->
    // onDestroy fires the ActionMode callback, which reads
    // getEditableText() — a dynamic_cast over mText. With the delete
    // mText above-standing first, that dereference lands on freed memory
    // (reviewer 56: three-for-three SIGSEGV under MALLOC_PERTURB_=165).
    delete mEditor;
    delete mText;
    mText = nullptr;  // belt: close the reentry face the UAF rode in on
    delete mTransformed;
    delete mHint;
    delete mMarquee;
    delete mScroller;
    delete mDrawables;
    delete mCursorDrawable;
    // Free the owned InputFilters. mFilters borrows every installed filter
    // (SpannableStringBuilder::m_filters never deletes them), and only
    // LengthFilter entries are TextView-owned (allocated by the ctor / setFilters
    // callers). Singleton filters are borrowed; the auto single-line LengthFilter
    // is a member alias freed by the line just below -- skip it here to avoid a
    // double-free.
    // android-36 owns NO InputFilter (GC); the port owns exactly one - the
    // auto single-line LengthFilter member. External filters (singleton or
    // caller-allocated, CTS installs stack objects) are borrowed: neither
    // dynamic_cast nor delete may touch them (reviewer 56 - the old
    // LengthFilter-cast delete crashed every borrowed-filter install).
    mFilters.clear();
    delete mSingleLineLengthFilter;
    delete mMaxLengthFilter;
    // mTransformation is a NoCopySpan (TransformationMethod : public NoCopySpan),
    // so mText's Spannable never frees it. Singleton TMs (SingleLine/Password/
    // HideReturns via getInstance) are global; only AllCaps TM is TextView-owned.
    if (dynamic_cast<AllCapsTransformationMethod*>(mTransformation)) {
        delete mTransformation;
        mTransformation = nullptr;
    }
    delete mGesturePreviewHighlightPaint;
}

void TextView::setTextInternal(CharSequence* text) {
    /* AOSP may alias mText and mHint (GC keeps the shared object alive);
     * the port cannot — ~TextView's delete mText/delete mHint and every
     * layout-safe free would double-free it. If a caller handed us the live
     * hint (setText(getHint())), store a fresh owned copy instead. */
    if (text != nullptr && text == mHint) {
        text = TextUtils::stringOrSpannedString(text);
    }
    // NOTE: do NOT free the old mText/mTransformed here. DynamicLayout holds
    // mBase = mText (and displays mTransformed) and dereferences mBase in its
    // destructor (dynamic_cast + removeSpan). Freeing the text here would leave
    // the still-alive mLayout with a dangling mBase, crashed in ~DynamicLayout
    // when makeNewLayout() later destroys it. Text freeing must happen only AFTER
    // the referencing layout has been torn down. See the ownership rule doc.
    mText = text;
    mSpannable = dynamic_cast<Spannable*>(text);
    mPrecomputed = dynamic_cast<PrecomputedText*>(text);
}

void TextView::setAutoSizeTextTypeWithDefaults(int autoSizeTextType) {
    const DisplayMetrics displayMetrics = mContext->getDisplayMetrics();
    float autoSizeMinTextSizeInPx,autoSizeMaxTextSizeInPx;
    if (supportsAutoSizeText()) {
        switch (autoSizeTextType) {
        case AUTO_SIZE_TEXT_TYPE_NONE:
            clearAutoSizeConfiguration();
            break;
        case AUTO_SIZE_TEXT_TYPE_UNIFORM:
            autoSizeMinTextSizeInPx =DEFAULT_AUTO_SIZE_MIN_TEXT_SIZE_IN_SP;
            //TypedValue.applyDimension( TypedValue.COMPLEX_UNIT_SP,
            //    DEFAULT_AUTO_SIZE_MIN_TEXT_SIZE_IN_SP, displayMetrics);
            autoSizeMaxTextSizeInPx = DEFAULT_AUTO_SIZE_MAX_TEXT_SIZE_IN_SP;
            //TypedValue.applyDimension( TypedValue.COMPLEX_UNIT_SP,
            //    DEFAULT_AUTO_SIZE_MAX_TEXT_SIZE_IN_SP, displayMetrics);

            validateAndSetAutoSizeTextTypeUniformConfiguration(
                autoSizeMinTextSizeInPx, autoSizeMaxTextSizeInPx,
                DEFAULT_AUTO_SIZE_GRANULARITY_IN_PX);
            if (setupAutoSizeText()) {
                autoSizeText();
                invalidate();
            }
            break;
        default:
            LOGE("Unknown auto-size text type: %d",autoSizeTextType);
        }
    }
}

void TextView::setAutoSizeTextTypeUniformWithConfiguration(int autoSizeMinTextSize,
        int autoSizeMaxTextSize, int autoSizeStepGranularity, int unit) {
    if (supportsAutoSizeText()) {
        const DisplayMetrics displayMetrics = mContext->getDisplayMetrics();
        const float autoSizeMinTextSizeInPx = autoSizeMinTextSize;//TypedValue.applyDimension(unit, autoSizeMinTextSize, displayMetrics);
        const float autoSizeMaxTextSizeInPx = autoSizeMaxTextSize;//TypedValue.applyDimension(unit, autoSizeMaxTextSize, displayMetrics);
        const float autoSizeStepGranularityInPx = autoSizeStepGranularity;//TypedValue.applyDimension( unit, autoSizeStepGranularity, displayMetrics);

        validateAndSetAutoSizeTextTypeUniformConfiguration(autoSizeMinTextSizeInPx,
                autoSizeMaxTextSizeInPx, autoSizeStepGranularityInPx);

        if (setupAutoSizeText()) {
            autoSizeText();
            invalidate();
        }
    }
}

void TextView::setAutoSizeTextTypeUniformWithPresetSizes(std::nullptr_t, int) {
    /* android-36 TextView.java:2145-2148 — the @NonNull int[] derefs
     * (presetSizes.length) on entry; the null call NPEs before anything
     * else. The reference signature cannot carry null, so the port's null
     * face is this overload (the CTS expected=NPE leg). */
    throw std::invalid_argument(
            "setAutoSizeTextTypeUniformWithPresetSizes: null presetSizes (AOSP NPE)");
}

void TextView::setAutoSizeTextTypeUniformWithPresetSizes(const std::vector<int>& presetSizes, int unit) {
    if (supportsAutoSizeText()) {
        const int presetSizesLength = presetSizes.size();
        if (presetSizesLength > 0) {
            std::vector<int> presetSizesInPx(presetSizesLength);

            if (unit == TypedValue::COMPLEX_UNIT_PX) {
                presetSizesInPx = presetSizes;
            } else {
                const DisplayMetrics displayMetrics = mContext->getDisplayMetrics();
                // Convert all to sizes to pixels.
                for (int i = 0; i < presetSizesLength; i++) {
                    presetSizesInPx[i] = presetSizes[i];
                    //std::round(TypedValue::applyDimension(unit,presetSizes[i], displayMetrics));
                }
            }

            mAutoSizeTextSizesInPx = cleanupAutoSizePresetSizes(presetSizesInPx);
            if (!setupAutoSizeUniformPresetSizesConfiguration()) {
                FATAL("None of the preset sizes is valid: ");// + Arrays.toString(presetSizes));
            }
        } else {
            mHasPresetAutoSizeValues = false;
        }

        if (setupAutoSizeText()) {
            autoSizeText();
            invalidate();
        }
    }
}

int TextView::getAutoSizeTextType() const {
    return mAutoSizeTextType;
}

int TextView::getAutoSizeStepGranularity() const {
    return std::round(mAutoSizeStepGranularityInPx);
}

int TextView::getAutoSizeMinTextSize() const {
    return std::round(mAutoSizeMinTextSizeInPx);
}

int TextView::getAutoSizeMaxTextSize() const {
    return std::round(mAutoSizeMaxTextSizeInPx);
}

std::vector<int> TextView::getAutoSizeTextAvailableSizes() const {
    return mAutoSizeTextSizesInPx;
}

bool TextView::setupAutoSizeUniformPresetSizesConfiguration() {
    const int sizesLength = mAutoSizeTextSizesInPx.size();
    mHasPresetAutoSizeValues = sizesLength > 0;
    if (mHasPresetAutoSizeValues) {
        mAutoSizeTextType = AUTO_SIZE_TEXT_TYPE_UNIFORM;
        mAutoSizeMinTextSizeInPx = mAutoSizeTextSizesInPx[0];
        mAutoSizeMaxTextSizeInPx = mAutoSizeTextSizesInPx[sizesLength - 1];
        mAutoSizeStepGranularityInPx = UNSET_AUTO_SIZE_UNIFORM_CONFIGURATION_VALUE;
    }
    return mHasPresetAutoSizeValues;
}

void TextView::validateAndSetAutoSizeTextTypeUniformConfiguration(float autoSizeMinTextSizeInPx,
        float autoSizeMaxTextSizeInPx, float autoSizeStepGranularityInPx) {
    // First validate. android-36 TextView.java:7690-7718 throws
    // IllegalArgumentException (the old FATAL()s aborted the process — a
    // port deviation; the CTS arms assert the throw).
    if (autoSizeMinTextSizeInPx <= 0) {
        throw std::invalid_argument(
                "Minimum auto-size text size (" + std::to_string((int)autoSizeMinTextSizeInPx)
                + "px) is less or equal to (0px)");
    }

    if (autoSizeMaxTextSizeInPx <= autoSizeMinTextSizeInPx) {
        throw std::invalid_argument(
                "Maximum auto-size text size (" + std::to_string((int)autoSizeMaxTextSizeInPx)
                + "px) is less or equal to minimum auto-size text size ("
                + std::to_string((int)autoSizeMinTextSizeInPx) + "px)");
    }

    if (autoSizeStepGranularityInPx <= 0) {
        throw std::invalid_argument(
                "The auto-size step granularity ("
                + std::to_string((int)autoSizeStepGranularityInPx)
                + " px) is less or equal to (0px)");
    }

    // All good, persist the configuration.
    mAutoSizeTextType = AUTO_SIZE_TEXT_TYPE_UNIFORM;
    mAutoSizeMinTextSizeInPx = autoSizeMinTextSizeInPx;
    mAutoSizeMaxTextSizeInPx = autoSizeMaxTextSizeInPx;
    mAutoSizeStepGranularityInPx = autoSizeStepGranularityInPx;
    mHasPresetAutoSizeValues = false;
}

void TextView::setSelectGesturePreviewHighlight(int start, int end) {
    // Selection preview highlight color is the same as selection highlight color.
    setGesturePreviewHighlight(start, end, mHighlightColor);
}

void TextView::setDeleteGesturePreviewHighlight(int start, int end) {
    // Deletion preview highlight color is 20% opacity of the default text color.
    int color = mTextColor->getDefaultColor();
    //color = ColorUtils::setAlphaComponent(color, (int) (0.2f * Color.alpha(color)));
    setGesturePreviewHighlight(start, end, color);
}

void TextView::setGesturePreviewHighlight(int start, int end, int color) {
    mGesturePreviewHighlightStart = start;
    mGesturePreviewHighlightEnd = end;
    if (mGesturePreviewHighlightPaint == nullptr) {
        mGesturePreviewHighlightPaint = new Paint();
        mGesturePreviewHighlightPaint->setStyle(Paint::Style::FILL);
    }
    mGesturePreviewHighlightPaint->setColor(color);

    if (mEditor != nullptr) {
        mEditor->hideCursorAndSpanControllers();
        mEditor->stopTextActionModeWithPreservingSelection();
    }

    mHighlightPathsBogus = true;
    invalidate();
}

void TextView::clearAutoSizeConfiguration() {
    mAutoSizeTextType = AUTO_SIZE_TEXT_TYPE_NONE;
    mAutoSizeMinTextSizeInPx = UNSET_AUTO_SIZE_UNIFORM_CONFIGURATION_VALUE;
    mAutoSizeMaxTextSizeInPx = UNSET_AUTO_SIZE_UNIFORM_CONFIGURATION_VALUE;
    mAutoSizeStepGranularityInPx = UNSET_AUTO_SIZE_UNIFORM_CONFIGURATION_VALUE;
    mAutoSizeTextSizesInPx.clear();// = EmptyArray.INT;
    mNeedsAutoSizeText = false;
}

std::vector<int> TextView::cleanupAutoSizePresetSizes(std::vector<int>&presetValues) {
    const int presetValuesLength = presetValues.size();
    if (presetValuesLength == 0) {
        return presetValues;
    }
    std::sort(presetValues.begin(),presetValues.end());

    std::vector<int>uniqueValidSizes;
    for (int i = 0; i < presetValuesLength; i++) {
        const int currentPresetValue = presetValues[i];

        if (currentPresetValue > 0
                && std::binary_search(uniqueValidSizes.begin(),uniqueValidSizes.end(),currentPresetValue)==false) {
            uniqueValidSizes.push_back(currentPresetValue);
        }
    }

    return presetValuesLength == uniqueValidSizes.size()
           ? presetValues
           : uniqueValidSizes;
}

bool TextView::setupAutoSizeText() {
    if (supportsAutoSizeText() && mAutoSizeTextType == AUTO_SIZE_TEXT_TYPE_UNIFORM) {
        // Calculate the sizes set based on minimum size, maximum size and step size if we do
        // not have a predefined set of sizes or if the current sizes array is empty.
        if (!mHasPresetAutoSizeValues || mAutoSizeTextSizesInPx.size() == 0) {
            const int autoSizeValuesLength = ((int) std::floor((mAutoSizeMaxTextSizeInPx
                                              - mAutoSizeMinTextSizeInPx) / mAutoSizeStepGranularityInPx)) + 1;
            std::vector<int> autoSizeTextSizesInPx(autoSizeValuesLength);
            for (int i = 0; i < autoSizeValuesLength; i++) {
                autoSizeTextSizesInPx[i] = std::round(
                                               mAutoSizeMinTextSizeInPx + (i * mAutoSizeStepGranularityInPx));
            }
            mAutoSizeTextSizesInPx = cleanupAutoSizePresetSizes(autoSizeTextSizesInPx);
        }

        mNeedsAutoSizeText = true;
    } else {
        mNeedsAutoSizeText = false;
    }

    return mNeedsAutoSizeText;
}

void TextView::setTypefaceFromAttrs(Typeface* typeface,const std::string& familyName,
                                    int typefaceIndex,int style,int weight) {
    if ((typeface == nullptr) && (familyName.empty()==false)) {
        // Lookup normal Typeface from system font map.
        Typeface* normalTypeface = Typeface::create(familyName, Typeface::NORMAL);
        resolveStyleAndSetTypeface(normalTypeface, style, weight);
    } else if (typeface != nullptr) {
        resolveStyleAndSetTypeface(typeface, style, weight);
    } else {// both typeface and familyName is null.
        switch (typefaceIndex) {
        case SANS:
            resolveStyleAndSetTypeface(Typeface::SANS_SERIF, style, weight);
            break;
        case SERIF:
            resolveStyleAndSetTypeface(Typeface::SERIF, style, weight);
            break;
        case MONOSPACE:
            resolveStyleAndSetTypeface(Typeface::MONOSPACE, style, weight);
            break;
        case DEFAULT_TYPEFACE:
        default:
            resolveStyleAndSetTypeface(nullptr, style, weight);
            break;
        }
    }
}

void TextView::resolveStyleAndSetTypeface(Typeface* typeface,int style,int weight) {
    if (weight >= 0) {
        weight = std::min((int)FontStyle::FONT_WEIGHT_MAX, weight);
        const bool italic = (style & Typeface::ITALIC) != 0;
        setTypeface(Typeface::create(typeface, weight, italic));
    } else {
        setTypeface(typeface, style);
    }
}

void TextView::setRelativeDrawablesIfNeeded(Drawable* start, Drawable* end) {
    if (start||end) {
        Drawables* dr = mDrawables;
        if (dr == nullptr) {
            mDrawables = dr = new Drawables(getContext());
        }
        mDrawables->mOverride = true;
        Rect compoundRect = dr->mCompoundRect;
        std::vector<int> state = getDrawableState();
        if (start) {
            start->setBounds(0, 0, start->getIntrinsicWidth(), start->getIntrinsicHeight());
            start->setState(state);
            compoundRect = start->getBounds();
            start->setCallback(this);

            // Replace: AOSP's GC reclaims the previous relative drawable; ours
            // is owned (see ~Drawables) — delete it unless the showing slot or
            // the caller still holds the same instance.
            if (dr->mDrawableStart && dr->mDrawableStart != start
                    && dr->mDrawableStart != dr->mShowing[Drawables::LEFT]) {
                dr->mDrawableStart->setCallback(nullptr);
                delete dr->mDrawableStart;
            }
            dr->mDrawableStart = start;
            dr->mDrawableSizeStart = compoundRect.width;
            dr->mDrawableHeightStart = compoundRect.height;
        } else {
            dr->mDrawableSizeStart = dr->mDrawableHeightStart = 0;
        }
        if (end) {
            end->setBounds(0, 0, end->getIntrinsicWidth(), end->getIntrinsicHeight());
            end->setState(state);
            compoundRect = end->getBounds();
            end->setCallback(this);

            if (dr->mDrawableEnd && dr->mDrawableEnd != end
                    && dr->mDrawableEnd != dr->mShowing[Drawables::RIGHT]) {
                dr->mDrawableEnd->setCallback(nullptr);
                delete dr->mDrawableEnd;
            }
            dr->mDrawableEnd = end;
            dr->mDrawableSizeEnd = compoundRect.width;
            dr->mDrawableHeightEnd = compoundRect.height;
        } else {
            dr->mDrawableSizeEnd = dr->mDrawableHeightEnd = 0;
        }
        resetResolvedDrawables();
        resolveDrawables();
        applyCompoundDrawableTint();
    }
}

InputMethodManager*TextView::getInputMethodManager() {
    return InputMethodManager::peekInstance();
}

bool TextView::isInputMethodTarget() const {
    InputMethodManager* imm = InputMethodManager::peekInstance();
    return imm != nullptr && imm->isActive(const_cast<TextView*>(this));
}

void TextView::setEnabled(bool _enabled) {
    if (_enabled == isEnabled()) {
        return;
    }
    if (!_enabled) {
        // Hide the soft input if the currently active TextView is disabled.
        InputMethodManager* imm = getInputMethodManager();
        if (imm != nullptr && imm->isActive(this)) {
            // CDROID has no window token; key the hide by this view instead.
            imm->hideSoftInputFromView(this, 0);
        }
    }
    View::setEnabled(_enabled);
    if (mEditor) {
        mEditor->invalidateTextDisplayList();
        mEditor->prepareCursorControllers();
        mEditor->makeBlink();
    }
    if (_enabled) {
        // Make sure IME is updated with current editor info.
        InputMethodManager* imm = getInputMethodManager();
        if (imm != nullptr) imm->restartInput(this);
    }

    // Will change text color
    if (mEditor != nullptr) {
        mEditor->invalidateTextDisplayList();
        mEditor->prepareCursorControllers();

        // start or stop the cursor blinking as appropriate
        mEditor->makeBlink();
    }
}

void TextView::setTypeface(sp<Typeface> tf,int style) {
    if (style > 0) {
        if (tf == nullptr) {
            tf = Typeface::defaultFromStyle(style);
        } else {
            tf = Typeface::create(tf.get(), style);
        }
        setTypeface(tf);
        // now compute what (if any) algorithmic styling is needed
        const int typefaceStyle = tf ? tf->getStyle() : 0;
        const int need = style & ~typefaceStyle;
        mTextPaint.setFakeBoldText((need & Typeface::ITALIC) != 0 ? -0.25:0.0);
        mTextPaint.setTextSkewX((need & Typeface::ITALIC) != 0 ? -0.25:0.0);
    } else {
        mTextPaint.setFakeBoldText(false);
        mTextPaint.setTextSkewX(0.0);
        setTypeface(tf);
    }
}

void TextView::registerForPreDraw() {
    if (!mPreDrawRegistered) {
        getViewTreeObserver()->addOnPreDrawListener(mOnPreDrawListener);
        mPreDrawRegistered = true;
    }
}

void TextView::unregisterForPreDraw() {
    if(mPreDrawRegistered) {
        getViewTreeObserver()->removeOnPreDrawListener(mOnPreDrawListener);
        mPreDrawRegistered = false;
        mPreDrawListenerDetached = false;
    }
}

bool TextView::onPreDraw() {
    if (mLayout == nullptr) {
        assumeLayout();
    }

    if (mMovement != nullptr) {
        int curs = getSelectionEnd();
        // Do not create the controller if it is not already created.
        /*if (mEditor != nullptr && mEditor->mSelectionModifierCursorController != nullptr
                && mEditor->mSelectionModifierCursorController->isSelectionStartDragged()) {
            curs = getSelectionStart();
        }*/
        if (curs < 0 && (mGravity & Gravity::VERTICAL_GRAVITY_MASK) == Gravity::BOTTOM) {
            curs = mText->length();
        }
        if (curs >= 0) {
            bringPointIntoView(curs);
        }
    } else {
        bringTextIntoView();
    }

    // This has to be checked here since:
    // - onFocusChanged cannot start it when focus is given to a view with selected text (after
    //   a screen rotation) since layout is not yet initialized at that point.
    if (mEditor != nullptr && mEditor->mCreatedWithASelection) {
        //mEditor->refreshTextActionMode();
        mEditor->mCreatedWithASelection = false;
    }
    unregisterForPreDraw();
    return true;
}

void TextView::onAttachedToWindow() {
    View::onAttachedToWindow();
    if (mEditor) mEditor->onAttachedToWindow();
    if (mPreDrawListenerDetached) {
        getViewTreeObserver()->addOnPreDrawListener(mOnPreDrawListener);
        mPreDrawListenerDetached = false;
    }
}

void TextView::onDetachedFromWindowInternal() {
    if (mPreDrawRegistered) {
        getViewTreeObserver()->removeOnPreDrawListener(mOnPreDrawListener);
        mPreDrawListenerDetached = true;
    }
    stopMarquee();
    for(int i = 0; mDrawables && ( i<4 ); i++) {
        Drawable*d = mDrawables->mShowing[i];
        if( d == nullptr)continue;
        unscheduleDrawable(*d);
    }
    if (mEditor!=nullptr) mEditor->onDetachedFromWindow();
    View::onDetachedFromWindowInternal();
}

Layout::Alignment TextView::getLayoutAlignment()const {
    Layout::Alignment alignment;
    switch (getTextAlignment()) {
    case TEXT_ALIGNMENT_GRAVITY:
        switch (mGravity & Gravity::RELATIVE_HORIZONTAL_GRAVITY_MASK) {
        case Gravity::START:
            alignment = Layout::Alignment::ALIGN_NORMAL;
            break;
        case Gravity::END:
            alignment = Layout::Alignment::ALIGN_OPPOSITE;
            break;
        case Gravity::LEFT:
            alignment = Layout::Alignment::ALIGN_LEFT;
            break;
        case Gravity::RIGHT:
            alignment = Layout::Alignment::ALIGN_RIGHT;
            break;
        case Gravity::CENTER_HORIZONTAL:
            alignment = Layout::Alignment::ALIGN_CENTER;
            break;
        default:
            alignment = Layout::Alignment::ALIGN_NORMAL;
            break;
        }
        break;
    case TEXT_ALIGNMENT_TEXT_START:
        alignment = Layout::Alignment::ALIGN_NORMAL;
        break;
    case TEXT_ALIGNMENT_TEXT_END:
        alignment = Layout::Alignment::ALIGN_OPPOSITE;
        break;
    case TEXT_ALIGNMENT_CENTER:
        alignment = Layout::Alignment::ALIGN_CENTER;
        break;
    case TEXT_ALIGNMENT_VIEW_START:
        alignment = (getLayoutDirection() == LAYOUT_DIRECTION_RTL)
                    ? Layout::Alignment::ALIGN_RIGHT : Layout::Alignment::ALIGN_LEFT;
        break;
    case TEXT_ALIGNMENT_VIEW_END:
        alignment = (getLayoutDirection() == LAYOUT_DIRECTION_RTL)
                    ? Layout::Alignment::ALIGN_LEFT : Layout::Alignment::ALIGN_RIGHT;
        break;
    case TEXT_ALIGNMENT_INHERIT:
    // This should never happen as we have already resolved the text alignment
    // but better safe than sorry so we just fall through
    default:
        alignment = Layout::Alignment::ALIGN_NORMAL;
        break;
    }
    return alignment;
}

void TextView::applyTextAppearance(class TextAppearanceAttributes *attr) {
    if (attr->mTextColor)setTextColor(attr->mTextColor);

    if (attr->mTextColorHint)setHintTextColor(attr->mTextColorHint);

    if (attr->mTextColorLink)setLinkTextColor(attr->mTextColorLink);

    if (attr->mTextColorHighlight) setHighlightColor(attr->mTextColorHighlight);

    // AOSP TextView.java:4476-4479 — the unit latches alongside the size.
    if (attr->mTextSize != -1) {
        mTextSizeUnit = attr->mTextSizeUnit;
        setRawTextSize(attr->mTextSize, true /* shouldRequestLayout */);
    }

    if (!attr->mTextLocales.isEmpty()) {
        setTextLocales(attr->mTextLocales);   // AOSP applyTextStyle (TextView.java:4482)
    }

    if ((attr->mTypefaceIndex != -1) && !attr->mFontFamilyExplicit) {
        attr->mFontFamily.clear();
    }
    // android-36 TextView.java:1872 — read the adjustment before the attr
    // application so attr-driven setTypeface calls already see it.
    mFontWeightAdjustment = getContext()->getResources().getConfiguration().fontWeightAdjustment;
    setTypefaceFromAttrs(attr->mFontTypeface, attr->mFontFamily,
                         attr->mTypefaceIndex, attr->mTextStyle, attr->mFontWeight);

    if (attr->mShadowColor != 0) {
        setShadowLayer(attr->mShadowRadius, attr->mShadowDx, attr->mShadowDy, attr->mShadowColor);
    }

    if (attr->mAllCaps) {
        setTransformationMethod(new AllCapsTransformationMethod(getContext()));
    }

    if (attr->mHasElegant) {
        setElegantTextHeight(attr->mElegant);
    }

    if (attr->mHasFallbackLineSpacing) {
        setFallbackLineSpacing(attr->mFallbackLineSpacing);
    }

    if (attr->mHasLetterSpacing) {
        setLetterSpacing(attr->mLetterSpacing);
    }
    if (!attr->mFontFeatureSettings.empty()) {
        setFontFeatureSettings(attr->mFontFeatureSettings);
    }
    if (attr->mHasLineBreakStyle || attr->mHasLineBreakWordStyle) {
        updateLineBreakConfigFromTextAppearance(attr->mHasLineBreakStyle,
                attr->mHasLineBreakWordStyle, attr->mLineBreakStyle,
                attr->mLineBreakWordStyle);
    }
}

/* android-36 TextView.java:4539 — apply the TextAppearance's line-break
 * style/word-style when either was specified. */
void TextView::updateLineBreakConfigFromTextAppearance(
        bool isLineBreakStyleSpecified, bool isLineBreakWordStyleSpecified,
        int lineBreakStyle, int lineBreakWordStyle) {
    bool updated = false;
    if (isLineBreakStyleSpecified && mLineBreakStyle != lineBreakStyle) {
        mLineBreakStyle = lineBreakStyle;
        updated = true;
    }
    if (isLineBreakWordStyleSpecified && mLineBreakWordStyle != lineBreakWordStyle) {
        mLineBreakWordStyle = lineBreakWordStyle;
        updated = true;
    }
    if (updated && mLayout != nullptr) {
        nullLayouts();
        requestLayout();
        invalidate();
    }
}

void TextView::addTextChangedListener(const TextWatcher& watcher) {
    auto it = std::find(mListeners.begin(),mListeners.end(),watcher);
    if(it==mListeners.end()) {
        mListeners.push_back(watcher);
    }
}

void TextView::removeTextChangedListener(const TextWatcher& watcher) {
    auto it = std::find(mListeners.begin(),mListeners.end(),watcher);
    if( it !=mListeners.end()) {
        mListeners.erase(it);
    }
}

void TextView::sendBeforeTextChanged(CharSequence& text, int start, int before, int after) {
    // snapshot-then-dispatch (GC-equivalent of TextView.java's live list): a watcher
    // may add/removeTextChangedListener mid-walk.
    std::vector<TextWatcher> watchers = mListeners;
    for(auto& l:watchers) {
        if(l.beforeTextChanged) l.beforeTextChanged(text, start, before, after);
    }
    if (mText != nullptr && dynamic_cast<Editable*>(mText) != nullptr) {
        // Remove stale spellcheck / suggestion spans that overlap the removed range.
        removeIntersectingNonAdjacentSpans(start, start + before, make_span_filter<SpellCheckSpan>());
        removeIntersectingNonAdjacentSpans(start, start + before, make_span_filter<SuggestionSpan>());
    }
}

void TextView::removeIntersectingNonAdjacentSpans(int start, int end, const SpanFilter&type) {
    Editable* text = dynamic_cast<Editable*>(mText);
    if (text == nullptr) return;

    auto spans = text->getSpans(start, end, type);
    const int length = spans.size();
    for (int i = 0; i < length; i++) {
        const int spanStart = text->getSpanStart(spans[i]);
        const int spanEnd = text->getSpanEnd(spans[i]);
        if (spanEnd == start || spanStart == end) continue;
        if (spanStart < end && spanEnd > start) {
            text->removeSpan(spans[i]);
        }
    }
}

void TextView::removeAdjacentSuggestionSpans(int pos) {
    Editable* text = dynamic_cast<Editable*>(mText);
    if (text == nullptr) return;

    auto spans = text->getSpans(pos, pos, make_span_filter<SuggestionSpan>());
    const int length = spans.size();
    for (int i = 0; i < length; i++) {
        const int spanStart = text->getSpanStart(spans[i]);
        const int spanEnd = text->getSpanEnd(spans[i]);
        if (spanEnd == pos || spanStart == pos) {
            // Fall back to removing adjacent suggestion spans when boundaries are changed.
            text->removeSpan(spans[i]);
        }
    }
}

void TextView::sendAfterTextChanged(Editable& text) {
    // snapshot-then-dispatch: a watcher may add/remove itself mid-walk.
    std::vector<TextWatcher> watchers = mListeners;
    for (auto& l:watchers) {
        if(l.afterTextChanged) {
            l.afterTextChanged(text);
        }
    }

    // Always notify AutoFillManager - it will return right away if autofill is disabled.
    //notifyAutoFillManagerAfterTextChangedIfNeeded();
}

void TextView::sendOnTextChanged(CharSequence& text, int start, int before, int after) {
    // snapshot-then-dispatch: a watcher may add/remove itself mid-walk.
    std::vector<TextWatcher> watchers = mListeners;
    for(auto& l:watchers) {
        if(l.onTextChanged) {
            l.onTextChanged(text, start, before, after);
        }
    }
    if (mEditor!=nullptr) mEditor->sendOnTextChanged(start, before, after);
}

void TextView::spanChange(Spanned& buf,const ParcelableSpan* what, int oldStart, int newStart, int oldEnd, int newEnd) {
    bool selChanged = false;
    int newSelStart = -1, newSelEnd = -1;
    mHighlightPathBogus = true;
    if(what==Selection::SELECTION_END) {
        selChanged = true;
        newSelEnd = newStart;

        if (oldStart >= 0 || newStart >= 0) {
            invalidateCursor(Selection::getSelectionStart(&buf), oldStart, newStart);
            checkForResize();
            registerForPreDraw();
            if (mEditor != nullptr) mEditor->makeBlink();
        }
    }
    if (what == Selection::SELECTION_START) {
        selChanged = true;
        newSelStart = newStart;

        if (oldStart >= 0 || newStart >= 0) {
            const int end = Selection::getSelectionEnd(&buf);
            invalidateCursor(end, oldStart, newStart);
        }
    }

    if (selChanged) {
        mHighlightPathBogus = true;
        if (mEditor != nullptr && !isFocused()) mEditor->mSelectionMoved = true;

        if ((buf.getSpanFlags(what) & Spanned::SPAN_INTERMEDIATE) == 0) {
            if (newSelStart < 0) {
                newSelStart = Selection::getSelectionStart(&buf);
            }
            if (newSelEnd < 0) {
                newSelEnd = Selection::getSelectionEnd(&buf);
            }

            if (mEditor != nullptr) {
                /*mEditor->refreshTextActionMode();
                if (!hasSelection()
                        && mEditor->getTextActionMode() == nullptr && hasTransientState()) {
                    // User generated selection has been removed.
                    setHasTransientState(false);
                }*/
            }
            onSelectionChanged(newSelStart, newSelEnd);
        }
    }

    if (dynamic_cast<const UpdateAppearance*>(what) || dynamic_cast<const ParagraphStyle*>(what)
            || dynamic_cast<const CharacterStyle*>(what)) {
        if (true/*ims == nullptr || ims.mBatchEditNesting == 0*/) {
            invalidate();
            mHighlightPathBogus = true;
            checkForResize();
        } else {
            //ims.mContentChanged = true;
        }
        if (mEditor != nullptr) {
            //if (oldStart >= 0) mEditor->invalidateTextDisplayList(mLayout, oldStart, oldEnd);
            //if (newStart >= 0) mEditor->invalidateTextDisplayList(mLayout, newStart, newEnd);
            //mEditor->invalidateHandlesAndActionMode();
        }
    }

    if (dynamic_cast<const SuggestionSpan*>(what) != nullptr) {
        if (mEditor) {
            mEditor->prepareCursorControllers();
        }
    }
}

void TextView::setRawTextSize(float size, bool shouldRequestLayout) {
    if(size != mTextPaint.getTextSize()) {
        mTextPaint.setTextSize(size);
        if (shouldRequestLayout && mLayout != nullptr) {
            // Do not auto-size right after setting the text size.
            mNeedsAutoSizeText = false;
            nullLayouts();
            requestLayout();
            invalidate();
        }
    }
}

void TextView::setPadding(int left, int top, int right, int bottom) {
    if ((left != mPaddingLeft) || (right != mPaddingRight)
            || (top != mPaddingTop) ||(bottom != mPaddingBottom)) {
        nullLayouts();
    }
    // the super call will requestLayout()
    View::setPadding(left, top, right, bottom);
    invalidate();
}

void TextView::setPaddingRelative(int start, int top, int end, int bottom) {
    if ( (start != getPaddingStart()) || (end != getPaddingEnd())
            || (top != mPaddingTop) || (bottom != mPaddingBottom)) {
        nullLayouts();
    }

    // the super call will requestLayout()
    View::setPaddingRelative(start, top, end, bottom);
    invalidate();
}

void TextView::setFirstBaselineToTopHeight(int firstBaselineToTopHeight) {
    /* AOSP TextView.java:3831: checkArgumentNonnegative. */
    if (firstBaselineToTopHeight < 0) throw std::invalid_argument("firstBaselineToTopHeight must be >= 0");
    const Paint::FontMetricsInt fontMetrics = getPaint().getFontMetricsInt();
    int fontMetricsTop;
    if (getIncludeFontPadding()) {
        fontMetricsTop = fontMetrics.top;
    } else {
        fontMetricsTop = fontMetrics.ascent;
    }
    // TODO: Decide if we want to ignore density ratio (i.e. when the user changes font size
    // in settings). At the moment, we don't.

    if (firstBaselineToTopHeight > std::abs(fontMetricsTop)) {
        const int paddingTop = firstBaselineToTopHeight - (-fontMetricsTop);
        setPadding(getPaddingLeft(), paddingTop, getPaddingRight(), getPaddingBottom());
    }
}

void TextView::setLastBaselineToBottomHeight(int lastBaselineToBottomHeight) {
    /* AOSP TextView.java:3799. */
    if (lastBaselineToBottomHeight < 0) throw std::invalid_argument("lastBaselineToBottomHeight must be >= 0");
    const Paint::FontMetricsInt fontMetrics = getPaint().getFontMetricsInt();
    int fontMetricsBottom;
    if (getIncludeFontPadding()) {
        fontMetricsBottom = fontMetrics.bottom;
    } else {
        fontMetricsBottom = fontMetrics.descent;
    }

    // TODO: Decide if we want to ignore density ratio (i.e. when the user changes font size
    // in settings). At the moment, we don't.

    if (lastBaselineToBottomHeight > std::abs(fontMetricsBottom)) {
        const int paddingBottom = lastBaselineToBottomHeight - fontMetricsBottom;
        setPadding(getPaddingLeft(), getPaddingTop(), getPaddingRight(), paddingBottom);
    }
}

int TextView::getFirstBaselineToTopHeight() {
    return getPaddingTop() - getPaint().getFontMetricsInt().top;
}

int TextView::getLastBaselineToBottomHeight() {
    /* AOSP TextView.java:3912-3913: paddingBottom + fm.bottom (the old port
     * subtracted - the CTS getter round-trip was off by 2*fm.bottom). */
    return getPaddingBottom() + getPaint().getFontMetricsInt().bottom;
}

void TextView::setTextCursorDrawable(Drawable*d) {
    /* Identity-guarded (survey latent-UAF): re-feeding the live cursor safe. */
    if (mCursorDrawable != d) {
        delete mCursorDrawable;
    }
    mCursorDrawable = d;
    // AOSP TextView.setTextCursorDrawable (TextView.java:4113-4118): the
    // explicit drawable replaces the resource form, then the Editor's cached
    // alias is reloaded. The reload is not optional in C++: the delete above
    // freed what Editor::mDrawableForCursor may alias (Java GC merely
    // detaches the old object; here it must never sit on the freed one).
    mCursorDrawableRes = 0;
    if (mEditor != nullptr) {
        mEditor->loadCursorDrawable();
    }
}

void TextView::setTextCursorDrawable(int drawableResId) {
    // AOSP TextView.setTextCursorDrawable(int) (TextView.java:4130).
    setTextCursorDrawable(drawableResId != 0 ? mContext->getDrawable(drawableResId) : nullptr);
}

Drawable* TextView::getTextCursorDrawable()const {
    // AOSP TextView.getTextCursorDrawable (TextView.java:4146-4150): lazy
    // inflation from mCursorDrawableRes. The theme supplies the default
    // (Material themes: textCursorDrawable=@drawable/text_cursor_material,
    // a 2dp shape tinted ?attr/colorControlActivated - the caret follows the
    // theme accent). Null is a valid result (legacy Theme declares @null):
    // the caret is simply not drawn. Replaces the old hardcoded-red fallback.
    if (mCursorDrawable == nullptr && mCursorDrawableRes != 0) {
        mCursorDrawable = mContext->getDrawable(mCursorDrawableRes);
    }
    return mCursorDrawable;
}

void TextView::setTextAppearance(Context*context,int resId) {
    // AOSP: obtainStyledAttributes(resId, R.styleable.TextAppearance) directly —
    // skip the string→AttributeSet round-trip the string overload takes.
    if (resId != 0) {
        auto ta = context->obtainStyledAttributes(resId, R::styleable::TextAppearance);
        if (ta) {
            TextAppearanceAttributes attributes;
            attributes.readTextAppearance(context, ta.get());
            applyTextAppearance(&attributes);
        }
    }
}

void TextView::setTextAppearance(int resId) {
    setTextAppearance(mContext,resId);
}

// AOSP TextView.java:4754-4758 — remember the developer's unit, convert to
// pixels against the live display metrics.
void TextView::setTextSizeInternal(int unit, float size, bool shouldRequestLayout) {
    mTextSizeUnit = unit;
    setRawTextSize(applyDimension(unit, size, getDisplayMetricsOrSystem()),
            shouldRequestLayout);
}

void TextView::setTextSize(int unit, float size) {
    // android-36: while auto-size is enabled setTextSize is a no-op
    // (the auto-size machinery owns the size; CTS AutoSizeCallers_
    // setTextSizeIsNoOp).
    if (!isAutoSizeEnabled()) {
        setTextSizeInternal(unit,size,true);
    }
}

// AOSP TextView.java:4719-4721 — the single-arg overload defaults to SP.
void TextView::setTextSize(float size) {
    setTextSize(TypedValue::COMPLEX_UNIT_SP, size);
}

// AOSP TextView.java:4783
int TextView::getTextSizeUnit()const {
    return mTextSizeUnit;
}

// AOSP TextView.java:4741-4752 — Resources.getSystem() is the App singleton
// here (App is-a Context, the process-wide system resources).
const DisplayMetrics& TextView::getDisplayMetricsOrSystem()const {
    if (mContext != nullptr) {
        return mContext->getDisplayMetrics();
    }
    return App::getInstance().getDisplayMetrics();
}

float TextView::getTextSize()const {
    return mTextPaint.getTextSize();
}

float TextView::getScaledTextSize() const {
    return mTextPaint.getTextSize()/mTextPaint.density;
}

float TextView::getTextScaleX()const {
    return mTextPaint.getTextScaleX();
}

void TextView::setTextScaleX(float size) {
    if( size!=mTextPaint.getTextScaleX() ) {
        mUserSetTextScaleX = true;
        mTextPaint.setTextScaleX(size);
        mUserSetTextScaleX = true;
        if(mLayout!=nullptr) {
            LOGD("%p:%d",this,mID,"reset mLayout,textScaledX=%.3f",size);
            nullLayouts();
            requestLayout();
            invalidate();
        }
    }
}

void TextView::setElegantTextHeight(bool elegant) {
    if (elegant != mTextPaint.isElegantTextHeight()) {
        mTextPaint.setElegantTextHeight(elegant);
        if (mLayout != nullptr) {
            nullLayouts();
            requestLayout();
            invalidate();
        }
    }
}

bool TextView::isElegantTextHeight() const {
    return mTextPaint.isElegantTextHeight();
}

void TextView::setFallbackLineSpacing(bool enabled) {
    if (mUseFallbackLineSpacing != enabled) {
        mUseFallbackLineSpacing = enabled;
        if (mLayout != nullptr) {
            nullLayouts();
            requestLayout();
            invalidate();
        }
    }
}

bool TextView::isFallbackLineSpacing() const {
    return mUseFallbackLineSpacing;
}

float TextView::getLetterSpacing() const {
    return mTextPaint.getLetterSpacing();
}

void TextView::setLetterSpacing(float letterSpacing) {
    if (letterSpacing != mTextPaint.getLetterSpacing()) {
        mTextPaint.setLetterSpacing(letterSpacing);

        if (mLayout != nullptr) {
            nullLayouts();
            requestLayout();
            invalidate();
        }
    }
}

void TextView::setFontFeatureSettings(const std::string& fontFeatureSettings) {
    // Mirrors AOSP TextView.setFontFeatureSettings: the value lives on mTextPaint
    // (Paint.mFontFeatureSettings, propagated to MinikinPaint); TextView only
    // forwards + re-layouts. Same shape as setLetterSpacing.
    if (fontFeatureSettings != mTextPaint.getFontFeatureSettings()) {
        mTextPaint.setFontFeatureSettings(fontFeatureSettings);

        if (mLayout != nullptr) {
            nullLayouts();
            requestLayout();
            invalidate();
        }
    }
}

std::string TextView::getFontFeatureSettings() const {
    return mTextPaint.getFontFeatureSettings();
}

// AOSP TextView.getTextLocale (TextView.java:4564).
Locale TextView::getTextLocale() const {
    return mTextPaint.getTextLocale();
}

// AOSP TextView.getTextLocales (TextView.java:4573).
const LocaleList& TextView::getTextLocales() const {
    return mTextPaint.getTextLocales();
}

// AOSP TextView.setTextLocale (TextView.java:4620): an explicit locale latches
// mLocalesChanged so later configuration changes no longer override it.
void TextView::setTextLocale(const Locale& locale) {
    /* AOSP: null Locale -> NullPointerException; an empty marker locale
     * gets the IllegalArgumentException analog (AOSP:4620-4629). */
    if (locale.getLanguage().empty()) throw std::invalid_argument("locale must not be empty");
    mLocalesChanged = true;
    mTextPaint.setTextLocale(locale);
    if (mLayout != nullptr) {
        nullLayouts();
        requestLayout();
        invalidate();
    }
}

// AOSP TextView.setTextLocales (TextView.java:4641).
void TextView::setTextLocales(const LocaleList& locales) {
    mLocalesChanged = true;
    mTextPaint.setTextLocales(locales);
    if (mLayout != nullptr) {
        nullLayouts();
        requestLayout();
        invalidate();
    }
}

void TextView::setJustificationMode(int justificationMode) {
    mJustificationMode = justificationMode;
    if (mLayout != nullptr) {
        nullLayouts();
        requestLayout();
        invalidate();
    }
}
void TextView::setShiftDrawingOffsetForStartOverhang(bool shift) {
    if (mShiftDrawingOffsetForStartOverhang != shift) {
        mShiftDrawingOffsetForStartOverhang = shift;
        if (mLayout != nullptr) {
            nullLayouts();
            requestLayout();
            invalidate();
        }
    }
}

void TextView::setUseBoundsForWidth(bool useBoundsForWidth) {
    if (mUseBoundsForWidth != useBoundsForWidth) {
        mUseBoundsForWidth = useBoundsForWidth;
        if (mLayout != nullptr) {
            nullLayouts();
            requestLayout();
            invalidate();
        }
    }
}
int TextView::getJustificationMode() const {
    return mJustificationMode;
}

int TextView::computeVerticalScrollRange() {
    if (mLayout != nullptr) {
        return mLayout->getHeight();
    }
    return View::computeVerticalScrollRange();
}

int TextView::computeHorizontalScrollRange() {
    if (mLayout != nullptr) {
        return mSingleLine && (mGravity & Gravity::HORIZONTAL_GRAVITY_MASK) == Gravity::LEFT
               ? (int) mLayout->getLineWidth(0) : mLayout->getWidth();
    }
    return View::computeHorizontalScrollRange();
}

int TextView::getHorizontalOffsetForDrawables()const {
    return 0;
}

void TextView::setTextKeepState(CharSequence* text, BufferType type) {
    const int start = getSelectionStart();
    const int end = getSelectionEnd();
    const int len = text->length();
    setText(text, type);
    if (start >= 0 || end >= 0) {
        if (mSpannable != nullptr) {
            Selection::setSelection(mSpannable,
                                    std::max(0, std::min(start, len)),
                                    std::max(0, std::min(end, len)));
        }
    }
}

void TextView::setText(CharSequence* txt) {
    setText(txt,mBufferType);
}

void TextView::clearGesturePreviewHighlight() {
    mGesturePreviewHighlightStart = -1;
    mGesturePreviewHighlightEnd = -1;
    mHighlightPathsBogus = true;
    invalidate();
}

bool TextView::hasGesturePreviewHighlight() const {
    return mGesturePreviewHighlightStart >= 0;
}

void TextView::append(const CharSequence& text) {
    append(text,0,text.length());
}

void TextView::append(const CharSequence& text, int start, int end) {
    /* AOSP TextView.append(CharSequence,int,int): upgrade the buffer when it
     * is NOT yet Editable (`if (!(mText instanceof Editable)) setText(...)`)
     * - the old port-side guard was inverted, so append on a plain buffer
     * never upgraded and the CTS testAppend shape had to be contorted
     * around it (found by the 23-red baseline triage). */
    if (dynamic_cast<Editable*>(mText) == nullptr) {
        setText(mText, BufferType::EDITABLE);
    }
    dynamic_cast<Editable*>(mText)->append(text, start, end);
    if (mAutoLinkMask != 0) {
        bool linksWereAdded = Linkify::addLinks(mSpannable, mAutoLinkMask);
        if (linksWereAdded && mLinksClickable &&!textCanBeSelected()) {
            setMovementMethod(LinkMovementMethod::getInstance());
        }
    }
}

void TextView::setText(int resid) {
    setText(resid, BufferType::NORMAL);
}

void TextView::setText(int resid, BufferType type) {
    // AOSP TextView.setText(resid, type): getResources().getText(resid) -> setText.
    // Context::getText is the UTF-16 door — the old getString()+utf8_utf16
    // round-tripped pool-u16 -> UTF-8 -> u16.
    setText(new SpannedString(mContext->getText(resid)), type);  // ownership transfers to mText
}

void TextView::setText(const CharSequence& txt) {
    // Borrowed + copied (the CharSequence* overload takes ownership); the
    // fresh SpannedString is then transferred through it.
    setText(new SpannedString(&txt));
}

void TextView::setText(const std::u16string&txt) {
    // The UTF-16 door (android:text inflation rides this). AOSP setText stores
    // the caller's CharSequence by reference — zero copies; under the ownership
    // model the floor is the single String materialization (the old
    // vector -> CharWrapper -> String chain copied the text three times).
    setText(new String(txt), mBufferType);
    if(mTransformed == nullptr)
        mTransformed = mText;
}

void TextView::setText(const std::string&txt) {
    // One decode, one move into the owned String — the single transient.
    setText(new String(TextUtils::utf8_utf16(txt)), mBufferType);
    if(mTransformed == nullptr)
        mTransformed = mText;
}

void TextView::setText(const std::vector<char16_t>&text, int start, int len) {
    // AOSP String(char[], offset, count) semantics (what CharWrapper's
    // toString constructs): negative index/len or offset+len past the array
    // throws IndexOutOfBounds — without the check the (1, size) leg read
    // past the buffer (valgrind: invalid read; CTS SetText2's three
    // throw-arms).
    if (start < 0 || len < 0 || (size_t)(start + len) > text.size()) {
        throw std::out_of_range("setText: start/len out of bounds");
    }
    int oldlen = 0;
    if (mText != nullptr) {
        oldlen = mText->length();
        sendBeforeTextChanged(*mText, 0, oldlen, len);
    } else {
        String ss;
        sendBeforeTextChanged(ss, 0, 0, len);
    }
    if (mCharWrapper == nullptr) {
        mCharWrapper = new CharWrapper(text, start, len);
    } else {
        mCharWrapper->set(text, start, len);
    }
    setText(mCharWrapper, mBufferType, false, oldlen);
}

void TextView::setText(CharSequence* text, BufferType type) {
    setText(text, type, true, 0);

    if (mCharWrapper != nullptr) {
        mCharWrapper->mChars.clear();// = null;
    }
}

void TextView::setText(CharSequence* text, TextView::BufferType type, bool notifyBefore, int oldlen) {
    // Capture the text state being replaced. It is freed ONLY after
    // checkForRelayout() below has torn down any DynamicLayout referencing it (a
    // DynamicLayout dereferences its base text in its destructor, so freeing the
    // text earlier crashes in ~DynamicLayout). See the CharSequence ownership rule.
    /* De-alias at entry: AOSP may store the same object as mText AND
     * mTransformed AND mHint (GC keeps one copy); the port cannot — every
     * layout-safe free and ~TextView would double-free it. If the caller
     * handed us the live hint (setText(getHint())), work on a fresh owned
     * copy from here on; mText, mTransformed and the tail free logic all
     * see an owned pointer. */
    if (text != nullptr && text == mHint) {
        text = TextUtils::stringOrSpannedString(text);
    }
    CharSequence* prevText = mText;
    CharSequence* prevTransformed = mTransformed;
    // Free a now-orphaned previous value of `text` after transforming it. A transform
    // (removeSuggestionSpans / InputFilter) may return a fresh object that supersedes
    // `text`, orphaning it. Free the orphan unless it is a pointer setText manages
    // elsewhere: mCharWrapper (a reused member, freed once in the dtor), prevText /
    // prevTransformed (the old mText/mTransformed, freed by the layout-safe logic at the
    // end of this function), or mHint (a caller may legitimately pass the live hint —
    // setText(getHint()); setHint owns it). Same guard the EDITABLE/SPANNABLE/Precomputed
    // branches use.
    auto freeOrphan = [&](CharSequence* p) {
        if (p != nullptr && p != mCharWrapper && p != prevText && p != prevTransformed
                && p != mHint) {
            delete p;
        }
    };

    /* App-quit gate: once the app is tearing down nothing will ever draw this
     * view again, yet data-driven listeners (deskclock's per-second timer
     * update) keep calling setText into half-dismantled trees — the freshly
     * built text (removeSuggestionSpans copy et al.) then orphans when the
     * dying view's slot never settles (vg VM arms: the 50KB TimerItem text
     * cluster). Drop the update and free the caller-transferred text per the
     * contract instead; runtime behavior is untouched (the flag is only set
     * during app teardown). */
    App* quitApp = App::peekInstance();
    if (quitApp != nullptr && quitApp->isQuitting()) {
        static int sDroppedAtQuit = 0;
        if (sDroppedAtQuit++ < 3) {
            LOGI("setText dropped during quit (view=%p)", (void*)this);
        }
        freeOrphan(text);
        return;
    }

    mTextSetFromXmlOrResourceId = false;
    if (text == nullptr) {
        text = new SpannedString(u"");
    }

    // If suggestions are not enabled, remove the suggestion spans from the text.
    // removeSuggestionSpans returns a fresh SpannableStringBuilder (a copy) when the
    // source is a Spanned-but-not-Spannable, orphaning the original — free it.
    if (!isSuggestionsEnabled()) {
        CharSequence* original = text;
        text = removeSuggestionSpans(text);
        if (text != original) freeOrphan(original);
    }

    // AOSP TextView.setText(CharSequence, BufferType) applies every installed
    // InputFilter before wrapping the result in Editable/Spannable.
    {
        SpannedString empty(u"");
        for (size_t i = 0; i < mFilters.size(); ++i) {
            InputFilter* filter = mFilters[i];
            if (filter == nullptr) continue;
            CharSequence* original = text;
            CharSequence* filtered = filter->filter(text, 0, text->length(),
                    &empty, 0, 0);
            if (filtered != nullptr && filtered != text) {
                text = filtered;
                freeOrphan(original);
            }
        }
    }

    if (!mUserSetTextScaleX) mTextPaint.setTextScaleX(1.0f);

    // Marquee-via-span trigger (AOSP 7355-7365): if the text has a MARQUEE
    // ellipsis span attached, configure fading edges + ellipsize. Disabled in
    // CDROID: getSpanStart() takes a ParcelableSpan* (a span pointer), but AOSP
    // passes the TruncateAt enum itself as the span tag — CDROID hasn't ported
    // that tag-as-span mechanism, so there is no MARQUEE span object to look up.
    // The XML/android:ellipsize=marquee path (handled in setEllipsize, ~line 405)
    // already drives marquee setup, so this stays deferred.
#if 0
    Spanned* spannedText = dynamic_cast<Spanned*>(text);
    if (spannedText && spannedText->getSpanStart(TextUtils::TruncateAt::MARQUEE) >= 0) {
        if (ViewConfiguration::get(mContext).isFadingMarqueeEnabled()) {
            setHorizontalFadingEdgeEnabled(true);
            mMarqueeFadeMode = MARQUEE_FADE_NORMAL;
        } else {
            setHorizontalFadingEdgeEnabled(false);
            mMarqueeFadeMode = MARQUEE_FADE_SWITCH_SHOW_ELLIPSIS;
        }
        setEllipsize(TextUtils::TruncateAt::MARQUEE);
    }
#endif

    /* AOSP TextView.setText applies NO InputFilters on the programmatic
     * path - filters live on the Editable and fire on user edits
     * (SpannableStringBuilder insert/replace through the input pipeline).
     * The old unconditional loop here stripped programmatic text instead
     * (NumberPicker's DIGIT filter ate "One" -> "", the selection-cases
     * crash). setFilters(Editable, mFilters) still installs them for the
     * user-edit path. */

    if (notifyBefore) {
        if (mText != nullptr) {
            oldlen = mText->length();
            sendBeforeTextChanged(*mText, 0, oldlen, text->length());
        } else {
            String ss;
            sendBeforeTextChanged(ss, 0, 0, text->length());
        }
    }
    bool needEditableForNotification = false;

    if (/*mListeners != nullptr &&*/ mListeners.size() != 0) {
        needEditableForNotification = true;
    }

    PrecomputedText* precomputed =dynamic_cast<PrecomputedText*>(text);
    if ( (type == BufferType::EDITABLE) || (getKeyListener() != nullptr)|| needEditableForNotification) {
        createEditorIfNeeded();
        mEditor->forgetUndoRedo();
        // Wrap the buffer in an Editable (Android's mEditableFactory.newEditable) so
        // that Editor/Selection can operate on it. SpannableStringBuilder(CharSequence*)
        // COPIES the source content + clones spans (spannablestring.cc), so wrapping
        // orphans the original `text`. Free that original here unless it is a pointer
        // setText manages elsewhere: mCharWrapper (reused member, freed once in dtor),
        // or prevText/prevTransformed (old mText/mTransformed, freed by the layout-safe
        // logic at the end of this function). A fresh caller object passed to the
        // transfer-ownership setText(CharSequence*) would otherwise leak.
        if (!dynamic_cast<Editable*>(text)) {
            CharSequence* original = text;
            // mEditableFactory (default: new SpannableStringBuilder) COPIES the source
            // content + clones spans, orphaning `original` — freed below unless setText
            // manages it elsewhere. Going through the factory (not a hardcoded new) lets
            // setEditableFactory() customize buffer creation, like Android.
            text = mEditableFactory(text);
            freeOrphan(original);
        }
        //setFilters(t, mFilters);
        InputMethodManager* imm = getInputMethodManager();
        if (imm != nullptr) imm->restartInput(this);
    } else if (precomputed != nullptr) {
        if (mTextDir == nullptr) {
            mTextDir = getTextDirectionHeuristic();
        }
        const auto lbConfig=LineBreakConfig::getLineBreakConfig(mLineBreakStyle, mLineBreakWordStyle);
        const int checkResult = precomputed->getParams().checkResultUsable(getPaint(), mTextDir, mBreakStrategy,
                                mHyphenationFrequency,lbConfig);
        const PrecomputedText::Params textMetricsParams(mTextPaint,lbConfig,getTextDirectionHeuristic(),mBreakStrategy, mHyphenationFrequency);
        switch (checkResult) {
        case PrecomputedText::Params::UNUSABLE:
            LOGE("PrecomputedText's Parameters don't match the parameters of this TextView."
                 "Consider using setTextMetricsParams(precomputedText.getParams()) "
                 "to override the settings of this TextView: "
                 "PrecomputedText: "// + precomputed.getParams()
                 "TextView: ");// + getTextMetricsParams());
            break;
        case PrecomputedText::Params::NEED_RECOMPUTE:
            // create() returns a NEW PrecomputedText owning its own content copy
            // (PrecomputedText's ctor news a SpannableString from the source), so the
            // original incoming `text` (a PrecomputedText) is superseded. AOSP follows
            // this with `text = precomputed`; CDROID dropped the recompute result,
            // leaking the new object AND discarding the recomputed metrics. Use the
            // recomputed one and free the original unless setText frees it as prevText
            // (setText(mText) case) or it's the reused mCharWrapper — same ownership
            // guard as the EDITABLE-wrap branch above.
            precomputed = PrecomputedText::create(precomputed, textMetricsParams);
            {
                CharSequence* original = text;
                text = precomputed;
                freeOrphan(original);
            }
            break;
        case PrecomputedText::Params::USABLE:/*pass through*/
            break;
        }
    } else if (type == BufferType::SPANNABLE || mMovement != nullptr) {
        // mSpannableFactory wraps `text` in a fresh Spannable (default: new
        // SpannableString, which COPIES the source) — same copy-and-orphan hazard as
        // the EDITABLE branch above. Free the original unless setText manages it
        // elsewhere (mCharWrapper member, or prevText/prevTransformed freed at the end).
        CharSequence* original = text;
        text = mSpannableFactory(text);
        freeOrphan(original);
    } else if (dynamic_cast<CharWrapper*>(text)!=nullptr) {
        // Flatten the char-array wrapper into an owned String* (CharWrapper is
        // never Spanned, so stringOrSpannedString takes its toString() branch ->
        // a caller-owned String*). That result folds into mText below, which
        // TextView owns (freed on the next setText / dtor via the deferred
        // prevText/prevTransformed path). The original `text` here is always the
        // reused mCharWrapper member (the only CharWrapper instance), so — unlike
        // the SPANNABLE/Precomputed branches above — no ownership guard / delete
        // of the original is needed.
        text = TextUtils::stringOrSpannedString(text);
    }
    if (mAutoLinkMask != 0) {
        // AOSP wraps non-Spannable buffers via mSpannableFactory.newSpannable
        // before addLinks; `text = s2` only on success (the wrapped copy is
        // discarded otherwise — AOSP relies on GC there).
        Spannable* s2 = dynamic_cast<Spannable*>(text);
        CharSequence* original = nullptr;
        if (s2 == nullptr) {
            original = text;
            s2 = dynamic_cast<Spannable*>(mSpannableFactory(text));
        }
        if (s2 != nullptr && Linkify::addLinks(s2, mAutoLinkMask)) {
            if (original != nullptr) {
                text = s2;
                freeOrphan(original);
                if (type != BufferType::EDITABLE) type = BufferType::SPANNABLE;
            }
            setTextInternal(text);
            // Do not change the movement method for text that support text selection as it
            // would prevent an arbitrary cursor displacement.
            if (mLinksClickable &&!textCanBeSelected()) {
                setMovementMethod(LinkMovementMethod::getInstance());
            }
        } else if (original != nullptr) {
            delete s2; // addLinks failed — discard the wrapped copy (AOSP: GC)
        }
    }
    mBufferType = type;
    setTextInternal(text);

    if (mTransformation == nullptr) {
        mTransformed = text;
    } else {
        mTransformed = mTransformation->getTransformation(*text, *this);
    }
    if (mTransformed == nullptr) {
        // Should not happen if the transformation method follows the non-null postcondition.
        mTransformed = new SpannedString(u"");
    }

    const int textLength = text->length();
    const bool isOffsetMapping = dynamic_cast<OffsetMapping*>(mTransformed);
    if (dynamic_cast<Spannable*>(text) && !mAllowTransformationLengthChange) {
        Spannable* sp = dynamic_cast<Spannable*>(text);
        // Remove any ChangeWatchers that might have come from other TextViews.
        auto watchers = sp->getSpans(0, sp->length(), make_span_filter<ChangeWatcher>());
        const int count = watchers.size();
        for (int i = 0; i < count; i++) {
            sp->removeSpan(watchers[i]);
        }

        if (mChangeWatcher == nullptr) mChangeWatcher = new ChangeWatcher(this);

        sp->setSpan(mChangeWatcher, 0, textLength, Spanned::SPAN_INCLUSIVE_INCLUSIVE
                    | (CHANGE_WATCHER_PRIORITY << Spanned::SPAN_PRIORITY_SHIFT));

        if (mEditor != nullptr) mEditor->addSpanWatchers(*sp);

        if (mTransformation != nullptr) {
            const int priority = isOffsetMapping ? OFFSET_MAPPING_SPAN_PRIORITY : 0;
            sp->setSpan(mTransformation, 0, textLength, Spanned::SPAN_INCLUSIVE_INCLUSIVE
                        | (priority << Spanned::SPAN_PRIORITY_SHIFT));
        }

        if (mMovement != nullptr) {
            mMovement->initialize(*this, *sp);//(Spannable*) text);

            /*
             * Initializing the movement method will have set the
             * selection, so reset mSelectionMoved to keep that from
             * interfering with the normal on-focus selection-setting.
             */
            if (mEditor != nullptr) mEditor->mSelectionMoved = false;
        }
    }
    if (mLayout != nullptr) {
        checkForRelayout();
    }

    // checkForRelayout() has either rebuilt mLayout (now referencing the new
    // mText/mTransformed) or null'd it via nullLayouts() (the old DynamicLayout is
    // destroyed); if mLayout was already null, nothing referenced the old text. In
    // every case no DynamicLayout references prevText/prevTransformed now, so they
    // are safe to free. Never free the incoming `text` (re-adopted, e.g.
    // setText(mText) from setTransformationMethod), mCharWrapper (a reused member),
    // or the now-current mText/mTransformed. prevTransformed may have aliased
    // prevText (no-transform case) — free each owned object at most once.
    auto isKept = [&](CharSequence* p) {
        return p == text || p == mCharWrapper || p == mText || p == mTransformed;
    };
    /* Composing-cache invalidation on buffer swap: Editor caches the composing
     * state (mComposingSpan + [start,end)) against the buffer it was installed
     * on. prevText is about to be freed and its owned spans swept with it, so
     * the cache must not outlive it — a later IME commitText would drive
     * removeSpan/length through the freed buffer (crash #13: Clear-query
     * setText("") mid-composition, space commit faulted in Editor). AOSP keeps
     * no such cache (composing rides SPAN_COMPOSING flags on the live buffer,
     * which the swap discards naturally). finishComposingText runs with mText
     * already re-pointed at the new buffer: its span lookup misses there (the
     * span lives on prevText) and only the cache reset lands. */
    if (mEditor != nullptr && prevText != nullptr && prevText != text) {
        mEditor->finishComposingText();
    }
    if (prevTransformed != nullptr && prevTransformed != prevText && !isKept(prevTransformed)) {
        delete prevTransformed;
    }
    if (prevText != nullptr && !isKept(prevText)) {
        delete prevText;
    }

    sendOnTextChanged(*text, 0, oldlen, textLength);
    onTextChanged(*text, 0, oldlen, textLength);

    mHideHint = false;
    //notifyViewAccessibilityStateChangedIfNeeded(AccessibilityEvent.CONTENT_CHANGE_TYPE_TEXT);
    if (needEditableForNotification) {
        sendAfterTextChanged(*dynamic_cast<Editable*>(text));
    } else {
        //notifyListeningManagersAfterTextChanged();
    }
    if (mEditor != nullptr) {
        //SelectionModifierCursorController depends on textCanBeSelected, which depends on text
        mEditor->prepareCursorControllers();
        //mEditor->maybeFireScheduledRestartInputForSetText();
    }
}

CharSequence& TextView::getText() {
    return *mText;
}

int TextView::length()const {
    return mText->length();
}

CharSequence* TextView::getTransformed()const {
    return mTransformed;
}

Editable* TextView::getEditableText()const {
    return dynamic_cast<Editable*>(mText);
}

void TextView::setHint(int resid) {
    // u16 door (same NotFound-throw semantics as the old getString route).
    setHint(mContext->getText(resid));
}

void TextView::setHint(const std::u16string& hint) {
    // UTF-16 door; same routing as the std::string overload minus the decode.
    setHint(new SpannedString(hint));
}

void TextView::setHint(const CharSequence& hint) {
    // Borrowed + copied (the CharSequence* overload takes ownership; this
    // form copies so callers can pass live buffers, e.g. the
    // transfer-text-to-hint idiom in NumericTextView).
    setHint(new SpannedString(&hint));
}

void TextView::setHint(const std::string& hint) {
    // Android: mHint = TextUtils.stringOrSpannedString(hint) — wrap the plain string
    // in a SpannedString and route through setHint(CharSequence*) → setHintInternal,
    // which frees the previous mHint at a layout-safe point (capture→checkForRelayout→free).
    setHint(new SpannedString(TextUtils::utf8_utf16(hint)));
}

void TextView::setHint(CharSequence*hint) {
    setHintInternal(hint);
    if (mEditor != nullptr && isInputMethodTarget()) {
        //mEditor->reportExtractedText();
    }
}

void TextView::setHintInternal(CharSequence* hint) {
    mHideHint = false;
    // Capture the hint being replaced. It is freed ONLY after checkForRelayout()
    // below has torn down any DynamicLayout referencing it: mHintLayout may be a
    // DynamicLayout whose mBase == mHint, and its destructor dereferences mBase
    // (removeSpan on the watcher). Freeing earlier crashes in ~DynamicLayout.
    // Mirrors setText()'s layout-safe free point; see the CharSequence ownership rule.
    CharSequence* prevHint = mHint;
    mHint = TextUtils::stringOrSpannedString(hint);

    if (mLayout != nullptr) {
        checkForRelayout();
    }

    // checkForRelayout() has either rebuilt mHintLayout (now on the new mHint) or
    // null'd it via nullLayouts() (old mHintLayout destroyed); if there was no
    // layout, nothing referenced prevHint. In every case no DynamicLayout
    // references prevHint now, so it is safe to free.
    //
    // stringOrSpannedString(hint) allocated a NEW object (SpannedString copy or
    // toString() String*); it did NOT consume `hint`. Since setHint(CharSequence*)
    // transfers ownership of `hint`, both the replaced prevHint and the incoming
    // hint must be freed here. Two aliasing guards:
    //   - hint == mText: reachable via setHint(&getText()) — getText() returns
    //     CharSequence& to mText's object, &getText() is that object's address,
    //     i.e. the mText pointer. mText is owned by TextView (freed in dtor), so
    //     never free it here. (Also covers mText==mCharWrapper, where &getText()
    //     yields the CharWrapper address.)
    //   - hint == prevHint: setHint(getHint()) — getHint() returns the mHint
    //     pointer, so hint==prevHint; free that shared object once (as prevHint).
    const bool hintIsPrevHint = (hint == prevHint);
    if (prevHint != nullptr) delete prevHint;
    if (hint != nullptr && hint != mText && !hintIsPrevHint) delete hint;

    if (mText->length() == 0) {
        invalidate();
    }

    // Invalidate display list if hint is currently used
    if (mEditor != nullptr && mText->length() == 0 && mHint != nullptr) {
        mEditor->invalidateTextDisplayList();
    }
}

CharSequence* TextView::getHint()const {
    return mHint;
}

bool TextView::getDefaultEditable()const {
    return false;
}

void TextView::createEditorIfNeeded() {
    if (mEditor == nullptr) {
        mEditor = new Editor(this);
    }
}

Editor* TextView::getEditor() {
    return mEditor;
}

void TextView::setMovementMethod(MovementMethod* movement) {
    // android-36 TextView.java:2807-2816: store, upgrade the buffer when a
    // method arrives before any Spannable exists, then the focusable/
    // clickable fix-up (a movement method makes the view focusable-clickable
    // — the missing call left LinkMovement CTS's clickable=true arm red).
    if (mMovement != movement) {
        mMovement = movement;
        if (movement != nullptr && mSpannable == nullptr) {
            setText(mText);
        }
        fixFocusableAndClickableSettings();
    }
    if ((mMovement != nullptr) && (mLayout != nullptr) && (mSpannable != nullptr)) {
        mMovement->initialize(*this, *mSpannable);
    }
}

void TextView::fixFocusableAndClickableSettings() {
    if ((mMovement != nullptr) || (mEditor != nullptr && mEditor->mKeyListener != nullptr)) {
        setFocusable(FOCUSABLE);
        /* AOSP behavior contract: an editable editor is touch-focusable —
         * tapping it takes focus, and View::onTouchEvent's touch-to-focus
         * (isFocusableInTouchMode gate) then drives TextView::onFocusChanged,
         * which shows the soft keyboard. Without the touch-mode flag a tap on
         * an editor does nothing (focus stays where it was) and the keyboard
         * only ever appears through the physical-key wake path. */
        setFocusableInTouchMode(true);
        setClickable(true);
        setLongClickable(true);
    } else {
        setFocusable(FOCUSABLE_AUTO);
        setClickable(false);
        setLongClickable(false);
    }
}

void TextView::setWidth(int pixels) {
    mMaxWidth = (mMinWidth = pixels);
    mMaxWidthMode = (mMinWidthMode = PIXELS);

    requestLayout();
    invalidate();
}

void TextView::setLineSpacing(float add, float mult) {
    if ((mSpacingAdd != add) || (mSpacingMult != mult)) {
        mSpacingAdd = add;
        mSpacingMult = mult;
        if (mLayout != nullptr) {
            nullLayouts();
            requestLayout();
            invalidate();
        }
    }
}

float TextView::getLineSpacingMultiplier()const {
    return mSpacingMult;
}

float TextView::getLineSpacingExtra()const {
    return mSpacingAdd;
}


void TextView::checkForResize() {
    bool sizeChanged = false;
    if (mLayout != nullptr) {
        // Check if our width changed
        if (mLayoutParams->width == LayoutParams::WRAP_CONTENT) {
            sizeChanged = true;
            invalidate();
        }
        // Check if our height changed
        if (mLayoutParams->height == LayoutParams::WRAP_CONTENT) {
            const int desiredHeight = getDesiredHeight();
            if (desiredHeight != this->getHeight()) {
                sizeChanged = true;
            }
        } else if (mLayoutParams->height == LayoutParams::MATCH_PARENT) {
            if (mDesiredHeightAtMeasure >= 0) {
                const int desiredHeight = getDesiredHeight();
                if (desiredHeight != mDesiredHeightAtMeasure) {
                    sizeChanged = true;
                }
            }
        }
    }
    if (sizeChanged) {
        requestLayout();
        // caller will have already invalidated
    }
}

void TextView::checkForRelayout() {
    // If we have a fixed width, we can just swap in a new text layout
    // if the text height stays the same or if the view height is fixed.
    // mLayout can still be null when an edit arrives before the first
    // measure (AOSP's setText always makes one; CDROID defers to layout).
    if(mLayoutParams==nullptr || mLayout==nullptr) return;
    if (( (mLayoutParams->width != LayoutParams::WRAP_CONTENT)
            || (mMaxWidthMode == mMinWidthMode && mMaxWidth == mMinWidth))
            && ((mHint==nullptr)||(mHintLayout!=nullptr) )
            && (mRight - mLeft - getCompoundPaddingLeft() - getCompoundPaddingRight() > 0)) {
        // Static width, so try making a new text layout.

        const int oldht = mLayout->getHeight();
        const int want = mLayout->getWidth();
        const int hintWant = mHintLayout ?mHintLayout->getWidth():0;

        /*
         * No need to bring the text into view, since the size is not
         * changing (unless we do the requestLayout(), in which case it
         * will happen at measure).
         */
        makeNewLayout(want, hintWant, &UNKNOWN_BORING, &UNKNOWN_BORING,
                      mRight - mLeft - getCompoundPaddingLeft() - getCompoundPaddingRight(),
                      false);
        if (mEllipsize != TextUtils::TruncateAt::MARQUEE) {
            // In a fixed-height view, so use our new text layout.
            if (mLayoutParams->height != LayoutParams::WRAP_CONTENT
                    && mLayoutParams->height != LayoutParams::MATCH_PARENT) {
                autoSizeText();
                invalidate();
                return;
            }

            // Dynamic height, but height has stayed the same,
            // so use our new text layout.
            if ( (mLayout->getHeight() == oldht) && ((mHintLayout==nullptr) || (mHintLayout->getHeight() == oldht))) {
                autoSizeText();
                invalidate();
                return;
            }
        }

        // We lose: the height has changed and we have a dynamic height.
        // Request a new view layout using our new text layout.
        requestLayout();
        invalidate();
    } else {
        // Dynamic width, so we have no choice but to request a new
        // view layout with a new text layout.
        nullLayouts();
        requestLayout();
        invalidate();
    }
}

bool TextView::isShowingHint()const {
    return TextUtils::isEmpty(mText) && !TextUtils::isEmpty(mHint) && !mHideHint;
}

bool TextView::bringTextIntoView() {
    Layout* layout = isShowingHint() ? mHintLayout : mLayout;
    int line = 0;
    if ((mGravity & Gravity::VERTICAL_GRAVITY_MASK) == Gravity::BOTTOM) {
        line = layout->getLineCount() - 1;
    }

    const int dir = layout->getParagraphDirection(line);
    const int hspace = mRight - mLeft - getCompoundPaddingLeft() - getCompoundPaddingRight();
    const int vspace = mBottom - mTop - getExtendedPaddingTop() - getExtendedPaddingBottom();
    const int ht = layout->getHeight();
    int scrollx, scrolly;

    Layout::Alignment a = layout->getParagraphAlignment(line);

    // Convert to left, center, or right alignment.
    if (a == Layout::Alignment::ALIGN_NORMAL) {
        a = (dir == Layout::DIR_LEFT_TO_RIGHT) ? Layout::Alignment::ALIGN_LEFT : Layout::Alignment::ALIGN_RIGHT;
    } else if (a == Layout::Alignment::ALIGN_OPPOSITE) {
        a = (dir == Layout::DIR_LEFT_TO_RIGHT) ? Layout::Alignment::ALIGN_RIGHT : Layout::Alignment::ALIGN_LEFT;
    }

    if (a == Layout::Alignment::ALIGN_CENTER) {
        /*
         * Keep centered if possible, or, if it is too wide to fit,
         * keep leading edge in view.
         */

        int left = (int) std::floor(layout->getLineLeft(line));
        int right = (int) std::ceil(layout->getLineRight(line));
        if (right - left < hspace) {
            scrollx = (right + left) / 2 - hspace / 2;
        } else {
            if (dir < 0) {
                scrollx = right - hspace;
            } else {
                scrollx = left;
            }
        }
    } else if (a == Layout::Alignment::ALIGN_RIGHT) {
        int right = (int) std::ceil(layout->getLineRight(line));
        scrollx = right - hspace;
    } else { // a == Layout.Alignment.ALIGN_LEFT (will also be the default)
        scrollx = (int) std::floor(layout->getLineLeft(line));
    }
    if (ht < vspace) {
        scrolly = 0;
    } else {
        if ((mGravity & Gravity::VERTICAL_GRAVITY_MASK) == Gravity::BOTTOM) {
            scrolly = ht - vspace;
        } else {
            scrolly = 0;
        }
    }

    if (scrollx != mScrollX || scrolly != mScrollY) {
        scrollTo(scrollx, scrolly);
        return true;
    } else {
        return false;
    }
}

bool TextView::bringPointIntoView(int offset) {
    if (isLayoutRequested()) {
        mDeferScroll = offset;
        return false;
    }
    bool changed = false;

    Layout* layout = isShowingHint() ? mHintLayout : mLayout;

    if (layout == nullptr) return changed;

    const int line = layout->getLineForOffset(offset);

    int grav;
    switch (layout->getParagraphAlignment(line)) {
    case Layout::ALIGN_LEFT :
        grav = 1;
        break;
    case Layout::ALIGN_RIGHT:
        grav = -1;
        break;
    case Layout::ALIGN_NORMAL:
        grav = layout->getParagraphDirection(line);
        break;
    case Layout::ALIGN_OPPOSITE:
        grav = -layout->getParagraphDirection(line);
        break;
    case Layout::ALIGN_CENTER:
    default:
        grav = 0;
        break;
    }
    // We only want to clamp the cursor to fit within the layout width
    // in left-to-right modes, because in a right to left alignment,
    // we want to scroll to keep the line-right on the screen, as other
    // lines are likely to have text flush with the right margin, which
    // we want to keep visible.
    // A better long-term solution would probably be to measure both
    // the full line and a blank-trimmed version, and, for example, use
    // the latter measurement for centering and right alignment, but for
    // the time being we only implement the cursor clamping in left to
    // right where it is most likely to be annoying.
    const bool clamped = grav > 0;
    // FIXME: Is it okay to truncate this, or should we round?
    const int x = (int) layout->getPrimaryHorizontal(offset, clamped);
    const int top = layout->getLineTop(line);
    const int bottom = layout->getLineTop(line + 1);

    int left = (int) std::floor(layout->getLineLeft(line));
    int right = (int) std::ceil(layout->getLineRight(line));
    int ht = layout->getHeight();

    int hspace = mRight - mLeft - getCompoundPaddingLeft() - getCompoundPaddingRight();
    int vspace = mBottom - mTop - getExtendedPaddingTop() - getExtendedPaddingBottom();
    if (!mHorizontallyScrolling && right - left > hspace && right > x) {
        // If cursor has been clamped, make sure we don't scroll.
        right = std::max(x, left + hspace);
    }

    int hslack = (bottom - top) / 2;
    int vslack = hslack;

    if (vslack > vspace / 4) {
        vslack = vspace / 4;
    }
    if (hslack > hspace / 4) {
        hslack = hspace / 4;
    }

    int hs = mScrollX;
    int vs = mScrollY;

    if (top - vs < vslack) {
        vs = top - vslack;
    }
    if (bottom - vs > vspace - vslack) {
        vs = bottom - (vspace - vslack);
    }
    if (ht - vs < vspace) {
        vs = ht - vspace;
    }
    if (0 - vs > 0) {
        vs = 0;
    }

    if (grav != 0) {
        if (x - hs < hslack) {
            hs = x - hslack;
        }
        if (x - hs > hspace - hslack) {
            hs = x - (hspace - hslack);
        }
    }

    if (grav < 0) {
        if (left - hs > 0) {
            hs = left;
        }
        if (right - hs < hspace) {
            hs = right - hspace;
        }
    } else if (grav > 0) {
        if (right - hs < hspace) {
            hs = right - hspace;
        }
        if (left - hs > 0) {
            hs = left;
        }
    } else { /* grav == 0 */
        if (right - left <= hspace) {
            /*
             * If the entire text fits, center it exactly.
             */
            hs = left - (hspace - (right - left)) / 2;
        } else if (x > right - hslack) {
            /*
             * If we are near the right edge, keep the right edge
             * at the edge of the view.
             */
            hs = right - hspace;
        } else if (x < left + hslack) {
            /*
             * If we are near the left edge, keep the left edge
             * at the edge of the view.
             */
            hs = left;
        } else if (left > hs) {
            /*
             * Is there whitespace visible at the left?  Fix it if so.
             */
            hs = left;
        } else if (right < hs + hspace) {
            /*
             * Is there whitespace visible at the right?  Fix it if so.
             */
            hs = right - hspace;
        } else {
            /*
             * Otherwise, float as needed.
             */
            if (x - hs < hslack) {
                hs = x - hslack;
            }
            if (x - hs > hspace - hslack) {
                hs = x - (hspace - hslack);
            }
        }
    }

    if (hs != mScrollX || vs != mScrollY) {
        if (mScroller == nullptr) {
            scrollTo(hs, vs);
        } else {
            const long duration = AnimationUtils::currentAnimationTimeMillis() - mLastScroll;
            int dx = hs - mScrollX;
            int dy = vs - mScrollY;

            if (duration > ANIMATED_SCROLL_GAP) {
                mScroller->startScroll(mScrollX, mScrollY, dx, dy);
                awakenScrollBars(mScroller->getDuration(),true);
                invalidate();
            } else {
                if (!mScroller->isFinished()) {
                    mScroller->abortAnimation();
                }

                scrollBy(dx, dy);
            }

            mLastScroll = AnimationUtils::currentAnimationTimeMillis();
        }

        changed = true;
    }

    if (isFocused()) {
        // This offsets because getInterestingRect() is in terms of viewport coordinates, but
        // requestRectangleOnScreen() is in terms of content coordinates.

        // The offsets here are to ensure the rectangle we are using is
        // within our view bounds, in case the cursor is on the far left
        // or right.  If it isn't withing the bounds, then this request
        // will be ignored.
        Rect mTempRect;
        mTempRect.set(x - 2, top, x + 2, bottom);
        getInterestingRect(mTempRect, line);
        mTempRect.offset(mScrollX, mScrollY);

        /* FLAG_REQUEST_RECTANGLE_WITH_SOURCE (android-37.1, the aconfig fold
         * View::sRequestRectangleWithSource — off by default): the cursor
         * request reports its source. Flag off keeps the original 2-arg call
         * (UNDEFINED), the shape android-36's own source ships. */
        if (View::sRequestRectangleWithSource) {
            if (requestRectangleOnScreen(mTempRect, false,
                    RECTANGLE_ON_SCREEN_REQUEST_SOURCE_TEXT_CURSOR)) {
                changed = true;
            }
        } else if (requestRectangleOnScreen(mTempRect)) {
            changed = true;
        }
    }

    return changed;
}

bool TextView::moveCursorToVisibleOffset() {
    if (dynamic_cast<Spannable*>(mText)==nullptr) {
        return false;
    }
    const int start = getSelectionStart();
    const int end = getSelectionEnd();
    if (start != end) {
        return false;
    }

    // First: make sure the line is visible on screen:

    int line = mLayout->getLineForOffset(start);

    const int top = mLayout->getLineTop(line);
    const int bottom = mLayout->getLineTop(line + 1);
    const int vspace = mBottom - mTop - getExtendedPaddingTop() - getExtendedPaddingBottom();
    int vslack = (bottom - top) / 2;
    if (vslack > vspace / 4) {
        vslack = vspace / 4;
    }
    const int vs = mScrollY;

    if (top < (vs + vslack)) {
        line = mLayout->getLineForVertical(vs + vslack + (bottom - top));
    } else if (bottom > (vspace + vs - vslack)) {
        line = mLayout->getLineForVertical(vspace + vs - vslack - (bottom - top));
    }

    // Next: make sure the character is visible on screen:

    const int hspace = mRight - mLeft - getCompoundPaddingLeft() - getCompoundPaddingRight();
    const int hs = mScrollX;
    const int leftChar = mLayout->getOffsetForHorizontal(line, hs);
    const int rightChar = mLayout->getOffsetForHorizontal(line, hspace + hs);

    // line might contain bidirectional text
    const int lowChar = leftChar < rightChar ? leftChar : rightChar;
    const int highChar = leftChar > rightChar ? leftChar : rightChar;

    int newStart = start;
    if (newStart < lowChar) {
        newStart = lowChar;
    } else if (newStart > highChar) {
        newStart = highChar;
    }

    if (newStart != start) {
        Selection::setSelection(mSpannable, newStart);
        return true;
    }
    return false;
}

void TextView::getInterestingRect(Rect& r, int line) {
    convertFromViewportToContentCoordinates(r);

    // Rectangle can can be expanded on first and last line to take
    // padding into account.
    // TODO Take left/right padding into account too?
    if (line == 0) r.top -= getExtendedPaddingTop();
    if (line == mLayout->getLineCount() - 1) r.width +=getExtendedPaddingTop() + getExtendedPaddingBottom();
}

void TextView::convertFromViewportToContentCoordinates(Rect& r) {
    const int horizontalOffset = viewportToContentHorizontalOffset();
    r.left += horizontalOffset;
    r.width += horizontalOffset;

    const int verticalOffset = viewportToContentVerticalOffset();
    r.top += verticalOffset;
    r.height += verticalOffset;
}

int TextView::viewportToContentHorizontalOffset() {
    return getCompoundPaddingLeft() - mScrollX;
}

int TextView::viewportToContentVerticalOffset() {
    int offset = getExtendedPaddingTop() - mScrollY;
    if ((mGravity & Gravity::VERTICAL_GRAVITY_MASK) != Gravity::TOP) {
        offset += getVerticalOffset(false);
    }
    return offset;
}

void TextView::computeScroll() {
    if (mScroller != nullptr) {
        if (mScroller->computeScrollOffset()) {
            mScrollX = mScroller->getCurrX();
            mScrollY = mScroller->getCurrY();
            invalidateParentCaches();
            postInvalidate();  // So we draw again
        }
    }
}

void TextView::updateAfterEdit() {
    invalidate();
    const int curs = getSelectionStart();

    if (curs >= 0 || (mGravity & Gravity::VERTICAL_GRAVITY_MASK) == Gravity::BOTTOM) {
        registerForPreDraw();
    }

    checkForRelayout();//checkForResize();

    if (curs >= 0) {
        mHighlightPathBogus = true;
        if (mEditor != nullptr) mEditor->makeBlink();
        bringPointIntoView(curs);
    }
}

void TextView::handleTextChanged(CharSequence& buffer, int start, int before, int after) {
    // Android gates updateAfterEdit() on the Editor InputMethodState's batch-edit
    // nesting, deferring the relayout until endBatchEdit. CDROID's endBatchEdit is
    // a nesting-counter skeleton that does not flush, so gating would never fire —
    // call unconditionally (per-edit relayout is correct, just not batched). This
    // is the link that makes typing refresh: the ChangeWatcher (attached in
    // setText/setEditable) fires here on every edit, and updateAfterEdit rebuilds
    // the layout + invalidates.
    updateAfterEdit();
    resetErrorChangedFlag();   // AOSP TextView.java:12950 — before the dispatch
    sendOnTextChanged(buffer, start, before, after);
    onTextChanged(buffer, start, before, after);
    mHideHint = false;
    clearGesturePreviewHighlight();
}

void TextView::onLayout(bool changed, int left, int top, int width, int height) {
    View::onLayout(changed, left, top, width, height);
    if (mDeferScroll >= 0) {
        const int curs = mDeferScroll;
        mDeferScroll = -1;
        bringPointIntoView(std::min(curs, (int)getText().length()));
    }
    // Call auto-size after the width and height have been calculated.
    autoSizeText();
}

void TextView::onFocusChanged(bool focused, int direction, Rect* previouslyFocusedRect) {
    if (isTemporarilyDetached()) {
        // If we are temporarily in the detach state, then do nothing.
        View::onFocusChanged(focused, direction, previouslyFocusedRect);
        return;
    }
    mHideHint = false;
    if (mEditor) mEditor->onFocusChanged(focused, direction, previouslyFocusedRect);

    // Drive the in-process IME from focus — this is the trigger that actually
    // fires for editors in CDROID (setEnabled/onTouchEvent are not reliable
    // triggers here). On focus gain, show the keyboard for editable editors; on
    // loss, hide it. getInstance() ensures the IMM singleton exists.
    InputMethodManager& imm = InputMethodManager::getInstance();
    if (focused && isTextEditable() && mEditor->mShowSoftInputOnFocus) {
        imm.setInputType(getInputType());
        imm.showSoftInput(this, 0);
    } else if (!focused && imm.isActive(this)) {
        imm.hideSoftInputFromView(this, 0);
    }

    startStopMarquee(focused);
    if (mTransformation != nullptr) {
        CharSequence* sourceText = mText != nullptr ? mText : mTransformed;
        if (sourceText != nullptr) {
            mTransformation->onFocusChanged(*this, *sourceText, focused, direction,
                                            previouslyFocusedRect != nullptr ? *previouslyFocusedRect : Rect());
        }
    }
    View::onFocusChanged(focused, direction, previouslyFocusedRect);
}

void TextView::onWindowFocusChanged(bool hasWindowFocus) {
    View::onWindowFocusChanged(hasWindowFocus);
    if (mEditor) mEditor->onWindowFocusChanged(hasWindowFocus);
    startStopMarquee(hasWindowFocus);
}

void TextView::onVisibilityChanged(View& changedView, int visibility) {
    View::onVisibilityChanged(changedView, visibility);
    if (mEditor && visibility != VISIBLE) {
        mEditor->hideCursorAndSpanControllers();
        mEditor->hideCursorControllers();
    }
}

/**
 * Called by the framework in response to a text completion from
 * the current input method, provided by it calling
 * {@link InputConnection#commitCompletion
 * InputConnection.commitCompletion()}.  The default implementation does
 * nothing; text views that are supporting auto-completion should override
 * this to do their desired behavior.
 *
 * @param text The auto complete text the user has selected.
 */
void TextView::onCommitCompletion(CompletionInfo* completion) {
    // intentionally empty
}

void TextView::setSelected(bool selected) {
    const bool wasSelected = isSelected();

    View::setSelected(selected);

    if ((selected != wasSelected) && (mEllipsize == TextUtils::TruncateAt::MARQUEE)) {
        if (selected) {
            startMarquee();
        } else {
            stopMarquee();
        }
    }
}

void TextView::setGravity(int gravity) {
    if ((gravity & Gravity::RELATIVE_HORIZONTAL_GRAVITY_MASK) == 0) {
        gravity |= Gravity::START;
    }
    if ((gravity & Gravity::VERTICAL_GRAVITY_MASK) == 0) {
        gravity |= Gravity::TOP;
    }

    bool newLayout = false;

    if ((gravity & Gravity::RELATIVE_HORIZONTAL_GRAVITY_MASK)
            != (mGravity & Gravity::RELATIVE_HORIZONTAL_GRAVITY_MASK)) {
        newLayout = true;
    }

    if (gravity != mGravity)  invalidate(true);

    mGravity = gravity;
    if((mLayout!=nullptr) && newLayout) {
        // XXX this is heavy-handed because no actual content changes.
        const int want = mLayout->getWidth();
        const int hintWant = mHintLayout == nullptr ? 0 : mHintLayout->getWidth();

        makeNewLayout(want, hintWant, &UNKNOWN_BORING, &UNKNOWN_BORING,
                      mRight - mLeft - getCompoundPaddingLeft() - getCompoundPaddingRight(), true);
    }
}

int TextView::getGravity()const {
    return mGravity;
}

int TextView::getPaintFlags() const {
    return mTextPaint.getFlags();
}

/**
 * Sets flags on the Paint being used to display the text and
 * reflows the text if they are different from the old flags.
 * @see Paint#setFlags
 */
void TextView::setPaintFlags(int flags) {
    if (mTextPaint.getFlags() != flags) {
        mTextPaint.setFlags(flags);

        if (mLayout != nullptr) {
            nullLayouts();
            requestLayout();
            invalidate();
        }
    }
}

void TextView::setHorizontallyScrolling(bool whether) {
    if (mHorizontallyScrolling != whether) {
        mHorizontallyScrolling = whether;
        if (mLayout != nullptr) {
            nullLayouts();
            requestLayout();
            invalidate();
        }
    }
}

bool TextView::isHorizontallyScrollable() const {
    return mHorizontallyScrolling;
}

bool TextView::getHorizontallyScrolling() const {
    return mHorizontallyScrolling;
}

void TextView::setMinWidth(int minPixels) {
    mMinWidth = minPixels;
    mMinWidthMode = PIXELS;
    requestLayout();
    invalidate(true);
}

int TextView::getMinWidth()const {
    return mMinWidthMode == PIXELS ? mMinWidth : -1;
}

void TextView::setMaxWidth(int maxPixels) {
    mMaxWidth = maxPixels;
    mMaxWidthMode = PIXELS;
    requestLayout();
    invalidate(true);
}

int TextView::getMaxWidth()const {
    return (mMaxWidthMode == PIXELS) ? mMaxWidth : -1;
}

int TextView::getLineCount()const {
    return mLayout? mLayout->getLineCount() : 0;
}

int TextView::getLineBounds(int line, Rect&bounds) {
    if(mLayout==nullptr) {
        bounds.setEmpty();
        return 0;
    } else {
        int baseline = mLayout->getLineBounds(line, &bounds);
        int voffset = getExtendedPaddingTop();
        if ((mGravity & Gravity::VERTICAL_GRAVITY_MASK) != Gravity::TOP) {
            voffset += getVerticalOffset(true);
        }
        bounds.offset(getCompoundPaddingLeft(), voffset);
        return baseline + voffset;
    }
}

int TextView::getBaseline() {
    if(mLayout == nullptr)
        return View::getBaseline();
    return getBaselineOffset() + mLayout->getLineBaseline(0);
}

int TextView::getBaselineOffset() {
    int voffset = 0;
    if((mGravity&Gravity::VERTICAL_GRAVITY_MASK)!=Gravity::TOP)
        voffset = getVerticalOffset(true);
    if(isLayoutModeOptical((View*)mParent))
        voffset -= getOpticalInsets().top;
    return getExtendedPaddingTop()+voffset;
}

int TextView::getLineHeight()const {
    /* AOSP: Math.round(mSpacingMult * (mMetrics.descent - mMetrics.ascent)
     * + mSpacingAdd) over the INT metrics captured at setup. The old call
     * truncated the FLOAT extent difference (19.1x -> 19), one px below the
     * floored/ceiled int box the layout uses (20) - the
     * height == maxLines * lineHeight identity broke (CTS AccessMaxLines). */
    /* AOSP 36:2638 = FastMath.round(rawExtent * mSpacingMult + mSpacingAdd):
     * the RAW pointer-overload extent, and FastMath.round maps NaN and BOTH
     * infinities to 0 (the deviation from Math.round the CTS Float.MAX arm
     * hard-codes as 0). */
    const int rawExtent = mTextPaint.getFontMetricsInt(nullptr);
    const float lineHeightF = mSpacingMult * rawExtent + mSpacingAdd;
    if (std::isnan(lineHeightF) || std::isinf(lineHeightF)) return 0;
    if (lineHeightF >= 2147483647.0f) return 2147483647;
    if (lineHeightF <= -2147483648.0f) return (-2147483647 - 1);
    return (int)std::round(lineHeightF);
}

void TextView::setLineHeight(int unit, float lineHeight) {
    if (lineHeight < 0) throw std::invalid_argument("lineHeight must be >= 0");
    setLineHeight((int) std::round(applyDimension(unit, lineHeight, getDisplayMetricsOrSystem())));
}

void TextView::setLineHeight(int lineHeight) {
    /* AOSP setLineHeightPx:6553-6555. */
    if (lineHeight < 0) throw std::invalid_argument("lineHeight must be >= 0");
    /* AOSP setLineHeightPx:6553 reads getFontMetrics(null) - the RAW FT
     * extent (pointer overload, no floor/ceil box) - and so does
     * getLineHeight() (36:2638): the pair is consistent on the raw extent.
     * (The old code mixed raw setter with box getter - 1px round-trip miss.) */
    const int fontHeight = getPaint().getFontMetricsInt(nullptr);
    // Make sure we don't setLineSpacing if it's not needed to avoid unnecessary redraw.
    if(lineHeight!=fontHeight) {
        // Set lineSpacingExtra by the difference of lineSpacing with lineHeight
        setLineSpacing(lineHeight - fontHeight,1.f);
    }
}

bool TextView::isAutoSizeEnabled() const {
    return supportsAutoSizeText() && mAutoSizeTextType != AUTO_SIZE_TEXT_TYPE_NONE;
}

bool TextView::supportsAutoSizeText()const {
    return true;
}

void TextView::autoSizeText() {
    if (!isAutoSizeEnabled()) {
        return;
    }

    if (mNeedsAutoSizeText) {
        if (getMeasuredWidth() <= 0 || getMeasuredHeight() <= 0) {
            return;
        }

        const int availableWidth = mHorizontallyScrolling  ? VERY_WIDE
                                   : getMeasuredWidth() - getTotalPaddingLeft() - getTotalPaddingRight();
        const int availableHeight = getMeasuredHeight() - getExtendedPaddingBottom()
                                    - getExtendedPaddingTop();

        if (availableWidth <= 0 || availableHeight <= 0) {
            return;
        }
        RectF TEMP_RECTF;
        TEMP_RECTF.setEmpty();
        TEMP_RECTF.width = availableWidth;
        TEMP_RECTF.height = availableHeight;
        const float optimalTextSize = findLargestTextSizeWhichFits(TEMP_RECTF);
        if (optimalTextSize != getTextSize()) {
            setTextSizeInternal(TypedValue::COMPLEX_UNIT_PX, optimalTextSize,
                                false /* shouldRequestLayout */);

            makeNewLayout(availableWidth, 0 /* hintWidth */, &UNKNOWN_BORING,&UNKNOWN_BORING,
                          mRight - mLeft - getCompoundPaddingLeft() - getCompoundPaddingRight(),
                          false /* bringIntoView */);
        }
    }
    // Always try to auto-size if enabled. Functions that do not want to trigger auto-sizing
    // after the next layout pass should set this to false.
    mNeedsAutoSizeText = true;
}

int TextView::findLargestTextSizeWhichFits(const RectF& availableSpace) {
    int sizesCount = mAutoSizeTextSizesInPx.size();
    if (sizesCount == 0) {
        //throw new IllegalStateException("No available text sizes to choose from.");
    }

    int bestSizeIndex = 0;
    int lowIndex = bestSizeIndex + 1;
    int highIndex = sizesCount - 1;
    int sizeToTryIndex;
    while (lowIndex <= highIndex) {
        sizeToTryIndex = (lowIndex + highIndex) / 2;
        if (suggestedSizeFitsInSpace(mAutoSizeTextSizesInPx[sizeToTryIndex], availableSpace)) {
            bestSizeIndex = lowIndex;
            lowIndex = sizeToTryIndex + 1;
        } else {
            highIndex = sizeToTryIndex - 1;
            bestSizeIndex = highIndex;
        }
    }
    return mAutoSizeTextSizesInPx[bestSizeIndex];
}

bool TextView::suggestedSizeFitsInSpace(int suggestedSizeInPx,const RectF& availableSpace) {
    CharSequence* text = mTransformed != nullptr? mTransformed: mText;//getText();
    const int maxLines = getMaxLines();
    TextPaint mTempTextPaint;
    mTempTextPaint.set(getPaint());
    mTempTextPaint.setTextSize(suggestedSizeInPx);

    StaticLayout::Builder* layoutBuilder = StaticLayout::Builder::obtain(
            text, 0, text->length(), &mTempTextPaint, std::round(availableSpace.right()));

    layoutBuilder->setAlignment(getLayoutAlignment())
    .setLineSpacing(getLineSpacingExtra(), getLineSpacingMultiplier())
    .setIncludePad(getIncludeFontPadding())
    .setUseLineSpacingFromFallbacks(mUseFallbackLineSpacing)
    .setBreakStrategy(getBreakStrategy())
    .setHyphenationFrequency(mHyphenationFrequency)
    .setJustificationMode(mJustificationMode)
    .setMaxLines(mMaxMode == LINES ? mMaximum : INT_MAX)
    .setTextDirection(getTextDirectionHeuristic())
    .setLineBreakConfig(LineBreakConfig::getLineBreakConfig(mLineBreakStyle, mLineBreakWordStyle))
    .setUseBoundsForWidth(mUseBoundsForWidth)
    .setShiftDrawingOffsetForStartOverhang(mShiftDrawingOffsetForStartOverhang);

    // AOSP leans on GC for this probe layout; the port owns it — RAII frees it
    // on every exit (all three return paths below used to leak one per call).
    std::unique_ptr<StaticLayout> layout(layoutBuilder->build());
    // Lines overflow.
    if (maxLines != -1 && layout->getLineCount() > maxLines) {
        return false;
    }
    // Height overflow.
    if (layout->getHeight() > availableSpace.bottom()) {
        return false;
    }
    return true;
}

int TextView::getDesiredHeight() {
    return getDesiredHeight(mLayout,true);
}

int TextView::getDesiredHeight(Layout* layout, bool cap) {
    if (layout == nullptr) {
        return 0;
    }

    /*
    * Don't cap the hint to a certain number of lines.
    * (Do cap it, though, if we have a maximum pixel height.)
    */

    int desired = layout->getHeight(cap);

    Drawables* dr = mDrawables;
    if (dr != nullptr) {
        desired = std::max(desired, dr->mDrawableHeightLeft);
        desired = std::max(desired, dr->mDrawableHeightRight);
    }

    int linecount = layout->getLineCount();
    int padding = getCompoundPaddingTop() + getCompoundPaddingBottom();
    desired += padding;

    if (mMaxMode != LINES) {
        desired = std::min(desired, mMaximum);
    } else if (cap && (linecount > mMaximum) && (dynamic_cast<DynamicLayout*>(layout)
               || dynamic_cast<BoringLayout*>(layout))) {
        desired = layout->getLineTop(mMaximum);

        if (dr != nullptr) {
            desired = std::max(desired, dr->mDrawableHeightLeft);
            desired = std::max(desired, dr->mDrawableHeightRight);
        }

        desired += padding;
        linecount = mMaximum;
    }

    if (mMinMode == LINES) {
        if (linecount < mMinimum) {
            desired += getLineHeight() * (mMinimum - linecount);
        }
    } else {
        desired = std::max(desired, mMinimum);
    }

    // Check against our minimum height
    desired = std::max(desired, getSuggestedMinimumHeight());
    return desired;
}

int TextView::getMinHeight()const {
    return mMinMode == PIXELS ? mMinimum : -1;
}

void TextView::setMinHeight(int minPixels) {
    mMinimum = minPixels;
    mMinMode = PIXELS;
    requestLayout();
    invalidate(true);
}

void TextView::setMaxLines(int maxLines) {
    mMaximum = maxLines;
    mMaxMode = LINES;

    requestLayout();
    invalidate();
}

int TextView::getMaxLines()const {
    return (mMaxMode == LINES) ? mMaximum : -1;
}

int TextView::getMaxHeight()const {
    return (mMaxMode == PIXELS) ? mMaximum : -1;
}

void TextView::setMaxHeight(int maxPixels) {
    mMaximum = maxPixels;
    mMaxMode = PIXELS;

    requestLayout();
    invalidate(true);
}

void TextView::setMinLines(int minLines) {
    mMinimum = minLines;
    mMinMode = LINES;

    requestLayout();
    invalidate();
}

int TextView::getMinLines() const {
    return (mMinMode == LINES) ? mMinimum : -1;
}

void TextView::setLines(int lines) {
    mMaximum = mMinimum= lines;
    mMaxMode = mMinMode = LINES;
    requestLayout();
    invalidate();
}

void TextView::setHeight(int pixels) {
    mMaximum = mMinimum = pixels;
    mMaxMode = mMinMode = PIXELS;

    requestLayout();
    invalidate();
}

void TextView::setMinEms(int minEms) {
    mMinWidth = minEms;
    mMinWidthMode = EMS;

    requestLayout();
    invalidate();
}

int TextView::getMinEms() const {
    return mMinWidthMode == EMS ? mMinWidth : -1;
}

void TextView::setMaxEms(int maxEms) {
    mMaxWidth = maxEms;
    mMaxWidthMode = EMS;

    requestLayout();
    invalidate();
}

int TextView::getMaxEms() const {
    return mMaxWidthMode == EMS ? mMaxWidth : -1;
}

void TextView::setEms(int ems) {
    mMaxWidth = mMinWidth = ems;
    mMaxWidthMode = mMinWidthMode = EMS;

    requestLayout();
    invalidate();
}

void TextView::ownLayout(Layout* layout) {
    if (layout == nullptr) return;
    // replaceOrMake hands the SAME object back (in-place re-init), and a
    // slot move (nullLayouts adoption) re-registers an already-owned layout.
    for (const std::unique_ptr<Layout>& owned : mLayoutHeap) {
        if (owned.get() == layout) return;
    }
    mLayoutHeap.emplace_back(layout);
}

void TextView::sweepUnreferencedLayouts() {
    const Layout* const slots[] = { mLayout, mHintLayout,
            static_cast<Layout*>(mSavedLayout), static_cast<Layout*>(mSavedHintLayout),
            mSavedMarqueeModeLayout };
    mLayoutHeap.erase(std::remove_if(mLayoutHeap.begin(), mLayoutHeap.end(),
            [&slots](const std::unique_ptr<Layout>& owned) {
                for (const Layout* slot : slots) {
                    if (slot == owned.get()) return false;
                }
                return true;
            }), mLayoutHeap.end());
}

void TextView::nullLayouts() {
    if (dynamic_cast<BoringLayout*>(mLayout) && mSavedLayout == nullptr) {
        mSavedLayout = (BoringLayout*) mLayout;
        mLayout = nullptr;
    }
    if (dynamic_cast<BoringLayout*>(mHintLayout) && mSavedHintLayout == nullptr) {
        mSavedHintLayout = (BoringLayout*) mHintLayout;
        mHintLayout = nullptr;
    }
    mSavedMarqueeModeLayout = mLayout = mHintLayout = nullptr;
    // Slot ownership ended here; whatever no slot keeps dies now (upstream's
    // GC-equivalent — replaces the previously hand-rolled alias-guard deletes).
    sweepUnreferencedLayouts();
    delete mBoring;
    delete mHintBoring;
    mBoring = mHintBoring = nullptr;

    // Since it depends on the value of mLayout
    if (mEditor != nullptr) mEditor->prepareCursorControllers();
}

void TextView::assumeLayout() {
    int width = mRight - mLeft - getCompoundPaddingLeft() - getCompoundPaddingRight();
    if (width < 1) {
        width = 0;
    }
    const int physicalWidth = width;
    if (mHorizontallyScrolling) {
        width = VERY_WIDE;
    }
    makeNewLayout(width, physicalWidth, &UNKNOWN_BORING, &UNKNOWN_BORING, physicalWidth, false);
}

void TextView::makeNewLayout(int wantWidth, int hintWidth, BoringLayout::Metrics* boring,
                             BoringLayout::Metrics* hintBoring,int ellipsisWidth, bool bringIntoView) {
    stopMarquee();

    // Update "old" cached values
    mOldMaximum = mMaximum;
    mOldMaxMode = mMaxMode;

    mHighlightPathBogus = true;

    if (wantWidth < 0) {
        wantWidth = 0;
    }
    if (hintWidth < 0) {
        hintWidth = 0;
    }

    const Layout::Alignment alignment = getLayoutAlignment();
    const bool testDirChange = mSingleLine && mLayout != nullptr
                               && (alignment == Layout::Alignment::ALIGN_NORMAL
                                   || alignment == Layout::Alignment::ALIGN_OPPOSITE);
    int oldDir = 0;
    if (testDirChange) oldDir = mLayout->getParagraphDirection(0);
    bool shouldEllipsize = (mEllipsize != (TextUtils::TruncateAt)-1) && (getKeyListener() == nullptr);
    const bool switchEllipsize = (mEllipsize == TextUtils::TruncateAt::MARQUEE)
                                 && (mMarqueeFadeMode != MARQUEE_FADE_NORMAL);
    TextUtils::TruncateAt effectiveEllipsize = mEllipsize;
    if (mEllipsize == TextUtils::TruncateAt::MARQUEE
            && mMarqueeFadeMode == MARQUEE_FADE_SWITCH_SHOW_ELLIPSIS) {
        effectiveEllipsize = TextUtils::TruncateAt::END_SMALL;
    }

    if (mTextDir == nullptr) {
        mTextDir = getTextDirectionHeuristic();
    }

    /* Peak-memory parity with the old pre-delete guard (RAM-constrained
     * targets): drop the outgoing text layout BEFORE the rebuild and sweep,
     * so the old and new layouts never coexist. Nothing between here and the
     * assignment below reads mLayout (oldDir was captured above;
     * makeSingleLayout reads only mSavedLayout/mTransformed); an object
     * aliased into the mSavedLayout cache survives the sweep via its slot. */
    mLayout = nullptr;
    sweepUnreferencedLayouts();
    mLayout = makeSingleLayout(wantWidth, boring, ellipsisWidth, alignment, shouldEllipsize,
                               effectiveEllipsize, effectiveEllipsize == mEllipsize);
    if (switchEllipsize) {
        TextUtils::TruncateAt oppositeEllipsize = effectiveEllipsize == TextUtils::TruncateAt::MARQUEE
                ? TextUtils::TruncateAt::END : TextUtils::TruncateAt::MARQUEE;
        // The outgoing parked layout (if any) is dropped for the sweep below —
        // it may alias mLayout or the mSavedLayout cache (marquee swap trades
        // it with mLayout; useSaved may have parked the same object twice).
        mSavedMarqueeModeLayout = makeSingleLayout(wantWidth, boring, ellipsisWidth, alignment,
                                  shouldEllipsize, oppositeEllipsize, effectiveEllipsize != mEllipsize);
    }

    shouldEllipsize = mEllipsize != (TextUtils::TruncateAt)-1;
    // The outgoing hint layout is dropped for the sweep; an entry still
    // referenced by mSavedHintLayout survives it (the replaceOrMake path
    // below re-inits that object in place). Upstream nulls and lets GC
    // collect. Sweep here, before the rebuild, for peak parity with the old
    // free-before-nulling discipline (and with the text layout's pre-sweep
    // above): old and new hint layouts never coexist.
    mHintLayout = nullptr;
    sweepUnreferencedLayouts();

    if (mHint != nullptr) {
        if (shouldEllipsize) hintWidth = wantWidth;

        if (hintBoring == &UNKNOWN_BORING) {
            hintBoring = BoringLayout::isBoring(mHint, &mTextPaint, mTextDir, mUseFallbackLineSpacing,
                            getResolvedMinimumFontMetrics(), mHintBoring);
            if (hintBoring != nullptr) {
                mHintBoring = hintBoring;
            }
        }

        if (hintBoring != nullptr) {
            if (hintBoring->width <= hintWidth
                    && (!shouldEllipsize || hintBoring->width <= ellipsisWidth)) {
                if (mSavedHintLayout != nullptr) {
                    mHintLayout = mSavedHintLayout->replaceOrMake(mHint, &mTextPaint, hintWidth,
                                  alignment, mSpacingMult, mSpacingAdd, *hintBoring, mIncludePad);
                } else {
                    mHintLayout = BoringLayout::make(mHint, &mTextPaint, hintWidth,
                                                     alignment, mSpacingMult, mSpacingAdd, *hintBoring, mIncludePad);
                }

                mSavedHintLayout = (BoringLayout*) mHintLayout;
            } else if (shouldEllipsize && hintBoring->width <= hintWidth) {
                if (mSavedHintLayout != nullptr) {
                    mHintLayout = mSavedHintLayout->replaceOrMake(mHint, &mTextPaint, hintWidth, alignment,
                                  mSpacingMult, mSpacingAdd,*hintBoring, mIncludePad, mEllipsize, ellipsisWidth);
                } else {
                    mHintLayout = BoringLayout::make(mHint, &mTextPaint, hintWidth, alignment,
                                                     mSpacingMult, mSpacingAdd, *hintBoring, mIncludePad, mEllipsize, ellipsisWidth);
                }
            }
        }
        // TODO: code duplication with makeSingleLayout()
        if (mHintLayout == nullptr) {
            StaticLayout::Builder* builder = StaticLayout::Builder::obtain(mHint, 0,
                                             mHint->length(), &mTextPaint, hintWidth);
            builder->setAlignment(alignment)
            .setTextDirection(mTextDir)
            .setLineSpacing(mSpacingAdd, mSpacingMult)
            .setIncludePad(mIncludePad)
            .setUseLineSpacingFromFallbacks(mUseFallbackLineSpacing)
            .setBreakStrategy(mBreakStrategy)
            .setHyphenationFrequency(mHyphenationFrequency)
            .setJustificationMode(mJustificationMode)
            .setMaxLines(mMaxMode == LINES ? mMaximum : INT_MAX)
            .setLineBreakConfig(LineBreakConfig::getLineBreakConfig(mLineBreakStyle, mLineBreakWordStyle))
            .setUseBoundsForWidth(mUseBoundsForWidth)
            .setShiftDrawingOffsetForStartOverhang(mShiftDrawingOffsetForStartOverhang)
            .setMinimumFontMetrics(getResolvedMinimumFontMetrics());
            if (shouldEllipsize) {
                builder->setEllipsize(mEllipsize)
                .setEllipsizedWidth(ellipsisWidth);
            }
            mHintLayout = builder->build();
        }
        // Register the (possibly freshly built) hint layout; ownLayout's
        // dedupe makes the replaceOrMake in-place path a no-op.
        ownLayout(mHintLayout);
    }

    // Layouts replaced above that no slot keeps: freed now (GC-equivalent).
    sweepUnreferencedLayouts();

    if (bringIntoView || (testDirChange && oldDir != mLayout->getParagraphDirection(0))) {
        registerForPreDraw();
    }

    if (mEllipsize == TextUtils::TruncateAt::MARQUEE) {
        if (!compressText(ellipsisWidth)) {
            const int height = mLayoutParams->height;
            // If the size of the view does not depend on the size of the text, try to
            // start the marquee immediately
            if (height != LayoutParams::WRAP_CONTENT && height != LayoutParams::MATCH_PARENT) {
                startMarquee();
            } else {
                // Defer the start of the marquee until we know our width (see setFrame())
                mRestartMarquee = true;
            }
        }
    }

    // CursorControllers need a non-null mLayout
    if (mEditor != nullptr) mEditor->prepareCursorControllers();
}

bool TextView::useDynamicLayout() const {
    return isTextSelectable() || (mSpannable != nullptr && mPrecomputed == nullptr);
}

Layout* TextView::makeSingleLayout(int wantWidth, BoringLayout::Metrics* boring, int ellipsisWidth,
                                   Layout::Alignment alignment, bool shouldEllipsize, TextUtils::TruncateAt effectiveEllipsize, bool useSaved) {
    Layout* result = nullptr;
    if (useDynamicLayout()) {
        DynamicLayout::Builder* builder = DynamicLayout::Builder::obtain(mText, &mTextPaint,wantWidth);
        builder->setDisplayText(mTransformed)
        .setAlignment(alignment)
        .setTextDirection(mTextDir)
        .setLineSpacing(mSpacingAdd, mSpacingMult)
        .setIncludePad(mIncludePad)
        .setUseLineSpacingFromFallbacks(mUseFallbackLineSpacing)
        .setBreakStrategy(mBreakStrategy)
        .setHyphenationFrequency(mHyphenationFrequency)
        .setJustificationMode(mJustificationMode)
        .setLineBreakConfig(LineBreakConfig::getLineBreakConfig(mLineBreakStyle, mLineBreakWordStyle))
        .setUseBoundsForWidth(mUseBoundsForWidth)
        .setShiftDrawingOffsetForStartOverhang(mShiftDrawingOffsetForStartOverhang)
        .setMinimumFontMetrics(getResolvedMinimumFontMetrics())
        // android-36 :11110 passes null when a key listener is present —
        // feed the null sentinel, not NONE (review 3c A2).
        .setEllipsize((getKeyListener()==nullptr)?effectiveEllipsize:(TextUtils::TruncateAt)-1)
        .setEllipsizedWidth(ellipsisWidth);
        result = builder->build();
    } else {
        if (boring == &UNKNOWN_BORING) {
            boring = BoringLayout::isBoring(mTransformed, &mTextPaint, mTextDir, mUseFallbackLineSpacing,
                          getResolvedMinimumFontMetrics(), mBoring);
            if (boring != nullptr) {
                mBoring = boring;
            }
        }

        if (boring != nullptr) {
            if (boring->width <= wantWidth
                    // android-36 :11126 compares against null — the port's
                    // null sentinel is (TruncateAt)-1 (review 3c A1: this
                    // sixth site was missed in the sentinel batch, so every
                    // default-state TextView took the wrong branch here).
                    && (effectiveEllipsize == (TextUtils::TruncateAt)-1 || boring->width <= ellipsisWidth)) {
                if (useSaved && mSavedLayout != nullptr) {
                    result = mSavedLayout->replaceOrMake(mTransformed, &mTextPaint, wantWidth,
                                                         alignment, mSpacingMult, mSpacingAdd, *boring, mIncludePad);
                } else {
                    result = BoringLayout::make(mTransformed, &mTextPaint, wantWidth,
                                                alignment, mSpacingMult, mSpacingAdd, *boring, mIncludePad);
                }

                if (useSaved) {
                    mSavedLayout = (BoringLayout*) result;
                }
            } else if (shouldEllipsize && boring->width <= wantWidth) {
                if (useSaved && mSavedLayout != nullptr) {
                    result = mSavedLayout->replaceOrMake(mTransformed, &mTextPaint, wantWidth, alignment,
                                                         mSpacingMult, mSpacingAdd, *boring, mIncludePad, effectiveEllipsize, ellipsisWidth);
                } else {
                    result = BoringLayout::make(mTransformed, &mTextPaint, wantWidth, alignment,mSpacingMult,
                                                mSpacingAdd, *boring, mIncludePad, effectiveEllipsize, ellipsisWidth);
                }
            }
        }
    }
    if (result == nullptr) {
        StaticLayout::Builder* builder = StaticLayout::Builder::obtain(mTransformed,
                                         0, mTransformed->length(), &mTextPaint, wantWidth);
        builder->setAlignment(alignment)
        .setTextDirection(mTextDir)
        .setLineSpacing(mSpacingAdd, mSpacingMult)
        .setIncludePad(mIncludePad)
        .setUseLineSpacingFromFallbacks(mUseFallbackLineSpacing)
        .setBreakStrategy(mBreakStrategy)
        .setHyphenationFrequency(mHyphenationFrequency)
        .setJustificationMode(mJustificationMode)
        .setMaxLines(mMaxMode == LINES ? mMaximum : INT_MAX)
        .setLineBreakConfig(LineBreakConfig::getLineBreakConfig(mLineBreakStyle, mLineBreakWordStyle))
        .setUseBoundsForWidth(mUseBoundsForWidth)
        .setShiftDrawingOffsetForStartOverhang(mShiftDrawingOffsetForStartOverhang)
        .setMinimumFontMetrics(getResolvedMinimumFontMetrics());
        if (shouldEllipsize) {
            builder->setEllipsize(effectiveEllipsize)
            .setEllipsizedWidth(ellipsisWidth);
        }
        result = builder->build();
    }
    // Register the result with the owner heap (dedupe-guarded: the useSaved
    // replaceOrMake paths hand back the already-owned cache object).
    ownLayout(result);
    return result;
}

bool TextView::compressText(float width) {
    if (isHardwareAccelerated()||1) return false;/*return true will crashed onMeasure */

    // Only compress the text if it hasn't been compressed by the previous pass
    if ((width > 0.0f) && mLayout && (getLineCount() == 1) && !mUserSetTextScaleX
            && (mTextPaint.getTextScaleX() == 1.0f)) {
        const float textWidth = mLayout->getLineWidth(0);
        const float overflow = (textWidth + 1.0f - width) / width;
        if (overflow > 0.0f && overflow <= Marquee::MARQUEE_DELTA_MAX) {
            LOGD("%p:%d TextView::compressText textscaledX=%.3f",this,mID,getTextScaleX());
            setTextScaleX(1.0f - overflow - 0.005f);
            post([this]() {
                requestLayout();
            });
            return true;
        }
    }
    return false;
}

int TextView::desired(Layout*layout,bool useBoundsForWidth) {
    const int N = layout->getLineCount();
    CharSequence* text = layout->getText();
    /* AOSP TextView.desired (TextView.java:11158): float max over
     * getLineMax(i) (visible-end extent — trailing whitespace/newline
     * excluded), ONE ceil at the end. The old body cast each line width to
     * int inside the loop (truncating 114.4 -> 114) so the second measure
     * shrank by a pixel against the first (getDesiredWidthWithLimit path)
     * — CTS measureConsistency's non-idempotency. */
    float max = 0;
    // if any line was wrapped, we can't use it.
    // but it's ok for the last line not to have a newline
    for (int i = 0; i < N - 1; i++) {
        if (text->charAt(layout->getLineEnd(i) - 1)!= '\n') {
            return -1;
        }
    }
    for (int i = 0; i < N; i++) {
        max = std::max(max, layout->getLineMax(i));
    }
    if (useBoundsForWidth) {
        max = std::max(max, (float)layout->computeDrawingBoundingBox().width);
    }
    return (int) std::ceil(max);
}

void TextView::onMeasure(int widthMeasureSpec, int heightMeasureSpec) {
    const int widthMode  = MeasureSpec::getMode(widthMeasureSpec);
    const int heightMode = MeasureSpec::getMode(heightMeasureSpec);
    const int widthSize  = MeasureSpec::getSize(widthMeasureSpec);
    const int heightSize = MeasureSpec::getSize(heightMeasureSpec);

    int width;
    int height;

    BoringLayout::Metrics* boring = &UNKNOWN_BORING;
    BoringLayout::Metrics* hintBoring = &UNKNOWN_BORING;
    if (mTextDir == nullptr) {
        mTextDir = getTextDirectionHeuristic();
    }
    int des = -1;
    bool fromexisting = false;
    const float widthLimit = (widthMode == MeasureSpec::AT_MOST) ?  (float) widthSize : FLT_MAX;
    if (widthMode == MeasureSpec::EXACTLY) {
        // Parent has told us how big to be. So be it.
        width = widthSize;
    } else {
        if (mLayout != nullptr && mEllipsize == (TextUtils::TruncateAt)-1) {
            des = desired(mLayout,mUseBoundsForWidth);
        }
        if (des < 0) {
            boring = BoringLayout::isBoring(mTransformed, &mTextPaint, mTextDir, mUseFallbackLineSpacing,
                          getResolvedMinimumFontMetrics(), mBoring);
            if (boring != nullptr) {
                mBoring = boring;
            }
        } else {
            fromexisting = true;
        }

        if (boring == nullptr || boring == &UNKNOWN_BORING) {
            if (des < 0) {
                des = (int) std::ceil(Layout::getDesiredWidthWithLimit(mTransformed, 0,
                                      mTransformed->length(), mTextPaint, mTextDir, widthLimit,
                                      mUseBoundsForWidth));
            }
            width = des;
        } else {
            width = boring->width;
        }

        Drawables* dr = mDrawables;
        if (dr != nullptr) {
            width = std::max(width, dr->mDrawableWidthTop);
            width = std::max(width, dr->mDrawableWidthBottom);
        }

        if (mHint != nullptr) {
            int hintDes = -1;
            int hintWidth;

            if (mHintLayout != nullptr && mEllipsize == (TextUtils::TruncateAt)-1) {
                hintDes = desired(mHintLayout,mUseBoundsForWidth);
            }

            if (hintDes < 0) {
                hintBoring = BoringLayout::isBoring(mHint, &mTextPaint, mTextDir, mUseFallbackLineSpacing,
                            getResolvedMinimumFontMetrics(), mHintBoring);
                if (hintBoring != nullptr) {
                    mHintBoring = hintBoring;
                }
            }

            if (hintBoring == nullptr || hintBoring == &UNKNOWN_BORING) {
                if (hintDes < 0) {
                    hintDes = (int) std::ceil(Layout::getDesiredWidthWithLimit(mHint, 0,
                                              mHint->length(), mTextPaint, mTextDir, widthLimit,
                                              mUseBoundsForWidth));
                }
                hintWidth = hintDes;
            } else {
                hintWidth = hintBoring->width;
            }

            if (hintWidth > width) {
                width = hintWidth;
            }
        }

        width += getCompoundPaddingLeft() + getCompoundPaddingRight();

        if (mMaxWidthMode == EMS) {
            width = std::min(width, mMaxWidth * getLineHeight());
        } else {
            width = std::min(width, mMaxWidth);
        }

        if (mMinWidthMode == EMS) {
            width = std::max(width, mMinWidth * getLineHeight());
        } else {
            width = std::max(width, mMinWidth);
        }

        // Check against our minimum width
        width = std::max(width, getSuggestedMinimumWidth());

        if (widthMode == MeasureSpec::AT_MOST) {
            width = std::min(widthSize, width);
        }
    }

    int want = width - getCompoundPaddingLeft() - getCompoundPaddingRight();
    int unpaddedWidth = want;

    if (mHorizontallyScrolling) want = VERY_WIDE;

    int hintWant = want;
    int hintWidth = (mHintLayout == nullptr) ? hintWant : mHintLayout->getWidth();

    if (mLayout == nullptr) {
        makeNewLayout(want, hintWant, boring, hintBoring,
                      width - getCompoundPaddingLeft() - getCompoundPaddingRight(), false);
    } else {
        const bool layoutChanged = (mLayout->getWidth() != want) || (hintWidth != hintWant)
                                   || (mLayout->getEllipsizedWidth()
                                       != width - getCompoundPaddingLeft() - getCompoundPaddingRight());

        const bool widthChanged = (mHint == nullptr) && (mEllipsize == (TextUtils::TruncateAt)-1)
                                  && (want > mLayout->getWidth())
                                  && (dynamic_cast<BoringLayout*>(mLayout)
                                      || (fromexisting && des >= 0 && des <= want));

        const bool maximumChanged = (mMaxMode != mOldMaxMode) || (mMaximum != mOldMaximum);

        if (layoutChanged || maximumChanged) {
            if (!maximumChanged && widthChanged) {
                mLayout->increaseWidthTo(want);
            } else {
                makeNewLayout(want, hintWant, boring, hintBoring,
                              width - getCompoundPaddingLeft() - getCompoundPaddingRight(), false);
            }
        } else {
            // Nothing has changed
        }
    }
    if (heightMode == MeasureSpec::EXACTLY) {
        // Parent has told us how big to be. So be it.
        height = heightSize;
        mDesiredHeightAtMeasure = -1;
    } else {
        int desired = getDesiredHeight();

        height = desired;
        mDesiredHeightAtMeasure = desired;

        if (heightMode == MeasureSpec::AT_MOST) {
            height = std::min(desired, heightSize);
        }
    }
    int unpaddedHeight = height - getCompoundPaddingTop() - getCompoundPaddingBottom();
    if (mMaxMode == LINES && mLayout->getLineCount() > mMaximum) {
        unpaddedHeight = std::min(unpaddedHeight, mLayout->getLineTop(mMaximum));
    }

    /*
     * We didn't let makeNewLayout() register to bring the cursor into view,
     * so do it here if there is any possibility that it is needed.
     */
    if ((mMovement != nullptr) || mLayout->getWidth() > unpaddedWidth
            || mLayout->getHeight() > unpaddedHeight) {
        registerForPreDraw();
    } else {
        scrollTo(0, 0);
    }

    setMeasuredDimension(width, height);
}

std::vector<Drawable*>TextView::getCompoundDrawables()const {
    if(mDrawables) {
        Drawable**ds = mDrawables->mShowing;
        return std::vector<Drawable*>({ds[Drawables::LEFT],ds[Drawables::TOP],ds[Drawables::RIGHT],ds[Drawables::BOTTOM]});
    }
    return std::vector<Drawable*> {nullptr,nullptr,nullptr,nullptr};
}

void TextView::setCompoundDrawablesRelative(Drawable* start, Drawable* top, Drawable* end, Drawable* bottom) {
    /* android-36 TextView.java:3357-3432 — the relative mirror of
     * setCompoundDrawables. Switching to relative discards the ABSOLUTE
     * left/right slots; mShowing[LEFT/RIGHT] may hold the ALIASED start/end
     * resolve() installed — those instances stay owned by
     * mDrawableStart/mDrawableEnd (the alias guard the absolute head applies,
     * roles inverted). */
    Drawables* dr = mDrawables;
    if (dr != nullptr) {
        /* mShowing[LEFT/RIGHT] under a RELATIVE setup holds the resolve()
         * alias of start OR end — WHICH one depends on the layout
         * direction (RTL flips them). Guard against BOTH owners before
         * freeing; only a true absolute leftover dies here. */
        if (dr->mShowing[Drawables::LEFT] != nullptr
                && dr->mShowing[Drawables::LEFT] != dr->mDrawableStart
                && dr->mShowing[Drawables::LEFT] != dr->mDrawableEnd) {
            dr->mShowing[Drawables::LEFT]->setCallback(nullptr);
            delete dr->mShowing[Drawables::LEFT];
        }
        dr->mShowing[Drawables::LEFT] = nullptr;
        dr->mDrawableLeftInitial = nullptr;
        if (dr->mShowing[Drawables::RIGHT] != nullptr
                && dr->mShowing[Drawables::RIGHT] != dr->mDrawableStart
                && dr->mShowing[Drawables::RIGHT] != dr->mDrawableEnd) {
            dr->mShowing[Drawables::RIGHT]->setCallback(nullptr);
            delete dr->mShowing[Drawables::RIGHT];
        }
        dr->mShowing[Drawables::RIGHT] = nullptr;
        dr->mDrawableRightInitial = nullptr;
        dr->mDrawableSizeLeft = dr->mDrawableHeightLeft = 0;
        dr->mDrawableSizeRight = dr->mDrawableHeightRight = 0;
    }
    const bool drawables = (start != nullptr) || (top != nullptr)
            || (end != nullptr) || (bottom != nullptr);
    if (!drawables) {
        // Clearing drawables: the absolute clear arm's shape, over the
        // RELATIVE slots. Dedup on identity first (the CTS may install one
        // drawable into several slots), tint preserved across the free (the
        // AccessCompoundDrawableTint contract), aliases nulled before the
        // structure dies.
        if (dr != nullptr) {
            std::set<Drawable*> ownedSlots = { dr->mDrawableStart, dr->mDrawableEnd,
                dr->mShowing[Drawables::TOP], dr->mShowing[Drawables::BOTTOM] };
            for (Drawable* d : ownedSlots) {
                if (d != nullptr) d->setCallback(nullptr);
                delete d;
            }
            dr->mDrawableStart = dr->mDrawableEnd = nullptr;
            dr->mShowing[Drawables::TOP] = dr->mShowing[Drawables::BOTTOM] = nullptr;
            dr->mDrawableSizeStart = dr->mDrawableHeightStart = 0;
            dr->mDrawableSizeEnd = dr->mDrawableHeightEnd = 0;
            dr->mDrawableSizeTop = dr->mDrawableWidthTop = 0;
            dr->mDrawableSizeBottom = dr->mDrawableWidthBottom = 0;
            dr->mDrawableError = dr->mDrawableTemp = nullptr;
            const auto savedTintList = dr->mTintList;
            const auto savedTintMode = dr->mTintMode;
            const bool hadTintState = (savedTintList != nullptr)
                    || (savedTintMode != PorterDuff::Mode::NOOP);
            delete mDrawables;
            mDrawables = nullptr;
            if (hadTintState) {
                mDrawables = dr = new Drawables(getContext());
                dr->mTintList = savedTintList;
                dr->mTintMode = savedTintMode;
            }
            dr = nullptr;
        }
    } else {
        // start/end ride the attr-path helper (bounds/state/callback/
        // ownership/resolve); top/bottom mirror the absolute arms.
        setRelativeDrawablesIfNeeded(start, end);
        dr = mDrawables;
        std::vector<int> state = getDrawableState();
        Rect compoundRect;
        if ((dr->mShowing[Drawables::TOP] != top) && (dr->mShowing[Drawables::TOP] != nullptr)) {
            dr->mShowing[Drawables::TOP]->setCallback(nullptr);
            delete dr->mShowing[Drawables::TOP];
        }
        dr->mShowing[Drawables::TOP] = top;
        if ((dr->mShowing[Drawables::BOTTOM] != bottom) && (dr->mShowing[Drawables::BOTTOM] != nullptr)) {
            dr->mShowing[Drawables::BOTTOM]->setCallback(nullptr);
            delete dr->mShowing[Drawables::BOTTOM];
        }
        dr->mShowing[Drawables::BOTTOM] = bottom;
        if (top != nullptr) {
            top->setState(state);
            compoundRect = top->getBounds();
            top->setCallback(this);
            dr->mDrawableSizeTop = compoundRect.height;
            dr->mDrawableWidthTop = compoundRect.width;
        } else {
            dr->mDrawableSizeTop = dr->mDrawableWidthTop = 0;
        }
        if (bottom != nullptr) {
            bottom->setState(state);
            compoundRect = bottom->getBounds();
            bottom->setCallback(this);
            dr->mDrawableSizeBottom = compoundRect.height;
            dr->mDrawableWidthBottom = compoundRect.width;
        } else {
            dr->mDrawableSizeBottom = dr->mDrawableWidthBottom = 0;
        }
    }
    resetResolvedDrawables();
    resolveDrawables();
    applyCompoundDrawableTint();
    invalidate(true);
    requestLayout();
}

void TextView::setCompoundDrawablesRelativeWithIntrinsicBounds(Drawable* start, Drawable* top, Drawable* end, Drawable* bottom) {
    // android-36 TextView.java:3480-3500: size each drawable to its
    // intrinsic bounds, then the plain relative set.
    if (start)  start->setBounds(0, 0, start->getIntrinsicWidth(), start->getIntrinsicHeight());
    if (top)    top->setBounds(0, 0, top->getIntrinsicWidth(), top->getIntrinsicHeight());
    if (end)    end->setBounds(0, 0, end->getIntrinsicWidth(), end->getIntrinsicHeight());
    if (bottom) bottom->setBounds(0, 0, bottom->getIntrinsicWidth(), bottom->getIntrinsicHeight());
    setCompoundDrawablesRelative(start, top, end, bottom);
}

void TextView::setCompoundDrawablesRelativeWithIntrinsicBounds(int start, int top, int end, int bottom) {
    // android-36 TextView.java:3504-3512: 0 means "no drawable" for that
    // edge; resolve the rest by resource id.
    setCompoundDrawablesRelativeWithIntrinsicBounds(
            start  ? mContext->getDrawable(start)  : nullptr,
            top    ? mContext->getDrawable(top)    : nullptr,
            end    ? mContext->getDrawable(end)    : nullptr,
            bottom ? mContext->getDrawable(bottom) : nullptr);
}

void TextView::setCompoundDrawables(Drawable* left,Drawable* top,Drawable* right,Drawable*bottom) {
    // We're switching to absolute, discard relative.
    Drawables*dr = mDrawables;
    if (dr != nullptr) {
        // Discarding the relative drawables. AOSP drops the references (GC
        // reclaims them); delete ours unless the showing slot still owns the
        // same instance (resolve may have aliased start/end into mShowing).
        if (dr->mDrawableStart != nullptr) {
            dr->mDrawableStart->setCallback(nullptr);
            if (dr->mDrawableStart != dr->mShowing[Drawables::LEFT]) delete dr->mDrawableStart;
        }
        dr->mDrawableStart = nullptr;
        if (dr->mDrawableEnd != nullptr) {
            dr->mDrawableEnd->setCallback(nullptr);
            if (dr->mDrawableEnd != dr->mShowing[Drawables::RIGHT]) delete dr->mDrawableEnd;
        }
        dr->mDrawableEnd = nullptr;
        dr->mDrawableSizeStart= dr->mDrawableHeightStart = 0;
        dr->mDrawableSizeEnd  = dr->mDrawableHeightEnd = 0;
    }
    const bool drawables = (left != nullptr) || (top != nullptr) || (right != nullptr) || (bottom != nullptr);
    if (!drawables) {
        // Clearing drawables...  can we free the data structure?
        if (dr != nullptr) {
            // We need to retain the last set padding, so just clear
            // out all of the fields in the existing structure. Dedup on
            // pointer identity first: the CTS legally installs ONE drawable
            // into several slots (Java GC handles it) - a per-slot delete
            // would multiply-free (reviewer 56, TextView first-review).
            std::set<Drawable*> ownedSlots = { dr->mShowing[0], dr->mShowing[1],
                dr->mShowing[2], dr->mShowing[3] };
            for (Drawable* d : ownedSlots) {
                if (d != nullptr) d->setCallback(nullptr);
                delete d;
            }
            for (int i = 3/*dr->mShowing.length - 1*/; i >= 0; i--) {
                dr->mShowing[i] = nullptr;
            }
            dr->mDrawableSizeLeft  = dr->mDrawableHeightLeft  = 0;
            dr->mDrawableSizeRight = dr->mDrawableHeightRight = 0;
            dr->mDrawableSizeTop   = dr->mDrawableWidthTop    = 0;
            dr->mDrawableSizeBottom= dr->mDrawableWidthBottom = 0;
            // resolveWithLayoutDirection/applyErrorDrawableIfNeeded alias the
            // start/end/error/temp/initial slots onto the SAME instances the
            // loop above just deleted - null them all or ~Drawables' dedup
            // set re-deletes the dangling pointers (double free).
            dr->mDrawableError = dr->mDrawableTemp = nullptr;
            dr->mDrawableLeftInitial = dr->mDrawableRightInitial = nullptr;
            /* AOSP keeps the compound-drawable TINT across a full clear (the
             * tint state outlives the drawable slots; the CTS
             * AccessCompoundDrawableTint asserts exactly that). The port
             * stores tint inside Drawables, so carry it over the delete. */
            const auto savedTintList = dr->mTintList;
            const auto savedTintMode = dr->mTintMode;
            const bool hadTintState = (savedTintList != nullptr)
                    || (savedTintMode != PorterDuff::Mode::NOOP);
            delete mDrawables;
            mDrawables = nullptr;
            if (hadTintState) {
                mDrawables = dr = new Drawables(getContext());
                dr->mTintList = savedTintList;
                dr->mTintMode = savedTintMode;
            }
            // The tail below ("save initial left/right") still writes through
            // dr — null it or those two assignments land on the freed block
            // (valgrind: two Invalid writes, offsets 64/72; reviewer 56 Fix1).
            dr = nullptr;
        }
    } else {
        if (dr == nullptr)  mDrawables = dr = new Drawables(getContext());

        mDrawables->mOverride = false;

        if ((dr->mShowing[Drawables::LEFT] != left) && (dr->mShowing[Drawables::LEFT] != nullptr)) {
            dr->mShowing[Drawables::LEFT]->setCallback(nullptr);
            delete dr->mShowing[Drawables::LEFT];
        }
        dr->mShowing[Drawables::LEFT] = left;

        if ((dr->mShowing[Drawables::TOP] != top) && (dr->mShowing[Drawables::TOP] != nullptr)) {
            dr->mShowing[Drawables::TOP]->setCallback(nullptr);
            delete dr->mShowing[Drawables::TOP];
        }
        dr->mShowing[Drawables::TOP] = top;

        if ((dr->mShowing[Drawables::RIGHT] != right) && (dr->mShowing[Drawables::RIGHT] != nullptr)) {
            dr->mShowing[Drawables::RIGHT]->setCallback(nullptr);
            delete dr->mShowing[Drawables::RIGHT];
        }
        dr->mShowing[Drawables::RIGHT] = right;

        if ((dr->mShowing[Drawables::BOTTOM] != bottom) && (dr->mShowing[Drawables::BOTTOM] != nullptr)) {
            dr->mShowing[Drawables::BOTTOM]->setCallback(nullptr);
            delete dr->mShowing[Drawables::BOTTOM];
        }
        dr->mShowing[Drawables::BOTTOM] = bottom;

        Rect compoundRect = dr->mCompoundRect;
        std::vector<int>state = getDrawableState();
        if (left != nullptr) {
            left->setState(state);
            compoundRect = left->getBounds();
            left->setCallback(this);
            dr->mDrawableSizeLeft  = compoundRect.width;
            dr->mDrawableHeightLeft= compoundRect.height;
        } else {
            dr->mDrawableSizeLeft = dr->mDrawableHeightLeft = 0;
        }
        if (right != nullptr) {
            right->setState(state);
            compoundRect = right->getBounds();
            right->setCallback(this);
            dr->mDrawableSizeRight  = compoundRect.width;
            dr->mDrawableHeightRight= compoundRect.height;
        } else {
            dr->mDrawableSizeRight = dr->mDrawableHeightRight = 0;
        }

        if (top != nullptr) {
            top->setState(state);
            compoundRect = top->getBounds();
            top->setCallback(this);
            dr->mDrawableSizeTop = compoundRect.height;
            dr->mDrawableWidthTop= compoundRect.width;
        } else {
            dr->mDrawableSizeTop = dr->mDrawableWidthTop = 0;
        }

        if (bottom != nullptr) {
            bottom->setState(state);
            compoundRect = bottom->getBounds();
            bottom->setCallback(this);
            dr->mDrawableSizeBottom = compoundRect.height;
            dr->mDrawableWidthBottom= compoundRect.width;
        } else {
            dr->mDrawableSizeBottom = dr->mDrawableWidthBottom = 0;
        }
    }

    // Save initial left/right drawables
    if (dr != nullptr) {
        dr->mDrawableLeftInitial = left;
        dr->mDrawableRightInitial= right;
    }

    resetResolvedDrawables();
    resolveDrawables();
    applyCompoundDrawableTint();
    invalidate(true);
    requestLayout();
}

void TextView::setCompoundDrawablesWithIntrinsicBounds(int left,int top,int right,int bottom) {
    // AOSP: 0 means "no drawable" for that edge; resolve the rest by resource id.
    setCompoundDrawablesWithIntrinsicBounds(
            left   ? mContext->getDrawable(left)   : nullptr,
            top    ? mContext->getDrawable(top)    : nullptr,
            right  ? mContext->getDrawable(right)  : nullptr,
            bottom ? mContext->getDrawable(bottom) : nullptr);
}

void TextView::setCompoundDrawablesWithIntrinsicBounds(Drawable* left,Drawable* top,Drawable* right,Drawable*bottom) {
    if (left) left->setBounds(0, 0, left->getIntrinsicWidth(), left->getIntrinsicHeight());
    if (right)right->setBounds(0, 0, right->getIntrinsicWidth(), right->getIntrinsicHeight());
    if (top)  top->setBounds(0, 0, top->getIntrinsicWidth(), top->getIntrinsicHeight());
    if (bottom)bottom->setBounds(0, 0, bottom->getIntrinsicWidth(), bottom->getIntrinsicHeight());
    setCompoundDrawables(left, top, right, bottom);
}

std::vector<Drawable*> TextView::getCompoundDrawablesRelative() const {
    if (mDrawables != nullptr) {
        Drawables* dr = mDrawables;
        return std::vector<Drawable*> {
            dr->mDrawableStart, dr->mShowing[Drawables::TOP],
            dr->mDrawableEnd, dr->mShowing[Drawables::BOTTOM]
        };
    } else {
        return std::vector<Drawable*> { nullptr, nullptr, nullptr, nullptr };
    }
}

const TextDirectionHeuristic*TextView::getTextDirectionHeuristic()const {
    if (hasPasswordTransformationMethod()) {
        // passwords fields should be LTR
        return TextDirectionHeuristics::LTR;
    }

    if (mEditor != nullptr && (mEditor->mInputType & InputType::TYPE_MASK_CLASS) == InputType::TYPE_CLASS_PHONE) {
        // Phone numbers must be in the direction of the locale's digits. Most locales have LTR
        // digits, but some locales, such as those written in the Adlam or N'Ko scripts, have
        // RTL digits.
        const DecimalFormatSymbols symbols = DecimalFormatSymbols::getInstance(getTextLocale());
        const std::u16string zero = TextUtils::utf8_utf16(symbols.getZeroDigitString());
        // In case the zero digit is multi-codepoint, just use the first codepoint to determine
        // direction.
        const int firstCodepoint = zero.empty() ? 0 : Character::codePointAt(zero.c_str(), 0);
        const uint8_t digitDirection = Character::getDirectionality(firstCodepoint);
        if (digitDirection == Character::DIRECTIONALITY_RIGHT_TO_LEFT
                || digitDirection == Character::DIRECTIONALITY_RIGHT_TO_LEFT_ARABIC) {
            return TextDirectionHeuristics::RTL;
        } else {
            return TextDirectionHeuristics::LTR;
        }
    }

    // Always need to resolve layout direction first
    const bool defaultIsRtl = (getLayoutDirection() == View::LAYOUT_DIRECTION_RTL);

    // Now, we can select the heuristic
    switch (getTextDirection()) {
    default:
    case View::TEXT_DIRECTION_FIRST_STRONG:
        return (defaultIsRtl ? TextDirectionHeuristics::FIRSTSTRONG_RTL :
                TextDirectionHeuristics::FIRSTSTRONG_LTR);
    case View::TEXT_DIRECTION_ANY_RTL:
        return TextDirectionHeuristics::ANYRTL_LTR;
    case View::TEXT_DIRECTION_LTR:
        return TextDirectionHeuristics::LTR;
    case View::TEXT_DIRECTION_RTL:
        return TextDirectionHeuristics::RTL;
    case View::TEXT_DIRECTION_LOCALE:
        return TextDirectionHeuristics::LOCALE;
    case View::TEXT_DIRECTION_FIRST_STRONG_LTR:
        return TextDirectionHeuristics::FIRSTSTRONG_LTR;
    case View::TEXT_DIRECTION_FIRST_STRONG_RTL:
        return TextDirectionHeuristics::FIRSTSTRONG_RTL;
    }
    return TextDirectionHeuristics::FIRSTSTRONG_LTR;
}

void TextView::onResolveDrawables(int layoutDirection) {
    if (mLastLayoutDirection == layoutDirection) {
        return;
    }
    mLastLayoutDirection = layoutDirection;

    // Resolve drawables
    if (mDrawables != nullptr) {
        if (mDrawables->resolveWithLayoutDirection(layoutDirection)) {
            prepareDrawableForDisplay(mDrawables->mShowing[Drawables::LEFT]);
            prepareDrawableForDisplay(mDrawables->mShowing[Drawables::RIGHT]);
            applyCompoundDrawableTint();
        }
    }
}

void TextView::viewClicked(InputMethodManager*imm) {
    if(imm)imm->viewClicked(this);
    LOGV("%p:%d",this,mID);
}

// Ported from Android TextView.onKeyUp (TextView.java:9952). Cursor-movement-
// relevant parts: reset mPreventDefaultMovement, and delegate to the movement
// method's onKeyUp. The DPAD_CENTER (show IME) and ENTER (onEditorActionListener
// / advance-focus) branches depend on mInputContentType / shouldAdvanceFocusOnEnter
// / IME show-path, none of which are ported yet — they are guarded out like in
// doKeyDown and fall through to super.
bool TextView::onKeyUp(int keyCode, KeyEvent& event) {
    if (!isEnabled()) {
        return View::onKeyUp(keyCode, event);
    }

    if (!KeyEvent::isModifierKey(keyCode)) {
        mPreventDefaultMovement = false;
    }

    switch (keyCode) {
    case KeyEvent::KEYCODE_DPAD_CENTER:
        if (event.hasNoModifiers()) {
            // Android: when there is no click listener and this is an editable
            // text editor, treat DPAD-center as "show the IME". CDROID does not
            // port hasOnClickListeners(), so gate on the editable-editor case
            // (the meaningful condition) and push the editor's input type so the
            // correct keyboard layout is shown.
            if (mMovement != nullptr && isTextEditable() && mLayout != nullptr
                    && onCheckIsTextEditor()) {
                InputMethodManager* imm = getInputMethodManager();
                viewClicked(imm);
                if (imm != nullptr) {
                    imm->setInputType(getInputType());
                    imm->showSoftInput(this, 0);
                }
            }
        }
        return View::onKeyUp(keyCode, event);

    case KeyEvent::KEYCODE_ENTER:
    case KeyEvent::KEYCODE_NUMPAD_ENTER:
        if (event.hasNoModifiers()) {
            if((mEditor!=nullptr) && (mEditor->mInputContentType != nullptr)
                    &&(mEditor->mInputContentType->onEditorActionListener != nullptr)
                    &&mEditor->mInputContentType->enterDown) {
                mEditor->mInputContentType->enterDown = false;
                if (mEditor->mInputContentType->onEditorActionListener(
                            *this, getActionIdForEnterEvent(), event)) {
                    return true;
                }

            }
            if((event.getFlags()&KeyEvent::FLAG_EDITOR_ACTION) != 0||shouldAdvanceFocusOnEnter()) {
                if(!hasOnClickListeners()) {
                    View*v = focusSearch(View::FOCUS_DOWN);
                    if(v!=nullptr) {
                        if(!v->requestFocus(FOCUS_DOWN)) {
                            LOGE("focus search returned a view that wasn't able to take focus!");
                        }
                        View::onKeyUp(keyCode,event);
                        return true;
                    } else if(event.getFlags()&KeyEvent::FLAG_EDITOR_ACTION) {
                        InputMethodManager* imm = getInputMethodManager();
                        if(imm != nullptr) {
                            imm->hideSoftInputFromWindow(this, 0);
                        }
                    }
                }
            }
        }
        return View::onKeyUp(keyCode, event);
    }

    // CDROID has no separate KeyListener; ArrowKeyMovementMethod handles nav keys.
    if (mMovement != nullptr && mLayout != nullptr && mSpannable != nullptr) {
        if (mMovement->onKeyUp(*this, *mSpannable, keyCode, event)) {
            return true;
        }
    }

    return View::onKeyUp(keyCode, event);
}

int TextView::getActionIdForEnterEvent() const {
    // If it's not single line, no action
    if (!isSingleLine()) {
        return EditorInfo::IME_NULL;
    }
    // Return the action that was specified for Enter
    return getImeOptions() & EditorInfo::IME_MASK_ACTION;
}

bool TextView::onCheckIsTextEditor() const {
    return mEditor != nullptr && mEditor->mInputType != EditorInfo::TYPE_NULL;
}

// Ported from Android TextView.onKeyDown (TextView.java:9635).
bool TextView::onKeyDown(int keyCode, KeyEvent& event) {
    const int which = doKeyDown(keyCode, event, nullptr);
    if (which == KEY_EVENT_NOT_HANDLED) {
        return View::onKeyDown(keyCode, event);   // super
    }
    return true;
}

bool TextView::shouldAdvanceFocusOnEnter() const {
    if (getKeyListener() == nullptr) {
        return false;
    }

    if (mSingleLine) {
        return true;
    }

    if (mEditor != nullptr
            && (mEditor->mInputType & EditorInfo::TYPE_MASK_CLASS)
            == EditorInfo::TYPE_CLASS_TEXT) {
        const int variation = mEditor->mInputType & EditorInfo::TYPE_MASK_VARIATION;
        if (variation == EditorInfo::TYPE_TEXT_VARIATION_EMAIL_ADDRESS
                || variation == EditorInfo::TYPE_TEXT_VARIATION_EMAIL_SUBJECT) {
            return true;
        }
    }

    return false;
}

bool TextView::isDirectionalNavigationKey(int keyCode) const {
    switch(keyCode) {
    case KeyEvent::KEYCODE_DPAD_UP:
    case KeyEvent::KEYCODE_DPAD_DOWN:
    case KeyEvent::KEYCODE_DPAD_LEFT:
    case KeyEvent::KEYCODE_DPAD_RIGHT:
        return true;
    }
    return false;
}

// Ported from Android TextView.doKeyDown (TextView.java:9725).
// The two delegation targets are adapted to CDROID's existing primitives:
//  - the KeyListener path routes to Editor::onKeyDown, which in CDROID already
//    subsumes the movement-method call for navigation keys (so a nav key handled
//    there returns true and never reaches the movement block below — no double
//    dispatch). It returns bool, matching Android's KeyListener.onKeyDown.
//  - the movement path calls MovementMethod::onKeyDown directly.
// Branches whose Android deps are not yet ported to CDROID (mInputContentType /
// onEditorActionListener, getTextActionMode()/stopTextActionMode(),
// onTextContextMenuItem(ID_*), shouldAdvanceFocusOnEnter(), canCut/Copy/Paste())
// are intentionally omitted, mirroring the gaps already marked elsewhere in
// this file.
int TextView::doKeyDown(int keyCode, KeyEvent& event, KeyEvent* otherEvent) {
    if (!isEnabled()) {
        return KEY_EVENT_NOT_HANDLED;
    }

    // If this is the initial keydown, we don't want to prevent a movement away
    // from this view.  While this shouldn't be necessary because any time we're
    // preventing default movement we should be restricting the focus to remain
    // within this view, thus we'll also receive the key up event, occasionally
    // key up events will get dropped and we don't want to prevent the user from
    // traversing out of this on the next key down.
    if (event.getRepeatCount() == 0 && !KeyEvent::isModifierKey(keyCode)) {
        mPreventDefaultMovement = false;
    }

    switch (keyCode) {
    case KeyEvent::KEYCODE_ENTER:
    case KeyEvent::KEYCODE_NUMPAD_ENTER:
        if (event.hasNoModifiers()) {
            // When mInputContentType is set, we know that we are
            // running in a "modern" cupcake environment, so don't need
            // to worry about the application trying to capture
            // enter key events.
            if (mEditor != nullptr && mEditor->mInputContentType != nullptr) {
                // If there is an action listener, given them a
                // chance to consume the event.
                if (mEditor->mInputContentType->onEditorActionListener != nullptr
                        && mEditor->mInputContentType->onEditorActionListener(
                            *this, getActionIdForEnterEvent(), event)) {
                    mEditor->mInputContentType->enterDown = true;
                    // We are consuming the enter key for them.
                    return KEY_EVENT_HANDLED;
                }
            }

            // If our editor should move focus when enter is pressed, or
            // this is a generated event from an IME action button, then
            // don't let it be inserted into the text.
            if ((event.getFlags() & KeyEvent::FLAG_EDITOR_ACTION) != 0
                    || shouldAdvanceFocusOnEnter()) {
                if (hasOnClickListeners()) {
                    return KEY_EVENT_NOT_HANDLED;
                }
                return KEY_EVENT_HANDLED;
            }
        }
        break;
    case KeyEvent::KEYCODE_DPAD_CENTER:
        if (event.hasNoModifiers()) {
            if (shouldAdvanceFocusOnEnter()) {
                return KEY_EVENT_NOT_HANDLED;
            }
        }
        break;
    case KeyEvent::KEYCODE_TAB:
        if (event.hasNoModifiers() || event.hasModifiers(KeyEvent::META_SHIFT_ON)) {
            // Tab is used to move focus.
            return KEY_EVENT_NOT_HANDLED;
        }
        break;
    case KeyEvent::KEYCODE_BACK:
        if (mEditor != nullptr && mEditor->getTextActionMode() != nullptr) {
            stopTextActionMode();
            return KEY_EVENT_HANDLED;
        }
        break;

    case KeyEvent::KEYCODE_ESCAPE:
        if (/*Flags.escapeClearsFocus() &&*/ event.hasNoModifiers()) {
            if (mEditor != nullptr && mEditor->getTextActionMode() != nullptr) {
                stopTextActionMode();
                return KEY_EVENT_HANDLED;
            }
            if (hasFocus()) {
                clearFocusInternal(nullptr, /* propagate */ true, /* refocus */ false);
                InputMethodManager* imm = getInputMethodManager();
                if (imm != nullptr) {
                    imm->hideSoftInputFromView(this, 0);
                }
                return KEY_EVENT_HANDLED;
            }
        }
        break;

    /* android-36 TextView.java:9814-9846: the dedicated cut/copy/paste keys and
       the Insert/Delete chords. AOSP requires the exact modifier set — a chord
       that carries extra modifiers must fall through (super) instead of acting,
       which is what the CTS "Shift+copy doesn't copy" arms assert. */
    case KeyEvent::KEYCODE_CUT:
        if (event.hasNoModifiers() && canCut()) {
            if (onTextContextMenuItem(ID_CUT)) return KEY_EVENT_HANDLED;
        }
        break;
    case KeyEvent::KEYCODE_COPY:
        if (event.hasNoModifiers() && canCopy()) {
            if (onTextContextMenuItem(ID_COPY)) return KEY_EVENT_HANDLED;
        }
        break;
    case KeyEvent::KEYCODE_PASTE:
        if (event.hasNoModifiers() && canPaste()) {
            if (onTextContextMenuItem(ID_PASTE)) return KEY_EVENT_HANDLED;
        }
        break;
    case KeyEvent::KEYCODE_FORWARD_DEL:
        if (event.hasModifiers(KeyEvent::META_SHIFT_ON) && canCut()) {
            if (onTextContextMenuItem(ID_CUT)) return KEY_EVENT_HANDLED;
        }
        break;
    case KeyEvent::KEYCODE_INSERT:
        if (event.hasModifiers(KeyEvent::META_CTRL_ON) && canCopy()) {
            if (onTextContextMenuItem(ID_COPY)) return KEY_EVENT_HANDLED;
        } else if (event.hasModifiers(KeyEvent::META_SHIFT_ON) && canPaste()) {
            if (onTextContextMenuItem(ID_PASTE)) return KEY_EVENT_HANDLED;
        }
        break;
    }

    // --- key listener (CDROID: Editor::onKeyDown stands in for mKeyListener) ---
    if (mEditor != nullptr) {
        bool doDown = true;
        // otherEvent (ACTION_MULTIPLE repeat) is only passed from onKeyMultiple;
        // CDROID's Editor exposes no onKeyOther, so there is nothing to try here.
        (void)otherEvent;

        if (doDown) {
            beginBatchEdit();
            const bool handled = mEditor->onKeyDown(keyCode, event);
            endBatchEdit();
            hideErrorIfUnchanged();   // AOSP TextView.java:9884
            if (handled) return KEY_DOWN_HANDLED_BY_KEY_LISTENER;
        }
    }

    // bug 650865: sometimes we get a key event before a layout.
    // don't try to move around if we don't know the layout.
    if (mMovement != nullptr && mLayout != nullptr && mSpannable != nullptr) {
        bool doDown = true;
        // otherEvent path (mMovement.onKeyOther) is only exercised by onKeyMultiple.
        if (otherEvent != nullptr) {
            const bool handled = mMovement->onKeyOther(*this, *mSpannable, *otherEvent);
            doDown = false;
            if (handled) {
                return KEY_EVENT_HANDLED;
            }
        }
        if (doDown) {
            if (mMovement->onKeyDown(*this, *mSpannable, keyCode, event)) {
                if (event.getRepeatCount() == 0 && !KeyEvent::isModifierKey(keyCode)) {
                    mPreventDefaultMovement = true;
                }
                return KEY_DOWN_HANDLED_BY_MOVEMENT_METHOD;
            }
        }
        // Consume arrows from keyboard devices to prevent focus leaving the editor.
        // DPAD/JOY devices (Gamepads, TV remotes) often lack a TAB key so allow those
        // to move focus with arrows. (TextView.java:9913-9918.)
        if (event.getSource() == InputDevice::SOURCE_KEYBOARD
                && isDirectionalNavigationKey(keyCode)) {
            return KEY_EVENT_HANDLED;
        }
    }

    return mPreventDefaultMovement && !KeyEvent::isModifierKey(keyCode)
           ? KEY_EVENT_HANDLED : KEY_EVENT_NOT_HANDLED;
}

bool TextView::isFromPrimePointer(MotionEvent& event, bool fromHandleView) {
    bool res = true;
    if (mPrimePointerId == NO_POINTER_ID)  {
        mPrimePointerId = event.getPointerId(0);
        mIsPrimePointerFromHandleView = fromHandleView;
    } else if (mPrimePointerId != event.getPointerId(0)) {
        res = mIsPrimePointerFromHandleView && fromHandleView;
    }
    if (event.getActionMasked() == MotionEvent::ACTION_UP
            || event.getActionMasked() == MotionEvent::ACTION_CANCEL) {
        mPrimePointerId = -1;
    }
    return res;
}

bool TextView::onTouchEvent(MotionEvent& event) {
    const int action = event.getActionMasked();
    mLastInputSource = event.getSource();
    if (mEditor) {
        if(!isFromPrimePointer(event, false)) {
            return true;
        }
        mEditor->onTouchEvent(event);
        /*if (mEditor->mInsertionPointCursorController != nullptr
                && mEditor->mInsertionPointCursorController->isCursorBeingModified()) {
            return true;
        }
        if (mEditor->mSelectionModifierCursorController != nullptr
                && mEditor->mSelectionModifierCursorController->isDragAcceleratorActive()) {
            return true;
        }*/
    }
    const bool superResult = View::onTouchEvent(event);
    /*
     * Don't handle the release after a long press, because it will move the selection away from
     * whatever the menu action was trying to affect. If the long press should have triggered an
     * insertion action mode, we can now actually show it.
     */
    if (mEditor != nullptr && mEditor->mDiscardNextActionUp && action == MotionEvent::ACTION_UP) {
        mEditor->mDiscardNextActionUp = false;
        if (mEditor->mIsInsertionActionModeStartPending) {
            mEditor->startInsertionActionMode();
            mEditor->mIsInsertionActionModeStartPending = false;
        }
        return superResult;
    }

    const bool touchIsFinished = (action == MotionEvent::ACTION_UP) && isFocused()
                                 && (mEditor == nullptr || !mEditor->ignoreActionUpEvent());
    if((mMovement!=nullptr||onCheckIsTextEditor()) && isEnabled() && dynamic_cast<Spannable*>(mText) &&mLayout!=nullptr) {
        bool handled = false;
        if(mMovement!=nullptr) {
            handled |= mMovement->onTouchEvent(*this, *mSpannable, event);
        }
        bool textIsSelectable = isTextSelectable();
        if (touchIsFinished && mLinksClickable && mAutoLinkMask != 0 && textIsSelectable) {
            // The LinkMovementMethod which should handle taps on links has not been installed
            // on non editable text that support text selection.
            // We reproduce its behavior here to open links for these.
            auto links = mSpannable->getSpans(getSelectionStart(),
                                              getSelectionEnd(), make_span_filter<ClickableSpan>());

            if (links.size() > 0) {
                dynamic_cast<const ClickableSpan*>(links[0])->onClick(*this);
                handled = true;
            }
        }

        if (touchIsFinished && isFocusable() && isEnabled() && mEditor != nullptr) {
            // AOSP TextView.onTouchEvent (TextView.java:13279-13292): a finished
            // tap on a focused editable (re)opens the IME — THE no-focus-switch
            // reopen path: hiding the keyboard never unbinds the served view,
            // so tapping the field again after dismissing brings it back.
            // mShowSoftInputOnFocus is the per-view veto. While the keyboard is
            // already up the show is a no-op (showSoftInput short-circuits) and
            // the tap stays pure caret positioning (onTouchUpEvent).
            InputMethodManager* imm = InputMethodManager::peekInstance();
            viewClicked(imm);
            if (isTextEditable() && mEditor->mShowSoftInputOnFocus && imm != nullptr) {
                imm->showSoftInput(this, 0);
            }
            mEditor->onTouchUpEvent(event);
            handled = true;
        }
        if (handled) return true;
    }
    return superResult;
}

void TextView::prepareDrawableForDisplay(Drawable* dr) {
    if (dr == nullptr) {
        return;
    }
    dr->setLayoutDirection(getLayoutDirection());
    if (dr->isStateful()) {
        dr->setState(getDrawableState());
        dr->jumpToCurrentState();
    }
}

void TextView::resetResolvedDrawables() {
    View::resetResolvedDrawables();
    mLastLayoutDirection = -1;
}

void TextView::setTypeface(sp<Typeface> tf) {
    // android-36 TextView.java:4831-4852 — keep the caller's face as the
    // pre-adjustment original, then apply the configuration bold-text
    // adjustment on top (clamped to [FONT_WEIGHT_MIN, FONT_WEIGHT_MAX]).
    mOriginalTypeface = tf;
    if (mFontWeightAdjustment != 0
            && mFontWeightAdjustment != Configuration::FONT_WEIGHT_ADJUSTMENT_UNDEFINED) {
        if (tf == nullptr) {
            // fixNullTypefaceBolding flag on: a null face bolds outright.
            tf = Typeface::DEFAULT_BOLD;
        } else {
            const int newWeight = std::min(
                    std::max(tf->getWeight() + mFontWeightAdjustment,
                             (int)FontStyle::FONT_WEIGHT_MIN),
                    (int)FontStyle::FONT_WEIGHT_MAX);
            const bool italic = (tf->getStyle() & Typeface::ITALIC) != 0;
            tf = Typeface::create(tf.get(), newWeight, italic);
        }
    }
    if(mTextPaint.getTypeface()!=tf) {
        mTextPaint.setTypeface(tf);
        if (mLayout != nullptr) {
            nullLayouts();
            requestLayout();
            invalidate();
        }
    }
}

sp<Typeface> TextView::getTypeface()const {
    // android-36 TextView.java:4872-4874 — the caller's face, pre-adjustment.
    return mOriginalTypeface;
}

int TextView::getTypefaceStyle() const {
    sp<Typeface> typeface = mTextPaint.getTypeface();
    return typeface != nullptr ? typeface->getStyle() : Typeface::NORMAL;
}

bool TextView::setFontVariationSettings(const std::string& fontVariationSettings) {
    /* android-36 TextView.java:5538-5586 (the typefaceRedesignReadonly
     * fontWeightAdjustment branch stays unported — no flag surface): hand
     * the string to the TextPaint (its early-true on unchanged covers the
     * AOSP existingSettings shortcut), and when the change is effective
     * rebuild the layouts — new axes mean new metrics. */
    const bool effective = mTextPaint.setFontVariationSettings(fontVariationSettings);
    if (effective && mLayout != nullptr) {
        nullLayouts();
        requestLayout();
        invalidate();
    }
    return effective;
}

std::string TextView::getFontVariationSettings()const {
    return mTextPaint.getFontVariationSettings();
}

void TextView::setCustomSelectionActionModeCallback(const ActionMode::Callback& actionModeCallback) {
    createEditorIfNeeded();
    mEditor->mCustomSelectionActionModeCallback = actionModeCallback;
}

ActionMode::Callback TextView::getCustomSelectionActionModeCallback() const {
    return mEditor != nullptr ? mEditor->mCustomSelectionActionModeCallback
                              : ActionMode::Callback();
}

void TextView::setCustomInsertionActionModeCallback(const ActionMode::Callback& actionModeCallback) {
    createEditorIfNeeded();
    mEditor->mCustomInsertionActionModeCallback = actionModeCallback;
}

ActionMode::Callback TextView::getCustomInsertionActionModeCallback() const {
    return mEditor != nullptr ? mEditor->mCustomInsertionActionModeCallback
                              : ActionMode::Callback();
}

std::shared_ptr<ColorStateList> TextView::getTextColors(Context* context, TypedArray* attrs) {
    /* android-36 TextView.java:13563-13590: preserve the pre-removal NPE on
     * null attrs (the house invalid_argument translation), then resolve
     * against a FRESH TextView filter array — the passed one is deliberately
     * unused ("not safe to use this method from apps") — falling back to the
     * textAppearance style's textColor. The shared_ptr return is the port's
     * GC translation (AOSP hands the reference out). */
    if (attrs == nullptr) {
        throw std::invalid_argument("TextView.getTextColors: null attrs (AOSP NPE)");
    }
    TypedArrayPtr a = context->obtainStyledAttributes(R::styleable::TextView);
    std::shared_ptr<ColorStateList> colors =
            a->getColorStateList(R::styleable::TextView_textColor);
    if (colors == nullptr) {
        const int ap = (int) a->getResourceId(R::styleable::TextView_textAppearance, 0);
        if (ap != 0) {
            TypedArrayPtr appearance = context->obtainStyledAttributes(
                    ap, R::styleable::TextAppearance);
            colors = appearance->getColorStateList(R::styleable::TextAppearance_textColor);
        }
    }
    return colors;
}

void TextView::drawableStateChanged() {
    View::drawableStateChanged();

    if ((mTextColor && mTextColor->isStateful())
            || (mHintTextColor && mHintTextColor->isStateful())
            || (mLinkTextColor && mLinkTextColor->isStateful())) {
        updateTextColors();
    }
    if (mDrawables) {
        const std::vector<int> state = getDrawableState();
        for (int i=0; i<4; i++) {
            Drawable* dr = mDrawables->mShowing[i];
            if ((dr != nullptr) && dr->isStateful() && dr->setState(state)) {
                invalidateDrawable(*dr);
            }
        }
    }
}

void TextView::drawableHotspotChanged(float x,float y) {
    View::drawableHotspotChanged(x,y);
    for(int i = 0; mDrawables&&(i<4); i++) {
        Drawable* dr = mDrawables->mShowing[i];
        if(dr)dr->setHotspot(x,y);
    }
}

bool TextView::isPaddingOffsetRequired() const {
    return (mShadowRadius != 0) || mDrawables != nullptr;
}

int TextView::getLeftPaddingOffset() {
    return getCompoundPaddingLeft() - mPaddingLeft
           + (int) std::min(.0f, mShadowDx - mShadowRadius);
}

int TextView::getTopPaddingOffset() {
    return (int) std::min(.0f, mShadowDy - mShadowRadius);
}

int TextView::getBottomPaddingOffset() {
    return (int) std::max(.0f, mShadowDy + mShadowRadius);
}

int TextView::getRightPaddingOffset() {
    return -(getCompoundPaddingRight() - mPaddingRight)
           + (int) std::max(.0f, mShadowDx + mShadowRadius);
}

bool TextView::verifyDrawable(Drawable* who)const {
    bool verified = View::verifyDrawable(who);
    if (!verified && mDrawables) {
        for (int i=0; i<4; i++) {
            if (who == mDrawables->mShowing[i]) {
                return true;
            }
        }
    }
    return verified;
}

void TextView::jumpDrawablesToCurrentState() {
    View::jumpDrawablesToCurrentState();
    if (mDrawables != nullptr) {
        for (int i=0; i<4; i++) {
            Drawable* dr = mDrawables->mShowing[i];
            if (dr != nullptr) {
                dr->jumpToCurrentState();
            }
        }
    }
}

void TextView::invalidateDrawable(Drawable& drawable) {
    bool handled = false;

    if (verifyDrawable(&drawable)) {
        Rect dirty = drawable.getBounds();
        int scrollX = mScrollX;
        int scrollY = mScrollY;

        // IMPORTANT: The coordinates below are based on the coordinates computed
        // for each compound drawable in onDraw(). Make sure to update each section
        // accordingly.
        if (mDrawables != nullptr) {
            if (&drawable == mDrawables->mShowing[Drawables::LEFT]) {
                int compoundPaddingTop = getCompoundPaddingTop();
                int compoundPaddingBottom = getCompoundPaddingBottom();
                int vspace = mBottom - mTop - compoundPaddingBottom - compoundPaddingTop;

                scrollX += mPaddingLeft;
                scrollY += compoundPaddingTop + (vspace - mDrawables->mDrawableHeightLeft) / 2;
                handled = true;
            } else if (&drawable == mDrawables->mShowing[Drawables::RIGHT]) {
                int compoundPaddingTop = getCompoundPaddingTop();
                int compoundPaddingBottom = getCompoundPaddingBottom();
                int vspace = mBottom - mTop - compoundPaddingBottom - compoundPaddingTop;

                scrollX += (mRight - mLeft - mPaddingRight - mDrawables->mDrawableSizeRight);
                scrollY += compoundPaddingTop + (vspace - mDrawables->mDrawableHeightRight) / 2;
                handled = true;
            } else if (&drawable == mDrawables->mShowing[Drawables::TOP]) {
                int compoundPaddingLeft = getCompoundPaddingLeft();
                int compoundPaddingRight = getCompoundPaddingRight();
                int hspace = mRight - mLeft - compoundPaddingRight - compoundPaddingLeft;

                scrollX += compoundPaddingLeft + (hspace - mDrawables->mDrawableWidthTop) / 2;
                scrollY += mPaddingTop;
                handled = true;
            } else if (&drawable == mDrawables->mShowing[Drawables::BOTTOM]) {
                int compoundPaddingLeft = getCompoundPaddingLeft();
                int compoundPaddingRight = getCompoundPaddingRight();
                int hspace = mRight - mLeft - compoundPaddingRight - compoundPaddingLeft;

                scrollX += compoundPaddingLeft + (hspace - mDrawables->mDrawableWidthBottom) / 2;
                scrollY += (mBottom - mTop - mPaddingBottom - mDrawables->mDrawableSizeBottom);
                handled = true;
            }
        }

        if (handled) {
            dirty.offset(scrollX,scrollY);
            invalidate(dirty);
        }
    }

    if (!handled) {
        View::invalidateDrawable(drawable);
    }
}

bool TextView::textCanBeSelected() const {
    // prepareCursorController() relies on this method.
    // If you change this condition, make sure prepareCursorController is called anywhere
    // the value of this condition might be changed.
    if (mMovement == nullptr || !mMovement->canSelectArbitrarily()) return false;
    return isTextEditable()
           || (isTextSelectable() && dynamic_cast<Spannable*>(mText) && isEnabled());
}

bool TextView::isTextSelectable()const {
    return mEditor==nullptr?false:mEditor->mTextIsSelectable;
}

void TextView::setTextIsSelectable(bool selectable) {
    if (!selectable && mEditor == nullptr) return; // false is default value with no edit data

    createEditorIfNeeded();
    if (mEditor->mTextIsSelectable == selectable) return;

    mEditor->mTextIsSelectable = selectable;
    setFocusableInTouchMode(selectable);
    setFocusable(FOCUSABLE_AUTO);
    setClickable(selectable);
    setLongClickable(selectable);

    // mInputType should already be EditorInfo.TYPE_NULL and mInput should be null

    setMovementMethod(selectable ? ArrowKeyMovementMethod::getInstance() : nullptr);
    setText(mText, selectable ? BufferType::SPANNABLE : BufferType::NORMAL);

    // Called by setText above, but safer in case of future code changes
    mEditor->prepareCursorControllers();
}

std::vector<int> TextView::onCreateDrawableState(int extraSpace) {
    std::vector<int>drawableState;

    if (mSingleLine) {
        drawableState = View::onCreateDrawableState(extraSpace);
    } else {
        drawableState = View::onCreateDrawableState(extraSpace+1);
        mergeDrawableStates(drawableState, { R::attr::state_multiline });
    }

    if (isTextSelectable()) {
        // Disable pressed state, which was introduced when TextView was made clickable.
        // Prevents text color change.
        // setClickable(false) would have a similar effect, but it also disables focus changes
        // and long press actions, which are both needed by text selection.
        const int length = drawableState.size();
        for (int i = 0; i < length; i++) {
            if (drawableState[i] == StateSet::VIEW_STATE_PRESSED) { //R.attr.state_pressed) {
                std::vector<int> nonPressedState(length - 1);
                //System.arraycopy(drawableState, 0, nonPressedState, 0, i);
                //System.arraycopy(drawableState, i + 1, nonPressedState, i, length - i - 1);
                nonPressedState.insert(nonPressedState.end(), drawableState.begin(), drawableState.begin() + i);
                nonPressedState.insert(nonPressedState.end(), drawableState.begin() + i + 1, drawableState.end());
                return nonPressedState;
            }
        }
    }
    return drawableState;
}


bool TextView::isTextEditable()const {
    return  dynamic_cast<Editable*>(mText) && onCheckIsTextEditor() && isEnabled();
}

bool TextView::isTextAutofillable() const {
    return dynamic_cast<Editable*>(mText) && onCheckIsTextEditor();
}

bool TextView::didTouchFocusSelect() const {
    return mEditor != nullptr && mEditor->mTouchFocusSelected;
}

void TextView::cancelLongPress() {
    View::cancelLongPress();
    if (mEditor != nullptr) mEditor->mIgnoreActionUpEvent = true;
}

bool TextView::onTrackballEvent(MotionEvent& event) {
    if (mMovement != nullptr && mSpannable != nullptr && mLayout != nullptr) {
        if (mMovement->onTrackballEvent(*this, *mSpannable, event)) {
            return true;
        }
    }
    return View::onTrackballEvent(event);
}

void TextView::setScroller(Scroller* s) {
    if(s!=mScroller) {
        delete mScroller;
    }
    mScroller = s;
}

void TextView::updateTextColors() {
    bool inval = false;
    const std::vector<int>&drawableState = getDrawableState();
    int color = mTextColor->getColorForState(drawableState, 0);;
    if (color!=mCurTextColor) {
        mCurTextColor = color;
        LOGV("%p:%d change color %x->%x",this,mID,mCurTextColor,color);
        inval = true;
    }
    if (mLinkTextColor!=nullptr) {
        color = mLinkTextColor->getColorForState(drawableState,0);
        if(color!=mTextPaint.linkColor) {
            mTextPaint.linkColor = color;
            inval = true;
        }
    } else if (mTextPaint.linkColor != mCurTextColor) {
        /* AOSP: a null link color list falls back to the TEXT color (the
         * CTS AccessLinkTextColor null arm asserts priorTextColor); the
         * resolved CURRENT text color (theme-aware), not the paint's raw
         * default. */
        mTextPaint.linkColor = mCurTextColor;
        inval = true;
    }
    if (mHintTextColor!=nullptr) {
        color = mHintTextColor->getColorForState(drawableState,0);
        if (color != mCurHintTextColor) {
            mCurHintTextColor = color;
            if((mText!=nullptr)&&(mText->length()==0)) {
                inval = true;
            }
        }
    }
    if (inval) {
        // Text needs to be redrawn with the new color
        if (mEditor != nullptr) mEditor->invalidateTextDisplayList();
        invalidate(true);
    }
}

void TextView::setIncludeFontPadding(bool includepad) {
    /* AOSP TextView.java setIncludeFontPadding: the flag changes font-metric
     * padding - null the layout and ask for a new measure pass (the old
     * setter only stored the flag, so the height never moved). */
    if (mIncludePad != includepad) {
        mIncludePad = includepad;
        nullLayouts();
        requestLayout();
        invalidate();
    }
}

bool TextView::getIncludeFontPadding()const {
    return mIncludePad;
}

void TextView::setMarqueeRepeatLimit(int marqueeLimit) {
    mMarqueeRepeatLimit = marqueeLimit;
}

int TextView::getMarqueeRepeatLimit()const {
    return mMarqueeRepeatLimit;
}

TextUtils::TruncateAt TextView::getEllipsize()const {
    return mEllipsize;
}

void TextView::setEllipsize(TextUtils::TruncateAt where) {
    if (mEllipsize != where) {
        mEllipsize = where;
        if (mLayout!=nullptr) {
            nullLayouts();
            requestLayout();
            invalidate();
        }
    }
}

void TextView::applySingleLine(bool singleLine, bool applyTransformation, bool changeMaxLines,bool changeMaxLength) {
    mSingleLine = singleLine;

    if (singleLine) {
        setLines(1);
        setHorizontallyScrolling(true);
        if (applyTransformation) {
            setTransformationMethod(SingleLineTransformationMethod::getInstance());
        }

        if (!changeMaxLength) return;
        // Single line length filter is only applicable editable text.
        if (mBufferType != BufferType::EDITABLE) return;

        std::vector<InputFilter*> prevFilters = getFilters();
        for (InputFilter* filter : prevFilters) {
            // We don't add LengthFilter if already there.
            if (dynamic_cast<InputFilter::LengthFilter*>(filter)) return;
        }

        if (mSingleLineLengthFilter == nullptr) {
            mSingleLineLengthFilter = new InputFilter::LengthFilter(
                MAX_LENGTH_FOR_SINGLE_LINE_EDIT_TEXT);
        }

        std::vector<InputFilter*> newFilters = prevFilters;
        newFilters.push_back(mSingleLineLengthFilter);
        setFilters(newFilters);

        /* AOSP applySingleLine: "Since filter doesn't apply to existing
         * text, trigger filter by setting text" - on AOSP the re-set rides
         * the framework's own filter application. The port's programmatic
         * setText is deliberately filter-free (AOSP filters fire on user
         * edits), so THIS call site filters explicitly, one-shot, over the
         * live text: build the truncated copy through the new filter chain
         * and adopt it via the kept-guarded setText. */
        CharSequence* text = mText;
        SpannedString emptySpanned(u"");
        bool changed = false;
        for (InputFilter* filter : newFilters) {
            CharSequence* out = filter->filter(text, 0, text->length(),
                    &emptySpanned, 0, 0);
            if (out != nullptr && out != text) {
                /* owned replacement (LengthFilter news a String); the old
                 * intermediate is superseded - free non-mText intermediates. */
                CharSequence* superseded = (text != mText) ? text : nullptr;
                text = out;
                delete superseded;
                changed = true;
            }
        }
        if (changed) {
            setText(text, mBufferType);   /* takes ownership of `text` */
        } else if (text != mText) {
            delete text;   /* an all-keep filter chain: drop the untouched copy */
        }
    } else {
        if (changeMaxLines) {
            setMaxLines(INT_MAX);
        }
        setHorizontallyScrolling(false);
        if (applyTransformation) {
            setTransformationMethod(nullptr);
        }

        if (!changeMaxLength) return;

        // Single line length filter is only applicable editable text.
        if (mBufferType != BufferType::EDITABLE) return;

        std::vector<InputFilter*> prevFilters = getFilters();
        if (prevFilters.empty()) return;

        // Short circuit: if mSingleLineLengthFilter is not allocated, nobody sets
        // automated single line char limit filter.
        if (mSingleLineLengthFilter == nullptr) return;

        // If we need to remove mSingleLineLengthFilter, we need to build another
        // vector. Since the filter list is expected to be small and we want to avoid
        // unnecessary allocation, check if mSingleLineLengthFilter is present first.
        int targetIndex = -1;
        for (size_t i = 0; i < prevFilters.size(); ++i) {
            if (prevFilters[i] == mSingleLineLengthFilter) {
                targetIndex = (int)i;
                break;
            }
        }
        if (targetIndex == -1) return;  // not found, do nothing

        if (prevFilters.size() == 1) {
            setFilters({});
            delete mSingleLineLengthFilter;
            mSingleLineLengthFilter = nullptr;
            return;
        }

        // Create new vector which doesn't include mSingleLineLengthFilter.
        std::vector<InputFilter*> newFilters;
        newFilters.reserve(prevFilters.size() - 1);
        for (size_t i = 0; i < prevFilters.size(); ++i) {
            if ((int)i != targetIndex) newFilters.push_back(prevFilters[i]);
        }
        setFilters(newFilters);
        // C++ has no GC: AOSP just drops the reference (mSingleLineLengthFilter=null);
        // we must free it. Safe here because setFilters above already re-installed the
        // filter list (without this pointer) on the Editable, and ~TextView also
        // null-guards the delete.
        delete mSingleLineLengthFilter;
        mSingleLineLengthFilter = nullptr;
    }
}

void TextView::setTextColor(int color) {
    mTextColor = ColorStateList::valueOf(color);
    updateTextColors();
}

void TextView::setTextColor(const cdroid::RefPtr<ColorStateList>& colors) {
    if(colors==nullptr) {
        FATAL("NullPointerException");
    }
    mTextColor = colors;
    updateTextColors();
}

const cdroid::RefPtr<ColorStateList> TextView::getTextColors()const {
    return mTextColor;
}

int TextView::getCurrentTextColor()const {
    return mCurTextColor;
}

Layout* TextView::getLayout()const {
    return mLayout;
}

Layout* TextView::getHintLayout()const {
    return mHintLayout;
}

void TextView::setHighlightColor(int color) {
    if(mHighlightColor != color) {
        mHighlightColor = color;
        invalidate(true);
    }
}

int TextView::getHighlightColor()const {
    return mHighlightColor;
}

void TextView::setHintTextColor(int color) {
    mHintTextColor = ColorStateList::valueOf(color);
    updateTextColors();
}

void TextView::setHintTextColor(const cdroid::RefPtr<ColorStateList>& colors) {
    if(mHintTextColor!=colors) {
        mHintTextColor = colors;
        updateTextColors();
    }
}

const cdroid::RefPtr<ColorStateList> TextView::getHintTextColors()const {
    return mHintTextColor;
}

int TextView::getCurrentHintTextColor()const {
    return mHintTextColor != nullptr ? mCurHintTextColor : mCurTextColor;
}


void TextView::setLinkTextColor(int color) {
    setLinkTextColor(ColorStateList::valueOf(color));
}

void TextView::setLinkTextColor(const cdroid::RefPtr<ColorStateList>& colors) {
    if(mLinkTextColor!=colors) {
        mLinkTextColor = colors;
        updateTextColors();
    }
}

const cdroid::RefPtr<ColorStateList> TextView::getLinkTextColors()const {
    return mLinkTextColor;
}

void TextView::applyCompoundDrawableTint() {
    if (mDrawables == nullptr) return;
    if ( (mDrawables->mTintList==nullptr)&&(mDrawables->mTintMode==PorterDuff::NOOP) )return ;

    const auto tintList = mDrawables->mTintList;
    const int tintMode = mDrawables->mTintMode;
    const bool hasTint = (mDrawables->mTintList!=nullptr);
    const bool hasTintMode = mDrawables->mTintMode != PorterDuff::NOOP;
    const std::vector<int>state = getDrawableState();

    for (int i=0; i<4; i++) {
        Drawable* dr = mDrawables->mShowing[i];
        if (dr == nullptr)continue;

        if (dr == mDrawables->mDrawableError) {
            // From a developer's perspective, the error drawable isn't
            // a compound drawable. Don't apply the generic compound drawable tint to it.
            continue;
        }

        dr->mutate();

        if (hasTint)dr->setTintList(tintList);

        if (hasTintMode) dr->setTintMode(tintMode);

        // The drawable (or one of its children) may not have been
        // stateful before applying the tint, so let's try again.
        if (dr->isStateful())  dr->setState(state);
    }
}

TransformationMethod* TextView::getTransformationMethod()const {
    return mTransformation;
}

// Ported from Android TextView (TextView.java:10386/15827/15842). The transformed
// text (mTransformed) may implement OffsetMapping when a length-altering
// TransformationMethod is active; otherwise offsets are identity.
bool TextView::isOffsetMappingAvailable()const {
    return (mTransformation != nullptr)
           && (dynamic_cast<const OffsetMapping*>(mTransformed) != nullptr);
}

int TextView::transformedToOriginal(int offset, int strategy)const {
    if (getTransformationMethod() == nullptr) return offset;
    if (OffsetMapping* om = dynamic_cast<OffsetMapping*>(mTransformed)) {
        return om->transformedToOriginal(offset, strategy);
    }
    return offset;
}

int TextView::originalToTransformed(int offset, int strategy)const {
    if (getTransformationMethod() == nullptr) return offset;
    if (OffsetMapping* om = dynamic_cast<OffsetMapping*>(mTransformed)) {
        return om->originalToTransformed(offset, strategy);
    }
    return offset;
}

void TextView::setTransformationMethod(TransformationMethod* method) {
    if (mEditor != nullptr) {
        mEditor->setTransformationMethod(method);
    } else {
        setTransformationMethodInternal(method, /* updateText */ true);
    }
}

void TextView::setTransformationMethodInternal(TransformationMethod*method,bool updateText) {
    if (method == mTransformation) {
        // Avoid the setText() below if the transformation is
        // the same.
        return;
    }
    TransformationMethod* old = mTransformation;
    if (old != nullptr) {
        if (mSpannable != nullptr) {
            mSpannable->removeSpan(old);
        }
    }
    mTransformation = method;
    TransformationMethod2* method2 = dynamic_cast<TransformationMethod2*>(method);
    if (method2) {
        mAllowTransformationLengthChange = !isTextSelectable() && !(dynamic_cast<Editable*>(mText));
        method2->setLengthChangesAllowed(mAllowTransformationLengthChange);
    } else {
        mAllowTransformationLengthChange = false;
    }

    if(updateText) {
        setText(mText);
    }

    if (hasPasswordTransformationMethod()) {
        //notifyViewAccessibilityStateChangedIfNeeded(AccessibilityEvent.CONTENT_CHANGE_TYPE_UNDEFINED);
    }
    // PasswordTransformationMethod always have LTR text direction heuristics returned by
    // getTextDirectionHeuristic, needs reset
    mTextDir = getTextDirectionHeuristic();

    // TransformationMethod is a NoCopySpan (transformationmethod.h), so the
    // Spannable never frees it (disposeSpan no-ops borrowed spans). Singleton
    // TMs (SingleLine/Password/HideReturns via getInstance) are global; only
    // AllCapsTransformationMethod is new'd per setAllCaps, so free that one.
    // After setText() above, which re-applies the new transformation and no
    // longer references `old`.
    if (old != nullptr && dynamic_cast<AllCapsTransformationMethod*>(old)) {
        delete old;
    }
}

void TextView::setCompoundDrawablePadding(int pad) {
    if (pad == 0) {
        if (mDrawables != nullptr)
            mDrawables->mDrawablePadding = pad;
    } else {
        if (mDrawables == nullptr)
            mDrawables = new Drawables(getContext());
        mDrawables->mDrawablePadding = pad;
    }
    // android-36 tail: invalidate(); requestLayout(); — without the layout
    // pass autoSizeText never re-runs, so a padding change never resized
    // auto-sized text (CTS AutoSizeCallers_setCompoundDrawablePadding).
    invalidate(true);
    requestLayout();
}

int TextView::getCompoundDrawablePadding()const {
    return mDrawables?mDrawables->mDrawablePadding:0;
}

int TextView::getCompoundPaddingLeft()const {
    Drawables* dr = mDrawables;
    if ((dr == nullptr) || (dr->mShowing[Drawables::LEFT] == nullptr)) {
        return mPaddingLeft;
    } else {
        return mPaddingLeft + dr->mDrawablePadding + dr->mDrawableSizeLeft;
    }
}

int TextView::getCompoundPaddingRight()const {
    Drawables* dr = mDrawables;
    if ((dr == nullptr) || (dr->mShowing[Drawables::RIGHT] == nullptr)) {
        return mPaddingRight;
    } else {
        return mPaddingRight + dr->mDrawablePadding + dr->mDrawableSizeRight;
    }
}

int TextView::getCompoundPaddingTop()const {
    Drawables* dr = mDrawables;
    if ((dr == nullptr) || (dr->mShowing[Drawables::TOP] == nullptr)) {
        return mPaddingTop;
    } else {
        return mPaddingTop + dr->mDrawablePadding + dr->mDrawableSizeTop;
    }
}

int TextView::getCompoundPaddingBottom()const {
    Drawables* dr = mDrawables;
    if ((dr == nullptr) || (dr->mShowing[Drawables::BOTTOM] == nullptr)) {
        return mPaddingBottom;
    } else {
        return mPaddingBottom + dr->mDrawablePadding + dr->mDrawableSizeBottom;
    }
}

int TextView::getCompoundPaddingStart() {
    resolveDrawables();
    switch(getLayoutDirection()) {
    default:
    case LAYOUT_DIRECTION_LTR:
        return getCompoundPaddingLeft();
    case LAYOUT_DIRECTION_RTL:
        return getCompoundPaddingRight();
    }
}

int TextView::getCompoundPaddingEnd() {
    resolveDrawables();
    switch(getLayoutDirection()) {
    default:
    case LAYOUT_DIRECTION_LTR:
        return getCompoundPaddingRight();
    case LAYOUT_DIRECTION_RTL:
        return getCompoundPaddingLeft();
    }
}

int TextView::getExtendedPaddingTop() {
    if (mMaxMode != LINES) {
        return getCompoundPaddingTop();
    }

    if (mLayout == nullptr) {
        assumeLayout();
    }

    if (mLayout->getLineCount() <= mMaximum) {
        return getCompoundPaddingTop();
    }

    int top = getCompoundPaddingTop();
    int bottom = getCompoundPaddingBottom();
    int viewht = getHeight() - top - bottom;
    int layoutht = mLayout->getLineTop(mMaximum);
    if (layoutht >= viewht) {
        return top;
    }

    const int gravity = mGravity & Gravity::VERTICAL_GRAVITY_MASK;
    if (gravity == Gravity::TOP) {
        return top;
    } else if (gravity == Gravity::BOTTOM) {
        return top + viewht - layoutht;
    } else { // (gravity == Gravity::CENTER_VERTICAL)
        return top + (viewht - layoutht) / 2;
    }
}

int TextView::getExtendedPaddingBottom() {
    if(mMaxMode !=LINES) {
        return getCompoundPaddingBottom();
    }

    if (mLayout == nullptr) {
        assumeLayout();
    }
    if (mLayout->getLineCount() <= mMaximum) {
        return getCompoundPaddingBottom();
    }

    int top = getCompoundPaddingTop();
    int bottom = getCompoundPaddingBottom();
    int viewht = getHeight() - top - bottom;
    int layoutht = mLayout->getLineTop(mMaximum);

    if (layoutht >= viewht) {
        return bottom;
    }

    const int gravity = mGravity & Gravity::VERTICAL_GRAVITY_MASK;
    if (gravity == Gravity::TOP) {
        return bottom + viewht - layoutht;
    } else if (gravity == Gravity::BOTTOM) {
        return bottom;
    } else { // (gravity == Gravity::CENTER_VERTICAL)
        return bottom + (viewht - layoutht) / 2;
    }
}

void TextView::setCompoundDrawableTintList(const RefPtr<ColorStateList>& tint) {
    if (mDrawables == nullptr) {
        mDrawables = new Drawables(getContext());
    }
    if(mDrawables->mTintList!=tint) {
        mDrawables->mTintList = tint;
        applyCompoundDrawableTint();
    }
}

const RefPtr<ColorStateList> TextView::getCompoundDrawableTintList()const {
    return mDrawables ? mDrawables->mTintList : nullptr;
}

void TextView::setCompoundDrawableTintMode(int tintMode) {
    if (mDrawables == nullptr) {
        mDrawables = new Drawables(getContext());
    }
    mDrawables->mTintMode = tintMode;

    applyCompoundDrawableTint();
}

int TextView::getCompoundDrawableTintMode()const {
    return mDrawables ? mDrawables->mTintMode : -1;
}

int TextView::getBoxHeight(Layout* l) {
    Insets opticalInsets = isLayoutModeOptical((View*)mParent) ? getOpticalInsets() : Insets::NONE;
    const int padding = (l ==mHintLayout)
                        ?getCompoundPaddingTop() + getCompoundPaddingBottom()
                        :getExtendedPaddingTop() + getExtendedPaddingBottom();
    int measuedHeight=getMeasuredHeight();
    if(measuedHeight==0)measuedHeight=getHeight();
    return measuedHeight - padding +opticalInsets.top + opticalInsets.bottom;
}

int TextView::getVerticalOffset(bool forceNormal) {
    int voffset = 0;
    const int gravity = mGravity & Gravity::VERTICAL_GRAVITY_MASK;
    Layout* l = mLayout;
    if (!forceNormal && mText->length() == 0 && mHintLayout != nullptr) {
        l = mHintLayout;
    }
    if (gravity != Gravity::TOP) {
        const int boxht = getBoxHeight(l);
        const int textht = l->getHeight();
        if (textht < boxht) {
            if (gravity == Gravity::BOTTOM) {
                voffset = boxht - textht;
            } else { // (gravity == Gravity::CENTER_VERTICAL)
                voffset = (boxht - textht) >> 1;
            }
        }
    }
    return voffset;
}

int TextView::getBottomVerticalOffset(bool forceNormal) {
    int voffset = 0;
    const int gravity = mGravity & Gravity::VERTICAL_GRAVITY_MASK;
    Layout* l = mLayout;
    if (!forceNormal && mText->length() == 0 && mHintLayout != nullptr) {
        l = mHintLayout;
    }
    if (gravity != Gravity::BOTTOM) {
        int boxht = getBoxHeight(l);
        int textht = l->getHeight();

        if (textht < boxht) {
            if (gravity == Gravity::TOP) {
                voffset = boxht - textht;
            } else { // (gravity == Gravity::CENTER_VERTICAL)
                voffset = (boxht - textht) >> 1;
            }
        }
    }
    return voffset;
}

void TextView::invalidateCursorPath() {
    if (mHighlightPathBogus) {
        invalidateCursor();
    } else {
        const int horizontalPadding = getCompoundPaddingLeft();
        const int verticalPadding = getExtendedPaddingTop() + getVerticalOffset(true);
        if (mEditor->mDrawableForCursor == nullptr) {
            RectF TEMP_RECTF;
            /*
             * The reason for this concern about the thickness of the
             * cursor and doing the floor/ceil on the coordinates is that
             * some EditTexts (notably textfields in the Browser) have
             * anti-aliased text where not all the characters are
             * necessarily at integer-multiple locations.  This should
             * make sure the entire cursor gets invalidated instead of
             * sometimes missing half a pixel.
             */
            float thick = (float) std::ceil(mTextPaint.getStrokeWidth());
            if (thick < 1.0f) {
                thick = 1.0f;
            }

            thick /= 2.0f;

            // mHighlightPath is guaranteed to be non null at that point.
            mHighlightPath->computeBounds(TEMP_RECTF, false);

            invalidate((int) std::floor(horizontalPadding + TEMP_RECTF.left - thick),
                       (int) std::floor(verticalPadding + TEMP_RECTF.top - thick),
                       (int) std::ceil(TEMP_RECTF.width + 2.f*thick),
                       (int) std::ceil(TEMP_RECTF.height + 2.f*thick));
        } else {
            Rect bounds = mEditor->mDrawableForCursor->getBounds();
            invalidate(bounds.left + horizontalPadding, bounds.top + verticalPadding,
                       bounds.width, bounds.height);
        }
    }
}

void TextView::invalidateCursor() {
    int where = getSelectionEnd();

    invalidateCursor(where, where, where);
}

void TextView::invalidateCursor(int a, int b, int c) {
    if (a >= 0 || b >= 0 || c >= 0) {
        const int start = std::min(std::min(a, b), c);
        const int end = std::max(std::max(a, b), c);
        invalidateRegion(start, end, true /* Also invalidates blinking cursor */);
    }
}

void TextView::invalidateRegion(int start, int end, bool invalidateCursor) {
    if (mLayout == nullptr) {
        invalidate();
    } else {
        int lineStart = mLayout->getLineForOffset(start);
        int top = mLayout->getLineTop(lineStart);

        // This is ridiculous, but the descent from the line above
        // can hang down into the line we really want to redraw,
        // so we have to invalidate part of the line above to make
        // sure everything that needs to be redrawn really is.
        // (But not the whole line above, because that would cause
        // the same problem with the descenders on the line above it!)
        if (lineStart > 0) {
            top -= mLayout->getLineDescent(lineStart - 1);
        }

        int lineEnd;

        if (start == end) {
            lineEnd = lineStart;
        } else {
            lineEnd = mLayout->getLineForOffset(end);
        }

        int bottom = mLayout->getLineBottom(lineEnd);

        // mEditor can be null in case selection is set programmatically.
        if (invalidateCursor && mEditor != nullptr && mEditor->mDrawableForCursor != nullptr) {
            Rect bounds = mEditor->mDrawableForCursor->getBounds();
            top = std::min(top, bounds.top);
            bottom = std::max(bottom, bounds.bottom());
        }

        const int compoundPaddingLeft = getCompoundPaddingLeft();
        const int verticalPadding = getExtendedPaddingTop() + getVerticalOffset(true);

        int left, right;
        if (lineStart == lineEnd && !invalidateCursor) {
            left = (int) mLayout->getPrimaryHorizontal(start);
            right = (int) (mLayout->getPrimaryHorizontal(end) + 1.0);
            left += compoundPaddingLeft;
            right += compoundPaddingLeft;
        } else {
            // Rectangle bounding box when the region spans several lines
            left = compoundPaddingLeft;
            right = getWidth() - getCompoundPaddingRight();
        }

        invalidate(mScrollX + left, verticalPadding + top,
                   right-left, bottom-top);
    }
}

void TextView::setShadowLayer(float radius, float dx, float dy, int color) {
    mShadowRadius = radius;
    mShadowDx = dx;
    mShadowDy = dy;
    mShadowColor = color;
    invalidate();
}

float TextView::getShadowRadius()const {
    return mShadowRadius;
}

float TextView::getShadowDx()const {
    return mShadowDx;
}

float TextView::getShadowDy()const {
    return mShadowDy;
}

int TextView::getShadowColor()const {
    return mShadowColor;
}

const TextPaint& TextView::getPaint() const {
    return mTextPaint;
}

// Ported from Android TextView's package-private statics (TextView.java:7747/7867).
// Pure InputType bitmask logic — no dependencies.
bool TextView::isPasswordInputType(int inputType) {
    const int v = inputType & (EditorInfo::TYPE_MASK_CLASS | EditorInfo::TYPE_MASK_VARIATION);
    return v == (EditorInfo::TYPE_CLASS_TEXT | EditorInfo::TYPE_TEXT_VARIATION_PASSWORD)
           || v == (EditorInfo::TYPE_CLASS_TEXT | EditorInfo::TYPE_TEXT_VARIATION_WEB_PASSWORD)
           || v == (EditorInfo::TYPE_CLASS_NUMBER | EditorInfo::TYPE_NUMBER_VARIATION_PASSWORD);
}

bool TextView::isVisiblePasswordInputType(int inputType) {
    const int v = inputType & (EditorInfo::TYPE_MASK_CLASS | EditorInfo::TYPE_MASK_VARIATION);
    return v == (EditorInfo::TYPE_CLASS_TEXT | EditorInfo::TYPE_TEXT_VARIATION_VISIBLE_PASSWORD);
}

bool TextView::isMultilineInputType(int type) {
    return (type & (EditorInfo::TYPE_MASK_CLASS | EditorInfo::TYPE_TEXT_FLAG_MULTI_LINE))
           == (EditorInfo::TYPE_CLASS_TEXT | EditorInfo::TYPE_TEXT_FLAG_MULTI_LINE);
}

// Ported from Android TextView.setInputType (TextView.java:7793). Feasible pieces
// are wired in (password transformation + monospace typeface, single-line,
// suggestion-span strip); the two pieces needing the not-yet-ported
// inputmethod/KeyListener stack are left as comments for later.
void TextView::setInputType(int inputType) {
    createEditorIfNeeded();
    const bool wasPassword = isPasswordInputType(getInputType());
    const bool wasVisiblePassword = isVisiblePasswordInputType(getInputType());

    // --- Android's private setInputType(type, false): build a per-class KeyListener
    //     and store the type. TEXT→TextKeyListener, NUMBER→DigitsKeyListener;
    //     DATETIME/PHONE fall back to TextKeyListener until Date/Time/Dialer are
    //     ported (Phase 2). The cached getInstance singletons are stored without
    //     ownership (never deleted), matching Android.
    const int cls = inputType & EditorInfo::TYPE_MASK_CLASS;
    KeyListener* input = nullptr;
    if (cls == EditorInfo::TYPE_CLASS_TEXT) {
        const bool autoText = (inputType & EditorInfo::TYPE_TEXT_FLAG_AUTO_CORRECT) != 0;
        TextKeyListener::Capitalize cap = TextKeyListener::Capitalize::NONE;
        if ((inputType & EditorInfo::TYPE_TEXT_FLAG_CAP_CHARACTERS) != 0) {
            cap = TextKeyListener::Capitalize::CHARACTERS;
        } else if ((inputType & EditorInfo::TYPE_TEXT_FLAG_CAP_WORDS) != 0) {
            cap = TextKeyListener::Capitalize::WORDS;
        } else if ((inputType & EditorInfo::TYPE_TEXT_FLAG_CAP_SENTENCES) != 0) {
            cap = TextKeyListener::Capitalize::SENTENCES;
        }
        input = TextKeyListener::getInstance(autoText, cap);
    } else if (cls == EditorInfo::TYPE_CLASS_NUMBER) {
        const Locale customLocale = getCustomLocaleForKeyListenerOrNull();
        const Locale* locale = (customLocale == Locale()) ? nullptr : &customLocale;
        input = DigitsKeyListener::getInstance(
                    locale,
                    (inputType & EditorInfo::TYPE_NUMBER_FLAG_SIGNED) != 0,
                    (inputType & EditorInfo::TYPE_NUMBER_FLAG_DECIMAL) != 0);
        if (locale != nullptr) {
            // AOSP TextView.java:7967-7981: override type, if necessary for i18n.
            int newType = input->getInputType();
            const int newClass = newType & EditorInfo::TYPE_MASK_CLASS;
            if (newClass != EditorInfo::TYPE_CLASS_NUMBER) {
                // The class is different from the original class. So we need to override
                // 'inputType'. But we want to keep the password flag if it's there.
                if ((inputType & EditorInfo::TYPE_NUMBER_VARIATION_PASSWORD) != 0) {
                    newType |= EditorInfo::TYPE_TEXT_VARIATION_PASSWORD;
                }
                inputType = newType;
            }
        }
    } else if (cls == EditorInfo::TYPE_CLASS_DATETIME) {
        const Locale customLocale = getCustomLocaleForKeyListenerOrNull();
        const Locale* locale = (customLocale == Locale()) ? nullptr : &customLocale;
        switch (inputType & EditorInfo::TYPE_MASK_VARIATION) {
        case EditorInfo::TYPE_DATETIME_VARIATION_DATE:
            input = DateKeyListener::getInstance(locale);
            break;
        case EditorInfo::TYPE_DATETIME_VARIATION_TIME:
            input = TimeKeyListener::getInstance(locale);
            break;
        default:
            input = DateTimeKeyListener::getInstance(locale);
            break;
        }
        if (1/*mUseInternationalizedInput*/) {
            inputType = input->getInputType(); // Override type, if necessary for i18n.
        }
    } else if (cls == EditorInfo::TYPE_CLASS_PHONE) {
        input = DialerKeyListener::getInstance();
    } else {
        // TYPE_CLASS_DATETIME / TYPE_CLASS_PHONE / TYPE_NULL: DateKeyListener,
        // TimeKeyListener and DialerKeyListener are Phase 2; fall back to the
        // plain TextKeyListener for now.
        input = TextKeyListener::getInstance();
    }
    setKeyListener(input);
    // AOSP setInputType(type, direct) (TextView.java:8005): the swap came
    // from the input type, not from an explicit setKeyListener — the listener
    // is still locale-swappable.
    mListenerChanged = false;
    // AOSP setRawInputType seam: writes only mInputType — when the real
    // setRawInputType(int) is ported it must also ONLY write this field (no
    // listener rebuild, no mListenerChanged latch reset).
    mEditor->mInputType = inputType;

    const bool isPassword = isPasswordInputType(inputType);
    const bool isVisiblePassword = isVisiblePasswordInputType(inputType);
    if (isPassword) {
        setTransformationMethod(PasswordTransformationMethod::getInstance());
        setTypefaceFromAttrs(nullptr, std::string(), MONOSPACE, Typeface::NORMAL, -1);
    } else if (isVisiblePassword) {
        setTypefaceFromAttrs(nullptr, std::string(), MONOSPACE, Typeface::NORMAL, -1);
    } else if (wasPassword || wasVisiblePassword) {
        // not in password mode any more — restore the default typeface + drop masking
        setTypefaceFromAttrs(nullptr, std::string(), DEFAULT_TYPEFACE, Typeface::NORMAL, -1);
        setTransformationMethod(nullptr);
    }

    const bool singleLine = !isMultilineInputType(inputType);
    if (mSingleLine != singleLine) {
        // android-36 TextView.java:7827: changeMaxLength is TRUE — the
        // single-line LengthFilter (5000 cap) must install/retire on the
        // type change (the old false left programmatic single-line text
        // unclamped).
        applySingleLine(singleLine, !isPassword, true, true);
    }

    if (!isSuggestionsEnabled()) {
        // removeSuggestionSpans returns mText unchanged when it is already a
        // Spannable (mutated in place) — the only case reachable here, since
        // setKeyListener() above already wrapped mText into a SpannableStringBuilder.
        // Its return ownership is otherwise ambiguous: for an immutable Spanned
        // (SpannedString) it returns a NEW SpannableStringBuilder copy (owned). If
        // that ever happens, re-adopt the copy through setText so the old mText is
        // freed at a layout-safe point — a direct delete here would dangle mLayout,
        // which still references the old text until the next layout pass.
        // SpannableStringBuilder IS-A Editable, so setText's wrap branch won't copy.
        CharSequence* cleaned = removeSuggestionSpans(mText);
        if (cleaned != mText) {
            setText(cleaned, mBufferType);
        } else {
            setTextInternal(cleaned);
        }
    }

    // If this editor currently owns the IME, refresh the keyboard so its layout
    // follows the new input type. (Android: imm.restartInput(this); CDROID pushes
    // the type directly since there is no InputConnection for the IME to re-query.)
    InputMethodManager* imm = getInputMethodManager();
    if (imm != nullptr && imm->isActive(this)) {
        imm->setInputType(inputType);
    }
}

void TextView::setRawInputType(int inputType) {
    if (inputType == EditorInfo::TYPE_NULL && mEditor == nullptr) return;
    createEditorIfNeeded();
    mEditor->mInputType = inputType;
}

int TextView::getInputType()const {
    return mEditor ? mEditor->mInputType : EditorInfo::TYPE_NULL;
}

// android-36 TextView.java:3944-3952 / :3965-3970 — the @NonNull contract is
// a Preconditions NPE and the resId face an IAE on 0; the port's faces throw
// std::invalid_argument. Stored drawables are owned (compound-drawables
// convention: clear callback, delete the replaced one). The editor reload
// (mEditor.loadHandleDrawables) rides the unported render side.
/* android-36 TextView.java:3983-3986 (and the Left/:4031, Right/:4085
 * twins) — the @Nullable getters materialize lazily from the stored res id;
 * the ctor's attr read parked the theme defaults there. */
Drawable* TextView::getTextSelectHandle() const {
    if (mTextSelectHandle == nullptr && mTextSelectHandleRes != 0) {
        mTextSelectHandle = mContext->getDrawable(mTextSelectHandleRes);
    }
    return mTextSelectHandle;
}

Drawable* TextView::getTextSelectHandleLeft() const {
    if (mTextSelectHandleLeft == nullptr && mTextSelectHandleLeftRes != 0) {
        mTextSelectHandleLeft = mContext->getDrawable(mTextSelectHandleLeftRes);
    }
    return mTextSelectHandleLeft;
}

Drawable* TextView::getTextSelectHandleRight() const {
    if (mTextSelectHandleRight == nullptr && mTextSelectHandleRightRes != 0) {
        mTextSelectHandleRight = mContext->getDrawable(mTextSelectHandleRightRes);
    }
    return mTextSelectHandleRight;
}

void TextView::setTextSelectHandle(Drawable* textSelectHandle) {
    if (textSelectHandle == nullptr) {
        throw std::invalid_argument("The text select handle should not be null.");
    }
    if (mTextSelectHandle != nullptr) {
        mTextSelectHandle->setCallback(nullptr);
        delete mTextSelectHandle;
    }
    mTextSelectHandle = textSelectHandle;
    mTextSelectHandleRes = 0;
}

void TextView::setTextSelectHandle(int textSelectHandleRes) {
    if (textSelectHandleRes == 0) {
        throw std::invalid_argument(
                "The text select handle should be a valid drawable resource id.");
    }
    setTextSelectHandle(mContext->getDrawable(textSelectHandleRes));
}

void TextView::setTextSelectHandleLeft(Drawable* textSelectHandleLeft) {
    if (textSelectHandleLeft == nullptr) {
        throw std::invalid_argument("The left text select handle should not be null.");
    }
    if (mTextSelectHandleLeft != nullptr) {
        mTextSelectHandleLeft->setCallback(nullptr);
        delete mTextSelectHandleLeft;
    }
    mTextSelectHandleLeft = textSelectHandleLeft;
    mTextSelectHandleLeftRes = 0;
}

void TextView::setTextSelectHandleLeft(int textSelectHandleLeftRes) {
    if (textSelectHandleLeftRes == 0) {
        throw std::invalid_argument(
                "The text select left handle should be a valid drawable resource id.");
    }
    setTextSelectHandleLeft(mContext->getDrawable(textSelectHandleLeftRes));
}

void TextView::setTextSelectHandleRight(Drawable* textSelectHandleRight) {
    if (textSelectHandleRight == nullptr) {
        throw std::invalid_argument("The right text select handle should not be null.");
    }
    if (mTextSelectHandleRight != nullptr) {
        mTextSelectHandleRight->setCallback(nullptr);
        delete mTextSelectHandleRight;
    }
    mTextSelectHandleRight = textSelectHandleRight;
    mTextSelectHandleRightRes = 0;
}

void TextView::setTextSelectHandleRight(int textSelectHandleRightRes) {
    if (textSelectHandleRightRes == 0) {
        throw std::invalid_argument(
                "The text select right handle should be a valid drawable resource id.");
    }
    setTextSelectHandleRight(mContext->getDrawable(textSelectHandleRightRes));
}

PointerIcon* TextView::onResolvePointerIcon(MotionEvent& event, int pointerIndex) {
    // android-36 TextView.java:9576-9593.
    if (event.isFromSource(InputDevice::SOURCE_MOUSE)) {
        if (mSpannable != nullptr && mLinksClickable) {
            const float x = event.getX(pointerIndex);
            const float y = event.getY(pointerIndex);
            const int offset = getOffsetForPosition(x, y);
            auto clickables = mSpannable->getSpans(offset, offset,
                    make_span_filter<ClickableSpan>());
            if (!clickables.empty()) {
                return PointerIcon::getSystemIcon(mContext, PointerIcon::TYPE_HAND);
            }
        }
        if (isTextSelectable() || isTextEditable()) {
            return PointerIcon::getSystemIcon(mContext, PointerIcon::TYPE_TEXT);
        }
    }
    return View::onResolvePointerIcon(event, pointerIndex);
}

void TextView::setInputExtras(int xmlResId) {
    // android-36 TextView.java:8414-8422 — parse the <input-extras> XML into
    // a fresh bundle. AOSP hands getXml's null parser straight to
    // parseBundleExtras and NPEs; the port throws instead.
    createEditorIfNeeded();
    auto parser = getContext()->getResources().getXml(xmlResId);
    if (parser == nullptr) {
        throw std::invalid_argument("invalid input extras xml resource");
    }
    mEditor->createInputContentTypeIfNeeded();
    delete mEditor->mInputContentType->extras;   // AOSP GCs the replaced bundle
    mEditor->mInputContentType->extras = new Bundle();
    getContext()->getResources().parseBundleExtras(*parser,
            *mEditor->mInputContentType->extras);
}

Bundle* TextView::getInputExtras(bool create) {
    // android-36 TextView.java:8431-8445.
    if (mEditor == nullptr && !create) return nullptr;
    createEditorIfNeeded();
    if (mEditor->mInputContentType == nullptr) {
        if (!create) return nullptr;
        mEditor->createInputContentTypeIfNeeded();
    }
    if (mEditor->mInputContentType->extras == nullptr) {
        if (!create) return nullptr;
        mEditor->mInputContentType->extras = new Bundle();
    }
    return mEditor->mInputContentType->extras;
}

void TextView::setOnEditorActionListener(const OnEditorActionListener& l) {
    // android-36 TextView.java:8288-8291.
    createEditorIfNeeded();
    mEditor->createInputContentTypeIfNeeded();
    mEditor->mInputContentType->onEditorActionListener = l;
}

void TextView::setImeActionLabel(CharSequence* label, int actionId) {
    // android-36 TextView.java:8153-8159 — the label is borrowed (AOSP
    // aliases the caller's reference).
    createEditorIfNeeded();
    mEditor->createInputContentTypeIfNeeded();
    mEditor->mInputContentType->imeActionLabel = label;
    mEditor->mInputContentType->imeActionId = actionId;
}

CharSequence* TextView::getImeActionLabel() const {
    if (mEditor == nullptr) return nullptr;
    return mEditor->mInputContentType ? mEditor->mInputContentType->imeActionLabel : nullptr;
}

int TextView::getImeActionId() const {
    if (mEditor == nullptr || mEditor->mInputContentType == nullptr) return 0;
    return mEditor->mInputContentType->imeActionId;
}

void TextView::setPrivateImeOptions(const std::string& type) {
    // android-36 TextView.java:8306-8309 — null clears (empty string here).
    createEditorIfNeeded();
    mEditor->createInputContentTypeIfNeeded();
    mEditor->mInputContentType->privateImeOptions = type;
}

std::string TextView::getPrivateImeOptions() const {
    if (mEditor == nullptr || mEditor->mInputContentType == nullptr) return std::string();
    return mEditor->mInputContentType->privateImeOptions;
}

std::vector<URLSpan*> TextView::getUrls() const {
    // android-36 TextView.java:5837-5840 — all URLSpans over the text; a
    // plain (non-Spanned) buffer has none.
    std::vector<URLSpan*> urls;
    if (mText == nullptr) return urls;
    Spanned* spanned = dynamic_cast<Spanned*>(mText);
    if (spanned == nullptr) return urls;
    for (const ParcelableSpan* s : spanned->getSpans(0, (int) mText->length(),
            make_span_filter<URLSpan>())) {
        // AOSP hands back the stored spans; the span object itself is not
        // const (getSpans' const is container-side).
        urls.push_back(const_cast<URLSpan*>(dynamic_cast<const URLSpan*>(s)));
    }
    return urls;
}

MovementMethod* TextView::getDefaultMovementMethod() const {
    // android-36 TextView.java:9140-9142 — the base has none.
    return nullptr;
}

void TextView::onEditorAction(int actionCode) {    // AOSP TextView.onEditorAction(actionCode): listener first, then the
    // default NEXT/PREVIOUS/DONE handling, else an ENTER key pair flagged
    // EDITOR_ACTION dispatched from the IME (the insert/advance logic lives in
    // onKeyUp). Event times are zero -- no handler consults them.
    Editor::InputContentType* ict = (mEditor != nullptr) ? mEditor->mInputContentType : nullptr;
    if (ict != nullptr) {
        if (ict->onEditorActionListener) {
            // Android hands the listener a null KeyEvent; the CDROID listener
            // signature takes a reference, so stand in a synthetic soft-keyboard
            // ENTER up-event flagged EDITOR_ACTION.
            KeyEvent event;
            event.initialize(0, InputDevice::SOURCE_KEYBOARD, 0, KeyEvent::ACTION_UP,
                    KeyEvent::FLAG_SOFT_KEYBOARD | KeyEvent::FLAG_EDITOR_ACTION,
                    KeyEvent::KEYCODE_ENTER, 0, 0, 0, 0, 0);
            if (ict->onEditorActionListener(*this, actionCode, event)) {
                return;
            }
        }
        // Default handling (AOSP): NEXT/PREVIOUS advance focus, DONE hides the IME.
        if (actionCode == EditorInfo::IME_ACTION_NEXT) {
            View* v = focusSearch(View::FOCUS_FORWARD);
            if (v != nullptr && !v->requestFocus(View::FOCUS_FORWARD)) {
                LOGE("focus search returned a view that wasn't able to take focus!");
            }
            return;
        } else if (actionCode == EditorInfo::IME_ACTION_PREVIOUS) {
            View* v = focusSearch(View::FOCUS_BACKWARD);
            if (v != nullptr && !v->requestFocus(View::FOCUS_BACKWARD)) {
                LOGE("focus search returned a view that wasn't able to take focus!");
            }
            return;
        } else if (actionCode == EditorInfo::IME_ACTION_DONE) {
            InputMethodManager* imm = getInputMethodManager();
            if (imm != nullptr) {
                imm->hideSoftInputFromWindow(this, 0);
            }
            return;
        }
    }
    const int flags = KeyEvent::FLAG_SOFT_KEYBOARD | KeyEvent::FLAG_KEEP_TOUCH_MODE
            | KeyEvent::FLAG_EDITOR_ACTION;
    KeyEvent down, up;
    down.initialize(0, InputDevice::SOURCE_KEYBOARD, 0, KeyEvent::ACTION_DOWN, flags,
            KeyEvent::KEYCODE_ENTER, 0, 0, 0, 0, 0);
    up.initialize(0, InputDevice::SOURCE_KEYBOARD, 0, KeyEvent::ACTION_UP, flags,
            KeyEvent::KEYCODE_ENTER, 0, 0, 0, 0, 0);
    dispatchKeyEvent(down);
    dispatchKeyEvent(up);
}

int TextView::getImeOptions() const {
    return (mEditor != nullptr) && (mEditor->mInputContentType != nullptr)
           ? mEditor->mInputContentType->imeOptions : EditorInfo::IME_NULL;
}

void TextView::setImeOptions(int imeOptions) {
    createEditorIfNeeded();
    mEditor->createInputContentTypeIfNeeded();
    mEditor->mInputContentType->imeOptions = imeOptions;
}

// Android TextView.setImeHintLocales / getImeHintLocales (TextView.java:8460/8477).
void TextView::setImeHintLocales(const LocaleList& hintLocales) {
    createEditorIfNeeded();
    mEditor->createInputContentTypeIfNeeded();
    mEditor->mInputContentType->imeHintLocales = hintLocales;
    // AOSP (TextView.java:8465): also swap the KeyListener's locale when
    // input is internationalized (always on here — CDROID has a single,
    // current API level).
    if (hintLocales.isEmpty()) {
        changeListenerLocaleTo(nullptr);
    } else {
        const Locale first = mEditor->mInputContentType->imeHintLocales.get(0);
        changeListenerLocaleTo(&first);
    }
}

LocaleList TextView::getImeHintLocales() const {
    if (mEditor == nullptr) return LocaleList::getEmptyLocaleList();
    if (mEditor->mInputContentType == nullptr) return LocaleList::getEmptyLocaleList();
    return mEditor->mInputContentType->imeHintLocales;
}

// AOSP TextView.changeListenerLocaleTo (TextView.java:4577).
void TextView::changeListenerLocaleTo(const Locale* locale) {
    if (mListenerChanged) {
        // If a listener has been explicitly set, don't change it. We may break something.
        return;
    }
    // The following null check is not absolutely necessary since all calling points of
    // changeListenerLocaleTo() guarantee a non-null mEditor at the moment. But this is left
    // here in case others would want to call this method in the future.
    if (mEditor != nullptr) {
        KeyListener* listener = mEditor->mKeyListener;
        if (dynamic_cast<DigitsKeyListener*>(listener) != nullptr) {
            listener = DigitsKeyListener::getInstance(locale, dynamic_cast<DigitsKeyListener*>(listener));
        } else if (dynamic_cast<DateKeyListener*>(listener) != nullptr) {
            listener = DateKeyListener::getInstance(locale);
        } else if (dynamic_cast<TimeKeyListener*>(listener) != nullptr) {
            listener = TimeKeyListener::getInstance(locale);
        } else if (dynamic_cast<DateTimeKeyListener*>(listener) != nullptr) {
            listener = DateTimeKeyListener::getInstance(locale);
        } else {
            return;
        }
        const bool wasPasswordType = isPasswordInputType(mEditor->mInputType);
        setKeyListenerOnly(listener);
        setInputTypeFromEditor();
        if (wasPasswordType) {
            const int newInputClass = mEditor->mInputType & EditorInfo::TYPE_MASK_CLASS;
            if (newInputClass == EditorInfo::TYPE_CLASS_TEXT) {
                mEditor->mInputType |= EditorInfo::TYPE_TEXT_VARIATION_PASSWORD;
            } else if (newInputClass == EditorInfo::TYPE_CLASS_NUMBER) {
                mEditor->mInputType |= EditorInfo::TYPE_NUMBER_VARIATION_PASSWORD;
            }
        }
    }
}

// AOSP TextView.getCustomLocaleForKeyListenerOrNull (TextView.java:7933).
Locale TextView::getCustomLocaleForKeyListenerOrNull() {
    // AOSP gates on mUseInternationalizedInput (targetSdk >= O); CDROID has a
    // single current API level, so the gate is always on (as setInputType does).
    const LocaleList locales = getImeHintLocales();
    if (locales.isEmpty()) {
        // If the application does not explicitly specify IME hint locale, also stick to the
        // previous behavior. (Java null → the empty Locale.)
        return Locale();
    }
    return mEditor->mInputContentType->imeHintLocales.get(0);
}

// AOSP TextView.getTextServicesLocale(boolean) (TextView.java:13690).
Locale TextView::getTextServicesLocale(bool allowNullLocale) {
    // Start fetching the text services locale asynchronously.
    updateTextServicesLocaleAsync();
    // If !allowNullLocale and there is no cached text services locale, just return the default
    // locale.
    if (!mHasSpellCheckerLocale && !allowNullLocale) {
        return Locale::getDefault();
    }
    return mSpellCheckerLocaleCache;
}

// AOSP TextView.getTextServicesLocale() (TextView.java:13819).
Locale TextView::getTextServicesLocale() {
    return getTextServicesLocale(false /* allowNullLocale */);
}

// AOSP TextView.getSpellCheckerLocale() (TextView.java:13858).
Locale TextView::getSpellCheckerLocale() {
    return getTextServicesLocale(true /* allowNullLocale */);
}

// AOSP updateTextServicesLocaleAsync (TextView.java:13875) posts to
// AsyncTask's serial executor; the work is a no-op without a
// TextServicesManager (below), so it runs inline.
void TextView::updateTextServicesLocaleAsync() {
    updateTextServicesLocaleLocked();
}

// AOSP updateTextServicesLocaleLocked (TextView.java:13883) caches the spell
// checker subtype's locale from TextServicesManager. CDROID has no
// text-services subsystem, so the cache stays null — the value AOSP caches
// with no spell checker subtype configured.
void TextView::updateTextServicesLocaleLocked() {
}

// AOSP TextView.set/getMinimumFontMetrics (TextView.java:5057/5069,
// FLAG_FIX_LINE_HEIGHT_FOR_LOCALE). Java stores the caller's reference; the
// C++ port keeps an owned copy.
void TextView::setMinimumFontMetrics(const Paint::FontMetrics* minimumFontMetrics) {
    if (minimumFontMetrics != nullptr) {
        mMinimumFontMetrics.reset(new Paint::FontMetrics(*minimumFontMetrics));
    } else {
        mMinimumFontMetrics.reset();
    }
}

const Paint::FontMetrics* TextView::getMinimumFontMetrics() const {
    return mMinimumFontMetrics.get();
}

// AOSP TextView.isLocalePreferredLineHeightForMinimumUsed (TextView.java:5090).
bool TextView::isLocalePreferredLineHeightForMinimumUsed() const {
    return mUseLocalePreferredLineHeightForMinimum;
}

// AOSP TextView.setLocalePreferredLineHeightForMinimumUsed (TextView.java:5110).
void TextView::setLocalePreferredLineHeightForMinimumUsed(bool flag) {
    mUseLocalePreferredLineHeightForMinimum = flag;
}

// AOSP TextView.getResolvedMinimumFontMetrics (TextView.java:10916).
Paint::FontMetrics* TextView::getResolvedMinimumFontMetrics() {
    if (mMinimumFontMetrics != nullptr) {
        return mMinimumFontMetrics.get();
    }
    if (!mUseLocalePreferredLineHeightForMinimum) {
        return nullptr;
    }

    if (mLocalePreferredFontMetrics == nullptr) {
        mLocalePreferredFontMetrics.reset(new Paint::FontMetrics());
    }
    mTextPaint.getFontMetricsForLocale(*mLocalePreferredFontMetrics);
    return mLocalePreferredFontMetrics.get();
}

// Android TextView.isAnyPasswordInputType (TextView.java:7862).
bool TextView::isAnyPasswordInputType() const {
    const int t = getInputType();
    return isPasswordInputType(t) || isVisiblePasswordInputType(t);
}

bool TextView::isSuggestionsEnabled()const {
    if(mEditor ==nullptr)return false;
    if ((mEditor->mInputType & InputType::TYPE_MASK_CLASS) != InputType::TYPE_CLASS_TEXT) {
        return false;
    }
    if ((mEditor->mInputType & InputType::TYPE_TEXT_FLAG_NO_SUGGESTIONS) > 0) return false;
    const int variation = mEditor->mInputType & EditorInfo::TYPE_MASK_VARIATION;
    return (variation == EditorInfo::TYPE_TEXT_VARIATION_NORMAL
            || variation == EditorInfo::TYPE_TEXT_VARIATION_EMAIL_SUBJECT
            || variation == EditorInfo::TYPE_TEXT_VARIATION_LONG_MESSAGE
            || variation == EditorInfo::TYPE_TEXT_VARIATION_SHORT_MESSAGE
            || variation == EditorInfo::TYPE_TEXT_VARIATION_WEB_EDIT_TEXT);;
}

void TextView::stopTextActionMode() {
    if (mEditor != nullptr) {
        mEditor->stopTextActionMode();
    }
}

bool TextView::canCut()const {
    // Mirrors android.widget.TextView.canCut: copy conditions + editable text.
    return canCopy() && (dynamic_cast<Editable*>(mText) != nullptr);
}

bool TextView::canCopy()const {
    if (hasPasswordTransformationMethod()) {
        return false;
    }

    if (mText->length() > 0 && hasSelection() && mEditor != nullptr) {
        return true;
    }

    return false;
}

bool TextView::canReplace()const {
    if (hasPasswordTransformationMethod()) {
        return false;
    }

    return (mText->length() > 0) && dynamic_cast<Editable*>(mText) && (mEditor != nullptr)
           && isSuggestionsEnabled() /*&& mEditor->shouldOfferToShowSuggestions()*/;
}

bool TextView::canPaste()const {
    return (dynamic_cast<Editable*>(mText)
            && (mEditor != nullptr) && (mEditor->mKeyListener != nullptr)
            && (getSelectionStart() >= 0) && (getSelectionEnd() >= 0)
            && ClipboardManager::getInstance().hasPrimaryClip());
}

// AOSP TextView.canPasteAsPlainText (TextView.java:15698): canPaste() plus a
// ClipDescription check (offers "paste as plain text" only for styled/HTML
// clips). The port's clipboard has no styled-text marking yet, so the item
// stays hidden.
bool TextView::canPasteAsPlainText()const {
    return false;
}

bool TextView::canSelectText() const {
    return mText->length() != 0 && (mEditor != nullptr) && mEditor->hasSelectionController();
}

bool TextView::canSelectAllText()const {
    return canSelectText() && !hasPasswordTransformationMethod()
           && !(getSelectionStart() == 0 && getSelectionEnd() == mText->length());
}

bool TextView::selectAllText() {
    if (mEditor != nullptr) {
        // Hide the toolbar before changing the selection to avoid flickering.
        //hideFloatingToolbar(FLOATING_TOOLBAR_SELECT_ALL_REFRESH_DELAY);
    }
    const int length = mText->length();
    if (mSpannable) Selection::setSelection(mSpannable, 0, length);
    return length > 0;
}

// Mirrors AOSP TextView.onKeyShortcut (TextView.java:13504): Ctrl-only shortcuts.
// X/C/V ride the clipboard; A (select all) is the native terminus of the
// agent's clear chain (input keycombination 113 29).
bool TextView::onKeyShortcut(int keyCode, KeyEvent& event) {
    if (KeyEvent::metaStateHasModifiers(event.getMetaState(), KeyEvent::META_CTRL_ON)) {
        switch (keyCode) {
        case KeyEvent::KEYCODE_A:
            if (canSelectText()) {
                return onTextContextMenuItem(ID_SELECT_ALL);
            }
            break;
        case KeyEvent::KEYCODE_X:
            if (isFocused() && canCut()) {
                return onTextContextMenuItem(ID_CUT);
            }
            break;
        case KeyEvent::KEYCODE_C:
            if (isFocused() && canCopy()) {
                return onTextContextMenuItem(ID_COPY);
            }
            break;
        case KeyEvent::KEYCODE_V:
            if (isFocused() && canPaste()) {
                return onTextContextMenuItem(ID_PASTE);
            }
            break;
        default:
            break;   // Z/Y: undo/redo not ported, fall to super
        }
    }
    return View::onKeyShortcut(keyCode, event);
}

// Mirrors AOSP TextView.onTextContextMenuItem (TextView.java:15200). UNDO/
// REDO/REPLACE/SHARE/AUTOFILL stay unported; copy/cut/paste ride the
// ClipboardManager now.
bool TextView::onTextContextMenuItem(int id) {
    int min = 0;
    int max = mText->length();

    if (isFocused()) {
        const int selStart = getSelectionStart();
        const int selEnd = getSelectionEnd();
        min = std::max(0, std::min(selStart, selEnd));
        max = std::max(0, std::max(selStart, selEnd));
    }

    switch (id) {
    case ID_SELECT_ALL: {
        const bool hadSelection = hasSelection();
        selectAllText();
        if (mEditor && hadSelection) mEditor->invalidateTextActionMode();
        return true;
    }
    case ID_PASTE:
        paste(true /* withFormatting */);
        return true;
    case ID_PASTE_AS_PLAIN_TEXT:
        paste(false /* plain */);
        return true;
    case ID_CUT: {
        ClipData* cutData = ClipData::newPlainText(std::string(),
                getTransformedText(min, max));
        if (setPrimaryClip(cutData)) {
            Editable* editable = dynamic_cast<Editable*>(mText);
            if (editable) editable->Delete(min, max);
        }
        delete cutData;
        if (mEditor) mEditor->stopTextActionMode();
        return true;
    }
    case ID_COPY: {
        const int selStart = getSelectionStart();
        const int selEnd = getSelectionEnd();
        min = std::max(0, std::min(selStart, selEnd));
        max = std::max(0, std::max(selStart, selEnd));
        ClipData* copyData = ClipData::newPlainText(std::string(),
                getTransformedText(min, max));
        if (setPrimaryClip(copyData)) {
            if (mEditor) mEditor->stopTextActionMode();
        }
        delete copyData;
        return true;
    }
    default:
        return false;
    }
}

// TextView.java:15288: the transformed selection (password masks etc.).
CharSequence* TextView::getTransformedText(int start, int end) {
    if (mTransformed == nullptr) return nullptr;
    return mTransformed->subSequence(start, end);
}

// TextView.java:15764: set + remember the last cut/copy time (paste's
// "don't re-paste what you just cut" gate reads it).
bool TextView::setPrimaryClip(ClipData* clip) {
    ClipboardManager::getInstance().setPrimaryClip(*clip);
    return true;
}

// TextView.java:15737: paste applies the primary clip into the Editable at
// the selection. The AOSP ContentInfo/performReceiveContent pipeline is not
// ported, so the clip's text splices directly (withFormatting collapses to
// plain text until the styled-clip face lands).
/* android-36 TextView.java:10233 — the IME pushes what it is editing. A full
 * push replaces the text; a partial one (partialStartOffset >= 0) replaces just
 * the covered range, and when the range already matches the pushed text only the
 * spans are relocated (TextUtils.copySpansFrom with the range's offset). The
 * selection is clamped into range afterwards (Java: clients are not trusted).
 * FLAG_SELECTING rides MetaKeyKeyListener.start/stopSelecting, which the port
 * does not carry — the flag arm is recorded here instead of half-implemented. */
void TextView::setExtractedText(ExtractedText* text) {
    if (text == nullptr) return;
    Editable* content = getEditableText();
    if (text->text != nullptr) {
        if (content == nullptr) {
            /* setText takes ownership of the CharSequence, but the IME's text is
             * borrowed (Java reference semantics) — hand it an owned copy, span
             * preserving when the pushed text is Spanned. */
            CharSequence* owned = nullptr;
            if (dynamic_cast<const Spanned*>(text->text) != nullptr) {
                owned = new SpannableString(text->text, /*ignoreNoCopySpan=*/true);
            } else {
                owned = text->text->toString();
            }
            setText(owned, BufferType::EDITABLE);
        } else {
            int start = 0;
            int end = (int) content->length();
            if (text->partialStartOffset >= 0) {
                const int N = (int) content->length();
                start = std::min(text->partialStartOffset, N);
                end = std::min(text->partialEndOffset, N);
            }
            removeParcelableSpans(content, start, end);
            CharSequence* covered = content->subSequence(start, end);
            const bool same = (covered != nullptr) && TextUtils::equals(covered, text->text);
            delete covered;
            if (same) {
                if (Spanned* spanSource = dynamic_cast<Spanned*>(text->text)) {
                    TextUtils::copySpansFrom(spanSource, 0, end - start,
                            make_span_filter<ParcelableSpan>(), content, start);
                }
            } else {
                content->replace(start, end, *text->text);
            }
        }
    }

    Spannable* sp = dynamic_cast<Spannable*>(&getText());
    if (sp != nullptr) {
        const int N = (int) sp->length();
        int start = std::max(0, std::min(text->selectionStart, N));
        int end = std::max(0, std::min(text->selectionEnd, N));
        Selection::setSelection(sp, start, end);
    }
    setHintInternal(text->hint);
}

void TextView::paste(bool withFormatting) {
    const ClipData* clip = ClipboardManager::getInstance().getPrimaryClip();
    if (clip == nullptr || clip->getItemCount() == 0) return;
    Editable* editable = dynamic_cast<Editable*>(mText);
    if (editable == nullptr) return;
    /* withFormatting asks for the styled face (ClipData.coerceToStyledText,
     * ClipData.java:568): the clip's CharSequence is spliced with its spans
     * intact, so a URLSpan copied out round-trips. The plain face goes through
     * coerceToText and loses them — that is the paste-as-plain-text contract
     * the CTS withAndWithoutStyle case asserts. */
    CharSequence* pasted = withFormatting
            ? clip->getItemAt(0).coerceToStyledText(nullptr)
            : clip->getItemAt(0).coerceToText(nullptr);
    if (pasted == nullptr) return;
    /* The plain face converts to a span-free String. AOSP rides
     * performReceiveContent(FLAG_CONVERT_TO_PLAIN_TEXT), which strips the
     * spans before the insert; coerceToText alone hands back the clip's
     * Spanned, so paste-as-plain-text would keep a URLSpan (the CTS
     * withAndWithoutStyle arm asserts it is gone). */
    CharSequence* inserted = pasted;
    if (!withFormatting) {
        inserted = pasted->toString();
        delete pasted;
        if (inserted == nullptr) return;
    }
    const int min = std::max(0, getSelectionStart());
    const int max = std::max(0, getSelectionEnd());
    const int pastedLength = inserted->length();
    editable->replace(min, max, *inserted);
    delete inserted;
    if (mSpannable) Selection::setSelection(mSpannable, min + pastedLength);
}

// Mirrors AOSP TextView.performLongClick: super(View.performLongClick) + forward to Editor.
// Long-press text selection (word-select / insertion ActionMode) belongs to
// Editor, not TextView (AGENTS.md layering).
bool TextView::performLongClick() {
    bool handled = View::performLongClick();
    if (mEditor != nullptr) {
        mEditor->performLongClick(handled);
    }
    return handled;
}

// Android public API — delegate to Editor when editable. (Faithful A34 ports.)
int TextView::getOffsetForPosition(float x, float y) {
    if (getLayout() == nullptr) return -1;
    const int line = getLineAtCoordinate(y);
    const int offset = getOffsetAtCoordinate(line, x);
    return offset;
}

float TextView::convertToLocalHorizontalCoordinate(float x) {
    x -= getTotalPaddingLeft();
    // Clamp the position to inside of the view.
    x = std::max(0.0f, x);
    x = std::min((float)getWidth() - getTotalPaddingRight() - 1, x);
    x += getScrollX();
    return x;
}

int TextView::getLineAtCoordinate(float y) {
    y -= getTotalPaddingTop();
    // Clamp the position to inside of the view.
    y = std::max(0.0f, y);
    y = std::min((float)getHeight() - getTotalPaddingBottom() - 1, y);
    y += getScrollY();
    return getLayout()->getLineForVertical((int) y);
}

int TextView::getLineAtCoordinateUnclamped(float y) {
    y -= getTotalPaddingTop();
    y += getScrollY();
    return getLayout()->getLineForVertical((int) y);
}

int TextView::getOffsetAtCoordinate(int line, float x) {
    x = convertToLocalHorizontalCoordinate(x);
    const int offset = getLayout()->getOffsetForHorizontal(line, x);
    return transformedToOriginal(offset, OffsetMapping::MAP_STRATEGY_CURSOR);
}

void TextView::setCursorVisible(bool visible) {
    mCursorVisibleFromAttr = visible;
    updateCursorVisibleInternal();
}

void TextView::updateCursorVisibleInternal()  {
    bool visible = mCursorVisibleFromAttr && !mImeIsConsumingInput;
    if (visible && mEditor == nullptr) return; // visible is the default value with no edit data
    createEditorIfNeeded();
    if (mEditor->mCursorVisible != visible) {
        mEditor->mCursorVisible = visible;
        invalidate();

        mEditor->makeBlink();

        // InsertionPointCursorController depends on mCursorVisible
        mEditor->prepareCursorControllers();
    }
}

bool TextView::isCursorVisible()const {
    // AOSP TextView.java:12628-12631: true is the default value with no
    // editor (the old port-side `: false` inverted the default and failed
    // the CTS AccessCursorVisible first arm).
    return mEditor ? mEditor->isCursorVisible() : true;
}

bool TextView::isCursorVisibleFromAttr() const {
    return mCursorVisibleFromAttr;
}

void TextView::setShowSoftInputOnFocus(bool show) {
    createEditorIfNeeded();
    mEditor->mShowSoftInputOnFocus = show;
}

bool TextView::getShowSoftInputOnFocus()const {
    return mEditor==nullptr||mEditor->mShowSoftInputOnFocus;
}

void TextView::setSelectAllOnFocus(bool selectAllOnFocus) {
    createEditorIfNeeded();
    mEditor->mSelectAllOnFocus = selectAllOnFocus;
    if(selectAllOnFocus && (dynamic_cast<Spannable*>(mText)==nullptr)) {
        setText(mText,BufferType::SPANNABLE);
    }
}

void TextView::removeParcelableSpans(Spannable* spannable, int start, int end) {
    auto spans = spannable->getSpans(start, end, make_span_filter<ParcelableSpan>());
    int i = spans.size();
    while (i > 0) {
        i--;
        spannable->removeSpan(spans[i]);
    }
}

void TextView::beginBatchEdit() {
    if (mEditor) mEditor->beginBatchEdit();
}

void TextView::endBatchEdit() {
    if (mEditor) mEditor->endBatchEdit();
}

void TextView::onBeginBatchEdit() {
    // intentionally empty
}

void TextView::onEndBatchEdit() {
    // intentionally empty
}

bool TextView::onPrivateIMECommand(const std::string,const Bundle*) {
    return false;
}

int TextView::getTotalPaddingLeft() {
    return getCompoundPaddingLeft();
}

/**
 * Returns the total right padding of the view, including the right
 * Drawable if any.
 */
int TextView::getTotalPaddingRight() {
    return getCompoundPaddingRight();
}

/**
 * Returns the total start padding of the view, including the start
 * Drawable if any.
 */
int TextView::getTotalPaddingStart() {
    return getCompoundPaddingStart();
}

/**
 * Returns the total end padding of the view, including the end
 * Drawable if any.
 */
int TextView::getTotalPaddingEnd() {
    return getCompoundPaddingEnd();
}

int TextView::getTotalPaddingTop() {
    return getExtendedPaddingTop() + getVerticalOffset(true);
}

int TextView::getTotalPaddingBottom() {
    return getExtendedPaddingBottom() + getBottomVerticalOffset(true);
}

int TextView::getSelectionStart()const {
    return Selection::getSelectionStart(mText);
}

int TextView::getSelectionEnd()const {
    return Selection::getSelectionEnd(mText);
}

int TextView::getSelectionStartTransformed() const {
    const int start = getSelectionStart();
    if (start < 0) return start;
    return originalToTransformed(start, OffsetMapping::MAP_STRATEGY_CURSOR);
}

int TextView::getSelectionEndTransformed() const {
    const int end = getSelectionEnd();
    if (end < 0) return end;
    return originalToTransformed(end, OffsetMapping::MAP_STRATEGY_CURSOR);
}

bool TextView::hasSelection()const {
    const int selectionStart = getSelectionStart();
    const int selectionEnd = getSelectionEnd();
    /* android-36 TextView.java: hasSelection() is "start >= 0 && start != end".
     * The old extra `selectionEnd > 0` guard hid every selection that ENDS at
     * 0 — i.e. any reversed (right-to-left) selection — so canCopy()/canCut()
     * refused them and the copy never reached the clipboard. */
    return (selectionStart >= 0) && (selectionStart != selectionEnd);
}

bool TextView::hasOverlappingRendering()const {
    // horizontal fading edge causes SaveLayerAlpha, which doesn't support alpha modulation
    return ((getBackground() != nullptr && getBackground()->getCurrent() != nullptr)
            || mSpannable != nullptr || hasSelection() || isHorizontalFadingEdgeEnabled()
            || mShadowColor != 0);
}

std::string TextView::getSelectedText()const {
    if (!hasSelection()) {
        return std::string();
    }
    const int start = getSelectionStart();
    const int end = getSelectionEnd();
    const int lo = std::min(start, end);
    const int hi = std::max(start, end);
    // Offsets are in char16 units; use subSequence (not UTF-8 substr) to stay correct.
    CharSequence* sub = mText->subSequence(lo, hi);
    std::string result = sub ? sub->toUTF8() : std::string();
    if (sub && sub != mText) delete sub;
    return result;
}

void TextView::setAllCaps(bool allCaps) {
    if (allCaps) {
        setTransformationMethod(new AllCapsTransformationMethod(getContext()));
    } else {
        setTransformationMethod(nullptr);
    }
}

bool TextView::isAllCaps() const {
    TransformationMethod* method = getTransformationMethod();
    return (method != nullptr) && dynamic_cast<AllCapsTransformationMethod*>(method);
}

void TextView::setSingleLine(bool singleLine) {
    setInputTypeSingleLine(singleLine);
    applySingleLine(singleLine,true,true,true);
}

void TextView::setInputTypeSingleLine(bool singleLine) {
    if ((mEditor != nullptr)
            && ((mEditor->mInputType & EditorInfo::TYPE_MASK_CLASS)
                == EditorInfo::TYPE_CLASS_TEXT)) {
        if (singleLine) {
            mEditor->mInputType &= ~EditorInfo::TYPE_TEXT_FLAG_MULTI_LINE;
        } else {
            mEditor->mInputType |= EditorInfo::TYPE_TEXT_FLAG_MULTI_LINE;
        }
    }
}

void TextView::setBreakStrategy(int breakStrategy) {
    mBreakStrategy = breakStrategy;
    if (mLayout != nullptr) {
        nullLayouts();
        requestLayout();
        invalidate();
    }
}

int TextView::getBreakStrategy()const {
    return mBreakStrategy;
}

void TextView::setHyphenationFrequency(int hyphenationFrequency) {
    mHyphenationFrequency = hyphenationFrequency;
    if (mLayout != nullptr) {
        nullLayouts();
        requestLayout();
        invalidate();
    }
}

int TextView::getHyphenationFrequency() const {
    return mHyphenationFrequency;
}

void TextView::setAutoLinkMask(int mask) {
    mAutoLinkMask = mask;
}

int TextView::getAutoLinkMask() const {
    return mAutoLinkMask;
}

void TextView::setLinksClickable(bool whether) {
    mLinksClickable = whether;
}

bool TextView::getLinksClickable() const {
    return mLinksClickable;
}

// Ported from Android TextView.setKeyListener. Stores the listener (no ownership:
// cached getInstance singletons are never deleted, matching Android; a caller-
// supplied listener is held by reference, also like Android). The focusable
// fix-up (fixFocusableAndClickableSettings) and registering the listener as a
// SpanWatcher are deferred — EditText is already focusable, and the SpanWatcher
// behavior only matters for the (deferred) dead-key ACTIVE span.
void TextView::setKeyListener(KeyListener* input) {
    mListenerChanged= true;
    setKeyListenerOnly(input);
    fixFocusableAndClickableSettings();
    if (input != nullptr) {
        createEditorIfNeeded();
        setInputTypeFromEditor();
    } else {
        if (mEditor != nullptr) mEditor->mInputType = EditorInfo::TYPE_NULL;
    }

    InputMethodManager* imm = getInputMethodManager();
    if (imm != nullptr) imm->restartInput(this);
}

KeyListener* TextView::getKeyListener() const {
    return mEditor==nullptr?nullptr:mEditor->mKeyListener;
}

void TextView::setInputTypeFromEditor() {
    try {
        mEditor->mInputType = mEditor->mKeyListener->getInputType();
    } catch (std::exception& e) {
        mEditor->mInputType = EditorInfo::TYPE_CLASS_TEXT;
    }
    // Change inputType, without affecting transformation.
    // No need to applySingleLine since mSingleLine is unchanged.
    setInputTypeSingleLine(mSingleLine);
}

void TextView::setKeyListenerOnly(KeyListener* input) {
    if (mEditor == nullptr && input == nullptr) return; // null is the default value

    createEditorIfNeeded();
    if (mEditor->mKeyListener != input) {
        mEditor->mKeyListener = input;
        if (input != nullptr && (dynamic_cast<Editable*>(mText)==nullptr)) {
            setText(mText);
        }
        setFilters(dynamic_cast<Editable*>(mText), mFilters);
    }
}

void TextView::setFilters(const std::vector<InputFilter*>& filters) {
    // Free the LengthFilter entries being replaced. The Editable only borrows
    // mFilters (SpannableStringBuilder::m_filters is never deleted); TextView
    // owns the LengthFilter instances it new'd (ctor / prior setFilters), so
    // drop them before overwriting. Singleton filters and the
    // mSingleLineLengthFilter member alias are skipped (the member is freed in
    // ~TextView / applySingleLine's else branch).
    // Borrowed filters are never freed (AOSP GC; see ~TextView note).
    mFilters = filters;

    Editable* editable = dynamic_cast<Editable*>(mText);
    if (editable != nullptr) {
        setFilters(editable, mFilters);
    }
}

// Sets the filters on the Editable, prepending the key listener when it is itself an
// InputFilter (Android TextView.setFilters(Editable, InputFilter[])). mEditor.mUndoInputFilter
// is not ported yet → DEFERRED. The Editable borrows these pointers (never deletes them);
// the key listener is a shared getInstance singleton, and mFilters is caller/this-owned.
void TextView::setFilters(Editable* e, const std::vector<InputFilter*>& filters) {
    if (mEditor != nullptr) {
        InputFilter* keyFilter = dynamic_cast<InputFilter*>(mEditor->mKeyListener);
        if (keyFilter != nullptr) {
            std::vector<InputFilter*> combined = filters;
            combined.push_back(keyFilter);
            e->setFilters(combined.data(), (int)combined.size());
            return;
        }
    }
    e->setFilters(const_cast<InputFilter**>(filters.data()), (int)filters.size());
}

std::vector<InputFilter*> TextView::getFilters() {
    return mFilters;
}

// Android TextView.setSpannableFactory / setEditableFactory: store a custom buffer
// factory. The defaults (initView) are new SpannableString / new SpannableStringBuilder
// (copy the source). A custom factory must likewise return a freshly-owned object;
// setText adopts it and frees the source (copy-and-orphan handling in setText).
void TextView::setSpannableFactory(const Spannable::Factory& factory) {
    mSpannableFactory = factory;
    setText(mText);
}

void TextView::setEditableFactory(const Editable::Factory& factory) {
    mEditableFactory = factory;
    setText(mText);
}

void TextView::setLineBreakStyle(int lineBreakStyle) {
    if (mLineBreakStyle != lineBreakStyle) {
        mLineBreakStyle = lineBreakStyle;
        if (mLayout != nullptr) {
            nullLayouts();
            requestLayout();
            invalidate();
        }
    }
}

int TextView::getLineBreakStyle() const {
    return mLineBreakStyle;
}

void TextView::setLineBreakWordStyle(int lineBreakWordStyle) {
    if (mLineBreakWordStyle != lineBreakWordStyle) {
        mLineBreakWordStyle = lineBreakWordStyle;
        if (mLayout != nullptr) {
            nullLayouts();
            requestLayout();
            invalidate();
        }
    }
}

int TextView::getLineBreakWordStyle() const {
    return mLineBreakWordStyle;
}

bool TextView::isSingleLine()const {
    return mSingleLine;
}

CharSequence* TextView::removeSuggestionSpans(CharSequence* text) {
    Spannable* spannable = dynamic_cast<Spannable*>(text);
    if (spannable == nullptr) {
        Spanned* spanned = dynamic_cast<Spanned*>(text);
        if (spanned == nullptr) return text;
        spannable = new SpannableStringBuilder(text);
        text = spannable;
    }

    auto spans = spannable->getSpans(0, text->length(), make_span_filter<SuggestionSpan>());
    const int length = spans.size();
    for (int i = 0; i < length; i++) {
        spannable->removeSpan(spans[i]);
    }
    return text;
}

bool TextView::hasPasswordTransformationMethod()const {
    /* android-36 TextView.java: `mTransformation instanceof
     * PasswordTransformationMethod`. The old truthiness test said "yes" for ANY
     * installed transformation - a single-line edit carries a
     * SingleLineTransformationMethod - so canCopy/canCut/canSelectAllText all
     * returned false, the floating selection menu was populated with ZERO items
     * (menu size=0, nothing to draw) and the text popup appeared "closed". */
    return dynamic_cast<const PasswordTransformationMethod*>(mTransformation) != nullptr;
}

float TextView::getLeftFadingEdgeStrength() {
    if (isMarqueeFadeEnabled() && mMarquee && !mMarquee->isStopped()) {
        if (mMarquee->shouldDrawLeftFade()) {
            return getHorizontalFadingEdgeStrength(mMarquee->getScroll(), 0.0f);
        } else {
            return 0.f;
        }
    } else if (getLineCount() == 1) {
        const float lineLeft = getLayout()->getLineLeft(0);
        if (lineLeft > mScrollX) return 0.0f;
        return getHorizontalFadingEdgeStrength(mScrollX, lineLeft);
    }
    return View::getLeftFadingEdgeStrength();
}

float TextView::getRightFadingEdgeStrength() {
    if (isMarqueeFadeEnabled() && mMarquee && !mMarquee->isStopped()) {
        return getHorizontalFadingEdgeStrength(mMarquee->getMaxFadeScroll(), mMarquee->getScroll());
    } else if (getLineCount() == 1) {
        const float rightEdge = mScrollX +
                                (getWidth() - getCompoundPaddingLeft() - getCompoundPaddingRight());
        const float lineRight = getLayout()->getLineRight(0);
        if (lineRight < rightEdge) return 0.0f;
        return getHorizontalFadingEdgeStrength(rightEdge, lineRight);
    }
    return View::getRightFadingEdgeStrength();
}

float TextView::getHorizontalFadingEdgeStrength(float position1, float position2) {
    const int horizontalFadingEdgeLength = getHorizontalFadingEdgeLength();
    if (horizontalFadingEdgeLength == 0) return 0.f;
    const float diff = std::abs(position1 - position2);
    if (diff > horizontalFadingEdgeLength) return 1.0f;
    return diff / horizontalFadingEdgeLength;
}

bool TextView::isMarqueeFadeEnabled()const {
    return (mEllipsize == TextUtils::TruncateAt::MARQUEE) && (mMarqueeFadeMode != MARQUEE_FADE_SWITCH_SHOW_ELLIPSIS);
}

bool TextView::canMarquee()const {
    const int width = mRight-mLeft - getCompoundPaddingLeft() - getCompoundPaddingRight();
    return (width > 0) && ((mLayout->getLineWidth(0) > width)
                           || (mMarqueeFadeMode != MARQUEE_FADE_NORMAL && mSavedMarqueeModeLayout != nullptr
                               && mSavedMarqueeModeLayout->getLineWidth(0) > width));
}

void TextView::startMarquee() {
    if (getKeyListener() != nullptr) return;
    if (compressText(getWidth() - getCompoundPaddingLeft() - getCompoundPaddingRight())) {
        return;
    }
    if (((mMarquee == nullptr) || mMarquee->isStopped()) && (isFocused() || isSelected())
            && (getLineCount() == 1) && canMarquee()) {
        if (mMarqueeFadeMode == MARQUEE_FADE_SWITCH_SHOW_ELLIPSIS) {
            mMarqueeFadeMode = MARQUEE_FADE_SWITCH_SHOW_FADE;
            Layout* tmp = mLayout;
            mLayout = mSavedMarqueeModeLayout;
            mSavedMarqueeModeLayout = tmp;
            setHorizontalFadingEdgeEnabled(true);
            requestLayout();
            invalidate();
        }

        if (mMarquee == nullptr) mMarquee = new Marquee(this);
        mMarquee->start(mMarqueeRepeatLimit);
    }
}

void TextView::stopMarquee() {
    if (mMarquee  && !mMarquee->isStopped()) {
        mMarquee->stop();
    }

    if (mMarqueeFadeMode == MARQUEE_FADE_SWITCH_SHOW_FADE) {
        mMarqueeFadeMode = MARQUEE_FADE_SWITCH_SHOW_ELLIPSIS;
        Layout* tmp = mSavedMarqueeModeLayout;
        mSavedMarqueeModeLayout = mLayout;
        mLayout = tmp;
        setHorizontalFadingEdgeEnabled(false);
        requestLayout();
        invalidate();
    }
}

void TextView::startStopMarquee(bool start) {
    if (mEllipsize == TextUtils::TruncateAt::MARQUEE) {
        if (start) {
            startMarquee();
        } else {
            stopMarquee();
        }
    }
}

void TextView::onTextChanged(CharSequence& text, int start, int lengthBefore, int lengthAfter) {
}

void TextView::onSelectionChanged(int selStart, int selEnd) {
}

bool TextView::setFrame(int l, int t, int w, int h) {
    const bool result = View::setFrame(l, t, w, h);
    if (mEditor != nullptr) mEditor->setFrame();   // AOSP TextView.java:8546 — reposition the error popup
    restartMarqueeIfNeeded();
    return result;
}

void TextView::restartMarqueeIfNeeded() {
    if (mRestartMarquee && mEllipsize == TextUtils::TruncateAt::MARQUEE) {
        mRestartMarquee = false;
        startMarquee();
    }
}
#if 0
void TextView::maybeUpdateHighlightPaths() {
    if (!mHighlightPathsBogus) {
        return;
    }

    if (mHighlightPaths != nullptr) {
        mPathRecyclePool.addAll(mHighlightPaths);
        mHighlightPaths.clear();
        mHighlightPaints.clear();
    } else {
        mHighlightPaths = new ArrayList<>();
        mHighlightPaints = new ArrayList<>();
    }

    if (mHighlights != null) {
        for (int i = 0; i < mHighlights.getSize(); ++i) {
            final int[] ranges = mHighlights->getRanges(i);
            final Paint paint = mHighlights->getPaint(i);
            final Path path;
            if (mPathRecyclePool.isEmpty()) {
                path = new Path();
            } else {
                path = mPathRecyclePool.get(mPathRecyclePool.size() - 1);
                mPathRecyclePool.remove(mPathRecyclePool.size() - 1);
                path.reset();
            }

            boolean atLeastOnePathAdded = false;
            for (int j = 0; j < ranges.length / 2; ++j) {
                final int start = ranges[2 * j];
                final int end = ranges[2 * j + 1];
                if (start < end) {
                    mLayout.getSelection(start, end, (left, top, right, bottom, layout) ->
                                         path.addRect(left, top, right, bottom, Path.Direction.CW)
                                        );
                    atLeastOnePathAdded = true;
                }
            }
            if (atLeastOnePathAdded) {
                mHighlightPaths.add(path);
                mHighlightPaints.add(paint);
            }
        }
    }

    addSearchHighlightPaths();

    if (hasGesturePreviewHighlight()) {
        final Path path;
        if (mPathRecyclePool.isEmpty()) {
            path = new Path();
        } else {
            path = mPathRecyclePool.get(mPathRecyclePool.size() - 1);
            mPathRecyclePool.remove(mPathRecyclePool.size() - 1);
            path.reset();
        }
        mLayout.getSelectionPath(
            mGesturePreviewHighlightStart, mGesturePreviewHighlightEnd, path);
        mHighlightPaths.add(path);
        mHighlightPaints.add(mGesturePreviewHighlightPaint);
    }

    mHighlightPathsBogus = false;
}

void TextView::addSearchHighlightPaths() {
    if (mSearchResultHighlights != nullptr) {
        final Path searchResultPath;
        if (mPathRecyclePool.isEmpty()) {
            searchResultPath = new Path();
        } else {
            searchResultPath = mPathRecyclePool.get(mPathRecyclePool.size() - 1);
            mPathRecyclePool.remove(mPathRecyclePool.size() - 1);
            searchResultPath.reset();
        }
        final Path focusedSearchResultPath;
        if (mFocusedSearchResultIndex == FOCUSED_SEARCH_RESULT_INDEX_NONE) {
            focusedSearchResultPath = null;
        } else if (mPathRecyclePool.isEmpty()) {
            focusedSearchResultPath = new Path();
        } else {
            focusedSearchResultPath = mPathRecyclePool.get(mPathRecyclePool.size() - 1);
            mPathRecyclePool.remove(mPathRecyclePool.size() - 1);
            focusedSearchResultPath.reset();
        }

        boolean atLeastOnePathAdded = false;
        for (int j = 0; j < mSearchResultHighlights.length / 2; ++j) {
            final int start = mSearchResultHighlights[2 * j];
            final int end = mSearchResultHighlights[2 * j + 1];
            if (start < end) {
                if (j == mFocusedSearchResultIndex) {
                    mLayout.getSelection(start, end, (left, top, right, bottom, layout) ->
                                         focusedSearchResultPath.addRect(left, top, right, bottom,
                                                 Path.Direction.CW)
                                        );
                } else {
                    mLayout.getSelection(start, end, (left, top, right, bottom, layout) ->
                                         searchResultPath.addRect(left, top, right, bottom,
                                                 Path.Direction.CW)
                                        );
                    atLeastOnePathAdded = true;
                }
            }
        }
        if (atLeastOnePathAdded) {
            if (mSearchResultHighlightPaint == null) {
                mSearchResultHighlightPaint = new Paint();
            }
            mSearchResultHighlightPaint.setColor(mSearchResultHighlightColor);
            mSearchResultHighlightPaint.setStyle(Paint.Style.FILL);
            mHighlightPaths.add(searchResultPath);
            mHighlightPaints.add(mSearchResultHighlightPaint);
        }
        if (focusedSearchResultPath != null) {
            if (mFocusedSearchResultHighlightPaint == null) {
                mFocusedSearchResultHighlightPaint = new Paint();
            }
            mFocusedSearchResultHighlightPaint.setColor(mFocusedSearchResultHighlightColor);
            mFocusedSearchResultHighlightPaint.setStyle(Paint.Style.FILL);
            mHighlightPaths.add(focusedSearchResultPath);
            mHighlightPaints.add(mFocusedSearchResultHighlightPaint);
        }
    }
}
#endif

Cairo::RefPtr<cdroid::Path> TextView::getUpdatedHighlightPath() {
    Cairo::RefPtr<Path> highlight;
    Paint& highlightPaint = mHighlightPaint;

    const int selStart = getSelectionStart();
    const int selEnd = getSelectionEnd();
    if (mMovement != nullptr && (isFocused() || isPressed()) && selStart >= 0) {
        if (selStart == selEnd) {
            if (mEditor != nullptr && mEditor->shouldRenderCursor()) {
                if (mHighlightPathBogus) {
                    if (mHighlightPath == nullptr) mHighlightPath = std::make_shared<Path>();
                    mHighlightPath->reset();
                    mLayout->getCursorPath(selStart, *mHighlightPath, mText);
                    mEditor->updateCursorPosition();
                    mHighlightPathBogus = false;
                }

                // XXX should pass to skin instead of drawing directly
                highlightPaint.setColor(mCurTextColor);
                highlightPaint.setStyle(Paint::Style::STROKE);
                highlight = mHighlightPath;
            }
        } else {
            if (mHighlightPathBogus) {
                if (mHighlightPath == nullptr) mHighlightPath = std::make_shared<Path>();
                mHighlightPath->reset();
                mLayout->getSelectionPath(selStart, selEnd, *mHighlightPath);
                mHighlightPathBogus = false;
            }

            // XXX should pass to skin instead of drawing directly
            highlightPaint.setColor(mHighlightColor);
            highlightPaint.setStyle(Paint::Style::FILL);

            highlight = mHighlightPath;
        }
    }
    return highlight;
}

void TextView::onDraw(Canvas& canvas) {
    restartMarqueeIfNeeded();
    View::onDraw(canvas);
    Rect rcimg,rect=getClientRect();
    const int compoundPaddingLeft = getCompoundPaddingLeft();
    const int compoundPaddingTop = getCompoundPaddingTop();
    const int compoundPaddingRight = getCompoundPaddingRight();
    const int compoundPaddingBottom = getCompoundPaddingBottom();
    const int offset =  getHorizontalOffsetForDrawables();
    const int leftOffset = isLayoutRtl() ? 0 : offset;
    const int rightOffset = isLayoutRtl() ? offset : 0;
    const int vspace = getHeight()- compoundPaddingBottom - compoundPaddingTop;
    const int hspace = getWidth() - compoundPaddingRight - compoundPaddingLeft;
    Drawables* dr = mDrawables;
    if (dr != nullptr) {
        /* Compound, not extended, because the icon is not clipped if the text height is smaller. */

        // IMPORTANT: The coordinates computed are also used in invalidateDrawable()
        // Make sure to update invalidateDrawable() when changing this code.
        if (dr->mShowing[Drawables::LEFT] != nullptr) {
            canvas.save();
            canvas.translate(mScrollX + mPaddingLeft + leftOffset,
                             mScrollY + compoundPaddingTop + (vspace - dr->mDrawableHeightLeft) / 2);
            dr->mShowing[Drawables::LEFT]->draw(canvas);
            canvas.restore();
        }

        // IMPORTANT: The coordinates computed are also used in invalidateDrawable()
        // Make sure to update invalidateDrawable() when changing this code.
        if (dr->mShowing[Drawables::RIGHT] != nullptr) {
            canvas.save();
            canvas.translate(mScrollX + getWidth() - mPaddingRight - dr->mDrawableSizeRight - rightOffset,
                             mScrollY + compoundPaddingTop + (vspace - dr->mDrawableHeightRight) / 2);
            dr->mShowing[Drawables::RIGHT]->draw(canvas);
            canvas.restore();
        }

        // IMPORTANT: The coordinates computed are also used in invalidateDrawable()
        // Make sure to update invalidateDrawable() when changing this code.
        if (dr->mShowing[Drawables::TOP] != nullptr) {
            canvas.save();
            canvas.translate(mScrollX + compoundPaddingLeft  + (hspace - dr->mDrawableWidthTop) / 2, mScrollY + mPaddingTop);
            dr->mShowing[Drawables::TOP]->draw(canvas);
            canvas.restore();
        }

        // IMPORTANT: The coordinates computed are also used in invalidateDrawable()
        // Make sure to update invalidateDrawable() when changing this code.
        if (dr->mShowing[Drawables::BOTTOM] != nullptr) {
            canvas.save();
            canvas.translate(mScrollX + compoundPaddingLeft + (hspace - dr->mDrawableWidthBottom) / 2,
                             mScrollY + getHeight() - mPaddingBottom - dr->mDrawableSizeBottom);
            dr->mShowing[Drawables::BOTTOM]->draw(canvas);
            canvas.restore();
        }
    }
    int color = mCurTextColor;
    if(mLayout==nullptr) {
        assumeLayout();
    }
    Layout*layout = mLayout;
    if(mHint!=nullptr && mText->length()==0) {
        color = mCurHintTextColor;
        layout= mHintLayout;
    }
    mTextPaint.setColor(color);
    mHighlightPaint.setColor(mHighlightColor);
    mHighlightPaint.setStyle(Paint::Style::FILL);

    canvas.save();
    const int extendedPaddingTop = getExtendedPaddingTop();
    const int extendedPaddingBottom = getExtendedPaddingBottom();

    const int maxScrollY = mLayout->getHeight() - vspace;

    int clipLeft  = compoundPaddingLeft + mScrollX;
    int clipTop   = (mScrollY == 0) ? 0 : extendedPaddingTop + mScrollY;
    int clipRight = getWidth() - compoundPaddingRight+ mScrollX;
    int clipBottom= getHeight() + mScrollY - ((mScrollY == maxScrollY) ? 0 : extendedPaddingBottom);
    LOGV_IF(dr!=nullptr,"%p rect=%d,%d-%d,%d ==>%d,%d-%d,%d paddings=%d,%d,%d,%d",this,
            rect.left,rect.top,rect.width,rect.height, clipLeft, clipTop, clipRight-clipLeft, clipBottom-clipTop,
            compoundPaddingLeft,compoundPaddingTop,compoundPaddingRight,compoundPaddingBottom);

    if (mShadowRadius != 0) {
        clipLeft += std::min(0, int(mShadowDx - mShadowRadius));
        clipRight+= std::max(0, int(mShadowDx + mShadowRadius));

        clipTop   += std::min(0, int(mShadowDy - mShadowRadius));
        clipBottom+= std::max(0, int(mShadowDy + mShadowRadius));
    }
    canvas.rectangle(clipLeft, clipTop, clipRight-clipLeft, clipBottom-clipTop);
    canvas.clip();

    int voffsetText = 0;
    int voffsetCursor = 0;

    // translate in by our padding
    /* shortcircuit calling getVerticaOffset() */
    if ((mGravity & Gravity::VERTICAL_GRAVITY_MASK) != Gravity::TOP) {
        voffsetText = getVerticalOffset(false);
        voffsetCursor = getVerticalOffset(true);
    }


    canvas.translate(compoundPaddingLeft, extendedPaddingTop + voffsetText);

    const int layoutDirection = getLayoutDirection();
    const int absoluteGravity = Gravity::getAbsoluteGravity(mGravity, layoutDirection);

    if (isMarqueeFadeEnabled()) {
        if (!mSingleLine && (getLineCount() == 1) && canMarquee()
                && ((absoluteGravity & Gravity::HORIZONTAL_GRAVITY_MASK) != Gravity::LEFT)) {
            const int width = mRight-mLeft;
            const int padding = getCompoundPaddingLeft() + getCompoundPaddingRight();
            const float dx = layout->getLineRight(0) - (width - padding);
            canvas.translate(layout->getParagraphDirection(0) * dx, 0.0f);
        }

        if (mMarquee  && mMarquee->isRunning()) {
            float dx = -mMarquee->getScroll();
            canvas.translate(layout->getParagraphDirection(0) * dx, 0.0f);
        }
    }

    const int cursorOffsetVertical = voffsetCursor - voffsetText;

    // Selection highlight — mirrors Android TextView.onDraw: build the highlight
    // path for the current selection (Layout.getSelectionPath) and let Layout.draw
    // fill it behind the text. drawBackground fills the path using the canvas's
    // current color, so set it to the highlight color when there is a selection.

    if( (std::abs(mShadowDx)>0.05f)||(std::abs(mShadowDy)>0.05f)) {
        canvas.set_color(mShadowColor);
        canvas.translate(mShadowDx,mShadowDy);
        layout->draw(canvas);
        canvas.translate(-mShadowDx,-mShadowDy);
    }

    auto highlight=getUpdatedHighlightPath();
    if(mEditor != nullptr) {
        mEditor->onDraw(canvas, layout, highlight.get(), mHighlightPaint, cursorOffsetVertical);
    } else {
        layout->draw(canvas, highlight.get(), &mHighlightPaint, cursorOffsetVertical);
    }

    if (mMarquee && mMarquee->shouldDrawGhost()) {
        const float dx = mMarquee->getGhostOffset();
        canvas.translate(layout->getParagraphDirection(0) * dx, 0.0f);
        layout->draw(canvas, highlight.get(), &mHighlightPaint, cursorOffsetVertical);
    }

    canvas.restore();
}

void TextView::getFocusedRect(Rect& r) {
    if (mLayout == nullptr) {
        View::getFocusedRect(r);
        return;
    }

    int selEnd = getSelectionEndTransformed();
    if (selEnd < 0) {
        View::getFocusedRect(r);
        return;
    }

    int selStart = getSelectionStartTransformed();
    if (selStart < 0 || selStart >= selEnd) {
        int line = mLayout->getLineForOffset(selEnd);
        r.top = mLayout->getLineTop(line);
        r.height = mLayout->getLineBottom(line)-r.top;
        r.left = (int) mLayout->getPrimaryHorizontal(selEnd) - 2;
        r.width = 4;
    } else {
        int lineStart = mLayout->getLineForOffset(selStart);
        int lineEnd = mLayout->getLineForOffset(selEnd);
        r.top = mLayout->getLineTop(lineStart);
        r.height = mLayout->getLineBottom(lineEnd)-r.top;
        if (lineStart == lineEnd) {
            r.left = (int) mLayout->getPrimaryHorizontal(selStart);
            r.width = (int) mLayout->getPrimaryHorizontal(selEnd)-r.left;
        } else {
            // Selection extends across multiple lines -- make the focused
            // rect cover the entire width.
            if (mHighlightPathBogus) {
                if (mHighlightPath == nullptr) mHighlightPath = std::make_shared<Path>();
                mHighlightPath->reset();
                mLayout->getSelectionPath(selStart, selEnd, *mHighlightPath);
                mHighlightPathBogus = false;
            }
            RectF TEMP_RECTF;
            mHighlightPath->computeBounds(TEMP_RECTF, true);
            r.left = (int) TEMP_RECTF.left - 1;
            r.width = (int) TEMP_RECTF.width + 2;
        }
    }

    // Adjust for padding and gravity.
    int paddingLeft = getCompoundPaddingLeft();
    int paddingTop = getExtendedPaddingTop();
    if ((mGravity & Gravity::VERTICAL_GRAVITY_MASK) != Gravity::TOP) {
        paddingTop += getVerticalOffset(false);
    }
    r.offset(paddingLeft, paddingTop);
    int paddingBottom = getExtendedPaddingBottom();
    r.height += paddingBottom;
}

//////////////////////////////////////////////////////////////////////////////////////////////////
std::string TextView::getAccessibilityClassName()const {
    return "TextView";
}

//////////////////////////////////////////////////////////////////////////////////////////////////
//  Accessibility text traversal (android-36 TextView.java:16099+).

std::string TextView::getIterableTextForAccessibility() {
    return mText ? std::string(mText->toUTF8()) : std::string();
}

TextSegmentIterator* TextView::getIteratorForGranularity(int granularity) {
    switch (granularity) {
        case AccessibilityNodeInfo::MOVEMENT_GRANULARITY_LINE: {
            // Read mText's UTF-16 directly — the old path went through
            // getIterableTextForAccessibility() (toUTF8) and re-encoded here.
            const std::u16string text = mText ? mText->toUTF16() : std::u16string();
            if (!text.empty() && getLayout() != nullptr) {
                LineTextSegmentIterator* iterator = LineTextSegmentIterator::getInstance();
                iterator->initialize(text, getLayout());
                return iterator;
            }
        } break;
        case AccessibilityNodeInfo::MOVEMENT_GRANULARITY_PAGE: {
            const std::string text = getIterableTextForAccessibility();
            if (!text.empty() && getLayout() != nullptr) {
                PageTextSegmentIterator* iterator = PageTextSegmentIterator::getInstance();
                iterator->initialize(this);
                return iterator;
            }
        } break;
    }
    return View::getIteratorForGranularity(granularity);
}

int TextView::getAccessibilitySelectionStart()const {
    return getSelectionStart();
}

int TextView::getAccessibilitySelectionEnd()const {
    return getSelectionEnd();
}

bool TextView::isAccessibilitySelectionExtendable()const {
    return true;
}

void TextView::prepareForExtendedAccessibilitySelection() {
    requestFocusOnNonEditableSelectableText();
}

void TextView::requestFocusOnNonEditableSelectableText() {
    if (!isTextEditable() && isTextSelectable()) {
        if (!isEnabled()) {
            return;
        }

        if (isFocusable() && !isFocused()) {
            requestFocus();
        }
    }
}

void TextView::setAccessibilitySelection(int start, int end) {
    if (getAccessibilitySelectionStart() == start
            && getAccessibilitySelectionEnd() == end) {
        return;
    }
    Spannable* text = dynamic_cast<Spannable*>(mText);   // AOSP blind-casts to Spannable
    // Length in UTF-16 code units — the Selection coordinates.
    const int textLength = mText ? (int)mText->length() : 0;
    if (text != nullptr && std::min(start, end) >= 0 && std::max(start, end) <= textLength) {
        Selection::setSelection(text, start, end);
    } else if (text != nullptr) {
        Selection::removeSelection(text);
    }
    // Hide all selection controllers used for adjusting selection
    // since we are doing so explicitlty by other means and these
    // controllers interact with how selection behaves.
    if (mEditor != nullptr) {
        mEditor->hideCursorAndSpanControllers();
        mEditor->stopTextActionMode();
    }
}

void TextView::ensureIterableTextForAccessibilitySelectable() {
    if (dynamic_cast<Spannable*>(mText) == nullptr) {
        setText(mText, BufferType::SPANNABLE);
        if (getLayout() == nullptr) {
            assumeLayout();
        }
    }
}

// android-36 TextView.java:14933+. The Editor pre-hooks (process-text /
// smart actions), ACCESSIBILITY_ACTION_SHARE and ime-enter are not ported
// (no Editor machinery for them yet); unmatched actions fall to View's
// dispatcher exactly like AOSP's default branch.
bool TextView::performAccessibilityActionInternal(int action, Bundle* arguments) {
    switch (action) {
        case AccessibilityNodeInfo::ACTION_COPY: {
            if (isFocused() && canCopy()) {
                if (onTextContextMenuItem(ID_COPY)) {
                    return true;
                }
            }
        } return false;
        case AccessibilityNodeInfo::ACTION_PASTE: {
            if (isFocused() && canPaste()) {
                if (onTextContextMenuItem(ID_PASTE)) {
                    return true;
                }
            }
        } return false;
        case AccessibilityNodeInfo::ACTION_CUT: {
            if (isFocused() && canCut()) {
                if (onTextContextMenuItem(ID_CUT)) {
                    return true;
                }
            }
        } return false;
        case AccessibilityNodeInfo::ACTION_SET_SELECTION: {
            ensureIterableTextForAccessibilitySelectable();
            Spannable* text = dynamic_cast<Spannable*>(mText);
            if (text == nullptr) {
                return false;
            }
            const int start = (arguments != nullptr) ? arguments->getInt(
                    AccessibilityNodeInfo::ACTION_ARGUMENT_SELECTION_START_INT, -1) : -1;
            const int end = (arguments != nullptr) ? arguments->getInt(
                    AccessibilityNodeInfo::ACTION_ARGUMENT_SELECTION_END_INT, -1) : -1;
            if ((getSelectionStart() != start || getSelectionEnd() != end)) {
                // No arguments clears the selection.
                if (start == end && end == -1) {
                    Selection::removeSelection(text);
                    return true;
                }
                if (start >= 0 && start <= end && end <= (int)text->length()) {
                    requestFocusOnNonEditableSelectableText();
                    Selection::setSelection(text, start, end);
                    // Make sure selection mode is engaged. AOSP does this via
                    // startSelectionActionModeAsync; CDROID has the sync variant only.
                    if (mEditor != nullptr) {
                        mEditor->startSelectionActionMode();
                    }
                    return true;
                }
            }
        } return false;
        case AccessibilityNodeInfo::ACTION_NEXT_AT_MOVEMENT_GRANULARITY:
        case AccessibilityNodeInfo::ACTION_PREVIOUS_AT_MOVEMENT_GRANULARITY: {
            ensureIterableTextForAccessibilitySelectable();
            return View::performAccessibilityActionInternal(action, arguments);
        }
        case AccessibilityNodeInfo::ACTION_SET_TEXT: {
            if (!isEnabled() || (mBufferType != BufferType::EDITABLE)) {
                return false;
            }
            std::string text = (arguments != nullptr) ? arguments->getString(
                    AccessibilityNodeInfo::ACTION_ARGUMENT_SET_TEXT_CHARSEQUENCE) : std::string();
            setText(new String(text));
            if (mText != nullptr) {
                int updatedTextLength = (int)mText->length();
                if (updatedTextLength > 0 && mSpannable != nullptr) {
                    Selection::setSelection(mSpannable, updatedTextLength);
                }
            }
        } return true;
        default: {
            return View::performAccessibilityActionInternal(action, arguments);
        }
    }
}

void TextView::onPopulateAccessibilityEventInternal(AccessibilityEvent& event) {
    /* android-36 TextView.java:13909-13923, over getTextForAccessibility()
     * (:15129): empty mText returns the hint, otherwise the TRANSFORMED text
     * (trimToParcelableSize folds to identity — the port has no binder size
     * cap). The data-sensitivity gate is not ported (no such surface). The
     * one port adaptation: Java's mText is never null, so the port's
     * not-yet-set mText rides the same empty-text hint arm. */
    View::onPopulateAccessibilityEventInternal(event);
    std::string text;
    if (mText == nullptr || TextUtils::isEmpty(*mText)) {
        if (mHint != nullptr) text = mHint->toUTF8();
    } else if (mTransformed != nullptr) {
        text = mTransformed->toUTF8();
    }
    if (!text.empty()) {
        event.getText().push_back(text);
    }
}

void TextView::onInitializeAccessibilityEventInternal(AccessibilityEvent& event) {
    View::onInitializeAccessibilityEventInternal(event);

    const bool isPassword = hasPasswordTransformationMethod();
    event.setPassword(isPassword);

    if (event.getEventType() == AccessibilityEvent::TYPE_VIEW_TEXT_SELECTION_CHANGED) {
        event.setFromIndex(Selection::getSelectionStart(mText));
        event.setToIndex(Selection::getSelectionEnd(mText));
        // AOSP: event.setItemCount(mText.length()) — UTF-16 units, no local copy;
        // the null guard is the port's mText-may-be-unset adaptation.
        event.setItemCount(mText ? (int)mText->length() : 0);
    }
}

void TextView::onInitializeAccessibilityNodeInfoInternal(AccessibilityNodeInfo& info) {
    View::onInitializeAccessibilityNodeInfoInternal(info);
    const bool isPassword =  hasPasswordTransformationMethod();
    info.setPassword(isPassword);
    // android-36 TextView.java:15129-15137: empty text => the hint IS
    // the accessibility text (trimToParcelableSize folds to identity — the
    // port has no binder size cap).
    info.setText((TextUtils::isEmpty(*mText) && mHint != nullptr)
            ? mHint->toUTF8() : mTransformed->toUTF8());
    if (mHint != nullptr) info.setHintText(mHint->toUTF8());
    // android-36 TextView.java:14225: the showing-hint flag rides the
    // accessibility init (empty text + hint => the hint IS the text).
    info.setShowingHintText(isShowingHint());

    // android-36 TextView.java:14314-14327: a LinkMovementMethod (or
    // selectable non-editable text) must not expose clickability without a
    // backing listener — strip both flags/actions when unbacked.
    if ((info.isClickable() || info.isLongClickable())
            && (dynamic_cast<LinkMovementMethod*>(mMovement) != nullptr
                || (isTextSelectable() && !isTextEditable()))) {
        if (!hasOnClickListeners()) {
            info.setClickable(false);
            info.removeAction(AccessibilityNodeInfo::ACTION_CLICK);
        }
        if (!hasOnLongClickListeners()) {
            info.setLongClickable(false);
            info.removeAction(AccessibilityNodeInfo::ACTION_LONG_CLICK);
        }
    }
    if (mBufferType == BufferType::EDITABLE) {
        info.setEditable(true);
        if (isEnabled()) {
            info.addAction(&AccessibilityNodeInfo::AccessibilityAction::ACTION_SET_TEXT);
        }
        // AOSP TextView.onInitializeAccessibilityNodeInfoInternal
        // (TextView.java:14241): an editable, enabled, focused TextView
        // exposes the IME-enter action (isTextEditable() covers isEnabled).
        // The label is the localized enter key name — CDROID has no per-field
        // ime action label yet, so the resource string always provides it.
        // Owned by the TextView: addAction only borrows.
        if (isFocused() && isEnabled()) {
            mImeEnterA11yAction.reset(new AccessibilityNodeInfo::AccessibilityAction(
                    R::id::accessibilityActionImeEnter,
                    getContext()->getString(internal::R::string::keyboardview_keycode_enter)));
            info.addAction(mImeEnterA11yAction.get());
        }
    }
    // AOSP TextView.java:14226-14231 (the former #if 0 seam): the editable
    // state exposes the input type, and a live error marks the node invalid.
    // The rest of the AOSP tail (movement granularities, copy/paste/share
    // actions, EXTRA_DATA text locations) is still below in the #if 0.
    if (mEditor != nullptr) {
        info.setInputType(mEditor->mInputType);

        if (mEditor->getError() != nullptr) {
            info.setContentInvalid(true);
            info.setError(mEditor->getError()->toUTF8());
        }
    }

#if 0

    if (!TextUtils::isEmpty(mText)) {
        info.addAction(AccessibilityNodeInfo.ACTION_NEXT_AT_MOVEMENT_GRANULARITY);
        info.addAction(AccessibilityNodeInfo.ACTION_PREVIOUS_AT_MOVEMENT_GRANULARITY);
        info.setMovementGranularities(AccessibilityNodeInfo.MOVEMENT_GRANULARITY_CHARACTER
                                      | AccessibilityNodeInfo.MOVEMENT_GRANULARITY_WORD
                                      | AccessibilityNodeInfo.MOVEMENT_GRANULARITY_LINE
                                      | AccessibilityNodeInfo.MOVEMENT_GRANULARITY_PARAGRAPH
                                      | AccessibilityNodeInfo.MOVEMENT_GRANULARITY_PAGE);
        info.addAction(AccessibilityNodeInfo.ACTION_SET_SELECTION);
        info.setAvailableExtraData(
            Arrays.asList(EXTRA_DATA_TEXT_CHARACTER_LOCATION_KEY));
    }

    if (isFocused()) {
        if (canCopy()) {
            info.addAction(AccessibilityNodeInfo.ACTION_COPY);
        }
        if (canPaste()) {
            info.addAction(AccessibilityNodeInfo.ACTION_PASTE);
        }
        if (canCut()) {
            info.addAction(AccessibilityNodeInfo.ACTION_CUT);
        }
        if (canShare()) {
            info.addAction(new AccessibilityNodeInfo.AccessibilityAction(
                               ACCESSIBILITY_ACTION_SHARE,
                               getResources().getString(com.android.internal.R.string.share)));
        }
        if (canProcessText()) {  // also implies mEditor is not null.
            mEditor->mProcessTextIntentActionsHandler.onInitializeAccessibilityNodeInfo(info);
        }
    }

    // Check for known input filter types.
    const int numFilters = mFilters.length;
    for (int i = 0; i < numFilters; i++) {
        final InputFilter filter = mFilters[i];
        if (filter instanceof InputFilter.LengthFilter) {
            info.setMaxTextLength(((InputFilter.LengthFilter) filter).getMax());
        }
    }
#endif
    if (!isSingleLine()) {
        info.setMultiLine(true);
    }
}

void TextView::sendAccessibilityEventInternal(int eventType) {
    /*AOSP specializes this only to let the Editor re-resolve PROCESS_TEXT
      activities into accessibility actions on accessibility-focus gains
      (Editor.ProcessTextIntentActionsHandler.initializeAccessibilityActions:
      PackageManager.queryIntentActivities(ACTION_PROCESS_TEXT) -> one
      AccessibilityAction per resolver). CDROID has no app model to query,
      so the resolver set is empty by construction and the faithful result
      — "no process-text actions" — is exactly this pass-through. DEFERRED
      until an intent/package registry worth asking exists.*/
    View::sendAccessibilityEventInternal(eventType);
}

void TextView::sendAccessibilityEventUnchecked(AccessibilityEvent& event) {
    // Do not send scroll events since first they are not interesting for
    // accessibility and second such events a generated too frequently.
    // For details see the implementation of bringTextIntoView().
    if (event.getEventType() == AccessibilityEvent::TYPE_VIEW_SCROLLED) {
        event.recycle();  // AOSP drops it for GC; the caller obtained it
        return;
    }
    View::sendAccessibilityEventUnchecked(event);
}

/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////

TextView::Drawables::Drawables(Context*ctx) {
    mIsRtlCompatibilityMode= false;
    mOverride = false;
    mTintMode = PorterDuff::NOOP;
    mTintList= nullptr;
    mShowing[0] = mShowing[1] = nullptr;
    mShowing[2] = mShowing[3] = nullptr;
    mDrawableStart = mDrawableEnd  = nullptr;
    mDrawableError = mDrawableTemp = nullptr;
    mDrawableLeftInitial= mDrawableRightInitial = nullptr;
    mDrawableSizeTop = mDrawableSizeBottom = mDrawableSizeLeft = 0;
    mDrawableSizeRight  = mDrawableSizeStart = mDrawableSizeEnd= 0;
    mDrawableSizeError  = mDrawableSizeTemp  = 0;
    mDrawableWidthTop   = mDrawableWidthBottom = mDrawableHeightLeft= 0;
    mDrawableHeightRight= mDrawableHeightStart = mDrawableHeightEnd = 0;
    mDrawableHeightError= mDrawableHeightTemp  = mDrawablePadding   = 0;
    mCompoundRect.set(0,0,0,0);
}

TextView::Drawables::~Drawables() {
    // resolveWithLayoutDirection/applyErrorDrawableIfNeeded swap the
    // start/end/error/initial slots INTO mShowing, so the six side slots alias
    // the showing ones. AOSP frees every compound drawable via GC; delete all
    // owned slots exactly once by deduping on pointer identity (same pattern
    // as ~TextView's layout set).
    std::set<Drawable*> owned = { mShowing[LEFT], mShowing[TOP], mShowing[RIGHT],
        mShowing[BOTTOM], mDrawableStart, mDrawableEnd, mDrawableError,
        mDrawableTemp, mDrawableLeftInitial, mDrawableRightInitial };
    for (Drawable* d : owned) delete d;
}

bool TextView::Drawables::hasMetadata()const {
    return (mDrawablePadding != 0) || (mTintMode != PorterDuff::NOOP) || (mTintList!=nullptr);
}

bool TextView::Drawables::resolveWithLayoutDirection(int layoutDirection) {
    Drawable* previousLeft = mShowing[Drawables::LEFT];
    Drawable* previousRight = mShowing[Drawables::RIGHT];

    // First reset "left" and "right" drawables to their initial values
    mShowing[Drawables::LEFT] = mDrawableLeftInitial;
    mShowing[Drawables::RIGHT] = mDrawableRightInitial;

    if (mIsRtlCompatibilityMode) {
        // Use "start" drawable as "left" drawable if the "left" drawable was not defined
        if (mDrawableStart && mShowing[Drawables::LEFT] == nullptr) {
            mShowing[Drawables::LEFT] = mDrawableStart;
            mDrawableSizeLeft = mDrawableSizeStart;
            mDrawableHeightLeft = mDrawableHeightStart;
        }
        // Use "end" drawable as "right" drawable if the "right" drawable was not defined
        if (mDrawableEnd  && mShowing[Drawables::RIGHT] == nullptr) {
            mShowing[Drawables::RIGHT] = mDrawableEnd;
            mDrawableSizeRight = mDrawableSizeEnd;
            mDrawableHeightRight = mDrawableHeightEnd;
        }
    } else {
        // JB-MR1+ normal case: "start" / "end" drawables are overriding "left" / "right"
        // drawable if and only if they have been defined
        switch(layoutDirection) {
        case LAYOUT_DIRECTION_RTL:
            if (mOverride) {
                mShowing[Drawables::RIGHT] = mDrawableStart;
                mDrawableSizeRight = mDrawableSizeStart;
                mDrawableHeightRight = mDrawableHeightStart;

                mShowing[Drawables::LEFT] = mDrawableEnd;
                mDrawableSizeLeft = mDrawableSizeEnd;
                mDrawableHeightLeft = mDrawableHeightEnd;
            }
            break;

        case LAYOUT_DIRECTION_LTR:
        default:
            if (mOverride) {
                mShowing[Drawables::LEFT] = mDrawableStart;
                mDrawableSizeLeft = mDrawableSizeStart;
                mDrawableHeightLeft = mDrawableHeightStart;

                mShowing[Drawables::RIGHT] = mDrawableEnd;
                mDrawableSizeRight = mDrawableSizeEnd;
                mDrawableHeightRight = mDrawableHeightEnd;
            }
            break;
        }
    }

    applyErrorDrawableIfNeeded(layoutDirection);

    return (mShowing[Drawables::LEFT] != previousLeft)
           || (mShowing[Drawables::RIGHT] != previousRight);
}

void TextView::Drawables::setErrorDrawable(Drawable* dr, TextView* tv) {
    if ((mDrawableError != dr) && (mDrawableError != nullptr)) {
        mDrawableError->setCallback(nullptr);
        // AOSP's GC reclaims the replaced error drawable; ours is owned. If a
        // showing slot currently displays it, ownership moves to that slot
        // (replaced/deleted there later) — don't delete what mShowing holds.
        if (mDrawableError != mShowing[LEFT] && mDrawableError != mShowing[RIGHT]) {
            delete mDrawableError;
        }
    }
    mDrawableError = dr;

    if (mDrawableError != nullptr) {
        Rect compoundRect = mCompoundRect;
        const std::vector<int> state = tv->getDrawableState();

        mDrawableError->setState(state);
        compoundRect = mDrawableError->getBounds();
        mDrawableError->setCallback(tv);
        mDrawableSizeError = compoundRect.width;
        mDrawableHeightError = compoundRect.height;
    } else {
        mDrawableSizeError = mDrawableHeightError = 0;
    }
}

void TextView::Drawables::applyErrorDrawableIfNeeded(int layoutDirection) {
    // first restore the initial state if needed
    switch (mDrawableSaved) {
    case DRAWABLE_LEFT:
        mShowing[Drawables::LEFT] = mDrawableTemp;
        mDrawableSizeLeft = mDrawableSizeTemp;
        mDrawableHeightLeft = mDrawableHeightTemp;
        break;
    case DRAWABLE_RIGHT:
        mShowing[Drawables::RIGHT] = mDrawableTemp;
        mDrawableSizeRight = mDrawableSizeTemp;
        mDrawableHeightRight = mDrawableHeightTemp;
        break;
    case DRAWABLE_NONE:
    default:
        break;
    }
    // then, if needed, assign the Error drawable to the correct location
    if (mDrawableError != nullptr) {
        switch(layoutDirection) {
        case LAYOUT_DIRECTION_RTL:
            mDrawableSaved = DRAWABLE_LEFT;

            mDrawableTemp = mShowing[Drawables::LEFT];
            mDrawableSizeTemp = mDrawableSizeLeft;
            mDrawableHeightTemp = mDrawableHeightLeft;

            mShowing[Drawables::LEFT] = mDrawableError;
            mDrawableSizeLeft = mDrawableSizeError;
            mDrawableHeightLeft = mDrawableHeightError;
            break;
        case LAYOUT_DIRECTION_LTR:
        default:
            mDrawableSaved = DRAWABLE_RIGHT;

            mDrawableTemp = mShowing[Drawables::RIGHT];
            mDrawableSizeTemp = mDrawableSizeRight;
            mDrawableHeightTemp = mDrawableHeightRight;

            mShowing[Drawables::RIGHT] = mDrawableError;
            mDrawableSizeRight = mDrawableSizeError;
            mDrawableHeightRight = mDrawableHeightError;
            break;
        }
    }
}

//////////////////////////////////class Marquee /////////////////////////////////

void TextView::Marquee::resetScroll() {
    mScroll = 0.0f;
    if (mView ) mView->invalidate();
}

TextView::Marquee::Marquee(TextView* v) {
    const float density = v->getContext()->getDisplayMetrics().density;
    mStatus = MARQUEE_STOPPED;
    mPixelsPerMs = (MARQUEE_DP_PER_SECOND * density) / 1000.f;
    mView = v;
    mChoreographer=&Choreographer::getInstance();
    mTickCallback = [this](int64_t) {
        tick();
    };
    mStartCallback= [this](int64_t) {
        mStatus = MARQUEE_RUNNING;
        mLastAnimationMs = mChoreographer->getFrameTime();
        tick();
    };
    mRestartCallback= [this](int64_t) {
        if (mStatus == MARQUEE_RUNNING) {
            if (mRepeatLimit >= 0) mRepeatLimit--;
            start(mRepeatLimit);
        }
    };
}

TextView::Marquee::~Marquee() {
    stop();
}

void TextView::Marquee::tick() {
    if (mStatus != MARQUEE_RUNNING) {
        return;
    }

    mChoreographer->removeFrameCallback(mTickCallback);

    if (mView  && (mView->isFocused() || mView->isSelected())) {
        const int64_t currentMs = mChoreographer->getFrameTime();
        const int64_t deltaMs = currentMs - mLastAnimationMs;
        const float deltaPx = deltaMs * mPixelsPerMs;
        mLastAnimationMs = currentMs;
        mScroll += deltaPx;
        if (mScroll > mMaxScroll) {
            mScroll = mMaxScroll;
            mChoreographer->postFrameCallbackDelayed(mRestartCallback,MARQUEE_DELAY);
        } else {
            mChoreographer->postFrameCallback(mTickCallback);
        }
        mView->invalidate();
    }
}

void TextView::Marquee::stop() {
    mStatus = MARQUEE_STOPPED;
    mChoreographer->removeFrameCallback(mStartCallback);
    mChoreographer->removeFrameCallback(mRestartCallback);
    mChoreographer->removeFrameCallback(mTickCallback);
    resetScroll();
}

void TextView::Marquee::start(int repeatLimit) {
    if (repeatLimit == 0) {
        stop();
        return;
    }
    mRepeatLimit = repeatLimit;
    if ((mView!=nullptr) && (mView->mLayout!=nullptr) ) {
        mStatus = MARQUEE_STARTING;
        mScroll = 0.0f;
        const int textWidth = mView->getWidth() - mView->getCompoundPaddingLeft()
                              - mView->getCompoundPaddingRight();
        const float lineWidth = mView->mLayout->getLineWidth(0);
        const float gap = textWidth / 3.0f;
        mGhostStart = lineWidth - textWidth + gap;
        mMaxScroll = mGhostStart + textWidth;
        mGhostOffset = lineWidth + gap;
        mFadeStop = lineWidth + textWidth / 6.0f;
        mMaxFadeScroll = mGhostStart + lineWidth + lineWidth;

        mView->invalidate();
        mChoreographer->postFrameCallback(mStartCallback);
    }
}

//class CharWrapper:public CharSequence{//, GetChars, GraphicsOperations {
TextView::CharWrapper::CharWrapper(const std::vector<char16_t>&chars, int start, int len) {
    mChars = chars;
    mStart = start;
    mLength = len;
}

TextView::CharWrapper::~CharWrapper() {
    //LOGD("destroy %p",this);
}

void TextView::CharWrapper::set(const std::vector<char16_t>& chars, int start, int len) {
    mChars = chars;
    mStart = start;
    mLength = len;
}

int TextView::CharWrapper::charAt(int off) const {
    return mChars[off + mStart];
}

String* TextView::CharWrapper::toString() const {
    return new String(std::u16string(mChars.data() + mStart, mLength));
}

std::string TextView::CharWrapper::toUTF8() const {
    return TextUtils::utf16_utf8((uint16_t*)(mChars.data()+mStart), mLength);
}

std::u16string TextView::CharWrapper::toUTF16() const {
    return std::u16string(mChars.data() + mStart, mLength);
}

CharSequence* TextView::CharWrapper::subSequence(int start, int end) const {
    if (start < 0 || end < 0 || start > mLength || end > mLength) {
        //throw new IndexOutOfBoundsException(start + ", " + end);
    }
    return nullptr;//new SpannedString(mChars, start + mStart, end - start);
}

void TextView::CharWrapper::getChars(int start, int end, char16_t* buf, int off) const {
    if (start < 0 || end < 0 || start > mLength || end > mLength) {
        //throw new IndexOutOfBoundsException(start + ", " + end);
    }
    memcpy(buf+off,mChars.data()+(mStart+start),(end-start)*2);
    //System.arraycopy(mChars, start + mStart, buf, off, end - start);
}

void TextView::CharWrapper::drawText(Canvas& c, int start, int end, float x, float y, Paint& p) {
    p.drawTextRun(c,mChars.data(), start + mStart, end - start,0,0, x, y,false);
}

void TextView::CharWrapper::drawTextRun(Canvas& c, int start, int end,
                                        int contextStart, int contextEnd, float x, float y, bool isRtl, Paint& p) {
    const int count = end - start;
    const int contextCount = contextEnd - contextStart;
    p.drawTextRun(c,mChars.data(), start + mStart, count, contextStart + mStart,
                  contextCount, x, y, isRtl);
}

float TextView::CharWrapper::measureText(int start, int end, Paint& p) {
    return p.measureText(mChars.data(), start + mStart, end - start);
}

int TextView::CharWrapper::getTextWidths(int start, int end, float* widths, Paint& p) {
    return 0;//p.getTextWidths(mChars.data(), start + mStart, end - start, widths);
}

float TextView::CharWrapper::getTextRunAdvances(int start, int end, int contextStart, int contextEnd,
        bool isRtl, float* advances, int advancesIndex,Paint& p) {
    const int count = end - start;
    const int contextCount = contextEnd - contextStart;
    return p.getTextRunAdvances(mChars.data(), start + mStart, count,
                                contextStart + mStart, contextCount, isRtl, advances,
                                advancesIndex);
}

int TextView::CharWrapper::getTextRunCursor(int contextStart, int contextEnd, bool isRtl,
        int offset, int cursorOpt, Paint& p) {
    int contextCount = contextEnd - contextStart;
    return p.getTextRunCursor(mChars.data(), contextStart + mStart,
                              contextCount, isRtl, offset + mStart, cursorOpt);
}

//class ChangeWatcher:virtual public TextWatcher,virtual public SpanWatcher {
TextView::ChangeWatcher::ChangeWatcher(TextView*tv):mTV(tv) {
    // Wire the inherited TextWatcher std::function members to forward into the
    // host TextView. SpannableStringBuilder::replace() fires these on every edit.
    beforeTextChanged = [this](CharSequence& buffer, int start, int before, int after) {
        mTV->sendBeforeTextChanged(buffer, start, before, after);
    };
    onTextChanged = [this](CharSequence& buffer, int start, int before, int after) {
        mTV->handleTextChanged(buffer, start, before, after);
    };
    afterTextChanged = [this](Editable& buffer) {
        mTV->sendAfterTextChanged(buffer);
    };
}

void TextView::ChangeWatcher::onSpanChanged(Spannable& buf,const ParcelableSpan* what, int s, int e, int st, int en) {
    mTV->spanChange(buf, what, s, st, e, en);
}

void TextView::ChangeWatcher::onSpanAdded(Spannable& buf, const ParcelableSpan* what, int s, int e) {
    mTV->spanChange(buf, what, -1, s, -1, e);
}

void TextView::ChangeWatcher::onSpanRemoved(Spannable& buf, const ParcelableSpan* what, int s, int e) {
    mTV->spanChange(buf, what, s, -1, e, -1);
}

/* TextView's registry entry (AOSP has no textSize Property object; the string
 * form animates via reflection on TextView.setTextSize — this is the
 * no-reflection binding, registered by the owner TU). */
static ClassLoader<Property>& textviewProperties() {
    static ClassLoader<Property> table;   // TextView's own registry (per-owner-class tables)
    return table;
}

namespace {
class __TEXT_SIZE:public Property{
public:
    __TEXT_SIZE():Property("textSize",FLOAT_TYPE){}
    AnimateValue get(void* object)const override{
        TextView*tv=(TextView*)object;
        if (tv == nullptr) {
            return 0;
        }
        return tv->getTextSize();
    }
    void set(void* object,const AnimateValue& value)const override{
        TextView*tv=(TextView*)object;
        if (tv == nullptr) return;
        tv->setTextSize(GET_VARIANT(value,float));
    }

};
const __TEXT_SIZE TEXT_SIZE;
}
REGISTER_PROPERTY_IN(textviewProperties, "textSize", (Property*)&TEXT_SIZE);

/* Derived-first inheritance walk (Class.getMethod semantics): probe
 * TextView's registry, then the View chain. */
const Property* TextView::ofProperty(const std::string& propertyName) const {
    const auto* f = propertyName.empty() ? nullptr : textviewProperties().find(propertyName);
    return f ? (*f)() : View::ofProperty(propertyName);
}

// AOSP TextView.java:7197/7210.
void TextView::setFreezesText(bool freezesText) {
    mFreezesText = freezesText;
}
bool TextView::getFreezesText()const {
    return mFreezesText;
}

// ---- TextView error API (AOSP TextView.java:8490-8524, :9932, :9945) ------

// AOSP TextView.java:8490 — borrowed: the Editor owns the live error.
CharSequence* TextView::getError() {
    return mEditor != nullptr ? mEditor->getError() : nullptr;
}

// AOSP TextView.java:8503 — the one-arg doors install the themed error icon
// (the std::string forms are the port's I/O-boundary convenience).
void TextView::setError(const std::string& error) {
    setError(new String(error));
}

void TextView::setError(const std::string& error, Drawable* icon) {
    setError(new String(error), icon);
}

void TextView::setError(CharSequence* error) {
    if (error == nullptr) {
        setError((CharSequence*)nullptr, nullptr);
        return;
    }
    Drawable* dr = getContext()->getDrawable(internal::R::drawable::indicator_input_error);
    dr->setBounds(0, 0, dr->getIntrinsicWidth(), dr->getIntrinsicHeight());
    setError(error, dr);
}

// AOSP TextView.java:8524 — the CharSequence TRANSFERS (the Editor copies
// through TextUtils::stringOrSpannedString and deletes the input — the
// no-GC translation of Java's borrow).
void TextView::setError(CharSequence* error, Drawable* icon) {
    createEditorIfNeeded();
    mEditor->setError(error, icon);
    notifyViewAccessibilityStateChangedIfNeeded(
            AccessibilityEvent::CONTENT_CHANGE_TYPE_ERROR
            | AccessibilityEvent::CONTENT_CHANGE_TYPE_CONTENT_INVALID);
}

// AOSP TextView.java:9932 (@hide) — called on every text change dispatch
// (handleTextChanged); a later setError re-records itself until then.
void TextView::resetErrorChangedFlag() {
    if (mEditor != nullptr) mEditor->mErrorWasChanged = false;
}

// AOSP TextView.java:9945 (@hide) — key handling calls this after the key
// listener ran: an error nobody re-set during the edit comes down.
void TextView::hideErrorIfUnchanged() {
    if (mEditor != nullptr && mEditor->getError() != nullptr
            && !mEditor->mErrorWasChanged) {
        setError((CharSequence*)nullptr, nullptr);
    }
}

// ---- TextView.SavedState (AOSP TextView.java:16215) -----------------------

TextView::SavedState::SavedState(Parcel& in) : View::BaseSavedState(in) {
    selStart = in.readInt();
    selEnd = in.readInt();
    frozenWithFocus = (in.readInt() != 0);
    if (in.readInt() != 0) {
        // AOSP TextUtils.CHAR_SEQUENCE_CREATOR — the port's channel is the
        // UTF-8 string (String's I/O-boundary form).
        text = new String(in.readCharSequence());
    }
    if (in.readInt() != 0) {
        // AOSP TextUtils.CHAR_SEQUENCE_CREATOR for the error field.
        error = new String(in.readCharSequence());
    }
    if (in.readInt() != 0) {   // editorState: Editor.saveInstanceState not ported (undo deferred)
    }
}

TextView::SavedState::~SavedState() {
    delete text;
    delete error;
    delete editorState;
}

void TextView::SavedState::writeToParcel(Parcel& out, int flags) {
    View::BaseSavedState::writeToParcel(out, flags);
    out.writeInt(selStart);
    out.writeInt(selEnd);
    out.writeInt(frozenWithFocus ? 1 : 0);
    // AOSP TextUtils.writeToParcel(text, out, flags): a null tag then the
    // payload. The port's CharSequence channel is the UTF-8 string.
    if (text == nullptr) {
        out.writeInt(0);
    } else {
        out.writeInt(1);
        out.writeCharSequence(text->toUTF8());
    }
    // AOSP: the error rides the same tagged CharSequence shape.
    if (error == nullptr) {
        out.writeInt(0);
    } else {
        out.writeInt(1);
        out.writeCharSequence(error->toUTF8());
    }
    out.writeInt(0);   // editorState == null (Editor.saveInstanceState not ported)
}

// AOSP TextView.SavedState.CREATOR.
REGISTER_PARCEL_CREATOR_NESTED(TextView::SavedState, TextViewSavedState,
        "android.widget.TextView$SavedState")

// AOSP TextView.java:7055 — save text while freezesText, selection when set.
// android-36 TextView.java:5405-5411: snapshot the layout-affecting state.
PrecomputedText::Params TextView::getTextMetricsParams() {
    // textDir via the resolved heuristic (AOSP :5409 — getTextDirection
    // Heuristic()); the raw member can be null before any resolution and
    // MeasuredParagraph's bidi analyze derefs it.
    return PrecomputedText::Params(mTextPaint,
            LineBreakConfig::getLineBreakConfig(mLineBreakStyle, mLineBreakWordStyle),
            getTextDirectionHeuristic(), mBreakStrategy, mHyphenationFrequency);
}

// android-36 TextView.java:5418-5434: re-apply.
void TextView::setTextMetricsParams(const PrecomputedText::Params& params) {
    mTextPaint.set(params.getTextPaint());
    mUserSetTextScaleX = true;
    mTextDir = params.getTextDirection();
    mBreakStrategy = params.getBreakStrategy();
    mHyphenationFrequency = params.getHyphenationFrequency();
    const LineBreakConfig& lineBreakConfig = params.getLineBreakConfig();
    mLineBreakStyle = LineBreakConfig::getResolvedLineBreakStyle(&lineBreakConfig);
    mLineBreakWordStyle = LineBreakConfig::getResolvedLineBreakWordStyle(&lineBreakConfig);
    if (mLayout != nullptr) {
        nullLayouts();
        requestLayout();
        invalidate();
    }
}

Parcelable* TextView::onSaveInstanceState() {
    Parcelable* superState = View::onSaveInstanceState();

    // Save state if we are forced to
    const bool freezesText = getFreezesText();
    bool hasSelection = false;
    int start = -1;
    int end = -1;

    if (mText != nullptr) {
        start = getSelectionStart();
        end = getSelectionEnd();
        if (start >= 0 || end >= 0) {
            // Or save state if there is a selection
            hasSelection = true;
        }
    }

    if (freezesText || hasSelection) {
        SavedState* ss = new SavedState(superState);
        ss->setParcelName("android.widget.TextView$SavedState");

        if (freezesText) {
            if (dynamic_cast<Spanned*>(mText) != nullptr) {
                // AOSP copies through SpannableStringBuilder and drops the
                // misspelled/suggestion spans; the port's Editor has no
                // suggestion machinery, so the copy keeps every OWNED span.
                // The BORROWED records (NoCopySpan: text watchers, selection
                // markers) are view property — they die with THIS view, and a
                // fragment-view recreation between save and restore leaves
                // them dangling inside the saved copy (getSpans at restore
                // dynamic_casts freed memory — printerdemo --auto-test).
                // The state must be self-contained; the selection rides the
                // selStart/selEnd fields instead, so dropping the borrowed
                // records keeps the observable round trip the AOSP one.
                // Snapshot-then-remove: getSpans returns a by-value vector
                // and removeSpan on a borrowed record drops the bookkeeping
                // only (NoCopySpan is never freed by the container).
                auto* sp = new SpannableStringBuilder(mText);
                for (const ParcelableSpan* span :
                        sp->getSpans(0, (int)sp->length(), SpanFilter())) {
                    if (dynamic_cast<const NoCopySpan*>(span) != nullptr) {
                        sp->removeSpan(span);
                    }
                }
                ss->text = sp;
            } else {
                // AOSP: ss.text = mText.toString() — a fresh String copy
                // (CharSequence::toString returns a caller-owned String).
                ss->text = mText->toString();
            }
        }

        if (hasSelection) {
            // XXX Should also save the current scroll position!
            ss->selStart = start;
            ss->selEnd = end;
        }

        if (isFocused() && start >= 0 && end >= 0) {
            ss->frozenWithFocus = true;
        }

        // AOSP TextView.java:7110 — ss.error = getError() (a deep copy here;
        // the state owns its error). ss.editorState = mEditor.saveState():
        // the undo subsystem is deferred, so editorState stays null.
        ss->error = TextUtils::stringOrSpannedString(getError());
        return ss;
    }

    // AOSP's fall-through hands superState to the caller; the port's caller
    // owns (deletes) the result, so the static EMPTY_STATE sentinel must
    // never escape — wrap() boxes it in a fresh deletable shell.
    return AbsSavedState::wrap(superState);
}

// AOSP TextView.java:7125.
void TextView::onRestoreInstanceState(Parcelable& state) {
    auto* ss = dynamic_cast<SavedState*>(&state);
    if (ss == nullptr) {   // not ours: hand up the chain (AOSP instanceof arm)
        View::onRestoreInstanceState(state);
        return;
    }

    View::onRestoreInstanceState(*ss->getSuperState());

    // XXX restore buffer type too, as well as lots of other stuff
    if (ss->text != nullptr) {
        // AOSP hands the state's reference to setText (GC absorbs the
        // aliasing); the port transfers single-use ownership instead — the
        // state object is consumed, matching every restore's call shape.
        CharSequence* toSet = ss->text;
        ss->text = nullptr;
        setText(toSet);
    }

    if (ss->selStart >= 0 && ss->selEnd >= 0) {
        if (mSpannable != nullptr) {
            const int len = (int)mText->length();

            if (ss->selStart > len || ss->selEnd > len) {
                // AOSP logs the out-of-range cursor and drops the restore
                // (TextView.java:7143-7151); keep the observable result.
            } else {
                Selection::setSelection(mSpannable, ss->selStart, ss->selEnd);

                if (ss->frozenWithFocus) {
                    createEditorIfNeeded();
                    mEditor->mFrozenWithFocus = true;
                }
            }
        }
    }

    if (ss->error != nullptr) {
        // AOSP TextView.java:7163-7172 — display the error after the first
        // layout pass; an error set anew meanwhile wins (mErrorWasChanged).
        CharSequence* error = ss->error;   // the post takes the state's copy
        ss->error = nullptr;
        post(Runnable([this, error, alive = getAliveFlag()]() {
            const auto flag = alive.lock();
            if (!flag || !*flag) {   // the view died before the post fired
                delete error;
                return;
            }
            if (mEditor == nullptr || !mEditor->mErrorWasChanged) {
                setError(error, nullptr);   // transfers into the Editor
            } else {
                delete error;   // superseded by a newer setError
            }
        }));
    }

    // ss->editorState (mEditor->restoreInstanceState): the undo subsystem is
    // deferred — the null sentinel on the wire is the terminal shape.
}

}/*endof namespace*/
