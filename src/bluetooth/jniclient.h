#ifndef __JNI_BLUETOOTH_CLIENT_H__
#define __JNI_BLUETOOTH_CLIENT_H__

/* Android transport for the cdblue android.bluetooth port — the BluezClient
 * counterpart (see bluetoothclient.h for the seam contract). There is no
 * BlueZ/D-Bus on Android: the framework's own stack (com.android.bluetooth)
 * is the radio owner and its public face is the android.bluetooth Java API,
 * callback-driven and reachable only through JNI. This class binds that API
 * to the shared BluetoothClient interface:
 *
 *  - the Java half is org.cdroid.bt.BtBridge (scripts/android_apk/java),
 *    one dex-shipped class the client loads through the app class loader;
 *    it holds every Java-side object (adapter, receivers, GATT handles)
 *    and calls back through the native methods registered here
 *  - synchronous request methods run on the caller thread (JNI calls into
 *    BtBridge statics); callbacks arrive on Java binder/main threads and
 *    are re-dispatched on the dedicated monitor thread, preserving the
 *    BluezClient contract that Events handlers never run under a cache
 *    lock and values ride along with the event
 *  - JavaVM + Context come from the payload host (libtvhal) through the
 *    weak cdroid_android_java_vm()/cdroid_android_context() exports —
 *    pure NDK code cannot obtain either on its own
 *
 * BlueZ property vocabulary ("Powered", "Discovering", "Alias", "Paired",
 * "Connected", "RSSI") is synthesized from the Android broadcasts so the
 * shared BluetoothAdapter event switch is transport-agnostic.
 *
 * Privilege boundaries (documented in bluetoothclient.h): PAN tethering
 * and app-level profile connect have no public Android API — those stub
 * to false; pairing is system-UI driven on S+ and the pairing-request
 * broadcast is restricted, so pairing Events surface only when the
 * platform delivers ACTION_PAIRING_REQUEST. */

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <bluetoothclient.h>

/* forward JNI declarations (identical to jni.h's; a same-type typedef
 * redefinition is legal C++, so jni.h can also have been included first) */
struct _JNIEnv;
struct _JavaVM;
struct _jclass;
struct _jobject;
struct _jmethodID;
struct _jstring;
struct _jbyteArray;
typedef struct _JNIEnv JNIEnv;
typedef struct _JavaVM JavaVM;
typedef struct _jclass* jclass;
typedef struct _jobject* jobject;
typedef struct _jmethodID* jmethodID;
typedef struct _jstring* jstring;
typedef struct _jbyteArray* jbyteArray;
typedef int jint;
typedef signed char jbyte;

namespace cdroid {

class JniBluetoothClient : public BluetoothClient {
public:
    explicit JniBluetoothClient(const Events& events);
    ~JniBluetoothClient();

    JniBluetoothClient(const JniBluetoothClient&) = delete;
    JniBluetoothClient& operator=(const JniBluetoothClient&) = delete;

    bool connect() override;
    bool isConnected() const override;
    bool hasAdapter() const override;
    std::string adapterPath() const override;

    bool getAdapterBool(const std::string& name, bool& value) const override;
    bool getAdapterString(const std::string& name, std::string& value) const override;
    bool setAdapterBool(const std::string& name, bool value) override;
    bool setAdapterString(const std::string& name, const std::string& value) override;

    bool startDiscovery() override;
    bool cancelDiscovery() override;

    bool networkServerRegister(const std::string& role, const std::string& bridge) override;
    bool networkServerUnregister(const std::string& role) override;
    bool isNapServerRegistered() const override;
    bool networkConnect(const std::string& address, const std::string& role,
                        std::string& ifaceOut) override;
    bool networkDisconnect(const std::string& address) override;

    bool pairDevice(const std::string& address) override;
    bool removeDevice(const std::string& address) override;
    bool setDeviceAlias(const std::string& address, const std::string& alias) override;
    bool setDeviceTrusted(const std::string& address, bool trusted) override;

    bool startLeDiscovery(const std::vector<std::string>& uuidFilter,
                          int16_t rssiThreshold) override;
    bool connectDevice(const std::string& address) override;
    bool disconnectDevice(const std::string& address) override;
    bool connectDeviceProfile(const std::string& address,
                              const std::string& uuid) override;
    bool disconnectDeviceProfile(const std::string& address,
                                 const std::string& uuid) override;

    std::vector<GattService> getGattServices(const std::string& deviceAddress) const override;
    std::vector<GattCharacteristic> getGattCharacteristics(
            const std::string& servicePath) const override;
    bool gattRead(const std::string& characteristicPath,
                  std::vector<uint8_t>& out) override;
    bool gattWrite(const std::string& characteristicPath,
                   const std::vector<uint8_t>& value, bool withoutResponse) override;
    bool gattSetNotify(const std::string& characteristicPath, bool enable) override;

    bool registerAgent(const std::string& capability) override;
    bool replyPairingPin(const std::string& pin) override;
    bool replyPairingPasskey(uint32_t passkey) override;
    bool replyPairingConfirmation(bool confirm) override;
    void cancelPairingReply() override;

    std::vector<Device> getDevices() const override;
    bool findDevice(const std::string& address, Device& out) const override;
    bool refreshManagedObjects() override;

    /* ---- JNI plumbing (public: JniAttach's RAII detach needs these) --- */
    JNIEnv* jniEnv(bool& attached) const;
    JavaVM* hostVm() const { return mVm; }
private:
    /* ---- JNI plumbing --------------------------------------------------- */
    /* resolve host exports / bridge class once; mBridge null until then */
    bool ensureBridge();
    /* typed static-call helpers: vararg jstring passing is untypeable (a
     * const char* va_arg reaches JNI as a bogus jobject), so every shape
     * the client needs gets its own wrapper. "S" = one jstring arg,
     * "0" = no args. */
    bool callBool0(const char* method, const char* sig);
    bool callBoolS(const char* method, const char* sig, const std::string& arg);
    void callVoid0(const char* method, const char* sig);
    void callVoidS(const char* method, const char* sig, const std::string& arg);
    int callIntS(const char* method, const char* sig, const std::string& arg,
                 jint arg2);
    std::string callString0(const char* method, const char* sig);
    std::string callStringS(const char* method, const char* sig,
                            const std::string& arg);

    /* ---- caches (guarded by mCacheMutex, the BluezClient shape) --------- */
    /* upsert + queue the right Events; mCacheMutex MUST be held */
    void upsertDeviceLocked(const Device& device, const std::string& changedProperty);
    /* non-locking cache probe for call sites already inside mCacheMutex */
    bool findDeviceLocked(const std::string& address, Device& out) const;
    /* parse a bondedSnapshot() line into a Device (no lock, no JNI) */
    static bool parseBondedLine(const std::string& line, Device& out);
    /* rebuild per-connected-address GATT caches from the Java lists
     * (JNI calls, no blocking wait — mCacheMutex held is fine, callbacks
     * never re-enter it through these) */
    void refreshGattCachesLocked(const std::string& address);
    static std::vector<std::string> splitLines(const std::string& packed);
    static std::vector<std::string> splitFields(const std::string& packed);

    /* ---- event dispatch (monitor thread, never under mCacheMutex) ------- */
    void monitorLoop();
    void queueEvent(std::function<void()> fn);
    void queuePropertyChanged(Device device, const std::string& name);
    void queueDeviceAdded(Device device);
    void queueAdapterBool(std::string name, bool value);
    void queueAdapterString(std::string name, std::string value);

    /* ---- GATT sync waits (connect / services / read / notify) ------------- */
    struct GattWait {
        std::mutex mutex;
        std::condition_variable cv;
        bool connected = false;      /* onGattConnected fired */
        bool servicesFound = false;  /* onGattServicesDiscovered fired */
        int lastStatus = -1;
        std::vector<uint8_t> readValue;
        bool readDone = false;
        int expectedInstanceId = -1; /* matches read completions to their reader */
        bool descriptorDone = false; /* CCCD write (notify handshake) settled */
        int descriptorStatus = -1;
    };
    /* mGattWaits has its own mutex: gattWaitFor() is called from paths that
     * already hold mCacheMutex (refreshManagedObjects) — one lock order
     * (cache -> waits) everywhere, no recursion. The reset in gattWaitFor
     * runs BEFORE the matching Java submit and under wait->mutex; after it,
     * mGattOpMutex serializes every submit+wait pair, so no second op can
     * wipe a pending edge (the BluezClient mBusMutex analog). */
    std::mutex mWaitsMutex;
    std::mutex mGattOpMutex;   /* serializes GATT submit+wait operations */
    std::map<std::string, std::shared_ptr<GattWait>> mGattWaits; /* address */
    std::shared_ptr<GattWait> gattWaitFor(const std::string& address);
    bool waitFor(std::unique_lock<std::mutex>& lk, std::condition_variable& cv,
                 const std::function<bool()>& done, int timeoutMs);

    /* objectPath key grammar: "<address>" / "<address>/<svcId>" /
     * "<address>/<svcId>/<chrId>" — parsed back for gatt ops */
    static std::string svcKey(const std::string& address, int instanceId);
    static std::string chrKey(const std::string& address, int svcId, int chrId);
    static bool parseChrKey(const std::string& key, std::string& address,
                            int& chrId);

    /* ---- Java callbacks (registered on the bridge class) ------------------ */
    static void onAdapterStateChanged(JNIEnv* env, jobject, jint prev, jint state);
    static void onLocalNameChanged(JNIEnv* env, jobject, jstring name);
    static void onDiscoveryStarted(JNIEnv* env, jobject);
    static void onDiscoveryFinished(JNIEnv* env, jobject);
    static void onDeviceFound(JNIEnv* env, jobject, jstring packed, jint rssi);
    static void onBondStateChanged(JNIEnv* env, jobject, jstring address,
                                   jint prev, jint state);
    static void onAclStateChanged(JNIEnv* env, jobject, jstring address, jint connected);
    static void onPairingRequest(JNIEnv* env, jobject, jstring address,
                                 jint variant, jint passkey);
    static void onScanResult(JNIEnv* env, jobject, jstring address, jstring name,
                             jint rssi, jbyteArray record);
    static void onGattConnected(JNIEnv* env, jobject, jstring address, jint status);
    static void onGattDisconnected(JNIEnv* env, jobject, jstring address, jint status);
    static void onGattServicesDiscovered(JNIEnv* env, jobject, jstring address, jint status);
    static void onGattCharacteristicChanged(JNIEnv* env, jobject, jstring address,
                                            jint instanceId, jbyteArray value);
    static void onGattCharacteristicRead(JNIEnv* env, jobject, jstring address,
                                         jint instanceId, jint status, jbyteArray value);
    static void onGattCharacteristicWrite(JNIEnv* env, jobject, jstring address,
                                          jint instanceId, jint status);
    static void onGattDescriptorWrite(JNIEnv* env, jobject, jstring address,
                                      jint status);
    /* instance behind the static callbacks (process singleton transport) */
    static JniBluetoothClient* sInstance;

    Events mEvents;   /* ctor-set value copy, immutable afterwards */

    /* JNI state — written by ensureBridge() before mConnected flips true */
    JavaVM* mVm = nullptr;
    jobject mContext = nullptr;   /* host-held activity ref */
    jclass mBridge = nullptr;     /* global ref of org.cdroid.bt.BtBridge */
    jmethodID mInstall = nullptr;
    jmethodID mHasAdapter = nullptr;
    jmethodID mAdapterState = nullptr;
    jmethodID mEnable = nullptr;
    jmethodID mDisable = nullptr;
    jmethodID mGetAddress = nullptr;
    jmethodID mGetName = nullptr;
    jmethodID mSetName = nullptr;
    jmethodID mIsDiscovering = nullptr;
    jmethodID mStartDiscovery = nullptr;
    jmethodID mCancelDiscovery = nullptr;
    jmethodID mBondedSnapshot = nullptr;
    jmethodID mCreateBond = nullptr;
    jmethodID mRemoveBond = nullptr;
    jmethodID mSetAlias = nullptr;
    jmethodID mStartLeScan = nullptr;
    jmethodID mStopLeScan = nullptr;
    jmethodID mGattConnect = nullptr;
    jmethodID mGattDisconnect = nullptr;
    jmethodID mGattClose = nullptr;
    jmethodID mGattDiscover = nullptr;
    jmethodID mGattServiceList = nullptr;
    jmethodID mGattCharList = nullptr;
    jmethodID mGattRead = nullptr;
    jmethodID mGattWrite = nullptr;
    jmethodID mGattSetNotify = nullptr;
    jmethodID mReplyPin = nullptr;
    jmethodID mReplyPasskey = nullptr;
    jmethodID mReplyConfirm = nullptr;
    jmethodID mCancelPairingInput = nullptr;
    jmethodID mEnsurePerms = nullptr;
    jmethodID mHasPerms = nullptr;
    jmethodID mShutdown = nullptr;

    mutable std::mutex mCacheMutex;
    std::map<std::string, Device> mDevices;          /* address -> device */
    std::map<std::string, GattService> mGattServices;    /* svcKey -> service */
    std::map<std::string, GattCharacteristic> mGattChars; /* chrKey -> char */

    bool mHasAdapterFlag = false;   /* sampled at connect; presence is static */

    /* LE discovery filter state (applied on the native side) */
    int16_t mRssiThreshold = INT16_MIN;
    std::vector<std::string> mLeUuidFilter;

    /* pending pairing answer target (the BlueZ agent analog) */
    std::mutex mPairingMutex;
    std::string mPendingPairingAddress;
    int mPendingPairingKind = -1;   /* 0 pin 1 passkey 2 confirm 3 consent */

    bool mPowered = false;
    bool mDiscovering = false;
    bool mLeScanning = false;      /* stopLeScan rides cancelDiscovery() */
    std::string mAlias;
    std::string mAdapterAddress;

    std::mutex mConnectMutex;      /* serializes ensureBridge()/connect() */

    /* monitor thread: retries connect while down, drains the event queue */
    std::mutex mEventMutex;
    std::condition_variable mEventCv;
    std::vector<std::function<void()>> mEventQueue;
    std::thread mMonitorThread;
    std::atomic<bool> mRunning { false };
    std::atomic<bool> mConnected { false };
    bool mPermsRequested = false;   /* one ensurePermissions per connect */
};

} // namespace cdroid

#endif /* __JNI_BLUETOOTH_CLIENT_H__ */
