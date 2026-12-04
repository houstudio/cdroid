/*********************************************************************************
 * SettingsFragment implementation (declarations: settingsfragment.h). The
 * screen-domain setup (network/bluetooth) lives in networkscreen.cc and
 * bluetoothscreen.cc; requestGoBack/onPreferenceTreeClick live in main.cc
 * (they need the complete SettingsActivity type).
 *********************************************************************************/
#include "settingsfragment.h"
#include "prefdialogfragments.h"

#include <R.h>
#include <core/handler.h>
#include <core/app.h>
#include <core/looper.h>
#include <core/timezone.h>
#include <content/Locale.h>
#include <content/configuration.h>
#include <content/typedvalue.h>
#include <algorithm>
#include <utility>
#include <vector>
#include <cstdlib>
#include <preference/preferencecategory.h>
#include <preference/checkboxpreference.h>
#include <preference/switchpreference.h>
#include <preference/edittextpreference.h>
#include <text/inputfilter.h>
#include <text/String.h>
#include <preference/listpreference.h>
#include <preference/multiselectlistpreference.h>
#include <transition/slide.h>
#include <app/alertdialog.h>
#include <app/dialoginterface.h>
#include <widget/toast.h>
#include <widget/scrollview.h>
#include <widget/linearlayout.h>
#include <widget/textview.h>
#include <porting/cdlog.h>
#include <widget/internal_R.h>
#include <bluetoothpan.h>
#include <bluetoothadapter.h>
#include <bluetoothdevice.h>

using namespace cdroid;  // the app code uses bare framework names

/* showAutoDelete retired: every former call site now shows a
 * prefdialogfragments.h DialogFragment (the fragment owns the dialog —
 * the fire-and-forget shell leak class is gone at the source). */

/* "Apps alias" (Settings' device name) input rule: ASCII letters and digits
 * only, at most 30 characters. The preference dialog inflates its own EditText,
 * so the rule is installed through EditTextPreference's on-bind hook - the same
 * place androidx applies android:digits / maxLength to that dialog field.
 * TextView borrows its filters, so both live as process-lifetime statics. */
namespace {
class AliasCharsFilter : public InputFilter {
public:
    CharSequence* filter(CharSequence* source, int start, int end,
                         Spanned* /*dest*/, int /*dstart*/, int /*dend*/) override {
        std::u16string kept;
        kept.reserve(static_cast<size_t>(end > start ? end - start : 0));
        bool dropped = false;
        for (int i = start; i < end; i++) {
            const int c = source->charAt(i);
            const bool alnum = (c >= u'0' && c <= u'9') || (c >= u'a' && c <= u'z')
                    || (c >= u'A' && c <= u'Z');
            if (alnum) kept.push_back(static_cast<char16_t>(c));
            else dropped = true;
        }
        return dropped ? new String(kept) : nullptr;   // owned replacement
    }
};
}  // namespace

int themeColor(cdroid::Context& ctx, int attr, int fallback) {
    cdroid::TypedValue v;
    if (!ctx.getTheme().resolveAttribute(attr, &v, true)) {
        return fallback;
    }
    if (v.resourceId != 0) {
        auto csl = ctx.getColorStateList((int)v.resourceId);
        if (csl != nullptr) return csl->getDefaultColor();
        /* The reference resolves but the color resource is absent from the
         * loaded paks: v.data for a reference holds the RESOURCE ID, which
         * as a color is ~fully transparent (0x01xxxxxx). That is how a
         * stale framework pak on the board rendered every "themed" label
         * invisible — fall through to the fallback instead. */
    }
    return v.type == cdroid::TypedValue::TYPE_INT_COLOR_ARGB8
            ? (int)v.data : fallback;
}

int screenXmlFor(const std::string& key) {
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

void SettingsFragment::onCreatePreferences(cdroid::Bundle* /*savedInstanceState*/,
        const std::string& rootKey) {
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

    // "Apps alias" (Settings' device name): letters/digits only, <= 30 chars.
    // The dialog's EditText is created by the dialog fragment, so the rule rides
    // the on-bind hook (where androidx applies android:digits + maxLength too).
    if (auto* aliasPref = dynamic_cast<EditTextPreference*>(
                findPreference("app_pref_device_alias"))) {
        aliasPref->setOnBindEditTextListener([](EditText& edit) {
            static InputFilter::LengthFilter sAliasLength(30);
            static AliasCharsFilter sAliasChars;
            edit.setFilters({&sAliasLength, &sAliasChars});
        });
    }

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

SettingsFragment::~SettingsFragment() {
    /* onDestroy covers the normal path; a FragmentManager purge can skip
     * it — the destructor always runs and members are still valid:
     * REMOVE the registrations (root fix), flip the tokens (belt for
     * closures borrowed before the removal drained). */
    stopScanPulse();   // the purge path skips onPause (Handler leak belt)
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

void SettingsFragment::onDestroy() {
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

void SettingsFragment::ensureBluetoothCallbacks() {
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

void SettingsFragment::refreshTetheringSummary() {
    cdroid::Preference* tether = findPreference("bluetooth_tethering");
    if (tether == nullptr || mBtPan == nullptr) return;
    const auto ifaces = mBtPan->getTetheredIfaces();
    tether->setSummary(mBtPan->isTetheringOn()
            ? (ifaces.empty() ? std::string("On")
               : "On · 已接入 " + std::to_string(ifaces.size()) + " 台")
            : std::string("Off"));
}

cdroid::View* SettingsFragment::onCreateView(cdroid::LayoutInflater* inflater,
        cdroid::ViewGroup* container, cdroid::Bundle* savedInstanceState) {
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

bool SettingsFragment::handleTreeClick(Preference& preference) {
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

void SettingsFragment::applySimpleSummaryProviders(cdroid::PreferenceGroup* group) {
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

void SettingsFragment::watchTwoStateToggles(cdroid::PreferenceGroup* group) {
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

void SettingsFragment::confirmFactoryReset() {
    preferencedemo::showPrefDialog(getParentFragmentManager(),
        preferencedemo::ConfirmDialogFragment::newInstance(
            "Erase all data?",
            "This will reset all settings on this device. This action cannot be undone.",
            "Erase all data",
            [this](cdroid::DialogInterface&, int) {
                cdroid::Toast::makeText(requireContext(), "Reset (demo)",
                        cdroid::Toast::LENGTH_SHORT)->show();
            },
            "Cancel"),
        "factory_reset_dialog");
}
