/*! Network & internet screen (cdnet): wifi status/picker/details, ethernet. */
#include "settingsfragment.h"
#include <connectivitymanager.h>
#include <preference/switchpreference.h>
#include <preference/edittextpreference.h>
#include <preference/listpreference.h>
#include <ethernet/ethernetmanager.h>
#include <dhcpinfo.h>
#include <ipconfiguration.h>
#include <widget/internal_R.h>  // internal::R::attr::textColorPrimary (themed row text)
#include <wifi/scanresult.h>
#include <wifi/wifiinfo.h>
#include <wifi/wificonfiguration.h>
#include <bluetoothadapter.h>
#include <bluetoothpan.h>
#include <app/alertdialog.h>
#include <widget/toast.h>
#include <widget/textview.h>
#include <content/typedvalue.h>
#include <porting/cdlog.h>
#include <core/app.h>

using namespace cdroid;  // the app code uses bare framework names

// --- Network & internet screen (cdnet) --------------------------------------

std::string SettingsFragment::ipToString(uint32_t ip) {
    if (!ip) return std::string();
    // WifiInfo's int is little-endian packed (AOSP): first octet = low byte.
    return std::to_string(ip & 0xff) + "." + std::to_string((ip >> 8) & 0xff)
         + "." + std::to_string((ip >> 16) & 0xff) + "." + std::to_string((ip >> 24) & 0xff);
}

std::string SettingsFragment::networkDetailsText() {
    std::string text;
    cdroid::NetworkInfo ni =
        cdroid::ConnectivityManager::getInstance().getActiveNetworkInfo();
    text += "活动网络: " + (ni.isConnected() ? ni.getTypeName() + " 已连接"
                                             : ni.getTypeName() + " 未连接");
    if (!ni.getExtraInfo().empty()) text += "  (" + ni.getExtraInfo() + ")";
    text += "\n";

    cdroid::WifiManager& wifi = cdroid::WifiManager::getInstance();
    text += std::string("\nWi-Fi  ") + (wifi.isWifiEnabled() ? "开" : "关");
    if (wifi.isWifiEnabled()) {
        cdroid::WifiInfo info = wifi.getConnectionInfo();
        const std::string ip = ipToString((uint32_t)info.getIpAddress());
        const std::string ssid = info.getSSID();
        text += std::string("\n  IP ") + (ip.empty() ? "未获取" : ip)
              + "   信号 " + std::to_string(info.getRssi()) + " dBm"
              + "\n  BSSID " + info.getBSSID()
              + "   MAC " + info.getMacAddress();
        if (!ssid.empty()) text += "\n  SSID " + ssid;
    }

    cdroid::EthernetManager& em = cdroid::EthernetManager::getInstance();
    const std::vector<std::string> ifaces = em.getAvailableInterfaces();
    text += "\n以太网";
    if (ifaces.empty()) {
        text += "\n  (无可用接口)";
    } else {
        for (const std::string& iface : ifaces) {
            const cdroid::DhcpInfo d = em.getDhcpInfo(iface);
            const std::string ip = cdroid::DhcpInfo::intToStr(d.ipAddress);
            text += "\n  " + iface + (em.isAvailable(iface) ? "  up" : "  down")
                  + "\n    IP " + (ip.empty() || ip == "0.0.0.0" ? "未获取" : ip)
                  + "  掩码 " + cdroid::DhcpInfo::intToStr(d.netmask)
                  + "  网关 " + cdroid::DhcpInfo::intToStr(d.gateway)
                  + "\n    DNS " + cdroid::DhcpInfo::intToStr(d.dns1)
                  + (d.dns2 ? (" / " + cdroid::DhcpInfo::intToStr(d.dns2)) : std::string())
                  + "  服务器 " + cdroid::DhcpInfo::intToStr(d.serverAddress)
                  + "  租约 " + std::to_string(d.leaseDuration) + "s";
        }
    }
    return text;
}

void SettingsFragment::onNetworkStateChanged(const cdroid::WifiInfo&) {
    // Arrives on the main looper (EventDispatcher seam); the hop below is
    // belt-and-suspenders against a future registration before the seam.
    if (!mNetAlive->load()) return;
    static cdroid::Handler sNetHandler(cdroid::Looper::getMainLooper());
    // Capture the lifetime token, not just this: a lambda already queued
    // when the fragment is destroyed must not dereference it.
    sNetHandler.post([this, alive = mNetAlive]{
        if (!alive->load()) return;
        refreshWifiStatus();
        refreshIpSummary();
    });
}

void SettingsFragment::onResume() {
    PreferenceFragment::onResume();
    /* Start the scan pulse only on the network screen (the key guard mirrors
     * setupNetworkScreen's). AOSP Settings does the same: scan while the
     * Wi-Fi page shows, stop when it doesn't. */
    if (findPreference("wifi_enabled") != nullptr && mScanPulse == nullptr) {
        mScanPulse = new cdroid::Handler(cdroid::Looper::getMainLooper());
        /* Self-rescheduling via the MEMBER Runnable: the closure captures
         * only this + the alive token (by value, the file's closure idiom),
         * and re-arms by re-posting mScanPulseFn — never a local. (The
         * original captured a resume-frame local by reference and copied
         * the std::function out of the dead frame on every re-arm: wild
         * _M_manager call ~15s later, the board auto-test crash.) */
        mScanPulseFn = [this, alive = mNetAlive]() {
            if (!alive->load()) return;
            cdroid::WifiManager::getInstance().startScan();
            if (mScanPulse != nullptr) mScanPulse->postDelayed(mScanPulseFn, 15000);
        };
        mScanPulse->postDelayed(mScanPulseFn, 15000);
    }
}

void SettingsFragment::stopScanPulse() {
    if (mScanPulse == nullptr) return;   // idempotent: onPause + dtor both call
    mScanPulse->removeCallbacksAndMessages(nullptr);
    delete mScanPulse;
    mScanPulse = nullptr;
}

void SettingsFragment::onPause() {
    PreferenceFragment::onPause();
    stopScanPulse();
}

void SettingsFragment::setupNetworkScreen() {
    mNetAlive->store(true);
    // Bluetooth tethering row (AOSP BluetoothTetherPreferenceController):
    // the switch drives start/stopTethering(TETHERING_BLUETOOTH), which
    // provisions the bt-pan bridge/DHCP/NAT data plane (Tethering/netd half,
    // ConnectivityManager) and enables the BNEP NAP server through the
    // enabler seam below (PanService half, BluetoothPan).
    if (auto* tether = dynamic_cast<cdroid::SwitchPreference*>(
            findPreference("bluetooth_tethering"))) {
        const bool btOn = cdroid::BluetoothAdapter::getDefaultAdapter().isEnabled();
        cdroid::BluetoothPan* pan = nullptr;
        cdroid::BluetoothProfile::ServiceListener getter;
        getter.onServiceConnected = [&pan](int, cdroid::BluetoothProfile* proxy) {
            pan = (cdroid::BluetoothPan*)proxy;
        };
        if (cdroid::BluetoothAdapter::getDefaultAdapter().getProfileProxy(
                getter, cdroid::BluetoothProfile::PAN) && pan != nullptr) {
            mBtPan = pan;
            // Wire the Tethering<->PanService seam (in-process stand-in for
            // the AOSP binder hop between the two stacks).
            cdroid::ConnectivityManager::setBluetoothPanEnabler(
                    [pan](bool enabled) { return pan->setBluetoothTethering(enabled); });
            tether->setEnabled(btOn);
            tether->setChecked(mBtPan->isTetheringOn());
            refreshTetheringSummary();
            tether->setOnPreferenceChangeListener(
                    [this](cdroid::Preference&, const nonstd::any& newValue) {
                const bool on = nonstd::any_cast<bool>(newValue);
                auto& cm = cdroid::ConnectivityManager::getInstance();
                const bool ok = on ? cm.startTethering(
                                cdroid::ConnectivityManager::TETHERING_BLUETOOTH)
                                   : cm.stopTethering(
                                cdroid::ConnectivityManager::TETHERING_BLUETOOTH);
                if (!ok) {
                    cdroid::Context* c = requireContext();
                    if (c != nullptr) {
                        cdroid::Toast::makeText(c,
                                "蓝牙网络共享开关失败(桥/DHCP/NAT 或 BNEP 注册)",
                                cdroid::Toast::LENGTH_SHORT)->show();
                    }
                }
                refreshTetheringSummary();
                return ok;
            });
        }
    }
    // The transport binds the library default (SupplicantClient::
    // defaultCtrlPath: WPA_CTRL_PATH if set, else the system socket) and
    // starts the event pump; idempotent.
    cdroid::WifiManager& wifi = cdroid::WifiManager::getInstance();
    /* Executor seam (same as printerdemo/wifi_fragment.cc) — install BEFORE
     * initialize(): the pump's first event must not dispatch inline, and the
     * listeners below must not run on the supplicant monitor / netlink
     * threads (the dispatch-time snapshot race with onDestroy is the crash
     * class the seam closes). The Handler is built lazily on first dispatch:
     * the main looper exists only after App bootstrap. */
    wifi.setEventDispatcher([](std::function<void()> runnable) {
        static cdroid::Handler* const main =
                new cdroid::Handler(cdroid::Looper::getMainLooper());
        main->post(runnable);
    });
    wifi.initialize();
    /* Capture the liveness token in the SLOT itself: reaching into `this`
     * to read mNetAlive already dereferences the fragment (a purge path can
     * skip onDestroy and leave the listener registered on a dead object). */
    mWifiNetworkListener = [this, alive = mNetAlive](const cdroid::WifiInfo& info) {
        if (!alive->load()) return;
        onNetworkStateChanged(info);
    };
    wifi.addNetworkStateListener(mWifiNetworkListener);
    ensureBluetoothCallbacks();
    if (wifi.isWifiEnabled()) wifi.startScan();   // warm the scan cache

    if (auto* sw = dynamic_cast<cdroid::SwitchPreference*>(findPreference("wifi_enabled"))) {
        sw->setChecked(wifi.isWifiEnabled());
        sw->setOnPreferenceChangeListener(
                [this](cdroid::Preference&, const nonstd::any& newValue) {
            cdroid::WifiManager& wifi = cdroid::WifiManager::getInstance();
            const bool on = nonstd::any_cast<bool>(newValue);
            wifi.setWifiEnabled(on);
            /* The module-phase setWifiEnabled(true) only re-attaches the
             * supplicant client; an explicit DISCONNECT leaves the daemon
             * idle (wpa does not auto-reconnect), so drive the network
             * selection ourselves — the AOSP framework does this in
             * ClientModeImpl when the radio comes back up. */
            if (on) { wifi.reconnect(); wifi.startScan(); }
            refreshWifiStatus();
            refreshIpSummary();
            return true;
        });
    }
    if (cdroid::Preference* pick = findPreference("wifi_pick")) {
        pick->setOnPreferenceClickListener([this](cdroid::Preference&) {
            showWifiPicker();
            return true;
        });
    }
    if (cdroid::Preference* ip = findPreference("ip_address")) {
        ip->setOnPreferenceClickListener([this](cdroid::Preference&) {
            showNetworkDetails();
            return true;
        });
    }
    refreshWifiStatus();
    refreshIpSummary();
    buildEthernetSection();
}

void SettingsFragment::refreshWifiStatus() {
    cdroid::Preference* status = findPreference("wifi_status");
    if (status == nullptr) return;
    cdroid::WifiManager& wifi = cdroid::WifiManager::getInstance();
    if (!wifi.isWifiEnabled()) { status->setSummary("Off"); return; }
    cdroid::WifiInfo info = wifi.getConnectionInfo();
    const std::string ssid = info.getSSID();
    if (ssid.empty() || ssid == cdroid::WifiManager::UNKNOWN_SSID) {
        status->setSummary("未连接");
        return;
    }
    const std::string ip = ipToString((uint32_t)info.getIpAddress());
    status->setSummary(ssid + "  " + std::to_string(info.getRssi()) + " dBm  "
                       + (ip.empty() ? "IP 未获取" : ip));
}

void SettingsFragment::refreshIpSummary() {
    cdroid::Preference* p = findPreference("ip_address");
    if (p == nullptr) return;
    cdroid::NetworkInfo ni =
        cdroid::ConnectivityManager::getInstance().getActiveNetworkInfo();
    if (!ni.isConnected()) { p->setSummary("未连接"); return; }
    if (ni.getType() == cdroid::ConnectivityManager::TYPE_WIFI) {
        const std::string ip = ipToString((uint32_t)cdroid::WifiManager::getInstance()
                                              .getConnectionInfo().getIpAddress());
        p->setSummary("Wi-Fi · " + (ip.empty() ? "IP 未获取" : ip));
    } else if (ni.getType() == cdroid::ConnectivityManager::TYPE_ETHERNET) {
        std::string s = "以太网";
        cdroid::EthernetManager& em = cdroid::EthernetManager::getInstance();
        for (const std::string& iface : em.getAvailableInterfaces()) {
            const std::string ip =
                cdroid::DhcpInfo::intToStr(em.getDhcpInfo(iface).ipAddress);
            if (!ip.empty() && ip != "0.0.0.0") { s += " · " + ip; break; }
        }
        p->setSummary(s);
    } else {
        p->setSummary(ni.getTypeName());
    }
}

void SettingsFragment::showWifiPicker() {
    cdroid::Context* ctx = requireContext();
    if (ctx == nullptr) return;
    std::vector<cdroid::ScanResult> results =
        cdroid::WifiManager::getInstance().getScanResults();
    std::sort(results.begin(), results.end(),
              [](const cdroid::ScanResult& a, const cdroid::ScanResult& b) {
                  return a.level > b.level;
              });
    // Hidden APs (empty SSID) are out of scope for the trial.
    std::vector<cdroid::ScanResult> kept;
    for (const cdroid::ScanResult& r : results) if (!r.SSID.empty()) kept.push_back(r);
    if (kept.empty()) {
        // The supplicant's cache can be empty (fresh daemon, or the ctrl
        // connection just recovered) — fire a scan so the retry has data.
        cdroid::WifiManager::getInstance().startScan();
        cdroid::Toast::makeText(ctx, "无扫描结果,已触发扫描,请稍后重试",
                                cdroid::Toast::LENGTH_SHORT)->show();
        return;
    }

    // Rows built in code (the same shape the printerdemo Wi-Fi page uses):
    // one TextView per ScanResult, wired for the connect flow below.
    auto* list = new cdroid::LinearLayout(ctx);
    list->setOrientation(cdroid::LinearLayout::VERTICAL);
    cdroid::AlertDialog* dialog = cdroid::AlertDialog::Builder(ctx)
        .setTitle("选择网络")
        .setView(list)
        .setNegativeButton("取消", [](cdroid::DialogInterface&, int) {})
        .create();
    // OWNER-MANAGED DIALOG, shown only AFTER all rows are attached: the
    // CDROID dialog window sizes to the content at show() and does not grow
    // when children land later — rows added post-show measured with a
    // one-row budget (row#1 48px, rows #2..#7 AT_MOST(0) = 0px), the
    // "single empty row" picker. (AOSP relayouts grown content; that
    // framework gap is tracked separately.)
    /* Rows must carry the DIALOG's theme, not the fragment's: on a dark app
     * theme the fragment-context textColorPrimary is white, while this
     * AlertDialog resolves the light dialogTheme — rows built with the
     * fragment ctx rendered white-on-white (the "blank picker"). */
    cdroid::Context* dctx = dialog->getContext();
    for (const cdroid::ScanResult& r : kept) {
        const bool secured = r.capabilities.find("WPA") != std::string::npos
                          || r.capabilities.find("WEP") != std::string::npos
                          || r.capabilities.find("SAE") != std::string::npos;
        auto* row = new cdroid::TextView(dctx);
        row->setText(r.SSID + (secured ? "  🔒" : "") + "   "
                     + std::to_string(r.level) + " dBm");
        /* Code-built TextViews carry no textAppearance, and the theme chain
         * is of no help here either: Theme.Dialog inherits the dark base,
         * so textColorPrimary resolves WHITE while the panel paints light
         * (invisible rows), and on this tree textColorPrimaryInverse ALSO
         * resolves 0xFFFFFFFF (field-probed). The dialog-context TextView
         * DEFAULT color renders dark on the light panel (bisected on the
         * x64 repro: rows without setTextColor painted, themed ones did
         * not) — so set nothing. Framework fix (Theme.Dialog text attrs)
         * stays on the theming backlog. */
        row->setTextSize(15);
        row->setPadding(48, 28, 48, 28);
        row->setClickable(true);
        row->setOnClickListener([this, r, secured, dialog](cdroid::View&) {
            dialog->dismiss();  // the showAutoDelete listener frees it
            cdroid::WifiConfiguration cfg;
            cfg.SSID = "\"" + r.SSID + "\"";
            if (!secured) {
                /* ActionListener is a value-typed listener now (const ref +
                 * function slots): an empty one is the old null-listener
                 * no-op. */
                cdroid::WifiManager::getInstance().connect(cfg,
                        cdroid::WifiManager::ActionListener());
                cdroid::Toast::makeText(requireContext(), "连接 " + r.SSID + " …",
                                        cdroid::Toast::LENGTH_SHORT)->show();
                return;
            }
            cdroid::Context* c = requireContext();
            if (c == nullptr) return;
            auto* input = new cdroid::EditText(c);
            input->setHint("密码");
            showAutoDelete(cdroid::AlertDialog::Builder(c)
                .setTitle("连接 " + r.SSID)
                .setView(input)
                .setPositiveButton("连接",
                    [this, input, cfg](cdroid::DialogInterface&, int) {
                    cdroid::WifiConfiguration withPsk = cfg;
                    withPsk.preSharedKey = "\"" + std::string(input->getText()) + "\"";
                    cdroid::WifiManager::getInstance().connect(withPsk,
                            cdroid::WifiManager::ActionListener());
                    cdroid::Toast::makeText(requireContext(), "连接 …",
                                            cdroid::Toast::LENGTH_SHORT)->show();
                })
                .setNegativeButton("取消", [](cdroid::DialogInterface&, int) {})
                .create());
        });
        list->addView(row);
    }
    showAutoDelete(dialog);   // shows the fully-populated dialog (frees on dismiss)
}

void SettingsFragment::showNetworkDetails() {
    cdroid::Context* ctx = requireContext();
    if (ctx == nullptr) return;
    auto* dialog = cdroid::AlertDialog::Builder(ctx)
        .setTitle("网络详情")
        .setPositiveButton("确定", [](cdroid::DialogInterface&, int) {})
        .create();
    /* Same dialog-theme rule as the Wi-Fi picker rows: build the body with
     * the dialog's themed context or the text renders invisible on the
     * light dialog surface under a dark app theme. */
    cdroid::Context* dctx = dialog->getContext();
    auto* body = new cdroid::TextView(dctx);
    body->setText(networkDetailsText());
    body->setTextSize(13);
    body->setPadding(48, 36, 48, 8);
    /* Same as the picker rows: both textColorPrimary and
     * textColorPrimaryInverse resolve white in this theme chain — the
     * TextView default color is the only dark-on-light choice that works. */
    auto* scroll = new cdroid::ScrollView(dctx);
    scroll->addView(body);
    dialog->setView(scroll);
    showAutoDelete(dialog);
}

void SettingsFragment::buildEthernetSection() {
    cdroid::PreferenceScreen* screen = getPreferenceScreen();
    if (screen == nullptr) return;
    cdroid::EthernetManager& em = cdroid::EthernetManager::getInstance();
    const std::vector<std::string> ifaces = em.getAvailableInterfaces();
    if (ifaces.empty()) return;   // no ethernet section without interfaces
    cdroid::Context& ctx = *requireContext();

    for (const std::string& iface : ifaces) {
        auto* cat = new cdroid::PreferenceCategory(ctx);
        cat->setKey("eth_cat_" + iface);
        cat->setTitle("以太网 " + iface);
        screen->addPreference(cat);

        auto* status = new cdroid::Preference(ctx);
        status->setKey("eth_status_" + iface);
        status->setTitle("状态");
        status->setSelectable(false);
        const cdroid::DhcpInfo d = em.getDhcpInfo(iface);
        status->setSummary(std::string(em.isAvailable(iface) ? "up" : "down")
                + "  IP " + cdroid::DhcpInfo::intToStr(d.ipAddress)
                + "  掩码 " + cdroid::DhcpInfo::intToStr(d.netmask)
                + "  网关 " + cdroid::DhcpInfo::intToStr(d.gateway));
        cat->addPreference(status);

        auto* mode = new cdroid::ListPreference(ctx);
        mode->setKey("eth_mode_" + iface);
        mode->setTitle("IP 模式");
        mode->setEntries({"DHCP", "静态"});
        mode->setEntryValues({"dhcp", "static"});
        mode->setValue(em.getConfiguration(iface).getIpAssignment()
                       == cdroid::IpConfiguration::IpAssignment::STATIC ? "static" : "dhcp");
        mode->setSummary(mode->getValue() == "static" ? "静态" : "DHCP");
        cat->addPreference(mode);

        static const char* kTitles[5] = {"IP 地址(静态)", "前缀长度", "网关", "DNS 1", "DNS 2"};
        static const char* kHints[5]   = {"192.168.1.10", "24", "192.168.1.1", "192.168.1.1", "8.8.8.8"};
        cdroid::EditTextPreference* fields[5];
        for (int i = 0; i < 5; i++) {
            fields[i] = new cdroid::EditTextPreference(ctx);
            fields[i]->setKey("eth_" + iface + "_f" + std::to_string(i));
            fields[i]->setTitle(kTitles[i]);
            fields[i]->setText("");
            fields[i]->setSummary(std::string("如 ") + kHints[i]);
            cat->addPreference(fields[i]);
        }

        auto* apply = new cdroid::Preference(ctx);
        apply->setKey("eth_apply_" + iface);
        apply->setTitle("应用配置");
        cdroid::ListPreference* m = mode;
        cdroid::EditTextPreference* fip = fields[0];
        cdroid::EditTextPreference* fpx = fields[1];
        cdroid::EditTextPreference* fgw = fields[2];
        cdroid::EditTextPreference* fd1 = fields[3];
        cdroid::EditTextPreference* fd2 = fields[4];
        apply->setOnPreferenceClickListener(
                [this, iface, m, fip, fpx, fgw, fd1, fd2](cdroid::Preference&) {
            cdroid::IpConfiguration cfg;
            if (m->getValue() == "static") {
                cdroid::StaticIpConfiguration sc;
                sc.setIpAddress(cdroid::LinkAddress(fip->getText() + "/" + fpx->getText()));
                sc.setGateway(fgw->getText());
                std::vector<std::string> dns;
                if (!fd1->getText().empty()) dns.push_back(fd1->getText());
                if (!fd2->getText().empty()) dns.push_back(fd2->getText());
                sc.setDnsServers(dns);
                cfg.setStaticIpConfiguration(sc);
                cfg.setIpAssignment(cdroid::IpConfiguration::IpAssignment::STATIC);
            } else {
                cfg.setIpAssignment(cdroid::IpConfiguration::IpAssignment::DHCP);
            }
            cfg.setProxySettings(cdroid::IpConfiguration::ProxySettings::NONE);
            cdroid::EthernetManager::getInstance().setConfiguration(iface, cfg);
            cdroid::Toast::makeText(requireContext(),
                    "已下发 " + iface + " 配置(接口写操作需要相应权限)",
                    cdroid::Toast::LENGTH_SHORT)->show();
            return true;
        });
        cat->addPreference(apply);
    }
}
