#ifndef __BLUETOOTH_CLIENT_H__
#define __BLUETOOTH_CLIENT_H__

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include <core/callbackbase.h>   /* EventSet listener base (header-only) */

namespace cdroid {

/**
 * Transport-agnostic client interface behind the android.bluetooth port —
 * the AOSP IBluetooth binder seam. The public classes (BluetoothAdapter /
 * BluetoothDevice / BluetoothGatt / ...) talk to this interface only, so
 * the transport is swappable per platform:
 *
 *   Linux   — BluezClient (this interface over BlueZ / bluetoothd via
 *             sd-bus, bluezclient.{h,cc})
 *   Android — JniBluetoothClient (the same interface over the framework's
 *             own android.bluetooth API through JNI, jniclient.{h,cc};
 *             there is no BlueZ/D-Bus there, the framework IS the stack)
 *
 * Method semantics, the Events contract and the snapshot struct shapes are
 * normative and shared by both implementations; see bluezclient.h for the
 * original behavioral documentation (cache-then-signal model, property
 * change vocabulary, pairing-agent handshake).
 */
class BluetoothClient {
public:
    /* Snapshot of the per-remote-device state the transport tracks. Field
     * names keep their BlueZ lineage (they were lifted from the org.bluez
     * Device1 cache); the Android backend fills the same shapes from its
     * own broadcasts/callbacks. Values are already in the android.bluetooth
     * forms (short RSSI, CoD int, address upper-cased). */
    struct GattService {
        std::string objectPath;   /* transport-local key (unique, stable) */
        std::string devicePath;   /* owning device's transport key */
        std::string uuid;
    };
    struct GattCharacteristic {
        std::string objectPath;   /* transport-local key (unique, stable) */
        std::string servicePath;
        std::string uuid;
        std::vector<std::string> flags;   /* "read","write","notify",... */
        std::vector<uint8_t> value;
        bool notifying = false;
    };
    struct Device {
        std::string objectPath;   /* transport-local key (unique, stable) */
        std::string address;      /* "AA:BB:CC:DD:EE:FF" */
        std::string name;         /* remote name (may be empty until resolved) */
        std::string alias;        /* user-writable alias (defaults to name) */
        std::string addressType;  /* "public"/"random" — present on LE devices */
        bool paired = false;
        bool connected = false;
        bool trusted = false;
        int16_t rssi = 0;         /* 0 = unknown; valid values negative */
        uint32_t cod = 0;         /* Class of Device */
        std::vector<std::string> uuids;
    };

    /* Multi-callback surface: EventSet + std::function slots — fill the
     * members with lambdas and hand a copy to the implementation's
     * constructor; unset slots are no-ops. Handlers run on the
     * transport's monitor/dispatch thread with the VALUES riding along
     * (never re-read them with a synchronous call back into the same
     * client — self-deadlock). */
    class Events : public EventSet {
    public:
        /* Adapter-level property flips. `name` uses the BlueZ property
         * vocabulary ("Powered", "Discovering", "Alias", "Address") —
         * the adapter layer's switch is shared across transports, so
         * the Android backend synthesizes the same strings. */
        std::function<void(const std::string& name, bool value)> onAdapterBoolChanged;
        std::function<void(const std::string& name,
                           const std::string& value)> onAdapterStringChanged;
        /* A remote device appeared (discovery result or bonded device
         * coming back into the cache). */
        std::function<void(const Device& device)> onDeviceAdded;
        /* A device property changed (Name/Alias/Paired/RSSI/Connected...);
         * `name` is the BlueZ property vocabulary ("Paired", "Connected",
         * "RSSI", ...). */
        std::function<void(const Device& device,
                           const std::string& name)> onDevicePropertyChanged;
        /* A device disappeared (unpaired/removed); keyed by objectPath. */
        std::function<void(const std::string& objectPath)> onDeviceRemoved;
        /* A GATT characteristic's Value/Notifying property changed. */
        std::function<void(const GattCharacteristic& ch)> onGattCharacteristicChanged;
        /* Transport service lost and re-established (daemon restart /
         * process death). */
        std::function<void()> onBluezDisconnected;
        std::function<void()> onBluezReconnected;
        /* Pairing requests; the pending stack request is held until the
         * replyPairing*() methods answer it. */
        std::function<void(const std::string& address)> onPairingPinRequested;
        std::function<void(const std::string& address)> onPairingPasskeyRequested;
        std::function<void(const std::string& address,
                           uint32_t passkey)> onPairingConfirmationRequested;
        /* Consent-only variants — AOSP surfaces these as
         * PAIRING_VARIANT_CONSENT. */
        std::function<void(const std::string& address)> onPairingConsentRequested;
        std::function<void(const std::string& address,
                           uint32_t passkey)> onDisplayPasskey;
        std::function<void()> onPairingCancelled;
    };

    virtual ~BluetoothClient() = default;

    /* Bind the transport. Never blocks longer than one round trip; safe
     * to call repeatedly. With no stack present connect() fails,
     * isConnected() stays false and the transport keeps retrying in the
     * background so the adapter appears when the stack does. */
    virtual bool connect() = 0;
    virtual bool isConnected() const = 0;
    /* true when a local adapter exists (Linux: bluetoothd owns objects;
     * Android: BluetoothManager reports one). */
    virtual bool hasAdapter() const = 0;
    /* Transport-local adapter key (Linux object path analog; opaque to
     * callers, empty when no adapter). */
    virtual std::string adapterPath() const = 0;

    /* --- synchronous requests (caller thread) --------------------------- */

    /* Adapter property access (BlueZ vocabulary names). Cached reads —
     * the snapshot + signals/events maintain Powered/Discovering/Alias —
     * never touch the transport; the request methods below do. Returns
     * false on type mismatch, unknown property, or transport failure. */
    virtual bool getAdapterBool(const std::string& name, bool& value) const = 0;
    virtual bool getAdapterString(const std::string& name, std::string& value) const = 0;
    virtual bool setAdapterBool(const std::string& name, bool value) = 0;
    virtual bool setAdapterString(const std::string& name, const std::string& value) = 0;

    virtual bool startDiscovery() = 0;
    virtual bool cancelDiscovery() = 0;

    /* --- PAN (BNEP) ------------------------------------------------------ */
    /* Linux: NetworkServer1 nap register/unregister + Device Network1
     * connect. Android: privileged (BLUETOOTH_PRIVILEGED) — the stub
     * backend returns false and keeps isNapServerRegistered() false. */
    virtual bool networkServerRegister(const std::string& role, const std::string& bridge) = 0;
    virtual bool networkServerUnregister(const std::string& role) = 0;
    virtual bool isNapServerRegistered() const = 0;
    virtual bool networkConnect(const std::string& address, const std::string& role,
                                std::string& ifaceOut) = 0;
    virtual bool networkDisconnect(const std::string& address) = 0;

    /* --- bonding ---------------------------------------------------------- */
    virtual bool pairDevice(const std::string& address) = 0;
    virtual bool removeDevice(const std::string& address) = 0;
    virtual bool setDeviceAlias(const std::string& address, const std::string& alias) = 0;
    /* AOSP's stack trusts every bonded device at bond completion; the
     * Linux backend needs the explicit BlueZ flag, the Android backend
     * has nothing to do (the stack already does it). */
    virtual bool setDeviceTrusted(const std::string& address, bool trusted) = 0;

    /* --- LE / connection management --------------------------------------- */
    /* Discovery filter + start in one shot: transport "le"/"auto",
     * service-uuid filter list (may be empty), rssi threshold
     * (INT16_MIN = unset). */
    virtual bool startLeDiscovery(const std::vector<std::string>& uuidFilter,
                                  int16_t rssiThreshold) = 0;
    /* GATT bearer connect / disconnect for one device. */
    virtual bool connectDevice(const std::string& address) = 0;
    virtual bool disconnectDevice(const std::string& address) = 0;
    /* Connect exactly one profile by 128-bit UUID string. */
    virtual bool connectDeviceProfile(const std::string& address,
                                      const std::string& uuid) = 0;
    virtual bool disconnectDeviceProfile(const std::string& address,
                                         const std::string& uuid) = 0;

    /* --- GATT cache (snapshot at connect, refreshed by events) ------------ */
    virtual std::vector<GattService> getGattServices(const std::string& deviceAddress) const = 0;
    virtual std::vector<GattCharacteristic> getGattCharacteristics(
            const std::string& servicePath) const = 0;
    /* Read/write a characteristic by its objectPath key; write without
     * response uses the type flag. Returns the byte vector (read) /
     * success (write). */
    virtual bool gattRead(const std::string& characteristicPath,
                          std::vector<uint8_t>& out) = 0;
    virtual bool gattWrite(const std::string& characteristicPath,
                           const std::vector<uint8_t>& value, bool withoutResponse) = 0;
    virtual bool gattSetNotify(const std::string& characteristicPath, bool enable) = 0;

    /* --- pairing agent ----------------------------------------------------- */
    /* Register the local pairing agent (capability: "DisplayYesNo" for an
     * interactive UI, "NoInputNoOutput" for just-works). Requests surface
     * through Events and stay pending until the reply calls below.
     * Android: pairing is system-UI driven; registerAgent() is a no-op
     * success and the ACTION_PAIRING_REQUEST analog still surfaces
     * through the Events slots. */
    virtual bool registerAgent(const std::string& capability) = 0;
    virtual bool replyPairingPin(const std::string& pin) = 0;
    virtual bool replyPairingPasskey(uint32_t passkey) = 0;
    virtual bool replyPairingConfirmation(bool confirm) = 0;
    virtual void cancelPairingReply() = 0;

    /* --- device cache (maintained by the transport; copy under lock) ------ */
    virtual std::vector<Device> getDevices() const = 0;
    virtual bool findDevice(const std::string& address, Device& out) const = 0;

    /* Re-enumerate stack state into the caches (also used by
     * BluetoothGatt::discoverServices after a connect). */
    virtual bool refreshManagedObjects() = 0;
};

/* Compatibility aliases: the snapshot types were lifted from the BlueZ
 * cache and every consumer (bluetoothadapter/gatt/le/profile + the
 * preferencedemo screens) spells them with the Bluez prefix. Keep those
 * spellings working; new code should use the BluetoothClient:: names. */
using BluezGattService = BluetoothClient::GattService;
using BluezGattCharacteristic = BluetoothClient::GattCharacteristic;
using BluezDevice = BluetoothClient::Device;

} // namespace cdroid

#endif /* __BLUETOOTH_CLIENT_H__ */
