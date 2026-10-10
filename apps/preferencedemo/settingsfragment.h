#ifndef __PREFDEMO_SETTINGSFRAGMENT_H__
#define __PREFDEMO_SETTINGSFRAGMENT_H__
/*********************************************************************************
 * SettingsFragment: one PreferenceFragment serving every screen of the
 * Android-Settings-style demo (see main.cc). Class declaration + shared
 * helpers; screen-domain implementations live in networkscreen.cc (cdnet)
 * and bluetoothscreen.cc (cdblue, Linux-only).
 *********************************************************************************/
#include <cdroid.h>
#include <core/handler.h>
#include <core/looper.h>
#include <R.h>
#include <memory>
#include <preference/preferencefragment.h>
#include <preference/preferencescreen.h>
#include <preference/preferencecategory.h>
#include <preference/preference.h>
#include <preference/checkboxpreference.h>
#include <preference/switchpreference.h>
#include <preference/edittextpreference.h>
#include <core/timezone.h>
#include <content/Locale.h>
#include <content/configuration.h>
#include <algorithm>
#include <utility>
#include <vector>
#include <preference/listpreference.h>
#include <preference/multiselectlistpreference.h>
#include <fragment/fragmentactivity.h>
#include <fragment/fragmentmanager.h>
#include <fragment/fragmenttransaction.h>
#include <transition/slide.h>
#include <app/alertdialog.h>
#include <app/dialoginterface.h>
#include <widget/toast.h>
#include <widget/scrollview.h>
#include <connectivitymanager.h>          // cdnet: aggregation + DhcpInfo views
#include <ethernet/ethernetmanager.h>
#include <dhcpinfo.h>
#include <ipconfiguration.h>
#include <wifi/wifimanager.h>
#include <wifi/scanresult.h>
#include <wifi/wifiinfo.h>
#include <wifi/wificonfiguration.h>
#include <bluetoothadapter.h>            // cdblue: connected devices screen
#include <bluetoothpan.h>              // cdblue: Bluetooth tethering (network screen)
#include <bluetoothdevice.h>
#include <bluetoothpairing.h>
#include "bluetooth/bluetoothprogresscategory.h"
#include "bluetooth/devicelistpreferencefragment.h"
#include "bluetooth/localbluetoothmanager.h"
#include <cstdlib>
#include <widget/linearlayout.h>
#include <widget/textview.h>
#include <porting/cdlog.h>
#include <widget/internal_R.h>
#include <content/typedvalue.h>

/** Fire-and-forget dialog shells. CDROID dialogs are owner-managed
 *  (dialog.h: dismiss does not delete), so a Builder chain whose result is
 *  dropped leaks the shell on every show. Free it from the dismiss
 *  listener, in a looper post: by then the button path's posted
 *  auto-dismiss has already dequeued, so this post lands behind the
 *  window teardown — Spinner's DialogPopup::dismiss posted-delete shape. */
inline void showAutoDelete(cdroid::AlertDialog* dialog) {
    dialog->setOnDismissListener([dialog](cdroid::Dialog&) {
        cdroid::Handler* h = new cdroid::Handler();
        h->post([h, dialog]() { delete dialog; delete h; });
    });
    dialog->show();
}

/** Resolve a theme color (fallback = the hardcoded Material Light value).
 *  Attrs like textColorPrimary resolve to a ColorStateList reference — the
 *  resourceId must be loaded (->getDefaultColor), not used as a raw ARGB. */
inline int themeColor(cdroid::Context& ctx, int attr, int fallback) {
    cdroid::TypedValue v;
    if (!ctx.getTheme().resolveAttribute(attr, &v, true)) {
        return fallback;
    }
    if (v.resourceId != 0) {
        auto csl = ctx.getColorStateList((int)v.resourceId);
        if (csl != nullptr) return csl->getDefaultColor();
    }
    return v.data;
}

/** Nested-screen key -> preference XML resource (both under assets/xml/). */
inline int screenXmlFor(const std::string& key) {
    if (key == "screen_network")          return (int)preferencedemo::R::xml::settings_network;
    if (key == "screen_connected")        return (int)preferencedemo::R::xml::settings_connected;
    if (key == "screen_bluetooth_pairing") return (int)preferencedemo::R::xml::settings_bluetooth_pairing;
    if (key == "screen_apps")             return (int)preferencedemo::R::xml::settings_apps;
    if (key == "screen_notifications")    return (int)preferencedemo::R::xml::settings_notifications;
    if (key == "screen_battery")          return (int)preferencedemo::R::xml::settings_battery;
    if (key == "screen_storage")          return (int)preferencedemo::R::xml::settings_storage;
    if (key == "screen_sound")            return (int)preferencedemo::R::xml::settings_sound;
    if (key == "screen_display")          return (int)preferencedemo::R::xml::settings_display;
    if (key == "screen_accessibility")    return (int)preferencedemo::R::xml::settings_accessibility;
    if (key == "screen_security")         return (int)preferencedemo::R::xml::settings_security;
    if (key == "screen_location")         return (int)preferencedemo::R::xml::settings_location;
    if (key == "screen_privacy")          return (int)preferencedemo::R::xml::settings_privacy;
    if (key == "screen_system")           return (int)preferencedemo::R::xml::settings_system;
    if (key == "screen_about")            return (int)preferencedemo::R::xml::settings_about;
    return 0;
}

class SettingsActivity;

class SettingsFragment : public PreferenceFragment,
                          public preferencedemo::DeviceListPreferenceFragment::Host {
public:
    void onCreatePreferences(cdroid::Bundle* /*savedInstanceState*/,
            const std::string& rootKey) override {
        mRootKey = rootKey;
        // Pushed screens drive their motion with fragment Transitions (SEC
        // Priority 1): one scene change on the container, so the enter/exit
        // pair stays in lock-step. The legacy custom-Animation path remains
        // selectable (PREFDEMO_ANIM=1 in openScreen) but runs the two ops as
        // independent Animations whose handoff shows a seam. Slide edges mirror
        // the old R.anim slides: enter from right / exit to left; pop returns
        // to right, reenter comes back from left. The root keeps no transition,
        // so the initial show is static and covering it fades (SEC default).
        if (!rootKey.empty()) {
            setEnterTransition(new cdroid::Slide(cdroid::Gravity::RIGHT));
            setExitTransition(new cdroid::Slide(cdroid::Gravity::LEFT));
            setReenterTransition(new cdroid::Slide(cdroid::Gravity::LEFT));
            setReturnTransition(new cdroid::Slide(cdroid::Gravity::RIGHT));
        }
        // Nested screens load their own XML by key; the root loads everything.
        const int xml = rootKey.empty() ? (int)preferencedemo::R::xml::settings_root
                                        : screenXmlFor(rootKey);
        setPreferencesFromResource(xml, std::string());

        applySimpleSummaryProviders(getPreferenceScreen());
        watchTwoStateToggles(getPreferenceScreen());

        // Timezone picker as a READ-ONLY showcase of the framework zone
        // engine (core/timezone.cc over the tzdata blob): the entry list is
        // LIVE data — every id from TimeZone::getAvailableIDs(), labeled with
        // the engine's own raw offset + display name, sorted by offset — and
        // picking one renders the engine's resolution for it (DST-aware
        // current offset, daylight state). Nothing is set; the process
        // default zone stays whatever the host gave us.
        if (auto* tzp = dynamic_cast<cdroid::ListPreference*>(findPreference("timezone"))) {
            std::vector<std::pair<int, std::string>> byOffset; /* rawOffset, id */
            for (const std::string& id : cdroid::TimeZone::getAvailableIDs()) {
                cdroid::TimeZone* z = cdroid::TimeZone::getTimeZone(id);
                if (z != nullptr && z->getID() == id)
                    byOffset.push_back({z->getRawOffset(), id});
            }
            std::sort(byOffset.begin(), byOffset.end());
            std::vector<std::string> entries, values;
            entries.reserve(byOffset.size());
            values.reserve(byOffset.size());
            for (const auto& ov : byOffset) { /* pair decomposition is C++17 */
                const int rawOff = ov.first;
                const std::string& id = ov.second;
                values.push_back(id);
                char label[192];
                snprintf(label, sizeof(label), "GMT%+03d:%02d  %s",
                         rawOff / 3600000, abs(rawOff / 60000) % 60,
                         cdroid::TimeZone::getTimeZone(id)->getDisplayName().c_str());
                entries.push_back(label);
            }
            tzp->setEntries(entries);
            tzp->setEntryValues(values);

            auto describeZone = [](const std::string& id) -> std::string {
                cdroid::TimeZone* z = cdroid::TimeZone::getTimeZone(id);
                if (z == nullptr || z->getID() != id)
                    return id + ": unknown to the engine (GMT returned)";
                const int64_t now = cdroid::SystemClock::currentTimeMillis();
                const int raw = z->getRawOffset(), cur = z->getOffset(now);
                char buf[192];
                snprintf(buf, sizeof(buf), "%s  raw GMT%+03d:%02d  now GMT%+03d:%02d%s",
                         z->getDisplayName().c_str(),
                         raw / 3600000, abs(raw / 60000) % 60,
                         cur / 3600000, abs(cur / 60000) % 60,
                         z->inDaylightTime(now) ? " (DST)" : "");
                return buf;
            };
            tzp->setSummary(describeZone(tzp->getValue()));
            tzp->setOnPreferenceChangeListener(
                [tzp, describeZone](Preference&, const nonstd::any& newValue) {
                    tzp->setSummary(describeZone(nonstd::any_cast<std::string>(newValue)));
                    return true; /* remember the viewed zone only */
                });
        }

        // system_language: a REAL switch, not a demo stub. AOSP Settings
        // semantics: pick -> Locale.forLanguageTag -> a Configuration with
        // the new locale -> App::handleConfigurationChanged
        // (LocaleList::setDefault, values-XX reselection, per-window
        // dispatch/recreate). The framework res carries the full AOSP
        // locale set and the app's bluetooth strings are migrated from
        // AOSP Settings, so the flip is visible end to end; the zone
        // engine's display names follow the process locale too.
        if (auto* langp = dynamic_cast<cdroid::ListPreference*>(findPreference("system_language"))) {
            auto applyLocale = [](const std::string& tag) {
                // AOSP Settings semantics: the pick drives the process locale
                // through a Configuration change (LocaleList::setDefault,
                // values-XX reselection, per-window dispatch/recreate — the
                // visible "whole screen flips" path).
                cdroid::Configuration config =
                    cdroid::App::getInstance().getResources().getConfiguration();
                config.setLocale(cdroid::Locale::forLanguageTag(tag));
                cdroid::App::getInstance().handleConfigurationChanged(config);
            };
            // Boot-time apply lives in main.cc now — BEFORE the first window
            // (resources only; a late apply here inflated the first screen in
            // the wrong locale and flipped the UI mid-boot). This block only
            // keeps the picker's CHECKED state honest: align the checked
            // entry with the process locale until the user persists a pick
            // (xml default = empty sentinel; main.cc already applied any
            // persisted pick, so a non-empty picked == active here).
            const std::string active = cdroid::Locale::getDefault().toLanguageTag();
            const std::string picked = langp->getValue();
            if (picked.empty()) {
                for (const std::string& v : langp->getEntryValues())
                    if (v == active) { langp->setValue(active); break; }
            }
            // Summary = the picked language's display name (AOSP Settings),
            // not the raw tag — the entry names are native by design, so the
            // summary reads correctly in any current locale.
            {
                const std::string value = langp->getValue();
                const std::vector<std::string> entries = langp->getEntries();
                const std::vector<std::string> values  = langp->getEntryValues();
                for (size_t i = 0; i < values.size() && i < entries.size(); i++) {
                    if (values[i] == value) { langp->setSummary(entries[i]); break; }
                }
            }
            langp->setOnPreferenceChangeListener(
                [langp, applyLocale](Preference&, const nonstd::any& newValue) {
                    const std::string tag = nonstd::any_cast<std::string>(newValue);
                    // Dispatch UNCONDITIONALLY: picking a language must flip
                    // the UI right away, even when the pref already held the
                    // value (a same-value setValue alone fires no event).
                    applyLocale(tag);
                    // Summary shows the language's display name (AOSP
                    // Settings), not the raw tag.
                    const std::vector<std::string> entries = langp->getEntries();
                    const std::vector<std::string> values  = langp->getEntryValues();
                    for (size_t i = 0; i < values.size() && i < entries.size(); i++) {
                        if (values[i] == tag) { langp->setSummary(entries[i]); break; }
                    }
                    return true; /* remember the pick */
                });
        }

        // Accessibility screen: collapse "Interaction controls" behind the
        // expand button (initialExpandedChildrenCount is a library-private
        // attr, so it is set from code rather than XML).
        if (getPreferenceScreen() != nullptr) {
            LOGD("[settings] loaded root=%s items=%d", rootKey.empty() ? "<root>" : rootKey.c_str(),
                 getPreferenceScreen()->getPreferenceCount());
        }
        if (rootKey == "screen_network") setupNetworkScreen();
        if (rootKey == "screen_connected") setupConnectedScreen();
        if (rootKey == "screen_bluetooth_pairing") setupBluetoothPairingScreen();

        if (rootKey == "screen_accessibility") {
            auto* cat = dynamic_cast<cdroid::PreferenceGroup*>(
                    findPreference("category_accessibility_interaction"));
            if (cat != nullptr) {
                cat->setInitialExpandedChildrenCount(3);
            }
        }
        // Valgrind/CI driver: PREFDEMO_AUTOCYCLE clicks through every root
        // preference (sub-screens get dwell + Back via the virtual
        // Window::onBackPressed), then exits cleanly so the leak report lands.
        // Only the ROOT screen drives — pushed sub-screen fragments would
        // otherwise start a nested cycle of their own.
        if (rootKey.empty() && getenv("PREFDEMO_AUTOCYCLE") != nullptr) {
            // File-local handler (mHandler is private); generous delays —
            // this runs under valgrind.
            static cdroid::Handler sCycleHandler(cdroid::Looper::getMainLooper());
            sCycleHandler.postDelayed([this]() { cycleStep(0); }, 4000);
        }
    }

    ~SettingsFragment() override {
        /* onDestroy covers the normal path; a FragmentManager purge can skip
         * it — the destructor always runs and members are still valid:
         * REMOVE the registrations (root fix), flip the tokens (belt for
         * closures borrowed before the removal drained). */
        mNetAlive->store(false);
        mBtAlive->store(false);
        cdroid::WifiManager::getInstance().removeNetworkStateListener(
                mWifiNetworkListener);
        if (mBtCallbacksRegistered) {
            preferencedemo::LocalBluetoothManager::getInstance()
                    ->getEventManager()->unregisterCallback(mBtCallbacks);
            cdroid::BluetoothAdapter::getDefaultAdapter()
                    .removePairingListener(mPairingListener);
            mBtCallbacksRegistered = false;
        }
        /* The device list holds its own EventSet registration (lambdas
         * capture the freed fragment); onStop removes it — idempotent with
         * the onDestroy call. */
        if (mDeviceList != nullptr) mDeviceList->onStop();
    }

    void onDestroy() override {
        mNetAlive->store(false);
        cdroid::WifiManager::getInstance().removeNetworkStateListener(
                mWifiNetworkListener);
        mBtAlive->store(false);
        mCycleAlive->store(false);
        if (mDeviceList != nullptr) mDeviceList->onStop();
        if (mBtCallbacksRegistered) {
            preferencedemo::LocalBluetoothManager::getInstance()
                    ->getEventManager()->unregisterCallback(mBtCallbacks);
            mBtCallbacksRegistered = false;
        }
        if (mBtPan != nullptr) {
            cdroid::BluetoothAdapter::getDefaultAdapter().closeProfileProxy(
                    cdroid::BluetoothProfile::PAN, mBtPan);
            mBtPan = nullptr;
        }
        cdroid::BluetoothAdapter::getDefaultAdapter().removePairingListener(
                mPairingListener);
        PreferenceFragment::onDestroy();
    }

    // --- Network & internet screen (cdnet: WifiManager + EthernetManager) --
    // Everything below runs on the main thread; WifiManager callbacks arrive
    // on the main looper via the EventDispatcher seam (installed in
    // setupNetworkScreen before initialize) — the handler hop inside
    // onNetworkStateChanged is belt-and-suspenders only.
    void setupNetworkScreen();
    void refreshWifiStatus();
    void refreshIpSummary();
    void showWifiPicker();
    void showNetworkDetails();
    void buildEthernetSection();
    static std::string ipToString(uint32_t ip);
    static std::string networkDetailsText();
    /* Heap-stable lifetime flag: the main-looper lambda captures the
     * shared_ptr by value, so a post queued on the monitor thread that runs
     * after the fragment is destroyed reads *mNetAlive==false and returns
     * without touching the freed fragment. */
    /* Atomic variant matches printerdemo's token: benign under any future
     * inline (headless) notify path instead of a data race. */
    std::shared_ptr<std::atomic<bool>> mNetAlive =
            std::make_shared<std::atomic<bool>>(false);
    cdroid::WifiManager::NetworkStateListener mWifiNetworkListener;

    // --- Bluetooth screens (AOSP Settings bluetooth, see bluetooth/) ------
    void setupConnectedScreen();          // BluetoothSettings-shaped
    void setupBluetoothPairingScreen();   // BluetoothPairingDetail-shaped
    void refreshBluetoothStatus();        // device-name row + footer MAC
    void showDeviceRenameDialog();
    /* Atomic, like mNetAlive: written on main, read on the BlueZ monitor
     * thread (pairing callbacks) — plain bool was a data race. */
    std::shared_ptr<std::atomic<bool>> mBtAlive =
            std::make_shared<std::atomic<bool>>(false);
    /* AUTOCYCLE walker liveness: the postDelayed chain captures `this`; a pending
     * step firing after fragment teardown wrote freed memory (P13). */
    std::shared_ptr<std::atomic<bool>> mCycleAlive =
            std::make_shared<std::atomic<bool>>(true);
    /** BluetoothCallback surface: EventSet value member (slots wired in
     *  ensureBluetoothCallbacks), removed by identity in onDestroy and in
     *  the destructor (purge mirror). */
    preferencedemo::BluetoothCallback mBtCallbacks;
    std::unique_ptr<preferencedemo::DeviceListPreferenceFragment> mDeviceList;
    cdroid::BluetoothPan* mBtPan = nullptr;   // network screen; closed in onDestroy
    /* One guarded registration of the pairing agent + event callback for
     * every BT screen (unregisterCallback removes every equal EventSet
     * registration, so re-entry is safe; the flag still keeps the
     * pairing-agent lifetime 1:1 with the first BT screen). */
    bool mBtCallbacksRegistered = false;
    /* Pairing listener slot (value semantics — EventSet + lambdas). */
    cdroid::BluetoothPairingListener mPairingListener;
    void ensureBluetoothCallbacks() {
        if (mBtCallbacksRegistered) return;
        // Interactive pairing: the dialogs answer the agent's requests
        // (PIN / passkey / confirmation). Just-works peers never ask.
        mPairingListener.onPairingRequest =
                [this](const cdroid::BluetoothDevice& device,
                       int pairingVariant, uint32_t passkey) {
                    onPairingRequest(device, pairingVariant, passkey);
                };
        mPairingListener.onDisplayPasskey =
                [this](const cdroid::BluetoothDevice& device,
                       uint32_t passkey, int pairedDuration) {
                    onDisplayPasskey(device, passkey, pairedDuration);
                };
        mPairingListener.onPairingCancelled =
                [this](const cdroid::BluetoothDevice& device) {
                    onPairingCancelled(device);
                };
        cdroid::BluetoothAdapter::getDefaultAdapter().registerPairingAgent("DisplayYesNo");
        cdroid::BluetoothAdapter::getDefaultAdapter().addPairingListener(mPairingListener);
        /* EventSet + lambda (CDROID standard play): the callback surface is
         * a value member — register/unregister by identity, purge-safe via
         * the destructor mirror. Tokens keep borrowed closures from touching
         * a destroyed fragment (dispatch is main-thread, belt only). */
        mBtCallbacks.onBluetoothStateChanged =
                [this, alive = mBtAlive](int bluetoothState) {
                    if (!alive->load()) return;
                    onBluetoothStateChanged(bluetoothState);
                };
        mBtCallbacks.onScanningStateChanged =
                [this, alive = mBtAlive](bool started) {
                    if (!alive->load()) return;
                    onScanningStateChanged(started);
                };
        /* Unset slots (device add/delete/bond/attributes) stay no-ops: the
         * device rows live in DeviceListPreferenceFragment's own callback.
         * Flip the token BEFORE registering: this screen (Network &
         * internet) does not pass through the pairing screens' later
         * store(true), and dead-token slots would swallow the radio-state
         * fan-out (stale tether row). */
        mBtAlive->store(true);
        preferencedemo::LocalBluetoothManager::getInstance()
                ->getEventManager()->registerCallback(mBtCallbacks);
        mBtCallbacksRegistered = true;
    }
    void refreshTetheringSummary() {
        cdroid::Preference* tether = findPreference("bluetooth_tethering");
        if (tether == nullptr || mBtPan == nullptr) return;
        const auto ifaces = mBtPan->getTetheredIfaces();
        tether->setSummary(mBtPan->isTetheringOn()
                ? (ifaces.empty() ? std::string("On")
                   : "On · 已接入 " + std::to_string(ifaces.size()) + " 台")
                : std::string("Off"));
    }

    // WifiManager network-state handler (main thread via the EventDispatcher
    // seam; forwarded from the mWifiNetworkListener slot).
    void onNetworkStateChanged(const cdroid::WifiInfo&);

    // BluetoothCallback surface (main thread; BluetoothEventManager via the
    // mBtCallbacks EventSet member wired in ensureBluetoothCallbacks).
    void onBluetoothStateChanged(int bluetoothState);
    void onScanningStateChanged(bool started);
    // preferencedemo::DeviceListPreferenceFragment::Host.
    cdroid::Preference* findPreference(const std::string& key) override {
        return PreferenceFragment::findPreference(key);
    }
    cdroid::Context* prefContext() override { return requireContext(); }
    // BluetoothPairingListener handlers (agent thread; forwarded from
    // mPairingListener's slots).
    void onPairingRequest(const cdroid::BluetoothDevice& device,
                          int pairingVariant, uint32_t passkey);
    void onDisplayPasskey(const cdroid::BluetoothDevice& device,
                          uint32_t passkey, int pairedDuration);
    void onPairingCancelled(const cdroid::BluetoothDevice& device);

    /** AUTOCYCLE walker (see onCreatePreferences). Each step is a fresh
     *  lambda capturing values only — no self-referencing runnable. */
    void cycleStep(int index);

    /** PreferenceFragment layout wrapped with the settings chrome (the AOSP
     *  Settings screen title — CDROID windows have no title API). The chrome
     *  inflates from R::layout::prefdemo_settings: layout/ is header-above-
     *  list, the layout-land/ twin is a title column beside the list — same
     *  ids and view types, so this one wiring path serves both. */
    cdroid::View* onCreateView(cdroid::LayoutInflater* inflater, cdroid::ViewGroup* container,
            cdroid::Bundle* savedInstanceState) override {
        cdroid::View* content = PreferenceFragment::onCreateView(inflater, container,
                savedInstanceState);
        auto* root = dynamic_cast<cdroid::ViewGroup*>(inflater->inflate(
                (int)preferencedemo::R::layout::prefdemo_settings, container, false));
        // [window-bg-experiment] The manual opaque chrome backdrops are disabled:
        // the Window itself now paints the themed windowBackground
        // (Window::loadThemeWindowBackground), so the preference list no longer
        // floats over the desktop without these. Original lines kept commented
        // for quick restore. The text color still follows the live theme.
        // const int bg = themeColor(*requireContext(),
        //         (int)internal::R::attr::colorBackground, 0xFFF8F9FA);
        const int fg = themeColor(*requireContext(),
                (int)internal::R::attr::textColorPrimary, 0xFF1B1B1F);
        // if (root != nullptr) root->setBackgroundColor(bg);
        // if (auto* header = root ? root->findViewById((int)preferencedemo::R::id::prefdemo_header)
        //                         : nullptr)
        //     header->setBackgroundColor(bg);
        const std::string title = getPreferenceScreen() && !getPreferenceScreen()->getTitle().empty()
                ? getPreferenceScreen()->getTitle() : std::string("Settings");
        auto* titleView = dynamic_cast<cdroid::TextView*>(
                root ? root->findViewById((int)preferencedemo::R::id::prefdemo_title) : nullptr);
        if (titleView != nullptr) {
            titleView->setText(title);
            titleView->setTextColor(fg);
        }
        // Up affordance (the AOSP Settings app bar arrow): present in the XML,
        // visible only on portrait nested screens (push navigation). Landscape
        // runs two-pane — selecting on the left replaces the right pane, there
        // is no parent to pop; independent of keyboard BACK either way.
        auto* up = dynamic_cast<cdroid::TextView*>(
                root ? root->findViewById((int)preferencedemo::R::id::prefdemo_back) : nullptr);
        const bool portrait = requireContext()->getResources().getConfiguration().orientation
                != cdroid::Configuration::ORIENTATION_LANDSCAPE;
        if (up != nullptr) {
            up->setText(u8"←");
            up->setTextColor(fg);
            up->setClickable(true);
            up->setVisibility((!mRootKey.empty() && portrait)
                    ? cdroid::View::VISIBLE : cdroid::View::GONE);
            up->setOnClickListener([this](cdroid::View&) { requestGoBack(); });
        }
        auto* host = dynamic_cast<cdroid::ViewGroup*>(
                root ? root->findViewById((int)preferencedemo::R::id::prefdemo_content) : nullptr);
        if (host != nullptr) {
            // [window-bg-experiment] host->setBackgroundColor(bg); disabled — see above.
            if (content != nullptr) {
                host->addView(content, new cdroid::LinearLayout::LayoutParams(
                        cdroid::LayoutParams::MATCH_PARENT,
                        cdroid::LayoutParams::MATCH_PARENT));
            }
        } else {
            LOGW("prefdemo_settings layout has no prefdemo_content host");
        }
        return root;
    }

    bool onPreferenceTreeClick(Preference& preference) override;

    // Top-level entries (plain Preferences, the androidx app:fragment
    // equivalent) navigate via the host; defined after SettingsActivity
    // (the host type must be complete for the cast). The second-level
    // screen is pushed onto the back stack so Back returns here.

private:
    std::string mRootKey;

    /** Pop via the host (defined after SettingsActivity — complete type). */
    void requestGoBack();

    bool handleTreeClick(Preference& preference) {
        if (preference.getKey() == "factory_reset") {
            confirmFactoryReset();
            return true;
        }
        if (preference.getKey() == "check_for_updates") {
            cdroid::Toast::makeText(requireContext(), "Already up to date",
                    cdroid::Toast::LENGTH_SHORT)->show();
            return true;
        }
        LOGD("[settings] tree click: %s", preference.getKey().c_str());
        return PreferenceFragment::onPreferenceTreeClick(preference);
    }

public:
    /** android:useSimpleSummaryProvider is a library-private attr — apply the
     *  AOSP SimpleSummaryProviders from code for every List/EditText screen. */
    void applySimpleSummaryProviders(cdroid::PreferenceGroup* group) {
        if (group == nullptr) return;
        for (int i = 0; i < group->getPreferenceCount(); i++) {
            Preference* p = group->getPreference(i);
            if (auto* lp = dynamic_cast<cdroid::ListPreference*>(p)) {
                lp->setSummaryProvider(cdroid::ListPreference::SimpleSummaryProvider());
            } else if (auto* ep = dynamic_cast<cdroid::EditTextPreference*>(p)) {
                ep->setSummaryProvider(cdroid::EditTextPreference::SimpleSummaryProvider());
            } else if (auto* nested = dynamic_cast<cdroid::PreferenceGroup*>(p)) {
                applySimpleSummaryProviders(nested);
            }
        }
    }

    /** Toast feedback on every two-state toggle (like the AOSP Settings QSTile
     *  hint), so value changes are visible without a summary re-read. */
    void watchTwoStateToggles(cdroid::PreferenceGroup* group) {
        if (group == nullptr) return;
        for (int i = 0; i < group->getPreferenceCount(); i++) {
            Preference* p = group->getPreference(i);
            if (auto* nested = dynamic_cast<cdroid::PreferenceGroup*>(p)) {
                watchTwoStateToggles(nested);
                continue;
            }
            auto* tsp = dynamic_cast<cdroid::TwoStatePreference*>(p);
            if (tsp == nullptr) continue;
            const std::string title = tsp->getTitle();
            tsp->setOnPreferenceChangeListener(
                [this, title](Preference&, const nonstd::any& newValue) {
                    const bool on = nonstd::any_cast<bool>(newValue);
                    cdroid::Toast::makeText(requireContext(),
                            title + (on ? ": on" : ": off"),
                            cdroid::Toast::LENGTH_SHORT)->show();
                    return true;
                });
        }
    }

    void confirmFactoryReset() {
        showAutoDelete(cdroid::AlertDialog::Builder(requireContext())
            .setTitle("Erase all data?")
            .setMessage("This will reset all settings on this device. This action cannot be undone.")
            .setPositiveButton("Erase all data",
                [this](cdroid::Dialog&, int) {
                    cdroid::Toast::makeText(requireContext(), "Reset (demo)",
                            cdroid::Toast::LENGTH_SHORT)->show();
                })
            .setNegativeButton("Cancel", nullptr)
            .create());
    }
};


#endif // __PREFDEMO_SETTINGSFRAGMENT_H__
