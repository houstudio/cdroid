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
// dumpsys — the AOSP /system/bin/dumpsys face over CDROID's registry and
// /proc. No binder services exist to interrogate; instead every subsystem
// answers from the one place its truth lives, in the exact shapes callers
// grep for:
//   trust    — CDROID has no keyguard: deviceLocked=false, always
//              (ARTEMIS refuses to run against a locked device).
//   package  — verbatim out of packages.xml (pm's own registry); ARTEMIS
//              reads versionCode= to decide helper install/upgrade.
//   power    — mains-powered hardware: mStayOn tracks svc power stayon.
//   window / activity activities — foreground resolved by scanning /proc
//              for a running installed app (am's own cmdline trick), so
//              mCurrentFocus=/ResumedActivity name the package that is
//              actually on screen; "nothing running" answers shapes that
//              parse to None instead of naming a package.
#include <cmds/packagedb.h>
#include <cmds/settingsstore.h>

#include <dirent.h>
#include <fcntl.h>
#include <unistd.h>
#include <cstdio>
#include <cstring>
#include <string>

using cmds::PackageDB;
using cmds::PackageEntry;

static void usage() {
    fprintf(stderr,
        "usage: dumpsys [<service> [args]]\n"
        "  dumpsys trust                     keyguard state (never locked)\n"
        "  dumpsys package <name>            registry entry (versionCode=)\n"
        "  dumpsys power                     mStayOn= state\n"
        "  dumpsys window [displays]         mCurrentFocus=\n"
        "  dumpsys activity activities       ResumedActivity:\n");
}

// ComponentName.flattenToString: "pkg/pkg.Act" — dumpsys lines carry the
// SLASHED form and the adb-side tokenizers slice the package off exactly
// that slash, so no slashed component would mis-parse as a whole-string
// package name. A running app has a launcher activity in practice (am start
// resolves through it); stay regex-safe if the registry lost it.
static std::string flatComponent(const std::string& pkg, const std::string& act) {
    std::string cls = act.empty() ? pkg : act;
    if (cls[0] == '.') cls = pkg + cls;
    return pkg + "/" + cls;
}

// The running GUI app: /proc/*/cmdline argv[0] equal to a registry entry's
// exePath() (the same match am force-stop kills by). Returns false when no
// installed app is running.
static bool foregroundApp(const PackageDB& db, const PackageEntry*& out) {
    if (DIR* d = opendir("/proc")) {
        while (struct dirent* de = readdir(d)) {
            if (de->d_name[0] < '0' || de->d_name[0] > '9') continue;
            char path[512];
            snprintf(path, sizeof(path), "/proc/%s/cmdline", de->d_name);
            char name[512] = {0};
            const int fd = open(path, O_RDONLY);
            if (fd < 0) continue;
            const ssize_t n = read(fd, name, sizeof(name) - 1);
            close(fd);
            if (n <= 0) continue;
            for (const auto& e : db.all()) {
                if (!e.exeName.empty() && e.exePath() == name) {
                    out = &e;
                    closedir(d);
                    return true;
                }
            }
        }
        closedir(d);
    }
    return false;
}

static int dumpTrust() {
    // TrustManagerService-shaped block. The deviceLocked=false line is the
    // one ARTEMIS greps (\bdeviceLocked=(true|1|false|0)\b, first match).
    printf("Trust manager settings:\n");
    printf("Device 0 userId=0:\n");
    printf("    deviceLocked=false\n");
    printf("    strongAuthLocked=false\n");
    return 0;
}

static int dumpPackage(const std::string& name) {
    PackageDB db;
    db.load();
    const PackageEntry* e = db.find(name);
    if (!e) {
        // AOSP's wording — helper_manager treats it as "not installed".
        printf("Unable to find package: %s\n", name.c_str());
        return 0;
    }
    printf("Package [%s] (%s):\n", e->name.c_str(), e->codePath.c_str());
    printf("  pkg=Package{%x %s}\n", (unsigned)(e->installTime & 0xffffffff), e->name.c_str());
    printf("  versionCode=%d\n", e->versionCode);
    printf("  applicationInfo=ApplicationInfo{%x %s}\n",
           (unsigned)(e->installTime & 0xffffffff), e->name.c_str());
    printf("  codePath=%s\n", e->codePath.c_str());
    printf("  exe=%s\n", e->exeName.empty() ? "(apk-only package)" : e->exeName.c_str());
    printf("  launcher=%s\n",
           e->launcher.empty() ? "(none)" : flatComponent(e->name, e->launcher).c_str());
    return 0;
}

static int dumpPower() {
    // PowerManagerService-shaped block. CDROID draws wall power; mStayOn
    // mirrors what `svc power stayon` recorded (default: always on).
    const std::string stayon = cmds::settingsstore::get("global", "stay_on_while_plugged_in");
    const bool on = stayon.empty() || stayon != "0";
    printf("POWER MANAGER (cdroid, mains-powered)\n");
    printf("mStayOn=%s\n", on ? "true" : "false");
    printf("mWakefulness=Awake\n");
    printf("mHoldingDisplaySuspendBlocker=true\n");
    return 0;
}

static int dumpWindow() {
    // WindowManager-shaped lines. mCurrentFocus's component token is what
    // adb-side parsers slice the package out of (token with "/" and ".");
    // with no app running we name no component, which parses to None —
    // an honest "unknown foreground".
    PackageDB db;
    db.load();
    const PackageEntry* fg = nullptr;
    const bool running = foregroundApp(db, fg);
    printf("WINDOW MANAGER DISPLAYS (cdroid)\n");
    if (running) {
        const std::string comp = flatComponent(fg->name, fg->launcher);
        printf("  mCurrentFocus=Window{cdroid01 u0 %s}\n", comp.c_str());
        printf("  mFocusedApp=AppWindowToken{cdroid02 token=Window{cdroid01 %s}}\n",
               comp.c_str());
    } else {
        printf("  mCurrentFocus=Window{cdroid01 u0}\n");
        printf("  mFocusedApp=null\n");
    }
    return 0;
}

static int dumpActivity() {
    // ActivityTaskManager-shaped lines; the regexes want hex hashes inside
    // braces, `* Task{<hex> #<id> ...}`, `* Hist  #<n>: ActivityRecord{...}`
    // and `ResumedActivity: ActivityRecord{...}`.
    PackageDB db;
    db.load();
    const PackageEntry* fg = nullptr;
    if (!foregroundApp(db, fg)) {
        printf("ACTIVITY MANAGER ACTIVITIES (cdroid)\n");
        return 0;
    }
    const std::string comp = flatComponent(fg->name, fg->launcher);
    printf("ACTIVITY MANAGER ACTIVITIES (cdroid)\n");
    printf("* Task{1a2b3c #1 type=standard A=1000:%s visible=true "
           "resumed=true}\n", fg->name.c_str());
    printf("  * Hist  #0: ActivityRecord{4d5e6f u0 %s t1}\n", comp.c_str());
    printf("  ResumedActivity: ActivityRecord{4d5e6f u0 %s t1}\n", comp.c_str());
    printf("  topResumedActivity=ActivityRecord{4d5e6f u0 %s t1}\n", comp.c_str());
    return 0;
}

int main(int argc, char** argv) {
    if (argc < 2) { usage(); return 0; }
    const std::string svc = argv[1];
    if (svc == "trust") return dumpTrust();
    if (svc == "package") {
        if (argc < 3) { usage(); return 1; }
        return dumpPackage(argv[2]);
    }
    if (svc == "power") return dumpPower();
    if (svc == "window") return dumpWindow();
    if (svc == "activity") {
        // `dumpsys activity activities` — subcommand then topic.
        return dumpActivity();
    }
    // Unknown service: AOSP prints the service list; nobody downstream
    // parses it. Stay quiet and successful.
    return 0;
}
