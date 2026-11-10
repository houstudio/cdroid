/* No-radio transport — see stubbluetoothclient.h. Every method is the
 * failure answer; no state, no threads, no bus. The public classes'
 * error paths are the behavior contract here (mirrors a machine with no
 * bluetooth radio). */
#include "stubbluetoothclient.h"

namespace cdroid {

StubBluetoothClient::StubBluetoothClient(const Events& events)
    : mEvents(events) {}

bool StubBluetoothClient::connect() { return false; }
bool StubBluetoothClient::isConnected() const { return false; }
bool StubBluetoothClient::hasAdapter() const { return false; }
std::string StubBluetoothClient::adapterPath() const { return {}; }

bool StubBluetoothClient::getAdapterBool(const std::string&, bool&) const { return false; }
bool StubBluetoothClient::getAdapterString(const std::string&, std::string&) const { return false; }
bool StubBluetoothClient::setAdapterBool(const std::string&, bool) { return false; }
bool StubBluetoothClient::setAdapterString(const std::string&, const std::string&) { return false; }

bool StubBluetoothClient::startDiscovery() { return false; }
bool StubBluetoothClient::cancelDiscovery() { return false; }

bool StubBluetoothClient::networkServerRegister(const std::string&, const std::string&) { return false; }
bool StubBluetoothClient::networkServerUnregister(const std::string&) { return false; }
bool StubBluetoothClient::isNapServerRegistered() const { return false; }
bool StubBluetoothClient::networkConnect(const std::string&, const std::string&,
                                         std::string& ifaceOut) {
    ifaceOut.clear();
    return false;
}
bool StubBluetoothClient::networkDisconnect(const std::string&) { return false; }

bool StubBluetoothClient::pairDevice(const std::string&) { return false; }
bool StubBluetoothClient::removeDevice(const std::string&) { return false; }
bool StubBluetoothClient::setDeviceAlias(const std::string&, const std::string&) { return false; }
bool StubBluetoothClient::setDeviceTrusted(const std::string&, bool) { return false; }

bool StubBluetoothClient::startLeDiscovery(const std::vector<std::string>&,
                                           int16_t) { return false; }
bool StubBluetoothClient::connectDevice(const std::string&) { return false; }
bool StubBluetoothClient::disconnectDevice(const std::string&) { return false; }
bool StubBluetoothClient::connectDeviceProfile(const std::string&,
                                               const std::string&) { return false; }
bool StubBluetoothClient::disconnectDeviceProfile(const std::string&,
                                                  const std::string&) { return false; }

std::vector<BluetoothClient::GattService> StubBluetoothClient::getGattServices(
        const std::string&) const { return {}; }
std::vector<BluetoothClient::GattCharacteristic> StubBluetoothClient::getGattCharacteristics(
        const std::string&) const { return {}; }
bool StubBluetoothClient::gattRead(const std::string&, std::vector<uint8_t>& out) {
    out.clear();
    return false;
}
bool StubBluetoothClient::gattWrite(const std::string&, const std::vector<uint8_t>&,
                                    bool) { return false; }
bool StubBluetoothClient::gattSetNotify(const std::string&, bool) { return false; }

bool StubBluetoothClient::registerAgent(const std::string&) { return false; }
bool StubBluetoothClient::replyPairingPin(const std::string&) { return false; }
bool StubBluetoothClient::replyPairingPasskey(uint32_t) { return false; }
bool StubBluetoothClient::replyPairingConfirmation(bool) { return false; }
void StubBluetoothClient::cancelPairingReply() {}

std::vector<BluetoothClient::Device> StubBluetoothClient::getDevices() const { return {}; }
bool StubBluetoothClient::findDevice(const std::string&, Device&) const { return false; }

bool StubBluetoothClient::refreshManagedObjects() { return false; }

} // namespace cdroid
