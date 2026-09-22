/*********************************************************************************
 * Copyright (C) [2026] [houzh@msn.com]
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the License holder; either version 2.1 of the
 * License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *********************************************************************************/
// getprop — the AOSP /system/bin/getprop role for CDROID. ARTEMIS itself
// never hard-fails on a missing property (dashboards and AVD boot polls
// both carry defaults), but adbutils and third-party tooling branch on the
// classic ro.* set, so the answers here stay Android-coherent:
// SDK 28 / release "9" matches Build::VERSION::SDK_INT, and the display id
// carries the REAL cdroid version + commit from the generated build header.
// Unknown keys print an empty line, exactly like a property-less getprop.
#include <core/build.h>

#include <cstdio>
#include <cstring>
#include <string>
#include <unistd.h>

static std::string answer(const std::string& key) {
    if (key == "ro.build.version.sdk") return "28";
    if (key == "ro.build.version.release") return "9";
    if (key == "ro.build.version.codename") return "REL";
    if (key == "ro.build.display.id")
        return std::string("cdroid-") + cdroid::Build::VERSION::Release
             + "-" + cdroid::Build::VERSION::CommitID;
    if (key == "ro.build.type") return "user";
    if (key == "ro.build.tags") return "release-keys";
    if (key == "ro.build.version.incremental")
        return std::to_string(cdroid::Build::VERSION::BuildNumber);
    if (key == "ro.product.model" || key == "ro.product.device"
        || key == "ro.product.name" || key == "ro.product.product"
        || key == "ro.product.brand" || key == "ro.product.manufacturer") {
        char host[256] = {0};
        gethostname(host, sizeof(host) - 1);
        if (host[0]) return std::string("cdroid_") + host;
        return "cdroid";
    }
    // Boot state: there is no init to wait for — the shell being alive IS
    // boot_completed (this also satisfies AVD-style boot polling instantly).
    if (key == "sys.boot_completed" || key == "dev.bootcomplete"
        || key == "ro.boot.quiescent" || key == "service.bootanim.exit")
        return "1";
    if (key == "ro.hardware") {
        const char* chip = getenv("CDROID_CHIPSET");
        return (chip && *chip) ? chip : "cdroid";
    }
    if (key == "ro.secure") return "1";
    if (key == "ro.debuggable") return "0";
    if (key == "persist.sys.usb.config") return "adb";
    if (key == "ro.build.flavor") return "cdroid-user";
    return std::string();
}

int main(int argc, char** argv) {
    if (argc < 2) {
        // Bare getprop dumps the world on Android; nothing in the adb
        // toolchain that CDROID serves needs it — print the known keys.
        static const char* keys[] = {
            "ro.build.version.sdk", "ro.build.version.release",
            "ro.build.display.id", "ro.product.model", "sys.boot_completed",
        };
        for (const char* k : keys)
            printf("[%s]: [%s]\n", k, answer(k).c_str());
        return 0;
    }
    // getprop <key>: one-line value; extras after argv[1] ignored (argv
    // quoting may split embedded spaces).
    printf("%s\n", answer(argv[1]).c_str());
    return 0;
}
