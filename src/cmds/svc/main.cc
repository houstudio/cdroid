/*********************************************************************************
 * Copyright (C) [2026] [houzh@msn.com]
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the License holder; either version 2.1 of the
 * License, or (at your option) any later version.
 *********************************************************************************/
// svc — the AOSP /system/bin/svc role for CDROID. ARTEMIS's awake service
// runs `svc power stayon usb` before every task; CDROID is mains-powered
// with no PowerManagerService, so the honest answer is "already always on".
// The write still lands in the settings store (stay_on_while_plugged_in,
// BatteryManager BIT values) so the follow-up `settings get global ...`
// and `dumpsys power` reads stay coherent — the trio answers as one truth.
// Every other svc subcommand is a tolerated no-op.
#include <cmds/settingsstore.h>

#include <cstdio>
#include <cstring>
#include <string>

static void usage() {
    fprintf(stderr,
        "usage: svc <subcommand>\n"
        "  svc power stayon <usb|ac|wireless|true|false>\n"
        "everything else: accepted, no-op\n");
}

// BatteryManager.BATTERY_PLUGGED_* bit combos, as AOSP's svc writes them.
static int stayonBits(const std::string& v) {
    if (v == "usb") return 2;
    if (v == "ac") return 1;
    if (v == "wireless") return 4;
    if (v == "true") return 7;
    return 0;   // "false" / unknown
}

int main(int argc, char** argv) {
    if (argc >= 4 && !strcmp(argv[1], "power") && !strcmp(argv[2], "stayon")) {
        char value[16];
        snprintf(value, sizeof(value), "%d", stayonBits(argv[3]));
        if (!cmds::settingsstore::put("global", "stay_on_while_plugged_in", value)) {
            fprintf(stderr, "Error: cannot write settings store\n");
            return 1;
        }
        return 0;
    }
    if (argc >= 2 && strcmp(argv[1], "help") && strcmp(argv[1], "-h")) {
        // Unknown-but-well-formed svc call: AOSP prints nothing on success.
        return 0;
    }
    usage();
    return argc >= 2 ? 0 : 1;
}
