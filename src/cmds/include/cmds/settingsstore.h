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
#ifndef __CMDS_SETTINGSSTORE_H__
#define __CMDS_SETTINGSSTORE_H__
// Device-side settings store shared by the settings/svc shims — the
// android.provider.Settings database role, minus binder. Same
// file-backed no-daemon model as PackageDB: ARTEMIS's helper handshake
// read-modify-writes `enabled_accessibility_services` through successive
// adb shell invocations, so the store is a plain text file at
//   <root>/system/settings.conf     one "<ns>/<key> <value>" per line
// (first whitespace splits; the value may contain anything but newlines).
// Unset keys read back as "" — the caller prints Android's "null".
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <sys/stat.h>
#include <sys/types.h>
#include <vector>

namespace cmds {
namespace settingsstore {

struct Entry {
    std::string ns;     // system / secure / global (anything tolerated)
    std::string key;
    std::string value;
};

inline std::string dataRoot() {
    const char* env = getenv("CDROID_DATA_DIR");
    return (env && *env) ? std::string(env) : std::string("/data");
}

inline std::string storePath() { return dataRoot() + "/system/settings.conf"; }

inline std::vector<Entry> load() {
    std::vector<Entry> out;
    std::ifstream in(storePath());
    std::string line;
    while (std::getline(in, line)) {
        const size_t slash = line.find('/');
        if (slash == std::string::npos) continue;
        const size_t sep = line.find(' ', slash);
        if (sep == std::string::npos) continue;
        Entry e;
        e.ns = line.substr(0, slash);
        e.key = line.substr(slash + 1, sep - slash - 1);
        e.value = line.substr(sep + 1);
        if (!e.ns.empty() && !e.key.empty()) out.push_back(e);
    }
    return out;
}

inline bool save(const std::vector<Entry>& entries) {
    const std::string path = storePath();
    // mkdir -p of the parent chain (mkpath lives in packagedb.cc; keep this
    // header freestanding so settings/svc link no framework code).
    const std::string dir = path.substr(0, path.rfind('/'));
    for (size_t i = 1; i <= dir.size(); i++) {
        if (dir[i] == '/' || i == dir.size()) {
            const std::string cur = dir.substr(0, i);
            if (mkdir(cur.c_str(), 0755) != 0 && errno != EEXIST) return false;
        }
    }
    std::ostringstream ss;
    for (const auto& e : entries) ss << e.ns << "/" << e.key << " " << e.value << "\n";
    const std::string tmp = path + ".tmp";
    {
        std::ofstream out(tmp, std::ios::trunc);
        if (!out) return false;
        out << ss.str();
        if (!out) return false;
    }
    return ::rename(tmp.c_str(), path.c_str()) == 0;
}

// "" when unset — callers render Android's "null".
inline std::string get(const std::string& ns, const std::string& key) {
    for (const auto& e : load())
        if (e.ns == ns && e.key == key) return e.value;
    return std::string();
}

inline bool put(const std::string& ns, const std::string& key, const std::string& value) {
    std::vector<Entry> entries = load();
    for (auto& e : entries) {
        if (e.ns == ns && e.key == key) { e.value = value; return save(entries); }
    }
    Entry e{ns, key, value};
    entries.push_back(e);
    return save(entries);
}

inline bool remove(const std::string& ns, const std::string& key) {
    std::vector<Entry> entries = load();
    for (size_t i = 0; i < entries.size(); i++) {
        if (entries[i].ns == ns && entries[i].key == key) {
            entries.erase(entries.begin() + i);
            return save(entries);
        }
    }
    return true;
}

} // namespace settingsstore
} // namespace cmds
#endif /*__CMDS_SETTINGSSTORE_H__*/
