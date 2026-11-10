#ifndef __STUB_BLUETOOTH_CLIENT_H__
#define __STUB_BLUETOOTH_CLIENT_H__

#include "bluetoothclient.h"

namespace cdroid {

/* No-radio BluetoothClient transport: the platform seam for builds with no
 * BlueZ/sd-bus (musl toolchains that cannot build libsystemd, e.g. the
 * tinat113 Tina SDK). Every operation reports failure and the caches stay
 * empty, so the android.bluetooth classes above the seam degrade exactly
 * like a machine with no bluetooth radio: isEnabled() == false, discovery
 * fails, no devices, no GATT. The UI keeps working; nothing lies about
 * state. Selected at build time by CDROID_HAVE_BLUEZ (src/bluetooth/
 * CMakeLists.txt) — same seam shape as __ANDROID__ -> JniBluetoothClient. */
class StubBluetoothClient : public BluetoothClient {
public:
    explicit StubBluetoothClient(const Events& events);
    ~StubBluetoothClient() override = default;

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

private:
    /* Kept for symmetry with BluezClient (ctor-once, read-only); the stub
     * never dispatches — there is nothing to report on a radio-less box. */
    Events mEvents;
};

} // namespace cdroid

#endif /* __STUB_BLUETOOTH_CLIENT_H__ */
