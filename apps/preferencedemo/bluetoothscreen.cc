/*! Bluetooth screens (AOSP Settings bluetooth; classes in bluetooth/). */
#include "settingsfragment.h"
#include <preference/switchpreference.h>
#include <widget/toast.h>
#include <app/alertdialog.h>
#include <bluetoothadapter.h>
#include <bluetoothdevice.h>
#include <core/app.h>
#include <core/handler.h>

using namespace cdroid;  // the app code uses bare framework names


// --- Bluetooth screens (AOSP Settings bluetooth; classes in bluetooth/) ------

void SettingsFragment::setupConnectedScreen() {
    mBtAlive->store(true);
    cdroid::BluetoothAdapter& bt = cdroid::BluetoothAdapter::getDefaultAdapter();

    // BluetoothEnabler: the switch drives the radio; adapter flips come back
    // via onBluetoothStateChanged (the event manager delivers on main).
    ensureBluetoothCallbacks();

    if (auto* sw = dynamic_cast<cdroid::SwitchPreference*>(findPreference("bluetooth_enabled"))) {
        sw->setChecked(bt.isEnabled());
        sw->setOnPreferenceChangeListener(
                [this](cdroid::Preference&, const nonstd::any& newValue) {
            preferencedemo::LocalBluetoothAdapter* adapter =
                    preferencedemo::LocalBluetoothManager::getInstance()->getBluetoothAdapter();
            if (nonstd::any_cast<bool>(newValue)) adapter->enable();
            else adapter->disable();
            refreshBluetoothStatus();
            return true;
        });
    }
    if (cdroid::Preference* name = findPreference("device_name")) {
        name->setOnPreferenceClickListener([this](cdroid::Preference&) {
            showDeviceRenameDialog();
            return true;
        });
    }
    // The pair-new-device row navigates through the screen_ router
    // (onPreferenceTreeClick -> screen_bluetooth_pairing); no listener here.

    // BluetoothSettings' paired-devices category: BONDED filter over the
    // cache (AOSP addDeviceCategory(paired, BONDED_DEVICE_FILTER, true)).
    mDeviceList = std::make_unique<preferencedemo::DeviceListPreferenceFragment>(this);
    mDeviceList->onStart();
    if (auto* paired = dynamic_cast<cdroid::PreferenceGroup*>(findPreference("paired_devices"))) {
        mDeviceList->addDeviceCategory(paired, "已配对的设备",
                preferencedemo::DeviceListPreferenceFragment::FILTER_BONDED, true);
    }
    refreshBluetoothStatus();
}

void SettingsFragment::setupBluetoothPairingScreen() {
    mBtAlive->store(true);
    ensureBluetoothCallbacks();

    // DevicePickerFragment shape: the available-devices ProgressCategory
    // (spinner while scanning, empty text when a sweep ends empty) replaces
    // the XML stub under the same key.
    auto* available = new preferencedemo::BluetoothProgressCategory(requireContext());
    available->setKey("bt_device_list");
    available->setEmptyTextRes("未在附近找到蓝牙设备。");
    if (cdroid::PreferenceScreen* screen = getPreferenceScreen()) {
        if (cdroid::Preference* stub = findPreference("bt_device_list")) {
            screen->removePreference(stub);
            delete stub;
        }
        screen->addPreference(available);
    }

    mDeviceList = std::make_unique<preferencedemo::DeviceListPreferenceFragment>(this);
    mDeviceList->onStart();
    // AOSP updateContent(STATE_ON): ALL filter over the cache, then scan.
    mDeviceList->addDeviceCategory(available, "可用设备",
            preferencedemo::DeviceListPreferenceFragment::FILTER_ALL, true);
    mDeviceList->enableScanning();
    available->setProgress(true);
}

void SettingsFragment::refreshBluetoothStatus() {
    cdroid::Preference* name = findPreference("device_name");
    if (name != nullptr) {
        preferencedemo::LocalBluetoothAdapter* adapter =
                preferencedemo::LocalBluetoothManager::getInstance()->getBluetoothAdapter();
        if (!adapter->isEnabled()) name->setSummary("Bluetooth 关");
        else {
            const std::string addr = adapter->getAddress();
            name->setSummary(adapter->getName()
                    + (addr.empty() ? std::string() : "  ·  " + addr));
        }
    }
    // AOSP updateFooterPreference: the MAC footer row.
    cdroid::Preference* footer = findPreference("bluetooth_footer");
    if (footer != nullptr) {
        footer->setTitle("设备的蓝牙地址："
                + cdroid::BluetoothAdapter::getDefaultAdapter().getAddress());
    }
}

void SettingsFragment::showDeviceRenameDialog() {
    // LocalDeviceNameDialogFragment shape: rename the local adapter alias.
    cdroid::Context* ctx = requireContext();
    if (ctx == nullptr) return;
    preferencedemo::LocalBluetoothAdapter* adapter =
            preferencedemo::LocalBluetoothManager::getInstance()->getBluetoothAdapter();
    auto* input = new cdroid::EditText(ctx);
    input->setText(adapter->getName());
    showAutoDelete(cdroid::AlertDialog::Builder(ctx)
        .setTitle("设备名称")
        .setView(input)
        .setPositiveButton("保存", [this, input](cdroid::DialogInterface&, int) {
            preferencedemo::LocalBluetoothManager::getInstance()
                    ->getBluetoothAdapter()->setName(std::string(input->getText()));
            refreshBluetoothStatus();
        })
        .setNegativeButton("取消", [](cdroid::DialogInterface&, int) {})
        .create());
}

// preferencedemo::BluetoothCallback (main thread).

void SettingsFragment::onBluetoothStateChanged(int bluetoothState) {
    using preferencedemo::DeviceListPreferenceFragment;
    if (auto* sw = dynamic_cast<cdroid::SwitchPreference*>(
            findPreference("bluetooth_enabled"))) {
        sw->setChecked(bluetoothState == cdroid::BluetoothAdapter::STATE_ON);
    }
    if (cdroid::Preference* tether = findPreference("bluetooth_tethering")) {
        tether->setEnabled(bluetoothState == cdroid::BluetoothAdapter::STATE_ON);
    }
    refreshBluetoothStatus();
    if (mDeviceList == nullptr) return;
    if (bluetoothState == cdroid::BluetoothAdapter::STATE_ON) {
        // AOSP BluetoothSettings/PairingDetail updateContent(STATE_ON).
        if (auto* progress = dynamic_cast<preferencedemo::BluetoothProgressCategory*>(
                findPreference("bt_device_list"))) {
            progress->setProgress(true);
            mDeviceList->addDeviceCategory(
                    progress, "可用设备",
                    DeviceListPreferenceFragment::FILTER_ALL, false);
            mDeviceList->enableScanning();
        } else if (auto* paired = dynamic_cast<cdroid::PreferenceGroup*>(
                findPreference("paired_devices"))) {
            mDeviceList->addDeviceCategory(paired, "已配对的设备",
                    DeviceListPreferenceFragment::FILTER_BONDED, true);
        }
    }
}

void SettingsFragment::onScanningStateChanged(bool started) {
    // PairingDetail.onScanningStateChanged: keep the spinner while the
    // screen wants scanning; show the empty text when a sweep ends empty.
    if (cdroid::Preference* listPref = findPreference("bt_device_list")) {
        if (auto* progress = dynamic_cast<preferencedemo::BluetoothProgressCategory*>(listPref)) {
            progress->setProgress(started);
        }
    }
}

// cdroid::BluetoothPairingListener (agent thread; marshaled to main).

void SettingsFragment::onPairingRequest(const cdroid::BluetoothDevice& device,
                                        int pairingVariant, uint32_t passkey) {
    if (!mBtAlive->load()) return;
    static cdroid::Handler sBtHandler(cdroid::Looper::getMainLooper());
    sBtHandler.post([this, alive = mBtAlive, device, pairingVariant, passkey]() mutable {
        if (!*alive) return;
        cdroid::Context* c = requireContext();
        if (c == nullptr) return;
        cdroid::BluetoothAdapter& bt = cdroid::BluetoothAdapter::getDefaultAdapter();
        const std::string display = device.getName().empty()
                ? device.getAddress() : device.getName();
        using cdroid::BluetoothDevice;
        if (pairingVariant == BluetoothDevice::PAIRING_VARIANT_PIN
                || pairingVariant == BluetoothDevice::PAIRING_VARIANT_PIN_16_DIGITS) {
            auto* input = new cdroid::EditText(c);
            input->setHint("PIN");
            showAutoDelete(cdroid::AlertDialog::Builder(c)
                .setTitle("输入 " + display + " 的 PIN")
                .setView(input)
                .setPositiveButton("配对", [input](cdroid::DialogInterface&, int) {
                    cdroid::BluetoothAdapter::getDefaultAdapter()
                        .replyPairingPin(std::string(input->getText()));
                })
                .setNegativeButton("取消", [](cdroid::DialogInterface&, int) {
                    cdroid::BluetoothAdapter::getDefaultAdapter()
                        .cancelPairingUserInput();
                })
                .create());
        } else if (pairingVariant == BluetoothDevice::PAIRING_VARIANT_PASSKEY) {
            auto* input = new cdroid::EditText(c);
            input->setHint("6 位数字密钥");
            showAutoDelete(cdroid::AlertDialog::Builder(c)
                .setTitle("输入 " + display + " 的密钥")
                .setView(input)
                .setPositiveButton("配对", [input](cdroid::DialogInterface&, int) {
                    const std::string t = std::string(input->getText());
                    try { cdroid::BluetoothAdapter::getDefaultAdapter()
                            .replyPairingPasskey((uint32_t)std::stoul(t)); }
                    catch (...) { cdroid::BluetoothAdapter::getDefaultAdapter()
                            .cancelPairingUserInput(); }
                })
                .setNegativeButton("取消", [](cdroid::DialogInterface&, int) {
                    cdroid::BluetoothAdapter::getDefaultAdapter()
                        .cancelPairingUserInput();
                })
                .create());
        } else if (pairingVariant == BluetoothDevice::PAIRING_VARIANT_PASSKEY_CONFIRMATION
                || pairingVariant == BluetoothDevice::PAIRING_VARIANT_CONSENT) {
            // Numeric comparison: the user must compare the code on both
            // devices (commit 6a54ac765 added exactly this display).
            std::string message = "与 " + display + " 配对?";
            if (pairingVariant == BluetoothDevice::PAIRING_VARIANT_PASSKEY_CONFIRMATION
                    && passkey != 0) {
                message += "\n核对双方设备显示的数字: " + std::to_string(passkey);
            }
            showAutoDelete(cdroid::AlertDialog::Builder(c)
                .setTitle("配对请求")
                .setMessage(message)
                .setPositiveButton("配对", [](cdroid::DialogInterface&, int) {
                    cdroid::BluetoothAdapter::getDefaultAdapter()
                        .replyPairingConfirmation(true);
                })
                .setNegativeButton("取消", [](cdroid::DialogInterface&, int) {
                    cdroid::BluetoothAdapter::getDefaultAdapter()
                        .replyPairingConfirmation(false);
                })
                .create());
        } else {
            bt.cancelPairingUserInput();
        }
    });
}

void SettingsFragment::onDisplayPasskey(const cdroid::BluetoothDevice& device,
                                        uint32_t passkey, int) {
    if (!mBtAlive->load()) return;
    static cdroid::Handler sBtHandler(cdroid::Looper::getMainLooper());
    sBtHandler.post([this, alive = mBtAlive, device, passkey]() mutable {
        if (!*alive) return;
        cdroid::Context* c = requireContext();
        if (c == nullptr) return;
        const std::string display = device.getName().empty()
                ? device.getAddress() : device.getName();
        cdroid::Toast::makeText(c, "在 " + display + " 上输入密钥 " +
                std::to_string(passkey), cdroid::Toast::LENGTH_LONG)->show();
    });
}

void SettingsFragment::onPairingCancelled(const cdroid::BluetoothDevice&) {
    if (!mBtAlive->load()) return;
    static cdroid::Handler sBtHandler(cdroid::Looper::getMainLooper());
    sBtHandler.post([this, alive = mBtAlive]{
        if (!*alive) return;
        cdroid::Context* c = requireContext();
        if (c != nullptr) {
            cdroid::Toast::makeText(c, "配对已取消", cdroid::Toast::LENGTH_SHORT)->show();
        }
    });
}

void SettingsFragment::cycleStep(int index) {
    // File-local main-looper handler: PreferenceFragment::mHandler is private.
    static cdroid::Handler sCycleHandler(cdroid::Looper::getMainLooper());
    cdroid::PreferenceScreen* screen = getPreferenceScreen();
    if (screen == nullptr || index >= screen->getPreferenceCount()) {
        cdroid::App::getInstance().exit(0);
        return;
    }
    cdroid::Preference* p = screen->getPreference(index);
    const bool isScreen = dynamic_cast<cdroid::PreferenceScreen*>(p) != nullptr;
    p->performClick();
    if (isScreen) {
        // Let the pushed sub-screen settle, pop it via the host Window's
        // virtual onBackPressed, then walk on.
        const auto alive = mCycleAlive;
        sCycleHandler.postDelayed([this, alive, index]() {
            if (!alive->load()) return;
            getActivity()->onBackPressed();
            sCycleHandler.postDelayed([this, alive, index]() {
                if (!alive->load()) return;
                cycleStep(index + 1);
            }, 3000);
        }, 6000);
    } else {
        const auto alive = mCycleAlive;
        sCycleHandler.postDelayed([this, alive, index]() {
            if (!alive->load()) return;
            cycleStep(index + 1);
        }, 2500);
    }
}

/** Hosts the settings hierarchy; nested screens push a new SettingsFragment. */
