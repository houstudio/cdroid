/* WifiBridge — the Java half of cdnet's Android wifi transport.
 *
 * Same shape as org.cdroid.bt.BtBridge (the cdblue precedent): the CDROID
 * payload is pure native, but the framework's wifi API is callback-driven
 * Java — state/scan/network events arrive as broadcasts, live data comes
 * from WifiManager calls. This class holds the receivers and the adapter
 * object, calling back into native through RegisterNatives.
 *
 * The native half (src/net/wifi/wifijni.cc) is a TRANSLATOR, not a
 * reimplementation: it answers wpa_ctrl-vocabulary requests ("STATUS",
 * "SCAN_RESULTS", "SCAN", "RECONNECT"...) against the framework API and
 * synthesizes wpa-format text, so every parser in wifimanager.cc stays
 * shared verbatim across platforms. Packed string formats here are
 * parsed ONLY in wifijni.cc.
 *
 * Privilege notes (normal app payload): setWifiEnabled takes the Settings
 * panel consent path on T+; startScan is framework-throttled (4x/2min in
 * foreground — repeated calls return false, not an error); connect-by-id
 * is restricted since 10 (reconnect() still works for saved networks).
 */
package org.cdroid.net;

import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.content.pm.PackageManager;
import android.net.wifi.WifiInfo;
import android.net.wifi.WifiManager;
import android.os.Build;

public final class WifiBridge {
    private static Context sContext;
    private static android.app.Activity sActivity;
    private static WifiManager sWifi;
    private static boolean sReceiversRegistered;

    private WifiBridge() {}

    /* ---- native callbacks (RegisterNatives; see wifijni.cc) ------------ */

    /** WIFI_STATE_CHANGED; states are WifiManager.WIFI_STATE_*. */
    private static native void onWifiStateChanged(int prevState, int state);
    /** SCAN_RESULTS_AVAILABLE (results are pulled, not ridden, like the
     *  supplicant event stream). */
    private static native void onScanResultsAvailable(boolean succeeded);
    /** NETWORK_STATE_CHANGED; packed = ssid|bssid|mac|rssil|ip|linkspeed|freq
     *  (the WifiInfo fields the wpa STATUS synthesizer needs). */
    private static native void onNetworkStateChanged(String packed);
    private static native void onRssiChanged(int rssi);

    /* ---- lifecycle --------------------------------------------------------- */

    /** Bind receivers + the adapter. False when the device has no wifi. */
    public static boolean install(Context context) {
        if (sContext == null)
            sContext = context.getApplicationContext() != null
                    ? context.getApplicationContext() : context;
        if (sActivity == null && context instanceof android.app.Activity)
            sActivity = (android.app.Activity) context;   // panel intents need a UI context
        sWifi = (WifiManager) sContext.getSystemService(Context.WIFI_SERVICE);
        if (sWifi == null) return false;
        if (!sReceiversRegistered) {
            IntentFilter f = new IntentFilter();
            f.addAction(WifiManager.WIFI_STATE_CHANGED_ACTION);
            f.addAction(WifiManager.SCAN_RESULTS_AVAILABLE_ACTION);
            f.addAction(WifiManager.NETWORK_STATE_CHANGED_ACTION);
            f.addAction(WifiManager.RSSI_CHANGED_ACTION);
            // protected system broadcasts (b/309437861 family: NOT_EXPORTED
            // can silently block them) — RECEIVER_EXPORTED is the safe choice
            if (Build.VERSION.SDK_INT >= 33) {
                sContext.registerReceiver(mReceiver, f, Context.RECEIVER_EXPORTED);
            } else {
                sContext.registerReceiver(mReceiver, f);
            }
            sReceiversRegistered = true;
        }
        return true;
    }

    /** Drop receivers (native teardown calls this). */
    public static void shutdown() {
        if (sContext != null && sReceiversRegistered) {
            try { sContext.unregisterReceiver(mReceiver); } catch (Exception ignored) {}
            sReceiversRegistered = false;
        }
    }

    /* ---- sync surface (the wpa-vocabulary translator's arms) ------------- */

    public static int wifiState() {
        try { return sWifi != null ? sWifi.getWifiState() : WifiManager.WIFI_STATE_UNKNOWN; }
        catch (SecurityException e) { return WifiManager.WIFI_STATE_UNKNOWN; }
    }

    /** Radio on/off. T+ apps cannot call setWifiEnabled directly — the
     *  connectivity settings panel is the sanctioned path ("true" =
     *  submitted; the settled state arrives through WIFI_STATE_CHANGED).
     *  (WifiManager.ACTION_REQUEST_ENABLE exists but is @SystemApi —
     *  Settings.Panel.ACTION_INTERNET_CONNECTIVITY is the public one.) */
    public static boolean setWifiEnabled(boolean enable) {
        if (sWifi == null) return false;
        if (Build.VERSION.SDK_INT >= 29) {
            if (sActivity == null) return false;
            final Intent i = new Intent(android.provider.Settings.Panel.ACTION_INTERNET_CONNECTIVITY);
            i.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
            sActivity.runOnUiThread(new Runnable() {
                @Override public void run() {
                    try { sActivity.startActivity(i); } catch (Exception ignored) {}
                }
            });
            return true;
        }
        try { return sWifi.setWifiEnabled(enable); }
        catch (SecurityException e) { return false; }
    }

    public static boolean startScan() {
        try { return sWifi != null && sWifi.startScan(); }
        catch (SecurityException e) { return false; }
    }

    public static boolean reconnect() {
        try { return sWifi != null && sWifi.reconnect(); }
        catch (SecurityException e) { return false; }
    }

    /** Scan results, one per line: bssid|freq|level|flags|ssid (the wpa
     *  SCAN_RESULTS field order; flags is the "[WPA2-PSK-CCMP][ESS]"-style
     *  capabilities string, "" when none). */
    public static String scanResults() {
        if (sWifi == null) return "";
        StringBuilder sb = new StringBuilder();
        try {
            for (android.net.wifi.ScanResult r : sWifi.getScanResults()) {
                if (sb.length() > 0) sb.append('\n');
                sb.append(r.BSSID != null ? r.BSSID : "").append('|')
                  .append(r.frequency).append('|')
                  .append(r.level).append('|')
                  .append(r.capabilities != null ? r.capabilities : "").append('|')
                  .append(r.SSID != null ? r.SSID : "");
            }
        } catch (SecurityException e) {
            return "";   // location permission gate
        }
        return sb.toString();
    }

    /** Current link packed in the WifiInfo field order the STATUS
     *  synthesizer consumes: ssid|bssid|mac|rssil|ip|linkspeed|freq. */
    public static String connectionInfo() {
        if (sWifi == null) return "";
        try {
            WifiInfo info = sWifi.getConnectionInfo();
            if (info == null) return "";
            int ip = info.getIpAddress();
            String ipStr = String.format("%d.%d.%d.%d",
                    ip & 0xff, (ip >> 8) & 0xff, (ip >> 16) & 0xff, (ip >> 24) & 0xff);
            return orEmpty(info.getSSID()) + "|" + orEmpty(info.getBSSID()) + "|"
                    + orEmpty(info.getMacAddress()) + "|" + info.getRssi() + "|"
                    + ipStr + "|" + info.getLinkSpeed() + "|" + info.getFrequency();
        } catch (SecurityException e) {
            return "";
        }
    }

    /* ---- permissions ----------------------------------------------------------- */

    /** Fine location gates scan results below S; NEARBY_WIFI_DEVICES plus
     *  location cover S+ (neverForLocation). */
    public static boolean hasRuntimePermissions() {
        if (Build.VERSION.SDK_INT >= 33)
            return granted("android.permission.ACCESS_FINE_LOCATION")
                || granted("android.permission.NEARBY_WIFI_DEVICES");
        return granted("android.permission.ACCESS_FINE_LOCATION");
    }

    public static void ensurePermissions() {
        if (sContext == null || hasRuntimePermissions()) return;
        if (sActivity == null) return;
        final String[] req = Build.VERSION.SDK_INT >= 33
                ? new String[] { "android.permission.ACCESS_FINE_LOCATION",
                                 "android.permission.NEARBY_WIFI_DEVICES" }
                : new String[] { "android.permission.ACCESS_FINE_LOCATION" };
        sActivity.runOnUiThread(new Runnable() {
            @Override public void run() {
                try { sActivity.requestPermissions(req, 0x77); } catch (Exception ignored) {}
            }
        });
    }

    private static boolean granted(String perm) {
        return sContext != null
                && sContext.checkSelfPermission(perm) == PackageManager.PERMISSION_GRANTED;
    }

    /* ---- receiver --------------------------------------------------------------- */

    private static final BroadcastReceiver mReceiver = new BroadcastReceiver() {
        @Override public void onReceive(Context context, Intent intent) {
            String action = intent.getAction();
            if (WifiManager.WIFI_STATE_CHANGED_ACTION.equals(action)) {
                int state = intent.getIntExtra(WifiManager.EXTRA_WIFI_STATE,
                        WifiManager.WIFI_STATE_UNKNOWN);
                int prev = intent.getIntExtra(WifiManager.EXTRA_PREVIOUS_WIFI_STATE,
                        WifiManager.WIFI_STATE_UNKNOWN);
                onWifiStateChanged(prev, state);
            } else if (WifiManager.SCAN_RESULTS_AVAILABLE_ACTION.equals(action)) {
                onScanResultsAvailable(
                        intent.getBooleanExtra(WifiManager.EXTRA_RESULTS_UPDATED, true));
            } else if (WifiManager.NETWORK_STATE_CHANGED_ACTION.equals(action)) {
                WifiInfo info = intent.getParcelableExtra(WifiManager.EXTRA_WIFI_INFO);
                if (info != null) {
                    int ip = info.getIpAddress();
                    String ipStr = String.format("%d.%d.%d.%d",
                            ip & 0xff, (ip >> 8) & 0xff, (ip >> 16) & 0xff, (ip >> 24) & 0xff);
                    onNetworkStateChanged(orEmpty(info.getSSID()) + "|"
                            + orEmpty(info.getBSSID()) + "|" + orEmpty(info.getMacAddress())
                            + "|" + info.getRssi() + "|" + ipStr + "|"
                            + info.getLinkSpeed() + "|" + info.getFrequency());
                }
            } else if (WifiManager.RSSI_CHANGED_ACTION.equals(action)) {
                onRssiChanged(intent.getIntExtra(WifiManager.EXTRA_NEW_RSSI, 0));
            }
        }
    };

    private static String orEmpty(String s) { return s != null ? s : ""; }
}
