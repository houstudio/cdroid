/* Port of android.net.wifi.WifiManager (android-36), wpa_ctrl backed on
 * Linux, framework WifiManager through the JNI translator on Android. */
#include <wifi/wifimanager.h>

/* fprintf shim (SupplicantClient's own logging face): keeps the Linux
 * backend free of a cdlog dependency for these two radio diagnostics. */
#define WIFI_LOGI(...) do { fprintf(stdout, "WifiManager: " __VA_ARGS__); fprintf(stdout, "\n"); } while (0)

#ifdef __ANDROID__
#include <wifi/wifijni.h>   /* the transport seam's Android half */
#else
#include <core/looper.h>    /* default EventDispatcher: the main Looper */
#include <core/handler.h>
#include <wifi/nl80211radio.h>   /* rtnetlink IFF_UP behind setWifiEnabled */
#endif

#include <ifaddrs.h>
#include <netinet/in.h>
#include <arpa/inet.h>   // inet_ntop (wpa_control sockaddr dump)
#include <sys/stat.h>
#include <unistd.h>

#include <ipapplicator.h>
#include <dhcpserver.h>
#include <wifi/softapconfigstore.h>

#include <algorithm>
#include <thread>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <fcntl.h>
#include <random>

#include <wifi/wparesponseparser.h>
#include <linkaddress.h>
#include <wpa_ctrl.h>   /* WPA_EVENT_* (canonical event spellings) */

/* wpa_ctrl.h also defines INTERFACE_ENABLED/INTERFACE_DISABLED *event*
 * macros that collide with the SupplicantState enumerators of the same
 * name; the macros are unused here (the vendored header stays untouched). */
#undef INTERFACE_ENABLED
#undef INTERFACE_DISABLED

namespace cdroid {

/* android-36 keeps these private inside WifiManager. */
static constexpr int MIN_RSSI = -100;
static constexpr int MAX_RSSI = -55;
/* Framework signal bins (WifiService RSSI_LEVELS). */
static constexpr int RSSI_LEVELS = 5;
static constexpr int POLL_RSSI_INTERVAL_MS = 3000;

/* GET_NETWORK variables mirrored into a WifiConfiguration. */
static const char* const kNetworkVariables[] = {
    "ssid", "bssid", "psk", "key_mgmt", "proto", "pairwise", "group",
    "auth_alg", "priority", "scan_ssid", "disabled",
};

/* The WPA_EVENT_* macros carry a trailing space (they prefix full wpa
 * messages); the parsed event name is the bare token — match by length. */
static bool eventIs(const SupplicantEvent& event, const char* wpaEvent) {
    const size_t len = strlen(wpaEvent) - 1;
    return event.name.size() == len && memcmp(event.name.data(), wpaEvent, len) == 0;
}

WifiManager& WifiManager::getInstance() {
    static WifiManager instance;
    return instance;
}

/* [AOSP executor default] Bind notifications to the cdroid main Looper via
 * ONE persistent Handler. Persistence is load-bearing twice over:
 *  - ~Handler purges the Handler's own queued messages, so a temporary
 *    Handler(looper).post(...) would REMOVE the notification before the
 *    looper drains it (every callback silently dropped);
 *  - per-call Handler construction would also mutate Looper::mHandlers
 *    (addHandler/removeHandler, unlocked) from the monitor/RSSI/DHCP/worker
 *    threads while the main thread walks the list — the crash family.
 * A persistent Handler additionally survives the exit window: ~Looper
 * nulls its mLooper/mQueue via onLooperDestroyed, so the singleton's late
 * destruction is a no-op.
 * Called from the ctor (first touch is the main thread after App bootstrap
 * in every consumer) and re-checked lazily by runOnEventThread for the
 * pre-bootstrap first-touch case. */
void WifiManager::installDefaultDispatcherIfNeeded() {
#ifndef __ANDROID__
    std::lock_guard<std::mutex> lock(mDispatcherMutex);
    if (mEventDispatcher || !mDispatchLooperBound) {
        if (mEventDispatcher) return;
    }
    if (Looper* looper = Looper::getMainLooper()) {
        mDispatchLooperBound = true;
        /* Create the Handler HERE, under the dispatcher mutex and exactly
         * once: the lambda runs on arbitrary transport threads, and its
         * old lazy `if (!mDispatchHandler) reset(...)` was an unsynchronized
         * two-thread first-event race. After this point the pointer is
         * immutable, so the lockless post below is safe. */
        mDispatchHandler.reset(new Handler(looper));
        mEventDispatcher = [this](std::function<void()> runnable) {
            mDispatchHandler->post(std::move(runnable));
        };
    }
#endif
}

WifiManager::WifiManager() {
    /* Transport event slots (EventSet + lambdas — value semantics, no
     * listener objects to own). */
    SupplicantClient::EventCallback supplicantEvents;
    supplicantEvents.onSupplicantEvent =
            [this](const SupplicantEvent& event) { onSupplicantEvent(event); };
    supplicantEvents.onSupplicantDisconnected =
            [this]() { onSupplicantDisconnected(); };
    supplicantEvents.onSupplicantReconnected =
            [this]() { onSupplicantReconnected(); };
    mClient.setEventCallback(supplicantEvents);

    HostapdClient::EventCallback hostapdEvents;
    hostapdEvents.onHostapdEvent = [this](const HostapdClient::HostapdEvent& event) {
        onHostapdEvent(event);
    };
    hostapdEvents.onHostapdDisconnected = [this]() { onHostapdDisconnected(); };
    hostapdEvents.onHostapdReconnected = [this]() { onHostapdReconnected(); };
    mHostapd.setEventCallback(hostapdEvents);

    /* Route BOTH transports' raw events through the manager's event seam
     * (runOnEventThread). Without this forward the clients dispatch inline
     * on their monitor threads: a handler that stops/joins (e.g. DHCP
     * teardown on DISCONNECTED) stalls the event pump, and a busy DGRAM
     * queue can drop a CONNECTED — the very event that arms DHCP. The
     * seam resolves the app dispatcher at call time, so a later
     * setEventDispatcher() needs no re-forward. */
    auto viaEventSeam = [this](std::function<void()> runnable) {
        runOnEventThread(std::move(runnable));
    };
    mClient.setDispatcher(viaEventSeam);
    mHostapd.setDispatcher(viaEventSeam);
#ifdef __ANDROID__
    /* No rtnetlink/nl80211 from the app sandbox: a "successful" monitor
     * socket would churn JNI refreshes on every interface flap with no
     * data behind them, and the radio dump re-pays a socket failure on
     * every getScanResults — the framework broadcasts are the only live
     * event source there. */
#else
    /* Address events drive the COMPLETED -> (has IP) CONNECTED promotion
     * the way AOSP's IpClient callback does. */
    mAddressMonitor = NetworkEventMonitor::create();
    if (mAddressMonitor && !mAddressMonitor->start(this)) {
        delete mAddressMonitor;
        mAddressMonitor = nullptr;
    }
    /* radio data plane (nl80211 dump): scan source of record, like the
     * AOSP wifi HAL; on-demand, no thread. */
    mRadioData = WifiRadioData::create();
#endif
    installDefaultDispatcherIfNeeded();
    mAsyncWorker = std::thread([this]() {
        std::function<void()> body;
        for (;;) {
            {
                std::unique_lock<std::mutex> lock(mAsyncQueueMutex);
                mAsyncQueueCond.wait(lock, [this] {
                    return mAsyncStop || !mAsyncQueue.empty();
                });
                if (mAsyncStop && mAsyncQueue.empty()) return;
                body = std::move(mAsyncQueue.front());
                mAsyncQueue.pop_front();
            }
            body();
        }
    });
}

WifiManager::~WifiManager() {
#ifndef __ANDROID__
    /* FIFO worker first: join before any member it may touch dies. Pending
     * operations at shutdown are dropped (listeners of a dying process have
     * no meaningful delivery target — AOSP drops the same way). */
    {
        std::lock_guard<std::mutex> lock(mAsyncQueueMutex);
        mAsyncStop = true;
    }
    mAsyncQueueCond.notify_all();
    if (mAsyncWorker.joinable()) mAsyncWorker.join();
    /* The empty-scan recovery chain (single slot): abort + join before any
     * member it touches dies. The latch release is the chain's last act, so
     * a joinable worker here always terminates within one 50 ms slice. */
    mScanRecoveryStop.store(true);
    if (mScanRecoveryWorker.joinable()) mScanRecoveryWorker.join();
#endif
#ifdef __ANDROID__
    WifiJniBackend::shutdown();   /* drop the receivers before anything dies */
#endif
    /* The process owns the Soft AP it started (module phase: WifiManager IS
     * the WifiService) — teardown order: AP daemons (hostapd + dnsmasq +
     * address), then the STA side. Without this hostapd outlives the
     * process while dnsmasq dies with it — the 14:50 E2E orphan.
     * Join the idle worker FIRST: stopSoftAp() early-returns at DISABLED
     * (so an AP already down never reaches its cancel), and the unlocked
     * mApDhcpServer delete below raced the worker's locked teardown when
     * the idle timer happened to fire near shutdown. */
    cancelSoftApIdleShutdown();
    stopSoftAp();
    stopDhcpAndRelease();
    {
        std::lock_guard<std::mutex> lock(mStateMutex);
        delete mApDhcpServer;   /* stops dnsmasq + clears the AP address */
        mApDhcpServer = nullptr;
    }
    if (mAddressMonitor) {
        mAddressMonitor->stop();
        delete mAddressMonitor;
        mAddressMonitor = nullptr;
    }
    delete mRadioData;
    mRadioData = nullptr;
    stopRssiPolling();
    /* Retire the transport event slots before the members go — their
     * lambdas capture this, and the monitors are only joined inside
     * ~SupplicantClient / ~HostapdClient, i.e. after this body. */
    mClient.setEventCallback(SupplicantClient::EventCallback());
    mHostapd.setEventCallback(HostapdClient::EventCallback());
    mClient.close();
    mHostapd.close();
}

bool WifiManager::initialize(const std::string& ctrlPath) {
#ifdef __ANDROID__
    /* No wpa_supplicant is reachable from an app (SELinux + libcutils
     * sockets are system-only): the framework's WifiManager IS the
     * stack, reached through the JNI translator. State/scan/network
     * events arrive as broadcasts and drive the same private handlers
     * the supplicant monitor does. */
    return WifiJniBackend::bind(this);
#else
    (void)ctrlPath;
#endif
    if (mClient.isConnected()) {
        /* Re-bind path (fragment recreation): the cached state is only as
         * fresh as the last event — re-seed once so the caller's first
         * getWifiState()/isWifiEnabled() is not a stale UNKNOWN. The store
         * sync also re-runs: it no-ops once the daemon holds networks, and
         * setWifiEnabled()'s toggle path arrives HERE (the client connected
         * at app start) — the boot-started daemon with its empty read-only
         * /etc conf gets its networks exactly here. */
        if (interfaceName().empty()) resolveInterfaceName(mClient.ctrlPath());
        syncConfiguredNetworksFromStore();
        refreshWifiStateFromSupplicant();
        return true;
    }
    mClient.setCtrlPath(ctrlPath);
    const bool ok = mClient.connect();
    if (ok) {
        resolveInterfaceName(ctrlPath);
        syncConfiguredNetworksFromStore();
        refreshWifiStateFromSupplicant();
        seedDhcpFromCurrentState();
    }
    return ok;
}

void WifiManager::resolveInterfaceName(const std::string& ctrlPath) {
    /* "/var/run/wpa_supplicant/wlan0" -> "wlan0" normally, but the global
     * socket ("/var/run/wpa_supplicant") would yield the daemon directory
     * name: ask INTERFACES what the daemon actually serves and fall back to
     * the path basename. Extracted from the first-connect path so the
     * already-connected fast path can resolve too — a process whose FIRST
     * connect failed (daemon absent at startup, later revived by the
     * monitor's backoff) used to keep mIfaceName empty forever, and every
     * iface-keyed operation (setWifiEnabled fallback aside: DHCP arming,
     * interface-down) silently no-opped. */
    const size_t slash = ctrlPath.find_last_of('/');
    const std::string base = (slash == std::string::npos)
            ? ctrlPath : ctrlPath.substr(slash + 1);
    std::string iface = base;
    const std::string listed = transportRequest("INTERFACES");
    std::vector<std::string> names;
    size_t pos = 0;
    while (pos < listed.size()) {
        const size_t nl = listed.find('\n', pos);
        std::string name = listed.substr(pos, nl == std::string::npos
                ? std::string::npos : nl - pos);
        while (!name.empty() && (name.back() == '\r' || name.back() == ' '))
            name.pop_back();
        if (!name.empty()) names.push_back(name);
        if (nl == std::string::npos) break;
        pos = nl + 1;
    }
    if (!names.empty()) {
        iface = names[0];
        for (const std::string& n : names)   /* a per-if socket keeps its own name */
            if (n == base) { iface = base; break; }
    }
    std::lock_guard<std::mutex> lock(mStateMutex);
    mIfaceName = iface;
}

void WifiManager::syncConfiguredNetworksFromStore() {
    /* AOSP's WifiConfigManager: the framework store in /data is the source
     * of truth and it PROGRAMS the supplicant over the HAL at every boot —
     * the daemon's own -c file is not authoritative (on the SSD2351 image
     * a boot script starts wpa_supplicant with the read-only empty
     * /etc/wpa_supplicant/wpa_supplicant.conf, so saved networks would
     * never come back unless the framework pushes them). When the live
     * daemon knows no networks but our durable store has some, add them. */
    const char* dataDir = getenv("CDROID_DATA_DIR");
    if (dataDir == nullptr || *dataDir == '\0') return;
    const std::string iface = interfaceName();
    if (iface.empty()) return;
    const std::string conf = std::string(dataDir) + "/wpa/wpa_supplicant-"
            + iface + ".conf";

    /* Parse the network blocks of our wpa-conf-format store. */
    struct SavedNetwork { std::string ssid, psk; };
    std::vector<SavedNetwork> saved;
    {
        FILE* f = fopen(conf.c_str(), "r");
        if (f == nullptr) return;
        char line[512];
        SavedNetwork cur;
        bool inBlock = false;
        while (fgets(line, sizeof(line), f) != nullptr) {
            std::string s(line);
            /* Trim BOTH ends: wpa-conf network blocks are conventionally
             * indented ("  ssid=...") and the leading spaces broke the key
             * match here (field-found on the board). */
            const char* ws = " \t\r\n";
            const size_t start = s.find_first_not_of(ws);
            if (start == std::string::npos) continue;
            const size_t end = s.find_last_not_of(ws);
            s = s.substr(start, end - start + 1);
            if (s.rfind("network={", 0) == 0) {
                inBlock = true;
                cur = SavedNetwork();
                continue;
            }
            if (inBlock && s.find('}') != std::string::npos) {
                if (!cur.ssid.empty()) saved.push_back(cur);
                inBlock = false;
                continue;
            }
            if (!inBlock) continue;
            const size_t eq = s.find('=');
            if (eq == std::string::npos) continue;
            const std::string key = s.substr(0, eq);
            std::string val = s.substr(eq + 1);
            if (!val.empty() && val.front() == '"' && val.back() == '"')
                val = val.substr(1, val.size() - 2);
            /* The daemon saves non-ASCII values printf_encode'd (a UTF-8
             * ssid lands in the conf as "\xe8\xbd\xaf..."): decode, or the
             * escaped text round-trips verbatim into SET_NETWORK below and
             * programs a network literally named after the escapes. */
            if (key == "ssid") cur.ssid = WpaResponseParser::decodeEscaped(val);
            else if (key == "psk") cur.psk = val;
        }
        fclose(f);
    }
    if (saved.empty()) return;

    /* LIST_NETWORKS: only program an empty daemon — a configured one is
     * either already managed or freshly user-set; never clobber it. The
     * reply prints its "network id / ssid / ..." HEADER even when zero
     * networks exist (exactly the boot daemon's state on the board), so
     * the test is the presence of a DATA row: a line starting with a
     * digit. */
    const std::string listed = transportRequest("LIST_NETWORKS");
    {
        size_t pos = 0;
        while (pos < listed.size()) {
            const size_t nl = listed.find('\n', pos);
            std::string row = listed.substr(pos, nl == std::string::npos
                    ? std::string::npos : nl - pos);
            const size_t first = row.find_first_not_of(" \t\r");
            if (first != std::string::npos && isdigit((unsigned char)row[first])) {
                return;   /* data row present: the daemon is configured */
            }
            if (nl == std::string::npos) break;
            pos = nl + 1;
        }
    }

    for (const SavedNetwork& n : saved) {
        /* ADD_NETWORK replies with the allocated id ("0", "1", ...). */
        const std::string reply = transportRequest("ADD_NETWORK");
        std::string id = reply;
        while (!id.empty() && (id.back() == '\n' || id.back() == '\r')) id.pop_back();
        if (id.empty() || id.find_first_not_of("0123456789") != std::string::npos) {
            WIFI_LOGI("sync networks: ADD_NETWORK rejected: '%s'", reply.c_str());
            break;
        }
        const bool ssidOk = requestOk(("SET_NETWORK " + id + " ssid \""
                + n.ssid + "\"").c_str());
        const bool pskOk = n.psk.empty()
                || requestOk(("SET_NETWORK " + id + " psk \"" + n.psk + "\"").c_str());
        if (ssidOk && pskOk) {
            requestOk(("ENABLE_NETWORK " + id).c_str());
            WIFI_LOGI("sync networks: programmed id %s ssid %.32s",
                      id.c_str(), n.ssid.c_str());
        } else {
            requestOk(("REMOVE_NETWORK " + id).c_str());
        }
    }
    /* Persist into the daemon's own config as well: a no-op FAIL when its
     * conf is the read-only /etc one, a real save when it runs our store. */
    requestOk("SAVE_CONFIG");
}

std::string WifiManager::interfaceName() const {
    std::lock_guard<std::mutex> lock(mStateMutex);
    return mIfaceName;
}

/* --- Wi-Fi state ----------------------------------------------------------- */

int WifiManager::getWifiState() {
    {
        std::lock_guard<std::mutex> lock(mStateMutex);
        if (mWifiState != WIFI_STATE_UNKNOWN) return mWifiState;
    }
    /* UNKNOWN means no writer has resolved the state yet — pages that
     * never call initialize() (the settings summary) ask all the same.
     * One synchronous STATUS resolves it, but only when the transport is
     * already connected: a getter must never trigger socket re-opens (a
     * down daemon would otherwise turn every UI refresh into a reconnect
     * storm). The event stream owns the value from the first resolve on. */
    if (mClient.isConnected()) refreshWifiStateFromSupplicant();
    std::lock_guard<std::mutex> lock(mStateMutex);
    return mWifiState;
}

void WifiManager::refreshWifiStateFromSupplicant() {
    /* A user-initiated disable owns the state (WifiSettingsStore
     * semantics): daemon-reachable must not resurrect it. */
    bool userDisabled;
    {
        std::lock_guard<std::mutex> lock(mStateMutex);
        userDisabled = mUserDisabled;
    }
    if (userDisabled) {
        setWifiStateAndNotify(WIFI_STATE_DISABLED);
        return;
    }
    /* The ctrl iface has no radio state: map the supplicant's view —
     * through the shared STATUS parser (a raw substring probe would fire
     * on an SSID that happens to contain the state text). */
    const std::string status = transportRequest("STATUS");
    if (status.empty()) return;
    WifiInfo probe;
    WpaResponseParser::applyStatus(probe, status);
    setWifiStateAndNotify(probe.getSupplicantState() == SupplicantState::INTERFACE_DISABLED
            ? WIFI_STATE_DISABLED : WIFI_STATE_ENABLED);
}

bool WifiManager::isWifiEnabled() {
    return getWifiState() == WIFI_STATE_ENABLED;
}

#ifndef __ANDROID__
/* AOSP splits supplicant startup in two: init.rc declares the service and
 * WifiService requests it when Wi-Fi is enabled (ctl.start wpa_supplicant).
 * CDROID boards ship no init half, so this is the WifiService half carrying
 * the whole job: when the control socket is absent but the wireless
 * interface exists, launch the daemon and wait for its socket. Desktop
 * hosts without a wireless interface skip this entirely. */
bool WifiManager::launchSupplicantIfNeeded(const std::string& iface) {
    const std::string& ctrlPath = mClient.ctrlPath();
    if (iface.empty()) return false;
    if (access(("/sys/class/net/" + iface).c_str(), F_OK) != 0) {
        WIFI_LOGI("supplicant launch skipped: no interface %s", iface.c_str());
        return false;
    }
    if (access(ctrlPath.c_str(), F_OK) == 0) return true; /* already served */

    const size_t slash = ctrlPath.find_last_of('/');
    const std::string ctrlDir = (slash == std::string::npos)
            ? std::string("/var/run/wpa_supplicant") : ctrlPath.substr(0, slash);
    /* AOSP's WifiConfigStore owns its networks in the framework's persistent
     * /data — the integrator's /etc file is at most a seed. Same shape here:
     * prefer our own durable store under CDROID_DATA_DIR (on images where
     * /etc is read-only and /tmp is tmpfs — the SSD2351 layout — an /etc or
     * /tmp conf would forget every saved network at reboot); seed it from the
     * integrator's file when present so shipped networks carry over. */
    const char* dataDir = getenv("CDROID_DATA_DIR");
    std::string conf;
    std::string seed;
    for (const char* candidate :
            {"/etc/wpa_supplicant.conf", "/etc/wpa_supplicant/wpa_supplicant.conf"}) {
        if (access(candidate, F_OK) == 0) { seed = candidate; break; }
    }
    if (dataDir != nullptr && *dataDir != '\0') {
        conf = std::string(dataDir) + "/wpa/wpa_supplicant-" + iface + ".conf";
    } else if (!seed.empty() && access(seed.c_str(), W_OK) == 0) {
        /* No framework data dir: a writable integrator config wins — it can
         * persist across reboots itself. */
        conf = seed;
    } else {
        conf = "/tmp/cdnet-wpa-" + iface + ".conf";  /* volatile last resort */
    }
    if (access(conf.c_str(), F_OK) != 0) {
        /* Bootstrap the store (first launch): copy the integrator's seed
         * verbatim — shipped networks and its ctrl_interface survive — and
         * make sure SAVE_CONFIG is allowed to write the copy back. */
        char mkdirCmd[512];
        const size_t confSlash = conf.find_last_of('/');
        if (confSlash != std::string::npos) {
            snprintf(mkdirCmd, sizeof(mkdirCmd), "mkdir -p %.*s",
                     (int)confSlash, conf.c_str());
            if (system(mkdirCmd) != 0) {
                WIFI_LOGI("supplicant bootstrap: mkdir failed: %s", mkdirCmd);
            }
        }
        FILE* out = fopen(conf.c_str(), "w");
        if (out == nullptr) {
            WIFI_LOGI("supplicant bootstrap: cannot write %s", conf.c_str());
            return false;
        }
        bool hasUpdateConfig = false;
        if (!seed.empty()) {
            FILE* in = fopen(seed.c_str(), "r");
            if (in != nullptr) {
                char line[256];
                while (fgets(line, sizeof(line), in) != nullptr) {
                    if (strncmp(line, "update_config=", 14) == 0) {
                        hasUpdateConfig = true;
                    }
                    fputs(line, out);
                }
                fclose(in);
            }
        } else {
            fprintf(out, "ctrl_interface=%s\n", ctrlDir.c_str());
        }
        if (!hasUpdateConfig) {
            fprintf(out, "\nupdate_config=1\n");
        }
        fclose(out);
    }
    const std::string cmd = "wpa_supplicant -B -i " + iface + " -c " + conf;
    const int rc = system(cmd.c_str());
    if (rc != 0) {
        WIFI_LOGI("supplicant launch failed rc=%d: %s", rc, cmd.c_str());
        return false;
    }
    /* -B daemonizes quickly; the socket lands within a moment. */
    for (int i = 0; i < 20 && access(ctrlPath.c_str(), F_OK) != 0; i++) {
        usleep(100 * 1000);
    }
    return access(ctrlPath.c_str(), F_OK) == 0;
}
#endif

bool WifiManager::setWifiEnabled(bool enabled) {
    /* AOSP setWifiEnabled drives the whole platform enable chain itself
     * (WifiService -> driver/HAL, interface IFF_UP via netd/wificond, and
     * the supplicant start request to init). The rtnetlink IFF_UP hook and
     * the supplicant launcher below are that chain on Linux; without an
     * init.rc half on CDROID boards, this library IS the platform side. */
#ifdef __ANDROID__
    /* The framework owns the radio: T+ apps ride the Settings panel
     * consent (the settled state arrives through WIFI_STATE_CHANGED,
     * exactly the AOSP broadcast flow this class models). */
    if (WifiJniBackend::bound())
        return WifiJniBackend::setWifiEnabled(enabled);
#endif
    if (enabled) {
        {
            std::lock_guard<std::mutex> lock(mStateMutex);
            mUserDisabled = false;
        }
        /* interface first: a cold-started station cannot reach the daemon
         * until the link exists (the app-side watchdog may not have run). */
        const std::string iface = interfaceName().empty() ? "wlan0" : interfaceName();
#ifndef __ANDROID__
        std::string ifErr;
        if (!Nl80211Radio::setInterfaceUp(iface, true, &ifErr)) {
            WIFI_LOGI("setWifiEnabled(true): interface up failed iface=%s: %s",
                      iface.c_str(), ifErr.c_str());
        }
        /* WifiService's start request (ctl.start analog): bring the daemon
         * up when the platform's init never did, then let initialize()
         * connect through it. */
        launchSupplicantIfNeeded(iface);
#endif
        const bool ok = initialize();
        /* AOSP re-associates the saved networks on enable; a supplicant
         * told to DISCONNECT stays idle until RECONNECT. */
        if (ok) requestOk("RECONNECT");
        return ok;
    }
    const bool ok = requestOk("DISCONNECT");
    if (ok) {
        stopRssiPolling();
        {
            std::lock_guard<std::mutex> lock(mStateMutex);
            mUserDisabled = true;
        }
        /* Take the station down (AOSP stops the interface); the supplicant
         * daemon itself stays under the platform integrator's care. */
        const std::string iface = interfaceName();
#ifndef __ANDROID__
        if (!iface.empty()) {
            std::string ifErr;
            if (!Nl80211Radio::setInterfaceUp(iface, false, &ifErr)) {
                WIFI_LOGI("setWifiEnabled(false): interface down failed iface=%s: %s",
                          iface.c_str(), ifErr.c_str());
            }
        }
#endif
        /* The detach is synchronous: notify only the completed state, no
         * phantom DISABLING. */
        setWifiStateAndNotify(WIFI_STATE_DISABLED);
    }
    return ok;
}

/* --- scan -------------------------------------------------------------------- */

bool WifiManager::startScan() {
    /* wpa replies "OK", "FAIL", or "FAIL-BUSY" (throttled in-flight). */
    return requestOk("SCAN");
}

DhcpInfo WifiManager::getDhcpInfo() {
    std::lock_guard<std::mutex> lock(mStateMutex);
    return mLease.bound ? mLease.toDhcpInfo() : DhcpInfo();
}

std::vector<ScanResult> WifiManager::getScanResults() {
    /* AOSP: no scan results with the radio off. The boot-started daemon
     * keeps its last scan cache alive past a user DISABLE (we disconnect
     * and take the interface down but never stop the daemon), so without
     * this gate the picker would serve a stale menu with Wi-Fi off. */
    if (getWifiState() != WIFI_STATE_ENABLED) {
        std::lock_guard<std::mutex> lock(mStateMutex);
        mScanResultsCache.clear();
        return mScanResultsCache;
    }
    /* Cached per scan generation: WPA_EVENT_SCAN_RESULTS invalidates. The
     * dump is the most expensive parse in the library and UI refreshs run
     * several times per scan. */
    {
        std::lock_guard<std::mutex> lock(mStateMutex);
        if (!mScanResultsCache.empty()) {
            mEmptyScanStreak = 0;
            return mScanResultsCache;
        }
    }
    /* The supplicant's SCAN_RESULTS list is the authoritative source here,
     * not the nl80211 dump: wpa_supplicant performs the scans, and the
     * kernel strips NL80211_BSS_INFORMATION_ELEMENTS from scan dumps for
     * unprivileged callers — field probe on SSD2351: nl=15 usable=1 (only
     * the associated BSS kept its IE), so the app-side dump cannot carry
     * usable SSIDs however healthy the radio is. The nl80211 source stays
     * as the fallback for supplicant-less environments. */
    std::vector<ScanResult> results;
    if (mClient.isConnected())
        results = WpaResponseParser::parseScanResults(transportRequest("SCAN_RESULTS"));
    if (results.empty() && mRadioData)
        results = mRadioData->getScanResults(interfaceName());
    bool armWatchdog = false;
    {
        std::lock_guard<std::mutex> lock(mStateMutex);
        mScanResultsCache = std::move(results);
        if (mScanResultsCache.empty()) {
            /* Empty at BOTH sources while ENABLED (the radio-off gate
             * returned above): arm the half-dead-radio watchdog — a UI that
             * refreshes twice over a dead radio triggers the async chain.
             * Configured-store gate: with zero known networks an empty list
             * is the LEGITIMATE answer (no APs around — AOSP treats it
             * exactly that way), so the watchdog stays silent; counting
             * would bounce the radio for nothing in an empty environment.
             * The ARM runs outside the lock (maybeRecover reads connection
             * state, which takes mStateMutex — non-recursive). */
            armWatchdog = !mConfiguredNetworksCache.empty()
                    && (++mEmptyScanStreak == 2);
        } else {
            mEmptyScanStreak = 0;
        }
        results = mScanResultsCache;
    }
    if (armWatchdog) maybeRecoverFromEmptyScan();
    return results;
}

void WifiManager::maybeRecoverFromEmptyScan() {
    /* Healthy-association guard: a connected station with a usable RSSI
     * (field threshold -70 dBm) only gets the cheap re-ignite — the bounce
     * half of the chain would break a working link for a 3 s disconnect to
     * fix a menu it isn't even using. */
    const WifiInfo info = getConnectionInfo();
    if (!info.getBSSID().empty() && info.getRssi() > -70) {
        WIFI_LOGI("empty scan while associated (rssi %d): re-igniting SCAN only",
                  info.getRssi());
        runAsyncOperation([this] {
            if (mClient.isConnected()) transportRequest("SCAN");
        });
        return;
    }
    /* One chain at a time: the latch is cleared as the chain's LAST act. */
    if (mScanRecoveryInFlight.exchange(true)) return;
    if (mScanRecoveryWorker.joinable()) mScanRecoveryWorker.join();
    mScanRecoveryWorker = std::thread([this] { runScanRecoveryChain(); });
}

void WifiManager::runScanRecoveryChain() {
    const std::string iface = interfaceName();
    auto aborted = [this] {
        return mScanRecoveryStop.load() || getWifiState() != WIFI_STATE_ENABLED;
    };
    /* Slice sleeps so shutdown/abort is honored within 50 ms. */
    auto waitOrAbort = [&](int totalMs) {
        for (int t = 0; t < totalMs; t += 50) {
            if (aborted()) return true;
            usleep(50000);
        }
        return aborted();
    };
    auto scanOnce = [&]() -> size_t {
        if (!mClient.isConnected()) return 0;
        transportRequest("SCAN");
        if (waitOrAbort(3000)) return 0;
        if (!mClient.isConnected()) return 0;
        return WpaResponseParser::parseScanResults(transportRequest("SCAN_RESULTS")).size();
    };
    auto finish = [&](bool recovered) {
        {
            std::lock_guard<std::mutex> lock(mStateMutex);
            mEmptyScanStreak = 0;
        }
        WIFI_LOGI("empty-scan watchdog: chain done (%s)",
                  recovered ? "recovered" : "still empty");
        mScanRecoveryInFlight.store(false);
    };

    /* Rate limit: one bounce per minute — a truly dead radio must not turn
     * the watchdog into a bounce loop. The stderr probe (Release-visible,
     * fprintf per the board rule) lets the field tell "driver dead" from
     * "watchdog dead" at a glance. */
    bool bounceAllowed;
    {
        std::lock_guard<std::mutex> lock(mStateMutex);
        bounceAllowed = mLastRadioBounce.time_since_epoch().count() == 0
                || std::chrono::duration_cast<std::chrono::seconds>(
                        std::chrono::steady_clock::now() - mLastRadioBounce).count() >= 60;
    }
    if (!bounceAllowed)
        fprintf(stderr, "WifiManager: empty-scan watchdog: radio bounce"
                        " rate-limited (driver still dead?)\n");

    WIFI_LOGI("empty-scan watchdog: chain start (iface %s, bounce %s)",
              iface.c_str(), bounceAllowed ? "armed" : "rate-limited");
    if (scanOnce() > 0) { finish(true); return; }
    if (aborted() || !bounceAllowed) { finish(false); return; }

    {
        std::lock_guard<std::mutex> lock(mStateMutex);
        mLastRadioBounce = std::chrono::steady_clock::now();
    }
    /* The field-proven cure (1102, two cases): bounce the interface. */
    WIFI_LOGI("empty-scan watchdog: bouncing %s down/up", iface.c_str());
    bringInterfaceUp(iface, false);
    usleep(200000);
    bringInterfaceUp(iface, true);
    if (waitOrAbort(1000)) { finish(false); return; }
    const bool ok = scanOnce() > 0;
    if (!ok)
        fprintf(stderr, "WifiManager: empty-scan watchdog: still empty after"
                        " bounce — driver-level failure\n");
    finish(ok);
}

/* --- connection info ------------------------------------------------------------ */

WifiInfo WifiManager::getConnectionInfo() {
    /* Cached copy: updateConnectionInfoFromStatus (event stream) and the
     * RSSI poller are the writers — a UI refresh costs no RPC. */
    std::lock_guard<std::mutex> lock(mStateMutex);
    return mConnectionInfo;
}

/* --- configured networks --------------------------------------------------------- */

std::vector<WifiConfiguration> WifiManager::getConfiguredNetworks() {
    /* Cached: 1 + 11N synchronous GET_NETWORK round trips per call would
     * hit every settings-screen refresh. Mutations through this manager
     * (add/update/remove/enable/disable/save) invalidate. */
    {
        std::lock_guard<std::mutex> lock(mStateMutex);
        if (!mConfigsDirty) return mConfiguredNetworksCache;
    }
    std::vector<WifiConfiguration> configs;
    const auto entries = WpaResponseParser::parseListNetworks(transportRequest("LIST_NETWORKS"));
    for (const auto& entry : entries) {
        WifiConfiguration config;
        config.networkId = entry.networkId;
        if (entry.flags.find("CURRENT") != std::string::npos)
            config.status = WifiConfiguration::Status::CURRENT;
        else if (entry.flags.find("DISABLED") != std::string::npos)
            config.status = WifiConfiguration::Status::DISABLED;
        else
            config.status = WifiConfiguration::Status::ENABLED;
        for (const char* variable : kNetworkVariables) {
            const std::string cmd = "GET_NETWORK " + std::to_string(entry.networkId)
                    + " " + variable;
            const std::string value = transportRequest(cmd);
            if (value.empty() || value.compare(0, 4, "FAIL") == 0) continue;
            /* ssid keeps its stored raw (quoted/hex) form; applyNetworkVariable
             * unquotes per variable. */
            WpaResponseParser::applyNetworkVariable(config, variable, value);
        }
        configs.push_back(config);
    }
    std::lock_guard<std::mutex> lock(mStateMutex);
    mConfiguredNetworksCache = std::move(configs);
    mConfigsDirty = false;
    return mConfiguredNetworksCache;
}

int WifiManager::addOrUpdateNetwork(const WifiConfiguration& config) {
    bool adding = (config.networkId == WifiConfiguration::INVALID_NETWORK_ID);
    int networkId = config.networkId;
    if (adding) {
        /* AOSP's connect reuses the existing block for the same SSID;
         * ADD_NETWORK on every tap left a trail of disabled duplicates on
         * the supplicant (SELECT_NETWORK disables all others). */
        for (const WifiConfiguration& existing : getConfiguredNetworks()) {
            if (existing.SSID == config.SSID) {
                adding = false;
                networkId = existing.networkId;
                break;
            }
        }
    }
    if (adding) {
        const std::string reply = transportRequest("ADD_NETWORK");
        if (reply.empty() || reply.compare(0, 4, "FAIL") == 0) return -1;
        networkId = atoi(reply.c_str());
    }
    for (const auto& var : WpaResponseParser::networkVariables(config)) {
        const std::string cmd = "SET_NETWORK " + std::to_string(networkId)
                + " " + var.first + " " + var.second;
        if (!requestOk(cmd)) {
            if (adding) transportRequest("REMOVE_NETWORK " + std::to_string(networkId));
            return -1;
        }
    }
    {
        std::lock_guard<std::mutex> lock(mStateMutex);
        mConfigsDirty = true;
    }
    return networkId;
}

int WifiManager::addNetwork(const WifiConfiguration& config) {
    return addOrUpdateNetwork(config);
}

bool WifiManager::updateNetwork(const WifiConfiguration& config) {
    if (config.networkId == WifiConfiguration::INVALID_NETWORK_ID) return false;
    return addOrUpdateNetwork(config) != -1;
}

bool WifiManager::removeNetwork(int netId) {
    const bool ok = requestOk("REMOVE_NETWORK " + std::to_string(netId));
    if (ok) {
        std::lock_guard<std::mutex> lock(mStateMutex);
        mConfigsDirty = true;
    }
    return ok;
}

bool WifiManager::enableNetwork(int netId, bool attemptConnect) {
    /* attemptConnect maps to SELECT_NETWORK: it re-enables the network and
     * disables all others (wpa's counterpart of the framework connect flow). */
    const bool ok = attemptConnect
            ? requestOk("SELECT_NETWORK " + std::to_string(netId))
            : requestOk("ENABLE_NETWORK " + std::to_string(netId));
    if (ok) {
        std::lock_guard<std::mutex> lock(mStateMutex);
        mConfigsDirty = true;
    }
    return ok;
}

bool WifiManager::disableNetwork(int netId) {
    const bool ok = requestOk("DISABLE_NETWORK " + std::to_string(netId));
    if (ok) {
        std::lock_guard<std::mutex> lock(mStateMutex);
        mConfigsDirty = true;
    }
    return ok;
}

bool WifiManager::saveConfiguration() {
    return requestOk("SAVE_CONFIG");
}

/* --- async operations ----------------------------------------------------------- */
/* AOSP shape: the caller returns immediately; the blocking ctrl work runs
 * off-thread and the ActionListener is delivered through the EventDispatcher
 * (the main Looper by default). The synchronous bodies below are the same
 * code paths the old inline versions ran. */

/* AOSP serializes these on the WifiService state machine thread; one FIFO
 * worker gives the same ordering (rapid connect/connect or connect/forget
 * run in submission order) and gives ~WifiManager a JOIN point so in-flight
 * operations cannot touch a destroyed singleton in the exit window. */
void WifiManager::runAsyncOperation(std::function<void()> body) {
    {
        std::lock_guard<std::mutex> lock(mAsyncQueueMutex);
        mAsyncQueue.push_back(std::move(body));
    }
    mAsyncQueueCond.notify_one();
}

void WifiManager::connect(int networkId, const ActionListener& listener) {
    if (networkId < 0) {   /* AOSP rejects INVALID_NETWORK_ID before dispatch */
        runOnEventThread([listener] {
            if (listener.onFailure)
                listener.onFailure(ActionListener::FAILURE_INVALID_ARGS);
        });
        return;
    }
    runAsyncOperation([this, networkId, listener]() {
        if (!enableNetwork(networkId, true)) {
            runOnEventThread([listener] {
                if (listener.onFailure)
                    listener.onFailure(ActionListener::FAILURE_INTERNAL_ERROR);
            });
            return;
        }
        runOnEventThread([listener] {
            if (listener.onSuccess) listener.onSuccess();
        });
    });
}

void WifiManager::connect(const WifiConfiguration& config, const ActionListener& listener) {
    runAsyncOperation([this, config, listener]() {
        const int networkId = addOrUpdateNetwork(config);
        const bool selected = networkId != -1
                && requestOk("SELECT_NETWORK " + std::to_string(networkId));
        if (selected) saveConfiguration();
        runOnEventThread([listener, selected]() {
            if (selected) {
                if (listener.onSuccess) listener.onSuccess();
            } else if (listener.onFailure) {
                listener.onFailure(ActionListener::FAILURE_INTERNAL_ERROR);
            }
        });
    });
}

void WifiManager::forget(int networkId, const ActionListener& listener) {
    if (networkId < 0) {   /* AOSP rejects INVALID_NETWORK_ID before dispatch */
        runOnEventThread([listener] {
            if (listener.onFailure)
                listener.onFailure(ActionListener::FAILURE_INVALID_ARGS);
        });
        return;
    }
    runAsyncOperation([this, networkId, listener]() {
        const bool ok = removeNetwork(networkId);
        if (ok) saveConfiguration();
        runOnEventThread([listener, ok]() {
            if (ok) {
                if (listener.onSuccess) listener.onSuccess();
            } else if (listener.onFailure) {
                listener.onFailure(ActionListener::FAILURE_INTERNAL_ERROR);
            }
        });
    });
}

void WifiManager::disable(int networkId, const ActionListener& listener) {
    runAsyncOperation([this, networkId, listener]() {
        const bool ok = disableNetwork(networkId);
        runOnEventThread([listener, ok]() {
            if (ok) {
                if (listener.onSuccess) listener.onSuccess();
            } else if (listener.onFailure) {
                listener.onFailure(ActionListener::FAILURE_INTERNAL_ERROR);
            }
        });
    });
}

void WifiManager::save(const ActionListener& listener) {
    runAsyncOperation([this, listener]() {
        const bool ok = saveConfiguration();
        runOnEventThread([listener, ok]() {
            if (ok) {
                if (listener.onSuccess) listener.onSuccess();
            } else if (listener.onFailure) {
                listener.onFailure(ActionListener::FAILURE_INTERNAL_ERROR);
            }
        });
    });
}

bool WifiManager::disconnect() {
    return requestOk("DISCONNECT");
}

bool WifiManager::reconnect() {
    return requestOk("RECONNECT");
}

bool WifiManager::reassociate() {
    return requestOk("REASSOCIATE");
}

bool WifiManager::pingSupplicant() {
    /* wpa_supplicant answers PING with "PONG" — AOSP WifiNative matches the
     * exact string, not the generic OK convention. */
    const std::string reply = transportRequest("PING");
    return reply.compare(0, 4, "PONG") == 0;
}

/* --- signal levels -------------------------------------------------------------- */

int WifiManager::calculateSignalLevel(int rssi, int numLevels) {
    if (rssi <= MIN_RSSI) {
        return 0;
    } else if (rssi >= MAX_RSSI) {
        return numLevels - 1;
    } else {
        const float inputRange = (MAX_RSSI - MIN_RSSI);
        const float outputRange = (numLevels - 1);
        return (int)((float)(rssi - MIN_RSSI) * outputRange / inputRange);
    }
}

int WifiManager::getMaxSignalLevel() {
    return RSSI_LEVELS - 1;
}

int WifiManager::compareSignalLevel(int rssiA, int rssiB) {
    return rssiA - rssiB;
}

/* --- listeners ---------------------------------------------------------------- */

void WifiManager::addWifiStateListener(const WifiStateListener& listener) {
    /* Sticky delivery, exactly once (AOSP sticky broadcast semantics).
     * Enlist-and-peek atomically under mStateMutex so no transition can
     * land in the gap (a swallowed transition would park the listener on a
     * stale sticky value); State→Listeners is the only nesting order. Then
     * either replay the already-known state, or let the lazy resolve's
     * notify chain — inline or dispatched — carry the transition as this
     * listener's single delivery. Residual, benign: a registration racing
     * the first resolve's posted-but-undrained notify can see the same
     * state twice (consumers are idempotent setters). */
    int sticky;
    {
        std::lock_guard<std::mutex> lock(mStateMutex);
        {
            std::lock_guard<std::mutex> listenersLock(mListenersMutex);
            mWifiStateListeners.push_back(listener);
        }
        sticky = mWifiState;
    }
    if (sticky != WIFI_STATE_UNKNOWN) {
        /* Sticky onReceive is main-thread in AOSP: route the replay through
         * the dispatcher when one is installed (inline headless). The replay
         * re-checks REGISTRATION and re-reads the CURRENT state at drain
         * time: invoking a captured closure re-opens the post→drain window
         * (soak48h r3), and a post-time snapshot can deliver stale state
         * after a fresher notify posted in between. */
        runOnEventThread([this, listener] {
            WifiStateListener replay;
            {
                std::lock_guard<std::mutex> lock(mListenersMutex);
                const auto it = std::find(mWifiStateListeners.begin(),
                        mWifiStateListeners.end(), listener);
                if (it == mWifiStateListeners.end()) return;   // unregistered
                replay = *it;   /* operator() is non-const */
            }
            int current;
            {
                std::lock_guard<std::mutex> lock(mStateMutex);
                current = mWifiState;
            }
            if (current != WIFI_STATE_UNKNOWN) replay(current);
        });
    } else {
        getWifiState();   /* first resolver: its notify chain now includes us */
    }
}

void WifiManager::removeWifiStateListener(const WifiStateListener& listener) {
    std::lock_guard<std::mutex> lock(mListenersMutex);
    mWifiStateListeners.erase(std::remove(mWifiStateListeners.begin(),
            mWifiStateListeners.end(), listener), mWifiStateListeners.end());
}

void WifiManager::addScanResultsListener(const ScanResultsListener& listener) {
    std::lock_guard<std::mutex> lock(mListenersMutex);
    mScanResultsListeners.push_back(listener);
}

void WifiManager::removeScanResultsListener(const ScanResultsListener& listener) {
    std::lock_guard<std::mutex> lock(mListenersMutex);
    mScanResultsListeners.erase(std::remove(mScanResultsListeners.begin(),
            mScanResultsListeners.end(), listener), mScanResultsListeners.end());
}

void WifiManager::addNetworkStateListener(const NetworkStateListener& listener) {
    /* Atomic enlist-and-peek under mStateMutex (State->Listeners nesting,
     * like addWifiStateListener): no transition can land in the gap. The
     * sticky replay is dispatched, registration re-checked AND re-snapshotted
     * at drain time — a transition posted between enlist and replay-post
     * then delivers fresh-first, and the replay reads the CURRENT cache
     * (never stale). Cache snapshot only: getConnectionInfo() round-trips
     * STATUS+SIGNAL_POLL on the registering (UI) thread. */
    WifiInfo info;
    {
        std::lock_guard<std::mutex> lock(mStateMutex);
        {
            std::lock_guard<std::mutex> listenersLock(mListenersMutex);
            mNetworkStateListeners.push_back(listener);
        }
        info = mConnectionInfo;
    }
    if (info.getSupplicantState() == SupplicantState::UNINITIALIZED) return;
    runOnEventThread([this, listener] {
        NetworkStateListener replay;
        {
            std::lock_guard<std::mutex> lock(mListenersMutex);
            const auto it = std::find(mNetworkStateListeners.begin(),
                    mNetworkStateListeners.end(), listener);
            if (it == mNetworkStateListeners.end()) return;
            replay = *it;
        }
        WifiInfo current;
        {
            std::lock_guard<std::mutex> lock(mStateMutex);
            current = mConnectionInfo;
        }
        if (current.getSupplicantState() != SupplicantState::UNINITIALIZED)
            replay(current);
    });
}

void WifiManager::removeNetworkStateListener(const NetworkStateListener& listener) {
    std::lock_guard<std::mutex> lock(mListenersMutex);
    mNetworkStateListeners.erase(std::remove(mNetworkStateListeners.begin(),
            mNetworkStateListeners.end(), listener), mNetworkStateListeners.end());
}

void WifiManager::addRssiListener(const RssiListener& listener) {
    std::lock_guard<std::mutex> lock(mListenersMutex);
    mRssiListeners.push_back(listener);
}

void WifiManager::removeRssiListener(const RssiListener& listener) {
    std::lock_guard<std::mutex> lock(mListenersMutex);
    mRssiListeners.erase(std::remove(mRssiListeners.begin(),
            mRssiListeners.end(), listener), mRssiListeners.end());
}

/* --- supplicant events (monitor thread / dispatcher) ------------------------------ */

void WifiManager::onLinkStateChanged(const std::string&, bool, bool) {
    refreshAndDispatchNetworkState();
}

void WifiManager::onAddressChanged(const std::string&, bool, const std::string&) {
    refreshAndDispatchNetworkState();
}

void WifiManager::refreshAndDispatchNetworkState() {
    /* Any interface address/link change can flip our IP presence; refresh
     * and re-dispatch (delivered on the monitor's event thread). */
    updateConnectionInfoFromStatus();
    notifyNetworkStateListeners();
}

void WifiManager::onSupplicantDisconnected() {
    setWifiStateAndNotify(WIFI_STATE_UNKNOWN);
}

void WifiManager::onSupplicantReconnected() {
    updateConnectionInfoFromStatus();
    /* Daemon-reachable does not mean enabled: a user-disabled wifi stays
     * disabled across daemon restarts (WifiSettingsStore semantics). */
    {
        std::lock_guard<std::mutex> lock(mStateMutex);
        if (mUserDisabled) return;
    }
    setWifiStateAndNotify(WIFI_STATE_ENABLED);
    seedDhcpFromCurrentState();
}

void WifiManager::onSupplicantEvent(const SupplicantEvent& event) {
    if (eventIs(event, WPA_EVENT_SCAN_RESULTS)) {
        onScanResultsReady();   /* shared with the Android broadcast path */
    } else if (eventIs(event, WPA_EVENT_STATE_CHANGE)) {
        WifiInfo info;
        {
            std::lock_guard<std::mutex> lock(mStateMutex);
            info = mConnectionInfo;
        }
        std::string value;
        if (event.getArg("id", value)) info.setNetworkId(atoi(value.c_str()));
        if (event.getArg("state", value)) {
            try {
                info.setSupplicantState(SupplicantState::fromString(
                        WpaResponseParser::unquote(value)));
            } catch (const std::invalid_argument&e) {
            }
        }
        if (event.getArg("BSSID", value)) info.setBSSID(WpaResponseParser::unquote(value));
        if (event.getArg("SSID", value)) {
            /* The event prints the SSID via wpa_ssid_txt: unquoted, with
             * non-printable/non-ASCII bytes escaped as \xHH. Decode the
             * escapes first (plain ASCII is unchanged), then keep the
             * quoted/hex tolerance of WifiSsid::fromString (AOSP contract);
             * a bare non-hex token falls back to raw text like AOSP's
             * WifiMonitor (createFromAsciiEncoded). */
            const std::string ssid = WpaResponseParser::decodeEscaped(value);
            try {
                info.setSSID(WifiSsid::fromString(ssid));
            } catch (const std::invalid_argument&e) {
                info.setSSID(WifiSsid::fromUtf8Text(ssid));
            }
        }
        {
            std::lock_guard<std::mutex> lock(mStateMutex);
            mConnectionInfo = info;
        }
        notifyNetworkStateListeners();   /* re-snapshot: includes our write-back */
    } else if (eventIs(event, WPA_EVENT_CONNECTED)) {
        updateConnectionInfoFromStatus();
        startRssiPolling();
        /* IP provisioning begins with L2 completion (AOSP IpClient) */
        startDhcpIfNeeded();
        notifyNetworkStateListeners();
    } else if (eventIs(event, WPA_EVENT_DISCONNECTED)) {
        stopRssiPolling();
        stopDhcpAndRelease();
        /* WifiInfo goes stale the moment L2 drops (AOSP clears SSID/BSSID
         * on disconnect): without this the card keeps showing the old
         * "connected <ssid>" with a residual lease IP while the supplicant
         * is actually SCANNING. */
        {
            std::lock_guard<std::mutex> lock(mStateMutex);
            mConnectionInfo = WifiInfo();
            mLastRssi.store(WifiInfo::INVALID_RSSI);
        }
        updateConnectionInfoFromStatus();
        notifyNetworkStateListeners();
    }
    /* TODO(porting): WPA: 4-Way Handshake failed → ERROR_AUTHENTICATING
     * surfaced through the connect ActionListener once the async connect
     * flow is wired (needs the broadcast-era state machine). */
}

/* --- internal ------------------------------------------------------------------- */

bool WifiManager::requestOk(const std::string& cmd) {
    const std::string reply = transportRequest(cmd);
    return reply.compare(0, 2, "OK") == 0;
}

std::string WifiManager::transportRequest(const std::string& cmd) {
#ifdef __ANDROID__
    return WifiJniBackend::request(cmd);
#else
    return mClient.request(cmd);
#endif
}

/* shared event entries — supplicant monitor thread (Linux) and WifiBridge
 * callbacks (Android) drive the same bodies */
void WifiManager::onScanResultsReady() {
    {
        std::lock_guard<std::mutex> lock(mStateMutex);
        mScanResultsCache.clear();   /* new scan generation */
    }
    notifyScanResultsListeners();
}

void WifiManager::onRssiPolled(int rssi) {
    /* dedupe like the Linux poll loop (the framework also only broadcasts
     * on change, but the default extra is 0 dBm) and keep the cached
     * WifiInfo fresh — getConnectionInfo() reads between network-state
     * events would otherwise serve a stale RSSI */
    if (mLastRssi.exchange(rssi) == rssi) return;
    {
        std::lock_guard<std::mutex> lock(mStateMutex);
        mConnectionInfo.setRssi(rssi);
    }
    notifyRssiListeners(rssi);
}

void WifiManager::setWifiStateAndNotify(int newState) {
    int previous;
    {
        std::lock_guard<std::mutex> lock(mStateMutex);
        previous = mWifiState;
        if (previous == newState) return;
        mWifiState = newState;
    }
    notifyWifiStateListeners(newState);
}

void WifiManager::setEventDispatcher(const EventDispatcher& dispatcher) {
    std::lock_guard<std::mutex> lock(mDispatcherMutex);
    mEventDispatcher = dispatcher;
}

void WifiManager::runOnEventThread(std::function<void()> notification) {
    EventDispatcher dispatcher;
    {
        std::lock_guard<std::mutex> lock(mDispatcherMutex);
        dispatcher = mEventDispatcher;
    }
    if (!dispatcher) {
        /* First touch preceded App bootstrap (no main Looper at ctor): try
         * again — one bind, then steady state. */
        installDefaultDispatcherIfNeeded();
        std::lock_guard<std::mutex> lock(mDispatcherMutex);
        dispatcher = mEventDispatcher;
    }
    if (dispatcher) dispatcher(std::move(notification));
    else notification();   /* headless: inline delivery is the design */
}

void WifiManager::notifyWifiStateListeners(int state) {
    runOnEventThread([this, state] {
        std::vector<WifiStateListener> listeners;
        {
            std::lock_guard<std::mutex> lock(mListenersMutex);
            listeners = mWifiStateListeners;
        }
        for (WifiStateListener listener : listeners) listener(state);
    });
}

void WifiManager::notifyScanResultsListeners() {
    runOnEventThread([this] {
        std::vector<ScanResultsListener> listeners;
        {
            std::lock_guard<std::mutex> lock(mListenersMutex);
            listeners = mScanResultsListeners;
        }
        for (ScanResultsListener listener : listeners) listener();
    });
}

void WifiManager::notifyNetworkStateListeners() {
    runOnEventThread([this] {
        WifiInfo info;
        {
            std::lock_guard<std::mutex> lock(mStateMutex);
            info = mConnectionInfo;
        }
        std::vector<NetworkStateListener> listeners;
        {
            std::lock_guard<std::mutex> lock(mListenersMutex);
            listeners = mNetworkStateListeners;
        }
        for (NetworkStateListener listener : listeners) listener(info);
    });
}

void WifiManager::notifyRssiListeners(int rssi) {
    runOnEventThread([this, rssi] {
        std::vector<RssiListener> listeners;
        {
            std::lock_guard<std::mutex> lock(mListenersMutex);
            listeners = mRssiListeners;
        }
        for (RssiListener listener : listeners) listener(rssi);
    });
}

void WifiManager::updateConnectionInfoFromStatus() {
    WifiInfo info;
    const std::string status = transportRequest("STATUS");
    if (status.empty()) return;
    WpaResponseParser::applyStatus(info, status);
    WpaResponseParser::applySignalPoll(info, transportRequest("SIGNAL_POLL"));
    /* AOSP takes the address from IpClient/LinkProperties, never from the
     * supplicant; the supplicant STATUS only knows about its own (unused)
     * DHCP. Read the interface when STATUS did not provide one. */
    if (info.getIpAddress() == 0) {
        /* AOSP takes the address from IpClient/LinkProperties, never from
         * the supplicant; the shared single-interface probe is that read. */
        std::string dotted;
        if (interfaceHasIpv4Address(interfaceName(), &dotted))
            info.setInetAddress(dotted);
    }
    std::lock_guard<std::mutex> lock(mStateMutex);
    mConnectionInfo = info;
    mLastRssi.store(info.getRssi());
}

void WifiManager::startRssiPolling() {
    bool expected = false;
    if (!mRssiPolling.compare_exchange_strong(expected, true)) return;
    mRssiPollThread = std::thread(&WifiManager::rssiPollLoop, this);
}

void WifiManager::stopRssiPolling() {
    if (mRssiPolling.exchange(false)) {
        if (mRssiPollThread.joinable()) mRssiPollThread.join();
    }
}

void WifiManager::rssiPollLoop() {
    /* AOSP polls RSSI every 3s while connected (WifiStateMachine) and fires
     * RSSI_CHANGED on change; ctrl_iface exposes it via SIGNAL_POLL. */
    while (mRssiPolling.load()) {
        for (int waited = 0; waited < POLL_RSSI_INTERVAL_MS && mRssiPolling.load(); waited += 100)
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        if (!mRssiPolling.load()) break;
        const std::string poll = transportRequest("SIGNAL_POLL");
        if (poll.empty()) continue;
        WifiInfo probe;
        WpaResponseParser::applySignalPoll(probe, poll);
        const int rssi = probe.getRssi();
        if (rssi == WifiInfo::INVALID_RSSI || rssi == mLastRssi.exchange(rssi)) continue;
        {
            std::lock_guard<std::mutex> lock(mStateMutex);
            mConnectionInfo.setRssi(rssi);
        }
        notifyRssiListeners(rssi);
    }
}

void WifiManager::seedDhcpFromCurrentState() {
    /* The DHCP lifecycle is event-driven (CTRL-EVENT-CONNECTED), but the
     * supplicant often auto-reconnects BEFORE the app starts — the event
     * is long gone while the state says COMPLETED. Seed from the live
     * state like the ethernet snapshot does. */
    updateConnectionInfoFromStatus();   /* mConnectionInfo is pristine at initialize() */
    WifiInfo info;
    {
        std::lock_guard<std::mutex> lock(mStateMutex);
        info = mConnectionInfo;
    }
    if (info.getSupplicantState() == SupplicantState::COMPLETED && info.getIpAddress() == 0)
        startDhcpIfNeeded();
}

void WifiManager::startDhcpIfNeeded() {
    const std::string iface = interfaceName();
    if (iface.empty()) return;
    WifiDhcpSession* session = new WifiDhcpSession();
    {
        /* Check-then-set under one lock: the monitor thread's
         * CTRL-EVENT-CONNECTED races initialize()'s seed here, and the
         * loser must not orphan a session (its stop flag would never be
         * set). The thread is created inside the same critical section so
         * stopDhcpAndRelease never sees a half-constructed session. */
        std::lock_guard<std::mutex> lock(mStateMutex);
        if (mDhcpSession) {   /* already provisioning/renewing */
            delete session;
            return;
        }
        mDhcpSession = session;
        session->thread = std::thread([this, session, iface]() {
            DhcpClient* client = DhcpClient::create(iface);
            DhcpClient::Lease lease;
            fprintf(stdout, "WifiManager: dhcp request on %s\n", iface.c_str());
            fflush(stdout);
            /* &session->stop: a DISCONNECTED teardown joins this thread —
             * the engine must yield promptly, not after the 20s window. */
            if (client->requestLease(lease, 20000, &session->stop)) {
                fprintf(stdout, "WifiManager: lease on %s: %s gw %s (%us)\n", iface.c_str(),
                        lease.ipAddress.c_str(), lease.gateway.c_str(), lease.leaseDurationSec);
                fflush(stdout);
                const auto applyLease = [this, iface](const DhcpClient::Lease& l) {
                    applyIpConfiguration(iface, toStaticIpConfiguration(l));
                    std::lock_guard<std::mutex> lock(mStateMutex);
                    mLease = l;
                };
                applyLease(lease);
                /* renewal loop shared with the ethernet session (T1 or half
                 * the lease, renew, fresh-DISCOVER fallback). */
                runLeaseRenewalLoop(client, lease, applyLease, session->stop);
            } else {
                fprintf(stderr, "WifiManager E: no lease on %s (timeout/NAK)\n",
                        iface.c_str());
            }
            delete client;
            /* Retire self — but only if we still own the active slot: a
             * stopDhcpAndRelease that already swapped us out has taken
             * ownership and deletes us itself after its join. Ownership
             * rule: whoever vacates the slot owns the deletion. Without
             * the vacate, the next CONNECTED would find mDhcpSession
             * non-null forever — ONE failed DHCP used to disable
             * triggering permanently. */
            {
                std::lock_guard<std::mutex> lock(mStateMutex);
                if (mDhcpSession == session) {
                    mDhcpSession = nullptr;
                    mRetiredDhcpSessions.push_back(session);
                }
            }
        });
    }
}

void WifiManager::sweepRetiredDhcpSessions() {
    /* Single place where session objects die: join (instant for finished
     * threads) then delete. stopDhcpAndRelease and the destructor drain the
     * graveyard so a burst of failed attempts cannot grow it unbounded.
     * mDhcpJoinMutex serializes EVERY join/delete of a session object: a
     * session sitting in the graveyard while stopDhcpAndRelease is still
     * inside its own join() would otherwise be joined a second time here
     * (concurrent join on one std::thread is UB), and the sweeper's delete
     * could race the stopper's find-or-push into re-inserting a dangling
     * pointer. */
    std::vector<WifiDhcpSession*> retired;
    {
        std::lock_guard<std::mutex> lock(mStateMutex);
        retired.swap(mRetiredDhcpSessions);
    }
    std::lock_guard<std::mutex> joinLock(mDhcpJoinMutex);
    for (WifiDhcpSession* s : retired) {
        if (s->thread.joinable()) s->thread.join();
        delete s;
    }
}

void WifiManager::stopDhcpAndRelease() {
    /* Take sole ownership under the lock (initializer swap): concurrent
     * stops (monitor DISCONNECTED vs destructor) must not double-join or
     * double-delete the same session. Deletion goes through the retirement
     * graveyard: a session whose thread just self-retired may already sit
     * there, and sweeping after the join is what frees it exactly once. */
    WifiDhcpSession* session = nullptr;
    {
        std::lock_guard<std::mutex> lock(mStateMutex);
        session = mDhcpSession;
        mDhcpSession = nullptr;
    }
    if (session) {
        session->stop.store(true);
        /* Join under the same mutex the sweeper takes: no second joiner,
         * no delete-under-join (see sweepRetiredDhcpSessions). */
        std::lock_guard<std::mutex> joinLock(mDhcpJoinMutex);
        if (session->thread.joinable()) session->thread.join();
        delete session;   /* sole owner here; not in the graveyard yet */
    }
    sweepRetiredDhcpSessions();
    DhcpClient::Lease lease;
    {
        std::lock_guard<std::mutex> lock(mStateMutex);
        lease = mLease;
        mLease = DhcpClient::Lease();
    }
    const std::string iface = interfaceName();
    if (lease.bound && !iface.empty()) {
        DhcpClient* client = DhcpClient::create(iface);
        client->releaseLease(lease);   /* best effort */
        delete client;
    }
}

/* --- Soft AP (hostapd-backed SoftApManager path) ----------------------------- */

const MacAddress WifiManager::ALL_ZEROS_MAC_ADDRESS = MacAddress::ALL_ZEROS_MAC_ADDRESS;

std::string WifiManager::softApInterface() {
    std::lock_guard<std::mutex> lock(mStateMutex);
    if (!mSoftApIface.empty()) return mSoftApIface;
    ensureSoftApStoreLoaded();
    if (!mSoftApIface.empty()) return mSoftApIface;
    return mIfaceName;
}

void WifiManager::configureSoftApInterface(const std::string& iface) {
    {
        std::lock_guard<std::mutex> lock(mStateMutex);
        mSoftApIface = iface;
    }
    /* the choice must survive the process (wpatest apiface | apstart are
     * separate invocations) — persist alongside the stored configuration */
    persistSoftApConfiguration(getSoftApConfiguration());
}

void WifiManager::ensureSoftApStoreLoaded() {
    if (mSoftApStoreLoaded) return;
    mSoftApStoreLoaded = true;
    SoftApConfigStore::Record record;
    if (!SoftApConfigStore::load(&record)) return;
    mSoftApIface = record.iface;
    if (record.hasConfig && !mSoftApConfigSet) {
        mSoftApConfig = record.config;
        mSoftApConfigSet = true;
    }
}

int WifiManager::getWifiApState() const{
    std::lock_guard<std::mutex> lock(mStateMutex);
    return mWifiApState;
}

bool WifiManager::isWifiApEnabled() const{
    return getWifiApState() == WIFI_AP_STATE_ENABLED;
}

SoftApConfiguration WifiManager::getSoftApConfiguration() {
    {
        std::lock_guard<std::mutex> lock(mStateMutex);
        ensureSoftApStoreLoaded();
        if (mSoftApConfigSet) return mSoftApConfig;
    }
    /* Framework default, stored like WifiApConfigStore stores its generated
     * default so a rebooted process serves the same SSID. WifiApConfigStore
     * generates the default ONCE and serves it forever; caching it in
     * mSoftApConfig makes this idempotent in-process too — the old path
     * generated a NEW random default (and rewrote the store) on EVERY call
     * while nothing was user-configured, so the SSID shown to the user never
     * matched the one a subsequent startTetheredHotspot(nullptr) ran. */
    const SoftApConfiguration config = defaultSoftApConfiguration();
    {
        std::lock_guard<std::mutex> lock(mStateMutex);
        mSoftApConfig = config;
        mSoftApConfigSet = true;
    }
    persistSoftApConfiguration(config);
    return config;
}

bool WifiManager::setSoftApConfiguration(const SoftApConfiguration& config) {
    {
        std::lock_guard<std::mutex> lock(mStateMutex);
        mSoftApConfig = config;
        mSoftApConfigSet = true;
    }
    persistSoftApConfiguration(config);
    return true;
}

void WifiManager::persistSoftApConfiguration(const SoftApConfiguration& config) {
    SoftApConfigStore::Record record;
    record.hasConfig = true;
    record.config = config;
    {
        std::lock_guard<std::mutex> lock(mStateMutex);
        record.iface = !mSoftApIface.empty() ? mSoftApIface : std::string();
        if (record.iface.empty()) {
            /* keep whatever the store already carries */
            SoftApConfigStore::Record existing;
            if (SoftApConfigStore::load(&existing)) record.iface = existing.iface;
        }
    }
    SoftApConfigStore::save(record);
}

/* AOSP draws the default hotspot SSID suffix and WPA2 passphrase from
 * SecureRandom. Plain rand() here was never seeded on the Soft AP path
 * (the only srand in src/net is the STA-side DHCP client's), so every
 * process on every device produced the SAME "random" default SSID and
 * passphrase — glibc's fixed seed-1 sequence, a universally known default
 * hotspot password. This engine is seeded from /dev/urandom instead
 * (std::random_device is permitted to be deterministic on some targets;
 * the explicit read is not). */
static int softApRandom() {
    static thread_local std::mt19937 engine = [] {
        std::random_device::result_type seed = 0;
        const int fd = open("/dev/urandom", O_RDONLY | O_CLOEXEC);
        if (fd >= 0) {
            const ssize_t n = read(fd, &seed, sizeof(seed));
            (void)n;
            close(fd);
        }
        return std::mt19937(seed);
    }();
    return static_cast<int>(engine());
}

SoftApConfiguration WifiManager::defaultSoftApConfiguration() {
    /* WifiApConfigStore default shape: "AndroidAP_" + 4 random digits with
     * a random WPA2 passphrase. */
    char ssid[16];
    snprintf(ssid, sizeof(ssid), "AndroidAP_%04d", 1000 + softApRandom() % 9000);
    static const char kPassChars[] =
            "abcdefghjkmnpqrstuvwxyzABCDEFGHJKMNPQRSTUVWXYZ23456789";
    char pass[11];
    for (int i = 0; i < 10; ++i)
        pass[i] = kPassChars[softApRandom() % (sizeof(kPassChars) - 1)];
    pass[10] = '\0';
    return SoftApConfiguration::Builder()
            .setSsid(ssid)
            .setPassphrase(pass, SoftApConfiguration::SECURITY_TYPE_WPA2_PSK)
            .setBand(SoftApConfiguration::BAND_2GHZ)
            .build();
}

bool WifiManager::validateSoftApConfiguration(const SoftApConfiguration& config) {
    /* The module's validity test = renderability by the hostapd backend
     * (AOSP validates against HAL features + country channels; the nl80211
     * country channel list is TODO along with the interface work). */
    return HostapdClient::writeConfigFile("/tmp/cdroid-softap-validate.conf",
            "wlan0", "/tmp/cdroid-softap-validate", config, nullptr);
}

bool WifiManager::startTetheredHotspot(const SoftApConfiguration* softApConfig) {
    {
        std::lock_guard<std::mutex> lock(mStateMutex);
        if (mWifiApState == WIFI_AP_STATE_ENABLING
                || mWifiApState == WIFI_AP_STATE_ENABLED)
            return false;   /* only from down, like SoftApManager */
    }
    const SoftApConfiguration config = withRandomizedBssid(softApConfig
            ? *softApConfig : getSoftApConfiguration());
    const std::string iface = softApInterface();
    if (iface.empty()) {
        {
            std::lock_guard<std::mutex> lock(mStateMutex);
            mWifiApFailureReason = SAP_START_FAILURE_GENERAL;
        }
        setWifiApStateAndNotify(WIFI_AP_STATE_FAILED);
        return false;
    }
    const std::string dir = HostapdClient::configDirectory(iface);
    const std::string confPath = dir + "/hostapd.conf";
    const std::string pidFile = dir + "/hostapd.pid";
    const std::string logFile = dir + "/hostapd.log";
    const std::string ctrlDir = dir + "/ctrl";
    /* 0700: this tree carries hostapd.conf with the WPA passphrase (AOSP
     * keeps WifiApConfigStore data under /data/misc with restrictive
     * permissions) — /tmp's 1777 must not make it world-readable. chmod
     * after each mkdir so a directory left 0755 by an older build is
     * tightened too (mkdir alone never rewrites an existing dir). */
    mkdir("/tmp/cdroid-softap", 0700);
    chmod("/tmp/cdroid-softap", 0700);
    mkdir(dir.c_str(), 0700);
    chmod(dir.c_str(), 0700);
    mkdir(ctrlDir.c_str(), 0700);
    chmod(ctrlDir.c_str(), 0700);

    std::string error;
    if (!HostapdClient::writeConfigFile(confPath, iface, ctrlDir, config, &error)) {
        fprintf(stderr, "WifiManager E: SoftApConfiguration rejected: %s\n",
                error.c_str());
        {
            std::lock_guard<std::mutex> lock(mStateMutex);
            mWifiApFailureReason = SAP_START_FAILURE_UNSUPPORTED_CONFIGURATION;
        }
        setWifiApStateAndNotify(WIFI_AP_STATE_FAILED);
        return false;
    }

    setWifiApStateAndNotify(WIFI_AP_STATE_ENABLING);
    HostapdClient::stopDaemon(pidFile);   /* stale daemon from an earlier run */
    const pid_t pid = HostapdClient::startDaemon(iface, confPath, pidFile, logFile);
    if (pid < 0) {
        {
            std::lock_guard<std::mutex> lock(mStateMutex);
            mWifiApFailureReason = SAP_START_FAILURE_GENERAL;
        }
        setWifiApStateAndNotify(WIFI_AP_STATE_FAILED);
        return false;
    }
    /* Readiness = ctrl socket answering PING; -B daemonizes before the
     * interface is fully up, so the socket appearing IS the ready signal.
     * Radio bring-up on slow radios (hwsim: nl80211 init + channel config)
     * takes multiple seconds — AOSP's SoftApManager start timeout is the
     * 30 s class; anything shorter fails healthy setups. */
    mHostapd.close();
    mHostapd.setCtrlPath(ctrlDir + "/" + iface);
    bool ready = false;
    for (int waited = 0; waited < 30000 && !ready; waited += 100) {
        if (!mHostapd.isConnected()) mHostapd.connect();
        std::string reply;
        /* compare(pos, len, s) matches the len-char substring: "PONG" is
         * four characters (a 3 here compares "PON" vs "PONG" — never equal). */
        if (mHostapd.request("PING", reply)
                && reply.compare(0, 4, "PONG") == 0)
            ready = true;
        else
            usleep(100 * 1000);
    }
    if (!ready) {
        fprintf(stderr,
                "WifiManager E: hostapd ctrl socket never came up (log: %s)\n",
                logFile.c_str());
        mHostapd.close();
        HostapdClient::stopDaemon(pidFile);
        {
            std::lock_guard<std::mutex> lock(mStateMutex);
            mWifiApFailureReason = SAP_START_FAILURE_GENERAL;
        }
        setWifiApStateAndNotify(WIFI_AP_STATE_FAILED);
        return false;
    }
    /* Operating info + client seed (AOSP reports these as the AP comes up). */
    refreshSoftApInfoFromHostapd();
    refreshSoftApClientsFromHostapd();
    setWifiApStateAndNotify(WIFI_AP_STATE_ENABLED);
    notifySoftApCallbacksInfo();
    bool startIdleTimer = false;
    int64_t idleTimeout = 0;
    {
        std::lock_guard<std::mutex> lock(mStateMutex);
        mActiveSoftApConfig = config;
        mActiveSoftApConfigValid = true;
        mSoftApAutoShutdownEnabled = config.isAutoShutdownEnabled();
        /* DEFAULT_TIMEOUT resolves to the framework's soft-ap idle delay
         * (config_wifi_framework_soft_ap_timeout_delay; TODO(porting):
         * verify against frameworks/base res values — 10 min used here). */
        mSoftApShutdownTimeoutMillis = config.getShutdownTimeoutMillis()
                == SoftApConfiguration::DEFAULT_TIMEOUT
                ? 600000 : config.getShutdownTimeoutMillis();
        startIdleTimer = mSoftApAutoShutdownEnabled && mSoftApClients.empty();
        idleTimeout = mSoftApShutdownTimeoutMillis;
    }
    /* outside the lock: cancel joins the timer thread, which itself takes
     * mStateMutex inside its idle poll */
    if (startIdleTimer) {
        cancelSoftApIdleShutdown();
        scheduleSoftApIdleShutdown(idleTimeout);
    }
    /* AP-side DHCP (AOSP IpServer starts the tethering DHCP server once the
     * interface is up). Failure is logged, not fatal for the AP itself —
     * the tethering integration (P2) owns the teardown policy. */
    {
        DhcpServer::Config dhcp;
        dhcp.iface = iface;
        dhcp.workDir = dir;
        DhcpServer* server = DhcpServer::create(dhcp);
        if (server->start()) {
            std::lock_guard<std::mutex> lock(mStateMutex);
            mApDhcpServer = server;
        } else {
            fprintf(stderr, "WifiManager E: AP dhcp server failed to start\n");
            delete server;
        }
    }
    return true;
}

bool WifiManager::stopSoftAp() {
    {
        std::lock_guard<std::mutex> lock(mStateMutex);
        if (mWifiApState != WIFI_AP_STATE_ENABLED
                && mWifiApState != WIFI_AP_STATE_ENABLING
                && mWifiApState != WIFI_AP_STATE_FAILED)
            return false;   /* not up */
    }
    cancelSoftApIdleShutdown();
    setWifiApStateAndNotify(WIFI_AP_STATE_DISABLING);
    mHostapd.close();
    const std::string iface = softApInterface();
    const bool stopped = HostapdClient::stopDaemon(
            HostapdClient::configDirectory(iface) + "/hostapd.pid");
    /* DHCP teardown + client/info reset (IpServer teardown order). */
    {
        DhcpServer* server = nullptr;
        {
            std::lock_guard<std::mutex> lock(mStateMutex);
            server = mApDhcpServer;
            mApDhcpServer = nullptr;
            mSoftApClients.clear();
            mSoftApInfo = SoftApInfo();
        }
        delete server;
    }
    if (!iface.empty()) clearIpConfiguration(iface);
    setWifiApStateAndNotify(WIFI_AP_STATE_DISABLED);
    return stopped;
}

bool WifiManager::startSoftAp(const WifiConfiguration* wifiConfig) {
    if (!wifiConfig) return startTetheredHotspot(nullptr);
    SoftApConfiguration::Builder builder;
    /* WifiConfiguration.SSID is the quoted toString form — WifiSsid::fromString
     * is the parser for exactly that shape.
     * Every Builder setter validates and THROWS std::invalid_argument on a
     * bad value (setChannel rejects channel/band pairs like 165@2GHz, exactly
     * the IllegalArgumentException AOSP surfaces to the caller). This is a
     * public API on the process's main path, so the whole build is guarded:
     * a rejected caller value returns false instead of terminating the
     * process through an escaping exception. */
    try {
        builder.setWifiSsid(WifiSsid::fromString(wifiConfig->SSID));
        int band = SoftApConfiguration::BAND_2GHZ;
        if (wifiConfig->apBand == WifiConfiguration::AP_BAND_5GHZ)
            band = SoftApConfiguration::BAND_5GHZ;
        /* AP_BAND_ANY / AP_BAND_60GHZ collapse to 2GHz: the v1 backend is a
         * single-interface AP (bridged bands rejected at render). */
        if (wifiConfig->apChannel > 0)
            builder.setChannel(wifiConfig->apChannel, band);
        else
            builder.setBand(band);
        if (wifiConfig->allowedKeyManagement.test(WifiConfiguration::KeyMgmt::WPA2_PSK)) {
            if (wifiConfig->preSharedKey.empty()) return false;
            builder.setPassphrase(wifiConfig->preSharedKey,
                    SoftApConfiguration::SECURITY_TYPE_WPA2_PSK);
        } else if (!wifiConfig->allowedKeyManagement.test(WifiConfiguration::KeyMgmt::NONE)) {
            return false;   /* key management the backend cannot render */
        }
        builder.setHiddenSsid(wifiConfig->hiddenSSID);
    } catch (const std::invalid_argument& e) {
        fprintf(stderr, "WifiManager E: startSoftAp config rejected: %s\n", e.what());
        return false;
    }
    const SoftApConfiguration config = builder.build();
    return startTetheredHotspot(&config);
}

void WifiManager::addWifiApStateListener(const WifiApStateListener& listener) {
    /* Sticky dispatch like addWifiStateListener (AOSP sticky broadcast):
     * atomic enlist under mStateMutex so no transition lands in the gap;
     * the replay re-reads the current state at drain time (a post-time
     * snapshot could deliver stale state after a fresher notify). */
    {
        std::lock_guard<std::mutex> lock(mStateMutex);
        {
            std::lock_guard<std::mutex> listenersLock(mListenersMutex);
            mWifiApListeners.push_back(listener);
        }
    }
    runOnEventThread([this, listener] {
        /* Registration re-checked, state re-read at drain time (post→drain
         * window + stale-snapshot ordering — see addWifiStateListener). */
        WifiApStateListener replay;
        {
            std::lock_guard<std::mutex> lock(mListenersMutex);
            const auto it = std::find(mWifiApListeners.begin(),
                    mWifiApListeners.end(), listener);
            if (it == mWifiApListeners.end()) return;
            replay = *it;
        }
        int current;
        {
            std::lock_guard<std::mutex> lock(mStateMutex);
            current = mWifiApState;
        }
        replay(current);
    });
}

void WifiManager::removeWifiApStateListener(const WifiApStateListener& listener) {
    std::lock_guard<std::mutex> lock(mListenersMutex);
    mWifiApListeners.erase(std::remove(mWifiApListeners.begin(),
            mWifiApListeners.end(), listener), mWifiApListeners.end());
}

void WifiManager::setWifiApStateAndNotify(int newState) {
    int previous;
    int failureCode = 0;
    {
        std::lock_guard<std::mutex> lock(mStateMutex);
        previous = mWifiApState;
        if (previous == newState) return;
        mWifiApState = newState;
        if (newState == WIFI_AP_STATE_FAILED)
            failureCode = mWifiApFailureReason;
    }
    notifyWifiApStateListeners(newState);
    /* SoftApCallback#onStateChanged rides the same transitions (AOSP fans
     * the single SoftApManager state into both surfaces) — dispatched like
     * every other listener notification: the hostapd monitor thread and the
     * SoftAp idle-timer thread reach this too (the tenth dispatch site; the
     * original seam pass missed it). */
    notifySoftApStateChanged(newState, failureCode);
}

void WifiManager::notifySoftApStateChanged(int state, int failureCode) {
    runOnEventThread([this, state, failureCode] {
        std::vector<SoftApCallback> callbacks;
        {
            std::lock_guard<std::mutex> lock(mListenersMutex);
            callbacks = mSoftApCallbacks;
        }
        for (const SoftApCallback& callback : callbacks)
            callback.onStateChanged(state, failureCode);
    });
}

void WifiManager::notifyWifiApStateListeners(int state) {
    runOnEventThread([this, state] {
        std::vector<WifiApStateListener> listeners;
        {
            std::lock_guard<std::mutex> lock(mListenersMutex);
            listeners = mWifiApListeners;
        }
        for (WifiApStateListener listener : listeners) listener(state);
    });
}

/* --- SoftApCallback plumbing --------------------------------------------------- */

void WifiManager::registerSoftApCallback(const SoftApCallback& callback) {
    /* Sticky: current state, info and capability arrive at registration
     * (the binder path replays them from SoftApManager). Atomic enlist
     * under mStateMutex (State->Listeners nesting, like
     * addWifiStateListener); the replay re-checks registration and re-reads
     * state/info at drain time (fresher than any post-time snapshot). */
    {
        std::lock_guard<std::mutex> lock(mStateMutex);
        {
            std::lock_guard<std::mutex> listenersLock(mListenersMutex);
            mSoftApCallbacks.push_back(callback);
        }
    }
    runOnEventThread([this, callback] {
        SoftApCallback replay;
        {
            std::lock_guard<std::mutex> lock(mListenersMutex);
            const auto it = std::find(mSoftApCallbacks.begin(),
                    mSoftApCallbacks.end(), callback);
            if (it == mSoftApCallbacks.end()) return;
            replay = *it;
        }
        int state;
        int failureCode = 0;
        SoftApInfo info;
        {
            std::lock_guard<std::mutex> lock(mStateMutex);
            state = mWifiApState;
            if (state == WIFI_AP_STATE_FAILED) failureCode = mWifiApFailureReason;
            info = mSoftApInfo;
        }
        replay.onStateChanged(state, failureCode);
        replay.onInfoChanged({info});
        replay.onCapabilityChanged(SoftApCapability());
    });
}

void WifiManager::unregisterSoftApCallback(const SoftApCallback& callback) {
    std::lock_guard<std::mutex> lock(mListenersMutex);
    mSoftApCallbacks.erase(std::remove(mSoftApCallbacks.begin(),
            mSoftApCallbacks.end(), callback), mSoftApCallbacks.end());
}

void WifiManager::notifySoftApClientsChanged(int reasonCode) {
    runOnEventThread([this, reasonCode] {
        std::vector<WifiClient> clients;
        {
            std::lock_guard<std::mutex> lock(mStateMutex);
            clients = mSoftApClients;
        }
        std::vector<SoftApCallback> callbacks;
        {
            std::lock_guard<std::mutex> lock(mListenersMutex);
            callbacks = mSoftApCallbacks;
        }
        for (const SoftApCallback& callback : callbacks)
            callback.onConnectedClientsChanged(clients, reasonCode);
    });
}

void WifiManager::notifySoftApCallbacksInfo() {
    runOnEventThread([this] {
        SoftApInfo info;
        {
            std::lock_guard<std::mutex> lock(mStateMutex);
            info = mSoftApInfo;
        }
        std::vector<SoftApCallback> callbacks;
        {
            std::lock_guard<std::mutex> lock(mListenersMutex);
            callbacks = mSoftApCallbacks;
        }
        for (const SoftApCallback& callback : callbacks)
            callback.onInfoChanged({info});
    });
}

void WifiManager::notifySoftApCallbacksCapability() {
    runOnEventThread([this] {
        std::vector<SoftApCallback> callbacks;
        {
            std::lock_guard<std::mutex> lock(mListenersMutex);
            callbacks = mSoftApCallbacks;
        }
        for (const SoftApCallback& callback : callbacks)
            callback.onCapabilityChanged(SoftApCapability());
    });
}

/* --- Soft AP P3: enforcement, randomization, idle shutdown ------------------- */

void WifiManager::enforceBlockedClient(const MacAddress& mac) {
    std::vector<MacAddress> blocked;
    {
        std::lock_guard<std::mutex> lock(mStateMutex);
        if (!mActiveSoftApConfigValid) return;
        blocked = mActiveSoftApConfig.getBlockedClientList();
    }
    if (std::find(blocked.begin(), blocked.end(), mac) == blocked.end()) return;
    /* deny_mac_file normally rejects these at association already — this is
     * the runtime half (list changes without restart) + the callback. */
    mHostapd.request("DISASSOCIATE " + mac.toString());
    const std::string iface = softApInterface();
    runOnEventThread([this, mac, iface] {
        std::vector<SoftApCallback> callbacks;
        {
            std::lock_guard<std::mutex> lock(mListenersMutex);
            callbacks = mSoftApCallbacks;
        }
        for (const SoftApCallback& callback : callbacks)
            callback.onBlockedClientConnecting(
                    WifiClient(mac, iface),
                    SoftApCallback::SAP_CLIENT_BLOCK_REASON_CODE_BLOCKED_BY_USER);
    });
}

SoftApConfiguration WifiManager::withRandomizedBssid(
        const SoftApConfiguration& config) {
    if (config.getBssid().getBytes().size() == 6) return config;   /* explicit */
    if (config.getMacRandomizationSetting()
            == SoftApConfiguration::RANDOMIZATION_NONE)
        return config;
    /* RANDOMIZATION_PERSISTENT needs the per-SSID persisted address —
     * TODO(porting); a fresh random address each start is the
     * NON_PERSISTENT behavior applied in its place. */
    char text[18];
    snprintf(text, sizeof(text), "02:%02x:%02x:%02x:%02x:%02x",
             rand() & 0xff, rand() & 0xff, rand() & 0xff,
             rand() & 0xff, rand() & 0xff);
    return SoftApConfiguration::Builder(config)
            .setBssid(MacAddress::fromString(text))
            /* an explicit BSSID voids randomization (build() enforces the
             * exclusivity; Builder(other)'s auto-fix only fires when the
             * SOURCE already carries a bssid, not on a later setBssid) */
            .setMacRandomizationSetting(SoftApConfiguration::RANDOMIZATION_NONE)
            .build();
}

void WifiManager::scheduleSoftApIdleShutdown(int64_t timeoutMillis) {
    bool expected = false;
    if (!mSoftApIdleTimerActive.compare_exchange_strong(expected, true)) return;
    mSoftApIdleThread = std::thread([this, timeoutMillis]() {
        const auto deadline = std::chrono::steady_clock::now()
                + std::chrono::milliseconds(timeoutMillis);
        while (mSoftApIdleTimerActive.load()
                && std::chrono::steady_clock::now() < deadline)
            std::this_thread::sleep_for(std::chrono::milliseconds(250));
        if (!mSoftApIdleTimerActive.load()) return;   /* cancelled */
        mSoftApIdleTimerActive.store(false);
        fprintf(stdout, "WifiManager: soft ap idle timeout, shutting down\n");
        softApIdleShutdown();
    });
}

void WifiManager::cancelSoftApIdleShutdown() {
    mSoftApIdleTimerActive.exchange(false);
    /* Join whenever the worker is joinable — not only right after arming it.
     * A NATURAL timer expiry finishes the thread while mSoftApIdleTimerActive
     * is already false (the worker stores false itself before tearing down),
     * so the old exchange-gated join never ran: the finished thread stayed
     * joinable forever, and the next scheduleSoftApIdleShutdown move-assign
     * (or ~WifiManager's member destruction) aborted the process on it.
     * The flag still makes the poll loop exit promptly, so the wait is
     * bounded by one teardown. The self-guard keeps a callback running ON
     * the idle thread (via softApIdleShutdown's notifications) from joining
     * itself — in that case the next cancel joins it. */
    if (mSoftApIdleThread.joinable()
            && mSoftApIdleThread.get_id() != std::this_thread::get_id())
        mSoftApIdleThread.join();
}

void WifiManager::softApIdleShutdown() {
    setWifiApStateAndNotify(WIFI_AP_STATE_DISABLING);
    const std::string iface = softApInterface();
    HostapdClient::stopDaemon(
            HostapdClient::configDirectory(iface) + "/hostapd.pid");
    DhcpServer* server = nullptr;
    {
        std::lock_guard<std::mutex> lock(mStateMutex);
        server = mApDhcpServer;
        mApDhcpServer = nullptr;
        mSoftApClients.clear();
        mSoftApInfo = SoftApInfo();
        mActiveSoftApConfigValid = false;
    }
    delete server;   /* dnsmasq SIGTERM — no thread joins inside */
    if (!iface.empty()) clearIpConfiguration(iface);
    setWifiApStateAndNotify(WIFI_AP_STATE_DISABLED);
}

void WifiManager::refreshSoftApClientsFromHostapd() {
    /* Seed from LIST_CLIENTS (a "MAC ..." line per associated STA); the
     * AP-STA-* event stream keeps it current afterwards. */
    const std::string reply = mHostapd.request("LIST_CLIENTS");
    if (reply.empty() || reply.compare(0, 4, "FAIL") == 0) return;
    const std::string iface = softApInterface();
    std::vector<WifiClient> clients;
    size_t pos = 0;
    while (pos < reply.size()) {
        const size_t nl = reply.find('\n', pos);
        std::string line = reply.substr(pos, nl == std::string::npos
                ? std::string::npos : nl - pos);
        const size_t blank = line.find(' ');
        const std::string first = line.substr(0, blank == std::string::npos
                ? std::string::npos : blank);
        const MacAddress mac = MacAddress::fromString(first);
        if (mac.getBytes().size() == 6)
            clients.push_back(WifiClient(mac, iface));
        if (nl == std::string::npos) break;
        pos = nl + 1;
    }
    std::lock_guard<std::mutex> lock(mStateMutex);
    mSoftApClients = std::move(clients);
}

void WifiManager::refreshSoftApInfoFromHostapd() {
    /* hostapd STATUS carries state/freq/ssid/bssid[channel]; the frequency
     * is what SoftApInfo reports (bandwidth stays AUTO until the nl80211
     * operating-channel query lands). */
    const std::string status = mHostapd.request("STATUS");
    if (status.empty()) return;
    SoftApInfo info;
    size_t pos = 0;
    while (pos < status.size()) {
        const size_t nl = status.find('\n', pos);
        const std::string line = status.substr(pos, nl == std::string::npos
                ? std::string::npos : nl - pos);
        if (line.compare(0, 5, "freq=") == 0)
            info.frequency = atoi(line.c_str() + 5);
        pos = (nl == std::string::npos) ? status.size() : nl + 1;
    }
    std::lock_guard<std::mutex> lock(mStateMutex);
    mSoftApInfo = info;
}

void WifiManager::onHostapdEvent(const HostapdClient::HostapdEvent& event) {
    if (eventIs(event, AP_STA_CONNECTED) || eventIs(event, AP_STA_DISCONNECTED)) {
        /* Positional argument: "<event> <mac>". */
        std::string macText = event.raw;
        if (macText.size() > event.name.size() + 1)
            macText = macText.substr(event.name.size() + 1);
        else
            macText.clear();
        const MacAddress mac = MacAddress::fromString(macText);
        const bool connected = eventIs(event, AP_STA_CONNECTED);
        const std::string iface = softApInterface();
        if (connected) enforceBlockedClient(mac);
        bool becameIdle = false;
        {
            std::lock_guard<std::mutex> lock(mStateMutex);
            const auto it = std::find_if(mSoftApClients.begin(),
                    mSoftApClients.end(),
                    [&mac](const WifiClient& c) { return c.getMacAddress() == mac; });
            if (connected) {
                if (it == mSoftApClients.end())
                    mSoftApClients.push_back(WifiClient(mac, iface));
            } else if (it != mSoftApClients.end()) {
                mSoftApClients.erase(it);
            }
            becameIdle = mSoftApClients.empty();
        }
        /* Idle-shutdown bookkeeping (outside mStateMutex: joining). */
        if (connected) {
            cancelSoftApIdleShutdown();
        } else if (becameIdle) {
            bool autoShutdown;
            int64_t timeout;
            {
                std::lock_guard<std::mutex> lock(mStateMutex);
                autoShutdown = mSoftApAutoShutdownEnabled;
                timeout = mSoftApShutdownTimeoutMillis;
            }
            if (autoShutdown) {
                cancelSoftApIdleShutdown();
                scheduleSoftApIdleShutdown(timeout);
            }
        }
        notifySoftApClientsChanged(0);
    }
}

void WifiManager::onHostapdDisconnected() {
    /* Daemon loss while up is the SoftApManager failure path (AOSP reports
     * WIFI_AP_STATE_FAILED with the last failure reason). */
    {
        std::lock_guard<std::mutex> lock(mStateMutex);
        if (mWifiApState != WIFI_AP_STATE_ENABLED) return;
    }
    setWifiApStateAndNotify(WIFI_AP_STATE_FAILED);
}

void WifiManager::onHostapdReconnected() {
    /* ctrl socket back after a loss: the state machine stays where it was;
     * without a live daemon query we do not resurrect ENABLED here. */
}

} // namespace cdroid
