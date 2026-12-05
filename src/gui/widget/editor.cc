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
#include <widget/editor.h>
#include <widget/textview.h>
#include <text/method/worditerator.h>
#include <text/method/offsetmapping.h>
#include <text/method/movementmethod.h>
#include <text/selection.h>
#include <text/editable.h>
#include <text/spannablestringbuilder.h>
#include <text/spanwatcher.h>
#include <text/layout.h>
#include <text/inputtype.h>
#include <text/parcelablespan.h>
#include <text/staticlayout.h>   // chooseSize (AOSP Editor.java:1131)
#include <text/textutils.h>      // stringOrSpannedString (Editor.setError)
#include <view/layoutinflater.h> // textview_hint inflation (Editor.java:832)
#include <content/typedvalue.h>  // theme attr resolve (ErrorPopup.getResourceId)
#include <text/style/characterstyles.h>
#include <view/keyevent.h>
#include <view/motionevent.h>
#include <view/view.h>
#include <view/viewconfiguration.h>
#include <core/inputdevice.h>
#include <core/inputmethodmanager.h>
#include <core/canvas.h>
#include <core/systemclock.h>
#include <algorithm>
#include <menu/menu.h>
#include <menu/menuitem.h>

namespace cdroid {
using namespace cdroid::internal;

namespace {
// Cursor blink period, in milliseconds (matches Android's Editor.BLINK).
constexpr int BLINK = 500;
// ActionMode menu item order (Editor.java:194)
constexpr int ORDER_CUT = 4;
constexpr int ORDER_COPY = 5;
constexpr int ORDER_PASTE = 6;
constexpr int ORDER_PASTE_AS_PLAIN_TEXT = 11;
constexpr int ORDER_SELECT_ALL = 8;
}  // namespace

// =====================================================================================
//  SpanController — port of Android's Editor.SpanController (a SpanWatcher).
//  Defined early so Editor's destructor sees a complete type (it deletes the
//  instance). Attached to the editable buffer over [0, length] by
//  addSpanWatchers. In Android it does two things: (1) on non-intermediate
//  SELECTION_START/END span changes it calls sendUpdateSelection() to push the
//  new selection to the IME; (2) on EasyEditSpan add/remove/change it shows/
//  hides the EasyEditPopupWindow. CDROID has neither an IME connection nor
//  EasyEditSpan/EasyEditPopupWindow, so only the selection→sendUpdateSelection
//  path is wired (and sendUpdateSelection is itself a deferred no-op). The
//  structure is kept for parity and so future IME / EasyEdit work drops in.
// =====================================================================================
// NoCopySpan base required: SpanController is an Editor member re-installed on
// every spannable text (addSpanWatchers), so the container must treat it as
// borrowed — without it the owned-span sweep in ~SpannableStringInternal
// deletes the live member when a buffer is replaced (same family as the
// ChangeWatcher fix; see textview.h).
class Editor::SpanController : virtual public SpanWatcher, virtual public NoCopySpan {
public:
    explicit SpanController(Editor* editor) : mEditor(editor) {}

    // Android.Editor.SpanController.isNonIntermediateSelectionSpan: a START/END
    // selection marker that is not carrying SPAN_INTERMEDIATE.
    static bool isNonIntermediateSelectionSpan(Spannable& text, const ParcelableSpan* span) {
        const bool isSelection = (span == Selection::SELECTION_START || span == Selection::SELECTION_END);
        const bool intermediate = (text.getSpanFlags(span) & Spanned::SPAN_INTERMEDIATE) != 0;
        return isSelection && !intermediate;
    }

    void onSpanAdded(Spannable& text, const ParcelableSpan* what, int /*start*/, int /*end*/) override {
        if (isNonIntermediateSelectionSpan(text, what)) {
            mEditor->sendUpdateSelection();
        }
        // Android else-branch: EasyEditSpan → build/show EasyEditPopupWindow +
        // schedule a 3s hide. Deferred (no EasyEditSpan / EasyEditPopupWindow).
    }

    void onSpanRemoved(Spannable& text, const ParcelableSpan* what, int /*start*/, int /*end*/) override {
        if (isNonIntermediateSelectionSpan(text, what)) {
            mEditor->sendUpdateSelection();
        }
        // Android else-branch: if the removed span was the popup's EasyEditSpan, hide().
    }

    void onSpanChanged(Spannable& text, const ParcelableSpan* what,
            int /*ostart*/, int /*oend*/, int /*nstart*/, int /*nend*/) override {
        if (isNonIntermediateSelectionSpan(text, what)) {
            mEditor->sendUpdateSelection();
        }
        // Android else-branch: EasyEditSpan moved → sendEasySpanNotification(TEXT_MODIFIED)
        // + removeSpan. Deferred.
    }

    void hide() {
        // Android: dismiss the EasyEditPopupWindow + cancel the hide runnable.
        // No popup in CDROID → intentional no-op.
    }

private:
    Editor* mEditor;
};

// =====================================================================================
//  Construction / destruction
// =====================================================================================
Editor::Editor(TextView* textView) : mTextView(textView) {
    // Body mirrors Android's Editor.Blink.run(): a cancelled blink is a no-op;
    // otherwise drop any pending duplicate, and while still blinking invalidate
    // the caret path and reschedule for the next half-cycle. The visible on/off
    // is decided at draw time by shouldRenderCursor() (time-based), not here.
    mBlink = [this]() {
        if (mBlinkCancelled) return;
        mTextView->removeCallbacks(mBlink);
        if (shouldBlink()) {
            if (mTextView->getLayout() != nullptr) mTextView->invalidateCursorPath();
            mTextView->postDelayed(mBlink, BLINK);
            LOGV("%p:%d blink cursor",mTextView,mTextView->getId());
        }
    };
}

void Editor::setTransformationMethod(TransformationMethod* method) {
    // AOSP Editor.setTransformationMethod also has an mInsertModeController
    // branch (handwriting "insert mode"). That whole feature is out of scope for
    // CDROID -- it rides on the @hide AI handwriting stack + ReplacementSpan
    // drawing, and we've decided not to pursue it -- so we always take the
    // equivalent of AOSP's "no controller" path: forward straight to the host's
    // setTransformationMethodInternal.
    mTextView->setTransformationMethodInternal(method, /*updateText*/ true);
}

Editor::~Editor() {
    // The floating text ActionMode's callbacks capture `this` raw; the mode
    // OUTLIVES the editor (its destroy is posted to the window). Stop it
    // here so the posted onDestroy fires on a severed callback instead of
    // freed memory (order-dependent crash: long-press case + next layout;
    // same family as cdwindow's mA11yListenerAlive token).
    stopTextActionMode();
    if (mTextView) mTextView->removeCallbacks(mBlink);
    // SpanController is owned by Editor but attached to the editable buffer as a
    // borrowed (NoCopySpan) span. In TextView's destruction order mText (line 252)
    // is destroyed BEFORE mEditor (line 155), so by the time we get here the
    // buffer is already gone and we must NOT touch it (getEditableText() would
    // deref freed memory). That is safe: a NoCopySpan record is never deleted or
    // dereferenced by the Spannable's own cleanup, so the just-freed buffer left
    // a harmless dangling record, and we free the object here.
    delete mSpanController;
    mSpanController = nullptr;
    if (mInputContentType != nullptr) delete mInputContentType->extras;
    delete mInputContentType;
    mInputContentType = nullptr;
    // The error balloon and the error text (AOSP Editor fields :353/:355,
    // GC upstream; the port owns both).
    delete mErrorPopup;
    delete mError;
}

// ---- AOSP Editor error machinery (Editor.java:825-966, ErrorPopup :7418) --

Editor::ErrorPopup::ErrorPopup(TextView* v, int width, int height)
    : PopupWindow(v, width, height), mView(v) {
    // AOSP first shows with the below background (its dimensions match the
    // above variant, so the pre-fix show positions correctly).
    mPopupInlineErrorBackgroundId = getResourceId(mPopupInlineErrorBackgroundId,
            "errorMessageBackground");
    mView->setBackgroundResource(mPopupInlineErrorBackgroundId);
}

// AOSP Editor.java:7435 — swap the balloon background for the side of the
// anchor it actually landed on.
void Editor::ErrorPopup::fixDirection(bool above) {
    mAbove = above;

    if (above) {
        mPopupInlineErrorAboveBackgroundId = getResourceId(
                mPopupInlineErrorAboveBackgroundId, "errorMessageAboveBackground");
    } else {
        mPopupInlineErrorBackgroundId = getResourceId(
                mPopupInlineErrorBackgroundId, "errorMessageBackground");
    }
    mView->setBackgroundResource(
            above ? mPopupInlineErrorAboveBackgroundId : mPopupInlineErrorBackgroundId);
}

// AOSP resolves through Theme styleables (obtainStyledAttributes(Theme)).
// errorMessageBackground/AboveBackground are private framework attrs (absent
// from the SDK public table, unpinnable as styleable ids), so the port
// resolves the attr by NAME — the runtime id the framework pak carries —
// then through the theme; TypedValue.resourceId holds the drawable the
// theme item points at (AOSP's TypedArray.getResourceId shape).
int Editor::ErrorPopup::getResourceId(int currentId, const char* attrName) {
    if (currentId == 0) {
        const int attrId = mView->getContext()->getResources().getIdentifier(
                attrName, "attr", "");
        if (attrId != 0) {
            TypedValue value;
            if (mView->getContext()->getTheme().resolveAttribute(attrId, &value, true)) {
                currentId = value.resourceId;
            }
        }
    }
    return currentId;
}

// AOSP Editor.java:825.
void Editor::showError() {
    if (!mTextView->isAttachedToWindow()) {   // AOSP: windowToken == null
        mShowErrorAfterAttach = true;
        return;
    }

    if (mErrorPopup == nullptr) {
        LayoutInflater* inflater = LayoutInflater::from(mTextView->getContext());
        TextView* err = (TextView*)inflater->inflate(
                internal::R::layout::textview_hint, nullptr);
        if (err == nullptr) return;   // layout asset missing: no balloon

        const float scale = mTextView->getResources().getDisplayMetrics().density;
        mErrorPopup = new ErrorPopup(err, (int)(200 * scale + 0.5f), (int)(50 * scale + 0.5f));
        mErrorPopup->setFocusable(false);
        // The user is entering text, so the input method is needed. We
        // don't want the popup to be displayed on top of it.
        mErrorPopup->setInputMethodMode(PopupWindow::INPUT_METHOD_NEEDED);
    }

    TextView* tv = (TextView*)mErrorPopup->getContentView();
    chooseSize(*mErrorPopup, *mError, *tv);
    /* setText takes ownership of its argument, but mError stays owned by the
     * Editor (~Editor deletes it; setError replaces it) — handing the popup's
     * TextView the SAME pointer gave the string two owners: the next setError
     * freed it under the popup's mText, and the popup's eventual replace/tear
     * down freed it again (UAF read on every re-set, double-free at popup
     * teardown). Hand the TextView its own deep copy instead. */
    tv->setText(TextUtils::stringOrSpannedString(mError));

    mErrorPopup->showAsDropDown(mTextView, getErrorX(), getErrorY(),
            Gravity::TOP | Gravity::LEFT);
    mErrorPopup->fixDirection(mErrorPopup->isAboveAnchor());
}

// AOSP Editor.java:854 — TextView::setError transfers the CharSequence here;
// the Editor copies through stringOrSpannedString and deletes the input.
void Editor::setError(CharSequence* error, Drawable* icon) {
    delete mError;
    mError = TextUtils::stringOrSpannedString(error);   // null-safe deep copy
    delete error;
    mErrorWasChanged = true;

    if (mError == nullptr) {
        setErrorIcon(nullptr);
        if (mErrorPopup != nullptr) {
            if (mErrorPopup->isShowing()) {
                mErrorPopup->dismiss();
            }
            delete mErrorPopup;
            mErrorPopup = nullptr;
        }
        mShowErrorAfterAttach = false;
    } else {
        setErrorIcon(icon);
        if (mTextView->isFocused()) {
            showError();
        }
    }
}

// AOSP Editor.java:876 — the error rides the right compound-drawable slot.
void Editor::setErrorIcon(Drawable* icon) {
    TextView::Drawables* dr = mTextView->mDrawables;
    if (dr == nullptr) {
        mTextView->mDrawables = dr = new TextView::Drawables(mTextView->getContext());
    }
    dr->setErrorDrawable(icon, mTextView);

    mTextView->resetResolvedDrawables();
    mTextView->invalidate();
    mTextView->requestLayout();
}

// AOSP Editor.java:888.
void Editor::hideError() {
    if (mErrorPopup != nullptr) {
        if (mErrorPopup->isShowing()) {
            mErrorPopup->dismiss();
        }
    }
    mShowErrorAfterAttach = false;
}

// AOSP Editor.java:1131 — size the balloon to the text (capped at the
// builder's width by the line measurement itself).
void Editor::chooseSize(PopupWindow& pop, CharSequence& text, TextView& tv) {
    const int wid = tv.getPaddingLeft() + tv.getPaddingRight();
    const int ht = tv.getPaddingTop() + tv.getPaddingBottom();

    const int defaultWidthInPixels = tv.getResources().getDimensionPixelSize(
            internal::R::dimen::textview_error_popup_default_width);
    // AOSP: setUseLineSpacingFromFallbacks(tv.isFallbackLineSpacingForStaticLayout())
    // — the TextView fallback-line-spacing face is not ported; the Builder
    // default applies (same call shape as Switch's measurement).
    StaticLayout* l = StaticLayout::Builder::obtain(&text, 0, (int)text.length(),
            const_cast<TextPaint*>(&tv.getPaint()),   // AOSP getPaint is non-const
            defaultWidthInPixels)->build();

    float max = 0;
    for (int i = 0; i < l->getLineCount(); i++) {
        max = std::max(max, l->getLineWidth(i));
    }

    // Now set the popup size to be big enough for the text plus the border.
    pop.setWidth(wid + (int)std::ceil(max));
    pop.setHeight(ht + l->getHeight());
    delete l;
}

// AOSP Editor.java:1143 — TextView.setFrame repositions the balloon.
void Editor::setFrame() {
    if (mErrorPopup != nullptr) {
        TextView* tv = (TextView*)mErrorPopup->getContentView();
        chooseSize(*mErrorPopup, *mError, *tv);
        mErrorPopup->update(mTextView, getErrorX(), getErrorY(),
                mErrorPopup->getWidth(), mErrorPopup->getHeight());
    }
}

// AOSP Editor.java:904 — the "25" is the distance between the balloon's
// point and the right edge of its background.
int Editor::getErrorX() {
    const float scale = mTextView->getResources().getDisplayMetrics().density;

    const TextView::Drawables* dr = mTextView->mDrawables;

    const int layoutDirection = mTextView->getLayoutDirection();
    int errorX;
    int offset;
    switch (layoutDirection) {
        default:
        case View::LAYOUT_DIRECTION_LTR:
            offset = -(dr != nullptr ? dr->mDrawableSizeRight : 0) / 2
                    + (int)(25 * scale + 0.5f);
            errorX = mTextView->getWidth() - mErrorPopup->getWidth()
                    - mTextView->getPaddingRight() + offset;
            break;
        case View::LAYOUT_DIRECTION_RTL:
            offset = (dr != nullptr ? dr->mDrawableSizeLeft : 0) / 2
                    - (int)(25 * scale + 0.5f);
            errorX = mTextView->getPaddingLeft() + offset;
            break;
    }
    return errorX;
}

// AOSP Editor.java:927 — the "2" is the distance between the point and the
// top edge of the background. Compound, not extended: the icon is not
// clipped when the text height is smaller.
int Editor::getErrorY() {
    const float scale = mTextView->getResources().getDisplayMetrics().density;

    const int compoundPaddingTop = mTextView->getCompoundPaddingTop();
    const int vspace = mTextView->getBottom() - mTextView->getTop()
            - mTextView->getCompoundPaddingBottom() - compoundPaddingTop;

    const TextView::Drawables* dr = mTextView->mDrawables;

    const int layoutDirection = mTextView->getLayoutDirection();
    int height;
    switch (layoutDirection) {
        default:
        case View::LAYOUT_DIRECTION_LTR:
            height = (dr != nullptr ? dr->mDrawableHeightRight : 0);
            break;
        case View::LAYOUT_DIRECTION_RTL:
            height = (dr != nullptr ? dr->mDrawableHeightLeft : 0);
            break;
    }

    const int icontop = compoundPaddingTop + (vspace - height) / 2;

    return icontop + height - mTextView->getHeight() - (int)(2 * scale + 0.5f);
}

void Editor::stopTextActionMode() {
    if (mTextActionMode != nullptr) {
        mTextActionMode->finish();
        mTextActionMode = nullptr;   // finish() 经 onDestroyActionMode 也会置空, 此处双保险
    }
}

void Editor::stopTextActionModeWithPreservingSelection() {
    if (mTextActionMode != nullptr) {
        mRestartActionModeOnNextRefresh = true;
    }
    mPreserveSelection = true;
    stopTextActionMode();
    mPreserveSelection = false;
}

// =====================================================================================
//  TextActionModeCallback — port of AOSP Editor.TextActionModeCallback (Editor.java:4683).
//  现代 Android 只有一个 callback 类, 用 mode 枚举(SELECTION/INSERTION)区分。
//  CDROID 的 ActionMode::Callback 是含 std::function 的 struct, 故本类继承它、构造时
//  把 5 个 function 填成 lambda。lambda **全部值捕获 Editor\*** (不捕 this): 本对象在
//  startActionModeInternal 里栈构造、切片拷贝进 FloatingActionMode::mCallback 后即销毁,
//  故不能捕 this; Editor 寿命长于 ActionMode。
// =====================================================================================
class Editor::TextActionModeCallback : public ActionMode::Callback {
public:
    enum { SELECTION = 0, INSERTION = 1 };
    explicit TextActionModeCallback(Editor* editor, int mode) {
        const bool hasSelection = (mode == SELECTION) && editor->mTextView->hasSelection();
        // android-36 Editor.java:4745-4749 getCustomCallback: selection rides
        // the selection callback, insertion the insertion one.
        const ActionMode::Callback* custom = hasSelection
                ? &editor->mCustomSelectionActionModeCallback
                : &editor->mCustomInsertionActionModeCallback;
        onCreateActionMode = [editor, hasSelection, custom](ActionMode& am, Menu& menu)->bool {
            am.setTitle("");
            am.setSubtitle("");
            am.setTitleOptionalHint(true);
            editor->populateTextActionModeMenu(menu, hasSelection);
            // android-36 Editor.java:4725-4735: the custom callback may veto;
            // a veto collapses the selection and dismisses the mode.
            if (custom->onCreateActionMode) {
                if (!(custom->onCreateActionMode)(am, menu)) {
                    Spannable* e = editor->mTextView->getEditableText();
                    if (e) {
                        const int selEnd = Selection::getSelectionEnd(e);
                        Selection::setSelection(e, selEnd);
                    }
                    return false;
                }
            }
            return true;
        };
        // android-36 Editor.java:4808-4813: the custom callback's verdict
        // replaces the default true.
        onPrepareActionMode = [custom](ActionMode& am, Menu& menu)->bool {
            if (custom->onPrepareActionMode) return (custom->onPrepareActionMode)(am, menu);
            return true;
        };
        onActionItemClicked = [editor, custom](ActionMode& am, MenuItem& item)->bool {
            if (custom->onActionItemClicked && (custom->onActionItemClicked)(am, item)) {
                return true;
            }
            return editor->mTextView->onTextContextMenuItem(item.getItemId());
        };
        onDestroyActionMode = [editor, custom](ActionMode& am) {
            editor->mTextActionMode = nullptr;
            // android-36 Editor.java:4862-4864: forward the destroy to the
            // custom callback BEFORE the selection collapse.
            if (custom->onDestroyActionMode) (custom->onDestroyActionMode)(am);
            // 收起选区为光标 (对齐 AOSP onDestroyActionMode 的 !mPreserveSelection 分支)
            Spannable* e = editor->mTextView->getEditableText();
            if (e) {
                const int selEnd = Selection::getSelectionEnd(e);
                Selection::setSelection(e, selEnd);
            }
        };
        onGetContentRect = [editor, hasSelection](ActionMode&, View&, Rect& out) {
            editor->getTextActionModeContentRect(out, hasSelection);
        };
    }
};

// 对齐 AOSP Editor.startActionModeInternal (Editor.java:2602)
bool Editor::startActionModeInternal(int actionMode) {
    /* Re-enabled (was a product-call suppression from the clipboard-less
     * era): the text ActionMode now starts for real. The cut/copy/paste
     * MENU items remain stubs (clipboard unported) — an installed custom
     * callback sees the full lifecycle regardless, which is what the CTS
     * key-ladder and SetAndGet families observe. */
    if (mTextActionMode != nullptr) {
        mTextActionMode->invalidate();
        return false;
    }
    TextActionModeCallback callback(this, actionMode);
    mTextActionMode = mTextView->startActionMode(callback, ActionMode::TYPE_FLOATING);
    return mTextActionMode != nullptr;
}

bool Editor::startSelectionActionMode() {
    return startActionModeInternal(TextActionModeCallback::SELECTION);
}

bool Editor::startInsertionActionMode() {
    return startActionModeInternal(TextActionModeCallback::INSERTION);
}

void Editor::invalidateTextActionMode() {
    if (mTextActionMode != nullptr) mTextActionMode->invalidate();
}

// Mirrors AOSP Editor.populateMenuWithItems (Editor.java:4751): conditional
// menu.add calls (no setVisible), labels from the framework string pool,
// alphabetic shortcuts and action-bar placement per item.
void Editor::populateTextActionModeMenu(Menu& menu, bool /*hasSelection*/) {
    Context* ctx = mTextView->getContext();
    if (mTextView->canCut())
        menu.add(0, R::id::cut, ORDER_CUT,
                 ctx->getString(internal::R::string::cut))
                ->setAlphabeticShortcut('x')
                .setShowAsAction(MenuItem::SHOW_AS_ACTION_ALWAYS);
    if (mTextView->canCopy())
        menu.add(0, R::id::copy, ORDER_COPY,
                 ctx->getString(internal::R::string::copy))
                ->setAlphabeticShortcut('c')
                .setShowAsAction(MenuItem::SHOW_AS_ACTION_ALWAYS);
    if (mTextView->canPaste())
        menu.add(0, R::id::paste, ORDER_PASTE,
                 ctx->getString(internal::R::string::paste))
                ->setAlphabeticShortcut('v')
                .setShowAsAction(MenuItem::SHOW_AS_ACTION_ALWAYS);
    if (mTextView->canPasteAsPlainText())
        menu.add(0, R::id::pasteAsPlainText, ORDER_PASTE_AS_PLAIN_TEXT,
                 ctx->getString(internal::R::string::paste_as_plain_text))
                ->setShowAsAction(MenuItem::SHOW_AS_ACTION_IF_ROOM);
    if (mTextView->canSelectAllText())
        menu.add(0, R::id::select_all, ORDER_SELECT_ALL,
                 ctx->getString(internal::R::string::selectAll))
                ->setShowAsAction(MenuItem::SHOW_AS_ACTION_IF_ROOM);
}

// 对齐 AOSP Editor.onGetContentRect (Editor.java:4886)。简化: 用 selStart/selEnd 的行
// top/bottom + primaryHorizontal 近似 selection rect (精确版用 getSelectionPath +
// Path::computeBounds, CDROID Path 暂无 computeBounds)。返回屏坐标 (FloatingToolbar 期望)。
void Editor::getTextActionModeContentRect(Rect& outRect, bool hasSelection) {
    Layout* layout = mTextView->getLayout();
    const int selStart = mTextView->getSelectionStart();
    const int selEnd = mTextView->getSelectionEnd();
    if (layout == nullptr || selStart < 0 || selEnd < 0) {
        int pos[2] = {0, 0};
        mTextView->getLocationOnScreen(pos);
        outRect.set(pos[0], pos[1], mTextView->getWidth(), mTextView->getHeight());
        return;
    }
    const int startLine = layout->getLineForOffset(selStart);
    const int endLine = layout->getLineForOffset(selEnd);
    int top = layout->getLineTop(startLine);
    int bottom = layout->getLineBottom(endLine);
    const float phStart = layout->getPrimaryHorizontal(selStart);
    const float phEnd = layout->getPrimaryHorizontal(selEnd);
    int left = (int)std::min(phStart, phEnd);
    int right = (int)std::max(phStart, phEnd);
    if (!hasSelection || right <= left) {
        left = 0;
        right = mTextView->getWidth();
    }
    const int hoff = mTextView->viewportToContentHorizontalOffset();
    const int voff = mTextView->viewportToContentVerticalOffset();
    left += hoff; right += hoff; top += voff; bottom += voff;
    int pos[2] = {0, 0};
    mTextView->getLocationOnScreen(pos);
    outRect.set(pos[0] + left, pos[1] + top, right - left, bottom - top);
}
// =====================================================================================
//  Helpers
// =====================================================================================
Spannable* Editor::editable() const {
    // Editable is-a Spannable; the upcast is implicit and valid for a complete object.
    return mTextView->getEditableText();
}

int Editor::insertPosition() {
    Editable* ed = mTextView->getEditableText();
    Spannable* e = editable();
    if (ed && e) {
        const int selStart = Selection::getSelectionStart(e);
        const int selEnd = Selection::getSelectionEnd(e);
        // A real selection (start != end) is replaced by the typed text; a bare
        // caret has start == end and is left untouched.
        if (selStart >= 0 && selEnd >= 0 && selStart != selEnd) {
            const int lo = std::min(selStart, selEnd);
            const int hi = std::max(selStart, selEnd);
            ed->Delete(lo, hi);
            return lo;
        }
        if (selEnd >= 0) return selEnd;   // bare caret — insert at its offset
    }
    return 0;   // no selection yet — caret at start
}

void Editor::replace() {
    // Android.Editor.replace() hides any active cursor/span controllers and
    // shows the suggestions popup for replacement. CDROID has no suggestions
    // popup yet, so preserve the shadow semantics by hiding controllers.
    hideCursorControllers();

    int middle = (mTextView->getSelectionStart() + mTextView->getSelectionEnd()) / 2;
    if (Spannable* e = editable()) Selection::setSelection(e, middle);
}
// =====================================================================================
//  Lifecycle
// =====================================================================================
void Editor::onAttachedToWindow() {
    // AOSP Editor.java:701 — an error set while detached shows on attach.
    if (mShowErrorAfterAttach) {
        showError();
        mShowErrorAfterAttach = false;
    }

    // Android attaches controller listeners and spell-check helpers here.
    // CDROID does not yet implement those systems. Resume blinking the cursor
    // when the view is reattached, as Android does.
    if(mTextView->hasSelection()){
        //refreshTextActionMode();
    }
    mShowCursor = SystemClock::uptimeMillis();
    resumeBlink();
}

void Editor::onDetachedFromWindow() {
    // AOSP Editor.java:739 — the balloon does not outlive the attach.
    if (mError != nullptr) {
        hideError();
    }

    // Android detaches controllers, hides popups, and cancels pending IME
    // callbacks. CDROID suspends the blink state and hides cursor controllers.
    suspendBlink();
    hideCursorControllers();
}

int64_t Editor::getLastTouchOffsets()const{
    //SelectionModifierCursorController selectionController = getSelectionController();
    const int minOffset = 0;//selectionController.getMinTouchOffset();
    const int maxOffset = 0;//selectionController.getMaxTouchOffset();
    return TextUtils::packRangeInLong(minOffset, maxOffset);
}

void Editor::onFocusChanged(bool focused, int /*direction*/, Rect* /*previouslyFocusedRect*/) {
    // Android.Editor.onFocusChanged preserves the last tap position, invokes
    // MovementMethod.onTakeFocus, and updates selection/highlight state.
    mShowCursor = SystemClock::uptimeMillis();
    //ensureEndedBatchEdit();
    if (focused) {
        Spannable* e = editable();
        const int selStart = mTextView->getSelectionStart();
        const int selEnd = mTextView->getSelectionEnd();
        // mSelectAllOnFocus lives on TextView now; Editor reaches it via friendship.
        const bool isFocusHighlighted = mSelectAllOnFocus && selStart == 0
                && selEnd == mTextView->length();

        mCreatedWithASelection = mFrozenWithFocus && mTextView->hasSelection()
                && !isFocusHighlighted;

        if (!mFrozenWithFocus || selStart < 0 || selEnd < 0) {
            const int lastTapPosition = getLastTapPosition();
            if (lastTapPosition >= 0 && e) {
                Selection::setSelection(e, lastTapPosition);
            }

            if (MovementMethod* mm = mTextView->getMovementMethod()) {
                if (e) mm->onTakeFocus(*mTextView, *e, /*direction*/ 0);
            }

            if (mSelectAllOnFocus) {
                mTextView->selectAllText();
            }

            mTouchFocusSelected = true;
        }

        mFrozenWithFocus = false;
        mSelectionMoved = false;
        mCursorVisible = true;
        // AOSP Editor.java:1635 — focus shows a pending error.
        if (mError != nullptr) {
            showError();
        }
        resumeBlink();
    } else {
        // AOSP Editor.java:1641 — focus loss takes the balloon down.
        if (mError != nullptr) {
            hideError();
        }
        /* AOSP calls the BALANCED mTextView.endBatchEdit() here (Editor.java:
         * 1645): with no batch open the nesting goes negative and the
         * onEndBatchEdit hook never fires. The port's raw-hook call fired it
         * unconditionally — the CTS spy pair caught it (a zero-width layout
         * clears focus, and the end hook counted an end no begin opened). */
        mTextView->endBatchEdit();
        hideCursorControllers();
        suspendBlink();
        ensureNoSelectionIfNonSelectable();
        // Android also cancels selection/action-mode on focus loss. That is
        // still deferred in CDROID's current foundation pass.
    }
}

void Editor::onWindowFocusChanged(bool hasWindowFocus) {
    if (hasWindowFocus) {
        resumeBlink();
        // Android refreshes text action mode when the window returns focus.
        // CDROID defers action mode state until the selection/handle pass.
    } else {
        suspendBlink();
        hideCursorControllers();
        ensureNoSelectionIfNonSelectable();
        mTextView->endBatchEdit();
        // Android hides popups and controllers before parent focus loss.
    }
}

void Editor::ensureNoSelectionIfNonSelectable() {
    if (!mTextView->canSelectText() && mTextView->hasSelection()) {
        const int len = mTextView->length();
        Spannable* e = editable();
        if (e) Selection::setSelection(e, len, len);
    }
}

void Editor::createInputContentTypeIfNeeded() {
    if (mInputContentType == nullptr) {
        mInputContentType = new InputContentType();
    }
}
// =====================================================================================
//  Cursor blink + geometry / draw  (faithful ports of android.widget.Editor)
//  (isCursorVisible is inline in editor.h: mCursorVisible && isEditing().)
// =====================================================================================
bool Editor::shouldBlink() const {
    // Android.shouldBlink: visible, focused, the window is visible, and the
    // selection is a zero-length caret.
    if (!isCursorVisible() || !mTextView->isFocused()) return false;

    Spannable* e = editable();
    const int start = e ? Selection::getSelectionStart(e) : -1;
    if (start < 0) return false;
    const int end = e ? Selection::getSelectionEnd(e) : -1;
    if (end < 0) return false;
    return start == end;
}

bool Editor::shouldRenderCursor() const {
    // Android.shouldRenderCursor: on during the first half of each 2*BLINK cycle
    // since mShowCursor, or always when mRenderCursorRegardlessTiming.
    if (!isCursorVisible()) return false;
    if (mRenderCursorRegardlessTiming) return true;
    const int64_t showCursorDelta = SystemClock::uptimeMillis() - mShowCursor;
    return (showCursorDelta % (2 * BLINK)) < BLINK;
}


void Editor::makeBlink() {
    // Android.makeBlink: stamp the blink start time, (un)cancel, then schedule (or
    // drop) the Blink runnable.
    if (shouldBlink()) {
        if(mTextView->getLayout()!=nullptr){
            mTextView->invalidateCursorPath();
        }
        mShowCursor = SystemClock::uptimeMillis();
        mBlinkCancelled = false;
        mTextView->removeCallbacks(mBlink);
        mTextView->postDelayed(mBlink, BLINK);
    } else {
        mTextView->removeCallbacks(mBlink);
    }
}

void Editor::suspendBlink() {
    // Android.suspendBlink == mBlink.cancel(): remove the pending tick + mark cancelled.
    if (!mBlinkCancelled) {
        if (mTextView) mTextView->removeCallbacks(mBlink);
        mBlinkCancelled = true;
    }
}

void Editor::resumeBlink() {
    if(mTextView!=nullptr){
        mTextView->removeCallbacks(mBlink);
    }
    mBlinkCancelled = false;
    makeBlink();
}

void Editor::adjustInputType(bool password, bool passwordInputType,
        bool webPasswordInputType, bool numberPasswordInputType) {
    // mInputType has been set from inputType, possibly modified by mInputMethod.
    // Specialize mInputType to [web]password if we have a text class and the original input
    // type was a password.
    if ((mInputType & InputType::TYPE_MASK_CLASS) == InputType::TYPE_CLASS_TEXT) {
        if (password || passwordInputType) {
            mInputType = (mInputType & ~(InputType::TYPE_MASK_VARIATION))
                    | InputType::TYPE_TEXT_VARIATION_PASSWORD;
        }
        if (webPasswordInputType) {
            mInputType = (mInputType & ~(InputType::TYPE_MASK_VARIATION))
                    | InputType::TYPE_TEXT_VARIATION_WEB_PASSWORD;
        }
    } else if ((mInputType & InputType::TYPE_MASK_CLASS) == InputType::TYPE_CLASS_NUMBER) {
        if (numberPasswordInputType) {
            mInputType = (mInputType & ~(InputType::TYPE_MASK_VARIATION))
                    | InputType::TYPE_NUMBER_VARIATION_PASSWORD;
        }
    }
}

void Editor::loadCursorDrawable() {
    // Android.loadCursorDrawable: (re)fetch the host's cursor drawable.
    // Unconditional on purpose: TextView::setTextCursorDrawable frees the
    // replaced drawable (Java's GC only detaches it), so a null-guarded
    // cache would alias freed memory; always re-bind the live drawable.
    mDrawableForCursor = mTextView->getTextCursorDrawable();
}

Drawable* Editor::getCursorDrawable() const {
    // Android.getCursorDrawable.
    return mDrawableForCursor;
}

int Editor::clampHorizontalPosition(Drawable* drawable, float horizontal) {
    horizontal = std::max(0.5f, horizontal - 0.5f);

    int drawableWidth = 0;
    if (drawable != nullptr) {
        drawable->getPadding(mTempRect);
        drawableWidth = drawable->getIntrinsicWidth();
    } else {
        mTempRect.setEmpty();
    }

    const int scrollX = mTextView->getScrollX();
    const float horizontalDiff = horizontal - scrollX;
    const int viewClippedWidth = mTextView->getWidth()
            - mTextView->getCompoundPaddingLeft() - mTextView->getCompoundPaddingRight();

    int left;
    if (horizontalDiff >= (viewClippedWidth - 1.f)) {
        // at the rightmost position
        left = viewClippedWidth + scrollX - (drawableWidth - mTempRect.width);
    } else if (std::abs(horizontalDiff) <= 1.f
            || (TextUtils::isEmpty(mTextView->mText)
                && (TextView::VERY_WIDE - scrollX) <= (viewClippedWidth + 1.f)
                && horizontal <= 1.f)) {
        // at the leftmost position
        left = scrollX - mTempRect.left;
    } else {
        left = (int) horizontal - mTempRect.left;
    }
    return left;
}

void Editor::updateCursorPosition(int top, int bottom, float horizontal) {
    loadCursorDrawable();
    const int left = clampHorizontalPosition(mDrawableForCursor, horizontal);
    const int width = mDrawableForCursor->getIntrinsicWidth();
    const int y = top - mTempRect.top;
    const int h = (bottom + mTempRect.height) - y;
    mDrawableForCursor->setBounds(left, top-mTempRect.top, (width<0?2:width), h);
}

void Editor::updateCursorPosition() {
    loadCursorDrawable();
    if(mDrawableForCursor==nullptr){
        return ;
    }
    Layout* layout = mTextView->getLayout();
    // No layout yet (empty text before the first traversal — AOSP always has a
    // Layout instance, the port builds lazily): nothing to position against.
    if (layout == nullptr) return;
    // Ported from Android Editor.updateCursorPosition() (Editor.java:2428): use
    // selection START and map through OffsetMapping with the CURSOR strategy so a
    // length-altering transformation (e.g. password dots) positions the caret right.
    const int offset = mTextView->getSelectionStart();
    const int transformedOffset = mTextView->originalToTransformed(offset,
            OffsetMapping::MAP_STRATEGY_CURSOR);
    const int line = layout->getLineForOffset(transformedOffset);
    const int top = layout->getLineTop(line);
    const int bottom = layout->getLineBottomWithoutSpacing(line);   // includeLineSpacing=false
    const bool clamped = layout->shouldClampCursor(line);
    const float horizontal = layout->getPrimaryHorizontal(transformedOffset, clamped);

    updateCursorPosition(top,bottom,horizontal);
}

void Editor::invalidateCursorPath() {
    // Android.Editor delegates to TextView.invalidateCursorPath() (the Blink
    // runnable invalidates the caret region through this on each half-cycle).
    mTextView->invalidateCursorPath();
}

void Editor::invalidateCursor() {
    updateCursorPosition();
    // mCaretRect is gone; invalidate the whole view (the cursor drawable moved).
    // TODO(android): invalidate just the union of the old+new cursor rect, as Android
    //                does via the cursor Rect it tracks.
    mTextView->invalidate(true);
}

void Editor::invalidateTextDisplayList() {
    mTextView->invalidate(true);
}

void Editor::drawCursor(Canvas& canvas, int cursorOffsetVertical) {
    // Mirrors the gate in Android.TextView.onDraw / Editor.onDraw: only the caret
    // (zero-width selection) is drawn here; a real selection is a highlight path.
    const bool translate = cursorOffsetVertical != 0;
    if (translate) canvas.translate(0, cursorOffsetVertical);
    if (mDrawableForCursor != nullptr) {
        mDrawableForCursor->draw(canvas);
    }
    if (translate) canvas.translate(0, -cursorOffsetVertical);
    // NOTE: do NOT call TextView::onDrawCaret here. That legacy path re-applies
    // mCaretRect bounds to the SAME drawable object (mDrawableForCursor aliases
    // TextView::mCursorDrawable) and redraws it — which fills the whole edit box
    // with the cursor color. Android's Editor.drawCursor draws the cursor once.
}

// =====================================================================================
//  Selection
// =====================================================================================
//  Selection — Android EditText owns setSelection/selectAll/extendSelection as
//  Selection:: convenience wrappers; Editor calls Selection:: directly.
// =====================================================================================

// =====================================================================================
//  Text-change hook
// =====================================================================================
void Editor::sendOnTextChanged(int /*start*/, int /*before*/, int /*after*/) {
    // The buffer changed: refresh cursor geometry, reset blink timing, and hide
    // active cursor controllers. Android also updates spell-check spans and
    // selection action mode helpers here; those subsystems are still deferred.
    invalidateTextDisplayList();
    //updateCursorPosition();
    makeBlink();
    hideCursorControllers();
    prepareCursorControllers();
}

// =====================================================================================
//  Editing input — key handling (ported from EditText::onKeyDown)
// =====================================================================================
bool Editor::onKeyDown(int keyCode, KeyEvent& event) {
    Editable* editable = mTextView->getEditableText();
    if (editable == nullptr) return false;

    // Delegate navigation keys (arrows/page/home/end + ctrl/alt/shift modifiers)
    // to the movement method — Android's TextView.onKeyDown → mMovement.onKeyDown.
    // Editing keys (BACKSPACE/DEL/ENTER/typing) fall through to the switch below.
    if (MovementMethod* mm = mTextView->getMovementMethod()) {
        Spannable* sp = editable;   // Editable is-a Spannable; the local pointer
                                    // upcasts directly (avoids the shadowed editable()).
        if (sp != nullptr && mm->onKeyDown(*mTextView, *sp, keyCode, event)) {
            // The movement method updated the Selection spans but did NOT touch the
            // cursor drawable's bounds — reposition it before invalidating, otherwise
            // the caret is redrawn at its stale offset. makeBlink() also re-stamps
            // mShowCursor so shouldRenderCursor() is back in its ON phase; without it
            // the caret draws against a stale blink start time and intermittently
            // disappears (it only comes back once the cycle randomly lands ON again).
            makeBlink();
            invalidateCursor();
            return true;
        }
    }

    const int len = (int)editable->length();
    (void)len;

    // ENTER is handled here, not in the KeyListener: Android routes it through
    // TextView (onEditorAction / newline insertion gated on single-line), and the
    // QwertyKeyListener would otherwise insert '\n' unconditionally. Insert at the
    // caret (replacing any selection) for multi-line editors only.
    if (keyCode == KeyEvent::KEYCODE_ENTER) {
        if (!mTextView->isSingleLine()) {
            const int where = insertPosition();
            editable->insert(where, SpannedString(std::u16string(1, u'\n')));
            Selection::setSelection(editable, where + 1);
            makeBlink();
            invalidateCursor();
            return true;
        }
        return false;   // single-line: ENTER not handled (focus advance not ported)
    }

    // Editing keys (BACKSPACE/DEL delete + character typing) are routed through the
    // ported Android KeyListener stack (TextKeyListener → QwertyKeyListener /
    // DigitsKeyListener → BaseKeyListener → MetaKeyKeyListener) in
    // src/gui/text/method/. This replaces the former hand-written switch that stood
    // in for the KeyListener role. Selection/caret bookkeeping lives inside the
    // listener chain (and Selection spans), same as Android.
    if (KeyListener* kl = mTextView->getKeyListener()) {
        if (kl->onKeyDown(*mTextView, *editable, keyCode, event)) {
            makeBlink();
            // Reposition the cursor drawable to the new Selection, then invalidate.
            invalidateCursor();
            return true;
        }
    }

    return false;
}

// wchar_t on this platform (glibc/Linux, LSB) is a 32-bit UTF-32 code unit; the
// old per-element (char16_t) casts truncated astral-plane characters (emoji,
// CJK Ext-B ...) to their low 16 bits. Encode code points above the BMP as
// proper surrogate pairs. Lone surrogates cannot occur in UTF-32 input;
// out-of-range values are dropped.
static void appendWcsAsU16(std::u16string& out, const std::wstring& text) {
    for (wchar_t ch : text) {
        const uint32_t cp = (uint32_t)ch;
        if (cp <= 0xFFFF) {
            out.push_back((char16_t)cp);
        } else if (cp <= 0x10FFFF) {
            const uint32_t v = cp - 0x10000;
            out.push_back((char16_t)(0xD800 + (v >> 10)));
            out.push_back((char16_t)(0xDC00 + (v & 0x3FF)));
        }
    }
}

int Editor::commitText(const std::wstring& text) {
    Editable* editable = mTextView->getEditableText();
    if (editable == nullptr) return 0;
    std::u16string u16;
    appendWcsAsU16(u16, text);
    /* AOSP InputConnection.commitText: "the composing text is removed and the
     * given text committed in its place" - a commit while a composing region
     * is open REPLACES the region (the IME's word/pick commits ride this);
     * otherwise insert at the caret (replacing any active selection). */
    int where;
    int composingLen = 0;
    /* Composing-cache validation: mComposingSpan/[start,end) describe the
     * buffer that was live when setComposingText ran. A host setText swap
     * since then frees that buffer and sweeps the owned span, leaving the
     * cache pointing at freed memory (AOSP keeps no such cache - composing
     * is re-discovered through SPAN_COMPOSING flags on the live buffer).
     * Crash #13 round 2: the swap landed between the last keystroke and
     * the space commit; removeSpan on the stale pointer faults. */
    if (mComposingStart >= 0 && mComposingSpan != nullptr
            && editable->getSpanStart(mComposingSpan) < 0) {
        LOGW("commitText: composing span %p not on buffer %p (text swapped) - reset",
             (void*)mComposingSpan, (void*)editable);
        mComposingSpan = nullptr;
        mComposingStart = mComposingEnd = -1;
    }
    if (mComposingStart >= 0) {
        composingLen = mComposingEnd - mComposingStart;
        /* Capture `where` BEFORE the removeSpan/Delete watcher storms: they
         * can fire the same focus handoff -> IMM finishComposing re-entry as
         * setComposingText's storms (which resets mComposingStart to -1), and
         * reading it after the storm would feed that -1 to insert() below. */
        where = mComposingStart;
        if (mComposingSpan) { editable->removeSpan(mComposingSpan); mComposingSpan = nullptr; }
        if (composingLen > 0) editable->Delete(where, mComposingEnd);
        mComposingStart = mComposingEnd = -1;
    } else {
        where = insertPosition();
    }
    /* Re-fetch after the removeSpan/Delete watcher storm: a watcher may have
     * called setText on the host, and the port frees the replaced
     * CharSequence immediately (Java GC would not) - the cached `editable`
     * would dangle into the insert below. Editing continues on the buffer
     * that is live NOW (AOSP semantics: edits land in the current buffer). */
    if ((editable = mTextView->getEditableText()) == nullptr) return 0;
    const int lengthBeforeCommit = (int)editable->length();
    editable->insert(where, SpannableStringBuilder(u16));
    /* The insert fires the same watcher storm - re-fetch once more before
     * the trailing cursor math and Selection (same swap hazard). */
    if ((editable = mTextView->getEditableText()) == nullptr) return (int)u16.size();
    const int lengthAfterCommit = (int)editable->length();
    // InputFilters may reject or truncate the IME text; only advance over what
    // survived (a composing replace also removed composingLen chars first).
    const int acceptedLength = std::max(0, lengthAfterCommit - lengthBeforeCommit + composingLen);
    const int cursorPosition = std::min(where + acceptedLength, lengthAfterCommit);
    Selection::setSelection(editable, cursorPosition);
    makeBlink();
    mTextView->invalidate(true);
    return (int)u16.size();
}

void Editor::setComposingText(const std::wstring& text) {
    Editable* editable = mTextView->getEditableText();
    if (editable == nullptr) return;
    std::u16string u16;
    appendWcsAsU16(u16, text);
    /* Drop the previous span BEFORE any Delete: an owned span intersecting a
     * deleted range is freed by the container, and a dangling pointer here
     * would UAF on the next removeSpan. Same composing-cache validation as
     * commitText: after a host setText swap the cached span (and the
     * [start,end) interval) describe the freed buffer - reset both instead
     * of touching the stale pointer. */
    if (mComposingSpan != nullptr && editable->getSpanStart(mComposingSpan) < 0) {
        LOGW("setComposingText: composing span %p not on buffer %p (text swapped) - reset",
             (void*)mComposingSpan, (void*)editable);
        mComposingSpan = nullptr;
        mComposingStart = mComposingEnd = -1;
    }
    if (mComposingSpan) { editable->removeSpan(mComposingSpan); mComposingSpan = nullptr; }
    if (mComposingStart < 0) {
        /* A region that doesn't exist yet replaces the current selection
         * (insertPosition deletes a real selection - same rule as typing). */
        mComposingStart = insertPosition();
        mComposingEnd = mComposingStart;
    }
    if (mComposingEnd > mComposingStart)
        editable->Delete(mComposingStart, mComposingEnd);
    /* Re-fetch after the Delete watcher storm (a watcher may swap the host
     * buffer; the port frees the old one immediately) and clamp the region
     * to it before inserting. */
    if ((editable = mTextView->getEditableText()) == nullptr) return;
    /* Re-entrancy guard, Delete-storm variant (same mechanism as the tail
     * guard below): the Delete above reverts the field to its last VALID
     * text (e.g. "12x" -> "12"), the watcher re-parses THAT, a field
     * handoff runs, THIS editor loses focus -> IMM hideSoftInput ->
     * finishComposingText RE-ENTERS on this same Editor and resets the
     * composing cache to -1 — while this call sits between its Delete and
     * insert. Without the guard the -1 flows straight into insert() and
     * u16string::replace throws ("__pos = -1 > size()"). AOSP cannot
     * interleave here (its InputConnection is cross-process/async); the
     * in-process IMM's synchronous focus handoff is port-specific, so every
     * storm phase must re-validate the cache. */
    if (mComposingStart < 0) {
        LOGW("setComposingText: composing cache reset by the Delete storm "
             "(handoff -> IMM finishComposing) - finalize only");
        return;
    }
    if (mComposingStart > (int)editable->length()) mComposingStart = (int)editable->length();
    if (mComposingEnd > mComposingStart) mComposingEnd = mComposingStart;
    if (!u16.empty())
        editable->insert(mComposingStart, SpannableStringBuilder(u16));
    mComposingEnd = mComposingStart + (int)u16.size();
    if (u16.empty()) {
        /* Backspacing the last composing char: the region is gone from the
         * field - finalize (bookkeeping only; text was already removed). */
        mComposingStart = mComposingEnd = -1;
        return;
    }
    /* The insert's own watcher storm can swap the host buffer AGAIN (the
     * crash-13 family: a watcher calling setText inside afterTextChanged
     * frees the buffer we just inserted into, mid-call). Re-fetch and clamp
     * to the live buffer before installing the span - setSpan past the end
     * throws, and a swallowed insert (superseded by the swap) leaves
     * nothing to underline anyway. */
    if ((editable = mTextView->getEditableText()) == nullptr) return;
    /* Re-entrancy guard (the STEP-907 crash, repro'd via the TimePicker
     * text-input dialog): the insert's watcher storm can run a watcher's
     * focus handoff -> requestFocus(next field) -> THIS editor loses focus
     * -> IMM hideSoftInputFromView -> the IME controller's finishComposing
     * -> Editor::finishComposingText RE-ENTRANTLY on this same Editor —
     * which resets mComposingStart/mComposingEnd to -1 while THIS call is
     * still in flight. The one-way clamps below only LOWER the bounds, so
     * start=-1/end=0 (-1 + u16.size()) sails through to setSpan and throws
     * "setSpan starts before 0". AOSP has no cross-call cache (composing
     * lives in the buffer's SPAN_COMPOSING flags), so this double-entry
     * window is port-specific; the honest translation of "the composing
     * was finalized mid-flight" is to stop: the re-entrant finish already
     * removed any span, there is nothing left to underline. */
    if (mComposingStart < 0) {
        LOGW("setComposingText: composing reset re-entrantly mid-call "
             "(focus handoff -> IMM finishComposing) - finalize only");
        return;
    }
    if (mComposingEnd > (int)editable->length()) mComposingEnd = (int)editable->length();
    if (mComposingStart > mComposingEnd) mComposingStart = mComposingEnd;
    mComposingSpan = new UnderlineSpan();
    editable->setSpan(mComposingSpan, mComposingStart, mComposingEnd,
                      Spanned::SPAN_EXCLUSIVE_EXCLUSIVE | Spanned::SPAN_COMPOSING);
    Selection::setSelection(editable, mComposingEnd);
    makeBlink();
    mTextView->invalidate(true);
}

void Editor::finishComposingText() {
    if (mComposingStart < 0) return;
    Editable* editable = mTextView->getEditableText();
    /* Same composing-cache validation as commitText/setComposingText: skip
     * the stale span after a buffer swap instead of removing freed memory. */
    if (editable && mComposingSpan) {
        if (editable->getSpanStart(mComposingSpan) >= 0) {
            editable->removeSpan(mComposingSpan);
        } else {
            LOGW("finishComposingText: composing span %p not on buffer %p (text swapped) - skip",
                 (void*)mComposingSpan, (void*)editable);
        }
    }
    mComposingSpan = nullptr;
    mComposingStart = mComposingEnd = -1;
    mTextView->invalidate(true);
}

bool Editor::onTouchEvent(MotionEvent& event) {
    if (mTextView->getLayout() == nullptr) return false;

    const bool filterOutEvent = shouldFilterOutTouchEvent(event);
    mLastButtonState = event.getButtonState();
    if (filterOutEvent) {
        if (event.getActionMasked() == MotionEvent::ACTION_UP) {
            mIgnoreActionUpEvent = true;
        }
        return false;
    }

    const int action = event.getActionMasked();
    const float x = event.getX();
    const float y = event.getY();
    const int offset = mTextView->getOffsetForPosition(x, y);

    // Android's Editor.onTouchEvent also dispatches to the insertion/selection
    // controllers; CDROID has no handle controllers yet, so this is a simplified
    // gesture port that retains caret placement and drag selection.
    if (action == MotionEvent::ACTION_DOWN) {
        mTouchFocusSelected = false;
        mIgnoreActionUpEvent = false;
        mLastButtonState = event.getButtonState();
        mLastTouchOffset = offset;

        const int64_t now = (int64_t)event.getEventTime();
        const int64_t timeoutMS = (int64_t)ViewConfiguration::getDoubleTapTimeout();
        const float dx = x - mLastUpX, dy = y - mLastUpY;
        const float slop = (float)ViewConfiguration::getDoubleTapSlop();
        const bool inMultiTapWindow = (mLastUpTime != 0)
                && ((now - mLastUpTime) <= timeoutMS)
                && ((dx * dx + dy * dy) <= (slop * slop));
        mTapCount = inMultiTapWindow ? mTapCount + 1 : 1;
        if (mTapCount > 3) mTapCount = 1;
        // editable() is getEditableText() - NOT an Editable when the text
        // was set as a non-EDITABLE buffer; Selection needs a Spannable or
        // it walks a null (reviewer 56).
        Spannable* tapTarget = dynamic_cast<Spannable*>(editable());
        if (tapTarget != nullptr) {
            if (mTapCount == 2) {
                selectCurrentWord();
            } else if (mTapCount >= 3) {
                Selection::selectAll(tapTarget);
            } else {
                Selection::setSelection(tapTarget, offset);
            }
        }
        makeBlink();
    } else if (action == MotionEvent::ACTION_MOVE) {
        // Same guard as the tap branch above: editable() is not a Spannable
        // when the buffer is non-EDITABLE - extendSelection would walk null.
        Spannable* moveTarget = dynamic_cast<Spannable*>(editable());
        if (moveTarget != nullptr) {
            Selection::extendSelection(moveTarget, offset);
        }
    }
    return true;
}

bool Editor::shouldFilterOutTouchEvent(MotionEvent& event) const {
    if (!event.isFromSource(InputDevice::SOURCE_MOUSE)) {
        return false;
    }
    const bool primaryButtonStateChanged =
            ((mLastButtonState ^ event.getButtonState()) & MotionEvent::BUTTON_PRIMARY) != 0;
    const int action = event.getActionMasked();
    if ((action == MotionEvent::ACTION_DOWN || action == MotionEvent::ACTION_UP)
            && !primaryButtonStateChanged) {
        return true;
    }
    if (action == MotionEvent::ACTION_MOVE && !event.isButtonPressed(MotionEvent::BUTTON_PRIMARY)) {
        return true;
    }
    return false;
}

void Editor::onTouchUpEvent(MotionEvent& event) {
    // Record this tap (time + position) so the next ACTION_DOWN can recognize a
    // double-tap (UP→DOWN within DOUBLE_TAP_TIMEOUT + DOUBLE_TAP_SLOP). The
    // drag-handle / action-mode teardown Android also does here arrives with the
    // handles / action-mode passes.
    mLastUpTime = (int64_t)event.getEventTime();
    mLastUpX = event.getX();
    mLastUpY = event.getY();

    // AOSP Editor.onTouchUpEvent: move the caret to the tapped offset. Focus
    // was already taken synchronously by View.onTouchEvent's UP branch (the
    // focusTaken block) before TextView got here, so the FIRST tap on an
    // unfocused editor both focuses it and positions the caret -- one tap, not
    // two. selectAllOnFocus keeps its whole-text selection (selectAllGotFocus);
    // the action-mode/handles/spell-check follow-ups arrive with those passes.
    const bool selectAllGotFocus = mSelectAllOnFocus && mTextView->didTouchFocusSelect();
    CharSequence& text = mTextView->getText();
    if (!selectAllGotFocus && text.length() > 0) {
        const int offset = mTextView->getOffsetForPosition(event.getX(), event.getY());
        Selection::setSelection(dynamic_cast<Spannable*>(&text), offset);
    }
}

int Editor::getLastTapPosition() const {
    if (mLastTouchOffset >= 0 && mTextView && mLastTouchOffset <= mTextView->length()) {
        return mLastTouchOffset;
    }
    return -1;
}

bool  Editor::needsToSelectAllToSelectWordOrParagraph() const{
    if (mTextView->hasPasswordTransformationMethod()) {
        // Always select all on a password field.
        // Cut/copy menu entries are not available for passwords, but being able to select all
        // is however useful to delete or paste to replace the entire content.
        return true;
    }

    const int inputType = mTextView->getInputType();
    const int klass = inputType & InputType::TYPE_MASK_CLASS;
    const int variation = inputType & InputType::TYPE_MASK_VARIATION;

    // Specific text field types: select the entire text for these
    if (klass == InputType::TYPE_CLASS_NUMBER
            || klass == InputType::TYPE_CLASS_PHONE
            || klass == InputType::TYPE_CLASS_DATETIME
            || variation == InputType::TYPE_TEXT_VARIATION_URI
            || variation == InputType::TYPE_TEXT_VARIATION_EMAIL_ADDRESS
            || variation == InputType::TYPE_TEXT_VARIATION_WEB_EMAIL_ADDRESS
            || variation == InputType::TYPE_TEXT_VARIATION_FILTER) {
        return true;
    }
    return false;
}

bool Editor::selectCurrentParagraph(){
    if (!mTextView->canSelectText()) {
        return false;
    }

    if (needsToSelectAllToSelectWordOrParagraph()) {
        return mTextView->selectAllText();
    }

    const int64_t lastTouchOffsets = getLastTouchOffsets();
    const int minLastTouchOffset = TextUtils::unpackRangeStartFromLong(lastTouchOffsets);
    const int maxLastTouchOffset = TextUtils::unpackRangeEndFromLong(lastTouchOffsets);

    const long paragraphsRange = getParagraphsRange(minLastTouchOffset, maxLastTouchOffset);
    const int start = TextUtils::unpackRangeStartFromLong(paragraphsRange);
    const int end = TextUtils::unpackRangeEndFromLong(paragraphsRange);
    if (start < end) {
        Selection::setSelection(dynamic_cast<Spannable*>(&mTextView->getText()), start, end);
        return true;
    }
    return false;
}

int64_t Editor::getParagraphsRange(int startOffset, int endOffset){
    const int startOffsetTransformed = mTextView->originalToTransformed(startOffset,
            OffsetMapping::MAP_STRATEGY_CURSOR);
    const int endOffsetTransformed = mTextView->originalToTransformed(endOffset,
            OffsetMapping::MAP_STRATEGY_CURSOR);
    const Layout* layout = mTextView->getLayout();
    if (layout == nullptr) {
        return TextUtils::packRangeInLong(-1, -1);
    }
    const CharSequence* text = layout->getText();
    int minLine = layout->getLineForOffset(startOffsetTransformed);
    // Search paragraph start.
    while (minLine > 0) {
        const int prevLineEndOffset = layout->getLineEnd(minLine - 1);
        if (text->charAt(prevLineEndOffset - 1) == '\n') {
            break;
        }
        minLine--;
    }
    int maxLine = layout->getLineForOffset(endOffsetTransformed);
    // Search paragraph end.
    while (maxLine < layout->getLineCount() - 1) {
        const int lineEndOffset = layout->getLineEnd(maxLine);
        if (text->charAt(lineEndOffset - 1) == '\n') {
            break;
        }
        maxLine++;
    }
    const int paragraphStart = mTextView->transformedToOriginal(layout->getLineStart(minLine),
            OffsetMapping::MAP_STRATEGY_CURSOR);
    const int paragraphEnd = mTextView->transformedToOriginal(layout->getLineEnd(maxLine),
            OffsetMapping::MAP_STRATEGY_CURSOR);
    return TextUtils::packRangeInLong(paragraphStart, paragraphEnd);

}
bool Editor::selectCurrentWord() {
    Spannable* e = editable();
    if(!mTextView->canSelectText()||e==nullptr){
        return false;
    }
    if(needsToSelectAllToSelectWordOrParagraph()){
        /* The select-all fallback is still a successful "select the text under
         * the press" - it must open the floating SELECTION menu like the word
         * branch below does, otherwise a long press on a single-line editor
         * selects the text yet leaves the menu closed. */
        if (!mTextView->selectAllText()) return false;
        startSelectionActionMode();
        return true;
    }

    const int offset = mLastTouchOffset;
    const int len = mTextView->length();
    if (offset < 0 || offset > len) return false;

    // Port of android.widget.Editor.selectCurrentWord(): find the word boundaries
    // around the touch offset via WordIterator, then set the selection. Deferred
    // (not in this foundation): URLSpan selection and the
    // needsToSelectAllToSelectWordOrParagraph / getCharClusterRange fallbacks.
    WordIterator wordIterator;
    wordIterator.setCharSequence(e, offset, offset);
    const int selStart = wordIterator.getBeginning(offset);
    const int selEnd = wordIterator.getEnd(offset);

    LOGD("selStart=%d selEnd=%d",selStart,selEnd);
    if (selStart == WordIterator::DONE || selEnd == WordIterator::DONE || selStart == selEnd) {
        return false; // not inside a word (whitespace/edge) — nothing to select
    }

    Selection::setSelection(e, selStart, selEnd);
    // Cursor update is driven by the Selection span change via spanChange.
    mTextView->invalidate(true);
    // 选词后弹出文本选择 ActionMode (双击选词 → FloatingToolbar)。
    startSelectionActionMode();
    return true;
}

// 对齐 AOSP Editor.performLongClick (Editor.java:1483)。简化: 无 accessibility 分支、
// InsertionPointCursorController、选择手柄 drag、touchPositionIsInSelection, 取默认分支:
// 长按文字 → selectCurrentWord (成功则由 selectCurrentWord 弹 selection ActionMode);
// 选词失败(空白) → 插入 ActionMode。
bool Editor::performLongClick(bool handled) {
    if (handled) return handled;
    if (mTextView->length() <= 0) return handled;
    /* android-36 Editor.performLongClick + the selection controller's DOWN arm
     * (Editor.java:1500/:6999): the release that follows a long press must not
     * be read as a tap - onTouchUpEvent would drop the caret into the selection
     * the long press just made (collapsing it) and the floating menu would be
     * dismissed with it. Mark the next ACTION_UP as discardable; TextView's UP
     * arm consumes the flag (TextView.java:13279-13292). */
    const bool selected = selectCurrentWord();
    if (!selected) {
        startInsertionActionMode();
    }
    mDiscardNextActionUp = true;
    return handled;
}

void Editor::onDraw(Canvas& canvas, Layout* layout, Path* highlight, Paint& highlightPaint, int cursorOffsetVertical){
    const int selectionStart = mTextView->getSelectionStart();
    const int selectionEnd = mTextView->getSelectionEnd();

    // Android Editor.onDraw reports the full text to the IME here when in extract
    // mode (imm.isActive(mTextView) + reportExtractedText()) and draws the
    // correction highlighter. Neither extract mode nor InputMethodState/
    // mCorrectionHighlighter is ported, and the in-process IMM needs no extracted
    // text (it commits directly into the buddy view), so this block stays deferred.

    if (highlight != nullptr && selectionStart == selectionEnd && mDrawableForCursor != nullptr) {
        drawCursor(canvas, cursorOffsetVertical);
        // Rely on the drawable entirely, do not draw the cursor line.
        highlight = nullptr;
    }
    /*if (mSelectionActionModeHelper != nullptr) {
        mSelectionActionModeHelper.onDraw(canvas);
        if (mSelectionActionModeHelper.isDrawingHighlight()) {
            highlight = nullptr;
        }
    }*/
    /*if (mTextView.canHaveDisplayList() && canvas.isHardwareAccelerated()) {
        drawHardwareAccelerated(canvas, layout, highlight, highlightPaint,cursorOffsetVertical);
    } else */{
        layout->draw(canvas, highlight, &highlightPaint, cursorOffsetVertical);
    }
}
// =====================================================================================
//  Android public API forwarded from TextView
// =====================================================================================
bool Editor::isCursorVisible() const{
    return mCursorVisible&&mTextView->isTextEditable();
}

void Editor::beginBatchEdit() {
    // Android nests on mInputMethodState.mBatchEditNesting and, on the outermost
    // batch, defers IME updates. CDROID has no InputConnection yet, so just keep
    // the nesting count (faithful skeleton for the future IME pass).
    mBatchEditNesting++;
    // android-36 Editor.java:1848-1870: the OUTERMOST open fires the host's
    // public hook (inside the ims!=null branch there — no IMS here; the
    // callback is the observable the CTS spy pair rides).
    if (mBatchEditNesting == 1) {
        mTextView->onBeginBatchEdit();
    }
}

void Editor::endBatchEdit() {
    /* AOSP decrements ims.mBatchEditNesting and acts only when it LANDS ON
     * ZERO — an unbalanced end (focus-loss paths call endBatchEdit
     * defensively, Editor.java:682 analog) decrements to -1 there and never
     * fires. The port's old shape fired the hook with NO batch open, which
     * the CTS spy pair catches immediately. */
    if (mBatchEditNesting > 0 && --mBatchEditNesting == 0) {
        // On the outermost close, Android notifies the IME of the new
        // selection. The downstream IMM call is a no-op in the in-process
        // model, but issue it so the edit/batch path mirrors Android and
        // stays live for a future IME pass.
        sendUpdateSelection();
        // android-36 Editor.java:1872-1895: the outermost close fires the
        // host's end hook after the IME notification.
        mTextView->onEndBatchEdit();
    }
}

// =====================================================================================
//  Cursor controllers — deferred to the handles pass (intentional no-ops).
// =====================================================================================
void Editor::prepareCursorControllers() {
    // Android Editor builds and updates insertion/selection handle controllers
    // here. CDROID defers the actual controller implementation to a later pass,
    // but we can still keep the enable/disable state aligned with the text view
    // and cursor visibility.
    const bool enabled = mTextView->getLayout() != nullptr;
    mInsertionControllerEnabled = enabled && isCursorVisible();
    /* android-36 Editor.java:1006 gates on TextView.textCanBeSelected(), NOT on
     * canSelectText(): the latter asks hasSelectionController(), which reads the
     * very flag being assigned here — the old circular form could never turn the
     * selection controller on, so canSelectText() stayed false forever, a long
     * press could not select a word and the floating SELECTION menu never
     * opened (only the insertion one did). */
    mSelectionControllerEnabled = enabled && mTextView->textCanBeSelected();

    if (!mInsertionControllerEnabled || !mSelectionControllerEnabled) {
        hideCursorControllers();
    }
}

void Editor::hideCursorControllers() {
    // Android Editor hides any active cursor controllers when focus changes or
    // text mutations occur. No controller implementation is available yet, but
    // the state is still tracked.
    mInsertionControllerEnabled = false;
    mSelectionControllerEnabled = false;
}
void Editor::hideCursorAndSpanControllers() {
    // Android Editor hides any active cursor controllers and span controllers
    // when focus changes or text mutations occur. No controller implementation is
    // available yet, but the state is still tracked.
    mInsertionControllerEnabled = false;
    mSelectionControllerEnabled = false;
    //mSpanControllerEnabled = false;
}

void Editor::addSpanWatchers(Spannable& text) {
    // Port of Android Editor.addSpanWatchers. Android attaches two spans over
    // [0, textLength]: mKeyListener (BaseKeyListener implements SpanWatcher, used
    // to react to SuggestionSpan changes) and mSpanController. CDROID's KeyListener
    // is NOT a SpanWatcher/ParcelableSpan (the KeyListener→SpanWatcher wiring is a
    // deferred Phase-1 item, see text/method/textkeylistener.h), so only the
    // SpanController is attached here.
    const int textLength = (int)text.length();

    if (mSpanController == nullptr) {
        mSpanController = new SpanController(this);
    }
    text.setSpan(mSpanController, 0, textLength, Spanned::SPAN_INCLUSIVE_INCLUSIVE);
}

void Editor::sendUpdateSelection() {
    // Android: InputMethodManager.updateSelection(view, selStart, selEnd,
    // candidatesStart, candidatesEnd) pushes the editor's selection to the IME so
    // its candidates/composing region can track it. CDROID's in-process IME keeps
    // no such state (composing lives inside IMEWindow and committed text flows
    // straight into the buddy view), so the downstream call is a documented
    // no-op — but we still issue it so the SpanController path reads like Android
    // and the hook is live for a future InputConnection pass. The selection itself
    // stays authoritative via the Selection spans; the host TextView is notified
    // independently via spanChange -> onSelectionChanged.
    InputMethodManager* imm = mTextView->getInputMethodManager();
    if (imm != nullptr) {
        const int selStart = mTextView->getSelectionStart();
        const int selEnd   = mTextView->getSelectionEnd();
        imm->updateSelection(mTextView, selStart, selEnd, /*candidatesStart*/ -1,
                             /*candidatesEnd*/ -1);
    }
}

// Android: Editor.java:657 — forgets the undo/redo history through the
// android.content.UndoManager machinery. CDROID has no undo/redo stack yet
// (InputConnection domain is out of scope), so the body stays empty for now;
// the call site in TextView::setText is already wired for a future port.
void Editor::forgetUndoRedo() {
}

}  // namespace cdroid
