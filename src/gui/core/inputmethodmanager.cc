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
#include <inputmethodmanager.h>
#include <text/inputtype.h>
#include <text/character.h>
#include <core/handler.h>
#include <windowmanager.h>
#include <cdlog.h>
#include <algorithm>
#include <chrono>
#include <fstream>
#include <keycharactermap.h>
#include <text/textutils.h>
#include <text/textwatcher.h>
#include <widget/candidateview.h>
#include <widget/editorinfo.h>
#include <widget/textview.h>
#include <widget/edittext.h>
#include <core/cdroidefs.h>   // CDROID_PUBLIC_API (internal_R.h is this TU's first cdroid header)
#include <widget/internal_R.h>
#include <core/app.h>
#include <core/englishinputmethod.h>
#include <core/googlepinyin.h>
#include <core/japanesekana.h>
#include <core/japaneseromaji.h>
#include <core/koreaninputmethod.h>
#include <core/imeselectioncontroller.h>
#include <core/windowmanager.h>
#include <widget/cdwindow.h>
#include <menu/popupmenu.h>
#include <widget/adapter.h>
#include <widget/twolinelistitem.h>
#include <widget/checkbox.h>
#include <widget/listview.h>
#include <view/gravity.h>
#include <view/layoutinflater.h>
#include <menu/menu.h>
#include <menu/menuitem.h>
#include <app/alertdialog.h>
#include <content/Locale.h>
#include <content/i18nbridge.h>
#include <content/sharedpreferences.h>

namespace cdroid{
using namespace cdroid::internal;

namespace {
/* The built-in method CATALOG — data only, no InputMethod instance, so the
 * 40-odd keyboards cost nothing until a user opts in. Registration is lazy:
 * boot wires only the defaultOn entries, the languages enabler registers
 * the rest on demand (ensureMethodRegistered), and unregisterMethod folds
 * one back. The engine column picks the class; dictFile is the data-path
 * word list (empty = none); a lowercase-name "<name>_words.txt" file that
 * is absent keeps each engine's built-in baseline, so the column is a hint
 * the registrar passes to loadDicts, not a requirement. */
enum class ImEngine { Layout, English, Korean, JapaneseKana, JapaneseRomaji, Pinyin };
struct ImCatalogEntry {
    const char* name;
    int layoutResId;      // cdroid::internal::R::xml::*
    const char* locales;
    const char* label;    // VARIANT override only ("" = i18n self-name)
    const char* dictFile; // "" = no word list
    ImEngine engine;
    bool defaultOn;
};
static const ImCatalogEntry kImCatalog[] = {
    {"English",           cdroid::internal::R::xml::qwerty,      "en",                "",                    "english_words.txt",  ImEngine::English, true},
#ifdef ENABLE_PINYIN2HZ
    /* Not a boot default: a product without a CJK font would render the
     * picker label as tofu; opting in via the enabler implies the product
     * ships the font (or accepts the tofu). */
    {"GooglePinyin26",    cdroid::internal::R::xml::qwerty,            "zh",                "中文 (拼音)",          "",                   ImEngine::Pinyin,   false},
#endif
    {"German",            cdroid::internal::R::xml::qwertz,            "de",                "",             "german_words.txt",   ImEngine::Layout,   false},
    {"French",            cdroid::internal::R::xml::azerty,            "fr",                "",            "french_words.txt",   ImEngine::Layout,   false},
    {"Spanish",           cdroid::internal::R::xml::spanish,           "es",                "",             "spanish_words.txt",  ImEngine::Layout,   false},
    {"Danish",            cdroid::internal::R::xml::danish,            "da",                "",               "danish_words.txt",   ImEngine::Layout,   false},
    {"Finnish",           cdroid::internal::R::xml::finnish,           "fi",                "",               "finnish_words.txt",  ImEngine::Layout,   false},
    {"Norwegian",         cdroid::internal::R::xml::norwegian,          "nb,no",             "",               "norwegian_words.txt",ImEngine::Layout,   false},
    {"Swedish",           cdroid::internal::R::xml::swedish,           "sv",                "",             "swedish_words.txt",  ImEngine::Layout,   false},
    {"Estonian",          cdroid::internal::R::xml::estonian,          "et",                "",               "estonian_words.txt", ImEngine::Layout,   false},
    {"Swiss",             cdroid::internal::R::xml::swiss,             "de-CH,fr-CH,it-CH", "Schweiz",             "swiss_words.txt",    ImEngine::Layout,   false},
    {"Russian",           cdroid::internal::R::xml::russian,           "ru",                "",             "russian_words.txt",  ImEngine::Layout,   false},
    {"Ukrainian",         cdroid::internal::R::xml::ukrainian,         "uk",                "",          "ukrainian_words.txt",ImEngine::Layout,   false},
    {"Greek",             cdroid::internal::R::xml::greek,             "el",                "",            "greek_words.txt",    ImEngine::Layout,   false},
    {"Serbian",           cdroid::internal::R::xml::serbian,           "sr",                "",              "serbian_words.txt",  ImEngine::Layout,   false},
    {"Macedonian",        cdroid::internal::R::xml::macedonian,        "mk",                "",          "macedonian_words.txt",ImEngine::Layout,  false},
    {"Bulgarian",         cdroid::internal::R::xml::bulgarian,         "bg",                "",           "bulgarian_words.txt",ImEngine::Layout,   false},
    {"Bulgarian BDS",     cdroid::internal::R::xml::bulgarian_bds,     "bg",                "Български (БДС)",     "bulgarian_bds_words.txt",ImEngine::Layout,false},
    {"Mongolian",         cdroid::internal::R::xml::mongolian,         "mn",                "",              "mongolian_words.txt",ImEngine::Layout,   false},
    {"Armenian",          cdroid::internal::R::xml::armenian,          "hy",                "",             "armenian_words.txt", ImEngine::Layout,   false},
    {"Georgian",          cdroid::internal::R::xml::georgian,          "ka",                "",             "georgian_words.txt", ImEngine::Layout,   false},
    {"Hebrew",            cdroid::internal::R::xml::hebrew,            "iw,he",             "",               "hebrew_words.txt",   ImEngine::Layout,   false},
    {"Arabic",            cdroid::internal::R::xml::arabic,            "ar",                "",             "arabic_words.txt",   ImEngine::Layout,   false},
    {"Farsi",             cdroid::internal::R::xml::farsi,             "fa",                "",               "farsi_words.txt",    ImEngine::Layout,   false},
    {"Uzbek",             cdroid::internal::R::xml::uzbek,             "uz",                "",           "uzbek_words.txt",    ImEngine::Layout,   false},
    {"Thai",              cdroid::internal::R::xml::thai,              "th",                "",                 "thai_words.txt",     ImEngine::Layout,   false},
    {"Khmer",             cdroid::internal::R::xml::khmer,             "km",                "",                "khmer_words.txt",    ImEngine::Layout,   false},
    {"Lao",               cdroid::internal::R::xml::lao,               "lo",                "",                 "lao_words.txt",      ImEngine::Layout,   false},
    {"Hindi",             cdroid::internal::R::xml::hindi,             "hi",                "",               "hindi_words.txt",    ImEngine::Layout,   false},
    {"Sinhala",           cdroid::internal::R::xml::sinhala,           "si",                "",               "sinhala_words.txt",  ImEngine::Layout,   false},
    {"Marathi",           cdroid::internal::R::xml::marathi,           "mr",                "",                "marathi_words.txt",  ImEngine::Layout,   false},
    {"HindiCompact",      cdroid::internal::R::xml::hindi_compact,     "hi",                "हिन्दी (कॉम्पैक्ट)",     "hindi_compact_words.txt",ImEngine::Layout,false},
    {"Tamil",             cdroid::internal::R::xml::tamil,             "ta",                "",               "tamil_words.txt",    ImEngine::Layout,   false},
    {"Telugu",            cdroid::internal::R::xml::telugu,            "te",                "",              "telugu_words.txt",   ImEngine::Layout,   false},
    {"Kannada",           cdroid::internal::R::xml::kannada,           "kn",                "",               "kannada_words.txt",  ImEngine::Layout,   false},
    {"Malayalam",          cdroid::internal::R::xml::malayalam,        "ml",                "",              "malayalam_words.txt",ImEngine::Layout,   false},
    {"Bengali",           cdroid::internal::R::xml::bengali,           "bn",                "",               "bengali_words.txt",  ImEngine::Layout,   false},
    {"BengaliAkkhor",     cdroid::internal::R::xml::bengali_akkhor,    "bn",                "বাংলা (অক্ষর)",        "bengali_akkhor_words.txt",ImEngine::Layout,false},
    {"Nepali",            cdroid::internal::R::xml::nepali_traditional,"ne",                "",              "nepali_words.txt",   ImEngine::Layout,   false},
    {"NepaliRomanized",   cdroid::internal::R::xml::nepali_romanized,  "ne",                "नेपाली (रोमन)",       "nepali_romanized_words.txt",ImEngine::Layout,false},
    /* The two CDROID-native direct-entry keyboards (AOSP LatinIME has
     * neither): Tibetan stacks via HarfBuzz at render time, Uyghur rides
     * keyOutputText composite vowels. No word list for either. */
    {"Tibetan",           cdroid::internal::R::xml::tibetan,           "bo",                "",             "",                   ImEngine::Layout,   false},
    {"Uyghur",            cdroid::internal::R::xml::uyghur,            "ug",                "",            "",                   ImEngine::Layout,   false},
    {"Korean",            cdroid::internal::R::xml::korean,            "ko",                "",               "",                   ImEngine::Korean,   false},
    {"JapaneseKana",      cdroid::internal::R::xml::japan_kana,        "ja",                "日本語 (かな)",        "",                   ImEngine::JapaneseKana,false},
    {"JapaneseRomaji",    cdroid::internal::R::xml::qwerty,            "ja",                "日本語 (ローマ字)",     "",                   ImEngine::JapaneseRomaji,false},
};

/* Secondary picker line: the language name as seen from another locale
 * (CLDR cldr-localenames-full main/zh + main/en, languages.json, 46) for
 * the catalog languages — the HarmonyOS-style second label under the
 * native self-name. zh/en are the two viewing locales carried; any other
 * system locale falls back to the English column. Empty entry = no CLDR
 * name (Swiss is a layout serving three languages); the caller then shows
 * the method's first locale code. Data only, no string resources. */
struct ImSecondaryName { const char* name; const char* zh; const char* en; };
static const ImSecondaryName kImSecondaryNames[] = {
    {"English", "英语", "English"},
    {"GooglePinyin26", "中文", "Chinese"},
    {"German", "德语", "German"},
    {"French", "法语", "French"},
    {"Spanish", "西班牙语", "Spanish"},
    {"Danish", "丹麦语", "Danish"},
    {"Finnish", "芬兰语", "Finnish"},
    {"Norwegian", "书面挪威语", "Norwegian Bokmål"},
    {"Swedish", "瑞典语", "Swedish"},
    {"Estonian", "爱沙尼亚语", "Estonian"},
    {"Swiss", "瑞士", "Switzerland"},
    {"Russian", "俄语", "Russian"},
    {"Ukrainian", "乌克兰语", "Ukrainian"},
    {"Greek", "希腊语", "Greek"},
    {"Serbian", "塞尔维亚语", "Serbian"},
    {"Macedonian", "马其顿语", "Macedonian"},
    {"Bulgarian", "保加利亚语", "Bulgarian"},
    {"Bulgarian BDS", "保加利亚语", "Bulgarian"},
    {"Mongolian", "蒙古语", "Mongolian"},
    {"Armenian", "亚美尼亚语", "Armenian"},
    {"Georgian", "格鲁吉亚语", "Georgian"},
    {"Hebrew", "希伯来语", "Hebrew"},
    {"Arabic", "阿拉伯语", "Arabic"},
    {"Farsi", "波斯语", "Persian"},
    {"Uzbek", "乌兹别克语", "Uzbek"},
    {"Thai", "泰语", "Thai"},
    {"Khmer", "高棉语", "Khmer"},
    {"Lao", "老挝语", "Lao"},
    {"Hindi", "印地语", "Hindi"},
    {"Sinhala", "僧伽罗语", "Sinhala"},
    {"Marathi", "马拉地语", "Marathi"},
    {"HindiCompact", "印地语", "Hindi"},
    {"Tamil", "泰米尔语", "Tamil"},
    {"Telugu", "泰卢固语", "Telugu"},
    {"Kannada", "卡纳达语", "Kannada"},
    {"Malayalam", "马拉雅拉姆语", "Malayalam"},
    {"Bengali", "孟加拉语", "Bangla"},
    {"BengaliAkkhor", "孟加拉语", "Bangla"},
    {"Nepali", "尼泊尔语", "Nepali"},
    {"NepaliRomanized", "尼泊尔语", "Nepali"},
    {"Tibetan", "藏语", "Tibetan"},
    {"Uyghur", "维吾尔语", "Uyghur"},
    {"Korean", "韩语", "Korean"},
    {"JapaneseKana", "日语", "Japanese"},
    {"JapaneseRomaji", "日语", "Japanese"},
};

static const ImCatalogEntry* catalogFind(const std::string& name) {
    for (const auto& e : kImCatalog)
        if (name == e.name) return &e;
    return nullptr;
}

/* The method's native self-name: the entry's literal label is a VARIANT
 * override only (pinyin parenthetical, compact/BDS/Akkhor/romanized/kana,
 * the tri-language Swiss layout); base languages resolve theirs from the
 * i18n languages-display table (345 locales, no code duplication here) —
 * the first declared token that the table carries wins (legacy iw falls
 * through to modern he). Empty result lets registeMethod fall back to the
 * registration name. */
static std::string catalogSelfName(const ImCatalogEntry& e) {
    if (e.label[0] != '\0') return e.label;
    std::string locs = e.locales;
    for (size_t pos = 0; pos <= locs.size(); ) {
        const size_t comma = locs.find(',', pos);
        const size_t len = (comma == std::string::npos) ? locs.size() - pos : comma - pos;
        const std::string token = locs.substr(pos, len);
        const Locale loc(token);
        const std::string selfName = I18nBridge::languageDisplayName(loc);
        if (!selfName.empty()) return selfName;
        if (comma == std::string::npos) break;
        pos = comma + 1;
    }
    /* i18n-miss with no variant override: the registration name (the
     * methodDisplayName rule - an empty display entry shows the name), so
     * a language outside the display table still labels its row. */
    return e.name;
}

/* Defined below by RegisteredLayoutMethod (the Layout engine class). */
static InputMethod* catalogInstantiate(const ImCatalogEntry& e);

/* The picker's second line for a catalog method: the current locale's
 * CLDR name (zh), else the English name, else the first locale code. */
static std::string catalogSecondaryName(const ImCatalogEntry& e) {
    const std::string viewLang = Locale::getDefault().getLanguage();
    for (const auto& s : kImSecondaryNames) {
        /* char* vs char*: compare CONTENT, not pointers (the two tables'
         * identical literals live at different addresses). */
        if (std::string(e.name) != s.name) continue;
        const char* pick = (viewLang == "zh") ? s.zh : s.en;
        if (pick[0] != '\0') return pick;
        break;
    }
    /* No CLDR row (Swiss serves three languages): show the bare language
     * subtag of the first locale ("de-CH,fr-CH,it-CH" -> "de"), not the
     * full region-qualified token. */
    const std::string locs = e.locales;
    const size_t comma = locs.find(',');
    std::string token = (comma == std::string::npos) ? locs : locs.substr(0, comma);
    const size_t dash = token.find('-');
    if (dash != std::string::npos) token.resize(dash);
    return token;
}


} // namespace


#define NOW std::chrono::steady_clock::now().time_since_epoch().count()
class IMEWindow:public Window{
protected:
   friend InputMethodManager;
   KeyboardView* kbdView;
   CandidateView* candidateView=nullptr;
   /* AOSP InputMethodService fullscreen extract (the small-screen standard),
    * adapted to CDROID's non-fullscreen chrome: the extract bar is a
    * DISPLAY-ONLY mirror of the served editor (mExtractSource) - editing
    * always stays in the real field (commitTarget() returns the source),
    * the bar live-follows via a TextWatcher, and the action button fires
    * the editor's ime action (performEditorAction). */
   View* mNormalContent = nullptr;
   View* mExtractContent = nullptr;
   EditText* mExtractEdit = nullptr;
   TextView* mExtractSource = nullptr;
   /* AOSP unbinds the IME target on view detach (ViewRootImpl →
    * onViewDetachedFromWindow → IMM.startInput(null)) — the extract never
    * writes a dead editor. The raw mExtractSource needs the same guard: a
    * fragment teardown between arm and hide left it dangling and the next
    * hide's commitExtract wrote through it (deskclock auto-test crash:
    * unFocus → onFocusChanged → hideSoftInputFromView → commitExtract).
    * The listener only nulls the binding — no commit, no layout surgery
    * during teardown; the off-branch null guard then skips the write. */
   View::OnAttachStateChangeListener mExtractSourceDetach;
   bool mExtracting = false;
   /* True once a keystroke changed the mirror since it was (re)mirrored:
    * commitExtract must never push a never-typed snapshot back over the
    * editor - that would revert live-typed text to the open-time copy. */
   bool mExtractDirty = false;
   TextWatcher mExtractDirtyWatcher;
   /* One-way live sync SOURCE -> mirror (registered on the bound editor in
    * setExtract): letters land in the focused field, the extract bar is the
    * display surface and must always show what the field holds. */
   TextWatcher mExtractMirrorWatcher;
   ImeSelectionController* mSavedController = nullptr;   /* parked while extracting */

   /* Owns all the 1/2-level selection logic (search/choose/predict/backspace),
    * decoupled from this window so other keyboards can reuse it. */
   ImeSelectionController* mController = nullptr;
   /* Numeric/phone/datetime keyboards commit each key straight to the editor,
    * bypassing the composition/candidate engine (a digit fed to onChar would
    * be held as composing text and never committed). True while such a layout
    * is shown. */
   bool mDirectCommit = false;
   /* User pressed the 123 key on the text keyboard -> the symbols layout is
    * shown temporarily; ABC switches back. Independent of inputType (the field
    * is still text). Reset whenever setInputType loads a fresh layout.
    * Three states (AOSP's KeyboardLayoutSet letters/symbols/symbolsShifted
    * pages, collapsed to an enum - no layout-set machinery): the symbols
    * page's shift key flips Symbols <-> SymbolsShifted, while on Letters it
    * is the sticky-caps shift. */
   enum class KeyboardMode { Letters, Symbols, SymbolsShifted };
   KeyboardMode mKeyboardMode = KeyboardMode::Letters;

   /* The language-switch key on the text keyboard (qwerty.xml codes=-101).
    * AOSP's framework Keyboard defines only -1..-6 and NO language code —
    * the SoftKeyboard sample defines its private codes on the IME side
    * (LatinKeyboardView), and this window is CDROID's IME-side class, so
    * the code lives HERE, not in Keyboard. Tap cycles methods, long-press
    * opens the picker. */
   static constexpr int KEYCODE_IME_SWITCH = -101;
public:
   /* layoutResId: the IME container layout (0 = the built-in
    * ime_pinyin_keyboard). See InputMethod::getIMEWindowLayout. */
   IMEWindow(int w,int h,int layoutResId=0);
   ~IMEWindow(){
       LOGD("delete IMEWindow %p",this);
       /* Unbind the extract seam before the object dies: the watcher and
        * detach copies installed on the app-owned source capture `this`.
        * The window can be deleted mid-extract without ever running
        * setExtract(off) - InputMethodManager::setInputMethod rebuilds the
        * window when the method chrome differs, and IMM teardown closes it -
        * so surviving copies would fire into freed memory on the source's
        * next text change (UAF). */
       if (mExtractSource != nullptr) {
           mExtractSource->removeTextChangedListener(mExtractMirrorWatcher);
           mExtractSource->removeOnAttachStateChangeListener(mExtractSourceDetach);
           mExtractSource = nullptr;
       }
       delete mController;
       // Extract mode PARKS the controller in mSavedController (:376) and
       // nulls mController; dying mid-extract (method-switch chrome rebuild,
       // IMM teardown) therefore skips the delete above — one 168B leak per
       // mid-extract death (valgrind 11-14, loss record #768).
       delete mSavedController;
       /* Reap chrome trees parked in the DETACHED state: ~ViewGroup frees only
        * attached children, and setExtract swaps the two chromes via removeView
        * (:302 parks the docked chrome on extract-enter, :392 parks the extract
        * chrome on dock) — whichever is detached at death leaks whole. Same
        * reapDetached shape as ~Toolbar; the getParent() guard keeps it
        * idempotent against the attached-children sweep in ~ViewGroup. */
       auto reapDetachedChrome = [](View* v){ if(v && v->getParent()==nullptr) delete v; };
       reapDetachedChrome(mNormalContent);
       reapDetachedChrome(mExtractContent);
       // Null the IMM's pointer only if it still points at US: a replacement
       // window may already be assigned (method switch rebuilding the chrome —
       // close() deletes asynchronously) and must not be orphaned by our dtor.
       // peekInstance, NOT getInstance: during shutdown the singleton is
       // already destroyed, and a pending async window deletion must not
       // resurrect it.
       if(InputMethodManager*const imm = InputMethodManager::peekInstance())
           if(imm->imeWindow == this) imm->imeWindow = nullptr;
   }
   /* The active engine changed (method switch); hand it to the controller. */
   void setActiveMethod(InputMethod* im){ if(mController) mController->setInputMethod(im); }
   /* Point the composition engine's strip at a chrome's CandidateView and
    * wire its tap listener. Shared by the ctor's docked chrome and setExtract's
    * chrome swaps, so both chromes present the same candidates behavior (AOSP
    * extract shows the candidate view together with the mirrored editor). */
   void bindCandidateView(CandidateView* cv){
       candidateView = cv;
       if(mController) mController->setCandidateView(cv);
       /* The null guard: a listener installed on the extract strip can fire
        * after a later swap parked the controller (a product extract chrome
        * without @+id/predict2 keeps the legacy degrade). */
       cv->setPredictListener([this](CandidateView&,const std::string&s,int id){
           if(mController) mController->onCandidateSelected(s,id);
       });
   }
   /* Toggle direct-commit mode for the numeric/phone/datetime layouts. Entering
    * it drops any half-composed text so a stale composition does not leak back
    * when the user returns to a text field. */
   void setDirectCommit(bool d){
       if(d && mController) mController->reset();
       mDirectCommit = d;
   }
   /* The single writer of mKeyboardMode for the KEY-DRIVEN flow (the 123/ABC
    * and symbols-shift keys): sets the state and applies its layout. Named
    * for LatinIME's KeyboardSwitcher.setKeyboardMode — the same operation on
    * the same concept (the keyboard's letter/symbol page mode). The symbols
    * pages are IME-internal (not inputType-driven, never routed through
    * getKeyboardLayout); Letters restores the field's text layout (custom
    * for this inputType if the method supplies one, else its registered
    * layout). setInputType's writes stay state-only — its layout is
    * inputType-driven. Entering a symbols page drops a sticky shift (AOSP
    * enters the symbol pages shift-cleared); on the Symbols <-> SymbolsShifted
    * flip the clear is an idempotent no-op — the freshly installed page
    * already starts unshifted. */
   void setKeyboardMode(KeyboardMode mode){
       InputMethodManager& imm = InputMethodManager::getInstance();
       mKeyboardMode = mode;
       int layout;
       switch(mode){
       case KeyboardMode::SymbolsShifted:
           layout = cdroid::internal::R::xml::symbols_shift; break;
       case KeyboardMode::Symbols:
           layout = cdroid::internal::R::xml::symbols; break;
       case KeyboardMode::Letters:
       default: {
           const int c = imm.im ? imm.im->getKeyboardLayout(imm.mInputType) : 0;
           layout = c ? c : imm.activeTextLayout();
           break;
       }
       }
       if(mode != KeyboardMode::Letters && kbdView) kbdView->setShifted(false);
       imm.applyKeyboard(layout);
   }
   void onSizeChanged(int w,int h,int ow,int oh)override{
       // kbdView may be absent (a product chrome without @id/keyboardview —
       // the ctor degrades instead of crashing).
       if(kbdView) kbdView->onSizeChanged(w,h,ow,oh);
       Window::onSizeChanged(w,h,ow,oh);
   }
   bool onKeyUp(int keyCode,KeyEvent& evt)override{
       LOGD("...%d flags=%x",keyCode,evt.getFlags());
       switch(keyCode){
       // AOSP InputMethodService.onBackPressed: BACK hides the IME (the app
       // below must NOT see it). ESC was the desktop-testing stand-in.
       case KeyEvent::KEYCODE_BACK:setVisibility(View::INVISIBLE);return true;
       default: return Window::onKeyUp(keyCode,evt);
       }
   }
   /* The commit target for keyboard input. While extracting, the extract
    * chrome is a DISPLAY MIRROR of the served editor (this chrome is not
    * fullscreen - the real field stays visible), so editing stays in the
    * SOURCE field: both input channels (soft keys through commitText and
    * focused-view key dispatch) converge there, and the mirror live-follows
    * via a TextWatcher. Splitting them (keys into the mirror, hardware keys
    * into the field) was the "two boxes never agree" bug.
    * DERIVED, never stored: the old stored mBuddy had to be re-pointed on
    * every serve and restored on extract end, and a missed path dangled it
    * (board auto-test crash: onKey committed into a freed dialog editor). */
   View* commitTarget() const {
       if (mExtracting && mExtractSource != nullptr) return mExtractSource;
       InputMethodManager* const imm = InputMethodManager::peekInstance();
       return imm != nullptr ? imm->servedView() : nullptr;
   }
   /* Deliver a committed UTF-8 string to the editor (the controller's committer
    * target). */
   void commitText(const std::string&txt){
       const std::wstring uniTxt = TextUtils::utf8tounicode(txt);
       if(View*const target = commitTarget()) target->commitText(uniTxt);
   }
   /* Inline-composing dispatch (InputConnection.setComposingText family).
   * Composing is an editor-only concept - cast to EditText, non-editors
   * (plain TextViews, other views) simply never compose. */
   void pushComposing(const std::string&txt){
       if(auto*const ed = dynamic_cast<EditText*>(commitTarget()))
           ed->setComposingText(TextUtils::utf8tounicode(txt));
   }
   void finishComposing(){
       if(auto*const ed = dynamic_cast<EditText*>(commitTarget()))
           ed->finishComposingText();
   }
   /* AOSP: an IME that finds an action in the editor's EditorInfo calls
    * performEditorAction(actionId) instead of delivering a plain enter. This
    * is the in-process equivalent: hand the focused editor its explicit ime
    * action. Returns false when the editor has no explicit action (< GO), so
    * the caller keeps the legacy behavior (hide on DONE, newline on enter). */
   bool deliverEditorAction(){
       TextView* tv = dynamic_cast<TextView*>(commitTarget());
       if(tv == nullptr) return false;
       const int actionId = tv->getImeOptions() & EditorInfo::IME_MASK_ACTION;
       if(actionId < EditorInfo::IME_ACTION_GO) return false;
       tv->onEditorAction(actionId);
       return true;
   }
   void changeCapital(){
       if(kbdView == nullptr) return;
       Keyboard*keyboard = kbdView->getKeyboard();
       std::vector<Keyboard::Key*>&keys = keyboard->getKeys();
       for(int i=0;i<keys.size();i++){
           Keyboard::Key& k = *keys[i];
           /* Unicode-aware case flip (Character:: wraps myicu, the same
              helpers KeyboardView uses): the old C-locale isalpha/toupper
              skipped every non-ASCII letter outright (German ö, Spanish ñ -
              shift never flipped them) and feeds glibc's ctype table an
              out-of-range index for codepoints like Cyrillic 0x430 (UB). */
           if(k.codes.empty() || k.modifier || k.sticky) continue;
           const int c = k.codes[0];
           if(!Character::isLowerCase(c) && !Character::isUpperCase(c)) continue;
           k.codes[0] = Character::isLowerCase(c) ? Character::toUpperCase(c)
                                                  : Character::toLowerCase(c);
       }
   }
   void onVisibilityChanged(View& changedView,int visibility)override{
       Window::onVisibilityChanged(changedView,visibility);
       // windowSoftInputMode driving (AOSP adjustResize): the WMS lays every
       // visible application window out inside the area left above us while we
       // are up, and restores their frames when we go away.
       if(&changedView==this){
           WindowManager& wms = WindowManager::getInstance();
           if(visibility==View::VISIBLE)      wms.onSoftInputShown(this);
           else if(visibility==View::INVISIBLE) wms.onSoftInputHidden(this);
       }
   }
   /* Key-action wiring for the CURRENT kbdView (the ctor built it for the
    * docked chrome): the extract swap re-points kbdView at a freshly
    * inflated KeyboardView that carries no listener — keys that render but
    * never fire (chars dead, 123 no-ops) is the skipped-this symptom. */
   void installKeyboardCallbacks();

   /* Lazily inflate the extract chrome (mirror editor + action + keyboard).
    * Same contract as the ctor's normal inflate: @id/keyboardview required,
    * everything else optional; degrade to no-extract on a broken layout. */
   void ensureExtractContent(){
      if(mExtractContent != nullptr) return;
      View* vg = nullptr;
      try {
         vg = LayoutInflater::from(mContext)->inflate(R::layout::ime_extract_keyboard,this,false);
      } catch (std::exception& e) {
         LOGE("extract layout inflate failed: %s", e.what());
         return;
      }
      KeyboardView* const kv = (KeyboardView*)vg->findViewById(R::id::keyboardview);
      EditText* const ed = (EditText*)vg->findViewById(R::id::extract_edit);
      if(kv == nullptr || ed == nullptr){
         LOGE("extract layout missing keyboardview/extract_edit - extract disabled");
         delete vg;
         return;
      }
      mExtractContent = vg;
      mExtractEdit = ed;
      /* Any text change in the mirror marks it dirty. The programmatic
       * mirror setText in setExtract fires this too - the flag is reset
       * right after mirroring, so only real keystrokes keep it set. */
      mExtractDirtyWatcher.afterTextChanged = [this](Editable&) { mExtractDirty = true; };
      ed->addTextChangedListener(mExtractDirtyWatcher);
      /* Live one-way sync SOURCE -> mirror: editing stays in the real field,
       * the bar just displays what the field holds. Programmatic sync must
       * not count as mirror typing - reset the dirty flag. */
      mExtractMirrorWatcher.afterTextChanged = [this](Editable&) {
          if (mExtracting && mExtractSource != nullptr && mExtractEdit != nullptr) {
              /* Recursion breakers (run-20261112-r1 stack overflow, case 12).
               * setText fires afterTextChanged even when the content is
               * identical, so a self-bound bar (source == mirror, a tap on
               * the extract bar re-serving it) re-fired this watcher on
               * itself forever - 44+ rings x ~2KB/frame through a full
               * relayout blew the 8MB main stack. AOSP's extract cannot loop
               * structurally: ExtractEditText redirects every edit of its own
               * to the SOURCE editor (one-way write topology, android-35
               * ExtractEditText.java:185) plus internal-changes suppression
               * (:58); in this in-process display-only model the identity +
               * equality guards below are the equivalent barrier. */
              if (mExtractSource == mExtractEdit) return;
              const std::string next = mExtractSource->getText().toUTF8();
              if (((TextView*)mExtractEdit)->getText().toUTF8() == next) return;
              ((TextView*)mExtractEdit)->setText(next);
              mExtractDirty = false;
          }
      };
      /* Display-only mirror: never focusable, so taps/key dispatch can never
       * move editing into it and diverge from the real field. */
      ed->setFocusable(false);
      /* No extract_action / closekeyboard wiring: the extract chrome carries
       * neither button any more (the RETURN key carries the editor's ime
       * action, the -3 key hides the keyboard), and with the ids gone from
       * the layouts R::id no longer has the symbols. */
   }
   /* Swap the window between the docked chrome and the fullscreen extract
    * chrome. The keyboard is re-installed by the caller (applyKeyboard)
    * because kbdView now points into the other tree. */
   void setExtract(TextView* source, bool on){
      if(!on && !mExtracting) return;
      ensureExtractContent();
      if(on && (mExtractContent == nullptr || source == nullptr)) return;
      /* Self-extract refuse: the display-only bar must never be its own
       * extract source. Binding the mirror as source installs the mirror
       * watcher ON the mirror, and every mirror setText re-fires it on
       * itself (the run-20261112-r1 infinite-recursion stack overflow).
       * AOSP makes self-extract structurally impossible (ExtractEditText
       * routes viewClicked to the IMS and redirects its edits to the source
       * editor, so the mirror is never a serve target); keep the current
       * chrome/binding - a tap on the bar is caret positioning, not a
       * serve switch. */
      if(on && source == (TextView*)mExtractEdit) return;
      if(on){
         if(!mExtracting){
            mNormalContent = getChildAt(0);
            if(mNormalContent != nullptr) removeView(mNormalContent);
         }
         /* (Re)mirror and (Re)bind on EVERY open, not just the first swap:
          * the chrome can still be installed from a session whose teardown
          * was skipped (hideSoftInputFromView docks only while the served
          * view still matches - a closing dialog moves mServedView first),
          * and AOSP re-extracts on every onStartInput. Without this, a
          * second session early-returned on mExtracting, kept the first
          * session's mirror text and committed into a dead editor
          * ("edit works once, then never again"). */
         /* toUTF8() (by value) + the std::string setText overload: no owned
          * String* crossing the seam and no toString() flavor dependence -
          * the CharSequence* overload TAKES OWNERSHIP (the pitfalls seam). */
         /* via the TextView* base: EditText's own setText(const std::string&)
          * hides the base overloads (C++ name hiding) */
         /* Skip the write when the text is unchanged: an equal setText still
          * fires afterTextChanged (re-arming the dirty watcher) and pays a
          * full relayout for a visual no-op. (AOSP's extract edit is fed via
          * setExtractedText under internal-change suppression, not an
          * equality check - this skip is the in-process equivalent.) */
         const std::string mirrored = source->getText().toUTF8();
         if (((TextView*)mExtractEdit)->getText().toUTF8() != mirrored)
             ((TextView*)mExtractEdit)->setText(mirrored);
         if(source->getHint() != nullptr)
             ((TextView*)mExtractEdit)->setHint(source->getHint()->toUTF8());
         mExtractEdit->setInputType(source->getInputType());
         mExtractDirty = false;   /* the mirror setText above armed the watcher */
         if (mExtractSource != nullptr) {
            mExtractSource->removeTextChangedListener(mExtractMirrorWatcher);
            mExtractSource->removeOnAttachStateChangeListener(mExtractSourceDetach);
         }
         mExtractSource = source;
         source->addTextChangedListener(mExtractMirrorWatcher);
         mExtractSourceDetach.onViewDetachedFromWindow = [this](View& v) {
            /* Unbind AND remove BOTH copies this binding installed on the
             * view, or they strand: nulling the binding alone leaves the
             * mirror watcher firing a stale mirror into a live session from
             * a recycled/re-attached view (the next setExtract skips the
             * remove because mExtractSource is already null), and a detach
             * copy left behind re-fires on the view's NEXT detach, nulling a
             * since-REBOUND mExtractSource (zombie extract) - the 11-05
             * listener-strand class, mServedDetach's recipe one screen up.
             * TextWatcher copies compare by identity (shared mID,
             * textwatcher.h:36), so removal matches regardless of lambda
             * content; removing listeners of OTHER lists from inside the
             * DETACH dispatch never touches the list being iterated. */
            /* TextWatcher list lives on TextView (AOSP parity); the detach
             * callback hands us the View base. Cast back - the only install
             * site (setExtract, TextView* source) guarantees the type. */
            static_cast<TextView&>(v).removeTextChangedListener(mExtractMirrorWatcher);
            v.removeOnAttachStateChangeListener(mExtractSourceDetach);
            mExtractSource = nullptr;   /* the editor is going away: unbind */
         };
         source->addOnAttachStateChangeListener(mExtractSourceDetach);
         if(!mExtracting){
            addView(mExtractContent);
            kbdView = (KeyboardView*)mExtractContent->findViewById(R::id::keyboardview);
            installKeyboardCallbacks();   /* the fresh KeyboardView has no listener */
            /* AOSP extract keeps the candidates visible together with the
             * mirrored editor (setExtractViewShown governs both), so the
             * extract chrome ships a @+id/predict2 strip like the docked
             * one: rebind the composition controller's strip into it and
             * keep composing (a conversion method - pinyin/korean - works
             * in fullscreen exactly as docked). Only a product extract
             * chrome WITHOUT a strip keeps the legacy degrade: park the
             * controller (onKey's literal-commit arm), restored on
             * swap-back - with no strip a live controller would eat every
             * letter into the composition engine and never commit it. */
            CandidateView*const ecv = (CandidateView*)mExtractContent->findViewById(R::id::predict2);
            if(ecv != nullptr && mController != nullptr){
                bindCandidateView(ecv);
            } else {
                mSavedController = mController;
                mController = nullptr;
            }
            mExtracting = true;   /* commitTarget() now returns the source */
         }
      } else {
         commitExtract();
         if (mExtractSource != nullptr) {
            mExtractSource->removeTextChangedListener(mExtractMirrorWatcher);
            mExtractSource->removeOnAttachStateChangeListener(mExtractSourceDetach);
            mExtractSource = nullptr;
         }
         if(mExtractContent != nullptr) removeView(mExtractContent);
         if(mNormalContent != nullptr){
            addView(mNormalContent);
            kbdView = (KeyboardView*)mNormalContent->findViewById(R::id::keyboardview);
            candidateView = (CandidateView*)mNormalContent->findViewById(R::id::predict2);
            installKeyboardCallbacks();
         }
         /* Unpark a parked controller (the legacy degrade's copy); one that
          * was REBOUND into the extract strip is live and only needs its
          * strip pointed back at the docked chrome's view. The parked copy
          * is then consumed: leaving it aliased to the live controller
          * makes ~IMEWindow's delete mController + delete mSavedController
          * a double free after ANY completed extract cycle (app exit closes
          * the IME window through ~IMM). */
         if(mController == nullptr) mController = mSavedController;
         mSavedController = nullptr;
         mExtracting = false;
         if(candidateView != nullptr && mController != nullptr)
            bindCandidateView(candidateView);
      }
      requestLayout();
   }
   /* Copy the mirror text back to the original editor. AOSP keeps typed text
    * on BACK/close; the explicit action button additionally fires the
    * editor's ime action when it declared one. */
   void commitExtract(){
      if(!mExtracting || mExtractSource == nullptr || mExtractEdit == nullptr) return;
      /* Write back only when the mirror itself was typed into (display-only
       * today, so this is belt-and-braces); never push a never-typed
       * snapshot back - that would revert live-typed field text. */
      if(mExtractDirty) {
          mExtractSource->setText(mExtractEdit->getText().toUTF8());
          mExtractDirty = false;
      }
   }
};

IMEWindow::IMEWindow(int w,int h,int layoutResId):Window(0,0,w,h,TYPE_SYSTEM_WINDOW){
    // The IME window stays focusable (default). It only consumes input events
    // while VISIBLE; hiding it via setVisibility(INVISIBLE) removes it from both
    // touch routing and key dispatch in WindowManager, so a dismissed keyboard
    // does not keep eating events.
    // Touch-modality guard (the dispatcher honors FLAG_NOT_TOUCH_MODAL like
    // InputDispatcher.findTouchedWindowAtLocked): the keyboard must only claim
    // pointer events INSIDE its frame — a tap on the app above the keyboard
    // reaches the app (the IME never blocks touches behind it on AOSP either),
    // which is exactly NOT_TOUCH_MODAL's contract.
    setFlags(WindowManager::LayoutParams::FLAG_NOT_TOUCH_MODAL,
             WindowManager::LayoutParams::FLAG_NOT_TOUCH_MODAL);
    InputMethodManager&imm = InputMethodManager::getInstance();
    // The container layout: the built-in pinyin chrome by default, or the
    // active method's custom one (InputMethod::getIMEWindowLayout — the
    // window-chrome twin of getKeyboardLayout: a product subclass ships its
    // own IME chrome from the app pak). A broken layout must not abort the
    // whole process (inflate throws); degrade to a text-less window instead.
    const int layout = layoutResId ? layoutResId : cdroid::R::layout::ime_pinyin_keyboard;
    kbdView = nullptr;
    candidateView = nullptr;
    mController = nullptr;
    View*vg = nullptr;
    try {
        vg = LayoutInflater::from(mContext)->inflate(layout,this,false);
    } catch (std::exception&e) {
        LOGE("IME layout inflate failed: %s", e.what());
        return;
    }
    // The layout contract: the KeyboardView under @id/keyboardview is REQUIRED
    // (it is the keyboard); the candidate strip (@id/predict2) and the close
    // button (@id/closekeyboard) are OPTIONAL — a missing one degrades (no
    // candidates / no close affordance) instead of crashing, so a product may
    // ship a keyboard-only chrome. The members are committed only AFTER the
    // required-id check, so the delete-vg degrade path leaves no dangling
    // pointers into the freed tree.
    KeyboardView*const kv = (KeyboardView*)vg->findViewById(R::id::keyboardview);
    if(kv == nullptr){
        LOGE("IME layout 0x%08x has no @id/keyboardview KeyboardView - keyboard disabled",layout);
        delete vg;
        return;
    }
    kbdView = kv;
    candidateView = (CandidateView*)vg->findViewById(R::id::predict2);
    if(candidateView){
        // The controller owns the 1/2-level selection logic; the committer delivers
        // each committed phrase/word to the focused editor via this->commitText.
        mController = new ImeSelectionController(candidateView,
            [this](const std::string& s){ commitText(s); });
        /* Inline composing: the editor's underlined region follows the
         * keystrokes; word commits ride commitText's replace-region rule. */
        mController->setComposingHooks(
            [this](const std::string& s){ pushComposing(s); },
            [this](){ finishComposing(); });
        bindCandidateView(candidateView);
    }
    addView(vg);//layout(0,0,getWidth(),h);
    vg->requestLayout();
    setId(123);
    setVisibility(INVISIBLE);
    installKeyboardCallbacks();
}

void IMEWindow::installKeyboardCallbacks(){
    KeyboardView::OnKeyboardActionListener listener;
    listener.onPress=[this](int primaryCode){
        LOGD("primaryCode=%d %x",primaryCode,primaryCode);
        // Chars are committed on RELEASE via onKey (not here on press), so that
        // a long-press popup can abort the base char through mAbortKey (AOSP:
        // detectAndSendKey/onKey runs on ACTION_UP and is skipped when aborted).
        (void)primaryCode;
    };
    listener.onRelease = [this](int primaryCode){
    };
    /* AOSP onText: a Key with keyOutputText (framework KeyboardView's
     * detectAndSendKey dispatches those here instead of onKey) commits the
     * whole sequence - e.g. the Uzbek oʻ/gʻ digraph keys. Was a log-only
     * stub; nothing in the fleet used keyOutputText, so wiring it changes
     * no existing keyboard. One-shot caps as in AOSP KeyboardView.adjustCase
     * (inner comment below): a shifted text of <3 UTF-16 units whose first
     * unit is lowercase is uppercased in full ("oʻ"->"Oʻ"); then consume
     * the shift. */
    listener.onText= [this](std::string&text){
        LOGD("onText(%s)",text.c_str());
        if(kbdView && kbdView->isShifted()){
            /* AOSP KeyboardView.adjustCase (KeyboardView.java:597): a shifted
             * keyboard uppercases short lowercase labels - Character.isLowerCase
             * on the FIRST UTF-16 unit (Java char), then toUpperCase of the
             * whole sequence; len<3 keeps words/URLs like ".com" untouched.
             * Same idiom as the ported KeyboardView::adjustCase
             * (keyboardview.cc), which stays private/display-only as in AOSP,
             * so the commit path repeats it here. char16_t (not wchar_t)
             * matches the Java char overload and is ILP32-unambiguous. */
            const std::u16string u16 = TextUtils::utf8_utf16(text);
            if( !u16.empty() && (u16.size()<3) && Character::isLowerCase(u16[0]) ){
                std::u16string ups(u16.size(), u'\0');
                for(size_t i=0;i<u16.size();i++)
                    ups[i] = Character::toUpperCase(u16[i]);
                text = TextUtils::utf16_utf8(ups);
            }
        }
        commitText(text);
        if(kbdView && kbdView->isShifted()){
            changeCapital();
            kbdView->setShifted(false);
        }
    };
    listener.onKey = [this](int primaryCode,const std::vector<int>&keyCodes){
        KeyEvent keyEvent;
        InputMethodManager&imm = InputMethodManager::getInstance();
        LOGD("primaryCode=%x %d keys",primaryCode,keyCodes.size());
        switch(primaryCode){
        case Keyboard::KEYCODE_MODE_CHANGE: imm.toggleKeyboardMode(); break;
        /* The globe key (KEYCODE_IME_SWITCH, the IME-private language-switch
         * code qwerty.xml emits): tap cycles the registered methods; the
         * picker lives on the long-press (onKeyLongPress). */
        case KEYCODE_IME_SWITCH: imm.switchToNextMethod(); break;
        /* Shift has two jobs by page (AOSP KeyboardLayoutSet semantics): on
         * Letters it is the sticky-caps shift -- it flips the OUTPUT case
         * (changeCapital: the letter keys' codes) AND the display state
         * (setShifted: the sticky key's checkable/checked background +
         * adjustCase uppercasing the labels; AOSP pairs them). On the symbol
         * pages it flips between the two pages (symbols <-> symbols_shift);
         * the shift key is NOT a caps toggle there -- setKeyboardMode drops
         * a sticky shift entering a symbols page (idempotent on flips). */
        case Keyboard::KEYCODE_SHIFT:
            if(mKeyboardMode == KeyboardMode::Letters){
                changeCapital();
                if (kbdView) kbdView->setShifted(!kbdView->isShifted());
            } else {
                // Page flip through the single mode writer; the shift key is
                // NOT a caps toggle here — setKeyboardMode clears sticky
                // shift entering a symbols page (idempotent on flips).
                setKeyboardMode(mKeyboardMode == KeyboardMode::Symbols
                                ? KeyboardMode::SymbolsShifted : KeyboardMode::Symbols);
            }
            break;
        case Keyboard::KEYCODE_CANCEL   :   // -3: the XMLs' bottom-left key
        case Keyboard::KEYCODE_DONE     :   // -4: same dismissal semantics
             // The bottom-left key is the DEDICATED hide key (Gboard's
             // keyboard-collapse parity): always collapse, never an action.
             // The key shipped as codes="-3" (KEYCODE_CANCEL), which had NO
             // arm in this switch before - it fell to the default and was
             // silently dropped, so the button did nothing at all. The
             // editor's ime action belongs to the RETURN key alone (it is
             // the one setImeAction relabels to Go/Next/...).
             setVisibility(View::INVISIBLE); break;
        case Keyboard::KEYCODE_DELETE:
        case Keyboard::KEYCODE_BACKSPACE:
             // Composing-aware: while a pinyin is in progress the backspace edits
             // the composing buffer (undo last fixed word, or drop the last typed
             // char); only when nothing is composing do we forward a real
             // KEYCODE_DEL to delete in the editor. No controller (a product
             // chrome without a candidate strip) -> always a real DEL.
             if(mController==nullptr || !mController->onBackspace()){
                 keyEvent.initialize(0,InputDevice::SOURCE_KEYBOARD,0,KeyEvent::ACTION_DOWN/*action*/,0,KeyEvent::KEYCODE_DEL,
                            0/*scancode*/,0/*metaState*/,1/*repeatCount*/,NOW,NOW/*eventtime*/);
                 imm.sendKeyEvent(keyEvent);
             }break;
        default:
             // Printable key delivered on RELEASE (AOSP onKey model). A long-
             // press popup aborts the base char via mAbortKey, and the chosen
             // accent arrives here while the popup is still showing -- commit
             // it directly (pickChar) instead of composing (onChar).
             if(primaryCode>0){
                 // The enter key (codes=10): with an explicit ime action it IS
                 // the action key (AOSP relabels the enter key and calls
                 // performEditorAction), not a newline.
                 if(primaryCode=='\n'){
                     if(deliverEditorAction()) break;
                     if(mDirectCommit)
                         // Numeric/phone/datetime are single-line fields: no
                         // action declared, so treat the return key as DONE
                         // (hide the IME) rather than commit a newline.
                         { setVisibility(View::INVISIBLE); break; }
                 }
                 if(mDirectCommit)
                     // Numeric/phone/datetime: commit straight to the editor,
                     // no composition / candidate strip (a digit through onChar
                     // would be held as composing and never committed).
                     // Codepoint-safe literal: (char) truncates accents
                     // (0xDF as one invalid byte, 0x161 -> 'a').
                     commitText(TextUtils::unicode2utf8(std::wstring(1,(wchar_t)primaryCode)));
                 else if(mController && kbdView->isMiniKeyboardOnScreen())
                     mController->pickChar(primaryCode);
                 else if(mController)
                     mController->onChar(primaryCode);
                 else
                     // No candidate strip in this chrome (extract mode parks
                     // the controller): letters are literal. Same codepoint-
                     // safe encoding as the directCommit arm.
                     commitText(TextUtils::unicode2utf8(std::wstring(1,(wchar_t)primaryCode)));
                 /* AOSP one-shot caps: a delivered printable consumed the
                  * shift (the enter/action paths that `break` above delivered
                  * nothing and keep it). */
                 if (kbdView && kbdView->isShifted() && !kbdView->isMiniKeyboardOnScreen()) {
                     changeCapital();
                     kbdView->setShifted(false);
                 }
             }break;
        }
    };
    /* Long-press interception: the globe key AND the space key open the
     * input-method picker (LatinIME semantics — space long-press is the
     * language menu, the globe key's long-press the picker). */
    listener.onKeyLongPress = [this](int primaryCode){
        if(primaryCode == KEYCODE_IME_SWITCH || primaryCode == ' '){
            if(kbdView){
                InputMethodManager::getInstance().showMethodPicker(kbdView, primaryCode);
                return true;
            }
        }
        return false;
    };
    kbdView->setOnKeyboardActionListener(listener);
}

InputMethodManager*InputMethodManager::mInst=nullptr;

/* True when the method's locales declare `lang` (ISO-639, lower-case): any
 * comma-separated token's LANGUAGE segment — the part before the first
 * '_'/'-', case-insensitive ("zh_CN" and "ZH-CN" both declare "zh"). Shared
 * by the imeHintLocales match (showSoftInput) and the enabled-set seed
 * (loadEnabledMethods): both compare at language granularity. */
static bool declaresLanguage(const InputMethodManager::ImMethod& m, const std::string& lang){
    if(m.locales.empty() || lang.empty()) return false;
    for(size_t pos = 0; pos <= m.locales.size(); ){
        const size_t comma = m.locales.find(',', pos);
        const size_t len = (comma == std::string::npos) ? m.locales.size() - pos : comma - pos;
        std::string tok = m.locales.substr(pos, len);
        const size_t cut = tok.find_first_of("_-");
        if(cut != std::string::npos) tok.resize(cut);
        std::transform(tok.begin(), tok.end(), tok.begin(),
                       [](unsigned char c){ return (char)tolower(c); });
        if(tok == lang) return true;
        if(comma == std::string::npos) break;
        pos = comma + 1;
    }
    return false;
}

int InputMethodManager::registeMethod(const std::string&name,InputMethod*method,int layoutResId,
        const std::string&locales,const std::string&label){
    imeMethods.push_back({name,method,layoutResId,locales,0,label});
    LOGD("registeInputMethod(%s)%p layout=0x%08x locales=%s",name.c_str(),method,layoutResId,locales.c_str());
    return 0;
}

int InputMethodManager::registeMethod(const std::string&name,InputMethod*method,int layoutResId,
        const std::string&locales,int labelRes){
    imeMethods.push_back({name,method,layoutResId,locales,labelRes,std::string()});
    LOGD("registeInputMethod(%s)%p layout=0x%08x locales=%s labelRes=0x%08x",
         name.c_str(),method,layoutResId,locales.c_str(),labelRes);
    return 0;
}

int InputMethodManager::getInputMethodCount()const{
    /* The public enumeration counts the ENABLED subset (ImMethod::enabled);
     * with the default-enabled catalog this is exactly the old size(). */
    int count = 0;
    for(auto m:imeMethods) if(m.enabled) count++;
    return count;
}

InputMethod*InputMethodManager::getInputMethod(int idx){
    /* Index into the ENABLED subset, matching getInputMethodCount(); nullptr
     * when idx runs past it (the old .at() throw becomes a null return). */
    int pos = 0;
    for(auto m:imeMethods){
        if(!m.enabled) continue;
        if(pos == idx) return m.method;
        pos++;
    }
    return nullptr;
}

std::vector<std::string>InputMethodManager::getInputMethods(std::vector<InputMethod*>*methods){
    std::vector<std::string>ms;
    if(methods)methods->clear();
    for(auto m:imeMethods){
        if(!m.enabled) continue;   // the enabled subset only (ImMethod::enabled)
        ms.push_back(m.name);
        if(methods)methods->push_back(m.method);
    }
    return ms;
}

InputMethod*InputMethodManager::getInputMethod(const std::string&name){
    for(auto m:imeMethods){
        if(m.name.compare(name)==0)
            return m.method;
    }
    return nullptr;
}

/* Under lazy registration the enabled flag and the registered set are the
 * same thing for catalog methods: enable = instantiate+register (idempotent),
 * disable = fold back (the active one is switched away first, the last
 * remaining one is refused). Runtime registeMethod callers outside the
 * catalog keep the plain flag (they own their instances). */
bool InputMethodManager::ensureMethodRegistered(const std::string& name){
    if(getInputMethod(name) != nullptr) return true;   /* idempotent */
    const ImCatalogEntry* e = catalogFind(name);
    if(e == nullptr){
        LOGE("ensureMethodRegistered: \"%s\" is not in the catalog", name.c_str());
        return false;
    }
    registeMethod(e->name, catalogInstantiate(*e), e->layoutResId, e->locales,
                  catalogSelfName(*e));
    /* Registered = enabled for catalog methods (lazy semantics): the picker
     * filters on ImMethod::enabled, and an opt-in method is opted in. */
    for(auto& m : imeMethods)
        if(m.name == name){ m.enabled = true; break; }
    return true;
}

void InputMethodManager::unregisterMethod(const std::string& name){
    for(auto it = imeMethods.begin(); it != imeMethods.end(); ++it){
        if(it->name != name) continue;
        if(imeMethods.size() <= 1){
            LOGW("unregisterMethod: \"%s\" is the last method - refusing", name.c_str());
            return;
        }
        if(im == it->method){
            /* Switch away before the engine dies: the first OTHER method. */
            auto next = (imeMethods.begin() == it) ? imeMethods.begin() + 1 : imeMethods.begin();
            setInputMethod(next->method, next->name);
        }
        delete it->method;
        imeMethods.erase(it);
        LOGD("unregisterMethod(%s)", name.c_str());
        return;
    }
    LOGE("unregisterMethod: \"%s\" is not registered", name.c_str());
}

void InputMethodManager::setInputMethodEnabled(const std::string&name,bool enabled){
    if(catalogFind(name)){
        if(enabled) ensureMethodRegistered(name);
        else        unregisterMethod(name);
        LOGD("setInputMethodEnabled(%s)=%d",name.c_str(),(int)enabled);
        return;
    }
    for(auto&m:imeMethods){
        if(m.name.compare(name)==0){
            m.enabled = enabled;
            LOGD("setInputMethodEnabled(%s)=%d",name.c_str(),(int)enabled);
            return;
        }
    }
    LOGE("setInputMethodEnabled: \"%s\" is not registered",name.c_str());
}

bool InputMethodManager::isInputMethodEnabled(const std::string&name)const{
    if(catalogFind(name)){
        for(const auto& m : imeMethods)
            if(m.name == name) return true;   /* registered = enabled */
        return false;
    }
    for(auto m:imeMethods)
        if(m.name.compare(name)==0) return m.enabled;
    return false;   // not registered = not enabled
}

/* ------------------------------------------------------------------ */
/* Catalog/enabled two-tier state (AOSP's enabled-subtype set). */

void InputMethodManager::loadEnabledMethods(){
    /* Lazy-registration semantics: the persisted snapshot is the
     * authoritative REGISTERED set. Every "name:1" entry is ensured
     * (instantiated on demand, catalog order so the picker stays stable);
     * ":0" names stay unmade — including a defaultOn entry the user
     * disabled. First run keeps the boot seed (English + pinyin) and
     * persists the full catalog so the enabler starts complete. A name
     * first registered after the last save (a product's runtime
     * registeMethod) is unknown to the snapshot and untouched. */
    std::shared_ptr<SharedPreferences> prefs =
        App::getInstance().getSharedPreferences("cdroid_input_method", Context::MODE_PRIVATE);
    const std::string saved = prefs->getString("enabled_input_methods", "");
    if(saved.empty()){
        saveEnabledMethods();
        return;
    }
    std::vector<std::string> want;
    for(size_t pos = 0; pos <= saved.size(); ){
        const size_t comma = saved.find(',', pos);
        const size_t len = (comma == std::string::npos) ? saved.size() - pos : comma - pos;
        const std::string entry = saved.substr(pos, len);   /* "name:1" */
        const size_t colon = entry.rfind(':');
        if(colon != std::string::npos && colon > 0 && entry.substr(colon + 1) == "1")
            want.push_back(entry.substr(0, colon));
        if(comma == std::string::npos) break;
        pos = comma + 1;
    }
    for(const auto& e : kImCatalog){
        const bool on = std::find(want.begin(), want.end(), e.name) != want.end();
        if(on) ensureMethodRegistered(e.name);
        else if(getInputMethod(e.name) != nullptr) unregisterMethod(e.name);
    }
}

void InputMethodManager::saveEnabledMethods(){
    /* Catalog-wide snapshot: 1 = registered (instantiated), 0 = not made.
     * Runtime-registered methods outside the catalog keep the legacy
     * enabled flag entries. */
    std::shared_ptr<SharedPreferences> prefs =
        App::getInstance().getSharedPreferences("cdroid_input_method", Context::MODE_PRIVATE);
    std::string out;
    for(const auto& e : kImCatalog){
        if(!out.empty()) out += ',';
        out += e.name;
        out += (getInputMethod(e.name) != nullptr) ? ":1" : ":0";
    }
    for(const auto& m : imeMethods){
        if(catalogFind(m.name)) continue;   /* already in the catalog sweep */
        if(!out.empty()) out += ',';
        out += m.name;
        out += m.enabled ? ":1" : ":0";
    }
    prefs->edit().putString("enabled_input_methods", out).apply();
}

/* The switcher's "More" entry: the two-line catalog ENABLER — the
 * HarmonyOS language-list shape. Line 1 is the method's native self-name
 * (i18n languages-display, a leading check mark once registered); line 2 is
 * the same language as seen from the CURRENT locale (the CLDR zh/en table,
 * falling back to the English column, then the locale code). A tap toggles
 * LAZY REGISTRATION: enabling instantiates the engine on the spot, disabling
 * folds it back (the active one is switched away, the last remaining method
 * is refused); every toggle persists immediately, same as AOSP's enabler. */
namespace {
class ImCatalogAdapter : public Adapter {
private:
    Context* mContext;
public:
    explicit ImCatalogAdapter(Context* ctx) : mContext(ctx) {}
    int getCount() const override {
        return (int)(sizeof(kImCatalog) / sizeof(kImCatalog[0]));
    }
    void* getItem(int position) const override { return (void*)&kImCatalog[position]; }
    long getItemId(int position) const override { return position; }
    /* Row shape: [ two stacked labels (weight 1) | CheckBox ]. The labels
     * take the official appearances (TextAppearance.Medium vs .Small: 18sp
     * primary vs 14sp secondary-colored) so the hierarchy is the theme's,
     * not hand-picked sizes/colors; the CheckBox is display-only (clicks
     * stay with the row, AlertDialog routes item clicks). Fixed child
     * slots: row[0]=texts (child 0/1 = text1/text2), row[1]=check. */
    View* getView(int position, View* convertView, ViewGroup* parent) override {
        LinearLayout* row = dynamic_cast<LinearLayout*>(convertView);
        if (row == nullptr) {
            row = new LinearLayout(mContext);
            row->setOrientation(LinearLayout::HORIZONTAL);
            row->setGravity(Gravity::CENTER_VERTICAL);
            LinearLayout* texts = new LinearLayout(mContext);
            texts->setOrientation(LinearLayout::VERTICAL);
            /* Mixed-direction friendliness (the Android language-list
             * convention): every row starts at the SAME left edge and the
             * text itself resolves per content - FIRST_STRONG renders an
             * Arabic/Hebrew label with its natural right-to-left run order
             * while the block stays left-anchored, matching how Settings
             * ships its language list. Pinning both explicitly keeps the
             * rows stable against theme-default drift. */
            auto* t1 = new TextView(mContext);
            t1->setTextAppearance(mContext, cdroid::internal::R::style::TextAppearance_Medium);
            /* Absolute LEFT, not START: START is layout-direction relative,
             * and a first-strong RTL paragraph (Farsi/Hebrew rows) flips it,
             * parking the label on the right while the CJK secondary line
             * stays left - the "one left, one right" mismatch. LEFT pins
             * both labels to the same edge; the RTL text still renders in
             * its natural order inside the left-anchored block. */
            t1->setGravity(Gravity::LEFT);
            t1->setTextDirection(View::TEXT_DIRECTION_FIRST_STRONG);
            auto* t2 = new TextView(mContext);
            t2->setTextAppearance(mContext, cdroid::internal::R::style::TextAppearance_Small);
            t2->setGravity(Gravity::LEFT);
            t2->setTextDirection(View::TEXT_DIRECTION_FIRST_STRONG);
            texts->addView(t1, new LinearLayout::LayoutParams(-1, -2));
            texts->addView(t2, new LinearLayout::LayoutParams(-1, -2));
            auto* box = new CheckBox(mContext);
            box->setClickable(false);
            box->setFocusable(false);
            row->addView(texts, new LinearLayout::LayoutParams(0, -2, 1.f));
            row->addView(box, new LinearLayout::LayoutParams(-2, -2));
        }
        LinearLayout* texts = (LinearLayout*)row->getChildAt(0);
        TextView* t1 = (TextView*)texts->getChildAt(0);
        TextView* t2 = (TextView*)texts->getChildAt(1);
        CheckBox* box = (CheckBox*)row->getChildAt(1);
        const ImCatalogEntry& e = kImCatalog[position];
        InputMethodManager* const imm = InputMethodManager::peekInstance();
        const bool on = imm && imm->getInputMethod(e.name) != nullptr;
        t1->setText(catalogSelfName(e));
        t2->setText(catalogSecondaryName(e));
        box->setChecked(on);
        return row;
    }
};
} // namespace

void InputMethodManager::showMoreLanguagesPicker(){
    if(mLangDialog != nullptr) return;   /* already up */
    /* The adapter is handed to setAdapter (the dialog's ListView owns it
     * from there on); the raw back-pointer only toggles + refreshes rows. */
    ImCatalogAdapter* adapter = new ImCatalogAdapter(&App::getInstance());
    AlertDialog::Builder b(&App::getInstance());
    /* AOSP's own add-a-language page title (NOT more_item_label — the user
     * just tapped "More" to get here; repeating it as the title reads as a
     * stray duplicate entry). */
    b.setTitle(imeString(cdroid::internal::R::string::language_selection_title));
    /* A self-managed ListView, NOT Builder.setAdapter: the builder's
     * adapter path auto-dismisses on item click (alertcontroller's
     * !mIsSingleChoice branch), which would close the enabler after ONE
     * toggle. The old setMultiChoiceItems UX stays: rows toggle in place
     * (each applies + persists immediately, the notifyDataSetChanged
     * refreshes the check boxes) and only the OK button closes. */
    ListView* lv = new ListView(&App::getInstance());
    lv->setAdapter(adapter);
    lv->setOnItemClickListener([this, adapter](AdapterView&, View&, int which, long){
        if(which < 0 || which >= (int)(sizeof(kImCatalog) / sizeof(kImCatalog[0]))) return;
        const std::string name = kImCatalog[which].name;
        const bool on = getInputMethod(name) != nullptr;
        setInputMethodEnabled(name, !on);   /* lazy register / fold back */
        saveEnabledMethods();
        adapter->notifyDataSetChanged();    /* refresh the check marks */
    });
    b.setView(lv);
    b.setPositiveButton(imeString(cdroid::internal::R::string::ok), nullptr);
    /* The adapter outlives setView's ListView (~ListView does NOT delete a
     * plain mAdapter - only its header wrapper), so the dismiss hop reaps it
     * alongside the dialog; the raw toggle back-pointer dies with the run. */
    b.setOnDismissListener([this, adapter](Dialog&){
        /* Deferred repossess: this listener can run INSIDE Dialog's own
         * dismiss stack — AlertController's posted auto-dismiss
         * (alertcontroller.cc onButtonClick), cancel(), window sweeps —
         * and Dialog::dismissDialog still touches mWindow AFTER firing
         * this listener. Deleting inline freed the object under those
         * frames: the 1119 edittext SIGSEGV (dialog=0xbdc3823f546c274d,
         * tcache-poisoned, at alertcontroller.cc:521 dialog->dismiss()).
         * One looper hop lands the delete on an idle turn. Ownership
         * moves to the hop (mLangDialog nulled first), so ~IMM's reap
         * only ever fires for a dialog that was never dismissed — no
         * double free, and the hop deleting after ~IMM is safe (the
         * object outlives the singleton; only the looper must outlive
         * the hop, same contract as AlertController's own posted
         * dismiss). */
        AlertDialog* const dlg = mLangDialog;
        if(dlg == nullptr) return;
        mLangDialog = nullptr;
        Handler* h = new Handler();
        h->post([h, dlg, adapter](){
            delete dlg;
            delete adapter;
            delete h;
        });
    });
    mLangDialog = b.create();
    mLangDialog->show();
}

std::string InputMethodManager::methodDisplayName(const ImMethod& m)const{
    /* labelRes wins (a locale-adaptive string from the registering pak);
     * an empty/failed lookup falls to the literal label, then the raw name
     * (the rule: an empty display entry means "show the name"). */
    if(m.labelRes){
        const std::string s = App::getInstance().getString(m.labelRes);
        if(!s.empty()) return s;
    }
    return m.label.empty() ? m.name : m.label;
}

void InputMethodManager::updateImeStrings(){
    /* AOSP: the IME's Resources configuration follows the ACTIVE subtype
       locale (LatinIME applies a subtype-locale overlay config on every
       switch; the served app's resources keep the system locale). The
       single-process equivalent: a PRIVATE ResourcesImpl over the same
       AssetManager, reconfigured here — the app's own resource table never
       sees this configuration, so there is no app-wide config-change
       cascade. Strings only; the density stays at the seeded device
       metrics. */
    App& app = App::getInstance();
    Configuration cfg = app.getResources().getConfiguration();
    /* The method's FIRST locale token drives ("de-CH,fr-CH,it-CH" -> de-CH);
       a method with no declared locale keeps the system locale. */
    std::string tag;
    if(im != nullptr){
        for(const auto& m : imeMethods){
            if(m.method == im){ tag = m.locales; break; }
        }
    }
    const size_t comma = tag.find(',');
    if(comma != std::string::npos) tag.resize(comma);
    if(!tag.empty()) cfg.setLocale(Locale::forLanguageTag(tag));
    if(mImeStrings == nullptr)
        mImeStrings = std::make_unique<ResourcesImpl>(&app.getAssets(),
                nullptr, &app.getDisplayMetrics());
    mImeStrings->updateConfiguration(&cfg, nullptr);
}

std::string InputMethodManager::imeString(int resId){
    if(mImeStrings == nullptr) updateImeStrings();
    return mImeStrings->getString(resId);
}

void InputMethodManager::switchToNextMethod(){
    /* The globe cycle stays inside the ENABLED subset (AOSP
     * switchToNextInputMethod only walks the user's enabled subtypes). With
     * the default-enabled catalog this is exactly the old +1 wraparound;
     * disabled entries are stepped over. */
    size_t enabledCount = 0;
    for(auto m:imeMethods) if(m.enabled) enabledCount++;
    if(enabledCount < 2) return;   // nothing (else) to cycle to
    size_t cur = 0;
    for(size_t i=0;i<imeMethods.size();i++)
        if(imeMethods[i].method == im){ cur = i; break; }
    for(size_t step=1;step<=imeMethods.size();step++){
        const size_t next = (cur+step)%imeMethods.size();
        if(imeMethods[next].enabled){
            setInputMethod(imeMethods[next].name);
            return;
        }
    }
}

/* Globe/space long-press: the input-method picker. PopupMenu is fire-and-
 * forget by contract (populate, show, drop the pointer). The item listener
 * must NOT capture this — the IMM singleton can die before a pending click
 * during teardown — so the picked method NAME travels by value and
 * re-resolves through peekInstance. */
void InputMethodManager::showMethodPicker(KeyboardView* kbd, int primaryCode){
    if(kbd == nullptr || imeMethods.empty()) return;
    /* The picker lists the ENABLED subset (AOSP's subtype switcher reads the
     * user's enabled list — the InputMethodManagerService selection — not the
     * full method.xml catalog; the catalog belongs behind a settings/"more"
     * page). itemId == index into this list. */
    std::vector<std::string> names;
    std::vector<std::string> labels;
    int checkedId = -1;
    for(size_t i=0;i<imeMethods.size();i++){
        if(!imeMethods[i].enabled) continue;
        if(checkedId < 0 && imeMethods[i].method == im) checkedId = (int)names.size();
        names.push_back(imeMethods[i].name);
        labels.push_back(methodDisplayName(imeMethods[i]));
    }
    PopupMenu* menu = new PopupMenu(kbd->getContext(), kbd);
    Menu* m = menu->getMenu();
    for(size_t i=0;i<names.size();i++)
        m->add(0/*groupId*/,(int)i/*itemId*/,(int)i/*order*/,labels[i]);
    m->setGroupCheckable(0,true,true);   // exclusive radio group
    if(checkedId >= 0)
        if(MenuItem* item = m->findItem(checkedId)) item->setChecked(true);
    /* Trailing "More" entry in its OWN group (outside the radio set): opens
     * the catalog enabler — AOSP's switcher overflow into subtype settings.
     * Shown even when the enabled list is empty (the only way back in). */
    const int moreId = (int)names.size();
    m->add(1/*groupId*/,moreId/*itemId*/,moreId/*order*/,
           imeString(cdroid::internal::R::string::more_item_label));
    menu->setOnMenuItemClickListener([names,moreId](MenuItem& item)->bool{
        if(InputMethodManager*const imm = InputMethodManager::peekInstance()){
            if(item.getItemId() == moreId)
                imm->showMoreLanguagesPicker();
            else if(item.getItemId() < (int)names.size())
                imm->setInputMethod(names[item.getItemId()]);
        }
        return true;
    });
    /* Anchor the menu at the PRESSED KEY, not the whole keyboard view (AOSP
     * menus anchor to the button). Keyboard keys are drawn, not views, so
     * compute the key's top-center the way KeyboardView::onLongPress does
     * for the mini-keyboard popup and point-anchor through show(x,y) —
     * MenuPopupHelper centers the transition epicenter there too.
     * No manual window raising: the anchor lives in the IME window (a
     * TYPE_SYSTEM window) and PopupWindow derives its type from the HOST
     * window (AOSP sub-window semantics), so the menu composites above the
     * keyboard by construction. */
    int x = 0, y = 0;
    if(Keyboard* keyboard = kbd->getKeyboard()) {
        for(Keyboard::Key* key : keyboard->getKeys()) {
            if(!key->codes.empty() && key->codes[0] == primaryCode) {
                x = kbd->getPaddingLeft() + key->x + key->width / 2;
                y = kbd->getPaddingTop() + key->y;
                break;
            }
        }
    }
    menu->show(x, y);
}

InputMethodManager::InputMethodManager(){
    im = nullptr;
    mInputType = 0;
    imeWindow = nullptr;
}

InputMethodManager::~InputMethodManager(){
    mInst = nullptr;
    LOGD("InputMethodManager Destroied!");
    /* Reap a still-open language enabler before the window world goes away
     * (owner-managed; ~Dialog removes a still-live window itself). */
    delete mLangDialog;
    mLangDialog = nullptr;
    if(imeWindow){
        // Plain close() suffices even here (~App teardown): finishClose
        // self-detects the quit state and runs its (onDestroy + delete) tail
        // inline once nothing polls the main looper anymore.
        imeWindow->close();
        imeWindow = nullptr;
    }
    for(auto ime:imeMethods){
        delete ime.method;
    }
    imeMethods.clear();
}

/* Unbind the served view BEFORE deleting the singleton: bindServedView armed
 * mServedDetach on the served view, and ~App tears windows down AFTER
 * shutDown (app.cc deletes WindowManager later) — the detach cascade would
 * otherwise fire the listener into freed IMM memory (valgrind 11-14: invalid
 * read at :953 / write at :954). Removing the listener first makes the later
 * cascade a no-op on a dead singleton. */
void InputMethodManager::shutDown(){
    if(mInst == nullptr) return;
    mInst->bindServedView(nullptr);
    delete mInst;
}

namespace {
/* English-engine method whose LETTER layout comes from the IME registration
   (registeMethod's layout argument) instead of the built-in qwerty. The base
   InputMethod::getKeyboardLayout pins TYPE_CLASS_TEXT to the system qwerty,
   which would override the registered layout on every field focus
   (setInputType) and on the 123->ABC return (IMEWindow::setKeyboardMode
   Letters); returning 0 defers both to activeTextLayout(), which resolves
   the method's registered layout. The number/phone/datetime classes keep
   the base behavior (0 keeps the framework symbol page). Everything else
   is text under the CURRENT subtype (AOSP KeyboardLayoutSet: any class but
   number/phone/datetime is a text mode) — including malformed
   variation-only types whose class bits are 0 (e.g. an editor declaring
   TYPE_TEXT_VARIATION_EMAIL_ADDRESS without TYPE_CLASS_TEXT), which must
   NOT leak into the base default's English qwerty and poison
   mActiveKbdLayout while im still points at the country method. Country
   layouts (qwertz/azerty/...) reuse the English prediction engine
   unchanged through this class. */
class RegisteredLayoutMethod : public EnglishInputMethod {
public:
    int getKeyboardLayout(int inputType) const override {
        switch (inputType & InputType::TYPE_MASK_CLASS) {
        case InputType::TYPE_CLASS_NUMBER:
        case InputType::TYPE_CLASS_PHONE:
        case InputType::TYPE_CLASS_DATETIME:
            return EnglishInputMethod::getKeyboardLayout(inputType);
        default:
            return 0;   // the registered ImMethod layout is authoritative
        }
    }
};

/* Instantiate a catalog entry's engine (word list per the dictFile hint;
 * the file being absent keeps the engine's built-in baseline). */
static InputMethod* catalogInstantiate(const ImCatalogEntry& e) {
    InputMethod* m = nullptr;
    switch (e.engine) {
    case ImEngine::English:      m = new EnglishInputMethod(); break;
    case ImEngine::Korean:       m = new KoreanInputMethod(); break;
    case ImEngine::JapaneseKana:m = new JapaneseKanaInputMethod(); break;
    case ImEngine::JapaneseRomaji: m = new JapaneseRomajiInputMethod(); break;
    case ImEngine::Pinyin:
        m = new GooglePinyin();
        m->loadDicts("dict_pinyin.dat", "userdict.dat");
        return m;
    case ImEngine::Layout:
    default:                     m = new RegisteredLayoutMethod(); break;
    }
    if (e.dictFile[0] != '\0')
        m->loadDicts(App::getInstance().getDataPath() + e.dictFile, "");
    return m;
}

} // namespace

InputMethodManager& InputMethodManager::getInstance(){
    if(mInst == nullptr){
        mInst = new InputMethodManager();
        // The device KeyCharacterMap is no longer loaded here — it is per-device
        // now (InputDevice loads its .kcm; KeyEvent resolves via its deviceId).
    }
    if(mInst->imeMethods.size() == 0){
        /* Lazy registration: boot wires ONLY the catalog's defaultOn entries
         * (English + pinyin); the other forty-odd keyboards are catalog DATA
         * with no instance until the languages enabler registers them on
         * demand (ensureMethodRegistered). The persisted enabled snapshot
         * (loadEnabledMethods right below) is authoritative on repeat runs:
         * every ":1" name is ensured, every ":0"/unknown stays unmade. */
        for (const auto& e : kImCatalog)
            if (e.defaultOn)
                mInst->ensureMethodRegistered(e.name);
        mInst->loadEnabledMethods();
        // Default the active method to the first registered one so the
        // composition controller always has an engine before any explicit
        // setInputMethod() (otherwise onChar() no-ops on mIm==null).
        mInst->im = mInst->imeMethods.begin()->method;
        // Apply the persisted enabled set, or seed it on first run — the
        // catalog/enabled two-tier (AOSP's implicit subtype selection).
        mInst->loadEnabledMethods();
    }
    return *mInst;
}

InputMethodManager* InputMethodManager::peekInstance(){
    return mInst;
}

void InputMethodManager::viewClicked(View*view){
    bindServedView(view);   // tapping an editor serves it (AOSP viewClicked -> checkFocus)
}

void InputMethodManager::focusIn(View*view){
    bindServedView(view);   // AOSP focusIn: the focused view becomes the served view
    refreshImeAction();
    /* Cross-window editor switch (AOSP InputMethodManagerService keeps the
     * IME serving the newly focused editor): the previous window's
     * focusOut hid the IME window; when a FOCUSED text editor takes over
     * as the buddy, show it again — without this, tapping another window's
     * editor left the keyboard stuck hidden (focusOut hides
     * unconditionally, focusIn used to only swap the buddy).
     * Same gates as every other show path: --no-ime suppression holds
     * (mSuppressed, review 1004) and a hidden IME window means no keyboard
     * was ever inflated. */
    if(imeWindow && !mSuppressed && imeWindow->getVisibility() != View::GONE
            && view && view->hasFocus() && view->onCheckIsTextEditor()){
        imeWindow->setVisibility(View::VISIBLE);
    }
    LOGD("imeWindow=%d buddy=%p %d",imeWindow,view,view->getId());
}

void InputMethodManager::focusOut(View*view){
    // AOSP focusOut: only mNextServedView is nulled (and only when it IS this
    // view); the in-process model has no deferred startInput, so the served
    // view lapses here when it matches.
    if (mServedView == view) {
        // The lapsed view keeps its detach listener armed unless we take it
        // off here: bindServedView removes from the CURRENT mServedView only,
        // so a focus-lapse that only nulls the pointer strands one copy on
        // the outgoing view (+133/h OnAttachStateChangeListener creep,
        // 11-05 ledger: bindServedView add 68 / rm 15).
        view->removeOnAttachStateChangeListener(mServedDetach);
        mServedView = nullptr;
    }
    // setVisibility(INVISIBLE) -> onVisibilityChanged -> WindowManager::hideWindow
    // repaints the uncovered area.
    if(imeWindow){
        imeWindow->setVisibility(View::INVISIBLE);
    }
    LOGD("view=%p %d",view,view?view->getId():-1);
}

void InputMethodManager::showIme(){
    LOGD("imeWindow=%p",imeWindow);
    if(imeWindow)imeWindow->setVisibility(View::VISIBLE);
}

void InputMethodManager::sendKeyEvent(KeyEvent&k){
    if(imeWindow)
        if(View*const target = imeWindow->commitTarget())
            target->onKeyDown(k.getKeyCode(),k);
    LOGD("%s",KeyEvent::keyCodeToString(k.getKeyCode()).c_str());
}

void InputMethodManager::ensureIMEWindow(){
    if(mInst->imeWindow != nullptr) return;
    // The 300 is a PROVISIONAL height only: the window is created INVISIBLE and
    // the first applyKeyboard's fitIMEWindow() resizes it to the measured
    // content before it can ever be shown. The container layout comes from the
    // active method (getIMEWindowLayout: 0 = the built-in pinyin chrome).
    const int layout = mInst->im ? mInst->im->getIMEWindowLayout() : 0;
    mInst->imeWindow = new IMEWindow(-1,300,layout);
    mInst->mIMEWindowLayout = layout ? layout : cdroid::R::layout::ime_pinyin_keyboard;
    positionIMEWindow();
    LOGD("IMEWindow created: height=%d",mInst->imeWindow->getHeight());
}

void InputMethodManager::positionIMEWindow(){
    // Dock the keyboard to the bottom of the screen. The close button hides the
    // window by setPos()-ing it off-screen, so every (re)show must move it back,
    // otherwise setVisibility(VISIBLE) alone leaves it parked below the screen.
    if(imeWindow == nullptr) return;
    Point dspSize;
    Display& dp = WindowManager::getInstance().getDefaultDisplay();
    dp.getRealSize(dspSize);   /* rotation-aware (Display derives at read time) */
    const int screenHeight = dspSize.y;
    imeWindow->setPos(0,screenHeight-imeWindow->getHeight());
}

void InputMethodManager::fitIMEWindow(){
    if(imeWindow==nullptr) return;
    // Content root = the inflated IME layout (the IMEWindow ctor's addView(vg)).
    View* content = imeWindow->getChildAt(0);
    if(content==nullptr) return;
    Point dspSize;
    Display& dp = WindowManager::getInstance().getDefaultDisplay();
    dp.getRealSize(dspSize);   /* rotation-aware (Display derives at read time) */
    const int screenW = dspSize.x;
    const int screenH = dspSize.y;
    // Wrap-measure the content: the candidate strip is wrap_content and the
    // KeyboardView reports the installed keyboard's natural height, so this is
    // the exact height the IME needs (the keyboard layout itself is the height
    // declaration). Clamped to the screen.
    content->measure(MeasureSpec::makeMeasureSpec(screenW,MeasureSpec::EXACTLY),
                     MeasureSpec::makeMeasureSpec(0,MeasureSpec::UNSPECIFIED));
    const int contentH = std::min(content->getMeasuredHeight(),screenH);
    LOGD("fitIMEWindow: measured=%d screenW=%d win=%dx%d content=%dx%d",
         content->getMeasuredHeight(),screenW,imeWindow->getWidth(),imeWindow->getHeight(),
         content->getWidth(),content->getHeight());
    const bool sizeChanged = (screenW!=imeWindow->getWidth())||(contentH!=imeWindow->getHeight());
    const bool wasVisible = imeWindow->getVisibility()==View::VISIBLE;
    imeWindow->resize(screenW,contentH);
    positionIMEWindow();
    if(wasVisible && sizeChanged){
        // The IME's top edge moved under a live keyboard: re-run the ADJUST_RESIZE
        // pair so app windows shrink to the NEW ime top (hidden restores the full
        // frames and clears the backups, shown re-shrinks — see onSoftInputShown).
        WindowManager& wms = WindowManager::getInstance();
        wms.onSoftInputHidden(imeWindow);
        wms.onSoftInputShown(imeWindow);
    }
}

void InputMethodManager::setInputType(int inputType){
    LOGD("setInputType type=%d (prev=%d)",inputType,mInputType);
    // --no-ime: not even the (invisible) keyboard window may be created —
    // an IME window in the stack displaces the app as the active window and
    // every a11y snapshot collapses onto the 3-node keyboard tree.
    if (mSuppressed) return;
    ensureIMEWindow(); // the window must exist before we can show/hide or switch keyboards
    if(mInputType==inputType)
        return;
    mInputType = inputType;
    if(inputType==InputType::TYPE_NULL){
        if(imeWindow)imeWindow->setVisibility(View::INVISIBLE);
        return;
    }
    // A new editor resets the 123/ABC toggle -- always start in the layout the
    // inputType asks for, never inherit a stale symbol-mode layout. (State-
    // only write: the layout below is inputType-driven, so setKeyboardMode —
    // the key-driven writer — is not used here.)
    if(imeWindow) imeWindow->mKeyboardMode = IMEWindow::KeyboardMode::Letters;
    // Decode the inputType class and pick a matching soft-keyboard layout, plus
    // whether keys commit straight to the editor (numeric/phone/datetime, no
    // composition). The active InputMethod is asked FIRST for a custom layout
    // for THIS inputType (getKeyboardLayout(int) -- it may vary by class AND
    // variation, e.g. password); 0 -> built-in default. This is the
    // customization hook: a product subclass overrides getKeyboardLayout to ship
    // its own keyboards. Android's full design routes this through EditorInfo +
    // onCreateInputConnection; this is the in-process equivalent (path A).
    const int cls = inputType & InputType::TYPE_MASK_CLASS;
    if(im==nullptr && !imeMethods.empty()) im = imeMethods.begin()->method;
    const int custom = im ? im->getKeyboardLayout(inputType) : 0;
    int layout;
    bool directCommit = false;
    switch(cls){
    case InputType::TYPE_CLASS_NUMBER:
    case InputType::TYPE_CLASS_PHONE:
    case InputType::TYPE_CLASS_DATETIME:
        // A product-supplied layout (getKeyboardLayout) wins; otherwise the
        // standard keyboard's symbol page (the "123" page: digits +
        // punctuation, ABC switches back) — AOSP ships no dedicated numeric
        // IME layout in the framework. Layout 0 parses zero keys, which was
        // the "no buttons on the numeric keyboard" bug.
        if(custom) layout = custom;
        else {
            layout = cdroid::internal::R::xml::symbols;
            if(imeWindow) imeWindow->mKeyboardMode = IMEWindow::KeyboardMode::Symbols;   // keep 123/ABC consistent
        }
        directCommit = true; break;
    default:
        // TYPE_CLASS_TEXT (and anything else): the method's custom layout, else
        // its registered layout, else qwerty.
        layout = custom ? custom : activeTextLayout();
        directCommit = false;
        // Ensure the composition controller has an engine (see the null-guard
        // above); without it onChar() bails and text keys never reach the editor.
        if(imeWindow) imeWindow->setActiveMethod(im);
        break;
    }
    mActiveKbdLayout = layout;
    applyKeyboard(layout);
    imeWindow->setDirectCommit(directCommit);
    // Note: switching the keyboard layout is independent of the commit target
    // (commitTarget() derives from IMM's served view / the extract mirror, so
    // a focused editor survives its input type changing).
}

void InputMethodManager::applyKeyboard(int xmlLayoutResId){
    if(imeWindow==nullptr) return;
    // AOSP sizes a Keyboard from the display metrics (the %p base). CDROID's
    // Keyboard ctor takes that width explicitly; imeWindow->getWidth() can be 0
    // or stale before the window is laid out, which parses every %p gap/width
    // to 0 and the keys then render flush with no gaps (resize() only reflows
    // widths on overflow, never gaps). Use the screen width so the geometry is
    // stable across every (re)show.
    Point dspSize;
    Display& dp = WindowManager::getInstance().getDefaultDisplay();
    dp.getRealSize(dspSize);   /* rotation-aware (Display derives at read time) */
    const int screenW = dspSize.x;
    // AOSP Keyboard resolves height fractions (%p) against the ctor's height
    // param (Keyboard.java fills it from the display metrics). The old magic
    // 240 was hand-tuned so 21%p rows fit the old fixed-height window; the
    // base is now the real display height and the stock layouts use absolute
    // dimens (the AOSP convention), so a height-%p written against AOSP
    // semantics behaves identically here.
    const int screenH = dspSize.y;
    Keyboard*kbd = new Keyboard(imeWindow->getContext(), xmlLayoutResId, screenW, screenH);
    if(imeWindow->kbdView == nullptr){ // degraded chrome (no @id/keyboardview)
        delete kbd;
        return;
    }
    imeWindow->kbdView->setKeyboard(kbd);
    // A product's InputMethod may supply a custom long-press popup container
    // (getKeyboardLayout(POPUP)); apply it as the KeyboardView's popup layout so
    // the accent mini-keyboard window is customizable. 0 -> keep the
    // popupLayout declared in the IME layout (keyboard_popup_keyboard.xml).
    if(im){
        const int popup = im->getKeyboardLayout(InputMethod::POPUP);
        if(popup != 0) imeWindow->kbdView->setPopupLayout(popup);
    }
    // AOSP keyboards relabel the enter key after the focused editor's ime action.
    refreshImeAction();
    // Adaptive sizing: the window follows the installed keyboard's natural
    // height (the old fixed 300 needed the keyboard tuned to fit INSIDE it).
    fitIMEWindow();
    LOGD("applyKeyboard layout=0x%08x w=%d %p %d keys",xmlLayoutResId,screenW,kbd,kbd->getKeys().size());
}

void InputMethodManager::refreshImeAction(){
    if(imeWindow==nullptr || imeWindow->kbdView==nullptr) return;
    TextView* tv = dynamic_cast<TextView*>(imeWindow->commitTarget());
    imeWindow->kbdView->setImeAction(
            tv ? (tv->getImeOptions() & EditorInfo::IME_MASK_ACTION) : 0);
}

int InputMethodManager::activeTextLayout() const {
    // The method's custom layout for the field is resolved by the caller (via
    // getKeyboardLayout(inputType)); here we only fall back to the method's
    // registered ImMethod layout, then the first registered, then qwerty.
    if(im){
        for(const auto&mthd:imeMethods){ if(mthd.method==im) return mthd.layout; }
    }
    if(!imeMethods.empty()) return imeMethods.begin()->layout;
    return cdroid::internal::R::xml::qwerty;
}

void InputMethodManager::toggleKeyboardMode(){
    if(imeWindow==nullptr) return;
    /* MODE_CHANGE = "home / to the symbols page": Letters -> the first
     * symbols page; either symbols page -> back to letters (state machine
     * and layouts live in IMEWindow::setKeyboardMode, the single writer). */
    imeWindow->setKeyboardMode(imeWindow->mKeyboardMode == IMEWindow::KeyboardMode::Letters
            ? IMEWindow::KeyboardMode::Symbols : IMEWindow::KeyboardMode::Letters);
    LOGD("toggleKeyboardMode -> %s",
         imeWindow->mKeyboardMode==IMEWindow::KeyboardMode::Letters ? "letters"
       : imeWindow->mKeyboardMode==IMEWindow::KeyboardMode::Symbols ? "symbols"
       : "symbolsShifted");
}

int InputMethodManager::setInputMethod(const std::string&name){
    InputMethod*im = getInputMethod(name);
    LOGE_IF(im==nullptr,"Inputmethod \"%s\" not found!",name.c_str());
    if(im) return setInputMethod(im,name);
    return -1;
}

/* The ONE authority for mServedView: every serve path funnels here. Binds
 * the view and arms a detach listener on it, so a served editor that dies
 * (dialog dismiss, fragment teardown) unbinds itself — no second stored
 * pointer anywhere else to forget. Same-view rebind is a no-op (taps and
 * focus churn must not detach/re-attach the listener). */
void InputMethodManager::bindServedView(View* view){
    if (view == mServedView) return;
    if (mServedView != nullptr)
        mServedView->removeOnAttachStateChangeListener(mServedDetach);
    mServedView = view;
    /* Weak-watch the served view's alive flag: a direct tree/window
     * destruction skips close()'s detach cascade and thus never fires
     * mServedDetach — servedView() refuses the pointer once the flag
     * flips in ~View (crash #13). */
    mServedAlive = view ? view->getAliveFlag() : std::weak_ptr<bool>();
    if (view != nullptr) {
        mServedDetach.onViewAttachedToWindow = [](View&){};
        mServedDetach.onViewDetachedFromWindow = [this](View& v){
            /* The served editor is going away: unbind (AOSP: the served view
             * lapses when it detaches — the listener IS the guard, fired only
             * for the bound view, so a transient popup's subtree detaching
             * cannot clear an unrelated editor target). Detach is not destroy:
             * recycled/cached views detach and later re-attach, so the
             * listener must remove ITSELF from the view (the detach dispatch
             * iterates a snapshot — self-removal is safe) or every
             * detach/re-serve cycle of the same view strands one copy on it
             * (+133/h OnAttachStateChangeListener creep, 11-05 test-machine
             * census). */
            v.removeOnAttachStateChangeListener(mServedDetach);
            mServedView = nullptr;
        };
        view->addOnAttachStateChangeListener(mServedDetach);
    }
}

void InputMethodManager::onViewDetachedFromWindow(View*){
    /* Retired: served-view unbinding is the detach listener armed by
     * bindServedView (one lifecycle action, one authority). The hook stays
     * for the View-dispatch seam (view.cc calls it for every detaching view)
     * and any future AOSP-parity state. */
    LOGV("%s", __func__);
}


int InputMethodManager::setInputMethod(InputMethod*method,const std::string&name){
    // The chrome is fixed at window creation: switching to a method with a
    // DIFFERENT container layout rebuilds the IME window (close is an async
    // delete; ~IMEWindow keeps the IMM pointer pointing at the replacement).
    const int chrome = method ? method->getIMEWindowLayout() : 0;
    const int resolvedChrome = chrome ? chrome : cdroid::R::layout::ime_pinyin_keyboard;
    if(imeWindow && resolvedChrome != mIMEWindowLayout){
        imeWindow->close();
        imeWindow = nullptr;
    }
    im = method;
    /* The IME chrome strings (picker "More", add-language title/buttons)
       follow the new method's locale — AOSP subtype-locale semantics. */
    updateImeStrings();
    if(imeWindow == nullptr) ensureIMEWindow(); // rebuilt with the new chrome
    // The controller keeps its own pointer to the active engine; update it on
    // every method switch (and reset any half-composed pinyin).
    if(imeWindow) imeWindow->setActiveMethod(method);
    // The keyboard layout is a UI concern owned by the registered ImMethod, not
    // by the InputMethod engine (the base engine has no layout of its own); look
    // it up by the method name here.
    int layout = 0;
    for(const auto&mthd:imeMethods){
        if(mthd.name==name){ layout = mthd.layout; break; }
    }
    // Switching to a named text method always leaves direct-commit off -- the
    // engine drives composition/candidates.
    if(imeWindow) imeWindow->setDirectCommit(false);
    /* Keep the layout cache in sync with the switch: showSoftInput's extract
       re-install re-applies mActiveKbdLayout, so a stale cache (only
       setInputType wrote it) reverted the just-installed method layout on the
       next hide-and-reshow. Invisible while every method registered qwerty;
       country layouts exposed it. */
    if(layout) mActiveKbdLayout = layout;
    applyKeyboard(layout);
    LOGD("inputmethod '%s':%p keyboardlayout:0x%08x",name.c_str(),im,layout);
    return 0;
}

bool InputMethodManager::isActive(View*v){
    // AOSP InputMethodManager.isActive(view) = hasServedByInputMethodLocked(view)
    // && mCurrentEditorInfo != null: the view is the one the IMM is serving.
    // In-process mapping: the served view (tracked on focus, AOSP
    // focusIn/startInput).
    return v != nullptr && mServedView == v;
}

void InputMethodManager::showSoftInput(View*v,int /*flags*/){
    // Agent/test runs never want the on-screen keyboard: it covers half the
    // screen (and, through the window stack, every a11y snapshot) while text
    // entry rides ACTION_SET_TEXT. --no-ime silences the whole request.
    if (mSuppressed) {
        LOGD("showSoftInput suppressed (--no-ime)");
        return;
    }
    /* AOSP parity: showing an already-visible IME for its served editor is a
     * visual no-op (IMMS just re-delivers the show request to a method that
     * is already shown). Short-circuit: a finished tap on a focused editor
     * while the keyboard is up is pure caret positioning — re-running the
     * show path would re-mirror the extract bar and re-install the keyboard
     * (shift/symbol-page churn). The hidden case (INVISIBLE from the close
     * button or focusOut) falls through to the full reopen below. */
    if (imeWindow != nullptr && mServedView == v
            && imeWindow->getVisibility() == View::VISIBLE) {
        return;
    }
    // Android: request the IME to show for this view. In the in-process model
    // that is: designate v as the commit target and make the keyboard visible.
    // Never silently no-op: ensure the keyboard window exists first (it used to
    // be created lazily only inside setInputType, so a TYPE_NULL/untyped editor
    // would leave it null and the keyboard would never appear).
    ensureIMEWindow();
    if(imeWindow == nullptr) return; // only if creation failed
    if(imeWindow->kbdView == nullptr) return; // degraded chrome: nothing to show
    bindServedView(v);   // showing for a view serves it
    /* imeHintLocales (AOSP hint semantics - TextView.java:10091 routes the
     * same list to the IME via EditorInfo.hintLocales): a served editor
     * hinting a locale switches to a registered method that DECLARES it
     * (language-level granularity); no declared match leaves the user's
     * current method untouched. A hint, never a force. */
    if (TextView* tvHint = dynamic_cast<TextView*>(v)) {
        const LocaleList hints = tvHint->getImeHintLocales();
        if (!hints.isEmpty()) {
            /* Language-level, case-insensitive (BCP tags are): a token's
             * language segment is the part before the first '_'/'-' - "zh_CN"
             * and "ZH-CN" both declare "zh", matching a "zh" hint. Exact-token
             * comparison would strand every region-tagged declaration. */
            const std::string lang = hints.get(0).getLanguage();   // ISO-639, lower-case
            for (const auto& mthd : imeMethods) {
                /* A disabled method sits outside the user's active subset —
                 * a locale hint must not switch into it. Language-level,
                 * case-insensitive token match (declaresLanguage). */
                if (!mthd.enabled || !declaresLanguage(mthd, lang)) continue;
                setInputMethod(mthd.name);
                break;
            }
        }
    }
    /* AOSP InputMethodService.onEvaluateFullscreenMode: a soft-keyboard-only
     * device in landscape OR on a narrow screen (<~500dp) takes the
     * fullscreen EXTRACT UI — the IME covers the screen with a mirror editor
     * on top, so text entry never depends on the host dialog's placement
     * (the SSD2351 dialog-over-keyboard overlap) and the user always sees
     * what they type. The swap re-points kbdView into the extract chrome, so
     * the keyboard must be re-installed afterwards. */
    TextView* tv = dynamic_cast<TextView*>(v);
    if(tv != nullptr && evaluateFullscreenExtract()){
        imeWindow->setExtract(tv, true);
        if(mActiveKbdLayout != 0) applyKeyboard(mActiveKbdLayout);
        /* NOT forced fullscreen: the extract chrome mirrors the normal IME's
         * proven sizing (wrap_content children, fitIMEWindow wraps the
         * window). A MATCH_PARENT child height under the wrap measure chain
         * produced degenerate fills that crashed the board's cairo blitter
         * (core: _fill_xrgb32_lerp_opaque_spans). The mirror+keyboard still
         * cover the field area; full-cover rides the P1 frame work. */
    }
    positionIMEWindow();             // undo any off-screen hide from the close button
    imeWindow->setVisibility(View::VISIBLE);
    imeWindow->requestLayout(); // make sure the freshly-shown subtree is measured/laid out
    LOGD("showSoftInput view=%p type=%d imeWindow=%p extract=%d",v,mInputType,imeWindow,
         (int)imeWindow->mExtracting);
}

bool InputMethodManager::evaluateFullscreenExtract(){
    /* Editor-driven, never environment-guessed: fullscreen extract only
     * ever happens when the served editor opts in. AOSP's automatic gating
     * (InputMethodService.onEvaluateFullscreenMode: landscape-only, the
     * editor's IME_FLAG_NO_FULLSCREEN veto first; LatinIME
     * Settings.readUseFullscreenMode -> config_use_fullscreen_mode:
     * values-land=true but values-sw430dp/sw600dp/sw768dp=false - phones
     * only) guesses from the DEVICE form factor, and CDROID's port of that
     * guess (landscape => extract) force-extracted every large landscape
     * screen (a 1280x720 desktop X11 window) where the field is perfectly
     * visible above a docked keyboard. Worse, the extract chrome carried no
     * candidate strip, so setExtract parked the composition controller and
     * every conversion engine (pinyin/korean) silently degraded to literal
     * input with no candidates. AOSP declares no editor OPT-IN direction
     * (only the vetoes IME_FLAG_NO_FULLSCREEN / IME_FLAG_NO_EXTRACT_UI), so
     * with the decision handed to the editor there is nothing to read:
     * extract never triggers. The docked chrome plus ADJUST_RESIZE
     * (WindowManager::onSoftInputShown shrinks the app above the IME) is
     * the single visibility path and keeps the candidate strip alive on
     * every screen. The extract machinery (setExtract, ime_extract_keyboard)
     * stays parked until a phone-form product asks for it - then rebuild
     * with BOTH the AOSP form-factor gates AND the candidate strip that
     * now ships in ime_extract_keyboard.xml. */
    return false;
}

void InputMethodManager::hideSoftInputFromView(View*v,int /*flags*/){
    // Hide the keyboard only when it is currently serving v (matching
    // Android's "from this view" semantics; extract mode serves the MIRROR,
    // so a hide from the source editor still swaps the chrome back first).
    // setVisibility(INVISIBLE) -> onVisibilityChanged -> WindowManager::hideWindow
    // repaints the uncovered area.
    if(imeWindow && isActive(v)){
        imeWindow->setExtract(nullptr, false);   // copy text back, dock the chrome
        /* AOSP hides finalize composing: the region's text stays as normal
         * text, the underline and the engine workspace go. */
        if (imeWindow->mController) imeWindow->mController->reset();
        imeWindow->setVisibility(View::INVISIBLE);
    } else if(imeWindow && imeWindow->mExtracting){
        /* Zombie-extract dock: the served editor already moved on (dialog
         * closed, focus changed) so the swap-back above was skipped - dock
         * the chrome anyway, or the next setExtract(true) finds mExtracting
         * still set and keeps this session's mirror/source forever.
         * commitExtract inside is a no-op (the source is null). */
        imeWindow->setExtract(nullptr, false);
    }
    LOGD("hideSoftInputFromView view=%p",v);
}

void InputMethodManager::hideSoftInputFromWindow(View*v,int flags){
    // CDROID has no IBinder window token; key the hide by the view instead.
    hideSoftInputFromView(v,flags);
}

void InputMethodManager::restartInput(View*v){
    // Android: notify the IME that the editor's content/type changed so it
    // re-queries the editor through its InputConnection. CDROID's in-process IME
    // caches no editor text or composing state (it commits keystrokes directly),
    // so there is nothing to re-push here: the keyboard layout is driven by
    // setInputType(), which TextView pushes explicitly when the type changes or
    // when an editor is shown. Intentional no-op, kept so call sites read like
    // Android.
    LOGV("restartInput view=%p (in-process IME: no-op)",v);
}

void InputMethodManager::updateSelection(View* /*v*/,int /*selStart*/,int /*selEnd*/,
                                          int /*candidatesStart*/,int /*candidatesEnd*/){
    // In-process IME: selection and composing state are not tracked here. The
    // composing buffer lives inside IMEWindow (independent of the editor's
    // Selection spans), and committed text flows directly into the buddy view.
    // Intentional no-op, kept as a real call so TextView/Editor read like Android.
}

}
