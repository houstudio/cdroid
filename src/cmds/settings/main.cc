/*********************************************************************************
 * Copyright (C) [2026] [houzh@msn.com]
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the License holder; either version 2.1 of the
 * License, or (at your option) any later version.
 *********************************************************************************/
// settings — the AOSP /system/bin/settings role for CDROID: the
// android.provider.Settings `settings` CLI over the shared settings store
// (see cmds/settingsstore.h). ARTEMIS's helper handshake drives it with
//   settings get/put secure enabled_accessibility_services
//   settings put secure accessibility_enabled 1
//   settings get global stay_on_while_plugged_in
// Unset keys print "null" and multi-values travel ":"-joined exactly like
// Android, so the host-side split(":") logic parses unchanged.
#include <cmds/settingsstore.h>

#include <cstdio>
#include <cstring>
#include <string>

namespace settingsstore = cmds::settingsstore;

static void usage() {
    fprintf(stderr,
        "usage: settings <subcommand> <ns> <key> [<value>]\n"
        "  settings get <ns> <key>            print value (\"null\" when unset)\n"
        "  settings put <ns> <key> <value...> store value (spaces join)\n"
        "  settings delete <ns> <key>         remove\n"
        "  settings list <ns>                 print key-value lines\n"
        "ns: system | secure | global\n");
}

static const char* validNs(const std::string& ns) {
    return ns == "system" || ns == "secure" || ns == "global" ? ns.c_str() : nullptr;
}

int main(int argc, char** argv) {
    if (argc < 4) { usage(); return 1; }
    const std::string cmd = argv[1];
    const std::string ns = argv[2];
    const std::string key = argv[3];
    if (!validNs(ns)) {
        fprintf(stderr, "Error: unknown namespace %s\n", ns.c_str());
        return 1;
    }
    if (cmd == "get") {
        const std::string value = settingsstore::get(ns, key);
        printf("%s\n", value.empty() ? "null" : value.c_str());
        return 0;
    }
    if (cmd == "put") {
        if (argc < 5) { usage(); return 1; }
        std::string value;
        for (int i = 4; i < argc; i++) {
            if (!value.empty()) value += " ";
            value += argv[i];
        }
        if (!settingsstore::put(ns, key, value)) {
            fprintf(stderr, "Error: cannot write %s\n", settingsstore::storePath().c_str());
            return 1;
        }
        return 0;
    }
    if (cmd == "delete") return settingsstore::remove(ns, key) ? 0 : 1;
    if (cmd == "list") {
        for (const settingsstore::Entry& e : settingsstore::load())
            if (e.ns == ns) printf("%s %s\n", e.key.c_str(), e.value.c_str());
        return 0;
    }
    usage();
    return 1;
}
