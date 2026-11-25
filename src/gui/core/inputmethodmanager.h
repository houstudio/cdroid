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
#ifndef __INPUT_METHOD_MANAGER_H__
#define __INPUT_METHOD_MANAGER_H__
#include <core/cdroidefs.h>
#include <map>
#include <memory>
#include <core/inputmethod.h>
#include <widget/keyboardview.h>
#include <content/resourcesimpl.h>
namespace cdroid{

class AlertDialog;

class CDROID_PUBLIC_API InputMethodManager{
public:
    /** Agent/test mode: never show the soft keyboard (--no-ime). */
    void setSuppressed(bool suppressed) { mSuppressed = suppressed; }
    bool isSuppressed() const { return mSuppressed; }
public:
    /* A registered input method + the keyboard layout it uses (a layout
     * resource id, R.xml.<name>; 0 = none). The layout lives here (a UI
     * concern), not on InputMethod (an engine), so the engine stays decoupled
     * from the keyboard UI. */
    struct CDROID_PUBLIC_API ImMethod{
        std::string name;
        InputMethod* method;
        int layout;
        /* BCP-ish language tags this method serves ("en", "zh_CN", "ZH-CN"
         * - region subtags allowed), comma separated; "" = none declared.
         * The served editor's imeHintLocales matches at LANGUAGE level,
         * case-insensitive (the segment before the first '_'/'-' vs the
         * hint's ISO-639); AOSP hint semantics - match switches, no match
         * is ignored. */
        std::string locales;
        /* Display-name slot for the picker (the title shown to the user).
         * Resolution (methodDisplayName): labelRes -> getString (locale-
         * adaptive string from the registering pak) -> label -> name. name
         * itself is the setInputMethod lookup key and never displays. This
         * is the AOSP InputMethodSubtype.nameRes analog (the subtype's
         * display-name resource). */
        int labelRes = 0;
        std::string label;
        /* The user's ACTIVE-subset flag (AOSP's per-IME enabled-subtype set:
         * InputMethodManagerService keeps the user-enabled subtypes separate
         * from the declared method.xml catalog, and the subtype switcher /
         * globe cycle only ever see that set). registeMethod is the CATALOG —
         * entries start DISABLED: first use seeds English plus the
         * locale-matching methods (loadEnabledMethods), everything else
         * waits for the user to opt in via the languages enabler. A name
         * first registered after the last snapshot save (an OTA keyboard, a
         * product's runtime registeMethod) therefore stays hidden until
         * explicitly setInputMethodEnabled — the picker must never flood
         * with unchosen catalog entries. A disabled entry stays registered
         * — by-name setInputMethod still resolves it — but drops out of the
         * picker, the globe cycle, the public enumerations, and the
         * imeHintLocales auto-switch. */
        bool enabled = false;
    };
private:
    friend class IMEWindow;
    bool mSuppressed = false;
    int mInputType;
    /* The keyboard layout last installed for the current editor — written by
     * setInputType (inputType-driven) AND setInputMethod (method switch), so
     * it always names what is on screen. Re-applied after an extract-mode
     * swap (kbdView then points into the other chrome tree). */
    int mActiveKbdLayout = 0;
    std::vector<ImMethod>imeMethods;
    /* AOSP InputMethodManager.mServedView analog: the view the IMM is serving
     * (isActive(view) = served-view match, AOSP
     * hasServedByInputMethodLocked). THE single authoritative editor pointer
     * (the consolidation of the former IMEWindow::mBuddy + this field):
     * every serve path funnels through bindServedView, which arms a detach
     * listener on the bound view so a served editor that dies (dialog
     * dismiss, fragment teardown) unbinds itself; focusOut also clears it
     * (AOSP parity). IMEWindow::commitTarget() derives from it. */
    View* mServedView = nullptr;
    /* Weak watch of the served view's alive flag (View::getAliveFlag,
     * flipped in ~View): covers every destruction path — including a
     * whole-window delete that never dispatches detach, which the
     * mServedDetach listener below cannot see (crash #13: the spacebar
     * commit walked flushComposing -> commitText into a freed Editor). */
    std::weak_ptr<bool> mServedAlive;
    View::OnAttachStateChangeListener mServedDetach;
    void bindServedView(View* view);
    int setInputMethod(InputMethod*,const std::string&name);
    void ensureIMEWindow();   // lazily create the on-screen IMEWindow
    /* AOSP InputMethodService.onEvaluateFullscreenMode: extract on
     * soft-keyboard-only narrow screens. */
    bool evaluateFullscreenExtract();
    void positionIMEWindow(); // place it docked to the bottom of the screen (undo any off-screen hide)
    /* Wrap-measure the IME content (candidate strip + the installed keyboard)
     * and resize/re-dock the window to fit it exactly — the adaptive size, the
     * replacement of the old fixed height. Called from applyKeyboard, so every
     * keyboard swap (setInputType / toggleKeyboardMode / setInputMethod) re-fits.
     * While visible, the ADJUST_RESIZE pair re-runs so app windows shrink to the
     * new IME top. No-op when the measured size already matches. */
    void fitIMEWindow();
    /* Load a Keyboard from the given XML layout resource id and install it on
     * the IME window's KeyboardView. Shared by setInputType (class-driven
     * layout) and setInputMethod (method-switch layout). */
    void applyKeyboard(int xmlLayoutResId);
    /* Resolve the letter (TYPE_CLASS_TEXT) layout: the active method's custom
     * LETTER layout if it supplies one, else its registered ImMethod layout,
     * else the first registered, else qwerty. Returns a layout resource id. */
    int activeTextLayout() const;
    /* AOSP keyboards relabel the enter key with the focused editor's ime
     * action; refresh after every keyboard install and focus change. */
    void refreshImeAction();
    /* 123/ABC toggle on the text keyboard: flip between the symbols page and the
     * active text method's layout. Independent of inputType (the field is still
     * text); reset by setInputType on every editor change. */
    void toggleKeyboardMode();
    /* Globe key (Keyboard::KEYCODE_LANG_SWITCH) tap: cycle to the next
     * registered method (AOSP SoftKeyboard sample's handleLanguageSwitch). */
    void switchToNextMethod();
    /* Globe/space long-press: the input-method picker (a PopupMenu anchored
     * AT the pressed key — keys are not views, so the anchor point is
     * computed from the key's rect, LatinIME's language picker). */
    void showMethodPicker(KeyboardView* kbd, int primaryCode);
    /* The picker's trailing "More" entry: the catalog ENABLER (AOSP's
     * input-method subtype settings — the full registry with checkboxes;
     * a toggle applies and persists on the spot). */
    void showMoreLanguagesPicker();
    /* The enabled-subtype-set persistence (AOSP: Settings.Secure per-IME
     * selection, written back after the implicit first-run resolution):
     * load applies the saved snapshot or seeds on first run (the default
     * method + the system locale's language); save writes the snapshot. */
    void loadEnabledMethods();
    void saveEnabledMethods();
    /* Owner-managed enabler dialog (dialog.h contract): the dismiss
     * listener deletes it; ~IMM reaps one that never got dismissed. */
    AlertDialog* mLangDialog = nullptr;
    /* The picker title for a method: labelRes -> getString -> label -> name. */
    std::string methodDisplayName(const ImMethod&)const;
    /* AOSP subtype-locale strings: LatinIME's IME process carries a Resources
     * configuration whose locale follows the ACTIVE subtype (the app being
     * served keeps the system locale). In this single-process model a private
     * ResourcesImpl over the same AssetManager scopes the re-localization to
     * the IME chrome strings; rebuilt on every method switch. String lookups
     * only — the table's density stays at construction defaults. */
    std::unique_ptr<ResourcesImpl> mImeStrings;
    void updateImeStrings();
    /* Resolve a framework string id through the IME-local (subtype-locale)
     * table; lazily built on first use. */
    std::string imeString(int resId);
protected:
    InputMethod*im;
    /* The (resolved) container layout the current IMEWindow was built with;
     * compared on method switches to decide whether the chrome must be rebuilt
     * (see setInputMethod). */
    int mIMEWindowLayout = 0;
    static class InputMethodManager*mInst;
    class IMEWindow*imeWindow;
    InputMethodManager();
    ~InputMethodManager();
public:
    static InputMethodManager&getInstance();
    static InputMethodManager*peekInstance();
    /* Register an input method. Display-name entries (AOSP Menu.add /
     * add(int titleRes) shape — two overloads, not one combined signature):
     * the 5th parameter is EITHER a literal label string OR a string
     * resource id; labelRes wins (locale-adaptive), an empty label falls
     * back to the method name (methodDisplayName). */
    int registeMethod(const std::string&name,InputMethod*,int layoutResId,
                      const std::string&locales="",const std::string&label="");
    int registeMethod(const std::string&name,InputMethod*,int layoutResId,
                      const std::string&locales,int labelRes);
    std::vector<std::string>getInputMethods(std::vector<InputMethod*>*methods);
    int getInputMethodCount()const;
    InputMethod*getInputMethod(int idx);
    InputMethod*getInputMethod(const std::string&name);
    /* Narrow the active subset (the AOSP enabled-subtype-set analog; see
     * ImMethod::enabled). Unknown names log and are ignored; querying one
     * returns false (not registered = not enabled). */
    void setInputMethodEnabled(const std::string& name, bool enabled);
    bool isInputMethodEnabled(const std::string& name) const;
    /* Lazy registration (the built-in catalog is deferred): ensure...()
     * instantiates and registers a catalog method on first enable (idempotent
     * — an already-registered name is a no-op returning true); unregister...
     * removes one (the active method is first switched away, and the last
     * remaining method is refused — an IME with no engine is unusable).
     * Unknown names: ensure returns false / unregister logs. */
    bool ensureMethodRegistered(const std::string& name);
    void unregisterMethod(const std::string& name);
    void shutDown();
    void viewClicked(View*v);
    void focusIn(View*);
    void focusOut(View*);
    void sendKeyEvent(KeyEvent&k);
    void onViewDetachedFromWindow(View*);
    /* IMEWindow::commitTarget()'s non-extract leg: the served editor.
     * View-gone guard: the alive flag (flipped in ~View) expires on any
     * destruction path, detach-dispatched or not — treat the editor as
     * gone and drop the composition instead of committing into it. */
    View* servedView() const {
        if (mServedView == nullptr) return nullptr;
        if (std::shared_ptr<bool> alive = mServedAlive.lock())
            return *alive ? mServedView : nullptr;
        return nullptr;   // the served editor is gone
    }
    void setInputType(int inputType);
    int setInputMethod(const std::string&name);
    /**
     @param   newCursorPosition The new cursor position around the text,
     *        in Java characters. If > 0, this is relative to the end
     *        of the text - 1; if <= 0, this is relative to the start
     *        of the text. So a value of 1 will always advance the cursor
     *        to the position after the full text being inserted. Note that
     *        this means you can't position the cursor within the text,
     *        because the editor can make modifications to the text
     *        you are providing so it is not possible to correctly specify
     *        locations there.
    */
    void showIme();
    /* ------------------------------------------------------------------
     *  Android-compatible adapter surface.
     *
     *  CDROID's IMM is an *in-process* on-screen-keyboard router: the IMEWindow
     *  is the single input sink and a "buddy" view is the commit target. There
     *  is no InputConnection / EditorInfo / ExtractedText protocol (intentionally
     *  deferred). These methods therefore map Android's IMM vocabulary onto the
     *  buddy+window model rather than reproducing the IME<->editor text sync:
     *    show/hide  -> real behaviour (toggle the keyboard window)
     *    isActive   -> real (this view is the current commit target)
     *    restartInput/updateSelection -> no-op-by-design here (documented)
     * ------------------------------------------------------------------ */
    bool isActive(View*v);                                   // imm.isActive(view)
    void showSoftInput(View*v,int flags);                    // imm.showSoftInput(view,0)
    void hideSoftInputFromView(View*v,int flags);            // imm.hideSoftInputFromView(view,0)
    void hideSoftInputFromWindow(View*v,int flags);          // no window token in CDROID -> view-keyed alias
    void restartInput(View*v);                               // imm.restartInput(view)
    void updateSelection(View*v,int selStart,int selEnd,int candidatesStart,int candidatesEnd);
};

}
#endif
