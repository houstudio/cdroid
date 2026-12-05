/*********************************************************************************
 * WifiFragment — trial wiring of the cdnet WifiManager (android.net.wifi port
 * over wpa_supplicant ctrl_iface) into a real app page: state/SSID/RSSI card,
 * scan list, tap-to-connect (password dialog for secured networks), enable
 * switch, disconnect. The supplicant control socket defaults to
 * SupplicantClient::defaultCtrlPath(); WPA_CTRL_PATH overrides it (the
 * mac80211_hwsim bench runs the supplicant at /tmp/wpa-hwsim/wlan0).
 *
 * Threading: onViewCreated installs the main-looper dispatcher on the
 * WifiManager (its Executor seam) — every listener callback arrives on the
 * UI thread, like AOSP's broadcast/executor delivery. The View::post hop
 * and the mAlive re-check inside each listener stay as belt-and-suspenders;
 * listeners are removed in onDestroyView.
 *********************************************************************************/
#include <core/app.h>
#include <core/handler.h>
#include <core/looper.h>
#include <cdroid.h>
#include <fragment/fragment.h>
#include <fragment/fragmentfactory.h>
#include <transition/slide.h>
#include <widget/textview.h>
#include <widget/button.h>
#include <widget/switch.h>
#include <widget/edittext.h>
#include <widget/toast.h>
#include <app/alertdialog.h>
#include <wifi/wifimanager.h>
#include <wifi/scanresult.h>
#include <wifi/wifiinfo.h>
#include <wifi/wificonfiguration.h>
#include <dhcpinfo.h>
#include "printer_common.h"
#include "R.h"

#include <atomic>
#include <cstdlib>
#include <vector>

using cdroid::WifiManager;
using cdroid::ScanResult;
using cdroid::WifiConfiguration;

static std::string quoted(const std::string& s) { return "\"" + s + "\""; }

// Trim the quotes WifiSsid#toString carries ("\"MyNetwork\"").
static std::string unquoted(const std::string& s) {
    if (s.size() >= 2 && s.front() == '"' && s.back() == '"') return s.substr(1, s.size() - 2);
    return s;
}

static bool isSecured(const std::string& capabilities) {
    return capabilities.find("WPA") != std::string::npos
        || capabilities.find("WEP") != std::string::npos
        || capabilities.find("SAE") != std::string::npos;
}

/* Lazy main-looper handler for the wifi-event hop: posting through the
 * VIEW (root->post) ties the pending runnable to the view's lifetime —
 * under the purge path (no onDestroyView) the view can be reclaimed while
 * the fragment token is still true. A process-lifetime handler removes
 * that dependency; the posted bodies carry their own token guards. */
static cdroid::Handler& wifiUiHandler() {
    static cdroid::Handler* const h = new cdroid::Handler(cdroid::Looper::getMainLooper());
    return *h;
}

class WifiFragment : public cdroid::Fragment {
public:
    void onCreate(cdroid::Bundle* savedInstanceState) override {
        cdroid::Fragment::onCreate(savedInstanceState);
        setEnterTransition(new cdroid::Slide(cdroid::Gravity::END));
        setExitTransition(new cdroid::Slide(cdroid::Gravity::END));
    }

    cdroid::View* onCreateView(cdroid::LayoutInflater* inflater, cdroid::ViewGroup* container,
                               cdroid::Bundle*) override {
        return inflater->inflate(printerdemo::R::layout::fragment_wifi, container, false);
    }

    void onViewCreated(cdroid::View* view, cdroid::Bundle*) override {
        cdroid::Fragment::onViewCreated(view, nullptr);
        mRoot = view;
        mAlive->store(true);

        // The transport binds the library default (SupplicantClient::
        // defaultCtrlPath: WPA_CTRL_PATH if set, else the system socket) and
        // starts the event pump; idempotent.
        WifiManager& wifi = WifiManager::getInstance();
        /* Executor seam — install BEFORE initialize(): the pump's first
         * event must not dispatch inline. AOSP delivers the client-facing
         * wifi callbacks on the main thread (SCAN_RESULTS_AVAILABLE_ACTION
         * is a broadcast → main-thread onReceive; executor-taking
         * registrations otherwise). Without this, listeners run on the
         * supplicant monitor thread — views are not thread-safe and the
         * listener snapshot races onDestroyView. The Handler is built
         * lazily on first dispatch: the main looper exists only after App
         * bootstrap, so a file-scope static would bind a nullptr looper. */
        wifi.setEventDispatcher([](std::function<void()> runnable) {
            static cdroid::Handler* const main =
                    new cdroid::Handler(cdroid::Looper::getMainLooper());
            main->post(runnable);
        });
        wifi.initialize();
        /* Listener slots (CallbackBase typedefs — lambdas capturing this,
         * registered as copies). */
        /* Each slot captures the liveness token (not just this): the guard
         * must be readable after the fragment is deleted — a purge path can
         * skip onDestroyView, and the listener stays registered on a dead
         * object until the next notify retires it via the token. */
        mNetworkStateListener = [this, alive = mAlive](const cdroid::WifiInfo&) {
            if (!alive->load()) return;
            onNetworkStateChanged();
        };
        mScanResultsListener = [this, alive = mAlive] {
            if (!alive->load()) return;
            onScanResultsAvailable();
        };
        mWifiStateListener = [this, alive = mAlive](int wifiState) {
            if (!alive->load()) return;
            onWifiStateChanged(wifiState);
        };
        wifi.addNetworkStateListener(mNetworkStateListener);
        wifi.addScanResultsListener(mScanResultsListener);
        wifi.addWifiStateListener(mWifiStateListener);

        mState = (cdroid::TextView*)view->findViewById(printerdemo::R::id::tv_wifi_state);
        mDetail = (cdroid::TextView*)view->findViewById(printerdemo::R::id::tv_wifi_detail);
        mList = (cdroid::LinearLayout*)view->findViewById(printerdemo::R::id::list_wifi);
        if (cdroid::Button* scan = (cdroid::Button*)view->findViewById(printerdemo::R::id::btn_scan)) {
            scan->setOnClickListener([this](cdroid::View&){ doScan(); });
        }
        if (cdroid::Button* disc = (cdroid::Button*)view->findViewById(printerdemo::R::id::btn_disconnect)) {
            disc->setOnClickListener([](cdroid::View&){ WifiManager::getInstance().disconnect(); });
        }
        if (cdroid::Switch* sw = (cdroid::Switch*)view->findViewById(printerdemo::R::id::sw_wifi)) {
            mSwitch = sw;
            sw->setChecked(wifi.isWifiEnabled());
            sw->setOnCheckedChangeListener([this](cdroid::CompoundButton&, bool on){
                if (mSyncingSwitch) return;   /* programmatic setChecked echo */
                if (!WifiManager::getInstance().setWifiEnabled(on)) {
                    /* failed toggle: roll the knob back to the real state —
                     * no state event fires on failure, so we correct here */
                    mSyncingSwitch = true;
                    if (mSwitch) mSwitch->setChecked(WifiManager::getInstance().isWifiEnabled());
                    mSyncingSwitch = false;
                }
            });
        }
        doScan();
    }

    void onDestroyView() override {
        detach();
        cdroid::Fragment::onDestroyView();
    }

    ~WifiFragment() override {
        /* detach() in onDestroyView covers the normal path; a FragmentManager
         * purge can delete the fragment WITHOUT onDestroyView, leaving the
         * listeners registered on a dead object (soak48h r3). The destructor
         * always runs and the members are still valid here — REMOVE the
         * listeners (root fix) and flip the token (belt for entries already
         * captured into an in-flight closure). The connect dialog is ours
         * too (caller-owns contract — see connectTo); dismiss first so the
         * window stack is freed, then the shell. */
        detach();
        if (mConnectDialog != nullptr) mConnectDialog->dismiss();
        delete mConnectDialog;
    }

    // --- WifiManager listener handlers (monitor/app threads; forwarded
    //     from the slot members wired in onViewCreated) ----------------------
    void onNetworkStateChanged() {
        if (!mAlive->load()) return;
        wifiUiHandler().post([this, alive = mAlive]{ if (alive->load()) { refreshStatus(); refreshConnectedRow(); } });
    }

    void onScanResultsAvailable() {
        if (!mAlive->load()) return;
        wifiUiHandler().post([this, alive = mAlive]{ if (alive->load()) refreshList(); });
    }

    void onWifiStateChanged(int wifiState) {
        if (!mAlive->load()) return;
        wifiUiHandler().post([this, alive = mAlive, wifiState]{
            if (!alive->load()) return;
            mSyncingSwitch = true;   /* keep the echo out of the toggle handler */
            if (mSwitch) mSwitch->setChecked(wifiState == WifiManager::WIFI_STATE_ENABLED);
            mSyncingSwitch = false;
            refreshStatus();
        });
    }

private:
    void detach() {
        mAlive->store(false);
        WifiManager& wifi = WifiManager::getInstance();
        wifi.removeNetworkStateListener(mNetworkStateListener);
        wifi.removeScanResultsListener(mScanResultsListener);
        wifi.removeWifiStateListener(mWifiStateListener);
    }

    void doScan() {
        if (mDetail) mDetail->setText(getContext()->getString(printerdemo::R::string::scan_scanning));
        WifiManager::getInstance().startScan();
        wifiUiHandler().postDelayed([this, alive = mAlive]{ if (alive->load()) refreshList(); }, 2500);
        refreshStatus();
    }

    void refreshStatus() {
        WifiManager& wifi = WifiManager::getInstance();
        if (!wifi.isWifiEnabled()) {
            if (mState) mState->setText(getContext()->getString(printerdemo::R::string::wifi_off));
            if (mDetail) mDetail->setText("");
            return;
        }
        cdroid::WifiInfo info = wifi.getConnectionInfo();
        const std::string ssid = unquoted(info.getSSID());
        /* SSID validity is the display signal: roaming keeps the SSID with a
         * live lease, and a COMPLETED-only gate would flap the card through
         * every SCANNING/ASSOCIATING event. */
        const bool connected = !ssid.empty() && ssid != WifiManager::UNKNOWN_SSID;
        if (mState) {
            mState->setText(connected ? getContext()->getString(printerdemo::R::string::wifi_connected_to, {ssid})
                                      : getContext()->getString(printerdemo::R::string::wifi_not_connected));
        }
        if (!mDetail) return;
        if (!connected) {
            /* Placeholder values (INVALID_RSSI, empty BSSID, -1 MHz, the
             * 02:00.. default MAC) must not reach the screen — they belong
             * to association-time snapshots. */
            mDetail->setText("");
            return;
        }
        std::string detail;
        if (info.getRssi() != cdroid::WifiInfo::INVALID_RSSI)
            detail += getContext()->getString(printerdemo::R::string::wifi_signal) + std::to_string(info.getRssi()) + " dBm   ";
        detail += getContext()->getString(printerdemo::R::string::wifi_state) + cdroid::SupplicantState::toString(info.getSupplicantState());
        if (const uint32_t ip = (uint32_t)info.getIpAddress())
            detail += "   IP " + cdroid::DhcpInfo::intToStr((int) ip);
        if (!info.getBSSID().empty())
            detail += "\nBSSID " + info.getBSSID();
        if (info.getFrequency() > 0)
            detail += "   " + std::to_string(info.getFrequency()) + " MHz";
        if (!info.getMacAddress().empty() && info.getMacAddress() != "02:00:00:00:00:00")
            detail += "\nMAC " + info.getMacAddress();
        mDetail->setText(detail);
    }

    // Mark the connected network's row in the scan list.
    void refreshConnectedRow() { refreshList(); }

    void refreshList() {
        if (mList == nullptr) return;
        refreshStatus();
        /* Removal does NOT delete (the port's removal-keeps-ownership
         * convention): this page news every row TextView, so it owns them —
         * collect, detach, then free, or each refresh leaks the whole old
         * list (vg: 2KB+ direct per churn, the biggest wifi-page family). */
        std::vector<cdroid::View*> oldRows;
        for (int i = 0; i < mList->getChildCount(); i++) {
            oldRows.push_back(mList->getChildAt(i));
        }
        mList->removeAllViews();
        for (cdroid::View* row : oldRows) delete row;
        cdroid::Context* ctx = getContext();

        const std::vector<ScanResult> results = WifiManager::getInstance().getScanResults();
        if (results.empty()) {
            auto* empty = new cdroid::TextView(ctx);
            empty->setText(getContext()->getString(printerdemo::R::string::wifi_no_results));
            empty->setTextSize(13);
            empty->setPadding(28, 20, 28, 20);
            mList->addView(empty);
            return;
        }
        // Strongest first.
        std::vector<ScanResult> sorted(results);
        std::sort(sorted.begin(), sorted.end(),
                  [](const ScanResult& a, const ScanResult& b){ return a.level > b.level; });
        const std::string cur = unquoted(WifiManager::getInstance().getConnectionInfo().getSSID());
        for (const ScanResult& r : sorted) {
            const std::string ssid = unquoted(r.SSID);
            if (ssid.empty()) continue;   // hidden APs — out of scope for the trial
            auto* row = new cdroid::TextView(ctx);
            row->setText((ssid == cur ? "✓ " : "") + ssid
                         + (isSecured(r.capabilities) ? "  🔒" : "")
                         + "   " + std::to_string(r.level) + " dBm");
            row->setTextSize(15);
            row->setPadding(28, 22, 28, 22);
            row->setClickable(true);
            // Copy what the click needs — the ScanResult itself outlives the loop.
            const std::string ssidCopy = ssid;
            const bool secured = isSecured(r.capabilities);
            row->setOnClickListener([this, ssidCopy, secured](cdroid::View&){
                connectTo(ssidCopy, secured);
            });
            mList->addView(row);
        }
    }

    /* connect() answers through the ActionListener synchronously on the
     * caller (UI) thread, so a stack-local value is enough. */
    WifiManager::ActionListener connectListener() {
        WifiManager::ActionListener listener;
        /* connect() answers synchronously today; guard anyway — the async
         * connect flow is a declared TODO and would outlive the fragment. */
        listener.onSuccess = [this, alive = mAlive] { if (alive->load()) toast(getContext()->getString(printerdemo::R::string::wifi_connected)); };
        listener.onFailure = [this, alive = mAlive](int) { if (alive->load()) toast(getContext()->getString(printerdemo::R::string::wifi_connect_failed)); };
        return listener;
    }

    void connectTo(const std::string& ssid, bool secured) {
        WifiConfiguration config;
        config.SSID = quoted(ssid);
        if (!secured) {
            WifiManager::getInstance().connect(config, connectListener());
            toast(getContext()->getString(printerdemo::R::string::wifi_connecting, {ssid}));
            return;
        }
        cdroid::Context* ctx = getContext();
        auto* input = new cdroid::EditText(ctx);
        input->setHint(ctx->getString(printerdemo::R::string::wifi_password));
        /* The port's Dialog contract is caller-owns (AOSP leans on GC):
         * Builder::show() returns the dialog, and dropping it leaked one
         * AlertController per secured-row tap (vg pd30: all 4 definite-lost
         * blocks). Retire any predecessor (dismiss first: only
         * dismiss()->close() frees the window stack) and hold the new one
         * until the next connect or teardown. */
        if (mConnectDialog != nullptr) mConnectDialog->dismiss();
        delete mConnectDialog;
        mConnectDialog = cdroid::AlertDialog::Builder(ctx)
            .setTitle(ctx->getString(printerdemo::R::string::wifi_connecting, {ssid}))
            .setView(input)
            .setPositiveButton(ctx->getString(printerdemo::R::string::common_connect), [this, alive = mAlive, input, ssid](cdroid::DialogInterface&, int){
                /* The dialog outlives the fragment: a purge/destroy while it
                 * is up must retire the connect, not run on freed memory. */
                if (!alive->load()) return;
                const std::string psk = input->getText();
                WifiConfiguration cfg;
                cfg.SSID = quoted(ssid);
                cfg.preSharedKey = quoted(psk);
                WifiManager::getInstance().connect(cfg, connectListener());
                toast(getContext()->getString(printerdemo::R::string::wifi_connecting, {ssid}));
            })
            .setNegativeButton(ctx->getString(printerdemo::R::string::common_cancel), [](cdroid::DialogInterface&, int){})
            .show();
    }

    void toast(const std::string& text) {
        if (cdroid::Context* ctx = getContext())
            cdroid::Toast::makeText(ctx, text, cdroid::Toast::LENGTH_SHORT)->show();
    }

    /* Liveness TOKEN: the shared_ptr control block outlives the object, so
     * listener copies can test aliveness after the fragment is deleted. */
    std::shared_ptr<std::atomic<bool>> mAlive = std::make_shared<std::atomic<bool>>(false);
    /** The connect-password dialog (caller-owns contract; see connectTo). */
    cdroid::AlertDialog* mConnectDialog = nullptr;
    WifiManager::NetworkStateListener mNetworkStateListener;
    WifiManager::ScanResultsListener mScanResultsListener;
    WifiManager::WifiStateListener mWifiStateListener;
    cdroid::Switch* mSwitch = nullptr;   /* cached like mState/mDetail/mList */
    /* Set while the WifiStateListener drives setChecked, so the toggle
     * handler ignores the resulting change-callback echo. */
    bool mSyncingSwitch = false;
    cdroid::View* mRoot = nullptr;
    cdroid::TextView* mState = nullptr;
    cdroid::TextView* mDetail = nullptr;
    cdroid::LinearLayout* mList = nullptr;
};

REGISTER_FRAGMENT(WifiFragment);
