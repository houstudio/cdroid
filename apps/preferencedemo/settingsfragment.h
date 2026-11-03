#ifndef __PREFDEMO_SETTINGSFRAGMENT_H__
#define __PREFDEMO_SETTINGSFRAGMENT_H__
/*********************************************************************************
 * SettingsFragment: one PreferenceFragment serving every screen of the
 * Android-Settings-style demo. Declarations + shared helper faces; the
 * implementations live in settingsfragment.cc (shared), networkscreen.cc
 * (cdnet screens) and bluetoothscreen.cc (cdblue, Linux-only).
 *********************************************************************************/
/* Declaration-face only: the includes below cover the class declaration,
 * its value members and the two trivial overrides; every implementation
 * include (R.h included — it is generated per app and kept out of shared
 * headers to avoid collisions) lives in settingsfragment.cc and the
 * screen-domain .cc files. */
#include <memory>
#include <string>
#include <core/callbackbase.h>            // Runnable value member (scan pulse)
#include <preference/preferencefragment.h>
#include <preference/preferencescreen.h>
#include <preference/preference.h>
#include <wifi/wifimanager.h>            // NetworkStateListener value member
#include <bluetoothpairing.h>            // BluetoothPairingListener value member
#include "bluetooth/devicelistpreferencefragment.h"   // Host base + unique_ptr member
#include "bluetooth/localbluetoothmanager.h"          // BluetoothCallback value member

namespace cdroid { class BluetoothPan; }   // pointer member only

/** Fire-and-forget dialog shells. CDROID dialogs are owner-managed
 *  (dialog.h: dismiss does not delete), so a Builder chain whose result is
 *  dropped leaks the shell on every show. Free it from the dismiss
 *  listener, in a looper post: by then the button path's posted
 *  auto-dismiss has already dequeued, so this post lands behind the
 *  window teardown — Spinner's DialogPopup::dismiss posted-delete shape. */
void showAutoDelete(cdroid::AlertDialog* dialog);

/** Resolve a theme color (fallback = the hardcoded Material Light value).
 *  Attrs like textColorPrimary resolve to a ColorStateList reference — the
 *  resourceId must be loaded (->getDefaultColor), not used as a raw ARGB. */
int themeColor(cdroid::Context& ctx, int attr, int fallback);

/** Nested-screen key -> preference XML resource (both under assets/xml/). */
int screenXmlFor(const std::string& key);

class SettingsActivity;

class SettingsFragment : public cdroid::PreferenceFragment,
                          public preferencedemo::DeviceListPreferenceFragment::Host {
public:
   void onCreatePreferences(cdroid::Bundle* savedInstanceState, const std::string& rootKey) override;
   ~SettingsFragment() override;
   void onDestroy() override;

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
    /* AOSP Wi-Fi Settings: periodic scan while the network screen is
     * visible (15s) keeps the scan cache fresh; stopped in onPause.
     * The tick is a member Runnable (captures only this + the alive
     * token): the fragment owns the functor, postDelayed copies SHARE
     * it (CallbackBase), so no closure ever holds the function object
     * that contains it — a self-holding shape leaks one functor per
     * screen visit (valgrind definite). stopScanPulse() is idempotent
     * and called from onPause AND ~SettingsFragment (the purge path
     * skips onPause and would otherwise leak the Handler). */
    cdroid::Handler* mScanPulse = nullptr;
    cdroid::Runnable mScanPulseFn;
    void stopScanPulse();
    void onResume() override;
    void onPause() override;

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
    void ensureBluetoothCallbacks();
    void refreshTetheringSummary();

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
            cdroid::Bundle* savedInstanceState) override;

    bool onPreferenceTreeClick(cdroid::Preference& preference) override;

    // Top-level entries (plain Preferences, the androidx app:fragment
    // equivalent) navigate via the host; defined after SettingsActivity
    // (the host type must be complete for the cast). The second-level
    // screen is pushed onto the back stack so Back returns here.

private:
    std::string mRootKey;

    /** Pop via the host (defined after SettingsActivity — complete type). */
    void requestGoBack();
    bool handleTreeClick(cdroid::Preference& preference);

public:
    /** android:useSimpleSummaryProvider is a library-private attr — apply the
     *  AOSP SimpleSummaryProviders from code for every List/EditText screen. */
    void applySimpleSummaryProviders(cdroid::PreferenceGroup* group);

    /** Toast feedback on every two-state toggle (like the AOSP Settings QSTile
     *  hint), so value changes are visible without a summary re-read. */
    void watchTwoStateToggles(cdroid::PreferenceGroup* group);

    void confirmFactoryReset();
};


#endif // __PREFDEMO_SETTINGSFRAGMENT_H__
