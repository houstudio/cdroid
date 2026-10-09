/* JniBluetoothClient — BluetoothClient over the framework's own
 * android.bluetooth API (the Android half of the cdblue transport split;
 * bluezclient.cc is the Linux half). Architecture notes in jniclient.h.
 *
 * Java counterpart: org.cdroid.bt.BtBridge (scripts/android_apk/java),
 * loaded through the app class loader; its static native methods are
 * registered below via RegisterNatives — name-mangled binding would not
 * resolve because the payload .so is dlopen'd by the host, never
 * System.loadLibrary'd, so it is not on any classloader's library list. */
#include <jni.h>

#include <cstdlib>
#include <cstring>
#include <chrono>

#include <porting/cdlog.h>

#include <jniclient.h>

/* Host (libtvhal) exports; weak so the module still loads against hosts
 * and test harnesses that predate them. Pure NDK code cannot obtain a
 * JavaVM or a Context on its own — there is no JNI_OnLoad for dlopen'd
 * payloads and no getJavaVM API. */
extern "C" __attribute__((weak)) JavaVM* cdroid_android_java_vm();
extern "C" __attribute__((weak)) jobject cdroid_android_context();

namespace cdroid {

/* the transport behind BluetoothAdapter's singleton (see makeClient) */
JniBluetoothClient* JniBluetoothClient::sInstance = nullptr;

/* framework constants needed on the native side (stable public ABI) */
enum {
    kAdapterStateOff = 10,
    kAdapterStateOn  = 12,
    kBondNone        = 10,
    kBondBonding     = 11,
    kBondBonded      = 12,
    kGattSuccess     = 0,
};

/* BluetoothGattCharacteristic.PROPERTY_* bits -> BlueZ flag vocabulary
 * (the shared BluetoothGatt::discoverServices switch) */
static void propertiesToFlags(int props, std::vector<std::string>& out) {
    if (props & 0x01) out.push_back("broadcast");
    if (props & 0x02) out.push_back("read");
    if (props & 0x04) out.push_back("write-without-response");
    if (props & 0x08) out.push_back("write");
    if (props & 0x40) out.push_back("write");            /* signed write */
    if (props & 0x10) out.push_back("notify");
    if (props & 0x20) out.push_back("indicate");
}

static std::string jstr(JNIEnv* env, jstring s) {
    if (s == nullptr) return std::string();
    const char* chars = env->GetStringUTFChars(s, nullptr);
    std::string out = chars != nullptr ? chars : "";
    if (chars != nullptr) env->ReleaseStringUTFChars(s, chars);
    return out;
}

/* ===================================================================== */
/* lifecycle                                                              */
/* ===================================================================== */

JniBluetoothClient::JniBluetoothClient(const Events& events)
    : mEvents(events) {
    sInstance = this;
    mRunning = true;
    mMonitorThread = std::thread(&JniBluetoothClient::monitorLoop, this);
}

JniBluetoothClient::~JniBluetoothClient() {
    /* tear the Java side down first (unregister receivers, close bearers):
     * it stops the callback faucet at the source, so the monitor join and
     * the global-ref delete below race only against already-draining
     * binder calls, not new ones */
    callVoid0("shutdown", "()V");
    mRunning = false;
    {
        std::lock_guard<std::mutex> lock(mEventMutex);
        mEventCv.notify_all();
    }
    if (mMonitorThread.joinable()) mMonitorThread.join();
    sInstance = nullptr;   /* in-flight callbacks now no-op instead of UAF */
    if (mBridge != nullptr) {
        bool attached = false;
        JNIEnv* env = jniEnv(attached);
        if (env != nullptr) env->DeleteGlobalRef(mBridge);
        if (attached && mVm != nullptr) mVm->DetachCurrentThread();
    }
    mBridge = nullptr;
}

/* ===================================================================== */
/* JNI plumbing                                                           */
/* ===================================================================== */

JNIEnv* JniBluetoothClient::jniEnv(bool& attached) const {
    attached = false;
    if (mVm == nullptr) return nullptr;
    JNIEnv* env = nullptr;
    if (mVm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) == JNI_OK)
        return env;
    if (mVm->AttachCurrentThread(&env, nullptr) == 0) {
        attached = true;
        return env;
    }
    return nullptr;
}

/* RAII attach for the short JNI stretches below */
class JniAttach {
public:
    explicit JniAttach(const JniBluetoothClient* client) {
        env = client->jniEnv(attached);
        vm = client->hostVm();
    }
    ~JniAttach() {
        if (attached && vm != nullptr) vm->DetachCurrentThread();
    }
    JNIEnv* env = nullptr;
private:
    JavaVM* vm = nullptr;
    bool attached = false;
};

bool JniBluetoothClient::ensureBridge() {
    if (mBridge != nullptr) return true;
    if (cdroid_android_java_vm == nullptr || cdroid_android_java_vm() == nullptr) {
        LOGW("cdblue: host exports no JavaVM (old libtvhal?) — Bluetooth stays off");
        return false;
    }
    if (cdroid_android_context == nullptr || cdroid_android_context() == nullptr) {
        LOGW("cdblue: host exports no Context — Bluetooth stays off");
        return false;
    }
    mVm = cdroid_android_java_vm();
    mContext = cdroid_android_context();

    JniAttach ja(this);
    JNIEnv* env = ja.env;
    if (env == nullptr) return false;

    /* the bridge dex lives in the APK — reach it through the app class
     * loader, never FindClass (an attached thread resolves against the
     * system loader, which cannot see app dexes) */
    jclass contextClass = env->GetObjectClass(mContext);
    jmethodID getClassLoader = env->GetMethodID(
            contextClass, "getClassLoader", "()Ljava/lang/ClassLoader;");
    jobject loader = env->CallObjectMethod(mContext, getClassLoader);
    jclass loaderClass = env->GetObjectClass(loader);
    jmethodID loadClass = env->GetMethodID(
            loaderClass, "loadClass", "(Ljava/lang/String;)Ljava/lang/Class;");
    jstring bridgeName = env->NewStringUTF("org.cdroid.bt.BtBridge");
    jclass bridgeLocal = static_cast<jclass>(
            env->CallObjectMethod(loader, loadClass, bridgeName));
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
        LOGW("cdblue: BtBridge class not in the APK (old packaging?)");
        return false;
    }
    mBridge = static_cast<jclass>(env->NewGlobalRef(bridgeLocal));

    /* callbacks BEFORE install(): the receivers install() registers fire
     * through this table */
    static const JNINativeMethod kCallbacks[] = {
        {"onAdapterStateChanged",       "(II)V",
         (void*)&JniBluetoothClient::onAdapterStateChanged},
        {"onLocalNameChanged",          "(Ljava/lang/String;)V",
         (void*)&JniBluetoothClient::onLocalNameChanged},
        {"onDiscoveryStarted",          "()V",
         (void*)&JniBluetoothClient::onDiscoveryStarted},
        {"onDiscoveryFinished",         "()V",
         (void*)&JniBluetoothClient::onDiscoveryFinished},
        {"onDeviceFound",               "(Ljava/lang/String;I)V",
         (void*)&JniBluetoothClient::onDeviceFound},
        {"onBondStateChanged",          "(Ljava/lang/String;II)V",
         (void*)&JniBluetoothClient::onBondStateChanged},
        {"onAclStateChanged",           "(Ljava/lang/String;I)V",
         (void*)&JniBluetoothClient::onAclStateChanged},
        {"onPairingRequest",            "(Ljava/lang/String;II)V",
         (void*)&JniBluetoothClient::onPairingRequest},
        {"onScanResult",                "(Ljava/lang/String;Ljava/lang/String;I[B)V",
         (void*)&JniBluetoothClient::onScanResult},
        {"onGattConnected",             "(Ljava/lang/String;I)V",
         (void*)&JniBluetoothClient::onGattConnected},
        {"onGattDisconnected",          "(Ljava/lang/String;I)V",
         (void*)&JniBluetoothClient::onGattDisconnected},
        {"onGattServicesDiscovered",    "(Ljava/lang/String;I)V",
         (void*)&JniBluetoothClient::onGattServicesDiscovered},
        {"onGattCharacteristicChanged", "(Ljava/lang/String;I[B)V",
         (void*)&JniBluetoothClient::onGattCharacteristicChanged},
        {"onGattCharacteristicRead",    "(Ljava/lang/String;II[B)V",
         (void*)&JniBluetoothClient::onGattCharacteristicRead},
        {"onGattCharacteristicWrite",   "(Ljava/lang/String;II)V",
         (void*)&JniBluetoothClient::onGattCharacteristicWrite},
        {"onGattDescriptorWrite",       "(Ljava/lang/String;I)V",
         (void*)&JniBluetoothClient::onGattDescriptorWrite},
    };
    env->RegisterNatives(mBridge, kCallbacks,
                         sizeof(kCallbacks) / sizeof(kCallbacks[0]));
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
        LOGE("cdblue: RegisterNatives failed — Bluetooth stays off");
        env->DeleteGlobalRef(mBridge);
        mBridge = nullptr;
        return false;
    }

#define CACHE_METHOD(name, javaName, sig) \
    m##name = env->GetStaticMethodID(mBridge, javaName, sig)
    CACHE_METHOD(Install,          "install",               "(Landroid/content/Context;)Z");
    CACHE_METHOD(HasAdapter,       "hasAdapter",            "()Z");
    CACHE_METHOD(AdapterState,     "adapterState",          "()I");
    CACHE_METHOD(Enable,           "adapterEnable",         "()Z");
    CACHE_METHOD(Disable,          "adapterDisable",        "()Z");
    CACHE_METHOD(GetAddress,       "getAddress",            "()Ljava/lang/String;");
    CACHE_METHOD(GetName,          "getName",               "()Ljava/lang/String;");
    CACHE_METHOD(SetName,          "setName",               "(Ljava/lang/String;)Z");
    CACHE_METHOD(IsDiscovering,    "isDiscovering",         "()Z");
    CACHE_METHOD(StartDiscovery,   "startDiscovery",        "()Z");
    CACHE_METHOD(CancelDiscovery,  "cancelDiscovery",       "()Z");
    CACHE_METHOD(BondedSnapshot,   "bondedSnapshot",        "()Ljava/lang/String;");
    CACHE_METHOD(CreateBond,       "createBond",            "(Ljava/lang/String;)Z");
    CACHE_METHOD(RemoveBond,       "removeBond",            "(Ljava/lang/String;)Z");
    CACHE_METHOD(SetAlias,         "setAlias",              "(Ljava/lang/String;Ljava/lang/String;)Z");
    CACHE_METHOD(StartLeScan,      "startLeScan",           "(Ljava/lang/String;I)Z");
    CACHE_METHOD(StopLeScan,       "stopLeScan",            "()V");
    CACHE_METHOD(GattConnect,      "gattConnect",           "(Ljava/lang/String;)Z");
    CACHE_METHOD(GattDisconnect,   "gattDisconnect",        "(Ljava/lang/String;)V");
    CACHE_METHOD(GattClose,        "gattClose",             "(Ljava/lang/String;)V");
    CACHE_METHOD(GattDiscover,     "gattDiscoverServices",  "(Ljava/lang/String;)Z");
    CACHE_METHOD(GattServiceList,  "gattServiceList",       "(Ljava/lang/String;)Ljava/lang/String;");
    CACHE_METHOD(GattCharList,     "gattCharacteristicList","(Ljava/lang/String;I)Ljava/lang/String;");
    CACHE_METHOD(GattRead,         "gattRead",              "(Ljava/lang/String;I)Z");
    CACHE_METHOD(GattWrite,        "gattWrite",             "(Ljava/lang/String;I[BZ)Z");
    CACHE_METHOD(GattSetNotify,    "gattSetNotify",         "(Ljava/lang/String;IZ)I");
    CACHE_METHOD(ReplyPin,         "replyPin",              "(Ljava/lang/String;Ljava/lang/String;)Z");
    CACHE_METHOD(ReplyPasskey,     "replyPasskey",          "(Ljava/lang/String;I)Z");
    CACHE_METHOD(ReplyConfirm,     "replyConfirm",          "(Ljava/lang/String;Z)Z");
    CACHE_METHOD(CancelPairingInput, "cancelPairingInput",  "(Ljava/lang/String;)Z");
    CACHE_METHOD(EnsurePerms,      "ensurePermissions",     "()V");
    CACHE_METHOD(HasPerms,         "hasRuntimePermissions", "()Z");
    CACHE_METHOD(Shutdown,         "shutdown",              "()V");
#undef CACHE_METHOD

    /* a wrong descriptor leaves a pending NoSuchMethodError (and a null
     * id) — calling anything next with it is undefined behavior/abort.
     * Clear and bail loud instead. */
    if (env->ExceptionCheck() || mInstall == nullptr || mStartLeScan == nullptr
            || mGattSetNotify == nullptr || mShutdown == nullptr) {
        if (env->ExceptionCheck()) env->ExceptionClear();
        LOGE("cdblue: BtBridge method table incomplete (BtBridge.java out of "
             "sync with jniclient.cc?) — Bluetooth stays off");
        env->DeleteGlobalRef(mBridge);
        mBridge = nullptr;
        return false;
    }

    if (!env->CallStaticBooleanMethod(mBridge, mInstall, mContext)) {
        LOGI("cdblue: no Bluetooth adapter on this device");
        env->DeleteGlobalRef(mBridge);
        mBridge = nullptr;
        return false;
    }
    mHasAdapterFlag = true;

    /* the one-time permission ask (S+): the radio can be present but every
     * op SecurityException-fails until BLUETOOTH_SCAN/CONNECT are granted */
    env->CallStaticVoidMethod(mBridge, mEnsurePerms);
    return true;
}

bool JniBluetoothClient::callBool0(const char* method, const char* sig) {
    if (mBridge == nullptr) return false;
    JniAttach ja(this);
    if (ja.env == nullptr) return false;
    jmethodID id = ja.env->GetStaticMethodID(mBridge, method, sig);
    if (id == nullptr) { ja.env->ExceptionClear(); return false; }
    jboolean r = ja.env->CallStaticBooleanMethod(mBridge, id);
    if (ja.env->ExceptionCheck()) { ja.env->ExceptionClear(); return false; }
    return r == JNI_TRUE;
}

bool JniBluetoothClient::callBoolS(const char* method, const char* sig,
                                   const std::string& arg) {
    if (mBridge == nullptr) return false;
    JniAttach ja(this);
    if (ja.env == nullptr) return false;
    jmethodID id = ja.env->GetStaticMethodID(mBridge, method, sig);
    if (id == nullptr) { ja.env->ExceptionClear(); return false; }
    jstring jarg = ja.env->NewStringUTF(arg.c_str());
    jboolean r = ja.env->CallStaticBooleanMethod(mBridge, id, jarg);
    ja.env->DeleteLocalRef(jarg);
    if (ja.env->ExceptionCheck()) { ja.env->ExceptionClear(); return false; }
    return r == JNI_TRUE;
}

void JniBluetoothClient::callVoid0(const char* method, const char* sig) {
    if (mBridge == nullptr) return;
    JniAttach ja(this);
    if (ja.env == nullptr) return;
    jmethodID id = ja.env->GetStaticMethodID(mBridge, method, sig);
    if (id == nullptr) { ja.env->ExceptionClear(); return; }
    ja.env->CallStaticVoidMethod(mBridge, id);
    if (ja.env->ExceptionCheck()) ja.env->ExceptionClear();
}

void JniBluetoothClient::callVoidS(const char* method, const char* sig,
                                   const std::string& arg) {
    if (mBridge == nullptr) return;
    JniAttach ja(this);
    if (ja.env == nullptr) return;
    jmethodID id = ja.env->GetStaticMethodID(mBridge, method, sig);
    if (id == nullptr) { ja.env->ExceptionClear(); return; }
    jstring jarg = ja.env->NewStringUTF(arg.c_str());
    ja.env->CallStaticVoidMethod(mBridge, id, jarg);
    ja.env->DeleteLocalRef(jarg);
    if (ja.env->ExceptionCheck()) ja.env->ExceptionClear();
}

int JniBluetoothClient::callIntS(const char* method, const char* sig,
                                 const std::string& arg, jint arg2) {
    if (mBridge == nullptr) return 0;
    JniAttach ja(this);
    if (ja.env == nullptr) return 0;
    jmethodID id = ja.env->GetStaticMethodID(mBridge, method, sig);
    if (id == nullptr) { ja.env->ExceptionClear(); return 0; }
    jstring jarg = ja.env->NewStringUTF(arg.c_str());
    jint r = ja.env->CallStaticIntMethod(mBridge, id, jarg, arg2);
    ja.env->DeleteLocalRef(jarg);
    if (ja.env->ExceptionCheck()) { ja.env->ExceptionClear(); return 0; }
    return static_cast<int>(r);
}

std::string JniBluetoothClient::callString0(const char* method, const char* sig) {
    if (mBridge == nullptr) return std::string();
    JniAttach ja(this);
    if (ja.env == nullptr) return std::string();
    jmethodID id = ja.env->GetStaticMethodID(mBridge, method, sig);
    if (id == nullptr) { ja.env->ExceptionClear(); return std::string(); }
    jstring result = static_cast<jstring>(
            ja.env->CallStaticObjectMethod(mBridge, id));
    std::string out;
    if (ja.env->ExceptionCheck()) {
        ja.env->ExceptionClear();   /* SecurityException while perms pending */
    } else {
        out = jstr(ja.env, result);
        if (result != nullptr) ja.env->DeleteLocalRef(result);
    }
    return out;
}

std::string JniBluetoothClient::callStringS(const char* method, const char* sig,
                                            const std::string& arg) {
    if (mBridge == nullptr) return std::string();
    JniAttach ja(this);
    if (ja.env == nullptr) return std::string();
    jmethodID id = ja.env->GetStaticMethodID(mBridge, method, sig);
    if (id == nullptr) { ja.env->ExceptionClear(); return std::string(); }
    jstring jarg = ja.env->NewStringUTF(arg.c_str());
    jstring result = static_cast<jstring>(
            ja.env->CallStaticObjectMethod(mBridge, id, jarg));
    ja.env->DeleteLocalRef(jarg);
    std::string out;
    if (ja.env->ExceptionCheck()) {
        ja.env->ExceptionClear();
    } else {
        out = jstr(ja.env, result);
        if (result != nullptr) ja.env->DeleteLocalRef(result);
    }
    return out;
}

/* ===================================================================== */
/* connect / monitor                                                      */
/* ===================================================================== */

bool JniBluetoothClient::connect() {
    if (mConnected.load()) return true;
    std::lock_guard<std::mutex> connectLock(mConnectMutex);
    if (mConnected.load()) return true;   /* lost the race to the monitor thread */
    if (!ensureBridge()) return false;
    if (!refreshManagedObjects()) return false;
    mConnected = true;
    LOGI("cdblue: BtBridge bound, adapter %s",
         mHasAdapterFlag ? "present" : "absent");
    return true;
}

bool JniBluetoothClient::isConnected() const { return mConnected.load(); }

void JniBluetoothClient::monitorLoop() {
    bool attached = false;
    JNIEnv* env = jniEnv(attached);   /* attach: this thread does JNI + Events */
    (void)env;
    while (mRunning.load()) {
        if (!mConnected.load()) {
            connect();   /* BluezClient parity: keep retrying in background */
            std::this_thread::sleep_for(std::chrono::seconds(2));
            continue;
        }
        std::vector<std::function<void()>> batch;
        {
            std::unique_lock<std::mutex> lock(mEventMutex);
            mEventCv.wait_for(lock, std::chrono::seconds(2),
                              [this] { return !mEventQueue.empty() || !mRunning.load(); });
            if (!mRunning.load()) break;
            batch.swap(mEventQueue);
        }
        /* run OUTSIDE every lock — handlers may issue synchronous calls */
        for (auto& fn : batch) fn();
    }
    if (attached && mVm != nullptr) mVm->DetachCurrentThread();
}

void JniBluetoothClient::queueEvent(std::function<void()> fn) {
    std::lock_guard<std::mutex> lock(mEventMutex);
    mEventQueue.push_back(std::move(fn));
    mEventCv.notify_all();
}

void JniBluetoothClient::queueAdapterBool(std::string name, bool value) {
    queueEvent([this, name, value] {
        if (mEvents.onAdapterBoolChanged) mEvents.onAdapterBoolChanged(name, value);
    });
}

void JniBluetoothClient::queueAdapterString(std::string name, std::string value) {
    queueEvent([this, name, value] {
        if (mEvents.onAdapterStringChanged) mEvents.onAdapterStringChanged(name, value);
    });
}

void JniBluetoothClient::queueDeviceAdded(Device device) {
    queueEvent([this, device] {
        if (mEvents.onDeviceAdded) mEvents.onDeviceAdded(device);
    });
}

void JniBluetoothClient::queuePropertyChanged(Device device, const std::string& name) {
    queueEvent([this, device, name] {
        if (mEvents.onDevicePropertyChanged)
            mEvents.onDevicePropertyChanged(device, name);
    });
}

/* ===================================================================== */
/* adapter                                                                */
/* ===================================================================== */

bool JniBluetoothClient::hasAdapter() const { return mHasAdapterFlag; }

std::string JniBluetoothClient::adapterPath() const {
    /* objectPath is an opaque cache key on the consumer side; a constant
     * reads better in logs than an empty string */
    return mHasAdapterFlag ? "android:default" : std::string();
}

bool JniBluetoothClient::getAdapterBool(const std::string& name, bool& value) const {
    /* cached reads only — the snapshot and the events maintain these (the
     * BluezClient contract: an app-thread getter never pays a JNI hop).
     * Binder callbacks write the same fields: take the cache lock. */
    std::lock_guard<std::mutex> lock(mCacheMutex);
    if (name == "Powered")    { value = mPowered;    return true; }
    if (name == "Discovering"){ value = mDiscovering; return true; }
    return false;
}

bool JniBluetoothClient::getAdapterString(const std::string& name,
                                          std::string& value) const {
    std::lock_guard<std::mutex> lock(mCacheMutex);
    if (name == "Alias")   { value = mAlias;          return true; }
    if (name == "Address") { value = mAdapterAddress; return true; }
    return false;
}

bool JniBluetoothClient::setAdapterBool(const std::string& name, bool value) {
    if (mBridge == nullptr || name != "Powered") return false;
    if (!callBool0("hasRuntimePermissions", "()Z")) {
        callVoid0("ensurePermissions", "()V");  /* async dialog; fails now, works after grant */
        return false;
    }
    return value ? callBool0("adapterEnable", "()Z")
                 : callBool0("adapterDisable", "()Z");
}

bool JniBluetoothClient::setAdapterString(const std::string& name,
                                          const std::string& value) {
    if (mBridge == nullptr || name != "Alias") return false;
    if (!callBool0("hasRuntimePermissions", "()Z")) return false;
    JniAttach ja(this);
    if (ja.env == nullptr) return false;
    jstring jname = ja.env->NewStringUTF(value.c_str());
    jboolean r = ja.env->CallStaticBooleanMethod(mBridge, mSetName, jname);
    ja.env->DeleteLocalRef(jname);
    if (ja.env->ExceptionCheck()) { ja.env->ExceptionClear(); return false; }
    return r == JNI_TRUE;
}

bool JniBluetoothClient::startDiscovery() {
    if (mBridge == nullptr) return false;
    if (!callBool0("hasRuntimePermissions", "()Z")) {
        callVoid0("ensurePermissions", "()V");
        return false;
    }
    return callBool0("startDiscovery", "()Z");
}

bool JniBluetoothClient::cancelDiscovery() {
    if (mBridge == nullptr) return false;
    /* cancel whatever discovery form is active: classic inquiry or the
     * LE scanner (startLeDiscovery's) — otherwise the scanner keeps
     * chewing the controller at LOW_LATENCY forever */
    bool le = false;
    {
        std::lock_guard<std::mutex> lock(mCacheMutex);
        le = mLeScanning;
        mLeScanning = false;
    }
    if (le) callVoid0("stopLeScan", "()V");
    return callBool0("cancelDiscovery", "()Z");
}

/* ===================================================================== */
/* bonding                                                                */
/* ===================================================================== */

bool JniBluetoothClient::pairDevice(const std::string& address) {
    if (mBridge == nullptr) return false;
    if (!callBool0("hasRuntimePermissions", "()Z")) return false;
    return callBoolS("createBond", "(Ljava/lang/String;)Z", address);
}

bool JniBluetoothClient::removeDevice(const std::string& address) {
    if (mBridge == nullptr) return false;
    return callBoolS("removeBond", "(Ljava/lang/String;)Z", address);
}

bool JniBluetoothClient::setDeviceAlias(const std::string& address,
                                        const std::string& alias) {
    if (mBridge == nullptr) return false;
    JniAttach ja(this);
    if (ja.env == nullptr) return false;
    jstring jaddr = ja.env->NewStringUTF(address.c_str());
    jstring jalias = ja.env->NewStringUTF(alias.c_str());
    jboolean r = ja.env->CallStaticBooleanMethod(mBridge, mSetAlias, jaddr, jalias);
    ja.env->DeleteLocalRef(jaddr);
    ja.env->DeleteLocalRef(jalias);
    if (ja.env->ExceptionCheck()) { ja.env->ExceptionClear(); return false; }
    return r == JNI_TRUE;
}

bool JniBluetoothClient::setDeviceTrusted(const std::string&, bool) {
    /* AOSP's stack trusts every bonded device at bond completion (the
     * btif storage path) — nothing to do here; the BlueZ backend needs
     * the explicit flag only because BlueZ defaults to untrusted. */
    return true;
}

/* ===================================================================== */
/* LE scan                                                                */
/* ===================================================================== */

bool JniBluetoothClient::startLeDiscovery(const std::vector<std::string>& uuidFilter,
                                          int16_t rssiThreshold) {
    if (mBridge == nullptr) return false;
    if (!callBool0("hasRuntimePermissions", "()Z")) {
        callBool0("ensurePermissions", "()V");
        return false;
    }
    {
        std::lock_guard<std::mutex> lock(mCacheMutex);
        mLeUuidFilter = uuidFilter;
        mRssiThreshold = rssiThreshold;
        mLeScanning = true;   /* cleared by cancelDiscovery / stop failures */
    }
    std::string csv;
    for (const auto& u : uuidFilter) {
        if (!csv.empty()) csv += ',';
        csv += u;
    }
    JniAttach ja(this);
    if (ja.env == nullptr) return false;
    jstring jcsv = ja.env->NewStringUTF(csv.c_str());
    jboolean r = ja.env->CallStaticBooleanMethod(
            mBridge, mStartLeScan, jcsv, static_cast<jint>(rssiThreshold));
    ja.env->DeleteLocalRef(jcsv);
    if (ja.env->ExceptionCheck()) { ja.env->ExceptionClear(); return false; }
    if (r != JNI_TRUE) {
        std::lock_guard<std::mutex> lock(mCacheMutex);
        mLeScanning = false;
        return false;
    }
    return true;
}

/* ===================================================================== */
/* GATT bearer                                                            */
/* ===================================================================== */

bool JniBluetoothClient::connectDevice(const std::string& address) {
    if (mBridge == nullptr) return false;
    if (!callBool0("hasRuntimePermissions", "()Z")) return false;

    std::lock_guard<std::mutex> opLock(mGattOpMutex);
    /* reset the wait edges BEFORE the submit (the refreshManagedObjects/
     * gattRead order): a callback firing between submit and gattWaitFor
     * would otherwise have its edge erased by the reset — lost wakeup,
     * 8s stall, false failure on a live bearer */
    auto wait = gattWaitFor(address);
    if (!callBoolS("gattConnect", "(Ljava/lang/String;)Z", address)) return false;

    /* BlueZ Device1.Connect returns when the bearer is up; mirror that by
     * waiting for onGattConnected (the framework connect is async). The
     * predicate is failure-aware: a rejected connect (status 133 arrives
     * as onGattDisconnected) settles lastStatus and we return promptly
     * instead of burning the full timeout. */
    std::unique_lock<std::mutex> lk(wait->mutex);
    if (!waitFor(lk, wait->cv,
                 [&] { return wait->connected || wait->lastStatus != -1; },
                 8000))
        return false;
    if (!wait->connected) return false;

    {
        std::lock_guard<std::mutex> lock(mCacheMutex);
        Device d;
        if (findDeviceLocked(address, d)) {
            d.connected = true;
            upsertDeviceLocked(d, "Connected");
        }
    }
    return true;
}

bool JniBluetoothClient::disconnectDevice(const std::string& address) {
    if (mBridge == nullptr) return false;
    callVoidS("gattDisconnect", "(Ljava/lang/String;)V", address);
    return true;
}

bool JniBluetoothClient::connectDeviceProfile(const std::string&,
                                              const std::string&) {
    /* no public app-level profile-connect API on Android (HID/A2DP/HFP
     * connect from the system UI / settings only) */
    LOGW("cdblue: connectDeviceProfile is not available on Android");
    return false;
}

bool JniBluetoothClient::disconnectDeviceProfile(const std::string&,
                                                 const std::string&) {
    LOGW("cdblue: disconnectDeviceProfile is not available on Android");
    return false;
}

/* ===================================================================== */
/* GATT caches / io                                                       */
/* ===================================================================== */

std::string JniBluetoothClient::svcKey(const std::string& address, int instanceId) {
    return address + "/" + std::to_string(instanceId);
}

std::string JniBluetoothClient::chrKey(const std::string& address, int svcId,
                                       int chrId) {
    return svcKey(address, svcId) + "/" + std::to_string(chrId);
}

bool JniBluetoothClient::parseChrKey(const std::string& key, std::string& address,
                                     int& chrId) {
    /* "<address>/<svcId>/<chrId>": the ids ride after the last two slashes */
    size_t c1 = key.rfind('/');
    if (c1 == std::string::npos) return false;
    size_t c2 = key.rfind('/', c1 - 1);
    if (c2 == std::string::npos) return false;
    address = key.substr(0, c2);
    chrId = atoi(key.substr(c1 + 1).c_str());
    return !address.empty();
}

std::vector<std::string> JniBluetoothClient::splitLines(const std::string& packed) {
    std::vector<std::string> lines;
    size_t start = 0;
    while (start < packed.size()) {
        size_t end = packed.find('\n', start);
        if (end == std::string::npos) {
            lines.push_back(packed.substr(start));
            break;
        }
        lines.push_back(packed.substr(start, end - start));
        start = end + 1;
    }
    return lines;
}

std::vector<std::string> JniBluetoothClient::splitFields(const std::string& packed) {
    std::vector<std::string> fields;
    size_t start = 0;
    while (true) {
        size_t end = packed.find('|', start);
        if (end == std::string::npos) { fields.push_back(packed.substr(start)); break; }
        fields.push_back(packed.substr(start, end - start));
        start = end + 1;
    }
    return fields;
}

std::shared_ptr<JniBluetoothClient::GattWait>
JniBluetoothClient::gattWaitFor(const std::string& address) {
    std::lock_guard<std::mutex> lock(mWaitsMutex);
    auto& w = mGattWaits[address];
    if (!w) {
        w = std::make_shared<GattWait>();
    } else {
        /* new connection cycle: reset the edges the next wait polls. Under
         * wait->mutex and BEFORE the matching Java submit (callers hold
         * mGattOpMutex, so no other submit+wait can be in flight) — a
         * callback racing in between cannot have its edge erased. */
        std::lock_guard<std::mutex> wl(w->mutex);
        w->connected = false;
        w->servicesFound = false;
        w->readDone = false;
        w->readValue.clear();
        w->lastStatus = -1;
        w->expectedInstanceId = -1;
        w->descriptorDone = false;
        w->descriptorStatus = -1;
    }
    return w;
}

bool JniBluetoothClient::waitFor(std::unique_lock<std::mutex>& lk,
                                 std::condition_variable& cv,
                                 const std::function<bool()>& done,
                                 int timeoutMs) {
    return cv.wait_for(lk, std::chrono::milliseconds(timeoutMs),
                       [&] { return done() || !mRunning.load(); });
}

void JniBluetoothClient::refreshGattCachesLocked(const std::string& address) {
    /* caller holds mCacheMutex; pulls only — the blocking discover+wait
     * lives in refreshManagedObjects, which drops the lock first */
    std::string services = callStringS(
            "gattServiceList", "(Ljava/lang/String;)Ljava/lang/String;", address);
    for (const std::string& line : splitLines(services)) {
        std::vector<std::string> f = splitFields(line);
        if (f.size() < 2) continue;
        const int svcId = atoi(f[0].c_str());
        GattService svc;
        svc.objectPath = svcKey(address, svcId);
        svc.devicePath = address;
        svc.uuid = f[1];
        mGattServices[svc.objectPath] = svc;

        JniAttach ja(this);
        if (ja.env == nullptr) continue;
        jstring jaddr = ja.env->NewStringUTF(address.c_str());
        jstring charsRaw = static_cast<jstring>(ja.env->CallStaticObjectMethod(
                mBridge, mGattCharList, jaddr, static_cast<jint>(svcId)));
        ja.env->DeleteLocalRef(jaddr);
        std::string chars;
        if (ja.env->ExceptionCheck()) {
            ja.env->ExceptionClear();
        } else {
            chars = jstr(ja.env, charsRaw);
            if (charsRaw != nullptr) ja.env->DeleteLocalRef(charsRaw);
        }
        for (const std::string& cline : splitLines(chars)) {
            std::vector<std::string> cf = splitFields(cline);
            if (cf.size() < 3) continue;
            GattCharacteristic ch;
            ch.objectPath = chrKey(address, svcId, atoi(cf[0].c_str()));
            ch.servicePath = svc.objectPath;
            ch.uuid = cf[1];
            propertiesToFlags(atoi(cf[2].c_str()), ch.flags);
            /* keep any value/notifying state an earlier refresh learned */
            auto old = mGattChars.find(ch.objectPath);
            if (old != mGattChars.end()) {
                ch.value = old->second.value;
                ch.notifying = old->second.notifying;
            }
            mGattChars[ch.objectPath] = ch;
        }
    }
}

std::vector<BluetoothClient::GattService>
JniBluetoothClient::getGattServices(const std::string& deviceAddress) const {
    std::lock_guard<std::mutex> lock(mCacheMutex);
    std::vector<GattService> out;
    for (auto& kv : mGattServices)
        if (kv.second.devicePath == deviceAddress) out.push_back(kv.second);
    return out;
}

std::vector<BluetoothClient::GattCharacteristic>
JniBluetoothClient::getGattCharacteristics(const std::string& servicePath) const {
    std::lock_guard<std::mutex> lock(mCacheMutex);
    std::vector<GattCharacteristic> out;
    for (auto& kv : mGattChars)
        if (kv.second.servicePath == servicePath) out.push_back(kv.second);
    return out;
}

bool JniBluetoothClient::gattRead(const std::string& characteristicPath,
                                  std::vector<uint8_t>& out) {
    if (mBridge == nullptr) return false;
    std::string address;
    int chrId = 0;
    if (!parseChrKey(characteristicPath, address, chrId)) return false;

    std::lock_guard<std::mutex> opLock(mGattOpMutex);
    auto wait = gattWaitFor(address);   /* resets readDone/expectedInstanceId */
    {
        std::lock_guard<std::mutex> lk(wait->mutex);
        wait->expectedInstanceId = chrId;   /* completion is matched to this read */
    }
    if (!callBoolS("gattRead", "(Ljava/lang/String;I)Z", address)) return false;

    std::unique_lock<std::mutex> lk(wait->mutex);
    if (!waitFor(lk, wait->cv, [&] { return wait->readDone; }, 5000)) return false;
    if (wait->lastStatus != kGattSuccess) return false;
    out = wait->readValue;
    wait->expectedInstanceId = -1;
    {
        std::lock_guard<std::mutex> lock(mCacheMutex);
        auto it = mGattChars.find(characteristicPath);
        if (it != mGattChars.end()) it->second.value = out;
    }
    return true;
}

bool JniBluetoothClient::gattWrite(const std::string& characteristicPath,
                                   const std::vector<uint8_t>& value,
                                   bool withoutResponse) {
    if (mBridge == nullptr) return false;
    std::string address;
    int chrId = 0;
    if (!parseChrKey(characteristicPath, address, chrId)) return false;
    JniAttach ja(this);
    if (ja.env == nullptr) return false;
    jstring jaddr = ja.env->NewStringUTF(address.c_str());
    jbyteArray jvalue = ja.env->NewByteArray(static_cast<jsize>(value.size()));
    if (!value.empty()) {
        ja.env->SetByteArrayRegion(jvalue, 0, static_cast<jsize>(value.size()),
                                   reinterpret_cast<const jbyte*>(value.data()));
    }
    jboolean r = ja.env->CallStaticBooleanMethod(
            mBridge, mGattWrite, jaddr, static_cast<jint>(chrId), jvalue,
            withoutResponse ? JNI_TRUE : JNI_FALSE);
    ja.env->DeleteLocalRef(jaddr);
    ja.env->DeleteLocalRef(jvalue);
    if (ja.env->ExceptionCheck()) { ja.env->ExceptionClear(); return false; }
    if (r == JNI_TRUE) {
        std::lock_guard<std::mutex> lock(mCacheMutex);
        auto it = mGattChars.find(characteristicPath);
        if (it != mGattChars.end()) it->second.value = value;
    }
    return r == JNI_TRUE;
}

bool JniBluetoothClient::gattSetNotify(const std::string& characteristicPath,
                                       bool enable) {
    if (mBridge == nullptr) return false;
    std::string address;
    int chrId = 0;
    if (!parseChrKey(characteristicPath, address, chrId)) return false;

    std::lock_guard<std::mutex> opLock(mGattOpMutex);
    auto wait = gattWaitFor(address);
    /* 0 = failed, 1 = CCCD write submitted, 2 = enabled with no CCCD */
    const int r = callIntS("gattSetNotify", "(Ljava/lang/String;IZ)I", address,
                           static_cast<jint>(chrId));
    if (r == 0) return false;
    if (r == 1) {
        /* the CCCD write is the real handshake — without it most
         * peripherals never push; wait for onGattDescriptorWrite */
        std::unique_lock<std::mutex> lk(wait->mutex);
        if (!waitFor(lk, wait->cv, [&] { return wait->descriptorDone; }, 3000)
                || wait->descriptorStatus != kGattSuccess)
            return false;
    }
    {
        std::lock_guard<std::mutex> lock(mCacheMutex);
        auto it = mGattChars.find(characteristicPath);
        if (it != mGattChars.end()) it->second.notifying = enable;
    }
    return true;
}

/* ===================================================================== */
/* pairing agent                                                          */
/* ===================================================================== */

bool JniBluetoothClient::registerAgent(const std::string&) {
    /* Android pairing is driven by the system UI; there is no app-level
     * agent to register. Pairing requests (when the platform still
     * delivers ACTION_PAIRING_REQUEST) surface through Events. */
    return true;
}

/* The pending request is single-shot (the BlueZ agent's is consumed by
 * the reply) — pop it before answering so a second reply is rejected. */
#define POP_PENDING(kindMatch) \
    std::string address; \
    { \
        std::lock_guard<std::mutex> lock(mPairingMutex); \
        if (kindMatch) { \
            address = mPendingPairingAddress; \
            mPendingPairingAddress.clear(); \
            mPendingPairingKind = -1; \
        } else { \
            return false; \
        } \
    }

bool JniBluetoothClient::replyPairingPin(const std::string& pin) {
    POP_PENDING(mPendingPairingKind != 0);
    if (mBridge == nullptr || address.empty()) return false;
    JniAttach ja(this);
    if (ja.env == nullptr) return false;
    jstring jaddr = ja.env->NewStringUTF(address.c_str());
    jstring jpin = ja.env->NewStringUTF(pin.c_str());
    jboolean r = ja.env->CallStaticBooleanMethod(mBridge, mReplyPin, jaddr, jpin);
    ja.env->DeleteLocalRef(jaddr);
    ja.env->DeleteLocalRef(jpin);
    if (ja.env->ExceptionCheck()) { ja.env->ExceptionClear(); return false; }
    return r == JNI_TRUE;
}

bool JniBluetoothClient::replyPairingPasskey(uint32_t passkey) {
    POP_PENDING(mPendingPairingKind != 1);
    if (mBridge == nullptr || address.empty()) return false;
    JniAttach ja(this);
    if (ja.env == nullptr) return false;
    jstring jaddr = ja.env->NewStringUTF(address.c_str());
    jboolean r = ja.env->CallStaticBooleanMethod(
            mBridge, mReplyPasskey, jaddr, static_cast<jint>(passkey));
    ja.env->DeleteLocalRef(jaddr);
    if (ja.env->ExceptionCheck()) { ja.env->ExceptionClear(); return false; }
    return r == JNI_TRUE;
}

bool JniBluetoothClient::replyPairingConfirmation(bool confirm) {
    POP_PENDING(mPendingPairingKind != 2 && mPendingPairingKind != 3);
    if (mBridge == nullptr || address.empty()) return false;
    JniAttach ja(this);
    if (ja.env == nullptr) return false;
    jstring jaddr = ja.env->NewStringUTF(address.c_str());
    jboolean r = ja.env->CallStaticBooleanMethod(
            mBridge, mReplyConfirm, jaddr, confirm ? JNI_TRUE : JNI_FALSE);
    ja.env->DeleteLocalRef(jaddr);
    if (ja.env->ExceptionCheck()) { ja.env->ExceptionClear(); return false; }
    return r == JNI_TRUE;
}

void JniBluetoothClient::cancelPairingReply() {
    std::string address;
    {
        std::lock_guard<std::mutex> lock(mPairingMutex);
        if (mPendingPairingKind < 0) return;
        address = mPendingPairingAddress;
        mPendingPairingKind = -1;
    }
    if (!address.empty())
        callBoolS("cancelPairingInput", "(Ljava/lang/String;)Z", address);
}

/* ===================================================================== */
/* device cache / refresh                                                 */
/* ===================================================================== */

bool JniBluetoothClient::findDeviceLocked(const std::string& address,
                                          Device& out) const {
    auto it = mDevices.find(address);
    if (it == mDevices.end()) return false;
    out = it->second;
    return true;
}

bool JniBluetoothClient::parseBondedLine(const std::string& line, Device& out) {
    /* "address|name|alias|cod|uuid-csv" — every entry is BOND_BONDED */
    std::vector<std::string> f = splitFields(line);
    if (f.size() < 5) return false;
    out = Device();
    out.objectPath = f[0];
    out.address = f[0];
    out.name = f[1];
    out.alias = f[2];
    out.cod = static_cast<uint32_t>(atoi(f[3].c_str()));
    size_t start = 0;
    while (start < f[4].size()) {
        size_t end = f[4].find(',', start);
        if (end == std::string::npos) { out.uuids.push_back(f[4].substr(start)); break; }
        out.uuids.push_back(f[4].substr(start, end - start));
        start = end + 1;
    }
    out.paired = true;
    out.trusted = true;   /* the stack trusts its own bonds (btif storage) */
    return true;
}

bool JniBluetoothClient::refreshManagedObjects() {
    if (mBridge == nullptr) return false;

    /* adapter snapshot + bonded pull — outside the cache lock (they JNI) */
    std::string name = callString0("getName", "()Ljava/lang/String;");
    std::string addr = callString0("getAddress", "()Ljava/lang/String;");
    int adapterState = kAdapterStateOff;
    bool discovering = false;
    {
        JniAttach ja(this);
        if (ja.env != nullptr) {
            jint st = ja.env->CallStaticIntMethod(mBridge, mAdapterState);
            if (!ja.env->ExceptionCheck()) adapterState = st;
            else ja.env->ExceptionClear();
            jboolean disc = ja.env->CallStaticBooleanMethod(mBridge, mIsDiscovering);
            if (!ja.env->ExceptionCheck()) discovering = (disc == JNI_TRUE);
            else ja.env->ExceptionClear();
        }
    }
    std::string snapshot = callString0("bondedSnapshot", "()Ljava/lang/String;");

    /* connected bearers needing a discover+wait. Under mGattOpMutex (the
     * submit+wait discipline) but NOT under mCacheMutex: the services-
     * discovered callback has to take that one. */
    std::vector<std::string> connected;
    {
        std::lock_guard<std::mutex> wl(mWaitsMutex);
        for (auto& kv : mGattWaits) {
            std::lock_guard<std::mutex> lk(kv.second->mutex);
            if (kv.second->connected) connected.push_back(kv.first);
        }
    }
    {
        std::lock_guard<std::mutex> opLock(mGattOpMutex);
        for (const std::string& address : connected) {
            if (!callStringS("gattServiceList",
                             "(Ljava/lang/String;)Ljava/lang/String;", address).empty())
                continue;   /* already discovered */
            auto wait = gattWaitFor(address);
            callBoolS("gattDiscoverServices", "(Ljava/lang/String;)Z", address);
            std::unique_lock<std::mutex> lk(wait->mutex);
            waitFor(lk, wait->cv, [&] { return wait->servicesFound; }, 8000);
        }
    }

    std::lock_guard<std::mutex> lock(mCacheMutex);
    if (!name.empty()) mAlias = name;
    if (!addr.empty()) mAdapterAddress = addr;
    mPowered = (adapterState == kAdapterStateOn);
    mDiscovering = discovering;
    for (const std::string& line : splitLines(snapshot)) {
        Device d;
        if (!parseBondedLine(line, d)) continue;
        Device old;
        if (findDeviceLocked(d.address, old)) {
            d.connected = old.connected;
            d.rssi = old.rssi;          /* discovery-only value */
            d.addressType = old.addressType;
        }
        mDevices[d.address] = d;
    }
    for (const std::string& address : connected)
        refreshGattCachesLocked(address);
    return true;
}

std::vector<BluetoothClient::Device> JniBluetoothClient::getDevices() const {
    std::lock_guard<std::mutex> lock(mCacheMutex);
    std::vector<Device> out;
    out.reserve(mDevices.size());
    for (auto& kv : mDevices) out.push_back(kv.second);
    return out;
}

bool JniBluetoothClient::findDevice(const std::string& address, Device& out) const {
    std::lock_guard<std::mutex> lock(mCacheMutex);
    return findDeviceLocked(address, out);
}

/* ===================================================================== */
/* PAN stubs (privileged on Android: BLUETOOTH_PRIVILEGED)                 */
/* ===================================================================== */

bool JniBluetoothClient::networkServerRegister(const std::string&,
                                               const std::string&) {
    LOGW("cdblue: PAN NAP server needs BLUETOOTH_PRIVILEGED on Android");
    return false;
}

bool JniBluetoothClient::networkServerUnregister(const std::string&) { return false; }

bool JniBluetoothClient::isNapServerRegistered() const { return false; }

bool JniBluetoothClient::networkConnect(const std::string&, const std::string&,
                                        std::string&) {
    LOGW("cdblue: PAN connect needs BLUETOOTH_PRIVILEGED on Android");
    return false;
}

bool JniBluetoothClient::networkDisconnect(const std::string&) { return false; }

/* ===================================================================== */
/* Java callbacks (binder / main threads)                                  */
/* ===================================================================== */

void JniBluetoothClient::onAdapterStateChanged(JNIEnv*, jobject,
                                               jint, jint state) {
    JniBluetoothClient* self = sInstance;
    if (self == nullptr) return;
    {
        std::lock_guard<std::mutex> lock(self->mCacheMutex);
        self->mPowered = (state == kAdapterStateOn);
    }
    /* TURNING_* intermediates are synthesized by the adapter layer; only
     * the settled states map to the BlueZ Powered flips */
    if (state == kAdapterStateOn) self->queueAdapterBool("Powered", true);
    else if (state == kAdapterStateOff) self->queueAdapterBool("Powered", false);
}

void JniBluetoothClient::onLocalNameChanged(JNIEnv* env, jobject, jstring name) {
    JniBluetoothClient* self = sInstance;
    if (self == nullptr) return;
    std::string value = jstr(env, name);
    {
        std::lock_guard<std::mutex> lock(self->mCacheMutex);
        self->mAlias = value;
    }
    self->queueAdapterString("Alias", value);
}

void JniBluetoothClient::onDiscoveryStarted(JNIEnv*, jobject) {
    JniBluetoothClient* self = sInstance;
    if (self == nullptr) return;
    {
        std::lock_guard<std::mutex> lock(self->mCacheMutex);
        self->mDiscovering = true;
    }
    self->queueAdapterBool("Discovering", true);
}

void JniBluetoothClient::onDiscoveryFinished(JNIEnv*, jobject) {
    JniBluetoothClient* self = sInstance;
    if (self == nullptr) return;
    {
        std::lock_guard<std::mutex> lock(self->mCacheMutex);
        self->mDiscovering = false;
    }
    self->queueAdapterBool("Discovering", false);
}

void JniBluetoothClient::upsertDeviceLocked(const Device& device,
                                            const std::string& changedProperty) {
    auto it = mDevices.find(device.address);
    if (it == mDevices.end()) {
        mDevices[device.address] = device;
        queueDeviceAdded(device);
        return;
    }
    /* snapshot semantics like the BlueZ cache: the event carries the
     * fresh record; discovery-only fields survive when the update
     * lacks them (rssi 0 / empty name) */
    Device merged = it->second;
    if (!device.name.empty()) merged.name = device.name;
    if (!device.alias.empty()) merged.alias = device.alias;
    merged.paired = device.paired;
    merged.connected = device.connected;
    if (device.cod != 0) merged.cod = device.cod;
    if (device.rssi != 0) merged.rssi = device.rssi;
    if (!device.uuids.empty()) merged.uuids = device.uuids;
    it->second = merged;
    queuePropertyChanged(merged, changedProperty);
}

void JniBluetoothClient::onDeviceFound(JNIEnv* env, jobject,
                                       jstring packed, jint rssi) {
    JniBluetoothClient* self = sInstance;
    if (self == nullptr) return;
    std::vector<std::string> f = splitFields(jstr(env, packed));
    if (f.size() < 6) return;
    Device d;
    d.objectPath = f[0];
    d.address = f[0];
    d.name = f[1];
    d.alias = f[2];
    d.cod = static_cast<uint32_t>(atoi(f[3].c_str()));
    d.rssi = static_cast<int16_t>(rssi);
    d.paired = (atoi(f[5].c_str()) == kBondBonded);
    size_t start = 0;
    while (start < f[4].size()) {
        size_t end = f[4].find(',', start);
        if (end == std::string::npos) { d.uuids.push_back(f[4].substr(start)); break; }
        d.uuids.push_back(f[4].substr(start, end - start));
        start = end + 1;
    }
    std::lock_guard<std::mutex> lock(self->mCacheMutex);
    self->upsertDeviceLocked(d, "RSSI");
}

void JniBluetoothClient::onBondStateChanged(JNIEnv* env, jobject,
                                            jstring address, jint, jint state) {
    JniBluetoothClient* self = sInstance;
    if (self == nullptr) return;
    /* BOND_BONDING is an intermediate state — mapping it to paired=false
     * would fire a spurious BOND_NONE at every (re)pair start; only the
     * terminal states flip the cache (the BlueZ Paired property only
     * settles at completion too) */
    if (state != kBondBonded && state != kBondNone) return;
    std::string addr = jstr(env, address);
    Device d;
    std::lock_guard<std::mutex> lock(self->mCacheMutex);
    if (!self->findDeviceLocked(addr, d)) {
        d.address = addr;
        d.objectPath = addr;
    }
    d.paired = (state == kBondBonded);
    self->upsertDeviceLocked(d, "Paired");
}

void JniBluetoothClient::onAclStateChanged(JNIEnv* env, jobject,
                                           jstring address, jint connected) {
    JniBluetoothClient* self = sInstance;
    if (self == nullptr) return;
    std::string addr = jstr(env, address);
    Device d;
    std::lock_guard<std::mutex> lock(self->mCacheMutex);
    if (!self->findDeviceLocked(addr, d)) {
        d.address = addr;
        d.objectPath = addr;
    }
    d.connected = (connected != 0);
    self->upsertDeviceLocked(d, "Connected");
}

void JniBluetoothClient::onPairingRequest(JNIEnv* env, jobject,
                                          jstring address, jint variant,
                                          jint passkey) {
    JniBluetoothClient* self = sInstance;
    if (self == nullptr) return;
    std::string addr = jstr(env, address);
    {
        std::lock_guard<std::mutex> lock(self->mPairingMutex);
        self->mPendingPairingAddress = addr;
        self->mPendingPairingKind = variant;
    }
    /* variants line up with BluetoothDevice.PAIRING_VARIANT_* and the
     * kinds of the BlueZ agent's pending request:
     * 0 PIN, 1 PASSKEY, 2 PASSKEY_CONFIRMATION, 3 CONSENT, 4/5 the
     * display-only flavors (no reply expected — the local side SHOWS the
     * value), 6 OOB (consent analog), 7 16-digit PIN */
    switch (variant) {
    case 0:
    case 7:
        self->queueEvent([self, addr] {
            if (self->mEvents.onPairingPinRequested) self->mEvents.onPairingPinRequested(addr); });
        break;
    case 1:
        self->queueEvent([self, addr] {
            if (self->mEvents.onPairingPasskeyRequested) self->mEvents.onPairingPasskeyRequested(addr); });
        break;
    case 2:
        self->queueEvent([self, addr, passkey] {
            if (self->mEvents.onPairingConfirmationRequested)
                self->mEvents.onPairingConfirmationRequested(addr, passkey); });
        break;
    case 4:
    case 5:
        self->queueEvent([self, addr, passkey] {
            if (self->mEvents.onDisplayPasskey) self->mEvents.onDisplayPasskey(addr, passkey); });
        break;
    default:   /* consent / OOB / everything else */
        self->queueEvent([self, addr] {
            if (self->mEvents.onPairingConsentRequested) self->mEvents.onPairingConsentRequested(addr); });
        break;
    }
}

void JniBluetoothClient::onScanResult(JNIEnv* env, jobject, jstring address,
                                      jstring name, jint rssi, jbyteArray) {
    JniBluetoothClient* self = sInstance;
    if (self == nullptr) return;
    std::string addr = jstr(env, address);
    if (addr.empty()) {         /* onScanFailed marker */
        LOGW("cdblue: LE scan failed to start (onScanFailed)");
        return;
    }

    int16_t threshold;
    {
        std::lock_guard<std::mutex> lock(self->mCacheMutex);
        threshold = self->mRssiThreshold;
    }
    if (threshold != INT16_MIN && static_cast<int16_t>(rssi) < threshold)
        return;   /* post-filter, the SetDiscoveryFilter analog */

    Device d;
    std::string scanName = jstr(env, name);
    std::lock_guard<std::mutex> lock(self->mCacheMutex);
    if (!self->findDeviceLocked(addr, d)) {
        d.address = addr;
        d.objectPath = addr;
        d.addressType = "public";   /* scanners default to public LE idents */
    }
    if (!scanName.empty()) {
        d.name = scanName;
        d.alias = scanName;
    }
    d.rssi = static_cast<int16_t>(rssi);
    self->upsertDeviceLocked(d, "RSSI");
}

void JniBluetoothClient::onGattConnected(JNIEnv* env, jobject,
                                         jstring address, jint status) {
    JniBluetoothClient* self = sInstance;
    if (self == nullptr) return;
    std::string addr = jstr(env, address);
    /* fetch WITHOUT reset (gattWaitFor resets): connectDevice did the
     * reset before submitting, so this callback only ever sets edges */
    std::shared_ptr<GattWait> wait;
    {
        std::lock_guard<std::mutex> wl(self->mWaitsMutex);
        auto it = self->mGattWaits.find(addr);
        if (it != self->mGattWaits.end()) wait = it->second;
    }
    if (wait != nullptr) {
        std::lock_guard<std::mutex> lk(wait->mutex);
        wait->connected = (status == kGattSuccess);
        wait->lastStatus = status;
        wait->cv.notify_all();
    }
    if (status == kGattSuccess) {
        /* connected: kick discovery so services land by the time
         * refreshManagedObjects pulls them */
        self->callBoolS("gattDiscoverServices", "(Ljava/lang/String;)Z", addr);
    }
}

void JniBluetoothClient::onGattDisconnected(JNIEnv* env, jobject,
                                            jstring address, jint status) {
    JniBluetoothClient* self = sInstance;
    if (self == nullptr) return;
    std::string addr = jstr(env, address);
    /* fetch WITHOUT reset (gattWaitFor resets): a rejected connect lands
     * here (status 133 arrives as DISCONNECTED) and must settle lastStatus
     * for the connectDevice predicate */
    std::shared_ptr<GattWait> wait;
    {
        std::lock_guard<std::mutex> wl(self->mWaitsMutex);
        auto it = self->mGattWaits.find(addr);
        if (it != self->mGattWaits.end()) wait = it->second;
    }
    if (wait != nullptr) {
        std::lock_guard<std::mutex> lk(wait->mutex);
        wait->connected = false;
        wait->lastStatus = status;
        wait->cv.notify_all();
    }
    {
        Device d;
        std::lock_guard<std::mutex> lock(self->mCacheMutex);
        if (self->findDeviceLocked(addr, d)) {
            d.connected = false;
            self->upsertDeviceLocked(d, "Connected");
        }
    }
    /* disconnect() is only half of the Android teardown — the bearer leaks
     * until close(); BlueZ's Disconnect does both, so close here */
    self->callVoidS("gattClose", "(Ljava/lang/String;)V", addr);
}

void JniBluetoothClient::onGattServicesDiscovered(JNIEnv* env, jobject,
                                                  jstring address, jint status) {
    JniBluetoothClient* self = sInstance;
    if (self == nullptr) return;
    std::string addr = jstr(env, address);
    std::shared_ptr<GattWait> wait;   /* fetch WITHOUT reset */
    {
        std::lock_guard<std::mutex> wl(self->mWaitsMutex);
        auto it = self->mGattWaits.find(addr);
        if (it != self->mGattWaits.end()) wait = it->second;
    }
    if (wait != nullptr) {
        std::lock_guard<std::mutex> lk(wait->mutex);
        wait->servicesFound = true;
        wait->lastStatus = status;
        wait->cv.notify_all();
    }
    if (status == kGattSuccess) {
        std::lock_guard<std::mutex> lock(self->mCacheMutex);
        self->refreshGattCachesLocked(addr);
    }
}

void JniBluetoothClient::onGattCharacteristicChanged(
        JNIEnv* env, jobject, jstring address, jint instanceId, jbyteArray value) {
    JniBluetoothClient* self = sInstance;
    if (self == nullptr) return;
    std::string addr = jstr(env, address);

    GattCharacteristic ch;
    {
        std::lock_guard<std::mutex> lock(self->mCacheMutex);
        for (auto& kv : self->mGattChars) {
            std::string caddr;
            int cid = 0;
            if (parseChrKey(kv.first, caddr, cid)
                    && caddr == addr && cid == instanceId) {
                kv.second.value.clear();
                if (value != nullptr) {
                    jsize len = env->GetArrayLength(value);
                    kv.second.value.resize(static_cast<size_t>(len));
                    env->GetByteArrayRegion(value, 0, len,
                            reinterpret_cast<jbyte*>(kv.second.value.data()));
                }
                ch = kv.second;
                break;
            }
        }
    }
    self->queueEvent([self, ch] {
        if (self->mEvents.onGattCharacteristicChanged)
            self->mEvents.onGattCharacteristicChanged(ch);
    });
}

void JniBluetoothClient::onGattCharacteristicRead(
        JNIEnv* env, jobject, jstring address, jint instanceId, jint status,
        jbyteArray value) {
    JniBluetoothClient* self = sInstance;
    if (self == nullptr) return;
    std::string addr = jstr(env, address);
    /* fetch WITHOUT reset: completions land on the existing wait and are
     * matched by expectedInstanceId (a stale completion from a timed-out
     * read must not answer the next one with the wrong bytes) */
    std::shared_ptr<GattWait> wait;
    {
        std::lock_guard<std::mutex> wl(self->mWaitsMutex);
        auto it = self->mGattWaits.find(addr);
        if (it != self->mGattWaits.end()) wait = it->second;
    }
    if (wait == nullptr) return;
    std::lock_guard<std::mutex> lk(wait->mutex);
    if (wait->expectedInstanceId != -1 && instanceId != wait->expectedInstanceId) {
        LOGW("cdblue: stale GATT read completion dropped (chr %d, waiting for %d)",
             instanceId, wait->expectedInstanceId);
        return;
    }
    wait->lastStatus = status;
    wait->readValue.clear();
    if (status == kGattSuccess && value != nullptr) {
        jsize len = env->GetArrayLength(value);
        wait->readValue.resize(static_cast<size_t>(len));
        env->GetByteArrayRegion(value, 0, len,
                reinterpret_cast<jbyte*>(wait->readValue.data()));
    }
    wait->readDone = true;
    wait->cv.notify_all();
}

void JniBluetoothClient::onGattDescriptorWrite(JNIEnv* env, jobject,
                                               jstring address, jint status) {
    JniBluetoothClient* self = sInstance;
    if (self == nullptr) return;
    std::string addr = jstr(env, address);
    std::shared_ptr<GattWait> wait;
    {
        std::lock_guard<std::mutex> wl(self->mWaitsMutex);
        auto it = self->mGattWaits.find(addr);
        if (it != self->mGattWaits.end()) wait = it->second;
    }
    if (wait == nullptr) return;
    std::lock_guard<std::mutex> lk(wait->mutex);
    wait->descriptorStatus = status;
    wait->descriptorDone = true;
    wait->cv.notify_all();
}

void JniBluetoothClient::onGattCharacteristicWrite(
        JNIEnv*, jobject, jstring, jint, jint) {
    /* write is fire-and-forget on the BlueZ path too (the submit-bool is
     * the return value); nothing waits on the completion */
}

} // namespace cdroid
