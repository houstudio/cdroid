/*********************************************************************************
 * Port of AOSP 12 SettingsLib bluetooth facade:
 *   frameworks/base/packages/SettingsLib/src/com/android/settingslib/bluetooth/
 *     LocalBluetoothAdapter.java  — radio state/discovery/identity over the
 *                                  framework BluetoothAdapter (here: cdblue's)
 *     BluetoothEventManager.java  — broadcast -> BluetoothCallback fan-out
 *     LocalBluetoothManager.java  — the process singleton tying adapter +
 *                                  CachedBluetoothDeviceManager + events
 *
 * Threading contract: cdblue listener callbacks arrive on the BlueZ monitor
 * thread; BluetoothEventManager marshals every dispatch onto the main looper
 * (AOSP delivers on the main thread via the broadcast system, which does not
 * exist yet — the cdnet module-phase decision).
 *********************************************************************************/
#ifndef PREFERENCEDRMO_LOCAL_BLUETOOTH_MANAGER_H
#define PREFERENCEDRMO_LOCAL_BLUETOOTH_MANAGER_H

#include <functional>
#include <string>
#include <vector>

#include <core/callbackbase.h>

#include <bluetoothadapter.h>
#include <bluetoothdevice.h>

namespace preferencedemo {

class CachedBluetoothDevice;
class CachedBluetoothDeviceManager;
class LocalBluetoothManager;
class LocalBluetoothProfileManager;

/** SettingsLib BluetoothCallback as the CDROID standard play: EventSet +
 *  std::function slots (default-empty like AOSP's no-op methods) with value
 *  semantics — register a copy, unregister by identity (==). The old
 *  interface-you-inherit + raw-pointer registration could not be held or
 *  removed by the app, which left the fragment purge path dangling (P13). */
class BluetoothCallback : public cdroid::EventSet {
public:
    std::function<void(int)> onBluetoothStateChanged;
    std::function<void(bool)> onScanningStateChanged;
    std::function<void(CachedBluetoothDevice*)> onDeviceAdded;
    std::function<void(CachedBluetoothDevice*)> onDeviceDeleted;
    std::function<void(CachedBluetoothDevice*, int)> onDeviceBondStateChanged;
    std::function<void(CachedBluetoothDevice*)> onDeviceAttributesChanged;
};

/** SettingsLib LocalBluetoothAdapter: the adapter surface the Settings UI
 *  drives. All methods are synchronous (cdblue D-Bus on the caller thread). */
class LocalBluetoothAdapter {
public:
    int getState() const { return mAdapter.getState(); }
    bool isEnabled() const { return mAdapter.isEnabled(); }
    bool enable() const { return mAdapter.enable(); }
    bool disable() const { return mAdapter.disable(); }

    std::string getAddress() const { return mAdapter.getAddress(); }
    std::string getName() const { return mAdapter.getName(); }
    bool setName(const std::string& name) { return mAdapter.setName(name); }

    bool startDiscovery() const { return mAdapter.startDiscovery(); }
    bool cancelDiscovery() const { return mAdapter.cancelDiscovery(); }
    bool isDiscovering() const { return mAdapter.isDiscovering(); }

    cdroid::BluetoothAdapter& raw() { return mAdapter; }

private:
    friend class LocalBluetoothManager;
    explicit LocalBluetoothAdapter(cdroid::BluetoothAdapter& adapter) : mAdapter(adapter) {}
    cdroid::BluetoothAdapter& mAdapter;
};

/** SettingsLib BluetoothEventManager: cdblue listeners -> BluetoothCallback
 *  fan-out on the main looper + CachedBluetoothDeviceManager bookkeeping. */
class BluetoothEventManager {
public:
    void registerCallback(const BluetoothCallback& callback);
    void unregisterCallback(const BluetoothCallback& callback);

private:
    friend class LocalBluetoothManager;
    BluetoothEventManager(CachedBluetoothDeviceManager* deviceManager);
    void post(std::function<void()> fn);   // monitor thread -> main looper
    /* AOSP readPairedDevices: seed + dispatch onDeviceAdded per bonded. */
    void readPairedDevices();

    // cdblue adapter listener slots (BlueZ monitor thread; value
    // semantics — the members hold the lambdas, registered as copies).
    void onAdapterStateChanged(int newState, int prevState);
    void onDiscoveryStarted();
    void onDeviceFound(const cdroid::BluetoothDevice& device);
    void onDiscoveryFinished();
    void onBondStateChanged(const cdroid::BluetoothDevice& device,
                            int bondState, int prevState);
    /* ACTION_CONNECTION_STATE_CHANGED analog (AOSP: the ACL/profile
     * connection broadcasts refresh the row — summary flips to 已连接). */
    void onDeviceConnectionStateChanged(const cdroid::BluetoothDevice& device,
                                        int state, int prevState);
    cdroid::BluetoothAdapter::AdapterStateListener mStateListener;
    cdroid::BluetoothAdapter::DiscoveryListener mDiscoveryListener;
    cdroid::BluetoothAdapter::BondStateListener mBondListener;
    cdroid::BluetoothAdapter::ConnectionStateListener mConnectionListener;

    CachedBluetoothDeviceManager* mDeviceManager;
    std::vector<BluetoothCallback> mCallbacks;   // main thread only
};

/** SettingsLib LocalBluetoothManager: process singleton. */
class LocalBluetoothManager {
public:
    static LocalBluetoothManager* getInstance();

    LocalBluetoothAdapter* getBluetoothAdapter() { return &mLocalAdapter; }
    CachedBluetoothDeviceManager* getCachedDeviceManager() { return mDeviceManager.get(); }
    BluetoothEventManager* getEventManager() { return &mEventManager; }
    LocalBluetoothProfileManager* getProfileManager() { return mProfileManager.get(); }

private:
    LocalBluetoothManager();
    ~LocalBluetoothManager();

    LocalBluetoothAdapter mLocalAdapter;
    std::unique_ptr<LocalBluetoothProfileManager> mProfileManager;
    std::unique_ptr<CachedBluetoothDeviceManager> mDeviceManager;
    BluetoothEventManager mEventManager;
};

} // namespace preferencedemo

#endif // PREFERENCEDRMO_LOCAL_BLUETOOTH_MANAGER_H
