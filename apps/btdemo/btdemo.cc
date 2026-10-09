/* btdemo — cdblue end-to-end bench: one screen exercising the transport
 * chain (state / discovery / bonding) on whatever platform it runs on.
 * Linux talks to BlueZ, Android talks to the framework stack through
 * JniBluetoothClient + BtBridge — the payload-shaped e2e vehicle for the
 * Android port (permission dialog -> radio on -> scan -> events).
 *
 * Listener callbacks arrive on the transport's monitor thread; every UI
 * touch marshals through View::post (the pattern every demo uses).
 */
#include <cdroid.h>
#include <cdlog.h>
#include <widget/scrollview.h>

#include <bluetoothadapter.h>
#include <bluetoothdevice.h>

#include <cstdio>
#include <functional>
#include <string>

using namespace cdroid;

static const char* stateName(int s) {
    switch (s) {
    case BluetoothAdapter::STATE_OFF: return "OFF";
    case BluetoothAdapter::STATE_TURNING_ON: return "TURNING_ON";
    case BluetoothAdapter::STATE_ON: return "ON";
    case BluetoothAdapter::STATE_TURNING_OFF: return "TURNING_OFF";
    default: return "?";
    }
}
static const char* bondName(int b) {
    switch (b) {
    case BluetoothDevice::BOND_NONE: return "NONE";
    case BluetoothDevice::BOND_BONDING: return "BONDING";
    case BluetoothDevice::BOND_BONDED: return "BONDED";
    default: return "?";
    }
}

int main(int argc, const char* argv[]) {
    App app(argc, argv);
    Window* w = new Window(0, 0, -1, -1);

    ScrollView* scroll = new ScrollView(&App::getInstance());
    w->addView(scroll);
    LinearLayout* layout = new LinearLayout(&App::getInstance());
    layout->setOrientation(LinearLayout::VERTICAL);
    layout->setBackgroundColor(0xFF202830);
    scroll->addView(layout, new ViewGroup::LayoutParams(
            LayoutParams::MATCH_PARENT, LayoutParams::WRAP_CONTENT));

    TextView* status = new TextView(&App::getInstance());
    status->setTextSize(22);
    status->setTextColor(0xFF44FF88);
    status->setPadding(16, 16, 16, 16);
    layout->addView(status);

    TextView* logArea = new TextView(&App::getInstance());
    logArea->setTextSize(18);
    logArea->setTextColor(0xFFDDDDDD);
    logArea->setPadding(16, 8, 16, 16);
    layout->addView(logArea);

    std::string logText;
    BluetoothAdapter& adapter = BluetoothAdapter::getDefaultAdapter();

    auto uiLog = [w, &logText, logArea](const std::string& line) {
        w->post(Runnable([logArea, &logText, line] {
            /* newest on top: no scroll math needed */
            logText = line + "\n" + logText;
            if (logText.size() > 4096) logText.resize(4096);
            logArea->setText(logText);
        }));
    };
    auto refreshStatus = [w, status, &adapter]() {
        w->post(Runnable([status, &adapter] {
            const auto bonded = adapter.getBondedDevices();
            char buf[512];
            snprintf(buf, sizeof(buf),
                     "state: %s (%d)   discovering: %s\nname: %s\naddr: %s\nbonded: %zu",
                     stateName(adapter.getState()), adapter.getState(),
                     adapter.isDiscovering() ? "yes" : "no",
                     adapter.getName().c_str(), adapter.getAddress().c_str(),
                     bonded.size());
            status->setText(buf);
        }));
    };

    auto addBtn = [&](const char* label, std::function<void()> fn) {
        Button* b = new Button(&App::getInstance());
        b->setText(label);
        b->setTextSize(20);
        b->setOnClickListener([fn, label](View&) {
            LOGD("btdemo: %s", label);
            fn();
        });
        layout->addView(b, new LinearLayout::LayoutParams(
                LayoutParams::MATCH_PARENT, LayoutParams::WRAP_CONTENT));
    };

    /* transport events (monitor thread) -> log + status, both via post */
    BluetoothAdapter::AdapterStateListener stateListener{
        [&uiLog, &refreshStatus](int newState, int prevState) {
            uiLog(std::string("[state] ") + stateName(prevState) + " -> " +
                  stateName(newState));
            refreshStatus();
        }};
    BluetoothAdapter::DiscoveryListener discovery;
    discovery.onDiscoveryStarted = [&uiLog] { uiLog("[discovery] started"); };
    discovery.onDiscoveryFinished = [&uiLog] { uiLog("[discovery] finished"); };
    discovery.onDeviceFound = [&uiLog](const BluetoothDevice& device) {
        char line[256];
        snprintf(line, sizeof(line), "[found] %s %s",
                 device.getAddress().c_str(), device.getName().c_str());
        uiLog(line);
    };
    BluetoothAdapter::BondStateListener bondListener{
        [&uiLog](const BluetoothDevice& device, int bond, int prev) {
            char line[256];
            snprintf(line, sizeof(line), "[bond] %s %s -> %s",
                     device.getAddress().c_str(), bondName(prev), bondName(bond));
            uiLog(line);
        }};
    adapter.addAdapterStateListener(stateListener);
    adapter.addDiscoveryListener(discovery);
    adapter.addBondStateListener(bondListener);

    addBtn("Enable", [&adapter, &uiLog] {
        uiLog(adapter.enable() ? "enable(): requested" : "enable(): rejected");
    });
    addBtn("Disable", [&adapter, &uiLog] {
        uiLog(adapter.disable() ? "disable(): requested" : "disable(): rejected");
    });
    addBtn("Start discovery", [&adapter, &uiLog, &refreshStatus] {
        uiLog(adapter.startDiscovery() ? "startDiscovery(): started"
                                       : "startDiscovery(): rejected (permission?)");
        refreshStatus();
    });
    addBtn("Cancel discovery", [&adapter, &uiLog] {
        uiLog(adapter.cancelDiscovery() ? "cancelDiscovery(): ok"
                                        : "cancelDiscovery(): rejected");
    });
    addBtn("Refresh bonded", [&adapter, &uiLog, &refreshStatus] {
        for (const auto& d : adapter.getBondedDevices()) {
            char line[256];
            snprintf(line, sizeof(line), "[bonded] %s %s",
                     d.getAddress().c_str(), d.getName().c_str());
            uiLog(line);
        }
        refreshStatus();
    });

    refreshStatus();
    uiLog("btdemo ready");
    return app.exec();
}
