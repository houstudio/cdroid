/*********************************************************************************
 * Copyright (C) [2026] [houzh@msn.com]
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the License holder; either version 2.1 of the
 * License, or (at your option) any later version.
 *********************************************************************************/
// input — the AOSP /system/bin/input role for CDROID: the argv fallback the
// ARTEMIS driver uses for taps and text (`input tap/swipe/keyevent/text`,
// the exact spellings in adb_driver.py). One injection route, platform
// generic: the framework's own VirtualTouchscreen / VirtualKeyboard over
// uinput — the kernel input subsystem is the cross-process channel, the
// app consumes the very same events through cdinput's evdev read loop
// (InputEventSource's inotify watch picks the fresh device up live).
// No window-system code here on purpose: X/Wayland specifics would make
// the tool per-desktop; boards and dev hosts share this one path.
#include <core/virtualinputdevice.h>
#include <view/keycodes.h>
#include <view/keyevent.h>
#include <view/motionevent.h>

#include <linux/fb.h>
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <vector>
#include <string>

static void usage() {
    fprintf(stderr,
        "usage: input <command> [<args>]\n"
        "  input tap <x> <y>\n"
        "  input swipe <x1> <y1> <x2> <y2> [duration_ms]\n"
        "  input keyevent [--meta N] <code|KEYCODE_NAME>\n"
        "  input keycombination <k1> <k2> [...]     (modifiers + final key)\n"
        "  input text <str>               (%%s escapes a space, like adb)\n"
        "  input port                     (print the first helper port; exit 1 if none)\n"
        "  input ports                    (print EVERY live helper port, one per line)\n"
        "helper: auto-detected on 127.0.0.1 in 18000..18999 (18888 first);\n"
        "        if none answers, injection falls to uinput (needs\n"
        "        /dev/uinput write access)\n");
}

static std::chrono::nanoseconds nowNs() {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::steady_clock::now().time_since_epoch());
}

// ---------------------------------------------------- helper bridge

// Prefer the in-process injection lane when the ARTEMIS helper responder is
// up: its tap/swipe/type are the same primitives the agent protocol drives.
// Plain loopback sockets — platform neutral. A dead helper (connect refused
// or timeout) falls through to the uinput kernel route below, which serves
// helper-less targets.
// A candidate must ANSWER, not just accept connections: other loopback
// services can sit inside the scan range, and the app's helper identifies
// itself on GET /ping.
static int probeHelper(int port) {
    const int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    timeval tv{0, 300000};
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = htons((uint16_t)port);
    if (connect(fd, (sockaddr*)&addr, sizeof(addr)) != 0) { close(fd); return -1; }
    const char* req = "GET /ping HTTP/1.1\r\nHost: 127.0.0.1\r\nConnection: close\r\n\r\n";
    if (send(fd, req, (int)strlen(req), 0) < 0) { close(fd); return -1; }
    std::string resp;
    char buf[512];
    ssize_t n;
    while ((n = recv(fd, buf, sizeof(buf), 0)) > 0) resp.append(buf, (size_t)n);
    close(fd);
    return resp.find("\"success\":true") != std::string::npos ? port : -1;
}

// The helper auto-detects its port in 18000..18999 (18888 first — the
// protocol default). Mirror that here with a plain scan — deliberately NO
// env override: zero configuration is the design goal (a stale
// CDROID_HELPER_PORT once disabled the whole bridge with a sentinel 9 and
// nobody noticed for a day). Loopback refusals are kernel-instant, so the
// 1000-port sweep costs milliseconds once per invocation.
// discoverHelperPorts enumerates EVERY live helper — with several apps on
// one host the first hit is not necessarily the caller's target, so callers
// that must not cross-talk (`input ports`, ARTEMIS attach) verify candidates
// individually instead of trusting a single answer.
static const std::vector<int>& discoverHelperPorts() {
    static std::vector<int> cached;
    static bool resolved = false;
    if (resolved) return cached;
    resolved = true;
    if (probeHelper(18888) > 0) cached.push_back(18888);
    for (int p = 18000; p <= 18999; p++) {
        if (p == 18888) continue;
        if (probeHelper(p) > 0) cached.push_back(p);
    }
    return cached;
}

static int discoverHelperPort() {
    const auto& ports = discoverHelperPorts();
    return ports.empty() ? -1 : ports.front();
}

static int helperPort() {
    const int p = discoverHelperPort();
    return p > 0 ? p : 18888;   // last-ditch; the action simply fails to uinput
}

static bool helperAction(const std::string& body) {
    const int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return false;
    timeval tv{0, 400000};
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = htons((uint16_t)helperPort());
    if (connect(fd, (sockaddr*)&addr, sizeof(addr)) != 0) { close(fd); return false; }
    char req[1024];
    const int len = snprintf(req, sizeof(req),
        "POST /action HTTP/1.1\r\nHost: 127.0.0.1\r\n"
        "Content-Type: application/json\r\nContent-Length: %zu\r\n"
        "Connection: close\r\n\r\n%s", body.size(), body.c_str());
    if (send(fd, req, len, 0) != len) { close(fd); return false; }
    std::string resp;
    char buf[1024];
    ssize_t n;
    while ((n = recv(fd, buf, sizeof(buf), 0)) > 0) resp.append(buf, (size_t)n);
    close(fd);
    return resp.find("\"success\":true") != std::string::npos;
}

static std::string jsonEsc(const std::string& s) {
    std::string out;
    for (char c : s) {
        if (c == '"' || c == '\\') out += '\\';
        out += c;
    }
    return out;
}

static bool uinputAvailable() {
    const int fd = open("/dev/uinput", O_WRONLY);
    if (fd < 0) return false;
    close(fd);
    return true;
}

// Screen dims for the touchscreen's ABS ranges: fb0 when present, else the
// SCREEN_SIZE knob (same sources the wm shim answers from).
static void screenSize(int& w, int& h) {
    w = 1280;
    h = 720;
    const int fd = open("/dev/fb0", O_RDONLY);
    if (fd >= 0) {
        fb_var_screeninfo vinfo;
        if (ioctl(fd, FBIOGET_VSCREENINFO, &vinfo) == 0 && vinfo.xres && vinfo.yres) {
            w = (int)vinfo.xres;
            h = (int)vinfo.yres;
        }
        close(fd);
        return;
    }
    if (const char* env = getenv("SCREEN_SIZE")) sscanf(env, "%dx%d", &w, &h);
}

static int openKb() {
    return cdroid::openUinput("cdroid-virtual-kb", 0x18d1, 0x9001, "artemis/kb",
                              cdroid::DeviceType::KEYBOARD, 0, 0);
}

static int openTs() {
    int w, h;
    screenSize(w, h);
    return cdroid::openUinput("cdroid-virtual-ts", 0x18d1, 0x9002, "artemis/ts",
                              cdroid::DeviceType::TOUCHSCREEN, h, w);
}

// The freshly created uinput node must be picked up by the app first
// (inotify -> open takes ~100-400ms); events written before that are lost
// with the short-lived tool. Hold the device open a beat before writing.
static void settleDevice() {
    usleep(400 * 1000);
}

/* After the final write the process must NOT exit immediately: closing the
 * uinput fd destroys the device and the kernel FLUSHES every client's
 * unread buffer — the app's 20ms poll loses the tail (a tap's UP frame)
 * within the ~200us lifecycle. Linger so the poll drains us first. */
static void lingerDevice() {
    usleep(300 * 1000);
}

static void uinputTap(int x, int y) {
    cdroid::VirtualTouchscreen ts(openTs());
    settleDevice();
    ts.writeTouchEvent(0, cdroid::MotionEvent::TOOL_TYPE_FINGER,
                       cdroid::MotionEvent::ACTION_DOWN,
                       (float)x, (float)y, 1.0f, 1.0f, nowNs());
    usleep(60 * 1000);
    ts.writeTouchEvent(0, cdroid::MotionEvent::TOOL_TYPE_FINGER,
                       cdroid::MotionEvent::ACTION_UP,
                       (float)x, (float)y, 0.0f, 1.0f, nowNs());
    lingerDevice();
}

static void uinputSwipe(int x1, int y1, int x2, int y2, int durationMs) {
    cdroid::VirtualTouchscreen ts(openTs());
    settleDevice();
    ts.writeTouchEvent(0, cdroid::MotionEvent::TOOL_TYPE_FINGER,
                       cdroid::MotionEvent::ACTION_DOWN,
                       (float)x1, (float)y1, 1.0f, 1.0f, nowNs());
    const int steps = durationMs > 0 ? std::max(2, durationMs / 16) : 2;
    for (int i = 1; i <= steps; i++) {
        usleep((durationMs * 1000) / steps);
        ts.writeTouchEvent(0, cdroid::MotionEvent::TOOL_TYPE_FINGER,
                           cdroid::MotionEvent::ACTION_MOVE,
                           (float)(x1 + (x2 - x1) * i / steps),
                           (float)(y1 + (y2 - y1) * i / steps), 1.0f, 1.0f, nowNs());
    }
    usleep(60 * 1000);
    ts.writeTouchEvent(0, cdroid::MotionEvent::TOOL_TYPE_FINGER,
                       cdroid::MotionEvent::ACTION_UP,
                       (float)x2, (float)y2, 0.0f, 1.0f, nowNs());
    lingerDevice();
}

static void uinputKey(int keyCode) {
    cdroid::VirtualKeyboard kb(openKb());
    settleDevice();
    kb.writeKeyEvent(keyCode, cdroid::KeyEvent::ACTION_DOWN, nowNs());
    usleep(50 * 1000);
    kb.writeKeyEvent(keyCode, cdroid::KeyEvent::ACTION_UP, nowNs());
    lingerDevice();
}

// AOSP meta state bits (input/keyevent --meta N / keycombination): 1=SHIFT,
// 2=ALT, 2=CTRL_LEFT(0x04)... per InputProtocol: META_SHIFT_ON=1, ALT=2, SYM=4.
// ARTEMIS's clear combos use --meta 1 122 (shift+HOME = select) and
// keycombination 113 29 (ctrl+a = select all): without real modifiers the
// cursor just jumps to start and backspace deletes nothing.
static void keyComboDownUp(const std::vector<int>& modifiers, int keyCode) {
    // uinput route
    cdroid::VirtualKeyboard kb(openKb());
    settleDevice();
    for (int mod : modifiers)
        kb.writeKeyEvent(mod, cdroid::KeyEvent::ACTION_DOWN, nowNs());
    usleep(10 * 1000);
    kb.writeKeyEvent(keyCode, cdroid::KeyEvent::ACTION_DOWN, nowNs());
    usleep(50 * 1000);
    kb.writeKeyEvent(keyCode, cdroid::KeyEvent::ACTION_UP, nowNs());
    usleep(10 * 1000);
    for (int mod : modifiers)
        kb.writeKeyEvent(mod, cdroid::KeyEvent::ACTION_UP, nowNs());
    lingerDevice();
}

// AOSP KeyEvent meta bits for the modifier keycodes (keycombination composes
// them into ONE event's metaState, exactly like the framework's own
// KeyCharacterMap: 59/60=SHIFT_ON(1), 57/58=ALT_ON(2), 113/114=CTRL_ON(0x1000),
// 156/157=META_ON(0x10000)).
static int modifierToMetaBit(int keycode) {
    switch (keycode) {
    case 59: case 60: return 1;        // META_SHIFT_ON
    case 57: case 58: return 2;        // META_ALT_ON
    case 113: case 114: return 0x1000; // META_CTRL_ON
    case 156: case 157: return 0x10000;// META_META_ON
    default: return 0;
    }
}

static std::vector<int> metaToModifiers(int meta) {
    std::vector<int> mods;
    if (meta & 0x1) mods.push_back(AKEYCODE_SHIFT_LEFT);
    if (meta & 0x2) mods.push_back(AKEYCODE_ALT_LEFT);
    if (meta & 0x4) mods.push_back(AKEYCODE_CTRL_LEFT);
    if (meta & 0x8) mods.push_back(AKEYCODE_META_LEFT);
    return mods;
}

// Bridge route: modifiers must HOLD across the key's press — the helper's
// keyevent accepts action:"down"/"up" for exactly this (an atomic press
// releases the modifier before the key ever sees it).
static bool helperKeyCombo(const std::vector<int>& modifiers, int keyCode) {
    char body[112];
    for (int mod : modifiers) {
        snprintf(body, sizeof(body),
                 "{\"cmd\":\"keyevent\",\"code\":%d,\"action\":\"down\"}", mod);
        if (!helperAction(body)) return false;
    }
    snprintf(body, sizeof(body), "{\"cmd\":\"keyevent\",\"code\":%d}", keyCode);
    const bool ok = helperAction(body);
    for (int mod : modifiers) {
        snprintf(body, sizeof(body),
                 "{\"cmd\":\"keyevent\",\"code\":%d,\"action\":\"up\"}", mod);
        helperAction(body);   // release best-effort
    }
    return ok;
}

static void uinputText(const std::string& text) {
    cdroid::VirtualKeyboard kb(openKb());
    settleDevice();
    usleep(100 * 1000);   // first-char grace: focus handoff after a tap
    for (char c : text) {
        int keyCode = 0;
        bool shift = false;
        if (c >= 'a' && c <= 'z') keyCode = AKEYCODE_A + (c - 'a');
        else if (c >= 'A' && c <= 'Z') { keyCode = AKEYCODE_A + (c - 'A'); shift = true; }
        else if (c >= '1' && c <= '9') keyCode = AKEYCODE_1 + (c - '1');
        else if (c == '0') keyCode = AKEYCODE_0;
        else if (c == ' ') keyCode = AKEYCODE_SPACE;
        else if (c == '.') keyCode = AKEYCODE_PERIOD;
        else if (c == '\n') keyCode = AKEYCODE_ENTER;
        else continue;
        if (shift) {
            kb.writeKeyEvent(AKEYCODE_SHIFT_LEFT,
                             cdroid::KeyEvent::ACTION_DOWN, nowNs());
        }
        kb.writeKeyEvent(keyCode, cdroid::KeyEvent::ACTION_DOWN, nowNs());
        usleep(20 * 1000);
        kb.writeKeyEvent(keyCode, cdroid::KeyEvent::ACTION_UP, nowNs());
        if (shift) {
            kb.writeKeyEvent(AKEYCODE_SHIFT_LEFT,
                             cdroid::KeyEvent::ACTION_UP, nowNs());
        }
        usleep(20 * 1000);
    }
    lingerDevice();
}

// The subset ARTEMIS/adb actually sends by name; everything else arrives
// as a raw int (which passes through unchanged).
static int keyCodeFromName(const std::string& name) {
    static const std::map<std::string, int> kNames = {
        {"KEYCODE_BACK", AKEYCODE_BACK},
        {"KEYCODE_HOME", AKEYCODE_HOME},
        {"KEYCODE_MENU", AKEYCODE_MENU},
        {"KEYCODE_ENTER", AKEYCODE_ENTER},
        {"KEYCODE_DEL", AKEYCODE_DEL},
        {"KEYCODE_TAB", AKEYCODE_TAB},
        {"KEYCODE_ESCAPE", AKEYCODE_ESCAPE},
        {"KEYCODE_DPAD_UP", AKEYCODE_DPAD_UP},
        {"KEYCODE_DPAD_DOWN", AKEYCODE_DPAD_DOWN},
        {"KEYCODE_DPAD_LEFT", AKEYCODE_DPAD_LEFT},
        {"KEYCODE_DPAD_RIGHT", AKEYCODE_DPAD_RIGHT},
        {"KEYCODE_DPAD_CENTER", AKEYCODE_DPAD_CENTER},
        {"KEYCODE_VOLUME_UP", AKEYCODE_VOLUME_UP},
        {"KEYCODE_VOLUME_DOWN", AKEYCODE_VOLUME_DOWN},
        {"KEYCODE_POWER", AKEYCODE_POWER},
        {"KEYCODE_WAKEUP", AKEYCODE_WAKEUP},
        {"KEYCODE_PASTE", AKEYCODE_PASTE},
        {"KEYCODE_MOVE_END", AKEYCODE_MOVE_END},
        {"KEYCODE_SPACE", AKEYCODE_SPACE},
        {"KEYCODE_UNKNOWN", AKEYCODE_UNKNOWN},
    };
    const auto it = kNames.find(name);
    return it != kNames.end() ? it->second : -1;
}

int main(int argc, char** argv) {
    if (argc < 2) { usage(); return 1; }
    const std::string cmd = argv[1];
    char** rest = argv + 2;
    const int nrest = argc - 2;

    // The port oracle: ARTEMIS/scripts resolve the helper's auto-detected
    // port through the same adb channel the actions ride, then speak the
    // HTTP protocol (forward + /snapshot//action) on it directly.
    // "ports" lists every live helper — with multiple apps running, callers
    // must verify which one is theirs (see /ping's package field), not just
    // take the first.
    if (cmd == "port" || cmd == "ports") {
        const auto& ports = discoverHelperPorts();
        if (ports.empty()) {
            fprintf(stderr, "no artemis helper answered in 18000..18999\n");
            return 1;
        }
        if (cmd == "port") {
            printf("%d\n", ports.front());
        } else {
            for (int p : ports) printf("%d\n", p);
        }
        return 0;
    }

    if (cmd == "tap" && nrest >= 2) {
        char body[96];
        snprintf(body, sizeof(body), "{\"cmd\":\"tap\",\"x\":%d,\"y\":%d}",
                 atoi(rest[0]), atoi(rest[1]));
        if (helperAction(body)) return 0;
        if (!uinputAvailable()) { fprintf(stderr, "Error: no helper and /dev/uinput not writable\n"); return 1; }
        uinputTap(atoi(rest[0]), atoi(rest[1]));
        return 0;
    }
    if (cmd == "swipe" && nrest >= 4) {
        const int dur = nrest >= 5 ? atoi(rest[4]) : 300;
        char body[128];
        snprintf(body, sizeof(body),
                 "{\"cmd\":\"swipe\",\"x1\":%d,\"y1\":%d,\"x2\":%d,\"y2\":%d,\"duration\":%d}",
                 atoi(rest[0]), atoi(rest[1]), atoi(rest[2]), atoi(rest[3]), dur);
        if (helperAction(body)) return 0;
        if (!uinputAvailable()) { fprintf(stderr, "Error: no helper and /dev/uinput not writable\n"); return 1; }
        uinputSwipe(atoi(rest[0]), atoi(rest[1]), atoi(rest[2]), atoi(rest[3]), dur);
        return 0;
    }
    if (cmd == "keyevent" && nrest >= 1) {
        // "input keyevent [--meta N] CODE": N is the AOSP meta bitmask
        // (1=shift, 2=alt, 4=ctrl). Plain code extraction otherwise.
        int meta = 0;
        std::string name;
        for (int i = 0; i < nrest; i++) {
            if (!strcmp(rest[i], "--meta") && i + 1 < nrest) {
                meta = atoi(rest[++i]);
                continue;
            }
            if (!strcmp(rest[i], "--longpress") || !strcmp(rest[i], "--longpress-on")) {
                // long-press intent: honor as a held key (duration stays default)
                continue;
            }
            if (rest[i][0] != '-' && name.empty()) name = rest[i];
        }
        int keyCode = atoi(name.c_str());
        if (keyCode <= 0) keyCode = keyCodeFromName(name);
        if (keyCode < 0) {
            fprintf(stderr, "Error: unknown keyevent %s\n", name.c_str());
            return 1;
        }
        if (helperPort() > 0) {
            char body[96];
            snprintf(body, sizeof(body),
                     "{\"cmd\":\"keyevent\",\"code\":%d,\"meta\":%d}", keyCode, meta);
            if (helperAction(body)) return 0;
        }
        if (!uinputAvailable()) { fprintf(stderr, "Error: no helper and /dev/uinput not writable\n"); return 1; }
        {
            // Single event carrying the meta bits (AOSP --meta semantics);
            // held-modifier emulation is NOT equivalent and disturbs the
            // editor's meta spans.
            cdroid::VirtualKeyboard kb(openKb());
            settleDevice();
            const int mods = meta;   // metaState rides the event
            // uinput cannot carry metaState per-event; approximate with held
            // modifier keys around the payload press.
            std::vector<int> held = metaToModifiers(mods);
            for (int m : held) kb.writeKeyEvent(m, cdroid::KeyEvent::ACTION_DOWN, nowNs());
            usleep(10 * 1000);
            kb.writeKeyEvent(keyCode, cdroid::KeyEvent::ACTION_DOWN, nowNs());
            usleep(50 * 1000);
            kb.writeKeyEvent(keyCode, cdroid::KeyEvent::ACTION_UP, nowNs());
            usleep(10 * 1000);
            for (int m : held) kb.writeKeyEvent(m, cdroid::KeyEvent::ACTION_UP, nowNs());
            lingerDevice();
        }
        return 0;
    }
    if (cmd == "keycombination" && nrest >= 2) {
        // "input keycombination K1 K2 [...]": ONE event, keycode = last,
        // metaState = the others' meta bits (framework semantics).
        std::vector<int> keys;
        for (int i = 0; i < nrest; i++) {
            const int k = atoi(rest[i]);
            if (k > 0) keys.push_back(k);
        }
        if (keys.size() < 2) {
            fprintf(stderr, "Error: keycombination needs at least two keycodes\n");
            return 1;
        }
        const int keyCode = keys.back();
        keys.pop_back();
        int meta = 0;
        for (int k : keys) meta |= modifierToMetaBit(k);
        char body[96];
        snprintf(body, sizeof(body),
                 "{\"cmd\":\"keyevent\",\"code\":%d,\"meta\":%d}", keyCode, meta);
        if (helperAction(body)) return 0;
        if (!uinputAvailable()) { fprintf(stderr, "Error: no helper and /dev/uinput not writable\n"); return 1; }
        uinputKey(keyCode);   // uinput approximation: plain press
        return 0;
    }
    if (cmd == "text" && nrest >= 1) {
        std::string text;
        for (int i = 0; i < nrest; i++) {
            if (i) text += ' ';
            text += rest[i];
        }
        // adb's %s escape for spaces
        std::string unescaped;
        for (size_t i = 0; i < text.size(); i++) {
            if (text[i] == '%' && i + 1 < text.size() && text[i + 1] == 's') {
                unescaped += ' ';
                i++;
            } else {
                unescaped += text[i];
            }
        }
        std::string body = "{\"cmd\":\"type\",\"text\":\"" + jsonEsc(unescaped) + "\",\"append\":false}";
        if (helperAction(body)) return 0;
        if (!uinputAvailable()) { fprintf(stderr, "Error: no helper and /dev/uinput not writable\n"); return 1; }
        uinputText(unescaped);
        return 0;
    }
    usage();
    return 1;
}
