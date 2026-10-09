#ifndef __CDROID_WIFI_JNI_BACKEND_H__
#define __CDROID_WIFI_JNI_BACKEND_H__

/* WifiJniBackend — the Android half of cdnet's wifi transport: a
 * TRANSLATOR, not a reimplementation. WifiManager's shared code speaks
 * wpa_ctrl vocabulary ("STATUS", "SIGNAL_POLL", "SCAN_RESULTS", "SCAN",
 * "RECONNECT", ...) through its transportRequest() seam; on Android this
 * backend answers those requests against the framework's WifiManager (via
 * WifiBridge.java + JNI) and SYNTHESIZES wpa-format text, so every parser
 * in wifimanager.cc (WpaResponseParser) stays shared verbatim across
 * platforms — no parse path is duplicated.
 *
 * Process singleton (bound by WifiManager::initialize; WifiManager is the
 * process singleton it serves). JavaVM/Context come from the payload host
 * through the weak cdroid_android_java_vm()/cdroid_android_context()
 * exports (see jniclient.cc, the cdblue precedent).
 *
 * Privilege notes (normal app payload): setWifiEnabled rides the Settings
 * panel consent on T+; startScan is framework-throttled (repeats return
 * false, not an error); scan results need location permission —
 * hasLocationPermission()/ensurePermissions() exist for the caller to
 * gate UX, exactly like the cdblue pattern. */
#ifndef __ANDROID__
#error "wifijni.h is Android-only (the Linux backend is SupplicantClient)"
#endif

#include <cstdint>
#include <string>

struct _JNIEnv;
struct _JavaVM;
struct _jclass;
struct _jobject;
struct _jmethodID;
struct _jstring;
typedef struct _JNIEnv JNIEnv;
typedef struct _JavaVM JavaVM;
typedef struct _jclass* jclass;
typedef struct _jobject* jobject;
typedef struct _jmethodID* jmethodID;
typedef struct _jstring* jstring;
typedef int jint;
typedef unsigned char jboolean;

namespace cdroid {

class WifiManager;

class WifiJniBackend {
public:
    /* bind receivers + the bridge class; primes the state caches through
     * WifiManager's own refresh paths. Idempotent. */
    static bool bind(WifiManager* mgr);
    static void shutdown();
    static bool bound();

    /* the transportRequest() seam: wpa vocabulary in, wpa-format text out
     * ("OK"/"FAIL"/payload). Unknown commands answer "FAIL" (the shared
     * requestOk() then reports false — the honest degradation). */
    static std::string request(const std::string& cmd);

    /* Radio on/off: T+ apps cannot call setWifiEnabled directly — this
     * rides the panel consent intent through the host activity. */
    static bool setWifiEnabled(bool enable);

    static bool hasLocationPermission();
    static void ensurePermissions();

    /* public for WifiJniAttach (wifijni.cc): its RAII detach needs the vm */
    static JNIEnv* jniEnv(bool& attached);
    static JavaVM* hostVm() { return sVm; }

private:
    WifiJniBackend() = delete;   /* static-only surface */

    /* typed static-call helpers (free functions cannot touch the private
     * statics; jniclient.cc keeps them members for the same reason) */
    static std::string callString0(jmethodID id);
    static bool callBool0(jmethodID id);
    static bool callBoolZ(jmethodID id, bool arg);
    static int callInt0(jmethodID id);

    static bool ensureBridge();

    /* wpa-format synthesizers over WifiBridge's packed strings */
    static std::string synthesizeStatus();
    static std::string synthesizeSignalPoll();
    static std::string synthesizeScanResults();

    /* WifiBridge callbacks (RegisterNatives) — dispatch into the same
     * private WifiManager paths the supplicant event stream drives */
    static void onWifiStateChanged(JNIEnv* env, jobject, jint prev, jint state);
    static void onScanResultsAvailable(JNIEnv* env, jobject, jboolean succeeded);
    static void onNetworkStateChanged(JNIEnv* env, jobject, jstring packed);
    static void onRssiChanged(JNIEnv* env, jobject, jint rssi);

    /* the WifiManager this backend feeds ( WifiManager::getInstance() ) */
    static WifiManager* sManager;
    static JavaVM* sVm;
    static jobject sContext;
    static jclass sBridge;
    static jmethodID mInstall, mShutdown, mWifiState, mSetEnabled, mStartScan,
                     mReconnect, mScanResults, mConnectionInfo,
                     mHasPerms, mEnsurePerms;
};

} // namespace cdroid

#endif /* __CDROID_WIFI_JNI_BACKEND_H__ */
