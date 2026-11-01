#include "devicelistpreferencefragment.h"

#include <bluetoothadapter.h>
#include <core/context.h>

#include "cachedbluetoothdevicemanager.h"

namespace preferencedemo {

DeviceListPreferenceFragment::DeviceListPreferenceFragment(Host* host)
    : mHost(host) {
    mLocalManager = LocalBluetoothManager::getInstance();
    mLocalAdapter = mLocalManager->getBluetoothAdapter();
    // EventSet + lambda (CDROID standard play): the callback surface is a
    // value member, not an inherited interface held by raw pointer.
    mCallbacks.onBluetoothStateChanged =
            [this](int bluetoothState) { onBluetoothStateChanged(bluetoothState); };
    mCallbacks.onScanningStateChanged =
            [this](bool started) { onScanningStateChanged(started); };
    mCallbacks.onDeviceAdded =
            [this](CachedBluetoothDevice* cachedDevice) { onDeviceAdded(cachedDevice); };
    mCallbacks.onDeviceDeleted =
            [this](CachedBluetoothDevice* cachedDevice) { onDeviceDeleted(cachedDevice); };
    mCallbacks.onDeviceBondStateChanged =
            [this](CachedBluetoothDevice* cachedDevice, int bondState) {
                onDeviceBondStateChanged(cachedDevice, bondState);
            };
}

void DeviceListPreferenceFragment::onStart() {
    mLocalManager->getEventManager()->registerCallback(mCallbacks);
}

void DeviceListPreferenceFragment::onStop() {
    // AOSP DevicePickerFragment/PairingDetail onStop: stop scanning (the
    // base class alone does not, but only scanning screens ever enable it).
    disableScanning();
    // AOSP onStop: remove every device row, then unregister. Rows go through
    // removePreference (not a bare delete): the group owns its children
    // (~PreferenceGroup would double-free otherwise) and removePreferenceInt
    // is what invokes onPrepareForRemoval, which unregisters the row's
    // cached-device callback (a bare delete leaves it dangling in the
    // process-singleton cache).
    // Freeing is DEFERRED to the destructor: PreferenceGroupAdapter caches
    // raw pointers in its visible list and posts async syncs, so deleting a
    // row here left the adapter's stale copy dangling — updatePreferences'
    // dynamic_cast/sort then crashed on freed memory (startup SEGV inside
    // __dynamic_cast). The adapter no longer exists by dtor time.
    for (auto it = mDevicePreferenceMap.begin(); it != mDevicePreferenceMap.end(); ) {
        if (mDeviceListGroup != nullptr) {
            mDeviceListGroup->removePreference(it->second);
        }
        // Belt re-entry (~SettingsFragment / onDestroy call onStop again)
        // must find an empty map: PreferenceGroup::removePreference fires
        // notifyHierarchyChanged UNCONDITIONALLY even for rows already gone,
        // and after onDestroyView deleted the adapter that notify dispatches
        // into freed memory (the teardown SEGV). Park the row so the dtor
        // still frees it — the adapter is dead by then.
        mRemovedRows.push_back(it->second);
        it = mDevicePreferenceMap.erase(it);
    }
    mLocalManager->getEventManager()->unregisterCallback(mCallbacks);
}

DeviceListPreferenceFragment::~DeviceListPreferenceFragment() {
    // Rows leave the group in onStop but are freed only here, after the
    // fragment's adapter (which cached their pointers) is destroyed.
    for (const auto& kv : mDevicePreferenceMap) {
        delete kv.second;
    }
    mDevicePreferenceMap.clear();
    for (BluetoothDevicePreference* p : mRemovedRows) {
        delete p;
    }
    mRemovedRows.clear();
}

bool DeviceListPreferenceFragment::onPreferenceClick(cdroid::Preference* preference) {
    auto* btPreference = dynamic_cast<BluetoothDevicePreference*>(preference);
    if (btPreference == nullptr) return false;
    onDevicePreferenceClick(btPreference);
    return true;
}

void DeviceListPreferenceFragment::onDevicePreferenceClick(
        BluetoothDevicePreference* btPreference) {
    btPreference->onClicked();
}

void DeviceListPreferenceFragment::addDeviceCategory(
        cdroid::PreferenceGroup* preferenceGroup, const std::string& title,
        Filter filter, bool addCachedDevices) {
    // AOSP addDeviceCategory: title, group swap, optional cached fill (with
    // the unbonded filter so stale bonded devices stay out of the picker).
    preferenceGroup->setTitle(title);
    mDeviceListGroup = preferenceGroup;
    if (addCachedDevices) {
        // AOSP fills under the UNBONDED filter ("Don't show bonded devices
        // when screen turned back on") because its bonded rows arrive via
        // readPairedDevices' onDeviceAdded dispatch instead. This port
        // fills under the FINAL filter so the paired category (BONDED)
        // populates from the seeded cache directly — documented divergence;
        // the picker screens pass ALL and behave identically either way.
        mFilter = filter;
        for (CachedBluetoothDevice* cachedDevice :
                mLocalManager->getCachedDeviceManager()->getCachedDevicesCopy()) {
            onDeviceAdded(cachedDevice);
        }
    }
    mFilter = filter;
    preferenceGroup->setEnabled(true);
}

void DeviceListPreferenceFragment::onDeviceAdded(CachedBluetoothDevice* cachedDevice) {
    if (mDevicePreferenceMap.count(cachedDevice->getAddress())) return;

    // Prevent updates while the list shows one of the state messages.
    if (mLocalAdapter->getState() != cdroid::BluetoothAdapter::STATE_ON) return;

    // AOSP BluetoothDeviceFilter.matches: BONDED keeps bonded only, UNBONDED
    // drops them, ALL keeps everything; nameless devices hide themselves in
    // the row (BluetoothDevicePreference visibility).
    const bool bonded = cachedDevice->getBondState() == cdroid::BluetoothDevice::BOND_BONDED;
    if (mFilter == FILTER_BONDED && !bonded) return;
    if (mFilter == FILTER_UNBONDED && bonded) return;
    createDevicePreference(cachedDevice);
}

void DeviceListPreferenceFragment::createDevicePreference(
        CachedBluetoothDevice* cachedDevice) {
    if (mDeviceListGroup == nullptr) return;

    const std::string key = cachedDevice->getAddress();
    auto* preference = new BluetoothDevicePreference(
            mHost->prefContext(), cachedDevice, /*showDeviceWithoutNames=*/false,
            BluetoothDevicePreference::TYPE_FIFO);
    preference->setKey(key);
    mDeviceListGroup->addPreference(preference);
    mDevicePreferenceMap[key] = preference;
}

void DeviceListPreferenceFragment::onDeviceDeleted(CachedBluetoothDevice* cachedDevice) {
    // Note: called from the deletion hook BEFORE the cache entry dies.
    const auto it = mDevicePreferenceMap.find(cachedDevice->getAddress());
    if (it != mDevicePreferenceMap.end()) {
        BluetoothDevicePreference* preference = it->second;
        if (mDeviceListGroup != nullptr) {
            mDeviceListGroup->removePreference(preference);
        }
        mDevicePreferenceMap.erase(it);
        // Retire, never free here: the attached adapter caches row pointers
        // across async syncs (same crash family as the deferred onStop fix);
        // freed in the destructor, after the adapter is destroyed.
        mRemovedRows.push_back(preference);
    }
}

void DeviceListPreferenceFragment::onDeviceBondStateChanged(
        CachedBluetoothDevice* cachedDevice, int bondState) {
    if (bondState == cdroid::BluetoothDevice::BOND_BONDED) {
        onDeviceAdded(cachedDevice);
    }
}

void DeviceListPreferenceFragment::onBluetoothStateChanged(int) {
    // The screens refresh their rows on state flips (see the hosts).
}

void DeviceListPreferenceFragment::onScanningStateChanged(bool started) {
    if (!started && mScanEnabled) {
        startScanning();   // AOSP: keep scanning while this screen wants it.
    }
}

void DeviceListPreferenceFragment::enableScanning() {
    // BluetoothAdapter already handles repeated scan requests.
    if (!mScanEnabled) {
        startScanning();
        mScanEnabled = true;
    }
}

void DeviceListPreferenceFragment::disableScanning() {
    if (mScanEnabled) {
        stopScanning();
        mScanEnabled = false;
    }
}

void DeviceListPreferenceFragment::startScanning() {
    if (!mLocalAdapter->isDiscovering()) {
        mLocalAdapter->startDiscovery();
    }
}

void DeviceListPreferenceFragment::stopScanning() {
    if (mLocalAdapter->isDiscovering()) {
        mLocalAdapter->cancelDiscovery();
    }
}

} // namespace preferencedemo
