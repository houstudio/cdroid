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
#ifndef __EDITOR_H__
#define __EDITOR_H__
#include <core/cdroidefs.h>

#include <string>
#include <core/rect.h>
#include <text/paint.h>
#include <view/actionmode.h>
#include <widget/textview.h>
#include <widget/popupwindow.h>   /* unblocks the shared-tree build: the
                                     error-popup pass SUBCLASSES PopupWindow
                                     (Editor::ErrorPopup) — a forward
                                     declaration cannot back a base class;
                                     compile fix only, not part of that knife */
#include <text/method/keylistener.h>
namespace cdroid {
class Path;
/**
 * Helper class used by TextView to handle editable text views.
 *
 * This is a C++ port of Android's android.widget.Editor. It owns everything
 * related to the editing UX of a TextView: cursor blinking & geometry,
 * selection, the text-change reaction hook, touch/key editing, and (in later
 * passes) the insertion/selection handles and the floating selection action
 * mode.
 *
 * An Editor is NOT a View; it is a plain helper that holds a back-pointer to
 * its owning TextView. TextView is declared `friend class Editor;` in
 * textview.h so Editor can reach the TextView internals it needs (vertical
 * offset, cursor drawable, layout).
 *
 * Scope of this foundation pass: cursor blink/draw, selection (delegated to the
 * existing cdroid::Selection), TextWatcher-reaction hook, touch-to-place-caret,
 * key editing. Deferred: drag handles, floating action mode, suggestions /
 * spell-check, undo/redo, magnifier, text classification.
 */
class UnderlineSpan;

class CDROID_PUBLIC_API Editor {
protected:
    friend class TextView;
    class CursorController;
    class InsertionPointCursorController;
    class TextViewPositionListener;
    class SpanController;
    class InputContentType;
    class TextActionModeCallback;
private:
    Drawable* mDrawableForCursor = nullptr;
    Drawable* mSelectHandleLeft = nullptr;
    Drawable* mSelectHandleRight = nullptr;
    Drawable* mSelectHandleCenter = nullptr;
    TextView* mTextView;
    KeyListener* mKeyListener = nullptr;
    SpanController* mSpanController = nullptr;// owned; attached as a borrowed NoCopySpan span
    InputContentType* mInputContentType =nullptr;
    ActionMode* mTextActionMode=nullptr;
    /* android-36 Editor.java:394-396 — the app-supplied callbacks the
     * TextActionModeCallback consults (selection vs insertion by
     * mHasSelection). EventSet identity: the stored copy compares equal to
     * the caller's original. */
    ActionMode::Callback mCustomSelectionActionModeCallback;
    ActionMode::Callback mCustomInsertionActionModeCallback;
    Runnable mBlink;
    bool mBlinkCancelled = false;
    bool mCursorVisible = true;
    bool mIgnoreActionUpEvent = false;
    bool mRenderCursorRegardlessTiming = false;
    bool mFrozenWithFocus = false;
    bool mCreatedWithASelection = false;
    bool mTouchFocusSelected = false;
    bool mSelectionMoved = false;
    bool mSelectAllOnFocus= false;
    bool mTextIsSelectable= false;
    bool mInsertionControllerEnabled = false;
    bool mSelectionControllerEnabled = false;
    /* android-36 Editor.java:334 / :440 — the release after a long press (or a
     * filtered-out event) must not be read as a tap, and an insertion action
     * mode started from the empty-space long press waits for that release. */
    bool mDiscardNextActionUp = false;
    bool mIsInsertionActionModeStartPending = false;
    bool mShowSoftInputOnFocus = true;
    bool mPreserveSelection;
    bool mRestartActionModeOnNextRefresh;
    int64_t mShowCursor = 0;
    Rect mTempRect;
    int  mBatchEditNesting = 0;

    int  mInputType = 0;   // Android: Editor field (EditorInfo.TYPE_NULL == 0)
    int  mLastButtonState = 0;
    int  mLastTouchOffset = 0;
    int  mTapCount = 0;
    int64_t mLastUpTime = 0;
    float mLastUpX = -1.f;
    float mLastUpY = -1.f;
    /* Inline composing region (InputConnection.setComposingText): [start,end)
     * into the Editable, -1 = none. The span underlines the region; it is
     * OWNED by the Editable (never NoCopySpan) so removeSpan frees it - the
     * raw pointer is never dereferenced after removal. */
    int mComposingStart = -1;
    int mComposingEnd = -1;
    UnderlineSpan* mComposingSpan = nullptr;

    /* AOSP Editor error machinery (Editor.java:353-355, :854 setError,
     * :825 showError). mError is OWNED here (Java GC; the port takes the
     * stringOrSpannedString result over, deleting the previous on replace).
     * mErrorWasChanged: set on every setError, reset in TextView's
     * sendBeforeTextChanged (resetErrorChangedFlag) — key events that
     * change the text take the error down (hideErrorIfUnchanged). */
    CharSequence* mError = nullptr;         // owned
    class ErrorPopup;                       // PopupWindow subclass (below)
    ErrorPopup* mErrorPopup = nullptr;      // owned
    bool mErrorWasChanged = false;
    bool mShowErrorAfterAttach = false;
private:
    Spannable* editable() const;
    int insertPosition();

    void updateCursorPosition(int top, int bottom, float horizontal);
    void loadCursorDrawable();
    int clampHorizontalPosition(Drawable* drawable, float horizontal);
    int64_t getLastTouchOffsets()const;

    bool isCursorVisible() const;
    void beginBatchEdit();
    void endBatchEdit();
    bool shouldFilterOutTouchEvent(MotionEvent& event) const;
    bool needsToSelectAllToSelectWordOrParagraph()const;
    bool selectCurrentParagraph();
    int64_t getParagraphsRange(int startOffset, int endOffset);
    int getLastTapPosition() const;
    void ensureNoSelectionIfNonSelectable();
    void adjustInputType(bool password, bool passwordInputType,
        bool webPasswordInputType, bool numberPasswordInputType);
    void createInputContentTypeIfNeeded();
protected:
    ActionMode*getTextActionMode()const{return mTextActionMode;}
    void stopTextActionMode();
    // Text selection ActionMode (对齐 AOSP Editor.startSelectionActionMode /
    // startInsertionActionMode / startActionModeInternal)。本轮: 不含 Smart Selection、
    // 选择手柄、custom callback。copy/cut/paste 因 clipboard 未移植而留桩。
    bool startSelectionActionMode();
    bool startInsertionActionMode();
    bool startActionModeInternal(int actionMode);
    void populateTextActionModeMenu(Menu& menu, bool hasSelection);
    void getTextActionModeContentRect(Rect& out, bool hasSelection);
    void invalidateTextActionMode();
public:
    explicit Editor(TextView* textView);
    ~Editor();

    void replace();
    /* Mirror of AOSP Editor.setTransformationMethod: forward to the host
     * TextView's setTransformationMethodInternal so an EditText (which owns an
     * Editor) actually applies the transformation. AOSP also has an
     * mInsertModeController branch (handwriting insert mode) -- out of scope for
     * CDROID, so this is the simplified "no controller" path. */
    void setTransformationMethod(TransformationMethod* method);
    void onAttachedToWindow();
    void onDetachedFromWindow();
    void onFocusChanged(bool focused, int direction, Rect* previouslyFocusedRect);
    void onWindowFocusChanged(bool hasWindowFocus);

    /* AOSP Editor error machinery (Editor.java:825-966): the inline
     * error popup TextView.setError drives. */
    void setError(CharSequence* error, Drawable* icon);
    void setFrame();                 // TextView.setFrame repositions the popup
    CharSequence* getError() const { return mError; }
private:
    void showError();                // Editor.java:825
    void hideError();                // Editor.java:877
    void setErrorIcon(Drawable* icon);   // Editor.java:876
    void chooseSize(PopupWindow& pop, CharSequence& text, TextView& tv);  // :1131
    int getErrorX();                 // :904
    int getErrorY();                 // :927

public:
    void makeBlink();
    void suspendBlink();
    void resumeBlink();
    bool shouldBlink() const;
    bool shouldRenderCursor() const;
    void updateCursorPosition();
    void invalidateCursorPath();
    void invalidateCursor();
    void invalidateTextDisplayList();
    void sendUpdateSelection();   // Android: InputMethodManager.updateSelection (IME — deferred)
    void forgetUndoRedo();       // Android: Editor.forgetUndoRedo (undo/redo stack — deferred, empty)
    bool hasInsertionController() const{
        return mInsertionControllerEnabled;
    }
    bool hasSelectionController() const{
        return mSelectionControllerEnabled;
    }
    void drawCursor(Canvas& canvas, int cursorOffsetVertical = 0);
    Drawable* getCursorDrawable() const;

    void sendOnTextChanged(int start, int before, int after);

    bool onKeyDown(int keyCode, KeyEvent& event);
    bool onTouchEvent(MotionEvent& event);
    void onTouchUpEvent(MotionEvent& event);
    int  commitText(const std::wstring& text);
    /* InputConnection.setComposingText equivalent: the composing region
     * (underlined via UnderlineSpan + SPAN_COMPOSING) follows the keystrokes;
     * a region that doesn't exist yet starts at the caret/selection. Empty
     * text collapses the region (AOSP: backspacing the last composing char
     * removes it from the field) and finalizes. */
    void setComposingText(const std::wstring& text);
    /* InputConnection.finishComposingText: the region's text stays as normal
     * text; the underline span and the bookkeeping go away. */
    void finishComposingText();
    bool hasComposingRegion() const { return mComposingStart >= 0; }
    bool selectCurrentWord();
    bool performLongClick(bool handled);

    bool ignoreActionUpEvent() const { return mIgnoreActionUpEvent; }

    void prepareCursorControllers();
    void hideCursorControllers();
    void hideCursorAndSpanControllers();
    void addSpanWatchers(Spannable& text);
    void stopTextActionModeWithPreservingSelection();
    void onDraw(Canvas& canvas, Layout* layout, Path* highlight, Paint& highlightPaint,int cursorOffsetVertical);
};
class CDROID_PUBLIC_API Editor::InputContentType {
public:
    int imeOptions = 0;//EditorInfo.IME_NULL;
    std::string privateImeOptions;
    CharSequence* imeActionLabel;
    int imeActionId;
    // android-36 Editor.InputContentType.extras — the EditorInfo extras
    // bundle; lazily created by TextView.getInputExtras(true) /
    // setInputExtras (owned here).
    Bundle* extras = nullptr;
    TextView::OnEditorActionListener onEditorActionListener;
    bool enterDown;
    LocaleList imeHintLocales;   // empty list = Java null (no hint)
};
class CDROID_PUBLIC_API Editor::CursorController {
public:
    virtual ~CursorController() = default;
    virtual void show() {}
    virtual void hide() {}
    virtual void updatePosition(int x, int y) {}
    virtual bool isActive() const { return false; }
};
class CDROID_PUBLIC_API Editor::InsertionPointCursorController:public CursorController{
private:
    bool mIsDraggingCursor;
    bool mIsTouchSnappedToHandleDuringDrag;
    int mPrevLineDuringDrag;
private:
    void positionCursorDuringDrag(MotionEvent& event);
    int getLineDuringDrag(MotionEvent& event);
    void startCursorDrag(MotionEvent& event);
    void performCursorDrag(MotionEvent& event);
    void endCursorDrag(MotionEvent& event);
public:
    void onTouchEvent(MotionEvent&);
    void show();
    void hide();
    void onTouchModeChanged(bool isInTouchMode);
};
class CDROID_PUBLIC_API Editor::TextViewPositionListener {
public:
    virtual ~TextViewPositionListener() = default;
    virtual void updatePosition(int xInWindow, int yInWindow,
                                int oldXInWindow, int oldYInWindow,
                                bool preX, bool preY) = 0;
};

/* AOSP Editor.ErrorPopup (Editor.java:7418): the error balloon — a
 * PopupWindow whose background flips between the below/above variants as
 * fixDirection reports which side of the anchor it landed on. The theme
 * attrs (errorMessageBackground / errorMessageAboveBackground) are private
 * framework attrs (absent from the SDK's public table), so the port
 * resolves them by NAME through Resources.getIdentifier — the runtime id
 * the pak actually carries — instead of pinning styleable ids. */
class CDROID_PUBLIC_API Editor::ErrorPopup : public PopupWindow {
private:
    bool mAbove = false;
    TextView* mView;
    int mPopupInlineErrorBackgroundId = 0;
    int mPopupInlineErrorAboveBackgroundId = 0;
public:
    ErrorPopup(TextView* v, int width, int height);
    void fixDirection(bool above);   // Editor.java:7435
private:
    int getResourceId(int currentId, const char* attrName);   // by-name resolve
};

}  // namespace cdroid

#endif  // __EDITOR_H__
