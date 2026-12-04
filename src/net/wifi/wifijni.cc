/* WifiJniBackend — the Android wifi transport, wpa_ctrl vocabulary in /
 * wpa-format text out (see wifijni.h for the architecture). Java half:
 * org.cdroid.net.WifiBridge (scripts/android_apk/java), registered with
 * RegisterNatives below — the payload .so is dlopen'd by the host, so
 * name-mangled binding would never resolve (same rationale as
 * org.cdroid.bt.BtBridge). */
#include <jni.h>

#include <cstdlib>
#include <cstring>

#include <porting/cdlog.h>

#include <wifi/wifijni.h>
#include <wifi/wifimanager.h>

extern "C" __attribute__((weak)) JavaVM* cdroid_android_java_vm();
extern "C" __attribute__((weak)) jobject cdroid_android_context();

namespace cdroid {

WifiManager* WifiJniBackend::sManager = nullptr;
JavaVM* WifiJniBackend::sVm = nullptr;
jobject WifiJniBackend::sContext = nullptr;
jclass WifiJniBackend::sBridge = nullptr;
jmethodID WifiJniBackend::mInstall = nullptr;
jmethodID WifiJniBackend::mShutdown = nullptr;
jmethodID WifiJniBackend::mWifiState = nullptr;
jmethodID WifiJniBackend::mSetEnabled = nullptr;
jmethodID WifiJniBackend::mStartScan = nullptr;
jmethodID WifiJniBackend::mReconnect = nullptr;
jmethodID WifiJniBackend::mScanResults = nullptr;
jmethodID WifiJniBackend::mConnectionInfo = nullptr;
jmethodID WifiJniBackend::mHasPerms = nullptr;
jmethodID WifiJniBackend::mEnsurePerms = nullptr;

/* wifi states share the android.net.wifi numbering (WIFI_STATE_* 0-4) */
enum { kWifiStateEnabled = 3, kWifiStateUnknown = 4 };

static std::string jstr(JNIEnv* env, jstring s) {
    if (s == nullptr) return std::string();
    const char* chars = env->GetStringUTFChars(s, nullptr);
    std::string out = chars != nullptr ? chars : "";
    if (chars != nullptr) env->ReleaseStringUTFChars(s, chars);
    return out;
}

/* RAII attach (mirrors JniAttach in src/bluetooth/jniclient.cc) */
class WifiJniAttach {
public:
    WifiJniAttach() {
        env = WifiJniBackend::jniEnv(mAttached);
        mVm = mAttached ? WifiJniBackend::hostVm() : nullptr;
    }
    ~WifiJniAttach() {
        if (mAttached && mVm != nullptr) mVm->DetachCurrentThread();
    }
    JNIEnv* env = nullptr;
private:
    JavaVM* mVm = nullptr;
    bool mAttached = false;
};

JNIEnv* WifiJniBackend::jniEnv(bool& attached) {
    attached = false;
    if (sVm == nullptr) return nullptr;
    JNIEnv* env = nullptr;
    if (sVm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) == JNI_OK)
        return env;
    if (sVm->AttachCurrentThread(&env, nullptr) == 0) {
        attached = true;
        return env;
    }
    return nullptr;
}

/* ===================================================================== */
/* bridge binding                                                         */
/* ===================================================================== */

bool WifiJniBackend::ensureBridge() {
    if (sBridge != nullptr) return true;
    if (cdroid_android_java_vm == nullptr || cdroid_android_java_vm() == nullptr
            || cdroid_android_context == nullptr || cdroid_android_context() == nullptr) {
        LOGW("cdnet: host exports no JavaVM/Context — wifi stays degraded");
        return false;
    }
    sVm = cdroid_android_java_vm();
    sContext = cdroid_android_context();

    bool attached = false;
    JNIEnv* env = jniEnv(attached);
    if (env == nullptr) return false;

    /* app class loader, never FindClass (system loader cannot see the
     * payload APK's dex) */
    jclass contextClass = env->GetObjectClass(sContext);
    jmethodID getClassLoader = env->GetMethodID(
            contextClass, "getClassLoader", "()Ljava/lang/ClassLoader;");
    jobject loader = env->CallObjectMethod(sContext, getClassLoader);
    jclass loaderClass = env->GetObjectClass(loader);
    jmethodID loadClass = env->GetMethodID(
            loaderClass, "loadClass", "(Ljava/lang/String;)Ljava/lang/Class;");
    jstring name = env->NewStringUTF("org.cdroid.net.WifiBridge");
    jclass local = static_cast<jclass>(env->CallObjectMethod(loader, loadClass, name));
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
        LOGW("cdnet: WifiBridge class not in the APK (old packaging?)");
        if (attached) sVm->DetachCurrentThread();
        return false;
    }
    sBridge = static_cast<jclass>(env->NewGlobalRef(local));

    static const JNINativeMethod kCallbacks[] = {
        {"onWifiStateChanged",    "(II)V",
         (void*)&WifiJniBackend::onWifiStateChanged},
        {"onScanResultsAvailable", "(Z)V",
         (void*)&WifiJniBackend::onScanResultsAvailable},
        {"onNetworkStateChanged", "(Ljava/lang/String;)V",
         (void*)&WifiJniBackend::onNetworkStateChanged},
        {"onRssiChanged",         "(I)V",
         (void*)&WifiJniBackend::onRssiChanged},
    };
    env->RegisterNatives(sBridge, kCallbacks,
                         sizeof(kCallbacks) / sizeof(kCallbacks[0]));
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
        LOGE("cdnet: RegisterNatives failed — wifi stays degraded");
        env->DeleteGlobalRef(sBridge);
        sBridge = nullptr;
        if (attached) sVm->DetachCurrentThread();
        return false;
    }

#define CACHE(name, javaName, sig) \
    m##name = env->GetStaticMethodID(sBridge, javaName, sig)
    CACHE(Install,        "install",           "(Landroid/content/Context;)Z");
    CACHE(Shutdown,       "shutdown",          "()V");
    CACHE(WifiState,      "wifiState",         "()I");
    CACHE(SetEnabled,     "setWifiEnabled",    "(Z)Z");
    CACHE(StartScan,      "startScan",         "()Z");
    CACHE(Reconnect,      "reconnect",         "()Z");
    CACHE(ScanResults,    "scanResults",       "()Ljava/lang/String;");
    CACHE(ConnectionInfo, "connectionInfo",    "()Ljava/lang/String;");
    CACHE(HasPerms,       "hasRuntimePermissions", "()Z");
    CACHE(EnsurePerms,    "ensurePermissions", "()V");
#undef CACHE

    if (env->ExceptionCheck() || mInstall == nullptr || mConnectionInfo == nullptr) {
        if (env->ExceptionCheck()) env->ExceptionClear();
        LOGE("cdnet: WifiBridge method table incomplete — wifi stays degraded");
        env->DeleteGlobalRef(sBridge);
        sBridge = nullptr;
        if (attached) sVm->DetachCurrentThread();
        return false;
    }

    if (!env->CallStaticBooleanMethod(sBridge, mInstall, sContext)) {
        LOGI("cdnet: no wifi on this device");
        env->DeleteGlobalRef(sBridge);
        sBridge = nullptr;
        if (attached) sVm->DetachCurrentThread();
        return false;
    }
    if (attached) sVm->DetachCurrentThread();
    return true;
}

bool WifiJniBackend::bind(WifiManager* mgr) {
    sManager = mgr;
    if (!ensureBridge()) return false;
    /* warm the caches through WifiManager's own paths, else the first
     * getWifiState()/getConnectionInfo() reads UNKNOWN/stale on a device
     * whose radio was already on (the broadcasts only fire on CHANGES) */
    sManager->setWifiStateAndNotify(callInt0(mWifiState));
    sManager->updateConnectionInfoFromStatus();
    /* one-time location ask: scan results are location-gated */
    ensurePermissions();
    return true;
}

void WifiJniBackend::shutdown() {
    if (sBridge == nullptr) return;
    bool attached = false;
    JNIEnv* env = jniEnv(attached);
    if (env != nullptr) {
        env->CallStaticVoidMethod(sBridge, mShutdown);
        if (env->ExceptionCheck()) env->ExceptionClear();
        env->DeleteGlobalRef(sBridge);
    }
    sBridge = nullptr;
    sManager = nullptr;
    if (attached && sVm != nullptr) sVm->DetachCurrentThread();
}

bool WifiJniBackend::bound() { return sBridge != nullptr; }

/* ===================================================================== */
/* typed JNI call helpers                                                 */
/* ===================================================================== */

std::string WifiJniBackend::callString0(jmethodID id) {
    if (sBridge == nullptr || id == nullptr) return std::string();
    WifiJniAttach ja;
    if (ja.env == nullptr) return std::string();
    jstring result = static_cast<jstring>(ja.env->CallStaticObjectMethod(sBridge, id));
    std::string out;
    if (ja.env->ExceptionCheck()) {
        ja.env->ExceptionClear();   /* SecurityException while perms pending */
    } else {
        out = jstr(ja.env, result);
        if (result != nullptr) ja.env->DeleteLocalRef(result);
    }
    return out;
}

bool WifiJniBackend::callBool0(jmethodID id) {
    if (sBridge == nullptr || id == nullptr) return false;
    WifiJniAttach ja;
    if (ja.env == nullptr) return false;
    jboolean r = ja.env->CallStaticBooleanMethod(sBridge, id);
    if (ja.env->ExceptionCheck()) { ja.env->ExceptionClear(); return false; }
    return r == JNI_TRUE;
}

bool WifiJniBackend::callBoolZ(jmethodID id, bool arg) {
    if (sBridge == nullptr || id == nullptr) return false;
    WifiJniAttach ja;
    if (ja.env == nullptr) return false;
    jboolean r = ja.env->CallStaticBooleanMethod(
            sBridge, id, arg ? JNI_TRUE : JNI_FALSE);
    if (ja.env->ExceptionCheck()) { ja.env->ExceptionClear(); return false; }
    return r == JNI_TRUE;
}

int WifiJniBackend::callInt0(jmethodID id) {
    if (sBridge == nullptr || id == nullptr) return kWifiStateUnknown;
    WifiJniAttach ja;
    if (ja.env == nullptr) return kWifiStateUnknown;
    jint r = ja.env->CallStaticIntMethod(sBridge, id);
    if (ja.env->ExceptionCheck()) { ja.env->ExceptionClear(); return kWifiStateUnknown; }
    return static_cast<int>(r);
}

bool WifiJniBackend::hasLocationPermission() {
    return callBool0(mHasPerms);
}

void WifiJniBackend::ensurePermissions() {
    if (sBridge == nullptr) return;
    WifiJniAttach ja;
    if (ja.env == nullptr) return;
    ja.env->CallStaticVoidMethod(sBridge, mEnsurePerms);
    if (ja.env->ExceptionCheck()) ja.env->ExceptionClear();
}

/* ===================================================================== */
/* wpa-format synthesizers                                                */
/* ===================================================================== */

/* WifiBridge packs: ssid|bssid|mac|rssil|ip|linkspeed|freq (Android quotes
 * the SSID — the wpa STATUS prints it unquoted, ctrl_iface wpa_ssid_txt) */
static std::string unquote(const std::string& s) {
    if (s.size() >= 2 && s.front() == '"' && s.back() == '"')
        return s.substr(1, s.size() - 2);
    return s;
}

std::string WifiJniBackend::synthesizeStatus() {
    const std::string packed = callString0(mConnectionInfo);
    if (packed.empty()) return std::string();
    const size_t f1 = packed.find('|');
    const size_t f2 = packed.find('|', f1 + 1);
    const size_t f6 = packed.rfind('|', packed.rfind('|', packed.rfind('|') - 1) - 1);
    if (f1 == std::string::npos || f2 == std::string::npos || f6 == std::string::npos)
        return std::string();
    const std::string ssid = unquote(packed.substr(0, f1));
    const std::string bssid = packed.substr(f1 + 1, f2 - f1 - 1);
    const std::string rest = packed.substr(f6 + 1);   /* ip|linkspeed|freq */
    const size_t r1 = rest.find('|');
    const size_t r2 = rest.find('|', r1 + 1);
    if (r1 == std::string::npos || r2 == std::string::npos) return std::string();
    const std::string ip = rest.substr(0, r1);
    const std::string freq = rest.substr(r2 + 1);

    std::string out;
    out += "bssid=" + bssid + "\n";
    out += "ssid=" + ssid + "\n";
    out += "freq=" + freq + "\n";
    out += "mode=sta\n";
    out += "wpa_state=" + (bssid.empty() ? std::string("SCANNING")
                                         : std::string("COMPLETED")) + "\n";
    if (!ip.empty() && ip != "0.0.0.0") out += "ip_address=" + ip + "\n";
    return out;
}

std::string WifiJniBackend::synthesizeSignalPoll() {
    const std::string packed = callString0(mConnectionInfo);
    if (packed.empty()) return std::string();
    /* rssil|ip|linkspeed|freq ride at the tail */
    size_t p = packed.find('|');   /* skip ssid */
    p = packed.find('|', p + 1);   /* skip bssid */
    p = packed.find('|', p + 1);   /* skip mac */
    if (p == std::string::npos) return std::string();
    const std::string tail = packed.substr(p + 1);   /* rssil|ip|linkspeed|freq */
    const size_t t1 = tail.find('|');
    const size_t t2 = tail.find('|', t1 + 1);
    const size_t t3 = tail.find('|', t2 + 1);
    if (t1 == std::string::npos || t2 == std::string::npos
            || t3 == std::string::npos)
        return std::string();
    const std::string rssi = tail.substr(0, t1);
    const std::string linkspeed = tail.substr(t2 + 1, t3 - t2 - 1);
    const std::string freq = tail.substr(t3 + 1);
    return "RSSI=" + rssi + "\nLINKSPEED=" + linkspeed + "\nFREQUENCY=" + freq + "\n";
}

std::string WifiJniBackend::synthesizeScanResults() {
    /* WifiBridge rows "bssid|freq|level|flags|ssid" -> wpa TAB-separated
     * text with the SSID printed QUOTED (parseScanResults' expectation) */
    const std::string packed = callString0(mScanResults);
    std::string out = "bssid\tfrequency\tsignal level\tflags\tssid\n";
    size_t start = 0;
    while (start < packed.size()) {
        size_t end = packed.find('\n', start);
        const std::string line = packed.substr(
                start, end == std::string::npos ? std::string::npos : end - start);
        if (end == std::string::npos) start = packed.size();
        else start = end + 1;
        size_t f1 = line.find('|');
        size_t f2 = line.find('|', f1 + 1);
        size_t f3 = line.find('|', f2 + 1);
        size_t f4 = line.find('|', f3 + 1);
        if (f1 == std::string::npos || f2 == std::string::npos
                || f3 == std::string::npos || f4 == std::string::npos)
            continue;
        const std::string ssid = line.substr(f4 + 1);
        out += line.substr(0, f4) + "\t";
        out += ssid.empty() ? ssid : ("\"" + ssid + "\"");
        out += "\n";
    }
    return out;
}

/* ===================================================================== */
/* the translator: wpa vocabulary -> framework calls                      */
/* ===================================================================== */

std::string WifiJniBackend::request(const std::string& cmd) {
    if (sBridge == nullptr) return std::string();
    if (cmd == "STATUS") return synthesizeStatus();
    if (cmd == "SIGNAL_POLL") return synthesizeSignalPoll();
    if (cmd == "SCAN_RESULTS") return synthesizeScanResults();
    if (cmd == "PING") return "PONG";   /* the live-backend heartbeat */
    if (cmd == "SCAN") return callBool0(mStartScan) ? "OK" : "FAIL";
    if (cmd == "RECONNECT" || cmd == "REASSOCIATE")
        return callBool0(mReconnect) ? "OK" : "FAIL";
    /* Everything else — LIST_NETWORKS/ADD_NETWORK/SET_NETWORK/SAVE_CONFIG/
     * the per-network config surface — is the restricted-since-10 app API
     * territory: answer FAIL so the shared requestOk() reports false and
     * the caller degrades honestly (network management stays a system
     * surface on Android). */
    LOGD("cdnet: wpa command '%s' unavailable on Android", cmd.c_str());
    return "FAIL";
}

bool WifiJniBackend::setWifiEnabled(bool enable) {
    return callBoolZ(mSetEnabled, enable);
}

/* ===================================================================== */
/* WifiBridge callbacks -> the shared WifiManager event paths             */
/* ===================================================================== */

void WifiJniBackend::onWifiStateChanged(JNIEnv*, jobject, jint, jint state) {
    if (sManager == nullptr) return;
    /* same numbering as WifiManager::WIFI_STATE_* (0-4) */
    sManager->setWifiStateAndNotify(static_cast<int>(state));
}

void WifiJniBackend::onScanResultsAvailable(JNIEnv*, jobject, jboolean succeeded) {
    if (sManager == nullptr) return;
    if (succeeded) sManager->onScanResultsReady();   /* cache bust + notify */
}

void WifiJniBackend::onNetworkStateChanged(JNIEnv*, jobject, jstring) {
    if (sManager == nullptr) return;
    /* STATUS is synthesized from the CURRENT link, so the shared
     * updateConnectionInfoFromStatus() path fills mConnectionInfo + RSSI
     * exactly like the supplicant event stream does */
    sManager->updateConnectionInfoFromStatus();
}

void WifiJniBackend::onRssiChanged(JNIEnv*, jobject, jint rssi) {
    if (sManager == nullptr) return;
    sManager->onRssiPolled(static_cast<int>(rssi));
}

} // namespace cdroid
