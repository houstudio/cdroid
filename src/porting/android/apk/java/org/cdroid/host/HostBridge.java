/* HostBridge — the Java half of the host's system-event seam.
 *
 * A NativeActivity process receives system broadcasts only through Java
 * receivers, and java.util.TimeZone.getDefault() is cached per process
 * until ACTION_TIMEZONE_CHANGED arrives — so a pure-native payload can
 * never observe a timezone move on its own. This class registers one
 * dynamic receiver for ACTION_TIMEZONE_CHANGED and calls back into the
 * native host (RegisterNatives, the BtBridge pattern) with the new zone
 * id; the native side refreshes TZ and pokes the payload.
 *
 * The CDROID payload itself stays out of Java entirely.
 */
package org.cdroid.host;

import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;

public final class HostBridge {
    private HostBridge() {}

    /** Called from native (libtvhal) once per host start: register the
     * receiver on the main looper. Idempotent. */
    public static void start(Context context) {
        synchronized (HostBridge.class) {
            if (sRegistered) return;
            sRegistered = true;
        }
        IntentFilter filter = new IntentFilter(Intent.ACTION_TIMEZONE_CHANGED);
        context.registerReceiver(new BroadcastReceiver() {
            @Override
            public void onReceive(Context ctx, Intent intent) {
                if (intent == null) return;
                String zone = intent.getStringExtra("time-zone");
                if (zone != null && !zone.isEmpty()) nativeTimeZoneChanged(zone);
            }
        }, filter);
    }

    /** Implemented in libtvhal via RegisterNatives. */
    private static native void nativeTimeZoneChanged(String zoneId);

    private static volatile boolean sRegistered = false;
}
