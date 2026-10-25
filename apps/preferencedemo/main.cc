/*********************************************************************************
 * Android-Settings-style demo for the androidx.preference port.
 *
 * One PreferenceFragment (SettingsFragment) serves every screen: the root
 * hierarchy comes from assets/xml/settings_root.xml, each entry navigates to
 * a nested screen via OnPreferenceStartScreenCallback (FragmentTransaction
 * replace + back stack, window title follows the screen). Covers switch/
 * checkbox groups, dependency disabling, dialog preferences (EditText/List/
 * MultiSelect), the expand button, and a confirm dialog on "Factory reset".
 *
 * Run with DISPLAY pointing at an X server (export DISPLAY="localhost:13.0").
 *********************************************************************************/
#include "settingsfragment.h"
#include <R.h>
#include <core/activityfactory.h>
#include <app/uiautomation.h>
#include <fragment/fragmentactivity.h>
#include <fragment/fragmentmanager.h>
#include <fragment/fragmenttransaction.h>
#include <widget/internal_R.h>
#include <widget/toast.h>
#include <content/configuration.h>
#include <content/Locale.h>
#include <core/timezone.h>
#include <core/handler.h>
#include <core/app.h>
#include <preference/preferencemanager.h>
#include <functional>
#include <cstdlib>
#include <porting/cdlog.h>

using namespace cdroid;  // the app code uses bare framework names

using cdroid::PreferenceFragment;
using cdroid::PreferenceScreen;
using cdroid::FragmentActivity;

class SettingsActivity : public FragmentActivity, public cdroid::OnPreferenceStartScreenCallback {
public:
    SettingsActivity() : FragmentActivity(0, 0, -1, -1) {
        // Framework theme carries the whole palette (text appearances,
        // ripples, window background); the opaque backdrops below only
        // guarantee no desktop leak from the transparent window surface.
        setTheme((getenv("PREFDEMO_DARK") != nullptr)
                ? (int)internal::R::style::Theme_Material
                : (int)internal::R::style::Theme_Material_Light);
    }

    bool onPreferenceStartScreen(PreferenceFragment& /*caller*/,
            PreferenceScreen& pref) override {
        navigateTo(pref.getKey(), pref.getTitle());
        return true;
    }

    /** Route a second-level screen by orientation: portrait pushes it onto
     *  the back stack (Back pops), landscape swaps the detail pane in place
     *  (two-pane has no back navigation). */
    void navigateTo(const std::string& key, const std::string& title) {
        if (mLandscape) showDetail(key);
        else openScreen(key, title);
    }

    /** Portrait: push the second-level screen; Back pops it (onBackPressed). */
    void openScreen(const std::string& key, const std::string& /*title*/) {
        // Track the on-screen root in the activity's own intent: recreate()
        // (e.g. a locale switch) redelivers this intent, so the relaunched
        // instance resumes on the screen the user was watching instead of
        // the root (AOSP would carry this in savedInstanceState; the intent
        // is the equivalent seam here).
        Intent self = getIntent();
        self.putExtra(PreferenceFragment::ARG_PREFERENCE_ROOT, key);
        setIntent(self);
        auto* fragment = newFragmentForKey(key);
        auto* tx = getSupportFragmentManager()->beginTransaction();
        // Default motion is the fragment Transitions set in onCreatePreferences
        // (SEC Priority 1). PREFDEMO_ANIM=1 opts this transaction back into the
        // legacy custom slides (SEC Priority 2, kept for comparison/regression).
        if (getenv("PREFDEMO_ANIM") != nullptr) {
            tx->setCustomAnimations((int)preferencedemo::R::anim::slide_in_right,
                                    (int)preferencedemo::R::anim::slide_out_left,
                                    (int)preferencedemo::R::anim::slide_in_left,
                                    (int)preferencedemo::R::anim::slide_out_right);
        }
        tx->replace((int)preferencedemo::R::id::prefdemo_single, fragment)
           .addToBackStack(key)
           .commit();
    }

    /** Landscape: swap the right pane to the selected second-level screen. */
    void showDetail(const std::string& key) {
        getSupportFragmentManager()->beginTransaction()
            ->replace((int)preferencedemo::R::id::prefdemo_detail, newFragmentForKey(key))
            .commit();
    }

    static SettingsFragment* newFragmentForKey(const std::string& key) {
        auto* fragment = new SettingsFragment();
        auto* args = new cdroid::Bundle();
        args->putString(PreferenceFragment::ARG_PREFERENCE_ROOT, key);
        fragment->setArguments(args);
        return fragment;
    }

protected:
    void onCreate(cdroid::Bundle* savedInstanceState) override {
        FragmentActivity::onCreate(savedInstanceState);
        mLandscape = getContext()->getResources().getConfiguration().orientation
                == cdroid::Configuration::ORIENTATION_LANDSCAPE;
        // Activity content comes from R::layout::prefdemo_main: layout/ is a
        // single slot, the layout-land/ twin is master + detail (two-pane).
        // The window surface is transparent: back the slots with an opaque
        // color too, so pane swaps never leak the desktop.
        auto* host = dynamic_cast<cdroid::ViewGroup*>(findViewById(getFragmentContainerId()));
        if (host == nullptr) {
            LOGW("no fragment container to host prefdemo_main");
            return;
        }
        cdroid::LayoutInflater::from(getContext())->inflate(
                (int)preferencedemo::R::layout::prefdemo_main, host, true);
        // [window-bg-experiment] manual pane backdrop disabled — the Window paints
        // the themed windowBackground now:
        // main->setBackgroundColor(themeColor(*getContext(),
        //         (int)internal::R::attr::colorBackground, 0xFFF8F9FA));
        // Optional argv[1]: start directly at a nested screen (smoke-testing
        // every second-level page without touch input), e.g.
        //   ./preferencedemo screen_network
        std::string initialRoot;
        // recreate() redelivers this activity's intent — including the
        // on-screen root openScreen() stashed there — so the relaunched
        // instance resumes mid-app instead of at the root screen.
        if (getIntent().hasExtra(PreferenceFragment::ARG_PREFERENCE_ROOT))
            initialRoot = getIntent().getStringExtra(PreferenceFragment::ARG_PREFERENCE_ROOT);
        if (mLaunchArg != nullptr) initialRoot = mLaunchArg;
        if (!initialRoot.empty()) {
            // Same stamp openScreen() makes, for argv/direct launches: the
            // intent must carry the start screen BEFORE the first recreate.
            Intent self = getIntent();
            self.putExtra(PreferenceFragment::ARG_PREFERENCE_ROOT, initialRoot);
            setIntent(self);
        }
        if (mLandscape) {
            // Two-pane: master carries the top-level list, detail starts at
            // the given (or first) top-level entry's screen.
            auto* tx = getSupportFragmentManager()->beginTransaction();
            tx->replace((int)preferencedemo::R::id::prefdemo_master, new SettingsFragment());
            tx->replace((int)preferencedemo::R::id::prefdemo_detail,
                    newFragmentForKey(initialRoot.empty() ? "screen_network" : initialRoot));
            tx->commit();
        } else {
            // Launch/recreate with a start screen: base the stack on the ROOT
            // screen, then push the target — Back then returns to the root
            // exactly like interactive navigation (a single-fragment stack
            // stranded Back: after a locale-switch recreate there was nothing
            // under the resumed screen to pop to).
            auto* tx = getSupportFragmentManager()->beginTransaction();
            tx->replace((int)preferencedemo::R::id::prefdemo_single, new SettingsFragment());
            tx->commit();
            if (!initialRoot.empty()) {
                openScreen(initialRoot, "");
            }
        }
    }

private:
    const char* mLaunchArg = nullptr;
    bool mLandscape = false;   // set in onCreate from the resource config

public:
    void setLaunchRoot(const char* key) { mLaunchArg = key; }

    /** Pop the current second-level screen back to its parent. */
    void goBack() {
        getSupportFragmentManager()->popBackStackImmediate();
    }

protected:
    void onBackPressed() override {
        // The back stack pops the nested-screen fragment; its own header bar
        // shows the parent title again. At the root screen BACK is swallowed:
        // the main window is the app's face and must not close on it (leaving
        // the app is the window-manager close's job). PREFDEMO_AUTOCYCLE pops
        // sub-screens through this same path and exits via App::exit(0).
        getSupportFragmentManager()->popBackStackImmediate();
    }
};

/* Registered in the ActivityFactory so Window::recreate() can relaunch the
   settings window (a locale switch recreates every non-configChanges window;
   an unregistered activity name left recreate a no-op — "cannot relaunch" —
   and the UI kept its old-language strings forever). The macro lives in
   namespace cdroid; unqualified lookup finds the global class. */
namespace cdroid {
REGISTER_ACTIVITY(SettingsActivity);
}

void SettingsFragment::requestGoBack() {
    auto* host = dynamic_cast<SettingsActivity*>(getActivity());
    if (host != nullptr) host->goBack();
}

bool SettingsFragment::onPreferenceTreeClick(Preference& preference) {
    // Bluetooth device rows (AOSP DeviceListPreferenceFragment's branch).
    if (mDeviceList != nullptr && mDeviceList->onPreferenceClick(&preference)) {
        return true;
    }
    if (screenXmlFor(preference.getKey()) != 0) {
        auto* host = dynamic_cast<SettingsActivity*>(getActivity());
        if (host != nullptr) {
            host->navigateTo(preference.getKey(), preference.getTitle());
            return true;
        }
    }
    return handleTreeClick(preference);
}

int main(int argc, const char* argv[]) {
    cdroid::App app(argc, argv);

    // Orientation -> resource config: PREFDEMO_ORIENTATION forces a variant
    // here (like PREFDEMO_DARK below); with no env the framework already
    // resolved it in App::applyOrientationConfig (the manifest's
    // android:screenOrientation > screen shape), so there is
    // nothing to redo. Either way this stays before the first inflate
    // (SettingsActivity below) so layouts resolve under the right config.
    int orientation = 0;
    const char* forced = getenv("PREFDEMO_ORIENTATION");
    if (forced != nullptr && forced[0] != '\0') {
        const std::string v = forced;
        if (v == "land" || v == "landscape")
            orientation = cdroid::Configuration::ORIENTATION_LANDSCAPE;
        else if (v == "port" || v == "portrait")
            orientation = cdroid::Configuration::ORIENTATION_PORTRAIT;
        else
            LOGW("PREFDEMO_ORIENTATION='%s' invalid (land|landscape|port|portrait)",
                 forced);
    }
    if (orientation != 0) {
        cdroid::Resources& res = app.getResources();
        cdroid::Configuration cfg = res.getConfiguration();
        cfg.orientation = orientation;
        res.updateConfiguration(&cfg, nullptr);
        LOGI("prefdemo orientation=%s (env override)",
             orientation == cdroid::Configuration::ORIENTATION_LANDSCAPE
                     ? "landscape" : "portrait");
    }
    // Persisted language: apply BEFORE the first window exists — resources
    // only, no recreate churn (printerdemo's contract). Applying it later
    // from the fragment inflated the first screen in the wrong locale and
    // flipped mid-boot; back-stack pages kept stale strings even longer.
    if (auto sp = cdroid::PreferenceManager::getDefaultSharedPreferences(app)) {
        const std::string tag = sp->getString("system_language", "");
        if (!tag.empty()) {
            cdroid::Configuration cfg = app.getResources().getConfiguration();
            cfg.setLocale(cdroid::Locale::forLanguageTag(tag));
            app.handleConfigurationChanged(cfg);   // no windows yet — resources only
        }
    }
    // App-level theme: every LayoutInflater::from(ctx) in the preference
    // chain resolves ?android:attr/textAppearance against the App context,
    // so the Material Light palette reaches the row TextViews (a Window-only
    // setTheme would not propagate to those contexts).
    // PREFDEMO_DARK=1 selects the dark Material theme (chrome colors all
    // resolve from the live theme, so both palettes exercise the same code).
    const int themeId = (getenv("PREFDEMO_DARK") != nullptr)
            ? (int)internal::R::style::Theme_Material
            : (int)internal::R::style::Theme_Material_Light;
    app.setTheme(themeId);
    auto* w = new SettingsActivity();
    w->setActivityName("SettingsActivity"); /* recreate() relaunches via this name */
    // Debug instrument (a11y geometry oracle): PREFDEMO_A11Y_DUMP=<seconds>
    // dumps the active window's accessibility tree with boundsInScreen once,
    // after the delay — set up the UI state to inspect (e.g. open the
    // language dialog) and let it fire. Node bounds are what hit-testing
    // sees; comparing them against the pixels shows whether the two agree.
    if (const char* secs = getenv("PREFDEMO_A11Y_DUMP")) {
        const int delayMs = atoi(secs) * 1000;
        w->postDelayed([w]() {
            cdroid::UiAutomation& ua = cdroid::UiAutomation::getInstance();
            ua.connect();
            std::function<void(cdroid::AccessibilityNodeInfo*, int)> walk =
                [&](cdroid::AccessibilityNodeInfo* n, int depth) {
                    if (n == nullptr) return;
                    const cdroid::Rect r = n->getBoundsInScreen();
                    LOGI("a11y %*s%-30s text='%s' id='%s' bounds=[%d,%d %dx%d]",
                         depth * 2, "", n->getClassName().c_str(),
                         n->getText().substr(0, 24).c_str(),
                         n->getViewIdResourceName().c_str(),
                         r.left, r.top, r.width, r.height);
                    for (int i = 0; i < n->getChildCount(); i++) {
                        cdroid::AccessibilityNodeInfo* c = n->getChild(i);
                        walk(c, depth + 1);
                        if (c != nullptr) c->recycle();
                    }
                };
            walk(ua.getRootInActiveWindow(), 0);
        }, delayMs);
    }
    // Optional argv[1]: start directly at a nested screen (smoke-testing) —
    // but skip framework options (--auto-test etc.): App owns those. Their
    // VALUES too: "-f 3000" leaves a bare "3000" in argv, which the old
    // '-'-prefix check took as a root key and aborted the first inflation
    // (screenXmlFor -> 0 -> empty parser -> "No start tag found").
    for (int i = 1; i < argc; i++) {
        if (argv[i][0] != '-' && screenXmlFor(argv[i]) != 0) { w->setLaunchRoot(argv[i]); break; }
    }
    LOGD("settings demo window created");
    return app.exec();
}
