/* BtBridge — the Java half of cdblue's Android Bluetooth transport.
 *
 * The CDROID payload is pure native (dlopen'd by libtvhal, no JNI_OnLoad),
 * but the framework's Bluetooth API is callback-driven Java: state and
 * discovery arrive as broadcasts, GATT and LE scans through interface
 * callbacks. This class is that adapter: one dex-shipped class the native
 * JniBluetoothClient loads through the app class loader, holding every
 * Java-side object (adapter, receivers, GATT handles) and calling back
 * into native through the static native methods below (registered with
 * RegisterNatives by jniclient.cc — not looked up by name mangling, so
 * the class may be obfuscated/minified freely).
 *
 * Method vocabulary mirrors android.bluetooth; the packed string formats
 * (devices/services/characteristics) are documented at each method and
 * parsed in jniclient.cc. Hidden-API calls (removeBond, setAlias, setPasskey,
 * setPairingConfirmation) go through reflection and fail soft — greylisted
 * APIs work with a warning, blacklisted ones return false.
 */
package org.cdroid.bt;

import android.bluetooth.BluetoothAdapter;
import android.bluetooth.BluetoothDevice;
import android.bluetooth.BluetoothGatt;
import android.bluetooth.BluetoothGattCallback;
import android.bluetooth.BluetoothGattCharacteristic;
import android.bluetooth.BluetoothGattDescriptor;
import android.bluetooth.BluetoothGattService;
import android.bluetooth.BluetoothManager;
import android.bluetooth.BluetoothProfile;
import android.bluetooth.le.ScanCallback;
import android.bluetooth.le.ScanFilter;
import android.bluetooth.le.ScanRecord;
import android.bluetooth.le.ScanResult;
import android.bluetooth.le.ScanSettings;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.content.pm.PackageManager;
import android.os.Build;

import java.lang.reflect.Method;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Map;
import java.util.UUID;

public final class BtBridge {
    private static Context sContext;          // the host activity
    private static BluetoothManager sManager;
    private static BluetoothAdapter sAdapter; // null when no radio
    private static boolean sReceiversRegistered;
    private static boolean sScanning;

    /** GATT bearers, keyed by "AA:BB:CC:DD:EE:FF". */
    private static final Map<String, BluetoothGatt> sGatts = new HashMap<>();

    private BtBridge() {}

    /* ---- native callbacks (RegisterNatives; see jniclient.cc) ------------ */

    /** ACTION_STATE_CHANGED; states are BluetoothAdapter.STATE_*. */
    private static native void onAdapterStateChanged(int prevState, int state);
    /** ACTION_LOCAL_NAME_CHANGED. */
    private static native void onLocalNameChanged(String name);
    private static native void onDiscoveryStarted();
    private static native void onDiscoveryFinished();
    /** ACTION_FOUND; packed = address|name|alias|cod|uuid-csv, rssi is dBm. */
    private static native void onDeviceFound(String packed, int rssi);
    /** ACTION_BOND_STATE_CHANGED; states are BluetoothDevice.BOND_*. */
    private static native void onBondStateChanged(String address, int prevState, int state);
    /** ACTION_ACL_(DIS)CONNECTED. */
    private static native void onAclStateChanged(String address, int connected);
    /** ACTION_PAIRING_REQUEST; variant 0=PIN 1=PASSKEY 2=PASSKEY_CONFIRM 3=CONSENT. */
    private static native void onPairingRequest(String address, int variant, int passkey);
    /** BluetoothLeScanner results (classic discovery does not carry adv data). */
    private static native void onScanResult(String address, String name, int rssi, byte[] record);

    private static native void onGattConnected(String address, int status);
    private static native void onGattDisconnected(String address, int status);
    private static native void onGattServicesDiscovered(String address, int status);
    private static native void onGattCharacteristicChanged(String address, int instanceId, byte[] value);
    /** Read/write completion; status is BluetoothGatt.GATT_*. */
    private static native void onGattCharacteristicRead(String address, int instanceId, int status, byte[] value);
    private static native void onGattCharacteristicWrite(String address, int instanceId, int status);
    /** CCCD (0x2902) write completion — the notify-enable handshake. */
    private static native void onGattDescriptorWrite(String address, int status);

    /* ---- lifecycle --------------------------------------------------------- */

    /** Bind the bridge: context, adapter, broadcast receivers. Returns false
     *  when the device has no Bluetooth adapter at all. Idempotent. */
    public static boolean install(Context context) {
        if (sContext == null)
            sContext = context.getApplicationContext() != null
                    ? context.getApplicationContext() : context;
        if (sActivity == null && context instanceof android.app.Activity)
            sActivity = (android.app.Activity) context;   // permission dialogs need a UI context
        sManager = (BluetoothManager) sContext.getSystemService(Context.BLUETOOTH_SERVICE);
        sAdapter = sManager != null ? sManager.getAdapter() : BluetoothAdapter.getDefaultAdapter();
        if (sAdapter == null) return false;
        if (!sReceiversRegistered) {
            register(new IntentFilter(BluetoothAdapter.ACTION_STATE_CHANGED), mAdapterReceiver);
            IntentFilter f = new IntentFilter();
            f.addAction(BluetoothAdapter.ACTION_DISCOVERY_STARTED);
            f.addAction(BluetoothAdapter.ACTION_DISCOVERY_FINISHED);
            f.addAction(BluetoothAdapter.ACTION_LOCAL_NAME_CHANGED);
            f.addAction(BluetoothDevice.ACTION_FOUND);
            f.addAction(BluetoothDevice.ACTION_BOND_STATE_CHANGED);
            f.addAction(BluetoothDevice.ACTION_ACL_CONNECTED);
            f.addAction(BluetoothDevice.ACTION_ACL_DISCONNECTED);
            f.addAction(BluetoothDevice.ACTION_ACL_DISCONNECT_REQUESTED);
            f.addAction(BluetoothDevice.ACTION_PAIRING_REQUEST);
            register(f, mDeviceReceiver);
            sReceiversRegistered = true;
        }
        return true;
    }

    /** Drop receivers and GATT bearers (native teardown calls this). */
    public static void shutdown() {
        if (sContext != null && sReceiversRegistered) {
            try { sContext.unregisterReceiver(mAdapterReceiver); } catch (Exception ignored) {}
            try { sContext.unregisterReceiver(mDeviceReceiver); } catch (Exception ignored) {}
            sReceiversRegistered = false;
        }
        stopLeScan();
        for (BluetoothGatt g : sGatts.values()) {
            try { g.disconnect(); g.close(); } catch (Exception ignored) {}
        }
        sGatts.clear();
    }

    private static void register(IntentFilter filter, BroadcastReceiver receiver) {
        // 33+ requires an export flag. Every action we take is a PROTECTED
        // system broadcast (only the system can send them), and on several
        // 13/14 builds RECEIVER_NOT_EXPORTED silently blocks system
        // broadcasts (b/309437861 family) — RECEIVER_EXPORTED is the safe
        // choice for protected broadcasts.
        if (Build.VERSION.SDK_INT >= 33) {
            sContext.registerReceiver(receiver, filter, Context.RECEIVER_EXPORTED);
        } else {
            sContext.registerReceiver(receiver, filter);
        }
    }

    /* ---- adapter ----------------------------------------------------------- */

    public static boolean hasAdapter()            { return sAdapter != null; }
    public static int adapterState()              { return sAdapter != null ? sAdapter.getState() : BluetoothAdapter.STATE_OFF; }

    /** Radio power. enable()/disable() are privileged-only for apps since T
     *  (they return false for third parties); the app-sanctioned path is
     *  the consent intent, fired from the host activity. "true" means the
     *  request was submitted — the settled state arrives through
     *  ACTION_STATE_CHANGED either way. */
    public static boolean adapterEnable() {
        if (sAdapter == null) return false;
        if (Build.VERSION.SDK_INT >= 33) return requestRadio(android.bluetooth.BluetoothAdapter.ACTION_REQUEST_ENABLE);
        return sAdapter.enable();
    }

    public static boolean adapterDisable() {
        if (sAdapter == null) return false;
        /* the disable consent action has no public constant (only
         * ACTION_REQUEST_ENABLE is public) — the string is the stable
         * framework value */
        if (Build.VERSION.SDK_INT >= 33)
            return requestRadio("android.bluetooth.adapter.action.REQUEST_DISABLE");
        return sAdapter.disable();
    }

    private static boolean requestRadio(String action) {
        final android.app.Activity a = sActivity;
        if (a == null) return false;
        final Intent i = new Intent(action);
        i.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
        a.runOnUiThread(new Runnable() {
            @Override public void run() {
                try { a.startActivity(i); } catch (Exception ignored) {}
            }
        });
        return true;
    }
    public static String getAddress()             { return sAdapter != null ? sAdapter.getAddress() : null; }
    public static String getName()                { return sAdapter != null ? sAdapter.getName() : null; }
    public static boolean setName(String name)    { return sAdapter != null && sAdapter.setName(name); }
    public static boolean isDiscovering()         { return sAdapter != null && sAdapter.isDiscovering(); }
    public static boolean startDiscovery()        { return sAdapter != null && sAdapter.startDiscovery(); }
    public static boolean cancelDiscovery()       { return sAdapter != null && sAdapter.cancelDiscovery(); }

    /* ---- device cache snapshot --------------------------------------------- */

    /** Bonded devices, one per line: address|name|alias|cod|uuid-csv
     *  (alias falls back to name; empty cod = 0). */
    public static String bondedSnapshot() {
        if (sAdapter == null) return "";
        StringBuilder sb = new StringBuilder();
        for (BluetoothDevice d : sAdapter.getBondedDevices()) {
            if (sb.length() > 0) sb.append('\n');
            sb.append(pack(d));
        }
        return sb.toString();
    }

    private static String pack(BluetoothDevice d) {
        StringBuilder u = new StringBuilder();
        /* getUuids() is null until the SDP cache warms / radio settles */
        android.os.ParcelUuid[] uuids = d.getUuids();
        if (uuids != null) {
            for (android.os.ParcelUuid id : uuids) {
                if (u.length() > 0) u.append(',');
                u.append(id.getUuid().toString());
            }
        }
        int cod = d.getBluetoothClass() != null ? d.getBluetoothClass().getDeviceClass() : 0;
        String name = orEmpty(d.getName());
        return d.getAddress() + "|" + name + "|" + name + "|" + cod + "|" + u + "|"
                + d.getBondState();
    }

    /* ---- bonding ----------------------------------------------------------- */

    public static boolean createBond(String address) {
        BluetoothDevice d = remote(address);
        return d != null && d.createBond();
    }

    /** Hidden API (greylisted) — fails soft on restricted builds. */
    public static boolean removeBond(String address) {
        return invokeHidden(address, "removeBond", new Class<?>[0]);
    }

    /** Per-device rename is setAlias, a hidden API; alias falls back to the
     *  stack-managed name on failure. */
    public static boolean setAlias(String address, String alias) {
        return invokeHidden(address, "setAlias", new Class<?>[] {String.class}, alias);
    }

    /* ---- pairing answers (ACTION_PAIRING_REQUEST replies) ------------------- */

    public static boolean replyPin(String address, String pin) {
        BluetoothDevice d = remote(address);
        return d != null && d.setPin(pin.getBytes());
    }

    /** Hidden API. */
    public static boolean replyPasskey(String address, int passkey) {
        return invokeHidden(address, "setPasskey", new Class<?>[] {int.class}, passkey);
    }

    /** Privileged on modern builds (BLUETOOTH_PRIVILEGED); best effort. */
    public static boolean replyConfirm(String address, boolean confirm) {
        return invokeHidden(address, "setPairingConfirmation",
                new Class<?>[] {boolean.class}, confirm);
    }

    /** Hidden API (BluetoothDevice.cancelPairingUserInput). */
    public static boolean cancelPairingInput(String address) {
        return invokeHidden(address, "cancelPairingUserInput", new Class<?>[0]);
    }

    /* ---- LE scan ------------------------------------------------------------- */

    /** uuidCsv: comma-joined service-uuid filter ("" = no filter); the
     *  rssi threshold is applied on the native side (the BlueZ backend's
     *  post-filter) — only service-uuid filters ride the scanner, where
     *  the controller can do them cheaply. */
    public static boolean startLeScan(String uuidCsv, int rssiThreshold) {
        if (sAdapter == null) return false;
        android.bluetooth.le.BluetoothLeScanner scanner = sAdapter.getBluetoothLeScanner();
        if (scanner == null) return false;
        ScanSettings settings = new ScanSettings.Builder()
                .setScanMode(ScanSettings.SCAN_MODE_LOW_LATENCY).build();
        List<ScanFilter> filters = new ArrayList<>();
        if (uuidCsv != null && !uuidCsv.isEmpty()) {
            for (String s : uuidCsv.split(",")) {
                if (s.isEmpty()) continue;
                filters.add(new ScanFilter.Builder().setServiceUuid(
                        android.os.ParcelUuid.fromString(s)).build());
            }
        }
        try {
            scanner.startScan(filters, settings, mScanCallback);
            sScanning = true;
            return true;
        } catch (SecurityException e) {
            return false;
        }
    }

    public static void stopLeScan() {
        if (sAdapter == null || !sScanning) return;
        try {
            android.bluetooth.le.BluetoothLeScanner scanner = sAdapter.getBluetoothLeScanner();
            if (scanner != null) scanner.stopScan(mScanCallback);
        } catch (SecurityException ignored) {
        }
        sScanning = false;
    }

    /* ---- GATT ---------------------------------------------------------------- */

    /** connectGatt with autoConnect=false — mirrors BlueZ Device1.Connect.
     *  A still-present handle short-circuits, but reports CONNECTED to
     *  native (no framework callback would ever fire for it). */
    public static synchronized boolean gattConnect(String address) {
        BluetoothDevice d = remote(address);
        if (d == null) return false;
        if (sGatts.containsKey(address)) {
            onGattConnected(address, 0 /* GATT_SUCCESS */);
            return true;
        }
        try {
            BluetoothGatt g = d.connectGatt(sContext, false, mGattCallback);
            if (g != null) { sGatts.put(address, g); return true; }
        } catch (SecurityException ignored) {
        }
        return false;
    }

    public static synchronized void gattDisconnect(String address) {
        BluetoothGatt g = sGatts.get(address);
        if (g != null) { try { g.disconnect(); } catch (SecurityException ignored) {} }
    }

    /** Closes the bearer (after disconnect); drops the handle. */
    public static synchronized void gattClose(String address) {
        BluetoothGatt g = sGatts.remove(address);
        if (g != null) { try { g.close(); } catch (SecurityException ignored) {} }
    }

    /** Trigger service discovery on a connected bearer (Android does not
     *  discover automatically after connect). */
    public static synchronized boolean gattDiscoverServices(String address) {
        BluetoothGatt g = sGatts.get(address);
        try { return g != null && g.discoverServices(); } catch (SecurityException e) { return false; }
    }

    /** Services of a connected device, one per line: instanceId|uuid. */
    public static synchronized String gattServiceList(String address) {
        BluetoothGatt g = sGatts.get(address);
        if (g == null) return "";
        StringBuilder sb = new StringBuilder();
        for (BluetoothGattService s : g.getServices()) {
            if (sb.length() > 0) sb.append('\n');
            sb.append(s.getInstanceId()).append('|').append(s.getUuid().toString());
        }
        return sb.toString();
    }

    /** Characteristics of a service, one per line: instanceId|uuid|props
     *  (props = BluetoothGattCharacteristic.PROPERTY_* bits). */
    public static synchronized String gattCharacteristicList(String address, int serviceInstanceId) {
        BluetoothGatt g = sGatts.get(address);
        if (g == null) return "";
        StringBuilder sb = new StringBuilder();
        for (BluetoothGattService s : g.getServices()) {
            if (s.getInstanceId() != serviceInstanceId) continue;
            for (BluetoothGattCharacteristic c : s.getCharacteristics()) {
                if (sb.length() > 0) sb.append('\n');
                sb.append(c.getInstanceId()).append('|')
                  .append(c.getUuid().toString()).append('|')
                  .append(c.getProperties());
            }
        }
        return sb.toString();
    }

    public static synchronized boolean gattRead(String address, int instanceId) {
        BluetoothGattCharacteristic c = characteristic(address, instanceId);
        BluetoothGatt g = sGatts.get(address);
        return g != null && c != null && g.readCharacteristic(c);
    }

    /** noResponse -> WRITE_TYPE_DEFAULT vs WRITE_TYPE_NO_RESPONSE. */
    public static synchronized boolean gattWrite(String address, int instanceId, byte[] value, boolean noResponse) {
        BluetoothGattCharacteristic c = characteristic(address, instanceId);
        BluetoothGatt g = sGatts.get(address);
        if (g == null || c == null) return false;
        c.setValue(value);
        c.setWriteType(noResponse ? BluetoothGattCharacteristic.WRITE_TYPE_NO_RESPONSE
                                  : BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT);
        return g.writeCharacteristic(c);
    }

    /** Returns 0 = failed, 1 = CCCD write submitted (native waits for
     *  onGattDescriptorWrite), 2 = enabled with no CCCD present (some
     *  characteristics have none — nothing to wait for). */
    public static synchronized int gattSetNotify(String address, int instanceId, boolean enable) {
        BluetoothGattCharacteristic c = characteristic(address, instanceId);
        BluetoothGatt g = sGatts.get(address);
        if (g == null || c == null) return 0;
        boolean ok;
        try { ok = g.setCharacteristicNotification(c, enable); } catch (SecurityException e) { return 0; }
        if (!ok) return 0;
        /* CCCD (0x2902) write — without it most peripherals never push.
         * Indicate-capable characteristics take the indication value. */
        BluetoothGattDescriptor d = c.getDescriptor(
                UUID.fromString("00002902-0000-1000-8000-00805f9b34fb"));
        if (d == null) return 2;
        int props = c.getProperties();
        d.setValue(enable
                ? ((props & BluetoothGattCharacteristic.PROPERTY_INDICATE) != 0
                    ? BluetoothGattDescriptor.ENABLE_INDICATION_VALUE
                    : BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE)
                : BluetoothGattDescriptor.DISABLE_NOTIFICATION_VALUE);
        try {
            return g.writeDescriptor(d) ? 1 : 0;
        } catch (SecurityException e) {
            return 0;
        }
    }

    private static BluetoothGattCharacteristic characteristic(String address, int instanceId) {
        BluetoothGatt g = sGatts.get(address);
        if (g == null) return null;
        for (BluetoothGattService s : g.getServices())
            for (BluetoothGattCharacteristic c : s.getCharacteristics())
                if (c.getInstanceId() == instanceId) return c;
        return null;
    }

    /* ---- permissions ----------------------------------------------------------- */

    private static android.app.Activity sActivity;

    /** Ask for BLUETOOTH_SCAN/CONNECT (S+) / fine location (<S, discovery).
     *  Safe to call repeatedly; the dialog only appears while something is
     *  missing. Requests post to the UI thread — callers do not block. */
    public static void ensurePermissions() {
        if (sContext == null) return;
        List<String> want = new ArrayList<>();
        if (Build.VERSION.SDK_INT >= 31) {
            addIfMissing(want, android.Manifest.permission.BLUETOOTH_CONNECT);
            addIfMissing(want, android.Manifest.permission.BLUETOOTH_SCAN);
        } else {
            addIfMissing(want, android.Manifest.permission.ACCESS_FINE_LOCATION);
        }
        if (want.isEmpty() || sActivity == null) return;
        final String[] req = want.toArray(new String[0]);
        sActivity.runOnUiThread(new Runnable() {
            @Override public void run() {
                try { sActivity.requestPermissions(req, 0x62); } catch (Exception ignored) {}
            }
        });
    }

    /** BLUETOOTH_CONNECT/SCAN granted on S+; fine location on older
     *  releases (discovery results are location-gated below S). */
    public static boolean hasRuntimePermissions() {
        if (Build.VERSION.SDK_INT < 31)
            return granted(android.Manifest.permission.ACCESS_FINE_LOCATION);
        return granted(android.Manifest.permission.BLUETOOTH_CONNECT)
            && granted(android.Manifest.permission.BLUETOOTH_SCAN);
    }

    private static boolean granted(String perm) {
        return sContext != null
                && sContext.checkSelfPermission(perm) == PackageManager.PERMISSION_GRANTED;
    }

    private static void addIfMissing(List<String> out, String perm) {
        if (!granted(perm)) out.add(perm);
    }

    /* ---- receivers / callbacks --------------------------------------------------- */

    private static final BroadcastReceiver mAdapterReceiver = new BroadcastReceiver() {
        @Override public void onReceive(Context context, Intent intent) {
            int state = intent.getIntExtra(BluetoothAdapter.EXTRA_STATE, BluetoothAdapter.STATE_OFF);
            int prev = intent.getIntExtra(BluetoothAdapter.EXTRA_PREVIOUS_STATE, BluetoothAdapter.STATE_OFF);
            onAdapterStateChanged(prev, state);
        }
    };

    private static final BroadcastReceiver mDeviceReceiver = new BroadcastReceiver() {
        @Override public void onReceive(Context context, Intent intent) {
            String action = intent.getAction();
            /* device-less actions FIRST: DISCOVERY_STARTED/FINISHED and
             * LOCAL_NAME_CHANGED carry no EXTRA_DEVICE — an early null
             * guard would swallow them */
            if (BluetoothAdapter.ACTION_DISCOVERY_STARTED.equals(action)) {
                onDiscoveryStarted();
            } else if (BluetoothAdapter.ACTION_DISCOVERY_FINISHED.equals(action)) {
                onDiscoveryFinished();
            } else if (BluetoothAdapter.ACTION_LOCAL_NAME_CHANGED.equals(action)) {
                onLocalNameChanged(intent.getStringExtra(BluetoothAdapter.EXTRA_LOCAL_NAME));
            }
            BluetoothDevice d = intent.getParcelableExtra(BluetoothDevice.EXTRA_DEVICE);
            if (d == null) return;
            if (BluetoothDevice.ACTION_FOUND.equals(action)) {
                int rssi = intent.getShortExtra(BluetoothDevice.EXTRA_RSSI, (short) 0);
                onDeviceFound(pack(d), rssi);
            } else if (BluetoothDevice.ACTION_BOND_STATE_CHANGED.equals(action)) {
                int state = intent.getIntExtra(BluetoothDevice.EXTRA_BOND_STATE, BluetoothDevice.BOND_NONE);
                int prev = intent.getIntExtra(BluetoothDevice.EXTRA_PREVIOUS_BOND_STATE, BluetoothDevice.BOND_NONE);
                onBondStateChanged(d.getAddress(), prev, state);
            } else if (BluetoothDevice.ACTION_ACL_CONNECTED.equals(action)) {
                onAclStateChanged(d.getAddress(), 1);
            } else if (BluetoothDevice.ACTION_ACL_DISCONNECTED.equals(action)
                    || BluetoothDevice.ACTION_ACL_DISCONNECT_REQUESTED.equals(action)) {
                onAclStateChanged(d.getAddress(), 0);
            } else if (BluetoothDevice.ACTION_PAIRING_REQUEST.equals(action)) {
                // delivery is restricted on S+ (system UI handles pairing);
                // when it does arrive, forward the variant
                int variant = intent.getIntExtra(BluetoothDevice.EXTRA_PAIRING_VARIANT, 3);
                int passkey = intent.getIntExtra(BluetoothDevice.EXTRA_PAIRING_KEY, 0);
                onPairingRequest(d.getAddress(), variant, passkey);
            }
        }
    };

    private final static ScanCallback mScanCallback = new ScanCallback() {
        @Override public void onScanResult(int callbackType, ScanResult result) {
            BluetoothDevice d = result.getDevice();
            if (d == null) return;
            ScanRecord rec = result.getScanRecord();
            String name = null;
            if (rec != null && rec.getDeviceName() != null) name = rec.getDeviceName();
            else if (d.getName() != null) name = d.getName();
            /* BtBridge.-qualified: the override shadows the static native
             * of the same name inside this anonymous class */
            BtBridge.onScanResult(d.getAddress(), name, result.getRssi(),
                    rec != null ? rec.getBytes() : null);
        }
        @Override public void onScanFailed(int errorCode) {
            BtBridge.onScanResult(null, null, 0, null);   // null address = failure marker
        }
    };

    private static final BluetoothGattCallback mGattCallback = new BluetoothGattCallback() {
        @Override public void onConnectionStateChange(BluetoothGatt g, int status, int newState) {
            String address = g.getDevice().getAddress();
            if (newState == BluetoothProfile.STATE_CONNECTED) onGattConnected(address, status);
            else if (newState == BluetoothProfile.STATE_DISCONNECTED) onGattDisconnected(address, status);
        }
        @Override public void onServicesDiscovered(BluetoothGatt g, int status) {
            onGattServicesDiscovered(g.getDevice().getAddress(), status);
        }
        @Override public void onCharacteristicRead(BluetoothGatt g, BluetoothGattCharacteristic c, int status) {
            onGattCharacteristicRead(g.getDevice().getAddress(), c.getInstanceId(), status,
                    status == BluetoothGatt.GATT_SUCCESS ? c.getValue() : null);
        }
        @Override public void onCharacteristicWrite(BluetoothGatt g, BluetoothGattCharacteristic c, int status) {
            onGattCharacteristicWrite(g.getDevice().getAddress(), c.getInstanceId(), status);
        }
        @Override public void onCharacteristicChanged(BluetoothGatt g, BluetoothGattCharacteristic c) {
            onGattCharacteristicChanged(g.getDevice().getAddress(), c.getInstanceId(), c.getValue());
        }
        @Override public void onDescriptorWrite(BluetoothGatt g, BluetoothGattDescriptor descriptor, int status) {
            onGattDescriptorWrite(g.getDevice().getAddress(), status);
        }
    };

    /* ---- helpers -------------------------------------------------------------------- */

    private static BluetoothDevice remote(String address) {
        return sAdapter != null ? sAdapter.getRemoteDevice(address) : null;
    }

    private static String orEmpty(String s) { return s != null ? s : ""; }

    /** invoke a hidden BluetoothDevice method by name+params, failing soft
     *  (greylisted APIs warn but run; blacklisted/absent ones return false).
     *  Boolean results map true/false; Integer results map >=0 to true
     *  (setAlias returns an int status code since Q). */
    private static boolean invokeHidden(String address, String name,
                                        Class<?>[] params, Object... args) {
        BluetoothDevice d = remote(address);
        if (d == null) return false;
        try {
            Method m = d.getClass().getMethod(name, params);
            m.setAccessible(true);
            Object r = m.invoke(d, args);
            if (r instanceof Boolean) return (Boolean) r;
            if (r instanceof Integer) return (Integer) r >= 0;
            return true;
        } catch (Exception e) {
            return false;
        }
    }
}
